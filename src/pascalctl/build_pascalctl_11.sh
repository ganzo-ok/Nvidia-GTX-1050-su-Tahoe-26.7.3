#!/bin/bash
# Compila pascalctl 0.11 (ANALISI_15, fase 2). Uso: bash build_pascalctl_11.sh -> ./out_11/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_11"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_11.c" -o "$SRC/out_11/pascalctl"
codesign -s - -f "$SRC/out_11/pascalctl"
shasum -a 256 "$SRC/out_11/pascalctl"
