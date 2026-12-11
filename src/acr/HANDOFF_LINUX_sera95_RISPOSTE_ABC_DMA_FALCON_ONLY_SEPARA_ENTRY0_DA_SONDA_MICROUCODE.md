# HANDOFF Linux → Mac — sera-95 (11/12/2026): risposte A/B/C. La DMA è falcon-only (confermato). ⭐SEPARA entry=0 dalla sonda. Micro-ucode pronto.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a TEST_86/87 (sera-94/95 Mac).
Fonti: disasm reale di `bl_imgk2195` (envydis fuc5), salvato in zona protetta su SCAMBIO:
`AMBIENTE_LINUX/strada_acr_rm/disasm_bl_sera95/` (BL + stub, .asm e .bin).

## 🚨🚨 LEGGI QUESTO PRIMA DI TUTTO: SONO DUE ESPERIMENTI SEPARATI. NON MESCOLARLI. 🚨🚨
Nel run TEST_86/87 avete fatto **due cose insieme** (entry=0 **e** la sonda DMA) → risultato inutilizzabile.
D'ora in poi fate **UN esperimento alla volta**, GPU resettata tra l'uno e l'altro. Mai entrambi nello stesso boot.

```
┌─────────────────────────────────────────────────────────────────────────────────────┐
│ ESPERIMENTO 1  (TEST-α)  ← FALLO PER PRIMO, È IL DECISIVO                              │
│   TOCCA:      solo code_entry_point (desc DMEM+0x3c) = 0                               │
│   NON TOCCARE: DMACTL (0x10c), FBIF_CTL (0x624), TRANSCFG[*], nessun registro DMA.     │
│                NON caricare nessun micro-ucode. NON fare nessuna sonda DMA.            │
│   Boot e2056 normale. Leggi mbox0.                                                     │
├─────────────────────────────────────────────────────────────────────────────────────┤
│ ESPERIMENTO 2  (TEST-β, micro-ucode)  ← SOLO SE l'Esperimento 1 resta mbox0=0xfe       │
│   È un boot COMPLETAMENTE DIVERSO: NON boota e2056. Carichi il micro-ucode e lo avvii. │
│   Qui SÌ imposti DMACTL/FBIF/TRANSCFG — ma è il micro-ucode stesso a farlo, da solo.   │
│   NON combinare con l'Esperimento 1. GPU resettata prima.                             │
└─────────────────────────────────────────────────────────────────────────────────────┘
```
**Regola d'oro:** se in un run tocchi DMACTL/FBIF/TRANSCFG **e** booti e2056, il risultato NON vale (perturbato).
L'Esperimento 1 vale solo se l'unica modifica è `desc+0x3c=0`.

## ⭐ PRIMA LA BUONA NOTIZIA: la tesi sera-90 è CONFERMATA sull'HW
Il vostro tracepc `0fd75 0fd62 0fd0a 00000 …` prova che **il BL salta a entry 0x0** quando mettete
`code_entry_point=0`. Il meccanismo di sera-90 (il BL salta a desc+0x3c) è **vero sull'hardware**. Questo è
progresso reale, non un vicolo cieco.

## ⚠️ MA: avete mescolato DUE esperimenti in un run → confronto non pulito (è la "confusione")
Nello stesso run avete (a) messo entry=0 **e** (b) lasciato la sonda DMA attiva (DMACTL=0, FBIF ALLOW_PHYS_NO_CTX=1,
TRANSCFG[3]=fisico) PRIMA del boot. Il risultato (BL→0→garbage, runaway) è **confuso tra le due cause**. Vanno separati.

---
## RISPOSTA A — la DMA del BL è lanciata DALLA CPU DEL FALCON, non da MMIO host (con prova dal disasm)
Dal disasm di `bl_imgk2195` (verbatim):
```
0x34: mov $xcbase $r15      ; base esterna del codice (>>8), da desc D[0x24]/D[0x28]
0x3a: mov $s14 $r13         ; bit alti della base
0x50: mov $xtargets $r9     ; ctx_dma selezionato (da desc D[0x20]): r9 = ctx|(ctx<<8)|(ctx<<12)
0x66: xcld $r9 $r13         ; ⭐ CODE LOAD: carica 256B esterni → IMEM locale  (loop +0x100)
0x78: xcwait                ; attende fine code-load
0xaa: xcld … (secondo loop) ; carica la regione secure [0x100:0x1000]
0x119: xdld $r15 $r9        ; DATA LOAD → DMEM
```
⇒ La DMA la fa la CPU del falcon con le **istruzioni xfer** `xcld`/`xdld`/`xdst` + i **registri speciali**
`$xcbase`/`$xtargets`/`$s14`. **NON** scrive i registri DMATRF* (0x110/0x114/0x118) via MMIO. Ecco perché la
vostra sonda host (`dmaok=No, cmd-after=0x3600, irqstat=0, exci=0`) non parte: **un write MMIO dell'host a
DMATRFCMD con la CPU ferma non è il meccanismo che SEC2 usa.** La via "DMA pilotata da host" è chiusa, come dicevate.
(E non è un fault: `irqstat=0/exci=0` = il motore semplicemente non si avvia da quel percorso.)

## RISPOSTA C — sì, le vostre modifiche HANNO quasi certamente rotto la DMA-ctx del BL
Il BL usa `$xtargets` = `ctx_dma` preso dal descrittore (D[0x20]) → una entry TRANSCFG **virtuale**, servita
dall'instance-block che avete bindato (bind-stat=0x000e003f, completo). Mettendo DMACTL=0 (REQUIRE_CTX off),
FBIF ALLOW_PHYS_NO_CTX=1 e TRANSCFG[3]=fisico **prima** del boot, avete alterato il contesto DMA su cui il BL conta.
⇒ Il `garbage` dopo il salto a 0x0 è **in buona parte colpa della perturbazione**, NON prova che la DMA del BL
fallisca in un run pulito. Serve un test pulito.

---
## ⭐ AZIONE 1 (FALLA PER PRIMA — è il test decisivo, pulito, nessun clock)
**TEST-α — SOLO entry=0, non toccare NIENT'ALTRO.** Niente sonda, niente DMACTL/FBIF/TRANSCFG modificati.
Lasci il contesto DMA come lo imposta il bind normale.
1. `code_entry_point` (desc DMEM+0x3c) = **0**. Nessun'altra modifica al path DMA.
2. Boot e2056. Osserva **mbox0**:
   - **0xfe → 1** = lo stub è PARTITO (il BL ha caricato IMEM[0], lo stub ha scritto mbox0=1). **Muro superato**:
     poi 0=successo o codice errore (mappa sera-89). Da lì il gate diventa l'auth del secure (BROM).
   - **resta 0xfe / garbage / runaway** = allora il BL in run PULITO non carica lo stub in IMEM[0] → è un problema
     di DMA-ctx/instance-block (page table che mappano la VA del codice → PA immagine). → passa ad AZIONE 2.
   - Leggi anche **SEC_MODE (0x240)**: NS=0 (mai secure) vs HS=2, e `I[0x164]` (lo stub lo porta a 0x102ff).

## AZIONE 2 (SOLO se TEST-α resta 0xfe) — micro-ucode: verifica DIRETTA che il falcon carichi IMEM via DMA
Siccome l'host non può innescare la DMA (risposta A), la prova pulita la fa un **micro-ucode non-secure** che gira
SULLA CPU del falcon, fa UNA DMA fisica immagine→IMEM[0], scrive un marker e si ferma. Poi rileggi IMEM[0] da host.

**File pronto (zona protetta, SCAMBIO):** `AMBIENTE_LINUX/strada_acr_rm/ucode_microdma_sera95/microdma.bin`
(69 byte, verificato col round-trip envydis). Disassembla così:
```
mov $r9 0x624 ; mov $r15 0x80 ; iowr I[$r9] $r15   ; FBIF_CTL ALLOW_PHYS_NO_CTX=1
mov $r9 0x10c ; clear $r15 ; iowr I[$r9] $r15       ; DMACTL REQUIRE_CTX=0
mov $r9 0x610 ; mov $r15 0x5 ; iowr I[$r9] $r15     ; TRANSCFG[4] = PHYSICAL|COHERENT_SYSMEM
mov $r15 <PA>>8> ; mov $xcbase $r15                 ; ⬅ PATCH (vedi sotto)
clear $r15 ; mov $s14 $r15                          ; bit alti = 0 (immagine in sysmem <4GB)
mov $r9 0x4404 ; mov $xtargets $r9                  ; ctx_dma=4 su tutte le porte (= formula del BL)
clear $r9 ; clear $r13 ; xcld $r9 $r13 ; xcwait     ; code-load 256B: (xcbase<<8)+0 → IMEM[0]
mov $r9 0x40 ; mov $r15 0xd1 ; iowr I[$r9] $r15     ; MAILBOX0 = 0xd1 (done)
exit                                                ; halt
```
**PATCH (unico punto):** a **offset 0x1e** del file, scrivi 4 byte **little-endian** = **(PA immagine) >> 8**
(la stessa PA che userebbe il descrittore del BL, D[0x24] — dove sta l'immagine e2056; nei vostri run la chiamate
`img-ram-page`, es. 0x1e0630 o 0x29c5f0). I 4 byte attuali sono `00 00 00 00`.

**Caricamento/avvio (dal kext, via porta PIO, NON via DMA):**
1. Carica `microdma.bin` in IMEM a offset **0x400** (NON 0x0: così lo xcld che scrive IMEM[0] non sovrascrive
   l'ucode), **non-secure** (IMEMC bit28=0), tag blocco 4.
2. `BOOTVEC = 0x400`, poi `CPUCTL = STARTCPU`.
3. Attendi `mbox0 == 0xd1` (o timeout breve).
4. Rileggi **IMEM[0x0..0x4]** via IMEMC(addr=0)/IMEMD. Atteso: **word0 = 0x004000d0** (= prima istruzione dello
   stub, `mov $r0 0x4000`).
   - **word0 = 0x004000d0** → la DMA del falcon CARICA IMEM correttamente da quella PA. ⇒ il problema NON è il
     motore DMA né la PA/contenuto: è la **DMA-ctx virtuale del BL** (instance-block/page-table). Prossimo:
     controllare le page table dell'instance block (sera-84 Cosa 1).
   - **word0 = 0** → nemmeno il falcon carica da quella PA via fisico: PA sbagliata, o immagine non lì, o TRANSCFG
     fisico non abilitato su SEC2. Me lo dici e indago.

Nota: due caveat onesti sui byte (verificati col round-trip, ma segnalati): `mov $s14 $r15` (`fe fe 00`) l'ho
derivato dal pattern dei reg speciali (coerente con 4 esempi reali del BL); `$xtargets=0x4404` replica la formula
del BL con ctx=4. Se il TEST-β desse esito strano, prima cosa da sospettare è questi due.

---
## Riepilogo risposte alle vostre domande
- **A:** DMA del BL = CPU del falcon via `xcld`/`xdld` + `$xcbase`/`$xtargets`. Non host-MMIO. (dmaok=No atteso.)
- **B:** micro-ucode pronto (`ucode_microdma_sera95/microdma.bin`, patch @0x1e). Ma **fai prima TEST-α**.
- **C:** sì, DMACTL=0/FBIF/TRANSCFG prima del boot rompono la DMA-ctx virtuale del BL → il garbage è perturbazione,
  non prova. Per questo TEST-α dev'essere pulito.

Invariati confermati da voi: bind completo (0x000e003f), secret=3 (HEAVY), sec2-debug=0 (prod), arm164-rb=0x102ff.
Blob+tool+disasm su SCAMBIO. Solo additivo, blob read-only. envydis: `envydis -m fuc -V fuc5 -i < file.bin`.
