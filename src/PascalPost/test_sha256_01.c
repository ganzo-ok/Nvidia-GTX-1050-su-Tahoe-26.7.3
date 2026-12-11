// Verifica di sha256_01.h in spazio utente: stampa lo SHA-256 dei file passati (confronto con shasum).
#include <stdio.h>
#include <stdlib.h>
#include "sha256_01.h"
int main(int argc, char **argv) {
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb"); if (!f) return 1;
        Sha256 s; sha256Init(&s); uint8_t b[4096]; size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) sha256Update(&s, b, n);
        fclose(f); uint8_t o[32]; sha256Final(&s, o);
        for (int i = 0; i < 32; i++) printf("%02x", o[i]); printf("  %s\n", argv[a]);
    }
    return 0;
}
