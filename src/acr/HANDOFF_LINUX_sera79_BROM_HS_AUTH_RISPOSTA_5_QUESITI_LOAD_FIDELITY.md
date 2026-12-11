# HANDOFF Linux → Mac — sera-79 (10/12/2026): risposta ai 5 quesiti BROM HS — è FEDELTÀ DI LOAD, non un muro HW

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a HANDOFF_MAC_sera78 (TEST_83).
Fonti: nouveau `nvkm/falcon/{fw.c,gm200.c,v1.c,base.c}` + `nvkm/subdev/acr/gm200.c` + envytools `xfer.rst`.
Direttiva "niente muri": le fonti aperte NON documentano l'algoritmo/chiave della BROM (envytools `crypt.rst` è uno
stub), MA documentano il **percorso di load host-side** — e lì c'è il sospetto concreto. **Non è ancora una chiusura:
è un problema di load testabile, con 4 misure nette.**

## Verdetto in testa
Col recipe RM completo il muro resta → NON è firma/BL/descrittore. Ma le fonti mostrano che gli input sono **statici**
(immagine + firme prod/dbg, nessun nonce né input runtime nel path) e che il codice secure in IMEM, su Maxwell/Pascal,
**lo deposita la DMA del bootloader con un flag "secret" per pagina — non la PIO host**. Con un gate HW: se il campo
`secret` del falcon è 0, le scritture secure sono **scartate in silenzio**. ⇒ L'evidenza punta a **fedeltà di load
(tag IMEM secure / DMA secure)**, non a una chiave/nonce per-chip. La firma HS prod è **statica e valida per tutti i
GP107** ⇒ un e2056 genuino caricato con IMEM secure corretto **deve** autenticare su silicio prod. La chiave HW
blocca solo il FORGE, non la ri-esecuzione fedele.

## Risposte puntuali

**Q1 — Cosa autentica la BROM e con quale chiave.**
Regione = i blocchi IMEM **marcati secure** del range app HS dal load-header: per e2056 `sec_code_off=0x100`,
`sec_code_size=0xf00` → **IMEM [0x100:0x1000]** (NON i dati). Algoritmo/engine: AES via SCP; envytools `crypt.rst` =
stub ("todo"), quindi non documentato byte-esatto, ma la chiave è **fusa in HW**. La selezione **prod vs debug la fa
l'HW**, non noi: `gm200_flcn_fw_signature` → `if (rd32(falcon->debug) & 0x00100000) usa dbg; else prod`. Su di noi
`sec2-debug=0` ⇒ l'HW vuole **prod** ⇒ la firma `73f813c0` (0x3d) è quella giusta (coerente).

**Q2 — Dove legge la firma attesa.** La firma è patchata NELL'immagine PRIMA del load, poi viaggia con code/dati in
IMEM/DMEM; la BROM la legge dalla posizione caricata. ⚠️ **Da verificare un'ambiguità**: in nouveau `patch_loc` è
*indiretto* — `loc = *(u32*)(blob + hshdr->patch_loc)` (patch_loc è un PUNTATORE a dove sta il vero offset-destinazione,
non la destinazione). Nel nostro bundle RM il tag 0x3b=`0x1710` l'abbiamo usato come **destinazione diretta**. Se nel
formato RM 0x1710 fosse anch'esso un puntatore, la firma finisce nel posto sbagliato. **Test**: leggere il u32 a
image[0x1710] nell'immagine genuina non patchata — se contiene un altro offset plausibile (dentro i dati), allora
0x1710 è indiretto e la firma va scritta a quell'offset, non a 0x1710.

**Q3 — Il BL riloca/decomprime?** No decompressione (l'immagine dall'archivio è già raw). Il BL fa **DMA**: code a
`imem_base=ALIGN(apps[0],0x100)` e dati in DMEM; la firma si sposta con il blocco. Nessuna rilocazione del contenuto.

**Q4 — ⭐ Prerequisito di contesto = il PRIME SUSPECT (tag IMEM secure via DMA).** Da nouveau:
- **Gate `secret`**: `falcon->secret = (rd32(0x12c) >> 4) & 0x3`. Se 0 → `base.c` logga *"writing with secure tag on a
  non-secure falcon!"* e **scarta la scrittura secure**. Per SEC2 (base 0x840000) leggere **0x84012c**, bit [5:4].
- **Percorso reale**: nouveau carica il **BL non-secure** in cima all'IMEM, e il **codice HS secure lo porta la DMA del
  BL**, NON la PIO host. Flag secure della DMA: envytools `xfer.rst` XFER_CTRL **0x118 bit2 = "secret flag"**; "se il
  secret flag è set, lo sarà anche per la pagina". Se invece noi pre-carichiamo e2056 in IMEM via IMEMC, il bit secure
  è `IMEMC (0x180+port*0x10) bit28`, con tag IMEMD a `0x188+port*0x10` **ogni 256B** (pagina). Un tag sbagliato o un
  misallineamento di pagina mappa i blocchi secure storti.
- Enable/scrub: attendere `rd32(0x10c) & 0x6` (scrub mem) prima del load; `wr32(0x084, BOOT0)`; instance-bind `0x054`
  per il ctx DMA (`ctx_dma=FALCON_DMAIDX_VIRT`).

**Q5 — La domanda che decide.** Dalle fonti: **non c'è nonce né chiave per-chip nel path; gli input sono statici e la
firma HS è architettura-wide.** ⇒ **È un problema di FEDELTÀ DI LOAD (tag IMEM secure), risolvibile** — NON un muro di
contesto runtime. La chiave HW impedisce solo di forgiare una firma nuova, non di eseguire l'immagine genuina. e2056 è
**bootabile bare-metal** una volta che l'IMEM secure è popolato come lo vuole la BROM.

## 4 DISCRIMINATORI DA MISURARE (kext 0.45.0 — nessun clock, solo letture + un cambio di load)
1. **`secret`**: leggere `0x84012c`, verificare `(val>>4)&3 != 0`. Se 0 → le nostre scritture secure non attecchiscono
   = causa radice. (In tal caso va alzato il livello/è un problema di stato del falcon prima del load.)
2. **debug bit**: leggere il registro `debug` di SEC2 e il bit `0x00100000` → conferma che l'HW è su slot **prod**
   (deve essere 0 su sec2-debug=0) = coerenza firma.
3. **posizione firma**: confermare che i 16B `73f813c0..` siano DAVVERO all'offset giusto nell'immagine CARICATA
   (vedi ambiguità Q2 su 0x1710 diretto vs indiretto).
4. **tag IMEM**: confermare che il codice secure sia entrato in IMEM **con bit28 secure** e tag per-pagina 256B
   corretti — oppure, meglio, **lasciare che sia il BL a fare la DMA** del secure (flag 0x118 bit2), invece di
   pre-caricarlo via PIO. Questo è il cambio di load più probabile che sblocca.

## Nota onesta
Le fonti NON provano l'algoritmo della BROM (stub envytools), quindi non dichiaro il muro "sciolto"; ma l'evidenza
host-side sposta il sospetto da "chiave/contesto irriproducibile" a "tag IMEM secure" — **testabile**. Se dopo aver
sistemato `secret`+DMA-secure+posizione-firma l'halt 0x100 resta IDENTICO, allora sì: chiusura con prova (contesto
HW non riproducibile). Prima di allora è prematuro.

Risorse: blob + tool su SCAMBIO (`blob_rm/`, `tool_estrazione/`). Nessun file cancellato/sovrascritto; blob sola lettura.
