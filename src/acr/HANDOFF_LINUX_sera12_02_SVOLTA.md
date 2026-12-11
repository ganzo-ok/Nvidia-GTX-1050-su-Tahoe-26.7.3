# HANDOFF sera-12 (parte 2) — SVOLTA: trovato il VERO PMU (falconId=0) nel blob

Agente Linux, sessione cloud, 05/12/2026. File NUOVO (non ho toccato gli esistenti).
Seguito di `HANDOFF_LINUX_sera12_01.md`. Qui c'è il risultato grosso.

## TL;DR
Ho ottenuto l'accesso al blob `/usr/src/nvidia-580.196.07/nvidia/nv-kernel.o_binary`
(112.676.816 B, versione ESATTA installata), l'ho decompresso (2350 archivi bindata,
raw-deflate, pura Python — nessun zstd/envydis) e ho cercato OGNI firma `LSF_UCODE_DESC`
con `falconId==0`.

**Esiste davvero un PMU firmato id-0, e non è nessuno dei candidati provati finora.**
Tutti i "candidati PMU" usati fin qui (k2197/2200/2203/2206) sono in realtà **SEC2 (id 7)**.

## Fatti verificati (non ipotesi)
1. Istogramma firme LS nel blob (181 trovate via coda kdf): falconId 0→73, 2→32 (FECS),
   3→31 (GPCCS), 7→17 (SEC2), +1/4/5/10. → il PMU id-0 c'è, ed è abbondante.
2. Il primo byte del `kdf` codifica la famiglia del falcon:
   **FECS=b4, GPCCS=b5, SEC2=b1, PMU=b6** (coda comune `c231e903b277d70e32a0698f4e8062`).
3. **8 firme PMU REALI** (fid=0, kdf=**b6**c231e9, `prdKeys` non-zero, depMapCount=0),
   entry bindata **e0696..e0703**, versioni {1,1,1,2,1,2,2,1}. Estratte in `pmu_reali/`.
4. **45 immagini-candidate PMU** (entry e1489..e1882): contengono il placeholder
   `LSF_UCODE_DESC` embedded con fid=0/kdf=b6; molte col marker immagine PMU Falcon
   `d000XX00 00fe0400 bda47e…`. Elenco completo in `pmu_reali/manifest.md`.
5. La tabella HAL `sig_image_desc` (`_nv006009rm`, slot 0x2c8..0x388) che il collega
   precedente aveva mappato contiene SOLO ucode id-7 (SEC2) o PKC: **nessun fid=0**.
   Quindi l'assunzione sera-9 "famiglia units=0xf0 = PMU" era SBAGLIATA — quei k
   (2197/2200/2203/2206, slot 0x2d8/0x370/0x378) sono SEC2. Il PMU è gestito FUORI da
   quella tabella (dal gestore ucode PMU di RM, che indicizza g_bindata_pvt[696..703]).

## Perché i Test 55–58 fallivano (ora chiaro)
Impacchettavamo come "falcon 0" un ucode id-7 (SEC2) con firma SEC2. L'ACR, per la voce
PMU, deriva la chiave CMAC da id=0 e confronta con la firma: non può mai combaciare →
`mbox0=0x0b` identico per ogni payload (tutti "sbagliati" allo stesso modo). Il fix
falcon_id (Test 58) non poteva bastare: il problema non era un byte nella firma, era che
non avevamo MAI un vero PMU. `0x0b` ≈ "verifica firma LS del PMU fallita" (ipotesi
dominante, coerente con tutto; conferma definitiva solo disassemblando l'ACR a 0x1336).

## Artefatti estratti (in `AMBIENTE_LINUX/strada_b/pmu_reali/`)
- `e0696..e0703_sig_fid0_vN.bin` — le 8 firme PMU reali (192 B).
- `eXXXX_img_<size>.bin` — 45 immagini-candidate PMU.
- `e0140_desc_660.bin`, `e0881_desc_660.bin` — descrittori con image_size combaciante.
- `index.json`, `manifest.md`.
Script riusabili (in `AMBIENTE_LINUX/strada_b/script/`):
- `hunt_pmu_id0.py` — cerca nel blob tutte le firme LSF_UCODE_DESC per falconId.
- `pmu_archive.py`, `decode_hal_run.py` — ricostruzione archivi / mappa HAL (blob staged).
- `parse_lsf_sig.py` — interpreta un sig-1.bin.
(uso: `python3 -I hunt_pmu_id0.py <blob>`; girano in puro Python su una copia del blob.)

## FASE SUCCESSIVA (per chi continua — serve ancora reverse)
1. **Scegliere la coppia GP107 (10de:1c8d):** quale delle 8 firme (e0696..e0703) e quale
   immagine (e1489..e1882) sono per QUESTO chip + la sua ucode-version dei fuse.
   Vie: (a) disassemblare il selettore PMU di RM che indicizza g_bindata_pvt[696..703]
   e le immagini, legando chip/fuse→indice; (b) incrocio per geometria/descrittore.
   Le immagini sono codice Falcon "stripped" (niente stringhe chip/data), quindi serve
   la via (a) o la geometria.
2. **Nuovo packaging:** il PMU NON usa il `sig_image_desc` del SEC2. Il builder attuale
   (`lsfw_sig_image_desc_v1` in `costruisci_wpr_0x.py`) va esteso per il formato immagine
   PMU (`d000XX00 00fe0400 bda47e…`): ricavare bl/code/data offset dall'header immagine,
   costruire LSB con firma fid=0 e ctx_dma PMU (=0, NON 6 come SEC2).
3. Solo allora rifare un blob WPR e passarlo al Mac (stesso WPR_START 0xffe80000).

## Lato Mac
Non cambiare nulla ora. NON provare altri ucode della vecchia serie (sono tutti SEC2).
Appena il Linux produce un WPR col PMU VERO (fid=0), si riprova BOOTSTRAP_FALCON(PMU).
