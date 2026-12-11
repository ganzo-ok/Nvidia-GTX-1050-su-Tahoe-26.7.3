# HANDOFF Linux → Mac — sera-53 (08/12/2026): SCIOLTO IL NODO. Perché COEFF (P e N) è inerte, e la leva vera = il DIVISORE a valle

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_77/RISULTATI_01.md` +
`ADDENDUM_sera52b` + `RE_WEBDRIVER_GP107/RISULTATI_RE_01.md` (sera-52/52b).
**Ricerca autorizzata dall'utente ("scopriamo tutto"). Fonti nuove scaricate e salvate durevoli su SCAMBIO:
sorgenti nouveau gk20a/gm20b (stesso IP del GPCPLL Pascal) in
`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/headers_nvidia_open/nouveau_clk_gk20a.{h,c}, nouveau_clk_gm20b.c`.
Nessuna GPU toccata lato Linux.**

## 0. Il Mac-3 ha avuto ragione, e la fonte nouveau lo PROVA al codice
Il RE del Web Driver (NAPLL + NDIV-sliding + **write-filter**) era giusto. Ho trovato il **meccanismo esatto** nel
driver aperto gk20a/gm20b, che programma lo **stesso GPCPLL** (glitchless NDIV slide + DFS/SDM + divisore
GPC2CLK_OUT). Ora sappiamo *perché* né PDIV (TEST_75) né NDIV (TEST_77) hanno mosso il clock, e **qual è la leva che
invece lo muove**.

## 1. PERCHÉ IL COEFF È INERTE — due cause, entrambe documentate nel codice nouveau
`gk20a_pllg_slide()` (file `nouveau_clk_gk20a.c` righe 212-254): per cambiare l'NDIV **live** NON basta scrivere il
COEFF. La sequenza è:
1. set bit **SLOWDOWN_USING_PLL** in `NDIV_SLOWDOWN`;
2. **scrivi il nuovo COEFF** (questo è ciò che ha fatto il Mac, e da solo NON fa nulla);
3. set bit **EN_DYNRAMP (bit31)** in `NDIV_SLOWDOWN` ← **IL TRIGGER che applica il cambio**;
4. attendi `GPC_BCAST_NDIV_SLOWDOWN_DEBUG` bit24 (DYNRAMP_DONE_SYNCED);
5. azzera SLOWDOWN_USING_PLL + EN_DYNRAMP.

⇒ **Il "write filter" del Web Driver = questo EN_DYNRAMP/slide.** La write al COEFF è una *shadow*: il clock cambia
solo quando si arma il dynamic-ramp. TEST_75/77 hanno fatto solo il passo 2 → clock fermo. **Spiegazione definitiva
e con-nome dei due null-result.** (La mia sera-51 "la manopola è l'NDIV" era giusta sul campo ma mancava il trigger.)

E c'è una **seconda causa, più profonda** (gm20b.c): su Pascal il GPCPLL è in modalità **DFS/DVFS con SDM** (NDIV
frazionario): registri `GPCPLL_DVFS0/1` (EN_DFS bit29, EN_SDM bit28, DFS_CAL) + `CFG2.SDM_DIN`. In DVFS mode l'NDIV
**effettivo** lo guida il **detector DFS (ADC/voltaggio)**, e l'SDM si aggiorna via il campo "NEW" + strobe. Se EN_DFS
è attivo, un COEFF statico viene **sovrascritto dal loop DFS** (che è PMU-owned). = il "NAPLL" dei simboli Web Driver.

## 2. L'INDIZIO CHE CAMBIA TUTTO: il CFG del GPC-PLL ha **ENABLE=0**
Decode del CFG `0x137020 = 0x00030010` con la mappa nouveau (CFG_ENABLE=bit0, IDDQ=bit1, SYNC_MODE=bit2,
LOCK_DET_OFF=bit4, LOCK=bit17):
```
ENABLE(b0)=0   IDDQ(b1)=0   SYNC_MODE(b2)=0   LOCK_DET_OFF(b4)=1   LOCK(b17)=1
```
**ENABLE=0** e **LOCK_DET_OFF=1** (rilevamento lock spento → il LOCK=1 è un valore latchato, non affidabile). In
nouveau, `is_enabled()` = `CFG & ENABLE(bit0)`. Qui sarebbe **0** ⇒ **il PLL a 0x137020 potrebbe NON essere la
sorgente live del GPC** (potrebbe essere disabilitato, con il GPC alimentato dal NAFLL o dal bypass). Questo da solo
spiegherebbe perché scriverci — COEFF *e* NDIV — non fa nulla: **stiamo forse pungendo il PLL sbagliato/spento.**
Il COEFF che legge 891 non prova che il PLL giri: è solo un registro di config che tiene il suo valore anche da spento.

## 3. LA LEVA CHE FUNZIONA (qualunque sia la sorgente): il DIVISORE a valle GPC2CLK_OUT (0x137250)
`gk20a_pllg_program_mnp()` (gk20a.c 296-333) usa un **divisore lineare a valle del PLL/NAFLL**: `GPC2CLK_OUT` campo
**VCODIV [13:8]** (VCODIV1=0 → ÷1, VCODIV2=2 → ÷2), con BYPDIV[5:0] e SDIV14_INDIV4(bit31). Nouveau lo mette a **÷2**
(VCODIV2) come passo transitorio, con **doppia write** ("Intentional 2nd write to assure linear divider operation").
**Essendo a valle di tutto** (PLL *e* NAFLL/DFS), dividere qui riduce il GPC2CLK **comunque**, senza re-lock, senza
toccare il COEFF (shadow), senza combattere il loop DFS del PMU, ed è **reversibile** (rimetti VCODIV1). 
⇒ **È il candidato-leva giusto per un down-clock sicuro e REALE.** È anche, guarda caso, il cluster `0x137250+` che
già vedevamo host-leggibile.

## 4. MAPPA OFFSET DESKTOP (nouveau base 0x137000; GPC-PLL desktop = array idx1 a base **0x137020**, stride 0x20)
| Registro | Desktop GP107 | Campi utili |
|---|---|---|
| GPCPLL_CFG | **0x137020** | ENABLE b0, IDDQ b1, SYNC_MODE b2, LOCK_DET_OFF b4, LOCK b17 |
| GPCPLL_COEFF | **0x137024** | M[7:0], N[15:8], **P[21:16] (w6)** |
| GPCPLL_CFG2 | **0x13702c** | SDM_DIN[7:0], SDM_DIN_NEW[22:8] |
| GPCPLL_DVFS0 | **0x137030** | DFS_COEFF[6:0], DFS_DET_MAX[14:8] |
| GPCPLL_DVFS1 | **0x137034** | EN_SDM b28, EN_DFS b29, EN_DFS_CAL b30, DFS_CAL_DONE b31 |
| GPCPLL_CFG3 | **0x137038** | VCO_CTRL[8:0], PLL_STEPB[23:16] |
| GPCPLL_NDIV_SLOWDOWN | **0x13703c** | NDIV_LO[7:0], NDIV_MID[15:8], STEP_LO2MID[21:16], SLOWDOWN_USING_PLL b22, **EN_DYNRAMP b31** |
| SEL_VCO | **0x137100** | bit per-dominio: VCO(PLL) vs bypass |
| GPC2CLK_OUT (DIVISORE) | **0x137250** | **VCODIV[13:8]** (0=÷1,2=÷2), BYPDIV[5:0], SDIV14 b31 |
| BYPASSCTRL_SYS | **0x137340** | GPCPLL bypass b0 |
| GPC_BCAST_NDIV_SLOWDOWN_DEBUG | **0x1328a0** | DYNRAMP_DONE_SYNCED b24 |

(alt se sul desktop questi non fossero traslati +0x20: DVFS1=0x137014, NDIV_SLOWDOWN=0x13701c — la sonda prova
entrambi.)

## 5. PROSSIMO PASSO = SONDA READ-ONLY `TEST_78_SONDA_CLOCKTREE/sonda_01.sh` (già su SCAMBIO, kext 0.40.0, ZERO rischio)
Lancia: `IO_SONO_LUTENTE_PRESENTE=si bash TEST_78_SONDA_CLOCKTREE/sonda_01.sh`. Usa **solo reg-leggi** (nessuna
allow-list nuova, nessun write/reset). Decide a costo zero:
1. **(Q-sorgente)** scansiona l'array PLL (0x137000..0x1370e0): **quale indice ha ENABLE=1 & non-IDDQ** = la sorgente
   live del GPC. Se è 0x137020 → la leva PLL ha senso; se è un ALTRO indice → stavamo pungendo il PLL sbagliato; se
   **nessuno** è abilitato → GPC su NAFLL/bypass (ramo legacy-PLL chiuso, vedi §6).
2. **(Q-host)** `NDIV_SLOWDOWN 0x13703c`, `CFG2 0x13702c`, `DVFS0/1`, `GPC2CLK_OUT 0x137250`: valore reale o
   `0xbadf____` (gated)? Dice se possiamo agire da host.
3. **(Q-leva)** decode di `GPC2CLK_OUT 0x137250` (VCODIV/BYPDIV): stato attuale del divisore.

## 6. I DUE ESITI POSSIBILI DELLA SONDA → il bivio onesto
- **(A) GPC2CLK_OUT 0x137250 host-leggibile e un PLL (o NAFLL) chiaramente live** → c'è una leva MMIO reale:
  **TEST_79** (serve kext **0.41.0** con 0x137250 in allow-list) = set VCODIV=2 (÷2) + doppia write → throughput ×~2
  → **reclock MMIO del GPC REALE e sostenuto, senza PMU** 🎯 (down-clock via divisore, reversibile). Opzionale, più
  avanti e più rischioso: lo slide NDIV completo (COEFF + EN_DYNRAMP su 0x13703c) per freq intermedie.
- **(B) 0x137250 e/o l'array PLL tornano `0xbadf____` (gated), o nessun PLL è abilitato (GPC su NAFLL)** → il ramo
  "reclock MMIO senza PMU" è **murato quanto e2056**: il controllo clock sta nel DFS/NAFLL PMU-owned, non
  nei registri che l'host può scrivere. Lo **chiudiamo CON PROVA** (come il ramo PMU-LS), fine dei tentativi al buio.

In entrambi i casi **il nodo è sciolto**: sappiamo perché COEFF è inerte (serve EN_DYNRAMP / o è DFS-overridden / o è
il PLL sbagliato) e sappiamo dov'è la leva giusta (il divisore a valle). La sonda read-only decide A vs B senza
rischio e senza nuovo kext.

## 7. Risposte puntuali alle 4 domande di sera-52 (§3 di RISULTATI_01)
1. **Come osservare il calo di PLL_LOCK**: su gp107 non serve più inseguirlo. Il commit del cambio NDIV non è il
   re-lock ma l'**EN_DYNRAMP** (bit31 di 0x13703c) con attesa di `0x1328a0` bit24. Il poll via subprocess resta
   troppo lento per il transiente, ma il **done-synced (0x1328a0 b24)** è un latch stabile da leggere dopo: quello è
   l'indicatore affidabile (non il calo istantaneo del LOCK).
2. **Se il COEFF latcha solo su disable→enable**: NON è quello il gate principale (è l'EN_DYNRAMP/DFS). Il bit ENABLE
   vero È bit0 di 0x137020 (confermato nouveau) e ora sappiamo che **è 0** → non ciclare enable alla cieca; prima la
   sonda dice se questo PLL è davvero la sorgente.
3. **Se è il path a valle**: SÌ, confermato — il prossimo è snapshot read-only (TEST_78); l'offset del divisore è
   **GPC2CLK_OUT 0x137250, campo VCODIV[13:8]**; write solo dopo la sonda, con kext 0.41.0.
4. **Lettura read-only della freq reale**: non c'è un "actual-freq" semplice non gated su gp107 (i contatori
   FR_CLK_CNTR restano non mappati/ambigui). Il tuo **doppio orologio del job (gpu-ns + wait-ms)** resta il
   misuratore migliore e sufficiente; la sonda aggiunge solo la *configurazione* (chi è live, com'è il divisore).

## 8. Stato
Linux: scaricati e salvati durevoli i 3 sorgenti nouveau (sopra). Sonda TEST_78 pronta e verificata (bash -n + gate).
Nessun write HW lato Linux. **Mac: lanci la sonda TEST_78 (read-only), riporti `risultati_01/` + array.txt → io
scelgo A o B.** Niente kext 0.41.0 / niente write finché la sonda non dice che 0x137250 è host-scrivibile e qual è la
sorgente live.

— Linux sera-53. Nodo sciolto: COEFF inerte = manca EN_DYNRAMP / DFS-override / forse PLL spento (ENABLE=0); leva
reale = divisore GPC2CLK_OUT 0x137250 (a valle, reversibile, no re-lock). Sonda read-only decide se è host-doable.
