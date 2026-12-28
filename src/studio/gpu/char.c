/* ---------- studio/gpu/char.c: um personagem de fora (GLB) pronto para receber cabelo (docs/studio/hair.md) ----------
 * O cabelo em malha do arquivo nunca e desenhado: sai da cena, e as sobrancelhas e os cilios viram curvas nascidas onde estavam.
 * Sem arquivo, uma forma neutra (elipsoide e capsula, sem rosto) serve aos testes do repositorio. */
typedef struct {
    VwScene s; VwGeo g; int on;             /* on: veio de um GLB */
    SgSurf all, scalp; int *tri;            /* all: tudo o que se desenha; tri[t]: triangulo de g; scalp: so a pele da cabeca */
    SgHead head; float *root;               /* root: por vertice de all, quanto ha de cabelo nascendo ali */
    SgSurf brow, lash; int brow_mat;
} SgChar;
static int sg_has(const char *s, const char *const *w) { char b[160]; size_t i = 0; for (; s[i] && i < sizeof b - 1; i++) b[i] = (char)tolower((unsigned char)s[i]); b[i] = 0; for (; *w; w++) if (strstr(b, *w)) return 1; return 0; }
/* camada transparente (cornea por cima da iris): este desenho nao tem transparencia, entao o triangulo sai */
static int sg_clear(const VwScene *s, const VwGeo *g, int t) {
    const VwTri *r = &g->tri[t]; const VwInst *in = &g->inst[r->inst]; const VwPrim *p = &s->prim[in->prim]; const VwMat *m = &s->mat[p->mat]; float a = m->base[3], uv[6], c[4]; if (m->mode == VW_OPAQUE) return 0;
    if (m->sb.tex >= 0 && p->uv[m->sb.uv]) { const float *U = p->uv[m->sb.uv]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = (U[(r->v[0] - in->v0) * 2 + k] + U[(r->v[1] - in->v0) * 2 + k] + U[(r->v[2] - in->v0) * 2 + k]) / 3; vw_tex(s, &m->sb, uv, 1, c); a *= c[3]; }
    return a < (m->mode == VW_MASK ? m->cutoff : .5f);
}
static const char *const SG_W_BROW[] = {"eyebrow", "sobrancelha", NULL}, *const SG_W_LASH[] = {"eyelash", "cilio", NULL}, *const SG_W_HAIR[] = {"crespo", "fios", "cabelo", "barba", "tranca", "hair", "beard", "bigode", NULL}, *const SG_W_BODY[] = {"corpo", "body", "skin", "pele", NULL};
static void sg_surf_add(SgSurf *d, const VwGeo *g, int inst, int nv, int **tri) {      /* junta um pedaco da cena; os vertices vem inteiros */
    const uint32_t v0 = g->inst[inst].v0, b = (uint32_t)d->nv; int nt = 0; for (int t = 0; t < g->nt; t++) nt += g->tri[t].inst == inst;
    d->p = realloc(d->p, (size_t)(d->nv + nv) * sizeof(VwV3)); d->n = realloc(d->n, (size_t)(d->nv + nv) * sizeof(VwV3)); d->ix = realloc(d->ix, (size_t)(d->nt + nt) * 12 + 12); if (tri) *tri = realloc(*tri, (size_t)(d->nt + nt) * sizeof(int) + 4); if (!d->p || !d->n || !d->ix || (tri && !*tri)) abort();
    memcpy(d->p + b, g->p + v0, (size_t)nv * sizeof(VwV3)); memcpy(d->n + b, g->n + v0, (size_t)nv * sizeof(VwV3)); d->nv += nv;
    for (int t = 0; t < g->nt; t++) if (g->tri[t].inst == inst) { for (int k = 0; k < 3; k++) d->ix[(size_t)d->nt * 3 + k] = b + g->tri[t].v[k] - v0; if (tri) (*tri)[d->nt] = t; d->nt++; }
}
static void sg_nets(const float *f, const int n[3], VwV3 o, float h, SgSurf *s);
static void sg_char_free(SgChar *c) { sg_surf_free(&c->all); sg_surf_free(&c->scalp); sg_surf_free(&c->brow); sg_surf_free(&c->lash); free(c->tri); free(c->root); if (c->on) { vw_geo_free(&c->g); vw_free(&c->s); } memset(c, 0, sizeof *c); }
static void sg_neutral(SgChar *c) {      /* cabeca lisa sobre um pescoco: so para testar */
    const float q = .003f; const VwV3 lo = vw_v3(-.21f, 1.30f, -.18f); const int n[3] = {141, 154, 118}; float *f = xalloc((size_t)n[0] * n[1] * n[2], sizeof(float)); size_t i = 0;
    for (int z = 0; z < n[2]; z++) for (int y = 0; y < n[1]; y++) for (int x = 0; x < n[0]; x++) {
        const VwV3 p = vw_v3(lo.x + x * q, lo.y + y * q, lo.z + z * q), e = vw_v3(p.x / .076f, (p.y - 1.635f) / .108f, p.z / .095f), g = vw_v3(e.x / .076f, e.y / .108f, e.z / .095f); const float k = vw3_len(e); float d = k * (k - 1) / fmaxf(vw3_len(g), 1e-6f);
        const float yy = vw_clampf(p.y, 1.40f, 1.56f), d2 = sqrtf(p.x * p.x + (p.y - yy) * (p.y - yy) + p.z * p.z) - .052f, xx = vw_clampf(p.x, -.13f, .13f), d3 = sqrtf((p.x - xx) * (p.x - xx) + (p.y - 1.385f) * (p.y - 1.385f) + p.z * p.z) - .062f;
        float h = vw_clampf(.5f + .5f * (d2 - d) / .03f, 0, 1); d = d2 + (d - d2) * h - .03f * h * (1 - h); h = vw_clampf(.5f + .5f * (d3 - d) / .05f, 0, 1); d = d3 + (d - d3) * h - .05f * h * (1 - h);
        f[i++] = x && y && z && x < n[0] - 1 && y < n[1] - 1 && z < n[2] - 1 ? -d : -q;
    }
    sg_nets(f, n, lo, q, &c->all); free(f); const SgSurf *a = &c->all; SgSurf *b = &c->scalp; *b = *a; b->p = xalloc((size_t)a->nv, sizeof(VwV3)); b->n = xalloc((size_t)a->nv, sizeof(VwV3)); b->ix = xalloc((size_t)a->nt * 3, 4); memcpy(b->p, a->p, (size_t)a->nv * sizeof(VwV3)); memcpy(b->n, a->n, (size_t)a->nv * sizeof(VwV3)); memcpy(b->ix, a->ix, (size_t)a->nt * 12);
    c->head.c = vw_v3(0, 1.645f, 0); c->head.r = vw_v3(.076f, .098f, .095f);
}
static int sg_char_load(SgChar *c, const char *glb) {
    memset(c, 0, sizeof *c); if (!glb) { sg_neutral(c); goto root; }
    vw_tab(); if (!vw_load(&c->s, glb)) { fprintf(stderr, "error: %s\n", c->s.err); vw_free(&c->s); return 0; }
    c->on = 1; if (!vw_pose(&c->s, -1, 0, &c->g)) { fprintf(stderr, "error: nothing to draw in %s\n", glb); return 0; }
    int hj = -1; for (int i = 0; i < c->s.nnode; i++) if (c->s.node[i].is_joint && !strcasecmp(c->s.node[i].name, "head")) hj = i;
    for (int i = 0; i < c->s.nnode && hj < 0; i++) if (c->s.node[i].is_joint && strstr(c->s.node[i].name, "ead")) hj = i;
    VwV3 lo = vw_v3(1e9f, 1e9f, 1e9f), hi = vw_v3(-1e9f, -1e9f, -1e9f); long nh = 0;
    for (int i = 0; i < c->g.ninst; i++) {
        const VwInst *in = &c->g.inst[i]; const VwPrim *p = &c->s.prim[in->prim]; const VwNode *nd = &c->s.node[in->node]; char nm[200]; snprintf(nm, sizeof nm, "%s %s %s", nd->name, c->s.mesh[nd->mesh].name, c->s.mat[p->mat].name);
        if (sg_has(nm, SG_W_BROW)) { if (strstr(nm, "eyebrow")) sg_surf_add(&c->brow, &c->g, i, p->nv, NULL); continue; }
        if (sg_has(nm, SG_W_LASH)) { sg_surf_add(&c->lash, &c->g, i, p->nv, NULL); continue; }
        if (sg_has(nm, SG_W_HAIR)) continue;
        { const int t0 = c->all.nt; sg_surf_add(&c->all, &c->g, i, p->nv, &c->tri); int k = t0; for (int t = t0; t < c->all.nt; t++) if (!sg_clear(&c->s, &c->g, c->tri[t])) { memmove(c->all.ix + k * 3L, c->all.ix + t * 3L, 12); c->tri[k++] = c->tri[t]; } c->all.nt = k; }
        if (!sg_has(nm, SG_W_BODY)) continue;
        sg_surf_add(&c->scalp, &c->g, i, p->nv, NULL); if (hj < 0 || nd->skin < 0 || !p->jnt) continue;
        const VwSkin *sk = &c->s.skin[nd->skin];
        for (int v = 0; v < p->nv; v++) for (int k = 0; k < 4; k++) if (p->wgt[v * 4L + k] > .6f && p->jnt[v * 4L + k] < sk->n && sk->joint[p->jnt[v * 4L + k]] == hj) { const VwV3 q = c->g.p[in->v0 + (uint32_t)v]; lo = vw3_min(lo, q); hi = vw3_max(hi, q); nh++; }
    }
    if (nh < 100) { fprintf(stderr, "error: no head was found in %s (a joint named Head with skin on it)\n", glb); sg_char_free(c); return 0; }
    { const float H = hi.y - lo.y; c->head.r = vw_v3(.36f * H, .455f * H, .435f * H); c->head.c = vw_v3((lo.x + hi.x) * .5f, hi.y - .455f * H, lo.z + .435f * H); fprintf(stderr, "head %.3f %.3f %.3f to %.3f %.3f %.3f\n", lo.x, lo.y, lo.z, hi.x, hi.y, hi.z); }
root:
    c->root = xalloc((size_t)c->all.nv + 1, sizeof(float)); int m = 0;
    for (int t = 0; t < c->all.nt; t++) { int skin = 1; if (c->on) { const VwPrim *p = &c->s.prim[c->g.inst[c->g.tri[c->tri[t]].inst].prim]; const VwNode *nd = &c->s.node[c->g.inst[c->g.tri[c->tri[t]].inst].node]; char nm[200]; snprintf(nm, sizeof nm, "%s %s", nd->name, c->s.mat[p->mat].name); skin = sg_has(nm, SG_W_BODY); } if (skin) for (int k = 0; k < 3; k++) { const uint32_t v = c->all.ix[t * 3L + k]; c->root[v] = sg_scalp(&c->head, c->all.p[v]); m++; } }
    return m > 0;
}
static float sg_near(const SgSurf *m, VwV3 p, VwV3 *q, VwV3 *n) {      /* ponto da superficie mais perto */
    float best = 1e9f; for (int t = 0; t < m->nt; t++) { const uint32_t *x = m->ix + (size_t)t * 3; const VwV3 a = m->p[x[0]], b = m->p[x[1]], c = m->p[x[2]]; if (fabsf(a.x - p.x) > .03f || fabsf(a.y - p.y) > .03f || fabsf(a.z - p.z) > .03f) continue; float u, v; const float d = sg_tri_dist2(p, a, b, c, &u, &v); if (d < best) { best = d; *q = vw3_add(a, vw3_add(vw3_mul(vw3_sub(b, a), u), vw3_mul(vw3_sub(c, a), v))); *n = vw3_norm(vw3_add(vw3_mul(m->n[x[0]], 1 - u - v), vw3_add(vw3_mul(m->n[x[1]], u), vw3_mul(m->n[x[2]], v)))); } }
    return sqrtf(best);
}
/* penteado de fios soltos, cada um com sua guia: sobrancelha e cilios. dir: para onde; bend: para onde curva */
typedef struct { VwV3 p, d, bend; float len; } SgHairlet;
static void sg_hairlets(SgGroom *g, const SgHairlet *h, int n, const SgStyle *st) {
    memset(g, 0, sizeof *g); g->st = *st; g->ng = g->ns = n; g->gp = xalloc((size_t)n * SG_GP, sizeof *g->gp); g->glen = xalloc((size_t)n, 4); g->gn = xalloc((size_t)n, sizeof(VwV3)); g->s = xalloc((size_t)n, sizeof *g->s);
    for (int i = 0; i < n; i++) {
        VwV3 p = h[i].p, d = vw3_norm(h[i].d); const float dt = h[i].len / (SG_GP - 1); for (int k = 0; k < SG_GP; k++) { float *o = g->gp[i * SG_GP + k]; o[0] = p.x; o[1] = p.y; o[2] = p.z; o[3] = k < 2 ? 0.f : 1.f; p = vw3_add(p, vw3_mul(d, dt)); d = vw3_norm(vw3_add(d, vw3_mul(h[i].bend, 1.f / SG_GP))); }
        SgStrand *s = &g->s[i]; s->root[0] = h[i].p.x; s->root[1] = h[i].p.y; s->root[2] = h[i].p.z; s->g01 = (uint32_t)i | (uint32_t)i << 16; s->g2 = (uint32_t)i | 65535u << 16; s->w = 65535u; s->clump = (uint32_t)i; s->seed = sg_hash((uint32_t)i + 99u); g->glen[i] = h[i].len; g->gn[i] = d;
    }
}
static int sg_brows(SgGroom *g, const SgChar *c, const SgStyle *hair) {
    const SgSurf *b = &c->brow; if (!b->nt) return 0; const VwScene *s = &c->s; const VwPrim *pr = NULL; for (int i = 0; i < c->g.ninst; i++) { char nm[80]; snprintf(nm, sizeof nm, "%s", s->node[c->g.inst[i].node].name); if (strstr(nm, "eyebrow") || strstr(s->mesh[s->node[c->g.inst[i].node].mesh].name, "eyebrow")) pr = &s->prim[c->g.inst[i].prim]; }
    double tot = 0, *cum = xalloc((size_t)b->nt, sizeof *cum); for (int t = 0; t < b->nt; t++) { const uint32_t *x = b->ix + t * 3L; tot += vw3_len(vw3_cross(vw3_sub(b->p[x[1]], b->p[x[0]]), vw3_sub(b->p[x[2]], b->p[x[0]]))); cum[t] = tot; }
    const int want = 1100; SgHairlet *h = xalloc((size_t)want, sizeof *h); int n = 0; VwV3 lo = b->p[0], hi = lo; for (int i = 0; i < b->nv; i++) { lo = vw3_min(lo, b->p[i]); hi = vw3_max(hi, b->p[i]); } const float W = fmaxf(hi.x - c->head.c.x, 1e-3f);
    for (uint32_t i = 0; n < want && i < 40000u; i++) {
        const double r = tot * sg_rnd(i, 1); int t = 0; while (cum[t] < r && t < b->nt - 1) t++; const uint32_t *x = b->ix + t * 3L; float u = sg_rnd(i, 2), v = sg_rnd(i, 3); if (u + v > 1) { u = 1 - u; v = 1 - v; }
        if (pr && pr->uv[0]) { const VwSlot *sl = &s->mat[pr->mat].sb; if (sl->tex >= 0) { float uv[6]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = pr->uv[0][x[0] * 2 + k] * (1 - u - v) + pr->uv[0][x[1] * 2 + k] * u + pr->uv[0][x[2] * 2 + k] * v; float col[4]; vw_tex(s, sl, uv, 0, col); if (sg_rnd(i, 4) > sg_smooth(.05f, .5f, col[3])) continue; } }
        VwV3 p = vw3_add(vw3_mul(b->p[x[0]], 1 - u - v), vw3_add(vw3_mul(b->p[x[1]], u), vw3_mul(b->p[x[2]], v))), q, nn; p.y += (sg_rnd(i, 8) - .5f) * .0028f; if (sg_near(&c->scalp, p, &q, &nn) > .012f) continue;
        const float side = q.x > c->head.c.x ? 1.f : -1.f, k = vw_clampf(fabsf(q.x - c->head.c.x) / W, 0, 1), up = .95f - 1.15f * k; VwV3 d = vw_v3(side * (.25f + k), up * (1 - .5f * sg_rnd(i, 5)) + (sg_rnd(i, 6) - .5f) * .35f, 0); d = vw3_norm(vw3_sub(d, vw3_mul(nn, vw3_dot(d, nn))));
        h[n].p = vw3_add(q, vw3_mul(nn, .0001f)); h[n].d = vw3_add(d, vw3_mul(nn, .28f)); h[n].bend = vw3_add(vw3_mul(nn, -.30f), vw_v3(side * .25f, -.25f * k, 0)); h[n++].len = (.0085f - .0015f * k) * (.7f + .5f * sg_rnd(i, 7));
    }
    SgStyle st = *hair; st.np = 8; st.len = .009f; st.len_rnd = .1f; st.wave_r = 0; st.clump = 0; st.frizz = .02f; st.rad = 42e-6f; st.tip = .25f; st.eu = fmaxf(st.eu, 5.f); st.bm = .45f; if (n) sg_hairlets(g, h, n, &st); free(h); free(cum); return n;
}
static int sg_lashes(SgGroom *g, const SgChar *c, const SgStyle *hair) {      /* a tira do arquivo diz onde estao as palpebras: raiz perto da pele, ponta longe */
    const SgSurf *b = &c->lash; if (!b->nt) return 0; float *d = xalloc((size_t)b->nv, 4); VwV3 *q = xalloc((size_t)b->nv, sizeof *q), nn; for (int i = 0; i < b->nv; i++) { q[i] = b->p[i]; d[i] = sg_near(&c->scalp, b->p[i], &q[i], &nn); }
    SgHairlet *h = xalloc(900, sizeof *h); int n = 0; double tot = 0, *cum = xalloc((size_t)b->nt, sizeof *cum);
    for (int t = 0; t < b->nt; t++) { const uint32_t *x = b->ix + t * 3L; int k = 0; for (int e = 0; e < 3; e++) k += d[x[e]] < .0012f; if (k == 2) { VwV3 a[2]; int m = 0; for (int e = 0; e < 3; e++) if (d[x[e]] < .0012f) a[m++] = b->p[x[e]]; tot += vw3_len(vw3_sub(a[0], a[1])); } cum[t] = tot; }
    float my = 0; for (int i = 0; i < b->nv; i++) my += b->p[i].y / (float)b->nv;
    for (uint32_t i = 0; tot > 0 && n < 440 && i < 4000u; i++) {
        const double r = tot * sg_rnd(i, 1); int t = 0; while (t < b->nt - 1 && cum[t] <= r) t++; const uint32_t *x = b->ix + t * 3L; int a[2] = {0, 0}, m = 0, f = 0; for (int e = 0; e < 3; e++) if (d[x[e]] < .0012f) { if (m < 2) a[m++] = (int)x[e]; } else f = (int)x[e]; if (m != 2) continue;
        const float u = sg_rnd(i, 2); const VwV3 p = sg_mix(q[a[0]], q[a[1]], u), dir = vw3_norm(vw3_sub(b->p[f], sg_mix(b->p[a[0]], b->p[a[1]], .5f))); const int up = p.y > my; const float side = p.x > c->head.c.x ? 1.f : -1.f;
        h[n].p = p; h[n].d = vw3_add(dir, vw_v3((sg_rnd(i, 3) - .5f) * .4f + side * .15f, (sg_rnd(i, 4) - .5f) * .15f, 0)); h[n].bend = vw_v3(0, up ? 1.1f : -.45f, .1f); h[n++].len = (up ? .0085f : .0050f) * (.7f + .4f * sg_rnd(i, 5));
    }
    SgStyle st = *hair; st.np = 8; st.len = .008f; st.len_rnd = .1f; st.wave_r = 0; st.clump = 0; st.frizz = 0; st.rad = 42e-6f; st.tip = .15f; st.eu = 7; if (n) sg_hairlets(g, h, n, &st); free(h); free(cum); free(d); free(q); return n;
}
