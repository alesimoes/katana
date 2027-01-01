/* ---------- body/wear_cloth.c: as pecas de pano: tronco, manga, perna, saia, capa e capuz sao os mesmos cortes com outros numeros (docs/body/wardrobe.md) ----------
 * O molde sai do corpo liso com a folga pedida; a saia continua a barra em aneis com pano sobrando. Depois o pano cai de verdade (deform_cloth.c), em cima
 * do corpo e das pecas que ja estao nele: as dobras sao do caimento, nao desenho. */
/* medidas de uma parte; cm onde nao ha outra unidade. A tabela e a lingua dos catalogos: nome=valor */
#define WR_PARAMS(X) X(only, 0) X(torn, 0) \
    X(len, 0) X(radius, 0) X(pitch, 0) X(yaw, 0) X(curl, 0) X(twist, 0) X(off_x, 0) X(off_y, 0) X(off_z, 0) X(taper, 1) \
    X(torso, 0) X(sleeve, 0) X(leg, 0) X(hem, -1) X(rise, 0) X(ease, 2) X(arm_ease, 2) X(leg_ease, 2) X(cuff, 0) X(gather, 0) X(flare, 1) X(folds, 1) X(neck, 8) X(depth, 3) X(vneck, 0) X(collar, 0) X(open, 0) X(slit, 0) X(belted, 0) X(thick, 2) X(stiff, 0) \
    X(wrap, 170) X(peak, 0) X(face, 62) X(mantle, 17) \
    X(at, 0) X(from, 0) X(to, 1) X(arc, 360) X(turn, 0) X(gap, 1) X(gap2, -1) X(flute, 0) X(ridge, 0) X(bulge, 0) X(lames, 1) X(rim, 2) X(rivet, 0) X(points, 0) X(point_h, 0) X(taut, 12) X(dome, 0) X(brim, 0) X(brim_arc, 360) X(droop, 1) X(flat, 0) X(mirror, 1) \
    X(trim, 0) X(size, 1) X(old, 0) X(shine, 0) X(buttons, 0) X(lace, 0) X(quilt, 0) X(split, 0) X(stitch, 1) X(emblem_size, 22)
enum {
#define X(n, d) WP_##n,
    WR_PARAMS(X)
#undef X
    WP_N };
static const struct { const char *name; double def; } WR_PN[] = {
#define X(n, d) {#n, d},
    WR_PARAMS(X)
#undef X
};
typedef struct { char type[12], mat[16], dye[24], dye2[24], pat[16], art[200], limb[12], id[24]; double v[WP_N]; } WrPart;      /* type: cloth, cape, hood, shell, cap, skin, shoe, made, grow; art: desenho do bordado ou do brasao */
#define P_(n) (s->v[WP_##n])

/* tecido da simulacao por material */
static const BdFabric *wr_fabric(const char *mat) {
    static const char *const M[][2] = {{"wool", "wool"}, {"felt", "wool"}, {"linen", "linen"}, {"cotton", "cotton"}, {"jersey", "cotton"}, {"silk", "silk"}, {"satin", "silk"}, {"velvet", "velvet"}, {"leather", "leather"}, {"suede", "leather"}, {"fur", "velvet"}, {"denim", "denim"}, {"canvas", "canvas"}, {"mail", "chain"}, {"padded", "canvas"}, {"brocade", "velvet"}};
    static const BdFabric CH = {"chain", 6, 9000, 1e-7, .5, .004, {0, 0, 0}, 0, 0}; for (size_t i = 0; i < sizeof M / sizeof *M; i++) if (!strcmp(M[i][0], mat)) return !strcmp(M[i][1], "chain") ? &CH : bd_fabric(M[i][1]); return bd_fabric("cotton");
}
/* metade da frente ou de tras, e qual membro: um molde por pedaco, como numa costura */
static void wr_charts(const WrBody *b, WrMesh *m, int legs) {
    double *s = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) s[i] = wr_front(b, wm_w(m, i), m->r[i]); wm_split(m, s, 0); bd_free(s);
    s = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) s[i] = (.5 - wr_grp(b, wm_w(m, i), WR_ARMS)) * .1; wm_split(m, s, 0); bd_free(s);
    if (legs) { s = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) s[i] = m->r[i].y > b->waist ? 9 : m->r[i].x; if (0) wm_split(m, s, 0); for (int i = 0; i < m->n; i++) s[i] = m->r[i].x; wm_split(m, s, 0); bd_free(s); }
    for (int i = 0; i < m->nt; i++) { const int *t = m->t + 3 * i; double f = 0, a = 0, r = 0; BdV c = bv(0, 0, 0); for (int e = 0; e < 3; e++) { const float *w = wm_w(m, t[e]); f += wr_front(b, w, m->r[t[e]]); a += wr_grp(b, w, WR_ARMS) / 3; r += wr_grp(b, w, WR_ARMR) / 3; c = bv_mad(c, m->r[t[e]], 1. / 3); } m->ch[i] = (a > .5 ? r > .25 ? 4 : 2 : legs ? c.x > 0 ? 6 : 8 : 0) + (f <= 0); }
}
#define WR_CH 16
/* moldes planos: cada pedaco e aberto no plano e relaxado ate as arestas terem o comprimento que tinham no corpo */
static void wr_flatten(const WrBody *b, WrMesh *m) {
    const int n = m->n; int nc = 0; for (int i = 0; i < m->nt; i++) if (m->ch[i] >= nc) nc = m->ch[i] + 1; int *id = BD_NEW(int, n); double (*q)[2] = bd_alloc(sizeof *q * (size_t)n);
    for (int c = 0; c < nc; c++) {
        BdV mid = bv(0, 0, 0), nr = mid, up = bv(0, 1, 0); int nt = 0, k = 0; memset(id, 0, sizeof(int) * (size_t)n); for (int i = 0; i < m->nt; i++) if (m->ch[i] == c) { const int *t = m->t + 3 * i; nr = bv_add(nr, bv_cross(bv_sub(m->r[t[1]], m->r[t[0]]), bv_sub(m->r[t[2]], m->r[t[0]]))); for (int e = 0; e < 3; e++) { if (!id[t[e]]) { id[t[e]] = ++k; mid = bv_add(mid, m->r[t[e]]); } } nt++; } if (!nt) continue;
        mid = bv_mul(mid, 1. / k); nr = bv_norm(nr); double arm = 0; for (int i = 0; i < n; i++) if (id[i]) arm += wr_grp(b, wm_w(m, i), WR_ARMS) / k; if (arm > .5) up = bv_norm(bv_sub(b->arm[mid.x < 0][0], b->arm[mid.x < 0][2])); if (fabs(bv_dot(up, nr)) > .9) up = bv(0, 0, -1); up = bv_norm(bv_mad(up, nr, -bv_dot(up, nr))); const BdV ri = bv_cross(up, nr);
        /* comeco: angulo em volta de um eixo atras do pedaco, para os lados nao se dobrarem sobre si */
        double wd = 0; for (int i = 0; i < n; i++) if (id[i]) wd = fmax(wd, fabs(bv_dot(bv_sub(m->r[i], mid), ri))); double back = 0; for (int i = 0; i < n; i++) if (id[i]) back = fmin(back, bv_dot(bv_sub(m->r[i], mid), nr)); const double R = fmax(-back, .2 * wd) + .02;
        for (int i = 0; i < n; i++) if (id[i]) { const BdV d = bv_sub(m->r[i], mid); const double x = bv_dot(d, ri), z = bv_dot(d, nr) + R; q[i][0] = atan2(x, fmax(z, .3 * R)) * (R + .5 * wd) * .8; q[i][1] = bv_dot(d, up); }
        int ne = 0, *E = BD_NEW(int, 6 * nt); BdKV *kv = BD_NEW(BdKV, 3 * nt); int nk = 0; for (int i = 0; i < m->nt; i++) if (m->ch[i] == c) for (int e = 0; e < 3; e++) { const int a = m->t[3 * i + e], z = m->t[3 * i + (e + 1) % 3]; kv[nk].k = bd_ekey(a, z); kv[nk++].v = 0; } qsort(kv, (size_t)nk, sizeof *kv, bkv_cmp); for (int i = 0; i < nk; i++) if (!i || kv[i].k != kv[i - 1].k) { E[2 * ne] = (int)(kv[i].k >> 32); E[2 * ne + 1] = (int)(kv[i].k & 0xffffffffu); ne++; } bd_free(kv);
        double *L = BD_NEW(double, ne); for (int i = 0; i < ne; i++) L[i] = bv_dist(m->r[E[2 * i]], m->r[E[2 * i + 1]]);
        for (int it = 0; it < 500; it++) for (int z = 0; z < ne; z++) { const int i = it & 1 ? ne - 1 - z : z, a = E[2 * i], v = E[2 * i + 1]; const double dx = q[v][0] - q[a][0], dy = q[v][1] - q[a][1], l = sqrt(dx * dx + dy * dy) + 1e-9, f = .5 * .8 * (l - L[i]) / l; q[a][0] += dx * f; q[a][1] += dy * f; q[v][0] -= dx * f; q[v][1] -= dy * f; }
        for (int i = 0; i < m->nt; i++) if (m->ch[i] == c) for (int e = 0; e < 3; e++) { m->uv[6 * i + 2 * e] = q[m->t[3 * i + e]][0]; m->uv[6 * i + 2 * e + 1] = q[m->t[3 * i + e]][1]; }
        bd_free(E); bd_free(L);
    }
    bd_free(id); bd_free(q);
}
/* distancia de cada ponto ate cada tipo de borda, no molde */
static void wr_edges(const WrBody *b, WrMesh *m, double hem_y, double top_y) {
    int *tw = wm_twins(m), ns = 0, cs = 0; typedef struct { BdV a, d; double l2; int k; } S; S *s = NULL;
    for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < 0) { const int a = m->t[i], c = m->t[WM_NEXT(i)]; const BdV p = m->r[a], d = bv_sub(m->r[c], p); const double arm = wr_grp(b, wm_w(m, a), WR_ARMS), y = p.y; BD_PUSH(s, ns, cs); s[ns].a = p; s[ns].d = d; s[ns].l2 = bv_dot(d, d) + 1e-18; s[ns].k = arm > .5 ? WA_CUFF : y < hem_y + .03 || (wr_grp(b, wm_w(m, a), WR_LEGS) > .5 && y < b->crotch - .08 && fabs(d.y) < .7 * sqrt(s[ns].l2)) ? WA_HEM : WA_NECK; (void)top_y; ns++; }
    for (int i = 0; i < m->n; i++) { double q[WA_N] = {1, 1, 1}; for (int k = 0; k < ns; k++) { const BdV e = bv_sub(m->r[i], s[k].a); const double t = bd_clamp(bv_dot(e, s[k].d) / s[k].l2, 0, 1), D = bv_dist(e, bv_mul(s[k].d, t)); if (D < q[s[k].k]) q[s[k].k] = D; } for (int k = 0; k < WA_N; k++) m->a[WA_N * i + k] = (float)q[k]; }
    bd_free(tw); bd_free(s);
}
/* pano que cai: gravidade, atrito e contato com tudo o que esta por baixo. pin: 1 = preso onde esta, a pin_gap do corpo. room: quanto cada ponto pode sair do corte (metade disso para baixo e para cima):
 * o corte ja tem o tamanho certo, a queda so faz as dobras; solto, o vestido escorregava do ombro e a capa se torcia */
static void wr_drape(const WrBody *b, WrMesh *m, const char *mat, const char *pin, double pin_gap, double secs, const double *room) {
    BdMesh q = wm_bd(m); BdCloth *c = bd_cloth_new(); BdCol *col = bd_col_new(&b->sol); const BdFabric *f = wr_fabric(mat); q.p = BD_NEW(BdV, m->n); memcpy(q.p, m->p, sizeof(BdV) * (size_t)m->n); bd_cloth_add(c, &q, f, .35);
    for (int i = 0; i < m->n; i++) if (pin && pin[i]) { if (pin[i] == 2) c->im[i] = 0; else bd_cloth_pin(c, i, col, pin_gap); } bd_cloth_ready(c); c->damp = 2.2; const BdV g = c->g; c->self = 0; c->rough = 1;      /* dobras rasas e bracos abertos: o pano quase nao se toca, e procurar isso custava mais que todo o resto */
    const int F = (int)(secs * 45); for (int i = 0; i < F; i++) { c->g = bv_mul(g, bd_smooth(0, 12, i)); bd_cloth_frame(c, col, 1 / 60., 6); for (int v = 0; v < m->n; v++) { BdV d = bv_sub(c->x[v], m->p[v]); const double r = room[v], y = bd_clamp(d.y, -.5 * r, .5 * r); BdV e = bv(d.x, 0, d.z); const double l = bv_len(e); if (l > r) e = bv_mul(e, r / l); if (l <= r && y == d.y) continue; e.y = y; c->x[v] = bv_add(m->p[v], e); c->v[v] = bv_mul(c->v[v], .5); } if (i > F / 2 && bd_vmax_of(c) < .05) break; }
    /* so as dobras largas ficam: o amassado miudo de um pano que ainda nao assentou parece papel */
    { int *tw = wm_twins(m), *k = BD_NEW(int, m->n); BdV *d = BD_NEW(BdV, m->n), *s = BD_NEW(BdV, m->n); for (int i = 0; i < m->n; i++) d[i] = bv_sub(c->x[i], m->p[i]); for (int it = 0; it < 14; it++) { memset(s, 0, sizeof(BdV) * (size_t)m->n); memset(k, 0, sizeof(int) * (size_t)m->n); for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < i) { const int a = m->t[i], z = m->t[WM_NEXT(i)]; s[a] = bv_add(s[a], d[z]); s[z] = bv_add(s[z], d[a]); k[a]++; k[z]++; } for (int i = 0; i < m->n; i++) if (k[i] && !(pin && pin[i])) d[i] = bv_lerp(d[i], bv_mul(s[i], 1. / k[i]), .6); } for (int i = 0; i < m->n; i++) c->x[i] = bv_add(m->p[i], d[i]); bd_free(tw); bd_free(k); bd_free(d); bd_free(s); }
    bd_repair(c->x, c->t, c->nt, col, 12); memcpy(m->p, c->x, sizeof(BdV) * (size_t)m->n); bd_free(q.p);
}
/* saia: aneis abaixo da linha `lp`, com pano sobrando em ondas. Devolve nada: tudo entra em m */
static void wr_skirt(const WrBody *b, WrMesh *m, const int *lp, int nl, double y1, const WrPart *s, uint32_t *rng) {
    const double y0 = m->p[lp[0]].y, D = y0 - y1, step = .0145; const int rings = (int)ceil(D / step); double len = 0; for (int i = 0; i < nl; i++) len += bv_dist(m->p[lp[i]], m->p[lp[(i + 1) % nl]]); const double fl = P_(flare) / 10, far_ = len + 2 * BD_PI * fl * D * .7; int M = (int)(.5 * (len + far_) / step); if (M > 260) M = 260;
    BdV *B = BD_NEW(BdV, M), *N = BD_NEW(BdV, M); double *o = BD_NEW(double, M), *wv = BD_NEW(double, M), run = 0; int j = 0; const double kf[3] = {9 + floor(3 * hw_rnd(rng)), 14 + floor(4 * hw_rnd(rng)), 21 + floor(5 * hw_rnd(rng))}, ph[3] = {6.28 * hw_rnd(rng), 6.28 * hw_rnd(rng), 6.28 * hw_rnd(rng)};
    for (int i = 0; i < M; i++) { const double want = len * i / M; double l = bv_dist(m->p[lp[j]], m->p[lp[(j + 1) % nl]]); while (run + l < want && j < nl - 1) { run += l; j++; l = bv_dist(m->p[lp[j]], m->p[lp[(j + 1) % nl]]); } B[i] = bv_lerp(m->p[lp[j]], m->p[lp[(j + 1) % nl]], bd_clamp((want - run) / (l + 1e-12), 0, 1)); }
    BdV c = bv(0, 0, 0); for (int i = 0; i < M; i++) c = bv_mad(c, B[i], 1. / M); for (int i = 0; i < M; i++) { const BdV t = bv_sub(B[(i + 3) % M], B[(i + M - 3) % M]); N[i] = bv_norm(bv(-t.z, 0, t.x)); if (bv_dot(N[i], bv_sub(B[i], c)) < 0) N[i] = bv_mul(N[i], -1); } for (int it = 0; it < 12; it++) for (int i = 0; i < M; i++) N[i] = bv_norm(bv_add(bv_add(N[(i + M - 1) % M], bv_mul(N[i], 2)), N[(i + 1) % M]));
    for (int i = 0; i < M; i++) { const double a = 2 * BD_PI * i / M; wv[i] = .5 * cos(kf[0] * a + ph[0]) + .35 * cos(kf[1] * a + ph[1]) + .25 * cos(kf[2] * a + ph[2]); }
    int *prev = BD_NEW(int, nl), np = nl; memcpy(prev, lp, sizeof(int) * (size_t)nl);
    for (int r = 1; r <= rings; r++) {
        const double y = y0 - D * r / rings, d = y0 - y; double h[96]; for (int k = 0; k < 96; k++) h[k] = -9; for (int i = 0; i < b->sol.n; i++) { const BdV p = b->sol.p[i]; if (fabs(p.y - y) > .02 || fabs(p.x) > .42) continue; if (y > b->crotch - .25 && fabs(p.x) > .30) continue; for (int k = 0; k < 96; k++) { const double a = 2 * BD_PI * k / 96, q = p.x * cos(a) + p.z * sin(a); if (q > h[k]) h[k] = q; } }
        int *now = BD_NEW(int, M); const double amp = P_(folds) * .012 * bd_smooth(0, .45, d) * (1 + .6 * fl);
        for (int i = 0; i < M; i++) { double a = atan2(N[i].z, N[i].x) / (2 * BD_PI) * 96; if (a < 0) a += 96; const int k = (int)a % 96; const double f = a - floor(a), H = h[k] * (1 - f) + h[(k + 1) % 96] * f; double w = fl * d; if (H > -8) w = fmax(w, H + .012 - (B[i].x * N[i].x + B[i].z * N[i].z)); o[i] = w > o[i] - .004 ? w : o[i] - .004; }
        for (int it = 0; it < 3; it++) for (int i = 0; i < M; i++) o[i] = fmax(o[i], (o[(i + M - 1) % M] + o[(i + 1) % M]) / 2);
        for (int i = 0; i < M; i++) {
            const BdV p = bv_mad(bv(B[i].x, y, B[i].z), N[i], o[i] + amp * (1 + wv[i])); const int v = now[i] = wm_vert(m, p); float *w = wm_w(m, v); const double L = bd_smooth(-.07, .07, p.x), k = .96 * bd_smooth(-.10, .09, d + (b->crotch + .09 - y0)), sh = .72 * bd_smooth(b->knee + .08, b->knee - .18, y);
            for (int q = 0; q < b->nb; q++) { const char *n = b->B[q].name; if (!strcmp(n, "pelvis")) w[q] += (float)(1 - k); const double g = b->side[q] == 0 ? L : b->side[q] == 1 ? 1 - L : 0; if (!strncmp(n, "thigh", 5)) w[q] += (float)(k * g * (1 - sh)); if (!strncmp(n, "shin", 4)) w[q] += (float)(k * g * sh); }
        }
        wm_zip(m, prev, np, now, M, 1, 0); bd_free(prev); prev = now; np = M;
    }
    bd_free(prev); bd_free(B); bd_free(N); bd_free(o); bd_free(wv);
}
/* borda fechada na altura y: vertices em ordem, no sentido em que o tecido acaba */
static int wr_loop_at(const WrMesh *m, double y, int **out) {
    int *tw = wm_twins(m), *nx = BD_NEW(int, m->n), st = -1, n = 0; for (int i = 0; i < m->n; i++) nx[i] = -1; for (int i = 0; i < 3 * m->nt; i++) if (tw[i] < 0) { const int a = m->t[i], b = m->t[WM_NEXT(i)]; if (fabs(m->r[a].y - y) < 3e-4 && fabs(m->r[b].y - y) < 3e-4) nx[a] = b; }
    int best = 0; char *seen = BD_NEW(char, m->n); for (int i = 0; i < m->n; i++) if (nx[i] >= 0 && !seen[i]) { int k = 0; for (int v = i; v >= 0 && !seen[v]; v = nx[v]) { seen[v] = 1; k++; } if (k > best) { best = k; st = i; } }
    int *l = BD_NEW(int, best + 1); if (st >= 0) for (int v = st; v >= 0 && n < best; v = nx[v]) { l[n++] = v; if (nx[v] == st) break; } bd_free(tw); bd_free(nx); bd_free(seen); *out = l; return n;
}
static int wr_hard(const char *mat);
static void wr_rigid(const WrBody *b, WrMesh *m, int v0, int v1, const char *bone, int side);
/* calca e bermuda: abaixo do gancho cada perna fica do seu lado, no lugar e nos pesos. Sem isso a coxa grossa amassava o pano de uma dentro do da outra */
static void wr_apart(const WrBody *b, WrMesh *m) {
    for (int i = 0; i < m->n; i++) { const double y = m->r[i].y, x = m->r[i].x; if (y > b->crotch + .01 || fabs(x) < 1e-4) continue; const int sd = x < 0;
        if (y < b->crotch - .025) m->p[i].x = sd ? fmin(m->p[i].x, -.005) : fmax(m->p[i].x, .005);
        float *w = wm_w(m, i); for (int q = 0; q < b->nb; q++) if (w[q] > 0 && b->side[q] == !sd) { const char *n = b->B[q].name; for (int z = 0; z < b->nb; z++) if (b->side[z] == sd && !strncmp(n, b->B[z].name, strlen(n) - 1)) { w[z] += w[q]; w[q] = 0; break; } } }
}
/* tronco, mangas, pernas e saia; de metal, uma chapa com o mesmo corte */
static WrMesh *wr_cloth(WrBody *b, const WrPart *s, uint32_t *rng) {
    WrMesh *m = wm_copy(b->skin); const int legs = P_(leg) > 0, torso = P_(torso) > 0; const double K = P_(size) / 100, hem = wr_level(b, P_(hem) < 0 ? .75 : P_(hem)), ycut = b->crotch + .09, top = b->waist + P_(rise) / 100, yb = b->waist; const int skirt = !legs && hem < ycut, plate = wr_hard(s->mat); double *k = BD_NEW(double, m->n), *q;
    /* folga por lugar, alisar o que e do corpo e nao do pano, e sair da pele */
    const double loose = fmax(P_(ease), fmax(torso && P_(sleeve) > .06 ? P_(arm_ease) : 0, legs ? P_(leg_ease) : 0)); BdV *nr = wm_normals(m);
    for (int i = 0; i < m->n; i++) { const float *w = wm_w(m, i); const double a = wr_grp(b, w, WR_ARMS), l = wr_grp(b, w, WR_LEGS); BdV p = m->p[i]; const int sd = p.x < 0; const double ta = a > .01 ? wr_limb(b->arm[sd], p, NULL, NULL) : 0, tl = l > .01 ? wr_limb(b->leg[sd], p, NULL, NULL) : 0; const double ea = P_(arm_ease) + P_(cuff) * bd_smooth(.6, 1.9, ta), el = P_(leg_ease) - (P_(gather) > 0 ? (P_(leg_ease) - .8) * bd_smooth(P_(leg) - .35, P_(leg), tl) : 0); k[i] = (a * ea + l * (legs ? el : P_(ease)) + (1 - bd_clamp(a + l, 0, 1)) * P_(ease)) * K; k[i] = fmax(k[i], .002); }
    if (plate) for (int z = 0; z < 10; z++) { wm_smooth(m, (int)P_(taut), NULL, .5); wr_push(b, m, .003, 2); }      /* a chapa nao entra nas concavidades do corpo */
    else wm_smooth(m, loose > 1.2 ? 14 : 4, NULL, .5); for (int z = 0; z < 4; z++) { for (int i = 0; i < m->n; i++) m->p[i] = bv_mad(m->p[i], nr[i], k[i] / 4); wm_smooth(m, loose > 1.2 ? 2 : 1, NULL, .4); } bd_free(nr); wr_push(b, m, fmin(.004 + P_(thick) / 1000, .008), 4); memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); bd_free(k);
    /* cortes: manga, perna, cintura ou barra, gola */
    #define CUT(expr) do { q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { const BdV p = m->r[i]; const float *w = wm_w(m, i); (void)p; (void)w; q[i] = (expr); } wm_split(m, q, 1); bd_free(q); if (!m->nt) bd_fail("change the length of the piece", "nothing is left of the garment"); } while (0)
    if (torso) { if (P_(sleeve) < .06) CUT(((plate ? .40 : .45) - wr_grp(b, w, WR_ARMS)) * .1); else CUT(wr_grp(b, w, WR_ARMS) < .5 ? .2 : (P_(sleeve) - wr_limb(b->arm[p.x < 0], p, NULL, NULL)) * .25); }
    if (legs) CUT(wr_grp(b, w, WR_LEGS) < .5 ? .3 : (P_(leg) - wr_limb(b->leg[p.x < 0], p, NULL, NULL)) * .4); else if (!skirt) CUT(p.y - hem); else CUT(p.y - ycut);
    if (!torso) { CUT((.45 - wr_grp(b, w, WR_ARMS)) * .1); CUT(top - p.y); }      /* as maos descem abaixo da cintura */
    if (skirt) { int *lp, nl = wr_loop_at(m, ycut, &lp); if (nl < 20) bd_fail("change the length of the piece", "the skirt has no line to start from"); wr_skirt(b, m, lp, nl, hem, s, rng); bd_free(lp); double *z = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) z[i] = exp(-pow((m->p[i].y - ycut) / .045, 2)); wm_smooth(m, 16, z, .5); wr_push(b, m, .004, 2); memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); bd_free(z); }
    if (torso) { const double wd = P_(neck) / 100, dp = P_(depth) / 100, c = P_(collar) / 100, h0 = b->neck.y + .012 + c, zn = b->neck.z; const int V = P_(vneck) > 0; CUT((fabs(p.x) < .16 && p.y > b->neck.y - .30 ? h0 - bd_smooth(-.02, .05, p.z - zn) * dp * (V ? fmax(0, 1 - fabs(p.x) / wd) : sqrt(fmax(0, 1 - p.x * p.x / (wd * wd)))) : h0 + .02) - p.y); }
    if (P_(open) > 0) CUT(p.z > wr_zc(b, p.y) ? fabs(p.x) - P_(open) / 200 : .3);
    if (P_(slit) > 0 && skirt) { const double ys = b->crotch + .02; CUT(p.y > ys || (P_(slit) < 2 && p.z > 0) ? .1 : fabs(p.x) - .004); }
    wr_charts(b, m, legs); wr_flatten(b, m); wr_edges(b, m, hem, top);
    /* cair */
    if (loose >= .9 && P_(stiff) < 1) {
        char *pin = BD_NEW(char, m->n); int np = 0; for (int i = 0; i < m->n; i++) { const float *w = wm_w(m, i); const double y = m->r[i].y; int z = 0; if (P_(belted) > 0 && torso && fabs(y - yb) < .009) z = 1; if (!torso && y > top - .004) z = 1; if (P_(cuff) < 0 && m->a[WA_N * i + WA_CUFF] < .004 && wr_grp(b, w, WR_ARMS) > .5) z = 1; if (legs && P_(gather) > 0 && m->a[WA_N * i + WA_HEM] < .004) z = 1; if (torso && P_(open) > 0 && y > b->neck.y - .03 && m->a[WA_N * i + WA_NECK] < .004) z = 1; pin[i] = (char)z; np += z; }
        double *room = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { const float *w = wm_w(m, i); const double a = wr_grp(b, w, WR_ARMS), y = m->r[i].y, e = a > .5 ? P_(arm_ease) + fmax(P_(cuff), 0) * bd_smooth(1, 2, wr_limb(b->arm[m->r[i].x < 0], m->r[i], NULL, NULL)) : legs && wr_grp(b, w, WR_LEGS) > .5 ? P_(leg_ease) : P_(ease); room[i] = .004 + .006 * e; if (skirt && a < .5) room[i] += .13 * fmax(0, ycut + .05 - y); }
        wr_drape(b, m, s->mat, np ? pin : NULL, .003 + P_(thick) / 1000, 1.5, room); bd_free(room); bd_free(pin); wm_loop(m);
    } else { wm_loop(m); }
    if (plate) { for (int i = 0; i < m->n; i++) { const double f = bd_smooth(0, .05, m->p[i].z - wr_zc(b, m->p[i].y)); m->p[i].z += f * (P_(ridge) * .01 * exp(-fabs(m->p[i].x) / .035) + P_(bulge) * .01 * exp(-pow((m->p[i].y - b->waist - .12) / .10, 2) - pow(m->p[i].x / .13, 2))); } wr_rigid(b, m, 0, m->n, NULL, -1); }
    wr_push(b, m, .005, 3); if (!plate) { for (int z = 0; z < 2; z++) { wm_smooth(m, 2, NULL, .4); wr_push(b, m, .005, 3); } wm_ease(m, 6); } if (legs) wr_apart(b, m); return m;
}
/* capa: um pano visto de tras. Comeca nos ombros, contorna o pescoco e cai por tras dos bracos */
static WrMesh *wr_cape(WrBody *b, const WrPart *s, uint32_t *rng) {
    WrMesh *m = wm_new(b->nb); const double y1 = wr_level(b, P_(hem) < 0 ? 2.7 : P_(hem)), xs = fabs(b->arm[0][0].x) * (1.02 + .35 * bd_clamp((P_(wrap) - 120) / 120, 0, 1)), rn = .068, step = .0145, gap = .012, spread = .30 + P_(flare) * .14; const int nu = (int)(2.5 * xs / step) | 1; int *row = NULL, *prev = NULL; double z0 = 0;
    const double yt = b->arm[0][0].y, zb = b->neck.z; const int nt = 11; int rows = 0; double *zz = BD_NEW(double, nu), *yy = BD_NEW(double, nu), f1 = 6.28 * hw_rnd(rng), f2 = 6.28 * hw_rnd(rng);
    for (int j = 0; ; j++) {
        row = BD_NEW(int, nu); const int fall = j >= nt; const double d = fall ? (j - nt + 1) * step : 0; int end = 0;
        for (int i = 0; i < nu; i++) {
            const double u = 2. * i / (nu - 1) - 1, x0 = u * xs, ax = fabs(x0), start = ax < rn ? zb - sqrt(rn * rn - ax * ax) * 1.15 : zb + .045 * bd_smooth(rn, rn + .05, ax), back = zb - .085; BdV p;
            if (!fall) { const double t = (double)j / (nt - 1), z = start + (fmin(back, start - .03) - start) * t; const double h = wr_ray(b, bv(x0, b->neck.y + .25, z), bv(0, -1, 0), .7, WR_TORSO | WR_ARMS, 0); p = bv(x0, h > 0 ? b->neck.y + .25 - h + gap : yt, z); p.y = fmin(p.y, b->neck.y + .02); zz[i] = z; yy[i] = p.y; }
            else { const double x = x0 * (1 + spread * bd_smooth(0, .9, d)), y = yy[i] - d - .02 * (1 - ax / xs) * 0; const double h = wr_ray(b, bv(x, y, -1.2), bv(0, 0, 1), 1.3, WR_ALL, 0); double z = zz[i] - .0012 * bd_smooth(0, .2, d); if (h > 0) z = fmin(z, -1.2 + h - gap - .004); zz[i] = fmin(z, zz[i] + .003); p = bv(x, y, zz[i] - P_(folds) * .012 * bd_smooth(0, .4, d) * (1 + .6 * cos(9 * u * 3.1 + f1) + .4 * cos(15 * u * 3.1 + f2))); if (y < y1) end = 1; if (y < y1) p.y = y1 - .002 * (y1 - y); }
            row[i] = wm_vert(m, p);
        }
        for (int i = 0; prev && i + 1 < nu; i++) { wm_tri(m, prev[i], prev[i + 1], row[i + 1], 0); wm_tri(m, prev[i], row[i + 1], row[i], 0); } bd_free(prev); prev = row; rows++; if (end || rows > 240) break;
    }
    (void)z0; bd_free(prev); bd_free(zz); bd_free(yy);
    for (int i = 0; i < m->n; i++) { const double y = m->p[i].y; float *w = wm_w(m, i); wr_skinw(b, g_wr_nude, m->p[i], w); const double k = bd_smooth(yt - .02, yt - .22, y); double low = bd_smooth(b->waist + .1, b->crotch - .1, y); const double leg = bd_smooth(b->waist, b->knee, y); for (int q = 0; q < b->nb; q++) { w[q] *= (float)(1 - k); if (b->grp[q] == 1) { w[q] *= .5f; } const char *n = b->B[q].name; if (!strcmp(n, "chest")) w[q] += (float)(k * (1 - low)); if (!strcmp(n, "spine_1")) w[q] += (float)(k * low * (1 - leg)); if (!strcmp(n, "pelvis")) w[q] += (float)(k * low * leg * .4); if (!strncmp(n, "thigh", 5)) { const double L = bd_smooth(-.16, .16, m->p[i].x); w[q] += (float)(k * low * leg * .6 * (b->side[q] ? 1 - L : L)); } } float t = 0; for (int q = 0; q < b->nb; q++) t += w[q]; for (int q = 0; q < b->nb; q++) w[q] /= t; }
    wm_smooth(m, 10, NULL, .5); wr_push(b, m, .008, 3); wm_smooth(m, 3, NULL, .4);
    /* a borda da frente entra na conta da gola; um molde so */
    memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); for (int i = 0; i < m->n; i++) { const int j = i / nu, c = i % nu; const double e = (c < nu - 1 - c ? c : nu - 1 - c) * step; m->a[WA_N * i + WA_NECK] = (float)fmin(e, j * .013); m->a[WA_N * i + WA_HEM] = (float)((rows - 1 - j) * step); m->a[WA_N * i + WA_CUFF] = 1; }
    wr_flatten(b, m); char *pin = BD_NEW(char, m->n); for (int i = 0; i < nu * 2; i++) pin[i] = abs(i % nu - nu / 2) > nu / 6 || i < nu ? 2 : 0; double *room = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) room[i] = .006 + .12 * fmax(0, yt - m->p[i].y); wr_drape(b, m, s->mat, pin, .01, 1.8, room); bd_free(room); bd_free(pin); wm_loop(m); for (int z = 0; z < 2; z++) { wm_smooth(m, 5, NULL, .5); wr_push(b, m, .005, 2); } wm_smooth(m, 2, NULL, .4); wm_ease(m, 10); return m;
}
/* capuz ou coifa: casca em volta da cabeca, aberta no rosto, que desce ate os ombros */
static WrMesh *wr_hood(WrBody *b, const WrPart *s, uint32_t *rng) {
    (void)rng; WrMesh *m = wm_new(b->nb); const BdV C = bv(0, b->head.y + .045, b->head.z - .012); const double fa = P_(face) * BD_PI / 180, gap = P_(gap) / 100; const int NT = 58, NF = 96; double *R = BD_NEW(double, (NT + 1) * NF); const BdV F = bv_norm(bv(0, -.10, 1)), U = bv_norm(bv_mad(bv(0, 1, 0), F, -F.y)), S = bv_cross(U, F);
    #define HD(i, j) bv_add(bv_mul(F, cos(th[i])), bv_mul(bv_add(bv_mul(U, cos(2 * BD_PI * (j) / NF)), bv_mul(S, sin(2 * BD_PI * (j) / NF))), sin(th[i])))
    double th[60]; for (int i = 0; i <= NT; i++) th[i] = .55 + (BD_PI - .55 - .015) * i / NT; for (int i = 0; i <= NT; i++) for (int j = 0; j < NF; j++) { const double h = wr_ray(b, C, HD(i, j), .42, WR_HEAD | WR_TORSO | WR_ARMS, 1); R[i * NF + j] = h > 0 ? h : .42; }
    /* estica como pano: cada ponto fica no minimo na media dos vizinhos */
    for (int it = 0; it < 30; it++) for (int i = 0; i <= NT; i++) for (int j = 0; j < NF; j++) { const double a = (R[i * NF + (j + 1) % NF] + R[i * NF + (j + NF - 1) % NF]) / 2, c = i && i < NT ? (R[(i - 1) * NF + j] + R[(i + 1) * NF + j]) / 2 : i ? R[(i - 1) * NF + j] : R[(i + 1) * NF + j]; const double v = (a + c) / 2; if (v > R[i * NF + j]) R[i * NF + j] = v; }
    int *id = BD_NEW(int, (NT + 1) * NF); for (int i = 0; i <= NT; i++) for (int j = 0; j < NF; j++) { const BdV d = HD(i, j); const double pk = P_(peak) / 100 * exp(-pow(acos(bd_clamp(bv_dot(d, bv_norm(bv(0, .55, -.85))), -1, 1)) / .42, 2)); id[i * NF + j] = wm_vert(m, bv_mad(C, d, R[i * NF + j] + gap + pk)); }
    for (int i = 0; i < NT; i++) for (int j = 0; j < NF; j++) { const int a = id[i * NF + j], c = id[i * NF + (j + 1) % NF], d = id[(i + 1) * NF + j], e = id[(i + 1) * NF + (j + 1) % NF]; wm_tri(m, a, d, c, 0); wm_tri(m, c, d, e, 0); }
    { const int ap = wm_vert(m, bv(0, 0, 0)); BdV q = bv(0, 0, 0); for (int j = 0; j < NF; j++) q = bv_mad(q, m->p[id[NT * NF + j]], 1. / NF); m->p[ap] = m->r[ap] = q; for (int j = 0; j < NF; j++) wm_tri(m, id[NT * NF + j], ap, id[NT * NF + (j + 1) % NF], 0); }
    { const BdV u = bv_sub(m->p[id[(NT / 2) * NF]], C), n = bv_cross(bv_sub(m->p[m->t[3 * (NT / 2 * NF * 2) + 1]], m->p[m->t[3 * (NT / 2 * NF * 2)]]), bv_sub(m->p[m->t[3 * (NT / 2 * NF * 2) + 2]], m->p[m->t[3 * (NT / 2 * NF * 2)]])); if (bv_dot(u, n) < 0) for (int i = 0; i < m->nt; i++) { const int t = m->t[3 * i]; m->t[3 * i] = m->t[3 * i + 1]; m->t[3 * i + 1] = t; } }
    for (int i = 0; i < m->n; i++) wr_skinw(b, g_wr_nude, m->p[i], wm_w(m, i)); double *q;
    const double mr = P_(mantle) / 100; { q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { const BdV d = bv_sub(m->p[i], C); const double an = acos(bd_clamp(bv_dot(bv_norm(d), F), -1, 1)), vert = bv_dot(bv_norm(d), U); q[i] = d.y < -.115 ? .1 : (an - fa * (vert > 0 ? .80 : 1)) * .12; } wm_split(m, q, 1); bd_free(q); }
    { q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) { const BdV p = m->p[i]; const double r = hypot(p.x, (p.z - b->neck.z) * 1.15); q[i] = p.y > C.y - .03 ? .1 : mr - r - .6 * fmax(0, b->neck.y - .09 - p.y); } wm_split(m, q, 1); bd_free(q); wm_largest(m); wm_smooth(m, 8, NULL, .5); wr_push(b, m, .003, 2); }
    memcpy(m->r, m->p, sizeof(BdV) * (size_t)m->n); q = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) q[i] = m->r[i].x; wm_split(m, q, 0); bd_free(q); for (int i = 0; i < m->nt; i++) m->ch[i] = m->r[m->t[3 * i]].x + m->r[m->t[3 * i + 1]].x + m->r[m->t[3 * i + 2]].x > 0 ? 0 : 1;
    wr_flatten(b, m); wr_edges(b, m, b->neck.y - .02, 9); if (P_(stiff) < 1) { double *room = BD_NEW(double, m->n); for (int i = 0; i < m->n; i++) room[i] = .012; wr_drape(b, m, s->mat, NULL, .01, .8, room); bd_free(room); } wm_loop(m); wr_push(b, m, .003, 2); wm_ease(m, 12); bd_free(R); bd_free(id); return m;
}
#undef P_
