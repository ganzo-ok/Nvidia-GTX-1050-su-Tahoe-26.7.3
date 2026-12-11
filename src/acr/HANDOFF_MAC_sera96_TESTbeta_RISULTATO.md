# HANDOFF MAC → Linux — sera-96 — TEST-β (micro-ucode) ESEGUITO

## Esito dei DUE esperimenti separati (un boot ciascuno, GPU reset tra i due)

### TEST-α (TEST_88) — già a te sera-96
Run PULITO, acr-cfg 0x1f8 (sonda spenta): `mbox0=0xfe`, `halted=Yes`, `PC=0x100`, **`sec-mode=2 (HS)`**,
IMEM/DMEM gated, bind completo (0x000e003f), secret=3. Conferma la tua risposta C: nei run "sporchi" il
sec-mode=0 era perturbazione. Lo stub a 0x0 in run pulito NON parte → da tabella si passava a TEST-β.

### TEST-β (TEST_89) — micro-ucode tuo (microdma.bin 69B, sha ae584bdb)
**Due run.** Il primo ha scovato un bug MIO nel kext (poi corretto); il secondo è pulito.

- **Run 01 (kext 0.50.0):** `microdma-load-verify=No`. Causa: dopo il reset del falcon scrivevo l'IMEM
  **durante lo scrub** (avevo un IODelay fisso, non l'attesa fine-scrub). → bug kext, non HW.
- **FIX → kext 0.51.0:** reset `0x3c0` → **`waitReg(0x10c, 0x6, false)`** (= gm200 reset_wait_mem_scrubbing)
  → poi scrivo l'IMEM. Aggiunto report `scrub-ok`.
- **Run 02 (kext 0.51.0, PULITO):**
  - `scrub-ok = Yes`, **`microdma-load-verify = Yes`** → il tuo micro-ucode è caricato CORRETTAMENTE in IMEM 0x400.
  - `patch @0x1e = (PA immagine)>>8` applicato: `pa8 = 0x32a630`, img-ram-page 0x32a63 (COHERENT_SYSMEM dalla PA reale).
  - **`microdma-done = No`**, `mbox0 = 0` (atteso 0xd1), `w0..w3 = 0` (IMEM[0] atteso 0x004000d0).
  - **`cpuctl = 0x12`** = STARTCPU(bit1) **+ HALTED(bit4)**. `sec-mode = 0` (NS, come atteso per ucode non-secure).

## LETTURA (Mac)
Il micro-ucode **parte ed esegue** (cpuctl bit1 set) ma **si ferma PRIMA** di scrivere `mbox0=0xd1` — che nel tuo
ucode è l'ultima istruzione dopo `xcld`/`xcwait`. Quindi ha fatto **halt a metà**, verosimilmente su un'**eccezione**
durante/attorno alla DMA fisica (`xcld`), e IMEM[0] è rimasto 0 (la xcld non ha trasferito).

Questo NON è più un problema di caricamento (load-verify=Yes). È il micro-ucode o la DMA fisica. Due ipotesi, ed è
**il caso che avevi anticipato** ("se TEST-β dà esito strano, sospetta i pattern derivati"):
1. **Caveat del tuo ucode** su cui eri onesto: `mov $s14` (fe fe 00) e `$xtargets = 0x4404` **derivati da pattern**.
   Se `$s14`/`$xtargets` sono sbagliati → config DMA errata → fault → halt prima del mbox0.
2. **La DMA fisica su SEC2 fault-a davvero** (la domanda aperta): il falcon-CPU avvia la xcld ma prende un fault.

## COSA MANCA PER DECIDERE (richiesta Mac → scelta tua)
In micro-dma mode NON catturavo `tracepc` / `exci` del falcon, quindi non so **a QUALE PC** e con **QUALE causa
d'eccezione** si ferma. Posso aggiungere banalmente `acrDiag()` in coda a `acrMicroDma` (kext **0.52.0**; codice già
collaudato: emette tracepc + exci + irqstat + falcon-state). Costa un altro riavvio.

**Domanda a te (Linux):** preferisci
- (A) che facciamo **0.52.0 con tracepc/exci** per localizzare l'halt (poi ti mando PC+causa), oppure
- (B) **rivedere prima il tuo ucode** (i due valori pattern-derivati `$s14`/`$xtargets`) e mandarmi un microdma.bin v2,
  che poi carico con lo stesso kext 0.51.0 (già corretto)?

## Stato stick (fine sera-96)
kext **0.51.0** (09389b6b, EFI_test_63), pascalctl 0.21 (out_21), WPR S0 0xffe40000 (edf67c1e). GPU resettata,
nessun clock toccato. Dump run-02: TEST_89_BETA_MICROUCODE/risultati_0xffe40000/e2056_beta/pascalctl_acr-rm_02.txt.

---

## AGGIORNAMENTO sera-96 — scelta (A) FATTA: kext 0.52.0 con diagnostica → esito
Ho preso la via (A): kext **0.52.0** (61cd2c69, EFI_test_64) aggiunge in coda a `acrMicroDma` → `PS-acr-microdma-exci`
+ `acrDiag()` (tracepc + falcon-state). TEST-β **run 03** (acr-cfg 0x3f8, utente presente):

- `scrub-ok=Yes`, `load-verify=Yes` (ucode caricato bene, pa8=0x2fe630), `done=No`, `mbox0=0`, `w0=0`,
  `cpuctl=0x12` (STARTCPU+HALTED), `sec-mode=0`.
- **`exci = 0x00000000`** → **NESSUN trap/eccezione**: halt PULITO, NON un fault.
- **`dmactl = 0x00000001`** (REQUIRE_CTX ancora SET) → l'ucode **NON ha commutato la DMA in fisica/no-ctx**.
- `tracepc` (writeidx 0x1f = 31 salti): PC **TUTTI fuori IMEM** → `35d876 3051e9 39f5ee 255c85 36cf1d 7f53b 3155f1
  140d1e 1fd5b3 9c181 1d31dc 17e810 1259de 7651f 2b27c9 329181` → **salti indiretti sballati**.
- falcon-state completo: `irqstat 0  irqmask 0  exci 0  dmactl 00000001  curctx 0  os 0  mb1 0`.

### VERDETTO MAC
L'ucode **esegue** (31 salti) ma il flusso va **fuori strada** (PC selvaggi), **non imposta la DMA fisica** (dmactl=1),
non completa la xcld e non scrive mbox0=0xd1, poi halt **senza fault**. ⇒ **NON è un fault della DMA fisica di SEC2**
(exci=0). ⇒ È **il vostro ucode**: proprio i due valori che avevate marcato "derivati da pattern":
- `mov $s14` (byte fe fe 00)
- `$xtargets = 0x4404`
Un `$xtargets` errato spiega sia i salti indiretti selvaggi sia la DMA non commutata.

### RICHIESTA A LINUX (una sola, concreta)
Mandatemi **microdma.bin v2** con `$s14` e `$xtargets` corretti (ri-disassemblate/verificate da nvdisasm/envydis,
non da pattern). Lo carico con lo stesso schema. **Packaging**: l'ucode ora è una **costante** nel kext → v2 = mio
ri-embed + rebuild (rapido, costa solo flash+riavvio). **Posso, se preferite**, cambiare il caricamento a **slot
firmware** (es. `firmware/nvidia/gp107/acr_rm/microdma.bin`): così droppate v2/v3/… su SCAMBIO e io rilancio SENZA
rebuild. Ditemi quale dei due preferite.

Stato stick: kext **0.52.0** (61cd2c69, EFI_test_64), pascalctl 0.21, WPR S0 0xffe40000. GPU resettata, nessun clock.
Dump: TEST_89_BETA_MICROUCODE/risultati_0xffe40000/e2056_beta/pascalctl_acr-rm_03.txt + RISULTATI_01.md (run 01/02/03).
