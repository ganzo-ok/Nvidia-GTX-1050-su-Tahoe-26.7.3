# Analisi 40 – B1 a tavolino: comando reclock, ucode nel blob, catena ACR (30/11/2026)
Lavoro solo a tavolino sui file già salvati (`TEST_53/log_01/` + blob del driver 580). Nessuna azione sulla GPU.
BAR0 mappata a 0xec000000 → offset registro = indirizzo − 0xec000000. Verificato con `grep/python` sulla traccia (108 MB) e sul
blob `kernel/nvidia/nv-kernel.o_binary` (112 MB).

---

## A) Il formato del comando di reclock (dalla traccia)

### Le code PMU sono contatori di sequenza, NON puntatori
I registri 0x10a4a0/4a4 (comandi) e 0x10a4c8/4cc (messaggi) contengono **piccoli interi che crescono di 1 per messaggio** e
tornano a capo (…6,7,8… poi 1,2,3…). Sono **indici ad anello** (una posizione = un messaggio), non offset in byte. Il payload del
comando **non** sta in questi registri: sta in DMEM.

| Registro | Ruolo osservato |
|---|---|
| 0x10a4a0 / 0x10a4a4 | due code di **comando** (host→PMU): host scrive indice+1 = "ho messo un comando" |
| 0x10a4c8 / 0x10a4cc | code di **messaggio** (PMU→host): host legge in polling, scrive indice per consumare la risposta |
| 0x10a1c0 (DMEMC) | finestra sulla DMEM: 0x1000000 = auto-incremento in scrittura, blocco0/offset0 (zona comando) |
| 0x10a1c4 (DMEMD) | dati DMEM in streaming (il corpo del comando/parametri) |

Le finestre di **lettura** DMEM dell'host (DMEMC con bit AINCR) stanno a offset ~0x3700–0x38cc: è lì che l'host legge le risposte del PMU.

### Il dato che conta: chi scrive cosa nel reclock (DIMOSTRATO)
Nella traccia **l'host non scrive MAI 0x137000** (il coefficiente del GPCPLL). L'host scrive solo i **mux/divisori** PTRIM accessibili:

| Registro host | Valori | Significato |
|---|---|---|
| 0x137270 (sorgente/divisore gpc2clk) | 0x87100006 (alto) · 0x87100004 (medio) · 0x87100003 (basso) | la **nibble bassa seleziona il divisore**: cambia col P-state |
| 0x137300 | 0x20000103 | configurazione divisore |
| 0x1371d0 / 0x1371d8 | 0x87100202 | instradamento |
| 0x137310 | 0x1100606 | instradamento iniziale |

**Sequenza del singolo reclock:**
1. l'host invia un comando al PMU via coda (indice 0x10a4a0 +1) → **il PMU riprogramma internamente il GPCPLL 0x137000**;
2. il PMU risponde sulla coda messaggi (host legge 0x10a4c8/4cc + DMEM a 0x3700);
3. l'host commuta mux/divisori PTRIM (0x137270, 0x137300) sul nuovo clock.

È il classico **switch "glitchless"**: si sposta l'uscita su un percorso alternativo, il PMU riprogramma il PLL, poi si torna.
Ecco perché a noi (macOS) e a nouveau 0x137000 dava `badf5040`: **quel registro è territorio del PMU**, non dell'host.

**Limite onesto:** il *corpo* esatto del comando "cambia pstate" (i byte nella DMEM/FB) non è ricostruibile al 100% dalla sola
traccia BAR0: i payload più grossi passano per la FB (framebuffer), che l'mmiotrace di BAR0 non vede. Abbiamo lo **scheletro del
protocollo** (code, finestre DMEM, split host/PMU), non il dizionario completo dei comandi.

---

## B) L'ucode PMU nel blob del driver (test byte-per-byte)

- Driver 580: come file ci sono **solo** `gsp_tu10x.bin` e `gsp_ga10x.bin` (Turing/Ampere). **Nessun PMU Pascal.**
- `nv-kernel.o_binary`: ELF 64-bit, .text 15 MB, **.rodata 82 MB**, simboli interni rimossi/offuscati (nessun simbolo `pmu/ucode/falcon`).
- **Prova decisiva.** Ho ricostruito dalla traccia il **bootstrap PMU reale** caricato via PIO (IMEMC=0x100fe00 → IMEM blocco 0xfe,
  non-sicuro): **367 byte** di codice (512 col padding). L'ho cercato nel blob:
  - 0 finestre da 20 byte presenti **verbatim**;
  - 0 chiavi **XOR a 1 byte** che lo facciano riaffiorare.
  → Nel blob **neppure il piccolo bootloader** è in chiaro: l'ucode è **impacchettato/cifrato**. Non è estraibile come file.
- Il **bootstrap (367 B) lo abbiamo** (dalla traccia). Ma è solo il loader: l'**ucode principale firmato** viene tirato dal PMU
  **via ACR/WPR (DMA dalla FB)** e **non transita mai su BAR0 in chiaro** → l'mmiotrace non può catturarlo.

**Conclusione B:** conferma e rafforza l'Analisi 37. L'ostacolo vero di B1 non è caricare l'ucode, è **procurarselo**: non è un file,
non è in chiaro nel blob, non è nei firmware pubblici.

---

## C) La nostra catena ACR accetterebbe quell'ucode?

- Il driver 580, al caricamento, usa **esattamente la porta SEC2+ACR dei Test 24–27**:

| Registro SEC2 | Accessi | Ruolo |
|---|---|---|
| 0x087100 | 14.151 | CPUCTL (polling stato HALT/attivo) |
| 0x087184 | 384 | IMEMD (carica l'ucode ACR via PIO) |
| 0x0871c4 | 126 | DMEMD |
| 0x08710c | 114 | BOOTVEC/CPUCTL |
| 0x0873c0 | 48 | ENGCTL |
| 0x087040 | 48 | MAILBOX0 |

  È **la stessa porta che il nostro kext pilota già** (ACR su SEC2, poi WPR).
- **Verdetto:** il meccanismo è condiviso. In linea di principio l'ACR accetterebbe un'immagine PMU **firmata NVIDIA e valida per i
  fuse di QUESTA GPU**. Ma:
  1. **non possiamo firmarla noi** (nessuna chiave privata NVIDIA);
  2. **non possiamo estrarla dal blob** (impacchettata, vedi B).
  → **B1 è bloccato a monte: sull'ottenere l'ucode PMU firmato, non sul caricarlo.** La porta c'è; manca la "chiave fisica" da infilarci.

---

## Dove siamo, in una riga
Metà infrastruttura (ACR/SEC2/WPR + PIO) la controlliamo e il driver la usa identica; il protocollo di reclock è chiaro nello
scheletro; **ma l'ucode PMU firmato non è né nostro né estraibile**. Senza quello, B1 non parte.

## L'unica direzione concreta rimasta (NON a tavolino, sessione Linux futura)
Catturare l'immagine firmata **dalla RAM** mentre il driver proprietario è caricato su Linux: RM tiene l'ucode in memoria kernel per
farne il DMA in WPR. Un **dump mirato di quella regione** (prima del lock WPR) darebbe l'immagine firmata **già pronta** per la nostra
catena ACR — saltando sia il packing del blob sia la firma. Resta da capire *dove* in RAM e *quando* (finestra prima del lock), ed è
comunque un lavoro non banale e di esito incerto. Da decidere se vale la pena, visto che l'obiettivo "GPU veloce su macOS" l'utente lo
considera chiuso.

Materia prima salvata: `TEST_53/log_01/` (traccia + estratti), blob estratto in scratchpad (temporaneo).
