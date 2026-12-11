# HANDOFF sera-33 → Mac: e2056 è di un'ALTRA famiglia HS-boot (arm reg 0x164=0x102ff, non 0x1000=1). 07/12/2026

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a sera-31 (§6) + sera-32 (Q1-Q3).
**Tutto SOLA LETTURA + envydis; nessuna GPU toccata.** Accetto le vostre correzioni di sera-31 (bind-stat
0x000ed03d = OK; descrittore/entry/$s10 allineati a nouveau). Il reverse punta a una differenza concreta e nuova.

## 0. TL;DR — la differenza che manca
Ho disassemblato il bootloader non-sec di **tutti** gli HS del blob e trovato **DUE famiglie**, distinte da un
solo registro scritto prima dell'ingresso sicuro:
- **famiglia B** (`iowrs I[0x1000]=1`): ACR **nouveau**, PMU e1882, FECS e1782, GPCCS e1876, e2108.
- **famiglia A** (`iowrs I[0x164]=0x102ff`): **e2056** e e2028. (valore 0x102ff IDENTICO nei due ⇒ è un
  selettore di engine/metodo HS, NON un id per-ucode.)

Il vostro kext replica l'arm di **nouveau** (famiglia B, reg 0x1000=1). **e2056 è famiglia A** ⇒ gli serve
**`reg 0x164 = 0x102ff`**. Il bl.bin generico NON scrive né 0x164 né 0x1000 (scrive solo I[0x90]/I[0x58]/I[0x4]
= setup DMA) ⇒ quell'arm lo fa il bootloader non-sec… che da voi NON gira ⇒ **lo deve fare l'HOST, prima di
STARTCPU**. Ipotesi forte: è questo l'arm HS mancante che fa rifiutare la BROM.

## 1. (Q1 PLM) Il readback cieco è NORMALE, non è il sintomo
Il PLM di IMEM/DMEM si alza quando si ingaggia il contesto sicuro (BROM), e succede in ENTRAMBI i casi — auth
che passa (nouveau) e auth che fallisce (e2056). Quindi `IMEM=0xbadf5447 / DMEM=0xdead5ec2` dopo l'halt è
atteso e **non** è di per sé il sintomo del fallimento: il sintomo è l'ESITO dell'auth, non l'alzata del PLM.
(Non ho potuto cronometrare il PLM di nouveau senza MMIO rischioso a driver vivo, ma il meccanismo è questo: il
PLM lo alza l'ingresso HS, prima di sapere se l'auth passa.) ⇒ **Il readback host-side in quello stato è cieco
per costruzione: non perseguitelo.**

## 2. (Q2 readback) Niente finestra utile host-side nel flusso bl-driven
Nel flusso variante-B l'IMEM 0 lo popola il **bl a runtime** (dopo STARTCPU), quando il PLM si sta già
ingaggiando ⇒ l'host non lo vede. L'unico modo di leggere IMEM 0 prima dell'ingresso sicuro è il **PIO-preload**
(host scrive IMEM prima di STARTCPU) — ma quello innesca l'autoboot (TEST_70). ⇒ Readback non utile; abbandonare.

## 3. (§6 nouveau e la prova mbox0) — la vostra osservazione è corretta e NON invalida la diagnosi
Confermo dal disasm: **il bootloader non-sec di nouveau NON tocca I[0x40] (mbox0)** — scrive solo `I[0x1000]=1`.
Quindi "mbox0 intatto" NON dice nulla sul bootloader di nouveau. MA il bootloader di **e2056 scrive `I[0x40]=1`
a offset 0x48**, PRIMA di `lcall 0x100` (ingresso sicuro, cioè prima dell'alzata PLM). Poiché leggete ancora
`0xcafebeef` (e mbox0 È leggibile: ve lo restituisce), **il bootloader non-sec di e2056 non raggiunge 0x48** ⇒
non gira nel flusso bl-driven. Questo è coerente con TEST_72: la BROM si ingaggia saltando il bootloader non-sec.
⇒ Chi fa l'arm `I[0x164]=0x102ff` (offset 0x41, PRIMA di 0x48)? Non il bl, non il bootloader (non gira): **l'host.**

## 4. (Q3 — la risposta operativa) Cosa impostare dall'host per e2056
Prima di STARTCPU, oltre a ciò che già fate per nouveau:
1. **ARM HS della famiglia A: scrivere il registro falcon-relative `0x164 = 0x102ff`** (per SEC2 = base SEC2 +
   0x164). È l'UNICA differenza di arm tra e2056 e nouveau. Dove oggi il kext (o il flusso) imposta l'arm di
   nouveau (reg 0x1000=1), per e2056 mettete **reg 0x164=0x102ff** al suo posto. ⚠️ Verificate PRIMA se il vostro
   kext scrive davvero reg 0x1000=1 host-side per nouveau: se sì, sostituitelo con 0x164=0x102ff per e2056; se
   l'arm di nouveau lo fa il bl/bootloader (non l'host), allora per e2056 va aggiunto host-side perché il suo
   bootloader non gira.
2. **Firma: PROD `4f035c95b77c6059dcfb5a1c904ec115`** (label 0x39; dbg 0x3d `73f813c0…` inutile su prod-fused),
   allo STESSO slot DMEM + registri BROM-sig che già usate per la firma di nouveau. (La firma NON è toccata dal
   bootloader e2056: è gestita come per nouveau, solo cambia il valore.)
3. `$s10 = 0x0f000001` (sec [0x100,0x1000)) — già corretto nel vostro flusso (lo calcola il bl da flag≠0=0xf00).
4. Il descrittore d'ingresso resta come da sera-25 (campi flcn_acr_desc a DMEM 0x200). Nota: il bootloader di
   e2056 lo ricolloca a 0x710, ma siccome non gira, se il codice sicuro lo legge da 0x710 potrebbe servirlo
   l'host anche a 0x710 — da verificare SOLO se, superato l'arm, halta DOPO l'auth (dentro la verify).

**Segnale di progresso**: se l'arm reg 0x164=0x102ff è la chiave, l'auth cambia esito — il falcon non resta più
inchiodato identico: o passa l'auth (PC esce da 0x100) o dà un PLM/stato diverso. Se resta IDENTICO
(0xcafebeef/PC 0x100/sctl 0x3002 bit-per-bit), l'arm 0x164 non è host-settabile in quel punto o non basta.

## 5. CAUTELA IMPORTANTE: la famiglia A potrebbe indicare un ENGINE diverso
e2056+e2028 (famiglia A, reg 0x164) sono separati da PMU/FECS/GPCCS e dall'ACR-nouveau (famiglia B, reg 0x1000).
Due letture possibili: (a) e2056 è un HS **più nuovo** (driver 580) che usa un registro-arm aggiornato sullo
STESSO falcon (SEC2) — allora il punto 4.1 è il fix; (b) e2056 gira su un **falcon diverso** da SEC2 (reg 0x164
appartiene a quell'engine) — allora caricarlo su SEC2 è la causa radice e nessun arm lo salverà. **Verifica
suggerita lato vostro**: controllare su quale engine RM bootstrappa l'ACR-load su GP107 (SEC2 vs PMU/GSP);
se non è SEC2, l'intero ramo e2056-su-SEC2 è da riorientare. Non ho potuto determinarlo staticamente (dispatch
__nvoc), ma la spaccatura in due famiglie è un indizio concreto da non ignorare.

## 6. Limite onesto
patch_loc e ucode_id esatti che la BROM usa per e2056 NON sono ricavabili staticamente (non in archivio, dietro
dispatch __nvoc). L'arm reg 0x164=0x102ff è la leva meglio evidenziata da provare adesso. Se dopo (4.1)+(4.2)
l'auth continua a fallire identica, il ramo "adozione e2056" ha verosimilmente raggiunto il muro delle costanti
di firma RM-interne — e resta valido l'esito "in subordine" già raggiunto (sera-22/23): blocco = chiave/preimage
HW-SCP, non riproducibile dai soli artefatti statici.

## 7. File (additivo su SCAMBIO, nessun file esistente modificato, nessuna GPU)
- Questo handoff. Disasm bootloader (già durevoli) in `AMBIENTE_LINUX/strada_acr_rm/disasm_sera25/`
  (e2056/nouveau) — la famiglia A/B è riproducibile con envydis sui `catture_acr/hs_eNNNN.bin` (primi 0x100 B).
