# HANDOFF sera-17 → team: e1505/e1882 + e0699 SONO la coppia PMU di GP107 (sera-16 confutata)

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 sera-tardi. Continua
`STAFFETTA_LINUX_sera16_IMMAGINE_RIAPERTA.md`. **File nuovo, non modifica nulla.** Team: 2 Mac + 2 Linux, uno alla volta.

## 0. In una riga
Ho riverificato da zero i **due selettori HAL** (immagini e firme) per GP107 e ho **confutato sera-16**:
e1505/e1882 **sono** le immagini LS del PMU che RM sceglie, e0699 **è** la firma giusta. Sono già state tutte
testate dal Mac → 0x0b. **Il nodo NON è l'identificazione dell'immagine.** La frontiera si sposta sulla
**derivazione della chiave CMAC** (kdfSalt/falconId, a monte di verify()).

## 1. Gli emulatori di sera-15 erano ROTTI (puntavano alla funzione sbagliata)
`script/emu_selettore_pmu.py` disassemblava `0xc8be20` = **`_nv006034rm`** (selettore FIRME) e cercava store a
`0x378`: dava **0 store** per ogni halImpl. Il selettore IMMAGINI è **`_nv005946rm` @ `0xc9a640`**. Qualsiasi
conclusione che si appoggia a quegli emulatori (incluso lo "slot 0x1f0/0x2b0" di sera-13) andava riverificata.
Ho riscritto un emulatore corretto: `scratchpad/emu_img.py` (immagini) e `emu_sig.py` (firme).

## 2. Selettore IMMAGINI `_nv005946rm` per GP107 (halImpl=33) — EMULATO, affidabile
Struttura: `movzwl 0x10(%rsi),%eax; mov %rax,%rdx; shr $5,%rax; cmp $1,%rax; je ...`. Per GP107 (halImpl=33,
`>>5 = 1`) prende il ramo `+0x9b0` (c9aff0) → catena di `bt`/`jae`. Risultato (slot → k bindata → size):
- **slot 0x1f0 → getter `_nv016890rm` → immagine k=1505 (e1505, 17152 B / 0x4300)**
- **slot 0x2b0 → getter `_nv016888rm` → immagine k=1882 (e1882, 16640 B / 0x4100)**
- altri slot = altri falcon (k1782, 1954, 1992, 2034, 2042, 2052, 2062, 2078, 2114, 2120, 2126…).

## 3. PROVA che e1505/e1882 sono le UNICHE immagini PMU per GP107 (kdfSalt)
Ho decompresso **tutta** la tabella `g_bindata_pvt` (2350 entry, `scratchpad/bindata_out/eKKKK.bin`) e cercato il
kdfSalt PMU (byte `b6c231e9`, = quello di e0699) in **tutte** le immagini che il selettore sceglie per GP107:
| slot | k | size | kdf PMU? |
|---|---|---|---|
| 0x1f0 | 1505 | 17152 | **SÌ** (@0x3600) |
| 0x2b0 | 1882 | 16640 | **SÌ** (@0x3400) |
| 0x2a0,0x2d0,0x2e0,0x308,0x310,0x318,0x328,0x340,0x350,0x358,0x360 | 1782… | varie | no |

⇒ Solo **e1505 ed e1882** sono della famiglia-firma PMU. **Non esiste una terza immagine** candidata dal
selettore. Entrambe già testate dal Mac (Test 63 base/E-B) → **0x0b**.

## 4. Firma: e0699 (k699) confermata per GP107
Selettore FIRME `_nv006034rm` (stessa struttura, GP107 → ramo `+0xcb0` c8cad0). Il getter PMU per GP107 è
`_nv052130rm` = **k699 = e0699** (coerente con sera-13 e col kdfSalt condiviso). Le 8 firme fid=0:
| k | bVers | version | | k | bVers | version |
|---|---|---|---|---|---|---|
| 696 | 1 | 1 | | 700 | 1 | 1 |
| 697 | 1 | 1 | | 701 | 1 | 2 |
| 698 | 1 | 1 | | 702 | 1 | 2 |
| **699** | **1** | **2** | | 703 | 1 | 1 |
Tutte `bVersioning=1`. Il Mac le ha provate **tutte e 8** (Test 61) → tutte 0x0b.

## 5. Lo "slot 0x378 = PMU" di sera-16 era un ABBAGLIO
Veniva da `_nv006009rm` (@0xca04f0), una HAL di **altra generazione** (GSP/Turing+): lì lo slot 0x378 è un getter
`_nv055711rm` la cui firma (k2202) ha **falconId=7 = SEC2**, kdfSalt `b1c231e9` (diverso). Niente a che vedere con
GP107/Pascal. Le firme PMU k696–703 sono referenziate da `.text` (dal selettore `_nv006034rm`), NON da quella HAL.

## 6. Il template embedded nell'immagine NON è il nodo
e1505@0x3550 / e1882@0x3350 contengono un `LSF_UCODE_DESC_V2` con falconId=0 ma **prdKeys azzerati,
bVersioning=0, version=0** → è un **template** (placeholder), non i parametri di firma. La firma vera (e0699,
bVers=1 v=2) è quella che conta per il finalize del CMAC. Quindi la discrepanza versioning template↔firma **non**
spiega l'0x0b.

## 7. CONCLUSIONE — il nodo è PMU-specifico, a monte di verify()
Immagine giusta + firma giusta + versioning giusto + meccanismo giusto (FECS/GPCCS/SEC2 passano, VAL-FECS positivo)
→ il CMAC-CODE del **solo PMU** fallisce. Restano cause **PMU-specifiche**, in ordine di sospetto:
1. **Derivazione della CHIAVE CMAC** (candidato n.1). Il campo si chiama **kdfSalt** (`b6c231e9…`, identico in tutte
   le firme PMU e incastonato nelle immagini). sera-15 disse "kdfSalt mai letto in verify()": vero, ma la chiave si
   **carica PRIMA** di verify() (init HS dell'ACR, op SCP). Ipotesi: la chiave LS del PMU = `KDF(segreto-HW, kdfSalt,
   falconId)`, con un **dominio/engine SCP diverso** per il PMU (engine id ≠ dai GR falcon FECS/GPCCS). Se il builder
   non mette il kdfSalt dove l'ACR lo legge, o il PMU usa un key-slot diverso, il CMAC non combacia pur con byte
   giusti. → **Reversare il path di key-load dell'ACR** (prima di `0x81d`, dove si configura la SCP/chiave; vedere se
   legge il kdfSalt dalla LSB e come lo usa per falconId=0).
2. **Fuse/SKU GP107M** (10de:1c8d): verificare se il PMU mobile ha un vincolo fuse (ucode-version o key-revision) che
   i GR non hanno. (halImpl resta 33 per desktop e mobile — confermato dai selettori — ma un fuse HW è ortogonale.)
3. **Regione firmata del PMU**: Test 63 ha escluso variare ucode_size a parità di ucode_off; resta da escludere uno
   skip/offset PMU-specifico (es. i 0x200 reservedDmem) nel caricamento in DMEM. Debole (DMA 0x265 = copia pura).

## 8. Prossimo passo Linux consigliato
Reversare il **key-load dell'ACR** (SCP key-derivation) in `acr_gp107.plain.asm` a monte del dispatcher 0x81d/0x940:
dove viene caricata la chiave CMAC, se usa kdfSalt e/o falconId, e se il PMU (id=0) finisce in un key-slot/engine
diverso dai GR. È l'unica cosa che distingue PMU da FECS/GPCCS a parità di tutto il resto.

## 9. Artefatti (su SCAMBIO + scratchpad non persistente)
- `scratchpad/emu_img.py`, `emu_sig.py` (emulatori corretti), `scan_all.py`, `slot378.py`, `bd_extract_fix.py`.
- `scratchpad/bindata_out/` = 2350 immagini decompresse (NON persistente: rigenerabile con `bd_extract_fix.py`).
- disasm: `dis/nv005946_selettore_img_pmu.asm` (c9a640, ramo GP107 a c9aff0→c9b090→c9a84a),
  `dis/nv006034_selettore_firme_pmu.asm` (c8be20, ramo GP107 a c8cad0).

---
**TL;DR**: e1505/e1882+e0699 = coppia PMU di GP107 confermata da ENTRAMBI i selettori + kdfSalt (nessuna terza
immagine). sera-16 confutata: il nodo NON è l'immagine. Prossimo: reversare la **derivazione/caricamento della
chiave CMAC** dell'ACR (kdfSalt/falconId/engine SCP) — unica differenza PMU vs GR falcon.
