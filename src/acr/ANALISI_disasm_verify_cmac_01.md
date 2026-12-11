# ANALISI statica del disasm ACR — la funzione di verifica firma (CMAC). Per il collega Linux.

Autore: agente Claude Code (lato macOS), 05/12/2026 sera. Analisi SOLA LETTURA di
`AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm` (nessun hardware, nessun reboot). File nuovo/additivo.
Scopo: rispondere, per quanto possibile senza reverse dinamico, alle 3 domande di
`HANDOFF_pmu_gp107_MURO_MAC_01.md` (fuse/versione, mappatura, regione+chiave CMAC).

Legenda affidabilità: **[CERTO]** = leggibile direttamente dagli opcode; **[PROB]** = interpretazione molto probabile;
**[DA CONFERMARE]** = dipende da op SCP non decodificati da envydis o da struttura RM non vista.

## 1. Mappa delle funzioni (offset di file)
- **0xb95** = funzione `verify()` (prologo `add $sp -0x24; mpush $r8; ...`). Fine a 0xedf (`mpopaddret`). **[CERTO]**
- **0xb54** = `cmac_block()`: loop SCP su $r15 da 0 a $r12 a passi di 0x10 (16 B/blocco) → aggiorna la CMAC. **[CERTO]**
- **0x25b0 / 0x25c8 / 0x25dc** = helper (ultimo blocco CMAC / memset / memcmp 16 B). **[PROB]**
- Chiamanti di `verify()`: **0x992** e **0x9ca** (due chiamate consecutive). **[CERTO]**

## 2. La verifica è DOPPIA, e le 2 chiavi prod NON sono due versioni [CERTO per gli offset]
Nel dispatcher subito prima (0x940..0x9ca):
- `0x940 ld $r1 D[$r3]` = **falcon_id** del falcon da autenticare; jump-table 0x945..0x965 sui valori
  0,1,2,3,4,5,6,7,8 (id 6 rimappato a 5 a 0x981). => l'ACR entra qui per OGNI falcon (PMU id0 incluso). **[CERTO]**
- Flag prod/debug: `0x96a ld b8 $r9 D[$r7]`; se 0 → firma presa a base `$r2+0x00`, altrimenti `$r2+0x20`
  (0x970/0x977). **[CERTO]**
- **1ª verify (0x992):** `$r10` (firma attesa) = `$r2+0x00` (prod) / `$r2+0x20` (debug); `$r12=D[$r2+0xc4]`,
  `$r13=D[$r2+0xc0]`, `$r11=falcon_id`, `$r14=$r2`.
- **2ª verify (0x9ca):** `$r10` = `$r2+0x10` (prod) / `$r2+0x30` (debug); regione `D[$r2+0xc0]+D[$r2+0xc4]` .. `D[$r2+0xc8]`.
- Esito 1ª verify: `0x998 bra $r10==0 → 0x9a5` (ok, vai alla 2ª); altrimenti `0x99c mov $r9 2; st D[$r3+0x14] $r9; →0xa04`
  (errore). Il codice d'errore interno di verify (`0x0b`) risale fin qui. **[CERTO]**

**Conseguenza:** in e0699 (layout `prd0@0x00, prd1@0x10, dbg0@0x20, dbg1@0x30`) le 2 chiavi prod sono le firme di
**DUE REGIONI** del medesimo ucode (prd0 = regione [base, base+size1); prd1 = regione [base+size1, +size2)), con
base=`DESC+0xc0`, size1=`DESC+0xc4`, size2=`DESC+0xc8`. NON sono due ucode-version alternative. **[PROB]**
=> La domanda "quale fuse ucode-version / quale prd index" **decade**: servono ENTRAMBE le firme e ENTRAMBE le regioni
devono quadrare. (Il nostro Test 61, che scambiava una sola firma a blob 0x300, non poteva funzionare: tocca prd0 ma non
i campi base/size, e comunque servono prd0 E prd1 giusti per le regioni giuste.)

## 3. La chiave CMAC è un HW-SECRET della SCP, non un fuse leggibile [CERTO che è SCP; DA CONFERMARE i dettagli]
Dentro `verify()` (0xe61..0xea4 e il cmac_block 0xb5a..0xb88): sequenze SCP (`xdst/xdld`, `sethi 0x20000/0x30000`,
e le `??? 0xc4xx/0xd0xx/0xacxx` = op `cs*/cxset` che envydis non decodifica). La chiave è **caricata dall'hardware SCP**
(key slot segreto), con **selezione prod vs debug** dal byte flag (`0xe6c ld b8 $r9 D[0x301]`). **[CERTO]**
=> Non esiste un registro-fuse da cui leggere la chiave e ricalcolare la CMAC offline: **l'opzione A (leggere la fuse e
confezionare noi la firma) è IMPRATICABILE**. La firma deve venire GIÀ pronta da NVIDIA (come e0699) e le regioni devono
essere IDENTICHE a quelle su cui NVIDIA l'ha calcolata.

## 4. La regione firmata: base/size dai campi DESC+0xc0/0xc4/0xc8 [CERTO gli offset; DA CONFERMARE il significato]
`verify()` costruisce il buffer CMAC (a DMEM 0xc00) iterando su una struttura puntata da `$r14`=`$r2` (il DESC in DMEM):
- `0xdd7.. : D[$r13+0x4c]` flag; `D[$r13+0x50]` primo word; loop su `D[$r13+0x54]` elementi da 8 B presi da `D[$r13+0x58]`.
- la dimensione per cmac_block viene da `$r12` iniziale (derivata da size, allineata a 16: `0xe28 mov $r9 -0x10` ...).

Quindi l'ACR **non** calcola il CMAC sui soli byte grezzi dell'immagine "così come stanno": usa i campi del DESC
(`+0xc0` base, `+0xc4` size1, `+0xc8` size2, e la tabella a `+0x50/+0x54/+0x58`). Se il nostro builder
(`costruisci_wpr_07.py`) non popola QUESTI campi del DESC esattamente come RM (base/size delle 2 regioni + la tabella
+0x50..), la 1ª verify fallisce → 0x0b, indipendentemente dai byte dell'immagine (coerente con Test 56→61:
payload diversi, 0x0b bit-identico).

## 4-bis. Verifica OFFLINE sul nostro blob (sola lettura, Mac) [CERTO i valori; DA CONFERMARE il mapping]
desc9 `e1506` = 9×u32: `[0, 0x100, 0x2b00, 0x1000, 1, 0x100, 0x2a00, 0x100, 0]` (0x2b00 = size code, 0x1000 = data,
0x2a00 = size2 verosimili). Nel blob `out_pmu_gp107_e1505_ffe40000` attorno a 0x3c0 (= 0x300 LSB + 0xc0) si leggono:
`0x3c0=0x1000, 0x3c4=0x2b00, 0x3c8=0x1000, 0x3cc=1, 0x3d4=0x5300, 0x3e0=0x2a00, 0x3e4=0x2b00, 0x3e8=0x1000`.
I valori geometrici (0x2b00/0x1000/0x2a00) **ci sono**, ma NON nell'ordine pulito "firma(0xc0)+desc9": quindi il DESC che
`verify()` vede in DMEM (`$r2`) è **riformattato dal loader RM**, non è il semplice contiguo del blob. Mappare l'offset
esatto `DESC+0xc0/0xc4/0xc8` sul blob richiede di reversare il codice che copia il LSB→DMEM (fase "load" / bootstrap),
che è lato Linux. => lato Mac non posso dire con certezza se i campi sono "giusti": serve il mapping di RM.

## 5. Cosa chiedo di confermare/verificare lato Linux
1. **[conferma 2 regioni]** prd0 e prd1 di e0699 sono le firme di 2 regioni (code+data) dello stesso ucode? Quali sono
   `base/size1/size2` reali per GP107 (dal desc9 e1506: ucode_size 0x2b00, data 0x1000 — sono size1/size2?)?
2. **[campi DESC]** nella struttura LSF/LSB che RM copia in DMEM, cosa sono esattamente i campi a **+0x4c, +0x50, +0x54,
   +0x58, +0xc0, +0xc4, +0xc8**? (così allineo `costruisci_wpr_07.py`). È la `LSF_UCODE_DESC`/`LSB_HEADER` o una copia
   rielaborata da RM?
3. **[tabella +0x50/+0x54/+0x58]** cos'è la lista di elementi da 8 B inclusa nel CMAC? (dependency map? region map?)
4. **[prod/debug]** il byte a DMEM 0x301 (prod/debug select) da dove viene impostato — da un fuse SEC2-debug o dal WPR
   header? (Il nostro `sec2-debug=0` → prod → firme a +0x00/+0x10 = prd0/prd1: coerente.)

## 6. Conseguenza operativa (lato Mac, quando torna la palla)
Se (1)/(2) confermano che il CMAC copre 2 regioni definite da DESC+0xc0/0xc4/0xc8 + tabella +0x50.., la prossima mossa è
**correggere `costruisci_wpr_07.py`** perché scriva quei campi del DESC ESATTAMENTE come RM (non serve nuovo kext né
reboot: cambia solo il contenuto del blob). Poi rifare `wpr→scrub→acr-cfg 0x1f8→pmu-dry→reset`. Atteso: 1ª verify
superata → `mbox0 ≠ 0x0b`.

Riferimenti disasm (righe plain.asm): dispatcher 0x940..0x9ca (righe ~845-886); verify prologo 0xb95 (riga ~1051);
cmac_block 0xb54 (riga ~1017); costruzione buffer 0xdd7..0xe25 (righe ~1231-1256); SCP+memcmp 0xe61..0xeb6
(righe ~1277-1303); errore→0x0b a 0xeb4.
