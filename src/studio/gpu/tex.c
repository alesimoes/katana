/* ---------- studio/gpu/tex.c: texturas comprimidas (BC7 modo 6, BC5) e sob demanda ----------
 * Cada textura sobe primeiro so com os niveis pequenos. O shader anota o nivel que quis (menor por textura); sg_tex_feed sobe o que falta. */
#define SG_TEX_TAIL 128          /* lado do maior nivel que sempre fica na placa */
typedef struct { const VwTex *t; int kind, slot, top, want; SvImg im; } SgTex;      /* kind: 0 cor sRGB, 1 dados, 2 normal; top: maior nivel (menor numero) que esta na placa */
typedef struct { SgTex *t; int n; size_t budget; } SgTexSet;

static const uint8_t SG_BW[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
static void sg_bits(uint8_t *o, int *at, uint32_t v, int n) { for (int i = 0; i < n; i++, (*at)++) if (v >> i & 1) o[*at >> 3] |= (uint8_t)(1 << (*at & 7)); }
static void sg_bc7_ends(const float e[2][4], int q[2][4], int p[2], float r[2][4]) {      /* 7 bits e um bit comum aos quatro canais */
    for (int k = 0; k < 2; k++) { float best = 1e30f; for (int b = 0; b < 2; b++) { float s = 0; int t[4]; for (int c = 0; c < 4; c++) { t[c] = (int)vw_clampf((e[k][c] - (float)b) * .5f + .5f, 0, 127); const float d = (float)(t[c] * 2 + b) - e[k][c]; s += d * d; } if (s < best) { best = s; p[k] = b; memcpy(q[k], t, sizeof t); } } for (int c = 0; c < 4; c++) r[k][c] = (float)(q[k][c] * 2 + p[k]); }
}
static float sg_bc7_pick(const float px[16][4], const float r[2][4], int *ix) {
    float d[4], dd = 0, err = 0; for (int c = 0; c < 4; c++) { d[c] = r[1][c] - r[0][c]; dd += d[c] * d[c]; }
    for (int i = 0; i < 16; i++) { float t = 0; for (int c = 0; c < 4; c++) t += (px[i][c] - r[0][c]) * d[c]; int g = dd > 0 ? (int)vw_clampf(t / dd * 15 + .5f, 0, 15) : 0; float best = 1e30f; int bi = g; for (int k = g - 1; k <= g + 1; k++) { if (k < 0 || k > 15) continue; float s = 0; for (int c = 0; c < 4; c++) { const float v = r[0][c] + d[c] * SG_BW[k] / 64.f - px[i][c]; s += v * v; } if (s < best) { best = s; bi = k; } } ix[i] = bi; err += best; }
    return err;
}
static void sg_bc7(const uint8_t *src[16], uint8_t *o) {
    float px[16][4], m[4] = {0}, C[4][4] = {{0}}, v[4] = {1, 1, 1, 1}; for (int i = 0; i < 16; i++) for (int c = 0; c < 4; c++) m[c] += (px[i][c] = src[i][c]) / 16; for (int i = 0; i < 16; i++) for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) C[a][b] += (px[i][a] - m[a]) * (px[i][b] - m[b]);
    for (int it = 0; it < 6; it++) { float w[4], l = 0; for (int a = 0; a < 4; a++) { w[a] = 0; for (int b = 0; b < 4; b++) w[a] += C[a][b] * v[b]; l = fmaxf(l, fabsf(w[a])); } if (l < 1e-6f) break; for (int a = 0; a < 4; a++) v[a] = w[a] / l; }
    { float l = 0; for (int a = 0; a < 4; a++) l += v[a] * v[a]; l = sqrtf(l); for (int a = 0; a < 4; a++) v[a] /= l; }
    float lo = 1e9f, hi = -1e9f; for (int i = 0; i < 16; i++) { float t = 0; for (int c = 0; c < 4; c++) t += (px[i][c] - m[c]) * v[c]; lo = fminf(lo, t); hi = fmaxf(hi, t); }
    float e[2][4], r[2][4]; for (int c = 0; c < 4; c++) { e[0][c] = vw_clampf(m[c] + v[c] * lo, 0, 255); e[1][c] = vw_clampf(m[c] + v[c] * hi, 0, 255); } int q[2][4], p[2], ix[16]; sg_bc7_ends(e, q, p, r); float err = sg_bc7_pick(px, r, ix);
    for (int it = 0; it < 2 && err > 0; it++) {      /* pontas por minimos quadrados para os indices achados */
        float aa = 0, ab = 0, bb = 0, x[4] = {0}, y[4] = {0}; for (int i = 0; i < 16; i++) { const float b = SG_BW[ix[i]] / 64.f, a = 1 - b; aa += a * a; ab += a * b; bb += b * b; for (int c = 0; c < 4; c++) { x[c] += a * px[i][c]; y[c] += b * px[i][c]; } } const float D = aa * bb - ab * ab; if (fabsf(D) < 1e-6f) break;
        for (int c = 0; c < 4; c++) { e[0][c] = vw_clampf((x[c] * bb - y[c] * ab) / D, 0, 255); e[1][c] = vw_clampf((y[c] * aa - x[c] * ab) / D, 0, 255); } int q2[2][4], p2[2], i2[16]; float r2[2][4]; sg_bc7_ends(e, q2, p2, r2); const float e2 = sg_bc7_pick(px, r2, i2); if (e2 >= err) break; err = e2; memcpy(q, q2, sizeof q); memcpy(p, p2, sizeof p); memcpy(ix, i2, sizeof ix);
    }
    int s = 0; if (ix[0] > 7) { s = 1; for (int i = 0; i < 16; i++) ix[i] = 15 - ix[i]; } memset(o, 0, 16); int at = 0; sg_bits(o, &at, 64, 7); for (int c = 0; c < 4; c++) { sg_bits(o, &at, (uint32_t)q[s][c], 7); sg_bits(o, &at, (uint32_t)q[!s][c], 7); } sg_bits(o, &at, (uint32_t)p[s], 1); sg_bits(o, &at, (uint32_t)p[!s], 1); for (int i = 0; i < 16; i++) sg_bits(o, &at, (uint32_t)ix[i], i ? 4 : 3);
}
static void sg_bc4(const uint8_t *src[16], int c, uint8_t *o) {
    int lo = 255, hi = 0; for (int i = 0; i < 16; i++) { const int v = src[i][c]; if (v < lo) lo = v; if (v > hi) hi = v; } memset(o, 0, 8); o[0] = (uint8_t)hi; o[1] = (uint8_t)lo; if (hi == lo) return; int at = 16;
    for (int i = 0; i < 16; i++) { const int k = ((src[i][c] - lo) * 14 + (hi - lo)) / (2 * (hi - lo)); sg_bits(o, &at, k == 7 ? 0u : k == 0 ? 1u : (uint32_t)(8 - k), 3); }      /* 0 = hi, 1 = lo, 2..7 de hi para lo */
}
typedef struct { const uint8_t *px; int w, h, kind; uint8_t *o; } SgBcJob;
static void sg_bc_row(void *ctx, int y) {
    const SgBcJob *j = ctx; const int bw = (j->w + 3) / 4; for (int x = 0; x < bw; x++) { const uint8_t *s[16]; for (int i = 0; i < 16; i++) { int X = x * 4 + (i & 3), Y = y * 4 + (i >> 2); if (X >= j->w) X = j->w - 1; if (Y >= j->h) Y = j->h - 1; s[i] = j->px + ((size_t)Y * j->w + X) * 4; } uint8_t *o = j->o + ((size_t)y * bw + x) * 16; if (j->kind == 2) { sg_bc4(s, 0, o); sg_bc4(s, 1, o + 8); } else sg_bc7(s, o); }
}
static int sg_tex_up(SgTex *t, int top) {      /* refaz a imagem com os niveis de top em diante */
    const VwTex *v = t->t; SvImg im = sv_img(v->lw[top], v->lh[top], v->nl - top, t->kind == 2 ? VK_FORMAT_BC5_UNORM_BLOCK : t->kind ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_BC7_SRGB_BLOCK); if (!im.i) return 0;
    for (int k = top; k < v->nl; k++) { const size_t n = (size_t)((v->lw[k] + 3) / 4) * (size_t)((v->lh[k] + 3) / 4) * 16; uint8_t *b = xalloc(n, 1); SgBcJob j = {v->px[k], v->lw[k], v->lh[k], t->kind, b}; sg_par((v->lh[k] + 3) / 4, sg_bc_row, &j); const int ok = sv_img_put(&im, k - top, b, n); free(b); if (!ok) return 0; }
    if (!sv_cut()) return 0; sv_tex_set(t->slot, im.v); sv_img_free(&t->im); t->im = im; t->top = top; return 1;
}
static int sg_tex_add(SgTexSet *s, const VwTex *t, int kind) {
    for (int i = 0; i < s->n; i++) if (s->t[i].t == t && s->t[i].kind == kind) return i; if (s->n >= SV_NTEX) return -1;
    s->t = realloc(s->t, (size_t)(s->n + 1) * sizeof *s->t); if (!s->t) abort(); SgTex *q = &s->t[s->n]; memset(q, 0, sizeof *q); q->t = t; q->kind = kind; q->slot = s->n; int top = 0; while (top < t->nl - 1 && (t->lw[top] > SG_TEX_TAIL || t->lh[top] > SG_TEX_TAIL)) top++; if (!sg_tex_up(q, top)) return -1; return s->n++;
}
/* want[i]: menor nivel pedido, em 1/16, contado da textura inteira. Devolve quantas mudaram. Quem estoura o teto fica como esta */
static int sg_tex_feed(SgTexSet *s, const uint32_t *want) {
    int c = 0; for (int i = 0; i < s->n; i++) { SgTex *t = &s->t[i]; if (want[i] == 0xffffffffu) continue; int k = (int)(want[i] / 16); if (k > t->t->nl - 1) k = t->t->nl - 1; if (k >= t->top) continue; while (k < t->top && SV.used + (size_t)t->t->lw[k] * t->t->lh[k] * 4 / 3 > s->budget) k++; if (k < t->top && sg_tex_up(t, k)) c++; }
    return c;
}
static void sg_tex_free(SgTexSet *s) { for (int i = 0; i < s->n; i++) sv_img_free(&s->t[i].im); free(s->t); memset(s, 0, sizeof *s); }
