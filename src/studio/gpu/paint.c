/* ---------- studio/gpu/paint.c: o comeco dos fios pintado na textura da pele (docs/studio/hair.md) ----------
 * Num jogo o cabelo tem muito menos fios que o daqui, e entre eles aparecia a pele limpa: a barba virava salpico. Aqui todo fio do penteado
 * (barba, sobrancelha, couro cabeludo) deixa na textura da pele os seus primeiros milimetros, na largura de verdade; por cima vao os fios soltos.
 * A barba por fazer e quase so isto. Serve a versao de jogo (bake.c) e a do FiveM (cards.c), porque os dois leem a mesma textura. */
static VwV3 sg_hair_rgb(const SgStyle *st);      /* cards.c */
/* a pele perto da cabeca numa grade: ponto mais perto, com o triangulo e o lugar nele */
typedef struct { const SgChar *c; VwV3 lo; float h; int n[3], *head, *next, *tri, m; } SgSkin;
static void sg_skin_free(SgSkin *k) { free(k->head); free(k->next); free(k->tri); }
static void sg_skin_make(SgSkin *k, const SgChar *c) {
    memset(k, 0, sizeof *k); k->c = c; k->h = .006f; const VwV3 R = vw_v3(.17f, .26f, .19f); k->lo = vw3_sub(c->head.c, R); for (int a = 0; a < 3; a++) k->n[a] = (int)(2 * (&R.x)[a] / k->h) + 1; k->head = xalloc((size_t)k->n[0] * k->n[1] * k->n[2], sizeof(int)); memset(k->head, 255, (size_t)k->n[0] * k->n[1] * k->n[2] * sizeof(int)); int cap = 0;
    if (c->on) for (int t = 0; t < c->all.nt; t++) {
        if (c->cls[c->g.tri[c->tri[t]].inst] != SG_C_SKIN) continue; const uint32_t *x = c->all.ix + t * 3L; const VwV3 a = c->all.p[x[0]], b = c->all.p[x[1]], d = c->all.p[x[2]]; const VwV3 lo = vw3_min(a, vw3_min(b, d)), hi = vw3_max(a, vw3_max(b, d)); int q0[3], q1[3], out = 0;
        for (int e = 0; e < 3; e++) { q0[e] = (int)floorf(((&lo.x)[e] - (&k->lo.x)[e] - .003f) / k->h); q1[e] = (int)floorf(((&hi.x)[e] - (&k->lo.x)[e] + .003f) / k->h); if (q1[e] < 0 || q0[e] >= k->n[e]) out = 1; if (q0[e] < 0) q0[e] = 0; if (q1[e] >= k->n[e]) q1[e] = k->n[e] - 1; } if (out) continue;
        for (int z = q0[2]; z <= q1[2]; z++) for (int y = q0[1]; y <= q1[1]; y++) for (int i = q0[0]; i <= q1[0]; i++) {
            if (k->m == cap) { cap = cap ? cap * 2 : 65536; k->next = realloc(k->next, (size_t)cap * sizeof(int)); k->tri = realloc(k->tri, (size_t)cap * sizeof(int)); if (!k->next || !k->tri) abort(); } int *h = k->head + ((size_t)z * k->n[1] + y) * k->n[0] + i; k->tri[k->m] = t; k->next[k->m] = *h; *h = k->m++; }
    }
}
static int sg_skin_at(const SgSkin *k, VwV3 p, float *u, float *v, VwV3 *q, VwV3 *n) {      /* -1 = longe da pele */
    const int x = (int)floorf((p.x - k->lo.x) / k->h), y = (int)floorf((p.y - k->lo.y) / k->h), z = (int)floorf((p.z - k->lo.z) / k->h); if (x < 0 || y < 0 || z < 0 || x >= k->n[0] || y >= k->n[1] || z >= k->n[2]) return -1; float best = 1e9f; int bt = -1; const SgSurf *s = &k->c->all;
    for (int i = k->head[((size_t)z * k->n[1] + y) * k->n[0] + x]; i >= 0; i = k->next[i]) { const uint32_t *t = s->ix + k->tri[i] * 3L; float a, b; const float d = sg_tri_dist2(p, s->p[t[0]], s->p[t[1]], s->p[t[2]], &a, &b); if (d < best && vw3_dot(vw3_cross(vw3_sub(s->p[t[1]], s->p[t[0]]), vw3_sub(s->p[t[2]], s->p[t[0]])), vw3_sub(p, k->c->head.c)) > 0) { best = d; bt = k->tri[i]; *u = a; *v = b; } } if (bt < 0) return -1;
    const uint32_t *t = s->ix + bt * 3L; const float w = 1 - *u - *v; *q = vw3_add(vw3_mul(s->p[t[0]], w), vw3_add(vw3_mul(s->p[t[1]], *u), vw3_mul(s->p[t[2]], *v))); *n = vw3_norm(vw3_add(vw3_mul(s->n[t[0]], w), vw3_add(vw3_mul(s->n[t[1]], *u), vw3_mul(s->n[t[2]], *v)))); return bt;
}
/* poe os pontos de um fio ao menos a lo (raiz) .. hi (ponta) da pele: a pele do jogo tem menos triangulos, e a faixa rente entrava nela em pedacos */
static void sg_skin_lift(const SgSkin *k, float (*p)[4], int np, float lo, float hi) {
    for (int i = 0; i < np; i++) { VwV3 e = sg_v3(p[i]), q, n; float u, v; if (sg_skin_at(k, e, &u, &v, &q, &n) < 0) continue; const float d = vw3_dot(vw3_sub(e, q), n), want = lo + (hi - lo) * (float)i / (float)(np - 1); if (d >= want || d < -.02f) continue; e = vw3_add(e, vw3_mul(n, want - d)); p[i][0] = e.x; p[i][1] = e.y; p[i][2] = e.z; }
}
static float sg_tone1(const SgStyle *st, uint32_t seed) { const float r = sg_rnd(seed, 72); return sg_rnd(seed, 73) < sg_salt(st) ? .34f + .22f * r : sg_salt(st) > 0 ? .95f + .30f * r : .80f + .34f * r; }      /* claridade de um fio em volta da cor do penteado */
/* a cor da pele do personagem com os fios pintados, em RGBA. want: maior lado que serve; 0 = o do arquivo. NULL = nao ha textura de pele */
static uint8_t *sg_paint(const SgShot *s, int want, int *W, int *H) {
    const SgChar *c = &s->c; int mat = -1; if (!c->on) return NULL;
    { long *cnt = xalloc((size_t)c->s.nmat + 1, sizeof *cnt); for (int t = 0; t < c->all.nt; t++) { const VwInst *in = &c->g.inst[c->g.tri[c->tri[t]].inst]; if (c->cls[c->g.tri[c->tri[t]].inst] == SG_C_SKIN && c->all.p[c->all.ix[t * 3L]].y > c->head.c.y - c->head.r.y) cnt[c->s.prim[in->prim].mat]++; } for (int m = 0; m < c->s.nmat; m++) if (cnt[m] > (mat < 0 ? 0 : cnt[mat])) mat = m; free(cnt); }
    if (mat < 0 || c->s.mat[mat].sb.tex < 0 || c->s.mat[mat].sb.xf) return NULL; const VwSlot *sl = &c->s.mat[mat].sb; const VwTex *tx = &c->s.tex[sl->tex]; int L = 0; while (want && L + 1 < tx->nl && (tx->lw[L] > want || tx->lh[L] > want)) L++;
    const int w = tx->lw[L], h = tx->lh[L]; const size_t N = (size_t)w * h; if (!tx->px[L] || w < 64 || h < 64) return NULL; uint8_t *px = xalloc(N, 4); memcpy(px, tx->px[L], N * 4); float *cov = xalloc(N, sizeof *cov), *lum = xalloc(N, sizeof *lum), (*p)[4] = xalloc(SG_NP_MAX, sizeof *p); SgSkin k; sg_skin_make(&k, c);
    for (int i = 0; i < s->ng; i++) {
        const SgGroom *g = &s->g[i]; const SgStyle *st = &g->st; if ((!i && !strcmp(st->name, "none")) || (i && fabsf(st->len - .010f) < 1e-5f) || g->ns < 1) continue;      /* careca; cilios nao tocam a pele */
        const int beard = i && sg_is_beard(st), stub = beard && st->len < .005f; const float len = !i ? .004f : beard ? stub ? st->len : fminf(.5f * st->len, .0055f) : .0035f, dens = !i ? vw_clampf(120000.f / (float)g->ns, 1, 12) * (strcmp(st->name, "braids") ? 3.f : 1.f) : beard ? stub ? 1.5f : 2.2f : .8f, top = !i ? .88f : beard ? stub ? .72f : .70f : .55f; const VwV3 rgb = sg_hair_rgb(st);
        memset(cov, 0, N * sizeof *cov); memset(lum, 0, N * sizeof *lum); const int per = !i && !strcmp(st->name, "braids");
        for (int j = 0; j < g->ns; j++) {
            sg_expand(g, (const float (*)[4])g->gp, i ? NULL : &s->sdf, j, p); const VwV3 r = sg_v3(p[0]); VwV3 q, n; float u, v; const int t = sg_skin_at(&k, r, &u, &v, &q, &n); if (t < 0 || vw3_len(vw3_sub(q, r)) > .004f || vw3_dot(n, vw3_sub(r, c->head.c)) < 0) continue;      /* virada para o centro: a pele de dentro da boca */
            const VwTri *tr = &c->g.tri[c->tri[t]]; const VwInst *in = &c->g.inst[tr->inst]; const VwPrim *pr = &c->s.prim[in->prim]; if (pr->mat != mat || !pr->uv[sl->uv]) continue;
            float l = 0; VwV3 e = r; for (int z = 1; z < st->np && l < len; z++) { const VwV3 a = sg_v3(p[z]); const float d = vw3_len(vw3_sub(a, e)); if (l + d > len) e = sg_mix(e, a, (len - l) / d); else e = a; l += d; } VwV3 D = vw3_sub(e, r); D = vw3_sub(D, vw3_mul(n, vw3_dot(D, n))); if (per) D = vw3_mul(D, .5f);
            const float *U = pr->uv[sl->uv]; float a[3][2]; for (int z = 0; z < 3; z++) { const size_t o = (size_t)(tr->v[z] - in->v0) * 2; a[z][0] = U[o]; a[z][1] = U[o + 1]; }
            const VwV3 e1 = vw3_sub(c->all.p[c->all.ix[t * 3L + 1]], c->all.p[c->all.ix[t * 3L]]), e2 = vw3_sub(c->all.p[c->all.ix[t * 3L + 2]], c->all.p[c->all.ix[t * 3L]]); const float g11 = vw3_dot(e1, e1), g12 = vw3_dot(e1, e2), g22 = vw3_dot(e2, e2), det = g11 * g22 - g12 * g12; if (det < 1e-18f) continue;      /* o passo na pele vira passo na textura */
            const float b1 = vw3_dot(D, e1), b2 = vw3_dot(D, e2), du = (g22 * b1 - g12 * b2) / det, dv = (g11 * b2 - g12 * b1) / det, X0 = (a[0][0] + u * (a[1][0] - a[0][0]) + v * (a[2][0] - a[0][0])) * (float)w, Y0 = (a[0][1] + u * (a[1][1] - a[0][1]) + v * (a[2][1] - a[0][1])) * (float)h, dx = (du * (a[1][0] - a[0][0]) + dv * (a[2][0] - a[0][0])) * (float)w, dy = (du * (a[1][1] - a[0][1]) + dv * (a[2][1] - a[0][1])) * (float)h;
            const float T = sqrtf(dx * dx + dy * dy), ln = vw3_len(D); const float area = fabsf((a[1][0] - a[0][0]) * (a[2][1] - a[0][1]) - (a[2][0] - a[0][0]) * (a[1][1] - a[0][1])) * (float)w * (float)h, sc = sqrtf(area / sqrtf(det)); if (T > 60 || ln < 1e-6f) continue;      /* sc: pontos da textura por metro, aqui */
            const int ns = 1 + (int)(T * 1.6f); const float ink = 2 * st->rad * sc * (ln * sc) / (float)ns * dens, tone = sg_tone1(st, g->s[j].seed);
            for (int z = 0; z < ns; z++) { const float f = ((float)z + .5f) / (float)ns, x = X0 + dx * f - .5f, y = Y0 + dy * f - .5f; const int xi = (int)floorf(x), yi = (int)floorf(y); const float fx = x - (float)xi, fy = y - (float)yi; for (int c2 = 0; c2 < 4; c2++) { const int xx = ((xi + (c2 & 1)) % w + w) % w, yy = ((yi + (c2 >> 1)) % h + h) % h; const float m = ink * (1.3f - .6f * f) * (c2 & 1 ? fx : 1 - fx) * (c2 >> 1 ? fy : 1 - fy); cov[(size_t)yy * w + xx] += m; lum[(size_t)yy * w + xx] += m * tone; } }
        }
        for (size_t z = 0; z < N; z++) if (cov[z] > 1e-4f) { const float a = top * (1 - expf(-cov[z] / top)), t = lum[z] / cov[z] * .80f; const float C[3] = {rgb.x * t, rgb.y * t, rgb.z * t}; for (int e = 0; e < 3; e++) px[z * 4 + e] = (uint8_t)(vw_clampf((float)px[z * 4 + e] + a * (255 * C[e] - (float)px[z * 4 + e]), 0, 255) + .5f); }
    }
    free(cov); free(lum); free(p); sg_skin_free(&k); *W = w; *H = h; return px;
}
static int sg_paint_save(const char *path, uint8_t *px, int w, int h) { for (size_t i = 0; i < (size_t)w * h; i++) memmove(px + i * 3, px + i * 4, 3); return vw_png(path, &px, 1, w, h, 0); }      /* comprimido: vai dentro do modelo. Estraga px */
