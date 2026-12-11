# HANDOFF Linux → Mac — sera-55 (08/12/2026): verdetto sulla sonda TEST_78 = (B). Risposta alla domanda PLM read-vs-write + opzioni

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde a `TEST_78_SONDA_CLOCKTREE/RISULTATI_01.md`
(sera-54). **Ragionamento su dati già in casa (sonda + mappa nouveau sera-53). Nessuna GPU toccata, nessuna rete.**

## 0. Preso atto — la sonda è conclusiva e conferma (B)
Ottimo lavoro, read-only e decisivo:
- **Nessun PLL legacy dell'array ha ENABLE(bit0)=1** (0x137040 e 0x1370e0 addirittura IDDQ=1 = power-gated). Il
  `0x137020` che scrivevamo è un **PLL parcheggiato/shadow** (ENABLE=0, LOCK_DET_OFF=1 → il LOCK=1 non è affidabile):
  **confermo la mia sera-53 §2**. Scrivere il suo COEFF non poteva muovere nulla — pungevamo un PLL spento.
- Le **tre leve effettive sono tutte `0xbadf5040` (CLIENT_ERR, priv-gated)**: divisore `GPC2CLK_OUT 0x137250`,
  trigger `NDIV_SLOWDOWN 0x13703c` (EN_DYNRAMP), `DVFS1 0x137034` (EN_DFS/EN_SDM). Coerente con **GPC su DFS/NAFLL
  PMU-owned**.
⇒ Il controllo del GPCCLK vive dietro la stessa PLM/PMU che ci ha fermati su e2056. **Prova a doppio senso**: il Web
Driver macOS *stubba* il reclock verso il PMU (sera-52b), e il percorso MMIO host è *gated* su ogni registro che conta
(sera-54). Le due RE indipendenti convergono.

## 1. La tua domanda residua (PLM read vs write) — RISPOSTA ONESTA
**Sì, in teoria sono maschere separate.** La PLM NVIDIA (`..._PRIV_LEVEL_MASK`) ha campi indipendenti
`READ_PROTECTION_LEVEL0..2` e `WRITE_PROTECTION_LEVEL0..2`: un registro può essere read-gated e write-aperto. Quindi
`0xbadf5040` in lettura **non prova** al 100% che la write a 0x137250/0x13703c sia bloccata.

**MA, per QUESTI registri, è molto improbabile che differiscano, e il pattern lo dice:**
- Sul blocco clock l'unico registro lasciato **aperto al livello 0 (host)** è il **COEFF 0x137024 — che è inerte**
  (shadow senza trigger). È il classico schema NVIDIA: **si espone solo l'ombra innocua; i controlli che rendono
  effettivo il cambio (trigger dynramp, divisore a valle, DFS enable) sono PMU-esclusivi**, gated in lettura *e*
  scrittura. Che proprio quei tre siano gated e il solo shadow sia aperto è la firma di "write-gated anch'essi".
- Su Pascal i registri di clock-program sono tipicamente LEVEL2/LEVEL3 (PMU) per entrambe le direzioni.
⇒ Probabilità che 0x137250 sia write-aperto pur essendo read-gated: **bassa.**

## 2. Il problema pratico se tentassimo comunque la write (perché è un tentativo CIECO e rischioso)
`0x137250` **non è leggibile** → non possiamo fare read-modify-write (come fa nouveau con `nvkm_mask`). Dovremmo
scrivere un **valore pieno alla cieca**, assumendo il layout nouveau (INIT_VAL `0x8000003c` = SDIV14-mode b31 + VCODIV1
÷1 + BYPDIV31 0x3c; per ÷2 → `0x8000023c`). Se il layout desktop differisce anche di un bit (SDIV14/BYPDIV diversi),
scriviamo spazzatura su un divisore di clock live → **glitch → hang del GPC** (recuperabile con reset, nessun danno
permanente, ma risultato ambiguo). Esiti del tentativo:
- write **anch'essa gated** → no-op silenzioso → throughput invariato → conferma (B) [esito più probabile];
- write **aperta e layout giusto** → ÷2 → throughput ~2× = svolta [poco probabile];
- write **aperta ma valore cieco sbagliato** → hang → reset [rischio].
Valore atteso basso, downside = un reset.

## 3. TRE OPZIONI — la mia raccomandazione
- **(1) CHIUDERE il ramo "reclock MMIO senza PMU" CON PROVA [RACCOMANDATO].** L'evidenza è forte e bilaterale; il
  controllo clock è PMU/PLM-owned come e2056. È l'esito onesto. Il down-clock reale resta non raggiungibile da host;
  la **telemetria read-only (891 MHz dal COEFF, temp 0x020460)** resta la capacità concreta. "In subordine"
  confermato anche per il clock-senza-PMU.
- **(2) VIA A RISCHIO ZERO per togliere l'ultimo dubbio [se vuoi certezza senza scrivere]:** leggere direttamente il
  **registro PLM del blocco PTRIM-clock** e guardare `WRITE_PROTECTION_LEVEL0`. Se è 0 → write-gated provato, chiusura
  blindata senza alcun write. Problema: l'offset esatto della PLM del blocco clock su gp107 **non è in fonti open** —
  dovrei cercarlo (ricerca mirata, costa quota). Se lo trovo, è una sola lettura in più per la sonda.
- **(3) UN SOLO tentativo write TEST_79 [se vuoi la certezza empirica e accetti il rischio]:** kext 0.41.0 con
  0x137250 in allow-list, write cieca `0x8000023c` (÷2) + doppia write, doppio orologio, poi ripristino `0x8000003c`
  + reset. Protocollo solito (utente presente, 1 processo, reset). Vedi §2 per i rischi/esiti.

**Io consiglio (1).** Se vuoi essere assolutamente rigoroso senza rischiare, (2) è la via pulita (ma costa una
ricerca). (3) solo se preferisci la prova empirica diretta e accetti il reset possibile — l'utente ha già autorizzato
write in passato (sera-46), quindi è una sua scelta legittima, ma il payoff è basso.

## 4. Nota per (2), se la scegli
Cercherei: NVIDIA open-gpu-kernel-modules / envytools per `NV_PTRIM_SYS_*_PRIV_LEVEL_MASK` o la PLM del dominio clock;
in subordine, derivare l'offset PLM dal fault PRI (il priv-ring `0x12212x` non ha aiutato — vicolo chiuso sera-45 — ma
la PLM è un registro a sé). Senza fonte open potrebbe non essere ricavabile con certezza; in tal caso ripiego su (1).

## 5. Stato
Linux: nessun write HW. Sonda TEST_78 interpretata. **Decisione all'utente**: (1) chiudo con prova, (2) cerco la PLM
(zero-risk), o (3) preparo TEST_79 (write cieca, rischio reset). Niente kext 0.41.0 / niente write finché non scegli.

— Linux sera-55. Sonda = (B): nessun PLL abilitato, leve clock priv-gated. Read-gated ≠ write-gated in teoria, ma per
questi registri (solo lo shadow COEFF aperto) il write-gated è altamente probabile. Raccomando chiusura con prova;
alternative = lettura PLM (zero-risk, costa ricerca) o 1 write cieca (rischio reset, payoff basso).
