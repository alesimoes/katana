/* ---------- body/human_cloth.c: roupa: escolhe as pecas instaladas (CC0), separa cada uma por molde e pinta tecido, cor e estampa novos ----------
 * Assim uma duzia de modelos vira centenas de roupas, e a marca do pacote some das camisetas (docs/studio/generate.md, Clothes). */
typedef struct { const char *name, *asset, *side, *cloth; } HcGarment;      /* side: "all" = inteira. As pecas masculinas dividem a mesma calca */
static const HcGarment HC_G[] = {
    {"tee", "male_casualsuit04", "top", "jersey"}, {"loose_tee", "male_casualsuit06", "top", "jersey"}, {"long_sleeve", "male_casualsuit02", "top", "jersey"}, {"shirt", "male_casualsuit03", "top", "poplin"}, {"jacket", "male_casualsuit05", "top", "canvas"}, {"work_shirt", "male_casualsuit01", "all", "poplin"}, {"suit", "male_elegantsuit01", "all", "wool"}, {"overalls", "male_worksuit01", "all", "denim"},
    {"fitted_tee", "female_casualsuit01", "top", "jersey"}, {"blouse", "female_elegantsuit01", "top", "poplin"}, {"sport_top", "female_sportsuit01", "top", "stretch"},
    {"jeans", "male_casualsuit04", "bottom", "denim"}, {"chinos", "male_casualsuit04", "bottom", "twill"}, {"slim_jeans", "female_casualsuit01", "bottom", "denim"}, {"slim_trousers", "female_casualsuit01", "bottom", "twill"}, {"shorts", "female_casualsuit02", "bottom", "denim"}, {"skirt", "female_elegantsuit01", "bottom", "wool"}, {"leggings", "female_sportsuit01", "bottom", "stretch"} };
#define HC_NG ((int)(sizeof HC_G / sizeof *HC_G))
static const HcGarment *hc_g(const char *n) { for (int i = 0; i < HC_NG; i++) if (!strcmp(HC_G[i].name, n)) return HC_G + i; return NULL; }
/* o que cada traje sorteia: homem, mulher; e os sapatos */
static const struct { const char *name, *top[2], *low[2], *shoes; } HC_SET[] = {
    {"casual", {"tee|loose_tee|long_sleeve|shirt|jacket|work_shirt", "fitted_tee|blouse|shirt|jacket|long_sleeve|loose_tee"}, {"jeans|jeans|chinos", "slim_jeans|slim_jeans|slim_trousers|skirt"}, "shoes01|shoes02|shoes04|shoes05|shoes06"},
    {"work", {"overalls|work_shirt", "overalls|work_shirt"}, {"jeans", "jeans"}, "shoes01|shoes03|shoes04"}, {"elegant", {"suit", "blouse|blouse|suit"}, {"chinos", "skirt|slim_trousers"}, "shoes03|shoes04"},
    {"sport", {"tee", "sport_top|fitted_tee"}, {"chinos", "leggings"}, "shoes05|shoes06"}, {"urban", {"loose_tee|jacket|loose_tee|long_sleeve", "loose_tee|jacket|long_sleeve|sport_top"}, {"jeans|chinos", "slim_jeans|jeans|leggings"}, "shoes05|shoes06"},
    {"historical", {"long_sleeve", "long_sleeve"}, {"chinos", "slim_trousers"}, "shoes03"}, {"armor", {"long_sleeve", "long_sleeve"}, {"chinos", "leggings"}, "shoes03"} };
static const struct { const char *name, *hex; } HC_COLOR[] = {{"white", "#dcdad4"}, {"black", "#1d1d20"}, {"gray", "#84878c"}, {"navy", "#232f4a"}, {"blue", "#3c5f8f"}, {"light_blue", "#8ba6bf"}, {"red", "#9c2b2b"}, {"burgundy", "#63202b"}, {"green", "#31503c"}, {"olive", "#5a5a40"}, {"yellow", "#c79c3a"}, {"orange", "#b5632f"}, {"brown", "#5e4433"}, {"beige", "#c2ad8c"}, {"pink", "#c78f92"}, {"purple", "#54406b"}, {"teal", "#2b6268"}, {"indigo", "#27354f"}};
/* por tecido: cores e estampas que a semente sorteia, aspereza do material e o tecido fotografado de KATANA_FABRICS */
static const struct { const char *name, *dyes, *pats; double rough; const char *scan; } HC_CLOTH[] = {
    {"jersey", "white|black|gray|navy|burgundy|green|yellow|orange|light_blue|beige|teal|pink", "plain|plain|melange|melange|breton", .92, "cotton_jersey"}, {"poplin", "white|light_blue|navy|burgundy|beige|green|pink|black|olive", "plain|stripes|plaid|oxford|plaid", .84, "stretch_poplin"}, {"canvas", "olive|navy|brown|beige|black|burgundy", "plain", .80, "caban"},
    {"wool", "black|navy|gray|brown|burgundy|olive", "plain|herringbone|pinstripe", .95, "caban"}, {"denim", "wash|wash|indigo|black|gray", "plain", .88, ""}, {"twill", "beige|olive|navy|gray|brown|black", "plain", .86, "rough_linen"}, {"stretch", "black|navy|gray|teal|purple|burgundy", "plain", .62, "bi_stretch"}};
static int hc_cloth(const char *n) { for (int i = 0; i < 7; i++) if (!strcmp(HC_CLOTH[i].name, n)) return i; return 0; }
static void hc_rgb(const char *n, double *c) { for (size_t i = 0; i < sizeof HC_COLOR / sizeof *HC_COLOR; i++) if (!strcmp(HC_COLOR[i].name, n)) { hu_hex(HC_COLOR[i].hex, c); return; } hu_hex("#84878c", c); }
static void hc_draw(const char *l, uint32_t *r, const char *not, char *o, size_t cap) {      /* um da lista "a|b|c", menos `not` */
    int n = 0; for (const char *p = l; *p; ) { const size_t k = strcspn(p, "|"); if (!not || strlen(not) != k || strncmp(p, not, k)) n++; p += k; if (*p) p++; } int i = (int)(hw_rnd(r) * n); if (i >= n) i = n - 1;
    for (const char *p = l; *p; ) { const size_t k = strcspn(p, "|"); if (!not || strlen(not) != k || strncmp(p, not, k)) if (!i--) { snprintf(o, cap, "%.*s", (int)k, p); return; } p += k; if (*p) p++; } snprintf(o, cap, "%.*s", (int)strcspn(l, "|"), l);
}
typedef struct { char g[16], cloth[12], dye[16], pat[16]; } HcPick;
typedef struct { HcPick p[2]; int n; char shoes[16]; } HcOutfit;      /* p[0] em cima, p[1] embaixo */
/* o que o pedido diz vale; o resto sai da semente */
static void hc_choose(HwAsk *q, int woman, uint32_t *r, HcOutfit *o) {
    const char *fit = hw_get(q, "outfit"); int k = 0; for (size_t i = 0; i < sizeof HC_SET / sizeof *HC_SET; i++) if (!strcmp(HC_SET[i].name, fit)) k = (int)i; memset(o, 0, sizeof *o); const int old = !strcmp(fit, "historical"), arm = !strcmp(fit, "armor"); char top[16], low[16] = "", used[16] = "";
    if (*hw_get(q, "top") && !hw_is(q, "top", "none")) snprintf(top, sizeof top, "%.15s", hw_get(q, "top")); else hc_draw(HC_SET[k].top[woman], r, NULL, top, sizeof top); if (woman && !strcmp(top, "tee")) strcpy(top, "fitted_tee"); if (!woman && !strcmp(top, "sport_top")) strcpy(top, "tee"); if (!woman && !strcmp(top, "blouse")) strcpy(top, "shirt");
    if (!strcmp(top, "work_shirt")) strcpy(low, "jeans"); else if (strcmp(hc_g(top)->side, "all")) { if (*hw_get(q, "bottom")) snprintf(low, sizeof low, "%.15s", hw_get(q, "bottom")); else hc_draw(HC_SET[k].low[woman], r, NULL, low, sizeof low); if (woman && !strcmp(low, "jeans") && strcmp(fit, "urban")) strcpy(low, "slim_jeans"); if (woman && !strcmp(low, "chinos")) strcpy(low, "slim_trousers"); }
    if (!woman && !strcmp(low, "shorts") && *hw_get(q, "bottom_color") && !strstr(hw_get(q, "bottom_color"), "blue") && !strstr(hw_get(q, "bottom_color"), "navy")) strcpy(low, "chinos");      /* bermuda de outra cor que nao azul: de sarja, nao de jeans */
    const int torn = !strcmp(low, "torn_shorts"); if (torn) strcpy(low, woman ? "shorts" : "jeans"); if (!woman && (!strcmp(low, "shorts") || !strcmp(low, "slim_jeans"))) strcpy(low, "jeans"); if (!woman && (!strcmp(low, "skirt") || !strcmp(low, "leggings") || !strcmp(low, "slim_trousers"))) strcpy(low, "chinos");      /* no pacote estas sao so femininas */
    if (*low && hw_said(q, "bottom") && !woman && !torn && !hw_is(q, "bottom", low) && !hw_is(q, "bottom", "shorts")) hw_say(q, "\"bottom\": there is no %s for a man in the pack: used %s", hw_get(q, "bottom"), low);
    for (int s = 0; s < 2; s++) {
        const char *g = s ? low : top; if (!*g) continue; HcPick *p = &o->p[o->n++]; snprintf(p->g, sizeof p->g, "%s", g); snprintf(p->cloth, sizeof p->cloth, "%s", hc_g(g)->cloth); const int c = hc_cloth(p->cloth); const char *said = hw_get(q, s ? "bottom_color" : "top_color"), *pt = hw_get(q, "pattern");
        if (*said) snprintf(p->dye, sizeof p->dye, "%.15s", said); else hc_draw(arm ? "black|gray" : old ? s ? "brown|olive|black|gray" : "beige|brown|olive|burgundy|green" : !strcmp(fit, "urban") && !s ? "black|white|gray|red|olive|purple|yellow" : !strcmp(g, "suit") ? "black|navy|gray|navy|brown" : HC_CLOTH[c].dyes, r, used, p->dye, sizeof p->dye);
        if (!s && *pt) snprintf(p->pat, sizeof p->pat, "%.15s", pt); else if (old || arm) strcpy(p->pat, "plain"); else hc_draw(HC_CLOTH[c].pats, r, NULL, p->pat, sizeof p->pat); snprintf(used, sizeof used, "%s", p->dye);
    }
    hc_draw(HC_SET[k].shoes, r, NULL, o->shoes, sizeof o->shoes);
}

/* ---- moldes da peca: ilhas de UV ---- */
typedef struct { int64_t k; int f; } HcNode;
static int hc_ncmp(const void *a, const void *b) { const HcNode *x = a, *y = b; return x->k < y->k ? -1 : x->k > y->k ? 1 : x->f - y->f; }
static int hc_root(int *p, int i) { while (p[i] != i) i = p[i] = p[p[i]]; return i; }
static int hc_panels(const HbObj *o, int **out) {      /* numero do molde por face */
    HcNode *n = BD_NEW(HcNode, 4 * o->nf); int c = 0, *p = BD_NEW(int, o->nf), *isl = BD_NEW(int, o->nf), k = 0;
    for (int f = 0; f < o->nf; f++) { p[f] = f; isl[f] = -1; for (int e = 0; e < 4; e++) if (o->f[4 * f + e] >= 0) { const double *u = o->uv + 2 * o->fu[4 * f + e]; n[c++] = (HcNode){(int64_t)o->f[4 * f + e] << 34 | ((int64_t)llround(u[0] * 8192) & 0x1ffff) << 17 | ((int64_t)llround(u[1] * 8192) & 0x1ffff), f}; } }
    qsort(n, (size_t)c, sizeof *n, hc_ncmp); for (int i = 1; i < c; i++) if (n[i].k == n[i - 1].k) { const int a = hc_root(p, n[i].f), b = hc_root(p, n[i - 1].f); if (a < b) p[b] = a; else p[a] = b; }
    for (int f = 0; f < o->nf; f++) { const int a = hc_root(p, f); if (isl[a] < 0) isl[a] = k++; isl[f] = isl[a]; } bd_free(n); bd_free(p); *out = isl; return k;
}
/* por molde: e da peca de baixo? O meio dele fica abaixo de split; no casaco, os bolsos tambem, mas nao descem ate a coxa */
static char *hc_lower(const HbObj *o, const BdV *p, const int *isl, int ni, double split, int coat) {
    double *s = BD_NEW(double, ni), *lo = BD_NEW(double, ni); int *c = BD_NEW(int, ni); char *r = BD_NEW(char, ni); for (int i = 0; i < ni; i++) lo[i] = 9;
    for (int f = 0; f < o->nf; f++) for (int e = 0; e < 4; e++) { const int v = o->f[4 * f + e]; if (v < 0) continue; const int i = isl[f]; s[i] += p[v].y; c[i]++; if (p[v].y < lo[i]) lo[i] = p[v].y; }
    for (int i = 0; i < ni; i++) r[i] = c[i] && s[i] / c[i] < split && (lo[i] < split - .14 || !coat); bd_free(s); bd_free(c); bd_free(lo); return r;
}

/* ---- tecido ---- */
static float *hc_noise(uint32_t *r, int n, int cell) {
    const int k = n / cell > 2 ? n / cell : 2; float *g = BD_NEW(float, (k + 1) * (k + 1)), *o = BD_NEW(float, (size_t)n * (size_t)n); for (int i = 0; i < (k + 1) * (k + 1); i++) g[i] = (float)(2 * hu_gauss(r));
    for (int y = 0; y < n; y++) { const double b = (double)y * k / n; const int j = (int)b; double v = b - j; v = v * v * (3 - 2 * v); for (int x = 0; x < n; x++) { const double a = (double)x * k / n; const int i = (int)a; double u = a - i; u = u * u * (3 - 2 * u); const float *q = g + j * (k + 1) + i; o[(size_t)y * (size_t)n + (size_t)x] = (float)((q[0] * (1 - u) + q[1] * u) * (1 - v) + (q[k + 1] * (1 - u) + q[k + 2] * u) * v); } }
    bd_free(g); return o;
}
static void hc_blur(float *a, int n, int r) {      /* media numa janela de 2r+1, nos dois eixos; a borda se repete */
    double *c = BD_NEW(double, n + 2 * r + 2); for (int ax = 0; ax < 2; ax++) for (int l = 0; l < n; l++) { float *p = a + (ax ? (size_t)l * (size_t)n : (size_t)l); const size_t st = ax ? 1 : (size_t)n; for (int i = 0; i < n + 2 * r + 1; i++) { int k = i - r; k = k < 0 ? 0 : k >= n ? n - 1 : k; c[i + 1] = c[i] + p[(size_t)k * st]; } for (int i = 0; i < n; i++) p[(size_t)i * st] = (float)((c[i + 2 * r + 1] - c[i]) / (2 * r + 1)); } bd_free(c);
}
static double hc_band(double x, double period, double width) { const double t = x / period, d = fabs(t - floor(t) - .5) * period; return bd_clamp((width / 2 - d) / .0007 + .5, 0, 1); }      /* 1 dentro de listras de largura width a cada period (m) */
static void hc_mix(double *c, const double *to, double k) { for (int i = 0; i < 3; i++) c[i] += (to[i] - c[i]) * k; }
/* cor de um ponto do molde; X atravessa a peca, Y sobe por ela, em metros. luck: dois sorteios, os mesmos em todos os moldes da roupa */
static void hc_paint(double X, double Y, const double *base, const char *pat, const double *luck, double grain, double *c) {
    const int light = (base[0] + base[1] + base[2]) / 3 > .45; double ot[3], t[3]; for (int i = 0; i < 3; i++) { c[i] = base[i]; ot[i] = bd_clamp(base[i] * .35 + (light ? 0 : .62), 0, 1); }      /* segunda cor: o contrario em claridade */
    if (!strcmp(pat, "breton")) hc_mix(c, ot, hc_band(Y, .024, .009)); else if (!strcmp(pat, "stripes")) hc_mix(c, ot, .85 * hc_band(X, .013, .0036));
    else if (!strcmp(pat, "pinstripe")) { for (int i = 0; i < 3; i++) t[i] = bd_clamp(base[i] + .28, 0, 1); hc_mix(c, t, .55 * hc_band(X, .015, .0014)); }
    else if (!strcmp(pat, "plaid")) {
        static const double PP[3] = {.042, .058, .074}, AC[3][3] = {{.72, .60, .36}, {.60, .16, .15}, {.80, .80, .76}}; const double P = PP[(int)(luck[0] * 2.999)]; for (int i = 0; i < 3; i++) t[i] = ot[i] * .6 + base[i] * .4; hc_mix(c, t, (hc_band(X, P, P * .46) + hc_band(Y, P, P * .46)) * .42);
        const double a = hc_band(X + P * .5, P, .0028), b = hc_band(Y + P * .5, P, .0028); hc_mix(c, AC[(int)(luck[1] * 2.999)], .55 * (a > b ? a : b));
    } else if (!strcmp(pat, "herringbone")) { const double u = X / .012, z = fabs(u - floor(u) - .5) * .012, k = 1 + .09 * (hc_band(Y + z, .0036, .0018) - .5); for (int i = 0; i < 3; i++) c[i] *= k; } else if (!strcmp(pat, "oxford")) for (int i = 0; i < 3; i++) c[i] = c[i] * .82 + .18;
    const double k = 1 + (strcmp(pat, "melange") ? .03 : .10) * grain; for (int i = 0; i < 3; i++) c[i] *= k;
}
#define HC_SN 384
static float *hc_scan(int cloth) {      /* claridade de um tecido fotografado de 30 cm de lado (pasta KATANA_FABRICS, nomes do Poly Haven, CC0), se houver */
    const char *d = getenv("KATANA_FABRICS"); char p[1300]; if (!d || !*d || !*HC_CLOTH[cloth].scan) return NULL; snprintf(p, sizeof p, "%.1100s/%s_diff_1k.jpg", d, HC_CLOTH[cloth].scan); if (access(p, R_OK)) return NULL;
    HbImg *im = hb_img(p, HC_SN); if (im->w != HC_SN || im->h != HC_SN) return NULL; float *a = BD_NEW(float, HC_SN * HC_SN), *b = BD_NEW(float, HC_SN * HC_SN); for (int i = 0; i < HC_SN * HC_SN; i++) a[i] = b[i] = (float)((im->px[4 * i] + im->px[4 * i + 1] + im->px[4 * i + 2]) / 765.0); hc_blur(b, HC_SN, 60); for (int i = 0; i < HC_SN * HC_SN; i++) a[i] = (float)bd_clamp(a[i] / fmax(b[i], 1e-3), .6, 1.5); return a;
}
static int hc_fcmp(const void *a, const void *b) { const float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static double hc_median(const float *v, int n, float *tmp) { memcpy(tmp, v, sizeof(float) * (size_t)n); qsort(tmp, (size_t)n, sizeof(float), hc_fcmp); return n & 1 ? tmp[n / 2] : (tmp[n / 2 - 1] + tmp[n / 2]) / 2; }
/* pinta a imagem da peca. top, low: o que vai em cada metade (NULL = metade nao usada). names: os materiais; mat: o de cada face */
typedef struct { char name[4][32]; int n; double rough[4]; } HcMats;
static void hc_redo(const HbObj *o, const BdV *co, const int *isl, int ni, HbImg *im, const HcPick *top, const HcPick *low, double split, const char *under, uint32_t *rng, HcMats *M, int *mat) {
    const int n = im->w; const size_t N = (size_t)n * (size_t)n; if (im->h != n) bd_fail(g_hb_fix, "a clothes texture is not square"); int *who = BD_NEW(int, N); for (size_t i = 0; i < N; i++) who[i] = -1;
    double (*AY)[2] = bd_alloc(sizeof *AY * (size_t)ni), *wide = BD_NEW(double, ni), *uvw = BD_NEW(double, ni); BdV *mid = BD_NEW(BdV, ni); int *cnt = BD_NEW(int, ni); double high = -9;
    for (int f = 0; f < o->nf; f++) for (int e = 0; e < 4; e++) if (o->f[4 * f + e] >= 0) { mid[isl[f]] = bv_add(mid[isl[f]], co[o->f[4 * f + e]]); cnt[isl[f]]++; } for (int i = 0; i < ni; i++) { mid[i] = bv_mul(mid[i], 1.0 / cnt[i]); if (mid[i].y > high) high = mid[i].y; } high -= .45;
    for (int f = 0; f < o->nf; f++) for (int tr = 0; tr < 2; tr++) {      /* quem e o dono de cada texel (com 5 de folga) e para onde a peca sobe em cada molde */
        const int c3 = tr ? 3 : 2; if (o->f[4 * f + c3] < 0) continue; const int id[3] = {0, tr ? 2 : 1, c3}, k = isl[f]; double T[3][2]; BdV P[3]; for (int e = 0; e < 3; e++) { T[e][0] = o->uv[2 * o->fu[4 * f + id[e]]] * n; T[e][1] = o->uv[2 * o->fu[4 * f + id[e]] + 1] * n; P[e] = co[o->f[4 * f + id[e]]]; }
        const double bx = T[1][0] - T[0][0], by = T[1][1] - T[0][1], cx = T[2][0] - T[0][0], cy = T[2][1] - T[0][1], D = bx * cy - cx * by, pad = 5; if (fabs(D) < 1e-6) continue; double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (int e = 0; e < 3; e++) { x0 = fmin(x0, T[e][0]); x1 = fmax(x1, T[e][0]); y0 = fmin(y0, T[e][1]); y1 = fmax(y1, T[e][1]); }
        const int X0 = (int)bd_clamp(x0 - pad, 0, n - 1), X1 = (int)bd_clamp(x1 + pad, 0, n - 1), Y0 = (int)bd_clamp(y0 - pad, 0, n - 1), Y1 = (int)bd_clamp(y1 + pad, 0, n - 1); const double per = fmax(hypot(bx, by), fmax(hypot(cx, cy), hypot(cx - bx, cy - by))), s = pad * per / fabs(D);
        for (int y = Y0; y <= Y1; y++) for (int x = X0; x <= X1; x++) { const double gx = x + .5 - T[0][0], gy = y + .5 - T[0][1], w1 = (gx * cy - cx * gy) / D, w2 = (bx * gy - gx * by) / D, w0 = 1 - w1 - w2; if (w0 <= -s || w1 <= -s || w2 <= -s) continue; int *q = who + (size_t)y * (size_t)n + (size_t)x; if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || *q < 0) *q = k; }
        const BdV e1 = bv_sub(P[1], P[0]), e2 = bv_sub(P[2], P[0]), up = fabs(mid[k].x) > .20 && mid[k].y > high ? bv(mid[k].x > 0 ? -.72 : .72, .69, 0) : bv(0, 1, 0); const double h1 = bv_dot(e1, up), h2 = bv_dot(e2, up), sg = D > 0 ? 1 : -1;      /* no tronco e nas pernas, a altura; na manga, o eixo do braco */
        AY[k][0] += (h1 * cy - h2 * by) * sg; AY[k][1] += (h2 * bx - h1 * cx) * sg; wide[k] += bv_len(bv_cross(e1, e2)); uvw[k] += fabs(D);
    }
    const char *lo = hc_lower(o, co, isl, ni, split, top && !strcmp(top->g, "jacket")); float *g0 = hc_noise(rng, n, 2), *g1 = hc_noise(rng, n, 6), *scans[7] = {0}; char tried[7] = {0}; const double luck[2] = {hw_rnd(rng), hw_rnd(rng)}; M->n = 0;
    int *first = BD_NEW(int, ni + 1); size_t *px = BD_NEW(size_t, N); for (size_t i = 0; i < N; i++) if (who[i] >= 0) first[who[i] + 1]++; for (int i = 0; i < ni; i++) first[i + 1] += first[i]; { int *at = BD_NEW(int, ni); for (int i = 0; i < ni; i++) at[i] = first[i]; for (size_t i = 0; i < N; i++) if (who[i] >= 0) px[at[who[i]]++] = i; bd_free(at); }
    unsigned char *src = BD_NEW(unsigned char, 4 * N); memcpy(src, im->px, 4 * N); double und[3]; hc_rgb(under, und);
    #define HC_AT(i) (4 * ((size_t)(n - 1 - (int)((i) / (size_t)n)) * (size_t)n + (i) % (size_t)n))      /* o V da textura sobe; as linhas do PNG descem */
    for (int k = 0; k < ni; k++) {
        const int m = first[k + 1] - first[k]; if (m <= 0 || uvw[k] <= 0) continue; const size_t *Q = px + first[k]; const HcPick *P = low && (!top || lo[k]) ? low : top; const char *g = P->g, *pat = P->pat; char dye[16], cloth[12]; snprintf(dye, sizeof dye, "%s", P->dye); snprintf(cloth, sizeof cloth, "%s", P->cloth);
        const double mu = sqrt(wide[k] / uvw[k]), dl = hypot(AY[k][0], AY[k][1]), dx = dl > 1e-12 ? AY[k][0] / dl : 0, dy = dl > 1e-12 ? AY[k][1] / dl : 1;      /* metros por texel; direcao de subida */
        float *lum = BD_NEW(float, m), *hue = BD_NEW(float, m), *tmp = BD_NEW(float, m); double med[3], ms; for (int c = 0; c < 3; c++) { for (int i = 0; i < m; i++) hue[i] = src[HC_AT(Q[i]) + (size_t)c] / 255.f; med[c] = hc_median(hue, m, tmp); } ms = fmax(med[0] + med[1] + med[2], .02); double hm = 0;
        for (int i = 0; i < m; i++) { const unsigned char *s = src + HC_AT(Q[i]); lum[i] = (float)((.3 * s[0] + .59 * s[1] + .11 * s[2]) / 255); const double su = fmax((s[0] + s[1] + s[2]) / 255.0, .02); hue[i] = (float)(fabs(s[0] / 255.0 / su - med[0] / ms) + fabs(s[1] / 255.0 / su - med[1] / ms) + fabs(s[2] / 255.0 / su - med[2] / ms)); hm += hue[i]; } hm /= m;      /* quanto a cor foge da do pano: etiqueta, linha, estampa */
        const double ml = fmax(hc_median(lum, m, tmp), .02); const int jk = !strcmp(g, "jacket"), inner = (jk && ml < .16) || !strcmp(g, "shirt") || !strcmp(g, "blouse"); int mode = 0;
        if (jk && ml < .16) { strcpy(cloth, "poplin"); snprintf(dye, sizeof dye, "%s", under); pat = "plain"; }      /* a camisa por baixo do casaco */
        if (!strcmp(g, "suit")) mode = ml > .25 ? 1 : 2; else if (!strcmp(g, "overalls")) mode = ml > .9 ? 3 : ml < .16 ? 0 : strcmp(dye, "wash") ? 4 : 0; else if (inner || (jk && hm > .3)) mode = 5; else if (!strcmp(g, "shorts") && med[2] < med[0] * 1.1) mode = 6; else if (!strcmp(cloth, "denim") || !strcmp(cloth, "twill")) mode = strcmp(dye, "wash") ? 7 : 0; else if (!strcmp(g, "work_shirt")) mode = 8; else mode = 9;
        if (mode == 1) strcpy(cloth, "poplin"); if (!strcmp(g, "overalls") && (ml > .9 || ml < .16)) strcpy(cloth, ml > .9 ? "jersey" : "canvas"); double base[3]; hc_rgb(dye, base); float *aux = NULL;
        if (mode == 5 || mode == 9) {      /* manchas a guardar: botoes, no pano listrado; a tirar: logotipo e faixas, na malha */
            aux = BD_NEW(float, N); for (int i = 0; i < m; i++) aux[Q[i]] = mode == 5 ? (float)(bd_clamp((lum[i] - .45) / .15, 0, 1) * (hue[i] < .25)) : hue[i] > .10 || fabs(lum[i] / ml - 1) > .28; if (mode == 5) { hc_blur(aux, n, 4); hc_blur(aux, n, 2); } else hc_blur(aux, n, 5);
        }
        const int ci = hc_cloth(cloth), dn = !strcmp(cloth, "denim"); if (!tried[ci]) { scans[ci] = hc_scan(ci); tried[ci] = 1; } const float *sc = strcmp(dye, "wash") ? scans[ci] : NULL;
        for (int i = 0; i < m; i++) {
            const size_t q = Q[i]; const double xx = (double)(q % (size_t)n), yy = (double)(q / (size_t)n), Y = (xx * dx + yy * dy) * mu, X = (xx * dy - yy * dx) * mu, gr = bd_clamp(g0[q] * .7 + g1[q] * .5, -2, 2), l = lum[i], rl = l / ml; const unsigned char *s = src + HC_AT(q); double c0[3] = {s[0] / 255.0, s[1] / 255.0, s[2] / 255.0}, c[3] = {c0[0], c0[1], c0[2]};
            if (mode == 1) { const double sat = fmax(c0[0], fmax(c0[1], c0[2])) - fmin(c0[0], fmin(c0[1], c0[2])), tie = bd_clamp((sat - .10) / .10, 0, 1); for (int e = 0; e < 3; e++) c[e] = c0[e] * (1 - tie) + tie * bd_clamp(und[e] * (.55 + .9 * l / .45), 0, 1); }      /* camisa, gravata e punhos: a gravata e a parte colorida */
            else if (mode == 2) { const double det = .85 * pow(bd_clamp(rl, .25, 1.5), .8), keep = bd_clamp((.45 - rl) / .2, 0, 1); hc_paint(X, Y, base, pat, luck, gr, c); for (int e = 0; e < 3; e++) c[e] = c[e] * det * (1 - keep) + c0[e] * keep; }      /* botoes e forro ficam */
            else if (mode == 3) hc_paint(X, Y, und, "plain", luck, gr, c); else if (mode == 4) for (int e = 0; e < 3; e++) c[e] = base[e] * bd_clamp(rl, .3, 1.7);
            else if (mode == 5) { static const double BT[3] = {.80, .78, .73}; hc_paint(X, Y, base, pat, luck, gr, c); hc_mix(c, BT, bd_clamp((aux[q] - .62) / .15, 0, 1)); }
            else if (mode == 6) { c[0] = .40; c[1] = .37; c[2] = .32; for (int e = 0; e < 3; e++) c[e] *= bd_clamp(l / .55, .2, 1.3); }      /* o botao, rosa no pacote: metal escuro */
            else if (mode == 7) { const double odd = bd_clamp((hue[i] - .22) / .12, 0, 1), det = dn ? pow(bd_clamp(rl, .3, 2.2), .75) : pow(bd_clamp(rl, .45, 1.2), .25); hc_paint(X, Y, base, "plain", luck, gr, c); for (int e = 0; e < 3; e++) c[e] = c[e] * det * (1 - odd) + c0[e] * odd; }
            else if (mode == 8) { hc_paint(X, Y, base, pat, luck, gr, c); for (int e = 0; e < 3; e++) c[e] *= pow(bd_clamp(rl, .4, 1.6), .9); }
            else if (mode == 9) { const double f = strcmp(g, "loose_tee") ? bd_clamp(rl, .7, 1.3) - 1 : 0, keep = 1 - bd_clamp(aux[q] * 6, 0, 1); hc_paint(X, Y, base, pat, luck, gr, c); for (int e = 0; e < 3; e++) c[e] *= 1 + f * keep * .8; }
            if (sc) { int a = (int)(Y / .30 * HC_SN) % HC_SN, b = (int)(X / .30 * HC_SN) % HC_SN; if (a < 0) a += HC_SN; if (b < 0) b += HC_SN; for (int e = 0; e < 3; e++) c[e] *= sc[a * HC_SN + b]; }
            unsigned char *d = im->px + HC_AT(q); for (int e = 0; e < 3; e++) d[e] = (unsigned char)lround(bd_clamp(c[e], 0, 1) * 255);
        }
        bd_free(aux); bd_free(lum); bd_free(hue); bd_free(tmp); char nm[32]; snprintf(nm, sizeof nm, "%s_%s", strcmp(cloth, hc_g(g)->cloth) ? "under" : g, cloth); int a = 0; while (a < M->n && strcmp(M->name[a], nm)) a++; if (a == M->n) { if (a == 4) a = 3; else { snprintf(M->name[a], 32, "%s", nm); M->rough[a] = HC_CLOTH[ci].rough; M->n++; } }
        for (int f = 0; f < o->nf; f++) if (isl[f] == k) mat[f] = a;
    }
    for (size_t i = 0; i < N; i++) im->px[4 * i + 3] = 255; im->alpha = 0; im->raw = NULL; bd_free(who); bd_free(g0); bd_free(g1); bd_free(src); bd_free(px); bd_free(first);
}
