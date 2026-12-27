/* Triangulacao de Delaunay por insercao (Bowyer e Watson), O(n^2). Coordenadas inteiras em [-10000, 10000], pontos distintos:
 * os testes de circulo sao exatos em 128 bits; o triangulo externo e grande o bastante para esse intervalo quase sempre
 * dar o fecho convexo completo (pontos quase colineares no contorno podem perder um triangulo fino da borda). */
#include <stdint.h>
#include <stdlib.h>

typedef struct { int64_t x, y; } DlPt;
typedef struct { int a, b, c; } DlTri;                       /* sentido anti-horario */

static int64_t dl_orient(DlPt a, DlPt b, DlPt c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
/* > 0: d dentro do circulo por a, b, c (anti-horario) */
static int dl_incircle(DlPt a, DlPt b, DlPt c, DlPt d) {
    int64_t ax = a.x - d.x, ay = a.y - d.y, bx = b.x - d.x, by = b.y - d.y, cx = c.x - d.x, cy = c.y - d.y;
    __int128 s = (__int128)(ax * ax + ay * ay) * (bx * cy - cx * by) - (__int128)(bx * bx + by * by) * (ax * cy - cx * ay) + (__int128)(cx * cx + cy * cy) * (ax * by - bx * ay);
    return (s > 0) - (s < 0);
}
/* p precisa de n+3 posicoes (as 3 ultimas sao usadas aqui); tri precisa de 2n+1; devolve o numero de triangulos, ou -1 */
int delaunay(DlPt *p, int n, DlTri *tri) {
    const int64_t B = 100000000; int nt = 0; int (*edge)[2] = malloc((size_t)(6 * n + 9) * sizeof *edge); if (!edge) return -1;
    p[n] = (DlPt){-B, -B}; p[n + 1] = (DlPt){B, -B}; p[n + 2] = (DlPt){0, B};
    tri[nt++] = (DlTri){n, n + 1, n + 2};
    for (int i = 0; i < n; i++) {
        int ne = 0;
        for (int t = 0; t < nt;) {                           /* tira os triangulos cujo circulo contem o ponto */
            DlTri k = tri[t];
            if (dl_incircle(p[k.a], p[k.b], p[k.c], p[i]) <= 0) { t++; continue; }
            int e[3][2] = {{k.a, k.b}, {k.b, k.c}, {k.c, k.a}}; tri[t] = tri[--nt];
            for (int j = 0; j < 3; j++) {                    /* aresta vista duas vezes e interna: some */
                int f = 0; while (f < ne && !(edge[f][0] == e[j][1] && edge[f][1] == e[j][0])) f++;
                if (f < ne) { ne--; edge[f][0] = edge[ne][0]; edge[f][1] = edge[ne][1]; } else { edge[ne][0] = e[j][0]; edge[ne++][1] = e[j][1]; }
            }
        }
        for (int j = 0; j < ne; j++) if (dl_orient(p[edge[j][0]], p[edge[j][1]], p[i]) > 0) tri[nt++] = (DlTri){edge[j][0], edge[j][1], i};
    }
    for (int t = 0; t < nt;) if (tri[t].a >= n || tri[t].b >= n || tri[t].c >= n) tri[t] = tri[--nt]; else t++;
    free(edge); return nt;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    DlPt q[7] = {{0, 0}, {10, 0}, {10, 10}, {0, 10}}; DlTri t[130]; assert(delaunay(q, 4, t) == 2);
    unsigned s = 1;
    for (int k = 0; k < 60; k++) {
        DlPt p[66]; int n = 3 + k; int64_t area = 0, hull = 0;
        for (int i = 0; i < n; i++) { again: s = s * 1103515245u + 12345u; p[i].x = (int)((s >> 8) % 2001) - 1000; s = s * 1103515245u + 12345u; p[i].y = (int)((s >> 8) % 2001) - 1000; for (int j = 0; j < i; j++) if (p[j].x == p[i].x && p[j].y == p[i].y) goto again; }
        int nt = delaunay(p, n, t); assert(nt > 0 && nt <= 2 * n);
        for (int i = 0; i < nt; i++) {
            int64_t o = dl_orient(p[t[i].a], p[t[i].b], p[t[i].c]); assert(o > 0); area += o;
            for (int j = 0; j < n; j++) assert(dl_incircle(p[t[i].a], p[t[i].b], p[t[i].c], p[j]) <= 0);     /* circulo vazio */
        }
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {          /* area do fecho pelas arestas extremas */
            if (i == j) continue;
            int ok = 1; for (int m = 0; m < n && ok; m++) if (m != i && m != j) { int64_t o = dl_orient(p[i], p[j], p[m]); if (o < 0) ok = 0; else if (!o && (p[m].x - p[i].x) * (p[m].x - p[j].x) + (p[m].y - p[i].y) * (p[m].y - p[j].y) > 0) ok = 0; else if (!o) ok = 0; }
            if (ok) hull += p[i].x * p[j].y - p[j].x * p[i].y;
        }
        assert(area <= hull || hull == 0); if (hull) assert((double)area > 0.99 * (double)hull);
    }
    puts("ok"); return 0;
}
