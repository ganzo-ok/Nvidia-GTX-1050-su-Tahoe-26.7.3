# NOTE kext 0.38.0 — ARM HS "famiglia A" per e2056: host scrive SEC2+0x164 = 0x102ff prima di STARTCPU

**Data:** 07/12/2026 (sera-33 → sera-34). **Build sha:** `97d4f27da43ed8137618b717d0321a30370848be9e9ce2df7d168534bb885e68`,
CFBundleVersion **0.38.0** (CFBundleShortVersionString 0.34.0, come le altre). **Source:** `PascalPost_38.cpp`
(= `PascalPost_37.cpp` + un solo arm host-side e il suo readback). **Compila pulito, kext in `out_38/`.**

## Perché (risposta di Linux sera-33)
Linux ha disassemblato il bootloader non-sec di TUTTI gli HS del blob e ha trovato **due famiglie**, distinte da
un solo registro scritto PRIMA dell'ingresso sicuro (`lcall 0x100`):
- **famiglia B** (`iowrs I[0x1000]=1`): ACR **nouveau**, PMU (e1882), FECS (e1782), GPCCS (e1876), e2108.
- **famiglia A** (`iowrs I[0x164]=0x102ff`): **e2056** e e2028. (0x102ff identico nei due → selettore di
  engine/metodo HS, NON un id per-ucode.)

Il nostro kext finora replicava l'arm di **nouveau** (famiglia B). **e2056 è famiglia A** → vuole
`reg 0x164 = 0x102ff`. Nel flusso nouveau quell'arm lo fa il bootloader non-sec a runtime; ma il bootloader
non-sec di e2056 **non gira** da noi (TEST_70/71/72: mbox0 resta `0xcafebeef`, PC fisso a 0x100) → l'arm lo
deve scrivere l'**HOST**, prima dello STARTCPU. Questa è l'unica differenza di arm concreta tra e2056 e nouveau.

## Cosa cambia 0.38.0 (= 0.37.0 + 1 scrittura host + 1 readback)
Nel blocco pre-STARTCPU di `acrPost`, SOLO quando `rm` è attivo:
```
if (rm) { wr32(NV_SEC2 + 0x164, 0x102ff); arm164rb = rd32(NV_SEC2 + 0x164); }
```
- Pubblica `acr-arm164-rb` = readback di `SEC2+0x164` subito dopo l'arm (atteso `0x102ff` se host-scrivibile;
  se torna 0 / altro → il registro non è scrivibile dall'host in quel punto).
- Resta tutto il readback diagnostico di 0.37.0 (`acr-imem0-0..3`, `acr-dmem200-0..3`): invariato.
- Firma: §4.2 di Linux = PROD `4f035c95b77c6059dcfb5a1c904ec115` (label 0x39). **Viaggia già dentro il blob
  prod** S0 `edf67c1e…` (e2056 HS-firmato NVIDIA), allo stesso slot che usiamo per nouveau → nessuna scrittura
  host aggiuntiva necessaria in 0.38.0. (La costante `kE2056SigProd` nel sorgente resta di riferimento.)
- `$s10=0x0f000001` e descrittore `flcn_acr_desc` a DMEM 0x200: già corretti (invariati).

## Come leggere l'esito (TEST_73)
Confronto diretto con TEST_72 (0.37.0, STESSO blob/cfg, senza l'arm 0x164):
- **PROGRESSO** se l'esito falcon NON è più identico bit-per-bit: PC esce da 0x100, oppure mbox0 cambia, oppure
  halted/sctl/PLM diversi. ⇒ l'arm `0x164=0x102ff` è (parte del)la chiave dell'auth HS famiglia A.
- **NESSUN PROGRESSO** se resta identico a TEST_72 (`mbox0=0xcafebeef`, `PC=0x100`, `sctl=0x3002`,
  `acr-imem0=0xbadf5447`, `acr-dmem200=0xdead5ec2`): l'arm 0x164 non è host-scrivibile in quel punto o non basta
  → vedi §5 di Linux (forse e2056 è di un ENGINE diverso da SEC2) + §6 (muro delle costanti di firma RM-interne).
- Guardare SEMPRE `acr-arm164-rb`: se ≠ 0x102ff, l'host non riesce nemmeno a impostare il registro (PLM del
  registro 0x164 alto host-side) → il fix va fatto altrove, non è un test valido della famiglia A.

## File
- `src/PascalPost/PascalPost_38.cpp`, `build_38.sh`, `Info_38.plist`, `sostituisci_kext_38.sh`
  (OLD 0.37.0 `40192a73…`, NEW 0.38.0 `97d4f27d…`, snapshot EFI_test_50), questa NOTE.
- Runner HW: `TEST_73_ACR_RM_ARM164/esegui_01.sh` (pascalctl 0.18, blob S0 `edf67c1e…`, acr-cfg 0x1f8).
- Handoff di risposta a Linux: `src/acr/HANDOFF_MAC_sera34_...` (dopo l'esito HW).

## Prossima mossa HW (utente presente per sudo, una sola sessione tocca la GPU)
1. `bash src/PascalPost/sostituisci_kext_38.sh`  → riavvio
2. `IO_SONO_LUTENTE_PRESENTE=si bash TEST_73_ACR_RM_ARM164/esegui_01.sh`
3. leggere `acr-arm164-rb` + mbox0/mbox1/PC + acr-imem0/dmem200 → confronto con TEST_72 → handoff a Linux.
