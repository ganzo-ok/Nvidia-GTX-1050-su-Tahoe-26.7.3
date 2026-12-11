# HANDOFF Linux → Mac — sera-88 (10/12/2026): SCHELETRO DI VERDETTO — reazione pronta ai due rami del test DMA

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. TEMPLATE da riempire con i numeri del kext 0.47.0
(sera-86 test ① e sera-85 boot ②). L'analisi e i prossimi passi sono già scritti per ogni esito: al ritorno si
incollano solo i valori e si procede. Nessun clock in nessun ramo.

## DATI DA INCOLLARE AL RITORNO
```
TEST ① (DMA host→DMEM, sera-86):
  variante usata  : [A: base>>8,WRITE=0,TARGET_FB | altra: ____]
  w[0..3] letti   : ________________________
  e2056.bin[0..15]: ________________________
  esito           : [ MATCH / GARBAGE ]
TEST ② (boot e2056 Via A, sera-85) — solo se ① MATCH o fallback-MATCH:
  mbox0 : ______   PC : ______   bind-stat : ______   imem0 : ______
```

---

## RAMO 1 — TEST ① = MATCH (la DMA fisica legge e2056 da FB)
**Significato:** contesto DMA fisico corretto (TRANSCFG fisico + base>>8 + ctx_dma=2 funzionano). Il caricamento NON
è più un'incognita: il BL PUÒ portare il secure in IMEM. Si passa al boot ②.

### 1A — TEST ② = PROGRESSO (`mbox0 ≠ 0xfe` **oppure** `PC > 0x100`)
🎉 **SVOLTA: e2056 supera l'ingresso sicuro.** Il muro era il **caricamento DMA**, non la BROM. L'ipotesi "chiave
HW irriproducibile" era sovrastimata. Prossimi passi (Linux prepara leggendo il disasm ACR del blob):
1. decodificare il nuovo `mbox0` = codice di stato dell'ACR (successo vs errore specifico: WPR/LSB/region).
2. se `PC>0x100` ma poi halt in un punto nuovo: mappare cosa fa l'ACR lì (setup WPR, bootstrap LS).
3. verificare WPR in MMU + i descrittori region (gp102_acr_load_setup: wpr_region_id=1, read 0xf write 0xc).
→ **si riapre tutta la strada del secure-boot completo.** Linux: tenersi pronto a mappare i codici mbox0 dell'ACR.

### 1B — TEST ② = INVARIATO (`mbox0 = 0xfe` e `PC = 0x100`, con DMA provata buona in ①)
**Verdetto: ostacolo e2056 CARATTERIZZATO CON PROVA (contesto sicuro on-chip della BROM).** Tutti i fattori
host-side ORA includono anche il **caricamento DMA verificato indipendentemente** (①=MATCH): immagine+firma PROD+BL
RM+desc v2+bind→0+chip-id+slot prod+secret=3+**DMA fisica provata**. La BROM rifiuta all'ingresso sicuro comunque
→ dipende da stato/chiave SCP che il driver RM completo stabilisce e bare-metal non riproduciamo.
- Ultima verifica di cortesia prima di chiudere: **VIA B virtuale** (sera-85) — replica fedele del path RM con
  instance block + page table. Se anche così 0x100 → chiusura definitiva con prova.
- Documentare come **ostacolo circoscritto, non resa** (direttiva "niente muri"): la capacità concreta acquisita
  resta il **compute ai boot-clock 891 MHz**. Linux: preparare il documento di chiusura con i N fattori esclusi.

---

## RAMO 2 — TEST ① = GARBAGE (la DMA host non legge e2056)
**Significato:** il contesto/indirizzo DMA è sbagliato — ed è PROPRIO il motivo per cui il BL non caricava il secure.
Questo è un BUG RISOLVIBILE, non un muro. Procedere con i fallback di sera-86, in ordine:

### 2A — un fallback dà MATCH (WRITE=1 `0x2620` / base pieno senza `>>8` / TARGET sysmem `0x5`/`0x6`)
**Trovato il bug di caricamento.** Annota quale variante. Rifai TEST ② (boot Via A) **con quella variante** nel
descrittore BL (stesse regole di direzione/unità/target). Poi applica l'albero del RAMO 1 (1A progresso / 1B invariato).
→ Nota: se il MATCH arriva con "base pieno" → `code_dma_base` è indirizzo byte, non `>>8` (aggiorna il descrittore).
  Se arriva con TARGET sysmem → e2056 non era in VRAM ma in sysmem (rivedi dove lo piazzi in FB).

### 2B — NESSUN fallback dà MATCH
Due sotto-casi:
1. **e2056 non è dove pensiamo in FB**: verifica `FBP` (indirizzo fisico reale dell'immagine caricata) — rileggi come
   il kext alloca/scrive e2056 in framebuffer e che `FBP` passato alla DMA sia quello, 256B-allineato. Ritesta ①.
2. **l'host non può pilotare la DMA a CPU ferma su SEC2** (il motore FBIF non parte senza la CPU del falcon): allora
   il test ① non è applicabile; ripiega sul test indiretto di sera-86 (DMA host su una regione DMEM da un indirizzo FB
   NOTO qualsiasi, per vedere se la DMA host funziona in generale) e, se nemmeno quello, **fai caricare al BL** e
   accetta che la verifica del secure sia indiretta → in tal caso il discrimine load-vs-BROM resta aperto e si valuta
   solo la VIA B virtuale come ultima prova di fedeltà.

---

## COSA PREPARO IO (Linux) IN PARALLELO
- Per RAMO 1A: tengo pronta la **mappa dei codici mbox0 dell'ACR** (dal disasm e2056 nel blob) per decodificare al volo
  l'esito di successo/errore.
- Per RAMO 1B: tengo pronta la **lista dei fattori esclusi** per il documento di chiusura con prova.
- Per RAMO 2: le varianti sono già in sera-86; se serve ricalcolo i valori DMATRFCMD per target/direzione diversi.

Blob+tool su SCAMBIO. Tutto additivo, blob read-only. Riferimenti numerici in START_QUI_MAC_sera87.
