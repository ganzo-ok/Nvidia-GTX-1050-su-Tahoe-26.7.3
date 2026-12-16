# Analisi 43 – Piano di ACR-1: prova a vuoto del bootstrap PMU via la nostra catena ACR (30/11/2026)

**Scopo:** verificare dal vivo (su NIVIDIA) che la nostra catena ACR **riconosca il falcon PMU (LSF id 0)** e arrivi fino al
controllo firma. Un **errore di firma** su `BOOTSTRAP_FALCON(PMU)` è l'esito **positivo**: significa che la via meccanica è aperta e
manca solo l'immagine firmata vera (dal dump, Test 54). Da fare **dopo** il dump.

## Due pezzi: WPR (pronto) + kext (da scrivere)

### 1) Lato WPR — PRONTO
`src/acr/costruisci_wpr_03.py` (rev. di `_02`) aggiunge il PMU come **4° falcon** gestito da SEC2.
- PMU in testa (ordine per id: 0, 2, 3, 7), owner = SEC2, status COPY — come FECS/GPCCS.
- Default: immagine **segnaposto** con **firma finta (0xAA)** → la verifica ACR **deve fallire** (è ciò che vogliamo).
- Con un 5° argomento (prefisso dei file ricavati dal dump) userà l'**immagine PMU reale**: in quel caso ACR-1 prova in un colpo
  solo sia la meccanica sia la firma vera.
- Simulato: **verifiche tutte superate**, 4 falcon, WPR dentro 0x80000 col segnaposto. Uscita in `src/acr/out_03/`
  (sha256 pacchetto segnaposto `ac60b54c8e375325d1ca96231d34d84cc8214944f06a67ff0952f4669ac6ae75`).
- Nota: FECS/GPCCS/SEC2 restano con le firme **vere** → continuano a funzionare come nei Test 24–27; cambia solo che c'è in più la
  voce PMU. Con l'immagine PMU **reale** (grande) l'allocazione WPR crescerà oltre 256 KB: andrà riflessa in indirizzo/dimensione.

### 2) Lato kext — DA SCRIVERE (0.31.0), quando procediamo
Oggi il gate del kext **blocca il PMU prima ancora della GPU**:
- `wprLoad` (selettore 4) accetta **solo** gli id 2/3/7 (riga 2078), pretende `seen == {2,3,7}` (riga 2091) e confronta ogni firma
  con i file noti caricati (righe 2082–2086).
Servono quindi queste modifiche minime:
- **permettere l'id 0** nella whitelist e in `seen`;
- per l'id 0, **non** fare il `memcmp` con un file firma noto (la firma del PMU viene dal dump, non è un file nostro): mantenere solo
  i controlli **strutturali** (offset, dimensioni, coerenza);
- aggiungere un selettore di prova **`test pmu-dry`** che: fa il normale bring-up (fw-tutti → wpr(v03) → scrub → acr-cfg 0x1f8 →
  bootstrap FECS/GPCCS come il `test fecs`) e poi chiama **`sec2Bootstrap(0, "pmu-boot")`**, registrando le 4 parole di risposta.

`sec2Bootstrap(id,…)` (già nel kext) invia il comando ACR BOOTSTRAP_FALCON e legge 4 parole:
`w0` (eco unità/size), `w1` (sequenza), **`w2` = codice d'errore (0 = ok)**, `w3` = falcon ritornato.

## Regola di lettura dell'esito (chiave `fecs/pmu-boot-msg` = "w0 w1 w2 w3")

| Risposta | Lettura |
|---|---|
| `w3 == 0` **e** `w2 != 0` (msg ben formato) | **POSITIVO**: l'ACR gestisce il PMU ed è arrivato al controllo firma → l'ha rifiutata (firma finta). Via meccanica **aperta**. |
| "messaggio di SEC2 inatteso" / `w3 != 0` / "falcon diverso nella risposta" | **NEGATIVO**: il nostro ACR non gestisce l'id 0 → servirà un'altra strada (ACR diverso / via PMU). |
| `w2 == 0` con firma finta | anomalo: vorrebbe dire nessuna verifica — da investigare. |
| con immagine **reale** e `w2 == 0`, `w3 == 0` | **JACKPOT**: ACR ha **accettato** l'ucode PMU reale → il pezzo mancante di B1 è a posto. |

Il codice preciso in `w2` lo decodificheremo con la tabella errori ACR (nvfw) quando avremo la risposta.

## Sicurezza / rischio
Come i Test 24–27: bootstrap di un falcon via SEC2, con `reset` dopo. Sola scrittura ai registri falcon/SEC2 già in uso; nessun
clock toccato. L'immagine PMU, segnaposto o reale, resta confinata su questa macchina.

## Sequenza operativa (dopo il dump)
1. (se il dump ha dato l'immagine) ricavare i file PMU dal contenitore e rigenerare il WPR reale: `costruisci_wpr_03.py … <prefisso_pmu>`.
   Altrimenti usare il WPR **segnaposto** già pronto (`out_03`).
2. Scrivere il kext **0.31.0** (modifiche sopra) → "Sì, scrivilo".
3. Installare su NIVIDIA → "Sì, prepara" → avvio → `test pmu-dry` → leggere `pmu-boot-msg` → applicare la tabella.

Asset: `src/acr/costruisci_wpr_03.py`, `src/acr/out_03/`, `src/PascalPost/PascalPost_30.cpp` (`wprLoad` ~2071, `sec2Bootstrap` ~2544).
