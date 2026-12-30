/* ---------- studio/vehicle/wedge.c: picape angular ---------- */
static void vh_arch_poly(VhModel *m) {
    const VhCar *c = &m->c; const VhSpec *s = &c->s; for (int a = 0; a < 2; a++) {
        const double z = c->ax[a], R = s->R; if (s->body == VB_WEDGE) { const double y = .30, k = R / .445; const HsCP q[6] = {{z + .665 * k, y, 0}, {z + .475 * k, y + .50 * k, .03}, {z + .245 * k, y + .690 * k, .03}, {z - .245 * k, y + .690 * k, .03}, {z - .475 * k, y + .50 * k, .03}, {z - .665 * k, y, 0}}; m->arch[a] = hs_poly(q, 6); m->na = m->arch[a].n; }
        else { const double ra = R * (s->body == VB_PICKUP ? 1.17 : 1.105), up = R * (s->body == VB_PICKUP ? .06 : .02); const int n = c->detail > .4 ? 40 : 18; HsPoly g = {n + 1, GEO_NEW(GV2, n + 1)}; const double a0 = -.40; for (int i = 0; i <= n; i++) { const double t = a0 + (GEO_PI - 2 * a0) * i / n; g.p[i] = hs2(z + ra * cos(t), R + up + ra * sin(t)); } m->arch[a] = g; m->na = g.n; }
    }
}
static void vh_side_cuts(VhModel *m, VhCuts *k) { for (int a = 0; a < 2; a++) vh_cutg(k, HS_SIDE, -1, &m->arch[a], -.002); }
#define YG(j, z) vh_y3(c->g[j].yf, c->g[j].ym, c->g[j].yr, ((z) - c->zr) / (c->zf - c->zr))
static void vh_wedge(VhModel *m) {
    VhCar *c = &m->c; VhSpec *s = &c->s; const double G = .0022, zf = c->zf, zr = c->zr, a0 = c->ax[0], a1 = c->ax[1], w = s->W / 2; HsSurf *B = vh_part(m, "bodyshell", "chassis", gv(0, 0, 0)), *F = vh_part(m, "bumper_f", "chassis", gv(0, .55, zf)), *R = vh_part(m, "bumper_r", "chassis", gv(0, .60, zr));
    const double sill = s->clear + .185, z0 = a0 - .735, z2 = a1 + .715, z1 = (z0 + z2) / 2 - .02, yb0 = s->belt, yb2 = s->beltr, yfa = .800, yla = .690, hoody = s->hood, taily = s->deck - .13;      /* sill: topo da soleira; yfa/yla: chapa da frente e faixa dos farois */
#define BELT(z) hs_mix(yb0, yb2, (z0 - (z)) / (z0 - z2))
#define RAIL(z) hs_at(&c->deck, z)
    const double sr_ = .80 * w, cw = s->cowl, ap = s->rooff, zro = ap - 1.02, xs = .035;
    /* ---- vistas de cima: capo, para-brisa, teto, cobertura da cacamba ---- */
    VhCuts hood = vh_cuts(m), wind = vh_cuts(m), roof = vh_cuts(m), ton = vh_cuts(m); const double zh = zf - .085;
#define RX(z) (hs_at(&c->railx, z) - xs)
    { const HsCP q[] = {{-1, cw + .012, 0}, {RX(cw), cw + .012, .012}, {RX(hs_mix(cw, zf - .4, .5)), hs_mix(cw, zf - .4, .5), 0}, {RX(zf - .36), zf - .40, .05}, {RX(zf - .12) - .02, zh - .035, .03}, {-1 + 1.0, zh, 0}, {-1, zh, 0}}; vh_cut(&hood, HS_TOP, 1, q, 7, G); }
    { const HsCP q[] = {{-1, ap + .02, 0}, {RX(ap), ap + .02, .02}, {RX((cw + ap) / 2), (cw + ap) / 2, 0}, {RX(cw), cw - .012, .02}, {-1, cw - .012, 0}}; vh_cut(&wind, HS_TOP, 1, q, 5, G); }
    { const HsCP q[] = {{-1, zro, 0}, {RX(zro), zro, .02}, {RX((ap + zro) / 2), (ap + zro) / 2, 0}, {RX(ap), ap - .02, .02}, {-1, ap - .02, 0}}; vh_cut(&roof, HS_TOP, 1, q, 5, G); }
    { const HsCP q[] = {{-1, zr + .10, 0}, {RX(zr + .12) - .03, zr + .10, .03}, {RX((zro + zr) / 2), (zro + zr) / 2, 0}, {RX(zro - .03), zro - .03, .02}, {-1, zro - .03, 0}}; vh_cut(&ton, HS_TOP, 1, q, 5, G); }
    HsSurf *bon = vh_part(m, "bonnet", "chassis", gv(0, RAIL(cw) - .03, cw + .02)); HsSheet pl = vh_sheet(m, VM_PAINT); pl.back = VM_JAMB; vh_panel(m, bon, VT(VT_DECK) | VT(VT_RING), 0, &hood, pl); vh_liner(m, bon, &hood, VT(VT_DECK) | VT(VT_RING), .085, .020, VM_CARPET);
    vh_glass(m, vh_part(m, "windscreen", "chassis", gv(0, 0, 0)), VT(VT_DECK) | VT(VT_RING), 0, &wind, .045, VM_GLASS, 0); vh_glass(m, B, VT(VT_DECK) | VT(VT_RING), 0, &roof, .05, VM_TINT, 0);
    {      /* cobertura de ripas: cada ripa e um painel */
        const int n = c->detail > .4 ? 15 : 5; const double za = zro - .03, zb = zr + .10; for (int i = 0; i < n; i++) { VhCuts k = ton; vh_rect(&k, HS_TOP, 1, -2, 2, hs_mix(za, zb, (i + 1.) / n), hs_mix(za, zb, (double)i / n), 0, .0032); HsSheet o = vh_sheet(m, VM_TRIM); o.roll = .005; o.depth = .012; vh_panel(m, B, VT(VT_DECK) | VT(VT_RING), 0, &k, o); }
    }
    /* ---- lado: portas, vidros, quadro ---- */
    const double zfo = zf - .30, zro2 = zr + .07; VhCuts door[2], win[2]; const double yb = .036;
    { door[0] = vh_cuts(m); const HsCP q[] = {{z0, sill, .03}, {z1, sill, .02}, {z1, BELT(z1), .008}, {z0 + .0, BELT(z0), .02}}; vh_cut(&door[0], HS_SIDE, 1, q, 4, G); door[1] = vh_cuts(m); const HsCP p[] = {{z1, sill, .02}, {z2 + .06, sill, .05}, {z2 - .055, BELT(z2), .02}, {z1, BELT(z1), .008}}; vh_cut(&door[1], HS_SIDE, 1, p, 4, G); }
    { win[0] = vh_cuts(m); const double t = .082; const HsCP q[] = {{z0 - .01, BELT(z0) + .004, .02}, {z1, BELT(z1) + .004, .010}, {z1, RAIL(z1) - t, .010}, {ap - .02, RAIL(ap) - t - .012, .05}, {z0 - .01, fmax(BELT(z0) + .05, RAIL(z0 - .01) - t - .01), .02}}; vh_cut(&win[0], HS_SIDE, 1, q, 5, G); win[1] = vh_cuts(m); const HsCP p[] = {{z1, BELT(z1) + .004, .010}, {z2 - .055, BELT(z2) + .004, .03}, {z2 + .16, RAIL(z2 + .16) - t, .03}, {z1, RAIL(z1) - t, .010}}; vh_cut(&win[1], HS_SIDE, 1, p, 4, G); }
    for (int d = 0; d < 2; d++) m->door[d] = door[d].c[0].g; m->zb = z1; m->hood = hood.c[0].g; m->bootx = sr_ - .10; m->booty = .75;
    HsSheet dr = vh_sheet(m, VM_PAINT); dr.back = VM_TRIM; dr.depth = .035; static const char *const DN[4] = {"door_dside_f", "door_pside_f", "door_dside_r", "door_pside_r"}, *const WN[4] = {"window_lf", "window_rf", "window_lr", "window_rr"};
    for (int d = 0; d < 2; d++) {
        HsSurf t = hs_new(); const double zh0 = d ? z1 : z0, ze = d ? z2 : z1; const GV3 pv = gv(.93 * w, .85, zh0 - .03); vh_panel(m, &t, VT(VT_RING), 1, &door[d], dr);
        /* macaneta embutida */
        { VhCuts h = vh_cuts(m); const double zc = ze + .115, yc = BELT(ze + .1) - .032; vh_rect(&h, HS_SIDE, 1, zc - .055, zc + .055, yc - .012, yc + .012, .010, 0); HsSheet o = vh_sheet(m, VM_GLOSS); o.lift = .0022; o.roll = .0018; o.depth = .004; vh_panel(m, &t, VT(VT_RING), 1, &h, o); }
        if (!d) { GV3 p, n; vh_side(c, z0 - .13, BELT(z0) + .015, &p, &n); vh_mirror(&t, p, 1.12, VM_TRIM, 1, c->detail); }
        vh_both(m, DN[2 * d], DN[2 * d + 1], "chassis", "chassis", pv, &t); hs_free(&t); t = hs_new(); vh_glass(m, &t, VT(VT_RING), 1, &win[d], .026, VM_GLASS, -.001); vh_both(m, WN[2 * d], WN[2 * d + 1], DN[2 * d], DN[2 * d + 1], pv, &t); hs_free(&t);
    }
    /* chapa fixa do lado: tudo o que nao e porta, vidro, arco, capo */
    VhCuts fix = vh_cuts(m); vh_side_cuts(m, &fix); for (int d = 0; d < 2; d++) { vh_cutg(&fix, HS_SIDE, -1, door[d].c[0].g, G); vh_cutg(&fix, HS_SIDE, -1, win[d].c[0].g, G); } vh_cutg(&fix, HS_TOP, -1, hood.c[0].g, G); vh_cutg(&fix, HS_TOP, -1, wind.c[0].g, G); vh_cutg(&fix, HS_TOP, -1, roof.c[0].g, G); vh_cutg(&fix, HS_TOP, -1, ton.c[0].g, G);
    const double sf = .815 * w, sr = sr_;      /* onde a frente e a traseira viram lado, no caminho em volta */
    { VhCuts k = fix; vh_rect(&k, HS_SIDE, 1, z0, 9, yla, 9, 0, G); vh_rect(&k, HS_FROMF, -1, -1, sf, -1, 9, 0, G); HsSheet o = vh_sheet(m, VM_PAINT); HsSurf t = hs_new(); vh_panel(m, &t, VT(VT_RING) | VT(VT_DECK), 1, &k, o); vh_sym(B, &t); }
    { VhCuts k = fix; vh_rect(&k, HS_SIDE, 1, -9, z0, sill, 9, 0, G); vh_rect(&k, HS_FROMR, -1, -1, sr, -1, 9, 0, G); vh_rect(&k, HS_SIDE, -1, -9, a1 - .3, -1, .70, 0, G); HsSheet o = vh_sheet(m, VM_PAINT); HsSurf t = hs_new(); vh_panel(m, &t, VT(VT_RING) | VT(VT_DECK), 1, &k, o); vh_sym(B, &t); }
    {      /* soleira de plastico com degrau */
        VhCuts k = vh_cuts(m); vh_side_cuts(m, &k); vh_rect(&k, HS_SIDE, 1, a1, a0, -1, sill, 0, G); HsSheet o = vh_sheet(m, VM_TRIM); o.lift = .010; o.roll = .008; o.depth = .03; HsSurf t = hs_new(); vh_panel(m, &t, VT(VT_RING), 1, &k, o); vh_sym(B, &t);
        VhCuts q = vh_cuts(m); vh_rect(&q, HS_SIDE, 1, z2 + .10, z0 - .06, s->clear + .055, s->clear + .125, .02, 0); HsSheet p = vh_sheet(m, VM_TRIM); p.lift = .024; p.roll = .008; p.depth = .02; vh_panel(m, &t, VT(VT_RING), 1, &q, p); vh_sym(B, &t);
    }
    /* ---- frente ---- */
    const double yb1 = hoody - .046, yb2_ = hoody - .008; HsSheet pt = vh_sheet(m, VM_PAINT); pt.depth = .03;
    { VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMF, 1, -1, sf, yfa, yb1, 0, G); vh_panel(m, B, VT(VT_RING), 0, &k, pt); }      /* chapa da frente */
    { VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMF, 1, -1, sf, yb1, yb2_, 0, G); vh_lightbar(m, B, VT(VT_RING), &k, .022, .011, VM_LED, VM_LENS); }
    { VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMF, 1, -1, sf, yb2_, 9, 0, .001); vh_cutg(&k, HS_TOP, -1, hood.c[0].g, G); HsSheet o = vh_sheet(m, VM_PAINT); vh_panel(m, B, VT(VT_RING) | VT(VT_DECK), 0, &k, o); }      /* bico do capo */
    {      /* faixa dos farois: poco preto com quatro modulos de cada lado, pisca e sensor no meio */
        VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMF, 1, -1, sf, yla, yfa, 0, 0); HsSurf r = vh_region(m, VT(VT_RING), 0, &k, 0); hs_well(B, &r, -.002, .070, .004, VM_GLOSS, VM_TRIM); hs_free(&r); const int seg = c->detail > .8 ? 20 : 10;
        for (int i = 0; i < 4; i++) for (int e = -1; e <= 1; e += 2) { GV3 n, p = vh_frontp(m, e * (.375 + .112 * i), (yla + yfa) / 2, &n); vh_projector(B, gv_mad(p, VZ, -.030), gv(0, 0, 1), .046, 1, seg); }
        for (int e = -1; e <= 1; e += 2) { GV3 p = vh_frontp(m, e * .795, (yla + yfa) / 2, NULL); hs_box(B, hs_aim(gv_mad(p, VZ, -.028), gv(.35 * e, 0, 1), VY), .050, .062, .030, .006, 2, VM_AMBER); p = vh_frontp(m, e * .17, (yla + yfa) / 2, NULL); hs_box(B, hs_aim(gv_mad(p, VZ, -.045), VZ, VY), .24, .012, .02, .003, 1, VM_GLOSS); }
        GV3 p = vh_frontp(m, 0, (yla + yfa) / 2, NULL); hs_box(B, hs_aim(gv_mad(p, VZ, -.035), VZ, VY), .085, .052, .03, .008, 2, VM_GLOSS); hs_cyl(B, gv_mad(p, VZ, -.022), VZ, .012, .006, .002, 16, VM_LENS);
    }
    {      /* para-choque com entrada de ar aletada, ganchos e protetor */
        VhCuts air = vh_cuts(m); const HsCP q[] = {{-1, .462, 0}, {.52, .462, .015}, {.60, .575, .015}, {-1, .575, 0}}; vh_cut(&air, HS_FRONT, 1, q, 4, G);
        VhCuts k = vh_cuts(m); vh_side_cuts(m, &k); vh_rect(&k, HS_SIDE, 1, a0, 9, -1, yla, 0, G); VhCuts kk = k; vh_cutg(&kk, HS_FRONT, -1, air.c[0].g, .001); HsSheet o = vh_sheet(m, VM_TRIM); o.lift = .010; o.roll = .009; o.depth = .035; vh_panel(m, F, VT(VT_RING), 0, &kk, o);
        VhCuts fr = vh_cuts(m); vh_rect(&fr, HS_SIDE, 1, zf - .5, 9, -1, 9, 0, 0); VhCuts a2 = vh_join(&air, &fr); HsSurf r = vh_region(m, VT(VT_RING), 0, &a2, 0); hs_well(F, &r, .0, .085, .008, VM_TRIM, VM_DARK); hs_free(&r); const int nr = c->detail > .4 ? 15 : 0; for (int i = 0; i < nr; i++) { const double x = -.525 + 1.05 * i / (nr - 1); GV3 p = vh_frontp(m, x, .518, NULL); hs_box(F, hs_at_xf(p.x, p.y, p.z - .035), .014, .108, .055, .004, 1, VM_TRIM); }
        for (int e = -1; e <= 1; e += 2) { GV3 p = vh_frontp(m, e * .70, .52, NULL); GV3 l[5] = {gv(p.x - .035, p.y, p.z - .02), gv(p.x - .032, p.y, p.z + .038), gv(p.x, p.y, p.z + .058), gv(p.x + .032, p.y, p.z + .038), gv(p.x + .035, p.y, p.z - .02)}; hs_wire(F, l, 5, .011, 10, 0, VM_CALIPER); hs_box(F, hs_at_xf(p.x, p.y, p.z + .004), .12, .06, .018, .008, 2, VM_TRIM); }
        { GeoMesh *g = geo_round_box(1.16, .035, .26, .015, 2); GV3 p = vh_frontp(m, 0, .47, NULL); hs_put(F, g, hs_aim(gv(0, .405, p.z - .10), gv(0, .30, 1), VY), VM_RIM, 40); }
        vh_plate(m, F, 0, .632, .010);
    }
    /* ---- traseira ---- */
    HsSurf *boot = vh_part(m, "boot", "chassis", gv(0, .74, zr + .03)); const double tb0 = taily + .012, tb1 = taily + .062;
    { VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMR, 1, -1, sr, .74, tb0, .0, G); HsSheet o = vh_sheet(m, VM_PAINT); o.back = VM_JAMB; o.depth = .05; vh_panel(m, boot, VT(VT_RING), 0, &k, o); vh_liner(m, boot, &k, VT(VT_RING), .060, .051, VM_TRIM); VhCuts l = vh_cuts(m); vh_rect(&l, HS_FROMR, 1, -1, sr, tb0, tb1, 0, G); vh_lightbar(m, B, VT(VT_RING), &l, .024, .012, VM_RED, VM_REDLENS);
      VhCuts q = vh_cuts(m); vh_rect(&q, HS_FROMR, 1, -1, sr, tb1, 9, 0, G); vh_cutg(&q, HS_TOP, -1, ton.c[0].g, G); HsSheet p = vh_sheet(m, VM_PAINT); vh_panel(m, B, VT(VT_RING) | VT(VT_DECK), 0, &q, p);
    }
    { VhCuts k = vh_cuts(m); vh_side_cuts(m, &k); vh_rect(&k, HS_SIDE, 1, -9, a1 - .3, -1, .70, 0, G); HsSheet o = vh_sheet(m, VM_TRIM); o.lift = .012; o.roll = .009; o.depth = .035; vh_panel(m, R, VT(VT_RING), 0, &k, o); VhCuts j = vh_cuts(m); vh_rect(&j, HS_FROMR, 1, -1, sr, .70, .74, 0, .001); HsSheet q = vh_sheet(m, VM_GLOSS); q.lift = -.012; vh_panel(m, B, VT(VT_RING), 0, &j, q); VhCuts st = vh_cuts(m); vh_rect(&st, HS_FROMR, 1, -1, .62, .655, .688, .008, 0); HsSheet sp = vh_sheet(m, VM_TRIM); sp.lift = .035; sp.roll = .008; sp.depth = .04; vh_panel(m, R, VT(VT_RING), 0, &st, sp); vh_plate(m, R, 1, .60, .012);
      for (int e = -1; e <= 1; e += 2) { GV3 p = vh_rearp(m, e * .735, .60, NULL); hs_box(R, hs_aim(gv_mad(p, VZ, -.012), gv(0, 0, -1), VY), .09, .040, .022, .008, 2, VM_REDLENS); p = vh_rearp(m, e * .635, .60, NULL); hs_box(R, hs_aim(gv_mad(p, VZ, -.012), gv(0, 0, -1), VY), .09, .040, .022, .008, 2, VM_AMBER); p = vh_rearp(m, e * .50, .60, NULL); hs_box(R, hs_aim(gv_mad(p, VZ, -.012), gv(0, 0, -1), VY), .10, .040, .022, .008, 2, VM_LED); } GV3 p = vh_rearp(m, 0, .53, NULL); hs_box(R, hs_at_xf(0, .50, p.z + .02), .10, .07, .10, .012, 2, VM_DARK); }
    /* ---- estrutura escura atras das frestas, com os vaos abertos ---- */
    { VhCuts k = vh_cuts(m); vh_side_cuts(m, &k); for (int d = 0; d < 2; d++) { vh_cutg(&k, HS_SIDE, -1, door[d].c[0].g, -.030); vh_cutg(&k, HS_SIDE, -1, win[d].c[0].g, -.016); const double a = (d ? z2 : z1) + (d ? .01 : .04), e = (d ? z1 : z0) - .05; const HsCP q[] = {{a, BELT(a) - .06, 0}, {e, BELT(e) - .06, 0}, {e, BELT(e) + .04, 0}, {a, BELT(a) + .04, 0}}; vh_cut(&k, HS_SIDE, -1, q, 4, 0); } vh_cutg(&k, HS_TOP, -1, hood.c[0].g, -.03); vh_cutg(&k, HS_TOP, -1, wind.c[0].g, -.03); vh_cutg(&k, HS_TOP, -1, roof.c[0].g, -.03); vh_rect(&k, HS_FROMF, -1, -1, sf - .02, yla - .3, 9, 0, 0); vh_rect(&k, HS_FROMR, -1, -1, sr - .02, .74, tb0, 0, 0); vh_shell(m, B, VT(VT_RING) | VT(VT_DECK), 0, &k, .021); }
    { VhCuts k = vh_cuts(m); for (int d = 0; d < 2; d++) { vh_cutg(&k, HS_SIDE, -1, door[d].c[0].g, -.030); vh_cutg(&k, HS_SIDE, -1, win[d].c[0].g, -.016); const double a = (d ? z2 : z1) + (d ? .01 : .04), e = (d ? z1 : z0) - .05; const HsCP q[] = {{a, BELT(a) - .06, 0}, {e, BELT(e) - .06, 0}, {e, BELT(e) + .04, 0}, {a, BELT(a) + .04, 0}}; vh_cut(&k, HS_SIDE, -1, q, 4, 0); } vh_cutg(&k, HS_TOP, -1, wind.c[0].g, -.03); vh_cutg(&k, HS_TOP, -1, roof.c[0].g, -.03); vh_rect(&k, HS_SIDE, 1, zro - .10, cw - .02, s->belt - .10, 9, 0, 0); HsSurf r = vh_region(m, VT(VT_RING) | VT(VT_DECK), 0, &k, 0); hs_offset(B, &r, -.030, VM_LINER, 1); hs_free(&r); HsSurf q = vh_region(m, VT(VT_RING) | VT(VT_DECK), 0, &ton, 0); hs_offset(B, &q, -.016, VM_TRIM, 1); hs_free(&q); }
    { VhCuts k = vh_cuts(m); vh_rect(&k, HS_FROMF, 1, -1, sf, yla - .30, hoody + .02, 0, -.02); HsSurf r = vh_region(m, VT(VT_RING), 0, &k, 0); hs_offset(B, &r, -.092, VM_DARK, 0); hs_free(&r); }
    vh_arches(m, B); vh_under(m, B);
    vh_wiper(m, B, .62, cw - .01, .02, cw - .05); vh_wiper(m, B, -.10, cw - .01, -.68, cw - .05);
    { GV3 n, p = vh_topp(m, 0, ap - .34, &n); (void)p; }
    /* ossos das luzes e afins */
    vh_dummy2(m, "headlight_l", "headlight_r", gv(.54, (yla + yfa) / 2, zf - .04), VZ); vh_dummy2(m, "indicator_lf", "indicator_rf", gv(.80, (yla + yfa) / 2, zf - .08), VZ); vh_dummy2(m, "taillight_l", "taillight_r", gv(.62, (tb0 + tb1) / 2, zr + .02), gv(0, 0, -1)); vh_dummy2(m, "brakelight_l", "brakelight_r", gv(.45, (tb0 + tb1) / 2, zr + .02), gv(0, 0, -1)); vh_dummy2(m, "indicator_lr", "indicator_rr", gv(.635, .60, zr - .01), gv(0, 0, -1)); vh_dummy2(m, "reversinglight_l", "reversinglight_r", gv(.50, .60, zr), gv(0, 0, -1));
    vh_dummy(m, "petrolcap", "chassis", gv(w, 1.0, a1 - .55), VX);
}
