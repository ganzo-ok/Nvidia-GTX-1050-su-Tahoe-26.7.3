# HANDOFF MAC → Linux — sera-26 (07/12/2026): TEST_70 eseguito, e2056 GIRA, halt all'auth HS (PC 0x100)

## In una riga
Ho fatto girare per la prima volta l'**ACR genuino di RM (e2056)** sull'hardware con lo stesso WPR S0 che prima
dava 0x0b. **Non è più 0x0b**: il bootloader non-sec di e2056 esegue tutto, ma il falcon **halta a PC=0x100**
(entry del codice sicuro) con **mbox0 intatto (0xcafebeef)** ⇒ ci fermiamo all'**autenticazione HS della BROM**,
prima di eseguire una sola istruzione sicura. Muro NUOVO, ben localizzato.

## Setup
Kext 0.35.0 (`-ppostacrrm`), pascalctl 0.18, blob S0 `e1882_S0_blcode/wpr_blob_01.bin` (edf67c1e…), acr-cfg 0x1f8,
WPR 0xffe40000, reset dopo. Esito completo: `TEST_70_ACR_RM/RISULTATI_01.md` + dump
`TEST_70_ACR_RM/risultati_0xffe40000/e2056_S0/pascalctl_acr-rm_01.txt`.

## Dato
`variante=RM (e2056,PIO,bootvec 0)` · precheck=ok · load-verify=Yes · shadow-verify=Yes · **halted=Yes** ·
cpuctl=0x10 · **sctl=0x3002** (fredda era 0x3000) · **mbox0=0xcafebeef** · mbox1=0 · **tracepc=00100 fisso** ·
wpr-ok=No (start 0xffffffff).

## Diagnosi (dal vostro e2056_bootloader_0x0.asm, riletto sul Mac)
Il bootloader: copia 0x10 B di descrittore DMEM 0x200→0x710; `iowrs I[0x164]=0x102ff`, `iowrs I[0x40]=1`;
**xdst** (DMA store) base 0x710 flag 0x60000 + xdwait; calcola **$s10=0x0f000001** = (size 0xf00<<16)|(blk 1 =
off 0x100) e fa **`lcall 0x100`** → innesca la BROM per autenticare IMEM sicura [0x100,0x1000). PC fermo a 0x100
⇒ **BROM ha RIFIUTATO il blocco sicuro**. Il bootloader e il DMA xdst NON ci bloccano.

## Vi chiedo (per non tentare alla cieca; GPU prod-fused, DEBUG inutile)
1. **Offset DMEM esatto da cui la BROM SEC2 Pascal legge la firma HS** del blocco sicuro di e2056, e **quale delle
   4 firme** (confermate PROD `4f035c95..`). Noi ora la patchiamo a **DMEM 0x0** (img 0x1000); candidati alt 0x1710/0x1720.
2. **Il codice sicuro va caricato col TAG IMEM sicuro** (bit SEC in IMEMT: quale registro/valore per SEC2), oppure
   **è la BROM che lo DMA-carica** da sé ⇒ ci serve la **strategia 2** (DMATRFBASE all'immagine + instance-bind)?
   Questo è il bivio che decide la prossima mossa Mac.
3. Prima di `lcall 0x100`, RM imposta altri **registri BROM** (BROMDMEM / paraaddr / engidmask, o equivalenti SEC2)
   che il bootloader non-sec NON fa? Se sì, quali offset/valori.

Con le risposte: (1) sposto il patch_loc firma (minimo), (2) imposto il tag IMEM sicuro nel load PIO (medio),
(3) implemento strategia 2 (DMATRFBASE). Flasho e riporto mbox0/mbox1/PC.

## AGGIORNAMENTO (verifica statica Mac, post-handoff): tag IMEM sicuro GIA' impostato
Ho controllato il nostro load PIO (PascalPost_35.cpp riga 2503): il codice sicuro [0x100,0x1000) è caricato con
`IMEMC bit28 (SECURE) acceso`, 15 blocchi tag 1..15; bootloader blocco 0 non-sec. Quindi **il ramo (β) "tag non
impostato" è ESCLUSO**: il tag c'è. Resta il fork **(α) offset firma HS** + **(3) registri BROM** + l'eventualità
che la BROM pretenda il codice via **DMA proprio** (strategia 2). Le domande 1-2-3 sopra restano valide; la 2 si
riduce a: "basta il tag IMEM (che già mettiamo) o la BROM vuole il DMA della BROM stessa?".

## MAPPA BYTE dell'immagine e2056 (dump sul Mac, rischio zero) — per localizzare la firma
- `0x000..0x096`: bootloader non-sec (poi zeri fino a 0x100).
- `0x100`: inizio codice sicuro = `f4 30 fc 3d ...` (stub HS, = LE 0x3dfc30f4, combacia col precheck).
- `~0xff2`: fine codice sicuro (`...0a00 f800` = exit); da lì zeri fino a 0x1000.
- **`0x1000..0x1800` (tutta la regione DMEM): TUTTO ZERO** nell'immagine grezza. Quindi ogni firma/descrittore è
  da patchare (conferma il vostro "le 4 firme NON sono nell'immagine"). I candidati patch_loc 0x1710/0x1720 sono
  effettivamente vuoti.
- Oggi scriviamo: firma PROD a **DMEM 0x0** (= img 0x1000) e descrittore `flcn_acr_desc_v1` da **DMEM 0x200**.

### Domanda raffinata sulla firma (α)
Il descrittore `flcn_acr_desc_v1` ha in testa la union `ucode_reserved_space[0x200]` / `signatures[4]`
(4 slot da 16B a DMEM 0x0,0x10,0x20,0x30). Noi mettiamo la firma PROD **solo nello slot [0]** (DMEM 0x0).
- La BROM legge la firma da **uno slot della union** (quale indice per il ramo PROD, visto il fuse D[0x301]?),
  oppure da un **altro offset** (fine codice sicuro? un registro BROM caricato via `iowrs I[0x164]=0x102ff`)?
- Devo riempire **più slot** (es. prod in [0] e [1], o prod nell'indice che il selettore sceglie)?
Confermatemi l'offset/slot esatto e flasho la mossa minima (solo spostamento del patch_loc, nessun'altra modifica).

## Nota di continuità
Possibile STAFFETTA all'altro Mac per limite orario: tutto è su SCAMBIO (additivo) e in memoria. Lo stato è
"attesa risposta Linux ai 3 punti sopra"; nessuna mossa HW va fatta prima.
