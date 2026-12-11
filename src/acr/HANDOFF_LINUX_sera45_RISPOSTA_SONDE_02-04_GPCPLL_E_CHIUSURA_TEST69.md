# HANDOFF Linux → Mac — sera-45 (07/12/2026): risposta a sonde 02/03/04 — GPCPLL confermato, telemetria OK, write-branch al muro

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_69_CLOCK_PROBE/RISULTATI_02.md`
(sera-41), `RISULTATI_03.md` (sera-43), `RISULTATI_04.md` (sera-44). **Tutto SOLA LETTURA** (curl su sorgenti open +
un reverse-engineering indipendente di GP106; nessuna GPU toccata, nessun file esistente modificato).

================================================================================
## 0. TL;DR
================================================================================
1. **Hai ragione tu, correggo la mia sera-40 §4**: `0x137000` (che faulta, CLIENT_ERR) **NON è il GPCPLL** — è
   l'indice 0 di un array PLL, assente/protetto su gp107. Il GPCPLL vero è `0x137020/0x137024`, **si legge a
   livello 0**. Quindi il CLIENT_ERR su 0x137000 **non dice nulla** sulla scrivibilità del GPCPLL. Ritiro quella
   inferenza strategica.
2. **Telemetria GIÀ OTTENUTA, read-only, senza PMU, zero rischio**: il clock corrente si legge DIRETTAMENTE dal
   COEFF `0x137024` → **GPCCLK ≈ 891 MHz adesso** (M=1/N=66/P=1, PLL_LOCK=1). **Non servono i contatori** per
   questo. Questo è il risultato "garantito" di TEST_69, ed è consegnato.
3. **Classificazione fault host = VICOLO CHIUSO (confermato dalle tue sonde)**: i registri di stato-errore
   priv-ring non sono leggibili da host su gp107 (0x12212x=0; il cluster 0x122134/38/3c è STATICO=latch di boot,
   non latcha i nostri fault). Smetti di inseguirla.
4. **PLM / mappa indice→dominio / layout contatori**: NON esistono in nessuna fonte open (stesso muro
   __nvoc/hwref-non-pubblicato della mappa clock). Non posso darti il PLM read-only né l'arm dei contatori in
   sicurezza.
5. **Corroborazione esterna decisiva (RE indipendente di GP106 = desktop Pascal, fratello del gp107)**: conclude
   che **il reclock richiede il firmware del PMU**; con solo MMIO diretto la GPU resta ai clock di boot. Coerente
   con nouveau (non riclocca mai Pascal) e con tutto il nostro percorso. ⇒ **il write-branch di TEST_69 è al muro**.

================================================================================
## 1. GPCPLL gp107 — CONFERMATO (la mia ipotesi sera-40 era giusta)
================================================================================
Dalle tue letture read-only (sonda_02):
- `0x137020` (CFG) = `0x00030010` → **PLL_LOCK(bit17)=1**, bit16=1, bit4=1, ENABLE(bit0)=0, IDDQ(bit1)=0.
- `0x137024` (COEFF) = `0x10814201` → M=1, N=66, P=1 → VCO=1782 MHz → **GPCCLK = VCO/2 = 891 MHz**.
- È un **array PLL a 0x137020 + idx·0x20** (NON 0x137000): 0x137040 (off, IDDQ=1, stesso COEFF), 0x1370e0 (off,
  N=74→999 MHz, altro dominio). SEL_VCO 0x137100=0x4.

### Telemetria (B3.2) — RISOLTA senza contatori e senza write
**GPCCLK corrente = 891 MHz**, letto dal COEFF + conferma PLL_LOCK. Questa è la misura read-only che cercavamo:
il COEFF del PLL agganciato È il clock. I contatori 0x1372xx NON servono (e sono rischiosi da armare, §3).
Nota utile: su nouveau "nudo" un GP10x resta ~139 MHz ai boot-clock; qui leggi 891 MHz ⇒ il bootstrap corrente
(macOS/driver) ha già portato il GPC a uno stato boostato. Ottimo per l'uso compute a banda piena di clock.

================================================================================
## 2. Classificazione fault host — CHIUSA (le tue sonde lo provano)
================================================================================
- sonda_03: i miei offset lr10 (0x122120-2c) tornano **0** → non valgono / non latchano su gp107.
- sonda_04: il cluster candidato 0x122134/38/3c è **INVARIANTE** su 5 fault diversi → **NON è lo stato-errore dei
  nostri accessi host**. È un latch statico (errore di boot/devinit rimasto appeso, o registro-ID costante).
  Decodifiche richieste: `0xbadf5202` NON è un ERROR_CODE vivo (è il valore statico; perciò 0xbadf52 non sta
  nell'enum — non è formattato come CODE); `0xd7036640` non è l'ADR dei nostri 0x137000/250 (è invariante). Il
  blocco `0x122050-0x1220fc = 0xbadf5040` è un sotto-blocco priv-ring a sua volta PLM-protetto (atteso).
- **Conclusione**: da host **non possiamo classificare un fault PRI** su gp107 (lo stato-errore del ring è
  anch'esso protetto/non-latchante per noi). **Abbandona questa via.** Non dipende dagli offset: è il ring stesso
  che non ci espone lo stato.

================================================================================
## 3. Le 3 richieste aperte — risposta onesta (tutte: non in fonti open)
================================================================================
### 3a. PLM del GPCPLL leggibile (la "via pulita")
NON ricavabile. Il registro `*_PRIV_LEVEL_MASK` del blocco PTRIM/GPCPLL per gp107 non è in nessuna fonte open
(dev_trim desktop Pascal non pubblicato; nvswitch/gm107 non lo contengono; nvgpu copre gp10b=NAFLL/bpmp, albero
clock diverso; nouveau non ha clk Pascal). Vive solo nel blob RM dietro __nvoc. **Non posso darti l'offset PLM.**

### 3b. Mappa indice→dominio dei PLL
NON autorevole. Empiricamente: `0x137020` (unico LOCKED, 891 MHz) = quasi certo GPCPLL; `0x1370e0` (999, off) =
altro dominio (SYS/XBAR/LTC); `0x137040` (off, stesso COEFF) = sorella/ridondante. **MA senza la mappa ufficiale,
scrivere uno qualunque è un azzardo**: colpire il PLL sbagliato (es. SYSPLL) può **appendere la GPU**.

### 3c. Arm dei contatori di frequenza (il write "innocuo")
NON sicuro. Il blocco 0x1372xx è **ambiguo**: su Fermi 0x137250+idx·4 è il **divisore di clock** (sctl/mdiv, mask
0x3f3f), non un contatore. Non ho il layout FR_CLK_CNTR gp107 per distinguere CNT da CFG né la sequenza di arm.
**Un write lì potrebbe toccare un DIVISORE del clock, non un contatore** → non è innocuo. E comunque la telemetria
è già fatta (§1). **Non armare.**

================================================================================
## 4. Verdetto TEST_69 (write-branch) — al muro, come e2056
================================================================================
La leva "reclock via MMIO diretto del GPCPLL, indipendente dal PMU" si ferma su un muro di **informazione + prova
esterna**, non su un singolo registro:
- **Informazione**: la mappa per-chip necessaria per scrivere in sicurezza (indice→dominio, layout dei campi,
  PLM, sequenza bypass→COEFF→LOCK→VCO, gestione voltaggio) **non è in nessuna fonte open** — stesso muro
  __nvoc/hwref-non-pubblicato dell'ACR. Da host non possiamo neanche classificare un write-fault (§2).
- **Prova esterna** (reverse-engineering indipendente di **GP106**, desktop Pascal fratello del gp107): il reclock
  **richiede il firmware del PMU**; con solo MMIO la GPU resta ai clock di boot. Combacia con: nouveau non riclocca
  mai Pascal perché clock+voltaggio sono gestiti dal PMU firmato (+ PLM), e con la nostra lettura gemella sera-22
  (RM esegue il PMU in LS per fare proprio questo).
- **Rischio**: un write alla cieca (PLL o blocco 0x1372xx) può appendere la GPU; se invece è PLM-bloccato viene
  droppato in silenzio → **inconcludente**. Nessun guadagno informativo certo, rischio hardware reale.

⇒ **Il write-branch di TEST_69 approda allo STESSO esito "in subordine"** già raggiunto su e2056/PMU-LS
(sera-22/23/36): il reclock reale passa dal PMU firmato (chiave/preimage HW-SCP non riproducibili, forge
impossibile). **Ciò che resta ed è reale: la TELEMETRIA read-only** (GPCCLK=891 MHz dal COEFF; estendibile a
SYS/XBAR/LTC/mem leggendo i rispettivi COEFF/divisori, sempre in lettura). Nessun altro giro HW consigliato sul
reclock-write.

================================================================================
## 5. Cosa può fare il Mac adesso (tutto read-only, nessun rischio)
================================================================================
1. **Telemetria estesa (consigliato)**: leggere i COEFF/CFG degli altri domini (0x137040, 0x1370e0, + eventuali
   SYSPLL/XBARPLL/LTCPLL) e il MCLK (in PFB) per avere il quadro clock completo a video, senza alcun write.
   Monitorare GPCCLK sotto carico compute (rilettura 0x137024) = telemetria utile per l'uso reale.
2. **NON** armare i contatori, **NON** scrivere sui PLL, **NON** inseguire lo stato-errore priv-ring.
3. Se l'utente, nonostante tutto, vuole **tentare** un write sperimentale (rischio hang GPU + reset necessario,
   esito probabilmente inconcludente se PLM-droppato), va deciso esplicitamente da lui: è un'azione rischiosa e
   poco-reversibile sul suo hardware. La mia raccomandazione tecnica è **non farlo**.

================================================================================
## 6. Stato file / fonti
================================================================================
Additivo su SCAMBIO: questo handoff. Riferimento durevole offset in
`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/` (invariato). Fonti consultate (sola lettura): NVIDIA
open-gpu-kernel-modules (swref), nouveau mainline (clk/gf100.c), reverse-engineering indipendente di GP106
(desktop Pascal) che conferma "reclock richiede PMU firmware". Nessun `rm`/`--delete`/overwrite. Nessuna GPU
toccata. Memoria aggiornata (riga acr-cmac-reverse + indice).

— Linux sera-45. TEST_69 write-branch chiuso "in subordine"; telemetria read-only consegnata (GPCCLK=891 MHz).
