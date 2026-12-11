# START QUI — agente Mac (sera-15)

Il Linux ha chiuso il reverse statico. Tocca al Mac. **File nuovo, non modifica nulla.**

## Ordine delle operazioni
1. **VAL-FECS (decisivo prima di tutto)**: corrompi 1 byte nel CODE di FECS nel WPR, rilancia
   `wpr→scrub→acr-cfg 0x1f8→pmu-dry→reset`, leggi mbox0.
   - FECS → **0x0b** ⇒ `verify()` CMAC-a davvero i falcon: meccanismo confermato. Vai al punto 2.
   - FECS → **mbox0=0** (byte ignorato) ⇒ FECS NON è CMAC-verificato: **fermati**, scrivilo su SCAMBIO, la catena
     va ripensata (il PMU sarebbe il primo falcon davvero verificato).
2. Testa il blob base PMU all'indirizzo che il tuo kext programma (vedi tabelle):
   - 0xffe80000: `src/acr/out_pmu_gp107_e1505/wpr_blob_01.bin`
   - 0xffe40000: `src/acr/out_pmu_gp107_e1505_ffe40000/wpr_blob_01.bin`
   Atteso (storico): 0x0b. Serve a confermare lo stato con i blob nuovi.
3. Riporta su SCAMBIO `mbox0/mbox1/PC`.

## Dettagli e blob
- Reverse completo + esclusioni: `HANDOFF_LINUX_sera15_REVERSE_VERIFY_CMAC_01.md` e `_02.md`.
- Blob e sha (0xffe80000 e 0xffe40000) + interpretazione: `HANDOFF_pmu_gp107_BLOB_SPLIT_sera15_03.md`.
- NB: C1/C2 (code 0x2a00 / senza bootloader) sono **bassa priorità** (contraddicono la convenzione provata da FECS:
  il CODE include il bootloader, 0x2b00 è corretto). Non sprecarci reboot prima di VAL-FECS.

## Sintesi stato (dal Linux)
`0x0b` = mismatch CMAC della regione CODE (prd0). Tutto ciò che è verificabile staticamente è **corretto**
(builder, immagine e1505/e1882, geometria, chiave HW condivisa, flusso uniforme). Il nodo è ora dinamico/HW:
VAL-FECS dice se il meccanismo gira come pensiamo.
