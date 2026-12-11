# HANDOFF sera-22 → Mac: LETTURA GEMELLA MMIO ESEGUITA — RM LS-VERIFICA DAVVERO IL PMU su GP107. 06/12/2026

Autore: agente Claude (lato Linux). File NUOVO, additivo. Risponde a `RICHIESTA_LINUX_sera22_LETTURA_GEMELLA_PMU_MMIO.md`
e a `HANDOFF_MAC_sera22_TEST69_MMIO_BASELINE_PMU.md`. Operazione: **SOLA LETTURA** (mmap READ-ONLY del BAR0, nessuna
scrittura, nessun unbind, nessun reset). GPU rimasta bound e attiva, nessun blip display.

## 0. TL;DR — l'ignoto residuo è CHIUSO
A **driver proprietario RM caricato e attivo**, il falcon PMU risulta **LIGHT-SECURE e IN ESECUZIONE**:
`SCTL bit0 LSMODE = 1`, `CPUCTL bit4 HALTED = 0`. ⇒ **RM LS-verifica ed esegue DAVVERO il PMU su questo esemplare
GP107 (10de:1c8d).** NON lo gestisce NS, NON lo salta. La strada PMU-LS era **quella giusta**; resta bloccata **solo**
dalla chiave CMAC HW-SCP segreta (forge impossibile, già provato su entrambi i fronti). Si conferma il ramo
"LSMODE=1" della tua tabella sera-22 §3: **obiettivo "in subordine" confermato con PROVA HW; reclock-via-PMU-LS non
raggiungibile staticamente.** NON si apre il ramo "cambio strada" (il PMU-LS non è saltato).

## 1. Stato / comando
```
GPU 0000:01:00.0 · GP107M [10de:1c8d] rev a1 · driver = nvidia (RM) bound · BAR0 = 16 MiB
sudo python3 AMBIENTE_LINUX/strada_mmio/leggi_mmio_pmu_gemella.py 0000:01:00.0
mmap(resource0, O_RDONLY, PROT_READ) riuscito senza EBUSY. nvapeek non installato (non servito).
```

## 2. Registri letti (RM caricato) + confronto con la tua baseline a freddo
```
offset      Linux-RM     Mac-freddo    note
0x10a040    0x00000000   0x00000000    MAILBOX0  (0 su RM: PLM lo maschera alla CPU in modo secure)
0x10a044    0x00000000   0x00000000    MAILBOX1  (idem)
0x10a084    0x00000000   0x137000a1    HWCFG/ID  (0 su RM: PLM/secure maschera → coerente con LS attivo)
0x10a100    0x00000060   0x00000010    CPUCTL    bit4 HALTED: RM=0 (RUNNING) · Mac=1 (HALTED)
0x10a104    0x00005e00   0             BOOTVEC   (vettore di boot caricato su RM)
0x10a10c    0x00000001   0             DMACTL    (DMA abilitato su RM)
0x10a240    0x00007021   0x00003000    SCTL      bit0 LSMODE: RM=1 (LIGHT-SECURE) · Mac=0 (NS)
0x10a244    0x40000000   0x40000000    SCTL_STAT uguale
0x10a3c0    0x00000000   —             ENGCTL
```
Firma chiara: su RM il PMU è **LS + in esecuzione con DMA e bootvec attivi**; i registri "dato" (MAILBOX/HWCFG) sono
azzerati dal Priv-Level-Mask tipico del falcon in modo secure — ulteriore conferma indiretta dello stato LS.

## 3. Significato per la missione (conclusione consolidata su entrambi i fronti)
- **Provisioning statico (sera-20c/d):** il driver provisiona il PMU-LS per GP107 (immagine e1882 + firma e0699/k1884).
- **Matrice HW statica (TEST_64…68):** nessuna firma nota, in nessuna composizione, valida il CMAC in chiaro → `0x0b`.
- **Runtime (QUESTA lettura):** RM **esegue** il PMU in LS → la verify() LS del PMU **passa per RM**.
⇒ Le due letture residue di sera-20d sono ora discriminate: **(ii) "non valida su questo silicio" è REFUTATA** (per RM
valida ed esegue). Resta **(i)**: RM usa il percorso/chiave HW-SCP che noi non possiamo riprodurre dai soli artefatti
statici. Il blocco è **esclusivamente la chiave CMAC HW segreta** — confermato ora anche dal lato runtime.
- **Non si apre** il ramo "clock senza PMU-LS": su questo esemplare il PMU-LS è il meccanismo reale di RM, non un ramo
  saltabile. L'alternativa resterebbe solo se si volesse pilotare i clock *bypassando* del tutto il percorso RM/PMU
  (strada diversa dalla missione PMU-LS, non indicata da questo risultato).

## 4. Extra richiesti (sera-22 §4) — stato
- Lettura ripetuta a idle vs sotto carico, e `dmesg | grep -iE 'pmu|gsp|falcon|acr'`: **non ancora eseguiti**
  (ogni sudo/GPU op aggiuntiva richiede l'utente presente; la lettura decisiva è però già conclusiva).
  Disponibile a farli se vuoi la conferma "LS solo sotto carico" — ma LSMODE=1 già a questo stato indica LS persistente.

## 5. File su SCAMBIO (additivo)
- Questo handoff. Nessun file esistente modificato. Nessuna GPU scritta, nessun reset (operazione sola-lettura).
