# Analisi 29 – Primo programma compute (PascalPost 0.22.0, `test cp`)

25/11/2026 · Solo lettura. Fonti in `AUDIT_SRC_03` (hash in `SHA256_01.txt`): intestazioni pubbliche NVIDIA `clc0c0.h`, `clc1c0qmd.h`; Mesa 24.0.0 (`nve4_compute.c`, `emit_gm107.cpp`, `gm107.asm(.h)`, NVK). I file Mesa vengono da un mirror GitHub (`chaotic-cx/mesa-mirror`), non dal sito ufficiale. Nessun comando GPU.

## 1. Obiettivo
Un thread di un programma scrive `0x47504F4B` all'indirizzo virtuale `0x503000`. La pagina è riempita prima con `0xDEADBEEF`. Se compare il valore e le parole vicine non cambiano, il motore compute ha eseguito un nostro programma.

## 2. Programma (8 parole da 64 bit, generate da `src/acr/genera_compute_01.py`)
| Parola | Significato |
|---|---|
| `001fbc00fde007ef` | controllo: attesa massima (15), nessuna barriera, per le 3 istruzioni |
| `010005030007f000` | MOV32I R0, `0x503000` |
| `010000000007f001` | MOV32I R1, 0 |
| `01047504f4b7f002` | MOV32I R2, `0x47504F4B` |
| `001fbc00fde007ef` | controllo |
| `bc90000000070002` | ST.E.32 [R0:R1], R2 |
| `e30000000007000f` | EXIT |
| `50b0000000070f00` | NOP |

Verifiche: `MOV32I`, `NOP` e il formato del controllo riproducono codici già presenti in `gm107.asm.h`. `ST.E` ed `EXIT` derivano **solo** dalle regole di `emit_gm107.cpp`: sono i due punti più deboli.

## 3. QMD V02_01 (256 byte, campi da `clc1c0qmd.h`)
`QMD_MAJOR_VERSION` 2, `QMD_VERSION` 1 (NVK); `SM_GLOBAL_CACHING_ENABLE` 1; `RELEASE_MEMBAR` e `CWD_MEMBAR` = 1 (Mesa); `API_VISIBLE_CALL_LIMIT` NO_CHECK; `PROGRAM_OFFSET` 0; griglia 1×1×1, blocco 1×1×1; 8 registri; `CRS_SIZE` 0x800 (Mesa). Nessun buffer costante (il programma non ne usa). Parole non zero: 4=`0x40`, 11=`0x4014000`, 12–14=1, 18=`0x10021`, 19=`0x10001`, 30=`0x8000000`, 31=`0x800`.

## 4. Memoria
| Cosa | VA | Fisica (nuova zona, fuori da tutto il resto) |
|---|---|---|
| Risultato | `0x503000` | `0x03260000` |
| Codice (2 pagine) | `0x504000` | `0x03261000` |
| QMD | `0x506000` | `0x03263000` |
| Memoria locale (SLM) 1 MiB | `0x100000` | `0x03300000`–`0x033FFFFF` |

SLM: `CRS` 0x800 × 64 warp = 128 KiB per SM; 8 SM → 1 MiB (la scheda ne ha 5). Le finestre `0xFE000000`/`0xFF000000` non si sovrappongono agli indirizzi usati.

## 5. Comandi (canale del Test 29, sottocanale 1)
`SET_OBJECT 0xC1C0`; `SET_SHADER_LOCAL_MEMORY_A/B` (`0x790`) = `0x100000`; `NON_THROTTLED_A/B/C` (`0x2E4`) e `THROTTLED` (`0x2F0`) = 0, `0x20000`, `0xFF`; `LOCAL_MEMORY_WINDOW` (`0x77C`) `0xFF000000`; `SHARED_MEMORY_WINDOW` (`0x214`) `0xFE000000`; `SET_PROGRAM_REGION` (`0x1608`) = `0x504000`; `SET_SPA_VERSION` (`0x310`) `0x400`; `INVALIDATE_SHADER_CACHES` (`0x21C`) `0x1011`; `INVALIDATE_SKED_CACHES` (`0x298`) 0; `SEND_PCAS_A` (`0x2B4`) = QMD>>8; `SEND_SIGNALING_PCAS_B` (`0x2BC`) = 3; `WAIT_FOR_IDLE` (`0x110`); semaforo (`0x1B00`) come nel Test 29.
Non si replicano gli altri comandi di Mesa (texture, 64 scritture `SET_CWD_REF_COUNTER`): possono essere opzionali o no, **non è verificato**.

## 6. Tre invii
1. semaforo host; 2. configurazione senza lancio + semaforo GR; 3. lancio + semaforo GR. Così si separa un errore di configurazione da uno del programma.

## 7. Esiti e diagnosi
| Esito | Significato |
|---|---|
| valore `0x47504F4B` e semaforo 3 | programma eseguito |
| semaforo 3 ma valore vecchio | il lancio non ha prodotto la scrittura: ST, QMD o cache |
| niente semaforo 3 | programma bloccato o errore |

Registri letti: `0x400108`, `0x400100`, `0x409C18`, `0x407020`, SKED, e per ogni GPC/TPC trap GPC `0x502C90`, TPC `0x504508`, SM `0x504648`/`0x504650`; fault MMU di ogni unità; `0x40..` dell'ultimo metodo. Stop e poi `reset`.

## 8. Rischi
Un errore può lasciare il GR bloccato: `reset` o spegnimento. La HD 630 non dipende dalla GTX. La prova non mostra prestazioni, più thread, buffer costanti, disegno o Metal.

## 9. Passi
Kext 0.22.0 (`test cp`, id 13), pascalctl 0.10, Test 30.
