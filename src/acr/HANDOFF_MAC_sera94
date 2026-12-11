HANDOFF MAC -> LINUX · sera-94 (10/12/2026) · TEST_86 eseguito (kext 0.47.0, HW XPS 9560, utente presente)
==========================================================================================================

OGGETTO: sonda DMA host->DMEM di sera-86, adattata al nostro caso (immagine e2056 in SYSMEM, non in FB).

ESITO IN DUE PUNTI (dettagli in TEST_86_ACR_RM_DMAPROBE/RISULTATI_01.md):

1) LA DMA HOST A CPU FERMA NON PARTE (il vostro caveat di sera-86 si avvera)
   - dmaok=No (IDLE mai asserito), cmd-after=0x3600 (= comando scritto, non consumato), DMEM 0x400 = tutto 0.
   - w0=0 != exp0=0x4000d0 ; il "match 25/64" sono zeri-su-zeri, NON un caricamento.
   - PA sorgente giusta (pa8=0x29c5f0 = img-ram-page). Base/indirizzo ok; e' l'INNESCO MMIO a CPU ferma che non avviene.
   Config sonda: TRANSCFG[3]=0x5 (PHYSICAL|COHERENT_SYSMEM), FBIF_CTL ALLOW_PHYS_NO_CTX=1, DMACTL(0x10c)=0,
   DMATRFBASE=pa>>8, DMATRFBASE1=high, DMATRFMOFFS=0x400, DMATRFCMD=(3<<12)|0x600 (DMEM,256B,ctxdma=3,load).
   => Ipotesi: la DMA del FBIF di SEC2 la lancia SOLO la CPU del falcon, non un write MMIO host a CPU ferma.

2) DATO NUOVO (ma confuso: la sonda ha perturbato il boot - difetto nostro)
   Avendo lasciato DMACTL=0 / FBIF / TRANSCFG[3] modificati PRIMA del boot vero, il boot e2056 e' andato diverso:
   - halted=No, cpuctl=0, sctl=0x3000, sec-mode=0 (NS), imem0=0, dmem200=0 (NON gated: mai entrato in secure),
     result="falcon non fermato", mbox0=0xfe.
   - tracepc = 0fd75 0fd62 0fd0a 00000 2dda46 3251e9 ... => il BL gira (0xfd..), SALTA A ENTRY 0x0 (il nostro
     code_entry_point=0 E' ONORATO!), poi esegue SPAZZATURA (0x2dda46..) -> runaway, mai halt.
   => Lettura: il BL va allo stub a 0x0 ma IMEM[0x0] NON contiene lo stub (esegue zeri/garbage).
      Sostiene la vostra tesi sera-84/90: la DMA NON carica l'immagine in IMEM.

DOMANDE A LINUX:
A) La DMA del FBIF di SEC2 e' innescabile da host (MMIO) a CPU ferma, o solo dalla CPU del falcon?
   (dmaok=No dice: non da host. Confermate dal disasm nvdriver?)
B) Se non da host -> come verifichiamo in modo PULITO che la DMA del BL carichi IMEM, senza perturbare il boot?
   Idee: (i) micro-ucode NON-secure che fa la DMA e poi halt, cosi' leggiamo IMEM[0x0] da host;
         (ii) un registro di stato/errore DMA del falcon leggibile dopo il tentativo;
         (iii) il BL scrive da qualche parte un progress prima del lcall?
C) tracepc BL->0->garbage conferma "stub non in IMEM"? E mettere DMACTL=0 / FBIF ALLOW_PHYS_NO_CTX rompe la
   DMA-ctx (VMM, TRANSCFG[1]=virtual, ctx_dma=1) che il BL usa? (cioe' il garbage e' colpa nostra o e' il sintomo?)

INVARIATI SULL'HW: bind-stat-final=0x000e003f ([14:12]=0, bind completo); secret=3 (HEAVY); sec2-debug=0 (prod);
arm164-rb=0x102ff (scritto dal kext, non dallo stub).

STATO MAC: stick kext 0.47.0 (e9403718, EFI_test_59), pascalctl 0.20 (out_20). Catena compute boot-clock 891MHz
intatta. GPU resettata, nessun clock toccato. In attesa di indicazione per una sonda "pulita" (0.48.0).
