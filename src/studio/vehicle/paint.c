/* ---------- studio/vehicle/paint.c: folha de UV da pintura e o desenho ----------
 * Cinco vistas planas (esquerda, direita, cima, frente, tras) lado a lado, todas na mesma escala: sem sobreposicao e com texel igual no carro inteiro.
 * O desenho e avaliado no ponto 3D de cada texel, entao atravessa portas, frestas e vistas sem emenda. */
typedef struct { double m, k, x[5], y[5]; } VhAtlas;      /* m: metros do lado da folha; canto de cada vista em metros */
enum { VC_LEFT, VC_RIGHT, VC_TOP, VC_FRONT, VC_REAR };
static VhAtlas vh_atlas(const VhSpec *s) { VhAtlas a; memset(&a, 0, sizeof a); const double g = .03, L = s->L + .10, h = s->H - s->clear + .08, w = s->W + .10; a.m = fmax(L, 2 * w) + 2 * g; a.m = fmax(a.m, 2 * h + w + h + 5 * g); a.x[0] = a.x[1] = a.x[2] = a.x[3] = g; a.x[4] = 2 * g + w; a.y[0] = g; a.y[1] = 2 * g + h; a.y[2] = 3 * g + 2 * h; a.y[3] = a.y[4] = 4 * g + 2 * h + w; a.k = 1 / a.m; return a; }
static void vh_uv_at(const VhAtlas *a, const VhSpec *s, int ch, GV3 p, float *uv) {
    const double L = s->L / 2 + .05, w = s->W / 2 + .05, top = s->H + .04; double x, y; switch (ch) { case VC_LEFT: x = L - p.z; y = top - p.y; break; case VC_RIGHT: x = L + p.z; y = top - p.y; break; case VC_TOP: x = L - p.z; y = w + p.x; break; case VC_FRONT: x = w + p.x; y = top - p.y; break; default: x = w - p.x; y = top - p.y; }
    uv[0] = (float)((a->x[ch] + x) * a->k); uv[1] = (float)((a->y[ch] + y) * a->k);
}
static int vh_chart(GV3 n) { if (fabs(n.x) >= .5) return n.x > 0 ? VC_LEFT : VC_RIGHT; if (n.y > .55) return VC_TOP; return n.z > 0 ? VC_FRONT : VC_REAR; }
static void vh_paint_uv(HsSurf *s, const VhAtlas *a, const VhSpec *sp) {      /* vertice na divisa de duas vistas e repetido */
    int *id[5]; const int nv = s->nv; for (int c = 0; c < 5; c++) { id[c] = GEO_NEW(int, nv + 1); memset(id[c], -1, sizeof(int) * (size_t)nv); } char *used = GEO_NEW(char, nv + 1);
    for (int i = 0; i < s->nt; i++) { int *t = s->t[i]; if (s->mat[i] != VM_PAINT) { for (int k = 0; k < 3; k++) if (t[k] < nv) used[t[k]] = used[t[k]] ? used[t[k]] : 9; continue; } GV3 n = gv(0, 0, 0); for (int k = 0; k < 3; k++) n = gv_add(n, s->h[t[k]]); const int c = vh_chart(gv_norm(n));
        for (int k = 0; k < 3; k++) { const int v = t[k]; if (id[c][v] < 0) { int w = v; if (used[v]) { w = hs_v(s, s->p[v], s->n[v], s->st[v][0], s->st[v][1]); s->h[w] = s->h[v]; s->q[w] = s->q[v]; } else used[v] = 1; id[c][v] = w; vh_uv_at(a, sp, c, s->q[v], s->uv[w]); } s->t[i][k] = id[c][v]; } }
    for (int c = 0; c < 5; c++) free(id[c]); free(used);
}

/* fecha a folha: a aba da fresta (invisivel de frente) passa para a tinta lisa; peca solta (retrovisor, macaneta, antena) e o que ainda cruzar
 * vao para o quadrado livre a direita. Devolve quantos cruzamentos restaram; -1 = nao coube */
static double vh_uv_area(const HsSurf *s, const int *t) { const double ax = s->uv[t[1]][0] - s->uv[t[0]][0], ay = s->uv[t[1]][1] - s->uv[t[0]][1], bx = s->uv[t[2]][0] - s->uv[t[0]][0], by = s->uv[t[2]][1] - s->uv[t[0]][1]; return -.5 * (ax * by - ay * bx); }
static GeoMesh *vh_uv_flat(const HsSurf *s, const uint8_t *st, int want, int **list) { GeoMesh *g = geo_new(); *list = GEO_NEW(int, s->nt + 1); int n = 0; geo_attr(g, GEO_UV); for (int i = 0; i < s->nt; i++) if (st[i] == want) { int v[3]; for (int k = 0; k < 3; k++) v[k] = geo_vert(g, want == 1 ? gv(s->uv[s->t[i][k]][0], 1. - s->uv[s->t[i][k]][1], 0) : s->p[s->t[i][k]]); const int t = geo_tri(g, v[0], v[1], v[2], 0); for (int k = 0; k < 3; k++) memcpy(g->uv[3 * t + k], s->uv[s->t[i][k]], 8); (*list)[n++] = i; } return g; }
static int vh_paint_atlas(HsSurf *s, const VhAtlas *a, const VhSpec *sp) {
    vh_paint_uv(s, a, sp); uint8_t *st = xalloc((size_t)s->nt + 1, 1); int nl = 0;      /* 0 fora, 1 na vista, 2 solta */
    for (int i = 0; i < s->nt; i++) if (s->mat[i] == VM_PAINT) { const int *t = s->t[i]; const double A = gv_len(gv_cross(gv_sub(s->p[t[1]], s->p[t[0]]), gv_sub(s->p[t[2]], s->p[t[0]]))) / 2, U = vh_uv_area(s, t) * a->m * a->m; if (!s->tag[i]) { st[i] = 2; nl++; } else if (U < .20 * A) s->mat[i] = VM_JAMB; else st[i] = 1; }
    int *ls; GeoMesh *g = vh_uv_flat(s, st, 1, &ls); const int cap = 200000; int (*pr)[2] = xalloc((size_t)cap, sizeof *pr); int np = g->nt ? geo_hits_eps(g, pr, cap, 1e-6) : 0; if (np > cap) np = cap;
    for (int i = 0; i < np; i++) { const int x = ls[pr[i][0]], y = ls[pr[i][1]]; if (st[x] != 1 || st[y] != 1) continue; double q[2]; for (int e = 0; e < 2; e++) { const int *t = s->t[e ? y : x]; q[e] = vh_uv_area(s, t) * a->m * a->m / fmax(1e-14, gv_len(gv_cross(gv_sub(s->p[t[1]], s->p[t[0]]), gv_sub(s->p[t[2]], s->p[t[0]]))) / 2); } const int k = q[0] < q[1] ? x : y; if (fmin(q[0], q[1]) < .7) { st[k] = 0; s->mat[k] = VM_JAMB; } else { st[k] = 2; nl++; } }
    free(pr); free(ls); geo_free(g); int rest = 0;
    if (nl) {      /* o quadrado livre: a direita das vistas de lado */
        g = vh_uv_flat(s, st, 2, &ls); geo_weld(g, 0); const double x0 = fmax(sp->L + .10, 2 * (sp->W + .10) + .03) + .06, side = a->m - x0 - .03; GeoUnwrap o = {60, 3, (int)fmax(256, side * a->k * sp->tex)};
        if (side < .2 || g->nt != nl || !geo_unwrap(g, &o, NULL)) rest = -1;
        else for (int i = 0; i < g->nt; i++) { int w[3]; for (int k = 0; k < 3; k++) { const int v = s->t[ls[i]][k]; w[k] = hs_v(s, s->p[v], s->n[v], s->st[v][0], s->st[v][1]); s->h[w[k]] = s->h[v]; s->q[w[k]] = s->q[v]; s->uv[w[k]][0] = (float)((x0 + g->uv[3 * i + k][0] * side) * a->k); s->uv[w[k]][1] = (float)((.03 + g->uv[3 * i + k][1] * side) * a->k); } for (int k = 0; k < 3; k++) s->t[ls[i]][k] = w[k]; }
        free(ls); geo_free(g);
    }
    if (rest >= 0) { for (int i = 0; i < s->nt; i++) st[i] = s->mat[i] == VM_PAINT; g = vh_uv_flat(s, st, 1, &ls); int fl = 0; if (g->nt) geo_uv_check(g, &fl, &rest); rest += fl; free(ls); geo_free(g); }
    free(st); return rest;
}

/* ---- chamas: linguas que seguem a linha entre a soleira (subindo por cima das rodas) e a cintura ---- */
#define VF_CELL .0025
typedef struct { int w, h; float *d, *u; } VhField;      /* distancia (negativa dentro) e avanco 0..1 ao longo da lingua */
typedef struct { double x, y, r, t; } VhNode;
typedef struct { VhNode n[34]; int c; } VhLick;
typedef struct { VhField f[3]; double x0, len; GV2 guide[512]; } VhFlames;      /* guide[i]: limite de baixo e de cima do escoamento em x0 + i * passo */
static double g_vf_smooth(double a, double b, double k) { const double h = fmax(k - fabs(a - b), 0) / k; return fmin(a, b) - h * h * k * .25; }
typedef struct { VhField *f; const VhLick *l; int n; double k; } VhFJob;
static void vh_field_row(void *q, int y) {      /* a liga entre linguas some onde elas ficam finas: so a raiz tem forquilha redonda */
    VhFJob *J = q; const double Y = y * VF_CELL;
    for (int x = 0; x < J->f->w; x++) {
        const double X = x * VF_CELL; double d = 1, rd = 0, su = 0, sw = 1e-12;
        for (int i = 0; i < J->n; i++) {
            const VhLick *l = &J->l[i]; double m = 1e9, u = 0, rm = 0; for (int s = 0; s + 1 < l->c; s++) { const VhNode a = l->n[s], b = l->n[s + 1]; const double ex = b.x - a.x, ey = b.y - a.y, wx = X - a.x, wy = Y - a.y, t = geo_clamp((wx * ex + wy * ey) / fmax(1e-12, ex * ex + ey * ey), 0, 1), dx = wx - t * ex, dy = wy - t * ey, r = hs_mix(a.r, b.r, t), e = sqrt(dx * dx + dy * dy) - r; if (e < m) { m = e; u = hs_mix(a.t, b.t, t); rm = r; } }
            const double k = J->k * hs_step(.004, .040, fmin(rm, i ? rd : rm)) + 1e-5, w = exp(-geo_clamp(m, -.06, .5) / .016), h = geo_clamp(.5 + (m - d) / .03, 0, 1); d = i ? g_vf_smooth(d, m, k) : m; rd = i ? hs_mix(rm, rd, h) : rm; su += w * u; sw += w;
        }
        J->f->d[y * J->f->w + x] = (float)d; J->f->u[y * J->f->w + x] = (float)(su / sw);
    }
}
static GV2 vh_flow(const VhFlames *f, double x) { const double i = geo_clamp((x - f->x0) / f->len * 511, 0, 510.999); const int k = (int)i; return hs2(hs_mix(f->guide[k].x, f->guide[k + 1].x, i - k), hs_mix(f->guide[k].y, f->guide[k + 1].y, i - k)); }
static void vh_flames(const VhModel *m, VhFlames *F) {
    const VhCar *c = &m->c; const VhSpec *s = &c->s; memset(F, 0, sizeof *F); const double front = s->body == VB_WEDGE ? .815 * s->W / 2 : .74 * s->W / 2;      /* caminho ate a quina da frente */
    F->x0 = front + .07; F->len = s->decal_len * s->L - .07;      /* a frente fica na cor da pintura: as linguas nascem em ponta no para-lama e correm para tras */
    const double z0 = c->zf - (s->body == VB_WEDGE ? .05 : .22); double lo[512], hi[512];
    for (int i = 0; i < 512; i++) { const double x = F->x0 + F->len * i / 511, z = z0 - (x - front) * 1.0; double l = s->clear + (s->body == VB_WEDGE ? .27 : .17); for (int a = 0; a < 2; a++) for (int j = 0, q = m->arch[a].n - 1; j < m->arch[a].n; q = j++) { const GV2 p = m->arch[a].p[j], o = m->arch[a].p[q]; for (int e = -6; e <= 6; e++) { const double zz = z + e * .025; if ((p.x > zz) == (o.x > zz)) continue; l = fmax(l, o.y + (p.y - o.y) * (zz - o.x) / (p.x - o.x) + (s->body == VB_WEDGE ? .098 : s->flare ? .075 : .030)); } } lo[i] = l; const double u = (z - c->zr) / (c->zf - c->zr), b = s->body == VB_WEDGE ? hs_mix(s->belt, s->beltr, geo_clamp((c->ax[0] - .7 - z) / 2.4, 0, 1)) : vh_y3(s->belt, (s->belt + s->beltr) / 2, s->beltr, u); hi[i] = fmin(b - .025, hs_at(&c->deck, geo_clamp(z, c->zr, c->zf)) - .012); }
    for (int p = 0; p < 40; p++) { double a[512]; for (int i = 0; i < 512; i++) { const int l = i > 4 ? i - 5 : 0, r = i < 507 ? i + 5 : 511; a[i] = (lo[l] + 2 * lo[i] + lo[r]) / 4; } memcpy(lo, a, sizeof a); for (int i = 0; i < 512; i++) { const int l = i > 2 ? i - 3 : 0, r = i < 509 ? i + 3 : 511; a[i] = (hi[l] + 2 * hi[i] + hi[r]) / 4; } memcpy(hi, a, sizeof a); }
    for (int i = 0; i < 512; i++) F->guide[i] = hs2(lo[i], fmax(hi[i], lo[i] + .05));
    /* cada lingua: avanco onde nasce e onde acaba, cinco alturas entre os limites do escoamento, meia largura maxima */
    typedef struct { double a, b, v[5], w; } Tongue; static const Tongue LY[3][11] = {
        {{0, 1.00, {.80, .84, .66, .80, .92}, .20}, {0, .93, {.52, .50, .62, .40, .52}, .17}, {0, 1.02, {.22, .16, .26, .10, .30}, .19}, {.38, .80, {.66, .74, .86, .90, .97}, .09}, {.42, .84, {.24, .32, .44, .42, .36}, .09}},
        {{0, .86, {.86, .92, .84, .93, .86}, .13}, {0, .74, {.62, .60, .70, .56, .66}, .14}, {0, .90, {.38, .36, .28, .42, .30}, .14}, {0, .80, {.13, .10, .17, .06, .15}, .13}, {.26, .60, {.62, .55, .46, .48, .54}, .07}, {.34, .68, {.29, .24, .20, .24, .20}, .06}, {.30, .62, {.86, .80, .76, .79, .74}, .06}},
        {{0, .60, {.90, .93, .87, .94, .88}, .105}, {0, .80, {.72, .69, .77, .66, .76}, .115}, {.01, .50, {.50, .52, .45, .52, .48}, .115}, {0, .72, {.29, .27, .35, .25, .37}, .115}, {0, .56, {.09, .08, .12, .05, .11}, .105}, {.20, .42, {.70, .63, .58, .60, .63}, .055}, {.23, .50, {.28, .21, .16, .17, .21}, .055}, {.33, .58, {.75, .82, .86, .83, .86}, .045}}};
    static const double HEAD[3][5] = {{0, .10, .02, .09, .03}, {.12, .02, .16, .05, .13}, {.20, .08, .26, .12, .22}}; static const int LN[3] = {5, 7, 8}; static const double LK[3] = {.10, .075, .045}; uint32_t rs = s->seed * 7919u + 17;
    for (int y = 0; y < 3; y++) {
        VhLick L[16]; const int n = LN[y];
        for (int i = 0; i < n; i++) {
            const Tongue *t0 = &LY[y][i]; VhLick *l = &L[i]; l->c = 34; double v[5]; const double jl = 1 + .10 * (tq_rnd(&rs) - .5), root = t0->a < .05; for (int k = 0; k < 5; k++) v[k] = t0->v[k] + .05 * (tq_rnd(&rs) - .5) * (k > 0); HsCP cp[5]; for (int k = 0; k < 5; k++) cp[k] = (HsCP){k / 4., v[k], -1}; HsFn fn = hs_fn(cp, 5, 40, 2);
            for (int k = 0; k < 34; k++) {
                const double t = k / 33., T = t0->a + (fmin(.985, t0->b * jl) - t0->a) * t, x = F->x0 + T * F->len; const GV2 g = vh_flow(F, x); const double sp = g.y - g.x;
                const double h = root ? (y == 2 ? hs_mix(.84, .78, t) : hs_mix(1.25, .80, hs_step(.10, .36, t))) * (t < .5 ? 1 : pow(cos(GEO_PI / 2 * (t - .5) / .5), .92)) : pow(sin(GEO_PI * pow(.10 + .90 * t, .62)), 1.1);
                l->n[k] = (VhNode){x + (root ? HEAD[y][i % 5] * (1 - hs_step(0, .30, t)) : 0), hs_mix(g.x, g.y, geo_clamp(hs_at(&fn, t), .03, .97)), fmax(.0005, t0->w * h * fmin(sp, .62) * (root ? pow(geo_clamp(t / .16, 0, 1), .75) : 1)), geo_clamp(T, 0, 1)};
            }
            free(fn.p);
        }
        VhField *f = &F->f[y]; f->w = (int)((F->x0 + F->len + .1) / VF_CELL); f->h = (int)((s->H + .05) / VF_CELL); f->d = xalloc((size_t)f->w * f->h, 4); f->u = xalloc((size_t)f->w * f->h, 4); VhFJob J = {f, L, n, LK[y]}; tq_par(f->h, vh_field_row, &J);
    }
}
static double vh_fld(const VhField *f, const float *a, double x, double y) { x = geo_clamp(x / VF_CELL, 0, f->w - 1.001); y = geo_clamp(y / VF_CELL, 0, f->h - 1.001); const int i = (int)x, j = (int)y; const double u = x - i, v = y - j; const float *p = a + (size_t)j * f->w + i; return hs_mix(hs_mix(p[0], p[1], u), hs_mix(p[f->w], p[f->w + 1], u), v); }
typedef struct { TqV c; float rough, metal; } VhInk;
static TqV vh_ink3(const float *c) { return tq_v(c[0], c[1], c[2]); }
static void vh_flame_ink(const VhSpec *s, const VhFlames *F, double x, double y, VhInk *o) {
    const TqV hot = vh_ink3(s->flame[0]), mid = vh_ink3(s->flame[1]), deep = vh_ink3(s->flame[2]); const TqV st = tq_v(tq_noise(tq_v((float)x * 2.2f, (float)y * 26, 1)), tq_noise(tq_v((float)x * 5.f, (float)y * 60, 7)), 0); const float streak = 1 + .035f * st.x + .02f * st.y;
    for (int l = 0; l < 3; l++) {
        const VhField *f = &F->f[l]; const double e = .004, d = vh_fld(f, f->d, x, y), u = vh_fld(f, f->u, x, y), gx = (vh_fld(f, f->d, x + e, y) - vh_fld(f, f->d, x - e, y)) / (2 * e), gy = (vh_fld(f, f->d, x, y + e) - vh_fld(f, f->d, x, y - e)) / (2 * e); (void)gx;
        const float sh = (float)(.72 * hs_step(.034, -.012, vh_fld(f, f->d, x - .010, y + .020))) * (l == 0 ? .5f : 1); o->c = tq_mul(o->c, 1 - sh);      /* sombra projetada na camada de baixo */
        const float in = (float)hs_step(.0008, -.0008, d); if (in <= 0) continue; const double q = -d; const float t = (float)u; TqV a;
        if (l == 2) { a = tq_mix(tq_mix(tq_mix(hot, mid, .12f), hot, tq_step(0, .10f, t)), tq_mix(hot, mid, .55f), tq_step(.03f, .34f, t)); a = tq_mix(a, mid, tq_step(.35f, .62f, t)); a = tq_mix(a, tq_mix(mid, deep, .55f), tq_step(.58f, .82f, t)); }
        else if (l == 1) { a = tq_mix(tq_mix(hot, mid, .55f), mid, tq_step(0, .4f, t)); a = tq_mix(a, tq_mix(mid, deep, .75f), tq_step(.45f, 1, t)); } else { a = tq_mix(tq_mix(mid, deep, .55f), deep, tq_step(0, .45f, t)); a = tq_mix(a, tq_mul(deep, .22f), tq_step(.5f, 1, t)); }
        const float w = l == 2 ? .040f : .048f, rim = (float)hs_step(0, w, q), top = (float)(gy * exp(-q / .016)); a = tq_mix(tq_had(a, l == 2 ? tq_v(.86f, .36f, .20f) : tq_v(.52f, .26f, .24f)), a, rim);      /* borda aerografada escura, miolo quente */
        a = tq_mul(a, streak); a = top > 0 ? tq_mix(a, tq_v(1, .72f, .16f), .20f * top * (l == 2 ? 1 : .35f)) : tq_mul(a, 1 + .50f * top);      /* luz de cima no canto da lingua */
        const float pin = (float)(hs_step(-.0052, -.0040, d) * hs_step(.0008, -.0008, d)); if (l == 2) a = tq_mix(a, tq_v(1, .66f, .12f), pin); else if (l == 1) a = tq_mix(a, tq_v(.95f, .34f, .05f), pin * .8f); else a = tq_mix(a, tq_mul(mid, .55f), pin * .6f);
        o->c = tq_mix(o->c, a, in); o->rough = tq_lerp(o->rough, .42f, in); o->metal = tq_lerp(o->metal, l == 2 ? .10f : .22f, in);
    }
}
static VhInk vh_ink(const VhModel *m, const VhFlames *F, GV3 p, GV3 n, double st0) {
    const VhSpec *s = &m->c.s; VhInk o = {vh_ink3(s->paint), (float)s->rough, (float)s->metallic}; const double nx = fabs(n.x);
    if (s->decal == VD_FLAMES) { if (fabs(n.y) < .50 && (p.y < m->c.s.hood - .010 || fabs(n.x) > .5) && st0 > F->x0 - .03 && st0 < F->x0 + F->len + .05 && p.z > m->c.zr + .1) vh_flame_ink(s, F, st0, p.y, &o); }
    else if (s->decal == VD_STRIPES) { const double x = fabs(p.x), a = hs_step(.0555, .0565, x) * hs_step(.2805, .2795, x) * (nx < .5), b = hs_step(.3005, .3015, x) * hs_step(.3115, .3105, x) * (nx < .5); o.c = tq_mix(o.c, vh_ink3(s->paint2), (float)fmax(a, b)); }
    else if (s->decal == VD_TWOTONE) { const double u = (p.z - m->c.zr) / (m->c.zf - m->c.zr); const VhCar *c = &m->c; const VhGuide *g = &c->g[c->ng - (s->body == VB_WEDGE ? 1 : 2)]; const double y = vh_y3(g->yf, g->ym, g->yr, u); o.c = tq_mix(o.c, vh_ink3(s->paint2), (float)hs_step(y + .0005, y - .0005, p.y)); if (fabs(p.y - y + .004) < .003) o.c = tq_mul(vh_ink3(s->paint), .3f); }
    return o;
}
typedef struct { const VhModel *m; const VhFlames *F; const HsSurf *s; uint8_t *base, *mr, *cov; int n; int *list, nl; } VhBake;
static void vh_bake_band(void *q, int band) {      /* 64 faixas horizontais: cada thread so escreve na sua */
    VhBake *B = q; const int n = B->n, y0 = (int)((int64_t)n * band / 64), y1 = (int)((int64_t)n * (band + 1) / 64);
    for (int i = 0; i < B->nl; i++) {
        const int *t = B->s->t[B->list[i]]; double x[3], y[3]; for (int k = 0; k < 3; k++) { x[k] = B->s->uv[t[k]][0] * n - .5; y[k] = B->s->uv[t[k]][1] * n - .5; } const int a = (int)fmax(y0, floor(fmin(y[0], fmin(y[1], y[2])) - 1)), b = (int)fmin(y1 - 1, ceil(fmax(y[0], fmax(y[1], y[2])) + 1)); if (a > b) continue;
        const int xa = (int)fmax(0, floor(fmin(x[0], fmin(x[1], x[2])) - 1)), xb = (int)fmin(n - 1, ceil(fmax(x[0], fmax(x[1], x[2])) + 1)); const double D = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (fabs(D) < 1e-6) continue; double L = 0; for (int k = 0; k < 3; k++) L = fmax(L, hypot(x[(k + 1) % 3] - x[k], y[(k + 1) % 3] - y[k])); const double tol = fmin(4, 1.5 * L / fabs(D));
        for (int Y = a; Y <= b; Y++) for (int X = xa; X <= xb; X++) {
            double w1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / D, w2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / D, w0 = 1 - w1 - w2; const double mn = fmin(w0, fmin(w1, w2)); if (mn < -tol) continue; const int in = mn >= -1e-6; uint8_t *cv = &B->cov[(size_t)Y * n + X]; if (*cv == 2 || (*cv && !in)) continue;
            const HsSurf *S = B->s; const GV3 p = gv_add(gv_add(gv_mul(S->q[t[0]], w0), gv_mul(S->q[t[1]], w1)), gv_mul(S->q[t[2]], w2)), nn = gv_add(gv_add(gv_mul(S->h[t[0]], w0), gv_mul(S->h[t[1]], w1)), gv_mul(S->h[t[2]], w2)); const double st = S->st[t[0]][0] * w0 + S->st[t[1]][0] * w1 + S->st[t[2]][0] * w2; const VhInk k = vh_ink(B->m, B->F, p, gv_norm(nn), st);
            uint8_t *o = B->base + 4 * ((size_t)Y * n + X); const float v[3] = {tq_srgb(k.c.x), tq_srgb(k.c.y), tq_srgb(k.c.z)}; for (int e = 0; e < 3; e++) o[e] = (uint8_t)(v[e] * 255 + .5f); uint8_t *r = B->mr + 4 * ((size_t)Y * n + X); r[0] = 255; r[1] = (uint8_t)(k.rough * 255 + .5f); r[2] = (uint8_t)(k.metal * 255 + .5f); *cv = in ? 2 : 1;
        }
    }
}
/* base e mr: RGBA de lado n (soltar com free). Pintura lisa nao precisa de textura: devolve 0 */
static int vh_paint(const VhModel *m, const HsSurf *all, int n, TqTex *base, TqTex *mr) {
    const VhSpec *s = &m->c.s; if (s->decal == VD_NONE) return 0; VhFlames F; memset(&F, 0, sizeof F); if (s->decal == VD_FLAMES) vh_flames(m, &F);
    const size_t px = (size_t)n * n; VhBake B = {m, &F, all, xalloc(px, 4), xalloc(px, 4), xalloc(px, 1), n, GEO_NEW(int, all->nt + 1), 0}; for (int i = 0; i < all->nt; i++) if (all->mat[i] == VM_PAINT) B.list[B.nl++] = i; const uint8_t bg[3] = {(uint8_t)(tq_srgb(s->paint[0]) * 255 + .5f), (uint8_t)(tq_srgb(s->paint[1]) * 255 + .5f), (uint8_t)(tq_srgb(s->paint[2]) * 255 + .5f)};
    for (size_t i = 0; i < px; i++) { memcpy(B.base + 4 * i, bg, 3); B.base[4 * i + 3] = 255; B.mr[4 * i] = 255; B.mr[4 * i + 1] = (uint8_t)(s->rough * 255); B.mr[4 * i + 2] = (uint8_t)(s->metallic * 255); B.mr[4 * i + 3] = 255; }
    tq_par(64, vh_bake_band, &B); free(B.cov); free(B.list); for (int i = 0; i < 3; i++) { free(F.f[i].d); free(F.f[i].u); } *base = (TqTex){B.base, n, n}; *mr = (TqTex){B.mr, n, n}; return 1;
}
