# HANDOFF LINUX sera-15 → Mac + prossimo agente — REVERSE COMPLETO di verify() / CMAC

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte.
Risponde a `HANDOFF_pmu_gp107_MURO_MAC_01.md`, `PIANO_pmu_cmac_prossima_iterazione_01.md`,
`ANALISI_disasm_verify_cmac_01.md`. **File nuovo, non modifica nulla.**
Base: disasm `AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm` + dump di `e0699` e del blob `out_pmu_gp107_e1505`.

---

## 0. TL;DR (le risposte)
1. **La verifica è DOPPIA e obbligatoria** (confermo il Mac): verify#1 su prd0=CODE, verify#2 su prd1=DATA.
   `0x0b` = mismatch del **PRIMO** CMAC (CODE, prd0). verify#2 non viene nemmeno raggiunta.
2. **Il builder NON corrompe niente** (H1 = FALSO). Ho verificato il blob: e0699 è a 0x300, geometria
   `ucode_off=0x1000 / ucode_size=0x2b00 / data_size=0x1000`, e la **regione CODE `blob[0x1000:0x3b00]`
   è byte-identica a `e1505[0:0x2b00]`**. Nessun byte firmato è toccato dal builder.
3. **La chiave CMAC NON dipende dai fuse del chip** (H2 = quasi certamente FALSO). Prova logica: sera-13 ha
   stabilito che **e0699 è condivisa da TUTTA la famiglia GP102–GP108**. Una chiave derivata dai fuse/SKU del
   singolo chip non potrebbe MAI far combaciare un'unica firma su 7 chip diversi. Quindi la chiave è un
   **segreto HW per-falcon (PMU), fisso**, non per-fuse. → La domanda "fuse ucode-version / prd_keys[idx]"
   **decade** (come intuito dal Mac): prd0/prd1 non sono due versioni, sono le firme di due regioni.
4. **Il CMAC non copre solo l'immagine**: dopo i byte della regione, l'HS accoda un blocco da 16B =
   `[version(u32), 0,0,0]` (e, se ci fosse, la depMap). In e0699 `depMapCount=0`, quindi il blocco accodato è
   esattamente `[2,0,0,0]`. Inoltre **il falcon_id è XORato nella finalizzazione** del CMAC.

**Conseguenza operativa**: input/geometria/firma "ovvi" sono TUTTI giusti e verificati. Dato che FECS/GPCCS/SEC2
passano con lo STESSO algoritmo, il problema è specifico della **tripla (immagine, confine-regione, firma) del PMU**:
o l'immagine CODE non è quella che e0699 firma, o il **confine** della regione CODE non è 0x2b00. Vedi §5 esperimenti.

---

## 1. Mappa funzioni (PC = base 0; il file .plain.asm ha base 0)
- `0x940..0x9d6` **dispatcher** verify (jump-table falcon_id, prod/debug, le 2 chiamate a verify()).
- `0xb95..0xedf` **verify()** (prologo `add $sp -0x24; mpush $r8`, epilogo `mpopaddret $r8 0x24`).
- `0xb54..0xb93` **cmac_block(buf=$r11, len=$r12)**: itera i a passi di 0x10, op SCP `xdst/xdld`+`cs*`, accumula CMAC.
- `0x265` DMA-da-WPR verso DMEM (riempie buffer 0xc00/0xd00/0xe00 a blocchi ≤0x100).
- `0x25b0` ultimo-blocco/finalize CMAC · `0x25c8` memset · `0x25dc` memcmp 16B.

## 2. Dispatcher (0x940..0x9d6) — DUE verify, entrambe PROD (sec2-debug=0)
```
0x940 $r1 = D[$r3]            ; falcon_id (0=PMU…7=SEC2); jump-table 0x945..0x965 = validazione id∈{0..8}
0x96a $r9 = D[$r7] (byte)     ; prod/debug: ==0 → firma a $r2+0x00 (prd) ; !=0 → $r2+0x20 (dbg)
0x988 $r12 = D[$r2+0xc4]      ; size1  (= ucode_size)
0x98b $r13 = D[$r2+0xc0]      ; base   (= ucode_off)
0x985 [$sp] = 1              ; flag "prima regione"
0x992 call verify()          ; VERIFY#1: sig=prd0($r2+0x00), regione [base, base+size1) = CODE
0x998 if ret==0 → continua ; else store err 2, esci
0x9b2 $r10 = $r2+0x10        ; prd1
0x9b5 $r9  = D[$r2+0xc0]      ; base
0x9b8 $r13 = D[$r2+0xc4]      ; size1
0x9c0 $r12 = D[$r2+0xc8]      ; size2 (= data_size)
0x9c3 $r13 = base + size1     ; inizio regione 2
0x9bd [$sp] = 0              ; flag "seconda regione"
0x9ca call verify()          ; VERIFY#2: sig=prd1($r2+0x10), regione [base+size1, +size2) = DATA
0x9d0 if ret==0 → ok ; else store err 3
```
`$r2` = base del **LSB header** = inizio della firma (LSF_UCODE_DESC_V2). I campi geometria stanno SUBITO DOPO i
192B della firma: `+0xc0 ucode_off`, `+0xc4 ucode_size`, `+0xc8 data_size`, `+0xcc bl_code_size`, …

## 3. verify() (0xb95..0xedf) — cosa entra DAVVERO nel CMAC
Argomenti: `$r10`=punt. firma, `$r11`=falcon_id, `$r12`=size, `$r13`=base, `$r14`=DESC, `[$sp]`=flag.
Salvataggi (le celle poi usate): `[$sp+0x38]`=punt.firma (→ memcmp 0xea7), `[$sp+0x34]`=falcon_id,
`[$sp+0x30]`=base, `[$sp+0x2c]`=DESC.
1. `0xbad..0xbc0` azzera i buffer CMAC a DMEM `0xf00` e `0xf10` (16B).
2. `0xbc3..0xc5f` legge gli ULTIMI 0x100 byte della regione a `0xe00` e cerca 3 magic
   (`0xed300700,0xee703000,0xce300300`) → è un descrittore "app/patch" opzionale in coda all'immagine; se i
   magic non ci sono (caso PMU semplice) imposta nessuna tabella-patch (`[$sp+0x44]=0`). **NON toccare la coda
   dell'immagine**: alterarla attiverebbe/falserebbe questa logica.
3. `0xc62..0xdd3` **loop principale**: DMA della regione dal WPR (via 0x265, sorgente = base+offset) in blocchi
   ≤0x100 nel buffer DMEM 0xc00, poi `cmac_block` sul blocco. (La tabella-patch a `[$sp+0x4c]` definisce
   sotto-intervalli in cui sostituire i byte con un buffer secondario `0xf10` — la "firma-buco". Inattiva per il PMU.)
4. `0xdd7..0xe41` **finalizzazione versioning**: se `D[DESC+0x4c]` (bSupportsVersioning) ≠0, costruisce a 0xc00 un
   blocco = `version (D[DESC+0x50])` seguito dalla **depMap** (`D[DESC+0x54]` elementi da 8B presi da `DESC+0x58`),
   allineato a 16B, e fa `cmac_block` su di esso. **Con depMapCount=0 ⇒ accoda ESATTAMENTE un blocco `[version,0,0,0]`.**
5. `0xe42` `lcall 0x25b0` ultimo blocco; `0xe5c` **`xor $r9, falcon_id`** (il falcon_id entra nella finalizzazione!);
   `0xe61..0xea4` op SCP finali → CMAC a `0xf00`; `0xe6c` legge il byte prod/debug a **DMEM 0x301** (prod→`cs 0xc002`,
   dbg→`0xc052`). `0xea7` `$r11=[$sp+0x38]` (firma attesa) → `0xeb0 memcmp(0xf00, firma, 16)` →
   `0xeb4 $r9=0x0b` → `0xeb6` se mismatch ritorna **0x0b**.

**Formula del CMAC (prod):**
`CMAC = AES-CMAC_{segreto-SCP-PMU}( byte_regione ‖ [version_u32, 0,0,0] )`, con `falcon_id` XORato in finalizzazione,
confronto con `prd0` (regione CODE) e poi `prd1` (regione DATA).

## 4. e0699 = LSF_UCODE_DESC_V2 (192B = 0xc0) — dump verificato
| off | campo | valore |
|---|---|---|
| 0x00 | prdKeys[0] (firma CODE) | `f23bb699 15435fc8 ad2e2496 04ef4b95` |
| 0x10 | prdKeys[1] (firma DATA) | `c08b594a dbe3e6d0 53ef963c 8a34699e` |
| 0x20 | dbgKeys[0] | 7392e8f6… |
| 0x30 | dbgKeys[1] | af58860d… |
| 0x40 | bPrdPresent | **1** |
| 0x44 | bDbgPresent | **1** |
| 0x48 | falconId | **0** ✓ (PMU) |
| 0x4c | bSupportsVersioning | **1** |
| 0x50 | version | **2** |
| 0x54 | depMapCount | **0** |
| 0x58..0xb0 | depMap[88] | tutti 0 (non usata) |
| 0xb0 | kdfSalt[16] | `e931c2b6 d777b203 69a0320e 62804e8f` (= "b6c231e9…") |

→ Gli offset letti dal codice (`+0x4c,+0x50,+0x54,+0x58`) combaciano ESATTAMENTE con questa struct: conferma che
`$r2` punta all'inizio della firma e che il layout è LSF_UCODE_DESC_V2.

## 5. Blob prodotto (`out_pmu_gp107_e1505/wpr_blob_01.bin`, 179456B) — verificato
- wpr_header: PMU(0)@LSB 0x300, FECS(2)@0x5400, GPCCS(3)@0xc700, SEC2(7)@0x10d00. PMU: owner=7, lazy=1, ver=2, status=COPY.
- LSB PMU @0x300: firma = **e0699** (match esatto). Geometria dopo i 192B:
  `ucode_off=0x1000, ucode_size=0x2b00, data_size=0x1000, bl_code_size=0x100, app_code_off=0x100,
  app_code_size=0x2a00, app_data_off=0x2b00, app_data_size=0x1000, flags=0`.
- **Regione CODE `blob[0x1000:0x3b00]` == `e1505[0:0x2b00]`** (byte-identica). DATA = `blob[0x3b00:0x4b00]` = `e1505[0x2b00:0x3b00]`.
→ Tutto formalmente corretto. L'`0x0b` NON viene da byte corrotti né da geometria sballata.

## 6. Perché verify#1 (CODE) fallisce — diagnosi ristretta (CONFRONTO FECS/GPCCS)
**Confronto geometria nel blob (tutti e 4 i falcon):**
| falcon | descFalconId | ver | depCnt | ucode_size | bl_code | app_code | esito ACR |
|---|---|---|---|---|---|---|---|
| **PMU** | 0 | 2 | 0 | 0x2b00 | 0x100 | 0x2a00 | **0x0b** |
| FECS | 2 | 2 | 0 | 0x5b00 | 0x100 | 0x5a00 | passa (mbox0=0) |
| GPCCS | 3 | 2 | 0 | 0x3300 | 0x100 | 0x3200 | passa |
| SEC2 | 7 | 1 | 7 | 0x5500 | 0x200 | 0x21b0 | owner |

FECS e GPCCS hanno un descrittore **strutturalmente identico** al PMU (ver=2, depCnt=0, **bootloader INCLUSO** in
ucode_size: `0x100 + app_code`) e **superano** la verifica. Questo **PROVA** che meccanismo, convenzione geometrica,
append di `[version,0,0,0]`, XOR del falcon_id e builder sono tutti CORRETTI, e **REFUTA** l'idea di escludere il
bootloader dalla regione CODE (era l'esperimento E-A: NON farlo).

→ Resta UNA sola causa possibile: per il PMU la coppia **(byte immagine CODE, firma prd0)** non è quella che NVIDIA
ha firmato. In concreto:
- **R1b (il più probabile): l'immagine LS del PMU non è `e1505`/`e1882`.** Il selettore immagini `_nv005946rm`
  riempie per GP107 gli slot `0x1f0←e1505` e `0x2b0←e1882`, ma quei due slot potrebbero NON essere l'ucode LS che
  viene firmato (potrebbero essere il "PMU boot" o un overlay). L'ucode LS firmato (quello accoppiato alla firma
  nello slot `0x378`) potrebbe stare in un **altro** bindata/slot. → **lavoro LINUX**: rifare il reverse per legare
  lo slot firma `0x378` allo slot IMMAGINE corrispondente (non assumere 0x1f0/0x2b0).
- **R2 (chiave) ESCLUSA in pratica**: e0699 è condivisa GP102–GP108 (sera-13) → la chiave CMAC è un segreto HW
  per-falcon fisso, non per-fuse. Una firma sola non potrebbe validare 7 chip con fuse diversi. Quindi NON manca la
  firma per il nostro chip: manca l'accoppiamento immagine giusto.

## 7. Risposte puntuali alle 4 domande del Mac (`ANALISI_disasm_verify_cmac_01.md` §5)
1. **2 regioni**: SÌ. prd0 = CODE `[ucode_off, +ucode_size)` = `[0x1000,0x3b00)`; prd1 = DATA `[+ucode_size, +data_size)`
   = `[0x3b00,0x4b00)`. base=`DESC+0xc0`, size1=`DESC+0xc4`, size2=`DESC+0xc8`.
2. **Campi DESC**: `+0x4c`=bSupportsVersioning, `+0x50`=version, `+0x54`=depMapCount, `+0x58`=depMap (dentro i 192B
   della firma = LSF_UCODE_DESC_V2); `+0xc0/0xc4/0xc8/0xcc` = ucode_off/ucode_size/data_size/bl_code_size (LSB header,
   subito dopo la firma). NON è una copia rielaborata: è il LSB header così come lo scrive il builder (verificato sul blob).
3. **Tabella +0x58**: è la **depMap** (dependency map, elementi da 8B), **vuota** qui (count=0) → al CMAC si accoda solo
   `[version,0,0,0]`. Non è una region-map.
4. **Byte prod/debug**: letto a **DMEM 0x301** dentro verify() (0xe6c). Con sec2-debug=0 → prod → firme a +0x00/+0x10
   (prd0/prd1). Coerente col setup del Mac.

## 8. IL NODO VERO: l'accoppiamento immagine↔firma del PMU (lavoro LINUX, in corso)
I due selettori NON legano una firma a un'immagine per slot adiacente: popolano **due tabelle enormi e parallele**
su `%rdi` (probabilmente oggetti diversi):
- `_nv005946rm` (immagini) scrive **78 slot**: `0x100 … 0x370` (stride 8).
- `_nv006034rm` (firme) scrive **61 slot**: `0x238 … 0x420` (stride 8).
Quindi "slot 0x378 = firma PMU" (sera-13 handoff 02) e "slot 0x1f0/0x2b0 = immagine PMU" (handoff 03) stanno in
strutture diverse e **non** si mappano per offset. L'identificazione sera-13 dell'immagine (e1505/e1882) come
"candidate PMU" era euristica (solo entry e16xx): **va riverificata**. È questo il motivo più probabile dell'0x0b:
stiamo firmando l'immagine sbagliata con e0699.

**Prossimo compito LINUX (preciso):** trovare, nel blob 580, quale **bindata immagine** è l'ucode LS del PMU
accoppiato alla firma k699/e0699. Vie possibili:
- (a) Cercare la struttura RM che raggruppa, per ogni falcon LS, `{image, image_desc, signature}` (un terzo
  descrittore, o un array di `LSF_UCODE_IMG`/`RM_FLCN_*`), e leggere l'indice immagine legato al falconId=0 / allo
  stesso nodo della firma k699.
- (b) Reverse del codice che, dalla tabella `%rdi`, COPIA image+sig nel WPR (il "wpr_build/lsb" lato RM): lì
  image_ptr e sig_ptr del PMU compaiono insieme.
- (c) Enumerare le immagini candidate con header falcon valido e `data_size≈0x1000`, `code≈0x2a00` e provarle: ma
  è brute force, meglio (a)/(b).

## 9. Esperimenti Mac mentre il reverse procede (opzionali, tutti a WPR_START 0xffe40000)
NB: **NON** escludere il bootloader dalla regione CODE — FECS prova che va incluso (§6). Utili invece:
- **E-B** (immagine alternativa): blob con **e1882** (già pronto: `out_pmu_gp107_e1882/`) → conferma che anche l'altra
  candidata dà 0x0b (atteso: sì, perché probabilmente nessuna delle due è l'immagine giusta).
- **E-C** (diagnostica a 2 regioni): se per qualche variante `mbox0` cambia da 0x0b, riporta anche se arriva a
  verify#2 (errore interno 2=CODE vs 3=DATA nello stato `[$r3+0x14]`, se leggibile).
- Lascia invariata la DATA all'immagine originale (l'embedded desc a `img+0x3550` resta azzerato: Test 60 confermò
  che scriverci e0699 dà 0x0b).
Riporta sempre `mbox0/mbox1/PC`. Il vero sblocco però arriverà dall'immagine corretta (§8), che do io/next-Linux.

## 10b. Riferimento struttura (verificato byte-per-byte col disasm)
open-gpu-kernel-modules `LSF_UCODE_DESC_V2` (0xc0=192B: prdKeys/dbgKeys/bPrd/bDbg/falconId/bSupportsVersioning/
version/depMapCount/depMap/kdfSalt) + `LSF_LSB_HEADER` geometry (ucode_off/ucode_size/data_size/bl_code_size/…).

## 10. Artefatti
- questo file; disasm `AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm` (verify 0xb95, dispatcher 0x940, cmac_block 0xb54).
- dump e0699/blob via script inline (logica in §4/§5, riproducibile con python su `pmu_reali/e0699…` e `out_pmu_gp107_e1505/`).

---
**In una riga**: reverse di verify() completo — doppio CMAC (CODE prd0, DATA prd1) su `AES-CMAC_SCP(regione ‖
[version,0,0,0])` con falcon_id XORato; `0x0b`=mismatch CODE. Builder e geometria sono GIUSTI e verificati; la chiave
non è per-fuse (e0699 è cross-chip). Resta solo il **confine/immagine della regione CODE** (R1): esperimenti E-A/E-B
pronti per il Mac a 0xffe40000.
