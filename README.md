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
| Contesto GR golden | ✅ Verificato (FECS/GPCCS avviati) |
| Libreria GPU (matrici, map, div, sqrt, exp2, log2) | ✅ Verificato bit a bit |
| Interfaccia C (`libpascalgpu.dylib`) | ✅ Verificato |
| Reset GPU senza riavvio | ✅ Verificato (~0,7 s) |
| Reclocking (frequenze > 607 MHz) | ❌ Bloccato (serve ucode PMU firmato NVIDIA) |
| Rendering 3D / Metal NVIDIA | ❌ Non iniziato |

**Non dichiarare che la GTX è usabile come acceleratore Metal su macOS.** Nessun driver Metal per Pascal è disponibile.

---

## Struttura del repository

```
PascalPost/
├── README.md              # Questo file
├── LICENSE                # Licenza del codice originale
├── CONTRIBUTING.md        # Regole per contributi
├── SECURITY.md            # Policy di sicurezza
├── .gitignore             # File da escludere
├── src/
│   ├── PascalPost/        # Sorgenti del kext (versioni PascalPost_NN.cpp)
│   ├── pascalctl/         # Tool da riga di comando (pascalctl_NN.c)
│   ├── acr/               # Tool per firmware ACR/WPR
│   └── gpu/               # Libreria GPU (Python e C)
├── docs/                  # Documentazione e analisi (file .md)
└── scripts/               # Script di build e installazione
```

---

## Cosa NON è incluso in questo repository

Per rispetto delle licenze e dei diritti di proprietà intellettuale, **non includere**:

- Firmware NVIDIA (cartella `firmware/`) — gli utenti devono ottenerlo da `linux-firmware` o dal driver NVIDIA ufficiale
- Driver proprietari NVIDIA per Linux (`.run`) — licenza proprietaria NVIDIA
- Binari compilati dei kext
- EFI complete (contengono kext di terze parti)
- Clone di NullMoth — link al repository originale: https://github.com/nullmoth/nvidia-macos-driver

---

## Requisiti hardware

- **Dell XPS 15 9560** (o compatibile)
- **NVIDIA GTX 1050 Mobile (GP107, `10de:1c8d`)**
- **macOS Tahoe 26.7.1**
- Chiavetta USB di test dedicata (non usare la chiavetta di sistema)

---

## Come compilare

### Prerequisiti

- Xcode completo (non bastano i Command Line Tools)
- Header del kernel di macOS
- Chiavetta USB formattata e montata

### Build del kext PascalPost

```bash
cd src/PascalPost
bash build_NN.sh   # dove NN è la versione desiderata (es. build_31.sh)
```

Il bundle risultante si trova in `src/PascalPost/out_NN/PascalPost.kext`.

### Build di pascalctl

```bash
cd src/pascalctl
# compilare secondo le istruzioni nel file sorgente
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