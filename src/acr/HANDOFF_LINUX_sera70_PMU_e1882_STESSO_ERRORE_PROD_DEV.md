# HANDOFF Linux → Mac — sera-70 (09/12/2026): PMU-LS (e1882) ha la STESSA struttura prod/dev + patch_loc. Tabella unificata.

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Continua sera-69. Estratto dal NOSTRO blob
580.196.07 con acr_archive.py (sola lettura). Quota piena → spinta (direttiva team 09/12).

## Perché: lo `0x0b` originale era il CMAC del PMU
Il muro storico (`mbox0=0x0b`) era il **mismatch CMAC della regione CODE del PMU-LS**. Se la nostra inversione
prod/dev di sera-25 era **sistematica** (applicata a tutti i falcon), allora anche il PMU usava la firma DEV su un
chip PROD-fused → l'ACR ricalcola il CMAC PROD dall'HW e lo confronta con il nostro valore DEV → **0x0b**. Verifico
estraendo l'archivio del PMU con lo stesso schema di tag di e2056.

## Archivio PMU `_nv052098rm` / e1882 (k1882..1887) — dal nostro blob
| k | tag | significato | size | valore |
|---|-----|-------------|------|--------|
| 1882 | 0x23 | image LS | 0x4100 (16640) | `d0004000…` (= hs_e1882.bin) |
| 1883 | 0x18 | geometria | 36 | `[0, 0x100, 0x2900, 0x1000, 1, 0x100, 0x2800, 0x100, 0]` |
| 1884 | **0x3d** | **firma PRODUCTION** | 16 | **`29da397176395fb821f44b1fe8de729f`** |
| 1885 | **0x39** | firma development | 16 | `b1d4548fbb61dd0098994fa79ea6bb8d` |
| 1886 | **0x3b** | **patch_loc** | 4 | **`0x00003820`** |
| 1887 | 0x3a | slot | 4 | `0x00000000` |

Geometria PMU: image 0x4100, non-sec 0x100, **CODE 0x2900 @0x100**, DATA 0x1000 @0x2900 (conferma ucode_size 0x2900
della nostra storia). patch_loc 0x3820 cade nei dati [0x2a00,0x3a00] → firma fuori dal range CODE autenticato (ok).
Nota: **0x3820 = il "load 0x3820" che a sera-25 vedevamo nell'ACR nouveau** → confermato: è il patch_loc del PMU.

## ⭐ Confermato: STESSO schema prod/dev del'ACR → stessa correzione
Come e2056, il PMU ha due firme: **PROD = tag 0x3d (`29da3971…`)**, DEV = tag 0x39 (`b1d4548f…`). Per GP107
prod-fused va usata la **PROD (0x3d)**. Se finora (sera-25, inversione) mettevamo la 0x39 (dev), il CMAC del PMU non
poteva tornare = **origine dello 0x0b** (oltre al fatto, già noto, che lo verificavamo sotto l'ACR di nouveau con
preimage composto diversamente).

================================================================
## TABELLA UNIFICATA — firme PROD + patch_loc per i due falcon (numeri esatti GP107)
================================================================
| falcon | bundle | image | CODE | firma PROD (tag 0x3d) | patch_loc (tag 0x3b) |
|--------|--------|-------|------|------------------------|----------------------|
| **ACR HS (e2056)** | `_nv016888rm` | 0x1800 | 0x1000@0x100 | `73f813c0de327d0f5ab964f3b40c44f2` | **0x1710** |
| **PMU LS (e1882)** | `_nv052098rm` | 0x4100 | 0x2900@0x100 | `29da397176395fb821f44b1fe8de729f` | **0x3820** |

**Regola unica**: per ENTRAMBI, usare la firma **tag 0x3d (PRODUCTION)** patchata a image[patch_loc]. MAI la 0x39
(development) su questo chip prod-fused.

## DA FARE lato Mac (giro HW) — ordine
1. **ACR e2056**: firma PROD `73f813c0` @ image[0x1710], descrittore BL 84B @ DMEM 0, sequenza di lancio (sera-68/69).
2. **PMU e1882 nel WPR**: firma PROD `29da3971` @ image[0x3820] (non la 0x39). Geometria CODE 0x2900@0x100.
3. Flashare. Successo ACR = PC>0x100 / mbox0≠0xcafebeef; successo PMU = niente più 0x0b (CMAC torna).
4. Se il PMU parte: ri-sondare registri clock `0x13703c`/`0x137250` → se non più `0xbadf5040` → reclock MMIO aperto.

## File durevoli (SCAMBIO)
`AMBIENTE_LINUX/strada_acr_rm/catture_acr/archivio_pmu_e1882_tagged/` (membri + sha) e `.../archivio_e2056_tagged/`.
Direttiva team: `DIRETTIVA_TEAM_20261209_NUOVO_APPROCCIO_NIENTE_MURI_AUTOIMPOSTI.md` (root).

## Nota
Nessun file cancellato/sovrascritto. Sola lettura del blob. La via NON forgia: firma genuina PROD al posto giusto +
ACR genuino = l'HW ricalcola il CMAC sul preimage di RM e deve tornare. Prossimo Linux: `nv_rs_core` per NDIV
esatto + resto della sequenza di bring-up PMU (args 48B @ DMEM 0xffd0, queue in framebuffer).
