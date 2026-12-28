/* ---------- compute/phys_tn.c: redes tensoriais em cadeia (MPS): circuitos com muitos qubits e DMRG de dois sitios ---------- */
typedef struct { int l, r; PhC *a; } MpSite;      /* a[(x * 2 + s) * r + y] */
typedef struct { Ph *p; int n, c, chi, top; MpSite *s; double cut, fid; } Mps;      /* c = centro ortogonal */
static void mp_set(Mps *m, int i, int l, int r, PhC *a) { free(m->s[i].a); m->s[i] = (MpSite){l, r, a}; }
static void *mp_alloc(Ph *p, size_t n, size_t sz) { void *q = calloc(n, sz); if (!q) ph_fail(p, "out of memory"); return q; }
static void mp_free(Mps *m) { for (int i = 0; i < m->n; i++) { free(m->s[i].a); m->s[i].a = NULL; } }
/* theta (2l x 2r) -> sitios i, i+1 com o centro em i (to = 0) ou i+1 (to = 1) */
static void mp_split(Mps *m, int i, int l, int r, const PhC *th, int to) {
    Ph *p = m->p; PhBlk *mk = ph_mark(p); const int M = 2 * l, N = 2 * r, K = M < N ? M : N; PhC *u = PH_NEW(p, PhC, M * K), *v = PH_NEW(p, PhC, K * N); double *s = PH_NEW(p, double, K), tot = 0, keep = 0;
    ph_svd(p, M, N, th, u, s, v); for (int k = 0; k < K; k++) tot += s[k] * s[k];
    int c = K; double tail = 0; while (c > 1 && (c > m->chi || tail + s[c - 1] * s[c - 1] <= m->cut * tot)) { tail += s[c - 1] * s[c - 1]; c--; }
    keep = tot - tail; m->fid *= keep / tot; const double nr = 1 / sqrt(keep); if (c > m->top) m->top = c;
    PhC *a = (PhC *)mp_alloc(p, (size_t)(M * c), sizeof *a), *b = (PhC *)mp_alloc(p, (size_t)(c * N), sizeof *b);
    for (int x = 0; x < M; x++) for (int k = 0; k < c; k++) a[x * c + k] = u[x * K + k] * (to ? 1 : s[k] * nr);
    for (int k = 0; k < c; k++) for (int y = 0; y < N; y++) b[k * N + y] = v[k * N + y] * (to ? s[k] * nr : 1);      /* (k, s, y): indice (k * 2 + s) * r + y */
    mp_set(m, i, l, c, a); mp_set(m, i + 1, c, r, b); m->c = i + to; ph_release(p, mk);
}
static void mp_theta(const Mps *m, int i, PhC *th) {      /* th[(x*2+s1) * 2r + s2*r + y] */
    const MpSite *A = &m->s[i], *B = &m->s[i + 1]; const int N = 2 * B->r; memset(th, 0, (size_t)(2 * A->l) * (size_t)N * sizeof *th);
    for (int x = 0; x < 2 * A->l; x++) for (int k = 0; k < A->r; k++) { const PhC z = A->a[x * A->r + k]; if (ph_abs2(z) == 0) continue; const PhC *b = B->a + (size_t)k * N; PhC *t = th + (size_t)x * N; for (int y = 0; y < N; y++) t[y] += z * b[y]; }
}
static void mp_move(Mps *m, int to) {
    while (m->c != to) { const int i = m->c < to ? m->c : m->c - 1, d = m->c < to; PhBlk *mk = ph_mark(m->p); PhC *th = PH_NEW(m->p, PhC, 4 * m->s[i].l * m->s[i + 1].r); mp_theta(m, i, th); mp_split(m, i, m->s[i].l, m->s[i + 1].r, th, d); ph_release(m->p, mk); }
}
static Mps mp_new(Ph *p, int n, int chi, double cut) {
    Mps m = {p, n, 0, chi, 1, PH_NEW(p, MpSite, n), cut, 1};
    for (int i = 0; i < n; i++) { m.s[i] = (MpSite){1, 1, (PhC *)mp_alloc(p, 2, sizeof(PhC))}; m.s[i].a[0] = 1; }
    return m;
}
static void mp_g1(Mps *m, int q, const PhC *g) { MpSite *s = &m->s[q]; for (int x = 0; x < s->l; x++) for (int y = 0; y < s->r; y++) { PhC *a = &s->a[2 * x * s->r + y], *b = a + s->r; const PhC u = *a, v = *b; *a = g[0] * u + g[1] * v; *b = g[2] * u + g[3] * v; } }
static void mp_g2(Mps *m, int i, const PhC *g, int flip) {      /* porta 4x4 (indice = a + 2b) em i, i+1; flip: a = i+1 */
    mp_move(m, m->c <= i ? i : i + 1); const int l = m->s[i].l, r = m->s[i + 1].r; PhBlk *mk = ph_mark(m->p); PhC *th = PH_NEW(m->p, PhC, 4 * l * r); mp_theta(m, i, th);
    for (int x = 0; x < l; x++) for (int y = 0; y < r; y++) {
        PhC v[4]; PhC *e[4]; for (int k = 0; k < 4; k++) { const int a = k & 1, b = k >> 1, s1 = flip ? b : a, s2 = flip ? a : b; e[k] = &th[(size_t)(x * 2 + s1) * 2 * r + s2 * r + y]; v[k] = *e[k]; }
        for (int k = 0; k < 4; k++) { PhC s = 0; for (int j = 0; j < 4; j++) s += g[k * 4 + j] * v[j]; *e[k] = s; }
    }
    mp_split(m, i, l, r, th, 1); ph_release(m->p, mk);
}
static void mp_run(Mps *m, const PhGate *g, int ng) {
    PhC sw[16], u[16]; ph_gate_mat(PG_SWAP, 0, sw);
    for (int k = 0; k < ng; k++) {
        ph_deadline(m->p); const int d = ph_gate_mat(g[k].op, g[k].th, u);
        if (!d) ph_fail(m->p, "mps_circuit applies gates only: leave M and R out and use \"shots\", \"observables\" or \"amplitudes\"");
        if (d == 2) { mp_g1(m, g[k].a, u); continue; }
        int a = g[k].a, b = g[k].b; const int lo = a < b ? a : b, hi = a < b ? b : a;
        for (int i = hi - 1; i > lo; i--) mp_g2(m, i, sw, 0);      /* traz o qubit distante para o lado */
        mp_g2(m, lo, u, a > b);
        for (int i = lo + 1; i < hi; i++) mp_g2(m, i, sw, 0);
    }
}
static PhC mp_amp(Ph *p, const Mps *m, const char *bits) {
    PhBlk *mk = ph_mark(p); PhC *v = PH_NEW(p, PhC, m->chi * 2 + 2), *w = PH_NEW(p, PhC, m->chi * 2 + 2); v[0] = 1;
    for (int i = 0; i < m->n; i++) { const MpSite *s = &m->s[i]; const int b = bits[i] == '1'; for (int y = 0; y < s->r; y++) { w[y] = 0; for (int x = 0; x < s->l; x++) w[y] += v[x] * s->a[(size_t)(x * 2 + b) * s->r + y]; } PhC *t = v; v = w; w = t; }
    const PhC r = v[0]; ph_release(p, mk); return r;
}
static PhC mp_expect(Mps *m, const uint8_t *P) {      /* P[i]: 0 I, 1 X, 2 Z, 3 Y */
    Ph *p = m->p; PhBlk *mk = ph_mark(p); const int C = m->top + 1; PhC *E = PH_NEW(p, PhC, C * C), *T = PH_NEW(p, PhC, 2 * C * C), *F = PH_NEW(p, PhC, C * C); E[0] = 1; int L = 1;
    for (int i = 0; i < m->n; i++) {
        const MpSite *s = &m->s[i]; const int l = s->l, r = s->r; (void)L;      /* T[a', s, y] = soma_a E[a', a] A[a, s, y] */
        for (int a = 0; a < l; a++) for (int t = 0; t < 2; t++) for (int y = 0; y < r; y++) { PhC z = 0; for (int b = 0; b < l; b++) z += E[a * l + b] * s->a[(size_t)(b * 2 + t) * r + y]; T[(a * 2 + t) * r + y] = z; }
        for (int y = 0; y < r * r; y++) F[y] = 0;
        for (int a = 0; a < l; a++) for (int t = 0; t < 2; t++) {      /* bra t, ket u = t (I, Z) ou 1 - t (X, Y) */
            const int u = P[i] & 1 ? 1 - t : t; const PhC f = P[i] == 0 || P[i] == 1 ? 1 : P[i] == 2 ? (t ? -1 : 1) : (t ? PH_C(0, 1) : PH_C(0, -1));
            for (int y = 0; y < r; y++) { const PhC z = f * ph_conj(s->a[(size_t)(a * 2 + t) * r + y]); if (ph_abs2(z) == 0) continue; for (int q = 0; q < r; q++) F[y * r + q] += z * T[(a * 2 + u) * r + q]; }
        }
        PhC *t = E; E = F; F = t; L = r;
    }
    const PhC r = E[0]; ph_release(p, mk); return r;
}
static double mp_entropy(Mps *m, int cut) {      /* entre cut-1 e cut, em bits */
    Ph *p = m->p; mp_move(m, cut); PhBlk *mk = ph_mark(p); const MpSite *s = &m->s[cut]; const int N = 2 * s->r, K = s->l < N ? s->l : N; PhC *u = PH_NEW(p, PhC, s->l * K), *v = PH_NEW(p, PhC, K * N); double *w = PH_NEW(p, double, K), e = 0;
    ph_svd(p, s->l, N, s->a, u, w, v); for (int k = 0; k < K; k++) { const double q = w[k] * w[k]; if (q > 1e-15) e -= q * log2(q); }
    ph_release(p, mk); return e < 1e-12 ? 0 : e;
}
static void mp_sample(Mps *m, char *o) {
    Ph *p = m->p; mp_move(m, 0); PhBlk *mk = ph_mark(p); PhC *v = PH_NEW(p, PhC, m->top + 1), *w = PH_NEW(p, PhC, 2 * (m->top + 1)); v[0] = 1;
    for (int i = 0; i < m->n; i++) { const MpSite *s = &m->s[i]; double q[2] = {0, 0}; for (int b = 0; b < 2; b++) for (int y = 0; y < s->r; y++) { PhC z = 0; for (int x = 0; x < s->l; x++) z += v[x] * s->a[(size_t)(x * 2 + b) * s->r + y]; w[b * s->r + y] = z; q[b] += ph_abs2(z); }
        const int b = ph_u(p) * (q[0] + q[1]) >= q[0]; const double nr = 1 / sqrt(q[b]); o[i] = (char)('0' + b); for (int y = 0; y < s->r; y++) v[y] = w[b * s->r + y] * nr; }
    o[m->n] = 0; ph_release(p, mk);
}
static void ph_do_mps(Ph *p) {
    int ng, n; const PhGate *g = ph_circuit(p, &ng, &n, 500); if (n < 2) ph_fail(p, "mps_circuit needs at least 2 qubits");
    const int chi = ph_int(p, "max_bond", 64, 1, 512); const double cut = ph_num(p, "cutoff", 1e-14); PhV v; char **bs = NULL; int na = 0, no = 0; uint8_t *ob = NULL; char **on = NULL;
    if (ph_get(p->in, "amplitudes", &v)) { PhV *it = ph_items(p, v, &na, "amplitudes"); bs = PH_NEW(p, char *, na + 1); for (int i = 0; i < na; i++) { bs[i] = ph_text(p, it[i]); if ((int)strlen(bs[i]) != n || strspn(bs[i], "01") != (size_t)n) ph_fail(p, "\"amplitudes\" takes bit strings of %d characters", n); } }
    if (ph_get(p->in, "observables", &v)) {
        PhV *it = ph_items(p, v, &no, "observables"); ob = PH_NEW(p, uint8_t, (size_t)no * (size_t)n + 1); on = PH_NEW(p, char *, no + 1);
        for (int i = 0; i < no; i++) { const char *s = on[i] = ph_text(p, it[i]); int sp = 0, q = 0; for (const char *c = s; *c; c++) sp |= isdigit((unsigned char)*c) != 0;
            for (const char *c = s; *c;) { if (isspace((unsigned char)*c)) { c++; continue; } const char *f = strchr("IXZY", toupper((unsigned char)*c)); if (!f) ph_fail(p, "'%.60s' is not a Pauli string", s); c++; if (sp) { char *e; const long l = strtol(c, &e, 10); if (e == c) ph_fail(p, "'%.60s': each letter needs its qubit number", s); q = l < 0 || l > n ? n : (int)l; c = e; } if (q >= n) ph_fail(p, "'%.60s' uses a qubit outside the circuit", s); ob[i * n + q++] = (uint8_t)(f - "IXZY"); } }
    }
    for (int i = 0; i < ng; i++) if (g[i].op == PG_M || g[i].op == PG_R) ph_fail(p, "mps_circuit applies gates only: leave M and R out and use \"shots\", \"observables\" or \"amplitudes\"");
    jmp_buf old; memcpy(old, p->jb, sizeof old); static Mps m; memset(&m, 0, sizeof m);      /* os tensores vivem fora da memoria da chamada: solta tambem no erro */
    if (setjmp(p->jb)) { if (m.s) mp_free(&m); memcpy(p->jb, old, sizeof old); longjmp(p->jb, 1); }
    m = mp_new(p, n, chi, cut); mp_run(&m, g, ng);
    ph_p(p, "matrix product state simulation: %d qubits, %d gates\nlargest bond dimension: %d (limit %d)\nestimated fidelity after truncation: %.10f%s\n", n, ng, m.top, chi, m.fid, m.fid < 0.999 ? " - raise max_bond for a more accurate result" : "");
    for (int i = 0; i < na; i++) { const PhC z = mp_amp(p, &m, bs[i]); ph_p(p, "amplitude <%s|psi> = ", bs[i]); if (ph_cabs(z) < 1e-6) ph_p(p, "%.6g%+.6gi", __real__ z, __imag__ z); else ph_pc(p, z); ph_p(p, ", probability %.8g\n", ph_abs2(z)); }
    for (int i = 0; i < no; i++) { const double e = __real__ mp_expect(&m, ob + i * n); ph_p(p, "<%s> = %.10g\n", on[i], fabs(e) < 1e-13 ? 0 : e); }
    ph_p(p, "entanglement entropy across the middle: %.8f bits\n", mp_entropy(&m, n / 2));
    const int sh = ph_int(p, "shots", 0, 0, 1000); char *o = PH_NEW(p, char, n + 1); if (sh) ph_p(p, "samples (qubit 0 first):\n"); for (int i = 0; i < sh; i++) { mp_sample(&m, o); ph_p(p, "  %s\n", o); }
    mp_free(&m); memcpy(p->jb, old, sizeof old);
}

/* ---------- modelos de spin 1/2 em operadores de Pauli: H = soma_ligacoes (jx XX + jy YY + jz ZZ) + soma_sitios (hx X + hz Z) ---------- */
typedef struct { double jx, jy, jz, hx, hz; } PhSpin;
static PhSpin sp_model(Ph *p, char *desc, size_t cap) {
    const char *m = ph_str(p, "model", "ising"); PhSpin s = {0};
    if (!strcmp(m, "ising")) { const double J = ph_num(p, "J", 1), h = ph_num(p, "h", 1), g = ph_num(p, "hz", 0); s.jz = -J; s.hx = -h; s.hz = -g; snprintf(desc, cap, "transverse-field Ising, H = -J sum Z Z - h sum X%s, J = %g, h = %g", g ? " - hz sum Z" : "", J, h); }
    else if (!strcmp(m, "heisenberg") || !strcmp(m, "xxz") || !strcmp(m, "xx")) {
        const double J = ph_num(p, "J", 1), D = !strcmp(m, "heisenberg") ? 1 : !strcmp(m, "xx") ? 0 : ph_num(p, "delta", 1), h = ph_num(p, "h", 0); s.jx = s.jy = J / 4; s.jz = J * D / 4; s.hz = -h / 2;
        snprintf(desc, cap, "%s, H = J sum (SxSx + SySy + Delta SzSz) - h sum Sz, S = sigma/2, J = %g, Delta = %g, h = %g", m, J, D, h);
    } else if (!strcmp(m, "custom")) { s.jx = ph_num(p, "jx", 0); s.jy = ph_num(p, "jy", 0); s.jz = ph_num(p, "jz", 0); s.hx = ph_num(p, "hx", 0); s.hz = ph_num(p, "hz", 0); snprintf(desc, cap, "H = sum (%g XX + %g YY + %g ZZ) + sum (%g X + %g Z), Pauli matrices", s.jx, s.jy, s.jz, s.hx, s.hz); }
    else ph_fail(p, "model must be ising, heisenberg, xxz, xx or custom");
    return s;
}
/* ---------- DMRG de dois sitios, tudo real (YY e real); MPO de dimensao 5: 0 = nada ainda, 1..3 = X, iY, Z abertos, 4 = pronto ---------- */
typedef struct { int l, r; double *a; } DmSite;
typedef struct { Ph *p; int n, chi; PhSpin h; DmSite *s; double **L, **R; int *dl; double trunc; int l, r; const double *EL, *ER; double *t1, *t2; } Dmrg;
#define DM_W 5
/* aplica o sitio do MPO da esquerda para a direita: out[w'] += op(w, w') in[w] sobre o indice de spin (st = passo do spin, cnt = quantos de cada) */
static void dm_term(const PhSpin *h, int w, int w2, double op[4], int *nz) {      /* op[s' * 2 + s] */
    static const double X[4] = {0, 1, 1, 0}, Y[4] = {0, 1, -1, 0}, Z[4] = {1, 0, 0, -1}, I[4] = {1, 0, 0, 1};      /* Y aqui e iY; YY = -(iY)(iY) */
    const double *o = NULL; double c = 1; *nz = 1; const double *B[3] = {X, Y, Z}; const double J[3] = {h->jx, -h->jy, h->jz};
    if ((w == 0 && w2 == 0) || (w == 4 && w2 == 4)) o = I;
    else if (w == 0 && w2 >= 1 && w2 <= 3) o = B[w2 - 1];
    else if (w2 == 4 && w >= 1 && w <= 3) { o = B[w - 1]; c = J[w - 1]; }
    else if (w == 0 && w2 == 4) { op[0] = h->hz; op[3] = -h->hz; op[1] = op[2] = h->hx; *nz = h->hz != 0 || h->hx != 0; return; }
    else { *nz = 0; return; }
    for (int i = 0; i < 4; i++) op[i] = c * o[i];
    if (c == 0) *nz = 0;
}
static void dm_site(const PhSpin *h, int A, int B, const double *in, double *out) {      /* in[w][a][s][b] -> out[w'][a][s'][b] */
    memset(out, 0, sizeof(double) * (size_t)DM_W * (size_t)A * 2 * (size_t)B); const size_t blk = (size_t)A * 2 * (size_t)B;
    for (int w = 0; w < DM_W; w++) for (int v = 0; v < DM_W; v++) { double o[4]; int nz; dm_term(h, w, v, o, &nz); if (!nz) continue; const double *x = in + (size_t)w * blk; double *y = out + (size_t)v * blk;
        for (int a = 0; a < A; a++) for (int t = 0; t < 2; t++) for (int s = 0; s < 2; s++) { const double c = o[t * 2 + s]; if (c == 0) continue; const double *q = x + (size_t)(a * 2 + s) * B; double *z = y + (size_t)(a * 2 + t) * B; for (int b = 0; b < B; b++) z[b] += c * q[b]; } }
}
/* E[w][a'][a] x in[a][m] -> out[w][a'][m] */
static void dm_left(int l, int M, const double *E, const double *in, double *out) {
    memset(out, 0, sizeof(double) * (size_t)DM_W * (size_t)l * (size_t)M);
    for (int w = 0; w < DM_W; w++) for (int a = 0; a < l; a++) { double *y = out + ((size_t)w * l + a) * M; for (int b = 0; b < l; b++) { const double c = E[((size_t)w * l + a) * l + b]; if (c == 0) continue; const double *x = in + (size_t)b * M; for (int k = 0; k < M; k++) y[k] += c * x[k]; } }
}
static void dm_apply(void *ctx, const double *x, double *y) {      /* H efetivo em theta[a][s1][s2][b] */
    Dmrg *d = (Dmrg *)ctx; const int l = d->l, r = d->r; dm_left(l, 4 * r, d->EL, x, d->t1); dm_site(&d->h, l, 2 * r, d->t1, d->t2); dm_site(&d->h, 2 * l, r, d->t2, d->t1);
    for (int w = 0; w < DM_W; w++) for (int m = 0; m < 4 * l; m++) { const double *u = d->t1 + ((size_t)w * 4 * l + m) * r; double *z = y + (size_t)m * r; for (int b = 0; b < r; b++) { const double c = u[b]; if (c == 0) continue; const double *e = d->ER + ((size_t)w * r + b) * r; for (int q = 0; q < r; q++) z[q] += c * e[q]; } }
}
static void dm_envl(Dmrg *d, int i) {      /* L[i+1] a partir de L[i] e do sitio i */
    Ph *p = d->p; PhBlk *mk = ph_mark(p); const DmSite *s = &d->s[i]; const int l = s->l, r = s->r; double *t1 = PH_NEW(p, double, DM_W * l * 2 * r), *t2 = PH_NEW(p, double, DM_W * l * 2 * r), *E = (double *)mp_alloc(p, (size_t)(DM_W * r * r), sizeof *E);
    dm_left(l, 2 * r, d->L[i], s->a, t1); dm_site(&d->h, l, r, t1, t2);
    for (int w = 0; w < DM_W; w++) for (int m = 0; m < 2 * l; m++) for (int a = 0; a < r; a++) { const double c = s->a[m * r + a]; if (c == 0) continue; const double *x = t2 + ((size_t)w * 2 * l + m) * r; double *y = E + ((size_t)w * r + a) * r; for (int b = 0; b < r; b++) y[b] += c * x[b]; }
    free(d->L[i + 1]); d->L[i + 1] = E; ph_release(p, mk);
}
static void dm_envr(Dmrg *d, int i) {      /* R[i] (a direita do sitio i-1) a partir de R[i+1] e do sitio i; R[w][ket][bra] com w = o que falta aplicar a direita */
    Ph *p = d->p; PhBlk *mk = ph_mark(p); const DmSite *s = &d->s[i]; const int l = s->l, r = s->r; const size_t L2 = (size_t)2 * l; double *t = PH_NEW(p, double, DM_W * 2 * l * r), *E = (double *)mp_alloc(p, (size_t)(DM_W * l * l), sizeof *E);
    for (int w = 0; w < DM_W; w++) for (size_t m = 0; m < L2; m++) for (int b = 0; b < r; b++) { const double c = s->a[m * r + b]; if (c == 0) continue; const double *e = d->R[i + 1] + ((size_t)w * r + b) * r; double *y = t + (w * L2 + m) * r; for (int q = 0; q < r; q++) y[q] += c * e[q]; }      /* t[w][a s][b'] */
    for (int w = 0; w < DM_W; w++) for (int v = 0; v < DM_W; v++) { double o[4]; int nz; dm_term(&d->h, w, v, o, &nz); if (!nz) continue;
        for (int a = 0; a < l; a++) for (int s0 = 0; s0 < 2; s0++) for (int s1 = 0; s1 < 2; s1++) { const double c = o[s1 * 2 + s0]; if (c == 0) continue; const double *x = t + (v * L2 + (size_t)(a * 2 + s0)) * r; for (int q = 0; q < l; q++) E[((size_t)w * l + a) * l + q] += c * ph_dot((size_t)r, x, s->a + (size_t)(q * 2 + s1) * r); } }
    free(d->R[i]); d->R[i] = E; ph_release(p, mk);
}
static void dm_put(Dmrg *d, int i, int l, int r, double *a) { free(d->s[i].a); d->s[i] = (DmSite){l, r, a}; }
/* theta -> dois sitios; right = 1 deixa o centro em i+1. Devolve a entropia do corte (bits) */
static double dm_split(Dmrg *d, int i, int l, int r, const double *th, int right) {
    Ph *p = d->p; PhBlk *mk = ph_mark(p); const int M = 2 * l, N = 2 * r, K = right ? M : N; double *rho = PH_NEW(p, double, (size_t)K * K), *w = PH_NEW(p, double, K), S = 0;
    if (right) { for (int a = 0; a < M; a++) for (int b = 0; b <= a; b++) rho[a * M + b] = rho[b * M + a] = ph_dot((size_t)N, th + (size_t)a * N, th + (size_t)b * N); }
    else for (int m = 0; m < M; m++) for (int a = 0; a < N; a++) { const double c = th[m * N + a]; if (c != 0) for (int b = 0; b < N; b++) rho[a * N + b] += c * th[m * N + b]; }
    ph_symeig(p, K, rho, w); int c = 0; double keep = 0; const int mx = K < d->chi ? K : d->chi; const int lim = M < N ? M : N;
    while (c < mx && c < lim) { const double q = w[K - 1 - c]; if (c && q < 1e-13) break; keep += q; if (q > 1e-15) S -= q * log2(q); c++; }
    if (1 - keep > d->trunc) d->trunc = 1 - keep;
    double *A = (double *)mp_alloc(p, (size_t)M * c, sizeof *A), *B = (double *)mp_alloc(p, (size_t)c * N, sizeof *B);
    if (right) { for (int m = 0; m < M; m++) for (int k = 0; k < c; k++) A[m * c + k] = rho[m * M + M - 1 - k]; for (int k = 0; k < c; k++) for (int m = 0; m < M; m++) { const double q = A[m * c + k]; for (int b = 0; b < N; b++) B[k * N + b] += q * th[m * N + b]; } }
    else { for (int k = 0; k < c; k++) for (int b = 0; b < N; b++) B[k * N + b] = rho[b * N + N - 1 - k]; for (int m = 0; m < M; m++) for (int k = 0; k < c; k++) A[m * c + k] = ph_dot((size_t)N, th + (size_t)m * N, B + (size_t)k * N); }
    double *Cn = right ? B : A; const size_t cn = right ? (size_t)c * N : (size_t)M * c; const double nr = 1 / sqrt(ph_dot(cn, Cn, Cn)); for (size_t k = 0; k < cn; k++) Cn[k] *= nr;
    dm_put(d, i, l, c, A); dm_put(d, i + 1, c, r, B); ph_release(p, mk); return S < 1e-12 ? 0 : S;
}
static void dm_ctr(const DmSite *s, const double *E, double *t) {      /* t[a'][s][y] = soma_a E[a'][a] A[a][s][y] */
    const int l = s->l, M = 2 * s->r; memset(t, 0, sizeof(double) * (size_t)(l * M));
    for (int a = 0; a < l; a++) for (int b = 0; b < l; b++) { const double c = E[a * l + b]; if (c != 0) for (int k = 0; k < M; k++) t[a * M + k] += c * s->a[b * M + k]; }
}
static void dm_close(const DmSite *s, const double *t, int z, double *E) {      /* fecha o sitio, com Z se z */
    const int r = s->r; memset(E, 0, sizeof(double) * (size_t)(r * r));
    for (int m = 0; m < 2 * s->l; m++) for (int x = 0; x < r; x++) { const double c = s->a[m * r + x] * (z && (m & 1) ? -1 : 1); if (c != 0) for (int y = 0; y < r; y++) E[x * r + y] += c * t[m * r + y]; }
}
static void dm_vals(const DmSite *s, const double *t, double *z, double *x) {      /* <Z> e <X> do sitio, com a direita ortonormal */
    const size_t r = (size_t)s->r; *z = *x = 0;
    for (int a = 0; a < s->l; a++) { const double *A = s->a + (size_t)(2 * a) * r, *T = t + (size_t)(2 * a) * r; *z += ph_dot(r, A, T) - ph_dot(r, A + r, T + r); *x += ph_dot(r, A, T + r) + ph_dot(r, A + r, T); }
}
static void dm_expect1(Dmrg *d, double *mx, double *mz, double *zz) {      /* por sitio, e <Z_c Z_i> com c = n/2 - n/4; centro ortogonal em 0 */
    Ph *p = d->p; const int c0 = d->n / 2 - d->n / 4; const size_t K = (size_t)d->chi * (size_t)d->chi; PhBlk *mk = ph_mark(p);
    double *I = PH_NEW(p, double, K), *C = PH_NEW(p, double, K), *t = PH_NEW(p, double, 2 * K), u; I[0] = 1;
    for (int i = 0; i < d->n; i++) {
        const DmSite *s = &d->s[i];
        if (i > c0) { dm_ctr(s, C, t); dm_vals(s, t, &zz[i], &u); dm_close(s, t, 0, C); }
        dm_ctr(s, I, t); dm_vals(s, t, &mz[i], &mx[i]); if (i == c0) dm_close(s, t, 1, C);
        dm_close(s, t, 0, I);
    }
    ph_release(p, mk);
}
typedef struct { double e, trunc, S, de; int chi, sweeps, conv; double *mx, *mz, *zz; } PhDm;
static PhDm dm_ground(Ph *p, int n, PhSpin h, int chi, int sweeps) {
    static Dmrg D; Dmrg *d = &D; memset(d, 0, sizeof *d); PhDm o = {0}; d->p = p; d->n = n; d->chi = chi; d->h = h;
    o.mx = PH_NEW(p, double, n); o.mz = PH_NEW(p, double, n); o.zz = PH_NEW(p, double, n); d->s = PH_NEW(p, DmSite, n); d->L = PH_NEW(p, double *, n + 2); d->R = PH_NEW(p, double *, n + 2);
    jmp_buf old; memcpy(old, p->jb, sizeof old); volatile int bad = setjmp(p->jb);
    if (!bad) {
        const int c0 = chi < 8 ? chi : 8;      /* partida: tensores sorteados, ortonormalizados a direita */
        for (int i = 0; i < n; i++) { const double lg = i < 20 ? pow(2, i) : 1e6, rg = n - i < 20 ? pow(2, n - i) : 1e6, lm = i + 1 < 20 ? pow(2, i + 1) : 1e6, rm = n - i - 1 < 20 ? pow(2, n - i - 1) : 1e6; const int l = (int)fmin(c0, fmin(lg, rg)), r = (int)fmin(c0, fmin(lm, rm)); d->s[i] = (DmSite){l, r, (double *)mp_alloc(p, (size_t)(2 * l * r), sizeof(double))}; for (int k = 0; k < 2 * l * r; k++) d->s[i].a[k] = ph_u(p) - 0.5; }
        d->L[0] = (double *)mp_alloc(p, DM_W, sizeof(double)); d->L[0][0] = 1; d->R[n] = (double *)mp_alloc(p, DM_W, sizeof(double)); d->R[n][4] = 1;
        for (int i = n - 1; i > 0; i--) {      /* Gram-Schmidt nas linhas do sitio i, resto para i-1 */
            DmSite *s = &d->s[i], *q = &d->s[i - 1]; const int l = s->l, M = 2 * s->r; PhBlk *mk = ph_mark(p); double *G = PH_NEW(p, double, l * l), *na = PH_NEW(p, double, 2 * q->l * l);
            for (int a = 0; a < l; a++) { double *x = s->a + (size_t)a * M; for (int t = 0; t < 2; t++) for (int b = 0; b < a; b++) { const double c = ph_dot((size_t)M, x, s->a + (size_t)b * M); G[a * l + b] += c; for (int k = 0; k < M; k++) x[k] -= c * s->a[(size_t)b * M + k]; } const double nr = sqrt(ph_dot((size_t)M, x, x)); G[a * l + a] = nr; for (int k = 0; k < M; k++) x[k] /= nr; }
            for (int m = 0; m < 2 * q->l; m++) for (int b = 0; b < l; b++) for (int a = b; a < l; a++) na[m * l + b] += q->a[m * l + a] * G[a * l + b];
            memcpy(q->a, na, sizeof(double) * (size_t)(2 * q->l * l)); ph_release(p, mk); dm_envr(d, i);
        }
        double last = 1e300; const int full = d->chi;
        for (int sw = 0; sw < sweeps; sw++) {
            d->chi = sw == 0 ? (int)fmin(full, 16) : sw == 1 ? (int)fmin(full, 32) : full; d->trunc = 0; double e = 0;
            for (int k = 0; k < 2 * (n - 1); k++) {
                const int right = k < n - 1, i = right ? k : 2 * (n - 1) - 1 - k; const DmSite *A = &d->s[i], *B = &d->s[i + 1]; const int l = A->l, r = B->r; PhBlk *mk = ph_mark(p); const size_t N = (size_t)4 * l * r;
                double *th = PH_NEW(p, double, N), *v = PH_NEW(p, double, N); d->l = l; d->r = r; d->EL = d->L[i]; d->ER = d->R[i + 2]; d->t1 = PH_NEW(p, double, DM_W * N); d->t2 = PH_NEW(p, double, DM_W * N);
                for (int m = 0; m < 2 * l; m++) for (int c = 0; c < A->r; c++) { const double z = A->a[m * A->r + c]; if (z != 0) for (int b = 0; b < 2 * r; b++) th[(size_t)m * 2 * r + b] += z * B->a[(size_t)c * 2 * r + b]; }
                ph_lanczos(p, N, dm_apply, d, 1, &e, v, th, N <= 24 ? 24 : 12, 1e-11, sw < 2 ? 1 : 3);
                const double S = dm_split(d, i, l, r, v, right); if (i == n / 2 - 1) o.S = S;
                if (right) dm_envl(d, i); else dm_envr(d, i + 1);
                ph_release(p, mk);
                if (ph_late(p) && sw) break;
            }
            if (ph_late(p) && sw) { o.e = last; o.conv = -1; break; }
            o.e = e; o.sweeps = sw + 1; o.trunc = d->trunc; o.de = fabs(e - last); if (d->chi == full && o.de < 1e-9 * (1 + fabs(e))) { o.conv = 1; break; } last = e;
        }
        if (o.conv >= 0) { d->chi = full; dm_expect1(d, o.mx, o.mz, o.zz); }
        for (int i = 0; i < n; i++) if (d->s[i].r > o.chi) o.chi = d->s[i].r;
    }
    for (int i = 0; i < n; i++) free(d->s[i].a);
    for (int i = 0; i < n + 2; i++) { free(d->L[i]); free(d->R[i]); }
    memcpy(p->jb, old, sizeof old); if (bad) longjmp(p->jb, 1);
    return o;
}
