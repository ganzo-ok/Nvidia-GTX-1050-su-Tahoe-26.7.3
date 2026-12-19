#!/bin/bash
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_24"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_24.c" -o "$SRC/out_24/pascalctl"
codesign -s - -f "$SRC/out_24/pascalctl"
shasum -a 256 "$SRC/out_24/pascalctl"
