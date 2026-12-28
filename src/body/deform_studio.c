/* ---------- body/deform_studio.c: as pecas que a deformacao oferece ao estudio (docs/studio/architecture.md, secao 4) ----------
 * dressed: corpo com roupa, armadura, cabelo, pelo, penas; cloth: toalha, cortina, bandeira ou lencol com caimento.
 * bd_wants e bd_dress_file servem para vestir o corpo que outro modulo de src/body acabou de gravar. */
#ifdef _WIN32
#include <process.h>
#define bd_pid _getpid
#else
#include <unistd.h>
#define bd_pid getpid
#endif
static const char *const g_bd_keys[] = {"wear", "armor", "hair", "fur", "feathers", "simulate", NULL};
static void bd_begin(const StAsk *a) { const char *m = getenv("KATANA_BODY_MB"); g_bd.cap = (size_t)(m && atoi(m) > 0 ? atoi(m) : 3000) << 20; g_bd.t0 = bd_now(); g_bd.limit = 900; g_bd.rng = (unsigned)(a->seed ^ a->seed >> 32) * 2654435761u | 1; g_bd.err[0] = g_bd.next[0] = 0; g_bd.armed = 1; }
static int bd_end(StGot *got, int ok) { if (!ok) { snprintf(got->error, sizeof got->error, "%s", g_bd.err); snprintf(got->next, sizeof got->next, "%s", g_bd.next); } g_bd.armed = 0; bd_free_all(); return ok; }
static void bd_write(BdGlb *g, const char *out) { char t[1200]; snprintf(t, sizeof t, "%s.%d.tmp", out, (int)bd_pid()); bd_glb_save(g, t);        /* so troca o arquivo quando o novo esta inteiro */
#ifdef _WIN32
    remove(out);
#endif
    if (rename(t, out)) { remove(t); bd_fail("check that the folder exists and can be written", "cannot write %s", out); } }

/* ----- pano solto ----- */
static double bd_box_f(void *u, BdV p) { const double *h = u; const double r = h[3]; const BdV q = bv(fabs(p.x) - h[0] + r, fabs(p.y + h[1]) - h[1] + r, fabs(p.z) - h[2] + r); return bv_len(bv(fmax(q.x, 0), fmax(q.y, 0), fmax(q.z, 0))) + fmin(fmax(q.x, fmax(q.y, q.z)), 0) - r; }        /* caixa de cantos redondos com o tampo em y = 0 */
static double bd_ball_f(void *u, BdV p) { const double *h = u; return bv_dist(p, bv(0, -h[0], 0)) - h[0]; }
static double bd_drum_f(void *u, BdV p) { const double *h = u, r = h[3], a = sqrt(p.x * p.x + p.z * p.z) - h[0] + r, b = fabs(p.y + h[1]) - h[1] + r; return sqrt(fmax(a, 0) * fmax(a, 0) + fmax(b, 0) * fmax(b, 0)) + fmin(fmax(a, b), 0) - r; }
static BdMesh *bd_sheet(int nx, int ny, double lx, double ly, int vertical, double pleat) {      /* centrada em x; vertical: pendurada de y = 0 para baixo, com pregas */
    BdMesh *m = BD_NEW(BdMesh, 1); m->n = (nx + 1) * (ny + 1); m->p = BD_NEW(BdV, m->n); m->t = BD_NEW(int, 6 * nx * ny); m->uv = BD_NEW(double, 2 * m->n);
    for (int j = 0; j <= ny; j++) for (int i = 0; i <= nx; i++) { const int v = j * (nx + 1) + i; const double u = (double)i / nx, w = (double)j / ny, x = lx * (u - 0.5); m->p[v] = vertical ? bv(x, -ly * w, pleat) : bv(x, 0, ly * (w - 0.5)); m->uv[2 * v] = lx * u / 0.03; m->uv[2 * v + 1] = ly * w / 0.03; }
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1; const int q[2][6] = {{a, c, b, b, c, d}, {a, c, d, a, d, b}}; memcpy(m->t + 3 * m->nt, q[(i + j) & 1], sizeof q[0]); m->nt += 2; }
    return m;
}
static void bd_cloth_make(const StAsk *a, const BdJ *o, char *note, size_t cap) {
    const char *sh = bj_s(o, "shape", "tablecloth"); static const char *S[] = {"tablecloth", "round_table", "sheet", "curtain", "flag"}; int k = -1; for (int i = 0; i < 5; i++) if (!strcmp(sh, S[i])) k = i; if (k < 0) bd_fail("use \"shape\":\"tablecloth\" (or round_table, sheet, curtain, flag)", "\"shape\": \"%s\" is not known", sh);
    const int hang = k >= 3; double sx = a->size[0] > 0 ? a->size[0] : k == 4 ? 1.2 : 1.2, sy = a->size[1] > 0 ? a->size[1] : k == 4 ? 0.8 : k == 3 ? 2.0 : 0.3, sz = a->size[2] > 0 ? a->size[2] : k == 0 ? 0.8 : k == 2 ? 0.8 : sx; if (sx < 0.1 || sy < 0.05 || sz < 0.1 || sx > 6 || sy > 6 || sz > 6) bd_fail("use \"size\":[1.2,0.3,0.8]", "\"size\": a cloth is made from 0.1 to 6 m");
    const BdFabric *f = bd_fabric(bj_s(o, "fabric", k == 4 ? "silk" : k == 3 ? "velvet" : "cotton")); double rgb[3]; memcpy(rgb, f->rgb, sizeof rgb); bd_color(o, "color", rgb); const long max = a->max_tris > 0 ? a->max_tris : ST_TRIS_PART; if (max < 200) bd_fail("set \"max_tris\":4000", "\"max_tris\": %ld is too few for a cloth", max);
    /* o pano: o tampo mais a queda dos dois lados; cortina com o dobro da largura, junta em pregas */
    const double w = hang ? k == 3 ? sx * 1.6 : sx : k == 2 ? 2.2 * sx : sx + 2 * sy, l = hang ? sy : k == 2 ? 2.2 * sx : (k == 1 ? sx : sz) + 2 * sy; double cell = sqrt(2 * w * l / (max < 6000 ? max * 0.95 : 6000)); if (cell < 0.012) cell = 0.012; int nx = (int)ceil(w / cell), ny = (int)ceil(l / cell); while (2L * nx * ny > max) { nx -= nx > ny; ny -= nx <= ny; }
    BdMesh *m = bd_sheet(nx, ny, w, l, hang, 0); BdCloth *c = bd_cloth_new(); BdCol *col = NULL; double h[4] = {sx / 2, 0.5, sz / 2, 0.02};
    if (k == 3) for (int v = 0; v < m->n; v++) { const double u = m->p[v].x / w; m->p[v].x = u * sx; m->p[v].z = 0.5 * sqrt(w * w - sx * sx) / BD_PI / (nx / 12 ? nx / 12 : 1) * sin(2 * BD_PI * u * (nx / 12 ? nx / 12 : 1)); }
    bd_cloth_add(c, m, f, 0); if (!hang) { for (int v = 0; v < m->n; v++) c->x[v].y = 0.006; const double g = 0.06; const BdV lo = bv(-sx / 2 - g, k == 2 ? -sx : -1.0, -(k ? sx : sz) / 2 - g), hi = bv(sx / 2 + g, g, (k ? sx : sz) / 2 + g); if (k == 1) h[2] = h[0]; col = bd_col_new(bd_isosurface(k == 2 ? bd_ball_f : k == 1 ? bd_drum_f : bd_box_f, h, lo, hi, 0.035 * fmax(1, sx / 2))); }
    if (k == 3) for (int i = 0; i <= nx; i++) c->im[i] = 0;
    if (k == 4) for (int j = 0; j <= ny; j++) c->im[j * (nx + 1)] = 0;
    bd_cloth_ready(c); BdV *n0, **mx = NULL, **mn = NULL, *base = c->x; int K = 0, bad = 0; const double P = 2.0; BdMesh t = {0}; t.n = c->n; t.nt = c->nt; t.t = c->t;
    if (k < 4) { c->damp = 1.5; for (int i = 0; i < 260; i++) { bd_cloth_frame(c, col, 1 / 60.0, 12); if (i > 90 && bd_vmax_of(c) < 0.03) break; } if (col) bad = bd_repair(c->x, c->t, c->nt, col, 25); }
    else {                                                  /* vento com rajada de periodo P; o fim do ciclo e trocado pelo fim do ciclo anterior */
        const double wind = bd_range(o, "wind", 6, 0, 25); const int fr = 32, per = 4; BdV *hist[2][33]; K = fr; mx = BD_NEW(BdV *, K); mn = BD_NEW(BdV *, K); c->damp = 0.3;
        for (int s = 0; s <= 4 * fr * per; s++) { const double tm = s * P / (fr * per), ph = 2 * BD_PI * tm / P; if (s) { c->wind = bv(wind * (1 + 0.25 * sin(ph)), 0, wind * 0.35 * sin(2 * ph + 0.6)); bd_cloth_frame(c, NULL, P / (fr * per), 12); } const int q = s - 2 * fr * per; if (q >= 0 && q % per == 0) { const int i = q / per; if (i <= fr) { hist[0][i] = BD_NEW(BdV, c->n); memcpy(hist[0][i], c->x, sizeof(BdV) * (size_t)c->n); } if (i >= fr) { hist[1][i - fr] = BD_NEW(BdV, c->n); memcpy(hist[1][i - fr], c->x, sizeof(BdV) * (size_t)c->n); } } }
        for (int i = 0; i < fr; i++) { const double z = bd_smooth(0.6 * fr, fr, i); for (int v = 0; v < c->n; v++) hist[1][i][v] = bv_lerp(hist[1][i][v], hist[0][i][v], z); t.p = hist[1][i]; t.vn = NULL; bd_normals(&t); mx[i] = hist[1][i]; mn[i] = t.vn; } base = mx[0];
    }
    BdV *p = BD_NEW(BdV, c->n); memcpy(p, base, sizeof(BdV) * (size_t)c->n); t.p = p; t.vn = NULL; bd_normals(&t); n0 = t.vn; BdV lo, hi; bd_bounds(&t, &lo, &hi); for (int i = 0; i < K; i++) for (int v = 0; v < c->n; v++) if (mx[i][v].y < lo.y) lo.y = mx[i][v].y; const BdV sft = bv(k == 4 ? sx / 2 : -(lo.x + hi.x) / 2, -lo.y, k == 4 ? 0 : -(lo.z + hi.z) / 2); for (int v = 0; v < c->n; v++) p[v] = bv_add(p[v], sft);
    for (int i = 0; i < K; i++) for (int v = 0; v < c->n; v++) { mx[i][v] = bv_sub(bv_add(mx[i][v], sft), p[v]); mn[i][v] = bv_sub(mn[i][v], n0[v]); }
    BdGlb *g = bd_glb_new(); BdMat mt = bd_mat0(); memcpy(mt.rgb, rgb, sizeof rgb); mt.rough = f->rough; mt.two = 1; if (strcmp(f->name, "leather")) mt.nrm_tex = bd_weave_tex(g, !strcmp(f->name, "denim") || !strcmp(f->name, "wool")); mt.nrm = 0.5; for (int i = 0; i < 3; i++) mt.sheen[i] = f->sheen * (0.25 + 0.75 * rgb[i]) * 0.6; mt.sheen_r = 0.5;
    const int node = bd_mesh_out(g, sh, p, n0, m->uv, c->n, c->t, c->nt, NULL, NULL, 0, bd_mat_add(g, f->name, &mt), mx, mn, K, -1); BdJ *ex = bj_new(BJ_OBJ), *cl = bj_new(BJ_OBJ); const double sz3[3] = {hi.x - lo.x, hi.y - lo.y, fmax(hi.z - lo.z, 0.02)}; double ms = 0; for (int v = 0; v < c->n; v++) ms += c->mass[v]; bj_set(cl, "shape", bj_str("box")); bj_set(cl, "size", bj_darr(sz3, 3)); bj_set(cl, "mass", bj_num(ms)); bj_set(ex, "collision", cl); bj_set(bj_at(bj_get(g->root, "nodes"), node), "extras", ex);
    if (K) { double *tm = BD_NEW(double, K + 1), *wt = BD_NEW(double, (K + 1) * K); for (int i = 0; i <= K; i++) { tm[i] = P * i / K; wt[i * K + i % K] = 1; } BdJ *an = bj_push(bj_need(g->root, "animations", BJ_ARR), bj_new(BJ_OBJ)); bj_set(an, "name", bj_str("idle")); bd_anim_chan(g, an, node, "weights", bd_acc_add(g, tm, K + 1, "SCALAR", 5126, 0, 1), bd_acc_add(g, wt, (K + 1) * K, "SCALAR", 5126, 0, 0)); }
    double mean, big; bd_strain(c, &mean, &big); const int self = bd_self_cross(c->t, c->nt, c->x, c->n); bd_write(g, a->out); snprintf(note, cap, "%s of %s: %d triangles, stretch %.1f%%, %d through the support, %d through itself%s", sh, f->name, c->nt, mean * 100, bad, self, K ? ", 32-frame wind loop \"idle\"" : "");
}

static const BdJ *bd_spec(const char *s) { const BdJ *o = bj_parse(s && *s ? s : "{}", s && *s ? strlen(s) : 2, "spec"); if (o->t != BJ_OBJ) bd_fail("send one JSON object, like {\"kind\":\"dressed\",\"wear\":[\"shirt\"]}", "the description must be an object"); return o; }
/* 1 se a descricao pede algo daqui (roupa, cabelo, armadura...); hair 0: o cabelo e de quem fez o corpo */
static int bd_wants(const char *spec, int hair) { StAsk a; memset(&a, 0, sizeof a); bd_begin(&a); volatile int r = 0; if (!setjmp(g_bd.jb)) { const BdJ *o = bd_spec(spec); for (int i = 0; g_bd_keys[i]; i++) if (hair || strcmp(g_bd_keys[i], "hair")) r |= bj_get(o, g_bd_keys[i]) != NULL; } g_bd.armed = 0; bd_free_all(); return r; }
/* veste o corpo do arquivo model e grava em ask->out (pode ser o mesmo arquivo); pele e cabelo ja vieram com o corpo */
static int bd_dress_file(const char *model, const StAsk *ask, StGot *got) {
    bd_begin(ask); if (setjmp(g_bd.jb)) return bd_end(got, 0); BdJ *o = (BdJ *)bd_spec(ask->spec); bj_del(o, "skin"); bj_del(o, "hair"); BdGlb *g = bd_glb_load(model); bd_dress(g, o, ask->max_tris > 0 ? ask->max_tris : ST_TRIS_PART, got->note, sizeof got->note); bd_write(g, ask->out); return bd_end(got, 1);
}
static int bd_make(const StAsk *ask, StGot *got) {
    memset(got, 0, sizeof *got); bd_begin(ask); if (setjmp(g_bd.jb)) return bd_end(got, 0); const BdJ *o = bd_spec(ask->spec); if (ask->kind && !strcmp(ask->kind, "cloth")) { bd_cloth_make(ask, o, got->note, sizeof got->note); return bd_end(got, 1); }
    const char *model = bj_s(o, "model", NULL), *b = bj_s(o, "body", "human"); const long max = ask->max_tris > 0 ? ask->max_tris : ST_TRIS_PART; const int kind = !strcmp(b, "human") ? 0 : !strcmp(b, "dog") ? 1 : !strcmp(b, "bird") ? 2 : -1; const double h = ask->size[1];
    if (kind < 0) bd_fail("use \"model\":\"parts/hero.glb\"", "\"body\": \"%s\" is not known", b); if (h && (h < 0.05 || h > 10)) bd_fail("use \"size\":[0,1.75,0]", "\"size\": a height of %g m is out of range (0.05 to 10)", h); if (max < 3000) bd_fail("set \"max_tris\":20000", "\"max_tris\": %ld is too few for a body", max);
#ifndef BODY_ALONE
    if (!model) bd_fail("add \"model\":\"parts/hero.glb\", or make a person first with \"kind\":\"human\"", "\"model\": say which body to dress");        /* o boneco simples so existe para o teste */
#endif
    BdGlb *g = model ? bd_glb_load(model) : bd_dummy(kind, max * 2 / 5, h); if (!model) { BdJ *ex = bj_new(BJ_OBJ), *cl = bj_new(BJ_OBJ); const double H = h > 0 ? h : kind == 0 ? 1.768 : kind == 1 ? 0.868 : 0.281, s[3] = {kind == 0 ? 0.45 * H / 1.768 : 0.3 * H, H, kind == 0 ? 0.35 * H / 1.768 : 0.9 * H}; bj_set(cl, "shape", bj_str(kind ? "box" : "capsule")); bj_set(cl, "size", bj_darr(s, 3)); bj_set(cl, "mass", bj_num(kind == 0 ? 70 * pow(H / 1.768, 3) : kind == 1 ? 28 * pow(H / 0.868, 3) : 0.35 * pow(H / 0.281, 3))); bj_set(ex, "collision", cl); bj_set(bj_get(g->root, "nodes")->v[0], "extras", ex); }
    bd_dress(g, o, max, got->note, sizeof got->note); bd_write(g, ask->out); return bd_end(got, 1);
}
