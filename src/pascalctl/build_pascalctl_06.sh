#!/bin/bash
# Compila pascalctl 0.6 (ANALISI_15, fase 2). Uso: bash build_pascalctl_06.sh -> ./out_06/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_06"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_06.c" -o "$SRC/out_06/pascalctl"
codesign -s - -f "$SRC/out_06/pascalctl"
shasum -a 256 "$SRC/out_06/pascalctl"
