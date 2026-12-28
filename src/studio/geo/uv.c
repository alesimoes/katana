/* ---------- studio/geo/uv.c: recortes, planificacao (LSCM), empacotamento ---------- */
typedef struct { double w, h; int c; } UvRect;
static int uv_flat(const GeoMesh *m, const int *f, int nf, int *lv, GeoInts *src) {      /* vertices locais: cantos ligados por arestas internas do recorte */
    int n = 0; GeoMap e; gm_init(&e, (size_t)nf * 2); int *u = GEO_NEW(int, 3 * nf);
    for (int i = 0; i < 3 * nf; i++) u[i] = i;
    for (int i = 0; i < nf; i++) for (int k = 0; k < 3; k++) { int a = m->t[f[i]][k], b = m->t[f[i]][(k + 1) % 3], nw; *gm_put(&e, geo_dkey(a, b), &nw) = 3 * i + k; }
    for (int i = 0; i < nf; i++) for (int k = 0; k < 3; k++) { int o = gm_get(&e, geo_dkey(m->t[f[i]][(k + 1) % 3], m->t[f[i]][k])); if (o >= 0) { uf_join(u, 3 * i + k, o / 3 * 3 + (o + 1) % 3); uf_join(u, 3 * i + (k + 1) % 3, o); } }
    src->n = 0; for (int i = 0; i < 3 * nf; i++) { int r = uf_find(u, i); if (r == i) { lv[i] = n++; gi_push(src, m->t[f[i / 3]][i % 3]); } else lv[i] = lv[r]; }
    free(u); gm_free(&e); return n;
}
/* mapa conforme por minimos quadrados: dois pontos presos, gradiente conjugado a partir da projecao */
static void uv_lscm(const GeoMesh *m, const int *f, int nf, const int *lv, int n, GV2 *x) {
    int a = 0, b = 0; for (int i = 0; i < n; i++) { if (x[i].x < x[a].x) a = i; if (x[i].x > x[b].x) b = i; } if (a == b) return;
    double (*g)[3][2] = (double (*)[3][2])geo_zalloc(sizeof(double[3][2]) * (size_t)nf), *D = GEO_NEW(double, 2 * n), *r = GEO_NEW(double, 2 * n), *z = GEO_NEW(double, 2 * n), *p = GEO_NEW(double, 2 * n), *q = GEO_NEW(double, 2 * n), *X = (double *)x;
    for (int i = 0; i < nf; i++) {                   /* cada triangulo no seu plano: coeficientes complexos */
        const int *v = m->t[f[i]]; GV3 e1 = gv_sub(m->p[v[1]], m->p[v[0]]), e2 = gv_sub(m->p[v[2]], m->p[v[0]]), nn = gv_cross(e1, e2); double A = gv_len(nn), l = gv_len(e1); if (A <= 1e-300 || l <= 0) continue;
        double x2 = gv_dot(e2, e1) / l, y2 = A / l, s = 1 / sqrt(A), P[3][2] = {{0, 0}, {l, 0}, {x2, y2}};
        for (int k = 0; k < 3; k++) { const double *c = P[(k + 1) % 3], *d = P[(k + 2) % 3]; g[i][k][0] = (d[0] - c[0]) * s; g[i][k][1] = (d[1] - c[1]) * s; for (int j = 0; j < 2; j++) D[2 * lv[3 * i + k] + j] += g[i][k][0] * g[i][k][0] + g[i][k][1] * g[i][k][1]; }
    }
#define MUL(in, out) { memset(out, 0, sizeof(double) * 2 * (size_t)n); for (int i = 0; i < nf; i++) { double re = 0, im = 0; for (int k = 0; k < 3; k++) { int j = 2 * lv[3 * i + k]; re += g[i][k][0] * in[j] - g[i][k][1] * in[j + 1]; im += g[i][k][0] * in[j + 1] + g[i][k][1] * in[j]; } \
        for (int k = 0; k < 3; k++) { int j = 2 * lv[3 * i + k]; out[j] += g[i][k][0] * re + g[i][k][1] * im; out[j + 1] += g[i][k][0] * im - g[i][k][1] * re; } } out[2 * a] = out[2 * a + 1] = out[2 * b] = out[2 * b + 1] = 0; }
    MUL(X, r) double rz = 0, r0; for (int i = 0; i < 2 * n; i++) { r[i] = -r[i]; z[i] = D[i] > 0 ? r[i] / D[i] : 0; p[i] = z[i]; rz += r[i] * z[i]; }
    r0 = rz; int it = 10 * n + 100 < 6000 ? 10 * n + 100 : 6000;
    for (int k = 0; k < it && rz > 1e-18 * r0 && rz > 1e-280; k++) {
        MUL(p, q) double pq = 0; for (int i = 0; i < 2 * n; i++) pq += p[i] * q[i]; if (pq <= 0) break;
        double al = rz / pq, nz = 0; for (int i = 0; i < 2 * n; i++) { X[i] += al * p[i]; r[i] -= al * q[i]; z[i] = D[i] > 0 ? r[i] / D[i] : 0; nz += r[i] * z[i]; }
        for (int i = 0; i < 2 * n; i++) p[i] = z[i] + nz / rz * p[i];
        rz = nz;
    }
#undef MUL
    free(g); free(D); free(r); free(z); free(p); free(q);
}
static int uv_valid(const int *lv, int nf, const GV2 *x, int n) {      /* nenhum triangulo virado, nenhuma sobreposicao */
    GeoMesh s; memset(&s, 0, sizeof s); s.nt = nf; s.nv = n; s.p = GEO_NEW(GV3, n); *(const void **)&s.t = lv; for (int i = 0; i < n; i++) s.p[i] = gv(x[i].x, x[i].y, 0);
    int ok = 1; double A = 0; for (int i = 0; i < nf; i++) A += fabs(geo_tn(&s, i).z); for (int i = 0; i < nf && ok; i++) if (geo_tn(&s, i).z <= 1e-7 * A / nf) ok = 0;
    if (ok) ok = geo_hits_eps(&s, NULL, 0, geo_diag(&s) * 1e-6) == 0;
    free(s.p); return ok;
}
static GV3 uv_axis(const GeoMesh *m, const int *f, int nf) { GV3 n = gv(0, 0, 0); for (int i = 0; i < nf; i++) n = gv_add(n, geo_tn(m, f[i])); return gv_norm(n); }
static void uv_grow(const GeoMesh *m, const int *opp, const GV3 *fn, int *ch, int *nch, double cosa) {
    SxItem x; GSx h; memset(&h, 0, sizeof h); int n = m->nt; GqPair *ord = GEO_NEW(GqPair, n); for (int i = 0; i < n; i++) { ord[i].c = -gv_len(geo_tn(m, i)); ord[i].h = i; } qsort(ord, (size_t)n, sizeof *ord, gq_cmp);
    for (int i = 0; i < n; i++) {
        int s = ord[i].h; if (ch[s] >= 0) continue;
        int c = (*nch)++; GV3 ax = gv(0, 0, 0); h.hn = 0; x.c = 0; x.u = s; x.v = 0; gsx_push(&h, x);
        while (h.hn) {
            x = gsx_pop(&h); int t = x.u; if (ch[t] >= 0) continue;
            GV3 an = gv_norm(ax); if (t != s && gv_dot(an, fn[t]) < cosa) continue;
            ch[t] = c; ax = gv_add(ax, geo_tn(m, t)); an = gv_norm(ax);
            for (int k = 0; k < 3; k++) { int o = opp[3 * t + k]; if (o < 0 || ch[o / 3] >= 0 || m->mat[o / 3] != m->mat[t]) continue; double d = gv_dot(an, fn[o / 3]); if (d < cosa) continue; x.c = floor((1 - d) * 1e6); x.u = o / 3; x.v = 0; gsx_push(&h, x); }
        }
    }
    free(h.h); free(ord);
}
static void uv_merge(const GeoMesh *m, const int *opp, const GV3 *fn, int *ch, int nch, double cosa) {      /* junta recortes vizinhos que cabem no mesmo cone */
    for (int pass = 0; pass < 8; pass++) {
        GV3 *ax = GEO_NEW(GV3, nch); int did = 0, np = 0; GeoMap g; gm_init(&g, 256); GqPair *q = NULL; int qc = 0; uint8_t *busy = GEO_NEW(uint8_t, nch); int *head = GEO_NEW(int, nch), *nx = GEO_NEW(int, m->nt); memset(head, 0xff, sizeof(int) * (size_t)nch); uint64_t *key = NULL;
        for (int t = m->nt - 1; t >= 0; t--) { ax[ch[t]] = gv_add(ax[ch[t]], geo_tn(m, t)); nx[t] = head[ch[t]]; head[ch[t]] = t; }
        for (int h = 0; h < 3 * m->nt; h++) if (opp[h] > h && ch[h / 3] != ch[opp[h] / 3] && m->mat[h / 3] == m->mat[opp[h] / 3]) { int nw, *s = gm_put(&g, geo_ekey(ch[h / 3], ch[opp[h] / 3]), &nw); if (nw) { if (np == qc) { qc = qc ? qc * 2 : 64; q = (GqPair *)geo_realloc(q, sizeof *q * (size_t)qc); key = (uint64_t *)geo_realloc(key, 8 * (size_t)qc); } *s = np; q[np].c = 0; q[np].h = np; key[np++] = geo_ekey(ch[h / 3], ch[opp[h] / 3]); } q[*s].c -= gv_dist(m->p[m->t[h / 3][h % 3]], m->p[m->t[h / 3][(h + 1) % 3]]); }
        if (np) qsort(q, (size_t)np, sizeof *q, gq_cmp);
        for (int i = 0; i < np; i++) {
            int a = (int)(key[q[i].h] >> 32), b = (int)(uint32_t)key[q[i].h]; if (busy[a] || busy[b]) continue;
            GV3 n = gv_norm(gv_add(ax[a], ax[b])); int ok = 1; for (int s = 0; s < 2 && ok; s++) for (int t = head[s ? b : a]; t >= 0; t = nx[t]) if (gv_dot(fn[t], n) < cosa) { ok = 0; break; }
            if (!ok) continue;
            for (int t = head[b]; t >= 0; t = nx[t]) ch[t] = a;
            busy[a] = busy[b] = 1; did++;
        }
        free(ax); free(q); free(key); free(busy); free(head); free(nx); gm_free(&g); if (!did) break;
    }
}
/* planifica um recorte; se dobrar ou se sobrepuser, divide em dois e tenta de novo */
static void uv_chart(GeoMesh *m, const int *opp, int *f, int nf, int *own, GeoInts *starts, GeoInts *faces, int depth) {
    int *lv = GEO_NEW(int, 3 * nf), n; GeoInts src = {0}; n = uv_flat(m, f, nf, lv, &src); GV2 *x = GEO_NEW(GV2, n), *y = GEO_NEW(GV2, n);
    GV3 ax = uv_axis(m, f, nf), ex = gv_perp(ax), ey = gv_cross(ax, ex); int ok = gv_len(ax) > .5, flat = ok; for (int i = 0; i < nf && flat; i++) { GV3 k = gv_norm(geo_tn(m, f[i])); if (gv_dot(k, ax) < 1 - 1e-9) flat = 0; }
    if (!ok) { ex = gv(1, 0, 0); ey = gv(0, 0, 1); }
    for (int i = 0; i < n; i++) { GV3 p = m->p[src.v[i]]; x[i].x = y[i].x = gv_dot(p, ex); x[i].y = y[i].y = gv_dot(p, ey); }
    if (!flat && ok) { uv_lscm(m, f, nf, lv, n, y); ok = uv_valid(lv, nf, y, n); if (!ok) { memcpy(y, x, sizeof(GV2) * (size_t)n); ok = uv_valid(lv, nf, y, n); } } else if (ok) ok = uv_valid(lv, nf, y, n);
    if (ok || nf == 1) {
        if (nf == 1) { const int *v = m->t[f[0]]; GV3 e1 = gv_sub(m->p[v[1]], m->p[v[0]]), e2 = gv_sub(m->p[v[2]], m->p[v[0]]); double l = fmax(gv_len(e1), 1e-12), a = gv_len(gv_cross(e1, e2)); y[lv[0]].x = y[lv[0]].y = 0; y[lv[1]].x = l; y[lv[1]].y = 0; y[lv[2]].x = gv_dot(e2, e1) / l; y[lv[2]].y = fmax(a / l, l * 1e-6); }
        gi_push(starts, faces->n); for (int i = 0; i < nf; i++) { gi_push(faces, f[i]); for (int k = 0; k < 3; k++) { m->uv[3 * f[i] + k][0] = (float)y[lv[3 * i + k]].x; m->uv[3 * f[i] + k][1] = (float)y[lv[3 * i + k]].y; } }
        /* precisao de float: guarda relativo ao primeiro canto */
        double ox = y[lv[0]].x, oy = y[lv[0]].y; for (int i = 0; i < nf; i++) for (int k = 0; k < 3; k++) { m->uv[3 * f[i] + k][0] = (float)(y[lv[3 * i + k]].x - ox); m->uv[3 * f[i] + k][1] = (float)(y[lv[3 * i + k]].y - oy); }
        free(lv); free(src.v); free(x); free(y); return;
    }
    free(lv); free(src.v); free(x); free(y);
    /* duas sementes afastadas, crescimento em largura ao mesmo tempo */
    int tag = -2 - depth * 4, a = f[0], b = f[0]; GeoInts q = {0}; for (int i = 0; i < nf; i++) own[f[i]] = tag;
    for (int r = 0; r < 2; r++) { q.n = 0; gi_push(&q, b); int mk = tag - 1 - r, prev = r ? tag - 1 : tag; own[b] = mk; a = b; for (int i = 0; i < q.n; i++) for (int k = 0; k < 3; k++) { int o = opp[3 * q.v[i] + k]; if (o >= 0 && own[o / 3] == prev) { own[o / 3] = mk; gi_push(&q, o / 3); } } b = q.v[q.n - 1]; }
    int reach = tag - 2; q.n = 0; if (a == b) { for (int i = 0; i < nf; i++) if (own[f[i]] != reach) { b = f[i]; break; } if (a == b) b = f[nf - 1] == a ? f[0] : f[nf - 1]; }
    int *side = GEO_NEW(int, nf); GeoMap at; gm_init(&at, (size_t)nf); int nw; for (int i = 0; i < nf; i++) { *gm_put(&at, (uint64_t)f[i], &nw) = i; side[i] = -1; }
    side[gm_get(&at, (uint64_t)a)] = 0; side[gm_get(&at, (uint64_t)b)] = 1; gi_push(&q, a); gi_push(&q, b);
    for (int i = 0; i < q.n; i++) for (int k = 0; k < 3; k++) { int o = opp[3 * q.v[i] + k], j = o >= 0 ? gm_get(&at, (uint64_t)(o / 3)) : -1; if (j >= 0 && side[j] < 0) { side[j] = side[gm_get(&at, (uint64_t)q.v[i])]; gi_push(&q, o / 3); } }
    int *g = GEO_NEW(int, nf), c = 0, na; for (int i = 0; i < nf; i++) if (side[i] == 0) g[c++] = f[i];
    na = c; for (int i = 0; i < nf; i++) if (side[i] != 0) g[c++] = f[i];
    free(side); free(q.v); gm_free(&at);
    uv_chart(m, opp, g, na, own, starts, faces, depth + 1); uv_chart(m, opp, g + na, nf - na, own, starts, faces, depth + 1); free(g);
}
/* linha do horizonte: cada retangulo vai para o lugar mais baixo; devolve 0 se nao couber */
typedef struct { double x, y, w; } UvSky;
static int uv_pack(const UvRect *r, int n, double s, double mg, double size, GV2 *at, uint8_t *rot) {
    UvSky *k = GEO_NEW(UvSky, 2 * n + 4); int nk = 1, ok = 1; k[0].x = 0; k[0].y = 0; k[0].w = size;
    for (int i = 0; i < n && ok; i++) {
        double by = 1e300, bx = 0, bw = 0, bh = 0; int br = 0;
        for (int q = 0; q < 2; q++) {
            double w = ceil((q ? r[i].h : r[i].w) * s + mg), h = ceil((q ? r[i].w : r[i].h) * s + mg);
            for (int a = 0; a < nk; a++) { if (k[a].x + w > size) break; double y = 0, left = w; for (int b = a; b < nk && left > 0; b++) { y = fmax(y, k[b].y); left -= k[b].w; } if (y + h > size) continue; if (y + h < by) { by = y + h; bx = k[a].x; bw = w; bh = h; br = q; } }
        }
        if (by > size) { ok = 0; break; }
        at[r[i].c].x = bx; at[r[i].c].y = by - bh; rot[r[i].c] = (uint8_t)br;
        int a = 0; while (k[a].x < bx) a++;
        int b = a; double e = bx + bw; while (b < nk && k[b].x + k[b].w <= e) b++;
        if (b < nk && k[b].x < e) { k[b].w -= e - k[b].x; k[b].x = e; }
        memmove(k + a + 1, k + b, sizeof *k * (size_t)(nk - b)); nk += 1 - (b - a); k[a].x = bx; k[a].y = by; k[a].w = bw;
        for (int c = 0; c + 1 < nk;) if (k[c].y == k[c + 1].y) { k[c].w += k[c + 1].w; memmove(k + c + 1, k + c + 2, sizeof *k * (size_t)(nk - c - 2)); nk--; } else c++;
    }
    free(k); return ok;
}
static int uv_rcmp(const void *a, const void *b) { const UvRect *x = (const UvRect *)a, *y = (const UvRect *)b; double p = fmax(x->w, x->h), q = fmax(y->w, y->h); return p != q ? (p > q ? -1 : 1) : x->c - y->c; }
GEO_API int geo_unwrap(GeoMesh *m, const GeoUnwrap *opt, GeoUvInfo *info) {
    GeoUnwrap o; if (opt) o = *opt; else memset(&o, 0, sizeof o);
    if (o.angle_deg <= 0) o.angle_deg = 60;
    if (o.angle_deg > 85) o.angle_deg = 85;
    if (o.tex <= 0) o.tex = 1024;
    if (o.margin <= 0) o.margin = 4;
    if (!m->nt) return geo_fail("the mesh has no triangles");
    geo_attr(m, GEO_UV); geo_drop(m, GEO_TG); int *opp = geo_opposites(m), *ch = GEO_NEW(int, m->nt), nch = 0; GV3 *fn = GEO_NEW(GV3, m->nt); double cosa = cos(o.angle_deg * GEO_PI / 180);
    for (int t = 0; t < m->nt; t++) { fn[t] = gv_norm(geo_tn(m, t)); ch[t] = -1; }
    uv_grow(m, opp, fn, ch, &nch, cosa); uv_merge(m, opp, fn, ch, nch, cosa);
    int *cnt = GEO_NEW(int, nch + 1), *lst = GEO_NEW(int, m->nt), *own = GEO_NEW(int, m->nt); for (int t = 0; t < m->nt; t++) cnt[ch[t] + 1]++;
    for (int i = 0; i < nch; i++) cnt[i + 1] += cnt[i];
    int *pos = GEO_NEW(int, nch); for (int t = 0; t < m->nt; t++) lst[cnt[ch[t]] + pos[ch[t]]++] = t;
    GeoInts st = {0}, fc = {0}; for (int i = 0; i < nch; i++) if (cnt[i + 1] > cnt[i]) uv_chart(m, opp, lst + cnt[i], cnt[i + 1] - cnt[i], own, &st, &fc, 0);
    int n = st.n; gi_push(&st, fc.n); UvRect *r = GEO_NEW(UvRect, n); GV2 *at = GEO_NEW(GV2, n), *mn = GEO_NEW(GV2, n), *best = GEO_NEW(GV2, n); uint8_t *rot = GEO_NEW(uint8_t, n), *brot = GEO_NEW(uint8_t, n); double A = 0;
    for (int c = 0; c < n; c++) {                    /* mesma densidade de textura em todos; gira para a menor caixa */
        double a3 = 0, a2 = 0; for (int i = st.v[c]; i < st.v[c + 1]; i++) { int t = fc.v[i]; float (*u)[2] = m->uv + 3 * (size_t)t; a3 += gv_len(geo_tn(m, t)); a2 += fabs(((double)u[1][0] - u[0][0]) * ((double)u[2][1] - u[0][1]) - ((double)u[1][1] - u[0][1]) * ((double)u[2][0] - u[0][0])); }
        double s = a2 > 0 ? sqrt(a3 / a2) : 1, bA = 1e300, bc = 1, bs = 0; A += a3 / 2;
        for (int g = 0; g < 45; g++) { double ca = cos(g * GEO_PI / 90), sa = sin(g * GEO_PI / 90), x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300; for (int i = st.v[c]; i < st.v[c + 1]; i++) for (int k = 0; k < 3; k++) { float *u = m->uv[3 * fc.v[i] + k]; double x = u[0] * ca - u[1] * sa, y = u[0] * sa + u[1] * ca; x0 = fmin(x0, x); x1 = fmax(x1, x); y0 = fmin(y0, y); y1 = fmax(y1, y); } double ar = (x1 - x0) * (y1 - y0) + 1e-9 * (x1 - x0 + y1 - y0); if (ar < bA * (1 - 1e-6)) { bA = ar; bc = ca; bs = sa; } }
        double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300; for (int i = st.v[c]; i < st.v[c + 1]; i++) for (int k = 0; k < 3; k++) { float *u = m->uv[3 * fc.v[i] + k]; double x = (u[0] * bc - u[1] * bs) * s, y = (u[0] * bs + u[1] * bc) * s; u[0] = (float)x; u[1] = (float)y; x0 = fmin(x0, x); x1 = fmax(x1, x); y0 = fmin(y0, y); y1 = fmax(y1, y); }
        r[c].w = x1 - x0; r[c].h = y1 - y0; r[c].c = c; mn[c].x = x0; mn[c].y = y0;
    }
    qsort(r, (size_t)n, sizeof *r, uv_rcmp); double size = o.tex, lo = 0, hi = size / sqrt(fmax(A, 1e-300)), s = 0; int ok = 0;
    for (int tries = 0; tries < 6 && !ok; tries++) {  /* recortes demais para a margem: margem menor */
        if (uv_pack(r, n, 0, o.margin, size, best, brot)) { ok = 1; for (int i = 0; i < 18; i++) { double md = (lo + hi) / 2; if (uv_pack(r, n, md, o.margin, size, at, rot)) { lo = s = md; memcpy(best, at, sizeof *at * (size_t)n); memcpy(brot, rot, (size_t)n); } else hi = md; } }
        else o.margin /= 2;
    }
    if (ok && s > 0) {
        double *wd = GEO_NEW(double, n); for (int i = 0; i < n; i++) wd[r[i].c] = r[i].w;
        for (int c = 0; c < n; c++) for (int i = st.v[c]; i < st.v[c + 1]; i++) for (int k = 0; k < 3; k++) { float *u = m->uv[3 * fc.v[i] + k]; double x = (u[0] - mn[c].x) * s, y = (u[1] - mn[c].y) * s; if (brot[c]) { double z = x; x = y; y = wd[c] * s - z; } u[0] = (float)((best[c].x + x + o.margin / 2) / size); u[1] = (float)((best[c].y + y + o.margin / 2) / size); }
        free(wd);
        /* o eixo v do glTF cresce para baixo: espelha para a imagem nao sair invertida */
        for (int i = 0; i < 3 * m->nt; i++) m->uv[i][1] = 1 - m->uv[i][1];
        if (info) {
            double fa = 0, L = 0, W = 0; for (int t = 0; t < m->nt; t++) { float (*u)[2] = m->uv + 3 * (size_t)t; double e1u = (double)u[1][0] - u[0][0], e1v = (double)u[1][1] - u[0][1], e2u = (double)u[2][0] - u[0][0], e2v = (double)u[2][1] - u[0][1], det = fabs(e1u * e2v - e1v * e2u); fa += det / 2; if (det <= 0) continue; GV3 a = gv_sub(m->p[m->t[t][1]], m->p[m->t[t][0]]), b = gv_sub(m->p[m->t[t][2]], m->p[m->t[t][0]]), Su = gv_mul(gv_sub(gv_mul(a, e2v), gv_mul(b, e1v)), 1 / det), Sv = gv_mul(gv_sub(gv_mul(b, e1u), gv_mul(a, e2u)), 1 / det); double w = gv_len(geo_tn(m, t)) / 2; L += w * (gv_dot(Su, Su) + gv_dot(Sv, Sv)) / 2; W += w; }
            info->charts = n; info->fill = fa; info->stretch = W > 0 ? sqrt(L / W) * sqrt(fa / A) : 0;
        }
    }
    free(opp); free(ch); free(fn); free(cnt); free(lst); free(own); free(pos); free(st.v); free(fc.v); free(r); free(at); free(mn); free(best); free(rot); free(brot);
    return ok && s > 0 ? 1 : geo_fail("%d pieces do not fit a %d texel map: use a larger texture", n, o.tex);
}
GEO_API int geo_uv_check(const GeoMesh *m, int *flipped, int *over) {
    int f = 0, x = 0, out = 0; if (!m->uv) return geo_fail("the mesh has no UV");
    GeoMesh s; memset(&s, 0, sizeof s); s.nt = m->nt; s.nv = 3 * m->nt; s.p = GEO_NEW(GV3, s.nv); s.t = (int (*)[3])geo_zalloc(12 * (size_t)m->nt);
    for (int i = 0; i < s.nv; i++) { s.p[i] = gv(m->uv[i][0], 1.0 - m->uv[i][1], 0); s.t[i / 3][i % 3] = i; if (m->uv[i][0] < 0 || m->uv[i][0] > 1 || m->uv[i][1] < 0 || m->uv[i][1] > 1) out++; }
    for (int t = 0; t < m->nt; t++) if (geo_tn(&s, t).z < 0) f++;
    x = geo_hits_eps(&s, NULL, 0, 1e-6); free(s.p); free(s.t); if (flipped) *flipped = f; if (over) *over = x;
    return f || x || out ? geo_fail("%d flipped, %d overlapping, %d corners outside 0..1", f, x, out) : 1;
}
GEO_API void geo_uv_box(GeoMesh *m, double tile) {
    if (!(tile > 0)) tile = 1;
    geo_attr(m, GEO_UV); for (int t = 0; t < m->nt; t++) { GV3 n = geo_tn(m, t); double ax = fabs(n.x), ay = fabs(n.y), az = fabs(n.z); for (int k = 0; k < 3; k++) { GV3 p = m->p[m->t[t][k]]; double u, v; if (ay >= ax && ay >= az) { u = p.x; v = n.y > 0 ? p.z : -p.z; } else if (ax >= az) { u = n.x > 0 ? -p.z : p.z; v = -p.y; } else { u = n.z > 0 ? p.x : -p.x; v = -p.y; } m->uv[3 * t + k][0] = (float)(u / tile); m->uv[3 * t + k][1] = (float)(v / tile); } }
}
