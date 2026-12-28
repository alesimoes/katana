/* ---------- studio/geo/subdiv.c: divisao no meio, Loop, Catmull-Clark ---------- */
static float geo_mid(float a, float b) { return (float)(((double)a + b) / 2); }
static double geo_dihedral(const GeoMesh *m, int a, int b) { GV3 x = gv_norm(geo_tn(m, a)), y = gv_norm(geo_tn(m, b)); return acos(geo_clamp(gv_dot(x, y), -1, 1)) * 180 / GEO_PI; }
/* divide cada triangulo em 4; crs = meias-arestas de vinco (entra e sai) */
static GeoMesh *sd_step(const GeoMesh *m, int smooth, uint8_t **crs) {
    int n = 3 * m->nt, *opp = geo_opposites(m), *ev = GEO_NEW(int, n); GeoMesh *r = geo_new(); GeoMap g; gm_init(&g, (size_t)n / 2 + 1);
    geo_reserve(r, m->nv + n / 2 + 1, m->nt * 4); geo_attr(r, geo_flags(m) & ~(GEO_NR | GEO_TG));
    uint8_t *c = *crs, *cn = GEO_NEW(uint8_t, 12 * (size_t)m->nt);
    for (int i = 0; i < m->nv; i++) geo_cp_vattr(r, geo_vert(r, m->p[i]), m, i);
    for (int h = 0; h < n; h++) {
        int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3], nw, *s = gm_put(&g, geo_ekey(a, b), &nw); if (!nw) { ev[h] = *s; continue; }
        int src[2] = {a, b}; double w[2] = {.5, .5}; GV3 p = gv_lerp(m->p[a], m->p[b], .5);
        if (smooth && opp[h] >= 0 && !c[h]) { int o = opp[h]; p = gv_add(gv_mul(gv_add(m->p[a], m->p[b]), .375), gv_mul(gv_add(m->p[m->t[h / 3][(h + 2) % 3]], m->p[m->t[o / 3][(o % 3 + 2) % 3]]), .125)); }
        ev[h] = *s = geo_vert(r, p); if (r->col || r->jn) geo_mix_vattr(r, ev[h], m, src, w, 2);
    }
    if (smooth) {
        GV3 *sum = GEO_NEW(GV3, m->nv), *cs = GEO_NEW(GV3, m->nv); int *val = GEO_NEW(int, m->nv), *cv = GEO_NEW(int, m->nv);
        for (int h = 0; h < n; h++) {
            int a = m->t[h / 3][h % 3], b = m->t[h / 3][(h + 1) % 3]; if (opp[h] >= 0 && opp[h] < h) continue;
            int cr = c[h] || opp[h] < 0; sum[a] = gv_add(sum[a], m->p[b]); sum[b] = gv_add(sum[b], m->p[a]); val[a]++; val[b]++;
            if (cr) { cs[a] = gv_add(cs[a], m->p[b]); cs[b] = gv_add(cs[b], m->p[a]); cv[a]++; cv[b]++; }
        }
        for (int i = 0; i < m->nv; i++) if (val[i]) {
            if (cv[i] == 2) r->p[i] = gv_add(gv_mul(m->p[i], .75), gv_mul(cs[i], .125));
            else if (cv[i] < 2) { double k = val[i], q = .375 + cos(2 * GEO_PI / k) / 4, b = (.625 - q * q) / k; r->p[i] = gv_add(gv_mul(m->p[i], 1 - k * b), gv_mul(sum[i], b)); }
        }
        free(sum); free(cs); free(val); free(cv);
    }
    for (int t = 0; t < m->nt; t++) {
        const int *v = m->t[t]; int e0 = ev[3 * t], e1 = ev[3 * t + 1], e2 = ev[3 * t + 2], q[4][3] = {{v[0], e0, e2}, {e0, v[1], e1}, {e2, e1, v[2]}, {e0, e1, e2}};
        for (int i = 0; i < 4; i++) { int x = geo_tri(r, q[i][0], q[i][1], q[i][2], m->mat[t]); r->grp[x] = m->grp[t]; }
        if (r->uv) { const float (*u)[2] = (const float (*)[2])(m->uv + 3 * (size_t)t); float p[6][2]; for (int k = 0; k < 2; k++) { for (int j = 0; j < 3; j++) { p[j][k] = u[j][k]; p[3 + j][k] = geo_mid(u[j][k], u[(j + 1) % 3][k]); } }
            static const int8_t Q[4][3] = {{0, 3, 5}, {3, 1, 4}, {5, 4, 2}, {3, 4, 5}}; for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) memcpy(r->uv[3 * (r->nt - 4 + i) + j], p[Q[i][j]], 8); }
        int b = 12 * t; cn[b] = c[3 * t]; cn[b + 2] = c[3 * t + 2]; cn[b + 3] = c[3 * t]; cn[b + 4] = c[3 * t + 1]; cn[b + 7] = c[3 * t + 1]; cn[b + 8] = c[3 * t + 2];
    }
    free(ev); free(opp); gm_free(&g); free(c); *crs = cn; return r;
}
GEO_API GeoMesh *geo_subdivide(const GeoMesh *m, int lv, int smooth, double deg) {
    if (lv < 0 || lv > 10 || m->nt * pow(4, lv) > GEO_MAXT) { geo_fail("%d levels would pass %d triangles", lv, GEO_MAXT); return NULL; }
    uint8_t *c = GEO_NEW(uint8_t, 3 * (size_t)m->nt + 1); if (smooth && deg > 0) { int *o = geo_opposites(m); for (int h = 0; h < 3 * m->nt; h++) c[h] = o[h] >= 0 && geo_dihedral(m, h / 3, o[h] / 3) > deg; free(o); }
    GeoMesh *r = geo_copy(m); geo_drop(r, GEO_NR | GEO_TG); for (int i = 0; i < lv; i++) { GeoMesh *n = sd_step(r, smooth, &c); geo_free(r); r = n; }
    free(c); return r;
}
/* ---- faces de n lados ---- */
GEO_API void geo_poly_free(GeoPoly *p) { if (p) { free(p->p); free(p->off); free(p->idx); free(p->mat); free(p); } }
static GeoPoly *gp_new(int nv, int nf, int ni) { GeoPoly *p = GEO_NEW(GeoPoly, 1); p->nv = nv; p->nf = nf; p->p = GEO_NEW(GV3, nv); p->off = GEO_NEW(int, nf + 1); p->idx = GEO_NEW(int, ni); p->mat = GEO_NEW(int, nf); return p; }
typedef struct { double c; int h; } GqPair;
static int gq_cmp(const void *a, const void *b) { const GqPair *x = (const GqPair *)a, *y = (const GqPair *)b; return x->c != y->c ? (x->c < y->c ? -1 : 1) : x->h - y->h; }
GEO_API GeoPoly *geo_quads(const GeoMesh *m, double deg) {
    int *o = geo_opposites(m), np = 0, *with = GEO_NEW(int, m->nt); GqPair *q = GEO_NEW(GqPair, 3 * (size_t)m->nt / 2 + 1); memset(with, 0xff, sizeof(int) * (size_t)m->nt);
    for (int h = 0; h < 3 * m->nt; h++) if (o[h] > h && m->mat[h / 3] == m->mat[o[h] / 3] && geo_dihedral(m, h / 3, o[h] / 3) <= deg) {
        GV3 p[4] = {m->p[m->t[h / 3][(h + 1) % 3]], m->p[m->t[h / 3][(h + 2) % 3]], m->p[m->t[h / 3][h % 3]], m->p[m->t[o[h] / 3][(o[h] + 2) % 3]]}; double w = 0; GV3 n = geo_tn(m, h / 3); int ok = 1;
        for (int k = 0; k < 4; k++) { GV3 a = gv_norm(gv_sub(p[(k + 3) % 4], p[k])), b = gv_norm(gv_sub(p[(k + 1) % 4], p[k])); w = fmax(w, fabs(gv_dot(a, b))); if (gv_dot(gv_cross(b, a), n) <= 0) ok = 0; }
        if (ok) { q[np].c = floor(w * 1e6); q[np++].h = h; }
    }
    qsort(q, (size_t)np, sizeof *q, gq_cmp); int nq = 0; for (int i = 0; i < np; i++) { int a = q[i].h / 3, b = o[q[i].h] / 3; if (with[a] < 0 && with[b] < 0) { with[a] = q[i].h; with[b] = -2; nq++; } }
    GeoPoly *r = gp_new(m->nv, m->nt - nq, 3 * m->nt - 2 * nq); memcpy(r->p, m->p, sizeof(GV3) * (size_t)m->nv); int f = 0, c = 0;
    for (int t = 0; t < m->nt; t++) if (with[t] != -2) { r->off[f] = c; r->mat[f++] = m->mat[t]; for (int k = 0; k < 3; k++) { r->idx[c++] = m->t[t][k]; if (with[t] == 3 * t + k) { int x = o[with[t]]; r->idx[c++] = m->t[x / 3][(x + 2) % 3]; } } }
    r->off[f] = c; free(o); free(with); free(q); return r;
}
GEO_API GeoMesh *geo_from_poly(const GeoPoly *p) {
    GeoMesh *m = geo_new(); for (int i = 0; i < p->nv; i++) geo_vert(m, p->p[i]);
    for (int f = 0; f < p->nf; f++) {
        int *v = p->idx + p->off[f], n = p->off[f + 1] - p->off[f];
        if (n == 3) geo_tri(m, v[0], v[1], v[2], p->mat[f]); else if (n == 4) { if (gv_dist(p->p[v[0]], p->p[v[2]]) <= gv_dist(p->p[v[1]], p->p[v[3]]) * (1 + 1e-9)) geo_quad(m, v[0], v[1], v[2], v[3], p->mat[f]); else geo_quad(m, v[1], v[2], v[3], v[0], p->mat[f]); }
        else { int a = m->nt; geo_cap(m, v, n, 0); for (; a < m->nt; a++) m->mat[a] = p->mat[f]; }
    }
    return m;
}
GEO_API GeoPoly *geo_catmull(const GeoPoly *in, int lv, double deg) {
    if (lv < 0 || lv > 9 || in->off[in->nf] * pow(4, lv) > GEO_MAXT) { geo_fail("%d levels would pass %d faces", lv, GEO_MAXT); return NULL; }
    GeoPoly *p = gp_new(in->nv, in->nf, in->off[in->nf]); memcpy(p->p, in->p, sizeof(GV3) * (size_t)in->nv); memcpy(p->off, in->off, sizeof(int) * (size_t)(in->nf + 1)); memcpy(p->idx, in->idx, sizeof(int) * (size_t)in->off[in->nf]); memcpy(p->mat, in->mat, sizeof(int) * (size_t)in->nf);
    GeoMap cr; gm_init(&cr, 64); int first = 1;      /* vincos: valor 1 */
    for (int l = 0; l < lv; l++) {
        int ni = p->off[p->nf], ne = 0, *eid = GEO_NEW(int, ni); GeoMap em; gm_init(&em, (size_t)ni); GV3 *fp = GEO_NEW(GV3, p->nf), *fn = GEO_NEW(GV3, p->nf); typedef struct { int a, b, n, f0, cr; GV3 s; } E; E *e = GEO_NEW(E, ni);
        for (int f = 0; f < p->nf; f++) { int b = p->off[f], n = p->off[f + 1] - b; for (int k = 0; k < n; k++) { fp[f] = gv_mad(fp[f], p->p[p->idx[b + k]], 1.0 / n); fn[f] = gv_add(fn[f], gv_cross(p->p[p->idx[b + k]], p->p[p->idx[b + (k + 1) % n]])); } fn[f] = gv_norm(fn[f]); }
        for (int f = 0; f < p->nf; f++) { int b = p->off[f], n = p->off[f + 1] - b; for (int k = 0; k < n; k++) {
            int a = p->idx[b + k], c = p->idx[b + (k + 1) % n], nw, *s = gm_put(&em, geo_ekey(a, c), &nw); if (nw) { *s = ne; e[ne].a = a; e[ne].b = c; e[ne].f0 = f; ne++; }
            E *x = &e[*s]; eid[b + k] = *s; x->n++; x->s = gv_add(x->s, fp[f]); if (first && deg > 0 && x->n == 2 && acos(geo_clamp(gv_dot(fn[f], fn[x->f0]), -1, 1)) * 180 / GEO_PI > deg) x->cr = 1; } }
        for (int i = 0; i < ne; i++) if (e[i].n != 2 || gm_get(&cr, geo_ekey(e[i].a, e[i].b)) == 1) e[i].cr = 1;
        GeoPoly *r = gp_new(p->nv + ne + p->nf, ni, 4 * ni); GV3 *R = GEO_NEW(GV3, p->nv), *F = GEO_NEW(GV3, p->nv), *C = GEO_NEW(GV3, p->nv); int *N = GEO_NEW(int, p->nv), *NF = GEO_NEW(int, p->nv), *NC = GEO_NEW(int, p->nv); GeoMap c2; gm_init(&c2, 64);
        for (int i = 0; i < ne; i++) {
            GV3 mid = gv_lerp(p->p[e[i].a], p->p[e[i].b], .5); r->p[p->nv + i] = e[i].cr ? mid : gv_mul(gv_add(gv_mul(mid, 2), e[i].s), .25); int v[2] = {e[i].a, e[i].b};
            for (int k = 0; k < 2; k++) { R[v[k]] = gv_add(R[v[k]], mid); N[v[k]]++; if (e[i].cr) { int nw; C[v[k]] = gv_add(C[v[k]], p->p[v[!k]]); NC[v[k]]++; *gm_put(&c2, geo_ekey(v[k], p->nv + i), &nw) = 1; } }
        }
        for (int f = 0; f < p->nf; f++) { r->p[p->nv + ne + f] = fp[f]; for (int k = p->off[f]; k < p->off[f + 1]; k++) { F[p->idx[k]] = gv_add(F[p->idx[k]], fp[f]); NF[p->idx[k]]++; } }
        for (int i = 0; i < p->nv; i++) {
            GV3 q = p->p[i]; double n = N[i];
            if (!N[i] || NC[i] > 2) r->p[i] = q; else if (NC[i] == 2) r->p[i] = gv_add(gv_mul(q, .75), gv_mul(C[i], .125));
            else r->p[i] = gv_mul(gv_add(gv_add(gv_mul(F[i], 1.0 / NF[i]), gv_mul(R[i], 2 / n)), gv_mul(q, n - 3)), 1 / n);
        }
        int q = 0; for (int f = 0; f < p->nf; f++) { int b = p->off[f], n = p->off[f + 1] - b; for (int k = 0; k < n; k++) { int *x = r->idx + 4 * q; r->off[q] = 4 * q; r->mat[q++] = p->mat[f]; x[0] = p->idx[b + k]; x[1] = p->nv + eid[b + k]; x[2] = p->nv + ne + f; x[3] = p->nv + eid[b + (k + n - 1) % n]; } }
        r->off[q] = 4 * q; free(R); free(F); free(C); free(N); free(NF); free(NC); free(eid); free(fp); free(fn); free(e); gm_free(&em); gm_free(&cr); cr = c2; first = 0; geo_poly_free(p); p = r;
    }
    gm_free(&cr); return p;
}
