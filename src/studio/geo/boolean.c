/* ---------- studio/geo/boolean.c: operacoes booleanas com topologia exata ----------
 * As posicoes sao postas numa grade de 2^23 a 2^24 passos por eixo e dai em diante toda decisao e feita com inteiros:
 *   1. pares de triangulos que se tocam (BVH); o segmento comum sai de cruzamentos aresta x plano, guardados como fracao (x, y, z, w);
 *   2. cada triangulo (ou grupo de triangulos sobrepostos no mesmo plano) e retalhado com o segmento como aresta obrigatoria; dois
 *      segmentos que se cruzam dao um ponto de tres planos. Nenhum ponto depende de outro ponto calculado, entao os numeros tem
 *      tamanho limitado: com 23 bits por coordenada o pior determinante cabe em 503 bits;
 *   3. os retalhos viram um complexo; em volta de cada aresta as faces sao ordenadas pelo angulo, e o numero de voltas de cada malha
 *      e propagado de face em face; o valor de fora de cada peca solta sai de um raio exato;
 *   4. fica a face que separa dentro de fora. Onde quatro ou mais faces dividem uma aresta, cada cunha de solido recebe os seus vertices.
 * Um double so decide quando a margem de erro garante o sinal. So o arredondamento final das posicoes nao e exato. */
typedef __int128 I128;
typedef struct { uint64_t w[4]; } I256;
typedef struct { uint64_t w[8]; } I512;
static I256 i256(I128 v) { I256 r; r.w[0] = (uint64_t)v; r.w[1] = (uint64_t)(v >> 64); r.w[2] = r.w[3] = v < 0 ? ~0ull : 0; return r; }
static int bn_neg(const uint64_t *a, int n) { return (int)(a[n - 1] >> 63); }
static void bn_negate(uint64_t *a, int n) { unsigned __int128 c = 1; for (int i = 0; i < n; i++) { c += ~a[i]; a[i] = (uint64_t)c; c >>= 64; } }
static void bn_add(uint64_t *r, const uint64_t *b, int n, int sub) { unsigned __int128 c = (unsigned)sub; for (int i = 0; i < n; i++) { c += (unsigned __int128)r[i] + (sub ? ~b[i] : b[i]); r[i] = (uint64_t)c; c >>= 64; } }
static int bn_sign(const uint64_t *a, int n) { if (bn_neg(a, n)) return -1; for (int i = 0; i < n; i++) if (a[i]) return 1; return 0; }
static void bn_mul(uint64_t *r, int nr, const uint64_t *a, int na, const uint64_t *b, int nb) {      /* com sinal, cortado em nr palavras */
    uint64_t x[8], y[8]; int s = 0; memcpy(x, a, 8 * (size_t)na); memcpy(y, b, 8 * (size_t)nb); memset(r, 0, 8 * (size_t)nr);
    if (bn_neg(x, na)) { bn_negate(x, na); s ^= 1; }
    if (bn_neg(y, nb)) { bn_negate(y, nb); s ^= 1; }
    while (na > 1 && !x[na - 1]) na--;
    while (nb > 1 && !y[nb - 1]) nb--;
    for (int i = 0; i < na; i++) { unsigned __int128 c = 0; int j = 0; for (; j < nb && i + j < nr; j++) { c += (unsigned __int128)x[i] * y[j] + r[i + j]; r[i + j] = (uint64_t)c; c >>= 64; } for (j += i; j < nr && c; j++) { c += r[j]; r[j] = (uint64_t)c; c >>= 64; } }
    if (s) bn_negate(r, nr);
}
static double i256_d(const I256 *a) { I256 x = *a; int s = bn_neg(x.w, 4); if (s) bn_negate(x.w, 4); double r = 0; for (int i = 3; i >= 0; i--) r = r * 18446744073709551616.0 + (double)x.w[i]; return s ? -r : r; }

typedef struct { I256 c[3], w; double d[3]; int in; } BPt;                    /* ponto c/w, w > 0; in = vertice de entrada ou -1 */
typedef struct { int64_t n[3]; I128 d; } BPlane;                             /* n.p = d */
typedef struct { int a, b; BPlane pl; } BSeg;
typedef struct { int v[3], src, inc[2], comp, w[2], seen; int64_t n[3]; } BFace;
typedef struct {
    int nt; int64_t (*iv)[3]; int niv; int (*t)[3]; uint8_t *who; int *org; BPlane *pl; int *ax;      /* entrada na grade */
    BPt *p; int np, cp; GeoMap cell; int *cnext;
    BSeg **seg; int *ns, *cs; GeoInts *pts; int *uf;                          /* por triangulo */
    BFace *f; int nf, cf;
    double org0[3], step;
} Boo;
static const int BU[3] = {1, 2, 0}, BV[3] = {2, 0, 1};
static inline int sg128(I128 x) { return (x > 0) - (x < 0); }
static inline int sgd(double x) { return (x > 0) - (x < 0); }

static int bo_eq(const BPt *a, const BPt *b) {
    for (int k = 0; k < 3; k++) { I512 x, y; bn_mul(x.w, 8, a->c[k].w, 4, b->w.w, 4); bn_mul(y.w, 8, b->c[k].w, 4, a->w.w, 4); if (memcmp(&x, &y, sizeof x)) return 0; }
    return 1;
}
static int bo_point(Boo *o, BPt *p) {               /* devolve o indice; o mesmo ponto da sempre o mesmo indice */
    if (bn_neg(p->w.w, 4)) { bn_negate(p->w.w, 4); for (int k = 0; k < 3; k++) bn_negate(p->c[k].w, 4); }
    double w = i256_d(&p->w); int64_t c[3], d[3]; for (int k = 0; k < 3; k++) { p->d[k] = i256_d(&p->c[k]) / w; c[k] = (int64_t)floor(p->d[k]); d[k] = p->d[k] - (double)c[k] < 0.5 ? -1 : 1; }
    for (int k = 0; k < 8; k++) for (int j = gm_get(&o->cell, geo_cell(c[0] + (k & 1 ? d[0] : 0), c[1] + (k & 2 ? d[1] : 0), c[2] + (k & 4 ? d[2] : 0))); j >= 0; j = o->cnext[j]) {
        BPt *q = &o->p[j]; if (fabs(q->d[0] - p->d[0]) < 1e-5 && fabs(q->d[1] - p->d[1]) < 1e-5 && fabs(q->d[2] - p->d[2]) < 1e-5 && bo_eq(q, p)) return j;
    }
    if (o->np == o->cp) { o->cp = o->cp ? o->cp * 2 : 1024; o->p = (BPt *)geo_realloc(o->p, sizeof(BPt) * (size_t)o->cp); o->cnext = (int *)geo_realloc(o->cnext, sizeof(int) * (size_t)o->cp); }
    int nw, *s = gm_put(&o->cell, geo_cell(c[0], c[1], c[2]), &nw); o->p[o->np] = *p; o->cnext[o->np] = *s; *s = o->np; return o->np++;
}
static BPlane bo_plane(const int64_t *a, const int64_t *b, const int64_t *c) {
    int64_t u[3], v[3]; BPlane p; for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; v[k] = c[k] - a[k]; }
    p.n[0] = u[1] * v[2] - u[2] * v[1]; p.n[1] = u[2] * v[0] - u[0] * v[2]; p.n[2] = u[0] * v[1] - u[1] * v[0]; p.d = (I128)p.n[0] * a[0] + (I128)p.n[1] * a[1] + (I128)p.n[2] * a[2]; return p;
}
static BPlane bo_wall(const int64_t *a, const int64_t *b, int ax) { int64_t c[3] = {a[0], a[1], a[2]}; c[ax] += 1; return bo_plane(a, b, c); }      /* plano da aresta em pe sobre a projecao */
static inline I128 bo_side(const BPlane *p, const int64_t *q) { return (I128)p->n[0] * q[0] + (I128)p->n[1] * q[1] + (I128)p->n[2] * q[2] - p->d; }
static int bo_lpi(Boo *o, const int64_t *p, const int64_t *q, const BPlane *pl) {      /* aresta x plano */
    I128 den = 0, num = -bo_side(pl, p); for (int k = 0; k < 3; k++) den += (I128)pl->n[k] * (q[k] - p[k]);
    BPt r; r.in = -1; r.w = i256(den); for (int k = 0; k < 3; k++) r.c[k] = i256((I128)p[k] * den + num * (q[k] - p[k])); return bo_point(o, &r);
}
static int bo_tpi(Boo *o, const BPlane *a, const BPlane *b, const BPlane *c) {         /* tres planos; -1 se nao ha ponto unico */
    const BPlane *P[3] = {a, b, c}; BPt r; r.in = -1; memset(r.c, 0, sizeof r.c); I128 w = 0; I256 W = i256(0);
    for (int i = 0; i < 3; i++) {
        const int64_t *u = P[(i + 1) % 3]->n, *v = P[(i + 2) % 3]->n;
        for (int k = 0; k < 3; k++) {
            I128 x = (I128)u[BU[k]] * v[BV[k]] - (I128)u[BV[k]] * v[BU[k]]; I256 X = i256(x), D = i256(P[i]->d), t;
            bn_mul(t.w, 4, X.w, 4, D.w, 4); bn_add(r.c[k].w, t.w, 4, 0);
            if (!i) { I256 n = i256(P[0]->n[k]); bn_mul(t.w, 4, X.w, 4, n.w, 4); bn_add(W.w, t.w, 4, 0); }
        }
    }
    (void)w; if (!bn_sign(W.w, 4)) return -1;
    r.w = W; return bo_point(o, &r);
}
/* orientacao na projecao que tira o eixo ax */
static int bo_orient(const BPt *a, const BPt *b, const BPt *c, int ax) {
    int u = BU[ax], v = BV[ax]; double e = (b->d[u] - a->d[u]) * (c->d[v] - a->d[v]) - (b->d[v] - a->d[v]) * (c->d[u] - a->d[u]);
    if (e > 32 || e < -32) return sgd(e);            /* erro maximo ~5 com 24 bits de grade mais o triangulo de fora */
    const BPt *P[3] = {a, b, c}; I512 s; memset(&s, 0, sizeof s);
    for (int i = 0; i < 3; i++) { const BPt *x = P[(i + 1) % 3], *y = P[(i + 2) % 3]; I512 m, n, t; bn_mul(m.w, 8, x->c[u].w, 4, y->c[v].w, 4); bn_mul(n.w, 8, x->c[v].w, 4, y->c[u].w, 4); bn_add(m.w, n.w, 8, 1); bn_mul(t.w, 8, m.w, 8, P[i]->w.w, 4); bn_add(s.w, t.w, 8, 0); }
    return bn_sign(s.w, 8);
}
static int64_t bo_o2(const int64_t *a, const int64_t *b, const int64_t *c, int ax) { int u = BU[ax], v = BV[ax]; return (b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u]); }
static I128 bo_o3(const int64_t *a, const int64_t *b, const int64_t *c, const int64_t *d) { BPlane p = bo_plane(a, b, c); return bo_side(&p, d); }
static void bo_addseg(Boo *o, int t, int a, int b, const BPlane *pl) {
    if (o->ns[t] == o->cs[t]) { o->cs[t] = o->cs[t] ? o->cs[t] * 2 : 4; o->seg[t] = (BSeg *)geo_realloc(o->seg[t], sizeof(BSeg) * (size_t)o->cs[t]); }
    BSeg *s = &o->seg[t][o->ns[t]++]; s->a = a; s->b = b; s->pl = *pl;
}
static int bo_in2(const int64_t *q, const int64_t *a, const int64_t *b, const int64_t *c, int ax, int s) { return bo_o2(a, b, q, ax) * s >= 0 && bo_o2(b, c, q, ax) * s >= 0 && bo_o2(c, a, q, ax) * s >= 0; }
static void bo_uniq(int *l, int *n, int x) { for (int i = 0; i < *n; i++) if (l[i] == x) return; if (*n < 8) l[(*n)++] = x; }

static void bo_pair(Boo *o, int i, int j) {
    const int *ti = o->t[i], *tj = o->t[j]; int sh = 0, oi = 0, oj = 0; for (int a = 0; a < 3; a++) { int hit = 0; for (int b = 0; b < 3; b++) if (ti[a] == tj[b]) hit = 1; if (hit) sh++; else oi = a; }
    for (int b = 0; b < 3; b++) if (tj[b] != ti[0] && tj[b] != ti[1] && tj[b] != ti[2]) oj = b;
    if (sh == 3) { uf_join(o->uf, i, j); return; }
    const int64_t *I[3], *J[3]; for (int k = 0; k < 3; k++) { I[k] = o->iv[ti[k]]; J[k] = o->iv[tj[k]]; }
    int sj[3], si[3]; for (int k = 0; k < 3; k++) sj[k] = sg128(bo_side(&o->pl[i], J[k]));
    if ((sj[0] > 0 && sj[1] > 0 && sj[2] > 0) || (sj[0] < 0 && sj[1] < 0 && sj[2] < 0)) return;
    const int cop = !sj[0] && !sj[1] && !sj[2];
    if (!cop) {
        if (sh == 2) return;
        for (int k = 0; k < 3; k++) si[k] = sg128(bo_side(&o->pl[j], I[k]));
        if ((si[0] > 0 && si[1] > 0 && si[2] > 0) || (si[0] < 0 && si[1] < 0 && si[2] < 0)) return;
        int l[8], n = 0;
        for (int side = 0; side < 2; side++) {
            const int64_t **A = side ? J : I, **B = side ? I : J; const int *s = side ? si : sj, *tb = side ? ti : tj; int ta = side ? j : i, ax = o->ax[ta], sn = o->pl[ta].n[ax] > 0 ? 1 : -1;
            for (int k = 0; k < 3; k++) {
                int q = (k + 1) % 3; if (!s[k] && bo_in2(B[k], A[0], A[1], A[2], ax, sn)) bo_uniq(l, &n, tb[k]);
                if (s[k] * s[q] >= 0) continue;
                int e0 = sg128(bo_o3(B[k], B[q], A[0], A[1])), e1 = sg128(bo_o3(B[k], B[q], A[1], A[2])), e2 = sg128(bo_o3(B[k], B[q], A[2], A[0]));
                if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) bo_uniq(l, &n, bo_lpi(o, B[k], B[q], &o->pl[ta]));
            }
        }
        if (n >= 2) { bo_addseg(o, i, l[0], l[1], &o->pl[j]); bo_addseg(o, j, l[0], l[1], &o->pl[i]); }
        else if (n == 1 && !sh) { gi_push(&o->pts[i], l[0]); gi_push(&o->pts[j], l[0]); }
        return;
    }
    int ax = o->ax[i], ni = o->pl[i].n[ax] > 0 ? 1 : -1, nj = o->pl[j].n[ax] > 0 ? 1 : -1;
    if (sh == 2) { int a = (oi + 1) % 3, b = (oi + 2) % 3; int64_t x = bo_o2(I[a], I[b], I[oi], ax), y = bo_o2(I[a], I[b], J[oj], ax); if ((x > 0) != (y > 0)) return; }
    int apart = 0; for (int k = 0; k < 3 && !apart; k++) { int q = (k + 1) % 3, x = 1, y = 1; for (int r = 0; r < 3; r++) { if (bo_o2(I[k], I[q], J[r], ax) * ni > 0) x = 0; if (bo_o2(J[k], J[q], I[r], ax) * nj > 0) y = 0; } apart = x || y; }
    if (!apart) uf_join(o->uf, i, j);
    for (int side = 0; side < 2; side++) {           /* arestas de B recortadas em A */
        const int64_t **A = side ? J : I, **B = side ? I : J; const int *ta = side ? tj : ti, *tb = side ? ti : tj; int sn = side ? nj : ni;
        for (int k = 0; k < 3; k++) {
            int q = (k + 1) % 3, l[8], n = 0; BPlane wall = bo_wall(B[k], B[q], ax);
            if (bo_in2(B[k], A[0], A[1], A[2], ax, sn)) bo_uniq(l, &n, tb[k]);
            if (bo_in2(B[q], A[0], A[1], A[2], ax, sn)) bo_uniq(l, &n, tb[q]);
            for (int e = 0; e < 3; e++) {
                int f = (e + 1) % 3; int64_t a0 = bo_o2(B[k], B[q], A[e], ax), a1 = bo_o2(B[k], B[q], A[f], ax), b0 = bo_o2(A[e], A[f], B[k], ax), b1 = bo_o2(A[e], A[f], B[q], ax);
                if (!a0 && !bo_eq(&o->p[ta[e]], &o->p[tb[k]])) {      /* canto de A sobre a aresta de B */
                    int u = BU[ax], v = BV[ax]; I128 d0 = (I128)(A[e][u] - B[k][u]) * (B[q][u] - B[k][u]) + (I128)(A[e][v] - B[k][v]) * (B[q][v] - B[k][v]), dd = (I128)(B[q][u] - B[k][u]) * (B[q][u] - B[k][u]) + (I128)(B[q][v] - B[k][v]) * (B[q][v] - B[k][v]);
                    if (d0 >= 0 && d0 <= dd) bo_uniq(l, &n, ta[e]);
                }
                if (((a0 > 0 && a1 < 0) || (a0 < 0 && a1 > 0)) && ((b0 > 0 && b1 < 0) || (b0 < 0 && b1 > 0))) { BPlane w2 = bo_wall(A[e], A[f], ax); bo_uniq(l, &n, bo_lpi(o, B[k], B[q], &w2)); }
            }
            int t = side ? j : i; if (n >= 2) { if (n > 2) { /* cantos na mesma reta: fica o par mais afastado, os outros viram pontos */
                    int u = BU[ax], v = BV[ax], bi = 0, bj = 1; double bd = -1; for (int x = 0; x < n; x++) for (int y = x + 1; y < n; y++) { double D = hypot(o->p[l[x]].d[u] - o->p[l[y]].d[u], o->p[l[x]].d[v] - o->p[l[y]].d[v]); if (D > bd) { bd = D; bi = x; bj = y; } }
                    for (int x = 0; x < n; x++) gi_push(&o->pts[t], l[x]);
                    bo_addseg(o, t, l[bi], l[bj], &wall);
                } else bo_addseg(o, t, l[0], l[1], &wall); }
            else if (n == 1) gi_push(&o->pts[t], l[0]);
        }
    }
}

/* ---- retalho de um triangulo ou grupo ---- */
typedef struct { const Boo *o; const int *g; BPt *sup; int np, ax, s; } BoCtx;
static const BPt *bo_lp(const BoCtx *c, int i) { return i < c->np ? &c->o->p[c->g[i]] : &c->sup[i - c->np]; }
static int bo_cdt_orient(void *cv, int a, int b, int d) { const BoCtx *c = (const BoCtx *)cv; return c->s * bo_orient(bo_lp(c, a), bo_lp(c, b), bo_lp(c, d), c->ax); }
static void bo_emit(Boo *o, GeoMap *fm, int *fnext, int **fnp, int a, int b, int c, int src);
static int bo_cluster(Boo *o, const int *mem, int nm, GeoMap *fm, int **fnext) {
    int rep = mem[0], ax = o->ax[rep]; GeoInts g = {0}; GeoMap id; int nseg = 0; for (int i = 0; i < nm; i++) nseg += o->ns[mem[i]] + (nm > 1 ? 3 : 0);
    gm_init(&id, 64); BSeg *S = GEO_NEW(BSeg, nseg); nseg = 0;
#define LID(x) ({ int nw_, *s_ = gm_put(&id, (uint64_t)(x), &nw_); if (nw_) { *s_ = g.n; gi_push(&g, (x)); } *s_; })
    for (int i = 0; i < nm; i++) {
        int t = mem[i]; for (int k = 0; k < 3; k++) LID(o->t[t][k]);
        if (nm > 1) for (int k = 0; k < 3; k++) { BSeg *s = &S[nseg++]; s->a = o->t[t][k]; s->b = o->t[t][(k + 1) % 3]; s->pl = bo_wall(o->iv[s->a], o->iv[s->b], ax); }
        for (int k = 0; k < o->ns[t]; k++) { S[nseg] = o->seg[t][k]; LID(S[nseg].a); LID(S[nseg].b); nseg++; }
        for (int k = 0; k < o->pts[t].n; k++) LID(o->pts[t].v[k]);
    }
    int u = BU[ax], v = BV[ax];
    for (int i = 0; i < nseg; i++) for (int j = i + 1; j < nseg; j++) {
        const BPt *a = &o->p[S[i].a], *b = &o->p[S[i].b], *c = &o->p[S[j].a], *d = &o->p[S[j].b];
        if (S[i].a == S[j].a || S[i].a == S[j].b || S[i].b == S[j].a || S[i].b == S[j].b) continue;
        if (fmin(a->d[u], b->d[u]) > fmax(c->d[u], d->d[u]) + 1e-3 || fmin(c->d[u], d->d[u]) > fmax(a->d[u], b->d[u]) + 1e-3 || fmin(a->d[v], b->d[v]) > fmax(c->d[v], d->d[v]) + 1e-3 || fmin(c->d[v], d->d[v]) > fmax(a->d[v], b->d[v]) + 1e-3) continue;
        if (bo_orient(a, b, c, ax) * bo_orient(a, b, d, ax) >= 0 || bo_orient(c, d, a, ax) * bo_orient(c, d, b, ax) >= 0) continue;
        int x = bo_tpi(o, &o->pl[rep], &S[i].pl, &S[j].pl); if (x >= 0) LID(x);
    }
    int np = g.n; BPt sup[3]; memset(sup, 0, sizeof sup); BoCtx cx = {o, g.v, sup, np, ax, o->pl[rep].n[ax] > 0 ? 1 : -1};
    GV2 *xy = GEO_NEW(GV2, np + 3); for (int i = 0; i < np; i++) { xy[i].x = o->p[g.v[i]].d[u]; xy[i].y = o->p[g.v[i]].d[v] * cx.s; }
    GeoCdt d; memset(&d, 0, sizeof d); d.vt = GEO_NEW(int, np + 3); d.orient = bo_cdt_orient; d.ctx = &cx; d.xy = xy;
    if (nm == 1) cdt_new(&d, 0, 1, 2);
    else {
        const int64_t B = 1 << 26, q[3][2] = {{-B, -B}, {B, -B}, {0, B}};
        for (int k = 0; k < 3; k++) { sup[k].w = i256(1); sup[k].c[u] = i256(q[k][0]); sup[k].c[v] = i256(q[k][1] * cx.s); sup[k].d[u] = (double)q[k][0]; sup[k].d[v] = (double)(q[k][1] * cx.s); xy[np + k].x = (double)q[k][0]; xy[np + k].y = (double)q[k][1]; }
        cdt_new(&d, np, np + 1, np + 2);
    }
    for (int i = nm == 1 ? 3 : 0; i < np; i++) cdt_insert(&d, i);
    for (int i = 0; i < nseg && !d.crossed; i++) cdt_constrain(&d, LID(S[i].a), LID(S[i].b));
    if (!d.crossed) {
        cdt_polish(&d);
        for (int t = 0; t < d.n; t++) {
            int a = d.v[t][0], b = d.v[t][1], c = d.v[t][2]; if (a >= np || b >= np || c >= np) continue;
            if (nm == 1) { bo_emit(o, fm, NULL, fnext, g.v[a], g.v[b], g.v[c], rep); continue; }
            for (int i = 0; i < nm; i++) {
                int m = mem[i], sn = o->pl[m].n[ax] > 0 ? 1 : -1, in = 1, l[3] = {a, b, c};
                for (int e = 0; e < 3 && in; e++) for (int k = 0; k < 3 && in; k++) if (bo_orient(&o->p[o->t[m][e]], &o->p[o->t[m][(e + 1) % 3]], &o->p[g.v[l[k]]], ax) * sn < 0) in = 0;
                if (in) { if (sn == cx.s) bo_emit(o, fm, NULL, fnext, g.v[a], g.v[b], g.v[c], m); else bo_emit(o, fm, NULL, fnext, g.v[a], g.v[c], g.v[b], m); }
            }
        }
    }
#undef LID
    int bad = d.crossed; cdt_free(&d); free(xy); free(S); free(g.v); gm_free(&id); return !bad;
}
static void bo_emit(Boo *o, GeoMap *fm, int *unused, int **fnp, int a, int b, int c, int src) {
    (void)unused; int s[3] = {a, b, c}, r = 0; while (s[0] > s[1] || s[0] > s[2]) { int x = s[0]; s[0] = s[1]; s[1] = s[2]; s[2] = x; r++; }      /* gira ate o menor vir primeiro */
    int lo = s[1] < s[2] ? s[1] : s[2], hi = s[1] < s[2] ? s[2] : s[1], nw, *h = gm_put(fm, geo_cell(s[0], lo, hi), &nw);
    for (int f = *h; f >= 0; f = (*fnp)[f]) { int *v = o->f[f].v; if (v[0] == s[0] && v[1] == s[1] && v[2] == s[2]) { o->f[f].inc[o->who[src]]++; return; } if (v[0] == s[0] && v[1] == s[2] && v[2] == s[1]) { o->f[f].inc[o->who[src]]--; return; } }
    if (o->nf == o->cf) { o->cf = o->cf ? o->cf * 2 : 1024; o->f = (BFace *)geo_realloc(o->f, sizeof(BFace) * (size_t)o->cf); *fnp = (int *)geo_realloc(*fnp, sizeof(int) * (size_t)o->cf); }
    BFace *f = &o->f[o->nf]; memset(f, 0, sizeof *f); memcpy(f->v, s, sizeof s); f->src = src; f->inc[o->who[src]] = 1; f->comp = -1; memcpy(f->n, o->pl[src].n, sizeof f->n);
    (*fnp)[o->nf] = *h; *h = o->nf++;
}

/* ---- ordem das faces em volta da aresta u->v ---- */
static int bo_cmp1(const BPt *a, const BPt *b, int k) {      /* sinal de b - a no eixo k */
    double e = b->d[k] - a->d[k]; if (fabs(e) > 1e-5) return sgd(e);
    I512 x, y; bn_mul(x.w, 8, b->c[k].w, 4, a->w.w, 4); bn_mul(y.w, 8, a->c[k].w, 4, b->w.w, 4); bn_add(x.w, y.w, 8, 1); return bn_sign(x.w, 8);
}
static void bo_axis(const Boo *o, int u, int v, int *k, int *s) {
    const BPt *a = &o->p[u], *b = &o->p[v]; int best = 0; for (int c = 1; c < 3; c++) if (fabs(b->d[c] - a->d[c]) > fabs(b->d[best] - a->d[best])) best = c;
    for (int c = 0; c < 3; c++) { *k = (best + c) % 3; *s = bo_cmp1(a, b, *k); if (*s) return; }
}
static int bf_dir(const BFace *f, int u, int v) { for (int k = 0; k < 3; k++) if (f->v[k] == u && f->v[(k + 1) % 3] == v) return 1; return -1; }
static int bm_cross(const int64_t *a, int sa, const int64_t *b, int sb, int k, int s) { I128 x = (I128)a[BU[k]] * b[BV[k]] - (I128)a[BV[k]] * b[BU[k]]; return sg128(x) * sa * sb * s; }
static int bm_dot(const int64_t *a, int sa, const int64_t *b, int sb) { I128 x = 0; for (int k = 0; k < 3; k++) x += (I128)a[k] * b[k]; return sg128(x) * sa * sb; }
static void bo_sort(const Boo *o, int *l, int n, int u, int v) {      /* anti-horario em volta de u->v, a partir de l[0] */
    int k, s; bo_axis(o, u, v, &k, &s); const BFace *r = &o->f[l[0]]; int rs = bf_dir(r, u, v), hs[256], *H = n <= 256 ? hs : GEO_NEW(int, n);
#define HALF(f, d) ({ int c_ = bm_cross(r->n, rs, (f)->n, (d), k, s); c_ > 0 ? 1 : c_ < 0 ? 3 : bm_dot(r->n, rs, (f)->n, (d)) > 0 ? 0 : 2; })
    for (int i = 0; i < n; i++) H[i] = HALF(&o->f[l[i]], bf_dir(&o->f[l[i]], u, v));
#undef HALF
    for (int i = 2; i < n; i++) {
        int x = l[i], hx = H[i], dx = bf_dir(&o->f[x], u, v), j = i;
        while (j > 1 && (H[j - 1] > hx || (H[j - 1] == hx && bm_cross(o->f[x].n, dx, o->f[l[j - 1]].n, bf_dir(&o->f[l[j - 1]], u, v), k, s) > 0))) { l[j] = l[j - 1]; H[j] = H[j - 1]; j--; }
        l[j] = x; H[j] = hx;
    }
    if (H != hs) free(H);
}
/* numero de voltas do vertice de entrada v em relacao as outras pecas; 0 se v encosta em alguma */
static int bo_outer(const Boo *o, const GeoBvh *b, const int *tcomp, int comp, int v, int w[2]) {
    const int64_t *q = o->iv[v]; int cap = 4096, *l = GEO_NEW(int, cap); w[0] = w[1] = 0; GV3 lo = gv((double)q[0], (double)q[1], (double)q[2]), hi = gv(1e30, lo.y, lo.z);
    int n = geo_box_query(b, lo, hi, l, cap), ok = 1; if (n > cap) { l = (int *)geo_realloc(l, sizeof(int) * (size_t)n); n = geo_box_query(b, lo, hi, l, n); }
    for (int i = 0; i < n && ok; i++) {
        int t = l[i]; if (tcomp[t] == comp) continue;
        const BPlane *p = &o->pl[t]; I128 sd = bo_side(p, q); const int64_t *V[3]; for (int k = 0; k < 3; k++) V[k] = o->iv[o->t[t][k]];
        if (!sd && bo_in2(q, V[0], V[1], V[2], o->ax[t], p->n[o->ax[t]] > 0 ? 1 : -1)) { ok = 0; break; }
        if (!p->n[0]) continue;
        int s = p->n[0] > 0 ? 1 : -1, in = 1;
        for (int k = 0; k < 3 && in; k++) { const int64_t *a = V[k], *c = V[(k + 1) % 3]; int64_t e = bo_o2(a, c, q, 0); if (!e) e = -(c[2] - a[2]); if (!e) e = c[1] - a[1]; if ((e > 0 ? 1 : -1) != s) in = 0; }
        if (in && sg128(sd) * s < 0) w[o->who[t]] += s;      /* raio +x cruza a frente; sair pela face = estava dentro */
    }
    free(l); return ok;
}
/* faces de cada peca: valor de fora em volta do vertice extremo */
static void bo_base(const Boo *o, const GeoInts *cf, int comp, const int *vhead, const int *vnext, int *face, int w[2]) {
    int v = -1; (void)comp; for (int i = 0; i < cf->n; i++) for (int k = 0; k < 3; k++) { int x = o->f[cf->v[i]].v[k]; if (o->p[x].in < 0) continue; const int64_t *a = o->iv[x], *b = v >= 0 ? o->iv[v] : NULL; if (!b || a[0] < b[0] || (a[0] == b[0] && (a[1] < b[1] || (a[1] == b[1] && a[2] < b[2])))) v = x; }
    int best = -1; I256 bx = i256(0), by = i256(0); const int64_t *pv = o->iv[v];
#define DIFF(u, k, r) { I256 t_ = i256(pv[k]), m_; bn_mul(m_.w, 4, o->p[u].w.w, 4, t_.w, 4); r = o->p[u].c[k]; bn_add(r.w, m_.w, 4, 1); }
    for (int h = vhead[v]; h >= 0; h = vnext[h]) { const BFace *f = &o->f[h / 3]; if (f->comp != o->f[cf->v[0]].comp) continue; for (int k = 1; k < 3; k++) {
        int u = f->v[(h % 3 + k) % 3]; I256 dx, dy; DIFF(u, 0, dx) DIFF(u, 1, dy) if (!bn_sign(dx.w, 4) && !bn_sign(dy.w, 4)) continue;
        if (best >= 0) { I512 a, b; bn_mul(a.w, 8, dx.w, 4, by.w, 4); bn_mul(b.w, 8, dy.w, 4, bx.w, 4); bn_add(a.w, b.w, 8, 1); if (bn_sign(a.w, 8) <= 0) continue; }
        best = u; bx = dx; by = dy;
    } }
#undef DIFF
    int k, s, f0 = -1, h0 = 0, d0 = 0; bo_axis(o, v, best, &k, &s);
    for (int h = vhead[v]; h >= 0; h = vnext[h]) {
        const BFace *f = &o->f[h / 3]; if (f->comp != o->f[cf->v[0]].comp || (f->v[0] != best && f->v[1] != best && f->v[2] != best)) continue;
        int d = bf_dir(f, v, best); I256 a = i256((I128)f->n[0] * d), b = i256((I128)f->n[1] * d), x, y; bn_mul(x.w, 4, a.w, 4, by.w, 4); bn_mul(y.w, 4, b.w, 4, bx.w, 4); bn_add(x.w, y.w, 4, 1);
        int hf = bn_sign(x.w, 4);                    /* m.o < 0: primeira metade; 0: atras; > 0: segunda */
        if (f0 < 0 || hf < h0 || (hf == h0 && bm_cross(f->n, d, o->f[f0].n, d0, k, s) > 0)) { f0 = h / 3; h0 = hf; d0 = d; }
    }
    *face = f0; for (int c = 0; c < 2; c++) w[c] = d0 > 0 ? -o->f[f0].inc[c] : 0;
}
static int bo_inside(const int *w, GeoOp op) { int a = w[0] > 0, b = w[1] > 0; return op == GEO_UNION ? a || b : op == GEO_DIFF ? a && !b : op == GEO_INTER ? a && b : a != b; }

static void geo_bary(GV3 p, GV3 a, GV3 b, GV3 c, double w[3]) {
    GV3 n = gv_cross(gv_sub(b, a), gv_sub(c, a)); double d = gv_dot(n, n); if (d <= 0) { w[0] = 1; w[1] = w[2] = 0; return; }
    w[1] = gv_dot(gv_cross(gv_sub(p, a), gv_sub(c, a)), n) / d; w[2] = gv_dot(gv_cross(gv_sub(b, a), gv_sub(p, a)), n) / d; for (int k = 1; k < 3; k++) w[k] = geo_clamp(w[k], 0, 1); if (w[1] + w[2] > 1) { double s = w[1] + w[2]; w[1] /= s; w[2] /= s; } w[0] = 1 - w[1] - w[2];
}
static void bo_free(Boo *o) {
    for (int i = 0; i < o->nt; i++) { free(o->seg[i]); free(o->pts[i].v); }
    free(o->iv); free(o->t); free(o->who); free(o->org); free(o->pl); free(o->ax); free(o->p); free(o->cnext); free(o->seg); free(o->ns); free(o->cs); free(o->pts); free(o->uf); free(o->f); gm_free(&o->cell);
}
static GeoMesh *bo_run(const GeoMesh *A, const GeoMesh *B, GeoOp op) {
    const GeoMesh *M[2] = {A, B}; Boo o; memset(&o, 0, sizeof o); GeoMesh *out = NULL; int nt = 0, nv = 0; GV3 lo = gv(1e300, 1e300, 1e300), hi = gv(-1e300, -1e300, -1e300);
    for (int i = 0; i < 2; i++) if (M[i] && M[i]->nt) {
        GeoCheck c; memset(&c, 0, sizeof c); for (int k = 0; k < M[i]->nt && !c.bad_index; k++) for (int j = 0; j < 3; j++) { int v = M[i]->t[k][j]; if (v < 0 || v >= M[i]->nv) { c.bad_index = 1; break; } GV3 p = M[i]->p[v]; if (!geo_finite(p.x) || !geo_finite(p.y) || !geo_finite(p.z)) c.bad_index = 1; else { lo.x = fmin(lo.x, p.x); lo.y = fmin(lo.y, p.y); lo.z = fmin(lo.z, p.z); hi.x = fmax(hi.x, p.x); hi.y = fmax(hi.y, p.y); hi.z = fmax(hi.z, p.z); } }
        if (c.bad_index) { geo_fail("mesh %c has an index out of range or a coordinate that is not a number", 'A' + i); return NULL; }
        nt += M[i]->nt; nv += M[i]->nv;
    }
    if (!nt) return geo_new();
    double ext = fmax(hi.x - lo.x, fmax(hi.y - lo.y, hi.z - lo.z)) / 2; if (!(ext > 0)) { geo_fail("the mesh has no size"); return NULL; }
    { int e2; frexp(ext / 8388000.0, &e2); o.step = ldexp(1, e2); }      /* passo potencia de 2 e origem multipla dele: 0.5, 1.25, 3 caem exatos na grade */
    o.org0[0] = round((lo.x + hi.x) / 2 / o.step) * o.step; o.org0[1] = round((lo.y + hi.y) / 2 / o.step) * o.step; o.org0[2] = round((lo.z + hi.z) / 2 / o.step) * o.step;
    o.iv = (int64_t (*)[3])geo_zalloc(24 * (size_t)nv); GV3 *keep = GEO_NEW(GV3, nv); int *map = GEO_NEW(int, nv); gm_init(&o.cell, (size_t)nv);
    for (int i = 0, b = 0; i < 2; i++) if (M[i] && M[i]->nt) {
        for (int k = 0; k < M[i]->nv; k++) {
            GV3 p = M[i]->p[k]; BPt q; if (!geo_finite(p.x) || p.x < lo.x || p.x > hi.x || p.y < lo.y || p.y > hi.y || p.z < lo.z || p.z > hi.z) p = lo;      /* vertice sem uso */
            int64_t c[3]; for (int a = 0; a < 3; a++) { c[a] = llround((gv_get(p, a) - o.org0[a]) / o.step); q.c[a] = i256(c[a]); }
            q.w = i256(1); q.in = o.np; int id = bo_point(&o, &q); if (id == o.np - 1 && o.p[id].in == id) { memcpy(o.iv[id], c, sizeof c); keep[id] = p; } map[b + k] = id;
        }
        b += M[i]->nv;
    }
    o.niv = o.np; o.t = (int (*)[3])geo_zalloc(12 * (size_t)nt); o.who = GEO_NEW(uint8_t, nt); o.org = GEO_NEW(int, nt); o.pl = GEO_NEW(BPlane, nt); o.ax = GEO_NEW(int, nt);
    for (int i = 0, b = 0; i < 2; i++) if (M[i] && M[i]->nt) {
        int fl = geo_volume(M[i]) < 0;               /* malha do avesso: conta como solido */
        for (int k = 0; k < M[i]->nt; k++) {
            int a = map[b + M[i]->t[k][0]], c = map[b + M[i]->t[k][fl ? 2 : 1]], d = map[b + M[i]->t[k][fl ? 1 : 2]]; if (a == c || c == d || a == d) continue;
            BPlane p = bo_plane(o.iv[a], o.iv[c], o.iv[d]); if (!p.n[0] && !p.n[1] && !p.n[2]) continue;      /* fio: os vizinhos se encontram no passo 1 */
            int ax = 0; for (int x = 1; x < 3; x++) if (llabs(p.n[x]) > llabs(p.n[ax])) ax = x;
            o.t[o.nt][0] = a; o.t[o.nt][1] = c; o.t[o.nt][2] = d; o.who[o.nt] = (uint8_t)i; o.org[o.nt] = k; o.pl[o.nt] = p; o.ax[o.nt++] = ax;
        }
        b += M[i]->nv;
    }
    free(map); nt = o.nt;
    o.seg = GEO_NEW(BSeg *, nt); o.ns = GEO_NEW(int, nt); o.cs = GEO_NEW(int, nt); o.pts = GEO_NEW(GeoInts, nt); o.uf = GEO_NEW(int, nt); for (int i = 0; i < nt; i++) o.uf[i] = i;
    GeoMap fm; gm_init(&fm, (size_t)nt); int *fnext = NULL; GeoBvh *bvh = NULL; int *vhead = NULL, *vnext = NULL, *enext = NULL, *tcomp = NULL; GeoMap em; memset(&em, 0, sizeof em); GeoInts q = {0}, comp = {0}, l = {0};
    if (!nt) { geo_fail("every triangle is smaller than the precision of the operation"); goto end; }
    GeoMesh g; memset(&g, 0, sizeof g); g.nt = nt; g.t = o.t; g.nv = o.niv; g.p = GEO_NEW(GV3, o.niv); for (int i = 0; i < o.niv; i++) g.p[i] = gv((double)o.iv[i][0], (double)o.iv[i][1], (double)o.iv[i][2]);
    bvh = geo_bvh(&g); free(g.p);
    int cap = 1024, *hit = GEO_NEW(int, cap);
    for (int i = 0; i < nt; i++) {
        const GV3 *t = bvh->q[i]; GV3 a = gv(fmin(t[0].x, fmin(t[1].x, t[2].x)), fmin(t[0].y, fmin(t[1].y, t[2].y)), fmin(t[0].z, fmin(t[1].z, t[2].z))), b = gv(fmax(t[0].x, fmax(t[1].x, t[2].x)), fmax(t[0].y, fmax(t[1].y, t[2].y)), fmax(t[0].z, fmax(t[1].z, t[2].z)));
        int n = geo_box_query(bvh, a, b, hit, cap); if (n > cap) { cap = n * 2; hit = (int *)geo_realloc(hit, sizeof(int) * (size_t)cap); n = geo_box_query(bvh, a, b, hit, cap); }
        for (int k = 0; k < n; k++) if (hit[k] > i) bo_pair(&o, i, hit[k]);
    }
    free(hit);
    {   /* grupos no mesmo plano */
        int *head = GEO_NEW(int, nt), *nx = GEO_NEW(int, nt), ok = 1; memset(head, 0xff, sizeof(int) * (size_t)nt);
        for (int i = nt - 1; i >= 0; i--) { int r = uf_find(o.uf, i); nx[i] = head[r]; head[r] = i; }
        for (int i = 0; i < nt && ok; i++) if (head[i] >= 0) {
            if (nx[head[i]] < 0 && !o.ns[i] && !o.pts[i].n) { bo_emit(&o, &fm, NULL, &fnext, o.t[i][0], o.t[i][1], o.t[i][2], i); continue; }
            l.n = 0; for (int j = head[i]; j >= 0; j = nx[j]) gi_push(&l, j);
            ok = bo_cluster(&o, l.v, l.n, &fm, &fnext);
        }
        free(head); free(nx); if (!ok) { geo_fail("internal: the cut lines of a triangle did not close"); goto end; }
    }
    /* arestas e vertices do complexo */
    int nf = o.nf, nh = 3 * nf; gm_init(&em, (size_t)nh / 2 + 1); enext = GEO_NEW(int, nh); vnext = GEO_NEW(int, nh); vhead = GEO_NEW(int, o.np); memset(vhead, 0xff, sizeof(int) * (size_t)o.np);
    for (int h = 0; h < nh; h++) { int a = o.f[h / 3].v[h % 3], b = o.f[h / 3].v[(h + 1) % 3], nw, *s = gm_put(&em, geo_ekey(a, b), &nw); enext[h] = *s; *s = h; vnext[h] = vhead[a]; vhead[a] = h; }
    tcomp = GEO_NEW(int, nt); memset(tcomp, 0xff, sizeof(int) * (size_t)nt); int nc = 0; GeoInts cstart = {0};
    for (int f0 = 0; f0 < nf; f0++) if (o.f[f0].comp < 0) {
        gi_push(&cstart, comp.n); o.f[f0].comp = nc; o.f[f0].seen = 1; q.n = 0; gi_push(&q, f0);
        while (q.n) {
            int f = q.v[--q.n]; gi_push(&comp, f); tcomp[o.f[f].src] = nc;
            for (int k = 0; k < 3; k++) {
                int a = o.f[f].v[k], b = o.f[f].v[(k + 1) % 3], u = a < b ? a : b, v = a < b ? b : a; l.n = 0; for (int h = gm_get(&em, geo_ekey(a, b)); h >= 0; h = enext[h]) gi_push(&l, h / 3);
                if (l.n > 2) bo_sort(&o, l.v, l.n, u, v);
                int at = 0; while (l.v[at] != f) at++;
                int d = bf_dir(&o.f[f], u, v), w[2]; for (int c = 0; c < 2; c++) w[c] = d > 0 ? o.f[f].w[c] : o.f[f].w[c] + o.f[f].inc[c];      /* setor logo depois de f */
                for (int i = 1; i <= l.n; i++) {
                    BFace *x = &o.f[l.v[(at + i) % l.n]]; int dx = bf_dir(x, u, v), fr[2]; for (int c = 0; c < 2; c++) { if (dx > 0) { w[c] -= x->inc[c]; fr[c] = w[c]; } else { fr[c] = w[c]; w[c] += x->inc[c]; } }
                    if (!x->seen) { x->seen = 1; x->comp = nc; x->w[0] = fr[0]; x->w[1] = fr[1]; gi_push(&q, l.v[(at + i) % l.n]); }
                    else if (x->w[0] != fr[0] || x->w[1] != fr[1]) { const BPt *z = &o.p[u]; geo_fail("the mesh is not closed near (%.4g, %.4g, %.4g): repair it first (geo_repair)", o.org0[0] + z->d[0] * o.step, o.org0[1] + z->d[1] * o.step, o.org0[2] + z->d[2] * o.step); free(cstart.v); goto end; }
                }
            }
        }
        nc++;
    }
    gi_push(&cstart, comp.n);
    {   /* triangulo cujos retalhos coincidem todos com os de outro: a peca e a do grupo dele */
        int *rc = GEO_NEW(int, nt); memset(rc, 0xff, sizeof(int) * (size_t)nt); for (int i = 0; i < nt; i++) if (tcomp[i] >= 0) rc[uf_find(o.uf, i)] = tcomp[i];
        for (int i = 0; i < nt; i++) if (tcomp[i] < 0) tcomp[i] = rc[uf_find(o.uf, i)];
        free(rc);
    }
    for (int c = 0; c < nc; c++) {
        GeoInts cf = {comp.v + cstart.v[c], cstart.v[c + 1] - cstart.v[c], 0}; int f0, w[2], x[2] = {0, 0}, ok = nc == 1; bo_base(&o, &cf, c, vhead, vnext, &f0, w);
        for (int i = 0; i < cf.n && !ok; i++) for (int k = 0; k < 3 && !ok; k++) { int v = o.f[cf.v[i]].v[k]; if (o.p[v].in >= 0) ok = bo_outer(&o, bvh, tcomp, c, v, x); }
        for (int k = 0; k < 2; k++) w[k] += x[k] - o.f[f0].w[k];
        for (int i = 0; i < cf.n; i++) for (int k = 0; k < 2; k++) o.f[cf.v[i]].w[k] += w[k];
    }
    free(cstart.v);
    /* 0: limpa, vertices de entrada na posicao original; se algo mais fino que a tolerancia se cruzar, 1: limpa, tudo na grade; 2: crua, na grade */
    for (int mode = 0; mode < 3; mode++) {   /* saida: faces que separam dentro de fora; cada cunha de solido tem as suas arestas */
        int8_t *kd = GEO_NEW(int8_t, nf); int no = 0, *fo = GEO_NEW(int, nf);
        for (int f = 0; f < nf; f++) { int bk[2] = {o.f[f].w[0] + o.f[f].inc[0], o.f[f].w[1] + o.f[f].inc[1]}, fr = bo_inside(o.f[f].w, op), b = bo_inside(bk, op); fo[f] = -1; if (fr != b) { kd[f] = b ? 1 : -1; fo[f] = no++; } }
        int *opp = GEO_NEW(int, 3 * (size_t)no), *gid = GEO_NEW(int, 3 * (size_t)no); out = geo_new(); geo_reserve(out, o.np, no);
        int fl = 0; for (int i = 0; i < 2; i++) if (M[i]) fl |= geo_flags(M[i]) & (GEO_UV | GEO_COL | GEO_SKIN);
        geo_attr(out, fl | GEO_NR); GeoMesh *vm = geo_new(); geo_reserve(vm, o.np, 0); geo_attr(vm, fl & (GEO_COL | GEO_SKIN)); uint8_t *done = GEO_NEW(uint8_t, o.np);
        for (int i = 0; i < o.np; i++) geo_vert(vm, i < o.niv && !mode ? keep[i] : gv(o.org0[0] + o.p[i].d[0] * o.step, o.org0[1] + o.p[i].d[1] * o.step, o.org0[2] + o.p[i].d[2] * o.step));
        for (int f = 0; f < nf; f++) if (kd[f]) {
            const BFace *x = &o.f[f]; const GeoMesh *s = M[o.who[x->src]]; int st = o.org[x->src], v[3] = {x->v[0], x->v[kd[f] > 0 ? 1 : 2], x->v[kd[f] > 0 ? 2 : 1]}, t = geo_tri(out, v[0], v[1], v[2], s->mat[st]); out->grp[t] = s->grp[st];
            GV3 pn = gv_mul(gv_norm(gv((double)x->n[0], (double)x->n[1], (double)x->n[2])), kd[f]); for (int k = 0; k < 3; k++) { float *n = out->nr[3 * t + k]; n[0] = (float)pn.x; n[1] = (float)pn.y; n[2] = (float)pn.z; }      /* plano de origem: guia a limpeza */
            for (int k = 0; k < 3; k++) {
                gid[3 * t + k] = v[k]; if (!(fl)) continue;
                double w[3]; geo_bary(vm->p[v[k]], s->p[s->t[st][0]], s->p[s->t[st][1]], s->p[s->t[st][2]], w);
                if (out->uv && s->uv) for (int c = 0; c < 2; c++) out->uv[3 * t + k][c] = (float)(w[0] * s->uv[3 * st][c] + w[1] * s->uv[3 * st + 1][c] + w[2] * s->uv[3 * st + 2][c]);
                if (!done[v[k]]) { done[v[k]] = 1; geo_mix_vattr(vm, v[k], s, s->t[st], w, 3); }
            }
        }
        for (size_t i = 0; i < em.cap; i++) if (em.k[i] != ~0ull) {
            int u = (int)(em.k[i] >> 32), v = (int)(uint32_t)em.k[i]; l.n = 0; for (int h = em.v[i]; h >= 0; h = enext[h]) if (kd[h / 3]) gi_push(&l, h / 3);
            if (l.n > 2) bo_sort(&o, l.v, l.n, u, v);
            for (int j = 0; j < l.n; j++) {          /* depois de l[j] no sentido anti-horario ha solido? entao l[j] e a seguinte fecham a cunha */
                int f = l.v[j], e = l.v[(j + 1) % l.n]; if (bf_dir(&o.f[f], u, v) * kd[f] > 0) continue;
                int hf = 0, he = 0, tf = fo[f], te = fo[e];
                for (int k = 0; k < 3; k++) { int a = gid[3 * tf + k], b = gid[3 * tf + (k + 1) % 3]; if ((a == u && b == v) || (a == v && b == u)) hf = 3 * tf + k; a = gid[3 * te + k]; b = gid[3 * te + (k + 1) % 3]; if ((a == u && b == v) || (a == v && b == u)) he = 3 * te + k; }
                opp[hf] = he; opp[he] = hf;
            }
        }
        for (int i = 0; i < o.np; i++) geo_cp_vattr(out, geo_vert(out, vm->p[i]), vm, i);
        uint8_t *lock = geo_split_pairs(out, &opp, o.niv); geo_free(vm); free(kd); free(fo); free(gid); free(done); free(opp);
        if (mode < 2) geo_tidy(out, lock); else geo_drop(out, GEO_NR);
        free(lock); if (mode == 2 || !geo_self_hits(out, NULL, 0)) break;
        geo_free(out); out = NULL;
    }
end:
    free(fnext); gm_free(&fm); if (em.k) gm_free(&em);
    geo_bvh_free(bvh); free(vhead); free(vnext); free(enext); free(tcomp); free(q.v); free(comp.v); free(l.v); free(keep); bo_free(&o); return out;
}
GEO_API GeoMesh *geo_bool(const GeoMesh *a, const GeoMesh *b, GeoOp op) { return bo_run(a, b, op); }
GEO_API GeoMesh *geo_union_self(const GeoMesh *m) { return bo_run(m, NULL, GEO_UNION); }
