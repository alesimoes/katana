/* ---------- body/deform_cloth.c: tecido por posicoes com rigidez fisica, contato com o corpo e do tecido com ele mesmo ----------
 * XPBD: Macklin, Muller e Chentanez, "XPBD: Position-Based Simulation of Compliant Constrained Dynamics" (2016).
 * Um passo do solver por subpasso curto: Macklin et al., "Small Steps in Physics Simulation" (2019).
 * Rigidez das arestas a partir do modulo da membrana: Van Gelder, "Approximate Simulation of Elastic Membranes by Triangulated Spring Meshes" (1998).
 * Flexao pelo angulo entre faces: Bridson, Marino e Fedkiw (2003) e Grinspun et al., "Discrete Shells" (2003); K = B |e|^2 / A.
 * Limite de alongamento ate o ponto preso: Kim, Chentanez e Muller-Fischer, "Long Range Attachments" (2012).
 * Atrito de Coulomb nas posicoes: Macklin et al., "Unified Particle Physics for Real-Time Applications" (2014).
 * Flexao dos tecidos na ordem de grandeza dos ensaios de Peirce (1930) e Kawabata (1980). */
typedef struct { const char *name; double rho, E, B, mu, thick; double rgb[3], rough, sheen; } BdFabric;
static const BdFabric g_bd_fabric[] = {        /* kg/m2, N/m, N m, atrito, espessura m; cor linear, rugosidade, brilho rasante */
    {"cotton",  0.15,  800, 8e-6, 0.5, 0.0030, {0.55, 0.53, 0.48}, 0.90, 0.25}, {"linen",  0.20, 1500, 2e-5, 0.5, 0.0030, {0.60, 0.52, 0.38}, 0.92, 0.15},
    {"silk",    0.07,  600, 1.5e-6, 0.25, 0.0025, {0.55, 0.05, 0.08}, 0.38, 0.45}, {"wool", 0.28,  500, 2e-5, 0.6, 0.0040, {0.16, 0.15, 0.17}, 0.97, 0.55},
    {"denim",   0.40, 3000, 6e-5, 0.6, 0.0035, {0.05, 0.09, 0.20}, 0.88, 0.10}, {"velvet", 0.35, 900, 2e-5, 0.6, 0.0040, {0.18, 0.02, 0.06}, 0.85, 1.00},
    {"leather", 0.80, 9000, 4e-4, 0.6, 0.0040, {0.12, 0.05, 0.025}, 0.55, 0.00}, {"canvas", 0.45, 5000, 1.5e-4, 0.6, 0.0040, {0.40, 0.34, 0.22}, 0.93, 0.05}};
static const BdFabric *bd_fabric(const char *n) { for (size_t i = 0; i < sizeof g_bd_fabric / sizeof *g_bd_fabric; i++) if (!strcmp(n, g_bd_fabric[i].name)) return g_bd_fabric + i; bd_fail("use \"fabric\":\"cotton\" (or linen, silk, wool, denim, velvet, leather, canvas)", "\"fabric\": \"%s\" is not known", n); }

typedef struct { BdMesh m; BdBvh *b; BdV *old, *from, *to; double step; } BdCol;      /* corpo em movimento: from -> to durante o quadro; step: maior deslocamento do subpasso */
typedef struct { int i, j; double L, a, gap; } BdEdge;
typedef struct { int v[4]; double th, a; } BdHinge;                    /* v0-v1 e a aresta; v2 e v3 os vertices opostos */
typedef struct { int v, tri; double b[3], off; } BdPin;
typedef struct { int v, c; double L; } BdTether;
typedef struct { int v, t; double at; } BdPair;         /* at: so olhar de novo quando o deslocamento acumulado passar disto */
typedef struct {
    int n, nt, ne, nh, np, nr, npair, nep, ce, ch, cp, cr, cpair, cep;
    BdV *x, *o, *v, *ref; double *im, *area, *mass, *gap, *h, *mu; int *t; BdEdge *e; BdHinge *hg; BdPin *pin; BdTether *tet; BdPair *pair, *ep;          /* pair: vertice e triangulo; ep: aresta e aresta */
   
    BdNbr nb; BdV g, wind; double damp, air; int self, rough, step;      /* rough: so os vertices tocam o corpo, para um caimento que ainda sera arrumado */
    double hself, moved;
} BdCloth;

static BdCol *bd_col_new(const BdMesh *src) {
    BdCol *c = BD_NEW(BdCol, 1); c->m.n = src->n; c->m.nt = src->nt; c->m.t = src->t; c->m.p = BD_NEW(BdV, src->n); c->old = BD_NEW(BdV, src->n); c->from = BD_NEW(BdV, src->n); c->to = BD_NEW(BdV, src->n);
    memcpy(c->m.p, src->p, sizeof(BdV) * (size_t)src->n); memcpy(c->old, src->p, sizeof(BdV) * (size_t)src->n); memcpy(c->from, src->p, sizeof(BdV) * (size_t)src->n); memcpy(c->to, src->p, sizeof(BdV) * (size_t)src->n);
    bd_mesh_update(&c->m); c->b = bd_bvh_new(&c->m); return c;
}
static void bd_col_to(BdCol *c, const BdV *p) { memcpy(c->from, c->to, sizeof(BdV) * (size_t)c->m.n); memcpy(c->to, p, sizeof(BdV) * (size_t)c->m.n); }
static void bd_col_at(BdCol *c, double a) {
    double mx = 0; memcpy(c->old, c->m.p, sizeof(BdV) * (size_t)c->m.n);
    for (int i = 0; i < c->m.n; i++) { c->m.p[i] = bv_lerp(c->from[i], c->to[i], a); const double d = bv_dist(c->m.p[i], c->old[i]); if (d > mx) mx = d; }
    c->step = mx; if (mx > 0) { bd_mesh_update(&c->m); bd_bvh_refit(c->b); }
}

/* angulo entre as faces (0 = plano) e gradientes; v0-v1 aresta, v2 no lado de cada face */
static double bd_dihedral(BdV p0, BdV p1, BdV p2, BdV p3, BdV *g) {
    const BdV e = bv_sub(p1, p0); const double l = bv_len(e); BdV n1 = bv_cross(e, bv_sub(p2, p0)), n2 = bv_cross(bv_sub(p3, p0), e); const double a1 = bv_dot(n1, n1), a2 = bv_dot(n2, n2);
    if (l < 1e-12 || a1 < 1e-24 || a2 < 1e-24) { g[0] = g[1] = g[2] = g[3] = bv(0, 0, 0); return 0; }
    const double th = atan2(bv_dot(bv_cross(n1, n2), e) / l, bv_dot(n1, n2)); const BdV u1 = bv_mul(n1, 1 / a1), u2 = bv_mul(n2, 1 / a2);
    g[2] = bv_mul(u1, -l); g[3] = bv_mul(u2, -l);
    const double s2 = bv_dot(bv_sub(p2, p0), e) / (l * l), s3 = bv_dot(bv_sub(p3, p0), e) / (l * l);        /* posicao do pe da altura na aresta */
    g[0] = bv_sub(bv_mul(g[2], -(1 - s2)), bv_mul(g[3], 1 - s3)); g[1] = bv_sub(bv_mul(g[2], -s2), bv_mul(g[3], s3)); return th;
}
static BdCloth *bd_cloth_new(void) { BdCloth *c = BD_NEW(BdCloth, 1); c->g = bv(0, -9.81, 0); c->damp = 0.6; c->air = 0.6; c->self = 1; return c; }
/* acrescenta uma peca; keep: fracao da curvatura inicial que o tecido guarda (0 = pano plano). Devolve o primeiro vertice dela */
static int bd_cloth_add(BdCloth *c, const BdMesh *m, const BdFabric *f, double keep) {
    const int b = c->n, bt = c->nt; const size_t nn = (size_t)(b + m->n); c->n += m->n; c->nt += m->nt;
    c->x = bd_realloc(c->x, nn * sizeof(BdV)); c->o = bd_realloc(c->o, nn * sizeof(BdV)); c->v = bd_realloc(c->v, nn * sizeof(BdV)); c->ref = bd_realloc(c->ref, nn * sizeof(BdV));
    c->im = bd_realloc(c->im, nn * 8); c->area = bd_realloc(c->area, nn * 8); c->mass = bd_realloc(c->mass, nn * 8); c->gap = bd_realloc(c->gap, nn * 8); c->h = bd_realloc(c->h, nn * 8); c->mu = bd_realloc(c->mu, nn * 8);
    c->t = bd_realloc(c->t, sizeof(int) * 3 * (size_t)c->nt); for (int i = 0; i < 3 * m->nt; i++) c->t[3 * bt + i] = b + m->t[i];
    for (int i = 0; i < m->n; i++) { c->x[b + i] = c->o[b + i] = m->p[i]; c->h[b + i] = f->thick; c->mu[b + i] = f->mu; }
    BdKV *k = BD_NEW(BdKV, 3 * m->nt);
    for (int i = 0; i < m->nt; i++) {
        const int *t = m->t + 3 * i; const double A = 0.5 * bv_len(bv_cross(bv_sub(m->p[t[1]], m->p[t[0]]), bv_sub(m->p[t[2]], m->p[t[0]])));
        for (int a = 0; a < 3; a++) { c->area[b + t[a]] += A / 3; k[3 * i + a].k = bd_ekey(t[a], t[(a + 1) % 3]); k[3 * i + a].v = 3 * i + a; }
    }
    for (int i = 0; i < m->n; i++) { c->mass[b + i] = f->rho * (c->area[b + i] > 1e-9 ? c->area[b + i] : 1e-9); c->im[b + i] = 1 / c->mass[b + i]; }
    qsort(k, (size_t)(3 * m->nt), sizeof *k, bkv_cmp);
    #define BD_TA(q) (0.5 * bv_len(bv_cross(bv_sub(m->p[m->t[3 * (q) + 1]], m->p[m->t[3 * (q)]]), bv_sub(m->p[m->t[3 * (q) + 2]], m->p[m->t[3 * (q)]]))))
    for (int i = 0; i < 3 * m->nt; i++) {
        const int f0 = k[i].v / 3, i0 = m->t[k[i].v], i1 = m->t[3 * f0 + (k[i].v + 1) % 3], two = i + 1 < 3 * m->nt && k[i + 1].k == k[i].k; const double L = bv_dist(m->p[i0], m->p[i1]); double A = BD_TA(f0);
        if (two) {
            const int f1 = k[i + 1].v / 3, o0 = m->t[3 * f0 + (k[i].v + 2) % 3], o1 = m->t[3 * f1 + (k[i + 1].v + 2) % 3]; A += BD_TA(f1); BdV g[4];
            BD_PUSH(c->hg, c->nh, c->ch); c->hg[c->nh].v[0] = b + i0; c->hg[c->nh].v[1] = b + i1; c->hg[c->nh].v[2] = b + o0; c->hg[c->nh].v[3] = b + o1;
            c->hg[c->nh].th = keep * bd_dihedral(m->p[i0], m->p[i1], m->p[o0], m->p[o1], g); c->hg[c->nh++].a = A / (f->B * L * L + 1e-18);
            while (i + 1 < 3 * m->nt && k[i + 1].k == k[i].k) i++;
        }
        BD_PUSH(c->e, c->ne, c->ce); c->e[c->ne].i = b + i0; c->e[c->ne].j = b + i1; c->e[c->ne].L = L; c->e[c->ne].gap = 0; c->e[c->ne++].a = L * L / (f->E * A + 1e-12);
    }
    bd_free(k); return b;
}
static void bd_cloth_pin(BdCloth *c, int v, const BdCol *col, double off) {        /* prende ao ponto mais proximo da pele, a off dela */
    BdHit h; if (!bd_nearest(col->b, c->x[v], 0.5, &h)) return;
    BD_PUSH(c->pin, c->np, c->cp); c->pin[c->np].v = v; c->pin[c->np].tri = h.tri; memcpy(c->pin[c->np].b, h.b, sizeof h.b); c->pin[c->np++].off = off > 0 ? off : h.d; c->im[v] = 0;
}
static BdV bd_pin_pos(const BdCol *col, const BdPin *p) { return bv_mad(bd_bary(&col->m, col->m.p, p->tri, p->b), bv_norm(bd_bary(&col->m, col->m.vn, p->tri, p->b)), p->off); }
/* depois das pecas e dos presos: massa das pontas, vizinhos, limite de alongamento (caminho mais curto ate um preso) */
static void bd_cloth_ready(BdCloth *c) {
    BdMesh m = {0}; m.n = c->n; m.nt = c->nt; m.t = c->t; c->nb = bd_neighbors(&m); double L = 0; for (int i = 0; i < c->ne; i++) L += c->e[i].L; c->hself = c->ne ? bd_clamp(0.25 * L / c->ne, 0.002, 0.006) : 0.004;
    double *d = BD_NEW(double, c->n); int *s = BD_NEW(int, c->n); for (int i = 0; i < c->n; i++) { d[i] = c->im[i] == 0 ? 0 : 1e30; s[i] = c->im[i] == 0 ? i : -1; }
    for (int it = 0, ch = 1; ch && it < c->n; it++) { ch = 0; for (int q = 0; q < c->ne; q++) { const BdEdge *e = c->e + (it & 1 ? c->ne - 1 - q : q); if (d[e->i] + e->L < d[e->j] - 1e-12) { d[e->j] = d[e->i] + e->L; s[e->j] = s[e->i]; ch = 1; } if (d[e->j] + e->L < d[e->i] - 1e-12) { d[e->i] = d[e->j] + e->L; s[e->i] = s[e->j]; ch = 1; } } }
    for (int i = 0; i < c->n; i++) if (s[i] >= 0 && s[i] != i) { BD_PUSH(c->tet, c->nr, c->cr); c->tet[c->nr].v = i; c->tet[c->nr].c = s[i]; c->tet[c->nr++].L = d[i] * 1.01; }
    bd_free(d); bd_free(s); for (int i = 0; i < c->n; i++) { c->gap[i] = 0; c->ref[i] = bv(1e9, 0, 0); }
}
/* pontos mais proximos de dois segmentos (Ericson, 5.1.9): s em a-b, t em c-d */
static void bd_seg_seg(BdV a, BdV b, BdV c, BdV d, double *s, double *t) {
    const BdV u = bv_sub(b, a), v = bv_sub(d, c), r = bv_sub(a, c); const double A = bv_dot(u, u) + 1e-18, E = bv_dot(v, v) + 1e-18, f = bv_dot(v, r), k = bv_dot(u, r), g = bv_dot(u, v), D = A * E - g * g;
    *s = D > 1e-9 * A * E ? bd_clamp((g * f - k * E) / D, 0, 1) : 0.5; *t = (g * *s + f) / E; if (*t < 0) { *t = 0; *s = bd_clamp(-k / A, 0, 1); } else if (*t > 1) { *t = 1; *s = bd_clamp((g - k) / A, 0, 1); }
}
/* pares vertice-triangulo e aresta-aresta proximos, por grade de celulas; refeitos quando algo andou mais que metade da folga */
static void bd_cloth_pairs(BdCloth *c) {
    const double margin = 0.006; double mv = 0; for (int i = 0; i < c->n; i++) { const double d = bv_dist(c->x[i], c->ref[i]); if (d > mv) mv = d; }
    if (mv < margin * 0.4) return;
    memcpy(c->ref, c->x, sizeof(BdV) * (size_t)c->n); c->npair = c->nep = 0; const double r = c->hself + margin; double L = 0; for (int i = 0; i < c->ne; i++) L += c->e[i].L; const double cell = L / (c->ne + 1) + r;
    const int H = c->nt * 4 + 1; int *head = BD_NEW(int, H), *nx = NULL, *id = NULL, n = 0, cn = 0, ci = 0; for (int i = 0; i < H; i++) head[i] = -1;
    #define BD_HK(a, b, d) ((int)(((uint32_t)(a) * 73856093u ^ (uint32_t)(b) * 19349663u ^ (uint32_t)(d) * 83492791u) % (uint32_t)H))
    for (int i = 0; i < c->nt; i++) {
        const BdV p = c->x[c->t[3 * i]], q = c->x[c->t[3 * i + 1]], w = c->x[c->t[3 * i + 2]], lo = bd_vmin(bd_vmin(p, q), w), hi = bd_vmax(bd_vmax(p, q), w);
        for (int a = (int)floor((lo.x - r) / cell); a <= (int)floor((hi.x + r) / cell); a++) for (int b = (int)floor((lo.y - r) / cell); b <= (int)floor((hi.y + r) / cell); b++) for (int d = (int)floor((lo.z - r) / cell); d <= (int)floor((hi.z + r) / cell); d++) {
            const int k = BD_HK(a, b, d); int m = n; BD_PUSH(nx, m, cn); m = n; BD_PUSH(id, m, ci); id[n] = i; nx[n] = head[k]; head[k] = n++;
        }
    }
    for (int v = 0; v < c->n; v++) {
        const BdV p = c->x[v]; int last = -1;
        for (int k = head[BD_HK((int)floor(p.x / cell), (int)floor(p.y / cell), (int)floor(p.z / cell))]; k >= 0; k = nx[k]) {
            const int *t = c->t + 3 * id[k]; if (id[k] == last || t[0] == v || t[1] == v || t[2] == v) continue;
            int near = 0; for (int q = c->nb.off[v]; q < c->nb.off[v + 1] && !near; q++) near = c->nb.v[q] == t[0] || c->nb.v[q] == t[1] || c->nb.v[q] == t[2]; if (near) continue;
            double w[3]; bd_closest_tri(p, c->x[t[0]], c->x[t[1]], c->x[t[2]], w); const BdV q = bv_add(bv_add(bv_mul(c->x[t[0]], w[0]), bv_mul(c->x[t[1]], w[1])), bv_mul(c->x[t[2]], w[2]));
            if (bv_dist(p, q) < r) { BD_PUSH(c->pair, c->npair, c->cpair); c->pair[c->npair].v = v; c->pair[c->npair].at = 0; c->pair[c->npair++].t = id[k]; last = id[k]; }
        }
    }
    for (int i = 0; i < H; i++) head[i] = -1;
    n = 0;
    for (int e = 0; e < c->ne; e++) {
        const int a0 = c->e[e].i, a1 = c->e[e].j; const BdV p = c->x[a0], q = c->x[a1], lo = bd_vmin(p, q), hi = bd_vmax(p, q); const int first = c->nep;
        for (int a = (int)floor((lo.x - r) / cell); a <= (int)floor((hi.x + r) / cell); a++) for (int b = (int)floor((lo.y - r) / cell); b <= (int)floor((hi.y + r) / cell); b++) for (int d = (int)floor((lo.z - r) / cell); d <= (int)floor((hi.z + r) / cell); d++) {
            const int k = BD_HK(a, b, d); if (head[k] >= 0 && id[head[k]] == e) continue;
            for (int z = head[k]; z >= 0; z = nx[z]) {
                const int f = id[z], b0 = c->e[f].i, b1 = c->e[f].j; if (a0 == b0 || a0 == b1 || a1 == b0 || a1 == b1 || bv_dist(bv_add(p, q), bv_add(c->x[b0], c->x[b1])) > 1.1 * (c->e[e].L + c->e[f].L) + 2 * r) continue; int dup = 0; for (int y = first; y < c->nep && !dup; y++) dup = c->ep[y].t == f; if (dup) continue;
                double s, t; bd_seg_seg(p, q, c->x[b0], c->x[b1], &s, &t); if (bv_dist(bv_lerp(p, q, s), bv_lerp(c->x[b0], c->x[b1], t)) < r) { BD_PUSH(c->ep, c->nep, c->cep); c->ep[c->nep].v = e; c->ep[c->nep].at = 0; c->ep[c->nep++].t = f; }
            }
            int m = n; BD_PUSH(nx, m, cn); m = n; BD_PUSH(id, m, ci); id[n] = e; nx[n] = head[k]; head[k] = n++;
        }
    }
    bd_free(head); bd_free(nx); bd_free(id);
}
static void bd_solve_pairs(BdCloth *c) {
    double mx = 0; for (int i = 0; i < c->n; i++) { const BdV d = bv_sub(c->x[i], c->o[i]); const double q = bv_dot(d, d); if (q > mx) mx = q; } c->moved += 2 * sqrt(mx);
    for (int k = 0; k < c->nep; k++) {          /* aresta-aresta: ficam do lado em que estavam no comeco do subpasso */
        if (c->ep[k].at > c->moved) continue; const BdEdge *e = c->e + c->ep[k].v, *f = c->e + c->ep[k].t; double s, t; bd_seg_seg(c->x[e->i], c->x[e->j], c->x[f->i], c->x[f->j], &s, &t); const BdV d = bv_sub(bv_lerp(c->x[e->i], c->x[e->j], s), bv_lerp(c->x[f->i], c->x[f->j], t)); const double far = bv_len(d) - c->hself - 0.0005; if (far > 0) { c->ep[k].at = c->moved + far; continue; } if (s <= 0 || s >= 1 || t <= 0 || t >= 1) continue;
        const BdV od = bv_sub(bv_lerp(c->o[e->i], c->o[e->j], s), bv_lerp(c->o[f->i], c->o[f->j], t)); BdV n = bv_cross(bv_sub(c->x[e->j], c->x[e->i]), bv_sub(c->x[f->j], c->x[f->i])); const double l = bv_len(n); if (l < 1e-10) continue;
        n = bv_mul(n, (bv_dot(n, od) < 0 ? -1 : 1) / l); const double dist = bv_dot(n, d); if (dist >= c->hself || dist < -0.02) continue;
        const double w0 = (1 - s) * c->im[e->i], w1 = s * c->im[e->j], w2 = (1 - t) * c->im[f->i], w3 = t * c->im[f->j], W = (1 - s) * w0 + s * w1 + (1 - t) * w2 + t * w3; if (W <= 0) continue; const double q = (c->hself - dist < 0.004 ? c->hself - dist : 0.004) / W;
        c->x[e->i] = bv_mad(c->x[e->i], n, q * w0); c->x[e->j] = bv_mad(c->x[e->j], n, q * w1); c->x[f->i] = bv_mad(c->x[f->i], n, -q * w2); c->x[f->j] = bv_mad(c->x[f->j], n, -q * w3);
    }
    for (int k = 0; k < c->npair; k++) {
        if (c->pair[k].at > c->moved) continue; const int v = c->pair[k].v, *t = c->t + 3 * c->pair[k].t; const BdV a = c->x[t[0]], b = c->x[t[1]], d = c->x[t[2]], oa = c->o[t[0]]; double w[3];
        const BdV no = bv_cross(bv_sub(c->o[t[1]], oa), bv_sub(c->o[t[2]], oa)), nn = bv_cross(bv_sub(b, a), bv_sub(d, a)); const double l = bv_len(nn); if (l < 1e-14) continue;
        const double side = bv_dot(no, bv_sub(c->o[v], oa)) < 0 ? -1 : 1; const BdV n = bv_mul(nn, side / l); const double dist = bv_dot(n, bv_sub(c->x[v], a));
        { const int in = bd_closest_tri(c->x[v], a, b, d, w); const double far = bv_dist(c->x[v], bv_add(bv_add(bv_mul(a, w[0]), bv_mul(b, w[1])), bv_mul(d, w[2]))) - c->hself - 0.0005; if (far > 0) { c->pair[k].at = c->moved + far; continue; } if (in != 6) continue; }
        const double W = c->im[v] + w[0] * w[0] * c->im[t[0]] + w[1] * w[1] * c->im[t[1]] + w[2] * w[2] * c->im[t[2]]; if (W <= 0) continue;
        if (dist >= c->hself || dist < -0.02) continue; const double push = c->hself - dist < 0.004 ? c->hself - dist : 0.004, s = push / W;
        BdV rel = bv_sub(bv_sub(c->x[v], c->o[v]), bv_sub(bv_add(bv_add(bv_mul(a, w[0]), bv_mul(b, w[1])), bv_mul(d, w[2])), bv_add(bv_add(bv_mul(oa, w[0]), bv_mul(c->o[t[1]], w[1])), bv_mul(c->o[t[2]], w[2]))));
        rel = bv_mad(rel, n, -bv_dot(rel, n)); const double tl = bv_len(rel), fr = tl > 1e-12 ? (0.3 * push < tl ? 0.3 * push / tl : 1) / W : 0; const BdV dx = bv_mad(bv_mul(n, s), rel, -fr);
        c->x[v] = bv_mad(c->x[v], dx, c->im[v]); for (int q = 0; q < 3; q++) c->x[t[q]] = bv_mad(c->x[t[q]], dx, -w[q] * c->im[t[q]]);
    }
}
/* contato com o corpo de um ponto da malha: um vertice, ou o meio de uma aresta (i, j) */
static void bd_contact(BdCloth *c, BdCol *col, int i, int j, double *gap) {
    const double W = j < 0 ? c->im[i] : 0.25 * (c->im[i] + c->im[j]); if (W <= 0) return;
    const BdV p = j < 0 ? c->x[i] : bv_mul(bv_add(c->x[i], c->x[j]), 0.5), po = j < 0 ? c->o[i] : bv_mul(bv_add(c->o[i], c->o[j]), 0.5);
    *gap -= bv_dist(p, po) + col->step; if (*gap > 0) return;                       /* distancia conhecida menos tudo o que os dois andaram: ainda longe */
    const double h = c->h[i], R = 0.10; BdHit q; if (!bd_nearest(col->b, p, R, &q)) { *gap = R - h; return; }
    if (q.d >= h) { *gap = q.d - h; return; }
    *gap = 0; const double dn = h - q.d; BdV dx = bv_mul(q.n, dn), rel = bv_sub(bv_sub(p, po), bv_sub(q.p, bd_bary(&col->m, col->old, q.tri, q.b))); rel = bv_mad(rel, q.n, -bv_dot(rel, q.n));
    const double tl = bv_len(rel), lim = c->mu[i] * dn; if (tl > 1e-14) dx = bv_mad(dx, rel, tl <= lim ? -1 : -lim / tl);
    if (j < 0) c->x[i] = bv_add(c->x[i], dx); else { c->x[i] = bv_mad(c->x[i], dx, 0.5 * c->im[i] / W); c->x[j] = bv_mad(c->x[j], dx, 0.5 * c->im[j] / W); }
}
static void bd_cloth_substep(BdCloth *c, BdCol *col, double dt) {
    const double idt2 = 1 / (dt * dt), dm = exp(-c->damp * dt); c->step++;
    if (c->air > 0) for (int i = 0; i < c->nt; i++) {                     /* arrasto do ar por face, so na normal: 1/2 rho Cd A v^2, com Cd = 2 de placa */
        const int *t = c->t + 3 * i; const BdV n = bv_cross(bv_sub(c->x[t[1]], c->x[t[0]]), bv_sub(c->x[t[2]], c->x[t[0]])), u = bv_sub(bv_mul(bv_add(bv_add(c->v[t[0]], c->v[t[1]]), c->v[t[2]]), 1 / 3.0), c->wind); const double A2 = bv_len(n); if (A2 < 1e-14) continue;
        const double vn = bv_dot(u, n) / A2, ms = c->mass[t[0]] + c->mass[t[1]] + c->mass[t[2]], q = bd_clamp(c->air * 0.5 * A2 * fabs(vn) * dt / ms * 2, 0, 0.5); for (int k = 0; k < 3; k++) if (c->im[t[k]] > 0) c->v[t[k]] = bv_mad(c->v[t[k]], n, -q * vn / A2);
    }
    for (int i = 0; i < c->n; i++) { c->o[i] = c->x[i]; if (c->im[i] > 0) { c->v[i] = bv_mul(bv_mad(c->v[i], c->g, dt), dm); const double s = bv_len(c->v[i]) * dt; if (s > 0.02) c->v[i] = bv_mul(c->v[i], 0.02 / s); c->x[i] = bv_mad(c->x[i], c->v[i], dt); } }
    if (col) for (int i = 0; i < c->np; i++) c->x[c->pin[i].v] = bd_pin_pos(col, c->pin + i);
    for (int q = 0; q < c->ne; q++) {          /* sempre na mesma ordem: alternar o sentido a cada subpasso injeta energia e explode */
        const BdEdge *e = c->e + q; const double w = c->im[e->i] + c->im[e->j]; if (w <= 0) continue; const BdV d = bv_sub(c->x[e->i], c->x[e->j]); const double l = bv_len(d); if (l < 1e-12) continue;
        const double s = -(l - e->L) / ((w + e->a * idt2) * l); c->x[e->i] = bv_mad(c->x[e->i], d, s * c->im[e->i]); c->x[e->j] = bv_mad(c->x[e->j], d, -s * c->im[e->j]);
    }
    for (int q = 0; q < c->nh; q++) {
        const BdHinge *h = c->hg + q; BdV g[4]; double C = bd_dihedral(c->x[h->v[0]], c->x[h->v[1]], c->x[h->v[2]], c->x[h->v[3]], g) - h->th, W = 0; if (C > BD_PI) C -= 2 * BD_PI; if (C < -BD_PI) C += 2 * BD_PI;
        for (int k = 0; k < 4; k++) W += c->im[h->v[k]] * bv_dot(g[k], g[k]); if (W <= 0) continue; const double s = -C / (W + h->a * idt2); for (int k = 0; k < 4; k++) c->x[h->v[k]] = bv_mad(c->x[h->v[k]], g[k], s * c->im[h->v[k]]);
    }
    for (int q = 0; q < c->nr; q++) { const BdTether *t = c->tet + q; const BdV d = bv_sub(c->x[t->v], c->x[t->c]); const double l = bv_len(d); if (l > t->L) c->x[t->v] = bv_mad(c->x[t->v], d, t->L / l - 1); }
    if (c->self) { if (c->step % 4 == 1) bd_cloth_pairs(c); bd_solve_pairs(c); }
    if (col) { for (int i = 0; i < c->ne && !c->rough; i++) bd_contact(c, col, c->e[i].i, c->e[i].j, &c->e[i].gap); for (int i = 0; i < c->n; i++) bd_contact(c, col, i, -1, c->gap + i); }
    for (int i = 0; i < c->n; i++) c->v[i] = bv_mul(bv_sub(c->x[i], c->o[i]), 1 / dt);
}
static void bd_cloth_frame(BdCloth *c, BdCol *col, double dt, int sub) { for (int s = 1; s <= sub; s++) { if (col) bd_col_at(col, (double)s / sub); bd_cloth_substep(c, col, dt / sub); } bd_tick("the cloth simulation"); }
/* o que ainda corta a pele depois do passo (face contra face) e afastado no lugar; devolve o que sobrou */
static int bd_repair(BdV *x, const int *t, int nt, const BdCol *col, int rounds) {
    int bad = 0;
    for (int it = 0; it <= rounds; it++) {
        bad = 0;
        for (int i = 0; i < nt; i++) {
            const BdV q[3] = {x[t[3 * i]], x[t[3 * i + 1]], x[t[3 * i + 2]]}; const int f = bd_tri_hits(col->b, q, NULL); if (f < 0) continue; bad++; if (it == rounds) continue;
            for (int k = 0; k < 3; k++) { BdHit h; if (bd_nearest(col->b, x[t[3 * i + k]], 0.2, &h)) x[t[3 * i + k]] = bv_mad(x[t[3 * i + k]], h.n, h.d < 0 ? 0.001 - h.d : 0.0015); }
        }
        if (!bad) break;
    }
    return bad;
}
static int bd_self_cross(const int *t, int nt, BdV *x, int n) {        /* triangulos do tecido que cortam outros do proprio tecido */
    BdMesh m = {0}; m.n = n; m.nt = nt; m.t = (int *)t; m.p = x; BdBvh *b = bd_bvh_new(&m); int c = 0; for (int i = 0; i < nt; i++) { const BdV q[3] = {x[t[3 * i]], x[t[3 * i + 1]], x[t[3 * i + 2]]}; c += bd_tri_hits(b, q, t + 3 * i) >= 0; } bd_bvh_free(b); return c;
}
static void bd_strain(const BdCloth *c, double *mean, double *mx) { *mean = *mx = 0; for (int i = 0; i < c->ne; i++) { const double s = bv_dist(c->x[c->e[i].i], c->x[c->e[i].j]) / c->e[i].L - 1; *mean += (s > 0 ? s : 0) / c->ne; if (s > *mx) *mx = s; } }
