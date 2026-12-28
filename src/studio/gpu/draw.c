/* ---------- studio/gpu/draw.c: o quadro inteiro na placa (docs/studio/renderer.md) ----------
 * escolha de clusters -> triangulos (quem cobre cada pixel) -> sombras -> luz -> pele -> fios -> soma. A imagem final e a media de
 * varios quadros deslocados uma fracao de pixel: bordas, penumbra e pele ficam lisas sem borrar. */
typedef struct {
    SgMesh m; SgTexSet tx; SvBuf fb, vb, ib, cb, mb, sc, vis, arg, late, hz, solid, skin, depth, want, hair, hzd, acc, salb; SvImg vimg, dimg, simg; SvPipe pvis, psun; SgHairG h[3]; int nh; SgBin bin; int hl, hw, hh; uint32_t tris, seen, latec, lodn; SgFrame f;
} SgCard;
typedef struct { float headc[4], headr[4], scalp[4], eye[2][4], iris[4]; } SgScene;
static void sg_card_free(SgCard *c) {
    SvBuf *b[] = {&c->fb, &c->vb, &c->ib, &c->cb, &c->mb, &c->sc, &c->vis, &c->arg, &c->late, &c->hz, &c->solid, &c->skin, &c->depth, &c->want, &c->hair, &c->hzd, &c->acc, &c->salb}; if (SV.dev) { SV.DeviceWaitIdle(SV.dev); for (size_t i = 0; i < sizeof b / sizeof *b; i++) sv_free(b[i]); sv_img_free(&c->vimg); sv_img_free(&c->dimg); sv_img_free(&c->simg); sv_pipe_free(&c->pvis); sv_pipe_free(&c->psun); for (int i = c->nh; i-- > 0;) sg_hairg_free(&c->h[i]); sg_bin_free(&c->bin); sg_tex_free(&c->tx); }
    sg_mesh_free(&c->m); memset(c, 0, sizeof *c);
}
/* nivel do penteado: longe, menos fios e mais largos; a camada visivel continua em curvas */
static void sg_hair_lod(SgFrame *f, const SgGroom *g) {
    const VwV3 e = vw_v3(f->eye[0], f->eye[1], f->eye[2]), p = vw_v3(g->s[0].root[0], g->s[0].root[1], g->s[0].root[2]); const float w = 2 * g->st.rad * f->F[3] / fmaxf(vw3_len(vw3_sub(e, p)), .05f), k = vw_clampf(w / .05f, .03f, 1); f->ns = (int)((float)g->ns * k); if (f->ns < 1) f->ns = 1; f->wscale = (float)g->ns / (float)f->ns;
}
static int sg_card_make(SgCard *c, SgHair *h, const SgShot *s, int lod) {
    memset(c, 0, sizeof *c); c->f = h[0].f; const int w = c->f.w, H = c->f.h; const size_t N = (size_t)w * H; const double t = sg_now(); c->tx.budget = SV.soft ? (size_t)8 << 30 : (size_t)(SV.vram * 3 / 4);
    c->nh = s->ng; for (int i = 0; i < s->ng; i++) { SgFrame *f = &h[i].f; f->flags = 0; sg_hair_lod(f, &s->g[i]); if (!i) sg_frame_z(f); else { float a = 1e9f, b = 0; for (int k = 0; k < s->g[i].ng * SG_GP; k++) { const float *p = s->g[i].gp[k]; float q[3]; sg_project(f, vw_v3(p[0], p[1], p[2]), q); a = fminf(a, q[2]); b = fmaxf(b, q[2]); } f->zn = fmaxf(a - .002f, .02f); f->zf = b + .002f; } if (!sg_hairg_make(&c->h[i], &s->g[i], i ? NULL : &s->sdf, f, h[0].vol.body, NULL, i ? &c->h[0] : NULL)) return 0; if (!i && s->rest && !sg_hairg_sim(&c->h[0], (const float (*)[4])s->rest, &s->sim)) return 0; }
    sg_mesh_char(&c->m, &s->c, &h[0].mass, &c->tx, lod); if (SV.fail) return 0; const SgMesh *m = &c->m; fprintf(stderr, "mesh %d vertices, %d clusters (%d at full detail) in %d levels, %d textures: %.1f s\n", m->nv, m->nc, m->leaf, m->levels, c->tx.n, sg_now() - t);
    c->vb = sv_buf_with(m->v, (size_t)m->nv * sizeof *m->v); c->ib = sv_buf_with(m->ix, m->ni * 4); c->cb = sv_buf_with(m->c, (size_t)m->nc * sizeof *m->c); c->mb = sv_buf_with(m->m, (size_t)m->nm * sizeof *m->m); c->fb = sv_buf(sizeof(SgFrame), 0); c->vis = sv_buf((size_t)m->nc * 4, 0); c->late = sv_buf((size_t)m->nc * 4, 0); c->arg = sv_buf(64, 0);
    { SgScene q; memset(&q, 0, sizeof q); const VwV3 a = s->c.head.c, r = s->c.head.r, k = s->c.skin; const float x[3][4] = {{a.x, a.y, a.z, (float)s->c.on}, {r.x, r.y, r.z, 0}, {k.x, k.y, k.z, 0}}; memcpy(q.headc, x, sizeof x); for (int i = 0; i < 2; i++) { const SgEye *e = &s->c.eye[i]; q.eye[i][0] = e->c.x; q.eye[i][1] = e->c.y; q.eye[i][2] = e->c.z; q.eye[i][3] = e->r; } q.iris[2] = 1; q.iris[3] = .445f; c->sc = sv_buf_with(&q, sizeof q); }
    c->hw = (w + 1) / 2; c->hh = (H + 1) / 2; size_t nz = 0; for (int a = c->hw, b = c->hh;; a = (a + 1) / 2, b = (b + 1) / 2) { nz += (size_t)a * b; c->hl++; if (a == 1 && b == 1) break; }
    c->hz = sv_buf(nz * 4, 0); c->solid = sv_buf(N * 16, 0); c->skin = sv_buf(N * 16, 0); c->hair = sv_buf(N * 16, 0); c->acc = sv_buf(N * 16, 0); c->depth = sv_buf(N * 4, 0); c->hzd = sv_buf(N * 4, 0); c->salb = sv_buf(N * 4, 0); c->want = sv_buf((size_t)(c->tx.n + 1) * 8, 0);
    c->vimg = sv_img(w, H, 1, VK_FORMAT_R32G32_UINT); c->dimg = sv_img(w, H, 1, VK_FORMAT_D32_SFLOAT); c->simg = sv_img(SG_SUN_N, SG_SUN_N, 1, VK_FORMAT_D32_SFLOAT);
    c->pvis = sv_gfx("triangles", sgs_vis_vert, sizeof sgs_vis_vert, sgs_vis_frag, sizeof sgs_vis_frag, VK_FORMAT_R32G32_UINT, VK_COMPARE_OP_GREATER, 0, 0, 0); c->psun = sv_gfx("shadow map", sgs_vis_vert, sizeof sgs_vis_vert, NULL, 0, 0, VK_COMPARE_OP_GREATER, 0, 0, 0);
    return sg_bin_make(&c->bin, w, H, 32u << 20) && !SV.fail && sv_cut();
}
static void sg_card_cull(SgCard *c, int pass, int light, float tau, int hl) {
    const struct { uint32_t n; int pass, light, hw, hh, hl; float tau, texel; } pc = {(uint32_t)c->m.nc, pass, light, c->hw, c->hh, hl, tau, 0}; const SvBuf b[] = {c->fb, c->cb, c->vis, c->arg, c->late, c->hz};
    if (!pass) { const uint32_t a[16] = {SG_CT * 3}; sv_put(c->arg, 0, a, sizeof a); } else { sv_fill(c->arg, 4, 4, 0); if (SV.rec) sv_sync(); }
    sv_run(SGP.cull, b, 6, NULL, 0, &pc, sizeof pc, sg_grp(c->m.nc, 64), 1, 1);
}
static void sg_card_tris(SgCard *c, SvPipe p, SvImg *col, SvImg *dep, int light, int clear) { const struct { int light; float zn; } pc = {light, .02f}; const SvBuf b[] = {c->fb, c->cb, c->vis, c->vb, c->ib, c->mb}; if (sv_pass(col, dep, clear, 0)) { sv_draw_ind(p, b, 6, &pc, sizeof pc, c->arg, 0, 1); sv_pass_end(p.name); } }
static void sg_card_hzb(SgCard *c) {
    int src = -1, sw = c->f.w, sh = c->f.h, dst = 0, dw = c->hw, dh = c->hh; for (int l = 0; l < c->hl; l++) { const struct { int src, sw, sh, dst, dw, dh; float zn; } pc = {src, sw, sh, dst, dw, dh, .02f}; sv_run(SGP.hzb, &c->hz, 1, &c->dimg.v, 1, &pc, sizeof pc, sg_grp(dw, 8), sg_grp(dh, 8), 1); src = dst; dst += dw * dh; sw = dw; sh = dh; dw = (dw + 1) / 2; dh = (dh + 1) / 2; }
}
/* sombras e cabelo: uma vez por pose */
static int sg_card_prepare(SgCard *c, float tau) {
    if (!sv_put(c->fb, 0, &c->f, sizeof c->f)) return 0; const int sn[4] = {SG_SUN_N, 0, 0, 0}; sv_free(&c->h[0].sun); c->h[0].sun = sv_buf(16 + (size_t)SG_SUN_N * SG_SUN_N * 4 * SG_NLIGHT, 0); sv_put(c->h[0].sun, 0, sn, 16); for (int i = 1; i < c->nh; i++) c->h[i].sun = c->h[0].sun;
    for (int l = 0; l < c->f.nlight; l++) { sg_card_cull(c, 0, l, tau, 0); sg_card_tris(c, c->psun, NULL, &c->simg, l, 1); const SvBuf b[] = {c->fb, c->h[0].sun}; sv_run(SGP.suncopy, b, 2, &c->simg.v, 1, &l, 4, SG_SUN_N / 8, SG_SUN_N / 8, 1); if (!sv_cut()) return 0; }
    for (int i = 0; i < c->nh; i++) sv_put(c->h[i].fb, 0, &c->h[i].f, sizeof(SgFrame));
    for (int i = 0; i < c->nh; i++) { sg_hairg_expand(&c->h[i]); if (!i) sg_hairg_light(&c->h[0]); } for (int i = 0; i < c->nh; i++) sg_hairg_shade(&c->h[i]); return sv_cut();
}
static float sg_halton(int i, int b) { float f = 1, r = 0; for (; i > 0; i /= b) { f /= (float)b; r += f * (float)(i % b); } return r; }
static int sg_card_frame(SgCard *c, int k, int clear, float tau, int show, int occl) {
    const float jx = sg_halton(k + 1, 2) - .5f, jy = sg_halton(k + 1, 3) - .5f; SgFrame f = c->f; f.R[3] += jx; f.U[3] += jy; sv_put(c->fb, 0, &f, sizeof f); for (int i = 0; i < c->nh; i++) { SgFrame q = c->h[i].f; q.R[3] += jx; q.U[3] += jy; sv_put(c->h[i].fb, 0, &q, sizeof q); }
    sg_card_cull(c, 0, -1, tau, occl && k ? c->hl : 0); sg_card_tris(c, c->pvis, &c->vimg, &c->dimg, -1, 1); sg_card_hzb(c); sg_card_cull(c, 1, -1, tau, c->hl); sg_card_tris(c, c->pvis, &c->vimg, &c->dimg, -1, 0); sg_card_hzb(c); if (!sv_cut()) return 0;
    if (!k) { sv_fill(c->want, 0, c->want.n, 0xffffffffu); if (SV.rec) sv_sync(); }
    const int band = 256; for (int y = 0; y < f.h; y += band) { const struct { uint32_t frame; int y0, taps, show; } pc = {(uint32_t)k, y, 6, show}; const int rows = f.h - y < band ? f.h - y : band; const SvBuf b[] = {c->fb, c->cb, c->h[0].z, c->h[0].l, c->h[0].dir, c->h[0].body, c->vb, c->ib, c->h[0].sun, c->mb, c->solid, c->skin, c->depth, c->want, c->sc, c->salb}; sv_run(SGP.surface, b, 16, &c->vimg.v, 1, &pc, sizeof pc, sg_grp(f.w, 8), sg_grp(rows, 8), 1); if (!sv_cut()) return 0; }
    { const struct { uint32_t frame; int taps; float mfp; } pc = {(uint32_t)k, 16, .60f}; const SvBuf b[] = {c->fb, c->solid, c->skin, c->depth, c->salb}; sv_run(SGP.sss, b, 5, NULL, 0, &pc, sizeof pc, sg_grp(f.w, 8), sg_grp(f.h, 8), 1); }
    /* fios: vidro limpo (cor 0, passagem 1) */
    { const SvBuf b[] = {c->hair}; const int n = f.w * f.h; sv_run(SGP.clear, b, 1, NULL, 0, &n, 4, sg_grp(n, 256), 1, 1); }
    for (int i = 0; i < c->nh && show != 3 && show != 4 && show != 5; i++) { sg_hairg_draw(&c->h[i], &c->bin, c->depth, c->hair, c->hzd); if (!sv_cut()) return 0; }
    { const int pc[2] = {clear, show == 2}; const SvBuf b[] = {c->fb, c->solid, c->hair, c->acc}; sv_run(SGP.accum, b, 4, NULL, 0, pc, 8, sg_grp(f.w, 8), sg_grp(f.h, 8), 1); } return sv_cut();
}
static int sg_card_feed(SgCard *c) {      /* sobe os niveis de textura que o quadro pediu */
    if (!c->tx.n) return 0; uint32_t *w = xalloc((size_t)c->tx.n * 2 + 2, 4), *k = xalloc((size_t)c->tx.n, 4); int n = 0; if (sv_get(c->want, 0, w, (size_t)c->tx.n * 8)) { for (int i = 0; i < c->tx.n; i++) { if (w[i * 2] == 0xffffffffu) { k[i] = w[i * 2]; continue; } const VwTex *t = c->tx.t[i].t; const float l = (float)w[i * 2] / 16 - 24 + log2f((float)(t->w > t->h ? t->w : t->h)); k[i] = (uint32_t)(fmaxf(l, 0) * 16); } n = sg_tex_feed(&c->tx, k); } free(w); free(k); return n;
}
static int sg_draw_card(SgHair *h, const SgShot *s, const SgOpt *o) {
    if (!sv_open() || !sg_pipes_open()) { fprintf(stderr, "error: %s\n", SV.err); sg_pipes_close(); sv_close(); return 1; } SgCard c; int ok = sg_card_make(&c, h, s, o->lod); fprintf(stderr, "card: %s, %d of %d strands drawn, %.1fx wider\n", SV.name, h[0].f.ns, s->g[0].ns, h[0].f.wscale); const int W = o->w, H = o->h; double t = sg_now();
    ok = ok && sg_card_prepare(&c, o->tau); if (ok) { SV.nprof = 0; ok = sg_card_frame(&c, 0, 1, o->tau, o->show, 0); const int n = ok ? sg_card_feed(&c) : 0; size_t tb = 0; for (int i = 0; i < c.tx.n; i++) tb += c.tx.t[i].im.bytes; if (ok) fprintf(stderr, "textures: %d grew, %zu MB on the card\n", n, tb >> 20); }
    SV.nprof = 0; SV.ms_max = 0; c.bin.segs = 0; const double t1 = sg_now(); for (int k = 0; ok && k < o->frames; k++) ok = sg_card_frame(&c, k, !k, o->tau, o->show, 1); uint32_t a[16] = {0}; ok = ok && sv_get(c.arg, 0, a, sizeof a); const double t2 = sg_now();
    float *px = xalloc((size_t)W * H * 4, 4); ok = ok && sv_get(c.acc, 0, px, (size_t)W * H * 16); if (ok) {
        sv_prof(stderr); fprintf(stderr, "%d clusters chosen, %d drawn (%d in the second pass), %d triangles, %u hair segments; prepare %.0f ms, %.0f ms a frame\n", (int)a[11], (int)a[9], (int)a[10], (int)a[8], c.bin.segs / (uint32_t)o->frames, (t1 - t) * 1e3, (t2 - t1) * 1e3 / o->frames);
        uint8_t *im = xalloc((size_t)W * H, 4); for (int i = 0; i < W * H; i++) { const float *v = px + i * 4L, e = (o->show >= 2 && o->show <= 4 ? 1.f : c.f.sky[3]) / v[3], r = (sg_rnd((uint32_t)(i % W) * 7919u, (uint32_t)(i / W)) - .5f) / 255; for (int q = 0; q < 3; q++) im[i * 4L + q] = o->show >= 2 && o->show <= 4 ? sg_srgb(v[q] * e, 0) : sg_srgb(sg_film(v[q] * e), r); im[i * 4L + 3] = 255; } ok = rgba_png_write(o->out, im, W, H); free(im);
    } else fprintf(stderr, "error: %s\n", SV.err); free(px); sg_card_free(&c); sg_pipes_close(); sv_close(); return !ok;
}
