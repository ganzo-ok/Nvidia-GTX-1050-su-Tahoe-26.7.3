#!/bin/bash
# compila la libreria C (out_06/libpascalgpu.dylib) e la prove del Test 45 (seconda parte) (out_06/prova_c_01)
cd "$(dirname "$0")" || exit 1; mkdir -p out_06
xcrun clang -O2 -Wall -Wextra -ffp-contract=off -dynamiclib -framework IOKit -o out_06/libpascalgpu.dylib pascalgpu_c_02.c || exit 2
xcrun clang -O2 -Wall -ffp-contract=off -framework IOKit -o out_06/prova_c_01 prova_c_01.c pascalgpu_c_02.c rif_01.c rif_02.c || exit 3
xcrun clang -O2 -Wall -ffp-contract=off -framework IOKit -o out_06/prova_c_02 prova_c_02.c pascalgpu_c_02.c rif_01.c rif_02.c || exit 4
shasum -a 256 out_06/libpascalgpu.dylib out_06/prova_c_01 out_06/prova_c_02 out_04/pg_kernel_02.h
