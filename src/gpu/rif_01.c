// riferimento CPU: stesso ordine e stessa FMA della GPU (bit a bit). clang -O3 -mfma -dynamiclib
#include <math.h>
#include <string.h>
void rif_matmul(const float *A, const float *B, float *R, int righe, int K, int N) {
    memset(R, 0, sizeof(float) * (size_t)righe * N);
    for (int r = 0; r < righe; r++) for (int k = 0; k < K; k++) { float a = A[(size_t)r * K + k]; const float *b = B + (size_t)k * N; float *o = R + (size_t)r * N;
        for (int c = 0; c < N; c++) o[c] = fmaf(a, b[c], o[c]); }
}
void rif_poli(const float *x, const float *y, float *R, int n) {   // 2*x*x + y - 1.5 come la libreria
    for (int i = 0; i < n; i++) R[i] = fmaf(1.5f, -1.0f, fmaf(fmaf(fmaf(x[i], 2.0f, 0.0f), x[i], 0.0f), 1.0f, y[i]));
}
