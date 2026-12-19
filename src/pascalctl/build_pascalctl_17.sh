#!/bin/bash
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_17"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_17.c" -o "$SRC/out_17/pascalctl"
codesign -s - -f "$SRC/out_17/pascalctl"
shasum -a 256 "$SRC/out_17/pascalctl"
