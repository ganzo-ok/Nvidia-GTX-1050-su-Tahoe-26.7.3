# PascalPost – Experimental Driver for NVIDIA GTX 1050 Mobile (GP107) on macOS

**Personal project, non-commercial.**  
Reference hardware: **Dell XPS 15 9560** with **NVIDIA GTX 1050 Mobile (GP107, PCI `10de:1c8d`)** and **macOS Tahoe 26.7.1**.  
The **Intel HD 630** handles the display; the NVIDIA GPU is used as a compute offload accelerator (PRIME-style).

---

## Project Status

| Component | Status |
|-----------|--------|
| GTX PCI visibility | ✅ Verified |
| POST / DEVINIT of the GPU | ✅ Verified (33 ms, 4096 MB VRAM) |
| BAR1 / VRAM reads | ✅ Verified |
| Copy engine (LCE2) | ✅ Verified (VRAM copy, DMA RAM↔VRAM) |
| GR engine (compute) | ✅ Verified (compute programs, 16384 threads) |
| GR golden context | ✅ Verified (FECS/GPCCS started) |
| GPU library (matrices, map, div, sqrt, exp2, log2) | ✅ Verified bit-exact |
| C interface (`libpascalgpu.dylib` / `pascalgpu_c`) | ✅ Verified |
| GPU reset without reboot | ✅ Verified (~0.7 s) |
| Reclocking (frequencies > 607 MHz) | ❌ Blocked (requires NVIDIA-signed PMU ucode) |
| 3D rendering / NVIDIA Metal | ❌ Not started |

**Do not claim the GTX is usable as a Metal accelerator on macOS.** No Metal driver for Pascal is available.

---

## Repository Structure

```
PascalPost/
├── README.md              # Italian version
├── README_EN.md           # English version (this file)
├── LICENSE                # MIT License for original code
├── CONTRIBUTING.md        # Contribution rules
├── SECURITY.md            # Security policy
├── .gitignore             # Files to exclude
├── src/
│   ├── PascalPost/        # Main kext v1.0–0.55 (PascalPost_NN.cpp, Info_NN.plist, build_NN.sh)
│   ├── PascalProbe/       # Diagnostic kext (PCI probe, VBIOS, performance)
│   ├── pascalctl/         # CLI tool v1–21 (pascalctl_NN.c, build_pascalctl_NN.sh)
│   ├── acr/               # ACR/WPR/PMU tools (costruisci_wpr_01–11, genera_*)
│   ├── gpu/               # GPU library (Python + C: pascalgpu_c_01–03, CPU/GPU tests)
│   ├── hd630/             # Intel HD 630 measurement tool (Swift)
│   ├── lavori/            # Various utilities (logistics, clock, verification)
│   └── USBMap/            # USB port maps (UTBMap kext)
├── docs/                  # Technical analyses (ANALISI_27–45, USB_01)
└── scripts/               # Build and install scripts
```

---

## What is NOT included in this repository

To respect licenses and intellectual property rights, **do not include**:

- NVIDIA firmware (`firmware/` folder) — users must obtain it from `linux-firmware` or the official NVIDIA driver
- Proprietary NVIDIA Linux drivers (`.run`) — NVIDIA proprietary license
- Compiled kext binaries (`*.kext`, `out_*/` folders)
- Complete EFI images (contain third-party kexts)
- NullMoth clone — link to the original repository: https://github.com/nullmoth/nvidia-macos-driver

---

## Hardware Requirements

- **Dell XPS 15 9560** (or compatible)
- **NVIDIA GTX 1050 Mobile (GP107, `10de:1c8d`)**
- **macOS Tahoe 26.7.1**
- Dedicated test USB drive (do not use the system drive)
- Full Xcode (Command Line Tools are not enough)

---

## How to Build

### Prerequisites

- Full Xcode (Command Line Tools are not enough)
- macOS kernel headers
- Formatted and mounted test USB drive
- NVIDIA firmware from `linux-firmware` (see below)

### Build PascalPost Kext (v1.0–0.55)

```bash
cd src/PascalPost
bash build_NN.sh   # where NN is the desired version (e.g. build_31.sh, build_55.sh)
```

The resulting bundle is in `src/PascalPost/out_NN/PascalPost.kext`.

**Firmware note**: scripts `build_24.sh`, `build_30.sh`, `build_34.sh`, `build_41.sh`, `build_51.sh` require the `scrubber.bin` firmware (gp102/nvdec/scrubber.bin from `linux-firmware`). Set `FW_PATH` if not in default location:

```bash
FW_PATH=/path/to/scrubber.bin bash build_51.sh
```

### Build pascalctl

```bash
cd src/pascalctl
# Each version has its own build script: build_pascalctl_NN.sh
bash build_pascalctl_21.sh
```

### ACR/WPR Tools

```bash
cd src/acr
python3 costruisci_wpr_09_preimage.py    # example
python3 genera_compute_01.py             # generates GR compute header
```

### GPU Library (C)

```bash
cd src/gpu
bash build_c_03.sh
# Produces libpascalgpu.dylib and headers
```

---

## How to Install (for testing only)

**Warning:** Installing third-party kexts can cause kernel panics. Proceed only on test machines with a recent backup.

1. Mount the EFI of the test USB drive
2. Copy the `PascalPost.kext` bundle to `EFI/OC/Kexts/`
3. Update `config.plist` and validate with `plutil -lint`
4. Boot from the test USB drive
5. Use `sudo pascalctl test <name>` to run tests one at a time

---

## Operational Rules

- Test only on reference hardware (XPS 9560 + GTX 1050)
- Do not modify the internal disk EFI (`OC_EFI`)
- Do not touch the system drive ("Chiavetta funzionante Touchscreen")
- Every code revision saved as a new file with `_NN` suffix
- Before modifying the USB drive: backup, hash, and snapshot
- **Before every push**: verify cleanup checklist (no compiled kexts, no firmware, no local paths, no internal docs)

---

## License for Original Code

The original source code of this project is released under the **MIT License** (see `LICENSE`).

NVIDIA firmware and proprietary drivers remain property of NVIDIA and are not included.

NullMoth is under **PolyForm Noncommercial** license (personal use, non-commercial).

---

## Disclaimer

This project is experimental. The author assumes no responsibility for hardware damage, data loss, or malfunctions resulting from the use of this code. Use is at the user's own risk.

---

## Contacts and Contributions

See `CONTRIBUTING.md` for contribution rules and `SECURITY.md` for the security policy.