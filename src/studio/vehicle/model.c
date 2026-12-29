/* ---------- studio/vehicle/model.c: as partes do veiculo, cada uma com o nome do osso do jogo ---------- */
typedef struct { char bone[32], parent[32]; GV3 pivot; HsSurf s; } VhPart;
typedef struct { char bone[32], parent[32]; GV3 at, dir; } VhDummy;
typedef struct { VhCar c; VhPart part[72]; int np; VhDummy dm[72]; int nd; double rx; int lod; HsPoly keep[400]; int nk; HsPoly arch[2]; int na; const HsPoly *door[2], *hood, *boot, *cowl, *green; double zb, bootx, booty; } VhModel;      /* rx: x do centro da roda; keep: poligonos dos cortes, soltos no fim; na: pontos do arco sem o fechamento; door, hood, boot, cowl, green: contornos dos vaos, para o que fica por dentro; zb: divisa das portas; bootx, booty: meia largura e beirada do porta-malas */
static HsSurf *vh_part(VhModel *m, const char *bone, const char *parent, GV3 pivot) { for (int i = 0; i < m->np; i++) if (!strcmp(m->part[i].bone, bone)) return &m->part[i].s; if (m->np >= 72) die("vehicle: too many parts"); VhPart *p = &m->part[m->np++]; memset(p, 0, sizeof *p); snprintf(p->bone, sizeof p->bone, "%s", bone); snprintf(p->parent, sizeof p->parent, "%s", parent); p->pivot = pivot; return &p->s; }
static void vh_dummy(VhModel *m, const char *bone, const char *parent, GV3 at, GV3 dir) { if (m->nd >= 72) return; VhDummy *d = &m->dm[m->nd++]; snprintf(d->bone, sizeof d->bone, "%s", bone); snprintf(d->parent, sizeof d->parent, "%s", parent); d->at = at; d->dir = dir; }
static void vh_dummy2(VhModel *m, const char *l, const char *r, GV3 at, GV3 dir) { vh_dummy(m, l, "chassis", at, dir); vh_dummy(m, r, "chassis", hs_flipx(at), hs_flipx(dir)); }
/* conjunto de cortes */
typedef struct { VhModel *m; HsCut c[24]; int n; } VhCuts;
static VhCuts vh_cuts(VhModel *m) { VhCuts k; memset(&k, 0, sizeof k); k.m = m; return k; }
static const HsPoly *vh_keep(VhModel *m, HsPoly g) { if (m->nk >= 400) die("vehicle: too many cuts"); m->keep[m->nk] = g; return &m->keep[m->nk++]; }
static void vh_cutg(VhCuts *k, int view, int keep, const HsPoly *g, double gap) { k->c[k->n++] = (HsCut){view, keep, g, gap}; }
static const HsPoly *vh_cut(VhCuts *k, int view, int keep, const HsCP *q, int n, double gap) { const HsPoly *g = vh_keep(k->m, hs_poly(q, n)); vh_cutg(k, view, keep, g, gap); return g; }
static const HsPoly *vh_rect(VhCuts *k, int view, int keep, double x0, double x1, double y0, double y1, double r, double gap) { const HsCP q[4] = {{x0, y0, r}, {x1, y0, r}, {x1, y1, r}, {x0, y1, r}}; return vh_cut(k, view, keep, q, 4, gap); }
static VhCuts vh_join(const VhCuts *a, const VhCuts *b) { VhCuts k = *a; for (int i = 0; i < b->n && k.n < 24; i++) k.c[k.n++] = b->c[i]; return k; }
/* chapa padrao: borda de 3 mm, aba de 18 mm */
static HsSheet vh_sheet(const VhModel *m, int mat) { const HsSheet o = {.003, .018, 0, 4e-4 / m->c.detail, m->c.detail > .8 ? 3 : m->c.detail > .4 ? 2 : 1, mat, -1, -1}; return o; }
static void vh_panel(VhModel *m, HsSurf *out, unsigned tags, int side, const VhCuts *k, HsSheet o) { hs_panel(out, &m->c.hull, tags, side, k->c, k->n, &o); }
static HsSurf vh_region(VhModel *m, unsigned tags, int side, const VhCuts *k, double inset) { return hs_region(&m->c.hull, tags, side, k->c, k->n, inset, 4e-4 / m->c.detail); }
/* a mesma peca dos dois lados */
static void vh_both(VhModel *m, const char *bl, const char *br, const char *pl, const char *pr, GV3 pivot, const HsSurf *s) { hs_add(vh_part(m, bl, pl, pivot), s); HsSurf r = hs_mirror(s); hs_add(vh_part(m, br, pr, hs_flipx(pivot)), &r); hs_free(&r); }
static void vh_sym(HsSurf *out, HsSurf *s) { HsSurf r = hs_mirror(s); hs_add(out, s); hs_add(out, &r); hs_free(&r); hs_free(s); *s = hs_new(); }
/* vidro com moldura preta colada: g e o contorno; o vidro comeca `frit` para dentro */
static void vh_glass(VhModel *m, HsSurf *out, unsigned tags, int side, const VhCuts *k, double frit, int mat, double lift) {
    HsSheet f = vh_sheet(m, VM_GLOSS); f.lift = lift; f.roll = .0015; f.steps = 1; f.depth = .008; HsSurf all = vh_region(m, tags, side, k, f.roll), in = hs_copy(&all); for (int i = 0; i < k->n; i++) hs_clip(&in, &k->c[i], k->c[i].gap + frit, 4e-4 / m->c.detail);
    /* a moldura e o que sobra: tudo menos o de dentro, tirado pedaco a pedaco por corte */
    HsSurf rest = hs_copy(&all); HsSheet g = f; for (int i = 0; i < k->n; i++) { HsSurf band = hs_copy(&rest); HsCut inv = k->c[i]; inv.keep = -inv.keep; hs_clip(&band, &inv, -(k->c[i].gap + frit), 4e-4 / m->c.detail); g.roll = 0; g.depth = 0; hs_sheet(out, &band, NULL, 0, 0, &g); hs_free(&band); hs_clip(&rest, &k->c[i], k->c[i].gap + frit, 4e-4 / m->c.detail); }
    HsSheet w = f; w.mat = mat; w.roll = 0; w.depth = 0; hs_sheet(out, &in, NULL, 0, 0, &w); HsSheet rim = f; HsSurf edge = hs_new(); hs_sheet(&edge, &all, k->c, k->n, f.roll, &rim); /* so a borda e a aba do contorno */ edge.nt = edge.nt; { int j = 0; for (int i = all.nt; i < edge.nt; i++) { memcpy(edge.t[j], edge.t[i], sizeof *edge.t); edge.mat[j] = edge.mat[i]; edge.tag[j++] = edge.tag[i]; } edge.nt = j; hs_compact(&edge); } hs_add(out, &edge); hs_free(&edge);
    hs_free(&all); hs_free(&in); hs_free(&rest);
}
static double vh_basex(void *u, double z, double y) { const VhCar *c = u; GV3 p; static __thread double last; if (vh_side(c, z, y, &p, NULL) && p.x > .4 * c->s.W / 2) last = p.x; else last = .96 * c->s.W / 2; return last; }
static GV3 vh_frontp(const VhModel *m, double x, double y, GV3 *n) { GV3 p; if (!vh_hit(&m->c, gv(x, y, 9), gv(0, 0, -1), &p, n)) { p = gv(x, y, m->c.zf); if (n) *n = gv(0, 0, 1); } return p; }
static GV3 vh_rearp(const VhModel *m, double x, double y, GV3 *n) { GV3 p; if (!vh_hit(&m->c, gv(x, y, -9), gv(0, 0, 1), &p, n)) { p = gv(x, y, m->c.zr); if (n) *n = gv(0, 0, -1); } return p; }
static GV3 vh_topp(const VhModel *m, double x, double z, GV3 *n) { GV3 p; if (!vh_hit(&m->c, gv(x, 9, z), gv(0, -1, 0), &p, n)) { p = gv(x, 1, z); if (n) *n = gv(0, 1, 0); } return p; }
