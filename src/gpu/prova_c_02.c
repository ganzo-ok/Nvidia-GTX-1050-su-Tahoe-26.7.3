// Test 45, diagnosi del prodotto di matrici in C: quali dimensioni sbagliano e dove (righe, colonne, quanto).
#include "pascalgpu_c_01.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void rif_casuali(float *o, long n, uint64_t seme, int e0, int e1, int segno);
void rif_matmul(const float *A, const float *B, float *R, int righe, int K, int N);
int main(void) {
    PgGpu *g; if (pg_apri(&g)) { printf("ERRORE: %s\n", pg_errore(NULL)); return 1; }
    int dim[][3] = { { 200, 300, 100 }, { 8, 1, 129 }, { 8, 1, 256 }, { 8, 1, 1024 }, { 16, 1, 128 }, { 1024, 1, 128 }, { 1024, 4, 128 },
                     { 8, 1024, 128 }, { 64, 64, 256 }, { 64, 64, 1024 }, { 1024, 1024, 128 }, { 1024, 1024, 1024 } };
    for (unsigned d = 0; d < sizeof dim / sizeof dim[0]; d++) {
        int m = dim[d][0], k = dim[d][1], n = dim[d][2];
        float *X = malloc((size_t)m * k * 4), *Y = malloc((size_t)k * n * 4), *Z = malloc((size_t)m * n * 4), *W = malloc((size_t)m * n * 4);
        rif_casuali(X, (long)m * k, 80 + d, -2, 2, 1); rif_casuali(Y, (long)k * n, 90 + d, -2, 2, 1);
        if (pg_matmul(g, X, Y, Z, m, k, n)) { printf("%dx%dx%d: ERRORE %s\n", m, k, n, pg_errore(g)); break; }
        rif_matmul(X, Y, W, m, k, n);
        long sb = 0, r0 = -1, c0 = -1, r1 = -1, c1 = -1; double md = 0; long colerr[8] = {0};
        for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) {
            float a = Z[(size_t)i * n + j], b = W[(size_t)i * n + j];
            if (memcmp(&a, &b, 4)) { sb++; if (r0 < 0) { r0 = i; c0 = j; } r1 = i; c1 = j; double e = fabs((double)a - b); if (e > md || e != e) md = e; colerr[(j / 128) & 7]++; }
        }
        printf("%dx%dx%d: sbagliati %ld su %ld; primo (%ld,%ld) ultimo (%ld,%ld); diff max %g; per blocco di 128 colonne:", m, k, n, sb, (long)m * n, r0, c0, r1, c1, md);
        for (int q = 0; q < 8; q++) printf(" %ld", colerr[q]);
        if (sb) printf("  es. gpu %g cpu %g", Z[(size_t)r0 * n + c0], W[(size_t)r0 * n + c0]);
        printf("\n"); fflush(stdout); free(X); free(Y); free(Z); free(W);
    }
    pg_chiudi(g); puts("DIAGNOSI FINITA"); return 0;
}
