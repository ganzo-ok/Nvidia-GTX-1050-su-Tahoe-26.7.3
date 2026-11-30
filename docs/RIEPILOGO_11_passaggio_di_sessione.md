# Riepilogo 11 – stato valido (26/11/2026)

Unico punto di partenza. Leggere poi `TEST_40/PROCEDURA_01.md` (prossima prova), `TEST_39/RISULTATI_01.md`, `TEST_29/RISULTATI_01.md`, `ANALISI_28_CANALE_GR.md`, `ANALISI_27_GOLDEN_CONTEXT.md`, fine di `REGISTRO_MODIFICHE_01.md`. `ARCHIVIO_SUPERATI_01/` contiene documenti inesatti: non usarli. Il registro è storico: le voci del 24/11 sulle analisi 19 e 21–26 sono superate.

## 0. SALVARE SEMPRE I PROGRESSI (richiesta dell'utente)
Dopo **ogni** passo, prima di rispondere, e non alla fine della sessione (il limite di utilizzo può arrivare in qualsiasi momento):
1. `REGISTRO_MODIFICHE_01.md`: aggiungere in fondo cosa è stato fatto, hash, esito (solo aggiunte).
2. `TEST_N/`: uscite dei comandi, `ioreg`, `PROCEDURA_01.md`, `RISULTATI_01.md`.
3. Memoria `~/.claude/projects/-Users-stefanomastrodonato-Driver-Nvidia-GTX-1050-MacOS/memory/project-pascal-driver.md`: una riga con stato e prossimo passo.
4. A fine fase: aggiornare un nuovo `RIEPILOGO_NN`.
Niente di importante nello scratchpad (si svuota al riavvio).

## 1. Regole da rispettare
- Rispondere **sempre in italiano**, in modo semplice; tabelle brevi; dichiarare cosa NON è verificato.
- Progetto personale non commerciale: GTX 1050 Mobile (GP107, 10de:1c8d) su Dell XPS 15 9560, macOS Tahoe 26.7.1. La NVIDIA calcola, la HD 630 fa lo schermo. Non dire che la GTX è usabile per Metal.
- Prove solo sull'XPS 9560 e con la chiavetta **NIVIDIA** (riconoscerla per nome, mai per numero di disco). Mai toccare "Chiavetta funzionante Touchscreen". LINUXLIVE: solo eccezione per Linux (approvata); tenerla com'è.
- **OC_EFI** (EFI interna) non si modifica: config `290c5da39f367615373af94527cb88d8825a48d46e43916c0156de0724c8d893` (dal 29/11/2026: modificata dall'utente per AirDrop con Intel AX210, backup `EFI_residente_03`, elenco hash `EFI_residente_03_SHA256_01.txt`). Prima: `e669344e…` (`EFI_residente_02`): gli installer vecchi la controllano ancora e si fermerebbero; i nuovi devono usare `290c5da3…`. Non usare né proporre il PC Windows aziendale. Non riproporre BricsCAD/CAD.
- Ogni revisione è un file nuovo con suffisso `_NN`; mai sovrascrivere versioni provate.
- Prima di cambiare NIVIDIA: backup e hash in `TEST_N/`, snapshot `EFI_test_NN`, config controllato con `plutil -lint`, OC_EFI verificata uguale (lo fanno gli `installa_testNN_01.sh`).
- Kext nuovo: primo avvio con il solo `-ppost` deve comportarsi come prima; poi comandi **uno alla volta** con `sudo pascalctl`, dal 25/11 li lancia l'agente nel pannello Terminale con uno script che si ferma al primo errore; la password la scrive sempre l'utente. Dopo prova sporca: `pascalctl reset` o spegnimento completo.
- Passi con conferma dell'utente: "Sì, scrivilo" (codice) e poi "Sì, prepara" (installazione sulla chiavetta). Scaricare o cancellare solo con permesso.
- NullMoth: PolyForm Noncommercial. Firmware NVIDIA: uso personale, non ridistribuire.

## 2. Stato
| Fase | Stato |
|---|---|
| Test 0–20 | superati |
| Test 21–23 (ACR `0x25`) | falliti; risolto nel Test 26 (quale opzione non si sa) |
| Test 24–25 (Linux live, mmiotrace) | riusciti |
| Test 26 (ACR, `acr-cfg 0x1f8`) | riuscito |
| Test 27 (`test fecs`) | **riuscito due volte**, anche dopo reset; FECS/GPCCS avviati, valori uguali a nouveau |
| Test 28 (`test golden`) | **riuscito due volte** (contesto GR salvato) |
| Test 29 (`test grch`) | **riuscito due volte**: il GR esegue un comando compute (`0xC1C0`) |
| Test 30 (`test cp`) | **riuscito**: primo programma compute, due volte |
| Test 31 (`test mt`) | **riuscito**: 16384 thread, tutti i risultati giusti, due volte |
| Test 32 (sessione `cp-*`) | **riuscito**: 101 lavori `.pjob` giusti con un solo kext |
| Test 33 (carichi lunghi) | **riuscito**: fino a 1,37·10^11 FFMA, 599 GFLOP/s, risultati giusti bit a bit (campione sui più grandi) |
| Test 34 (parametri, clock, temperatura) | **riuscito**: parametri c[0], clock 607 MHz, 51–53 °C; protezioni: Test 35 |
| Test 35 (protezioni) | **riuscito**: 4 errori voluti contenuti, GPU recuperata con `reset` ogni volta |
| Test 36 (copia veloce) | **riuscito**: dati fino a 63 MB, 5,2 milioni di thread, uscita a 2,3 GB/s, fault visto in 2 ms |
| Test 37 (libreria `src/gpu/`) | **riuscito**: mappe e matrici fino a 1024³ giuste bit a bit; matmul lento (8,5 GFLOP/s, CPU 227,9) |
| Test 38 (`pascalgpu_02.py`, matrici a blocchi) | **riuscito**: 1024³ in 10 ms, fino a 223 GFLOP/s, bit a bit; in tutto ancora più lento della CPU |
| Test 39 (`pascalgpu_03.py`, preparazione in C) | **riuscito**: 2048³ in tutto 606 → 421 ms, bit a bit |
| Test 40 (kext 0.27.0, firma senza dati) | **riuscito**: 2048³ in tutto 142–149 ms (CPU ~75), bit a bit; rifiuti v3 provati: rifiutati, sessione intatta |
| Test 41 (kext 0.28.0, `pascalgpu_05.py`, dati nella GPU) | **riuscito** (in 3 parti per errori della prova): zona a zero tra sessioni, matrici residenti e catene bit a bit; costo fisso 5 ms = mappa BAR1 |
| Test 42 (kext 0.29.0, `pascalgpu_06.py`) | **riuscito**: costo fisso per lavoro 5,3 → 0,3 ms; catena 1024 in 11,6 ms (CPU 9,7); bit a bit |
| Test 43 (`pascalgpu_07.py`, altre funzioni) | **riuscito**: min/max/abs e riduzioni bit a bit, divisione esatta nei valori normali; casi speciali divisione/radice da correggere |
| Test 44 (`pascalgpu_09.py`, casi speciali) | **riuscito**: divisione e radice identiche a IEEE ovunque, casi speciali compresi |
| Test 45 (interfaccia C) | **riuscito** in 3 parti: rev. 02 (`pascalgpu_c_02.c`, `out_06/libpascalgpu.dylib`) tutta bit a bit |
| Test 46 (resistenza) | **riuscito**: 10000 lavori, un programma alla volta, 120 s di carico a 50–51 °C, 3 riaperture |
| Test 47 (errori voluti, 0.29.0) | **riuscito**: 6 errori contenuti, recupero con reset ogni volta |
| Test 48 (`pascalgpu_10.py`, exp2/log2) | **riuscito**: entro 1 ulp dalla libreria del Mac, casi speciali identici |
| Test 49 (interfaccia C rev. 03, exp2/log2) | **riuscito**: tutto giusto, exp2/log2 entro 1 ulp |

NIVIDIA (dal 27/11, Test 51): PascalPost 0.30.0 `8db05cc7…` (= 0.29.0 + reg-leggi), `EFI_test_42`. Prima: PascalPost 0.29.0 `13f61e00…` (provata nel Test 42), config `eecc69d1…` (= `3d39d76d…` + `framebuffer-unifiedmem` 2 GB, Test 50), solo `-ppost`, `EFI_test_41`; ritorno config: `TEST_50/config_before_test_01.plist`; ritorno kext: 0.28.0 in `TEST_42/PascalPost_28_backup.kext`. pascalctl: `src/pascalctl/out_14/pascalctl` (`2f8ffafa…`).

## 3. Prossimi passi
1. ANALISI_36 (frequenze): con fonti pubbliche non si alza la frequenza. Test 51 PREPARATO (27/11): kext 0.30.0 `8db05cc7…` con `reg-leggi` in sola lettura, `TEST_51/PROCEDURA_01.md`, installato su NIVIDIA (`EFI_test_42`) e PROVATO: GPCPLL non leggibile, "priv level violation" su 6 registri, PMU fermo → strada chiusa con mezzi sicuri (`TEST_51/RISULTATI_01.md`). **Ripreso 29/11 (strada B)**

### Strada B (ripresa 29/11/2026)
- Frequenze: muro HARDWARE confermato (Test 51 macOS = Test 52 Linux/nouveau: GPCPLL 0x137000 = badf5040 ovunque; si apre solo col PMU autenticato). VBIOS decodificata (`analizza_perf_01.py`): tetto motore ~1417 (boost reale 1911), memoria 3504; ora 607/405.
- **Test 53 (B2) RIUSCITO**: driver 580 su Linux porta la GTX a P0 1354/3504 MHz; traccia mmiotrace 113 MB in `TEST_53/log_01/`. Reclock = via ACR/SEC2/WPR (come Test 24–27) + bootstrap PMU PIO + coda comandi PMU; il GPCPLL lo scrive il PMU, non l'host.
- **Roadmap B1** in `ANALISI_39_ROADMAP_B1.md`: metà infrastruttura già nostra; mancano l'ucode PMU firmato (da estrarre dal blob `src/PascalProbe/.../nv-kernel.o`, non nei firmware pubblici) e il formato del comando reclock. Prossimi passi a tavolino.
; se riprende, l'idea aperta era il rendering 3D sulla GTX (non iniziato). Ritorno kext: `TEST_51/PascalPost_29_backup.kext`. Poi: rendering 3D sulla GTX (chiesto dall'utente). Test 50: HD 630 a 2 GB senza guadagni, config lasciato su NIVIDIA. Librerie valide: Python `src/gpu/pascalgpu_10.py`, C `src/gpu/out_07/libpascalgpu.dylib`; kext 0.29.0 su NIVIDIA.
2. Facoltativo: bisezione dei bit di `acr-cfg`.
Preparazione di ogni prova dopo un riavvio: `fw-tutti`, `wpr src/acr/out_02/wpr_blob_01.bin`, `test scrub`, `acr-cfg 0x1f8`; dopo `reset` solo `test scrub` e `acr-cfg`.

## 4. Da non dare per certo
- Quale opzione ha risolto `0x25`; `acr/ucode_load` e `acr/bl` non confrontati byte per byte con Ubuntu.
- Le 25 parole del golden diverse da nouveau variano tra avvii: origine ignota, non impediscono il Test 29.
- Provato compute con 16384 thread brevi; nessun rendering o Metal NVIDIA, clock di avvio.

## 5. Aggiornamento 30/11/2026 – B1 a tavolino (ANALISI_40)
- **A) Comando reclock:** code PMU (0x10a4a0/4a4/4c8/4cc) = contatori di sequenza, non puntatori; payload in DMEM. **Dimostrato lo split:** l'host non scrive mai 0x137000 (lo fa il PMU), commuta solo i divisori PTRIM (0x137270=0x87100006/04/03). Corpi grossi dei comandi passano per la FB (non su BAR0).
- **B) Ucode nel blob:** bootstrap PMU reale 367 B ricostruito dalla traccia → **NON presente** in nv-kernel.o_binary (né verbatim né XOR-1byte). Ucode impacchettato; l'ucode principale firmato passa per ACR/WPR, mai su BAR0.
- **C) Catena ACR:** il driver usa la **stessa** porta SEC2+ACR dei Test 24–27. L'ACR accetterebbe un'immagine firmata valida, ma non possiamo né firmarla né estrarla. **B1 è bloccato sull'ottenere l'ucode firmato.**
- **Unica direzione rimasta (non a tavolino):** dumpare l'immagine firmata dalla RAM kernel su Linux prima del lock WPR. Obiettivo frequenze resta chiuso per l'utente; progetto di nuovo in pausa salvo richiesta.
