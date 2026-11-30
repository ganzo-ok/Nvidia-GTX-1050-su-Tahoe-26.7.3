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
| C interface (`libpascalgpu.dylib`) | ✅ Verified |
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
├── LICENSE                # License for original code
├── CONTRIBUTING.md        # Contribution rules
├── SECURITY.md            # Security policy
├── .gitignore             # Files to exclude
├── src/
│   ├── PascalPost/        # Kext sources (PascalPost_NN.cpp versions)
│   ├── pascalctl/         # Command-line tool (pascalctl_NN.c)
│   ├── acr/               # ACR/WPR firmware tools
│   └── gpu/               # GPU library (Python and C)
├── docs/                  # Documentation and analysis (.md files)
└── scripts/               # Build and install scripts
```

---

## What is NOT included in this repository

To respect licenses and intellectual property rights, **do not include**:

- NVIDIA firmware (`firmware/` folder) — users must obtain it from `linux-firmware` or the official NVIDIA driver
- Proprietary NVIDIA Linux drivers (`.run`) — NVIDIA proprietary license
- Compiled kext binaries
- Complete EFI images (contain third-party kexts)
- NullMoth clone — link to the original repository: https://github.com/nullmoth/nvidia-macos-driver

---

## Hardware Requirements

- **Dell XPS 15 9560** (or compatible)
- **NVIDIA GTX 1050 Mobile (GP107, `10de:1c8d`)**
- **macOS Tahoe 26.7.1**
- Dedicated test USB drive (do not use the system drive)

---

## How to Build

### Prerequisites

- Full Xcode (Command Line Tools are not enough)
- macOS kernel headers
- Formatted and mounted test USB drive

### Build PascalPost Kext

```bash
cd src/PascalPost
bash build_NN.sh   # where NN is the desired version (e.g. build_31.sh)
```

The resulting bundle is in `src/PascalPost/out_NN/PascalPost.kext`.

### Build pascalctl

```bash
cd src/pascalctl
# compile according to instructions in the source file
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