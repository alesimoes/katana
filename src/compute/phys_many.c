/* ---------- compute/phys_many.c: muitos corpos: cadeias e redes de spin, Hubbard, quench, Ising classico ---------- */
typedef struct { int n, ne; const PhEdge *e; PhSpin h; double *diag; } PhSpinCtx;
static void sp_apply(void *c, const double *x, double *y) {      /* bit 0 = spin para cima (Z = +1) */
    const PhSpinCtx *s = (const PhSpinCtx *)c; const size_t N = (size_t)1 << s->n;
    for (size_t b = 0; b < N; b++) y[b] += s->diag[b] * x[b];
    if (s->h.jx != 0 || s->h.jy != 0) for (int i = 0; i < s->ne; i++) {
        const size_t A = (size_t)1 << s->e[i].u, B = (size_t)1 << s->e[i].v; const double w = s->e[i].w, eq = w * (s->h.jx - s->h.jy), df = w * (s->h.jx + s->h.jy);
        for (size_t b = 0; b < N; b++) { const double f = !(b & A) == !(b & B) ? eq : df; if (f != 0) y[b ^ A ^ B] += f * x[b]; }
    }
    if (s->h.hx != 0) for (int i = 0; i < s->n; i++) { const size_t A = (size_t)1 << i; for (size_t b = 0; b < N; b++) y[b ^ A] += s->h.hx * x[b]; }
}
static PhSpinCtx sp_ctx(Ph *p, int n, const PhEdge *e, int ne, PhSpin h) {
    PhSpinCtx s = {n, ne, e, h, PH_NEW(p, double, (size_t)1 << n)};
    for (size_t b = 0; b < (size_t)1 << n; b++) { double d = 0; for (int i = 0; i < ne; i++) d += h.jz * e[i].w * ((b >> e[i].u ^ b >> e[i].v) & 1 ? -1 : 1); s.diag[b] = d + h.hz * (n - 2 * ph_pop(b)); }
    return s;
}
static PhEdge *sp_lattice(Ph *p, int *n, int *ne, int *chain, char *desc, size_t cap, int maxn, int defn) {
    *chain = 0; if (ph_has(p, "edges")) { PhEdge *e = ph_edges(p, "edges", ne, n, maxn); *n = ph_int(p, "sites", *n, *n, maxn); snprintf(desc, cap, "%d sites, %d given bonds", *n, *ne); return e; }
    const char *l = ph_str(p, "lattice", "chain"); const int per = ph_flag(p, "periodic", 0); PhEdge *e; int k = 0;
    if (!strcmp(l, "chain")) {
        *n = ph_int(p, "sites", defn, 2, maxn); e = PH_NEW(p, PhEdge, *n + 1); for (int i = 0; i + 1 < *n; i++) e[k++] = (PhEdge){i, i + 1, 1};
        if (per && *n > 2) e[k++] = (PhEdge){*n - 1, 0, 1};
        *chain = per && *n > 2 ? 2 : 1; snprintf(desc, cap, "%s chain of %d sites", *chain == 2 ? "periodic" : "open", *n);
    } else if (!strcmp(l, "square")) {
        const int X = ph_int(p, "width", 4, 1, maxn), Y = ph_int(p, "height", X, 1, maxn); if (X * Y > maxn || X * Y < 2) ph_fail(p, "the lattice must have 2 to %d sites", maxn);
        *n = X * Y; e = PH_NEW(p, PhEdge, 2 * *n);
        for (int y = 0; y < Y; y++) for (int x = 0; x < X; x++) { if (x + 1 < X || (per && X > 2)) e[k++] = (PhEdge){y * X + x, y * X + (x + 1) % X, 1}; if (y + 1 < Y || (per && Y > 2)) e[k++] = (PhEdge){y * X + x, ((y + 1) % Y) * X + x, 1}; }
        snprintf(desc, cap, "%s %d x %d square lattice", per ? "periodic" : "open", X, Y);
    } else ph_fail(p, "lattice must be chain or square, or give \"edges\"");
    *ne = k; return e;
}
/* Ising transverso por fermions livres. Aberta: energias de modo = 2 x valores singulares da bidiagonal (h, J). Periodica: setor par */
static double sp_ising_free(Ph *p, int n, double J, double h, int per, double *gap) {
    J = fabs(J); h = fabs(h); double e = 0; *gap = 2 * fabs(J - h);
    if (per) { for (int m = 0; m < n; m++) { const double k = (2 * m + 1) * PH_PI / n; e -= sqrt(J * J + h * h - 2 * J * h * cos(k)); } return e; }
    PhBlk *mk = ph_mark(p); double *d = PH_NEW(p, double, n), *o = PH_NEW(p, double, n + 1);      /* M M^T tridiagonal */
    for (int i = 0; i < n; i++) { d[i] = h * h + (i + 1 < n ? J * J : 0); if (i) o[i] = h * J; }
    ph_tql(p, n, d, o, NULL, 0); for (int i = 0; i < n; i++) e -= sqrt(fmax(d[i], 0));
    *gap = 2 * sqrt(fmax(d[0], 0)); ph_release(p, mk); return e;
}
static double sp_entropy(Ph *p, int n, int k, const double *v) {      /* k primeiros sitios, bits */
    PhBlk *mk = ph_mark(p); const int A = 1 << k; const size_t B = (size_t)1 << (n - k); double *r = PH_NEW(p, double, (size_t)A * A), *w = PH_NEW(p, double, A), S = 0;
    for (size_t b = 0; b < B; b++) { const double *x = v + (b << k); for (int i = 0; i < A; i++) if (x[i] != 0) for (int j = 0; j < A; j++) r[(size_t)i * A + j] += x[i] * x[j]; }
    ph_symeig(p, A, r, w); for (int i = 0; i < A; i++) if (w[i] > 1e-15) S -= w[i] * log2(w[i]);
    ph_release(p, mk); return S < 1e-12 ? 0 : S;
}
static void ph_do_spin(Ph *p) {
    char md[200], ld[100]; const PhSpin h = sp_model(p, md, sizeof md); int n, ne, chain; const char *mt = ph_str(p, "method", "auto"); const PhEdge *e = sp_lattice(p, &n, &ne, &chain, ld, sizeof ld, 400, 12);
    int dm = !strcmp(mt, "dmrg"); if (!dm && strcmp(mt, "auto") && strcmp(mt, "exact")) ph_fail(p, "method must be auto, exact or dmrg");
    if (!dm && n > 18) { if (chain == 1 && strcmp(mt, "exact")) dm = 1; else ph_fail(p, "%d sites: exact diagonalization goes to 18; above that only an open chain (DMRG, up to 400 sites)", n); }
    if (dm && chain != 1) ph_fail(p, "DMRG here takes an open chain (lattice chain, periodic false)");
    ph_p(p, "%s\n%s\n", md, ld); double *mx, *mz, *zz, e0; const int c0 = n / 2 - n / 4;
    if (dm) {
        const PhDm r = dm_ground(p, n, h, ph_int(p, "max_bond", 48, 2, 256), ph_int(p, "sweeps", 12, 1, 100)); e0 = r.e; mx = r.mx; mz = r.mz; zz = r.zz;
        if (r.conv < 0) ph_fail(p, "DMRG hit the time limit at energy %.10g (not converged); raise \"seconds\" or lower max_bond", r.e);
        ph_p(p, "method: two-site DMRG, bond dimension %d, %d sweeps, truncated weight %.2g, last energy change %.2g%s\nground energy: %.12g (%.10g per site; variational upper bound)\nentanglement entropy across the middle: %.8f bits\n", r.chi, r.sweeps, r.trunc, r.de, r.conv ? "" : " (NOT converged: more sweeps)", r.e, r.e / n, r.S);
    } else {
        PhSpinCtx c = sp_ctx(p, n, e, ne, h); const size_t N = (size_t)1 << n; int lv = ph_int(p, "levels", n > 14 ? 2 : 4, 1, 20); if ((size_t)lv > N) lv = (int)N;
        double *w = PH_NEW(p, double, lv), *v = PH_NEW(p, double, (size_t)lv * N); const double res = ph_lanczos(p, N, sp_apply, &c, lv, w, v, NULL, n > 16 ? 30 : 60, 1e-10, 80); e0 = w[0];
        ph_p(p, "method: exact (Lanczos in 2^%d states, residual %.1g)\nground energy: %.12g (%.10g per site)\nlowest levels:", n, res, w[0], w[0] / n); int deg = 0; for (int i = 0; i < lv; i++) { ph_p(p, " %.10g", w[i]); deg += w[i] - w[0] < 1e-7 * (1 + fabs(w[0])); }
        ph_p(p, "\n"); if (deg > 1) ph_p(p, "the ground level is degenerate (at least %d states): the averages below are for one state of it\n", deg); else if (lv > 1) ph_p(p, "gap: %.10g\n", w[1] - w[0]);
        ph_p(p, "entanglement entropy of sites 0..%d: %.8f bits\n", n / 2 - 1, sp_entropy(p, n, n / 2, v));
        mx = PH_NEW(p, double, n); mz = PH_NEW(p, double, n); zz = PH_NEW(p, double, n);
        for (int i = 0; i < n; i++) for (size_t b = 0; b < N; b++) { const double q = v[b] * v[b], z = b >> i & 1 ? -1 : 1; mx[i] += v[b] * v[b ^ (size_t)1 << i]; mz[i] += q * z; zz[i] += q * z * (b >> c0 & 1 ? -1 : 1); }
    }
    double sx = 0, sz = 0; for (int i = 0; i < n; i++) { sx += mx[i]; sz += mz[i]; }
    ph_p(p, "mean <X> per site: %.10g, mean <Z> per site: %.10g\ncorrelations <Z_%d Z_i>:", ph_zap(sx / n, 1e3), ph_zap(sz / n, 1e3), c0); for (int i = c0 + 1; i < n && i <= c0 + 12; i++) ph_p(p, " %d: %.7g", i, ph_zap(zz[i], 1e3));
    ph_p(p, "\n"); int same = 1; for (int i = 0; i < ne; i++) same &= e[i].w == 1;
    const char *m = ph_str(p, "model", "ising");
    if (!strcmp(m, "ising") && chain && same && h.hz == 0 && (chain == 1 || h.jz < 0 || !(n & 1))) { double g; const double f = sp_ising_free(p, n, h.jz, h.hx, chain == 2, &g); ph_p(p, "free-fermion solution: ground energy %.12g (difference %.2g), %s %.10g; critical point |h| = |J|\n", f, e0 - f, chain == 2 ? "gap of the infinite chain" : "lowest excitation", g); }
    if (!strcmp(m, "heisenberg") && chain && h.hz == 0 && h.jz > 0) ph_p(p, "infinite chain (Bethe ansatz): %.10g per site\n", 4 * h.jz * (0.25 - log(2)));
    int nt; const double *T = ph_vec(p, "temperatures", &nt);
    if (nt) {      /* canonico, espectro completo */
        if (n > 10) ph_fail(p, "\"temperatures\" needs the whole spectrum: at most 10 sites");
        const int N = 1 << n; PhSpinCtx c = sp_ctx(p, n, e, ne, h); double *H = PH_NEW(p, double, (size_t)N * N), *w = PH_NEW(p, double, N), *x = PH_NEW(p, double, N); for (int i = 0; i < N; i++) { x[i] = 1; sp_apply(&c, x, H + (size_t)i * N); x[i] = 0; }
        ph_symeig(p, N, H, w); ph_p(p, "thermal equilibrium (k_B = 1), per site:\n  T | energy | heat capacity | entropy\n");
        for (int t = 0; t < nt; t++) { if (!(T[t] > 0)) ph_fail(p, "temperatures must be positive"); double Z = 0, a = 0, b = 0; for (int i = 0; i < N; i++) { const double q = exp(-(w[i] - w[0]) / T[t]); Z += q; a += q * (w[i] - w[0]); b += q * (w[i] - w[0]) * (w[i] - w[0]); } a /= Z; b /= Z; ph_p(p, "  %g | %.8g | %.8g | %.8g\n", T[t], (a + w[0]) / n, (b - a * a) / T[t] / T[t] / n, (log(Z) + a / T[t]) / n); }
    }
}
/* exp(-i H t) por polinomios de Chebyshev; H real, partes real e imaginaria separadas; bound >= norma de H */
static void sp_evolve(Ph *p, PhSpinCtx *c, double bound, double t, double *re, double *im) {
    const size_t N = (size_t)1 << c->n; PhBlk *mk = ph_mark(p); const double z = bound * t; const int K = (int)(z + 12 * cbrt(z + 1) + 20);
    double *B[2] = {re, im}, *o[2] = {PH_NEW(p, double, N), PH_NEW(p, double, N)}, *T0 = PH_NEW(p, double, N), *T1 = PH_NEW(p, double, N), *T2 = PH_NEW(p, double, N), *J = PH_NEW(p, double, K + 1);
    { double hi = 0, a = 1e-280, s = 0; const int M = K + 30 + (int)z; for (int k = M; k >= 0; k--) { if (k <= K) J[k] = a; if (!(k & 1)) s += k ? 2 * a : a; const double pr = z > 0 ? 2 * k / z * a - hi : 0; hi = a; a = pr; if (fabs(a) > 1e200) { a *= 1e-200; hi *= 1e-200; s *= 1e-200; for (int q = k; q <= K; q++) J[q] *= 1e-200; } } for (int k = 0; k <= K; k++) J[k] = z > 0 ? J[k] / s : k == 0; }      /* recorrencia de Miller, normalizada por J0 + 2 soma J2k = 1 */
    for (int q = 0; q < 2; q++) {
        memcpy(T0, B[q], N * sizeof *T0); memset(T1, 0, N * sizeof *T1); sp_apply(c, T0, T1); for (size_t i = 0; i < N; i++) T1[i] /= bound;
        for (int k = 0; k <= K; k++) {      /* coeficiente (2 - d_k0) (-i)^k J_k */
            const double *T = k ? T1 : T0; const double w = (k ? 2 : 1) * J[k]; const int f = k & 3;      /* (-i)^k: 1, -i, -1, i */
            const int im1 = f & 1; const double sg = f == 0 || f == 3 ? 1 : -1; double *d = o[q ^ im1]; const double s2 = sg * (q && im1 ? -1 : 1); for (size_t i = 0; i < N; i++) d[i] += s2 * w * T[i];
            if (k) { memset(T2, 0, N * sizeof *T2); sp_apply(c, T1, T2); for (size_t i = 0; i < N; i++) T2[i] = 2 * T2[i] / bound - T0[i]; double *s = T0; T0 = T1; T1 = T2; T2 = s; }
        }
        ph_deadline(p);
    }
    memcpy(re, o[0], N * sizeof *re); memcpy(im, o[1], N * sizeof *im); ph_release(p, mk);
}
static double sp_bound(const PhSpinCtx *c) { double b = 1e-9; for (int i = 0; i < c->ne; i++) b += fabs(c->e[i].w) * (fabs(c->h.jx) + fabs(c->h.jy) + fabs(c->h.jz)); return b + c->n * (fabs(c->h.hx) + fabs(c->h.hz)); }
static void ph_do_quench(Ph *p) {
    char md[200], ld[100]; const PhSpin h = sp_model(p, md, sizeof md); int n, ne, chain; const PhEdge *e = sp_lattice(p, &n, &ne, &chain, ld, sizeof ld, 18, 10); PhSpinCtx c = sp_ctx(p, n, e, ne, h); const size_t N = (size_t)1 << n;
    const char *st = ph_str(p, "state", "up"); double *re = PH_NEW(p, double, N), *im = PH_NEW(p, double, N), *r0 = PH_NEW(p, double, N);
    if (!strcmp(st, "up")) re[0] = 1; else if (!strcmp(st, "plus")) for (size_t i = 0; i < N; i++) re[i] = 1 / sqrt((double)N);
    else { size_t b = 0; if (!strcmp(st, "neel")) for (int i = 1; i < n; i += 2) b |= (size_t)1 << i; else if (!strcmp(st, "domain_wall")) for (int i = n / 2; i < n; i++) b |= (size_t)1 << i;
        else { if ((int)strlen(st) != n || strspn(st, "01") != (size_t)n) ph_fail(p, "state must be up, plus, neel, domain_wall or a string of %d digits 0 (up) and 1 (down)", n); for (int i = 0; i < n; i++) b |= (size_t)(st[i] == '1') << i; }
        re[b] = 1; }
    memcpy(r0, re, N * sizeof *re); const double t = ph_pos(p, "time", 5); const int ns = ph_int(p, "samples", 10, 1, 200), site = ph_int(p, "site", n / 2, 0, n - 1); const double bd = sp_bound(&c);
    ph_p(p, "%s\n%s, starting state %s, exact evolution (hbar = 1)\nt | <Z> mean | <X> mean | <Z> site %d | return probability | half-chain entropy (bits) | energy\n", md, ld, st, site);
    double *y = PH_NEW(p, double, N);
    for (int s = 0; s <= ns; s++) {
        if (s) sp_evolve(p, &c, bd, t / ns, re, im);
        double z = 0, x = 0, zs = 0, a = 0, b = 0, en = 0; for (size_t i = 0; i < N; i++) { const double q = re[i] * re[i] + im[i] * im[i]; z += q * (n - 2 * ph_pop(i)); zs += q * (i >> site & 1 ? -1 : 1); a += r0[i] * re[i]; b += r0[i] * im[i]; for (int k = 0; k < n; k++) { const size_t j = i ^ (size_t)1 << k; x += re[i] * re[j] + im[i] * im[j]; } }
        for (int q = 0; q < 2; q++) { double *v = q ? im : re; memset(y, 0, N * sizeof *y); sp_apply(&c, v, y); en += ph_dot(N, v, y); }
        ph_p(p, "%.6g | %.8g | %.8g | %.8g | %.8g", s * t / ns, ph_zap(z / n, 100), ph_zap(x / n, 100), ph_zap(zs, 100), a * a + b * b);
        { const int k = n / 2 < 7 ? n / 2 : 7, A = 1 << k; PhBlk *mk = ph_mark(p); PhC *r = PH_NEW(p, PhC, A * A), *V = PH_NEW(p, PhC, A * A); double *w = PH_NEW(p, double, A), S = 0; for (size_t q = 0; q < N >> k; q++) for (int i = 0; i < A; i++) for (int j = 0; j < A; j++) { const size_t I = q << k; r[i * A + j] += PH_C(re[I + i], im[I + i]) * PH_C(re[I + j], -im[I + j]); }
          ph_hermeig(p, A, r, w, V); for (int i = 0; i < A; i++) if (w[i] > 1e-14) S -= w[i] * log2(w[i]);
          ph_p(p, " | %.6g | %.8g\n", S < 1e-10 ? 0 : S, ph_zap(en, bd)); ph_release(p, mk); }
    }
    if (n / 2 > 7) ph_p(p, "(entropy taken for the first 7 sites)\n");
}
/* ---------- Hubbard: H = -t soma (c+ c + h.c.) + U soma n_cima n_baixo, setor (nup, ndn), Lanczos ---------- */
typedef struct { int n, ne, nu, nd; const PhEdge *e; uint32_t *su, *sd; int *ix; double t, U; } HbCtx;
static void hb_apply(void *ctx, const double *x, double *y) {
    const HbCtx *h = (const HbCtx *)ctx;
    for (int a = 0; a < h->nu; a++) for (int b = 0; b < h->nd; b++) y[(size_t)a * h->nd + b] += h->U * ph_pop(h->su[a] & h->sd[b]) * x[(size_t)a * h->nd + b];
    for (int k = 0; k < h->ne; k++) { const uint32_t A = 1u << h->e[k].u, B = 1u << h->e[k].v, lo = A < B ? A : B, hi = A < B ? B : A, md = (hi - 1) & ~(lo | (lo - 1)); const double w = -h->t * h->e[k].w;      /* sinal: eletrons entre os dois sitios */
        for (int a = 0; a < h->nu; a++) { const uint32_t s = h->su[a]; if (!(s & A) == !(s & B)) continue; const double f = ph_pop(s & md) & 1 ? -w : w; const double *q = x + (size_t)a * h->nd; double *z = y + (size_t)h->ix[s ^ A ^ B] * h->nd; for (int b = 0; b < h->nd; b++) z[b] += f * q[b]; }
        for (int b = 0; b < h->nd; b++) { const uint32_t s = h->sd[b]; if (!(s & A) == !(s & B)) continue; const double f = ph_pop(s & md) & 1 ? -w : w; const int j = h->ix[(s ^ A ^ B)]; for (int a = 0; a < h->nu; a++) y[(size_t)a * h->nd + j] += f * x[(size_t)a * h->nd + b]; } }
}
static double hb_ground(Ph *p, int n, const PhEdge *e, int ne, double t, double U, int up, int dn, int lv, double *w, double *docc) {
    HbCtx h = {n, ne, 0, 0, e, PH_NEW(p, uint32_t, 1 << n), PH_NEW(p, uint32_t, 1 << n), PH_NEW(p, int, 1 << n), t, U};
    for (uint32_t s = 0; s < 1u << n; s++) { if (ph_pop(s) == up) { h.ix[s] = h.nu; h.su[h.nu++] = s; } if (ph_pop(s) == dn) { h.ix[s] = up == dn ? h.ix[s] : h.nd; h.sd[h.nd++] = s; } }
    const size_t N = (size_t)h.nu * h.nd; if (N > 1200000) ph_fail(p, "%zu states: the exact Hubbard solution goes to 1.2 million (use fewer sites or electrons)", N);
    if ((size_t)lv > N) lv = (int)N;
    double *v = PH_NEW(p, double, N * (size_t)lv); ph_lanczos(p, N, hb_apply, &h, lv, w, v, NULL, N > 200000 ? 24 : 60, 1e-10, 80); for (int i = lv; i < 1; i++) w[i] = 0;
    double d = 0; for (int a = 0; a < h.nu; a++) for (int b = 0; b < h.nd; b++) d += v[(size_t)a * h.nd + b] * v[(size_t)a * h.nd + b] * ph_pop(h.su[a] & h.sd[b]);
    *docc = d / n; return (double)N;
}
static void ph_do_hubbard(Ph *p) {
    char ld[100]; int n, ne, chain; const PhEdge *e = sp_lattice(p, &n, &ne, &chain, ld, sizeof ld, 14, 6); const double t = ph_num(p, "t", 1), U = ph_num(p, "U", 4); const int up = ph_int(p, "up", (n + 1) / 2, 0, n), dn = ph_int(p, "down", n / 2, 0, n); double w[3], d;
    const double N = hb_ground(p, n, e, ne, t, U, up, dn, 2, w, &d);
    ph_p(p, "Hubbard model, H = -t sum (c^+ c + h.c.) + U sum n_up n_down, t = %g, U = %g\n%s, %d up and %d down electrons, %.0f states, exact (Lanczos)\nground energy: %.12g (%.10g per site)\n", t, U, ld, up, dn, N, w[0], w[0] / n); if (N > 1) ph_p(p, "next level in the sector: %.10g\n", w[1]);
    ph_p(p, "double occupancy per site: %.10g\nlocal moment <m_z^2> per site: %.10g\n", d, (double)(up + dn) / n - 2 * d);
}
/* ---------- Ising classico: H = -J soma s s' - h soma s, k_B = 1 ---------- */
static double ic_onsager(double J, double T, double *m) {      /* energia por sitio da rede quadrada infinita; magnetizacao espontanea */
    const double b = J / T, k = 2 * sinh(2 * b) / pow(cosh(2 * b), 2), s = sinh(2 * b); *m = s > 1 ? pow(1 - pow(s, -4), 0.125) : 0;
    const double q = 2 * pow(tanh(2 * b), 2) - 1; return -J / tanh(2 * b) * (1 + (fabs(k) >= 1 - 1e-13 ? 0 : 2 / PH_PI * q * ph_elk(k)));
}
typedef struct { double e, c, m, se; long n; } IcMc;
static IcMc ic_mc(Ph *p, int L, double J, double h, double T, long sweeps) {      /* Wolff (h = 0, J > 0) ou Metropolis */
    const int N = L * L; int8_t *s = PH_NEW(p, int8_t, N); int *st = PH_NEW(p, int, N); IcMc r = {0}; const int wolff = h == 0 && J > 0; const double pa = 1 - exp(-2 * J / T); for (int i = 0; i < N; i++) s[i] = 1;
    double E = -2.0 * J * N - h * N, M = N, a = 0, a2 = 0, am = 0, bl[20] = {0}; const long burn = sweeps / 5 + 10; long cnt = 0; const double t0 = ph_clock(), lim = (p->tmax - (t0 - p->t0)) * 0.9;
    for (long k = 0; k < burn + sweeps; k++) {
        if (!(k & 63) && ph_clock() - t0 > lim) break;
        if (wolff) for (int done = 0; done < N;) {
            const int i0 = (int)(ph_u(p) * N); const int8_t v = s[i0]; int t = 0, fl = 0; st[t++] = i0; s[i0] = (int8_t)-v;
            while (t) { const int i = st[--t], x = i % L, y = i / L; fl++; const int nb[4] = {y * L + (x + 1) % L, y * L + (x + L - 1) % L, ((y + 1) % L) * L + x, ((y + L - 1) % L) * L + x}; for (int q = 0; q < 4; q++) if (s[nb[q]] == v && ph_u(p) < pa) { s[nb[q]] = (int8_t)-v; st[t++] = nb[q]; } }
            done += fl;
        } else for (int q = 0; q < N; q++) { const int i = (int)(ph_u(p) * N), x = i % L, y = i / L, sm = s[y * L + (x + 1) % L] + s[y * L + (x + L - 1) % L] + s[((y + 1) % L) * L + x] + s[((y + L - 1) % L) * L + x]; const double d = 2 * s[i] * (J * sm + h); if (d <= 0 || ph_u(p) < exp(-d / T)) s[i] = (int8_t)-s[i]; }
        if (k < burn) continue;
        E = M = 0; for (int y = 0; y < L; y++) for (int x = 0; x < L; x++) { const int v = s[y * L + x]; M += v; E -= J * v * (s[y * L + (x + 1) % L] + s[((y + 1) % L) * L + x]) + h * v; }
        a += E; a2 += E * E; am += h == 0 ? fabs(M) : M; bl[(k - burn) * 20 / sweeps] += E; cnt++;
    }
    if (cnt < 2) ph_fail(p, "time limit before equilibrium: use a smaller size"); 
    r.e = a / cnt / N; r.c = (a2 / cnt - (a / cnt) * (a / cnt)) / (T * T) / N; r.m = am / cnt / N; r.n = cnt;
    if (cnt == sweeps) { double v = 0; for (int i = 0; i < 20; i++) v += pow(bl[i] / ((double)sweeps / 20) / N - r.e, 2); r.se = sqrt(v / 20 / 19); }
    return r;
}
static void ph_do_iclass(Ph *p) {
    const int dim = ph_int(p, "dimension", 2, 1, 2); const double J = ph_num(p, "J", 1), h = ph_num(p, "h", 0), T = ph_pos(p, "T", dim == 2 ? 2.269185314213022 : 1); if (J == 0) ph_fail(p, "\"J\" must not be zero");
    ph_p(p, "classical Ising model, H = -J sum s s' - h sum s, J = %g, h = %g, T = %.10g (k_B = 1)\n", J, h, T);
    if (dim == 1) {
        const double b = 1 / T, r = sqrt(exp(2 * b * J) * pow(sinh(b * h), 2) + exp(-2 * b * J)), l1 = exp(b * J) * cosh(b * h) + r, l2 = exp(b * J) * cosh(b * h) - r; ph_p(p, "infinite chain, transfer matrix:\nfree energy per site: %.12g\nmagnetization per site: %.12g\ncorrelation length: %.10g sites\n", -T * log(l1), exp(b * J) * sinh(b * h) / r, 1 / log(fabs(l1 / l2)));
        if (h == 0) ph_p(p, "energy per site: %.12g\nheat capacity per site: %.12g\n", -J * tanh(J / T), pow(J / T / cosh(J / T), 2));
        ph_p(p, "no phase transition at T > 0\n"); return;
    }
    if (h == 0) { double m; const double u = ic_onsager(fabs(J), T, &m); ph_p(p, "infinite square lattice (Onsager):\ncritical temperature: %.12g\nenergy per site: %.10g\nspontaneous %smagnetization: %.10g\n", 2 * fabs(J) / log(1 + sqrt(2)), u, J < 0 ? "staggered " : "", m); }
    const int L = ph_int(p, "size", 0, 0, 1024); if (!L) { if (h != 0) ph_fail(p, "no closed solution with a field: give \"size\" for a simulation"); return; }
    if (L < 2) ph_fail(p, "\"size\" must be at least 2");
    const long sw = ph_int(p, "sweeps", 5000, 100, 100000000); const IcMc r = ic_mc(p, L, J, h, T, sw);
    ph_p(p, "Monte Carlo on a periodic %d x %d lattice (%s, %ld sweeps):\nenergy per site: %.7g", L, L, h == 0 && J > 0 ? "Wolff clusters" : "Metropolis", r.n, r.e); if (r.se > 0) ph_p(p, " +- %.2g", r.se); ph_p(p, "\nheat capacity per site: %.6g\n%s per site: %.6g\n", r.c, h == 0 ? "|magnetization|" : "magnetization", r.m);
}
