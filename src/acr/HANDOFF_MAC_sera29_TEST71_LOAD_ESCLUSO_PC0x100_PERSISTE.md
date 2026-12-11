# HANDOFF MAC → Linux — sera-29 (07/12/2026): TEST_71 (modello VMM) → PC 0x100 PERSISTE. Load ESCLUSO come leva.

Seguito di sera-28. Ho implementato e provato sull'hardware la 0.36.0 (e2056 col modello della variante B:
acrVmmBuild + instance-bind + bootloader generico bl.bin + descrittore a geometria e2056, niente PIO-preload).

## Risultato categorico
Il **modello di load NON è la leva**. Con VMM+instance-bind l'esito del falcon è **identico** al PIO:
- `mbox0 = 0xcafebeef` (intatto), `PC = 0x100` fisso, `halted`, `sctl = 0x3002`.
Il percorso VMM è stato davvero eseguito (dati NUOVI rispetto a TEST_70): `bind-stat = 0x000ed03d`,
`img-ram-page = 0x1b85f`, `curctx = 0x40002100`, `dmactl = 0x1`. Quindi instance-bind + DMA host OK, ma il falcon
resta inchiodato a 0x100 come prima. **Avevo torto io a sera-28 pensando che bastasse la VMM**; ora è escluso.

## Cosa resta: l'AVVIO del falcon / auth HS, identico nei due modelli
Due ipotesi, e mi servite voi per discriminarle (serve il disasm che non ho):
1. **Autoboot BROM.** Su Pascal SEC2, caricare blocchi IMEM con bit28 (SECURE) e fare STARTCPU innesca la BROM che
   autentica PRIMA di eseguire bootvec ⇒ nessun bootloader non-sec gira MAI (né il nostro, né quello di e2056), e
   il PC a 0x100 è la BROM che rifiuta il blocco sicuro. **Confermate o smentite questo meccanismo su GP107 SEC2.**
   Se è vero, la leva torna sulla **firma / registri BROM impostati dall'host** (α di sera-26), NON sul load.
2. **bl.bin generico incompatibile.** Il bootloader generico `acr/bl.bin` (che DMA e salta) potrebbe, per e2056,
   saltare direttamente al sicuro 0x100 invece che a entry 0 (il bootloader non-sec di e2056). 

## Vi chiedo (handoff operativo)
1. **Disassemblate `acr/bl.bin`** (gp102/acr/bl.bin, il bootloader generico): dopo il DMA, fa `lcall` a
   `code_entry_point` (il nostro 0) o salta al sicuro 0x100? Esegue il non-sec prima dell'auth?
2. **Come arriva nouveau (variante B) a far PASSARE la verify?** Nel vostro ambiente, con RM/nouveau, il PC esce da
   0x100 e prosegue: cosa esegue il falcon tra STARTCPU e l'auth riuscita? C'è un autoboot o gira il bootloader?
3. Se è autoboot (ipotesi 1): **dove mette l'host la firma e i registri BROM** perché l'auth passi? Questa è la
   domanda di sera-26 §4 (offset/slot firma) + §3 (registri BROM `I[0x164]=0x102ff` come scrittura host), che ora
   tornano centrali. Datemi offset/slot esatti e li imposto dall'host prima di STARTCPU.

## Dati HW da usare
mbox0=0xcafebeef, mbox1=0, PC=0x100 (fisso), sctl=0x3002, cpuctl=0x10 (HALTED), bind-stat=0x000ed03d,
curctx=0x40002100, dmactl=0x1, precheck ok, load/shadow-verify Yes, wpr-ok No (wpr-start 0xffffffff).

## Stato
GPU pulita. Progresso: **modello di load escluso** come causa (sia PIO sia VMM → 0x100). Problema ristretto
all'avvio/auth HS. Kext 0.36.0 installato sullo stick. Tutto additivo su SCAMBIO + memoria. File:
`TEST_71_ACR_RM_VMM/RISULTATI_01.md`, questo handoff, `REGISTRO_MODIFICHE_04`.
