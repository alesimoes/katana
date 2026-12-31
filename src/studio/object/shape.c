/* ---------- studio/object/shape.c: objetos de forma simples feitos por codigo, em segundos: taco, caixa, barril, tambor ----------
 * Cada peca e uma superficie parametrica densa (um ponto a cada 0,5 a 2 mm) com cor, metal e rugosidade por vertice, na mesma forma da malha que
 * sai de katana trellis: quem reduz, abre a UV e assa as texturas e studio/finish. Metros. */
#ifndef OB_SHAPE
#define OB_SHAPE
typedef struct { double p[3], col[3], metal, rough; } ObPt;      /* col: linear */
typedef struct { double body[3], grip[3]; int has_body, has_grip, metal, worn, tape; uint64_t seed; double size; } ObLook;
typedef void (*ObSurf)(double u, double v, void *q, ObPt *o);      /* u em volta, v ao longo, de 0 a 1; dv x du aponta para fora */

static double ob_mix(double a, double b, double t) { return a + (b - a) * t; }
static double ob_step(double a, double b, double x) { const double t = geo_clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static void ob_tint(double *c, const double *d, double t) { for (int i = 0; i < 3; i++) c[i] = ob_mix(c[i], d[i], t); }
static void ob_hex(uint32_t h, double *c) { for (int i = 0; i < 3; i++) { const double x = (h >> (16 - 8 * i) & 255) / 255.; c[i] = x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4); } }
/* nu x nv pontos; wrap: u fecha a volta */
static void ob_grid(SiModel *m, int nu, int nv, int wrap, ObSurf f, void *q) {
    const int base = m->nv, W = wrap ? nu : nu + 1; SiV *n = xalloc((size_t)W * (size_t)(nv + 1), sizeof *n);
    for (int j = 0; j <= nv; j++) for (int i = 0; i < W; i++) {
        ObPt o; memset(&o, 0, sizeof o); f((double)i / nu, (double)j / nv, q, &o); SiVx x = si_vx0(); for (int k = 0; k < 3; k++) { x.p[k] = (float)o.p[k]; x.c[k] = (uint16_t)(si_clamp(o.col[k], 0, 1) * 65535 + .5); }
        x.mr[0] = (uint16_t)(si_clamp(o.metal, 0, 1) * 65534 + .5); x.mr[1] = (uint16_t)(si_clamp(o.rough, .05, 1) * 65534 + .5); si_vadd(m, &x);
    }
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) {
        const int i1 = wrap ? (i + 1) % nu : i + 1, a = j * W + i, b = j * W + i1, c = a + W, d = b + W, T[2][3] = {{a, c, b}, {b, c, d}};
        for (int t = 0; t < 2; t++) { SiV p[3]; for (int k = 0; k < 3; k++) p[k] = si_f3(m->V[base + T[t][k]].p); const SiV g = si_cross(si_sub(p[1], p[0]), si_sub(p[2], p[0])); if (si_len(g) < 1e-14) continue; si_tadd(m, base + T[t][0], base + T[t][1], base + T[t][2], 0, 0); for (int k = 0; k < 3; k++) n[T[t][k]] = si_add(n[T[t][k]], g); }
    }
    for (int i = 0; i < W * (nv + 1); i++) si_put3(m->V[base + i].n, si_unit(n[i])); free(n);
}
/* linha quebrada (raio, altura) com cantos arredondados por amostragem: devolve o ponto na fracao t do comprimento */
typedef struct { int n; const double (*p)[2]; double len[64]; } ObLine;
static void ob_line(ObLine *l, const double (*p)[2], int n) { l->n = n; l->p = p; l->len[0] = 0; for (int i = 1; i < n; i++) l->len[i] = l->len[i - 1] + hypot(p[i][0] - p[i - 1][0], p[i][1] - p[i - 1][1]); }
static void ob_at(const ObLine *l, double t, int smooth, double *r, double *y) {
    const double s = geo_clamp(t, 0, 1) * l->len[l->n - 1]; int i = 1; while (i < l->n - 1 && l->len[i] < s) i++; const double h = l->len[i] - l->len[i - 1], x = h > 0 ? (s - l->len[i - 1]) / h : 0; double o[2];
    for (int k = 0; k < 2; k++) {
        const double a = l->p[i - 1][k], b = l->p[i][k]; if (!smooth) { o[k] = ob_mix(a, b, x); continue; }
        const double da = i > 1 ? (b - l->p[i - 2][k]) / (l->len[i] - l->len[i - 2]) : (b - a) / h, db = i + 1 < l->n ? (l->p[i + 1][k] - a) / (l->len[i + 1] - l->len[i - 1]) : (b - a) / h;      /* Hermite pelo comprimento */
        o[k] = (2 * x * x * x - 3 * x * x + 1) * a + (x * x * x - 2 * x * x + x) * h * da + (3 * x * x - 2 * x * x * x) * b + (x * x * x - x * x) * h * db;
    }
    *r = si_max(o[0], 0); *y = o[1];
}
/* madeira cortada de um tronco cujo miolo passa em `pith` ao longo de Z. Os aneis sao finos e discretos: cada ano tem a sua largura e a sua forca, e some e
 * volta ao longo da peca; por cima, a fibra e os poros, riscos curtos no sentido do comprimento, e uma variacao larga de tom e de brilho */
static void ob_wood(GV3 p, uint64_t s, const double *lo, const double *hi, double ring, ObPt *o) {
    const double wx = .007 * gkd_noise(gv(p.x * 8, p.y * 8, p.z * 1.6), s) + .0012 * gkd_noise(gv(p.x * 40, p.y * 40, p.z * 5), s + 5), wy = .007 * gkd_noise(gv(p.x * 8, p.y * 8, p.z * 1.6), s + 7); double R = hypot(p.x + wx, p.y + wy) / (.46 * ring);
    R += .85 * gkd_noise(gv(R * .31, 0, 0), s + 3) + 1.6 * gkd_noise(gv(R * .07, 0, 3), s + 4); const double id = floor(R), f = R - id, year = .5 + .5 * gkd_hash((int64_t)id, 5, 1, s), late = ob_step(.25, .88, f) * (1 - ob_step(.90, 1, f));
    const double fade = ob_step(-.45, .5, gkd_noise(gv(p.x * 22, p.y * 22, p.z * 3.5), s + 9)), fib = .45 * gkd_noise(gv(p.x * 1100, p.y * 1100, p.z * 10), s + 11) + .55 * gkd_noise(gv(p.x * 420, p.y * 420, p.z * 4), s + 12), pore = ob_step(.38, .75, gkd_noise(gv(p.x * 1900, p.y * 1900, p.z * 55), s + 13)) * (1 - .6 * late), big = gkd_noise(gv(p.x * 16, p.y * 16, p.z * 2.4), s + 17), warm = gkd_noise(gv(p.x * 11, p.y * 11, p.z * 1.7), s + 19);
    const double t = geo_clamp(.13 + late * (.12 + .46 * year * year) * (.35 + .65 * fade) + .17 * fib + .12 * big + .24 * pore, 0, 1); static const double TINT[3] = {.045, 0, -.07}; for (int i = 0; i < 3; i++) o->col[i] = ob_mix(lo[i], hi[i], t) * (1 + TINT[i] * warm); o->rough = .37 + .10 * pore + .05 * fib + .06 * big - .05 * late * year; o->metal = 0;
}

/* ---- taco de beisebol: deitado, ao longo de Z, ponta grossa em +Z ---- */
#define OB_BAT .84      /* comprimento do desenho; o acabamento leva ao tamanho pedido */
typedef struct { const ObLook *k; ObLine l; } ObBat;
static void ob_bat(double u, double v, void *q, ObPt *o) {
    const ObBat *b = q; const ObLook *k = b->k; double r, y; ob_at(&b->l, v, 1, &r, &y); const double a = 2 * GEO_PI * u, c = cos(a), s = -sin(a), G0 = .036, G1 = .285; const uint64_t sd = k->seed; double dr = 0; const GV3 p = gv(r * c, r * s, y);
    static const double DARK[3] = {.012, .011, .010}; double base[3];
    if (k->metal) {      /* aluminio escovado em volta, tampa de borracha na ponta */
        ob_hex(0xc3c7cb, base); if (k->has_body) memcpy(base, k->body, sizeof base); const double br = gkd_noise(gv(c * 3, s * 3, y * 2600), sd) * .5 + gkd_noise(gv(c * 9, s * 9, y * 900), sd + 1) * .5; for (int i = 0; i < 3; i++) o->col[i] = base[i] * (1 + .07 * br); o->metal = k->has_body ? .85 : 1; o->rough = .27 + .07 * br;
        const double cap = ob_step(.8085, .8092, y); if (cap > 0) { ob_tint(o->col, DARK, cap); o->metal *= 1 - cap; o->rough = ob_mix(o->rough, .7, cap); }
    } else {
        double lo[3], hi[3]; ob_hex(0xe3bd86, lo); ob_hex(0x9a6431, hi); ob_wood(gv(p.x + .125, p.y - .03, p.z), sd, lo, hi, .0042, o);
        if (k->has_body) { double hidden[3]; memcpy(hidden, o->col, sizeof hidden); const double chip = k->worn ? ob_step(.30, .40, gkd_fbm(gv(p.x * 45, p.y * 45, p.z * 22), 4, sd + 31)) * ob_step(.45, .62, y) : 0; for (int i = 0; i < 3; i++) o->col[i] = k->body[i] * (1 + .5 * (hidden[i] - .3)); ob_tint(o->col, hidden, chip); o->rough = ob_mix(.30, .62, chip); dr -= .00025 * chip; }
        const double ring = si_max(ob_step(.3725, .3730, y) * (1 - ob_step(.3765, .3770, y)), ob_step(.3805, .3810, y) * (1 - ob_step(.3820, .3825, y))); ob_tint(o->col, DARK, .92 * ring);      /* dois filetes pintados */
    }
    /* uso: riscos ao longo, marcas de bola no corpo, sujeira perto do punho */
    const double w = k->worn ? 1 : .35, hit = ob_step(.52, .60, y) * (1 - ob_step(.80, .82, y)), sm = ob_step(.18, .5, gkd_fbm(gv(p.x * 38, p.y * 38, p.z * 26), 3, sd + 41)) * hit, scr = ob_step(.62, .78, gkd_noise(gv(a * 95 + 6 * y, y * 14, 0), sd + 43)) * ob_step(.1, .5, gkd_noise(gv(a * 3, y * 9, 4), sd + 44));
    static const double SOIL[3] = {.10, .062, .035}; if (!k->metal) { ob_tint(o->col, SOIL, w * (.30 * sm + .22 * scr)); o->rough += w * (.20 * sm + .12 * scr); } else { o->rough += w * (.10 * sm + .16 * scr); for (int i = 0; i < 3; i++) o->col[i] *= 1 - .12 * w * (sm + scr); } dr -= w * .00012 * scr + w * .00018 * sm;
    /* fita enrolada: a sobreposicao sobe em espiral, com a trama e a borda gasta */
    if (k->tape && y > G0 && y < G1 + .012 && v < .7) {
        const double pitch = .0185, h = (y + pitch * u) / pitch, f = h - floor(h), edge = ob_step(0, .05, f), on = ob_step(G0, G0 + .001, y) * (1 - ob_step(G1, G1 + .0006, y)), band = ob_step(G1 - .011, G1 - .0105, y) * on; double g[3] = {.034, .033, .034}; if (k->has_grip) memcpy(g, k->grip, sizeof g);
        const double weave = sin(a * 170) * sin(y * 5200), grain = gkd_fbm(gv(p.x * 420, p.y * 420, p.z * 420), 3, sd + 51), rub = ob_step(.05, .5, gkd_fbm(gv(p.x * 60, p.y * 60, p.z * 30), 3, sd + 53)); const double lip = edge * (1 - ob_step(.05, .30, f)), e = .0010 + .0014 * edge * (1 - .8 * f) + .00009 * weave + .00014 * grain + .0004 * band;      /* cada volta comeca alta, por cima da anterior, e desce */
        for (int i = 0; i < 3; i++) { const double x = g[i] * (1 + .18 * weave + .5 * grain) * (.35 + .65 * edge) * (1 - .35 * ob_step(.80, 1, f)) + .035 * rub * (.35 + w * .4) * (.4 + f) + .030 * lip; o->col[i] = ob_mix(o->col[i], x, on); } if (band > 0) for (int i = 0; i < 3; i++) o->col[i] *= 1 - .45 * band;
        o->metal *= 1 - on; o->rough = ob_mix(o->rough, .74 - .14 * rub, on); dr = ob_mix(dr, e, on);
    }
    r = si_max(0, r + (r > .002 ? dr : 0)); o->p[0] = r * c; o->p[1] = r * s; o->p[2] = y;
}
static void ob_make_bat(SiModel *m, const ObLook *k) {
    static const double P[][2] = {{0, 0}, {.012, .0002}, {.0205, .0018}, {.0248, .006}, {.0256, .0105}, {.0243, .0155}, {.0195, .021}, {.0150, .0275}, {.0130, .036}, {.0122, .055}, {.0121, .12}, {.0123, .20}, {.0133, .285}, {.0157, .36}, {.0202, .435}, {.0258, .51}, {.0304, .585}, {.0326, .655}, {.0331, .72}, {.0331, .785}, {.0325, .809}, {.0304, .824}, {.0268, .8335}, {.0222, .8385}, {.0185, .840}, {.0163, .8388}, {.0146, .8355}, {.0118, .8318}, {.0070, .8298}, {0, .8292}};
    ObBat b; b.k = k; ob_line(&b.l, P, (int)(sizeof P / sizeof *P)); ob_grid(m, 400, 1750, 1, ob_bat, &b);
}

/* ---- barril de madeira e tambor de aco: em pe ---- */
typedef struct { const ObLook *k; ObLine l; int drum; } ObCask;
static double ob_hoop(double y, double at, double half) { return ob_step(at - half - .0012, at - half, y) * (1 - ob_step(at + half, at + half + .0012, y)); }
static void ob_cask(double u, double v, void *q, ObPt *o) {
    const ObCask *b = q; const ObLook *k = b->k; double r, y; ob_at(&b->l, v, 0, &r, &y); const double a = 2 * GEO_PI * u, s = v * b->l.len[b->l.n - 1]; const uint64_t sd = k->seed; const int head = s < b->l.len[2] || s > b->l.len[b->l.n - 3]; double dr = 0, dy = 0; const double x = r * cos(a), z = r * sin(a);
    static const double RUST[3] = {.17, .060, .022};
    if (b->drum) {
        double paint[3]; ob_hex(0x23508c, paint); if (k->has_body) memcpy(paint, k->body, sizeof paint); const GV3 p = gv(x, y, z); const double n = gkd_fbm(gv(x * 11, y * 11, z * 11), 5, sd), low = ob_step(.16, 0, y) + ob_step(.80, .90, y) * .6, t = k->worn ? .06 : .24, ru = ob_step(t, t + .05, n + .10 * low + .05 * gkd_noise(gv(x * 90, y * 90, z * 90), sd + 3)), drip = ob_step(.45, .8, gkd_noise(gv(a * 26, y * 1.6, 1), sd + 5)) * (k->worn ? .5 : .22);
        for (int i = 0; i < 3; i++) o->col[i] = paint[i] * (1 + .12 * gkd_noise(gv(x * 5, y * 5, z * 5), sd + 9)); ob_tint(o->col, RUST, si_max(ru, drip * (1 - head))); const double rn = gkd_fbm(gv(p.x * 160, p.y * 160, p.z * 160), 3, sd + 8); for (int i = 0; i < 3; i++) o->col[i] *= 1 + .55 * ru * rn; o->metal = .15 * (1 - ru); o->rough = ob_mix(.38 + .06 * n, .86, ru);
        if (!head) { for (int i = 1; i < 3; i++) { const double d = (y - .88 * i / 3) / .013; dr += .011 * exp(-d * d); } dr += .0006 * ru * rn - .0004 * ru; const double de = gkd_noise(gv(cos(a) * 2.2, y * 4.5, sin(a) * 2.2), sd + 21); dr -= .010 * ob_step(.35, .85, de) * ob_step(.02, .10, y) * (1 - ob_step(.78, .86, y)); }
        else if (y > .5) { const double d1 = hypot(x - .17, z), d2 = hypot(x + .17, z), c1 = 1 - ob_step(.030, .033, d1), c2 = 1 - ob_step(.016, .018, d2); dy = .009 * c1 + .007 * c2; if (c1 + c2 > .3) { ob_hex(0x8d8f90, o->col); o->metal = .9; o->rough = .45; } dy += .003 * (ob_step(.235, .238, r) * (1 - ob_step(.246, .249, r))); }
    } else {
        double lo[3], hi[3]; ob_hex(0xb58a5a, lo); ob_hex(0x5e3a1e, hi); if (k->has_body) { memcpy(lo, k->body, sizeof lo); for (int i = 0; i < 3; i++) hi[i] = .35 * lo[i]; } const int N = 22, across = head; const double w = across ? (x / .0735 + 40) : u * N, id = floor(w), f = w - id, wide = across ? .0735 : 2 * GEO_PI * .27 / N, e = si_min(f, 1 - f) * wide, rnd = gkd_hash((int64_t)id, across * (9 + (y > .5)), 3, sd);
        ob_wood(across ? gv(x - (id - 40) * .0735 + .05 + .02 * rnd, y * .3 + .06, z + rnd) : gv((f - .5) * wide + .05 + .03 * rnd, .07 + (r - .27), y + 3 * rnd), sd + (uint64_t)(int64_t)id * 31, lo, hi, .0055, o);
        for (int i = 0; i < 3; i++) o->col[i] *= 1 + .16 * rnd; o->rough = .72; const double gap = 1 - ob_step(.0006, .0028, e), g2 = .0032 * gap + .0004 * gkd_noise(gv(x * 700, y * 40, z * 700), sd + 61); if (across) dy -= (y > .5 ? 1 : -1) * g2; else dr -= g2 - .0009 * rnd; for (int i = 0; i < 3; i++) o->col[i] *= 1 - .78 * gap;
        const double grime = ob_step(.0, .5, gkd_fbm(gv(x * 7, y * 7, z * 7), 4, sd + 65)) * (k->worn ? .55 : .28); static const double D[3] = {.03, .022, .015}; ob_tint(o->col, D, grime);
        if (!across) { static const double AT[6] = {.028, .150, .285, .615, .750, .872}; double h = 0; int which = 0; for (int i = 0; i < 6; i++) { const double t = ob_hoop(y, AT[i], i == 0 || i == 5 ? .020 : .017); if (t > h) { h = t; which = i; } }
            if (h > 0) { double iron[3]; ob_hex(0x4b4a4a, iron); const double n = gkd_fbm(gv(x * 26, y * 60, z * 26), 5, sd + 71), ru = ob_step(-.05, .22, n) * (k->worn ? .95 : .6), ph = a - which * 1.3 - floor((a - which * 1.3) / (2 * GEO_PI)) * 2 * GEO_PI, rv = hypot(ph * .27 - .03, y - AT[which]), rv2 = hypot(ph * .27 - .055, y - AT[which]), bump = si_max(0, 1 - pow(si_min(rv, rv2) / .0062, 2)); ob_tint(iron, RUST, ru); for (int i = 0; i < 3; i++) iron[i] *= 1 + .5 * gkd_noise(gv(x * 210, y * 210, z * 210), sd + 73);
                ob_tint(o->col, iron, h); o->metal = h * .85 * (1 - ru); o->rough = ob_mix(o->rough, .48 + .35 * ru, h); dr = ob_mix(dr, .0032 + .0028 * sqrt(bump) + .0002 * n, h); } }
    }
    r = si_max(0, r + (head ? 0 : dr)); o->p[0] = r * cos(a); o->p[1] = y + dy; o->p[2] = r * sin(a);
}
static void ob_make_cask(SiModel *m, const ObLook *k, int drum) {
    double B[40][2]; int n = 0; static const double D[][2] = {{0, .018}, {.272, .018}, {.274, .0}, {.286, .0}, {.289, .004}, {.287, .012}, {.286, .020}, {.286, .860}, {.287, .868}, {.289, .876}, {.286, .880}, {.274, .880}, {.272, .862}, {0, .862}};
    ObCask b; b.k = k; b.drum = drum; if (drum) ob_line(&b.l, D, (int)(sizeof D / sizeof *D));
    else { B[n][0] = 0; B[n++][1] = .028; B[n][0] = .218; B[n++][1] = .028; B[n][0] = .222; B[n++][1] = 0; for (int i = 0; i <= 28; i++) { const double y = .9 * i / 28, t = 2 * y / .9 - 1; B[n][0] = .292 - .052 * t * t; B[n++][1] = y; } B[n][0] = .222; B[n++][1] = .9; B[n][0] = .218; B[n++][1] = .872; B[n][0] = 0; B[n++][1] = .872; ob_line(&b.l, (const double (*)[2])B, n); }
    ob_grid(m, 1000, 860, 1, ob_cask, &b);
}

/* ---- caixa de madeira pregada: tabuas por dentro, moldura e travessa por fora ---- */
typedef struct { GV3 o, x, y, z; double h[3], r; int f; uint64_t s; double tone; const ObLook *k; double nail[8][2]; int nn; } ObPlank;      /* z: para fora; comprimento em x */
static void ob_plank(double u, double v, void *q, ObPt *o) {
    const ObPlank *b = q; static const int A[6][3] = {{0, 1, 2}, {1, 2, 0}, {1, 2, 0}, {2, 0, 1}, {2, 0, 1}, {0, 1, 2}}; const int *a = A[b->f]; const double sg = b->f == 2 || b->f == 4 ? -1 : 1; double c[3], in[3], p[3], d = 0; const double e = 2 * v - 1, w = (2 * u - 1) * sg;      /* dv x du para fora */
    c[a[0]] = e * b->h[a[0]]; c[a[1]] = w * b->h[a[1]]; c[a[2]] = sg * b->h[a[2]]; if (b->f == 0) { c[0] = w * b->h[0]; c[1] = -e * b->h[1]; c[2] = b->h[2]; } if (b->f == 5) { c[0] = w * b->h[0]; c[1] = e * b->h[1]; c[2] = -b->h[2]; } for (int i = 0; i < 3; i++) { in[i] = geo_clamp(c[i], -(b->h[i] - b->r), b->h[i] - b->r); p[i] = c[i] - in[i]; d += p[i] * p[i]; } d = sqrt(d); for (int i = 0; i < 3; i++) p[i] = in[i] + (d > 0 ? p[i] / d * b->r : 0);
    double lo[3], hi[3]; ob_hex(0xc79f6b, lo); ob_hex(0x7a5230, hi); if (b->k->has_body) { memcpy(lo, b->k->body, sizeof lo); for (int i = 0; i < 3; i++) hi[i] = .4 * lo[i]; } const double off = (double)(b->s % 97) * .013; ob_wood(gv(p[1] + .035 + .5 * off, p[2] + .05 + .3 * off, p[0] + off), b->s, lo, hi, .0062, o); o->rough = .74;
    const double kx = p[0] - (gkd_hash(1, 2, 3, b->s) * .8) * b->h[0], ky = p[1] - gkd_hash(4, 5, 6, b->s) * .5 * b->h[1], kn = exp(-(kx * kx / .00016 + ky * ky / .00007)); static const double KNOT[3] = {.07, .03, .012}, DIRT[3] = {.035, .026, .018}; if (gkd_hash(7, 8, 9, b->s) > -.1) ob_tint(o->col, KNOT, .85 * kn);
    const double edge = si_min(b->h[0] - fabs(p[0]), b->h[1] - fabs(p[1])), wn = b->k->worn ? 1 : .5; ob_tint(o->col, DIRT, geo_clamp(wn * (.5 * (1 - ob_step(0, .012, edge)) + .5 * ob_step(.05, .5, gkd_fbm(gv(p[0] * 9, p[1] * 9 + off, p[2] * 9), 4, b->s + 5))), 0, 1)); for (int i = 0; i < 3; i++) o->col[i] *= 1 + b->tone;
    double dz = .0005 * gkd_noise(gv(p[0] * 30, p[1] * 900, 0), b->s + 9) - .0011 * ob_step(.62, .8, gkd_noise(gv(p[0] * 9, p[1] * 420, 2), b->s + 12));
    if (b->f == 0) for (int i = 0; i < b->nn; i++) { const double t = hypot(p[0] - b->nail[i][0], p[1] - b->nail[i][1]); if (t < .012) { const double h = 1 - ob_step(.0045, .0052, t); double iron[3] = {.09, .075, .065}; dz += .0011 * h - .0009 * (1 - h) * (1 - ob_step(.0052, .009, t)); ob_tint(o->col, DIRT, .55 * (1 - ob_step(.005, .012, t))); ob_tint(o->col, iron, h); o->metal = .8 * h; o->rough = ob_mix(o->rough, .55, h); } }
    if (b->f == 0 && edge > .003) p[2] += dz; const GV3 g = gv_add(b->o, gv_add(gv_mul(b->x, p[0]), gv_add(gv_mul(b->y, p[1]), gv_mul(b->z, p[2])))); o->p[0] = g.x; o->p[1] = g.y; o->p[2] = g.z;
}
static void ob_board(SiModel *m, const ObLook *k, GV3 o, GV3 x, GV3 z, double L, double W, double T, int nails, uint64_t s) {
    ObPlank b; memset(&b, 0, sizeof b); b.o = o; b.x = x; b.z = z; b.y = gv_cross(z, x); b.h[0] = L / 2; b.h[1] = W / 2; b.h[2] = T / 2; b.r = .0022; b.s = s; b.k = k; b.tone = .20 * gkd_hash((int64_t)s, 1, 2, 77);
    for (int i = 0; i < 4 && nails; i++) { b.nail[b.nn][0] = (i & 1 ? 1 : -1) * (L / 2 - .028) + .003 * gkd_hash(i, 1, 1, s); b.nail[b.nn++][1] = (i & 2 ? 1 : -1) * W * .24 + .003 * gkd_hash(i, 2, 1, s); }
    for (b.f = 0; b.f < 6; b.f++) { const double e = b.f == 5 ? .009 : .0018; const int a = b.f == 0 || b.f == 5 ? 0 : b.f < 3 ? 2 : 0, c = b.f == 0 || b.f == 5 ? 1 : b.f < 3 ? 1 : 2, nu = (int)si_max(4, 2 * b.h[a] / e), nv = (int)si_max(4, 2 * b.h[c] / e); ob_grid(m, nu, nv, 0, ob_plank, &b); }
}
static void ob_make_crate(SiModel *m, const ObLook *k) {
    const double S = .60, t = .014; const GV3 N[6] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}}; uint64_t s = k->seed * 101;
    for (int f = 0; f < 6; f++) {
        const GV3 z = N[f], x = f < 2 ? gv(1, 0, 0) : f < 4 ? gv(0, 0, 1) : gv(1, 0, 0), y = gv_cross(z, x); const double wx = f < 2 || f > 3 ? S : S - 2 * t, wy = f > 3 ? S : S - 2 * t, B = .072; const int n = 5;
#define OB_P(a, b, d) gv_add(gv_mul(x, a), gv_add(gv_mul(y, b), gv_mul(z, d)))
        for (int i = 0; i < n; i++) { const double w = (S - 4 * t) / n; ob_board(m, k, OB_P(0, ((i + .5) / n - .5) * (S - 4 * t), S / 2 - 1.5 * t), x, z, S - 4 * t, w - .0002, t, 0, ++s); }
        for (int i = -1; i < 2; i += 2) { ob_board(m, k, OB_P(0, i * (wy - B) / 2, S / 2 - t / 2), x, z, wx, B, t, 1, ++s); ob_board(m, k, OB_P(i * (wx - B) / 2, 0, S / 2 - t / 2), y, z, wy - 2 * B - .002, B, t, 1, ++s); }
        if (f < 4) { const double a = wx - 2 * B - .004, c = wy - 2 * B - .004, W = .062, an = atan2(c - .055, a - .055); ob_board(m, k, OB_P(0, 0, S / 2 - t / 2 - .001), gv_add(gv_mul(x, cos(an)), gv_mul(y, sin(an))), z, hypot(a, c) - 1.15 * W, W, t, 1, ++s); }
#undef OB_P
    }
}
#include "studio/object/arms.c"
#include "studio/object/gear.c"
/* kind: b taco, c caixa, k barril, d tambor; as letras de AR_KINDS: armas */
static int ob_shape(char kind, const ObLook *k, const char *path) {
    const int held = kind == 'B'; if (held) kind = 'b';      /* B: o taco de pe, com a pegada na origem, como as armas */
    SiModel m; memset(&m, 0, sizeof m); SiMat a = si_mat0("surface"); a.two = 0; a.rough = .6f; si_madd(&m, a); si_oadd(&m, "object"); m.has_c = m.has_n = 1;
    if (kind == 'b') ob_make_bat(&m, k); else if (kind == 'c') ob_make_crate(&m, k); else if (!ar_make(&m, kind, k) && !gr_make(&m, kind, k)) ob_make_cask(&m, k, kind == 'd'); if (held) for (int i = 0; i < m.nv; i++) { SiV p = si_f3(m.V[i].p), n = si_f3(m.V[i].n); si_put3(m.V[i].p, si_v(p.x, p.z - .19, -p.y)); si_put3(m.V[i].n, si_v(n.x, n.z, -n.y)); } const int ok = si_glb_write(&m, "object", NULL, path); si_free(&m); return ok;
}
#endif
