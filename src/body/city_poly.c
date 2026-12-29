/* ---------- body/city_poly.c: poligonos no chao ----------
 * Anel de fora com area positiva em (x, z) e furos com area negativa: assim a normal que sai do solido na aresta (dx, dz) e sempre (dz, -dx). */
typedef struct { double x, z; } CiPt;
typedef struct { CiPt *p; int *rs, nr; int64_t id; int t0, nt, rel; double x0, x1, z0, z1, area; } CiPoly;      /* anel k: p[rs[k]] .. p[rs[k + 1] - 1]; o 0 e o de fora */
static double ci_area(const CiPt *p, int n) { double a = 0; for (int i = 0, j = n - 1; i < n; j = i++) a += p[j].x * p[i].z - p[i].x * p[j].z; return a / 2; }
static int ci_in_ring(const CiPt *p, int n, double x, double z) { int c = 0; for (int i = 0, j = n - 1; i < n; j = i++) if ((p[i].z > z) != (p[j].z > z) && x < (p[j].x - p[i].x) * (z - p[i].z) / (p[j].z - p[i].z) + p[i].x) c = !c; return c; }
static double ci_seg2(double x, double z, CiPt a, CiPt b, double *t) {      /* distancia ao quadrado ate o segmento */
    const double dx = b.x - a.x, dz = b.z - a.z, l = dx * dx + dz * dz, k = l > 1e-12 ? wo_clamp(((x - a.x) * dx + (z - a.z) * dz) / l, 0, 1) : 0, ex = a.x + k * dx - x, ez = a.z + k * dz - z; if (t) *t = k; return ex * ex + ez * ez;
}
static int ci_in(const CiPoly *q, double x, double z) { if (x < q->x0 || x > q->x1 || z < q->z0 || z > q->z1) return 0; int c = 0; for (int k = 0; k < q->nr; k++) c ^= ci_in_ring(q->p + q->rs[k], q->rs[k + 1] - q->rs[k], x, z); return c; }
static double ci_sdf(const CiPoly *q, double x, double z) {      /* negativa dentro */
    double d = 1e18; for (int k = 0; k < q->nr; k++) for (int a = q->rs[k], n = q->rs[k + 1], i = a, j = n - 1; i < n; j = i++) d = wo_min(d, ci_seg2(x, z, q->p[j], q->p[i], NULL));
    return ci_in(q, x, z) ? -sqrt(d) : sqrt(d);
}
static int ci_cross(CiPt a, CiPt b, CiPt c, CiPt d, double *t, double *u) {      /* cruzamento de dois segmentos */
    const double rx = b.x - a.x, rz = b.z - a.z, sx = d.x - c.x, sz = d.z - c.z, k = rx * sz - rz * sx; if (fabs(k) < 1e-9) return 0;
    *t = ((c.x - a.x) * sz - (c.z - a.z) * sx) / k; *u = ((c.x - a.x) * rz - (c.z - a.z) * rx) / k; return *t >= 0 && *t <= 1 && *u >= 0 && *u <= 1;
}
/* tira pontos repetidos e os que quase nao mudam a linha */
static int ci_clean(CiPt *p, int n) {
    for (int again = 1; again && n > 3;) {
        again = 0;
        for (int i = 0; i < n && n > 3; i++) { const CiPt a = p[(i + n - 1) % n], b = p[(i + 1) % n]; double t; if (hypot(p[i].x - b.x, p[i].z - b.z) < 0.05 || (ci_seg2(p[i].x, p[i].z, a, b, &t) < 0.0009 && t > 0 && t < 1)) { memmove(p + i, p + i + 1, (size_t)(n - i - 1) * sizeof *p); n--; i--; again = 1; } }
    }
    return n;
}
/* rings: varios aneis soltos -> poligonos, cada furo no menor anel de fora que o contem */
typedef struct { CiPt *p; int n, hole, used; double a; } CiRing;
static void ci_poly_add(CiPoly **out, int *no, CiRing *r, int nr, int64_t id, int rel, int t0, int nt) {
    for (int i = 0; i < nr; i++) { r[i].n = ci_clean(r[i].p, r[i].n); r[i].a = ci_area(r[i].p, r[i].n); if (r[i].n < 3 || fabs(r[i].a) < 0.5) r[i].used = 1; }
    for (int i = 0; i < nr; i++) {
        if (r[i].used || r[i].hole) continue;
        int take[256], nk = 1, np = r[i].n; take[0] = i;
        for (int k = 0; k < nr && nk < 256; k++) if (r[k].hole && !r[k].used && ci_in_ring(r[i].p, r[i].n, r[k].p[0].x, r[k].p[0].z) && fabs(r[k].a) < fabs(r[i].a)) { r[k].used = 1; take[nk++] = k; np += r[k].n; }
        CiPoly q = {.id = id, .t0 = t0, .nt = nt, .rel = rel, .nr = nk, .x0 = 1e18, .x1 = -1e18, .z0 = 1e18, .z1 = -1e18}; q.p = wo_alloc((size_t)np * sizeof *q.p); q.rs = wo_alloc((size_t)(nk + 1) * sizeof *q.rs); int n = 0;
        for (int k = 0; k < nk; k++) { const CiRing *s = &r[take[k]]; const int flip = (s->a > 0) != (k == 0); q.rs[k] = n; for (int j = 0; j < s->n; j++) q.p[n++] = s->p[flip ? s->n - 1 - j : j]; q.area += k ? -fabs(s->a) : fabs(s->a); }
        q.rs[nk] = n; for (int j = 0; j < r[i].n; j++) { q.x0 = wo_min(q.x0, q.p[j].x); q.x1 = wo_max(q.x1, q.p[j].x); q.z0 = wo_min(q.z0, q.p[j].z); q.z1 = wo_max(q.z1, q.p[j].z); }
        *WO_PUSH(*out, *no) = q;
    }
}
/* triangulos de um poligono com furos (corte de orelhas; cada furo entra por uma ponte). ix: 3 indices de q->p por triangulo; devolve quantos */
static int ci_triangulate(const CiPt *P, const int *rs, int nr, int **out) {
    const int N = rs[nr]; int *v = wo_alloc((size_t)(N + 2 * nr + 2) * sizeof *v), n = rs[1] - rs[0], *ix = wo_alloc((size_t)(N + 2 * nr) * 3 * sizeof *ix), nt = 0; for (int i = 0; i < n; i++) v[i] = rs[0] + i;
#define PX(i) P[v[i]]
#define CR(a, b, c) (((b).x - (a).x) * ((c).z - (a).z) - ((b).z - (a).z) * ((c).x - (a).x))
    char *done = wo_alloc((size_t)nr + 1);
    for (int h = 1; h < nr; h++) {      /* o furo mais a direita primeiro, ligado ao vertice visivel mais perto */
        int hb = -1, hv = 0; double mx = -1e18; for (int k = 1; k < nr; k++) if (!done[k]) for (int i = rs[k]; i < rs[k + 1]; i++) if (P[i].x > mx) { mx = P[i].x; hb = k; hv = i; }
        done[hb] = 1; int best = -1; double bd = 1e18;
        for (int i = 0; i < n; i++) {
            const double d = hypot(PX(i).x - P[hv].x, PX(i).z - P[hv].z); if (d >= bd) continue;
            int bad = 0; double t, u;
            for (int k = 0; k < nr && !bad; k++) for (int a = rs[k], e = rs[k + 1], b = a, c = e - 1; b < e; c = b++) { if (b == v[i] || c == v[i] || b == hv || c == hv) continue; if (ci_cross(PX(i), P[hv], P[b], P[c], &t, &u)) { bad = 1; break; } }
            if (!bad) { const CiPt a = PX((i + n - 1) % n), b = PX(i), c = PX((i + 1) % n); const int in = CR(a, b, c) >= 0 ? CR(a, b, P[hv]) > 0 && CR(b, c, P[hv]) > 0 : CR(a, b, P[hv]) > 0 || CR(b, c, P[hv]) > 0; bad = !in; }
            if (!bad) { bd = d; best = i; }
        }
        if (best < 0) continue;
        const int m = rs[hb + 1] - rs[hb], bv = v[best]; memmove(v + best + m + 3, v + best + 1, (size_t)(n - best - 1) * sizeof *v);
        for (int i = 0; i <= m; i++) v[best + 1 + i] = rs[hb] + (hv - rs[hb] + i) % m;
        v[best + m + 2] = bv; n += m + 2;
    }
    int guard = 0;
    while (n > 3 && guard < 2 * n) {
        int cut = 0;
        for (int i = 0; i < n && !cut; i++) {
            const int ia = (i + n - 1) % n, ic = (i + 1) % n; const CiPt a = PX(ia), b = PX(i), c = PX(ic); const double k = CR(a, b, c); if (k <= 1e-9 && guard < n) continue;
            int bad = 0; for (int j = 0; j < n && !bad; j++) { if (j == ia || j == i || j == ic) continue; const CiPt p = PX(j); if ((p.x == a.x && p.z == a.z) || (p.x == b.x && p.z == b.z) || (p.x == c.x && p.z == c.z)) continue; bad = CR(a, b, p) >= 0 && CR(b, c, p) >= 0 && CR(c, a, p) >= 0; }
            if (bad && guard < n) continue;
            if (k > 1e-9) { ix[nt * 3] = v[ia]; ix[nt * 3 + 1] = v[i]; ix[nt++ * 3 + 2] = v[ic]; }
            memmove(v + i, v + i + 1, (size_t)(n - i - 1) * sizeof *v); n--; cut = 1;
        }
        guard = cut ? 0 : n + 1;      /* sem orelha limpa (poligono que se cruza): aceita a primeira */
    }
    if (n == 3 && CR(PX(0), PX(1), PX(2)) > 1e-9) { ix[nt * 3] = v[0]; ix[nt * 3 + 1] = v[1]; ix[nt++ * 3 + 2] = v[2]; }
#undef PX
#undef CR
    wo_free(v); wo_free(done); *out = ix; return nt;
}
/* menor retangulo em volta: centro, giro do lado comprido e meias medidas (hu ao longo, hv atraves) */
typedef struct { double x, z, ux, uz, hu, hv; } CiBox;
static CiBox ci_mbr(const CiPt *p, int n) {
    CiBox b = {0}; double best = 1e18;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        double ux = p[i].x - p[j].x, uz = p[i].z - p[j].z; const double l = hypot(ux, uz); if (l < 0.3) continue;
        ux /= l; uz /= l; double a0 = 1e18, a1 = -1e18, b0 = 1e18, b1 = -1e18; for (int k = 0; k < n; k++) { const double a = p[k].x * ux + p[k].z * uz, c = -p[k].x * uz + p[k].z * ux; a0 = wo_min(a0, a); a1 = wo_max(a1, a); b0 = wo_min(b0, c); b1 = wo_max(b1, c); }
        const double s = (a1 - a0) * (b1 - b0); if (s > best - 1e-6) continue;
        best = s; const double ca = (a0 + a1) / 2, cb = (b0 + b1) / 2; b = (CiBox){ca * ux - cb * uz, ca * uz + cb * ux, ux, uz, (a1 - a0) / 2, (b1 - b0) / 2};
    }
    if (b.hv > b.hu) { const double t = b.hu; b.hu = b.hv; b.hv = t; const double x = b.ux; b.ux = -b.uz; b.uz = x; }
    return b;
}
/* contorno de cantos retos -> retangulos que se cruzam e o cobrem (um L vira dois); 0 se ele nao e assim. No referencial da caixa: u0 u1 v0 v1 */
static int ci_rects(const CiPt *p, int n, const CiBox *b, double out[][4], int cap) {
    if (n > 20) return 0;
    double u[20], v[20], us[21], vs[21]; int nu = 0, nv = 0;
    for (int i = 0; i < n; i++) { u[i] = (p[i].x - b->x) * b->ux + (p[i].z - b->z) * b->uz; v[i] = -(p[i].x - b->x) * b->uz + (p[i].z - b->z) * b->ux; }
    for (int i = 0, j = n - 1; i < n; j = i++) { const double du = fabs(u[i] - u[j]), dv = fabs(v[i] - v[j]), l = hypot(du, dv); if (l > 0.6 && wo_min(du, dv) > 0.09 * l + 0.05) return 0; }
    for (int i = 0; i < n; i++) { int a = 0, c = 0; for (int k = 0; k < nu; k++) a |= fabs(us[k] - u[i]) < 0.45; if (!a) us[nu++] = u[i]; for (int k = 0; k < nv; k++) c |= fabs(vs[k] - v[i]) < 0.45; if (!c) vs[nv++] = v[i]; }
    for (int q = 0; q < 2; q++) { double *s = q ? vs : us; const int m = q ? nv : nu; for (int i = 1; i < m; i++) for (int j = i; j && s[j] < s[j - 1]; j--) { const double t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; } }
    if (nu < 2 || nv < 2) return 0;
    char in[20][20], cov[20][20]; int left = 0, no = 0; memset(cov, 0, sizeof cov); CiPt q[20]; for (int i = 0; i < n; i++) q[i] = (CiPt){u[i], v[i]};
    for (int i = 0; i + 1 < nu; i++) for (int j = 0; j + 1 < nv; j++) left += in[i][j] = (char)ci_in_ring(q, n, (us[i] + us[i + 1]) / 2, (vs[j] + vs[j + 1]) / 2);
    while (left > 0) {
        double best = -1; int B[4] = {0};
        for (int i0 = 0; i0 + 1 < nu; i0++) for (int j0 = 0; j0 + 1 < nv; j0++) for (int i1 = i0; i1 + 1 < nu; i1++) for (int j1 = j0; j1 + 1 < nv; j1++) {
            int all = 1, fresh = 0; for (int i = i0; i <= i1 && all; i++) for (int j = j0; j <= j1 && all; j++) { all = in[i][j]; fresh += !cov[i][j]; }
            const double s = (us[i1 + 1] - us[i0]) * (vs[j1 + 1] - vs[j0]); if (all && fresh && s > best) { best = s; B[0] = i0; B[1] = i1; B[2] = j0; B[3] = j1; }
        }
        if (best < 0 || no == cap) return 0;
        for (int i = B[0]; i <= B[1]; i++) for (int j = B[2]; j <= B[3]; j++) if (!cov[i][j]) { cov[i][j] = 1; left--; }
        out[no][0] = us[B[0]]; out[no][1] = us[B[1] + 1]; out[no][2] = vs[B[2]]; out[no++][3] = vs[B[3] + 1];
    }
    return no;
}
/* via do mapa -> linha em metros */
static CiPt *ci_line(const CiWay *w, int *n) { CiPt *p = wo_alloc((size_t)(w->nr + 1) * sizeof *p); *n = 0; for (int i = 0; i < w->nr; i++) { const CiNode *d = &g_cm.nd[g_cm.ref[w->r0 + i]]; ci_to_m(d->lat, d->lon, &p[*n].x, &p[*n].z); (*n)++; } return p; }
static int ci_closed(const CiWay *w) { return w->nr > 3 && g_cm.ref[w->r0] == g_cm.ref[w->r0 + w->nr - 1]; }
/* multipoligono: emenda as vias soltas pelas pontas. Anel que o recorte partiu e fechado em linha reta */
static int g_ci_cut;
static void ci_relation(CiPoly **out, int *no, const CiRel *R) {
    CiRing *r = NULL; int nr = 0, *w = wo_alloc((size_t)(R->nm + 1) * sizeof *w), *hole = wo_alloc((size_t)(R->nm + 1) * sizeof *hole), nw = 0;
    for (int i = 0; i < R->nm; i++) { const CiMem *m = &g_cm.mb[R->m0 + i]; if (m->type != 1) continue; const int k = ci_hash_get(g_cm.wh, g_cm.nwh, m->ref, 1); if (k >= 0 && g_cm.wy[k].nr > 1) { hole[nw] = m->inner; w[nw++] = k; } }
    for (int i = 0; i < nw; i++) {
        if (w[i] < 0) continue;
        int64_t *c = NULL; int nc = 0; const CiWay *a = &g_cm.wy[w[i]]; for (int k = 0; k < a->nr; k++) *WO_PUSH(c, nc) = g_cm.ref[a->r0 + k];
        w[i] = -1; const int in = hole[i];
        for (int more = 1, side = 0; more && c[0] != c[nc - 1];) {
            more = 0;
            for (int k = 0; k < nw && !more; k++) { if (w[k] < 0) continue; const CiWay *b = &g_cm.wy[w[k]]; const int64_t s = g_cm.ref[b->r0], e = g_cm.ref[b->r0 + b->nr - 1]; if (s != c[nc - 1] && e != c[nc - 1]) continue; const int rev = s != c[nc - 1]; for (int j = 1; j < b->nr; j++) *WO_PUSH(c, nc) = g_cm.ref[b->r0 + (rev ? b->nr - 1 - j : j)]; w[k] = -1; more = 1; }
            if (!more && !side) { side = more = 1; for (int j = 0; j < nc / 2; j++) { const int64_t t = c[j]; c[j] = c[nc - 1 - j]; c[nc - 1 - j] = t; } }      /* agora pela outra ponta */
        }
        if (c[0] != c[nc - 1]) g_ci_cut++; else nc--;
        if (nc < 3) { wo_free(c); continue; }
        CiRing q = {wo_alloc((size_t)nc * sizeof(CiPt)), nc, in, 0, 0}; for (int k = 0; k < nc; k++) ci_to_m(g_cm.nd[c[k]].lat, g_cm.nd[c[k]].lon, &q.p[k].x, &q.p[k].z);
        *WO_PUSH(r, nr) = q; wo_free(c);
    }
    ci_poly_add(out, no, r, nr, R->id, 1, R->t0, R->nt); for (int i = 0; i < nr; i++) wo_free(r[i].p);
    wo_free(r); wo_free(w); wo_free(hole);
}
