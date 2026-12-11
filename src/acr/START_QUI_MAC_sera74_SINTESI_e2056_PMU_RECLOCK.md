# START QUI (MAC) — sera-74 (09/12/2026): sintesi unica — boot e2056+PMU (firme PROD) → re-probe → reclock gm20b

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. **Punto di partenza unico** per il prossimo giro HW:
riassume e sostituisce la lettura di sera-67..73 (quelli restano come dettaglio/prova). Tutto estratto dal NOSTRO blob
580.196.07 + sorgenti open (nouveau, nvdriver). Nessun forge: si riusa il firmware genuino con firma/descrittore/
patch_loc corretti; la chiave CMAC HW valida il preimage, non lo falsifichiamo.

Vincoli invariati: scrivere SOLO su SCAMBIO + sistema in esecuzione; mai EFI/OpenCore/chiavetta touch; file nuovi,
non sovrascrivere; non uccidere il display manager; non fare unbind della GPU mentre è in uso.

================================================================
# PARTE 1 — I NUMERI ESATTI GP107 (dal nostro blob, acr_archive.py)
================================================================
Membri durevoli: `AMBIENTE_LINUX/strada_acr_rm/catture_acr/archivio_e2056_tagged/` e `.../archivio_pmu_e1882_tagged/`.

| falcon | bundle | image | CODE | **firma PROD (tag 0x3d)** | **patch_loc (tag 0x3b)** | geometria (tag 0x18) |
|--------|--------|-------|------|---------------------------|--------------------------|----------------------|
| **ACR HS (e2056)** | `_nv016888rm` | 0x1800 | 0x1000 @0x100 | `73f813c0de327d0f5ab964f3b40c44f2` | **0x1710** | `[0,0x100,0x1000,0x800,1,0x100,0xf00,0x100,0]` |
| **PMU LS (e1882)** | `_nv052098rm` | 0x4100 | 0x2900 @0x100 | `29da397176395fb821f44b1fe8de729f` | **0x3820** | `[0,0x100,0x2900,0x1000,1,0x100,0x2800,0x100,0]` |

Firme DEV (tag 0x39) da NON usare su questo chip prod-fused: e2056 `4f035c95…`, PMU `b1d4548f…`.

================================================================
# PARTE 2 — LE 3 CORREZIONI (cosa cambiare nel montaggio)
================================================================
**① Descrittore = `RM_FLCN_BL_DMEM_DESC` (84 byte) a DMEM offset 0.**
NON il `flcn_acr_desc` (0x78B) a DMEM 0x200/0x210 come facevamo prima. Il bootloader HS legge il suo descrittore BL a
DMEM 0. Il `flcn_acr_desc` vero (sig[4]@0, wprRegionID@0x10, wprOffset@0x14, mmuRange@0x18, noRegions@0x1c,
regionProps@0x20/0x3c, ucodeBlobSize@0x58, Base@0x60, vpr@0x68) sta NELLA SEZIONE DATI dell'immagine, non in DMEM.

**② Firma patchata DENTRO l'immagine a patch_loc, slot 0 — non a DMEM 0x0.**
e2056 → scrivere i 16B a `image[0x1710:0x1720]`. PMU e1882 → `image[0x3820:0x3830]`.
(Correzione a nostro errore: 0x1710 NON è "ucode_size"; le size vere sono nella geometria tag 0x18.)

**③ ⭐ Firma PRODUCTION = tag 0x3d, MAI tag 0x39 (development).**
A sera-25 avevamo invertito (credevamo 0x39=prod). Su GP107 prod-fused la BROM/ACR pretende la firma PROD → se finora
patchavamo la DEV, veniva rifiutata. **Questo è il candidato causa-radice sia del muro e2056 sia dello 0x0b del PMU.**
Usare `73f813c0…` (e2056) e `29da3971…` (PMU).

================================================================
# PARTE 3 — SEQUENZA DI LANCIO SEC2 HS (per e2056)
================================================================
Base SEC2 Pascal = 0x840000. Offset falcon-relative. (Da nvdriver gp106 + acr_bootstrap_notes.)
```
ENGINE_RESET(0x3c0) ×3
PMC bit14 clear/set
reg(+0x084) = 0x140000a1
IRQMCLR = 0xffffffff
instance-bind: reg(+0x054) = 0x407fdf78
DMEMC(0x1c0) = 0x1000000 ; carica descrittore BL 84B a DMEM 0 (correzione ①)
IMEMC(0x180) ; carica il codice loader a IMEM-top = ((hwcfg & 511) - size//256) * 256
MAILBOX0(0x40) = 0xfe
BOOTVEC(0x104) = entry << 8
CPUCTL(0x100) = 2            ; START
```
Offset: MAILBOX0 0x40, ITFEN 0x48, CPUCTL 0x100, BOOTVEC 0x104, DMATRFBASE 0x110, IMEMC/D/T 0x180/4/8,
DMEMC/D 0x1c0/4, ENGINE_RESET 0x3c0.
**Successo e2056** = PC avanza oltre 0x100 **oppure** mbox0 ≠ 0xcafebeef. (Prima: halt a PC 0x100 = rifiuto BROM.)

L'ACR HS poi avvia il PMU LS (dal WPR): CPUCTL 0x50 → BOOTVEC 0x5e00 → CPUCTL 0x52.
**Successo PMU** = niente più mbox0=0x0b (il CMAC torna). Verifica PMU vivo (riferimento GV100, da adattare):
CPUCTL PMU 0x0010a100 bit4 (HALTED) = 0.

================================================================
# PARTE 4 — RE-PROBE (read-only) dopo che e2056+PMU bootano
================================================================
È il test che DECIDE se il reclock è percorribile. Leggere (sola lettura) e vedere se NON sono più `0xbadf5040`:
```
0x137020  GPCPLL_CFG      (ENABLE bit0, LOCK)
0x137024  GPCPLL_COEFF    (MDIV[7:0], NDIV[15:8], PLDIV[20:16])   ← atteso 0x10814201 = M1/N66/PL1 = 891 MHz
0x13702c  GPCPLL_CFG2     (SDM_DIN[7:0], SDM_DIN_NEW[22:8])
0x137030  GPCPLL_DVFS0    (DFS_COEFF[6:0], DFS_DET_MAX[14:8])
0x137034  GPCPLL_DVFS1    (EN_SDM b28, EN_DFS b29, EN_DFS_CAL b30, CAL_DONE b31)
0x13703c  NDIV_SLOWDOWN   (SLOWDOWN_USING_PLL b22, EN_DYNRAMP b31)
0x1328a0  GPC_BCAST_NDIV_SLOWDOWN_DEBUG (DYNRAMP_DONE_SYNCED b24)
0x137100  SEL_VCO
```
- Se **si aprono** (valori sensati, non 0xbadf…) → GP107 è GPCPLL+DFS come previsto → **procedere al reclock (Parte 5)**.
- Se **restano gated** → il clock è PMU-owned più a fondo → serve il perf-stack PMU (ramo contingenza, vedi Parte 6).

================================================================
# PARTE 5 — RECLOCK: gm20b slide (NDIV live, glitchless)
================================================================
GP107 è **GPCPLL + DFS/SDM (famiglia gm20b)**, NON NAFLL puro (prove: COEFF legacy pulito; DVFS0/1 a 0x137030/34 =
layout gm20b; nessuna struttura NAFLL GV100 0x132a00). Ricetta autorevole: `nouveau_clk_gm20b.c` righe 280-320.

Sequenza (cambia SOLO NDIV, M/PL invariati — niente disable/re-lock = sicuro):
```
reclock(n_new, sdm_din):
  1. leggi COEFF 0x137024 ; se n_new == N_old e sdm_din invariato → fine
  2. slowdown ON:   set bit22 (SLOWDOWN_USING_PLL) in 0x13703c
  3. CFG2 "new":    scrivi SDM_DIN_NEW[22:8] = sdm_din in 0x13702c   (per down-clock a V costante: lasciare com'è)
  4. udelay(1) ; scrivi COEFF 0x137024 con il nuovo N (M e PL invariati)
  5. udelay(1) ; trigger ramp: set bit31 (EN_DYNRAMP) in 0x13703c
  6. attendi max 500µs: 0x1328a0 bit24 (DYNRAMP_DONE_SYNCED) == 1   (altrimenti timeout)
  7. CFG2 commit:   scrivi SDM_DIN[7:0] = sdm_din in 0x13702c
  8. slowdown OFF:  azzera bit22 | bit31 in 0x13703c ; readback
```
Formula: **GPCCLK = 27 * N / (M * 2^PL) / 2**. Stato M1/N66/PL1 = 891 MHz.
Esempi (M1,PL1): N44→594, N66→891(attuale), N74→999, N80→1080, N88→1188 MHz.

**Prova netta** (ordine consigliato):
1. **DOWN prima** (sicuro, nessun voltaggio): slide N66→44 (594 MHz), SDM invariato. Lanciare un job compute noto e
   **verificare che il throughput CALI** (≠ 1.000 di prima = il clock cambia DAVVERO sul percorso live — era la prova
   che mancava). Poi tornare a N66.
2. Se la discesa funziona: **UP a piccoli passi** (N74, N80…) con monitor temp/stabilità, restando entro il voltaggio
   di boot.
3. Per salire oltre il punto VF serve più Vcore: provare il **VID PWM diretto** (Parte 5b) — prima SONDARE se GP107
   espone quei registri.

## Parte 5b — Voltaggio via VID PWM diretto (NON serve PMU RPC)
Scoperta sera-73 (da nvdriver gv100_p0_boost.rs): il voltaggio si scrive **diretto in MMIO**. Prima sondare (read-only)
se `0x020340`/`0x020344` rispondono su GP107; se sì:
```
VID0_PWM_0 (0x020340) = (cur & 0xfffff000) | period        (period = 0xa0)
VID0_PWM_1 (0x020344) = (cur & 0xfffff000) | duty | 0x80000000   (bit31 = TRIGGER)
poll: VID0_PWM_1 bit31 torna a 0 (max 1000 × 10µs)
delay 2000µs (assestamento VR)
```
rail_uv ≈ 300000 + duty*1000000/period (~6.25 mV per conteggio). duty_for_ndiv: 62 fino a NDIV 160, poi
62 + (delta*2+1)/3 + 1, cap 96. ⚠️ Alzare il voltaggio **a piccoli passi** e con monitor termico; mai oltre il
necessario per il target NDIV.

================================================================
# PARTE 6 — Contingenza: se i registri restano gated (NAFLL/PMU-owned)
================================================================
Ramo meno probabile (le prove indicano GPCPLL+DFS). Mappa NAFLL puro GV100 registrata in sera-73 per riferimento:
basi NAFLL GPC 0x132a00 / XBAR 0x136400 / NVD 0x136600 / SYS 0x136e00; per-NAFLL +0x00 CTRL (ready se
(ctrl & MASK)==0x00010001), +0x58 SW_FREQ_REQ (NDIV[12:4] mask 0x1ff0 + SW_OVERRIDE 0x0c); NDIV→freq = ndiv*7500
(7.5 MHz/NDIV). In quel caso il reclock passa dal perf-stack PMU (governor + VID PWM), lift maggiore. Linux può
mappare quel ramo su richiesta.

================================================================
# RIEPILOGO AZIONE
================================================================
1. Monta e2056 con le 3 correzioni (firma PROD `73f813c0`@0x1710, descrittore BL 84B@DMEM0) + sequenza Parte 3.
2. Monta il PMU e1882 nel WPR con firma PROD `29da3971`@0x3820.
3. Boota. Leggi mbox0/PC: e2056 OK = PC>0x100/mbox0≠0xcafebeef ; PMU OK = niente 0x0b.
4. Re-probe (Parte 4) i registri clock.
5. Se aperti: gm20b slide DOWN N66→44 e verifica che il throughput cali (Parte 5).
6. Riferisci i valori letti (mbox0, PC, i 8 registri del re-probe, throughput prima/dopo) → Linux affina il resto.

File di dettaglio/prova: sera-69 (numeri e2056), sera-70 (PMU), sera-71 (slide), sera-72 (bring-up/rivalutazione),
sera-73 (mappa NAFLL + conclusione). Direttiva team in root. Nessun file cancellato/sovrascritto; blob in sola lettura.
```
