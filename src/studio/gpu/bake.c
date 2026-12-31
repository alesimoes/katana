/* ---------- studio/gpu/bake.c: o penteado dentro do .glb de um jogo (docs/studio/hair.md) ----------
 * Um motor de jogo nao le .kgroom: aqui uma parte dos fios vira linhas (GL_LINES, a mesma curva, um ponto da tela de largura) presas ao osso
 * da cabeca, sobre um miolo de triangulos que fica por baixo: a massa interna e o couro cabeludo onde nasce cabelo.
 * O comeco de cada fio vai pintado na textura da pele (paint.c), e as linhas da sobrancelha, dos cilios e da barba por fazer sao transparentes:
 * uma linha tem sempre um ponto da tela, varias vezes a grossura de um cilio, e opaca ela virava um risco preto.
 * O cabelo que passa do queixo ganha ossos proprios, hair_c_e (coluna em volta da nuca, elo), presos a cabeca: o jogo os balanca (sway.gd, sway.js, KSway.h). */
enum { SG_HC = 6, SG_HL = 4 };
typedef struct { uint8_t *d; size_t n, cap; } SgBuf;
static size_t sg_bin_put(SgBuf *b, const void *p, size_t n) { while (b->n & 3) b->d[b->n++] = 0; if (b->n + n + 4 > b->cap) { b->cap = (b->n + n + 4) * 2; b->d = realloc(b->d, b->cap); if (!b->d) abort(); } const size_t at = b->n; memcpy(b->d + at, p, n); b->n += n; return at; }
typedef struct { float (*p)[3], (*n)[3]; uint8_t (*c)[4], (*j)[4], (*w)[4]; uint32_t *ix; int nv, ni, cv, ci; } SgPart;
static void sg_part_free(SgPart *a) { free(a->p); free(a->n); free(a->c); free(a->j); free(a->w); free(a->ix); memset(a, 0, sizeof *a); }
typedef struct { const SgHead *h; int j[2], chain; float top, end; VwV3 at[SG_HC][SG_HL + 1]; } SgHold;      /* ossos: a cabeca e o tronco, que leva o cabelo que cai abaixo do queixo; chain: primeira junta das correntes, 0 = nao ha */
static void sg_chain_at(const SgHold *H, VwV3 p, float *c, float *t) {      /* coluna e elo de um ponto, em numero quebrado: de um lado do rosto ao outro, por tras */
    float a = atan2f(p.x - H->h->c.x, p.z - H->h->c.z) * 57.29578f; if (a < 0) a += 360; *c = vw_clampf((a - 70) / 220 * (SG_HC - 1), 0, SG_HC - 1); *t = (H->top - p.y) / (H->top - H->end) * SG_HL;
}
static int sg_chain_w(const SgHold *H, VwV3 p, uint8_t *j, uint8_t *w) {      /* pesos de um ponto: a cabeca em cima, as duas colunas e os dois elos mais perto embaixo; ficam os quatro maiores */
    float c, t; sg_chain_at(H, p, &c, &t); const float in = sg_smooth(0, 1.05f, t); if (in <= 0) return 0; const int c0 = (int)fminf(c, SG_HC - 2); const float f = sg_smooth(.1f, .9f, c - (float)c0), u = vw_clampf(t - .5f, 0, SG_HL - 1); const int e0 = (int)fminf(u, SG_HL - 2); const float h = sg_smooth(.1f, .9f, u - (float)e0);
    const int b = H->chain, J[5] = {H->j[0], b + c0 * SG_HL + e0, b + c0 * SG_HL + e0 + 1, b + (c0 + 1) * SG_HL + e0, b + (c0 + 1) * SG_HL + e0 + 1}; float W[5] = {1 - in, in * (1 - f) * (1 - h), in * (1 - f) * h, in * f * (1 - h), in * f * h}; int low = 0; for (int i = 1; i < 5; i++) if (W[i] < W[low]) low = i;
    const float all = 1 - W[low]; int n = 0, sum = 0, big = 0; for (int i = 0; i < 5; i++) { if (i == low) continue; w[n] = (uint8_t)(255 * W[i] / all + .5f); j[n] = w[n] ? (uint8_t)J[i] : 0; sum += w[n]; if (w[n] > w[big]) big = n; n++; } w[big] = (uint8_t)(w[big] + 255 - sum); return 1;
}
static uint32_t sg_part_v(SgPart *a, const SgHold *H, VwV3 p, VwV3 n, float k) {
    if (a->nv == a->cv) { a->cv = a->cv ? a->cv * 2 : 4096; const size_t c = (size_t)a->cv; a->p = realloc(a->p, c * 12); a->n = realloc(a->n, c * 12); a->c = realloc(a->c, c * 4); a->j = realloc(a->j, c * 4); a->w = realloc(a->w, c * 4); if (!a->p || !a->n || !a->c || !a->j || !a->w) abort(); }
    const int i = a->nv++; const uint8_t g = (uint8_t)(255 * vw_clampf(k, 0, 1)), w = (uint8_t)(255 * sg_smooth(H->h->c.y - 2.1f * H->h->r.y, H->h->c.y - 1.0f * H->h->r.y, p.y) + .5f);
    a->p[i][0] = p.x; a->p[i][1] = p.y; a->p[i][2] = p.z; a->n[i][0] = n.x; a->n[i][1] = n.y; a->n[i][2] = n.z; a->c[i][0] = a->c[i][1] = a->c[i][2] = g; a->c[i][3] = 255;
    a->j[i][0] = (uint8_t)H->j[0]; a->j[i][1] = w == 255 ? 0 : (uint8_t)H->j[1]; a->j[i][2] = a->j[i][3] = 0; a->w[i][0] = w; a->w[i][1] = (uint8_t)(255 - w); a->w[i][2] = a->w[i][3] = 0; if (H->chain) { a->w[i][0] = 255; a->w[i][1] = 0; a->j[i][1] = 0; sg_chain_w(H, p, a->j[i], a->w[i]); } return (uint32_t)i;
}
static void sg_part_i(SgPart *a, uint32_t i) { if (a->ni == a->ci) { a->ci = a->ci ? a->ci * 2 : 8192; a->ix = realloc(a->ix, (size_t)a->ci * 4); if (!a->ix) abort(); } a->ix[a->ni++] = i; }
static VwV3 sg_away(const SgHead *h, VwV3 p, VwV3 t) { const VwV3 d = vw3_sub(p, vw_v3(h->c.x, fminf(p.y, h->c.y), h->c.z)), q = vw3_sub(d, vw3_mul(t, vw3_dot(d, t))); return vw3_len(q) > 1e-5f ? vw3_norm(q) : vw_v3(0, 1, 0); }
static void sg_part_hair(SgPart *a, const SgHold *H, const SgGroom *g, const SgSdf *sdf, int want, float a0, float a1, const SgSkin *lift) {      /* linhas; a0, a1: opacidade na raiz e na ponta; lift: a pele de onde o fio nao pode entrar */
    const int np = g->st.np, seg = (int)vw_clampf(ceilf(g->st.len / .022f) + 1, 2, 16), ns = g->ns < want ? g->ns : want; float (*o)[4] = xalloc((size_t)np, sizeof *o);
    for (int k = 0; k < ns; k++) {
        const int i = (int)((int64_t)k * g->ns / ns); sg_expand(g, (const float (*)[4])g->gp, sdf, i, o); if (lift) sg_skin_lift(lift, o, g->st.np, .0002f, fminf(.0045f, .22f * g->st.len)); const float r = sg_salt(&g->st) > 0 ? .80f * sg_tone1(&g->st, g->s[i].seed) : .78f + .22f * sg_rnd(g->s[i].seed, 71); uint32_t last = 0;
        for (int s = 0; s <= seg; s++) { const int q = s * (np - 1) / seg; const VwV3 p = vw_v3(o[q][0], o[q][1], o[q][2]); const uint32_t v = sg_part_v(a, H, p, sg_away(H->h, p, sg_tan((const float (*)[4])o, q, np)), r * (.62f + .38f * (float)s / (float)seg)); a->c[v][3] = (uint8_t)(255 * (a0 + (a1 - a0) * (float)s / (float)seg) + .5f); if (s) { sg_part_i(a, last); sg_part_i(a, v); } last = v; }
    }
    free(o);
}
static void sg_part_core(SgPart *a, const SgHold *H, const SgChar *c, const SgMass *m, float from, const float *hide) {      /* triangulos; hide: a barba de cada ponto, que tambem entra em c->root mas ja vai pintada; from: quanto cabelo nasce onde o couro entra. Com a pele pintada ele fica so no meio, e a testa nao mostra a quina dos triangulos */
    for (int i = 0; i < m->nv; i++) sg_part_v(a, H, m->p[i], m->n[i], .60f); for (int i = 0; i < m->nt * 3; i++) sg_part_i(a, m->ix[i]);
    int *id = xalloc((size_t)c->all.nv + 1, sizeof *id); memset(id, 255, (size_t)c->all.nv * sizeof *id);
    for (int t = 0; t < c->all.nt; t++) { const uint32_t *x = c->all.ix + t * 3L; if (hide && hide[x[0]] + hide[x[1]] + hide[x[2]] > 0) continue; if (c->root[x[0]] < from || c->root[x[1]] < from || c->root[x[2]] < from) continue; for (int e = 0; e < 3; e++) { const uint32_t v = x[e]; if (id[v] < 0) id[v] = (int)sg_part_v(a, H, vw3_add(c->all.p[v], vw3_mul(c->all.n[v], .0008f + .0014f * sg_smooth(.45f, .9f, c->root[v]))), c->all.n[v], .55f); sg_part_i(a, (uint32_t)id[v]); } }
    free(id);
}
/* o miolo da barba: a pele que ela cobre, erguida um pouco menos que os fios. Na beira ele entra na pele, e o contorno que se ve e o dos fios:
 * from e alto para a borda ficar onde ja ha fio que a esconda, porque ela segue a malha, que e grossa */
static void sg_part_beard(SgPart *a, const SgHold *H, const SgChar *c, const SgGroom *g) {
    float *w = sg_beard_cover(c, g); const float L = g->st.len, up = L < .005f ? .0004f : fminf(.0006f + .05f * L, .0028f), from = .58f; int *id = xalloc((size_t)c->all.nv + 1, sizeof *id); memset(id, 255, (size_t)c->all.nv * sizeof *id);
    for (int t = 0; t < c->all.nt; t++) { const uint32_t *x = c->all.ix + t * 3L; if (w[x[0]] + w[x[1]] + w[x[2]] < 3 * from) continue; for (int e = 0; e < 3; e++) { const uint32_t v = x[e]; if (id[v] < 0) { const float k = sg_smooth(from, .92f, w[v]), r = sg_rnd(sg_hash(v), 3); id[v] = (int)sg_part_v(a, H, vw3_add(c->all.p[v], vw3_mul(c->all.n[v], up * k * (.8f + .4f * r) - .0004f * (1 - k))), c->all.n[v], .46f + .16f * r + .10f * k); } sg_part_i(a, (uint32_t)id[v]); } }
    free(id); free(w);
}
/* onde passam as correntes: em cada altura, o meio do cabelo que esta daquele lado. 0 = o cabelo nao passa do queixo */
static int sg_chains(SgHold *H, const SgGroom *g, const SgSdf *sdf) {
    const int np = g->st.np, step = g->ns / 3000 + 1; H->top = H->h->c.y - .95f * H->h->r.y; int n = 0; float (*o)[4] = xalloc((size_t)np, sizeof *o), (*P)[3] = xalloc((size_t)(g->ns / step + 1) * (size_t)np, sizeof *P), *y = xalloc((size_t)(g->ns / step + 1), sizeof *y); int k = 0;
    for (int i = 0; i < g->ns; i += step) { sg_expand(g, (const float (*)[4])g->gp, sdf, i, o); float low = 9; for (int q = 0; q < np; q++) { low = fminf(low, o[q][1]); if (o[q][1] < H->top + .03f) { memcpy(P[n++], o[q], 12); } } y[k++] = low; }
    for (int i = 1; i < k; i++) for (int e = i; e > 0 && y[e] < y[e - 1]; e--) { const float t = y[e]; y[e] = y[e - 1]; y[e - 1] = t; } H->end = k ? y[k / 20] : 9; const int ok = H->end < H->top - .06f && n > 200;      /* a ponta: 5% dos fios passam dela */
    if (ok) for (int c = 0; c < SG_HC; c++) for (int e = 0; e <= SG_HL; e++) {
        float q[3] = {0}, w = 0; for (int i = 0; i < n; i++) { float cc, t; sg_chain_at(H, vw_v3(P[i][0], P[i][1], P[i][2]), &cc, &t); const float a = (cc - (float)c) / .35f, b = (t - (float)e) / .20f, z = a * a + b * b; if (z > 12) continue; const float v = expf(-z); for (int d = 0; d < 3; d++) q[d] += v * P[i][d]; w += v; }
        VwV3 at; const float a = (70 + 220.f * (float)c / (SG_HC - 1)) / 57.29578f; if (w > .5f) at = vw_v3(q[0] / w, 0, q[2] / w); else at = e ? H->at[c][e - 1] : vw_v3(H->h->c.x + .09f * sinf(a), 0, H->h->c.z + .09f * cosf(a)); at.y = H->top + (H->end - H->top) * (float)e / SG_HL; H->at[c][e] = at;
    }
    free(o); free(P); free(y); return ok;
}
static StJ *sg_i(double v) { return sj_num(v); }
static StJ *sg_view_add(StJ *root, size_t at, size_t n, int target) { StJ *V = (StJ *)sj_get(root, "bufferViews"), *v = sj_new(SJ_OBJ); sj_set(v, "buffer", sg_i(0)); sj_set(v, "byteOffset", sg_i((double)at)); sj_set(v, "byteLength", sg_i((double)n)); if (target) sj_set(v, "target", sg_i(target)); const long i = sj_len(V); sj_push(V, v); return sg_i((double)i); }
static StJ *sg_acc_add(StJ *root, StJ *view, int type, const char *shape, int n, int norm, const float (*p)[3]) {
    StJ *A = (StJ *)sj_get(root, "accessors"), *a = sj_new(SJ_OBJ); sj_set(a, "bufferView", view); sj_set(a, "componentType", sg_i(type)); sj_set(a, "count", sg_i(n)); sj_set(a, "type", sj_str(shape)); if (norm) sj_set(a, "normalized", sj_bool(1));
    if (p) { float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], p[i][k]); hi[k] = fmaxf(hi[k], p[i][k]); } StJ *l = sj_new(SJ_ARR), *h = sj_new(SJ_ARR); for (int k = 0; k < 3; k++) { sj_push(l, sg_i(lo[k])); sj_push(h, sg_i(hi[k])); } sj_set(a, "min", l); sj_set(a, "max", h); }
    const long i = sj_len(A); sj_push(A, a); return sg_i((double)i);
}
static void sg_prim(StJ *root, StJ *prims, SgBuf *b, const SgPart *a, int mode, int mat) {
    if (!a->ni) return; const size_t n = (size_t)a->nv; StJ *p = sj_new(SJ_OBJ), *at = sj_new(SJ_OBJ);
    #define SG_AT(name, ptr, bytes, type, shape, norm, box) { const size_t o_ = sg_bin_put(b, ptr, n * (bytes)); sj_set(at, name, sg_acc_add(root, sg_view_add(root, o_, n * (bytes), 34962), type, shape, a->nv, norm, box)); }
    SG_AT("POSITION", a->p, 12, 5126, "VEC3", 0, (const float (*)[3])a->p) SG_AT("NORMAL", a->n, 12, 5126, "VEC3", 0, NULL) SG_AT("COLOR_0", a->c, 4, 5121, "VEC4", 1, NULL) SG_AT("JOINTS_0", a->j, 4, 5121, "VEC4", 0, NULL) SG_AT("WEIGHTS_0", a->w, 4, 5121, "VEC4", 1, NULL)
    sj_set(p, "attributes", at); const size_t o = sg_bin_put(b, a->ix, (size_t)a->ni * 4); sj_set(p, "indices", sg_acc_add(root, sg_view_add(root, o, (size_t)a->ni * 4, 34963), 5125, "SCALAR", a->ni, 0, NULL)); sj_set(p, "mode", sg_i(mode)); sj_set(p, "material", sg_i(mat)); sj_push(prims, p);
}
static VwV3 sg_dirm(const float *m, VwV3 v, int back) { return back ? vw_v3(m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z, m[8] * v.x + m[9] * v.y + m[10] * v.z) : vw_v3(m[0] * v.x + m[4] * v.y + m[8] * v.z, m[1] * v.x + m[5] * v.y + m[9] * v.z, m[2] * v.x + m[6] * v.y + m[10] * v.z); }
/* os ossos das correntes entram no fim da lista de juntas; head: no da cabeca, nn: quantos nos ha */
static int sg_bones(StJ *root, SgBuf *b, SgHold *H, int head, int *nn) {
    StJ *N = (StJ *)sj_get(root, "nodes"), *S = (StJ *)sj_get(root, "skins")->kid, *J = (StJ *)sj_get(S, "joints"), *hn = N->kid; const int nj = (int)sj_len(J), at = (int)sj_d(S, "inverseBindMatrices", -1); if (nj + SG_HC * SG_HL > 256 || at < 0) return 0;
    const StJ *a = sj_at(sj_get(root, "accessors"), at), *v = sj_at(sj_get(root, "bufferViews"), (long)sj_d(a, "bufferView", -1)); const size_t o = (size_t)(sj_d(v, "byteOffset", 0) + sj_d(a, "byteOffset", 0)); if (!v || (int)sj_d(v, "byteStride", 64) != 64 || (int)sj_d(a, "count", 0) != nj || o + (size_t)nj * 64 > b->n) return 0;
    float *M = xalloc((size_t)(nj + SG_HC * SG_HL) * 16, sizeof *M), h[16]; memcpy(M, b->d + o, (size_t)nj * 64); memcpy(h, M + 16 * H->j[0], 64);      /* h: do modelo para a cabeca, so giro e lugar */
    for (int i = 0; i < head; i++) hn = hn->next; StJ *kids = (StJ *)sj_get(hn, "children"); if (!kids) { kids = sj_new(SJ_ARR); sj_set(hn, "children", kids); }
    for (int c = 0; c < SG_HC; c++) { VwV3 up = vw_v3(0, 0, 0); float U[9] = {0}; for (int e = 0; e < SG_HL; e++) {
        const VwV3 p = H->at[c][e], y = vw3_norm(vw3_sub(H->at[c][e + 1], p)), x = vw3_norm(vw3_cross(y, vw_v3(0, 0, 1))), z = vw3_cross(x, y); float *m = M + 16 * (nj + c * SG_HL + e); const VwV3 ax[3] = {x, y, z}; VwV3 l[3], t;
        for (int k = 0; k < 3; k++) { m[4 * 0 + k] = (&ax[k].x)[0]; m[4 * 1 + k] = (&ax[k].x)[1]; m[4 * 2 + k] = (&ax[k].x)[2]; m[12 + k] = -vw3_dot(ax[k], p); m[4 * k + 3] = 0; } m[15] = 1;
        if (!e) { for (int k = 0; k < 3; k++) l[k] = sg_dirm(h, ax[k], 0); t = vw3_add(sg_dirm(h, p, 0), vw_v3(h[12], h[13], h[14])); }
        else { const VwV3 d = vw3_sub(p, up); const VwV3 u[3] = {vw_v3(U[0], U[1], U[2]), vw_v3(U[3], U[4], U[5]), vw_v3(U[6], U[7], U[8])}; for (int k = 0; k < 3; k++) l[k] = vw_v3(vw3_dot(u[0], ax[k]), vw3_dot(u[1], ax[k]), vw3_dot(u[2], ax[k])); t = vw_v3(vw3_dot(u[0], d), vw3_dot(u[1], d), vw3_dot(u[2], d)); }
        const float L[16] = {l[0].x, l[0].y, l[0].z, 0, l[1].x, l[1].y, l[1].z, 0, l[2].x, l[2].y, l[2].z, 0, t.x, t.y, t.z, 1}; up = p; for (int k = 0; k < 3; k++) memcpy(U + 3 * k, &ax[k], 12);
        const double T = L[0] + L[5] + L[10]; double q[4]; if (T > 0) { const double k = sqrt(T + 1) * 2; q[3] = k / 4; q[0] = (L[6] - L[9]) / k; q[1] = (L[8] - L[2]) / k; q[2] = (L[1] - L[4]) / k; } else if (L[0] > L[5] && L[0] > L[10]) { const double k = sqrt(1. + L[0] - L[5] - L[10]) * 2; q[0] = k / 4; q[1] = (L[4] + L[1]) / k; q[2] = (L[8] + L[2]) / k; q[3] = (L[6] - L[9]) / k; } else if (L[5] > L[10]) { const double k = sqrt(1. + L[5] - L[0] - L[10]) * 2; q[1] = k / 4; q[0] = (L[4] + L[1]) / k; q[2] = (L[9] + L[6]) / k; q[3] = (L[8] - L[2]) / k; } else { const double k = sqrt(1. + L[10] - L[0] - L[5]) * 2; q[2] = k / 4; q[0] = (L[8] + L[2]) / k; q[1] = (L[9] + L[6]) / k; q[3] = (L[1] - L[4]) / k; }
        StJ *n = sj_new(SJ_OBJ), *tr = sj_new(SJ_ARR), *ro = sj_new(SJ_ARR); char nm[24]; snprintf(nm, sizeof nm, "hair_%d_%d", c, e); sj_set(n, "name", sj_str(nm)); sj_push(tr, sg_i(t.x)); sj_push(tr, sg_i(t.y)); sj_push(tr, sg_i(t.z)); for (int k = 0; k < 4; k++) sj_push(ro, sg_i(q[k])); sj_set(n, "translation", tr); sj_set(n, "rotation", ro);
        if (e + 1 < SG_HL) { StJ *k = sj_new(SJ_ARR); sj_push(k, sg_i(*nn + 1)); sj_set(n, "children", k); } if (!e) sj_push(kids, sg_i(*nn)); sj_push(N, n); sj_push(J, sg_i(*nn)); (*nn)++;
    } }
    const size_t n = (size_t)(nj + SG_HC * SG_HL) * 64, w = sg_bin_put(b, M, n); free(M); StJ *view = sg_view_add(root, w, n, 0);
    sj_set(S, "inverseBindMatrices", sg_acc_add(root, view, 5126, "MAT4", nj + SG_HC * SG_HL, 0, NULL)); H->chain = nj; return 1;
}
static int sg_hair_mat(StJ *root, const SgStyle *st, int soft) {
    StJ *M = (StJ *)sj_get(root, "materials"), *m = sj_new(SJ_OBJ), *p = sj_new(SJ_OBJ), *c = sj_new(SJ_ARR); float o[3];
    sg_hair_lin(st, o);
    if (st->ph < 0) { const VwV3 g = sg_hair_rgb(st); for (int k = 0; k < 3; k++) o[k] = powf((&g.x)[k], 2.2f) * 1.45f; }      /* grisalho e branco nao amarelam */
    for (int k = 0; k < 3; k++) sj_push(c, sg_i(o[k])); sj_push(c, sg_i(1));
    sj_set(p, "baseColorFactor", c); sj_set(p, "metallicFactor", sg_i(0)); sj_set(p, "roughnessFactor", sg_i(.62)); sj_set(m, "name", sj_str("hair")); sj_set(m, "pbrMetallicRoughness", p); sj_set(m, "doubleSided", sj_bool(1)); if (soft) sj_set(m, "alphaMode", sj_str("BLEND")); const long i = sj_len(M); sj_push(M, m); return (int)i;
}
/* tira um pedaco do meio dos dados: a textura que sera trocada nao fica de peso morto. 0 = outro pedaco usa os mesmos bytes, e ela fica */
static int sg_bin_cut(StJ *root, SgBuf *b, StJ *view) {
    const double at = sj_d(view, "byteOffset", 0), n = sj_d(view, "byteLength", 0); const size_t cut = (size_t)n & ~(size_t)3; if (n < 4 || at + n > (double)b->n || (size_t)at & 3) return 0;
    for (StJ *v = ((StJ *)sj_get(root, "bufferViews"))->kid; v; v = v->next) if (v != view) { const double o = sj_d(v, "byteOffset", 0); if (o < at + n && o + sj_d(v, "byteLength", 0) > at) return 0; }
    memmove(b->d + (size_t)at, b->d + (size_t)at + cut, b->n - (size_t)at - cut); b->n -= cut; for (StJ *v = ((StJ *)sj_get(root, "bufferViews"))->kid; v; v = v->next) if (sj_d(v, "byteOffset", 0) > at) sj_set(v, "byteOffset", sg_i(sj_d(v, "byteOffset", 0) - (double)cut)); sj_set(view, "byteLength", sg_i(4)); return 1;
}
/* a pele pintada (paint.c) toma o lugar da textura de cor da pele */
static int sg_bake_skin(StJ *root, SgBuf *b, const SgShot *s, const char *tmp) {
    int w, h, mi = -1; for (int t = 0; t < s->c.all.nt && mi < 0; t++) { const int k = s->c.g.tri[s->c.tri[t]].inst; if (s->c.cls[k] == SG_C_SKIN && s->c.all.p[s->c.all.ix[t * 3L]].y > s->c.head.c.y) mi = s->c.s.prim[s->c.g.inst[k].prim].mat; } StJ *M = mi < 0 ? NULL : (StJ *)sj_at(sj_get(root, "materials"), mi); const StJ *p = M ? sj_get(M, "pbrMetallicRoughness") : NULL, *bt = p ? sj_get(p, "baseColorTexture") : NULL; StJ *T = bt ? (StJ *)sj_at(sj_get(root, "textures"), (long)sj_d(bt, "index", -1)) : NULL, *I = T ? (StJ *)sj_at(sj_get(root, "images"), (long)sj_d(T, "source", -1)) : NULL, *V = I && sj_get(I, "bufferView") ? (StJ *)sj_at(sj_get(root, "bufferViews"), (long)sj_d(I, "bufferView", -1)) : NULL; if (!V) return 0;
    uint8_t *px = sg_paint(s, 0, &w, &h); if (!px) return 0; size_t n = 0; const int ok = sg_paint_save(tmp, px, w, h); free(px); char *f = ok ? stu_slurp(tmp, &n) : NULL; remove(tmp); if (!f) return 0;
    sg_bin_cut(root, b, V); const size_t at = sg_bin_put(b, f, n); free(f); sj_set(I, "bufferView", sg_view_add(root, at, n, 0)); sj_set(I, "mimeType", sj_str("image/png")); return 1;
}
static int sg_bake(const SgOpt *o) {      /* 0 = feito */
    size_t n = 0; char *f = stu_slurp(o->bake, &n), er[200] = ""; const char *why = NULL; uint32_t H[5]; StJ *root = NULL; SgBuf b = {0}; SgShot s; int have = 0, rc = 1, painted = 0;
    if (!f || n < 28 || memcmp(f, "glTF", 4)) { why = "it is not a .glb"; goto end; }
    memcpy(H, f, 20); if (H[3] > n - 28 || H[4] != 0x4E4F534Au) { why = "it is not a .glb"; goto end; }
    if (!(root = sj_parse(f + 20, H[3], er, sizeof er))) { why = er; goto end; }
    StJ *N = (StJ *)sj_get(root, "nodes"), *S = (StJ *)sj_get(root, "skins"), *M = (StJ *)sj_get(root, "meshes"); StJ *J = S && S->kid ? (StJ *)sj_get(S->kid, "joints") : NULL; if (!N || !J || !M || !sj_get(root, "materials")) { why = "it has no skeleton"; goto end; }
    for (const StJ *m = M->kid; m; m = m->next) if (!strcmp(sj_s(m, "name", ""), "hair")) { rc = 0; goto end; }      /* ja tem */
    SgHold K = {&s.c.head, {-1, -1}, 0, 0, 0, {{{0, 0, 0}}}}, F; int nn = 0, up[1024], at[1024], head = -1; for (int i = 0; i < 1024; i++) up[i] = at[i] = -1;
    { int k = 0; for (const StJ *j = J->kid; j; j = j->next, k++) { const int v = (int)j->n; if (v >= 0 && v < 1024) at[v] = k; } }
    for (const StJ *x = N->kid; x; x = x->next, nn++) { const StJ *kd = sj_get(x, "children"); for (const StJ *c = kd ? kd->kid : NULL; c; c = c->next) if (c->n >= 0 && c->n < 1024) up[(int)c->n] = nn; if (nn < 1024 && at[nn] >= 0 && !strcasecmp(sj_s(x, "name", ""), "head")) head = nn; }
    if (head < 0 || at[head] > 255) { why = "it has no joint named Head"; goto end; }
    K.j[0] = K.j[1] = at[head]; { int t = up[head]; if (t >= 0 && up[t] >= 0 && up[t] < 1024 && at[up[t]] >= 0) t = up[t]; if (t >= 0 && t < 1024 && at[t] >= 0 && at[t] < 256) K.j[1] = at[t]; }      /* cabeca, pescoco, tronco */
    if (!(have = sg_shot_make(&s, o))) { why = "the person or the hair cannot be read"; goto end; }
    memcpy(H, f + 20 + H[3], 8); const size_t bin = 28 + ((uint32_t *)f)[3]; if (H[1] != 0x004E4942u || bin + H[0] > n) { why = "it has no data"; goto end; }
    b.cap = (size_t)H[0] + (64u << 20); b.d = xalloc(b.cap, 1); sg_bin_put(&b, f + bin, H[0]);
    { char tp[4600]; snprintf(tp, sizeof tp, "%s.skin.png", o->bake); painted = sg_bake_skin(root, &b, &s, tp); }
    StJ *P = sj_new(SJ_ARR); const VwV3 hc = s.c.head.c, far_ = vw_v3(.3f, .4f, .3f); const int bald = !strcmp(s.g[0].st.name, "none"); int lines = 0, tris = 0; SgSkin sk; sg_skin_make(&sk, &s.c);
    F = K; if (!bald && sg_chains(&F, &s.g[0], &s.sdf) && !sg_bones(root, &b, &F, head, &nn)) F.chain = 0;
    for (int i = 0; i < s.ng; i++) {
        if (!i && bald) continue; SgPart a = {0}; const int beard = i && sg_is_beard(&s.g[i].st), lash = i && !beard && fabsf(s.g[i].st.len - .010f) < 1e-5f, stub = beard && s.g[i].st.len < .005f; SgStyle st = s.g[i].st; if (lash) st = sg_lash_tint(&st, &s.g[0].st); const int mat = sg_hair_mat(root, &st, i && (!beard || stub));
        if (!i) { SgHair h; sg_hair_build(&h, &s.g[0], &s.sdf, &s.f, vw3_sub(hc, far_), vw3_add(hc, far_), o->deep, NULL, NULL, 0); float *hide = NULL; for (int k = 1; k < s.ng && painted && !hide; k++) if (sg_is_beard(&s.g[k].st)) hide = sg_beard_cover(&s.c, &s.g[k]); sg_part_core(&a, &F, &s.c, &h.mass, painted ? .65f : .45f, hide); free(hide); tris += a.ni / 3; sg_prim(root, P, &b, &a, 4, mat); sg_part_free(&a); sg_hair_free(&h); }
        else if (beard && s.g[i].st.len > (painted ? .03f : .012f)) {      /* com a pele pintada o miolo rente so apareceria em manchas entre os fios.
             * a barba que sai da pele tem miolo proprio; a comprida, tambem o do volume que cai do queixo. Na curta basta a pele pintada */
            if (!painted) sg_part_beard(&a, &K, &s.c, &s.g[i]); if (s.g[i].st.len > .03f) { SgHair h; sg_hair_build(&h, &s.g[i], NULL, &s.f, vw3_sub(hc, far_), vw3_add(hc, far_), 3.f, NULL, NULL, 0); const uint32_t v0 = (uint32_t)a.nv; uint8_t *near_ = xalloc((size_t)h.mass.nv + 1, 1);
                for (int v = 0; v < h.mass.nv; v++) { float x, y; VwV3 q, m; near_[v] = sg_skin_at(&sk, h.mass.p[v], &x, &y, &q, &m) >= 0 && vw3_len(vw3_sub(h.mass.p[v], q)) < .006f; sg_part_v(&a, &K, vw3_sub(h.mass.p[v], vw3_mul(h.mass.n[v], .0025f)), h.mass.n[v], .50f + .16f * sg_rnd(sg_hash((uint32_t)v), 3)); }
                for (int t = 0; t < h.mass.nt; t++) { const int *x = (const int *)h.mass.ix + t * 3L; if (painted && (near_[x[0]] || near_[x[1]] || near_[x[2]])) continue; for (int e = 0; e < 3; e++) sg_part_i(&a, v0 + (uint32_t)x[e]); }      /* rente a pele basta a pintura: ali o volume so aparecia em cacos lisos entre os fios */
                free(near_); sg_hair_free(&h); }
            tris += a.ni / 3; sg_prim(root, P, &b, &a, 4, mat); sg_part_free(&a);
        }
        sg_part_hair(&a, i ? &K : &F, &s.g[i], i ? NULL : &s.sdf, !i ? o->bake_n : beard ? 24000 : 6000, lash ? .42f : stub ? .45f : i && !beard ? .55f : 1, lash ? .08f : stub ? .30f : i && !beard ? .20f : 1, beard ? &sk : NULL); lines += a.ni / 2; sg_prim(root, P, &b, &a, 1, mat); sg_part_free(&a);
    }
    sg_skin_free(&sk); StJ *m = sj_new(SJ_OBJ), *x = sj_new(SJ_OBJ); const long mi = sj_len(M); sj_set(m, "name", sj_str("hair")); sj_set(m, "primitives", P); sj_push(M, m); sj_set(x, "name", sj_str("hair")); sj_set(x, "mesh", sg_i((double)mi)); sj_set(x, "skin", sg_i(0)); sj_push(N, x);
    { StJ *sc = (StJ *)sj_get(root, "scenes"); const int k = (int)sj_d(root, "scene", 0); sc = sc ? sc->kid : NULL; for (int i = 0; sc && i < k; i++) sc = sc->next; StJ *l = sc ? (StJ *)sj_get(sc, "nodes") : NULL; if (!l) { why = "it has no scene"; goto end; } sj_push(l, sg_i(nn)); }
    { StJ *B = (StJ *)sj_get(root, "buffers"); while (b.n & 3) b.d[b.n++] = 0; if (B && B->kid) sj_set(B->kid, "byteLength", sg_i((double)b.n)); }
    StB t = {0}; sj_write(&t, root, 0); while (t.n & 3) sb_s(&t, " ");
    char tmp[4600]; snprintf(tmp, sizeof tmp, "%s.new", o->bake); FILE *w = fopen(tmp, "wb"); const uint32_t A[5] = {0x46546C67u, 2, (uint32_t)(28 + t.n + b.n), (uint32_t)t.n, 0x4E4F534Au}, C[2] = {(uint32_t)b.n, 0x004E4942u};
    int ok = w && fwrite(A, 20, 1, w) == 1 && fwrite(t.p, t.n, 1, w) == 1 && fwrite(C, 8, 1, w) == 1 && fwrite(b.d, b.n, 1, w) == 1; if (w && fclose(w)) ok = 0; free(t.p); if (!ok || rename(tmp, o->bake)) { remove(tmp); why = "it cannot be written"; goto end; }
    printf("hair in %s: %d lines over %d triangles%s\n", o->bake, lines, tris, F.chain ? ", with bones that swing" : ""); rc = 0;
end:
    if (why) fprintf(stderr, "error: the hair did not go into %s: %s\n", o->bake, why);
    if (have) sg_shot_free(&s); sj_free(root); free(b.d); free(f); return rc;
}
