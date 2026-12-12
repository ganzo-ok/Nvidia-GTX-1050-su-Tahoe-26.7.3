#!/bin/bash
# NOTA: il firmware scrubber.bin (gp102/nvdec/scrubber.bin) va ottenuto da linux-firmware
# e non è incluso in questo repository per motivi di licenza.
# Questo script richiede il firmware esterno.

set -u
SRC=$(cd "$(dirname "$0")" && pwd)
OUT="$SRC/out_${v}"
NAME=PascalPost
mkdir -p "$OUT" || exit 1

SDK=$(xcrun --show-sdk-path) || { echo "xcrun non trovato: installa Xcode o 'xcode-select --install'"; exit 1; }
KHDR="$SDK/System/Library/Frameworks/Kernel.framework/Headers"
[ -d "$KHDR" ] || { echo "Header del kernel mancanti in $KHDR (serve l'SDK completo di Xcode)"; exit 1; }

CFLAGS=( -arch x86_64 -fapple-kext -mkernel -nostdinc -I"$KHDR"
  -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT
  -mmacosx-version-min=15.0 -g0
  -std=c++17 -fno-rtti -fno-exceptions -fno-builtin -fno-common
  -Wall -Wno-unused-parameter -Wno-inconsistent-missing-override -O2 )

# Firmware scrubber: l'utente deve fornire il percorso
FW_PATH="${FW_PATH:-$SRC/../../firmware/nvidia/gp102/nvdec/scrubber.bin}"
if [ ! -f "$FW_PATH" ]; then
  echo "ERRORE: firmware scrubber.bin non trovato in \$FW_PATH ($FW_PATH)"
  echo "Ottienilo da linux-firmware (nvidia/gp102/nvdec/scrubber.bin) e imposta FW_PATH"
  exit 1
fi

# Copia il firmware per la compilazione (non lo embeddiamo nel repo)
cp "$FW_PATH" "$OUT/scrubber.bin"
