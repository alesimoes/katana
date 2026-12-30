/* ---------- studio/vehicle/trim.c: farois, lanternas, retrovisores, para-lamas, placa, limpadores, fundo ---------- */
#define VX gv(1, 0, 0)
#define VY gv(0, 1, 0)
#define VZ gv(0, 0, 1)
/* modulo de farol: caixa preta, refletor, lente de projetor e moldura; olha para d */
static void vh_projector(HsSurf *o, GV3 at, GV3 d, double r, int square, int seg) {
    if (square) {
        GeoXf x = hs_aim(at, d, VY); GV3 b = gv_mad(at, gv_norm(d), -.018); hs_box(o, x, 2 * r, 1.45 * r, .030, .006, 2, VM_GLOSS); const HsCP q[4] = {{-r * .86, -r * .58, .005}, {r * .86, -r * .58, .005}, {r * .86, r * .58, .005}, {-r * .86, r * .58, .005}}; HsPoly g = hs_poly(q, 4); GeoXf f = x; f.m[3] += .015 * x.m[2]; f.m[7] += .015 * x.m[6]; f.m[11] += .015 * x.m[10]; hs_plate(o, f, &g, 1, .003, .0012, 1, VM_CHROME); free(g.p); (void)b;
        for (int i = 0; i < 2; i++) { const double cx = (i ? .42 : -.42) * r; const HsCP e[4] = {{cx - r * .34, -r * .44, .006}, {cx + r * .34, -r * .44, .006}, {cx + r * .34, r * .44, .006}, {cx - r * .34, r * .44, .006}}; HsPoly h = hs_poly(e, 4); GeoXf l = x; l.m[3] += .0165 * x.m[2]; l.m[7] += .0165 * x.m[6]; l.m[11] += .0165 * x.m[10]; hs_plate(o, l, &h, 1, .005, .002, 2, VM_LED); free(h.p); } return;
    }
    const GV3 Y = gv_norm(d), X = gv_perp(Y); const GeoXf x = hs_xf(at, X, Y, gv_cross(X, Y)); const GV2 b[] = {{r * 1.16, -.05}, {r * 1.16, .004}, {r * 1.10, .008}, {r * 1.02, .006}, {r * .98, -.004}}, l[] = {{r * .98, -.006}, {r * .90, .006}, {r * .70, .017}, {r * .40, .025}, {0, .028}}; hs_lathe(o, x, b, 5, seg, VM_CHROME, 30); hs_lathe(o, x, l, 5, seg, VM_LENS, 60); const GV2 e[] = {{r * .97, -.012}, {r * .55, -.020}, {0, -.022}}; hs_lathe(o, x, e, 3, seg, VM_LED, 60);
}
/* retrovisor do lado esquerdo: casca, moldura, espelho, repetidor, braco. at: onde o braco encosta na porta */
static void vh_mirror(HsSurf *o, GV3 at, double k, int mat, int angular, double detail) {
    const double w = .125 * k, h = .078 * k; const GV3 c = gv(at.x + .055 + w, at.y + (angular ? .085 : .075) * k, at.z + .01); const int per = detail > .8 ? 28 : detail > .4 ? 16 : 8; HsRib r[7]; const double e = angular ? 7 : 3.2, Z[7] = {.105, .100, .075, .030, -.020, -.050, -.056}, S[7] = {.30, .52, .80, .96, 1.0, 1.0, .965};
    for (int i = 0; i < 7; i++) r[i] = (HsRib){gv(c.x - (1 - S[i]) * w * .25, c.y - (1 - S[i]) * h * .15, c.z + Z[i] * k), gv(1, 0, .16), gv(-.05, 1, 0), w * S[i], h * S[i], e}; hs_ribs(o, r, 7, per, mat, angular ? 25 : 50);
    HsRib q[3] = {{gv_mad(c, VZ, -.0555 * k), gv(1, 0, .16), gv(-.05, 1, 0), w * .93, h * .90, e}, {gv_mad(c, VZ, -.060 * k), gv(1, 0, .16), gv(-.05, 1, 0), w * .93, h * .90, e}, {gv_mad(c, VZ, -.0605 * k), gv(1, 0, .16), gv(-.05, 1, 0), w * .90, h * .86, e}}; hs_ribs(o, q, 3, per, VM_GLOSS, 30); HsRib g[2] = {{gv_mad(c, VZ, -.0600 * k), gv(1, 0, .16), gv(-.05, 1, 0), w * .87, h * .82, e}, {gv_mad(c, VZ, -.0615 * k), gv(1, 0, .16), gv(-.05, 1, 0), w * .87, h * .82, e}}; hs_ribs(o, g, 2, per, VM_MIRROR, 30);
    HsRib a[4] = {{gv(at.x - .03, at.y, at.z), VZ, VY, .042 * k, .016 * k, 3}, {gv(at.x + .03, at.y + .004, at.z), VZ, VY, .036 * k, .014 * k, 3}, {gv(at.x + .085, at.y + .018 * k, at.z + .008), VZ, gv(-.4, .9, 0), .032 * k, .013 * k, 3}, {gv(at.x + .15, at.y + .050 * k, at.z + .012), VZ, gv(-.5, .85, 0), .030 * k, .013 * k, 3}}; hs_ribs(o, a, 4, detail > .4 ? 14 : 8, VM_TRIM, 50); HsRib t[4]; for (int i = 0; i < 4; i++) t[i] = (HsRib){gv(c.x + w * (.15 + .27 * i), c.y - h * .12, c.z + (.092 - .010 * i * i * .55) * k), VY, VZ, .006, .008, 3}; hs_ribs(o, t, 4, 8, VM_AMBER, 50);
}
/* para-lama aplicado, forro do vao e soleira */
static void vh_arches(VhModel *m, HsSurf *o) {
    VhCar *c = &m->c; const int ang = c->s.body == VB_WEDGE, step = c->detail > .4 ? 1 : 2; (void)step;
    for (int a = 0; a < 2; a++) {
        const HsPoly *g = &m->arch[a]; int n = 0; GV2 *p = GEO_NEW(GV2, g->n); for (int i = 0; i < g->n; i++) if (g->p[i].y > c->s.clear + (ang ? -.03 : c->s.flare ? .02 : .065)) p[n++] = g->p[i]; HsSurf s = hs_new();
        if (ang || c->s.flare) { const double w = ang ? .078 : .055, h = ang ? .040 : .026; const GV2 q[] = {{-.014, -.07}, {-.014, h - .006}, {-.011, h - .001}, {-.006, h}, {w * .80, h}, {w * .86, h - .002}, {w, h * .35}, {w, -.02}}; hs_band(&s, p, n, q, 8, vh_basex, c, VM_TRIM, 25); }
        else { const GV2 q[] = {{-.012, -.05}, {-.012, .002}, {-.009, .005}, {-.002, .005}, {.006, .0005}, {.010, -.004}}; hs_band(&s, p, n, q, 6, vh_basex, c, VM_PAINT, 40); }
        { GeoMesh *l = geo_new(); const double xi = m->rx - c->s.tw / 2 - .10; for (int i = 0; i < n; i++) { const double x = vh_basex(c, p[i].x, p[i].y); geo_vert(l, gv(x - .012, p[i].y, p[i].x)); geo_vert(l, gv(xi, p[i].y, p[i].x)); } for (int i = 0; i + 1 < n; i++) geo_quad(l, 2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2, 0); const int v = geo_vert(l, gv(xi, c->s.R * .7, c->ax[a])); for (int i = 0; i + 1 < n; i++) geo_tri(l, v, 2 * i + 3, 2 * i + 1, 0); GeoMesh *b = geo_copy(l); geo_flip(b); hs_put(&s, l, geo_xf_id(), VM_DARK, 40); geo_free(b); } vh_sym(o, &s); free(p);
    }
}
/* lift: quanto a chapa de baixo esta afastada da superficie-mae */
static void vh_plate(VhModel *m, HsSurf *o, int rear, double y, double lift) { GV3 n, p = rear ? vh_rearp(m, 0, y, &n) : vh_frontp(m, 0, y, &n); n.x = 0; n = gv_norm(n); const GeoXf x = hs_aim(gv_mad(p, n, lift + .008), n, VY); hs_box(o, x, .36, .155, .012, .005, 1, VM_TRIM); const GeoXf q = hs_aim(gv_mad(p, n, lift + .0135), n, VY); hs_box(o, q, .325, .120, .005, .002, 1, VM_PLATE); }
/* limpador: braco e palheta deitados sobre o vidro */
static void vh_wiper(VhModel *m, HsSurf *o, double x0, double z0, double x1, double z1) {
    GV3 a[9], b[9], n; for (int i = 0; i < 9; i++) { const double t = i / 8.; GV3 p = vh_topp(m, hs_mix(x0, x1, t), hs_mix(z0, z1, t), &n); a[i] = gv_mad(p, n, .012 + .012 * sin(GEO_PI * t)); const double u = .28 + .95 * t; p = vh_topp(m, hs_mix(x0, x1, u) + .012, hs_mix(z0, z1, u) + .018, &n); b[i] = gv_mad(p, n, .007); }
    hs_wire(o, a, 7, .0055, 6, 0, VM_TRIM); hs_wire(o, b, 9, .0050, 6, 0, VM_TRIM); vh_topp(m, x0, z0, &n); hs_cyl(o, gv_mad(a[0], n, -.02), n, .016, .032, .004, 12, VM_TRIM);
}
/* fundo do carro: assoalho plano, tuneis dos eixos, suspensao */
static void vh_under(VhModel *m, HsSurf *o) {
    const VhCar *c = &m->c; const VhSpec *s = &c->s; const double y = s->clear + .045, a = s->R * 1.28, xi = m->rx - s->tw / 2 - .10; const double z[4] = {c->zf - .16, c->ax[0] + a, c->ax[0] - a, c->ax[1] + a}, zz[2] = {c->ax[1] - a, c->zr + .16};
    hs_box(o, hs_at_xf(0, y + .02, (z[2] + z[3]) / 2), s->W - .20, .07, z[2] - z[3], .02, 1, VM_DARK); hs_box(o, hs_at_xf(0, y + .05, (z[1] + z[2]) / 2), 2 * xi, .07, z[1] - z[2] + .02, .01, 1, VM_DARK); hs_box(o, hs_at_xf(0, y + .05, (z[3] + zz[0]) / 2), 2 * xi, .07, z[3] - zz[0] + .02, .01, 1, VM_DARK);
    { const HsCP q[4] = {{-.44 * s->W, z[1], .1}, {.44 * s->W, z[1], .1}, {.38 * s->W, z[0], .1}, {-.38 * s->W, z[0], .1}}; HsPoly g = hs_poly(q, 4); hs_plate(o, hs_xf(gv(0, y + .03, 0), VX, VZ, gv(0, -1, 0)), &g, 1, .04, .008, 1, VM_DARK); free(g.p); } { const HsCP q[4] = {{-.40 * s->W, zz[1], .1}, {.40 * s->W, zz[1], .1}, {.44 * s->W, zz[0], .1}, {-.44 * s->W, zz[0], .1}}; HsPoly g = hs_poly(q, 4); hs_plate(o, hs_xf(gv(0, y + .05, 0), VX, VZ, gv(0, -1, 0)), &g, 1, .04, .008, 1, VM_DARK); free(g.p); }
    if (c->detail > .4) for (int e = 0; e < 2; e++) { hs_cyl(o, gv(-m->rx + .10, s->R, c->ax[e]), VX, .030, 2 * m->rx - .20, .003, 12, VM_DARK); for (int k = -1; k <= 1; k += 2) hs_cyl(o, gv(k * (xi - .02), s->R + .02, c->ax[e] - .05), gv(-.12 * k, 1, 0), .045, .30, .01, 14, VM_CHROME); }
}
/* estrutura por baixo da chapa: a superficie-mae para dentro, com os vaos abertos */
static void vh_shell(VhModel *m, HsSurf *o, unsigned tags, int side, const VhCuts *open, double in) { HsSurf r = vh_region(m, tags, side, open, 0); hs_offset(o, &r, -in, VM_DARK, 0); hs_offset(o, &r, -in - .004, VM_DARK, 1); hs_free(&r); }
/* barra de luz: poco, tira acesa e lente a face */
static void vh_lightbar(VhModel *m, HsSurf *o, unsigned tags, const VhCuts *k, double depth, double margin, int led, int lens) {
    HsSurf r = vh_region(m, tags, 0, k, 0); hs_well(o, &r, -.002, depth, 0, VM_GLOSS, VM_GLOSS); hs_free(&r); HsSheet e = vh_sheet(m, led); e.lift = -depth * .55; e.depth = .004; e.roll = .002; HsSurf q = vh_region(m, tags, 0, k, margin); hs_sheet(o, &q, k->c, k->n, margin, &e); hs_free(&q); HsSheet l = vh_sheet(m, lens); l.lift = -.001; l.roll = .0025; l.depth = .006; vh_panel(m, o, tags, 0, k, l);
}
/* manta por dentro do capo e forro da tampa de tras */
static void vh_liner(VhModel *m, HsSurf *o, const VhCuts *k, unsigned tags, double inset, double in, int mat) { if (m->c.detail < .4) return; HsSurf r = vh_region(m, tags, 0, k, inset), f = hs_new(); for (int i = 0; i < r.nv; i++) { hs_v(&f, r.p[i], gv_mul(r.n[i], -1), r.st[i][0], r.st[i][1]); } for (int i = 0; i < r.nt; i++) hs_t(&f, r.t[i][0], r.t[i][2], r.t[i][1], 0, 0); const HsSheet q = {.008, .012, in, 1e-3, 2, mat, -1, -1}; hs_sheet(o, &f, k->c, k->n, inset, &q); hs_free(&f); hs_free(&r); }
