# SPEC sera-24 → Mac: interfaccia dell'ACR HS di RM (e2056) per adottarlo nel kext. 07/12/2026

Autore: agente Claude Code (Ubuntu/SCAMBIO). File NUOVO, additivo. Completa `HANDOFF_LINUX_sera24_ACR_RM_ESTRATTO.md` §3
e risponde a `HANDOFF_MAC_sera23` §3 (1-4). Tutto da estrazione statica del blob; nessuna GPU toccata.

## 0. Cos'è e2056
ACR-load HS di RM 580.196.07, estratto DECOMPRESSO dall'archivio bindata k2056 (+ sorelle k2057..k2061).
È l'ucode che esegue la `verify()` LS. Confidenza medio-alta (4 indizi, vedi handoff sera-24). Variante **debug** = e2062.

## 1. File su SCAMBIO (`AMBIENTE_LINUX/strada_acr_rm/catture_acr/`)
| ruolo | file | dim | sha256 / contenuto |
|-------|------|-----|--------------------|
| **immagine ACR (prod)** | `hs_e2056.bin` | 0x1800 (6144) | 683a36e40ca293935ac3a2718c5b8a1d0b30172428d0a8356e8463acaab15cd3 |
| immagine ACR (debug)    | `hs_e2062.bin` | 0x1800 | 71c70947caaa33e2a0b69ffc535dd4a4a7c9dce81534317da8ebcc99ada6c6a0 |
| geometria/load_header   | `acr_prod_geom.bin` | 36 | `[0, 0x100, 0x1000, 0x800, 1, 0x100, 0xf00, 0x100, 0]` (9×u32 LE) |
| firma 0 (prod)          | `acr_prod_sig0.bin` | 16 | `73f813c0de327d0f5ab964f3b40c44f2` |
| firma 1 (prod)          | `acr_prod_sig1.bin` | 16 | `4f035c95b77c6059dcfb5a1c904ec115` |
| ucode_size              | `acr_prod_size.bin` | 4  | `0x00001710` (5904) |
| firma 0/1 (debug)       | `acr_dbg_sig0/1.bin`| 16 | `cca3f3cb7cf749ec46eff439551f01b1` / `e643e0bf1be9b7155b03345514f6aad5` |

Nota: ci sono 2 archivi gemelli (k2056 e k2062) con geometria e size IDENTICHE ma immagini+firme diverse = **prod vs
debug** della stessa ACR-load. Su GP107 retail (prod-fused) usare **e2056 (prod)**. Quale delle 2 firme sia dbg/prod
è da confermare, ma per l'adozione contano la coppia immagine+le sue firme dello stesso archivio.

## 2. Geometria / load_header (confrontata col formato del PMU e1506)
`[0, 0x100, 0x1000, 0x800, 1, 0x100, 0xf00, 0x100, 0]` →
- non-sec (bootloader) **0x100 B** @ img 0x0 (inizia `d000400000fe0400…`)
- **CODE / IMEM-sicura = 0x1000 B** @ img **0x100** (inizia con lo stub HS `f430fc3d94f902fe4f0190ff0720f97e`)
- **DMEM / DATA = 0x800 B** (dichiarato; fisicamente img 0x1100..0x1800 = 0x700, resto padding)
- num_apps=1, app_code_off=0x100, app_code_size=0xf00, app_data_off=0x100
- **bootvec = 0x0**

## 3. Interfaccia d'avvio (equivalenti kAcrImg/kAcrDesc del kext)
Rispetto all'ACR di nouveau che usate ora (`kAcrImg=0x4100`, `kAcrDesc=0x2900`, IMEM-sic 0x2800, DMEM 0x1000):
- **kAcrImg (dim immagine) = 0x1800** (vs 0x4100 nouveau) — immagine più piccola.
- **IMEM-sicura = 0x1000** @ offset 0x100 (vs 0x2800 nouveau).
- **DMEM = 0x800** @ offset immagine **0x1100** (vs 0x1000 @ 0x2900 nouveau). ⚠️ **kAcrDesc equiv ≈ 0x1100.**
- **bootvec = 0x0** (come nouveau).
- Il descrittore d'input (flcn_acr_desc) va all'INIZIO della DMEM (offset 0x1100), come per nouveau.
  ⚠️ **DMEM è 0x800 (vs 0x1000 nouveau): il descrittore di RM deve stare in 0x800** → possibile formato più
  compatto o campi diversi. **Da confermare col disasm** (come l'ACR legge il DMEM input) prima di assumere
  `flcn_acr_desc_v1` identico a nouveau.

## 4. Perché questo dovrebbe sbloccare lo 0x0b (ipotesi centrale)
`e0699`/`k1884` è la CMAC genuina per il preimage che compone **l'ACR di RM**. L'ACR di nouveau (diverso: IMEM-sic
0x2800 vs 0x1000, DMEM 0x1000 vs 0x800, geometrie diverse) compone il preimage CODE in modo diverso → CMAC diversa →
0x0b. Facendo girare **e2056** (ACR HS genuino di RM, firmato HS da NVIDIA → parte sul falcon) con lo stesso WPR,
l'HW ricalcola la CMAC sul preimage *di RM* → deve combaciare con `e0699` → **verify PASSA senza forgiare chiavi**.

## 5. Procedura di prova suggerita (Mac)
1. Nuova minor PascalPost: sostituire l'immagine ACR (`ucode_load.bin` nouveau) con `hs_e2056.bin`; impostare
   kAcrImg=0x1800, IMEM-sic 0x1000@0x100, DMEM 0x800@0x1100, bootvec 0.
2. Costruire il descrittore d'input come già fate per nouveau (flcn_acr_desc) MA adattato a DMEM 0x800 — se l'ACR
   rifiuta/halta subito (prima del verify), il formato descrittore differisce → serve il disasm (punto 6).
3. Rifare **S0/TEST_64** (e0699, geometria PMU invariata) e leggere mbox0/mbox1/PC.
   - mbox0 ≠ 0x0b → **svolta** (l'ACR giusto valida il preimage di RM).
   - halt prima del verify → problema di interfaccia/descrittore, non di CMAC → iterare sul formato desc.

## 6. ESITO DISASM — punti (a) e (b) CHIUSI (sera-24, envydis)
Disasm completo in Linux-scratchpad (rigenerabile: `envydis -m falcon -V fuc5 -i hs_e2056.bin`). Dispatcher HS@0x100:
`lcall 0x741` (setup/parse+WPR) → se ok `lcall 0xedc` (scrivi mailbox). Crypto SCP (CMAC) @0x0eba.

### (b) verify() — l'ACR di RM compone il preimage in modo DIVERSO dal nouveau → spiega lo 0x0b ✓
Stesso PC (~0xeb0) ma MECCANISMO diverso (confronto diretto dei disasm):
- **nouveau**: `xdld`/`xdst` = **DMA diretto** della regione → `lcall 0x25dc` (memcmp, `r12=0x10`=16B) → `mov $r9 0xb`
  (il codice errore che VEDETE) → gestione `version` (`D[sp+0x4b]`) e caso `falconId==7`.
- **e2056 (RM)**: loop **`ptlb`/`itlb`** (traduzione via page-table) → **8 operazioni SCP inline** (`f5 3c 00 ac` …
  `f5 3c 77 ac`, 0xeba-0xed6) → **memcpy software** della regione (loop 0xf08: `ld D[$r11+$r9]`/`st D[$r10+$r9]`) →
  esito scritto in MAILBOX via `iowrs I[0x40]` (0xedc). **NESSUN `mov 0xb`.**
⇒ RM TRADUCE (TLB) + COPIA (memcpy sw) + CMAC-a la regione CODE diversamente dal DMA-diretto di nouveau: il
**preimage differisce** → CMAC diversa → `e0699` (firmata per il preimage di RM) non valida sotto l'ACR di nouveau = 0x0b.
⚠️ **Per il Mac: con e2056 i codici mailbox sono DIVERSI — NON aspettatevi 0x0b**; un eventuale fallimento darà un
altro valore (il mapping errori del nouveau non vale).

### (a) descrittore d'input — dove va e come è gated ✓ (formato campi: parziale)
- Bootloader non-sec (img 0x0): stack@0x4000; la funzione `lcall 0x10` legge il descrittore da **DMEM offset 0x200**
  (copia l'header — `D[0x200]`, `+0x4`, `+0x8`, `+0xc` … — in area di lavoro 0x710). ⇒ **mettere il descrittore
  d'input a DMEM 0x200**, NON a 0x0. (vs nouveau che lo mette a inizio DMEM — differenza d'interfaccia concreta.)
- `0x741` fa un **chip-gate**: legge reg `0xa00`, `extr [0x14:0x1c]`, confronta con {0x132=GP102, 0x134=GP104,
  0x136=GP106, **0x137=GP107**, 0x138=GP108, 0x139, 0x13a}. GP107 È SUPPORTATO (parte regolarmente).
- Config WPR: scrive i registri MMU **0x122450 / 0x1224d0** (helper `lcall 0xfbc`).
- Formato campi completo del descrittore: PARZIALE — allineare il vostro `flcn_acr_desc` agli offset che e2056 legge
  da `D[0x200+...]`; se l'ACR halta prima del verify, iterare sugli offset dell'header a 0x200.

**Conclusione:** l'adozione (§5) è provabile subito; metà descrittore a **DMEM 0x200**; atteso esito ≠ 0x0b.
