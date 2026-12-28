/* ---------- compute/chain_cons.c: nivel 3, consenso e finalidade, em simulacao deterministica ----------
 * Prova de trabalho (mineracao, reajuste, ultrapassagem, ramos, mineracao egoista), prova de participacao (sorteio, Casper FFG),
 * consenso bizantino (PBFT, Tendermint, HotStuff encadeado), consenso por grafo (DAG com ancoras e GHOSTDAG) e sharding.
 * Tudo no mesmo processo: "mensagem" e uma conta com perda sorteada pela semente. Raft e Paxos (falha por parada) ficam em outro
 * modulo. As mensagens sao tidas como autenticadas; a conferencia de verdade da assinatura e g_bc_sig_verify. */

/* ---- prova de trabalho ---- */
static int bc_op_pow_mine(Bc *b, BcSpan in) {
    const int z = (int)bc_int(b, in, "difficulty_bits", 16, 1, 22); BcSpan v; BcBytes d = {0}, pv; uint8_t h[80] = {0}, o[32]; if (b->err[0]) return 0;
    if (bc_get(in, "data", &v) && !bc_data(b, v, "data", &d)) return 0;
    h[0] = 1; if (bc_get(in, "previous", &v)) { if (!bc_hexarg(b, v, "previous", 32, &pv)) return 0; memcpy(h + 4, pv.p, 32); bc_rev(h + 4, 32); }
    bc_sha256d(d.p, d.n, h + 36); const uint32_t tm = (uint32_t)bc_int(b, in, "time", 0, 0, 0xffffffffll), bits = bc_compact(bc_ushl(bc_u(1), (unsigned)(256 - z)));
    BcU t; bc_target(bits, &t); for (int i = 0; i < 4; i++) { h[68 + i] = (uint8_t)(tm >> (8 * i)); h[72 + i] = (uint8_t)(bits >> (8 * i)); }
    for (uint32_t n = 0;; n++) {
        for (int i = 0; i < 4; i++) h[76 + i] = (uint8_t)(n >> (8 * i));
        bc_sha256d(h, 80, o); bc_rev(o, 32); if (bc_ucmp(bc_ube(o, 32), t) <= 0) { bc_p(b, "nonce: %u (%u hashes tried, %.0f expected)\nhash: ", n, n + 1, ldexp(1, z)); break; }
        if (n >= 1u << 27) return bc_fail(b, "no nonce found in 2^27 attempts");
    }
    bc_phex(b, o, 32); bc_p(b, "\nbits: %08x\nheader: ", bits); bc_phex(b, h, 80); return 1;
}
static int bc_op_pow_retarget(Bc *b, BcSpan in) {
    const char *s = bc_str(b, in, "bits", "1d00ffff"); const uint32_t bits = (uint32_t)strtoul(s, NULL, 16); BcU t, lim, n;
    const long long want = bc_int(b, in, "expected_seconds", 1209600, 4, 1ll << 31); long long got = bc_int(b, in, "actual_seconds", want, -(1ll << 40), 1ll << 40); if (b->err[0]) return 0;
    if (!bc_target(bits, &t)) return bc_fail(b, "invalid bits");
    bc_target(0x1d00ffff, &lim);
    const long long raw = got; if (got < want / 4) got = want / 4;
    if (got > want * 4) got = want * 4;
    uint64_t w[8]; bc_umulw(t, bc_u((uint64_t)got), w); n = bc_udivw(w, bc_u((uint64_t)want), NULL); if (bc_ucmp(n, lim) > 0) n = lim;
    const uint32_t nb = bc_compact(n); bc_target(nb, &n); bc_p(b, "new bits: %08x\ndifficulty: %.8g -> %.8g%s", nb, bc_difficulty(t), bc_difficulty(n), raw != got ? "\nthe change was limited to a factor of 4" : ""); return 1;
}
static double bc_catchup(double q, int z) {      /* chance de o atacante alcancar z confirmacoes (artigo original, com Poisson) */
    const double p = 1 - q; if (q >= p) return 1;
    const double l = z * q / p; double s = 1, po = exp(-l); for (int k = 0; k <= z; k++) { if (k) po *= l / k; s -= po * (1 - pow(q / p, z - k)); }
    return s < 0 ? 0 : s;
}
static int bc_op_confirmations(Bc *b, BcSpan in) {
    const double q = bc_num(b, in, "attacker", 0.1), risk = bc_num(b, in, "risk", 0.001); const int z = (int)bc_int(b, in, "confirmations", 6, 0, 500); if (b->err[0]) return 0;
    if (q <= 0 || q >= 1 || risk <= 0) return bc_fail(b, "attacker is a share between 0 and 1");
    bc_p(b, "attacker with %.1f%% of the power, %d confirmations: success %.7f", 100 * q, z, bc_catchup(q, z)); if (q >= 0.5) { bc_p(b, "\nwith half or more of the power, no number of confirmations is safe"); return 1; }
    int k = 0; while (k < 500 && bc_catchup(q, k) >= risk) k++;
    if (k < 500) bc_p(b, "\nconfirmations for a risk below %g: %d", risk, k); else bc_p(b, "\nmore than 500 confirmations are needed for a risk below %g", risk);
    return 1;
}
static int bc_op_pow_network(Bc *b, BcSpan in) {      /* ramos e blocos perdidos em funcao do atraso */
    BcSpan P, v; double sh[64], tot = 0, tm = 0; int m = 0;
    if (bc_get(in, "power", &P)) for (const char *it = P.a; bc_next(P, &it, &v);) { if (m == 64) return bc_fail(b, "at most 64 miners"); sh[m] = atof(bc_txt(b, v)); if (!(sh[m] >= 0)) return bc_fail(b, "power must not be negative"); tot += sh[m++]; }
    if (!m) for (; m < 5; m++) { sh[m] = 1; tot += 1; }
    const int n = (int)bc_int(b, in, "blocks", 2000, 10, 20000); const double dl = bc_num(b, in, "delay", 0.02); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    if (tot <= 0 || dl < 0 || dl > 20) return bc_fail(b, "power must be positive and delay from 0 to 20 block intervals");
    typedef struct { double t; int h, par, who; } Bl; Bl *x = bc_alloc(b, sizeof *x * (size_t)(n + 1)); x[0].par = -1; int best = 0, won[64] = {0}, mined[64] = {0};
    for (int i = 1; i <= n; i++) {
        tm += -log(1 - bc_rnd01(&s)); double r = bc_rnd01(&s) * tot; int w = 0; while (w < m - 1 && (r -= sh[w]) >= 0) w++;
        int tip = 0; for (int j = i - 1; j > 0 && x[j].h >= x[tip].h - 1 - (int)(8 * dl + 50); j--) if ((x[j].who == w || x[j].t + dl <= tm) && x[j].h >= x[tip].h) tip = j;      /* de tras para a frente: empate fica com o mais antigo */
        x[i] = (Bl){tm, x[tip].h + 1, tip, w}; mined[w]++; if (x[i].h > x[best].h) best = i;
    }
    int main_n = 0; for (int i = best; i > 0; i = x[i].par) { won[x[i].who]++; main_n++; }
    bc_p(b, "%d blocks mined, %d in the main chain, %.2f%% stale (delay = %.3g block intervals)", n, main_n, 100.0 * (n - main_n) / n, dl);
    for (int i = 0; i < m && i < 20; i++) bc_p(b, "\nminer %d: %.2f%% of the power, %.2f%% of the main chain, %d stale", i, 100 * sh[i] / tot, 100.0 * won[i] / main_n, mined[i] - won[i]);
    return 1;
}
static double bc_selfish_formula(double a, double g) { return (a * (1 - a) * (1 - a) * (4 * a + g * (1 - 2 * a)) - a * a * a) / (1 - a * (1 + (2 - a) * a)); }
static double bc_selfish_sim(double a, double g, int n, uint64_t *s) {
    long ra = 0, rh = 0; int lead = 0, race = 0;
    for (int i = 0; i < n; i++) {
        const int at = bc_rnd01(s) < a;
        if (race) { if (at) ra += 2; else if (bc_rnd01(s) < g) { ra++; rh++; } else rh += 2; race = 0; lead = 0; continue; }
        if (at) { lead++; continue; }
        if (!lead) rh++; else if (lead == 1) race = 1; else if (lead == 2) { ra += 2; lead = 0; } else { ra++; lead--; }
    }
    return ra + rh ? (double)ra / (double)(ra + rh) : 0;
}
static int bc_op_selfish_mining(Bc *b, BcSpan in) {      /* retencao de blocos (Eyal e Sirer): a partir de que parcela o protocolo deixa de ser justo */
    const double a = bc_num(b, in, "attacker", 0.33), g = bc_num(b, in, "gamma", 0); const int n = (int)bc_int(b, in, "blocks", 200000, 1000, 5000000); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    if (a <= 0 || a >= 0.5 || g < 0 || g > 1) return bc_fail(b, "attacker from 0 to 0.5 and gamma from 0 to 1");
    const double thr = (1 - g) / (3 - 2 * g);
    bc_p(b, "attacker with %.2f%% of the power, gamma %.2f: %.2f%% of the rewards simulated, %.2f%% by the formula\nwithholding pays above %.2f%% of the power: %s", 100 * a, g, 100 * bc_selfish_sim(a, g, n, &s), 100 * bc_selfish_formula(a, g), 100 * thr, a > thr ? "this attacker profits" : "this attacker loses");
    bc_p(b, "\ndefence: random choice between equal tips (gamma 0.5 gives a 25%% threshold), and watching the stale rate"); return 1;
}

/* ---- prova de participacao ---- */
static int bc_stakes(Bc *b, BcSpan in, uint64_t *st, int max, uint64_t *tot) {
    BcSpan S, v; int n = 0; *tot = 0; if (!bc_get(in, "stakes", &S)) return bc_fail(b, "missing stakes: [32, 32, ..]");
    for (const char *it = S.a; bc_next(S, &it, &v);) { if (n == max) return bc_fail(b, "at most %d validators", max); char *e; const char *t = bc_txt(b, v); const long long x = strtoll(t, &e, 10); if (*e || x < 0 || x > 1ll << 50) return bc_fail(b, "stakes are integers from 0 to 2^50"); st[n++] = (uint64_t)x; *tot += (uint64_t)x; }
    return *tot ? n : bc_fail(b, "total stake is zero");
}
static int bc_op_pos_schedule(Bc *b, BcSpan in) {
    uint64_t st[256], tot; const int n = bc_stakes(b, in, st, 256, &tot), slots = (int)bc_int(b, in, "slots", 32, 1, 100000); if (!n || b->err[0]) return 0;
    const char *seed = bc_str(b, in, "seed", "epoch-0"); int cnt[256] = {0}; bc_p(b, "proposers:");
    for (int i = 0; i < slots; i++) {
        uint8_t h[32]; char q[200]; const int l = snprintf(q, sizeof q, "%.150s|%d", seed, i); bc_sha256(q, (size_t)l, h); BcU r; bc_udiv(bc_ube(h, 32), bc_u(tot), &r);      /* 256 bits mod total: vies desprezivel */
        uint64_t x = r.w[0]; int w = 0; while (x >= st[w]) x -= st[w++];
        cnt[w]++; if (i < 64) bc_p(b, " %d", w);
    }
    if (slots > 64) bc_p(b, " ... (%d slots)", slots);
    for (int i = 0; i < n && i < 40; i++) bc_p(b, "\nvalidator %d: stake %.2f%%, %d slots (expected %.1f)", i, 100.0 * (double)st[i] / (double)tot, cnt[i], (double)slots * (double)st[i] / (double)tot);
    bc_p(b, "\nthe seed must be unpredictable and hard to bias (commit-reveal or a verifiable random function, signature module); a known seed exposes the next proposers"); return 1;
}
typedef struct { char id[40]; int epoch, just, fin; } BcCk;
static int bc_ck(Bc *b, BcCk *c, int *n, const char *s) {
    for (int i = 0; i < *n; i++) if (!strcmp(c[i].id, s)) return i;
    char *e; const long ep = strtol(s, &e, 10); if (e == s || *e != ':' || ep < 0 || ep > 1000000 || strlen(s) > 39) { bc_fail(b, "checkpoints are written epoch:name, e.g. 1:a"); return -1; }
    if (*n == 256) { bc_fail(b, "too many checkpoints"); return -1; }
    strcpy(c[*n].id, s); c[*n].epoch = (int)ep; c[*n].just = c[*n].fin = 0; return (*n)++;
}
static int bc_op_casper(Bc *b, BcSpan in) {      /* Casper FFG: justificar, finalizar e punir */
    uint64_t st[256], tot, sl = 0; const int n = bc_stakes(b, in, st, 256, &tot); BcSpan V, v; if (!n) return 0;
    if (!bc_get(in, "votes", &V)) return bc_fail(b, "missing votes: [{v, source, target}, ..]");
    const int m = bc_len(V); if (m > 2048) return bc_fail(b, "at most 2048 votes");
    BcCk c[256]; int nc = 0, k = 0; typedef struct { int v, s, t; } Vt; Vt *x = bc_alloc(b, sizeof *x * (size_t)(m + 1)); const int g = bc_ck(b, c, &nc, bc_str(b, in, "genesis", "0:genesis")); if (g < 0) return 0;
    c[g].just = c[g].fin = 1;
    for (const char *it = V.a; bc_next(V, &it, &v); k++) {
        x[k].v = (int)bc_int(b, v, "v", -1, 0, n - 1); if (x[k].v < 0) return bc_fail(b, "vote without a valid validator v");
        if ((x[k].s = bc_ck(b, c, &nc, bc_str(b, v, "source", ""))) < 0 || (x[k].t = bc_ck(b, c, &nc, bc_str(b, v, "target", ""))) < 0) return 0;
        if (c[x[k].t].epoch <= c[x[k].s].epoch) return bc_fail(b, "vote %d: the target must be after the source", k);
    }
    for (int ch = 1; ch;) { ch = 0;
        for (int i = 0; i < m; i++) {
            const int s = x[i].s, t = x[i].t; if (!c[s].just || (c[t].just && (c[s].fin || c[t].epoch != c[s].epoch + 1))) continue;
            uint64_t w = 0; uint8_t seen[256] = {0}; for (int j = 0; j < m; j++) if (x[j].s == s && x[j].t == t && !seen[x[j].v]) { seen[x[j].v] = 1; w += st[x[j].v]; }
            if ((BcU128)w * 3 < (BcU128)tot * 2) continue;
            if (!c[t].just) { c[t].just = 1; ch = 1; }
            if (c[t].epoch == c[s].epoch + 1 && !c[s].fin) { c[s].fin = 1; ch = 1; }
        } }
    for (int i = 0; i < nc; i++) bc_p(b, "%s: %s\n", c[i].id, c[i].fin ? "finalized" : c[i].just ? "justified" : "not justified");
    uint8_t bad[256] = {0};
    for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) {
        if (i == j || x[i].v != x[j].v || bad[x[i].v]) continue;
        const int a = c[x[i].s].epoch, z = c[x[i].t].epoch, a2 = c[x[j].s].epoch, z2 = c[x[j].t].epoch, dbl = z == z2 && (x[i].t != x[j].t || x[i].s != x[j].s), sur = a < a2 && z2 < z;
        if (dbl || sur) { bad[x[i].v] = 1; sl += st[x[i].v]; bc_p(b, "slash validator %d: %s vote (votes %d and %d)\n", x[i].v, dbl ? "double" : "surround", i, j); }
    }
    int conf = 0; for (int i = 0; i < nc; i++) for (int j = i + 1; j < nc; j++) conf |= c[i].fin && c[j].fin && c[i].epoch == c[j].epoch;
    bc_p(b, "slashable stake: %.1f%%", 100.0 * (double)sl / (double)tot);
    if (conf) bc_p(b, "\nSAFETY BROKEN: two checkpoints finalized in the same epoch; at least one third of the stake is slashable (accountable safety)");
    return 1;
}

/* ---- participantes com falha ---- */
enum { BF_OK, BF_CRASH, BF_BYZ };
typedef struct { int n, nf; uint8_t f[64]; double drop; uint64_t s; long msgs; } BcNet;
static int bc_nodes(Bc *b, BcSpan in, BcNet *N) {
    memset(N, 0, sizeof *N); N->n = (int)bc_int(b, in, "nodes", 4, 1, 64); N->drop = bc_num(b, in, "drop", 0); N->s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    if (N->drop < 0 || N->drop >= 1) return bc_fail(b, "drop is a share from 0 to 1");
    static const char *const K[2] = {"crash", "byzantine"}; BcSpan L, v;
    for (int k = 0; k < 2; k++) if (bc_get(in, K[k], &L)) {
        if (*L.a != '[') return bc_fail(b, "%s is an array of node numbers", K[k]);
        for (const char *it = L.a; bc_next(L, &it, &v);) { const int i = atoi(bc_txt(b, v)); if (i < 0 || i >= N->n) return bc_fail(b, "%s: node out of range", K[k]); if (!N->f[i]) N->nf++; N->f[i] = (uint8_t)(k + 1); }
    }
    return 1;
}
static int bc_got(BcNet *N, int to, int from) { if (to == from) return 1; N->msgs++; return !(N->drop > 0) || bc_rnd01(&N->s) >= N->drop; }
static void bc_tolerance(Bc *b, const BcNet *N) { const int f = (N->n - 1) / 3; bc_p(b, "%d nodes, tolerates f=%d, %d faulty%s\n", N->n, f, N->nf, N->nf > f ? " (MORE than tolerated: agreement or progress may be lost)" : ""); }

/* ---- PBFT ----
 * Por pedido: pre-prepare, prepare, commit; sem quorum, troca de visao levando os certificados de "prepared". O primario bizantino
 * propoe A a metade e B a outra; os outros bizantinos confirmam a cada um o que ele quer ouvir. */
static int bc_op_pbft(Bc *b, BcSpan in) {
    BcNet N; if (!bc_nodes(b, in, &N)) return 0;
    const int n = N.n, R = (int)bc_int(b, in, "requests", 3, 1, 50), F = (n - 1) / 3, Q = (n + F) / 2 + 1, maxv = 4 * n + 20; const uint8_t *f = N.f; if (b->err[0]) return 0;
    bc_tolerance(b, &N); bc_p(b, "quorum %d\n", Q); int view = 0, broken = 0, stuck = 0;
    for (int r = 1; r <= R && !stuck && !broken; r++) {
        int dec[64], cert[64], certv[64], tries = 0; for (int i = 0; i < n; i++) { dec[i] = cert[i] = 0; certv[i] = -1; }
        for (;; view++, tries++) {
            if (tries > maxv) { stuck = 1; break; }
            const int p = view % n; int forced = 0, prop[64] = {0}, prep[64] = {0}, com = 0, h = 0, all = 1;
            if (tries) {      /* troca de visao: o novo primario junta Q mensagens e fica preso ao certificado mais novo que houver nelas; o bizantino escolhe primeiro as vazias */
                int got = 0, best = -1;
                for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n && got < Q; i++) {
                    const int empty = f[i] == BF_BYZ || !cert[i]; if (f[i] == BF_CRASH || (f[p] == BF_BYZ ? empty == pass : pass) || !bc_got(&N, p, i)) continue;
                    got++; if (!empty && certv[i] > best) { best = certv[i]; forced = cert[i]; }
                }
                if (got < Q) { bc_p(b, "request %d view %d: view change without a quorum\n", r, view); continue; }
            }
            if (f[p] == BF_CRASH) { bc_p(b, "request %d view %d: primary %d is down, timeout\n", r, view, p); continue; }
            for (int i = 0; i < n; i++) if (!f[i] && bc_got(&N, i, p)) prop[i] = forced ? forced : f[p] == BF_BYZ ? 1 + (h++ & 1) : 1;      /* 1 = o pedido do cliente (A), 2 = B */
            for (int i = 0; i < n; i++) { if (f[i] || !prop[i]) continue; int c = 0; for (int j = 0; j < n; j++) c += (f[j] == BF_BYZ || (!f[j] && prop[j] == prop[i])) && bc_got(&N, i, j); if (c >= Q) prep[i] = prop[i]; }
            for (int i = 0; i < n; i++) if (prep[i]) { cert[i] = prep[i]; certv[i] = view; }
            for (int i = 0; i < n; i++) { if (f[i] || !prep[i]) continue; int c = 0; for (int j = 0; j < n; j++) c += (f[j] == BF_BYZ || (!f[j] && prep[j] == prep[i])) && bc_got(&N, i, j); if (c >= Q) { if (dec[i] && dec[i] != prep[i]) broken = 1; dec[i] = prep[i]; com++; } }
            bc_p(b, "request %d view %d: primary %d%s, %d honest nodes committed\n", r, view, p, f[p] == BF_BYZ ? (forced ? " (byzantine, bound by a certificate)" : " (byzantine, sends two proposals)") : "", com);
            for (int i = 0; i < n; i++) all &= f[i] || dec[i];
            if (all) break;
        }
        int v = 0; for (int i = 0; i < n; i++) if (!f[i] && dec[i]) { if (v && v != dec[i]) broken = 1; v = dec[i]; }
        if (stuck) bc_p(b, "request %d: not decided by every honest node after %d views\n", r, tries); else bc_p(b, "request %d: decided %s\n", r, broken ? "DIFFERENT values" : v == 2 ? "B" : "A");
    }
    bc_p(b, "safety: %s\nprogress: %s\nmessages: %ld", broken ? "BROKEN, two honest nodes committed different values" : "kept", stuck ? "LOST" : "kept", N.msgs); return 1;
}

/* ---- Tendermint: rodadas com trava (lockedValue, validValue) e voto ponderado ----
 * A altura so termina quando todo honesto decidiu: quem ja decidiu continua votando, preso a propria trava. */
static int bc_op_tendermint(Bc *b, BcSpan in) {
    BcNet N; if (!bc_nodes(b, in, &N)) return 0;
    const int n = N.n, H = (int)bc_int(b, in, "heights", 3, 1, 50); const uint8_t *f = N.f; uint64_t pw[64], tot = 0, badp = 0; BcSpan P, v; for (int i = 0; i < n; i++) pw[i] = 1;
    if (bc_get(in, "power", &P)) { if (bc_len(P) != n) return bc_fail(b, "power needs one integer per node"); int i = 0; for (const char *it = P.a; bc_next(P, &it, &v); i++) { const long long x = atoll(bc_txt(b, v)); if (x < 1 || x > 1ll << 40) return bc_fail(b, "power from 1 to 2^40"); pw[i] = (uint64_t)x; } }
    if (b->err[0]) return 0;
    for (int i = 0; i < n; i++) { tot += pw[i]; if (f[i]) badp += pw[i]; }
    bc_p(b, "%d nodes, power %llu, faulty power %.1f%%%s\n", n, (unsigned long long)tot, 100.0 * (double)badp / (double)tot, badp * 3 >= tot ? " (one third or MORE: agreement or progress may be lost)" : "");
    int64_t pri[64] = {0}; int broken = 0, stuck = 0; uint8_t (*polka)[400] = bc_alloc(b, 64 * 400);
    for (int h = 1; h <= H && !broken && !stuck; h++) {
        int lv[64] = {0}, lr[64], vv[64] = {0}, vr[64], dec[64] = {0}, nv = 0, dv = 0, left = 1; memset(polka, 0, 64 * 400); for (int i = 0; i < n; i++) lr[i] = vr[i] = -1;
        for (int r = 0; left && !broken; r++) {
            if (r == 190) { stuck = 1; bc_p(b, "height %d: not decided by every honest node after %d rounds\n", h, r); break; }
            int p = 0, prop[64] = {0}, pvr = -1, pre[64] = {0}, cm[64] = {0}, now = 0; for (int i = 0; i < n; i++) { pri[i] += (int64_t)pw[i]; if (pri[i] > pri[p]) p = i; }
            pri[p] -= (int64_t)tot;      /* rodizio proporcional ao poder */
            if (f[p] != BF_CRASH) { int a, c; if (f[p] == BF_BYZ) { a = ++nv; c = ++nv; } else if (vv[p]) { a = c = vv[p]; pvr = vr[p]; } else a = c = ++nv; int q = 0; for (int i = 0; i < n; i++) if (!f[i] && bc_got(&N, i, p)) prop[i] = q++ & 1 ? c : a; }
            for (int i = 0; i < n; i++) if (!f[i] && prop[i] && (lr[i] < 0 || lv[i] == prop[i] || (pvr >= lr[i] && polka[i][prop[i]]))) pre[i] = prop[i];      /* so larga a trava por um certificado igual ou mais novo */
            for (int i = 0; i < n; i++) { if (f[i] || !prop[i]) continue; uint64_t w = 0; for (int j = 0; j < n; j++) if ((f[j] == BF_BYZ || (!f[j] && pre[j] == prop[i])) && bc_got(&N, i, j)) w += pw[j]; if (w * 3 > tot * 2) { cm[i] = lv[i] = vv[i] = prop[i]; lr[i] = vr[i] = r; polka[i][prop[i]] = 1; } }
            for (int i = 0; i < n; i++) { if (f[i] || !prop[i]) continue; uint64_t w = 0; for (int j = 0; j < n; j++) if ((f[j] == BF_BYZ || (!f[j] && cm[j] == prop[i])) && bc_got(&N, i, j)) w += pw[j]; if (w * 3 > tot * 2) { if (dv && dv != prop[i]) broken = 1; dv = prop[i]; if (!dec[i]) now++; dec[i] = prop[i]; } }
            for (int i = 0; i < n; i++) if (!f[i]) for (int j = 0; j < n; j++) if (!f[j] && cm[j] && bc_got(&N, i, j)) { polka[i][cm[j]] = 1; if (vr[i] < r) { vv[i] = cm[j]; vr[i] = r; } }      /* o certificado de prevotes circula */
            left = 0; for (int i = 0; i < n; i++) left += !f[i] && !dec[i];
            bc_p(b, "height %d round %d: proposer %d%s -> %d honest nodes decided, %d still to decide\n", h, r, p, f[p] == BF_CRASH ? " (down)" : f[p] == BF_BYZ ? " (byzantine, two proposals)" : "", now, left);
        }
    }
    bc_p(b, "safety: %s\nprogress: %s\nmessages: %ld\nfinality: immediate, a decided block is not reverted while faulty power stays under one third", broken ? "BROKEN, two values decided at the same height" : "kept", stuck ? "LOST" : "kept", N.msgs); return 1;
}

/* ---- HotStuff encadeado: um voto por visao, certificado levado pelo proximo lider, decisao com 3 visoes seguidas ---- */
typedef struct { int view, par; } BcHs;
static int bc_anc(const BcHs *x, int a, int y) { while (x[y].view > x[a].view) y = x[y].par; return y == a; }
static int bc_op_hotstuff(Bc *b, BcSpan in) {
    BcNet N; if (!bc_nodes(b, in, &N)) return 0;
    const int n = N.n, V = (int)bc_int(b, in, "views", 12, 3, 400), F = (n - 1) / 3, Q = (n + F) / 2 + 1; const uint8_t *f = N.f; if (b->err[0]) return 0;
    bc_tolerance(b, &N); BcHs *x = bc_alloc(b, sizeof *x * (size_t)(2 * V + 2)); uint8_t *incom = bc_alloc(b, (size_t)(2 * V + 2)); int nb = 1, high[64] = {0}, lock[64] = {0}, com[64] = {0}, broken = 0, qc = 0, latency = 0, ncom = 0;
    for (int v = 1; v <= V; v++) {
        const int L = v % n, nx = (v + 1) % n; if (f[L] == BF_CRASH) { bc_p(b, "view %d: leader %d down, timeout\n", v, L); qc = 0; continue; }
        /* o lider estende o certificado mais alto que conhece: o dos votos que recebeu ou o maior entre as mensagens de nova visao */
        int hq = f[L] ? 0 : high[L]; if (qc && x[qc].view > x[hq].view) hq = qc;
        for (int i = 0; i < n; i++) if (!f[i] && bc_got(&N, L, i) && x[high[i]].view > x[hq].view) hq = high[i];
        const int two = f[L] == BF_BYZ, a = nb++; x[a] = (BcHs){v, hq}; int c = a, cnt[2] = {0}, h = 0; if (two) { c = nb++; x[c] = (BcHs){v, hq}; }
        for (int i = 0; i < n; i++) {
            if (f[i] == BF_CRASH) continue;
            if (f[i] == BF_BYZ) { cnt[0] += bc_got(&N, nx, i); cnt[1] += bc_got(&N, nx, i); continue; }
            if (!bc_got(&N, i, L)) continue;
            const int which = two ? h++ & 1 : 0, y = which ? c : a, q1 = x[y].par, q2 = x[q1].par, q3 = x[q2].par;
            const int ok = bc_anc(x, lock[i], y) || x[q1].view > x[lock[i]].view;      /* regra de voto: seguranca ou progresso */
            if (x[q1].view > x[high[i]].view) high[i] = q1;
            if (x[q2].view > x[lock[i]].view) lock[i] = q2;
            if (q3 && x[q1].view == x[q2].view + 1 && x[q2].view == x[q3].view + 1 && x[q3].view > x[com[i]].view) { if (!bc_anc(x, com[i], q3)) broken = 1; com[i] = q3; if (!incom[q3]) { incom[q3] = 1; ncom++; latency += v - x[q3].view; } }
            if (ok) cnt[which] += bc_got(&N, nx, i);
        }
        qc = f[nx] == BF_CRASH ? 0 : cnt[0] >= Q ? a : two && cnt[1] >= Q ? c : 0;
        bc_p(b, "view %d: leader %d%s, block on view %d, certificate %s\n", v, L, two ? " (byzantine, two blocks)" : "", x[hq].view, qc ? "formed" : f[nx] == BF_CRASH ? "lost (next leader down)" : "not formed");
    }
    int top = 0, chain = 0; for (int i = 0; i < n; i++) { if (f[i]) continue; if (x[com[i]].view > x[top].view) top = com[i]; for (int j = 0; j < n; j++) if (!f[j] && x[com[i]].view <= x[com[j]].view && !bc_anc(x, com[i], com[j])) broken = 1; }
    for (int y = top; y; y = x[y].par) chain++;
    bc_p(b, "committed: %d blocks, last from view %d", chain, x[top].view); if (ncom) bc_p(b, ", %.1f views from proposal to commit", (double)latency / ncom);
    bc_p(b, "\nsafety: %s\nmessages: %ld (linear per view, against quadratic in PBFT)", broken ? "BROKEN" : "kept", N.msgs);
    if (!chain) bc_p(b, "\nno progress: a commit needs certificates in three consecutive views, so rotating leaders with regular faults can block it (two-chain variants and leader reputation reduce this)");
    return 1;
}

/* ---- consenso por grafo, estilo Narwhal/Bullshark: cada vertice aponta para n-f vertices da rodada anterior; ancoras a cada 2 rodadas ---- */
static int bc_op_dag_bft(Bc *b, BcSpan in) {
    BcNet N; if (!bc_nodes(b, in, &N)) return 0;
    const int n = N.n, R = (int)bc_int(b, in, "rounds", 8, 3, 60), F = (n - 1) / 3; const uint8_t *f = N.f; if (b->err[0]) return 0;
    bc_tolerance(b, &N); if (N.nf > F) { bc_p(b, "progress: LOST, no round reaches n-f vertices"); return 1; }
    uint64_t *e = bc_alloc(b, sizeof(uint64_t) * (size_t)((R + 1) * n)), alive = 0; for (int i = 0; i < n; i++) if (!f[i]) alive |= 1ull << i;      /* bizantino aqui = calado: a difusao confiavel impede dois vertices na mesma rodada */
    for (int r = 2; r <= R; r++) for (int i = 0; i < n; i++) { if (f[i]) continue; uint64_t m = 1ull << i; int k = 1; while (k < n - F) { const int j = bc_rndn(&N.s, n); if ((alive >> j & 1) && !(m >> j & 1)) { m |= 1ull << j; k++; } } e[r * n + i] = m; }
    /* dois observadores: um ve todos os votos, o outro perde ate F por rodada. A ordem de um tem de ser prefixo da do outro */
    int *ord[2], len[2] = {0}, anch[2] = {0};
    for (int o = 0; o < 2; o++) {
        ord[o] = bc_alloc(b, sizeof(int) * (size_t)((R + 1) * n)); uint64_t *done = bc_alloc(b, sizeof(uint64_t) * (size_t)(R + 1)); int last = 0;
        for (int r = 1; r + 1 <= R; r += 2) {
            const int L = (r / 2) % n; if (f[L]) continue;
            uint64_t vis = alive; if (o) for (int k = 0, c = __builtin_popcountll(alive); k < F && c > n - F; k++) { const int j = bc_rndn(&N.s, n); if (vis >> j & 1) { vis &= ~(1ull << j); c--; } }
            int votes = 0; for (int i = 0; i < n; i++) votes += (vis >> i & 1) && (e[(r + 1) * n + i] >> L & 1);
            if (votes < F + 1) continue;
            /* ancoras anteriores ainda sem ordem e alcancaveis entram antes, da mais velha para a mais nova */
            int st[64], ns = 0, cur = r; st[ns++] = r;
            for (int q = r - 2; q > last; q -= 2) { const int A = (q / 2) % n; if (f[A]) continue; uint64_t m = 1ull << ((cur / 2) % n); for (int t = cur; t > q; t--) { uint64_t w = 0; for (int i = 0; i < n; i++) if (m >> i & 1) w |= e[t * n + i]; m = w; } if (m >> A & 1) { st[ns++] = q; cur = q; } }
            while (ns--) {
                const int q = st[ns]; uint64_t lv[64] = {0}; lv[q] = 1ull << ((q / 2) % n);
                for (int t = q; t > 1; t--) for (int i = 0; i < n; i++) if (lv[t] >> i & 1) lv[t - 1] |= e[t * n + i];
                for (int t = 1; t <= q; t++) { for (int i = 0; i < n; i++) if ((lv[t] & ~done[t]) >> i & 1) ord[o][len[o]++] = t * 64 + i; done[t] |= lv[t]; }
                anch[o]++;
            }
            last = r;
        }
    }
    const int m = len[0] < len[1] ? len[0] : len[1]; int same = 1; for (int i = 0; i < m; i++) same &= ord[0][i] == ord[1][i];
    bc_p(b, "vertices: %d; anchors ordered: %d (full observer), %d (observer missing votes)\norder (round.node):", (n - N.nf) * R, anch[0], anch[1]); for (int i = 0; i < len[0] && i < 120; i++) bc_p(b, " %d.%d", ord[0][i] / 64, ord[0][i] % 64);
    bc_p(b, "\nboth observers agree on the common prefix of %d vertices: %s\nno extra messages for ordering: the votes are the edges of the graph", m, same ? "yes" : "NO"); return 1;
}
/* ---- GHOSTDAG: ordem para um grafo de blocos de prova de trabalho ---- */
#define BC_GD 512
typedef uint64_t BcSet[BC_GD / 64];
typedef struct { char id[32]; int npar, sp, score; BcSet past, blue; } BcGd;
static int bc_gd_before(const BcGd *g, int a, int c) { return g[a].score != g[c].score ? g[a].score < g[c].score : strcmp(g[a].id, g[c].id) < 0; }
static int bc_gd_merge(const BcGd *g, int c, int *ms) {      /* passado de c fora do passado do pai escolhido, em ordem */
    int m = 0; const BcGd *sp = &g[g[c].sp]; for (int i = 0; i < BC_GD; i++) if (bc_has(g[c].past, i) && !bc_has(sp->past, i) && i != g[c].sp) ms[m++] = i;
    for (int i = 1; i < m; i++) for (int j = i; j > 0 && bc_gd_before(g, ms[j], ms[j - 1]); j--) { const int t = ms[j]; ms[j] = ms[j - 1]; ms[j - 1] = t; }
    return m;
}
static int bc_op_ghostdag(Bc *b, BcSpan in) {
    BcSpan B, v, P, q; if (!bc_get(in, "blocks", &B)) return bc_fail(b, "missing blocks: [{id, parents:[..]}, ..], parents first");
    const int cnt = bc_len(B), K = (int)bc_int(b, in, "k", 3, 0, 100); if (b->err[0]) return 0;
    if (cnt < 1 || cnt >= BC_GD) return bc_fail(b, "from 1 to %d blocks", BC_GD - 1);
    BcGd *g = bc_alloc(b, sizeof *g * (size_t)(cnt + 1)); BcSet tips = {0}; int n = 0, *ms = bc_alloc(b, sizeof(int) * BC_GD);
    for (const char *it = B.a;; n++) {
        BcGd *x = &g[n]; int par[BC_GD]; const int virt = !bc_next(B, &it, &v); x->sp = -1;
        if (virt) { strcpy(x->id, "(virtual)"); for (int i = 0; i < n; i++) if (bc_has(tips, i)) par[x->npar++] = i; }
        else {
            snprintf(x->id, sizeof x->id, "%.31s", bc_str(b, v, "id", "")); if (!x->id[0]) return bc_fail(b, "block %d without id", n);
            for (int i = 0; i < n; i++) if (!strcmp(g[i].id, x->id)) return bc_fail(b, "repeated id %s", x->id);
            if (bc_get(v, "parents", &P)) for (const char *t = P.a; bc_next(P, &t, &q);) { const char *id = bc_txt(b, q); int k = -1; for (int i = 0; i < n; i++) if (!strcmp(g[i].id, id)) k = i; if (k < 0) return bc_fail(b, "parent %.31s of %s not seen before", id, x->id); if (x->npar < BC_GD) par[x->npar++] = k; }
            if (n && !x->npar) return bc_fail(b, "%s has no parents; only the first block may be the genesis", x->id);
            bc_set(tips, n);
        }
        for (int i = 0; i < x->npar; i++) { const int p = par[i]; if (!virt) tips[p / 64] &= ~(1ull << (p % 64)); for (int w = 0; w < BC_GD / 64; w++) x->past[w] |= g[p].past[w]; bc_set(x->past, p); if (x->sp < 0 || bc_gd_before(g, x->sp, p)) x->sp = p; }
        if (x->sp >= 0) {
            memcpy(x->blue, g[x->sp].blue, sizeof x->blue); bc_set(x->blue, x->sp); const int m = bc_gd_merge(g, n, ms);
            for (int i = 0; i < m; i++) { const int c = ms[i]; int ac = 0, ok = 1;      /* entra se nenhum azul ficar com mais de K azuis fora do seu passado e futuro */
                for (int y = 0; y < n && ok; y++) { if (!bc_has(x->blue, y) || bc_has(g[c].past, y) || bc_has(g[y].past, c)) continue; if (++ac > K) ok = 0; int ay = 0; for (int z = 0; z < n; z++) ay += bc_has(x->blue, z) && z != y && !bc_has(g[y].past, z) && !bc_has(g[z].past, y); if (ay + 1 > K) ok = 0; }
                if (ok) bc_set(x->blue, c); }
        }
        for (int w = 0; w < BC_GD / 64; w++) x->score += __builtin_popcountll(x->blue[w]);
        if (virt) break;
    }
    int chain[BC_GD], nc = 0, red = 0; for (int i = n; i >= 0; i = g[i].sp) chain[nc++] = i;
    bc_p(b, "k=%d, %d blocks\nselected chain:", K, n); for (int i = nc - 1; i > 0; i--) bc_p(b, " %s", g[chain[i]].id);
    bc_p(b, "\norder:"); for (int i = nc - 2; i >= 0; i--) { const int c = chain[i], m = bc_gd_merge(g, c, ms); bc_p(b, " %s", g[g[c].sp].id); for (int a = 0; a < m; a++) bc_p(b, " %s", g[ms[a]].id); }
    bc_p(b, "\nblue (well connected):"); for (int i = 0; i < n; i++) if (bc_has(g[n].blue, i)) bc_p(b, " %s", g[i].id);
    bc_p(b, "\nred (kept in the order, but no weight):"); for (int i = 0; i < n; i++) if (!bc_has(g[n].blue, i)) { bc_p(b, " %s", g[i].id); red++; }
    if (!red) bc_p(b, " none");
    return 1;
}

/* ---- sharding: risco de um comite e transferencia entre fragmentos por recibo ---- */
static double bc_lchoose(int n, int k) { return lgamma(n + 1.0) - lgamma(k + 1.0) - lgamma(n - k + 1.0); }
static double bc_hyper_tail(int n, int bad, int c, int from) { double p = 0; for (int x = from; x <= c && x <= bad; x++) if (c - x <= n - bad) p += exp(bc_lchoose(bad, x) + bc_lchoose(n - bad, c - x) - bc_lchoose(n, c)); return p > 1 ? 1 : p; }
static int bc_op_sharding(Bc *b, BcSpan in) {
    const int n = (int)bc_int(b, in, "validators", 1000, 4, 1000000), k = (int)bc_int(b, in, "shards", 10, 1, 10000), T = (int)bc_int(b, in, "transfers", 200, 0, 100000);
    const double q = bc_num(b, in, "byzantine", 0.25), th = bc_num(b, in, "threshold", 1.0 / 3), fail = bc_num(b, in, "fail", 0.1); uint64_t s = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62); if (b->err[0]) return 0;
    const int c = n / k, bad = (int)(q * n + 0.5); if (c < 1 || q < 0 || q > 1 || th <= 0 || th > 1 || fail < 0 || fail > 1) return bc_fail(b, "need validators >= shards, and byzantine, threshold and fail as shares from 0 to 1");
    const double p = bc_hyper_tail(n, bad, c, (int)ceil(th * c - 1e-9));
    int *a = bc_alloc(b, sizeof(int) * (size_t)n), worst = 0; for (int i = 0; i < n; i++) a[i] = i;
    for (int i = n - 1; i > 0; i--) { const int j = bc_rndn(&s, i + 1), t = a[i]; a[i] = a[j]; a[j] = t; }
    for (int i = 0; i < k; i++) { int m = 0; for (int j = 0; j < c; j++) m += a[i * c + j] < bad; if (m > worst) worst = m; }
    bc_p(b, "%d shards with %d validators each, %.1f%% faulty overall\nchance that a given shard reaches %.1f%% faulty: %.3g; any of the %d (upper bound): %.3g\nworst shard in this random draw: %d of %d faulty", k, c, 100 * q, 100 * th, p, k, p * k > 1 ? 1 : p * k, worst, c);
    /* transferencias: debita e emite recibo na origem; credita uma unica vez no destino; prazo vencido devolve */
    long long bal[2] = {1000000, 1000000}, gone = 0, extra = 0; int refunds = 0, dup = 0;
    for (int i = 0; i < T; i++) {
        const int o = bc_rndn(&s, 2), v = 1 + bc_rndn(&s, 100), lost = bc_rnd01(&s) < fail, twice = bc_rnd01(&s) < fail; bal[o] -= v;
        if (lost) { bal[o] += v; gone += v; refunds++; } else { bal[!o] += v; if (twice) { extra += v; dup++; } }
    }
    if (T) bc_p(b, "\n%d cross-shard transfers, %d lost messages and %d delivered twice\nreceipts with single use and refund: total 2000000 -> %lld\nsame messages without receipts: %lld destroyed by the losses and %lld created by the repetitions", T, refunds, dup, bal[0] + bal[1], gone, extra);
    bc_p(b, "\nthe draw must use randomness no validator can choose, and be redone often, or an adaptive attacker concentrates on one shard"); return 1;
}
