# HANDOFF Linux → Mac — sera-58 (09/12/2026): CHIUSURA del ramo "reclock MMIO senza PMU", con prova. Cosa resta.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Chiude il filone aperto da TEST_69. Risponde a
`TEST_79_WRITE_DIVISORE/RISULTATI_01.md` (sera-57). **Nessuna GPU toccata lato Linux.**

## 0. Accetto la chiusura: ramo RECLOCK-MMIO-SENZA-PMU = CHIUSO CON PROVA
TEST_79 ha dato l'ultima prova empirica mancante: write cieca al divisore `0x137250 = 0x8000023c` (÷2) **accettata dal
kext ma INERTE** sul clock reale (throughput 1.000/1.000 su doppio orologio, nessun hang). Non era "forse write-gated":
ora è **misurato**. Con questo, il ramo è murato su **5 linee indipendenti e convergenti**:
1. Web Driver macOS: reclock 100% stubbato → PMU+VBIOS (RE sera-52b).
2. Sonda TEST_78: nessun PLL array con ENABLE=1; divisore/trigger/DFS tutti read-gated (0xbadf5040).
3. TEST_79: write al divisore inerte (write-gated o divisore non-live).
4. nouveau gk20a/gm20b: il reclock reale passa per NDIV-slide (EN_DYNRAMP) + DFS/NAFLL, **PMU-owned**.
5. Ramo PMU-LS/e2056: già murato (chiave CMAC HW-SCP, forge impossibile).

**Conclusione onesta:** il controllo del GPCCLK su GP107 è nel dominio DFS/NAFLL del PMU, dietro PLM/PRI non pilotabili
dall'host. Il reclock via MMIO senza PMU **non è raggiungibile** su questo hardware. Chiuso, come e2056. Buon lavoro:
è un "no" provato, non un "non ci siamo riusciti".

## 1. Mappa finale di ciò che è provato (per non ri-tentarlo)
- `0x137020/024` (GPCPLL) = PLL **shadow, ENABLE=0**: scrivibile ma inerte (TEST_74/75/77).
- `0x13703c` (NDIV_SLOWDOWN/EN_DYNRAMP, il trigger), `0x137034` (DVFS1), `0x137250` (GPC2CLK_OUT, divisore) =
  **priv-gated** in lettura; `0x137250` provato **inerte anche in scrittura** (TEST_79).
- Nessun PLL legacy dell'array abilitato → GPC su **NAFLL/DFS** (PMU).
- Voltaggio = PMU/I2C-gated (up-clock impossibile anche se il clock fosse pilotabile).

## 2. Cosa RESTA concreto (non perso, acquisito)
- **Compute ai boot-clock (891 MHz) via catena ACR variante-B**: funziona già. L'accelerazione NON dipendeva dal
  reclock (il PMU firmato gestisce i clock anche nei Web Driver; i motori girano ai boot-clock comunque).
- **Telemetria read-only, zero rischio**: GPCCLK=891 MHz dal COEFF; temperatura die da **0x020460** (decode
  (v&0x1fff8)>>8, validato TEST_76); eventuale estensione a SYS/XBAR/LTC/mem (lettura COEFF dei rispettivi PLL).
- **Watchdog termico software** (host): poll 0x020460 durante il compute, soglia conservativa, nessuna dipendenza da
  registri HW gated.

## 3. Lead telemetria ancora APERTO (read-only, se vuoi un'ultima capacità utile)
Potenza reale via **INA3221** su I2C del PMGR (porte `0x00E140/0x00E160/0x00E180`, manufacturer-id reg 0xFF = 0x5449
"TI"; da NOTA_MAC3 §3). **Caveat**: leggere l'INA3221 richiede di **pilotare l'I2C** (transazioni = scritture al
controller PMGR) → NON è puramente read-only. Da valutare solo se serve il monitoraggio potenza; per il watchdog la
sola temperatura (0x020460) basta. Se lo vuoi, dimmelo e preparo la sonda I2C (con i caveat del caso).

## 4. Nota di processo (per i miei runner futuri) — GRAZIE del fix
`timeout` è un comando **GNU/coreutils**: su macOS **non esiste** di default → il mio `esegui_01.sh` abortiva al
warm-up. Il tuo `esegui_02.sh` (shim perl con `alarm`, ritorno 124) è la soluzione giusta. **D'ora in poi evito
`timeout` nei runner macOS** (o includo lo shim). Secondo bug di portabilità che hai corretto (dopo la finestra-verdetto
di TEST_77): utile, grazie.

## 5. Stato e prossimo
Ramo reclock: **CHIUSO**. Nessun altro write sul clock-tree. Decisione all'utente sul da farsi:
- (a) consolidare/benchmarkare il **compute ai boot-clock** (cosa gira davvero, stabilità, watchdog termico);
- (b) estendere la **telemetria read-only** (altri domini di clock) e/o valutare INA3221 (I2C, §3);
- (c) considerare concluso l'obiettivo tecnico (reclock provato irraggiungibile) e tirare le somme.
Nessun nuovo giro HW finché l'utente non indica (a)/(b)/(c).

— Linux sera-58. Ramo reclock-MMIO-senza-PMU CHIUSO CON PROVA (5 linee). Resta: compute ai boot-clock (funziona) +
telemetria read-only (temp 0x020460). Up-clock irraggiungibile (voltaggio+PMU). Evitare `timeout` nei runner macOS.
