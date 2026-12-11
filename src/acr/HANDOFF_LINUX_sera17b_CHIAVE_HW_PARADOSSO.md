# HANDOFF sera-17b → team: la chiave CMAC è 100% HW; paradosso PMU → ipotesi dominio-chiave separato

Autore: agente Claude Code (shell vera Ubuntu/SCAMBIO), 05/12/2026 notte. Segue
`HANDOFF_LINUX_sera17_IMMAGINE_CONFERMATA_FRONTIERA_CHIAVE.md`. **File nuovo, non modifica nulla.**

## 0. In una riga
Ho reversato il **key-load dell'ACR**: non esiste alcuna derivazione software della chiave, nessuna lettura del
kdfSalt, nessuna selezione per-falcon. La chiave CMAC e i subkey sono **interamente HW** (SCP, esposti da `cxset`
in modo HS). Questo rende il fallimento del PMU un **paradosso netto** → ipotesi forte: **e0699 è firmata in un
dominio-chiave diverso da quello che lo SCP del SEC2-ACR produce** (il PMU ha un bootstrap/chiave propri).

## 1. Reverse del path chiave (acr_gp107.plain.asm) — FATTO
- Le uniche istruzioni SCP crypto in TUTTO l'ACR (6676 righe) sono: `cxset 0x2` all'HS-entry (0x24), i loop CMAC
  (cmac_block 0xb54, finalize 0xe61-0xea4, dup 0x189c) e la routine di azzeramento registri (0x24f2, 8× `scp_xor`).
- **Nessun load software della chiave**: ccr3 (chiave AES del CMAC) e ccr0/ccr5 (subkey prod/debug usati nel
  finalize) **non vengono mai caricati da DMEM/registri** nel codice. Sono residenti nell'HW SCP, esposti dalla
  modalità HS (`cxset`). Il loop fa solo streaming dei blocchi ucode attraverso l'AES (`xdst`→`scp_encrypt`→`xor`).
- **kdfSalt MAI letto**: ricerca di letture a offset `0xb0` della firma = **zero**. L'ACR legge della firma solo
  `0x4c`(bVersioning) `0x50`(version) `0x54`(depMapCount) `0x58`(depMap) e la coda LSB `0xc0..0xcc`
  (off_img/ucode_size/data_size/bl_code_size). Conferma piena di sera-15.
- **Selezione chiave per-falcon: assente**. Gli unici `iowr` dell'ACR (0x11ce/0x11d1/0x1205) gestiscono reset/scrub
  dei falcon target (registri 0xd000-0xe100), non la chiave. Niente falconId/engine scritto allo SCP per il CMAC.
- Finalize (0xe42-0xeb0): appende `[version XOR falcon_id, 0,0,0]`, AES finale con subkey **prod=ccr0** / **debug=ccr5**
  (scelta dal byte `D[0x301]`), poi `memcmp(risultato@0xf00, firma+0x00, 0x10)`. Per il **PMU falcon_id=0 ⇒ lo XOR è
  un NO-OP**: il path del PMU è il più semplice di tutti.

## 2. Il paradosso, ora airtight
Confronto firme (tutte 192B, LSF_UCODE_DESC_V2):
| falcon | falconId | bVers | version | depMap | kdfSalt | esito HW |
|---|---|---|---|---|---|---|
| FECS | 2 | 1 | 2 | 0 | b4c231e9 | **PASSA** |
| GPCCS | 3 | 1 | 2 | 0 | b5c231e9 | **PASSA** |
| SEC2 | 7 | 1 | 1 | 7 | b1c231e9 | **PASSA** |
| **PMU e0699** | 0 | 1 | 2 | 0 | b6c231e9 | **0x0b** |

FECS/GPCCS/PMU sono identici tranne `falconId` (XOR no-op per PMU) e `kdfSalt` (non letto). Stesso ACR, stesso
meccanismo, **stessa chiave HW SCP del SEC2** (l'ACR gira sul SEC2 e verifica tutti). Immagine (e1505/e1882) e firma
(e0699) sono confermate la coppia GP107 (sera-17). Geometria/builder corretti (VAL-FECS + FECS/SEC2 passano).
⇒ **Con la chiave HW del SEC2, il CMAC-CODE di FECS/GPCCS/SEC2 combacia, quello del PMU no.** L'unica spiegazione
coerente: **i prdKeys di e0699 sono stati calcolati con una chiave DIVERSA** da quella che lo SCP del SEC2 usa a
runtime (oppure, meno probabile, la regione firmata del PMU non è `[off_img, +ucode_size)`).

## 3. IPOTESI FORTE (strategica): il PMU ha un dominio-chiave / bootstrap PROPRIO
In Pascal l'ACR (HS) gira su un falcon host (qui il **SEC2**) e verifica+avvia i falcon LS. Se il PMU di GP10x è
inteso per essere portato LS da un **percorso diverso** (HS/ACR del PMU stesso, o una key-revision/engine-key del
PMU), allora NVIDIA firma il PMU con una chiave che **solo quel percorso** riproduce — non lo SCP del SEC2. Questo
spiega TUTTO: FECS/GPCCS/SEC2 (dominio SEC2) passano; il PMU (dominio proprio) no, pur con byte/firma/geometria
giusti. **Conseguenza**: provare a far verificare il PMU dall'ACR-SEC2 sarebbe architetturalmente sbagliato.
→ **Prossimo compito Linux**: nel blob RM, capire CHI porta LS il PMU su GP107 — è lo stesso `gp102_acr`/SEC2 che fa
FECS/GPCCS, o un `pmu`-specifico (es. `gp10x` PMU bootstrap, key-id/engine-sel diverso)? Cercare la sequenza di boot
LS di RM (`kgspBoot`/`acrBootstrap`/`flcnBootstrap...PMU`) e se il PMU usa un **key-index/engine SCP** diverso
(l'HW SCP può avere più domini-chiave). Se sì, l'approccio va cambiato (bootstrap PMU-nativo, non via SEC2-ACR).

## 4. Matrice di test per il MAC (se vuole escludere la pista "regione", comunque utile)
Finora provati solo: regione CODE `[0:0x2b00]` (base) e `[0:0x2a00]` (C1) → 0x0b; `[0x100:0x2b00]` (C2) → WPR
rifiutato. **Non** ancora provati (byte immagine invariati, cambia solo `ucode_size`/`data_size` nella coda LSB):
1. **ucode_size = 0x3b00** (bl+code+**data** insieme, cioè tutta la regione utile) — e1505.
2. **ucode_size = 0x4300** (TUTTA l'immagine, inclusi gli 0x800 di coda dopo 0x3b00).
3. Confronto contro **firma+0x10** (prd1) invece di +0x00, nel caso prd0/prd1 fossero prod/debug e non CODE/DATA.
4. Toggle del byte prod/debug `D[0x301]` (se accessibile dal kext) per forzare il subkey ccr5 invece di ccr0.
Se una di queste **cambia** mbox0 (≠0x0b o PC≠0x1336) → la pista è la regione/offset, non la chiave. Se restano
tutte 0x0b → rafforza §3 (dominio-chiave separato).

## 5. Cosa NON è il problema (escluso staticamente, con prove)
Immagine (selettore+kdf, nessuna 3ª), firma (selettore k699, tutte le 8 provate), versioning (tutte bVers=1 v2 come
FECS), falcon_id XOR (no-op per id0), builder/geometria (FECS/SEC2 passano col medesimo builder), kdfSalt (mai letto),
derivazione chiave software (inesistente), DMA/load (copia pura, VAL-FECS positivo).

## 6. Artefatti
- disasm `acr_gp107.plain.asm`: HS-entry 0x00-0x66, dispatcher 0x81d-0x940, verify() 0xb95-0xee0 (finalize+XOR a
  0xe5c), cmac_block 0xb54, main loop 0xc62-0xdd3, azzeramento SCP 0x24f2, iowr falcon 0x11ce-0x1205.
- `src/acr/costruisci_wpr_07.py` (coda LSB: campi [off_img,ucode_size,data_size,bl_size,...]).
- Script sera-17 in `scratchpad/` (emulatori selettori, estrazione bindata).

---
**TL;DR**: la chiave CMAC è 100% HW-SCP (nessun SW key-deriv, nessun kdfSalt, nessuna sel. per-falcon). Con quella
chiave FECS/GPCCS/SEC2 passano e il PMU no, pur con immagine/firma/geometria/versioning giusti e XOR no-op →
**e0699 appartiene a un dominio-chiave diverso dallo SCP del SEC2**. Ipotesi: il PMU va portato LS da un percorso
proprio, non dall'ACR del SEC2. Prossimo Linux: trovare nel blob chi fa il bootstrap LS del PMU di GP107 e con quale
key-index/engine. Per il Mac: matrice §4 (regioni 0x3b00/0x4300, firma+0x10, toggle prod/debug).
