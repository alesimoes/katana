/* ---------- studio/tech/cloth.c: tecido simulado (docs/studio/techniques.md) ----------
 * XPBD (Macklin, Muller e Chentanez 2016) com muitos passos pequenos (Macklin et al. 2019) e uma ida e volta por passo. Fio reto quase nao estica, na diagonal cede, dobra pelo angulo entre triangulos (Bridson et al. 2003). Encosta em capsulas,
 * numa malha qualquer (parada ou animada) e em si mesmo, com atrito; o pano tem espessura de verdade na conta e no modelo que sai. */
typedef struct { TqV a, b; float r; TqV va, vb; } TqCapsule;      /* va, vb: velocidade das pontas; a = b: esfera */
typedef struct { float gap, density, stretch, shear, bend, friction, damp; TqV gravity, wind; int substeps, self; } TqClothOpt;      /* gap: distancia entre camadas (m); density kg/m2; stretch e shear: 1/(N/m); bend: N m */
static TqClothOpt tq_cloth_cotton(void) { return (TqClothOpt){.004f, .20f, 2e-7f, 4e-4f, 2.5e-5f, .35f, .6f, {0, -9.81f, 0}, {0}, 20, 1}; }
typedef struct { int i, j; float l, c; } TqLink;
typedef struct { int v[4]; float a, c; } TqFold;      /* v0, v1: pontas soltas; v2, v3: a aresta */
typedef struct { int v, t; float side; } TqTouchVT;
typedef struct {
    TqClothOpt o; TqMesh m; int n; TqV *x, *p, *v; float *w; int *id;      /* m: a malha como veio, m.p acompanha; id: vertice da malha -> particula */
    TqLink *ln; int nl; TqFold *fd; int nf; float *lam; int (*tri)[3]; TqV *rest; TqMesh sm; TqBvh sb; TqTouchVT *vt; int nvt, cvt; TqV *seen;
    TqCapsule cap[64]; int ncap; const TqMesh *body; TqBvh bb; int has_body; TqV *bx, *bn; TqMesh bm; TqV *qpos; float *qsafe; float floor_y; int has_floor; double t; long redo; float move; int *an; float *al;      /* an: ponto preso mais perto pelo pano (-1: nenhum); al: distancia pelo pano ate ele */
} TqCloth;

static int tq_cloth_init(TqCloth *c, const TqMesh *in, const TqClothOpt *o) {      /* a forma dada e a forma de descanso */
    memset(c, 0, sizeof *c); c->o = *o; tq_mesh_add(&c->m, in, -1); int *wd = tq_weld(in), *num = xalloc((size_t)in->nv, 4); c->id = xalloc((size_t)in->nv, 4); for (int i = 0; i < in->nv; i++) { if (wd[i] == i) num[i] = c->n++; c->id[i] = num[wd[i]]; } free(wd); free(num);
    const size_t n = (size_t)c->n; c->x = xalloc(n, sizeof(TqV)); c->p = xalloc(n, sizeof(TqV)); c->v = xalloc(n, sizeof(TqV)); c->w = xalloc(n, 4); c->rest = xalloc(n, sizeof(TqV)); c->seen = xalloc(n, sizeof(TqV)); c->qpos = xalloc(n, sizeof(TqV)); c->qsafe = xalloc(n, 4); c->tri = xalloc((size_t)in->nt, sizeof *c->tri); float (*uv)[2] = xalloc(n, sizeof *uv);
    for (int i = 0; i < in->nv; i++) { c->x[c->id[i]] = c->rest[c->id[i]] = in->p[i]; memcpy(uv[c->id[i]], in->uv[i], 8); }
    TqEdges E; tq_edges_init(&E, (size_t)in->nt * 3 / 2 + 16); int (*op)[2] = xalloc((size_t)in->nt * 3, sizeof *op); c->ln = xalloc((size_t)in->nt * 3, sizeof *c->ln); c->fd = xalloc((size_t)in->nt * 3, sizeof *c->fd); int bad = 0;
    for (int f = 0; f < in->nt; f++) {
        int *t = c->tri[f]; for (int k = 0; k < 3; k++) t[k] = c->id[in->t[f][k]]; const float A = .5f * tq_len(tq_cross(tq_sub(c->x[t[1]], c->x[t[0]]), tq_sub(c->x[t[2]], c->x[t[0]]))); for (int k = 0; k < 3; k++) c->w[t[k]] += A * o->density / 3;
        for (int k = 0; k < 3; k++) {
            const int a = t[k], b = t[(k + 1) % 3], q = t[(k + 2) % 3]; int nw; if (a == b) continue; int *v = tq_edge(&E, a, b, &nw);
            if (nw) { *v = c->nl; const float l = tq_len(tq_sub(c->x[a], c->x[b])); float du = fabsf(uv[a][0] - uv[b][0]), dv = fabsf(uv[a][1] - uv[b][1]); const float s = du + dv > 1e-9f ? 2 * fminf(du, dv) / (du + dv) : 0; c->ln[c->nl] = (TqLink){a, b, l, tq_lerp(o->stretch, o->shear, s * s)}; op[c->nl][0] = q; op[c->nl++][1] = -1; }
            else if (op[*v][1] < 0) op[*v][1] = q; else bad++;
        }
    }
    for (int e = 0; e < c->nl; e++) if (op[e][1] >= 0) { const int a = op[e][0], b = op[e][1], i = c->ln[e].i, j = c->ln[e].j; const TqV E1 = tq_sub(c->x[j], c->x[i]), N1 = tq_cross(tq_sub(c->x[a], c->x[i]), tq_sub(c->x[a], c->x[j])), N2 = tq_cross(tq_sub(c->x[b], c->x[j]), tq_sub(c->x[b], c->x[i])); const float l = tq_len(E1), A = .5f * (tq_len(N1) + tq_len(N2)); if (A < 1e-14f || l < 1e-9f) continue; const TqV n1 = tq_norm(N1), n2 = tq_norm(N2); c->fd[c->nf++] = (TqFold){{a, b, i, j}, atan2f(tq_dot(tq_cross(n1, n2), E1) / l, tq_dot(n1, n2)), A / (3 * l * l * fmaxf(o->bend, 1e-9f))}; }
    for (int i = 0; i < c->n; i++) c->w[i] = c->w[i] > 0 ? 1 / c->w[i] : 0;
    c->lam = xalloc((size_t)(c->nl + c->nf) + 1, 4);
    tq_mesh_alloc(&c->sm, c->n, in->nt); memcpy(c->sm.t, c->tri, (size_t)in->nt * sizeof *c->tri); memcpy(c->sm.p, c->x, n * sizeof(TqV)); tq_bvh_make(&c->sb, &c->sm); for (int i = 0; i < c->n; i++) c->seen[i] = tq_g(1e9f);
    free(E.k); free(E.v); free(op); free(uv); return bad == 0;
}
static void tq_cloth_free(TqCloth *c) { tq_mesh_free(&c->m); free(c->x); free(c->p); free(c->v); free(c->w); free(c->id); free(c->ln); free(c->fd); free(c->lam); free(c->tri); free(c->rest); tq_mesh_free(&c->sm); tq_bvh_free(&c->sb); free(c->vt); free(c->seen); free(c->qpos); free(c->qsafe); if (c->has_body) { tq_bvh_free(&c->bb); tq_mesh_free(&c->bm); free(c->bx); free(c->bn); } free(c->an); free(c->al); memset(c, 0, sizeof *c); }
static void tq_cloth_pin(TqCloth *c, int vert) { c->w[c->id[vert]] = 0; }      /* preso onde esta; tq_cloth_drag o leva */
static void tq_cloth_drag(TqCloth *c, int vert, TqV to) { const int i = c->id[vert]; c->x[i] = to; c->v[i] = tq_g(0); }
static void tq_cloth_floor(TqCloth *c, float y) { c->has_floor = 1; c->floor_y = y; }
/* roupa pronta: os `band` metros do alto de cada peca solta ficam presos (gola, cos), senao a calca cai */
static void tq_cloth_hold(TqCloth *c, float band) {
    if (band <= 0) return;
    int *up = xalloc((size_t)c->n, 4); float *top = xalloc((size_t)c->n, 4); for (int i = 0; i < c->n; i++) { up[i] = i; top[i] = -1e9f; }
    for (int k = 0; k < c->nl; k++) { int x = c->ln[k].i, y = c->ln[k].j; while (up[x] != x) x = up[x] = up[up[x]]; while (up[y] != y) y = up[y] = up[up[y]]; if (x != y) up[x] = y; }
    for (int i = 0; i < c->n; i++) { int x = i; while (up[x] != x) x = up[x]; up[i] = x; top[x] = fmaxf(top[x], c->x[i].y); } for (int i = 0; i < c->n; i++) if (c->x[i].y > top[up[i]] - band) c->w[i] = 0; free(up); free(top);
}
static void tq_cloth_body(TqCloth *c, const TqMesh *b) { memset(&c->bm, 0, sizeof c->bm); tq_mesh_add(&c->bm, b, 0); tq_bvh_make(&c->bb, &c->bm); c->bx = xalloc((size_t)b->nv, sizeof(TqV)); c->bn = xalloc((size_t)b->nv, sizeof(TqV)); memcpy(c->bx, b->p, (size_t)b->nv * sizeof(TqV)); c->has_body = 1; }
static int tq_cloth_body_move(TqCloth *c, const TqV *p) { if (!c->has_body) return 0; memcpy(c->bx, p, (size_t)c->bm.nv * sizeof(TqV)); c->move = 1; return 1; }      /* o corpo chega la no fim do proximo passo */

/* triangulos a menos de r de p */
static int tq_bvh_range(const TqBvh *b, TqV p, float r, int *out, int cap) {
    int st[128], sp = 1, n = 0; st[0] = 0; const float r2 = r * r; if (!b->n) return 0;
    while (sp) { const int c = st[--sp]; if (c < 0) { const int l = ~c; for (int i = l >> 3; i < (l >> 3) + (l & 7); i++) { const TqV *q = b->tr[i]; float u, v; const TqV d = tq_sub(p, tq_tri_near(p, q[0], tq_add(q[0], q[1]), tq_add(q[0], q[2]), &u, &v)); if (tq_dot(d, d) < r2 && n < cap) out[n++] = b->id[i]; } continue; }
        const TqNode *q = &b->nd[c]; for (int k = 0; k < 4; k++) { if (q->c[k] == -1) continue; const float x = fmaxf(fmaxf(q->lo[0][k] - p.x, p.x - q->hi[0][k]), 0), y = fmaxf(fmaxf(q->lo[1][k] - p.y, p.y - q->hi[1][k]), 0), z = fmaxf(fmaxf(q->lo[2][k] - p.z, p.z - q->hi[2][k]), 0); if (x * x + y * y + z * z < r2) st[sp++] = q->c[k]; } }
    return n;
}
typedef struct { TqCloth *c; float r; TqTouchVT (*out)[32]; int *n; } TqSelfJob;
static void tq_self_job(void *v, int b) {
    TqSelfJob *J = v; TqCloth *c = J->c;
    for (int i = b * 256; i < (b + 1) * 256 && i < c->n; i++) {
        int id[64], n = tq_bvh_range(&c->sb, c->p[i], J->r, id, 64), k = 0;
        for (int q = 0; q < n && k < 32; q++) { const int *t = c->tri[id[q]]; if (t[0] == i || t[1] == i || t[2] == i) continue; float u, w; const TqV rd = tq_sub(c->rest[i], tq_tri_near(c->rest[i], c->rest[t[0]], c->rest[t[1]], c->rest[t[2]], &u, &w)); if (tq_dot(rd, rd) < 1.2f * c->o.gap * c->o.gap) continue;      /* ja nascem perto: a dobra cuida */
            const TqV nn = tq_cross(tq_sub(c->p[t[1]], c->p[t[0]]), tq_sub(c->p[t[2]], c->p[t[0]])); J->out[i][k++] = (TqTouchVT){i, id[q], tq_dot(tq_sub(c->p[i], c->p[t[0]]), nn) >= 0 ? 1.f : -1.f}; }
        J->n[i] = k;
    }
}
static void tq_cloth_find(TqCloth *c) {      /* pares ponto e triangulo perto um do outro; refeito quando algo andou meia folga */
    float mv = 0; const float slack = c->o.gap * 1.0f; for (int i = 0; i < c->n; i++) { const TqV d = tq_sub(c->p[i], c->seen[i]); mv = fmaxf(mv, tq_dot(d, d)); } if (mv < .25f * slack * slack) return;
    memcpy(c->sm.p, c->p, (size_t)c->n * sizeof(TqV)); tq_bvh_refit(&c->sb); memcpy(c->seen, c->p, (size_t)c->n * sizeof(TqV)); c->redo++;
    TqSelfJob J = {c, c->o.gap + slack, xalloc((size_t)c->n, sizeof *J.out), xalloc((size_t)c->n, 4)}; tq_par((c->n + 255) / 256, tq_self_job, &J); c->nvt = 0; for (int i = 0; i < c->n; i++) for (int k = 0; k < J.n[i]; k++) { if (c->nvt == c->cvt) { c->cvt = c->cvt * 2 + 1024; c->vt = tq_grow(c->vt, (size_t)c->cvt, sizeof *c->vt); } c->vt[c->nvt++] = J.out[i][k]; } free(J.out); free(J.n);
}
static inline void tq_rub(TqCloth *c, int i, TqV n, float push, TqV vs) {      /* atrito de Coulomb: segura o que andou de lado, ate mu vezes o empurrao */
    const TqV d = tq_sub(tq_sub(c->p[i], c->x[i]), vs), t = tq_mad(d, n, -tq_dot(d, n)); const float l = tq_len(t), m = c->o.friction * push; if (l > 1e-12f) c->p[i] = tq_mad(c->p[i], t, l <= m ? -1.f : -m / l);
}
static void tq_cloth_hit_body(TqCloth *c) {
    const float h = c->o.gap * .5f + .0005f, R = h + .02f;
    for (int i = 0; i < c->n; i++) {
        if (c->w[i] == 0 || tq_len(tq_sub(c->p[i], c->qpos[i])) < c->qsafe[i]) continue; TqNear q; c->qpos[i] = c->p[i]; if (!tq_bvh_near(&c->bb, c->p[i], R, &q)) { c->qsafe[i] = c->move > 0 ? 0 : R - h; continue; }
        const int *t = c->bm.t[q.id]; const TqV a = c->bm.p[t[0]], fn = tq_norm(tq_cross(tq_sub(c->bm.p[t[1]], a), tq_sub(c->bm.p[t[2]], a))), sn = tq_add(tq_add(tq_mul(c->bm.n[t[0]], 1 - q.u - q.v), tq_mul(c->bm.n[t[1]], q.u)), tq_mul(c->bm.n[t[2]], q.v)), n0 = tq_norm(tq_mad(sn, fn, .2f)), d = tq_sub(c->p[i], q.p); const int in = tq_dot(d, n0) < 0; TqV n = in || q.d < 1e-7f ? n0 : tq_mul(d, 1 / q.d); const float s = in ? -q.d : q.d; if (s >= h) { c->qsafe[i] = c->move > 0 ? 0 : s - h; continue; }
        c->qsafe[i] = 0; const TqV vs = c->move > 0 ? tq_add(tq_add(tq_mul(c->bn[t[0]], 1 - q.u - q.v), tq_mul(c->bn[t[1]], q.u)), tq_mul(c->bn[t[2]], q.v)) : tq_g(0); c->p[i] = tq_mad(c->p[i], n, h - s); tq_rub(c, i, n, h - s, vs);
    }
}
/* As restricoes sao resolvidas uma vez na ordem e uma vez na ordem inversa. So na ordem, uma malha de triangulos ganha energia sozinha: a
 * iteracao de Gauss-Seidel tem autovalores negativos, e abaixo de -1/3 o passo cresce. Ida e volta deixa todos entre 0 e 1. */
static void tq_sweep_links(TqCloth *c, float id2, int back) {
    TqV *p = c->p; for (int n = 0; n < c->nl; n++) { const int e = back ? c->nl - 1 - n : n; const TqLink *k = &c->ln[e]; const float wi = c->w[k->i], wj = c->w[k->j], s = wi + wj, al = k->c * id2; const TqV d = tq_sub(p[k->i], p[k->j]); const float l = tq_len(d); if (l < 1e-9f || s == 0) continue; const float z = (k->l - l - al * c->lam[e]) / (s + al), q = z / l; c->lam[e] += z; p[k->i] = tq_mad(p[k->i], d, q * wi); p[k->j] = tq_mad(p[k->j], d, -q * wj); }
}
static void tq_sweep_folds(TqCloth *c, float id2, int back) {
    TqV *p = c->p; for (int n = 0; n < c->nf; n++) {
        const int e = back ? c->nf - 1 - n : n; const TqFold *k = &c->fd[e]; const int a = k->v[0], b = k->v[1], i = k->v[2], j = k->v[3]; const TqV E = tq_sub(p[j], p[i]), N1 = tq_cross(tq_sub(p[a], p[i]), tq_sub(p[a], p[j])), N2 = tq_cross(tq_sub(p[b], p[j]), tq_sub(p[b], p[i])); const float l2 = tq_dot(E, E), n1 = tq_dot(N1, N1), n2 = tq_dot(N2, N2); if (l2 < 1e-14f || n1 < 1e-20f || n2 < 1e-20f) continue;
        const float l = sqrtf(l2), th = atan2f(tq_dot(tq_cross(N1, N2), E) / l, tq_dot(N1, N2)); float C = th - k->a; if (C > TQ_PI) C -= 2 * TQ_PI; else if (C < -TQ_PI) C += 2 * TQ_PI; const TqV A = tq_mul(N1, 1 / n1), B = tq_mul(N2, 1 / n2);
        const TqV ga = tq_mul(A, -l), gb = tq_mul(B, -l), gi = tq_mul(tq_add(tq_mul(A, tq_dot(tq_sub(p[a], p[j]), E)), tq_mul(B, tq_dot(tq_sub(p[b], p[j]), E))), -1 / l), gj = tq_mul(tq_add(tq_mul(A, tq_dot(tq_sub(p[a], p[i]), E)), tq_mul(B, tq_dot(tq_sub(p[b], p[i]), E))), 1 / l);
        const float al = k->c * id2, s = c->w[a] * tq_dot(ga, ga) + c->w[b] * tq_dot(gb, gb) + c->w[i] * tq_dot(gi, gi) + c->w[j] * tq_dot(gj, gj) + al; if (s < 1e-20f) continue; float *L = &c->lam[c->nl + e]; const float q = (-C - al * *L) / s; *L += q; p[a] = tq_mad(p[a], ga, q * c->w[a]); p[b] = tq_mad(p[b], gb, q * c->w[b]); p[i] = tq_mad(p[i], gi, q * c->w[i]); p[j] = tq_mad(p[j], gj, q * c->w[j]);
    }
}
/* o fio trava (Provot 1995): quem passou do limite volta a ele, em idas e voltas so entre os elos que passaram */
static void tq_cloth_limit(TqCloth *c) {
    TqV *p = c->p; const float thread = c->o.stretch * 1.01f; for (int it = 0; it < 10; it++) { int hit = 0; for (int n = 0; n < c->nl; n++) { const TqLink *k = &c->ln[it & 1 ? c->nl - 1 - n : n]; const float top = k->l * (k->c <= thread ? 1.04f : 1.18f), s = c->w[k->i] + c->w[k->j]; const TqV d = tq_sub(p[k->i], p[k->j]); const float l2 = tq_dot(d, d); if (l2 <= top * top || s == 0) continue; const float l = sqrtf(l2), q = (top - l) / (s * l); hit += l > top * 1.01f; p[k->i] = tq_mad(p[k->i], d, q * c->w[k->i]); p[k->j] = tq_mad(p[k->j], d, -q * c->w[k->j]); } if (!hit) break; }
}
/* amarra de longo alcance (Kim, Chentanez e Muller-Fischer 2012): nenhum ponto fica mais longe do ponto preso do que o caminho pelo pano. Os elos
 * sozinhos nao seguram o peso de uma coluna comprida em dez idas e voltas, e a sobra aparecia toda junto do preso (presilhas, gola, cos) */
typedef struct { float d; int i; } TqHeapIt;
static void tq_heap_put(TqHeapIt *h, int *n, float d, int i) { int k = (*n)++; while (k && h[(k - 1) / 2].d > d) { h[k] = h[(k - 1) / 2]; k = (k - 1) / 2; } h[k] = (TqHeapIt){d, i}; }
static TqHeapIt tq_heap_get(TqHeapIt *h, int *n) { const TqHeapIt top = h[0], last = h[--*n]; int k = 0; for (;;) { int c = 2 * k + 1; if (c >= *n) break; if (c + 1 < *n && h[c + 1].d < h[c].d) c++; if (h[c].d >= last.d) break; h[k] = h[c]; k = c; } h[k] = last; return top; }
static void tq_cloth_anchor(TqCloth *c) {      /* Dijkstra a partir de todos os presos; feito no primeiro passo, quando os presos ja foram postos */
    const int n = c->n; c->an = xalloc((size_t)n + 1, 4); c->al = xalloc((size_t)n + 1, 4); int *at = xalloc((size_t)n + 1, 4), *nb = xalloc((size_t)c->nl * 2 + 1, 4); float *len = xalloc((size_t)c->nl * 2 + 1, 4);
    for (int e = 0; e < c->nl; e++) { at[c->ln[e].i]++; at[c->ln[e].j]++; } for (int i = 1; i <= n; i++) at[i] += at[i - 1];
    for (int e = 0; e < c->nl; e++) { const TqLink *k = &c->ln[e]; nb[--at[k->i]] = k->j; len[at[k->i]] = k->l; nb[--at[k->j]] = k->i; len[at[k->j]] = k->l; }
    TqHeapIt *h = xalloc((size_t)c->nl * 2 + (size_t)n + 1, sizeof *h); int hn = 0;
    for (int i = 0; i < n; i++) { c->an[i] = -1; c->al[i] = TQ_BIG; if (c->w[i] == 0) { c->an[i] = i; c->al[i] = 0; tq_heap_put(h, &hn, 0, i); } }
    while (hn) { const TqHeapIt t = tq_heap_get(h, &hn); if (t.d > c->al[t.i]) continue; for (int q = at[t.i]; q < at[t.i + 1]; q++) { const float d = t.d + len[q]; const int j = nb[q]; if (d < c->al[j]) { c->al[j] = d; c->an[j] = c->an[t.i]; tq_heap_put(h, &hn, d, j); } } }
    free(h); free(at); free(nb); free(len);
}
static void tq_cloth_tether(TqCloth *c) {
    TqV *p = c->p; for (int i = 0; i < c->n; i++) { const int a = c->an[i]; if (a < 0 || c->w[i] == 0) continue; const TqV d = tq_sub(p[i], p[a]); const float l2 = tq_dot(d, d), top = c->al[i] * 1.02f; if (l2 > top * top) p[i] = tq_mad(p[a], d, top / sqrtf(l2)); }
}
static void tq_cloth_sub(TqCloth *c, float dt) {
    const float id2 = 1 / (dt * dt), damp = expf(-c->o.damp * dt); TqV *p = c->p; const TqV g = tq_mul(c->o.gravity, dt); const float vmax = .45f * c->o.gap / dt;      /* em um passo ninguem atravessa uma camada */
    if (tq_dot(c->o.wind, c->o.wind) > 0) for (int f = 0; f < c->m.nt; f++) { const int *t = c->tri[f]; const TqV n = tq_cross(tq_sub(c->x[t[1]], c->x[t[0]]), tq_sub(c->x[t[2]], c->x[t[0]])); const float A2 = tq_len(n); if (A2 < 1e-14f) continue; const TqV u = tq_mul(n, 1 / A2), vr = tq_sub(tq_mul(c->o.wind, 1 + .5f * tq_noise(tq_v(c->x[t[0]].x * 3 - (float)c->t * 4, c->x[t[0]].y * 3, c->x[t[0]].z * 3))), tq_mul(tq_add(c->v[t[0]], tq_add(c->v[t[1]], c->v[t[2]])), 1 / 3.f)); const float k = .5f * 1.2f * 1.2f * .5f * A2 * tq_dot(vr, u) * tq_len(vr) / 3 * dt; for (int e = 0; e < 3; e++) c->v[t[e]] = tq_mad(c->v[t[e]], u, k * c->w[t[e]]); }
    for (int i = 0; i < c->n; i++) { if (c->w[i] == 0) { p[i] = c->x[i]; continue; } TqV v = tq_mul(tq_add(c->v[i], g), damp); const float l = tq_len(v); if (l > vmax) v = tq_mul(v, vmax / l); c->v[i] = v; p[i] = tq_mad(c->x[i], v, dt); }
    memset(c->lam, 0, (size_t)(c->nl + c->nf) * 4); tq_sweep_links(c, id2, 0); tq_sweep_folds(c, id2, 0); tq_sweep_folds(c, id2, 1); tq_sweep_links(c, id2, 1); tq_cloth_limit(c); tq_cloth_tether(c);
    if (c->o.self) {
        tq_cloth_find(c); const float h = c->o.gap;
        for (int e = 0; e < c->nvt; e++) {
            const TqTouchVT *k = &c->vt[e]; const int i = k->v, *t = c->tri[k->t]; const TqV a = p[t[0]], b = p[t[1]], d = p[t[2]]; float u, v; const TqV q = tq_tri_near(p[i], a, b, d, &u, &v), r = tq_sub(p[i], q); const float l2 = tq_dot(r, r); TqV n = tq_norm(tq_cross(tq_sub(b, a), tq_sub(d, a))); const float s = tq_dot(r, n) * k->side; const int in = s < 0 && u > 0 && v > 0 && u + v < 1; if (l2 >= h * h && !in) continue; const float l = sqrtf(l2); if (in && l > 2 * h) continue;
            n = in || l < 1e-7f ? tq_mul(n, k->side) : tq_mul(r, 1 / l); const float C = h - (in ? -l : l), b0 = 1 - u - v, W = c->w[i] + b0 * b0 * c->w[t[0]] + u * u * c->w[t[1]] + v * v * c->w[t[2]]; if (W < 1e-12f) continue; const float z = C / W; const TqV rel = tq_sub(tq_sub(p[i], c->x[i]), tq_add(tq_add(tq_mul(tq_sub(a, c->x[t[0]]), b0), tq_mul(tq_sub(b, c->x[t[1]]), u)), tq_mul(tq_sub(d, c->x[t[2]]), v)));
            const TqV tg = tq_mad(rel, n, -tq_dot(rel, n)); const float tl = tq_len(tg), mx = c->o.friction * C, f = tl > 1e-12f ? (tl <= mx ? 1 : mx / tl) / W : 0; const TqV mv = tq_mad(tq_mul(n, z), tg, -f); p[i] = tq_mad(p[i], mv, c->w[i]); p[t[0]] = tq_mad(p[t[0]], mv, -b0 * c->w[t[0]]); p[t[1]] = tq_mad(p[t[1]], mv, -u * c->w[t[1]]); p[t[2]] = tq_mad(p[t[2]], mv, -v * c->w[t[2]]);
        }
    }
    for (int k = 0; k < c->ncap; k++) { TqCapsule *q = &c->cap[k]; q->a = tq_mad(q->a, q->va, dt); q->b = tq_mad(q->b, q->vb, dt); const TqV ab = tq_sub(q->b, q->a); const float L = tq_dot(ab, ab), h = q->r + .5f * c->o.gap;
        for (int i = 0; i < c->n; i++) { if (c->w[i] == 0) continue; const float t = L > 1e-12f ? tq_sat(tq_dot(tq_sub(p[i], q->a), ab) / L) : 0; const TqV d = tq_sub(p[i], tq_mad(q->a, ab, t)); const float l = tq_dot(d, d); if (l >= h * h || l < 1e-14f) continue; const float s = sqrtf(l); const TqV n = tq_mul(d, 1 / s); p[i] = tq_mad(p[i], n, h - s); tq_rub(c, i, n, h - s, tq_mul(tq_mix(q->va, q->vb, t), dt)); } }
    if (c->has_body) tq_cloth_hit_body(c);
    if (c->has_floor) for (int i = 0; i < c->n; i++) { const float y = c->floor_y + .5f * c->o.gap; if (c->w[i] == 0 || p[i].y >= y) continue; const float d = y - p[i].y; p[i].y = y; tq_rub(c, i, tq_v(0, 1, 0), d, tq_g(0)); }
    tq_cloth_limit(c); tq_cloth_tether(c);      /* corpo, capsulas e o proprio pano empurram depois dos elos: sem isto o esticao junto do preso ficava */
    for (int i = 0; i < c->n; i++) if (c->w[i] > 0) { c->v[i] = tq_mul(tq_sub(p[i], c->x[i]), 1 / dt); c->x[i] = p[i]; }
    c->t += dt;
}
static void tq_cloth_step(TqCloth *c, float dt) {
    const int n = c->o.substeps > 0 ? c->o.substeps : 20; if (!c->an) tq_cloth_anchor(c);
    if (c->move > 0) for (int i = 0; i < c->bm.nv; i++) c->bn[i] = tq_mul(tq_sub(c->bx[i], c->bm.p[i]), 1.f / n);
    for (int s = 0; s < n; s++) { if (c->move > 0) { for (int i = 0; i < c->bm.nv; i++) c->bm.p[i] = tq_add(c->bm.p[i], c->bn[i]); tq_bvh_refit(&c->bb); } tq_cloth_sub(c, dt / n); }
    if (c->move > 0) { c->move = 0; tq_mesh_normals(&c->bm, 180); } for (int i = 0; i < c->m.nv; i++) c->m.p[i] = c->x[c->id[i]];
}
/* quantas arestas atravessam um triangulo do proprio pano (tem de ser 0), quantos pontos estao dentro do corpo, e o maior esticao */
typedef struct { int crossed, inside; float stretch, shear, speed; } TqClothCheck;      /* stretch: ao longo do fio; shear: na diagonal */
static TqClothCheck tq_cloth_check(TqCloth *c) {
    TqClothCheck r = {0}; memcpy(c->sm.p, c->x, (size_t)c->n * sizeof(TqV)); tq_bvh_refit(&c->sb);
    for (int e = 0; e < c->nl; e++) { const TqLink *k = &c->ln[e]; const TqV d = tq_sub(c->x[k->j], c->x[k->i]); const float l = tq_len(d); if (l < 1e-9f) continue; { float *top = k->c <= c->o.stretch * 1.01f ? &r.stretch : &r.shear; *top = fmaxf(*top, l / k->l - 1); } int id[128]; const int n = tq_bvh_range(&c->sb, tq_mad(c->x[k->i], d, .5f), l * .5f + 1e-6f, id, 128);
        for (int q = 0; q < n; q++) { const int *t = c->tri[id[q]]; int sh = 0; for (int z = 0; z < 3; z++) sh |= t[z] == k->i || t[z] == k->j; if (sh) continue; const TqV a = c->x[t[0]], e1 = tq_sub(c->x[t[1]], a), e2 = tq_sub(c->x[t[2]], a), P = tq_cross(d, e2); const float det = tq_dot(e1, P); if (fabsf(det) < 1e-20f) continue; const TqV s = tq_sub(c->x[k->i], a), Q = tq_cross(s, e1); const float u = tq_dot(s, P) / det, v = tq_dot(d, Q) / det, w = tq_dot(e2, Q) / det; if (u > 0 && v > 0 && u + v < 1 && w > 0 && w < 1) { r.crossed++; break; } } }
    for (int i = 0; i < c->n; i++) { r.speed = fmaxf(r.speed, tq_len(c->v[i])); TqNear q; if (c->has_body && tq_bvh_near(&c->bb, c->x[i], .05f, &q)) { const int *t = c->bm.t[q.id]; const TqV n = tq_add(tq_add(tq_mul(c->bm.n[t[0]], 1 - q.u - q.v), tq_mul(c->bm.n[t[1]], q.u)), tq_mul(c->bm.n[t[2]], q.v)); r.inside += tq_dot(tq_sub(c->x[i], q.p), n) < -1e-4f; } }
    return r;
}

/* o modelo pronto: smooth divisoes, espessura thick (0 = folha) */
static void tq_cloth_mesh(const TqCloth *c, int smooth, float thick, TqMesh *o) { TqMesh m = {0}; tq_mesh_add(&m, &c->m, -1); tq_mesh_normals(&m, 180); for (int i = 0; i < smooth; i++) tq_loop(&m); if (thick > 0) { tq_shell(&m, thick, o); tq_mesh_free(&m); } else *o = m; }
