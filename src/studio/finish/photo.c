/* ---------- studio/finish/photo.c: a cor da foto de volta no objeto ----------
 * A rede da a forma certa com a cor aproximada: a palha sai salmao, a madeira sai lisa. A foto de onde o objeto veio tem as duas coisas. Aqui a camera da foto
 * e achada pela silhueta e pela cor; dai saem (1) uma tabela da cor da rede para a cor da foto, que vale no objeto inteiro, e (2) o desenho fino da foto,
 * sem a luz dela (dividido pela media em volta), nas faces que ela mostra e nas espelhadas, quando o objeto e simetrico. */
typedef struct { double yaw, pitch, roll, per, s, cx, cy; } SmfPose;      /* graus; per: tamanho do objeto / distancia da camera; s: pixels por tamanho do objeto */
typedef struct { int nv, nt; GV3 *p; const int (*t)[3]; float (*c)[3]; } SmfToy;      /* posicao com o centro em 0 e tamanho 1; cor sRGB */
typedef struct { int w, h; float *rgb; uint8_t *in; float bg[3]; int plain; } SmfShot;      /* cor sRGB 0..1; in: dentro do objeto; bg: a cor do fundo, quando ele e liso */
enum { SMF_LUT = 17 };
typedef struct { int w, h; GV3 ctr, eye; double D; SmfPose q; GV3 r, u, d; float *z, *px; float lut[SMF_LUT * SMF_LUT * SMF_LUT][3]; int mx, mz; double fit, moved; struct SmfWeave *weave; } SmfPhoto;      /* px: cor linear e peso por ponto da foto; mx, mz: o objeto e o seu espelho em X, em Z */
static void smf_pose_axes(const SmfPose *q, GV3 *r, GV3 *u, GV3 *d) {
    const double y = q->yaw * GEO_PI / 180, p = q->pitch * GEO_PI / 180, a = q->roll * GEO_PI / 180; *d = gv(sin(y) * cos(p), sin(p), cos(y) * cos(p)); const GV3 r0 = gv(cos(y), 0, -sin(y)), u0 = gv_cross(*d, r0);
    *r = gv_add(gv_mul(r0, cos(a)), gv_mul(u0, sin(a))); *u = gv_sub(gv_mul(u0, cos(a)), gv_mul(r0, sin(a)));
}
/* desenha o boneco na foto reduzida k vezes; z: 1e30 fora; rgb pode faltar. X, Y, Z: rascunho por vertice */
static void smf_toy_draw(const SmfToy *m, const SmfPose *q, int W, int H, double k, float *z, float *rgb, float *X) {
    GV3 r, u, d; smf_pose_axes(q, &r, &u, &d); float *Y = X + m->nv, *Z = Y + m->nv; for (size_t i = 0; i < (size_t)W * H; i++) z[i] = -1e30f;
    for (int i = 0; i < m->nv; i++) { const double e = gv_dot(m->p[i], d), f = q->s / fmax(.05, 1 - q->per * e) * k; X[i] = (float)(q->cx * k + f * gv_dot(m->p[i], r)); Y[i] = (float)(q->cy * k - f * gv_dot(m->p[i], u)); Z[i] = (float)e; }
    for (int t = 0; t < m->nt; t++) {
        const int a = m->t[t][0], b = m->t[t][1], c = m->t[t][2]; const float A = (X[b] - X[a]) * (Y[c] - Y[a]) - (X[c] - X[a]) * (Y[b] - Y[a]); if (fabsf(A) < 1e-9f) continue;
        const int x0 = (int)fmaxf(0, ceilf(fminf(X[a], fminf(X[b], X[c])) - .5f)), x1 = (int)fminf((float)W - 1, floorf(fmaxf(X[a], fmaxf(X[b], X[c])) - .5f)), y0 = (int)fmaxf(0, ceilf(fminf(Y[a], fminf(Y[b], Y[c])) - .5f)), y1 = (int)fminf((float)H - 1, floorf(fmaxf(Y[a], fmaxf(Y[b], Y[c])) - .5f));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            const float px = (float)x + .5f - X[a], py = (float)y + .5f - Y[a], v = (px * (Y[c] - Y[a]) - (X[c] - X[a]) * py) / A, w = ((X[b] - X[a]) * py - px * (Y[b] - Y[a])) / A; if (v < 0 || w < 0 || v + w > 1) continue;
            const float e = Z[a] + v * (Z[b] - Z[a]) + w * (Z[c] - Z[a]); const size_t i = (size_t)y * W + x; if (e <= z[i]) continue; z[i] = e; if (rgb) for (int n = 0; n < 3; n++) rgb[3 * i + n] = m->c[a][n] + v * (m->c[b][n] - m->c[a][n]) + w * (m->c[c][n] - m->c[a][n]);
        }
    }
}
static SmfShot smf_shot_half(const SmfShot *a, int k) {
    SmfShot o = {a->w / k, a->h / k, NULL, NULL, {0}, 0}; o.rgb = xalloc((size_t)o.w * o.h, 12); o.in = xalloc((size_t)o.w * o.h, 1);
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { float c[3] = {0}; int n = 0; for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) { const size_t q = (size_t)(y * k + j) * a->w + (x * k + i); if (a->in[q]) { n++; for (int e = 0; e < 3; e++) c[e] += a->rgb[3 * q + e]; } } const size_t q = (size_t)y * o.w + x; o.in[q] = 2 * n >= k * k; for (int e = 0; e < 3; e++) o.rgb[3 * q + e] = n ? c[e] / (float)n : 0; } return o;
}
typedef struct { const SmfToy *m; const SmfShot *s; double k; float *z, *rgb, *X; } SmfPoseTry;
static double smf_pose_score(const SmfPoseTry *t, const SmfPose *q, double *iou) {      /* sobreposicao das silhuetas + semelhanca do desenho de cor */
    const int W = t->s->w, H = t->s->h; smf_toy_draw(t->m, q, W, H, t->k, t->z, t->rgb, t->X); size_t un = 0, in = 0; double a[3] = {0}, b[3] = {0}, ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < (size_t)W * H; i++) { const int m = t->z[i] > -1e29f, s = t->s->in[i]; un += m || s; if (m && s) { in++; for (int e = 0; e < 3; e++) { a[e] += t->rgb[3 * i + e]; b[e] += t->s->rgb[3 * i + e]; } } }
    if (iou) *iou = un ? (double)in / un : 0; if (!in) return 0; for (int e = 0; e < 3; e++) { a[e] /= in; b[e] /= in; }
    for (size_t i = 0; i < (size_t)W * H; i++) if (t->z[i] > -1e29f && t->s->in[i]) for (int e = 0; e < 3; e++) { const double x = t->rgb[3 * i + e] - a[e], y = t->s->rgb[3 * i + e] - b[e]; ab += x * y; aa += x * x; bb += y * y; }
    const double var = sqrt(aa * bb) / (3. * in); return (double)in / un + .35 * (ab / (sqrt(aa * bb) + 1e-9)) * var / (var + .0015);      /* objeto de uma cor so: a cor nao decide */
}
static void smf_pose_fill(const SmfPoseTry *t, SmfPose *q, const double *bx) {      /* s, cx e cy pela caixa da silhueta (bx: x0 y0 x1 y1 na foto inteira) */
    GV3 r, u, d; smf_pose_axes(q, &r, &u, &d); double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30; for (int i = 0; i < t->m->nv; i++) { const double f = 1 / fmax(.05, 1 - q->per * gv_dot(t->m->p[i], d)), x = f * gv_dot(t->m->p[i], r), y = -f * gv_dot(t->m->p[i], u); x0 = fmin(x0, x); x1 = fmax(x1, x); y0 = fmin(y0, y); y1 = fmax(y1, y); }
    q->s = sqrt((bx[2] - bx[0]) * (bx[3] - bx[1]) / fmax(1e-9, (x1 - x0) * (y1 - y0))); q->cx = (bx[0] + bx[2]) / 2 - q->s * (x0 + x1) / 2; q->cy = (bx[1] + bx[3]) / 2 - q->s * (y0 + y1) / 2;
}
typedef struct { SmfPose q; double v; } SmfCand;
typedef struct { const SmfToy *m; const SmfShot *lo, *mid; double klo, kmid; const double *bx; SmfCand *c; int n; int fine, front; } SmfHunt;      /* front: pessoa desenhada de frente; o contorno de uma cabeca a 45 graus tambem casa, e a foto iria para a bochecha */
static double smf_ahead(const SmfPose *q) { const double y = fmod(fmod(q->yaw, 360) + 540, 360) - 180; return .004 * (fabs(y) + fabs(q->pitch) + fabs(q->roll)); }      /* na duvida, de frente */
static int smf_sideways(const SmfPose *q) { const double y = fmod(fmod(q->yaw, 360) + 540, 360) - 180; return fabs(y) > 20 || fabs(q->pitch) > 20 || fabs(q->roll) > 10; }
static void smf_hunt_job(void *p, int i) {
    SmfHunt *h = p; const SmfShot *s = h->fine ? h->mid : h->lo; const size_t N = (size_t)s->w * s->h; SmfPoseTry t = {h->m, s, h->fine ? h->kmid : h->klo, xalloc(N, 4), xalloc(N, 12), xalloc((size_t)h->m->nv, 12)}; const int a = h->fine ? i : h->n * i / 32, b = h->fine ? i + 1 : h->n * (i + 1) / 32;
    for (int k = a; k < b; k++) {
        SmfCand *c = &h->c[k]; if (!h->fine && h->front && smf_sideways(&c->q)) { c->v = -1e9; continue; } if (!h->fine) { smf_pose_fill(&t, &c->q, h->bx); c->v = smf_pose_score(&t, &c->q, NULL) - (h->front ? smf_ahead(&c->q) : 0); continue; }
        double st[7] = {5, 5, 2, .08, .03 * c->q.s, .02 * c->q.s, .02 * c->q.s}; c->v = smf_pose_score(&t, &c->q, NULL) - (h->front ? smf_ahead(&c->q) : 0);
        for (int it = 0; it < 60; it++) { int any = 0; for (int e = 0; e < 7; e++) for (int g = -1; g < 2; g += 2) { SmfPose q = c->q; (&q.yaw)[e] += g * st[e]; if (q.per < 0 || q.per > .9 || (h->front && smf_sideways(&q))) continue; if (e < 4) { SmfPose f = q; smf_pose_fill(&t, &f, h->bx); const double w = smf_pose_score(&t, &f, NULL) - (h->front ? smf_ahead(&f) : 0); if (w > c->v + 1e-6) { c->v = w; c->q = f; any = 1; continue; } } const double v = smf_pose_score(&t, &q, NULL) - (h->front ? smf_ahead(&q) : 0); if (v > c->v + 1e-6) { c->v = v; c->q = q; any = 1; } } if (!any) { if (st[0] < .1) break; for (int e = 0; e < 7; e++) st[e] *= .5; } }
    }
    free(t.z); free(t.rgb); free(t.X);
}
static int smf_cand_cmp(const void *a, const void *b) { const double x = ((const SmfCand *)a)->v, y = ((const SmfCand *)b)->v; return x < y ? 1 : x > y ? -1 : 0; }
static int smf_photo_open(const char *path, SmfShot *s, double *bx) {      /* PNG com transparencia: o recorte que foi para a rede */
    size_t n; uint8_t *f = si_read(path, &n, (size_t)64 << 20); if (!f) return 0; Img im; char e[200] = ""; const int w = im_want_alpha; im_want_alpha = 1; const int ok = img_decode(f, n, &im, 0, e, sizeof e); im_want_alpha = w; free(f); if (!ok) return 0; if (!im.alpha) { free(im.rgb); return 0; }
    s->w = im.w; s->h = im.h; const size_t N = (size_t)im.w * im.h; s->rgb = xalloc(N, 12); s->in = xalloc(N, 1); bx[0] = bx[1] = 1e30; bx[2] = bx[3] = -1e30; size_t in = 0;
    for (size_t i = 0; i < N; i++) { for (int c = 0; c < 3; c++) s->rgb[3 * i + c] = (float)im.rgb[3 * i + c] / 255; if (im.alpha[i] > 128) { s->in[i] = 1; in++; const double x = (double)(i % (size_t)im.w), y = (double)(i / (size_t)im.w); bx[0] = fmin(bx[0], x); bx[1] = fmin(bx[1], y); bx[2] = fmax(bx[2], x + 1); bx[3] = fmax(bx[3], y + 1); } }
    double b[3] = {0}, q[3] = {0}; size_t nb = 0; for (size_t i = 0; i < N; i++) if (im.alpha[i] < 20) { nb++; for (int c = 0; c < 3; c++) { const double v = s->rgb[3 * i + c]; b[c] += v; q[c] += v * v; } }
    s->plain = nb > N / 20; for (int c = 0; c < 3 && nb; c++) { b[c] /= (double)nb; s->bg[c] = (float)b[c]; s->plain &= q[c] / (double)nb - b[c] * b[c] < .05 * .05; } if (b[0] + b[1] + b[2] < .06) s->plain = 0;      /* preto: o recorte apagou o fundo */
    free(im.rgb); free(im.alpha); return in > 1000 && in < N;
}
/* media em volta, so com os pontos que valem: tres passadas de caixa nos dois sentidos. v [N][4]: cor vezes peso, e peso */
static void smf_soft(float *v, int W, int H, int r) {
    float *o = xalloc((size_t)(W > H ? W : H), 16); for (int it = 0; it < 6; it++) { const int L = it & 1 ? H : W, M = it & 1 ? W : H; const size_t st = it & 1 ? (size_t)W : 1, sm = it & 1 ? 1 : (size_t)W;
        for (int j = 0; j < M; j++) { float *p = v + 4 * (size_t)j * sm; double s[4] = {0}; for (int i = -r; i < L; i++) { for (int c = 0; c < 4; c++) { if (i + r < L) s[c] += p[4 * (size_t)(i + r) * st + c]; if (i - r - 1 >= 0) s[c] -= p[4 * (size_t)(i - r - 1) * st + c]; if (i >= 0) o[4 * i + c] = (float)(s[c] / (2 * r + 1)); } } for (int i = 0; i < L; i++) memcpy(p + 4 * (size_t)i * st, o + 4 * i, 16); } } free(o);
}
static float smf_lin1(float c) { return c <= .04045f ? c / 12.92f : powf((c + .055f) / 1.055f, 2.4f); }
static float smf_enc1(float c) { return c <= .0031308f ? 12.92f * c : 1.055f * powf(c, 1 / 2.4f) - .055f; }
#include "studio/finish/carry.c"
static void smf_photo_free(SmfPhoto *f) { if (f) { free(f->z); free(f->px); smf_weave_free(f->weave); free(f); } }
static void smf_lut_at(const SmfPhoto *f, const float *s, float *o) {      /* s, o: sRGB */
    float w[3]; int a[3]; for (int e = 0; e < 3; e++) { const float x = fminf(fmaxf(s[e], 0), 1) * (SMF_LUT - 1); a[e] = (int)x; if (a[e] > SMF_LUT - 2) a[e] = SMF_LUT - 2; w[e] = x - (float)a[e]; } o[0] = o[1] = o[2] = 0;
    for (int k = 0; k < 8; k++) { const float g = (k & 1 ? w[0] : 1 - w[0]) * (k & 2 ? w[1] : 1 - w[1]) * (k & 4 ? w[2] : 1 - w[2]); const float *q = f->lut[((a[2] + (k >> 2)) * SMF_LUT + a[1] + (k >> 1 & 1)) * SMF_LUT + a[0] + (k & 1)]; for (int e = 0; e < 3; e++) o[e] += g * q[e]; } for (int e = 0; e < 3; e++) o[e] = fminf(fmaxf(o[e] + s[e], 0), 1);
}
typedef struct { SmfPhoto *f; const float (*s)[6]; int n; } SmfLearn;
static void smf_learn_job(void *q, int b) {
    SmfLearn *l = q; for (int g = 0; g < SMF_LUT; g++) for (int r = 0; r < SMF_LUT; r++) { const float x[3] = {(float)r / (SMF_LUT - 1), (float)g / (SMF_LUT - 1), (float)b / (SMF_LUT - 1)}; double w = 2, o[3] = {0};      /* 2: sem exemplo perto, a cor fica como esta */
        for (int i = 0; i < l->n; i++) { const float *s = l->s[i]; const float d = (s[0] - x[0]) * (s[0] - x[0]) + (s[1] - x[1]) * (s[1] - x[1]) + (s[2] - x[2]) * (s[2] - x[2]), k = expf(-d / (2 * .07f * .07f)); w += k; for (int e = 0; e < 3; e++) o[e] += k * (s[3 + e] - s[e]); } for (int e = 0; e < 3; e++) o[e] /= w;
        const double L = .30 * o[0] + .59 * o[1] + .11 * o[2]; for (int e = 0; e < 3; e++) l->f->lut[(b * SMF_LUT + g) * SMF_LUT + r][e] = (float)(o[e] - (L < 0 ? .75 * L : 0)); }      /* mais escuro na foto e quase sempre a sombra dela, nao a tinta: o branco continua branco */
}
/* o objeto e igual ao seu espelho no eixo ax? */
static int smf_mirror(const GeoMesh *l, const GeoBvh *b, GV3 c, int ax, double D) { double s = 0; int n = 0; for (int i = 0; i < l->nv; i += l->nv / 1500 + 1) { GV3 p = l->p[i]; if (ax) p.z = 2 * c.z - p.z; else p.x = 2 * c.x - p.x; const double d = geo_nearest(b, p, .05 * D, NULL); s += d < 0 ? .05 * D : d; n++; } return n && s / n < .004 * D; }
/* a rede poe olhos, nariz e boca um pouco fora de onde a foto os tem, e a camera so acerta o contorno: a foto projetada assim pinta a boca no bigode.
 * Aqui a foto e puxada para cima do desenho da propria rede: uma grade de nos, cada um acha o deslocamento em que o pedaco da foto mais se parece com o
 * pedaco do objeto (correlacao, que nao liga para a claridade), do grosso para o fino, e os vizinhos alisam o campo; onde nao ha desenho vale o deles */
enum { SMF_STEP = 8 };
typedef struct { const float *R, *F; const uint8_t *M, *in; int W, H, gw, gh, rad, far; float (*d)[2], (*nd)[2], *conf; } SmfAlign;
static void smf_align_px(const float *F, int W, int H, float x, float y, float *o) { x = fminf(fmaxf(x, 0), (float)W - 1.01f); y = fminf(fmaxf(y, 0), (float)H - 1.01f); const int X = (int)x, Y = (int)y; const float u = x - (float)X, v = y - (float)Y; const float *a = F + 3 * ((size_t)Y * W + X), *b = a + 3 * (size_t)W; for (int e = 0; e < 3; e++) o[e] = (1 - v) * ((1 - u) * a[e] + u * a[3 + e]) + v * ((1 - u) * b[e] + u * b[3 + e]); }
static void smf_align_job(void *q, int j) {
    SmfAlign *a = q; const int r = a->rad, n = 2 * r + 1; float *w = xalloc((size_t)n * n, 4), *t = xalloc((size_t)n * n, 12);
    for (int i = 0; i < a->gw; i++) {
        const size_t k = (size_t)j * a->gw + i; const int cx = (i + 1) * SMF_STEP, cy = (j + 1) * SMF_STEP; a->nd[k][0] = a->d[k][0]; a->nd[k][1] = a->d[k][1]; a->conf[k] = 0; if (!a->M[(size_t)cy * a->W + cx] || !a->in[(size_t)cy * a->W + cx]) continue;
        double sw = 0, m[3] = {0}, va = 0; for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) { const int X = cx + x, Y = cy + y, p = (y + r) * n + x + r; w[p] = 0; if (X < 0 || Y < 0 || X >= a->W || Y >= a->H || !a->M[(size_t)Y * a->W + X]) continue; w[p] = expf(-(float)(x * x + y * y) * 2 / (float)(r * r)); sw += w[p]; for (int e = 0; e < 3; e++) m[e] += w[p] * (t[3 * p + e] = a->R[3 * ((size_t)Y * a->W + X) + e]); }
        for (int p = 0; p < n * n; p++) for (int e = 0; e < 3 && w[p] > 0; e++) { t[3 * p + e] -= (float)(m[e] / sw); va += w[p] * t[3 * p + e] * t[3 * p + e]; } if (va / sw < .0006) continue;
        double best = -1e9; for (int dy = -a->far; dy <= a->far; dy++) for (int dx = -a->far; dx <= a->far; dx++) {
            double b1[3] = {0}, bb = 0, ab = 0; for (int p = 0; p < n * n; p++) { if (!(w[p] > 0)) continue; float c[3]; smf_align_px(a->F, a->W, a->H, (float)(cx + p % n - r + dx) + a->d[k][0], (float)(cy + p / n - r + dy) + a->d[k][1], c); for (int e = 0; e < 3; e++) { b1[e] += w[p] * c[e]; bb += w[p] * c[e] * c[e]; ab += w[p] * t[3 * p + e] * c[e]; } }
            for (int e = 0; e < 3; e++) bb -= b1[e] * b1[e] / sw; const double v = ab / sqrt(va * fmax(bb, 0) + 1e-9) - .0006 * (dx * dx + dy * dy); if (v > best) { best = v; a->nd[k][0] = a->d[k][0] + (float)dx; a->nd[k][1] = a->d[k][1] + (float)dy; }
        }
        a->conf[k] = (float)(fmax(0, best - .3) * fmin(1, va / sw / .004) * 1.2);
    }
    free(w); free(t);
}
/* muda sh no lugar; devolve o deslocamento medio, em pontos da foto */
static double smf_align(const SmfToy *m, const SmfPose *q, SmfShot *sh, int k) {
    SmfShot md = smf_shot_half(sh, k); const size_t N = (size_t)md.w * md.h; float *z = xalloc(N, 4), *R = xalloc(N, 12), *X = xalloc((size_t)m->nv + 1, 12); smf_toy_draw(m, q, md.w, md.h, 1. / k, z, R, X); free(X);
    uint8_t *M = xalloc(N, 1); for (size_t i = 0; i < N; i++) { M[i] = z[i] > -1e29f; if (!M[i]) R[3 * i] = R[3 * i + 1] = R[3 * i + 2] = 0; } free(z);
    SmfAlign a = {R, md.rgb, M, md.in, md.w, md.h, (md.w - 1) / SMF_STEP, (md.h - 1) / SMF_STEP, 0, 0, NULL, NULL, NULL}; if (a.gw < 4 || a.gh < 4) { free(R); free(M); free(md.rgb); free(md.in); return 0; }
    const size_t G = (size_t)a.gw * a.gh; a.d = xalloc(G, 8); a.nd = xalloc(G, 8); a.conf = xalloc(G, 4); float (*t)[2] = xalloc(G, 8); static const int lv[3][2] = {{22, 12}, {14, 6}, {9, 4}};
    for (int l = 0; l < 3; l++) {
        a.rad = lv[l][0]; a.far = lv[l][1]; smf_each(a.gh, smf_align_job, &a);
        for (int it = 0; it < 60; it++) {      /* cada no fica entre o que mediu e a media dos vizinhos */
            for (int y = 0; y < a.gh; y++) for (int x = 0; x < a.gw; x++) { const size_t i = (size_t)y * a.gw + x, n[4] = {y ? i - (size_t)a.gw : i, y < a.gh - 1 ? i + (size_t)a.gw : i, x ? i - 1 : i, x < a.gw - 1 ? i + 1 : i}; for (int e = 0; e < 2; e++) t[i][e] = (a.conf[i] * a.nd[i][e] + .25f * (a.d[n[0]][e] + a.d[n[1]][e] + a.d[n[2]][e] + a.d[n[3]][e])) / (a.conf[i] + 1); }
            memcpy(a.d, t, G * 8);
        }
    }
    const int W = sh->w, H = sh->h; float *o = xalloc((size_t)W * H, 12); uint8_t *in = xalloc((size_t)W * H, 1); double sum = 0; size_t ns = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const float gx = fminf(fmaxf(((float)x + .5f) / (float)(k * SMF_STEP) - 1, 0), (float)a.gw - 1.01f), gy = fminf(fmaxf(((float)y + .5f) / (float)(k * SMF_STEP) - 1, 0), (float)a.gh - 1.01f); const int X0 = (int)gx, Y0 = (int)gy; const float u = gx - (float)X0, v = gy - (float)Y0; const float (*c)[2] = (const float (*)[2])a.d + (size_t)Y0 * a.gw + X0; float d[2]; for (int e = 0; e < 2; e++) d[e] = (float)k * ((1 - v) * ((1 - u) * c[0][e] + u * c[1][e]) + v * ((1 - u) * c[a.gw][e] + u * c[a.gw + 1][e]));
        const size_t i = (size_t)y * W + x; const int sx = (int)lroundf((float)x + d[0]), sy = (int)lroundf((float)y + d[1]); in[i] = sx >= 0 && sy >= 0 && sx < W && sy < H && sh->in[(size_t)sy * W + sx]; smf_align_px(sh->rgb, W, H, (float)x + d[0], (float)y + d[1], o + 3 * i); if (in[i]) { sum += hypotf(d[0], d[1]); ns++; }
    }
    free(sh->rgb); free(sh->in); sh->rgb = o; sh->in = in; free(R); free(M); free(md.rgb); free(md.in); free(a.d); free(a.nd); free(a.conf); free(t); return ns ? sum / (double)ns : 0;
}
/* NULL: a foto nao serve ou a camera nao foi achada; l: a malha final, no lugar */
static SmfPhoto *smf_photo(const SmfHigh *h, const GeoBvh *b, const int *map, const GeoMesh *l, const char *path, double *fit) {
    SmfShot sh = {0}; double bx[4]; *fit = 0; if (!smf_photo_open(path, &sh, bx)) { free(sh.rgb); free(sh.in); return NULL; }
    SmfPhoto *f = xalloc(1, sizeof *f); const SiModel *m = &h->m; GV3 lo, hi; geo_bounds(l, &lo, &hi); f->ctr = gv_mul(gv_add(lo, hi), .5); f->D = gv_dist(lo, hi); f->w = sh.w; f->h = sh.h; const size_t N = (size_t)sh.w * sh.h;
    GeoMesh *s = geo_copy(l); geo_drop(s, GEO_UV | GEO_NR | GEO_TG); for (int t = 0; t < s->nt; t++) s->mat[t] = 0; geo_weld(s, 1e-6 * f->D); if (s->nt > 6000 && !h->solid) {      /* pessoa: a malha inteira, a simplificada perde orelha e ombro e o contorno engana */
        GeoSimplify o = {6000, 0, 0}; geo_simplify(s, &o, NULL); }
    SmfToy toy[2]; const GeoMesh *src[2] = {s, l}; 
    for (int k = 0; k < 2; k++) { const GeoMesh *a = src[k]; toy[k] = (SmfToy){a->nv, a->nt, GEO_NEW(GV3, a->nv), (const int (*)[3])a->t, xalloc((size_t)a->nv + 1, 12)}; for (int i = 0; i < a->nv; i++) { toy[k].p[i] = gv_mul(gv_sub(a->p[i], f->ctr), 1 / f->D); GeoHit q; if (geo_nearest(b, a->p[i], 0, &q) < 0) continue; const SiT *T = &m->T[map[q.tri]]; const double w[3] = {1 - q.u - q.v, q.u, q.v}; for (int e = 0; e < 3; e++) { double c = 0; for (int j = 0; j < 3; j++) c += w[j] * (m->has_c ? m->V[T->v[j]].c[e] / 65535. : 1); toy[k].c[i][e] = smf_enc1((float)(c * m->M[T->mat].base[e])); } } }
    /* a camera: volta inteira em pe; se a silhueta nao casa, qualquer direcao (o acabamento deita espadas e tacos) */
    const int big = sh.w > sh.h ? sh.w : sh.h, k1 = big / 72 > 1 ? big / 72 : 1, k2 = big / 256 > 1 ? big / 256 : 1; SmfShot lo1 = smf_shot_half(&sh, k1), md = smf_shot_half(&sh, k2); SmfCand *c = NULL, best = {{0}, -1}; double iou = 0;
    for (int pass = 0; pass < (h->solid ? 1 : 2) && iou < .90; pass++) {
        const int n = pass ? 400 * 24 * 1 : 72 * 9 * 2; c = realloc(c, (size_t)n * sizeof *c); if (!c) die("out of memory"); for (int i = 0; i < n; i++) { SmfPose q = {0}; if (!pass) { q.yaw = 5 * (i % 72); q.pitch = -10 + 7.5 * (i / 72 % 9); q.per = i / 648 ? .45 : .15; } else { const int j = i / 24; q.pitch = asin(1 - 2 * (j + .5) / 400) * 180 / GEO_PI; q.yaw = fmod(j * 137.50776, 360); q.roll = 15 * (i % 24); q.per = .3; } c[i].q = q; }
        SmfHunt H = {&toy[0], &lo1, &md, 1. / k1, 1. / k2, bx, c, n, 0, h->solid != 0}; smf_each(32, smf_hunt_job, &H); qsort(c, (size_t)n, sizeof *c, smf_cand_cmp); int kept = 0; for (int i = 0; i < n && kept < 12; i++) { int near = 0; for (int j = 0; j < kept; j++) { GV3 r1, u1, d1, r2, u2, d2; smf_pose_axes(&c[i].q, &r1, &u1, &d1); smf_pose_axes(&c[j].q, &r2, &u2, &d2); near |= gv_dot(d1, d2) > .985 && gv_dot(u1, u2) > .985; } if (!near) c[kept++] = c[i]; }
        H.n = kept; H.fine = 1; smf_each(kept, smf_hunt_job, &H); for (int i = 0; i < kept; i++) if (c[i].v > best.v) best = c[i]; const size_t M = (size_t)md.w * md.h; SmfPoseTry t = {&toy[0], &md, 1. / k2, xalloc(M, 4), xalloc(M, 12), xalloc((size_t)toy[0].nv, 12)}; smf_pose_score(&t, &best.q, &iou); free(t.z); free(t.rgb); free(t.X);
    }
    free(c); free(lo1.rgb); free(lo1.in); free(md.rgb); free(md.in); *fit = f->fit = iou; f->q = best.q; smf_pose_axes(&f->q, &f->r, &f->u, &f->d); f->eye = gv_mad(f->ctr, f->d, f->D / fmax(f->q.per, .02)); int ok = iou > .86;
    if (ok) {
        if (h->solid) f->moved = smf_align(&toy[1], &f->q, &sh, k2);      /* pessoa: os tracos do rosto no lugar */
        f->z = xalloc(N, 4); f->px = xalloc(N, 16); float *R = xalloc(N, 12), *X = xalloc((size_t)l->nv + 1, 12), *far = xalloc(N, 4); smf_toy_draw(&toy[1], &f->q, sh.w, sh.h, 1, f->z, R, X); free(X); const int W = sh.w, Ht = sh.h; const float full = (float)big / 768;
        {   /* ponto solto atras de uma fresta da malha: vale a profundidade do meio dos vizinhos */
            float *z = xalloc(N, 4); memcpy(z, f->z, 4 * N); for (int y = 1; y < Ht - 1; y++) for (int x = 1; x < W - 1; x++) { float v[9]; int n = 0; for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) { const float q = z[(size_t)(y + j) * W + x + i]; int k = n++; while (k && v[k - 1] > q) { v[k] = v[k - 1]; k--; } v[k] = q; } const size_t i = (size_t)y * W + x; if (fabsf(z[i] - v[4]) > .015f) f->z[i] = v[4]; } free(z);
        }
        /* distancia ate a borda ou ate um degrau de profundidade: perto dela a foto pode ser de outra peca */
        for (size_t i = 0; i < N; i++) { const int x = (int)(i % (size_t)W), y = (int)(i / (size_t)W); int in = sh.in[i] && f->z[i] > -1e29f && x && y && x < W - 1 && y < Ht - 1; if (in) { const size_t q[4] = {i - 1, i + 1, i - (size_t)W, i + (size_t)W}; for (int e = 0; e < 4 && in; e++) in = sh.in[q[e]] && fabsf(f->z[q[e]] - f->z[i]) < .02f; } far[i] = in ? 1e9f : 0; }
        for (int pass = 0; pass < 2; pass++) for (size_t n = 0; n < N; n++) { const size_t i = pass ? N - 1 - n : n; const int x = (int)(i % (size_t)W), y = (int)(i / (size_t)W), g = pass ? 1 : -1; if (!(far[i] > 0)) continue; if (x + g >= 0 && x + g < W) far[i] = fminf(far[i], far[(size_t)((long)i + g)] + 1); if (y + g >= 0 && y + g < Ht) { const long j = (long)i + g * W; far[i] = fminf(far[i], far[j] + 1); if (x > 0) far[i] = fminf(far[i], far[j - 1] + 1.414f); if (x < W - 1) far[i] = fminf(far[i], far[j + 1] + 1.414f); } }
        /* a tabela de cor: exemplos do meio das faces */
        size_t good = 0; for (size_t i = 0; i < N; i++) good += far[i] > 4 * full; const size_t st = good / 5000 + 1; float (*ex)[6] = xalloc(5200, sizeof *ex); int ne = 0; size_t at = 0; for (size_t i = 0; i < N && ne < 5200; i++) if (far[i] > 4 * full && at++ % st == 0) { memcpy(ex[ne], R + 3 * i, 12); memcpy(ex[ne++] + 3, sh.rgb + 3 * i, 12); }
        SmfLearn L = {f, (const float (*)[6])ex, ne}; smf_each(SMF_LUT, smf_learn_job, &L); free(ex);
        /* o desenho da foto sobre a media do objeto */
        float *gap = NULL; if (sh.plain && !h->solid) {      /* figura: nao tem frestas, e a pele clara sobre fundo branco passaria por fundo */
 gap = xalloc(N, 4); for (size_t i = 0; i < N; i++) { if (!sh.in[i] || !(f->z[i] > -1e29f)) continue; float o[3], dd = 0, pd = 0, pp = 0, far1 = 0; smf_lut_at(f, R + 3 * i, o); for (int e = 0; e < 3; e++) { const float d = sh.bg[e] - o[e], p = sh.rgb[3 * i + e] - o[e]; far1 = fmaxf(far1, fabsf(sh.bg[e] - sh.rgb[3 * i + e])); dd += d * d; pd += p * d; pp += p * p; } const float t = dd > .06f ? pd / dd : 0; if (dd > .06f && far1 < .13f) gap[i] = 1; else if (t > 0 && t < 2 && pp - t * pd < .02f) gap[i] = fminf(t, .8f); } }
        float *a = xalloc(N, 16), *g = xalloc(N, 16); for (size_t i = 0; i < N; i++) { if (!(far[i] > 1.5f * full)) continue; float o[3], v[3]; memcpy(v, sh.rgb + 3 * i, 12); smf_lut_at(f, R + 3 * i, o);
            if (gap && gap[i] > .25f) {      /* fresta (palha, grade): a foto mostra o fundo; aqui vira sombra, e nao pinta de cinza. O brilho na madeira tambem vai para o cinza, mas nunca chega nele */
                int core = 0; const int x = (int)(i % (size_t)W), y = (int)(i / (size_t)W), n = (int)ceilf(2 * full); for (int j = -n; j <= n && !core; j++) for (int g2 = -n; g2 <= n; g2++) if (x + g2 >= 0 && x + g2 < W && y + j >= 0 && y + j < Ht && gap[(size_t)(y + j) * W + x + g2] > .8f) { core = 1; break; }
                if (core) for (int e = 0; e < 3; e++) v[e] = o[e] * (1 - .55f * (float)si_clamp((gap[i] - .25) / .4, 0, 1));
            }
            for (int e = 0; e < 3; e++) { a[4 * i + e] = smf_lin1(v[e]); g[4 * i + e] = smf_lin1(o[e]); f->px[4 * i + e] = a[4 * i + e]; } a[4 * i + 3] = g[4 * i + 3] = 1; }
        const int r = (int)fmaxf(3, 14 * full); smf_soft(a, W, Ht, r); smf_soft(g, W, Ht, r);
        for (size_t i = 0; i < N; i++) { if (!(far[i] > 1.5f * full) || !(a[4 * i + 3] > 0)) continue; double off = 0; for (int e = 0; e < 3; e++) { const float p = a[4 * i + e] / a[4 * i + 3], q = g[4 * i + e] / g[4 * i + 3]; off += fabs(smf_enc1(p) - smf_enc1(q)); f->px[4 * i + e] = fminf(1, f->px[4 * i + e] * fminf(fmaxf((q + .003f) / (p + .003f), .4f), 2.5f)); }
            f->px[4 * i + 3] = (float)(si_clamp((far[i] / full - 1.5) / 5, 0, 1) * exp(-(off / 3) * (off / 3) / (2 * .14 * .14))); }
        if (h->carry) { f->weave = smf_weave(R, f->px, far, W, Ht, full); smf_weave_hues(f->weave, sh.rgb, far, 2 * full); }
        free(a); free(g); free(gap); free(R); free(far); GeoBvh *lb = geo_bvh(l); if (lb) { f->mx = smf_mirror(l, lb, f->ctr, 0, f->D); f->mz = smf_mirror(l, lb, f->ctr, 1, f->D); geo_bvh_free(lb); }
    }
    for (int k = 0; k < 2; k++) { free(toy[k].p); free(toy[k].c); } geo_free(s); free(sh.rgb); free(sh.in); if (!ok) { smf_photo_free(f); return NULL; } return f;
}
/* c: cor linear do ponto P com normal N, vinda da rede; sai a da foto. Devolve 0..1: quanto o material tem de desenho proprio (pelo, couro) */
static float smf_photo_tint(const SmfPhoto *f, GV3 P, GV3 N, float metal, float *c) {
    float s[3], o[3]; for (int e = 0; e < 3; e++) s[e] = smf_enc1(fminf(fmaxf(c[e], 0), 1)); smf_lut_at(f, s, o); for (int e = 0; e < 3; e++) c[e] = smf_lin1(o[e]);
    float own = 0; if (f->weave) { const float d = smf_weave_at(f->weave, gv_mul(gv_sub(P, f->ctr), f->q.s / f->D), N, s, &own), g = expf(own * fminf(fmaxf(d, -1.6f), 1)); for (int e = 0; e < 3; e++) c[e] = fminf(c[e] * g, 1); }
    if (f->weave) smf_weave_tame(f->weave, c);
    double bw = 0; float bc[3] = {0};
    for (int k = 0; k < 4; k++) {
        if ((k & 1 && !f->mx) || (k & 2 && !f->mz)) continue; GV3 p = P, n = N; if (k & 1) { p.x = 2 * f->ctr.x - p.x; n.x = -n.x; } if (k & 2) { p.z = 2 * f->ctr.z - p.z; n.z = -n.z; } const double face = gv_dot(n, gv_norm(gv_sub(f->eye, p))); if (face < (f->weave ? .02 : .22)) continue;
        const GV3 q = gv_mul(gv_sub(p, f->ctr), 1 / f->D); const double z = gv_dot(q, f->d), g = f->q.s / fmax(.05, 1 - f->q.per * z), x = f->q.cx + g * gv_dot(q, f->r) - .5, y = f->q.cy - g * gv_dot(q, f->u) - .5; const int X = (int)floor(x), Y = (int)floor(y); if (X < 0 || Y < 0 || X + 1 >= f->w || Y + 1 >= f->h) continue;
        float a[4] = {0}, zz = 1e30f; for (int j = 0; j < 4; j++) { const size_t i = (size_t)(Y + (j >> 1)) * f->w + X + (j & 1); const float w = (float)((j & 1 ? x - X : 1 - x + X) * (j >> 1 ? y - Y : 1 - y + Y)); for (int e = 0; e < 4; e++) a[e] += w * f->px[4 * i + e]; zz = fminf(zz, f->z[i]); } if (z < zz - .02) continue;
        double see = si_clamp((face - .22) / .35, 0, 1);
        if (f->weave) {      /* pessoa: quao de frente a foto ve o ponto sai da profundidade na imagem, que e continua; a normal da malha oscila de triangulo em triangulo na fresta da roupa e fazia uma franja */
            const int r = (int)fmaxf(2, f->weave->r / 7), x0 = X - r, x1 = X + r, y0 = Y - r, y1 = Y + r; double sl = 1e3; if (x0 >= 0 && y0 >= 0 && x1 < f->w && y1 < f->h) { const float h[4] = {f->z[(size_t)Y * f->w + x0], f->z[(size_t)Y * f->w + x1], f->z[(size_t)y0 * f->w + X], f->z[(size_t)y1 * f->w + X]}; if (fabsf(h[0]) < 1e3f && fabsf(h[1]) < 1e3f && fabsf(h[2]) < 1e3f && fabsf(h[3]) < 1e3f) sl = hypot(h[1] - h[0], h[3] - h[2]) * f->q.s / (2 * r); }
            see = si_clamp((1 / sqrt(1 + sl * sl) - .22) / .35, 0, 1) * si_clamp((face - .02) / .2, 0, 1);
        }
        const double w = a[3] * see * (k ? .9 : 1); if (w > bw) { bw = w; memcpy(bc, a, 12); } if (bw > .85) break;
    }
    bw *= 1 - .7 * metal; for (int e = 0; e < 3; e++) c[e] += (float)bw * (bc[e] - c[e]);      /* metal: o que a foto mostra e reflexo */
    return own;
}
