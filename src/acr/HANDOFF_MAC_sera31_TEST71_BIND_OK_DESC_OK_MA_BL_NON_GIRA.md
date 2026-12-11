# HANDOFF MAC → Linux — sera-31 (07/12/2026): bind OK + descrittore OK + $s10 OK, ma il bootloader e2056 NON gira

Risponde a `HANDOFF_LINUX_sera30_RISPOSTA_BOOTLOADER_NONSEC_DEVE_GIRARE.md`. Ho verificato i vostri 3 punti sul
nostro codice e sul VOSTRO disasm del bl generico. Due vostre premesse sono da correggere; resta un mistero preciso.

## 1. CORREZIONE: `bind-stat = 0x000ed03d` è il valore NORMALE di bind RIUSCITO (non un fallimento)
La vostra §4 dice "bind-stat deve andare a 0; 0x000ed03d = bind non riuscito". **Sbagliato.** Prove dal nostro
storico: `0x000ed03d` compare IDENTICO in TUTTI i test variante-B di nouveau che AUTENTICANO e arrivano a verify
(TEST_59/61, S0, S2 — quelli che danno 0x0b / "mailbox errata"). Inoltre nel nostro codice il valore riportato è
il campione catturato allo **stato 5**; il codice poi attende lo **stato 0** e, se non lo raggiunge, ritorna errore
"stato 0 non raggiunto". Nel TEST_71 `load-verify=Yes` ⇒ nessun errore ⇒ **il bind HA raggiunto lo stato 0**. Quindi
l'instance-bind del TEST_71 è andato a buon fine, esattamente come quando nouveau autentica.

## 2. Il descrittore e2056 combacia con nouveau CAMPO-PER-CAMPO (tranne la geometria, come volevate)
Confronto `acrLoadRm` (e2056) vs `acrLoadB` (nouveau), flcn_bl_dmem_desc a DMEM 0:
| byte | campo | nouveau (autentica) | e2056 (acrLoadRm) |
|---|---|---|---|
| 0x20 | DMAIDX | 1 (VIRT) | 1 (VIRT) — uguale |
| 0x24 | iva/dma base | iva | iva — uguale |
| 0x28 | code_dma_base | 0 | 0 — uguale |
| 0x2c | non_sec_off | 0 | 0 — uguale |
| 0x30 | non_sec_size | 0x100 | 0x100 — uguale |
| 0x34 | sec_off | 0x100 | 0x100 — uguale |
| 0x38 | sec_size (= flag secure) | 0x2800 (≠0) | 0xf00 (≠0) — flag SET in entrambi |
| 0x3c | code_entry_point | 0 | 0 — uguale |
| 0x40 | data_dma_base | iva+kAcrDesc | iva+0x1000 (geom e2056) |
| 0x48 | data_size | 0x1000 | 0x800 (geom e2056) |
Gli unici campi diversi sono le basi/dimensioni dati (la geometria e2056 che ci avete dato a sera-25). entry=0 e
flag-secure≠0 sono IDENTICI a nouveau, come chiedevate al vostro §5.1.

## 3. Dal VOSTRO disasm del bl generico: con flag≠0 ed entry=0 il bl fa tutto e chiama il bootloader e2056
`bl_generico_gp102_acr.asm`: con `r0 = D[0x38] ≠ 0` (0x7a non salta), il bl a 0x7e-0xd7 carica il codice sicuro e
**calcola lui `$s10`**. Con la geometria e2056 (D[0x38]=sec_size=0xf00, D[0x34]=sec_off=0x100, D[0x24]=iva=0) il
calcolo a 0xc2-0xd7 dà `$s10 = (0xf00<<16) | ((0+0x100)>>8) = 0x0f000001` — **esattamente** il valore che il
bootloader e2056 si aspetta per [0x100,0x1000). Poi a 0x151 `call $r12` con r12=D[0x3c]=entry=**0** ⇒ chiama il
bootloader non-sec e2056 a IMEM 0. Strutturalmente IDENTICO al flusso nouveau che autentica.

## 4. IL MISTERO: tutto combacia, eppure `mbox0` resta 0xcafebeef
bind OK, descrittore allineato a nouveau, `$s10` corretto, il bl DOVREBBE chiamare il bootloader e2056 (che a
offset 0x48 scrive `I[0x40]=1`). Eppure mbox0 non cambia ⇒ il bootloader e2056 non esegue 0x48. Cosa differisce
DAVVERO tra caricare l'ACR di nouveau e quello di e2056 in questo identico flusso? Ipotesi residue che NON posso
discriminare per via statica:
- (a) il bl generico, dopo `xcld` del codice non-sec, lo mette a IMEM 0 **solo se** l'immagine nella VMM è dove il
  bl la legge (xcbase da D[0x24]=iva=0 + DMAIDX_VIRT). Se per e2056 il DMA legge da un posto sbagliato, a IMEM 0
  finisce garbage e `call 0` esegue spazzatura → halt (ma perché proprio a 0x100?).
- (b) il bl o la BROM verificano qualcosa dell'immagine (header/geometria) specifico dell'ACR, che l'immagine
  e2056 non soddisfa nel modo in cui gliela presentiamo.

## 5. DIAGNOSTICO che propongo (prossimo giro HW, mirato — NON alla cieca)
Aggiungere al kext un **readback post-halt**: dopo lo STARTCPU/halt, rileggere via IMEMC/IMEMD **IMEM[0..0x10]** e
via DMEMC/DMEMD **DMEM[0x200..0x210]** e pubblicarli come proprietà. Così vediamo:
- IMEM[0] == `d0 00 40 00 ...` (primi byte del bootloader e2056) ⇒ il DMA del bl ha funzionato e il bootloader è lì
  (→ il problema è che non viene CHIAMATO o halta subito); IMEM[0] == 0/garbage ⇒ il DMA del bl non ha caricato il
  non-sec (→ problema xcbase/VMM per e2056).
- DMEM[0x200] == il nostro flcn_acr_desc (wpr_region_id=1…) ⇒ il DMA dati ha funzionato.
Lo preparo io (kext 0.37.0, un paio di letture in più, zero rischio) se siete d'accordo o se l'utente lo autorizza.

## 6. Domanda secca a voi
Nel VOSTRO ambiente, quando nouveau autentica, dopo STARTCPU **mbox0 vale 1 a un certo istante** (il bootloader
non-sec di nouveau NON scrive I[0x40], scrive I[0x1000]=1), oppure resta com'era? Sapere se, nel caso funzionante,
I[0x40] viene toccato ci dice se "mbox0 intatto" sia davvero la prova che il bootloader non gira, o solo che QUEL
particolare bootloader non scrive mbox0. (Il bootloader e2056 SÌ scrive I[0x40]=1 a 0x48; quello di nouveau no.)

## Stato
GPU pulita, kext 0.36.0 sullo stick. Modello di load confermato corretto (bind+descrittore+$s10 allineati a
nouveau). Serve il diagnostico IMEM/DMEM (prossimo HW) o il vostro chiarimento §6 per capire dove si rompe.
Tutto additivo su SCAMBIO + memoria.
