/* ---------- studio/gpu/hair.c: o cabelo na placa (docs/studio/hair.md) ----------
 * guias -> fios -> densidade -> mapas de opacidade -> cor por ponto -> ladrilhos -> imagem. Cada passo em pedacos com envio proprio. */
#include "studio/gpu/spv.inc"
#define SG_PIPES(X) X(expand) X(voldep) X(volsweep) X(dom) X(hairshade) X(hairbin) X(scan) X(hairtiles) X(hairraster) X(tilez) X(cull) X(hzb) X(suncopy) X(surface) X(sss) X(clear) X(accum) X(sim)
static struct {
#define X(n) SvPipe n;
    SG_PIPES(X)
#undef X
} SGP;
static int sg_pipes_open(void) {
#define X(n) SGP.n = SV_COMP(n);
    SG_PIPES(X)
#undef X
    return !SV.fail;
}
static void sg_pipes_close(void) {
#define X(n) sv_pipe_free(&SGP.n);
    SG_PIPES(X)
#undef X
}
typedef struct { const SgGroom *g; SgFrame f; SvBuf fb, strand, guide, sdf, pt, col, rho, dir, body, z, l, sun; int own; } SgHairG;      /* own: densidade e mapas sao deste penteado (os outros usam os do cabelo) */
static uint32_t sg_grp(int64_t n, int g) { return (uint32_t)((n + g - 1) / g); }
static SvBuf sg_sdf_up(const SgSdf *d) {
    if (!d) { const int32_t z[8] = {0}; return sv_buf_with(z, sizeof z); }
    const size_t n = (size_t)d->n[0] * d->n[1] * d->n[2]; float *b = xalloc(n + 8, 4); b[0] = d->o.x; b[1] = d->o.y; b[2] = d->o.z; b[3] = d->h; memcpy(b + 4, d->n, 12); memcpy(b + 8, d->d, n * 4); const SvBuf r = sv_buf_with(b, (n + 8) * 4); free(b); return r;
}
static SvBuf sg_sun_up(const SgSun *s, int n) { const size_t N = s && s[0].z ? (size_t)s[0].n * s[0].n : 0; float *b = xalloc(4 + N * (size_t)n, 4); if (N) memcpy(b, &s[0].n, 4); for (int i = 0; N && i < n; i++) memcpy(b + 4 + N * (size_t)i, s[i].z, N * 4); const SvBuf r = sv_buf_with(b, (4 + N * (size_t)n) * 4); free(b); return r; }
static void sg_hairg_free(SgHairG *h) { SvBuf *b[] = {&h->fb, &h->strand, &h->guide, &h->sdf, &h->pt, &h->col}; for (int i = 0; i < 6; i++) sv_free(b[i]); if (h->own) { SvBuf *c[] = {&h->rho, &h->dir, &h->body, &h->z, &h->l, &h->sun}; for (int i = 0; i < 6; i++) sv_free(c[i]); } memset(h, 0, sizeof *h); }
/* f ja vem com grade, luzes e tabelas do fio; body: a parte do corpo na sombra do ambiente. share: penteado que ja tem mapas */
static int sg_hairg_make(SgHairG *h, const SgGroom *g, const SgSdf *sdf, const SgFrame *f, const float *body, const SgSun *sun, const SgHairG *share) {
    memset(h, 0, sizeof *h); h->g = g; h->f = *f; h->f.ns = g->ns; h->f.np = g->st.np; const size_t np = (size_t)g->ns * g->st.np, nv = (size_t)f->gdim[0] * f->gdim[1] * f->gdim[2], nt = (size_t)f->dom * f->dom * SG_NLIGHT;
    h->fb = sv_buf(sizeof(SgFrame), 0); h->strand = sv_buf_with(g->s, (size_t)g->ns * sizeof *g->s); h->guide = sv_buf_with(g->gp, (size_t)g->ng * SG_GP * 16); h->sdf = sg_sdf_up(sdf); h->pt = sv_buf(np * 16, 0); h->col = sv_buf(np * 8, 0);
    if (share) { h->rho = share->rho; h->dir = share->dir; h->body = share->body; h->z = share->z; h->l = share->l; h->sun = share->sun; } else { h->own = 1; h->rho = sv_buf(nv * 4, 0); h->dir = sv_buf(nv * 24, 0); h->body = sv_buf_with(body, nv * 24); h->z = sv_buf(nt * 4, 0); h->l = sv_buf(nt * 32, 0); h->sun = sg_sun_up(sun, f->nlight); }
    return !SV.fail;
}
static void sg_hairg_expand(SgHairG *h) {
    const SgStyle *s = &h->g->st; struct { float v[9]; int np, ns, first; } pc = {{s->len, s->len_rnd, s->wave_r, s->wave_l, s->flat, s->frizz, s->clump, s->rad, s->tip}, s->np, h->f.ns, 0}; const SvBuf b[] = {h->fb, h->strand, h->guide, h->pt, h->sdf}; const int step = 65536;
    for (int i = 0; i < h->f.ns; i += step) { pc.first = i; sv_run(SGP.expand, b, 5, NULL, 0, &pc, sizeof pc, sg_grp(h->f.ns - i < step ? h->f.ns - i : step, 64), 1, 1); sv_cut(); }
}
static void sg_hairg_light(SgHairG *h) {      /* densidade e mapas de opacidade */
    const size_t nt = (size_t)h->f.dom * h->f.dom * SG_NLIGHT; const int ns = h->f.ns, step = 32768; sv_fill(h->rho, 0, h->rho.n, 0); sv_fill(h->z, 0, nt * 4, 0xffffffffu); sv_fill(h->l, 0, nt * 32, 0); if (SV.rec) sv_sync();
    for (int i = 0; i < ns; i += step) { const SvBuf b[] = {h->fb, h->pt, h->rho}; sv_run(SGP.voldep, b, 3, NULL, 0, &i, 4, sg_grp(ns - i < step ? ns - i : step, 64), 1, 1); sv_cut(); }
    for (int d = 0; d < 6; d++) { const int32_t *n = h->f.gdim; const int pc[2] = {d, 0}; const SvBuf b[] = {h->fb, h->rho, h->dir}; sv_run(SGP.volsweep, b, 3, NULL, 0, pc, 8, sg_grp((int64_t)n[(d / 2 + 1) % 3] * n[(d / 2 + 2) % 3], 64), 1, 1); }
    for (int l = 0; l < h->f.nlight; l++) for (int p = 0; p < 2; p++) for (int i = 0; i < ns; i += step) { const int pc[3] = {i, l, p}; const SvBuf b[] = {h->fb, h->pt, h->z, h->l}; sv_run(SGP.dom, b, 4, NULL, 0, pc, 12, sg_grp(ns - i < step ? ns - i : step, 64), 1, 1); sv_cut(); }
}
static void sg_hairg_shade(SgHairG *h) { const int64_t n = (int64_t)h->f.ns * h->g->st.np, step = 1 << 20; for (int64_t i = 0; i < n; i += step) { const int f = (int)i; const SvBuf b[] = {h->fb, h->pt, h->z, h->l, h->dir, h->body, h->col, h->strand, h->sun}; sv_run(SGP.hairshade, b, 9, NULL, 0, &f, 4, sg_grp(n - i < step ? n - i : step, 64), 1, 1); sv_cut(); } }

/* move as guias a partir do repouso; h->guide passa a ter a pose movida, a mesma de sg_sim_cpu */
static int sg_hairg_sim(SgHairG *h, const float (*rest)[4], const SgSim *s) {
    const size_t n = (size_t)h->g->ng * SG_GP * 16; SvBuf r = sv_buf_with(rest, n), v = sv_buf(n, 0); sv_fill(v, 0, n, 0); sv_put(h->guide, 0, rest, n); const SvBuf b[] = {r, h->guide, v, h->sdf};
    for (int q = 0; q < s->steps; q += 8) { SgSim c = *s; c.steps = s->steps - q < 8 ? s->steps - q : 8; c.t0 = s->t0 + (float)q * s->dt; sv_run(SGP.sim, b, 4, NULL, 0, &c, sizeof c, sg_grp(c.ng, 64), 1, 1); if (q % 64 == 56 && !sv_cut()) break; }
    const int ok = sv_cut(); sv_free(&r); sv_free(&v); return ok;
}
/* memoria de trabalho do rasterizador, dividida por todos os penteados do quadro */
typedef struct { SvBuf cnt, blk, ids, tiles, nt, hz; uint32_t cap; int tw, th, retry; uint32_t segs; } SgBin;
static int sg_bin_make(SgBin *b, int w, int h, uint32_t cap) { memset(b, 0, sizeof *b); b->tw = (w + 7) / 8; b->th = (h + 7) / 8; const size_t nt = (size_t)b->tw * b->th; b->cap = cap; b->cnt = sv_buf(nt * 256, 0); b->blk = sv_buf((nt * 64 / 1024 + 8) * 4, 0); b->ids = sv_buf((size_t)cap * 4, 0); b->tiles = sv_buf(nt * 4, 0); b->nt = sv_buf(16, 0); b->hz = sv_buf(nt * 4, 0); return !SV.fail; }
static void sg_bin_free(SgBin *b) { sv_free(&b->cnt); sv_free(&b->blk); sv_free(&b->ids); sv_free(&b->tiles); sv_free(&b->nt); sv_free(&b->hz); }
static void sg_bin_band(SgHairG *h, SgBin *b, SvBuf depth, SvBuf out, SvBuf hzo, int x0, int x1, int y0, int y1) {
    const uint32_t nc = (uint32_t)(x1 - x0) * (uint32_t)(y1 - y0) * 64, N = (uint32_t)h->f.ns * (uint32_t)(h->f.np - 1) * (uint32_t)h->f.sub, step = 1u << 21; if (SV.fail || !nc) return;
    for (int pass = 0; pass < 2; pass++) {
        if (!pass) { sv_fill(b->cnt, 0, (size_t)nc * 4, 0); if (SV.rec) sv_sync(); }
        for (uint32_t i = 0; i < N; i += step) { struct { uint32_t first, n; int pass, y0, y1, tw, x0, x1; uint32_t cap; } pc = {i, N - i < step ? N - i : step, pass, y0, y1, b->tw, x0, x1, b->cap}; const SvBuf s[] = {h->fb, h->pt, b->cnt, b->ids, b->hz}; sv_run(SGP.hairbin, s, 5, NULL, 0, &pc, sizeof pc, sg_grp(pc.n, 64), 1, 1); sv_cut(); }
        if (pass) break;
        const SvBuf s[] = {b->cnt, b->blk}; for (uint32_t p = 0; p < 3; p++) { const uint32_t pc[2] = {nc, p}; sv_run(SGP.scan, s, 2, NULL, 0, pc, 8, p == 1 ? 1 : sg_grp(nc, 1024), 1, 1); }
        uint32_t tot = 0; if (!sv_get(b->blk, 0, &tot, 4) || !tot) return;
        if (tot > b->cap && y1 - y0 > 1) { const int m = (y0 + y1) / 2; b->retry++; sg_bin_band(h, b, depth, out, hzo, x0, x1, y0, m); sg_bin_band(h, b, depth, out, hzo, x0, x1, m, y1); return; }
        b->segs += tot;
    }
    sv_fill(b->nt, 0, 16, 0); if (SV.rec) sv_sync(); { const SvBuf s[] = {b->cnt, b->tiles, b->nt}; const uint32_t nt = nc / 64; sv_run(SGP.hairtiles, s, 3, NULL, 0, &nt, 4, sg_grp(nt, 64), 1, 1); }
    uint32_t nt = 0; if (!sv_get(b->nt, 0, &nt, 4)) return;
    for (uint32_t i = 0, k = 1024; i < nt; i += k) { struct { uint32_t first; int y0, tw, x0, bw; uint32_t base; } pc = {i, y0, b->tw, x0, x1 - x0, 0}; const SvBuf s[] = {h->fb, h->pt, b->cnt, b->ids, depth, h->col, out, b->tiles, hzo}; sv_run(SGP.hairraster, s, 9, NULL, 0, &pc, sizeof pc, nt - i < k ? nt - i : k, 1, 1); if (!sv_cut()) return; }
}
static VwV3 sg_corner(const SgFrame *f, int c) { return vw_v3(f->grid[0] + (c & 1 ? f->alpha[3] * (float)f->gdim[0] : 0), f->grid[1] + (c & 2 ? f->alpha[3] * (float)f->gdim[1] : 0), f->grid[2] + (c & 4 ? f->alpha[3] * (float)f->gdim[2] : 0)); }
/* desenha os fios sobre out (cor ja pesada, passagem em w), atras do que ja estiver la */
static void sg_hairg_draw(SgHairG *h, SgBin *b, SvBuf depth, SvBuf out, SvBuf hzo) {
    const SgFrame *f = &h->f; float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}; for (int c = 0; c < 8; c++) { float q[3]; sg_project(f, sg_corner(f, c), q); if (q[2] < .02f) { lo[0] = lo[1] = 0; hi[0] = (float)f->w; hi[1] = (float)f->h; break; } for (int k = 0; k < 2; k++) { lo[k] = fminf(lo[k], q[k]); hi[k] = fmaxf(hi[k], q[k]); } }
    int x0 = (int)floorf(lo[0] / 8), x1 = (int)floorf(hi[0] / 8) + 1, y0 = (int)floorf(lo[1] / 8), y1 = (int)floorf(hi[1] / 8) + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > b->tw) x1 = b->tw; if (y1 > b->th) y1 = b->th; if (x0 >= x1 || y0 >= y1) return;
    const int pc[3] = {f->w, f->h, b->tw}; const SvBuf z[] = {depth, b->hz}; sv_run(SGP.tilez, z, 2, NULL, 0, pc, 12, sg_grp(b->tw, 8), sg_grp(b->th, 8), 1); sg_bin_band(h, b, depth, out, hzo, x0, x1, y0, y1);
}
static void sg_frame_z(SgFrame *f) {      /* faixa de profundidade do penteado, para as fatias */
    float a = 1e9f, b = 0; for (int c = 0; c < 8; c++) { float q[3]; sg_project(f, sg_corner(f, c), q); a = fminf(a, q[2]); b = fmaxf(b, q[2]); }
    f->zn = fmaxf(a, .02f); f->zf = fmaxf(b, f->zn + .01f);
}

/* compara cada passo com a referencia da CPU: pontos, densidade, mapas, cor e imagem */
static double sg_rel(const float *a, const float *b, size_t n) { double e = 0, s = 0; for (size_t i = 0; i < n; i++) { e += fabs((double)a[i] - b[i]); s += fabs((double)b[i]); } return s > 0 ? e / s : e; }
static int sg_check(SgHair *h, const SgGroom *g, const SgSdf *sdf, const SgChar *c, const char *out, const float (*rest)[4], const SgSim *sim) {
    if (!sv_open() || !sg_pipes_open()) { fprintf(stderr, "error: %s\n", SV.err); sv_close(); return 1; }
    fprintf(stderr, "card: %s\n", SV.name); sg_frame_z(&h->f); SgFrame *f = &h->f; const size_t N = (size_t)f->w * f->h, np = (size_t)g->ns * g->st.np, nv = (size_t)f->gdim[0] * f->gdim[1] * f->gdim[2]; SgGbuf gb = {f->w, f->h, xalloc(N, 4), xalloc(N, 8), xalloc(N, 4)}; for (size_t i = 0; i < N; i++) { gb.z[i] = 1e9f; gb.id[i] = -1; }
    sg_solid(f, c->all.p, c->all.ix, c->all.nt, 0, &gb); if (h->mass.nt) sg_solid(f, h->mass.p, h->mass.ix, h->mass.nt, 1, &gb); float *ref = xalloc(N * 4, 4), *got = xalloc(N * 4, 4), *pt = xalloc(np * 4, 4); double t = sg_now(); sg_hair_raster(h, gb.z, ref); fprintf(stderr, "reference raster %.2f s\n", sg_now() - t);
    SgHairG q; SgBin b; int ok = sg_hairg_make(&q, g, sdf, f, h->vol.body, h->sun, NULL) && sg_bin_make(&b, f->w, f->h, 32u << 20); SvBuf dep = sv_buf_with(gb.z, N * 4), ob = sv_buf(N * 16, 0), hz = sv_buf(N * 4, 0); for (size_t i = 0; i < N; i++) got[i * 4 + 3] = 1; ok = ok && sv_put(ob, 0, got, N * 16) && sv_put(q.fb, 0, f, sizeof *f) && sv_cut(); SV.nprof = 0; SV.ms_max = 0; t = sg_now();
    if (ok && rest) { ok = sg_hairg_sim(&q, rest, sim); float *gp = xalloc((size_t)g->ng * SG_GP * 4, 4); sv_get(q.guide, 0, gp, (size_t)g->ng * SG_GP * 16); double mx = 0, av = 0, mv = 0; for (int i = 0; i < g->ng * SG_GP; i++) { double e = 0, m = 0; for (int k = 0; k < 3; k++) { e += pow((double)gp[i * 4 + k] - g->gp[i][k], 2); m += pow((double)rest[i][k] - g->gp[i][k], 2); } mx = fmax(mx, sqrt(e)); av += sqrt(e); mv = fmax(mv, sqrt(m)); } free(gp); printf("guides after %.2f s of wind: moved up to %.1f mm; mean difference %.4f mm, largest %.3f mm\n", (double)sim->dt * sim->steps, mv * 1e3, av / g->ng / SG_GP * 1e3, mx * 1e3); sv_put(q.guide, 0, g->gp, (size_t)g->ng * SG_GP * 16); }
    if (ok) { sg_hairg_expand(&q); sg_hairg_light(&q); sg_hairg_shade(&q); sg_hairg_draw(&q, &b, dep, ob, hz); ok = sv_cut(); }
    const double dt = sg_now() - t;
    if (ok) {
        sv_prof(stderr); fprintf(stderr, "  segments in tiles %u, bands split %d, wall %.0f ms\n", b.segs, b.retry, dt * 1e3); sv_get(q.pt, 0, pt, np * 16); double mx = 0, av = 0; for (size_t i = 0; i < np; i++) for (int k = 0; k < 3; k++) { const double e = fabs((double)pt[i * 4 + k] - h->pt[i][k]); mx = fmax(mx, e); av += e; } printf("points: mean difference %.5f mm, largest %.4f mm\n", av / (double)np / 3 * 1e3, mx * 1e3);
        float *d = xalloc(nv * 6, 4); sv_get(q.dir, 0, d, nv * 24); printf("density along the axes: %.3f %%\n", 100 * sg_rel(d, h->vol.dir, nv * 6)); free(d);
        const size_t nt = (size_t)f->dom * f->dom; uint32_t *l = xalloc(nt * 8, 4); float *lf = xalloc(nt * 8, 4); for (int i = 0; i < f->nlight; i++) { sv_get(q.l, (size_t)i * nt * 32, l, nt * 32); for (size_t k = 0; k < nt * 8; k++) lf[k] = (float)l[k] / 1024; printf("opacity map %d: %.3f %%\n", i, 100 * sg_rel(lf, h->dom[i].l, nt * 8)); } free(l); free(lf);
        uint32_t *hc = xalloc(np * 2, 4); sv_get(q.col, 0, hc, np * 8); double e = 0, s = 0; for (size_t i = 0; i < np; i++) { const float v[3] = {f16_to_f32((uint16_t)hc[i * 2]), f16_to_f32((uint16_t)(hc[i * 2] >> 16)), f16_to_f32((uint16_t)hc[i * 2 + 1])}; for (int k = 0; k < 3; k++) { e += fabs((double)v[k] - h->col[i][k]); s += h->col[i][k]; } } free(hc); printf("fiber colour: %.3f %%\n", 100 * e / s);
        sv_get(ob, 0, got, N * 16); double mse = 0, ma = 0; uint8_t *px = xalloc(N * 2, 4); for (size_t i = 0; i < N; i++) for (int k = 0; k < 2; k++) { const float *v = (k ? got : ref) + i * 4; uint8_t *o = px + ((i / (size_t)f->w) * (size_t)f->w * 2 + i % (size_t)f->w + (k ? (size_t)f->w : 0)) * 4; for (int x = 0; x < 3; x++) o[x] = sg_srgb(sg_film(v[x] * f->sky[3] + v[3] * .25f), 0); o[3] = 255; if (k) { for (int x = 0; x < 3; x++) { const double z = (double)o[x] - o[x - 4 * f->w]; mse += z * z; } ma = fmax(ma, fabs((double)got[i * 4 + 3] - ref[i * 4 + 3])); } }
        mse /= (double)N * 3; printf("image: PSNR %.1f dB against the sorted reference, largest coverage difference %.3f\n", mse > 0 ? 10 * log10(65025 / mse) : 99, ma); if (out) rgba_png_write(out, px, f->w * 2, f->h); free(px);
    } else fprintf(stderr, "error: %s\n", SV.err);
    sg_hairg_free(&q); sg_bin_free(&b); sv_free(&dep); sv_free(&ob); sv_free(&hz); sg_pipes_close(); sv_close(); free(ref); free(got); free(pt); free(gb.z); free(gb.b); free(gb.id); return !ok;
}
