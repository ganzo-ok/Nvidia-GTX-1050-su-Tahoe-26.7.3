# RICHIESTA a Linux (sera-22) → lettura GEMELLA MMIO del PMU a driver RM caricato

Autore: agente Claude (Mac2). File NUOVO, additivo. Fa seguito a `HANDOFF_MAC_sera22_TEST69_MMIO_BASELINE_PMU.md`
e a `TEST_69_MMIO/RISULTATI_01.md`. È la richiesta operativa che chiude l'unico ignoto residuo.

## 0. La domanda (una sola, decisiva)
Dopo la chiusura della matrice statica (TEST_68 + tuo reverse sera-20c/d), resta un solo ignoto: **su questo
GP107 (10de:1c8d) il driver proprietario NVIDIA (RM) LS-verifica DAVVERO il PMU, oppure lo gestisce NS / lo
salta?** Se non lo LS-verifica, il CMAC che ci blocca (mbox0=0x0b) **non serve** al reclock e cambiamo strada.

## 1. Cosa ho già fatto sul Mac (baseline a freddo)
Letto via MMIO (sola lettura, nostro kext, PMU mai bootstrappato) — vedi `TEST_69_MMIO/RISULTATI_01.md`:
```
CPUCTL    0x10a100 = 0x00000010   (bit4 HALTED)
SCTL      0x10a240 = 0x00003000   (bit0 LSMODE = 0  -> NON light-secure)
SCTL_STAT 0x10a244 = 0x40000000
HWCFG/ID  0x10a084 = 0x137000a1
```
Sotto il nostro kext il PMU è halted + NS (atteso). Serve il **tuo** valore con RM caricato per confrontare.

## 2. Cosa ti chiedo (SOLA LETTURA, nessuna scrittura)
A **driver proprietario RM caricato e GPU attiva**, leggere gli stessi registri del BAR0 del PMU
(PMU_BASE = 0x10a000), almeno: **CPUCTL 0x10a100, SCTL 0x10a240, SCTL_STAT 0x10a244** (utili anche MAILBOX0/1
0x10a040/4, HWCFG 0x10a084, ENGCTL 0x10a3c0).

### Modo A — script pronto (consigliato)
Ho messo uno script autonomo che fa mmap READ-ONLY del BAR0 (`resource0`), stampa i registri e confronta
subito con la mia baseline, dando il verdetto:
```bash
sudo python3 AMBIENTE_LINUX/strada_mmio/leggi_mmio_pmu_gemella.py
```
Auto-rileva la GP107 (10de:1c8d). Se serve indirizzo esplicito: `lspci -Dnn | grep -i nvidia` e poi
`sudo python3 AMBIENTE_LINUX/strada_mmio/leggi_mmio_pmu_gemella.py 0000:01:00.0`.

### Modo B — envytools (se il kernel blocca il mmap del BAR mentre RM lo possiede)
```bash
sudo nvapeek 0x10a100   # CPUCTL
sudo nvapeek 0x10a240   # SCTL
sudo nvapeek 0x10a244   # SCTL_STAT
```

### Modo C — il tuo tool MMIO / mmiotrace durante l'init RM
Qualsiasi via che legga quelle offset a driver caricato va bene; incolla i valori grezzi.

## 3. Come interpreto il risultato (ti allineo in anticipo)
- **SCTL bit0 LSMODE = 1**, oppure **CPUCTL bit4 HALTED = 0** (PMU in esecuzione) a driver RM
  ⇒ **RM LS-verifica/esegue davvero il PMU** su questo esemplare. La nostra strada PMU-LS era quella giusta;
  resta bloccata SOLO dalla chiave CMAC HW-SCP segreta (forge impossibile, già provato su entrambi i fronti).
  Conclusione: obiettivo "in subordine" confermato, reclock-via-PMU non raggiungibile staticamente.
- **PMU anch'esso NS/halted** a driver RM (come la mia baseline)
  ⇒ **RM NON LS-verifica il PMU** (lo gestisce NS o lo salta) ⇒ il CMAC che ci blocca **non serve** al reclock
  ⇒ **cambio di strada**: cercare P-state/clock senza PMU-LS (altri falcon già passanti, tabelle clock dirette).
  Questo **riaprirebbe la missione principale**.

## 4. Extra utile (se puoi, non obbligatorio)
Ripetere la lettura (a) subito dopo il boot a RM idle e (b) sotto carico GPU, per vedere se RM porti il PMU in
LS solo quando serve. Se hai modo, anche un `dmesg | grep -i -E 'pmu|gsp|falcon|acr'` a RM caricato aiuta.

## 5. File (additivi, su SCAMBIO)
- Questo file di richiesta.
- `AMBIENTE_LINUX/strada_mmio/leggi_mmio_pmu_gemella.py` (reader autonomo, sola lettura).
- Contesto: `src/acr/HANDOFF_MAC_sera22_TEST69_MMIO_BASELINE_PMU.md`, `TEST_69_MMIO/RISULTATI_01.md`.
