/* Cruzamento de segmentos e ponto em poligono, exatos com coordenadas inteiras ate 2^30 (sem divisao nem tolerancia). */
#include <stdint.h>

typedef struct { int64_t x, y; } SgPt;

/* 1 = b a esquerda de o->a, -1 = a direita, 0 = colinear */
static int sg_side(SgPt o, SgPt a, SgPt b) { int64_t c = (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); return (c > 0) - (c < 0); }
/* p colinear com a-b: esta dentro da caixa? */
static int sg_box(SgPt a, SgPt b, SgPt p) {
    return (a.x < b.x ? a.x : b.x) <= p.x && p.x <= (a.x > b.x ? a.x : b.x) && (a.y < b.y ? a.y : b.y) <= p.y && p.y <= (a.y > b.y ? a.y : b.y);
}
/* inclui toque na ponta e sobreposicao colinear */
int segments_intersect(SgPt a, SgPt b, SgPt c, SgPt d) {
    int p = sg_side(a, b, c), q = sg_side(a, b, d), r = sg_side(c, d, a), s = sg_side(c, d, b);
    if (p != q && r != s) return 1;
    return (!p && sg_box(a, b, c)) || (!q && sg_box(a, b, d)) || (!r && sg_box(c, d, a)) || (!s && sg_box(c, d, b));
}
/* poligono simples de n vertices: 1 = dentro, 0 = na borda, -1 = fora */
int point_in_polygon(const SgPt *v, int n, SgPt p) {
    int in = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        int s = sg_side(v[j], v[i], p);
        if (!s && sg_box(v[j], v[i], p)) return 0;
        if ((v[i].y > p.y) != (v[j].y > p.y) && (v[i].y > v[j].y ? s > 0 : s < 0)) in = !in;      /* raio para a direita */
    }
    return in ? 1 : -1;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#define P(a, b) ((SgPt){a, b})
int main(void) {
    assert(segments_intersect(P(0, 0), P(4, 4), P(0, 4), P(4, 0))); assert(!segments_intersect(P(0, 0), P(1, 1), P(2, 2), P(3, 3)));
    assert(segments_intersect(P(0, 0), P(2, 2), P(1, 1), P(3, 3))); assert(segments_intersect(P(0, 0), P(2, 0), P(2, 0), P(2, 5)));
    assert(!segments_intersect(P(0, 0), P(4, 0), P(2, 1), P(2, 5))); assert(segments_intersect(P(0, 0), P(4, 0), P(2, 0), P(2, 5)));
    assert(!segments_intersect(P(0, 0), P(0, 0), P(1, 0), P(2, 0)));
    unsigned s = 1;                                          /* contra o parametro racional exato */
    for (int t = 0; t < 20000; t++) {
        int64_t c[8]; for (int i = 0; i < 8; i++) { s = s * 1103515245u + 12345u; c[i] = (s >> 8) % 9; }
        int64_t rx = c[2] - c[0], ry = c[3] - c[1], sx = c[6] - c[4], sy = c[7] - c[5], den = rx * sy - ry * sx; if (!den) continue;
        int64_t tn = (c[4] - c[0]) * sy - (c[5] - c[1]) * sx, un = (c[4] - c[0]) * ry - (c[5] - c[1]) * rx;
        if (den < 0) { den = -den; tn = -tn; un = -un; }
        assert(segments_intersect(P(c[0], c[1]), P(c[2], c[3]), P(c[4], c[5]), P(c[6], c[7])) == (tn >= 0 && tn <= den && un >= 0 && un <= den));
    }
    SgPt l[] = {{0, 0}, {4, 0}, {4, 2}, {2, 2}, {2, 4}, {0, 4}};                 /* em L */
    for (int d = 0; d < 2; d++) {
        for (int x = -1; x <= 5; x++) for (int y = -1; y <= 5; y++) {
            int in = x > 0 && y > 0 && ((x < 4 && y < 2) || (x < 2 && y < 4)), closed = x >= 0 && y >= 0 && ((x <= 4 && y <= 2) || (x <= 2 && y <= 4));
            assert(point_in_polygon(l, 6, P(x, y)) == (in ? 1 : closed ? 0 : -1));
        }
        for (int i = 0; i < 3; i++) { SgPt t = l[i]; l[i] = l[5 - i]; l[5 - i] = t; }                    /* sentido contrario */
    }
    puts("ok"); return 0;
}
