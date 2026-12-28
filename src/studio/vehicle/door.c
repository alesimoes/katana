/* ---------- studio/vehicle/door.c: por dentro da porta: forro com apoio, puxador, teclas, alto-falante; batente, borracha, soleira e colunas ---------- */
typedef struct { const VhModel *m; const VhCab *b; const HsPoly *g; int d; double y0, y1, ya, yp; } VhCard;      /* y0, y1: de baixo a linha do vidro; ya: topo do apoio de braco; yp: topo do porta-objetos */
static void vh_span(const HsPoly *g, double y, double *lo, double *hi) { *lo = 1e9; *hi = -1e9; for (int i = 0, j = g->n - 1; i < g->n; j = i++) { const GV2 a = g->p[j], b = g->p[i]; if ((a.y > y) == (b.y > y)) continue; const double z = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y); *lo = fmin(*lo, z); *hi = fmax(*hi, z); } }
static void vh_door_span(const VhCard *k, double y, double *lo, double *hi) {      /* a porta naquela altura, sem o arco da roda */
    vh_span(k->g, fmin(y, k->y1 - .012), lo, hi); double a, b; vh_span(&k->m->arch[1], y, &a, &b); if (b > *lo && a < *lo + .1 && b < *hi) *lo = b + .02;
}
static double vh_card_x(const VhCard *k, double z, double y, double lo, double hi) {
    const VhCar *c = &k->m->c; const double s = (z - lo) / (hi - lo), ed = fmin(z - lo, hi - z), e = hs_step(-.002, .028, ed) * hs_step(k->y0 - .002, k->y0 + .028, y), top = k->y1 - .012; const double sk = vh_basex((void *)c, z, fmin(y, top - .05)); double t = .076;
    if (y < k->yp) t += .032 * hs_step(k->y0, k->y0 + .05, y) * hs_step(.02, .10, s) * hs_step(k->d ? .97 : .66, k->d ? .90 : .60, s);
    if (y <= k->ya) t += .050 * hs_step(k->ya - .125, k->ya - .018, y) * hs_step(.04, .15, s) * hs_step(.88, .74, s); t += .010 * hs_step(top - .125, top - .100, y);
    double x = sk - hs_mix(.037, t, e); if (y > top - .03) { const double gx = vh_basex((void *)c, z, k->y1 + .03) - .016; x = hs_mix(x, fmax(x, gx), pow(geo_clamp((y - top + .03) / .042, 0, 1), 3)); } return x;
}
static GV3 vh_card_p(const VhCard *k, double s, double y, double out, GV3 *n) {      /* ponto do forro na fracao s (0 atras, 1 na frente), afastado para dentro do carro */
    double lo, hi; vh_door_span(k, y, &lo, &hi); lo += .022; hi -= .022; const double z = hs_mix(lo, hi, s), e = .006, x = vh_card_x(k, z, y, lo, hi); const GV3 N = gv_norm(gv(-1, (vh_card_x(k, z, y + e, lo, hi) - vh_card_x(k, z, y - e, lo, hi)) / (2 * e), (vh_card_x(k, z + e, y, lo, hi) - vh_card_x(k, z - e, y, lo, hi)) / (2 * e))); if (n) *n = N; return gv_mad(gv(x, y, z), N, out);
}
static void vh_card(HsSurf *o, const VhCard *k, double detail) {
    const int fine = detail > .4, nz = fine ? 26 : 8; const double top = k->y1 - .012; double Y[40]; int mc[40], n = 0;
#define ROW(v, M) do { const double q_ = (v); if (!n || q_ > Y[n - 1] + .0015) { mc[n] = M; Y[n++] = q_; } } while (0)
    ROW(k->y0, VM_TRIM); if (fine) { ROW(k->y0 + .008, VM_TRIM); ROW(k->y0 + .018, VM_TRIM); } ROW(k->y0 + .032, VM_TRIM); if (fine) ROW(k->y0 + .055, VM_TRIM); ROW(k->yp - .010, VM_TRIM); if (fine) { ROW(k->yp - .0004, VM_TRIM); ROW(k->yp + .002, VM_TRIM); } ROW(k->ya - .125, VM_SEAT); if (fine) { ROW(k->ya - .095, VM_SEAT); ROW(k->ya - .065, VM_SEAT); ROW(k->ya - .040, VM_SEAT); } ROW(k->ya - .018, VM_SEAT); if (fine) ROW(k->ya - .006, VM_SEAT); ROW(k->ya, VM_SEAT); ROW(k->ya + .002, VM_INSERT); ROW(top - .150, VM_INSERT); ROW(top - .1255, VM_RIM); ROW(top - .1125, VM_TRIM); if (fine) { ROW(top - .100, VM_TRIM); ROW(top - .06, VM_TRIM); } ROW(top - .030, VM_TRIM); if (fine) { ROW(top - .016, VM_TRIM); ROW(top - .006, VM_TRIM); ROW(top + .004, VM_TRIM); } ROW(top + .012, VM_TRIM);
#undef ROW
    GV3 *P = GEO_NEW(GV3, (size_t)nz * n); for (int j = 0; j < n; j++) { double lo, hi; vh_door_span(k, Y[j], &lo, &hi); lo += .022; hi -= .022; for (int i = 0; i < nz; i++) { static const double E[5] = {0, .006, .014, .028, .05}; const double L = hi - lo; double z; if (fine) z = i < 5 ? lo + E[i] : i >= nz - 5 ? hi - E[nz - 1 - i] : lo + hs_mix(.05, L - .05, (i - 4.) / (nz - 9)); else z = lo + L * i / (nz - 1); P[i * n + j] = gv(vh_card_x(k, z, Y[j], lo, hi), Y[j], z); } } vh_grid(o, P, nz, n, mc, 0, 0, 38, 0); free(P); if (!fine) return;
    { GV3 p[40], m[40]; for (int e = 0; e < 2; e++) { for (int i = 0; i < 40; i++) p[i] = vh_card_p(k, hs_mix(.045, .955, i / 39.), e ? top - .096 : k->ya - .024, .0004, &m[i]); vh_stitch(o, p, m, 40, .010, VM_STITCH); } }
    /* macaneta de dentro numa concha; luz de ambiente no friso */
    { const double s = k->d ? .80 : .78, y = (k->ya + top - .13) / 2 + .006; GV3 N, p = vh_card_p(k, s, y, .0, &N); hs_box(o, hs_aim(p, N, VY), .135, .046, .008, .006, 2, VM_GLOSS); HsRib r[5]; for (int i = 0; i < 5; i++) { const double t = i / 4.; r[i] = (HsRib){gv_mad(gv_mad(p, VZ, .048 - .092 * t), N, .008 + .012 * sin(GEO_PI * .5 * t)), VY, N, .0115 - .003 * t, .0045, 3}; } hs_ribs(o, r, 5, 14, VM_CHROME, 45); hs_box(o, hs_aim(gv_mad(gv_mad(p, VY, -.0345), N, .001), N, VY), .030, .012, .005, .002, 2, VM_TRIM); }
    /* puxador vertical */
    { GV3 N, p = vh_card_p(k, .52, k->ya + .004, 0, &N); const double x = vh_card_p(k, .52, k->ya - .004, 0, NULL).x; (void)p; (void)N; double lo, hi; vh_door_span(k, k->ya, &lo, &hi); const double z0 = hs_mix(lo, hi, .50), z1 = hs_mix(lo, hi, .70); hs_box(o, hs_at_xf(x + .023, k->ya + .001, (z0 + z1) / 2), .034, .010, z1 - z0, .004, 2, VM_GLOSS); const int nb = k->d ? 1 : 4; for (int i = 0; i < nb; i++) { const double bx = x + .023 + (nb > 1 ? (i & 1 ? .0075 : -.0075) : 0), bz = hs_mix(z0, z1, nb > 1 ? (i >> 1 ? .75 : .52) : .6); hs_box(o, hs_at_xf(bx, k->ya + .008, bz), .012, .006, .024, .002, 2, VM_TRIM); hs_box(o, hs_at_xf(bx, k->ya + .0112, bz + .002), .004, .0006, .0016, .0002, 1, VM_MARK); } if (!k->d) hs_cyl(o, gv(x + .023, k->ya + .005, hs_mix(z0, z1, .22)), VY, .0085, .006, .002, 18, VM_TRIM); }
    /* alto-falante: aro e grade de aneis */
    if (!k->d) { GV3 N, p = vh_card_p(k, .80, k->y0 + .115, .001, &N); const double r = .078; const GV2 q[] = {{r, -.004}, {r, .006}, {r - .003, .008}, {r - .007, .006}, {r - .008, .002}}; const GV3 X = gv_perp(N); const GeoXf x = hs_xf(p, X, N, gv_cross(X, N)); hs_lathe(o, x, q, 5, 40, VM_RIM, 35); GV2 g[22]; int m = 0; for (int i = 0; i < 9; i++) { const double a = r - .008 - i * .0075; g[m++] = hs2(a, .0015); g[m++] = hs2(a - .0045, .0050); } g[m++] = hs2(0, .006); hs_lathe(o, x, g, m, 32, VM_TRIM, 25); }
}
/* batente: a faixa de chapa que fecha o vao em volta da porta, com a borracha */
static void vh_doorway(const VhModel *m, HsSurf *o, const VhCab *b, const HsPoly *g, int d, double zb) {
    const VhCar *c = &m->c; const double ymax = b->belt - .015; GV3 A[200], B[200], S[200]; int n = 0; double y0 = 1e9; GV2 cen = {0, 0}; for (int i = 0; i < g->n; i++) { y0 = fmin(y0, g->p[i].y); cen.x += g->p[i].x / g->n; } cen.y = hs_mix(y0, ymax, .5); const GV3 look = gv(c->s.W / 2 - .05, cen.y, cen.x);
    GV2 q[400]; int nq = 0; for (int i = 0; i < g->n; i++) { const GV2 a = g->p[i], e = g->p[(i + 1) % g->n]; const int k = (int)fmin(30, fmax(1, ceil(hypot(e.x - a.x, e.y - a.y) / .05))); for (int j = 0; j < k && nq < 400; j++) q[nq++] = hs2(hs_mix(a.x, e.x, (double)j / k), hs_mix(a.y, e.y, (double)j / k)); }
    int s0 = 0; for (int i = 0; i < nq; i++) if (q[i].y > ymax && q[(i + 1) % nq].y <= ymax) s0 = i + 1;      /* comeca onde o contorno desce da linha do vidro */
#define FLUSH() do { if (n > 1) { vh_wall(o, A, B, n, VM_JAMB, look, 40); if (c->detail > .4) hs_wire(o, S, n, .0065, 6, 0, VM_RUBBER); } n = 0; } while (0)
    for (int i = 0; i < nq; i++) { GV2 p = q[(s0 + i) % nq]; const int shared = zb < 5 && fabs(p.x - zb) < .05 && (d ? p.x > cen.x : p.x < cen.x) && p.y > y0 + .02; if (p.y > ymax || shared || n >= 199) { FLUSH(); continue; }
        double ox = p.x - cen.x, oy = p.y - cen.y; const double l = fmax(1e-6, hypot(ox, oy)); p.x += ox / l * .012; p.y += oy / l * .012; const double az = p.x - c->ax[1], ay = p.y - c->s.R; if (c->s.body != VB_WEDGE && hs_poly_sd(&m->arch[1], p.x, p.y) < .016) { const double r = hypot(az, ay); for (int k = 0; k < 40 && hs_poly_sd(&m->arch[1], p.x, p.y) < .016; k++) { p.x += az / r * .01; p.y += ay / r * .01; } }
        const double x = vh_basex((void *)c, p.x, p.y) - .019; A[n] = gv(x, p.y, p.x); B[n] = gv(fmin(x - .10, b->wi / 2 - .008), p.y, p.x); S[n++] = gv(x - .072, p.y - oy / l * .004, p.x - ox / l * .004); } FLUSH();
#undef FLUSH
    /* chapa de soleira */
    double lo, hi; vh_span(g, y0 + .06, &lo, &hi); double a, e; vh_span(&m->arch[1], y0 + .01, &a, &e); if (d && e > lo) lo = e; const double zc = (lo + hi) / 2, x = vh_basex((void *)c, zc, y0) - .10; hs_box(o, hs_at_xf(x, y0 - .010, zc), .055, .004, (hi - lo) * .70, .0015, 1, VM_ALU); if (c->detail > .4) for (int i = -1; i <= 1; i++) hs_box(o, hs_at_xf(x + .014 * i, y0 - .0075, zc), .004, .002, (hi - lo) * .64, .0006, 1, VM_TRIM);
}
/* coluna do meio, da soleira ao teto, por dentro das portas */
static void vh_pillar(const VhModel *m, HsSurf *o, const VhCab *b, double zb) {
    const VhCar *c = &m->c; const double y0 = c->s.clear + .08, y1 = c->s.H - .10, belt = b->belt - .01; HsRib r[16]; for (int e = 0; e < 2; e++) { const int n = 9; for (int i = 0; i < n; i++) { const double t = i / (n - 1.), y = e ? hs_mix(belt, y1, t) : hs_mix(y0, belt, t), x = vh_basex((void *)c, zb, y); r[i] = (HsRib){gv(x - (e ? .036 : hs_mix(.078, .060, hs_step(.7, 1, t))), y, zb), VX, VZ, e ? .019 : .024, e ? .046 : .054, 5}; } hs_ribs(o, r, n, c->detail > .4 ? 18 : 8, e ? VM_LINER : VM_JAMB, 45); }
}
/* forro das portas e batentes; m->door: contornos guardados por quem cortou a chapa */
static void vh_doors_in(VhModel *m) {
    static const char *const DN[4] = {"door_dside_f", "door_pside_f", "door_dside_r", "door_pside_r"}; const VhCab b = vh_cab(&m->c); HsSurf J = hs_new(); const double dt = m->c.detail;
    for (int d = 0; d < 2 && m->door[d]; d++) { VhCard k = {m, &b, m->door[d], d, 1e9, 0, 0, 0}; for (int i = 0; i < k.g->n; i++) k.y0 = fmin(k.y0, k.g->p[i].y); double lo, hi; vh_span(k.g, b.belt - .08, &lo, &hi); k.y1 = (m->c.s.body == VB_WEDGE ? hs_mix(m->c.s.belt, m->c.s.beltr, d ? .72 : .25) - .004 : b.belt + (d ? (m->c.s.beltr - m->c.s.belt) * .35 : 0)) + .010; k.y0 += .024; k.ya = geo_clamp(b.hip + .20, k.y0 + .24, k.y1 - .20); k.yp = fmin(k.y0 + .17, k.ya - .135); HsSurf t = hs_new(); vh_card(&t, &k, dt); vh_both(m, DN[2 * d], DN[2 * d + 1], "chassis", "chassis", gv(0, 0, 0), &t); hs_free(&t); vh_doorway(m, &J, &b, k.g, d, m->door[1] ? m->zb : 9); }
    if (m->door[1]) vh_pillar(m, &J, &b, m->zb);
    /* laterais fixas do assoalho: na frente da porta e atras dela */
    { double lo, hi, l1, h1; vh_span(m->door[0], b.belt - .10, &lo, &hi); vh_span(m->door[m->door[1] ? 1 : 0], b.belt - .10, &l1, &h1); const double x = b.wi / 2; vh_bx(&J, x - .012, x + .004, b.fl, b.belt - .06, hi - .03, m->c.s.cowl - .03, .004, 1, VM_TRIM); const double zw = b.two ? b.zs - .42 : b.zr - .36; if (l1 + .02 > zw + .04) vh_bx(&J, x - .012, x + .004, b.fl, b.belt - .03, zw, l1 + .03, .004, 1, VM_TRIM); }
    vh_sym(vh_part(m, "bodyshell", "chassis", gv(0, 0, 0)), &J);
}
