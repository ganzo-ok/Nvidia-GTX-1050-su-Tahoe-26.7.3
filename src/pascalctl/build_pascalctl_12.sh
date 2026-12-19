#!/bin/bash
# Compila pascalctl 0.12 (ANALISI_15, fase 2). Uso: bash build_pascalctl_12.sh -> ./out_12/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_12"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_12.c" -o "$SRC/out_12/pascalctl"
codesign -s - -f "$SRC/out_12/pascalctl"
shasum -a 256 "$SRC/out_12/pascalctl"
