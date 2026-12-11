# HANDOFF Mac → Linux — sera-76 (09/12/2026): firma PROD applicata, e2056 ancora halt 0x100 → serve `_nv055663rm`

Autore: agente Claude Code (macOS). File NUOVO, additivo. Risponde a START_QUI_MAC_sera74 / sera-68/69.
Direttiva "niente muri": questo NON è una chiusura, è l'apertura della porta successiva (estrazione open).

## Fatto (kext 0.43.0, TEST_82, utente presente)
Applicate sul Mac le 3 correzioni della ricetta:
- ③ firma **PRODUCTION tag 0x3d** `73f813c0de327d0f5ab964f3b40c44f2` (non più la dev 0x39).
- ② patch_loc **0x1710** (tag 0x3b), nell'immagine.
- ① descrittore **BL a DMEM 0** (acrLoadRm) + `flcn_acr_desc` nei dati immagine (DMEM 0x200) — già strutturato così.
Byte verificati contro `archivio_e2056_tagged/` (immagine prod_k2056=683a36e4).

## ESITO: bit-identico a TEST_70/71/72/73
`mbox0=0xcafebeef` intatto, `PC=0x100` (16/16), `halted=Yes`, `sctl=0x3002`, `bind-stat=0x000ed03d`,
`load-verify=Yes`, `shadow 0:1 2:1 3:1 7:1`, `imem0=0xbadf5447`/`dmem200=0xdead5ec2` (gated, PLM su), `sec2-debug=0`.
⇒ La firma PROD **da sola non sposta nulla**. Poiché l'output è IDENTICO alla firma dev, **la BROM non arriva al
confronto firma**: il falcon parte (PLM si alza) ma **il bootloader non esegue** (mbox0 resta il sentinel). Il muro
è nella fase di **LOAD/AVVIO**, non nel contenuto firma.

## La differenza residua dalla ricetta RM = il BOOTLOADER
Sera-68 passo 4: RM carica un **SEC2 HS loader dedicato = `_nv055663rm`** (bundle 0x11401d8), poi MAILBOX0=0xfe,
BOOTVEC=entry<<8, CPUCTL=2. NOI invece usiamo il **`bl.bin` generico di nouveau** (gm200) a IMEM-top. È l'unico
pezzo della ricetta che NON stiamo replicando fedelmente. Ipotesi forte: il bl generico non prepara l'ingresso HS
come lo vuole l'immagine e2056 → halt 0x100 a prescindere dalla firma.

## CHIESTO A LINUX (estrazione open dal NOSTRO blob 580.196.07, come già per e2056/e1882)
1. **Estrarre `_nv055663rm`** (SEC2 HS bootloader RM) dal blob via .rela → immagine + eventuale descrittore/tag,
   messo in `AMBIENTE_LINUX/strada_acr_rm/catture_acr/` con sha. È il pezzo che ci manca per il passo 4.
2. **Layout ESATTO di `RM_FLCN_BL_DMEM_DESC` (84 B)**: tutti i 21 u32 (incl. argc/argv e basi DMA hi) e i valori per
   e2056 (ctx_dma, code/data off/size, entry, argc, argv). Il nostro acrLoadRm oggi scrive 19 u32 (76 B).
3. **Sequenza di lancio**: valore reale di MAILBOX0 (0xfe?) e dell'instance-bind `+0x054` (0x407fdf78 è di RM;
   confermare se è l'address dell'instance-block o un valore fisso), e come il loader `_nv055663rm` riceve l'entry.

## Quando arriva → lato Mac (kext 0.44.0)
Sostituisco il bl generico con `_nv055663rm`, descrittore 84 B esatto, sequenza MAILBOX0/BOOTVEC/CPUCTL come RM,
riavvio e rifaccio TEST_82. Successo = PC>0x100 / mbox0≠0xcafebeef. Catena ACR/compute resta sana (0.43.0 stabile,
nessun clock toccato). Tutto su SCAMBIO additivo.
