/* ---------- studio/vehicle/wheel.c: pneu com blocos, aro com raios, disco e pinca. Eixo da roda = X local, +X para fora ---------- */
static GeoXf vh_wxf(void) { return hs_xf(gv(0, 0, 0), gv(0, 0, 1), gv(1, 0, 0), gv(0, 1, 0)); }      /* Y do perfil girado -> X */
static void vh_tyre(HsSurf *o, const VhSpec *s, double detail) {
    const double R = s->R, r = s->rim, w = s->tw / 2, d = .0085, sh = .018 + .012 * (s->flare != 0); const int seg = detail > .8 ? 84 : detail > .4 ? 40 : 16;
    /* parede lateral com aneis em relevo, ombro e fundo da banda */
    const double sw = R - r; const GV2 p[] = {{r - .004, -w * .86}, {r + .010, -w * .93}, {r + .3 * sw, -w * 1.02}, {r + .55 * sw, -w * 1.03}, {R - sh * 1.5, -w * .99}, {R - d - .006, -w * .88}, {R - d, -w * .76}, {R - d + .001, 0}, {R - d, w * .76}, {R - d - .006, w * .88}, {R - sh * 1.5, w * .985},
        {R - sh * 1.5 - .004, w * .985}, {R - sh * 1.5 - .006, w * 1.0}, {r + .58 * sw, w * 1.03}, {r + .57 * sw, w * 1.045}, {r + .54 * sw, w * 1.045}, {r + .53 * sw, w * 1.03}, {r + .26 * sw, w * 1.02}, {r + .25 * sw, w * 1.035}, {r + .22 * sw, w * 1.035}, {r + .20 * sw, w * 1.0}, {r + .012, w * .93}, {r - .004, w * .86}};
    GV2 q[24]; const int n = sizeof p / sizeof *p; for (int i = 0; i < n; i++) q[i] = p[i]; if (detail < .4) { const GV2 z[] = {{r, -w * .9}, {r + .5 * sw, -w * 1.02}, {R - sh, -w * .97}, {R, -w * .78}, {R, w * .78}, {R - sh, w * .97}, {r + .5 * sw, w * 1.02}, {r, w * .9}}; hs_lathe(o, vh_wxf(), z, 8, seg, VM_RUBBER, 50); return; }
    hs_lathe(o, vh_wxf(), q, n, seg, VM_RUBBER, 38);
    /* blocos da banda: cada um e uma caixa curva com arestas quebradas; fileiras deslocadas, ombro que desce pela lateral */
    const int off = s->flare != 0, rows = off ? 5 : 5, nb = detail > .8 ? (off ? 46 : 60) : 26; const double B[6][2] = {{-1, -.62}, {-.55, -.21}, {-.15, .15}, {.21, .55}, {.62, 1}}; HsSurf t = hs_new();
    for (int row = 0; row < rows; row++) for (int k = 0; k < nb; k++) {
        const double ph = (k + (row % 2 ? .5 : 0) + (row == 2 ? .25 : 0)) * 2 * GEO_PI / nb, pitch = 2 * GEO_PI / nb, fill = off ? .80 : .88, skew = (row == 0 || row == 4 ? 0 : row == 1 ? 1 : row == 3 ? -1 : .4) * pitch * .32; const int shd = row == 0 || row == 4; const int na = 3; int id[2][4][4];
        for (int l = 0; l < 2; l++) for (int i = 0; i <= na; i++) for (int j = 0; j < 4; j++) {      /* l 0 = pe, 1 = topo; j atravessa: chanfro, meio, meio, chanfro */
            static const double J[4] = {0, .09, .91, 1}; const double u = hs_mix(B[row][0], B[row][1], J[j]) * w * .97, bev = (j == 0 || j == 3 || i == 0 || i == na) ? .0022 : 0, a = ph + ((double)i / na - .5) * pitch * fill + skew * (J[j] - .5) * 2; double rad = l ? R - bev : R - d - .003, x = u; const double au = fabs(u) / w;
            if (shd && au > .80) { const double g = (au - .80) / .17; rad -= sh * .95 * g * g; x = (u > 0 ? 1 : -1) * w * hs_mix(.80, 1.012, g); if (!l) { x *= .965; rad -= .004; } }
            id[l][i][j] = hs_v(&t, gv(x, rad * cos(a), rad * sin(a)), gv(0, 1, 0), 0, 0);
        }
        for (int i = 0; i < na; i++) for (int j = 0; j < 3; j++) hs_quad(&t, id[1][i][j], id[1][i + 1][j], id[1][i + 1][j + 1], id[1][i][j + 1], VM_RUBBER, 0);
        for (int i = 0; i < na; i++) { hs_quad(&t, id[0][i][0], id[0][i + 1][0], id[1][i + 1][0], id[1][i][0], VM_RUBBER, 0); hs_quad(&t, id[0][i + 1][3], id[0][i][3], id[1][i][3], id[1][i + 1][3], VM_RUBBER, 0); }
        for (int j = 0; j < 3; j++) { hs_quad(&t, id[0][0][j + 1], id[0][0][j], id[1][0][j], id[1][0][j + 1], VM_RUBBER, 0); hs_quad(&t, id[0][na][j], id[0][na][j + 1], id[1][na][j + 1], id[1][na][j], VM_RUBBER, 0); }
    }
    GeoMesh *g = geo_new(); for (int i = 0; i < t.nv; i++) geo_vert(g, t.p[i]); for (int i = 0; i < t.nt; i++) geo_tri(g, t.t[i][0], t.t[i][1], t.t[i][2], 0); if (geo_volume(g) < 0) geo_flip(g); hs_put(o, g, geo_xf_id(), VM_RUBBER, 48); hs_free(&t);
}
static void vh_rim(HsSurf *o, const VhSpec *s, double detail) {
    const double r = s->rim, w = s->tw / 2, face = w * .78; const int seg = detail > .8 ? 72 : detail > .4 ? 32 : 14;
    const GV2 p[] = {{r - .016, -w * .90}, {r + .009, -w * .93}, {r + .012, -w * .88}, {r - .004, -w * .82}, {r - .012, -w * .60}, {r - .030, -w * .35}, {r - .030, w * .30}, {r - .014, w * .62}, {r - .010, w * .80}, {r + .010, w * .885}, {r + .011, w * .935}, {r + .003, w * .955}, {r - .010, w * .935}, {r - .017, w * .86}, {r - .020, w * .70}, {r - .036, w * .30}, {r - .036, -w * .86}, {r - .016, -w * .90}};
    hs_lathe(o, vh_wxf(), p, sizeof p / sizeof *p, seg, VM_RIM, 45);
    if (detail < .3) { const GV2 q[] = {{r - .02, w * .7}, {.05, face}, {0, face}}; hs_lathe(o, vh_wxf(), q, 3, seg, VM_RIM, 30); return; }
    /* raios: secao com chanfro que afina para o aro; estilo picape: laminas facetadas; os outros: gemeos */
    const int blade = s->body == VB_WEDGE; const double hub = blade ? .070 : .060, re = r - .017; const int ns = s->spokes, tw = s->twin ? 2 : 1, st = 7;
    for (int k = 0; k < ns; k++) for (int t = 0; t < tw; t++) {
        const double a0 = 2 * GEO_PI * k / ns, da = tw == 2 ? (t ? 1 : -1) * GEO_PI / ns * .36 : 0; GeoMesh *g = geo_new();
        for (int i = 0; i <= st; i++) {
            const double f = (double)i / st, rad = hs_mix(hub * .75, re + .004, f), an = a0 + da * (.25 + .75 * f) + (blade ? .10 * f * f : 0), hw = blade ? hs_mix(.022, .062, pow(f, 1.2)) * (r / .26) : hs_mix(tw == 2 ? .013 : .020, tw == 2 ? .0115 : .0125, f) * (r / .23), x = face - .010 - .030 * sin(GEO_PI * .5 * (1 - f)) * (blade ? .3 : -.35) - (blade ? .012 : .020) * f * f, dep = hs_mix(.045, .022, f), top = .32 * hw;
            const GV3 R = gv(0, cos(an), sin(an)), T = gv(0, -sin(an), cos(an)); const double sk = blade ? .55 : 0; const double Q[6][2] = {{-hw, -dep}, {-hw, -.006}, {-top - (blade ? .3 * hw : 0), .0 + sk * .006}, {top * (blade ? .2 : 1), .0 + sk * .012}, {hw, -.006 - sk * .012}, {hw, -dep}};
            for (int q = 0; q < 6; q++) { GV3 P = gv_mad(gv_mul(R, rad), T, Q[q][0]); P.x = x + Q[q][1]; geo_vert(g, P); }
        }
        for (int i = 0; i < st; i++) for (int q = 0; q < 6; q++) { const int q1 = (q + 1) % 6; geo_quad(g, i * 6 + q, i * 6 + q1, (i + 1) * 6 + q1, (i + 1) * 6 + q, 0); }
        for (int e = 0; e < 2; e++) for (int q = 1; q < 5; q++) { const int b = e ? st * 6 : 0; if (e) geo_tri(g, b, b + q, b + q + 1, 0); else geo_tri(g, b, b + q + 1, b + q, 0); }
        if (geo_volume(g) < 0) geo_flip(g); hs_put(o, g, geo_xf_id(), VM_RIM, 32);
    }
    const GV2 h[] = {{hub + .020, -.03}, {hub + .018, face - .020}, {hub + .006, face - .004}, {hub * .62, face - .001}, {hub * .58, face + .004}, {hub * .52, face + .006}, {0, face + .007}}; hs_lathe(o, vh_wxf(), h, 7, detail > .8 ? 40 : 18, VM_RIM, 28);
    if (detail > .4) { for (int k = 0; k < 5; k++) { const double a = 2 * GEO_PI * (k + .5) / 5; hs_cyl(o, gv(face - .016, .050 * cos(a) * hub / .055, .050 * sin(a) * hub / .055), gv(1, 0, 0), .0085, .016, .002, 6, VM_CHROME); } hs_cyl(o, gv(w * .84, (r - .022) * cos(.2), (r - .022) * sin(.2)), gv(.8, -.5, -.1), .004, .032, .001, 8, VM_TRIM); }
}
static void vh_brake(HsSurf *o, const VhSpec *s, double detail) {      /* disco ventilado furado e pinca */
    const double rd = s->rim * .80; const int seg = detail > .8 ? 56 : 24; const GV2 p[] = {{.045, -.004}, {rd * .56, -.004}, {rd * .58, .006}, {rd, .006}, {rd, .016}, {rd - .001, .016}, {rd - .001, .024}, {rd, .024}, {rd, .034}, {rd * .60, .034}, {rd * .57, .026}, {rd * .55, .052}, {.045, .054}, {0, .054}}; GeoXf x = vh_wxf(); x.m[3] = -.010; hs_lathe(o, x, p, sizeof p / sizeof *p, seg, VM_DISC, 35);
    if (detail > .8) for (int k = 0; k < 36; k++) { const double a = 2 * GEO_PI * k / 36, r = rd * (.68 + .11 * (k % 3)); hs_cyl(o, gv(.0236, r * cos(a), r * sin(a)), gv(1, 0, 0), .0045, .0008, .0002, 8, VM_DARK); }
    HsRib r[7]; const double a0 = 1.05; for (int i = 0; i < 7; i++) { const double f = i / 6., a = a0 + (f - .5) * 1.05, e = i == 0 || i == 6 ? .72 : 1; r[i] = (HsRib){gv(.012, rd * .86 * cos(a), rd * .86 * sin(a)), gv(1, 0, 0), gv(0, cos(a), sin(a)), .047 * e, rd * .225 * e, 5}; } hs_ribs(o, r, 7, 16, VM_CALIPER, 40);
}
/* roda de longe: torneada com poucos gomos, em vez de simplificar a boa (que perde a forma) */
static void vh_far_wheel(HsSurf *o, const VhSpec *s, int seg) {
    const double R = s->R, w = s->tw / 2, r = s->rim; const GeoXf X = vh_wxf();
    const GV2 ty[] = {{r, -w * .86}, {hs_mix(r, R, .5), -w}, {R * .97, -w * .86}, {R, -w * .5}, {R, w * .5}, {R * .97, w * .86}, {hs_mix(r, R, .5), w}, {r, w * .86}}; hs_lathe(o, X, ty, 8, seg, VM_RUBBER, 50);
    const GV2 lip[] = {{r, w * .86}, {r * .90, w * .80}, {r * .88, w * .30}}; hs_lathe(o, X, lip, 3, seg, VM_RIM, 40); const GV2 in[] = {{r * .88, w * .30}, {0, w * .30}}; hs_lathe(o, X, in, 2, seg, VM_DARK, 40); const GV2 back[] = {{0, -w * .80}, {r, -w * .86}}; hs_lathe(o, X, back, 2, seg, VM_DARK, 40);
    if (seg >= 14) { for (int i = 0; i < s->spokes; i++) { const double a = 2 * GEO_PI * i / s->spokes; const GV3 u = gv(0, cos(a), sin(a)), t = gv(0, -sin(a), cos(a)), c = gv_mad(gv(w * .62, 0, 0), u, r * .50); const double hw = r * (s->spokes > 7 ? .055 : .085), hl = r * .42; const int b = o->nv; for (int k = 0; k < 4; k++) hs_v(o, gv_mad(gv_mad(c, u, k & 1 ? hl : -hl), t, k & 2 ? hw : -hw), gv(1, 0, 0), 0, 0); hs_quad(o, b, b + 1, b + 3, b + 2, VM_RIM, 0); } const GV2 hub[] = {{r * .24, w * .56}, {r * .20, w * .68}, {0, w * .68}}; hs_lathe(o, X, hub, 3, seg / 2, VM_RIM, 40); }
}
