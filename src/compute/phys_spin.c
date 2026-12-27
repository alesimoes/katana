/* ---------- compute/phys_spin.c: momento angular e spin ----------
 * Clebsch-Gordan, 3j e 6j exatos: prefatores por expoentes de primos, soma de Racah em inteiros de 128 bits. Os argumentos
 * internos sao o dobro dos numeros quanticos (inteiros). */
#define AM_NP 54
static const int AM_P[AM_NP] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97, 101, 103, 107, 109, 113, 127, 131, 137, 139, 149, 151, 157, 163, 167, 173, 179, 181, 191, 193, 197, 199, 211, 223, 227, 229, 233, 239, 241, 251};
typedef struct { int e[AM_NP]; } AmF;                  /* produto de primos^e */
typedef struct { double v; int exact; unsigned long long a, b, c, d; int s; } AmR;      /* v = s (a/b) sqrt(c/d) */
static void am_fact(AmF *f, int n, int k) { for (int i = 0; i < AM_NP && AM_P[i] <= n; i++) for (int q = n / AM_P[i]; q; q /= AM_P[i]) f->e[i] += k * q; }
static void am_int(AmF *f, int n, int k) { for (int i = 0; i < AM_NP; i++) while (n % AM_P[i] == 0) { n /= AM_P[i]; f->e[i] += k; } }
static int am_tri(int a, int b, int c) { return a >= 0 && b >= 0 && c >= 0 && c <= a + b && c >= abs(a - b) && !((a + b + c) & 1); }
static void am_delta(AmF *f, int a, int b, int c) { am_fact(f, (a + b - c) / 2, 1); am_fact(f, (a - b + c) / 2, 1); am_fact(f, (b + c - a) / 2, 1); am_fact(f, (a + b + c) / 2 + 1, -1); }      /* Delta^2 */
/* valor = sinal * sqrt(pre) * soma (-1)^k num!(k) / prod den!(k) */
static AmR am_finish(Ph *p, const AmF *pre, const AmF *t, const int *sg, int n, int sign) {
    AmR r = {0, 1, 0, 1, 1, 1, 1}; AmF lo; if (!n) return r;
    for (int i = 0; i < AM_NP; i++) { lo.e[i] = t[0].e[i]; for (int k = 1; k < n; k++) if (t[k].e[i] < lo.e[i]) lo.e[i] = t[k].e[i]; }
    __int128 S = 0; int over = 0; long double sf = 0, sm = 0, lbase = 0; for (int i = 0; i < AM_NP; i++) lbase += (lo.e[i] + 0.5L * pre->e[i]) * logl(AM_P[i]);
    for (int k = 0; k < n; k++) {
        __int128 q = 1; long double l = 0; for (int i = 0; i < AM_NP; i++) { const int d = t[k].e[i] - lo.e[i]; l += d * logl(AM_P[i]); for (int j = 0; j < d && !over; j++) { if (q > ((__int128)1 << 118) / AM_P[i]) over = 1; else q *= AM_P[i]; } }
        const long double x = sg[k] * expl(l + lbase); sf += x; sm += fabsl(x); if (!over) S += sg[k] * q;
    }
    if (over) { if (sm > 1e9L * fabsl(sf) && sm > 1e-9L) ph_fail(p, "these quantum numbers are too large: the alternating sum loses all precision"); r.exact = -1; r.v = (double)(sign * sf); return r; }
    if (!S) return r;
    r.s = sign; if (S < 0) { S = -S; r.s = -r.s; }
    /* junta: raiz de prod p^pre * (S prod p^lo)^2 */
    AmF e; for (int i = 0; i < AM_NP; i++) { e.e[i] = pre->e[i] + 2 * lo.e[i]; while (S % AM_P[i] == 0) { S /= AM_P[i]; e.e[i] += 2; } }
    long double lv = logl((long double)S); for (int i = 0; i < AM_NP; i++) lv += 0.5L * e.e[i] * logl(AM_P[i]);
    r.v = (double)(r.s * expl(lv)); r.a = 1; const unsigned long long T = 1ull << 58; if (S > (__int128)T) { r.exact = 0; return r; }
    r.a = (unsigned long long)S;
    for (int i = 0; i < AM_NP; i++) { int x = e.e[i]; unsigned long long *q = x > 0 ? &r.a : &r.b, *h = x > 0 ? &r.c : &r.d; x = abs(x); for (; x >= 2; x -= 2) { if (*q > T / AM_P[i]) { r.exact = 0; return r; } *q *= AM_P[i]; } if (x) { if (*h > T / AM_P[i]) { r.exact = 0; return r; } *h *= AM_P[i]; } }
    r.v = r.s * ((double)r.a / (double)r.b) * sqrt((double)r.c / (double)r.d); return r;
}
#define AM_TERMS 260
static AmR am_cg(Ph *p, int j1, int m1, int j2, int m2, int J, int M) {      /* <j1 m1 j2 m2 | J M>, tudo dobrado */
    AmR z = {0, 1, 0, 1, 1, 1, 1}; if (m1 + m2 != M || !am_tri(j1, j2, J) || abs(m1) > j1 || abs(m2) > j2 || abs(M) > J || ((j1 + m1) & 1) || ((j2 + m2) & 1) || ((J + M) & 1)) return z;
    AmF pre = {{0}}, *t = PH_NEW(p, AmF, AM_TERMS); int sg[AM_TERMS], n = 0; am_delta(&pre, j1, j2, J); am_int(&pre, J + 1, 1);
    const int f[6] = {(J + M) / 2, (J - M) / 2, (j1 + m1) / 2, (j1 - m1) / 2, (j2 + m2) / 2, (j2 - m2) / 2}; for (int i = 0; i < 6; i++) am_fact(&pre, f[i], 1);
    for (int k = 0; k < AM_TERMS; k++) { const int d[6] = {k, (j1 + j2 - J) / 2 - k, (j1 - m1) / 2 - k, (j2 + m2) / 2 - k, (J - j2 + m1) / 2 + k, (J - j1 - m2) / 2 + k}; int ok = 1; for (int i = 0; i < 6; i++) ok &= d[i] >= 0; if (!ok) continue; for (int i = 0; i < 6; i++) am_fact(&t[n], d[i], -1); sg[n++] = k & 1 ? -1 : 1; }
    return am_finish(p, &pre, t, sg, n, 1);
}
static AmR am_3j(Ph *p, int a, int b, int c, int x, int y, int w) {      /* (-1)^(a-b-w) / sqrt(2c+1) <a x b y | c -w> */
    AmR r = am_cg(p, a, x, b, y, c, -w); if (r.v == 0) return r;
    const double q = c + 1; r.v /= sqrt(q); if (((a - b - w) / 2) & 1) { r.v = -r.v; r.s = -r.s; }
    if (r.exact > 0) { unsigned long long g = q, x1 = r.c, y1 = g; while (y1) { const unsigned long long u = x1 % y1; x1 = y1; y1 = u; } r.c /= x1; g /= x1; if (r.d > (1ull << 58) / g) r.exact = 0; else r.d *= g;
        for (int i = 0; r.exact > 0 && i < AM_NP; i++) { const unsigned long long s = (unsigned long long)AM_P[i] * AM_P[i]; while (r.d % s == 0) { r.d /= s; r.b *= AM_P[i]; } }
        unsigned long long u = r.a, v = r.b; while (v) { const unsigned long long k = u % v; u = v; v = k; } r.a /= u; r.b /= u; }
    return r;
}
static AmR am_6j(Ph *p, int a, int b, int c, int d, int e, int f) {
    AmR z = {0, 1, 0, 1, 1, 1, 1}; if (!am_tri(a, b, c) || !am_tri(a, e, f) || !am_tri(d, b, f) || !am_tri(d, e, c)) return z;
    AmF pre = {{0}}, *t = PH_NEW(p, AmF, AM_TERMS); int sg[AM_TERMS], n = 0; am_delta(&pre, a, b, c); am_delta(&pre, a, e, f); am_delta(&pre, d, b, f); am_delta(&pre, d, e, c);
    const int l[4] = {(a + b + c) / 2, (a + e + f) / 2, (d + b + f) / 2, (d + e + c) / 2}, h[3] = {(a + b + d + e) / 2, (b + c + e + f) / 2, (a + c + d + f) / 2}; int k0 = 0, k1 = 1 << 20; for (int i = 0; i < 4; i++) if (l[i] > k0) k0 = l[i]; for (int i = 0; i < 3; i++) if (h[i] < k1) k1 = h[i];
    for (int k = k0; k <= k1 && n < AM_TERMS; k++) { am_fact(&t[n], k + 1, 1); for (int i = 0; i < 4; i++) am_fact(&t[n], k - l[i], -1); for (int i = 0; i < 3; i++) am_fact(&t[n], h[i] - k, -1); sg[n++] = k & 1 ? -1 : 1; }
    return am_finish(p, &pre, t, sg, n, 1);
}
static double am_9j(Ph *p, const int *j) {
    double s = 0; for (int x = 0; x <= 240; x++) { if (!am_tri(j[0], j[8], x) || !am_tri(j[3], j[7], x) || !am_tri(j[1], j[5], x)) continue; const double q = am_6j(p, j[0], j[3], j[6], j[7], j[8], x).v * am_6j(p, j[1], j[4], j[7], j[3], x, j[5]).v * am_6j(p, j[2], j[5], j[8], x, j[0], j[1]).v; s += (x & 1 ? -1 : 1) * (x + 1) * q; }
    return s;
}
static void am_show(Ph *p, AmR r) {
    if (r.exact < 0) { ph_p(p, "%.9g (floating point)", r.v); return; }
    ph_p(p, "%.15g", r.v); if (!r.exact || r.v == 0 || (r.b == 1 && r.c == 1 && r.d == 1)) return;
    ph_p(p, " = %s", r.s < 0 ? "-" : ""); const int rad = r.c != 1 || r.d != 1;
    if (r.a != 1 || r.b != 1 || !rad) { ph_p(p, "%llu", r.a); if (r.b != 1) ph_p(p, "/%llu", r.b); if (rad) ph_p(p, " "); }
    if (rad) { ph_p(p, "sqrt(%llu", r.c); if (r.d != 1) ph_p(p, "/%llu", r.d); ph_p(p, ")"); }
}
static int am_half(Ph *p, double x, const char *k, int neg) { const double d = 2 * x; if (d != floor(d) || fabs(d) > 120 || (!neg && d < 0)) ph_fail(p, "\"%s\" must be an integer or half-integer%s up to 60", k, neg ? "" : " not negative"); return (int)d; }
static int am_get(Ph *p, const char *k, int neg) { return am_half(p, ph_need(p, k), k, neg); }
static void am_j(Ph *p, int d) { if (d & 1) ph_p(p, "%d/2", d); else ph_p(p, "%d", d / 2); }
static void ph_do_cg(Ph *p) {
    const int j1 = am_get(p, "j1", 0), j2 = am_get(p, "j2", 0);
    if (ph_has(p, "J")) {
        const int J = am_get(p, "J", 0), m1 = am_get(p, "m1", 1), m2 = am_get(p, "m2", 1), M = ph_has(p, "M") ? am_get(p, "M", 1) : m1 + m2; ph_p(p, "<j1 m1 j2 m2 | J M> = "); am_show(p, am_cg(p, j1, m1, j2, m2, J, M)); ph_p(p, "\n");
        if (m1 + m2 != M) ph_p(p, "zero because m1 + m2 != M\n"); else if (!am_tri(j1, j2, J)) ph_p(p, "zero by the triangle rule\n");
        return;
    }
    if ((j1 + 1) * (j2 + 1) > 60) ph_fail(p, "the full table is for small spins: give J, m1 and m2");
    ph_p(p, "coupling "); am_j(p, j1); ph_p(p, " x "); am_j(p, j2); ph_p(p, " = "); for (int J = abs(j1 - j2); J <= j1 + j2; J += 2) { if (J > abs(j1 - j2)) ph_p(p, " + "); am_j(p, J); } ph_p(p, " (Condon-Shortley phase)\n");
    for (int J = j1 + j2; J >= abs(j1 - j2); J -= 2) for (int M = J; M >= -J; M -= 2) { ph_p(p, "|"); am_j(p, J); ph_p(p, ", "); am_j(p, M); ph_p(p, "> ="); int f = 1; for (int m1 = j1; m1 >= -j1; m1 -= 2) { const AmR r = am_cg(p, j1, m1, j2, M - m1, J, M); if (r.v == 0) continue; ph_p(p, f ? " (" : " + ("); am_show(p, r); ph_p(p, ")|"); am_j(p, m1); ph_p(p, ", "); am_j(p, M - m1); ph_p(p, ">"); f = 0; } ph_p(p, "\n"); }
}
static void ph_do_wigner(Ph *p) {
    int n; const double *j = ph_vec(p, "j", &n); if (n != 6 && n != 9) ph_fail(p, "\"j\" needs 6 numbers (3j: j1 j2 j3 m1 m2 m3; 6j: j1..j6) or 9 (9j, by rows)"); const char *k = ph_str(p, "kind", n == 9 ? "9j" : "6j"); int d[9]; for (int i = 0; i < n; i++) d[i] = am_half(p, j[i], "j", !strcmp(k, "3j") && i > 2);
    ph_p(p, "Wigner %s = ", k); if (!strcmp(k, "3j") && n == 6) am_show(p, am_3j(p, d[0], d[1], d[2], d[3], d[4], d[5])); else if (!strcmp(k, "6j") && n == 6) am_show(p, am_6j(p, d[0], d[1], d[2], d[3], d[4], d[5])); else if (!strcmp(k, "9j") && n == 9) ph_p(p, "%.15g", ph_zap(am_9j(p, d), 1)); else ph_fail(p, "kind must be 3j or 6j (6 numbers) or 9j (9 numbers)");
    ph_p(p, "\n");
}
/* d^j_{m' m}(beta) pela diagonalizacao de Jy: estavel para j grande */
static double *am_dmat(Ph *p, int j2, double beta) {
    const int n = j2 + 1; PhC *a = PH_NEW(p, PhC, n * n), *v = PH_NEW(p, PhC, n * n); double *w = PH_NEW(p, double, n), *d = PH_NEW(p, double, n * n);      /* linha 0 = m = j */
    for (int i = 0; i + 1 < n; i++) { const double m = j2 / 2.0 - i - 1, c = 0.5 * sqrt(j2 / 2.0 * (j2 / 2.0 + 1) - m * (m + 1)); a[i * n + i + 1] = PH_C(0, -c); a[(i + 1) * n + i] = PH_C(0, c); }
    ph_hermeig(p, n, a, w, v); for (int i = 0; i < n; i++) for (int k = 0; k < n; k++) { PhC s = 0; for (int q = 0; q < n; q++) s += v[i * n + q] * ph_conj(v[k * n + q]) * ph_cexp(PH_C(0, -beta * (j2 / 2.0 - (n - 1 - q)))); d[i * n + k] = __real__ s; }
    return d;
}
static PhC am_ylm(int l, int m, double th, double ph) {
    const int a = abs(m); const double x = cos(th), s = sin(th); double pm = sqrt(1 / (4 * PH_PI)); for (int k = 1; k <= a; k++) pm *= -s * sqrt((2 * k + 1) / (2.0 * k));      /* P normalizado, fase de Condon-Shortley */
    double p1 = pm, p0 = 0; for (int k = a + 1; k <= l; k++) { const double A = sqrt((4.0 * k * k - 1) / ((double)k * k - a * a)), B = k > a + 1 ? sqrt(((k - 1.0) * (k - 1.0) - a * a) / (4 * (k - 1.0) * (k - 1.0) - 1)) : 0, q = A * (x * p1 - B * p0); p0 = p1; p1 = q; }
    if (m < 0 && (a & 1)) p1 = -p1;
    return p1 * PH_C(cos(m * ph), sin(m * ph));
}
static void ph_do_angular(Ph *p) {
    const char *k = ph_str(p, "kind", ph_has(p, "l") ? "ylm" : "spin");
    if (!strcmp(k, "ylm")) { const int l = ph_int(p, "l", 0, 0, 1000), m = ph_int(p, "m", 0, -l, l); const PhC y = am_ylm(l, m, ph_need(p, "theta"), ph_num(p, "phi", 0)); ph_p(p, "Y_%d^%d(theta, phi) = %.15g%+.15gi (theta = polar angle in rad, Condon-Shortley phase)\n|Y|^2 = %.12g\n", l, m, __real__ y, ph_zap(__imag__ y, 1), ph_abs2(y)); return; }
    const int j = am_half(p, ph_has(p, "j") ? ph_need(p, "j") : ph_num(p, "s", 0.5), "j", 0), n = j + 1;
    if (!strcmp(k, "rotation")) { if (n > 41) ph_fail(p, "j up to 20 here"); const double b = ph_need(p, "beta"); const double *d = am_dmat(p, j, b); ph_p(p, "Wigner d matrix, j = "); am_j(p, j); ph_p(p, ", beta = %.10g rad, rows m' and columns m from +j to -j\n", b); for (int i = 0; i < n; i++) { for (int q = 0; q < n; q++) ph_p(p, " %.10g", ph_zap(d[i * n + q], 1)); ph_p(p, "\n"); } return; }
    if (strcmp(k, "spin")) ph_fail(p, "kind must be spin, rotation or ylm");
    if (n > 16) ph_fail(p, "spin matrices are printed up to j = 15/2");
    ph_p(p, "spin operators for j = "); am_j(p, j); ph_p(p, " (hbar = 1), basis m = +j ... -j\nJz = diag("); for (int i = 0; i < n; i++) ph_p(p, "%s%g", i ? ", " : "", j / 2.0 - i); ph_p(p, ")\nJ+ upper diagonal (Jx = (J+ + J-)/2, Jy = (J+ - J-)/2i):"); for (int i = 0; i + 1 < n; i++) { const double m = j / 2.0 - i - 1; ph_p(p, " %.10g", sqrt(j / 2.0 * (j / 2.0 + 1) - m * (m + 1))); } ph_p(p, "\nJ^2 = %g\n", j / 2.0 * (j / 2.0 + 1));
    PhV v; if (ph_get(p->in, "state", &v)) {
        int m; PhV *it = ph_items(p, v, &m, "state"); if (m != n) ph_fail(p, "\"state\" must have %d numbers", n); PhC *c = PH_NEW(p, PhC, n); double nr = 0, z = 0, z2 = 0; for (int i = 0; i < n; i++) { c[i] = ph_cx(p, it[i], "state"); nr += ph_abs2(c[i]); } if (nr == 0) ph_fail(p, "\"state\" is zero"); PhC up = 0, up2 = 0;
        for (int i = 0; i < n; i++) { const double mz = j / 2.0 - i; z += mz * ph_abs2(c[i]) / nr; z2 += mz * mz * ph_abs2(c[i]) / nr; if (i) { const double q = sqrt(j / 2.0 * (j / 2.0 + 1) - mz * (mz + 1)); up += ph_conj(c[i - 1]) * c[i] * q / nr; if (i > 1) up2 += ph_conj(c[i - 2]) * c[i] * q * sqrt(j / 2.0 * (j / 2.0 + 1) - (mz + 1) * (mz + 2)) / nr; } }
        const double x = __real__ up, y = __imag__ up, jj = j / 2.0 * (j / 2.0 + 1), a = (jj - z2) / 2, b = __real__ up2 / 2; ph_p(p, "for the given state: <Jx> = %.10g, <Jy> = %.10g, <Jz> = %.10g\nuncertainties: %.10g, %.10g, %.10g (dJx dJy >= |<Jz>|/2 = %.10g)\n", ph_zap(x, 1), ph_zap(y, 1), ph_zap(z, 1), sqrt(fmax(a + b - x * x, 0)), sqrt(fmax(a - b - y * y, 0)), sqrt(fmax(z2 - z * z, 0)), fabs(z) / 2);
    }
}
static void ph_do_atom(Ph *p) {      /* hidrogenoide: estrutura fina (Dirac) e Zeeman fraco */
    const int n = ph_int(p, "n", 2, 1, 50); const double Z = ph_pos(p, "Z", 1), al = 7.2973525643e-3, mc2 = 510998.95069, muB = 5.7883817982e-5; const double M = ph_num(p, "nuclear_mass_u", 1.00727646688) * 931494103.72, mr = 1 / (1 + mc2 / M); if (Z * al >= 1) ph_fail(p, "Z is too large for a point nucleus"); const double B = ph_num(p, "B", 0);
    ph_p(p, "hydrogen-like levels, Z = %g, n = %d (point nucleus, reduced mass; no Lamb shift, no hyperfine structure)\nBohr energy: %.10g eV\nlevel | energy (eV) | fine shift (eV) | Lande g\n", Z, n, -mr * mc2 * Z * Z * al * al / (2.0 * n * n));
    for (int l = 0; l < n && l < 8; l++) for (int j2 = l ? 2 * l - 1 : 1; j2 <= 2 * l + 1; j2 += 2) { const double k = (j2 + 1) / 2.0, q = Z * al, d = k - sqrt(k * k - q * q), ne = n - d, t = q / ne, e = -mr * mc2 * t * t / (sqrt(1 + t * t) * (1 + sqrt(1 + t * t))), bo = -mr * mc2 * q * q / (2.0 * n * n), J = j2 / 2.0, gl = 1 + (J * (J + 1) - l * (l + 1.0) + 0.75) / (2 * J * (J + 1));
        ph_p(p, "%d%c%d/2 | %.12g | %.6g | %.6g", n, "spdfghik"[l], j2, e, e - bo, gl); if (B != 0) ph_p(p, " | Zeeman splitting between neighbouring m_j at %g T: %.6g eV", B, gl * muB * B); ph_p(p, "\n"); }
}
