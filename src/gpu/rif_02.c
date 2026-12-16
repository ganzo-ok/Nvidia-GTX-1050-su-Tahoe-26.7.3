// riferimenti CPU per il Test 43 (pascalgpu rev. 07). clang -O2 -ffp-contract=off -dynamiclib -o out_03/librif2.dylib rif_02.c
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static uint64_t st = 1;
static uint32_t lcg(void) { st = st * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(st >> 32); }
// valori con segno e esponente casuali in [2^e0, 2^e1)
void rif_casuali(float *o, long n, uint64_t seme, int e0, int e1, int segno) {
    st = seme;
    for (long i = 0; i < n; i++) { float m = 1.0f + (lcg() >> 8) * (1.0f / 16777216.0f); int e = e0 + (int)(lcg() % (uint32_t)(e1 - e0));
        float v = ldexpf(m, e); o[i] = (segno && (lcg() & 1)) ? -v : v; }
}
void rif_div(const float *a, const float *b, float *r, long n) { for (long i = 0; i < n; i++) r[i] = a[i] / b[i]; }
void rif_sqrt(const float *a, float *r, long n) { for (long i = 0; i < n; i++) r[i] = sqrtf(a[i]); }
void rif_exp2(const float *a, float *r, long n) { for (long i = 0; i < n; i++) r[i] = exp2f(a[i]); }
void rif_log2(const float *a, float *r, long n) { for (long i = 0; i < n; i++) r[i] = log2f(a[i]); }
void rif_minmaxabs(const float *a, const float *b, float *mn, float *mx, float *ab, long n) {
    for (long i = 0; i < n; i++) { mn[i] = fminf(a[i], b[i]); mx[i] = fmaxf(a[i], b[i]); ab[i] = fabsf(b[i] - a[i]); }
}
static int64_t ordine(float f) { int32_t i; memcpy(&i, &f, 4); return i < 0 ? (int64_t)INT32_MIN - i : i; }
// confronto: quanti uguali bit per bit, errore massimo in ulp (NaN contro NaN = uguali), indice del peggiore
void rif_ulp(const float *g, const float *r, long n, long *uguali, int64_t *maxulp, long *peggiore) {
    long u = 0, w = -1; int64_t m = 0;
    for (long i = 0; i < n; i++) {
        uint32_t x, y; memcpy(&x, g + i, 4); memcpy(&y, r + i, 4);
        if (x == y || (isnan(g[i]) && isnan(r[i]))) { u++; continue; }
        int64_t d = (isnan(g[i]) || isnan(r[i])) ? INT64_MAX : llabs(ordine(g[i]) - ordine(r[i]));
        if (d > m) { m = d; w = i; }
    }
    *uguali = u; *maxulp = m; *peggiore = w;
}
// riduzione nello stesso ordine della libreria: op 0 somma, 1 punto, 2 max, 3 min; T thread
float rif_riduzione(int op, const float *a, const float *b, long n, long T) {
    long giri = (n + T - 1) / T; float fin = 0;
    for (long t = 0; t < T; t++) {
        #define VA(k) ((k) < n ? a[k] : (op >= 2 ? a[0] : 0.0f))
        #define VB(k) ((k) < n ? b[k] : 0.0f)
        float acc = op == 1 ? fmaf(VA(t), VB(t), 0.0f) : VA(t);
        for (long i = 1; i < giri; i++) { long k = t + i * T; float q = VA(k);
            if (op == 0) acc = fmaf(q, 1.0f, acc); else if (op == 1) acc = fmaf(q, VB(k), acc); else if (op == 2) acc = q > acc ? q : acc; else acc = q < acc ? q : acc; }
        if (t == 0) fin = acc;
        else if (op <= 1) fin = fmaf(acc, 1.0f, fin); else if (op == 2) fin = acc > fin ? acc : fin; else fin = acc < fin ? acc : fin;
    }
    return fin;
}
