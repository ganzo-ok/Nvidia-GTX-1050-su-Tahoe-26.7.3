#!/bin/bash
# Compila pascalctl 0.16 (ANALISI_16, fase 2). Uso: bash build_pascalctl_16.sh -> ./out_16/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_16"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_16.c" -o "$SRC/out_16/pascalctl"
codesign -s - -f "$SRC/out_16/pascalctl"
shasum -a 256 "$SRC/out_16/pascalctl"
