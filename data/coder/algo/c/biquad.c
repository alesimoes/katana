/* Filtro IIR de segunda ordem (biquad), forma direta II transposta. Compile com -lm. */
#include <math.h>

typedef struct { double b0, b1, b2, a1, a2, z1, z2; } Biquad;

/* f = frequencia / taxa de amostragem (0 a 0.5); q = 0.7071 da Butterworth */
Biquad biquad_lowpass(double f, double q) {
    double w = 2 * 3.14159265358979323846 * f, al = sin(w) / (2 * q), c = cos(w), a0 = 1 + al;
    return (Biquad){.b0 = (1 - c) / 2 / a0, .b1 = (1 - c) / a0, .b2 = (1 - c) / 2 / a0, .a1 = -2 * c / a0, .a2 = (1 - al) / a0};
}
Biquad biquad_highpass(double f, double q) {
    double w = 2 * 3.14159265358979323846 * f, al = sin(w) / (2 * q), c = cos(w), a0 = 1 + al;
    return (Biquad){.b0 = (1 + c) / 2 / a0, .b1 = -(1 + c) / a0, .b2 = (1 + c) / 2 / a0, .a1 = -2 * c / a0, .a2 = (1 - al) / a0};
}
double biquad_step(Biquad *s, double x) {
    double y = s->b0 * x + s->z1;
    s->z1 = s->b1 * x - s->a1 * y + s->z2; s->z2 = s->b2 * x - s->a2 * y; return y;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static double gain(Biquad s, double f) { double m = 0; for (int i = 0; i < 20000; i++) { double y = biquad_step(&s, sin(6.283185307179586 * f * i)); if (i > 10000) m = fmax(m, fabs(y)); } return m; }
int main(void) {
    const double q = 0.70710678118654752; Biquad l = biquad_lowpass(0.05, q), h = biquad_highpass(0.05, q);
    assert(fabs(gain(l, 0.001) - 1) < 1e-3 && fabs(gain(l, 0.05) - q) < 2e-3 && gain(l, 0.4) < 0.01);      /* -3 dB no corte */
    assert(gain(h, 0.001) < 1e-3 && fabs(gain(h, 0.05) - q) < 2e-3 && fabs(gain(h, 0.37) - 1) < 1e-2);
    double y = 0; for (int i = 0; i < 2000; i++) y = biquad_step(&l, 1);
    assert(fabs(y - 1) < 1e-9); puts("ok"); return 0;
}
