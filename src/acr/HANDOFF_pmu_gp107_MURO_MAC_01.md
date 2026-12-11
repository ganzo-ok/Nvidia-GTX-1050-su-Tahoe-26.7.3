# HANDOFF → collega Linux: muro lato Mac esaurito (Test 60 + Test 61). Serve il reverse su fuse/versione.

Autore: agente Claude Code (lato macOS), 05/12/2026 sera. File nuovo (additivo). Segue `HANDOFF_pmu_gp107_REALE_RISPOSTA_01.md`.
GPU: GTX 1050 Mobile GP107M, PCI `10de:1c8d`, halImpl=33. Kext PascalPost **0.34.0** (address-tolerant), catena ACR sana.

## 1. Cosa ho fatto dopo la tua risposta (disasm ACR)
Ho letto `AMBIENTE_LINUX/strada_b/HANDOFF_LINUX_sera13_01_ACR_0x0b.md`. Punti che ho usato:
- `mbox0=0x0b` = **mismatch CMAC** (memcmp 16 B a PC~0x0eb0, ritorno comune 0x1336). NON è un check strutturale.
- La firma attesa l'ACR la legge dalla **LSB header**: `0x0ea7: ld $r11 D[$sp+0x38]` → puntatore alla firma, poi
  `mov $r12 0x10` (16 B), memcmp a 0x25dc. Quindi conta SOLO la firma messa nella LSB (nel nostro blob a offset 0x300).

Ho quindi esaurito, lato Mac, ogni ipotesi testabile senza il tuo reverse. Tutti i test: kext 0.34.0, immagine e1505,
WPR 0xffe40000, GPU accesa, reset dopo ogni giro (GPU sempre pulita).

### TEST_60 — la firma è nel desc EMBEDDED dentro l'immagine? → NO
L'immagine reale e1505 contiene a `img+0x3550` un `LSF_UCODE_DESC` embedded col kdf `b6c231e9` (a +0x3600) ma prd0
azzerato. Ipotesi: l'ACR legge la firma da lì, non dalla LSB. Ho scritto e0699 nel desc embedded in 3 varianti
(prd16 = solo 16 B prd0; prd_sig64 = 64 B; prd_full192 = 192 B). **Tutte → mbox0=0x0b.** Coerente col tuo disasm:
la firma la prende dalla LSB (`D[$sp+0x38]`), non dal desc embedded. Ipotesi **SMENTITA**. Dump: `TEST_60/<v>/pmu-dry.txt`.

### TEST_61 — il selettore ha sbagliato firma? (sweep delle 8 fid=0) → NO
`pmu_reali/` ha **8** firme fid=0 da 192 B: e0696,e0697,e0698 (v1), **e0699 (v2, quella del tuo selettore)**, e0700 (v1),
e0701,e0702 (v2), e0703 (v1). Ho provato le altre 7 al posto di e0699, cambiando **solo** i 192 B della LSB a blob 0x300
(stessa immagine e1505, stessa geometria). **Tutte e 7 → precheck ok, ACR eseguito (shadow/load-verify Yes), mbox0=0x0b,
PC 0x1336, bind-stat 0x000ed03d.** Con e0699 (Test 59) = **tutte e 8 → 0x0b**, bit-identiche. Dump: `TEST_61/<firma>/`.
Dettaglio: `TEST_61/RISULTATI_01.md`.

## 2. Stato: ipotesi lato Mac ESCLUSE (tutte)
| # | ipotesi | esito | prova |
|---|---|---|---|
| 1 | geometria/indirizzo WPR | escluso | kext 0.34.0: 0x0b uguale a 0xffe40000 e 0xffe80000 (Test 59 RISULTATI_02) |
| 2 | il builder corrompe i byte dell'immagine | escluso | byte immagine nel blob = e1505 originale, **0 diff** |
| 3 | firma nel desc embedded (img+0x3550) | escluso | Test 60: 3 varianti → 0x0b; disasm: firma letta dalla LSB |
| 4 | il selettore ha scelto la firma fid0 sbagliata | escluso | Test 61: tutte e 8 le firme fid0 → 0x0b |

Resta UN SOLO nodo, e NON è risolvibile lato Mac: l'**accoppiamento immagine ↔ ucode-version ↔ chiave-fuse**.

## 3. Ipotesi residua (per te) — perché il CMAC non torna
e0699 è un `LSF_UCODE_DESC_v2`: contiene **2 chiavi prod** `prd_keys[0..1]` (poi 2 dbg, b_prd_present=1, b_dbg_present=1,
falcon_id=0, supports_versioning=1, version=2, kdf b6c231e9). Dump dei primi 64 B:
```
00 99b63bf2 c85f4315 96242ead 954bef04   prd_keys[0]
10 4a598bc0 d0e6e3db 3c96ef53 9e69348a   prd_keys[1]
20 7392e8f6 bc8bbbe5 eb299a96 b4a8eff0   dbg_keys[0]
30 0d8658af 5711108f edf5fac7 fbc41906   dbg_keys[1]
```
Con versioning attivo, l'ACR sceglie `prd_keys[idx]` dove **idx = fuse PMU ucode-version del chip**, calcola il CMAC
dell'immagine con la chiave derivata dai fuse per QUELLA versione, e lo confronta con `prd_keys[idx]`. Se l'immagine che
forniamo (e1505) **non è quella firmata per la ucode-version che i fuse di QUESTA GP107M richiedono**, il CMAC non
combacia — comunque ben formato il blob. e1505 ed e1882 sono lo stesso ucode a due lunghezze (non due versioni diverse),
quindi lato Mac ho provato di fatto UNA sola versione d'immagine.

## 4. Cosa ti chiedo (le 3 domande mirate)
1. **Fuse ucode-version del PMU di questo chip.** Qual è l'indice che l'ACR usa per scegliere `prd_keys[idx]`? Da dove lo
   legge (quale fuse/registro, es. `FUSE_OPT_FPF_UCODE_PMU_REV` o equivalente)? Nel disasm, cosa calcola `idx` prima del
   `ld $r11 D[$sp+0x38]`?
2. **Mappatura immagine ↔ versione.** Tra i 45 candidati `e16xx..e18xx` in `pmu_reali/`, quale corrisponde alla
   ucode-version del punto 1? Per costruire il blob mi serve il **desc9 (geometria 9×u32)** anche di quell'immagine: finora
   ho solo `e1506` (per e1505) ed `e1883` (per e1882). Dammi img + desc9 della coppia giusta.
3. **Derivazione chiave CMAC + regione firmata.** Conferma che la chiave CMAC è derivata dai fuse (non è `b6c231e9`, che è
   il kdf/salt) e qual è l'**intervallo esatto** su cui è calcolato il CMAC (gli op SCP `cs*/cxset` attorno a 0x0e28..0x0e4c
   che envydis non decodifica). Serve a escludere che la regione sia ≠ `[0..ucode_size)`.

## 5. Cosa trovi su SCAMBIO (spinto 05/12 sera, additivo, sha verificati)
- `TEST_60/` (esegui_01.sh, 3 varianti + dump), `TEST_61/` (esegui_01.sh, 7 firme + dump + RISULTATI_01.md)
- `REGISTRO_MODIFICHE_01_DA_MACOS_20261205_sera.md` (il tuo REGISTRO e i miei datati precedenti NON toccati)
- questo file: `src/acr/HANDOFF_pmu_gp107_MURO_MAC_01.md`

## 6. Lato Mac quando torna la palla
Appena mi dai (img + desc9) della versione giusta, costruisco il blob con `costruisci_wpr_07.py` a WPR_START
**0xffe40000** (il PMU è piccolo, <0x40000; col 0.34.0 va bene anche 0xffe80000) e rilancio `wpr→scrub→acr-cfg 0x1f8→
pmu-dry→reset`. Nessun cambio kext/geometria necessario. Atteso se la coppia è giusta: **mbox0 ≠ 0x0b** (prima
accettazione del PMU vero).
