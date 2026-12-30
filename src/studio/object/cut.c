/* ---------- studio/object/cut.c: recorta o objeto da imagem de referencia ----------
 * O fundo liso de uma imagem gerada nao e uma cor so: tem degrade e, quase sempre, uma sombra mole. Aqui o fundo e uma superficie ajustada a borda; a
 * inundacao passa por sombra (mesmo tom, mais escura, sem degrau) e para no contorno; os vaos fechados (encosto de cadeira) saem tambem. */
typedef struct { const uint8_t *px; int w, h; float *bg; uint8_t *out; int *st; size_t top; int peel; } ObCut;      /* out: 1 = fundo */
static int ob_far(const ObCut *c, size_t i) { int d = 0; for (int k = 0; k < 3; k++) { const int e = (int)fabsf((float)c->px[4 * i + (size_t)k] - c->bg[3 * i + (size_t)k]); if (e > d) d = e; } return d; }
static float ob_lum(const ObCut *c, size_t i) { const uint8_t *p = c->px + 4 * i; return .3f * p[0] + .59f * p[1] + .11f * p[2]; }
static int ob_shade(const ObCut *c, size_t i) {      /* fundo, ou fundo com sombra */
    if (ob_far(c, i) < 9) return 1; const uint8_t *p = c->px + 4 * i; const float *b = c->bg + 3 * i, r = (float)(p[0] + p[1] + p[2]) / (b[0] + b[1] + b[2] + 1e-3f); const float lo = b[0] + b[1] + b[2] < 330 ? .1f : c->peel ? .68f : .5f; if (r < lo || r > 1.06f) return 0;      /* em fundo escuro a sombra chega perto do preto */
    for (int k = 0; k < 3; k++) if (fabsf((float)p[k] - r * b[k]) > 7) return 0;
    if (c->peel) return 1; const int x = (int)(i % (size_t)c->w), y = (int)(i / (size_t)c->w), x0 = x > 1 ? x - 2 : x, x1 = x + 2 < c->w ? x + 2 : x, y0 = y > 1 ? y - 2 : y, y1 = y + 2 < c->h ? y + 2 : y; const size_t w = (size_t)c->w;
    return fabsf(ob_lum(c, (size_t)y * w + (size_t)x0) - ob_lum(c, (size_t)y * w + (size_t)x1)) < 13 && fabsf(ob_lum(c, (size_t)y0 * w + (size_t)x) - ob_lum(c, (size_t)y1 * w + (size_t)x)) < 13;
}
static void ob_push(ObCut *c, size_t i) { if (!c->out[i] && ob_shade(c, i)) { c->out[i] = 1; c->st[c->top++] = (int)i; } }
static void ob_flood(ObCut *c) {
    while (c->top) { const size_t i = (size_t)c->st[--c->top], w = (size_t)c->w; const int x = (int)(i % w), y = (int)(i / w); if (x) ob_push(c, i - 1); if (x + 1 < c->w) ob_push(c, i + 1); if (y) ob_push(c, i - w); if (y + 1 < c->h) ob_push(c, i + w); }
}
/* superficie do 2o grau por canal, pelos pontos da borda; na 2a e 3a volta sem os que destoam */
static void ob_fit(ObCut *c) {
    const int w = c->w, h = c->h, R = 5; double q[3][6] = {{0}};
    for (int k = 0; k < 3; k++) for (int it = 0; it < 3; it++) {
        double A[6][7] = {{0}}; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            if (x >= R && x < w - R && y >= R && y < h - R) { x = w - R - 1; continue; } const double u = 2. * x / w - 1, v = 2. * y / h - 1, f[6] = {1, u, v, u * u, v * v, u * v}, t = c->px[4 * ((size_t)y * w + x) + (size_t)k]; double e = 0; for (int i = 0; i < 6; i++) e += q[k][i] * f[i];
            if (it && fabs(e - t) > (it == 1 ? 25 : 12)) continue; for (int i = 0; i < 6; i++) { for (int j = 0; j < 6; j++) A[i][j] += f[i] * f[j]; A[i][6] += f[i] * t; }
        }
        for (int i = 0; i < 6; i++) A[i][i] += 1e-3; for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) if (j != i) { const double m = A[j][i] / A[i][i]; for (int n = i; n < 7; n++) A[j][n] -= m * A[i][n]; } for (int i = 0; i < 6; i++) q[k][i] = A[i][6] / A[i][i];
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const double u = 2. * x / w - 1, v = 2. * y / h - 1; for (int k = 0; k < 3; k++) c->bg[3 * ((size_t)y * w + x) + (size_t)k] = (float)geo_clamp(q[k][0] + q[k][1] * u + q[k][2] * v + q[k][3] * u * u + q[k][4] * v * v + q[k][5] * u * v, 0, 255); }
}
/* preenche o alfa de px. 1: ok; 0: a borda nao e lisa; 2: o objeto se confunde com o fundo */
static int ob_mask(uint8_t *px, int w, int h) {
    const size_t N = (size_t)w * h; ObCut c = {px, w, h, xalloc(N * 3, sizeof(float)), xalloc(N, 1), xalloc(N, sizeof(int)), 0, 0}; int ok = 0, near = 0; ob_fit(&c);
    for (int x = 0; x < w; x++) near += (ob_far(&c, (size_t)x) < 26) + (ob_far(&c, N - 1 - (size_t)x) < 26); for (int y = 0; y < h; y++) near += (ob_far(&c, (size_t)y * w) < 26) + (ob_far(&c, (size_t)y * w + w - 1) < 26);
    if (near > 2 * (w + h) * 85 / 100) {
        for (int x = 0; x < w; x++) { ob_push(&c, (size_t)x); ob_push(&c, N - 1 - (size_t)x); } for (int y = 0; y < h; y++) { ob_push(&c, (size_t)y * w); ob_push(&c, (size_t)y * w + w - 1); } ob_flood(&c);
        for (int y = 3; y < h - 3; y += 2) for (int x = 3; x < w - 3; x += 2) { const size_t i = (size_t)y * w + x; if (c.out[i] || ob_far(&c, i) > 7) continue; int all = 1; for (int b = -3; b <= 3 && all; b++) for (int a = -3; a <= 3 && all; a++) all = ob_far(&c, i + (size_t)((long)b * w + a)) <= 7; if (all) { ob_push(&c, i); ob_flood(&c); } }
        /* sombra colada ao pe do objeto tem degrau: sai uma casca fina com o tom do fundo */
        c.peel = 1; for (int t = 0; t < 5; t++) { c.top = 0; for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) { const size_t i = (size_t)y * w + x; if (!c.out[i] && (c.out[i - 1] || c.out[i + 1] || c.out[i - (size_t)w] || c.out[i + (size_t)w]) && ob_shade(&c, i)) c.st[c.top++] = (int)i; } for (size_t k = 0; k < c.top; k++) c.out[c.st[k]] = 1; }
        /* contorno de verdade e um degrau: onde a cor muda devagar, a inundacao entrou no objeto */
        size_t edge = 0, weak = 0; const int m = (w > h ? w : h) > 900 ? (w > h ? w : h) * 3 / 768 : 3;      /* 3 pontos numa imagem de 768 */ for (int y = m; y < h - m; y++) for (int x = m; x < w - m; x++) { const size_t i = (size_t)y * w + x; if (c.out[i]) continue; const long D[4] = {-1, 1, -w, w}; for (int k = 0; k < 4; k++) if (c.out[(size_t)((long)i + D[k])]) { const size_t in = (size_t)((long)i - m * D[k]); edge++; const size_t of = (size_t)((long)i + m * D[k]); int d = 0; for (int q = 0; q < 3; q++) { const int e = abs(px[4 * in + (size_t)q] - px[4 * of + (size_t)q]); if (e > d) d = e; } weak += !c.out[in] && d < 22; } }
        ok = weak * 100 > edge * 16 ? 2 : 1;
        for (size_t i = 0; i < N; i++) { const int x = (int)(i % (size_t)w), y = (int)(i / (size_t)w); int s = 0, n = 0; for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) if (x + a >= 0 && x + a < w && y + b >= 0 && y + b < h) { n++; s += !c.out[(size_t)(y + b) * w + (size_t)(x + a)]; } px[4 * i + 3] = c.out[i] ? 0 : (uint8_t)(s * 255 / n); }      /* a borda perde meio ponto: nada do fundo fica */
    }
    free(c.bg); free(c.out); free(c.st); return ok;
}
