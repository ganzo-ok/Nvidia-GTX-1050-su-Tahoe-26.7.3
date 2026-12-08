# Analisi 33 – dati che restano nella GPU (progetto, 26/11/2026)

Stato: **solo progetto**, nessun codice. Base: kext 0.27.0 (Test 40), libreria rev. 04.

## 1. Problema (misurato nel Test 40, matrici 2048, lavori v3)
| Parte | ms |
|---|---|
| preparazione nella libreria | ~24 |
| ingresso nel kext (lettura 3,6 + copia 15,7) | ~19 |
| calcolo GPU | 77 |
| uscita (copia 5,1 + scrittura 2,5) | ~8 |
| resto del kext (impostazione, attesa, ecc.; NON misurato a parte) | ~10 |
Anche un lavoro minuscolo costa ~5 ms (mappa da 1000 elementi): costo fisso, origine NON misurata.

## 2. Idea
Oggi ogni lavoro ricopia tutti i dati e azzera il resto dei 64 MiB usati. Con i **lavori v4** la zona dati della sessione resta com'è tra un lavoro e l'altro: si caricano solo i dati nuovi, si legge solo ciò che serve, e i risultati possono restare nella GPU per il lavoro successivo.

## 3. Kext 0.28.0
1. Lavoro **v4** = v3 (firma su intestazione, codice, parametri) + 2 campi nell'intestazione, oggi obbligatoriamente a zero:
   - byte 104 `IOFF`: dove scrivere i byte d'ingresso nella zona dati (allineato a 4 KiB);
   - byte 108 `FLAGS`: bit 0 = conserva (non azzerare il resto), altri bit a zero.
   Con v4: si copiano solo `INIT` byte a `IOFF`; `OLEN` può essere 0 (nessuna lettura); `INIT` può essere 0.
2. `cp-apri`: azzera una volta tutti i 64 MiB (16 copie da 4 MiB), così un lavoro v4 non vede mai dati di sessioni precedenti. `cp-chiudi` e `reset` come oggi.
3. Lavori v1, v2, v3 invariati (azzerano come prima).
4. Nuovi tempi: `PS-job-setup-us` (scrittura di codice, parametri, QMD e riletture) e `PS-job-wait-us`, per capire il costo fisso di ~5 ms.
5. Limiti invariati: solo VRAM, 64 MiB, 10 s, temperatura, firma; un errore blocca la sessione e i dati si perdono (serve `reset`).

## 4. Libreria rev. 05
- `b = g.carica(array)` → zona nella GPU (allocazione semplice nei 64 MiB, pagine da 4 KiB); `g.leggi(b)`; `g.libera(b)`.
- `g.matmul(A, B, …)` accetta array o matrici già nella GPU; `tieni=True` lascia il risultato nella GPU.
- Una matrice nella GPU tiene una disposizione fissa (righe con passo 128 colonne). Se un risultato deve fare da matrice di sinistra serve la versione trasposta: un piccolo programma GPU di trasposizione (lancio in più).
- `mappa` con ingressi e uscita nella GPU.

## 5. Prove previste (Test 41)
Avvio con il solo `-ppost` come la 0.27.0; regressione v1/v2/v3; v4: caricare A una volta e fare 10 prodotti con B diverse, catene C = A·B poi D = C·E senza rileggere C, confronto bit per bit con la CPU; dati di una sessione chiusa non visibili nella successiva; tempi `setup`/`wait`.

## 6. Cosa aspettarsi (stime, NON misurate)
- matmul 2048 con A e B già nella GPU e risultato letto: ~77 + 8 + costo fisso → ~90–95 ms (oggi 145; CPU ~75).
- Catene senza letture intermedie: si paga solo il calcolo più il costo fisso: qui la GPU può battere la CPU nel tempo totale solo se il costo fisso scende sotto pochi ms.
- Il guadagno vero dipende dal costo fisso di ~5 ms, ancora da spiegare.
