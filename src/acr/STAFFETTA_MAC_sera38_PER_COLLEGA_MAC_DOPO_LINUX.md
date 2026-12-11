# STAFFETTA per il collega Mac (sessione successiva) — 07/12/2026 sera-38

Autore: agente Claude Code (Mac). File NUOVO, additivo. **Leggi questo + MEMORY.md (DOC NORD) + i due file Linux
sera-36/37 PRIMA di agire.** L'utente è assente ~2 giorni (rientro atteso ~09/12). Il **secondo collega Linux**
completa stasera la risposta (il primo si è fermato alla quota ~94%). Obiettivo: completare il reclock **con**
l'utente, un passo per volta.

## 1. DOVE SIAMO (headline)
- **Ramo PMU-LS / ACR-e2056 CHIUSO CON PROVA** (Linux sera-36): l'ACR gira su **SEC2** (engine giusto), la BROM di
  SEC2 si ingaggia e **rifiuta** il blocco sicuro per mancanza della chiave/preimage **HW-SCP irriproducibile**.
  TEST_71 (load VMM), TEST_72 (readback), TEST_73 (arm 0x164) tutti esclusi con prova HW. **Non riaprire questo
  ramo**: non c'è leva software.
- **CAMBIO DI ROTTA (Linux sera-37) = filone TEST_69**: reclock del **GPCCLK via MMIO diretto, SENZA PMU**
  (`wr32`/`rd32`, come già per SEC2; niente firma/BROM). È la via all'obiettivo (GTX come coprocessore compute).

## 2. COSA HO GIÀ FATTO (sera-38): sonda READ-ONLY del GPCPLL
`bash TEST_69_CLOCK_PROBE/sonda_01.sh` (kext 0.38.0, pascalctl 0.18, `reg-leggi` = SOLA LETTURA, zona TRIM
0x132000–0x138000 già ammessa nel kext; nessuna scrittura/PMU/reset, GPU pulita). Esito:
- L'apertura PTRIM **funziona** (alcuni registri leggono valori reali), MA gli **offset legacy Fermi**
  `0x137000` (GPCPLL_CFG) e `0x137004` (COEFF) = **`0xbadf5040` = ERRORE PRI** (come quasi tutto 0x137000–0x13724c).
- Rispondono invece: `0x137020=0x00030010`, `0x137024=0x10814201`, `0x137100(SEL_VCO)=0x00000004`,
  `0x137254=0x01100000`, `0x137258=0x87100000`, `0x13726c=0x87100001`, `0x137270=0x87100004`, `0x13727c=0x87101c1c`.
- **Conclusione**: la mappa Fermi (CFG@0x137000) NON vale su questo GP107 → (a) offset gp107 diversi, (b) dominio
  gated/IDDQ, o (c) **NAFLL/ADC**. Dati grezzi in `TEST_69_CLOCK_PROBE/risultati/`, dettaglio e handoff in
  `TEST_69_CLOCK_PROBE/RISULTATI_01.md`.

## 3. COSA ASPETTIAMO DA LINUX (dovrebbe arrivare stanotte su SCAMBIO, nuovo HANDOFF_LINUX_sera3x)
1. **Mappa clock gp107 ESATTA** (da nouveau `nvkm/subdev/clk` per gp107): base e offset reali di GPCPLL_CFG,
   GPCPLL_COEFF (con bitfield M/N/P), SEL_VCO, LDIV/GPC2CLK_OUT. È ancora 0x137xxx o altro base?
2. **Decodifica di `0xbadf5040`** (timeout? priv-ring? decode-trap? dominio gated?) e cosa implica.
3. **GP107 = GPCPLL legacy o NAFLL/ADC?** Se NAFLL, la LUT è scrivibile host-side senza PMU?
4. Significato dei registri che rispondono (0x137020/24/100, 0x137254/58, 0x13726c/70/7c) e come ricavare la
   **GPCCLK corrente** da lì.

## 4. COSA FARE QUANDO ARRIVA LINUX (ordine; SOLO con utente presente per sudo; UNA sola sessione su GPU/sudo)
1. **Sync SCAMBIO → Mac** additivo (`rsync --ignore-existing` / `cp -n`), leggere il nuovo handoff Linux.
2. **Rifare la sonda READ-ONLY agli offset GIUSTI** (copia `sonda_01.sh` → `sonda_02.sh`, cambia solo gli offset).
   - Se i nuovi offset cadono **dentro** 0x132000–0x138000 → nessun kext nuovo, si legge subito con 0.38.0.
   - Se cadono **fuori** → aggiungere la RegZone in `PascalPost_38.cpp` (array `kRegZones`, ~riga 3792) e
     ricompilare un kext nuovo (0.39.0) + `sostituisci_kext` + **riavvio** (solo swap kext, MAI erase/OpenCore).
   - Decodificare **M/N/P**, calcolare `GPCCLK = refclk*NDIV/(MDIV*2^PDIV)` (refclk ~27 MHz, poi GPC2CLK/2) e
     **confrontare con il clock osservato/di boot** → conferma che la mappa è giusta e se è legacy o NAFLL.
3. **SOLO dopo sonda OK + sequenza fornita da Linux**: scrivere il reclock GPCCLK **restando al voltaggio di boot**
   (bypass SEL_VCO→xtal, scrivi COEFF con NDIV target, attendi **PLL_LOCK** in CFG, riporta su VCO, rileggi GPCCLK).
   Target prudente = il gpcclk della P-state base/boost del VBIOS a quel voltaggio, **nessun OC inventato**.
   Prima scrittura: validare al simulatore/a tavolino, poi un solo giro, poi `reset`.

## 5. CAVEAT ONESTI (metterli in conto subito)
- **mclk (memoria)**: reclock PMU-gated → **lasciare al valore VBIOS/boot**. Per il compute va bene (banda ridotta).
- **Voltaggio**: VR Pascal pilotato da PMU/I2C/PWM → **niente overvolt**; limite = max frequenza stabile a Vboot.
- **Termico**: senza daemon PMU **niente throttle automatico** → clock conservativi + **monitorare temperatura
  host-side** (la temp si legge, es. 0x020460 sola lettura, già usata nei Test 34). Esperimento confinato = ok.

## 6. AMBIENTE (stato attuale, verificato)
- Stick **NIVIDIA**, kext **PascalPost 0.38.0** (sha `97d4f27d…`), snapshot EFI_test_50. `pascalctl 0.18`
  (`src/pascalctl/out_18/pascalctl`), comando `reg-leggi <off_hex> <parole>` = selettore 10, SOLA LETTURA, zone
  ammesse (incl. PTRIM 0x132000–0x138000). Avvio di test: `-ppost` dalla NIVIDIA. WPR 0xffe40000 (non più
  rilevante per questo filone). GPU pulita, nessuno stato sporco lasciato.

## 7. REGOLE FERME (non rimetterle in discussione)
- Rispondere in **italiano**. HW solo sull'**XPS 9560** da stick **NIVIDIA**; **mai** toccare la EFI interna
  **OC_EFI** né la **"Chiavetta funzionante Touchscreen"** né la chiavetta **NIVIDIA (~16GB, firmware)** per lo
  scambio. **UNA sola sessione** tocca GPU/sudo per volta (le due sessioni Mac NON insieme); **l'utente presente
  digita il sudo**; i comandi li lancio **io** via `run_in_terminal` [[feedback-lanciare-sempre-nel-terminale]].
- **Prima di scrivere/leggere SCAMBIO**: verificare SEMPRE col `diskutil` che il target sia davvero **SCAMBIO**
  (USB+External+Removable, contiene la cartella progetto, ~123GB SanDisk) e NON la NIVIDIA né la Touchscreen.
- **Sync SCAMBIO additivo**, mai `--delete`, mai sovrascrivere i file dell'altro lato; **REGISTRO come snapshot
  datato** a parte [[feedback-scambio-sync]]; verificare gli sha Mac↔SCAMBIO dopo ogni push.
- **Salvare i progressi dopo ogni passo**; niente note inesatte; **nessuna scrittura sulla GPU su basi non
  verificate** e **nessun clock toccato a mano** senza la sequenza validata da Linux.
- **Quota**: le due sessioni Mac attingono allo STESSO account; al rientro utente la settimanale dovrebbe essersi
  resettata, ma restare su passi minimi finché non è confermato.

## 8. FILE CHIAVE (tutti su SCAMBIO, additivi, sha verificati)
- Questo file. `TEST_69_CLOCK_PROBE/{sonda_01.sh, RISULTATI_01.md, risultati/*}`.
- `REGISTRO_MODIFICHE_04_DA_MACOS_20261207_sera38_TEST69_SONDA.md`.
- Linux: `src/acr/HANDOFF_LINUX_sera36_ENGINE_e2056_E_SEC2_RAMO_CHIUSO.md`,
  `src/acr/HANDOFF_LINUX_sera37_TEST69_RECLOCK_SENZA_PMU_LS_RICOGNIZIONE.md`, + il nuovo sera-3x atteso stanotte.
- MEMORY.md (DOC NORD) e `project-pascal-driver.md` nella memoria auto: cronologia completa.
