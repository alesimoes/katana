/* AdamW: passo por parametro com medias moveis do gradiente e do seu quadrado, correcao de inicio e decaimento de peso separado do
 * gradiente. Compile com -lm. */
#include <math.h>
#include <stddef.h>

typedef struct { double lr, b1, b2, eps, decay; long t; } Adam;           /* comum: 1e-3, 0.9, 0.999, 1e-8, 0.01; t = 0 */

/* w pesos, g gradiente, m e v estado (comecam zerados) */
void adam_step(Adam *a, double *w, const double *g, double *m, double *v, size_t n) {
    a->t++;
    const double c1 = 1 - pow(a->b1, (double)a->t), c2 = 1 - pow(a->b2, (double)a->t);
    for (size_t i = 0; i < n; i++) {
        m[i] = a->b1 * m[i] + (1 - a->b1) * g[i]; v[i] = a->b2 * v[i] + (1 - a->b2) * g[i] * g[i];
        w[i] -= a->lr * (m[i] / c1 / (sqrt(v[i] / c2) + a->eps) + a->decay * w[i]);
    }
}
/* reduz o gradiente se a norma passar de max; devolve a norma original. Chame antes do passo */
double clip_norm(double *g, size_t n, double max) {
    double s = 0; for (size_t i = 0; i < n; i++) s += g[i] * g[i];
    s = sqrt(s); if (s > max) for (size_t i = 0; i < n; i++) g[i] *= max / s;
    return s;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    double w[2] = {1, 1}, g[2] = {1000, -0.001}, m[2] = {0}, v[2] = {0}; Adam a = {0.1, 0.9, 0.999, 1e-12, 0, 0};
    adam_step(&a, w, g, m, v, 2); assert(fabs(w[0] - 0.9) < 1e-9 && fabs(w[1] - 1.1) < 1e-6);            /* 1o passo = lr, qualquer que seja a escala */
    double x[2] = {-1.2, 1}, p[2] = {0}, q[2] = {0}; Adam b = {0.01, 0.9, 0.999, 1e-8, 0, 0};             /* funcao de Rosenbrock, mal condicionada */
    for (int i = 0; i < 20000; i++) { double d = x[1] - x[0] * x[0]; g[0] = -400 * x[0] * d - 2 * (1 - x[0]); g[1] = 200 * d; adam_step(&b, x, g, p, q, 2); }
    assert(fabs(x[0] - 1) < 1e-2 && fabs(x[1] - 1) < 2e-2);
    double z[1] = {4}, o[1] = {0}, r[1] = {0}, y[1] = {0}; Adam d = {0.1, 0.9, 0.999, 1e-8, 0.5, 0}; for (int i = 0; i < 10; i++) adam_step(&d, z, o, r, y, 1);
    assert(fabs(z[0] - 4 * pow(0.95, 10)) < 1e-12);           /* gradiente nulo: so o decaimento */
    double h[2] = {3, 4}; assert(clip_norm(h, 2, 1) == 5 && fabs(h[0] - .6) < 1e-15 && clip_norm(h, 2, 9) <= 1.0000001); puts("ok"); return 0;
}
