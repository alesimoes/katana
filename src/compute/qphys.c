/* ---------- compute/qphys.c: fisica quantica numerica ----------
 * Constantes fisicas, equacao de Schrodinger em uma dimensao (estados estacionarios por diferencas finitas e bissecao de Sturm;
 * evolucao de pacote de onda por Crank-Nicolson), evolucao temporal de um hamiltoniano em matriz e as formulas dos sistemas
 * padrao (hidrogenio, oscilador, poco, barreira, de Broglie, foton, Rabi, Compton, corpo negro, incerteza, Larmor).
 * Calculo numerico classico: nada aqui usa hardware quantico. Depende de compute/qmath.c. */

/* ---- constantes (valores recomendados CODATA 2022, SI) ---- */
typedef struct { const char *sym, *name, *unit; double v; int exact; } QConst;
static const QConst Q_CONSTS[] = {
    {"c", "speed of light in vacuum", "m/s", 299792458.0, 1},
    {"h", "Planck constant", "J s", 6.62607015e-34, 1},
    {"hbar", "reduced Planck constant", "J s", 1.054571817646156e-34, 1},
    {"e", "elementary charge", "C", 1.602176634e-19, 1},
    {"k_B", "Boltzmann constant", "J/K", 1.380649e-23, 1},
    {"N_A", "Avogadro constant", "1/mol", 6.02214076e23, 1},
    {"R", "molar gas constant", "J/(mol K)", 8.31446261815324, 1},
    {"F", "Faraday constant", "C/mol", 96485.33212331, 1},
    {"m_e", "electron mass", "kg", 9.1093837139e-31, 0},
    {"m_p", "proton mass", "kg", 1.67262192595e-27, 0},
    {"m_n", "neutron mass", "kg", 1.67492750056e-27, 0},
    {"m_mu", "muon mass", "kg", 1.883531627e-28, 0},
    {"u", "atomic mass constant", "kg", 1.66053906892e-27, 0},
    {"eps0", "vacuum electric permittivity", "F/m", 8.8541878188e-12, 0},
    {"mu0", "vacuum magnetic permeability", "N/A^2", 1.25663706127e-6, 0},
    {"alpha", "fine-structure constant", "", 7.2973525643e-3, 0},
    {"a0", "Bohr radius", "m", 5.29177210544e-11, 0},
    {"R_inf", "Rydberg constant", "1/m", 10973731.568157, 0},
    {"Ry", "Rydberg energy", "eV", 13.605693122990, 0},
    {"E_h", "Hartree energy", "J", 4.3597447222060e-18, 0},
    {"mu_B", "Bohr magneton", "J/T", 9.2740100657e-24, 0},
    {"mu_N", "nuclear magneton", "J/T", 5.0507837393e-27, 0},
    {"g_e", "electron g-factor", "", -2.00231930436092, 0},
    {"lambda_C", "electron Compton wavelength", "m", 2.42631023538e-12, 0},
    {"r_e", "classical electron radius", "m", 2.8179403205e-15, 0},
    {"G", "Newtonian constant of gravitation", "m^3/(kg s^2)", 6.67430e-11, 0},
    {"sigma", "Stefan-Boltzmann constant", "W/(m^2 K^4)", 5.670374419e-8, 1},
    {"b_wien", "Wien displacement constant", "m K", 2.897771955e-3, 1},
    {"Phi0", "magnetic flux quantum", "Wb", 2.067833848e-15, 1},
    {"R_K", "von Klitzing constant", "ohm", 25812.80745, 1},
    {"K_J", "Josephson constant", "Hz/V", 483597.8484e9, 1},
    {"eV", "electron volt", "J", 1.602176634e-19, 1},
};
#define Q_NCONSTS ((int)(sizeof Q_CONSTS / sizeof Q_CONSTS[0]))
static double q_const(const char *sym) { for (int i = 0; i < Q_NCONSTS; i++) if (!strcmp(Q_CONSTS[i].sym, sym)) return Q_CONSTS[i].v; return 0; }
/* procura sem diferenciar maiusculas (strcasestr nao existe em toda libc) */
static int qp_contains(const char *hay, const char *needle) {
    const size_t n = strlen(needle);
    for (; *hay; hay++) if (!strncasecmp(hay, needle, n)) return 1;
    return n == 0;
}
static void qp_constants(const char *which, QOut *o) {
    int shown = 0;
    for (int i = 0; i < Q_NCONSTS; i++) {
        const QConst *c = &Q_CONSTS[i];
        if (which && which[0] && strcasecmp(which, "all") && strcasecmp(which, c->sym) && !qp_contains(c->name, which)) continue;
        q_out(o, "%-9s %-36s %.15g %s%s\n", c->sym, c->name, c->v, c->unit, c->exact ? " (exact)" : "");
        shown++;
    }
    if (!shown) q_out(o, "error: no constant matches \"%.40s\"; call with name \"all\" to list them", which);
    else q_out(o, "[CODATA 2022 recommended values, SI units]\n");
}

/* ---- matriz tridiagonal simetrica real: autovalores por bissecao de Sturm, autovetor por iteracao inversa ---- */
/* quantos autovalores sao menores que x (d = diagonal, e2 = quadrado do elemento fora da diagonal, constante) */
static int qp_sturm(const double *d, int n, double e2, double x) {
    int cnt = 0; double q = d[0] - x;
    for (int i = 0;; i++) {
        if (q < 0) cnt++;
        if (i == n - 1) break;
        if (fabs(q) < 1e-300) q = q < 0 ? -1e-300 : 1e-300;
        q = d[i + 1] - x - e2 / q;
    }
    return cnt;
}
static double qp_tri_eigval(const double *d, int n, double e, int k) {
    double lo = d[0], hi = d[0];
    for (int i = 0; i < n; i++) { if (d[i] - 2 * fabs(e) < lo) lo = d[i] - 2 * fabs(e); if (d[i] + 2 * fabs(e) > hi) hi = d[i] + 2 * fabs(e); }
    for (int it = 0; it < 200 && hi - lo > 1e-14 * (fabs(lo) + fabs(hi) + 1e-300); it++) { const double mid = 0.5 * (lo + hi); if (qp_sturm(d, n, e * e, mid) > k) hi = mid; else lo = mid; }
    return 0.5 * (lo + hi);
}
/* autovetor normalizado (soma dos quadrados = 1) do autovalor lam, por iteracao inversa com o algoritmo de Thomas */
static void qp_tri_eigvec(const double *d, int n, double e, double lam, double *v) {
    double *cp = malloc(sizeof(double) * (size_t)n), *b = malloc(sizeof(double) * (size_t)n);
    const double shift = lam + 1e-10 * (fabs(lam) + 1);
    for (int i = 0; i < n; i++) v[i] = 1.0 + 0.37 * ((i * 7919) % 13);
    for (int it = 0; it < 4; it++) {
        double den = d[0] - shift; if (fabs(den) < 1e-300) den = 1e-300;
        cp[0] = e / den; b[0] = v[0] / den;
        for (int i = 1; i < n; i++) { den = d[i] - shift - e * cp[i - 1]; if (fabs(den) < 1e-300) den = 1e-300; cp[i] = e / den; b[i] = (v[i] - e * b[i - 1]) / den; }
        v[n - 1] = b[n - 1];
        for (int i = n - 2; i >= 0; i--) v[i] = b[i] - cp[i] * v[i + 1];
        double nrm = 0; for (int i = 0; i < n; i++) nrm += v[i] * v[i];
        nrm = 1 / sqrt(nrm); for (int i = 0; i < n; i++) v[i] *= nrm;
    }
    free(cp); free(b);
}
/* potencial V(x) nos pontos da grade a partir de uma expressao em x; 0 se falhar */
static int qp_potential(const char *expr, const double *x, int n, double *v, char *err) {
    static const char *const vn[1] = {"x"};
    for (int i = 0; i < n; i++) {
        QMat m = q_eval(expr, err, vn, &x[i], 1);
        const int ok = !err[0] && m.r == 1 && m.c == 1;
        v[i] = ok ? q_re(m.a[0]) : 0;
        qm_free(&m);
        if (!ok) { if (!err[0]) snprintf(err, 200, "the potential must be a real expression in x"); return 0; }
    }
    return 1;
}
/* Schrodinger independente do tempo em 1D: -hbar^2/(2m) psi'' + V psi = E psi, psi = 0 nas bordas da grade.
 * potential: expressao em x, ou os atalhos "harmonic" (x^2/2) e "infinite_well" (0). Unidades do chamador (padrao hbar = m = 1). */
static int qp_schrodinger(const char *potential, double xmin, double xmax, int n, int levels, double hbar, double mass, QOut *o, char *err) {
    if (n < 16 || n > 20000) { snprintf(err, 200, "points must be from 16 to 20000"); return 0; }
    if (!(xmax > xmin)) { snprintf(err, 200, "xmax must be larger than xmin"); return 0; }
    if (levels < 1) levels = 5;
    if (levels > 50) levels = 50;
    if (levels > n) levels = n;
    const int harm = !strcmp(potential, "harmonic"), well = !strcmp(potential, "infinite_well") || !strcmp(potential, "well");
    const char *expr = harm ? "0.5*x^2" : well ? "0" : potential;
    const double dx = (xmax - xmin) / (n + 1), kin = hbar * hbar / (2 * mass * dx * dx);
    double *x = malloc(sizeof(double) * (size_t)n), *d = malloc(sizeof(double) * (size_t)n), *v = malloc(sizeof(double) * (size_t)n);
    for (int i = 0; i < n; i++) x[i] = xmin + (i + 1) * dx;
    if (!qp_potential(expr, x, n, d, err)) { free(x); free(d); free(v); return 0; }
    for (int i = 0; i < n; i++) d[i] += 2 * kin;
    q_out(o, "[numerical solution on a classical computer: 3-point finite differences, %d interior points, dx = %.6g, error O(dx^2)]\n", n, dx);
    q_out(o, "time-independent Schrodinger equation, V(x) = %s on [%g, %g], hbar = %g, m = %g, psi = 0 at both ends\n", expr, xmin, xmax, hbar, mass);
    q_out(o, "  n   E_n              <x>            delta x      %s\n", harm || well ? "analytic E_n" : "");
    for (int k = 0; k < levels; k++) {
        const double E = qp_tri_eigval(d, n, -kin, k);
        qp_tri_eigvec(d, n, -kin, E, v);
        double m1 = 0, m2 = 0; for (int i = 0; i < n; i++) { m1 += v[i] * v[i] * x[i]; m2 += v[i] * v[i] * x[i] * x[i]; }
        q_out(o, "  %-3d %-16.10g %-14.6g %-12.6g", k, E, fabs(m1) < 1e-9 ? 0.0 : m1, sqrt(fabs(m2 - m1 * m1)));
        if (harm) q_out(o, " %.10g", hbar * sqrt(1 / mass) * (k + 0.5));
        if (well) { const double L = xmax - xmin; q_out(o, " %.10g", (k + 1.0) * (k + 1.0) * Q_PI * Q_PI * hbar * hbar / (2 * mass * L * L)); }
        q_out(o, "\n");
    }
    if (harm) q_out(o, "analytic: E_n = hbar omega (n + 1/2) with omega = sqrt(k/m), k = 1\n");
    if (well) q_out(o, "analytic: E_n = n^2 pi^2 hbar^2 / (2 m L^2), n = 1, 2, ... (the table counts from 0)\n");
    free(x); free(d); free(v);
    return 1;
}
/* Schrodinger dependente do tempo em 1D: pacote gaussiano psi ~ exp(-(x-x0)^2/(4 s0^2)) exp(i k0 x), Crank-Nicolson (unitario) */
static int qp_wavepacket(const char *potential, double xmin, double xmax, int n, double x0, double s0, double k0, double ttot, int steps, double split, double hbar, double mass, QOut *o, char *err) {
    if (n < 16 || n > 20000) { snprintf(err, 200, "points must be from 16 to 20000"); return 0; }
    if (steps < 1 || steps > 200000 || (double)steps * n > 2e8) { snprintf(err, 200, "steps must be from 1 to 200000 and steps*points at most 2e8"); return 0; }
    if (!(xmax > xmin) || !(s0 > 0) || !(ttot > 0)) { snprintf(err, 200, "need xmax > xmin, sigma > 0 and t > 0"); return 0; }
    const double dx = (xmax - xmin) / (n + 1), dt = ttot / steps, kin = hbar * hbar / (2 * mass * dx * dx);
    double *x = malloc(sizeof(double) * (size_t)n), *v = malloc(sizeof(double) * (size_t)n);
    qcx *psi = malloc(sizeof(qcx) * (size_t)n), *cp = malloc(sizeof(qcx) * (size_t)n), *b = malloc(sizeof(qcx) * (size_t)n);
    for (int i = 0; i < n; i++) x[i] = xmin + (i + 1) * dx;
    const char *expr = (!potential || !potential[0] || !strcmp(potential, "free")) ? "0" : potential;
    if (!qp_potential(expr, x, n, v, err)) { free(x); free(v); free(psi); free(cp); free(b); return 0; }
    double nrm = 0, vmax = 0;
    for (int i = 0; i < n; i++) { psi[i] = exp(-(x[i] - x0) * (x[i] - x0) / (4 * s0 * s0)) * q_expi(k0 * x[i]); nrm += q_abs2(psi[i]) * dx; if (fabs(v[i]) > vmax) vmax = fabs(v[i]); }
    for (int i = 0; i < n; i++) psi[i] /= sqrt(nrm);
    /* (1 + i dt H / 2 hbar) psi' = (1 - i dt H / 2 hbar) psi, H tridiagonal: diagonal 2 kin + V, fora -kin */
    const qcx off = QCX(0, -dt * kin / (2 * hbar));
    for (int st = 0; st < steps; st++) {
        for (int i = 0; i < n; i++) {
            const qcx hp = (2 * kin + v[i]) * psi[i] - kin * ((i ? psi[i - 1] : 0) + (i + 1 < n ? psi[i + 1] : 0));
            b[i] = psi[i] - QCX(0, dt / (2 * hbar)) * hp;
        }
        qcx den = 1 + QCX(0, dt * (2 * kin + v[0]) / (2 * hbar));
        cp[0] = off / den; b[0] /= den;
        for (int i = 1; i < n; i++) { den = 1 + QCX(0, dt * (2 * kin + v[i]) / (2 * hbar)) - off * cp[i - 1]; cp[i] = off / den; b[i] = (b[i] - off * b[i - 1]) / den; }
        psi[n - 1] = b[n - 1];
        for (int i = n - 2; i >= 0; i--) psi[i] = b[i] - cp[i] * psi[i + 1];
    }
    double p = 0, m1 = 0, m2 = 0, right = 0; qcx pm = 0;
    for (int i = 0; i < n; i++) {
        const double w = q_abs2(psi[i]) * dx; p += w; m1 += w * x[i]; m2 += w * x[i] * x[i]; if (x[i] > split) right += w;
        if (i > 0 && i + 1 < n) pm += q_conj(psi[i]) * (psi[i + 1] - psi[i - 1]) / (2 * dx) * dx;
    }
    m1 /= p; m2 /= p;
    q_out(o, "[numerical solution on a classical computer: Crank-Nicolson, %d points, dx = %.6g, %d steps, dt = %.6g]\n", n, dx, steps, dt);
    q_out(o, "time-dependent Schrodinger equation, V(x) = %s, Gaussian packet x0 = %g, sigma0 = %g, k0 = %g, hbar = %g, m = %g\n", expr, x0, s0, k0, hbar, mass);
    q_out(o, "at t = %g: norm = %.10g, <x> = %.8g, sigma_x = %.8g, <p> = %.8g\n", ttot, p, m1, sqrt(fabs(m2 - m1 * m1)), hbar * q_im(pm));
    q_out(o, "probability with x > %g: %.8g; with x <= %g: %.8g\n", split, right, split, p - right);
    if (vmax == 0) {
        const double tau = hbar * ttot / (2 * mass * s0 * s0);
        q_out(o, "analytic (free particle): <x> = x0 + hbar k0 t / m = %.8g, sigma_x = sigma0 sqrt(1 + (hbar t / (2 m sigma0^2))^2) = %.8g\n", x0 + hbar * k0 * ttot / mass, s0 * sqrt(1 + tau * tau));
    }
    q_out(o, "the walls of the grid reflect: keep the packet away from xmin and xmax\n");
    free(x); free(v); free(psi); free(cp); free(b);
    return 1;
}
/* evolucao |psi(t)> = exp(-i H t / hbar)|psi(0)> para uma lista de tempos, com valores esperados de um observavel opcional */
static int qp_evolve(const QMat *h, const QMat *psi0, const double *times, int nt, const QMat *obs, double hbar, QOut *o, char *err) {
    const int n = h->r;
    if (h->r != h->c || n < 1 || n > 512) { snprintf(err, 200, "H must be a square matrix up to 512x512"); return 0; }
    if (qm_herm_dev(h) > 1e-9 * (qm_fnorm(h) + 1)) { snprintf(err, 200, "H is not Hermitian (|H - H^dag| = %.3g)", qm_herm_dev(h)); return 0; }
    if (psi0->c != 1 || psi0->r != n) { snprintf(err, 200, "psi0 must be a column vector with %d entries", n); return 0; }
    if (obs && (obs->r != n || obs->c != n)) { snprintf(err, 200, "the observable must be %dx%d", n, n); return 0; }
    double *w = malloc(sizeof(double) * (size_t)n); QMat v; qm_eigh(h, w, &v);
    const double nrm = qm_fnorm(psi0);
    if (nrm == 0) { free(w); qm_free(&v); snprintf(err, 200, "psi0 is zero"); return 0; }
    qcx *c = calloc((size_t)n, sizeof(qcx)), *psi = malloc(sizeof(qcx) * (size_t)n);
    for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) c[k] += q_conj(QM(v, i, k)) * psi0->a[i] / nrm;
    q_out(o, "[exact diagonalization on a classical computer]\nenergies:");
    for (int k = 0; k < n && k < 16; k++) q_out(o, " %.10g", w[k]);
    q_out(o, "%s\n", n > 16 ? " ..." : "");
    for (int t = 0; t < nt; t++) {
        for (int i = 0; i < n; i++) psi[i] = 0;
        for (int k = 0; k < n; k++) { const qcx ph = c[k] * q_expi(-w[k] * times[t] / hbar); for (int i = 0; i < n; i++) psi[i] += ph * QM(v, i, k); }
        qcx ov = 0; for (int i = 0; i < n; i++) ov += q_conj(psi0->a[i] / nrm) * psi[i];
        q_out(o, "t = %-10g |<psi0|psi(t)>|^2 = %.10g", times[t], q_abs2(ov));
        if (obs) { qcx e = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) e += q_conj(psi[i]) * QM(*obs, i, j) * psi[j]; char f[64]; q_fmt(f, sizeof f, e); q_out(o, "  <O> = %s", f); }
        if (n <= 8) { q_out(o, "  psi = ["); for (int i = 0; i < n; i++) { char f[64]; q_fmt(f, sizeof f, psi[i]); q_out(o, "%s%s", i ? ", " : "", f); } q_out(o, "]"); }
        q_out(o, "\n");
    }
    free(w); free(c); free(psi); qm_free(&v);
    return 1;
}

/* ---- sistemas padrao: formulas fechadas, SI salvo onde dito ---- */
/* parametros "chave=valor, chave=valor" (valores sao expressoes); devolve def se a chave nao estiver */
static double qp_param(const char *params, const char *key, double def, int *present) {
    const size_t kl = strlen(key); const char *p = params ? params : "";
    if (present) *present = 0;
    while (*p) {
        while (*p && (isspace((unsigned char)*p) || *p == ',' || *p == ';')) p++;
        const char *eq = strchr(p, '='); if (!eq) break;
        const char *ke = eq; while (ke > p && isspace((unsigned char)ke[-1])) ke--;
        const char *ve = eq + 1 + strcspn(eq + 1, ",;");
        if ((size_t)(ke - p) == kl && !strncasecmp(p, key, kl)) {
            char buf[120]; snprintf(buf, sizeof buf, "%.*s", (int)(ve - eq - 1 < 119 ? ve - eq - 1 : 119), eq + 1);
            int ok; const double v = q_eval_real(buf, &ok);
            if (ok) { if (present) *present = 1; return v; }
        }
        p = ve;
    }
    return def;
}
static int qp_system(const char *sys, const char *params, QOut *o, char *err) {
    const double h = q_const("h"), hbar = q_const("hbar"), c = q_const("c"), eV = q_const("eV"), me = q_const("m_e"), kB = q_const("k_B");
    int has, has2;
    q_out(o, "[closed-form result]\n");
    if (!strcmp(sys, "hydrogen")) {
        const double Z = qp_param(params, "Z", 1, NULL), n1 = qp_param(params, "n1", 1, NULL), n2 = qp_param(params, "n2", 0, &has);
        const double mn = qp_param(params, "nucleus_mass", q_const("m_p"), NULL), Ry = q_const("Ry") / (1 + me / mn);
        q_out(o, "hydrogen-like atom, Z = %g, reduced-mass Rydberg energy %.10g eV\n", Z, Ry);
        const int top = has ? (int)n2 : (int)n1 + 4;
        for (int n = (int)n1; n <= top && n < n1 + 12; n++) q_out(o, "  E_%d = -Ry Z^2 / n^2 = %.10g eV, mean radius of the s state 3 n^2 a0 / (2Z) = %.6g m\n", n, -Ry * Z * Z / ((double)n * n), 1.5 * n * n * q_const("a0") / Z);
        if (has && n2 != n1) { const double dE = Ry * Z * Z * fabs(1 / (n1 * n1) - 1 / (n2 * n2)); q_out(o, "transition %g <-> %g: %.10g eV, wavelength %.8g nm, frequency %.8g Hz\n", n1, n2, dE, h * c / (dE * eV) * 1e9, dE * eV / h); }
        return 1;
    }
    if (!strcmp(sys, "harmonic")) {
        double w = qp_param(params, "omega", 0, &has); const double f = qp_param(params, "f", 0, &has2);
        if (!has && has2) w = 2 * Q_PI * f;
        if (!(w > 0)) { snprintf(err, 200, "harmonic needs params \"omega=<rad/s>\" or \"f=<Hz>\" (optional n=<levels>, mass=<kg>)"); return 0; }
        const int n = (int)qp_param(params, "n", 4, NULL); const double m = qp_param(params, "mass", 0, &has);
        q_out(o, "quantum harmonic oscillator, omega = %.8g rad/s: E_n = hbar omega (n + 1/2)\n", w);
        for (int k = 0; k < n && k < 20; k++) q_out(o, "  E_%d = %.8g J = %.8g eV\n", k, hbar * w * (k + 0.5), hbar * w * (k + 0.5) / eV);
        if (has && m > 0) q_out(o, "ground-state width sqrt(hbar / (2 m omega)) = %.6g m\n", sqrt(hbar / (2 * m * w)));
        return 1;
    }
    if (!strcmp(sys, "well")) {
        const double L = qp_param(params, "L", 0, &has), m = qp_param(params, "mass", me, NULL); const int n = (int)qp_param(params, "n", 4, NULL);
        if (!has || !(L > 0)) { snprintf(err, 200, "well needs params \"L=<width in m>\" (optional mass=<kg>, default electron; n=<levels>)"); return 0; }
        q_out(o, "infinite square well, L = %g m, mass = %.6g kg: E_n = n^2 pi^2 hbar^2 / (2 m L^2)\n", L, m);
        for (int k = 1; k <= n && k <= 20; k++) { const double E = k * k * Q_PI * Q_PI * hbar * hbar / (2 * m * L * L); q_out(o, "  E_%d = %.8g J = %.8g eV\n", k, E, E / eV); }
        return 1;
    }
    if (!strcmp(sys, "barrier")) {
        const double E = qp_param(params, "E", 0, &has), V0 = qp_param(params, "V0", 0, &has2), a = qp_param(params, "a", 1, NULL) * 1e-9, m = qp_param(params, "mass", 1, NULL) * me;
        if (!has || !has2 || !(E > 0) || !(V0 > 0)) { snprintf(err, 200, "barrier needs params \"E=<eV>, V0=<eV>, a=<width in nm>\" (optional mass=<electron masses>)"); return 0; }
        double T;
        if (E < V0) { const double k = sqrt(2 * m * (V0 - E) * eV) / hbar, sh = sinh(k * a); T = 1 / (1 + V0 * V0 * sh * sh / (4 * E * (V0 - E))); q_out(o, "tunnelling (E < V0): kappa = %.6g 1/m\n", k); }
        else if (E > V0) { const double k = sqrt(2 * m * (E - V0) * eV) / hbar, sn = sin(k * a); T = 1 / (1 + V0 * V0 * sn * sn / (4 * E * (E - V0))); }
        else { const double k = sqrt(2 * m * E * eV) / hbar; T = 1 / (1 + k * k * a * a / 4); }
        q_out(o, "rectangular barrier: E = %g eV, V0 = %g eV, width = %g nm, mass = %.6g kg\ntransmission T = %.10g, reflection R = %.10g\n", E, V0, a * 1e9, m, T, 1 - T);
        return 1;
    }
    if (!strcmp(sys, "debroglie")) {
        const double m = qp_param(params, "mass", me, NULL), v = qp_param(params, "v", 0, &has), Ek = qp_param(params, "E", 0, &has2);
        const double p = has ? m * v : has2 ? sqrt(2 * m * Ek * eV) : 0;
        if (!(p > 0)) { snprintf(err, 200, "debroglie needs params \"v=<m/s>\" or \"E=<kinetic energy in eV>\" (optional mass=<kg>, default electron); non-relativistic"); return 0; }
        q_out(o, "de Broglie wavelength: p = %.8g kg m/s, lambda = h / p = %.8g m (non-relativistic)\n", p, h / p);
        return 1;
    }
    if (!strcmp(sys, "photon")) {
        double lam = qp_param(params, "wavelength", 0, &has) * 1e-9; const double f = qp_param(params, "f", 0, &has2); int has3; const double E = qp_param(params, "E", 0, &has3);
        if (!has && has2 && f > 0) lam = c / f;
        if (!has && !has2 && has3 && E > 0) lam = h * c / (E * eV);
        if (!(lam > 0)) { snprintf(err, 200, "photon needs params \"wavelength=<nm>\", \"f=<Hz>\" or \"E=<eV>\""); return 0; }
        q_out(o, "photon: wavelength %.8g nm, frequency %.8g Hz, energy %.8g eV = %.8g J, momentum %.8g kg m/s\n", lam * 1e9, c / lam, h * c / lam / eV, h * c / lam, h / lam);
        return 1;
    }
    if (!strcmp(sys, "rabi")) {
        const double W = qp_param(params, "omega", 0, &has), D = qp_param(params, "delta", 0, NULL), t = qp_param(params, "t", 0, &has2);
        if (!has || !has2) { snprintf(err, 200, "rabi needs params \"omega=<Rabi frequency, rad/s>, t=<s>\" (optional delta=<detuning, rad/s>)"); return 0; }
        const double We = sqrt(W * W + D * D), sn = sin(We * t / 2);
        q_out(o, "two-level Rabi oscillation: P_excited(t) = Omega^2 / (Omega^2 + Delta^2) sin^2(sqrt(Omega^2 + Delta^2) t / 2) = %.10g (pi-pulse time %.8g s)\n", We > 0 ? W * W / (We * We) * sn * sn : 0, We > 0 ? Q_PI / We : 0);
        return 1;
    }
    if (!strcmp(sys, "compton")) {
        const double ang = qp_param(params, "angle", 90, NULL) * Q_PI / 180;
        q_out(o, "Compton shift at %g degrees: delta lambda = lambda_C (1 - cos theta) = %.8g m\n", ang * 180 / Q_PI, q_const("lambda_C") * (1 - cos(ang)));
        return 1;
    }
    if (!strcmp(sys, "blackbody")) {
        const double T = qp_param(params, "T", 0, &has);
        if (!has || !(T > 0)) { snprintf(err, 200, "blackbody needs params \"T=<kelvin>\""); return 0; }
        q_out(o, "black body at %g K: peak wavelength (Wien) %.8g nm, radiated power (Stefan-Boltzmann) %.8g W/m^2, k_B T = %.8g eV\n", T, q_const("b_wien") / T * 1e9, q_const("sigma") * T * T * T * T, kB * T / eV);
        return 1;
    }
    if (!strcmp(sys, "uncertainty")) {
        const double dx = qp_param(params, "dx", 0, &has);
        if (!has || !(dx > 0)) { snprintf(err, 200, "uncertainty needs params \"dx=<m>\" (optional mass=<kg>)"); return 0; }
        const double m = qp_param(params, "mass", me, NULL);
        q_out(o, "Heisenberg: delta p >= hbar / (2 delta x) = %.8g kg m/s (delta v >= %.8g m/s for mass %.6g kg)\n", hbar / (2 * dx), hbar / (2 * dx * m), m);
        return 1;
    }
    if (!strcmp(sys, "larmor")) {
        const double B = qp_param(params, "B", 0, &has), g = qp_param(params, "g", 2.00231930436092, NULL);
        if (!has) { snprintf(err, 200, "larmor needs params \"B=<tesla>\" (optional g=<g-factor>, default electron)"); return 0; }
        const double w = g * q_const("mu_B") * B / hbar;
        q_out(o, "spin precession in B = %g T: omega = g mu_B B / hbar = %.8g rad/s (%.8g Hz), level splitting %.8g eV\n", B, w, w / (2 * Q_PI), hbar * w / eV);
        return 1;
    }
    snprintf(err, 200, "unknown system \"%.30s\" (systems: hydrogen harmonic well barrier debroglie photon rabi compton blackbody uncertainty larmor)", sys);
    return 0;
}
