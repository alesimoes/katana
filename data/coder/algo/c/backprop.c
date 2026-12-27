/* Retropropagacao numa rede de uma camada oculta: tanh, saida linear, erro quadratico medio, descida de gradiente.
 * Compile com -lm. O jeito de conferir qualquer passo para tras e comparar com a diferenca finita (ver os testes). */
#include <math.h>
#include <string.h>

#define NN_IN 2
#define NN_HID 8
#define NN_OUT 1
typedef struct { double w1[NN_HID][NN_IN], b1[NN_HID], w2[NN_OUT][NN_HID], b2[NN_OUT]; } Net;   /* pesos, ou gradientes */

void nn_forward(const Net *n, const double *x, double *h, double *y) {
    for (int j = 0; j < NN_HID; j++) { double s = n->b1[j]; for (int i = 0; i < NN_IN; i++) s += n->w1[j][i] * x[i]; h[j] = tanh(s); }
    for (int k = 0; k < NN_OUT; k++) { y[k] = n->b2[k]; for (int j = 0; j < NN_HID; j++) y[k] += n->w2[k][j] * h[j]; }
}
/* perda media do lote; g recebe o gradiente */
double nn_grad(const Net *n, const double (*x)[NN_IN], const double (*t)[NN_OUT], int m, Net *g) {
    double loss = 0; memset(g, 0, sizeof *g);
    for (int s = 0; s < m; s++) {
        double h[NN_HID], y[NN_OUT], dh[NN_HID] = {0}; nn_forward(n, x[s], h, y);
        for (int k = 0; k < NN_OUT; k++) {
            double e = y[k] - t[s][k], d = 2 * e / m; loss += e * e / m;
            g->b2[k] += d;
            for (int j = 0; j < NN_HID; j++) { g->w2[k][j] += d * h[j]; dh[j] += d * n->w2[k][j]; }
        }
        for (int j = 0; j < NN_HID; j++) {
            double d = dh[j] * (1 - h[j] * h[j]);            /* derivada de tanh */
            g->b1[j] += d; for (int i = 0; i < NN_IN; i++) g->w1[j][i] += d * x[s][i];
        }
    }
    return loss;
}
void nn_step(Net *n, const Net *g, double lr) {
    double *p = (double *)n; const double *q = (const double *)g;       /* a struct so tem double */
    for (size_t i = 0; i < sizeof *n / sizeof *p; i++) p[i] -= lr * q[i];
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    const double x[4][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}}, t[4][1] = {{0}, {1}, {1}, {0}}; Net n, g, tmp;
    double *p = (double *)&n, *q = (double *)&g; unsigned s = 3; const size_t np = sizeof n / sizeof *p;
    for (size_t i = 0; i < np; i++) { s = s * 1103515245u + 12345u; p[i] = ((s >> 8) % 2000) / 1000.0 - 1; }
    nn_grad(&n, x, t, 4, &g);
    for (size_t i = 0; i < np; i++) {                        /* diferenca finita central */
        double o = p[i], e = 1e-5; p[i] = o + e; double a = nn_grad(&n, x, t, 4, &tmp); p[i] = o - e; double b = nn_grad(&n, x, t, 4, &tmp); p[i] = o;
        assert(fabs((a - b) / (2 * e) - q[i]) < 1e-6);
    }
    double loss = 1; for (int k = 0; k < 5000; k++) { loss = nn_grad(&n, x, t, 4, &g); nn_step(&n, &g, 0.1); }
    assert(loss < 1e-3); puts("ok"); return 0;               /* aprendeu o ou-exclusivo */
}
