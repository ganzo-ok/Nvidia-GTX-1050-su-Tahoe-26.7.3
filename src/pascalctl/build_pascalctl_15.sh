#!/bin/bash
# Compila pascalctl 0.15 (ANALISI_15, fase 2). Uso: bash build_pascalctl_15.sh -> ./out_15/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_15"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_15.c" -o "$SRC/out_15/pascalctl"
codesign -s - -f "$SRC/out_15/pascalctl"
shasum -a 256 "$SRC/out_15/pascalctl"
