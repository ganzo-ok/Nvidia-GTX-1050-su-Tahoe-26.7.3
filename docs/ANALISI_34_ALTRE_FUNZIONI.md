# Analisi 34 – altre funzioni della libreria (progetto, 26/11/2026)

Stato: **solo progetto**. Solo libreria (`pascalgpu_07.py`), nessun kext nuovo (0.29.0), nessun riavvio. Codifiche da `AUDIT_SRC_03/emit_gm107.cpp` (Mesa 24.0.0).

## 1. Nuove operazioni in `mappa`
| Operazione | Istruzioni GPU | Precisione attesa |
|---|---|---|
| `x / y` | MUFU.RCP + 2 correzioni con FFMA | quasi sempre arrotondata giusta; da misurare |
| `sqrt(x)` | MUFU.RSQ + correzione con FFMA | idem |
| `minimo(x, y)`, `massimo(x, y)` | FMNMX | esatta |
| `abs(x)` | FFMA con modificatore o FMNMX(x, -x) | esatta |
| `exp2(x)`, `log2(x)` | MUFU.EX2 / MUFU.LG2 | approssimata (errore di pochi ulp, NON garantito) |
MUFU ha latenza variabile: si usa una barriera di scrittura e un'attesa, come per le letture.

## 2. Riduzioni (somme totali)
`somma(v)`, `punto(a, b)`, `massimo(v)`, `minimo(v)` su array o vettori già nella GPU:
- passo GPU: 16384 thread, il thread t somma `v[t], v[t+16384], …` in quest'ordine (letture contigue tra thread vicini);
- passo CPU: le 16384 somme parziali lette (64 KiB) e sommate in ordine.
L'ordine è fisso, quindi un riferimento in C con lo stesso ordine dà **gli stessi bit**; il risultato può differire di poco da una somma fatta in un altro ordine (normale con i float).

## 3. Prove
- Simulatore: tutte le nuove istruzioni simulate (MUFU con il valore float32 esatto, quindi solo il flusso e i registri sono verificati, non la precisione).
- Test 43 sulla GPU: `+ - *`, min, max, abs bit per bit; divisione e radice: errore massimo in ulp e percentuale di risultati identici alla CPU, su 4 milioni di valori casuali e casi speciali (0, negativi, infiniti, numeri molto piccoli: comportamento da osservare); riduzioni bit per bit con il riferimento in C, tempi contro Accelerate.

## 4. Non incluso (dopo, se serve)
Interfaccia in C per programmi non Python; seno/coseno; interi; uscita più veloce in Python.
