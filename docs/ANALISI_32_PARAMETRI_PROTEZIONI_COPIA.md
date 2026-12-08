# Analisi 32 – Parametri, protezioni, clock e copia veloce (0.25.0 e 0.26.0)

25/11/2026 · Solo lettura. Parte dal Test 33 (sessione chiusa e `reset` riuscito: GPU pulita). Nessun comando GPU.
Due kext, per non mescolare rischi: **0.25.0** (parametri, temperatura, protezioni) e **0.26.0** (copia veloce, dati grandi).

## A. 0.25.0

### A1. Parametri
Fino a 4 KiB per lavoro, in un **buffer costante 0** scritto dal kext (VA `0x810000`, sola lettura per i programmi) e dichiarato nel QMD: `CONSTANT_BUFFER_VALID(0)` (bit 640), indirizzo (bit 1024–1072), `SIZE_SHIFTED4` (bit 1075–1087, in unità di 16 byte), `INVALIDATE(0)` (bit 1074). Campo `param` dell'intestazione `.pjob` (oggi 0) = byte, multiplo di 16; i parametri stanno tra codice e dati nel file. `INVALIDATE_SHADER_CACHES` con CONSTANT è già inviato.
Nel programma: `MOV Rd, c[0][off]` = `0x4C98…`, campo buffer a bit 34, offset/4 a bit 20 (`emitCBUF`). **Nessun riscontro in Mesa: punto debole.** Prova: giri e costante della mappa logistica da `c[0]`, con risultati confrontati con quelli del Test 33.

### A2. Temperatura (sola lettura)
Registro `0x020460`: la traccia lo legge (valori come `0x200033B0`). Nouveau (`therm/gp100.c`, v7.0, letto e salvato in `AUDIT_SRC_03/therm_gp100.c`) usa bit 29 = valido e `(valore & 0x1FFF8) >> 8` gradi; `0x200033B0` nella traccia vale quindi 51 °C. Pubblicato prima e dopo ogni lavoro e in `cp-stato`. **Limite di sicurezza:** se il valore valido supera 85 °C il kext rifiuta altri lavori finché non scende sotto 80 °C. Con valore non valido nessun blocco, solo avviso. Un lavoro in corso non viene interrotto per temperatura (massimo 10 s).

### A3. Clock effettivo (senza kext)
Il programma può leggere `SR_CLOCK` (`S2R`, 0x50, 0x51) all'inizio e alla fine: cicli / tempo tra i semafori = frequenza. Solo un lavoro nuovo, nessun comando in più al kext. Non altera i clock.

### A4. Protezioni (errori voluti, **solo con conferma**, per ultimi)
| Lavoro | Atteso |
|---|---|
| scrive oltre i dati (pagina non mappata) | fault MMU letto, esito 2, sessione bloccata, `reset` recupera |
| scrive nel codice (sola lettura) | fault MMU, come sopra |
| ciclo infinito, tempo 500 ms | esito 1, canale fermato o no, `reset` recupera |
| legge un indirizzo alto a caso (fuori da ogni tabella) | fault MMU |
Dopo ognuno: `reset`, poi `test mt` per confermare che la GPU sia sana. Il Mac e la HD 630 non dovrebbero risentirne: **non è verificato**, per questo è l'ultima prova. Nessuno di questi lavori esce dalla VMM isolata.

## B. 0.26.0

### B1. Copia veloce
Il motore di copia **LCE2** (runlist 5, PBDMA 2), già provato nei Test 14–16 a 3,25 GB/s, con un **canale separato** e una **VMM separata** che contiene buffer di RAM del Mac; la VMM dei programmi compute continua a non vedere la RAM. Canale: chid 1, USERD a `kGcUserd + 0x200` (nella traccia USERD del chid 2 = base + `0x400`: passo `0x200`, confermato dai chid 0, 1 e 2); istanza propria; runlist 5 con voce TSG 1 e chid 1; `0x2254` (USERD) resta quello del GR.
Buffer di appoggio: 4 MiB non contigui, una PTE di sistema per pagina (`0xD`), indirizzo ottenuto da `IODMACommand` come nel Test 16. **Un solo lavoro alla volta.**

### B2. Dati grandi
Da 4 a 64 MiB: VA `0x1000000`–`0x4FFFFFF`, VRAM `0x08000000`–`0x0BFFFFFF`. I trasferimenti passano a blocchi da 4 MiB. Così un lavoro da 64 MiB impiega decine di millisecondi invece di decine di secondi. L'azzeramento dei dati userà anch'esso la copia.

### B3. Rischi
- I due canali condividono la FIFO: la prima prova userà copie con il GR fermo e lavori senza copie, poi insieme.
- Un errore del copy engine blocca la sessione come un errore GR.
- La VMM di copia ha accesso alla RAM: il codice che la programma è solo del kext, i programmi utente non possono raggiungerla.

## C. Ordine delle prove
Test 34 (0.25.0): regressione, parametri, clock, temperatura, 200 lanci misti, protezioni per ultime. Test 35 (0.26.0): copia RAM→VRAM→RAM confrontata, dati da 1, 16, 64 MiB, poi lavori con dati grandi.

## D. Cosa non è verificato
Codifica `MOV c[0]`, recupero dopo ciclo infinito, due canali insieme, sospensione del Mac.
