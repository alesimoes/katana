/* ---------- studio/gpu/char.c: um personagem de fora (GLB) pronto para receber cabelo (docs/studio/hair.md) ----------
 * O cabelo em malha do arquivo nunca e desenhado: sai da cena, e as sobrancelhas e os cilios viram curvas nascidas onde estavam.
 * Sem arquivo, uma forma neutra (elipsoide e capsula, sem rosto) serve aos testes do repositorio. */
typedef struct { VwV3 c, ax; float r, iris; } SgEye;      /* centro, para onde olha, raio, meio angulo da iris */
typedef struct {
    VwScene s; VwGeo g; int on;             /* on: veio de um GLB */
    SgSurf all, scalp; int *tri;            /* all: tudo o que se desenha; tri[t]: triangulo de g; scalp: so a pele da cabeca */
    SgHead head; float *root;               /* root: por vertice de all, quanto ha de cabelo nascendo ali */
    SgSurf brow, lash, beard; float *bden;  /* bden: por vertice da guia da barba, densidade e 1 fora do bigode */
    int *cls;                               /* cls: classe de material por instancia (mat.c) */
    VwV3 skin;                              /* cor media da testa: a do couro cabeludo, onde o arquivo costuma ter cabelo pintado */
    SgEye eye[2]; float (*fx)[2];           /* fx, por vertice de all: quanto o olho esta aberto ao ambiente; umidade */
} SgChar;
/* camada transparente (cornea por cima da iris): este desenho nao tem transparencia, entao o triangulo sai */
static int sg_clear(const VwScene *s, const VwGeo *g, int t) {
    const VwTri *r = &g->tri[t]; const VwInst *in = &g->inst[r->inst]; const VwPrim *p = &s->prim[in->prim]; const VwMat *m = &s->mat[p->mat]; float a = m->base[3], uv[6], c[4]; if (m->mode == VW_OPAQUE) return 0;
    if (m->sb.tex >= 0 && p->uv[m->sb.uv]) { const float *U = p->uv[m->sb.uv]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = (U[(r->v[0] - in->v0) * 2 + k] + U[(r->v[1] - in->v0) * 2 + k] + U[(r->v[2] - in->v0) * 2 + k]) / 3; vw_tex(s, &m->sb, uv, 1, c); a *= c[3]; }
    return a < (m->mode == VW_MASK ? m->cutoff : .5f);
}
static void sg_surf_add(SgSurf *d, const VwGeo *g, int inst, int nv, int **tri) {      /* junta um pedaco da cena; os vertices vem inteiros */
    const uint32_t v0 = g->inst[inst].v0, b = (uint32_t)d->nv; int nt = 0; for (int t = 0; t < g->nt; t++) nt += g->tri[t].inst == inst;
    d->p = realloc(d->p, (size_t)(d->nv + nv) * sizeof(VwV3)); d->n = realloc(d->n, (size_t)(d->nv + nv) * sizeof(VwV3)); d->ix = realloc(d->ix, (size_t)(d->nt + nt) * 12 + 12); if (tri) *tri = realloc(*tri, (size_t)(d->nt + nt) * sizeof(int) + 4); if (!d->p || !d->n || !d->ix || (tri && !*tri)) abort();
    memcpy(d->p + b, g->p + v0, (size_t)nv * sizeof(VwV3)); memcpy(d->n + b, g->n + v0, (size_t)nv * sizeof(VwV3)); d->nv += nv;
    for (int t = 0; t < g->nt; t++) if (g->tri[t].inst == inst) { for (int k = 0; k < 3; k++) d->ix[(size_t)d->nt * 3 + k] = b + g->tri[t].v[k] - v0; if (tri) (*tri)[d->nt] = t; d->nt++; }
}
static void sg_nets(const float *f, const int n[3], VwV3 o, float h, SgSurf *s);
static void sg_char_free(SgChar *c) { sg_surf_free(&c->all); sg_surf_free(&c->scalp); sg_surf_free(&c->brow); sg_surf_free(&c->lash); sg_surf_free(&c->beard); free(c->bden); free(c->tri); free(c->root); free(c->cls); free(c->fx); if (c->on) { vw_geo_free(&c->g); vw_free(&c->s); } memset(c, 0, sizeof *c); }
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
static float sg_near(const SgSurf *m, VwV3 p, VwV3 *q, VwV3 *n);
/* esfera do olho por minimos quadrados, sombra das palpebras sobre ele e onde a pele fica molhada */
static void sg_char_fx(SgChar *c) {
    c->fx = xalloc((size_t)c->all.nv + 1, sizeof *c->fx); for (int i = 0; i < c->all.nv; i++) c->fx[i][0] = 1; c->skin = vw_v3(.42f, .30f, .24f); if (!c->on) return;
    uint8_t *is = xalloc((size_t)c->all.nv + 1, 1); for (int t = 0; t < c->all.nt; t++) { const int k = c->cls[c->g.tri[c->tri[t]].inst]; for (int e = 0; e < 3; e++) is[c->all.ix[t * 3L + e]] = (uint8_t)(k == SG_C_EYE ? 1 : k == SG_C_SKIN ? 2 : 0); }
    VwV3 sum = vw_v3(0, 0, 0); int ns = 0;
    for (int t = 0; t < c->all.nt; t++) {
        const VwTri *tr = &c->g.tri[c->tri[t]]; const VwV3 p = c->all.p[c->all.ix[t * 3L]]; const float ly = (p.y - c->head.c.y) / c->head.r.y; if (c->cls[tr->inst] != SG_C_SKIN || fabsf(p.x - c->head.c.x) > .4f * c->head.r.x || ly < .25f || ly > .48f || p.z < c->head.c.z + .5f * c->head.r.z) continue;
        const VwInst *in = &c->g.inst[tr->inst]; const VwPrim *pr = &c->s.prim[in->prim]; const VwMat *m = &c->s.mat[pr->mat]; float q[4] = {1, 1, 1, 1}, uv[6]; if (m->sb.tex >= 0 && pr->uv[m->sb.uv]) { for (int k = 0; k < 6; k++) uv[k] = pr->uv[m->sb.uv][(tr->v[0] - in->v0) * 2 + (uint32_t)(k & 1)]; vw_tex(&c->s, &m->sb, uv, 1, q); }
        sum = vw3_add(sum, vw_v3(q[0] * m->base[0], q[1] * m->base[1], q[2] * m->base[2])); ns++;
    }
    if (ns) c->skin = vw3_mul(sum, 1.f / (float)ns);
    for (int s = 0; s < 2; s++) {
        double M[4][5] = {{0}}; int n = 0; VwV3 q0 = c->head.c; for (int i = 0; i < c->all.nv; i++) if (is[i] == 1 && (c->all.p[i].x > c->head.c.x) == s) { const VwV3 p = vw3_sub(c->all.p[i], q0); const double v[4] = {2.0 * p.x, 2.0 * p.y, 2.0 * p.z, 1}, r = vw3_dot(p, p); for (int a = 0; a < 4; a++) { for (int b = 0; b < 4; b++) M[a][b] += v[a] * v[b]; M[a][4] += v[a] * r; } n++; }
        if (n < 12) continue;
        for (int a = 0; a < 4; a++) { int k = a; for (int b = a; b < 4; b++) if (fabs(M[b][a]) > fabs(M[k][a])) k = b; for (int b = 0; b < 5; b++) { const double t = M[a][b]; M[a][b] = M[k][b]; M[k][b] = t; } if (fabs(M[a][a]) < 1e-18) break; for (int b = 0; b < 4; b++) if (b != a) { const double t = M[b][a] / M[a][a]; for (int e = a; e < 5; e++) M[b][e] -= t * M[a][e]; } }
        double x[4]; for (int a = 0; a < 4; a++) x[a] = M[a][4] / M[a][a]; const double r2 = x[3] + x[0] * x[0] + x[1] * x[1] + x[2] * x[2]; if (!(r2 > 25e-6 && r2 < 4e-4)) continue;
        c->eye[s] = (SgEye){vw3_add(q0, vw_v3((float)x[0], (float)x[1], (float)x[2])), vw_v3(0, 0, 1), (float)sqrt(r2), .445f}; fprintf(stderr, "eye %.4f %.4f %.4f radius %.4f\n", c->eye[s].c.x, c->eye[s].c.y, c->eye[s].c.z, c->eye[s].r);
    }
    for (int i = 0; i < c->all.nv; i++) {
        const VwV3 p = c->all.p[i]; const SgEye *e = &c->eye[p.x > c->head.c.x]; if (e->r <= 0 || !is[i]) continue; const VwV3 d = vw3_sub(p, e->c); const float l = vw3_len(d); if (l > e->r * 1.8f || d.z < 0) continue;
        if (is[i] == 1) { VwV3 q = p, nn; const float s = sg_near(&c->scalp, p, &q, &nn), up = sg_smooth(-.001f, .002f, q.y - p.y); c->fx[i][0] = .30f + .70f * sg_smooth(0, .0030f + .0030f * up, s); c->fx[i][1] = (1 - up) * sg_smooth(.0016f, .0004f, s); }
        else c->fx[i][1] = sg_smooth(e->r + .0032f, e->r + .0012f, l);
    }
    free(is);
}
static int sg_char_load(SgChar *c, const char *glb) {
    memset(c, 0, sizeof *c); if (!glb) { sg_neutral(c); goto root; }
    vw_tab(); if (!vw_load(&c->s, glb)) { fprintf(stderr, "error: %s\n", c->s.err); vw_free(&c->s); return 0; }
    c->on = 1; if (!vw_pose(&c->s, -1, 0, &c->g)) { fprintf(stderr, "error: nothing to draw in %s\n", glb); return 0; }
    c->cls = xalloc((size_t)c->g.ninst + 1, sizeof(int)); int hj = -1; for (int i = 0; i < c->s.nnode; i++) if (c->s.node[i].is_joint && !strcasecmp(c->s.node[i].name, "head")) hj = i;
    for (int i = 0; i < c->s.nnode && hj < 0; i++) if (c->s.node[i].is_joint && strstr(c->s.node[i].name, "ead")) hj = i;
    VwV3 lo = vw_v3(1e9f, 1e9f, 1e9f), hi = vw_v3(-1e9f, -1e9f, -1e9f); long nh = 0;
    for (int i = 0; i < c->g.ninst; i++) {
        const VwInst *in = &c->g.inst[i]; const VwPrim *p = &c->s.prim[in->prim]; const VwNode *nd = &c->s.node[in->node]; char nm[200]; snprintf(nm, sizeof nm, "%s %s %s", nd->name, c->s.mesh[nd->mesh].name, c->s.mat[p->mat].name);
        if (!strcmp(nd->name, "beard")) { c->cls[i] = SG_C_BROW; if (!c->beard.nt && p->uv[0]) { sg_surf_add(&c->beard, &c->g, i, p->nv, NULL); c->bden = xalloc((size_t)p->nv + 1, 8); memcpy(c->bden, p->uv[0], (size_t)p->nv * 8); } continue; }
        const int k0 = c->cls[i] = sg_class_of(nm); if (k0 == SG_C_BROW) { if (strstr(nm, "eyebrow")) sg_surf_add(&c->brow, &c->g, i, p->nv, NULL); continue; }
        if (k0 == SG_C_LASH) { sg_surf_add(&c->lash, &c->g, i, p->nv, NULL); continue; }
        if (k0 == SG_C_HAIR) continue;
        { const int t0 = c->all.nt; sg_surf_add(&c->all, &c->g, i, p->nv, &c->tri); int k = t0; for (int t = t0; t < c->all.nt; t++) if (!sg_clear(&c->s, &c->g, c->tri[t])) { memmove(c->all.ix + k * 3L, c->all.ix + t * 3L, 12); c->tri[k++] = c->tri[t]; } c->all.nt = k; }
        if (k0 != SG_C_SKIN) continue;
        if (strncmp(c->s.mat[p->mat].name, "suit", 4)) sg_surf_add(&c->scalp, &c->g, i, p->nv, NULL); if (hj < 0 || nd->skin < 0 || !p->jnt) continue;
        const VwSkin *sk = &c->s.skin[nd->skin];
        for (int v = 0; v < p->nv; v++) for (int k = 0; k < 4; k++) if (p->wgt[v * 4L + k] > .6f && p->jnt[v * 4L + k] < sk->n && sk->joint[p->jnt[v * 4L + k]] == hj) { const VwV3 q = c->g.p[in->v0 + (uint32_t)v]; lo = vw3_min(lo, q); hi = vw3_max(hi, q); nh++; }
    }
    if (nh < 100) { fprintf(stderr, "error: no head was found in %s (a joint named Head with skin on it)\n", glb); sg_char_free(c); return 0; }
    { const float H = hi.y - lo.y; c->head.r = vw_v3(.36f * H, .455f * H, .435f * H); c->head.c = vw_v3((lo.x + hi.x) * .5f, hi.y - .455f * H, lo.z + .435f * H); fprintf(stderr, "head %.3f %.3f %.3f to %.3f %.3f %.3f\n", lo.x, lo.y, lo.z, hi.x, hi.y, hi.z); }
root:
    c->root = xalloc((size_t)c->all.nv + 1, sizeof(float)); int m = 0;
    for (int t = 0; t < c->all.nt; t++) { const int skin = !c->on || (c->cls[c->g.tri[c->tri[t]].inst] == SG_C_SKIN && strncmp(c->s.mat[c->s.prim[c->g.inst[c->g.tri[c->tri[t]].inst].prim].mat].name, "suit", 4)); if (skin) for (int k = 0; k < 3; k++) { const uint32_t v = c->all.ix[t * 3L + k]; c->root[v] = sg_scalp(&c->head, c->all.p[v]); m++; } }
    sg_char_fx(c); return m > 0;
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
    const int want = 1500; SgHairlet *h = xalloc((size_t)want, sizeof *h); int n = 0; VwV3 lo = b->p[0], hi = lo; for (int i = 0; i < b->nv; i++) { lo = vw3_min(lo, b->p[i]); hi = vw3_max(hi, b->p[i]); } const float W = fmaxf(hi.x - c->head.c.x, 1e-3f);
    for (uint32_t i = 0; n < want && i < 40000u; i++) {
        const double r = tot * sg_rnd(i, 1); int t = 0; while (cum[t] < r && t < b->nt - 1) t++; const uint32_t *x = b->ix + t * 3L; float u = sg_rnd(i, 2), v = sg_rnd(i, 3); if (u + v > 1) { u = 1 - u; v = 1 - v; }
        if (pr && pr->uv[0]) { const VwSlot *sl = &s->mat[pr->mat].sb; if (sl->tex >= 0) { float uv[6]; for (int k = 0; k < 2; k++) uv[k] = uv[k + 2] = uv[k + 4] = pr->uv[0][x[0] * 2 + k] * (1 - u - v) + pr->uv[0][x[1] * 2 + k] * u + pr->uv[0][x[2] * 2 + k] * v; float col[4]; vw_tex(s, sl, uv, 0, col); if (sg_rnd(i, 4) > sg_smooth(.03f, .35f, col[3])) continue; } }
        VwV3 p = vw3_add(vw3_mul(b->p[x[0]], 1 - u - v), vw3_add(vw3_mul(b->p[x[1]], u), vw3_mul(b->p[x[2]], v))), q, nn; p.y += (sg_rnd(i, 8) - .5f) * .0034f; if (sg_near(&c->scalp, p, &q, &nn) > .012f) continue;
        const float side = q.x > c->head.c.x ? 1.f : -1.f, k = vw_clampf(fabsf(q.x - c->head.c.x) / W, 0, 1), up = .95f - 1.15f * k; VwV3 d = vw_v3(side * (.25f + k), up * (1 - .5f * sg_rnd(i, 5)) + (sg_rnd(i, 6) - .5f) * .35f, 0); d = vw3_norm(vw3_sub(d, vw3_mul(nn, vw3_dot(d, nn))));
        h[n].p = vw3_add(q, vw3_mul(nn, .0001f)); h[n].d = vw3_add(d, vw3_mul(nn, .28f)); h[n].bend = vw3_add(vw3_mul(nn, -.30f), vw_v3(side * .25f, -.25f * k, 0)); h[n++].len = (.0085f - .0015f * k) * (.7f + .5f * sg_rnd(i, 7));
    }
    SgStyle st = *hair; st.np = 8; st.len = .009f; st.len_rnd = .1f; st.wave_r = 0; st.clump = 0; st.frizz = .02f; st.rad = 42e-6f; st.tip = .22f; if (st.ph < 0) { st.eu *= 1.5f; st.ph *= 1.5f; } else { st.eu = st.eu < .2f ? st.eu * 1.6f : fmaxf(st.eu * 1.2f, fminf(st.eu * 2 + .5f, 2.2f)); st.ph *= .5f; } st.bm = .40f; if (n) sg_hairlets(g, h, n, &st); free(h); free(cum); return n;
}
/* barba: a guia e a pele do rosto com a densidade por vertice (body/human_make.c) */
static const struct { const char *name; float len, rnd; int n, chin, cheek, lip; } SG_BEARD[] = {{"stubble", .0034f, .5f, 26000, 1, 1, 1}, {"short", .008f, .45f, 24000, 1, 1, 1}, {"full", .040f, .35f, 46000, 1, 1, 1}, {"goatee", .015f, .4f, 16000, 1, 0, 1}, {"mustache", .014f, .35f, 12000, 0, 0, 1}, {"long", .24f, .25f, 46000, 1, 1, 1}};
static int sg_beard_of(const char *n) { for (int i = 0; i < 6; i++) if (!strcmp(SG_BEARD[i].name, n)) return i; return -1; }
static int sg_beard(SgGroom *g, const SgChar *c, const SgStyle *hair, int kind) {
    const SgSurf *b = &c->beard; if (!b->nt || kind < 0) return 0; const float L = SG_BEARD[kind].len; const int want = SG_BEARD[kind].n, full = kind == 2 || kind == 5;
    double tot = 0, *cum = xalloc((size_t)b->nt, sizeof *cum); for (int t = 0; t < b->nt; t++) { const uint32_t *x = b->ix + t * 3L; tot += vw3_len(vw3_cross(vw3_sub(b->p[x[1]], b->p[x[0]]), vw3_sub(b->p[x[2]], b->p[x[0]]))); cum[t] = tot; } SgHairlet *h = xalloc((size_t)want, sizeof *h); int n = 0;
    for (uint32_t i = 0; n < want && i < (uint32_t)want * 12u; i++) {
        const double r = tot * fmod((double)i * 0.6180339887498949, 1.0); int lo = 0, hi = b->nt - 1; while (lo < hi) { const int q = (lo + hi) / 2; if (cum[q] > r) hi = q; else lo = q + 1; } const uint32_t *x = b->ix + lo * 3L; float u = sg_rnd(i, 52), v = sg_rnd(i, 53); if (u + v > 1) { u = 1 - u; v = 1 - v; } const float w = 1 - u - v;
        const float den = c->bden[x[0] * 2] * w + c->bden[x[1] * 2] * u + c->bden[x[2] * 2] * v, lip = 1 - (c->bden[x[0] * 2 + 1] * w + c->bden[x[1] * 2 + 1] * u + c->bden[x[2] * 2 + 1] * v); VwV3 p = vw3_add(vw3_mul(b->p[x[0]], w), vw3_add(vw3_mul(b->p[x[1]], u), vw3_mul(b->p[x[2]], v)));
        const VwV3 nn = vw3_norm(vw3_add(vw3_mul(b->n[x[0]], w), vw3_add(vw3_mul(b->n[x[1]], u), vw3_mul(b->n[x[2]], v)))); const float ax = (p.x - c->head.c.x) / c->head.r.x, side = ax > 0 ? 1.f : -1.f, k = fabsf(ax), mus = lip > .5f; float keep = den * den; if (mus ? !SG_BEARD[kind].lip : !SG_BEARD[kind].chin) keep = 0; if (!mus && !SG_BEARD[kind].cheek) keep *= sg_smooth(.46f, .36f, k); if (sg_rnd(i, 54) > keep) continue;
        const float ly = (p.y - c->head.c.y) / c->head.r.y, chin = sg_smooth(.75f, .15f, k) * sg_smooth(-.45f, -.85f, ly); VwV3 d = mus ? vw_v3(side * (.25f + 1.4f * k), -.75f, .05f) : vw_v3(ax * .25f, -1.f, .25f * chin); d = vw3_add(d, vw_v3((sg_rnd(i, 55) - .5f) * .26f, (sg_rnd(i, 56) - .5f) * .18f, (sg_rnd(i, 57) - .5f) * .18f)); { const float q = sinf(p.x * 900 + 2.1f * sinf(p.y * 610)) * .16f; d.x += q; }      /* vizinhos vao juntos: tufos, e nao fios cada um para um lado */ d = vw3_norm(vw3_sub(d, vw3_mul(nn, vw3_dot(d, nn))));
        const float len = L * (1 + SG_BEARD[kind].rnd * (sg_rnd(i, 58) - .5f)) * (.45f + .55f * sg_smooth(.2f, .9f, den)) * (full ? mus ? .42f : .30f + .70f * chin : 1.f); h[n].p = p; h[n].d = vw3_add(d, vw3_mul(nn, kind ? .30f : .55f)); h[n].bend = mus ? vw_v3(side * .25f, -.55f, -.10f) : vw3_add(vw_v3(0, full ? -1.5f : -.5f, 0), vw3_mul(nn, -.25f)); h[n++].len = len;
    }
    SgStyle st = *hair; st.np = kind ? full ? 24 : 12 : 5; st.len = L; st.len_rnd = .15f; st.wave_r = full ? .0016f : kind ? .0006f : 0; st.wave_l = full ? .016f : .009f; st.flat = 1; st.clump = 0; st.frizz = kind ? .05f : .02f; st.rad = kind ? 50e-6f : 46e-6f; st.tip = kind ? .4f : .8f; if (st.ph > 0 && st.ph < 1 && st.eu < 2) { st.eu = st.eu * 1.15f + .04f; st.ph += .3f * (1 - st.ph); }      /* a barba clara e mais escura e mais ruiva que o cabelo: da cor do cabelo ela some na pele */ if (n) sg_hairlets(g, h, n, &st); free(h); free(cum); return n;
}
/* quanto da pele a barba g cobre, por vertice de c->all, contado nas raizes dos fios: serve tambem a pessoa pronta, que nao tem mais a malha de guia */
static float *sg_beard_cover(const SgChar *c, const SgGroom *g) {
    const float R = .0032f; const int nv = c->all.nv; float *w = xalloc((size_t)nv + 1, sizeof *w); uint8_t *skin = xalloc((size_t)nv + 1, 1); if (g->ns < 100) { free(skin); return w; }
    VwV3 lo = sg_v3(g->s[0].root), hi = lo; for (int i = 0; i < g->ns; i++) { const VwV3 p = sg_v3(g->s[i].root); lo = vw3_min(lo, p); hi = vw3_max(hi, p); } const VwV3 m = vw_v3(R, R, R); lo = vw3_sub(lo, m); hi = vw3_add(hi, m);
    const int nx = (int)((hi.x - lo.x) / R) + 1, ny = (int)((hi.y - lo.y) / R) + 1, nz = (int)((hi.z - lo.z) / R) + 1; int *head = xalloc((size_t)nx * ny * nz, sizeof *head), *next = xalloc((size_t)g->ns, sizeof *next); memset(head, 255, (size_t)nx * ny * nz * sizeof *head);
    for (int i = 0; i < g->ns; i++) { const VwV3 p = vw3_sub(sg_v3(g->s[i].root), lo); int *h = head + ((size_t)(p.z / R) * ny + (size_t)(p.y / R)) * nx + (size_t)(p.x / R); next[i] = *h; *h = i; }
    for (int t = 0; t < c->all.nt; t++) if (c->cls[c->g.tri[c->tri[t]].inst] == SG_C_SKIN) for (int e = 0; e < 3; e++) skin[c->all.ix[t * 3L + e]] = 1;
    float *s = xalloc((size_t)nv + 1, sizeof *s); int n = 0; for (int v = 0; v < nv; v++) if (skin[v]) {
        const VwV3 p = c->all.p[v]; if (p.x < lo.x || p.y < lo.y || p.z < lo.z || p.x > hi.x || p.y > hi.y || p.z > hi.z) continue; const int x = (int)((p.x - lo.x) / R), y = (int)((p.y - lo.y) / R), z = (int)((p.z - lo.z) / R); float k = 0;
        for (int c2 = z - 1; c2 <= z + 1; c2++) for (int b = y - 1; b <= y + 1; b++) for (int a = x - 1; a <= x + 1; a++) if (a >= 0 && b >= 0 && c2 >= 0 && a < nx && b < ny && c2 < nz) for (int i = head[((size_t)c2 * ny + b) * nx + a]; i >= 0; i = next[i]) { const float d = vw3_len(vw3_sub(sg_v3(g->s[i].root), p)) / R; if (d < 1) k += 1 - d * d; }
        w[v] = k; if (k > 0) s[n++] = k; }
    float mid = 0; if (n) { double a = 0; for (int i = 0; i < n; i++) a += s[i]; const float av = (float)(a / n); double b = 0; int q = 0; for (int i = 0; i < n; i++) if (s[i] > av) { b += s[i]; q++; } mid = q ? (float)(b / q) : av; }      /* a densidade do meio da barba vale 1 */
    for (int v = 0; v < nv; v++) w[v] = mid > 0 ? vw_clampf(w[v] / mid, 0, 1) : 0; free(s); free(skin); free(head); free(next); return w;
}
static int sg_is_beard(const SgStyle *st) { return fabsf(st->len - .009f) > 1e-5f && fabsf(st->len - .010f) > 1e-5f; }      /* os outros penteados do rosto: sobrancelha e cilios */
/* os cilios sao um pouco mais escuros que o cabelo, e nao pretos em todo mundo: no loiro e no grisalho sao castanhos */
static SgStyle sg_lash_tint(const SgStyle *lash, const SgStyle *hair) { SgStyle s = *lash; s.eu = vw_clampf(1.5f * hair->eu + 1.3f, 1.5f, 8); s.ph = hair->ph > 0 ? fminf(.5f * hair->ph, .5f) : .15f; return s; }
#define SG_LID 20
static int sg_lashes(SgGroom *g, const SgChar *c, const SgStyle *hair) {      /* a tira do arquivo diz onde estao as palpebras; delas sai uma linha de raizes por palpebra, e os fios nascem por igual ao longo dela */
    const SgSurf *b = &c->lash; if (!b->nt) return 0; float *d = xalloc((size_t)b->nv, 4); VwV3 *q = xalloc((size_t)b->nv, sizeof *q), nn; for (int i = 0; i < b->nv; i++) { q[i] = b->p[i]; d[i] = sg_near(&c->scalp, b->p[i], &q[i], &nn); }
    SgHairlet *h = xalloc(1000, sizeof *h); int n = 0;
    for (int s = 0; s < 2; s++) {
        float x0 = 1e9f, x1 = -1e9f; for (int i = 0; i < b->nv; i++) if ((b->p[i].x > c->head.c.x) == s && d[i] < .0015f) { x0 = fminf(x0, b->p[i].x); x1 = fmaxf(x1, b->p[i].x); } if (x1 - x0 < .01f) continue;
        VwV3 L[2][SG_LID]; int on[2][SG_LID] = {{0}}; for (int k = 0; k < SG_LID; k++) {
            const float xa = x0 + (x1 - x0) * ((float)k - .25f) / SG_LID, xb = x0 + (x1 - x0) * ((float)k + 1.25f) / SG_LID; float ya = 1e9f, yb = -1e9f; for (int i = 0; i < b->nv; i++) if (d[i] < .0015f && b->p[i].x >= xa && b->p[i].x <= xb && (b->p[i].x > c->head.c.x) == s) { ya = fminf(ya, b->p[i].y); yb = fmaxf(yb, b->p[i].y); }
            for (int u = 0; u < 2; u++) { float best = 1e9f; for (int i = 0; i < b->nv; i++) if (b->p[i].x >= xa && b->p[i].x <= xb && (b->p[i].x > c->head.c.x) == s && d[i] < .0015f && (yb - ya < .002f || (b->p[i].y > (ya + yb) * .5f) == u) && d[i] < best) { best = d[i]; L[u][k] = q[i]; on[u][k] = 1; } }
        }
        for (int u = 0; u < 2; u++) {
            VwV3 P[SG_LID]; int m = 0; for (int k = 0; k < SG_LID; k++) if (on[u][k] && (!m || L[u][k].x - P[m - 1].x > (x1 - x0) * .02f)) P[m++] = L[u][k]; if (m < 4) continue;
            for (int it = 0; it < 2; it++) { VwV3 o = P[0]; for (int k = 1; k + 1 < m; k++) { const VwV3 t = P[k]; P[k] = vw3_add(vw3_mul(t, .5f), vw3_mul(vw3_add(o, P[k + 1]), .25f)); o = t; } }
            const float mid = (x0 + x1) * .5f, hw = (x1 - x0) * .5f, out = s ? 1.f : -1.f; const int want = u ? 170 : 70;
            for (int i = 0; i < want && n < 1000; i++) {      /* do canto do nariz (0) ao de fora (1); perto do nariz nao ha cilio */
                const uint32_t id = (uint32_t)(i + u * 1000 + s * 5000); const float t0 = .16f + .80f * ((float)i + sg_rnd(id, 1)) / (float)want, t = (s ? t0 : 1 - t0) * (float)(m - 1); int k = (int)t; if (k > m - 2) k = m - 2; const VwV3 p = sg_mix(P[k], P[k + 1], t - (float)k); const float fan = (p.x - mid) / hw, sz = sg_smooth(.10f, .45f, t0);
                /* fios vizinhos se juntam aos poucos em pontas */
                const float tuft = (sg_rnd((uint32_t)(i / 4) + u * 77u + s * 991u, 2) - .5f) * .30f; h[n].p = p; h[n].d = vw_v3(fan * .75f + out * .12f + tuft + (sg_rnd(id, 3) - .5f) * .12f, (u ? .12f : -.45f) + (sg_rnd(id, 4) - .5f) * .14f, .85f); h[n].bend = vw_v3(fan * .15f, u ? 1.25f : .15f, .05f); h[n++].len = (u ? .0060f + .0040f * sz : .0032f + .0020f * sz) * (.70f + .40f * sg_rnd(id, 5));
            }
        }
    }
    SgStyle st = *hair; st.np = 12; st.len = .010f; st.len_rnd = .1f; st.wave_r = 0; st.clump = 0; st.frizz = 0; st.rad = 48e-6f; st.tip = .12f; st = sg_lash_tint(&st, hair); if (n) sg_hairlets(g, h, n, &st); free(h); free(d); free(q); return n;
}
