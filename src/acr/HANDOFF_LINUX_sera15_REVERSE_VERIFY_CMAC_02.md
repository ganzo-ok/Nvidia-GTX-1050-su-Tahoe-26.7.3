# HANDOFF LINUX sera-15 (parte 2) — pairing immagine↔firma e ESCLUSIONI definitive

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte. Segue
`HANDOFF_LINUX_sera15_REVERSE_VERIFY_CMAC_01.md`. **File nuovo, non modifica nulla.**
Scopo: dopo il reverse di `verify()` (parte 1), ho inseguito l'accoppiamento immagine↔firma del PMU e ho
**escluso staticamente** tutte le cause "banali". Qui lo stato preciso perché nessuno rifaccia il lavoro.

## 1. Accoppiamento immagine↔firma — cosa ho trovato
- I due selettori sono funzioni **HAL chiamate indirettamente**: NESSUN reloc (né .text né dati) punta a
  `_nv006034rm`/`_nv005946rm`. Quindi il "WPR builder" che le consuma non si trova via xref statico diretto.
- Mappa COMPLETA GP107 (emulatore esteso a finestra intera, `scratchpad/pair_img_sig.py`):
  - SIG selector: **slot 0x378 ← `_nv052130rm` = k699 = e0699** (confermato; PMU).
  - IMG selector: gli UNICI slot con archivio-immagine PMU reale sono **0x1f0 ← `_nv016890rm` (e1505)** e
    **0x2b0 ← `_nv016888rm` (e1882)**. Gli altri slot sono thunk o immagini di altri engine.
- **Ipotesi "slot parallelo" (img = sig−0x138 = 0x240) REFUTATA**: 0x240 è un thunk, non un getter immagine.
  Le due tabelle (immagini 0x100–0x370, firme 0x238–0x420) sono oggetti diversi con layout diverso.
→ Le immagini PMU di GP107 restano **e1505 ed e1882** (come sera-13), già provate dal Mac.

## 2. e1505 vs e1882: due VARIANTI DI TAGLIA dello stesso ucode (non "immagine + 0x200")
Primo byte diverso a **0x43**: e1505=`2b 00`, e1882=`29 00` → è l'**immediato nel bootloader che codifica
`ucode_size`** (0x2b00 vs 0x2900). Quindi sono due build dello stesso PMU a lunghezze diverse, con byte di CODE
diversi: NON possono combaciare con la stessa prd0. NVIDIA ne ha firmata **una sola** (o nessuna delle due è quella).

## 3. ESCLUSIONI definitive (verificate, NON ripetere)
| # | ipotesi | esito | come l'ho escluso |
|---|---|---|---|
| 1 | builder corrompe i byte | ESCLUSO | `blob[0x1000:0x3b00] == e1505[0:0x2b00]` (parte 1 §5) |
| 2 | estrazione/decompressione corrotta | ESCLUSO | ri-decompresso raw-DEFLATE k1505/k1882 dal blob → **identici** ai file (sha `8e5a8fcc…`, `b03fcb30…`) |
| 3 | immagine di famiglia sbagliata | ESCLUSO | kdfSalt embedded in e1505 **e** e1882 = `b6c231e9 03b277d7 0e32a069 8f4e8062` = **identico a e0699** |
| 4 | firma fid0 sbagliata | ESCLUSO | Mac Test 61: tutte e 8 → 0x0b; selettore dà deterministicamente k699 |
| 5 | meccanismo/convenzione/versione-append | ESCLUSO | FECS/GPCCS (desc identico: ver=2, depCnt=0, bl incluso) **passano** |
| 6 | slot immagine sbagliato | ESCLUSO | mappa completa: solo 0x1f0/0x2b0 sono PMU |
| 7 | percorso "patch/app" (magic in coda) | ESCLUSO | i magic `ed300700/ee703000/ce300300` NON sono in coda alla regione CODE (sono sparsi a 0xc19/0xc26/0xc33 nel codice) → path semplice contiguo |
| 8 | chiave per-fuse/SKU | IMPROBABILE | e0699 condivisa GP102–GP108 → chiave per-falcon fissa |

**Risultato netto**: con byte immagine CORRETTI (e1505 o e1882) + version=2 + falcon_id=0, il CMAC CODE (prd0)
**non combacia**, e il meccanismo è provato corretto da FECS. Tutte le cause staticamente verificabili sono escluse.

## 4. FRONTIERA RESIDUA (cosa resta davvero, non più statico-banale)
- **F1 — percorso di LOAD lato SEC2 (non solo verify())**: l'ACR, PRIMA di `verify()`, copia/trasforma l'ucode LS
  dal WPR nella DMEM di SEC2 (funzione `0x265` = DMA, e il codice che imposta `$r2`/base, la coda a `[$sp+0x54]`,
  `[$r2+0xcc]`). Se in quel percorso c'è una trasformazione (allineamento, reservedDmem 0x200, scpram, un header
  prepeso) la regione realmente CMAC-ata differisce dai byte grezzi dell'immagine. **Prossimo reverse**: il
  chiamante di `verify()` a monte di 0x940 (chi riempie il DESC in DMEM e da dove legge l'ucode) + capire
  `[$sp+0x54]` e `[$r2+0xcc]` (bl_code_size) nel loop 0xcff..0xdc4.
- **F2 — chiave HW/versione sul chip**: non eliminabile staticamente (chiave = segreto SCP). Resta possibile che
  GP107**M** (mobile, 10de:1c8d) abbia una fuse PMU-ucode-version ≠ 2, per cui servirebbe la firma v1 PMU
  (e0698/e0700/e0703?) invece di e0699. Il selettore però usa halImpl=33 per entrambe (desktop/mobile) → stessa v2.

## 5. Esperimenti utili lato Mac (per separare F1 da F2)
- **VAL-FECS (validazione catena)**: corrompere 1 byte del CODE di FECS nel WPR e rilanciare. Atteso: FECS → 0x0b
  (status interno 2). Se succede, conferma che `verify()` CMAC-a davvero il CODE e che la nostra catena è quella:
  allora il problema PMU è solo input→region (F1), non il meccanismo.
- **VAL-DMEM**: se possibile, dopo `pmu-dry` leggere la DMEM di SEC2 attorno a 0xc00/0xf00 (CMAC calcolato) e 0x300
  (firma) per vedere i 16B calcolati vs attesi — distingue "bytes diversi" (F1) da "chiave diversa" (F2: CMAC
  plausibile ma != su TUTTI i 16B in modo pseudocasuale).
- NON serve riprovare altre immagini: sono esaurite (solo e1505/e1882).

## 6. Per il prossimo agente Linux (priorità)
1. **F1**: reversare il chiamante di `verify()` (sopra 0x940) e `0x265` per capire da DOVE e COME l'ucode arriva in
   DMEM e quale regione finisce nel CMAC (header prepeso? skip reservedDmem 0x200? allineamento?). È il candidato
   più probabile ora che gli input sono provati corretti.
2. In parallelo, cercare il vero WPR-builder di RM (dato che i selettori sono HAL indiretti: partire dal costruttore
   nvoc che registra gli HAL per halImpl=33, o dalle stringhe/ID engine, per trovare chi legge le tabelle immagine+firma).

## 7. Artefatti
- `scratchpad/pair_img_sig.py` (emulatore esteso 2 selettori), `enum_archives.py`, `reextract.py`, `find_callers.py`.
  (scratchpad non persistente: logica documentata qui; TBL bindata=0x29d38, k1505 entry@rodata+0x32a50 comp raw-deflate.)
- parte 1: `HANDOFF_LINUX_sera15_REVERSE_VERIFY_CMAC_01.md` (algoritmo verify completo).

## 8. F1 REVERSATO (aggiornamento) — load path e chiave
- **DMA `0x265` = copia pura WPR→DMEM** (blocchi 0x100, configura solo `$xtargets`/ctx_dma da un contesto in
  `[$sp+0x20]`, legge base/size da `D[$r0+0x8]`/`D[$r0+0xc]`). **Nessuna trasformazione dei byte** dell'ucode →
  la regione CMAC-ata è ESATTAMENTE `e1505[0:0x2b00]`. **F1 (trasformazione immagine) CHIUSO: non c'è.**
- **kdfSalt (DESC+0xb0) NON è letto da nessuna parte nell'ACR** (`grep +0xb0] = 0 hit`). Quindi la chiave CMAC
  **non dipende** da salt/version/fuse: è un **segreto HW della SCP** (slot fisso), uguale per tutti i falcon LS.
  Il `falcon_id` entra solo come `version XOR falcon_id` nel blocco finale (PMU: 2 XOR 0 = 2; FECS: 2 XOR 2 = 0).
  → **F2 (chiave per-fuse/versione) di fatto ESCLUSO**: se FECS passa, la chiave vale anche per il PMU.

## 9. PARADOSSO e test pivotale
Tutto è provato corretto (immagine, regione, chiave condivisa, version, falcon_id) e il meccanismo è provato da FECS,
eppure il CMAC CODE del PMU fallisce. L'unica assunzione non ancora verificata direttamente è **che FECS passi
DAVVERO attraverso `verify()`/CMAC** (e non per un percorso che salta la verifica).
→ **TEST PIVOTALE (Mac): VAL-FECS** — corrompere 1 byte del CODE di FECS nel WPR e rilanciare.
  - FECS → **0x0b** ⇒ `verify()` CMAC-a davvero FECS: meccanismo confermato; allora il problema PMU è
    nell'ultimissimo dettaglio del triple (probabile: lo **split regione1/regione2**, cioè `ucode_size`/`data_size`
    presi dal desc9 e1506 — unica cosa con libertà interpretativa; provare region1=code **senza** bl o varianti).
  - FECS → **mbox0=0 lo stesso** (byte corrotto ignorato) ⇒ FECS NON è CMAC-verificato in questa catena: il PMU è
    il PRIMO falcon davvero verificato; serve ripensare da capo (forse l'ACR gira in una modalità che verifica solo
    certi falcon, o il WPR va marcato diversamente per il PMU).

## 10. Prossimo Linux (dopo VAL-FECS)
Se VAL-FECS dà 0x0b: rivedere l'interpretazione del **desc9 e1506** `[0,0x100,0x2b00,0x1000,1,0x100,0x2a00,0x100,0]`
e provare split alternativi nel builder (region1 = `[0x100:0x2b00]` app-code? region1=`0x2a00`? data a offset diverso?),
poi dare 2-3 blob al Mac. Se VAL-FECS dà 0: reversare il chiamante del dispatcher (sopra PC 0x940) per capire quali
falcon l'ACR verifica e con quali flag del wpr_header.

---
**In una riga**: F1 chiuso (DMA pura, nessuna trasformazione) e F2 di fatto escluso (chiave HW condivisa, salt/fuse
non letti). Tutto è corretto ma il CMAC fallisce → test pivotale **VAL-FECS** lato Mac per sapere se FECS è davvero
CMAC-verificato; da lì si decide se ritoccare lo split regione (desc9) o ripensare la catena.

## 11. Chiamante del dispatcher reversato (0x81d→0x940) — flusso UNIFORME, niente di PMU-specifico
Funzione ACR @0x81d: costruisce la map dai wpr_header (stride 0x18), poi **loop per-falcon** (per ogni header con
`lsbOffset≠0` e `status≠0`): carica la LSB (`lcall 0x3ed`), poi **DMA della regione CODE** `[ucode_off(+0xc0),
ucode_size(+0xc4)]` (0x909) e **della DATA** `[ucode_off+ucode_size, data_size(+0xc8)]` (0x913) in DMEM, poi `0x35a`
(usa falconId + +0xd4/+0xd8) e **dispatcher 0x940 → verify()**. **Identico per tutti i falcon, PMU incluso: nessun
ramo/flag speciale.** `0x0b` nasce SOLO in verify() (0xeb4). → l'ACR non tratta il PMU diversamente; il fallimento è
nel contenuto (immagine/firma) o HW. Reverse statico di verify() + chiamante **esaurito**.

## 12. Convenzione CODE confermata da FECS (che passa)
FECS nel blob: `ucode_size=0x5b00 = bl(0x100)+app_code(0x5a00)`; `fecs_inst.bin`=22879B (0x595f) → paddato a 0x5a00.
Quindi la regione CODE firmata **include il bootloader**. Il PMU ha la stessa forma (`0x2b00=0x100+0x2a00`): **CODE a
0x2b00 è corretto**, e le varianti C1/C2 (0x2a00 / senza bl) contraddicono la convenzione → bassa priorità.
