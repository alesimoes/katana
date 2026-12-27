/* ---------- compute/phys_mech.c: mecanica classica (SI, salvo dito) e equacoes diferenciais dadas em texto ---------- */
#define SI_C 299792458.0
#define SI_G 6.67430e-11
#define SI_KB 1.380649e-23
#define SI_H 6.62607015e-34
#define SI_HBAR 1.054571817646156391e-34
#define SI_E 1.602176634e-19
#define SI_ME 9.1093837139e-31
#define SI_MP 1.67262192595e-27
#define SI_NA 6.02214076e23
#define SI_R 8.31446261815324
#define SI_EPS0 8.8541878188e-12
#define SI_MU0 1.25663706127e-6
#define SI_SB 5.670374419184429e-8
#define PH_G0 9.80665
#define PH_MSUN 1.98841e30
#define PH_AU 1.495978707e11
static void ph_do_const(Ph *p) {
    static const struct { const char *n; double v; const char *u; } C[] = { {"speed of light c", SI_C, "m/s (exact)"}, {"Planck h", SI_H, "J s (exact)"}, {"reduced Planck hbar", SI_HBAR, "J s"}, {"elementary charge e", SI_E, "C (exact)"}, {"Boltzmann k_B", SI_KB, "J/K (exact)"}, {"Avogadro N_A", SI_NA, "1/mol (exact)"}, {"gas constant R", SI_R, "J/(mol K)"}, {"gravitation G", SI_G, "m^3/(kg s^2)"}, {"electron mass", SI_ME, "kg"}, {"proton mass", SI_MP, "kg"}, {"vacuum permittivity eps0", SI_EPS0, "F/m"}, {"vacuum permeability mu0", SI_MU0, "N/A^2"}, {"fine structure alpha", 7.2973525643e-3, ""}, {"Bohr radius a0", 5.29177210544e-11, "m"}, {"Rydberg energy", 13.605693122990, "eV"}, {"Bohr magneton", 9.2740100657e-24, "J/T"}, {"Stefan-Boltzmann", SI_SB, "W/(m^2 K^4)"}, {"Wien displacement", 2.897771955e-3, "m K"}, {"electron rest energy", 510998.95069, "eV"}, {"standard gravity", PH_G0, "m/s^2 (exact)"}, {"astronomical unit", PH_AU, "m (exact)"}, {"solar mass", PH_MSUN, "kg"} };
    ph_p(p, "physical constants (CODATA 2022)\n"); for (size_t i = 0; i < sizeof C / sizeof *C; i++) ph_p(p, "%s = %.12g %s\n", C[i].n, C[i].v, C[i].u);
}
#define OD_MAX 40
typedef struct { int n; PhExpr f[OD_MAX]; double v[OD_MAX + 1]; } OdCtx;
static void od_rhs(void *ctx, double t, const double *y, double *dy) { OdCtx *c = (OdCtx *)ctx; memcpy(c->v, y, (size_t)c->n * sizeof *y); c->v[c->n] = t; for (int i = 0; i < c->n; i++) dy[i] = ph_eval(&c->f[i], c->v); }
static void ph_do_ode(Ph *p) {
    PhV ev, iv, pv, mv; if (!ph_get(p->in, "equations", &ev)) ph_fail(p, "missing \"equations\" ({\"x\": \"v\", \"v\": \"-x\"}: the derivative of each variable)"); if (!ph_get(p->in, "initial", &iv)) ph_fail(p, "missing \"initial\" ({\"x\": 1, \"v\": 0})");
    char **nm, **pn = NULL; PhV *w, *pw; OdCtx *c = PH_NEW(p, OdCtx, 1); c->n = ph_pairs(p, ev, &nm, &w); if (!c->n || c->n > OD_MAX) ph_fail(p, "\"equations\" must have 1 to %d variables", OD_MAX); int np = 0; double *pd = NULL; if (ph_get(p->in, "parameters", &pv)) { np = ph_pairs(p, pv, &pn, &pw); pd = PH_NEW(p, double, np + 1); for (int i = 0; i < np; i++) pd[i] = ph_dbl(p, pw[i], pn[i]); }
    const char *vn[OD_MAX + 1]; for (int i = 0; i < c->n; i++) vn[i] = nm[i]; vn[c->n] = "t"; double *y = PH_NEW(p, double, c->n); for (int i = 0; i < c->n; i++) { PhV q; c->f[i] = ph_compile(p, ph_text(p, w[i]), vn, c->n + 1, (const char *const *)pn, pd, np); if (!ph_get(iv, nm[i], &q)) ph_fail(p, "\"initial\" has no value for %s", nm[i]); y[i] = ph_dbl(p, q, nm[i]); }
    char **mn = NULL; PhV *mw; PhExpr mx[12]; int nm2 = 0; if (ph_get(p->in, "monitor", &mv)) { nm2 = ph_pairs(p, mv, &mn, &mw); if (nm2 > 12) ph_fail(p, "at most 12 \"monitor\" expressions"); for (int i = 0; i < nm2; i++) mx[i] = ph_compile(p, ph_text(p, mw[i]), vn, c->n + 1, (const char *const *)pn, pd, np); }
    double dt[2] = {0, 10}; const double *T = ph_vecn(p, p->in, "time", 2, dt), tol = ph_num(p, "tolerance", 1e-10); if (!(tol >= 1e-14 && tol <= 0.1)) ph_fail(p, "\"tolerance\" must be from 1e-14 to 0.1"); const int ns = ph_int(p, "samples", 20, 1, 2000); double h = 0; long st = 0;
    ph_p(p, "t"); for (int i = 0; i < c->n; i++) ph_p(p, " | %s", nm[i]); for (int i = 0; i < nm2; i++) ph_p(p, " | %s", mn[i]); ph_p(p, "\n");
    for (int s = 0; s <= ns; s++) { const double t = T[0] + (T[1] - T[0]) * s / ns; if (s) st += ph_ode(p, c->n, od_rhs, c, T[0] + (T[1] - T[0]) * (s - 1) / ns, t, y, &h, tol); ph_p(p, "%.8g", t); memcpy(c->v, y, (size_t)c->n * sizeof *y); c->v[c->n] = t; for (int i = 0; i < c->n; i++) ph_p(p, " | %.10g", y[i]); for (int i = 0; i < nm2; i++) ph_p(p, " | %.12g", ph_eval(&mx[i], c->v)); ph_p(p, "\n"); }
    ph_p(p, "(Dormand-Prince 5(4), %ld steps, tolerance %g)\n", st, tol);
}
static double me_pend(double L, double g, double a) { return 4 * sqrt(L / g) * ph_elk(sin(fabs(a) / 2)); }
static void ph_do_pendulum(Ph *p) {
    const double L = ph_pos(p, "length", 1), g = ph_pos(p, "g", PH_G0), a = ph_need(p, "angle"); if (!(fabs(a) < PH_PI)) ph_fail(p, "\"angle\" (radians) must be below pi in size");
    const double T0 = 2 * PH_PI * sqrt(L / g), T = me_pend(L, g, a); ph_p(p, "pendulum, length %g m, g = %g m/s^2, amplitude %.8g rad (%.6g degrees)\nexact period (elliptic integral): %.12g s\nsmall-angle period: %.12g s (%.4g%% short)\nlargest speed: %.10g m/s\nstring tension / weight at the bottom: %.8g\n", L, g, a, a * 180 / PH_PI, T, T0, 100 * (1 - T0 / T), sqrt(2 * g * L * (1 - cos(a))), 3 - 2 * cos(a));
}
static void ph_do_osc(Ph *p) {
    const double m = ph_pos(p, "mass", 1), k = ph_pos(p, "k", 0), c = ph_num(p, "damping", 0), F = ph_num(p, "force", 0), w0 = sqrt(k / m), g = c / (2 * m), x0 = ph_num(p, "x0", 1), v0 = ph_num(p, "v0", 0); if (c < 0) ph_fail(p, "\"damping\" must not be negative");
    const double d = w0 * w0 - g * g; ph_p(p, "oscillator m x'' + c x' + k x = F cos(w t): m %g, c %g, k %g\nnatural frequency: %.10g rad/s (%.10g Hz)\nregime: %s\n", m, c, k, w0, w0 / (2 * PH_PI), c == 0 ? "undamped" : fabs(d) < 1e-12 * w0 * w0 ? "critically damped" : d > 0 ? "underdamped" : "overdamped");
    if (c > 0) ph_p(p, "quality factor: %.10g, critical damping: %.10g\n", w0 * m / c, 2 * sqrt(k * m));
    if (d > 0 && c > 0) ph_p(p, "damped frequency: %.10g rad/s, amplitude falls by e every %.8g s, logarithmic decrement %.8g\n", sqrt(d), 1 / g, 2 * PH_PI * g / sqrt(d));
    double A = 0, ph = 0, w = 0; if (F != 0) { w = ph_pos(p, "drive_frequency", 0); const double re = k - m * w * w, im = c * w; if (re == 0 && im == 0) ph_fail(p, "undamped drive at resonance: the amplitude grows without limit"); A = F / hypot(re, im); ph = atan2(im, re); ph_p(p, "steady state at w = %g rad/s: amplitude %.10g, phase lag %.8g rad, mean power %.8g W\n", w, A, ph, 0.5 * c * w * w * A * A); if (d - g * g > 0) ph_p(p, "resonance (largest amplitude) at %.10g rad/s\n", sqrt(w0 * w0 - 2 * g * g)); }
    if (ph_has(p, "time")) { const double t = ph_need(p, "time"), a0 = x0 - A * cos(ph), b0 = v0 - A * w * sin(ph); double x; if (fabs(d) < 1e-12 * w0 * w0) x = (a0 + (b0 + g * a0) * t) * exp(-g * t); else if (d > 0) { const double q = sqrt(d); x = exp(-g * t) * (a0 * cos(q * t) + (b0 + g * a0) / q * sin(q * t)); } else { const double q = sqrt(-d), s1 = -g + q, s2 = -g - q; x = ((b0 - s2 * a0) * exp(s1 * t) - (b0 - s1 * a0) * exp(s2 * t)) / (s1 - s2); } ph_p(p, "x(%g) = %.12g from x0 = %g, v0 = %g\n", t, x + A * cos(w * t - ph), x0, v0); }
}
typedef struct { double g, k, H; } PjCtx;
static void pj_rhs(void *c, double t, const double *y, double *d) { const PjCtx *q = (const PjCtx *)c; const double v = hypot(y[2], y[3]), k = q->k * (q->H > 0 ? exp(-y[1] / q->H) : 1); (void)t; d[0] = y[2]; d[1] = y[3]; d[2] = -k * v * y[2]; d[3] = -q->g - k * v * y[3]; }
static void ph_do_projectile(Ph *p) {
    const double v = ph_pos(p, "speed", 0), a = ph_num(p, "angle_deg", 45) * PH_PI / 180, y0 = ph_num(p, "height", 0), g = ph_pos(p, "g", PH_G0), vx = v * cos(a), vy = v * sin(a), T = (vy + sqrt(fmax(vy * vy + 2 * g * y0, 0))) / g; if (y0 < 0) ph_fail(p, "\"height\" is the launch height above the ground, not negative");
    ph_p(p, "projectile, %g m/s at %.6g degrees from %g m, g = %g\nwithout air: range %.10g m, flight time %.10g s, highest point %.10g m, impact speed %.10g m/s\n", v, a * 180 / PH_PI, y0, g, vx * T, T, y0 + (vy > 0 ? vy * vy / (2 * g) : 0), sqrt(v * v + 2 * g * y0));
    double k = ph_num(p, "drag_k", 0); if (ph_has(p, "drag_coefficient")) k = ph_need(p, "drag_coefficient") * ph_num(p, "air_density", 1.225) * ph_pos(p, "area", 0) / (2 * ph_pos(p, "mass", 0)); if (k == 0) return;
    if (k < 0) ph_fail(p, "drag must not be negative");
    PjCtx c = {g, k, ph_num(p, "scale_height", 0)}; double y[4] = {0, y0, vx, vy}, h = 0, t = 0, dt = T / 400, top = y0, q[4]; if (!(dt > 0)) return;
    for (int i = 0; i < 4000000; i++) { memcpy(q, y, sizeof q); ph_ode(p, 4, pj_rhs, &c, t, t + dt, y, &h, 1e-11); if (y[1] > top) top = y[1]; if (y[1] < 0) break; t += dt; }
    double lo = 0, hi = dt; for (int i = 0; i < 60; i++) { const double m = 0.5 * (lo + hi); double u[4]; memcpy(u, q, sizeof u); h = 0; ph_ode(p, 4, pj_rhs, &c, t, t + m, u, &h, 1e-11); if (u[1] < 0) hi = m; else { lo = m; memcpy(y, u, sizeof u); } }
    ph_p(p, "with quadratic drag a = -k v^2, k = %.8g 1/m: range %.8g m, flight time %.8g s, highest point about %.6g m, impact speed %.8g m/s at %.5g degrees below horizontal\nterminal speed: %.8g m/s\n", k, y[0], t + lo, top, hypot(y[2], y[3]), atan2(-y[3], y[2]) * 180 / PH_PI, sqrt(g / k));
}
static double me_kepler(double M, double e) { M = M - 2 * PH_PI * floor(M / (2 * PH_PI) + 0.5); double lo = -PH_PI, hi = PH_PI, E = M + e * sin(M); for (int i = 0; i < 100; i++) { const double f = E - e * sin(E) - M; if (f > 0) hi = E; else lo = E; double n = E - f / (1 - e * cos(E)); if (!(n > lo && n < hi)) n = 0.5 * (lo + hi); if (fabs(n - E) < 1e-15) return n; E = n; } return E; }
static void ph_do_orbit(Ph *p) {
    const double mu = ph_has(p, "mu") ? ph_pos(p, "mu", 0) : SI_G * ph_pos(p, "central_mass", 0); double a, e;
    if (ph_has(p, "r1")) { const double r1 = ph_pos(p, "r1", 0), r2 = ph_pos(p, "r2", 0), at = (r1 + r2) / 2, d1 = sqrt(mu / r1) * (sqrt(2 * r2 / (r1 + r2)) - 1), d2 = sqrt(mu / r2) * (1 - sqrt(2 * r1 / (r1 + r2))); ph_p(p, "Hohmann transfer between circular orbits, mu = %.10g m^3/s^2\nfirst burn: %.10g m/s\nsecond burn: %.10g m/s\ntotal: %.10g m/s\ntransfer time: %.10g s\n", mu, d1, d2, fabs(d1) + fabs(d2), PH_PI * sqrt(at * at * at / mu)); return; }
    if (ph_has(p, "position")) {
        const double *r = ph_vecn(p, p->in, "position", 3, NULL), *v = ph_vecn(p, p->in, "velocity", 3, NULL), R = sqrt(ph_dot(3, r, r)), V2 = ph_dot(3, v, v), rv = ph_dot(3, r, v); if (R == 0) ph_fail(p, "\"position\" is zero"); const double h[3] = {r[1] * v[2] - r[2] * v[1], r[2] * v[0] - r[0] * v[2], r[0] * v[1] - r[1] * v[0]}, H = sqrt(ph_dot(3, h, h)), en = V2 / 2 - mu / R; double ev[3]; for (int i = 0; i < 3; i++) ev[i] = ((V2 - mu / R) * r[i] - rv * v[i]) / mu; e = sqrt(ph_dot(3, ev, ev));
        if (H == 0) ph_fail(p, "radial trajectory: no orbital plane");
        const double inc = acos(h[2] / H), nx = -h[1], ny = h[0], nn = hypot(nx, ny); double om = nn > 0 ? atan2(ny, nx) : 0, ar = e < 1e-12 ? 0 : nn > 0 ? acos(fmax(-1, fmin(1, (nx * ev[0] + ny * ev[1]) / nn / e))) * (ev[2] < 0 ? -1 : 1) : atan2(ev[1], ev[0]); const double nu = e < 1e-12 ? 0 : acos(fmax(-1, fmin(1, ph_dot(3, ev, r) / e / R))) * (rv < 0 ? -1 : 1);
        a = -mu / (2 * en); ph_p(p, "orbit from position and velocity, mu = %.10g\nspecific energy: %.10g J/kg, angular momentum %.10g m^2/s\nsemi-major axis: %.10g m\neccentricity: %.10g\ninclination %.8g, ascending node %.8g, argument of periapsis %.8g, true anomaly %.8g degrees\n", mu, en, H, a, e, inc * 180 / PH_PI, om * 180 / PH_PI, ar * 180 / PH_PI, nu * 180 / PH_PI);
        if (en >= 0) { ph_p(p, "unbound (escapes with speed at infinity %.10g m/s), closest approach %.10g m\n", sqrt(2 * en), H * H / mu / (1 + e)); return; }
    } else { a = ph_pos(p, "a", 0); e = ph_num(p, "eccentricity", 0); if (e < 0 || e >= 1) ph_fail(p, "\"eccentricity\" must be from 0 to below 1"); ph_p(p, "elliptic orbit, mu = %.10g, a = %.10g m, e = %g\n", mu, a, e); }
    const double n = sqrt(mu / (a * a * a)); ph_p(p, "period: %.12g s (%.8g days)\nperiapsis %.10g m at %.10g m/s, apoapsis %.10g m at %.10g m/s\nescape speed at periapsis: %.10g m/s\n", 2 * PH_PI / n, 2 * PH_PI / n / 86400, a * (1 - e), sqrt(mu / a * (1 + e) / (1 - e)), a * (1 + e), sqrt(mu / a * (1 - e) / (1 + e)), sqrt(2 * mu / (a * (1 - e))));
    if (ph_has(p, "time")) { const double t = ph_need(p, "time"), E = me_kepler(n * t, e), r = a * (1 - e * cos(E)); ph_p(p, "%g s after periapsis: eccentric anomaly %.12g rad, true anomaly %.12g rad, distance %.10g m, in-plane position (%.10g, %.10g), speed %.10g m/s\n", t, E, 2 * atan2(sqrt(1 + e) * sin(E / 2), sqrt(1 - e) * cos(E / 2)), r, a * (cos(E) - e), a * sqrt(1 - e * e) * sin(E), sqrt(mu * (2 / r - 1 / a))); }
}
typedef struct { int n; double G, eps, *m, *x, *v, *a; } NbCtx;
static double nb_acc(NbCtx *c) { double U = 0; memset(c->a, 0, sizeof(double) * (size_t)(3 * c->n)); for (int i = 0; i < c->n; i++) for (int j = i + 1; j < c->n; j++) { double d[3]; for (int k = 0; k < 3; k++) d[k] = c->x[3 * j + k] - c->x[3 * i + k]; const double r2 = ph_dot(3, d, d) + c->eps * c->eps, r = sqrt(r2), f = c->G / (r2 * r); U -= c->G * c->m[i] * c->m[j] / r; for (int k = 0; k < 3; k++) { c->a[3 * i + k] += f * c->m[j] * d[k]; c->a[3 * j + k] -= f * c->m[i] * d[k]; } } return U; }
static void nb_step(NbCtx *c, double dt) {      /* Yoshida de quarta ordem (simpletico) */
    const double w1 = 1 / (2 - cbrt(2)), w0 = -cbrt(2) * w1, cc[4] = {w1 / 2, (w0 + w1) / 2, (w0 + w1) / 2, w1 / 2}, dd[3] = {w1, w0, w1}; for (int s = 0; s < 4; s++) { for (int i = 0; i < 3 * c->n; i++) c->x[i] += cc[s] * dt * c->v[i]; if (s < 3) { nb_acc(c); for (int i = 0; i < 3 * c->n; i++) c->v[i] += dd[s] * dt * c->a[i]; } }
}
static double nb_energy(NbCtx *c, double *L) { double E = nb_acc(c); L[0] = L[1] = L[2] = 0; for (int i = 0; i < c->n; i++) { const double *x = c->x + 3 * i, *v = c->v + 3 * i; E += 0.5 * c->m[i] * ph_dot(3, v, v); L[0] += c->m[i] * (x[1] * v[2] - x[2] * v[1]); L[1] += c->m[i] * (x[2] * v[0] - x[0] * v[2]); L[2] += c->m[i] * (x[0] * v[1] - x[1] * v[0]); } return E; }
static void ph_do_nbody(Ph *p) {
    PhV v; if (!ph_get(p->in, "bodies", &v)) ph_fail(p, "missing \"bodies\" ([{mass, position: [x,y,z], velocity: [vx,vy,vz], name?}, ...])"); NbCtx c = {0}; PhV *it = ph_items(p, v, &c.n, "bodies"); if (c.n < 1 || c.n > 1000) ph_fail(p, "\"bodies\" must have 1 to 1000 items"); c.m = PH_NEW(p, double, c.n); c.x = PH_NEW(p, double, 3 * c.n); c.v = PH_NEW(p, double, 3 * c.n); c.a = PH_NEW(p, double, 3 * c.n); c.G = ph_num(p, "G", SI_G); c.eps = ph_num(p, "softening", 0);
    for (int i = 0; i < c.n; i++) { double z[3] = {0, 0, 0}; if (*it[i].a != '{') ph_fail(p, "\"bodies\" items are objects {mass, position, velocity}"); c.m[i] = ph_numo(p, it[i], "mass", 1); memcpy(c.x + 3 * i, ph_vecn(p, it[i], "position", 3, NULL), 24); memcpy(c.v + 3 * i, ph_vecn(p, it[i], "velocity", 3, z), 24); }
    const double T = ph_pos(p, "time", 0); const long N = (long)ph_num(p, "steps", 10000); if (N < 1 || N > 1000000000) ph_fail(p, "\"steps\" must be from 1 to 1e9"); const int ns = ph_int(p, "samples", 5, 1, 200); double L0[3], L1[3]; const double E0 = nb_energy(&c, L0); double worst = 0; const int sh = c.n < 10 ? c.n : 10;
    ph_p(p, "gravitational N-body, %d bodies, 4th-order symplectic, %ld steps of %.6g\n", c.n, N, T / N); long done = 0;
    for (int s = 0; s <= ns; s++) { const long to = (long)((double)N * s / ns); for (; done < to; done++) { nb_step(&c, T / N); if (!(done & 255)) ph_deadline(p); } const double E = nb_energy(&c, L1); worst = fmax(worst, fabs(E - E0)); ph_p(p, "t = %.8g\n", T * done / N); for (int i = 0; i < sh; i++) { PhV q; ph_p(p, "  %s: position (%.10g, %.10g, %.10g) velocity (%.8g, %.8g, %.8g)\n", ph_get(it[i], "name", &q) ? ph_text(p, q) : ({ char *b = PH_NEW(p, char, 24); snprintf(b, 24, "body %d", i); b; }), c.x[3 * i], c.x[3 * i + 1], c.x[3 * i + 2], c.v[3 * i], c.v[3 * i + 1], c.v[3 * i + 2]); } }
    double dl = 0, l0 = sqrt(ph_dot(3, L0, L0)); for (int i = 0; i < 3; i++) dl += pow(L1[i] - L0[i], 2); ph_p(p, "energy %.10g, largest relative change %.3g; relative angular momentum change %.3g\n", E0, worst / (fabs(E0) + 1e-300), l0 > 0 ? sqrt(dl) / l0 : 0); if (worst > 1e-4 * fabs(E0)) ph_p(p, "the energy drifts: use more steps (close encounters need small steps) or a softening length\n");
}
static void rb_rhs(void *c, double t, const double *w, double *d) { const double *I = (const double *)c; (void)t; d[0] = (I[1] - I[2]) / I[0] * w[1] * w[2]; d[1] = (I[2] - I[0]) / I[1] * w[2] * w[0]; d[2] = (I[0] - I[1]) / I[2] * w[0] * w[1]; }
static void ph_do_rigid(Ph *p) {
    double A[9] = {0}, w[3]; PhV v;
    if (ph_get(p->in, "points", &v)) { int n; PhV *it = ph_items(p, v, &n, "points"); double M = 0, c[3] = {0}, *q = PH_NEW(p, double, 4 * (n + 1)); for (int i = 0; i < n; i++) { int m; const double *x = ph_vecv(p, it[i], &m, "points"); if (m != 4) ph_fail(p, "\"points\" items are [mass, x, y, z]"); memcpy(q + 4 * i, x, 32); M += x[0]; for (int k = 0; k < 3; k++) c[k] += x[0] * x[k + 1]; } if (!(M > 0)) ph_fail(p, "total mass must be positive"); for (int k = 0; k < 3; k++) c[k] /= M; for (int i = 0; i < n; i++) { double r[3], r2; for (int k = 0; k < 3; k++) r[k] = q[4 * i + 1 + k] - c[k]; r2 = ph_dot(3, r, r); for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) A[3 * a + b] += q[4 * i] * ((a == b) * r2 - r[a] * r[b]); } ph_p(p, "mass %.10g, center of mass (%.10g, %.10g, %.10g)\n", M, c[0], c[1], c[2]); }
    else if (ph_has(p, "shape")) { const char *s = ph_str(p, "shape", ""); const double M = ph_pos(p, "mass", 1); if (!strcmp(s, "sphere") || !strcmp(s, "hollow_sphere")) { const double r = ph_pos(p, "radius", 0); A[0] = A[4] = A[8] = (s[0] == 's' ? 0.4 : 2.0 / 3) * M * r * r; } else if (!strcmp(s, "cylinder")) { const double r = ph_pos(p, "radius", 0), h = ph_pos(p, "height", 0); A[0] = A[4] = M * (3 * r * r + h * h) / 12; A[8] = M * r * r / 2; } else if (!strcmp(s, "box")) { const double *d = ph_vecn(p, p->in, "size", 3, NULL); A[0] = M * (d[1] * d[1] + d[2] * d[2]) / 12; A[4] = M * (d[0] * d[0] + d[2] * d[2]) / 12; A[8] = M * (d[0] * d[0] + d[1] * d[1]) / 12; } else ph_fail(p, "shape must be sphere, hollow_sphere, cylinder (axis z) or box (size)"); }
    else { int n; const PhC *m = ph_sqmat(p, "inertia", &n, 3); if (n != 3) ph_fail(p, "\"inertia\" must be 3 x 3"); ph_herm(p, m, 3, "inertia"); for (int i = 0; i < 9; i++) A[i] = __real__ m[i]; }
    ph_p(p, "inertia tensor about the center of mass:\n"); for (int i = 0; i < 3; i++) ph_p(p, "  %.10g %.10g %.10g\n", A[3 * i], A[3 * i + 1], A[3 * i + 2]);
    double V[9]; memcpy(V, A, sizeof V); ph_symeig(p, 3, V, w); ph_p(p, "principal moments: %.10g, %.10g, %.10g\naxes (columns):\n", w[0], w[1], w[2]); for (int i = 0; i < 3; i++) ph_p(p, "  %.8g %.8g %.8g\n", V[3 * i], V[3 * i + 1], V[3 * i + 2]);
    if (!ph_has(p, "omega")) return;
    const double *o = ph_vecn(p, p->in, "omega", 3, NULL), T = ph_pos(p, "time", 10); if (!(w[0] > 0)) ph_fail(p, "a principal moment is zero: torque-free rotation needs three positive moments"); double b[3], h = 0; for (int k = 0; k < 3; k++) b[k] = V[k] * o[0] + V[3 + k] * o[1] + V[6 + k] * o[2]; const int ns = ph_int(p, "samples", 10, 1, 500); ph_p(p, "torque-free rotation, omega along the principal axes (body frame):\nt | w1 | w2 | w3 | energy | |L|\n");
    for (int s = 0; s <= ns; s++) { if (s) ph_ode(p, 3, rb_rhs, w, T * (s - 1) / ns, T * s / ns, b, &h, 1e-12); ph_p(p, "%.6g | %.8g | %.8g | %.8g | %.10g | %.10g\n", T * s / ns, b[0], b[1], b[2], 0.5 * (w[0] * b[0] * b[0] + w[1] * b[1] * b[1] + w[2] * b[2] * b[2]), sqrt(pow(w[0] * b[0], 2) + pow(w[1] * b[1], 2) + pow(w[2] * b[2], 2))); } ph_p(p, "(rotation about the middle axis is unstable)\n");
}
static void ph_do_collision(Ph *p) {
    const double m1 = ph_pos(p, "m1", 0), m2 = ph_pos(p, "m2", 0), e = ph_num(p, "restitution", 1); if (e < 0 || e > 1) ph_fail(p, "\"restitution\" must be from 0 to 1"); PhV a; double z[3] = {0, 0, 0}, x[3] = {1, 0, 0}, v1[3] = {0}, v2[3] = {0}; const double *n = x;
    if (ph_get(p->in, "v1", &a) && *a.a == '[') { memcpy(v1, ph_vecn(p, p->in, "v1", 3, NULL), 24); memcpy(v2, ph_vecn(p, p->in, "v2", 3, z), 24); n = ph_vecn(p, p->in, "normal", 3, x); } else { v1[0] = ph_need(p, "v1"); v2[0] = ph_num(p, "v2", 0); }
    const double nn = sqrt(ph_dot(3, n, n)); if (nn == 0) ph_fail(p, "\"normal\" is zero"); double rel = 0; for (int i = 0; i < 3; i++) rel += (v1[i] - v2[i]) * n[i] / nn; const double J = (1 + e) * rel * m1 * m2 / (m1 + m2); double k0 = 0, k1 = 0; for (int i = 0; i < 3; i++) { k0 += 0.5 * (m1 * v1[i] * v1[i] + m2 * v2[i] * v2[i]); v1[i] -= J / m1 * n[i] / nn; v2[i] += J / m2 * n[i] / nn; k1 += 0.5 * (m1 * v1[i] * v1[i] + m2 * v2[i] * v2[i]); }
    ph_p(p, "collision along the normal (no friction), restitution %g\nv1 after: (%.10g, %.10g, %.10g)\nv2 after: (%.10g, %.10g, %.10g)\nimpulse: %.10g\nkinetic energy: %.10g before, %.10g after, lost %.10g\n", e, v1[0], v1[1], v1[2], v2[0], v2[1], v2[2], J, k0, k1, ph_zap(k0 - k1, k0));
}
