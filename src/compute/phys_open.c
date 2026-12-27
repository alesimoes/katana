/* ---------- compute/phys_open.c: sistemas quanticos abertos (equacao mestra de Lindblad) ----------
 * d rho/dt = -i [H, rho] + soma_k taxa_k (L rho L^H - {L^H L, rho}/2), hbar = 1 */
#define PH_LDIM 48
typedef struct { int n, nl; const PhC *H; PhC **L; PhC *K, *t; } LbCtx;      /* K = -iH - soma L^H L / 2; L ja com a raiz da taxa */
static void lb_mul(int n, const PhC *a, const PhC *b, PhC *o) { memset(o, 0, (size_t)(n * n) * sizeof *o); for (int i = 0; i < n; i++) for (int k = 0; k < n; k++) { const PhC c = a[i * n + k]; if (ph_abs2(c) == 0) continue; for (int j = 0; j < n; j++) o[i * n + j] += c * b[k * n + j]; } }
static LbCtx lb_new(Ph *p, int n, const PhC *H, PhC **L, int nl) {
    LbCtx c = {n, nl, H, L, PH_NEW(p, PhC, n * n), PH_NEW(p, PhC, n * n)}; for (int i = 0; i < n * n; i++) c.K[i] = PH_C(0, -1) * H[i];
    for (int k = 0; k < nl; k++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { PhC s = 0; for (int m = 0; m < n; m++) s += ph_conj(L[k][m * n + i]) * L[k][m * n + j]; c.K[i * n + j] -= 0.5 * s; }
    return c;
}
static void lb_rhs(void *ctx, double t, const double *y, double *dy) {      /* K rho + (K rho)^H + soma L rho L^H */
    LbCtx *c = (LbCtx *)ctx; const int n = c->n; const PhC *r = (const PhC *)y; PhC *d = (PhC *)dy; (void)t; lb_mul(n, c->K, r, c->t);
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) d[i * n + j] = c->t[i * n + j] + ph_conj(c->t[j * n + i]);
    for (int k = 0; k < c->nl; k++) { lb_mul(n, c->L[k], r, c->t); for (int j = 0; j < n; j++) for (int m = 0; m < n; m++) { const PhC z = ph_conj(c->L[k][j * n + m]); if (ph_abs2(z) == 0) continue; for (int i = 0; i < n; i++) d[i * n + j] += c->t[i * n + m] * z; } }
}
static int lb_steady(Ph *p, LbCtx *c, PhC *rho) {      /* L vec(rho) = 0 com traco 1; 0 = nao e unico */
    const int n = c->n, N = n * n; PhBlk *mk = ph_mark(p); PhC *A = PH_NEW(p, PhC, (size_t)N * N), *b = PH_NEW(p, PhC, N), *f = PH_NEW(p, PhC, N);
    for (int k = 0; k < N; k++) {      /* coluna k: L aplicado a |i><j| (sem supor hermitiana) */
        memset(f, 0, (size_t)N * sizeof *f); const int i = k / n, j = k % n; for (int a = 0; a < n; a++) { f[a * n + j] += c->K[a * n + i]; f[i * n + a] += ph_conj(c->K[a * n + j]); }
        for (int q = 0; q < c->nl; q++) for (int a = 0; a < n; a++) { const PhC z = c->L[q][a * n + i]; if (ph_abs2(z) == 0) continue; for (int d = 0; d < n; d++) f[a * n + d] += z * ph_conj(c->L[q][d * n + j]); }
        for (int r = 0; r < N; r++) A[(size_t)r * N + k] = f[r];
    }
    for (int k = 0; k < N; k++) A[k] = 0;      /* troca a primeira equacao (dependente) pelo traco */
    double sc = 0; for (int k = N; k < N * N; k++) sc = fmax(sc, ph_cabs(A[k]));
    if (sc == 0) sc = 1;
    for (int i = 0; i < n; i++) A[i * n + i] = sc;
    b[0] = sc; const int ok = ph_csolve(N, A, b); if (ok) memcpy(rho, b, (size_t)N * sizeof *b);
    ph_release(p, mk); return ok;
}
static double lb_purity(int n, const PhC *r) { double s = 0; for (int i = 0; i < n * n; i++) s += ph_abs2(r[i]); return s; }
static double lb_entropy(Ph *p, int n, const PhC *r) { PhBlk *mk = ph_mark(p); PhC *a = PH_NEW(p, PhC, n * n), *v = PH_NEW(p, PhC, n * n); double *w = PH_NEW(p, double, n), s = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) a[i * n + j] = 0.5 * (r[i * n + j] + ph_conj(r[j * n + i])); ph_hermeig(p, n, a, w, v); for (int i = 0; i < n; i++) if (w[i] > 1e-14) s -= w[i] * log2(w[i]); ph_release(p, mk); return s < 1e-11 ? 0 : s; }
static PhC lb_mean(int n, const PhC *O, const PhC *r) { PhC s = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) s += O[i * n + j] * r[j * n + i]; return s; }
static PhC *lb_scale(Ph *p, int n, const PhC *a, double rate) { if (rate < 0) ph_fail(p, "rates must not be negative"); PhC *o = PH_NEW(p, PhC, n * n); const double s = sqrt(rate); for (int i = 0; i < n * n; i++) o[i] = s * a[i]; return o; }
static PhC *lb_lower(Ph *p, int n) { PhC *a = PH_NEW(p, PhC, n * n); for (int i = 1; i < n; i++) a[(i - 1) * n + i] = sqrt(i); return a; }
static void ph_do_lindblad(Ph *p) {
    const char *sy = ph_str(p, "system", ph_has(p, "H") ? "custom" : "qubit"); int n = 2, nl = 0, no = 0; PhC *H, *L[24], *O[16]; const char *on[16]; char st[300] = ""; PhC *rho = NULL; const char *init = ph_str(p, "initial", NULL);
    const double nth = ph_num(p, "nth", 0);
    if (!strcmp(sy, "qubit")) {
        const double W = ph_num(p, "omega", 0), D = ph_num(p, "detuning", 0), g = ph_has(p, "T1") ? 1 / ph_pos(p, "T1", 0) : ph_num(p, "gamma", 0), T1r = g * (2 * nth + 1); double gp = ph_num(p, "gamma_phi", 0); if (ph_has(p, "T2")) { gp = 1 / ph_pos(p, "T2", 0) - T1r / 2; if (gp < -1e-12) ph_fail(p, "T2 cannot be larger than 2 T1"); if (gp < 0) gp = 0; }
        H = PH_NEW(p, PhC, 4); H[3] = -D; H[1] = H[2] = W / 2; PhC *sm = lb_lower(p, 2), *sp = PH_NEW(p, PhC, 4), *sz = PH_NEW(p, PhC, 4), *sx = PH_NEW(p, PhC, 4), *sY = PH_NEW(p, PhC, 4), *ex = PH_NEW(p, PhC, 4); sp[2] = 1; sz[0] = 1; sz[3] = -1; sx[1] = sx[2] = 1; sY[1] = PH_C(0, -1); sY[2] = PH_C(0, 1); ex[3] = 1;
        L[nl++] = lb_scale(p, 2, sm, g * (nth + 1)); L[nl++] = lb_scale(p, 2, sp, g * nth); L[nl++] = lb_scale(p, 2, sz, gp / 2);
        O[no] = ex; on[no++] = "excited"; O[no] = sx; on[no++] = "X"; O[no] = sY; on[no++] = "Y"; O[no] = sz; on[no++] = "Z";
        snprintf(st, sizeof st, "qubit (index 0 = ground), H = -detuning |1><1| + omega/2 X; omega %g, detuning %g, decay %g, pure dephasing %g, thermal occupation %g", W, D, g, gp, nth);
    } else if (!strcmp(sy, "cavity") || !strcmp(sy, "jaynes_cummings")) {
        const int jc = *sy == 'j', N = ph_int(p, "levels", jc ? 8 : 16, 2, jc ? PH_LDIM / 2 : PH_LDIM); const double D = ph_num(p, "detuning", 0), k = ph_num(p, "kappa", 0), eps = ph_num(p, "drive", 0), g = ph_num(p, "g", jc ? 1 : 0), ga = ph_num(p, "gamma", 0); n = jc ? 2 * N : N;      /* indice = 2 * fotons + atomo */
        PhC *a = PH_NEW(p, PhC, n * n), *ad = PH_NEW(p, PhC, n * n), *num = PH_NEW(p, PhC, n * n), *sm = PH_NEW(p, PhC, n * n), *ee = PH_NEW(p, PhC, n * n); const int q = jc ? 2 : 1; H = PH_NEW(p, PhC, n * n);
        for (int m = 0; m < N; m++) for (int s = 0; s < q; s++) { if (m) { a[((m - 1) * q + s) * n + m * q + s] = sqrt(m); ad[(m * q + s) * n + (m - 1) * q + s] = sqrt(m); } num[(m * q + s) * (n + 1)] = m; if (s) { sm[(m * q) * n + m * q + 1] = 1; ee[(m * q + 1) * (n + 1)] = 1; } }
        for (int i = 0; i < n * n; i++) H[i] = -D * num[i] + eps * (a[i] + ad[i]);
        if (jc) for (int m = 0; m + 1 < N; m++) { H[(2 * m + 1) * n + 2 * (m + 1)] += g * sqrt(m + 1); H[2 * (m + 1) * n + 2 * m + 1] += g * sqrt(m + 1); }
        L[nl++] = lb_scale(p, n, a, k * (nth + 1)); L[nl++] = lb_scale(p, n, ad, k * nth); if (jc) L[nl++] = lb_scale(p, n, sm, ga);
        O[no] = num; on[no++] = "photons"; if (jc) { O[no] = ee; on[no++] = "excited"; }
        if (jc) snprintf(st, sizeof st, "Jaynes-Cummings, basis |photons, atom> with index 2 n + atom, H = g (a s+ + a^+ s-) - detuning a^+ a + drive (a + a^+); g %g, detuning %g, drive %g, kappa %g, gamma %g, nth %g, %d photon levels", g, D, eps, k, ga, nth, N);
        else snprintf(st, sizeof st, "cavity, H = -detuning a^+ a + drive (a + a^+); detuning %g, drive %g, kappa %g, nth %g, %d levels", D, eps, k, nth, N);
    } else if (!strcmp(sy, "custom")) {
        H = ph_sqmat(p, "H", &n, PH_LDIM); ph_herm(p, H, n, "H"); PhV v; snprintf(st, sizeof st, "given H, %d levels", n);
        if (ph_get(p->in, "jumps", &v)) { int k; PhV *it = ph_items(p, v, &k, "jumps"); if (k > 24) ph_fail(p, "at most 24 jumps"); for (int i = 0; i < k; i++) { PhV o; int r, c; if (!ph_get(it[i], "op", &o)) ph_fail(p, "\"jumps\" items are {\"op\": matrix, \"rate\": number}"); PhC *m = ph_matv(p, o, &r, &c, "op", PH_LDIM); if (r != n || c != n) ph_fail(p, "each jump must be %d x %d", n, n); L[nl++] = lb_scale(p, n, m, ph_numo(p, it[i], "rate", 1)); } }
    } else ph_fail(p, "system must be qubit, cavity, jaynes_cummings or custom (H and jumps)");
    PhV v; if (ph_get(p->in, "observables", &v)) { char **k; PhV *w; const int m = ph_pairs(p, v, &k, &w); for (int i = 0; i < m && no < 16; i++) { int r, c; O[no] = ph_matv(p, w[i], &r, &c, k[i], PH_LDIM); if (r != n || c != n) ph_fail(p, "observable %s must be %d x %d", k[i], n, n); on[no++] = k[i]; } }
    if (ph_get(p->in, "rho0", &v)) { int m, c; rho = ph_matv(p, v, &m, &c, "rho0", PH_LDIM); if (m != n || c != n) ph_fail(p, "\"rho0\" must be %d x %d", n, n); ph_herm(p, rho, n, "rho0"); double t = 0; for (int i = 0; i < n; i++) t += __real__ rho[i * (n + 1)]; if (fabs(t - 1) > 1e-6) ph_fail(p, "\"rho0\" must have trace 1 (it is %g)", t); }
    else {
        PhC *psi = PH_NEW(p, PhC, n); rho = PH_NEW(p, PhC, n * n); double t = 0;
        if (ph_get(p->in, "psi0", &v)) { int m; PhV *it = ph_items(p, v, &m, "psi0"); if (m != n) ph_fail(p, "\"psi0\" must have %d numbers", n); for (int i = 0; i < n; i++) psi[i] = ph_cx(p, it[i], "psi0"); }
        else if (init && !strcmp(init, "plus") && n == 2) psi[0] = psi[1] = 1;
        else { const int k = init && !strcmp(init, "ground") ? 0 : init && !strcmp(init, "excited") && n > 1 ? 1 : ph_int(p, "initial", !strcmp(sy, "qubit") && ph_num(p, "omega", 0) == 0 && nth == 0 ? 1 : 0, 0, n - 1); psi[k] = 1; }
        for (int i = 0; i < n; i++) t += ph_abs2(psi[i]);
        if (t == 0) ph_fail(p, "the initial state is zero");
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) rho[i * n + j] = psi[i] * ph_conj(psi[j]) / t;
    }
    LbCtx c = lb_new(p, n, H, L, nl); const double T = ph_pos(p, "time", 10); const int ns = ph_int(p, "samples", 10, 1, 500), np = n < 6 ? n : 6; double h = 0;
    ph_p(p, "Lindblad master equation (hbar = 1)\n%s\n%d jump operator(s)\nt", st, nl); for (int i = 0; i < np; i++) ph_p(p, " | p%d", i);
    for (int i = 0; i < no; i++) ph_p(p, " | <%s>", on[i]);
    ph_p(p, " | |rho01| | purity | entropy (bits)\n");
    for (int s = 0; s <= ns; s++) {
        if (s) ph_ode(p, 2 * n * n, lb_rhs, &c, (s - 1) * T / ns, s * T / ns, (double *)rho, &h, 1e-10);
        ph_p(p, "%.6g", s * T / ns); for (int i = 0; i < np; i++) ph_p(p, " | %.8g", ph_zap(__real__ rho[i * (n + 1)], 1e3));
        for (int i = 0; i < no; i++) { ph_p(p, " | "); PhC z = lb_mean(n, O[i], rho); if (fabs(__imag__ z) < 1e-10) ph_p(p, "%.8g", ph_zap(__real__ z, 1e3)); else ph_pc(p, z); }
        ph_p(p, " | %.6g | %.8g | %.6g\n", n > 1 ? ph_cabs(rho[1]) : 0, lb_purity(n, rho), lb_entropy(p, n, rho));
    }
    if (n <= 20) {
        PhC *ss = PH_NEW(p, PhC, n * n);
        if (nl && lb_steady(p, &c, ss)) { ph_p(p, "steady state (null space of the Liouvillian): populations"); for (int i = 0; i < n && i < 12; i++) ph_p(p, " %.8g", ph_zap(__real__ ss[i * (n + 1)], 1e3)); for (int i = 0; i < no; i++) { ph_p(p, "; <%s> = ", on[i]); ph_pc(p, lb_mean(n, O[i], ss)); } ph_p(p, "; purity %.8g\n", lb_purity(n, ss)); }
        else ph_p(p, "the steady state is not unique\n");
    } else ph_p(p, "(steady state is solved directly up to 20 levels)\n");
    if (strcmp(sy, "custom") && strcmp(sy, "qubit") && __real__ rho[n * n - 1] + __real__ rho[(n - 2) * (n + 1)] > 1e-4) ph_p(p, "warning: the top level is populated; raise \"levels\"\n");
}
