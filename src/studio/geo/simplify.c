/* ---------- studio/geo/simplify.c: juncao de arestas, simplificacao, niveis de detalhe ----------
 * Junta u em v (v nao se move): a malha simplificada usa so vertices da original, entao pesos de osso e cor continuam exatos.
 * Costura de UV, aresta viva e troca de material sao linhas: um vertice nelas so anda ao longo da linha. */
typedef struct { double a[10], w; } SxQ;            /* xx xy xz xw yy yz yw zz zw ww */
typedef struct { double c; int u, v, eu, ev; } SxItem;
typedef struct {
    GeoMesh *m; int *head, *next, *ver; uint8_t *dead, *kind; SxQ *q; double *acc;      /* cantos por vertice em lista */
    int *mark, stamp, alive; SxItem *h; size_t hn, hc;
} GSx;
static int gsx_same(const GeoMesh *m, int a, int b) {
    if (m->uv) for (int k = 0; k < 2; k++) if (fabs((double)m->uv[a][k] - m->uv[b][k]) > 1e-5 * (1 + fabs((double)m->uv[a][k]))) return 0;
    if (m->nr) for (int k = 0; k < 3; k++) if (fabs((double)m->nr[a][k] - m->nr[b][k]) > 2e-4) return 0;
    return 1;
}
static void gsx_plane(SxQ *q, GV3 n, double d, double w) {
    double p[4] = {n.x, n.y, n.z, d}; int c = 0; for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) q->a[c++] += w * p[i] * p[j];
}
static double gsx_eval(const SxQ *a, const SxQ *b, GV3 p) {
    double q[10]; for (int i = 0; i < 10; i++) q[i] = a->a[i] + b->a[i];
    return q[0] * p.x * p.x + q[4] * p.y * p.y + q[7] * p.z * p.z + q[9] + 2 * (q[1] * p.x * p.y + q[2] * p.x * p.z + q[3] * p.x + q[5] * p.y * p.z + q[6] * p.y + q[8] * p.z);
}
static int gsx_less(const SxItem *a, const SxItem *b) { return a->c != b->c ? a->c < b->c : a->u != b->u ? a->u < b->u : a->v < b->v; }
static void gsx_push(GSx *s, SxItem x) {
    if (s->hn == s->hc) { s->hc = s->hc ? s->hc * 2 : 1024; s->h = (SxItem *)geo_realloc(s->h, sizeof(SxItem) * s->hc); }
    size_t i = s->hn++; while (i && gsx_less(&x, &s->h[(i - 1) / 2])) { s->h[i] = s->h[(i - 1) / 2]; i = (i - 1) / 2; } s->h[i] = x;
}
static SxItem gsx_pop(GSx *s) {
    SxItem r = s->h[0], x = s->h[--s->hn]; size_t i = 0;
    for (;;) { size_t c = 2 * i + 1; if (c >= s->hn) break; if (c + 1 < s->hn && gsx_less(&s->h[c + 1], &s->h[c])) c++; if (!gsx_less(&s->h[c], &x)) break; s->h[i] = s->h[c]; i = c; }
    s->h[i] = x; return r;
}
/* aresta u-v: devolve quantas faces tem e se e uma linha (borda, costura, material) */
static int gsx_edge(const GSx *s, int u, int v, int *feat, int c0[4]) {
    const GeoMesh *m = s->m; int n = 0; for (int h = s->head[u]; h >= 0; h = s->next[h]) { int t = h / 3; for (int k = 1; k < 3; k++) if (m->t[t][(h % 3 + k) % 3] == v && n < 4) c0[n++] = h; }
    *feat = 1; if (n != 2) return n;
    int a[2]; for (int i = 0; i < 2; i++) { int t = c0[i] / 3, k = 0; while (m->t[t][k] != v) k++; a[i] = 3 * t + k; }
    *feat = m->mat[c0[0] / 3] != m->mat[c0[1] / 3] || !gsx_same(m, c0[0], c0[1]) || !gsx_same(m, a[0], a[1]); return n;
}
static void gsx_classify(GSx *s, int u) {              /* 0 livre, 1 numa linha, 2 preso */
    int n = 0, bad = 0, c[4]; ++s->stamp;
    for (int h = s->head[u]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int v = s->m->t[h / 3][(h % 3 + k) % 3], f; if (s->mark[v] == s->stamp) continue; s->mark[v] = s->stamp; int e = gsx_edge(s, u, v, &f, c); if (e > 2) bad = 1; n += f; }
    s->kind[u] = bad || (n && n != 2) ? 2 : n ? 1 : 0;
}
static GSx *gsx_new(GeoMesh *m) {
    GSx *s = GEO_NEW(GSx, 1); s->m = m; s->head = GEO_NEW(int, m->nv); s->next = GEO_NEW(int, 3 * (size_t)m->nt); s->ver = GEO_NEW(int, m->nv); s->mark = GEO_NEW(int, m->nv); s->dead = GEO_NEW(uint8_t, m->nt); s->kind = GEO_NEW(uint8_t, m->nv); s->q = GEO_NEW(SxQ, m->nv); s->acc = GEO_NEW(double, m->nv);
    memset(s->head, 0xff, sizeof(int) * (size_t)m->nv); s->alive = m->nt; for (int h = 3 * m->nt - 1; h >= 0; h--) { int v = m->t[h / 3][h % 3]; s->next[h] = s->head[v]; s->head[v] = h; }
    for (int v = 0; v < m->nv; v++) gsx_classify(s, v);
    return s;
}
static void gsx_free(GSx *s) {
    uint8_t *k = GEO_NEW(uint8_t, s->m->nt); for (int i = 0; i < s->m->nt; i++) k[i] = !s->dead[i];
    geo_keep(s->m, k); geo_compact(s->m); free(k); free(s->head); free(s->next); free(s->ver); free(s->mark); free(s->dead); free(s->kind); free(s->q); free(s->acc); free(s->h); free(s);
}
/* pode juntar u em v? mincos: quanto a normal pode girar; maxd: distancia maxima de v aos planos em volta de u (<0 sem teto) */
static int gsx_ok(GSx *s, int u, int v, double mincos, double maxd, double maxlen, double *dist) {
    const GeoMesh *m = s->m; int c[4], feat, n = gsx_edge(s, u, v, &feat, c); if (n < 1 || n > 2 || s->kind[u] == 2 || (s->kind[u] == 1 && !feat)) return 0;
    int vb = 0, cf[4]; if (n == 2 && s->kind[u] == 0 && feat) return 0;
    /* vizinhos em comum: so os vertices opostos a aresta */
    int st = ++s->stamp, com = 0; for (int h = s->head[v]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) s->mark[m->t[h / 3][(h % 3 + k) % 3]] = st;
    int st2 = ++s->stamp; for (int h = s->head[u]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int w = m->t[h / 3][(h % 3 + k) % 3]; if (s->mark[w] == st) { s->mark[w] = st2; com++; } }
    if (com != n) return 0;
    double dm = 0; int other = -1;
    if (s->kind[u] == 1) { int x = ++s->stamp; for (int h = s->head[u]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int w = m->t[h / 3][(h % 3 + k) % 3]; if (w == v || s->mark[w] == x) continue; s->mark[w] = x; gsx_edge(s, u, w, &vb, cf); if (vb) other = w; }
        if (other >= 0 && maxd >= 0) { GV3 d = gv_norm(gv_sub(m->p[v], m->p[other])), e = gv_sub(m->p[u], m->p[other]); dm = gv_len(gv_mad(e, d, -gv_dot(e, d))); if (gv_dot(e, d) < 0) return 0; } }
    for (int h = s->head[u]; h >= 0; h = s->next[h]) {
        int t = h / 3, k = h % 3, a = m->t[t][(k + 1) % 3], b = m->t[t][(k + 2) % 3]; if (a == v || b == v) continue;
        for (int g = s->head[v]; g >= 0; g = s->next[g]) { int x = m->t[g / 3][(g % 3 + 1) % 3], y = m->t[g / 3][(g % 3 + 2) % 3]; if ((x == a && y == b) || (x == b && y == a)) return 0; }      /* fecharia uma face dupla */
        GV3 o = m->nr && maxd >= 0 && mincos > 0.9 ? gv(m->nr[h][0], m->nr[h][1], m->nr[h][2]) : gv_norm(gv_cross(gv_sub(m->p[a], m->p[u]), gv_sub(m->p[b], m->p[u])));
        GV3 e1 = gv_sub(m->p[a], m->p[v]), e2 = gv_sub(m->p[b], m->p[v]), nn = gv_cross(e1, e2), e3 = gv_sub(m->p[b], m->p[a]); double l = fmax(gv_dot(e1, e1), fmax(gv_dot(e2, e2), gv_dot(e3, e3))), ar = gv_len(nn);
        GV3 z1 = gv_sub(m->p[a], m->p[u]), z2 = gv_sub(m->p[b], m->p[u]); double ol = fmax(gv_dot(z1, z1), fmax(gv_dot(z2, z2), gv_dot(e3, e3))), oa = gv_len(gv_cross(z1, z2));
        if (ar <= 1e-6 * l || gv_dot(nn, o) < mincos * ar) return 0;
        if (ar / l < 0.02 && ar / l < 0.5 * oa / (ol + 1e-300)) return 0;                      /* nao troca triangulo bom por agulha */
        if (maxlen > 0 && (gv_dot(e1, e1) > maxlen * maxlen || gv_dot(e2, e2) > maxlen * maxlen)) return 0;
        dm = fmax(dm, fabs(gv_dot(gv_sub(m->p[v], m->p[u]), o)));
        if (m->uv) {                                 /* a face nao pode virar no mapa de textura */
            int r = -1; for (int i = 0; i < n; i++) if (gsx_same(m, c[i], h)) r = c[i]; if (r < 0) return 0;
            int q = r / 3 * 3; while (m->t[r / 3][q % 3] != v) q++;
            const float *U = m->uv[h], *V = m->uv[q], *A = m->uv[3 * t + (k + 1) % 3], *B = m->uv[3 * t + (k + 2) % 3];
            double o1 = ((double)A[0] - U[0]) * ((double)B[1] - U[1]) - ((double)A[1] - U[1]) * ((double)B[0] - U[0]), o2 = ((double)A[0] - V[0]) * ((double)B[1] - V[1]) - ((double)A[1] - V[1]) * ((double)B[0] - V[0]); if (o1 * o2 < 0 || (o2 == 0 && o1 != 0)) return 0;
        }
    }
    *dist = dm; return maxd < 0 || dm + fmax(s->acc[u], s->acc[v]) <= maxd;
}
static void gsx_do(GSx *s, int u, int v, double dist) {
    GeoMesh *m = s->m; int c[4], feat, n = gsx_edge(s, u, v, &feat, c), cv[4]; for (int i = 0; i < n; i++) { int q = c[i] / 3 * 3; while (m->t[c[i] / 3][q % 3] != v) q++; cv[i] = q; }
    int last = -1;
    for (int h = s->head[u], nx; h >= 0; h = nx) {
        nx = s->next[h]; int t = h / 3, k = h % 3; if (m->t[t][(k + 1) % 3] == v || m->t[t][(k + 2) % 3] == v) { s->dead[t] = 1; s->alive--; continue; }
        int r = -1; for (int i = 0; i < n; i++) if (r < 0 && gsx_same(m, c[i], h)) r = cv[i];
        if (r < 0) r = cv[0];
        if (m->uv) memcpy(m->uv[h], m->uv[r], 8);
        if (m->nr) memcpy(m->nr[h], m->nr[r], 12);
        m->t[t][k] = v; s->next[h] = last; last = h;
    }
    s->head[u] = -1;
    for (int h = last, nx; h >= 0; h = nx) { nx = s->next[h]; s->next[h] = s->head[v]; s->head[v] = h; }
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) {      /* tira as faces mortas das listas */
        int x = m->t[c[i] / 3][k]; if (x == u) continue;
        int *p = &s->head[x]; while (*p >= 0) { if (s->dead[*p / 3]) *p = s->next[*p]; else p = &s->next[*p]; }
    }
    for (int i = 0; i < 10; i++) s->q[v].a[i] += s->q[u].a[i];
    s->q[v].w += s->q[u].w; s->acc[v] = fmax(s->acc[u], s->acc[v]) + dist; s->ver[u]++; s->ver[v]++;
}
static void gsx_offer(GSx *s, int u, int v) {
    if (s->kind[u] == 2) return;
    GV3 d = gv_sub(s->m->p[u], s->m->p[v]); SxItem x; x.c = fmax(0, gsx_eval(&s->q[u], &s->q[v], s->m->p[v])) + 1e-7 * gv_dot(d, d) * (s->q[u].w + s->q[v].w); x.u = u; x.v = v; x.eu = s->ver[u]; x.ev = s->ver[v]; gsx_push(s, x);
}
static void gsx_offers(GSx *s, int v, int both) {
    int st = ++s->stamp, *m = s->mark; for (int h = s->head[v]; h >= 0; h = s->next[h]) for (int k = 1; k < 3; k++) { int w = s->m->t[h / 3][(h % 3 + k) % 3]; if (m[w] == st) continue; m[w] = st; gsx_offer(s, v, w); if (both) gsx_offer(s, w, v); }
}
static void gsx_quadrics(GSx *s) {
    GeoMesh *m = s->m; int c[4], f;
    for (int t = 0; t < m->nt; t++) { GV3 n = geo_tn(m, t); double a = gv_len(n) / 2; n = gv_norm(n); for (int k = 0; k < 3; k++) { SxQ *q = &s->q[m->t[t][k]]; gsx_plane(q, n, -gv_dot(n, m->p[m->t[t][0]]), a / 3); q->w += a / 3; } }
    for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) {      /* linhas: plano em pe sobre a aresta */
        int u = m->t[t][k], v = m->t[t][(k + 1) % 3]; if (!s->kind[u] && !s->kind[v]) continue;
        gsx_edge(s, u, v, &f, c); if (!f) continue;
        GV3 e = gv_sub(m->p[v], m->p[u]), n = gv_norm(gv_cross(e, geo_tn(m, t))); double w = gv_dot(e, e); gsx_plane(&s->q[u], n, -gv_dot(n, m->p[u]), w); gsx_plane(&s->q[v], n, -gv_dot(n, m->p[u]), w);
    }
}
GEO_API int geo_simplify(GeoMesh *m, const GeoSimplify *o, double *err) {
    if (err) *err = 0;
    if (o->target < 0 || o->max_err < 0) return geo_fail("target and max_err cannot be negative");
    if (m->nt <= o->target || m->nt < 1) return 1;
    int tan = m->tg != NULL; if (tan) geo_drop(m, GEO_TG);
    GeoMesh *orig = err ? geo_copy(m) : NULL; GSx *s = gsx_new(m); gsx_quadrics(s);
    if (o->lock_border) for (int t = 0; t < m->nt; t++) for (int k = 0; k < 3; k++) { int f, c[4]; if (gsx_edge(s, m->t[t][k], m->t[t][(k + 1) % 3], &f, c) == 1) s->kind[m->t[t][k]] = s->kind[m->t[t][(k + 1) % 3]] = 2; }
    for (int v = 0; v < m->nv; v++) gsx_offers(s, v, 0);
    while (s->hn && s->alive > o->target) {
        SxItem x = gsx_pop(s); double d; if (x.eu != s->ver[x.u] || x.ev != s->ver[x.v]) continue;
        if (!gsx_ok(s, x.u, x.v, 0.3, o->max_err > 0 ? o->max_err : -1, o->max_edge, &d)) continue;
        gsx_do(s, x.u, x.v, d); gsx_offers(s, x.v, 1);
    }
    int ok = s->alive <= o->target; gsx_free(s);
    if (tan && m->uv && m->nr) geo_tangents(m);
    if (orig) {                                      /* desvio medido: vertices da original ate a simplificada */
        GeoBvh *b = m->nt ? geo_bvh(m) : NULL; if (b) for (int i = 0; i < orig->nv; i++) *err = fmax(*err, geo_nearest(b, orig->p[i], 0, NULL));
        geo_bvh_free(b); geo_free(orig);
    }
    if (!ok) geo_fail("stopped at %d triangles: going further would exceed the error, flip a face or break a line", m->nt);
    return ok;
}
GEO_API int geo_lods(const GeoMesh *m, const double *ratio, int n, GeoMesh **out, double *err) {
    for (int i = 0; i < n; i++) if (!(ratio[i] > 0 && ratio[i] <= 1) || (i && ratio[i] > ratio[i - 1])) return geo_fail("ratios must go down, between 0 and 1");
    const GeoMesh *src = m; double sum = 0;
    for (int i = 0; i < n; i++) { out[i] = geo_copy(src); GeoSimplify o = {(int)(m->nt * ratio[i] + 0.5), 0, 0}; if (o.target < 4) o.target = 4; double e; geo_simplify(out[i], &o, &e); sum += e; if (err) err[i] = sum; src = out[i]; }
    return 1;
}
/* limpeza depois da booleana: tira os vertices novos que nao mudam nada; nr guarda o plano de origem de cada face */
static void geo_tidy(GeoMesh *m, const uint8_t *lock) {
    double eps = geo_diag(m) * 2e-7; GSx *s = gsx_new(m); for (int v = 0; v < m->nv; v++) if (lock[v]) s->kind[v] = 2;
    for (int v = 0; v < m->nv; v++) gsx_offers(s, v, 0);
    while (s->hn) { SxItem x = gsx_pop(s); double d; if (x.eu != s->ver[x.u] || x.ev != s->ver[x.v] || !gsx_ok(s, x.u, x.v, 0.99, eps, 0, &d)) continue; gsx_do(s, x.u, x.v, d); gsx_offers(s, x.v, 1); }
    gsx_free(s); geo_drop(m, GEO_NR);
}
