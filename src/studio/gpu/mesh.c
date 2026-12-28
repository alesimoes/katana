/* ---------- studio/gpu/mesh.c: malha em clusters de ate 128 triangulos e niveis de detalhe continuos ----------
 * Clusters vizinhos formam grupos; cada grupo e fundido, simplificado pela metade com a borda presa e repartido de novo, ate a raiz. O erro
 * so cresce subindo, entao cada cluster decide sozinho se aparece: o proprio erro cabe em tau pixels e o do grupo que o substitui nao cabe.
 * Vizinhos decidem pelo mesmo numero (o do grupo), por isso nao abre fresta. Todos os niveis usam os vertices originais. */
#define SG_CT 128
typedef struct { float p[3]; uint32_t n; float uv[2]; uint32_t fx, pad; } SgVert;                /* n: octaedro em 16+16; fx: abertura, umidade, raiz, em 8 bits */
typedef struct { float sph[4], cone[4], self[4], par[4]; float eself, epar; uint32_t first, count, mat, level, pad[2]; } SgClus;      /* cone.w: seno do limite, > 1 nunca descarta */
typedef struct { float base[4]; float rough, metal, nscale, occ; int32_t tb, tn, tr, to; uint32_t cls, flags; float cutoff, pad; } SgMatG;      /* flags: 1 duas faces, 2 recorte por alfa */
typedef struct { SgVert *v; int nv; uint32_t *ix; size_t ni, ci; SgClus *c; int nc, cc; SgMatG *m; int nm; int levels, leaf; } SgMesh;
static void sg_mesh_free(SgMesh *m) { free(m->v); free(m->ix); free(m->c); free(m->m); memset(m, 0, sizeof *m); }
static uint32_t sg_oct(VwV3 n) { const float s = 1 / fmaxf(fabsf(n.x) + fabsf(n.y) + fabsf(n.z), 1e-20f); float x = n.x * s, y = n.y * s; if (n.z < 0) { const float a = (1 - fabsf(y)) * (x >= 0 ? 1 : -1), b = (1 - fabsf(x)) * (y >= 0 ? 1 : -1); x = a; y = b; } return (uint32_t)(int)lrintf((x * .5f + .5f) * 65535) | (uint32_t)(int)lrintf((y * .5f + .5f) * 65535) << 16; }
static uint32_t sg_ph(const void *p, size_t n) { uint32_t h = 2166136261u; const uint8_t *b = p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u; return sg_hash(h); }
typedef struct { int *t; uint32_t mask; } SgHash;
static void sg_hash_make(SgHash *h, int n) { uint32_t c = 16; while (c < (uint32_t)n * 2) c *= 2; h->t = xalloc(c, sizeof(int)); h->mask = c - 1; for (uint32_t i = 0; i < c; i++) h->t[i] = -1; }

static void sg_clus_bound(const SgMesh *m, SgClus *c, int dbl) {
    VwV3 lo = vw_v3(1e9f, 1e9f, 1e9f), hi = vw3_mul(lo, -1), ax = vw_v3(0, 0, 0); for (uint32_t i = 0; i < c->count * 3; i++) { const float *p = m->v[m->ix[c->first + i]].p; const VwV3 q = vw_v3(p[0], p[1], p[2]); lo = vw3_min(lo, q); hi = vw3_max(hi, q); } const VwV3 o = vw3_mul(vw3_add(lo, hi), .5f); float r = 0;
    VwV3 n[SG_CT]; for (uint32_t t = 0; t < c->count; t++) { VwV3 q[3]; for (int k = 0; k < 3; k++) { const float *p = m->v[m->ix[c->first + t * 3 + (uint32_t)k]].p; q[k] = vw_v3(p[0], p[1], p[2]); r = fmaxf(r, vw3_len(vw3_sub(q[k], o))); } n[t] = vw3_norm(vw3_cross(vw3_sub(q[1], q[0]), vw3_sub(q[2], q[0]))); ax = vw3_add(ax, n[t]); }
    ax = vw3_norm(ax); float mn = 1; for (uint32_t t = 0; t < c->count; t++) mn = fminf(mn, vw3_dot(ax, n[t])); c->sph[0] = o.x; c->sph[1] = o.y; c->sph[2] = o.z; c->sph[3] = r; c->cone[0] = ax.x; c->cone[1] = ax.y; c->cone[2] = ax.z; c->cone[3] = dbl || mn < .1f ? 2 : sqrtf(1 - mn * mn);
}
/* reparte triangulos (cantos = vertices originais; w = posicao unica por vertice) em clusters do mesmo material, crescendo pelo vizinho mais perto */
static int sg_split(SgMesh *m, const uint32_t *tri, const int *mat, int nt, const int *w, int level) {
    const int c0 = m->nc; int *adj = xalloc((size_t)nt * 3, sizeof(int)); SgHash h; sg_hash_make(&h, nt * 3); for (int i = 0; i < nt * 3; i++) adj[i] = -1;
    for (int e = 0; e < nt * 3; e++) { const int a = w[tri[e]], b = w[tri[e / 3 * 3 + (e + 1) % 3]], lo = a < b ? a : b, hi = a < b ? b : a; uint32_t k = sg_hash((uint32_t)lo * 73856093u ^ (uint32_t)hi) & h.mask; for (;; k = (k + 1) & h.mask) { const int o = h.t[k]; if (o < 0) { h.t[k] = e; break; } const int c = w[tri[o]], d = w[tri[o / 3 * 3 + (o + 1) % 3]]; if ((c == a && d == b) || (c == b && d == a)) { if (adj[o] < 0) { adj[o] = e / 3; adj[e] = o / 3; } break; } } } free(h.t);
    /* ordem de sementes por posicao: os que sobram ficam juntos */
    VwV3 *ct = xalloc((size_t)nt, sizeof *ct); for (int t = 0; t < nt; t++) { VwV3 s = vw_v3(0, 0, 0); for (int k = 0; k < 3; k++) { const float *p = m->v[tri[t * 3 + k]].p; s = vw3_add(s, vw_v3(p[0], p[1], p[2])); } ct[t] = vw3_mul(s, 1.f / 3); }
    uint8_t *used = xalloc((size_t)nt, 1); int seed = 0, left = nt, fr[SG_CT * 3 + 3], mine[SG_CT], nf = 0, next = -1;
    while (left > 0) {
        int s = next; if (s < 0 || used[s]) { while (used[seed]) seed++; s = seed; } if (m->nc == m->cc) { m->cc = m->cc * 2 + 64; m->c = realloc(m->c, (size_t)m->cc * sizeof *m->c); if (!m->c) abort(); } if (m->ni + SG_CT * 3 > m->ci) { m->ci = m->ci * 2 + 4096; m->ix = realloc(m->ix, m->ci * 4); if (!m->ix) abort(); }
        SgClus *c = &m->c[m->nc++]; memset(c, 0, sizeof *c); c->first = (uint32_t)m->ni; c->mat = (uint32_t)mat[s]; c->level = (uint32_t)level; c->epar = 1e9f; VwV3 sum = vw_v3(0, 0, 0); nf = 0; fr[nf++] = s; next = -1;
        while (nf && c->count < SG_CT) {
            int bi = 0; if (c->count) { const VwV3 o = vw3_mul(sum, 1.f / (float)c->count); float best = 1e30f; for (int i = 0; i < nf; i++) { const VwV3 d = vw3_sub(ct[fr[i]], o); int in = 0; for (int k = 0; k < 3; k++) { const int a = adj[fr[i] * 3 + k]; in += a >= 0 && used[a] == 2; } const float q = vw3_dot(d, d) * (in > 1 ? .25f : 1); if (q < best) { best = q; bi = i; } } }
            const int t = fr[bi]; fr[bi] = fr[--nf]; if (used[t]) continue; used[t] = 2; mine[c->count] = t; left--; sum = vw3_add(sum, ct[t]); for (int k = 0; k < 3; k++) m->ix[m->ni++] = tri[t * 3 + k]; c->count++;
            for (int k = 0; k < 3; k++) { const int a = adj[t * 3 + k]; if (a < 0 || used[a] || mat[a] != mat[s]) continue; int dup = 0; for (int i = 0; i < nf; i++) dup |= fr[i] == a; if (!dup) fr[nf++] = a; }
        }
        for (int i = 0; i < nf; i++) if (!used[fr[i]]) next = fr[i];
        for (uint32_t i = 0; i < c->count; i++) used[mine[i]] = 1;
        sg_clus_bound(m, c, (int)(m->m[c->mat].flags & 1)); memcpy(c->self, c->sph, 16);
    }
    free(used); free(ct); free(adj); return m->nc - c0;
}
static void sg_sph_add(float *a, const float *b) { const VwV3 d = vw_v3(b[0] - a[0], b[1] - a[1], b[2] - a[2]); const float l = vw3_len(d); if (l + b[3] <= a[3]) return; if (l + a[3] <= b[3]) { memcpy(a, b, 16); return; } const float r = (l + a[3] + b[3]) * .5f, k = (r - a[3]) / l; a[0] += d.x * k; a[1] += d.y * k; a[2] += d.z * k; a[3] = r * 1.0001f; }
/* quanto a textura escorregou sobre a superficie, em metros: um labio que muda de lugar conta como erro, mesmo com a forma certa */
static float sg_slide(const GeoMesh *a, const GeoMesh *b) {
    GeoBvh *t = geo_bvh(b); if (!t) return 0; float e = 0;
    for (int i = 0; i < a->nt * 3; i++) {
        GeoHit h; if (geo_nearest(t, a->p[a->t[i / 3][i % 3]], 0, &h) < 0) continue; const float *u = b->uv[h.tri * 3], *v = b->uv[h.tri * 3 + 1], *w = b->uv[h.tri * 3 + 2]; const float x1 = v[0] - u[0], y1 = v[1] - u[1], x2 = w[0] - u[0], y2 = w[1] - u[1], A = fabsf(x1 * y2 - x2 * y1); if (A < 1e-14f) continue;
        const GV3 p = b->p[b->t[h.tri][0]]; const double S = gv_len(gv_cross(gv_sub(b->p[b->t[h.tri][1]], p), gv_sub(b->p[b->t[h.tri][2]], p))); const float dx = u[0] + x1 * (float)h.u + x2 * (float)h.v - a->uv[i][0], dy = u[1] + y1 * (float)h.u + y2 * (float)h.v - a->uv[i][1], d = sqrtf((dx * dx + dy * dy) * (float)S / A); if (d < .05f && d > e) e = d;      /* mais que isso e a outra margem de uma costura */
    }
    geo_bvh_free(t); return e;
}
/* funde os clusters g[0..n) e simplifica pela metade; 0 se nao vale a pena */
static int sg_group(SgMesh *m, const int *g, int n, const int *w, const float (*wp)[3], const SgHash *vh, int level, int lock) {      /* lock 0: ninguem de fora encosta no grupo, a borda aberta tambem pode encolher */
    int nt = 0; for (int i = 0; i < n; i++) nt += (int)m->c[g[i]].count; GeoMesh *q = geo_new(); geo_attr(q, GEO_UV | GEO_NR); SgHash h; sg_hash_make(&h, nt * 3); int *own = xalloc((size_t)nt * 3, sizeof(int)); (void)wp; int bad = 0;
    for (int i = 0; i < n; i++) { const SgClus *c = &m->c[g[i]]; for (uint32_t t = 0; t < c->count; t++) {
        int id[3]; for (int k = 0; k < 3; k++) { const uint32_t v = m->ix[c->first + t * 3 + (uint32_t)k]; uint32_t s = sg_hash((uint32_t)w[v]) & h.mask; while (h.t[s] >= 0 && own[h.t[s]] != w[v]) s = (s + 1) & h.mask; if (h.t[s] < 0) { const float *p = m->v[v].p; h.t[s] = geo_vert(q, gv(p[0], p[1], p[2])); own[h.t[s]] = w[v]; } id[k] = h.t[s]; }
        if (id[0] == id[1] || id[1] == id[2] || id[0] == id[2]) continue; const int f = geo_tri(q, id[0], id[1], id[2], (int)c->mat); for (int k = 0; k < 3; k++) { const uint32_t v = m->ix[c->first + t * 3 + (uint32_t)k]; q->uv[f * 3 + k][0] = m->v[v].uv[0]; q->uv[f * 3 + k][1] = m->v[v].uv[1]; q->nr[f * 3 + k][0] = (float)(m->v[v].n & 65535u) / 65535.f; q->nr[f * 3 + k][1] = (float)(m->v[v].n >> 16) / 65535.f; q->nr[f * 3 + k][2] = 0; }
    } }
    free(h.t); free(own); double err = 0; const GeoSimplify o = {.target = q->nt / 2, .lock_border = lock}; const int nt0 = q->nt; GeoMesh *q0 = geo_copy(q); geo_simplify(q, &o, &err); err = fmax(err, .4 * sg_slide(q0, q)); geo_free(q0); if (q->nt > nt0 * 7 / 10 || q->nt < 4) { geo_free(q); return 0; }
    uint32_t *tri = xalloc((size_t)q->nt * 3, 4); for (int i = 0; i < q->nt * 3 && !bad; i++) {      /* canto simplificado -> vertice original */
        SgVert v; memset(&v, 0, sizeof v); const GV3 p = q->p[q->t[i / 3][i % 3]]; v.p[0] = (float)p.x; v.p[1] = (float)p.y; v.p[2] = (float)p.z; v.n = (uint32_t)lrintf(q->nr[i][0] * 65535) | (uint32_t)lrintf(q->nr[i][1] * 65535) << 16; v.uv[0] = q->uv[i][0]; v.uv[1] = q->uv[i][1];
        uint32_t s = sg_ph(&v, 24) & vh->mask; while (vh->t[s] >= 0 && memcmp(&m->v[vh->t[s]], &v, 24)) s = (s + 1) & vh->mask; if (vh->t[s] < 0) bad = 1; else tri[i] = (uint32_t)vh->t[s];
    }
    if (bad) { free(tri); geo_free(q); return 0; }
    float sph[4], e = 0; memcpy(sph, m->c[g[0]].self, 16); for (int i = 0; i < n; i++) { sg_sph_add(sph, m->c[g[i]].self); e = fmaxf(e, m->c[g[i]].eself); } e = fmaxf(e * 1.0001f, e * .5f + (float)err) + 1e-7f;
    for (int i = 0; i < n; i++) { memcpy(m->c[g[i]].par, sph, 16); m->c[g[i]].epar = e; } const int c0 = m->nc, k = sg_split(m, tri, q->mat, q->nt, w, level); for (int i = 0; i < k; i++) { memcpy(m->c[c0 + i].self, sph, 16); m->c[c0 + i].eself = e; } free(tri); geo_free(q); return k;
}
/* tri/mat: triangulos de m->v (ja preenchido, com m->m). lod 0: so os clusters do nivel 0 */
static void sg_mesh_build(SgMesh *m, const uint32_t *tri, const int *mat, int nt, int lod) {
    int *w = xalloc((size_t)m->nv + 1, sizeof(int)); SgHash ph, vh; sg_hash_make(&ph, m->nv); sg_hash_make(&vh, m->nv);
    for (int i = 0; i < m->nv; i++) { for (int k = 0; k < 3; k++) m->v[i].p[k] += 0.f; uint32_t s = sg_ph(m->v[i].p, 12) & ph.mask; while (ph.t[s] >= 0 && memcmp(m->v[ph.t[s]].p, m->v[i].p, 12)) s = (s + 1) & ph.mask; if (ph.t[s] < 0) ph.t[s] = i; w[i] = ph.t[s]; s = sg_ph(&m->v[i], 24) & vh.mask; while (vh.t[s] >= 0 && memcmp(&m->v[vh.t[s]], &m->v[i], 24)) s = (s + 1) & vh.mask; if (vh.t[s] < 0) vh.t[s] = i; }
    int a = m->nc, n = sg_split(m, tri, mat, nt, w, 0); m->leaf += n; m->levels = 1;
    for (int L = 1; lod && L < 24 && n > 1; L++) {
        /* vizinhanca entre clusters do nivel: posicoes em comum */
        const int b = a + n; int *cl = xalloc((size_t)m->nv, sizeof(int)), *g = xalloc((size_t)n, sizeof(int)); uint8_t *used = xalloc((size_t)n, 1); SgHash eh; int ne = 0; for (int c = a; c < b; c++) ne += (int)m->c[c].count * 3; typedef struct { int a, b; } P; P *pr = xalloc((size_t)ne + 1, sizeof *pr); int np = 0; int *eo = xalloc((size_t)ne + 1, sizeof(int)), *ec = xalloc((size_t)ne + 1, sizeof(int)), en = 0; uint32_t (*ev)[2] = xalloc((size_t)ne + 1, 8); sg_hash_make(&eh, ne); uint8_t *mix = xalloc((size_t)n, 1);
        for (int c = a; c < b; c++) for (uint32_t i = 0; i < m->c[c].count * 3; i++) { const uint32_t *t = m->ix + m->c[c].first + i / 3 * 3; const uint32_t x = (uint32_t)w[t[i % 3]], y = (uint32_t)w[t[(i + 1) % 3]], lo = x < y ? x : y, hi = x < y ? y : x; uint32_t s = sg_hash(lo * 73856093u ^ hi) & eh.mask; while (eh.t[s] >= 0 && (ev[eh.t[s]][0] != lo || ev[eh.t[s]][1] != hi)) s = (s + 1) & eh.mask; if (eh.t[s] < 0) { eh.t[s] = en; ev[en][0] = lo; ev[en][1] = hi; ec[en++] = c; } else if (ec[eh.t[s]] != c && m->c[c].mat != m->c[ec[eh.t[s]]].mat) mix[c - a] = mix[ec[eh.t[s]] - a] = 1; else if (ec[eh.t[s]] != c && m->c[c].mat == m->c[ec[eh.t[s]]].mat) { pr[np].a = ec[eh.t[s]] - a; pr[np++].b = c - a; } }
        int *st = xalloc((size_t)n + 2, sizeof(int)), *nb = xalloc((size_t)np * 2 + 1, sizeof(int)), *cnt = xalloc((size_t)n, sizeof(int)); for (int i = 0; i < np; i++) { st[pr[i].a + 2]++; st[pr[i].b + 2]++; } for (int i = 2; i < n + 2; i++) st[i] += st[i - 1]; for (int i = 0; i < np; i++) { nb[st[pr[i].a + 1]++] = pr[i].b; nb[st[pr[i].b + 1]++] = pr[i].a; }
        const int c1 = m->nc; int made = 0;
        for (int s = 0; s < n; s++) { if (used[s]) continue; int k = 0; g[k++] = s; used[s] = 1; memset(cnt, 0, (size_t)n * sizeof(int)); for (int cur = s; k < 6;) { for (int i = st[cur]; i < st[cur + 1]; i++) if (!used[nb[i]]) cnt[nb[i]]++; int best = -1; for (int j = 0; j < k; j++) for (int i = st[g[j]]; i < st[g[j] + 1]; i++) { const int o = nb[i]; if (!used[o] && (best < 0 || cnt[o] > cnt[best])) best = o; } if (best < 0) break; used[best] = 1; g[k++] = best; cur = best; } int lock = 0; for (int j = 0; j < k; j++) { lock |= mix[g[j]]; for (int i = st[g[j]]; i < st[g[j] + 1] && !lock; i++) { int in = 0; for (int q = 0; q < k; q++) in |= g[q] == nb[i]; lock |= !in; } } if (k < 2 && (lock || m->c[a + s].count < 24)) continue; for (int i = 0; i < k; i++) g[i] += a; made += sg_group(m, g, k, w, NULL, &vh, L, lock) > 0; }
        free(cl); free(g); free(used); free(eh.t); free(pr); free(eo); free(ec); free(ev); free(st); free(nb); free(cnt); free(mix); if (!made) break; a = c1; n = m->nc - c1; m->levels = L + 1;
    }
    free(w); free(ph.t); free(vh.t);
}
/* o personagem inteiro: vertices com atributos, materiais e texturas, e a massa do cabelo como mais uma parte */
static void sg_mesh_char(SgMesh *m, const SgChar *c, const SgMass *mass, SgTexSet *tx, int lod) {
    memset(m, 0, sizeof *m); const SgSurf *a = &c->all; const int nm = c->on ? c->s.nmat : 1; m->nm = c->on ? c->g.ninst + 1 : 2; m->m = xalloc((size_t)m->nm, sizeof *m->m); m->nv = a->nv + mass->nv; m->v = xalloc((size_t)m->nv + 1, sizeof *m->v); (void)nm; int *mat = xalloc((size_t)a->nt + 1, sizeof(int));
    for (int i = 0; i < a->nv; i++) { SgVert *v = &m->v[i]; v->p[0] = a->p[i].x; v->p[1] = a->p[i].y; v->p[2] = a->p[i].z; v->n = sg_oct(a->n[i]); v->fx = (uint32_t)(vw_clampf(c->fx[i][0], 0, 1) * 255) | (uint32_t)(vw_clampf(c->fx[i][1], 0, 1) * 255) << 8 | (uint32_t)(vw_clampf(c->root[i], 0, 1) * 255) << 16; }
    for (int i = 0; i < m->nm; i++) { SgMatG *g = &m->m[i]; *g = (SgMatG){{.42f, .30f, .24f, 1}, .5f, 0, 1, 1, -1, -1, -1, -1, SG_C_SKIN, 0, 0, 0}; if (i == m->nm - 1) { g->cls = SG_C_HAIR; g->flags = 1; continue; } if (!c->on) continue; const VwPrim *p = &c->s.prim[c->g.inst[i].prim]; const VwMat *s = &c->s.mat[p->mat]; g->cls = (uint32_t)c->cls[i]; if (g->cls >= SG_C_HAIR && g->cls <= SG_C_LASH) continue; memcpy(g->base, s->base, 16); g->rough = s->rough; g->metal = s->metal; g->nscale = s->nscale; g->occ = s->occ; g->cutoff = s->cutoff; g->flags = (s->dbl ? 1u : 0u) | (s->mode == VW_MASK ? 2u : 0u);
#define T(sl, k) (s->sl.tex >= 0 && p->uv[s->sl.uv] ? sg_tex_add(tx, &c->s.tex[s->sl.tex], k) : -1)
        g->tb = T(sb, 0); g->tn = T(sn, 2); g->tr = T(smr, 1); g->to = T(so, 1);
#undef T
    }
    for (int t = 0; t < a->nt; t++) { if (!c->on) continue; const VwTri *tr = &c->g.tri[c->tri[t]]; const VwInst *in = &c->g.inst[tr->inst]; const VwPrim *p = &c->s.prim[in->prim]; const VwSlot *sl = &c->s.mat[p->mat].sb; mat[t] = tr->inst; const float *U = p->uv[sl->uv]; if (!U) continue; for (int k = 0; k < 3; k++) { const uint32_t v = tr->v[k] - in->v0; float x = U[v * 2], y = U[v * 2 + 1]; if (sl->xf) { const float q = x * sl->scl[0], r = y * sl->scl[1]; x = sl->cs * q + sl->sn * r + sl->off[0]; y = -sl->sn * q + sl->cs * r + sl->off[1]; } SgVert *o = &m->v[a->ix[t * 3L + k]]; o->uv[0] = x + 0.f; o->uv[1] = y + 0.f; } }      /* as outras texturas seguem as coordenadas da cor */
    sg_mesh_build(m, a->ix, mat, a->nt, lod); const int lv = m->levels; free(mat);
    if (mass->nt) { for (int i = 0; i < mass->nv; i++) { SgVert *v = &m->v[a->nv + i]; v->p[0] = mass->p[i].x; v->p[1] = mass->p[i].y; v->p[2] = mass->p[i].z; v->n = sg_oct(mass->t[i]); } uint32_t *ix = xalloc((size_t)mass->nt * 3, 4); int *mm = xalloc((size_t)mass->nt, sizeof(int)); for (int i = 0; i < mass->nt * 3; i++) ix[i] = mass->ix[i] + (uint32_t)a->nv; for (int i = 0; i < mass->nt; i++) mm[i] = m->nm - 1; sg_mesh_build(m, ix, mm, mass->nt, 0); m->levels = lv; free(ix); free(mm); }
}
