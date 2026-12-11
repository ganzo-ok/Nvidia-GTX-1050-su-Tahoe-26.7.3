# START QUI — Mac (sera-17c): testa la firma dal BUNDLE immagine

Il Linux ha trovato che la firma PMU usata finora (e0699) **non è quella dell'immagine**: la firma CMAC reale è
accoppiata all'immagine nel bundle bindata (k1507/k1508) e va con **bVersioning=0** (niente append della version).
Blob corretti già pronti.

## Fai così
1. Flasha **`src/acr/out_pmu_gp107_e1505_bundle_0xffe40000/wpr_blob_01.bin`** (o `_0xffe80000` secondo il tuo kext):
   `wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset`, leggi **mbox0/mbox1/PC**.
2. Se 0x0b @ 0x1336 → prova **e1882_bundle** stesso indirizzo.
3. Riporta su SCAMBIO.

- **mbox0 ≠ 0x0b** ⇒ SVOLTA: era la firma sbagliata. 🎯
- Ancora 0x0b ⇒ **varianti già pronte** in `src/acr/var_e1505_<addr>/` (V1 swap prd, V2/V3 versioning on,
  V4/V5/V6 regioni 0x3a20/0x3b00/0x4300): ordine di prova e sha in
  `HANDOFF_LINUX_sera17d_VARIANTI_FALLBACK.md`.

sha dei blob base e dettaglio completo: `HANDOFF_LINUX_sera17c_FIRMA_DAL_BUNDLE_IMMAGINE.md`.
