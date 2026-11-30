# RIEPILOGO 12 – Chiusura del tentativo di reclock (strada B), 30/11/2026

Documento di punto fermo. Chiude il filone "far salire le frequenze della GTX 1050 su macOS col nostro driver" (strada B = usare
l'ucode PMU firmato di NVIDIA). Gli altri risultati del progetto (compute funzionante) restano validi e indipendenti.

## 1. In una frase
La nostra strada, **meccanicamente, funzionerebbe** — l'abbiamo dimostrato — **ma manca l'unico pezzo che non possiamo produrre né
estrarre: l'ucode PMU firmato da NVIDIA**, protetto da blob cifrato e da WPR bloccata dall'MMU. Muro hardware, non limite della nostra
implementazione.

## 2. Cosa funziona davvero (conquiste solide)
- **Compute reale sulla GTX 1050 in macOS** col nostro kext: canale GR, programmi compute, 16384 thread, carichi lunghi (fino a ~599
  GFLOP/s), libreria (map/matmul/div/sqrt/exp2/log2), interfaccia C, sessioni senza riavvii. (Test 28–49)
- **Catena ACR nostra** su SEC2: WPR + ACR + bootstrap di FECS/GPCCS (Test 24–27).
- **Reclock del driver decodificato** (traccia Test 53 → Analisi 40): è il **PMU** a scrivere il PLL (0x137000); l'host scrive solo i
  divisori/mux PTRIM (0x137270 = 0x87100006/04/03). Per questo a noi e a nouveau il PLL dava `badf5040`.
- **ACR-1 POSITIVO** (Test 55, Analisi 42/43): la nostra catena ACR **gestisce il falcon PMU (id 0)** — lo mette nella shadow WPR con
  FECS/GPCCS/SEC2 — e si ferma **solo** al controllo firma (col PMU segnaposto a firma finta: `mbox 0x0b`; coi 3 falcon validi: `mbox 0`).
  → Con l'immagine PMU **firmata** valida, la caricherebbe.

## 3. Il muro: l'ucode PMU firmato
Serve l'immagine PMU firmata da NVIDIA (immagine + `lsf_signature` 192B + descrittore). Non possiamo **calcolare** la firma (chiave
NVIDIA). Dobbiamo **copiarla**. Non ci riusciamo:
- **non è nei firmware pubblici** (linux-firmware ha gr/acr/sec2/nvdec per gp107, **niente pmu**);
- **nel blob del driver è cifrata** (nv-kernel.o_binary: 92% della .rodata a entropia massima — Analisi 41);
- **non è nella RAM di sistema** come blob WPR contiguo (via A);
- **non è raggiungibile** seguendo i puntatori di RM a tavolino (via B);
- **non è leggibile dalla FB/WPR** dall'host (via C: WPR protetta dall'MMU, legge zero).

## 4. Le tre vie tentate (30/11) e perché sono chiuse
| Via | Metodo | Esito |
|---|---|---|
| **A** | cercare il blob WPR assemblato nella RAM di sistema (dump5, scan veloce di 33 GiB) | **negativo**: RM non lo tiene in RAM. L'unico trovato era il **nostro** out_03 residuo (rimanenza RAM dalla sessione macOS, 0xAA) |
| **B** | seguire i puntatori interni di RM (kcore) fino a firma/immagine | **non praticabile**: strutture generiche (non il descrittore ucode) + puntatori **KASLR** (cambiano a ogni avvio, seguibili solo dal vivo) |
| **C** | leggere la WPR dalla FB via finestra PRAMIN (dump7, ultimi 64 MiB = dove RM mette la WPR, ~0xff7c0000/0xfffe0000) | **negativo**: le regioni WPR leggono **tutte zero** → protezione MMU. Nessun ucode firmato leggibile |

## 5. Dove stanno le cose
- **Chiavette** (scambio manuale, una porta): **NIVIDIA** = test macOS (EFI_test_43, kext 0.31.0, ha `EFI/OC/Kexts/PascalPost.kext`);
  **LINUXLIVE** = Linux (ha `casper/` + il `.run`); **Chiavetta funzionante Touchscreen** = NON TOCCARE. OC_EFI interna = `290c5da3…`,
  non modificare. Regola: prima di scrivere, verificare device USB reale + contenuto; scrivere solo con l'utente presente.
- **Kext/ctl pronti:** PascalPost 0.31.0 (`src/PascalPost/out_31`, bin `4373cbb5…`), pascalctl 0.15 (`src/pascalctl/out_15`), WPR con
  PMU segnaposto (`src/acr/out_03`), costruttore WPR parametrico `src/acr/costruisci_wpr_03.py` (accetta anche l'immagine PMU reale).
- **Materia prima dump:** `TEST_54/log_01..04/` (bootstrap, container, IMEM/DMEM del PMU, dump FB). Traccia driver: `TEST_53/log_01/`.
- **Documenti chiave:** ANALISI_40 (reclock), 41 (dump RAM/entropia), 42 (ACR-2), 43 (piano ACR-1), 44 (dump analisi), 45 (reverse);
  TEST_55/RISULTATI_01 (ACR-1 positivo).

## 6. Se un domani si riprende
Il collo di bottiglia è UNO: ottenere l'immagine PMU **firmata**. Idee non ancora tentate (tutte dure/incerte):
- intercettare l'immagine **durante** il DMA host→WPR (prima del lock), con strumentazione del driver (kprobe sul punto di copia);
- reversare lo **schema di cifratura** del blob (la routine sta nel `.text`, non cifrato) per decifrare l'ucode offline;
- cercare l'immagine firmata in RAM **durante** il caricamento (finestra brevissima), non dopo.
Se si ottenesse l'immagine: `costruisci_wpr_03.py <prefisso_pmu>` → `pascalctl test pmu-dry` → se `mbox 0`/`boot-msg` ok = PMU avviato;
poi inviare i comandi di reclock (scheletro in Analisi 40). La catena ACR è già pronta ad accettarla (ACR-1).

## 7. Giudizio finale
Obiettivo pratico "GPU veloce": resta **chiuso** (come già deciso dall'utente). Obiettivo intellettuale "capire se e come si potrebbe":
**raggiunto**. Abbiamo portato il tentativo fino al limite esatto consentito dalla sicurezza hardware di NVIDIA, e sappiamo **perché** è
il limite. La "zona grigia" resta grigia e confinata a questa macchina, come da intenzione iniziale.
