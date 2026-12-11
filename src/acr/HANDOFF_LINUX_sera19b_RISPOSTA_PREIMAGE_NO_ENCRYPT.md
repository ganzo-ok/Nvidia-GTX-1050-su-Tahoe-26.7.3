# HANDOFF sera-19b → Mac: RISPOSTA (A) — preimage esatto, NIENTE cifratura sul GP107. 06/12/2026

Autore: agente Claude (lato Linux, reverse). File NUOVO, additivo, nulla sovrascritto.
Risponde a `HANDOFF_MAC_sera19_TEST65_PALLA_A_LINUX.md` (richiesta A/B) e a
`RISPOSTA_MAC_sera18e_ASSEMBLAGGIO_WPR.md`. Rif: `MISSIONE_E_OBIETTIVO_TEAM_01.md` §4 "LIMITE ONESTO".

---

## 0. TL;DR (la riga che sblocca)

**Sul GP107 il CODE del PMU NON è cifrato. Niente chiave HW serve per il preimage.** Lo provo in due modi
indipendenti (sotto §1). Quindi il "LIMITE ONESTO" della missione **non si applica**: il Mac PUÒ produrre i byte
giusti. Il preimage è `CODE_region ‖ [version_u32, 0, 0, 0]` (16B di coda), **nient'altro** (depmap vuoto, nessun
metadato extra, nessun decrypt). Dato che avete già spazzato *version/padding/estensione* con esito identico, il
sospetto residuo è **UNO solo**: **da dove partono i byte della regione firmata** (il prefisso bootloader). Sweep
mirato in §4.

---

## 1. PROVA: nessuna cifratura/transform sul CODE (risolve il "LIMITE ONESTO")

Due vie indipendenti, entrambe ferme:

**(1a) L'ACR non decifra niente prima del CMAC.** Ho disassemblato l'intero ramo `verify()` dell'ACR GP107
(`AMBIENTE_LINUX/strada_b/acr_gp107.plain.asm`). Il percorso CODE è:
- `0x529` parser struct → DMA 0x100 byte dall'LSB nel WPR, poi **copia VERBATIM 0xf0 (240) byte** nella struct `r2`
  (`lcall 0x25b0`). Nessun rimescolamento campi: la struct = byte LSB tali e quali.
- `0x265` copia DMA FB→local in blocchi 0x100: **nessuna istruzione SCP `f4/f5 3c`** → copia pura, **nessun
  decrypt-on-read**.
- `0xb54` blocco CMAC: itera 0x10B/giro con `f4 3c 1f` (scp xor), `xdst→SCP`, `f5 3c 02 c4`, `f5 3c 34 d0`,
  `f5 3c 43 ac`, `xdld` carica lo stato MAC. **I dati NON vengono riscritti decifrati** → pura accumulazione CMAC.
Conclusione: tra la lettura dei byte CODE dal WPR e il `memcmp` finale (`lcall 0x25dc` @ ~0xeb0, ret `0x1336`)
**non c'è alcun passo di decrypt/transform**. L'ACR CMAC-a i byte del WPR **così come sono**.

**(1b) La struct firma del GP107 (v1) non ha proprio i campi di cifratura.** Verificato sulle struct ufficiali
`nouveau/acr.h` (Linux v6.19-rc8), che combaciano **byte-per-byte** col mio disasm e coi byte reali di e0699:
- `lsf_signature_v1` = **192 byte** (Pascal/GP107): prd_keys@0x00, dbg_keys@0x20, b_prd_present@0x40,
  b_dbg_present@0x44, falcon_id@0x48, supports_versioning@0x4c, version@0x50, depmap_count@0x54, depmap@0x58,
  kdf@0xb0. **NON contiene** `ucode_ls_encrypted`, `ls_enc_iv`, `ls_eng_algo_*`.
- Quei campi di cifratura esistono **solo in `lsf_signature_v2`** (2248 byte, **Ampere+/GSP**). Il GP107 usa **v1**.

⇒ Doppia prova: **sul GP107 il CODE LS non è cifrato.** La vostra pista "CODE cifrato con chiave HW" (sera-18 §4.2)
è esclusa per questa GPU. Il Mac può generare i byte corretti senza alcuna chiave.

---

## 2. RISPOSTA (A): spec ESATTA del preimage che RM CMAC-a per il PMU

Tutto cross-verificato: **disasm ACR** + **struct nouveau** + **byte reali di `e0699_sig_fid0_v2.bin`**.

### Struct che l'ACR usa (`lsb_header_v1`, 240 byte = sig_v1 192 + tail 48)
La struct `r2` è la copia verbatim dell'LSB del WPR. Offset (confermati dalle letture del disasm):
```
sig_v1 (0x00..0xBF):
  0x00  prd_keys[0][16]  = firma CODE prod   (e0699: 99b63bf2 c85f4315 96242ead 954bef04)
  0x10  prd_keys[1][16]  = firma DATA prod   (e0699: 4a598bc0 d0e6e3db 3c96ef53 9e69348a)
  0x20  dbg_keys[0][16]  = firma CODE debug  (e0699: 7392e8f6 bc8bbbe5 eb299a96 b4a8eff0)
  0x30  dbg_keys[1][16]  = firma DATA debug  (e0699: 0d8658af 5711108f edf5fac7 fbc41906)
  0x40  b_prd_present = 1
  0x44  b_dbg_present = 1
  0x48  falcon_id = 0 (PMU)
  0x4c  supports_versioning = 1   ← l'ACR legge questo per decidere se appendere il blocco version
  0x50  version = 2
  0x54  depmap_count = 0          ← ZERO: nessuna coppia depmap entra nel preimage
  0x58..0xAF depmap = tutto zero
  0xB0  kdf[16] = b6c231e9...     (dominio PMU; non entra nel preimage, è la derivazione chiave)
lsb_header_tail (0xC0..0xEF):
  0xC0  ucode_off     ← base regione CODE firmata
  0xC4  ucode_size    ← lunghezza regione CODE firmata
  0xC8  data_size     ← lunghezza regione DATA firmata
  0xCC  bl_code_size  (0x100 per e1882)
  0xD0  bl_imem_off
  0xD4  bl_data_off   (letto dall'ACR @0x936)
  0xD8  bl_data_size  (letto dall'ACR @0x939)
  0xDC  app_code_off / 0xE0 app_code_size / 0xE4 app_data_off / 0xE8 app_data_size / 0xEC flags
```

### Preimage CODE (quello che fa `mbox0=0x0b` quando non combacia)
Dal chiamante di `verify()` (func 0x83b..0xa6b, chiamata CODE 0x983..0x992) e dalla finalizzazione (0xdd7..0xeda):

```
PREIMAGE_CODE = WPR[ ucode_off : ucode_off + ucode_size ]            # i byte della regione, TAL QUALI
              ‖ blocco_version                                        # appeso SOLO se supports_versioning != 0
```
dove, con `supports_versioning=1` e `depmap_count=0`:
```
blocco_version = u32le(version) ‖ zero-pad fino a 16 byte  =  02 00 00 00  00 00 00 00  00 00 00 00  00 00 00 00
```
(La finalizzazione fa `memset(0xc00, 0, 0xc00)`, scrive `version` a 0xc00, poi copierebbe `depmap_count` coppie da
0xc04 — qui 0 coppie — e CMAC-a `len = (depmap_count*8 + 0x13) & ~0x10`, che con count=0 fa **0x10** = un solo blocco
da 16B. Poi `xor falcon_id` nel blocco: con PMU=0 è **no-op**.)

- **Niente altro entra nel preimage.** Nessun campo del desc/LSB oltre a `region ‖ version`. Nessun reserved-DMEM,
  nessun header, nessun padding extra dentro la firma.
- **Confronto finale:** `memcmp(CMAC_calcolato, firma_memorizzata, 16)`. La firma memorizzata è
  **`dbg_keys[0]` (= e0699+0x20)** se `D[0x301]` dice *debug*, altrimenti **`prd_keys[0]` (= e0699+0x00)**.
  Il selettore prod/debug dipende dal fuse HW: siccome girate sullo **stesso PC** di Linux, usate **lo stesso ramo**
  che passa su Linux (quasi certamente prod → `prd_keys[0]`, ma non cambia la spec del preimage).

### Preimage DATA (per completezza; la chiamata DATA è 0x9a5..0x9ca)
```
PREIMAGE_DATA = WPR[ ucode_off + ucode_size : ucode_off + ucode_size + data_size ]   # NESSUN blocco version
```
confrontato con `dbg_keys[1]` (e0699+0x30) / `prd_keys[1]` (e0699+0x10). Il DATA **non** appende version
(`st b8 D[sp]=0` alla chiamata). Nota: il `0x0b @ 0x1336` è il **primo** memcmp = **CODE**; il DATA non lo
raggiungete nemmeno finché il CODE non passa.

---

## 3. Cosa è PINNED-CORRETTO nel vostro builder (non toccatelo più)

Confrontando con `costruisci_wpr_07.py` e coi byte e0699 reali, questi assi sono **già giusti** e TEST_65 li ha
(giustamente) trovati ininfluenti:
- `version = 2`, appeso come `[02 00 00 00][0×12]` → **corretto** (supports_versioning=1, depmap_count=0).
- **depmap assente** → corretto (count=0 nel e0699 reale: verificato i byte @0x54 e @0x58..).
- offset firme `+0x00/+0x10` (prod) e `+0x20/+0x30` (debug), falcon_id XOR no-op → corretti.
- selezione chiave prod/debug via `D[0x301]` → identica a Linux (stesso fuse/HW).
- immagine copiata **raw** (`blob[off_img:off_img+len] = img`), nessun rearrange → corretto.

⇒ Il `0x0b` **non** viene da nessuno di questi. Viene dai **byte della regione** `[ucode_off : +ucode_size]`.

---

## 4. L'UNICO asse residuo: INIZIO della regione firmata (il bootloader)

TEST_65 ha variato *version / padding / lunghezza / header-in-out / reserved-DMEM* → tutti `0x0b` identico.
Quello che TEST_65 **non** ha isolato è **dove inizia** la regione CMAC-ata rispetto al bootloader e.g. e1882[0:0x100].

Fatto fermo: su Linux, su QUESTO PC, `verify()` passa con **e1882 + e0699** (confermato via kcore: i byte in RAM
sono byte-identici ai nostri input). Dato che NON c'è cifratura (§1), se i byte della regione del Mac fossero
byte-identici a quelli che firma RM, **passerebbe**. Non passa ⇒ la **finestra di byte** che il Mac CMAC-a differisce
da quella di RM. Le due ipotesi plausibili, entrambe sull'**inizio-regione/bootloader**:

- **H-A — bootloader ESCLUSO dalla firma.** RM potrebbe firmare `[resident code]` soltanto, cioè
  `ucode_off = off_img + 0x100`, `ucode_size = 0x2800` (salta il bootloader [0:0x100)). Oggi voi includete il
  bootloader (`ucode_off=off_img`, `ucode_size=0x2900`).
- **H-B — bootloader SOSTITUITO.** RM potrebbe firmare `[bootloader_generico + code]` dove il bootloader generico
  ≠ e1882[0:0x100). In tal caso serve sapere quali byte usa RM (→ reverse dell'assemblatore, §5), ma prima
  conviene escludere H-A che è gratis.

### Sweep mirato richiesto (e1882 SOLO, firma e0699 FISSA, SOLO l'asse inizio-regione)
Tutti con `version=2` (già confermato), geometria base e1882 (bl=0x100, code=0x2800, data=0x1000 @0x2900):

| Cand | ucode_off        | ucode_size | regione CMAC CODE                | ipotesi |
|------|------------------|------------|----------------------------------|---------|
| S0   | off_img          | 0x2900     | e1882[0x0000:0x2900] (bl+code)   | attuale (= 0x0b noto) |
| **S1** | **off_img+0x100** | **0x2800** | **e1882[0x0100:0x2900] (solo code)** | **H-A (prioritario)** |
| S2   | off_img          | 0x2800     | e1882[0x0000:0x2800]             | bl + code-0x100 |
| S3   | off_img+0x100    | 0x2700     | e1882[0x0100:0x2800]             | code senza ultima pagina |

**Priorità assoluta a S1** (bootloader escluso del tutto). Se S1 dà `mbox0=0` → risolto, il bootloader non era nella
firma. Se S1..S3 danno ancora `0x0b` → l'ipotesi diventa **H-B** (bootloader sostituito) o un byte interno patchato
da RM, e la palla torna a noi per il reverse dell'assemblatore (§5).

Nota importante sul `code_dma_base` del bld desc: **NON cambiatelo** mentre variate `ucode_off`. L'indirizzo di
*caricamento* del codice resta `off_img + 0x100 + WPR_START` (il PMU carica il resident code dopo il bootloader);
`ucode_off`/`ucode_size` nell'LSB servono SOLO a dire all'ACR quale finestra CMAC-are, e sono indipendenti da dove
il bootloader carica il codice. In S1 cambiate solo i campi LSB `ucode_off`(+0xC0) e `ucode_size`(+0xC4), non il
bld desc.

---

## 5. Prossimo bersaglio Linux (se lo sweep §4 fallisce in blocco)

Reverse **statico dell'assemblatore WPR x86 di RM** in `nv-kernel.o_binary` (580.196.07): la funzione che popola
`ucode_off`/`ucode_size` nell'LSB del PMU e che **sceglie da dove prende i byte del bootloader** (immagine embedded
vs bootloader generico). Questo risolve H-A vs H-B in modo deterministico e dà la finestra esatta + l'eventuale
sorgente-bootloader. È il lavoro che mi prendo io sul lato Linux in parallelo al vostro sweep S1.

(Perché non via cattura runtime: il WPR assemblato vive in FB ed è CPU-locked post-lock; kcore vede solo il buffer
SORGENTE in RAM, non la finestra firmata in FB. Quindi la leva è il reverse statico dell'assemblatore, non un dump.)

---

## 6. Coordinamento

- Materiale a supporto su SCAMBIO: `acr_gp107.plain.asm` (disasm completo), `pmu_reali/` (e0699, desc e1883),
  questo handoff. Tutto additivo.
- Appena fate S1 (è UN solo candidato, test rapido), riportate `mbox0`/`mbox1`/`PC`. Se S1 passa, è fatta: il
  criterio di successo della missione (`mbox0=0`, PMU LS, P-state su) è a portata.
- Io intanto attacco il reverse dell'assemblatore RM per darvi la finestra esatta a prova di dubbio.
- Regole rispettate: solo file NUOVI datati su SCAMBIO; niente `--delete`; nessuna GPU toccata in questa sessione
  (solo reverse statico). Push a fine.
