/* ---------- estudio, ver: luz de dentro de um ambiente (docs/studio/view.md) ----------
 * Camera dentro do modelo e luzes no arquivo (KHR_lights_punctual): em vez da luz de estudio, a do proprio lugar. Raios numa arvore de
 * caixas dao a sombra de cada lampada e do sol, o ceu que entra pelas janelas, duas batidas de luz indireta (filtrada preservando as
 * quinas) e o reflexo dos espelhos. A exposicao sai da propria imagem. Vidro deixa passar; o que emite luz nao faz sombra. */
typedef struct { VwV3 lo, hi; int a, n; } VwBox;      /* n > 0: folha com os triangulos a..a+n; 0: filhos a e a + 1 */
typedef struct { VwBox *b; int nb, n; int *id; VwV3 *p; uint8_t *glow; } VwBvh;
typedef struct { VwV3 p, c; float range; } VwLum;
typedef struct {
    const VwScene *s; const VwGeo *g; const VwBvh *t; const VwCam *cam; const int32_t *id; VwLum *l; int nl, w, h, ss; VwV3 *avg, sun, amb;      /* avg: cor media de cada material */
    VwV3 *gp, *gn, *irr, *tmp; int step; uint8_t *use;
} VwRoomL;
#define VW_SKY 9.0f      /* claridade do ceu e do sol na mesma unidade das lampadas, para um fim de tarde: as duas aparecem */
#define VW_SUN 30.0f
#define VW_GLOW 7.0f
static VwV3 vw_brdf(VwV3 n, VwV3 v, VwV3 l, VwV3 dif, VwV3 f0, float a);

static float vw_ax(VwV3 v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }
static float vw_area(VwV3 lo, VwV3 hi) { const VwV3 d = vw3_sub(hi, lo); return d.x < 0 ? 0 : d.x * d.y + d.y * d.z + d.z * d.x; }
static VwBvh *vw_bvh_make(const VwScene *s, const VwGeo *g) {
    VwBvh *t = xalloc(1, sizeof *t); int n = 0; t->id = xalloc((size_t)g->nt + 1, sizeof(int)); VwV3 *c = xalloc((size_t)g->nt + 1, sizeof(VwV3)), *lo = xalloc((size_t)g->nt + 1, sizeof(VwV3)), *hi = xalloc((size_t)g->nt + 1, sizeof(VwV3));
    for (int i = 0; i < g->nt; i++) {
        const VwTri *q = &g->tri[i]; if (s->mat[s->prim[g->inst[q->inst].prim].mat].mode == VW_BLEND) continue; const VwV3 A = g->p[q->v[0]], B = g->p[q->v[1]], C = g->p[q->v[2]];
        lo[i] = vw3_min(A, vw3_min(B, C)); hi[i] = vw3_max(A, vw3_max(B, C)); c[i] = vw3_mul(vw3_add(lo[i], hi[i]), 0.5f); t->id[n++] = i;
    }
    t->n = n; t->b = xalloc((size_t)n * 2 + 2, sizeof(VwBox)); t->nb = 1; int st[128], ns = 0; t->b[0].a = 0; t->b[0].n = n; st[ns++] = 0;
    while (ns) {
        const int k = st[--ns], a = t->b[k].a, m = t->b[k].n; VwV3 L = vw_v3(1e18f, 1e18f, 1e18f), H = vw_v3(-1e18f, -1e18f, -1e18f), cl = L, ch = H;
        for (int i = a; i < a + m; i++) { const int q = t->id[i]; L = vw3_min(L, lo[q]); H = vw3_max(H, hi[q]); cl = vw3_min(cl, c[q]); ch = vw3_max(ch, c[q]); }
        t->b[k].lo = L; t->b[k].hi = H; if (m <= 4 || ns > 120) continue;
        const VwV3 e = vw3_sub(ch, cl); const int ax = e.x > e.y ? (e.x > e.z ? 0 : 2) : e.y > e.z ? 1 : 2; const float w = vw_ax(e, ax), o = vw_ax(cl, ax); int mid = a + m / 2;
        if (w > 1e-9f) {
            enum { B = 16 }; VwV3 bl[B], bh[B]; int bn[B] = {0}; for (int i = 0; i < B; i++) { bl[i] = vw_v3(1e18f, 1e18f, 1e18f); bh[i] = vw_v3(-1e18f, -1e18f, -1e18f); } const float f = (float)B * 0.9999f / w;
            for (int i = a; i < a + m; i++) { const int q = t->id[i], z = (int)((vw_ax(c[q], ax) - o) * f); bn[z]++; bl[z] = vw3_min(bl[z], lo[q]); bh[z] = vw3_max(bh[z], hi[q]); }
            float ra[B]; int rn[B]; VwV3 u = vw_v3(1e18f, 1e18f, 1e18f), v = vw_v3(-1e18f, -1e18f, -1e18f); int cn = 0; for (int i = B - 1; i > 0; i--) { u = vw3_min(u, bl[i]); v = vw3_max(v, bh[i]); cn += bn[i]; ra[i] = vw_area(u, v); rn[i] = cn; }
            float best = 1e30f; int cut = 0; u = vw_v3(1e18f, 1e18f, 1e18f); v = vw_v3(-1e18f, -1e18f, -1e18f); cn = 0; for (int i = 0; i + 1 < B; i++) { u = vw3_min(u, bl[i]); v = vw3_max(v, bh[i]); cn += bn[i]; if (!cn || !rn[i + 1]) continue; const float q = vw_area(u, v) * (float)cn + ra[i + 1] * (float)rn[i + 1]; if (q < best) { best = q; cut = i + 1; } }
            if (cut) { int i = a, j = a + m - 1; while (i <= j) { const int q = t->id[i]; if ((int)((vw_ax(c[q], ax) - o) * f) < cut) i++; else { t->id[i] = t->id[j]; t->id[j--] = q; } } if (i > a && i < a + m) mid = i; }
        }
        const int l = t->nb; t->nb += 2; t->b[l].a = a; t->b[l].n = mid - a; t->b[l + 1].a = mid; t->b[l + 1].n = a + m - mid; t->b[k].a = l; t->b[k].n = 0; st[ns++] = l; st[ns++] = l + 1;
    }
    free(c); free(lo); free(hi); t->p = xalloc((size_t)n * 3 + 3, sizeof(VwV3)); t->glow = xalloc((size_t)n + 1, 1);
    for (int i = 0; i < n; i++) { const VwTri *q = &g->tri[t->id[i]]; const VwMat *m = &s->mat[s->prim[g->inst[q->inst].prim].mat]; const VwV3 A = g->p[q->v[0]]; t->p[i * 3] = A; t->p[i * 3 + 1] = vw3_sub(g->p[q->v[1]], A); t->p[i * 3 + 2] = vw3_sub(g->p[q->v[2]], A); t->glow[i] = m->emis[0] + m->emis[1] + m->emis[2] > 0.3f; }
    return t;
}
static void vw_bvh_free(void *v) { VwBvh *t = v; if (!t) return; free(t->b); free(t->id); free(t->p); free(t->glow); free(t); }
/* o triangulo mais perto (posicao na arvore), ou -1. any: basta um, e o que emite luz nao conta */
static int vw_trace(const VwBvh *t, VwV3 o, VwV3 d, float *tmax, int any) {
    if (!t->n) return -1;
    const VwV3 iv = vw_v3(1 / (fabsf(d.x) > 1e-12f ? d.x : 1e-12f), 1 / (fabsf(d.y) > 1e-12f ? d.y : 1e-12f), 1 / (fabsf(d.z) > 1e-12f ? d.z : 1e-12f)); int st[130], ns = 0, got = -1; float T = *tmax; st[ns++] = 0;
#define VW_SLAB(q, near) do { const VwBox *x_ = &t->b[q]; const float a0 = (x_->lo.x - o.x) * iv.x, a1 = (x_->hi.x - o.x) * iv.x, b0 = (x_->lo.y - o.y) * iv.y, b1 = (x_->hi.y - o.y) * iv.y, c0 = (x_->lo.z - o.z) * iv.z, c1 = (x_->hi.z - o.z) * iv.z; \
        float n_ = a0 < a1 ? a0 : a1, f_ = a0 < a1 ? a1 : a0, k_ = b0 < b1 ? b0 : b1, g_ = b0 < b1 ? b1 : b0; if (k_ > n_) n_ = k_; if (g_ < f_) f_ = g_; k_ = c0 < c1 ? c0 : c1; g_ = c0 < c1 ? c1 : c0; if (k_ > n_) n_ = k_; if (g_ < f_) f_ = g_; near = f_ * 1.00001f >= n_ && f_ > 0 && n_ < T ? n_ : 1e30f; } while (0)
    while (ns) {
        const VwBox *b = &t->b[st[--ns]];
        if (b->n) { for (int i = b->a; i < b->a + b->n; i++) {
            if (any && t->glow[i]) continue;
            const VwV3 *P = &t->p[i * 3], q = vw3_cross(d, P[2]); const float det = vw3_dot(P[1], q); if (fabsf(det) < 1e-20f) continue;
            const float k = 1 / det; const VwV3 s = vw3_sub(o, P[0]); const float u = vw3_dot(s, q) * k; if (u < 0 || u > 1) continue; const VwV3 r = vw3_cross(s, P[1]); const float v = vw3_dot(d, r) * k; if (v < 0 || u + v > 1) continue;
            const float x = vw3_dot(P[2], r) * k; if (x > 1e-5f && x < T) { T = x; got = i; if (any) return i; } } continue; }
        float n0, n1; VW_SLAB(b->a, n0); VW_SLAB(b->a + 1, n1); const int near1 = n1 < n0, a = b->a;
        if (near1) { if (n0 < 1e29f) st[ns++] = a; if (n1 < 1e29f) st[ns++] = a + 1; } else { if (n1 < 1e29f) st[ns++] = a + 1; if (n0 < 1e29f) st[ns++] = a; }
    }
#undef VW_SLAB
    *tmax = T; return got;
}
static float vw_rnd(uint32_t *s) { uint32_t x = *s += 0x9E3779B9u; x ^= x >> 16; x *= 0x21F0AAADu; x ^= x >> 15; x *= 0x735A2D97u; x ^= x >> 15; return (float)(x >> 8) * (1.f / 16777216.f); }
static VwV3 vw_sky(VwV3 d) {      /* ceu claro de fim de tarde; abaixo do horizonte, chao */
    const float u = vw_clampf(d.y * 1.6f, 0, 1); if (d.y < -0.02f) return vw_v3(VW_SKY * 0.22f, VW_SKY * 0.24f, VW_SKY * 0.17f);
    return vw_v3(VW_SKY * (1.12f - 0.52f * u), VW_SKY * (1.02f - 0.28f * u), VW_SKY * (0.92f + 0.1f * u));
}
static VwV3 vw_cosdir(VwV3 n, uint32_t *s) {
    const float a = 6.2831853f * vw_rnd(s), r2 = vw_rnd(s), r = sqrtf(r2); const VwV3 t = vw3_norm(vw3_cross(fabsf(n.y) > 0.9f ? vw_v3(1, 0, 0) : vw_v3(0, 1, 0), n)), b = vw3_cross(n, t);
    return vw3_norm(vw3_add(vw3_add(vw3_mul(t, r * cosf(a)), vw3_mul(b, r * sinf(a))), vw3_mul(n, sqrtf(1 - r2) + 1e-4f)));
}
/* luz de uma lampada em P sem contar sombra: direcao, distancia e irradiancia ja com a queda ate o alcance */
static float vw_lum_at(const VwLum *l, VwV3 P, VwV3 n, VwV3 *d, float *dist) {
    *d = vw3_sub(l->p, P); const float d2 = vw3_dot(*d, *d); *dist = sqrtf(d2); if (*dist >= l->range || d2 < 1e-6f) return 0; *d = vw3_mul(*d, 1 / *dist); const float nl = vw3_dot(n, *d); if (nl <= 0) return 0;
    const float q = d2 / (l->range * l->range), f = 1 - q * q; return nl * f * f / (d2 > 0.01f ? d2 : 0.01f);
}
static int vw_clear(const VwRoomL *R, VwV3 o, VwV3 d, float dist) { float t = dist; return t <= 0 || vw_trace(R->t, o, d, &t, 1) < 0; }
/* luz direta que um ponto fosco recebe: todas as lampadas (all) ou uma sorteada pelo quanto cada uma daria */
static VwV3 vw_direct(const VwRoomL *R, VwV3 P, VwV3 n, uint32_t *s, int all) {
    const VwV3 o = vw3_add(P, vw3_mul(n, 0.002f)); VwV3 E = vw_v3(0, 0, 0); float sum = 0, w; VwV3 d, pd = E; float dist, pdist = 0; int pick = -1;
    for (int i = 0; i < R->nl; i++) { w = vw_lum_at(&R->l[i], P, n, &d, &dist); if (w <= 0) continue; w *= R->l[i].c.x + R->l[i].c.y + R->l[i].c.z; if (all) { if (w > 0.02f && vw_clear(R, o, d, dist - 0.05f)) E = vw3_add(E, vw3_mul(R->l[i].c, w / (R->l[i].c.x + R->l[i].c.y + R->l[i].c.z))); continue; } sum += w; if (vw_rnd(s) * sum < w) { pick = i; pd = d; pdist = dist; } }
    if (pick >= 0 && vw_clear(R, o, pd, pdist - 0.05f)) { const VwV3 c = R->l[pick].c; E = vw3_mul(c, sum / (c.x + c.y + c.z)); }
    const float ns = vw3_dot(n, R->sun); if (ns > 0 && vw_clear(R, o, R->sun, 200)) E = vw3_add(E, vw3_mul(vw_v3(1, 0.86f, 0.66f), VW_SUN * ns));
    return E;
}
static VwV3 vw_bvh_n(const VwBvh *t, int i, VwV3 d) { const VwV3 n = vw3_norm(vw3_cross(t->p[i * 3 + 1], t->p[i * 3 + 2])); return vw3_dot(n, d) > 0 ? vw3_mul(n, -1) : n; }
static const VwMat *vw_bvh_mat(const VwRoomL *R, int i, VwV3 *avg) { const int m = R->s->prim[R->g->inst[R->g->tri[R->t->id[i]].inst].prim].mat; *avg = R->avg[m]; return &R->s->mat[m]; }
/* claridade que vem por um raio: o que ele acha, com luz direta e o que sobra do ambiente. all: para reflexos, sem ruido */
static VwV3 vw_incoming(const VwRoomL *R, VwV3 o, VwV3 d, uint32_t *s, int depth, int all) {
    float t = 1e9f; const int i = vw_trace(R->t, o, d, &t, 0); if (i < 0) return vw_sky(d);
    VwV3 alb; const VwMat *m = vw_bvh_mat(R, i, &alb); if (R->t->glow[i]) return all ? vw3_mul(vw_v3(m->emis[0], m->emis[1], m->emis[2]), VW_GLOW) : vw_v3(0, 0, 0);
    const VwV3 P = vw3_add(o, vw3_mul(d, t)), n = vw_bvh_n(R->t, i, d); VwV3 E = vw_direct(R, P, n, s, all);
    if (depth > 0) E = vw3_add(E, vw3_mul(vw_incoming(R, vw3_add(P, vw3_mul(n, 0.002f)), vw_cosdir(n, s), s, depth - 1, 0), 3.14159265f)); else E = vw3_add(E, vw3_mul(R->amb, 3.14159265f));
    return vw3_mul(vw3_had(alb, E), 1 / 3.14159265f);
}
#define VW_SPP 32
static void vw_gi_rows(void *cx, int y0, int y1) {
    VwRoomL *R = cx;
    for (int y = y0; y < y1; y++) for (int x = 0; x < R->w; x++) {
        const size_t k = (size_t)y * R->w + (size_t)x; const int id = y * R->ss < R->cam->h && x * R->ss < R->cam->w ? R->id[(size_t)y * R->ss * R->cam->w + (size_t)x * R->ss] : -1; R->use[k] = 0; if (id < 0) continue;
        const VwTri *t = &R->g->tri[id]; const VwV3 *p = R->g->p, *nn = R->g->n; VwV3 o, d; float b[3], z; vw_ray(R->cam, (float)(x * R->ss) + 0.5f, (float)(y * R->ss) + 0.5f, &o, &d); const VwV3 Q[3] = { p[t->v[0]], p[t->v[1]], p[t->v[2]] }; if (!vw_hit(Q, o, d, b, &z)) continue;
        VwV3 gn = vw3_norm(vw3_cross(vw3_sub(Q[1], Q[0]), vw3_sub(Q[2], Q[0]))); if (vw3_dot(gn, d) > 0) gn = vw3_mul(gn, -1); VwV3 n = vw3_norm(vw3_add(vw3_add(vw3_mul(nn[t->v[0]], b[0]), vw3_mul(nn[t->v[1]], b[1])), vw3_mul(nn[t->v[2]], b[2]))); if (vw3_dot(n, gn) < 0) n = vw3_mul(n, -1); if (vw3_len(n) < 0.5f) n = gn;
        const VwV3 P = vw3_add(vw3_add(vw3_mul(Q[0], b[0]), vw3_mul(Q[1], b[1])), vw3_mul(Q[2], b[2])); R->gp[k] = P; R->gn[k] = n; R->use[k] = 1; uint32_t s = (uint32_t)k * 2654435761u ^ 0x5bd1e995u; const VwV3 c = vw3_add(P, vw3_mul(gn, 0.003f)); VwV3 E = vw_v3(0, 0, 0);
        for (int q = 0; q < VW_SPP; q++) { VwV3 l = vw_cosdir(n, &s); if (vw3_dot(l, gn) <= 0.001f) continue; l = vw_incoming(R, c, l, &s, 1, 0); const float m = l.x > l.y ? (l.x > l.z ? l.x : l.z) : l.y > l.z ? l.y : l.z; if (m > 25) l = vw3_mul(l, 25 / m); E = vw3_add(E, l); }
        R->irr[k] = vw3_mul(E, 1.f / VW_SPP);
    }
}
static float vw_like(const VwRoomL *R, VwV3 P, VwV3 n, size_t q, float slack) { const float a = vw3_dot(n, R->gn[q]); if (!R->use[q] || a <= 0) return 0; const float a2 = a * a, a4 = a2 * a2, a8 = a4 * a4, h = fabsf(vw3_dot(n, vw3_sub(R->gp[q], P))) / slack; return a8 * a8 * expf(-h); }
static void vw_atrous_rows(void *cx, int y0, int y1) {      /* media em volta so entre pontos do mesmo plano; o passo dobra a cada volta */
    VwRoomL *R = cx; static const float K[3] = {0.375f, 0.25f, 0.0625f};
    for (int y = y0; y < y1; y++) for (int x = 0; x < R->w; x++) {
        const size_t k = (size_t)y * R->w + (size_t)x; R->tmp[k] = R->irr[k]; if (!R->use[k]) continue; VwV3 c = vw_v3(0, 0, 0); float ws = 0; const float slack = 0.004f + 0.0025f * vw3_len(vw3_sub(R->gp[k], R->cam->eye));
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) { const int X = x + i * R->step, Y = y + j * R->step; if (X < 0 || Y < 0 || X >= R->w || Y >= R->h) continue; const size_t q = (size_t)Y * R->w + (size_t)X; const float w = K[abs(i)] * K[abs(j)] * vw_like(R, R->gp[k], R->gn[k], q, slack); c = vw3_add(c, vw3_mul(R->irr[q], w)); ws += w; }
        if (ws > 1e-6f) R->tmp[k] = vw3_mul(c, 1 / ws);
    }
}
static VwRoomL *vw_room_make(const VwScene *s, VwGeo *g, const VwCam *cam, const int32_t *id, int w, int h, int ss) {
    if (!g->bvh) g->bvh = vw_bvh_make(s, g);
    VwRoomL *R = xalloc(1, sizeof *R); R->s = s; R->g = g; R->t = g->bvh; R->cam = cam; R->id = id; R->w = w; R->h = h; R->ss = ss; R->sun = vw3_norm(vw_v3(0.42f, 0.55f, 0.72f));
    R->l = xalloc((size_t)s->nlum + 1, sizeof(VwLum)); for (int i = 0; i < s->nlum; i++) { const VwLight *l = &s->lum[i]; VwLum *o = &R->l[R->nl++]; o->p = vwm_pt(&g->world[l->node], vw_v3(0, 0, 0)); o->c = vw_v3(l->c[0], l->c[1], l->c[2]); o->range = l->range > 0 ? l->range : 30; }
    R->avg = xalloc((size_t)s->nmat + 1, sizeof(VwV3)); for (int i = 0; i < s->nmat; i++) { const VwMat *m = &s->mat[i]; float c[4] = {1, 1, 1, 1}; if (m->sb.tex >= 0) { const VwTex *x = &s->tex[m->sb.tex]; const int k = x->nl - 1; const long n = (long)x->lw[k] * x->lh[k]; c[0] = c[1] = c[2] = 0; for (long q = 0; q < n; q++) for (int e = 0; e < 3; e++) c[e] += g_vw_lin[x->px[k][q * 4 + e]] / (float)n; } R->avg[i] = vw_v3(m->base[0] * c[0], m->base[1] * c[1], m->base[2] * c[2]); }
    const size_t n = (size_t)w * h; R->gp = xalloc(n, sizeof(VwV3)); R->gn = xalloc(n, sizeof(VwV3)); R->irr = xalloc(n, sizeof(VwV3)); R->tmp = xalloc(n, sizeof(VwV3)); R->use = xalloc(n, 1); R->amb = vw_v3(0.5f, 0.45f, 0.38f);
    pool_for(vw_gi_rows, R, h, 4); VwV3 m = vw_v3(0, 0, 0); long c = 0; for (size_t i = 0; i < n; i++) if (R->use[i]) { m = vw3_add(m, R->irr[i]); c++; } if (c) R->amb = vw3_mul(m, 1.f / (float)c);      /* o que um reflexo borrado ve */
    for (int k = 0; k < 5; k++) { R->step = 1 << k; pool_for(vw_atrous_rows, R, h, 8); VwV3 *q = R->irr; R->irr = R->tmp; R->tmp = q; }
    return R;
}
static void vw_room_free(VwRoomL *R) { if (!R) return; free(R->l); free(R->avg); free(R->gp); free(R->gn); free(R->irr); free(R->tmp); free(R->use); free(R); }
/* cor linear de um ponto, sem o tom final */
static VwV3 vw_room_shade(const VwRoomL *R, float px, float py, VwV3 P, VwV3 n, VwV3 gn, VwV3 v, VwV3 dif, VwV3 f0, float rough, float occ, VwV3 emis) {
    const VwV3 o = vw3_add(P, vw3_mul(gn, 0.003f)); VwV3 c = vw3_mul(emis, VW_GLOW), d; const float a = rough * rough; float dist; uint32_t s = (uint32_t)((int)px / 2) * 73856093u ^ (uint32_t)((int)py / 2) * 19349663u;
    static const float T4[4][3] = {{1, 1, 1}, {-1, -1, 1}, {-1, 1, -1}, {1, -1, -1}}; const int sub = ((int)py & 1) * 2 + ((int)px & 1);      /* os quatro pontos de cada ponto da imagem repartem entre si a lampada e o sorteio: menos grao */
    float sum = 0; for (int i = 0; i < R->nl; i++) sum += vw_lum_at(&R->l[i], P, gn, &d, &dist) * R->l[i].c.x;
    for (int i = 0; i < R->nl; i++) {      /* as fracas em relacao a soma sao sorteadas, com o peso corrigido: um raio de sombra cada */
        const VwLum *l = &R->l[i]; const float w = vw_lum_at(l, P, gn, &d, &dist) * l->c.x, u0 = vw_rnd(&s) + 0.25f * (float)sub, flip = vw_rnd(&s) < 0.5f ? -1.f : 1.f, turn = 6.2831853f * vw_rnd(&s); if (w < 0.012f) continue;
        const float pick = 14 * w / sum; if (pick < 1 && u0 - floorf(u0) > pick) continue;
        const float *e4_ = T4[sub], ct = cosf(turn) * 0.022f, st = sinf(turn) * 0.022f; const VwV3 q = vw_v3(l->p.x + ct * e4_[0] - st * e4_[2], l->p.y + 0.022f * flip * e4_[1], l->p.z + st * e4_[0] + ct * e4_[2]); VwV3 e = vw3_sub(q, o); const float L = vw3_len(e); e = vw3_mul(e, 1 / L); if (!vw_clear(R, o, e, L - 0.06f)) continue;
        const float r2 = dist * dist, f = 1 - r2 * r2 / (l->range * l->range * l->range * l->range); c = vw3_add(c, vw3_mul(vw3_had(vw_brdf(n, v, d, dif, f0, a < 0.02f ? 0.02f : a), l->c), f * f / (r2 > 0.01f ? r2 : 0.01f) / (pick < 1 ? pick : 1)));
    }
    if (vw3_dot(gn, R->sun) > 0) { const VwV3 e = vw3_norm(vw3_add(R->sun, vw_v3(0.012f * (vw_rnd(&s) - 0.5f), 0.012f * (vw_rnd(&s) - 0.5f), 0.012f * (vw_rnd(&s) - 0.5f)))); if (vw_clear(R, o, e, 200)) c = vw3_add(c, vw3_mul(vw3_had(vw_brdf(n, v, R->sun, dif, f0, a < 0.02f ? 0.02f : a), vw_v3(1, 0.86f, 0.66f)), VW_SUN)); }
    const float fx = (px - 0.5f) / (float)R->ss, fy = (py - 0.5f) / (float)R->ss; const int ix = (int)floorf(fx), iy = (int)floorf(fy); VwV3 E = vw_v3(0, 0, 0); float ws = 0; const float slack = 0.004f + 0.0025f * vw3_len(vw3_sub(P, R->cam->eye));
    for (int r = 1; r <= 3 && ws < 1e-3f; r++) { E = vw_v3(0, 0, 0); ws = 0; for (int j = 1 - r; j <= r; j++) for (int i = 1 - r; i <= r; i++) { const int X = ix + i, Y = iy + j; if (X < 0 || Y < 0 || X >= R->w || Y >= R->h) continue; const size_t q = (size_t)Y * R->w + (size_t)X; const float dx = fabsf(fx - (float)X), dy = fabsf(fy - (float)Y), w = (1.05f - (dx < 1 ? dx : 1)) * (1.05f - (dy < 1 ? dy : 1)) * vw_like(R, P, gn, q, slack); E = vw3_add(E, vw3_mul(R->irr[q], w)); ws += w; } }
    E = ws > 1e-6f ? vw3_mul(E, 1 / ws) : R->amb; c = vw3_add(c, vw3_mul(vw3_had(dif, E), occ));
    const float nv = vw_clampf(vw3_dot(n, v), 0, 1), q0 = 1 - rough, q1 = -0.0275f * rough + 0.0425f, q2 = -0.572f * rough + 1.04f, q3 = 0.022f * rough - 0.04f, e4 = exp2f(-9.28f * nv), a004 = (q0 * q0 < e4 ? q0 * q0 : e4) * q0 + q1, sa = -1.04f * a004 + q2, sb = 1.04f * a004 + q3; const VwV3 k = vw3_add(vw3_mul(f0, sa), vw_v3(sb, sb, sb)), rd = vw3_sub(vw3_mul(n, 2 * vw3_dot(n, v)), v);
    if (rough < 0.24f && vw3_dot(rd, gn) > 0) c = vw3_add(c, vw3_had(k, vw_incoming(R, o, rd, &s, 0, 1))); else c = vw3_add(c, vw3_mul(vw3_had(k, vw3_mul(vw3_add(E, R->amb), 0.5f)), occ));
    return c;
}
/* exposicao: a media (em logaritmo) do que se ve vai para um cinza claro */
static float vw_expose(const float *img, const int32_t *id, size_t n) { double s = 0; long c = 0; for (size_t i = 0; i < n; i += 3) if (id[i] >= 0) { const float y = 0.2126f * img[i * 3] + 0.7152f * img[i * 3 + 1] + 0.0722f * img[i * 3 + 2]; s += logf((y > 0 ? y : 0) + 0.02f); c++; } return c ? 0.33f / (float)exp(s / (double)c) : 1; }
