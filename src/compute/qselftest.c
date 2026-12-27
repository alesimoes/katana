/* ---------- compute/qselftest.c: autotestes das ferramentas Quantum, QuantumPhysics e PostQuantum ----------
 * Cada conferencia compara o que o codigo calcula com um resultado analitico conhecido (ou, na criptografia, com respostas
 * conhecidas: resumos publicados dos hashes e resumos de regressao tirados da versao que passou nos vetores oficiais do NIST).
 * Leves: rodam em poucos segundos, sem modelo. Chamados por op=selftest de cada ferramenta e por tools/tooltest/quantum.sh. */

/* resumos de regressao (SHA3-256 das saidas com semente fixa), tirados da versao conferida com os vetores oficiais */
#define QT_DG_KEM512 "18f9b9202aa8793837369f5bad6795a1066356039f0eacb47c0df8bb451b7aab"
#define QT_DG_KEM768 "04182bace5128633e0238b75c770fff441992a875058fec5b1c75a2bc9d0ca00"
#define QT_DG_KEM1024 "c65104220bac53e5f1e819d29048ce747e19bb5e30390a1732aa124faf71f725"
#define QT_DG_DSA44 "ae3478ae64c27dc60140b0297985ce2cf020f07347194285314d8308581dff48"
#define QT_DG_DSA65 "824ddf179f651097918db14d13eb9aecc7470c11339a81c05bd90f16335023ac"
#define QT_DG_DSA87 "2d14b24ec65c93f0129286066feda3f3e2d5250ee902f3dabdcbed0ddd97f897"
#define QT_DG_SLH_SHAKE128F "8b659188ca539740318269a3320faf944fdc46b04e7f1534e4bcaf4f3e5aa57f"
#define QT_DG_SLH_SHA2128F "64ada3a4da5d469c86454417233fb7e2ee2a1d19715e38f1ddb5f723df4284da"
#define QT_DG_SLH_SHAKE192F "9e427a5c9c5b0490e65ad0691372cfc9986a5dafd0154c60a5a0598b946546e2"
#define QT_DG_SLH_SHA2256F "38fbc8e1d74aac3ea59ac6c3790e305233909b52853b10b952ed9d15de3c13f4"

typedef struct { QOut *o; int n, fail; } QTest;
static void qt_check(QTest *t, const char *name, double got, double want, double tol) {
    const int ok = fabs(got - want) <= tol;
    t->n++; if (!ok) t->fail++;
    q_out(t->o, "%s %s: %.10g (expected %.10g)\n", ok ? "ok  " : "FAIL", name, got, want);
}
static void qt_true(QTest *t, const char *name, int cond) { t->n++; if (!cond) t->fail++; q_out(t->o, "%s %s\n", cond ? "ok  " : "FAIL", name); }
static void qt_done(QTest *t, const char *what) { q_out(t->o, "%s selftest: %d checks, %d failed\n", what, t->n, t->fail); }
/* numero que vem depois de um rotulo num texto de relatorio; nan-livre: devolve -1e99 se o rotulo nao existir */
static double qt_after(const char *buf, const char *label) { const char *p = strstr(buf, label); return p ? strtod(p + strlen(label), NULL) : -1e99; }
/* norma da diferenca entre a expressao e zero */
static double qt_expr_norm(const char *expr) { char err[200]; QMat m = q_eval(expr, err, NULL, NULL, 0); const double v = err[0] ? 1e99 : qm_fnorm(&m); qm_free(&m); return v; }
static int qt_circ(QRun *r, int n, int dm, const char *prog, QRng *rng) { memset(r, 0, sizeof *r); r->rng = rng; return qs_init(&r->st, n, dm) && qr_run(r, prog, 0); }

static void qt_selftest_quantum(QOut *o) {
    QTest t = {o, 0, 0}; QRng rng; q_rng_seed(&rng, 20261227); QRun r; char buf[8192], err[200];
    q_out(o, "[selftest of the quantum SIMULATOR against analytic results]\n");
    /* portas e estados */
    qt_circ(&r, 2, 0, "h 0; cx 0 1", &rng);
    qt_check(&t, "Bell state P(00)", qs_prob_of(&r.st, 0), 0.5, 1e-12);
    qt_check(&t, "Bell state P(11)", qs_prob_of(&r.st, 3), 0.5, 1e-12);
    qt_check(&t, "Bell state <ZZ>", qs_expect_pauli(&r.st, "ZZ"), 1, 1e-12);
    qt_check(&t, "Bell state <XX>", qs_expect_pauli(&r.st, "XX"), 1, 1e-12);
    qt_check(&t, "Bell state <YY>", qs_expect_pauli(&r.st, "YY"), -1, 1e-12);
    { const int k0 = 0, k2[2] = {0, 1}; QMat r1 = qs_reduced(&r.st, &k0, 1), r2 = qs_reduced(&r.st, k2, 2);
      qt_check(&t, "Bell state entanglement entropy (bits)", qm_entropy(&r1), 1, 1e-10);
      qt_check(&t, "Bell state concurrence", qm_concurrence(&r2), 1, 1e-7);
      qm_free(&r1); qm_free(&r2); }
    qs_free(&r.st);
    qt_circ(&r, 2, 0, "h 0; h 1", &rng);
    { const int k2[2] = {0, 1}; QMat r2 = qs_reduced(&r.st, k2, 2); qt_check(&t, "product state concurrence", qm_concurrence(&r2), 0, 1e-7); qm_free(&r2); }
    qs_free(&r.st);
    qt_circ(&r, 3, 0, "h 0; cx 0 1; cx 1 2", &rng);
    qt_check(&t, "GHZ state P(000) + P(111)", qs_prob_of(&r.st, 0) + qs_prob_of(&r.st, 7), 1, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 3, 0, "x 0; x 1; ccx 0 1 2", &rng);
    qt_check(&t, "Toffoli |011> -> |111>", qs_prob_of(&r.st, 7), 1, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 1, 0, "rx(pi/3) 0", &rng);
    qt_check(&t, "rx(pi/3)|0>: P(1) = sin^2(pi/6)", qs_prob_of(&r.st, 1), 0.25, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 2, 0, "h 0; h 1; cz 0 1; h 1", &rng);                 /* H CZ H = CNOT */
    qt_check(&t, "H.CZ.H = CNOT: P(00) + P(11) on |+0>", qs_prob_of(&r.st, 0) + qs_prob_of(&r.st, 3), 1, 1e-12);
    qs_free(&r.st);
    /* QFT contra a definicao */
    {   QState s; qs_init(&s, 4, 0); qcx in[16]; double nrm = 0, dev = 0;
        for (int i = 0; i < 16; i++) { in[i] = QCX(q_rng_unit(&rng) - 0.5, q_rng_unit(&rng) - 0.5); nrm += q_abs2(in[i]); }
        for (int i = 0; i < 16; i++) { in[i] /= sqrt(nrm); s.a[i] = in[i]; }
        qs_qft(&s, 0, 4, 0);
        for (int y = 0; y < 16; y++) { qcx acc = 0; for (int x = 0; x < 16; x++) acc += in[x] * q_expi(2 * Q_PI * x * y / 16.0); dev += q_abs2(acc / 4 - s.a[y]); }
        qt_check(&t, "QFT gate circuit vs the discrete Fourier transform (4 qubits, error)", sqrt(dev), 0, 1e-12);
        qs_qft(&s, 0, 4, 1); dev = 0; for (int i = 0; i < 16; i++) dev += q_abs2(s.a[i] - in[i]);
        qt_check(&t, "inverse QFT undoes the QFT (error)", sqrt(dev), 0, 1e-12);
        qs_free(&s); }
    /* matriz densidade e ruido */
    qt_circ(&r, 1, 1, "depolarize(0.3) 0", &rng);
    qt_check(&t, "depolarize(0.3) on |0>: P(1) = p/2", qs_prob_of(&r.st, 1), 0.15, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 1, 1, "x 0; ampdamp(0.4) 0", &rng);
    qt_check(&t, "amplitude damping 0.4 on |1>: P(1) = 1 - gamma", qs_prob_of(&r.st, 1), 0.6, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 1, 1, "h 0; phasedamp(0.36) 0", &rng);
    qt_check(&t, "phase damping 0.36 on |+>: coherence = sqrt(1 - lambda)/2", q_re(r.st.a[1]), 0.4, 1e-12);
    qs_free(&r.st);
    qt_circ(&r, 2, 1, "h 0; cx 0 1; measure 0", &rng);
    { double pur = 0; for (size_t i = 0; i < r.st.dim; i++) pur += q_abs2(r.st.a[i]); qt_check(&t, "density mode: measuring half a Bell pair leaves purity 1/2", pur, 0.5, 1e-12); }
    qs_free(&r.st);
    {   QRun a, b; double dev = 0; const char *pg = "h 0; t 0; cx 0 1; ry(0.7) 2; cz 1 2; swap 0 2; rzz(0.3) 0 1; u(0.4,0.5,0.6) 1; ccx 0 1 2";
        qt_circ(&a, 3, 0, pg, &rng); qt_circ(&b, 3, 1, pg, &rng);
        for (size_t i = 0; i < 8; i++) for (size_t j = 0; j < 8; j++) dev += q_abs2(b.st.a[i | (j << 3)] - a.st.a[i] * q_conj(a.st.a[j]));
        qt_check(&t, "density matrix equals |psi><psi| of the state vector (error)", sqrt(dev), 0, 1e-12);
        qs_free(&a.st); qs_free(&b.st); }
    {   int ones = 0;
        for (int i = 0; i < 4000; i++) { qt_circ(&r, 1, 0, "rx(pi/3) 0; measure 0", &rng); ones += r.cbit[0]; qs_free(&r.st); }
        qt_check(&t, "measurement statistics: 4000 shots of P(1) = 0.25", ones / 4000.0, 0.25, 0.03); }
    /* algoritmos */
    { QOut b = {buf, 0, sizeof buf}; qa_deutsch_jozsa(3, "00000000", &b, err); qt_check(&t, "Deutsch-Jozsa constant: P(all zeros)", qt_after(buf, "P(all zeros) = "), 1, 1e-12); }
    { QOut b = {buf, 0, sizeof buf}; qa_deutsch_jozsa(3, "01101001", &b, err); qt_check(&t, "Deutsch-Jozsa balanced: P(all zeros)", qt_after(buf, "P(all zeros) = "), 0, 1e-12); }
    { QOut b = {buf, 0, sizeof buf}; qa_bernstein_vazirani("101101", &b, err); qt_true(&t, "Bernstein-Vazirani recovers 101101 in one query", strstr(buf, "measured 101101 with probability 1") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; qa_simon("1011", &rng, &b, err); qt_true(&t, "Simon recovers the period 1011", strstr(buf, "s = 1011 (correct)") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; const size_t mk = 11; qa_grover(4, &mk, 1, 3, &b, err); const double th = asin(0.25), an = sin(7 * th);
      qt_check(&t, "Grover 4 qubits, 3 iterations: P = sin^2(7 theta)", qt_after(buf, "iteration 3: P(marked) = "), an * an, 1e-10); }
    { QOut b = {buf, 0, sizeof buf}; const size_t mk[2] = {5, 300}; qa_grover(10, mk, 2, 0, &b, err); qt_true(&t, "Grover 10 qubits, 2 marked: optimal iteration count 17", strstr(buf, "(optimal 17)") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; QMat u = q_eval("[[1,0],[0,exp(2*pi*i*0.3125)]]", err, NULL, NULL, 0), s = q_eval("[0,1]", err, NULL, NULL, 0);
      qa_phase_estimation(&u, &s, 5, &b, err); qm_free(&u); qm_free(&s);
      qt_true(&t, "phase estimation: 0.3125 with 5 counting qubits is exact", strstr(buf, "outcome 10/32: phase = 0.3125, probability 1.000000") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; QMat u = q_eval("T", err, NULL, NULL, 0), s = q_eval("[0,1]", err, NULL, NULL, 0);
      qa_phase_estimation(&u, &s, 3, &b, err); qm_free(&u); qm_free(&s);
      qt_true(&t, "phase estimation: T gate has phase 1/8", strstr(buf, "outcome 1/8: phase = 0.125, probability 1.000000") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; qa_shor(15, 7, 20, &rng, &b, err); qt_true(&t, "Shor factors 15 = 3 x 5", strstr(buf, "15 = 3 x 5") || strstr(buf, "15 = 5 x 3")); }
    { QOut b = {buf, 0, sizeof buf}; qa_shor(21, 2, 30, &rng, &b, err); qt_true(&t, "Shor factors 21 = 3 x 7", strstr(buf, "21 = 3 x 7") || strstr(buf, "21 = 7 x 3")); }
    { QOut b = {buf, 0, sizeof buf}; qa_teleport(1.1, 0.7, 0, &b, err); qt_check(&t, "teleportation fidelity", qt_after(buf, "fidelity <psi|rho|psi> = "), 1, 1e-10); }
    { QOut b = {buf, 0, sizeof buf}; qa_teleport(1.1, 0.7, 0.2, &b, err); qt_check(&t, "teleportation with depolarizing 0.2: fidelity 1 - p/2", qt_after(buf, "fidelity <psi|rho|psi> = "), 0.9, 1e-10); }
    { int good = 0; const char *bb[4] = {"00", "01", "10", "11"}; for (int i = 0; i < 4; i++) { QOut b = {buf, 0, sizeof buf}; char want[40]; qa_superdense(bb[i], &b, err); snprintf(want, sizeof want, "Bob decodes %s with probability 1", bb[i]); good += strstr(buf, want) != NULL; }
      qt_check(&t, "superdense coding: messages decoded of 4", good, 4, 0); }
    /* correcao de erros */
    for (int ci = 0; ci < Q_NCODES; ci++) {
        const QCode *c = &Q_CODES[ci]; QOut b = {buf, 0, sizeof buf}; char nm[120], want[80];
        qa_error_correction(c->name, "", 0, 0, 1.1, 0.7, &rng, &b, err);
        const int tot = c->n * (int)strlen(c->errs); snprintf(want, sizeof want, "%d of %d corrected", tot, tot); snprintf(nm, sizeof nm, "%s corrects every single-qubit error it promises (%d)", c->name, tot);
        qt_true(&t, nm, strstr(buf, want) != NULL);
        { const size_t dim = (size_t)1 << c->n; qcx *l0 = malloc(sizeof(qcx) * dim), *l1 = malloc(sizeof(qcx) * dim); qc_logical(c, l0, l1);
          snprintf(nm, sizeof nm, "%s logical basis states are orthogonal", c->name); qt_check(&t, nm, qc_overlap(c, l0, l1), 0, 1e-12); free(l0); free(l1); }
    }
    { QOut b = {buf, 0, sizeof buf}; qa_error_correction("bitflip3", "XXI", 0, 0, 1.1, 0.7, &rng, &b, err); qt_true(&t, "bitflip3 does not recover from two errors", strstr(buf, "NOT recovered") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; qa_error_correction("steane7", "Y4", 0, 0, 1.1, 0.7, &rng, &b, err); qt_true(&t, "steane7 recovers from Y on qubit 4", strstr(buf, "(recovered)") != NULL); }
    { QOut b = {buf, 0, sizeof buf}; qa_error_correction("bitflip3", "", 0.1, 20000, 0, 0, &rng, &b, err);
      /* estado |0_L>: dois ou tres erros viram o erro logico XXX, que leva a |1_L> */
      qt_check(&t, "bitflip3 with p = 0.1 on |0_L>: failure = 3 p^2 - 2 p^3", qt_after(buf, "logical failure rate "), 0.028, 0.006); }
    /* distribuicao de chaves (simulada) */
    {   struct { const char *pr; double eve, want, tol; const char *nm; } k[] = {
            {"bb84", 0, 0, 1e-12, "BB84 without eavesdropper: error rate 0"}, {"bb84", 1, 0.25, 0.02, "BB84 with full intercept-resend: error rate 1/4"},
            {"six_state", 1, 1.0 / 3, 0.025, "six-state with full intercept-resend: error rate 1/3"}, {"b92", 1, 1.0 / 3, 0.03, "B92 with full intercept-resend: error rate 1/3"},
            {"bbm92", 1, 0.25, 0.02, "BBM92 with full intercept-resend: error rate 1/4"}, {"b92", 0, 0, 1e-12, "B92 without eavesdropper: error rate 0"}};
        for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) { QOut b = {buf, 0, sizeof buf}; QkdArgs g = {k[i].pr, 12000, k[i].eve, 0, 0, 0.15, &rng}; qkd_run(&g, &b, err); qt_check(&t, k[i].nm, qt_after(buf, "true error rate "), k[i].want, k[i].tol); }
        { QOut b = {buf, 0, sizeof buf}; QkdArgs g = {"bb84", 12000, 1, 0, 0, 0.15, &rng}; qkd_run(&g, &b, err); qt_true(&t, "BB84 with an eavesdropper aborts", strstr(buf, "ABORT") != NULL); }
        { QOut b = {buf, 0, sizeof buf}; QkdArgs g = {"bb84", 12000, 0, 0.06, 0, 0.15, &rng}; qkd_run(&g, &b, err);
          qt_check(&t, "BB84 with 6% depolarizing noise: error rate p/2", qt_after(buf, "true error rate "), 0.03, 0.01);
          qt_true(&t, "BB84 with noise: error correction and privacy amplification give equal keys", strstr(buf, "Alice and Bob agree") != NULL); }
        { QOut b = {buf, 0, sizeof buf}; QkdArgs g = {"e91", 20000, 0, 0, 0, 0.15, &rng}; qkd_run(&g, &b, err);
          qt_check(&t, "E91 CHSH value: -2 sqrt(2)", qt_after(buf, "S = "), -2 * sqrt(2.0), 0.12);
          qt_true(&t, "E91 without eavesdropper produces a key", strstr(buf, "Alice and Bob agree") != NULL); }
        { QOut b = {buf, 0, sizeof buf}; QkdArgs g = {"e91", 20000, 1, 0, 0, 0.15, &rng}; qkd_run(&g, &b, err); qt_true(&t, "E91 with an eavesdropper: no Bell violation, key discarded", strstr(buf, "no Bell violation") != NULL); }
        {   unsigned char x[300], y[300], z[300], sd[400], hx[100], hy[100], hz[100]; int same = 1;      /* o hash de Toeplitz e linear */
            for (int i = 0; i < 300; i++) { x[i] = (unsigned char)qk_bit(&rng); y[i] = (unsigned char)qk_bit(&rng); z[i] = x[i] ^ y[i]; }
            for (int i = 0; i < 400; i++) sd[i] = (unsigned char)qk_bit(&rng);
            qk_toeplitz(x, 300, sd, 100, hx); qk_toeplitz(y, 300, sd, 100, hy); qk_toeplitz(z, 300, sd, 100, hz);
            for (int i = 0; i < 100; i++) if ((hx[i] ^ hy[i]) != hz[i]) same = 0;
            /* e a entrada com um unico 1 na posicao n-1 devolve o comeco da semente */
            memset(x, 0, 300); x[299] = 1; qk_toeplitz(x, 300, sd, 100, hx); for (int i = 0; i < 100; i++) if (hx[i] != sd[i]) same = 0;
            qt_true(&t, "Toeplitz hash is linear and matches its definition", same); }
    }
    qt_done(&t, "Quantum");
}

static void qt_selftest_physics(QOut *o) {
    QTest t = {o, 0, 0}; char buf[8192], err[200];
    q_out(o, "[selftest of the quantum mathematics and physics against analytic results]\n");
    qt_check(&t, "[X, Y] = 2iZ (error)", qt_expr_norm("comm(X,Y) - 2*i*Z"), 0, 1e-14);
    qt_check(&t, "{X, Y} = 0 (error)", qt_expr_norm("acomm(X,Y)"), 0, 1e-14);
    qt_check(&t, "exp(i pi X) = -I (error)", qt_expr_norm("exp(i*pi*X) + I"), 0, 1e-12);
    qt_check(&t, "H Z H = X (error)", qt_expr_norm("H*Z*H - X"), 0, 1e-14);
    qt_check(&t, "T^2 = S (error)", qt_expr_norm("T^2 - S"), 0, 1e-14);
    qt_check(&t, "exp(i pi) + 1 = 0 (error)", qt_expr_norm("exp(i*pi) + 1"), 0, 1e-14);
    qt_check(&t, "[Jx, Jy] = i Jz for j = 1 (error)", qt_expr_norm("comm(jx(1),jy(1)) - i*jz(1)"), 0, 1e-14);
    qt_check(&t, "Jx^2 + Jy^2 + Jz^2 = j(j+1) for j = 3/2 (error)", qt_expr_norm("jx(1.5)^2 + jy(1.5)^2 + jz(1.5)^2 - 3.75*id(4)"), 0, 1e-13);
    qt_check(&t, "jx(1/2) = X/2 (error)", qt_expr_norm("jx(0.5) - X/2"), 0, 1e-14);
    qt_check(&t, "[a, a^dag] = 1 below the truncation: element (0,0)", qt_expr_norm("expect(comm(a(6),adag(6)), [1,0,0,0,0,0]) - 1"), 0, 1e-13);
    qt_check(&t, "det(kron(X,Z)) = 1", qt_expr_norm("det(kron(X,Z)) - 1"), 0, 1e-13);
    qt_check(&t, "A inv(A) = I (error)", qt_expr_norm("[[2,1+i],[3,4i]]*inv([[2,1+i],[3,4i]]) - I"), 0, 1e-13);
    qt_check(&t, "CNOT = |0><0| x I + |1><1| x X (error)", qt_expr_norm("CNOT - kron(proj(ket0),I) - kron(proj(ket1),X)"), 0, 1e-14);
    qt_check(&t, "<+|X|+> = 1", qt_expr_norm("expect(X, ketp) - 1"), 0, 1e-14);
    {   QMat m = q_eval("[[2,1-i],[1+i,3]]", err, NULL, NULL, 0), v; double w[2]; qm_eigh(&m, w, &v);
        qt_check(&t, "eigenvalues of [[2,1-i],[1+i,3]]: lower = 1", w[0], 1, 1e-12); qt_check(&t, "eigenvalues of [[2,1-i],[1+i,3]]: upper = 4", w[1], 4, 1e-12);
        qm_free(&m); qm_free(&v); }
    {   QRng rng; q_rng_seed(&rng, 7); QMat a = qm_new(8, 8), v; double w[8], dev = 0;                /* A = V L V^dag numa hermitiana aleatoria */
        for (int i = 0; i < 8; i++) for (int j = i; j < 8; j++) { const qcx z = QCX(q_rng_unit(&rng) - 0.5, i == j ? 0 : q_rng_unit(&rng) - 0.5); QM(a, i, j) = z; QM(a, j, i) = q_conj(z); }
        qm_eigh(&a, w, &v);
        for (int i = 0; i < 8; i++) for (int j = 0; j < 8; j++) { qcx s = 0; for (int k = 0; k < 8; k++) s += QM(v, i, k) * w[k] * q_conj(QM(v, j, k)); dev += q_abs2(s - QM(a, i, j)); }
        qt_check(&t, "Hermitian eigendecomposition rebuilds a random 8x8 matrix (error)", sqrt(dev), 0, 1e-12);
        qt_check(&t, "eigenvectors are orthonormal (error)", qm_unit_dev(&v), 0, 1e-12);
        QMat u = qm_evolution(&a, 1.3); qt_check(&t, "exp(-iHt) is unitary (error)", qm_unit_dev(&u), 0, 1e-12);
        qm_free(&a); qm_free(&v); qm_free(&u); }
    {   QOut b = {buf, 0, sizeof buf}; QMat h = q_eval("0.5*3*X", err, NULL, NULL, 0), p = q_eval("ket0", err, NULL, NULL, 0), ob = q_eval("proj(ket1)", err, NULL, NULL, 0); const double tm = 0.7;
        qp_evolve(&h, &p, &tm, 1, &ob, 1, &b, err); qm_free(&h); qm_free(&p); qm_free(&ob);
        qt_check(&t, "Rabi oscillation H = (Omega/2) X: P(1) = sin^2(Omega t / 2)", qt_after(buf, "<O> = "), sin(1.05) * sin(1.05), 1e-12); }
    {   QOut b = {buf, 0, sizeof buf}; qp_schrodinger("harmonic", -10, 10, 4000, 4, 1, 1, &b, err);
        const char *p = strstr(buf, "\n  0 "); qt_check(&t, "harmonic oscillator E_0 = 1/2", p ? strtod(p + 5, NULL) : -1, 0.5, 1e-4);
        p = strstr(buf, "\n  3 "); qt_check(&t, "harmonic oscillator E_3 = 7/2", p ? strtod(p + 5, NULL) : -1, 3.5, 1e-4); }
    {   QOut b = {buf, 0, sizeof buf}; qp_schrodinger("infinite_well", 0, 1, 4000, 3, 1, 1, &b, err);
        const char *p = strstr(buf, "\n  0 "); qt_check(&t, "infinite well E_1 = pi^2/2", p ? strtod(p + 5, NULL) : -1, Q_PI * Q_PI / 2, 1e-4);
        p = strstr(buf, "\n  2 "); qt_check(&t, "infinite well E_3 = 9 pi^2/2", p ? strtod(p + 5, NULL) : -1, 4.5 * Q_PI * Q_PI, 1e-3); }
    {   QOut b = {buf, 0, sizeof buf}; qp_wavepacket("free", -40, 40, 4000, -5, 1, 2, 2, 2000, 0, 1, 1, &b, err);
        qt_check(&t, "free wave packet: norm is conserved", qt_after(buf, "norm = "), 1, 1e-9);
        qt_check(&t, "free wave packet: <x> = x0 + hbar k0 t / m", qt_after(buf, "<x> = "), -1, 5e-3);
        qt_check(&t, "free wave packet: width sigma0 sqrt(1 + (t/2)^2)", qt_after(buf, "sigma_x = "), sqrt(2.0), 5e-3); }
    {   QOut b = {buf, 0, sizeof buf}; qp_system("hydrogen", "n1=2, n2=3, nucleus_mass=1e30", &b, err);
        qt_check(&t, "hydrogen (infinite nuclear mass) 3 -> 2: 36/(5 R_inf) nm", qt_after(buf, "wavelength "), 36 / (5 * q_const("R_inf")) * 1e9, 1e-4); }
    {   QOut b = {buf, 0, sizeof buf}; qp_system("barrier", "E=1, V0=2, a=0.5", &b, err);
        const double k = sqrt(2 * q_const("m_e") * q_const("eV")) / q_const("hbar"), sh = sinh(k * 0.5e-9);
        qt_check(&t, "rectangular barrier E = V0/2: T = 1/(1 + sinh^2(kappa a))", qt_after(buf, "transmission T = "), 1 / (1 + sh * sh), 1e-10); }
    {   const double e = q_const("e"), hb = q_const("hbar"), c = q_const("c"), me = q_const("m_e"), al = q_const("alpha");
        qt_check(&t, "constants: alpha = e^2 / (4 pi eps0 hbar c) (relative error)", e * e / (4 * Q_PI * q_const("eps0") * hb * c) / al - 1, 0, 2e-9);
        qt_check(&t, "constants: a0 = hbar / (m_e c alpha) (relative error)", hb / (me * c * al) / q_const("a0") - 1, 0, 2e-9);
        qt_check(&t, "constants: Ry = m_e c^2 alpha^2 / 2 (relative error)", me * c * c * al * al / 2 / e / q_const("Ry") - 1, 0, 2e-9);
        qt_check(&t, "constants: mu_B = e hbar / (2 m_e) (relative error)", e * hb / (2 * me) / q_const("mu_B") - 1, 0, 2e-9);
        qt_check(&t, "constants: R_inf = alpha^2 m_e c / (2 h) (relative error)", al * al * me * c / (2 * q_const("h")) / q_const("R_inf") - 1, 0, 2e-9);
        qt_check(&t, "constants: mu0 eps0 c^2 = 1 (relative error)", q_const("mu0") * q_const("eps0") * c * c - 1, 0, 2e-9);
        qt_check(&t, "constants: lambda_C = h / (m_e c) (relative error)", q_const("h") / (me * c) / q_const("lambda_C") - 1, 0, 2e-9); }
    qt_done(&t, "QuantumPhysics");
}

/* resumo SHA3-256 de varias partes, em hex */
static void qt_digest(char hex[65], int nparts, ...) {
    PqXof x; unsigned char d[32]; va_list ap; va_start(ap, nparts);
    pq_xof_init(&x, 136, 0x06);
    for (int i = 0; i < nparts; i++) { const unsigned char *p = va_arg(ap, const unsigned char *); const size_t n = va_arg(ap, size_t); pq_xof_absorb(&x, p, n); }
    va_end(ap);
    pq_xof_squeeze(&x, d, 32);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
}
static void qt_hexcmp(QTest *t, const char *name, const unsigned char *got, size_t n, const char *want) {
    char h[140]; for (size_t i = 0; i < n && i < 64; i++) snprintf(h + 2 * i, 3, "%02x", got[i]);
    const int ok = !strcmp(h, want); t->n++; if (!ok) t->fail++;
    q_out(t->o, "%s %s%s%s\n", ok ? "ok  " : "FAIL", name, ok ? "" : ": got ", ok ? "" : h);
}
static void qt_selftest_pq(QOut *o) {
    QTest t = {o, 0, 0}; unsigned char d[64], seed[96]; char hex[65], nm[120];
    q_out(o, "%s[selftest: published hash answers, round trips, and regression digests from the build that passed the official NIST ACVP vectors]\n", QT_PQ_WARN);
    for (int i = 0; i < 96; i++) seed[i] = (unsigned char)i;
    { PqSha256 c; pq_sha256_init(&c, 256); pq_sha256_update(&c, (const unsigned char *)"abc", 3); pq_sha256_final(&c, d); qt_hexcmp(&t, "SHA-256(abc)", d, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"); }
    { PqSha512 c; pq_sha512_init(&c, 512); pq_sha512_update(&c, (const unsigned char *)"abc", 3); pq_sha512_final(&c, d); qt_hexcmp(&t, "SHA-512(abc), first 16 bytes", d, 16, "ddaf35a193617abacc417349ae204131"); }
    pq_sha3(256, d, (const unsigned char *)"", 0); qt_hexcmp(&t, "SHA3-256(empty)", d, 32, "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a");
    pq_shake128(d, 16, (const unsigned char *)"", 0); qt_hexcmp(&t, "SHAKE128(empty), 16 bytes", d, 16, "7f9c2ba4e88f827d616045507605853e");
    pq_shake256(d, 16, (const unsigned char *)"", 0); qt_hexcmp(&t, "SHAKE256(empty), 16 bytes", d, 16, "46b9dd2b0ba88d13233b3feb743eeb24");
    static const struct { int lv; const char *dg; } K[3] = {{512, QT_DG_KEM512}, {768, QT_DG_KEM768}, {1024, QT_DG_KEM1024}};
    for (int i = 0; i < 3; i++) {
        MlkemP p = {0}; mlkem_params(K[i].lv, &p); unsigned char ek[1568], dk[3168], c[1568], k1[32], k2[32], k3[32];
        mlkem_keygen_internal(&p, seed, seed + 32, ek, dk); mlkem_encaps_internal(&p, ek, seed + 64, c, k1);
        qt_digest(hex, 4, ek, mlkem_ek_len(&p), dk, mlkem_dk_len(&p), c, mlkem_ct_len(&p), k1, (size_t)32);
        snprintf(nm, sizeof nm, "ML-KEM-%d fixed-seed keygen + encaps digest", K[i].lv); t.n++; if (strcmp(hex, K[i].dg)) { t.fail++; q_out(o, "FAIL %s: got %s\n", nm, hex); } else q_out(o, "ok   %s\n", nm);
        const int okd = mlkem_decaps(&p, dk, mlkem_dk_len(&p), c, mlkem_ct_len(&p), k2);
        snprintf(nm, sizeof nm, "ML-KEM-%d decaps recovers the shared secret", K[i].lv); qt_true(&t, nm, okd && !memcmp(k1, k2, 32));
        c[5] ^= 1; mlkem_decaps(&p, dk, mlkem_dk_len(&p), c, mlkem_ct_len(&p), k3);
        snprintf(nm, sizeof nm, "ML-KEM-%d tampered ciphertext gives a different secret (implicit rejection)", K[i].lv); qt_true(&t, nm, memcmp(k1, k3, 32) != 0);
        if (mlkem_keygen(&p, ek, dk) && mlkem_encaps(&p, ek, mlkem_ek_len(&p), c, k1)) { mlkem_decaps(&p, dk, mlkem_dk_len(&p), c, mlkem_ct_len(&p), k2); snprintf(nm, sizeof nm, "ML-KEM-%d random round trip", K[i].lv); qt_true(&t, nm, !memcmp(k1, k2, 32)); }
    }
    static const struct { int lv; const char *dg; } D[3] = {{44, QT_DG_DSA44}, {65, QT_DG_DSA65}, {87, QT_DG_DSA87}};
    const unsigned char *msg = (const unsigned char *)"katana post-quantum selftest"; const size_t mn = 28;
    for (int i = 0; i < 3; i++) {
        MldsaP p = {0}; mldsa_params(D[i].lv, &p); unsigned char *pk = malloc(mldsa_pk_len(&p)), *sk = malloc(mldsa_sk_len(&p)), *sg = malloc(mldsa_sig_len(&p));
        mldsa_keygen_internal(&p, seed, pk, sk); mldsa_sign(&p, sk, msg, mn, (const unsigned char *)"ctx", 3, NULL, 1, sg);
        qt_digest(hex, 3, pk, mldsa_pk_len(&p), sk, mldsa_sk_len(&p), sg, mldsa_sig_len(&p));
        snprintf(nm, sizeof nm, "ML-DSA-%d fixed-seed keygen + deterministic signature digest", D[i].lv); t.n++; if (strcmp(hex, D[i].dg)) { t.fail++; q_out(o, "FAIL %s: got %s\n", nm, hex); } else q_out(o, "ok   %s\n", nm);
        snprintf(nm, sizeof nm, "ML-DSA-%d signature verifies", D[i].lv); qt_true(&t, nm, mldsa_verify(&p, pk, msg, mn, (const unsigned char *)"ctx", 3, NULL, sg, mldsa_sig_len(&p)));
        snprintf(nm, sizeof nm, "ML-DSA-%d rejects another context", D[i].lv); qt_true(&t, nm, !mldsa_verify(&p, pk, msg, mn, (const unsigned char *)"ctz", 3, NULL, sg, mldsa_sig_len(&p)));
        sg[40] ^= 4;
        snprintf(nm, sizeof nm, "ML-DSA-%d rejects a damaged signature", D[i].lv); qt_true(&t, nm, !mldsa_verify(&p, pk, msg, mn, (const unsigned char *)"ctx", 3, NULL, sg, mldsa_sig_len(&p)));
        if (mldsa_sign(&p, sk, msg, mn, NULL, 0, "SHA2-256", 0, sg)) { snprintf(nm, sizeof nm, "ML-DSA-%d hedged pre-hash (SHA2-256) signature verifies", D[i].lv); qt_true(&t, nm, mldsa_verify(&p, pk, msg, mn, NULL, 0, "SHA2-256", sg, mldsa_sig_len(&p))); }
        free(pk); free(sk); free(sg);
    }
    static const struct { const char *set, *dg; } S[4] = {{"SHAKE-128f", QT_DG_SLH_SHAKE128F}, {"SHA2-128f", QT_DG_SLH_SHA2128F}, {"SHAKE-192f", QT_DG_SLH_SHAKE192F}, {"SHA2-256f", QT_DG_SLH_SHA2256F}};
    for (int i = 0; i < 4; i++) {
        const SlhP *p = slh_params(S[i].set); const size_t n = (size_t)p->n, sl = slh_sig_len(p); unsigned char pk[64], sk[128], *sg = malloc(sl);
        slh_keygen_internal(p, seed, seed + n, seed + 2 * n, sk, pk); slh_sign(p, sk, msg, mn, NULL, 0, NULL, 1, sg);
        qt_digest(hex, 2, pk, 2 * n, sg, sl);
        snprintf(nm, sizeof nm, "SLH-DSA-%s fixed-seed keygen + deterministic signature digest", S[i].set); t.n++; if (strcmp(hex, S[i].dg)) { t.fail++; q_out(o, "FAIL %s: got %s\n", nm, hex); } else q_out(o, "ok   %s\n", nm);
        snprintf(nm, sizeof nm, "SLH-DSA-%s signature verifies", S[i].set); qt_true(&t, nm, slh_verify(p, pk, msg, mn, NULL, 0, NULL, sg, sl));
        sg[sl - 7] ^= 1;
        snprintf(nm, sizeof nm, "SLH-DSA-%s rejects a damaged signature", S[i].set); qt_true(&t, nm, !slh_verify(p, pk, msg, mn, NULL, 0, NULL, sg, sl));
        free(sg);
    }
    q_out(o, "the slow parameter sets (SLH-DSA ...s) are covered by the official vectors (tools/tooltest/pqc_kat.sh), not here\n");
    qt_done(&t, "PostQuantum");
}
