/* ---------- studio/geo/repair.c: conserto de malha ---------- */
/* divide a meia-aresta h e a oposta no ponto p; mantem opp */
static int geo_split_he(GeoMesh *m, int **opp, int h, GV3 p, double f) {
    int o = (*opp)[h], n = m->nv, c0 = m->ct; int src[2] = {m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3]}; double w[2] = {1 - f, f}; geo_vert(m, p); if (m->col || m->jn) geo_mix_vattr(m, n, m, src, w, 2);
    int hs[2] = {h, o}, nt[2] = {-1, -1};
    for (int s = 0; s < 2; s++) if (hs[s] >= 0) {
        int t = hs[s] / 3, k = hs[s] % 3, k1 = (k + 1) % 3, k2 = (k + 2) % 3, b = m->t[t][k1], c = m->t[t][k2], x = geo_tri(m, n, b, c, m->mat[t]); m->grp[x] = m->grp[t]; nt[s] = x; double g = s ? 1 - f : f;
#define MIX(a, d) if (m->a) { memcpy(m->a[3 * x + 1], m->a[3 * t + k1], sizeof m->a[0]); memcpy(m->a[3 * x + 2], m->a[3 * t + k2], sizeof m->a[0]); for (int i = 0; i < d; i++) m->a[3 * x][i] = m->a[3 * t + k1][i] = (float)(m->a[3 * t + k][i] * (1 - g) + m->a[3 * t + k1][i] * g); }
        MIX(uv, 2) MIX(nr, 3) MIX(tg, 4)
#undef MIX
        m->t[t][k1] = n;
        if (m->ct != c0 || !s) { *opp = (int *)geo_realloc(*opp, sizeof(int) * 3 * (size_t)m->ct); c0 = m->ct; }
        int *q = *opp, e = q[3 * t + k1]; q[3 * x + 1] = e; if (e >= 0) q[e] = 3 * x + 1; q[3 * t + k1] = 3 * x + 2; q[3 * x + 2] = 3 * t + k1;
    }
    int *q = *opp; if (o >= 0) { q[h] = 3 * nt[1]; q[3 * nt[1]] = h; q[3 * nt[0]] = o; q[o] = 3 * nt[0]; } else { q[3 * nt[0]] = o; }
    return n;
}
/* cada classe de cantos ligados por opp ganha o seu vertice; aresta ainda repetida ganha um ponto no meio. Devolve os vertices presos */
static uint8_t *geo_split_pairs(GeoMesh *m, int **oppp, int nlock) {
    int n = 3 * m->nt, *opp = *oppp, *u = GEO_NEW(int, n), *vt = GEO_NEW(int, n), nv0 = m->nv; for (int h = 0; h < n; h++) u[h] = h;
    for (int h = 0; h < n; h++) if (opp[h] >= 0) { int o = opp[h]; uf_join(u, h, o / 3 * 3 + (o + 1) % 3); uf_join(u, h / 3 * 3 + (h + 1) % 3, o); }
    int *own = GEO_NEW(int, nv0); memset(own, 0xff, sizeof(int) * (size_t)nv0); GeoInts from = {0};
    for (int h = 0; h < n; h++) {
        int r = uf_find(u, h), v = m->t[h / 3][h % 3];
        if (r == h) { if (own[v] < 0) { own[v] = h; vt[h] = v; } else { int x = geo_vert(m, m->p[v]); geo_cp_vattr(m, x, m, v); vt[h] = x; gi_push(&from, v); } }
        else vt[h] = vt[r];                          /* a raiz e sempre o menor indice: ja passou */
    }
    for (int h = 0; h < n; h++) m->t[h / 3][h % 3] = vt[h];
    int nv1 = m->nv; free(own); free(u); free(vt); GeoMap g; gm_init(&g, (size_t)n / 2 + 1);
    for (int h = 0; h < n; h++) {
        int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3], nw, o = (*oppp)[h]; if (o >= 0 && o < h) continue;
        int *s = gm_put(&g, geo_ekey(a, b), &nw); if (nw) *s = h; else if (*s != h) geo_split_he(m, oppp, h, gv_lerp(m->p[a], m->p[b], .5), .5);
    }
    gm_free(&g); uint8_t *lock = GEO_NEW(uint8_t, m->nv + 1); for (int v = 0; v < nv1; v++) lock[v] = v < nv0 ? v < nlock : from.v[v - nv0] < nlock;
    for (int i = 0; i < from.n; i++) lock[from.v[i]] = lock[nv0 + i] = 1;      /* copias da mesma posicao andariam separadas e se cruzariam */
    free(from.v); return lock;
}
typedef struct { double a; int h, d; } RpFan;
static int rp_cmp(const void *a, const void *b) { const RpFan *x = (const RpFan *)a, *y = (const RpFan *)b; return x->a != y->a ? (x->a < y->a ? -1 : 1) : x->h - y->h; }
GEO_API int geo_split_nonmanifold(GeoMesh *m) {
    int n = 3 * m->nt, *opp = GEO_NEW(int, n), *next = GEO_NEW(int, n), nv = m->nv; GeoMap g; gm_init(&g, (size_t)n / 2 + 1); RpFan *f = NULL; int fc = 0;
    for (int h = 0; h < n; h++) { int nw, *s = gm_put(&g, geo_ekey(m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3]), &nw); next[h] = *s; *s = h; opp[h] = -1; }
    for (int h0 = 0; h0 < n; h0++) {
        int u = m->t[h0 / 3][h0 % 3], v = m->t[h0 / 3][(h0 + 1) % 3], first = gm_get(&g, geo_ekey(u, v)), k = 0; if (first != h0) continue;      /* uma vez por aresta */
        for (int h = first; h >= 0; h = next[h]) k++;
        if (k > fc) { fc = k * 2; f = (RpFan *)geo_realloc(f, sizeof *f * (size_t)fc); }
        if (u > v) { int x = u; u = v; v = x; }
        GV3 d = gv_norm(gv_sub(m->p[v], m->p[u])), ex = gv_perp(d), ey = gv_cross(d, ex); k = 0;
        for (int h = first; h >= 0; h = next[h]) { GV3 q = gv_sub(m->p[m->t[h / 3][(h + 2) % 3]], m->p[u]); f[k].h = h; f[k].d = m->t[h / 3][h % 3] == u ? 1 : -1; f[k++].a = atan2(gv_dot(q, ey), gv_dot(q, ex)); }
        if (k == 2) { if (f[0].d != f[1].d) { opp[f[0].h] = f[1].h; opp[f[1].h] = f[0].h; } continue; }
        qsort(f, (size_t)k, sizeof *f, rp_cmp);
        for (int i = 0; i < k && k > 2; i++) { int j = (i + 1) % k; if (f[i].d < 0 && f[j].d > 0) { opp[f[i].h] = f[j].h; opp[f[j].h] = f[i].h; } }      /* entre as duas ha solido */
    }
    free(f); free(next); gm_free(&g); free(geo_split_pairs(m, &opp, 0)); free(opp); return m->nv - nv;
}
GEO_API int geo_orient(GeoMesh *m) {
    int n = 3 * m->nt, turned = 0, *next = GEO_NEW(int, n), *comp = GEO_NEW(int, m->nt); GeoMap g; gm_init(&g, (size_t)n / 2 + 1); uint8_t *fl = GEO_NEW(uint8_t, m->nt); GeoInts q = {0};
    for (int h = 0; h < n; h++) { int nw, *s = gm_put(&g, geo_ekey(m->t[h / 3][h % 3], m->t[h / 3][(h + 1) % 3]), &nw); next[h] = *s; *s = h; }
    memset(comp, 0xff, sizeof(int) * (size_t)m->nt); int nc = 0;
    for (int t0 = 0; t0 < m->nt; t0++) if (comp[t0] < 0) {
        comp[t0] = nc; q.n = 0; gi_push(&q, t0);
        for (int i = 0; i < q.n; i++) { int t = q.v[i]; for (int k = 0; k < 3; k++) {
            int a = m->t[t][k], b = m->t[t][(k + 1) % 3], c = 0, o = -1; for (int h = gm_get(&g, geo_ekey(a, b)); h >= 0; h = next[h]) { c++; if (h / 3 != t) o = h; }
            if (c != 2 || o < 0 || comp[o / 3] >= 0) continue;
            comp[o / 3] = nc; fl[o / 3] = (uint8_t)(fl[t] ^ (m->t[o / 3][o % 3] == a)); gi_push(&q, o / 3); } }
        int nf = 0; for (int i = 0; i < q.n; i++) nf += fl[q.v[i]];
        if (nf * 2 > q.n) for (int i = 0; i < q.n; i++) fl[q.v[i]] ^= 1;      /* a maioria manda */
        nc++;
    }
    int *r = GEO_NEW(int, m->nt); for (int t = 0; t < m->nt; t++) { r[t] = 0; if (fl[t]) { int x = m->t[t][1]; m->t[t][1] = m->t[t][2]; m->t[t][2] = x; r[t] = 1; } }
    /* para fora: a peca do avesso que nao esta dentro de outra vira */
    double *vol = GEO_NEW(double, nc); int *rep = GEO_NEW(int, nc); uint8_t *turn = GEO_NEW(uint8_t, nc); GV3 lo, hi; geo_bounds(m, &lo, &hi); GV3 cen = gv_lerp(lo, hi, .5);
    for (int t = m->nt - 1; t >= 0; t--) { vol[comp[t]] += gv_dot(gv_sub(m->p[m->t[t][0]], cen), geo_tn(m, t)) / 6; rep[comp[t]] = t; }
    int anyneg = 0; for (int c = 0; c < nc; c++) if (vol[c] < 0) anyneg = 1;
    if (anyneg) {
        GeoMesh pos; memset(&pos, 0, sizeof pos); pos = *m; pos.t = (int (*)[3])geo_zalloc(12 * (size_t)m->nt);      /* todas para fora, para medir quem esta dentro de quem */
        for (int t = 0; t < m->nt; t++) { int s = vol[comp[t]] < 0; pos.t[t][0] = m->t[t][0]; pos.t[t][1] = m->t[t][s ? 2 : 1]; pos.t[t][2] = m->t[t][s ? 1 : 2]; }
        GeoBvh *b = geo_bvh(&pos);
        const double tiny = geo_diag(m) * 1e-6; for (int c = 0; c < nc; c++) if (vol[c] < 0) { GV3 x = gv_norm(geo_tn(&pos, rep[c])), p = m->p[m->t[rep[c]][0]]; p = gv_mul(gv_add(p, gv_add(m->p[m->t[rep[c]][1]], m->p[m->t[rep[c]][2]])), 1.0 / 3); double w = geo_winding(b, gv_mad(p, x, tiny)); if (((int)floor(fabs(w) + .5) & 1) == 0) turn[c] = 1; }
        geo_bvh_free(b); free(pos.t);
    }
    for (int t = 0; t < m->nt; t++) if (turn[comp[t]]) { int x = m->t[t][1]; m->t[t][1] = m->t[t][2]; m->t[t][2] = x; r[t] ^= 1; }
    for (int t = 0; t < m->nt; t++) if (r[t]) { turned++; for (int i = 0; i < 4; i++) { float x; if (m->uv && i < 2) { x = m->uv[3 * t + 1][i]; m->uv[3 * t + 1][i] = m->uv[3 * t + 2][i]; m->uv[3 * t + 2][i] = x; } } }
    if (turned) geo_drop(m, GEO_NR | GEO_TG);
    free(r); free(vol); free(rep); free(turn); free(next); free(comp); free(fl); free(q.v); gm_free(&g); return turned;
}
static __attribute__((unused)) int geo_fill_loops(GeoMesh *m, int maxe, double maxlen) {      /* maxlen: contorno em metros; 0 = sem teto */
    int *opp = geo_opposites(m), n = 3 * m->nt, *out = GEO_NEW(int, m->nv), done = 0, nv = m->nv; memset(out, 0xff, sizeof(int) * (size_t)m->nv); GeoInts r = {0}; uint8_t *amb = GEO_NEW(uint8_t, m->nv);
    for (int h = 0; h < n; h++) if (opp[h] == -1) { int a = m->t[h / 3][h % 3]; if (out[a] >= 0) amb[a] = 1; out[a] = h; }
    for (int v = 0; v < nv; v++) {
        if (out[v] < 0) continue;
        r.n = 0; int x = v, mat = m->mat[out[v] / 3], ok = 0; while (out[x] >= 0 && !amb[x] && r.n <= n) { int h = out[x]; gi_push(&r, x); out[x] = -1; x = m->t[h / 3][(h + 1) % 3]; if (x == v) { ok = 1; break; } }
        if (!ok || r.n < 3 || (maxe > 0 && r.n > maxe)) continue;
        if (maxlen > 0) { double l = 0; for (int i = 0; i < r.n; i++) l += gv_dist(m->p[r.v[i]], m->p[r.v[(i + 1) % r.n]]); if (l > maxlen) continue; }
        int t = m->nt; geo_cap(m, r.v, r.n, 1); for (; t < m->nt; t++) m->mat[t] = mat;
        done++;
    }
    free(opp); free(out); free(amb); free(r.v); return done;
}
GEO_API int geo_fill_holes(GeoMesh *m, int maxe) { return geo_fill_loops(m, maxe, 0); }
typedef struct { int h, v; double t; } RpT;
static int rpt_cmp(const void *a, const void *b) { const RpT *x = (const RpT *)a, *y = (const RpT *)b; return x->h != y->h ? x->h - y->h : x->t != y->t ? (x->t < y->t ? -1 : 1) : x->v - y->v; }
static int geo_fix_tjunctions(GeoMesh *m, double eps) {      /* vertice de borda no meio de uma aresta de borda: a aresta passa por ele */
    int total = 0;
    for (int pass = 0; pass < 30; pass++) {
        int *opp = geo_opposites(m), nb = 0; GeoInts bh = {0}; for (int h = 0; h < 3 * m->nt; h++) if (opp[h] == -1) { gi_push(&bh, h); nb++; }
        free(opp); if (!nb) { free(bh.v); break; }
        GeoMesh s; memset(&s, 0, sizeof s); s.nt = nb; s.nv = m->nv; s.p = m->p; s.t = (int (*)[3])geo_zalloc(12 * (size_t)nb); uint8_t *bv = GEO_NEW(uint8_t, m->nv);
        for (int i = 0; i < nb; i++) { int h = bh.v[i]; s.t[i][0] = m->t[h / 3][h % 3]; s.t[i][1] = s.t[i][2] = m->t[h / 3][(h + 1) % 3]; bv[s.t[i][0]] = bv[s.t[i][1]] = 1; }
        GeoBvh *b = geo_bvh(&s); RpT *c = NULL; int nc = 0, cc = 0, hit[64];
        for (int v = 0; v < m->nv; v++) if (bv[v]) {
            GV3 p = m->p[v], e = gv(eps, eps, eps); int n = geo_box_query(b, gv_sub(p, e), gv_add(p, e), hit, 64); if (n > 64) n = 64;
            for (int i = 0; i < n; i++) { int h = bh.v[hit[i]], a = m->t[h / 3][h % 3], z = m->t[h / 3][(h + 1) % 3]; if (a == v || z == v || m->t[h / 3][(h + 2) % 3] == v) continue;
                GV3 d = gv_sub(m->p[z], m->p[a]); double t = gv_dot(gv_sub(p, m->p[a]), d) / gv_dot(d, d); if (t <= 0 || t >= 1 || gv_dist(gv_mad(m->p[a], d, t), p) > eps) continue;
                if (nc == cc) { cc = cc ? cc * 2 : 64; c = (RpT *)geo_realloc(c, sizeof(RpT) * (size_t)cc); } c[nc].h = h; c[nc].v = v; c[nc++].t = t; }
        }
        geo_bvh_free(b); free(s.t); free(bv); free(bh.v); if (nc) qsort(c, (size_t)nc, sizeof *c, rpt_cmp);
        int did = 0; for (int i = 0; i < nc;) {      /* uma aresta por triangulo a cada passada */
            int j = i, t = c[i].h / 3, k = c[i].h % 3; while (j < nc && c[j].h / 3 == t) j++;
            int cur = t, kk = k; for (int q = i; q < j && c[q].h == c[i].h; q++) {
                int z = m->t[cur][(kk + 1) % 3], w = m->t[cur][(kk + 2) % 3], v = c[q].v; if (v == m->t[cur][kk] || v == z) continue;
                GV3 a0 = m->p[m->t[cur][kk]]; double f = gv_dist(a0, m->p[v]) / fmax(1e-300, gv_dist(a0, m->p[z])); f = geo_clamp(f, 0, 1);
                int x = geo_tri(m, v, z, w, m->mat[cur]); m->grp[x] = m->grp[cur];
#define MIX(a, d) if (m->a) { memcpy(m->a[3 * x + 1], m->a[3 * cur + (kk + 1) % 3], sizeof m->a[0]); memcpy(m->a[3 * x + 2], m->a[3 * cur + (kk + 2) % 3], sizeof m->a[0]); for (int g = 0; g < d; g++) m->a[3 * x][g] = m->a[3 * cur + (kk + 1) % 3][g] = (float)(m->a[3 * cur + kk][g] * (1 - f) + m->a[3 * cur + (kk + 1) % 3][g] * f); }
                MIX(uv, 2) MIX(nr, 3) MIX(tg, 4)
#undef MIX
                m->t[cur][(kk + 1) % 3] = v; cur = x; kk = 0; did++;
            }
            i = j;
        }
        free(c); total += did; if (!did) break;
    }
    return total;
}
static int geo_drop_bad(GeoMesh *m, int *deg, int *dup) {
    uint8_t *k = GEO_NEW(uint8_t, m->nt + 1); int nd = 0, nu = 0; GeoMap g; gm_init(&g, (size_t)m->nt + 1); int *next = GEO_NEW(int, m->nt + 1);
    for (int t = 0; t < m->nt; t++) {
        int *v = m->t[t]; k[t] = 1; if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) { k[t] = 0; nd++; continue; }
        int a = v[0], b = v[1], c = v[2], x; if (a > b) { x = a; a = b; b = x; } if (b > c) { x = b; b = c; c = x; } if (a > b) { x = a; a = b; b = x; }
        int nw, *s = gm_put(&g, geo_cell(a, b, c), &nw); for (int j = *s; j >= 0 && k[t]; j = next[j]) { int *w = m->t[j], in = 0; for (int i = 0; i < 3; i++) in += w[i] == a || w[i] == b || w[i] == c; if (in == 3) { k[t] = 0; nu++; } }
        if (k[t]) { next[t] = *s; *s = t; }
    }
    geo_keep(m, k); free(k); free(next); gm_free(&g); if (deg) *deg += nd; if (dup) *dup += nu; return nd + nu;
}
GEO_API int geo_repair(GeoMesh **mp, double eps, int voxel, GeoFix *r) {
    GeoFix z; if (!r) r = &z; memset(r, 0, sizeof *r); GeoMesh *m = *mp; double d;
    uint8_t *k = GEO_NEW(uint8_t, m->nt + 1); for (int t = 0; t < m->nt; t++) { k[t] = 1; for (int i = 0; i < 3; i++) { int v = m->t[t][i]; if (v < 0 || v >= m->nv || !geo_finite(m->p[v].x) || !geo_finite(m->p[v].y) || !geo_finite(m->p[v].z)) k[t] = 0; } }
    r->degenerate += geo_keep(m, k); free(k); geo_compact(m); if (!m->nt) { r->after = geo_check(m, 0); return geo_fail("the mesh has no valid triangle"); }
    d = geo_diag(m); if (eps <= 0) eps = d * 1e-6;
    r->welded += geo_weld(m, 0); GeoCheck c = geo_check(m, 0); if (c.open_edges) r->welded += geo_weld(m, eps);
    geo_drop_bad(m, &r->degenerate, &r->duplicate); r->tjunctions += geo_fix_tjunctions(m, eps);
    if (r->tjunctions) geo_drop_bad(m, &r->degenerate, &r->duplicate);
    r->flipped += geo_orient(m); r->split += geo_split_nonmanifold(m); r->flipped += geo_orient(m); r->holes += geo_fill_holes(m, 0);
    r->split += geo_split_nonmanifold(m); c = geo_check(m, 1);
    if (c.closed && c.self_hits) { GeoMesh *u = geo_union_self(m); if (u && u->nt) { r->resolved = c.self_hits; geo_free(m); m = u; c = geo_check(m, 1); } else geo_free(u); }
    if (!c.closed && voxel) { GeoMesh *u = geo_voxel(m, d / 128, 0); if (u && u->nt) { geo_free(m); m = u; r->revoxel = 1; c = geo_check(m, 1); } else geo_free(u); }
    *mp = m; r->after = c; r->islands = c.components;
    return c.closed ? 1 : geo_fail("still open after repair: %d open edges, %d edges with more than two faces", c.open_edges, c.nonmanifold_edges);
}
