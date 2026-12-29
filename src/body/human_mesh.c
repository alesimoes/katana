/* ---------- body/human_mesh.c: do poligono com UV ao triangulo do glTF: normais, costuras, pesos, formas do rosto, reducao ---------- */
typedef struct {
    char name[40]; int n, nt; BdV *p, *nm; double *uv; int *t, *mat;      /* n: cantos distintos (vertice e UV); mat por triangulo */
    int *j; double *w; BdV *key[HU_NK], *knm[HU_NK]; int *src; int tiny, matbase;      /* src: vertice de origem; tiny: olho e dente, os ultimos a reduzir */
} HmMesh;
static void hm_quad(const HbObj *o, const BdV *p, int f, int *t, int *nt) {      /* cantos (0..3) dos triangulos da face, cortada pela diagonal menor */
    const int *v = o->f + 4 * f; *nt = v[3] < 0 ? 1 : 2; static const int A[6] = {0, 1, 2, 0, 2, 3}, B[6] = {0, 1, 3, 1, 2, 3}; memcpy(t, *nt == 2 && bv_dist(p[v[1]], p[v[3]]) < bv_dist(p[v[0]], p[v[2]]) ? B : A, sizeof A);
}
static BdV *hm_normals(const HbObj *o, const BdV *p) {      /* por vertice, com a face inteira (tambem a que a roupa esconde), pesada pelo angulo do canto */
    BdV *n = BD_NEW(BdV, o->n);
    for (int f = 0; f < o->nf; f++) {
        if (!o->on[f]) continue; int c[6], k; hm_quad(o, p, f, c, &k); for (int i = 0; i < k; i++) { int v[3]; for (int e = 0; e < 3; e++) v[e] = o->f[4 * f + c[3 * i + e]]; const BdV fn = bv_norm(bv_cross(bv_sub(p[v[1]], p[v[0]]), bv_sub(p[v[2]], p[v[0]])));
            for (int e = 0; e < 3; e++) { const BdV a = bv_norm(bv_sub(p[v[(e + 1) % 3]], p[v[e]])), b = bv_norm(bv_sub(p[v[(e + 2) % 3]], p[v[e]])); n[v[e]] = bv_mad(n[v[e]], fn, acos(bd_clamp(bv_dot(a, b), -1, 1))); } }
    }
    for (int i = 0; i < o->n; i++) n[i] = bv_norm(n[i]); return n;
}
static int hm_ucmp(const void *a, const void *b) { const int64_t x = *(const int64_t *)a, y = *(const int64_t *)b; return x < y ? -1 : x > y; }
/* keep: faces que ficam (NULL = todas); mat: por face; J, W: 4 por vertice; key: deslocamentos por vertice, ou NULL */
static HmMesh *hm_build(const char *name, const HbObj *o, const BdV *p, const char *keep, const int *mat, const int *J, const double *W, BdV *const *key) {
    HmMesh *m = BD_NEW(HmMesh, 1); snprintf(m->name, sizeof m->name, "%s", name); int64_t *u = BD_NEW(int64_t, 4 * o->nf); int nu = 0; m->t = BD_NEW(int, 6 * o->nf); m->mat = BD_NEW(int, 2 * o->nf);
    #define HM_KEY(f, e) ((int64_t)o->f[4 * (f) + (e)] << 32 | (unsigned)o->fu[4 * (f) + (e)])
    #define HM_USE(f) (o->on[f] && (!keep || keep[f]))
    for (int f = 0; f < o->nf; f++) if (HM_USE(f)) for (int e = 0; e < 4; e++) if (o->f[4 * f + e] >= 0) u[nu++] = HM_KEY(f, e);
    qsort(u, (size_t)nu, sizeof *u, hm_ucmp); for (int i = 0; i < nu; i++) if (!m->n || u[i] != u[m->n - 1]) u[m->n++] = u[i];
    for (int f = 0; f < o->nf; f++) if (HM_USE(f)) { int c[6], k; hm_quad(o, p, f, c, &k); for (int i = 0; i < k; i++) { for (int e = 0; e < 3; e++) { const int64_t q = HM_KEY(f, c[3 * i + e]); int a = 0, b = m->n - 1; while (a < b) { const int z = (a + b) / 2; if (u[z] < q) a = z + 1; else b = z; } m->t[3 * m->nt + e] = a; } m->mat[m->nt++] = mat ? mat[f] : 0; } }
    const int n = m->n; m->p = BD_NEW(BdV, n); m->nm = BD_NEW(BdV, n); m->uv = BD_NEW(double, 2 * n); m->j = BD_NEW(int, 4 * n); m->w = BD_NEW(double, 4 * n); m->src = BD_NEW(int, n); BdV *nm = hm_normals(o, p);
    for (int i = 0; i < n; i++) { const int v = (int)(u[i] >> 32), t = (int)(u[i] & 0x7fffffff); m->src[i] = v; m->p[i] = p[v]; m->nm[i] = nm[v]; m->uv[2 * i] = o->uv[2 * t]; m->uv[2 * i + 1] = 1 - o->uv[2 * t + 1]; memcpy(m->j + 4 * i, J + 4 * v, 16); memcpy(m->w + 4 * i, W + 4 * v, 32); }
    if (key) { BdV *q = BD_NEW(BdV, o->n); for (int k = 0; k < HU_NK; k++) if (key[k]) { double mx = 0; for (int i = 0; i < n; i++) mx = fmax(mx, bv_len(key[k][m->src[i]])); if (mx < 1e-5) continue; for (int i = 0; i < o->n; i++) q[i] = bv_add(p[i], key[k][i]); BdV *kn = hm_normals(o, q); m->key[k] = BD_NEW(BdV, n); m->knm[k] = BD_NEW(BdV, n); for (int i = 0; i < n; i++) { m->key[k][i] = key[k][m->src[i]]; m->knm[k][i] = bv_sub(kn[m->src[i]], nm[m->src[i]]); } bd_free(kn); } bd_free(q); }
    bd_free(nm); bd_free(u); return m;
}
/* pesos de uma peca: os dos tres vertices do corpo em que cada ponto se apoia. J, W do corpo: BD_K por vertice */
static void hm_follow(const HbFit *f, const int *J, const double *W, int nb, int **oj, double **ow) {
    int *j = BD_NEW(int, 4 * f->n); double *w = BD_NEW(double, 4 * f->n), acc[64];
    for (int i = 0; i < f->n; i++) { memset(acc, 0, sizeof acc); for (int c = 0; c < 3; c++) { const int v = f->v[3 * i + c]; const double k = f->w[3 * i + c]; if (k > 0) for (int e = 0; e < BD_K; e++) acc[J[v * BD_K + e]] += k * W[v * BD_K + e]; } hu_four(acc, nb, j + 4 * i, w + 4 * i); } *oj = j; *ow = w;
}
/* na axila o pano pula do osso do peito para o do braco de um vertice ao outro e estica ao correr: a passagem vira gradual, so onde ha salto */
static void hm_ease(const HbObj *o, const BdV *p, const BdV *pit, double r, int nb, int *j, double *w) {      /* so perto do ombro (pit, raio r): no joelho a roupa tem de seguir a pele que cobre */
    const size_t S = (size_t)o->n * (size_t)nb; double *a = BD_NEW(double, S), *s = BD_NEW(double, S), t[64]; int *c = BD_NEW(int, o->n); double *zone = BD_NEW(double, o->n); for (int i = 0; i < o->n; i++) zone[i] = bd_smooth(r, .6 * r, fmin(bv_dist(p[i], pit[0]), bv_dist(p[i], pit[1]))); for (int i = 0; i < o->n; i++) for (int e = 0; e < 4; e++) a[(size_t)i * (size_t)nb + (size_t)j[4 * i + e]] += w[4 * i + e];
    for (int it = 0; it < 8; it++) {
        memset(s, 0, S * sizeof *s); memset(c, 0, sizeof(int) * (size_t)o->n);
        for (int f = 0; f < o->nf; f++) { const int *v = o->f + 4 * f, k = v[3] >= 0 ? 4 : 3; for (int e = 0; e < k; e++) { const int x = v[e], y = v[(e + 1) % k]; c[x]++; c[y]++; for (int b = 0; b < nb; b++) { s[(size_t)x * (size_t)nb + (size_t)b] += a[(size_t)y * (size_t)nb + (size_t)b]; s[(size_t)y * (size_t)nb + (size_t)b] += a[(size_t)x * (size_t)nb + (size_t)b]; } } }
        for (int i = 0; i < o->n; i++) if (c[i] && zone[i] > 0) { double *x = a + (size_t)i * (size_t)nb, *q = s + (size_t)i * (size_t)nb, d = 0; for (int b = 0; b < nb; b++) { q[b] /= c[i]; d += fabs(q[b] - x[b]); } d = .6 * zone[i] * bd_clamp(d / .12, 0, 1); for (int b = 0; b < nb; b++) x[b] += d * (q[b] - x[b]); }
    }
    for (int i = 0; i < o->n; i++) { memcpy(t, a + (size_t)i * (size_t)nb, sizeof(double) * (size_t)nb); hu_four(t, nb, j + 4 * i, w + 4 * i); } bd_free(a); bd_free(s); bd_free(c); bd_free(zone);
}

/* ---- reducao: um canto por vez escorrega para um vizinho (Garland e Heckbert, "Surface Simplification Using Quadric Error Metrics", 1997).
 * Nada e inventado: o canto que fica guarda UV, pesos e formas dele, e a costura so encolhe ao longo dela mesma ---- */
typedef struct { double q[10]; } HmQ;
static double hm_qe(const HmQ *q, BdV p) { const double *a = q->q; return p.x * (a[0] * p.x + 2 * (a[1] * p.y + a[2] * p.z + a[3])) + p.y * (a[4] * p.y + 2 * (a[5] * p.z + a[6])) + p.z * (a[7] * p.z + 2 * a[8]) + a[9]; }
static void hm_qadd(HmQ *q, BdV n, double d, double w) { const double v[4] = {n.x, n.y, n.z, d}; int k = 0; for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) q->q[k++] += w * v[i] * v[j]; }
typedef struct { double c; int a, b, st; } HmE;
static void hm_push(HmE **h, int *n, int *cap, HmE e) { BD_PUSH(*h, *n, *cap); int i = (*n)++; while (i && (*h)[(i - 1) / 2].c > e.c) { (*h)[i] = (*h)[(i - 1) / 2]; i = (i - 1) / 2; } (*h)[i] = e; }
static HmE hm_pop(HmE *h, int *n) { const HmE r = h[0], e = h[--*n]; int i = 0; for (;;) { int c = 2 * i + 1; if (c >= *n) break; if (c + 1 < *n && h[c + 1].c < h[c].c) c++; if (h[c].c >= e.c) break; h[i] = h[c]; i = c; } h[i] = e; return r; }
static void hm_reduce(HmMesh *m, int want) {
    if (m->nt <= want) return; const int nt = m->nt; int np = 0; for (int i = 0; i < m->n; i++) if (m->src[i] >= np) np = m->src[i] + 1;
    int *deg = BD_NEW(int, np), *st = BD_NEW(int, np), **ring = BD_NEW(int *, np), *cap = BD_NEW(int, np), nh = 0, ch = 0, left = nt; char *dead = BD_NEW(char, nt); BdV *P = BD_NEW(BdV, np); HmQ *Q = BD_NEW(HmQ, np); HmE *H = NULL; BdKV *E = BD_NEW(BdKV, 3 * nt); int ne = 0;
    #define HM_S(T_, E_) (m->src[m->t[3 * (T_) + (E_)]])
    for (int i = 0; i < m->n; i++) P[m->src[i]] = m->p[i];
    for (int t = 0; t < nt; t++) { const BdV a = P[HM_S(t, 0)], c = bv_cross(bv_sub(P[HM_S(t, 1)], a), bv_sub(P[HM_S(t, 2)], a)), n = bv_norm(c); const double ar = bv_len(c) / 2; for (int e = 0; e < 3; e++) { const int v = HM_S(t, e); hm_qadd(Q + v, n, -bv_dot(n, a), ar + 1e-12); BD_PUSH(ring[v], deg[v], cap[v]); ring[v][deg[v]++] = t; E[ne++] = (BdKV){bd_ekey(v, HM_S(t, (e + 1) % 3)), 3 * t + e}; } }
    qsort(E, (size_t)ne, sizeof *E, bkv_cmp); for (int i = 0, k; i < ne; i = k) { for (k = i + 1; k < ne && E[k].k == E[i].k; k++) {} const int a = (int)(E[i].k >> 32), b = (int)(E[i].k & 0xffffffffu), t = E[i].v / 3; if (k - i == 1) { const BdV f = bv_cross(bv_sub(P[HM_S(t, 1)], P[HM_S(t, 0)]), bv_sub(P[HM_S(t, 2)], P[HM_S(t, 0)])), n = bv_norm(bv_cross(f, bv_sub(P[b], P[a]))); const double l = bv_dist(P[a], P[b]); hm_qadd(Q + a, n, -bv_dot(n, P[a]), 10 * l * l); hm_qadd(Q + b, n, -bv_dot(n, P[a]), 10 * l * l); }      /* borda: um plano em pe a segura */
        #define HM_COST(x, y) (hm_qe(Q + (x), P[y]) + hm_qe(Q + (y), P[y]) + 1e-9 * bv_dist(P[x], P[y]))
        hm_push(&H, &nh, &ch, (HmE){HM_COST(a, b), a, b, 0}); hm_push(&H, &nh, &ch, (HmE){HM_COST(b, a), b, a, 0}); }
    while (left > want && nh) {
        const HmE e = hm_pop(H, &nh); const int a = e.a, b = e.b; if (deg[a] < 0 || deg[b] < 0 || e.st != st[a] + st[b]) continue;
        int from[8], to[8], nw = 0, share = 0, ok = 1;      /* cada canto de a precisa de um canto de b na mesma ilha de UV */
        for (int i = 0; i < deg[a] && ok; i++) { const int t = ring[a][i]; if (dead[t]) continue; int ca = -1, cb = -1; for (int k = 0; k < 3; k++) { if (HM_S(t, k) == a) ca = m->t[3 * t + k]; if (HM_S(t, k) == b) cb = m->t[3 * t + k]; } int k = 0; while (k < nw && from[k] != ca) k++; if (k == nw) { if (nw == 8) { ok = 0; break; } from[nw] = ca; to[nw++] = -1; } if (cb >= 0) { share++; if (to[k] < 0) to[k] = cb; } }
        for (int k = 0; k < nw; k++) ok &= to[k] >= 0; if (!ok || !share) continue; int com = 0;
        for (int i = 0; i < deg[a] && ok; i++) { const int t = ring[a][i]; if (dead[t]) continue; BdV q[3], r[3]; int hb_ = 0; for (int k = 0; k < 3; k++) { const int s = HM_S(t, k); q[k] = P[s]; r[k] = s == a ? P[b] : P[s]; hb_ |= s == b; } if (hb_) continue; const BdV n0 = bv_cross(bv_sub(q[1], q[0]), bv_sub(q[2], q[0])), n1 = bv_cross(bv_sub(r[1], r[0]), bv_sub(r[2], r[0])); if (bv_dot(n0, n1) < .3 * bv_len(n0) * bv_len(n1) || bv_len(n1) < 1e-12) ok = 0;
            for (int k = 0; k < 3 && ok; k++) { const int s = HM_S(t, k); if (s == a) continue; int hit = 0; for (int z = 0; z < deg[s] && !hit; z++) { const int u = ring[s][z]; if (!dead[u]) for (int y = 0; y < 3; y++) hit |= HM_S(u, y) == b; } com += hit; } }
        if (!ok || com > 2 * share) continue;      /* vizinhos em comum fora da aresta: a malha viraria uma aba */
        for (int i = 0; i < deg[a]; i++) { const int t = ring[a][i]; if (dead[t]) continue; int hb_ = 0; for (int k = 0; k < 3; k++) hb_ |= HM_S(t, k) == b; if (hb_) { dead[t] = 1; left--; continue; } for (int k = 0; k < 3; k++) if (HM_S(t, k) == a) for (int z = 0; z < nw; z++) if (from[z] == m->t[3 * t + k]) { m->t[3 * t + k] = to[z]; break; } BD_PUSH(ring[b], deg[b], cap[b]); ring[b][deg[b]++] = t; }
        for (int k = 0; k < 10; k++) Q[b].q[k] += Q[a].q[k]; deg[a] = -1; st[b] += st[a] + 1; int w = 0; for (int i = 0; i < deg[b]; i++) if (!dead[ring[b][i]]) ring[b][w++] = ring[b][i]; deg[b] = w;
        for (int i = 0; i < deg[b]; i++) for (int k = 0; k < 3; k++) { const int s = HM_S(ring[b][i], k); if (s != b) { hm_push(&H, &nh, &ch, (HmE){HM_COST(b, s), b, s, st[b] + st[s]}); hm_push(&H, &nh, &ch, (HmE){HM_COST(s, b), s, b, st[b] + st[s]}); } }
    }
    int k = 0; for (int t = 0; t < nt; t++) if (!dead[t]) { memmove(m->t + 3 * k, m->t + 3 * t, 12); m->mat[k++] = m->mat[t]; } m->nt = k; int *id = BD_NEW(int, m->n), n = 0; for (int i = 0; i < 3 * k; i++) id[m->t[i]] = 1;
    for (int i = 0; i < m->n; i++) if (id[i]) { m->p[n] = m->p[i]; m->nm[n] = m->nm[i]; m->src[n] = m->src[i]; memmove(m->uv + 2 * n, m->uv + 2 * i, 16); memmove(m->j + 4 * n, m->j + 4 * i, 16); memmove(m->w + 4 * n, m->w + 4 * i, 32); for (int q = 0; q < HU_NK; q++) if (m->key[q]) { m->key[q][n] = m->key[q][i]; m->knm[q][n] = m->knm[q][i]; } id[i] = n++; }
    for (int i = 0; i < 3 * k; i++) m->t[i] = id[m->t[i]]; m->n = n; for (int i = 0; i < np; i++) bd_free(ring[i]); bd_free(ring); bd_free(deg); bd_free(st); bd_free(cap); bd_free(dead); bd_free(P); bd_free(Q); bd_free(H); bd_free(E); bd_free(id);
}

/* ---- escrita ---- */
static int hm_png(BdGlb *g, const HbImg *im, const char *name) {      /* textura; os bytes do arquivo, se a imagem nao mudou */
    BdBuf o = {0};
    if (im->raw && im->rawn > 8 && !memcmp(im->raw, "\x89PNG", 4)) bb_put(&o, im->raw, im->rawn);
    else {
        const int ch = im->alpha ? 4 : 3; const size_t row = (size_t)im->w * (size_t)ch, sz = (row + 1) * (size_t)im->h; unsigned char *raw = BD_NEW(unsigned char, sz), *cur = BD_NEW(unsigned char, row), *up = BD_NEW(unsigned char, row);
        for (int y = 0; y < im->h; y++) {      /* por linha, o filtro de menor soma entre esquerda, cima e Paeth */
            for (int x = 0; x < im->w; x++) memcpy(cur + (size_t)x * (size_t)ch, im->px + 4 * ((size_t)y * (size_t)im->w + (size_t)x), (size_t)ch); long s[3] = {0}; unsigned char *d = raw + (size_t)y * (row + 1); int best = 0;
            for (int pass = 0; pass < 2; pass++) { for (size_t i = 0; i < row; i++) { const int a = i >= (size_t)ch ? cur[i - (size_t)ch] : 0, b = up[i], c = i >= (size_t)ch ? up[i - (size_t)ch] : 0, pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c), pr = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; const unsigned char v[3] = {(unsigned char)(cur[i] - a), (unsigned char)(cur[i] - b), (unsigned char)(cur[i] - pr)}; if (pass) d[1 + i] = v[best]; else for (int k = 0; k < 3; k++) s[k] += v[k] < 128 ? v[k] : 256 - v[k]; } if (!pass) { for (int k = 1; k < 3; k++) if (s[k] < s[best]) best = k; d[0] = (unsigned char)(best == 0 ? 1 : best == 1 ? 2 : 4); } }
            unsigned char *t = up; up = cur; cur = t;
        }
        CyBuf z = {0}; cy_compress(&z, raw, sz, CYZ_ZLIB); BdBuf Z = {0}, H = {0}, e = {0}; bb_put(&Z, z.p, z.n); cy_free(&z); const unsigned char ih[13] = {(unsigned char)(im->w >> 24), (unsigned char)(im->w >> 16), (unsigned char)(im->w >> 8), (unsigned char)im->w, (unsigned char)(im->h >> 24), (unsigned char)(im->h >> 16), (unsigned char)(im->h >> 8), (unsigned char)im->h, 8, ch == 4 ? 6 : 2, 0, 0, 0};
        bb_put(&H, ih, 13); bb_put(&o, "\x89PNG\r\n\x1a\n", 8); bd_png_chunk(&o, "IHDR", &H); bd_png_chunk(&o, "IDAT", &Z); bd_png_chunk(&o, "IEND", &e); bd_free(raw); bd_free(cur); bd_free(up); bd_free(Z.p); bd_free(H.p);
    }
    BdJ *i = bj_new(BJ_OBJ); bj_set(i, "bufferView", bj_num(bd_view_add(g, o.p, o.n, 0))); bj_set(i, "mimeType", bj_str("image/png")); bj_set(i, "name", bj_str(name)); bd_free(o.p); BdJ *ims = bj_need(g->root, "images", BJ_ARR), *sm = bj_need(g->root, "samplers", BJ_ARR), *tx = bj_need(g->root, "textures", BJ_ARR); bj_push(ims, i);
    if (!sm->nv) { BdJ *s = bj_push(sm, bj_new(BJ_OBJ)); bj_set(s, "magFilter", bj_num(9729)); bj_set(s, "minFilter", bj_num(9987)); } BdJ *t = bj_push(tx, bj_new(BJ_OBJ)); bj_set(t, "sampler", bj_num(0)); bj_set(t, "source", bj_num(ims->nv - 1)); return tx->nv - 1;
}
static int hm_sparse(BdGlb *g, const BdV *d, int n, double eps) {      /* deslocamentos: so os vertices que andam */
    double *ix = BD_NEW(double, n); BdV *v = BD_NEW(BdV, n); int k = 0; BdV lo = bv(0, 0, 0), hi = lo; for (int i = 0; i < n; i++) if (bv_len(d[i]) > eps) { ix[k] = i; v[k++] = d[i]; }
    if (!k) k = 1; BdBuf a = {0}, b = {0}; for (int i = 0; i < k; i++) { const uint32_t u = (uint32_t)ix[i]; const float f[3] = {(float)v[i].x, (float)v[i].y, (float)v[i].z}; const BdV q = bv(f[0], f[1], f[2]); bb_put(&a, &u, 4); bb_put(&b, f, 12); lo = bd_vmin(lo, q); hi = bd_vmax(hi, q); }
    if (k == n) { lo = hi = bv((float)v[0].x, (float)v[0].y, (float)v[0].z); for (int i = 0; i < n; i++) { const BdV q = bv((float)v[i].x, (float)v[i].y, (float)v[i].z); lo = bd_vmin(lo, q); hi = bd_vmax(hi, q); } }
    BdJ *c = bj_new(BJ_OBJ), *s = bj_new(BJ_OBJ), *si = bj_new(BJ_OBJ), *sv = bj_new(BJ_OBJ); bj_set(si, "bufferView", bj_num(bd_view_add(g, a.p, a.n, 0))); bj_set(si, "componentType", bj_num(5125)); bj_set(sv, "bufferView", bj_num(bd_view_add(g, b.p, b.n, 0))); bj_set(s, "count", bj_num(k)); bj_set(s, "indices", si); bj_set(s, "values", sv);
    const double L[3] = {lo.x, lo.y, lo.z}, U[3] = {hi.x, hi.y, hi.z}; bj_set(c, "componentType", bj_num(5126)); bj_set(c, "count", bj_num(n)); bj_set(c, "type", bj_str("VEC3")); bj_set(c, "min", bj_darr(L, 3)); bj_set(c, "max", bj_darr(U, 3)); bj_set(c, "sparse", s); bd_free(a.p); bd_free(b.p); bd_free(ix); bd_free(v); BdJ *ar = bj_need(g->root, "accessors", BJ_ARR); bj_push(ar, c); return ar->nv - 1;
}
static void hm_write(BdGlb *g, HmMesh *m, const char *face, int rig, int skin) {
    const int ap = bd_acc_v3(g, m->p, m->n, 1), an = bd_acc_v3(g, m->nm, m->n, 0), au = bd_acc_add(g, m->uv, m->n, "VEC2", 5126, 34962, 0), aw = bd_acc_add(g, m->w, m->n, "VEC4", 5126, 34962, 0); double *d = BD_NEW(double, 4 * m->n); for (int i = 0; i < 4 * m->n; i++) d[i] = m->j[i]; const int aj = bd_acc_add(g, d, m->n, "VEC4", 5123, 34962, 0); bd_free(d);
    BdJ *me = bj_new(BJ_OBJ), *pr = bj_new(BJ_ARR), *tg = bj_new(BJ_ARR), *nm = bj_new(BJ_ARR), *ws = bj_new(BJ_ARR); bj_set(me, "name", bj_str(m->name)); int nk = 0, fc = 0; for (size_t i = 0; i < sizeof HU_FACE / sizeof *HU_FACE; i++) if (!strcmp(HU_FACE[i].name, face)) fc = (int)i;
    for (int k = 0; k < HU_NK; k++) if (m->key[k]) { BdJ *t = bj_push(tg, bj_new(BJ_OBJ)); bj_set(t, "POSITION", bj_num(hm_sparse(g, m->key[k], m->n, 1e-6))); bj_set(t, "NORMAL", bj_num(hm_sparse(g, m->knm[k], m->n, 1e-3))); bj_push(nm, bj_str(HU_KEY[k].name)); double w = 0; for (int i = 0; i < 5 && HU_FACE[fc].k[i].t; i++) if (!strcmp(HU_FACE[fc].k[i].t, HU_KEY[k].name)) w = HU_FACE[fc].k[i].w; bj_push(ws, bj_num(w)); nk++; }
    int mx = 0; for (int t = 0; t < m->nt; t++) if (m->mat[t] > mx) mx = m->mat[t];
    for (int q = 0; q <= mx; q++) {
        double *ix = BD_NEW(double, 3 * m->nt); int c = 0; for (int t = 0; t < m->nt; t++) if (m->mat[t] == q) for (int e = 0; e < 3; e++) ix[c++] = m->t[3 * t + e]; if (!c) { bd_free(ix); continue; }
        BdJ *p = bj_push(pr, bj_new(BJ_OBJ)), *a = bj_new(BJ_OBJ); bj_set(a, "POSITION", bj_num(ap)); bj_set(a, "NORMAL", bj_num(an)); bj_set(a, "TEXCOORD_0", bj_num(au)); bj_set(a, "JOINTS_0", bj_num(aj)); bj_set(a, "WEIGHTS_0", bj_num(aw)); bj_set(p, "attributes", a); bj_set(p, "indices", bj_num(bd_acc_add(g, ix, c, "SCALAR", m->n > 65535 ? 5125 : 5123, 34963, 0))); bj_set(p, "material", bj_num(m->matbase + q)); bd_free(ix);
        if (nk) { BdJ *t = bj_new(BJ_ARR); for (int k = 0; k < nk; k++) { BdJ *z = bj_push(t, bj_new(BJ_OBJ)); bj_set(z, "POSITION", bj_num(bj_i(tg->v[k], "POSITION", 0))); bj_set(z, "NORMAL", bj_num(bj_i(tg->v[k], "NORMAL", 0))); } bj_set(p, "targets", t); }
    }
    bj_set(me, "primitives", pr); if (nk) { BdJ *x = bj_new(BJ_OBJ); bj_set(x, "targetNames", nm); bj_set(me, "extras", x); bj_set(me, "weights", ws); } BdJ *ms = bj_need(g->root, "meshes", BJ_ARR); bj_push(ms, me);
    BdJ *no = bj_new(BJ_OBJ); bj_set(no, "name", bj_str(m->name)); bj_set(no, "mesh", bj_num(ms->nv - 1)); bj_set(no, "skin", bj_num(skin)); bd_node_add(g, no, rig);
}
/* ruido suave no espaco, de -1 a 1 */
static double hp_hash3(int x, int y, int z) { uint32_t a = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u; a ^= a >> 13; a *= 1274126177u; a ^= a >> 16; return (a & 0xffffff) / 16777215.0; }
static double hp_noise(BdV p, double f) {
    p = bv_mul(p, f); const int x = (int)floor(p.x), y = (int)floor(p.y), z = (int)floor(p.z); double t[3] = {p.x - x, p.y - y, p.z - z}, r = 0; for (int i = 0; i < 3; i++) t[i] = t[i] * t[i] * (3 - 2 * t[i]);
    for (int c = 0; c < 8; c++) r += hp_hash3(x + (c & 1), y + (c >> 1 & 1), z + (c >> 2)) * (c & 1 ? t[0] : 1 - t[0]) * (c & 2 ? t[1] : 1 - t[1]) * (c & 4 ? t[2] : 1 - t[2]); return 2 * r - 1;
}
