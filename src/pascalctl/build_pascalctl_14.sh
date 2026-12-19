#!/bin/bash
# Compila pascalctl 0.14 (ANALISI_15, fase 2). Uso: bash build_pascalctl_14.sh -> ./out_14/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_14"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_14.c" -o "$SRC/out_14/pascalctl"
codesign -s - -f "$SRC/out_14/pascalctl"
shasum -a 256 "$SRC/out_14/pascalctl"
