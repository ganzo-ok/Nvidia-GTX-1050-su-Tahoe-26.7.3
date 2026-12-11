# HANDOFF Linux → Mac — sera-71 (09/12/2026): RICETTA RECLOCK completa — NDIV dynamic-ramp (gk20a slide)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Quarta porta. Fonte: sorgente nouveau GIÀ in casa
(`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/headers_nvidia_open/nouveau_clk_gk20a.{h,c}`). Il crate nvdriver
`nv_rs_core` è risultato un vicolo cieco (Rust generato/offuscato, AST non leggibile) → abbandonato (riconoscere
presto la strada sbagliata). La ricetta autorevole è nouveau.

## Registri (base GPCPLL desktop GP107 = 0x137020; da confermare col re-probe post-ACR, vedi §fine)
| nome | offset desktop GP107 | campi |
|------|----------------------|-------|
| GPCPLL_CFG | **0x137020** | ENABLE bit0, LOCK (lock raggiunto), LOCK_DET_OFF |
| GPCPLL_COEFF | **0x137024** | **MDIV[7:0], NDIV[15:8], PLDIV[20:16]** |
| GPCPLL_NDIV_SLOWDOWN | **0x13703c** | **SLOWDOWN_USING_PLL bit22, EN_DYNRAMP bit31**, NDIV_LO[7:0], NDIV_MID[15:8] |
| GPC_BCAST_NDIV_SLOWDOWN_DEBUG | **0x1328a0** (base 0x132800+0xa0, NON shiftato) | **DYNRAMP_DONE_SYNCED bit24** |
| SEL_VCO | 0x137100 | sorgente GPC2CLK (VCO vs bypass) |
| GPC2CLK_OUT | 0x137250 | divisore d'uscita |

Formula: `GPCCLK = ref * NDIV / (MDIV * 2^PLDIV) / 2` (ref ≈ 27 MHz; il /2 è GPC2CLK→GPCCLK). Stato attuale letto
a TEST_69: COEFF 0x137024 = 0x10814201 → M=1, N=66, PL=1 → **891 MHz** (boot clock del 1050).

================================================================
## ⭐ SEQUENZA RECLOCK LIVE (gk20a_pllg_slide) — cambio NDIV a caldo, SENZA disable/re-lock
================================================================
È la via SICURA (glitchless dynamic ramp): cambia SOLO l'NDIV, lasciando M e PL invariati. Niente bypass, niente
disable del PLL, niente rischio hang da re-lock. Per salire/scendere di frequenza a **voltaggio di boot**.

```
reclock_ndiv(n_new):
  1. leggi COEFF (0x137024) → M, N_old, PL ; se n_new == N_old → fine (niente da fare)
  2. ENTRA in slowdown:  mask(0x13703c, bit22 SLOWDOWN_USING_PLL = 1)
  3. udelay(1)
  4. scrivi COEFF (0x137024) con M, **N=n_new**, PL invariati   (write_mnp)
  5. udelay(1)
  6. TRIGGER ramp:  mask(0x13703c, bit31 EN_DYNRAMP = 1)
  7. ATTENDI (max 500 µs): 0x1328a0 bit24 DYNRAMP_DONE_SYNCED == 1   (else timeout)
  8. ESCI da slowdown:  mask(0x13703c, bit22 | bit31 = 0)   (azzera entrambi)
  9. read-back 0x13703c
```
(Sorgente: `nouveau_clk_gk20a.c` righe 212-254, verbatim nella nostra copia durevole.)

Per cambi di M o PL (non solo N) serve `gk20a_pllg_program_mnp` (disable → write → enable + wait LOCK su CFG bit
LOCK, 300 µs) = più invasivo, NON necessario per il reclock a voltaggio di boot. **Usare SOLO lo slide (N).**

### Esempi di target (M=1, PL=1, ref 27 MHz → GPCCLK = 27*N/2)
- N=66 → 891 MHz (attuale/boot) · N=74 → 999 MHz · N=80 → 1080 MHz · N=88 → 1188 MHz · N=96 → 1296 MHz.
- **Cap onesto**: oltre il punto VF del voltaggio di boot serve più Vcore (voltaggio = via PMU, più dura). Restare
  entro il clock stabile a V-boot. Per DOWN-clock nessun limite di voltaggio. Salire va fatto a piccoli passi di N
  con verifica stabilità/temp (niente throttle automatico senza PMU perf).

================================================================
## IL NODO che abilita tutto: i registri sono priv-gated finché l'ACR non boota
================================================================
A TEST_78/79 0x13703c e 0x137250 leggevano `0xbadf5040` (priv-gated all'host). IPOTESI FORTE (sera-69): sono gated
perché il **secure-boot ACR/PMU non era completato**. nvdriver fa questo stesso reclock via **MMIO diretto** perché
ha finito il bring-up. ⇒ **Ordine corretto**: (1) far autenticare e2056 + bootare il PMU con le firme PROD giuste
(handoff sera-69/70); (2) ri-sondare 0x137024/0x13703c/0x1328a0: se NON più 0xbadf5040 → **eseguire lo slide**.

## DA FARE lato Mac (dopo che e2056+PMU bootano)
1. Re-probe read-only: 0x137020, 0x137024, 0x13703c, 0x1328a0, 0x137100. Confermare offset desktop e che NON
   faultano più.
2. Leggere COEFF 0x137024 → confermare M=1,N=66,PL=1 (891 MHz).
3. **Slide di prova DOWN** (sicuro): n_new=44 → 594 MHz, con la sequenza sopra; verificare che il throughput CALI
   (prova che il clock live cambia davvero, stavolta non 1.000). Poi tornare a 66.
4. Se ok, slide UP a piccoli passi (74, 80…) con monitor temp/stabilità, entro V-boot.

## Nota onesta
La sequenza è autorevole (codice nouveau di produzione). Gli OFFSET desktop (base 0x137020) vanno riconfermati col
re-probe post-boot (a freddo 0x137020 ENABLE=0 e tutto gated; la mappa Tegra base 0x137000 è shiftata +0x20 sul
desktop per CFG/COEFF/NDIV_SLOWDOWN, mentre SEL_VCO/GPC2CLK_OUT/GPC_BCAST sono assoluti). Il bit DYNRAMP_DONE a
0x1328a0 è il segnale di completamento da attendere. File durevoli: `mappa_clock_gp107/headers_nvidia_open/`.
Nessun file cancellato/sovrascritto; sola lettura.
```
