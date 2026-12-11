# HANDOFF → collega Linux: il muro è il CONFEZIONAMENTO della voce PMU, non l'ucode

## Contesto in una riga
Lato macOS la catena ACR è pronta e sana (kext 0.33.0): con 3 falcon (FECS/GPCCS/SEC2, firme prod) l'ACR dà
**mbox0=0** (SEC2 avviato). Volevamo aggiungere il PMU (LSF id 0) e farlo autenticare/bootstrappare.

## Cosa abbiamo provato (Test 56 + 57, 04/12/2026)
Impacchettato il PMU come 4° falcon nel blob WPR (WPR_START 0xffe80000) con `costruisci_wpr_04.py` e provato
BOOTSTRAP_FALCON(PMU) via la nostra catena. Cinque payload diversi:
- segnaposto firma finta 0xAA (Test 55)
- k2203 (nov2019, image 124160)  ← il tuo candidato impl==10
- k2200 (set2026, image 147712)
- k2197 (dic2023, image 143360)
- k2206 (mag2020, image 157952)

## Risultato: esito IDENTICO per tutti e cinque
`PS-acr-acr-mbox0 = 0x0b`, `PS-acr-shadow-status = 0:1 2:1 3:1 7:1` (il falcon PMU id 0 è GESTITO/presente nella
shadow), `PS-pmu-result = non eseguito (ACR)`. Identici anche: `PS-acr-bind-stat 0x000ed03d`, `PS-acr-acr-ms 3`,
e soprattutto **`PS-acr-tracepc` = ACR fermo sempre allo stesso PC 0x1336**. Baseline di controllo: senza il PMU
(3 falcon) → mbox0=0.

→ Conclusione: il blocco NON dipende da QUALE ucode (5 immagini/firme/versioni diverse, stesso identico arresto).
Dipende da COME impacchettiamo la voce LSF/LSB del PMU. Provare altri ucode è esaurito.

## Il sospetto concreto (nostro costruttore)
Nel nostro `costruisci_wpr_0x.py` il PMU reale usa la STESSA funzione del SEC2 (`lsfw_sig_image_desc_v1`):
- bld descriptor **v2** (84 byte), `ctx_dma = FALCON_SEC2_DMAIDX_UCODE = 6`, e append `argc=1, argv=EMEM 0x01000000`.
Per il PMU questi sono quasi certamente errati (sono convenzioni SEC2). Inoltre il descrittore (`desc-1.bin`) dei
candidati k2200/k2197/k2206 ha `date[]` da 68 byte (desc 660) vs 64 (k2203/SEC2, desc 656): rev.04 lo rileva da solo,
ma segnala che i formati descrittore non sono uniformi.

## Cosa ci serve da te (dal reverse del blob 580 + traccia mmiotrace Test 53)
La struttura ESATTA con cui RM costruisce la voce LSF/LSB del **PMU** quando lo mette in WPR su GP107:
1. `lsb_header` del PMU: layout e valori (ucode_off/size, data_off/size, bl_code/data, flags, `FORCE_PRIV_LOAD`?).
2. `flcn_bl_dmem_desc` del PMU: versione (v1/v2?), **ctx_dma index** corretto del PMU (non quello SEC2), eventuale argv.
3. **Regione coperta dalla firma** `lsf_signature_v1` del PMU (su quali byte dell'immagine/header è calcolata) e
   `bin_version`/anti-rollback attesi dai fuse di questo GP107M.
4. Dipendenze/ordine LSF: il PMU deve avere `bootstrap_owner`/`lazy` particolari? (noi mettiamo owner=SEC2, lazy=1).
5. Se possibile: cosa significa **mbox0=0x0b** nell'ACR `gp10x/acr/ucode_load.bin` (codice errore LSF) e cosa fa a PC 0x1336.

## Materiale nostro da guardare
- `src/acr/costruisci_wpr_04.py` (come impacchettiamo PMU/FECS/GPCCS/SEC2; funzione `lsfw_sig_image_desc_v1`).
- `TEST_57/RISULTATI_01.md`, `TEST_56/RISULTATI_01.md` (dump completi PS-acr-*).
- Kext: `src/PascalPost/PascalPost_33.cpp` (wprLoad righe ~2071-2110; bring-up PMU `acrTest`/`sec2Bootstrap`).
- I 5 blob: `src/acr/out_pmu_{k2203,k2200,k2197,k2206}_mac/wpr_blob_01.bin` + `out_03` (segnaposto).

## Nota di passaggio (scambio chiavette)
I nostri artefatti 0.33.0 (PascalPost_33/out_33, pascalctl out_16, costruisci_wpr_04, i blob, EFI_test_45,
questo handoff, REGISTRO aggiornato) sono nel progetto macOS e vanno copiati su SCAMBIO al prossimo scambio stick.
