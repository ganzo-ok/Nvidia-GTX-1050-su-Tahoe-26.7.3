#!/bin/bash
# Compila pascalctl 0.7 (ANALISI_15, fase 2). Uso: bash build_pascalctl_07.sh -> ./out_07/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_07"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_07.c" -o "$SRC/out_07/pascalctl"
codesign -s - -f "$SRC/out_07/pascalctl"
shasum -a 256 "$SRC/out_07/pascalctl"
