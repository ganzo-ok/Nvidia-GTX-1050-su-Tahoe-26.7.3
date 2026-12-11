// Test 49: interfaccia C rev. 03 (exp2/log2) sulla GPU. sudo ./out_07/prova_c_03   Confronto bit per bit con la CPU.
#include "pascalgpu_c_02.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
void rif_casuali(float *o, long n, uint64_t seme, int e0, int e1, int segno);
void rif_div(const float *a, const float *b, float *r, long n);
void rif_sqrt(const float *a, float *r, long n);
float rif_riduzione(int op, const float *a, const float *b, long n, long T);
void rif_exp2(const float *a, float *r, long n);
void rif_log2(const float *a, float *r, long n);
void rif_ulp(const float *g, const float *r, long n, long *uguali, int64_t *maxulp, long *peggiore);
void rif_matmul(const float *A, const float *B, float *R, int righe, int K, int N);
static int tutto = 1;
static double ora(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void esito(const char *nome, int ok, const char *extra) { tutto &= ok; printf("%-40s %s  %s\n", nome, ok ? "GIUSTO" : "SBAGLIATO", extra); fflush(stdout); }
#define CK(x) do { if ((x)) { printf("ERRORE: %s (%s)\n", #x, pg_errore(g)); tutto = 0; goto fine; } } while (0)
int main(void) {
    PgGpu *g; if (pg_apri(&g)) { printf("ERRORE: %s\nCI SONO ERRORI\n", pg_errore(NULL)); return 1; }
    const size_t N = 1000000; char ex[200];
    float *a = malloc(N * 4), *b = malloc(N * 4), *c = malloc(N * 4), *r = malloc(N * 4), *w = malloc(N * 4);
    rif_casuali(a, N, 51, -20, 20, 1); rif_casuali(b, N, 52, -20, 20, 1); rif_casuali(c, N, 53, -20, 20, 1);
    PgBuf A, B, C, R;
    CK(pg_alloca(g, N, &A)); CK(pg_alloca(g, N, &B)); CK(pg_alloca(g, N, &C)); CK(pg_alloca(g, N, &R));
    CK(pg_scrivi(g, &A, a, N)); CK(pg_scrivi(g, &B, b, N)); CK(pg_scrivi(g, &C, c, N));
    CK(pg_leggi(g, &A, r, N)); esito("scrivi e leggi 1 M", !memcmp(r, a, N * 4), "");
    static const char *nomi[] = { "ADD", "SUB", "MUL", "DIV", "SQRT", "FMA", "MIN", "MAX", "ABS" };
    for (int op = PG_ADD; op <= PG_ABS; op++) {
        const float *x = a;
        if (op == PG_SQRT) { for (size_t i = 0; i < N; i++) w[i] = fabsf(a[i]); CK(pg_scrivi(g, &C, w, N)); x = w; }
        double t = ora(); CK(pg_op(g, op, &R, op == PG_SQRT ? &C : &A, &B, &C, N)); CK(pg_leggi(g, &R, r, N)); t = ora() - t;
        for (size_t i = 0; i < N; i++) switch (op) {
            case PG_ADD: w[i] = fmaf(b[i], 1.0f, a[i]); break; case PG_SUB: w[i] = fmaf(b[i], -1.0f, a[i]); break;
            case PG_MUL: w[i] = fmaf(a[i], b[i], 0.0f); break; case PG_FMA: w[i] = fmaf(a[i], b[i], c[i]); break;
            case PG_MIN: w[i] = fminf(a[i], b[i]); break; case PG_MAX: w[i] = fmaxf(a[i], b[i]); break; case PG_ABS: w[i] = fabsf(a[i]); break;
            default: break; }
        if (op == PG_DIV) rif_div(a, b, w, N);
        if (op == PG_SQRT) { float *q = malloc(N * 4); memcpy(q, x, N * 4); rif_sqrt(q, w, N); free(q); }
        if (op == PG_SQRT) CK(pg_scrivi(g, &C, c, N));
        snprintf(ex, sizeof ex, "%.2f ms (op + lettura), GPU %.3f ms", t, pg_ns(g) / 1e6);
        char nm[60]; snprintf(nm, sizeof nm, "%s, 1 M (zone nella GPU)", nomi[op]); esito(nm, !memcmp(r, w, N * 4), ex);
    }
    {   // EXP2 e LOG2: entro 1 ulp da exp2f/log2f del Mac (non bit per bit)
        float *e = malloc(N * 4), *l = malloc(N * 4); rif_casuali(e, N, 54, -10, 7, 1); rif_casuali(l, N, 55, -149, 127, 0);
        const float *ing[2] = { e, l }; int opz[2] = { PG_EXP2, PG_LOG2 }; const char *nm[2] = { "EXP2, 1 M, x da -128 a 128", "LOG2, 1 M, x da 2^-149 a 2^127" };
        for (int q = 0; q < 2; q++) {
            CK(pg_scrivi(g, &C, ing[q], N)); double t = ora(); CK(pg_op(g, opz[q], &R, &C, NULL, NULL, N)); CK(pg_leggi(g, &R, r, N)); t = ora() - t;
            float *cp = malloc(N * 4); memcpy(cp, ing[q], N * 4); (q ? rif_log2 : rif_exp2)(cp, w, N); free(cp);
            long u, k; int64_t m; rif_ulp(r, w, N, &u, &m, &k);
            snprintf(ex, sizeof ex, "identici %.3f%%, errore massimo %lld ulp; %.2f ms", 100.0 * u / N, (long long)m, t); esito(nm[q], m <= 1, ex);
        }
        CK(pg_scrivi(g, &C, c, N)); free(e); free(l);
    }
    static const char *rn[] = { "somma", "punto", "massimo", "minimo" };
    for (int op = PG_SOMMA; op <= PG_MINIMO; op++) {
        float v; double t = ora(); CK(pg_riduci(g, op, a, b, N, &v)); t = ora() - t; float want = rif_riduzione(op, a, b, N, 16384);
        snprintf(ex, sizeof ex, "%g (%.2f ms)", v, t); char nm[60]; snprintf(nm, sizeof nm, "%s, 1 M", rn[op]);
        esito(nm, !memcmp(&v, &want, 4), ex);
    }
    int dim[][3] = { { 3, 5, 7 }, { 200, 300, 100 }, { 1001, 777, 900 }, { 1024, 1024, 1024 } };
    for (int d = 0; d < 4; d++) {
        int m = dim[d][0], k = dim[d][1], n = dim[d][2]; float *X = malloc((size_t)m * k * 4), *Y = malloc((size_t)k * n * 4), *Z = malloc((size_t)m * n * 4), *W = malloc((size_t)m * n * 4);
        rif_casuali(X, (long)m * k, 60 + d, -2, 2, 1); rif_casuali(Y, (long)k * n, 70 + d, -2, 2, 1);
        double t = ora(); CK(pg_matmul(g, X, Y, Z, m, k, n)); t = ora() - t; rif_matmul(X, Y, W, m, k, n);
        snprintf(ex, sizeof ex, "%.2f ms in tutto, GPU %.2f ms", t, pg_ns(g) / 1e6); char nm[60]; snprintf(nm, sizeof nm, "matmul %dx%dx%d", m, k, n);
        esito(nm, !memcmp(Z, W, (size_t)m * n * 4), ex); free(X); free(Y); free(Z); free(W);
    }
    CK(pg_libera(g, &A)); CK(pg_libera(g, &B)); CK(pg_libera(g, &C)); CK(pg_libera(g, &R));
    { PgBuf q; CK(pg_alloca(g, 16u * 1024 * 1024, &q)); esito("tutta la memoria di nuovo libera (64 MiB)", 1, ""); CK(pg_libera(g, &q)); }
fine:
    pg_chiudi(g); puts(tutto ? "TUTTO GIUSTO" : "CI SONO ERRORI"); return tutto ? 0 : 1;
}
