#!/bin/bash
# Compila pascalctl 0.5 (ANALISI_15, fase 2). Uso: bash build_pascalctl_05.sh -> ./out_05/pascalctl
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_05"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_05.c" -o "$SRC/out_05/pascalctl"
codesign -s - -f "$SRC/out_05/pascalctl"
shasum -a 256 "$SRC/out_05/pascalctl"
