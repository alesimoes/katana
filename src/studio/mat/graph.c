/* ---------- studio/mat/graph.c: o grafo de textura ----------
 * Texto, uma linha por no:   nome = operacao entradas chave=valor      // comentario
 * Entrada: nome de um no de cima, numero, ou cor #rrggbb. $x e trocado pelo valor de `param x valor`, que o pedido pode mudar.
 * `set chave=valor` da as propriedades do material. Saidas pelo nome: albedo height rough metal ao emissive opacity.
 * Cor fica em sRGB dentro do grafo (e como se escolhe cor); o resto e valor linear 0..1. */
static inline void mtl_get3(const MtlBuf *b, size_t i, float *c) { for (int k = 0; k < 3; k++) c[k] = mtl_at(b, i, k); }
static int mtl_maxch(const MtlJob *j) { int c = 1; for (int i = 0; i < j->nin; i++) if (j->in[i]->ch == 3) c = 3; return c; }
#define MTL_IDX ((size_t)y * (size_t)j->w + (size_t)x)

enum { MB_ADD, MB_SUB, MB_MUL, MB_MIN, MB_MAX, MB_SCREEN, MB_OVERLAY, MB_DIFF };
static void op_bin_prep(MtlJob *j) {
    static const char *const N[] = { "add", "sub", "mul", "min", "max", "screen", "overlay", "diff" };
    for (int i = 0; i < 8; i++) if (!strcmp(j->n->op, N[i])) j->i[0] = i;
    j->o->ch = mtl_maxch(j);
}
static void op_bin_row(MtlJob *j, int y0, int y1) {
    const int ch = j->o->ch, op = j->i[0];
    MTL_EACH(j) for (int c = 0; c < ch; c++) {
        const size_t i = MTL_IDX; float a = mtl_at(j->in[0], i, c);
        for (int k = 1; k < j->nin; k++) {
            const float b = mtl_at(j->in[k], i, c);
            a = op == MB_ADD ? a + b : op == MB_SUB ? a - b : op == MB_MUL ? a * b : op == MB_MIN ? fminf(a, b) : op == MB_MAX ? fmaxf(a, b) : op == MB_SCREEN ? 1 - (1 - a) * (1 - b) : op == MB_DIFF ? fabsf(a - b) : a < 0.5f ? 2 * a * b : 1 - 2 * (1 - a) * (1 - b);
        }
        j->o->p[i * (size_t)ch + (size_t)c] = a;
    }
}
static void op_mix_prep(MtlJob *j) { j->o->ch = j->in[0]->ch == 3 || j->in[1]->ch == 3 ? 3 : 1; j->k[0] = mtl_kf(j->n, "amount", 1, 0, 1); }
static void op_mix_row(MtlJob *j, int y0, int y1) {
    const int ch = j->o->ch;
    MTL_EACH(j) { const size_t i = MTL_IDX; const float t = mtl_sat(mtl_at(j->in[2], i, 0)) * (float)j->k[0]; for (int c = 0; c < ch; c++) j->o->p[i * (size_t)ch + (size_t)c] = mtl_at(j->in[0], i, c) * (1 - t) + mtl_at(j->in[1], i, c) * t; }
}
static void op_map_prep(MtlJob *j) {      /* levels, smooth, pow, clamp, inv, scale/offset: um valor entra, um sai */
    static const char *const N[] = { "levels", "smooth", "pow", "inv", "band" }; const MtlNode *n = j->n;
    for (int i = 0; i < 5; i++) if (!strcmp(n->op, N[i])) j->i[0] = i;
    j->o->ch = j->in[0]->ch;
    j->k[0] = mtl_kf(n, "lo", 0, -4, 4); j->k[1] = mtl_kf(n, "hi", 1, -4, 4); j->k[2] = mtl_kf(n, "to0", 0, -4, 4); j->k[3] = mtl_kf(n, "to1", 1, -4, 4); j->k[4] = mtl_kf(n, "exp", 2, 0.01, 50); j->k[5] = mtl_kf(n, "at", 0.5, -1, 2); j->k[6] = mtl_kf(n, "width", 0.1, 0.0001, 2);
    if (j->i[0] < 2 && j->k[1] <= j->k[0]) { mtl_fail("line %d of the graph: hi must be larger than lo", n->line); mtl_next("write lo=0 hi=1"); }
}
static void op_map_row(MtlJob *j, int y0, int y1) {
    const int ch = j->o->ch; const double *k = j->k;
    MTL_EACH(j) for (int c = 0; c < ch; c++) {
        const size_t i = MTL_IDX; const double a = mtl_at(j->in[0], i, c); double r;
        if (j->i[0] == 0) r = k[2] + (k[3] - k[2]) * mtl_sat((float)((a - k[0]) / (k[1] - k[0])));
        else if (j->i[0] == 1) r = k[2] + (k[3] - k[2]) * mtl_smooth(k[0], k[1], a);
        else if (j->i[0] == 2) r = pow(a < 0 ? 0 : a, k[4]);
        else if (j->i[0] == 3) r = 1 - a;
        else r = 1 - mtl_smooth(0, k[6], fabs(a - k[5]));
        j->o->p[i * (size_t)ch + (size_t)c] = (float)r;
    }
}
/* estica o valor entre os percentis 1 e 99 para 0..1 */
static void op_norm_prep(MtlJob *j) {
    const MtlBuf *b = j->in[0]; const size_t n = b->one ? 1 : (size_t)j->w * (size_t)j->h; float lo = 1e9f, hi = -1e9f; j->k[1] = 1;
    for (size_t i = 0; i < n; i++) { const float v = mtl_at(b, i, 0); if (v < lo) lo = v; if (v > hi) hi = v; }
    if (hi - lo < 1e-9f) return;
    uint32_t *H = mtl_alloc(4096 * sizeof *H); for (size_t i = 0; i < n; i++) H[(int)((mtl_at(b, i, 0) - lo) / (hi - lo) * 4095)]++;
    const double cut = mtl_kf(j->n, "cut", 0.01, 0, 0.4) * (double)n; double s = 0; int a = 0, z = 4095;
    while (a < 4095 && (s += H[a]) <= cut) a++;
    for (s = 0; z > a + 1 && (s += H[z]) <= cut; ) z--;
    j->k[0] = lo + (hi - lo) * a / 4095.0; j->k[1] = lo + (hi - lo) * z / 4095.0; mtl_free(H);
}
static void op_norm_row(MtlJob *j, int y0, int y1) { MTL_EACH(j) j->o->p[MTL_IDX] = mtl_sat((float)((mtl_at(j->in[0], MTL_IDX, 0) - j->k[0]) / (j->k[1] - j->k[0]))); }
static int mtl_color(const char *s, float *c) {
    if (*s != '#' || strspn(s + 1, "0123456789abcdefABCDEF") != 6 || s[7]) return 0;
    const unsigned long v = strtoul(s + 1, NULL, 16); c[0] = (float)(v >> 16) / 255; c[1] = (float)(v >> 8 & 255) / 255; c[2] = (float)(v & 255) / 255; return 1;
}
/* ramp x 0:#112233 0.5:#445566 1:#778899 */
static void op_ramp_prep(MtlJob *j) {
    j->o->ch = 3; const char *p = j->n->text; float *t = j->aux = mtl_alloc(64 * 4 * sizeof(float)); int n = 0;
    while (p && *p && n < 64) {
        while (*p == ' ' || *p == '\t') p++;
        char w[40]; const size_t l = strcspn(p, " \t"); if (l >= sizeof w) break;
        memcpy(w, p, l); w[l] = 0; p += l; char *c = strchr(w, ':');
        if (!c || !isdigit((unsigned char)w[0])) continue;
        if (!mtl_color(c + 1, t + n * 4 + 1)) { mtl_fail("line %d of the graph: %s is not position:#rrggbb", j->n->line, w); mtl_next("write 0:#332211 1:#ccbbaa"); return; }
        t[n * 4] = strtof(w, NULL); if (n && t[n * 4] < t[n * 4 - 4]) { mtl_fail("line %d of the graph: the positions of a ramp must grow", j->n->line); mtl_next("write 0:#332211 1:#ccbbaa"); return; }
        n++;
    }
    if (n < 2) { mtl_fail("line %d of the graph: a ramp needs two or more colours", j->n->line); mtl_next("write 0:#332211 1:#ccbbaa"); }
    j->i[0] = n;
}
static void op_ramp_row(MtlJob *j, int y0, int y1) {
    const float *t = j->aux; const int n = j->i[0];
    MTL_EACH(j) {
        const size_t i = MTL_IDX; const float v = mtl_at(j->in[0], i, 0); int k = 0; while (k < n - 2 && v > t[(k + 1) * 4]) k++;
        const float a = t[k * 4], b = t[k * 4 + 4], f = b > a ? mtl_sat((v - a) / (b - a)) : v >= b;
        for (int c = 0; c < 3; c++) j->o->p[i * 3 + (size_t)c] = t[k * 4 + 1 + c] * (1 - f) + t[k * 4 + 5 + c] * f;
    }
}
/* muda a cor: brilho multiplica, sat multiplica, tint soma por canal; uma segunda entrada varia o brilho: 1 + vary*(b-0.5) */
static void op_tone_prep(MtlJob *j) { j->o->ch = 3; j->k[0] = mtl_kf(j->n, "bright", 1, 0, 4); j->k[1] = mtl_kf(j->n, "sat", 1, 0, 4); j->k[2] = mtl_kf(j->n, "vary", 0.3, -3, 3); j->k[3] = mtl_kf(j->n, "warm", 0, -1, 1); }
static void op_tone_row(MtlJob *j, int y0, int y1) {
    MTL_EACH(j) { const size_t i = MTL_IDX; float c[3]; mtl_get3(j->in[0], i, c); const float g = c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f, m = (float)(j->k[0] * (j->nin > 1 ? 1 + j->k[2] * (mtl_at(j->in[1], i, 0) - 0.5) : 1));
        const float q = (float)j->k[3] * (j->nin > 1 ? 2 * mtl_at(j->in[1], i, 0) - 1 : 1);
        for (int k = 0; k < 3; k++) j->o->p[i * 3 + (size_t)k] = mtl_sat((g + (c[k] - g) * (float)j->k[1]) * m * (1 + (k == 0 ? q : k == 2 ? -q : 0) * 0.3f)); }
}
static void op_gray_prep(MtlJob *j) { (void)j; }
static void op_gray_row(MtlJob *j, int y0, int y1) { MTL_EACH(j) { float c[3]; mtl_get3(j->in[0], MTL_IDX, c); j->o->p[MTL_IDX] = c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f; } }

static void mtl_fill(MtlBuf *d, const MtlBuf *s) { for (size_t i = 0, n = (size_t)d->w * (size_t)d->h; i < n; i++) for (int c = 0; c < d->ch; c++) d->p[i * (size_t)d->ch + (size_t)c] = mtl_at(s, i, c); }
static void mtl_need(MtlJob *j) { j->o->ch = j->in[0]->ch; mtl_free(j->o->p); mtl_bnew(j->o, j->w, j->h, j->o->ch); }
static void op_blur_prep(MtlJob *j) { const double r = mtl_kf(j->n, "r", 0.01, 0, 0.5); mtl_need(j); mtl_fill(j->o, j->in[0]); mtl_blur(j->o, r * j->w, 0); j->i[9] = 1; }
static void op_warp_prep(MtlJob *j) { j->o->ch = j->in[0]->ch; j->k[0] = mtl_kf(j->n, "amount", 0.03, -2, 2); }
static void op_warp_row(MtlJob *j, int y0, int y1) {
    const int ch = j->o->ch; const MtlBuf *b = j->in[j->nin > 2 ? 2 : 1];
    MTL_EACH(j) { const size_t i = MTL_IDX; const double dx = j->k[0] * (mtl_at(j->in[1], i, 0) - 0.5) * j->w, dy = j->nin > 2 ? j->k[0] * (mtl_at(b, i, 0) - 0.5) * j->h : 0;
        for (int c = 0; c < ch; c++) j->o->p[i * (size_t)ch + (size_t)c] = mtl_bil(j->in[0], x + dx, y + dy, c); }
}
static void op_tile_prep(MtlJob *j) { j->o->ch = j->in[0]->ch; const int n = mtl_ki(j->n, "n", 2, 1, 64); j->i[0] = mtl_ki(j->n, "nx", n, 1, 64); j->i[1] = mtl_ki(j->n, "ny", n, 1, 64); }
static void op_tile_row(MtlJob *j, int y0, int y1) { const int ch = j->o->ch; MTL_EACH(j) for (int c = 0; c < ch; c++) j->o->p[MTL_IDX * (size_t)ch + (size_t)c] = mtl_bil(j->in[0], (x + 0.5) * j->i[0] - 0.5, (y + 0.5) * j->i[1] - 0.5, c); }
/* relevo contra a sua media: >0.5 nas quinas altas, <0.5 nos cantos fundos. E onde a tinta gasta e onde a sujeira junta */
static void op_curv_prep(MtlJob *j) {
    const double r = mtl_kf(j->n, "r", 0.01, 0.0005, 0.5), g = mtl_kf(j->n, "gain", 4, 0, 200); const MtlBuf *a = j->in[0]; mtl_need(j); mtl_fill(j->o, a); mtl_blur(j->o, r * j->w, 0);
    for (size_t i = 0, n = (size_t)j->w * (size_t)j->h; i < n; i++) j->o->p[i] = mtl_sat((float)(0.5 + g * (mtl_at(a, i, 0) - j->o->p[i])));
    j->i[9] = 1;
}
/* cor da pele pelos pigmentos: melanina na epiderme (absorcao medida, ~lambda^-3.33) sobre a derme com sangue (reflexao difusa de
 * Kubelka-Munk). Entradas 0..1: melanin, blood. O fundo no azul (bilirrubina, caroteno) foi ajustado a olho. */
static void op_skin_prep(MtlJob *j) { j->o->ch = 3; }
static void op_skin_row(MtlJob *j, int y0, int y1) {
    static const double MEL[3] = { 31.5, 55.3, 85.3 }, HB[3] = { 0.45, 21, 15 }, SC[3] = { 1.7, 2.3, 2.7 }, BG[3] = { 0.03, 0.06, 0.55 };      /* por mm, em 630, 532 e 467 nm */
    MTL_EACH(j) {
        const size_t i = MTL_IDX; const double m = mtl_sat(mtl_at(j->in[0], i, 0)), b = mtl_sat(mtl_at(j->in[1], i, 0));
        for (int c = 0; c < 3; c++) {
            const double T = exp(-2 * 0.06 * (0.012 + 0.36 * m * m) * MEL[c]), q = 2.67 * (BG[c] + HB[c] * (0.001 + 0.02 * b)) / SC[c], R = 1 + q - sqrt(q * q + 2 * q);
            j->o->p[i * 3 + (size_t)c] = mtl_srgb((float)(T * R));
        }
    }
}
/* imagem de fora (arquivo), ja sem emenda, no grafo: a imagem do pedido, nao um caminho escrito no grafo */
static MtlBuf g_mtl_photo;
static void op_photo_prep(MtlJob *j) { j->o->ch = 3; if (!g_mtl_photo.p) { mtl_fail("line %d of the graph: photo needs a picture in the request", j->n->line); mtl_next("add \"image\":\"file.png\""); } }
static void op_photo_row(MtlJob *j, int y0, int y1) {      /* media dos pontos cobertos: diminuir uma foto grande nao pode chiar */
    const MtlBuf *p = &g_mtl_photo; const double kx = (double)p->w / j->w, ky = (double)p->h / j->h; const int nx = kx > 1 ? (int)ceil(kx) : 1, ny = ky > 1 ? (int)ceil(ky) : 1;
    MTL_EACH(j) for (int c = 0; c < 3; c++) { double s = 0; for (int b = 0; b < ny; b++) for (int a = 0; a < nx; a++) s += mtl_bil(p, (x + (a + 0.5) / nx) * kx - 0.5, (y + (b + 0.5) / ny) * ky - 0.5, c); j->o->p[MTL_IDX * 3 + (size_t)c] = (float)(s / (nx * ny)); }
}

typedef struct { const char *name; int nmin, nmax; void (*prep)(MtlJob *); void (*row)(MtlJob *, int, int); const char *use; } MtlOp;
static const MtlOp g_mtl_ops[] = {
    {"noise", 0, 2, op_noise_prep, op_noise_row, "[a b] scale= (or sx= sy=) octaves= gain= type=fbm|ridged|billow warp="},
    {"white", 0, 0, op_white_prep, op_white_row, "one random value per pixel"},
    {"cells", 0, 2, op_cells_prep, op_cells_row, "[a b] scale= sx= sy= jitter= out=f1|edge|id|cone warp="},
    {"bricks", 0, 2, op_bricks_prep, op_bricks_row, "[a b] cols= rows= gap= bevel= round= shift=0.5|random dir=h|v out=height|id|u|v warp="},
    {"weave", 0, 2, op_weave_prep, op_weave_row, "[a b] scale= sx= sy= pattern=plain|twill|denim|satin width= twist= wave= out=height|id|warp|along warp="},
    {"knit", 0, 2, op_knit_prep, op_knit_row, "[a b] scale= sx= sy= out=height|id|fiber warp="},
    {"wood", 0, 2, op_wood_prep, op_wood_row, "[a b] boards= rings= wobble= depth= out=ring|late|id|u warp="},
    {"wave", 0, 2, op_wave_prep, op_wave_row, "[a b] fx= fy= shape=sin|saw|tri|round warp="},
    {"uv", 0, 0, op_uv_prep, op_uv_row, "axis=u|v"},
    {"strands", 0, 1, op_strands_prep, op_strands_row, "[field] count= length= width= angle= spread= curl= turn= taper= layers= out=height|id|along|mask|across wrapy=yes|no"},
    {"scatter", 0, 0, op_scatter_prep, op_scatter_row, "shape=pebble|leaf|chip|disc|blade count= size= vary= aspect= angle= spread= layers= out=height|id|mask|vein|along"},
    {"add", 2, 6, op_bin_prep, op_bin_row, "a b ..."}, {"sub", 2, 6, op_bin_prep, op_bin_row, "a b ..."}, {"mul", 2, 6, op_bin_prep, op_bin_row, "a b ..."},
    {"min", 2, 6, op_bin_prep, op_bin_row, "a b ..."}, {"max", 2, 6, op_bin_prep, op_bin_row, "a b ..."}, {"screen", 2, 6, op_bin_prep, op_bin_row, "a b ..."},
    {"overlay", 2, 6, op_bin_prep, op_bin_row, "a b ..."}, {"diff", 2, 2, op_bin_prep, op_bin_row, "a b"},
    {"mix", 3, 3, op_mix_prep, op_mix_row, "a b mask amount="},
    {"levels", 1, 1, op_map_prep, op_map_row, "x lo= hi= to0= to1="}, {"smooth", 1, 1, op_map_prep, op_map_row, "x lo= hi= to0= to1="},
    {"pow", 1, 1, op_map_prep, op_map_row, "x exp="}, {"inv", 1, 1, op_map_prep, op_map_row, "x"}, {"band", 1, 1, op_map_prep, op_map_row, "x at= width="},
    {"norm", 1, 1, op_norm_prep, op_norm_row, "x cut=0.01 (stretch to 0..1)"},
    {"ramp", 1, 1, op_ramp_prep, op_ramp_row, "x 0:#rrggbb 1:#rrggbb"},
    {"tone", 1, 2, op_tone_prep, op_tone_row, "colour [x] bright= sat= vary= warm="},
    {"gray", 1, 1, op_gray_prep, op_gray_row, "colour"},
    {"blur", 1, 1, op_blur_prep, NULL, "x r=0.01 (fraction of the texture)"},
    {"warp", 2, 3, op_warp_prep, op_warp_row, "x dx [dy] amount="},
    {"tile", 1, 1, op_tile_prep, op_tile_row, "x n= nx= ny="},
    {"curv", 1, 1, op_curv_prep, NULL, "height r= gain= (0.5 flat, 1 edge, 0 cavity)"},
    {"skintone", 2, 2, op_skin_prep, op_skin_row, "melanin blood"},
    {"photo", 0, 0, op_photo_prep, op_photo_row, "the picture given in the request, made seamless"},
};
#define MTL_NOP (int)(sizeof g_mtl_ops / sizeof g_mtl_ops[0])
static const MtlOp *mtl_op(const char *s) { for (int i = 0; i < MTL_NOP; i++) if (!strcmp(g_mtl_ops[i].name, s)) return &g_mtl_ops[i]; return NULL; }

#define MTL_NODES 160
#define MTL_PARAMS 24
typedef struct {
    double size_m, height_m, density, friction, bounce, ior, sheen_rough, clearcoat, clearcoat_rough, transmission, emissive, cutoff, normal, rough0; int twosided, alpha;      /* alpha: 0 opaco, 1 recorte, 2 mistura */
    float sheen[3];
} MtlProps;
typedef struct { MtlNode n[MTL_NODES]; int nn; MtlProps p; char pk[MTL_PARAMS][24], pv[MTL_PARAMS][48]; int np; } MtlGraph;
static const MtlProps MTL_PROPS0 = { 1, 0.01, 1000, 0.6, 0.2, 1.5, 0.5, 0, 0.1, 0, 0, 0.5, 1, 0.6, 0, 0, {0, 0, 0} };

static int mtl_set(MtlGraph *g, const char *k, const char *v, int line) {
    static const struct { const char *k; size_t at; double lo, hi; } P[] = {
#define F(a, lo, hi) { #a, offsetof(MtlProps, a), lo, hi }
        F(size_m, 0.001, 1000), F(height_m, 0, 100), F(density, 1, 25000), F(friction, 0, 2), F(bounce, 0, 1), F(ior, 1, 3), F(sheen_rough, 0, 1), F(clearcoat, 0, 1), F(clearcoat_rough, 0, 1),
        F(transmission, 0, 1), F(emissive, 0, 1000), F(cutoff, 0, 1), F(normal, 0, 10), F(rough0, 0.02, 1)
#undef F
    };
    if (!strcmp(k, "sheen")) { if (mtl_color(v, g->p.sheen)) return 1; mtl_next("write sheen=#808080"); return mtl_fail("line %d of the graph: sheen=%s is not a colour", line, v); }
    if (!strcmp(k, "twosided")) { g->p.twosided = !strcmp(v, "yes"); return 1; }
    if (!strcmp(k, "alpha")) { g->p.alpha = !strcmp(v, "cut") ? 1 : !strcmp(v, "blend") ? 2 : 0; return 1; }
    for (size_t i = 0; i < sizeof P / sizeof P[0]; i++) if (!strcmp(P[i].k, k)) {
        char *e; const double d = strtod(v, &e);
        if (e == v || *e || !(d >= P[i].lo && d <= P[i].hi)) { mtl_next("give a number from %g to %g", P[i].lo, P[i].hi); return mtl_fail("line %d of the graph: set %s=%s is not valid", line, k, v); }
        *(double *)((char *)&g->p + P[i].at) = d; return 1;
    }
    mtl_next("use size_m, height_m, density, friction, bounce, ior, sheen, sheen_rough, clearcoat, transmission, emissive, alpha, cutoff, normal, rough0 or twosided");
    return mtl_fail("line %d of the graph: unknown property %s", line, k);
}
static int mtl_ident(const char *s) { if (!isalpha((unsigned char)*s) || strlen(s) > 23) return 0; for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '_') return 0; return 1; }
/* le o texto; over = objeto JSON com os params do pedido (pode ser NULL) */
static int mtl_parse(MtlGraph *g, const char *txt, const MtlJ *over) {
    memset(g, 0, sizeof *g); g->p = MTL_PROPS0; int line = 0;
    if (strlen(txt) > 60000) return mtl_fail("the graph is too long (60000 characters at most)");
    while (*txt) {
        char L[1200], X[1500]; size_t l = strcspn(txt, "\n;"); const char *next = txt + l + (txt[l] ? 1 : 0); line++;
        if (l >= sizeof L - 1) return mtl_fail("line %d of the graph is too long", line);
        memcpy(L, txt, l); L[l] = 0; txt = next;
        char *c = strstr(L, "//"); if (c) *c = 0;
        for (c = L; *c; c++) if (*c == '\t' || *c == '\r' || *c == ',') *c = ' ';
        /* $nome -> valor */
        size_t o = 0;
        for (c = L; *c && o < sizeof X - 60; ) {
            if (*c != '$') { X[o++] = *c++; continue; }
            char k[24]; size_t n = 0; for (c++; isalnum((unsigned char)*c) || *c == '_'; c++) if (n < 23) k[n++] = *c;
            k[n] = 0; int i = 0; while (i < g->np && strcmp(g->pk[i], k)) i++;
            if (i == g->np) { mtl_next("add a line above: param %s 0.5", k); return mtl_fail("line %d of the graph: $%s was not declared", line, k); }
            o += (size_t)snprintf(X + o, sizeof X - o, "%s", g->pv[i]);
        }
        X[o] = 0;
        char *w[40]; int nw = 0; char full[1500]; snprintf(full, sizeof full, "%s", X);
        for (char *t = strtok(X, " "); t && nw < 40; t = strtok(NULL, " ")) w[nw++] = t;
        if (!nw) continue;
        if (!strcmp(w[0], "param")) {
            if (nw < 3 || !mtl_ident(w[1]) || g->np >= MTL_PARAMS) { mtl_next("write: param color #8a5a3c"); return mtl_fail("line %d of the graph: param needs a name and a value (at most %d)", line, MTL_PARAMS); }
            char *ov = mtl_jstr(over, w[1]); const char *v = ov && ov[0] ? ov : w[2];
            if (strlen(v) > 40 || strpbrk(v, " \n;$=")) return mtl_fail("the value of %s is not a number or a colour", w[1]);
            float cc[3]; char *e; if (*w[2] == '#' ? !mtl_color(v, cc) : (strtod(w[2], &e), *e == 0) && (strtod(v, &e), *e != 0)) { mtl_next("write \"%s\":\"%s\"", w[1], w[2]); return mtl_fail("%s=%s is not %s", w[1], v, *w[2] == '#' ? "a colour #rrggbb" : "a number"); }
            snprintf(g->pk[g->np], 24, "%s", w[1]); snprintf(g->pv[g->np++], 48, "%s", v); continue;
        }
        if (!strcmp(w[0], "set")) {
            for (int i = 1; i < nw; i++) { char *e = strchr(w[i], '='); if (!e) { mtl_next("write: set size_m=1"); return mtl_fail("line %d of the graph: set needs key=value", line); } *e = 0; if (!mtl_set(g, w[i], e + 1, line)) return 0; }
            continue;
        }
        if (nw < 3 || strcmp(w[1], "=") || !mtl_ident(w[0])) { mtl_next("write a line like: h = noise scale=8 octaves=5"); return mtl_fail("line %d of the graph is not \"name = operation ...\"", line); }
        if (g->nn >= MTL_NODES) return mtl_fail("the graph has more than %d nodes", MTL_NODES);
        MtlNode *n = &g->n[g->nn]; snprintf(n->name, sizeof n->name, "%s", w[0]); n->line = line;
        const MtlOp *op = mtl_op(w[2]); int a = 3;
        if (!op) {      /* `rough = 0.6` ou `albedo = c2`: valor ou copia, vira max do mesmo com ele mesmo */
            float cc[3]; char *e; strtod(w[2], &e); int ok = mtl_color(w[2], cc) || !*e; for (int i = 0; i < g->nn; i++) if (!strcmp(g->n[i].name, w[2])) ok = 1;
            if (!ok || nw != 3) { char all[400] = ""; for (int i = 0; i < MTL_NOP; i++) snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", i ? " " : "", g_mtl_ops[i].name); mtl_next("operations: %.180s", all); return mtl_fail("line %d of the graph: unknown operation %s", line, w[2]); }
            op = mtl_op("max"); a = 2; w[3] = w[2]; nw = 4;
        }
        snprintf(n->op, sizeof n->op, "%s", op->name); n->text = mtl_dup(full, strlen(full));
        for (; a < nw; a++) {
            char *e = strchr(w[a], '=');
            if (e) {
                *e = 0; char pat[24]; snprintf(pat, sizeof pat, "%.20s=", w[a]);
                if (strcmp(w[a], "seed") && !strstr(op->use, pat)) { mtl_next("%s takes: %.170s", op->name, op->use); return mtl_fail("line %d of the graph: %s has no %s", line, op->name, w[a]); }
                if (n->nkv >= 14 || strlen(w[a]) > 15 || strlen(e + 1) > 47) return mtl_fail("line %d of the graph: too many or too long settings", line);
                snprintf(n->kv[n->nkv].k, 16, "%s", w[a]); snprintf(n->kv[n->nkv++].v, 48, "%s", e + 1); continue;
            }
            if (!strcmp(op->name, "ramp") && strchr(w[a], ':')) continue;
            if (n->nin >= op->nmax) { mtl_next("%s takes: %.170s", op->name, op->use); return mtl_fail("line %d of the graph: too many inputs for %s", line, op->name); }
            int src = g->nn - 1; while (src >= 0 && strcmp(g->n[src].name, w[a])) src--;
            float *c3 = n->cst[n->nin]; n->in[n->nin] = src; n->cch[n->nin] = 3;
            if (src < 0 && !mtl_color(w[a], c3)) {
                char *q; const float v = strtof(w[a], &q); if (*q) { mtl_next("define %s in a line above, or use a number", w[a]); return mtl_fail("line %d of the graph: %s is not a node above, a number or a colour", line, w[a]); }
                c3[0] = c3[1] = c3[2] = v; n->cch[n->nin] = 1;
            }
            n->nin++;
        }
        if (n->nin < op->nmin) { mtl_next("%s takes: %.170s", op->name, op->use); return mtl_fail("line %d of the graph: %s needs %d inputs", line, op->name, op->nmin); }
        g->nn++;
    }
    if (over && over->t == 'o') for (const MtlJ *c = over->c; c; c = c->next) { int i = 0; while (i < g->np && strcmp(g->pk[i], c->k)) i++; if (i == g->np) { char all[180] = ""; for (int k = 0; k < g->np; k++) snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", k ? ", " : "", g->pk[k]); mtl_next("this material has: %s", all[0] ? all : "no parameters"); return mtl_fail("params.%.40s does not exist in this material", c->k); } }
    return g->nn ? 1 : mtl_fail("the graph is empty");
}

typedef struct { MtlJob *j; const MtlOp *op; } MtlRun;
static void mtl_run_rows(void *q, int y0, int y1) { MtlRun *r = q; r->op->row(r->j, y0, y1); }
enum { MO_ALBEDO, MO_HEIGHT, MO_ROUGH, MO_METAL, MO_AO, MO_EMISSIVE, MO_OPACITY, MO_N };
static const char *const g_mtl_outs[MO_N] = { "albedo", "height", "rough", "metal", "ao", "emissive", "opacity" };
/* calcula o grafo em w x h; cada no e solto depois do ultimo uso. out[k].p == NULL: o grafo nao da essa saida */
static int mtl_eval(const MtlGraph *g, int w, int h, uint32_t seed, MtlBuf *out) {
    MtlBuf *b = mtl_alloc((size_t)g->nn * sizeof *b); int *last = mtl_alloc((size_t)g->nn * sizeof *last), want[MO_N];
    memset(out, 0, sizeof(MtlBuf) * MO_N);
    for (int k = 0; k < MO_N; k++) { want[k] = -1; for (int i = 0; i < g->nn; i++) if (!strcmp(g->n[i].name, g_mtl_outs[k])) want[k] = i; }
    if (want[MO_ALBEDO] < 0) { mtl_next("add a line: albedo = #808080"); return mtl_fail("the graph has no output named albedo"); }
    for (int k = 0; k < MO_N; k++) if (want[k] >= 0) last[want[k]] = g->nn;
    for (int i = g->nn - 1; i >= 0; i--) if (last[i]) for (int k = 0; k < g->n[i].nin; k++) { const int s = g->n[i].in[k]; if (s >= 0 && !last[s]) last[s] = i; }      /* no que ninguem usa nao e calculado */
    for (int i = 0; i < g->nn; i++) {
        const MtlNode *n = &g->n[i]; if (!last[i]) continue;
        MtlJob j; memset(&j, 0, sizeof j); MtlBuf cst[MTL_IN]; memset(cst, 0, sizeof cst);
        j.n = n; j.nin = n->nin; j.o = &b[i]; j.w = w; j.h = h; j.seed = mtl_h(mtl_hstr(n->op), (uint32_t)mtl_ki(n, "seed", 0, 0, 1000000), seed);      /* mesma operacao com os mesmos parametros = mesmo desenho: out=height e out=id saem casados */
        for (int k = 0; k < n->nin; k++) { if (n->in[k] >= 0) j.in[k] = &b[n->in[k]]; else { cst[k].w = cst[k].h = cst[k].one = 1; cst[k].ch = n->cch[k]; cst[k].p = (float *)n->cst[k]; j.in[k] = &cst[k]; } }
        const MtlOp *op = mtl_op(n->op); mtl_bnew(&b[i], w, h, 1); op->prep(&j);
        if (g_mtl_err[0]) return 0;
        if (op->row) { if (b[i].ch != 1) { const int c = b[i].ch; mtl_free(b[i].p); mtl_bnew(&b[i], w, h, c); } MtlRun r = { &j, op }; mtl_rows(mtl_run_rows, &r, h, 16); }
        mtl_free(j.aux); mtl_free(j.aux2);
        for (int k = 0; k < n->nin; k++) { const int s = n->in[k]; if (s >= 0 && last[s] == i && b[s].p) mtl_bfree(&b[s]); }
    }
    for (int k = 0; k < MO_N; k++) if (want[k] >= 0) {
        const int c = k == MO_ALBEDO || k == MO_EMISSIVE ? 3 : 1; mtl_bnew(&out[k], w, h, c); mtl_fill(&out[k], &b[want[k]]);
        for (size_t i = 0, m = (size_t)w * (size_t)h * (size_t)c; i < m; i++) out[k].p[i] = mtl_sat(out[k].p[i]);
    }
    for (int i = 0; i < g->nn; i++) if (b[i].p) mtl_bfree(&b[i]);
    mtl_free(b); mtl_free(last);
    return 1;
}
