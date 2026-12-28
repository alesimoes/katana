/* ---------- body/deform_mat.c: materiais de pele, pelo, cabelo, pena, tecido e metal, em glTF PBR ----------
 * Pele: absorcao de melanina e sangue e espalhamento da derme, Jacques, "Optical Properties of Biological Tissues: A Review" (2013); reflectancia
 * difusa de meio semi-infinito, Jensen et al., "A Practical Model for Subsurface Light Transport" (2001).
 * Cor do cabelo pela concentracao de melaninas: d'Eon et al., "An Energy-Conserving Hair Reflectance Model" (2011); albedo a partir da
 * absorcao, Chiang et al., "A Practical and Controllable Hair and Fur Model" (2016). Relevo celular: Worley (1996). */
static void bd_skin_rgb(double mel, double blood, double *rgb) {            /* mel 0..1 (fracao de melanossomos 1,3% a 43%), blood: fracao de sangue na derme */
    static const double lam[3] = {620, 545, 460}, hb[3] = {12.5, 269, 210}; const double fm = 0.013 * pow(0.43 / 0.013, bd_clamp(mel, 0, 1));
    for (int i = 0; i < 3; i++) {
        const double T = exp(-519 * pow(lam[i] / 500, -3.5) * fm * 0.006 * 3), ma = 0.25 + blood * hb[i], ms = 46 * pow(lam[i] / 500, -1.42), al = ms / (ms + ma), q = sqrt(3 * (1 - al)), A = 2.8;        /* epiderme de 60 um, atravessada duas vezes em angulo medio */
        rgb[i] = bd_clamp(T * al / 2 * (1 + exp(-4.0 / 3 * A * q)) * exp(-q), 0.005, 0.95);
    }
}
static void bd_hair_rgb(double eu, double pheo, double *rgb) {                /* concentracoes: 0,3 loiro, 1,3 castanho, 8 preto; pheo: ruivo */
    static const double se[3] = {0.419, 0.697, 1.37}, sp[3] = {0.187, 0.4, 1.05}; const double b = 0.35, k = 5.969 - 0.215 * b + 2.532 * b * b - 10.73 * b * b * b + 5.574 * pow(b, 4) + 0.245 * pow(b, 5);
    for (int i = 0; i < 3; i++) rgb[i] = bd_clamp(exp(-sqrt(eu * se[i] + pheo * sp[i]) * k), 0.004, 0.95);
}
static int bd_color(const BdJ *o, const char *k, double *rgb) {                /* "#rrggbb" em sRGB -> linear */
    const BdJ *v = bj_get(o, k); if (!v) return 0; unsigned h = 0; int n = 0;
    if (v->t != BJ_STR || v->s[0] != '#' || strlen(v->s) != 7 || sscanf(v->s + 1, "%6x%n", &h, &n) != 1 || n != 6) bd_fail("write the colour like \"#aa3322\"", "\"%s\" must be a #rrggbb colour", k);
    for (int i = 0; i < 3; i++) { const double c = (h >> (16 - 8 * i) & 255) / 255.0; rgb[i] = c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); } return 1;
}
typedef struct { double rgb[3], rough, metal, sheen[3], sheen_r, ior, irid, irid_nm, nrm; int base_tex, nrm_tex, two, mask; } BdMat;
static BdMat bd_mat0(void) { BdMat m; memset(&m, 0, sizeof m); m.rough = 0.8; m.ior = 1.5; m.base_tex = m.nrm_tex = -1; m.nrm = 1; return m; }
static BdJ *bd_tex(int t) { BdJ *o = bj_new(BJ_OBJ); bj_set(o, "index", bj_num(t)); return o; }
static int bd_mat_add(BdGlb *g, const char *name, const BdMat *m) {
    BdJ *o = bj_new(BJ_OBJ), *p = bj_new(BJ_OBJ), *x = bj_new(BJ_OBJ); const double c[4] = {m->rgb[0], m->rgb[1], m->rgb[2], 1};
    bj_set(o, "name", bj_str(name)); bj_set(p, "baseColorFactor", bj_darr(c, 4)); bj_set(p, "metallicFactor", bj_num(m->metal)); bj_set(p, "roughnessFactor", bj_num(m->rough)); if (m->base_tex >= 0) bj_set(p, "baseColorTexture", bd_tex(m->base_tex)); bj_set(o, "pbrMetallicRoughness", p);
    if (m->nrm_tex >= 0) bj_set(bj_set(o, "normalTexture", bd_tex(m->nrm_tex)), "scale", bj_num(m->nrm)); if (m->two) bj_set(o, "doubleSided", bj_bool(1)); if (m->mask) { bj_set(o, "alphaMode", bj_str("MASK")); bj_set(o, "alphaCutoff", bj_num(0.4)); }
    if (m->sheen[0] + m->sheen[1] + m->sheen[2] > 0) { BdJ *s = bj_set(x, "KHR_materials_sheen", bj_new(BJ_OBJ)); bj_set(s, "sheenColorFactor", bj_darr(m->sheen, 3)); bj_set(s, "sheenRoughnessFactor", bj_num(m->sheen_r)); bd_uses(g, "KHR_materials_sheen"); }
    if (m->ior != 1.5) { bj_set(bj_set(x, "KHR_materials_ior", bj_new(BJ_OBJ)), "ior", bj_num(m->ior)); bd_uses(g, "KHR_materials_ior"); }
    if (m->irid > 0) { BdJ *s = bj_set(x, "KHR_materials_iridescence", bj_new(BJ_OBJ)); bj_set(s, "iridescenceFactor", bj_num(m->irid)); bj_set(s, "iridescenceIor", bj_num(1.56)); bj_set(s, "iridescenceThicknessMinimum", bj_num(m->irid_nm)); bj_set(s, "iridescenceThicknessMaximum", bj_num(m->irid_nm)); bd_uses(g, "KHR_materials_iridescence"); }        /* filme fino de queratina, n = 1,56 */
    if (x->nv) bj_set(o, "extensions", x); BdJ *a = bj_need(g->root, "materials", BJ_ARR); bj_push(a, o); return a->nv - 1;
}
/* mapa de normais a partir de uma altura que se repete; amp: altura em pixels */
static int bd_height_tex(BdGlb *g, const double *h, int n, double amp) {
    unsigned char *px = BD_NEW(unsigned char, 3 * n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const double dx = (h[y * n + (x + 1) % n] - h[y * n + (x + n - 1) % n]) * 0.5 * amp, dy = (h[(y + 1) % n * n + x] - h[(y + n - 1) % n * n + x]) * 0.5 * amp; const BdV v = bv_norm(bv(-dx, dy, 1)); unsigned char *q = px + 3 * (y * n + x); q[0] = (unsigned char)(v.x * 127.5 + 127.5); q[1] = (unsigned char)(v.y * 127.5 + 127.5); q[2] = (unsigned char)(v.z * 127.5 + 127.5); }
    const int t = bd_png_add(g, px, n, n, 3); bd_free(px); return t;
}
static int bd_pore_tex(BdGlb *g, unsigned seed) {                               /* pele: celulas de Worley (segunda distancia menos a primeira) */
    const int n = 128, c = 20; double *h = BD_NEW(double, n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const double u = (x + 0.5) * c / n, v = (y + 0.5) * c / n; double a = 9, b = 9; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { const int cx = (int)u + i, cy = (int)v + j; const unsigned k = (unsigned)((cy + c) % c * c + (cx + c) % c) * 2 + seed; const double dx = cx + bd_hash01(k) - u, dy = cy + bd_hash01(k + 1) - v, d = sqrt(dx * dx + dy * dy); if (d < a) { b = a; a = d; } else if (d < b) b = d; } h[y * n + x] = bd_smooth(0, 0.35, b - a); }
    const int t = bd_height_tex(g, h, n, 0.8); bd_free(h); return t;
}
static int bd_weave_tex(BdGlb *g, int twill) {                                 /* ligamento tela (1/1) ou sarja (2/1): fio de cima em cada cruzamento */
    const int n = 128, c = twill ? 12 : 16; double *h = BD_NEW(double, n * n);
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const double u = (x + 0.5) * c / n, v = (y + 0.5) * c / n, a = u - floor(u) - 0.5, b = v - floor(v) - 0.5; const int i = (int)u, j = (int)v, up = twill ? (i + j) % 3 != 0 : (i + j) & 1; h[y * n + x] = up ? cos(BD_PI * a) * (0.75 + 0.25 * cos(2 * BD_PI * b)) : cos(BD_PI * b) * (0.75 + 0.25 * cos(2 * BD_PI * a)); }
    const int t = bd_height_tex(g, h, n, 2.2); bd_free(h); return t;
}
/* fios ou barbas com transparencia. kind 0 mecha de cabelo, 1 tufo de pelo, 2 pena (raque, barbas e pontas). v = 0 na raiz */
static int bd_strand_tex(BdGlb *g, int kind, unsigned seed) {
    const int w = 128, h = 128, ns = kind ? 26 : 30; unsigned char *px = BD_NEW(unsigned char, 4 * w * h); double *cov = BD_NEW(double, w * h), *lum = BD_NEW(double, w * h);
    if (kind == 2) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const double v = (y + 0.5) / h, u = (x + 0.5) / w * 2 - 1, a = fabs(u), wd = 0.95 * sqrt(bd_clamp(sin(BD_PI * pow(bd_clamp(v * 0.93 + 0.07, 0, 1), 0.75)), 0, 1)), bar = v * 34 - a * 9 + 20, fr = bar - floor(bar); const int gap = bd_hash01((unsigned)(int)(bar / 7) * 2u + (u > 0) + seed) > 0.86 && a > wd * 0.45 && fr < 0.4, sh = a < 0.035 * (1.3 - v);
        cov[y * w + x] = sh || (v > 0.10 && a < wd && !gap); lum[y * w + x] = sh ? 1.0 : 0.72 + 0.20 * sin(BD_PI * fr) - 0.12 * v;
    } else for (int s = 0; s < ns; s++) {
        const unsigned k = seed + 5u * (unsigned)s; const double x0 = (s + bd_hash01(k)) / ns, x1 = kind ? 0.5 + (x0 - 0.5) * 0.35 : x0 + 0.05 * (bd_hash01(k + 1) - 0.5), len = kind ? 0.65 + 0.35 * bd_hash01(k + 2) : 0.80 + 0.20 * bd_hash01(k + 2), lm = 0.65 + 0.35 * bd_hash01(k + 3), r0 = kind ? 3.6 : 3.2;
        for (int y = 0; y < h; y++) {
            const double v = (y + 0.5) / h; if (v > len) break; const double cx = (x0 + (x1 - x0) * v * v + 0.012 * sin(9 * v + s)) * w, r = r0 * (1 - 0.75 * v / len);
            for (int x = (int)floor(cx - r); x <= (int)ceil(cx + r); x++) if (x >= 0 && x < w) { const double d = fabs(x + 0.5 - cx) / r, c = bd_clamp(1.5 - 1.2 * d, 0, 1); if (c > cov[y * w + x]) { cov[y * w + x] = c; lum[y * w + x] = lm * (0.75 + 0.25 * sqrt(1 - bd_clamp(d * d, 0, 1))) * (kind ? 0.6 + 0.4 * v : 0.85 + 0.15 * v); } }
        }
    }
    for (int i = 0; i < w * h; i++) { px[4 * i] = px[4 * i + 1] = px[4 * i + 2] = (unsigned char)(255 * bd_clamp(pow(cov[i] > 0 ? lum[i] : 0.8, 1 / 2.2), 0, 1)); px[4 * i + 3] = (unsigned char)(255 * bd_clamp(cov[i], 0, 1)); }
    const int t = bd_png_add(g, px, w, h, 4); bd_free(px); bd_free(cov); bd_free(lum); return t;
}
/* uv por projecao de caixa (repete a cada tile metros), com vertices duplicados nas trocas de lado. src[v]: vertice de origem */
static BdMesh *bd_boxuv(const BdMesh *m, double tile, int **src) {
    BdMesh *r = BD_NEW(BdMesh, 1); r->t = BD_NEW(int, 3 * m->nt); r->nt = m->nt; int *id = BD_NEW(int, 3 * m->n), *sr = BD_NEW(int, 3 * m->n); r->uv = BD_NEW(double, 6 * m->n); for (int i = 0; i < 3 * m->n; i++) id[i] = -1;
    for (int i = 0; i < m->nt; i++) {
        const int *t = m->t + 3 * i; const BdV f = bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]])); const double x = fabs(f.x), y = fabs(f.y), z = fabs(f.z); const int ax = x > y && x > z ? 0 : y > z ? 1 : 2;
        for (int k = 0; k < 3; k++) { int *q = id + 3 * t[k] + ax; if (*q < 0) { const BdV p = m->p[t[k]]; const int n = r->n++; sr[n] = t[k]; r->uv[2 * n] = (ax == 0 ? p.z : p.x) / tile; r->uv[2 * n + 1] = (ax == 1 ? p.z : -p.y) / tile; *q = n; } r->t[3 * i + k] = *q; }
    }
    bd_free(id); *src = sr; return r;
}
