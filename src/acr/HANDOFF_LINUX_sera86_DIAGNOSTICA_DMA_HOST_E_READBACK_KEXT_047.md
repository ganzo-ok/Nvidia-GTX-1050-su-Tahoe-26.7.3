# HANDOFF Linux → Mac — sera-86 (10/12/2026): DIAGNOSTICA — DMA pilotata da host + read-back (completa il kext 0.47.0)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Companion di sera-85 (richiesto dall'utente).
Fonte (verbatim): NVIDIA open-gpu `dev_falcon_v4.h` (tu102, campi falcon identici a GP10x). Base SEC2 = **0x840000**.

## Il problema di TIMING (perché non basta leggere IMEM[0x100] dopo l'halt)
Nel boot normale l'IMEM[0x100] lo popola il BL **dopo** il CPUCTL, e subito dopo l'ingresso sicuro la **PLM blocca
l'IMEM** → ecco perché leggi `imem0=0xbadf5447`. Non c'è finestra "DMA fatta + IMEM leggibile". Quindi per capire se
il **contesto DMA fisico funziona** serve una prova **separata dal boot**: una DMA pilotata dall'host, verso **DMEM**
(fuori dal secure), a **falcon fermo**, e poi read-back. Se i byte di e2056 arrivano → il contesto/base/unità sono
corretti → la VIA A di sera-85 è valida. Se arriva garbage → base/unità/contesto sbagliati = causa dell'halt 0x100.

## Registri confermati (verbatim `dev_falcon_v4.h`)
```
DMACTL      0x10c : REQUIRE_CTX 0:0, DMEM_SCRUBBING 1:1, IMEM_SCRUBBING 2:2
DMATRFBASE  0x110 : BASE 31:0
DMATRFMOFFS 0x114 : OFFS 15:0            ; offset locale (IMEM/DMEM)
DMATRFCMD   0x118 : FULL 0:0, IDLE 1:1, SEC 3:2, IMEM 4:4, WRITE 5:5, SIZE 10:8 (_256B=6), CTXDMA 14:12, SET_DMTAG 16:16
DMATRFFBOFFS 0x11c: OFFS 31:0            ; offset dentro il blocco FB
DMATRFBASE1 0x128 : BASE 8:0            ; bit alti dell'indirizzo FB
DMEMC(i)    0x1c0+i*8 : OFFS 7:2, BLK 15:8, AINCW 24:24, AINCR 25:25   ; ⭐ha AINCR (auto-incr in lettura)
DMEMD(i)    0x1c4+i*8 : DATA 31:0
IMEMC(i)    0x180+i*16: OFFS 7:2, BLK 15:8, AINCW 24:24, SECURE 28:28  ; NO AINCR → per questo uso DMEM
CPUCTL      0x100 : STARTCPU 1:1, HALTED 4:4, ALIAS_EN 6:6 ; CPUCTL_ALIAS 0x130
```
⭐ **Unità di DMATRFBASE = indirizzo >> 8** (dedotto, forte): BASE 31:0 + BASE1 8:0 = **41 bit**; con `<<8` dà lo
spazio fisico a **49 bit** di Pascal/Volta. Conferma anche la convenzione (A) per `code_dma_base` del descrittore BL.

## PSEUDO-CODICE — Test diagnostico DMA host→DMEM (nessun clock, falcon fermo dopo reset+scrub)
```c
const u32 SEC2 = 0x840000;
const int IDX  = 2;                         // stesso indice ctx_dma della VIA A
const u64 FBP  = FB_PHYS_e2056;             // indirizzo FISICO in FB dove sta l'immagine e2056 (256B-allineato)

// -- prerequisiti (come VIA A) --
wr32(SEC2 + 0x600 + IDX*4, 0x00000004);     // TRANSCFG[IDX] = PHYSICAL + LOCAL_FB
mask(SEC2 + 0x624, 0x80, 0x80);             // FBIF_CTL.ALLOW_PHYS_NO_CTX
wr32(SEC2 + 0x10c, 0x00000000);             // DMACTL.REQUIRE_CTX = 0
// (falcon già in reset/scrub-done da TEST_85; NON fare CPUCTL start)

// -- programma UNA DMA di 256B: FB(e2056) -> DMEM offset 0 --
wr32(SEC2 + 0x110, (u32)((FBP >> 8) & 0xffffffff));   // DMATRFBASE  = FBP>>8  (low 32)
wr32(SEC2 + 0x128, (u32)((FBP >> 8) >> 32) & 0x1ff);  // DMATRFBASE1 = FBP>>8  (bit 40:32)
wr32(SEC2 + 0x11c, 0x00000000);             // DMATRFFBOFFS = 0  (inizio immagine)
wr32(SEC2 + 0x114, 0x00000000);             // DMATRFMOFFS  = 0  (DMEM offset 0, NON-secure)
// DMATRFCMD: IMEM=0(DMEM) | SIZE=256B(6<<8=0x600) | CTXDMA=2(<<12=0x2000) | WRITE=0(load FB->falcon)
wr32(SEC2 + 0x118, 0x00002600);
// attendi completamento
poll( (rd32(SEC2 + 0x118) & 0x1) == 0 );    // FULL(bit0) sceso
poll( (rd32(SEC2 + 0x118) & 0x2) != 0 );    // IDLE(bit1) alto

// -- read-back DMEM[0..255] con auto-increment --
wr32(SEC2 + 0x1c0, (1u << 25));             // DMEMC(0): AINCR=1, OFFS=0, BLK=0
u32 w[64];
for (int i = 0; i < 64; i++) w[i] = rd32(SEC2 + 0x1c4);   // DMEMD(0) 64 letture = 256B

// -- VERDETTO --
// confronta w[0..63] con i primi 256B dell'immagine e2056.bin (image[0x000..0x100]).
//  MATCH  -> la DMA fisica + base(>>8) + contesto funzionano: la VIA A è valida, il BL caricherà il secure.
//  GARBAGE/ZERO -> prova in ordine:
//     1) DMATRFCMD con WRITE=1 (0x00002620)  [il file non fissa la direzione di WRITE: WRITE=0 atteso=load]
//     2) base SENZA shift: DMATRFBASE = FBP & 0xffffffff, DMATRFBASE1 = (FBP>>32)&0x1ff  [conv. B indirizzo pieno]
//     3) TARGET sistema invece di FB, se e2056 è in sysmem: TRANSCFG[IDX]=0x5 (PHYSICAL+COHERENT) o 0x6 (NONCOH)
```

## Come questo chiude l'ambiguità di sera-85
- Conferma **unità** (>>8 vs pieno) e **direzione WRITE** con un solo test, senza toccare il secure.
- Conferma che l'indice fisico `IDX=2` + `ALLOW_PHYS_NO_CTX` fanno davvero leggere la FB (il dubbio "il BL onora
  ctx_dma fisico?").
- Se il test DMA host riesce ma il boot e2056 continua a fermarsi a 0x100 → allora il caricamento NON è il nodo e si
  passa davvero al contesto BROM (chiusura con prova). Se il test DMA host fallisce → abbiamo trovato (e sistemato)
  il motivo per cui il BL non caricava il secure.

## Nota onesta
- Assunzione da validare: l'host può pilotare DMATRFCMD a falcon fermo (il motore FBIF è separato dalla CPU; vero
  sui falcon classici). Se su SEC2 non parte a CPU ferma → fai il test con il BL e accetta che l'IMEM secure sia gated
  (allora la prova è indiretta: confronta solo che la DMA host su DMEM funzioni in generale).
- `WRITE` direzione e `code_dma_base` unità: coperte dai fallback numerati sopra; il MATCH/GARBAGE le decide.
- Registri da header tu102 ma i campi falcon DMATRF/DMEMC sono identici su GP10x (stessa IP falcon v4/v5).

Checklist 0.47.0 aggiornata: (1) test DMA host→DMEM di sera-86; se MATCH → (2) VIA A boot e2056 con le stesse regole;
leggi mbox0/PC; (3) se boot ancora 0x100 con DMA provata buona → contesto BROM. Blob+tool su SCAMBIO; solo additivo.
