#!/bin/bash
# Compila pascalctl 0.9 (ANALISI_15, fase 2). Uso: bash build_pascalctl_09.sh -> ./out_09/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_09"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_09.c" -o "$SRC/out_09/pascalctl"
codesign -s - -f "$SRC/out_09/pascalctl"
shasum -a 256 "$SRC/out_09/pascalctl"
