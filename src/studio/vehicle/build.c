/* ---------- studio/vehicle/build.c: do pedido as partes prontas ---------- */
static void vh_mats(const VhSpec *s, VhMat *m) {
#define M_(id, nm, kl, r, g, b, me, ro, co, cr, em, tr) m[id] = (VhMat){{(float)(r), (float)(g), (float)(b)}, (float)(me), (float)(ro), (float)(co), (float)(cr), (float)(em), (float)(tr), 0, 0, 0, nm, kl}
    M_(VM_PAINT, "paint", "carpaint", s->paint[0], s->paint[1], s->paint[2], s->metallic, s->rough, s->coat, s->coat_rough, 0, 0); m[VM_PAINT].flake = (float)s->flake; m[VM_PAINT].tex = s->decal != VD_NONE;
    M_(VM_JAMB, "paint_inner", "carpaint", s->paint[0] * .8, s->paint[1] * .8, s->paint[2] * .8, s->metallic * .5, .5, .3, .2, 0, 0); M_(VM_TRIM, "trim", "plastic", s->trimc[0], s->trimc[1], s->trimc[2], 0, .56, 0, .1, 0, 0); M_(VM_GLOSS, "gloss_black", "plastic", .006, .006, .0065, 0, .16, 1, .03, 0, 0);
    const double t = 1 - s->tint; M_(VM_GLASS, "glass", "glass", .10 + .85 * t, .105 + .85 * t, .11 + .84 * t, 0, .02, 0, .02, 0, 1); M_(VM_TINT, "glass_dark", "glass", .018, .019, .021, 0, .05, 1, .02, 0, 0); M_(VM_CHROME, "chrome", "metal", .62, .63, .65, 1, .10, 0, 0, 0, 0); M_(VM_RIM, "rim", "metal", s->rimc[0], s->rimc[1], s->rimc[2], .85, .32, .6, .06, 0, 0);
    M_(VM_RUBBER, "tyre", "rubber", .016, .016, .017, 0, .72, 0, 0, 0, 0); M_(VM_LENS, "lens", "glass", .93, .94, .95, 0, .02, 0, 0, 0, 1); M_(VM_LED, "light_white", "light", .95, .97, 1, 0, .4, 0, 0, s->lights ? 5.5 : .6, 0); M_(VM_REDLENS, "lens_red", "glass", .62, .03, .025, 0, .02, 0, 0, 0, 1); M_(VM_RED, "light_red", "light", 1, .035, .02, 0, .4, 0, 0, s->lights ? 5 : .5, 0); M_(VM_AMBER, "light_amber", "light", 1, .30, .02, 0, .25, 1, .05, s->lights ? 1.1 : .25, 0);
    M_(VM_DISC, "brake_disc", "metal", .40, .39, .38, 1, .34, 0, 0, 0, 0); M_(VM_CALIPER, "caliper", "metal", s->calc[0], s->calc[1], s->calc[2], .1, .35, .8, .08, 0, 0); M_(VM_SEAT, "upholstery", "leather", s->seatc[0], s->seatc[1], s->seatc[2], 0, .55, 0, 0, 0, 0); M_(VM_CARPET, "carpet", "cloth", .014, .014, .015, 0, .95, 0, 0, 0, 0); M_(VM_DARK, "underbody", "metal", .010, .010, .011, 0, .8, 0, 0, 0, 0);
    M_(VM_MIRROR, "mirror", "glass", .85, .86, .88, 1, .03, 0, 0, 0, 0); M_(VM_PLATE, "plate", "metal", .62, .62, .60, 0, .45, .4, .1, 0, 0); M_(VM_SCREEN, "screen", "glass", .02, .05, .09, 0, .15, 1, .03, .9, 0);
#undef M_
}
static void vh_conventional(VhModel *m);
static VhModel *vh_build(const VhSpec *s, double detail) {
    VhModel *m = xalloc(1, sizeof *m); m->c.s = *s; m->c.detail = detail; vh_hull(&m->c); m->rx = s->W / 2 - s->tw / 2 - (s->body == VB_WEDGE ? .005 : s->body == VB_PICKUP ? .012 : .026);
    vh_arch_poly(m); vh_part(m, "bodyshell", "chassis", gv(0, 0, 0)); if (s->body == VB_WEDGE) vh_wedge(m); else vh_conventional(m);
    static const char *const W[4] = {"wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"}, *const H[4] = {"hub_lf", "hub_rf", "hub_lr", "hub_rr"}; HsSurf w = hs_new(), b = hs_new(); vh_tyre(&w, s, detail); vh_rim(&w, s, detail); if (detail > .3) vh_brake(&b, s, detail); HsSurf wr = hs_mirror(&w), br = hs_mirror(&b);
    for (int i = 0; i < 4; i++) { const GV3 p = gv(i & 1 ? -m->rx : m->rx, s->R, m->c.ax[i >> 1]); hs_turned(vh_part(m, W[i], "chassis", p), i & 1 ? &wr : &w, hs_at_xf(p.x, p.y, p.z)); if (b.nt) hs_turned(vh_part(m, H[i], "chassis", p), i & 1 ? &br : &b, hs_at_xf(p.x, p.y, p.z)); }
    hs_free(&w); hs_free(&b); hs_free(&wr); hs_free(&br); return m;
}
static void vh_free(VhModel *m) { if (!m) return; for (int i = 0; i < m->np; i++) hs_free(&m->part[i].s); for (int i = 0; i < m->nk; i++) free(m->keep[i].p); for (int a = 0; a < 2; a++) free(m->arch[a].p); hs_free(&m->c.hull); geo_bvh_free(m->c.bvh); free(m->c.deck.p); free(m->c.roof.p); free(m->c.plan.p); free(m->c.railx.p); free(m->c.un); free(m); }
static void vh_interior(VhModel *m) { GV3 p, d; HsSurf *o = vh_part(m, "interior", "chassis", gv(0, 0, 0)); vh_cabin(m, o, &p, &d); }
