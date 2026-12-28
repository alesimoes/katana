/* ---------- studio/tech/bvh.c: arvore de caixas de 4 filhos (SAH por faixas): raio, sombra, ponto mais proximo, malha que se move ---------- */
typedef float TqF4 __attribute__((vector_size(16)));
typedef int32_t TqI4 __attribute__((vector_size(16)));
typedef struct { TqF4 lo[3], hi[3]; int32_t c[4]; } TqNode;      /* c: >= 0 no; -1 vazio; senao folha ~(inicio << 3 | n) */
typedef struct { const TqMesh *m; TqNode *nd; int n, cap; int *id; TqV (*tr)[3]; } TqBvh;      /* tr: canto e duas arestas, na ordem das folhas */
#ifdef _WIN32                          /* a CRT nao tem aligned_alloc, e o que ela alinha so sai com _aligned_free */
#define tq_node_alloc(n) _aligned_malloc((n), 32)
#define tq_node_free(p) _aligned_free(p)
#else
#define tq_node_alloc(n) aligned_alloc(32, (n))
#define tq_node_free(p) free(p)
#endif
typedef struct { TqV o, d; float t0, t1; } TqRay;
typedef struct { float t, u, v; int id; } TqHit;
typedef struct { TqBvh *b; TqV *lo, *hi, *ce; } TqBuild;
#define TQ_LEAF 4
static float tq_area(TqV lo, TqV hi) { const TqV d = tq_sub(hi, lo); return d.x < 0 ? 0 : d.x * d.y + d.y * d.z + d.z * d.x; }
static void tq_bounds(const TqBuild *B, int s, int e, TqV *lo, TqV *hi) { *lo = tq_g(TQ_BIG); *hi = tq_g(-TQ_BIG); for (int i = s; i < e; i++) { *lo = tq_vmin(*lo, B->lo[B->b->id[i]]); *hi = tq_vmax(*hi, B->hi[B->b->id[i]]); } }
static int tq_split(const TqBuild *B, int s, int e) {
    enum { NB = 16 }; int *id = B->b->id, bax = -1, bk = 0; float best = 1e30f; TqV cl = tq_g(TQ_BIG), ch = tq_g(-TQ_BIG); for (int i = s; i < e; i++) { cl = tq_vmin(cl, B->ce[id[i]]); ch = tq_vmax(ch, B->ce[id[i]]); }
    for (int ax = 0; ax < 3; ax++) {
        const float o = tq_ax(cl, ax), w = tq_ax(ch, ax) - o; if (w < 1e-9f) continue; int n[NB] = {0}; TqV lo[NB], hi[NB]; for (int k = 0; k < NB; k++) { lo[k] = tq_g(TQ_BIG); hi[k] = tq_g(-TQ_BIG); }
        for (int i = s; i < e; i++) { int k = (int)((tq_ax(B->ce[id[i]], ax) - o) / w * NB); if (k > NB - 1) k = NB - 1; if (k < 0) k = 0; n[k]++; lo[k] = tq_vmin(lo[k], B->lo[id[i]]); hi[k] = tq_vmax(hi[k], B->hi[id[i]]); }
        float ra[NB]; int rn[NB]; TqV l = tq_g(TQ_BIG), h = tq_g(-TQ_BIG); int c = 0; for (int k = NB - 1; k > 0; k--) { l = tq_vmin(l, lo[k]); h = tq_vmax(h, hi[k]); c += n[k]; ra[k] = tq_area(l, h); rn[k] = c; }
        l = tq_g(TQ_BIG); h = tq_g(-TQ_BIG); c = 0; for (int k = 0; k < NB - 1; k++) { l = tq_vmin(l, lo[k]); h = tq_vmax(h, hi[k]); c += n[k]; if (!c || !rn[k + 1]) continue; const float q = tq_area(l, h) * c + ra[k + 1] * rn[k + 1]; if (q < best) { best = q; bax = ax; bk = k; } }
    }
    if (bax < 0) return (s + e) / 2;
    const float o = tq_ax(cl, bax), w = tq_ax(ch, bax) - o; int i = s, j = e - 1;
    while (i <= j) { int k = (int)((tq_ax(B->ce[id[i]], bax) - o) / w * NB); if (k > NB - 1) k = NB - 1; if (k <= bk) i++; else { const int t = id[i]; id[i] = id[j]; id[j--] = t; } }
    return i <= s || i >= e ? (s + e) / 2 : i;
}
static int tq_build(TqBuild *B, int s, int e) {
    TqBvh *b = B->b; if (b->n == b->cap) { b->cap = b->cap * 2 + 64; TqNode *q = tq_node_alloc((size_t)b->cap * sizeof(TqNode)); if (!q) die("studio: out of memory"); if (b->nd) memcpy(q, b->nd, (size_t)b->n * sizeof(TqNode)); tq_node_free(b->nd); b->nd = q; }
    const int me = b->n++; int rs[4] = {s}, re[4] = {e}, n = 1; TqV lo[4], hi[4]; tq_bounds(B, s, e, &lo[0], &hi[0]);
    while (n < 4) { int k = -1; float w = 0; for (int i = 0; i < n; i++) if (re[i] - rs[i] > TQ_LEAF && (tq_area(lo[i], hi[i]) + 1e-20f) * (re[i] - rs[i]) > w) { w = (tq_area(lo[i], hi[i]) + 1e-20f) * (re[i] - rs[i]); k = i; } if (k < 0) break; const int m = tq_split(B, rs[k], re[k]); rs[n] = m; re[n] = re[k]; re[k] = m; tq_bounds(B, rs[k], re[k], &lo[k], &hi[k]); tq_bounds(B, rs[n], re[n], &lo[n], &hi[n]); n++; }
    int c[4]; for (int i = 0; i < 4; i++) c[i] = i >= n ? -1 : re[i] - rs[i] <= TQ_LEAF ? ~(rs[i] << 3 | (re[i] - rs[i])) : tq_build(B, rs[i], re[i]);
    TqNode *q = &b->nd[me]; for (int i = 0; i < 4; i++) { q->c[i] = c[i]; for (int k = 0; k < 3; k++) { q->lo[k][i] = i < n ? tq_ax(lo[i], k) : TQ_BIG; q->hi[k][i] = i < n ? tq_ax(hi[i], k) : -TQ_BIG; } }
    return me;
}
static void tq_bvh_tris(TqBvh *b) { for (int i = 0; i < b->m->nt; i++) { const int *t = b->m->t[b->id[i]]; const TqV a = b->m->p[t[0]]; b->tr[i][0] = a; b->tr[i][1] = tq_sub(b->m->p[t[1]], a); b->tr[i][2] = tq_sub(b->m->p[t[2]], a); } }
static void tq_bvh_make(TqBvh *b, const TqMesh *m) {
    memset(b, 0, sizeof *b); b->m = m; const size_t n = (size_t)m->nt; b->id = xalloc(n, 4); b->tr = xalloc(n, sizeof *b->tr); TqBuild B = {b, xalloc(n, sizeof(TqV)), xalloc(n, sizeof(TqV)), xalloc(n, sizeof(TqV))};
    for (int i = 0; i < m->nt; i++) { const TqV a = m->p[m->t[i][0]], c = m->p[m->t[i][1]], d = m->p[m->t[i][2]]; b->id[i] = i; B.lo[i] = tq_vmin(a, tq_vmin(c, d)); B.hi[i] = tq_vmax(a, tq_vmax(c, d)); B.ce[i] = tq_mul(tq_add(B.lo[i], B.hi[i]), .5f); }
    if (n) tq_build(&B, 0, m->nt);
    tq_bvh_tris(b); free(B.lo); free(B.hi); free(B.ce);
}
static void tq_bvh_free(TqBvh *b) { tq_node_free(b->nd); free(b->id); free(b->tr); memset(b, 0, sizeof *b); }
/* os pontos da malha mudaram de lugar, os triangulos sao os mesmos: refaz so as caixas */
static void tq_bvh_refit(TqBvh *b) {
    tq_bvh_tris(b);
    for (int i = b->n - 1; i >= 0; i--) { TqNode *q = &b->nd[i]; for (int k = 0; k < 4; k++) {      /* o filho vem sempre depois do pai */
        TqV lo = tq_g(TQ_BIG), hi = tq_g(-TQ_BIG); if (q->c[k] == -1) continue;
        if (q->c[k] >= 0) { const TqNode *s = &b->nd[q->c[k]]; for (int j = 0; j < 4; j++) { lo = tq_vmin(lo, tq_v(s->lo[0][j], s->lo[1][j], s->lo[2][j])); hi = tq_vmax(hi, tq_v(s->hi[0][j], s->hi[1][j], s->hi[2][j])); } }
        else { const int l = ~q->c[k]; for (int j = l >> 3; j < (l >> 3) + (l & 7); j++) for (int e = 0; e < 3; e++) { const TqV p = b->m->p[b->m->t[b->id[j]][e]]; lo = tq_vmin(lo, p); hi = tq_vmax(hi, p); } }
        for (int e = 0; e < 3; e++) { q->lo[e][k] = tq_ax(lo, e); q->hi[e][k] = tq_ax(hi, e); } } }
}
/* any: qualquer acerto serve (sombra) */
static int tq_bvh_ray(const TqBvh *b, const TqRay *r, TqHit *h, int any) {
    if (!b->n) return 0;
    float iv[3]; for (int k = 0; k < 3; k++) { const float d = tq_ax(r->d, k); iv[k] = 1 / (fabsf(d) < 1e-12f ? (d < 0 ? -1e-12f : 1e-12f) : d); }
    int st[128], sp = 0, hit = 0; float sd[128]; float t1 = r->t1; st[0] = 0; sd[0] = r->t0; sp = 1; const float o[3] = {r->o.x, r->o.y, r->o.z};
    while (sp) {
        int c = st[--sp]; if (sd[sp] > t1) continue;
        if (c < 0) {
            const int l = ~c; for (int i = l >> 3; i < (l >> 3) + (l & 7); i++) {      /* Moller e Trumbore 1997 */
                const TqV *q = b->tr[i], p = tq_cross(r->d, q[2]); const float det = tq_dot(q[1], p); if (fabsf(det) < 1e-20f) continue; const float id = 1 / det; const TqV s = tq_sub(r->o, q[0]); const float u = tq_dot(s, p) * id; if (u < -1e-6f || u > 1 + 1e-6f) continue;
                const TqV w = tq_cross(s, q[1]); const float v = tq_dot(r->d, w) * id; if (v < -1e-6f || u + v > 1 + 1e-6f) continue; const float t = tq_dot(q[2], w) * id; if (t <= r->t0 || t >= t1) continue;
                t1 = t; hit = 1; h->t = t; h->u = u; h->v = v; h->id = b->id[i]; if (any) return 1;
            }
            continue;
        }
        const TqNode *n = &b->nd[c]; TqF4 lo = (TqF4){r->t0, r->t0, r->t0, r->t0}, hi = (TqF4){t1, t1, t1, t1};
        for (int k = 0; k < 3; k++) { const TqF4 a = ((iv[k] >= 0 ? n->lo[k] : n->hi[k]) - o[k]) * iv[k], z = ((iv[k] >= 0 ? n->hi[k] : n->lo[k]) - o[k]) * iv[k] * 1.0000004f; const TqI4 m = a > lo, w = z < hi; lo = (TqF4)((m & (TqI4)a) | (~m & (TqI4)lo)); hi = (TqF4)((w & (TqI4)z) | (~w & (TqI4)hi)); }
        const int s0 = sp; for (int k = 0; k < 4; k++) if (n->c[k] != -1 && lo[k] <= hi[k]) { int j = sp++; const float d = lo[k]; while (j > s0 && sd[j - 1] < d) { sd[j] = sd[j - 1]; st[j] = st[j - 1]; j--; } sd[j] = d; st[j] = n->c[k]; }
    }
    return hit;
}
/* ponto do triangulo mais perto de p (Ericson 2005); diz tambem em que parte caiu: 0 face, 1..3 canto, 4..6 aresta */
static TqV tq_tri_near(TqV p, TqV a, TqV b, TqV c, float *bu, float *bv) {
    const TqV ab = tq_sub(b, a), ac = tq_sub(c, a), ap = tq_sub(p, a); const float d1 = tq_dot(ab, ap), d2 = tq_dot(ac, ap); float u, v;
#define TQ_NEAR(U, V) do { u = U; v = V; *bu = u; *bv = v; return tq_mad(tq_mad(a, ab, u), ac, v); } while (0)
    if (d1 <= 0 && d2 <= 0) TQ_NEAR(0, 0);
    const TqV bp = tq_sub(p, b); const float d3 = tq_dot(ab, bp), d4 = tq_dot(ac, bp); if (d3 >= 0 && d4 <= d3) TQ_NEAR(1, 0);
    const float vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) TQ_NEAR(d1 / (d1 - d3), 0);
    const TqV cp = tq_sub(p, c); const float d5 = tq_dot(ab, cp), d6 = tq_dot(ac, cp); if (d6 >= 0 && d5 <= d6) TQ_NEAR(0, 1);
    const float vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) TQ_NEAR(0, d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); TQ_NEAR(1 - w, w); }
    const float s = va + vb + vc, k = fabsf(s) > 1e-30f ? 1 / s : 0; TQ_NEAR(vb * k, vc * k);
}
typedef struct { TqV p; float d, u, v; int id; } TqNear;
static int tq_bvh_near(const TqBvh *b, TqV p, float maxd, TqNear *h) {
    if (!b->n) return 0;
    int st[128], sp = 1, ok = 0; float sd[128], best = maxd * maxd; st[0] = 0; sd[0] = 0;
    while (sp) {
        const int c = st[--sp]; if (sd[sp] >= best) continue;
        if (c < 0) { const int l = ~c; for (int i = l >> 3; i < (l >> 3) + (l & 7); i++) { const TqV *q = b->tr[i]; float u, v; const TqV n = tq_tri_near(p, q[0], tq_add(q[0], q[1]), tq_add(q[0], q[2]), &u, &v), d = tq_sub(p, n); const float e = tq_dot(d, d); if (e < best) { best = e; ok = 1; h->p = n; h->u = u; h->v = v; h->id = b->id[i]; } } continue; }
        const TqNode *n = &b->nd[c]; const int s0 = sp;
        for (int k = 0; k < 4; k++) { if (n->c[k] == -1) continue; const float x = fmaxf(fmaxf(n->lo[0][k] - p.x, p.x - n->hi[0][k]), 0), y = fmaxf(fmaxf(n->lo[1][k] - p.y, p.y - n->hi[1][k]), 0), z = fmaxf(fmaxf(n->lo[2][k] - p.z, p.z - n->hi[2][k]), 0), d = x * x + y * y + z * z; if (d >= best) continue; int j = sp++; while (j > s0 && sd[j - 1] < d) { sd[j] = sd[j - 1]; st[j] = st[j - 1]; j--; } sd[j] = d; st[j] = n->c[k]; }
    }
    if (ok) h->d = sqrtf(best);
    return ok;
}
