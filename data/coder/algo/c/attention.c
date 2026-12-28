/* Atencao com varias cabecas e mascara causal: softmax(Q K^T / sqrt(d)) V. q, k e v ja projetados, [seq][heads*d] em float.
 * Compile com -lm. Na geracao passo a passo, guarde k e v dos tokens anteriores e calcule so a ultima linha. */
#include <math.h>
#include <stddef.h>
#include <string.h>

/* no lugar; subtrai o maximo para nao estourar */
void softmax(float *x, int n) {
    float m = x[0], s = 0;
    for (int i = 1; i < n; i++) if (x[i] > m) m = x[i];
    for (int i = 0; i < n; i++) s += x[i] = expf(x[i] - m);
    for (int i = 0; i < n; i++) x[i] /= s;
}
/* linhas [from, to) da saida; w = rascunho de `to` floats */
void attention(const float *q, const float *k, const float *v, int from, int to, int heads, int d, float *out, float *w) {
    const size_t dim = (size_t)heads * d; const float scale = 1 / sqrtf((float)d);
    for (int t = from; t < to; t++) for (int h = 0; h < heads; h++) {
        const float *qt = q + t * dim + (size_t)h * d; float *o = out + t * dim + (size_t)h * d;
        for (int j = 0; j <= t; j++) {                       /* causal: so posicoes ate t */
            const float *kj = k + j * dim + (size_t)h * d; float s = 0;
            for (int i = 0; i < d; i++) s += qt[i] * kj[i];
            w[j] = s * scale;
        }
        softmax(w, t + 1); memset(o, 0, sizeof(float) * (size_t)d);
        for (int j = 0; j <= t; j++) { const float *vj = v + j * dim + (size_t)h * d; for (int i = 0; i < d; i++) o[i] += w[j] * vj[i]; }
    }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    enum { T = 6, H = 2, D = 4, N = T * H * D }; float q[N], k[N], v[N], o[N], p[N], w[T]; unsigned s = 1;
    for (int i = 0; i < 3 * N; i++) { s = s * 1103515245u + 12345u; (i < N ? q : i < 2 * N ? k : v)[i % N] = ((s >> 8) % 2000) / 500.f - 2; }
    attention(q, k, v, 0, T, H, D, o, w);
    for (int i = 0; i < H * D; i++) assert(fabsf(o[i] - v[i]) < 1e-6f);          /* 1a posicao so ve a si mesma */
    float old = v[N - 1]; v[N - 1] = 99; k[N - 1] = -5; attention(q, k, v, 0, T, H, D, p, w);
    for (int i = 0; i < (T - 1) * H * D; i++) assert(o[i] == p[i]);              /* futuro nao muda o passado */
    v[N - 1] = old; memset(p, 0, sizeof p); attention(q, k, v, 0, T, H, D, o, w);
    for (int t = 0; t < T; t++) attention(q, k, v, t, t + 1, H, D, p, w);
    assert(!memcmp(o, p, sizeof o));                                             /* passo a passo = de uma vez */
    memset(q, 0, sizeof q); attention(q, k, v, 0, T, H, D, o, w); float m = 0;
    for (int t = 0; t < T; t++) m += v[t * H * D] / T;
    assert(fabsf(o[(T - 1) * H * D] - m) < 1e-5f);                               /* consulta nula = media */
    float big[3] = {1000, 1000, -1000}; softmax(big, 3); assert(fabsf(big[0] - .5f) < 1e-6f && big[2] == 0);
    puts("ok"); return 0;
}
