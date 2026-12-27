/* ---------- compute/qkd.c: distribuicao quantica de chaves, SIMULADA ----------
 * Protocolos: BB84, seis estados, B92 (preparar e medir) e E91, BBM92 (pares emaranhados), com canal ruidoso (despolarizacao),
 * perda e espia do tipo interceptar-e-reenviar. Depois da parte quantica vem o pos-processamento classico completo:
 * peneiramento, estimativa da taxa de erro (QBER) por amostra, reconciliacao (passadas de paridade com busca binaria, no
 * estilo Cascade), conferencia por hash e amplificacao de privacidade com hash de Toeplitz.
 * AVISO: distribuicao quantica de chaves de verdade exige hardware (fotons unicos ou pares emaranhados e um canal classico
 * autenticado). Aqui cada foton e um estado simulado de 1 ou 2 qubits e os numeros aleatorios vem de um gerador
 * pseudoaleatorio: a chave que sai NAO e secreta e serve so para estudar o protocolo. Depende de compute/qsim.c. */

typedef struct {
    const char *proto; int n; double eve, noise, loss, sample; QRng *rng;
} QkdArgs;
static double qk_h2(double x) { return (x <= 0 || x >= 1) ? 0 : -x * log2(x) - (1 - x) * log2(1 - x); }
static int qk_bit(QRng *r) { return (int)(q_rng_u64(r) >> 63); }
/* muda da base b (0 = Z, 1 = X, 2 = Y) para a computacional (dir = 0) ou de volta (dir = 1), no qubit q */
static void qk_basis(QState *s, int q, int b, int back) {
    if (b == 1) qs_g1(s, "h", q);
    else if (b == 2) { if (!back) { qs_g1(s, "sdg", q); qs_g1(s, "h", q); } else { qs_g1(s, "h", q); qs_g1(s, "s", q); } }
}
/* prepara o qubit q (em |0>) no estado "bit" da base b */
static void qk_prepare(QState *s, int q, int b, int bit) { if (bit) qs_g1(s, "x", q); qk_basis(s, q, b, 1); }
static int qk_measure(QState *s, int q, int b, QRng *rng) { qk_basis(s, q, b, 0); const int r = qs_measure(s, q, rng, NULL); qk_basis(s, q, b, 1); return r; }
/* medida de spin no plano X-Z ao longo do angulo th (th = 0: Z; pi/2: X) */
static int qk_measure_angle(QState *s, int q, double th, QRng *rng) {
    qcx u[4]; int np; double par[3] = {-th, 0, 0};
    qs_gate1("ry", par, u, &np); qs_gate(s, u, &q, 1, NULL, 0);
    return qs_measure(s, q, rng, NULL);
}
static void qk_depolarize(QState *s, int q, double p, QRng *rng) { if (p > 0) { qcx k[4][4]; const int nk = qs_kraus("depolarize", p, k); qs_channel(s, k, nk, q, rng); } }

/* reconciliacao: passadas de paridade por blocos com busca binaria (estilo Cascade, sem voltar a passadas anteriores).
 * Corrige b para ficar igual a a; devolve quantos bits de paridade foram revelados */
static long qk_reconcile(const unsigned char *a, unsigned char *b, int n, double qber, QRng *rng, int *passes) {
    long leak = 0; int *perm = malloc(sizeof(int) * (size_t)(n > 0 ? n : 1)), clean = 0, p = 0;
    for (int i = 0; i < n; i++) perm[i] = i;
    int k0 = qber > 0.001 ? (int)(0.73 / qber) : n / 8; if (k0 < 4) k0 = 4;
    for (p = 0; p < 24 && clean < 3 && n > 1; p++) {
        if (p) for (int i = n - 1; i > 0; i--) { const int j = (int)(q_rng_u64(rng) % (uint64_t)(i + 1)); const int t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
        long ks = (long)k0 << (p < 6 ? p : 6); if (ks > n / 2) ks = n / 2; if (ks < 2) ks = 2;
        int fixed = 0;
        for (int st = 0; st < n; st += (int)ks) {
            int lo = st, hi = st + (int)ks < n ? st + (int)ks : n, pa = 0, pb = 0;
            for (int i = lo; i < hi; i++) { pa ^= a[perm[i]]; pb ^= b[perm[i]]; }
            leak++;
            if (pa == pb) continue;
            while (hi - lo > 1) {                                 /* um bit de paridade por divisao */
                const int mid = (lo + hi) / 2; int qa = 0, qb = 0;
                for (int i = lo; i < mid; i++) { qa ^= a[perm[i]]; qb ^= b[perm[i]]; }
                leak++;
                if (qa != qb) hi = mid; else lo = mid;
            }
            b[perm[lo]] ^= 1; fixed++;
        }
        clean = fixed ? 0 : clean + 1;
    }
    free(perm);
    if (passes) *passes = p;
    return leak;
}
static uint64_t qk_hash(const unsigned char *x, int n) { uint64_t h = 0xcbf29ce484222325ULL; for (int i = 0; i < n; i++) { h ^= x[i]; h *= 0x100000001b3ULL; h ^= h >> 29; } return h; }
/* amplificacao de privacidade: hash de Toeplitz de n bits para l bits; seed tem n + l - 1 bits publicos.
 * out[i] = paridade de soma_j seed[i + j] x[n - 1 - j] */
static void qk_toeplitz(const unsigned char *x, int n, const unsigned char *seed, int l, unsigned char *out) {
    const int nw = (n + 63) / 64, sw = (n + l + 63) / 64 + 1;
    uint64_t *xr = calloc((size_t)nw, 8), *sd = calloc((size_t)sw + 1, 8);
    for (int j = 0; j < n; j++) if (x[n - 1 - j]) xr[j >> 6] |= 1ULL << (j & 63);
    for (int j = 0; j < n + l - 1; j++) if (seed[j]) sd[j >> 6] |= 1ULL << (j & 63);
    for (int i = 0; i < l; i++) {
        const int w0 = i >> 6, sh = i & 63; uint64_t acc = 0;
        for (int w = 0; w < nw; w++) { const uint64_t win = sh ? (sd[w0 + w] >> sh) | (sd[w0 + w + 1] << (64 - sh)) : sd[w0 + w]; acc ^= win & xr[w]; }
        out[i] = (unsigned char)(__builtin_popcountll(acc) & 1);
    }
    free(xr); free(sd);
}
static void qk_hex(QOut *o, const unsigned char *bits, int n) {
    for (int i = 0; i + 3 < n && i < 64; i += 4) q_out(o, "%x", bits[i] << 3 | bits[i + 1] << 2 | bits[i + 2] << 1 | bits[i + 3]);
}
/* pos-processamento comum: ka/kb = chaves peneiradas de Alice e Bob (ns bits). kind: 0 = BB84/BBM92/E91/B92, 1 = seis estados */
static void qk_postprocess(const QkdArgs *g, unsigned char *ka, unsigned char *kb, int ns, int kind, QOut *o) {
    if (ns < 64) { q_out(o, "sifted key too short (%d bits) for post-processing: send more qubits\n", ns); return; }
    int errs = 0; for (int i = 0; i < ns; i++) errs += ka[i] != kb[i];
    q_out(o, "sifted key: %d bits, true error rate %.4f (known only to the simulation)\n", ns, (double)errs / ns);
    /* estimativa: revela uma amostra aleatoria e a descarta */
    double sf = g->sample > 0 && g->sample < 0.9 ? g->sample : 0.15;
    int m = 0, se = 0, nk = 0;
    for (int i = 0; i < ns; i++) {
        if (q_rng_unit(g->rng) < sf) { m++; se += ka[i] != kb[i]; }
        else { ka[nk] = ka[i]; kb[nk] = kb[i]; nk++; }
    }
    const double qber = m ? (double)se / m : 0, limit = kind ? 0.126 : 0.11;
    q_out(o, "parameter estimation: %d bits revealed and discarded, QBER estimate %.4f (abort threshold %.3f)\n", m, qber, limit);
    if (qber > limit) { q_out(o, "ABORT: the error rate is above the threshold; an eavesdropper (or too much noise) is assumed and no key is produced\n"); return; }
    int passes = 0; const long leak = qk_reconcile(ka, kb, nk, qber > 0 ? qber : 0.005, g->rng, &passes);
    int left = 0; for (int i = 0; i < nk; i++) left += ka[i] != kb[i];
    const int same = qk_hash(ka, nk) == qk_hash(kb, nk);
    q_out(o, "error correction: %d parity passes, %ld parity bits revealed (Shannon limit n h(Q) = %.0f), %d errors left, 64-bit check %s\n", passes, leak, nk * qk_h2(qber), left, same ? "equal" : "DIFFERENT");
    if (!same) { q_out(o, "ABORT: the keys still differ after error correction\n"); return; }
    /* informacao da espia por bit: h(Q) em BB84 (erro de fase = erro de bit); formula propria nos seis estados */
    const double eve_info = kind ? qber + (1 - qber) * qk_h2((1 - 1.5 * qber) / (1 - qber)) : qk_h2(qber);
    int l = (int)floor(nk * (1 - eve_info) - (double)leak - 64 - 2 * log2(1e9));
    if (l <= 0) { q_out(o, "privacy amplification: no secret bits left (n (1 - leak to Eve) - parities - check - security margin <= 0); send more qubits or lower the noise\n"); return; }
    unsigned char *seed = malloc((size_t)(nk + l)), *fa = malloc((size_t)l), *fb = malloc((size_t)l);
    for (int i = 0; i < nk + l - 1; i++) seed[i] = (unsigned char)qk_bit(g->rng);
    qk_toeplitz(ka, nk, seed, l, fa); qk_toeplitz(kb, nk, seed, l, fb);
    q_out(o, "privacy amplification: Toeplitz hash %d -> %d bits (Eve's information per bit bounded by %.4f, asymptotic formula, epsilon 1e-9)\n", nk, l, eve_info);
    q_out(o, "final key: %d bits, Alice and Bob %s; secret-key rate %.4f per qubit sent; first bits (hex): ", l, memcmp(fa, fb, (size_t)l) ? "DIFFER" : "agree", (double)l / g->n);
    qk_hex(o, fa, l);
    q_out(o, "\n[the key above comes from a pseudo-random simulation and is NOT secret]\n");
    free(seed); free(fa); free(fb);
}
static int qkd_run(const QkdArgs *g, QOut *o, char *err) {
    const int n = g->n; const char *pr = g->proto;
    if (n < 16 || n > 2000000) { snprintf(err, 200, "n (qubits or pairs sent) must be from 16 to 2000000"); return 0; }
    if (g->eve < 0 || g->eve > 1 || g->noise < 0 || g->noise > 1 || g->loss < 0 || g->loss >= 1) { snprintf(err, 200, "eve, noise and loss must be between 0 and 1"); return 0; }
    const int bb84 = !strcmp(pr, "bb84"), six = !strcmp(pr, "six_state") || !strcmp(pr, "sixstate"), b92 = !strcmp(pr, "b92"), e91 = !strcmp(pr, "e91"), bbm = !strcmp(pr, "bbm92");
    if (!bb84 && !six && !b92 && !e91 && !bbm) { snprintf(err, 200, "unknown protocol \"%.20s\" (protocols: bb84 six_state b92 e91 bbm92)", pr); return 0; }
    unsigned char *ka = malloc((size_t)n), *kb = malloc((size_t)n); int ns = 0, lost = 0;
    q_out(o, "[SIMULATION: real quantum key distribution needs quantum hardware (single photons or entangled pairs) and an authenticated classical channel]\n");
    q_out(o, "%s, %d %s sent, eavesdropper intercepts %.0f%%, channel depolarizing %.3g, loss %.3g\n", bb84 ? "BB84" : six ? "six-state protocol" : b92 ? "B92" : e91 ? "E91 (Ekert)" : "BBM92", n, e91 || bbm ? "entangled pairs" : "qubits", g->eve * 100, g->noise, g->loss);
    if (bb84 || six || b92) {
        const int nb = six ? 3 : 2; QState s; qs_init(&s, 1, 0);
        for (int i = 0; i < n; i++) {
            s.a[0] = 1; s.a[1] = 0;
            const int bit = qk_bit(g->rng), ab = b92 ? bit : (int)(q_rng_u64(g->rng) % (uint64_t)nb);
            qk_prepare(&s, 0, ab, b92 ? 0 : bit);                 /* B92: bit 0 = |0>, bit 1 = |+> */
            if (q_rng_unit(g->rng) < g->eve) {                    /* a espia mede numa base sorteada e reenvia o que viu */
                const int eb = (int)(q_rng_u64(g->rng) % (uint64_t)nb), r = qk_measure(&s, 0, eb, g->rng);
                s.a[0] = 1; s.a[1] = 0; qk_prepare(&s, 0, eb, r);
            }
            qk_depolarize(&s, 0, g->noise, g->rng);
            if (q_rng_unit(g->rng) < g->loss) { lost++; continue; }
            const int bbs = (int)(q_rng_u64(g->rng) % (uint64_t)nb), r = qk_measure(&s, 0, bbs, g->rng);
            if (b92) { if (r == 1) { ka[ns] = (unsigned char)bit; kb[ns] = (unsigned char)(bbs == 0 ? 1 : 0); ns++; } }   /* so o resultado "1" e conclusivo */
            else if (bbs == ab) { ka[ns] = (unsigned char)bit; kb[ns] = (unsigned char)r; ns++; }
        }
        qs_free(&s);
        const double e1 = b92 ? 0 : g->eve / (six ? 3.0 : 4.0), e2 = g->noise / 2;
        q_out(o, "received %d, lost %d, kept after sifting %d (expected fraction of received: %s)\n", n - lost, lost, ns, b92 ? "1/4 without Eve" : six ? "1/3" : "1/2");
        if (b92) q_out(o, "expected QBER without noise: f / (2 + f) = %.4f for intercept fraction f (0.333 at full interception)\n", g->eve / (2 + g->eve));
        else q_out(o, "expected QBER: intercept-resend %.4f (f/%d), noise %.4f (p/2), combined %.4f\n", e1, six ? 3 : 4, e2, e1 + e2 - 2 * e1 * e2);
    } else {
        QState s; qs_init(&s, 2, 0);
        const double ang_a[3] = {0, Q_PI / 4, Q_PI / 2}, ang_b[3] = {Q_PI / 4, Q_PI / 2, 3 * Q_PI / 4};
        double cs[3][3] = {{0}}; long cn[3][3] = {{0}};
        for (int i = 0; i < n; i++) {
            s.a[0] = s.a[1] = s.a[2] = s.a[3] = 0;
            if (e91) { s.a[1] = 0.70710678118654752440; s.a[2] = -0.70710678118654752440; }       /* singleto */
            else { s.a[0] = s.a[3] = 0.70710678118654752440; }                                    /* |Phi+> */
            if (q_rng_unit(g->rng) < g->eve) {                    /* a espia mede os dois fotons (E91) ou o de Bob (BBM92) e reenvia */
                if (e91) { const double th = qk_bit(g->rng) ? Q_PI / 4 : Q_PI / 2; qcx u[4]; int np; double par[3] = {th, 0, 0}; qs_gate1("ry", par, u, &np);
                    for (int q = 0; q < 2; q++) { qk_measure_angle(&s, q, th, g->rng); qs_gate(&s, u, &q, 1, NULL, 0); } }
                else { const int eb = qk_bit(g->rng); qk_measure(&s, 1, eb, g->rng); }
            }
            qk_depolarize(&s, 0, g->noise, g->rng); qk_depolarize(&s, 1, g->noise, g->rng);
            if (q_rng_unit(g->rng) < g->loss) { lost++; continue; }
            if (e91) {
                const int ia = (int)(q_rng_u64(g->rng) % 3), ib = (int)(q_rng_u64(g->rng) % 3);
                const int ra = qk_measure_angle(&s, 0, ang_a[ia], g->rng), rb = qk_measure_angle(&s, 1, ang_b[ib], g->rng);
                cs[ia][ib] += (ra == rb) ? 1 : -1; cn[ia][ib]++;
                if ((ia == 1 && ib == 0) || (ia == 2 && ib == 1)) { ka[ns] = (unsigned char)ra; kb[ns] = (unsigned char)(1 - rb); ns++; }   /* mesma direcao: anticorrelacao */
            } else {
                const int ba = qk_bit(g->rng), bb = qk_bit(g->rng);
                const int ra = qk_measure(&s, 0, ba, g->rng), rb = qk_measure(&s, 1, bb, g->rng);
                if (ba == bb) { ka[ns] = (unsigned char)ra; kb[ns] = (unsigned char)rb; ns++; }
            }
        }
        qs_free(&s);
        q_out(o, "received %d, lost %d, kept after sifting %d (expected fraction: %s)\n", n - lost, lost, ns, e91 ? "2/9" : "1/2");
        if (e91) {
            #define QK_E(i, j) (cn[i][j] ? cs[i][j] / (double)cn[i][j] : 0)
            const double S = QK_E(0, 0) - QK_E(0, 2) + QK_E(2, 0) + QK_E(2, 2), v = (1 - g->noise) * (1 - g->noise);
            #undef QK_E
            q_out(o, "CHSH test on the other basis pairs: S = %.4f (quantum limit -2 sqrt(2) = -2.8284, expected %.4f with this noise and no Eve; |S| <= 2 for any local hidden-variable model)\n", S, -2 * sqrt(2.0) * v);
            q_out(o, "%s\n", fabs(S) > 2 ? "|S| > 2: the pairs are entangled, the key can be trusted up to the error rate below" : "|S| <= 2: no Bell violation, the entanglement was destroyed (eavesdropper or noise); the key must be discarded");
            if (fabs(S) <= 2) { free(ka); free(kb); return 1; }
        } else q_out(o, "expected QBER: intercept-resend %.4f (f/4), noise %.4f\n", g->eve / 4, (1 - (1 - g->noise) * (1 - g->noise)) / 2);
    }
    qk_postprocess(g, ka, kb, ns, six, o);
    free(ka); free(kb);
    return 1;
}
