/* ============================ trellis: entrada da imagem ===============================
 * A foto vira o que o codificador de imagem espera (docs/trellis.md), na mesma ordem do pipeline publico:
 *   1. se o lado maior passa de 1024, reduz (Lanczos, com a cor multiplicada pelo alfa durante a reducao e desfeita depois);
 *   2. o objeto e o que tem alfa > 0.8 (acima de 204): caixa desses pixels, quadrado de lado = maior lado da caixa, centrado nela;
 *      o que cai fora da imagem e transparente;
 *   3. cor multiplicada pelo alfa (fundo preto), 8 bits com truncamento;
 *   4. redimensiona (Lanczos) para 512 ou 1024 e normaliza: (v/255 - media) / desvio.
 * O Lanczos e o de 3 lobos em duas passadas separaveis (horizontal, depois vertical), ponto fixo de 22 bits e resultado de 8 bits
 * entre as passadas, suporte ampliado na reducao: a mesma conta do redimensionamento bicubico de vision/resize.c, com outro nucleo.
 *
 * Foto sem transparencia: o pipeline publico usa um modelo de remover fundo, que nao temos. Aqui so o caso de fundo liso: a cor do
 * fundo e a mediana da borda; se a borda nao for quase toda dessa cor a foto e recusada. O fundo e o que se alcanca a partir da
 * borda andando por pixels parecidos com essa cor (uma regiao da mesma cor no meio do objeto fica); a transparencia cresce com a
 * distancia da cor ate o limite, para a beirada nao ficar serrilhada.
 *
 * Estado: escrito a partir do codigo publico; nao foi comparado pixel a pixel com o redimensionamento de referencia. */

#ifdef __GNUC__
__attribute__((optimize("no-fast-math")))
#endif
static double tli_lanczos(double x) {
    if (!(x >= -3.0 && x < 3.0)) return 0.0;
    if (x == 0.0) return 1.0;
    const double a = x * 3.14159265358979323846, b = a / 3.0;
    return sin(a) / a * (sin(b) / b);
}
#ifdef __GNUC__
__attribute__((optimize("no-fast-math")))
#endif
static VrCoef tli_coef(int in, int out) {
    const double scale = (double)in / out, fs = scale < 1.0 ? 1.0 : scale, support = 3.0 * fs, ss = 1.0 / fs;
    VrCoef c; c.ks = (int)ceil(support) * 2 + 1;
    c.b0 = xalloc((size_t)out, sizeof(int)); c.bn = xalloc((size_t)out, sizeof(int));
    c.k = xalloc((size_t)out * c.ks, sizeof(int32_t));
    double *w = xalloc((size_t)c.ks, sizeof(double));
    for (int x = 0; x < out; x++) {
        const double center = (x + 0.5) * scale;
        double sum = 0.0;
        int lo = (int)(center - support + 0.5), hi = (int)(center + support + 0.5);
        if (lo < 0) lo = 0;
        if (hi > in) hi = in;
        hi -= lo;
        for (int i = 0; i < hi; i++) { w[i] = tli_lanczos((i + lo - center + 0.5) * ss); sum += w[i]; }
        for (int i = 0; i < hi; i++) {
            if (sum != 0.0) w[i] /= sum;
            c.k[(size_t)x * c.ks + i] = (int32_t)(w[i] * (1 << 22) + (w[i] < 0 ? -0.5 : 0.5));
        }
        c.b0[x] = lo; c.bn[x] = hi;
    }
    free(w);
    return c;
}
typedef struct { const uint8_t *in; uint8_t *out; const VrCoef *c; int iw, ow, ch, vert; } TliJob;
static void tli_pass_job(void *cx, int y0, int y1) {
    const TliJob *j = cx; const int ch = j->ch;
    if (!j->vert) {
        for (int y = y0; y < y1; y++) {
            const uint8_t *s = j->in + (size_t)y * j->iw * ch; uint8_t *o = j->out + (size_t)y * j->ow * ch;
            for (int x = 0; x < j->ow; x++) {
                const int32_t *k = j->c->k + (size_t)x * j->c->ks; const uint8_t *p = s + (size_t)j->c->b0[x] * ch;
                for (int c = 0; c < ch; c++) { int32_t a = 1 << 21; for (int i = 0; i < j->c->bn[x]; i++) a += p[ch * i + c] * k[i]; o[ch * x + c] = vr_clip(a); }
            }
        }
        return;
    }
    const size_t rb = (size_t)j->iw * ch;
    int32_t *acc = xalloc(rb, sizeof(int32_t));
    for (int y = y0; y < y1; y++) {
        const int32_t *k = j->c->k + (size_t)y * j->c->ks;
        for (size_t x = 0; x < rb; x++) acc[x] = 1 << 21;
        for (int i = 0; i < j->c->bn[y]; i++) { const uint8_t *s = j->in + (size_t)(j->c->b0[y] + i) * rb; for (size_t x = 0; x < rb; x++) acc[x] += s[x] * k[i]; }
        uint8_t *o = j->out + (size_t)y * rb;
        for (size_t x = 0; x < rb; x++) o[x] = vr_clip(acc[x]);
    }
    free(acc);
}
/* in [ih][iw][ch] -> memoria nova [oh][ow][ch] */
static uint8_t *tli_resize(const uint8_t *in, int iw, int ih, int ch, int ow, int oh) {
    uint8_t *a = xalloc((size_t)ow * ih, (size_t)ch);
    if (ow != iw) { VrCoef c = tli_coef(iw, ow); TliJob j = { in, a, &c, iw, ow, ch, 0 }; pool_for(tli_pass_job, &j, ih, 16); vr_coef_free(&c); }
    else memcpy(a, in, (size_t)iw * ih * ch);
    if (oh == ih) return a;
    uint8_t *b = xalloc((size_t)ow * oh, (size_t)ch);
    VrCoef c = tli_coef(ih, oh); TliJob j = { a, b, &c, ow, ow, ch, 1 }; pool_for(tli_pass_job, &j, oh, 16); vr_coef_free(&c);
    free(a);
    return b;
}

static int tli_dist(const uint8_t *p, const int *bg) { int d = 0; for (int c = 0; c < 3; c++) { const int e = abs((int)p[c] - bg[c]); if (e > d) d = e; } return d; }
static int tli_cmp_u8(const void *a, const void *b) { return (int)*(const uint8_t *)a - (int)*(const uint8_t *)b; }
/* foto opaca de fundo liso: preenche o alfa de px [h][w][4]. 1 = ok; 0 = a borda nao e de uma cor so */
static int tli_plain_bg(uint8_t *px, int w, int h) {
    const int nb = 2 * (w + h), T0 = 10, T1 = 40;
    uint8_t *bc = xalloc((size_t)nb, 3); int bg[3], k = 0;
    for (int c = 0; c < 3; c++) {
        k = 0;
        for (int x = 0; x < w; x++) { bc[k++] = px[4 * x + c]; bc[k++] = px[4 * ((size_t)(h - 1) * w + x) + c]; }
        for (int y = 0; y < h; y++) { bc[k++] = px[4 * ((size_t)y * w) + c]; bc[k++] = px[4 * ((size_t)y * w + w - 1) + c]; }
        qsort(bc, (size_t)k, 1, tli_cmp_u8); bg[c] = bc[k / 2];
    }
    free(bc);
#define TLI_D(i) tli_dist(px + 4 * (size_t)(i), bg)
    int near = 0;
    for (int x = 0; x < w; x++) { near += TLI_D(x) < T1; near += TLI_D((size_t)(h - 1) * w + x) < T1; }
    for (int y = 0; y < h; y++) { near += TLI_D((size_t)y * w) < T1; near += TLI_D((size_t)y * w + w - 1) < T1; }
    if (near < nb * 85 / 100) return 0;
    /* inundacao a partir da borda pelos pixels a menos de T1 da cor do fundo */
    const size_t n = (size_t)w * h;
    uint8_t *seen = xalloc(n, 1); uint32_t *st = xalloc(n, sizeof(uint32_t)); size_t top = 0;
#define TLI_PUSH(i) do { const size_t i_ = (i); if (!seen[i_] && TLI_D(i_) < T1) { seen[i_] = 1; st[top++] = (uint32_t)i_; } } while (0)
    for (int x = 0; x < w; x++) { TLI_PUSH((size_t)x); TLI_PUSH((size_t)(h - 1) * w + x); }
    for (int y = 0; y < h; y++) { TLI_PUSH((size_t)y * w); TLI_PUSH((size_t)y * w + w - 1); }
    while (top) {
        const size_t i = st[--top]; const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w);
        if (x > 0) TLI_PUSH(i - 1);
        if (x + 1 < w) TLI_PUSH(i + 1);
        if (y > 0) TLI_PUSH(i - (size_t)w);
        if (y + 1 < h) TLI_PUSH(i + (size_t)w);
    }
    for (size_t i = 0; i < n; i++) {
        if (!seen[i]) { px[4 * i + 3] = 255; continue; }
        const int d = TLI_D(i);
        px[4 * i + 3] = (uint8_t)(d <= T0 ? 0 : (d - T0) * 255 / (T1 - T0));
    }
#undef TLI_PUSH
#undef TLI_D
    free(seen); free(st);
    return 1;
}

/* le a foto e devolve o recorte quadrado do objeto sobre preto: [S][S][3] (memoria nova), S em *side. NULL se falhou */
static uint8_t *tli_prepare(const char *path, int *side) {
    RgbaImg im;
    if (!rgba_load(path, &im)) return NULL;
    int w = im.w, h = im.h; uint8_t *px = im.rgba;
    int has_alpha = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) if (px[4 * i + 3] != 255) { has_alpha = 1; break; }
    const int mx = w > h ? w : h;
    if (mx > 1024) {
        /* int(lado * escala) com escala = 1024 / maior, na conta de ponto flutuante do pipeline */
        const double sc = 1024.0 / mx; const int nw = (int)(w * sc), nh = (int)(h * sc);
        for (size_t i = 0; i < (size_t)w * h; i++) { const unsigned a = px[4 * i + 3]; for (int c = 0; c < 3; c++) { const unsigned t = px[4 * i + c] * a + 128; px[4 * i + c] = (uint8_t)((t + (t >> 8)) >> 8); } }
        uint8_t *r = tli_resize(px, w, h, 4, nw < 1 ? 1 : nw, nh < 1 ? 1 : nh);
        free(px); px = r; w = nw < 1 ? 1 : nw; h = nh < 1 ? 1 : nh;
        for (size_t i = 0; i < (size_t)w * h; i++) { const unsigned a = px[4 * i + 3]; if (a == 0 || a == 255) continue; for (int c = 0; c < 3; c++) { const unsigned v = 255u * px[4 * i + c] / a; px[4 * i + c] = (uint8_t)(v > 255 ? 255 : v); } }
    }
    if (!has_alpha && !tli_plain_bg(px, w, h)) {
        fprintf(stderr, "trellis: %s nao tem transparencia nem fundo liso; recorte o objeto (PNG com fundo transparente) ou fotografe sobre um fundo de uma cor so\n", path);
        free(px); return NULL;
    }
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (px[4 * ((size_t)y * w + x) + 3] > 204) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (x1 < 0) { fprintf(stderr, "trellis: %s nao tem nenhum pixel opaco (alfa acima de 0.8)\n", path); free(px); return NULL; }
    const double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
    const int size = x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0, hs = size / 2;
    const int L = (int)vr_round(cx - hs), U = (int)vr_round(cy - hs), R = (int)vr_round(cx + hs), B = (int)vr_round(cy + hs);
    const int S = R - L > B - U ? R - L : B - U;
    if (S < 16) { fprintf(stderr, "trellis: o objeto de %s tem so %d pixels de lado\n", path, S); free(px); return NULL; }
    uint8_t *o = xalloc((size_t)S * S, 3);
    for (int y = 0; y < B - U; y++) for (int x = 0; x < R - L; x++) {
        const int sx = L + x, sy = U + y;
        if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
        const uint8_t *p = px + 4 * ((size_t)sy * w + sx); uint8_t *d = o + 3 * ((size_t)y * S + x);
        const float a = (float)p[3] / 255.0f;
        for (int c = 0; c < 3; c++) d[c] = (uint8_t)((float)p[c] / 255.0f * a * 255.0f);
    }
    free(px);
    *side = S;
    return o;
}
/* recorte [S][S][3] -> entrada do codificador [res][res][3] normalizada (memoria nova) */
static float *tli_tensor(const uint8_t *crop, int S, int res) {
    static const float mean[3] = { 0.485f, 0.456f, 0.406f }, sd[3] = { 0.229f, 0.224f, 0.225f };
    uint8_t *r = tli_resize(crop, S, S, 3, res, res);
    float *t = xalloc((size_t)res * res * 3, 4);
    for (size_t i = 0; i < (size_t)res * res; i++) for (int c = 0; c < 3; c++) t[3 * i + c] = ((float)r[3 * i + c] / 255.0f - mean[c]) / sd[c];
    free(r);
    return t;
}
