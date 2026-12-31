/* ---------- studio/gpu/cards.c: o mesmo penteado em triangulos, para o jogo que nao desenha curvas (docs/studio/hair.md) ----------
 * Fica no lugar dos fios: a massa interna, mais inteira que a do desenho em curvas, com uma textura fechada de fios; por cima dela faixas que
 * seguem fios de verdade do penteado, com mechas pintadas e alfa de recorte. Sobrancelha, cilios e barba sao faixas pequenas num material a parte
 * (no jogo sao do rosto, nao do cabelo). O desenho normal nao usa nada daqui: continua em curvas. */
typedef struct { float *px; int w, h; } SgCv;      /* cor (como na tela) e alfa */
static SgCv sg_cv(int w, int h, VwV3 c) { SgCv q = {xalloc((size_t)w * h, 16), w, h}; for (int i = 0; i < w * h; i++) { q.px[i * 4] = c.x; q.px[i * 4 + 1] = c.y; q.px[i * 4 + 2] = c.z; q.px[i * 4 + 3] = 0; } return q; }
static void sg_hair_lin(const SgStyle *st, float o[3]) {      /* a cor do fio espalhada muitas vezes, vista de longe, em luz */
    static const float K[3][4] = {{.38f, -2.18f, .04f, -.17f}, {.54f, -3.20f, .38f, -.99f}, {.28f, -3.88f, .69f, -1.78f}};      /* ajustado a cor que cada cabelo tem de longe: a absorcao de um fio so fazia do castanho e do ruivo um louro escuro */
    for (int k = 0; k < 3; k++) o[k] = vw_clampf(expf(K[k][0] + K[k][1] * sqrtf(fmaxf(st->eu, 0)) + K[k][2] * st->eu + K[k][3] * st->ph), .004f, .9f);
}
/* cor de um cabelo cheio, como a tela mostra, a partir da melanina */
static VwV3 sg_hair_rgb(const SgStyle *st) {
    if (st->ph < 0) { const float y = vw_clampf(.92f - .63f * sqrtf(fmaxf(st->eu, 0)), .30f, .84f); return vw_v3(y, y * .965f, y * .925f); }      /* sem pigmento o fio nao puxa para o castanho */
    float o[3]; sg_hair_lin(st, o); for (int k = 0; k < 3; k++) o[k] = powf(o[k] * .85f, 1 / 2.2f); return vw_v3(o[0], o[1], o[2]);
}
typedef struct { int n; float in, out, l0, l1, px, wave, turns, drift, dark; int tile; float root, salt; } SgLock;      /* n fios; largura da mecha na raiz e na ponta; onde os fios acabam; meia grossura em pontos; onda e quantas voltas; tile: sem emenda; root: ate onde os fios comecam, para a raiz da faixa nao ser um corte reto; salt: parte dos fios que fica escura, no grisalho */
static void sg_lock(SgCv *q, int x0, int cw, const SgLock *L, VwV3 c, uint32_t seed) {
    const float ph0 = 2 * SG_PI * sg_rnd(seed, 90);
    for (int j = 0; j < L->n; j++) {
        const uint32_t s = seed + (uint32_t)j * 131u; const float r = sg_rnd(s, 1) * 2 - 1, u = L->tile ? r : r * (.55f + .45f * fabsf(r)), e = L->tile ? 1 : L->l0 + (L->l1 - L->l0) * sg_rnd(s, 2), ph = L->turns > 0 ? ph0 + (sg_rnd(s, 3) - .5f) * (L->tile ? 6.28f : 1.1f) : 0, d1 = 2 * SG_PI * sg_rnd(s, 4), dr = L->drift * (.4f + sg_rnd(s, 5)), z = (float)j / (float)L->n, lum = (1 - L->dark * (1 - z)) * (.78f + .40f * sg_rnd(s, 6)) * (sg_rnd(s, 11) < L->salt ? .55f : 1), warm = (sg_rnd(s, 7) - .5f) * .10f, tn = L->tile ? floorf(1 + 2 * sg_rnd(s, 8)) : .6f + sg_rnd(s, 8);
        const int y1 = (int)(e * (float)q->h); const int y0 = L->tile ? 0 : (int)(L->root * sg_rnd(s, 9) * sg_rnd(s, 10) * (float)q->h); for (int y = y0; y < y1 && y < q->h; y++) {
            const float v = ((float)y + .5f) / (float)q->h, t = v / e, sp = L->in + (L->out - L->in) * sg_smooth(0, 1, v), hw = L->px * (L->tile ? 1 : (1 - .75f * t * t * t) * (y0 ? sg_smooth(-.3f, 1, (float)(y - y0) / (.06f * (float)q->h)) : 1)), x = (float)x0 + (float)cw * (.5f + .5f * u * sp + L->wave * (L->tile ? 1 : sg_smooth(0, .15f, v)) * sinf(ph + 2 * SG_PI * L->turns * v) + dr * sinf(d1 + 2 * SG_PI * tn * v) * (L->tile ? 1 : t)), b = lum * (L->tile ? 1 : .62f + .38f * sg_smooth(0, .22f, v) + .10f * t);
            for (int X = (int)floorf(x - hw - .5f); X <= (int)ceilf(x + hw + .5f); X++) {
                const float a = vw_clampf(fminf((float)X + 1, x + hw) - fmaxf((float)X, x - hw), 0, 1); if (a <= 0) continue; int xi = X; if (L->tile) xi = x0 + ((X - x0) % cw + cw) % cw; else if (X < x0 + 1 || X >= x0 + cw - 1) continue;
                const float d = ((float)X + .5f - x) / hw, k = b * (1 - .38f * d * d); float *o = q->px + ((size_t)y * q->w + xi) * 4; const float cc[3] = {c.x * k * (1 + warm), c.y * k, c.z * k * (1 - warm)}; for (int i = 0; i < 3; i++) o[i] += a * (cc[i] - o[i]); o[3] = 1 - (1 - o[3]) * (1 - a);
            }
        }
    }
}
/* tranca de tres pernas que se repete nos dois sentidos */
static void sg_braid_paint(SgCv *q, VwV3 c) {
    for (int y = 0; y < q->h; y++) for (int x = 0; x < q->w; x++) {
        const float u = ((float)x + .5f) / (float)q->w, v = ((float)y + .5f) / (float)q->h; float best = -9, lum = .25f; for (int j = 0; j < 3; j++) { const float f = 2 * SG_PI * (v + (float)j / 3), cx = .5f + .27f * sinf(f), z = .5f * sinf(2 * f), d = (u - cx) / .25f; if (fabsf(d) >= 1) continue; const float h = z + sqrtf(1 - d * d) * .8f; if (h > best) { best = h; const float st = sg_rnd((uint32_t)(j * 977 + (int)((d + 1) * 11 + 3 * sinf(f))), 3); lum = (.45f + .55f * sqrtf(1 - d * d)) * (.72f + .40f * st) * (.8f + .2f * z); } }
        float *o = q->px + ((size_t)y * q->w + x) * 4; o[0] = c.x * lum; o[1] = c.y * lum; o[2] = c.z * lum; o[3] = 1;
    }
}
static int sg_cv_image(GeoScene *s, SgCv *q, const char *tmp) {      /* vira PNG dentro da cena */
    uint8_t *b = xalloc((size_t)q->w * q->h, 4); for (int i = 0; i < q->w * q->h * 4; i++) b[i] = (uint8_t)(vw_clampf(q->px[i], 0, 1) * 255 + .5f); const int ok = rgba_png_write(tmp, b, q->w, q->h); free(b); free(q->px); q->px = NULL; if (!ok) return -1;
    int64_t n = 0; const uint8_t *f = map_file(tmp, &n); const int k = f ? geo_scene_image(s, f, (size_t)n, "image/png") : -1; unlink(tmp); return k;
}

/* ---- faixas ---- */
typedef struct { const SgHead *h; const SgSdf *sdf; } SgBase;
static VwV3 sg_out(const SgBase *b, VwV3 p) {      /* para fora do penteado: da cabeca, e abaixo do queixo do eixo do pescoco */
    const VwV3 d = vw3_sub(p, b->h->c), e = vw_v3(d.x / (b->h->r.x * b->h->r.x), d.y / (b->h->r.y * b->h->r.y), d.z / (b->h->r.z * b->h->r.z)), l = vw3_norm(vw_v3(d.x, 0, d.z + .25f * b->h->r.z)); return vw3_norm(sg_mix(vw3_norm(e), l, sg_smooth(-.35f, -1.1f, d.y / b->h->r.y)));
}
static void sg_put(GeoMesh *m, int t, int c, float u, float v, VwV3 n) { m->uv[3 * t + c][0] = u; m->uv[3 * t + c][1] = v; m->nr[3 * t + c][0] = n.x; m->nr[3 * t + c][1] = n.y; m->nr[3 * t + c][2] = n.z; }
/* faixa ao longo de P (np pontos), com seg trechos e largura w. side: direcao da largura, ou zero = deitada sobre a cabeca; roll: giro em volta do fio */
static void sg_strip(GeoMesh *m, const SgBase *b, const float (*P)[4], int np, int seg, float w, float roll, VwV3 side, float u0, float u1, int two, int mat) {
    VwV3 pt[SG_NP_MAX]; float s[SG_NP_MAX]; s[0] = 0; for (int k = 0; k < np; k++) { pt[k] = sg_v3(P[k]); if (k) s[k] = s[k - 1] + vw3_len(vw3_sub(pt[k], pt[k - 1])); } if (s[np - 1] < 1e-4f) return;
    int A[2][33], k = 0; VwV3 N[2][33], W = side; if (seg > 32) seg = 32;
    for (int i = 0; i <= seg; i++) {
        const float want = s[np - 1] * (float)i / (float)seg; while (k < np - 2 && s[k + 1] < want) k++; const float f = vw_clampf((want - s[k]) / fmaxf(s[k + 1] - s[k], 1e-7f), 0, 1); const VwV3 p = sg_mix(pt[k], pt[k + 1], f), T = vw3_norm(vw3_sub(pt[k + 2 < np ? k + 2 : np - 1], pt[k ? k - 1 : 0])), O = sg_out(b, p); VwV3 c = vw3_cross(O, T); const float cl = vw3_len(c);
        if (vw3_len(side) > 0) c = side; else { c = cl > .15f ? vw3_mul(c, 1 / cl) : i ? W : vw3_norm(vw3_cross(T, fabsf(T.y) < .8f ? vw_v3(0, 1, 0) : vw_v3(1, 0, 0))); c = vw3_norm(vw3_add(vw3_mul(c, cosf(roll)), vw3_mul(vw3_cross(T, c), sinf(roll)))); if (i && vw3_dot(c, W) < 0) c = vw3_mul(c, -1); if (i) c = vw3_norm(sg_mix(W, c, .6f)); }
        c = vw3_norm(vw3_sub(c, vw3_mul(T, vw3_dot(c, T)))); W = c; VwV3 n = vw3_cross(T, c); if (vw3_dot(n, O) < 0) n = vw3_mul(n, -1); const float t = (float)i / (float)seg, hw = .5f * w * (.70f + .30f * sg_smooth(0, .25f, t) - .15f * t);
        for (int e = 0; e < 2; e++) { const VwV3 q = vw3_add(p, vw3_mul(c, e ? hw : -hw)); A[e][i] = geo_vert(m, (GV3){q.x, q.y, q.z}); N[e][i] = vw3_norm(vw3_add(vw3_mul(sg_out(b, q), .72f), vw3_add(vw3_mul(n, .28f), vw3_mul(c, e ? .22f : -.22f)))); }
    }
    for (int i = 0; i < seg; i++) {
        const int q[4] = {A[0][i], A[1][i], A[1][i + 1], A[0][i + 1]}; const GV3 *p = m->p; const GV3 g = gv_cross(gv_sub(p[q[1]], p[q[0]]), gv_sub(p[q[2]], p[q[0]])); const VwV3 nn = N[0][i]; const int flip = g.x * nn.x + g.y * nn.y + g.z * nn.z < 0; const float v0 = (float)i / (float)seg, v1 = (float)(i + 1) / (float)seg;
        for (int back = 0; back <= two; back++) for (int h = 0; h < 2; h++) {
            const int id[3] = {0, h ? 2 : 1, h ? 3 : 2}; int x[3]; for (int c = 0; c < 3; c++) x[c] = id[flip ^ back ? 2 - c : c]; const int t = geo_tri(m, q[x[0]], q[x[1]], q[x[2]], mat); if (t < 0) continue;
            for (int c = 0; c < 3; c++) { const int e = x[c] == 1 || x[c] == 2, j = x[c] >= 2; sg_put(m, t, c, e ? u1 : u0, j ? v1 : v0, back ? vw3_mul(N[e][i + j], -1) : N[e][i + j]); }
        }
    }
}
/* n fios espalhados por igual entre os que passam em ok (NULL = todos) */
static int sg_pick(const SgGroom *g, int n, const uint8_t *ok, int *o) {
    SgRoot *r = xalloc((size_t)g->ns + 1, sizeof *r), *q = xalloc((size_t)n + 1, sizeof *q); int c = 0; const int step = g->ns > 40000 ? g->ns / 40000 + 1 : 1; for (int i = 0; i < g->ns; i += step) if (!ok || ok[i]) { r[c].p = sg_v3(g->s[i].root); r[c++].edge = (float)i; } n = c ? sg_spread(r, c, n, q) : 0; for (int i = 0; i < n; i++) o[i] = (int)q[i].edge; free(r); free(q); return n;
}
/* pedacos soltos da massa: em curvas somem no meio dos fios, em triangulos viram cacos no ar; fica o que tem ao menos 4% do total */
static int sg_isle(int *p, int i) { while (p[i] >= 0) i = p[i]; return p[i] <= -2; }
static int *sg_isles(const SgMass *a) {
    int *p = xalloc((size_t)a->nv + 1, sizeof *p), *n = xalloc((size_t)a->nv + 1, sizeof *n); for (int i = 0; i < a->nv; i++) { p[i] = -1; n[i] = 0; }
    for (int t = 0; t < a->nt; t++) for (int k = 0; k < 3; k++) { int x = (int)a->ix[t * 3], y = (int)a->ix[t * 3 + k]; while (p[x] >= 0) x = p[x]; while (p[y] >= 0) { const int z = p[y]; if (p[z] >= 0) p[y] = p[z]; y = z; } if (x != y) { p[y] = x; n[x] += n[y]; } n[x]++; }
    for (int i = 0; i < a->nv; i++) if (p[i] < 0 && n[i] > 3 * a->nt / 25) p[i] = -2; free(n); return p;
}
/* a massa: poucos triangulos e um mapa em pedacos planos alinhados com os fios */
static void sg_mass_cards(GeoMesh *m, const SgMass *a, int target, float tile, int mat) {
    if (a->nt < 20) return; int *is = sg_isles(a); GeoMesh *q = geo_new(); for (int i = 0; i < a->nv; i++) geo_vert(q, (GV3){a->p[i].x, a->p[i].y, a->p[i].z}); for (int t = 0; t < a->nt; t++) if (sg_isle(is, (int)a->ix[t * 3])) geo_tri(q, (int)a->ix[t * 3], (int)a->ix[t * 3 + 1], (int)a->ix[t * 3 + 2], mat); const GeoSimplify o = {target, 0, 0}; free(is); geo_simplify(q, &o, NULL); geo_attr(q, GEO_UV); geo_normals(q, 180);
    const int nt = q->nt; int *opp = geo_opposites(q), *ch = xalloc((size_t)nt + 1, sizeof *ch), *st = xalloc((size_t)nt + 1, sizeof *st); VwV3 *T = xalloc((size_t)nt + 1, sizeof *T), *F = xalloc((size_t)nt + 1, sizeof *F); VwV3 lo = a->p[0], hi = lo; for (int i = 0; i < a->nv; i++) { lo = vw3_min(lo, a->p[i]); hi = vw3_max(hi, a->p[i]); }
    SgGrid g; sg_grid_make(&g, a->p, a->nv, .008f); for (int t = 0; t < nt; t++) { ch[t] = -1; const GV3 c = gv_mul(gv_add(gv_add(q->p[q->t[t][0]], q->p[q->t[t][1]]), q->p[q->t[t][2]]), 1. / 3), n = gv_norm(geo_tn(q, t)); int id[1] = {0}; float d[1]; sg_grid_near(&g, a->p, vw_v3((float)c.x, (float)c.y, (float)c.z), 1, id, d); T[t] = a->t[id[0]]; if (T[t].y > .1f) T[t] = vw3_mul(T[t], -1); F[t] = vw_v3((float)n.x, (float)n.y, (float)n.z); } sg_grid_free(&g);
    for (int s = 0; s < nt; s++) if (ch[s] < 0) {
        int a0 = 0, a1 = 0; ch[s] = s; st[a1++] = s; VwV3 v = vw3_norm(vw3_sub(T[s], vw3_mul(F[s], vw3_dot(T[s], F[s])))); if (vw3_len(v) < .5f) v = vw3_norm(vw3_cross(F[s], vw_v3(1, .1f, 0))); const VwV3 u = vw3_cross(v, F[s]); const float ou = sg_rnd((uint32_t)s, 5), ov = sg_rnd((uint32_t)s, 6);
        while (a0 < a1) { const int t = st[a0++]; for (int c = 0; c < 3; c++) { const GV3 p = q->p[q->t[t][c]]; const VwV3 w = vw_v3((float)p.x, (float)p.y, (float)p.z); q->uv[3 * t + c][0] = vw3_dot(w, u) / tile + ou; q->uv[3 * t + c][1] = vw3_dot(w, v) / tile * .5f + ov; } for (int c = 0; c < 3; c++) { const int h = opp ? opp[3 * t + c] : -1; if (h < 0) continue; const int k = h / 3; if (ch[k] < 0 && vw3_dot(F[k], F[s]) > .70f && fabsf(vw3_dot(T[k], T[s])) > .80f) { ch[k] = s; st[a1++] = k; } } }
    }
    geo_append(m, q, NULL); geo_free(q); free(opp); free(ch); free(st); free(T); free(F);
}
static void sg_braid_cards(GeoMesh *m, const SgGroom *g, int mat) {      /* cada tranca um tubo de cinco lados */
    const int ns = (int)ceilf(g->st.len / .045f), per = 3 * ns + SG_RIM + 1, nb = g->ng / per; const float R = .0044f * 1.02f; enum { SIDES = 4 };
    for (int b = 0; b < nb; b++) {
        const int M = ns * 3; int ring[2][SIDES + 1] = {{0}}; VwV3 pn[2][SIDES + 1], last = {0, 0, 0}, fr = g->gn[b * per]; float v = 0;
        for (int k = 0; k <= M; k++) {
            int e = k / 3, i = k % 3 * 10; if (e == ns) { e = ns - 1; i = SG_GP - 1; } VwV3 c = {0, 0, 0}, d = c; for (int j = 0; j < 3; j++) { const float (*p)[4] = (const float (*)[4])g->gp + (size_t)(b * per + 3 * e + j) * SG_GP; c = vw3_add(c, vw3_mul(sg_v3(p[i]), 1.f / 3)); d = vw3_add(d, vw3_sub(sg_v3(p[i + 1 < SG_GP ? i + 1 : i]), sg_v3(p[i ? i - 1 : 0]))); }
            const VwV3 T = vw3_norm(d); fr = vw3_norm(vw3_sub(fr, vw3_mul(T, vw3_dot(fr, T)))); const VwV3 N = vw3_cross(T, fr); const float v1 = k ? v + vw3_len(vw3_sub(c, last)) / g->st.wave_l : 0, r = R * (k == M ? .45f : 1 - .25f * (float)k / (float)M); VwV3 nn[SIDES + 1]; int nw[SIDES + 1];
            for (int s = 0; s <= SIDES; s++) { const float a = 2 * SG_PI * (float)(s % SIDES) / SIDES; nn[s] = vw3_add(vw3_mul(fr, cosf(a)), vw3_mul(N, sinf(a))); const VwV3 p = vw3_add(c, vw3_mul(nn[s], r)); nw[s] = s < SIDES ? geo_vert(m, (GV3){p.x, p.y, p.z}) : nw[0]; }
            if (k) for (int s = 0; s < SIDES; s++) { const int q[4] = {ring[0][s], ring[0][s + 1], nw[s + 1], nw[s]}; const float U[4] = {(float)s * .5f, (float)(s + 1) * .5f, (float)(s + 1) * .5f, (float)s * .5f}, V[4] = {v, v, v1, v1}; const VwV3 Q[4] = {pn[0][s], pn[0][s + 1], nn[s + 1], nn[s]}; for (int h = 0; h < 2; h++) { const int x[3] = {0, h ? 2 : 1, h ? 3 : 2}; const int t = geo_tri(m, q[x[0]], q[x[1]], q[x[2]], mat); if (t >= 0) for (int c2 = 0; c2 < 3; c2++) sg_put(m, t, c2, U[x[c2]], V[x[c2]], Q[x[c2]]); } }
            memcpy(ring[0], nw, sizeof nw); memcpy(pn[0], nn, sizeof nn); v = v1; last = c;
        }
    }
}
/* barba por fazer: tracos curtos espalhados pela faixa inteira, sem raiz comum */
static void sg_dashes(SgCv *q, int x0, int cw, int n, float len, float px, VwV3 c, float salt, uint32_t seed) {
    for (int j = 0; j < n; j++) {
        const uint32_t s = seed + (uint32_t)j * 131u; const float l = len * (.5f + .7f * sg_rnd(s, 1)), y0 = sg_rnd(s, 2) * ((float)q->h - l), xa = (float)x0 + px + 2 + sg_rnd(s, 3) * ((float)cw - 2 * px - 4), sl = (sg_rnd(s, 4) - .5f) * .16f, b = (.70f + .40f * sg_rnd(s, 5)) * (sg_rnd(s, 6) < salt ? .42f : 1);
        for (int y = (int)y0; y < (int)(y0 + l); y++) { const float t = ((float)y - y0) / l, x = xa + sl * (float)(y - (int)y0) * .5f, hw = px * (1 - .5f * t); for (int X = (int)floorf(x - hw - .5f); X <= (int)ceilf(x + hw + .5f); X++) { const float a = vw_clampf(fminf((float)X + 1, x + hw) - fmaxf((float)X, x - hw), 0, 1); if (a <= 0 || X < x0 + 1 || X >= x0 + cw - 1) continue; float *o = q->px + ((size_t)y * q->w + X) * 4; const float cc[3] = {c.x * b, c.y * b, c.z * b}; for (int i = 0; i < 3; i++) o[i] += a * (cc[i] - o[i]); o[3] = 1 - (1 - o[3]) * (1 - a); } }
    }
}
static int sg_face_kind(const SgStyle *st) { return !sg_is_beard(st) ? fabsf(st->len - .009f) < 1e-5f ? 0 : 1 : 2; }      /* sobrancelha, cilios, barba */
/* o penteado s em triangulos, num .glb so dele, no lugar em que esta na pessoa */
static int sg_cards(SgShot *s, const char *out) {
    const SgGroom *g = &s->g[0]; const SgStyle *st = &g->st; const SgBase B = {&s->c.head, &s->sdf}; const int bald = !strcmp(st->name, "none"), braid = !strcmp(st->name, "braids"), radial = st->comb == 2; char tmp[1700]; snprintf(tmp, sizeof tmp, "%.1600s.png", out);
    GeoScene *S = geo_scene(); const float white[4] = {1, 1, 1, 1}; const VwV3 rgb = sg_hair_rgb(st); long nh = 0, nm = 0, nf = 0; float (*p)[4] = xalloc(SG_NP_MAX, sizeof *p); const VwV3 zero = {0, 0, 0}; SgSkin skin; sg_skin_make(&skin, &s->c);
    const int mh = geo_scene_mat(S, "hair_strands", white, 0, .48f), mi = geo_scene_mat(S, "hair_inner", white, 0, .55f), mf = geo_scene_mat(S, "eyebrow_lash_beard", white, 0, .60f); S->mat[mh].alpha = S->mat[mf].alpha = 1; S->mat[mh].cutoff = S->mat[mf].cutoff = .4f;
    if (!bald) {
        const float L = st->len; int n, seg; float w; if (L < .02f) { n = 1700; seg = 1; w = .011f; } else if (L < .08f) { n = 1150; seg = 3; w = .013f; } else if (L < .20f) { n = 760; seg = 5; w = .018f; } else { n = 430; seg = st->wave_l > .05f && st->wave_r > .004f ? 11 : 9; w = .024f; } if (radial && L > .03f) { n = 1250; seg = 3; w = .022f; } if (braid) { n = 700; seg = 1; w = .012f; }
        /* textura das mechas: 8 colunas, da mais fechada a mais solta */
        SgCv q = sg_cv(2048, L < .08f ? 512 : 1024, vw3_mul(rgb, .75f)); const float px = L < .08f ? 3.0f : 1.7f, wl = st->wave_l > 0 ? L / st->wave_l : 0, amp = braid ? 0 : fminf(.30f, st->wave_r / w), in_tex = st->wave_l < .05f && st->wave_r > .0008f ? 1.f : 0.f;
        for (int k = 0; k < 8; k++) { static const float D[8] = {1, 1, .80f, .80f, .60f, .50f, .22f, .10f}; const float d = D[k]; SgLock l = {(int)((L < .08f ? 62 : 120) * d) + 6, k < 6 ? .92f : .70f, (k < 2 ? .80f : k < 6 ? .58f : .35f) * (radial ? 1.15f : 1), k < 2 ? .80f : .55f, 1, px, in_tex * amp, fminf(wl, 14), .05f + .05f * (float)(k > 3), .55f, 0, k < 2 ? .10f : k < 6 ? .28f : .15f, sg_salt(st)}; if (in_tex > 0) { l.in *= 1 - amp; l.out *= .55f; } sg_lock(&q, k * 256, 256, &l, rgb, 1000u + (uint32_t)k * 977u); }
        S->mat[mh].tex_base = sg_cv_image(S, &q, tmp); q = sg_cv(512, braid ? 512 : 1024, vw3_mul(rgb, .45f)); for (int i = 0; i < q.w * q.h; i++) q.px[i * 4 + 3] = 1;
        if (braid) sg_braid_paint(&q, rgb); else { const SgLock l = {900, 1, 1, 1, 1, 1.5f, in_tex > 0 ? .05f : .012f, in_tex > 0 ? 6 : 1, .02f, .62f, 1, 0, sg_salt(st)}; sg_lock(&q, 0, 512, &l, vw3_mul(rgb, .86f), 77u); } S->mat[mi].tex_base = sg_cv_image(S, &q, tmp);
        GeoMesh *m = geo_new(); geo_attr(m, GEO_UV | GEO_NR); int *id = xalloc((size_t)n + 521, sizeof *id); uint8_t *ok = NULL; const int per = 3 * (int)ceilf(L / .045f) + SG_RIM + 1; if (braid) { ok = xalloc((size_t)g->ns + 1, 1); for (int i = 0; i < g->ns; i++) ok[i] = (int)(g->s[i].g01 & 65535u) % per >= per - SG_RIM - 1; sg_braid_cards(m, g, mi); }
        else if (L > .05f || radial) { const size_t np = (size_t)g->ns * st->np; float (*pt)[4] = xalloc(np, sizeof *pt); for (int i = 0; i < g->ns; i++) sg_expand(g, (const float (*)[4])g->gp, &s->sdf, i, pt + (size_t)i * st->np); for (size_t i = 0; i < np; i++) pt[i][3] *= 60000.f / (float)(g->ns > 1000 ? g->ns : 1000) * 2;      /* a mesma massa com qualquer numero de fios */ SgVol v; SgMass ms; sg_vol_make(&v, (const float (*)[4])pt, g->ns, st->np, &s->sdf, .004f, NULL); if (sg_mass_make(&ms, &v, &s->sdf, radial ? 5.f : 7.f)) sg_mass_cards(m, &ms, 2200, in_tex > 0 ? .06f : .05f, mi); sg_mass_free(&ms); sg_vol_free(&v); free(pt); }
        nm = m->nt; n = sg_pick(g, n, ok, id); for (int i = 0; i < n; i++) {
            const uint32_t sd = (uint32_t)i * 7919u + 3u; int np = st->np; sg_expand(g, (const float (*)[4])g->gp, &s->sdf, id[i], p);
            if (L < .03f || braid) {      /* fio curto demais para uma faixa: deita na direcao em que o cabelo cai */
                VwV3 r = sg_v3(p[0]), N = sg_out(&B, r), gn; if (sg_sdf_at(&s->sdf, r, &gn) < .019f) N = gn; VwV3 f = braid ? vw3_sub(sg_v3(p[np - 1]), r) : vw_v3((sg_rnd(sd, 5) - .5f) * .5f, -.8f, -.45f + .3f * sg_rnd(sd, 6)); f = vw3_norm(vw3_sub(f, vw3_mul(N, vw3_dot(f, N)))); const float l = braid ? .016f : fmaxf(.009f, L); const VwV3 d = vw3_norm(vw3_add(vw3_mul(f, .92f), vw3_mul(N, braid ? .10f : .25f + 14 * L))); for (int k = 0; k < 4; k++) { const VwV3 e = vw3_add(r, vw3_add(vw3_mul(d, l * (float)k / 3), vw3_mul(N, .0006f))); p[k][0] = e.x; p[k][1] = e.y; p[k][2] = e.z; } np = 4;
            }
            if (!braid && !radial && L < .08f) sg_skin_lift(&skin, p, np, .0010f, .0040f);      /* rente, a faixa entrava na pele e sobravam cacos dela na testa e na nuca */
            float len = 0; for (int k = 1; k < np; k++) len += vw3_len(vw3_sub(sg_v3(p[k]), sg_v3(p[k - 1]))); if (L >= .08f && len < .035f) continue; const float full = vw_clampf(len / fmaxf(L * .7f, .009f), .30f, 1), rr = sg_rnd(sd, 1); const int col = i < n * (radial ? 70 : 45) / 100 ? (int)(rr * 2) : i < n * 85 / 100 ? 2 + (int)(rr * 4) : 6 + (int)(rr * 2); const float u0 = ((float)col + .012f) / 8, u1 = ((float)col + .988f) / 8; const int fl = sg_rnd(sd, 2) < .5f; int sg = (int)ceilf((float)seg * full); if (sg < 1) sg = 1;
            sg_strip(m, &B, (const float (*)[4])p, np, sg, w * (.45f + .55f * full) * (.85f + .3f * sg_rnd(sd, 3)), radial && L > .05f ? (sg_rnd(sd, 4) - .5f) * 3.1f : (sg_rnd(sd, 4) - .5f) * .5f, zero, fl ? u1 : u0, fl ? u0 : u1, radial && L > .05f, mh);
        }
        if (L >= .08f && !braid) {      /* junto da pele: faixas curtas, so com o comeco do fio, para o couro nao aparecer na risca e na testa */
            const int z = sg_pick(g, 520, NULL, id); for (int i = 0; i < z; i++) { const uint32_t sd = (uint32_t)i * 6151u + 11u; sg_expand(g, (const float (*)[4])g->gp, &s->sdf, id[i], p); int e = 1; float l = 0; for (; e < st->np && l < .040f; e++) l += vw3_len(vw3_sub(sg_v3(p[e]), sg_v3(p[e - 1]))); if (e < 2 || l < .03f) continue; sg_skin_lift(&skin, p, e, .0008f, .0040f); const int col = 2 + (int)(sg_rnd(sd, 1) * 4); sg_strip(m, &B, (const float (*)[4])p, e, 2, .019f, (sg_rnd(sd, 4) - .5f) * .3f, zero, ((float)col + .012f) / 8, ((float)col + .988f) / 8, 0, mh); }
        }
        nh = m->nt - nm; free(id); free(ok); geo_scene_node(S, "hair", -1, geo_scene_mesh(S, m, "hair"));
    }
    if (s->ng > 1) {      /* rosto: 8 colunas de 256: 0-2 sobrancelha, 3-4 cilios, 5-7 barba. A pele por baixo vem pintada (paint.c): aqui so vai o que sai dela */
        SgCv q = sg_cv(2048, 512, vw3_mul(rgb, .5f)); int kind[4] = {0}; for (int i = 1; i < s->ng; i++) kind[i] = sg_face_kind(&s->g[i].st); GeoMesh *m = geo_new(); geo_attr(m, GEO_UV | GEO_NR);
        for (int k = 0; k < 8; k++) {
            const int f = k < 3 ? 0 : k < 5 ? 1 : 2; const SgStyle *t = st; for (int i = 1; i < s->ng; i++) if (kind[i] == f) t = &s->g[i].st; SgStyle ls; if (f == 1) { ls = sg_lash_tint(t, st); t = &ls; } const VwV3 c = vw3_mul(sg_hair_rgb(t), f == 1 ? .80f : f ? 1.12f : .92f); const float sa = f == 1 ? 0 : sg_salt(t);
            if (f == 2 && t->len < .005f) { sg_dashes(&q, k * 256, 256, 46 - 12 * (k - 5), 512 * .22f, 1.5f, c, sa, 5000u + (uint32_t)k * 331u); continue; }
            const SgLock l = f == 0 ? (SgLock){7, .80f, .55f, .70f, 1, 3.6f, 0, 0, .06f, .3f, 0, .5f, sa} : f == 1 ? (SgLock){4, .25f, .90f, .75f, 1, 3.2f, 0, 0, .02f, .2f, 0, 0} : t->len > .03f ? (SgLock){46 - 8 * (k - 5), .92f, .55f, .55f, 1, 1.5f, .05f, 2, .12f, .50f, 0, .6f, sa} : (SgLock){34 - 7 * (k - 5), .95f, .80f, .50f, 1, 1.7f, .03f, 1.5f, .12f, .45f, 0, .7f, sa}; sg_lock(&q, k * 256, 256, &l, c, 5000u + (uint32_t)k * 331u);
        }
        S->mat[mf].tex_base = sg_cv_image(S, &q, tmp);
        for (int i = 1; i < s->ng; i++) if (kind[i] == 2 && s->g[i].st.len > .03f) {      /* a barba comprida tem volume: a mesma massa de triangulos do cabelo, por dentro das faixas */
            const int mb = geo_scene_mat(S, "beard_inner", white, 0, .60f); SgCv b = sg_cv(512, 512, vw3_mul(sg_hair_rgb(&s->g[i].st), .5f)); for (int z = 0; z < b.w * b.h; z++) b.px[z * 4 + 3] = 1; const SgLock l = {700, 1, 1, 1, 1, 1.5f, .03f, 3, .02f, .62f, 1, 0, sg_salt(&s->g[i].st)}; sg_lock(&b, 0, 512, &l, vw3_mul(sg_hair_rgb(&s->g[i].st), .82f), 91u); S->mat[mb].tex_base = sg_cv_image(S, &b, tmp);
            const VwV3 hc = s->c.head.c, far_ = vw_v3(.3f, .4f, .3f); SgHair h; sg_hair_build(&h, &s->g[i], NULL, &s->f, vw3_sub(hc, far_), vw3_add(hc, far_), 3.f, NULL, NULL, 0); sg_mass_cards(m, &h.mass, 1100, .045f, mb); sg_hair_free(&h); nf = m->nt;
        }
        for (int i = 1; i < s->ng; i++) {
            SgGroom fg = s->g[i]; fg.st.wave_r = 0; fg.st.frizz *= .3f; const SgGroom *f = &fg; const int k = kind[i]; const float L = f->st.len;      /* a onda do fio ja esta no desenho: na faixa inteira ela virava garrancho */
            const int stub = k == 2 && L < .005f, big = k == 2 && L > .03f, few = k == 2 && f->ns < 14000, n = k == 0 ? 240 : k == 1 ? 90 : stub ? 700 : (big ? 1500 : 2000) * (few ? 9 : 20) / 20, seg = k == 1 ? 2 : k == 0 ? 2 : stub ? 1 : big ? 4 : 2; const float w = k == 0 ? .0026f : k == 1 ? .0026f : stub ? .0085f : big ? .011f : .0075f; int *id = xalloc((size_t)n + 1, sizeof *id); const int c = sg_pick(f, n, NULL, id);
            for (int j = 0; j < c; j++) {
                const uint32_t sd = (uint32_t)j * 104729u + (uint32_t)i; sg_expand(f, (const float (*)[4])f->gp, NULL, id[j], p); int np = f->st.np; if (stub) { const VwV3 r = sg_v3(p[0]), d = vw3_norm(vw3_sub(sg_v3(p[np - 1]), r)); VwV3 N = sg_out(&B, r), gn; if (sg_sdf_at(&s->sdf, r, &gn) < .019f) N = gn; const VwV3 t = vw3_norm(vw3_sub(d, vw3_mul(N, vw3_dot(d, N)))); for (int z = 0; z < 4; z++) { const VwV3 e = vw3_add(r, vw3_add(vw3_mul(t, .008f * ((float)z / 3 - .5f)), vw3_mul(N, .0005f))); p[z][0] = e.x; p[z][1] = e.y; p[z][2] = e.z; } np = 4; }
                if (k != 1) sg_skin_lift(&skin, p, np, k ? stub ? .0005f : .0007f : .0005f, k ? stub ? .0005f : big ? .0060f : .0026f : .0009f);
                const int col = k == 0 ? (int)(sg_rnd(sd, 1) * 3) : k == 1 ? 3 + (int)(sg_rnd(sd, 1) * 2) : 5 + (int)(sg_rnd(sd, 1) * 3); sg_strip(m, &B, (const float (*)[4])p, np, seg, w * (.85f + .3f * sg_rnd(sd, 2)), k == 1 ? 0 : (sg_rnd(sd, 3) - .5f) * .4f, k == 1 ? vw_v3(1, 0, 0) : zero, ((float)col + .02f) / 8, ((float)col + .98f) / 8, k == 1, mf);
            }
            free(id);
        }
        nm += nf; nf = m->nt - nf; if (m->nt) geo_scene_node(S, "face_hair", -1, geo_scene_mesh(S, m, "face_hair")); else geo_free(m);
    }
    free(p); sg_skin_free(&skin); const int ok = nh + nm + nf > 0 && geo_glb_save(S, out); if (ok) printf("hair in triangles: %ld inside, %ld in strips with strands, %ld in eyebrows, lashes and beard: %s\n", nm, nh, nf, out); else fprintf(stderr, "error: %s\n", nh + nm + nf ? geo_err() : "there is no hair to write"); geo_scene_free(S); return !ok;
}
