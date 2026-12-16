#!/bin/bash
# compila la libreria C (out_05/libpascalgpu.dylib) e la prova del Test 45 (out_05/prova_c_01)
cd "$(dirname "$0")" || exit 1; mkdir -p out_05
xcrun clang -O2 -Wall -Wextra -ffp-contract=off -dynamiclib -framework IOKit -o out_05/libpascalgpu.dylib pascalgpu_c_01.c || exit 2
xcrun clang -O2 -Wall -ffp-contract=off -framework IOKit -o out_05/prova_c_01 prova_c_01.c pascalgpu_c_01.c rif_01.c rif_02.c || exit 3
shasum -a 256 out_05/libpascalgpu.dylib out_05/prova_c_01 out_04/pg_kernel_01.h
