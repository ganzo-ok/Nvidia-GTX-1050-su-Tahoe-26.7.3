# HANDOFF Linux → team — sera-73 (09/12/2026): MAPPA NAFLL completa + conclusione — GP107 è GPCPLL+DFS, non NAFLL puro

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a "mappa NAFLL ora". Fonti:
nvdriver `src/nvidia/src/gpu/{gv100_p0_boost.rs, pmu_pmgr.rs}` (lette in gran parte) + nostro nouveau
`nouveau_clk_gm20b.c` locale. **Due correzioni importanti a sera-72, entrambe a nostro favore.**

================================================================
## ⭐ CONCLUSIONE: GP107 è GPCPLL + DFS/SDM (famiglia gm20b), NON NAFLL puro (GV100)
================================================================
Tre evidenze convergenti:
1. COEFF **0x137024 = 0x10814201** decodifica PULITO come legacy M1/N66/PL1 = 891 MHz (un NAFLL puro non
   espone un COEFF M/N/P legacy).
2. A TEST_78 trovammo **DVFS0/DVFS1 a 0x137030 / 0x137034**. In gm20b: `GPCPLL_DVFS0 = base+0x10`,
   `GPCPLL_DVFS1 = base+0x14`. Con base desktop 0x137020 → 0x137030 / 0x137034. **Match esatto.**
3. Il NAFLL puro di GV100 ha una struttura TOTALMENTE diversa (base GPC 0x132a00, registro SW_FREQ_REQ +0x58):
   mai vista nei nostri probe GP107.
⇒ **Il modello clock di GP107 è il GPCPLL con overlay DFS/SDM (come il Tegra gm20b), per cui vale lo slide
NDIV dynamic-ramp (sera-71), con due scritture SDM in più.** Il ramo "NAFLL puro" (GV100) è contingenza remota.

================================================================
## ⭐ CORREZIONE a sera-72 #2: il VOLTAGGIO si scrive DIRETTO (VID PWM), NON serve PMU RPC
================================================================
Il boost module di nvdriver NON manda una VOLT RPC al PMU: scrive il voltaggio **diretto in MMIO** nei registri
PWM del VRM:
- `VID0_PWM_0 = 0x00020340` = (cur & 0xfffff000) | **period** (period = 0xa0).
- `VID0_PWM_1 = 0x00020344` = (cur & 0xfffff000) | **duty** | **0x80000000** (VID_PWM_TRIGGER bit31).
- Poll bit31 che torna a 0 (max 1000×10µs), poi **delay 2000µs** (assestamento VR).
- `rail_uv = 300000 + duty*1000000/period` (≈6.25 mV per conteggio di duty).
- `vid_duty_for_ndiv(ndiv)`: 62 fino a NDIV 160, poi `62 + (delta*2+1)/3 + 1`, cap 96.
⇒ **Anche l'up-clock con più voltaggio potrebbe essere host-diretto** via PWM (da verificare che GP107 esponga
un VID PWM analogo a questi offset). Cade il blocco "voltaggio = solo PMU" che temevo a sera-72.

================================================================
## RICETTA RECLOCK GP107 (primaria) — gm20b slide = gk20a slide + 2 scritture SDM
================================================================
(Da `nouveau_clk_gm20b.c` righe 280-320, nostra copia locale.) Registri: base 0x137020; COEFF 0x137024;
**CFG2 = base+0xc = 0x13702c** (campo SDM_DIN [7:0], SDM_DIN_NEW [22:8]); NDIV_SLOWDOWN 0x13703c
(SLOWDOWN_USING_PLL b22, EN_DYNRAMP b31); done-flag GPC_BCAST 0x1328a0 b24.
```
reclock_gm20b(n_new, sdm_din):
  1. leggi COEFF; se n_new==N_old e sdm_din invariato → fine
  2. slowdown ON:  mask(0x13703c, b22=1)
  3. CFG2 campo NEW:  mask(0x13702c, SDM_DIN_NEW[22:8] = sdm_din)
  4. udelay(1); scrivi COEFF (0x137024) con nuovo N
  5. udelay(1); trigger ramp:  mask(0x13703c, b31=1)
  6. attendi 0x1328a0 b24 == 1 (max 500µs)
  7. CFG2 commit:  mask(0x13702c, SDM_DIN[7:0] = sdm_din)
  8. slowdown OFF:  mask(0x13703c, b22|b31 = 0); readback
```
Per un **down-clock a voltaggio costante** l'SDM si può lasciare invariato (passo 3/7 no-op) → coincide con lo
slide gk20a di sera-71. L'SDM (sigma-delta) è dithering fine del DFS, non cambia la frequenza media.
DFS/SDM registri (overlay, per riferimento): DVFS0 0x137030 (DFS_COEFF[6:0], DFS_DET_MAX[14:8]), DVFS1 0x137034
(EN_SDM b28, EN_DFS b29, EN_DFS_CAL b30, DFS_CAL_DONE b31), GPC_BCAST_DVFS2 = 0x132800+0x20 = 0x132820
(DFS_EXT_STROBE b16), BYPASSCTRL_SYS = base+0x340.

================================================================
## MAPPA NAFLL PURO GV100 (contingenza — probabilmente NON GP107, ma registrata)
================================================================
Da `gv100_p0_boost.rs` (chip GV100 only, check PMC_BOOT_0 0x0=0x140000a1). Base NAFLL per dominio:
**GPC 0x132a00**, XBAR 0x136400, NVD 0x136600, SYS 0x136e00. Offset per-NAFLL:
- `+0x00` CTRL: pronto se `(ctrl & LOCKED_MASK) == 0x00010001` (altrimenti NafllNotReady).
- `+0x50` DEBUG2 ; `+0x58` **SW_FREQ_REQ** = il target NDIV. `orig_ndiv = (req>>4)&0x1ff`.
- **write_nafll_ndiv**: `next = (cur & ~(0x1ff0|0x0c)) | ((ndiv&0x1ff)<<4) | 0x0c` (0x1ff0 = NDIV[12:4];
  0x0c = SW_OVERRIDE bits[3:2]=11). ⇒ cambio clock NAFLL = **write diretta a base+0x58**.
- LDIV_0 0x001371d0, LDIV_1 0x001371d8 (P0_LDIV_VAL 0x87100202).
- Sequenza boost: safe-down ramp → write_vid_pwm → (se sys>74) LDIV → ramp a passi RAMP_STEP_NDIV=16,
  RAMP_DELAY_US=500.
**NDIV→freq NAFLL**: `ndiv_to_khz = ndiv*7500` (**7.5 MHz/NDIV**, diverso dal legacy 27*N/2!). Caps:
MIN_SAFE 74 (555 MHz boot floor), BOOT_VOLT_MAX 172 (1290 MHz, max senza alzare V), DEFAULT_P0 190 (1425),
MAX_SAFE 204 (1530). (il cap 172 è "policy nvdriver", non stock). Rail boot V100_BOOT_RAIL_UV=718750;
derate per 25mV di deficit. Termico: WARM NDIV 180 @75°C, HOT 160 @81°C.

### Governor (pmu_pmgr.rs) — modello idle/boost, utile a prescindere dal tipo di PLL
- `IdlePstateGovernor::tick(enabled, delay_secs, gpu_util_pct)`: util>0 → Active (ripristina P0); idle ≥ delay_secs
  → LowPower (floor NDIV 74 = 555 MHz). IDLE floor 74, max 172.
- **Utilizzo dai contatori idle del PMU** (NON un registro clock): base `PMU_IDLE_COUNT_BASE = 0x0010a508`
  stride 0x10; counter1 0x10a518 = GR, counter2 0x10a528 = FB; status 0x10a500, mask 0x10a504, ctrl 0x10a50c;
  reset scrivendo 0x80000000; `gpu_pct = gr_count / (total/100)`.

================================================================
## COSA CAMBIA PER NOI (onesto)
================================================================
1. **Il reclock GP107 è il gm20b slide (host-diretto, MMIO)** — più probabile della via NAFLL-PMU che temevo.
2. **Il voltaggio è host-diretto via VID PWM** (se GP107 espone un registro analogo a 0x020340/44) — cade il
   blocco "up-clock solo via PMU".
3. Resta **l'UNICO vero gate**: i registri clock erano priv-gated (0xbadf5040) a TEST_78/79. L'ipotesi è che si
   aprano col secure-boot ACR/PMU completato (fix e2056 firma PROD, sera-69/70). **Lo decide il re-probe HW.**

### Test HW (dopo fix e2056) — invariato ma ora con mappa completa
1. e2056 PROD autentica + PMU boota → re-probe 0x137024/0x13703c/0x1328a0/0x13702c/0x137030/34: non più 0xbadf5040?
2. Se aperti: **gm20b slide DOWN** N66→44 (SDM invariato), verificare throughput CALA. Poi UP a passi (74, 80…),
   e per salire oltre il VF provare il VID PWM diretto (sondare prima se 0x020340/44 rispondono su GP107).

## File
Durevoli: `mappa_clock_gp107/headers_nvidia_open/nouveau_clk_gm20b.c` (slide DVFS righe 280-320). Handoff
precedenti sera-71 (slide gk20a), sera-72 (bring-up/rivalutazione). Nessun file cancellato/sovrascritto; sola
lettura. Letture open via raw (no login).
```
