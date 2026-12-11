// verifica l'uscita di crea_logistica_01.py: uscita.bin giri [ogni]  (1 thread ogni <ogni>); compilare: clang -O2 -mfma
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v) {
    if (c < 3) return 2;
    FILE *f = fopen(v[1], "rb"); static uint32_t b[(0x40000 + 0x1000) / 4];
    if (!f || fread(b, 1, sizeof b, f) != sizeof b) { puts("lettura fallita"); return 2; }
    long giri = strtol(v[2], 0, 0), step = c > 3 ? strtol(v[3], 0, 0) : 1, good = 0, bad = 0, g = 0;
    for (long i = 0; i < 65536; i += step) {
        float x = (float)((double)(i + 1) / 65537.0);
        for (long k = 0; k < giri * 16; k++) x = fmaf(fmaf(x, -x, x), 3.9f, 0.0f);
        uint32_t w; memcpy(&w, &x, 4);
        if (b[i] == w) good++; else { if (bad++ < 4) printf("thread %ld: GPU %08x CPU %08x\n", i, b[i], w); }
    }
    for (long i = 65536; i < 65536 + 1024; i++) if (b[i] != 0xdeadbeef) g++;
    long nw = 0; for (long i = 0; i < 65536; i++) if (b[i] == 0xdeadbeef) nw++;
    printf("thread verificati %ld: giusti %ld, sbagliati %ld; non scritti in tutto %ld; guardia cambiata %ld\n", good + bad, good, bad, nw, g);
    return bad || nw || g;
}
