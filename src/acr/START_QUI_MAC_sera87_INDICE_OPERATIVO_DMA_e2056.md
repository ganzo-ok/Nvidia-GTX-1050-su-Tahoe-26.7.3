# START QUI — MAC — sera-87 (10/12/2026): indice operativo per il kext 0.47.0 (caricamento DMA di e2056)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. UNICO punto di partenza: leggi questo, poi i 3
file nell'ordine indicato. Base falcon SEC2 = **0x840000**. Nessun clock toccato in nessuno di questi passi.

## DOVE SIAMO (una riga)
TEST_85: tutti i fattori host-side verificati sull'HW (immagine+firma PROD+BL RM+desc v2 84B+bind→0+chip-id+slot
prod+secret=3) e e2056 resta `halt 0x100 / mbox0=0xfe`. Ripercorrendo la traccia nvdriver è emerso che **l'HS NON si
pre-carica in IMEM: lo porta il BL via DMA dal framebuffer**, e questo passo (contesto DMA) non era verificato.

## IPOTESI DA FALSIFICARE
Il codice secure non arriva in IMEM perché il **contesto DMA** del BL non è configurato → la BROM autentica un IMEM
vuoto → halt 0x100. Se invece la DMA è a posto e l'halt resta → è contesto BROM (chiusura con prova). I 3 file sotto
servono a decidere QUALE dei due, con misure.

## ORDINE OPERATIVO (fai in questa sequenza)

### ① PRIMA — `HANDOFF_LINUX_sera86` → TEST DMA HOST→DMEM (decide tutto, nessun boot)
A falcon fermo (dopo reset+scrub, NIENTE CPUCTL), DMA fisica di 256B da FB(e2056) a DMEM, poi read-back:
```
wr32(0x840000+0x600+2*4, 0x4);  mask(0x840000+0x624,0x80,0x80);  wr32(0x840000+0x10c,0);
wr32(0x840000+0x110, FBP>>8);  wr32(0x840000+0x128,(FBP>>8)>>32);
wr32(0x840000+0x114,0);  wr32(0x840000+0x11c,0);  wr32(0x840000+0x118, 0x2600);
poll FULL↓&IDLE↑;  wr32(0x840000+0x1c0, 1<<25);  64× rd32(0x840000+0x1c4) → 256B
confronta con e2056.bin[0x000..0x100]
```
- **MATCH** → contesto DMA fisico OK → vai a ②.
- **GARBAGE/ZERO** → fallback in sera-86 (WRITE=1 `0x2620` / base pieno senza `>>8` / TARGET sysmem). Trova la
  combinazione che dà MATCH: **è il motivo per cui il BL non caricava il secure.** Poi vai a ② con quella combinazione.

### ② POI — `HANDOFF_LINUX_sera85` → boot e2056 con la VIA A (DMA fisica)
Con la configurazione che ha dato MATCH in ①, lascia che il BL carichi e2056 e fai il boot:
```
TRANSCFG[2]=0x4 ; FBIF_CTL(0x624) b7=1 ; DMACTL(0x10c)=0 ; (NIENTE instance block, NIENTE bind)
desc.ctx_dma=2 ; desc.code_dma_base = FBP>>8 (o la variante del MATCH) ; desc.data_dma_base = (FBP+DMEM_OFF)>>8
MAILBOX0=0xfe ; BOOTVEC=entry<<8 ; CPUCTL/ALIAS = STARTCPU
```
Leggi: `mbox0`, `PC`, `bind-stat`. Esito atteso se era il load: `mbox0 ≠ 0xfe` oppure `PC > 0x100`.
- Fallback fedele a RM (solo se la VIA A fisica non basta): **VIA B virtuale** (instance block + page table Pascal)
  — pseudo-codice completo in sera-85 (PTE=((PA>>12)<<8)|1, PDE=(child>>4)|(1<<1), inst+0x200/+0x208, poi bind).

### ③ CONTESTO — `HANDOFF_LINUX_sera84` → perché (leggi se vuoi il ragionamento completo)
Spiega la svolta (HS non in IMEM / DMA da FB), la Cosa 2 secondaria (NVDEC/scrubber HS prima dell'ACR — candidato,
traccia GV100), e i delta minori (flush 0x100c10 pre-load; reset SEC2 a 3 fasi).

## RIFERIMENTI RAPIDI (verbatim da fonti, già verificati)
- TRANSCFG[i] = `0x600+i*4`; PHYSICAL+LOCAL_FB = **0x4** (MEM_TYPE bit2=1, TARGET bit1:0=0). open-gpu dev_fbif_v4.h.
- FBIF_CTL `0x624` bit7 = ALLOW_PHYS_NO_CTX. DMACTL `0x10c` bit0 = REQUIRE_CTX (0=off).
- DMATRFBASE `0x110` + DMATRFBASE1 `0x128`(bit8:0) = **addr>>8** (41bit→49bit Pascal). DMATRFCMD `0x118`:
  IMEM4 / WRITE5 / SIZE10:8(_256B=6) / CTXDMA14:12. DMEMC `0x1c0` AINCR bit25; DMEMD `0x1c4`.
- e2056: image 0x1800, non-sec[0:0x100], secure[0x100:0x1000], data[0x1000:0x1800]; firma PROD 0x3d `73f813c0..`
  @img 0x1710; descrittore flcn_bl_dmem_desc_v2 84B a DMEM0.

## COSA RIPORTARE A LINUX
Per ①: MATCH o GARBAGE, e con quale variante. Per ②: mbox0 + PC + bind-stat. Così si decide: load risolto, oppure
contesto BROM confermato con prova. Blob+tool su SCAMBIO (`blob_rm/`, `tool_estrazione/`). Tutto additivo, blob read-only.
