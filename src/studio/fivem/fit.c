/* ---------- studio/fivem/fit.c: fazer caber em 16 MB o que e grande demais, sem mudar o que se ve ----------
 * Texturas: quem perde pontos primeiro e a que tem mais pontos por metro do que as outras. Malha: vertices que quase nao mudam a forma sao
 * juntados (studio/geo/simplify.c), com um teto de desvio; costura, quina e troca de material ficam onde estao. */
#define FZ_FILE (16l << 20)      /* memoria de um arquivo depois de aberto: acima disto o servidor reclama */
static long fz_mem(const char *path, int gfx) { uint8_t b[16]; FILE *f = fopen(path, "rb"); if (!f) return -1; const int ok = fread(b, 1, 16, f) == 16; fclose(f); return ok ? fv_rsc(sg_u32(b + (gfx ? 12 : 8))) : -1; }
static double fz_area(const float *a, const float *b, const float *c) { float u[3], w[3], n[3]; for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; w[k] = c[k] - a[k]; } f3_cross(u, w, n); return sqrtf(f3_dot(n, n)) / 2; }
/* memoria de video de um dicionario com estas medidas, com as paginas do formato; w e h NULL = as das texturas. LONG_MAX: nao cabe no formato */
static long fz_dict(const FvTexs *s, const uint8_t *in, const int *w, const int *h) {
    FrOut r = {0}; for (int i = 0; i < s->n; i++) if (!in || in[i]) {
        const int W = w ? w[i] : s->t[i].w, H = h ? h[i] : s->t[i].h; size_t n = 0; for (int l = 0, lv = ft_levels(W, H); l < lv; l++) n += ft_size(W >> l, H >> l, s->t[i].alpha);
        if (r.nb == r.cb) { r.cb = r.cb * 2 + 64; r.b = realloc(r.b, (size_t)r.cb * sizeof *r.b); if (!r.b) abort(); } memset(&r.b[r.nb], 0, sizeof *r.b); r.b[r.nb].gfx = 1; r.b[r.nb++].n = (n + 15) & ~(size_t)15;      /* so o tamanho: nada e comprimido aqui */
    }
    FrPg pg[128]; uint32_t fl; size_t tot = 0; const int np = r.nb ? fr_arrange(&r, 1, pg, &fl, &tot) : 1; free(r.b); return np ? (long)tot : LONG_MAX;
}
static void fz_resize(FvTex *t, int w, int h) { if (w == t->w && h == t->h) return; uint8_t *px = malloc((size_t)w * (size_t)h * 4); if (!px) abort(); ft_scale(t->px, t->w, t->h, px, w, h, t->linear); free(t->px); t->px = px; t->w = w; t->h = h; }
/* um dicionario so, ate 16 MB: o tamanho de cada textura sai de quantos metros ela cobre (um tecido que se repete a cada 16 cm nao precisa dos
 * pontos de uma parede), e a densidade desce ate caber. Relevo e brilho ficam com a metade da cor. dense: pontos por metro de que nunca se
 * precisa passar, ou 0 para nao tocar no que ja cabe */
static void fz_tex(const FvSrc *g, const FvUse *u, FvTexs *tx, double dense, FvSay *s) {
    if (!dense && fz_dict(tx, NULL, NULL, NULL) <= FZ_FILE) return;
    double *m = calloc((size_t)tx->n + 1, sizeof *m); int *w = calloc((size_t)tx->n + 1, sizeof *w), *h = calloc((size_t)tx->n + 1, sizeof *h); if (!m || !w || !h) abort();
    for (int i = 0; i < g->nm; i++) {
        double a = 0, b = 0; for (int j = 0; j < g->np; j++) if (g->p[j].mat == i) { const FvPrim *q = &g->p[j]; for (uint32_t t = 0; t + 2 < q->ni; t += 3) { const FvVx *x = &q->v[q->ix[t]], *y = &q->v[q->ix[t + 1]], *z = &q->v[q->ix[t + 2]]; a += fz_area(x->p, y->p, z->p); b += fabs((double)(y->uv[0] - x->uv[0]) * (z->uv[1] - x->uv[1]) - (double)(y->uv[1] - x->uv[1]) * (z->uv[0] - x->uv[0])) / 2; } }
        const char *n[4] = {u[i].diff, u[i].diff2, u[i].bump, u[i].spec}; const double len = b > 1e-9 ? sqrt(a / b) : 1e-4; for (int k = 0; k < 4; k++) { const int t = a > 0 && n[k][0] ? ft_find(tx, n[k]) : -1; if (t >= 0) m[t] = fmax(m[t], len); }
    }
    double was = 0, size = 0, d = dense ? dense : 1e6; long mem = 0; for (int go = 0; go < 90; go++, d *= .9) {
        for (int i = 0; i < tx->n; i++) { const FvTex *t = &tx->t[i]; int cut = 0; const double want = d * m[i] * (t->linear ? .5 : 1); if (m[i] > 0) while ((t->w >> (cut + 1)) >= 64 && (t->h >> (cut + 1)) >= 64 && (t->w >> cut) > want * 1.42) cut++; w[i] = t->w >> cut; h[i] = t->h >> cut; }
        if ((mem = fz_dict(tx, NULL, w, h)) <= FZ_FILE) break;
    }
    for (int i = 0; i < tx->n; i++) { FvTex *t = &tx->t[i]; was += (double)ft_size(t->w, t->h, t->alpha) * 4 / 3; fz_resize(t, w[i], h[i]); size += (double)ft_size(t->w, t->h, t->alpha) * 4 / 3; }
    fv_say(s, 0, "textures: %d, about %.0f points per metre, %.1f MB (%.1f MB in the .glb sizes)", tx->n, d, size / 1048576, was / 1048576); free(m); free(w); free(h);
}

/* ---- malha ---- */
typedef struct { int v, i; float a[6]; } FzKey;      /* ponto, canto de origem, normal, uv, lado do mapa de relevo */
static int fz_cmp(const void *a, const void *b) { const FzKey *x = a, *y = b; if (x->v != y->v) return x->v - y->v; for (int k = 0; k < 6; k++) if (x->a[k] != y->a[k]) return x->a[k] < y->a[k] ? -1 : 1; return x->i - y->i; }
/* as malhas de um nivel com no maximo target triangulos, sem que a forma saia mais que most metros do lugar. Devolve quantos ficaram; err: o desvio medido */
static long fz_mesh(FvSrc *g, int level, long target, double most, double *err) {
    GeoMesh *m = geo_new(); geo_attr(m, GEO_UV | GEO_NR); int has[2] = {1, 1};
    for (int i = 0; i < g->np; i++) {
        const FvPrim *p = &g->p[i]; if (p->level != level) continue; const int base = m->nv; has[0] &= p->uv; for (uint32_t v = 0; v < p->nv; v++) { const float *q = p->v[v].p; geo_vert(m, (GV3){q[0], q[1], q[2]}); }
        for (uint32_t t = 0; t + 2 < p->ni; t += 3) { const uint32_t *x = p->ix + t; const int k = geo_tri(m, base + (int)x[0], base + (int)x[1], base + (int)x[2], p->mat); for (int c = 0; c < 3; c++) { memcpy(m->uv[3 * k + c], p->v[x[c]].uv, 8); memcpy(m->nr[3 * k + c], p->v[x[c]].n, 12); } }
    }
    geo_weld(m, 0); const GeoSimplify o = {(int)target, most, 0}; geo_simplify(m, &o, err);
    int np = 0; for (int i = 0; i < g->np; i++) if (g->p[i].level == level) { free(g->p[i].v); free(g->p[i].ix); } else g->p[np++] = g->p[i];
    g->np = np; FzKey *q = malloc(((size_t)m->nt * 3 + 1) * sizeof *q); if (!q) abort();
    for (int a = 0; a < g->nm; a++) {
        int n = 0; for (int t = 0; t < m->nt; t++) if (m->mat[t] == a) {
            const float (*U)[2] = (const float (*)[2])m->uv + 3 * t; const float side = (U[1][0] - U[0][0]) * (U[2][1] - U[0][1]) - (U[1][1] - U[0][1]) * (U[2][0] - U[0][0]) < 0 ? -1 : 1;
            for (int c = 0; c < 3; c++) { FzKey *k = &q[n++]; k->v = m->t[t][c]; k->i = n - 1; memcpy(k->a, m->nr[3 * t + c], 12); memcpy(k->a + 3, U[c], 8); k->a[5] = side; }
        }
        if (!n) continue; qsort(q, (size_t)n, sizeof *q, fz_cmp); if (g->np == g->cp) { g->cp = g->cp * 2 + 32; g->p = realloc(g->p, (size_t)g->cp * sizeof *g->p); if (!g->p) abort(); }
        FvPrim *p = &g->p[g->np++]; memset(p, 0, sizeof *p); p->mat = a; p->level = level; p->uv = has[0]; p->ni = (uint32_t)n; p->v = calloc((size_t)n + 1, sizeof *p->v); p->ix = malloc(((size_t)n + 1) * 4); if (!p->v || !p->ix) abort();
        for (int i = 0; i < n; i++) { if (!i || q[i].v != q[i - 1].v || memcmp(q[i].a, q[i - 1].a, sizeof q[i].a)) { FvVx *x = &p->v[p->nv++]; const GV3 w = m->p[q[i].v]; x->p[0] = (float)w.x; x->p[1] = (float)w.y; x->p[2] = (float)w.z; memcpy(x->n, q[i].a, 12); memcpy(x->uv, q[i].a + 3, 8); } p->ix[q[i].i] = p->nv - 1; }
        fs_tangents(p);
    }
    const long left = m->nt; free(q); geo_free(m); return left;
}

/* ---- em partes: o que ainda passa de 16 MB sai em varios modelos no mesmo ponto, sem perder nada ---- */
#define FZ_PARTS 32
typedef struct { int n; long tris[FZ_PARTS]; float lo[FZ_PARTS][3], hi[FZ_PARTS][3]; double far; } FzParts;
static const char *fz_part(const char *name, int i, char *o, size_t cap) { if (i) snprintf(o, cap, "%s_p%d", name, i + 1); else snprintf(o, cap, "%s", name); return o; }
static double fz_bytes(const FvPrim *p) { return 52. * p->nv + 2. * p->ni; }
/* uma malha maior que cap vira duas, cada uma com os vertices que usa */
static void fz_halve(FvSrc *g, double cap) {
    for (int i = 0; i < g->np; i++) while (fz_bytes(&g->p[i]) > cap && g->p[i].ni >= 6) {
        if (g->np == g->cp) { g->cp = g->cp * 2 + 32; g->p = realloc(g->p, (size_t)g->cp * sizeof *g->p); if (!g->p) abort(); }
        const FvPrim a = g->p[i]; const uint32_t mid = a.ni / 6 * 3, from[3] = {0, mid, a.ni}; uint32_t *to = malloc((size_t)a.nv * 4); if (!to) abort();
        for (int h = 0; h < 2; h++) {
            FvPrim q = a; q.nv = 0; q.ni = from[h + 1] - from[h]; q.v = malloc(((size_t)a.nv + 1) * sizeof *q.v); q.ix = malloc(((size_t)q.ni + 1) * 4); if (!q.v || !q.ix) abort(); memset(to, 255, (size_t)a.nv * 4);
            for (uint32_t t = 0; t < q.ni; t++) { const uint32_t x = a.ix[from[h] + t]; if (to[x] == UINT32_MAX) { to[x] = q.nv; q.v[q.nv++] = a.v[x]; } q.ix[t] = to[x]; }
            g->p[h ? g->np++ : i] = q;
        }
        free(to); free(a.v); free(a.ix);
    }
}
/* em que parte fica cada malha; devolve quantas partes, 0 = passa de FZ_PARTS */
static int fz_deal(FvSrc *g, double cap, int **part) {
    fz_halve(g, cap); double sum[FZ_PARTS] = {0}; int n = 1; *part = calloc((size_t)g->np + 1, sizeof **part); if (!*part) abort();
    for (int i = 0; i < g->np; i++) { const double b = fz_bytes(&g->p[i]); int k = 0; while (k < FZ_PARTS && sum[k] > 0 && sum[k] + b > cap) k++; if (k == FZ_PARTS) return 0; sum[k] += b; (*part)[i] = k; if (k >= n) n = k + 1; }
    return n;
}
