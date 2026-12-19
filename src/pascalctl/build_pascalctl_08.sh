#!/bin/bash
# Compila pascalctl 0.8 (ANALISI_15, fase 2). Uso: bash build_pascalctl_08.sh -> ./out_08/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_08"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_08.c" -o "$SRC/out_08/pascalctl"
codesign -s - -f "$SRC/out_08/pascalctl"
shasum -a 256 "$SRC/out_08/pascalctl"
