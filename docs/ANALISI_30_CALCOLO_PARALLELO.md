# Analisi 30 – Calcolo vero con 16384 thread (PascalPost 0.23.0, `test mt`)

25/11/2026 · Solo lettura, fonti in `AUDIT_SRC_03`. Parte dal Test 30. Nessun comando GPU.

## 1. Cosa calcola
`R[i] = A[i] * B[i] + 1.0` in virgola mobile a 32 bit, con `A[i] = i`, `B[i] = (i % 7) + 1`, `i` da 0 a 16383: 512 gruppi da 32 thread, `i = gruppo*32 + thread`. I risultati sono interi sotto 2^24, quindi esatti: il confronto con la CPU è bit a bit (il kext costruisce i float senza usare la FPU).

## 2. Programma (24 parole, `src/acr/genera_mt_01.py` → `gr_mt_01.h`)
`S2R` (numero di thread e di gruppo), `SHL`, `IADD`, `IADD32I`, `MOV32I`, `LD.E` (A, B), `FFMA`, `ST.E` (R), `EXIT`, NOP.

| Istruzione | Riscontro |
|---|---|
| `SHL` immediato, `IADD`, `IADD32I`, `FFMA`, `MOV32I`, `NOP`, parola di controllo con barriere | **uguali** a codici già presenti in `gm107.asm.h` |
| `ST.E`, `EXIT` | provate sulla GPU (Test 30) |
| `LD.E`, `S2R` | solo dalle regole di `emit_gm107.cpp`: **punti più deboli** |

Barriere: `S2R` 0/1 e `LD` 0/1 scrivono la barriera; chi li usa la aspetta; tutte le altre attese sono massime (15).
Il generatore contiene un simulatore che decodifica le 24 parole ed esegue i 16384 thread: tutti i risultati coincidono con quelli attesi. **Limite:** il simulatore usa le stesse codifiche, non prova che la GPU le interpreti così.

## 3. QMD
Come Test 30, con `CTA_RASTER_WIDTH` 512, `CTA_THREAD_DIMENSION0` 32, `REGISTER_COUNT` 16. Un gruppo = un warp da 32 thread.

## 4. Memoria (VA; fisica nella zona `0x03400000`)
| Cosa | VA | Dimensione |
|---|---|---|
| A | `0x520000` | 64 KiB |
| B | `0x530000` | 64 KiB |
| R + pagina di guardia | `0x540000` | 64 + 4 KiB, riempite con `0xDEADBEEF` |

Codice, QMD e SLM del Test 30 (VA `0x504000`, `0x506000`, `0x100000`).

## 5. Invii e misura
Come il Test 30, ma il segmento di lancio contiene un semaforo **subito prima** del lancio e uno **dopo** `WAIT_FOR_IDLE`: il tempo è la differenza dei due timestamp della GPU. Include lancio, esecuzione e attesa; i clock sono quelli di avvio, **non massimi**: non è una misura delle prestazioni della scheda.

## 6. Controlli
Ogni `R[i]` confrontato (errori contati, primi 4 elencati); guardia intatta; A e B invariati; valori `0xDEADBEEF` rimasti = thread non eseguiti; errori GPC/TPC/SM come nel Test 30.

| Esito | Significato |
|---|---|
| 16384 giusti, guardia intatta | riuscito |
| Nessun valore scritto | `LD.E` o `S2R` sbagliate, o lancio |
| Tutti uguali o ripetuti | `S2R` sbagliata |
| Valori sbagliati ma distinti | `LD.E` o `FFMA` |

## 7. Non prova
Memoria condivisa, barriere tra thread, buffer costanti, prestazioni reali, uso prolungato, disegno, Metal.

## 8. Passi
Kext 0.23.0 (`test mt`, id 14), pascalctl 0.11, Test 31.
