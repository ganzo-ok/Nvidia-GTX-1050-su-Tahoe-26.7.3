# HANDOFF Linux → Mac — sera-90 (10/12/2026): il BL di RM salta a code_entry_point (desc+0x3c) — DEVE essere 0, non 0x100

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Reverse del bootloader RM `bl_imgk2195` (envydis
fuc5). Risponde alla domanda "il BL salta a 0x0 o a 0x100?". **Risposta: a quello che scrivi in descrittore+0x3c.**
Candidato causa-radice forte, coerente con sera-89 (stub non girato).

## COSA FA IL BL (verbatim disasm bl_imgk2195)
```
0x25: ld b32 $r12 D[$r9+0x3c]     ; $r9=0 → $r12 = DMEM[0x3c] = code_entry_point del descrittore
...  carica non-sec (da D[0x2c]) e secure (da D[0x34]) in IMEM via xcld/xdst, DMA base da D[0x24]
0x128: iord I[0x08]; and 0x8; bra-if-0 → 0x14b     ; se IRQSTAT bit3=0 salta le 3 write sotto
0x133: iowr I[0x90] 0x10000      ; DEBUG1 bit16  (finalizza il bind, come nouveau mask(0x90,0x10000))
0x13f: iowr I[0x58] 0x2          ; CTXACK bit1   (nouveau mask(0x58,2))
0x146: iowr I[0x04] 0x8          ; IRQSCLR bit3  (nouveau mask(0x04,8))
0x151: call $r12                 ; ⬅ SALTA A code_entry_point
```
⇒ **Il BL non hardcoda né 0x0 né 0x100: salta a `code_entry_point` = descrittore offset 0x3c.** (Nota: il BL fa
anche lui le tre write finali del bind 0x90/0x58/0x04 — quindi quella parte è già coperta dal BL.)

## ⭐ CAUSA-RADICE CANDIDATA: se il tuo descrittore ha code_entry_point = 0x100
Allora il BL fa `call 0x100` → entra DIRETTO nel codice **secure**, **saltando lo stub non-secure a 0x0**.
Conseguenze (combaciano ESATTAMENTE con l'osservato):
- lo stub a 0x0 non gira → **mbox0 resta 0xfe** (lo stub lo porterebbe a 1 — vedi sera-89). ✅ combacia.
- **PC halt = 0x100** (l'ingresso secure dove entra il call). ✅ combacia.
- lo stub a 0x0 è quello che **ri-carica il secure con xdst + TAG SECURE** (0x5b: `xdst` con flag 0x60000) e prepara
  il contesto prima di passare al secure. Bypassandolo, il secure in IMEM **non ha il tag secure corretto** → la BROM
  rifiuta l'ingresso 0x100. ✅ spiega il rigetto SENZA bisogno di una chiave irriproducibile.

Questo UNIFICA sera-79 (tag IMEM secure via DMA), sera-84 (lo stub fa la DMA) e sera-89 (stub non girato): la radice
è **l'entry sbagliato** che salta lo stub, non la BROM che rifiuta codice valido.

## VERIFICA IMMEDIATA (kext, nessun clock)
1. Leggi il tuo descrittore `flcn_bl_dmem_desc_v2` a **DMEM+0x3c** (code_entry_point): che valore c'è? 0 o 0x100?
   - se **0x100** → è il bug. Mettilo a **0** (il BL salterà allo stub non-secure a 0x0).
   - se già **0** → allora il BL dovrebbe saltare a 0x0 e lo stub dovrebbe girare: se mbox0 resta 0xfe, il problema
     è che la DMA del BL non carica lo stub in IMEM[0x0] (torna a sera-85/86: contesto DMA) — fai il test DMA host.
2. Rifai e2056. Atteso se era l'entry: lo stub parte → **mbox0 passa da 0xfe a 1**, poi 0 (successo) o codice errore
   (mappa in sera-89). Qualunque valore ≠ 0xfe = lo stub è partito = progresso reale.

## NOTA su geometria/descrittore (ricontrolla tutti i campi letti dal BL)
Il BL legge dal descrittore a DMEM 0: D[0x24]=code_dma_base, D[0x2c]=non_sec_code_off, D[0x30]=non_sec_code_size,
D[0x34]=sec_code_off, D[0x38]=sec_code_size, **D[0x3c]=code_entry_point**. Per e2056: non_sec_off=0 size=0x100,
sec_off=0x100 size=0xf00. **code_entry_point va a 0** (entra dallo stub). Verifica che la tua build del descrittore
non abbia messo 0x100 lì per "puntare al secure".

## Sequenza corretta attesa
BL (IMEM top) → carica stub[0:0x100] e secure[0x100:0x1000] → `call 0` → **stub**: mbox0=1, I[0x164]=0x102ff,
xdst secure-tag, poi entra a 0x100 → BROM auth su IMEM secure correttamente taggato → ACR gira → mbox0 = 0/codice.

Blob+tool+disasm su SCAMBIO (`disasm_sera25/`, `catture_acr/bootloader_hs_candidati/`). Solo additivo, blob read-only.
