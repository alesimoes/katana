/* ---------- compute/qalgo.c: algoritmos quanticos sobre o simulador (compute/qsim.c) ----------
 * Deutsch-Jozsa, Bernstein-Vazirani, Simon, Grover, QFT, estimacao de fase, Shor (numeros pequenos), teleporte, codificacao
 * densa e correcao de erros. Tudo SIMULADO em vetor de estado ou matriz densidade: o resultado e o que um computador quantico
 * ideal daria, mas o custo aqui e exponencial no numero de qubits. Cada funcao escreve o relatorio em QOut e devolve 1,
 * ou devolve 0 com a mensagem em err (200 bytes). */

#define QA_FAIL(...) do { snprintf(err, 200, __VA_ARGS__); return 0; } while (0)
static const char QA_SIM[] = "[simulated on a classical state vector; a real quantum computer is not involved]\n";

/* Deutsch-Jozsa: tt = tabela-verdade de f com 2^n caracteres 0/1 (posicao x = f(x)). O oraculo de fase (-1)^f(x) equivale ao
 * oraculo com qubit auxiliar em |-> */
static int qa_deutsch_jozsa(int n, const char *tt, QOut *o, char *err) {
    const size_t N = (size_t)1 << n;
    if (n < 1 || n > 20) QA_FAIL("n must be from 1 to 20");
    if (strlen(tt) != N) QA_FAIL("the truth table needs 2^n = %zu characters (0 or 1), got %zu", N, strlen(tt));
    QState s; if (!qs_init(&s, n, 0)) QA_FAIL("out of memory");
    size_t ones = 0;
    for (int q = 0; q < n; q++) qs_g1(&s, "h", q);
    for (size_t x = 0; x < N; x++) if (tt[x] == '1') { s.a[x] = -s.a[x]; ones++; }
    for (int q = 0; q < n; q++) qs_g1(&s, "h", q);
    const double p0 = qs_prob_of(&s, 0);
    q_out(o, "%sDeutsch-Jozsa, n = %d (one oracle query; classically up to %zu queries)\n", QA_SIM, n, N / 2 + 1);
    q_out(o, "P(all zeros) = %.10g\n", p0);
    if (ones == 0 || ones == N) q_out(o, "f is constant (%c): the measurement gives all zeros with probability 1\n", ones ? '1' : '0');
    else if (ones == N / 2) q_out(o, "f is balanced: all zeros never appears (probability 0)\n");
    else q_out(o, "f is neither constant nor balanced (%zu ones of %zu), outside the promise: P(all zeros) = (1 - 2k/N)^2 = %.10g\n", ones, N, (1 - 2.0 * (double)ones / (double)N) * (1 - 2.0 * (double)ones / (double)N));
    qs_free(&s);
    return 1;
}
/* Bernstein-Vazirani: f(x) = s.x mod 2; uma consulta devolve s */
static int qa_bernstein_vazirani(const char *secret, QOut *o, char *err) {
    const int n = (int)strlen(secret);
    if (n < 1 || n > 20 || strspn(secret, "01") != (size_t)n) QA_FAIL("secret must be a bit string of 1 to 20 characters");
    QState s; if (!qs_init(&s, n, 0)) QA_FAIL("out of memory");
    size_t sv = 0; for (int i = 0; i < n; i++) if (secret[i] == '1') sv |= (size_t)1 << (n - 1 - i);
    for (int q = 0; q < n; q++) qs_g1(&s, "h", q);
    for (int q = 0; q < n; q++) if ((sv >> q) & 1) qs_g1(&s, "z", q);       /* oraculo de fase (-1)^(s.x) */
    for (int q = 0; q < n; q++) qs_g1(&s, "h", q);
    size_t best = 0; for (size_t i = 1; i < s.dim; i++) if (qs_prob_of(&s, i) > qs_prob_of(&s, best)) best = i;
    char b[32]; qs_bits(b, best, n);
    q_out(o, "%sBernstein-Vazirani, n = %d: measured %s with probability %.10g (secret %s, one query; classically n queries)\n", QA_SIM, n, b, qs_prob_of(&s, best), secret);
    qs_free(&s);
    return 1;
}
/* Simon: f(x) = f(x xor s). Cada rodada mede y com y.s = 0; n-1 equacoes independentes determinam s */
static int qa_simon(const char *secret, QRng *rng, QOut *o, char *err) {
    const int n = (int)strlen(secret);
    if (n < 2 || n > 10 || strspn(secret, "01") != (size_t)n) QA_FAIL("secret must be a bit string of 2 to 10 characters");
    size_t sv = 0; for (int i = 0; i < n; i++) if (secret[i] == '1') sv |= (size_t)1 << (n - 1 - i);
    if (!sv) QA_FAIL("secret must not be all zeros");
    const size_t N = (size_t)1 << n;
    QState s; if (!qs_init(&s, 2 * n, 0)) QA_FAIL("out of memory");
    s.a[0] = 0;
    for (size_t x = 0; x < N; x++) { const size_t fx = x < (x ^ sv) ? x : (x ^ sv); s.a[x | (fx << n)] = 1 / sqrt((double)N); }   /* soma |x>|f(x)> */
    for (int q = 0; q < n; q++) qs_g1(&s, "h", q);
    size_t eq[64]; int neq = 0, rounds = 0;
    q_out(o, "%sSimon, n = %d, hidden period s = %s\n", QA_SIM, n, secret);
    while (rounds < 60) {
        const size_t y = qs_sample(&s, rng) & (N - 1); rounds++;
        /* guarda y se for independente dos anteriores (eliminacao em GF(2)) */
        size_t v = y; for (int i = 0; i < neq; i++) { const size_t top = eq[i] & (~eq[i] + 1); if (v & top) v ^= eq[i]; }
        if (v) { eq[neq++] = v; for (int i = 0; i < neq - 1; i++) { const size_t top = v & (~v + 1); if (eq[i] & top) eq[i] ^= v; } }
        size_t cand = 0; int nc = 0;
        for (size_t c = 1; c < N; c++) { int ok = 1; for (int i = 0; i < neq && ok; i++) if (__builtin_popcountll(c & eq[i]) & 1) ok = 0; if (ok) { cand = c; nc++; } }
        if (nc == 1) {
            char b[32]; qs_bits(b, cand, n);
            q_out(o, "after %d quantum queries: %d independent equations y.s = 0, unique solution s = %s (%s)\n", rounds, neq, b, cand == sv ? "correct" : "WRONG");
            q_out(o, "classically about 2^(n/2) = %.0f queries are needed\n", pow(2, n / 2.0));
            qs_free(&s);
            return 1;
        }
    }
    qs_free(&s);
    QA_FAIL("Simon did not converge in 60 rounds");
}
/* Grover em nivel de porta: oraculo = X nos bits zero + Z multicontrolado; difusao = H X MCZ X H */
static int qa_grover(int n, const size_t *marked, int nm, int iters, QOut *o, char *err) {
    if (n < 2 || n > 16) QA_FAIL("n must be from 2 to 16");
    if (nm < 1) QA_FAIL("give at least one marked state");
    const size_t N = (size_t)1 << n;
    for (int i = 0; i < nm; i++) if (marked[i] >= N) QA_FAIL("marked state %zu does not fit in %d qubits", marked[i], n);
    const double theta = asin(sqrt((double)nm / (double)N));
    int opt = (int)floor(Q_PI / (4 * theta)); if (opt < 1) opt = 1;
    if (iters <= 0) iters = opt;
    if ((double)iters * (double)N * n * (nm + 1) > 4e9) QA_FAIL("too much work for this machine: lower n or iterations");
    QState s; if (!qs_init(&s, n, 0)) QA_FAIL("out of memory");
    int all[16]; for (int q = 0; q < n; q++) { all[q] = q; qs_g1(&s, "h", q); }
    q_out(o, "%sGrover search, n = %d qubits (N = %zu), %d marked, %d iteration%s (optimal %d)\n", QA_SIM, n, N, nm, iters, iters == 1 ? "" : "s", opt);
    for (int it = 1; it <= iters; it++) {
        for (int m = 0; m < nm; m++) {
            for (int q = 0; q < n; q++) if (!((marked[m] >> q) & 1)) qs_g1(&s, "x", q);
            qs_mcz(&s, all, n);
            for (int q = 0; q < n; q++) if (!((marked[m] >> q) & 1)) qs_g1(&s, "x", q);
        }
        for (int q = 0; q < n; q++) { qs_g1(&s, "h", q); qs_g1(&s, "x", q); }
        qs_mcz(&s, all, n);
        for (int q = 0; q < n; q++) { qs_g1(&s, "x", q); qs_g1(&s, "h", q); }
        if (it == iters || it <= 3 || it == opt) {
            double p = 0; for (int m = 0; m < nm; m++) p += qs_prob_of(&s, marked[m]);
            const double an = sin((2 * it + 1) * theta);
            q_out(o, "  iteration %d: P(marked) = %.10g (analytic sin^2((2k+1) theta) = %.10g)\n", it, p, an * an);
        }
    }
    q_out(o, "classical search needs about N/(2M) = %.0f queries on average; Grover used %d\n", (double)N / (2.0 * nm), iters);
    qs_free(&s);
    return 1;
}
/* QFT de um estado: amp = amplitudes (n = log2 do tamanho) */
static int qa_qft(const QMat *amp, int inverse, QOut *o, char *err) {
    int n = 0; while (((size_t)1 << n) < (size_t)amp->r) n++;
    if (amp->c != 1 || ((size_t)1 << n) != (size_t)amp->r || n < 1 || n > 16) QA_FAIL("the state must be a column vector with 2^n entries, n from 1 to 16");
    QState s; if (!qs_init(&s, n, 0)) QA_FAIL("out of memory");
    double nrm = qm_fnorm(amp); if (nrm == 0) { qs_free(&s); QA_FAIL("the state is zero"); }
    for (size_t i = 0; i < s.dim; i++) s.a[i] = amp->a[i] / nrm;
    qs_qft(&s, 0, n, inverse);
    q_out(o, "%s%s on %d qubit%s (%d Hadamards, %d controlled phases, %d swaps); output amplitudes:\n", QA_SIM, inverse ? "inverse QFT" : "QFT", n, n == 1 ? "" : "s", n, n * (n - 1) / 2, n / 2);
    char b[32], f[64]; int shown = 0;
    for (size_t i = 0; i < s.dim && shown < 64; i++) { if (q_abs2(s.a[i]) < 1e-20) continue; qs_bits(b, i, n); q_fmt(f, sizeof f, s.a[i]); q_out(o, "  |%s> %s\n", b, f); shown++; }
    if (shown == 64) q_out(o, "  ... (first 64 nonzero amplitudes shown)\n");
    qs_free(&s);
    return 1;
}
/* estimacao de fase: U (2^m x 2^m, unitaria) e um estado inicial (autovetor ou qualquer estado); t qubits de contagem */
static int qa_phase_estimation(const QMat *u, const QMat *psi, int t, QOut *o, char *err) {
    int m = 0; while ((1 << m) < u->r) m++;
    if (u->r != u->c || (1 << m) != u->r || m < 1 || m > 4) QA_FAIL("the unitary must be 2x2, 4x4, 8x8 or 16x16");
    if (qm_unit_dev(u) > 1e-8) QA_FAIL("the matrix is not unitary (|U^dag U - I| = %.3g)", qm_unit_dev(u));
    if (psi->c != 1 || psi->r != u->r) QA_FAIL("the state must be a column vector with %d entries", u->r);
    if (t < 1 || t + m > 20) QA_FAIL("precision (counting qubits) must be from 1 to %d", 20 - m);
    QState s; if (!qs_init(&s, t + m, 0)) QA_FAIL("out of memory");
    const double nrm = qm_fnorm(psi); if (nrm == 0) { qs_free(&s); QA_FAIL("the state is zero"); }
    s.a[0] = 0;
    for (int i = 0; i < u->r; i++) s.a[(size_t)i << t] = psi->a[i] / nrm;
    int tg[4]; for (int i = 0; i < m; i++) tg[i] = t + m - 1 - i;
    QMat up = qm_copy(u);
    for (int k = 0; k < t; k++) {
        qs_g1(&s, "h", k);
        qs_gate(&s, up.a, tg, m, &k, 1);                          /* U^(2^k) controlado pelo qubit k */
        QMat sq = qm_mul(&up, &up); qm_free(&up); up = sq;
    }
    qm_free(&up);
    qs_qft(&s, 0, t, 1);
    const size_t T = (size_t)1 << t; double *p = calloc(T, sizeof(double));
    for (size_t i = 0; i < s.dim; i++) p[i & (T - 1)] += q_abs2(s.a[i]);
    q_out(o, "%squantum phase estimation: %d counting qubits, %d target qubit%s; U|psi> = exp(2 pi i phase)|psi>\n", QA_SIM, t, m, m == 1 ? "" : "s");
    for (int shown = 0; shown < 6; shown++) {
        size_t best = 0; for (size_t i = 1; i < T; i++) if (p[i] > p[best]) best = i;
        if (p[best] < 1e-6) break;
        q_out(o, "  outcome %zu/%zu: phase = %.10g, probability %.6f\n", best, T, (double)best / (double)T, p[best]);
        p[best] = 0;
    }
    q_out(o, "resolution 1/2^%d = %.3g; a phase that is not a multiple of it spreads over neighbouring outcomes (the best one has probability >= 4/pi^2)\n", t, 1.0 / (double)T);
    free(p); qs_free(&s);
    return 1;
}
static uint64_t qa_gcd(uint64_t a, uint64_t b) { while (b) { const uint64_t t = a % b; a = b; b = t; } return a; }
static uint64_t qa_powmod(uint64_t b, uint64_t e, uint64_t m) { uint64_t r = 1; b %= m; while (e) { if (e & 1) r = r * b % m; b = b * b % m; e >>= 1; } return r; }
/* Shor: fatora N (impar, composto, nao potencia de primo) achando a ordem de a mod N.
 * Registrador de contagem com 2n qubits e de trabalho com n; a exponenciacao modular entra como a permutacao que ela e
 * (o estado soma_x |x>|a^x mod N> e montado direto), a QFT inversa e feita porta a porta e a medida e sorteada. */
static int qa_shor(uint64_t N, uint64_t a_in, int tries, QRng *rng, QOut *o, char *err) {
    if (N < 4 || N > 127) QA_FAIL("N must be from 4 to 127 (the simulation needs 3*bits(N) qubits)");
    q_out(o, "%sShor factoring of N = %llu\n", QA_SIM, (unsigned long long)N);
    if (N % 2 == 0) { q_out(o, "N is even: factors 2 x %llu (no quantum step needed)\n", (unsigned long long)(N / 2)); return 1; }
    { int prime = 1; for (uint64_t d = 3; d * d <= N; d += 2) if (N % d == 0) prime = 0; if (prime) { q_out(o, "N is prime: nothing to factor\n"); return 1; } }
    for (uint64_t b = 3; b * b <= N; b += 2) { uint64_t p = b * b; while (p < N) p *= b; if (p == N) { q_out(o, "N is a power of %llu: found classically (order finding needs N with two distinct prime factors)\n", (unsigned long long)b); return 1; } }
    int n = 0; while (((uint64_t)1 << n) < N) n++;
    const int t = 2 * n; const size_t T = (size_t)1 << t;
    q_out(o, "registers: %d counting qubits + %d work qubits = %d qubits (%zu amplitudes)\n", t, n, t + n, T << n);
    if (tries < 1) tries = 8;
    for (int attempt = 1; attempt <= tries; attempt++) {
        uint64_t a = a_in;
        if (a < 2 || a >= N || attempt > 1) a = 2 + q_rng_u64(rng) % (N - 3);
        if (attempt == 1 && a_in >= 2 && a_in < N) a = a_in;
        const uint64_t g = qa_gcd(a, N);
        if (g > 1) { q_out(o, "attempt %d: a = %llu shares the factor %llu with N (lucky guess, no quantum step): %llu = %llu x %llu\n", attempt, (unsigned long long)a, (unsigned long long)g, (unsigned long long)N, (unsigned long long)g, (unsigned long long)(N / g)); return 1; }
        QState s; if (!qs_init(&s, t + n, 0)) QA_FAIL("out of memory");
        s.a[0] = 0;
        { uint64_t v = 1; const double amp = 1 / sqrt((double)T); for (size_t x = 0; x < T; x++) { s.a[x | ((size_t)v << t)] = amp; v = v * a % N; } }
        qs_qft(&s, 0, t, 1);
        double *p = calloc(T, sizeof(double));
        for (size_t i = 0; i < s.dim; i++) p[i & (T - 1)] += q_abs2(s.a[i]);
        uint64_t r_true = 1; while (qa_powmod(a, r_true, N) != 1) r_true++;
        double r = q_rng_unit(rng), cum = 0; size_t y = 0;
        for (size_t i = 0; i < T; i++) { cum += p[i]; if (r < cum) { y = i; break; } }
        /* fracoes continuadas de y / 2^t: denominadores menores que N */
        uint64_t num = y, den = T, h0 = 0, h1 = 1, k0 = 1, k1 = 0, found = 0;
        while (den) {
            const uint64_t q = num / den, rem = num % den, h2 = q * h1 + h0, k2 = q * k1 + k0;
            if (k2 >= N) break;
            h0 = h1; h1 = h2; k0 = k1; k1 = k2; num = den; den = rem;
            /* o denominador pode ser um divisor do periodo: testa ele e poucos multiplos, sem procurar o periodo classicamente */
            for (uint64_t mult = 1; mult <= 4 && k1 * mult < N && !found; mult++) if (k1 > 1 && qa_powmod(a, k1 * mult, N) == 1) found = k1 * mult;
            if (found) break;
        }
        q_out(o, "attempt %d: a = %llu, measured y = %zu of %zu (probability %.4f), y/2^t = %.6f", attempt, (unsigned long long)a, y, T, p[y], (double)y / (double)T);
        free(p); qs_free(&s);
        if (!found) { q_out(o, " -> no period from the continued fraction, trying again\n"); continue; }
        q_out(o, " -> period r = %llu (true order %llu)\n", (unsigned long long)found, (unsigned long long)r_true);
        if (found & 1) { q_out(o, "  r is odd, trying another a\n"); continue; }
        const uint64_t hpow = qa_powmod(a, found / 2, N);
        if (hpow == N - 1) { q_out(o, "  a^(r/2) = -1 mod N, trying another a\n"); continue; }
        const uint64_t f1 = qa_gcd(hpow + 1, N), f2 = qa_gcd(hpow + N - 1, N);
        if (f1 > 1 && f1 < N) { q_out(o, "  gcd(a^(r/2) + 1, N) = %llu, gcd(a^(r/2) - 1, N) = %llu\nfactors: %llu = %llu x %llu\n", (unsigned long long)f1, (unsigned long long)f2, (unsigned long long)N, (unsigned long long)f1, (unsigned long long)(N / f1)); return 1; }
        if (f2 > 1 && f2 < N) { q_out(o, "factors: %llu = %llu x %llu\n", (unsigned long long)N, (unsigned long long)f2, (unsigned long long)(N / f2)); return 1; }
        q_out(o, "  only trivial factors, trying another a\n");
    }
    q_out(o, "no factor found in %d attempts (the algorithm is probabilistic; run again or raise tries)\n", tries);
    return 1;
}
/* teleporte de cos(theta/2)|0> + e^{i phi} sin(theta/2)|1> do qubit 0 para o 2, na matriz densidade.
 * noise_p: despolarizacao no qubit de Bob antes das correcoes; fidelidade esperada 1 - p/2 */
static int qa_teleport(double theta, double phi, double noise_p, QOut *o, char *err) {
    QRun r; memset(&r, 0, sizeof r);
    if (!qs_init(&r.st, 3, 1)) QA_FAIL("out of memory");
    char prog[400];
    snprintf(prog, sizeof prog, "u(%.17g,%.17g,0) 0; h 1; cx 1 2; depolarize(%.17g) 2; cx 0 1; h 0; measure 0; measure 1; if c1 x 2; if c0 z 2", theta, phi, noise_p);
    if (!qr_run(&r, prog, 0)) { snprintf(err, 200, "%.190s", r.err); qs_free(&r.st); return 0; }
    const int keep = 2; QMat rho = qs_reduced(&r.st, &keep, 1);
    const qcx a = cos(theta / 2), b = q_expi(phi) * sin(theta / 2);
    const qcx f = q_conj(a) * (QM(rho, 0, 0) * a + QM(rho, 0, 1) * b) + q_conj(b) * (QM(rho, 1, 0) * a + QM(rho, 1, 1) * b);
    char fa[64], fb[64]; q_fmt(fa, sizeof fa, a); q_fmt(fb, sizeof fb, b);
    q_out(o, "[simulated on a classical density matrix; a real quantum computer is not involved]\n");
    q_out(o, "teleportation of |psi> = (%s)|0> + (%s)|1> from qubit 0 to qubit 2\ncircuit: %s\n", fa, fb, prog);
    q_out(o, "Bob's qubit after the corrections, averaged over the four measurement outcomes:\n"); q_out_mat(o, &rho);
    q_out(o, "\nfidelity <psi|rho|psi> = %.10g (expected 1 - p/2 = %.10g with depolarizing p = %g on Bob's half of the pair)\n", q_re(f), 1 - noise_p / 2, noise_p);
    q_out(o, "two classical bits were sent; the original state on qubit 0 is destroyed (no cloning)\n");
    qm_free(&rho); qs_free(&r.st);
    return 1;
}
/* codificacao densa: dois bits classicos em um qubit de um par de Bell */
static int qa_superdense(const char *bits, QOut *o, char *err) {
    if (strlen(bits) != 2 || strspn(bits, "01") != 2) QA_FAIL("bits must be two characters, 00 01 10 or 11");
    QState s; qs_init(&s, 2, 0);
    qs_g1(&s, "h", 0); qs_cg1(&s, "x", 0, 0, 1);
    if (bits[1] == '1') qs_g1(&s, "x", 0);
    if (bits[0] == '1') qs_g1(&s, "z", 0);
    qs_cg1(&s, "x", 0, 0, 1); qs_g1(&s, "h", 0);
    /* depois da decodificacao o qubit 0 guarda o primeiro bit (Z) e o qubit 1 o segundo (X) */
    size_t best = 0; for (size_t i = 1; i < 4; i++) if (qs_prob_of(&s, i) > qs_prob_of(&s, best)) best = i;
    q_out(o, "%ssuperdense coding of %s: Bob decodes %c%c with probability %.10g (two classical bits carried by one qubit plus a shared Bell pair)\n", QA_SIM, bits, (best & 1) ? '1' : '0', (best & 2) ? '1' : '0', qs_prob_of(&s, best));
    qs_free(&s);
    return 1;
}
/* correcao de erros: error = produto de Paulis ("XII", ou "X0 Z3"), ou vazio com p > 0 para erros independentes sorteados */
static int qa_error_correction(const char *code, const char *error, double p, int shots, double theta, double phi, QRng *rng, QOut *o, char *err) {
    const QCode *c = NULL;
    for (int i = 0; i < Q_NCODES; i++) if (!strcmp(code, Q_CODES[i].name)) c = &Q_CODES[i];
    if (!c) QA_FAIL("unknown code \"%.20s\" (codes: bitflip3 phaseflip3 five steane7 shor9)", code);
    const size_t dim = (size_t)1 << c->n; qcx *l0 = malloc(sizeof(qcx) * dim), *l1 = malloc(sizeof(qcx) * dim);
    qc_logical(c, l0, l1);
    const qcx alpha = cos(theta / 2), beta = q_expi(phi) * sin(theta / 2);
    q_out(o, "%s%s: %s\nstabilizer generators:", QA_SIM, c->name, c->desc);
    for (int g = 0; g < qc_ngen(c); g++) q_out(o, " %s", c->gen[g]);
    q_out(o, "\nencoded state: cos(%g/2)|0_L> + e^(i %g) sin(%g/2)|1_L>, with |0_L>, |1_L> an orthonormal basis of the code space (position i of a Pauli string acts on qubit i)\n", theta, phi, theta);
    char ps[16], corr[16]; int syn;
    if (error && error[0]) {
        memset(ps, 'I', (size_t)c->n); ps[c->n] = 0;
        if ((int)strlen(error) == c->n && strspn(error, "IXYZixyz") == (size_t)c->n) { for (int i = 0; i < c->n; i++) ps[i] = (char)toupper((unsigned char)error[i]); }
        else {
            const char *q = error;
            while (*q) {
                while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
                if (!*q) break;
                const char pc = (char)toupper((unsigned char)*q++); char *e2; const long qi = strtol(q, &e2, 10);
                if (!strchr("XYZ", pc) || e2 == q || qi < 0 || qi >= c->n) { free(l0); free(l1); QA_FAIL("bad error \"%.30s\": write a Pauli string of %d letters (IXIII...) or a list like \"X0 Z3\"", error, c->n); }
                ps[qi] = pc; q = e2;
            }
        }
        const double f = qc_cycle(c, l0, l1, alpha, beta, ps, &syn, corr);
        q_out(o, "error applied: %s\nsyndrome (bit g = generator g flipped): ", ps);
        for (int g = 0; g < qc_ngen(c); g++) q_out(o, "%d", (syn >> g) & 1);
        q_out(o, "\ncorrection applied: %s\nfidelity with the encoded state after correction: %.10g (%s)\n", corr, f, fabs(f - 1) < 1e-9 ? "recovered" : "NOT recovered: the error is outside what this code corrects");
    } else if (p <= 0) {
        /* sem erro pedido: confere todos os erros de um qubit que o codigo promete corrigir */
        int total = 0, good = 0;
        for (int q = 0; q < c->n; q++) for (const char *e = c->errs; *e; e++) {
            memset(ps, 'I', (size_t)c->n); ps[c->n] = 0; ps[q] = *e;
            total++; if (fabs(qc_cycle(c, l0, l1, alpha, beta, ps, &syn, corr) - 1) < 1e-9) good++;
        }
        q_out(o, "all single-qubit errors of type %s on each of the %d qubits: %d of %d corrected\n", c->errs, c->n, good, total);
    }
    if (p > 0) {
        if (shots < 1) shots = 2000;
        if (shots > 200000) shots = 200000;
        const int ne = (int)strlen(c->errs); int fails = 0;
        for (int sh = 0; sh < shots; sh++) {
            memset(ps, 'I', (size_t)c->n); ps[c->n] = 0;
            for (int q = 0; q < c->n; q++) if (q_rng_unit(rng) < p) ps[q] = c->errs[q_rng_u64(rng) % (uint64_t)ne];
            if (qc_cycle(c, l0, l1, alpha, beta, ps, &syn, corr) < 1 - 1e-9) fails++;
        }
        q_out(o, "independent errors with probability p = %g per qubit (%s), %d shots: logical failure rate %.5f (unprotected qubit: %g)\n", p, ne == 1 ? "one error type" : "X, Y or Z with equal chance", shots, (double)fails / shots, p);
        if (c->n == 3) q_out(o, "analytic for the 3-qubit code: 3p^2 - 2p^3 = %.5f (the failure counted here is state infidelity, so states the logical error leaves unchanged do not count)\n", 3 * p * p - 2 * p * p * p);
    }
    free(l0); free(l1);
    return 1;
}
