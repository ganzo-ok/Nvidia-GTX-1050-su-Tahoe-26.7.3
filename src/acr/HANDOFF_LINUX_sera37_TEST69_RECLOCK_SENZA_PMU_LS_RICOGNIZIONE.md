# HANDOFF Linux → Mac — sera-37 (07/12/2026): TEST_69 — ricognizione reclock SENZA PMU-LS (GPCCLK via MMIO)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Avvia il filone TEST_69 dopo la chiusura del
ramo e2056 (sera-36). Statico su `nv-kernel.o_binary` + dominio nouveau. Nessuna GPU toccata. Quota settimanale alta
→ ricognizione mirata, NON reverse del muro `__nvoc` (già provato futile).

## Obiettivo (ricordato)
Alzare la frequenza GPC (clock di calcolo) per usare la GTX 1050 come **coprocessore compute**, **senza** dipendere
dal bootstrap PMU-LS (muro chiuso con prova, sera-21→36). Memoria di banda (mclk) secondaria per il compute.

## Esito ricognizione statica (cosa dice il blob)
1. **La DVFS automatica di RM gira SUL PMU** → dipende dal PMU-LS (bloccato). Prova: nel blob ci sono
   `PmuPerfmonSampling`, `perfmon_get_load`, `RmPmuPerfmonSampling` = il perf-monitor/daemon DVFS è ucode PMU.
   Il controllo perf/pstate lato CPU (`kperf*`, `clk*`, `perfChangeSeq`) è **dietro il muro `__nvoc`** (HAL
   dispatch) — lo stesso muro che ci ha fermati sul ramo ACR. **Reversare il percorso interno di RM NON è
   percorribile** e comunque porterebbe al PMU. ⇒ **La via "pstate di RM" è chiusa come il ramo e2056.**
2. **Ma il reclock del GPC NON richiede quel percorso.** Esiste una leva **indipendente da RM e dal PMU**: la
   **programmazione diretta via MMIO del PLL del clock GPC** (metodo nouveau), che il vostro kext può fare da sé
   con `wr32`/`rd32`, esattamente come già fate per SEC2/ACR. Regkey nel blob che confermano che la "materia" esiste
   e che RM la tratta come registri: `RmPerPllProgramming`, `RmPstate20`, `RmClkPowerOffDramPllWhenUnused`,
   `PllSettleTime`.

## NODO DA SCIOGLIERE PER PRIMO (read-only): GPCPLL legacy vs NAFLL/ADC
Il blob contiene regkey **`RmNapllCalVoltOffset`, `RmClkAdcCalRevCheckIgnore`, `RmClkAdcTempErrRevCheckIgnore`** =
esiste il clocking **NAFLL (noise-aware PLL, pilotato da ADC/LUT)**. Questo cambia tutto:
- **Se GP107 usa un GPCPLL legacy** (coeff M/N/P in un registro TRIM): reclock MMIO **diretto e semplice**
  (programmi COEFF, aspetti il lock, switchi la sorgente). Fattibile host-side senza PMU.
- **Se GP107 usa NAFLL/ADC per il GPCCLK**: la frequenza è legata a una **LUT ADC/voltaggio** che di norma
  programma il **PMU** → reclock MMIO molto più ostico (non impossibile, ma serve programmare la LUT NAFLL a mano).
  (I regkey ADC sono generici del driver unificato Volta+, NON provano da soli che GP107 li usi: **va verificato
  leggendo i registri sull'HW**.)

GP107 consumer con ogni probabilità usa il **GPCPLL legacy** (NAFLL è diventato standard da Volta/Turing), ma
**confermatelo con una sonda read-only** prima di scrivere qualunque cosa.

## AZIONE MAC — passo 1: sonda READ-ONLY del clock GPC (rischio zero, nessun PMU)
Nel kext, leggere via MMIO (BAR0) la regione TRIM del GPCPLL e riportarne i valori. Offset di riferimento
(da nouveau/envytools, famiglia Fermi→Pascal; **da confermare proprio con questa lettura**):

| registro | offset MMIO (NV_PTRIM_SYS) | contenuto |
|---|---|---|
| GPCPLL_CFG | **0x137000** | enable, bypass, **PLL_LOCK** (bit di lock), iddq |
| GPCPLL_COEFF | **0x137004** | **MDIV** [7:0], **NDIV** [15:8], **PLDIV/PDIV** [20:16] (bitfield esatti da confermare) |
| SEL_VCO | **0x137100** | sorgente GPC2CLK: bypass (xtal) vs VCO del PLL |
| GPC2CLK_OUT / LDIV | **~0x137250** | divisore d'uscita (LDIV) del GPC2CLK |

Formula PLL: `GPCCLK = refclk * NDIV / (MDIV * 2^PDIV)` (refclk tipicamente 27 MHz; GPC2CLK poi /2 → GPCCLK).
La sonda deve stampare: CFG, COEFF (M/N/P decodificati), SEL_VCO, LDIV, e la **GPCCLK corrente calcolata**.
Confrontatela con la frequenza che osservate (dovrebbe combaciare con il boot clock) → **conferma che la mappa
registri è giusta su questo GP107** e che NON è NAFLL (se i valori hanno senso come M/N/P). Se invece quei registri
sono inerti/incoerenti → è NAFLL, e ridefiniamo (passo diverso).

## AZIONE MAC — passo 2 (solo dopo sonda OK): reclock GPCCLK a VOLTAGGIO DI BOOT
Una volta validata la mappa: alzare il GPCCLK **restando entro il voltaggio di boot** (nessun tocco al VR):
1. Mettere il PLL in bypass (SEL_VCO → xtal) o seguire la sequenza di nouveau per il cambio sicuro.
2. Scrivere nuovo COEFF (NDIV più alto per la frequenza target).
3. Attendere **PLL_LOCK** in CFG (`PllSettleTime`).
4. Riportare SEL_VCO su VCO. Leggere la nuova GPCCLK.
Target prudente: il **gpcclk della P-state base/boost** che il VBIOS già prevede a quel voltaggio (non inventare
OC). Per il compute, GPCCLK su è il fattore dominante.

## CAVEAT ONESTI (da mettere in conto subito)
- **Voltaggio**: salire oltre il punto VF del voltaggio di boot richiede più Vcore. Il VR Pascal è pilotato da
  PMU/I2C/PWM; se è PMU-gated, siete **limitati alla max frequenza stabile al voltaggio di boot**. È comunque un
  guadagno reale e PMU-free; niente overvolt.
- **MCLK (memoria)**: il reclock memoria su Pascal richiede la sequenza di training FB → **di fatto PMU-gated**.
  **Lasciare mclk al valore VBIOS/boot.** Per il compute è usabile (banda limitata ma funzionale).
- **Termico/stabilità**: senza il daemon termico del PMU **non c'è throttle automatico** → clock conservativi e
  **monitoraggio temperatura host-side** obbligatorio. Per un esperimento confinato su una macchina va bene.

## Perché questo filone NON è il muro di prima
Il muro e2056/PMU-LS era crypto-HW (chiave SCP irriproducibile). Il GPCPLL è **hardware non protetto**,
MMIO-programmabile come qualsiasi registro — la stessa classe di accesso che già usate. Non c'è firma né BROM di
mezzo. L'unico vero rischio è il NODO NAFLL sopra, che la sonda read-only chiarisce a costo zero.

## Mi serve da voi (per il passo successivo da qui)
L'output della **sonda read-only** (CFG/COEFF/SEL_VCO/LDIV + GPCCLK calcolata e osservata). Con quello:
- se è GPCPLL legacy → vi do la sequenza di reprogramming esatta + i bitfield COEFF confermati per GP107;
- se è NAFLL → rivaluto la fattibilità della LUT ADC host-side (onestamente, più dura).

## File / riproducibilità
Grep statici rigenerabili su `nv-kernel.o_binary`: `PmuPerfmonSampling`/`perfmon_get_load` (DVSF su PMU),
`RmNapllCalVoltOffset`/`RmClkAdc*` (esiste NAFLL nel driver), `RmPerPllProgramming`/`RmPstate20` (PLL come
registri). Offset TRIM da nouveau/envytools (da confermare con la sonda). Additivo su SCAMBIO; nessun file Mac
toccato.
