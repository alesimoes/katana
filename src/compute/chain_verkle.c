/* ---------- compute/chain_verkle.c: nivel 1, arvore Verkle didatica ----------
 * Largura 16. Cada no e um compromisso de vetor C = prod g_i^v_i no subgrupo de ordem prima q dos quadrados modulo o primo seguro
 * p = 2q+1 (256 bits, tirado de sha256("katana verkle group")). A prova abre um indice de cada no do caminho por argumento de produto
 * interno (IPA): 2*log2(16) elementos e 1 escalar, sem mandar os irmaos. AVISO: logaritmo discreto em 256 bits modulo primo e fraco;
 * a producao usa uma curva e junta as aberturas numa so (modulo de provas). Aqui o que vale e a estrutura. */
#define BC_VW 16
#define BC_VL 4
typedef struct { BcU p, q, g[BC_VW], u; } BcVg;
static const BcVg *bc_vg(void) {
    static BcVg G; if (!bc_uz(G.p)) return &G;
    BcU p; bc_uparse("0xbc5ead8c0d9920cbd398da00ebc4c5723390fc064e53704a454c421361cf9723", &p); G.q = bc_ushr(p, 1);
    for (int i = 0; i <= BC_VW; i++) { char t[40]; uint8_t h[32]; const int l = snprintf(t, sizeof t, "katana verkle generator %d", i); bc_sha256(t, (size_t)l, h); BcU x; bc_udiv(bc_ube(h, 32), p, &x); x = bc_umulmod(x, x, p); if (i < BC_VW) G.g[i] = x; else G.u = x; }
    G.p = p; return &G;
}
static BcU bc_hash_q(const void *d, size_t n) { uint8_t h[32]; BcU r; bc_sha256(d, n, h); bc_udiv(bc_ube(h, 32), bc_vg()->q, &r); return r; }
static BcU bc_commit(const BcU *g, const BcU *v, int n) { const BcVg *G = bc_vg(); BcU c = bc_u(1); for (int i = 0; i < n; i++) if (!bc_uz(v[i])) c = bc_umulmod(c, bc_upowmod(g[i], v[i], G->p), G->p); return c; }
typedef struct { BcU L[BC_VL], R[BC_VL], a; } BcIpa;
static BcU bc_ipa_ch(BcU *st, BcU x, BcU y) { uint8_t t[96]; bc_ube32(*st, t); bc_ube32(x, t + 32); bc_ube32(y, t + 64); BcU c = bc_hash_q(t, 96); if (bc_uz(c)) c = bc_u(1); return *st = c; }
static BcU bc_ip(const BcU *a, const BcU *c, int n) { const BcU q = bc_vg()->q; BcU r = bc_u(0); for (int i = 0; i < n; i++) if (!bc_uz(a[i]) && !bc_uz(c[i])) r = bc_uaddmod(r, bc_umulmod(a[i], c[i], q), q); return r; }
/* uma volta da dobra dos geradores e do vetor publico; x e o desafio, xi o inverso */
static void bc_fold(BcU *g, BcU *w, int m, BcU x, BcU xi) { const BcVg *G = bc_vg(); for (int i = 0; i < m; i++) { g[i] = bc_umulmod(bc_upowmod(g[i], xi, G->p), bc_upowmod(g[m + i], x, G->p), G->p); w[i] = bc_uaddmod(bc_umulmod(w[i], xi, G->q), bc_umulmod(w[m + i], x, G->q), G->q); } }
static void bc_ipa_prove(BcU C, const BcU *v, int z, BcIpa *pf) {
    const BcVg *G = bc_vg(); BcU a[BC_VW], g[BC_VW], w[BC_VW] = {{{0}}}, st = bc_ipa_ch(&(BcU){{1, 0, 0, 0}}, C, bc_u((uint64_t)z)); memcpy(a, v, sizeof a); memcpy(g, G->g, sizeof g); w[z] = bc_u(1);
    const BcU u = bc_upowmod(G->u, bc_ipa_ch(&st, v[z], bc_u(0)), G->p);
    for (int k = 0, m = BC_VW / 2; m; m /= 2, k++) {
        pf->L[k] = bc_umulmod(bc_commit(g + m, a, m), bc_upowmod(u, bc_ip(a, w + m, m), G->p), G->p); pf->R[k] = bc_umulmod(bc_commit(g, a + m, m), bc_upowmod(u, bc_ip(a + m, w, m), G->p), G->p);
        const BcU x = bc_ipa_ch(&st, pf->L[k], pf->R[k]), xi = bc_upowmod(x, bc_usub(G->q, bc_u(2)), G->q);
        for (int i = 0; i < m; i++) a[i] = bc_uaddmod(bc_umulmod(a[i], x, G->q), bc_umulmod(a[m + i], xi, G->q), G->q);
        bc_fold(g, w, m, x, xi);
    }
    pf->a = a[0];
}
static int bc_ipa_verify(BcU C, int z, BcU y, const BcIpa *pf) {
    const BcVg *G = bc_vg(); BcU g[BC_VW], w[BC_VW] = {{{0}}}, st = bc_ipa_ch(&(BcU){{1, 0, 0, 0}}, C, bc_u((uint64_t)z)); memcpy(g, G->g, sizeof g); w[z] = bc_u(1);
    const BcU u = bc_upowmod(G->u, bc_ipa_ch(&st, y, bc_u(0)), G->p); BcU P = bc_umulmod(C, bc_upowmod(u, y, G->p), G->p);
    for (int k = 0, m = BC_VW / 2; m; m /= 2, k++) {
        const BcU x = bc_ipa_ch(&st, pf->L[k], pf->R[k]), xi = bc_upowmod(x, bc_usub(G->q, bc_u(2)), G->q), x2 = bc_umulmod(x, x, G->q), xi2 = bc_umulmod(xi, xi, G->q);
        P = bc_umulmod(bc_umulmod(P, bc_upowmod(pf->L[k], x2, G->p), G->p), bc_upowmod(pf->R[k], xi2, G->p), G->p); bc_fold(g, w, m, x, xi);
    }
    return !bc_ucmp(P, bc_umulmod(bc_upowmod(g[0], pf->a, G->p), bc_upowmod(u, bc_umulmod(pf->a, w[0], G->q), G->p), G->p));
}
/* arvore: a chave e o sha256 dela, 1 nibble por nivel; a folha guarda H(0 | chave | valor) e o no de cima entra como H(1 | compromisso) */
typedef struct { uint8_t h[32]; BcU leaf; } BcVk;
typedef struct { BcU C[8], y[8]; int z[8], n; BcIpa pf[8]; } BcVproof;
static int bc_vk_cmp(const void *a, const void *c) { return memcmp(a, c, 32); }
static int bc_nib(const uint8_t *h, int d) { return d & 1 ? h[d / 2] & 15 : h[d / 2] >> 4; }
static BcU bc_vk_child(BcU C) { uint8_t t[33] = {1}; bc_ube32(C, t + 1); return bc_hash_q(t, 33); }
static BcU bc_vk_leaf(const uint8_t h[32], const uint8_t *v, size_t n) { BcBytes t = {0}; bc_put(&t, 0); bc_add(&t, h, 32); bc_add(&t, v, n); const BcU r = bc_hash_q(t.p, t.n); bc_bfree(&t); return r; }
static BcU bc_vk_node(const BcVk *k, int lo, int hi, int d, const uint8_t *want, BcVproof *pf) {
    BcU v[BC_VW] = {{{0}}}; const int slot = want && pf->n < 8 ? pf->n++ : -1;
    for (int x = 0, i = lo; x < BC_VW; x++) { int j = i; while (j < hi && bc_nib(k[j].h, d) == x) j++; if (j - i == 1) v[x] = k[i].leaf; else if (j > i) v[x] = bc_vk_child(bc_vk_node(k, i, j, d + 1, want && bc_nib(want, d) == x ? want : NULL, pf)); i = j; }
    const BcU C = bc_commit(bc_vg()->g, v, BC_VW); if (slot >= 0) { pf->C[slot] = C; pf->z[slot] = bc_nib(want, d); pf->y[slot] = v[pf->z[slot]]; bc_ipa_prove(C, v, pf->z[slot], &pf->pf[slot]); }
    return C;
}
/* leaf = o escalar esperado na ponta (zero prova ausencia numa posicao vazia) */
static int bc_vk_verify(BcU root, const uint8_t h[32], BcU leaf, const BcVproof *pf) {
    if (pf->n < 1 || bc_ucmp(root, pf->C[0])) return 0;
    for (int i = 0; i < pf->n; i++) { if (pf->z[i] != bc_nib(h, i) || !bc_ipa_verify(pf->C[i], pf->z[i], pf->y[i], &pf->pf[i])) return 0; if (bc_ucmp(pf->y[i], i + 1 < pf->n ? bc_vk_child(pf->C[i + 1]) : leaf)) return 0; }
    return 1;
}
static int bc_op_verkle(Bc *b, BcSpan in) {
    BcSpan P, v, x, y; if (!bc_get(in, "pairs", &P) || *P.a != '[') return bc_fail(b, "missing pairs: [[key, value], ..]");
    const int c = bc_len(P); if (c < 1 || c > 64) return bc_fail(b, "from 1 to 64 pairs (didactic arithmetic, slow)"); BcVk *k = bc_alloc(b, sizeof *k * (size_t)c); int n = 0;
    for (const char *it = P.a; bc_next(P, &it, &v); n++) { BcBytes a, d; if (!bc_at(v, 0, &x) || !bc_at(v, 1, &y)) return bc_fail(b, "each pair is [key, value]"); if (!bc_data(b, x, "key", &a) || !bc_data(b, y, "value", &d)) return 0; bc_sha256(a.p, a.n, k[n].h); k[n].leaf = bc_vk_leaf(k[n].h, d.p, d.n); }
    qsort(k, (size_t)n, sizeof *k, bc_vk_cmp); for (int i = 1; i < n; i++) if (!memcmp(k[i - 1].h, k[i].h, 32)) return bc_fail(b, "duplicate key");
    BcBytes w; uint8_t h[32], t[32]; const int has = bc_get(in, "prove", &x); if (has) { if (!bc_data(b, x, "prove", &w)) return 0; bc_sha256(w.p, w.n, h); }
    BcVproof *pf = bc_alloc(b, sizeof *pf); const BcU C = bc_vk_node(k, 0, n, 0, has ? h : NULL, pf); bc_ube32(C, t); bc_p(b, "root commitment: 0x"); bc_phex(b, t, 32); bc_p(b, "\nkeys: %d, width %d", n, BC_VW);
    if (!has) return 1;
    BcU leaf = bc_u(0); int present = 0; for (int i = 0; i < n; i++) if (!memcmp(k[i].h, h, 32)) { leaf = k[i].leaf; present = 1; }
    const BcU end = pf->y[pf->n - 1]; const int empty = bc_uz(end);
    if (!present && !empty) { bc_p(b, "\nabsent: the slot holds another key (a full design also opens that key, here the proof stops)"); return 1; }
    bc_p(b, "\nproof: %d openings of %d bytes each (Merkle with the same width would send %d bytes of siblings per level)\nverified: %s, key %s", pf->n, 32 * (2 * BC_VL + 1), 32 * (BC_VW - 1), bc_vk_verify(C, h, leaf, pf) ? "yes" : "NO", present ? "present" : "proven absent");
    BcVproof *f = bc_alloc(b, sizeof *f); *f = *pf; f->pf[0].a = bc_uadd(f->pf[0].a, bc_u(1), NULL); bc_p(b, "\naltered proof accepted: %s\nproduction: a group with a hard discrete logarithm and one aggregated opening for the whole path (proofs module)", bc_vk_verify(C, h, leaf, f) ? "YES (bug)" : "no"); return 1;
}
