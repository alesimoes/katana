/* ---------- compute/phys_qalgo.c: amplificacao e estimativa de amplitude, HHL, passeios quanticos ---------- */
/* nucleo da estimativa de fase: probabilidade de ler k em M com fase f (em voltas) */
static double pq_kernel(double f, double k, double M) { double d = f - k / M; d -= floor(d + 0.5); const double s = sin(PH_PI * d); return fabs(s) < 1e-13 ? 1 : pow(sin(PH_PI * M * d) / (M * s), 2); }
/* ponto fixo (fases de Yoder, Low e Chuang) no plano {bom, ruim}; devolve a probabilidade de sucesso depois de L consultas (L impar) */
static double pq_fixed(double lam, double delta, int L, double *al) {
    const double g = 1 / cosh(acosh(1 / delta) / L); const int l = (L - 1) / 2; const PhC s[2] = {sqrt(1 - lam), sqrt(lam)}; PhC a[2] = {s[0], s[1]};
    for (int j = 0; j < l; j++) al[j] = 2 * atan2(1, tan(2 * PH_PI * (j + 1) / L) * sqrt(1 - g * g));
    for (int j = 0; j < l; j++) {
        const double be = -al[l - 1 - j]; a[1] *= ph_cexp(PH_C(0, be));
        const PhC o = (1 - ph_cexp(PH_C(0, -al[j]))) * (s[0] * a[0] + s[1] * a[1]); a[0] = -(a[0] - o * s[0]); a[1] = -(a[1] - o * s[1]);
    }
    return ph_abs2(a[1]);
}
static double pq_prob(Ph *p) {      /* probabilidade inicial de sucesso */
    double a;
    if (ph_has(p, "items")) { const double N = ph_pos(p, "items", 0), M = ph_num(p, "marked", 1); if (M < 0 || M > N) ph_fail(p, "\"marked\" must be from 0 to items"); a = M / N; }
    else a = ph_need(p, "success");
    if (!(a > 0 && a <= 1)) ph_fail(p, "the initial success probability must be above 0 and at most 1");
    return a;
}
static void ph_do_amplify(Ph *p) {
    const double a = pq_prob(p), th = asin(sqrt(a)); const double kb = floor(PH_PI / (4 * th)), k0 = kb >= 1 && pow(sin((2 * kb - 1) * th), 2) > pow(sin((2 * kb + 1) * th), 2) ? kb - 1 : kb;
    ph_p(p, "amplitude amplification: initial success probability %.8g, angle theta = %.10g rad\n", a, th);
    ph_p(p, "best number of iterations: %.0f, success probability %.10g\nclassical repetition needs about %.6g tries on average\n", k0, pow(sin((2 * k0 + 1) * th), 2), 1 / a);
    if (ph_has(p, "iterations")) { const int k = ph_int(p, "iterations", 0, 0, 1000000000); ph_p(p, "after %d iterations: %.10g\n", k, pow(sin((2.0 * k + 1) * th), 2)); }
    else { ph_p(p, "iterations: probability\n"); const int top = k0 < 11 ? (int)k0 + 1 : 12; for (int i = 0; i <= top; i++) { const double k = k0 < 11 ? i : floor(i * (k0 + 1) / top); ph_p(p, "  %.0f: %.8f\n", k, pow(sin((2 * k + 1) * th), 2)); } }
    if (a < 1 && th < 1.0) {      /* exata: gira por um angulo menor (item extra) para terminar em 1 */
        const double m = ceil(PH_PI / (4 * th) - 0.5), t = PH_PI / (4 * m + 2); ph_p(p, "exact version: lower the initial probability to sin^2(pi/(4m+2)) = %.10g with one extra qubit (m = %.0f), then %.0f iterations succeed with probability 1\n", pow(sin(t), 2), m, m);
    }
    if (ph_has(p, "delta")) {
        const double d = ph_need(p, "delta"); if (!(d > 0 && d < 1)) ph_fail(p, "\"delta\" must be between 0 and 1 (failure probability at most delta^2)");
        double L = ceil(log(2 / d) / sqrt(a)); if (L > 1e6) ph_fail(p, "fixed-point search would need %.3g queries", L);
        int Li = (int)L | 1; double *al = PH_NEW(p, double, Li); const double pr = pq_fixed(a, d, Li, al);
        ph_p(p, "fixed-point search, delta = %g: %d queries (%d iterations) reach success %.10g; it stays at least %.8g for every initial probability above this one\nphases alpha_j (beta_j = -alpha_(l+1-j)):", d, Li - 1, (Li - 1) / 2, pr, 1 - d * d);
        for (int j = 0; j < (Li - 1) / 2 && j < 12; j++) ph_p(p, " %.6g", al[j]);
        ph_p(p, "\n");
    }
}
static double pq_ae(double a, int m, double *dist) {      /* distribuicao da estimativa; devolve a mais provavel */
    const int M = 1 << m; const double f = asin(sqrt(a)) / PH_PI; int b = 0;
    for (int y = 0; y < M; y++) { dist[y] = 0.5 * (pq_kernel(f, y, M) + pq_kernel(-f, y, M)); if (dist[y] > dist[b] + 1e-14) b = y; }
    return pow(sin(PH_PI * b / M), 2);
}
static void ph_do_ampest(Ph *p) {
    const double a = pq_prob(p); const int m = ph_int(p, "bits", 6, 1, 20), M = 1 << m; double *d = PH_NEW(p, double, M); const double e = pq_ae(a, m, d);
    const double er = 2 * PH_PI * sqrt(a * (1 - a)) / M + PH_PI * PH_PI / ((double)M * M); double in = 0; for (int y = 0; y < M; y++) if (fabs(pow(sin(PH_PI * y / M), 2) - a) <= er) in += d[y];
    ph_p(p, "amplitude estimation with %d phase bits (%d uses of the Grover operator)\ntrue probability: %.10g\nmost likely estimate: %.10g\nerror bound: %.4g, met with probability %.6f (guaranteed at least 8/pi^2 = 0.8106)\nmain outcomes:\n", m, M - 1, a, e, er, in);
    char *done = PH_NEW(p, char, M);
    for (int r = 0; r < 8; r++) { int b = -1; for (int y = 0; y <= M / 2; y++) if (!done[y]) { const double q = d[y] + (y && y < M / 2 ? d[M - y] : 0); if (b < 0 || q > d[b] + (b && b < M / 2 ? d[M - b] : 0)) b = y; } if (b < 0) break; done[b] = 1; const double q = d[b] + (b && b < M / 2 ? d[M - b] : 0); if (q < 1e-6) break; ph_p(p, "  estimate %.8f with probability %.6f\n", pow(sin(PH_PI * b / M), 2), q); }
}

/* ---------- HHL: o circuito inteiro calculado na base propria de A (identico ao vetor de estado, sem montar as portas) ---------- */
typedef struct { double prob, fid, kappa, t; int neg; } PhHhl;
static PhHhl pq_hhl(Ph *p, int n, const PhC *A, const PhC *b, int m, double time, PhC *x, PhC *xc) {
    PhHhl r = {0}; const int M = 1 << m; PhC *a = PH_NEW(p, PhC, n * n), *V = PH_NEW(p, PhC, n * n), *be = PH_NEW(p, PhC, n); double *w = PH_NEW(p, double, n), nb = 0, lo = 1e300, hi = 0;
    memcpy(a, A, (size_t)(n * n) * sizeof *a); ph_hermeig(p, n, a, w, V);
    for (int i = 0; i < n; i++) nb += ph_abs2(b[i]);
    nb = sqrt(nb); if (nb == 0) ph_fail(p, "\"b\" is the zero vector");
    for (int j = 0; j < n; j++) { for (int i = 0; i < n; i++) be[j] += ph_conj(V[i * n + j]) * b[i] / nb; lo = fmin(lo, fabs(w[j])); hi = fmax(hi, fabs(w[j])); if (w[j] < 0) r.neg = 1; }
    if (lo <= 1e-12 * hi) ph_fail(p, "the matrix is singular (smallest eigenvalue %.3g)", lo);
    r.kappa = hi / lo;
    if (time > 0) r.t = time;
    else {      /* o maior autovalor cai num inteiro do relogio; escolhe o que deixa os outros mais perto de inteiros */
        const int top = r.neg ? M / 2 - 1 : M - 1; double bs = 1e300;
        for (int k = (top + 1) / 2 > 0 ? (top + 1) / 2 : 1; k <= top; k++) { double s = 0; for (int j = 0; j < n; j++) { const double q = w[j] / hi * k, f = fabs(q - floor(q + 0.5)); s = fmax(s, f / fmax(fabs(q), 0.5)); } if (s < bs - 1e-12) { bs = s; r.t = 2 * PH_PI * k / (M * hi); } }
    }
    double C; const double unit = 2 * PH_PI / (M * r.t);      /* C = menor autovalor lido com peso */
#define PQ_LAM(k) (unit * (r.neg && (k) >= M / 2 ? (k) - M : (k)))
    C = fmax(lo, unit);
    PhC *y = PH_NEW(p, PhC, n); double pr = 0;
    /* sucesso: ancila em 1; o relogio volta a 0 so se a fase e exata, por isso a fidelidade usa a componente em 0 e o resto conta como erro */
    double keep = 0;
    for (int j = 0; j < n; j++) {
        PhC z = 0; const double f = w[j] * r.t / (2 * PH_PI);
        for (int k = 0; k < M; k++) { const double l = PQ_LAM(k); if (l == 0) continue; double g = C / l; if (g > 1) g = 1; if (g < -1) g = -1; const double q = pq_kernel(f - floor(f), k, M); z += q * g; pr += ph_abs2(be[j]) * q * g * g; }
        y[j] = z * be[j]; keep += ph_abs2(y[j]);
    }
#undef PQ_LAM
    r.prob = pr; double nx = 0, nc = 0;
    for (int i = 0; i < n; i++) { x[i] = xc[i] = 0; for (int j = 0; j < n; j++) { x[i] += V[i * n + j] * y[j]; xc[i] += V[i * n + j] * be[j] * nb / w[j]; } nx += ph_abs2(x[i]); nc += ph_abs2(xc[i]); }
    PhC ov = 0; for (int i = 0; i < n; i++) { x[i] /= sqrt(nx); ov += ph_conj(xc[i]) * x[i] / sqrt(nc); }
    r.fid = ph_abs2(ov) * keep / pr;
    return r;
}
static void ph_do_hhl(Ph *p) {
    int n0, nb; PhC *A0 = ph_sqmat(p, "matrix", &n0, 32); PhV bv; if (!ph_get(p->in, "b", &bv)) ph_fail(p, "missing \"b\"");
    PhV *bi = ph_items(p, bv, &nb, "b"); if (nb != n0) ph_fail(p, "\"b\" must have %d numbers", n0);
    int herm = 1; for (int i = 0; i < n0; i++) for (int j = 0; j < n0; j++) if (ph_cabs(A0[i * n0 + j] - ph_conj(A0[j * n0 + i])) > 1e-12 * (1 + ph_cabs(A0[i * n0 + j]))) herm = 0;
    const int n = herm ? n0 : 2 * n0; PhC *A = PH_NEW(p, PhC, n * n), *b = PH_NEW(p, PhC, n), *x = PH_NEW(p, PhC, n), *xc = PH_NEW(p, PhC, n);
    for (int i = 0; i < n0; i++) { b[i] = ph_cx(p, bi[i], "b"); for (int j = 0; j < n0; j++) { if (herm) A[i * n + j] = A0[i * n0 + j]; else { A[i * n + n0 + j] = A0[i * n0 + j]; A[(n0 + j) * n + i] = ph_conj(A0[i * n0 + j]); } } }
    const int m = ph_int(p, "clock_qubits", 8, 2, 14); const PhHhl r = pq_hhl(p, n, A, b, m, ph_num(p, "time", 0), x, xc); int q = 0; while ((1 << q) < n) q++;
    ph_p(p, "HHL for a %dx%d system%s\nqubits: %d for the vector, %d clock, 1 ancilla\ncondition number: %.6g\nevolution time t: %.8g%s\nsuccess probability (ancilla = 1): %.8g\nfidelity with the exact solution, clock back at 0: %.10f\n", n0, n0, herm ? "" : " (not Hermitian: solved through [[0, A], [A^H, 0]])", q, m, r.kappa, r.t, ph_has(p, "time") ? "" : " (chosen so the eigenvalues fall near clock integers)", r.prob, r.fid);
    const int o = herm ? 0 : n0; double nc = 0; for (int i = 0; i < n; i++) nc += ph_abs2(xc[i]);
    ph_p(p, "state |x> (normalized):"); for (int i = 0; i < n0; i++) { ph_p(p, " "); ph_pc(p, x[o + i]); }
    ph_p(p, "\nexact solution of A x = b:"); for (int i = 0; i < n0; i++) { ph_p(p, " "); ph_pc(p, xc[o + i]); }
    ph_p(p, "\nits norm: %.10g\nThe quantum output is only the state: reading every entry costs the exponential advantage; the circuit was evaluated in the eigenbasis of A, with ideal exp(iAt).\n", sqrt(nc));
}

/* ---------- passeios quanticos ---------- */
static void pq_line(Ph *p, int T, const PhC *c0, double *prob) {      /* moeda de Hadamard; prob[x + T] */
    const int W = 2 * T + 1; PhC *a = PH_NEW(p, PhC, 2 * W), *b = PH_NEW(p, PhC, 2 * W); const double r = sqrt(0.5); a[2 * T] = c0[0]; a[2 * T + 1] = c0[1];
    for (int t = 0; t < T; t++) {      /* moeda 0 anda para a esquerda, 1 para a direita */
        memset(b, 0, (size_t)(2 * W) * sizeof *b);
        for (int x = T - t; x <= T + t; x += 2) { const PhC u = r * (a[2 * x] + a[2 * x + 1]), v = r * (a[2 * x] - a[2 * x + 1]); b[2 * (x - 1)] += u; b[2 * (x + 1) + 1] += v; }
        PhC *s = a; a = b; b = s;
    }
    for (int x = 0; x < W; x++) prob[x] = ph_abs2(a[2 * x]) + ph_abs2(a[2 * x + 1]);
}
typedef struct { int n; double *w, *V; } PhWalk;      /* exp(-i H t) por diagonalizacao */
static void pq_walk(const PhWalk *k, double t, const PhC *a0, PhC *a) {
    for (int i = 0; i < k->n; i++) a[i] = 0;
    for (int j = 0; j < k->n; j++) { PhC c = 0; for (int i = 0; i < k->n; i++) c += k->V[i * k->n + j] * a0[i]; c *= ph_cexp(PH_C(0, -k->w[j] * t)); for (int i = 0; i < k->n; i++) a[i] += c * k->V[i * k->n + j]; }
}
static double *pq_graph(Ph *p, int *n) {      /* matriz de adjacencia */
    const char *g = ph_str(p, "graph", NULL); double *A;
    if (g) {
        const int cube = !strcmp(g, "hypercube"); int N = ph_int(p, cube ? "dimension" : "nodes", cube ? 4 : 16, 1, cube ? 8 : 256); if (cube) N = 1 << N;
        A = PH_NEW(p, double, N * N);
        for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) if (i != j)
            A[i * N + j] = !strcmp(g, "complete") ? 1 : !strcmp(g, "cycle") ? (j == (i + 1) % N || i == (j + 1) % N) : !strcmp(g, "path") ? abs(i - j) == 1 : cube ? ph_pop((uint64_t)(i ^ j)) == 1 : !strcmp(g, "star") ? !i || !j : (ph_fail(p, "graph must be complete, cycle, path, star or hypercube (or give \"edges\")"), 0);
        *n = N; return A;
    }
    int ne; const PhEdge *e = ph_edges(p, "edges", &ne, n, 256); *n = ph_int(p, "nodes", *n, *n > 1 ? *n : 2, 256); A = PH_NEW(p, double, *n * *n);
    for (int i = 0; i < ne; i++) { A[e[i].u * *n + e[i].v] += e[i].w; A[e[i].v * *n + e[i].u] += e[i].w; }
    return A;
}
static void ph_do_walk(Ph *p) {
    const char *kind = ph_str(p, "kind", ph_has(p, "graph") || ph_has(p, "edges") ? (ph_has(p, "marked") ? "search" : "graph") : "line");
    if (!strcmp(kind, "line")) {
        const int T = ph_int(p, "steps", 100, 1, 5000); const char *c = ph_str(p, "coin", "symmetric"); const double r = sqrt(0.5); PhC c0[2] = {r, PH_C(0, r)};
        if (!strcmp(c, "left")) { c0[0] = 1; c0[1] = 0; } else if (!strcmp(c, "right")) { c0[0] = 0; c0[1] = 1; } else if (strcmp(c, "symmetric")) ph_fail(p, "coin must be symmetric, left or right");
        double *q = PH_NEW(p, double, 2 * T + 1), m = 0, v = 0; pq_line(p, T, c0, q); for (int x = -T; x <= T; x++) { m += x * q[x + T]; v += (double)x * x * q[x + T]; }
        ph_p(p, "discrete quantum walk on the line, Hadamard coin, %d steps, starting coin %s\nmean position: %.8g\nstandard deviation: %.8g (classical walk: %.8g)\nsecond moment / steps^2: %.8f (long-time limit 1 - 1/sqrt(2) = 0.29289322)\npeaks:\n", T, c, ph_zap(m, T), sqrt(v - m * m), sqrt(T), v / T / T);
        char *u = PH_NEW(p, char, 2 * T + 1); for (int k = 0; k < 10; k++) { int b = -1; for (int x = 0; x <= 2 * T; x++) if (!u[x] && (b < 0 || q[x] > q[b] + 1e-15)) b = x; if (b < 0 || q[b] < 1e-9) break; u[b] = 1; ph_p(p, "  x = %d: %.8f\n", b - T, q[b]); }
        return;
    }
    const int se = !strcmp(kind, "search"); if (!se && strcmp(kind, "graph")) ph_fail(p, "kind must be line, graph or search");
    int n; double *A = pq_graph(p, &n); PhWalk k = {n, PH_NEW(p, double, n), PH_NEW(p, double, n * n)}; PhC *a0 = PH_NEW(p, PhC, n), *a = PH_NEW(p, PhC, n);
    if (!se) {      /* H = gamma A (ou gamma L) */
        const int s = ph_int(p, "start", 0, 0, n - 1), lap = ph_flag(p, "laplacian", 0); const double g = ph_num(p, "gamma", 1), t = ph_num(p, "time", 1);
        for (int i = 0; i < n; i++) { double d = 0; for (int j = 0; j < n; j++) d += A[i * n + j]; for (int j = 0; j < n; j++) k.V[i * n + j] = g * (lap ? (i == j ? d : 0) - A[i * n + j] : A[i * n + j]); }
        ph_symeig(p, n, k.V, k.w); a0[s] = 1; pq_walk(&k, t, a0, a);
        ph_p(p, "continuous-time quantum walk on %d nodes, H = gamma %s, gamma = %g, start %d\nprobabilities at t = %g:\n", n, lap ? "(D - A)" : "A", g, s, t); for (int i = 0; i < n && i < 128; i++) ph_p(p, "  %d: %.8f\n", i, ph_abs2(a[i]));
        double ret = 0; for (int i = 0; i < n; i++) { double q = 0; for (int j = 0; j < n;) { int e = j; double u = 0; while (e < n && fabs(k.w[e] - k.w[j]) < 1e-9 * (1 + fabs(k.w[j]))) { u += k.V[i * n + e] * k.V[s * n + e]; e++; } q += u * u; j = e; } if (i == s) ret = q; }
        ph_p(p, "time-averaged probability of being back at the start: %.8f\n", ret);
        return;
    }
    const int w = ph_int(p, "marked", 0, 0, n - 1);      /* busca espacial: H = -gamma A - |w><w|, partindo do estado uniforme */
    double best = -1, bg = 0, bt = 0; const double gu = ph_num(p, "gamma", 0); for (int i = 0; i < n; i++) a0[i] = 1 / sqrt(n);
    ph_symeig(p, n, memcpy(k.V, A, sizeof(double) * (size_t)(n * n)), k.w); double gc = 0; const double top = k.w[n - 1];
    for (int j = 0; j < n; j++) if (top - k.w[j] > 1e-9 * (1 + fabs(top))) gc += pow(k.V[w * n + j], 2) / (top - k.w[j]);      /* acoplamento critico: soma |<w|k>|^2 / (E0 - Ek) */
    const double g0 = gu > 0 ? gu : gc;
    for (int f = gu > 0 ? 0 : -10; f <= (gu > 0 ? 0 : 10); f++) {
        const double g = g0 * (1 + 0.02 * f); for (int i = 0; i < n * n; i++) k.V[i] = -g * A[i];
        k.V[w * n + w] -= 1; ph_symeig(p, n, k.V, k.w); ph_deadline(p);
        double *c = PH_NEW(p, double, n); for (int j = 0; j < n; j++) { double s = 0; for (int i = 0; i < n; i++) s += k.V[i * n + j] / sqrt(n); c[j] = s * k.V[w * n + j]; }
        const double tm = 3 * PH_PI / 2 * sqrt(n) * 1.2;
        for (int s = 0; s <= 1500; s++) { const double t = tm * s / 1500; PhC z = 0; for (int j = 0; j < n; j++) z += c[j] * ph_cexp(PH_C(0, -k.w[j] * t)); if (ph_abs2(z) > best) { best = ph_abs2(z); bg = g; bt = t; } }
    }
    ph_p(p, "spatial search by continuous-time quantum walk on %d nodes, marked node %d\nH = -gamma A - |w><w|, uniform start\ncritical gamma (perturbative): %.8g\nbest success probability: %.8f at gamma = %.8g, time %.6g\n(pi/2) sqrt(N) = %.6g, the ideal time on the complete graph; random guess: %.6g\n", n, w, gc, best, bg, bt, PH_PI / 2 * sqrt(n), 1.0 / n);
}
