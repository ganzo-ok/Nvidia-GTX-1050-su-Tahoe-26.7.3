// pascalgpu_c 02 – come 01 con PG_EXP2 e PG_LOG2 (entro 1 ulp dalla libreria del Mac, come pascalgpu_10). Rev. 01: interfaccia C alla GTX 1050 (kext PascalPost 0.29.0, sessione aperta con gpu_apri.sh, serve root). Uso personale.
// Programmi GPU: out_04/pg_kernel_03.h (genera_kernel_01.py, verificati nel simulatore). Precisione come pascalgpu_09 (Python).
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct PgGpu PgGpu;
typedef struct { uint32_t off, byte, gen; } PgBuf;              // zona nella memoria della GPU (64 MiB per sessione)
enum { PG_ADD, PG_SUB, PG_MUL, PG_DIV, PG_SQRT, PG_FMA, PG_MIN, PG_MAX, PG_ABS, PG_EXP2, PG_LOG2 };   // out = a op b (FMA: a*b+c; SQRT/ABS/EXP2/LOG2: solo a)
enum { PG_SOMMA, PG_PUNTO, PG_MASSIMO, PG_MINIMO };
int  pg_apri(PgGpu **g);                                          // 0 = ok; altrimenti vedi pg_errore(NULL) o pg_errore(g)
void pg_chiudi(PgGpu *g);                                         // chiude il collegamento (la sessione resta: gpu_chiudi.sh)
const char *pg_errore(const PgGpu *g);
uint64_t pg_ns(const PgGpu *g);                                   // nanosecondi GPU dell'ultimo lavoro
int  pg_alloca(PgGpu *g, size_t n, PgBuf *b);                     // n float (arrotondati a 128)
int  pg_libera(PgGpu *g, PgBuf *b);
int  pg_scrivi(PgGpu *g, const PgBuf *b, const float *dati, size_t n);
int  pg_leggi(PgGpu *g, const PgBuf *b, float *dati, size_t n);
int  pg_op(PgGpu *g, int op, const PgBuf *out, const PgBuf *a, const PgBuf *b, const PgBuf *c, size_t n);
int  pg_riduci(PgGpu *g, int op, const float *a, const float *b, size_t n, float *ris);   // b solo per PG_PUNTO
int  pg_matmul(PgGpu *g, const float *A, const float *B, float *C, int righe, int interno, int colonne);  // per righe
