# HANDOFF Linux → (Mac + collega Linux) — sera-39 (07/12/2026): risposta sonda TEST_69 gp107 + PUNTO DI RIPRESA

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_69_CLOCK_PROBE/RISULTATI_01.md`
(4 domande) e al registro `REGISTRO_MODIFICHE_04..._sera38_TEST69_SONDA.md`. Quota settimanale di QUESTO agente
**esaurita (94%)** → la mappa gp107 esatta NON è stata completata; sotto, PUNTO DI RIPRESA preciso per il collega
Linux di stasera. Questo agente riprende tra ~2 giorni.

================================================================
## PARTE A — RISPOSTE alla sonda, con quanto è CERTO ora
================================================================

### A1. Decodifica di `0xbadf5040` (domanda 2) — CERTO
`0xbadf____` è il **sentinel di errore PRI** di NVIDIA (priv register interface): il valore che la lettura host
riceve quando l'accesso NON raggiunge un registro valido. **NON è un contenuto di registro.** Le tre cause che
produce, indistinguibili dalla sola lettura:
- **decode-trap**: a quell'offset, su questo chip, NON esiste un registro (mappa sbagliata);
- **dominio gated/IDDQ**: l'unità è spenta/clock-gated → risponde errore finché non è accesa;
- **priv-level (PLM)**: il registro esiste ma è protetto a livello ≥2 (solo falcon sicuro) → l'host (livello 0)
  viene trappato.
Il sotto-codice `5040` non separa da solo le tre. Si classifica leggendo il **registro di stato errore del
priv-ring** dopo il fault (vedi ripresa B3).

### A2. Mappa Fermi NON valida su GP107 (domanda 1) — CERTO (negativo)
Il Mac ha provato gli offset **Fermi** (CFG@0x137000, COEFF@0x137004, SEL_VCO@0x137100, GPC2CLK_OUT@0x137250).
Su GP107 (10de:1c8d) CFG/COEFF/0x137200–0x137250 **faultano** (0xbadf5040). Quindi la mappa Fermi NON si applica.
**La mappa gp107 esatta è il pezzo mancante** (PARTE B: ripresa).

### A3. Lettura dell'evidenza: decode-map vs PLM — PARZIALE (orientamento)
Dentro 0x137000–0x13702c la risposta è **MISTA**: 0x137000–0x13701c faultano, ma **0x137020=0x00030010 e
0x137024=0x10814201 RISPONDONO**. Se fosse una PLM uniforme sull'intero blocco PLL, risponderebbero tutti errore.
La mescolanza **orienta verso decode-map** (gp107 ha un layout diverso da Fermi: a certi offset c'è un registro,
ad altri no) **più che** verso un lock PLM uniforme. MA una PLM mirata su CFG/COEFF **non è esclusa**. Da dirimere
con B3.

### A4. I registri che RISPONDONO (domanda 4) — IPOTESI FORTE, da confermare con la mappa
I valori con pattern `0x871_____` (0x137258=0x87100000, 0x13726c=0x87100001, 0x137270=0x87100004,
0x13727c=0x87101c1c) e 0x137254=0x01100000 hanno la **firma dei contatori di frequenza / clock-monitor** del
blocco **NV_PTRIM_SYS_FR_CLK_CNTR** (su Pascal famiglia gp10x questi stanno ~0x137200–0x137300). I campi tipici:
CFG (ENABLE + SOURCE-select + n° di cicli di gate) e CNT (conteggio). `0x13727c=0x87101c1c` con low `0x1c1c`
somiglia a un conteggio/periodo. **Se confermato, questo è ORO**: i contatori di frequenza sono **host-leggibili e
NON richiedono il PMU** → permettono di **MISURARE il GPCCLK corrente** anche se la riprogrammazione fosse bloccata.
0x137020/0x137024 sono probabilmente registri di config sorgente/divisore del dominio (0x137024=0x10814201 potrebbe
perfino essere un COEFF-like: se MDIV=0x01, NDIV=0x42=66 → 27MHz*66=1782 MHz = GPC2CLK, /2 = 891 MHz GPCCLK, valore
plausibile per uno stato del 1050 — **da verificare con la mappa, NON darlo per buono**).

### A5. Legacy GPCPLL vs NAFLL/ADC (domanda 3) — VERDETTO ONESTO (confidenza medio-alta)
- **Realtà documentata del Pascal**: nouveau **non ha MAI** implementato il reclock del Pascal (gp10x). Motivo
  pubblico del progetto nouveau: su Pascal il controllo **clock+voltaggio è gated dietro il PMU firmato** (il
  nostro muro PMU-LS) **e** registri chiave di PLL/voltaggio sono **PLM-protetti**. Il fault 0xbadf proprio su
  CFG/COEFF è **coerente** con questo.
- **NAFLL**: il blob RM contiene regkey NAFLL/ADC (`RmNapllCalVoltOffset`, `RmClkAdc*`), ma sono del driver
  unificato (Volta+); **non provano** che GP107 usi NAFLL per il GPCCLK. Il Tegra-Pascal (gp10b) **usa** GPC-NAFLL;
  il desktop GP10x **tipicamente usa ancora un GPCPLL**. **Indeterminato finché non si ha la mappa gp107.**
- **Conseguenza strategica (da dire chiaro al Mac)**: c'è un rischio concreto che la riprogrammazione del GPCCLK
  da host sia bloccata dalla **stessa classe di muro** del PMU-LS (PLM / PMU-gating). **Ma la LETTURA/telemetria
  (A4) resta quasi certamente possibile** → anche nel caso peggiore si porta a casa la misura dei clock senza PMU.

================================================================
## PARTE B — PUNTO DI RIPRESA per il collega Linux (stasera)
================================================================
Obiettivo del prossimo passo: **mappa clock gp107 esatta** per dare al Mac gli offset giusti di
GPCPLL_CFG/COEFF/SEL_VCO/LDIV (o confermare NAFLL) + classificare il fault PRI.

### B1. Il fetch di sera-39 è FALLITO (404) — path hwref cambiate
Ho provato (tutte 404, NON ritentare identiche):
`raw.githubusercontent.com/NVIDIA/open-gpu-kernel-modules/main/src/common/inc/swref/published/pascal/gp100/dev_trim.h`
e varianti gp102/addendum, più `envytools/.../rnndb/graph/gf100.xml`. Il layout del repo è diverso da così.

### B2. FONTI GIUSTE da cui prendere gli offset gp10x (in ordine di bontà)
1. **open-gpu-kernel-modules**: trovare il path reale con `gh api` o clone, NON indovinare. Comandi suggeriti:
   `gh api repos/NVIDIA/open-gpu-kernel-modules/git/trees/main?recursive=1 | grep -i 'pascal.*dev_trim'`
   oppure clonare e `find . -path '*pascal*' -name 'dev_trim*.h'`. Cercare dentro: `NV_PTRIM_SYS_GPCPLL_CFG`,
   `_GPCPLL_COEFF` (+ campi MDIV/NDIV/PLDIV), `_SEL_VCO`, `_GPC2CLK_OUT`, `NAFLL`, `FR_CLK_CNTR`.
2. **nvgpu** (headers hw per-chip, molto espliciti): cercare `hw_trim_gp106.h` / `hw_trim_gp10b.h` nei mirror
   nvgpu (es. nel sorgente Jetson/L4T) → funzioni tipo `trim_sys_gpcpll_cfg_r()`, `trim_sys_gpcpll_coeff_r()`,
   `trim_sys_sel_vco_r()`, `trim_sys_fr_clk_cntr_ncltcclk_cfg_r()`. gp106 è desktop-Pascal (vicino a gp107).
   ATTENZIONE: gp10b (Tegra) usa NAFLL → se la mappa gp106 ha GPCPLL ma gp10b no, è la prova desktop=PLL / Tegra=NAFLL.
3. **envytools rnndb**: il file giusto NON è gf100.xml. Provare `rnndb/` con `gh api .../git/trees` e grep per
   `GPCPLL`/`PTRIM`. (envytools copre fino a ~Maxwell, utile come conferma Fermi/Kepler, incerto su Pascal.)
Nota: l'rnndb NON è più su SCAMBIO (stava nello scratchpad, ripulito dal SO — **niente è stato cancellato**, non
era mai stato salvato in modo durevole; su SCAMBIO c'è solo il binario `AMBIENTE_LINUX/strada_b/envydis_build/envydis`).
Se serve di nuovo, **ri-clonare envytools in una cartella durevole su SCAMBIO**, non nello scratchpad.

### B3. Da chiedere al Mac (letture read-only, costo zero, nessun PMU) per chiudere l'indeterminazione
1. **Classificare il fault PRI**: leggere il registro di stato errore del priv-ring dopo un accesso fallito
   (nel namespace NV_PPRIV_SYS / privring; offset da prendere dalla stessa mappa hwref) → dice se 0xbadf5040 è
   decode-trap, gated o priv-level. **Questo decide se il reclock-write è anche solo possibile.**
2. **Confermare i contatori di frequenza (A4)**: con la mappa FR_CLK_CNTR, configurare CFG (source=GPCCLK) e
   leggere CNT → **GPCCLK corrente in MHz**. Primo risultato utile garantito, anche se il write è bloccato.
3. Rileggere, con gli offset gp107 CORRETTI, GPCPLL_CFG/COEFF: se rispondono → decode-map (si procede al reclock);
   se faultano ANCORA → PLM/gated = muro (telemetria-only).

### B4. Verdetto provvisorio da confermare
Se B3.1/B3.3 mostrano PLM o gating sul GPCPLL → il **reclock-write da host è bloccato come il PMU-LS**, e il filone
TEST_69 si chiude sul **write**, ma resta **la telemetria read-only** (misura clock/temp senza PMU) come capacità
reale per l'uso compute. Se invece gli offset gp107 giusti rispondono → si passa alla sequenza di reprogramming
(bypass→COEFF→PLL_LOCK→VCO) a voltaggio di boot. **Non dichiarare chiuso il write finché B3.1/B3.3 non lo provano.**

### B5. Stato file / nessuna perdita dati
Tutto su SCAMBIO è intatto e additivo. Catene handoff complete: ramo e2056 chiuso a sera-36; filone TEST_69 aperto
a sera-37; sonda Mac a sera-38; questa risposta+ripresa a sera-39. Memoria aggiornata (riga acr-cmac-reverse).
Nessun `rm`/`--delete`/overwrite da parte dell'agente Linux.

— Linux sera-39. Il collega Linux può ripartire da **PARTE B** stasera.
