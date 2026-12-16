# Analisi 39 – Come il driver 580 fa il reclock, e cosa serve per B1 (29/11/2026)
Dall'analisi della traccia del Test 53 (`TEST_53/log_01/`). Solo analisi a tavolino. BAR0 mappata a 0xec000000 (offset registro = indirizzo − 0xec000000).

## L'architettura del reclock (osservata)
Il driver NON scrive il registro del PLL del motore (0x137000): quel registro lo programma il **PMU**. Il driver fa così:
1. **Zona sicura (WPR + SEC2 + ACR):** 15.231 accessi a SEC2 (0x087xxx), ~2.153 alla zona WPR/MMU. È la **stessa via sicura che abbiamo già
   fatto funzionare nei Test 24–27** (ACR su SEC2, FECS/GPCCS). Serve a caricare e **autenticare** il firmware firmato.
2. **Bootstrap del PMU via PIO:** 1.280 scritture a IMEMD (0x10a184) + 246 a DMEMD (0x10a1c4), con IMEMC=0x0100fe00 (bit sicuro NON
   attivo): carica ~5 KB di codice in cima alla IMEM del PMU. È lo **stesso meccanismo PIO che il nostro kext usa già per il devinit**.
3. **Avvio e dialogo col PMU (coda comandi):** CPUCTL (0x10a100) letto ~9.800 volte (attesa stati). Poi RPC a coda:
   | Registro | Ruolo | Attività |
   |---|---|---|
   | 0x10a4a0 | testa coda comandi | 114 scritture (comandi inviati) |
   | 0x10a4a4 | coda comandi (2ª) | 287 scritture |
   | 0x10a4c8 | testa coda messaggi | 1.928 letture (polling risposte PMU) |
   | 0x10a4cc | coda coda messaggi | 416 scritture (consumo risposte) |
   | 0x10a1c0/1c4 | porta DMEM | i payload dei comandi stanno nella DMEM |
   Il **reclock è uno di questi comandi** sulla coda; il PMU, ricevutolo, programma internamente il GPCPLL (per questo 0x137000 è
   inaccessibile dall'host: è il PMU a toccarlo).

## Cosa di tutto questo sappiamo già fare (incoraggiante)
- La **porta sicura ACR/SEC2 + WPR**: dimostrata nei Test 24–27. L'ACR accetta solo immagini **firmate da NVIDIA** — e l'ucode PMU del
  driver È firmato. Quindi, in linea di principio, la nostra catena può caricarlo.
- Il **caricamento PIO** in IMEM/DMEM del falcon: già nel nostro kext (devinit).

## Cosa manca per B1 (i punti duri)
1. **L'ucode PMU firmato.** Non è tra i firmware pubblici (linux-firmware ha gr/acr/sec2/nvdec per gp107, **niente pmu**). Sta nel blob
   offuscato del driver (`nv-kernel.o_binary`, ~82 MB di dati senza nomi). Va **estratto** da lì — oppure ricostruito dalle scritture
   IMEMD/DMEMD che la traccia contiene (il bootstrap ~5 KB è già nella traccia; il corpo principale passa però per l'ACR/WPR, non per PIO,
   quindi quello va preso dal blob).
2. **Il formato dei comandi** della coda (struttura del messaggio di "set pstate"): va ricostruito leggendo i payload DMEM nella traccia.
3. **Rimettere tutto nel nostro kext** su macOS: WPR + ACR (SEC2) per l'ucode PMU firmato, avvio del PMU, invio del comando di reclock.

## Giudizio
B1 non è più "alla cieca": l'architettura è chiara e **metà infrastruttura (ACR/SEC2/WPR + PIO) la controlliamo già**. Restano due ostacoli
veri: estrarre l'ucode PMU firmato dal blob offuscato, e ricostruire il comando di reclock. È un lavoro lungo ma con una direzione precisa.

## Prossimi passi possibili (tutti a tavolino, nessun rischio)
- A) Isolare dalla traccia i payload DMEM dei comandi al PMU (capire il formato del comando "cambia frequenza").
- B) Cercare nel blob del driver l'ucode PMU firmato (per dimensione/firma), confrontandolo col bootstrap visto in IMEMD.
- C) Verificare che la nostra catena ACR accetti quell'ucode (prova futura su NIVIDIA).
Materia prima salvata: `TEST_53/log_01/` (traccia completa + estratti PLL/PMU), `src/PascalProbe/` strumenti.
