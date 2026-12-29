/* ---------- estudio, ver: pose num instante e a cena em vertices do mundo (docs/studio/view.md) ----------
 * Amostra a animacao, monta as matrizes dos nos, aplica formas e pele, e deixa tudo em vetores planos que o rasterizador le. */
typedef struct { int prim, node; uint32_t v0; } VwInst;
typedef struct { uint32_t v[3]; int inst; } VwTri;
typedef struct {
    int nv, nt, ninst; VwV3 *p, *n; float *tan; VwTri *tri; VwInst *inst; VwM4 *world;      /* tan: 4 por vertice; w = 0 quando nao ha tangente */
    VwV3 lo, hi; long noweight, badweight, badjoint; void *bvh;      /* arvore dos raios, feita na primeira vista que precisar */
} VwGeo;

static void vw_chan(const VwChan *c, float t, float *o) {
    const int n = c->n, m = c->comp; int a = 0, b = n - 1;
    if (t <= c->t[0]) b = 0; else if (t >= c->t[n - 1]) a = b; else { while (b - a > 1) { const int k = (a + b) / 2; if (c->t[k] <= t) a = k; else b = k; } }
    const float d = c->t[b] - c->t[a], u = a != b && d > 0 ? vw_clampf((t - c->t[a]) / d, 0, 1) : 0;
    if (c->mode == 2) {
        const float *va = c->v + (size_t)a * 3 * m, *vb = c->v + (size_t)b * 3 * m, u2 = u * u, u3 = u2 * u;
        for (int i = 0; i < m; i++) o[i] = (2 * u3 - 3 * u2 + 1) * va[m + i] + d * (u3 - 2 * u2 + u) * va[2 * m + i] + (3 * u2 - 2 * u3) * vb[m + i] + d * (u3 - u2) * vb[i];
    } else {
        const float *va = c->v + (size_t)a * m, *vb = c->v + (size_t)b * m;
        if (c->mode == 1 || a == b) memcpy(o, u >= 1 ? vb : va, (size_t)m * sizeof(float));
        else if (c->path == 1) { float qa[4], qb[4]; memcpy(qa, va, 16); memcpy(qb, vb, 16); vw_qnorm(qa); vw_qnorm(qb); vw_slerp(qa, qb, u, o); }
        else for (int i = 0; i < m; i++) o[i] = va[i] + (vb[i] - va[i]) * u;
    }
    if (c->path == 1) vw_qnorm(o);
}
static void vw_bvh_free(void *t);
static void vw_geo_free(VwGeo *g) { vw_bvh_free(g->bvh); free(g->p); free(g->n); free(g->tan); free(g->tri); free(g->inst); free(g->world); memset(g, 0, sizeof *g); }
/* anim < 0: a pose do arquivo. 0 = a cena nao tem triangulos ligados */
static int vw_pose(const VwScene *s, int anim, float t, VwGeo *g) {
    memset(g, 0, sizeof *g);
    VwNode *nd = xalloc((size_t)s->nnode + 1, sizeof *nd); memcpy(nd, s->node, (size_t)s->nnode * sizeof *nd);
    float **mw = xalloc((size_t)s->nnode + 1, sizeof *mw);      /* pesos das formas vindos da animacao */
    if (anim >= 0 && anim < s->nanim) for (int i = 0; i < s->anim[anim].n; i++) {
        const VwChan *c = &s->anim[anim].c[i]; VwNode *d = &nd[c->node];
        if (c->path == 3) { if (!mw[c->node]) mw[c->node] = xalloc((size_t)c->comp + 1, sizeof(float)); vw_chan(c, t, mw[c->node]); continue; }
        vw_chan(c, t, c->path == 0 ? d->t : c->path == 1 ? d->q : d->s); d->hasm = 0;
    }
    g->world = xalloc((size_t)s->nnode + 1, sizeof(VwM4));
    size_t nv = 0, nt = 0; int ni = 0;
    for (int a = 0; a < s->nord; a++) {
        const int i = s->order[a]; const VwM4 l = nd[i].hasm ? nd[i].m : vwm_trs(nd[i].t, nd[i].q, nd[i].s);
        g->world[i] = nd[i].parent >= 0 ? vwm_mul(&g->world[nd[i].parent], &l) : l;
        if (s->live[i] && nd[i].mesh >= 0) { const VwMesh *m = &s->mesh[nd[i].mesh]; for (int k = 0; k < m->np; k++) { nv += (size_t)s->prim[m->p0 + k].nv; nt += (size_t)s->prim[m->p0 + k].nt; ni++; } }
    }
    int ok = nt > 0 && nv < 30000000 && nt < 30000000;
    if (ok) {
        g->p = xalloc(nv, sizeof(VwV3)); g->n = xalloc(nv, sizeof(VwV3)); g->tan = xalloc(nv * 4, sizeof(float)); g->tri = xalloc(nt, sizeof(VwTri)); g->inst = xalloc((size_t)ni, sizeof(VwInst));
        g->lo = vw_v3(1e18f, 1e18f, 1e18f); g->hi = vw_v3(-1e18f, -1e18f, -1e18f);
        for (int a = 0; a < s->nord; a++) {
            const int i = s->order[a]; if (!s->live[i] || nd[i].mesh < 0) continue;
            const VwMesh *m = &s->mesh[nd[i].mesh]; const VwSkin *sk = nd[i].skin >= 0 ? &s->skin[nd[i].skin] : NULL; VwM4 *jm = NULL, *jc = NULL;
            if (sk) { jm = xalloc((size_t)sk->n + 1, sizeof(VwM4)); jc = xalloc((size_t)sk->n + 1, sizeof(VwM4)); for (int k = 0; k < sk->n; k++) { jm[k] = sk->joint[k] >= 0 ? vwm_mul(&g->world[sk->joint[k]], &sk->ibm[k]) : vwm_id(); jc[k] = vwm_cof(&jm[k]); } }
            const VwM4 W = g->world[i], C = vwm_cof(&W); const int flip = vwm_det3(&W) < 0;
            for (int q = 0; q < m->np; q++) {
                const VwPrim *p = &s->prim[m->p0 + q]; const uint32_t v0 = (uint32_t)g->nv; const int skin = jm && p->jnt;
                const float *w = mw[i] ? mw[i] : nd[i].w;
                VwInst *in = &g->inst[g->ninst]; in->prim = m->p0 + q; in->node = i; in->v0 = v0;
                for (int v = 0; v < p->nv; v++) {
                    VwV3 P = vw_v3(p->pos[v * 3L], p->pos[v * 3L + 1], p->pos[v * 3L + 2]), N = vw_v3(p->nrm[v * 3L], p->nrm[v * 3L + 1], p->nrm[v * 3L + 2]);
                    for (int k = 0; k < p->nmorph && k < nd[i].nw; k++) if (w[k] != 0) {
                        if (p->mpos[k]) P = vw3_add(P, vw3_mul(vw_v3(p->mpos[k][v * 3L], p->mpos[k][v * 3L + 1], p->mpos[k][v * 3L + 2]), w[k]));
                        if (p->mnrm[k]) N = vw3_add(N, vw3_mul(vw_v3(p->mnrm[k][v * 3L], p->mnrm[k][v * 3L + 1], p->mnrm[k][v * 3L + 2]), w[k]));
                    }
                    VwM4 A, B; const VwM4 *ma = &W, *mb = &C;
                    if (skin) {
                        float sum = 0; memset(&A, 0, sizeof A); memset(&B, 0, sizeof B);
                        for (int k = 0; k < 4; k++) {
                            const float ww = p->wgt[v * 4L + k]; const int j = p->jnt[v * 4L + k]; if (ww <= 0) continue;
                            if (j >= sk->n) { g->badjoint++; continue; }
                            for (int e = 0; e < 16; e++) { A.m[e] += jm[j].m[e] * ww; B.m[e] += jc[j].m[e] * ww; }
                            sum += ww;
                        }
                        if (sum > 1e-6f) { if (sum < 0.98f || sum > 1.02f) g->badweight++; for (int e = 0; e < 16; e++) { A.m[e] /= sum; B.m[e] /= sum; } ma = &A; mb = &B; } else g->noweight++;
                    }
                    const size_t o = v0 + (size_t)v; g->p[o] = vwm_pt(ma, P); g->n[o] = vw3_norm(vwm_dir(mb, N));
                    if (p->tan) { const VwV3 T = vw3_norm(vwm_dir(ma, vw_v3(p->tan[v * 4L], p->tan[v * 4L + 1], p->tan[v * 4L + 2]))); float *d = g->tan + o * 4; d[0] = T.x; d[1] = T.y; d[2] = T.z; d[3] = p->tan[v * 4L + 3] < 0 ? -1.f : 1.f; }
                }
                for (int k = 0; k < p->nt; k++) {
                    VwTri *r = &g->tri[g->nt++]; const uint32_t *x = p->idx + (size_t)k * 3; const int f = flip && !skin; r->v[0] = v0 + x[0]; r->v[1] = v0 + x[f ? 2 : 1]; r->v[2] = v0 + x[f ? 1 : 2]; r->inst = g->ninst;
                    for (int e = 0; e < 3; e++) { g->lo = vw3_min(g->lo, g->p[r->v[e]]); g->hi = vw3_max(g->hi, g->p[r->v[e]]); }      /* so vertices usados contam no tamanho */
                }
                g->nv += p->nv; g->ninst++;
            }
            free(jm); free(jc);
        }
        const VwV3 d = vw3_sub(g->hi, g->lo); if (d.x > 1e9f || d.y > 1e9f || d.z > 1e9f) ok = 0;
    }
    for (int i = 0; i < s->nnode; i++) free(mw[i]);
    free(mw); free(nd); if (!ok) vw_geo_free(g);
    return ok;
}
