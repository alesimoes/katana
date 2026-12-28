/* ---------- studio/tech/displace.c: microrrelevo por deslocamento (docs/studio/techniques.md) ----------
 * A malha e dividida so onde a aresta ainda e grande (no mundo ou em pixels da camera) e cada ponto anda pela normal o que a altura manda:
 * o relevo aparece no contorno, na sombra e no contato, coisa que um mapa de normais nao da. Cada aresta decide sozinha se parte,
 * entao os dois lados sempre concordam e nao ha fresta; emendas de uv e quinas duras usam a mesma altura e a mesma direcao. */
typedef struct { TqV p, n; float uv[2]; } TqAt;      /* onde se pergunta a altura: ponto antes de mover, normal lisa, uv */
typedef float (*TqHeight)(void *ctx, const TqAt *a);      /* altura em metros, para fora */
typedef struct { float edge; const TqCam *cam; float px; long max_tris; int round; } TqDispOpt;      /* aresta alvo em metros; com cam, tambem px pixels (vale a maior); round 1: arredonda malha grossa (Boubekeur e Alexa 2008) */
typedef struct { long tris; float edge, lo, hi; int full; } TqDispGot;      /* maior aresta que ficou, alturas, 1 = parou no teto de triangulos */

typedef struct { uint64_t *k; int *v; size_t cap, n; } TqEdges;
static void tq_edges_init(TqEdges *e, size_t n) { e->cap = 64; while (e->cap < n * 2) e->cap *= 2; e->k = xalloc(e->cap, 8); e->v = xalloc(e->cap, 4); e->n = 0; }
static int *tq_edge(TqEdges *e, int a, int b, int *isnew) { const uint64_t k = (uint64_t)(uint32_t)(a < b ? a : b) << 32 | (uint32_t)((a < b ? b : a) + 1); size_t h = (size_t)(k * 0x9E3779B97F4A7C15ull >> 20) & (e->cap - 1); while (e->k[h] && e->k[h] != k) h = (h + 1) & (e->cap - 1); *isnew = !e->k[h]; e->k[h] = k; return &e->v[h]; }
static int tq_long(const TqDispOpt *o, TqV a, TqV b, TqV na, TqV nb) {
    float t = o->edge; const TqV d = tq_sub(a, b); const float l = tq_len(d);
    if (o->cam) { const TqCam *c = o->cam; const TqV m = tq_sub(tq_mul(tq_add(a, b), .5f), c->eye); const float z = tq_dot(m, c->F), D = fmaxf(tq_len(m), .001f);
        /* quanto a aresta (com folga para o relevo e a sombra ao lado) fica fora do quadro, em unidades de meio quadro: la fora basta malha grossa */
        const float hx = c->w * .5f / c->k, hy = c->h * .5f / c->k, zz = fmaxf(z, .001f), out = fmaxf((fabsf(tq_dot(m, c->R)) - l) / (hx * zz), (fabsf(tq_dot(m, c->U)) - l) / (hy * zz)); t = fmaxf(t, o->px * D / c->k * (z + l < 0 ? 24 : 1 + 23 * tq_step(1.04f, 1.35f, out)) * (fminf(tq_dot(na, m), tq_dot(nb, m)) > .25f * D ? 8 : 1));      /* o avesso tambem fica grosso */ }
    return l > t;
}
typedef struct { TqHeight h; void *c; const TqMesh *m; const TqV *dir; float *out; } TqDispJob;
static void tq_disp_job(void *v, int b) { TqDispJob *J = v; for (int i = b * 1024; i < (b + 1) * 1024 && i < J->m->nv; i++) { const TqAt a = {J->m->p[i], J->dir[i], {J->m->uv[i][0], J->m->uv[i][1]}}; const float h = J->h(J->c, &a); J->out[i] = h > -1e3f && h < 1e3f ? h : 0; } }
static int tq_displace(const TqMesh *in, TqHeight h, void *ctx, const TqDispOpt *o, TqMesh *out, TqDispGot *got) {
    TqMesh m = {0}; tq_mesh_add(&m, in, -1); const long cap = o->max_tris > 0 ? o->max_tris : 16000000; TqDispGot g = {0}; if (o->edge <= 0 && !o->cam) { tq_mesh_free(&m); return 0; }
    int *id = tq_weld(&m); TqV *dir = xalloc((size_t)m.nv, sizeof(TqV)); uint8_t *soft = xalloc((size_t)m.nv, 1);
    for (int i = 0; i < m.nv; i++) dir[id[i]] = tq_add(dir[id[i]], m.n[i]);
    for (int i = 0; i < m.nv; i++) if (id[i] == i) { dir[i] = tq_norm(dir[i]); soft[i] = (uint8_t)o->round; }
    for (int i = 0; i < m.nv; i++) if (tq_dot(m.n[i], dir[id[i]]) < .75f) soft[id[i]] = 0;
    for (int i = 0; i < m.nv; i++) { dir[i] = dir[id[i]]; soft[i] = soft[id[i]]; }
    free(id);
    for (int pass = 0; pass < 24; pass++) {
        TqEdges E; tq_edges_init(&E, (size_t)m.nt * 3 / 2 + 16); int nv = m.nv, vcap = m.nv; long nt = 0; int (*mid)[3] = xalloc((size_t)m.nt, sizeof *mid);
        for (int f = 0; f < m.nt; f++) { int c = 1; for (int k = 0; k < 3; k++) { const int a = m.t[f][k], b = m.t[f][(k + 1) % 3]; int nw; int *v = tq_edge(&E, a, b, &nw); if (nw) *v = tq_long(o, m.p[a], m.p[b], dir[a], dir[b]) ? nv++ : -1; mid[f][k] = *v; c += *v >= 0; } nt += c; }
        free(E.k); if (nv == m.nv || nt > cap) { free(mid); free(E.v); g.full = nv != m.nv; break; }
        (void)vcap; m.p = tq_grow(m.p, (size_t)nv, sizeof(TqV)); m.n = tq_grow(m.n, (size_t)nv, sizeof(TqV)); m.uv = tq_grow(m.uv, (size_t)nv, sizeof *m.uv); m.k = tq_grow(m.k, (size_t)nv, 4); dir = tq_grow(dir, (size_t)nv, sizeof(TqV)); soft = tq_grow(soft, (size_t)nv, 1); int (*t)[3] = xalloc((size_t)nt, sizeof *t); uint16_t *mt = xalloc((size_t)nt, 2); long n = 0;
        for (int f = 0; f < m.nt; f++) {
            const int *q = m.t[f], *e = mid[f];
            for (int k = 0; k < 3; k++) if (e[k] >= 0) { int a = q[k], b = q[(k + 1) % 3]; const int v = e[k]; const TqV A = m.p[a], B = m.p[b]; if (A.x > B.x || (A.x == B.x && (A.y > B.y || (A.y == B.y && A.z > B.z)))) { a = b; b = q[k]; }      /* a mesma ordem nos dois lados: a mesma conta, bit a bit */
                const TqV c = tq_mul(tq_add(m.p[a], m.p[b]), .5f); TqV w = {0}; const int bend = tq_dot(dir[a], dir[b]) > .90f;      /* virada forte entre dois pontos e quina do desenho, nao curva */
                if (soft[a] && bend) w = tq_mul(dir[a], tq_dot(tq_sub(m.p[a], c), dir[a])); if (soft[b] && bend) w = tq_add(w, tq_mul(dir[b], tq_dot(tq_sub(m.p[b], c), dir[b]))); m.p[v] = tq_mad(c, w, .375f); m.n[v] = tq_norm(tq_add(m.n[a], m.n[b])); dir[v] = tq_norm(tq_add(dir[a], dir[b])); soft[v] = soft[a] && soft[b]; m.k[v] = .5f * (m.k[a] + m.k[b]); for (int j = 0; j < 2; j++) m.uv[v][j] = .5f * (m.uv[a][j] + m.uv[b][j]); }
            const int cnt = (e[0] >= 0) + (e[1] >= 0) + (e[2] >= 0); int r[4][3], nr = 0;
#define TQ_T(a, b, c) do { r[nr][0] = a; r[nr][1] = b; r[nr++][2] = c; } while (0)
            if (cnt == 0) TQ_T(q[0], q[1], q[2]);
            else if (cnt == 3) { TQ_T(q[0], e[0], e[2]); TQ_T(e[0], q[1], e[1]); TQ_T(e[2], e[1], q[2]); TQ_T(e[0], e[1], e[2]); }
            else if (cnt == 1) { const int k = e[0] >= 0 ? 0 : e[1] >= 0 ? 1 : 2; TQ_T(q[k], e[k], q[(k + 2) % 3]); TQ_T(e[k], q[(k + 1) % 3], q[(k + 2) % 3]); }
            else { const int k = e[0] < 0 ? 0 : e[1] < 0 ? 1 : 2, A = q[k], B = q[(k + 1) % 3], C = q[(k + 2) % 3], bc = e[(k + 1) % 3], ca = e[(k + 2) % 3]; TQ_T(ca, bc, C); if (tq_len(tq_sub(m.p[A], m.p[bc])) < tq_len(tq_sub(m.p[B], m.p[ca]))) { TQ_T(A, B, bc); TQ_T(A, bc, ca); } else { TQ_T(A, B, ca); TQ_T(B, bc, ca); } }
            for (int k = 0; k < nr; k++) { memcpy(t[n], r[k], 12); mt[n++] = m.m[f]; }
        }
        free(m.t); free(m.m); free(mid); free(E.v); m.t = t; m.m = mt; m.nt = (int)n; m.nv = nv;
    }
    float *hh = xalloc((size_t)m.nv, 4), *w = xalloc((size_t)m.nv, 4); TqDispJob J = {h, ctx, &m, dir, hh}; tq_par((m.nv + 1023) / 1024, tq_disp_job, &J); id = tq_weld(&m); g.lo = 1e9f; g.hi = -1e9f;
    for (int i = 0; i < m.nv; i++) if (id[i] != i) hh[id[i]] += hh[i], w[id[i]]++; else w[i]++;
    for (int i = 0; i < m.nv; i++) { const float x = hh[id[i]] / w[id[i]]; if (id[i] == i) { hh[i] = x; w[i] = 1; } }      /* o primeiro do grupo vem antes dos outros */
    for (int i = 0; i < m.nv; i++) { const float x = hh[id[i]]; m.p[i] = tq_mad(m.p[i], dir[i], x); g.lo = fminf(g.lo, x); g.hi = fmaxf(g.hi, x); }
    for (int f = 0; f < m.nt; f++) for (int k = 0; k < 3; k++) g.edge = fmaxf(g.edge, tq_len(tq_sub(m.p[m.t[f][k]], m.p[m.t[f][(k + 1) % 3]])));
    if (g.lo != 0 || g.hi != 0) tq_mesh_normals(&m, 180);
    free(hh); free(w); free(id); free(dir); free(soft); g.tris = m.nt; *out = m; if (got) *got = g; return 1;
}

/* so divide, sem relevo (arredonda onde as normais sao lisas): malha grossa ganha pontos para medir quinas (tq_mesh_curve) ou para dobrar */
static float tq_flat(void *c, const TqAt *a) { (void)c; (void)a; return 0; }
static void tq_mesh_refine(TqMesh *m, float edge, long max_tris) {
    TqDispOpt o = {.edge = edge, .max_tris = max_tris, .round = 1}; TqMesh d; const TqMesh src = *m; if (!tq_displace(&src, tq_flat, NULL, &o, &d, NULL)) return; tq_mesh_free(m); *m = d;
}

/* ---- superficie lisa (Loop 1987) e espessura com borda redonda ---- */
static void tq_loop(TqMesh *m) {
    int *id = tq_weld(m); TqEdges E; tq_edges_init(&E, (size_t)m->nt * 3 / 2 + 16); typedef struct { int a, b, o0, o1, n; } Ed; Ed *ed = xalloc((size_t)m->nt * 3, sizeof *ed); int ne = 0; int (*te)[3] = xalloc((size_t)m->nt, sizeof *te);
    for (int f = 0; f < m->nt; f++) for (int k = 0; k < 3; k++) { const int a = id[m->t[f][k]], b = id[m->t[f][(k + 1) % 3]], o = id[m->t[f][(k + 2) % 3]]; int nw; int *v = tq_edge(&E, a, b, &nw); if (nw) { *v = ne; ed[ne++] = (Ed){a, b, o, -1, 1}; } else { ed[*v].o1 = o; ed[*v].n++; } te[f][k] = *v; }
    TqV *ep = xalloc((size_t)ne, sizeof(TqV)), *np = xalloc((size_t)m->nv, sizeof(TqV)), *sum = xalloc((size_t)m->nv, sizeof(TqV)), *bs = xalloc((size_t)m->nv, sizeof(TqV)); int *val = xalloc((size_t)m->nv, 4), *bv = xalloc((size_t)m->nv, 4);
    for (int e = 0; e < ne; e++) { const Ed *q = &ed[e]; const TqV a = m->p[q->a], b = m->p[q->b]; ep[e] = q->n == 2 ? tq_add(tq_mul(tq_add(a, b), .375f), tq_mul(tq_add(m->p[q->o0], m->p[q->o1]), .125f)) : tq_mul(tq_add(a, b), .5f); sum[q->a] = tq_add(sum[q->a], b); val[q->a]++; sum[q->b] = tq_add(sum[q->b], a); val[q->b]++; if (q->n != 2) { bs[q->a] = tq_add(bs[q->a], b); bv[q->a]++; bs[q->b] = tq_add(bs[q->b], a); bv[q->b]++; } }
    for (int i = 0; i < m->nv; i++) { const int n = val[i]; if (id[i] != i) np[i] = np[id[i]]; else if (bv[i] == 2) np[i] = tq_add(tq_mul(m->p[i], .75f), tq_mul(bs[i], .125f)); else if (bv[i] || !n) np[i] = m->p[i]; else { const float c = .375f + .25f * cosf(2 * TQ_PI / n), be = (.625f - c * c) / n; np[i] = tq_add(tq_mul(m->p[i], 1 - n * be), tq_mul(sum[i], be)); } }
    /* a uv segue a mesma regra dos pontos, senao o desenho entorta onde a malha e irregular; com emenda ela fica linear */
    int seam = 0; for (int i = 0; i < m->nv; i++) seam |= id[i] != i; float (*eu)[2] = xalloc((size_t)ne, sizeof *eu), (*nu)[2] = xalloc((size_t)m->nv, sizeof *nu); memcpy(nu, m->uv, (size_t)m->nv * sizeof *nu);
    if (!seam) for (int j = 0; j < 2; j++) { float *su = xalloc((size_t)m->nv, 4), *bu = xalloc((size_t)m->nv, 4); for (int e = 0; e < ne; e++) { const Ed *q = &ed[e]; const float a = m->uv[q->a][j], b = m->uv[q->b][j]; eu[e][j] = q->n == 2 ? .375f * (a + b) + .125f * (m->uv[q->o0][j] + m->uv[q->o1][j]) : .5f * (a + b); su[q->a] += b; su[q->b] += a; if (q->n != 2) bu[q->a] += b, bu[q->b] += a; }
        for (int i = 0; i < m->nv; i++) { const int n = val[i]; const float u = m->uv[i][j]; if (bv[i] == 2) nu[i][j] = .75f * u + .125f * bu[i]; else if (!bv[i] && n) { const float c = .375f + .25f * cosf(2 * TQ_PI / n), be = (.625f - c * c) / n; nu[i][j] = u * (1 - n * be) + be * su[i]; } } free(su); free(bu); }
    /* pontos novos: um por aresta e por par de uvs (emenda continua emenda) */
    TqEdges U; tq_edges_init(&U, (size_t)m->nt * 3 / 2 + 16); TqMesh o; tq_mesh_alloc(&o, m->nv + m->nt * 3, m->nt * 4); int nv = m->nv; memcpy(o.p, np, (size_t)m->nv * sizeof(TqV)); memcpy(o.uv, nu, (size_t)m->nv * sizeof *m->uv); if (m->m) o.m = xalloc((size_t)o.nt, 2);
    for (int f = 0; f < m->nt; f++) { int e[3]; for (int k = 0; k < 3; k++) { const int a = m->t[f][k], b = m->t[f][(k + 1) % 3]; int nw; int *v = tq_edge(&U, a, b, &nw); if (nw) { *v = nv; o.p[nv] = ep[te[f][k]]; for (int j = 0; j < 2; j++) o.uv[nv][j] = seam ? .5f * (m->uv[a][j] + m->uv[b][j]) : eu[te[f][k]][j]; nv++; } e[k] = *v; } const int *t = m->t[f], q[4][3] = {{t[0], e[0], e[2]}, {e[0], t[1], e[1]}, {e[2], e[1], t[2]}, {e[0], e[1], e[2]}}; memcpy(o.t[4 * f], q, sizeof q); if (m->m) for (int k = 0; k < 4; k++) o.m[4 * f + k] = m->m[f]; }
    o.nv = nv; free(id); free(E.k); free(E.v); free(U.k); free(U.v); free(ed); free(te); free(ep); free(np); free(sum); free(bs); free(val); free(bv); free(eu); free(nu); tq_mesh_free(m); *m = o; tq_mesh_normals(m, 180);
}
/* folha -> solido: duas faces a thick uma da outra e meia volta na borda */
static void tq_shell(const TqMesh *in, float thick, TqMesh *o) {
    enum { K = 6 }; int *id = tq_weld(in); TqEdges E; tq_edges_init(&E, (size_t)in->nt * 3 / 2 + 16); int *cnt = xalloc((size_t)in->nt * 3, 4), (*te)[3] = xalloc((size_t)in->nt, sizeof *te), ne = 0, nb = 0; const float h = thick / 2;
    for (int f = 0; f < in->nt; f++) for (int k = 0; k < 3; k++) { int nw; int *v = tq_edge(&E, id[in->t[f][k]], id[in->t[f][(k + 1) % 3]], &nw); if (nw) *v = ne++; cnt[*v]++; te[f][k] = *v; }
    TqV *od = xalloc((size_t)in->nv, sizeof(TqV)); for (int f = 0; f < in->nt; f++) for (int k = 0; k < 3; k++) if (cnt[te[f][k]] == 1) { nb++; const int a = id[in->t[f][k]], b = id[in->t[f][(k + 1) % 3]]; const TqV t = tq_norm(tq_sub(in->p[b], in->p[a])); od[a] = tq_add(od[a], tq_cross(t, in->n[a])); od[b] = tq_add(od[b], tq_cross(t, in->n[b])); }
    tq_mesh_alloc(o, 2 * in->nv + nb * 2 * (K + 1), 2 * in->nt + nb * 2 * K); int v = 2 * in->nv, t = 2 * in->nt; for (int i = 0; i < in->nv; i++) for (int s = 0; s < 2; s++) { const int j = i + s * in->nv; o->p[j] = tq_mad(in->p[i], in->n[i], s ? -h : h); o->n[j] = tq_mul(in->n[i], s ? -1 : 1); memcpy(o->uv[j], in->uv[i], 8); }
    for (int f = 0; f < in->nt; f++) for (int k = 0; k < 3; k++) { o->t[f][k] = in->t[f][k]; o->t[in->nt + f][k] = in->t[f][2 - k] + in->nv; }
    for (int f = 0; f < in->nt; f++) for (int k = 0; k < 3; k++) if (cnt[te[f][k]] == 1) {
        const int e[2] = {in->t[f][k], in->t[f][(k + 1) % 3]}, v0 = v; for (int s = 0; s < 2; s++) { const TqV d = tq_norm(od[id[e[s]]]), n = in->n[e[s]]; for (int q = 0; q <= K; q++, v++) { const float a = TQ_PI * q / K; const TqV r = q == 0 ? n : q == K ? tq_mul(n, -1) : tq_add(tq_mul(n, cosf(a)), tq_mul(d, sinf(a))); o->n[v] = tq_norm(r); o->p[v] = q == 0 ? o->p[e[s]] : q == K ? o->p[e[s] + in->nv] : tq_mad(in->p[e[s]], r, h); memcpy(o->uv[v], in->uv[e[s]], 8); } }
        for (int q = 0; q < K; q++) { const int a = v0 + q, b = a + 1, c = a + K + 1, d = c + 1, w[2][3] = {{a, b, c}, {b, d, c}}; memcpy(o->t[t], w, sizeof w); t += 2; } }
    free(id); free(E.k); free(E.v); free(cnt); free(te); free(od);
}
/* ======== alturas prontas ======== */
typedef struct TqRelief TqRelief;
struct TqRelief { const char *name, *help; float amp, scale; float (*f3)(const TqRelief *, TqV); float (*f2)(const TqRelief *, float, float); float uv_m[2]; const TqTex *img; };      /* amp: metros; scale: tamanho do desenho em metros; uv_m: metros por unidade de uv (0: projeta por 3 lados) */
static float tq_yarn(const TqRelief *r, float a, float b, int warp) {      /* altura de um fio: a atravessa o fio, b corre ao longo dele; em periodos */
    const float i = floorf(a), d = (a - i - .5f) * 2 / .92f, j = floorf(b - .5f), t = b - .5f - j; const int I = (int)i, J = (int)j, tw = r->name[0] == 't'; float s[2];
    for (int k = 0; k < 2; k++) { const int x = warp ? I : J + k, y = warp ? J + k : I, q = tw ? ((((x + y) % 4) + 4) % 4) < 2 : ((x + y) & 1); s[k] = (q == warp) ? 1.f : -1.f; }
    const float c = s[0] + (s[1] - s[0]) * (.5f - .5f * cosf(TQ_PI * t)), e = 1 - d * d; if (e <= 0) return -2; const float ply = .5f + .5f * cosf(2 * TQ_PI * (b * 1.6f + d * .5f + .37f * I)); return .55f * c + .70f * sqrtf(e) + .17f * ply * e + .05f * tq_noise(tq_v(d * 4, b * 3, I * 1.7f + warp * 9));
}
static float tq_r_weave(const TqRelief *r, float x, float y) { const float a = x / r->scale + .06f * tq_noise(tq_v(x / r->scale * .13f, y / r->scale * .13f, 1)), b = y / r->scale + .06f * tq_noise(tq_v(x / r->scale * .13f, y / r->scale * .13f, 5)); return r->amp * .5f * fmaxf(fmaxf(tq_yarn(r, a, b, 1), tq_yarn(r, b, a, 0)), -.75f); }
static float tq_r_knit(const TqRelief *r, float x, float y) {      /* ponto de meia: cada laco mostra duas pernas em V; a fileira de cima sai de dentro da de baixo */
    float h = -1.1f; const float u = x / r->scale, v0 = y / r->scale * 1.3f, c = floorf(u), fu = u - c;
    for (int k = -2; k <= 1; k++) for (int sd = 0; sd < 2; sd++) {
        const float v = v0 - (floorf(v0) + k), t = v / 1.75f; if (t < 0 || t > 1) continue; const float cx = .25f + .235f * tq_step(0, .95f, t) - .02f, X = sd ? 1 - fu : fu, sl = .235f / 1.75f * 1.3f * 6 * t * (1 - t), w = .235f * sqrtf(1 + sl * sl), d = (X - cx) / w, e = 1 - d * d; if (e <= 0) continue;
        const float along = v * 1.9f, ply = .5f + .5f * cosf(2 * TQ_PI * (along + d * .55f)), z = .75f * sqrtf(e) + .62f * sinf(TQ_PI * powf(t, .85f)) - .62f + .16f * ply * e + .035f * tq_noise(tq_v(d * 5, along * 6, c * 7 + k + sd * 3)); if (z > h) h = z;
    }
    return r->amp * .55f * h;
}
static float tq_r_scales(const TqRelief *r, float x, float y) {      /* escamas sobrepostas, em fileiras alternadas */
    const float u = x / r->scale, v = y / r->scale * 1.5f; float best = -.4f; for (int k = 2; k >= -1; k--) { const float row = floorf(v) + k, off = ((int)row & 1) ? .5f : 0, c = floorf(u - off) + off + .5f, du = u - c, dv = v - row; const float ed = dv > .0f ? sqrtf(du * du * 4.2f + powf(fmaxf(dv - .45f, 0), 2) * 1.05f) : 9; if (dv < 0 || ed > 1.03f) continue; const float z = .25f + .55f * dv / 1.6f + .35f * sqrtf(fmaxf(0, 1.06f - ed * ed)) + .06f * expf(-90 * du * du) ; if (z > best) best = z; } return r->amp * best;
}
static float tq_r_hammer(const TqRelief *r, TqV p) { float a, b; const TqV q = tq_mul(p, 1 / r->scale); tq_cell(tq_mad(q, tq_g(1), .25f * tq_noise(tq_mul(q, .7f))), &a, &b, NULL); const float z = b - a, s = tq_step(.30f, 0, z); return r->amp * (a * a * 1.2f * (1 - s) + (.5f * (a * a + b * b) * 1.2f - .10f) * s - .4f + .05f * tq_noise(tq_mul(q, 2.3f))); }
static float tq_r_leather(const TqRelief *r, TqV p) {      /* gomos cheios separados por vincos finos, e dobras compridas de uso */
    const TqV q = tq_mul(p, 1 / r->scale), w = tq_mad(q, tq_v(tq_fbm(tq_mul(q, .8f), 2), tq_fbm(tq_mul(tq_add(q, tq_g(3)), .8f), 2), tq_fbm(tq_mul(tq_add(q, tq_g(7)), .8f), 2)), .9f); float a, b, c, d; tq_cell(w, &a, &b, NULL); tq_cell(tq_mul(w, 2.3f), &c, &d, NULL); const float e = b - a, g = d - c;
    const float fold = 1 - fabsf(tq_noise(tq_v(w.x * .16f, w.y * .05f, w.z * .16f))) * 2; return r->amp * (.80f * tq_step(-.02f, .26f, e) + .30f * e + .22f * tq_step(-.02f, .22f, g) - .8f * tq_step(.86f, 1, fold) + .35f * tq_fbm(tq_mul(q, .3f), 3) + .05f * tq_noise(tq_mul(q, 5)) - .95f);
}
static float tq_r_pores(const TqRelief *r, TqV p) {      /* pele: sulcos finos cruzados que ligam os poros */
    const TqV q = tq_mul(p, 1 / r->scale), w = tq_mad(q, tq_v(tq_noise(q), tq_noise(tq_add(q, tq_g(3))), tq_noise(tq_add(q, tq_g(7)))), .3f); float a, b, c, d; tq_cell(w, &a, &b, NULL); tq_cell(tq_mul(w, 1.9f), &c, &d, NULL); return r->amp * (.75f * tq_step(0, .30f, b - a) + .4f * tq_step(0, .32f, d - c) - .9f * tq_step(.26f, .04f, a) * (.5f + .5f * tq_step(-.2f, .3f, tq_noise(tq_mul(q, .6f)))) + .10f * tq_noise(tq_mul(q, 6)) - .7f);
}
static float tq_r_stone(const TqRelief *r, TqV p) {
    const TqV q = tq_mul(p, 1 / r->scale), w = tq_mad(q, tq_v(tq_fbm(q, 3), tq_fbm(tq_add(q, tq_g(5)), 3), tq_fbm(tq_add(q, tq_g(9)), 3)), .8f); float a, b, s = 0, k = .5f; TqV z = w; for (int i = 0; i < 7; i++) { const float n = 1 - fabsf(tq_noise(z)) * 1.7f; s += k * n * n * (i ? tq_sat(1.4f * s) : 1); z = tq_mad(tq_g(3.7f), z, 2.07f); k *= .52f; }
    tq_cell(tq_mul(w, .8f), &a, &b, NULL); const float cr = tq_step(.055f, 0, b - a) * tq_step(-.1f, .2f, tq_noise(tq_mul(q, .9f))), pit = tq_step(.33f, .52f, tq_noise(tq_mul(q, 9))); return r->amp * (1.1f * s - .55f - .8f * cr - .22f * pit + .03f * tq_noise(tq_mul(q, 45)));
}
static float tq_r_scratch(const TqRelief *r, TqV p) { return -r->amp * tq_scratch(p, 1 / r->scale, 3); }
static float tq_bs(float t, int k) { return (k == 0 ? (1 - t) * (1 - t) * (1 - t) : k == 1 ? 3 * t * t * t - 6 * t * t + 4 : k == 2 ? -3 * t * t * t + 3 * t * t + 3 * t + 1 : t * t * t) / 6; }
static float tq_r_image(const TqRelief *r, float x, float y) {      /* imagem cinza como altura; spline cubica esconde os 256 degraus */
    const TqTex *t = r->img; if (!t || !t->px) return 0; const float u = (x / r->scale - floorf(x / r->scale)) * t->w - .5f, v = (y / r->scale - floorf(y / r->scale)) * t->h - .5f; const int X = (int)floorf(u), Y = (int)floorf(v); float s = 0;
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { const uint8_t *q = t->px + 4 * ((size_t)(((Y + j - 1) % t->h + t->h) % t->h) * t->w + ((X + i - 1) % t->w + t->w) % t->w); s += tq_bs(u - X, i) * tq_bs(v - Y, j) * (.2126f * q[0] + .7152f * q[1] + .0722f * q[2]); } return r->amp * (s / 255 - .5f);
}
static float tq_relief_h(void *c, const TqAt *a) {
    const TqRelief *r = c; if (r->f3) return r->f3(r, a->p); if (r->uv_m[0] > 0) return r->f2(r, a->uv[0] * r->uv_m[0], a->uv[1] * r->uv_m[1]);
    float w[3] = {powf(fabsf(a->n.x), 8), powf(fabsf(a->n.y), 8), powf(fabsf(a->n.z), 8)}, s = w[0] + w[1] + w[2], h = 0; if (w[0] > .01f * s) h += w[0] * r->f2(r, a->p.z, a->p.y); else s -= w[0]; if (w[1] > .01f * s) h += w[1] * r->f2(r, a->p.x, a->p.z); else s -= w[1]; if (w[2] > .01f * s) h += w[2] * r->f2(r, a->p.x, a->p.y); else s -= w[2]; return h / s;
}
static const TqRelief TQ_RELIEFS[] = {
    {"weave", "plain weave, one yarn per scale", 9e-4f, 1.8e-3f, NULL, tq_r_weave}, {"twill", "twill weave (denim, gabardine)", 7e-4f, 1.5e-3f, NULL, tq_r_weave}, {"knit", "knitted loops", 2.6e-3f, 6e-3f, NULL, tq_r_knit},
    {"scales", "overlapping scales", 1.3e-3f, 9e-3f, NULL, tq_r_scales}, {"hammer", "hammered metal", 1.0e-3f, 9e-3f, tq_r_hammer}, {"leather", "leather grain and creases", 4.2e-4f, 2.6e-3f, tq_r_leather}, {"pores", "skin pores and fine lines", 1.6e-4f, 1.5e-3f, tq_r_pores},
    {"stone", "weathered stone with cracks", 6e-3f, 3.2e-2f, tq_r_stone}, {"scratch", "fine scratches", 6e-5f, 3e-3f, tq_r_scratch}, {"image", "a gray picture as height (--image); scale is its width", 2e-3f, 5e-2f, NULL, tq_r_image},
};
static const TqRelief *tq_relief_find(const char *n) { for (size_t i = 0; i < sizeof TQ_RELIEFS / sizeof *TQ_RELIEFS; i++) if (!strcmp(TQ_RELIEFS[i].name, n)) return &TQ_RELIEFS[i]; return NULL; }
/* desenho menor que a malha vira pontos soltos: some aos poucos quando um periodo tem menos de 7 arestas; edge em metros */
static float tq_relief_fit(TqRelief *r, float edge) { const float k = tq_step(2.5f, 7, r->scale / edge); r->amp *= k; return k; }
