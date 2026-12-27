/* ---------- compute/chain_econ.c: nivel 6, economia e ataques com defesa ----------
 * Pontes, valor extraivel (MEV), oraculo de preco e revisao defensiva de contratos em Solidity. As contas servem para medir a exposicao de
 * um projeto proprio: tudo com numeros dados na entrada, sem rede. */

/* ---- ponte: mensagens provadas por Merkle sob uma raiz assinada; cada conferencia pode ser desligada para ver o estrago ---- */
enum { BB_REPLAY = 1, BB_ZERO = 2, BB_DOMAIN = 4, BB_FINAL = 8, BB_LIMIT = 16 };
typedef struct { uint32_t src, dst, nonce; uint64_t amt; } BcMsg;
typedef struct { int off, conf; uint8_t ok[8][32]; int nok; uint8_t done[32][32]; int nd; uint64_t minted, cap; const char *why; } BcBr;
static void bc_msg_hash(const BcMsg *m, int domain, uint8_t h[32]) { uint8_t t[24] = {0}; const uint32_t f[3] = {domain ? m->src : 0, domain ? m->dst : 0, m->nonce}; for (int i = 0; i < 12; i++) t[i] = (uint8_t)(f[i / 4] >> (8 * (i % 4))); for (int i = 0; i < 8; i++) t[12 + i] = (uint8_t)(m->amt >> (8 * i)); bc_mk_leaf(BM_SORTED, t, 20, h); }
static int bc_br_take(BcBr *R, const BcMsg *m, const uint8_t *root, uint8_t (*pr)[32], int np, int depth) {      /* root NULL = mensagem que ninguem provou: a consulta devolve a raiz zero */
    uint8_t h[32], o[32], z[32] = {0}, id[32]; bc_msg_hash(m, !(R->off & BB_DOMAIN), id); memcpy(h, id, 32);
    if (root) { for (int i = 0; i < np; i++) { bc_mk_node(BM_SORTED, h, pr[i], o); memcpy(h, o, 32); } if (memcmp(h, root, 32)) { R->why = "proof does not match the root"; return 0; } } else { root = z; if (!(R->off & BB_ZERO)) { R->why = "zero root is never accepted"; return 0; } }
    int k = 0; for (int i = 0; i < R->nok; i++) k |= !memcmp(R->ok[i], root, 32); if (!k && memcmp(root, z, 32)) { R->why = "root not signed"; return 0; }
    if (!(R->off & BB_DOMAIN) && m->dst != 2) { R->why = "message is for another chain"; return 0; }
    if (!(R->off & BB_FINAL) && depth < R->conf) { R->why = "deposit not final yet"; return 0; }
    if (!(R->off & BB_REPLAY)) { for (int i = 0; i < R->nd; i++) if (!memcmp(R->done[i], id, 32)) { R->why = "already processed"; return 0; } if (R->nd < 32) memcpy(R->done[R->nd++], id, 32); }
    if (!(R->off & BB_LIMIT) && R->minted + m->amt > R->cap) { R->why = "over the limit for the period"; return 0; }
    R->minted += m->amt; return 1;
}
static int bc_op_bridge(Bc *b, BcSpan in) {
    static const char *const K[5] = {"replay", "zero_root", "domain", "finality", "limit"}; int off = 0; BcSpan L, v; if (bc_get(in, "disable", &L)) for (const char *it = L.a; bc_next(L, &it, &v);) { const char *s = bc_txt(b, v); int f = 0; for (int i = 0; i < 5; i++) if (!strcmp(s, K[i])) f = 1 << i; if (!f) return bc_fail(b, "disable accepts replay, zero_root, domain, finality and limit"); off |= f; }
    const int n = (int)bc_int(b, in, "validators", 9, 1, 1000), t = (int)bc_int(b, in, "threshold", 6, 1, n), c = (int)bc_int(b, in, "compromised", 0, 0, n), conf = (int)bc_int(b, in, "confirmations", 32, 0, 100000), reorg = (int)bc_int(b, in, "reorg_depth", 6, 0, 100000); const uint64_t cap = (uint64_t)bc_int(b, in, "limit", 1000, 0, 1ll << 50); if (b->err[0]) return 0;
    static const char *const T[6] = {"normal deposit", "same message twice", "message nobody proved", "message of another chain", "deposit undone by a reorganization", "root signed by stolen keys"}; int bad = 0; bc_p(b, "bridge with %d of %d signers, %d confirmations\n", t, n, conf);
    for (int k = 0; k < 6; k++) {      /* cada cenario comeca do zero: 4 depositos de 100; o esperado e emitir so o que esta guardado na origem */
        BcBr R = {.off = off, .conf = conf, .cap = cap, .why = ""}; BcMsg m[4]; uint8_t h[4][32], root[32], pr[4][32], sd[4]; int np; uint64_t locked = 400; const int other = k == 3;
        for (int i = 0; i < 4; i++) { m[i] = (BcMsg){1, other ? 3 : 2, (uint32_t)i, 100}; bc_msg_hash(&m[i], !(off & BB_DOMAIN), h[i]); } bc_mk_root(BM_SORTED, h, 4, 0, pr, sd, &np, root, NULL); memcpy(R.ok[R.nok++], root, 32); if (other) locked = 0;
        if (k == 2) { BcMsg f = {1, 2, 99, 100000}; locked = 0; bc_br_take(&R, &f, NULL, NULL, 0, 1 << 20); }
        else if (k == 4) { const int seen = off & BB_FINAL ? 0 : conf; bc_br_take(&R, &m[0], root, pr, np, seen); if (reorg > seen) locked = 0; else if (!R.minted) locked = 0; }
        else if (k == 5) { locked = 0; if (c >= t) { BcMsg f = {1, 2, 77, 100000}; const uint64_t max = off & BB_LIMIT ? 100000 : cap; f.amt = max; bc_msg_hash(&f, !(off & BB_DOMAIN), root); memcpy(R.ok[R.nok++], root, 32); bc_br_take(&R, &f, root, NULL, 0, 1 << 20); } else R.why = "too few stolen keys to sign a root"; }
        else { bc_br_take(&R, &m[0], root, pr, np, 1 << 20); locked = k == 3 ? 0 : 100; if (k == 1) bc_br_take(&R, &m[0], root, pr, np, 1 << 20); }
        const int br = R.minted > locked; bad += br; bc_p(b, "%s: %s", T[k], br ? "BROKEN" : "safe"); if (br) bc_p(b, ", minted %llu against %llu locked", (unsigned long long)R.minted, (unsigned long long)locked); else if (R.why[0]) bc_p(b, " (%s)", R.why); bc_p(b, "\n");
    }
    bc_p(b, "%d of 6 scenarios break the invariant minted <= locked", bad); if (c >= t) bc_p(b, "\nstolen keys are not solved by any check: the limit only caps the loss; use independent signers and a delay for large amounts, or verify the consensus of the source chain (light client)"); return 1;
}

/* ---- formador de mercado de produto constante, sanduiche e oraculo ---- */
static double bc_amm(double x, double y, double dx, double fee) { const double e = dx * (1 - fee); return y * e / (x + e); }
/* maior entrada na frente da vitima que ainda deixa ela receber o minimo; devolve o lucro */
static double bc_sandwich(double x, double y, double dx, double fee, double minout, double *front, double *vout) {
    double lo = 0, hi = x * 100; for (int i = 0; i < 200; i++) { const double m = (lo + hi) / 2, o = bc_amm(x, y, m, fee); if (bc_amm(x + m, y - o, dx, fee) >= minout) lo = m; else hi = m; }
    double best = 0; *front = 0; *vout = bc_amm(x, y, dx, fee); for (int i = 1; i <= 400; i++) { const double f = lo * i / 400, o = bc_amm(x, y, f, fee), v = bc_amm(x + f, y - o, dx, fee), back = bc_amm(y - o - v, x + f + dx, o, fee), p = back - f; if (p > best) { best = p; *front = f; *vout = v; } } return best;
}
static int bc_op_mev(Bc *b, BcSpan in) {
    const double x = bc_num(b, in, "reserve_in", 1000000), y = bc_num(b, in, "reserve_out", 1000000), dx = bc_num(b, in, "trade", 10000), fee = bc_num(b, in, "fee_bps", 30) / 1e4, sl = bc_num(b, in, "slippage_bps", 100) / 1e4; if (b->err[0]) return 0; if (!(x > 0) || !(y > 0) || !(dx > 0) || fee < 0 || fee >= 1 || sl < 0 || sl > 1) return bc_fail(b, "reserves and trade must be positive, fee and slippage from 0 to 10000 bps");
    const double fair = bc_amm(x, y, dx, fee); double f, v; const double p = bc_sandwich(x, y, dx, fee, fair * (1 - sl), &f, &v); bc_p(b, "quote without interference: %.6g (price impact %.3f%%)\nminimum accepted with %.0f bps of slippage: %.6g\nworst ordering: the trade receives %.6g, loses %.3f%%; the one who orders gains %.6g", fair, 100 * (1 - fair / (dx * y / x * (1 - fee))), sl * 1e4, fair * (1 - sl), v, 100 * (1 - v / fair), p);
    bc_p(b, "\nexposure by slippage limit:"); static const int B[5] = {10, 50, 100, 300, 1000}; for (int i = 0; i < 5; i++) { bc_sandwich(x, y, dx, fee, fair * (1 - B[i] / 1e4), &f, &v); bc_p(b, " %d bps -> %.3f%%", B[i], 100 * (1 - v / fair)); }
    bc_p(b, "\ndefences: minimum output computed by the caller off chain (never inside the contract), short deadline, splitting large trades, commit and reveal, or one clearing price for the whole batch (order inside the batch stops mattering)"); return 1;
}
static int bc_op_oracle(Bc *b, BcSpan in) {
    const double x = bc_num(b, in, "reserve_token", 1000000), y = bc_num(b, in, "reserve_quote", 1000000), k = bc_num(b, in, "factor", 2), fee = bc_num(b, in, "fee_bps", 30) / 1e4; const int hold = (int)bc_int(b, in, "blocks_held", 1, 1, 1000000), win = (int)bc_int(b, in, "window_blocks", 150, 1, 1000000); if (b->err[0]) return 0; if (!(x > 0) || !(y > 0) || !(k > 1) || fee < 0 || fee >= 1) return bc_fail(b, "reserves must be positive and factor above 1");
    const double dy = y * (sqrt(k) - 1) / (1 - fee), out = bc_amm(y, x, dy, fee), back = bc_amm(x - out, y + dy, out, fee); const double w = hold < win ? hold : win, tw = 1 + (k - 1) * w / win, gm = pow(k, w / win);
    bc_p(b, "moving the spot price %.4gx takes %.6g of the quote asset for one moment (a flash loan covers it); undoing it at once costs only %.6g in fees\na contract that reads the spot price sees %.4gx\naverage over %d blocks, price held for %d: %.4gx (arithmetic mean), %.4gx (geometric mean)", k, dy, dy - back, k, win, hold, tw, gm);
    bc_p(b, "\ndefence: price from independent sources or a long average, a bound on the change per update, a staleness check, and no action that reads and uses the price in the same transaction that can move it"); return 1;
}

/* ---- revisao de Solidity por heuristica ----
 * Sem compilador: apaga comentarios e textos, acha contratos, variaveis de estado e funcoes, e procura padroes. Erra para os dois lados. */
typedef struct { const char *id, *sev, *what, *fix; } BcRule;
enum { RV_REENT, RV_ORIGIN, RV_UNCHECKED, RV_DELEGATE, RV_DESTRUCT, RV_RANDOM, RV_ARITH, RV_PRAGMA, RV_ACCESS, RV_INIT, RV_ECREC, RV_REPLAY, RV_PACKED, RV_LOOP, RV_PUSHPAY, RV_BALANCE, RV_SPOT, RV_ERC20, RV_SLIP, RV_DEADLINE, RV_DIVMUL, RV_SECRET, RV_NRULE };
static const BcRule BC_RULES[RV_NRULE] = {
    [RV_REENT] = {"reentrancy", "high", "state is written after an external call", "write the state before the call (checks, effects, interactions) and add a reentrancy guard; see op vm_demo reentrancy"},
    [RV_ORIGIN] = {"tx-origin", "high", "authorization by tx.origin: a contract called by the owner acts as the owner", "use msg.sender"},
    [RV_UNCHECKED] = {"unchecked-call", "medium", "the result of a low-level call is ignored", "check the returned bool and revert"},
    [RV_DELEGATE] = {"delegatecall", "high", "delegatecall runs foreign code over this storage", "fixed or allow-listed target, never one chosen by the caller"},
    [RV_DESTRUCT] = {"selfdestruct", "medium", "selfdestruct sends the whole balance out", "remove it; it also changed behaviour with EIP-6780"},
    [RV_RANDOM] = {"weak-randomness", "high", "block data used as randomness: the proposer and other contracts can predict or influence it", "commit and reveal, or a verifiable random function"},
    [RV_ARITH] = {"unchecked-arithmetic", "medium", "arithmetic without overflow checks", "Solidity 0.8 or later; keep unchecked blocks only with a written bound"},
    [RV_PRAGMA] = {"floating-pragma", "low", "compiler version not fixed", "pin the exact version that was tested"},
    [RV_ACCESS] = {"missing-access-control", "high", "sensitive function open to anyone", "add an owner or role check; two steps for ownership transfer"},
    [RV_INIT] = {"open-initializer", "high", "initializer can be called by anyone, or again", "initializer modifier, called in the deployment transaction; disable it in the logic contract"},
    [RV_ECREC] = {"ecrecover-zero", "high", "ecrecover returns address zero for an invalid signature", "reject address(0) and high-s values, or use an audited library"},
    [RV_REPLAY] = {"signature-replay", "high", "signature without a nonce, or not bound to chain and contract", "typed data (EIP-712) with chainId, contract, nonce and deadline; see op eip712"},
    [RV_PACKED] = {"packed-collision", "medium", "abi.encodePacked with several arguments inside a hash: different inputs can give the same bytes", "abi.encode"},
    [RV_LOOP] = {"unbounded-loop", "medium", "loop over an array that can grow past the block gas limit", "process in pages, or let each user claim"},
    [RV_PUSHPAY] = {"payment-in-loop", "medium", "payment inside a loop: one receiver that reverts blocks everyone", "each receiver withdraws (pull payments)"},
    [RV_BALANCE] = {"strict-balance", "medium", "equality with the contract balance can be broken by a forced transfer", "keep an internal counter, compare with >="},
    [RV_SPOT] = {"spot-price", "high", "price read from the current pool state can be moved in the same transaction", "independent source or long average; see op oracle"},
    [RV_ERC20] = {"unchecked-token-transfer", "medium", "token transfer without checking the result: some tokens return false instead of reverting", "safeTransfer wrappers"},
    [RV_SLIP] = {"no-slippage-limit", "high", "swap accepts any output", "minimum output computed by the caller; see op mev"},
    [RV_DEADLINE] = {"useless-deadline", "low", "block.timestamp as a deadline never expires", "deadline given by the caller"},
    [RV_DIVMUL] = {"divide-before-multiply", "low", "integer division before multiplication loses precision", "multiply first, and round against the user"},
    [RV_SECRET] = {"secret-on-chain", "high", "private does not hide data: anyone reads the storage", "never store secrets on chain; store a hash with salt if needed"} };
typedef struct { Bc *b; const char *src; int n, cnt[RV_NRULE]; char seen[4096]; } BcRv;
static int bc_line(const char *s, const char *p) { int l = 1; for (; s < p; s++) l += *s == '\n'; return l; }
static void bc_hit(BcRv *r, int k, const char *at, const char *fn) {
    const int ln = bc_line(r->src, at); char q[40]; snprintf(q, sizeof q, "|%d:%d|", k, ln); if (strstr(r->seen, q)) return;
    if (strlen(r->seen) + strlen(q) < sizeof r->seen) strcat(r->seen, q);
    r->n++; if (r->cnt[k]++ < 10) bc_p(r->b, "line %d [%s] %s%s%s: %s\n", ln, BC_RULES[k].sev, BC_RULES[k].id, fn ? " in " : "", fn ? fn : "", BC_RULES[k].what);
}
static int bc_idc(int c) { return isalnum(c) || c == '_' || c == '$'; }
/* proxima ocorrencia de w como palavra inteira (as pontas que sao letra) em [p, z) */
static const char *bc_wfind(const char *p, const char *z, const char *w) { const size_t l = strlen(w); for (; p + l <= z; p++) if (*p == *w && !memcmp(p, w, l) && !(bc_idc((unsigned char)w[0]) && p[-1] && bc_idc((unsigned char)p[-1])) && !(bc_idc((unsigned char)w[l - 1]) && p + l < z && bc_idc((unsigned char)p[l]))) return p; return NULL; }
static const char *bc_pair(const char *p, const char *z) { const char o = *p, c = o == '(' ? ')' : o == '{' ? '}' : ']'; int d = 0; for (; p < z; p++) { if (*p == o) d++; else if (*p == c && !--d) return p; } return z; }
static const char *bc_stmt(const char *p, const char *a) { while (p > a && p[-1] != ';' && p[-1] != '{' && p[-1] != '}') p--; while (isspace((unsigned char)*p)) p++; return p; }
static int bc_args(const char *p, const char *z) { int d = 0, n = 0, any = 0; for (p++; p < z; p++) { if (*p == '(' || *p == '[' || *p == '{') d++; else if (*p == ')' || *p == ']' || *p == '}') d--; else if (*p == ',' && !d) n++; if (!isspace((unsigned char)*p)) any = 1; } return any ? n + 1 : 0; }
/* escrita em variavel de estado dentro de [p, z)? devolve onde */
static const char *bc_swrite(const char *p, const char *z, char (*sv)[48], int ns) {
    for (int i = 0; i < ns; i++) for (const char *q = p; (q = bc_wfind(q, z, sv[i])); q++) {
        const char *st = q; while (st > p && isspace((unsigned char)st[-1])) st--; if ((st - p >= 2 && (!memcmp(st - 2, "++", 2) || !memcmp(st - 2, "--", 2))) || (st - p >= 6 && !memcmp(st - 6, "delete", 6))) return q; if (st > p && st[-1] == '.') continue;
        const char *e = q + strlen(sv[i]); for (;;) { while (e < z && isspace((unsigned char)*e)) e++; if (e < z && *e == '[') e = bc_pair(e, z) + 1; else if (e < z && *e == '.' && isalpha((unsigned char)e[1])) { e++; while (e < z && bc_idc((unsigned char)*e)) e++; } else break; }
        if (e + 1 < z && ((*e == '=' && e[1] != '=') || (strchr("+-*/|&^%", *e) && e[1] == '=') || !memcmp(e, "++", 2) || !memcmp(e, "--", 2))) return q;
        if (e - q > 5 && !memcmp(e - 5, ".push", 5)) return q;
    } return NULL;
}
static void bc_review_fn(BcRv *r, const char *nm, const char *hd, const char *bo, const char *z, char (*sv)[48], int ns, int old) {      /* hd = cabecalho, bo = '{' do corpo, z = '}' */
    const char *p, *q; const int ext = bc_wfind(hd, bo, "public") || bc_wfind(hd, bo, "external"), view = bc_wfind(hd, bo, "view") || bc_wfind(hd, bo, "pure"), guard = bc_wfind(hd, bo, "nonReentrant") != NULL, ctor = !strcmp(nm, "constructor"); char low[64]; int i; for (i = 0; nm[i] && i < 63; i++) low[i] = (char)tolower((unsigned char)nm[i]); low[i] = 0;
    /* chamada externa: .call, .send, .transfer de valor, delegatecall, ou metodo de interface sobre uma variavel */
    static const char *const X[] = {".call", ".delegatecall", ".send", ".safeTransfer", ".safeTransferFrom", ".transferFrom", ".onERC721Received", ".transfer"};
    for (size_t k = 0; k < sizeof X / sizeof X[0]; k++) for (p = bo; (p = bc_wfind(p, z, X[k])); p++) {
        const char *a = p + strlen(X[k]); if (*a == '{') a = bc_pair(a, z) + 1; while (a < z && isspace((unsigned char)*a)) a++; if (a >= z || *a != '(') continue; const char *e = bc_pair(a, z), *st = bc_stmt(p, bo + 1), *en = e; while (en < z && *en != ';') en++;
        const int na = bc_args(a, e), used = !strncmp(st, "require", 7) || !strncmp(st, "return", 6) || !strncmp(st, "if", 2) || !strncmp(st, "assert", 6) || memchr(st, '=', (size_t)(p - st)); const int eth = k == 7 && na == 1;
        if (!guard && !view && !eth && k != 2 && (q = bc_swrite(en, z, sv, ns))) bc_hit(r, RV_REENT, q, nm);
        if (k <= 2 && !used) bc_hit(r, RV_UNCHECKED, p, nm);
        if (k <= 2 && used && memchr(st, '(', 1) && !bc_wfind(en, z, "require") && !bc_wfind(en, z, "if") && !bc_wfind(en, z, "revert") && !bc_wfind(en, z, "return") && !bc_wfind(en, z, "functionCall")) bc_hit(r, RV_UNCHECKED, p, nm);      /* (bool ok, ) = ... e ok nunca e olhado */
        if (k == 1) bc_hit(r, RV_DELEGATE, p, nm);
        if ((k == 7 && na == 2 && !used) || (k == 5 && na == 3 && !used)) bc_hit(r, RV_ERC20, p, nm);
        for (const char *l = bo; (l = bc_wfind(l, p, "for")); l++) { const char *h = l + 3; while (isspace((unsigned char)*h)) h++; if (*h != '(') continue; h = bc_pair(h, z) + 1; while (h < z && isspace((unsigned char)*h)) h++; const char *le = *h == '{' ? bc_pair(h, z) : h + strcspn(h, ";"); if (h <= p && p < le && (eth || k <= 2)) bc_hit(r, RV_PUSHPAY, p, nm); }
    }
    for (p = bo; (p = bc_wfind(p, z, "tx.origin")); p++) { const char *st = bc_stmt(p, bo + 1); if (!bc_wfind(st, p + 40 < z ? p + 40 : z, "msg.sender")) bc_hit(r, RV_ORIGIN, p, nm); }      /* tx.origin == msg.sender so barra contratos */
    for (int k = 0; k < 2; k++) if ((p = bc_wfind(bo, z, k ? "suicide" : "selfdestruct"))) bc_hit(r, RV_DESTRUCT, p, nm);
    static const char *const RN[] = {"block.timestamp", "block.difficulty", "block.prevrandao", "blockhash", "block.number", "now"};
    for (size_t k = 0; k < 6; k++) for (p = bo; (p = bc_wfind(p, z, RN[k])); p++) { const char *st = bc_stmt(p, bo + 1), *en = p; while (en < z && *en != ';') en++; if (bc_wfind(st, en, "keccak256") || memchr(st, '%', (size_t)(en - st)) || k == 2) bc_hit(r, RV_RANDOM, p, nm); if (!k && (q = strstr(st, "swap")) && q < p) bc_hit(r, RV_DEADLINE, p, nm); }
    if ((p = bc_wfind(bo, z, "unchecked")) && !old) bc_hit(r, RV_ARITH, p, nm);
    const int sender = bc_wfind(bo, z, "msg.sender") || bc_wfind(bo, z, "_msgSender") || bc_wfind(bo, z, "_checkOwner") || bc_wfind(bo, z, "_checkRole"); int mod = guard; { const char *h = bc_pair(strchr(hd, '('), bo) + 1; static const char *const KW[] = {"public", "external", "internal", "private", "view", "pure", "payable", "virtual", "override", "returns", "nonReentrant", "whenNotPaused", "whenPaused"}; mod = 0; while (h < bo) { if (!isalpha((unsigned char)*h) && *h != '_') { if (*h == '(') h = bc_pair(h, bo); h++; continue; } const char *e = h; while (e < bo && bc_idc((unsigned char)*e)) e++; int kw = 0; for (size_t k = 0; k < sizeof KW / sizeof KW[0]; k++) kw |= strlen(KW[k]) == (size_t)(e - h) && !memcmp(KW[k], h, (size_t)(e - h)); if (!kw) mod = 1; h = e; } }
    const int init = !strncmp(low, "initialize", 10) || !strcmp(low, "init"); static const char *const S[] = {"mint", "withdrawall", "setowner", "transferownership", "changeowner", "setadmin", "setimplementation", "upgradeto", "upgrade", "pause", "unpause", "setfee", "setprice", "setoracle", "kill", "destroy", "sweep", "emergencywithdraw", "setminter", "drain"}; int sens = 0; for (size_t k = 0; k < sizeof S / sizeof S[0]; k++) sens |= !strcmp(low, S[k]);
    if (ext && !view && !ctor && !mod && !sender) { if (init) bc_hit(r, RV_INIT, hd, nm); else if (sens || bc_wfind(bo, z, "selfdestruct")) bc_hit(r, RV_ACCESS, hd, nm); }
    if (init && ext && !mod && sender && !bc_wfind(bo, z, "require") && !bc_wfind(bo, z, "revert")) bc_hit(r, RV_INIT, hd, nm);
    if ((p = bc_wfind(bo, z, "ecrecover")) && !bc_wfind(bo, z, "address(0)") && !bc_wfind(bo, z, "address(0x0)")) bc_hit(r, RV_ECREC, p, nm);
    if (!p) p = bc_wfind(bo, z, "ECDSA.recover");
    if (p) { int nn = 0; for (q = hd; q < z; q++) nn |= !strncasecmp(q, "nonce", 5) || !strncasecmp(q, "usedHash", 8) || !strncasecmp(q, "usedSig", 7); if (!nn || (!bc_wfind(bo, z, "block.chainid") && !bc_wfind(bo, z, "DOMAIN_SEPARATOR") && !bc_wfind(bo, z, "_hashTypedDataV4") && !bc_wfind(bo, z, "_domainSeparatorV4"))) bc_hit(r, RV_REPLAY, p, nm); }
    for (p = bo; (p = bc_wfind(p, z, "abi.encodePacked")); p++) { const char *a = strchr(p, '('); if (a && a < z && bc_args(a, bc_pair(a, z)) > 1 && bc_wfind(bc_stmt(p, bo + 1), p, "keccak256")) { const char *e = bc_pair(a, z); int txt = 0; for (q = a; q < e; q++) txt |= *q == '\x01'; if (!txt) bc_hit(r, RV_PACKED, p, nm); } }
    for (p = bo; (p = bc_wfind(p, z, "for")); p++) { const char *h = p + 3; while (isspace((unsigned char)*h)) h++; if (*h != '(') continue; const char *e = bc_pair(h, z); for (int k = 0; k < ns; k++) if ((q = bc_wfind(h, e, sv[k])) && !strncmp(q + strlen(sv[k]), ".length", 7)) bc_hit(r, RV_LOOP, p, nm); }
    for (p = bo; (p = strstr(p, "address(this).balance")) && p < z; p++) { q = p + 21; while (isspace((unsigned char)*q)) q++; const char *l = p; while (l > bo && isspace((unsigned char)l[-1])) l--; if (!strncmp(q, "==", 2) || !strncmp(l - 2, "==", 2)) bc_hit(r, RV_BALANCE, p, nm); }
    for (int k = 0; k < 2; k++) if ((p = bc_wfind(bo, z, k ? "slot0" : "getReserves"))) bc_hit(r, RV_SPOT, p, nm);
    for (p = bo; (p = strstr(p, "swapExact")) && p < z; p++) { const char *a = p + strcspn(p, "({;"); if (a < z && *a == '(') { const char *c = a + 1, *e = bc_pair(a, z); int d = 0; for (q = a + 1; q <= e; q++) { if (*q == '(' || *q == '[') d++; else if ((*q == ')' || *q == ']') && q < e) d--; if ((*q == ',' && !d) || q == e) { while (isspace((unsigned char)*c)) c++; const char *t = q; while (t > c && isspace((unsigned char)t[-1])) t--; if (t - c == 1 && *c == '0') bc_hit(r, RV_SLIP, p, nm); c = q + 1; } } } }
    if ((p = strstr(bo, "amountOutMinimum")) && p < z) { p += 16; while (isspace((unsigned char)*p) || *p == ':') p++; if (*p == '0' && !isalnum((unsigned char)p[1])) bc_hit(r, RV_SLIP, p, nm); }
    for (p = bo + 1; p < z; p++) if (*p == '/' && p[1] != '=') { int d = 0; for (q = p + 1; q < z && *q != ';' && *q != ',' && *q != '+' && *q != '-' && *q != '?' && *q != '<' && *q != '>' && *q != '='; q++) { if (*q == '(') d++; else if (*q == ')' && --d < -1) break; else if (*q == '*' && q[1] != '*' && q[-1] != '*' && d <= 0) { bc_hit(r, RV_DIVMUL, p, nm); break; } } }
}
static int bc_op_review(Bc *b, BcSpan in) {
    BcSpan v; char *s; const char *path = bc_str(b, in, "file_path", NULL); size_t n;
    if (path) { struct stat st; FILE *f; if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size > 2000000 || !(f = fopen(path, "rb"))) return bc_fail(b, "cannot read %.180s (a file up to 2 MB)", path); s = bc_alloc(b, (size_t)st.st_size + 66); n = fread(s + 1, 1, (size_t)st.st_size, f); fclose(f); }
    else { if (!bc_get(in, "source", &v)) return bc_fail(b, "give source (Solidity text) or file_path"); const char *t = bc_txt(b, v); n = strlen(t); s = bc_alloc(b, n + 66); memcpy(s + 1, t, n); }
    s++; for (size_t i = 0; i < n; i++) if (!s[i]) s[i] = ' ';
    n = strlen(s); const char *z = s + n; BcRv r = {.b = b, .src = s};      /* um zero antes e folga depois: as buscas olham o vizinho */
    for (size_t i = 0; i < n; i++) {      /* comentarios viram espaco; textos viram \x01, mantendo as linhas */
        if (s[i] == '/' && s[i + 1] == '/') while (i < n && s[i] != '\n') s[i++] = ' ';
        else if (s[i] == '/' && s[i + 1] == '*') { const char *e = strstr(s + i + 2, "*/"); const size_t k = e ? (size_t)(e - s) + 2 : n; for (; i < k; i++) if (s[i] != '\n') s[i] = ' '; i--; }
        else if (s[i] == '"' || s[i] == '\'') { const char c = s[i]; for (i++; i < n && s[i] != c && s[i] != '\n'; i++) { if (s[i] == '\\' && i + 1 < n) s[i++] = 1; s[i] = 1; } }
    }
    int old = 0; const char *p = bc_wfind(s, z, "pragma"); if (p && (p = bc_wfind(p, z, "solidity"))) { const char *e = p + strcspn(p, ";"), *d = p; while (d < e && !isdigit((unsigned char)*d)) d++; if (d[0] == '0' && d[1] == '.' && atoi(d + 2) < 8) { old = 1; if (!strstr(s, "SafeMath")) bc_hit(&r, RV_ARITH, p, NULL); } if (memchr(p, '^', (size_t)(e - p)) || memchr(p, '>', (size_t)(e - p))) bc_hit(&r, RV_PRAGMA, p, NULL); }
    static char sv[256][48]; int nf = 0, nct = 0;
    for (p = s; p < z;) {
        const char *c = NULL; for (int k = 0; k < 2; k++) { const char *q = bc_wfind(p, z, k ? "library" : "contract"); if (q && (!c || q < c)) c = q; } if (!c) break;
        const char *o = c + strcspn(c, "{;"); if (o >= z || *o == ';') { p = o < z ? o + 1 : z; continue; } const char *ce = bc_pair(o, z); int ns = 0; nct++;
        for (int pass = 0; pass < 2; pass++) for (const char *q = o + 1; q < ce;) {      /* 1a volta: variaveis de estado; 2a: funcoes */
            while (q < ce && (isspace((unsigned char)*q) || *q == ';' || *q == '}')) q++;
            if (q >= ce) break;
            const char *e = q; int d = 0; while (e < ce && !((*e == ';' || *e == '{') && !d)) { if (*e == '(' || *e == '[') d++; else if (*e == ')' || *e == ']') d--; e++; }
            const int fn = !strncmp(q, "function", 8) || !strncmp(q, "constructor", 11) || !strncmp(q, "receive", 7) || !strncmp(q, "fallback", 8), decl = fn || !strncmp(q, "event", 5) || !strncmp(q, "error", 5) || !strncmp(q, "modifier", 8) || !strncmp(q, "struct", 6) || !strncmp(q, "enum", 4) || !strncmp(q, "using", 5) || !strncmp(q, "type ", 5);
            const char *end = e < ce && *e == '{' ? bc_pair(e, ce) : e;
            if (!pass && !decl && *e == ';') { const char *t = q, *x = e; int dd = 0; for (const char *y = q; y < e; y++) { if (*y == '(' || *y == '[') dd++; else if (*y == ')' || *y == ']') dd--; else if (*y == '=' && !dd && y[1] != '>') { x = y; break; } } while (x > t && isspace((unsigned char)x[-1])) x--; const char *a = x; while (a > t && bc_idc((unsigned char)a[-1])) a--; if (ns < 256 && x - a > 0 && x - a < 48 && a > t && !bc_wfind(q, a, "constant") && !bc_wfind(q, a, "immutable")) { snprintf(sv[ns], 48, "%.*s", (int)(x - a), a); char l[48]; int i; for (i = 0; sv[ns][i]; i++) l[i] = (char)tolower((unsigned char)sv[ns][i]); l[i] = 0; if (strstr(l, "password") || strstr(l, "secret") || strstr(l, "privatekey") || strstr(l, "seedphrase") || strstr(l, "mnemonic")) bc_hit(&r, RV_SECRET, a, NULL); ns++; } }
            if (pass && fn && e < ce && *e == '{' && memchr(q, '(', (size_t)(e - q))) { char nm[64]; const char *a = q; if (!strncmp(q, "function", 8)) { a += 8; while (isspace((unsigned char)*a)) a++; } int i = 0; while (i < 63 && bc_idc((unsigned char)a[i])) { nm[i] = a[i]; i++; } nm[i] = 0; nf++; bc_review_fn(&r, nm, q, e, end, sv, ns, old); }
            q = end + 1;
        }
        p = ce < z ? ce + 1 : z;
    }
    if (!nct) return bc_fail(b, "no Solidity contract found in the text");
    bc_p(b, "%s%d finding(s) in %d contract(s), %d function(s) with a body\n", r.n ? "" : "no pattern matched. ", r.n, nct, nf); int hdr = 0; for (int k = 0; k < RV_NRULE; k++) if (r.cnt[k]) bc_p(b, "%s%s: %s\n", hdr++ ? "" : "how to fix:\n", BC_RULES[k].id, BC_RULES[k].fix);
    bc_p(b, "text heuristics: they miss flaws of logic and across contracts, and can be wrong; confirm each one in the code. This is not an audit"); return 1;
}
