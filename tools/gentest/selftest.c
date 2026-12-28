/* confere subdivisao (contagem, UV, pesos, formas, costura fechada, aresta viva), o leitor de descricoes e o relevo */
static int g_gt_bad;
static void gt_ok(int ok, const char *w) { printf("%s %s\n", ok ? "ok  " : "FAIL", w); g_gt_bad += !ok; }
/* tubo de n x n quadrilateros, com costura de UV, dois ossos e uma forma que levanta o topo; quads: a diagonal que junta de novo */
static void gt_tube(SiModel *m, int n) {
    memset(m, 0, sizeof *m); si_madd(m, si_mat0("skin")); si_oadd(m, "tube"); si_mname(m, "up", 0); m->nb = 2; m->B = xalloc(2, sizeof *m->B); for (int i = 0; i < 2; i++) { m->B[i].parent = i - 1; m->B[i].q[3] = 1; m->B[i].s[0] = m->B[i].s[1] = m->B[i].s[2] = 1; snprintf(m->B[i].name, 64, "b%d", i); }
    for (int y = 0; y <= n; y++) for (int x = 0; x <= n; x++) { SiVx v = si_vx0(); const double a = 2 * SI_PI * (x % n) / n; v.p[0] = (float)cos(a); v.p[1] = (float)y / (float)n * 4; v.p[2] = (float)-sin(a); v.n[0] = v.p[0]; v.n[2] = v.p[2]; v.t[0] = (float)x / (float)n; v.t[1] = (float)y / (float)n; v.w[0] = 1 - v.t[1]; v.w[1] = v.t[1]; v.j[1] = 1; v.mid = si_mrow(m); m->mod[(size_t)v.mid * 6 + 1] = v.t[1]; si_vadd(m, &v); }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const int a = y * (n + 1) + x, b = a + 1, c = a + n + 1, d = c + 1; si_tadd(m, a, b, d, 0, 0); si_tadd(m, a, d, c, 0, 0); }
}
static void gt_subdiv(int scheme, const char *nm) {
    SiModel m; gt_tube(&m, 12); const int n0 = m.nt; char w[100]; const int used = sd_level(&m, 0, scheme); si_compact(&m); const SiStat s = si_stat(&m);
#define T(c, t) do { snprintf(w, sizeof w, "%s: %s", nm, t); gt_ok(c, w); } while (0)
    T(used == (scheme ? scheme : 'c'), "scheme"); T(m.nt == 4 * n0, "each triangle becomes 4"); T(s.open == 2 * 24 && s.multi == 0 && s.flipped == 0, "closed across the UV seam, borders open");
    int uv = 1, wt = 1, mo = 1, rr = 1, nn = 1; for (int i = 0; i < m.nv; i++) { const SiVx *v = &m.V[i]; const double r = hypot(v->p[0], v->p[2]); uv &= v->t[0] >= 0 && v->t[0] <= 1; wt &= fabsf(v->w[0] + v->w[1] - 1) < 1e-5f; const float dy = v->mid ? m.mod[(size_t)v->mid * 6 + 1] : 0; mo &= fabsf(dy - v->p[1] / 4) < .012f; rr &= r > .9 && r < 1.001; nn &= (v->n[0] * v->p[0] + v->n[2] * v->p[2]) / r > .97; }
    double worst = 0; for (int t = 0; t < m.nt; t++) for (int k = 0; k < 3; k++) worst = si_max(worst, fabs(m.V[m.T[t].v[k]].t[0] - m.V[m.T[t].v[(k + 1) % 3]].t[0])); T(uv && worst < .06, "UV inside its island"); T(wt, "weights add to 1"); T(mo, "shape key follows the surface"); T(rr, "round, no big shrink"); T(nn, "normals point out"); si_free(&m);
#undef T
}
static const char *gt_read(const char *t, const char *k) { static char o[40]; StJ *q = sj_new(SJ_OBJ); sn_read(q, t); const StJ *v = sj_get(q, k); if (!v) o[0] = 0; else if (v->t == SJ_NUM) snprintf(o, sizeof o, "%g", v->n); else snprintf(o, sizeof o, "%s", v->s); sj_free(q); return o; }
static int gt_selftest(void) {
    gt_subdiv('l', "loop"); gt_subdiv('c', "catmull-clark"); gt_subdiv(0, "found by itself");
    { SiModel m; memset(&m, 0, sizeof m); si_madd(&m, si_mat0("box")); si_oadd(&m, "box"); si_tbox(&m, si_v(0, 0, 0), si_v(1, 1, 1), 0); for (int i = 0; i < m.nt; i++) m.T[i].obj = 0; sd_level(&m, 0, 'l'); sd_level(&m, 0, 'l'); SiV lo, hi; si_box(&m, &lo, &hi); gt_ok(hi.x > .999 && lo.y < -.999, "hard edges keep the corners of a box"); si_free(&m); }
    { SiModel m; gt_tube(&m, 24); for (int i = 0; i < m.nv; i++) for (int c = 0; c < 3; c++) m.V[i].p[c] *= .05f; char why[200]; const int ok = sr_bake(&m, 0, &SR_KINDS[SR_SKIN], 1024, 1, NULL, why, sizeof why); gt_ok(ok, why); Img im; int hit = 0; if (ok && sr_open(&m.I[m.M[0].tn], &im)) { for (size_t i = 0; i < (size_t)im.w * im.h; i++) hit += abs(im.rgb[3 * i] - 128) > 3; gt_ok(im.w == 1024 && hit > 100000, "pores in the normal map"); sr_shut(&im); }
      gt_ok(!sr_bake(&m, 0, &SR_KINDS[SR_SKIN], 64, 1, NULL, why, sizeof why), "too coarse a texture is refused"); si_free(&m); }
#define R(t, k, v) do { char w[160]; snprintf(w, sizeof w, "\"%s\": %s = %s", t, k, gt_read(t, k)); gt_ok(!strcmp(gt_read(t, k), v), w); } while (0)
    R("a strong 45-year-old man with short black hair, in a suit", "sex", "male"); R("a strong 45-year-old man with short black hair, in a suit", "age", "45"); R("a strong 45-year-old man with short black hair, in a suit", "hair", "crop"); R("a strong 45-year-old man with short black hair, in a suit", "outfit", "elegant");
    R("mulher jovem de cabelo cacheado ruivo", "sex", "female"); R("mulher jovem de cabelo cacheado ruivo", "hair", "curly"); R("mulher jovem de cabelo cacheado ruivo", "hair_color", "red"); R("um homem negro de 1,85 m", "height", "1.85"); R("um homem negro de 1,85 m", "ancestry", "african"); R("um homem negro de 1,85 m", "build", ""); R("woman", "sex", "female");
    R("a man in a black jacket, short, with red hair", "hair_color", "red"); R("a man in a black shirt, long hair", "hair_color", ""); R("mulher de cabelo muito longo e preto", "hair", "straight"); R("an african woman", "ancestry", "african"); R("um menino", "age", "9"); R("a tall slim woman", "height", "1.77"); R("a tall man, 2 m", "height", "2"); R("a man with short hair", "height", ""); R("a mechanic", "sex", ""); R("menina de 7 anos", "age", "7"); R("a woman with a fitted dress", "build", "");
    R("a man in a dark red shirt and black jeans", "top_color", "red"); R("a man in a dark red shirt and black jeans", "bottom_color", "black"); R("mulher de camisa xadrez verde e saia preta", "top_color", "green"); R("mulher de camisa xadrez verde e saia preta", "bottom_color", "black"); R("mulher de camisa xadrez verde e saia preta", "pattern", "plaid"); R("mulher de camisa xadrez verde e saia preta", "bottom", "skirt");
    R("a man with black hair in a t-shirt", "top_color", ""); R("a man with black hair in a t-shirt", "top", "tee"); R("homem sorrindo de camiseta", "expression", "smile"); R("a woman with red hair, shirt", "top_color", "");
#undef R
    printf("studio generate selftest: %s\n", g_gt_bad ? "FAILED" : "ok"); return g_gt_bad != 0;
}
