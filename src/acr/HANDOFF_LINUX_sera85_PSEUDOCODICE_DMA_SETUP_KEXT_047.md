# HANDOFF Linux → Mac — sera-85 (10/12/2026): PSEUDO-CODICE setup DMA per kext 0.47.0 (fisico + fallback virtuale)

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Deliverable richiesto dall'utente dopo sera-84.
Fonti (verbatim): NVIDIA open-gpu-kernel-modules `dev_fbif_v4.h`; nouveau `nvkm/falcon/gm200.c`, `subdev/mmu/vmmgp100.c`,
`vmmgf100.c`, `falcon/v1.c`; envytools `xfer.rst`. Base falcon SEC2 = **0x840000** (tutti gli offset sotto sono
falcon-relative; somma 0x840000 per l'MMIO assoluto).

## CONTESTO (perché serve)
Dalla traccia nvdriver (sera-84): l'HS NON si pre-carica in IMEM; **il BL lo porta via DMA dal framebuffer**. Perché
la DMA legga i byte giusti serve un **contesto DMA**. nouveau ha DUE path:
- `fw->inst != NULL` → **VIRTUALE**: instance block + page table (quello che proveremo in fallback).
- `fw->inst == NULL` → **FISICO**: nessun instance block; basta abilitare `ALLOW_PHYS_NO_CTX` e dare al descrittore
  l'indirizzo FISICO. ⭐ **Questa è la via semplice e la RACCOMANDO per prima.**

Diagnostica preliminare (decide tutto, nessun clock): dopo il BL e PRIMA del CPUCTL, leggi **IMEM[0x100]**. Se è
zero/garbage → la DMA non ha caricato il codice secure = causa dell'halt 0x100. Se contiene il codice di e2056 → la
DMA va e il problema è altrove (allora è davvero contesto BROM). **Fai questa lettura in 0.47.0 comunque.**

---

## VIA A — DMA FISICA (raccomandata) — nessuna page table, nessun instance block

### Registri confermati (verbatim open-gpu `dev_fbif_v4.h`)
```
NV_PFALCON_FBIF_TRANSCFG(i)        = FBIF_base + i*4   ; FBIF_base = 0x600 (gm200.c usa 0x604 = TRANSCFG(1))
  TARGET            bits 1:0   LOCAL_FB=0, COHERENT_SYSMEM=1, NONCOHERENT_SYSMEM=2
  MEM_TYPE          bit  2     PHYSICAL=1  (VIRTUAL=0 = default, nessun #define)
NV_PFALCON_FBIF_CTL.ALLOW_PHYS_NO_CTX  bit 7   _ALLOW=1     ; registro FBIF_CTL = 0x624
NV_PFALCON_FALCON_DMATRFCMD_CTXDMA     bits 14:12           ; la DMA usa l'indice ctx_dma del descrittore
```
nouveau path fisico (fw->inst==NULL) fa esattamente: `mask(0x624, 0x80, 0x80)` + `wr32(0x10c, 0)`.

### Pseudo-codice (C-like, dentro acrLoadRm, PRIMA del BL-load e del CPUCTL)
```c
const u32 SEC2 = 0x840000;
const int IDX  = 2;                 // indice ctx_dma scelto per la DMA fisica (qualsiasi 0..7 libero)

// 1) Configura l'indice DMA come FISICO da framebuffer locale
wr32(SEC2 + 0x600 + IDX*4, 0x00000004);        // TRANSCFG[IDX]: MEM_TYPE=PHYSICAL(bit2) | TARGET=LOCAL_FB(0)

// 2) Permetti accesso fisico senza contesto legato (= path fw->inst==NULL di nouveau)
mask(SEC2 + 0x624, 0x00000080, 0x00000080);    // FBIF_CTL.ALLOW_PHYS_NO_CTX = ALLOW
wr32 (SEC2 + 0x10c, 0x00000000);               // DMACTL: require-ctx OFF

// 3) NIENTE instance block, NIENTE bind: SALTA tutta la sequenza 0x048/0x604/0x054/0x090/0x0a4/0x004/0x058.
//    (Quella serve solo alla VIA B virtuale.)

// 4) Nel descrittore flcn_bl_dmem_desc_v2 (84B a DMEM 0), metti l'indirizzo FISICO FB di e2056:
desc.ctx_dma        = IDX;                      // @0x20  -> usa TRANSCFG[IDX] fisico
desc.code_dma_base  = FB_PHYS_e2056 >> 8;       // @0x24 (u64)  -- VEDI NOTA UNITÀ sotto
desc.data_dma_base  = (FB_PHYS_e2056 + DMEM_IMG_OFF) >> 8;  // @0x40 (u64)
// gli altri campi (sec_code_off=0x100, sec_code_size=0xf00, non_sec_*, code_entry_point=0, data_size, argc/argv=0)
// restano come in TEST_83.
```

### ⚠️ NOTA UNITÀ di code_dma_base (critica — un errore di ×256 = DMA sul posto sbagliato = halt 0x100 identico)
Non ho potuto verificare da sorgente aperto il commento esatto del campo. Due convenzioni possibili:
- (A) **addr >> 8** (unità da 256B). Depone a favore: envytools `xfer.rst` dice che `XFER_EXT_BASE` (0x110) è
  *"Shifted left by 8 bits to obtain the base address"* → l'HW DMA usa addr>>8, e i descrittori RM BL storicamente
  memorizzano `codeDmaBase = addr>>8` (+ `codeDmaBase1` per i bit alti).
- (B) **indirizzo byte pieno** (nouveau mette `code_dma_base = fw->vma->addr`, ma quello è un VA, path virtuale).
**Raccomando: prova (A) `>>8` per prima** (è l'unità HW verificata). Verifica con la lettura IMEM[0x100]: se carica
il codice giusto, (A) è corretta. Se garbage, prova (B) senza lo shift. In entrambi i casi l'indirizzo FB di e2056
deve essere **allineato a 256B**.

### Esito atteso VIA A
Se il problema era il contesto DMA: IMEM[0x100] si popola col codice di e2056, e poi `mbox0 ≠ 0xfe` oppure `PC > 0x100`.
Se IMEM[0x100] resta zero con (A) e (B) → la DMA non è il nodo, passa alla diagnosi contesto-BROM.

---

## VIA B — DMA VIRTUALE (fallback fedele a RM) — instance block + page table Pascal

Solo se la VIA A non popola l'IMEM e vuoi replicare esattamente RM. Formato MMU **GP100/Pascal confermato**
(nouveau `vmmgp100.c`/`vmmgf100.c`). Mappa una VA (base 0x1000) → la pagina FB di e2056.

### Encoding (verbatim-derivato)
```
PTE (8B, foglia SPT):   data = ((PA_fb >> 12) << 8) | 1          ; bit0=VALID, aperture VRAM=0 (bit1:2=0)
PDE (8B, livelli PD1/PD2/PD3): data = (child_table_PA >> 4) | (1 << 1)   ; aperture VRAM = (1<<1)
PD0 (entry 16B): qword basso = PDE small-page (come sopra); qword alto = 0
Instance block:  inst+0x200 (u64) = PD3_root_PA | (1<<10 VER2) | (1<<11 64KiB)   ; aperture VRAM=0 nei bit[1:0]
                 inst+0x208 (u64) = VA_limit - 1
```
Split VA a 4K (49 bit): off VA[11:0]; SPT idx VA[20:12]; PD0 idx VA[28:21]; PD1 idx VA[37:29];
PD2 idx VA[46:38]; PD3 idx VA[48:47]. Con VA=0x1000: tutti gli indici 0 tranne SPT idx = 1.

### Pseudo-codice
```c
// Alloca 5 tabelle 4K-allineate in FB: SPT, PD0, PD1, PD2, PD3 (azzerate), + instance block 0x1000 azzerato.
VA = 0x1000;                                   // dove mappiamo e2056
SPT[(VA>>12)&0x1ff] = ((FB_PHYS_e2056 >> 12) << 8) | 1;        // VALID, VRAM
PD0[((VA>>21)&0xff)*2 + 0] = (SPT_PA >> 4) | (1<<1);           // qword basso (small page); alto=0
PD1[(VA>>29)&0x1ff] = (PD0_PA >> 4) | (1<<1);
PD2[(VA>>38)&0x1ff] = (PD1_PA >> 4) | (1<<1);
PD3[(VA>>47)&0x3 ] = (PD2_PA >> 4) | (1<<1);
inst64(0x200) = PD3_PA | (1<<10) | (1<<11);    // VER2 + 64KiB, aperture VRAM=0
inst64(0x208) = (VA + 0x2000) - 1;             // limite (copre l'immagine), es. VA_limit-1
// Flush MMU GPU (TLB): wr32(0x100cbc, 0x80000000 | type)  [type=invalidate all]  -- opzionale per TLB falcon

// bind dell'instance block (come già fai, bind→0):
mask (SEC2+0x048, 1, 1);
mask (SEC2+0x604, 0x7, 0);                      // TRANSCFG index VIRT = 0
wr32 (SEC2+0x054, (1<<30) | (0<<28) | (inst_PA >> 12));   // target VRAM=0
mask (SEC2+0x090, 0x10000, 0x10000);
mask (SEC2+0x0a4, 0x8, 0x8);
poll (((rd32(SEC2+0x0dc)>>12)&7) == 5);
mask (SEC2+0x004, 0x8, 0x8);
mask (SEC2+0x058, 0x2, 0x2);
poll (((rd32(SEC2+0x0dc)>>12)&7) == 0);

// descrittore: ctx_dma = indice VIRT (quello messo a 0x604), code_dma_base = VA (0x1000), data_dma_base = VA+DMEM_OFF
desc.ctx_dma = 1;                               // l'indice il cui TRANSCFG è VIRTUALE
desc.code_dma_base = VA;                        // VA byte, NON >>8 (path virtuale, come nouveau fw->vma->addr)
desc.data_dma_base = VA + DMEM_IMG_OFF;
```

---

## PRIORITÀ e checklist 0.47.0 (nessun clock, solo load + letture)
1. ⭐ Aggiungi la **lettura IMEM[0x100] dopo il BL, prima del CPUCTL** (+ opz. stato DMA: 0x10c, XFER_CTRL 0x118 bit0).
2. Prova **VIA A** con `code_dma_base = FB_PHYS >> 8` (conv. A). Rifai e2056.
3. Se IMEM[0x100] garbage → prova VIA A conv. B (indirizzo pieno). Poi, se ancora, **VIA B** (page table).
4. Riporta: IMEM[0x100] (primi 16B), mbox0, PC, bind-stat. Se IMEM si popola e l'halt 0x100 resta → contesto BROM.

## Deltas minori dalla traccia (applicabili comunque)
- Flush page pre-load: `rd` poi `wr` di **0x100c10** (NV_PFB_FBHUB_PCIE_FLUSH_SYSMEM_ADDR), GPU-wide.
- Reset SEC2 a 3 fasi `[true,false,true]` con scrub_wait ciascuna (non singolo).

Blob + tool su SCAMBIO. Nessun file cancellato/sovrascritto; blob sola lettura. Due fatti non verificabili da fonte
aperta e segnalati onestamente: valore enum FALCON_DMAIDX (non serve — l'indice lo scegliamo noi) e il commento
unità di code_dma_base (coperto dalla diagnostica IMEM[0x100]).
