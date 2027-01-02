/* ---------- studio/fivem/slim.c: pessoa e roupa no peso de um jogo: orcamento por peca e copias para longe ----------
 * A malha e reduzida juntando vertices que quase nao mudam a forma (studio/geo/simplify.c): so ficam pontos da original, entao pesos de osso, costura
 * e mapas continuam exatos. A aresta tem um comprimento maximo, senao o braco reto perderia os aneis de que a dobra precisa, e a borda de cada peca
 * fica parada, senao abriria um vao com a vizinha. Faixas de cabelo nao se reduzem assim: de longe ficam menos faixas, mais largas. */
#include <limits.h>
static const double SL_STEP[4] = {1, .42, .16, .05};      /* triangulos de cada nivel, contados do primeiro */
static const float SL_DIST[4] = {12, 30, 75, 500};        /* ate quantos metros vale cada nivel */
static long sl_tris(const FvLod *l) { long n = 0; for (int i = 0; i < l->n; i++) n += l->g[i].ni / 3; return n; }
typedef struct { GV3 p; int i; } SlAt;
static int sl_atcmp(const void *a, const void *b) { return memcmp(a, b, sizeof(GV3)); }
/* o material e feito de faixas soltas? Pontos no mesmo lugar sao um so: uma figura assada tem a textura em milhares de recortes, e contados pelo numero do
 * ponto eles passavam por faixas de cabelo, e de longe a pessoa perdia pedacos do corpo */
static int *sl_find(const FvGeo *g, int *n, int *root) {      /* pedaco de cada ponto; root: quantos pedacos */
    int *u = malloc(((size_t)g->nv + 1) * sizeof *u); if (!u) abort(); for (uint32_t i = 0; i < g->nv; i++) u[i] = (int)i;
#define SL_R(x) ({ int a_ = (int)(x); while (u[a_] != a_) a_ = u[a_] = u[u[a_]]; a_; })
    for (uint32_t t = 0; t < g->ni; t += 3) for (int k = 1; k < 3; k++) { const int a = SL_R(g->ix[t]), b = SL_R(g->ix[t + (uint32_t)k]); if (a != b) u[a > b ? a : b] = a > b ? b : a; }
    SlAt *at = malloc(((size_t)g->nv + 1) * sizeof *at); if (!at) abort(); for (uint32_t i = 0; i < g->nv; i++) { at[i].p = (GV3){g->v[i].p[0] + 0., g->v[i].p[1] + 0., g->v[i].p[2] + 0.}; at[i].i = (int)i; } qsort(at, g->nv, sizeof *at, sl_atcmp);
    for (uint32_t i = 1; i < g->nv; i++) if (!sl_atcmp(&at[i], &at[i - 1])) { const int a = SL_R(at[i].i), b = SL_R(at[i - 1].i); if (a != b) u[a > b ? a : b] = a > b ? b : a; } free(at);
    int c = 0; for (uint32_t i = 0; i < g->nv; i++) { u[i] = SL_R(i); c += u[i] == (int)i; }
#undef SL_R
    *root = c; *n = (int)g->nv; return u;
}
static int sl_cards(const FvGeo *g) { int n, c; free(sl_find(g, &n, &c)); return c > 40 && g->ni / 3 < (uint32_t)c * 80; }
static FvGeo *sl_new(FvLod *l, int mat, uint32_t nv, uint32_t ni, int skin) { FvGeo *e = fdl_new(l, mat, 0, nv, ni); if (skin) { e->w = malloc(((size_t)nv + 1) * sizeof *e->w); if (!e->w) abort(); } return e; }
/* faixas: fica a fracao keep delas, cada uma mais larga na mesma conta. A largura e a distancia ate o par, que tem o mesmo v e o outro u */
static void sl_thin(const FvGeo *g, double keep, FvLod *o) {
    int n, c; int *r = sl_find(g, &n, &c); uint8_t *on = calloc((size_t)n + 1, 1); uint32_t *to = malloc(((size_t)n + 1) * 4); if (!on || !to) abort(); double sum = .5; for (int i = 0; i < n; i++) if (r[i] == i) { sum += keep; if (sum >= 1) { sum -= 1; on[i] = 1; } }
    FvGeo *e = sl_new(o, g->mat, g->nv, g->ni, g->w != NULL); const float grow = (float)fmin(2.4, pow(1 / keep, .75));
    for (int i = 0; i < n; i++) if (on[r[i]]) {
        FvVx v = g->v[i]; int best = -1; float bd = 1e9f; for (int d = -3; d <= 3; d++) { const int j = i + d; if (!d || j < 0 || j >= n || r[j] != r[i] || fabsf(g->v[j].uv[1] - v.uv[1]) > 1e-4f || fabsf(g->v[j].uv[0] - v.uv[0]) < 1e-4f) continue; float q[3]; for (int k = 0; k < 3; k++) q[k] = g->v[j].p[k] - v.p[k]; const float l = f3_dot(q, q); if (l < bd) { bd = l; best = j; } }
        if (best >= 0) for (int k = 0; k < 3; k++) v.p[k] += (g->v[i].p[k] - g->v[best].p[k]) * (grow - 1) * .5f; to[i] = e->nv; e->v[e->nv] = v; if (g->w) memcpy(e->w[e->nv], g->w[i], 8); e->bone[e->nv++] = g->bone[i];
    }
    for (uint32_t t = 0; t < g->ni; t += 3) if (on[r[g->ix[t]]]) for (int k = 0; k < 3; k++) e->ix[e->ni++] = to[g->ix[t + (uint32_t)k]]; free(r); free(on); free(to);
}
/* as pecas numa malha so: o erro de cada corte e comparado com o das outras, e os triangulos ficam onde a forma precisa. Cada peca fica longe das outras
 * (SL_FAR por peca, em x) e aumentada por k, para o que se ve de perto pesar mais; na volta isso se desfaz, porque nenhum ponto anda */
#define SL_FAR 64.
static void sl_mesh(GeoMesh *m, const FvLod *l, const uint8_t *card, int part, double q) {
    for (int i = 0; i < l->n; i++) { const FvGeo *g = &l->g[i]; if (card[i]) continue; const int b = m->nv; for (uint32_t v = 0; v < g->nv; v++) { const float *p = g->v[v].p; const int k = geo_vert(m, (GV3){p[0] * q + SL_FAR * part, p[1] * q, p[2] * q}); for (int c = 0; c < 4; c++) { m->wt[k][c] = g->w ? g->w[v][c] : 0; m->jn[k][c] = g->w ? g->w[v][4 + c] : c ? 0 : g->bone[v]; } }
        for (uint32_t t = 0; t < g->ni; t += 3) { const int k = geo_tri(m, b + (int)g->ix[t], b + (int)g->ix[t + 1], b + (int)g->ix[t + 2], part * FV_MATS + g->mat); for (int c = 0; c < 3; c++) { const FvVx *x = &g->v[g->ix[t + (uint32_t)c]]; memcpy(m->uv[3 * k + c], x->uv, 8); memcpy(m->nr[3 * k + c], x->n, 12); } } }
}
static void sl_back(const GeoMesh *m, int part, double k0, int nm, int skin, FvLod *o) {      /* da malha para as geometrias do jogo */
    FzKey *q = malloc(((size_t)m->nt * 3 + 1) * sizeof *q); if (!q) abort();
    for (int a = 0; a < nm; a++) for (int t0 = 0; t0 < m->nt; ) {
        int n = 0, t = t0; for (; t < m->nt && n + 3 <= 65535; t++) if (m->mat[t] == part * FV_MATS + a) { const float (*U)[2] = (const float (*)[2])m->uv + 3 * t; const float side = (U[1][0] - U[0][0]) * (U[2][1] - U[0][1]) - (U[1][1] - U[0][1]) * (U[2][0] - U[0][0]) < 0 ? -1 : 1; for (int c = 0; c < 3; c++) { FzKey *k = &q[n++]; k->v = m->t[t][c]; k->i = n - 1; memcpy(k->a, m->nr[3 * t + c], 12); memcpy(k->a + 3, U[c], 8); k->a[5] = side; } }
        t0 = t; if (!n) continue; qsort(q, (size_t)n, sizeof *q, fz_cmp); FvGeo *e = sl_new(o, a, (uint32_t)n, (uint32_t)n, skin); e->ni = (uint32_t)n;
        for (int i = 0; i < n; i++) { if (!i || q[i].v != q[i - 1].v || memcmp(q[i].a, q[i - 1].a, sizeof q[i].a)) { FvVx *x = &e->v[e->nv]; memset(x, 0, sizeof *x); const GV3 w = m->p[q[i].v]; x->p[0] = (float)((w.x - SL_FAR * part) / k0); x->p[1] = (float)(w.y / k0); x->p[2] = (float)(w.z / k0); memcpy(x->n, q[i].a, 12); memcpy(x->uv, q[i].a + 3, 8); if (skin) for (int c = 0; c < 4; c++) { e->w[e->nv][c] = (uint8_t)m->wt[q[i].v][c]; e->w[e->nv][4 + c] = (uint8_t)m->jn[q[i].v][c]; } e->bone[e->nv++] = skin ? 0 : (uint8_t)m->jn[q[i].v][0]; } e->ix[q[i].i] = e->nv - 1; }
        FvPrim p; memset(&p, 0, sizeof p); p.v = e->v; p.nv = e->nv; p.ix = e->ix; p.ni = e->ni; fs_tangents(&p);
    }
    free(q);
}
/* deixa as np pecas (lod[i]: os quatro niveis da peca i; k[i]: quanto ela conta) com no maximo target triangulos no primeiro nivel, sem contar as faixas, e
 * faz os outros tres. Devolve o maior desvio do primeiro nivel, em metros */
static double sl_levels(FvLod **lod, const int *nm, const double *k, int np, long target) {
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV | GEO_NR | GEO_SKIN); FvLod *in = malloc(((size_t)np + 1) * sizeof *in); uint8_t **card = calloc((size_t)np + 1, sizeof *card), *skin = calloc((size_t)np + 1, 1); if (!in || !card || !skin) abort(); long all = 0; double err = 0;
    for (int i = 0; i < np; i++) { in[i] = lod[i][0]; memset(lod[i], 0, 4 * sizeof **lod); card[i] = calloc((size_t)in[i].n + 1, 1); if (!card[i]) abort(); skin[i] = 1; for (int g = 0; g < in[i].n; g++) { card[i][g] = (uint8_t)sl_cards(&in[i].g[g]); skin[i] &= in[i].g[g].w != NULL; } all += sl_tris(&in[i]); sl_mesh(m, &in[i], card[i], i, k[i]); }
    const int same = m->nt <= target; const long full = same ? m->nt : target; geo_weld(m, 0);      /* same: o primeiro nivel e a malha como veio */
    for (int L = 0; L < 4 && (!L || all > 600); L++) {
        static const double EDGE[4] = {.045, .07, 0, 0}; const long want = (long)fmax((double)full * SL_STEP[L], 120); if (m->nt > want) { const GeoSimplify o = {.target = (int)want, .lock_border = L < 2, .max_edge = EDGE[L]}; geo_simplify(m, &o, L ? NULL : &err); }
        if (!L && same) continue; for (int i = 0; i < np; i++) { sl_back(m, i, k[i], nm[i], skin[i], &lod[i][L]); for (int g = 0; g < in[i].n; g++) if (card[i][g]) sl_thin(&in[i].g[g], L ? pow(SL_STEP[L], .8) : 1, &lod[i][L]); }
    }
    geo_free(m); for (int i = 0; i < np; i++) { if (same) lod[i][0] = in[i]; else fdl_free(&in[i]); free(card[i]); } free(in); free(card); free(skin); return err;
}
/* o jogo so desenha a frente. Placa de armadura, capa e saia sao cascas abertas: onde o avesso se ve de fora (um raio sai por tras sem bater em nada nem ir para o chao) ele
 * ganha triangulos, pedaco por pedaco e inteiro (pela metade fica em farrapos), os de triangulo maior primeiro, ate cap por nivel. lod[i]: os quatro niveis da peca i */
typedef struct { double a; int root, on, i, g; uint32_t t; } SlBack;      /* a: area; on: o avesso aparece */
typedef struct { double a; int root, n, on; } SlPiece;
static int sl_bcmp(const void *a, const void *b) { const SlPiece *x = a, *y = b; return x->a != y->a ? (x->a > y->a ? -1 : 1) : x->root - y->root; }
static int sl_order(const void *a, const void *b) { const SlBack *x = a, *y = b; return x->i != y->i ? x->i - y->i : x->g != y->g ? x->g - y->g : x->t < y->t ? -1 : x->t > y->t; }
static long sl_inside(FvLod **lod, int np, long cap) {
    long first = 0; for (int L = 0; L < 3; L++) {      /* o avesso vem do nivel seguinte, mais leve: de fora ele nunca aparece, entao a diferenca nao se ve */
        int S = 0; for (int i = 0; i < np; i++) S |= lod[i][L + 1].n; S = S ? L + 1 : L;
        GeoMesh *m = geo_new(); SlBack *q = NULL; long n = 0, all = 0; for (int i = 0; i < np; i++) all += sl_tris(&lod[i][S]); q = malloc(((size_t)all + 1) * sizeof *q); if (!q) abort();
        for (int i = 0; i < np; i++) for (int g = 0; g < lod[i][S].n; g++) { const FvGeo *e = &lod[i][S].g[g]; if (sl_cards(e)) continue; const int b = m->nv; for (uint32_t v = 0; v < e->nv; v++) geo_vert(m, (GV3){e->v[v].p[0], e->v[v].p[1], e->v[v].p[2]}); for (uint32_t t = 0; t + 2 < e->ni; t += 3) geo_tri(m, b + (int)e->ix[t], b + (int)e->ix[t + 1], b + (int)e->ix[t + 2], 0); }
        /* pedacos: pontos no mesmo lugar sao um so, mesmo com costura de textura no meio */
        int *uf = malloc(((size_t)m->nv + 1) * sizeof *uf); SlAt *at = malloc(((size_t)m->nv + 1) * sizeof *at); if (!uf || !at) abort(); for (int v = 0; v < m->nv; v++) { uf[v] = v; at[v].p = m->p[v]; at[v].i = v; } qsort(at, (size_t)m->nv, sizeof *at, sl_atcmp);
#define SL_R(x) ({ int a_ = (x); while (uf[a_] != a_) a_ = uf[a_] = uf[uf[a_]]; a_; })
        for (int v = 1; v < m->nv; v++) if (!sl_atcmp(&at[v], &at[v - 1])) uf[SL_R(at[v].i)] = SL_R(at[v - 1].i); free(at); for (int t = 0; t < m->nt; t++) for (int c = 1; c < 3; c++) uf[SL_R(m->t[t][c])] = SL_R(m->t[t][0]);
        int vb = 0; GeoBvh *B = m->nt ? geo_bvh(m) : NULL; if (B) for (int i = 0; i < np; i++) for (int g = 0; g < lod[i][S].n; g++) {
            const FvGeo *e = &lod[i][S].g[g]; if (sl_cards(e)) continue; const int base = vb; vb += (int)e->nv; for (uint32_t t = 0; t + 2 < e->ni; t += 3) {
                GV3 p[3]; for (int c = 0; c < 3; c++) { const float *v = e->v[e->ix[t + (uint32_t)c]].p; p[c] = (GV3){v[0], v[1], v[2]}; } const GV3 N = gv_cross(gv_sub(p[1], p[0]), gv_sub(p[2], p[0])); const double a = gv_len(N); if (a < 1e-9) continue; const GV3 k = gv_mul(N, 1 / a), u = gv_norm(gv_sub(p[1], p[0])), w = gv_cross(k, u), o = gv_sub(gv_mul(gv_add(gv_add(p[0], p[1]), p[2]), 1. / 3), gv_mul(k, .002));
                int out = 0; for (int z = 0; z < 8; z++) { const double h = z * GEO_PI / 4; const GV3 d = gv_norm(gv_add(gv_mul(k, -.8), gv_add(gv_mul(u, cos(h)), gv_mul(w, sin(h))))); out += d.z > -.05 && !geo_ray(B, o, d, 1.5, NULL); } q[n++] = (SlBack){a, SL_R(base + (int)e->ix[t]), out >= 2, i, g, t}; } }
        #undef SL_R
        geo_bvh_free(B); const int nv0 = m->nv; geo_free(m); SlPiece *w = calloc((size_t)nv0 + 1, sizeof *w); if (!w) abort(); for (long x = 0; x < n; x++) { SlPiece *z = &w[q[x].root]; z->root = q[x].root; z->a += q[x].a; z->n++; z->on += q[x].on; }
        int np1 = 0; for (int v = 0; v < nv0; v++) if (w[v].n && w[v].on * 16 >= w[v].n) { w[np1] = w[v]; w[np1].a /= w[np1].n; np1++; } qsort(w, (size_t)np1, sizeof *w, sl_bcmp); memset(uf, 0, ((size_t)nv0 + 1) * sizeof *uf); long left = (long)((double)cap * SL_STEP[L]); for (int v = 0; v < np1; v++) if (w[v].n <= left) { left -= w[v].n; uf[w[v].root] = 1; }
        long k0 = 0; for (long x = 0; x < n; x++) if (uf[q[x].root]) q[k0++] = q[x]; n = k0; free(w); free(uf); qsort(q, (size_t)n, sizeof *q, sl_order); if (!L) first = n;
        for (long s = 0; s < n; ) {
            long z = s; while (z < n && q[z].i == q[s].i && q[z].g == q[s].g) z++; const FvGeo *o = &lod[q[s].i][S].g[q[s].g]; const uint32_t ov = o->nv; uint32_t *to = malloc(((size_t)ov + 1) * sizeof *to), add = 0; if (!to) abort(); memset(to, 255, ((size_t)ov + 1) * sizeof *to);
            for (long x = s; x < z; x++) for (uint32_t c = 0; c < 3; c++) { uint32_t *r = &to[o->ix[q[x].t + c]]; if (*r == UINT32_MAX) *r = add++; }
            FvLod *l = &lod[q[s].i][L]; FvGeo *e = NULL; for (int g = 0; g < l->n && !e; g++) if (l->g[g].mat == o->mat && l->g[g].nv + add <= 65535 && !l->g[g].w == !o->w) e = &l->g[g];
            if (e) {
                const uint32_t nv = e->nv, ni = e->ni, k3 = (uint32_t)(z - s) * 3; uint32_t *ix = malloc(((size_t)k3 + 1) * sizeof *ix); FvVx *V = malloc(((size_t)add + 1) * sizeof *V); uint8_t *bn = malloc((size_t)add + 1), (*W)[8] = malloc(((size_t)add + 1) * sizeof *W); if (!ix || !V || !bn || !W) abort();
                for (uint32_t v = 0; v < ov; v++) if (to[v] != UINT32_MAX) { FvVx *d = &V[to[v]]; *d = o->v[v]; for (int c = 0; c < 3; c++) d->n[c] *= -1; bn[to[v]] = o->bone[v]; if (o->w) memcpy(W[to[v]], o->w[v], 8); }
                uint32_t y = 0; for (long x = s; x < z; x++) for (uint32_t c = 0; c < 3; c++) ix[y++] = nv + to[o->ix[q[x].t + 2 - c]];
                e->v = realloc(e->v, (size_t)(nv + add) * sizeof *e->v); e->bone = realloc(e->bone, (size_t)nv + add); e->ix = realloc(e->ix, ((size_t)ni + k3) * sizeof *e->ix); if (e->w) e->w = realloc(e->w, (size_t)(nv + add) * sizeof *e->w); if (!e->v || !e->bone || !e->ix) abort();
                memcpy(e->v + nv, V, add * sizeof *V); memcpy(e->bone + nv, bn, add); if (e->w) memcpy(e->w + nv, W, (size_t)add * 8); memcpy(e->ix + ni, ix, (size_t)k3 * sizeof *ix); e->nv = nv + add; e->ni = ni + k3; free(ix); free(V); free(bn); free(W);
            }
            free(to); s = z;
        }
        free(q);
    }
    return first;
}
static void sl_two(FvLod *l) {      /* o avesso de cada triangulo */
    for (int i = 0; i < l->n; i++) { FvGeo *g = &l->g[i]; if (g->nv > 32767) continue; const uint32_t n = g->nv, k = g->ni; g->v = realloc(g->v, (size_t)n * 2 * sizeof *g->v); g->bone = realloc(g->bone, (size_t)n * 2); g->ix = realloc(g->ix, (size_t)k * 8); if (g->w) g->w = realloc(g->w, (size_t)n * 2 * sizeof *g->w); if (!g->v || !g->bone || !g->ix) abort();
        memcpy(g->v + n, g->v, n * sizeof *g->v); memcpy(g->bone + n, g->bone, n); if (g->w) memcpy(g->w + n, g->w, n * sizeof *g->w); for (uint32_t v = n; v < 2 * n; v++) for (int c = 0; c < 3; c++) g->v[v].n[c] *= -1; for (uint32_t t = 0; t < k; t += 3) for (uint32_t c = 0; c < 3; c++) g->ix[k + t + c] = n + g->ix[t + 2 - c]; g->nv *= 2; g->ni *= 2; }
}
