/* ---------- compute/phys_pert.c: teoria de perturbacao, Schrodinger em 1D, tunelamento ---------- */
/* H0 diagonal E (na base propria), V na mesma base; grupos degenerados pelo hamiltoniano efetivo ate a segunda ordem */
typedef struct { double e0, e1, e2, e3; int deg; } PtLev;
static void pt_levels(Ph *p, int n, const double *E, const PhC *V, double tol, PtLev *o) {
    for (int a = 0; a < n;) {
        int b = a + 1; while (b < n && E[b] - E[a] <= tol) b++;
        const int g = b - a; double sum = 0; for (int i = a; i < b; i++) sum += E[i];
        const double ea = sum / g;
        if (g == 1) {
            PtLev *r = &o[a]; r->e0 = ea; r->deg = 1; r->e1 = __real__ V[a * n + a]; r->e2 = r->e3 = 0; double nn = 0; PhC t = 0;
            for (int k = 0; k < n; k++) if (k != a) { const double d = ea - E[k], v = ph_abs2(V[a * n + k]); r->e2 += v / d; nn += v / (d * d); if (v > 0) for (int m = 0; m < n; m++) if (m != a) t += V[a * n + k] * V[k * n + m] * V[m * n + a] / (d * (ea - E[m])); }
            r->e3 = __real__ t - r->e1 * nn;
        } else {
            PhC *W = PH_NEW(p, PhC, g * g), *U = PH_NEW(p, PhC, g * g), *S = PH_NEW(p, PhC, g * g), *X = PH_NEW(p, PhC, g * g); double *w = PH_NEW(p, double, g), *w2 = PH_NEW(p, double, g);
            for (int i = 0; i < g; i++) for (int j = 0; j < g; j++) { W[i * g + j] = V[(a + i) * n + a + j]; PhC s = 0; for (int k = 0; k < n; k++) if (k < a || k >= b) s += V[(a + i) * n + k] * V[k * n + a + j] / (ea - E[k]); S[i * g + j] = s; }
            ph_hermeig(p, g, W, w, U); double sc = 0; for (int i = 0; i < g; i++) sc = fmax(sc, fabs(w[i]));
            for (int i = 0; i < g; i++) for (int j = 0; j < g; j++) { PhC s = 0; for (int x = 0; x < g; x++) for (int y = 0; y < g; y++) s += ph_conj(U[x * g + i]) * S[x * g + y] * U[y * g + j]; X[i * g + j] = s; }      /* segunda ordem na base boa */
            for (int i = 0; i < g;) { int j = i + 1; while (j < g && w[j] - w[i] <= 1e-10 * (sc + 1e-300)) j++; const int m = j - i; PhC *Y = PH_NEW(p, PhC, m * m), *Q = PH_NEW(p, PhC, m * m); for (int x = 0; x < m; x++) for (int y = 0; y < m; y++) Y[x * m + y] = X[(i + x) * g + i + y]; ph_hermeig(p, m, Y, w2, Q); for (int x = 0; x < m; x++) o[a + i + x] = (PtLev){ea, w[i + x], w2[x], 0, g}; i = j; }
        }
        a = b;
    }
}
static void ph_do_perturb(Ph *p) {
    int n; double *E; PhC *V, *H; const double lam = ph_num(p, "lambda", 1), tolr = ph_num(p, "degeneracy_tolerance", 1e-9); const char *pr = ph_str(p, "preset", NULL); int show;
    if (pr) {
        if (strcmp(pr, "anharmonic")) ph_fail(p, "preset must be anharmonic (H = p^2/2 + x^2/2 + lambda x^power), or give \"h0\" and \"v\"");
        const int pw = ph_int(p, "power", 4, 1, 8); n = ph_int(p, "basis", 80, 20, 128); show = ph_int(p, "levels", 4, 1, 12); const int N = n + pw; double *x = PH_NEW(p, double, N * N), *a = PH_NEW(p, double, N * N), *b = PH_NEW(p, double, N * N); for (int i = 0; i + 1 < N; i++) x[i * N + i + 1] = x[(i + 1) * N + i] = sqrt((i + 1) / 2.0);
        memcpy(a, x, sizeof(double) * (size_t)(N * N)); for (int q = 1; q < pw; q++) { for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) { b[i * N + j] = (j ? a[i * N + j - 1] * x[(j - 1) * N + j] : 0) + (j + 1 < N ? a[i * N + j + 1] * x[(j + 1) * N + j] : 0); } double *t = a; a = b; b = t; }
        E = PH_NEW(p, double, n); V = PH_NEW(p, PhC, n * n); for (int i = 0; i < n; i++) { E[i] = i + 0.5; for (int j = 0; j < n; j++) V[i * n + j] = a[i * N + j]; }
        ph_p(p, "anharmonic oscillator H = p^2/2 + x^2/2 + lambda x^%d (m = hbar = omega = 1), lambda = %g\n", pw, lam);
    } else {
        PhV h; if (!ph_get(p->in, "h0", &h)) ph_fail(p, "missing \"h0\" (diagonal energies or a Hermitian matrix) or \"preset\""); int m; PhV *it = ph_items(p, h, &m, "h0"); if (!m || m > 100) ph_fail(p, "\"h0\" must have 1 to 100 levels");
        PhC *v0 = ph_sqmat(p, "v", &n, 100); if (n != m) ph_fail(p, "\"h0\" and \"v\" must have the same size"); ph_herm(p, v0, n, "v"); E = PH_NEW(p, double, n); show = n < 24 ? n : 24; PhC *U = PH_NEW(p, PhC, n * n);
        if (*it[0].a == '[' && !(n == 1)) { PhC *h0 = ph_sqmat(p, "h0", &m, 100); ph_herm(p, h0, n, "h0"); ph_hermeig(p, n, h0, E, U); }
        else { int *ix = PH_NEW(p, int, n); double *e = PH_NEW(p, double, n); for (int i = 0; i < n; i++) { e[i] = ph_dbl(p, it[i], "h0"); ix[i] = i; } for (int i = 1; i < n; i++) { const int t = ix[i]; int j = i; for (; j && e[ix[j - 1]] > e[t]; j--) ix[j] = ix[j - 1]; ix[j] = t; } for (int i = 0; i < n; i++) { E[i] = e[ix[i]]; U[ix[i] * n + i] = 1; } }
        V = PH_NEW(p, PhC, n * n); PhC *T = PH_NEW(p, PhC, n * n), *Uh = PH_NEW(p, PhC, n * n); for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) Uh[i * n + j] = ph_conj(U[j * n + i]);
        lb_mul(n, Uh, v0, T); lb_mul(n, T, U, V); ph_p(p, "H = H0 + lambda V, lambda = %g\n", lam);
    }
    PtLev *o = PH_NEW(p, PtLev, n); double sc = 0; for (int i = 0; i < n; i++) sc = fmax(sc, fabs(E[i])); pt_levels(p, n, E, V, tolr * (sc + 1e-300), o);
    H = PH_NEW(p, PhC, n * n); PhC *U = PH_NEW(p, PhC, n * n); double *w = PH_NEW(p, double, n); for (int i = 0; i < n * n; i++) H[i] = lam * V[i]; for (int i = 0; i < n; i++) H[i * (n + 1)] += E[i]; ph_hermeig(p, n, H, w, U);
    ph_p(p, "level | E0 | E1 | E2 | E3 | sum to 2nd order | sum to 3rd order | exact\n"); int dg = 0, big = 0;
    for (int i = 0; i < show; i++) { const PtLev *r = &o[i]; const double s2 = r->e0 + lam * r->e1 + lam * lam * r->e2; ph_p(p, "%d | %.10g | %.10g | %.10g | ", i, r->e0, ph_zap(r->e1, sc), ph_zap(r->e2, sc)); if (r->deg == 1) ph_p(p, "%.10g | %.10g | %.10g", ph_zap(r->e3, sc), s2, s2 + lam * lam * lam * r->e3); else { ph_p(p, "- | %.10g | -", s2); dg = 1; } ph_p(p, " | %.10g\n", w[i]); if (fabs(s2 - w[i]) > 0.1 * (fabs(w[i] - r->e0) + 1e-12 * sc) && fabs(s2 - w[i]) > 1e-9 * sc) big = 1; }
    ph_p(p, "(E1, E2, E3 are the coefficients of lambda, lambda^2, lambda^3%s; exact = diagonalization%s)\n", dg ? "; degenerate levels: V diagonalized inside each group, up to 2nd order" : "", pr ? " in the truncated basis" : ""); if (big) ph_p(p, "note: 2nd order misses more than 10%% of the shift of some level: the series is not accurate at this lambda\n");
}
static void ph_do_transition(Ph *p) {      /* dois niveis com acoplamento oscilante: ordem 1 contra Rabi, e regra de ouro */
    const double V = ph_need(p, "coupling"), D = ph_num(p, "detuning", 0), t = ph_num(p, "time", 1), W = sqrt(D * D + 4 * V * V); if (V == 0) ph_fail(p, "\"coupling\" must not be zero");
    const double q = D == 0 ? t * t : pow(sin(D * t / 2) / (D / 2), 2); ph_p(p, "two-level transition, coupling V = <f|V|i> = %g, detuning %g (rotating frame, hbar = 1), t = %g\nfirst-order perturbation: P = %.10g\nexact (Rabi): P = %.10g, generalized Rabi frequency %.10g, largest P %.10g\n", V, D, t, V * V * q, 4 * V * V / (W * W) * pow(sin(W * t / 2), 2), W, 4 * V * V / (W * W));
    if (V * V * q > 0.1) ph_p(p, "first order is not valid here (P is not small)\n");
    if (ph_has(p, "density")) { const double rho = ph_need(p, "density"); ph_p(p, "Fermi golden rule with density of states %g: rate 2 pi V^2 rho = %.10g\n", rho, 2 * PH_PI * V * V * rho); }
}
/* ---------- Schrodinger 1D: diferencas finitas, bisseccao de Sturm, extrapolacao de Richardson ---------- */
static int sc_count(int n, const double *d, double e2, double x) { int c = 0; double q = 1; for (int i = 0; i < n; i++) { q = d[i] - x - (i ? e2 / q : 0); if (fabs(q) < 1e-300) q = -1e-300; c += q < 0; } return c; }
static void sc_solve(int n, const double *d, double off, int k, double *w) {
    double lo = 1e300, hi = -1e300; for (int i = 0; i < n; i++) { lo = fmin(lo, d[i]); hi = fmax(hi, d[i]); } lo -= 2 * fabs(off); hi += 2 * fabs(off);
    for (int j = 0; j < k; j++) { double a = j ? w[j - 1] - 1e-9 * (1 + fabs(w[j - 1])) : lo, b = hi; for (int t = 0; t < 200 && b - a > 4e-16 * (fabs(a) + fabs(b)); t++) { const double m = 0.5 * (a + b); if (sc_count(n, d, off * off, m) > j) b = m; else a = m; } w[j] = 0.5 * (a + b); }
}
static void sc_vec(Ph *p, int n, const double *d, double off, double e, double *v) {      /* iteracao inversa com pivo */
    PhBlk *mk = ph_mark(p); double *a = PH_NEW(p, double, n), *b = PH_NEW(p, double, n), *c = PH_NEW(p, double, n), *f = PH_NEW(p, double, n); char *sw = PH_NEW(p, char, n); for (int i = 0; i < n; i++) v[i] = 1 + 0.3 * sin(i * 1.7);
    for (int i = 0; i < n; i++) { a[i] = d[i] - e; b[i] = i + 1 < n ? off : 0; }
    double low = off;
    for (int i = 0; i + 1 < n; i++) { const double nd = a[i + 1], nb = b[i + 1]; if (fabs(a[i]) >= fabs(low)) { if (a[i] == 0) a[i] = 1e-300; f[i] = low / a[i]; a[i + 1] = nd - f[i] * b[i]; } else { sw[i] = 1; f[i] = a[i] / low; const double ob = b[i]; a[i] = low; b[i] = nd; c[i] = nb; a[i + 1] = ob - f[i] * nd; b[i + 1] = -f[i] * nb; } low = off; }
    if (fabs(a[n - 1]) < 1e-14 * fabs(off)) a[n - 1] = 1e-14 * fabs(off);
    for (int it = 0; it < 4; it++) { for (int i = 0; i + 1 < n; i++) { if (sw[i]) { const double t = v[i]; v[i] = v[i + 1]; v[i + 1] = t; } v[i + 1] -= f[i] * v[i]; } for (int i = n - 1; i >= 0; i--) { double s = v[i]; if (i + 1 < n) s -= b[i] * v[i + 1]; if (i + 2 < n) s -= c[i] * v[i + 2]; v[i] = s / a[i]; } double m = sqrt(ph_dot((size_t)n, v, v)); for (int i = 0; i < n; i++) v[i] /= m; }
    ph_release(p, mk);
}
static double *sc_diag(Ph *p, const PhExpr *V, double a, double h, int n, double kin, double l) { double *d = PH_NEW(p, double, n); for (int i = 0; i < n; i++) { const double x = a + (i + 1) * h; d[i] = 2 * kin / (h * h) + ph_check(p, ph_eval(V, &x), "the potential") + (l > 0 ? kin * l * (l + 1) / (x * x) : 0); } return d; }
static void sc_levels(Ph *p, const PhExpr *V, double a, double b, int n, double kin, double l, int k, double *w, double *err) {      /* n intervalos e 2n intervalos */
    double *w1 = PH_NEW(p, double, k), *w2 = PH_NEW(p, double, k); for (int g = 1; g <= 2; g++) { const int N = n * g; const double h = (b - a) / N; double *d = sc_diag(p, V, a, h, N - 1, kin, l); sc_solve(N - 1, d, -kin / (h * h), k, g == 1 ? w1 : w2); }
    for (int i = 0; i < k; i++) { w[i] = (4 * w2[i] - w1[i]) / 3; err[i] = fabs(w2[i] - w1[i]) / 3; }
}
static void ph_do_schrod(Ph *p) {
    const char *vs = ph_str(p, "potential", NULL); if (!vs) ph_fail(p, "missing \"potential\" (an expression in x, for example \"x^2/2\"; for a radial problem x is r)"); const char *vn[] = {"x", "r"}; const double l = ph_num(p, "l", 0); const int radial = ph_flag(p, "radial", ph_has(p, "l"));
    char *vv = PH_NEW(p, char, strlen(vs) + 1); strcpy(vv, vs); if (radial) vn[0] = "r";
    const PhExpr V = ph_compile(p, vv, vn, 1, NULL, NULL, 0); double df[2] = {radial ? 0 : -10, radial ? 60 : 10}; const double *R = ph_vecn(p, p->in, "range", 2, df); if (!(R[1] > R[0])) ph_fail(p, "\"range\" must be [start, end] with end after start"); if (radial && R[0] != 0) ph_fail(p, "a radial problem starts at 0");
    const double hb = ph_pos(p, "hbar", 1), m = ph_pos(p, "mass", 1), kin = hb * hb / (2 * m); const int k = ph_int(p, "levels", 5, 1, 30), n = ph_int(p, "points", 4000, 100, 200000); double *w = PH_NEW(p, double, k), *er = PH_NEW(p, double, k); sc_levels(p, &V, R[0], R[1], n, kin, l, k, w, er);
    ph_p(p, "%s Schrodinger equation, V = %s%s, hbar = %g, mass = %g, wave function zero at %g and %g\nlevel | energy | grid correction | <x> | spread | weight near the edges\n", radial ? "radial" : "1D", vs, radial ? " plus the centrifugal term" : "", hb, m, R[0], R[1]);
    const double h = (R[1] - R[0]) / n; double *d = sc_diag(p, &V, R[0], h, n - 1, kin, l), *v = PH_NEW(p, double, n), *wg = PH_NEW(p, double, k); sc_solve(n - 1, d, -kin / (h * h), k, wg); int edge = 0;
    for (int i = 0; i < k; i++) { sc_vec(p, n - 1, d, -kin / (h * h), wg[i], v); double x1 = 0, x2 = 0, eg = 0; for (int q = 0; q < n - 1; q++) { const double x = R[0] + (q + 1) * h, u = v[q] * v[q]; x1 += u * x; x2 += u * x * x; if ((!radial && q < n / 50) || q > n - n / 50) eg += u; } ph_p(p, "%d | %.12g | %.2g | %.8g | %.8g | %.1g\n", i, w[i], er[i], ph_zap(x1, 1e6), sqrt(fmax(x2 - x1 * x1, 0)), eg); if (eg > 1e-4) edge = 1; }
    if (edge) ph_p(p, "note: some states touch the edges of the range; if the walls are not real, enlarge \"range\"\n");
}
/* camadas constantes: amplitude por recorrencia de tras para a frente, estavel com barreiras grossas */
static void ph_do_tunnel(Ph *p) {
    PhV v; if (!ph_get(p->in, "layers", &v)) ph_fail(p, "missing \"layers\" ([[width_nm, V_eV], ...])"); int n; PhV *it = ph_items(p, v, &n, "layers"); const double m = ph_pos(p, "mass", 1), kc = 5.123167219534328 * sqrt(m), vl = ph_num(p, "V_left", 0), vr = ph_num(p, "V_right", 0); if (!n || n > 1000) ph_fail(p, "\"layers\" must have 1 to 1000 items");
    double *d = PH_NEW(p, double, n), *U = PH_NEW(p, double, n); for (int i = 0; i < n; i++) { int k; const double *x = ph_vecv(p, it[i], &k, "layers"); if (k != 2 || !(x[0] >= 0)) ph_fail(p, "\"layers\" items are [width_nm, V_eV]"); d[i] = x[0]; U[i] = x[1]; }
    int ne; double *E = ph_vec(p, "energies", &ne), one; if (!ne) { one = ph_need(p, "energy"); E = &one; ne = 1; }
    ph_p(p, "transmission of an electron (mass %g m_e) through %d layer(s), widths in nm, energies in eV\nE | T | R\n", m, n);
    for (int e = 0; e < ne; e++) {
        if (E[e] <= vl) ph_fail(p, "the energy %g must be above V_left", E[e]);
        PhC r = 0, t = 1, kn = ph_csqrt(PH_C(E[e] - vr, 0)) * kc; const PhC k0 = ph_csqrt(PH_C(E[e] - vl, 0)) * kc; const double out = __real__ kn;
        for (int i = n - 1; i >= -1; i--) { PhC k = i < 0 ? k0 : ph_csqrt(PH_C(E[e] - U[i], 0)) * kc; if (ph_cabs(k) < 1e-9) k = 1e-9; const PhC a = (k - kn) / (k + kn), dn = 1 + a * r, nr = (a + r) / dn; t = (1 + a) / dn * t; r = nr; if (i >= 0) { const PhC f = ph_cexp(PH_C(0, 1) * k * d[i]); r = r * f * f; t = t * f; } kn = k; }
        const double T = out / __real__ k0 * ph_abs2(t); ph_p(p, "%.10g | %.10g | %.10g\n", E[e], T, ph_abs2(r));
    }
}
