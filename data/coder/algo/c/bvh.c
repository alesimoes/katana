/* Hierarquia de caixas (BVH) para lancar raios em triangulos: divisao pela mediana no eixo mais longo, cruzamento
 * raio-triangulo de Moller e Trumbore. Compile com -lm. Para cenas grandes, troque a mediana pela heuristica de area (SAH). */
#include <math.h>
#include <stdlib.h>

typedef struct { float v[3]; } V3;
typedef struct { V3 a, b, c; } Tri;
typedef struct { float lo[3], hi[3]; int left, first, count; } BvNode;       /* folha: count > 0; interno: filhos left e left+1 */
typedef struct { BvNode *node; int nnode; int *idx; const Tri *tri; } Bvh;

static V3 v3_sub(V3 a, V3 b) { return (V3){{a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2]}}; }
static float v3_dot(V3 a, V3 b) { return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2]; }
static V3 v3_cross(V3 a, V3 b) { return (V3){{a.v[1] * b.v[2] - a.v[2] * b.v[1], a.v[2] * b.v[0] - a.v[0] * b.v[2], a.v[0] * b.v[1] - a.v[1] * b.v[0]}}; }

/* distancia t > 0 ao longo de d, ou INFINITY */
float ray_triangle(V3 o, V3 d, const Tri *t) {
    V3 e1 = v3_sub(t->b, t->a), e2 = v3_sub(t->c, t->a), p = v3_cross(d, e2); float det = v3_dot(e1, p);
    if (fabsf(det) < 1e-12f) return INFINITY;                /* paralelo */
    V3 s = v3_sub(o, t->a), q; float u = v3_dot(s, p) / det; if (u < 0 || u > 1) return INFINITY;
    q = v3_cross(s, e1); float v = v3_dot(d, q) / det; if (v < 0 || u + v > 1) return INFINITY;
    float x = v3_dot(e2, q) / det; return x > 1e-6f ? x : INFINITY;
}
static float bv_mid(const Tri *t, int k) { return t->a.v[k] + t->b.v[k] + t->c.v[k]; }
static void bv_build(Bvh *b, int x, int first, int n) {
    BvNode *q = &b->node[x]; int k = 0;
    for (int i = 0; i < 3; i++) { q->lo[i] = INFINITY; q->hi[i] = -INFINITY; }
    for (int i = first; i < first + n; i++) for (int j = 0; j < 3; j++) {
        const Tri *t = &b->tri[b->idx[i]];
        q->lo[j] = fminf(q->lo[j], fminf(t->a.v[j], fminf(t->b.v[j], t->c.v[j]))); q->hi[j] = fmaxf(q->hi[j], fmaxf(t->a.v[j], fmaxf(t->b.v[j], t->c.v[j])));
    }
    q->first = first; q->count = n; if (n <= 4) return;
    for (int i = 1; i < 3; i++) if (q->hi[i] - q->lo[i] > q->hi[k] - q->lo[k]) k = i;
    int lo = first, hi = first + n - 1, m = first + n / 2;   /* selecao da mediana */
    while (lo < hi) {
        float pv = bv_mid(&b->tri[b->idx[(lo + hi) / 2]], k); int i = lo, j = hi;
        while (i <= j) {
            while (bv_mid(&b->tri[b->idx[i]], k) < pv) i++;
            while (bv_mid(&b->tri[b->idx[j]], k) > pv) j--;
            if (i <= j) { int t = b->idx[i]; b->idx[i++] = b->idx[j]; b->idx[j--] = t; }
        }
        if (m <= j) hi = j; else if (m >= i) lo = i; else break;
    }
    q->count = 0; q->left = b->nnode; b->nnode += 2; int l = q->left;
    bv_build(b, l, first, m - first); bv_build(b, l + 1, m, first + n - m);
}
/* n >= 1; 0 = sem memoria */
int bvh_init(Bvh *b, const Tri *t, int n) {
    b->node = malloc(sizeof(BvNode) * 2 * (size_t)n); b->idx = malloc(sizeof(int) * (size_t)n); b->tri = t; b->nnode = 1;
    if (!b->node || !b->idx) return 0;
    for (int i = 0; i < n; i++) b->idx[i] = i;
    bv_build(b, 0, 0, n); return 1;
}
static float bv_box(const BvNode *q, V3 o, V3 inv, float best) {
    float t0 = 0, t1 = best;
    for (int i = 0; i < 3; i++) { float a = (q->lo[i] - o.v[i]) * inv.v[i], b = (q->hi[i] - o.v[i]) * inv.v[i]; t0 = fmaxf(t0, fminf(a, b)); t1 = fminf(t1, fmaxf(a, b)); }
    return t0 <= t1 ? t0 : INFINITY;
}
/* triangulo mais proximo (indice em tri) ou -1; *t = distancia */
int bvh_hit(const Bvh *b, V3 o, V3 d, float *t) {
    int st[64], n = 0, hit = -1; V3 inv = {{1 / d.v[0], 1 / d.v[1], 1 / d.v[2]}}; *t = INFINITY; st[n++] = 0;
    while (n) {
        const BvNode *q = &b->node[st[--n]]; if (bv_box(q, o, inv, *t) == INFINITY) continue;
        for (int i = q->first; i < q->first + q->count; i++) { float x = ray_triangle(o, d, &b->tri[b->idx[i]]); if (x < *t) { *t = x; hit = b->idx[i]; } }
        if (!q->count) {                                     /* o filho mais perto sai primeiro da pilha */
            int near = bv_box(&b->node[q->left], o, inv, *t) <= bv_box(&b->node[q->left + 1], o, inv, *t) ? 0 : 1;
            st[n++] = q->left + !near; st[n++] = q->left + near;
        }
    }
    return hit;
}
void bvh_free(Bvh *b) { free(b->node); free(b->idx); }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static unsigned s = 1;
static float rf(float r) { s = s * 1103515245u + 12345u; return ((float)((s >> 8) % 20001) / 10000 - 1) * r; }
int main(void) {
    enum { N = 1000 }; static Tri t[N]; Bvh b; int hits = 0;
    for (int i = 0; i < N; i++) { V3 c = {{rf(10), rf(10), rf(10)}}; V3 *p = &t[i].a; for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) p[k].v[j] = c.v[j] + rf(1); }
    assert(bvh_init(&b, t, N));
    for (int r = 0; r < 1000; r++) {
        V3 o = {{rf(15), rf(15), rf(15)}}, d = {{rf(1), rf(1), rf(1)}}; float x, best = INFINITY; if (r % 10 == 0) d.v[1] = d.v[2] = 0;
        for (int i = 0; i < N; i++) best = fminf(best, ray_triangle(o, d, &t[i]));
        int h = bvh_hit(&b, o, d, &x); assert(x == best && (h >= 0) == (best < INFINITY)); hits += h >= 0;
    }
    assert(hits > 100); bvh_free(&b);
    Tri u = {{{0, 0, 5}}, {{1, 0, 5}}, {{0, 1, 5}}}; V3 o = {{.2f, .2f, 0}}, d = {{0, 0, 1}}, e = {{0, 0, -1}}; assert(ray_triangle(o, d, &u) == 5 && ray_triangle(o, e, &u) == INFINITY);
    puts("ok"); return 0;
}
