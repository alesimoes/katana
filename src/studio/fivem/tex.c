/* ---------- studio/fivem/tex.c: texturas: blocos de 4 x 4 comprimidos (DXT1, DXT5), copias menores, dicionario .ytd ---------- */
typedef struct { char name[64]; int w, h, alpha, linear, cut; uint8_t *px; } FvTex;      /* cut: o jogo corta pela transparencia;  px: RGBA; linear: mapa de numeros (relevo, brilho), nao cor */
typedef struct { FvTex *t; int n, cap; } FvTexs;
#define FV_DXT1 0x31545844u
#define FV_DXT5 0x35545844u
static int ft_find(const FvTexs *s, const char *name) { for (int i = 0; i < s->n; i++) if (!strcmp(s->t[i].name, name)) return i; return -1; }
static FvTex *ft_add(FvTexs *s, const char *name, int w, int h, int linear) {
    if (s->n == s->cap) { s->cap = s->cap * 2 + 16; s->t = realloc(s->t, (size_t)s->cap * sizeof *s->t); if (!s->t) abort(); }
    FvTex *t = &s->t[s->n++]; memset(t, 0, sizeof *t); snprintf(t->name, sizeof t->name, "%s", name); t->w = w; t->h = h; t->linear = linear; t->px = malloc((size_t)w * (size_t)h * 4); if (!t->px) abort(); return t;
}
static void ft_free(FvTexs *s) { for (int i = 0; i < s->n; i++) free(s->t[i].px); free(s->t); memset(s, 0, sizeof *s); }
static void ft_flat(FvTexs *s, const char *name, int r, int g, int b, int a, int linear) {
    if (ft_find(s, name) >= 0) return;
    FvTex *t = ft_add(s, name, 16, 16, linear); const uint8_t c[4] = {(uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a}; for (int i = 0; i < 256; i++) memcpy(t->px + 4 * i, c, 4); t->alpha = a < 255;
}
/* reduz ou aumenta para w x h por area; a cor e misturada em luz (raiz de 2) e pesada pela transparencia */
static void ft_scale(const uint8_t *in, int iw, int ih, uint8_t *out, int w, int h, int linear) {
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const double x0 = (double)x * iw / w, x1 = (double)(x + 1) * iw / w, y0 = (double)y * ih / h, y1 = (double)(y + 1) * ih / h; double c[4] = {0}, wc = 0, wa = 0;
        for (int v = (int)y0; v < ih && (v < y1 || v == (int)y0); v++) for (int u = (int)x0; u < iw && (u < x1 || u == (int)x0); u++) {
            const double k = fmax(1e-6, fmin(x1, u + 1) - fmax(x0, u)) * fmax(1e-6, fmin(y1, v + 1) - fmax(y0, v)); const uint8_t *p = in + 4 * ((size_t)v * iw + u); const double kc = linear ? k : k * (p[3] + .5);
            for (int i = 0; i < 3; i++) c[i] += kc * (linear ? p[i] : (double)p[i] * p[i]); c[3] += k * p[3]; wc += kc; wa += k;
        }
        uint8_t *o = out + 4 * ((size_t)y * w + x); for (int i = 0; i < 3; i++) { const double q = c[i] / wc; o[i] = (uint8_t)((linear ? q : sqrt(q)) + .5); } o[3] = (uint8_t)(c[3] / wa + .5);
    }
}
static int ft_pow2(int n) { int p = 4; while (p < 4096 && p * 1.42 < n) p *= 2; return p; }      /* a potencia de 2 mais perto, de 4 a 4096 */
static int ft_image(FvTexs *s, const char *name, const uint8_t *f, size_t n, int linear, char *err, size_t cap) {      /* PNG, JPEG, WebP ou BMP */
    if (ft_find(s, name) >= 0) return 1;
    Img im; memset(&im, 0, sizeof im); im_want_alpha = 1; const int ok = img_decode(f, n, &im, 0, err, cap); im_want_alpha = 0; if (!ok) return 0;
    const size_t k = (size_t)im.w * (size_t)im.h; uint8_t *a = malloc(k * 4); if (!a) abort(); int al = 0;
    for (size_t i = 0; i < k; i++) { memcpy(a + 4 * i, im.rgb + 3 * i, 3); a[4 * i + 3] = im.alpha ? im.alpha[i] : 255; al |= a[4 * i + 3] < 250; }
    const int w = ft_pow2(im.w), h = ft_pow2(im.h); FvTex *t = ft_add(s, name, w, h, linear); t->alpha = al; if (w == im.w && h == im.h) memcpy(t->px, a, k * 4); else ft_scale(a, im.w, im.h, t->px, w, h, linear);
    free(a); free(im.rgb); free(im.alpha); return 1;
}
/* ---- um bloco de cor: duas cores 5:6:5 e 2 bits por ponto ---- */
static unsigned ft_565(const float *c) { int q[3]; static const int M[3] = {31, 63, 31}; for (int i = 0; i < 3; i++) { q[i] = (int)(c[i] * (float)M[i] / 255.f + .5f); q[i] = q[i] < 0 ? 0 : q[i] > M[i] ? M[i] : q[i]; } return (unsigned)(q[0] << 11 | q[1] << 5 | q[2]); }
static void ft_un565(unsigned v, int *c) { const int r = (int)(v >> 11 & 31), g = (int)(v >> 5 & 63), b = (int)(v & 31); c[0] = r << 3 | r >> 2; c[1] = g << 2 | g >> 4; c[2] = b << 3 | b >> 2; }
static void ft_pal(unsigned a, unsigned b, int four, int p[4][3]) { ft_un565(a, p[0]); ft_un565(b, p[1]); for (int i = 0; i < 3; i++) { p[2][i] = four ? (2 * p[0][i] + p[1][i]) / 3 : (p[0][i] + p[1][i]) / 2; p[3][i] = four ? (p[0][i] + 2 * p[1][i]) / 3 : 0; } }
static long ft_pick(const uint8_t *px, unsigned a, unsigned b, uint32_t *ix) {
    int p[4][3]; ft_pal(a, b, 1, p); long e = 0; *ix = 0;
    for (int i = 0; i < 16; i++) { long long best = 1ll << 40; int k = 0; for (int j = 0; j < 4; j++) { const int r = px[4 * i] - p[j][0], g = px[4 * i + 1] - p[j][1], c = px[4 * i + 2] - p[j][2]; const long d = 3l * r * r + 6l * g * g + (long)c * c; if (d < best) { best = d; k = j; } } e += best; *ix |= (uint32_t)k << 2 * i; }
    return e;
}
static void ft_color(const uint8_t *px, uint8_t *o) {
    float m[3] = {0}, cv[6] = {0}, d[3] = {1, 1, 1}, a[3], b[3], lo = 1e9f, hi = -1e9f; for (int i = 0; i < 16; i++) for (int k = 0; k < 3; k++) m[k] += px[4 * i + k] / 16.f;
    for (int i = 0; i < 16; i++) { const float r = px[4 * i] - m[0], g = px[4 * i + 1] - m[1], c = px[4 * i + 2] - m[2]; cv[0] += r * r; cv[1] += r * g; cv[2] += r * c; cv[3] += g * g; cv[4] += g * c; cv[5] += c * c; }
    for (int it = 0; it < 6; it++) { const float x = cv[0] * d[0] + cv[1] * d[1] + cv[2] * d[2], y = cv[1] * d[0] + cv[3] * d[1] + cv[4] * d[2], z = cv[2] * d[0] + cv[4] * d[1] + cv[5] * d[2], n = fmaxf(fabsf(x), fmaxf(fabsf(y), fabsf(z))); if (n < 1e-6f) break; d[0] = x / n; d[1] = y / n; d[2] = z / n; }
    const float l = d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; for (int i = 0; i < 16; i++) { float t = 0; for (int k = 0; k < 3; k++) t += (px[4 * i + k] - m[k]) * d[k]; t /= l; lo = fminf(lo, t); hi = fmaxf(hi, t); }
    for (int k = 0; k < 3; k++) { a[k] = m[k] + hi * d[k]; b[k] = m[k] + lo * d[k]; }
    unsigned ba = 0, bb = 0; uint32_t bi = 0; long long be = 1ll << 60;
    for (int it = 0; it < 3; it++) {      /* cada volta: arredonda, escolhe, e acha por minimos quadrados as pontas melhores para as escolhas */
        unsigned qa = ft_565(a), qb = ft_565(b); if (qa < qb) { const unsigned t = qa; qa = qb; qb = t; } uint32_t ix; const long e = ft_pick(px, qa, qb, &ix); if (e < be) { be = e; ba = qa; bb = qb; bi = ix; } else break;
        if (!e || qa == qb) break;
        static const float W[4] = {1, 0, 2 / 3.f, 1 / 3.f}; float aa = 0, ab = 0, bB = 0, ya[3] = {0}, yb[3] = {0};
        for (int i = 0; i < 16; i++) { const float u = W[ix >> 2 * i & 3], v = 1 - u; aa += u * u; ab += u * v; bB += v * v; for (int k = 0; k < 3; k++) { ya[k] += u * px[4 * i + k]; yb[k] += v * px[4 * i + k]; } }
        const float dt = aa * bB - ab * ab; if (dt < 1e-4f) break; for (int k = 0; k < 3; k++) { a[k] = (ya[k] * bB - yb[k] * ab) / dt; b[k] = (yb[k] * aa - ya[k] * ab) / dt; a[k] = fmaxf(0, fminf(255, a[k])); b[k] = fmaxf(0, fminf(255, b[k])); }
    }
    if (ba == bb) bi = 0;      /* pontas iguais pedem o modo de 3 cores: so a primeira serve */
    o[0] = (uint8_t)ba; o[1] = (uint8_t)(ba >> 8); o[2] = (uint8_t)bb; o[3] = (uint8_t)(bb >> 8); for (int i = 0; i < 4; i++) o[4 + i] = (uint8_t)(bi >> 8 * i);
}
static void ft_apal(int a, int b, int *p) { p[0] = a; p[1] = b; if (a > b) for (int i = 1; i < 7; i++) p[i + 1] = ((7 - i) * a + i * b) / 7; else { for (int i = 1; i < 5; i++) p[i + 1] = ((5 - i) * a + i * b) / 5; p[6] = 0; p[7] = 255; } }
static void ft_alpha(const uint8_t *px, uint8_t *o) {
    int lo = 255, hi = 0, p[8]; for (int i = 0; i < 16; i++) { const int a = px[4 * i + 3]; if (a < lo) lo = a; if (a > hi) hi = a; }
    ft_apal(hi, lo, p); uint64_t ix = 0; if (hi > lo) for (int i = 0; i < 16; i++) { int b = 999, k = 0; for (int j = 0; j < 8; j++) { const int d = abs(px[4 * i + 3] - p[j]); if (d < b) { b = d; k = j; } } ix |= (uint64_t)k << 3 * i; }
    o[0] = (uint8_t)hi; o[1] = (uint8_t)lo; for (int i = 0; i < 6; i++) o[2 + i] = (uint8_t)(ix >> 8 * i);
}
static void ft_block(const uint8_t *px, int w, int h, int x, int y, uint8_t *o) { for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) memcpy(o + 16 * j + 4 * i, px + 4 * ((size_t)(y + j < h ? y + j : h - 1) * w + (x + i < w ? x + i : w - 1)), 4); }
static size_t ft_size(int w, int h, int a) { return (size_t)((w + 3) / 4) * (size_t)((h + 3) / 4) * (a ? 16 : 8); }
static int ft_levels(int w, int h) { int n = 1; while (w >= 8 && h >= 8) { w /= 2; h /= 2; n++; } return n; }      /* ate o lado menor chegar a 4 */
/* fracao dos pontos que o corte por transparencia deixa ver, com a transparencia vezes k */
static double ft_cut(const uint8_t *p, int w, int h, double k) { long n = 0; const long N = (long)w * h; for (long i = 0; i < N; i++) n += p[4 * i + 3] * k >= 127.5; return (double)n / (double)N; }
static void ft_cover(uint8_t *p, int w, int h, double want) {      /* a copia menor mistura fio e vazio e sumiria no corte: a transparencia dela sobe ate cobrir o mesmo que a grande */
    double a = .25, b = 8; for (int i = 0; i < 18; i++) { const double k = (a + b) / 2; if (ft_cut(p, w, h, k) < want) a = k; else b = k; } for (long i = 0, N = (long)w * h; i < N; i++) { const double v = p[4 * i + 3] * b; p[4 * i + 3] = (uint8_t)(v > 255 ? 255 : v); }
}
static uint8_t *ft_pack(const FvTex *t, size_t *n) {      /* todos os tamanhos, um depois do outro */
    const int lv = ft_levels(t->w, t->h), bs = t->alpha ? 16 : 8; *n = 0; for (int i = 0; i < lv; i++) *n += ft_size(t->w >> i, t->h >> i, t->alpha);
    uint8_t *o = malloc(*n), *q = o, *px = t->px; if (!o) abort();
    for (int i = 0, w = t->w, h = t->h; i < lv; i++) {
        for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4, q += bs) { uint8_t b[64]; ft_block(px, w, h, x, y, b); if (t->alpha) ft_alpha(b, q); ft_color(b, q + bs - 8); }
        if (i + 1 < lv) { uint8_t *s = malloc((size_t)w * h); if (!s) abort(); ft_scale(px, w, h, s, w / 2, h / 2, t->linear); if (px != t->px) free(px); px = s; w /= 2; h /= 2; if (t->cut) ft_cover(px, w, h, ft_cut(t->px, t->w, t->h, 1)); }
    }
    if (px != t->px) free(px);
    return o;
}
static int ft_unpack(const uint8_t *q, size_t n, uint32_t fmt, int w, int h, uint8_t *o) {      /* o maior tamanho de volta em RGBA; so os dois formatos que saem daqui */
    const int a = fmt == FV_DXT5; if ((!a && fmt != FV_DXT1) || n < ft_size(w, h, a)) return 0;
    for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4) {
        int al[8] = {0}, c[4][3]; uint64_t ai = 0; if (a) { ft_apal(q[0], q[1], al); for (int i = 0; i < 6; i++) ai |= (uint64_t)q[2 + i] << 8 * i; q += 8; }
        const unsigned p0 = fi_u16(q), p1 = fi_u16(q + 2); ft_pal(p0, p1, a || p0 > p1, c); const uint32_t ix = sg_u32(q + 4); q += 8;
        for (int i = 0; i < 16; i++) { const int u = x + i % 4, v = y + i / 4; if (u >= w || v >= h) continue; uint8_t *d = o + 4 * ((size_t)v * w + u); const int k = (int)(ix >> 2 * i & 3); for (int j = 0; j < 3; j++) d[j] = (uint8_t)c[k][j]; d[3] = a ? (uint8_t)al[ai >> 3 * i & 7] : !a && p0 <= p1 && k == 3 ? 0 : 255; }
    }
    return 1;
}
/* ---- .ytd ---- */
typedef struct { uint32_t h; int i; } FtKey;
static int ft_cmp(const void *a, const void *b) { const FtKey *x = a, *y = b; return x->h < y->h ? -1 : x->h > y->h; }
static int ft_table(FrOut *r, const FvTexs *s) {      /* o dicionario como bloco: raiz do .ytd, ou dentro de um desenho */
    const int d = fr_new(r, 0x40, 0), hs = fr_new(r, 4 * (size_t)s->n, 0), ls = fr_new(r, 8 * (size_t)s->n, 0); FtKey *k = malloc(((size_t)s->n + 1) * sizeof *k); if (!k) abort();
    for (int i = 0; i < s->n; i++) k[i] = (FtKey){fr_hash(s->t[i].name), i};
    qsort(k, (size_t)s->n, sizeof *k, ft_cmp); fr_head(r, d, 0); fr_u32(r, d, 0x18, 1); fr_list(r, d, 0x20, hs, 0, s->n); fr_list(r, d, 0x30, ls, 0, s->n);
    for (int i = 0; i < s->n; i++) {
        const FvTex *t = &s->t[k[i].i]; size_t n; uint8_t *px = ft_pack(t, &n); const int b = fr_new(r, 0x90, 0), g = fr_new(r, n, 1); fr_put(r, g, 0, px, n); free(px);
        fr_u32(r, hs, 4 * (size_t)i, k[i].h); fr_ptr(r, ls, 8 * (size_t)i, b, 0); fr_head(r, b, 0); fr_ptr(r, b, 0x28, fr_str(r, t->name), 0); fr_u16(r, b, 0x30, 1); fr_u16(r, b, 0x32, 0x80); fr_u32(r, b, 0x40, t->linear ? 1 : 20); fr_u32(r, b, 0x44, 2);
        fr_u16(r, b, 0x50, (unsigned)t->w); fr_u16(r, b, 0x52, (unsigned)t->h); fr_u16(r, b, 0x54, 1); fr_u16(r, b, 0x56, (unsigned)(t->alpha ? t->w : t->w / 2)); fr_u32(r, b, 0x58, t->alpha ? FV_DXT5 : FV_DXT1); fr_u8(r, b, 0x5D, (unsigned)ft_levels(t->w, t->h)); fr_ptr(r, b, 0x70, g, 0);
    }
    free(k); return d;
}
static size_t ft_dict(const FvTexs *s, const char *path, char *err, size_t cap) { FrOut r = {0}; ft_table(&r, s); const size_t n = fr_save(&r, 13, path, err, cap); fr_free(&r); return n; }
