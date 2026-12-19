#!/bin/bash
# Compila pascalctl 0.3 (ANALISI_15, fase 2). Uso: bash build_pascalctl_03.sh -> ./out_03/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_03"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_03.c" -o "$SRC/out_03/pascalctl"
codesign -s - -f "$SRC/out_03/pascalctl"
shasum -a 256 "$SRC/out_03/pascalctl"
