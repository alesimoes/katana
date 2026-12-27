/* Par de pontos mais proximo no plano por divisao e conquista. Compile com -lm. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double x, y; } CpPt;
static int cp_byx(const void *a, const void *b) { const CpPt *p = a, *q = b; return p->x != q->x ? (p->x > q->x) - (p->x < q->x) : (p->y > q->y) - (p->y < q->y); }
static double cp_d2(CpPt a, CpPt b) { double x = a.x - b.x, y = a.y - b.y; return x * x + y * y; }

/* p ordenado por x na entrada e por y na saida; best = menor distancia ao quadrado ate agora */
static void cp_rec(CpPt *p, CpPt *t, size_t n, double *best, CpPt out[2]) {
    if (n < 2) return;
    size_t m = n / 2, i = 0, j = m, k = 0; double mid = p[m].x;
    cp_rec(p, t, m, best, out); cp_rec(p + m, t, n - m, best, out);
    while (i < m || j < n) t[k++] = j == n || (i < m && p[i].y <= p[j].y) ? p[i++] : p[j++];
    memcpy(p, t, n * sizeof *p); k = 0;
    for (i = 0; i < n; i++) {                                /* faixa central: poucos vizinhos por ponto */
        double dx = p[i].x - mid; if (dx * dx >= *best) continue;
        for (j = k; j-- > 0;) {
            double dy = p[i].y - t[j].y, d; if (dy * dy >= *best) break;
            if ((d = cp_d2(p[i], t[j])) < *best) { *best = d; out[0] = t[j]; out[1] = p[i]; }
        }
        t[k++] = p[i];
    }
}
/* reordena p; devolve a distancia (INFINITY com menos de 2 pontos, NAN sem memoria) */
double closest_pair(CpPt *p, size_t n, CpPt out[2]) {
    double best = INFINITY; CpPt *t = malloc((n + 1) * sizeof *t); if (!t) return NAN;
    qsort(p, n, sizeof *p, cp_byx); cp_rec(p, t, n, &best, out); free(t); return sqrt(best);
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    unsigned s = 1; CpPt o[2]; assert(isinf(closest_pair(o, 1, o)));
    for (int t = 0; t < 400; t++) {
        CpPt p[120]; int n = 2 + t % 118; double b = INFINITY;
        for (int i = 0; i < n; i++) { s = s * 1103515245u + 12345u; p[i].x = t % 5 ? (s >> 8) % 10000 : 7; s = s * 1103515245u + 12345u; p[i].y = (s >> 8) % 10000; }
        for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) b = fmin(b, cp_d2(p[i], p[j]));
        double d = closest_pair(p, (size_t)n, o); assert(d == sqrt(b) && cp_d2(o[0], o[1]) == b);
    }
    puts("ok"); return 0;
}
