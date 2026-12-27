/* ---------- compute/phys_test.c: katana physics selftest [filtro] ----------
 * Cada conta contra um resultado analitico (ou contra outro metodo independente). */
static int g_pt_n, g_pt_bad; static const char *g_pt_f; static char g_pt_out[60000];
static int pt_on(const char *n) { return !g_pt_f || strstr(n, g_pt_f); }
static void pt_eq(const char *n, double got, double want, double tol) {
    if (!pt_on(n)) return;
    const int ok = ph_finite(got) && fabs(got - want) <= tol; g_pt_n++; g_pt_bad += !ok; printf("%s %s: %.12g (expected %.12g, tolerance %.1g)\n", ok ? "ok  " : "FAIL", n, got, want, tol); fflush(stdout);
}
/* roda pelo mesmo caminho da ferramenta e le o k-esimo numero depois do rotulo */
static double pt_num(const char *problem, const char *json, const char *label, int k) {
    const PhOpT *op = NULL; for (int i = 0; i < PH_NOPS; i++) if (!strcmp(g_ph_ops[i].name, problem)) op = &g_ph_ops[i];
    if (!op || !ph_run(op, (PhV){json, json + strlen(json)}, 120, 1, g_pt_out, sizeof g_pt_out)) { printf("     %s: %.300s\n", problem, op ? g_pt_out : "unknown"); return 1e300; }
    const char *q = strstr(g_pt_out, label); if (!q) { printf("     %s: no '%s' in the result\n", problem, label); return 1e300; }
    for (q += strlen(label);; k--) { while (*q && !(isdigit((unsigned char)*q) || ((*q == '-' || *q == '.') && isdigit((unsigned char)q[1])))) q++; if (!*q) return 1e300; char *e; const double v = strtod(q, &e); if (!k) return v; q = e; }
}
#define PT(n, prob, js, lab, k, want, tol) do { if (pt_on(n)) pt_eq(n, pt_num(prob, js, lab, k), want, tol); } while (0)
/* linha que comeca por prefixo, coluna k separada por " | " */
static double pt_row(const char *problem, const char *json, const char *start, int col) {
    if (pt_num(problem, json, "", 0) == 1e300) return 1e300;
    char s[80]; snprintf(s, sizeof s, "\n%s |", start); const char *q = strstr(g_pt_out, s); if (!q) return 1e300;
    for (q++; col; col--) { q = strstr(q, " | "); if (!q) return 1e300; q += 3; }
    return atof(q);
}
#define PR(n, prob, js, row, col, want, tol) do { if (pt_on(n)) pt_eq(n, pt_row(prob, js, row, col), want, tol); } while (0)
static void pt_core(Ph *p) {      /* algebra linear e pecas internas */
    if (pt_on("linear algebra")) {
        const int n = 40; double *a = PH_NEW(p, double, n * n), *z = PH_NEW(p, double, n * n), *w = PH_NEW(p, double, n), er = 0; for (int i = 0; i < n; i++) for (int j = 0; j <= i; j++) a[i * n + j] = a[j * n + i] = ph_u(p) - 0.5; memcpy(z, a, sizeof(double) * (size_t)(n * n)); ph_symeig(p, n, z, w);
        for (int i = 0; i < n; i++) for (int k = 0; k < n; k++) { double s = 0, o = 0; for (int j = 0; j < n; j++) { s += a[i * n + j] * z[j * n + k]; o += z[j * n + i] * z[j * n + k]; } er = fmax(er, fmax(fabs(s - w[k] * z[i * n + k]), fabs(o - (i == k)))); }
        pt_eq("linear algebra: real symmetric eigenproblem", er, 0, 1e-12);
        const int m = 12; PhC *A = PH_NEW(p, PhC, m * m), *B = PH_NEW(p, PhC, m * m), *V = PH_NEW(p, PhC, m * m); for (int i = 0; i < m; i++) for (int j = 0; j <= i; j++) { A[i * m + j] = PH_C(ph_u(p) - 0.5, i == j ? 0 : ph_u(p) - 0.5); A[j * m + i] = ph_conj(A[i * m + j]); } memcpy(B, A, sizeof(PhC) * (size_t)(m * m)); ph_hermeig(p, m, B, w, V); er = 0; for (int i = 0; i < m; i++) for (int k = 0; k < m; k++) { PhC s = 0; for (int j = 0; j < m; j++) s += A[i * m + j] * V[j * m + k]; er = fmax(er, ph_cabs(s - w[k] * V[i * m + k])); } pt_eq("linear algebra: Hermitian eigenproblem", er, 0, 1e-12);
        for (int t = 0; t < 2; t++) { const int M = t ? 7 : 11, N = t ? 11 : 7, K = 7; PhC *S = PH_NEW(p, PhC, M * N), *U = PH_NEW(p, PhC, M * K), *W = PH_NEW(p, PhC, K * N); double s[7]; for (int i = 0; i < M * N; i++) S[i] = PH_C(ph_u(p) - 0.5, ph_u(p) - 0.5); ph_svd(p, M, N, S, U, s, W); er = 0; for (int i = 0; i < M; i++) for (int j = 0; j < N; j++) { PhC q = 0; for (int k = 0; k < K; k++) q += U[i * K + k] * s[k] * W[k * N + j]; er = fmax(er, ph_cabs(q - S[i * N + j])); } pt_eq(t ? "linear algebra: SVD of a wide matrix" : "linear algebra: SVD of a tall matrix", er, 0, 1e-12); }
    }
    if (pt_on("matching")) {      /* flores contra programacao dinamica sobre subconjuntos */
        const int N = 12; Bm m = bm_new(p, N); long long c[144]; int mate[12]; double bad = 0; long long *dp = PH_NEW(p, long long, 1 << N);
        for (int t = 0; t < 400; t++) { const int n = 2 + 2 * (int)(ph_u(p) * 6); for (int i = 0; i < n; i++) { c[i * n + i] = 0; for (int j = 0; j < i; j++) c[i * n + j] = c[j * n + i] = (long long)(ph_u(p) * (t & 1 ? 6 : 1000)); }
            for (int s = 1; s < 1 << n; s++) { dp[s] = 1ll << 50; if (ph_pop((uint64_t)s) & 1) continue; const int i = __builtin_ctz((unsigned)s); for (int j = i + 1; j < n; j++) if (s >> j & 1) { const long long q = dp[s ^ 1 << i ^ 1 << j] + c[i * n + j]; if (q < dp[s]) dp[s] = q; } }
            bm_perfect(&m, n, c, mate); long long w = 0; for (int i = 0; i < n; i++) { if (mate[i] < 0 || mate[mate[i]] != i || mate[i] == i) { bad++; break; } if (mate[i] > i) w += c[i * n + mate[i]]; } if (w != dp[(1 << n) - 1]) bad++; }
        pt_eq("matching: blossom equals exhaustive search, 400 random graphs", bad, 0, 0);
    }
    if (pt_on("stabilizer vs state vector") || pt_on("mps vs state vector")) {      /* circuitos sorteados contra o vetor de estado */
        const int n = 6; const size_t N = 1 << n; PhC *a = PH_NEW(p, PhC, N); double e1 = 0, e2 = 0, e3 = 0;
        for (int t = 0; t < 30; t++) {
            static const int cl[] = {PG_H, PG_S, PG_SDG, PG_X, PG_Y, PG_Z, PG_SX, PG_CX, PG_CY, PG_CZ, PG_SWAP}, un[] = {PG_H, PG_T, PG_RX, PG_RY, PG_RZ, PG_P, PG_CX, PG_CY, PG_RZZ, PG_CP, PG_SWAP}; PhGate g[40]; Mps m = mp_new(p, n, 64, 1e-15); PhTab tb = ps_new(p, n); ps_zero(&tb);
            for (int c = 0; c < 2; c++) { memset(a, 0, N * sizeof *a); a[0] = 1; for (int i = 0; i < 40; i++) { const int op = c ? un[(int)(ph_u(p) * 11)] : cl[(int)(ph_u(p) * 11)], q = (int)(ph_u(p) * n), r = (q + 1 + (int)(ph_u(p) * (n - 1))) % n; PhC mt[16]; g[i] = (PhGate){op, q, ph_gate_mat(op, 0, mt) == 4 ? r : -1, 6 * ph_u(p)}; ph_gate_sv(a, N, &g[i]); if (!c) ps_gate(&tb, op, q, g[i].b); }
                if (c) mp_run(&m, g, 40);
                for (int k = 0; k < 12; k++) { PhPauli P = {ph_rand(p) & (N - 1), ph_rand(p) & (N - 1), 1}; if (k < 6 && !c) P = (PhPauli){tb.x[n + k], tb.z[n + k], 1}; const double w = __real__ ph_pexp(P, N, a, a); if (!c) e1 = fmax(e1, fabs(w - ps_expect(&tb, &P.x, &P.z))); else { uint8_t o[6]; for (int i = 0; i < n; i++) o[i] = (uint8_t)((P.x >> i & 1) | (P.z >> i & 1) << 1); e2 = fmax(e2, fabs(w - __real__ mp_expect(&m, o))); char b[8]; const uint64_t x = ph_rand(p) & (N - 1); ph_bits(b, x, n); e3 = fmax(e3, ph_cabs(mp_amp(p, &m, b) - a[x])); } } }
            mp_free(&m);
        }
        pt_eq("stabilizer vs state vector: Pauli averages of random Clifford circuits", e1, 0, 1e-12); pt_eq("mps vs state vector: Pauli averages of random circuits", e2, 0, 1e-11); pt_eq("mps vs state vector: amplitudes of random circuits", e3, 0, 1e-11);
    }
    if (pt_on("surface code")) {      /* todo erro de peso ate (d-1)/2 e corrigido */
        for (int d = 3; d <= 5; d++) { const PhSurf s = sf_new(p, d); PhDec dc = sf_dec(p, s.nc + 1); uint8_t *e = PH_NEW(p, uint8_t, d * d), *sy = PH_NEW(p, uint8_t, s.nc + 1); const int n = d * d; double bad = 0, line; for (int i = 0; i < n; i++) { e[i] = 1; bad += sf_one(&s, &dc, e, sy); if (d == 5) for (int j = 0; j < i; j++) { e[j] = 1; bad += sf_one(&s, &dc, e, sy); e[j] = 0; } e[i] = 0; }
            char nm[80]; snprintf(nm, sizeof nm, "surface code: d = %d corrects every error of weight up to %d", d, (d - 1) / 2); pt_eq(nm, bad, 0, 0); for (int c = 0; c < d; c++) e[c] = 1; line = sf_one(&s, &dc, e, sy); snprintf(nm, sizeof nm, "surface code: d = %d horizontal chain is a logical error", d); pt_eq(nm, line, 1, 0); }
        /* codigo d = 3, taxa exata por enumeracao dos 2^9 erros contra o sorteio */
        const PhSurf s = sf_new(p, 3); PhDec dc = sf_dec(p, 5); double ex = 0; for (int b = 0; b < 512; b++) { uint8_t e[9], sy[8]; for (int i = 0; i < 9; i++) e[i] = b >> i & 1; if (sf_one(&s, &dc, e, sy)) ex += pow(0.08, ph_pop((uint64_t)b)) * pow(0.92, 9 - ph_pop((uint64_t)b)); } double se; long k; const double r = sf_rate(p, 3, 0.08, 0, 1, 200000, &se, &k); pt_eq("surface code: sampled rate matches exact enumeration, d = 3", r, ex, 5 * se);
        const double lo3 = sf_rate(p, 3, 0.05, 0, 1, 20000, &se, &k), lo7 = sf_rate(p, 7, 0.05, 0, 1, 20000, &se, &k), hi3 = sf_rate(p, 3, 0.15, 0, 1, 20000, &se, &k), hi7 = sf_rate(p, 7, 0.15, 0, 1, 20000, &se, &k); pt_eq("surface code: distance helps at 5% and hurts at 15%", (lo7 < 0.6 * lo3) + (hi7 > hi3), 2, 0);
        const double m3 = sf_rate(p, 3, 0.01, 0.01, 3, 20000, &se, &k), m5 = sf_rate(p, 5, 0.01, 0.01, 5, 20000, &se, &k), h3 = sf_rate(p, 3, 0.05, 0.05, 3, 10000, &se, &k), h5 = sf_rate(p, 5, 0.05, 0.05, 5, 10000, &se, &k); pt_eq("surface code: noisy readout, helps at 1% and hurts at 5%", (m5 < 0.7 * m3) + (h5 > h3), 2, 0);
    }
    if (pt_on("fixed-point")) { double worst = 0; for (int i = 1; i < 30; i++) for (int L = 3; L < 30; L += 4) { const double lam = i / 30.0, d = 0.3; double al[20]; const double g = cosh(acosh(1 / d) / L), x = g * sqrt(1 - lam), T = x <= 1 ? cos(L * acos(x)) : cosh(L * acosh(x)); worst = fmax(worst, fabs(pq_fixed(lam, d, L, al) - (1 - d * d * T * T))); } pt_eq("fixed-point amplification follows the Chebyshev formula", worst, 0, 1e-12); }
    if (pt_on("wigner orthogonality")) { double er = 0; const int j1 = 5, j2 = 4; for (int J = 1; J <= 9; J += 2) for (int K = 1; K <= 9; K += 2) { double s = 0; for (int m = -j1; m <= j1; m += 2) s += am_cg(p, j1, m, j2, 1 - m, J, 1).v * am_cg(p, j1, m, j2, 1 - m, K, 1).v; er = fmax(er, fabs(s - (J == K))); } pt_eq("wigner orthogonality of Clebsch-Gordan coefficients, 5/2 x 2", er, 0, 1e-13);
        er = 0; for (int f = 0; f <= 8; f += 2) for (int g = 0; g <= 8; g += 2) { double s = 0; for (int x = 0; x <= 8; x += 2) s += (x + 1) * am_6j(p, 4, 4, x, 4, 4, f).v * am_6j(p, 4, 4, x, 4, 4, g).v; er = fmax(er, fabs(s * (f + 1) - (f == g))); } pt_eq("wigner orthogonality of 6j symbols, j = 2", er, 0, 1e-13); }
    if (pt_on("quench")) {      /* evolucao de Chebyshev contra a diagonalizacao */
        PhEdge e[5]; for (int i = 0; i < 5; i++) e[i] = (PhEdge){i, i + 1, 1}; PhSpinCtx c = sp_ctx(p, 6, e, 5, (PhSpin){0.3, 0.7, -0.5, 0.9, 0.2}); const int N = 64; double *H = PH_NEW(p, double, N * N), *w = PH_NEW(p, double, N), *x = PH_NEW(p, double, N), *re = PH_NEW(p, double, N), *im = PH_NEW(p, double, N), er = 0; for (int i = 0; i < N; i++) { x[i] = 1; sp_apply(&c, x, H + i * N); x[i] = 0; } ph_symeig(p, N, H, w); re[5] = 1; sp_evolve(p, &c, sp_bound(&c), 3.7, re, im); for (int i = 0; i < N; i++) { double a = 0, b = 0; for (int k = 0; k < N; k++) { const double q = H[i * N + k] * H[5 * N + k]; a += q * cos(w[k] * 3.7); b -= q * sin(w[k] * 3.7); } er = fmax(er, hypot(a - re[i], b - im[i])); } pt_eq("quench: Chebyshev evolution equals full diagonalization", er, 0, 1e-11);
    }
}
static int ph_selftest(const char *filter) {
    g_pt_f = filter; g_pt_n = g_pt_bad = 0; const double t0 = ph_clock();
    Ph *p = (Ph *)calloc(1, sizeof *p); p->out = g_pt_out; p->cap = sizeof g_pt_out; p->t0 = ph_clock(); p->tmax = 600; p->rng = 12345; if (!setjmp(p->jb)) pt_core(p); else { printf("FAIL internal: %s\n", p->err); g_pt_n++; g_pt_bad++; } ph_release(p, NULL); free(p);
    /* variacionais */
    PT("vqe: hydrogen molecule at 0.75 A", "vqe", "{\"hamiltonian\":{\"II\":0.2252,\"ZI\":0.3435,\"IZ\":-0.4347,\"ZZ\":0.5716,\"XX\":0.0910,\"YY\":0.0910}}", "\nenergy:", 0, 0.2252 - 0.5716 - sqrt(pow(0.3435 + 0.4347, 2) + pow(0.182, 2)), 1e-8);
    PT("vqe: 4-site Ising chain, free fermions", "vqe", "{\"hamiltonian\":{\"ZZII\":-1,\"IZZI\":-1,\"IIZZ\":-1,\"XIII\":-1,\"IXII\":-1,\"IIXI\":-1,\"IIIX\":-1},\"ansatz\":\"ry\",\"layers\":4}", "\nenergy:", 0, 1 - 1 / sin(PH_PI / 18), 1e-6);
    PT("vqe: hva ansatz on the same chain", "vqe", "{\"hamiltonian\":{\"ZZII\":-1,\"IZZI\":-1,\"IIZZ\":-1,\"XIII\":-1,\"IXII\":-1,\"IIXI\":-1,\"IIIX\":-1},\"ansatz\":\"hva\",\"layers\":2}", "\nenergy:", 0, 1 - 1 / sin(PH_PI / 18), 1e-6);
    PT("qaoa: ring of 8, p = 1, ratio 3/4", "qaoa", "{\"edges\":[[0,1],[1,2],[2,3],[3,4],[4,5],[5,6],[6,7],[7,0]],\"layers\":1}", "approximation ratio:", 0, 0.75, 1e-7);
    PT("qaoa: ring of 8, p = 2, ratio 5/6", "qaoa", "{\"edges\":[[0,1],[1,2],[2,3],[3,4],[4,5],[5,6],[6,7],[7,0]],\"layers\":2}", "approximation ratio:", 0, 5.0 / 6, 1e-6);
    PT("qaoa: QUBO optimum", "qaoa", "{\"qubo\":[[0,0,-1],[1,1,-1],[2,2,-1],[0,1,2],[1,2,2]],\"layers\":3}", "assignments):", 0, -2, 1e-12);
    PT("amplitude amplification: N = 4 finds the item in one step", "amplitude_amplification", "{\"items\":4,\"marked\":1}", "best number of iterations:", 1, 1, 1e-12);
    PT("amplitude amplification: N = 1024", "amplitude_amplification", "{\"items\":1024}", "best number of iterations:", 1, pow(sin(51 * asin(1 / 32.0)), 2), 1e-9);
    PT("amplitude estimation: p = 1/2 is exact", "amplitude_estimation", "{\"success\":0.5,\"bits\":4}", "with probability", 0, 1, 1e-6);
    PT("hhl: eigenvalues 1 and 2, exact clock", "hhl", "{\"matrix\":[[1.5,0.5],[0.5,1.5]],\"b\":[1,0],\"clock_qubits\":4}", "clock back at 0:", 0, 1, 1e-9);
    PT("hhl: success probability", "hhl", "{\"matrix\":[[1.5,0.5],[0.5,1.5]],\"b\":[1,0],\"clock_qubits\":4}", "(ancilla = 1):", 0, 0.625, 1e-9);
    PT("hhl: indefinite 3 x 3 converges", "hhl", "{\"matrix\":[[1,0.3,0],[0.3,-0.8,0.2],[0,0.2,1.4]],\"b\":[1,2,3],\"clock_qubits\":12}", "clock back at 0:", 0, 1, 1e-3);
    PT("hhl: not Hermitian, exact solution", "hhl", "{\"matrix\":[[1,2],[0,1]],\"b\":[3,1],\"clock_qubits\":10}", "A x = b:", 0, 1, 1e-9);
    PT("quantum walk: Hadamard walk spreads ballistically", "quantum_walk", "{\"steps\":2000}", "steps^2:", 0, 1 - sqrt(0.5), 1e-3);
    PT("quantum walk: two nodes, sin^2 t", "quantum_walk", "{\"graph\":\"path\",\"nodes\":2,\"time\":0.7}", "  1:", 0, pow(sin(0.7), 2), 1e-8);
    PT("quantum walk: long path, Bessel J0(2t)^2", "quantum_walk", "{\"graph\":\"path\",\"nodes\":101,\"start\":50,\"time\":5}", "  50:", 0, pow(j0(10), 2), 1e-8);
    PT("quantum walk: hypercube, cos^(2n) t", "quantum_walk", "{\"graph\":\"hypercube\",\"dimension\":5,\"time\":0.4}", "  0:", 0, pow(cos(0.4), 10), 1e-8);
    PT("quantum walk: search on the complete graph", "quantum_walk", "{\"kind\":\"search\",\"graph\":\"complete\",\"nodes\":64,\"marked\":5,\"gamma\":0.015625}", "best success probability:", 0, 1, 1e-4);
    /* correcao de erros */
    { Buf b = {0}; buf_str(&b, "{\"circuit\":[\"H 0\""); for (int i = 1; i < 300; i++) { char t[40]; snprintf(t, sizeof t, ",\"CX %d %d\"", i - 1, i); buf_str(&b, t); } buf_str(&b, "],\"observables\":[\"Z0 Z299\",\"Z0\"]}"); PT("stabilizer: 300-qubit GHZ, <Z Z> = 1", "stabilizer_circuit", b.p, "<Z0 Z299> =", 0, 1, 0); PT("stabilizer: GHZ has 1 bit of entanglement", "stabilizer_circuit", b.p, "half of the qubits:", 0, 1, 0); free(b.p); }
    PT("stabilizer code: five qubits, distance 3", "stabilizer_code", "{\"code\":\"five_qubit\"}", "stabilizer code [[", 2, 3, 0);
    PT("stabilizer code: Steane, distance 3", "stabilizer_code", "{\"code\":\"steane\"}", "stabilizer code [[", 2, 3, 0);
    PT("stabilizer code: Shor, distance 3", "stabilizer_code", "{\"code\":\"shor\"}", "stabilizer code [[", 2, 3, 0);
    PT("stabilizer code: toric 3 x 3 has 2 logical qubits", "stabilizer_code", "{\"code\":\"toric\",\"size\":3}", "stabilizer code [[", 1, 2, 0);
    PT("stabilizer code: toric 3 x 3, distance 3", "stabilizer_code", "{\"code\":\"toric\",\"size\":3}", "stabilizer code [[", 2, 3, 0);
    PT("stabilizer code: rotated surface d = 5", "stabilizer_code", "{\"code\":\"surface\",\"distance\":5}", "stabilizer code [[", 2, 5, 0);
    PT("stabilizer code: five qubits, rate 10 p^2 at small p", "stabilizer_code", "{\"code\":\"five_qubit\",\"p\":1e-5}", "logical error rate", 0, 1e-9, 1e-13);
    PT("stabilizer code: repetition, 3p^2 - 2p^3", "stabilizer_code", "{\"code\":\"repetition3\",\"p\":0.1,\"noise\":\"bit_flip\"}", "logical error rate", 0, 0.028, 1e-10);
    { Buf b = {0}; buf_str(&b, "{\"max_bond\":8,\"circuit\":[\"H 0\""); for (int i = 1; i < 80; i++) { char t[40]; snprintf(t, sizeof t, ",\"CX %d %d\"", i - 1, i); buf_str(&b, t); } buf_str(&b, "],\"observables\":[\"X"); for (int i = 1; i < 80; i++) buf_str(&b, "X"); buf_str(&b, "\"]}"); PT("mps: 80-qubit GHZ, <X...X> = 1", "mps_circuit", b.p, "X> =", 0, 1, 1e-10); PT("mps: GHZ bond dimension 2", "mps_circuit", b.p, "largest bond dimension:", 0, 2, 0); free(b.p); }
    /* sistemas abertos */
    PR("lindblad: decay exp(-t/T1)", "lindblad", "{\"T1\":2,\"time\":3,\"samples\":1}", "3", 2, exp(-1.5), 1e-8);
    PR("lindblad: coherence exp(-t/T2)", "lindblad", "{\"T1\":2,\"T2\":1.5,\"initial\":\"plus\",\"time\":3,\"samples\":1}", "3", 4, exp(-2), 1e-8);
    PT("lindblad: thermal steady state n/(2n+1)", "lindblad", "{\"T1\":1,\"nth\":0.5}", "<excited> =", 0, 0.25, 1e-10);
    PT("lindblad: driven atom, optical Bloch steady state", "lindblad", "{\"omega\":1.3,\"detuning\":0.4,\"gamma\":0.7}", "<excited> =", 0, 1.69 / 4 / (0.16 + 0.49 / 4 + 1.69 / 2), 1e-7);
    PT("lindblad: driven cavity, |e|^2/(D^2 + k^2/4)", "lindblad", "{\"system\":\"cavity\",\"kappa\":1,\"drive\":0.4,\"detuning\":0.3,\"levels\":14}", "<photons> =", 0, 0.16 / 0.34, 1e-7);
    PR("lindblad: Jaynes-Cummings vacuum Rabi, cos^2(g t)", "lindblad", "{\"system\":\"jaynes_cummings\",\"g\":0.5,\"initial\":1,\"time\":2,\"samples\":1,\"levels\":3}", "2", 8, pow(cos(1), 2), 1e-8);
    /* momento angular */
    PT("clebsch-gordan: singlet 1/sqrt(2)", "clebsch_gordan", "{\"j1\":0.5,\"m1\":0.5,\"j2\":0.5,\"m2\":-0.5,\"J\":0}", "| J M> =", 0, sqrt(0.5), 1e-14);
    PT("clebsch-gordan: <1 0 1 0|2 0> = sqrt(2/3)", "clebsch_gordan", "{\"j1\":1,\"m1\":0,\"j2\":1,\"m2\":0,\"J\":2}", "| J M> =", 0, sqrt(2.0 / 3), 1e-14);
    PT("wigner: 3j(2 2 2; 0 0 0) = -sqrt(2/35)", "wigner", "{\"kind\":\"3j\",\"j\":[2,2,2,0,0,0]}", "3j =", 0, -sqrt(2.0 / 35), 1e-14);
    PT("wigner: 3j(10 10 10; 0 0 0)", "wigner", "{\"kind\":\"3j\",\"j\":[2,6,4,0,0,0]}", "3j =", 0, sqrt(5.0 / 143), 1e-14);
    PT("wigner: 6j{1 1 1; 1 1 1} = 1/6", "wigner", "{\"kind\":\"6j\",\"j\":[1,1,1,1,1,1]}", "6j =", 0, 1.0 / 6, 1e-14);
    PT("wigner: 6j{2 2 2; 2 2 2} = -3/70", "wigner", "{\"kind\":\"6j\",\"j\":[2,2,2,2,2,2]}", "6j =", 0, -3.0 / 70, 1e-14);
    PT("wigner: 9j with a zero reduces to 6j", "wigner", "{\"j\":[1,1,1,1,1,1,1,1,0]}", "9j =", 0, 1.0 / 18, 1e-13);
    PT("angular momentum: d^1_00 = cos(beta)", "angular_momentum", "{\"kind\":\"rotation\",\"j\":1,\"beta\":0.7}", "-j\n", 4, cos(0.7), 1e-9);
    PT("angular momentum: d^1/2_{1/2,-1/2} = -sin(beta/2)", "angular_momentum", "{\"kind\":\"rotation\",\"j\":0.5,\"beta\":0.7}", "-j\n", 1, -sin(0.35), 1e-9);
    PT("angular momentum: Y_2^0(pi/2)", "angular_momentum", "{\"l\":2,\"m\":0,\"theta\":\"pi/2\"}", "phi) =", 0, -sqrt(5 / PH_PI) / 4, 1e-13);
    PT("angular momentum: Y_1^1", "angular_momentum", "{\"l\":1,\"m\":1,\"theta\":0.6}", "phi) =", 0, -sqrt(3 / (8 * PH_PI)) * sin(0.6), 1e-13);
    if (pt_on("hydrogen: 2p fine splitting")) pt_eq("hydrogen: 2p fine splitting, alpha^4 m c^2/32 (1 + 5 alpha^2/8)", pt_num("hydrogen", "{\"n\":2}", "2p3/2 |", 1) - pt_num("hydrogen", "{\"n\":2}", "2p1/2 |", 1), pow(7.2973525643e-3, 4) * 510998.95 / 32 * 0.99945568 * (1 + 0.625 * pow(7.2973525643e-3, 2)), 1e-10);      /* massa reduzida; expansao de Dirac ate alpha^6 */
    PT("hydrogen: Lande g of 2p3/2 is 4/3", "hydrogen", "{\"n\":2}", "2p3/2 |", 2, 4.0 / 3, 1e-5);
    /* metodos aproximados */
    PR("perturbation: x^4, E1 = 3/4", "perturbation", "{\"preset\":\"anharmonic\",\"lambda\":0.01}", "0", 2, 0.75, 1e-9);
    PR("perturbation: x^4, E2 = -21/8", "perturbation", "{\"preset\":\"anharmonic\",\"lambda\":0.01}", "0", 3, -21.0 / 8, 1e-8);
    PR("perturbation: x^4, E3 = 333/16", "perturbation", "{\"preset\":\"anharmonic\",\"lambda\":0.01}", "0", 4, 333.0 / 16, 1e-7);
    PR("perturbation: x^4, exact at lambda = 1/2", "perturbation", "{\"preset\":\"anharmonic\",\"lambda\":0.5}", "0", 7, 0.69617582, 1e-7);
    PR("perturbation: degenerate pair splits by |v|", "perturbation", "{\"h0\":[1,1,3],\"v\":[[0,1,0],[1,0,0],[0,0,0]],\"lambda\":0.1}", "0", 5, 0.9, 1e-12);
    PR("perturbation: degenerate at 2nd order", "perturbation", "{\"h0\":[0,0,1],\"v\":[[0,0,1],[0,0,1],[1,1,0]],\"lambda\":0.01}", "0", 3, -2, 1e-12);
    PT("transition: resonant Rabi, sin^2(V t)", "transition", "{\"coupling\":0.3,\"time\":2}", "(Rabi): P =", 0, pow(sin(0.6), 2), 1e-9);
    PR("schrodinger: harmonic oscillator, level 3", "schrodinger", "{\"potential\":\"x^2/2\"}", "3", 1, 3.5, 1e-7);
    PR("schrodinger: harmonic oscillator spread, level 3", "schrodinger", "{\"potential\":\"x^2/2\"}", "3", 4, sqrt(3.5), 1e-4);
    PR("schrodinger: infinite well, level 2", "schrodinger", "{\"potential\":\"0\",\"range\":[0,1]}", "2", 1, 4.5 * PH_PI * PH_PI, 1e-6);
    PR("schrodinger: hydrogen 1s", "schrodinger", "{\"potential\":\"-1/r\",\"radial\":true}", "0", 1, -0.5, 1e-6);
    PR("schrodinger: hydrogen 1s, <r> = 3/2", "schrodinger", "{\"potential\":\"-1/r\",\"radial\":true}", "0", 3, 1.5, 1e-3);
    PR("schrodinger: hydrogen 3d", "schrodinger", "{\"potential\":\"-1/r\",\"l\":2,\"range\":[0,100]}", "0", 1, -1.0 / 18, 1e-7);
    { const double k = 5.123167219534328, q = k * 1.0, T = 1 / (1 + pow(sinh(q * 0.5), 2)); PR("tunneling: square barrier at E = V/2", "tunneling", "{\"layers\":[[0.5,2]],\"energy\":1}", "1", 1, T, 1e-9); (void)k; }
    PR("tunneling: double barrier conserves probability", "tunneling", "{\"layers\":[[0.3,2],[0.7,0],[0.3,2]],\"energy\":0.6}", "0.6", 2, 1 - pt_row("tunneling", "{\"layers\":[[0.3,2],[0.7,0],[0.3,2]],\"energy\":0.6}", "0.6", 1), 1e-9);
    /* muitos corpos */
    PT("spin model: critical Ising, 12 sites, 1 - 1/sin(pi/(4N+2))", "spin_model", "{\"model\":\"ising\",\"sites\":12}", "ground energy:", 0, 1 - 1 / sin(PH_PI / 50), 1e-8);
    PT("spin model: periodic Ising against free fermions", "spin_model", "{\"model\":\"ising\",\"sites\":10,\"h\":0.7,\"periodic\":true}", "(difference", 0, 0, 1e-8);
    PT("spin model: Heisenberg dimer, -3/4", "spin_model", "{\"model\":\"heisenberg\",\"sites\":2}", "ground energy:", 0, -0.75, 1e-10);
    PT("spin model: Heisenberg ring of 4, -2J", "spin_model", "{\"model\":\"heisenberg\",\"sites\":4,\"periodic\":true}", "ground energy:", 0, -2, 1e-9);
    PT("spin model: Heisenberg open chain of 4", "spin_model", "{\"model\":\"heisenberg\",\"sites\":4}", "ground energy:", 0, -(3 + 2 * sqrt(3)) / 4, 1e-9);
    PT("spin model: dimer entanglement is 1 bit", "spin_model", "{\"model\":\"heisenberg\",\"sites\":2}", "sites 0..0:", 0, 1, 1e-8);
    PR("spin model: free spins, energy -h tanh(h/T)", "spin_model", "{\"J\":0,\"h\":1.2,\"sites\":6,\"temperatures\":[0.9]}", "  0.9", 1, -1.2 * tanh(1.2 / 0.9), 1e-7);
    PT("dmrg: critical Ising, 40 sites", "spin_model", "{\"model\":\"ising\",\"sites\":40,\"method\":\"dmrg\",\"max_bond\":32}", "ground energy:", 0, 1 - 1 / sin(PH_PI / 162), 1e-6);
    PT("dmrg: XX chain of 24, free fermions", "spin_model", "{\"model\":\"xx\",\"sites\":24}", "ground energy:", 0, 0.5 - 0.5 / sin(PH_PI / 50), 2e-6);
    PT("dmrg: Heisenberg 14 sites against exact", "spin_model", "{\"model\":\"heisenberg\",\"sites\":14,\"method\":\"dmrg\",\"max_bond\":64}", "ground energy:", 0, pt_on("dmrg: Heisenberg 14 sites against exact") ? pt_num("spin_model", "{\"model\":\"heisenberg\",\"sites\":14,\"method\":\"exact\",\"levels\":1}", "ground energy:", 0) : 0, 1e-7);
    PT("dmrg: correlation against exact", "spin_model", "{\"model\":\"ising\",\"h\":1.3,\"sites\":12,\"method\":\"dmrg\"}", "Z_i>: 4:", 0, pt_on("dmrg: correlation against exact") ? pt_num("spin_model", "{\"model\":\"ising\",\"h\":1.3,\"sites\":12}", "Z_i>: 4:", 0) : 0, 1e-6);
    PR("quench: free precession, cos(2 h t)", "quench", "{\"J\":0,\"h\":1,\"sites\":4,\"time\":0.8,\"samples\":1}", "0.8", 1, cos(1.6), 1e-8);
    PR("quench: two-spin exchange, |d> returns as cos^2(J t/2)", "quench", "{\"model\":\"heisenberg\",\"state\":\"01\",\"sites\":2,\"time\":1.1,\"samples\":1}", "1.1", 4, pow(cos(0.55), 2), 1e-8);
    PT("hubbard: two sites, (U - sqrt(U^2 + 16 t^2))/2", "hubbard", "{\"sites\":2,\"U\":4}", "ground energy:", 0, 2 - 2 * sqrt(2), 1e-9);
    PT("hubbard: U = 0 is a Fermi sea", "hubbard", "{\"sites\":6,\"U\":0}", "ground energy:", 0, -4 * (cos(PH_PI / 7) + cos(2 * PH_PI / 7) + cos(3 * PH_PI / 7)), 1e-8);
    PT("hubbard: U = 0 ring of 6 (sign across the boundary)", "hubbard", "{\"sites\":6,\"U\":0,\"periodic\":true}", "ground energy:", 0, -8, 1e-8);
    PT("classical Ising: Onsager energy at Tc is -sqrt(2)", "ising_classical", "{}", "energy per site:", 0, -sqrt(2), 1e-6);
    PT("classical Ising: Monte Carlo against Onsager at T = 3", "ising_classical", "{\"T\":3,\"size\":48,\"sweeps\":4000}", "sweeps):\nenergy per site:", 0, pt_on("classical Ising: Monte Carlo against Onsager at T = 3") ? pt_num("ising_classical", "{\"T\":3}", "energy per site:", 0) : 0, 5e-3);
    PT("classical Ising: 1D energy -tanh(1/T)", "ising_classical", "{\"dimension\":1,\"T\":0.8}", "\nenergy per site:", 0, -tanh(1.25), 1e-10);
    /* mecanica */
    PR("ode: x'' = -4x", "ode", "{\"equations\":{\"x\":\"v\",\"v\":\"-w^2*x\"},\"initial\":{\"x\":1,\"v\":0},\"parameters\":{\"w\":2},\"time\":[0,3],\"samples\":1}", "3", 1, cos(6), 1e-8);
    PT("pendulum: 90 degrees", "pendulum", "{\"length\":1,\"g\":1,\"angle\":\"pi/2\"}", "integral):", 0, 7.4162987092054876737, 1e-10);
    PT("oscillator: damped, x(2)", "oscillator", "{\"mass\":1,\"k\":4,\"damping\":0.6,\"time\":2}", "x(2) =", 0, exp(-0.6) * (cos(2 * sqrt(3.91)) + 0.3 / sqrt(3.91) * sin(2 * sqrt(3.91))), 1e-10);
    PT("projectile: v^2/g at 45 degrees", "projectile", "{\"speed\":20,\"g\":10}", "range", 0, 40, 1e-8);
    PT("projectile: drag, vertical shot height", "projectile", "{\"speed\":30,\"angle_deg\":90,\"g\":10,\"drag_k\":0.01}", "highest point about", 0, log(1 + 0.01 * 900 / 10) / 0.02, 1e-3);
    PT("orbit: year of the Earth, days", "orbit", "{\"central_mass\":1.98841e30,\"a\":1.495978707e11,\"eccentricity\":0.0167}", "period:", 1, 365.2568, 0.01);
    PT("orbit: elements from a circular state", "orbit", "{\"mu\":1,\"position\":[1,0,0],\"velocity\":[0,1.2,0]}", "eccentricity:", 0, 0.44, 1e-9);
    PT("orbit: Kepler equation", "orbit", "{\"mu\":1,\"a\":1,\"eccentricity\":0.5,\"time\":1}", "eccentric anomaly", 0, 1.4987011335178482, 1e-10);
    PT("nbody: circular pair returns after a period", "nbody", "{\"G\":1,\"bodies\":[{\"mass\":1,\"position\":[1,0,0],\"velocity\":[0,0.5,0]},{\"mass\":1,\"position\":[-1,0,0],\"velocity\":[0,-0.5,0]}],\"time\":\"4*pi\",\"steps\":4000,\"samples\":1}", "t = 12.566371\n  body 0: position (", 0, 1, 1e-7);
    PT("rigid body: rod of two masses", "rigid_body", "{\"points\":[[1,1,0,0],[1,-1,0,0]]}", "principal moments:", 2, 2, 1e-12);
    PT("collision: equal masses exchange speeds", "collision", "{\"m1\":2,\"m2\":2,\"v1\":3,\"v2\":-1}", "v2 after: (", 0, 3, 1e-12);
    /* eletromagnetismo */
    PT("em field: loop, center, mu0 I/(2R)", "em_field", "{\"points\":[[0,0,0]],\"loops\":[{\"current\":3,\"radius\":0.2}]}", "(0, 0, 0) | (", 2, SI_MU0 * 3 / 0.4, 1e-13);
    PT("em field: long wire, mu0 I/(2 pi r)", "em_field", "{\"points\":[[0.1,0,0]],\"wires\":[{\"current\":5,\"path\":[[0,0,-1000],[0,0,1000]]}]}", "(0.1, 0, 0) | (", 1, SI_MU0 * 5 / (2 * PH_PI * 0.1), 1e-12);
    PT("em field: point charge", "em_field", "{\"points\":[[2,0,0]],\"charges\":[[1e-9,0,0,0]]}", "(2, 0, 0) | (", 4, 1e-9 / (8 * PH_PI * SI_EPS0), 1e-7);
    PT("charged particle: electron comes back after a turn", "charged_particle", "{\"velocity\":[1e7,0,0],\"B\":[0,0,0.01],\"samples\":1}", "e-09 | (", 0, 0, 1e-9);
    PT("charged particle: E x B drift", "charged_particle", "{\"charge\":1,\"mass\":1,\"velocity\":[0,-2,0],\"E\":[4,0,0],\"B\":[0,0,2],\"time\":10,\"samples\":1}", "\n10 | (", 1, -20, 1e-6);
    PR("thin film: glass, 4%", "thin_film", "{\"n_out\":1.5}", "550", 1, 0.04, 1e-10);
    PR("thin film: quarter-wave coating", "thin_film", "{\"layers\":[[1.38,\"550/(4*1.38)\"]],\"n_out\":1.52}", "550", 1, pow((1.52 - 1.38 * 1.38) / (1.52 + 1.38 * 1.38), 2), 1e-10);
    PR("thin film: no p reflection at Brewster", "thin_film", "{\"n_out\":1.5,\"angle_deg\":56.30993247402021}", "550", 3, 0, 1e-12);
    PR("thin film: frustrated total reflection conserves energy", "thin_film", "{\"n_in\":1.5,\"layers\":[[1,200]],\"n_out\":1.5,\"angle_deg\":60}", "550", 5, 0, 1e-9);
    PT("rlc: resonance", "circuit_rlc", "{\"R\":10,\"L\":1e-3,\"C\":1e-6}", "resonance:", 0, 1 / (2 * PH_PI * sqrt(1e-9)), 1e-6);
    PT("electrostatics: square with one side at 1 V, center 1/4", "electrostatics_2d", "{\"nx\":65,\"spacing\":\"1/64\",\"boundary\":{\"top\":1},\"points\":[[0.5,0.5]]}", "(0.5, 0.5) |", 0, 0.25, 1e-9);
    /* termodinamica */
    PT("gas: a mole at 0 C and 1 atm", "gas", "{\"P\":101325,\"T\":273.15}", "V =", 0, 0.02241396954, 1e-10);
    PT("gas: van der Waals inverts", "gas", "{\"T\":300,\"P\":\"8.31446261815324*300/(1e-3-4.27e-5)-0.364/1e-6\",\"a\":0.364,\"b\":4.27e-5}", "V =", 0, 1e-3, 1e-13);
    PT("gas: critical isotherm", "gas", "{\"T\":\"8*0.364/(27*8.31446261815324*4.27e-5)\",\"V\":\"3*4.27e-5\",\"a\":0.364,\"b\":4.27e-5}", "Z =", 0, 0.375, 1e-7);
    PT("gas: adiabatic T V^(gamma-1)", "gas", "{\"process\":\"adiabatic\",\"T\":300,\"V\":1,\"V2\":8,\"gamma\":\"5/3\"}", "end: P", 2 + 1, 75, 1e-8);
    PT("heat engine: Carnot", "heat_engine", "{\"type\":\"carnot\",\"T_hot\":500,\"T_cold\":300}", "efficiency:", 0, 0.4, 1e-12);
    PT("heat equation: sine mode decays as exp(-pi^2 D t)", "heat_equation", "{\"length\":1,\"diffusivity\":0.1,\"time\":1,\"initial\":\"sin(pi*x)\",\"samples\":1}", "\n1 |", 4, exp(-PH_PI * PH_PI * 0.1), 1e-5);
    PT("heat equation: steady line", "heat_equation", "{\"length\":1,\"diffusivity\":1,\"time\":5,\"left\":0,\"right\":8,\"samples\":1}", "\n5 |", 3, 3, 1e-9);
    PT("blackbody: visible fraction of the Sun", "blackbody", "{\"T\":5772,\"band\":[1e-9,1]}", "and 1 m:", 0, 1, 1e-6);
    PT("statistics: two levels", "statistics", "{\"energies\":[0,1],\"T\":1}", "mean energy:", 0, 1 / (1 + exp(1)), 1e-11);
    PT("statistics: Debye limit is 3R", "statistics", "{\"kind\":\"debye\",\"theta\":1,\"T\":1000}", "heat capacity:", 0, 3 * SI_R, 1e-5);
    PT("statistics: Debye T^3", "statistics", "{\"kind\":\"debye\",\"theta\":1000,\"T\":5}", "heat capacity:", 0, 2.4 * pow(PH_PI, 4) * SI_R * 1.25e-7 / 1, 1e-8);
    PT("statistics: cold Fermi gas, 3/5 E_F", "statistics", "{\"kind\":\"fermi_gas\",\"density\":8.49e28,\"T\":300}", "per particle:", 0, 0.6 * SI_HBAR * SI_HBAR / (2 * SI_ME) * pow(3 * PH_PI * PH_PI * 8.49e28, 2.0 / 3) / SI_E, 1e-3);
    /* relatividade */
    PT("lorentz: gamma at 0.6 c", "lorentz", "{\"beta\":0.6}", "gamma:", 0, 1.25, 1e-12);
    PT("lorentz: velocity addition", "lorentz", "{\"beta\":-0.5,\"velocity\":[0.5,0,0]}", "moving frame: (", 0, 0.8, 1e-11);
    PT("kinematics: pion decay momentum", "particle_kinematics", "{\"M\":139.57039,\"m1\":105.6583755}", "momentum of each:", 0, (139.57039 * 139.57039 - 105.6583755 * 105.6583755) / (2 * 139.57039), 1e-9);
    PT("kinematics: antiproton threshold", "particle_kinematics", "{\"beam_energy\":7,\"m1\":1}", "sqrt(s):", 0, 4, 1e-11);
    { const double w = PH_G0 * 4.3 * 9.4607304725808e15 / (2 * SI_C * SI_C); PT("rocket: 1 g to 4.3 light years, rapidity at the middle", "relativistic_rocket", "{\"distance_ly\":4.3}", "time on board:", 0, 2 * SI_C / PH_G0 * log(1 + w + sqrt(w * (w + 2))), 1); }
    PT("schwarzschild: horizon of the Sun", "schwarzschild", "{\"mass_sun\":1}", "horizon radius:", 0, 2953.25, 0.05);
    PT("schwarzschild: Mercury, 43 arcseconds per century", "schwarzschild", "{\"mass_sun\":1,\"a\":5.7909e10,\"eccentricity\":0.20563}", "(weak field),", 0, 42.98, 0.01);
    PT("schwarzschild: light at the solar limb, 1.75 arcseconds", "schwarzschild", "{\"mass_sun\":1,\"impact\":6.957e8}", "deflection", 1, 1.7512, 1e-3);
    printf("%d checks, %d failed (%.1f s)\n", g_pt_n, g_pt_bad, ph_clock() - t0); return g_pt_bad != 0;
}
