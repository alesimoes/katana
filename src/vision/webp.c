/* ---------- imagem: WebP com perda (VP8, RFC 6386) e sem perda (RFC 9649), com transparencia ----------
 * So quadros-chave: numa animacao vale o primeiro quadro, posto na tela. As contas de cor e o croma ampliado (9-3-3-1) seguem
 * a referencia pixel a pixel. Mesma regra dos outros leitores: tamanhos conferidos antes de alocar, leitura com limite, erro
 * vira mensagem. */
#include "vision/webp_tab.h"

/* ---- sem perda: bits do menos significativo (o leitor do inflate), codigos canonicos por grupo ---- */
typedef struct { uint16_t cnt[16], *sym, *fast; int fb, one; } WHuff;      /* fast: fb bits -> (simbolo << 4 | tamanho); one >= 0: codigo de um simbolo so, sem bits */
typedef struct { WHuff h[5]; } WGroup;
static int w_over(const Infl *z) { return z->over * 8 > z->n; }      /* leu alem do fim do arquivo */
static void wl_free(WGroup *g, int n) { for (int i = 0; g && i < n; i++) for (int k = 0; k < 5; k++) free(g[i].h[k].sym); free(g); }
static int wl_build(WHuff *h, const uint8_t *len, int n) {
    int used = 0, last = 0, mx = 0, left = 1;
    memset(h->cnt, 0, sizeof h->cnt);
    for (int i = 0; i < n; i++) if (len[i]) { h->cnt[len[i]]++; used++; last = i; if (len[i] > mx) mx = len[i]; }
    h->one = -1;
    if (!used) return 0;
    if (used == 1) { h->one = last; return 1; }
    for (int l = 1; l < 16; l++) { left = left * 2 - h->cnt[l]; if (left < 0) return 0; }
    if (left) return 0;
    h->fb = mx < 9 ? mx : 9;
    h->sym = malloc(((size_t)used + ((size_t)1 << h->fb)) * sizeof(uint16_t));
    if (!h->sym) return 0;
    h->fast = h->sym + used;
    memset(h->fast, 0, sizeof(uint16_t) << h->fb);
    uint16_t offs[16]; uint32_t next[16], code = 0;
    offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = (uint16_t)(offs[l] + h->cnt[l]);
    for (int l = 1; l < 16; l++) { next[l] = code; code = (code + h->cnt[l]) << 1; }
    for (int i = 0; i < n; i++) {
        const int l = len[i];
        if (!l) continue;
        h->sym[offs[l]++] = (uint16_t)i;
        const uint32_t c = next[l]++; uint32_t r = 0;
        if (l > h->fb) continue;
        for (int b = 0; b < l; b++) r |= ((c >> b) & 1) << (l - 1 - b);
        for (uint32_t k = r; k < 1u << h->fb; k += 1u << l) h->fast[k] = (uint16_t)(i << 4 | l);
    }
    return 1;
}
static inline int wl_sym(Infl *z, const WHuff *h) {
    if (h->one >= 0) return h->one;
    if (z->n < 16) inf_fill(z);
    const uint16_t f = h->fast[z->bits & ((1u << h->fb) - 1)];
    if (f) { z->bits >>= f & 15; z->n -= f & 15; return f >> 4; }
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l < 16; l++) {
        code |= (int)(z->bits & 1); z->bits >>= 1; z->n--;
        const int c = h->cnt[l];
        if (code - first < c) return h->sym[idx + code - first];
        idx += c; first = (first + c) << 1; code <<= 1;
    }
    return 0;      /* codigo completo: nao chega aqui */
}
static int wl_code(Infl *z, WHuff *h, int n, uint8_t *len) {
    memset(len, 0, (size_t)n);
    if (inf_bits(z, 1)) {      /* um ou dois simbolos */
        const int two = (int)inf_bits(z, 1), a = (int)inf_bits(z, inf_bits(z, 1) ? 8 : 1), b = two ? (int)inf_bits(z, 8) : a;
        if (a >= n || b >= n) return 0;
        len[a] = len[b] = 1;
        return wl_build(h, len, n);
    }
    static const uint8_t ord[19] = { 17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    uint8_t cl[19] = {0}; WHuff c; memset(&c, 0, sizeof c);
    const int nc = 4 + (int)inf_bits(z, 4);
    for (int i = 0; i < nc; i++) cl[ord[i]] = (uint8_t)inf_bits(z, 3);
    int mx = n;
    if (inf_bits(z, 1)) { const int k = 2 + 2 * (int)inf_bits(z, 3); mx = 2 + (int)inf_bits(z, k); if (mx > n) return 0; }
    if (!wl_build(&c, cl, 19)) return 0;
    int i = 0, prev = 8, ok = 1;
    while (ok && i < n && mx-- > 0) {
        const int s = wl_sym(z, &c);
        if (s < 16) { len[i++] = (uint8_t)s; if (s) prev = s; continue; }
        int rep = s == 16 ? 3 + (int)inf_bits(z, 2) : s == 17 ? 3 + (int)inf_bits(z, 3) : 11 + (int)inf_bits(z, 7);
        if (i + rep > n || w_over(z)) ok = 0;
        else while (rep--) len[i++] = (uint8_t)(s == 16 ? prev : 0);
    }
    free(c.sym);
    return ok && wl_build(h, len, n);
}
static int wl_copy(Infl *z, int s) {      /* comprimento ou distancia: prefixo e bits extras */
    if (s < 4) return s + 1;
    const int x = (s - 2) >> 1;
    return ((2 + (s & 1)) << x) + (int)inf_bits(z, x) + 1;
}
/* uma imagem ARGB de w x h (a principal ou as auxiliares dos blocos); quem chama libera */
static uint32_t *wl_pixels(Infl *z, int w, int h, int top) {
    int cb = 0, ng = 1, pb = 0, mw = 0, ok = 1;
    uint32_t *meta = NULL, *o = NULL, *cache = NULL;
    if (inf_bits(z, 1)) { cb = (int)inf_bits(z, 4); if (cb < 1 || cb > 11) return NULL; }
    if (top && inf_bits(z, 1)) {
        pb = 2 + (int)inf_bits(z, 3); mw = (w + (1 << pb) - 1) >> pb;
        const int mh = (h + (1 << pb) - 1) >> pb;
        if (!(meta = wl_pixels(z, mw, mh, 0))) return NULL;
        for (size_t i = 0; i < (size_t)mw * mh; i++) { meta[i] = meta[i] >> 8 & 0xFFFF; if ((int)meta[i] >= ng) ng = (int)meta[i] + 1; }
    }
    const int al[5] = { 280 + (cb ? 1 << cb : 0), 256, 256, 256, 40 };
    WGroup *g = calloc((size_t)ng, sizeof *g);
    uint8_t *len = malloc(280 + 2048);
    ok = g && len;
    for (int i = 0; ok && i < ng; i++) for (int k = 0; ok && k < 5; k++) ok = wl_code(z, &g[i].h[k], al[k], len) && !w_over(z);
    free(len);
    if (ok) { o = malloc((size_t)w * h * 4); if (cb) cache = calloc((size_t)1 << cb, 4); ok = o && (!cb || cache); }
    const size_t N = (size_t)w * h;
#define W_PUT(v) do { const uint32_t pv = (v); o[p++] = pv; if (cb) cache[(0x1E35A7BDu * pv) >> (32 - cb)] = pv; if (++x == w) { x = 0; y++; } } while (0)
    int x = 0, y = 0;
    for (size_t p = 0; ok && p < N; ) {
        const WGroup *G = meta ? &g[meta[(size_t)(y >> pb) * mw + (x >> pb)]] : g;
        const int s = wl_sym(z, &G->h[0]);
        if (s < 256) {
            const uint32_t r = (uint32_t)wl_sym(z, &G->h[1]), b = (uint32_t)wl_sym(z, &G->h[2]), a = (uint32_t)wl_sym(z, &G->h[3]);
            W_PUT(a << 24 | r << 16 | (uint32_t)s << 8 | b);
        } else if (s < 280) {
            const int n = wl_copy(z, s - 256), c = wl_copy(z, wl_sym(z, &G->h[4]));
            long d = c - 120;
            if (c <= 120) { d = W_NEAR[2 * (c - 1)] + (long)W_NEAR[2 * (c - 1) + 1] * w; if (d < 1) d = 1; }
            if ((size_t)d > p || (size_t)n > N - p) { ok = 0; break; }
            for (int i = 0; i < n; i++) W_PUT(o[p - (size_t)d]);
        } else W_PUT(cache[s - 280]);
        if (w_over(z)) ok = 0;
    }
#undef W_PUT
    wl_free(g, ng); free(meta); free(cache);
    if (!ok) { free(o); return NULL; }
    return o;
}
static inline uint32_t wl_add(uint32_t a, uint32_t b) { return (((a & 0xFF00FF00u) + (b & 0xFF00FF00u)) & 0xFF00FF00u) | (((a & 0x00FF00FFu) + (b & 0x00FF00FFu)) & 0x00FF00FFu); }
static inline uint32_t wl_avg(uint32_t a, uint32_t b) { return (((a ^ b) & 0xFEFEFEFEu) >> 1) + (a & b); }
static inline int w_clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static uint32_t wl_pred(int mode, uint32_t L, const uint32_t *t) {      /* t[-1], t[0], t[1]: linha de cima */
    const uint32_t T = t[0], TL = t[-1];
    switch (mode) {
    case 1: return L;
    case 2: return T;
    case 3: return t[1];
    case 4: return TL;
    case 5: return wl_avg(wl_avg(L, t[1]), T);
    case 6: return wl_avg(L, TL);
    case 7: return wl_avg(L, T);
    case 8: return wl_avg(TL, T);
    case 9: return wl_avg(T, t[1]);
    case 10: return wl_avg(wl_avg(L, TL), wl_avg(T, t[1]));
    case 11: {
        int pl = 0, pt = 0;
        for (int s = 0; s < 32; s += 8) { const int c = TL >> s & 255; pl += abs((int)(T >> s & 255) - c); pt += abs((int)(L >> s & 255) - c); }
        return pl < pt ? L : T;
    }
    case 12: case 13: {
        const uint32_t A = wl_avg(L, T); uint32_t r = 0;
        for (int s = 0; s < 32; s += 8) {
            const int c = TL >> s & 255, a = A >> s & 255;
            r |= (uint32_t)w_clip(mode == 12 ? (int)(L >> s & 255) + (int)(T >> s & 255) - c : a + (a - c) / 2) << s;
        }
        return r;
    }
    }
    return 0xFF000000u;
}
/* fluxo completo (transformacoes e pixels), sem o cabecalho de 5 bytes: ARGB w x h */
static uint32_t *wl_stream(Infl *z, int w, int h) {
    struct { int t, b, w; uint32_t *d; } tr[4];
    int nt = 0, seen = 0, xs = w, ok = 1;
    uint32_t *o = NULL;
    while (ok && inf_bits(z, 1)) {
        const int t = (int)inf_bits(z, 2);
        if (seen >> t & 1 || w_over(z)) { ok = 0; break; }
        seen |= 1 << t;
        tr[nt].t = t; tr[nt].b = 0; tr[nt].w = xs; tr[nt].d = NULL;
        if (t < 2) {
            const int b = tr[nt].b = 2 + (int)inf_bits(z, 3);
            ok = (tr[nt].d = wl_pixels(z, (xs + (1 << b) - 1) >> b, (h + (1 << b) - 1) >> b, 0)) != NULL;
        } else if (t == 3) {
            const int n = 1 + (int)inf_bits(z, 8);
            uint32_t *q = wl_pixels(z, n, 1, 0), *pal = calloc(256, 4);
            ok = q && pal;
            for (int i = 0; ok && i < n; i++) pal[i] = i ? wl_add(q[i], pal[i - 1]) : q[0];
            free(q);
            tr[nt].d = pal;
            const int b = tr[nt].b = n <= 2 ? 3 : n <= 4 ? 2 : n <= 16 ? 1 : 0;
            xs = (xs + (1 << b) - 1) >> b;
        }
        nt++;
    }
    if (ok) o = wl_pixels(z, xs, h, 1);
    while (nt-- > 0) {
        const int b = tr[nt].b, W = tr[nt].w, bw = (W + (1 << b) - 1) >> b;
        const uint32_t *d = tr[nt].d;
        if (!o) { free(tr[nt].d); continue; }
        if (tr[nt].t == 0) {
            for (int y = 0; y < h; y++) {
                uint32_t *r = o + (size_t)y * W;
                r[0] = wl_add(r[0], y ? r[-W] : 0xFF000000u);
                for (int x = 1; x < W; x++) r[x] = wl_add(r[x], y ? wl_pred(d[(size_t)(y >> b) * bw + (x >> b)] >> 8 & 15, r[x - 1], r + x - W) : r[x - 1]);
            }
        } else if (tr[nt].t == 1) {
            for (int y = 0; y < h; y++) for (int x = 0; x < W; x++) {
                const uint32_t m = d[(size_t)(y >> b) * bw + (x >> b)], v = o[(size_t)y * W + x];
                const int g = (int8_t)(v >> 8);
                const int R = (int)(v >> 16 & 255) + (((int8_t)m * g) >> 5);
                const int B = (int)(v & 255) + (((int8_t)(m >> 8) * g) >> 5) + (((int8_t)(m >> 16) * (int8_t)R) >> 5);
                o[(size_t)y * W + x] = (v & 0xFF00FF00u) | (uint32_t)(R & 255) << 16 | (uint32_t)(B & 255);
            }
        } else if (tr[nt].t == 2) {
            for (size_t i = 0; i < (size_t)W * h; i++) { const uint32_t v = o[i], g = v >> 8 & 255; o[i] = (v & 0xFF00FF00u) | (((v & 0x00FF00FFu) + (g << 16 | g)) & 0x00FF00FFu); }
        } else {
            uint32_t *n = malloc((size_t)W * h * 4);
            const int bits = 8 >> b, sm = (1 << b) - 1;      /* indices de `bits` bits no verde */
            for (int y = 0; n && y < h; y++) for (int x = 0; x < W; x++)
                n[(size_t)y * W + x] = d[(o[(size_t)y * bw + (x >> b)] >> 8 & 255) >> ((x & sm) * bits) & ((1u << bits) - 1)];
            free(o); o = n;
        }
        free(tr[nt].d);
    }
    return o;
}

/* ---- com perda: decodificador aritmetico, predicao, transformada e filtro de bloco ---- */
typedef struct { const uint8_t *p, *end; uint64_t v; uint32_t r; int n, over; } WBool;
static void wb_init(WBool *b, const uint8_t *p, const uint8_t *end) { b->p = p; b->end = end; b->v = 0; b->r = 255; b->n = 0; b->over = 0; }
static inline int wb_get(WBool *b, int prob) {
    if (b->n < 16) while (b->n <= 48) { b->v = b->v << 8 | (b->p < b->end ? *b->p++ : (b->over++, 0)); b->n += 8; }
    const uint32_t s = 1 + (((b->r - 1) * (uint32_t)prob) >> 8);
    const uint64_t S = (uint64_t)s << (b->n - 8);
    int bit = 0;
    if (b->v >= S) { b->v -= S; b->r -= s; bit = 1; } else b->r = s;
    while (b->r < 128) { b->r <<= 1; b->n--; }
    return bit;
}
static int wb_lit(WBool *b, int n) { int v = 0; while (n--) v = v << 1 | wb_get(b, 128); return v; }
static int wb_sig(WBool *b, int n) { const int v = wb_lit(b, n); return wb_get(b, 128) ? -v : v; }
static int wb_opt(WBool *b, int n) { return wb_get(b, 128) ? wb_sig(b, n) : 0; }
typedef struct { uint16_t y1[2], y2[2], uv[2]; } WQuant;
typedef struct { uint8_t lim, ilev, hev, inner; } WFilt;
enum { WP_DC, WP_V, WP_H, WP_TM, WP_B };
enum { WB_DC, WB_TM, WB_VE, WB_HE, WB_LD, WB_RD, WB_VR, WB_VL, WB_HD, WB_HU };

/* coeficientes de um bloco a partir de i; devolve a posicao depois do ultimo lido (0 = nenhum) */
static int wv_coef(WBool *b, const uint8_t *pt, int ctx, int i, const uint16_t *q, int16_t *out) {
    static const uint8_t band[17] = { 0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7, 0 }, zz[16] = { 0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15 };
    static const uint8_t c3[] = { 173, 148, 140, 0 }, c4[] = { 176, 155, 140, 135, 0 }, c5[] = { 180, 157, 141, 134, 130, 0 },
                         c6[] = { 254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0 };
    static const uint8_t *const cat[4] = { c3, c4, c5, c6 };
    const uint8_t *p = pt + (band[i] * 3 + ctx) * 11;
    for (; i < 16; i++) {
        if (!wb_get(b, p[0])) return i;
        while (!wb_get(b, p[1])) { if (++i == 16) return 16; p = pt + band[i] * 33; }
        int v;
        if (!wb_get(b, p[2])) v = 1;
        else if (!wb_get(b, p[3])) v = !wb_get(b, p[4]) ? 2 : 3 + wb_get(b, p[5]);
        else if (!wb_get(b, p[6])) {
            if (!wb_get(b, p[7])) v = 5 + wb_get(b, 159);
            else { v = 7 + 2 * wb_get(b, 165); v += wb_get(b, 145); }
        } else {
            const int h = wb_get(b, p[8]), c = 2 * h + wb_get(b, p[9 + h]);
            v = 0;
            for (const uint8_t *t = cat[c]; *t; t++) v += v + wb_get(b, *t);
            v += 3 + (8 << c);
        }
        p = pt + (band[i + 1] * 3 + (v == 1 ? 1 : 2)) * 11;
        out[zz[i]] = (int16_t)((wb_get(b, 128) ? -v : v) * q[i > 0]);
    }
    return 16;
}
/* em 64 bits: um arquivo estragado passa dos 32 na segunda passada */
#define WM1(a) ((int)(((int64_t)(a) * 20091) >> 16) + (a))
#define WM2(a) ((int)(((int64_t)(a) * 35468) >> 16))
static void wv_idct(const int16_t *in, uint8_t *dst, int st) {
    int t[16];
    for (int i = 0; i < 4; i++) {
        const int a = in[i] + in[8 + i], b = in[i] - in[8 + i], c = WM2(in[4 + i]) - WM1(in[12 + i]), d = WM1(in[4 + i]) + WM2(in[12 + i]);
        t[4 * i] = a + d; t[4 * i + 1] = b + c; t[4 * i + 2] = b - c; t[4 * i + 3] = a - d;
    }
    for (int i = 0; i < 4; i++, dst += st) {
        const int dc = t[i] + 4, a = dc + t[8 + i], b = dc - t[8 + i], c = WM2(t[4 + i]) - WM1(t[12 + i]), d = WM1(t[4 + i]) + WM2(t[12 + i]);
        dst[0] = (uint8_t)w_clip(dst[0] + ((a + d) >> 3)); dst[1] = (uint8_t)w_clip(dst[1] + ((b + c) >> 3));
        dst[2] = (uint8_t)w_clip(dst[2] + ((b - c) >> 3)); dst[3] = (uint8_t)w_clip(dst[3] + ((a - d) >> 3));
    }
}
static void wv_wht(const int16_t *in, int16_t *out) {      /* out: o termo DC de cada um dos 16 blocos (passo 16) */
    int t[16];
    for (int i = 0; i < 4; i++) {
        const int a0 = in[i] + in[12 + i], a1 = in[4 + i] + in[8 + i], a2 = in[4 + i] - in[8 + i], a3 = in[i] - in[12 + i];
        t[i] = a0 + a1; t[8 + i] = a0 - a1; t[4 + i] = a3 + a2; t[12 + i] = a3 - a2;
    }
    for (int i = 0; i < 4; i++, out += 64) {
        const int *s = t + 4 * i, dc = s[0] + 3, a0 = dc + s[3], a1 = s[1] + s[2], a2 = s[1] - s[2], a3 = dc - s[3];
        out[0] = (int16_t)((a0 + a1) >> 3); out[16] = (int16_t)((a3 + a2) >> 3); out[32] = (int16_t)((a0 - a1) >> 3); out[48] = (int16_t)((a3 - a2) >> 3);
    }
}
/* bloco inteiro (16 da luminancia ou 8 do croma): DC so com as bordas que existem */
static void wv_pred(uint8_t *d, int st, int n, int mode, int mx, int my) {
    const uint8_t *T = d - st; const int sh = n == 16 ? 3 : 2;
    if (mode == WP_DC) {
        int s = 0, v = 128;
        if (my) for (int i = 0; i < n; i++) s += T[i];
        if (mx) for (int i = 0; i < n; i++) s += d[i * st - 1];
        if (mx && my) v = (s + n) >> (sh + 2); else if (mx || my) v = (s + n / 2) >> (sh + 1);
        for (int y = 0; y < n; y++) memset(d + y * st, v, (size_t)n);
    } else for (int y = 0; y < n; y++) {
        uint8_t *r = d + y * st;
        if (mode == WP_V) memcpy(r, T, (size_t)n);
        else if (mode == WP_H) memset(r, r[-1], (size_t)n);
        else { const int k = r[-1] - T[-1]; for (int x = 0; x < n; x++) r[x] = (uint8_t)w_clip(T[x] + k); }
    }
}
#define A3(a, b, c) (uint8_t)(((a) + 2 * (b) + (c) + 2) >> 2)
#define A2(a, b) (uint8_t)(((a) + (b) + 1) >> 1)
static void wv_pred4(uint8_t *d, int st, int mode, const uint8_t *tr) {
    uint8_t E[13];      /* L K J I X A B C D E F G H: da borda de baixo a esquerda ate a de cima a direita */
    for (int i = 0; i < 4; i++) E[i] = d[(3 - i) * st - 1];
    for (int i = 0; i < 5; i++) E[4 + i] = d[-st - 1 + i];
    memcpy(E + 9, tr, 4);
    const uint8_t *e = E + 4, *T = E + 5;      /* e[-1] = I ... e[-4] = L; e[0] = canto */
#define P(x, y) d[(y) * st + (x)]
    switch (mode) {
    case WB_DC: { int s = 4; for (int i = 0; i < 4; i++) s += T[i] + E[i]; for (int y = 0; y < 4; y++) memset(d + y * st, s >> 3, 4); break; }
    case WB_TM: for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) P(x, y) = (uint8_t)w_clip(T[x] + e[-1 - y] - e[0]); break;
    case WB_VE: for (int x = 0; x < 4; x++) { const uint8_t v = A3(T[x - 1], T[x], T[x + 1]); for (int y = 0; y < 4; y++) P(x, y) = v; } break;
    case WB_HE: for (int y = 0; y < 4; y++) memset(d + y * st, A3(e[-y], e[-1 - y], y < 3 ? e[-2 - y] : e[-4]), 4); break;
    case WB_LD: for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { const int k = x + y; P(x, y) = A3(T[k], T[k + 1], T[k < 6 ? k + 2 : 7]); } break;
    case WB_RD: for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) { const uint8_t *q = e + x - y; P(x, y) = A3(q[-1], q[0], q[1]); } break;
    case WB_VR:
        P(0, 0) = P(1, 2) = A2(e[0], e[1]); P(1, 0) = P(2, 2) = A2(e[1], e[2]); P(2, 0) = P(3, 2) = A2(e[2], e[3]); P(3, 0) = A2(e[3], e[4]);
        P(0, 3) = A3(e[-3], e[-2], e[-1]); P(0, 2) = A3(e[-2], e[-1], e[0]); P(0, 1) = P(1, 3) = A3(e[-1], e[0], e[1]);
        P(1, 1) = P(2, 3) = A3(e[0], e[1], e[2]); P(2, 1) = P(3, 3) = A3(e[1], e[2], e[3]); P(3, 1) = A3(e[2], e[3], e[4]); break;
    case WB_VL:
        P(0, 0) = A2(T[0], T[1]); P(1, 0) = P(0, 2) = A2(T[1], T[2]); P(2, 0) = P(1, 2) = A2(T[2], T[3]); P(3, 0) = P(2, 2) = A2(T[3], T[4]);
        P(0, 1) = A3(T[0], T[1], T[2]); P(1, 1) = P(0, 3) = A3(T[1], T[2], T[3]); P(2, 1) = P(1, 3) = A3(T[2], T[3], T[4]);
        P(3, 1) = P(2, 3) = A3(T[3], T[4], T[5]); P(3, 2) = A3(T[4], T[5], T[6]); P(3, 3) = A3(T[5], T[6], T[7]); break;
    case WB_HU:
        P(0, 0) = A2(e[-1], e[-2]); P(2, 0) = P(0, 1) = A2(e[-2], e[-3]); P(2, 1) = P(0, 2) = A2(e[-3], e[-4]);
        P(1, 0) = A3(e[-1], e[-2], e[-3]); P(3, 0) = P(1, 1) = A3(e[-2], e[-3], e[-4]); P(3, 1) = P(1, 2) = A3(e[-3], e[-4], e[-4]);
        P(3, 2) = P(2, 2) = P(0, 3) = P(1, 3) = P(2, 3) = P(3, 3) = e[-4]; break;
    default:      /* WB_HD */
        P(0, 0) = P(2, 1) = A2(e[-1], e[0]); P(0, 1) = P(2, 2) = A2(e[-2], e[-1]); P(0, 2) = P(2, 3) = A2(e[-3], e[-2]); P(0, 3) = A2(e[-4], e[-3]);
        P(3, 0) = A3(e[1], e[2], e[3]); P(2, 0) = A3(e[0], e[1], e[2]); P(1, 0) = P(3, 1) = A3(e[-1], e[0], e[1]);
        P(1, 1) = P(3, 2) = A3(e[-2], e[-1], e[0]); P(1, 2) = P(3, 3) = A3(e[-3], e[-2], e[-1]); P(1, 3) = A3(e[-4], e[-3], e[-2]);
    }
#undef P
}
static inline int w_s8(int v) { return v < -128 ? -128 : v > 127 ? 127 : v; }
static inline int w_s5(int v) { return v < -16 ? -16 : v > 15 ? 15 : v; }
/* n pontos de uma borda; s: passo atraves dela, t: ao longo. kind 0 simples, 1 interna, 2 entre macroblocos */
static void wv_edge(uint8_t *p, int s, int t, int n, int lim, int ilev, int hev, int kind) {
    for (; n--; p += t) {
        const int p1 = p[-2 * s], p0 = p[-s], q0 = p[0], q1 = p[s];
        if (4 * abs(p0 - q0) + abs(p1 - q1) > 2 * lim + 1) continue;
        int hv = 1;
        if (kind) {
            const int p3 = p[-4 * s], p2 = p[-3 * s], q2 = p[2 * s], q3 = p[3 * s];
            if (abs(p3 - p2) > ilev || abs(p2 - p1) > ilev || abs(p1 - p0) > ilev || abs(q3 - q2) > ilev || abs(q2 - q1) > ilev || abs(q1 - q0) > ilev) continue;
            hv = abs(p1 - p0) > hev || abs(q1 - q0) > hev;
        }
        if (hv) {
            const int a = 3 * (q0 - p0) + w_s8(p1 - q1), a1 = w_s5((a + 4) >> 3), a2 = w_s5((a + 3) >> 3);
            p[-s] = (uint8_t)w_clip(p0 + a2); p[0] = (uint8_t)w_clip(q0 - a1);
        } else if (kind == 1) {
            const int a = 3 * (q0 - p0), a1 = w_s5((a + 4) >> 3), a2 = w_s5((a + 3) >> 3), a3 = (a1 + 1) >> 1;
            p[-2 * s] = (uint8_t)w_clip(p1 + a3); p[-s] = (uint8_t)w_clip(p0 + a2); p[0] = (uint8_t)w_clip(q0 - a1); p[s] = (uint8_t)w_clip(q1 - a3);
        } else {
            const int a = w_s8(3 * (q0 - p0) + w_s8(p1 - q1)), a1 = (27 * a + 63) >> 7, a2 = (18 * a + 63) >> 7, a3 = (9 * a + 63) >> 7;
            p[-3 * s] = (uint8_t)w_clip(p[-3 * s] + a3); p[-2 * s] = (uint8_t)w_clip(p1 + a2); p[-s] = (uint8_t)w_clip(p0 + a1);
            p[0] = (uint8_t)w_clip(q0 - a1); p[s] = (uint8_t)w_clip(q1 - a2); p[2 * s] = (uint8_t)w_clip(p[2 * s] - a3);
        }
    }
}
/* dimensoes do quadro-chave; 0 = nao e um */
static int wv_dims(const uint8_t *f, size_t n, int *w, int *h) {
    if (n < 10 || (f[0] & 1) || (f[0] >> 1 & 7) > 3 || f[3] != 0x9D || f[4] != 0x01 || f[5] != 0x2A) return 0;
    *w = (int)(im_le16(f + 6) & 0x3FFF); *h = (int)(im_le16(f + 8) & 0x3FFF);
    return *w && *h;
}
/* quadro em RGB (w x h x 3); NULL = estragado ou sem memoria */
static uint8_t *wv_frame(const uint8_t *f, size_t n) {
    int w, h;
    if (!wv_dims(f, n, &w, &h)) return NULL;
    const size_t p0 = (size_t)((f[0] | f[1] << 8 | f[2] << 16) >> 5);
    if (p0 > n - 10) return NULL;
    WBool b, part[8];
    wb_init(&b, f + 10, f + 10 + p0);
    wb_lit(&b, 2);      /* espaco de cor e tipo de corte: sem efeito aqui */
    const int seg = wb_get(&b, 128);
    int umap = 0, abs_d = 0, sq[4] = {0}, sl[4] = {0}; uint8_t sp[3] = { 255, 255, 255 };
    if (seg) {
        umap = wb_get(&b, 128);
        if (wb_get(&b, 128)) {
            abs_d = wb_get(&b, 128);
            for (int i = 0; i < 4; i++) sq[i] = wb_opt(&b, 7);
            for (int i = 0; i < 4; i++) sl[i] = wb_opt(&b, 6);
        }
        if (umap) for (int i = 0; i < 3; i++) sp[i] = wb_get(&b, 128) ? (uint8_t)wb_lit(&b, 8) : 255;
    }
    const int simple = wb_get(&b, 128), level = wb_lit(&b, 6), sharp = wb_lit(&b, 3);
    int ld = wb_get(&b, 128), rd0 = 0, md0 = 0;
    if (ld && wb_get(&b, 128)) for (int i = 0; i < 8; i++) if (wb_get(&b, 128)) { const int v = wb_sig(&b, 6); if (i == 0) rd0 = v; if (i == 4) md0 = v; }
    const int np = 1 << wb_lit(&b, 2);
    {   const uint8_t *t = f + 10 + p0, *end = f + n;
        if ((size_t)(end - t) < 3 * (size_t)(np - 1)) return NULL;
        const uint8_t *d = t + 3 * (np - 1);
        for (int i = 0; i < np; i++) {
            size_t sz = (size_t)(end - d);
            if (i < np - 1) { const size_t v = (size_t)(t[3 * i] | t[3 * i + 1] << 8 | t[3 * i + 2] << 16); if (v < sz) sz = v; }
            wb_init(&part[i], d, d + sz); d += sz;
        }
    }
    WQuant Q[4]; WFilt F[4][2];
    {   const int qi = wb_lit(&b, 7); int dq[5];
        for (int i = 0; i < 5; i++) dq[i] = wb_opt(&b, 4);
#define WQ(T, v, m) T[(v) < 0 ? 0 : (v) > (m) ? (m) : (v)]
        for (int s = 0; s < 4; s++) {
            const int q = seg ? sq[s] + (abs_d ? 0 : qi) : qi;
            Q[s].y1[0] = WQ(W_DCQ, q + dq[0], 127); Q[s].y1[1] = WQ(W_ACQ, q, 127);
            Q[s].y2[0] = (uint16_t)(WQ(W_DCQ, q + dq[1], 127) * 2); Q[s].y2[1] = (uint16_t)(WQ(W_ACQ, q + dq[2], 127) * 155 / 100);
            if (Q[s].y2[1] < 8) Q[s].y2[1] = 8;
            Q[s].uv[0] = WQ(W_DCQ, q + dq[3], 117); Q[s].uv[1] = WQ(W_ACQ, q + dq[4], 127);
            for (int i4 = 0; i4 < 2; i4++) {
                int L = seg ? sl[s] + (abs_d ? 0 : level) : level;
                if (ld) L += rd0 + (i4 ? md0 : 0);
                L = L < 0 ? 0 : L > 63 ? 63 : L;
                int il = L;
                if (sharp) { il >>= sharp > 4 ? 2 : 1; if (il > 9 - sharp) il = 9 - sharp; }
                if (il < 1) il = 1;
                F[s][i4] = (WFilt){ (uint8_t)(L ? 2 * L + il : 0), (uint8_t)il, (uint8_t)(L >= 40 ? 2 : L >= 15), (uint8_t)i4 };
            }
        }
#undef WQ
    }
    wb_get(&b, 128);      /* guardar as probabilidades: so interessa ao quadro seguinte */
    uint8_t cp[1056];
    for (int i = 0; i < 1056; i++) cp[i] = wb_get(&b, W_COUPD[i]) ? (uint8_t)wb_lit(&b, 8) : W_COEF[i];
    const int skp = wb_get(&b, 128) ? wb_lit(&b, 8) : -1;
    const int mw = (w + 15) >> 4, mh = (h + 15) >> 4, ys = mw * 16 + 32, us = mw * 8 + 32;
    uint8_t *Y0 = malloc((size_t)ys * (mh * 16 + 1)), *U0 = malloc((size_t)us * (mh * 8 + 1) * 2), *rgb = NULL;
    uint8_t *tb = calloc((size_t)mw, 4 + 9);      /* por coluna: modos 4x4 de cima [4], nao nulos de cima (Y 4, U 2, V 2, Y2 1) */
    WFilt *fi = malloc((size_t)mw * mh * sizeof *fi);
    int ok = Y0 && U0 && tb && fi;
    uint8_t *Y = Y0 + ys + 16, *UV[2] = { U0 + us + 16, U0 + (size_t)us * (mh * 8 + 1) + us + 16 };
    if (ok) {      /* bordas: 127 em cima (com o canto), 129 a esquerda */
        memset(Y0, 127, (size_t)ys);
        for (int y = 0; y < mh * 16; y++) Y[(size_t)y * ys - 1] = 129;
        for (int c = 0; c < 2; c++) { memset(UV[c] - us - 16, 127, (size_t)us); for (int y = 0; y < mh * 8; y++) UV[c][(size_t)y * us - 1] = 129; }
    }
    for (int my = 0; ok && my < mh; my++) {
        WBool *tk = &part[my & (np - 1)];
        uint8_t lm[4] = {0}, ln[9] = {0};
        for (int mx = 0; mx < mw; mx++) {
            uint8_t *tm = tb + (size_t)mx * 13, *tn = tm + 4, bm[16];
            const int s = !umap ? 0 : !wb_get(&b, sp[0]) ? wb_get(&b, sp[1]) : 2 + wb_get(&b, sp[2]);
            const int skip = skp >= 0 ? wb_get(&b, skp) : 0;
            int ym, um;
            if (!wb_get(&b, 145)) {
                ym = WP_B;
                for (int i = 0; i < 16; i++) {
                    const uint8_t *p = W_BMODE + (tm[i & 3] * 10 + lm[i >> 2]) * 9;
                    const int m = !wb_get(&b, p[0]) ? WB_DC : !wb_get(&b, p[1]) ? WB_TM : !wb_get(&b, p[2]) ? WB_VE
                                : !wb_get(&b, p[3]) ? (!wb_get(&b, p[4]) ? WB_HE : !wb_get(&b, p[5]) ? WB_RD : WB_VR)
                                : !wb_get(&b, p[6]) ? WB_LD : !wb_get(&b, p[7]) ? WB_VL : !wb_get(&b, p[8]) ? WB_HD : WB_HU;
                    bm[i] = tm[i & 3] = lm[i >> 2] = (uint8_t)m;
                }
            } else {
                ym = !wb_get(&b, 156) ? (!wb_get(&b, 163) ? WP_DC : WP_V) : !wb_get(&b, 128) ? WP_H : WP_TM;
                static const uint8_t as4[4] = { WB_DC, WB_VE, WB_HE, WB_TM };
                memset(tm, as4[ym], 4); memset(lm, as4[ym], 4);
            }
            um = !wb_get(&b, 142) ? WP_DC : !wb_get(&b, 114) ? WP_V : !wb_get(&b, 183) ? WP_H : WP_TM;
            int16_t co[25 * 16]; uint32_t nz = 0;
            if (!skip) {
                memset(co, 0, sizeof co);
                int first = 0; const uint8_t *yp = cp + 3 * 264;
                if (ym != WP_B) {
                    const int k = wv_coef(tk, cp + 264, tn[8] + ln[8], 0, Q[s].y2, co + 384);
                    tn[8] = ln[8] = k > 0;
                    if (k) wv_wht(co + 384, co);
                    first = 1; yp = cp;
                }
                for (int i = 0; i < 24; i++) {
                    const int uv = i >= 16, c = uv ? (i - 16) >> 2 : 0, bx = uv ? i & 1 : i & 3, by = uv ? (i >> 1) & 1 : i >> 2, o = uv ? 4 + 2 * c : 0;
                    int16_t *q = co + 16 * i;
                    const int fs = uv ? 0 : first, k = wv_coef(tk, uv ? cp + 2 * 264 : yp, tn[o + bx] + ln[o + by], fs, uv ? Q[s].uv : Q[s].y1, q);
                    tn[o + bx] = ln[o + by] = k > fs;
                    if (k > 1 || q[0]) nz |= 1u << i;
                }
            } else {
                memset(tn, 0, 8); memset(ln, 0, 8);
                if (ym != WP_B) tn[8] = ln[8] = 0;
            }
            fi[(size_t)my * mw + mx] = F[s][ym == WP_B];
            fi[(size_t)my * mw + mx].inner |= nz != 0;
            uint8_t *dy = Y + ((size_t)my * ys + mx) * 16;
            if (ym != WP_B) wv_pred(dy, ys, 16, ym, mx, my);
            uint8_t tr[4];      /* os quatro pixels acima e a direita do macrobloco servem as quatro linhas da ultima coluna */
            if (my && mx == mw - 1) memset(tr, dy[15 - ys], 4); else memcpy(tr, dy + 16 - ys, 4);
            for (int i = 0; i < 16; i++) {
                uint8_t *d = dy + (i >> 2) * 4 * ys + (i & 3) * 4;
                if (ym == WP_B) wv_pred4(d, ys, bm[i], (i & 3) == 3 ? tr : d + 4 - ys);
                if (nz >> i & 1) wv_idct(co + 16 * i, d, ys);
            }
            for (int c = 0; c < 2; c++) {
                uint8_t *d = UV[c] + ((size_t)my * us + mx) * 8;
                wv_pred(d, us, 8, um, mx, my);
                for (int i = 0; i < 4; i++) if (nz >> (16 + 4 * c + i) & 1) wv_idct(co + 16 * (16 + 4 * c + i), d + (i >> 1) * 4 * us + (i & 1) * 4, us);
            }
        }
        if (b.over * 8 > b.n + 8 || tk->over * 8 > tk->n + 8) ok = 0;      /* arquivo cortado */
    }
    for (int my = 0; ok && level && my < mh; my++) for (int mx = 0; mx < mw; mx++) {
        const WFilt *q = &fi[(size_t)my * mw + mx];
        if (!q->lim) continue;
        uint8_t *d = Y + ((size_t)my * ys + mx) * 16, *c[2] = { UV[0] + ((size_t)my * us + mx) * 8, UV[1] + ((size_t)my * us + mx) * 8 };
        const int k1 = simple ? 0 : 1, k2 = simple ? 0 : 2, L = q->lim, il = q->ilev, hv = q->hev;
        if (mx) { wv_edge(d, 1, ys, 16, L + 4, il, hv, k2); if (!simple) for (int i = 0; i < 2; i++) wv_edge(c[i], 1, us, 8, L + 4, il, hv, 2); }
        if (q->inner) { for (int i = 4; i < 16; i += 4) wv_edge(d + i, 1, ys, 16, L, il, hv, k1); if (!simple) for (int i = 0; i < 2; i++) wv_edge(c[i] + 4, 1, us, 8, L, il, hv, 1); }
        if (my) { wv_edge(d, ys, 1, 16, L + 4, il, hv, k2); if (!simple) for (int i = 0; i < 2; i++) wv_edge(c[i], us, 1, 8, L + 4, il, hv, 2); }
        if (q->inner) { for (int i = 4; i < 16; i += 4) wv_edge(d + i * ys, ys, 1, 16, L, il, hv, k1); if (!simple) for (int i = 0; i < 2; i++) wv_edge(c[i] + 4 * us, us, 1, 8, L, il, hv, 1); }
    }
    if (ok) ok = (rgb = malloc((size_t)w * h * 3)) != NULL;
    const int cw = (w + 1) >> 1, ch = (h + 1) >> 1;
    for (int y = 0; ok && y < h; y++) {
        const int cy = y >> 1, oy = y & 1 ? (cy + 1 < ch ? cy + 1 : cy) : cy ? cy - 1 : 0;
        const uint8_t *yr = Y + (size_t)y * ys; uint8_t *o = rgb + (size_t)y * w * 3;
        for (int x = 0; x < w; x++, o += 3) {
            const int cx = x >> 1, ox = x & 1 ? cx + 1 : cx - 1; int v[2];
            for (int c = 0; c < 2; c++) {
                const uint8_t *a = UV[c] + (size_t)cy * us, *e = UV[c] + (size_t)oy * us;
                if (ox < 0 || ox >= cw) v[c] = (3 * a[cx] + e[cx] + 2) >> 2;
                else v[c] = (((a[cx] + 3 * a[ox] + 3 * e[cx] + e[ox] + 8) >> 3) + a[cx]) >> 1;
            }
            const int l = (yr[x] * 19077) >> 8;
            o[0] = (uint8_t)w_clip((l + ((v[1] * 26149) >> 8) - 14234) >> 6);
            o[1] = (uint8_t)w_clip((l - ((v[0] * 6419) >> 8) - ((v[1] * 13320) >> 8) + 8708) >> 6);
            o[2] = (uint8_t)w_clip((l + ((v[0] * 33050) >> 8) - 17685) >> 6);
        }
    }
    free(Y0); free(U0); free(tb); free(fi);
    return rgb;
}
/* canal alfa do quadro com perda: cru ou comprimido sem perda (no verde), com filtro de predicao */
static uint8_t *w_alpha(const uint8_t *d, size_t n, int w, int h) {
    const size_t N = (size_t)w * h;
    if (n < 2) return NULL;
    uint8_t *a = malloc(N);
    if (!a) return NULL;
    if ((d[0] & 3) == 0) { if (n - 1 < N) { free(a); return NULL; } memcpy(a, d + 1, N); }
    else {
        Infl z = { d + 1, d + n, 0, 0, 0, NULL, 0, 0 };
        uint32_t *p = (d[0] & 3) == 1 ? wl_stream(&z, w, h) : NULL;
        if (!p) { free(a); return NULL; }
        for (size_t i = 0; i < N; i++) a[i] = (uint8_t)(p[i] >> 8);
        free(p);
    }
    const int ft = d[0] >> 2 & 3;
    for (int y = 0; ft && y < h; y++) for (int x = 0; x < w; x++) {
        uint8_t *q = a + (size_t)y * w + x;
        const int L = x ? q[-1] : 0, T = y ? q[-w] : 0;
        int p = !y ? L : !x ? T : ft == 1 ? L : ft == 2 ? T : w_clip(L + T - q[-w - 1]);
        *q = (uint8_t)(*q + p);
    }
    return a;
}
/* o arquivo: RIFF com VP8, VP8L ou o formato estendido (VP8X: ALPH, EXIF, animacao) */
static int webp_decode(const uint8_t *f, size_t n, Img *im, int dims_only, char *err, size_t cap) {
    const uint8_t *vp = NULL, *vl = NULL, *al = NULL; size_t nvp = 0, nvl = 0, nal = 0;
    int cw = 0, ch = 0, fx = 0, fy = 0, orient = 1, w = 0, h = 0;
    size_t end = n;
    if (n >= 12 && (size_t)im_le32(f + 4) + 8 < n) end = (size_t)im_le32(f + 4) + 8;
    for (size_t p = 12; p + 8 <= end; ) {
        size_t len = im_le32(f + p + 4);
        const uint8_t *t = f + p, *d = f + p + 8;
        if (len > end - p - 8) len = end - p - 8;      /* cortado: o decodificador acusa se faltar */
        size_t step = 8 + len + (len & 1);
        if (!memcmp(t, "VP8X", 4) && len >= 10) { cw = 1 + (int)(im_le32(d + 4) & 0xFFFFFF); ch = 1 + (int)(im_le32(d + 6) >> 8); }
        else if (!memcmp(t, "ANMF", 4) && len >= 24 && !vp && !vl) { fx = 2 * (int)(im_le32(d) & 0xFFFFFF); fy = 2 * (int)(im_le32(d + 2) >> 8); step = 8 + 16; end = p + 8 + len; }      /* so o primeiro quadro */
        else if (!memcmp(t, "VP8 ", 4) && !vp && !vl) { vp = d; nvp = len; }
        else if (!memcmp(t, "VP8L", 4) && !vp && !vl) { vl = d; nvl = len; }
        else if (!memcmp(t, "ALPH", 4) && !al) { al = d; nal = len; }
        else if (!memcmp(t, "EXIF", 4)) { const int k = len >= 6 && !memcmp(d, "Exif\0\0", 6) ? 6 : 0; orient = im_exif_orient(d + k, len - (size_t)k); }
        p += step;
    }
    if (vp) { if (!wv_dims(vp, nvp, &w, &h)) return im_fail(err, cap, "invalid WebP frame"); }
    else if (vl) {
        if (nvl < 6 || vl[0] != 0x2F || vl[4] >> 5) return im_fail(err, cap, "invalid WebP frame");
        const uint32_t v = im_le32(vl + 1);
        w = 1 + (int)(v & 0x3FFF); h = 1 + (int)(v >> 14 & 0x3FFF);
    } else return im_fail(err, cap, "WebP without image data");
    if (!cw) { cw = w; ch = h; }
    if (!im_dims_ok((uint64_t)cw, (uint64_t)ch, err, cap) || !im_dims_ok((uint64_t)w, (uint64_t)h, err, cap)) return 0;
    if (fx > cw - w || fy > ch - h) return im_fail(err, cap, "invalid WebP frame");
    im->w = cw; im->h = ch; im->rgb = NULL; im->alpha = NULL;
    if (dims_only) { if (orient >= 5) { im->w = ch; im->h = cw; } return 1; }
    const size_t N = (size_t)w * h;
    uint8_t *rgb = NULL, *a = NULL;
    if (vp) {
        rgb = wv_frame(vp, nvp);
        if (rgb && al && !(a = w_alpha(al, nal, w, h))) { free(rgb); rgb = NULL; }
    } else {
        Infl z = { vl + 5, vl + nvl, 0, 0, 0, NULL, 0, 0 };
        uint32_t *p = wl_stream(&z, w, h);
        rgb = p ? malloc(N * 3) : NULL;
        if (rgb && vl[4] >> 4 & 1) a = malloc(N);
        for (size_t i = 0; rgb && i < N; i++) { rgb[3 * i] = (uint8_t)(p[i] >> 16); rgb[3 * i + 1] = (uint8_t)(p[i] >> 8); rgb[3 * i + 2] = (uint8_t)p[i]; if (a) a[i] = (uint8_t)(p[i] >> 24); }
        free(p);
    }
    if (!rgb) return im_fail(err, cap, "WebP data is damaged or incomplete");
    if (w != cw || h != ch) {      /* quadro menor que a tela: o resto e transparente */
        const size_t C = (size_t)cw * ch;
        uint8_t *r2 = malloc(C * 3), *a2 = calloc(C, 1);
        if (!r2 || !a2) { free(r2); free(a2); free(rgb); free(a); return im_fail(err, cap, "out of memory for the image"); }
        memset(r2, 255, C * 3);
        for (int y = 0; y < h; y++) {
            const size_t o = (size_t)(y + fy) * cw + fx;
            memcpy(r2 + 3 * o, rgb + (size_t)y * w * 3, (size_t)w * 3);
            if (a) memcpy(a2 + o, a + (size_t)y * w, (size_t)w); else memset(a2 + o, 255, (size_t)w);
        }
        free(rgb); free(a); rgb = r2; a = a2;
    }
    if (a && !im_want_alpha) {
        for (size_t i = 0; i < (size_t)cw * ch; i++) if (a[i] != 255) for (int k = 0; k < 3; k++) rgb[3 * i + k] = im_white(rgb[3 * i + k], a[i]);
        free(a); a = NULL;
    }
    im->rgb = rgb; im->alpha = a;
    return im_orient(im, orient) || im_fail(err, cap, "out of memory for the image");
}
