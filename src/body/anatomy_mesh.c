/* ---------- body/anatomy_mesh.c: do campo a malha ----------
 * Redes de superficie (Gibson, 1998) num passo grosso para o corpo e fino para cabeca e maos, cada regiao com sua grade; as bordas
 * das regioes sao costuradas. Reducao por erro quadrico (Garland e Heckbert, 1997) com condicao de elo, so na metade x >= 0; depois espelha. */
typedef struct { AnV *v; float *imp; uint8_t *sym; int nv, cv; int (*t)[3]; int nt, ct; int bad; } AnWork;
typedef struct { AnV o, x, y, z; double lo[3], hi[3], h; float imp; } AnPatch;      /* caixa com eixos proprios, passo e importancia na reducao */

static int an_wv(AnWork *w, AnV p, float imp, int sym) {
    if (w->nv == w->cv) {
        const int c = w->cv ? w->cv * 2 : 4096; void *a = realloc(w->v, sizeof(AnV) * (size_t)c); if (a) w->v = a; void *b = realloc(w->imp, sizeof(float) * (size_t)c); if (b) w->imp = b; void *d = realloc(w->sym, (size_t)c); if (d) w->sym = d;
        if (!a || !b || !d) { w->bad = 1; return 0; }
        w->cv = c;
    }
    w->v[w->nv] = p; w->imp[w->nv] = imp; w->sym[w->nv] = (uint8_t)sym; return w->nv++;
}
static void an_wt(AnWork *w, int a, int b, int c) {
    if (a == b || b == c || a == c || w->bad) return;
    if (w->nt == w->ct) { const int n = w->ct ? w->ct * 2 : 8192; void *q = realloc(w->t, sizeof *w->t * (size_t)n); if (!q) { w->bad = 1; return; } w->t = q; w->ct = n; }
    w->t[w->nt][0] = a; w->t[w->nt][1] = b; w->t[w->nt++][2] = c;
}
static void an_wfree(AnWork *w) { free(w->v); free(w->imp); free(w->sym); free(w->t); memset(w, 0, sizeof *w); }
static int an_inbox(const AnPatch *p, AnV q) {
    const AnV d = an_sub(q, p->o); const double c[3] = {an_dot(d, p->x), an_dot(d, p->y), an_dot(d, p->z)};
    for (int i = 0; i < 3; i++) if (c[i] < p->lo[i] || c[i] > p->hi[i]) return 0;
    return 1;
}
/* poligoniza a caixa g; as celulas dentro das caixas de cut ficam para elas. half = grade simetrica: comeca em x = -h/2 */
static void an_nets(const AnField *f, const AnPatch *g, const AnPatch *cut, int ncut, int half, AnWork *w) {
    const double h = g->h; int n[3]; double o[3];
    for (int i = 0; i < 3; i++) { n[i] = (int)ceil((g->hi[i] - g->lo[i]) / h) + 1; o[i] = g->lo[i]; }
    if (half) { o[0] = -h / 2; n[0] = (int)ceil(g->hi[0] / h) + 2; }
    const size_t N = (size_t)n[0] * n[1] * n[2];
    float *F = malloc(N * sizeof *F); int *id = malloc(N * sizeof *id);
    if (!F || !id) { free(F); free(id); w->bad = 1; return; }
    #define AN_AT(i, j, k) ((size_t)(i) + (size_t)n[0] * ((size_t)(j) + (size_t)n[1] * (size_t)(k)))
    #define AN_P(i, j, k) an_mad(an_mad(an_mad(g->o, g->x, o[0] + (i) * h), g->y, o[1] + (j) * h), g->z, o[2] + (k) * h)
    enum { B = 8 }; uint16_t idx[AN_MAXPRIM]; const double rb = B * h * .87;
    for (int k0 = 0; k0 < n[2]; k0 += B) for (int j0 = 0; j0 < n[1]; j0 += B) for (int i0 = 0; i0 < n[0]; i0 += B) {
        const AnV c = AN_P(i0 + (B - 1) * .5, j0 + (B - 1) * .5, k0 + (B - 1) * .5);
        const int m = an_pick(f, c, rb * 1.75, idx);        /* a caixa inclui a folga dos eixos girados */
        const double d = m ? an_eval_set(f, c, idx, m, -1, NULL) : 1; const int skip = !m || fabs(d) > rb * 1.6;
        for (int k = k0; k < k0 + B && k < n[2]; k++) for (int j = j0; j < j0 + B && j < n[1]; j++) for (int i = i0; i < i0 + B && i < n[0]; i++)
            F[AN_AT(i, j, k)] = (float)(skip ? d : an_eval_set(f, AN_P(i, j, k), idx, m, -1, NULL));
    }
    for (int k = 0; k + 1 < n[2]; k++) for (int j = 0; j + 1 < n[1]; j++) for (int i = 0; i + 1 < n[0]; i++) {
        id[AN_AT(i, j, k)] = -1; float v[8]; int in = 0;
        for (int c = 0; c < 8; c++) { v[c] = F[AN_AT(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2))]; in += v[c] < 0; }
        if (!in || in == 8) continue;
        const AnV mid = AN_P(i + .5, j + .5, k + .5); int out = 0;
        if (!cut && !an_inbox(g, mid)) out = 1;
        for (int c = 0; c < ncut && !out; c++) if (an_inbox(&cut[c], mid)) out = 1;
        if (out) continue;
        double s[3] = {0, 0, 0}; int cn = 0;
        for (int a = 0; a < 8; a++) for (int ax = 0; ax < 3; ax++) {
            const int b = a | 1 << ax; if (b == a || (v[a] < 0) == (v[b] < 0)) continue;
            const double t = v[a] / (v[a] - v[b]); double q[3] = {a & 1, a >> 1 & 1, a >> 2}; q[ax] = t; for (int e = 0; e < 3; e++) s[e] += q[e]; cn++;
        }
        AnV p = AN_P(i + s[0] / cn, j + s[1] / cn, k + s[2] / cn); const int sym = half && i == 0; if (sym) p.x = 0;
        const int m = an_pick(f, p, h * 2, idx);
        for (int it = 0; it < 3; it++) {
            const double d = an_eval_set(f, p, idx, m, -1, NULL); const AnV gr = an_grad(f, p, idx, m, h * .25); const double q = an_dot(gr, gr); if (q < 1e-3) break;
            p = an_mad(p, gr, -an_clamp(d / q, -h * .3, h * .3)); if (sym) p.x = 0; else if (half && p.x < h * .1) p.x = h * .1;
        }
        id[AN_AT(i, j, k)] = an_wv(w, p, g->imp, sym);
    }
    for (int k = 0; k + 1 < n[2]; k++) for (int j = 0; j + 1 < n[1]; j++) for (int i = 0; i + 1 < n[0]; i++) {
        const int c[3] = {i, j, k}; const int in = F[AN_AT(i, j, k)] < 0;
        for (int ax = 0; ax < 3; ax++) {
            const int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3; if (!c[a1] || !c[a2]) continue;
            int e[3] = {i, j, k}; e[ax]++; if ((F[AN_AT(e[0], e[1], e[2])] < 0) == in) continue;
            int q[4];
            for (int m = 0; m < 4; m++) { int r[3] = {i, j, k}; if (m == 1 || m == 2) r[a1]--; if (m >= 2) r[a2]--; q[m] = id[AN_AT(r[0], r[1], r[2])]; }
            if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
            if (!in) { const int t = q[1]; q[1] = q[3]; q[3] = t; }
            if (an_len(an_sub(w->v[q[0]], w->v[q[2]])) <= an_len(an_sub(w->v[q[1]], w->v[q[3]]))) { an_wt(w, q[0], q[1], q[2]); an_wt(w, q[0], q[2], q[3]); }
            else { an_wt(w, q[1], q[2], q[3]); an_wt(w, q[1], q[3], q[0]); }
        }
    }
    #undef AN_AT
    #undef AN_P
    free(F); free(id);
}
/* ---- costura: arestas de borda viram correntes; cada corrente de uma regiao fina procura a sua no corpo ---- */
typedef struct { int a, b; } AnEdge;
static int an_ecmp(const void *x, const void *y) { const AnEdge *p = x, *q = y; const int a = p->a < p->b ? p->a : p->b, b = p->a < p->b ? p->b : p->a, c = q->a < q->b ? q->a : q->b, d = q->a < q->b ? q->b : q->a; return a != c ? (a > c) - (a < c) : (b > d) - (b < d); }
static int an_border(const AnWork *w, AnEdge **out) {      /* arestas usadas uma vez, fora do plano de simetria, no sentido do triangulo */
    AnEdge *e = malloc(sizeof *e * (size_t)(w->nt * 3 + 1)); if (!e) return -1; int n = 0, m = 0;
    for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { e[n].a = w->t[i][k]; e[n++].b = w->t[i][(k + 1) % 3]; }
    qsort(e, (size_t)n, sizeof *e, an_ecmp);
    for (int i = 0; i < n;) { int j = i + 1; while (j < n && !an_ecmp(&e[i], &e[j])) j++; if (j - i == 1 && !(w->sym[e[i].a] && w->sym[e[i].b])) e[m++] = e[i]; i = j; }
    *out = e; return m;
}
static int an_chain(const AnEdge *e, int m, const int *from, uint8_t *used, int s, int *ch, int cap, int *closed) {
    int n = 0; (void)m; ch[n++] = e[s].a; used[s] = 1; int c = s; *closed = 0;
    while (n < cap) { const int b = e[c].b; if (b == ch[0]) { *closed = 1; break; } ch[n++] = b; const int k = from[b]; if (k < 0 || used[k]) break; used[k] = 1; c = k; }
    return n;
}
static int an_stitch(AnWork *w, int split) {             /* vertices < split sao do corpo */
    AnEdge *e = NULL; const int m = an_border(w, &e); if (m < 0) { w->bad = 1; return 0; }
    if (!m) { free(e); return 1; }
    int *from = malloc(sizeof(int) * (size_t)w->nv), *into = malloc(sizeof(int) * (size_t)w->nv), *ch = malloc(sizeof(int) * (size_t)(m + 2) * 2), *st = malloc(sizeof(int) * 3 * (size_t)(m + 1)); uint8_t *used = calloc((size_t)m + 1, 1); int ok = 1;
    if (!from || !into || !ch || !st || !used) { w->bad = 1; ok = 0; goto end; }
    for (int i = 0; i < w->nv; i++) from[i] = into[i] = -1;
    for (int i = 0; i < m; i++) { from[e[i].a] = i; into[e[i].b] = i; }
    int nc = 0, pos = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < m; i++) {      /* primeiro as abertas, a partir da ponta */
        if (used[i] || (pass == 0 && into[e[i].a] >= 0)) continue;
        int cl; const int n = an_chain(e, m, from, used, i, ch + pos, m + 2 - 0, &cl); st[nc * 3] = pos; st[nc * 3 + 1] = n; st[nc * 3 + 2] = cl; nc++; pos += n;
    }
    for (int p = 0; p < nc; p++) {
        const int *P = ch + st[p * 3], np = st[p * 3 + 1]; if (P[0] < split) continue;
        if (np < 4) { ok = 0; continue; }
        AnV cp = {0, 0, 0}; for (int i = 0; i < np; i++) cp = an_add(cp, an_mul(w->v[P[i]], 1. / np));
        int bq = -1; double bd = 1e9;
        for (int q = 0; q < nc; q++) { const int *Q = ch + st[q * 3], nq = st[q * 3 + 1]; if (Q[0] >= split || nq < 4 || st[q * 3 + 2] != st[p * 3 + 2]) continue; AnV c = {0, 0, 0}; for (int i = 0; i < nq; i++) c = an_add(c, an_mul(w->v[Q[i]], 1. / nq)); const double d = an_len(an_sub(c, cp)); if (d < bd) { bd = d; bq = q; } }
        if (bq < 0) { ok = 0; continue; }
        const int *Q = ch + st[bq * 3], nq = st[bq * 3 + 1], cl = st[p * 3 + 2];
        #define AN_Q(j) Q[(((qs - (j)) % nq) + nq) % nq]         /* o corpo corre ao contrario */
        int qs = nq - 1; if (cl) { double b = 1e9; for (int j = 0; j < nq; j++) { const double d = an_len(an_sub(w->v[Q[j]], w->v[P[0]])); if (d < b) { b = d; qs = j; } } }
        const int ep = cl ? np : np - 1, eq = cl ? nq : nq - 1;
        for (int i = 0, j = 0; i < ep || j < eq;) {
            const int pi = P[i % np], pn = P[(i + 1) % np], qj = AN_Q(j), qn = AN_Q(j + 1);
            const double da = i < ep ? an_len(an_sub(w->v[pn], w->v[qj])) + .5 * ((double)(i + 1) / ep - (double)j / eq) * .02 : 1e9, db = j < eq ? an_len(an_sub(w->v[qn], w->v[pi])) + .5 * ((double)(j + 1) / eq - (double)i / ep) * .02 : 1e9;
            if (da <= db) { an_wt(w, pn, pi, qj); i++; } else { an_wt(w, qj, qn, pi); j++; }
        }
        #undef AN_Q
    }
end:
    free(e); free(from); free(into); free(ch); free(st); free(used); return ok;
}
/* duas superficies que se tocam na mesma celula (entre os dedos) dividem uma aresta com quatro faces ou mais. Cada par de faces, uma em cada
 * sentido, ganha o proprio ponto medio, puxado para o lado do par; a aresta comum some e a pele volta a ter duas faces por aresta */
static AnV an_tnorm(const AnV *v, const int *t) { return an_cross(an_sub(v[t[1]], v[t[0]]), an_sub(v[t[2]], v[t[0]])); }
static int an_has(const int *t, int v) { return t[0] == v || t[1] == v || t[2] == v; }
typedef struct { int a, b, t; } AnEdgeT;
static int an_etcmp(const void *x, const void *y) { const AnEdgeT *p = x, *q = y; const int c = an_ecmp(&(AnEdge){p->a, p->b}, &(AnEdge){q->a, q->b}); return c ? c : (p->t > q->t) - (p->t < q->t); }
static int an_unpinch(AnWork *w) {                       /* devolve quantas arestas abriu */
    int total = 0;
    for (int pass = 0; pass < 8 && !w->bad; pass++) {
        const int nt = w->nt; int n = 0, done = 0; AnEdgeT *e = malloc(sizeof *e * (size_t)(nt * 3 + 1)); uint8_t *hit = calloc((size_t)nt + 1, 1); if (!e || !hit) { free(e); free(hit); w->bad = 1; break; }
        for (int i = 0; i < nt; i++) for (int k = 0; k < 3; k++) e[n++] = (AnEdgeT){w->t[i][k], w->t[i][(k + 1) % 3], i};
        qsort(e, (size_t)n, sizeof *e, an_etcmp);
        for (int i = 0; i < n;) {
            int j = i + 1; while (j < n && !an_ecmp(&(AnEdge){e[i].a, e[i].b}, &(AnEdge){e[j].a, e[j].b})) j++;
            int busy = j - i < 4 || (j - i) % 2; for (int k = i; k < j && !busy; k++) busy = hit[e[k].t];      /* uma aresta por triangulo em cada passada */
            int fw = 0; for (int k = i; k < j; k++) fw += e[k].a == e[i].a; if (fw * 2 != j - i) busy = 1;
            if (!busy) {
                const int a = e[i].a, b = e[i].b; int p = i; done++; const AnV ed = an_unit(an_sub(w->v[b], w->v[a]));
                for (int r = 0; r < fw; r++) {
                    while (e[p].a != a) p++;
                    /* a outra face da mesma cunha de carne: a primeira que aparece girando para dentro do corpo */
                    const int *tp = w->t[e[p].t]; const AnV nn = an_unit(an_tnorm(w->v, tp)), dd = an_cross(nn, ed); int q = -1; double best = 1e9;
                    for (int k = i; k < j; k++) if (e[k].a == b && e[k].t >= 0) {
                        const int *tq = w->t[e[k].t]; const int z = tq[0] != a && tq[0] != b ? tq[0] : tq[1] != a && tq[1] != b ? tq[1] : tq[2]; const AnV o = an_sub(w->v[z], w->v[a]); double g = atan2(-an_dot(o, nn), an_dot(o, dd)); if (g < 0) g += 2 * M_PI;
                        if (an_has(tp, z)) g = -1;      /* faces coincidentes, de costas uma para a outra: saem as duas */
                        if (g < best) { best = g; q = k; }
                    }
                    const int pr[2] = {e[p++].t, e[q].t}; e[q].t = -1; if (best < 0) { hit[pr[0]] = hit[pr[1]] = 2; continue; } AnV c = {0, 0, 0}; for (int s = 0; s < 2; s++) for (int k = 0; k < 3; k++) c = an_add(c, an_mul(w->v[w->t[pr[s]][k]], 1. / 6));
                    const AnV mid = an_mix(w->v[a], w->v[b], .5); const int m = an_wv(w, an_mix(mid, c, .15), fmaxf(w->imp[a], w->imp[b]), 0);
                    for (int s = 0; s < 2; s++) { int *t = w->t[pr[s]], k = 0; hit[pr[s]] = 1; while (!((t[k] == a && t[(k + 1) % 3] == b) || (t[k] == b && t[(k + 1) % 3] == a))) k++; const int x = t[k], y = t[(k + 1) % 3], z = t[(k + 2) % 3]; t[0] = x; t[1] = m; t[2] = z; an_wt(w, m, y, z); }
                }
            }
            i = j;
        }
        int m = 0; for (int i = 0; i < w->nt; i++) if (i >= nt || hit[i] != 2) { memmove(w->t[m], w->t[i], sizeof *w->t); m++; }
        w->nt = m; free(e); free(hit); total += done; if (!done) break;
    }
    return total;
}
/* ---- reducao ---- */
typedef struct { double a[10]; } AnQ;       /* xx xy xz xw yy yz yw zz zw ww */
typedef struct { float c; int u, v, su, sv; } AnHe;
static void an_qplane(AnQ *q, AnV n, double d, double w) { const double p[4] = {n.x, n.y, n.z, d}; int k = 0; for (int i = 0; i < 4; i++) for (int j = i; j < 4; j++) q->a[k++] += w * p[i] * p[j]; }
static double an_qerr(const AnQ *q, AnV p) { const double *a = q->a; return a[0] * p.x * p.x + 2 * a[1] * p.x * p.y + 2 * a[2] * p.x * p.z + 2 * a[3] * p.x + a[4] * p.y * p.y + 2 * a[5] * p.y * p.z + 2 * a[6] * p.y + a[7] * p.z * p.z + 2 * a[8] * p.z + a[9]; }
typedef struct { int *d; int n, c; } AnList;
static void an_push(AnList *l, int v) { if (l->n == l->c) { const int c = l->c ? l->c * 2 : 8; int *q = realloc(l->d, sizeof(int) * (size_t)c); if (!q) return; l->d = q; l->c = c; } l->d[l->n++] = v; }
typedef struct { AnHe *h; int n, c; } AnHeap;
static void an_hpush(AnHeap *h, AnHe e) {
    if (h->n == h->c) { const int c = h->c ? h->c * 2 : 65536; AnHe *q = realloc(h->h, sizeof(AnHe) * (size_t)c); if (!q) return; h->h = q; h->c = c; }
    int i = h->n++; while (i && h->h[(i - 1) / 2].c > e.c) { h->h[i] = h->h[(i - 1) / 2]; i = (i - 1) / 2; } h->h[i] = e;
}
static AnHe an_hpop(AnHeap *h) { const AnHe r = h->h[0], e = h->h[--h->n]; int i = 0; for (;;) { int c = 2 * i + 1; if (c >= h->n) break; if (c + 1 < h->n && h->h[c + 1].c < h->h[c].c) c++; if (h->h[c].c >= e.c) break; h->h[i] = h->h[c]; i = c; } if (h->n) h->h[i] = e; return r; }
static AnV an_qbest(const AnWork *w, const AnQ *Q, int u, int v, double *err) {
    AnQ q; for (int i = 0; i < 10; i++) q.a[i] = Q[u].a[i] + Q[v].a[i];
    const int su = w->sym[u], sv = w->sym[v]; AnV c[4]; int n = 0;
    if (su != sv) c[n++] = su ? w->v[u] : w->v[v];      /* quem esta no plano de simetria nao sai dele */
    else {
        c[n++] = w->v[u]; c[n++] = w->v[v]; c[n++] = an_mix(w->v[u], w->v[v], .5);
        const double *a = q.a, A = a[4] * a[7] - a[5] * a[5], B = a[2] * a[5] - a[1] * a[7], C = a[1] * a[5] - a[2] * a[4], det = a[0] * A + a[1] * B + a[2] * C;
        const double tr = a[0] + a[4] + a[7];
        if (!su && det > 1e-7 * tr * tr * tr) {
            const double D = a[0] * a[7] - a[2] * a[2], E = a[1] * a[2] - a[0] * a[5], G = a[0] * a[4] - a[1] * a[1];
            const AnV p = an_v(-(A * a[3] + B * a[6] + C * a[8]) / det, -(B * a[3] + D * a[6] + E * a[8]) / det, -(C * a[3] + E * a[6] + G * a[8]) / det);
            if (an_len(an_sub(p, c[2])) < 1.5 * an_len(an_sub(c[0], c[1])) && p.x > 1e-5) c[n++] = p;
        }
    }
    int b = 0; double be = 1e30; for (int i = 0; i < n; i++) { const double e = an_qerr(&q, c[i]); if (e < be) { be = e; b = i; } }
    *err = be; return c[b];
}
static void an_decimate(AnWork *w, int target) {
    AnQ *Q = calloc((size_t)w->nv, sizeof *Q); AnList *L = calloc((size_t)w->nv, sizeof *L); int *stamp = calloc((size_t)w->nv, sizeof(int)), *mark = calloc((size_t)w->nv, sizeof(int)); uint8_t *dead = calloc((size_t)w->nt, 1); AnHeap H = {0}; int tick = 0, live = w->nt;
    if (!Q || !L || !stamp || !mark || !dead) { w->bad = 1; goto end; }
    for (int i = 0; i < w->nt; i++) {
        const int *t = w->t[i]; const AnV c = an_tnorm(w->v, t); const double ar = an_len(c) / 2; const AnV n = an_unit(c); const double d = -an_dot(n, w->v[t[0]]);
        for (int k = 0; k < 3; k++) {
            const int v = t[k]; const double g = ar * w->imp[v]; an_push(&L[v], i); an_qplane(&Q[v], n, d, g); if (w->sym[v]) an_qplane(&Q[v], an_v(-n.x, n.y, n.z), d, g);
            /* um pouco de peso no proprio lugar: triangulos parelhos em area lisa */
            const AnV p = w->v[v]; const double e = g * .004; an_qplane(&Q[v], an_v(1, 0, 0), -p.x, e); an_qplane(&Q[v], an_v(0, 1, 0), -p.y, e); an_qplane(&Q[v], an_v(0, 0, 1), -p.z, e);
        }
    }
    #define AN_PUSH(a, b) do { double er_; an_qbest(w, Q, a, b, &er_); an_hpush(&H, (AnHe){(float)er_, a, b, stamp[a], stamp[b]}); } while (0)
    for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { const int a = w->t[i][k], b = w->t[i][(k + 1) % 3]; if (a < b || (w->sym[a] && w->sym[b])) AN_PUSH(a, b); }
    while (live > target && H.n) {
        const AnHe e = an_hpop(&H); const int u = e.u, v = e.v; if (stamp[u] != e.su || stamp[v] != e.sv) continue;
        /* condicao de elo: os vizinhos comuns sao exatamente os dos triangulos da aresta */
        int shared = 0, common = 0; tick += 2;
        for (int i = 0; i < L[u].n; i++) { const int *t = w->t[L[u].d[i]]; if (dead[L[u].d[i]]) continue; if (an_has(t, v)) shared++; for (int k = 0; k < 3; k++) if (t[k] != u) mark[t[k]] = tick; }
        for (int i = 0; i < L[v].n; i++) { if (dead[L[v].d[i]]) continue; const int *t = w->t[L[v].d[i]]; for (int k = 0; k < 3; k++) if (t[k] != v && t[k] != u && mark[t[k]] == tick) { mark[t[k]] = tick + 1; common++; } }
        if (!shared || common != shared || (w->sym[u] && w->sym[v] && shared != 1)) continue;
        double er; const AnV p = an_qbest(w, Q, u, v, &er); int flip = 0;
        for (int s = 0; s < 2 && !flip; s++) { const int a = s ? v : u, b = s ? u : v; for (int i = 0; i < L[a].n && !flip; i++) { const int ti = L[a].d[i]; if (dead[ti] || an_has(w->t[ti], b)) continue; const int *t = w->t[ti]; const AnV n0 = an_tnorm(w->v, t); AnV q[3]; for (int k = 0; k < 3; k++) q[k] = t[k] == a ? p : w->v[t[k]]; const AnV n1 = an_cross(an_sub(q[1], q[0]), an_sub(q[2], q[0])); const double l1 = an_len(n1), per = an_dot(an_sub(q[1], q[0]), an_sub(q[1], q[0])) + an_dot(an_sub(q[2], q[1]), an_sub(q[2], q[1])) + an_dot(an_sub(q[0], q[2]), an_sub(q[0], q[2])); if (an_dot(n0, n1) < .3 * an_len(n0) * l1 || l1 < .06 * per) flip = 1; } }
        if (flip) continue;
        w->v[u] = p; w->sym[u] |= w->sym[v]; w->imp[u] = fmaxf(w->imp[u], w->imp[v]); for (int i = 0; i < 10; i++) Q[u].a[i] += Q[v].a[i];
        for (int i = 0; i < L[v].n; i++) { const int ti = L[v].d[i]; if (dead[ti]) continue; if (an_has(w->t[ti], u)) { dead[ti] = 1; live--; continue; } for (int k = 0; k < 3; k++) if (w->t[ti][k] == v) w->t[ti][k] = u; an_push(&L[u], ti); }
        int m = 0; for (int i = 0; i < L[u].n; i++) if (!dead[L[u].d[i]]) L[u].d[m++] = L[u].d[i]; L[u].n = m;
        stamp[u]++; stamp[v]++; free(L[v].d); L[v].d = NULL; L[v].n = L[v].c = 0; tick += 2;
        for (int i = 0; i < L[u].n; i++) for (int k = 0; k < 3; k++) { const int x = w->t[L[u].d[i]][k]; if (x != u && mark[x] != tick) { mark[x] = tick; AN_PUSH(u, x); } }
    }
    #undef AN_PUSH
    { int m = 0; for (int i = 0; i < w->nt; i++) if (!dead[i]) { memmove(w->t[m], w->t[i], sizeof *w->t); m++; } w->nt = m;
      int *map = mark, n = 0; for (int i = 0; i < w->nv; i++) map[i] = -1;
      for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) map[w->t[i][k]] = 0;
      for (int i = 0; i < w->nv; i++) if (!map[i]) { map[i] = n; w->v[n] = w->v[i]; w->sym[n] = w->sym[i]; w->imp[n] = w->imp[i]; n++; }
      w->nv = n; for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) w->t[i][k] = map[w->t[i][k]]; }
end:
    if (L) for (int i = 0; i < w->nv; i++) free(L[i].d);
    free(Q); free(L); free(stamp); free(mark); free(dead); free(H.h);
}
/* desliza os vertices pela superficie para igualar os triangulos e volta a encostar no campo */
static void an_relax(const AnField *f, AnWork *w, int rounds) {
    AnV *s = malloc(sizeof *s * (size_t)w->nv); int *n = malloc(sizeof(int) * (size_t)w->nv); uint16_t idx[AN_MAXPRIM]; if (!s || !n) { free(s); free(n); return; }
    for (int r = 0; r < rounds; r++) {
        for (int i = 0; i < w->nv; i++) { s[i] = an_v(0, 0, 0); n[i] = 0; }
        for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { const int a = w->t[i][k], b = w->t[i][(k + 1) % 3], c = w->t[i][(k + 2) % 3]; s[a] = an_add(s[a], an_add(w->v[b], w->v[c])); n[a] += 2; }
        for (int i = 0; i < w->nv; i++) if (n[i]) {
            AnV p = w->v[i]; const int m = an_pick(f, p, .01, idx); const AnV c = an_mul(s[i], 1. / n[i]); AnV g = an_unit(an_grad(f, p, idx, m, .0008)); AnV d = an_sub(c, p); d = an_mad(d, g, -an_dot(d, g));
            const double l = an_len(d), cap = .004; if (l > cap) d = an_mul(d, cap / l);
            AnV q = an_mad(p, d, w->sym[i] ? .3 : .4); if (w->sym[i]) q.x = 0; else if (q.x < 2e-4) q.x = 2e-4;
            for (int it = 0; it < 2; it++) { const double v = an_eval_set(f, q, idx, m, -1, NULL); g = an_grad(f, q, idx, m, .0008); const double z = an_dot(g, g); if (z > 1e-3) q = an_mad(q, g, -an_clamp(v / z, -.003, .003)); if (w->sym[i]) q.x = 0; else if (q.x < 2e-4) q.x = 2e-4; }
            s[i] = q;
        } else s[i] = w->v[i];
        /* recusa o passo que viraria um triangulo */
        for (int i = 0; i < w->nt; i++) { const int *t = w->t[i]; const AnV a = an_tnorm(w->v, t), b = an_tnorm(s, t); if (an_dot(a, b) < .5 * an_len(a) * an_len(b)) for (int k = 0; k < 3; k++) s[t[k]] = w->v[t[k]]; }
        memcpy(w->v, s, sizeof *s * (size_t)w->nv);
    }
    /* dobras que sobraram em frestas (entre os dedos): quem toca uma face virada contra o campo vai para a media dos vizinhos */
    AnV *g = malloc(sizeof *g * (size_t)w->nv), *v0 = malloc(sizeof *v0 * (size_t)w->nv); uint8_t *bad = malloc((size_t)w->nv); double *far = calloc((size_t)w->nv, sizeof *far);
    if (g && bad && v0 && far) {      /* anda no maximo metade da aresta media em volta (2,5 mm no minimo): sem isso uma lamina fina, como a orelha, some */
        for (int i = 0; i < w->nv; i++) n[i] = 0;
        for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { const int a = w->t[i][k]; far[a] += an_len(an_sub(w->v[w->t[i][(k + 1) % 3]], w->v[a])); n[a]++; }
        for (int i = 0; i < w->nv; i++) far[i] = fmax(.0025, n[i] ? .5 * far[i] / n[i] : 0);
        memset(bad, 1, (size_t)w->nv); memcpy(v0, w->v, sizeof *v0 * (size_t)w->nv);
        for (int r = 0; r < 24; r++) {
            for (int i = 0; i < w->nv; i++) if (bad[i]) { const int m = an_pick(f, w->v[i], .012, idx); g[i] = an_unit(an_grad(f, w->v[i], idx, m, .0012)); }
            memset(bad, 0, (size_t)w->nv); int left = 0;
            for (int i = 0; i < w->nt; i++) { const int *t = w->t[i]; if (an_dot(an_tnorm(w->v, t), an_add(g[t[0]], an_add(g[t[1]], g[t[2]]))) < 0) { bad[t[0]] = bad[t[1]] = bad[t[2]] = 1; left++; } }
            if (!left) break;
            for (int i = 0; i < w->nv; i++) { s[i] = an_v(0, 0, 0); n[i] = 0; }
            for (int i = 0; i < w->nt; i++) for (int k = 0; k < 3; k++) { const int a = w->t[i][k]; if (!bad[a]) continue; s[a] = an_add(s[a], an_add(w->v[w->t[i][(k + 1) % 3]], w->v[w->t[i][(k + 2) % 3]])); n[a] += 2; }
            for (int i = 0; i < w->nv; i++) if (bad[i] && n[i]) { w->v[i] = an_mix(w->v[i], an_mul(s[i], 1. / n[i]), .6); { const AnV d = an_sub(w->v[i], v0[i]); const double l = an_len(d); if (l > far[i]) w->v[i] = an_mad(v0[i], d, far[i] / l); } if (w->sym[i]) w->v[i].x = 0; else if (w->v[i].x < 2e-4) w->v[i].x = 2e-4; }
        }
    }
    free(far); free(g); free(v0); free(bad); free(s); free(n);
}
/* volume, centro de massa e volume por osso, contando a ocupacao suave da grade; o lado direito vem por simetria de quem chama */
static double an_volume(const AnField *f, AnV lo, AnV hi, double h, double *bv, AnV *bc, int nb) {
    double V = 0; uint16_t idx[AN_MAXPRIM]; enum { B = 4 };
    if (bv) for (int i = 0; i < nb; i++) { bv[i] = 0; bc[i] = an_v(0, 0, 0); }
    for (double z = lo.z; z < hi.z; z += B * h) for (double y = lo.y; y < hi.y; y += B * h) for (double x = 0; x < hi.x; x += B * h) {
        const double r = B * h * .87; const AnV c = an_v(x + B * h / 2, y + B * h / 2, z + B * h / 2); const int n = an_pick(f, c, r, idx); if (!n) continue;
        int cown; const double cd = an_eval_set(f, c, idx, n, -1, &cown); if (cd > r * 1.7) continue;
        if (cd < -r * 1.7) { const double v = B * B * B * h * h * h * 2; V += v; if (bv && cown >= 0 && cown < nb) { bv[cown] += v; bc[cown] = an_mad(bc[cown], c, v); } continue; }      /* bloco todo dentro */
        for (int k = 0; k < B * B * B; k++) {
            const AnV p = an_v(x + (k % B + .5) * h, y + (k / B % B + .5) * h, z + (k / (B * B) + .5) * h); int own; const double d = an_eval_set(f, p, idx, n, -1, &own), o = an_clamp(.5 - d / h, 0, 1); if (o <= 0) continue;
            const double v = o * h * h * h * 2; V += v; if (bv && own >= 0 && own < nb) { bv[own] += v; bc[own] = an_mad(bc[own], p, v); }
        }
    }
    return V;
}
