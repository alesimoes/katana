/* Filtro de Kalman de velocidade constante: estima posicao e velocidade a partir de medidas ruidosas de posicao. */

typedef struct { double x, v, p00, p01, p11; } Kalman;        /* estado e covariancia (simetrica) */

/* incerteza inicial grande: a primeira medida manda */
void kalman_init(Kalman *k) { *k = (Kalman){.p00 = 1e6, .p11 = 1e6}; }
/* avanca dt; q = variancia da aceleracao (o quanto o alvo pode mudar de velocidade) */
void kalman_predict(Kalman *k, double dt, double q) {
    double d2 = dt * dt;
    k->x += dt * k->v;
    k->p00 += dt * (2 * k->p01 + dt * k->p11) + q * d2 * d2 / 4;
    k->p01 += dt * k->p11 + q * d2 * dt / 2;
    k->p11 += q * d2;
}
/* z = medida, r = variancia do ruido da medida; devolve a inovacao (util para recusar medida absurda) */
double kalman_update(Kalman *k, double z, double r) {
    double y = z - k->x, s = k->p00 + r, k0 = k->p00 / s, k1 = k->p01 / s;
    k->x += k0 * y; k->v += k1 * y;
    k->p11 -= k1 * k->p01; k->p01 *= 1 - k0; k->p00 *= 1 - k0;
    return y;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void) {
    Kalman k; kalman_init(&k); unsigned s = 1; double raw = 0, est = 0; int n = 0;
    for (int i = 0; i < 2000; i++) {
        double pos = 5 + 2 * i * 0.1, z = pos; for (int j = 0; j < 12; j++) { s = s * 1103515245u + 12345u; z += ((s >> 8) % 10000) / 10000.0 - 0.5; }     /* ruido quase normal, variancia 1 */
        kalman_predict(&k, 0.1, 1e-4); kalman_update(&k, z, 1);
        assert(k.p00 > 0 && k.p11 > 0 && k.p00 * k.p11 >= k.p01 * k.p01);
        if (i > 200) { raw += (z - pos) * (z - pos); est += (k.x - pos) * (k.x - pos); n++; }
    }
    assert(est < raw / 10 && fabs(k.v - 2) < 0.2);           /* erro bem menor que o da medida crua */
    puts("ok"); return 0;
}
