# HANDOFF sera-17e → MAC/Linux: conferma statica del bundle (geometria reale + regioni firmate)

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte. Segue
`HANDOFF_LINUX_sera17c_FIRMA_DAL_BUNDLE_IMMAGINE.md` e `..._sera17d_VARIANTI_FALLBACK.md`.
**File nuovo, non modifica nulla.**

## 0. In una riga
Ho decodificato il **contenuto reale** delle 5 entry dell'archivio immagine di e1505 (dai loro descrittori
BINDATA_STORAGE). Risultato: la geometria del blob **base** (CODE=0x2b00, DATA=0x1000) è **quella vera**, e i due
16 B del bundle sono i due CMAC. ⇒ **base** e **V1 (swap prd)** sono gli unici due candidati seri; le varianti
regione (V4/V5/V6) scendono a bassa priorità.

## 1. Perché il reverse del "consumatore WPR-builder" si è fermato (e non vale budget)
- Catena nel blob: `consumatore → selettore immagine _nv005946rm (0xc9a640) → getter _nv016890rm (0xc9a640+) → archivio @rodata 0x25ef0`.
- Il getter (12 B) è chiamato SOLO da dentro il selettore (0xc9ab25, 0xc9b119).
- Il selettore `_nv005946rm` **non ha alcun riferimento statico**: 0 reloc che lo puntano (né per simbolo né
  section-relative), 0 CALL/JMP rel32 che vi atterrano in tutto `.text`. È raggiunto solo via dispatch HAL
  calcolato (`__nvoc` arch table) → non tracciabile staticamente senza un reverse enorme del dispatcher. **Stop lì.**
- In alternativa ho letto direttamente il **contenuto** delle entry: dà la stessa informazione che darebbe il
  consumatore (regioni + firme), a costo minimo.

## 2. Contenuto decodificato dell'archivio e1505 (@rodata 0x25ef0)
| entry | k | storage | actual | flags | contenuto |
|---|---|---|---|---|---|
| +0x10 img | 1505 | .rodata:0x32a50 | 0x4300 | 0xb (DEFLATE) | immagine 17152 B |
| +0x20 geom | 1506 | .rodata:0x32a68 | 0x24 | 0xb (DEFLATE) | 36 B geometria (sotto) |
| +0x30 sig0 | 1507 | .rodata:0x32a80 | 0x10 | 0xa (raw) | `13b7d64f5d6ce06c52eaf238d2eae578` |
| +0x40 sig1 | 1508 | .rodata:0x32a98 | 0x10 | 0xa (raw) | `86557b6073a8131e46e88a26171ae54d` |
| +0x50 size | 1509 | .rodata:0x32ab0 | 0x04 | 0xa (raw) | `203a0000` = **0x3a20** |

### Geometria k1506 (36 B) decompressa — u32 LE
`[0x0, 0x100, 0x2b00, 0x1000, 0x1, 0x100, 0x2a00, 0x100, 0x0]`
- **CODE = 0x2b00**, **DATA = 0x1000** → **identiche al blob base**. (0x2a00 = probabile app/secure-code = CODE−0x100.)
- ⇒ le regioni che firmiamo nel base sono quelle dichiarate dall'immagine stessa. **Conferma statica.**

### k1509 = 0x3a20 — NON è la lunghezza firmata
0x3a20 ≠ CODE(0x2b00), ≠ DATA(0x1000), ≠ CODE+DATA(0x3b00). Non è una regione. Verosimilmente un
offset/boundary interno. ⇒ **la variante "regione 0x3a20" (V4) non ha base**: declassata.

## 3. Interpretazione firme (coerente col verify() di sera-15)
`verify()` fa **doppio AES-CMAC**: prd0 sulla regione CODE, prd1 sulla regione DATA. Il bundle contiene
**esattamente 2** firme da 16 B, adiacenti alla geometria → sono **prd0 (CODE) e prd1 (DATA)** per il fuse di
produzione. (Le firme debug/altra-versione stanno altrove — da lì veniva e0699, che infatti non combacia.)
Residuo: l'unico dubbio è **quale dei due è CODE e quale DATA** (ordine).

## 4. Ordine di prova AGGIORNATO (Mac) — e1505, al tuo indirizzo WPR
1. **BASE** `out_pmu_gp107_e1505_bundle_<addr>/wpr_blob_01.bin` (prd0=k1507 su CODE 0x2b00, prd1=k1508 su DATA 0x1000, bVers=0).
2. **V1_swap_prd** (prd0=k1508, prd1=k1507) — se CODE/DATA erano invertiti.
3. Solo se 1 e 2 danno ancora 0x0b: **V2/V3** (versioning on con prdKeys bundle).
4. **V4/V5/V6** (regione) → **bassa priorità** (la geometria dice 0x2b00/0x1000; 0x3a20 non è una regione).
Appena mbox0 ≠ 0x0b o PC ≠ 0x1336 → STOP, riporta mbox0/mbox1/PC e QUALE file.
sha e dettaglio varianti: `HANDOFF_LINUX_sera17d_VARIANTI_FALLBACK.md`.

## 5. Se base+V1+V2+V3 falliscono tutti
Allora i 16 B del bundle non sono i CMAC attesi dal fuse di questa scheda, e il nodo torna alla
**chiave/dominio** (sera-17b): il PMU potrebbe essere firmato in un dominio-chiave diverso dallo SCP del SEC2,
oppure l'ucode va caricato cifrato. In quel caso il prossimo passo NON è su Linux-statico ma un reverse del
dispatcher `__nvoc` (costoso) o un test HW mirato sul key-index.

## 6. Artefatti Linux (scratchpad, rigenerabili)
`arch_hdr.py` (header archivio), `find_consumer.py`/`find_sel_callers.py`/`find_vtable.py`/`scan_call.py`
(prova dell'assenza di riferimenti statici al selettore), `decode_entries.py` (decodifica contenuto 5 entry).

---
**TL;DR**: decodificato il bundle → **CODE=0x2b00/DATA=0x1000 confermate** = regioni del blob base; i 2×16 B
sono prd0/prd1; 0x3a20 non è una regione. Prova **base poi V1**; region-variants in coda. Il reverse del
consumatore è bloccato dal dispatch HAL (non vale budget).
