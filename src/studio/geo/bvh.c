/* ---------- studio/geo/bvh.c: arvore de caixas (SAH em baldes), raio, ponto mais proximo, numero de voltas, cruzamentos ---------- */
typedef struct { double lo[3], hi[3]; int a, n; GV3 c, d; double r; } BvNode;      /* folha: n>0, triangulos ord[a..a+n); no: filhos a e a+1. c, d, r: dipolo do numero de voltas */
struct GeoBvh { int nn, nt; BvNode *n; int *ord; GV3 (*q)[3]; };
typedef struct { double lo[3], hi[3], c[3]; } BvBox;
static void bv_leaf_info(GeoBvh *b, BvNode *n) {
    double A = 0; GV3 c = gv(0, 0, 0), d = gv(0, 0, 0);
    for (int i = n->a; i < n->a + n->n; i++) { GV3 *q = b->q[b->ord[i]], x = gv_mul(gv_cross(gv_sub(q[1], q[0]), gv_sub(q[2], q[0])), 0.5); double a = gv_len(x); A += a; d = gv_add(d, x); c = gv_mad(c, gv_add(q[0], gv_add(q[1], q[2])), a / 3); }
    n->c = A > 0 ? gv_mul(c, 1 / A) : gv((n->lo[0] + n->hi[0]) / 2, (n->lo[1] + n->hi[1]) / 2, (n->lo[2] + n->hi[2]) / 2); n->d = d;
}
GEO_API GeoBvh *geo_bvh(const GeoMesh *m) {
    if (!m || m->nt < 1) { geo_fail("the mesh has no triangles"); return NULL; }
    GeoBvh *b = GEO_NEW(GeoBvh, 1); int nt = b->nt = m->nt; b->q = (GV3 (*)[3])geo_zalloc(sizeof(GV3) * 3 * (size_t)nt); b->ord = GEO_NEW(int, nt); b->n = GEO_NEW(BvNode, 2 * (size_t)nt); BvBox *x = GEO_NEW(BvBox, nt);
    for (int i = 0; i < nt; i++) {
        b->ord[i] = i;
        for (int k = 0; k < 3; k++) { b->q[i][k] = m->p[m->t[i][k]]; for (int c = 0; c < 3; c++) { double v = gv_get(b->q[i][k], c); if (!k || v < x[i].lo[c]) x[i].lo[c] = v; if (!k || v > x[i].hi[c]) x[i].hi[c] = v; } }
        for (int c = 0; c < 3; c++) x[i].c[c] = (x[i].lo[c] + x[i].hi[c]) / 2;
    }
    b->nn = 1; b->n[0].a = 0; b->n[0].n = nt;
    for (int i = 0; i < b->nn; i++) {                /* os filhos nascem sempre depois do pai */
        BvNode *n = &b->n[i]; double cl[3], ch[3]; int a = n->a, cnt = n->n;
        for (int c = 0; c < 3; c++) { n->lo[c] = cl[c] = 1e300; n->hi[c] = ch[c] = -1e300; }
        for (int j = a; j < a + cnt; j++) { BvBox *t = &x[b->ord[j]]; for (int c = 0; c < 3; c++) { n->lo[c] = fmin(n->lo[c], t->lo[c]); n->hi[c] = fmax(n->hi[c], t->hi[c]); cl[c] = fmin(cl[c], t->c[c]); ch[c] = fmax(ch[c], t->c[c]); } }
        if (cnt <= 4) continue;
        int ax = 0; for (int c = 1; c < 3; c++) if (ch[c] - cl[c] > ch[ax] - cl[ax]) ax = c;
        double w = ch[ax] - cl[ax]; int mid = a;
        if (w > 0) {
            enum { NB = 16 }; int bc[NB] = {0}; double bl[NB][3], bh[NB][3]; for (int k = 0; k < NB; k++) for (int c = 0; c < 3; c++) { bl[k][c] = 1e300; bh[k][c] = -1e300; }
#define BK(t) ((int)fmin(NB - 1, (x[t].c[ax] - cl[ax]) / w * NB))
            for (int j = a; j < a + cnt; j++) { int t = b->ord[j], k = BK(t); bc[k]++; for (int c = 0; c < 3; c++) { bl[k][c] = fmin(bl[k][c], x[t].lo[c]); bh[k][c] = fmax(bh[k][c], x[t].hi[c]); } }
            double cost[NB], best = 1e300; int bs = -1;
            for (int pass = 0; pass < 2; pass++) {
                double l[3] = {1e300, 1e300, 1e300}, h[3] = {-1e300, -1e300, -1e300}; int s = 0;
                for (int q = 0; q < NB - 1; q++) {
                    int k = pass ? NB - 1 - q : q; if (bc[k]) for (int c = 0; c < 3; c++) { l[c] = fmin(l[c], bl[k][c]); h[c] = fmax(h[c], bh[k][c]); }
                    s += bc[k]; double e0 = h[0] - l[0], e1 = h[1] - l[1], e2 = h[2] - l[2], ar = s ? (e0 * e1 + e1 * e2 + e2 * e0) * s : 0;
                    if (!pass) cost[k] = ar; else { cost[k - 1] += ar; if (s && s < cnt && cost[k - 1] < best) { best = cost[k - 1]; bs = k; } }
                }
            }
            if (bs > 0) { int l = a, r = a + cnt - 1; while (l <= r) { if (BK(b->ord[l]) < bs) l++; else { int t = b->ord[l]; b->ord[l] = b->ord[r]; b->ord[r--] = t; } } mid = l; }
#undef BK
        }
        if (mid <= a || mid >= a + cnt) mid = a + cnt / 2;
        int k = b->nn; b->nn += 2; n->a = k; n->n = 0; b->n[k].a = a; b->n[k].n = mid - a; b->n[k + 1].a = mid; b->n[k + 1].n = a + cnt - mid;
    }
    for (int i = b->nn - 1; i >= 0; i--) {
        BvNode *n = &b->n[i];
        if (n->n) bv_leaf_info(b, n);
        else { BvNode *l = &b->n[n->a], *r = l + 1; double wl = gv_len(l->d) + 1e-300, wr = gv_len(r->d) + 1e-300; n->d = gv_add(l->d, r->d); n->c = gv_mul(gv_mad(gv_mul(l->c, wl), r->c, wr), 1 / (wl + wr)); }
        double s = 0; for (int c = 0; c < 3; c++) { double e = fmax(gv_get(n->c, c) - n->lo[c], n->hi[c] - gv_get(n->c, c)); s += e * e; } n->r = sqrt(s);
    }
    free(x); return b;
}
GEO_API void geo_bvh_free(GeoBvh *b) { if (b) { free(b->n); free(b->ord); free(b->q); free(b); } }
static double bv_enter(const BvNode *n, GV3 o, const double inv[3], double tmax) {      /* entrada do raio na caixa, ou -1 */
    double t0 = 0, t1 = tmax;
    for (int c = 0; c < 3; c++) {
        double p = gv_get(o, c); if (inv[c] == 0) { if (p < n->lo[c] || p > n->hi[c]) return -1; continue; }
        double a = (n->lo[c] - p) * inv[c], b = (n->hi[c] - p) * inv[c]; if (a > b) { double x = a; a = b; b = x; }
        if (a > t0) t0 = a;
        if (b < t1) t1 = b;
    }
    return t0 <= t1 * (1 + 1e-14) ? t0 : -1;
}
GEO_API int geo_ray(const GeoBvh *b, GV3 o, GV3 d, double tmax, GeoHit *hit) {
    double inv[3]; for (int c = 0; c < 3; c++) { double v = gv_get(d, c); inv[c] = v != 0 ? 1 / v : 0; }
    if (tmax <= 0) tmax = 1e300;
    int st[128], sp = 0, found = 0; st[sp++] = 0;
    while (sp) {
        const BvNode *n = &b->n[st[--sp]]; if (bv_enter(n, o, inv, tmax) < 0) continue;
        if (n->n) {
            for (int i = n->a; i < n->a + n->n; i++) {
                const GV3 *q = b->q[b->ord[i]]; GV3 e1 = gv_sub(q[1], q[0]), e2 = gv_sub(q[2], q[0]), h = gv_cross(d, e2); double det = gv_dot(e1, h); if (det == 0) continue;
                GV3 s = gv_sub(o, q[0]); double u = gv_dot(s, h) / det; if (u < 0 || u > 1) continue;
                GV3 k = gv_cross(s, e1); double v = gv_dot(d, k) / det; if (v < 0 || u + v > 1) continue;
                double t = gv_dot(e2, k) / det; if (t < 0 || t > tmax || (found && t == tmax)) continue;
                found = 1; tmax = t; if (!hit) return 1;
                hit->t = t; hit->u = u; hit->v = v; hit->tri = b->ord[i]; hit->p = gv_mad(o, d, t);
            }
        } else if (sp < 126) {
            double l = bv_enter(&b->n[n->a], o, inv, tmax), r = bv_enter(&b->n[n->a + 1], o, inv, tmax);
            if (l >= 0 && r >= 0) { int nl = l <= r; st[sp++] = n->a + nl; st[sp++] = n->a + !nl; } else if (l >= 0) st[sp++] = n->a; else if (r >= 0) st[sp++] = n->a + 1;
        }
    }
    return found;
}
static GV3 geo_closest(GV3 p, const GV3 *q, double *u, double *v) {      /* ponto do triangulo mais perto de p */
    GV3 ab = gv_sub(q[1], q[0]), ac = gv_sub(q[2], q[0]), ap = gv_sub(p, q[0]); double d1 = gv_dot(ab, ap), d2 = gv_dot(ac, ap);
    *u = *v = 0; if (d1 <= 0 && d2 <= 0) return q[0];
    GV3 bp = gv_sub(p, q[1]); double d3 = gv_dot(ab, bp), d4 = gv_dot(ac, bp); if (d3 >= 0 && d4 <= d3) { *u = 1; return q[1]; }
    double vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) { *u = d1 - d3 > 0 ? d1 / (d1 - d3) : 0; return gv_mad(q[0], ab, *u); }
    GV3 cp = gv_sub(p, q[2]); double d5 = gv_dot(ab, cp), d6 = gv_dot(ac, cp); if (d6 >= 0 && d5 <= d6) { *v = 1; return q[2]; }
    double vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) { *v = d2 - d6 > 0 ? d2 / (d2 - d6) : 0; return gv_mad(q[0], ac, *v); }
    double va = d3 * d6 - d5 * d4; if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { double s = d4 - d3 + d5 - d6, w = s > 0 ? (d4 - d3) / s : 0; *u = 1 - w; *v = w; return gv_lerp(q[1], q[2], w); }
    double s = va + vb + vc; *u = vb / s; *v = vc / s; return gv_mad(gv_mad(q[0], ab, *u), ac, *v);
}
static double bv_d2(const BvNode *n, GV3 q) { double s = 0; for (int c = 0; c < 3; c++) { double p = gv_get(q, c), e = p < n->lo[c] ? n->lo[c] - p : p > n->hi[c] ? p - n->hi[c] : 0; s += e * e; } return s; }
GEO_API double geo_nearest(const GeoBvh *b, GV3 q, double maxd, GeoHit *hit) {
    double best = maxd > 0 ? maxd * maxd : 1e300; int st[128], sp = 0, found = 0; st[sp++] = 0;
    while (sp) {
        const BvNode *n = &b->n[st[--sp]]; if (bv_d2(n, q) > best) continue;
        if (n->n) for (int i = n->a; i < n->a + n->n; i++) { double u, v; GV3 p = geo_closest(q, b->q[b->ord[i]], &u, &v), e = gv_sub(p, q); double d = gv_dot(e, e); if (d < best || (!found && d <= best)) { best = d; found = 1; if (hit) { hit->t = sqrt(d); hit->u = u; hit->v = v; hit->tri = b->ord[i]; hit->p = p; } } }
        else if (sp < 126) { double l = bv_d2(&b->n[n->a], q), r = bv_d2(&b->n[n->a + 1], q); int nl = l <= r; st[sp++] = n->a + nl; st[sp++] = n->a + !nl; }
    }
    return found ? sqrt(best) : -1;
}
GEO_API int geo_box_query(const GeoBvh *b, GV3 lo, GV3 hi, int *out, int cap) {
    int st[128], sp = 0, c = 0; st[sp++] = 0;
    while (sp) {
        const BvNode *n = &b->n[st[--sp]]; if (n->lo[0] > hi.x || n->hi[0] < lo.x || n->lo[1] > hi.y || n->hi[1] < lo.y || n->lo[2] > hi.z || n->hi[2] < lo.z) continue;
        if (n->n) for (int i = n->a; i < n->a + n->n; i++) {
            const GV3 *q = b->q[b->ord[i]];
            if (fmin(q[0].x, fmin(q[1].x, q[2].x)) > hi.x || fmax(q[0].x, fmax(q[1].x, q[2].x)) < lo.x || fmin(q[0].y, fmin(q[1].y, q[2].y)) > hi.y || fmax(q[0].y, fmax(q[1].y, q[2].y)) < lo.y || fmin(q[0].z, fmin(q[1].z, q[2].z)) > hi.z || fmax(q[0].z, fmax(q[1].z, q[2].z)) < lo.z) continue;
            if (c < cap) out[c] = b->ord[i];
            c++;
        } else if (sp < 126) { st[sp++] = n->a + 1; st[sp++] = n->a; }
    }
    return c;
}
GEO_API double geo_winding(const GeoBvh *b, GV3 q) {      /* angulo solido; longe do no, a aproximacao de dipolo */
    int st[128], sp = 0; double w = 0; st[sp++] = 0;
    while (sp) {
        const BvNode *n = &b->n[st[--sp]]; GV3 e = gv_sub(n->c, q); double d = gv_len(e);
        if (d > 3 * n->r) { w += gv_dot(e, n->d) / (d * d * d); continue; }
        if (n->n) for (int i = n->a; i < n->a + n->n; i++) {
            const GV3 *t = b->q[b->ord[i]]; GV3 x = gv_sub(t[0], q), y = gv_sub(t[1], q), z = gv_sub(t[2], q); double lx = gv_len(x), ly = gv_len(y), lz = gv_len(z);
            double num = gv_dot(x, gv_cross(y, z)), den = lx * ly * lz + gv_dot(x, y) * lz + gv_dot(y, z) * lx + gv_dot(z, x) * ly; if (num != 0) w += 2 * atan2(num, den);
        } else if (sp < 126) { st[sp++] = n->a + 1; st[sp++] = n->a; }
    }
    return w / (4 * GEO_PI);
}
GEO_API double geo_signed_dist(const GeoBvh *b, GV3 q) { double d = geo_nearest(b, q, 0, NULL); return geo_winding(b, q) > 0.5 ? -d : d; }

/* ---- cruzamento de dois triangulos: so conta o que passa de eps, entao vizinhos que se tocam nao contam. 1 = atravessa, 2 = sobrepostos no plano ---- */
static int tt_pierce(GV3 p, GV3 q, double dp, double dq, const GV3 *t, const GV3 in[3], double eps) {
    if (!((dp > eps && dq < -eps) || (dp < -eps && dq > eps))) return 0;
    GV3 x = gv_lerp(p, q, dp / (dp - dq)); for (int k = 0; k < 3; k++) if (gv_dot(gv_sub(x, t[k]), in[k]) <= eps) return 0;
    return 1;
}
static int geo_tt_hit(const GV3 *a, const GV3 *b, double eps) {
    GV3 na = gv_norm(gv_cross(gv_sub(a[1], a[0]), gv_sub(a[2], a[0]))), nb = gv_norm(gv_cross(gv_sub(b[1], b[0]), gv_sub(b[2], b[0]))); if (gv_len(na) < 0.5 || gv_len(nb) < 0.5) return 0;
    {   /* agulha: o erro do plano cresce com comprimento/altura; a margem acompanha para nao acusar o arredondamento */
        double M = 0, e = 0; for (int i = 0; i < 2; i++) { const GV3 *t = i ? b : a; double l = 0; for (int k = 0; k < 3; k++) { M = fmax(M, fmax(fabs(t[k].x), fmax(fabs(t[k].y), fabs(t[k].z)))); l = fmax(l, gv_dist(t[k], t[(k + 1) % 3])); } double h = gv_len(gv_cross(gv_sub(t[1], t[0]), gv_sub(t[2], t[0]))) / l; e = fmax(e, l / h); }
        eps += 1e-15 * M * e;
    }
    double da[3], db[3], ma = 0, mb = 0, la = 1e300, ha = -1e300, lb = 1e300, hb = -1e300;
    for (int k = 0; k < 3; k++) { da[k] = gv_dot(gv_sub(a[k], b[0]), nb); db[k] = gv_dot(gv_sub(b[k], a[0]), na); ma = fmax(ma, fabs(da[k])); mb = fmax(mb, fabs(db[k])); la = fmin(la, da[k]); ha = fmax(ha, da[k]); lb = fmin(lb, db[k]); hb = fmax(hb, db[k]); }
    GV3 ia[3], ib[3]; for (int k = 0; k < 3; k++) { ia[k] = gv_cross(na, gv_norm(gv_sub(a[(k + 1) % 3], a[k]))); ib[k] = gv_cross(nb, gv_norm(gv_sub(b[(k + 1) % 3], b[k]))); }
    if (ma <= eps && mb <= eps) {                    /* no mesmo plano: eixos separadores */
        for (int k = 0; k < 3; k++) { double x = -1e300, y = -1e300; for (int j = 0; j < 3; j++) { x = fmax(x, gv_dot(gv_sub(b[j], a[k]), ia[k])); y = fmax(y, gv_dot(gv_sub(a[j], b[k]), ib[k])); } if (x <= eps || y <= eps) return 0; }
        return 2;
    }
    if (la > -eps || ha < eps || lb > -eps || hb < eps) return 0;
    for (int k = 0; k < 3; k++) { int j = (k + 1) % 3; if (tt_pierce(a[k], a[j], da[k], da[j], b, ib, eps) || tt_pierce(b[k], b[j], db[k], db[j], a, ia, eps)) return 1; }
    return 0;
}
static int geo_hits_eps(const GeoMesh *m, int (*pairs)[2], int cap, double eps) {
    if (!m->nt) return 0;
    GeoBvh *b = geo_bvh(m); int c = 0, qc = 256, *q = GEO_NEW(int, qc);
    for (int i = 0; i < m->nt; i++) {
        const GV3 *t = b->q[i]; GV3 lo = gv(fmin(t[0].x, fmin(t[1].x, t[2].x)), fmin(t[0].y, fmin(t[1].y, t[2].y)), fmin(t[0].z, fmin(t[1].z, t[2].z))), hi = gv(fmax(t[0].x, fmax(t[1].x, t[2].x)), fmax(t[0].y, fmax(t[1].y, t[2].y)), fmax(t[0].z, fmax(t[1].z, t[2].z)));
        int n = geo_box_query(b, lo, hi, q, qc); if (n > qc) { qc = n * 2; q = (int *)geo_realloc(q, sizeof(int) * (size_t)qc); n = geo_box_query(b, lo, hi, q, qc); }
        for (int j = 0; j < n; j++) if (q[j] > i && geo_tt_hit(t, b->q[q[j]], eps)) { if (pairs && c < cap) { pairs[c][0] = i; pairs[c][1] = q[j]; } c++; }
    }
    free(q); geo_bvh_free(b); return c;
}
GEO_API int geo_self_hits(const GeoMesh *m, int (*pairs)[2], int cap) { return geo_hits_eps(m, pairs, cap, geo_diag(m) * 1e-9); }
