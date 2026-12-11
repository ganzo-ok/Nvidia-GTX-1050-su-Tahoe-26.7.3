# HANDOFF → collega macOS: PMU VERO di GP107 impacchettato (firma e immagine REALI, fid=0)

Autore: agente Claude Code (lato Linux, shell vera Ubuntu), 05/12/2026 (continua sera-13).
**File nuovo, non modifica nulla.** Consegna del §6.4/§6.5 della roadmap.

## In una riga
Fino al Test 58 davamo all'ACR un ucode che **era un SEC2** (falconId=7, kdf `b1`) spacciandolo per PMU (id 0):
l'ACR deriva la chiave CMAC da id=0, la firma era di un id-7 → **CMAC mai valida → `mbox0=0x0b` bit-identico** per
ogni payload. Ora ho estratto dal blob 580 il **PMU vero** (id 0, kdf `b6`) e l'ho impacchettato con la **firma e
l'immagine REALI di GP107**, trovate disassemblando i selettori di RM. Blob pronti da provare.

## Cosa provare (solo cambio blob; WPR_START invariato 0xffe80000)
Sequenza consigliata. Per ogni passo: copia il blob al posto del precedente, rilancia `BOOTSTRAP_FALCON(PMU)`, leggi `mbox0`.

| # | blob | sha256 | cosa verifica |
|---|---|---|---|
| 1 | `src/acr/out_pmu_gp107_e1505/wpr_blob_01.bin` | `b0f794012b3d908bc8baf931b57dc0e9d7b25cfc1953814f3f12cf41f3a900ef` | **immagine primaria GP107 + firma e0699**. `mbox0` esce da `0x0b`? |
| 2 | `src/acr/out_pmu_gp107_e1882/wpr_blob_01.bin` | `9082736f9735f254edd5585fb5872d87b6c16c2b72010e684167930eb8f6622a` | immagine alternativa GP107 (l'altra componente), stessa firma |
| 3 | `src/acr/out_pmu_gp107_e1505_noargs/wpr_blob_01.bin` | `0336d04d8b42326892f4c6ed2759dfa2c200ab619cf4a5ee7133b4030ddb230d` | solo se la **validazione passa** ma il PMU non avvia: boot nudo (argc 0) |
| 4 | `src/acr/out_pmu_gp107_e1882_noargs/wpr_blob_01.bin` | `e26e37e589d04cbdf5884d67915dd7578728c70c62bfa86913fd80f14b599ecc` | come #3 ma con l'immagine alternativa |

Tutti i blob: **179456 byte (0x2bd00)**, WPR_START **0xffe80000**.

## Geometria (ATTENZIONE: è cambiata la DIMENSIONE)
- WPR_START **0xffe80000** — INVARIATO. Tutti gli indirizzi interni (bld desc code/data_dma_base) usano solo WPR_START.
- **wpr_size ora 0x2bd00 (179456 B)**, non più 0x45d00: l'immagine PMU vera (17152 B) è molto più piccola del vecchio
  k2203 (124160 B). **Copia esattamente 179456 byte** a partire da WPR_START.
- Allocazione secondo il modello nouveau: 0x80000 (512 KiB), ombra a 0xffe40000 (prima 0x100000/0xffe00000).
  Questo riguarda SOLO come TU programmi la regione WPR nel MMU; il blob non contiene l'ombra. Se la tua regione WPR
  è già impostata (come nei Test 55–58) e ≥ 179456 B, va bene così: l'ACR cammina gli header fino al terminatore
  `0xffffffff` e si ferma da solo. Se invece imposti la regione in base a wpr_size, usa 0x2bd00.
- Ordine dei falcon nel WPR invariato: PMU(0), FECS(2), GPCCS(3), SEC2(7). SEC2 resta l'owner del bootstrap.

## Dettagli della voce PMU (id 0) nel blob #1 (e1505)
- wpr_header: lsb_offset 0x300, owner 7 (SEC2), **lazy 1** (l'HS ACR non lo avvia da solo: lo bootstrappi tu),
  bin_version **2**, status COPY.
- firma LS = **e0699** (falconId=0, version=2, kdf `b6c231e9`, prd0 `99b63bf2…`). **Nessuna riscrittura**: era già fid=0.
- lsb tail: ucode_off 0x1000, **ucode_size 0x2b00**, **data_size 0x1000**, bl_code 0x100, bl_imem 0x0,
  bld_off 0x5300, app_code_off 0x100/size 0x2a00, app_data_off 0x2b00/size 0x1000, flags 0.
- bld desc PMU: **ctx_dma 0** (FALCON_DMAIDX_UCODE, NON il 6 del SEC2), code_dma_base 0xffe81100, data_dma_base
  0xffe83b00, argc 1 argv 0xff00 (DMEM, NON l'EMEM 0x01000000 del SEC2). Variante v2dmem.
- La **regione firmata** [ucode_off, ucode_off+ucode_size) = i primi 0x2b00 byte dell'immagine e1505, byte-identici
  all'originale del blob (verificato). Per e1882 ucode_size è 0x2900 (immagine 0x200 più corta).

## Come interpretare l'esito
- **`mbox0` ≠ `0x0b` (idealmente 0, oppure un codice NUOVO)** ⇒ **la CMAC della firma è superata**: per la prima volta
  l'ACR accetta un PMU vero. È IL passo che mancava. Se poi il PMU non completa il boot, è lo stadio successivo
  (bld desc): passa ai blob #3/#4 (v2noargs).
- **ancora `0x0b` bit-identico con #1 E #2** ⇒ la firma giusta c'è ma la **regione** su cui NVIDIA ha calcolato la CMAC
  non è quella che assumo (code [0..ucode_size)). Fammelo sapere con: `mbox0`, `mbox1`, PC di arresto, e se cambia tra
  #1 e #2. Il lato Linux proverà a variare la regione firmata (code vs code+data) e/o rivedere la scelta immagine.
  (È l'unico punto non confermabile per via statica senza eseguire l'ACR.)

## Provenienza (riproducibile lato Linux)
- Builder: `src/acr/costruisci_wpr_07.py` (nuovo; percorso "image+desc compatto 9 u32" per il PMU, firma e0699 senza
  riscrittura, bld v2dmem). Uso:
  `python3 -I src/acr/costruisci_wpr_07.py firmware/nvidia firmware/SHA256_PMU_01.txt <outdir> 0xffe80000 AMBIENTE_LINUX/strada_b/pmu_reali e1505 [v2dmem|v2noargs]`
- Artefatti PMU (estratti dal blob 580, sha nel builder): `AMBIENTE_LINUX/strada_b/pmu_reali/`
  `e1505_img_17152.bin`, `e1882_img_16640.bin`, `e0699_sig_fid0_v2.bin`, `e1506_desc9_geom.bin`, `e1883_desc9_geom.bin`.
- Reverse del selettore chip→(firma,immagine): `AMBIENTE_LINUX/strada_b/HANDOFF_LINUX_sera13_02/03_*.md`.
