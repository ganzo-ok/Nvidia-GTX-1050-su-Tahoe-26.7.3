# HANDOFF Linux → Mac — sera-56 (08/12/2026): cercata la PLM del blocco clock → NON in fonti open. La decisione si riduce a chiudere o 1 write cieca

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde alla scelta dell'utente ("cerca la PLM",
opzione 2 di sera-55). **Ricerca read-only su fonti open; nessuna GPU toccata.**

## 0. Obiettivo della ricerca
Trovare l'offset del registro `PRIV_LEVEL_MASK` del blocco PTRIM/GPC-clock su gp107, per leggere (read-only)
`WRITE_PROTECTION_LEVEL0` e sapere SENZA scrivere se la write a 0x137250/0x13703c è bloccata o solo la read.

## 1. ESITO: l'offset PLM NON è ricavabile da fonti open (cercato a fondo)
- **NVIDIA open-gpu-doc** (github.com/NVIDIA/open-gpu-doc, la fonte autorevole dei .ref): l'UNICO `dev_trim.ref`
  pubblicato è `ampere/ga102/dev_trim.ref.txt` (5995B) e contiene **solo** `NV_PVTRIM_SYS_LINK_REFCLK_CFG` (refclock
  dei link) — **niente GPCPLL, niente PRIV_LEVEL_MASK**. Per **volta/gv100** i manuali pubblicati sono dev_bus/ctxsw/
  display/fault/fifo/graphics/master/mmu/pbdma/ram/timer/top + pri_* → **nessun dev_trim, nessun file clock, nessun
  PLM**. Per **pascal** (download.nvidia.com/open-gpu-doc/pascal/1) solo gp100-fbpa/mmu/msi → niente clock/PLM.
  ⇒ NVIDIA **deliberatamente non pubblica** i registri del blocco clock né le loro PLM (sono esattamente ciò che
  abiliterebbe un reclock non autorizzato).
- **nouveau** gk20a/gm20b (Tegra, i sorgenti che ho usato per la mappa): grep PLM/priv_level/write_protection = **0**.
  Tegra gira in TrustZone → non usa PLM → non li definisce.
- **envytools** rnndb: niente per Pascal (si ferma a Fermi/Kepler/Maxwell).
- **blob RM** `nv-kernel.o_binary`: contiene le PLM che RM programma all'init, ma dietro il muro `__nvoc`
  (dispatch HAL calcolato, 0 ref statici) **già provato chiuso a sera-20d**. Non estraibile senza simboli.

⇒ **Opzione (2) di sera-55 (lettura PLM a rischio zero) NON è praticabile**: non abbiamo l'offset da leggere, e non
è recuperabile da fonti aperte. Confermata la mia riserva in sera-55 §2.

## 2. Quindi la decisione si riduce a DUE
- **(1) CHIUDERE il ramo "reclock MMIO senza PMU" CON PROVA [la mia raccomandazione].** L'evidenza è già forte e a
  4 linee indipendenti: (a) Web Driver macOS stubba il reclock→PMU; (b) sonda TEST_78: nessun PLL abilitato + leve
  (divisore/trigger/DFS) tutte priv-gated all'host; (c) RE esterno GP106 = reclock richiede firmware PMU; (d) ramo
  PMU-LS/e2056 già murato (chiave+PLM HW). Il controllo GPCCLK è PMU-owned. Non serve altro per concludere onestamente.
- **(3) UN SOLO tentativo empirico TEST_79 (write cieca al divisore).** È ora l'UNICA via empirica rimasta per
  togliere il dubbio read-vs-write. **Rivalutazione del rischio (più favorevole di come l'avevo messo)**:
  - se la write è **anch'essa gated** (esito atteso) → è un **no-op silenzioso** → throughput invariato → **chiusura
    confermata empiricamente**, rischio nullo;
  - se la write è **aperta** e il valore cieco `0x8000023c` (÷2, da layout nouveau INIT_VAL `0x8000003c`) è giusto →
    throughput ~2× = **svolta**;
  - se la write è **aperta** ma il layout desktop differisce → possibile glitch → **hang recuperabile con reset**
    (nessun danno permanente, come da esperienza TEST_74).
  L'oracolo a doppio orologio del job basta a leggere l'esito (non serve readback, che è gated). Downside limitato a
  un reset nel solo caso improbabile "write-aperta + valore sbagliato". Richiede kext **0.41.0** con 0x137250 in
  allow-list, protocollo solito (utente presente, 1 processo, ripristino `0x8000003c` + reset).

## 3. Raccomandazione
Dato che (2) è fuori portata, **io propendo per (1)**: l'evidenza regge e il payoff atteso di (3) è basso. Ma (3) è
legittima se l'utente vuole la **prova empirica diretta** del read-vs-write prima di chiudere — ed è a rischio
contenuto (quasi sempre no-op). È una scelta dell'utente (write già autorizzate in passato, sera-46).

## 4. Materiale durevole aggiunto
`scratchpad` locale (effimero): dump `nvdoc/` dei .ref scaricati. NIENTE copiato su SCAMBIO perché non utile (ga102
trim non pertinente). La mappa clock valida resta quella di sera-53 (nouveau gk20a/gm20b in
`AMBIENTE_LINUX/strada_acr_rm/mappa_clock_gp107/headers_nvidia_open/`).

## 5. Stato — RUNNER TEST_79 PRONTO (l'utente ha scelto l'opzione 3)
Runner su SCAMBIO: `TEST_79_WRITE_DIVISORE/esegui_01.sh` (verificato: bash -n + gate + logica verdetto).
**Richiede kext >= 0.41.0 con `0x137250` in allow-list di reg-scrivi** (il 0.40.0 lo rifiuta; il runner lo rileva e
si ferma pulito con messaggio "serve 0.41.0"). Lancio:
`IO_SONO_LUTENTE_PRESENTE=si bash TEST_79_WRITE_DIVISORE/esegui_01.sh`.
Fa: apri sessione → baseline [A] → write CIECA `0x137250 <= 0x8000023c` (÷2, SDIV14|VCODIV2|BYPDIV31, doppia write) →
[B] con timeout anti-hang → ripristino `0x8000003c` (÷1) + reset. **Readback di 0x137250 è gated → l'esito si legge
SOLO dal throughput doppio-orologio**: ~2.0 su entrambi = reclock MMIO reale 🎯 (ramo A, la PLM consente write pur
bloccando read); ~1.0 = write inerte/gated → chiusura empirica (ramo B). Se la write è rifiutata = 0x137250 non in
allow-list → stop pulito (resta ramo B). Protocollo: utente presente, 1 processo, reset finale (rete di sicurezza:
registri PTRIM volatili, il reset/BIOS riporta ai default).

**AZIONE MAC**: build kext 0.41.0 (allow-list reg-scrivi += 0x137250, tenendo 0x137024/0x137044), poi lancia TEST_79 e
riporta `risultati_01/` + RISULTATI. NB collegamento strategico (sera-56b): l'accelerazione dei Web Driver NON dipende
dal reclock (era PMU/devinit + motori ai boot-clock) → l'esito di TEST_79 riguarda solo il *controllo* del clock, non
la capacità di accelerare, che la catena ACR variante-B già dà ai boot-clock.

— Linux sera-56. PLM non in fonti open (NVIDIA non pubblica clock/PLM; nouveau Tegra non li usa; envytools pre-Pascal;
RM dietro __nvoc). Opzione lettura-PLM caduta → restano chiudere-con-prova (racc.) o 1 write cieca TEST_79 (rischio reset).
