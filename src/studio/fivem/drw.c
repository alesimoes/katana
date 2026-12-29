/* ---------- studio/fivem/drw.c: malha desenhavel (.ydr, e a parte visivel do .yft): geometrias, materiais, esqueleto ---------- */
typedef struct { int mat, use; FvVx *v; uint8_t *bone, (*w)[8]; uint32_t *ix; uint32_t nv, ni; } FvGeo;      /* ate 65535 pontos: o indice do jogo tem 16 bits. w: 4 pesos e 4 ossos por ponto (pessoa); NULL = preso no osso bone */
typedef struct { FvGeo *g; int n, cap; } FvLod;
static void fdl_free(FvLod *l) { for (int i = 0; i < l->n; i++) { free(l->g[i].v); free(l->g[i].bone); free(l->g[i].w); free(l->g[i].ix); } free(l->g); memset(l, 0, sizeof *l); }
static FvGeo *fdl_new(FvLod *l, int mat, int use, uint32_t nv, uint32_t ni) {
    if (l->n == l->cap) { l->cap = l->cap * 2 + 32; l->g = realloc(l->g, (size_t)l->cap * sizeof *l->g); if (!l->g) abort(); }
    FvGeo *o = &l->g[l->n++]; memset(o, 0, sizeof *o); o->mat = mat; o->use = use; o->v = malloc(((size_t)nv + 1) * sizeof *o->v); o->bone = malloc((size_t)nv + 1); o->ix = malloc(((size_t)ni + 1) * 4); if (!o->v || !o->bone || !o->ix) abort(); return o;
}
/* junta as malhas por material. only >= 0: so as desse osso, medidas a partir dele; senao todas menos as dos ossos marcados em skip */
static void fdl_make(const FvSrc *g, const FvSkel *k, int level, int only, const uint8_t *skip, const int *use, FvLod *l) {
    memset(l, 0, sizeof *l);
    for (int m = 0; m < g->nm; m++) {
        FvGeo *o = NULL; uint32_t left = 0;
        for (int i = 0; i < g->np; i++) { const FvPrim *p = &g->p[i]; if (p->level == level && p->mat == m && (only >= 0 ? p->bone == only : !(skip && skip[p->bone]))) left += p->ni; }
        for (int i = 0; i < g->np; i++) {
            const FvPrim *p = &g->p[i]; if (p->level != level || p->mat != m || (only >= 0 ? p->bone != only : skip && skip[p->bone])) continue;
            uint32_t *to = malloc(((size_t)p->nv + 1) * 4); if (!to) abort(); memset(to, 255, ((size_t)p->nv + 1) * 4);
            for (uint32_t t = 0; t < p->ni; t += 3) {
                if (!o || o->nv + 3 > 65535) { o = fdl_new(l, m, use[m], 65535, left); memset(to, 255, ((size_t)p->nv + 1) * 4); }
                for (int c = 0; c < 3; c++) {
                    const uint32_t a = p->ix[t + (uint32_t)c]; if (to[a] == UINT32_MAX) { to[a] = o->nv; FvVx *v = &o->v[o->nv]; *v = p->v[a]; o->bone[o->nv++] = (uint8_t)(only >= 0 ? 0 : p->bone); if (only >= 0) { const FvXf *w = &k->b[only].w; fx_inv(w, v->p, v->p); fx_inv_dir(w, v->n, v->n); fx_inv_dir(w, v->t, v->t); } }
                    o->ix[o->ni++] = to[a];
                }
                left -= 3;
            }
            free(to);
        }
    }
}
static void fdl_box(const FvLod *l, float *lo, float *hi) { for (int i = 0; i < l->n; i++) for (uint32_t v = 0; v < l->g[i].nv; v++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], l->g[i].v[v].p[k]); hi[k] = fmaxf(hi[k], l->g[i].v[v].p[k]); } }
static size_t fd_at(size_t *cur, size_t n, size_t al) { *cur = (*cur + al - 1) & ~(al - 1); const size_t a = *cur; *cur += n; return a; }
/* os pontos de uma geometria no formato que o material dela pede */
static void fd_verts(FrOut *r, int b, size_t at, const FvGeo *g, const FvUse *u, const FvMat *m, int skinned) {
    const char *f = u->s->fmt; int uv = 0; for (const char *c = f; *c; c++) uv += *c >= '0' && *c <= '2'; const int tan = strchr(f, 'T') != NULL, two = strchr(f, 'c') != NULL, lamp = !strncmp(u->s->name, "vehicle", 7) && strstr(u->s->name, "emissive");      /* alfa da cor = qual luz do carro acende (0 = sempre acesa) */
    const size_t st = 12 + (skinned ? 8 : 0) + 12 + (two ? 8 : 4) + 8 * (size_t)uv + (tan ? 16 : 0); const uint32_t fl = 1u | (skinned ? 6u : 0) | 8u | 16u | (two ? 32u : 0) | ((1u << uv) - 1) << 6 | (tan ? 1u << 14 : 0);
    const int d = fr_new(r, st * g->nv, 0), vb = fr_new(r, 0x80, 0), df = fr_new(r, 16, 0), ib = fr_new(r, 0x60, 0), id = fr_new(r, 2 * (size_t)g->ni, 0); uint8_t *o = r->b[d].p, *q = r->b[id].p;
    for (uint32_t i = 0; i < g->nv; i++) {
        const FvVx *v = &g->v[i]; memcpy(o, v->p, 12); o += 12; if (skinned) { if (g->w) memcpy(o, g->w[i], 8); else { o[2] = 255; o[6] = g->bone[i]; } o += 8; } memcpy(o, v->n, 12); o += 12;
        o[0] = o[1] = 255; o[2] = 255; o[3] = (uint8_t)(m->light || lamp ? m->light : 255); if (two) { o[1] = 128; o[2] = 0; o += 4; } o += 4;      /* pessoa: luz fixa na primeira cor; vento e suor (a segunda) em zero */
        for (int k = 0; k < uv; k++) { memcpy(o, v->uv, 8); o += 8; } if (tan) { memcpy(o, v->t, 16); o += 16; }
    }
    for (uint32_t i = 0; i < g->ni; i++) { q[2 * i] = (uint8_t)g->ix[i]; q[2 * i + 1] = (uint8_t)(g->ix[i] >> 8); }
    fr_u32(r, df, 0, fl); fr_u16(r, df, 4, (unsigned)st); fr_u8(r, df, 7, (unsigned)__builtin_popcount(fl)); fr_u32(r, df, 8, 0x55996996u); fr_u32(r, df, 12, 0x77555555u);
    fr_head(r, vb, 1080153080); fr_u16(r, vb, 8, (unsigned)st); fr_ptr(r, vb, 0x10, d, 0); fr_u32(r, vb, 0x18, g->nv); fr_ptr(r, vb, 0x20, d, 0); fr_ptr(r, vb, 0x30, df, 0);
    fr_head(r, ib, 1080152408); fr_u32(r, ib, 8, g->ni); fr_ptr(r, ib, 0x10, id, 0);
    fr_ptr(r, b, at + 0x18, vb, 0); fr_ptr(r, b, at + 0x38, ib, 0); fr_u32(r, b, at + 0x58, g->ni); fr_u32(r, b, at + 0x5C, g->ni / 3); fr_u16(r, b, at + 0x60, g->nv); fr_u16(r, b, at + 0x62, 3); fr_u16(r, b, at + 0x70, (unsigned)st); fr_ptr(r, b, at + 0x78, d, 0);
}
/* os quatro niveis num bloco so (o jogo guarda o tamanho dele): por nivel, cabecalho da lista, ponteiro, modelo, materiais, caixas, geometrias */
static int fd_models(FrOut *r, int root, const FvLod *lod, const FvUse *u, const FvSrc *g, int bones, const float *dist) {
    const int b = fr_new(r, 16, 0), skinned = bones > 0; size_t cur = 0; int first = 1;
    for (int L = 0; L < 4; L++) {
        const FvLod *l = &lod[L]; fr_f(r, root, 0x70 + 4 * (size_t)L, dist ? dist[L] : 9998); if (!l->n) continue;
        const int n = l->n, nb = n > 1 ? n + 1 : 1; const size_t h = fd_at(&cur, 16, 16), pp = fd_at(&cur, 8, 8), m = fd_at(&cur, 0x30, 16), mp = fd_at(&cur, 2 * (size_t)n, 16), gp = fd_at(&cur, 8 * (size_t)n, 8), bx = fd_at(&cur, 32 * (size_t)nb, 16);
        fr_ptr(r, root, 0x50 + 8 * (size_t)L, b, h); if (first) fr_ptr(r, root, 0xA0, b, h); first = 0;
        fr_list(r, b, h, b, pp, 1); fr_ptr(r, b, pp, b, m);
        fr_u32(r, b, m, 1080101528); fr_u32(r, b, m + 4, 1); fr_list(r, b, m + 8, b, gp, n); fr_ptr(r, b, m + 0x18, b, bx); fr_ptr(r, b, m + 0x20, b, mp); fr_u8(r, b, m + 0x28, (unsigned)bones); fr_u8(r, b, m + 0x29, (unsigned)skinned); fr_u8(r, b, m + 0x2C, 0xFF); fr_u8(r, b, m + 0x2D, (unsigned)skinned); fr_u16(r, b, m + 0x2E, (unsigned)n);
        float alo[3] = {1e9f, 1e9f, 1e9f}, ahi[3] = {-1e9f, -1e9f, -1e9f}; fdl_box(l, alo, ahi); if (n > 1) { fr_v3(r, b, bx, alo); fr_v3(r, b, bx + 16, ahi); }
        for (int i = 0; i < n; i++) {
            const FvGeo *q = &l->g[i]; const size_t ge = fd_at(&cur, 0x98, 16); fr_u16(r, b, mp + 2 * (size_t)i, (unsigned)q->use); fr_ptr(r, b, gp + 8 * (size_t)i, b, ge);
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (uint32_t v = 0; v < q->nv; v++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], q->v[v].p[k]); hi[k] = fmaxf(hi[k], q->v[v].p[k]); } const size_t e = bx + 32 * (size_t)(n > 1 ? i + 1 : 0); fr_v3(r, b, e, lo); fr_v3(r, b, e + 16, hi);
            fr_u32(r, b, ge, 1080133528); fr_u32(r, b, ge + 4, 1); fd_verts(r, b, ge, q, &u[q->mat], &g->m[q->mat], skinned);
            if (skinned) { const size_t id = fd_at(&cur, 2 * (size_t)bones, 16); for (int k = 0; k < bones; k++) fr_u16(r, b, id + 2 * (size_t)k, (unsigned)k); fr_ptr(r, b, ge + 0x68, b, id); fr_u16(r, b, ge + 0x72, (unsigned)bones); }
        }
        unsigned bk = 0; for (int i = 0; i < n; i++) bk |= 1u << u[l->g[i].mat].s->bucket; fr_u32(r, root, 0x80 + 4 * (size_t)L, 0xFF00u | bk);      /* um bit por ordem de desenho; sem o bit, o vidro nao aparece */
    }
    fr_grow(r, b, cur); return (int)((cur + 15) / 16);
}
static void fd_base(FrOut *r, int root, const float *lo, const float *hi) {
    float c[3], d = 0; for (int k = 0; k < 3; k++) { c[k] = (lo[k] + hi[k]) / 2; d += (hi[k] - c[k]) * (hi[k] - c[k]); }
    fr_v3(r, root, 0x20, c); fr_f(r, root, 0x2C, sqrtf(d)); fr_v3w(r, root, 0x30, lo, 0x7f800001u); fr_v3w(r, root, 0x40, hi, 0x7f800001u);
}
/* so os materiais que alguem usa; use[m] = posicao dele no arquivo */
static int fd_shaders(FrOut *r, int root, const FvSrc *g, const FvUse *u, const int *use, int n) {
    const int s = fr_new(r, 0x40, 0), l = fr_new(r, 8 * (size_t)n, 0); size_t sz = 0x40 + 8 * (size_t)n; fr_head(r, s, 1080113136); fr_list(r, s, 0x10, l, 0, n);
    for (int m = 0; m < g->nm; m++) if (use[m] >= 0) { const int x = fr_new(r, 0x30, 0); fh_write(r, &u[m], x, 0); fr_ptr(r, l, 8 * (size_t)use[m], x, 0); sz += 0x30; }
    fr_u32(r, s, 0x30, (uint32_t)(sz / 16)); fr_ptr(r, root, 0x10, s, 0); return s;
}
static void fd_mat(FrOut *r, int b, size_t o, const FvXf *m, const float *w) { for (int i = 0; i < 4; i++) { fr_v3(r, b, o + 16 * (size_t)i, i < 3 ? m->r[i] : m->t); fr_f(r, b, o + 16 * (size_t)i + 12, w ? w[i] : 0); } }
static void fd_bind(FrOut *r, int d) { const FvXf id = fx_id(); fd_mat(r, d, 0xB0, &id, NULL); for (int i = 0; i < 4; i++) fr_u32(r, d, 0xBC + 16 * (size_t)i, FR_INF); fr_u16(r, d, 0x112, 1); }      /* parte de um .yft: matriz do desenho */
static void fx_quat(const FvXf *m, float *q) {      /* x y z w da matriz de linhas */
    const float (*r)[3] = m->r; const float t = r[0][0] + r[1][1] + r[2][2]; float s;
    if (t > 0) { s = sqrtf(t + 1) * 2; q[3] = s / 4; q[0] = (r[1][2] - r[2][1]) / s; q[1] = (r[2][0] - r[0][2]) / s; q[2] = (r[0][1] - r[1][0]) / s; return; }
    int i = r[1][1] > r[0][0]; if (r[2][2] > r[i][i]) i = 2; const int j = (i + 1) % 3, k = (i + 2) % 3; s = sqrtf(fmaxf(1e-12f, 1 + r[i][i] - r[j][j] - r[k][k])) * 2; q[i] = s / 4; q[j] = (r[i][j] + r[j][i]) / s; q[k] = (r[i][k] + r[k][i]) / s; q[3] = (r[j][k] - r[k][j]) / s;
}
static void fd_skeleton(FrOut *r, int root, const FvSkel *k) {
    static const int PR[] = {11, 29, 59, 107, 191, 331, 563}; int nb = 563; for (int i = 6; i >= 0; i--) if (PR[i] > k->n) nb = PR[i]; const int n = k->n; const size_t N = (size_t)n;
    const int s = fr_new(r, 0x70, 0), hb = fr_new(r, 8 * (size_t)nb, 0), bo = fr_new(r, 16 + 0x50 * N, 0), iv = fr_new(r, 64 * N, 0), lo = fr_new(r, 64 * N, 0), pa = fr_new(r, 2 * N, 0); int *chain = calloc((size_t)nb, sizeof *chain); if (!chain) abort(); for (int i = 0; i < nb; i++) chain[i] = -1;
    fr_head(r, s, 1080114336); fr_ptr(r, s, 0x10, hb, 0); fr_u16(r, s, 0x18, (unsigned)nb); fr_u16(r, s, 0x1A, (unsigned)n); fr_u32(r, s, 0x1C, 0x01000000); fr_ptr(r, s, 0x20, bo, 16); fr_ptr(r, s, 0x28, iv, 0); fr_ptr(r, s, 0x30, lo, 0); fr_ptr(r, s, 0x38, pa, 0); fr_u32(r, bo, 0, (uint32_t)n);
    uint8_t *sig = calloc(N, 44); if (!sig) abort();
    for (int i = 0; i < n; i++) {
        const FvBone *b = &k->b[i]; const size_t o = 16 + 0x50 * (size_t)i; float q[4]; fx_quat(&b->l, q); const float one[3] = {1, 1, 1}, ow[4] = {0, 4, -3, 0}; int sib = -1; for (int j = i + 1; j < n && sib < 0; j++) if (k->b[j].parent == b->parent) sib = j;
        for (int c = 0; c < 4; c++) fr_f(r, bo, o + 4 * (size_t)c, q[c]); fr_v3(r, bo, o + 0x10, b->l.t); fr_v3(r, bo, o + 0x20, one); fr_f(r, bo, o + 0x2C, 1); fr_u16(r, bo, o + 0x30, (unsigned)sib & 0xFFFF); fr_u16(r, bo, o + 0x32, (unsigned)b->parent & 0xFFFF); fr_ptr(r, bo, o + 0x38, fr_str(r, b->name), 0);
        fr_u16(r, bo, o + 0x40, (unsigned)b->flags); fr_u16(r, bo, o + 0x42, (unsigned)i); fr_u16(r, bo, o + 0x44, (unsigned)b->tag); fr_u16(r, bo, o + 0x46, (unsigned)i); fr_u16(r, pa, 2 * (size_t)i, (unsigned)b->parent & 0xFFFF);
        fd_mat(r, lo, 64 * (size_t)i, &b->l, ow); const FvXf id = fx_id(), inv = fx_rel(&id, &b->w); fd_mat(r, iv, 64 * (size_t)i, &inv, NULL);
        const int e = fr_new(r, 16, 0), h = b->tag % nb; fr_u32(r, e, 0, (uint32_t)b->tag); fr_u32(r, e, 4, (uint32_t)i); if (chain[h] < 0) fr_ptr(r, hb, 8 * (size_t)h, e, 0); else fr_ptr(r, chain[h], 8, e, 0); chain[h] = e;
        uint8_t *g = sig + 4 * (size_t)i, *t = sig + 4 * N + 40 * (size_t)i; g[0] = (uint8_t)b->tag; g[1] = (uint8_t)(b->tag >> 8); g[2] = (uint8_t)b->flags; g[3] = (uint8_t)(b->flags >> 8); memcpy(t, q, 16); memcpy(t + 16, b->l.t, 12); memcpy(t + 28, one, 12);
    }
    /* pares (osso, pai) por camadas de ate 4 ossos; cada camada completa 4 pares repetindo o ultimo */
    int nc = 0, *q = malloc((N + 1) * sizeof *q), qa = 0, qb = 0; if (!q) abort(); const int ch = fr_new(r, 16 * N, 0); q[qb++] = 0;
    while (qa < qb) { const int end = qb; int in = 0; uint32_t last[2] = {0, 0}; for (; qa < end; qa++) for (int j = 0; j < n; j++) if (k->b[j].parent == q[qa]) { q[qb++] = j; last[0] = (uint32_t)j; last[1] = (uint32_t)q[qa]; fr_u16(r, ch, 2 * (size_t)nc++, last[0]); fr_u16(r, ch, 2 * (size_t)nc++, last[1]); in = (in + 1) % 4; } while (in) { fr_u16(r, ch, 2 * (size_t)nc++, last[0]); fr_u16(r, ch, 2 * (size_t)nc++, last[1]); in = (in + 1) % 4; } }
    if (nc) fr_ptr(r, s, 0x40, ch, 0); fr_u32(r, s, 0x54, im_crc32(sig, 4 * N)); fr_u32(r, s, 0x58, im_crc32(sig, 44 * N)); fr_u32(r, s, 0x50, im_crc32(sig, 44 * N) ^ (uint32_t)n * 2654435761u); fr_u16(r, s, 0x5C, 1); fr_u16(r, s, 0x5E, (unsigned)n); fr_u16(r, s, 0x60, (unsigned)nc); free(q); free(sig); free(chain); fr_ptr(r, root, 0x18, s, 0);
    int nl = 0; for (int i = 0; i < n; i++) nl += k->b[i].lim; if (!nl) return;
    const int jo = fr_new(r, 0x40, 0), rl = fr_new(r, 0xC0 * (size_t)nl, 0); fr_head(r, jo, 1080130656); fr_ptr(r, jo, 0x10, rl, 0); fr_u16(r, jo, 0x30, (unsigned)nl); fr_u16(r, jo, 0x36, 1); nl = 0;
    for (int i = 0; i < n; i++) if (k->b[i].lim) { const size_t o = 0xC0 * (size_t)nl++; const double PI = 3.14159265; fr_u16(r, rl, o + 8, (unsigned)k->b[i].tag); fr_u32(r, rl, o + 12, 1); fr_u32(r, rl, o + 16, 3); fr_f(r, rl, o + 0x2C, 1); fr_f(r, rl, o + 0x40, 1); fr_f(r, rl, o + 0x50, -PI); fr_f(r, rl, o + 0x54, PI); fr_f(r, rl, o + 0x58, 1); fr_v3(r, rl, o + 0x5C, k->b[i].lo); fr_v3(r, rl, o + 0x68, k->b[i].hi); for (int j = 0; j < 6; j++) { fr_f(r, rl, o + 0x74 + 12 * (size_t)j, PI); fr_f(r, rl, o + 0x78 + 12 * (size_t)j, -PI); fr_f(r, rl, o + 0x7C + 12 * (size_t)j, PI); } fr_u32(r, rl, o + 0xBC, 0x100); }
    fr_ptr(r, root, 0x90, jo, 0);
}
