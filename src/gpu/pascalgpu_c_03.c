// pascalgpu_c 03: come la 02 (Test 45) con EXP2 e LOG2 (out_04/pg_kernel_03.h). Vedi pascalgpu_c_02.h. Lavori .pjob versione 4 (ANALISI_33): firma su intestazione, codice e parametri.
#include "pascalgpu_c_02.h"
#include "out_04/pg_kernel_03.h"
#include <CommonCrypto/CommonDigest.h>
#include <IOKit/IOKitLib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define ZONA 0x4000000u
#define PAG 0x1000u
#define NPAG (ZONA / PAG)
#define DATA2 0x1000000u
#define T_RID 16384u
struct PgGpu { io_connect_t c; uint8_t usata[NPAG]; uint32_t gen; uint64_t ns; char err[160]; };
static char gErr[160];
static int fallo(PgGpu *g, const char *m) { snprintf(g ? g->err : gErr, 160, "%s", m); return -1; }
const char *pg_errore(const PgGpu *g) { return g ? g->err : gErr; }
uint64_t pg_ns(const PgGpu *g) { return g->ns; }
static uint32_t pagine(size_t byte) { return (uint32_t)((byte + PAG - 1) / PAG); }

int pg_apri(PgGpu **out) {
    *out = NULL;
    if (geteuid() != 0) return fallo(NULL, "serve root (sudo)");
    io_service_t s = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("PascalPost"));
    if (!s) return fallo(NULL, "kext PascalPost non caricato");
    PgGpu *g = calloc(1, sizeof *g); if (!g) { IOObjectRelease(s); return fallo(NULL, "memoria"); }
    kern_return_t r = IOServiceOpen(s, mach_task_self(), 0, &g->c); IOObjectRelease(s);
    if (r) { free(g); return fallo(NULL, "kext occupato o non disponibile"); }
    uint64_t st[4] = {0}; uint32_t n = 4;
    if (IOConnectCallMethod(g->c, 9, NULL, 0, NULL, 0, st, &n, NULL, NULL) || st[0] != 1) {
        IOServiceClose(g->c); free(g); return fallo(NULL, "sessione non aperta: sudo bash src/gpu/gpu_apri.sh (se bloccata: gpu_chiudi.sh e di nuovo)"); }
    g->gen = 1; *out = g; return 0;
}
void pg_chiudi(PgGpu *g) { if (g) { IOServiceClose(g->c); free(g); } }

int pg_alloca(PgGpu *g, size_t n, PgBuf *b) {
    size_t byte = ((n + 127) & ~(size_t)127) * 4; uint32_t np = pagine(byte), run = 0;
    if (!n || byte > ZONA) return fallo(g, "dimensione non valida");
    for (uint32_t i = 0; i < NPAG; i++) {
        run = g->usata[i] ? 0 : run + 1;
        if (run == np) { uint32_t a = i + 1 - np; memset(g->usata + a, 1, np); b->off = a * PAG; b->byte = np * PAG; b->gen = g->gen; return 0; }
    }
    return fallo(g, "memoria della GPU finita (64 MiB)");
}
static int valido(PgGpu *g, const PgBuf *b) { return b && b->gen == g->gen && b->byte; }
int pg_libera(PgGpu *g, PgBuf *b) {
    if (!valido(g, b)) return fallo(g, "zona non valida");
    memset(g->usata + b->off / PAG, 0, b->byte / PAG); b->byte = 0; return 0;
}

// lavoro v4: init byte a ioff, legge olen byte a ooff in res
static int lavoro(PgGpu *g, int k, const uint32_t *par, uint32_t gx, uint32_t gy, uint32_t bx,
                  const void *init, uint32_t ninit, uint32_t ioff, void *res, uint32_t ooff, uint32_t olen) {
    const PgKernel *K = &kPgKernel[k];
    uint32_t code = K->parole * 8, np = K->nparam * 4, npar = (np + 15) & ~15u, tot = 128 + code + npar + ninit;
    if ((ninit & (PAG - 1)) || (ioff & (PAG - 1)) || ioff + ninit > ZONA || ooff + olen > ZONA) return fallo(g, "zona fuori dai limiti");
    uint8_t *j = calloc(1, tot); if (!j) return fallo(g, "memoria");
    uint32_t h[32] = { 0x424f4a50, 4, tot, 128 };
    uint32_t v[16] = { gx, gy, 1, bx, 1, 1, K->regs, code, ZONA, ninit, ooff, olen, npar, 10000, ioff, 1 };
    memcpy(h + 12, v, sizeof v); memcpy(j, h, 128); memcpy(j + 128, K->codice, code);
    if (np) memcpy(j + 128 + code, par, np);
    if (ninit) memcpy(j + 128 + code + npar, init, ninit);
    CC_SHA256(j, 128 + code + npar, j + 16);                      // campo firma ancora a zero: firma su intestazione+codice+parametri
    uint64_t out[4] = {0}; uint32_t n = 4; size_t ol = olen;
    kern_return_t r = IOConnectCallMethod(g->c, 7, NULL, 0, j, tot, out, &n, olen ? res : NULL, olen ? &ol : NULL);
    free(j);
    if (r) { snprintf(g->err, 160, "kext: errore 0x%x%s", r, r == (kern_return_t)0xe00002d8 ? " (sessione bloccata: serve reset)" : ""); return -1; }
    if (out[1]) { g->gen++; memset(g->usata, 0, NPAG);
        snprintf(g->err, 160, "GPU: esito %llu (sessione bloccata, serve reset; zone perse)", (unsigned long long)out[1]); return -1; }
    if (ol != olen) return fallo(g, "risultato incompleto");
    g->ns = out[0]; return 0;
}
int pg_scrivi(PgGpu *g, const PgBuf *b, const float *d, size_t n) {
    if (!valido(g, b) || n * 4 > b->byte) return fallo(g, "zona non valida o troppo piccola");
    uint32_t ni = pagine(n * 4) * PAG; uint8_t *t = calloc(1, ni); if (!t) return fallo(g, "memoria");
    memcpy(t, d, n * 4); int r = lavoro(g, PG_K_VUOTO, NULL, 1, 1, 32, t, ni, b->off, NULL, 0, 0); free(t); return r;
}
int pg_leggi(PgGpu *g, const PgBuf *b, float *d, size_t n) {
    if (!valido(g, b) || n * 4 > b->byte) return fallo(g, "zona non valida o troppo piccola");
    return lavoro(g, PG_K_VUOTO, NULL, 1, 1, 32, NULL, 0, 0, d, b->off, (uint32_t)(n * 4));
}
int pg_op(PgGpu *g, int op, const PgBuf *out, const PgBuf *a, const PgBuf *b, const PgBuf *c, size_t n) {
    static const int kk[] = { PG_K_OP_ADD, PG_K_OP_SUB, PG_K_OP_MUL, PG_K_OP_DIV, PG_K_OP_SQRT, PG_K_OP_FMA, PG_K_OP_MIN, PG_K_OP_MAX, PG_K_OP_ABS, PG_K_OP_EXP2, PG_K_OP_LOG2 };
    if (op < 0 || op > PG_LOG2 || !n) return fallo(g, "operazione non valida");
    int k = kk[op], nin = (int)kPgKernel[k].nparam - 1; const PgBuf *in[3] = { a, b, c }; uint32_t par[4];
    size_t n128 = (n + 127) & ~(size_t)127;
    for (int i = 0; i < nin; i++) { if (!valido(g, in[i]) || in[i]->byte < n128 * 4) return fallo(g, "ingresso non valido"); par[i] = DATA2 + in[i]->off; }
    if (!valido(g, out) || out->byte < n128 * 4) return fallo(g, "uscita non valida");
    par[nin] = DATA2 + out->off;
    if (n128 / 128 > 65535) return fallo(g, "troppi elementi");
    return lavoro(g, k, par, (uint32_t)(n128 / 128), 1, 128, NULL, 0, 0, NULL, 0, 0);
}
int pg_riduci(PgGpu *g, int op, const float *a, const float *b, size_t n, float *ris) {
    if (!n || op < 0 || op > PG_MINIMO || (op == PG_PUNTO && !b)) return fallo(g, "riduzione non valida");
    size_t giri = (n + T_RID - 1) / T_RID, passo = pagine(giri * T_RID * 4) * PAG; int nv = op == PG_PUNTO ? 2 : 1;
    size_t tot = passo * nv + T_RID * 4;
    if (tot > ZONA) return fallo(g, "più di 64 MiB di dati");
    PgBuf z; if (pg_alloca(g, tot / 4, &z)) return -1;
    float *t = calloc(1, passo * nv), *p = malloc(T_RID * 4); int r = -1;
    if (!t || !p) { fallo(g, "memoria"); goto fine; }
    for (int k = 0; k < nv; k++) {
        const float *s = k ? b : a; float *d = t + k * (passo / 4); memcpy(d, s, n * 4);
        float riemp = (op == PG_MASSIMO || op == PG_MINIMO) ? a[0] : 0.0f;
        for (size_t i = n; i < giri * T_RID; i++) d[i] = riemp;
    }
    if (lavoro(g, PG_K_VUOTO, NULL, 1, 1, 32, t, (uint32_t)(passo * nv), z.off, NULL, 0, 0)) goto fine;
    static const int kk[] = { PG_K_RID_SOMMA, PG_K_RID_PUNTO, PG_K_RID_MAX, PG_K_RID_MIN };
    uint32_t par[4] = { DATA2 + z.off, DATA2 + z.off + (uint32_t)(nv == 2 ? passo : 0), DATA2 + z.off + (uint32_t)(passo * nv), (uint32_t)(giri - 1) };
    if (lavoro(g, kk[op], par, T_RID / 128, 1, 128, NULL, 0, 0, p, z.off + (uint32_t)(passo * nv), T_RID * 4)) goto fine;
    float acc = p[0];                                             // ultimo passo sulla CPU, in ordine (come pascalgpu_07.finale)
    for (uint32_t i = 1; i < T_RID; i++) {
        if (op <= PG_PUNTO) acc = fmaf(p[i], 1.0f, acc);
        else if (op == PG_MASSIMO) acc = p[i] > acc ? p[i] : acc; else acc = p[i] < acc ? p[i] : acc;
    }
    *ris = acc; r = 0;
fine:
    free(t); free(p); if (valido(g, &z)) pg_libera(g, &z); return r;
}
int pg_matmul(PgGpu *g, const float *A, const float *B, float *C, int righe, int interno, int colonne) {
    if (righe < 1 || interno < 1 || colonne < 1) return fallo(g, "dimensioni non valide");
    uint32_t M2 = (righe + 7) & ~7u, N2 = 128; while ((int)N2 < colonne) N2 <<= 1;
    size_t sa = pagine((size_t)interno * M2 * 4) * PAG, sb = pagine((size_t)interno * N2 * 4) * PAG, sr = pagine((size_t)M2 * N2 * 4) * PAG;
    if (sa + sb + sr > ZONA || M2 / 8 > 65535 || N2 / 128 > 65535) return fallo(g, "matrici troppo grandi");
    PgBuf z; if (pg_alloca(g, (sa + sb + sr) / 4, &z)) return -1;
    float *t = calloc(1, sa + sb), *R = malloc((size_t)righe * N2 * 4); int r = -1;
    if (!t || !R) { fallo(g, "memoria"); goto fine; }
    for (int i = 0; i < righe; i++) for (int k = 0; k < interno; k++) t[(size_t)k * M2 + i] = A[(size_t)i * interno + k];   // A trasposta
    for (int k = 0; k < interno; k++) memcpy(t + sa / 4 + (size_t)k * N2, B + (size_t)k * colonne, (size_t)colonne * 4);
    if (lavoro(g, PG_K_VUOTO, NULL, 1, 1, 32, t, (uint32_t)(sa + sb), z.off, NULL, 0, 0)) goto fine;
    uint32_t sh = 5; while ((1u << (sh - 5)) < N2) sh++;
    uint32_t par[7] = { DATA2 + z.off, DATA2 + z.off + (uint32_t)sa, DATA2 + z.off + (uint32_t)(sa + sb), (uint32_t)interno, M2 * 4, N2 * 4, sh };
    if (lavoro(g, PG_K_MATMUL, par, M2 / 8, N2 / 128, 32, NULL, 0, 0, R, z.off + (uint32_t)(sa + sb), (uint32_t)((size_t)righe * N2 * 4))) goto fine;
    for (int i = 0; i < righe; i++) memcpy(C + (size_t)i * colonne, R + (size_t)i * N2, (size_t)colonne * 4);
    r = 0;
fine:
    free(t); free(R); if (valido(g, &z)) pg_libera(g, &z); return r;
}
