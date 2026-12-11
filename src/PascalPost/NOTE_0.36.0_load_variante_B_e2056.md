# NOTE 0.36.0 — e2056 col MODELLO DI LOAD della variante B. 07/12/2026 (sera-28)

## Cosa cambia rispetto a 0.35.0
0.35.0 caricava l'ACR di RM (e2056) via **PIO-preload** del codice sicuro (bit28) con BOOTVEC 0. TEST_70 → halt a
PC 0x100, mbox0 intatto (0xcafebeef). Diagnosi (vedi `src/acr/HANDOFF_MAC_sera28_*` e `TEST_70_ACR_RM/RISULTATI_01.md`):
- `I[0x40]`==MAILBOX0 → mbox0 intatto ⇒ **il bootloader non-sec di e2056 NON gira** (ramo i): la BROM entra nel
  blocco sicuro senza passare dal bootloader → auth fallisce → halt 0x100.
- Perché non gira: il percorso che AUTENTICA nouveau (variante B) usa **VMM + instance-bind** e **non pre-carica** il
  codice sicuro (lo DMA il bootloader generico). Il PIO-preload con bit28 lo scavalca.

**0.36.0 (`kRm36_VIAVMM=1`)** carica e2056 col **modello della variante B**:
- `acrVmmBuild(img, kE2056Img)` costruisce la VMM nostra e mappa l'immagine e2056 (0x1800).
- `acrLoadRm()` = come `acrLoadB` ma con descrittore `flcn_bl_dmem_desc_v1` a **geometria e2056**:
  non-sec `0/0x100` (= il bootloader proprio di e2056), sec `0x100/0xf00`, **entry 0**, data `0x1000/0x800`.
- BOOTVEC = al **bootloader generico** `acr/bl.bin` (kBlTag<<8), che DMA l'immagine e2056 dalla VMM e salta a entry 0.
- A entry 0 gira il **bootloader di e2056**, che fa il suo setup (`iowrs I[0x164]=0x102ff`, copia descrittore DMEM
  0x200→0x710, `xdst`, `$s10=0x0f000001`) e `lcall 0x100` → BROM. Niente PIO-preload ⇒ niente autoboot.

Senza il flag `-ppostacrrm`, 0.36.0 è identico a 0.34.0/0.35.0. Build sha binario
`3e2c802bc655ec1234a99cf030f48b9a35491a57d1ecc31eea7f2b8b72803574`. Fallback: `kRm36_VIAVMM 0` → vecchio PIO di 0.35.

## Cosa resta da confermare con Linux (handoff sera-28, Q1-Q3)
- **Q1**: il bootloader generico `acr/bl.bin` (gp102) è il loader giusto anche per e2056? (lo assumiamo: è lo
  standard Pascal). Se RM usa un bl diverso per e2056, cambiare solo il `bl` passato ad acrLoadRm.
- **Q2**: ruolo dell'xdst del bootloader e2056 (store del descrittore) — con l'instance-bind che facciamo dovrebbe
  funzionare come in variante B.
- **Q3**: conferma che pre-caricare blocchi sicuri con bit28 innescava l'autoboot (motivo del fallimento 0.35).

## Prova (HW, utente presente per il sudo)
1. `bash build_36.sh` (già fatto, sha sopra).
2. `bash sostituisci_kext_36.sh` (stesse barriere; stick NIVIDIA; snapshot EFI_test_48); riavvio.
3. `IO_SONO_LUTENTE_PRESENTE=si bash TEST_71_ACR_RM_VMM/esegui_01.sh` (pascalctl 0.18, `test acr-rm`, blob S0, acr-cfg 0x1f8).
4. Leggere mbox0/mbox1/PC + acr-halted + tracepc + bind-stat:
   - **bind-stat valorizzato (es. 0x...5.../0x0) e PC che si SPOSTA oltre 0x100** → il bootloader e2056 gira: SVOLTA.
     Se mbox0=1 a un certo punto = ha eseguito `I[0x40]=1` (bootloader partito). Interpretare poi coi codici e2056.
   - **ancora halt a 0x100 / mbox0=0xcafebeef** → o Q1 (bl sbagliato) o altro: tornare a Linux con bind-stat e PC.
   - **bind-stat che non raggiunge 5/0** → problema di instance-bind (VMM): riportare l'errore `load-verify`.
