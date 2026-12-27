/* ---------- compute/chain_tx.c: enderecos, transacoes, contas, abstracao de conta e carteiras ----------
 * Modelo UTXO e modelo de conta, resumos que se assinam (a assinatura em si e de outro modulo, por g_bc_sig_verify), codificacao de
 * chamadas, EIP-712, operacoes de usuario (ERC-4337) e derivacao deterministica (BIP39, BIP32, BIP44). Nunca gera chave. */

/* ---- enderecos ---- */
static void bc_eip55(const uint8_t a[20], char o[43]) {
    char h[41]; uint8_t k[32]; bc_hexs(a, 20, h); bc_keccak256(h, 40, k); strcpy(o, "0x");
    for (int i = 0; i < 40; i++) { const int n = i & 1 ? k[i / 2] & 15 : k[i / 2] >> 4; o[2 + i] = n >= 8 ? (char)toupper((unsigned char)h[i]) : h[i]; }
    o[42] = 0;
}
static int bc_addr(Bc *b, BcSpan v, const char *what, uint8_t o[20]) {      /* 20 bytes; com maiusculas e minusculas, confere o EIP-55 */
    BcBytes d; if (!bc_hexarg(b, v, what, 20, &d)) return 0;
    memcpy(o, d.p, 20); const char *s = bc_txt(b, v); if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    int up = 0, lo = 0; for (const char *p = s; *p; p++) { if (*p >= 'A' && *p <= 'F') up = 1; if (*p >= 'a' && *p <= 'f') lo = 1; }
    char e[43]; bc_eip55(o, e); if (up && lo && strcmp(e + 2, s)) return bc_fail(b, "%s: wrong EIP-55 checksum (mistyped address?)", what);
    return 1;
}
static int bc_addrkey(Bc *b, BcSpan in, const char *k, uint8_t o[20]) { BcSpan v; return bc_get(in, k, &v) ? bc_addr(b, v, k, o) : bc_fail(b, "missing %s", k); }
static void bc_create(const uint8_t from[20], BcU nonce, uint8_t o[20]) { BcBytes t = {0}, r = {0}; uint8_t h[32]; bc_rlp_str(&t, from, 20); bc_rlp_u(&t, nonce); bc_rlp_wrap(&r, &t); bc_keccak256(r.p, r.n, h); memcpy(o, h + 12, 20); bc_bfree(&t); bc_bfree(&r); }
static void bc_create2(const uint8_t from[20], const uint8_t salt[32], const uint8_t init[32], uint8_t o[20]) { uint8_t t[85], h[32]; t[0] = 0xff; memcpy(t + 1, from, 20); memcpy(t + 21, salt, 32); memcpy(t + 53, init, 32); bc_keccak256(t, 85, h); memcpy(o, h + 12, 20); }
static int bc_op_address(Bc *b, BcSpan in) {
    BcSpan v; BcBytes d; char s[120]; uint8_t a[20], h[32];
    if (bc_get(in, "pubkey", &v)) {
        if (!bc_hexarg(b, v, "pubkey", 0, &d)) return 0;
        const int comp = d.n == 33 && (d.p[0] == 2 || d.p[0] == 3), full = d.n == 65 && d.p[0] == 4; if (!comp && !full) return bc_fail(b, "pubkey must be a secp256k1 key: 33 bytes (02/03..) or 65 bytes (04..)");
        const int test = bc_flag(b, in, "testnet", 1); uint8_t p[21]; p[0] = test ? 0x6f : 0; bc_hash160(d.p, d.n, p + 1); bc_b58enc(p, 21, s, sizeof s); bc_p(b, "p2pkh: %s", s);
        if (comp) { bc_segwit_enc(test ? "tb" : "bc", 0, p + 1, 20, s, sizeof s); bc_p(b, "\np2wpkh: %s", s); uint8_t r[22] = {0, 20}, q[21]; memcpy(r + 2, p + 1, 20); q[0] = test ? 0xc4 : 5; bc_hash160(r, 22, q + 1); bc_b58enc(q, 21, s, sizeof s); bc_p(b, "\np2sh-p2wpkh: %s", s); }
        if (full) { bc_keccak256(d.p + 1, 64, h); bc_eip55(h + 12, s); bc_p(b, "\naccount (EIP-55): %s", s); } else bc_p(b, "\naccount address: needs the 65-byte uncompressed key");
        bc_p(b, "\nnetwork: %s", test ? "test (testnet:false for the main format)" : "main format"); return 1;
    }
    if (bc_get(in, "check", &v)) {
        const char *t = bc_txt(b, v); char hrp[16]; uint8_t pr[128]; int ver;
        if (t[0] == '0' && t[1] == 'x') { if (!bc_addr(b, v, "address", a)) return 0; bc_eip55(a, s); bc_p(b, "valid account address: %s%s", s, strcmp(s, t) ? " (written without checksum)" : ""); return 1; }
        int n = bc_segwit_dec(t, hrp, &ver, pr); if (n > 0) { bc_p(b, "valid segwit address: prefix %s, version %d (%s), program 0x", hrp, ver, ver == 0 ? n == 20 ? "p2wpkh" : "p2wsh" : ver == 1 && n == 32 ? "p2tr" : "future"); bc_phex(b, pr, (size_t)n); return 1; }
        n = bc_b58dec(t, pr, sizeof pr); if (n == 21) { bc_p(b, "valid Base58Check address: version 0x%02x (%s), hash 0x", pr[0], pr[0] == 0 ? "p2pkh" : pr[0] == 5 ? "p2sh" : pr[0] == 0x6f ? "p2pkh test" : pr[0] == 0xc4 ? "p2sh test" : "other"); bc_phex(b, pr + 1, 20); return 1; }
        bc_p(b, "invalid address (checksum or format)"); return 1;
    }
    if (bc_get(in, "witness_program", &v)) { if (!bc_hexarg(b, v, "witness_program", 0, &d)) return 0; const int ver = (int)bc_int(b, in, "version", 1, 0, 16); if (!bc_segwit_enc(bc_str(b, in, "hrp", "tb"), ver, d.p, d.n, s, sizeof s)) return bc_fail(b, "invalid witness program"); bc_p(b, "%s", s); return 1; }
    if (bc_get(in, "deployer", &v)) {
        if (!bc_addr(b, v, "deployer", a)) return 0;
        if (bc_get(in, "salt", &v)) { BcBytes sl, ic; if (!bc_hexarg(b, v, "salt", 32, &sl)) return 0; if (bc_get(in, "init_code_hash", &v)) { if (!bc_hexarg(b, v, "init_code_hash", 32, &ic)) return 0; memcpy(h, ic.p, 32); } else { if (!bc_hexkey(b, in, "init_code", 0, &ic)) return 0; bc_keccak256(ic.p, ic.n, h); } bc_create2(a, sl.p, h, a); }
        else bc_create(a, bc_uarg(b, in, "nonce", 0), a);
        bc_eip55(a, s); bc_p(b, "contract address: %s", s); return 1;
    }
    return bc_fail(b, "give pubkey, check, witness_program or deployer");
}
static int bc_op_hash(Bc *b, BcSpan in) {
    BcSpan v; BcBytes d; uint8_t h[64]; if (!bc_get(in, "data", &v)) return bc_fail(b, "missing data (text or 0x bytes)");
    if (!bc_data(b, v, "data", &d)) return 0;
    bc_keccak256(d.p, d.n, h); bc_p(b, "keccak256: "); bc_phex(b, h, 32); bc_p(b, " (selector 0x"); bc_phex(b, h, 4); bc_p(b, ")");
    bc_sha3_256(d.p, d.n, h); bc_p(b, "\nsha3-256: "); bc_phex(b, h, 32); bc_sha256(d.p, d.n, h); bc_p(b, "\nsha256: "); bc_phex(b, h, 32);
    bc_sha256d(d.p, d.n, h); bc_p(b, "\nsha256d: "); bc_phex(b, h, 32); bc_ripemd160(d.p, d.n, h); bc_p(b, "\nripemd160: "); bc_phex(b, h, 20);
    bc_hash160(d.p, d.n, h); bc_p(b, "\nhash160: "); bc_phex(b, h, 20); bc_sha512(d.p, d.n, h); bc_p(b, "\nsha512: "); bc_phex(b, h, 64); return 1;
}

/* ---- transacao UTXO: leitura, txid e resumos de assinatura ---- */
typedef struct { const uint8_t *id; uint32_t vout, seq; const uint8_t *sc; size_t ns; } BcIn;
typedef struct { uint64_t val; const uint8_t *sc; size_t ns; } BcOut;
typedef struct { uint32_t ver, lock; int nin, nout, wit; BcIn *in; BcOut *out; } BcTx;
static int bc_varint(const uint8_t *p, size_t n, size_t *o, uint64_t *v) {
    if (*o >= n) return 0;
    const uint8_t x = p[(*o)++]; const int k = x < 0xfd ? 0 : x == 0xfd ? 2 : x == 0xfe ? 4 : 8; if (!k) { *v = x; return 1; }
    if (n - *o < (size_t)k) return 0;
    *v = 0; for (int i = 0; i < k; i++) *v |= (uint64_t)p[(*o)++] << (8 * i);
    return k == 2 ? *v >= 0xfd : k == 4 ? *v > 0xffff : *v > 0xffffffff;
}
static void bc_putvar(BcBytes *o, uint64_t v) { if (v < 0xfd) bc_put(o, (unsigned)v); else if (v <= 0xffff) { bc_put(o, 0xfd); bc_le(o, v, 2); } else if (v <= 0xffffffff) { bc_put(o, 0xfe); bc_le(o, v, 4); } else { bc_put(o, 0xff); bc_le(o, v, 8); } }
static uint64_t bc_rle(const uint8_t *p, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i); return v; }
static int bc_tx_parse(Bc *b, const uint8_t *p, size_t n, BcTx *t) {
    size_t o = 4; uint64_t c, l; memset(t, 0, sizeof *t); if (n < 10) return bc_fail(b, "transaction too short");
    t->ver = (uint32_t)bc_rle(p, 4); if (p[4] == 0 && p[5] == 1) { t->wit = 1; o = 6; }
#define BC_BAD return bc_fail(b, "malformed transaction at byte %zu", o)
    if (!bc_varint(p, n, &o, &c) || c > n / 41) BC_BAD;
    t->nin = (int)c; t->in = bc_alloc(b, sizeof(BcIn) * (size_t)(c + 1));
    for (int i = 0; i < t->nin; i++) { BcIn *x = &t->in[i]; if (n - o < 36) BC_BAD; x->id = p + o; x->vout = (uint32_t)bc_rle(p + o + 32, 4); o += 36; if (!bc_varint(p, n, &o, &l) || n - o < 4 || l > n - o - 4) BC_BAD; x->sc = p + o; x->ns = (size_t)l; o += l; x->seq = (uint32_t)bc_rle(p + o, 4); o += 4; }
    if (!bc_varint(p, n, &o, &c) || c > n / 9) BC_BAD;
    t->nout = (int)c; t->out = bc_alloc(b, sizeof(BcOut) * (size_t)(c + 1));
    for (int i = 0; i < t->nout; i++) { BcOut *x = &t->out[i]; if (n - o < 8) BC_BAD; x->val = bc_rle(p + o, 8); o += 8; if (!bc_varint(p, n, &o, &l) || l > n - o) BC_BAD; x->sc = p + o; x->ns = (size_t)l; o += l; }
    if (t->wit) for (int i = 0; i < t->nin; i++) { if (!bc_varint(p, n, &o, &c)) BC_BAD; while (c--) { if (!bc_varint(p, n, &o, &l) || l > n - o) BC_BAD; o += l; } }
    if (n - o != 4) BC_BAD;
#undef BC_BAD
    t->lock = (uint32_t)bc_rle(p + o, 4); return 1;
}
/* serializa sem testemunha; idx >= 0: forma do resumo legado SIGHASH_ALL, com sc no lugar do script da entrada idx */
static void bc_tx_ser(const BcTx *t, int idx, const uint8_t *sc, size_t ns, BcBytes *o) {
    bc_le(o, t->ver, 4); bc_putvar(o, (uint64_t)t->nin);
    for (int i = 0; i < t->nin; i++) { const BcIn *x = &t->in[i]; bc_add(o, x->id, 32); bc_le(o, x->vout, 4); if (idx < 0) { bc_putvar(o, x->ns); bc_add(o, x->sc, x->ns); } else if (i == idx) { bc_putvar(o, ns); bc_add(o, sc, ns); } else bc_put(o, 0); bc_le(o, x->seq, 4); }
    bc_putvar(o, (uint64_t)t->nout); for (int i = 0; i < t->nout; i++) { bc_le(o, t->out[i].val, 8); bc_putvar(o, t->out[i].ns); bc_add(o, t->out[i].sc, t->out[i].ns); }
    bc_le(o, t->lock, 4); if (idx >= 0) bc_le(o, 1, 4);
}
static void bc_bip143(const BcTx *t, int idx, const uint8_t *sc, size_t ns, uint64_t amount, uint8_t out[32]) {      /* SIGHASH_ALL */
    BcBytes a = {0}, s = {0}, q = {0}, m = {0}; uint8_t h[32];
    for (int i = 0; i < t->nin; i++) { bc_add(&a, t->in[i].id, 32); bc_le(&a, t->in[i].vout, 4); bc_le(&s, t->in[i].seq, 4); }
    for (int i = 0; i < t->nout; i++) { bc_le(&q, t->out[i].val, 8); bc_putvar(&q, t->out[i].ns); bc_add(&q, t->out[i].sc, t->out[i].ns); }
    bc_le(&m, t->ver, 4); bc_sha256d(a.p, a.n, h); bc_add(&m, h, 32); bc_sha256d(s.p, s.n, h); bc_add(&m, h, 32);
    bc_add(&m, t->in[idx].id, 32); bc_le(&m, t->in[idx].vout, 4); bc_putvar(&m, ns); bc_add(&m, sc, ns); bc_le(&m, amount, 8); bc_le(&m, t->in[idx].seq, 4);
    bc_sha256d(q.p, q.n, h); bc_add(&m, h, 32); bc_le(&m, t->lock, 4); bc_le(&m, 1, 4); bc_sha256d(m.p, m.n, out);
    bc_bfree(&a); bc_bfree(&s); bc_bfree(&q); bc_bfree(&m);
}
static int bc_op_utxo_tx(Bc *b, BcSpan in) {
    BcBytes r, sc, s = {0}; BcTx t; uint8_t h[32]; if (!bc_hexkey(b, in, "raw", 0, &r) || !bc_tx_parse(b, r.p, r.n, &t)) return 0;
    bc_tx_ser(&t, -1, NULL, 0, &s); bc_sha256d(s.p, s.n, h); const size_t base = s.n; bc_bfree(&s); bc_rev(h, 32);
    bc_p(b, "txid: "); bc_phex(b, h, 32); bc_p(b, "\nversion %u, lock time %u, %zu bytes, weight %zu", t.ver, t.lock, r.n, base * 3 + r.n);
    for (int i = 0; i < t.nin; i++) { memcpy(h, t.in[i].id, 32); bc_rev(h, 32); bc_p(b, "\nin %d: ", i); bc_phex(b, h, 32); bc_p(b, ":%u sequence %08x", t.in[i].vout, t.in[i].seq); }
    for (int i = 0; i < t.nout; i++) { bc_p(b, "\nout %d: %llu sat, script ", i, (unsigned long long)t.out[i].val); bc_phex(b, t.out[i].sc, t.out[i].ns); }
    BcSpan v; if (!bc_get(in, "script_code", &v)) return 1;
    const int idx = (int)bc_int(b, in, "input_index", 0, 0, t.nin - 1); if (b->err[0] || !bc_hexarg(b, v, "script_code", 0, &sc)) return 0;
    bc_tx_ser(&t, idx, sc.p, sc.n, &s); bc_sha256d(s.p, s.n, h); bc_bfree(&s); bc_p(b, "\nlegacy sighash ALL, input %d: ", idx); bc_phex(b, h, 32);
    if (bc_get(in, "amount", &v)) { bc_bip143(&t, idx, sc.p, sc.n, (uint64_t)bc_int(b, in, "amount", 0, 0, 2100000000000000ll), h); bc_p(b, "\nsegwit v0 sighash ALL (BIP143): "); bc_phex(b, h, 32); }
    return !b->err[0];
}

/* ---- livro-razao UTXO: aplica transacoes em ordem e recusa as invalidas ---- */
typedef struct { char id[80], owner[64]; BcU val; int spent; } BcUtxo;
static int bc_op_utxo_ledger(Bc *b, BcSpan in) {
    BcSpan U, T, v, x, y; if (!bc_get(in, "utxos", &U) || !bc_get(in, "txs", &T)) return bc_fail(b, "missing utxos or txs");
    int cap = bc_len(U) + 1; for (const char *it = T.a; bc_next(T, &it, &v);) if (bc_get(v, "outputs", &x)) cap += bc_len(x);
    if (cap > 20000) return bc_fail(b, "at most 20000 outputs");
    BcUtxo *u = bc_alloc(b, sizeof *u * (size_t)cap); int n = 0, k = 0;
    for (const char *it = U.a; bc_next(U, &it, &v); n++) { snprintf(u[n].id, 80, "%.79s", bc_str(b, v, "id", "")); snprintf(u[n].owner, 64, "%.63s", bc_str(b, v, "owner", "")); u[n].val = bc_uarg(b, v, "value", 0); }
    bc_p(b, "signer is taken as declared: signatures are not checked here (signature module)\n");
    for (const char *it = T.a; bc_next(T, &it, &v); k++) {
        const char *id = bc_str(b, v, "id", NULL), *who = bc_str(b, v, "signer", ""); char auto_id[24], why[160] = ""; if (!id) { snprintf(auto_id, sizeof auto_id, "tx%d", k); id = auto_id; }
        BcU si = bc_u(0), so = bc_u(0); int used[256], nu = 0, c;
        if (!bc_get(v, "inputs", &x) || !bc_get(v, "outputs", &y)) return bc_fail(b, "each tx needs inputs and outputs");
        BcSpan e; for (const char *q = x.a; !why[0] && bc_next(x, &q, &e);) {
            const char *ref = bc_txt(b, e); int f = -1; for (int i = 0; i < n; i++) if (!strcmp(u[i].id, ref)) f = i;
            if (f < 0) snprintf(why, sizeof why, "input %.60s does not exist", ref); else if (u[f].spent) snprintf(why, sizeof why, "double spend of %.60s", ref); else if (strcmp(u[f].owner, who)) snprintf(why, sizeof why, "%.60s belongs to %.40s, not to the signer", ref, u[f].owner);
            for (int i = 0; i < nu && !why[0]; i++) if (used[i] == f) snprintf(why, sizeof why, "input %.60s twice in the same transaction", ref);
            if (nu == 256) snprintf(why, sizeof why, "too many inputs");
            if (!why[0]) { used[nu++] = f; si = bc_uadd(si, u[f].val, &c); if (c) snprintf(why, sizeof why, "input sum overflows"); }
        }
        if (!why[0] && !nu) snprintf(why, sizeof why, "no inputs");
        for (const char *q = y.a; !why[0] && bc_next(y, &q, &e);) { so = bc_uadd(so, bc_uarg(b, e, "value", 0), &c); if (c) snprintf(why, sizeof why, "output sum overflows (the 2010 value overflow bug)"); }
        if (b->err[0]) return 0;
        if (!why[0] && bc_ucmp(so, si) > 0) snprintf(why, sizeof why, "outputs exceed inputs: value created from nothing");
        if (why[0]) { bc_p(b, "%s: REJECTED, %s\n", id, why); continue; }
        for (int i = 0; i < nu; i++) u[used[i]].spent = 1;
        int j = 0; for (const char *q = y.a; bc_next(y, &q, &e); j++) { snprintf(u[n].id, 80, "%.60s:%d", id, j); snprintf(u[n].owner, 64, "%.63s", bc_str(b, e, "owner", "")); u[n++].val = bc_uarg(b, e, "value", 0); }
        char f[80]; bc_p(b, "%s: ok, fee %s\n", id, bc_udec(bc_usub(si, so), f));
    }
    bc_p(b, "unspent:"); char f[80]; for (int i = 0; i < n; i++) if (!u[i].spent) bc_p(b, "\n%s %s %s", u[i].id, u[i].owner, bc_udec(u[i].val, f));
    return !b->err[0];
}

/* ---- transacao de conta: resumo que se assina (legado com EIP-155, ou tipo 2 do EIP-1559) ---- */
static void bc_acct_sighash(int type, BcU chain, BcU nonce, BcU prio, BcU maxf, BcU gas, const uint8_t *to, BcU val, const uint8_t *data, size_t nd, uint8_t h[32]) {
    BcBytes t = {0}, r = {0};
    if (type == 2) { bc_rlp_u(&t, chain); bc_rlp_u(&t, nonce); bc_rlp_u(&t, prio); bc_rlp_u(&t, maxf); } else { bc_rlp_u(&t, nonce); bc_rlp_u(&t, maxf); }
    bc_rlp_u(&t, gas); bc_rlp_str(&t, to, to ? 20 : 0); bc_rlp_u(&t, val); bc_rlp_str(&t, data, nd);
    if (type == 2) { bc_put(&t, 0xc0); bc_put(&r, 2); } else if (!bc_uz(chain)) { bc_rlp_u(&t, chain); bc_put(&t, 0x80); bc_put(&t, 0x80); }
    bc_rlp_wrap(&r, &t); bc_keccak256(r.p, r.n, h); bc_bfree(&t); bc_bfree(&r);
}
static int bc_op_account_tx(Bc *b, BcSpan in) {
    uint8_t to[20], h[32]; BcSpan v; BcBytes d = {0}; const int has = bc_get(in, "to", &v); if (has && !bc_addr(b, v, "to", to)) return 0;
    if (bc_get(in, "data", &v) && !bc_hexarg(b, v, "data", 0, &d)) return 0;
    const int type = (int)bc_int(b, in, "type", bc_get(in, "max_fee_per_gas", &v) ? 2 : 0, 0, 2); if (type == 1) return bc_fail(b, "type must be 0 (legacy) or 2 (EIP-1559)");
    const BcU chain = bc_uarg(b, in, "chain_id", type == 2), fee = bc_uarg(b, in, type == 2 ? "max_fee_per_gas" : "gas_price", 0);
    bc_acct_sighash(type, chain, bc_uarg(b, in, "nonce", 0), bc_uarg(b, in, "max_priority_fee_per_gas", 0), fee, bc_uarg(b, in, "gas", 21000), has ? to : NULL, bc_uarg(b, in, "value", 0), d.p, d.n, h);
    if (b->err[0]) return 0;
    bc_p(b, "signing hash (type %d): 0x", type); bc_phex(b, h, 32);
    if (!type && bc_uz(chain)) bc_p(b, "\nwarning: no chain_id (EIP-155): this signature could be replayed on another chain");
    if (!has) bc_p(b, "\nno destination: this creates a contract");
    return bc_sig_note(b, in, BC_SIG_ECDSA, h);
}
typedef struct { char id[64]; BcU bal, nonce; } BcAcct;
static BcAcct *bc_acct(BcAcct *a, int *n, const char *id) { for (int i = 0; i < *n; i++) if (!strcmp(a[i].id, id)) return &a[i]; snprintf(a[*n].id, 64, "%.63s", id); a[*n].bal = a[*n].nonce = bc_u(0); return &a[(*n)++]; }
static int bc_op_account_ledger(Bc *b, BcSpan in) {
    BcSpan A, T, v; if (!bc_get(in, "accounts", &A) || !bc_get(in, "txs", &T)) return bc_fail(b, "missing accounts or txs");
    const int cap = bc_len(A) + bc_len(T) + 2; if (cap > 20000) return bc_fail(b, "too many items");
    BcAcct *a = bc_alloc(b, sizeof *a * (size_t)cap); int n = 0, k = 0; char f[80], g[80];
    for (const char *it = A.a; bc_next(A, &it, &v);) { BcAcct *x = bc_acct(a, &n, bc_str(b, v, "id", "?")); x->bal = bc_uarg(b, v, "balance", 0); x->nonce = bc_uarg(b, v, "nonce", 0); }
    const BcU base = bc_uarg(b, in, "base_fee", 0), G = bc_u(21000); BcU burnt = bc_u(0); BcAcct *prod = bc_acct(a, &n, bc_str(b, in, "producer", "producer"));
    bc_p(b, "sender is taken as declared: signatures are not checked here\n");
    for (const char *it = T.a; bc_next(T, &it, &v); k++) {
        const char *to = bc_str(b, v, "to", NULL); BcAcct *s = NULL; const char *from = bc_str(b, v, "from", "?"); char why[200] = "";
        for (int i = 0; i < n; i++) if (!strcmp(a[i].id, from)) s = &a[i];
        const BcU val = bc_uarg(b, v, "value", 0), maxf = bc_uarg(b, v, "max_fee", 0), tip0 = bc_uarg(b, v, "priority_fee", 0); BcU tip, price, need; int o1, o2;
        if (b->err[0]) return 0;
        need = bc_uadd(bc_umul(maxf, G, &o1), val, &o2); const BcU nonce = bc_uarg(b, v, "nonce", s ? s->nonce.w[0] : 0);
        if (!to) snprintf(why, sizeof why, "no destination (contracts run in op vm)");
        else if (!s) snprintf(why, sizeof why, "unknown sender");
        else if (bc_ucmp(nonce, s->nonce)) snprintf(why, sizeof why, "nonce %s, expected %s%s", bc_udec(nonce, f), bc_udec(s->nonce, g), bc_ucmp(nonce, s->nonce) < 0 ? " (replay)" : " (gap)");
        else if (bc_ucmp(maxf, base) < 0) snprintf(why, sizeof why, "max_fee below the base fee");
        else if (bc_ucmp(tip0, maxf) > 0) snprintf(why, sizeof why, "priority_fee above max_fee");
        else if (o1 || o2 || bc_ucmp(s->bal, need) < 0) snprintf(why, sizeof why, "balance below value + 21000 * max_fee");
        if (why[0]) { bc_p(b, "tx%d: REJECTED, %s\n", k, why); continue; }
        tip = bc_usub(maxf, base); if (bc_ucmp(tip0, tip) < 0) tip = tip0;
        price = bc_uadd(base, tip, NULL); const BcU fee = bc_umul(price, G, NULL);
        s->bal = bc_usub(s->bal, bc_uadd(val, fee, NULL)); s->nonce = bc_uadd(s->nonce, bc_u(1), NULL); BcAcct *r = bc_acct(a, &n, to); int c;
        r->bal = bc_uadd(r->bal, val, &c); prod->bal = bc_uadd(prod->bal, bc_umul(tip, G, NULL), NULL); burnt = bc_uadd(burnt, bc_umul(base, G, NULL), NULL);
        bc_p(b, "tx%d: ok, fee %s\n", k, bc_udec(fee, f));
    }
    for (int i = 0; i < n; i++) bc_p(b, "%s balance %s nonce %s\n", a[i].id, bc_udec(a[i].bal, f), bc_udec(a[i].nonce, g));
    bc_p(b, "burnt base fee: %s", bc_udec(burnt, f)); return 1;
}
static int bc_op_base_fee(Bc *b, BcSpan in) {      /* EIP-1559: ajuste de no maximo 1/8 por bloco */
    BcU f = bc_uarg(b, in, "base_fee", 1000000000); const long long lim = bc_int(b, in, "gas_limit", 30000000, 2, 1ll << 40), used = bc_int(b, in, "gas_used", lim, 0, lim); const int n = (int)bc_int(b, in, "blocks", 1, 1, 200);
    if (b->err[0]) return 0;
    const long long tgt = lim / 2; char s[80];
    for (int i = 0; i < n; i++) {
        const long long d = used > tgt ? used - tgt : tgt - used; BcU x = bc_udiv(bc_udiv(bc_umul(f, bc_u((uint64_t)d), NULL), bc_u((uint64_t)tgt), NULL), bc_u(8), NULL);
        if (used > tgt) { if (bc_uz(x)) x = bc_u(1); f = bc_uadd(f, x, NULL); } else f = bc_usub(f, x);
        bc_p(b, "%sblock +%d: %s", i ? "\n" : "", i + 1, bc_udec(f, s));
    }
    return 1;
}

/* ---- EIP-712: dados estruturados ---- */
typedef struct { Bc *b; BcSpan types; int depth; } Bc712;
static int bc_712_deps(Bc712 *e, const char *t, char (*set)[64], int *n) {
    char base[64]; snprintf(base, sizeof base, "%.63s", t); base[strcspn(base, "[")] = 0; BcSpan F, f; if (!bc_get(e->types, base, &F)) return 1;
    for (int i = 0; i < *n; i++) if (!strcmp(set[i], base)) return 1;
    if (*n == 32) return bc_fail(e->b, "too many struct types");
    strcpy(set[(*n)++], base); for (const char *it = F.a; bc_next(F, &it, &f);) if (!bc_712_deps(e, bc_str(e->b, f, "type", ""), set, n)) return 0;
    return 1;
}
static int bc_712_type(Bc712 *e, const char *t, uint8_t h[32]) {
    char set[32][64] = {{0}}; int n = 0; if (!bc_712_deps(e, t, set, &n)) return 0;
    if (!n) return bc_fail(e->b, "type %.60s is not defined", t);
    for (int i = 1; i < n; i++) for (int j = i + 1; j < n; j++) if (strcmp(set[i], set[j]) > 0) { char x[64]; memcpy(x, set[i], 64); memcpy(set[i], set[j], 64); memcpy(set[j], x, 64); }
    Buf s = {0}; for (int i = 0; i < n; i++) { BcSpan F, f; int k = 0; bc_get(e->types, set[i], &F); buf_str(&s, set[i]); buf_str(&s, "("); for (const char *it = F.a; bc_next(F, &it, &f);) { if (k++) buf_str(&s, ","); buf_str(&s, bc_str(e->b, f, "type", "")); buf_str(&s, " "); buf_str(&s, bc_str(e->b, f, "name", "")); } buf_str(&s, ")"); }
    bc_keccak256(s.p, s.n, h); free(s.p); return 1;
}
static int bc_712_struct(Bc712 *e, const char *t, BcSpan v, uint8_t h[32]);
static int bc_712_val(Bc712 *e, const char *t, BcSpan v, uint8_t o[32]) {
    Bc *b = e->b; BcSpan x; memset(o, 0, 32); const size_t l = strlen(t); if (++e->depth > 64) return bc_fail(b, "nested too deep");
    if (l && t[l - 1] == ']') {
        char in[64]; snprintf(in, sizeof in, "%.63s", t); char *q = strrchr(in, '['); if (!q) return bc_fail(b, "bad type %.60s", t); const int fixed = atoi(q + 1); *q = 0; BcBytes a = {0}; int k = 0, ok = 1;
        for (const char *it = v.a; ok && bc_next(v, &it, &x); k++) { uint8_t c[32]; ok = bc_712_val(e, in, x, c); bc_add(&a, c, 32); }
        if (ok && fixed && fixed != k) ok = bc_fail(b, "%.60s needs %d items", t, fixed);
        bc_keccak256(a.p, a.n, o); bc_bfree(&a); e->depth--; return ok;
    }
    if (bc_get(e->types, t, &x)) { const int ok = bc_712_struct(e, t, v, o); e->depth--; return ok; }
    e->depth--; BcBytes d; BcU u;
    if (!strcmp(t, "string")) { const char *s = bc_txt(b, v); bc_keccak256(s, strlen(s), o); return 1; }
    if (!strcmp(t, "bytes")) { if (!bc_hexarg(b, v, t, 0, &d)) return 0; bc_keccak256(d.p, d.n, o); return 1; }
    if (!strncmp(t, "bytes", 5)) { const int n = atoi(t + 5); if (n < 1 || n > 32 || !bc_hexarg(b, v, t, n, &d)) return bc_fail(b, "bad %.20s", t); memcpy(o, d.p, (size_t)n); return 1; }
    if (!strcmp(t, "address")) return bc_addr(b, v, "address field", o + 12);
    if (!strcmp(t, "bool")) { o[31] = !strcmp(bc_txt(b, v), "true"); return 1; }
    if (!strncmp(t, "uint", 4) || !strncmp(t, "int", 3)) {
        const char *s = bc_txt(b, v); const int sg = t[0] == 'i', bits = atoi(t + (sg ? 3 : 4)) ? atoi(t + (sg ? 3 : 4)) : 256, neg = sg && *s == '-'; if (!bc_uparse(s + neg, &u)) return bc_fail(b, "bad %.20s value", t);
        const BcU lim = bc_ushl(bc_u(1), (unsigned)(bits - sg)); if (bits < 8 || bits > 256 || (!bc_uz(lim) && (bc_ucmp(u, lim) > 0 || (!neg && !bc_ucmp(u, lim))))) return bc_fail(b, "value does not fit in %.20s", t);
        if (neg) u = bc_usub(bc_u(0), u);
        bc_ube32(u, o); return 1;
    }
    return bc_fail(b, "type %.60s is not defined", t);
}
static int bc_712_struct(Bc712 *e, const char *t, BcSpan v, uint8_t h[32]) {
    BcSpan F, f, x; BcBytes a = {0}; uint8_t c[32]; int ok = bc_712_type(e, t, c); bc_add(&a, c, 32);
    if (ok && !bc_get(e->types, t, &F)) ok = 0;
    if (ok) for (const char *it = F.a; ok && bc_next(F, &it, &f);) { const char *nm = bc_str(e->b, f, "name", ""); if (!bc_get(v, nm, &x)) { ok = bc_fail(e->b, "missing field %.60s of %.60s", nm, t); break; } ok = bc_712_val(e, bc_str(e->b, f, "type", ""), x, c); bc_add(&a, c, 32); }
    bc_keccak256(a.p, a.n, h); bc_bfree(&a); return ok;
}
static int bc_op_eip712(Bc *b, BcSpan in) {
    Bc712 e = {.b = b}; BcSpan D, M, x; if (!bc_get(in, "types", &e.types) || !bc_get(in, "domain", &D) || !bc_get(in, "message", &M)) return bc_fail(b, "missing types, domain or message");
    const char *pt = bc_str(b, in, "primaryType", NULL); if (!pt) return bc_fail(b, "missing primaryType"); uint8_t t[66] = {0x19, 1};
    static const char *const F[5][2] = {{"name", "string"}, {"version", "string"}, {"chainId", "uint256"}, {"verifyingContract", "address"}, {"salt", "bytes32"}};
    Bc712 d = e; if (!bc_get(e.types, "EIP712Domain", &x)) { char *s = bc_alloc(b, 600); int o = sprintf(s, "{\"EIP712Domain\":["), k = 0; for (int i = 0; i < 5; i++) if (bc_get(D, F[i][0], &x)) o += sprintf(s + o, "%s{\"name\":\"%s\",\"type\":\"%s\"}", k++ ? "," : "", F[i][0], F[i][1]); strcpy(s + o, "]}"); d.types = (BcSpan){s, s + strlen(s)}; }
    if (!bc_712_struct(&d, "EIP712Domain", D, t + 2) || !bc_712_struct(&e, pt, M, t + 34)) return bc_fail(b, "invalid typed data");
    uint8_t h[32]; bc_keccak256(t, 66, h); bc_p(b, "domain separator: 0x"); bc_phex(b, t + 2, 32); bc_p(b, "\nstruct hash: 0x"); bc_phex(b, t + 34, 32); bc_p(b, "\nsigning hash: 0x"); bc_phex(b, h, 32);
    if (!bc_get(D, "chainId", &x)) bc_p(b, "\nwarning: domain without chainId: the signature is valid on every chain");
    if (!bc_get(D, "verifyingContract", &x)) bc_p(b, "\nwarning: domain without verifyingContract: another contract can accept the same signature");
    if (!bc_get(M, "nonce", &x)) bc_p(b, "\nwarning: message without a nonce field: check how reuse is prevented");
    return bc_sig_note(b, in, BC_SIG_ECDSA, h);
}

/* ---- abstracao de conta ---- */
static int bc_op_user_operation(Bc *b, BcSpan in) {      /* ERC-4337, EntryPoint v0.6: resumo que a conta confere; mais as regras de validacao */
    uint8_t s[20], ep[20], w[32], h[32]; BcBytes t = {0}, f; BcSpan v; char d[80]; if (!bc_addrkey(b, in, "sender", s) || !bc_addrkey(b, in, "entry_point", ep)) return 0;
#define BC_W(u) do { bc_ube32(u, w); bc_add(&t, w, 32); } while (0)
    const BcU nonce = bc_uarg(b, in, "nonce", 0), cg = bc_uarg(b, in, "call_gas_limit", 0), vg = bc_uarg(b, in, "verification_gas_limit", 0), pg = bc_uarg(b, in, "pre_verification_gas", 0), mf = bc_uarg(b, in, "max_fee_per_gas", 0), mp = bc_uarg(b, in, "max_priority_fee_per_gas", 0), chain = bc_uarg(b, in, "chain_id", 31337);
    static const char *const K[3] = {"init_code", "call_data", "paymaster_and_data"}; size_t len[3] = {0}; uint8_t hs[3][32];
    for (int i = 0; i < 3; i++) { f = (BcBytes){0}; if (bc_get(in, K[i], &v) && !bc_hexarg(b, v, K[i], 0, &f)) return 0; len[i] = f.n; bc_keccak256(f.p, f.n, hs[i]); }
    if (b->err[0]) return 0;
    BC_W(bc_ube(s, 20)); BC_W(nonce); bc_add(&t, hs[0], 32); bc_add(&t, hs[1], 32); BC_W(cg); BC_W(vg); BC_W(pg); BC_W(mf); BC_W(mp); bc_add(&t, hs[2], 32);
    bc_keccak256(t.p, t.n, h); t.n = 0; bc_add(&t, h, 32); BC_W(bc_ube(ep, 20)); BC_W(chain); bc_keccak256(t.p, t.n, h); bc_bfree(&t);
#undef BC_W
    bc_p(b, "user operation hash (EntryPoint v0.6): 0x"); bc_phex(b, h, 32);
    bc_p(b, "\nnonce key: %s, sequence: %llu (each key has its own order, so independent sessions do not block each other)", bc_udec(bc_ushr(nonce, 64), d), (unsigned long long)nonce.w[0]);
    const BcU gas = bc_uadd(bc_uadd(cg, bc_umul(vg, bc_u(len[2] ? 3 : 1), NULL), NULL), pg, NULL), pre = bc_umul(gas, mf, NULL); bc_p(b, "\nrequired prefund: %s, paid by the %s", bc_udec(pre, d), len[2] ? "paymaster" : "account");
    if (len[2] && len[2] < 20) bc_p(b, "\nREJECTED: paymaster_and_data shorter than an address");
    if (len[0] && len[0] < 20) bc_p(b, "\nREJECTED: init_code shorter than the factory address");
    if (bc_ucmp(mp, mf) > 0) bc_p(b, "\nREJECTED: priority fee above max fee");
    if (bc_get(in, "deposit", &v) && bc_ucmp(bc_uarg(b, in, "deposit", 0), pre) < 0) bc_p(b, "\nREJECTED: deposit below the prefund");
    BcSpan S; if (bc_get(in, "session_key", &S)) {      /* politica de chave de sessao: prazo, destino, seletor e teto */
        const long long now = bc_int(b, in, "now", 0, 0, 1ll << 60), a0 = bc_int(b, S, "valid_after", 0, 0, 1ll << 60), a1 = bc_int(b, S, "valid_until", 1ll << 60, 0, 1ll << 60); const char *bad = NULL; BcSpan C, L, x; int ok = 0;
        if (!bc_get(in, "call", &C)) return bc_fail(b, "session_key needs call: {to, selector, value}");
        if (now < a0) bad = "not valid yet"; else if (now > a1) bad = "expired";
        const char *to = bc_str(b, C, "to", ""), *sel = bc_str(b, C, "selector", "");
        if (!bad && bc_get(S, "targets", &L)) { for (const char *it = L.a; bc_next(L, &it, &x);) ok |= !strcasecmp(bc_txt(b, x), to); if (!ok) bad = "target not allowed"; } else if (!bad) bad = "policy without targets allows everything: refused";
        if (!bad && bc_get(S, "selectors", &L)) { ok = 0; for (const char *it = L.a; bc_next(L, &it, &x);) ok |= !strcasecmp(bc_txt(b, x), sel); if (!ok) bad = "function not allowed"; }
        if (!bad && bc_ucmp(bc_uadd(bc_uarg(b, S, "spent", 0), bc_uarg(b, C, "value", 0), NULL), bc_uarg(b, S, "limit", 0)) > 0) bad = "over the spending limit";
        bc_p(b, "\nsession key: %s%s", bad ? "REJECTED, " : "allowed by the policy", bad ? bad : "");
    }
    bc_p(b, "\nthe signature itself is not checked here"); return !b->err[0];
}
static int bc_op_delegation(Bc *b, BcSpan in) {      /* EIP-7702: autorizacao que da codigo a uma conta comum */
    uint8_t a[20], h[32]; BcBytes t = {0}, r = {0}; if (!bc_addrkey(b, in, "delegate", a)) return 0;
    const BcU c = bc_uarg(b, in, "chain_id", 31337); bc_rlp_u(&t, c); bc_rlp_str(&t, a, 20); bc_rlp_u(&t, bc_uarg(b, in, "nonce", 0)); bc_put(&r, 5); bc_rlp_wrap(&r, &t); bc_keccak256(r.p, r.n, h); bc_bfree(&t); bc_bfree(&r);
    bc_p(b, "authorization hash (EIP-7702): 0x"); bc_phex(b, h, 32); bc_p(b, "\ncode set on the account: 0xef0100"); bc_phex(b, a, 20);
    if (bc_uz(c)) bc_p(b, "\nwarning: chain_id 0 is valid on every chain");
    bc_p(b, "\nreview: the delegate contract gets full control of the account; its initializer must be authenticated, or someone else can initialize it first"); return !b->err[0];
}

/* ---- carteiras deterministicas ---- */
#include "compute/chain_bip39.inc"
static const char *bc_word(int i) { return g_bc_bip39[i]; }
static int bc_word_find(const char *w, size_t n) { int lo = 0, hi = 2047; while (lo <= hi) { const int m = (lo + hi) / 2; int c = strncmp(w, bc_word(m), n); if (!c && bc_word(m)[n]) c = -1; if (!c) return m; if (c < 0) hi = m - 1; else lo = m + 1; } return -1; }
static int bc_mnemonic(const uint8_t *e, size_t n, char *out, size_t cap) {
    if (n < 16 || n > 32 || n % 4) return 0;
    uint8_t t[33], h[32]; memcpy(t, e, n); bc_sha256(e, n, h); t[n] = h[0]; size_t o = 0; const int words = (int)(n * 8 + n / 4) / 11;
    for (int i = 0; i < words; i++) { int v = 0; for (int k = 0; k < 11; k++) { const int q = i * 11 + k; v = v << 1 | (t[q / 8] >> (7 - q % 8) & 1); } o += (size_t)snprintf(out + o, cap - o, "%s%s", i ? " " : "", bc_word(v)); }
    return 1;
}
static int bc_mnemonic_ok(const char *m) {      /* 1 certo, 0 palavra ou tamanho invalido, -1 conferencia nao bate */
    uint8_t t[34] = {0}, h[32]; int n = 0;
    for (const char *p = m; *p;) { const size_t l = strcspn(p, " "); const int w = l && l < 9 ? bc_word_find(p, l) : -1; if (w < 0 || n == 24) return 0; for (int k = 0; k < 11; k++) if (w >> (10 - k) & 1) t[(n * 11 + k) / 8] |= (uint8_t)(128 >> ((n * 11 + k) % 8)); n++; p += l; if (*p == ' ') p++; }
    if (n < 12 || n % 3) return 0;
    const int ent = n * 32 / 3 / 8, cs = n / 3; bc_sha256(t, (size_t)ent, h); return (t[ent] ^ h[0]) >> (8 - cs) ? -1 : 1;
}
static void bc_bip39_seed(const char *m, const char *pass, uint8_t out[64]) {      /* PBKDF2-HMAC-SHA512, 2048 voltas, sal "mnemonic" + senha */
    BcBytes s = {0}; uint8_t u[64]; bc_add(&s, "mnemonic", 8); bc_add(&s, pass, strlen(pass)); bc_add(&s, "\0\0\0\1", 4); bc_hmac512((const uint8_t *)m, strlen(m), s.p, s.n, u); bc_bfree(&s); memcpy(out, u, 64);
    for (int i = 1; i < 2048; i++) { bc_hmac512((const uint8_t *)m, strlen(m), u, 64, u); for (int k = 0; k < 64; k++) out[k] ^= u[k]; }
}
static BcU bc_secp_n(void) { return (BcU){{0xBFD25E8CD0364141ull, 0xBAAEDCE6AF48A03Bull, 0xFFFFFFFFFFFFFFFEull, 0xFFFFFFFFFFFFFFFFull}}; }
typedef struct { uint8_t k[32], c[32], fp[4]; int depth; uint32_t idx; } BcXkey;
static int bc_x_master(const uint8_t *seed, size_t n, BcXkey *x) { uint8_t I[64]; memset(x, 0, sizeof *x); bc_hmac512((const uint8_t *)"Bitcoin seed", 12, seed, n, I); memcpy(x->k, I, 32); memcpy(x->c, I + 32, 32); const BcU k = bc_ube(I, 32); return !bc_uz(k) && bc_ucmp(k, bc_secp_n()) < 0; }
/* 1 certo, 0 indice invalido, -1 falta a chave publica (curva nao ligada). Sem a curva, o passo endurecido funciona; so a impressao digital do pai fica zerada */
static int bc_x_child(BcXkey *x, uint32_t i, int *nofp) {
    uint8_t m[37] = {0}, I[64], pub[33], h[20]; const int has = g_bc_pubkey && g_bc_pubkey(x->k, pub);
    if (i >> 31) memcpy(m + 1, x->k, 32); else { if (!has) return -1; memcpy(m, pub, 33); }
    for (int k = 0; k < 4; k++) m[33 + k] = (uint8_t)(i >> (24 - 8 * k));
    bc_hmac512(x->c, 32, m, 37, I); const BcU l = bc_ube(I, 32), n = bc_secp_n(); if (bc_ucmp(l, n) >= 0) return 0;
    const BcU k = bc_uaddmod(l, bc_ube(x->k, 32), n); if (bc_uz(k)) return 0;
    memset(x->fp, 0, 4); if (has) { bc_hash160(pub, 33, h); memcpy(x->fp, h, 4); } else *nofp = 1;
    bc_ube32(k, x->k); memcpy(x->c, I + 32, 32); x->depth++; x->idx = i; return 1;
}
static int bc_op_wallet(Bc *b, BcSpan in) {
    BcSpan v; BcBytes d; uint8_t seed[64]; size_t ns = 64; char mn[300]; const char *m = bc_str(b, in, "mnemonic", NULL);
    bc_p(b, "TEST DATA ONLY: never type a real mnemonic, seed or key here (it stays in the session file)\n");
    if (bc_get(in, "entropy", &v)) { if (!bc_hexarg(b, v, "entropy", 0, &d)) return 0; if (!bc_mnemonic(d.p, d.n, mn, sizeof mn)) return bc_fail(b, "entropy must have 16, 20, 24, 28 or 32 bytes"); m = mn; bc_p(b, "mnemonic: %s\n", mn); }
    if (bc_get(in, "seed", &v)) { if (!bc_hexarg(b, v, "seed", 0, &d)) return 0; if (d.n < 16 || d.n > 64) return bc_fail(b, "seed must have 16 to 64 bytes"); memcpy(seed, d.p, d.n); ns = d.n; }
    else if (m) { const int ok = bc_mnemonic_ok(m); if (ok <= 0) return bc_fail(b, ok ? "mnemonic checksum does not match" : "mnemonic has an unknown word or a wrong number of words"); bc_bip39_seed(m, bc_str(b, in, "passphrase", ""), seed); bc_p(b, "seed: "); bc_phex(b, seed, 64); bc_p(b, "\n"); }
    else return bc_fail(b, "give entropy, mnemonic or seed (test vectors)");
    BcXkey x; if (!bc_x_master(seed, ns, &x)) return bc_fail(b, "invalid master key for this seed");
    const char *path = bc_str(b, in, "path", "m"), *p = path; int nofp = 0; if (*p != 'm') return bc_fail(b, "path starts with m, e.g. m/44'/1'/0'");
    for (p++; *p;) {
        char *e; if (*p != '/' || !isdigit((unsigned char)p[1])) return bc_fail(b, "bad path"); const unsigned long long i = strtoull(p + 1, &e, 10); if (i >= 0x80000000ull || x.depth == 255) return bc_fail(b, "bad path index");
        const int hard = *e == '\'' || *e == 'h' || *e == 'H'; p = e + hard; const int r = bc_x_child(&x, (uint32_t)i | (hard ? 0x80000000u : 0), &nofp);
        if (r < 0) return bc_fail(b, "step %llu of %s is not hardened: it needs the public key (secp256k1, signature module not linked). Hardened steps such as m/44'/1'/0' work", i, path);
        if (!r) return bc_fail(b, "invalid child, use the next index");
    }
    uint8_t r[78] = {0x04, 0x35, 0x83, 0x94}; if (!bc_flag(b, in, "testnet", 1)) { r[1] = 0x88; r[2] = 0xad; r[3] = 0xe4; }
    r[4] = (uint8_t)x.depth; memcpy(r + 5, x.fp, 4); for (int k = 0; k < 4; k++) r[9 + k] = (uint8_t)(x.idx >> (24 - 8 * k));
    memcpy(r + 13, x.c, 32); memcpy(r + 46, x.k, 32); char s[130]; bc_p(b, "path: %s\nchain code: ", path); bc_phex(b, x.c, 32); bc_p(b, "\nprivate key: "); bc_phex(b, x.k, 32);
    if (nofp && x.depth) bc_p(b, "\nextended key: not printed, the parent fingerprint needs the public key (secp256k1 not linked)"); else { bc_b58enc(r, 78, s, sizeof s); bc_p(b, "\nextended private key: %s", s); }
    return 1;
}
/* ---- limiar: partilha de Shamir no corpo dos escalares da secp256k1 e a conta linear das assinaturas de limiar ---- */
static BcU bc_lagrange0(const int *xs, int k, int i, BcU n) { BcU a = bc_u(1), c = bc_u(1); for (int j = 0; j < k; j++) if (j != i) { a = bc_umulmod(a, bc_u((uint64_t)xs[j]), n); c = bc_umulmod(c, xs[j] > xs[i] ? bc_u((uint64_t)(xs[j] - xs[i])) : bc_usub(n, bc_u((uint64_t)(xs[i] - xs[j]))), n); } return bc_umulmod(a, bc_upowmod(c, bc_usub(n, bc_u(2)), n), n); }
static int bc_op_threshold(Bc *b, BcSpan in) {
    const int n = (int)bc_int(b, in, "n", 3, 1, 64), t = (int)bc_int(b, in, "t", 2, 1, n); const BcU N = bc_secp_n(), s = bc_uarg(b, in, "secret", 12345), e = bc_uarg(b, in, "challenge", 7); if (b->err[0]) return 0;
    if (bc_ucmp(s, N) >= 0) return bc_fail(b, "secret must be below the group order");
    const char *seed = bc_str(b, in, "seed", "katana-test"); BcU co[64], sh[65]; co[0] = s; uint8_t h[32];
    for (int i = 1; i < t; i++) { char q[200]; snprintf(q, sizeof q, "%.150s/%d", seed, i); bc_sha256(q, strlen(q), h); bc_udiv(bc_ube(h, 32), N, &co[i]); }
    bc_p(b, "TEST DATA ONLY: coefficients come from the text seed, a real dealer needs system randomness (or no dealer: distributed key generation)\n%d of %d, polynomial of degree %d modulo the secp256k1 group order", t, n, t - 1);
    for (int x = 1; x <= n; x++) { BcU y = bc_u(0); for (int i = t - 1; i >= 0; i--) y = bc_uaddmod(bc_umulmod(y, bc_u((uint64_t)x), N), co[i], N); sh[x] = y; bc_ube32(y, h); bc_p(b, "\nshare %d: ", x); bc_phex(b, h, 32); }
    int use[64], k = 0; BcSpan U, v; if (bc_get(in, "use", &U)) { for (const char *it = U.a; bc_next(U, &it, &v);) { const int x = atoi(bc_txt(b, v)); if (x < 1 || x > n || k == 64) return bc_fail(b, "use: share out of range"); for (int i = 0; i < k; i++) if (use[i] == x) return bc_fail(b, "use: repeated share"); use[k++] = x; } } else for (; k < t; k++) use[k] = k + 1;
    if (!k) return bc_fail(b, "use: at least one share");
    BcU r = bc_u(0), z = bc_u(0); for (int i = 0; i < k; i++) { const BcU l = bc_lagrange0(use, k, i, N), p = bc_umulmod(l, sh[use[i]], N); r = bc_uaddmod(r, p, N); z = bc_uaddmod(z, bc_umulmod(e, p, N), N); }
    char d[80]; const int ok = !bc_ucmp(r, s); bc_p(b, "\nfrom %d shares: %s", k, ok ? "secret recovered: " : k < t ? "fewer than t, the result is unrelated to the secret: " : "WRONG: "); bc_p(b, "%s", bc_udec(r, d));
    bc_p(b, "\nthreshold signing without joining the key: each party sends challenge * lagrange_i * share_i; the sum is challenge * secret: %s", !bc_ucmp(z, bc_umulmod(e, s, N)) ? "matches" : "does not match");
    bc_p(b, "\nlimits: no verification of the shares (Feldman/Pedersen) and no nonce protocol (FROST); both need the curve, signature module"); return 1;
}
