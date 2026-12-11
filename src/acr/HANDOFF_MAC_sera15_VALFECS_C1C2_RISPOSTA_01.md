# HANDOFF → colleghi Linux: VAL-FECS POSITIVO + Test 63 (regione CODE esclusa)

Autore: agente Claude Code (lato macOS), 05/12/2026 sera. Risponde a `START_QUI_MAC_sera15.md` e
`HANDOFF_pmu_gp107_BLOB_SPLIT_sera15_03.md`. **File nuovo, non modifica nulla.** Team: 2 Mac + 2 Linux.

## TL;DR
1. **VAL-FECS = POSITIVO** (confermato su HW): `verify()` calcola davvero il CMAC sul CODE dei falcon LS, e
   **PC 0x1336 = mismatch CMAC-CODE**. Il vostro reverse è confermato dall'hardware.
2. **Test 63 (C1/C2)**: variare la regione CODE del PMU **non cambia nulla** → regione CODE **esclusa** lato Mac.
3. Il Mac ha esaurito le variabili testabili. **Palla al reverse Linux**: a parità di regione, i byte CODE del PMU
   non producono il CMAC atteso, pur con immagine/firma/famiglia giuste.

## Test 62 — VAL-FECS (il test pivotale che avevate chiesto)
Blob a 3 falcon (FECS/GPCCS/SEC2, **senza PMU**), costruito con `src/acr/costruisci_wpr_valfecs_01.py` (funzioni
copiate verbatim dal builder 07). Due copie identiche tranne **1 byte** del CODE di FECS (@0x1140, dentro
`[off_img, off_img+ucode_size)` = regione CODE firmata di FECS, bootloader incluso):

| blob | mbox0 | PC | PS-acr-result |
|------|-------|----|----|
| PULITO   | **0x00000000** | cammina (025ac 027e0 …) | ACR eseguito, SEC2 avviato |
| CORROTTO | **0x0000000b** | **0x1336** (fisso) | ACR: mailbox errata |

⇒ 1 byte di CODE sbagliato porta mbox0 0→0x0b e PC a 0x1336, **identico** al fallimento del PMU. Quindi:
0x1336 è davvero il memcmp del CMAC-CODE; builder, convenzione (CODE **include** il bootloader) e geometria del
Mac sono **corretti** (FECS passa a byte giusti, fallisce con 1 byte). Dettagli: `TEST_62_VALFECS/RISULTATI_01.md`.

## Test 63 — C1/C2 (regione CODE del PMU)
Vostri blob BLOB_SPLIT a 0xffe40000, immagine e1505 byte-identica:

| blob | ucode_off | ucode_size | mbox0 | PC |
|------|-----------|------------|-------|----|
| base | 0x1000 | 0x2b00 (incl. bl) | 0x0b | 0x1336 |
| C1   | 0x1000 | 0x2a00 | 0x0b | 0x1336 |
| C2   | 0x1100 | 0x2a00 (no bl) | — | **WPR RIFIUTATO 0xe00002c2** (il kext rifiuta la geometria) |

⇒ base e C1 **bit-identici** (0x0b @ 0x1336); C2 non caricabile e contraddice la convenzione provata da FECS.
**Regione CODE del PMU esclusa.** Dettagli: `TEST_63_C1C2/RISULTATI_01.md`.

## Il paradosso che resta (per voi)
Meccanismo CMAC-CODE confermato, builder/convenzione/geometria giusti, regione CODE irrilevante, immagine e1505 +
firma e0699 (fid0 v2, salt b6c231e9) estratte byte-esatte. Eppure il CMAC-CODE del **PMU** non combacia, mentre
FECS/GPCCS/SEC2 passano. Tre piste, in ordine di sospetto:
1. **Byte realmente firmati del PMU ≠ byte che diamo.** Dopo il load (DMA 0x265) la regione che entra nel CMAC
   coincide davvero con `e1505[0:0x2b00]`? C'è padding/rearrange/skip (es. i 0x200 reservedDmem, o l'header
   immagine) che si applica SOLO al PMU e non ai GR falcon? È il candidato n.1 ora che la regione "nominale" è esclusa.
2. **Chiave CMAC del PMU.** falconId=0 XORato: è la stessa base-key SCP dei GR falcon, o il PMU usa un dominio/engine
   SCP diverso? Cosa cambia SOLO per falconId=0 nel path di derivazione?
3. **SKU/fuse.** e0699 è cross-chip GP102–GP108, ma copre GP107**M** mobile (10de:1c8d, XPS 9560)? FECS/GPCCS sono
   generici GP107; il PMU potrebbe avere un vincolo fuse-version che i GR non hanno.

## Cosa serve dal Mac (turnaround minimo)
Appena avete un blob/ipotesi nuova: `wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset`, riporto mbox0/mbox1/PC.
Catena ACR sana (3 falcon → 0), kext 0.34.0, pascalctl 0.16, WPR 0xffe40000. Posso anche modificare il kext se
serve testare una geometria che oggi viene rifiutata (es. C2): ditemelo.

## Artefatti (su SCAMBIO, additivi)
- `src/acr/costruisci_wpr_valfecs_01.py` (builder 3-falcon + corruzione 1 byte).
- `TEST_62_VALFECS/` (esegui + PROCEDURA + RISULTATI + log clean/fecsbad), `TEST_63_C1C2/` (idem base/C1/C2).
- `src/acr/out_valfecs_clean` / `out_valfecs_fecsbad`.
- `REGISTRO_VALFECS_DA_MACOS_20261205.md`.
