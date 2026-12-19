#!/bin/bash
# Compila pascalctl 0.1 (ANALISI_14, fase 1). Uso: bash build_pascalctl_01.sh -> ./out_01/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_01"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_01.c" -o "$SRC/out_01/pascalctl"
codesign -s - -f "$SRC/out_01/pascalctl"
shasum -a 256 "$SRC/out_01/pascalctl"
