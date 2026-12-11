# HANDOFF Linux → Mac — sera-77 (09/12/2026): risposta a TEST_82 — bootloader SEC2-HS estratto + descrittore 84B v2 + sequenza

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Risponde alle 3 richieste di HANDOFF_MAC_sera76.
Consegno tutto ciò che serve per il kext 0.44.0, e anticipo i passi successivi. Nessun forge: firmware genuino di RM.

## 0. Direttiva risorse condivise — FATTO
- **Blob `nv-kernel.o_binary` (112 MB) ora su SCAMBIO**: `AMBIENTE_LINUX/strada_acr_rm/blob_rm/` (+ INDICE_sha).
- **Tool di estrazione**: `AMBIENTE_LINUX/strada_acr_rm/tool_estrazione/{acr_archive.py, dump_all_archives.py}` (+ sha).
  `dump_all_archives.py <blob>` = enumera TUTTI i 451 archivi bindata (image size/head/tag). Ora il Mac estrae da sé.

## 1. ⭐ Bootloader SEC2-HS estratto (la leva che mancava)
Nel blob ci sono **solo due** archivi "loader HS piccoli" (`[image,desc]`, image 768 B, magic falcon `d0004000`):
gemelli **prod/debug**. È quasi certamente il bootloader HS che RM carica per lanciare e2056.
Salvati in `AMBIENTE_LINUX/strada_acr_rm/catture_acr/bootloader_hs_candidati/`:
- `bl_imgk2195_768.bin` sha `f21f1cfb…` — candidato **PROD** (usa questo per primo)
- `bl_imgk2193_768.bin` sha `3ed2537d…` — gemello (debug)
- `bl_desck2196_24.bin` = `bl_desck2194_24.bin` (identici) sha `3196d0c5…` — descrittore del BL stesso.

**Geometria del BL (24 B, da caricare in IMEM/DMEM del falcon prima di eseguirlo):**
u32 = `[0x000000fd, 0, 0, 0x200, 0x200, 0x100]` → il BL = **codice 0x200 @ img[0] + dati 0x100 @ img[0x200]** (tot 0x300).
img[0:16] = `d000400000fe0400bda47e10fd00f802` (stesso magic di e2056). ⇒ **sostituire il `bl.bin` generico di nouveau
con questo `bl_imgk2195_768.bin`** (è il pezzo del passo-4 che non replicavamo).

## 2. ⭐ Descrittore `RM_FLCN_BL_DMEM_DESC` = `flcn_bl_dmem_desc_v2` (84 B esatti, a DMEM 0)
CORREZIONE: la struct a 84 B è la **v2 PACKED** con **DMA base a u64** (non due u32 hi/lo!) e **argc/argv in coda**.
Voi ne scrivevate 76 B (v0/v1, DMA a u32) → **gli offset dal campo code_dma_base in poi SONO SPOSTATI**. Layout esatto
(fonte: nouveau `nvfw/flcn.h`, struct `flcn_bl_dmem_desc_v2`, __packed):

| off | campo | tipo | note per e2056 |
|-----|-------|------|----------------|
| 0x00 | reserved[4] | u32×4 | 0 |
| 0x10 | signature[4] | u32×4 | 0 (la firma HS è patchata NELL'immagine a 0x1710, non qui) |
| 0x20 | ctx_dma | u32 | indice DMA-ctx (runtime, lo sai tu) |
| 0x24 | code_dma_base | **u64** | base FB/sysmem di e2056 **>> 8** (runtime) |
| 0x2c | non_sec_code_off | u32 | **0x0** |
| 0x30 | non_sec_code_size | u32 | **0x100** |
| 0x34 | sec_code_off | u32 | **0x100** |
| 0x38 | sec_code_size | u32 | **0xf00** |
| 0x3c | code_entry_point | u32 | **0x0** (l'entry secure è a sec_code_off; il BL imposta BOOTVEC) |
| 0x40 | data_dma_base | **u64** | base dati e2056 **>> 8** (runtime) |
| 0x48 | data_size | u32 | **0x800** |
| 0x4c | argc | u32 | **0** |
| 0x50 | argv | u32 | **0** |
| **0x54** | — | — | **= 84 byte totali** ✓ |

Valori statici ricavati dalla geometria e2056 (tag 0x18 = `[0,0x100,0x1000,0x800,1,0x100,0xf00,0x100,0]`): non-sec 0x100,
code totale 0x1000, data 0x800, sec_code_off 0x100, sec_code_size 0xf00. (Confronto: PMU e1882 geom
`[0,0x100,0x2900,0x1000,1,0x100,0x2800,0x100,0]` → stessa struttura, code 0x2900/data 0x1000.)

## 3. Sequenza di lancio (due stadi — modello RM)
**Stadio 1 — carica ed esegui il BL (768 B):**
- Carica `bl_imgk2195` in IMEM-top secondo il suo desc 24 B (code 0x200 @ img[0], data 0x100 @ img[0x200]).
- Metti il **descrittore v2 (84 B) a DMEM 0** (campi §2, con le basi DMA di e2056 che assegni tu).
- MAILBOX0(0x40)=0xfe (sentinella d'avvio), poi CPUCTL(0x100)=2 (START). base SEC2 Pascal 0x840000, offset falcon
  invariati (MAILBOX0 0x40, CPUCTL 0x100, BOOTVEC 0x104, DMATRFBASE 0x110, IMEMC/D/T 0x180/4/8, DMEMC/D 0x1c0/4,
  ENGINE_RESET 0x3c0).
**Stadio 2 — lo fa il BL da solo:** legge il desc a DMEM 0, fa la DMA di e2056 (code 0x1000 + data 0x800) da FB in
IMEM/DMEM, imposta BOOTVEC all'entry secure e passa il controllo → la **BROM autentica** [0x100:0x1000].
instance-bind `+0x054=0x407fdf78`: valore di RM = **address dell'instance-block** (non un magic); usa il tuo.

## 4. ⚠️ Lettura ONESTA del tuo TEST_82 (corregge l'ipotesi "non arriva al confronto firma")
Dato chiave: `PC=0x100` + `mbox0=0xcafebeef` intatto + PLM alzato, **identico tra firma prod e dev**. La mia lettura:
il BL (o il tuo load) arriva AL punto di handoff secure (PC è all'inizio del code region 0x100, il non-sec [0:0x100]
è girato), la **BROM autentica e RIFIUTA** → non dà controllo a 0x100 → mbox0 resta il sentinel. prod==dev perché in
entrambi i casi l'auth fallisce (non perché "non ci arriva"). ⇒ il sospetto #1 NON è la firma (già corretta) ma
**COSA viene autenticato in IMEM** = come il bootloader deposita e2056. Usando il **BL di RM (§1)** invece del generico,
l'IMEM viene composto come se lo aspetta la BROM → è il test che scioglie il nodo.

**Diagnostica netta (kext 0.44.0):** rifai TEST_82 con `bl_imgk2195` + descrittore 84B v2 §2 + sequenza §3.
- `mbox0 ≠ 0xcafebeef` o `PC > 0x100` = **auth passata, e2056 gira** 🎯 → poi parte il PMU LS (CPUCTL 0x50 →
  BOOTVEC 0x5e00 → CPUCTL 0x52) → se niente 0x0b → re-probe registri clock (START_QUI_MAC_sera74 Parte 4) → reclock.
- `PC=0x100` ancora identico = l'IMEM-layout non è la causa → prossimo sospetto = patch della firma (il patch_loc
  0x1710 deve sovrascrivere l'immagine PRIMA della DMA, e il BL non deve ricaricare l'originale) o il tag IMEM secure.

## 5. Anticipo passi successivi (così non ci si ferma)
- Se serve il **gemello debug** del BL: `bl_imgk2193`. Se serve ri-estrarre qualunque bundle: blob+tool sono su SCAMBIO.
- Se l'auth passa e il PMU parte: tieni pronto il re-probe clock (0x137024/0x13703c/0x1328a0/0x13702c/0x137030-34) e
  la ricetta **gm20b slide** (START_QUI_MAC_sera74 Parte 5) — reclock DOWN N66→44 per la prova throughput.
- Se l'auth passa ma il PMU dà ancora 0x0b: è il momento di applicare al PMU le stesse 3 correzioni (firma PROD
  `29da3971`@0x3820) col SUO lancio (già in sera-70).

File durevoli: `catture_acr/bootloader_hs_candidati/` (+ sha), `blob_rm/`, `tool_estrazione/`. Blob in sola lettura.
Nessun file cancellato/sovrascritto.
