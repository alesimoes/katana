/* ---------- compute/chain_data.c: estruturas de dados de cadeia ----------
 * Arvores de Merkle (3 convencoes), arvore Patricia de Merkle com provas, cabecalho de bloco, alvo compacto, codigos de
 * apagamento (Reed-Solomon em GF(256)) e amostragem de disponibilidade de dados. Ver docs/compute/blockchain.md. */

/* ---- Merkle ---- */
enum { BM_BITCOIN, BM_SORTED, BM_RFC6962 };
static int bc_mk_mode(Bc *b, BcSpan in) {
    const char *m = bc_str(b, in, "mode", "bitcoin");
    if (!strcmp(m, "bitcoin")) return BM_BITCOIN;
    if (!strcmp(m, "sorted_keccak")) return BM_SORTED;
    if (!strcmp(m, "rfc6962")) return BM_RFC6962;
    bc_fail(b, "mode must be bitcoin, sorted_keccak or rfc6962"); return BM_BITCOIN;
}
static void bc_mk_leaf(int mode, const uint8_t *p, size_t n, uint8_t o[32]) {
    if (mode == BM_BITCOIN) { memcpy(o, p, 32); return; }
    if (mode == BM_SORTED) { uint8_t t[32]; bc_keccak256(p, n, t); bc_keccak256(t, 32, o); return; }      /* folha com hash duplo: um no interno nunca passa por folha */
    BcBytes t = {0}; bc_put(&t, 0); bc_add(&t, p, n); bc_sha256(t.p, t.n, o); bc_bfree(&t);
}
static void bc_mk_node(int mode, const uint8_t *l, const uint8_t *r, uint8_t o[32]) {
    uint8_t t[65]; if (mode == BM_SORTED && memcmp(l, r, 32) > 0) { const uint8_t *x = l; l = r; r = x; }
    t[0] = 1; memcpy(t + 1, l, 32); memcpy(t + 33, r, 32);
    if (mode == BM_RFC6962) bc_sha256(t, 65, o); else if (mode == BM_SORTED) bc_keccak256(t + 1, 64, o); else bc_sha256d(t + 1, 64, o);
}
/* reduz h (n folhas) a raiz; com idx >= 0 junta a prova em pr (lado: 1 = irmao a direita). *dup: dois irmaos iguais e distintos na
 * posicao, a ambiguidade da duplicacao do ultimo no (CVE-2012-2459) */
static void bc_mk_root(int mode, uint8_t (*h)[32], int n, int idx, uint8_t (*pr)[32], uint8_t *side, int *np, uint8_t root[32], int *dup) {
    if (np) *np = 0;
    if (dup) *dup = 0;
    if (!n) { memset(root, 0, 32); if (mode == BM_RFC6962) bc_sha256("", 0, root); return; }
    while (n > 1) {
        int m = 0;
        for (int i = 0; i < n; i += 2) {
            const int odd = i + 1 == n, j = odd ? i : i + 1;
            if (dup && !odd && !memcmp(h[i], h[j], 32)) *dup = 1;
            if (idx == i || idx == j) {
                if (!(odd && mode != BM_BITCOIN) && np) { const int right = idx == i; memcpy(pr[*np], h[right ? j : i], 32); side[(*np)++] = (uint8_t)right; }
                idx = m;
            }
            uint8_t o[32];
            if (odd && mode != BM_BITCOIN) memcpy(o, h[i], 32); else bc_mk_node(mode, h[i], h[j], o);      /* sobra sobe sem par, menos no modo bitcoin, que a duplica */
            memcpy(h[m++], o, 32);
        }
        n = m;
    }
    memcpy(root, h[0], 32);
}
static uint8_t (*bc_mk_leaves(Bc *b, BcSpan in, int mode, int *n))[32] {
    BcSpan L, v; if (!bc_get(in, "leaves", &L) || *L.a != '[') { bc_fail(b, "missing leaves (an array)"); return NULL; }
    const int c = bc_len(L); if (c > 65536) { bc_fail(b, "at most 65536 leaves"); return NULL; }
    uint8_t (*h)[32] = bc_alloc(b, 32 * (size_t)(c + 1)); int k = 0;
    for (const char *it = L.a; bc_next(L, &it, &v); k++) {
        BcBytes d;
        if (mode == BM_BITCOIN) { if (!bc_hexarg(b, v, "leaf (txid)", 32, &d)) return NULL; bc_rev(d.p, 32); }      /* txid e mostrado ao contrario */
        else if (!bc_data(b, v, "leaf", &d)) return NULL;
        bc_mk_leaf(mode, d.p, d.n, h[k]);
    }
    *n = k; return h;
}
static void bc_mk_show(Bc *b, int mode, const uint8_t h[32]) { uint8_t t[32]; memcpy(t, h, 32); if (mode == BM_BITCOIN) bc_rev(t, 32); else bc_p(b, "0x"); bc_phex(b, t, 32); }
static int bc_op_merkle(Bc *b, BcSpan in) {
    const int mode = bc_mk_mode(b, in); int n = 0; uint8_t (*h)[32] = bc_mk_leaves(b, in, mode, &n); if (!h) return 0;
    const int idx = (int)bc_int(b, in, "prove", -1, 0, n - 1); if (b->err[0]) return 0;
    uint8_t pr[20][32], side[20], root[32]; int np = 0, dup;
    bc_mk_root(mode, h, n, idx, pr, side, &np, root, &dup);
    bc_p(b, "root: "); bc_mk_show(b, mode, root); bc_p(b, "\nleaves: %d", n);
    if (dup && mode == BM_BITCOIN) bc_p(b, "\nwarning: two equal siblings in a pair: the same root can come from another list of transactions (CVE-2012-2459); a node must reject this block without marking its hash as invalid");
    if (idx >= 0) { bc_p(b, "\nproof of leaf %d (side of the sibling, hash):", idx); for (int i = 0; i < np; i++) { bc_p(b, "\n%s ", side[i] ? "right" : "left"); bc_mk_show(b, mode, pr[i]); } }
    return 1;
}
static int bc_op_merkle_verify(Bc *b, BcSpan in) {
    const int mode = bc_mk_mode(b, in); BcSpan L, P, v; BcBytes d, r; uint8_t h[32];
    if (!bc_get(in, "leaf", &L)) return bc_fail(b, "missing leaf");
    if (mode == BM_BITCOIN) { if (!bc_hexarg(b, L, "leaf", 32, &d)) return 0; bc_rev(d.p, 32); } else if (!bc_data(b, L, "leaf", &d)) return 0;
    bc_mk_leaf(mode, d.p, d.n, h);
    if (!bc_hexkey(b, in, "root", 32, &r)) return 0;
    if (mode == BM_BITCOIN) bc_rev(r.p, 32);
    if (!bc_get(in, "proof", &P) || *P.a != '[') return bc_fail(b, "missing proof: [[\"left\"|\"right\", hash], ..]");
    int k = 0;
    for (const char *it = P.a; bc_next(P, &it, &v); k++) {
        BcSpan s, x; BcBytes q; if (k >= 64) return bc_fail(b, "proof too long");
        if (!bc_at(v, 0, &s) || !bc_at(v, 1, &x) || !bc_hexarg(b, x, "proof hash", 32, &q)) return bc_fail(b, "each proof step is [\"left\"|\"right\", hash]");
        if (mode == BM_BITCOIN) bc_rev(q.p, 32);
        const char *sd = bc_txt(b, s); uint8_t o[32];
        if (!strcmp(sd, "right")) bc_mk_node(mode, h, q.p, o); else if (!strcmp(sd, "left")) bc_mk_node(mode, q.p, h, o); else return bc_fail(b, "side must be left or right");
        memcpy(h, o, 32);
    }
    bc_p(b, "valid: %s\ncomputed root: ", memcmp(h, r.p, 32) ? "no" : "yes"); bc_mk_show(b, mode, h);
    return 1;
}

/* ---- Patricia de Merkle (arvore de estado das redes de conta) ----
 * Construida de uma vez sobre os pares ordenados por chave em nibbles; no = RLP; referencia = o proprio RLP se menor que 32 bytes,
 * senao o Keccak-256 dele. */
typedef struct { uint8_t *k; int nk; const uint8_t *v; size_t nv; } BcKv;
static int bc_kv_cmp(const void *x, const void *y) { const BcKv *a = x, *c = y; const int n = a->nk < c->nk ? a->nk : c->nk, r = memcmp(a->k, c->k, (size_t)n); return r ? r : a->nk - c->nk; }
static void bc_hp(BcBytes *o, const uint8_t *nib, int n, int leaf) {      /* prefixo compacto: paridade e tipo do no */
    uint8_t t[80]; int k = 0, i = 0;
    if (n & 1) t[k++] = (uint8_t)((leaf ? 3 : 1) << 4 | nib[i++]); else t[k++] = (uint8_t)((leaf ? 2 : 0) << 4);
    for (; i < n; i += 2) t[k++] = (uint8_t)(nib[i] << 4 | nib[i + 1]);
    bc_rlp_str(o, t, (size_t)k);
}
/* monta o no de kv[lo..hi) na profundidade d; se want (chave) passa por ele, junta em proof os nos com hash proprio */
static void bc_mpt_node(const BcKv *kv, int lo, int hi, int d, const BcKv *want, BcBytes *proof, int *np, int root, BcBytes *ref) {
    BcBytes body = {0}, node = {0};
    const int on = want && kv[lo].nk >= d && want->nk >= d && !memcmp(want->k, kv[lo].k, (size_t)d);
    const int slot = on && *np < 70 ? (*np)++ : -1;      /* o pai entra antes dos filhos */
    if (hi - lo == 1) { bc_hp(&body, kv[lo].k + d, kv[lo].nk - d, 1); bc_rlp_str(&body, kv[lo].v, kv[lo].nv); }
    else {
        int c = 0; while (d + c < kv[lo].nk && kv[lo].k[d + c] == kv[hi - 1].k[d + c]) c++;      /* ordenado: o prefixo comum e o do primeiro com o ultimo */
        if (c) { bc_hp(&body, kv[lo].k + d, c, 0); bc_mpt_node(kv, lo, hi, d + c, want, proof, np, 0, &body); }
        else {
            int i = lo; const BcKv *val = NULL; if (kv[i].nk == d) val = &kv[i++];
            for (int x = 0; x < 16; x++) { int j = i; while (j < hi && kv[j].k[d] == x) j++; if (j > i) bc_mpt_node(kv, i, j, d + 1, want, proof, np, 0, &body); else bc_put(&body, 0x80); i = j; }
            if (val) bc_rlp_str(&body, val->v, val->nv); else bc_put(&body, 0x80);
        }
    }
    bc_rlp_wrap(&node, &body); bc_bfree(&body);
    if (!root && node.n < 32) bc_add(ref, node.p, node.n);
    else { uint8_t h[32]; bc_keccak256(node.p, node.n, h); if (root) bc_add(ref, h, 32); else bc_rlp_str(ref, h, 32); if (slot >= 0) bc_add(&proof[slot], node.p, node.n); }
    bc_bfree(&node);
}
static void bc_nibbles(Bc *b, const uint8_t *p, size_t n, int secure, BcKv *o) {
    uint8_t h[32]; if (secure) { bc_keccak256(p, n, h); p = h; n = 32; }
    o->k = bc_alloc(b, 2 * n + 1); o->nk = (int)(2 * n); for (size_t i = 0; i < n; i++) { o->k[2 * i] = p[i] >> 4; o->k[2 * i + 1] = p[i] & 15; }
}
static int bc_mpt_root(BcKv *kv, int n, const BcKv *want, BcBytes *proof, int *np, uint8_t root[32]) {
    static const uint8_t empty = 0x80; *np = 0;
    if (!n) { bc_keccak256(&empty, 1, root); return 1; }
    BcBytes r = {0}; bc_mpt_node(kv, 0, n, 0, want, proof, np, 1, &r); memcpy(root, r.p, 32); bc_bfree(&r); return 1;
}
/* confere a prova: 1 presente (valor em *v), 0 ausente provado, -1 prova invalida */
static int bc_mpt_verify(const uint8_t root[32], const BcKv *key, const BcBytes *nodes, int n, const uint8_t **v, size_t *nv) {
    int d = 0, k = 0; const uint8_t *cur; size_t ncur; uint8_t h[32]; static const uint8_t er = 0x80;
    bc_keccak256(&er, 1, h); if (!n) return memcmp(h, root, 32) ? -1 : 0;
    bc_keccak256(nodes[0].p, nodes[0].n, h); if (memcmp(h, root, 32)) return -1;
    cur = nodes[0].p; ncur = nodes[0].n; k = 1;
    for (int step = 0; step < 200; step++) {
        int list; const uint8_t *c; size_t nc, tot; if (!bc_rlp_item(cur, ncur, &list, &c, &nc, &tot) || !list || tot != ncur) return -1;
        const uint8_t *it[17], *raw[17]; size_t ni[17], nr[17]; int isl[17], m = 0;
        for (size_t o = 0; o < nc;) { size_t t; if (m == 17 || !bc_rlp_item(c + o, nc - o, &isl[m], &it[m], &ni[m], &t)) return -1; raw[m] = c + o; nr[m] = t; m++; o += t; }
        int next;
        if (m == 17) {
            if (d == key->nk) { if (isl[16]) return -1; *v = it[16]; *nv = ni[16]; return ni[16] ? (k == n ? 1 : -1) : (k == n ? 0 : -1); }
            next = key->k[d++];
        } else if (m == 2) {
            if (isl[0] || !ni[0]) return -1;
            const int f = it[0][0] >> 4; if (f > 3) return -1;
            uint8_t nb[140]; int q = 0; if (ni[0] > 65) return -1;
            if (f & 1) nb[q++] = it[0][0] & 15;
            for (size_t i = 1; i < ni[0]; i++) { nb[q++] = it[0][i] >> 4; nb[q++] = it[0][i] & 15; }
            const int match = key->nk - d >= q && !memcmp(nb, key->k + d, (size_t)q);
            if (f & 2) { if (k != n || isl[1]) return -1; if (match && key->nk - d == q) { *v = it[1]; *nv = ni[1]; return 1; } return 0; }
            if (!match) return k == n ? 0 : -1;
            d += q; next = 1;
        } else return -1;
        if (isl[next]) { cur = raw[next]; ncur = nr[next]; continue; }      /* no curto, dentro do pai */
        if (!ni[next]) return k == n ? 0 : -1;
        if (ni[next] != 32 || k >= n) return -1;
        bc_keccak256(nodes[k].p, nodes[k].n, h); if (memcmp(h, it[next], 32)) return -1;
        cur = nodes[k].p; ncur = nodes[k].n; k++;
    }
    return -1;
}
static int bc_op_trie(Bc *b, BcSpan in) {
    BcSpan P, v, x, y; if (!bc_get(in, "pairs", &P) || *P.a != '[') return bc_fail(b, "missing pairs: [[key, value], ..]");
    const int c = bc_len(P), secure = bc_flag(b, in, "secure", 0); if (c > 20000) return bc_fail(b, "at most 20000 pairs");
    BcKv *kv = bc_alloc(b, sizeof(BcKv) * (size_t)(c + 1)); int n = 0;
    for (const char *it = P.a; bc_next(P, &it, &v);) {
        BcBytes k, val; if (!bc_at(v, 0, &x) || !bc_at(v, 1, &y)) return bc_fail(b, "each pair is [key, value]");
        if (!bc_data(b, x, "key", &k) || !bc_data(b, y, "value", &val)) return 0;
        if (k.n > 32) return bc_fail(b, "keys up to 32 bytes (use secure:true to hash them)");
        if (!val.n) continue;      /* valor vazio = chave ausente */
        bc_nibbles(b, k.p, k.n, secure, &kv[n]); kv[n].v = val.p; kv[n++].nv = val.n;
    }
    qsort(kv, (size_t)n, sizeof *kv, bc_kv_cmp);
    for (int i = 1; i < n; i++) if (!bc_kv_cmp(&kv[i - 1], &kv[i])) return bc_fail(b, "duplicate key");
    BcBytes pf[70] = {{0}}, wk; BcKv w = {0}; int np; uint8_t root[32]; BcSpan q; const int has = bc_get(in, "prove", &q);
    if (has) { if (!bc_data(b, q, "prove", &wk)) return 0; if (wk.n > 32) return bc_fail(b, "keys up to 32 bytes"); bc_nibbles(b, wk.p, wk.n, secure, &w); }
    bc_mpt_root(kv, n, has ? &w : NULL, pf, &np, root);
    bc_p(b, "root: 0x"); bc_phex(b, root, 32); bc_p(b, "\nkeys: %d%s", n, secure ? " (hashed with Keccak-256)" : "");
    if (has) {
        BcBytes real[70]; int m = 0; for (int i = 0; i < np; i++) if (pf[i].n) real[m++] = pf[i];      /* nos embutidos no pai nao entram */
        const uint8_t *val = NULL; size_t nv = 0; const int r = bc_mpt_verify(root, &w, real, m, &val, &nv);
        bc_p(b, "\nproof (%s), %d nodes:", r == 1 ? "key present" : r == 0 ? "key proven absent" : "INVALID", m);
        for (int i = 0; i < m; i++) { bc_p(b, "\n0x"); bc_phex(b, real[i].p, real[i].n); }
        if (r == 1) { bc_p(b, "\nvalue: 0x"); bc_phex(b, val, nv); }
    }
    for (int i = 0; i < 70; i++) bc_bfree(&pf[i]);
    return 1;
}
static int bc_op_trie_verify(Bc *b, BcSpan in) {
    BcBytes r, k, nd[70]; BcSpan q, P, v; BcKv w; int n = 0;
    if (!bc_hexkey(b, in, "root", 32, &r) || !bc_get(in, "key", &q)) return bc_fail(b, "missing key");
    if (!bc_data(b, q, "key", &k)) return 0;
    if (k.n > 32) return bc_fail(b, "keys up to 32 bytes");
    bc_nibbles(b, k.p, k.n, bc_flag(b, in, "secure", 0), &w);
    if (!bc_get(in, "proof", &P) || *P.a != '[') return bc_fail(b, "missing proof: [node, ..]");
    for (const char *it = P.a; bc_next(P, &it, &v);) { if (n == 70) return bc_fail(b, "proof too long"); if (!bc_hexarg(b, v, "proof node", 0, &nd[n++])) return 0; }
    const uint8_t *val; size_t nv; const int x = bc_mpt_verify(r.p, &w, nd, n, &val, &nv);
    if (x < 0) { bc_p(b, "invalid proof for this root"); return 1; }
    if (!x) { bc_p(b, "valid proof: the key is absent"); return 1; }
    bc_p(b, "valid proof: value 0x"); bc_phex(b, val, nv); return 1;
}
static int bc_rlp_show(Bc *b, const uint8_t *p, size_t n, int depth) {
    int list; const uint8_t *c; size_t nc, tot; if (depth > 32) return 0;
    for (size_t o = 0; o < n; o += tot) {
        if (!bc_rlp_item(p + o, n - o, &list, &c, &nc, &tot)) return 0;
        if (o) bc_p(b, ", ");
        if (list) { bc_p(b, "["); if (!bc_rlp_show(b, c, nc, depth + 1)) return 0; bc_p(b, "]"); } else { bc_p(b, "\"0x"); bc_phex(b, c, nc); bc_p(b, "\""); }
    }
    return 1;
}
static int bc_rlp_enc(Bc *b, BcSpan v, BcBytes *o, int depth) {
    if (depth > 32) return bc_fail(b, "nested too deep");
    if (*v.a == '[') { BcBytes t = {0}; BcSpan x; for (const char *it = v.a; bc_next(v, &it, &x);) if (!bc_rlp_enc(b, x, &t, depth + 1)) { bc_bfree(&t); return 0; } bc_rlp_wrap(o, &t); bc_bfree(&t); return 1; }
    if (*v.a != '"') { BcU u; if (!bc_uparse(bc_txt(b, v), &u)) return bc_fail(b, "items are text, 0x bytes, non-negative integers or arrays"); bc_rlp_u(o, u); return 1; }
    BcBytes d; if (!bc_data(b, v, "item", &d)) return 0;
    bc_rlp_str(o, d.p, d.n); return 1;
}
static int bc_op_rlp(Bc *b, BcSpan in) {
    BcSpan v; BcBytes o = {0};
    if (bc_get(in, "encode", &v)) { const int ok = bc_rlp_enc(b, v, &o, 0); if (ok) { bc_p(b, "0x"); bc_phex(b, o.p, o.n); } bc_bfree(&o); return ok; }
    if (!bc_hexkey(b, in, "decode", 0, &o)) return bc_fail(b, "give encode (value) or decode (hex)");
    return bc_rlp_show(b, o.p, o.n, 0) ? 1 : bc_fail(b, "not canonical RLP");
}

/* ---- cabecalho de 80 bytes e alvo compacto ---- */
static int bc_target(uint32_t bits, BcU *t) { const unsigned e = bits >> 24; const uint32_t m = bits & 0x7fffff; if (!m || bits & 0x800000 || e > 34 || (e == 34 && m > 0xff) || (e == 33 && m > 0xffff)) return 0; *t = e <= 3 ? bc_u(m >> (8 * (3 - e))) : bc_ushl(bc_u(m), 8 * (e - 3)); return !bc_uz(*t); }
static uint32_t bc_compact(BcU t) {
    unsigned n = 0; for (unsigned i = 0; i < 32; i++) if (t.w[i / 8] >> (8 * (i % 8)) & 255) n = i + 1;
    uint32_t m = (uint32_t)(n <= 3 ? t.w[0] << (8 * (3 - n)) : bc_ushr(t, 8 * (n - 3)).w[0]);
    if (m & 0x800000) { m >>= 8; n++; }
    return m | n << 24;
}
static double bc_difficulty(BcU t) { BcU one; bc_target(0x1d00ffff, &one); return bc_udbl(one) / bc_udbl(t); }
static int bc_op_header(Bc *b, BcSpan in) {
    BcBytes h; if (!bc_hexkey(b, in, "header", 80, &h)) return 0;
#define BC_G32(o) ((uint32_t)h.p[o] | (uint32_t)h.p[(o) + 1] << 8 | (uint32_t)h.p[(o) + 2] << 16 | (uint32_t)h.p[(o) + 3] << 24)
    uint8_t d[32], p[32], m[32]; bc_sha256d(h.p, 80, d); memcpy(p, h.p + 4, 32); memcpy(m, h.p + 36, 32); const BcU v = (bc_rev(d, 32), bc_ube(d, 32)); bc_rev(p, 32); bc_rev(m, 32);
    const uint32_t bits = BC_G32(72); BcU t; const int ok = bc_target(bits, &t);
    bc_p(b, "hash: "); bc_phex(b, d, 32); bc_p(b, "\nversion: %u\nprevious: ", BC_G32(0)); bc_phex(b, p, 32); bc_p(b, "\nmerkle root: "); bc_phex(b, m, 32);
    bc_p(b, "\ntime: %u\nbits: %08x\nnonce: %u\n", BC_G32(68), bits, BC_G32(76));
#undef BC_G32
    if (!ok) { bc_p(b, "invalid target"); return 1; }
    bc_p(b, "difficulty: %.8g\nproof of work: %s", bc_difficulty(t), bc_ucmp(v, t) <= 0 ? "valid (hash <= target)" : "INVALID (hash > target)");
    return 1;
}

/* ---- codigos de apagamento: Reed-Solomon sistematico por interpolacao em GF(256), polinomio 0x11d ---- */
static uint8_t g_bc_gexp[512], g_bc_glog[256];
static void bc_gf_init(void) { if (g_bc_gexp[0]) return; unsigned x = 1; for (int i = 0; i < 255; i++) { g_bc_gexp[i] = g_bc_gexp[i + 255] = (uint8_t)x; g_bc_glog[x] = (uint8_t)i; x <<= 1; if (x & 256) x ^= 0x11d; } }
static uint8_t bc_gmul(uint8_t a, uint8_t c) { return a && c ? g_bc_gexp[g_bc_glog[a] + g_bc_glog[c]] : 0; }
static uint8_t bc_ginv(uint8_t a) { return g_bc_gexp[255 - g_bc_glog[a]]; }
/* dados os k pontos (xs[i], pedaco i), calcula o pedaco em x (Lagrange) */
static void bc_rs_at(const uint8_t *xs, uint8_t *const *sh, int k, int len, uint8_t x, uint8_t *out) {
    memset(out, 0, (size_t)len);
    for (int i = 0; i < k; i++) {
        uint8_t c = 1; for (int j = 0; j < k; j++) if (j != i) c = bc_gmul(c, bc_gmul(x ^ xs[j], bc_ginv(xs[i] ^ xs[j])));
        if (c) for (int t = 0; t < len; t++) out[t] ^= bc_gmul(c, sh[i][t]);
    }
}
static int bc_op_erasure(Bc *b, BcSpan in) {
    bc_gf_init(); BcSpan v, L; BcBytes d; if (!bc_get(in, "data", &v)) return bc_fail(b, "missing data (text or 0x bytes)");
    if (!bc_data(b, v, "data", &d)) return 0;
    if (!d.n || d.n > 65536) return bc_fail(b, "data must have 1 to 65536 bytes");
    const int k = (int)bc_int(b, in, "k", 4, 1, 128), n = (int)bc_int(b, in, "n", 2 * k, k, 256); if (b->err[0]) return 0;
    const int len = (int)((d.n + (size_t)k - 1) / (size_t)k); uint8_t *sh[256], xs[256], lost[256] = {0};
    for (int i = 0; i < n; i++) { sh[i] = bc_alloc(b, (size_t)len); xs[i] = (uint8_t)i; }
    for (size_t i = 0; i < d.n; i++) sh[i / (size_t)len][i % (size_t)len] = d.p[i];
    for (int i = k; i < n; i++) bc_rs_at(xs, sh, k, len, (uint8_t)i, sh[i]);
    bc_p(b, "%d data shards + %d parity shards of %d bytes; any %d of the %d rebuild the data", k, n - k, len, k, n);
    if (len <= 32 && n <= 32) for (int i = 0; i < n; i++) { bc_p(b, "\n%2d %s ", i, i < k ? "data  " : "parity"); bc_phex(b, sh[i], (size_t)len); }
    if (bc_get(in, "lose", &L)) {
        int nl = 0; for (const char *it = L.a; bc_next(L, &it, &v);) { const int i = atoi(bc_txt(b, v)); if (i < 0 || i >= n) return bc_fail(b, "lose: shard index out of range"); nl += !lost[i]; lost[i] = 1; }
        uint8_t gx[256], *gs[256], *r = bc_alloc(b, (size_t)(len * k)); int g = 0; for (int i = 0; i < n && g < k; i++) if (!lost[i]) { gx[g] = (uint8_t)i; gs[g++] = sh[i]; }
        if (g < k) { bc_p(b, "\nlost %d shards: only %d remain, fewer than k=%d: the data cannot be rebuilt", nl, n - nl, k); return 1; }
        for (int i = 0; i < k; i++) bc_rs_at(gx, gs, k, len, (uint8_t)i, r + i * len);
        bc_p(b, "\nlost %d shards: rebuilt from shards", nl); for (int i = 0; i < k; i++) bc_p(b, " %d", gx[i]);
        bc_p(b, "; matches the original: %s", memcmp(r, d.p, d.n) ? "NO" : "yes");
    }
    return 1;
}
/* amostragem de disponibilidade: quadrado k x k estendido a 2k x 2k (linhas e colunas). Reter o minimo que impede a reconstrucao = (k+1)^2 celulas */
static int bc_op_das(Bc *b, BcSpan in) {
    const int k = (int)bc_int(b, in, "k", 16, 1, 128), s = (int)bc_int(b, in, "samples", 16, 1, 100000), N = 2 * k; uint64_t seed = (uint64_t)bc_int(b, in, "seed", 1, 0, 1ll << 62);
    const double wf = bc_num(b, in, "withhold", -1); if (b->err[0]) return 0;
    const int cells = N * N, minw = (k + 1) * (k + 1); int w = wf < 0 ? minw : (int)(wf * cells + 0.5); if (w > cells) w = cells;
    uint8_t *miss = bc_alloc(b, (size_t)cells); int *ord = bc_alloc(b, sizeof(int) * (size_t)cells);
    if (wf < 0) { for (int i = 0; i <= k; i++) for (int j = 0; j <= k; j++) miss[i * N + j] = 1; }      /* pior caso: um subquadrado (k+1) x (k+1) */
    else { for (int i = 0; i < cells; i++) ord[i] = i; for (int i = 0; i < w; i++) { const int j = i + bc_rndn(&seed, cells - i), t = ord[i]; ord[i] = ord[j]; ord[j] = t; miss[ord[i]] = 1; } }
    double p = 1; for (int i = 0; i < s; i++) p *= i < cells ? (double)(cells - w - i > 0 ? cells - w - i : 0) / (cells - i) : 0;      /* sem reposicao */
    /* reparo: uma linha ou coluna com k ou mais celulas se completa sozinha */
    int left = w, moved = 1, rounds = 0;
    while (moved && left) { moved = 0; rounds++;
        for (int t = 0; t < 2 * N; t++) { int m = 0; for (int j = 0; j < N; j++) m += miss[t < N ? t * N + j : j * N + t - N]; if (m && m <= k) { for (int j = 0; j < N; j++) miss[t < N ? t * N + j : j * N + t - N] = 0; left -= m; moved = 1; } } }
    bc_p(b, "extended square %d x %d, %d cells withheld (%.1f%%)%s\nrebuild by rows and columns: %s", N, N, w, 100.0 * w / cells, wf < 0 ? ", the smallest pattern that blocks recovery" : " at random", left ? "impossible" : "complete");
    if (left) bc_p(b, " (%d cells never recovered)", left); else bc_p(b, " in %d pass(es)", rounds);
    bc_p(b, "\nchance that one light client with %d samples misses it: %.3g (detects: %.6f%%)", s, p, 100 * (1 - p));
    bc_p(b, "\nnote: sampling proves availability only together with a proof that the extension is correct (fraud proof or polynomial commitment, the proofs module)");
    return 1;
}
