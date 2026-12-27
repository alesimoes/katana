/* ---------- compute/phys_surface.c: codigo de superficie rotacionado com emparelhamento de peso minimo ----------
 * Decodificador: grafo dos defeitos (espaco e tempo), emparelhamento perfeito de peso minimo pelo algoritmo das flores de Edmonds
 * (O(n^3), pesos inteiros, exato). Ruido: inversao p por qubit e por rodada, leitura errada q por verificacao. */
typedef struct { int u, v; long long w; } BmE;
typedef struct { int cap, n, nx, qh, qt, tick; BmE *g; long long *lab; int *match, *slack, *st, *pa, *ff, *S, *vis, *fl, *fn, *q; } Bm;      /* fl: vertices das flores, fn: quantos */
#define BG(a, b) m->g[(size_t)(a) * m->cap + (b)]
#define BF(a, i) m->fl[(size_t)(a) * m->cap + (i)]
#define BFF(a, i) m->ff[(size_t)(a) * m->cap + (i)]
static Bm bm_new(Ph *p, int n) {      /* ate n vertices, numerados de 1 */
    Bm b = {0}; Bm *m = &b; const int c = m->cap = 2 * n + 2; const size_t C = (size_t)c;
    b.g = PH_NEW(p, BmE, C * C); b.fl = PH_NEW(p, int, C * C); b.ff = PH_NEW(p, int, C * C); b.lab = PH_NEW(p, long long, C); int **a[] = {&b.match, &b.slack, &b.st, &b.pa, &b.S, &b.vis, &b.fn};
    for (size_t i = 0; i < sizeof a / sizeof *a; i++) *a[i] = PH_NEW(p, int, C);
    b.q = PH_NEW(p, int, C * 4 + 16); return b;
}
static inline long long bm_d(Bm *m, BmE e) { return m->lab[e.u] + m->lab[e.v] - 2 * BG(e.u, e.v).w; }
static void bm_upd(Bm *m, int u, int x) { if (!m->slack[x] || bm_d(m, BG(u, x)) < bm_d(m, BG(m->slack[x], x))) m->slack[x] = u; }
static void bm_setslack(Bm *m, int x) { m->slack[x] = 0; for (int u = 1; u <= m->n; u++) if (BG(u, x).w > 0 && m->st[u] != x && m->S[m->st[u]] == 0) bm_upd(m, u, x); }
static void bm_push(Bm *m, int x) { if (x <= m->n) { m->q[m->qt++] = x; if (m->qt == m->cap * 4) m->qt = 0; } else for (int i = 0; i < m->fn[x]; i++) bm_push(m, BF(x, i)); }
static void bm_setst(Bm *m, int x, int b) { m->st[x] = b; if (x > m->n) for (int i = 0; i < m->fn[x]; i++) bm_setst(m, BF(x, i), b); }
static int bm_pr(Bm *m, int b, int xr) {
    int pr = 0; while (BF(b, pr) != xr) pr++;
    if (!(pr & 1)) return pr;
    for (int i = 1, j = m->fn[b] - 1; i < j; i++, j--) { const int t = BF(b, i); BF(b, i) = BF(b, j); BF(b, j) = t; }
    return m->fn[b] - pr;
}
static void bm_setmatch(Bm *m, int u, int v) {
    m->match[u] = BG(u, v).v; if (u <= m->n) return;
    const BmE e = BG(u, v); const int xr = BFF(u, e.u), pr = bm_pr(m, u, xr), k = m->fn[u];
    for (int i = 0; i < pr; i++) bm_setmatch(m, BF(u, i), BF(u, i ^ 1));
    bm_setmatch(m, xr, v);
    for (int r = 0; r < pr; r++) { const int t = BF(u, 0); memmove(&BF(u, 0), &BF(u, 1), sizeof(int) * (size_t)(k - 1)); BF(u, k - 1) = t; }
}
static void bm_augment(Bm *m, int u, int v) { for (;;) { const int x = m->st[m->match[u]]; bm_setmatch(m, u, v); if (!x) return; bm_setmatch(m, x, m->st[m->pa[x]]); u = m->st[m->pa[x]]; v = x; } }
static int bm_lca(Bm *m, int u, int v) {
    for (++m->tick; u || v;) { if (u) { if (m->vis[u] == m->tick) return u; m->vis[u] = m->tick; u = m->st[m->match[u]]; if (u) u = m->st[m->pa[u]]; } const int t = u; u = v; v = t; }
    return 0;
}
static void bm_blossom(Bm *m, int u, int lca, int v) {
    int b = m->n + 1; while (b <= m->nx && m->st[b]) b++;
    if (b > m->nx) m->nx++;
    m->lab[b] = 0; m->S[b] = 0; m->match[b] = m->match[lca]; int k = 0; BF(b, k++) = lca;
    for (int x = u, y; x != lca; x = m->st[m->pa[y]]) { BF(b, k++) = x; BF(b, k++) = y = m->st[m->match[x]]; bm_push(m, y); }
    for (int i = 1, j = k - 1; i < j; i++, j--) { const int t = BF(b, i); BF(b, i) = BF(b, j); BF(b, j) = t; }
    for (int x = v, y; x != lca; x = m->st[m->pa[y]]) { BF(b, k++) = x; BF(b, k++) = y = m->st[m->match[x]]; bm_push(m, y); }
    m->fn[b] = k; bm_setst(m, b, b);
    for (int x = 1; x <= m->nx; x++) BG(b, x).w = BG(x, b).w = 0;
    for (int x = 1; x <= m->n; x++) BFF(b, x) = 0;
    for (int i = 0; i < k; i++) { const int s = BF(b, i);
        for (int x = 1; x <= m->nx; x++) if (BG(b, x).w == 0 || bm_d(m, BG(s, x)) < bm_d(m, BG(b, x))) { BG(b, x) = BG(s, x); BG(x, b) = BG(x, s); }
        for (int x = 1; x <= m->n; x++) if (BFF(s, x)) BFF(b, x) = s; }
    bm_setslack(m, b);
}
static void bm_expand(Bm *m, int b) {
    for (int i = 0; i < m->fn[b]; i++) bm_setst(m, BF(b, i), BF(b, i));
    const int xr = BFF(b, BG(b, m->pa[b]).u), pr = bm_pr(m, b, xr);
    for (int i = 0; i < pr; i += 2) { const int s = BF(b, i), t = BF(b, i + 1); m->pa[s] = BG(t, s).u; m->S[s] = 1; m->S[t] = 0; m->slack[s] = 0; bm_setslack(m, t); bm_push(m, t); }
    m->S[xr] = 1; m->pa[xr] = m->pa[b];
    for (int i = pr + 1; i < m->fn[b]; i++) { const int s = BF(b, i); m->S[s] = -1; bm_setslack(m, s); }
    m->st[b] = 0;
}
static int bm_edge(Bm *m, BmE e) {
    const int u = m->st[e.u], v = m->st[e.v];
    if (m->S[v] == -1) { m->pa[v] = e.u; m->S[v] = 1; const int nu = m->st[m->match[v]]; m->slack[v] = m->slack[nu] = 0; m->S[nu] = 0; bm_push(m, nu); }
    else if (m->S[v] == 0) { const int l = bm_lca(m, u, v); if (!l) { bm_augment(m, u, v); bm_augment(m, v, u); return 1; } bm_blossom(m, u, l, v); }
    return 0;
}
static int bm_phase(Bm *m) {
    for (int x = 1; x <= m->nx; x++) { m->S[x] = -1; m->slack[x] = 0; }
    m->qh = m->qt = 0;
    for (int x = 1; x <= m->nx; x++) if (m->st[x] == x && !m->match[x]) { m->pa[x] = 0; m->S[x] = 0; bm_push(m, x); }
    if (m->qh == m->qt) return 0;
    for (;;) {
        while (m->qh != m->qt) {
            const int u = m->q[m->qh++]; if (m->qh == m->cap * 4) m->qh = 0;
            if (m->S[m->st[u]] == 1) continue;
            for (int v = 1; v <= m->n; v++) if (BG(u, v).w > 0 && m->st[u] != m->st[v]) { if (bm_d(m, BG(u, v)) == 0) { if (bm_edge(m, BG(u, v))) return 1; } else bm_upd(m, u, m->st[v]); }
        }
        long long d = 1ll << 60;
        for (int b = m->n + 1; b <= m->nx; b++) if (m->st[b] == b && m->S[b] == 1 && m->lab[b] / 2 < d) d = m->lab[b] / 2;
        for (int x = 1; x <= m->nx; x++) if (m->st[x] == x && m->slack[x] && m->S[x] != 1) { long long q = bm_d(m, BG(m->slack[x], x)); if (m->S[x] == 0) q /= 2; if (q < d) d = q; }
        for (int u = 1; u <= m->n; u++) { if (m->S[m->st[u]] == 0) { if (m->lab[u] <= d) return 0; m->lab[u] -= d; } else if (m->S[m->st[u]] == 1) m->lab[u] += d; }
        for (int b = m->n + 1; b <= m->nx; b++) if (m->st[b] == b) { if (m->S[b] == 0) m->lab[b] += 2 * d; else if (m->S[b] == 1) m->lab[b] -= 2 * d; }
        m->qh = m->qt = 0;
        for (int x = 1; x <= m->nx; x++) if (m->st[x] == x && m->slack[x] && m->st[m->slack[x]] != x && bm_d(m, BG(m->slack[x], x)) == 0) if (bm_edge(m, BG(m->slack[x], x))) return 1;
        for (int b = m->n + 1; b <= m->nx; b++) if (m->st[b] == b && m->S[b] == 1 && m->lab[b] == 0) bm_expand(m, b);
    }
}
/* n par, custo c(i, j) >= 0 em 0..n-1; mate[i] = par de i. Peso = constante - custo: o peso maximo e o emparelhamento perfeito de custo minimo */
static void bm_perfect(Bm *m, int n, const long long *c, int *mate) {
    long long hi = 0; for (int i = 0; i < n * n; i++) if (c[i] > hi) hi = c[i];
    const long long K = (hi + 1) * (n + 2);
    m->n = m->nx = n; const int T = 2 * n + 1 < m->cap ? 2 * n + 1 : m->cap - 1;
    for (int u = 0; u <= T; u++) { m->st[u] = u <= n ? u : 0; m->match[u] = 0; m->fn[u] = 0; m->pa[u] = 0; m->slack[u] = 0; m->S[u] = 0; for (int v = 0; v <= T; v++) BG(u, v) = (BmE){u, v, 0}; }
    for (int u = 1; u <= n; u++) { for (int v = 1; v <= n; v++) { BFF(u, v) = u == v ? u : 0; if (u != v) BG(u, v).w = K - c[(u - 1) * n + v - 1]; } m->lab[u] = K; }
    while (bm_phase(m)) {}
    for (int u = 1; u <= n; u++) mate[u - 1] = m->match[u] - 1;
}
#undef BG
#undef BF
#undef BFF

typedef struct { int d, nc, *ca, *cb; uint8_t *cut; int *dist, *bd; uint8_t *par, *bpar; } PhSurf;      /* ca, cb: as verificacoes de cada qubit (-1 = borda); cut: qubit na coluna 0 */
static PhSurf sf_new(Ph *p, int d) {      /* verificacoes que veem erros X; a borda aberta fica a esquerda e a direita */
    PhSurf s = {0}; s.d = d; const int n = d * d; int *id = PH_NEW(p, int, (d + 1) * (d + 1)); s.ca = PH_NEW(p, int, n); s.cb = PH_NEW(p, int, n); s.cut = PH_NEW(p, uint8_t, n);
    for (int i = 0; i <= d; i++) for (int j = 0; j <= d; j++) id[i * (d + 1) + j] = !((i + j) & 1) && j > 0 && j < d ? s.nc++ : -1;
    for (int r = 0; r < d; r++) for (int c = 0; c < d; c++) { int k[2] = {-1, -1}, q = 0; for (int i = r; i <= r + 1; i++) for (int j = c; j <= c + 1; j++) if (id[i * (d + 1) + j] >= 0 && q < 2) k[q++] = id[i * (d + 1) + j]; s.ca[r * d + c] = k[0]; s.cb[r * d + c] = k[1]; s.cut[r * d + c] = c == 0; }
    const int N = s.nc; s.dist = PH_NEW(p, int, N * N); s.par = PH_NEW(p, uint8_t, N * N); s.bd = PH_NEW(p, int, N); s.bpar = PH_NEW(p, uint8_t, N); int *q = PH_NEW(p, int, N);
    for (int a = 0; a < N; a++) {      /* busca em largura sem passar pela borda */
        int *D = s.dist + a * N, h = 0, t = 0; for (int i = 0; i < N; i++) D[i] = -1;
        D[a] = 0; q[t++] = a; s.bd[a] = 1 << 28;
        while (h < t) { const int u = q[h++]; for (int e = 0; e < n; e++) { if (s.ca[e] != u && s.cb[e] != u) continue; const int v = s.ca[e] == u ? s.cb[e] : s.ca[e]; const uint8_t pr = s.par[a * N + u] ^ s.cut[e]; if (v < 0) { if (D[u] + 1 < s.bd[a]) { s.bd[a] = D[u] + 1; s.bpar[a] = pr; } } else if (D[v] < 0) { D[v] = D[u] + 1; s.par[a * N + v] = pr; q[t++] = v; } } }
    }
    return s;
}
typedef struct { Bm m; int cap; int *def, *mate; long long *c; uint8_t *par; } PhDec;
static PhDec sf_dec(Ph *p, int cap) { PhDec d = {bm_new(p, cap + 1), cap, PH_NEW(p, int, cap + 1), PH_NEW(p, int, cap + 1), PH_NEW(p, long long, (size_t)(cap + 1) * (size_t)(cap + 1)), PH_NEW(p, uint8_t, (size_t)(cap + 1) * (size_t)(cap + 1))}; return d; }
/* k defeitos (indice = rodada * nc + verificacao) -> paridade da correcao na coluna 0; ws e wt = pesos inteiros de espaco e tempo */
static int sf_decode(const PhSurf *s, PhDec *d, int k, long long ws, long long wt) {
    if (!k) return 0;
    const int n = k + (k & 1), N = s->nc;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
        long long w = 0; uint8_t pr = 0;
        if (i != j) {
            const int a = i < k ? d->def[i] : -1, b = j < k ? d->def[j] : -1;
            if (a < 0 || b < 0) { const int u = (a < 0 ? b : a) % N; w = ws * s->bd[u]; pr = s->bpar[u]; }
            else { const int u = a % N, v = b % N; const long long dt = llabs((long long)(a / N) - b / N) * wt, x = ws * s->dist[u * N + v] + dt, y = ws * (s->bd[u] + s->bd[v]); if (s->dist[u * N + v] >= 0 && x <= y) { w = x; pr = s->par[u * N + v]; } else { w = y; pr = s->bpar[u] ^ s->bpar[v]; } }
        }
        d->c[i * n + j] = w; d->par[i * n + j] = pr;
    }
    bm_perfect(&d->m, n, d->c, d->mate); int par = 0;
    for (int i = 0; i < n; i++) if (d->mate[i] > i) par ^= d->par[i * n + d->mate[i]];
    return par;
}
/* erro dado (uma rodada, leitura perfeita): 1 = erro logico */
static int sf_one(const PhSurf *s, PhDec *d, const uint8_t *e, uint8_t *syn) {
    int par = 0, k = 0; memset(syn, 0, (size_t)s->nc); for (int q = 0; q < s->d * s->d; q++) if (e[q]) { if (s->ca[q] >= 0) syn[s->ca[q]] ^= 1; if (s->cb[q] >= 0) syn[s->cb[q]] ^= 1; par ^= s->cut[q]; }
    for (int i = 0; i < s->nc; i++) if (syn[i]) d->def[k++] = i;
    return par ^ sf_decode(s, d, k, 1, 1);
}
static double sf_rate(Ph *p, int dist, double pe, double q, int rounds, long shots, double *se, long *done) {
    PhBlk *mk = ph_mark(p); const PhSurf s = sf_new(p, dist); const int n = dist * dist, N = s.nc, R = rounds; int cap = N * (R + 1); if (cap > 1200) cap = 1200;
    PhDec d = sf_dec(p, cap); uint8_t *syn = PH_NEW(p, uint8_t, N), *prev = PH_NEW(p, uint8_t, N); long f = 0, k = 0;
    const double lp = log((1 - pe) / pe), lq = q > 0 ? log((1 - q) / q) : 0; const long long ws = pe >= 0.5 ? 1 : llround(1000 * lp / fmax(lp, lq)) + 1, wt = q > 0 ? llround(1000 * lq / fmax(lp, lq)) + 1 : 1;
    for (; k < shots; k++) {
        if (ph_late(p) && k) break;
        int par = 0, nd = 0; memset(syn, 0, (size_t)N); memset(prev, 0, (size_t)N);
        for (int r = 0; r <= R; r++) {      /* R rodadas com ruido e uma leitura final perfeita (com q = 0, so uma rodada) */
            if (r < R) for (int e = 0; e < n; e++) if (ph_u(p) < pe) { if (s.ca[e] >= 0) syn[s.ca[e]] ^= 1; if (s.cb[e] >= 0) syn[s.cb[e]] ^= 1; par ^= s.cut[e]; }
            for (int i = 0; i < N; i++) { const uint8_t m = syn[i] ^ (r < R && q > 0 && ph_u(p) < q); if (m != prev[i]) { if (nd >= cap) ph_fail(p, "too many defects (noise too high for this size)"); d.def[nd++] = r * N + i; } prev[i] = m; }
        }
        f += par ^ sf_decode(&s, &d, nd, ws, wt);
    }
    ph_release(p, mk); const double x = (double)f / (double)k; *se = sqrt(fmax(x * (1 - x), 1.0 / (double)k * (f == 0)) / (double)k); *done = k; return x;
}
static void ph_do_surface(Ph *p) {
    int nd, np; double dd[] = {3, 5, 7}, pd[] = {0.02, 0.05, 0.08, 0.10, 0.12}, *ds = ph_vec(p, "distances", &nd), *ps = ph_vec(p, "p_values", &np), one, onep;
    if (ph_has(p, "distance")) { one = ph_need(p, "distance"); ds = &one; nd = 1; }
    if (ph_has(p, "p")) { onep = ph_need(p, "p"); ps = &onep; np = 1; }
    if (!ds) { ds = dd; nd = 3; }
    const double q = ph_num(p, "measurement_error", 0); if (q < 0 || q >= 0.5) ph_fail(p, "\"measurement_error\" must be from 0 to below 0.5");
    if (!ps) { ps = pd; np = 5; if (q > 0) for (int i = 0; i < 5; i++) ps[i] = 0.01 * (i + 1); }
    const long shots = ph_int(p, "shots", 4000, 1, 100000000); const int rd = ph_int(p, "rounds", 0, 0, 100);
    ph_p(p, "rotated surface code, minimum-weight perfect matching (exact blossom), bit flips p per qubit%s", q > 0 ? " and round" : "");
    if (q > 0) ph_p(p, ", wrong syndrome bit %g, %s rounds plus a final perfect readout", q, rd ? "the given" : "d"); else ph_p(p, ", perfect syndrome");
    ph_p(p, "\nThe phase-flip sector behaves the same by symmetry. For depolarizing noise P use p = 2P/3.\nlogical error rate (+- standard error):\n   p");
    for (int i = 0; i < nd; i++) { if (ds[i] != floor(ds[i]) || ds[i] < 2 || ds[i] > 25) ph_fail(p, "distances must be integers from 2 to 25"); ph_p(p, "  | d=%d (%d data, %d checks)", (int)ds[i], (int)(ds[i] * ds[i]), (int)(ds[i] * ds[i]) - 1); }
    const double t0 = ph_clock(), tot = p->tmax; long mn = shots;
    for (int j = 0; j < np; j++) {
        if (!(ps[j] > 0 && ps[j] <= 0.5)) ph_fail(p, "p must be above 0 and at most 0.5");
        ph_p(p, "\n%g", ps[j]);
        for (int i = 0; i < nd; i++) { const int left = np * nd - j * nd - i; p->tmax = ph_clock() - p->t0 + (tot * 0.95 - (ph_clock() - p->t0)) / left; double se; long k; const double r = sf_rate(p, (int)ds[i], ps[j], q, q > 0 ? rd ? rd : (int)ds[i] : 1, shots, &se, &k); if (k < mn) mn = k; ph_p(p, "  | %.5f +- %.5f", r, se); }
    }
    p->tmax = tot; ph_p(p, "\nshots per point: %ld%s (%.1f s)\nthreshold known for this decoder: %s\nBelow it a larger distance lowers the logical rate; above it, raises it.\n", mn, mn < shots ? " at least, limited by time" : "", ph_clock() - t0, q > 0 ? "about 2.9% with measurement error equal to p" : "about 10.3%");
}
