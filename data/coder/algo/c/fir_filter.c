/* Filtro FIR passa-baixa por sinc com janela de Hamming: fase linear, atraso de (n-1)/2 amostras. Compile com -lm. */
#include <math.h>
#include <stddef.h>

/* cut = corte / taxa de amostragem (0 a 0.5); n impar; transicao de cerca de 3.3/n */
void fir_lowpass(double *h, int n, double cut) {
    const double pi = 3.14159265358979323846; double s = 0;
    for (int i = 0; i < n; i++) {
        double t = i - (n - 1) / 2.0, v = t == 0 ? 2 * cut : sin(2 * pi * cut * t) / (pi * t);
        s += h[i] = v * (0.54 - 0.46 * cos(2 * pi * i / (n - 1)));
    }
    for (int i = 0; i < n; i++) h[i] /= s;                   /* ganho 1 em frequencia zero */
}
/* passa-alta de mesmo corte: impulso menos o passa-baixa */
void fir_highpass(double *h, int n, double cut) { fir_lowpass(h, n, cut); for (int i = 0; i < n; i++) h[i] = -h[i]; h[(n - 1) / 2] += 1; }
/* amostras antes do inicio valem 0; x e y nao podem ser o mesmo vetor */
void fir_apply(const double *h, int n, const double *x, double *y, size_t len) {
    for (size_t i = 0; i < len; i++) { double s = 0; for (int k = 0; k < n && (size_t)k <= i; k++) s += h[k] * x[i - (size_t)k]; y[i] = s; }
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static double gain(const double *h, int n, double f) { double r = 0, m = 0; for (int i = 0; i < n; i++) { r += h[i] * cos(6.283185307179586 * f * i); m -= h[i] * sin(6.283185307179586 * f * i); } return hypot(r, m); }
int main(void) {
    double h[101], x[600], y[600]; fir_lowpass(h, 101, 0.1);
    for (double f = 0; f < 0.08; f += 0.01) assert(fabs(gain(h, 101, f) - 1) < 0.01);
    for (double f = 0.12; f <= 0.5; f += 0.01) assert(gain(h, 101, f) < 0.005);
    assert(fabs(gain(h, 101, 0.1) - 0.5) < 0.01); for (int i = 0; i < 50; i++) assert(fabs(h[i] - h[100 - i]) < 1e-15);
    for (int i = 0; i < 600; i++) x[i] = sin(6.283185307179586 * 0.02 * i) + sin(6.283185307179586 * 0.3 * i);
    fir_apply(h, 101, x, y, 600); for (int i = 150; i < 600; i++) assert(fabs(y[i] - sin(6.283185307179586 * 0.02 * (i - 50))) < 0.01);
    fir_highpass(h, 101, 0.1); assert(gain(h, 101, 0) < 0.001 && fabs(gain(h, 101, 0.3) - 1) < 0.01);
    puts("ok"); return 0;
}
