/* ---------- studio/geo/kinds.c: pecas que o modelo pede pelo nome (contrato em studio/api.h) ----------
 * Cada tipo monta a malha no tamanho natural; geo_make ajusta a caixa pedida, confere o teto de triangulos, poe UV, normais,
 * materiais, colisao e massa (volume medido x densidade) e grava. */
typedef struct { const GJ *j; StGot *g; int bad; uint64_t rs; GeoScene *s; double crease, dens; const char *coll; float glow; } Kd;
static double kd_rnd(Kd *k) { k->rs += 0x9E3779B97F4A7C15ull; uint64_t z = k->rs; z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; return (double)((z ^ z >> 31) >> 11) / 9007199254740992.0; }
static double kd_num(Kd *k, const char *key, double def, double lo, double hi) {
    const GJ *v = gj_get(k->j, key); if (!v || v->t == 'z' || k->bad) return def;
    if (v->t != 'n' || v->n < lo || v->n > hi) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "\"%s\" must be a number from %g to %g", key, lo, hi); snprintf(k->g->next, sizeof k->g->next, "set \"%s\": %g", key, def); return def; }
    return v->n;
}
static int kd_int(Kd *k, const char *key, int def, int lo, int hi) { return (int)(kd_num(k, key, def, lo, hi) + .5); }
static int kd_hex(const char *s, float c[4]) {
    if (!s || *s != '#' || strlen(s) != 7) return 0;
    for (int i = 0; i < 3; i++) { int v = 0; for (int d = 1; d < 3; d++) { char x = s[2 * i + d]; int q = x >= '0' && x <= '9' ? x - '0' : (x | 32) >= 'a' && (x | 32) <= 'f' ? (x | 32) - 'a' + 10 : -1; if (q < 0) return 0; v = v * 16 + q; } double f = v / 255.0; c[i] = (float)(f <= .04045 ? f / 12.92 : pow((f + .055) / 1.055, 2.4)); }
    c[3] = 1; return 1;
}
static int kd_color(Kd *k, const GJ *o, const char *key, const char *def, double metal, double rough) {      /* cria o material e devolve o indice */
    const GJ *v = gj_get(o, key); float c[4]; kd_hex(def, c);
    if (v && v->t != 'z' && !k->bad && (v->t != 's' || !kd_hex(v->s, c))) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "\"%s\" must be a colour like \"#rrggbb\"", key); snprintf(k->g->next, sizeof k->g->next, "set \"%s\": \"%s\"", key, def); }
    int id = geo_scene_mat(k->s, key, c, (float)kd_num(k, "metallic", metal, 0, 1), (float)kd_num(k, "roughness", rough, 0, 1)); if (k->glow > 0) for (int i = 0; i < 3; i++) k->s->mat[id].emissive[i] = c[i] * k->glow;
    return id;
}
static GeoMesh *kd_mat(GeoMesh *m, int mat) { if (m) for (int t = 0; t < m->nt; t++) m->mat[t] = mat; return m; }
static GeoMesh *kd_at(GeoMesh *m, double x, double y, double z) { if (m) { GeoXf f = geo_xf_id(); f.m[3] = x; f.m[7] = y; f.m[11] = z; geo_transform(m, f); } return m; }
static GeoMesh *kd_rot(GeoMesh *m, GV3 ax, double deg) { if (m) geo_transform(m, geo_xf_axis(ax, deg * GEO_PI / 180)); return m; }
static void kd_add(GeoMesh *a, GeoMesh *b) { if (b) { geo_append(a, b, NULL); geo_free(b); } }      /* solta b */
static GeoMesh *kd_op(GeoMesh *a, GeoMesh *b, GeoOp op) { GeoMesh *r = a && b ? geo_bool(a, b, op) : NULL; geo_free(a); geo_free(b); return r; }
static GeoMesh *kd_fuse(GeoMesh *a) { GeoMesh *r = geo_union_self(a); geo_free(a); return r; }
static GeoMesh *kd_ext(const GV2 *p, int n, double depth, double bevel) { GeoLoop l = {n, p}; GeoExtrude o; memset(&o, 0, sizeof o); o.depth = depth; o.bevel = bevel; return geo_extrude(&l, 1, &o); }

static double kd_hash(int64_t x, int64_t y, int64_t z, uint64_t s) { return (double)(geo_mix((uint64_t)x * 73856093u ^ geo_mix((uint64_t)y * 19349663u ^ geo_mix((uint64_t)z * 83492791u ^ s))) >> 12) / 4503599627370496.0 * 2 - 1; }
static double kd_noise(GV3 p, uint64_t s) {         /* ruido de valor, de -1 a 1 */
    int64_t i[3] = {(int64_t)floor(p.x), (int64_t)floor(p.y), (int64_t)floor(p.z)}; double f[3] = {p.x - (double)i[0], p.y - (double)i[1], p.z - (double)i[2]}, r = 0; for (int k = 0; k < 3; k++) f[k] = f[k] * f[k] * f[k] * (f[k] * (f[k] * 6 - 15) + 10);
    for (int c = 0; c < 8; c++) r += (c & 1 ? f[0] : 1 - f[0]) * (c & 2 ? f[1] : 1 - f[1]) * (c & 4 ? f[2] : 1 - f[2]) * kd_hash(i[0] + (c & 1), i[1] + (c >> 1 & 1), i[2] + (c >> 2), s);
    return r;
}
static double kd_fbm(GV3 p, int oct, uint64_t s) { double r = 0, a = .5; for (int i = 0; i < oct; i++) { r += a * kd_noise(p, s + (uint64_t)i); p = gv_mul(p, 2.03); a *= .5; } return r; }

static GeoMesh *mk_crystal(Kd *k) {
    int sides = kd_int(k, "sides", 6, 3, 16), n = kd_int(k, "count", 1, 1, 12); k->glow = (float)kd_num(k, "glow", .25, 0, 1); int mt = kd_color(k, k->j, "color", "#66ccff", 0, .15); if (k->bad) return NULL;
    k->crease = 1; k->dens = 2650; k->coll = "hull"; GeoMesh *m = geo_new();
    for (int i = 0; i < n; i++) {
        double h = i ? .45 + .35 * kd_rnd(k) : 1, r = .22 * (i ? .6 : 1), tip = h * (.68 + .1 * kd_rnd(k)); GV2 p[4] = {{0, 0}, {r * .8, 0}, {r, tip}, {0, h}}; GeoMesh *c = geo_lathe(p, 4, sides, 0);
        if (i) { double a = 360.0 * i / (n - 1) + 20 * kd_rnd(k); kd_rot(c, gv(1, 0, 0), 18 + 17 * kd_rnd(k)); kd_at(c, 0, 0, .12); kd_rot(c, gv(0, 1, 0), a); }
        kd_add(m, c);
    }
    if (n > 1) { m = kd_fuse(m); GeoMesh *b = geo_box(4, 1, 4, 1); m = kd_op(m, kd_at(b, 0, -1, 0), GEO_DIFF); }      /* corta o que passou do chao */
    return kd_mat(m, mt);
}
static GeoMesh *mk_rock(Kd *k) {
    double rough = kd_num(k, "rough", .5, 0, 1); int lv = kd_int(k, "detail", 3, 1, 6), cuts = kd_int(k, "cuts", 6, 0, 24), mt = kd_color(k, k->j, "color", "#80796f", 0, .95); if (k->bad) return NULL;
    k->crease = 30; k->dens = 2600; k->coll = "hull"; GeoMesh *m = geo_icosphere(.5, lv); uint64_t s = k->rs; GV3 pl[24]; double pd[24]; for (int i = 0; i < cuts; i++) { pl[i] = gv_norm(gv(kd_rnd(k) - .5, kd_rnd(k) - .5, kd_rnd(k) - .5)); pd[i] = .34 + .1 * kd_rnd(k); }
    for (int v = 0; v < m->nv; v++) { GV3 d = gv_norm(m->p[v]); double r = .5 * (1 + rough * .7 * kd_fbm(gv_mul(d, 1.7), 4, s)); for (int i = 0; i < cuts; i++) { double q = gv_dot(d, pl[i]); if (q > 1e-6) r = fmin(r, pd[i] / q); } m->p[v] = gv(d.x * r, d.y * r * .75, d.z * r); }      /* raio positivo por direcao: nunca se cruza */
    return kd_mat(m, mt);
}
static GeoMesh *mk_crate(Kd *k) {
    int a = kd_color(k, k->j, "color", "#a9793f", 0, .85), b = kd_color(k, k->j, "trim", "#6d4a22", 0, .8); double f = kd_num(k, "frame", .1, .03, .3); if (k->bad) return NULL;
    k->dens = 120; k->coll = "box"; GeoMesh *in = kd_mat(kd_at(geo_box(1 - f * .8, 1 - f * .8, 1 - f * .8, 1), 0, f * .4, 0), a), *m = kd_mat(geo_box(1, 1, 1, 1), b); double w = 1 - 2 * f;
    m = kd_op(m, kd_mat(kd_at(geo_box(w, w, 2, 1), 0, f, 0), b), GEO_DIFF); m = kd_op(m, kd_mat(kd_at(geo_box(2, w, w, 1), 0, f, 0), b), GEO_DIFF); m = kd_op(m, kd_mat(kd_at(geo_box(w, 2, w, 1), 0, -.5, 0), b), GEO_DIFF);
    return kd_op(m, in, GEO_UNION);
}
static GeoMesh *mk_barrel(Kd *k) {
    int seg = kd_int(k, "sides", 24, 8, 96), hoops = kd_int(k, "hoops", 4, 0, 8), a = kd_color(k, k->j, "color", "#8c5a2b", 0, .8), b = kd_color(k, k->j, "trim", "#5b5f66", .9, .45); if (k->bad) return NULL;
    k->dens = 250; k->coll = "capsule"; GV2 p[24]; int n = 0; p[n].x = 0; p[n++].y = .04; p[n].x = .25; p[n++].y = .04; p[n].x = .27; p[n++].y = 0;
#define BR(y) (.31 + .09 * sin(GEO_PI * (y)))
    for (int i = 0; i <= 10; i++) { double y = i / 10.0; p[n].x = BR(y); p[n++].y = y; } p[n].x = .27; p[n++].y = 1; p[n].x = .25; p[n++].y = .96; p[n].x = 0; p[n++].y = .96;
    GeoMesh *m = kd_mat(geo_lathe(p, n, seg, 0), a);
    for (int i = 0; i < hoops; i++) { double y = hoops == 1 ? .5 : .1 + .8 * i / (hoops - 1), lo = y - .025, hi = y + .025; GV2 q[5] = {{BR(lo) - .03, lo}, {BR(lo) + .012, lo}, {BR(hi) + .012, hi}, {BR(hi) - .03, hi}, {BR(lo) - .03, lo}}; m = kd_op(m, kd_mat(geo_lathe(q, 5, seg, 0), b), GEO_UNION); }
#undef BR
    return m;
}
static GeoMesh *mk_pillar(Kd *k) {
    int fl = kd_int(k, "flutes", 16, 0, 32), mt = kd_color(k, k->j, "color", "#cfc8b8", 0, .7); if (k->bad) return NULL;
    k->dens = 2500; k->coll = "box"; k->crease = 30; GeoMesh *m = geo_round_box(.8, .15, .8, .01, 1), *s;
    if (fl >= 3) { GV2 *p = GEO_NEW(GV2, fl * 6); for (int i = 0; i < fl * 6; i++) { double a = 2 * GEO_PI * i / (fl * 6), q = i % 6 / 5.0, r = .28 - (i % 6 && i % 6 < 5 ? .6 * GEO_PI * .28 / fl * sin(GEO_PI * q) : 0); p[i].x = r * cos(a); p[i].y = r * sin(a); } GeoLoop l = {fl * 6, p}; GeoExtrude o; memset(&o, 0, sizeof o); o.depth = 2.3; o.scale = .86; o.steps = 1; s = geo_extrude(&l, 1, &o); free(p); if (s) kd_rot(s, gv(1, 0, 0), -90); } else s = geo_cone(.28, .24, 2.3, 32);
    kd_add(m, kd_at(s, 0, .35, 0)); GV2 b[7] = {{0, .1}, {.36, .1}, {.38, .2}, {.34, .27}, {.31, .3}, {.31, .4}, {0, .4}}, c[7] = {{0, 2.6}, {.25, 2.6}, {.26, 2.7}, {.34, 2.8}, {.36, 2.86}, {.36, 2.9}, {0, 2.9}}; kd_add(m, geo_lathe(b, 7, 32, 0)); kd_add(m, geo_lathe(c, 7, 32, 0)); kd_add(m, kd_at(geo_round_box(.78, .15, .78, .01, 1), 0, 2.85, 0));
    return kd_mat(kd_fuse(m), mt);
}
static GeoMesh *mk_tower(Kd *k) {
    int seg = kd_int(k, "sides", 24, 4, 64), fl = kd_int(k, "floors", 3, 1, 12), mer = kd_int(k, "merlons", 8, 0, 24), win = kd_int(k, "windows", 3, 0, 8), mt = kd_color(k, k->j, "color", "#8d8a84", 0, .9), rf = -1; const GJ *r = gj_get(k->j, "roof"); if (r && r->t != 'z') rf = kd_color(k, k->j, "roof", "#7a3b2e", 0, .8); if (k->bad) return NULL;
    k->dens = 1800; k->coll = "box"; k->crease = 30; double H = 3.0 * fl, R = 2; GeoMesh *m = geo_new(); GV2 p[8] = {{0, 0}, {R * 1.12, 0}, {R, .8}, {R, H - .3}, {R * 1.15, H}, {R * 1.15, H + .4}, {0, H + .4}}; kd_add(m, geo_lathe(p, 7, seg, 0));
    GeoMesh *in = geo_new(); for (int f = 0; f < fl; f++) kd_add(in, kd_at(geo_cylinder(R - .5, 2.6, seg), 0, .2 + 3.0 * f, 0));      /* um comodo por andar, laje entre eles */
    m = kd_op(m, in, GEO_DIFF); if (rf < 0) { m = kd_op(m, kd_at(geo_cylinder(R * 1.15 - .4, 2, seg), 0, H + .1, 0), GEO_DIFF); GeoMesh *t = geo_tube(R * 1.15, R * 1.15 - .4, .6, seg), *g = geo_new(); for (int i = 0; i < mer; i++) kd_add(g, kd_rot(kd_at(geo_box(GEO_PI * R * 1.15 / mer, 1, R * 2, 1), 0, 0, R), gv(0, 1, 0), 360.0 * i / mer)); if (mer && t) { t = kd_op(t, kd_fuse(g), GEO_INTER); m = kd_op(m, kd_at(t, 0, H + .4, 0), GEO_UNION); } else { geo_free(t); geo_free(g); } }
    GV2 d[20]; int n = 0; d[n].x = -.5; d[n++].y = 0; d[n].x = .5; d[n++].y = 0; for (int i = 0; i <= 10; i++) { double a = GEO_PI * i / 10; d[n].x = .5 * cos(a); d[n++].y = 1.5 + .5 * sin(a); }
    m = kd_op(m, kd_at(kd_ext(d, n, 2, 0), 0, .2, R - 1), GEO_DIFF);
    for (int f = 1; f < fl; f++) for (int i = 0; i < win; i++) m = kd_op(m, kd_rot(kd_at(geo_box(.35, .9, 2, 1), 0, 3.0 * f + 1.1, R), gv(0, 1, 0), 360.0 * i / win + 25 * f), GEO_DIFF);
    m = kd_mat(m, mt); if (rf >= 0) m = kd_op(m, kd_mat(kd_at(geo_cone(R * 1.4, 0, R * 1.8, seg), 0, H + .39, 0), rf), GEO_UNION);
    return m;
}
static GeoMesh *mk_wall(Kd *k) {
    double L = kd_num(k, "length", 4, .5, 100), H = kd_num(k, "height", 2.8, .3, 50), D = kd_num(k, "thick", .2, .03, 5); int dr = kd_int(k, "doors", 0, 0, 20), wn = kd_int(k, "windows", 1, 0, 40), mt = kd_color(k, k->j, "color", "#d8d2c4", 0, .9); if (k->bad) return NULL;
    int n = dr + wn; double cell = n ? L / n : L; if (n && cell < 1.2) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "%d openings do not fit in \"length\": %g (each needs 1.2 m)", n, L); snprintf(k->g->next, sizeof k->g->next, "set \"length\": %g", ceil(n * 1.2)); return NULL; }
    if (n && H < 2.4) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "openings need \"height\" of 2.4 or more"); snprintf(k->g->next, sizeof k->g->next, "set \"height\": 2.4"); return NULL; }
    k->dens = 1600; k->coll = "box"; GeoMesh *m = geo_box(L, H, D, 1); for (int i = 0; i < n && m; i++) { int door = (long)(i + 1) * dr / n > (long)i * dr / n; double x = -L / 2 + (i + .5) * cell; m = kd_op(m, kd_at(door ? geo_box(.9, 4.2, 2 * D, 1) : geo_box(.9, 1.1, 2 * D, 1), x, door ? -2.1 : 1, 0), GEO_DIFF); }
    return kd_mat(m, mt);
}
static GeoMesh *mk_arch(Kd *k) {
    double w = kd_num(k, "open", .6, .2, .85); int mt = kd_color(k, k->j, "color", "#b7ad99", 0, .85); if (k->bad) return NULL;
    k->dens = 2400; k->coll = "box"; GV2 p[40]; int n = 0; double r = w, W = 1, H = 2.4, sp = H - W - .15 + (W - r) * .3; p[n].x = r; p[n++].y = 0; p[n].x = W; p[n++].y = 0; p[n].x = W; p[n++].y = H; p[n].x = -W; p[n++].y = H; p[n].x = -W; p[n++].y = 0; p[n].x = -r; p[n++].y = 0;
    for (int i = 0; i <= 24; i++) { double a = GEO_PI * (1 - i / 24.0); p[n].x = r * cos(a); p[n++].y = sp + r * sin(a); } k->crease = 30;
    return kd_mat(kd_at(kd_ext(p, n, .5, .03), 0, 0, -.25), mt);
}
static GeoMesh *mk_stairs(Kd *k) { int n = kd_int(k, "steps", 8, 1, 200), mt = kd_color(k, k->j, "color", "#a8a39a", 0, .9); if (k->bad) return NULL; k->dens = 2400; k->coll = "box"; return kd_mat(geo_stairs(1.2, .18 * n, .28 * n, n), mt); }
static GeoMesh *mk_coin(Kd *k) {
    int s = kd_int(k, "sides", 40, 6, 128), mt = kd_color(k, k->j, "color", "#ffc83d", 1, .25); if (k->bad) return NULL;
    k->dens = 8900; k->coll = "box"; k->crease = 30; GV2 p[12] = {{0, -.025}, {.36, -.025}, {.38, -.045}, {.47, -.045}, {.5, -.02}, {.5, .02}, {.47, .045}, {.38, .045}, {.36, .025}, {0, .025}}; GeoMesh *m = geo_lathe(p, 10, s, 0);
    GV2 q[10]; for (int i = 0; i < 10; i++) { double r = i & 1 ? .1 : .24, a = GEO_PI / 2 + GEO_PI * i / 5; q[i].x = r * cos(a); q[i].y = r * sin(a); } m = kd_rot(m, gv(1, 0, 0), 90); return kd_mat(kd_op(m, kd_at(kd_ext(q, 10, .08, .01), 0, 0, -.04), GEO_UNION), mt);
}
static GeoMesh *mk_key(Kd *k) {
    int n = kd_int(k, "teeth", 3, 1, 8), mt = kd_color(k, k->j, "color", "#e0b040", 1, .3); if (k->bad) return NULL;
    k->dens = 8500; k->coll = "box"; GeoMesh *m = geo_new(); kd_add(m, kd_at(kd_rot(geo_torus(.16, .045, 28, 10), gv(1, 0, 0), 90), 0, .84, 0)); kd_add(m, geo_cylinder(.04, .66, 14)); kd_add(m, kd_at(geo_cylinder(.06, .05, 14), 0, .58, 0));
    for (int i = 0; i < n; i++) kd_add(m, kd_at(geo_box(.1 + .08 * kd_rnd(k), .24 / n * .6, .05, 1), .08, .03 + .3 * i / n, 0));
    return kd_mat(kd_fuse(m), mt);
}
static GeoMesh *mk_gear(Kd *k) {
    int n = kd_int(k, "teeth", 16, 4, 120); double hole = kd_num(k, "hole", .25, 0, .7); int mt = kd_color(k, k->j, "color", "#8a8f98", 1, .35); if (k->bad) return NULL;
    k->dens = 7800; k->coll = "box"; k->crease = 25; GV2 *p = GEO_NEW(GV2, 4 * n), c[32]; static const double A[4] = {0, .14, .38, .52}; double add = fmin(.25, 2.2 / n); for (int i = 0; i < 4 * n; i++) { double a = 2 * GEO_PI * (i / 4 + A[i % 4]) / n, r = .5 * (i % 4 == 1 || i % 4 == 2 ? 1 : 1 - add); p[i].x = r * cos(a); p[i].y = r * sin(a); }
    for (int i = 0; i < 32; i++) { c[i].x = .5 * hole * cos(GEO_PI * i / 16); c[i].y = .5 * hole * sin(GEO_PI * i / 16); } GeoLoop l[2] = {{4 * n, p}, {32, c}}; GeoExtrude o; memset(&o, 0, sizeof o); o.depth = .16; GeoMesh *m = geo_extrude(l, hole > .01 ? 2 : 1, &o); free(p); return kd_mat(kd_at(m, 0, 0, -.08), mt);
}
static GeoMesh *mk_vase(Kd *k) {
    int s = kd_int(k, "sides", 40, 6, 128); double neck = kd_num(k, "neck", .5, .2, 1), belly = kd_num(k, "belly", .6, .2, 1); int mt = kd_color(k, k->j, "color", "#b5533c", 0, .5); if (k->bad) return NULL;
    k->dens = 1900; k->coll = "capsule"; GV2 p[64]; int n = 0; p[n].x = 0; p[n++].y = 0; double rb = .14, rm = .18 + .22 * belly, rn = .06 + .14 * neck, w = .025;
#define VR(t) ((t) < .45 ? rb + (rm - rb) * sin(GEO_PI / 2 * (t) / .45) : (t) < .85 ? rm + (rn - rm) * (.5 - .5 * cos(GEO_PI * ((t) - .45) / .4)) : rn + .07 * ((t) - .85) / .15 * ((t) - .85) / .15)
    for (int i = 0; i <= 24; i++) { double t = i / 24.0; p[n].x = VR(t); p[n++].y = t; } for (int i = 24; i >= 1; i--) { double t = i / 24.0; p[n].x = VR(t) - w; p[n++].y = t; } p[n].x = 0; p[n++].y = 1 / 24.0;
#undef VR
    return kd_mat(geo_lathe(p, n, s, 0), mt);
}
static GeoMesh *mk_chest(Kd *k) {
    int a = kd_color(k, k->j, "color", "#7d4f24", 0, .8), b = kd_color(k, k->j, "trim", "#c9a13b", 1, .35); if (k->bad) return NULL;
    k->dens = 300; k->coll = "box"; k->crease = 30; GV2 p[24]; int n = 0; p[n].x = .3; p[n++].y = .39; for (int i = 0; i <= 12; i++) { double q = GEO_PI * i / 12; p[n].x = .3 * cos(q); p[n++].y = .42 + .22 * sin(q); } p[n].x = -.3; p[n++].y = .39;
#define LID(x) kd_at(kd_rot(kd_ext(p, n, x, 0), gv(0, 1, 0), 90), -(x) / 2.0, 0, 0)
    GeoMesh *m = kd_mat(kd_op(geo_box(1, .4, .6, 1), LID(1), GEO_UNION), a); GeoXf g = geo_xf_trs(gv(0, -.01, 0), NULL, gv(1, 1.04, 1.06));
    for (int i = 0; i < 3; i++) { GeoMesh *q = kd_op(geo_box(.08, .4, .6, 1), LID(.08), GEO_UNION); if (q) { geo_transform(q, g); GeoMesh *fl = geo_box(9, 1, 9, 1); q = kd_op(q, kd_at(fl, 0, -1, 0), GEO_DIFF); } m = kd_op(m, kd_mat(kd_at(q, -.4 + .4 * i, 0, 0), b), GEO_UNION); }
#undef LID
    return kd_op(m, kd_mat(kd_at(geo_round_box(.14, .16, .06, .015, 2), 0, .32, .315), b), GEO_UNION);
}
static GeoMesh *mk_terrain(Kd *k) {
    int c = kd_int(k, "cells", 48, 2, 512), oc = kd_int(k, "octaves", 5, 1, 9); double h = kd_num(k, "height", 3, 0, 500), sc = kd_num(k, "hills", 3, .5, 40), W = 20; int mt = kd_color(k, k->j, "color", "#5d7a3a", 0, 1); if (k->bad) return NULL;
    const GJ *z = gj_get(k->j, "size"); double q[3]; if (gj_floats(z, q, 3) == 3 && q[0] > 0) W = q[0];
    k->dens = 1500; k->coll = "box"; k->crease = 80; float *v = GEO_NEW(float, (c + 1) * (c + 1)); for (int j = 0; j <= c; j++) for (int i = 0; i <= c; i++) v[j * (c + 1) + i] = (float)(.5 + h * (.5 + .5 * geo_clamp(2 * kd_fbm(gv(sc * i / c, 7.3, sc * j / c), oc, k->rs), -1, 1)));
    GeoMesh *m = geo_heightfield(v, c + 1, c + 1, W, W, 0); free(v); return kd_mat(m, mt);
}
/* pecas somadas, cortadas ou mantidas em ordem */
static GeoMesh *mk_solid(Kd *k) {
    const GJ *ps = gj_get(k->j, "parts"); if (!ps || ps->t != 'o' || !ps->c) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "\"parts\" must be an object with at least one part"); snprintf(k->g->next, sizeof k->g->next, "set \"parts\": {\"body\":{\"shape\":\"box\",\"size\":[1,1,1]},\"hole\":{\"shape\":\"cylinder\",\"size\":[0.4,2,0.4],\"at\":[0,-0.5,0],\"op\":\"cut\"}}"); return NULL; }
    int def = kd_color(k, k->j, "color", "#9a9a9a", 0, .7); GeoMesh *m = NULL; k->dens = 1000; k->coll = "hull"; if (ps->cnt > 64) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "\"parts\" has %d parts, the limit is 64", ps->cnt); snprintf(k->g->next, sizeof k->g->next, "split it into two things"); return NULL; }
    for (const GJ *p = ps->c; p && !k->bad; p = p->next) {
        const GJ *sh = gj_get(p, "shape"), *op = gj_get(p, "op"), *cl = gj_get(p, "color"); const char *S = sh && sh->s ? sh->s : "box", *O = op && op->s ? op->s : "add"; double z[3] = {1, 1, 1}, at[3] = {0, 0, 0}, tr[3] = {0, 0, 0}; const GJ *f[3] = {gj_get(p, "size"), gj_get(p, "at"), gj_get(p, "turn")}; double *d[3] = {z, at, tr}; static const char *N[3] = {"size", "at", "turn"};
        for (int i = 0; i < 3; i++) if (f[i] && gj_floats(f[i], d[i], 3) != 3) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "part \"%.40s\": \"%s\" must be three numbers", p->k, N[i]); snprintf(k->g->next, sizeof k->g->next, "set it to %s", i ? "[0,0,0]" : "[1,1,1]"); }
        for (int i = 0; i < 3 && !k->bad; i++) if (!(z[i] >= .001 && z[i] <= 1000)) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "part \"%.40s\": each \"size\" must be from 0.001 to 1000", p->k); snprintf(k->g->next, sizeof k->g->next, "set it to [1,1,1]"); }
        if (k->bad) break;
        GeoMesh *q = !strcmp(S, "box") ? geo_box(1, 1, 1, 1) : !strcmp(S, "cylinder") ? geo_cylinder(.5, 1, 32) : !strcmp(S, "cone") ? geo_cone(.5, 0, 1, 32) : !strcmp(S, "sphere") ? kd_at(geo_sphere(.5, 32, 16), 0, .5, 0) : !strcmp(S, "capsule") ? geo_capsule(fmin(z[0], z[2]) / 2, z[1], 24) : !strcmp(S, "torus") ? kd_at(geo_torus(.375, .125, 32, 14), 0, .125, 0) : !strcmp(S, "tube") ? geo_tube(.5, .4, 1, 32) : !strcmp(S, "wedge") ? geo_wedge(1, 1, 1) : !strcmp(S, "stairs") ? geo_stairs(1, 1, 1, 8) : !strcmp(S, "round") ? geo_round_box(z[0], z[1], z[2], fmin(z[0], fmin(z[1], z[2])) * .15, 3) : NULL;
        if (!q) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "part \"%.40s\": unknown \"shape\" \"%.30s\"", p->k, S); snprintf(k->g->next, sizeof k->g->next, "use box, round, cylinder, cone, sphere, capsule, torus, tube, wedge or stairs"); break; }
        GV3 lo, hi; geo_bounds(q, &lo, &hi); geo_transform(q, geo_xf_trs(gv(0, 0, 0), NULL, gv(z[0] / (hi.x - lo.x), z[1] / (hi.y - lo.y), z[2] / (hi.z - lo.z)))); kd_rot(q, gv(1, 0, 0), tr[0]); kd_rot(q, gv(0, 1, 0), tr[1]); kd_rot(q, gv(0, 0, 1), tr[2]); kd_at(q, at[0], at[1], at[2]); kd_mat(q, cl ? kd_color(k, p, "color", "#9a9a9a", 0, .7) : def);
        int o = !strcmp(O, "add") ? GEO_UNION : !strcmp(O, "cut") ? GEO_DIFF : !strcmp(O, "keep") ? GEO_INTER : -1; if (o < 0 || (!m && o != GEO_UNION)) { geo_free(q); k->bad = 1; snprintf(k->g->error, sizeof k->g->error, o < 0 ? "part \"%.40s\": \"op\" must be add, cut or keep" : "part \"%.40s\" comes first, so its \"op\" must be add", p->k); snprintf(k->g->next, sizeof k->g->next, "set \"op\": \"add\""); break; }
        m = m ? kd_op(m, q, (GeoOp)o) : q; if (!m) break;
        if (!m->nt) { k->bad = 1; snprintf(k->g->error, sizeof k->g->error, "nothing is left after part \"%.40s\"", p->k); snprintf(k->g->next, sizeof k->g->next, "make that part smaller or change its \"at\""); }
    }
    return m;
}
typedef struct { const char *kind; GeoMesh *(*make)(Kd *); } KdKind;
#define KD_KINDS "crystal|rock|crate|barrel|pillar|tower|wall|arch|stairs|coin|key|gear|vase|chest|terrain|solid"
static const KdKind KD[] = {{"crystal", mk_crystal}, {"rock", mk_rock}, {"crate", mk_crate}, {"barrel", mk_barrel}, {"pillar", mk_pillar}, {"tower", mk_tower}, {"wall", mk_wall}, {"arch", mk_arch}, {"stairs", mk_stairs}, {"coin", mk_coin}, {"key", mk_key}, {"gear", mk_gear}, {"vase", mk_vase}, {"chest", mk_chest}, {"terrain", mk_terrain}, {"solid", mk_solid}, {NULL, NULL}};
static __attribute__((unused)) int geo_make(const StAsk *ask, StGot *got) {
    const KdKind *d = KD; while (d->kind && strcmp(d->kind, ask->kind ? ask->kind : "")) d++;
    memset(got, 0, sizeof *got); if (!d->kind) { snprintf(got->error, sizeof got->error, "unknown \"kind\" \"%.60s\"", ask->kind ? ask->kind : ""); snprintf(got->next, sizeof got->next, "use one of %s", KD_KINDS); return 0; }
    const char *sp = ask->spec && *ask->spec ? ask->spec : "{}"; GJ *j = gj_parse(sp, strlen(sp)); if (!j || j->t != 'o') { gj_free(j); snprintf(got->error, sizeof got->error, "the description of the part is not a JSON object"); snprintf(got->next, sizeof got->next, "send {\"kind\":\"%s\"}", d->kind); return 0; }
    Kd k; memset(&k, 0, sizeof k); k.j = j; k.g = got; k.rs = geo_mix(ask->seed + 0x51ED270B); k.s = geo_scene(); k.crease = 40; k.dens = 1000; k.coll = "box"; geo_fail("no detail"); GeoMesh *m = d->make(&k); long cap = ask->max_tris > 0 ? ask->max_tris : ST_TRIS_PART; int ok = 0;
    if (k.bad) goto out;
    if (!m || !m->nt) { snprintf(got->error, sizeof got->error, "the %s could not be built: %.200s", d->kind, geo_err()); snprintf(got->next, sizeof got->next, "remove the last key you changed, or send {\"kind\":\"%s\"}", d->kind); goto out; }
    {   GV3 lo, hi; geo_bounds(m, &lo, &hi); double e[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}, s[3] = {0, 0, 0}, prod = 1; int n = 0, nt0 = m->nt;
        for (int i = 0; i < 3; i++) if (ask->size[i] > 0) { s[i] = ask->size[i] / e[i]; prod *= s[i]; n++; }
        for (int i = 0; i < 3; i++) if (s[i] == 0) s[i] = n ? pow(prod, 1.0 / n) : 1;      /* eixo livre acompanha os pedidos */
        GeoXf x = {{s[0], 0, 0, -(lo.x + hi.x) / 2 * s[0], 0, s[1], 0, -lo.y * s[1], 0, 0, s[2], -(lo.z + hi.z) / 2 * s[2]}}; geo_transform(m, x);
        if (m->nt > cap) {
            GeoMesh *full = m; int fit = 0; geo_drop(full, GEO_UV); m = NULL;
            for (double f = 1; f > .5 && !fit; f -= .1) {      /* se a simplificacao se cruzar, a uniao exata resolve; o que ela acrescenta sai do alvo seguinte */
                geo_free(m); m = geo_copy(full); GeoSimplify o = {(int)(cap * f), 0, 0}; if (!geo_simplify(m, &o, NULL) && m->nt > cap) break;
                if (geo_self_hits(m, NULL, 0)) { GeoMesh *u = geo_union_self(m); if (!u) continue; geo_free(m); m = u; }
                fit = m->nt <= cap;
            }
            geo_free(full); if (!fit) { snprintf(got->error, sizeof got->error, "the %s needs at least %d triangles and the limit is %ld", d->kind, m->nt, cap); snprintf(got->next, sizeof got->next, "allow %d triangles, or ask for fewer sides, parts or openings", m->nt); goto out; } }
        geo_drop(m, GEO_UV); geo_uv_box(m, 1); geo_normals(m, k.crease); GeoCheck c = geo_check(m, 0); double mass = fabs(c.volume) * k.dens; char ex[240], nm[16]; geo_bounds(m, &lo, &hi);
        int nd = geo_scene_node(k.s, ask->id && *ask->id ? ask->id : d->kind, -1, geo_scene_mesh(k.s, m, ask->id && *ask->id ? ask->id : d->kind)); snprintf(ex, sizeof ex, "{\"collision\":{\"shape\":\"%s\",\"size\":[%.6g,%.6g,%.6g],\"mass\":%.6g}}", k.coll, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, mass); k.s->node[nd].extras = geo_dup(ex);
        int nt = m->nt; ok = geo_glb_save(k.s, ask->out); m = NULL; if (!ok) { snprintf(got->error, sizeof got->error, "%.250s", geo_err()); snprintf(got->next, sizeof got->next, "check that the folder of the part exists and can be written"); goto out; }
        snprintf(nm, sizeof nm, nt < nt0 ? " (from %d)" : "", nt0); snprintf(got->note, sizeof got->note, "%s %.3g x %.3g x %.3g m, %d triangles%s, %.3g kg%s", d->kind, hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, nt, nm, mass, c.closed ? "" : ", open surface");
    }
out:
    geo_free(m); geo_scene_free(k.s); gj_free(j); return ok;
}
#define ST_MAKER_GEO geo_make, KD_KINDS, "props, terrain and buildings; solid joins and cuts simple shapes", "{\"kind\":\"crystal\",\"sides\":6,\"count\":5}"
