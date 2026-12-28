/* Quantizacao simetrica em int8 por bloco de 32 pesos: cada bloco guarda uma escala. Produto escalar com soma em inteiros.
 * Erro por peso ate meia escala. Compile com -lm. */
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#define QB 32
typedef struct { float scale; int8_t q[QB]; } QBlock;

/* n multiplo de 32 */
void q8_quantize(const float *x, size_t n, QBlock *b) {
    for (size_t k = 0; k < n / QB; k++, x += QB) {
        float m = 0; for (int i = 0; i < QB; i++) if (fabsf(x[i]) > m) m = fabsf(x[i]);
        b[k].scale = m / 127; float inv = m > 0 ? 127 / m : 0;
        for (int i = 0; i < QB; i++) b[k].q[i] = (int8_t)lrintf(x[i] * inv);
    }
}
void q8_restore(const QBlock *b, size_t n, float *x) { for (size_t i = 0; i < n; i++) x[i] = b[i / QB].scale * b[i / QB].q[i % QB]; }
float q8_dot(const QBlock *a, const QBlock *b, size_t n) {
    float s = 0;
    for (size_t k = 0; k < n / QB; k++) { int32_t t = 0; for (int i = 0; i < QB; i++) t += a[k].q[i] * b[k].q[i]; s += a[k].scale * b[k].scale * (float)t; }
    return s;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    enum { N = 1024 }; float x[N], y[N], r[N]; QBlock a[N / QB], b[N / QB]; unsigned s = 1; double e = 0, nx = 0, ny = 0;
    for (int i = 0; i < N; i++) { s = s * 1103515245u + 12345u; x[i] = ((s >> 8) % 20001) / 10000.f - 1; s = s * 1103515245u + 12345u; y[i] = ((s >> 8) % 20001) / 5000.f - 2; if (i < QB) x[i] = 0; }
    q8_quantize(x, N, a); q8_quantize(y, N, b); q8_restore(a, N, r);
    for (int i = 0; i < N; i++) { assert(fabsf(r[i] - x[i]) <= a[i / QB].scale * .5001f); e += (double)x[i] * y[i]; nx += x[i] * x[i]; ny += y[i] * y[i]; }
    assert(a[0].scale == 0 && r[0] == 0);                    /* bloco nulo */
    assert(fabs(q8_dot(a, b, N) - e) < 0.005 * sqrt(nx * ny));
    puts("ok"); return 0;
}
