# Analisi 31 – Interfaccia di calcolo riusabile (PascalPost 0.24.0, pascalctl 0.12)

25/11/2026 · Solo lettura. Parte dal Test 31. Nessun comando GPU.

## 1. Obiettivo
Lanciare programmi compute nostri con i propri dati da `pascalctl`, senza scrivere e installare un kext per ogni prova. Il kext tiene aperta una **sessione** (ACR, FECS, golden, canale) e accetta lavori uno dopo l'altro.

## 2. Comandi
| Comando | Effetto |
|---|---|
| `pascalctl cp-apri` | richiede `fw-tutti`, `wpr`, `test scrub`, `acr-cfg 0x1f8` già fatti; esegue il percorso del Test 31 fino al canale e lo lascia attivo |
| `pascalctl cp-lancia lavoro.pjob [--uscita file] [--ripeti N]` | esegue il lavoro, restituisce i byte di uscita e il tempo |
| `pascalctl cp-stato` | sessione aperta, lavori eseguiti, ultimo errore |
| `pascalctl cp-chiudi` | ferma il canale |
| `reset` | invariato; rifiutato se la sessione è aperta (prima `cp-chiudi`), accettato se la sessione è **bloccata** |

I selettori nuovi del client (solo root, un client alla volta) sono 6 apri, 7 lancia, 8 chiudi, 9 stato. Le prove esistenti sono rifiutate con sessione aperta.

## 3. File `.pjob` (creato da Python, verificato dal kext)
Intestazione di 128 byte: `PJOB`, versione, dimensione totale, SHA-256 del resto; gruppi X/Y/Z, thread per gruppo X/Y/Z, registri, byte di codice, byte di dati, posizione e byte di uscita, byte di parametri, tempo massimo. Poi codice, parametri, dati iniziali.

Limiti imposti dal kext (rifiuto prima di toccare la GPU): codice ≤ 64 KiB, multiplo di 32 byte; dati ≤ 4 MiB in questa fase; uscita dentro i dati; registri 1–64; thread per gruppo ≤ 1024; gruppi ≤ 65535 per asse e thread totali ≤ 16 milioni; parametri ≤ 4 KiB; tempo ≤ 10 s; niente memoria locale o condivisa, niente barriere. Il QMD lo costruisce **il kext** da questi numeri: non si accetta un QMD esterno.

## 4. Memoria e isolamento
Un programma è codice arbitrario. La protezione sono le **tabelle delle pagine** della VMM nostra:
- nessuna pagina di memoria del Mac (nessuna PTE di sistema), solo VRAM: un programma non può leggere o scrivere la RAM;
- codice, GPFIFO e pushbuffer in **sola lettura** (il QMD resta scrivibile nella 0.24.0: lo aggiorna il motore e il kext lo riscrive a ogni lavoro) (bit 6 della PTE, `gp100_vmm_valid`), contesto e lista MMIO privilegiati (bit 5); scrivibili solo dati, semafori e SLM;
- pagine di guardia non mappate prima e dopo i dati;
- un accesso fuori dalle pagine genera un fault MMU, il kext lo legge e chiude la sessione.

Indirizzi: codice VA `0x800000`, parametri `0x810000`, dati `0xA00000` (4 MiB), semafori `0x502000`. Servono altre tabelle (fino a VA 16 MiB, 8 tabelle). Fisica: `0x04000000`–`0x047FFFFF` in VRAM.
I risultati tornano attraverso BAR1 (circa 2 MB/s in lettura): 4 MiB circa 2 s. La copia veloce via copy engine è una fase successiva.

## 5. Esecuzione di un lavoro
1. Validazione del file e SHA-256; scrittura di dati, parametri e codice; rilettura di codice, QMD e parametri.
2. Parametri come **buffer costante 0** nel QMD (`CONSTANT_BUFFER_VALID/ADDR/SIZE`, come Mesa e NVK). **Non ancora provato**: il primo lavoro di prova non lo userà.
3. Pushbuffer: `INVALIDATE_SHADER_CACHES`, `INVALIDATE_SKED_CACHES`, semaforo prima, `SEND_PCAS`, `WAIT_FOR_IDLE`, semaforo dopo. I puntatori del GPFIFO (512 voci) e le pagine di pushbuffer girano.
4. Attesa con `IOSleep(1)` fino al tempo massimo: non occupa un core.
5. Se scade: lettura diagnostica, `0x2634` e stop del canale; sessione **bloccata**, si accetta solo `reset`.
6. Controllo di errori GPC/TPC/SM, GR e MMU dopo ogni lavoro; se c'è un errore il lavoro è segnato fallito e la sessione bloccata.
7. Uscita: i byte richiesti, più nanosecondi GPU tra i semafori.

## 6. Cosa va protetto nel kext
- `clientClose` e la chiusura del processo: la sessione resta, ma un lavoro in corso finisce o scade prima di uscire dalla chiamata (chiamata sincrona, una alla volta).
- `resetGpu` e `stop` del kext: prima si chiude la sessione.
- **Sospensione del Mac:** oggi il kext non gestisce il risparmio energetico; con la sessione aperta non sospendere. Dopo un risveglio la sessione va considerata persa (`reset`). Non c'è ancora un controllo automatico.
- Nessuna regressione: i comandi `test` restano quelli di prima.

## 7. Prove previste (Test 32)
1. Regressione: `test mt` come nel Test 31, prima di aprire la sessione.
2. `cp-apri`, poi lo stesso programma del Test 31 come `.pjob`: 16384 risultati giusti.
3. 100 lanci di fila: tutti giusti, tempi stabili.
4. Parametri nel buffer costante.
5. Protezione: un lavoro che scrive fuori dai dati (atteso: fault letto, sessione bloccata, `reset` la recupera) e un ciclo infinito (atteso: scadenza, sessione bloccata, `reset`). **Da fare per ultime** e solo con conferma: sono errori voluti.
6. `cp-chiudi` e `reset`.

## 8. Cosa non è verificato
- Che il contesto resti sano tra lavori ripetuti; che i fault MMU dei programmi siano leggibili senza interrupt; che un programma in ciclo infinito si possa fermare senza `reset`.
- Buffer costante 0 in QMD, più di un CTA per asse, gruppi oltre 32 thread.
- Durata lunga, temperature (il kext non legge sensori) e consumo.

## 9. Passi
Due kext: **0.24.0** con sessione e `cp-lancia` senza parametri; **0.25.0** con parametri, prove di protezione e copia veloce. Poi i carichi lunghi con misura (direzione B).
