# Analisi 42 – ACR-2: la nostra catena ACR può gestire il PMU? (verdetto a tavolino, 30/11/2026)

Domanda ACR-2: **senza** avere ancora l'ucode del PMU, la nostra catena ACR (Test 24–27) è in grado di *gestire* il falcon PMU, o
servirebbe un ACR diverso? Analisi dei nostri asset, nessuna azione.

## 1) Quale ACR eseguiamo
`linux-firmware/nvidia/gp107/acr/ucode_load.bin`: **17152 byte, sha256 `5d2ce92a781c6c42a781a50badfbfc7db9267945996ee46aaa15429facdf2920`**,
**identico** a quello di gp102. È l'**ACR generico Pascal (GP10x)** — lo stesso binario che usa il driver proprietario. E RM, con
questo ACR, **il PMU lo bootstrappa**. Quindi la via del PMU è, per costruzione, dentro le capacità di questo ACR.
> Limite onesto: certezza al 100% che *questa* immagine accetti l'id 0 richiede la prova **ACR-1 dal vivo** (il binario è codice
> falcon, non disassemblabile con sicurezza a tavolino). Ma non stiamo usando un ACR ridotto/nouveau-specifico: è quello pieno di RM.

## 2) Il nostro costruttore WPR è parametrico
`src/acr/costruisci_wpr_02.py` replica fedelmente nouveau. Oggi emette **3 falcon gestiti**, tutti con owner = SEC2 (id 7):

| Falcon | LSF id | formato caricato |
|---|---|---|
| FECS | 2 | bl+inst+data+sig (bootloader desc v1) |
| GPCCS | 3 | idem (v1, FORCE_PRIV_LOAD) |
| SEC2 | 7 | immagine+descrittore firmati (bootloader desc v2) |

La costruzione (wpr_header 24B + lsf_signature 192B + lsb_header + immagine, per ogni falcon) è **identica e parametrica**: la lista
`lsfws` è una semplice lista Python.

## 3) Aggiungere il PMU (LSF id 0) = estensione, non riscrittura
Per gestirlo come 4° falcon bootstrappato da SEC2 servono:
- una voce in più in `lsfws` (es. `lsfw_...(LSF_PMU=0, 'PMU', ...)`), owner = SEC2, status COPY;
- rilassare la verifica a riga 171 (`seen == [2,3,7]`) per includere lo 0;
- forse un piccolo loader per il formato di impacchettamento del PMU (abbiamo già due varianti: v1 e v2 immagine+desc — il PMU è un
  RTOS come SEC2, quindi probabilmente v2).

Nessuna riprogettazione della WPR: stessa struttura che già produciamo e che l'ACR già legge.

## 4) Cosa manca davvero — e viene tutto dal dump
- **immagine ucode del PMU**;
- **firma** (`lsf_signature_v1`, 192 byte) legata ai **fuse di QUESTO chip**;
- campi del **descrittore bootloader** (dimensioni code/data, imem offset, entry point).

In `linux-firmware/gp107` il PMU **non c'è** (solo acr, gr, nvdec, sec2) → il **dump (Test 54) è l'unica fonte**. E poiché nouveau non
carica il PMU su Pascal, non esiste un template pubblico per l'LSB header del PMU: lo ricaveremo dal **descrittore dentro il contenitore
dumpato** + dalla traccia del Test 53. Lavoro, ma guidato.

## Verdetto ACR-2 (incoraggiante)
- **Niente ci obbliga a un ACR diverso.** Eseguiamo l'ACR generico Pascal, lo stesso di RM che il PMU lo gestisce.
- **Aggiungere il PMU alla nostra WPR è un'estensione parametrica** del codice che già abbiamo, non una riscrittura.
- **L'unico vero collo di bottiglia resta l'immagine firmata del PMU** → esattamente ciò che il dump (Test 54) deve procurare.
- La residua incertezza "*questo* ACR accetta l'id 0" si chiude solo con **ACR-1 dal vivo**: lì un **"errore di firma"** su
  BOOTSTRAP_FALCON(PMU) con immagine finta = conferma che la strada meccanica è aperta.

## Ordine consigliato
1. (fatto) **ACR-2 a tavolino** → verde: nessun ostacolo strutturale.
2. **ACR-1** su NIVIDIA (prova a vuoto, serve una revisione kext con `BOOTSTRAP_FALCON(PMU)` + immagine segnaposto) — cancello meccanico.
3. **Dump** (Test 54, già pronto) → procura l'immagine firmata.
4. Montaggio: aggiungere il PMU al costruttore WPR, caricare, avviare, poi i comandi di reclock (scheletro in Analisi 40).

Asset verificati: `src/acr/costruisci_wpr_02.py`, `src/acr/out_02/wpr_rapporto_01.txt`, `linux-firmware/nvidia/gp107/acr/`.
