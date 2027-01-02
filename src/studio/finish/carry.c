/* ---------- studio/finish/carry.c: o desenho fino da foto no lado que ela nao mostra ----------
 * A foto pinta o pelo, a la e o couro so na frente; as costas ficavam com a cor lisa da rede. Aqui a propria foto da o desenho: de cada material (os pontos
 * que a rede pintou da mesma cor) saem pedacos pequenos, sem a luz nem a cor deles (so quanto cada ponto e mais claro ou escuro que a media em volta), e
 * eles cobrem a superficie sem repetir: uma malha de triangulos, um pedaco sorteado em cada no, misturados sem perder contraste. So vai o que e miudo e
 * igual em toda parte, como pelo: couro com vinco e costura, pano e pele ficam como estao (repetidos, os vincos viravam uma colcha de retalhos). */
enum { SMF_PICK = 24, SMF_STUFF = 12 };
typedef struct { float key[3], rms, full, amp; int n, at[SMF_PICK][2]; } SmfStuff;      /* key: a cor da rede; amp 0..1: quanto do desenho vai */
enum { SMF_HUE = 48 };
typedef struct SmfWeave { int w, h, n; float r, *d, (*hue)[2]; SmfStuff m[SMF_STUFF]; } SmfWeave;      /* full: quanto do contraste sobra nos cantos mais lisos do pedaco. d: log da claridade sobre a media em volta; r: raio do pedaco, em pontos da foto */
static void smf_weave_free(SmfWeave *w) { if (w) { free(w->d); free(w->hue); free(w); } }
static int smf_float_cmp(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
/* um pedaco de lado 2r em 4 x 4 partes: o contraste da quarta mais lisa sobre o do todo. Pelo: .62 a .69; couro, pano e costura: .28 a .53 (medido em 16 recortes) */
static float smf_weave_full(const float *d, int W, int x, int y, int r, float rms) {
    float v[16]; const int b = r / 2 > 1 ? r / 2 : 1; for (int k = 0; k < 16; k++) { double s = 0, q = 0; const float *a = d + (size_t)(y - 2 * b + k / 4 * b) * W + x - 2 * b + k % 4 * b; for (int j = 0; j < b; j++) for (int i = 0; i < b; i++) { const double z = a[(size_t)j * W + i]; s += z; q += z * z; } s /= b * b; v[k] = (float)sqrt(fmax(0, q / (b * b) - s * s)); }
    qsort(v, 16, 4, smf_float_cmp); return v[3] / fmaxf(rms, 1e-4f);
}
/* R: cor da rede em cada ponto da foto (sRGB); px: a cor final (linear); far: distancia ate a borda da peca */
static SmfWeave *smf_weave(const float *R, const float *px, const float *far, int W, int H, float full) {
    const size_t N = (size_t)W * H; SmfWeave *w = xalloc(1, sizeof *w); w->w = W; w->h = H; w->r = 14 * full; w->d = xalloc(N, 4); float *s = xalloc(N, 16); const float lim = 2 * full;
    for (size_t i = 0; i < N; i++) if (far[i] > lim) { w->d[i] = logf(.3f * px[4 * i] + .59f * px[4 * i + 1] + .11f * px[4 * i + 2] + .004f); s[4 * i] = w->d[i]; s[4 * i + 3] = 1; }
    smf_soft(s, W, H, (int)fmaxf(2, 7 * full)); for (size_t i = 0; i < N; i++) w->d[i] = far[i] > lim && s[4 * i + 3] > 0 ? w->d[i] - s[4 * i] / s[4 * i + 3] : 0; free(s);
    enum { MOST = 600 }; typedef struct { float rms, peak, full; int x, y; } Pick; Pick (*c)[MOST] = xalloc(SMF_STUFF, sizeof *c); const int r = (int)ceilf(w->r), st = r / 3 > 1 ? r / 3 : 1;
    for (int y = r; y < H - r; y += st) for (int x = r; x < W - r; x += st) {
        if (!(far[(size_t)y * W + x] > lim)) continue; double m[3] = {0}, v[3] = {0}, q = 0, top = 0; int n = 0, out = 0, all = 0;
        for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) { const size_t k = (size_t)(y + j) * W + x + i; all++; if (!(far[k] > lim)) { out++; continue; } n++; for (int e = 0; e < 3; e++) { m[e] += R[3 * k + e]; v[e] += R[3 * k + e] * R[3 * k + e]; } q += w->d[k] * w->d[k]; top = fmax(top, fabsf(w->d[k])); }
        if (out * 50 > all) continue; double sd = 0; for (int e = 0; e < 3; e++) { m[e] /= n; sd = fmax(sd, v[e] / n - m[e] * m[e]); } if (sd > .05 * .05) continue;      /* dois materiais no mesmo pedaco */
        int b = -1; double bd = .07; for (int k = 0; k < w->n; k++) { const float *t = w->m[k].key; const double g = sqrt((t[0] - m[0]) * (t[0] - m[0]) + (t[1] - m[1]) * (t[1] - m[1]) + (t[2] - m[2]) * (t[2] - m[2])); if (g < bd) { bd = g; b = k; } }
        if (b < 0) { if (w->n == SMF_STUFF) continue; b = w->n++; for (int e = 0; e < 3; e++) w->m[b].key[e] = (float)m[e]; } SmfStuff *M = &w->m[b]; if (M->n == MOST) continue;
        for (int e = 0; e < 3; e++) M->key[e] += ((float)m[e] - M->key[e]) / (float)(M->n + 1); c[b][M->n++] = (Pick){(float)sqrt(q / n), (float)top, smf_weave_full(w->d, W, x, y, r, (float)sqrt(q / n)), x, y};
    }
    for (int k = 0; k < w->n; k++) {      /* os pedacos comuns do material: sem botao, costura nem dobra */
        SmfStuff *M = &w->m[k]; const int n = M->n; M->n = 0; if (n < 4) continue; float *v = xalloc((size_t)n, 4); for (int i = 0; i < n; i++) v[i] = c[k][i].rms; qsort(v, (size_t)n, 4, smf_float_cmp); const float mid = v[n / 2]; for (int i = 0; i < n; i++) v[i] = c[k][i].full; qsort(v, (size_t)n, 4, smf_float_cmp); M->full = v[n / 2]; free(v); int good = 0;
        for (int i = 0; i < n; i++) { const Pick *p = &c[k][i]; if (p->rms > .7f * mid && p->rms < 1.35f * mid && p->peak < 5 * mid) c[k][good++] = *p; } if (good < 4) continue;
        M->rms = mid; M->amp = (float)(si_clamp((mid - .06) / .08, 0, 1) * si_clamp((M->full - .54) / .06, 0, 1)); for (int i = 0; i < SMF_PICK && i < good; i++) { const Pick *p = &c[k][good > SMF_PICK ? (int)((long)i * good / SMF_PICK) : i]; M->at[i][0] = p->x; M->at[i][1] = p->y; M->n++; }
    }
    free(c); return w;
}
static float smf_weave_tap(const SmfWeave *w, float x, float y) { x = fminf(fmaxf(x, 0), (float)w->w - 1.01f); y = fminf(fmaxf(y, 0), (float)w->h - 1.01f); const int X = (int)x, Y = (int)y; const float u = x - (float)X, v = y - (float)Y, *a = w->d + (size_t)Y * w->w + X, *b = a + w->w; return (1 - v) * ((1 - u) * a[0] + u * a[1]) + v * ((1 - u) * b[0] + u * b[1]); }
static float smf_weave_flat(const SmfWeave *w, const SmfStuff *M, float x, float y, unsigned salt) {      /* x, y: em pontos da foto, num plano */
    const float E = w->r, b = y / (E * .8660254f), a = x / E - .5f * b; const int i = (int)floorf(a), j = (int)floorf(b); const float fa = a - (float)i, fb = b - (float)j; const int up = fa + fb > 1; const int v[3][2] = {{i + up, j + up}, {i + 1, j}, {i, j + 1}}; const float g[3] = {up ? fa + fb - 1 : 1 - fa - fb, up ? 1 - fb : fa, up ? 1 - fa : fb}; float s = 0, q = 0;
    for (int k = 0; k < 3; k++) { unsigned h = ((unsigned)v[k][0] * 73856093u) ^ ((unsigned)v[k][1] * 19349663u) ^ (salt * 83492791u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; const int *at = M->at[h % (unsigned)M->n]; const float t = g[k] * g[k]; s += t * smf_weave_tap(w, (float)at[0] + x - ((float)v[k][0] + .5f * (float)v[k][1]) * E, (float)at[1] + y - (float)v[k][1] * .8660254f * E); q += t * t; }
    return s / sqrtf(fmaxf(q, 1e-9f));
}
/* p: o ponto, em pontos da foto; s: a cor da rede ali (sRGB). Devolve o desenho (log); *k: quanto o material tem de desenho */
static float smf_weave_at(const SmfWeave *w, GV3 p, GV3 n, const float *s, float *k) {
    const SmfStuff *M = NULL; float bd = .12f; for (int i = 0; i < w->n; i++) { const float *t = w->m[i].key, g = sqrtf((t[0] - s[0]) * (t[0] - s[0]) + (t[1] - s[1]) * (t[1] - s[1]) + (t[2] - s[2]) * (t[2] - s[2])); if (g < bd) { bd = g; M = &w->m[i]; } }
    *k = 0; if (!M || !M->n || !(M->amp > 0)) return 0; *k = M->amp * (float)si_clamp((.12 - bd) / .04, 0, 1); const double a[3] = {pow(fabs(n.x), 4), pow(fabs(n.y), 4), pow(fabs(n.z), 4)}; float o = 0, q = 0;
    for (int e = 0; e < 3; e++) { const float g = (float)(a[e] / (a[0] + a[1] + a[2] + 1e-12)); if (g < .02f) continue; const float x = (float)(e == 0 ? (n.x > 0 ? -p.z : p.z) : e == 1 ? p.x : n.z < 0 ? -p.x : p.x), y = (float)(e == 1 ? (n.z < 0 ? -p.z : p.z) : -p.y); o += g * smf_weave_flat(w, M, x, y, (unsigned)(e * 2 + ((e == 0 ? n.x : n.z) < 0))); q += g * g; }
    return o / sqrtf(fmaxf(q, 1e-9f));
}
/* as cores que a foto tem, sem a claridade: numa pessoa, cor que o desenho nao tem em lugar nenhum (o salto verde de uma bota marrom) e invencao da rede.
 * Uma tabela por (r, g) / soma diz, para cada tom, para onde ele vai: fica, se a foto o tem por perto; senao, o tom mais perto que ela tem */
static void smf_weave_hues(SmfWeave *w, const float *rgb, const float *far, float lim) {
    enum { B = SMF_HUE }; double *n = xalloc(B * B, sizeof *n), all = 0; w->hue = xalloc(B * B, sizeof *w->hue);
    for (size_t i = 0, N = (size_t)w->w * w->h; i < N; i++) { if (!(far[i] > lim)) continue; const float *c = rgb + 3 * i, s = c[0] + c[1] + c[2]; if (s < .35f) continue; n[(int)(c[1] / s * (B - 1) + .5f) * B + (int)(c[0] / s * (B - 1) + .5f)]++; all++; }
    for (int y = 0; y < B; y++) for (int x = 0; x < B; x++) {
        double b = 1e9, c = 1e9; int at = -1, big = -1; for (int k = 0; k < B * B; k++) if (n[k] > 3e-3 * all) { const double d = hypot(k % B - x, k / B - y), e = d / pow(n[k] / all, .4); if (d < b) { b = d; at = k; } if (e < c) { c = e; big = k; } } float *o = w->hue[y * B + x]; o[0] = (float)x; o[1] = (float)y; if (at < 0 || b <= .7) continue;
        const double t = si_clamp(b - .7, 0, 1), q = si_clamp((b - 2) / .8, 0, 1); o[0] += (float)(t * ((1 - q) * (at % B) + q * (big % B) - x)); o[1] += (float)(t * ((1 - q) * (at / B) + q * (big / B) - y));      /* longe de tudo: vale o tom mais presente, e nao um cinza raro que por acaso e o mais perto */
    }
    free(n);
}
static void smf_weave_tame(const SmfWeave *w, float *c) {      /* c: linear */
    enum { B = SMF_HUE }; float s[3]; for (int e = 0; e < 3; e++) s[e] = smf_enc1(fminf(fmaxf(c[e], 0), 1)); const float a = s[0] + s[1] + s[2]; if (!w->hue || a < .12f) return; const float x = s[0] / a * (B - 1), y = s[1] / a * (B - 1); const int X = (int)fminf(x, B - 2), Y = (int)fminf(y, B - 2); const float u = x - (float)X, v = y - (float)Y; float q[2] = {0, 0};
    for (int k = 0; k < 4; k++) { const float g = (k & 1 ? u : 1 - u) * (k & 2 ? v : 1 - v); const float *o = w->hue[(Y + (k >> 1)) * B + X + (k & 1)]; q[0] += g * (o[0] - (float)(X + (k & 1))); q[1] += g * (o[1] - (float)(Y + (k >> 1))); } if (fabsf(q[0]) + fabsf(q[1]) < .05f) return;
    const float r = fmaxf(x + q[0], 0) / (B - 1), g = fmaxf(y + q[1], 0) / (B - 1), h[3] = {r, g, fmaxf(1 - r - g, 0)}, l0 = .3f * s[0] + .59f * s[1] + .11f * s[2], l1 = .3f * h[0] + .59f * h[1] + .11f * h[2]; for (int e = 0; e < 3; e++) c[e] = smf_lin1(fminf(h[e] * l0 / fmaxf(l1, 1e-4f), 1));
}
