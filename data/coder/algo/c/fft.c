/* FFT de base 2, iterativa e no lugar, e convolucao linear por FFT. n = potencia de 2. Compile com -lm. */
#include <complex.h>
#include <math.h>
#include <stdlib.h>

/* inverse = 1 ja divide por n. Devolve 0 se n nao for potencia de 2 */
int fft(double complex *a, size_t n, int inverse) {
    if (!n || (n & (n - 1))) return 0;
    for (size_t i = 1, j = 0; i < n; i++) {                  /* troca para a ordem de bits invertidos */
        size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b;
        j ^= b; if (i < j) { double complex t = a[i]; a[i] = a[j]; a[j] = t; }
    }
    for (size_t len = 2; len <= n; len *= 2) {
        double ang = (inverse ? 2 : -2) * 3.14159265358979323846 / (double)len;
        for (size_t k = 0; k < len / 2; k++) {               /* fator calculado direto: nao acumula erro */
            double complex w = cos(ang * (double)k) + I * sin(ang * (double)k);
            for (size_t i = k; i < n; i += len) { double complex u = a[i], v = a[i + len / 2] * w; a[i] = u + v; a[i + len / 2] = u - v; }
        }
    }
    if (inverse) for (size_t i = 0; i < n; i++) a[i] /= (double)n;
    return 1;
}
/* out tem na + nb - 1 posicoes; na, nb >= 1; 0 = sem memoria */
int convolve(const double *a, size_t na, const double *b, size_t nb, double *out) {
    size_t n = 1; while (n < na + nb - 1) n *= 2;            /* completa com zeros: sem volta circular */
    double complex *x = calloc(n, sizeof *x), *y = calloc(n, sizeof *y); int ok = x && y;
    if (ok) {
        for (size_t i = 0; i < na; i++) x[i] = a[i];
        for (size_t i = 0; i < nb; i++) y[i] = b[i];
        fft(x, n, 0); fft(y, n, 0);
        for (size_t i = 0; i < n; i++) x[i] *= y[i];
        fft(x, n, 1); for (size_t i = 0; i < na + nb - 1; i++) out[i] = creal(x[i]);
    }
    free(x); free(y); return ok;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    double complex a[64], b[64]; double x[50], y[13], o[62]; unsigned s = 1;
    for (int i = 0; i < 64; i++) { s = s * 1103515245u + 12345u; a[i] = b[i] = (s >> 8) % 100 + I * ((s >> 16) % 100); }
    assert(fft(b, 64, 0) && !fft(b, 12, 0));
    for (int k = 0; k < 64; k++) { double complex e = 0; for (int i = 0; i < 64; i++) e += a[i] * cexp(-2 * I * 3.14159265358979323846 * k * i / 64); assert(cabs(e - b[k]) < 1e-8); }
    fft(b, 64, 1); for (int i = 0; i < 64; i++) assert(cabs(a[i] - b[i]) < 1e-10);
    for (int i = 0; i < 50; i++) x[i] = i % 7 - 3;
    for (int i = 0; i < 13; i++) y[i] = i % 5 + 1;
    assert(convolve(x, 50, y, 13, o));
    for (int k = 0; k < 62; k++) { double e = 0; for (int i = 0; i < 50; i++) if (k - i >= 0 && k - i < 13) e += x[i] * y[k - i]; assert(fabs(e - o[k]) < 1e-9); }
    puts("ok"); return 0;
}
