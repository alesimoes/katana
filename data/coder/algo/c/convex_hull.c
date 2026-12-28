/* Fecho convexo por cadeia monotona (Andrew). Coordenadas inteiras ate 2^30: orientacao exata em 64 bits. */
#include <stdint.h>
#include <stdlib.h>

typedef struct { int64_t x, y; } Pt;

static int64_t cross(Pt o, Pt a, Pt b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
static int pt_cmp(const void *a, const void *b) {
    const Pt *p = a, *q = b; return p->x != q->x ? (p->x > q->x) - (p->x < q->x) : (p->y > q->y) - (p->y < q->y);
}
/* ordena p; hull precisa de n+1 posicoes; devolve os vertices em sentido anti-horario, sem pontos colineares */
size_t convex_hull(Pt *p, size_t n, Pt *hull) {
    size_t k = 0, m = 0;
    qsort(p, n, sizeof *p, pt_cmp);
    for (size_t i = 0; i < n; i++) if (!i || pt_cmp(&p[i], &p[m - 1])) p[m++] = p[i];      /* tira repetidos */
    if (m < 3) { for (size_t i = 0; i < m; i++) hull[i] = p[i]; return m; }
    for (size_t i = 0; i < m; i++) { while (k >= 2 && cross(hull[k - 2], hull[k - 1], p[i]) <= 0) k--; hull[k++] = p[i]; }
    for (size_t i = m - 1, low = k + 1; i-- > 0;) { while (k >= low && cross(hull[k - 2], hull[k - 1], p[i]) <= 0) k--; hull[k++] = p[i]; }
    return k - 1;                                            /* o ultimo repete o primeiro */
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    Pt sq[] = {{0, 0}, {2, 0}, {2, 2}, {0, 2}, {1, 1}, {1, 0}, {0, 0}}, h[64]; assert(convex_hull(sq, 7, h) == 4);
    Pt line[] = {{0, 0}, {1, 1}, {2, 2}, {3, 3}}; assert(convex_hull(line, 4, h) == 2 && h[0].x == 0 && h[1].x == 3);
    assert(convex_hull(line, 0, h) == 0); unsigned s = 1;
    for (int t = 0; t < 500; t++) {
        Pt p[50]; for (int i = 0; i < 50; i++) { s = s * 1103515245u + 12345u; p[i].x = (s >> 8) % 40; s = s * 1103515245u + 12345u; p[i].y = (s >> 8) % 40; }
        size_t k = convex_hull(p, 50, h); assert(k >= 3);
        for (size_t i = 0; i < k; i++) {                     /* estritamente convexo e contem todos */
            assert(cross(h[i], h[(i + 1) % k], h[(i + 2) % k]) > 0);
            for (int j = 0; j < 50; j++) assert(cross(h[i], h[(i + 1) % k], p[j]) >= 0);
        }
    }
    puts("ok"); return 0;
}
