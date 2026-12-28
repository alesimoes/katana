/* ---------- compute/quantum_tool.c: ferramentas Quantum, QuantumPhysics e PostQuantum ----------
 * A cola entre as ferramentas do agente (src/tools/, contrato em docs/tools.md) e os modulos de src/compute/:
 *   Quantum         - simulador de circuitos, algoritmos, correcao de erros e distribuicao de chaves (qsim.c, qalgo.c, qkd.c)
 *   QuantumPhysics  - constantes, algebra de operadores, autovalores, evolucao, Schrodinger, sistemas padrao (qmath.c, qphys.c)
 *   PostQuantum     - ML-KEM, ML-DSA, SLH-DSA (pq_*.c)
 * Cada uma tem op "selftest", com resultados analiticos conhecidos. A parte quantica e SIMULACAO e a saida diz isso;
 * a criptografia pos-quantica e real, conferida com os vetores oficiais (tools/tooltest/pqc_kat.sh), mas NAO auditada.
 * KATANA_QUANTUM=0 desliga as tres. Niveis e o que esta implementado: docs/compute/quantum.md. */

/* tira as tres do prompt e do ToolSearch */
static int qt_off(const char *tool) {
    const char *e = getenv("KATANA_QUANTUM");
    return e && !strcmp(e, "0") && (!strcmp(tool, "Quantum") || !strcmp(tool, "QuantumPhysics") || !strcmp(tool, "PostQuantum"));
}
static int qt_enabled(char *out, size_t cap) {
    const char *e = getenv("KATANA_QUANTUM");
    if (e && !strcmp(e, "0")) { snprintf(out, cap, "error: the quantum tools are turned off (KATANA_QUANTUM=0)"); return 0; }
    return 1;
}
/* valor da chave como texto: texto entre aspas decodificado, ou o proprio JSON cru (lista, numero); NULL se nao houver */
static char *qt_str(const char *js, const char *end, const char *key) {
    const char *a, *b;
    if (!ct_find(js, end, key, &a, &b) || (b - a == 4 && !memcmp(a, "null", 4))) return NULL;
    if (*a == '"') return ct_unquote(a, b, NULL);
    char *o = malloc((size_t)(b - a) + 1); memcpy(o, a, (size_t)(b - a)); o[b - a] = 0;
    return o;
}
/* numero real: aceita numero JSON ou expressao em texto ("pi/4") */
static double qt_num(const char *js, const char *end, const char *key, double def) {
    char *s = qt_str(js, end, key); if (!s) return def;
    int ok; const double v = q_eval_real(s, &ok);
    free(s);
    return ok ? v : def;
}
/* matriz ou vetor de uma expressao; 0 se falhar (erro em out) */
static int qt_mat(const char *js, const char *end, const char *key, QMat *m, char *out, size_t cap) {
    char *s = qt_str(js, end, key), err[200];
    if (!s) { snprintf(out, cap, "error: missing %s", key); return 0; }
    *m = q_eval(s, err, NULL, NULL, 0);
    free(s);
    if (err[0]) { qm_free(m); snprintf(out, cap, "error: %s: %s", key, err); return 0; }
    return 1;
}
static void qt_rng(const char *js, const char *end, QRng *r, uint64_t *seed_out) {
    const uint64_t seed = ct_has(js, end, "seed") ? (uint64_t)ct_int(js, end, "seed", 0) : q_seed_default();
    q_rng_seed(r, seed);
    if (seed_out) *seed_out = seed;
}

/* ================= Quantum ================= */
static const char CT_QUANTUM_DESC[] =
    "Quantum computing on a classical SIMULATOR built into this program (state vector up to 22 qubits, density matrix up to 11); no quantum hardware is involved and the cost grows exponentially with the qubits. "
    "op=circuit runs a circuit written as text, one instruction per ; or line, for example: h 0; cx 0 1; rz(pi/4) 1; measure 0 1. "
    "Gates: x y z h s sdg t tdg sx rx(a) ry(a) rz(a) p(a) u(theta,phi,lambda), controlled cx cy cz ch cp(a) crx(a) cry(a) crz(a), ccx ccz mcx mcz, swap iswap cswap, rxx(a) ryy(a) rzz(a), qft iqft, measure, reset, if c0 x 2, "
    "and noise channels bitflip(p) phaseflip(p) depolarize(p) ampdamp(g) phasedamp(g) on a qubit. Qubit 0 is the rightmost bit of a printed ket. mode=density gives the exact mixed state. "
    "Algorithms (each prints the analytic value next to the simulated one): deutsch_jozsa (n, oracle = truth table), bernstein_vazirani (secret), simon (secret), grover (n, marked, iterations), qft (state, inverse), "
    "phase_estimation (unitary, state, precision), shor (N up to 127, a), teleport (theta, phi, p), superdense (bits), error_correction (code = bitflip3 phaseflip3 five steane7 shor9, error such as X0 or IXI, or p for random errors). "
    "op=qkd simulates quantum key distribution (protocol = bb84 six_state b92 e91 bbm92) with an eavesdropper (eve), noise and loss, then sifting, error estimate, error correction and privacy amplification; "
    "the key it prints is NOT secret: real QKD needs quantum hardware. op=selftest checks the simulator against known analytic results.";
static const char CT_QUANTUM_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"circuit, deutsch_jozsa, bernstein_vazirani, simon, grover, qft, phase_estimation, shor, teleport, superdense, error_correction, qkd or selftest\"}, "
    "\"circuit\": {\"type\": \"string\", \"description\": \"op=circuit: the instructions, separated by ; or line breaks\"}, "
    "\"qubits\": {\"type\": \"integer\", \"description\": \"op=circuit: number of qubits (default: the highest qubit used plus one)\"}, "
    "\"mode\": {\"type\": \"string\", \"description\": \"op=circuit: statevector (default) or density\"}, "
    "\"shots\": {\"type\": \"integer\", \"description\": \"Number of repetitions to sample (circuit, error_correction with p); 0 = no sampling\"}, "
    "\"seed\": {\"type\": \"integer\", \"description\": \"Seed of the random generator, for a repeatable run\"}, "
    "\"noise\": {\"type\": \"string\", \"description\": \"op=circuit: channel applied after every gate to its qubits (bitflip, phaseflip, depolarize, ampdamp, phasedamp), with probability p. op=qkd: channel depolarizing probability, a number\"}, "
    "\"p\": {\"type\": \"string\", \"description\": \"Probability: of the noise after each gate (circuit), of depolarizing Bob's qubit (teleport), of an error per qubit (error_correction)\"}, "
    "\"observable\": {\"type\": \"string\", \"description\": \"op=circuit: Pauli string to take the expectation value of, one letter per qubit, the first letter is the highest qubit (ZZI)\"}, "
    "\"entropy_of\": {\"type\": \"string\", \"description\": \"op=circuit: qubits whose reduced state is analysed (entropy of entanglement, purity, concurrence for two qubits), for example 0,1\"}, "
    "\"n\": {\"type\": \"integer\", \"description\": \"Number of qubits (deutsch_jozsa, grover) or of qubits/pairs sent (qkd, default 8192)\"}, "
    "\"oracle\": {\"type\": \"string\", \"description\": \"deutsch_jozsa: truth table with 2^n characters 0/1, or constant0, constant1, balanced\"}, "
    "\"secret\": {\"type\": \"string\", \"description\": \"bernstein_vazirani, simon: the hidden bit string\"}, "
    "\"marked\": {\"type\": \"string\", \"description\": \"grover: marked states, bit strings or integers separated by commas (101,110)\"}, "
    "\"iterations\": {\"type\": \"integer\", \"description\": \"grover: number of iterations (default: the optimal one)\"}, "
    "\"state\": {\"type\": \"string\", \"description\": \"qft, phase_estimation: state vector as an expression, for example [1,0,0,0] or [1/sqrt(2), i/sqrt(2)]\"}, "
    "\"inverse\": {\"type\": \"boolean\", \"description\": \"qft: apply the inverse transform\"}, "
    "\"unitary\": {\"type\": \"string\", \"description\": \"phase_estimation: the unitary as a matrix expression, for example [[1,0],[0,exp(2*pi*i*0.3125)]] or T\"}, "
    "\"precision\": {\"type\": \"integer\", \"description\": \"phase_estimation: number of counting qubits (default 6)\"}, "
    "\"N\": {\"type\": \"integer\", \"description\": \"shor: the number to factor, 4 to 127\"}, "
    "\"a\": {\"type\": \"integer\", \"description\": \"shor: the base to try first (default: random)\"}, "
    "\"theta\": {\"type\": \"string\", \"description\": \"teleport, error_correction: polar angle of the state cos(theta/2)|0> + e^(i phi) sin(theta/2)|1> (expression, default pi/3)\"}, "
    "\"phi\": {\"type\": \"string\", \"description\": \"teleport, error_correction: phase angle of the state (expression, default pi/5)\"}, "
    "\"bits\": {\"type\": \"string\", \"description\": \"superdense: the two classical bits, 00 01 10 or 11\"}, "
    "\"code\": {\"type\": \"string\", \"description\": \"error_correction: bitflip3, phaseflip3, five, steane7 or shor9\"}, "
    "\"error\": {\"type\": \"string\", \"description\": \"error_correction: the error to apply, a Pauli string with one letter per qubit (IXI) or a list (X0 Z3); empty = test every single-qubit error\"}, "
    "\"protocol\": {\"type\": \"string\", \"description\": \"qkd: bb84 (default), six_state, b92, e91 or bbm92\"}, "
    "\"eve\": {\"type\": \"number\", \"description\": \"qkd: fraction of the qubits the eavesdropper intercepts and resends, 0 to 1\"}, "
    "\"loss\": {\"type\": \"number\", \"description\": \"qkd: probability that a qubit is lost in the channel\"}, "
    "\"sample\": {\"type\": \"number\", \"description\": \"qkd: fraction of the sifted key revealed to estimate the error rate (default 0.15)\"}";
static const char CT_QUANTUM_REQ[] = "\"op\"";

static int qt_cmp_count(const void *a, const void *b) { const long long x = ((const long long *)a)[1], y = ((const long long *)b)[1]; return x < y ? 1 : x > y ? -1 : 0; }
/* op=circuit */
static void qt_circuit(const char *js, const char *end, QOut *o) {
    char *prog = ct_str(js, end, "circuit"), *mode = ct_str(js, end, "mode"), *noise = ct_str(js, end, "noise"), *obs = ct_str(js, end, "observable"), *ent = ct_str(js, end, "entropy_of");
    const int dm = mode && (!strncmp(mode, "dens", 4) || !strcmp(mode, "dm")); long long shots = ct_int(js, end, "shots", 0);
    QRng rng; uint64_t seed; qt_rng(js, end, &rng, &seed);
    QRun r; memset(&r, 0, sizeof r); r.rng = &rng; r.st.a = NULL;
    #define QT_BAIL(...) do { o->n = 0; q_out(o, __VA_ARGS__); goto done; } while (0)
    if (!prog || !prog[strspn(prog, " \t\r\n;")]) QT_BAIL("error: missing circuit (the instructions, for example \"h 0; cx 0 1; measure 0 1\")");
    if (noise && noise[0]) { qcx k[4][4]; if (!qs_kraus(noise, 0.1, k)) QT_BAIL("error: unknown noise \"%.20s\" (bitflip, phaseflip, bitphaseflip, depolarize, ampdamp, phasedamp)", noise); r.noise = noise; r.noise_p = qt_num(js, end, "p", 0.01); }
    /* passada a seco: sintaxe, maior qubit usado, se ha medida ou ruido */
    int n = (int)ct_int(js, end, "qubits", 0);
    {   int maxq = -1; const char *p = prog;                     /* maior indice de qubit: numeros fora de parenteses */
        int depth = 0;
        for (; *p; p++) {
            if (*p == '(') depth++; else if (*p == ')') depth--;
            else if (!depth && isdigit((unsigned char)*p) && (p == prog || !isalnum((unsigned char)p[-1]) || p[-1] == 'q')) { const int v = atoi(p); if (v > maxq && v < 64) maxq = v; while (isdigit((unsigned char)p[1])) p++; }
        }
        if (n <= 0) n = maxq + 1;
        if (n <= 0) n = 1;
    }
    if (n > (dm ? QS_MAX_DM : QS_MAX_SV)) QT_BAIL("error: %d qubits is above the limit of this simulator (%d in %s mode); the memory doubles with every qubit", n, dm ? QS_MAX_DM : QS_MAX_SV, dm ? "density" : "statevector");
    r.st.n = n; r.st.dm = dm;
    if (!qr_run(&r, prog, 1)) QT_BAIL("error: %.380s", r.err);
    if (r.noise && r.noise_p > 0) r.stochastic = 1;
    const int stochastic = r.stochastic, ngates = r.ngates; const double work = (double)((size_t)1 << (dm ? 2 * n : n)) * (ngates + 1);
    if (shots < 0) shots = 0;
    if (shots > 1000000) shots = 1000000;
    const int rerun = !dm && stochastic && shots > 1;
    if (work * (rerun ? (double)shots : 1) > 6e9) QT_BAIL("error: too much work for this machine (%d qubits, %d gates, %lld shots): lower the qubits or the shots", n, ngates, shots);
    if (!qs_init(&r.st, n, dm)) QT_BAIL("error: not enough memory for %d qubits", n);
    r.stochastic = 0; r.ngates = 0;
    if (!qr_run(&r, prog, 0)) QT_BAIL("error: %.380s", r.err);
    q_out(o, "[SIMULATION on a classical computer, %s, %d qubit%s, %d gate%s; kets are written |q%d ... q0>]\n", dm ? "density matrix" : "state vector", n, n == 1 ? "" : "s", ngates, ngates == 1 ? "" : "s", n - 1);
    char b[80], f[64]; const size_t N = (size_t)1 << n;
    if (!dm) {
        q_out(o, "%s (nonzero amplitudes):\n", stochastic ? "state after one run, random outcomes included" : "final state"); int shown = 0;
        for (size_t i = 0; i < N && shown < 32; i++) { if (q_abs2(r.st.a[i]) < 1e-18) continue; qs_bits(b, i, n); q_fmt(f, sizeof f, r.st.a[i]); q_out(o, "  |%s> %s   p = %.8g\n", b, f, q_abs2(r.st.a[i])); shown++; }
        if (shown == 32) q_out(o, "  ... (first 32 shown)\n");
    } else {
        double pur = 0; for (size_t i = 0; i < r.st.dim; i++) pur += q_abs2(r.st.a[i]);
        q_out(o, "final mixed state: purity tr(rho^2) = %.8g; probabilities of the basis states:\n", pur); int shown = 0;
        for (size_t i = 0; i < N && shown < 32; i++) { const double p = qs_prob_of(&r.st, i); if (p < 1e-12) continue; qs_bits(b, i, n); q_out(o, "  |%s> p = %.8g\n", b, p); shown++; }
        if (n <= 2) { QMat rho = qm_new((int)N, (int)N); for (size_t i = 0; i < N; i++) for (size_t j = 0; j < N; j++) QM(rho, i, j) = r.st.a[i | (j << n)]; q_out(o, "rho =\n"); q_out_mat(o, &rho); q_out(o, "\n"); qm_free(&rho); }
    }
    {   int any = 0;
        for (int i = 0; i < 64; i++) if (r.cset[i]) { if (!any) q_out(o, dm ? "measured qubits (not selected: the state is the average over outcomes), P(1):" : "measured bits (this run):"); any = 1; if (dm) q_out(o, " c%d=%.6g", i, r.cp1[i]); else q_out(o, " c%d=%d", i, r.cbit[i]); }
        if (any) q_out(o, "\n");
    }
    if (obs && obs[0]) {
        if ((int)strlen(obs) != n || strspn(obs, "IXYZixyz") != (size_t)n) q_out(o, "observable: needs %d letters from I X Y Z (the first letter is qubit %d)\n", n, n - 1);
        else q_out(o, "<%s> = %.10g\n", obs, qs_expect_pauli(&r.st, obs));
    }
    if (ent && ent[0]) {
        int keep[8], k = 0, bad = 0;
        for (const char *p = ent; *p && k < 8; ) { while (*p && !isdigit((unsigned char)*p)) p++; if (!*p) break; const int v = atoi(p); while (isdigit((unsigned char)*p)) p++; if (v >= n) bad = 1; else keep[k++] = v; }
        if (bad || !k) q_out(o, "entropy_of: give up to 8 qubit numbers below %d, for example 0,1\n", n);
        else {
            QMat rho = qs_reduced(&r.st, keep, k);
            q_out(o, "reduced state of qubit%s %s: von Neumann entropy %.8g bits, purity %.8g", k == 1 ? "" : "s", ent, qm_entropy(&rho), qm_purity(&rho));
            if (k == 2) q_out(o, ", concurrence %.8g", qm_concurrence(&rho));
            q_out(o, "%s\n", dm ? "" : " (for a pure total state the entropy is the entanglement with the other qubits)");
            qm_free(&rho);
        }
    }
    if (shots > 0) {
        /* contagens: do registrador classico se houve medida, senao de todos os qubits */
        int keyb[24], nk = 0; for (int i = 0; i < 64 && nk < 24; i++) if (r.cset[i]) keyb[nk++] = i;
        const int use_c = nk > 0 && !dm; const int kb = use_c ? nk : n; const size_t K = (size_t)1 << kb;
        long long *cnt = calloc(K, 2 * sizeof(long long));
        for (size_t i = 0; i < K; i++) cnt[2 * i] = (long long)i;
        if (rerun) {
            for (long long sh = 0; sh < shots; sh++) {
                QRun r2; memset(&r2, 0, sizeof r2); r2.rng = &rng; r2.noise = r.noise; r2.noise_p = r.noise_p;
                qs_init(&r2.st, n, 0); qr_run(&r2, prog, 0);
                size_t key = 0;
                if (use_c) { for (int i = 0; i < nk; i++) if (r2.cbit[keyb[i]]) key |= (size_t)1 << i; } else key = qs_sample(&r2.st, &rng);
                cnt[2 * key + 1]++; qs_free(&r2.st);
            }
        } else for (long long sh = 0; sh < shots; sh++) cnt[2 * qs_sample(&r.st, &rng) + 1]++;
        qsort(cnt, K, 2 * sizeof(long long), qt_cmp_count);
        q_out(o, "counts over %lld shots (seed %llu%s):", shots, (unsigned long long)seed, use_c ? "; bits are the measured classical bits, highest index first" : "");
        for (size_t i = 0; i < K && i < 32 && cnt[2 * i + 1] > 0; i++) { qs_bits(b, (size_t)cnt[2 * i], kb); q_out(o, " %s: %lld", b, cnt[2 * i + 1]); }
        q_out(o, "\n");
        free(cnt);
    }
done:
    #undef QT_BAIL
    qs_free(&r.st); free(prog); free(mode); free(noise); free(obs); free(ent);
}
static void qt_selftest_quantum(QOut *o);
static void ct_quantum(const char *js, const char *end, char *out, size_t cap) {
    out[0] = 0;
    if (!qt_enabled(out, cap)) return;
    char *op = ct_str(js, end, "op"), err[200] = ""; QOut o = {out, 0, cap}; int ok = 1;
    QRng rng; uint64_t seed; qt_rng(js, end, &rng, &seed);
    if (!op || !op[0]) { snprintf(out, cap, "error: missing op (circuit, deutsch_jozsa, bernstein_vazirani, simon, grover, qft, phase_estimation, shor, teleport, superdense, error_correction, qkd, selftest)"); free(op); return; }
    if (!strcmp(op, "circuit")) qt_circuit(js, end, &o);
    else if (!strcmp(op, "selftest")) qt_selftest_quantum(&o);
    else if (!strcmp(op, "deutsch_jozsa")) {
        int n = (int)ct_int(js, end, "n", 0); char *orc = ct_str(js, end, "oracle");
        if (!orc || !orc[0]) { ok = 0; snprintf(err, sizeof err, "missing oracle: a truth table with 2^n characters 0/1, or constant0, constant1, balanced"); }
        else {
            const int named = !strcmp(orc, "constant0") || !strcmp(orc, "constant1") || !strcmp(orc, "balanced");
            if (n <= 0 && !named) { const size_t l = strlen(orc); while (((size_t)1 << n) < l) n++; }
            if (n <= 0) n = 3;
            if (named && n <= 20) { const size_t N = (size_t)1 << n; char *tt = malloc(N + 1); for (size_t x = 0; x < N; x++) tt[x] = orc[0] == 'b' ? (char)('0' + (__builtin_popcountll(x) & 1)) : orc[8]; tt[N] = 0; free(orc); orc = tt; }
            ok = qa_deutsch_jozsa(n, orc, &o, err);
        }
        free(orc);
    } else if (!strcmp(op, "bernstein_vazirani") || !strcmp(op, "simon")) {
        char *s = ct_str(js, end, "secret");
        if (!s) { ok = 0; snprintf(err, sizeof err, "missing secret (a bit string such as 1011)"); }
        else ok = op[0] == 'b' ? qa_bernstein_vazirani(s, &o, err) : qa_simon(s, &rng, &o, err);
        free(s);
    } else if (!strcmp(op, "grover")) {
        int n = (int)ct_int(js, end, "n", 0); char *mk = qt_str(js, end, "marked"); size_t marked[64]; int nm = 0, maxlen = 0;
        for (const char *p = mk ? mk : ""; *p && nm < 64; ) {
            while (*p && !isalnum((unsigned char)*p)) p++;
            if (!*p) break;
            const size_t l = strspn(p, "0123456789"); char tok[40]; snprintf(tok, sizeof tok, "%.*s", (int)(l < 39 ? l : 39), p);
            /* texto so de 0 e 1 com mais de um digito e lido como binario */
            if (l > 1 && strspn(tok, "01") == l) { marked[nm++] = (size_t)strtoull(tok, NULL, 2); if ((int)l > maxlen) maxlen = (int)l; }
            else if (l) marked[nm++] = (size_t)strtoull(tok, NULL, 10);
            p += l ? l : 1;
        }
        if (n <= 0) n = maxlen;
        if (n <= 0) { ok = 0; snprintf(err, sizeof err, "missing n (number of qubits) and marked (states to find, for example \"101\")"); }
        else ok = qa_grover(n, marked, nm, (int)ct_int(js, end, "iterations", 0), &o, err);
        free(mk);
    } else if (!strcmp(op, "qft")) {
        QMat st; if (!qt_mat(js, end, "state", &st, out, cap)) { free(op); return; }
        ok = qa_qft(&st, ct_bool(js, end, "inverse"), &o, err); qm_free(&st);
    } else if (!strcmp(op, "phase_estimation")) {
        QMat u, st;
        if (!qt_mat(js, end, "unitary", &u, out, cap)) { free(op); return; }
        if (ct_has(js, end, "state")) { if (!qt_mat(js, end, "state", &st, out, cap)) { qm_free(&u); free(op); return; } }
        else {                                                    /* sem estado: o autovetor de maior indice (para diag(1, e^{i f}) e |1>) */
            st = qm_new(u.r > 0 ? u.r : 1, 1); st.a[st.r - 1] = 1;
        }
        ok = qa_phase_estimation(&u, &st, (int)ct_int(js, end, "precision", 6), &o, err); qm_free(&u); qm_free(&st);
    } else if (!strcmp(op, "shor")) ok = qa_shor((uint64_t)ct_int(js, end, "N", 15), (uint64_t)ct_int(js, end, "a", 0), (int)ct_int(js, end, "shots", 0), &rng, &o, err);
    else if (!strcmp(op, "teleport")) ok = qa_teleport(qt_num(js, end, "theta", Q_PI / 3), qt_num(js, end, "phi", Q_PI / 5), qt_num(js, end, "p", 0), &o, err);
    else if (!strcmp(op, "superdense")) { char *b = ct_str(js, end, "bits"); ok = qa_superdense(b ? b : "", &o, err); free(b); }
    else if (!strcmp(op, "error_correction")) {
        char *code = ct_str(js, end, "code"), *e = ct_str(js, end, "error");
        ok = qa_error_correction(code ? code : "", e, qt_num(js, end, "p", 0), (int)ct_int(js, end, "shots", 0), qt_num(js, end, "theta", Q_PI / 3), qt_num(js, end, "phi", Q_PI / 5), &rng, &o, err);
        free(code); free(e);
    } else if (!strcmp(op, "qkd")) {
        char *pr = ct_str(js, end, "protocol");
        QkdArgs g = {pr && pr[0] ? pr : "bb84", (int)ct_int(js, end, "n", 8192), qt_num(js, end, "eve", 0), qt_num(js, end, "noise", 0), qt_num(js, end, "loss", 0), qt_num(js, end, "sample", 0.15), &rng};
        ok = qkd_run(&g, &o, err);
        if (ok) q_out(&o, "seed %llu\n", (unsigned long long)seed);
        free(pr);
    } else { ok = 0; snprintf(err, sizeof err, "unknown op \"%.30s\" (circuit, deutsch_jozsa, bernstein_vazirani, simon, grover, qft, phase_estimation, shor, teleport, superdense, error_correction, qkd, selftest)", op); }
    if (!ok) snprintf(out, cap, "error: %s", err);
    free(op);
}

/* ================= QuantumPhysics ================= */
static const char CT_QUANTUMPHYSICS_DESC[] =
    "Quantum physics and quantum mathematics, computed numerically on this machine (ordinary numerical computing, no quantum hardware). "
    "op=eval evaluates an expression whose values are complex matrices: + - * / ^, literals [[a,b],[c,d]] and [a,b] (column vector), 2i, pi, e, i, "
    "named operators I X Y Z H S T Sp Sm CNOT CZ SWAP ket0 ket1 ketp ketm, and functions dag tr det inv norm comm(A,B) acomm(A,B) kron(A,B,...) proj(v) expect(A,v) exp(A) sqrt sin cos log abs conj re im, "
    "id(n) a(n) adag(n) num(n) (truncated oscillator), jx(j) jy(j) jz(j) (angular momentum, hbar = 1); example: comm(X,Y) - 2*i*Z. "
    "op=eigen gives the eigenvalues and eigenvectors of a Hermitian matrix. op=evolve applies exp(-i H t / hbar) to psi0 at the given times and reports an observable. "
    "op=schrodinger solves the time-independent equation in one dimension for a potential written as an expression in x (or harmonic, infinite_well) and lists the energy levels. "
    "op=wavepacket evolves a Gaussian packet in time (Crank-Nicolson) and reports position, width and transmission. "
    "op=system gives closed-form results: hydrogen, harmonic, well, barrier, debroglie, photon, rabi, compton, blackbody, uncertainty, larmor (params as key=value). "
    "op=constants lists physical constants (CODATA 2022). op=selftest checks everything against known analytic results.";
static const char CT_QUANTUMPHYSICS_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"eval, eigen, evolve, schrodinger, wavepacket, system, constants or selftest\"}, "
    "\"expr\": {\"type\": \"string\", \"description\": \"eval: the expression, for example comm(jx(1), jy(1)) - i*jz(1)\"}, "
    "\"matrix\": {\"type\": \"string\", \"description\": \"eigen: Hermitian matrix as an expression, for example [[2,1-i],[1+i,3]] or kron(Z,Z) + 0.5*kron(X,I)\"}, "
    "\"H\": {\"type\": \"string\", \"description\": \"evolve: the Hamiltonian as a matrix expression\"}, "
    "\"psi0\": {\"type\": \"string\", \"description\": \"evolve: the initial state, a column vector expression such as [1,0] or ket0\"}, "
    "\"times\": {\"type\": \"string\", \"description\": \"evolve: the times, separated by commas (expressions allowed: 0, pi/2, pi)\"}, "
    "\"observable\": {\"type\": \"string\", \"description\": \"evolve: optional matrix expression whose expectation value is reported at each time\"}, "
    "\"hbar\": {\"type\": \"string\", \"description\": \"evolve, schrodinger, wavepacket: value of hbar in your units (default 1)\"}, "
    "\"mass\": {\"type\": \"string\", \"description\": \"schrodinger, wavepacket: particle mass in your units (default 1)\"}, "
    "\"potential\": {\"type\": \"string\", \"description\": \"schrodinger, wavepacket: V(x) as an expression in x, for example 0.5*x^2, 5*step(x)*step(1-x), (x^2-4)^2/8; or harmonic, infinite_well, free\"}, "
    "\"xmin\": {\"type\": \"number\", \"description\": \"Left end of the grid (default -10)\"}, "
    "\"xmax\": {\"type\": \"number\", \"description\": \"Right end of the grid (default 10)\"}, "
    "\"points\": {\"type\": \"integer\", \"description\": \"Number of grid points (default 2000, at most 20000)\"}, "
    "\"levels\": {\"type\": \"integer\", \"description\": \"schrodinger: how many energy levels to list (default 5)\"}, "
    "\"x0\": {\"type\": \"number\", \"description\": \"wavepacket: initial centre (default -5)\"}, "
    "\"sigma\": {\"type\": \"number\", \"description\": \"wavepacket: initial width sigma0 of |psi|^2 (default 1)\"}, "
    "\"k0\": {\"type\": \"number\", \"description\": \"wavepacket: initial wave number, momentum = hbar k0 (default 2)\"}, "
    "\"t\": {\"type\": \"number\", \"description\": \"wavepacket: total time (default 2)\"}, "
    "\"steps\": {\"type\": \"integer\", \"description\": \"wavepacket: number of time steps (default 2000)\"}, "
    "\"split\": {\"type\": \"number\", \"description\": \"wavepacket: position that separates transmitted (x > split) from reflected (default 0)\"}, "
    "\"system\": {\"type\": \"string\", \"description\": \"system: hydrogen, harmonic, well, barrier, debroglie, photon, rabi, compton, blackbody, uncertainty or larmor\"}, "
    "\"params\": {\"type\": \"string\", \"description\": \"system: key=value pairs separated by commas, for example Z=1, n1=2, n2=3 (hydrogen) or E=1, V0=2, a=0.5 (barrier, eV and nm)\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"constants: symbol or part of the name (hbar, electron, all)\"}";
static const char CT_QUANTUMPHYSICS_REQ[] = "\"op\"";
static void qt_selftest_physics(QOut *o);
static void ct_quantumphysics(const char *js, const char *end, char *out, size_t cap) {
    out[0] = 0;
    if (!qt_enabled(out, cap)) return;
    char *op = ct_str(js, end, "op"), err[200] = ""; QOut o = {out, 0, cap}; int ok = 1;
    const double hbar = qt_num(js, end, "hbar", 1), mass = qt_num(js, end, "mass", 1);
    if (!op || !op[0]) { snprintf(out, cap, "error: missing op (eval, eigen, evolve, schrodinger, wavepacket, system, constants, selftest)"); free(op); return; }
    if (!(hbar > 0) || !(mass > 0)) { snprintf(out, cap, "error: hbar and mass must be positive"); free(op); return; }
    if (!strcmp(op, "constants")) { char *nm = ct_str(js, end, "name"); qp_constants(nm ? nm : "all", &o); free(nm); }
    else if (!strcmp(op, "selftest")) qt_selftest_physics(&o);
    else if (!strcmp(op, "eval")) {
        QMat m; if (!qt_mat(js, end, "expr", &m, out, cap)) { free(op); return; }
        if ((size_t)m.r * (size_t)m.c > 1024) { char f[64]; q_fmt(f, sizeof f, qm_trace(&m)); q_out(&o, "%dx%d matrix (too large to print); norm %.10g, trace %s", m.r, m.c, qm_fnorm(&m), f); }
        else q_out_mat(&o, &m);
        if (m.r == m.c && m.r > 1 && m.r <= 64) q_out(&o, "\n[%dx%d: %s, %s]", m.r, m.c, qm_herm_dev(&m) < 1e-10 * (qm_fnorm(&m) + 1) ? "Hermitian" : "not Hermitian", qm_unit_dev(&m) < 1e-10 ? "unitary" : "not unitary");
        qm_free(&m);
    } else if (!strcmp(op, "eigen")) {
        QMat m; if (!qt_mat(js, end, "matrix", &m, out, cap)) { free(op); return; }
        if (m.r != m.c || m.r > 512) { ok = 0; snprintf(err, sizeof err, "eigen needs a square matrix up to 512x512"); }
        else if (qm_herm_dev(&m) > 1e-9 * (qm_fnorm(&m) + 1)) { ok = 0; snprintf(err, sizeof err, "the matrix is not Hermitian (|A - A^dag| = %.3g); eigen handles Hermitian matrices (observables)", qm_herm_dev(&m)); }
        else {
            double *w = malloc(sizeof(double) * (size_t)m.r); QMat v; qm_eigh(&m, w, &v);
            q_out(&o, "eigenvalues (ascending):"); for (int i = 0; i < m.r && i < 64; i++) q_out(&o, " %.12g", w[i]);
            q_out(&o, "\n");
            if (m.r <= 16) for (int k = 0; k < m.r; k++) {
                /* fase fixada: o primeiro componente nao nulo fica real positivo */
                qcx ph = 1; for (int i = 0; i < m.r; i++) if (q_abs(QM(v, i, k)) > 1e-9) { ph = q_conj(QM(v, i, k)) / q_abs(QM(v, i, k)); break; }
                q_out(&o, "  %.12g: [", w[k]);
                for (int i = 0; i < m.r; i++) { char f[64]; q_fmt(f, sizeof f, QM(v, i, k) * ph); q_out(&o, "%s%s", i ? ", " : "", f); }
                q_out(&o, "]\n");
            }
            free(w); qm_free(&v);
        }
        qm_free(&m);
    } else if (!strcmp(op, "evolve")) {
        QMat h, p0, ob; int hob = 0; double times[64]; int nt = 0;
        if (!qt_mat(js, end, "H", &h, out, cap)) { free(op); return; }
        if (!qt_mat(js, end, "psi0", &p0, out, cap)) { qm_free(&h); free(op); return; }
        if (ct_has(js, end, "observable")) { if (!qt_mat(js, end, "observable", &ob, out, cap)) { qm_free(&h); qm_free(&p0); free(op); return; } hob = 1; }
        char *ts = qt_str(js, end, "times");
        if (ts) { char *p = ts; while (*p == '[' || *p == ' ') p++; for (char *t = strtok(p, ",]"); t && nt < 64; t = strtok(NULL, ",]")) { int k; const double v = q_eval_real(t, &k); if (k) times[nt++] = v; } }
        if (!nt) { times[0] = 1; nt = 1; }
        ok = qp_evolve(&h, &p0, times, nt, hob ? &ob : NULL, hbar, &o, err);
        free(ts); qm_free(&h); qm_free(&p0); if (hob) qm_free(&ob);
    } else if (!strcmp(op, "schrodinger") || !strcmp(op, "wavepacket")) {
        char *pot = ct_str(js, end, "potential");
        const double xmin = qt_num(js, end, "xmin", -10), xmax = qt_num(js, end, "xmax", 10); const int n = (int)ct_int(js, end, "points", 2000);
        if (op[0] == 's') ok = qp_schrodinger(pot && pot[0] ? pot : "harmonic", xmin, xmax, n, (int)ct_int(js, end, "levels", 5), hbar, mass, &o, err);
        else ok = qp_wavepacket(pot, xmin, xmax, n, qt_num(js, end, "x0", -5), qt_num(js, end, "sigma", 1), qt_num(js, end, "k0", 2), qt_num(js, end, "t", 2), (int)ct_int(js, end, "steps", 2000), qt_num(js, end, "split", 0), hbar, mass, &o, err);
        free(pot);
    } else if (!strcmp(op, "system")) {
        char *sy = ct_str(js, end, "system"), *pa = ct_str(js, end, "params");
        ok = qp_system(sy ? sy : "", pa, &o, err);
        free(sy); free(pa);
    } else { ok = 0; snprintf(err, sizeof err, "unknown op \"%.30s\" (eval, eigen, evolve, schrodinger, wavepacket, system, constants, selftest)", op); }
    if (!ok) snprintf(out, cap, "error: %s", err);
    free(op);
}

/* ================= PostQuantum ================= */
static const char CT_POSTQUANTUM_DESC[] =
    "Post-quantum cryptography implemented in this program: ML-KEM (FIPS 203) key encapsulation, ML-DSA (FIPS 204) and SLH-DSA (FIPS 205) signatures. "
    "These are real algorithms that run on ordinary computers and resist known quantum attacks; the code matches the official NIST test vectors but has NOT been audited and is not constant-time, so do not protect valuable secrets with it. "
    "Algorithms: ML-KEM-512, ML-KEM-768, ML-KEM-1024; ML-DSA-44, ML-DSA-65, ML-DSA-87; SLH-DSA-SHAKE-128s/128f/192s/192f/256s/256f and SLH-DSA-SHA2-128s/128f/192s/192f/256s/256f (s = small signature, slow to sign; f = fast). "
    "op=keygen makes a key pair; op=encaps (public_key) gives a ciphertext and a shared secret; op=decaps (secret_key, ciphertext) recovers the shared secret; "
    "op=sign (secret_key, message) and op=verify (public_key, message, signature), with optional context and prehash; op=info lists sizes; op=selftest runs known-answer checks. "
    "Keys, ciphertexts and signatures are hexadecimal text, or file:PATH to read raw bytes from a file. With out=PREFIX the results are written to PREFIX.pub, PREFIX.key (mode 600), PREFIX.ct, PREFIX.sig instead of printed; use it for anything large and for secret keys.";
static const char CT_POSTQUANTUM_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"keygen, encaps, decaps, sign, verify, info or selftest\"}, "
    "\"algorithm\": {\"type\": \"string\", \"description\": \"For example ML-KEM-768, ML-DSA-65, SLH-DSA-SHAKE-128f\"}, "
    "\"public_key\": {\"type\": \"string\", \"description\": \"Public (encapsulation or verification) key: hex, or file:PATH\"}, "
    "\"secret_key\": {\"type\": \"string\", \"description\": \"Secret (decapsulation or signing) key: hex, or file:PATH\"}, "
    "\"ciphertext\": {\"type\": \"string\", \"description\": \"decaps: the ciphertext: hex, or file:PATH\"}, "
    "\"signature\": {\"type\": \"string\", \"description\": \"verify: the signature: hex, or file:PATH\"}, "
    "\"message\": {\"type\": \"string\", \"description\": \"sign, verify: the message as text (UTF-8), or file:PATH for the bytes of a file\"}, "
    "\"message_hex\": {\"type\": \"string\", \"description\": \"sign, verify: the message as hex bytes, instead of message\"}, "
    "\"context\": {\"type\": \"string\", \"description\": \"sign, verify: optional context string (up to 255 bytes), must be the same on both sides\"}, "
    "\"prehash\": {\"type\": \"string\", \"description\": \"sign, verify: optional pre-hash variant (HashML-DSA, HashSLH-DSA): SHA2-256, SHA2-512, SHA3-256, SHA3-512, SHAKE-128, SHAKE-256, ...\"}, "
    "\"deterministic\": {\"type\": \"boolean\", \"description\": \"sign: no fresh randomness, the same message gives the same signature (default: hedged with system randomness)\"}, "
    "\"seed\": {\"type\": \"string\", \"description\": \"keygen: optional hex seed for a repeatable key (64 bytes ML-KEM, 32 bytes ML-DSA, 3n bytes SLH-DSA); testing only\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Path prefix: write the results to files instead of printing them\"}";
static const char CT_POSTQUANTUM_REQ[] = "\"op\"";
static const char QT_PQ_WARN[] = "[post-quantum cryptography: checked against the official NIST vectors, NOT audited, not constant-time]\n";

/* bytes de um argumento: hex (espacos e 0x ignorados) ou file:CAMINHO; NULL se faltar ou for invalido (mensagem em err) */
static unsigned char *qt_bytes(const char *js, const char *end, const char *key, size_t *n, char *err) {
    char *s = ct_str(js, end, key); *n = 0;
    if (!s) { snprintf(err, 200, "missing %s (hex text, or file:PATH)", key); return NULL; }
    if (!strncmp(s, "file:", 5)) {
        FILE *f = fopen(s + 5, "rb");
        if (!f) { snprintf(err, 200, "%s: cannot open %.120s", key, s + 5); free(s); return NULL; }
        fseek(f, 0, SEEK_END); const long sz = ftell(f); fseek(f, 0, SEEK_SET);
        if (sz < 0 || sz > 64 * 1024 * 1024) { fclose(f); snprintf(err, 200, "%s: file too large", key); free(s); return NULL; }
        unsigned char *b = malloc((size_t)sz + 1); *n = fread(b, 1, (size_t)sz, f); fclose(f); free(s);
        return b;
    }
    unsigned char *b = malloc(strlen(s) / 2 + 1); int hi = -1; const char *p = s;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    for (; *p; p++) {
        if (isspace((unsigned char)*p) || *p == ':') continue;
        const int v = isdigit((unsigned char)*p) ? *p - '0' : (*p >= 'a' && *p <= 'f') ? *p - 'a' + 10 : (*p >= 'A' && *p <= 'F') ? *p - 'A' + 10 : -1;
        if (v < 0) { snprintf(err, 200, "%s is not hexadecimal (to read a file write file:PATH)", key); free(b); free(s); return NULL; }
        if (hi < 0) hi = v; else { b[(*n)++] = (unsigned char)(hi << 4 | v); hi = -1; }
    }
    free(s);
    if (hi >= 0) { snprintf(err, 200, "%s has an odd number of hex digits", key); free(b); return NULL; }
    return b;
}
/* entrega um resultado: grava em <out><ext> ou imprime em hex */
static void qt_emit(QOut *o, const char *label, const unsigned char *b, size_t n, const char *outp, const char *ext, int secret) {
    if (outp && outp[0]) {
        char path[4200]; snprintf(path, sizeof path, "%s%s", outp, ext);
        FILE *f = fopen(path, "wb");
        if (!f) { q_out(o, "%s: cannot write %s\n", label, path); return; }
#ifndef _WIN32
        if (secret) chmod(path, 0600);
#endif
        fwrite(b, 1, n, f); fclose(f);
        q_out(o, "%s: %zu bytes written to %s\n", label, n, path);
        return;
    }
    if (2 * n + 200 > o->cap - o->n) { q_out(o, "%s: %zu bytes, too large to print here; call again with out=<path prefix> to write it to a file\n", label, n); return; }
    q_out(o, "%s (%zu bytes): ", label, n);
    for (size_t i = 0; i < n; i++) q_out(o, "%02x", b[i]);
    q_out(o, "\n");
    (void)secret;
}
static void qt_pq_info(QOut *o) {
    q_out(o, "%salgorithm              public key  secret key  ciphertext/signature  (bytes)\n", QT_PQ_WARN);
    static const int kl[3] = {512, 768, 1024}, dl[3] = {44, 65, 87};
    for (int i = 0; i < 3; i++) { MlkemP p = {0}; mlkem_params(kl[i], &p); q_out(o, "ML-KEM-%-4d            %-11zu %-11zu %zu (shared secret 32)\n", kl[i], mlkem_ek_len(&p), mlkem_dk_len(&p), mlkem_ct_len(&p)); }
    for (int i = 0; i < 3; i++) { MldsaP p = {0}; mldsa_params(dl[i], &p); q_out(o, "ML-DSA-%-4d            %-11zu %-11zu %zu\n", dl[i], mldsa_pk_len(&p), mldsa_sk_len(&p), mldsa_sig_len(&p)); }
    for (int i = 0; i < 12; i++) { const SlhP *p = &SLH_SETS[i]; q_out(o, "SLH-DSA-%-14s %-11d %-11d %zu\n", p->name, 2 * p->n, 4 * p->n, slh_sig_len(p)); }
    q_out(o, "ML-KEM: FIPS 203 (key encapsulation). ML-DSA: FIPS 204 (lattice signatures). SLH-DSA: FIPS 205 (hash-based signatures; s = small and slow to sign, f = fast).\n");
}
static void qt_selftest_pq(QOut *o);
static void ct_postquantum(const char *js, const char *end, char *out, size_t cap) {
    out[0] = 0;
    if (!qt_enabled(out, cap)) return;
    char *op = ct_str(js, end, "op"), *alg = ct_str(js, end, "algorithm"), *outp = ct_str(js, end, "out"), *ph = ct_str(js, end, "prehash"), *ctx = ct_str(js, end, "context"), err[200] = "";
    QOut o = {out, 0, cap}; MlkemP kp = {0}; MldsaP dp = {0}; const SlhP *sp = NULL; int kind = 0;
    unsigned char *pk = NULL, *sk = NULL, *ct = NULL, *sig = NULL, *msg = NULL, *seed = NULL, *r1 = NULL, *r2 = NULL; size_t pkn = 0, skn = 0, ctn = 0, sgn = 0, mn = 0, sdn = 0;
    #define PQ_FAIL(...) do { snprintf(err, sizeof err, __VA_ARGS__); goto fail; } while (0)
    if (!op || !op[0]) PQ_FAIL("missing op (keygen, encaps, decaps, sign, verify, info, selftest)");
    if (!strcmp(op, "info")) { qt_pq_info(&o); goto done; }
    if (!strcmp(op, "selftest")) { qt_selftest_pq(&o); goto done; }
    if (!alg || !alg[0]) PQ_FAIL("missing algorithm (for example ML-KEM-768, ML-DSA-65, SLH-DSA-SHAKE-128f; op=info lists them)");
    if (!strncasecmp(alg, "ML-KEM-", 7) && mlkem_params(atoi(alg + 7), &kp)) kind = 1;
    else if (!strncasecmp(alg, "ML-DSA-", 7) && mldsa_params(atoi(alg + 7), &dp)) kind = 2;
    else if ((sp = slh_params(alg)) != NULL) kind = 3;
    else PQ_FAIL("unknown algorithm \"%.40s\" (op=info lists them)", alg);
    const int is_sign = !strcmp(op, "sign"), is_verify = !strcmp(op, "verify");
    if (is_sign || is_verify) {
        if (kind == 1) PQ_FAIL("%s is a key-encapsulation algorithm: use encaps and decaps; signatures are ML-DSA and SLH-DSA", alg);
        if (ct_has(js, end, "message_hex")) { msg = qt_bytes(js, end, "message_hex", &mn, err); if (!msg) goto fail; }
        else {
            char *m = ct_str(js, end, "message");
            if (!m) PQ_FAIL("missing message (text), message_hex (hex bytes) or message as file:PATH");
            if (!strncmp(m, "file:", 5)) { free(m); msg = qt_bytes(js, end, "message", &mn, err); if (!msg) goto fail; }
            else { msg = (unsigned char *)m; mn = strlen(m); }
        }
        if (ctx && strlen(ctx) > 255) PQ_FAIL("context is longer than 255 bytes");
        if (ph && ph[0]) { unsigned char d[64], oid; if (!pq_hash_named(ph, (const unsigned char *)"", 0, d, &oid)) PQ_FAIL("unknown prehash \"%.20s\" (SHA2-224 SHA2-256 SHA2-384 SHA2-512 SHA2-512/224 SHA2-512/256 SHA3-224 SHA3-256 SHA3-384 SHA3-512 SHAKE-128 SHAKE-256)", ph); }
    }
    const unsigned char *cx = (const unsigned char *)(ctx ? ctx : ""); const size_t cxn = ctx ? strlen(ctx) : 0;
    q_out(&o, "%s", QT_PQ_WARN);
    if (!strcmp(op, "keygen")) {
        if (ct_has(js, end, "seed")) { seed = qt_bytes(js, end, "seed", &sdn, err); if (!seed) goto fail; }
        if (kind == 1) {
            r1 = malloc(mlkem_ek_len(&kp)); r2 = malloc(mlkem_dk_len(&kp));
            if (seed) { if (sdn != 64) PQ_FAIL("the ML-KEM seed is 64 bytes (d || z), got %zu", sdn); mlkem_keygen_internal(&kp, seed, seed + 32, r1, r2); }
            else if (!mlkem_keygen(&kp, r1, r2)) PQ_FAIL("no system randomness available");
            q_out(&o, "%s key pair\n", alg); qt_emit(&o, "public_key (encapsulation key)", r1, mlkem_ek_len(&kp), outp, ".pub", 0); qt_emit(&o, "secret_key (decapsulation key)", r2, mlkem_dk_len(&kp), outp, ".key", 1);
        } else if (kind == 2) {
            r1 = malloc(mldsa_pk_len(&dp)); r2 = malloc(mldsa_sk_len(&dp));
            if (seed) { if (sdn != 32) PQ_FAIL("the ML-DSA seed is 32 bytes, got %zu", sdn); mldsa_keygen_internal(&dp, seed, r1, r2); }
            else if (!mldsa_keygen(&dp, r1, r2)) PQ_FAIL("no system randomness available");
            q_out(&o, "%s key pair\n", alg); qt_emit(&o, "public_key", r1, mldsa_pk_len(&dp), outp, ".pub", 0); qt_emit(&o, "secret_key", r2, mldsa_sk_len(&dp), outp, ".key", 1);
        } else {
            const size_t n = (size_t)sp->n; r1 = malloc(2 * n); r2 = malloc(4 * n);
            if (seed) { if (sdn != 3 * n) PQ_FAIL("the SLH-DSA seed for this set is %zu bytes (SK.seed || SK.prf || PK.seed), got %zu", 3 * n, sdn); slh_keygen_internal(sp, seed, seed + n, seed + 2 * n, r2, r1); }
            else if (!slh_keygen(sp, r2, r1)) PQ_FAIL("no system randomness available");
            q_out(&o, "SLH-DSA-%s key pair\n", sp->name); qt_emit(&o, "public_key", r1, 2 * n, outp, ".pub", 0); qt_emit(&o, "secret_key", r2, 4 * n, outp, ".key", 1);
        }
        if (!outp || !outp[0]) q_out(&o, "the secret key was printed above: it is now in this conversation and its log; for a key you mean to keep, generate it again with out=<path prefix>\n");
    } else if (!strcmp(op, "encaps")) {
        if (kind != 1) PQ_FAIL("encaps needs an ML-KEM algorithm");
        pk = qt_bytes(js, end, "public_key", &pkn, err); if (!pk) goto fail;
        r1 = malloc(mlkem_ct_len(&kp)); r2 = malloc(32);
        if (!mlkem_ek_check(&kp, pk, pkn)) PQ_FAIL("the public key is not a valid %s encapsulation key (%zu bytes expected, got %zu, or a coefficient out of range)", alg, mlkem_ek_len(&kp), pkn);
        if (!mlkem_encaps(&kp, pk, pkn, r1, r2)) PQ_FAIL("no system randomness available");
        qt_emit(&o, "ciphertext", r1, mlkem_ct_len(&kp), outp, ".ct", 0); qt_emit(&o, "shared_secret", r2, 32, NULL, "", 1);
    } else if (!strcmp(op, "decaps")) {
        if (kind != 1) PQ_FAIL("decaps needs an ML-KEM algorithm");
        sk = qt_bytes(js, end, "secret_key", &skn, err); if (!sk) goto fail;
        ct = qt_bytes(js, end, "ciphertext", &ctn, err); if (!ct) goto fail;
        r2 = malloc(32);
        if (!mlkem_decaps(&kp, sk, skn, ct, ctn, r2)) PQ_FAIL("invalid input: the secret key must be %zu bytes with a consistent hash and the ciphertext %zu bytes (got %zu and %zu)", mlkem_dk_len(&kp), mlkem_ct_len(&kp), skn, ctn);
        qt_emit(&o, "shared_secret", r2, 32, NULL, "", 1);
        q_out(&o, "a ciphertext that was tampered with still gives a (different, pseudo-random) secret: that is the implicit rejection of ML-KEM\n");
    } else if (is_sign) {
        sk = qt_bytes(js, end, "secret_key", &skn, err); if (!sk) goto fail;
        const int det = ct_bool(js, end, "deterministic"); size_t sl;
        if (kind == 2) {
            if (skn != mldsa_sk_len(&dp)) PQ_FAIL("the %s secret key is %zu bytes, got %zu", alg, mldsa_sk_len(&dp), skn);
            sl = mldsa_sig_len(&dp); r1 = malloc(sl);
            if (!mldsa_sign(&dp, sk, msg, mn, cx, cxn, ph, det, r1)) PQ_FAIL("signing failed (no system randomness?)");
        } else {
            if (skn != (size_t)4 * sp->n) PQ_FAIL("the SLH-DSA-%s secret key is %d bytes, got %zu", sp->name, 4 * sp->n, skn);
            sl = slh_sig_len(sp); r1 = malloc(sl);
            if (!slh_sign(sp, sk, msg, mn, cx, cxn, ph, det, r1)) PQ_FAIL("signing failed (no system randomness?)");
        }
        q_out(&o, "%s signature over %zu message bytes%s%s%s\n", alg, mn, ph && ph[0] ? ", pre-hash " : "", ph && ph[0] ? ph : "", det ? ", deterministic" : ", hedged");
        qt_emit(&o, "signature", r1, sl, outp, ".sig", 0);
    } else if (is_verify) {
        pk = qt_bytes(js, end, "public_key", &pkn, err); if (!pk) goto fail;
        sig = qt_bytes(js, end, "signature", &sgn, err); if (!sig) goto fail;
        int v;
        if (kind == 2) { if (pkn != mldsa_pk_len(&dp)) PQ_FAIL("the %s public key is %zu bytes, got %zu", alg, mldsa_pk_len(&dp), pkn); v = mldsa_verify(&dp, pk, msg, mn, cx, cxn, ph, sig, sgn); }
        else { if (pkn != (size_t)2 * sp->n) PQ_FAIL("the SLH-DSA-%s public key is %d bytes, got %zu", sp->name, 2 * sp->n, pkn); v = slh_verify(sp, pk, msg, mn, cx, cxn, ph, sig, sgn); }
        q_out(&o, "%s\n", v ? "VALID: the signature matches this message, context and public key" : "INVALID: the signature does not match (wrong key, changed message or context, or damaged signature)");
    } else PQ_FAIL("unknown op \"%.30s\" (keygen, encaps, decaps, sign, verify, info, selftest)", op);
    goto done;
fail:
    snprintf(out, cap, "error: %s", err);
done:
    #undef PQ_FAIL
    free(op); free(alg); free(outp); free(ph); free(ctx); free(pk); free(sk); free(ct); free(sig); free(msg); free(seed); free(r1); free(r2);
}
