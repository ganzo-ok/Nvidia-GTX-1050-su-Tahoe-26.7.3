# NOTE kext 0.37.0 — DIAGNOSTICO: readback post-halt di IMEM[0..0x10] e DMEM[0x200..0x210]

**Data:** 07/12/2026 (sera-31). **Build sha:** `40192a734123bb2138924a26f72e396e66a6f9a1bb039701b77d2fafad51586c`,
CFBundleVersion **0.37.0**. **Source:** `PascalPost_37.cpp` (= `PascalPost_36.cpp` + un blocco di sole letture).

## Perché
TEST_70 (PIO) e TEST_71 (VMM+instance-bind) danno lo **stesso** esito: `mbox0=0xcafebeef` intatto, `PC=0x100`,
halted. Il bootloader non-sec di e2056 (che a offset 0x48 scrive `I[0x40]=1`=mbox0) **non gira**. Statico tutto
combacia col flusso nouveau che autentica (bind OK, descrittore allineato campo-per-campo, `$s10=0x0f000001`
corretto, bl generico che fa `call 0`). Il mistero non è risolvibile per via statica: serve guardare lo stato del
falcon **dopo** l'halt.

## Cosa aggiunge (SOLO letture, zero rischio, nessun cambio al modello di load)
Nel blocco post-halt di `acrPost` (subito dopo la rilettura di mbox0/mbox1, prima di `acrDiag`), 0.37.0 rilegge:
- **IMEM[0..0x10]** via IMEMC/IMEMD in read-mode (bit25): `wr32(NV_SEC2+0x180,(1<<25)|0)` poi 4× `rd32(NV_SEC2+0x184)`
  (la lettura auto-incrementa l'indirizzo, come già fa il verify di load). Pubblicate come `acr-imem0-0..3`.
- **DMEM[0x200..0x210]** via DMEMC/DMEMD: `wr32(NV_SEC2+0x1c0,(1<<25)|0x200)` poi 4× `rd32(NV_SEC2+0x1c4)`.
  Pubblicate come `acr-dmem200-0..3`.

Il blocco gira per qualunque path (è dentro il `if(!fail)` già esistente); con e2056 è ciò che ci interessa.

## Come leggere l'esito (TEST_72)
- `acr-imem0-0 == 0x004000d0` (little-endian dei primi byte `d0 00 40 00` del bootloader non-sec e2056)
  ⇒ **il DMA del bl HA caricato il bootloader a IMEM 0**, ma non viene eseguito (mbox0 intatto): il problema è
  nell'**avvio/chiamata** del non-sec o un **autoboot** che preempta prima del `call 0`. La leva torna su
  firma/registri BROM (α sera-26) o sull'ordine STARTCPU vs auth.
- `acr-imem0-0 == 0` / garbage ⇒ **il DMA del bl NON ha caricato il non-sec** (xcbase/VMM errati per e2056):
  l'immagine non è dove il bl la legge. Leva = geometria DMA / DMAIDX / posizione immagine nella VMM.
- `acr-dmem200-0..3` == inizio del nostro `flcn_acr_desc` (wpr_region_id=1…) ⇒ il DMA dati ha funzionato.

## Nota cosmetica
`PS-acr-variant` stampa ancora "PIO, bootvec 0" (stringa statica non aggiornata): il path realmente eseguito con
`-ppostacrrm` + `kRm36_VIAVMM=1` è la VMM (lo provano bind-stat/img-ram-page/curctx). Non tocca la diagnosi.

## File
- `src/PascalPost/PascalPost_37.cpp`, `build_37.sh`, `Info_37.plist`, `sostituisci_kext_37.sh`
  (OLD 0.36.0 `3e2c802b…`, NEW 0.37.0 `40192a73…`, snapshot EFI_test_49), questa NOTE.
- Runner HW: `TEST_72_ACR_RM_DIAG/esegui_01.sh` (pascalctl 0.18, blob S0 `edf67c1e…`, acr-cfg 0x1f8).

## Prossima mossa HW (utente presente per sudo)
1. `bash src/PascalPost/sostituisci_kext_37.sh`  → riavvio
2. `IO_SONO_LUTENTE_PRESENTE=si bash TEST_72_ACR_RM_DIAG/esegui_01.sh`
3. leggere `acr-imem0-0..3` + `acr-dmem200-0..3` oltre a mbox0/PC → handoff a Linux con la discriminazione sopra.
