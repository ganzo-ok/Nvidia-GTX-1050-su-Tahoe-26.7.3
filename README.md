# PascalPost – Driver sperimentale per NVIDIA GTX 1050 Mobile (GP107) su macOS

**Progetto personale, non commerciale.**  
Hardware di riferimento: **Dell XPS 15 9560** con **GTX 1050 Mobile (GP107, PCI `10de:1c8d`)** e **macOS Tahoe 26.7.1**.  
La **HD 630** gestisce il display; la NVIDIA è usata come acceleratore di calcolo offload (stile PRIME).

---

## Stato del progetto

| Componente | Stato |
|------------|-------|
| Visibilità PCI della GTX | ✅ Verificato |
| POST / DEVINIT della GPU | ✅ Verificato (33 ms, 4096 MB VRAM) |
| Letture BAR1 / VRAM | ✅ Verificato |
| Copy engine (LCE2) | ✅ Verificato (copia VRAM, DMA RAM↔VRAM) |
| Motore GR (compute) | ✅ Verificato (programmi compute, 16384 thread) |
| Contesto GR golden | ✅ Verificato (FECS/GPCCS avviati; FASE C golden ctx GP107 in coda) |
| Secure boot SEC2-RTOS (LS mode) | ✅ Verificato (`loader_config_v1` 56 B → FECS+GPCCS `LSMODE=1`, `sctl=0x7021`) |
| Pipeline COMPUTE (Ramo B LS) | ✅ Verificato (discovery FECS = `nouveau` GP107: `ctx 0x62400`, `zcull 0x50400`, `pm 0x1d00`; 2 GPC / 5 TPC) |
| Libreria GPU (matrici, map, div, sqrt, exp2, log2) | ✅ Verificato bit a bit |
| Interfaccia C (`libpascalgpu.dylib` / `pascalgpu_c`) | ✅ Verificato |
| Reset GPU senza riavvio | ✅ Verificato (~0,7 s) |
| Reclocking (frequenze > 607 MHz) | ❌ Bloccato (`0x137000=0xbadf5040` anche in LS completo; gate = PRIV ring, non solo secure-boot) |
| Rendering 3D / Metal NVIDIA | ❌ Non iniziato |

**Non dichiarare che la GTX è usabile come acceleratore Metal su macOS.** Nessun driver Metal per Pascal è disponibile.

---

## Struttura del repository

```
PascalPost/
├── README.md              # Questo file
├── README_EN.md           # Versione inglese
├── LICENSE                # Licenza MIT (codice originale)
├── CONTRIBUTING.md        # Regole per contributi
├── SECURITY.md            # Policy di sicurezza
├── .gitignore             # File da escludere
├── src/
│   ├── PascalPost/        # Kext principale v1.0–0.81 (PascalPost_NN.cpp, Info_NN.plist, build_NN.sh)
│   ├── PascalProbe/       # Kext diagnostico (probe PCI, VBIOS, performance)
│   ├── pascalctl/         # Tool CLI v1–29 (pascalctl_NN.c, build_pascalctl_NN.sh)
│   ├── acr/               # Tool ACR/WPR/PMU (costruisci_wpr_01–11, genera_*)
│   ├── gpu/               # Libreria GPU (Python + C: pascalgpu_c_01–03, test CPU/GPU)
│   ├── hd630/             # Tool misura Intel HD 630 (Swift)
│   ├── lavori/            # Utility varie (logistica, clock, verifica)
│   └── USBMap/            # Mappe porte USB (UTBMap kext)
├── docs/                  # Analisi tecniche (ANALISI_27–46, USB_01)
└── scripts/               # Script di build e installazione
```

---

## Cosa NON è incluso in questo repository

Per rispetto delle licenze e dei diritti di proprietà intellettuale, **non includere**:

- Firmware NVIDIA (cartella `firmware/`) — gli utenti devono ottenerlo da `linux-firmware` o dal driver NVIDIA ufficiale
- Driver proprietari NVIDIA per Linux (`.run`) — licenza proprietaria NVIDIA
- Binari compilati dei kext (`*.kext`, cartelle `out_*/`)
- EFI complete (contengono kext di terze parti)
- Clone di NullMoth — link al repository originale: https://github.com/nullmoth/nvidia-macos-driver

---

## Requisiti hardware

- **Dell XPS 15 9560** (o compatibile)
- **NVIDIA GTX 1050 Mobile (GP107, `10de:1c8d`)**
- **macOS Tahoe 26.7.1**
- Chiavetta USB di test dedicata (non usare la chiavetta di sistema)
- Xcode completo (non bastano i Command Line Tools)

---

## Come compilare

### Prerequisiti

- Xcode completo (non bastano i Command Line Tools)
- Header del kernel di macOS
- Chiavetta USB formattata e montata
- Firmware NVIDIA da `linux-firmware` (vedi sotto)

### Build del kext PascalPost (v1.0–0.81)

```bash
cd src/PascalPost
bash build_NN.sh   # dove NN è la versione desiderata (es. build_55.sh, build_81.sh)
```

Il bundle risultante si trova in `src/PascalPost/out_NN/PascalPost.kext`.

**Nota firmware**: gli script `build_60.sh`–`build_81.sh` (oltre a quelli precedenti che caricano lo scrubber) richiedono il firmware esterno `scrubber.bin` (`nvidia/gp102/nvdec/scrubber.bin` da `linux-firmware`) e il relativo file SHA-256 (`SHA256_01.txt`). Non sono inclusi nel repository per motivi di licenza. Impostare `FW_PATH` e `FW_SHA_LIST` se non nei percorsi di default:

```bash
FW_PATH=/percorso/a/scrubber.bin FW_SHA_LIST=/percorso/a/SHA256_01.txt bash build_81.sh
```

### Build di pascalctl

```bash
cd src/pascalctl
# Ogni versione ha il suo build script: build_pascalctl_NN.sh
bash build_pascalctl_29.sh
```

### Tool ACR/WPR

```bash
cd src/acr
python3 costruisci_wpr_09_preimage.py    # esempio
python3 genera_compute_01.py             # genera header GR compute
```

### Libreria GPU (C)

```bash
cd src/gpu
bash build_c_03.sh
# Produce libpascalgpu.dylib e header
```

---

## Come installare (solo per test)

**Attenzione:** installare kext di terze parti può causare kernel panic. Procedere solo su macchine di test e con backup recente.

1. Montare la EFI della chiavetta di test
2. Copiare il bundle `PascalPost.kext` in `EFI/OC/Kexts/`
3. Aggiornare `config.plist` con `plutil -lint` per validare
4. Avviare dalla chiavetta di test
5. Usare `sudo pascalctl test <nome>` per eseguire i test uno alla volta

---

## Regole operative

- Test solo sull'hardware di riferimento (XPS 9560 + GTX 1050)
- Non modificare la EFI interna del disco (`OC_EFI`)
- Non toccare la chiavetta di sistema ("Chiavetta funzionante Touchscreen")
- Ogni revisione del codice salva come nuovo file con suffisso `_NN`
- Prima di modificare la chiavetta USB: backup, hash e snapshot
- **Prima di ogni push**: verificare checklist pulizia (no kext compilati, no firmware, no percorsi locali, no documenti interni)

---

## Licenza del codice originale

Il codice sorgente originale di questo progetto è rilasciato sotto **MIT License** (vedi `LICENSE`).

Il firmware NVIDIA e i driver proprietari restano di proprietà di NVIDIA e non sono inclusi.

NullMoth è sotto licenza **PolyForm Noncommercial** (uso personale, non commerciale).

---

## Disclaimer

Questo progetto è sperimentale. L'autore non si assume responsabilità per danni hardware, perdita di dati o malfunzionamenti derivanti dall'uso di questo codice. L'uso è a rischio dell'utente.

---

## Contatti e contributi

Vedi `CONTRIBUTING.md` per le regole di contribuzione e `SECURITY.md` per la policy di sicurezza.