# ANALISI 46 — Ramo B (SEC2-RTOS), avvio FECS/GPCCS in LS e verifica pipeline COMPUTE (GP107)

Riepilogo tecnico verificato su hardware (**Dell XPS 15 9560**, **NVIDIA GTX 1050 Mobile GP107 `10de:1c8d`**, **macOS Tahoe**) con `PascalPost` `0.75.0`–`0.81.0` e `pascalctl` `0.28`–`0.29`.

---

## 1. Catena risolutiva (TEST 95 → TEST 99)

| Versione | Test | Modifica chiave | Esito hardware |
|----------|------|-----------------|----------------|
| `0.75.0` | TEST 95 | Fix CMAC nel tail LSB di FECS: `data_size` corretto da `0xa00` a `0xb00` (`app_size(0x6500) + bootloader_size(0x100) - ucode_size(0x5b00)`) | Errore ACR `0x0b` (`ACR_ERROR_LS_SIG_VERIF_FAIL`) eliminato |
| `0.76.0` | TEST 97 | Ramo B opzione `(i)` dietro bit `acr-cfg` `0x40000`: avvio SEC2-RTOS senza args, handshake `INIT` su msgq, invio `BOOTSTRAP_FALCON` a FECS (id=2) e GPCCS (id=3) | Spin iniziale a `0xff1a`, nessun `INIT` ricevuto |
| `0.77.0` / `0.78.0` | TEST 98 | Diagnostica descrittore/FBIF (`0x618`/`0x624`/`0x0a4`/`0x04c`), cap ioctl `acr-cfg` alzato a `0xfffff` | Fix `transcfg(6)` inefficace; `dmafault 0x04c` con byte basso `0x3` |
| `0.79.0` | **TEST 99** | **Fix causa radice**: l'immagine SEC2 v0 (`@0xfe00`) richiede il descrittore **`loader_config_v1` (56 B)** con basi fisiche assolute `aWpr + offset`, non `flcn_bl_dmem_desc_v2` (84 B) | **RISOLUTIVO**: `gotmsg=Yes`, `queues=INIT`, `dmafault-04c` byte basso `0`, **FECS e GPCCS in LS mode (`LSMODE=1`, `sctl=0x7021`)** |

---

## 2. Pipeline COMPUTE viva dallo stato LS (TEST 100 — `PascalPost 0.80.0`)

Eseguito con `acr-cfg = 0x703f8` (`0x701f8 | 0x200`), metodo `grUpRamoB()`, senza reset GR né re-bootstrap (LS preservato):

- **Prerequisiti LS**:
  - `PS-acr-t97-fecs-boot = OK`, `ls = Yes`, `sctl = 0x00007021` (`LSMODE = 1`)
  - `PS-acr-t97-gpccs-boot = OK`, `ls = Yes`, `sctl = 0x00007021` (`LSMODE = 1`)
  - `PS-acr-b-gotmsg = Yes`, `PS-acr-t97-queues = INIT`
- **FASE A (init PGRAPH)**:
  - `PS-t100-400700 = 0x00000000` (GR idle)
- **FASE B (`falcon_start` FECS/GPCCS)**:
  - `fecs-cpuctl`: `0x50` → `0x60`
  - `gpccs-cpuctl`: `0x50` → `0x60`
  - `PS-t100-409800 = 0x00000001` (FECS ready)
- **Metodi FECS (discovery)**:
  - `PS-t100-size-ctx   = 0x00062400` (402 432 B)
  - `PS-t100-size-zcull = 0x00050400` (328 704 B)
  - `PS-t100-size-pm    = 0x00001d00` (7 424 B)
  - `PS-t100-same-as-nouveau = Yes` (corrispondenza esatta con traccia `nouveau` GP107)
- **Topologia GR / Floorsweep**:
  - `0x409604 = 0x02020002` (2 GPC, `topologia-ok = 1`)
  - `0x502608 = 0x00040002` (GPC0: 2 TPC)
  - `0x50a608 = 0x00040003` (GPC1: 3 TPC)
  - Totale: **5 TPC** (coerente con GTX 1050 Mobile, 640 core)
  - `0x022430 = 0x2`, `0x022438 = 0x2`
  - VID PWM leggibili: `0x020340 = 0xa0`, `0x020344 = 0x40`

### Verifica clock-tree a secure-boot completo
Anche con FECS/GPCCS in LS mode completo, i registri clock restano protetti:
- `0x137000`, `0x137004`, `0x13701c`, `0x13703c`, `0x137250` = `0xbadf5040`
- `0x13702c` = `0x00000000`

Questo confuta l'ipotesi che il blocco dei registri clock dipendesse dal mancato secure-boot.

---

## 3. Diagnostica PRIV ring e `ppc_mask` (TEST 101 — `PascalPost 0.81.0`)

Eseguito in sola lettura con `acr-cfg = 0x707f8` (`0x703f8 | 0x400`), metodo `clockGateDiag()`, nessuna scrittura al clock-tree:

- **Non-regressione COMPUTE**: `PS-t100-same-as-nouveau = Yes`, `size-ctx = 0x00062400`.
- **Conferma gate clock = PRIV ring**: `0x137000 = 0xbadf5040`.
- **Fault capture PRIV ring latchati**:
  - HUB0: `0x122120 = 0x004041e0` (PGRAPH host), `0x122124 = 0x00000000`, `0x122128 = 0x1b408201`
  - GPC0: `0x128120 = 0x00419d74` (GPCCS), `0x128124 = 0x00000000`, `0x128128 = 0x1840820d`
- **Stato init PRIV ring (parziale)**:
  - `0x122310 = 0x78`, `0x12232c = 0x400`, `0x122330 = 0x1000`, `0x122334 = 0x2000`, `0x122348 = 0x1000`
  - Interrupt / NR: `0x121c58/5c = 0`, `0x121c70/74/78 = 0`
- **`ppc_mask`**:
  - GPC0 `0x500c08 = 0x00000000`
  - GPC1 `0x508c08 = 0x00000000`
  - Nessun PPC floorswept (`ppc_nr = 1`, `ppc_tpc_nr = {2, 3}`).

---

## 4. Prossimi passi

1. **FASE C — Golden context**: integrazione delle tabelle `grctx` GP107 per completare l'inizializzazione del contesto grafico/compute sullo stato LS.
2. **Analisi PRIV ring**: confronto dei registri `0x122310..0x122348` con la sequenza di inizializzazione `gf100_privring_init` per chiarire il gate di `0x137000`.
