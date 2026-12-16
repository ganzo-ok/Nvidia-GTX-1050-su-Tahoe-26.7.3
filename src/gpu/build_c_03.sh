#!/bin/bash
# rev. 03 (exp2/log2): compila la libreria C (out_07/libpascalgpu.dylib) e le prove del Test 49 (out_07/prova_c_03, prova_c_02)
cd "$(dirname "$0")" || exit 1; mkdir -p out_07
xcrun clang -O2 -Wall -Wextra -ffp-contract=off -dynamiclib -framework IOKit -o out_07/libpascalgpu.dylib pascalgpu_c_03.c || exit 2
xcrun clang -O2 -Wall -ffp-contract=off -framework IOKit -o out_07/prova_c_03 prova_c_03.c pascalgpu_c_03.c rif_01.c rif_02.c || exit 3
xcrun clang -O2 -Wall -ffp-contract=off -framework IOKit -o out_07/prova_c_02 prova_c_02.c pascalgpu_c_03.c rif_01.c rif_02.c || exit 4
shasum -a 256 out_07/libpascalgpu.dylib out_07/prova_c_03 out_07/prova_c_02 out_04/pg_kernel_03.h
