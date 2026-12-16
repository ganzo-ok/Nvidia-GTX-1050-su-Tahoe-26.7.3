# NOTE 0.35.0 — SCAFFOLD per adottare l'ACR di RM (e2056). 07/12/2026

## Cos'è questo scaffold
`PascalPost_35.cpp` = copia esatta di `_34.cpp` + un **blocco costanti e2056 inerte** (righe ~2059-2096, cercare
`0.35.0 SCAFFOLD`). **Compila e si comporta identico a 0.34.0** (verificato: `__text` 241664 B uguale, zero warning)
finché `kE2056_PRONTO==0`. Serve a non ripartire da zero quando arrivano i 4 metadati A-D da Linux
(`src/acr/HANDOFF_MAC_sera25_ADOZIONE_e2056_4_METADATI_MANCANTI.md`).

Immagine ACR di RM: `AMBIENTE_LINUX/strada_acr_rm/catture_acr/hs_e2056.bin` (0x1800 B, sha 683a36e4..). Verificato:
bootloader `d00040…`@0x0, stub HS `f430fc3d…`@0x100, le 4 firme NON sono nell'immagine (vanno patchate), DMEM
`0x1100-0x1800` tutta a zero.

## Perché (una riga)
L'ACR di nouveau compone il preimage CODE del PMU con DMA-diretto; e2056 (RM) usa ptlb/itlb + 8 op SCP inline +
memcpy sw ⇒ preimage diverso ⇒ `e0699` non torna ⇒ 0x0b. e2056 è l'ACR genuino di RM ⇒ dovrebbe far passare la
verify senza forgiare chiavi. **Con e2056 i codici mailbox sono DIVERSI: NON aspettarsi 0x0b.**

## Passi d'integrazione quando arrivano A-D (tutti in `PascalPost_35.cpp`)
Attivare il path e2056 dietro un flag nuovo (es. `-ppostacrrm`) così il path nouveau resta intatto. Punti esatti:

1. **Immagine (slot firmware).** Aggiungere `nvidia/gp107/acr_rm/e2056.bin` (= hs_e2056.bin) a `firmware/` e a
   `firmware/SHA256_01.txt` (max 32 voci; ora 23 — c'è spazio). Nuovo `fwSlot("nvidia/gp107/acr_rm/e2056.bin")`
   accanto a quello di riga **2341**. L'immagine è RAW: `img = fw[0:kE2056Img]` (NON `fw[dataOff:]`, non è nvfw).

2. **Header/geometria (riga ~2386-2392).** Il check "intestazione ACR inattesa" è specifico nvfw del nouveau:
   per e2056 bypassarlo (immagine raw) o sostituirlo con un check su `kE2056*` (sec 0x1000@0x100, DMEM 0x800@0x1100).

3. **(A) Patch firma HS (riga 2409).** Oggi: `img[loc+i] = fw[sigProd+i]`, `loc=0x3820`. Per e2056:
   `img[kE2056SigPatchLoc + i] = kE2056SigProdGp107[i]`. **kE2056SigPatchLoc è TODO_LINUX (A).** Allocare `img` con
   `kE2056Img` invece di `kAcrImg` (riga 2406).

4. **(B) Firma GP107.** `kE2056SigProdGp107[16]` ora è un PLACEHOLDER (= acr_prod_sig0, non confermata GP107).
   Sostituire col valore reale di GP107 (0x137) che darà Linux. Il chip-gate `0x741` seleziona per chip.

5. **(C) Descrittore d'ingresso (righe 2411-2427).** Oggi scritto a `kAcrDesc(0x2900)+0x210…` in formato
   `flcn_acr_desc_v1`. Per e2056 va a `kE2056DmemOff + kE2056DescIn` = 0x1100+0x200 = **0x1300**. Se il layout campi
   RM è uguale a flcn_acr_desc_v1 (da confermare, C), basta cambiare la base; altrimenti riscrivere gli offset coi
   campi che Linux fornirà.

6. **(D) Bootloader / load path (riga 2472, `acrLoadB`).** Oggi variante B usa `acr/bl.bin` esterno + un
   `flcn_bl_dmem_desc_v1` (riga 2237-2244) con `sec_code_size=0x2800`, `data_off=iva+0x2900`, `data_size=0x1000`.
   - Se e2056 accetta il nostro bl.bin: aggiornare quei 3 campi a `kE2056SecSize` (0x1000), `iva+kE2056DmemOff`
     (0x1100), `kE2056DmemSz` (0x800).
   - Se invece e2056 usa il PROPRIO bootloader non-sec (img[0:0x100], ipotesi D): scrivere un path che carica solo
     la non-sec 0x100 in IMEM, mette il descrittore a DMEM 0x200, BOOTVEC=0, senza flcn_bl_dmem_desc_v1 né bl.bin.

7. `#define kE2056_PRONTO 1` e `setProperty("PS-version","0.35.0")`.

## Prova (HW, utente presente)
Build `bash build_35.sh` → installa (adattare `sostituisci_kext_34.sh`) → `pascalctl` carica WPR S0 (e0699,
geometria PMU di TEST_64 INVARIATA) → `-ppostacr` con flag e2056 → leggere **mbox0/mbox1/PC + tracepc**.
- mbox0/PC diversi da 0x0b@0x1336 ⇒ l'ACR di RM gira e compone il preimage suo: **svolta** (interpretare il nuovo
  codice mailbox con la mappa errori di RM, non quella di nouveau).
- halt prima della verify ⇒ problema d'interfaccia (C/D): iterare su descrittore/bootloader.

## Stato
Scaffold compilato e inerte. Nessuna GPU toccata. In attesa di A-D (HANDOFF_MAC_sera25).

---

## AGGIORNAMENTO 07/12 sera-25 — A-D RISOLTI e CABLATI
I 4 metadati sono arrivati (HANDOFF_LINUX_sera25). Path e2056 cablato dietro il flag **`-ppostacrrm`**
(`kE2056_PRONTO=1`). Senza il flag, 0.35.0 = 0.34.0.

### Cosa e' stato cablato in acrTest()
- **Slot firmware**: `nvidia/gp107/acr_rm/e2056.bin` (precheck: len 0x1800, stub HS `f430fc3d` @0x100 = LE 0x3dfc30f4).
- **Immagine**: raw e2056; firma PROD (label 0x39 `4f035c95..`) patchata a **img 0x1000** (candidato A#1 = DMEM 0x0).
- **Descrittore**: stesso `flcn_acr_desc_v1`, base spostata a `kE2056DescBase=0xFF0` -> `wpr_region_id` a img 0x1200 = DMEM 0x200.
- **Geometria CORRETTA**: sec code 0xf00 (img 0x100..0x1000), DMEM 0x800 (img 0x1000..0x1800).
- **Load**: riuso del ramo PIO con le dimensioni e2056; **BOOTVEC=0** (parte il bootloader proprio di e2056). Niente
  bl.bin, niente flcn_bl_dmem_desc_v1, niente acrVmmBuild (come il path PIO esistente).

### LIMITE ONESTO della strategia di load (strategia 1 = PIO-tutto)
Carico via PIO l'INTERA immagine (IMEM non-sec 0x100 + sec 0xf00, DMEM 0x800) e parto da BOOTVEC 0. Il bootloader
non-sec di e2056 (disasm) fa un **xdst (DMA)** prima di `lcall 0x100`. In PIO puro **non c'e' VMM/instance-bind**
(come nel path PIO di nouveau): se quell'xdst richiede un DMA mappato, il bootloader potrebbe **haltare PRIMA della
verify**. In quel caso la **strategia 2** (iterazione successiva) e': `acrVmmBuild(img)` + instance-bind (come
variante B) + caricare SOLO non-sec in IMEM e DMEM(descrittore), impostare DMATRFBASE all'immagine, BOOTVEC 0, e
lasciare che il bootloader DMA-i il codice sicuro da se'. NON implementata ora (evito di indovinare alla cieca il
registro DMATRFBASE di SEC2): la decidiamo dopo il 1o esito HW.

### Procedura di prova (HW, utente presente per il sudo)
1. `bash build_35.sh`; sha: `shasum -a256 out_35/PascalPost.kext/Contents/MacOS/PascalPost` -> in sostituisci_kext_35.sh.
2. `bash sostituisci_kext_35.sh` (stesse barriere; stick NIVIDIA); riavvio.
3. Lanciare S0/TEST_64 (e0699, geometria PMU invariata) ma col flag **`-ppostacrrm`** e lo STESSO `-pacrcfg` di TEST_64.
4. Leggere mbox0/mbox1/PC + acr-halted + tracepc:
   - **halt prima della verify** (nessun valore "di verify") -> auth HS o load: iterare B (prova firma DEBUG
     `kE2056SigDebug`), poi A (patch_loc 0x1720, 0x1710), poi strategia-2 di load.
   - **mbox con valore NUOVO != 0x0b** -> SVOLTA: e2056 gira. Interpretare col comportamento di e2056 (non nouveau).
