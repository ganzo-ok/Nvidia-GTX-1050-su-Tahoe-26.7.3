#!/bin/bash
# Compila pascalctl 0.10 (ANALISI_15, fase 2). Uso: bash build_pascalctl_10.sh -> ./out_10/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_10"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_10.c" -o "$SRC/out_10/pascalctl"
codesign -s - -f "$SRC/out_10/pascalctl"
shasum -a 256 "$SRC/out_10/pascalctl"
