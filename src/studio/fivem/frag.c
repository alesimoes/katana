/* ---------- studio/fivem/frag.c: o .yft de um veiculo (malha com ossos + pecas fisicas) e o .ydr de um objeto ----------
 * Pecas fisicas: cada osso com colisao e um grupo; cada solido, um filho com sua massa. A malha da roda dianteira esquerda vai no filho dela,
 * e o jogo a repete nas outras. Tudo num corpo so, sem juntas articuladas: portas e capo giram pelo limite do osso. */
static int fg_use(const FvSrc *g, const FvLod *a, int na, const FvUse *u, int *use) {      /* materiais presentes nesses niveis, os opacos antes */
    int n = 0; for (int m = 0; m < g->nm; m++) use[m] = -1;
    for (int b = 0; b < 8; b++) for (int m = 0; m < g->nm; m++) { int has = 0; for (int i = 0; i < na; i++) for (int j = 0; j < a[i].n; j++) has |= a[i].g[j].mat == m; if (has && use[m] < 0 && u[m].s->bucket == (b == 0 ? 0 : b == 1 ? 3 : b == 2 ? 1 : b)) use[m] = n++; }
    for (int i = 0; i < na; i++) for (int j = 0; j < a[i].n; j++) ((FvLod *)a)[i].g[j].use = use[a[i].g[j].mat];
    return n;
}
/* massa de cada solido: a parte do osso no carro, dividida pelo volume entre os solidos dele */
static void fg_mass(FvSols *c, const FvSkel *k, double total) {
    static const struct { const char *n; double v; } W[] = {{"chassis", .72}, {"wheel_", .02}, {"door_", .025}, {"bonnet", .03}, {"boot", .03}, {"window_", .002}, {"windscreen", .004}}; double sum = 0;
    for (int i = 0; i < c->n; i++) { double w = .01, V = 0; for (size_t j = 0; j < sizeof W / sizeof *W; j++) if (!strncmp(k->b[c->s[i].bone].name, W[j].n, strlen(W[j].n))) { w = W[j].v; break; } for (int j = 0; j < c->n; j++) if (c->s[j].bone == c->s[i].bone) V += c->s[j].vol; c->s[i].mass = (float)(w * c->s[i].vol / V); sum += c->s[i].mass; }
    for (int i = 0; i < c->n; i++) c->s[i].mass = (float)(c->s[i].mass * total / sum);
}
static int fg_child_mesh(FrOut *r, const FvLod *wheel, const FvUse *u, const FvSrc *g, const float *dist) {
    const int d = fr_new(r, 0x150, 0); fr_head(r, d, 1079456120); fd_bind(r, d); int any = 0; float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (int L = 0; wheel && L < 4; L++) { any |= wheel[L].n; fdl_box(&wheel[L], lo, hi); }
    if (any) { fd_base(r, d, lo, hi); fd_models(r, d, wheel, u, g, 0, dist); } else { const float z[3] = {0, 0, 0}; fd_base(r, d, z, z); for (int L = 0; L < 4; L++) fr_f(r, d, 0x70 + 4 * (size_t)L, 9998); }
    return d;
}
typedef struct { int groups, childs, wins, geos; long tris, verts; size_t bytes; } FgDone;
static size_t fg_yft(const char *path, const char *name, const FvSrc *g, const FvUse *u, const FvSkel *k, const FvLod *body, const FvLod *wheel, FvSols *c, int windows, const float *dist, FgDone *out, char *err, size_t cap) {
    FrOut r = {0}; FvLod all[8]; memcpy(all, body, 4 * sizeof *all); memcpy(all + 4, wheel, 4 * sizeof *all); int *use = malloc(((size_t)g->nm + 1) * sizeof *use); if (!use) abort(); const int ns = fg_use(g, all, 8, u, use), nc = c->n; memset(out, 0, sizeof *out);
    const int f = fr_new(&r, 0x130, 0), d = fr_new(&r, 0x150, 0); float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (int L = 0; L < 4; L++) fdl_box(&body[L], lo, hi); const int wb = fk_find(k, "wheel_lf");
    for (int i = 0; i < k->n; i++) if (!strncmp(k->b[i].name, "wheel_", 6) && wb >= 0) { float a[3] = {1e9f, 1e9f, 1e9f}, b[3] = {-1e9f, -1e9f, -1e9f}; for (int L = 0; L < 4; L++) fdl_box(&wheel[L], a, b); if (a[0] < b[0]) for (int x = 0; x < 3; x++) { lo[x] = fminf(lo[x], k->b[i].w.t[x] + a[x]); hi[x] = fmaxf(hi[x], k->b[i].w.t[x] + b[x]); } }
    /* a malha principal */
    fr_head(&r, d, 1079456120); fd_shaders(&r, d, g, u, use, ns); fd_skeleton(&r, d, k); fd_base(&r, d, lo, hi); fd_models(&r, d, body, u, g, k->n, dist); fd_bind(&r, d); fr_ptr(&r, d, 0x130, fr_str(&r, "skel"), 0);
    char pn[80]; snprintf(pn, sizeof pn, "pack:/%s", name); fr_head(&r, f, 1079456040); float ce[3], rad = 0; for (int a = 0; a < 3; a++) { ce[a] = (lo[a] + hi[a]) / 2; rad += (hi[a] - ce[a]) * (hi[a] - ce[a]); } fr_v3(&r, f, 0x20, ce); fr_f(&r, f, 0x2C, sqrtf(rad)); fr_ptr(&r, f, 0x30, d, 0); fr_u32(&r, f, 0x4C, 0xFFFFFFFFu); fr_ptr(&r, f, 0x58, fr_str(&r, pn), 0);
    const int bt = fr_new(&r, 0x20 + 48 * (size_t)k->n, 0); fr_u8(&r, bt, 0x10, (unsigned)k->n); fr_u8(&r, bt, 0x11, (unsigned)k->n); fr_u16(&r, bt, 0x12, 1); for (int i = 0; i < k->n; i++) for (int row = 0; row < 3; row++) { const FvXf *w = &k->b[i].w; const float q[4] = {w->r[0][row], w->r[1][row], w->r[2][row], w->t[row]}; for (int a = 0; a < 4; a++) fr_f(&r, bt, 0x20 + 48 * (size_t)i + 16 * (size_t)row + 4 * (size_t)a, q[a]); } fr_ptr(&r, f, 0xA8, bt, 0);
    fr_u32(&r, f, 0xC0, 0xFF00); fr_u32(&r, f, 0xC4, 0x43); fr_u32(&r, f, 0xC8, 0xFFFFFFFFu); fr_f(&r, f, 0xD0, 1); fr_f(&r, f, 0xD4, 1);
    /* grupos em largura (os filhos de um grupo ficam seguidos); os solidos ficam na ordem dos grupos */
    int *grp = malloc(((size_t)k->n + 1) * sizeof *grp), ng = 0, gb[256]; uint8_t *has = calloc((size_t)k->n + 1, 1); if (!grp || !has) abort(); for (int i = 0; i < k->n; i++) grp[i] = -1; for (int j = 0; j < nc; j++) has[c->s[j].bone] = 1;
    for (int at = -1; at < ng; at++) for (int i = 0; i < k->n && ng < 250; i++) if (has[i] && grp[i] < 0) { int up = k->b[i].parent; while (up >= 0 && !has[up]) up = k->b[up].parent; if (up == (at < 0 ? -1 : gb[at])) { grp[i] = ng; gb[ng++] = i; } }
    free(has);
    for (int i = 1; i < nc; i++) { const FvSol s = c->s[i]; int j = i; while (j > 0 && grp[c->s[j - 1].bone] > grp[s.bone]) { c->s[j] = c->s[j - 1]; j--; } c->s[j] = s; }
    double M = 0, cg[3] = {0}, I[3] = {0}; for (int i = 0; i < nc; i++) { float p[3]; fx_ap(&k->b[c->s[i].bone].w, c->s[i].cg, p); M += c->s[i].mass; for (int a = 0; a < 3; a++) cg[a] += p[a] * c->s[i].mass; } for (int a = 0; a < 3; a++) cg[a] /= M;
    for (int i = 0; i < nc; i++) { float p[3]; fx_ap(&k->b[c->s[i].bone].w, c->s[i].cg, p); for (int a = 0; a < 3; a++) { const double y = p[(a + 1) % 3] - cg[(a + 1) % 3], z = p[(a + 2) % 3] - cg[(a + 2) % 3]; I[a] += c->s[i].mass * (c->s[i].inert[a] + y * y + z * z); } }
    const float cf[3] = {(float)cg[0], (float)cg[1], (float)cg[2]}, ti[3] = {(float)I[0], (float)I[1], (float)I[2]}, ui[3] = {(float)(I[0] / M), (float)(I[1] / M), (float)(I[2] / M)}, ii[3] = {(float)(1 / I[0]), (float)(1 / I[1]), (float)(1 / I[2])}; float big = 0;
    const int bd = fb_all(&r, c, k, 1, cf, ui), lg = fr_new(&r, 0x30, 0), p = fr_new(&r, 0x130, 0), gl = fr_new(&r, 8 * (size_t)ng, 0), gn = fr_new(&r, 8 * (size_t)ng + 8, 0), cl = fr_new(&r, 8 * (size_t)nc, 0), bi = fr_new(&r, 4 * (size_t)nc, 0), i1 = fr_new(&r, 16 * (size_t)nc, 0), i2 = fr_new(&r, 16 * (size_t)nc, 0), la = fr_new(&r, 0x20 + 64 * (size_t)nc, 0), ar = fr_new(&r, 0xE0, 0);
    for (int i = 0; i < ng; i++) {
        int first = 0, cnt = 0, up = k->b[gb[i]].parent, pg = 255, fc = 255, cg_n = 0, roots = 0; double m = 0; for (int j = 0; j < nc; j++) if (grp[c->s[j].bone] == i) { if (!cnt) first = j; cnt++; m += c->s[j].mass; }
        while (up >= 0 && grp[up] < 0) up = k->b[up].parent; if (up >= 0) pg = grp[up];
        for (int j = 0; j < ng; j++) { int q = k->b[gb[j]].parent; while (q >= 0 && grp[q] < 0) q = k->b[q].parent; if (q >= 0 && grp[q] == i) { if (fc == 255) fc = j; cg_n++; } roots += q < 0; }
        const int o = fr_new(&r, 0xB0, 0); fr_ptr(&r, gl, 8 * (size_t)i, o, 0); fr_ptr(&r, gn, 8 * (size_t)i, o, 0x80); fr_f(&r, o, 0x10, 100); fr_f(&r, o, 0x14, .25); fr_f(&r, o, 0x18, .25); fr_f(&r, o, 0x20, -1); fr_f(&r, o, 0x24, 1); fr_f(&r, o, 0x28, 1); fr_f(&r, o, 0x2C, 1); fr_f(&r, o, 0x44, m); fr_u8(&r, o, 0x4C, (unsigned)fc); fr_u8(&r, o, 0x4D, (unsigned)pg); fr_u8(&r, o, 0x4E, (unsigned)first); fr_u8(&r, o, 0x4F, (unsigned)cnt); fr_u8(&r, o, 0x50, (unsigned)cg_n); fr_u8(&r, o, 0x51, 255);
        fr_f(&r, o, 0x54, 100); fr_f(&r, o, 0x58, 1000); for (int a = 0; a < 7; a++) fr_f(&r, o, 0x60 + 4 * (size_t)a, 1); fr_put(&r, o, 0x80, k->b[gb[i]].name, strnlen(k->b[gb[i]].name, 39)); fr_f(&r, o, 0xA8, 1); fr_f(&r, o, 0xAC, 1); if (!i) fr_u8(&r, p, 0x11B, (unsigned)roots);
    }
    fr_u32(&r, gn, 8 * (size_t)ng, 1095046985); fr_u32(&r, gn, 8 * (size_t)ng + 4, 1); fr_head(&r, la, 1080043536); fr_u32(&r, la, 0x10, (uint32_t)nc);
    for (int i = 0, last = -1; i < nc; i++) {
        const FvSol *s = &c->s[i]; const int G = grp[s->bone], w = s->bone == wb && G != last, o = fr_new(&r, 0x100, 0), ev = fr_new(&r, 0x30, 0); last = G; fr_ptr(&r, cl, 8 * (size_t)i, o, 0); fr_head(&r, o, 1080061712); fr_f(&r, o, 8, s->mass); fr_f(&r, o, 12, s->mass); fr_u16(&r, o, 0x10, (unsigned)G); fr_u16(&r, o, 0x12, (unsigned)k->b[s->bone].tag);
        fr_ptr(&r, o, 0xA0, fg_child_mesh(&r, w ? wheel : NULL, u, g, dist), 0); fr_head(&r, ev, 1080060072); fr_ptr(&r, o, 0xB0, ev, 0);
        float in[3]; for (int a = 0; a < 3; a++) { in[a] = s->inert[a] * s->mass; big = fmaxf(big, in[a]); } for (int t = 0; t < 2; t++) { fr_v3(&r, t ? i2 : i1, 16 * (size_t)i, in); fr_f(&r, t ? i2 : i1, 16 * (size_t)i + 12, s->vol * s->mass); } FvXf m = k->b[s->bone].w; for (int a = 0; a < 3; a++) m.t[a] -= cf[a]; fd_mat(&r, la, 0x20 + 64 * (size_t)i, &m, NULL);
    }
    for (int a = 0; a < 3; a++) big = fmaxf(big, ti[a]);
    fr_head(&r, ar, 1080215944); fr_u32(&r, ar, 0x10, 2); fr_ptr(&r, ar, 0x18, fr_str(&r, name), 0); fr_ptr(&r, ar, 0x20, bd, 0); fr_u32(&r, ar, 0x28, 1); fr_u32(&r, ar, 0x2C, 0xFFFFFFFFu); fr_u32(&r, ar, 0x30, 0x10000); fr_f(&r, ar, 0x40, M); fr_f(&r, ar, 0x44, 1 / M); fr_f(&r, ar, 0x48, 1); fr_f(&r, ar, 0x4C, 150); fr_f(&r, ar, 0x50, 6.2831855); fr_f(&r, ar, 0x54, 1); fr_v3w(&r, ar, 0x60, ti, FR_NAN); fr_v3w(&r, ar, 0x70, ii, FR_NAN); for (int a = 0; a < 6; a++) fr_u32(&r, ar, 0x8C + 16 * (size_t)a, FR_INF);
    static const float DP[6] = {.02f, .02f, .01f, .02f, .02f, .01f}; const float z[3] = {0, 0, 0}; fr_head(&r, lg, 1080055472); fr_ptr(&r, lg, 0x10, p, 0); fr_ptr(&r, f, 0xF0, lg, 0);
    fr_head(&r, p, 1080055512); fr_f(&r, p, 0x14, big / 10000); fr_f(&r, p, 0x18, big); fr_ptr(&r, p, 0x28, bi, 0); fr_v3w(&r, p, 0x30, cf, FR_NAN); fr_v3w(&r, p, 0x40, cf, FR_NAN); fr_v3w(&r, p, 0x50, z, FR_INF); for (int a = 0; a < 6; a++) { const float v[3] = {DP[a], DP[a], DP[a]}; fr_v3w(&r, p, 0x60 + 16 * (size_t)a, v, FR_INF); }
    fr_ptr(&r, p, 0xC0, gn, 0); fr_ptr(&r, p, 0xC8, gl, 0); fr_ptr(&r, p, 0xD0, cl, 0); fr_ptr(&r, p, 0xD8, ar, 0); fr_ptr(&r, p, 0xE8, bd, 0); fr_ptr(&r, p, 0xF0, i1, 0); fr_ptr(&r, p, 0xF8, i2, 0); fr_ptr(&r, p, 0x100, la, 0); fr_u8(&r, p, 0x11A, (unsigned)ng); fr_u8(&r, p, 0x11C, 1); fr_u8(&r, p, 0x11D, (unsigned)nc); fr_u8(&r, p, 0x11E, (unsigned)nc);
    if (windows) {      /* vidros que quebram: um registro por peca de vidro, sem desenho de rachadura */
        int W[64][2], nw = 0; for (int i = 0; i < nc && nw < 64; i++) { if (i && c->s[i].bone == c->s[i - 1].bone) continue; for (int j = 0; j < body[0].n; j++) { const FvGeo *q = &body[0].g[j]; if (strcmp(u[q->mat].s->name, "vehicle_vehglass")) continue; int has = 0; for (uint32_t v = 0; v < q->nv && !has; v++) has = q->bone[v] == c->s[i].bone; if (has && c->s[i].bone) { W[nw][0] = i; W[nw++][1] = j; break; } } }
        if (nw) { const size_t hd = 16 + 8 * (size_t)((nw + 1) & ~1) + 4, st = (hd + 15) & ~(size_t)15, tot = st + 112 * (size_t)nw; const int b = fr_new(&r, tot, 0); fr_u32(&r, b, 0, 0x56475748); fr_u16(&r, b, 4, 112); fr_u16(&r, b, 6, (unsigned)nw); fr_u32(&r, b, 8, (uint32_t)tot);
            for (int i = 0; i < nw; i++) { const size_t o = st + 112 * (size_t)i; fr_u32(&r, b, 12 + 8 * (size_t)i, (uint32_t)W[i][0]); fr_u32(&r, b, 16 + 8 * (size_t)i, (uint32_t)o); fr_f(&r, b, o + 0x30, .5); fr_f(&r, b, o + 0x34, .5); fr_f(&r, b, o + 0x3C, .5); fr_u32(&r, b, o + 0x40, 0x56475743); fr_u16(&r, b, o + 0x44, (unsigned)W[i][0]); fr_u16(&r, b, o + 0x46, (unsigned)W[i][1]); fr_u16(&r, b, o + 0x48, 1); fr_u16(&r, b, o + 0x4A, 1); fr_u16(&r, b, o + 0x62, 2); fr_f(&r, b, o + 0x64, 1.5); } fr_ptr(&r, f, 0x120, b, 0); }
        out->wins = nw;
    }
    for (int L = 0; L < 8; L++) for (int i = 0; i < all[L].n; i++) { out->geos++; out->tris += all[L].g[i].ni / 3; out->verts += all[L].g[i].nv; } out->groups = ng; out->childs = nc;
    out->bytes = fr_save(&r, 162, path, err, cap); fr_free(&r); free(grp); free(use); return out->bytes;
}
typedef struct { const FvSkel *k; const float (*li)[5]; int nl; } FgMore;      /* osso da porta; lampadas do comodo: posicao, alcance e forca */
static void fg_lights(FrOut *r, int d, const FgMore *m) {      /* pontos de luz que so valem dentro do interior, acesos o dia todo */
    if (!m->nl) return; const int b = fr_new(r, 0xA8 * (size_t)m->nl, 0); fr_list(r, d, 0xB0, b, 0, m->nl);
    for (int i = 0; i < m->nl; i++) {
        const size_t o = 0xA8 * (size_t)i; const float dir[3] = {0, 0, -1}, tan[3] = {1, 0, 0}, one[3] = {1, 1, 1}; fr_v3(r, b, o + 8, m->li[i]); fr_u8(r, b, o + 0x18, 255); fr_u8(r, b, o + 0x19, 236); fr_u8(r, b, o + 0x1A, 210); fr_f(r, b, o + 0x1C, m->li[i][4]); fr_u32(r, b, o + 0x20, 1); fr_u8(r, b, o + 0x26, 1); fr_u32(r, b, o + 0x28, 0xFFFFFF); fr_f(r, b, o + 0x2C, m->li[i][3]); fr_f(r, b, o + 0x30, 8); fr_v3(r, b, o + 0x34, dir);
        fr_f(r, b, o + 0x50, 1); fr_f(r, b, o + 0x58, 1); fr_f(r, b, o + 0x60, 1); fr_f(r, b, o + 0x68, .01); fr_f(r, b, o + 0x70, .1); fr_v3(r, b, o + 0x74, dir); fr_v3(r, b, o + 0x80, tan); fr_f(r, b, o + 0x8C, 45); fr_f(r, b, o + 0x90, 60); fr_v3(r, b, o + 0x94, one);
    }
}
static size_t fg_ydr(const char *path, const char *name, const FvSrc *g, const FvUse *u, const FvLod *lod, FvSols *c, const float *dist, const FgMore *more, float *lo, float *hi, FgDone *out, char *err, size_t cap) {
    FrOut r = {0}; int *use = malloc(((size_t)g->nm + 1) * sizeof *use); if (!use) abort(); const int ns = fg_use(g, lod, 4, u, use), d = fr_new(&r, 0xD0, 0); memset(out, 0, sizeof *out); for (int k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; } for (int L = 0; L < 4; L++) fdl_box(&lod[L], lo, hi);
    fr_head(&r, d, 1079456120); fd_shaders(&r, d, g, u, use, ns); fd_base(&r, d, lo, hi); fr_u16(&r, d, 0x9A, (unsigned)fd_models(&r, d, lod, u, g, 0, dist)); char dn[80]; snprintf(dn, sizeof dn, "%s.#dr", name); fr_ptr(&r, d, 0xA8, fr_str(&r, dn), 0); if (more && more->k) fd_skeleton(&r, d, more->k); if (more) fg_lights(&r, d, more); if (c->n) fr_ptr(&r, d, 0xC8, fb_all(&r, c, NULL, 0, NULL, NULL), 0);
    for (int L = 0; L < 4; L++) for (int i = 0; i < lod[L].n; i++) { out->geos++; out->tris += lod[L].g[i].ni / 3; out->verts += lod[L].g[i].nv; } out->childs = c->n;
    out->bytes = fr_save(&r, 165, path, err, cap); fr_free(&r); free(use); return out->bytes;
}
