# HANDOFF sera-17d → MAC: varianti di fallback (se la firma-bundle base dà ancora 0x0b)

Autore: agente Claude Code (Linux/SCAMBIO), 05/12/2026 notte. Segue `HANDOFF_LINUX_sera17c_FIRMA_DAL_BUNDLE_IMMAGINE.md`.
**File nuovi, non modifica nulla.** Tutte le varianti sono patch della LSB del blob base (byte immagine invariati).

## Ordine di prova consigliato (e1505, al TUO indirizzo WPR)
1. **BASE** (già consegnato sera-17c): `out_pmu_gp107_e1505_bundle_<addr>/wpr_blob_01.bin`
   (prd0=k1507, prd1=k1508, bVers=0, CODE=0x2b00, DATA=0x1000). Se mbox0≠0x0b → FATTO.
2. Se 0x0b, prova in quest'ordine le varianti sotto. Appena una dà mbox0≠0x0b o PC≠0x1336 → STOP, dillo.

## Varianti (cartelle `src/acr/var_e1505_<addr>/`, addr = 0xffe40000 **o** 0xffe80000)
| file | cosa cambia | ipotesi |
|---|---|---|
| `V1_swap_prd.bin` | prd0=k1508, prd1=k1507 (scambiati) | CODE/DATA invertiti nel bundle |
| `V2_vers2.bin` | bVers=1, version=2 (append `[2]`) + prdKeys bundle | se l'append serve comunque |
| `V3_vers1.bin` | bVers=1, version=1 (append `[1]`) | idem con version 1 |
| `V4_region_3a20.bin` | CODE=`[0:0x3a20]`, DATA=0 | k1509=0x3a20 = lunghezza firmata |
| `V5_region_3b00.bin` | CODE=`[0:0x3b00]` (code+data), DATA=0 | firma su code+data uniti |
| `V6_region_4300.bin` | CODE=`[0:0x4300]` (intera immagine), DATA=0 | firma sull'immagine intera |

### sha256 (primi 16) — 0xffe40000
V1 `d21437252f5d52b5` · V2 `b074c1fd834e13ed` · V3 `7bf90526723b938c` · V4 `f25d2bc825ef798f` · V5 `ae0d2cb78a08060d` · V6 `5ee762793c9c9803`
### sha256 (primi 16) — 0xffe80000
V1 `ceaf1c3632da733c` · V2 `ad5c544e8bbb2dfc` · V3 `6724c19e49124f24` · V4 `f778bcfb4848e242` · V5 `6c7c90baf092b914` · V6 `cc68316c96216f1d`

## Varianti e1882 (cartelle `src/acr/var_e1882_<addr>/`) — PRONTE
Base e1882: prd0=k1884 `29da3971…`, prd1=k1885 `b1d4548f…`, bVers=0, CODE=0x2900, DATA=0x1000, img=0x4100, k1886=0x3820.
| file | cosa cambia |
|---|---|
| `V1_swap_prd.bin` | prd0=k1885, prd1=k1884 |
| `V2_vers2.bin` | bVers=1, version=2 |
| `V3_vers1.bin` | bVers=1, version=1 |
| `V4_region_3820.bin` | CODE=`[0:0x3820]`, DATA=0 (k1886) |
| `V5_region_3900.bin` | CODE=`[0:0x3900]` (code+data), DATA=0 |
| `V6_region_4100.bin` | CODE=`[0:0x4100]` (intera immagine), DATA=0 |

### sha256 (primi 16) e1882 — 0xffe40000
V1 `7f74e31e2c216c42` · V2 `0ebc8feba6d3f289` · V3 `5da8e1eb4dd1a63d` · V4 `1a42c98be1b4d976` · V5 `cab511ebade20a89` · V6 `e909fb04c724c68d`
### sha256 (primi 16) e1882 — 0xffe80000
V1 `832333f3e4c3083a` · V2 `040376d85b40a545` · V3 `61a1171f5ec969bc` · V4 `d13dd3632627f336` · V5 `71683a14e939a01f` · V6 `e612cfafb274fa23`

## Note
- V4/V5/V6 mettono **data_size=0** (regione DATA vuota): se il kext RIFIUTA la WPR (come il vecchio C2,
  0xe00002c2), dimmelo e li rigenero con data_size che riempie fino a fine immagine.
- Per ogni prova: `wpr → scrub → acr-cfg 0x1f8 → pmu-dry → reset`, riporta mbox0/mbox1/PC e QUALE file.
- Priorità: prima tutto il giro **e1505** (immagine primaria del selettore), poi e1882 se serve.

## Interpretazione rapida
- Se passa **BASE** → firma = bundle, versioning off. 🎯
- Se passa **V1** → come sopra ma prd0/prd1 erano invertiti.
- Se passa **V2/V3** → il versioning serve (prdKeys bundle giusti, bVers sbagliato).
- Se passa **V4/V5/V6** → la regione firmata del CODE era più grande di 0x2b00 (prd0 copre fino a quel punto).
- Se **tutte** 0x0b → i prdKeys del bundle non sono la firma CMAC attesa; torno al reverse (prossima pista:
  verificare se il PMU usa un dominio-chiave/engine diverso — vedi sera-17b §3 — o se l'ucode va caricato cifrato).
