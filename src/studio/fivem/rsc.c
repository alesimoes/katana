/* ---------- studio/fivem/rsc.c: o recipiente dos arquivos do jogo (RSC7) ----------
 * Um arquivo e uma imagem de memoria: 16 bytes de cabecalho e, comprimidas com deflate, a memoria principal (enderecos 0x50000000) e a de
 * video (0x60000000), cada uma cortada em paginas de tamanhos fixos. Nenhum bloco atravessa uma pagina; o bloco raiz fica no comeco da primeira.
 * Quem escreve pede blocos (fr_new), poe valores (fr_u32, fr_f...) e ponteiros (fr_ptr) sem saber enderecos; fr_save arruma as paginas. */
#define FR_SYS 0x50000000u
#define FR_GFX 0x60000000u
#define FR_NAN 0x7fc00001u      /* preenchimento que o formato usa no quarto numero de alguns vetores */
#define FR_INF 0x7f800001u
typedef struct { uint8_t *p; size_t n, at; int gfx, page; } FrBlk;
typedef struct { int b, tb; size_t off, toff; } FrFix;
typedef struct { FrBlk *b; FrFix *x; int nb, cb, nx, cx; } FrOut;
static int fr_new(FrOut *r, size_t n, int gfx) {
    if (r->nb == r->cb) { r->cb = r->cb * 2 + 64; r->b = realloc(r->b, (size_t)r->cb * sizeof *r->b); if (!r->b) abort(); }
    n = n ? (n + 15) & ~(size_t)15 : 16; FrBlk *b = &r->b[r->nb]; memset(b, 0, sizeof *b); b->n = n; b->gfx = gfx; b->p = calloc(1, n); if (!b->p) abort();
    return r->nb++;
}
static void fr_grow(FrOut *r, int b, size_t n) { FrBlk *k = &r->b[b]; n = (n + 15) & ~(size_t)15; if (n <= k->n) return; k->p = realloc(k->p, n); if (!k->p) abort(); memset(k->p + k->n, 0, n - k->n); k->n = n; }
static void fr_put(FrOut *r, int b, size_t o, const void *p, size_t n) { if (o + n > r->b[b].n) fr_grow(r, b, o + n > r->b[b].n * 2 ? o + n : r->b[b].n * 2); if (n) memcpy(r->b[b].p + o, p, n); }
static void fr_u8(FrOut *r, int b, size_t o, unsigned v) { const uint8_t c = (uint8_t)v; fr_put(r, b, o, &c, 1); }
static void fr_u16(FrOut *r, int b, size_t o, unsigned v) { const uint8_t c[2] = {(uint8_t)v, (uint8_t)(v >> 8)}; fr_put(r, b, o, c, 2); }
static void fr_u32(FrOut *r, int b, size_t o, uint32_t v) { const uint8_t c[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)}; fr_put(r, b, o, c, 4); }
static void fr_f(FrOut *r, int b, size_t o, double v) { const float f = (float)v; uint32_t u; memcpy(&u, &f, 4); fr_u32(r, b, o, u); }
static void fr_v3(FrOut *r, int b, size_t o, const float *v) { for (int i = 0; i < 3; i++) fr_f(r, b, o + 4 * (size_t)i, v[i]); }
static void fr_v3w(FrOut *r, int b, size_t o, const float *v, uint32_t w) { fr_v3(r, b, o, v); fr_u32(r, b, o + 12, w); }
static void fr_ptr(FrOut *r, int b, size_t o, int tb, size_t toff) {
    if (tb < 0) return;
    if (r->nx == r->cx) { r->cx = r->cx * 2 + 64; r->x = realloc(r->x, (size_t)r->cx * sizeof *r->x); if (!r->x) abort(); }
    if (o + 8 > r->b[b].n) fr_grow(r, b, o + 8);
    r->x[r->nx++] = (FrFix){b, tb, o, toff};
}
static void fr_list(FrOut *r, int b, size_t o, int tb, size_t toff, int n) { if (n) fr_ptr(r, b, o, tb, toff); fr_u16(r, b, o + 8, (unsigned)n); fr_u16(r, b, o + 10, (unsigned)n); }      /* ponteiro, usados, capacidade */
static int fr_str(FrOut *r, const char *s) { const int b = fr_new(r, strlen(s) + 1, 0); fr_put(r, b, 0, s, strlen(s)); return b; }
static void fr_head(FrOut *r, int b, uint32_t vft) { fr_u32(r, b, 0, vft); fr_u32(r, b, 4, 1); }
static void fr_free(FrOut *r) { for (int i = 0; i < r->nb; i++) free(r->b[i].p); free(r->b); free(r->x); memset(r, 0, sizeof *r); }
static uint32_t fr_hash(const char *s) {      /* o resumo de 32 bits que o jogo usa para nomes, sem diferenca de maiusculas */
    uint32_t h = 0; for (; *s; s++) { h += (uint8_t)tolower((unsigned char)*s); h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; return h + (h << 15);
}
/* paginas: nove tamanhos, em unidades de 0x200 << shift, com um maximo de cada */
static const int FR_UNIT[9] = {256, 128, 64, 32, 16, 8, 4, 2, 1}, FR_MAX[9] = {1, 3, 15, 63, 127, 1, 1, 1, 1}, FR_BIT[9] = {4, 5, 7, 11, 17, 24, 25, 26, 27};
typedef struct { int cls, id; size_t used, base; } FrPg;
static const FrOut *fr_cmp_r;
static int fr_cmp(const void *a, const void *b) { const int x = *(const int *)a, y = *(const int *)b; const size_t p = fr_cmp_r->b[x].n, q = fr_cmp_r->b[y].n; return p != q ? (p < q ? 1 : -1) : x - y; }
static int fr_cmp_pg(const void *a, const void *b) { const FrPg *x = a, *y = b; return x->cls != y->cls ? x->cls - y->cls : x->id - y->id; }
static int fr_pack(FrOut *r, const int *ids, int n, int root, int shift, int maxpg, FrPg *pg, uint32_t *flags, size_t *total) {
    const size_t u = (size_t)0x200 << shift; int cnt[9] = {0}, np = 0, big = 1; size_t left = 0;
    for (int i = 0; i < n; i++) left += r->b[ids[i]].n;
    for (int q = -1; q < n; q++) {
        const int id = q < 0 ? root : ids[q]; if (id < 0 || (q >= 0 && id == root)) continue;
        const size_t s = r->b[id].n; int k = 0; while (k < np && pg[k].used + s > u * (size_t)FR_UNIT[pg[k].cls]) k++;
        if (k == np) {
            const size_t want = np ? s : s > r->b[ids[0]].n ? s : r->b[ids[0]].n; int c = 4;
            while (c > 0 && (want > u * (size_t)FR_UNIT[c] || (left > u * (size_t)FR_UNIT[c] * 24 && c > (np ? pg[0].cls : 0)))) c--;      /* muito por guardar: pagina maior */
            if (want > u * (size_t)FR_UNIT[c]) return 0;
            if (np && c < pg[0].cls) c = pg[0].cls;
            if (cnt[c] >= FR_MAX[c]) { int d = c + 1; while (d <= 4 && (want > u * (size_t)FR_UNIT[d] || cnt[d] >= FR_MAX[d])) d++; if (d > 4) { d = c - 1; while (d >= 0 && (cnt[d] >= FR_MAX[d] || (np && d < pg[0].cls))) d--; } if (d < 0 || d > 4) return 0; c = d; }
            if (np >= maxpg) return 0;
            cnt[c]++; pg[np] = (FrPg){c, np, 0, 0}; np++;
        }
        r->b[id].page = k; r->b[id].at = pg[k].used; pg[k].used += s; left -= s;
    }
    for (int k = np - 1; k > 0; k--) for (int c = 8; c > pg[k].cls; c--) if (pg[k].used <= u * (size_t)FR_UNIT[c] && cnt[c] < FR_MAX[c]) { cnt[pg[k].cls]--; cnt[c]++; pg[k].cls = c; break; }      /* sobras: pagina menor */
    qsort(pg, (size_t)np, sizeof *pg, fr_cmp_pg); size_t at = 0; int where[128]; (void)big;
    for (int k = 0; k < np; k++) { pg[k].base = at; at += u * (size_t)FR_UNIT[pg[k].cls]; where[pg[k].id] = k; }
    for (int i = 0; i < n; i++) r->b[ids[i]].at += pg[where[r->b[ids[i]].page]].base;
    *flags = (uint32_t)shift; for (int c = 0; c < 9; c++) *flags |= (uint32_t)cnt[c] << FR_BIT[c];
    *total = at; return np;
}
/* tenta cada tamanho de base das paginas e fica com o que ocupa menos memoria; 0 = nao cabe em nenhum */
static int fr_arrange(FrOut *r, int g, FrPg *pg, uint32_t *flags, size_t *total) {
    int *ids = malloc(((size_t)r->nb + 1) * sizeof *ids), n = 0, best = -1, np = 0; size_t least = 0; if (!ids) abort(); for (int i = 0; i < r->nb; i++) if (r->b[i].gfx == g) ids[n++] = i;
    fr_cmp_r = r; qsort(ids, (size_t)n, sizeof *ids, fr_cmp); const int root = !n ? 0 : g ? ids[0] : 0;
    for (int sh = 0; n && sh < 11; sh++) if (fr_pack(r, ids, n, root, sh, 64, pg, flags, total) && (best < 0 || *total < least)) { best = sh; least = *total; }
    if (best >= 0) np = fr_pack(r, ids, n, root, best, 64, pg, flags, total);
    free(ids); return np;
}
/* o bloco 0 e a raiz. Devolve o tamanho do arquivo, ou 0 se nao coube no formato */
static size_t fr_save(FrOut *r, int ver, const char *path, char *err, size_t cap) {
    const int map = fr_new(r, 16 + 8 * 128, 0); fr_ptr(r, 0, 8, map, 0);
    int np[2] = {0, 0}; FrPg pg[128]; uint32_t fl[2] = {0, 0}; size_t tot[2] = {0, 0};
    for (int g = 0; g < 2; g++) {
        int n = 0; for (int i = 0; i < r->nb; i++) n += r->b[i].gfx == g;
        if (n && !(np[g] = fr_arrange(r, g, pg, &fl[g], &tot[g]))) { snprintf(err, cap, "the contents do not fit in the pages of the format"); return 0; }
    }
    fr_u8(r, map, 8, (unsigned)np[0]); fr_u8(r, map, 9, (unsigned)np[1]);
    uint8_t *m = calloc(1, tot[0] + tot[1] + 1); if (!m) abort();
    for (int i = 0; i < r->nx; i++) { const FrFix *x = &r->x[i]; const FrBlk *t = &r->b[x->tb]; const uint64_t a = (t->gfx ? FR_GFX : FR_SYS) + t->at + x->toff; fr_u32(r, x->b, x->off, (uint32_t)a); fr_u32(r, x->b, x->off + 4, 0); }
    for (int i = 0; i < r->nb; i++) memcpy(m + (r->b[i].gfx ? tot[0] : 0) + r->b[i].at, r->b[i].p, r->b[i].n);
    fl[0] |= (uint32_t)(ver >> 4 & 15) << 28; fl[1] |= (uint32_t)(ver & 15) << 28;
    CyBuf o = {0}; const uint32_t h[3] = {(uint32_t)ver, fl[0], fl[1]}; cy_add(&o, "RSC7", 4); for (int i = 0; i < 3; i++) for (int k = 0; k < 4; k++) cy_put(&o, h[i] >> 8 * k & 255);
    cy_deflate(&o, m, tot[0] + tot[1]); free(m); const size_t n = o.n; const int ok = stu_save(path, o.p, n); cy_free(&o);
    if (!ok) { snprintf(err, cap, "cannot be written"); return 0; }
    return n;
}

/* ---- leitura: todo acesso passa por fi_at, que devolve NULL para um endereco fora do arquivo ---- */
typedef struct { uint8_t *m; size_t sys, gfx, end[2][512]; int np[2], ver, bad, cross; } FrIn;
static void fi_pages(FrIn *r, int g, uint32_t f) {      /* onde cada pagina acaba */
    size_t at = 0; for (int c = 0; c < 9; c++) for (int i = 0; i < (int)(f >> FR_BIT[c] & (uint32_t)FR_MAX[c]) && r->np[g] < 512; i++) { at += ((size_t)0x200 << (f & 15)) * (size_t)FR_UNIT[c]; r->end[g][r->np[g]++] = at; }
}
static void fi_whole(FrIn *r, int g, size_t a, size_t n) { for (int i = 0; n && i < r->np[g]; i++) if (a < r->end[g][i]) { r->cross += a + n > r->end[g][i]; return; } }      /* o jogo carrega cada pagina num lugar: um bloco partido em duas se perde */
static const uint8_t *fi_at(FrIn *r, uint64_t a, size_t n) {
    if (a >= FR_SYS && a - FR_SYS <= r->sys && n <= r->sys - (a - FR_SYS)) { fi_whole(r, 0, a - FR_SYS, n); return r->m + (a - FR_SYS); }
    if (a >= FR_GFX && a - FR_GFX <= r->gfx && n <= r->gfx - (a - FR_GFX)) { fi_whole(r, 1, a - FR_GFX, n); return r->m + r->sys + (a - FR_GFX); }
    r->bad++; return NULL;
}
static unsigned fi_u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint64_t fi_u64(const uint8_t *p) { return sg_u32(p) | (uint64_t)sg_u32(p + 4) << 32; }
static void fi_name(FrIn *r, uint64_t a, char *o, size_t cap) { size_t n = 0; if (a) { const uint8_t *c; while (n + 1 < cap && (c = fi_at(r, a + n, 1)) && *c) o[n++] = *c >= 32 && *c < 127 ? (char)*c : '?'; } o[n] = 0; }
static int fi_open(const char *path, FrIn *r, char *err, size_t cap) {
    memset(r, 0, sizeof *r); size_t n = 0, used = 0; char *f = stu_slurp(path, &n); if (!f) { snprintf(err, cap, "cannot be read"); return 0; }
    const uint8_t *b = (const uint8_t *)f; if (n < 17 || memcmp(b, "RSC7", 4)) { free(f); snprintf(err, cap, "has no RSC7 header"); return 0; }
    r->ver = (int)sg_u32(b + 4); r->sys = (size_t)fv_rsc(sg_u32(b + 8)); r->gfx = (size_t)fv_rsc(sg_u32(b + 12)); fi_pages(r, 0, sg_u32(b + 8)); fi_pages(r, 1, sg_u32(b + 12)); CyBuf o = {0};
    const int ok = cy_inflate(&o, b + 16, n - 16, &used); free(f);
    if (!ok || o.n != r->sys + r->gfx || !r->sys) { snprintf(err, cap, ok ? "holds %zu bytes and the header says %zu" : "is cut or damaged (deflate)", o.n, r->sys + r->gfx); cy_free(&o); return 0; }
    r->m = o.p; return 1;
}
static void fi_free(FrIn *r) { free(r->m); r->m = NULL; }
