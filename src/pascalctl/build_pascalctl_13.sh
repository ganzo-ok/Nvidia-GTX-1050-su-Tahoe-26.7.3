#!/bin/bash
# Compila pascalctl 0.13 (ANALISI_15, fase 2). Uso: bash build_pascalctl_13.sh -> ./out_13/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_13"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_13.c" -o "$SRC/out_13/pascalctl"
codesign -s - -f "$SRC/out_13/pascalctl"
shasum -a 256 "$SRC/out_13/pascalctl"
