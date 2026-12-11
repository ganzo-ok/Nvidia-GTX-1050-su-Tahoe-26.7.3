// preparazione dei lavori di pascalgpu rev. 03. clang -O3 -march=haswell -dynamiclib -o out_02/libprep.dylib prep_01.c
#include <CommonCrypto/CommonDigest.h>
#include <stdint.h>
#include <string.h>
// A[righe][K] -> D[k*M2 + r] (trasposta, M2 >= righe); D arriva gia' a zero (mmap)
void prep_trasposta(const float *A, float *D, long righe, long K, long M2) {
    enum { B = 16 };
    for (long r0 = 0; r0 < righe; r0 += B) { long r1 = r0 + B < righe ? r0 + B : righe;
        for (long k0 = 0; k0 < K; k0 += B) { long k1 = k0 + B < K ? k0 + B : K;
            for (long k = k0; k < k1; k++) for (long r = r0; r < r1; r++) D[k * M2 + r] = A[r * K + k]; } }
}
// copia righe da passo ps a passo pd, n elementi per riga
void prep_righe(const float *S, float *D, long righe, long n, long ps, long pd) {
    if (n == ps && n == pd) { memcpy(D, S, 4 * (size_t)righe * n); return; }
    for (long r = 0; r < righe; r++) memcpy(D + r * pd, S + r * ps, 4 * (size_t)n);
}
void prep_sha(const void *d, size_t n, unsigned char *h) {
    CC_SHA256_CTX c; CC_SHA256_Init(&c); const unsigned char *p = d;
    while (n) { size_t m = n > (1u << 30) ? 1u << 30 : n; CC_SHA256_Update(&c, p, (CC_LONG)m); p += m; n -= m; }
    CC_SHA256_Final(h, &c);
}
