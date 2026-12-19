#!/bin/bash
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$SRC/out_27"
xcrun clang -O2 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=14.0 \
  -framework IOKit -framework CoreFoundation "$SRC/pascalctl_27.c" -o "$SRC/out_27/pascalctl"
codesign -s - -f "$SRC/out_27/pascalctl"
shasum -a 256 "$SRC/out_27/pascalctl"
