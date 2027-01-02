/* ---------- studio/object/arms.c: armas de epoca por codigo: espada, katana, facao, faca, machado, lanca, bastao, escudo, arco, besta, flecha, virote ----------
 * Cada peca e uma varredura densa ao longo de uma linha (secao oval, reta ou de lamina), com cor, metal e rugosidade por ponto; quem reduz e assa e
 * studio/finish. A arma nasce ja na mao (studio/motion/human.c): o meio da pegada na origem, a ponta para +Y, o corte para +Z. No arco a flecha
 * sai para +Z; na besta, para +Y, com o topo em -Z. Escudo: a face para +X. Metros. */
enum { ARM_STEEL, ARM_IRON, ARM_BRASS, ARM_WOOD, ARM_DARKWOOD, ARM_LEATHER, ARM_CORD, ARM_PAINT, ARM_FEATHER, ARM_BLADE, ARM_SHIELD, ARM_GUNMETAL, ARM_POLYMER, ARM_RUBBER };
enum { ARM_OVAL, ARM_BOX, ARM_EDGE2, ARM_EDGE1, ARM_WEDGE };
typedef struct { double y, o, a, b; } ArS;      /* ao longo, desvio em Z, meia largura em Z, meia espessura em X */
typedef struct { const ArS *s; int n, sec, mat, smooth, bend; double len[40], top; SiQ q; SiV t; const ObLook *k; uint64_t seed; double full; } ArP;      /* full: canaleta da lamina, ate esta altura */
static ArS ar_at(const ArP *p, double v) {
    const double s = geo_clamp(v, 0, 1) * p->len[p->n - 1]; int i = 1; while (i < p->n - 1 && p->len[i] < s) i++; const double h = p->len[i] - p->len[i - 1], x = h > 0 ? (s - p->len[i - 1]) / h : 0; double o[4]; const double *a = &p->s[i - 1].y, *b = &p->s[i].y;
    for (int k = 0; k < 4; k++) { if (!p->smooth) { o[k] = ob_mix(a[k], b[k], x); continue; } const double sl = (b[k] - a[k]) / h, da = i > 1 ? (b[k] - (&p->s[i - 2].y)[k]) / (p->len[i] - p->len[i - 2]) : sl, db = i + 1 < p->n ? ((&p->s[i + 1].y)[k] - a[k]) / (p->len[i + 1] - p->len[i - 1]) : sl; o[k] = (2 * x * x * x - 3 * x * x + 1) * a[k] + (x * x * x - 2 * x * x + x) * h * da + (3 * x * x - 2 * x * x * x) * b[k] + (x * x * x - x * x) * h * db; }
    return (ArS){o[0], o[1], si_max(o[2], 0), si_max(o[3], 0)};
}
/* textura dos materiais feita pela rede de imagem (a mesma fonte das armas neurais), vista plana, uma vez: ~/.katana/motion/weapons/mat/<nome>.png.
 * Quem gera e studio/motion/life.c; aqui ela so e lida. Sem o arquivo, fica o material por codigo. A geometria continua a do codigo (o arco se curva),
 * e o acabamento assa cor, metal, rugosidade e relevo no mesmo tipo de textura das pecas da rede */
typedef struct { int mat; const char *name; double size; const char *prompt; } ArTile;      /* size: metros que a imagem cobre */
#define AR_FLAT ", macro photograph seen flat from straight above, the surface fills the whole frame edge to edge, even shadowless studio light, no glare, no objects, no border, no background"
static const ArTile AR_TILES[] = {
    {ARM_WOOD, "wood", .16, "honey coloured seasoned pine wood, warm light brown, fine straight vertical grain, lightly oiled, matte" AR_FLAT},
    {ARM_DARKWOOD, "darkwood", .16, "walnut brown oiled yew wood of an old longbow, straight vertical grain, low contrast, worn satin finish" AR_FLAT},
    {ARM_LEATHER, "leather", .09, "worn brown vegetable tanned leather, fine pores, creases and darker patches" AR_FLAT},
    {ARM_IRON, "iron", .11, "dark forged iron, subtle hammer marks, scratches and slight oxidation" AR_FLAT},
    {ARM_STEEL, "steel", .14, "polished weapon steel with fine vertical brushing and small scratches, neutral grey" AR_FLAT},
    {ARM_BRASS, "brass", .07, "aged brass with tarnish and fine scratches" AR_FLAT},
    {ARM_FEATHER, "feather", .045, "grey and white barred goose flight feather vane, dense parallel diagonal barbs" AR_FLAT},
    {ARM_CORD, "cord", .02, "twisted natural linen bowstring fibres, beige, tightly packed vertical strands" AR_FLAT}};
#define AR_NTILE ((int)(sizeof AR_TILES / sizeof *AR_TILES))
static struct { RgbaImg im; double mean[3], lum; int got; } ar_img[AR_NTILE];
static void ar_tile_path(int t, char *o, size_t cap) { const char *h = getenv("HOME"); snprintf(o, cap, "%s/.katana/motion/weapons/mat/%s.png", h ? h : ".", AR_TILES[t].name); }
static double ar_lin(double x) { x /= 255; return x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4); }
static int ar_tile(int mat) {      /* o indice da textura do material, ja lida, ou -1 */
    const int m = mat == ARM_BLADE ? ARM_STEEL : mat; int t = 0; while (t < AR_NTILE && AR_TILES[t].mat != m) t++; if (t == AR_NTILE) return -1;
    if (!ar_img[t].got) { char f[1200]; ar_tile_path(t, f, sizeof f); struct stat st; if (stat(f, &st) || !rgba_load(f, &ar_img[t].im)) return -1; const size_t n = (size_t)ar_img[t].im.w * ar_img[t].im.h; for (size_t i = 0; i < n; i++) for (int c = 0; c < 3; c++) ar_img[t].mean[c] += ar_lin(ar_img[t].im.rgba[4 * i + c]) / (double)n; ar_img[t].lum = si_max(.2126 * ar_img[t].mean[0] + .7152 * ar_img[t].mean[1] + .0722 * ar_img[t].mean[2], .01); ar_img[t].got = 1; }
    return t;
}
static void ar_texel(int t, double u, double v, double *c) {      /* u, v em imagens; espelhada a cada volta, sem emenda; media de uma janela do tamanho do passo da malha */
    const RgbaImg *im = &ar_img[t].im; c[0] = c[1] = c[2] = 0;
    for (int k = 0; k < 9; k++) { double x = u + (k % 3 - 1) * .0003 / AR_TILES[t].size, y = v + (k / 3 - 1) * .0003 / AR_TILES[t].size; x = fabs(x - 2 * floor(x / 2 + .5)); y = fabs(y - 2 * floor(y / 2 + .5)); const int i = (int)si_clamp(x * (im->w - 1), 0, im->w - 1), j = (int)si_clamp((1 - y) * (im->h - 1), 0, im->h - 1); const uint8_t *q = im->rgba + 4 * ((size_t)j * im->w + i); for (int n = 0; n < 3; n++) c[n] += ar_lin(q[n]) / 9; }
}
static void ar_image(const ArP *w, SiV p, double a, double y, double edge, ObPt *o, double *up) {      /* troca a cor por codigo pela da imagem */
    const int t = ar_tile(w->mat); if (t < 0 || (w->mat == ARM_PAINT)) return;
    const double z = AR_TILES[t].size, cx = pow(cos(a), 4), cz = pow(sin(a), 4); double fx[3], fz[3], c[3]; ar_texel(t, (p.z - w->s[0].o) / z + .37, p.y / z, fx); ar_texel(t, p.x / z + .11, p.y / z, fz); for (int i = 0; i < 3; i++) c[i] = (fx[i] * cx + fz[i] * cz) / (cx + cz);
    const double l = geo_clamp((.2126 * c[0] + .7152 * c[1] + .0722 * c[2]) / ar_img[t].lum - 1, -.8, .8);      /* o veio: claro e escuro em volta da media */
    if (w->mat == ARM_FEATHER && w->k->has_body) for (int i = 0; i < 3; i++) c[i] = w->k->body[i] * (1 + .5 * l);
    if (w->mat == ARM_LEATHER) { const double pitch = 0.0125, h = (y + pitch * a / (2 * GEO_PI)) / pitch, f = h - floor(h), seam = 1 - ob_step(0.03, 0.14, si_min(f, 1 - f)); for (int i = 0; i < 3; i++) c[i] *= 1 - .6 * seam; }
    if (w->mat == ARM_BLADE) { const double sh = ob_step(0.72, 0.86, edge); for (int i = 0; i < 3; i++) c[i] = ob_mix(c[i], .66, .5 * sh); }
    for (int i = 0; i < 3; i++) o->col[i] = c[i]; o->rough = geo_clamp(o->rough - .10 * l, .12, .95); if (w->mat == ARM_STEEL || w->mat == ARM_BLADE || w->mat == ARM_IRON) o->metal = 1; if (w->mat != ARM_LEATHER) *up = .00012 * l; else *up += .00008 * l;
}
/* cor e relevo do material; p: ponto na peca, a: volta, y: ao longo. Devolve quanto a superficie sobe */
static double ar_skin(const ArP *w, SiV p, double a, double y, double edge, ObPt *o) {
    const uint64_t s = w->seed; const double worn = w->k->worn ? 1 : 0.4; const GV3 g = gv(p.x, p.y, p.z); double up = 0, lo[3], hi[3]; const double dirt = ob_step(0, 0.5, gkd_fbm(gv(p.x * 24, p.y * 24, p.z * 24), 4, s + 5));
    switch (w->mat) {
    case ARM_STEEL: case ARM_BLADE: case ARM_IRON: {
        ob_hex(w->mat == ARM_IRON ? 0x55565a : 0xb9bdc2, lo); const double grain = gkd_noise(gv(p.x * 2600, p.y * 90, p.z * 2600), s) * 0.5 + gkd_noise(gv(p.x * 900, p.y * 40, p.z * 900), s + 1) * 0.5, scr = ob_step(0.55, 0.8, gkd_noise(gv(p.z * 900 + p.y * 160, p.y * 14, p.x * 40), s + 3)), pit = ob_step(0.35, 0.7, gkd_fbm(gv(p.x * 160, p.y * 160, p.z * 160), 3, s + 9));
        const double dull = w->mat == ARM_IRON ? 0.8 : 0.25 + 0.3 * worn; for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (1 + 0.06 * grain - 0.16 * dull * dirt - 0.12 * pit * dull); o->metal = 1; o->rough = (w->mat == ARM_IRON ? 0.46 : 0.24) + 0.05 * grain + 0.14 * dull * dirt + 0.10 * worn * scr; up = -0.00008 * scr * worn - (w->mat == ARM_IRON ? 0.00035 : 0.00006) * pit;
        if (w->mat == ARM_IRON) up += 0.0004 * gkd_noise(gv(p.x * 70, p.y * 70, p.z * 70), s + 21); const double sh = ob_step(0.72, 0.86, edge); for (int i = 0; i < 3; i++) o->col[i] = ob_mix(o->col[i], 0.66, 0.5 * sh); o->rough = ob_mix(o->rough, 0.17 + 0.12 * worn * scr, sh);
        if (w->k->worn) { static const double RUST[3] = {.17, .060, .022}; const double r = 0.55 * ob_step(0.12, 0.4, gkd_fbm(gv(p.x * 45, p.y * 30, p.z * 45), 5, s + 31)) * (1 - sh); ob_tint(o->col, RUST, r); o->metal = 1 - 0.8 * r; o->rough = ob_mix(o->rough, 0.85, r); } break; }
    case ARM_GUNMETAL: { ob_hex(0x26282c, lo); const double gr = gkd_noise(gv(p.x * 1800, p.y * 1800, p.z * 1800), s), rub = ob_step(0.30, 0.62, gkd_fbm(gv(p.x * 60, p.y * 34, p.z * 60), 4, s + 5)); for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (1 + 0.05 * gr) + 0.05 * rub * (0.4 + worn); o->metal = 0.9; o->rough = 0.40 + 0.05 * gr + 0.10 * dirt - 0.06 * rub; up = 0.00002 * gr; break; }
    case ARM_POLYMER: case ARM_RUBBER: { ob_hex(w->mat == ARM_RUBBER ? 0x141414 : 0x1d1e20, lo); if (w->k->has_grip && w->mat == ARM_POLYMER) memcpy(lo, w->k->grip, sizeof lo); const double gr = gkd_noise(gv(p.x * 1500, p.y * 1500, p.z * 1500), s); for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (1 + 0.10 * gr) + 0.012 * dirt; o->metal = 0; o->rough = (w->mat == ARM_RUBBER ? 0.86 : 0.60) + 0.05 * gr; up = 0.00007 * gr; break; }
    case ARM_BRASS: ob_hex(0xb48a3c, lo); for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (1 - 0.38 * dirt + 0.05 * gkd_noise(gv(p.x * 700, p.y * 700, p.z * 700), s)); o->metal = 1; o->rough = 0.28 + 0.2 * dirt; break;
    case ARM_WOOD: case ARM_DARKWOOD: case ARM_PAINT: {
        ob_hex(w->mat == ARM_DARKWOOD ? 0x7a4d2a : 0xcda36c, lo); ob_hex(w->mat == ARM_DARKWOOD ? 0x3a2212 : 0x83552c, hi); ob_wood(gv(p.x + 0.06, p.z - 0.04, p.y), s, lo, hi, 0.0046, o); static const double SOIL[3] = {.09, .055, .032}; ob_tint(o->col, SOIL, 0.22 * worn * dirt); o->rough += 0.06; up = 0.00008 * gkd_noise(gv(p.x * 900, p.y * 18, p.z * 900), s + 2);
        if (w->mat == ARM_PAINT && w->k->has_body) { const double c = 1 - worn * ob_step(0.25, 0.45, gkd_fbm(gv(p.x * 50, p.y * 30, p.z * 50), 4, s + 7)); ob_tint(o->col, w->k->body, 0.94 * c); o->rough = ob_mix(o->rough, 0.36, c); } break; }
    case ARM_LEATHER: { ob_hex(0x4a2c18, lo); if (w->k->has_grip) memcpy(lo, w->k->grip, sizeof lo); const double pitch = 0.0125, h = (y + pitch * a / (2 * GEO_PI)) / pitch, f = h - floor(h), e = si_min(f, 1 - f), seam = 1 - ob_step(0.03, 0.14, e), gr = gkd_fbm(gv(p.x * 520, p.y * 520, p.z * 520), 3, s), rub = ob_step(0.05, 0.5, dirt); up = 0.0009 * sqrt(ob_step(0, 0.32, e)) + 0.0001 * gr; for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (1 + 0.35 * gr) * (1 - 0.6 * seam) + 0.02 * rub; o->metal = 0; o->rough = 0.62 - 0.12 * rub + 0.2 * seam; break; }
    case ARM_CORD: { ob_hex(0xcbb98e, lo); const double tw = sin(a * 3 + y * 2600); up = 0.00025 * tw; for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (0.78 + 0.2 * tw); o->rough = 0.8; break; }
    case ARM_FEATHER: { ob_hex(w->k->has_body ? 0xffffff : 0xd9d5cc, lo); if (w->k->has_body) memcpy(lo, w->k->body, sizeof lo); const double b = sin((p.y * 0.8 + fabs(p.z) * 1.2) * 5200), bar = ob_step(0.1, 0.5, sin(p.y * 330)); for (int i = 0; i < 3; i++) o->col[i] = lo[i] * (0.86 + 0.08 * b) * (1 - 0.35 * bar * !w->k->has_body); o->rough = 0.8; break; }
    case ARM_SHIELD: {      /* tabuas, tinta, aro e bossa: y e o eixo, para fora */
        const double r = hypot(p.x, p.z), rim = ob_step(0.284, 0.286, r), boss = 1 - ob_step(0.086, 0.088, r), id = floor(p.x / 0.074 + 0.5), e = 0.037 - fabs(p.x - id * 0.074); ob_hex(0xb98d58, lo); ob_hex(0x6d4726, hi); ob_wood(gv(p.x + 0.05, p.y + 0.06 + 0.01 * id, p.z + id), s + (uint64_t)(int64_t)(id + 9) * 17, lo, hi, 0.0055, o); o->rough = 0.7; const double gap = 1 - ob_step(0.0004, 0.0022, e); up = -0.0012 * gap;
        const int front = w->top > 0 && y > 0; if (front && w->k->has_body) { const double c = 1 - worn * ob_step(0.22, 0.42, gkd_fbm(gv(p.x * 30, 0, p.z * 30), 5, s + 7)), cross = si_max(1 - ob_step(0.030, 0.032, fabs(p.x)), 1 - ob_step(0.030, 0.032, fabs(p.z))); double q[3]; for (int i = 0; i < 3; i++) q[i] = ob_mix(w->k->body[i], 0.72, 0.85 * cross); ob_tint(o->col, q, 0.93 * c); o->rough = ob_mix(o->rough, 0.42, c); }
        for (int i = 0; i < 3; i++) o->col[i] *= (1 - 0.7 * gap) * (1 - 0.25 * dirt); const double m = si_max(rim, front ? boss : 0); if (m > 0) { double ir[3]; ob_hex(0x5d5f63, ir); const double ph = a * 14 / (2 * GEO_PI), rv = hypot((ph - floor(ph) - 0.5) * 2 * GEO_PI * 0.3 / 14, r - 0.297), rb = si_max(0, 1 - pow(rv / 0.006, 2)); for (int i = 0; i < 3; i++) ir[i] *= 1 + 0.1 * gkd_noise(gv(p.x * 200, p.y * 200, p.z * 200), s + 3) - 0.3 * dirt; ob_tint(o->col, ir, m); o->metal = 0.95 * m; o->rough = ob_mix(o->rough, 0.42 + 0.14 * dirt, m); up = ob_mix(up, 0.002 * rim * front + 0.003 * sqrt(rb) * rim * front + 0.0003 * gkd_noise(gv(p.x * 60, p.y * 60, p.z * 60), s + 4), m); } (void)g; break; }
    } return up;
}
static void ar_surf(double u, double v, void *q, ObPt *o) {
    const ArP *w = q; const ArS s = ar_at(w, v); const double a = 2 * GEO_PI * u, c = cos(a), d = sin(a); double x, z, edge = 0;
    if (w->sec == ARM_OVAL) { x = s.b * c; z = s.a * d; }
    else if (w->sec == ARM_BOX) { const double r = pow(pow(fabs(c), 6) + pow(fabs(d), 6), -1.0 / 6); x = s.b * c * r; z = s.a * d * r; }
    else {      /* lamina: fio em +Z (e em -Z, se de dois gumes); a espessura cai ate o fio */
        const double t = d, k = w->sec == ARM_EDGE2 ? fabs(t) : w->sec == ARM_EDGE1 ? (t + 1) / 2 : 0; double th = w->sec == ARM_EDGE2 ? 1 - pow(k, 1.7) : w->sec == ARM_EDGE1 ? (k < 0.62 ? 1 - 0.25 * k / 0.62 : 0.75 * (1 - pow((k - 0.62) / 0.38, 1.25))) * ob_step(0, 0.02, k) : 1 - pow(fabs(t), 8);
        edge = k; if (w->full > 0 && s.y < w->full) { const double f = w->sec == ARM_EDGE2 ? t / 0.30 : (t + 0.52) / 0.2; th *= 1 - 0.55 * exp(-f * f * f * f) * ob_step(w->full, w->full - 0.06, s.y); } x = (c >= 0 ? 1 : -1) * s.b * si_max(th, 0) * si_min(1, fabs(c) * 12); z = s.a * t;
    }
    /* secao de pe na linha, quando ela curva muito */
    SiV p = si_v(x, s.y, z + s.o), n = si_v(x, 0, z); if (w->bend) { const ArS e = ar_at(w, v + 0.004), f = ar_at(w, v - 0.004); SiV t = si_unit(si_v(0, e.y - f.y, e.o - f.o)); const SiV N = si_v(0, -t.z, t.y); p = si_add(si_v(x, s.y, s.o), si_mul(N, z)); n = si_add(si_v(x, 0, 0), si_mul(N, z)); }
    double up = ar_skin(w, p, a, w->mat == ARM_SHIELD ? p.y - 0.004 : p.y, edge, o); ar_image(w, p, a, p.y, edge, o, &up); if (si_len(n) > 0.0012) p = si_add(p, si_mul(w->mat == ARM_SHIELD ? si_v(0, p.y > 0.004 ? 1 : -1, 0) : si_unit(n), up)); p = si_add(si_qrot(w->q, p), w->t); o->p[0] = p.x; o->p[1] = p.y; o->p[2] = p.z;
}
#define AR_Q0 ((SiQ){0, 0, 0, 1})
static void ar_put(SiModel *m, const ObLook *k, const ArS *s, int n, int sec, int mat, int flags, double full, SiQ q, SiV t) {      /* flags: 1 curva suave, 2 secao acompanha a linha */
    ArS cl[40]; int cn = 0; if (n < 38) { if (s[0].a > 0) { cl[cn] = s[0]; cl[cn].a = cl[cn].b = 0; cn++; } for (int i = 0; i < n; i++) cl[cn++] = s[i]; if (s[n - 1].a > 0) { cl[cn] = s[n - 1]; cl[cn].a = cl[cn].b = 0; cn++; } s = cl; n = cn; }      /* tampa as pontas */
    ArP p; memset(&p, 0, sizeof p); p.s = s; p.n = n; p.sec = sec; p.mat = mat; p.smooth = flags & 1; p.bend = flags >> 1 & 1; p.k = k; p.q = q; p.t = t; p.full = full; p.top = 1; p.seed = k->seed * 131 + (uint64_t)m->nv * 7 + 3; double per = 0; for (int i = 0; i < n; i++) per = si_max(per, 2 * GEO_PI * sqrt((s[i].a * s[i].a + s[i].b * s[i].b) / 2)); for (int i = 1; i < n; i++) p.len[i] = p.len[i - 1] + sqrt(pow(s[i].y - s[i - 1].y, 2) + pow(s[i].o - s[i - 1].o, 2) + pow(s[i].a - s[i - 1].a, 2) + pow(s[i].b - s[i - 1].b, 2)) + 1e-9;
    ob_grid(m, (int)si_clamp(per / 0.0007, 24, 560), (int)si_clamp(p.len[n - 1] / 0.0009, 16, 1100), 1, ar_surf, &p);
}
#define AR(sec, mat, fl, full, q, t, ...) do { static const ArS S_[] = {__VA_ARGS__}; ar_put(m, k, S_, (int)(sizeof S_ / sizeof *S_), sec, mat, fl, full, q, t); } while (0)
#define AR_X90 si_qaxis(si_v(1, 0, 0), GEO_PI / 2)      /* +Y -> +Z */
#define AR_SIDE si_qcols(si_v(0, 0, 1), si_v(1, 0, 0), si_v(0, 1, 0))      /* ao longo de X, desvio em Y */
#define AR_Z90 si_qaxis(si_v(0, 0, 1), -GEO_PI / 2)      /* +Y -> +X */
static void ar_sword(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; AR(ARM_EDGE2, ARM_BLADE, 0, 0.60, AR_Q0, O, {0.066, 0, 0, 0}, {0.066, 0, .024, .0026}, {0.40, 0, .0205, .0022}, {0.70, 0, .0165, .0018}, {0.775, 0, .0125, .0016}, {0.812, 0, .0068, .0012}, {0.830, 0, 0, .0002});
    AR(ARM_OVAL, ARM_LEATHER, 0, 0, AR_Q0, O, {-0.054, 0, 0, 0}, {-0.054, 0, .0125, .0095}, {-0.02, 0, .0138, .0106}, {0.02, 0, .0148, .0112}, {0.056, 0, .0150, .0115}, {0.056, 0, 0, 0});
    AR(ARM_BOX, ARM_STEEL, 0, 0, si_qaxis(si_v(1, 0, 0), GEO_PI / 2), si_v(0, .062, 0), {-0.098, 0, 0, 0}, {-0.098, 0, .0075, .0065}, {-0.09, 0, .0082, .0072}, {-0.05, 0, .0056, .0056}, {-0.018, 0, .0062, .0088}, {0.018, 0, .0062, .0088}, {0.05, 0, .0056, .0056}, {0.09, 0, .0082, .0072}, {0.098, 0, .0075, .0065}, {0.098, 0, 0, 0});
    AR(ARM_OVAL, ARM_STEEL, 0, 0, AR_Z90, si_v(0, -.076, 0), {-.0125, 0, 0, 0}, {-.0125, 0, .010, .010}, {-.0085, 0, .0125, .0125}, {-.0075, 0, .0225, .0225}, {-.0055, 0, .0245, .0245}, {.0055, 0, .0245, .0245}, {.0075, 0, .0225, .0225}, {.0085, 0, .0125, .0125}, {.0125, 0, .010, .010}, {.0125, 0, 0, 0});
}
static void ar_curved(SiModel *m, const ObLook *k, int machete) {      /* katana, ou facao */
    const SiV O = {0, 0, 0}; if (machete) { AR(ARM_EDGE1, ARM_BLADE, 1, 0, AR_Q0, O, {.058, 0, 0, 0}, {.0581, 0, .019, .0018}, {.15, .001, .021, .0017}, {.30, .004, .027, .0015}, {.40, .005, .030, .0013}, {.45, .001, .025, .0012}, {.478, -.008, .013, .001}, {.485, -.014, 0, .0002}); AR(ARM_OVAL, ARM_DARKWOOD, 1, 0, AR_Q0, O, {-.062, 0, 0, 0}, {-.0615, -.004, .017, .010}, {-.045, -.003, .019, .012}, {-.01, 0, .0145, .0115}, {.03, 0, .0155, .0115}, {.060, 0, .017, .011}, {.0605, 0, 0, 0}); return; }
    AR(ARM_EDGE1, ARM_BLADE, 1, .60, AR_Q0, O, {.093, .001, 0, 0}, {.0932, .001, .0155, .0036}, {.25, -.0065, .0148, .0034}, {.45, -.0085, .0138, .0031}, {.62, -.004, .0128, .0028}, {.735, .003, .0118, .0025}, {.768, .0055, .0095, .002}, {.795, .003, .0045, .0012}, {.803, .0005, 0, .0002});
    AR(ARM_BOX, ARM_BRASS, 0, 0, AR_Q0, O, {.0895, .001, 0, 0}, {.0895, .001, .0165, .0048}, {.108, 0, .0162, .0045}, {.108, 0, 0, 0}); AR(ARM_OVAL, ARM_IRON, 0, 0, AR_Q0, O, {.083, .001, 0, 0}, {.083, .001, .036, .034}, {.084, .001, .038, .036}, {.0885, .001, .038, .036}, {.0895, .001, .036, .034}, {.0895, .001, 0, 0});
    AR(ARM_OVAL, ARM_LEATHER, 1, 0, AR_Q0, O, {-.155, .010, 0, 0}, {-.1548, .010, .0155, .011}, {-.08, .004, .0158, .0115}, {0, .001, .0160, .0118}, {.083, .001, .0172, .0125}, {.0832, .001, 0, 0}); AR(ARM_OVAL, ARM_BRASS, 0, 0, AR_Q0, O, {-.166, .011, 0, 0}, {-.166, .011, .013, .009}, {-.162, .011, .0168, .0125}, {-.150, .010, .0172, .0128}, {-.150, .010, 0, 0});
}
static void ar_knife(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; AR(ARM_EDGE1, ARM_BLADE, 1, .15, AR_Q0, O, {.057, 0, 0, 0}, {.0571, 0, .0145, .0021}, {.12, 0, .0150, .0019}, {.17, -.001, .0140, .0017}, {.205, -.005, .0090, .0014}, {.222, -.009, .0035, .0009}, {.227, -.011, 0, .0002});
    AR(ARM_OVAL, ARM_DARKWOOD, 1, 0, AR_Q0, O, {-.060, 0, 0, 0}, {-.0598, 0, .0145, .0098}, {-.048, 0, .0168, .0112}, {-.015, 0, .0138, .0108}, {.022, 0, .0150, .0112}, {.050, 0, .0135, .0102}, {.0502, 0, 0, 0}); AR(ARM_BOX, ARM_BRASS, 0, 0, AR_Q0, O, {.049, 0, 0, 0}, {.049, 0, .021, .0086}, {.050, 0, .0225, .0095}, {.0565, 0, .0225, .0095}, {.0575, 0, .021, .0086}, {.0575, 0, 0, 0});
}
static void ar_axe(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; AR(ARM_OVAL, ARM_WOOD, 1, 0, AR_Q0, O, {-.155, .012, 0, 0}, {-.1545, .012, .016, .011}, {-.14, .010, .0205, .0135}, {-.10, .004, .0165, .0120}, {0, 0, .0160, .0120}, {.20, -.004, .0170, .0118}, {.38, 0, .0185, .0112}, {.50, 0, .0195, .0108}, {.532, 0, .0185, .0100}, {.5325, 0, 0, 0});
    /* cabeca: varrida da nuca (-Z) ao fio (+Z); a altura da peca e o "a" da secao */
    { ArS s[20]; int n = 0; static const double H[][3] = {{-.052, .022, .0135}, {-.050, .024, .0150}, {-.034, .025, .0165}, {-.022, .026, .0195}, {0, .027, .0210}, {.022, .026, .0185}, {.034, .025, .0130}, {.060, .029, .0085}, {.090, .040, .0052}, {.112, .054, .0028}, {.124, .062, .0012}, {.1285, .063, .0002}}; s[n++] = (ArS){H[0][0], 0, 0, 0}; for (int i = 0; i < 12; i++) s[n++] = (ArS){H[i][0], i > 6 ? .012 * pow((i - 6) / 5.0, 1.4) : 0, H[i][1], H[i][2]}; ar_put(m, k, s, n, ARM_BOX, ARM_IRON, 0, 0, AR_X90, si_v(0, .490, 0)); }
}
static void ar_pole(SiModel *m, const ObLook *k, int spear) {
    const SiV O = {0, 0, 0}; if (!spear) { AR(ARM_OVAL, ARM_WOOD, 0, 0, AR_Q0, O, {-.60, 0, 0, 0}, {-.60, 0, .0125, .0125}, {-.595, 0, .0145, .0145}, {1.095, 0, .0145, .0145}, {1.10, 0, .0125, .0125}, {1.10, 0, 0, 0}); AR(ARM_OVAL, ARM_IRON, 0, 0, AR_Q0, O, {-.604, 0, 0, 0}, {-.604, 0, .014, .014}, {-.600, 0, .0163, .0163}, {-.535, 0, .0163, .0163}, {-.535, 0, .013, .013}); AR(ARM_OVAL, ARM_IRON, 0, 0, AR_Q0, O, {1.035, 0, .013, .013}, {1.035, 0, .0163, .0163}, {1.100, 0, .0163, .0163}, {1.104, 0, .014, .014}, {1.104, 0, 0, 0}); return; }
    AR(ARM_OVAL, ARM_WOOD, 0, 0, AR_Q0, O, {-.62, 0, 0, 0}, {-.62, 0, .010, .010}, {-.60, 0, .0135, .0135}, {.2, 0, .0142, .0142}, {1.0, 0, .0135, .0135}, {1.14, 0, .0115, .0115}, {1.14, 0, 0, 0}); AR(ARM_OVAL, ARM_LEATHER, 0, 0, AR_Q0, O, {-.075, 0, .012, .012}, {-.074, 0, .0146, .0146}, {.075, 0, .0146, .0146}, {.076, 0, .012, .012});
    AR(ARM_OVAL, ARM_IRON, 0, 0, AR_Q0, O, {1.04, 0, .012, .012}, {1.04, 0, .0155, .0155}, {1.055, 0, .0160, .0160}, {1.13, 0, .0125, .0125}, {1.18, 0, .0085, .0080}, {1.19, 0, 0, 0}); AR(ARM_EDGE2, ARM_BLADE, 1, 0, AR_Q0, O, {1.165, 0, 0, 0}, {1.166, 0, .008, .0062}, {1.20, 0, .021, .0052}, {1.235, 0, .0255, .0046}, {1.30, 0, .0195, .0040}, {1.37, 0, .0095, .0028}, {1.402, 0, 0, .0003});
}
static void ar_shield(SiModel *m, const ObLook *k) {      /* o braco passa por dentro: centro atras da mao, face para +X */
    const SiV c = si_v(.086, 0, -.105); AR(ARM_OVAL, ARM_SHIELD, 0, 0, AR_Z90, c, {0, 0, 0, 0}, {0, 0, .284, .284}, {-.003, 0, .286, .286}, {-.003, 0, .306, .306}, {0, 0, .310, .310}, {.010, 0, .310, .310}, {.0125, 0, .306, .306}, {.0125, 0, .2855, .2855}, {.010, 0, .284, .284}, {.012, 0, .20, .20}, {.014, 0, .100, .100}, {.0165, 0, .098, .098}, {.0175, 0, .080, .080}, {.028, 0, .074, .074}, {.046, 0, .060, .060}, {.059, 0, .040, .040}, {.066, 0, .018, .018}, {.067, 0, 0, 0});
    /* alca da mao e correia do braco */
    AR(ARM_OVAL, ARM_LEATHER, 1, 0, AR_Q0, si_v(0, 0, 0), {-.075, 0, 0, 0}, {-.0745, 0, .012, .012}, {0, 0, .0135, .0135}, {.0745, 0, .012, .012}, {.075, 0, 0, 0}); for (int e = -1; e < 2; e += 2) { const SiV a = si_v(-.004, e * .072, 0); ArS s[] = {{0, 0, 0, 0}, {0, 0, .010, .008}, {.091, 0, .010, .008}, {.091, 0, 0, 0}}; ar_put(m, k, s, 4, ARM_BOX, ARM_IRON, 0, 0, AR_Z90, a); }
    { ArS s[13]; for (int i = 0; i < 13; i++) { const double t = GEO_PI * i / 12; s[i] = (ArS){-.062 * cos(t), .108 * sin(t), .0022, .021}; } ar_put(m, k, s, 13, ARM_BOX, ARM_LEATHER, 3, 0, si_qaxis(si_v(0, 1, 0), -GEO_PI / 2), si_v(.086, 0, -.225)); }
}
/* arco: a corda e a curva puxada sao de studio/motion/arms.c (AR_BOW: ponta em y, z da corda, quanto a ponta anda) */
#define AR_BOWY .725
#define AR_BOWZ -.165
static void ar_bow(SiModel *m, const ObLook *k) {
    const SiV O = {0, 0, 0}; ArS s[23]; for (int i = 0; i < 23; i++) { const double y = -.745 + 1.49 * i / 22, a = fabs(y) / .745, f = si_max(0, (a - .10) / .90), z = .012 - .185 * pow(f, 1.85) + .040 * ob_step(.88, 1.0, a) * (a - .88) / .12; s[i] = (ArS){y, z, ob_mix(.0125, .0050, f), ob_mix(.0165, .0065, pow(f, 1.3))}; } s[0].a = s[22].a = .0035; s[0].b = s[22].b = .0045; ar_put(m, k, s, 23, ARM_OVAL, ARM_DARKWOOD, 3, 0, AR_Q0, O);
    AR(ARM_OVAL, ARM_LEATHER, 1, 0, AR_Q0, O, {-.062, .008, 0, 0}, {-.0615, .008, .0165, .0168}, {-.03, .006, .0185, .0180}, {.02, .006, .0175, .0178}, {.0555, .008, .0155, .0168}, {.056, .008, 0, 0}); for (int e = -1; e < 2; e += 2) { ArS c[] = {{.725, -.1445, .0062, .0072}, {.726, -.1445, .0075, .0085}, {.744, -.139, .0068, .0078}, {.7455, -.139, 0, 0}}; ar_put(m, k, c, 4, ARM_OVAL, ARM_BRASS, 0, 0, e > 0 ? AR_Q0 : si_qaxis(si_v(0, 0, 1), GEO_PI), O); }
}
#define AR_XBX .335
#define AR_XBY .235
static void ar_crossbow(SiModel *m, const ObLook *k) {      /* cano em +Y, topo em -Z, punho na origem */
    const SiV O = {0, 0, 0}; AR(ARM_BOX, ARM_DARKWOOD, 1, 0, AR_Q0, O, {-.315, -.022, 0, 0}, {-.3145, -.022, .048, .0165}, {-.29, -.024, .050, .0190}, {-.18, -.034, .034, .0190}, {-.07, -.044, .0215, .0195}, {0, -.046, .0205, .0200}, {.10, -.046, .0225, .0215}, {.24, -.047, .0225, .0225}, {.355, -.048, .0205, .0210}, {.372, -.048, .0165, .0170}, {.3725, -.048, 0, 0});
    AR(ARM_OVAL, ARM_DARKWOOD, 1, 0, si_qaxis(si_v(1, 0, 0), GEO_PI * .56), si_v(0, .012, -.030), {0, 0, .020, .014}, {.03, 0, .0175, .0145}, {.07, -.001, .0185, .0150}, {.094, -.002, .0160, .0130}, {.098, -.002, 0, 0});      /* cabo de pistola, para baixo (+Z) */
    AR(ARM_BOX, ARM_IRON, 0, 0, AR_Q0, O, {.045, -.0695, 0, 0}, {.045, -.0695, .0032, .0098}, {.352, -.0705, .0032, .0098}, {.352, -.0705, 0, 0}); AR(ARM_OVAL, ARM_BRASS, 0, 0, AR_Z90, si_v(0, .095, -.070), {-.0095, 0, 0, 0}, {-.0095, 0, .0115, .0115}, {.0095, 0, .0115, .0115}, {.0095, 0, 0, 0});      /* trilho e noz */
    { ArS s[21]; for (int i = 0; i < 21; i++) { const double x = -.345 + .69 * i / 20, a = fabs(x) / .345; s[i] = (ArS){x, .333 - .098 * pow(a, 1.9), ob_mix(.0095, .0045, a), ob_mix(.0185, .0085, a)}; } s[0].a = s[20].a = .003; ar_put(m, k, s, 21, ARM_BOX, ARM_STEEL, 3, 0, AR_SIDE, si_v(0, 0, -.060)); }      /* arco de aco: comprimento em X, curva em Y */
    { ArS s[17]; for (int i = 0; i < 17; i++) { const double t = -GEO_PI * .08 + GEO_PI * 1.16 * i / 16; s[i] = (ArS){.042 * cos(t), .042 * sin(t), .0042, .0042}; } ar_put(m, k, s, 17, ARM_OVAL, ARM_IRON, 3, 0, AR_SIDE, si_v(0, .366, -.050)); }      /* estribo */
    { ArS s[11]; for (int i = 0; i < 11; i++) { const double t = i / 10.0; s[i] = (ArS){.030 * sin(t * 1.9) + .012 * t, .062 * t, .0028, .0034}; } ar_put(m, k, s, 11, ARM_BOX, ARM_IRON, 3, 0, AR_Q0, si_v(0, .048, -.028)); } AR(ARM_OVAL, ARM_CORD, 1, 0, AR_Q0, O, {.300, -.048, .0250, .0250}, {.306, -.048, .0268, .0268}, {.340, -.048, .0262, .0262}, {.346, -.048, .0240, .0240});      /* gatilho, amarra */
}
static void ar_shaft(SiModel *m, const ObLook *k, int bolt) {      /* o encaixe da corda na origem, ponta em +Y */
    const SiV O = {0, 0, 0}; const double L = bolt ? .33 : .74, r = bolt ? .0048 : .0036, f0 = bolt ? .035 : .035, f1 = bolt ? .115 : .135; ArS s[] = {{0, 0, 0, 0}, {0, 0, r * .9, r * .9}, {.004, 0, r * 1.25, r * 1.25}, {.016, 0, r * 1.25, r * 1.25}, {.020, 0, r, r}, {L, 0, r, r}, {L, 0, 0, 0}}; ar_put(m, k, s, 7, ARM_OVAL, ARM_WOOD, 0, 0, AR_Q0, O);
    ArS h[] = {{L - .022, 0, r * .8, r * .8}, {L - .022, 0, r * 1.45, r * 1.45}, {L, 0, r * 1.3, r * 1.3}, {L + .012, 0, r, r}, {L + .02, 0, 0, 0}}; ar_put(m, k, h, 5, ARM_OVAL, ARM_IRON, 0, 0, AR_Q0, O); ArS b[] = {{L + .002, 0, 0, 0}, {L + .0025, 0, r * 2.9, .0016}, {L + .022, 0, r * 2.1, .0014}, {L + .046, 0, 0, .0003}}; ar_put(m, k, b, 4, ARM_EDGE2, ARM_BLADE, 0, 0, AR_Q0, O);
    for (int i = 0; i < 3; i++) { ArS w[] = {{f0, r, 0, 0}, {f0 + .001, r + .004, .0055, .00045}, {f0 + .010, r + .0062, .0072, .00045}, {(f0 + f1) / 2, r + .0046, .0056, .0004}, {f1 - .006, r + .0012, .0020, .0004}, {f1, r, 0, .0002}}; ar_put(m, k, w, 6, ARM_WEDGE, ARM_FEATHER, 0, 0, si_qaxis(si_v(0, 1, 0), 2 * GEO_PI * i / 3 + (bolt ? 0 : GEO_PI)), O); }
}
#include "studio/object/guns.c"
/* nome da arma -> letra da forma; o taco ja existia (b) */
typedef struct { const char *name; char kind; double size; } ArKind;
static const ArKind AR_KINDS[] = {{"sword", 's', .930}, {"katana", 'n', .969}, {"machete", 'j', .547}, {"knife", 'f', .287}, {"axe", 'x', .690}, {"spear", 'l', 2.022}, {"staff", 't', 1.708}, {"shield", 'e', .62}, {"bow", 'o', 1.491}, {"crossbow", 'q', .725}, {"arrow", 'r', .786}, {"bolt", 'w', .376}, {"bat", 'B', .84},
    {"pistol", 'P', .183}, {"revolver", 'V', .206}, {"rifle", 'R', .847}, {"shotgun", 'S', .942}, {"machinegun", 'M', 1.007}, {"barbell", 'H', 1.98}, {"curlbar", 'U', 1.98}, {"backbar", 'W', 1.98}, {"racket", 'T', .69}};
#define AR_N ((int)(sizeof AR_KINDS / sizeof *AR_KINDS))
static int ar_make(SiModel *m, char kind, const ObLook *k) {
    switch (kind) { case 's': ar_sword(m, k); break; case 'n': ar_curved(m, k, 0); break; case 'j': ar_curved(m, k, 1); break; case 'f': ar_knife(m, k); break; case 'x': ar_axe(m, k); break; case 'l': ar_pole(m, k, 1); break; case 't': ar_pole(m, k, 0); break; case 'e': ar_shield(m, k); break; case 'o': ar_bow(m, k); break; case 'q': ar_crossbow(m, k); break; case 'r': ar_shaft(m, k, 0); break; case 'w': ar_shaft(m, k, 1); break; case 'P': gn_pistol(m, k); break; case 'V': gn_revolver(m, k); break; case 'R': gn_rifle(m, k); break; case 'S': gn_shotgun(m, k); break; case 'M': gn_machinegun(m, k); break; case 'H': gn_barbell(m, k, .28); break; case 'U': gn_barbell(m, k, -.23); break; case 'W': gn_barbell(m, k, .45); break; case 'T': gn_racket(m, k); break; default: return 0; } return 1;
}
