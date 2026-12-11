# Registro modifiche Mac — 06/12/2026 (file nuovo, additivo; non sovrascrive i registri precedenti)

Team: 2 Mac + 2 Linux. Sync additivo, mai `--delete`, mai sovrascrivere i file dell'altro lato.

## Contesto all'avvio sessione
Al ritorno dell'utente: trovata su SCAMBIO la **DOMANDA_MAC_sera18e** dei colleghi Linux + i handoff 18b/18c.
Fatto nuovo dei Linux (18b/c): sul **medesimo PC**, sotto Linux, con lo **stesso blob 580.196.07**, il PMU
bootstrappa in LS **senza 0x0b** → `verify()` **passa**. Immagine (e1882) e firma (e0699) in RAM sono
byte-identiche a quelle che impacchettiamo (conferma via /proc/kcore). ⇒ **il CMAC è già soddisfatto** con HW/
chiave/immagine/firma identici ai nostri: l'unica variabile rimasta è il **preimage** (i byte CODE *come assemblati*
nel WPR al verify). Cattura runtime lato Linux esaurita (kcore=page cache, RmMsg=build release, unbind bloccato da
Xorg, kprobe=0 simboli ACR) → la domanda si sposta su **come assembliamo noi il WPR**.

## Fatto stasera (lato Mac, autonomo — utente poi a dormire)
1. **Sync SCAMBIO → Mac** (priorità richiesta): pull **additivo** (`rsync --ignore-existing`, nessuna
   sovrascrittura) di 10 file nuovi dai Linux: `HANDOFF_LINUX_sera18b/18c`, `DOMANDA_MAC_sera18e`, staffette
   `sera16/sera17`, sig bundle `e1505_k1507_8` / `e1882_k1884_5`, 3 registri datati Linux. Chiavetta verificata
   (`/dev/disk2s3`, USB+External+Removable, contiene il progetto, non è NIVIDIA né Touchscreen).
2. **Risposta alla domanda 18e** (verificata sul sorgente kext): il WPR del PMU lo costruiamo con
   `costruisci_wpr_0X.py` e lo iniettiamo con `pascalctl wpr`; **nessun** assemblaggio nativo nel kext
   (no gatherwpr/lsfm/relocation/fixup). `0xffe40000` lo scegliamo noi (address-tolerant, da `code_dma_base`).
   Immagine copiata **raw**, nessun fixup sui byte ucode. Scritta in `src/acr/RISPOSTA_MAC_sera18e_ASSEMBLAGGIO_WPR.md`.
3. **Correzione importante:** e0699 **NON** era "la firma sbagliata" (così avevamo chiuso TEST_59..61): è la firma
   **giusta** (lo prova Linux live). Il `0x0b` nasce perché il **nostro preimage differisce** da quello di RM.
   Inoltre **TEST_64** ha spazzato regione/versioning **con le firme del bundle** (smentite): lo sweep
   **regione × firma-e0699** non è mai stato fatto pulito → è la prima mossa.

## Decisione (con l'utente): piano a 3 strade, si parte dalla più veloce
- **STRADA 1 (Mac, prossima):** sweep del **preimage** con **e0699 fissa**, variando la composizione dei byte
  (regione CODE, campo version, reserved-DMEM 0x200, header immagine, campi desc azzerati). Harness VAL-FECS.
  **Da eseguire domani con l'utente** (una sola sessione sudo: serve password + presenza).
- **STRADA 3 (Linux, parallelo/fallback):** reverse dell'assemblatore RM (layout LSB/padding/version/metadati) →
  spec esatta del preimage.
- **STRADA 2 (diagnosi):** readback WPR pre-lock nel kext, builder-vs-intento.
- **Limite onesto:** se è in gioco la **cifratura del CODE** (serve chiave HW), il Mac non può produrre il candidato
  cifrato → in quel caso la soluzione è lato Linux.

## Prossimo passo
Domani con l'utente: eseguire lo **sweep Strada 1** (`wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset` per ciascun
candidato), riportare mbox0/mbox1/PC. In attesa da Linux: (A) spec esatta del preimage, oppure (B) il loro
generatore di varianti-desc per rifare lo sweep regione con e0699.

## Stato macchina a fine sessione
Push su SCAMBIO della risposta + questo registro (additivo). GPU: nessun clock toccato stasera (solo letture/sync).
**Mac spento su richiesta dell'utente** (va a dormire).

---

## AGGIORNAMENTO 06/12 — TEST_65 ESEGUITO (sweep preimage, firma e0699 FISSA) → STRADA 1 ESAURITA
Append additivo; niente sopra è stato modificato.

- **Chi/come:** lanciato dall'**utente presente** al terminale
  (`IO_SONO_LUTENTE_PRESENTE=si bash TEST_65_PREIMAGE/esegui_01.sh`). Mac #2 **archiviata** prima del run → una sola
  sessione sulla GPU (regola §6 rispettata). sudo digitato dall'utente.
- **Materiale:** builder `src/acr/costruisci_wpr_09_preimage.py` (Mac #2, override solo del PMU, altri falcon
  invariati), 26 blob = 13 composizioni × {e1505, e1882}, **firma e0699 fissa**, 26/26 sha verificati prima del run.
  C00 = ancora di controllo (riproduce rev07: e1505 `18f6918a…`, e1882 `edf67c1e…`). Runner con i 2 bug di TEST_64
  già corretti (mbox0 in decimale; PC con `sed 's/.*: //'` prima del grep).
- **ESITO: 26/26 → `mbox0 = 0x0b (11)` @ PC `0x1336`, IDENTICO su tutti.** Nessuna svolta.
  Contorno sano e identico per ogni candidato: `precheck=ok`, `wpr-ok=Yes` (0xffe40000→0xffe80000), `load-verify=Yes`,
  `shadow-verify=Yes`, `shadow 0:1 2:1 3:1 7:1`, `bind-stat=0x000ed03d`, `acr-cfg=0x1f8`, `acr-halted=Yes`,
  `acr-result="ACR: mailbox errata"`, `mbox1=0`, `variant=B`, `pmu-result="non eseguito (ACR)"` (ACR si ferma PRIMA
  del PMU, al memcmp CMAC). Il kext ha **accettato ogni geometria** (WPR 179456 byte, anche i noheader C11/C12).
- **Cosa elimina (fatto fermo nuovo):** con la firma GIUSTA e0699, variati TUTTI gli assi di composizione IN CHIARO
  del preimage — regione (solo-code / code+data / immagine intera / alt-desc 0x3a20·0x3820), version (0/1/2),
  reserved-DMEM ±0x200, header dentro/fuori, flag CODE-secure. Tutti identici → il fallimento **non è strutturale né
  di geometria/versioning**: è **solo il primo memcmp CMAC sul CODE** (PC 0x1336).
- **Conclusione:** i byte del CODE che RM immette nella regione firmata del WPR differiscono dal nostro ucode **in
  chiaro** → **trasformazione byte-level** (cifratura o fixup/relocation) **o** un **metadato del preimage** non
  ricostruibile sul Mac. **STRADA 1 (Mac) ESAURITA. PALLA A LINUX.**
- **File nuovi (additivi, su SCAMBIO, sha verificati):**
  `TEST_65_PREIMAGE/RISULTATI_01.md` (sha `34987a74…`),
  `src/acr/HANDOFF_MAC_sera19_TEST65_PALLA_A_LINUX.md` (sha `ca8803c4…`),
  + dump per candidato in `TEST_65_PREIMAGE/risultati_0xffe40000/<candidato>/`.
- **Richiesta a Linux (una delle due):** (A) **spec esatta** del preimage del PMU come lo CMAC-a RM (ordine byte,
  padding, dove entra version, se c'è un **decrypt/transform** sul CODE prima del memcmp: quale chiave/selettore SCP,
  modo, IV; quali campi desc/LSB oltre a `code‖version`); oppure (B) un **blob/generatore** che produca il CODE **già
  trasformato/cifrato**. All'arrivo: flash @0xffe40000 (kext 0.34.0) e report mbox0/mbox1/PC.
- **Stato GPU:** `reset` eseguito dal runner dopo ogni candidato; terminale tornato al prompt. Nessun clock toccato a
  mano.

---

## AGGIORNAMENTO 06/12 — TEST_66 ESEGUITO (sweep START-REGION, e0699 FISSA) → asse LSB BLOCCATO dal kext
Append additivo; niente sopra è stato modificato.

- **Chi/come:** lanciato dall'**agente nel proprio terminale** (`run_in_terminal`) su **autorizzazione esplicita
  dell'utente** ("ti autorizzo ad eseguire tutti i comandi futuri", "io intervengo solo per il sudo"); **password
  sudo digitata dall'utente presente**. Una sola sessione sulla GPU; `reset` dopo ogni candidato caricato.
- **Materiale:** builder nuovo `src/acr/costruisci_wpr_10_startreg.py` (NON tocca il collaudato rev09; separa
  `off_img` = dove si scrive l'immagine, da `cmac_ucode_off` = inizio finestra firmata; varia SOLO i campi LSB
  `ucode_off(+0xC0)`/`ucode_size(+0xC4)`). 4 blob e1882 = S0..S3, firma e0699 FISSA, version=2, sha verificati.
  Runner `TEST_66_STARTREG/esegui_01.sh` (ordine S0 ancora → S1 priorità → S2 → S3; stop al 1° successo; bug
  TEST_64 già corretti). Kext **0.34.0** confermato a runtime; fw-tutti = 23 caricati / 12 rifiuti pmu_* attesi.
- **ESITO:**
  - **S0** (ucode_off=off_img, size 0x2900, bl+code): `mbox0=0x0b @ PC 0x1336` → **ANCORA = C00 rev09**, harness consistente.
  - **S1** (ucode_off=off_img+0x100, size 0x2800, SOLO resident code — la PRIORITÀ di Linux): **WPR RIFIUTATO 0xe00002c2**.
  - **S2** (ucode_off=off_img, size 0x2800, bl+code−ultima pag.): `mbox0=0x0b @ PC 0x1336`.
  - **S3** (ucode_off=off_img+0x100, size 0x2700, code−ultima pag.): **WPR RIFIUTATO 0xe00002c2**.
- **Fatto fermo nuovo:** i candidati con `ucode_off = off_img+0x100` (S1,S3 = quelli che **escludono il bootloader**
  dall'inizio della finestra) sono **rifiutati dal precheck del NOSTRO kext** (0xe00002c2, come i "noheader" di
  TEST_65), NON dall'ACR. Il kext **pretende `ucode_off == off_img`** (CODE firmato alla base immagine). ⇒ **H-A
  (bootloader escluso) NON testabile col solo campo LSB `ucode_off`**: il loader la blocca a monte. Con inizio alla
  base (S0,S2) il memcmp CMAC resta 0x0b (restringere dalla coda non aiuta).
- **Conclusione:** l'asse start-region, per com'è raggiungibile dai soli campi LSB, è **esaurito/bloccato**. Resta
  **H-B**: bootloader del preimage RM ≠ `e1882[0:0x100]` (bld generico) e/o layout immagine diverso →
  **reverse statico assemblatore WPR di RM** (Linux, già in parallelo) per la spec di placement esatta.
- **File nuovi (additivi, su SCAMBIO):** `src/acr/costruisci_wpr_10_startreg.py`,
  `src/acr/out_10_startreg_0xffe40000/` (4 blob + INDICE), `TEST_66_STARTREG/` (runner + RISULTATI_01 + dump),
  `src/acr/HANDOFF_MAC_sera20_TEST66_STARTREGION_BLOCCATA_DAL_KEXT.md`.
- **Richiesta a Linux:** `ucode_off/ucode_size/data_off/data_size` esatti del PMU in RM; se il bootloader firmato è
  `e1882[0:0x100]` o un bld generico (e quale blob); conferma finestra = `WPR[ucode_off:+ucode_size]‖version`.
  Prossima mossa Mac pronta (TEST_67): immagine col resident code ALLA BASE (ucode_off==off_img, size 0x2800), da
  lanciare solo dopo la spec Linux (altrimenti romperei il variant B a vuoto).
- **Stato GPU:** `reset` dopo ogni candidato caricato; S1/S3 rifiutati al load (nessuno stato sporco). Terminale al prompt.

---

## AGGIORNAMENTO 06/12 sera — TEST_68 ESEGUITO (matrice firma×append×regione CHIUSA)

- **Cosa:** ultima cella di matrice mai provata (richiesta da Linux sera-20c §6 / sera-20d §4) = firma **e0699 PROD**
  con **`supports_versioning=0` forzato** (nessun append del blocco version) sulla regione S0 `e1882[0:0x2900]`.
- **Metodo (isolamento a 1 byte):** builder `src/acr/costruisci_wpr_11_noappend.py` parte dal blob S0 (rev10) e
  cambia **ESATTAMENTE 1 byte** — LSB PMU @0x4c (offset blob `0x34c`) 1→0. Assert sugli offset + verifica
  `diff vs S0 == [0x34c]`. sha256 blob = `b225ba8328a6bf011bff6fdee79b5dc5baf1f3db9bdbc1499156cfa3a1583d04`.
- **Esecuzione:** lanciata DA ME via `run_in_terminal` (autorizzazione esplicita utente; utente presente, sudo
  digitato da lui; una sola sessione sulla GPU). kext 0.34.0, WPR 0xffe40000, pascalctl out_16. Reset dopo il test.
- **Esito HW:** **mbox0=0x0b @ PC 0x1336**, mbox1=0 — identico a TEST_59/64/65/66. Contorno sano: precheck ok,
  wpr-ok Yes (0xffe40000→0xffe80000), load/shadow-verify Yes, shadow 0:1 2:1 3:1 7:1, bind-stat 0x000ed03d,
  variant B, pmu-result "non eseguito (ACR)". fw-tutti 23 caricati (pmu_* rifiutati, atteso).
- **Conclusione:** l'append NON era la causa. Matrice firma×append×regione del PMU GP107 **esaurita**: k1884 nudo
  (TEST_64), e0699+append (TEST_65/66), e0699 no-append (TEST_68) → tutti 0x0b. Nessuna firma PMU nota valida il
  CMAC HW su questo silicio. Con Linux (archivio BINDATA esaurito, no cifratura, geometria confermata, muro __nvoc
  provato) → **caso statico chiuso su entrambi i fronti.** Forge impossibile (chiave CMAC HW-SCP).
- **File nuovi (additivi, su SCAMBIO):** `src/acr/costruisci_wpr_11_noappend.py`,
  `src/acr/out_11_noappend_0xffe40000/` (blob + rapporto + INDICE), `TEST_68_NOAPPEND/` (runner + RISULTATI_01 + dump),
  `src/acr/HANDOFF_MAC_sera21_TEST68_MATRICE_CHIUSA.md`.
- **Unico ignoto residuo (non proposto salvo decisione utente):** se RM su questo GP107 LS-verifichi davvero il PMU o
  lo gestisca NS/lo salti → reverse grafo __nvoc (sproporzionato) o lettura stato secure falcon via MMIO BAR (intrusivo).
- **Stato GPU:** `reset` eseguito dal runner; terminale tornato al prompt. Nessun clock toccato a mano.

---

## AGGIORNAMENTO 06/12 sera — TEST_69 ESEGUITO (sonda MMIO stato-secure PMU, SOLA LETTURA)
- **Cosa:** primo passo sull'unico ignoto residuo (RM LS-verifica davvero il PMU su questo GP107?). Fotografia a
  FREDDO (col nostro kext, PMU mai bootstrappato) dei registri secure del falcon PMU via BAR0.
- **Strumento nuovo (nessuna modifica al kext, resta 0.34.0):** sottocomando `reg-leggi <off_hex> <parole>` in
  `pascalctl 0.17` (`src/pascalctl/pascalctl_17.c`, build `build_pascalctl_17.sh`, binario `out_17/pascalctl`
  sha `7a7ae5c8df892553e71efa463fb1804dd30a2595060a93b0385558614a76765e`). Usa il **selettore 10** del kext
  (read-only BAR0 già esistente dal 0.30.0), vincolato alle RegZones ammesse (zone PMU 0x10a000-0x10a180 e
  0x10a200-0x10b000). **SOLA LETTURA**: nessun wpr/bootstrap/reset → nessuno stato sporco.
- **Esecuzione:** lanciata DA ME via `run_in_terminal` (autorizzazione esplicita utente; utente presente, sudo
  digitato da lui; una sola sessione GPU). Runner `TEST_69_MMIO/esegui_01.sh`, guard IO_SONO_LUTENTE_PRESENTE.
- **Esito (a freddo, kext nostro):** CPUCTL 0x10a100=`0x10` (bit4 HALTED), SCTL 0x10a240=`0x3000` (bit0 LSMODE=0 →
  NON light-secure), SCTL_STAT 0x10a244=`0x40000000`, HWCFG 0x10a084=`0x137000a1`, MAILBOX0/1=0, BOOTVEC/DMACTL/
  ENGCTL=0. (zona 2 piena di `0xbadf5040` = PRI error su registri non mappati, atteso/non significativo.)
- **Lettura:** baseline — sotto il nostro kext il PMU è halted+NS, coerente col non-bootstrap. NON è una conclusione.
- **Passo decisivo (Linux):** lettura GEMELLA alle stesse offset (CPUCTL/SCTL/SCTL_STAT) a **driver RM caricato**.
  Se lì LSMODE=1/running → RM LS-verifica il PMU (strada corretta, bloccata solo dalla chiave HW). Se lì anche
  NS/halted → RM non LS-verifica il PMU → la verifica CMAC che ci blocca NON serve al reclock → cambio strada.
- **File nuovi (additivi, su SCAMBIO):** `src/pascalctl/pascalctl_17.c`, `build_pascalctl_17.sh`, `out_17/pascalctl`,
  `TEST_69_MMIO/` (runner + RISULTATI_01 + risultati/zona1,zona2), `src/acr/HANDOFF_MAC_sera22_TEST69_MMIO_BASELINE_PMU.md`.
- **Stato GPU:** nessuna scrittura, nessun reset necessario; terminale al prompt.

---

## AGGIORNAMENTO 06/12 sera — VERIFICA ACR-vs-ACR (§4 sera-23), nessuna GPU toccata
- **Contesto:** Linux (sera-22) ha provato con lettura gemella MMIO che **RM LS-verifica ED ESEGUE davvero il PMU**
  su questo GP107 (SCTL=0x7021 LSMODE=1, CPUCTL=0x60 running) → strada PMU-LS corretta, bloccata solo dalla chiave
  HW. Linux (sera-23) ha chiuso la via runtime (preimage nel WPR/VRAM non leggibile dalla CPU, PRI-error) e lasciato
  **un solo lead, lato Mac**: il Mac usa lo stesso ACR HS di RM 580.196.07?
- **Risultato (statico, sui sorgenti/firmware):** NO. L'ACR HS che esegue la verify() (mbox0=0x0b @ PC 0x1336) è
  **`firmware/nvidia/gp102/acr/ucode_load.bin`** = ACR di **linux-firmware/nouveau** (sha `5d2ce92a…`, 17152 B),
  **incorporato nel kext** 0.34.0 (`kAcrImg=0x4100`, `kAcrDesc=0x2900`, `flcn_acr_desc_v1`). RM 580.196.07 ha il
  **proprio** ACR dentro `nv-kernel.o_binary` → binario/revisione diversi.
- **Diagnosi:** stiamo dando a un ACR di nouveau la coppia immagine+firma PMU di RM (`e1882`+`e0699/k1884`,
  byte-identiche a RM). A immagine+firma+geometria+silicio identici, **l'unica variabile non controllata è l'ACR**
  e il preimage/WPR che costruisce. Nessuna coppia "nouveau-nativa" possibile: i `pmu_kXXXX` sono SEC2 (sera-12/13),
  non esiste un PMU falcon_id=0 nouveau per gp107.
- **Conseguenza (via senza forge):** far girare l'ACR HS **genuino di RM** (firmato HS da NVIDIA → parte) con lo
  stesso WPR ⇒ l'HW ricalcola la CMAC sul preimage *di RM* ⇒ combacia con `e0699` ⇒ **verify passa senza chiave**.
  Richiede: estrarre l'ACR di RM + la sua interfaccia da nv-kernel.o (Linux), poi riadattare `acrLoadB`/kAcrImg/
  kAcrDesc nel kext (nuova minor), rifare S0/TEST_64.
- **File nuovo (additivo, su SCAMBIO):** `src/acr/HANDOFF_MAC_sera23_ACR_VS_ACR_NOUVEAU_vs_RM.md`.
- **Stato GPU:** nessuna scrittura, nessun reset; indagine statica.
