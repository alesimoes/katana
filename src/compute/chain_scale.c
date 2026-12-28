/* ---------- compute/chain_scale.c: nivel 5, escala ----------
 * Canais de estado, pagamentos por hash com prazo (HTLC) e rollups: otimista com prova de fraude interativa de verdade (bissecao e
 * reexecucao de um passo com provas de Merkle) e de validade com ponto de ligacao para o verificador. Sharding esta em chain_cons.c;
 * apagamento e amostragem de disponibilidade, em chain_data.c. */

/* ---- canal de estado: vale a versao mais nova apresentada dentro do prazo de contestacao ---- */
static void bc_ch_digest(uint64_t id, uint64_t ver, BcU a, BcU c, uint8_t h[32]) { uint8_t t[128]; bc_ube32(bc_u(id), t); bc_ube32(bc_u(ver), t + 32); bc_ube32(a, t + 64); bc_ube32(c, t + 96); bc_keccak256(t, 128, h); }
static int bc_op_channel(Bc *b, BcSpan in) {
    const BcU a0 = bc_uarg(b, in, "deposit_a", 100), b0 = bc_uarg(b, in, "deposit_b", 100); const int win = (int)bc_int(b, in, "window", 144, 1, 1000000), online = (int)bc_int(b, in, "online_after", 10, 0, 100000000), pen = bc_flag(b, in, "penalty", 0); BcSpan U, v, x, y; if (b->err[0]) return 0;
    int c; const BcU tot = bc_uadd(a0, b0, &c); if (c) return bc_fail(b, "deposits overflow"); if (!bc_get(in, "updates", &U)) return bc_fail(b, "missing updates: [[balance_a, balance_b], ..]");
    const int m = bc_len(U); if (m > 1000) return bc_fail(b, "at most 1000 updates"); BcU *A = bc_alloc(b, sizeof *A * (size_t)(m + 1)), *B = bc_alloc(b, sizeof *B * (size_t)(m + 1)); A[0] = a0; B[0] = b0; int n = 0; char s[80], t[80]; uint8_t h[32];
    for (const char *it = U.a; bc_next(U, &it, &v);) { BcU p, q; if (!bc_at(v, 0, &x) || !bc_at(v, 1, &y) || !bc_uparse(bc_txt(b, x), &p) || !bc_uparse(bc_txt(b, y), &q)) return bc_fail(b, "each update is [balance_a, balance_b]"); const BcU z = bc_uadd(p, q, &c); if (c || bc_ucmp(z, tot)) { bc_p(b, "update %d refused: the balances must add up to the deposits (%s)\n", n + 1, bc_udec(tot, s)); continue; } n++; A[n] = p; B[n] = q; }
    const int cv = (int)bc_int(b, in, "close_version", n, 0, n); const char *by = bc_str(b, in, "close_by", "a"); if (b->err[0]) return 0; if (strcmp(by, "a") && strcmp(by, "b")) return bc_fail(b, "close_by must be a or b"); bc_ch_digest(1, (uint64_t)n, A[n], B[n], h);
    bc_p(b, "%d payments off chain, 2 or 3 transactions on chain\nlatest state: version %d, a %s, b %s\ndigest both sign: 0x", n, n, bc_udec(A[n], s), bc_udec(B[n], t)); bc_phex(b, h, 32); bc_p(b, "\n%s closes with version %d", by, cv); int fin = cv;
    if (cv < n) { if (online < win) { fin = n; bc_p(b, " (old); the other side comes back after %d blocks, inside the window of %d, and presents version %d", online, win, n); } else bc_p(b, " (old); the other side comes back after %d blocks, past the window of %d: the OLD state stands", online, win); }
    BcU fa = A[fin], fb = B[fin]; if (pen && cv < n && fin == n) { if (*by == 'a') { fa = bc_u(0); fb = tot; } else { fb = bc_u(0); fa = tot; } bc_p(b, "; penalty: the cheater loses everything"); }
    bc_p(b, "\nfinal: a %s, b %s", bc_udec(fa, s), bc_udec(fb, t)); if (fin != n) bc_p(b, "\nFUNDS LOST by the offline side: use a watcher that presents the latest state, and a longer window"); return 1;
}
static int bc_op_htlc(Bc *b, BcSpan in) {      /* pagamento em varios saltos: mesmo hash, prazos decrescentes ate o destino */
    const int n = (int)bc_int(b, in, "hops", 3, 1, 20), delta = (int)bc_int(b, in, "delta", 40, 0, 100000), last = (int)bc_int(b, in, "final_expiry", 40, 1, 100000), delay = (int)bc_int(b, in, "claim_delay", 10, 0, 100000), off = (int)bc_int(b, in, "stalled_hop", -1, 0, n - 1); const BcU am = bc_uarg(b, in, "amount", 1000), fee = bc_uarg(b, in, "fee", 1); const char *pre = bc_str(b, in, "preimage", "test preimage"); if (b->err[0]) return 0;
    uint8_t h[32]; char s[80]; bc_sha256(pre, strlen(pre), h); bc_p(b, "hash lock: "); bc_phex(b, h, 32); for (int i = 0; i < n; i++) bc_p(b, "\nhop %d: node %d locks %s for node %d, expires at block %d", i, i, bc_udec(bc_uadd(am, bc_umul(fee, bc_u((uint64_t)(n - 1 - i)), NULL), NULL), s), i + 1, last + (n - 1 - i) * delta);
    if (off >= 0) { bc_p(b, "\nnode %d never forwards: no secret is revealed; every lock is refunded at its expiry, the payer waits until block %d", off + 1, last + (n - 1) * delta); return 1; }
    /* o destino revela no ultimo momento possivel (pior caso); cada no precisa de claim_delay blocos para usar o segredo no salto anterior */
    int t = last - 1, lost = 0; bc_p(b, "\nworst case: the destination claims at block %d", t); for (int i = n - 2; i >= 0; i--) { t += delay; const int ex = last + (n - 1 - i) * delta; if (t >= ex) { lost = 1; bc_p(b, "\nnode %d learns the secret and is ready at block %d, but its incoming lock expired at %d: it PAID AND DID NOT RECEIVE", i + 1, t, ex); break; } bc_p(b, "\nnode %d claims at block %d (expiry %d)", i + 1, t, ex); }
    if (!lost) bc_p(b, "\nall or nothing: every hop is settled with the same secret"); else bc_p(b, "\ndefence: delta above the time to confirm a claim under congestion (here more than %d blocks)", delay); bc_p(b, "\nthe same structure swaps assets between two chains; the first to lock takes the longer expiry"); return 1;
}

/* ---- rollup ---- */
#define BC_RN 16
typedef struct { uint32_t from, to; uint64_t val; } BcRt;
static void bc_ru_leaf(int i, uint64_t bal, uint8_t h[32]) { uint8_t t[17] = {0}; for (int k = 0; k < 8; k++) { t[1 + k] = (uint8_t)((uint64_t)i >> (56 - 8 * k)); t[9 + k] = (uint8_t)(bal >> (56 - 8 * k)); } bc_sha256(t, 17, h); }
static void bc_ru_root(const uint64_t *bal, int prove, uint8_t (*pr)[32], uint8_t root[32]) { uint8_t h[BC_RN][32], sd[8]; int np; for (int i = 0; i < BC_RN; i++) bc_ru_leaf(i, bal[i], h[i]); bc_mk_root(BM_RFC6962, h, BC_RN, prove, pr, sd, &np, root, NULL); }
static void bc_ru_path(int i, uint64_t bal, uint8_t (*pr)[32], uint8_t root[32]) { uint8_t h[32], o[32]; bc_ru_leaf(i, bal, h); for (int k = 0; k < 4; k++, i >>= 1) { if (i & 1) bc_mk_node(BM_RFC6962, pr[k], h, o); else bc_mk_node(BM_RFC6962, h, pr[k], o); memcpy(h, o, 32); } memcpy(root, h, 32); }
static void bc_ru_step(uint64_t *bal, const BcRt *t) { if (bal[t->from] >= t->val) { bal[t->from] -= t->val; bal[t->to] += t->val; } }
/* arbitro na cadeia base: so recebe a raiz anterior, a transacao, dois saldos e duas provas. 1 = a raiz alegada esta certa, 0 = fraude, -1 = testemunha invalida */
static int bc_ru_judge(const uint8_t pre[32], const uint8_t claimed[32], const BcRt *t, uint64_t bf, uint8_t (*pf)[32], uint64_t bt, uint8_t (*pt)[32]) {
    uint8_t r[32]; bc_ru_path((int)t->from, bf, pf, r); if (memcmp(r, pre, 32)) return -1;
    const int ok = bf >= t->val; bc_ru_path((int)t->from, ok ? bf - t->val : bf, pf, r);
    uint8_t q[32]; bc_ru_path((int)t->to, bt, pt, q); if (memcmp(r, q, 32)) return -1;      /* a prova do destino e contra a raiz intermediaria */
    bc_ru_path((int)t->to, ok ? bt + t->val : bt, pt, r); return !memcmp(r, claimed, 32);
}
static int bc_op_rollup(Bc *b, BcSpan in) {
    const char *mode = bc_str(b, in, "mode", "optimistic"); const int m = (int)bc_int(b, in, "transactions", 32, 1, 4096), fr = (int)bc_int(b, in, "fraud_at", -1, 0, m - 1), watch = bc_flag(b, in, "challenger", 1), win = (int)bc_int(b, in, "window_days", 7, 0, 365); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    const int opt = !strcmp(mode, "optimistic"); if (!opt && strcmp(mode, "validity")) return bc_fail(b, "mode must be optimistic or validity");
    BcRt *t = bc_alloc(b, sizeof *t * (size_t)m); uint64_t bal[BC_RN], cl[BC_RN]; uint8_t (*good)[32] = bc_alloc(b, 32 * (size_t)(m + 1)), (*said)[32] = bc_alloc(b, 32 * (size_t)(m + 1)); for (int i = 0; i < BC_RN; i++) bal[i] = cl[i] = 1000; bc_ru_root(bal, -1, NULL, good[0]); memcpy(said[0], good[0], 32); BcBytes batch = {0};
    for (int i = 0; i < m; i++) {
        t[i] = (BcRt){(uint32_t)bc_rndn(&s, BC_RN), (uint32_t)bc_rndn(&s, BC_RN), 1 + (uint64_t)bc_rndn(&s, 300)}; bc_put(&batch, t[i].from << 4 | t[i].to); bc_le(&batch, t[i].val, 2);
        bc_ru_step(bal, &t[i]); bc_ru_step(cl, &t[i]); if (i == fr) cl[0] += 1000000; bc_ru_root(bal, -1, NULL, good[i + 1]); bc_ru_root(cl, -1, NULL, said[i + 1]);
    }
    uint8_t bh[32]; bc_keccak256(batch.p, batch.n, bh); bc_p(b, "%d transfers over %d accounts, %zu bytes published (%.1f per transaction)\nstate root before: ", m, BC_RN, batch.n, (double)batch.n / m); bc_phex(b, good[0], 32); bc_p(b, "\nstate root claimed: "); bc_phex(b, said[m], 32); bc_p(b, "\nbatch hash: "); bc_phex(b, bh, 32); bc_bfree(&batch);
    if (!opt) {
        BcSpan v; BcBytes pf = {0}; if (bc_get(in, "proof", &v) && !bc_hexarg(b, v, "proof", 0, &pf)) return 0;
        if (g_bc_proof_verify) bc_p(b, "\nproof: %s", g_bc_proof_verify(pf.p, pf.n, good[0], said[m], bh) ? "valid, final at once" : "INVALID, batch refused"); else bc_p(b, "\nproof: NOT CHECKED, no verifier is linked (proofs module, g_bc_proof_verify); public inputs are the two roots and the batch hash");
        bc_p(b, "\nre-execution of the batch: %s", memcmp(good[m], said[m], 32) ? "the claimed root is WRONG; a valid proof for it cannot exist if the proof system is sound" : "matches the claimed root"); return 1;
    }
    if (!memcmp(good[m], said[m], 32)) { bc_p(b, "\na challenger re-executes and agrees; withdrawals are released after %d days", win); return 1; }
    if (!watch) { bc_p(b, "\nFRAUD ACCEPTED: nobody re-executed the batch inside %d days; safety needs one honest challenger and published data", win); return 1; }
    int lo = 0, hi = m, r = 0; while (hi - lo > 1) { const int mid = (lo + hi) / 2; r++; if (memcmp(good[mid], said[mid], 32)) hi = mid; else lo = mid; }      /* concordam em lo, discordam em hi */
    uint64_t w[BC_RN]; for (int i = 0; i < BC_RN; i++) w[i] = 1000; for (int i = 0; i < lo; i++) bc_ru_step(w, &t[i]); uint8_t pf[8][32], pt[8][32], x[32]; const BcRt *q = &t[lo]; const uint64_t bf = w[q->from]; bc_ru_root(w, (int)q->from, pf, x); if (w[q->from] >= q->val) w[q->from] -= q->val; const uint64_t bt = w[q->to]; bc_ru_root(w, (int)q->to, pt, x);
    const int j = bc_ru_judge(said[lo], said[hi], q, bf, pf, bt, pt); bc_p(b, "\ndispute: %d rounds of bisection isolate transaction %d (account %u sends %llu to %u)\nthe base chain re-executes only that step, with 2 balances and %d hashes: %s", r, lo, q->from, (unsigned long long)q->val, q->to, 8, j == 0 ? "FRAUD PROVEN, batch reverted and the sequencer bond slashed" : j == 1 ? "claim is right" : "invalid witness"); return 1;
}
