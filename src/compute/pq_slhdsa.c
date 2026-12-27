/* ---------- compute/pq_slhdsa.c: SLH-DSA (FIPS 205), assinatura digital sem estado baseada em hash ----------
 * Os 12 conjuntos de parametros (SHAKE e SHA2, 128/192/256, s e f): geracao de chaves, assinatura (hedged ou deterministica),
 * verificacao, interface externa com contexto e variante com pre-hash. WOTS+, XMSS, hiperarvore e FORS como na norma.
 * As variantes "s" assinam devagar (milhoes de hashes); as "f" sao rapidas e tem assinatura maior.
 * AVISO: codigo nao auditado; sem garantia de tempo constante. */

typedef struct { const char *name; int sha2, n, h, d, hp, a, k, m; } SlhP;
static const SlhP SLH_SETS[12] = {
    {"SHAKE-128s", 0, 16, 63, 7, 9, 12, 14, 30}, {"SHAKE-128f", 0, 16, 66, 22, 3, 6, 33, 34},
    {"SHAKE-192s", 0, 24, 63, 7, 9, 14, 17, 39}, {"SHAKE-192f", 0, 24, 66, 22, 3, 8, 33, 42},
    {"SHAKE-256s", 0, 32, 64, 8, 8, 14, 22, 47}, {"SHAKE-256f", 0, 32, 68, 17, 4, 9, 35, 49},
    {"SHA2-128s", 1, 16, 63, 7, 9, 12, 14, 30}, {"SHA2-128f", 1, 16, 66, 22, 3, 6, 33, 34},
    {"SHA2-192s", 1, 24, 63, 7, 9, 14, 17, 39}, {"SHA2-192f", 1, 24, 66, 22, 3, 8, 33, 42},
    {"SHA2-256s", 1, 32, 64, 8, 8, 14, 22, 47}, {"SHA2-256f", 1, 32, 68, 17, 4, 9, 35, 49}};
/* aceita "SHAKE-128s", "SLH-DSA-SHAKE-128s", minusculas */
static const SlhP *slh_params(const char *name) {
    if (!strncasecmp(name, "SLH-DSA-", 8)) name += 8;
    for (int i = 0; i < 12; i++) if (!strcasecmp(SLH_SETS[i].name, name)) return &SLH_SETS[i];
    return NULL;
}
#define SLH_LEN(p) (2 * (p)->n + 3)
static size_t slh_sig_len(const SlhP *p) { return (size_t)p->n * (size_t)(1 + p->k * (1 + p->a) + p->h + p->d * SLH_LEN(p)); }

/* endereco de 32 bytes: camada(4) arvore(12) tipo(4) e tres palavras */
enum { SLH_WOTS_HASH, SLH_WOTS_PK, SLH_TREE, SLH_FORS_TREE, SLH_FORS_ROOTS, SLH_WOTS_PRF, SLH_FORS_PRF };
typedef struct { unsigned char b[32]; } SlhAdrs;
static void slh_w32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
static uint32_t slh_r32(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void slh_set_layer(SlhAdrs *a, uint32_t v) { slh_w32(a->b, v); }
static void slh_set_tree(SlhAdrs *a, uint64_t v) { slh_w32(a->b + 4, 0); slh_w32(a->b + 8, (uint32_t)(v >> 32)); slh_w32(a->b + 12, (uint32_t)v); }
static void slh_set_type(SlhAdrs *a, uint32_t t) { slh_w32(a->b + 16, t); memset(a->b + 20, 0, 12); }
static void slh_set_keypair(SlhAdrs *a, uint32_t v) { slh_w32(a->b + 20, v); }
static void slh_set_chain(SlhAdrs *a, uint32_t v) { slh_w32(a->b + 24, v); }       /* tambem altura da arvore */
static void slh_set_hash(SlhAdrs *a, uint32_t v) { slh_w32(a->b + 28, v); }        /* tambem indice na arvore */

/* contexto de uma operacao: parametros e as sementes */
typedef struct { const SlhP *p; const unsigned char *pkseed, *skseed; } SlhCtx;
/* funcao de hash com tweak: which 0 = F e PRF (sempre SHA-256 nas variantes SHA2), 1 = H e T_l (SHA-512 nas categorias 3 e 5) */
static void slh_thash(const SlhCtx *c, int which, const SlhAdrs *adrs, const unsigned char *m, size_t mn, unsigned char *out) {
    const int n = c->p->n;
    if (!c->p->sha2) {
        PqXof x; pq_shake256_init(&x); pq_xof_absorb(&x, c->pkseed, (size_t)n); pq_xof_absorb(&x, adrs->b, 32); pq_xof_absorb(&x, m, mn); pq_xof_squeeze(&x, out, (size_t)n);
        return;
    }
    unsigned char ac[22], zero[128] = {0}, dg[64];
    ac[0] = adrs->b[3]; memcpy(ac + 1, adrs->b + 8, 8); ac[9] = adrs->b[19]; memcpy(ac + 10, adrs->b + 20, 12);
    if (which == 0 || n == 16) { PqSha256 s; pq_sha256_init(&s, 256); pq_sha256_update(&s, c->pkseed, (size_t)n); pq_sha256_update(&s, zero, (size_t)(64 - n)); pq_sha256_update(&s, ac, 22); pq_sha256_update(&s, m, mn); pq_sha256_final(&s, dg); }
    else { PqSha512 s; pq_sha512_init(&s, 512); pq_sha512_update(&s, c->pkseed, (size_t)n); pq_sha512_update(&s, zero, (size_t)(128 - n)); pq_sha512_update(&s, ac, 22); pq_sha512_update(&s, m, mn); pq_sha512_final(&s, dg); }
    memcpy(out, dg, (size_t)n);
}
static void slh_prf(const SlhCtx *c, const SlhAdrs *adrs, unsigned char *out) { slh_thash(c, 0, adrs, c->skseed, (size_t)c->p->n, out); }
/* HMAC com SHA-256 (n = 16) ou SHA-512, sobre duas partes */
static void slh_hmac(int big, const unsigned char *key, size_t kn, const unsigned char *a, size_t an, const unsigned char *b, size_t bn, unsigned char *out) {
    const size_t bs = big ? 128 : 64, hl = big ? 64 : 32; unsigned char pad[128], in[64];
    for (int pass = 0; pass < 2; pass++) {
        memset(pad, pass ? 0x5c : 0x36, bs);
        for (size_t i = 0; i < kn; i++) pad[i] ^= key[i];
        if (big) { PqSha512 s; pq_sha512_init(&s, 512); pq_sha512_update(&s, pad, bs); if (pass) pq_sha512_update(&s, in, hl); else { pq_sha512_update(&s, a, an); pq_sha512_update(&s, b, bn); } pq_sha512_final(&s, pass ? out : in); }
        else { PqSha256 s; pq_sha256_init(&s, 256); pq_sha256_update(&s, pad, bs); if (pass) pq_sha256_update(&s, in, hl); else { pq_sha256_update(&s, a, an); pq_sha256_update(&s, b, bn); } pq_sha256_final(&s, pass ? out : in); }
    }
}
/* PRF_msg: o randomizador R */
static void slh_prf_msg(const SlhP *p, const unsigned char *skprf, const unsigned char *optrand, const unsigned char *m, size_t mn, unsigned char *R) {
    const size_t n = (size_t)p->n;
    if (!p->sha2) { PqXof x; pq_shake256_init(&x); pq_xof_absorb(&x, skprf, n); pq_xof_absorb(&x, optrand, n); pq_xof_absorb(&x, m, mn); pq_xof_squeeze(&x, R, n); return; }
    unsigned char dg[64]; slh_hmac(p->n != 16, skprf, n, optrand, n, m, mn, dg); memcpy(R, dg, n);
}
/* H_msg: resumo de m bytes da mensagem */
static void slh_hmsg(const SlhP *p, const unsigned char *R, const unsigned char *pkseed, const unsigned char *pkroot, const unsigned char *m, size_t mn, unsigned char *out) {
    const size_t n = (size_t)p->n;
    if (!p->sha2) { PqXof x; pq_shake256_init(&x); pq_xof_absorb(&x, R, n); pq_xof_absorb(&x, pkseed, n); pq_xof_absorb(&x, pkroot, n); pq_xof_absorb(&x, m, mn); pq_xof_squeeze(&x, out, (size_t)p->m); return; }
    const int big = p->n != 16; const size_t hl = big ? 64 : 32; unsigned char seed[2 * 32 + 64 + 4], dg[64];
    memcpy(seed, R, n); memcpy(seed + n, pkseed, n);
    if (big) { PqSha512 s; pq_sha512_init(&s, 512); pq_sha512_update(&s, R, n); pq_sha512_update(&s, pkseed, n); pq_sha512_update(&s, pkroot, n); pq_sha512_update(&s, m, mn); pq_sha512_final(&s, seed + 2 * n); }
    else { PqSha256 s; pq_sha256_init(&s, 256); pq_sha256_update(&s, R, n); pq_sha256_update(&s, pkseed, n); pq_sha256_update(&s, pkroot, n); pq_sha256_update(&s, m, mn); pq_sha256_final(&s, seed + 2 * n); }
    const size_t sl = 2 * n + hl;                /* MGF1 */
    for (size_t o = 0, ctr = 0; o < (size_t)p->m; o += hl, ctr++) {
        slh_w32(seed + sl, (uint32_t)ctr);
        if (big) { PqSha512 s; pq_sha512_init(&s, 512); pq_sha512_update(&s, seed, sl + 4); pq_sha512_final(&s, dg); }
        else { PqSha256 s; pq_sha256_init(&s, 256); pq_sha256_update(&s, seed, sl + 4); pq_sha256_final(&s, dg); }
        memcpy(out + o, dg, (size_t)p->m - o < hl ? (size_t)p->m - o : hl);
    }
}
/* base_2b: out_len inteiros de b bits lidos de X em ordem big-endian */
static void slh_base2b(const unsigned char *x, int b, int outlen, uint32_t *out) {
    int in = 0, bits = 0; uint64_t total = 0;
    for (int i = 0; i < outlen; i++) {
        while (bits < b) { total = (total << 8) | x[in++]; bits += 8; }
        bits -= b; out[i] = (uint32_t)((total >> bits) & ((1u << b) - 1));
    }
}
/* cadeia WOTS+: aplica F s vezes a partir do passo i */
static void slh_chain(const SlhCtx *c, const unsigned char *x, int i, int s, SlhAdrs *adrs, unsigned char *out) {
    memmove(out, x, (size_t)c->p->n);
    for (int j = i; j < i + s; j++) { slh_set_hash(adrs, (uint32_t)j); slh_thash(c, 0, adrs, out, (size_t)c->p->n, out); }
}
/* os len digitos base 16 da mensagem de n bytes, com a soma de verificacao */
static void slh_wots_digits(const SlhP *p, const unsigned char *m, uint32_t *d) {
    const int len1 = 2 * p->n; uint32_t csum = 0; unsigned char cb[2];
    slh_base2b(m, 4, len1, d);
    for (int i = 0; i < len1; i++) csum += 15 - d[i];
    csum <<= 4; cb[0] = (unsigned char)(csum >> 8); cb[1] = (unsigned char)csum;
    slh_base2b(cb, 4, 3, d + len1);
}
static void slh_wots_pkgen(const SlhCtx *c, SlhAdrs *adrs, unsigned char *pk) {
    const int n = c->p->n, len = SLH_LEN(c->p); unsigned char tmp[67 * 32], sk[32];
    SlhAdrs ska = *adrs; const uint32_t kp = slh_r32(adrs->b + 20);
    slh_set_type(&ska, SLH_WOTS_PRF); slh_set_keypair(&ska, kp);
    for (int i = 0; i < len; i++) {
        slh_set_chain(&ska, (uint32_t)i); slh_prf(c, &ska, sk);
        slh_set_chain(adrs, (uint32_t)i); slh_chain(c, sk, 0, 15, adrs, tmp + i * n);
    }
    SlhAdrs pka = *adrs; slh_set_type(&pka, SLH_WOTS_PK); slh_set_keypair(&pka, kp);
    slh_thash(c, 1, &pka, tmp, (size_t)(len * n), pk);
}
static void slh_wots_sign(const SlhCtx *c, const unsigned char *m, SlhAdrs *adrs, unsigned char *sig) {
    const int n = c->p->n, len = SLH_LEN(c->p); uint32_t d[67]; unsigned char sk[32];
    slh_wots_digits(c->p, m, d);
    SlhAdrs ska = *adrs; slh_set_type(&ska, SLH_WOTS_PRF); slh_set_keypair(&ska, slh_r32(adrs->b + 20));
    for (int i = 0; i < len; i++) {
        slh_set_chain(&ska, (uint32_t)i); slh_prf(c, &ska, sk);
        slh_set_chain(adrs, (uint32_t)i); slh_chain(c, sk, 0, (int)d[i], adrs, sig + i * n);
    }
}
static void slh_wots_pk_from_sig(const SlhCtx *c, const unsigned char *sig, const unsigned char *m, SlhAdrs *adrs, unsigned char *pk) {
    const int n = c->p->n, len = SLH_LEN(c->p); uint32_t d[67]; unsigned char tmp[67 * 32];
    slh_wots_digits(c->p, m, d);
    for (int i = 0; i < len; i++) { slh_set_chain(adrs, (uint32_t)i); slh_chain(c, sig + i * n, (int)d[i], 15 - (int)d[i], adrs, tmp + i * n); }
    SlhAdrs pka = *adrs; slh_set_type(&pka, SLH_WOTS_PK); slh_set_keypair(&pka, slh_r32(adrs->b + 20));
    slh_thash(c, 1, &pka, tmp, (size_t)(len * n), pk);
}
/* no i da altura z de uma arvore XMSS */
static void slh_xmss_node(const SlhCtx *c, uint32_t i, int z, SlhAdrs *adrs, unsigned char *node) {
    if (z == 0) { slh_set_type(adrs, SLH_WOTS_HASH); slh_set_keypair(adrs, i); slh_wots_pkgen(c, adrs, node); return; }
    unsigned char lr[64]; const int n = c->p->n;
    slh_xmss_node(c, 2 * i, z - 1, adrs, lr); slh_xmss_node(c, 2 * i + 1, z - 1, adrs, lr + n);
    slh_set_type(adrs, SLH_TREE); slh_set_chain(adrs, (uint32_t)z); slh_set_hash(adrs, i);
    slh_thash(c, 1, adrs, lr, (size_t)(2 * n), node);
}
/* assinatura XMSS: len*n bytes de WOTS+ e h' nos de autenticacao */
static void slh_xmss_sign(const SlhCtx *c, const unsigned char *m, uint32_t idx, SlhAdrs *adrs, unsigned char *sig) {
    const int n = c->p->n, len = SLH_LEN(c->p);
    for (int j = 0; j < c->p->hp; j++) slh_xmss_node(c, (idx >> j) ^ 1, j, adrs, sig + (len + j) * n);
    slh_set_type(adrs, SLH_WOTS_HASH); slh_set_keypair(adrs, idx); slh_wots_sign(c, m, adrs, sig);
}
/* sobe um caminho de autenticacao: comum a XMSS (H) e FORS (H); height0 e a altura do primeiro pai */
static void slh_climb(const SlhCtx *c, unsigned char *node, uint32_t idx, uint32_t tidx, const unsigned char *auth, int levels, SlhAdrs *adrs) {
    const int n = c->p->n; unsigned char lr[64];
    for (int k = 0; k < levels; k++) {
        slh_set_chain(adrs, (uint32_t)(k + 1));
        if (((idx >> k) & 1) == 0) { tidx /= 2; memcpy(lr, node, (size_t)n); memcpy(lr + n, auth + k * n, (size_t)n); }
        else { tidx = (tidx - 1) / 2; memcpy(lr, auth + k * n, (size_t)n); memcpy(lr + n, node, (size_t)n); }
        slh_set_hash(adrs, tidx);
        slh_thash(c, 1, adrs, lr, (size_t)(2 * n), node);
    }
}
static void slh_xmss_pk_from_sig(const SlhCtx *c, uint32_t idx, const unsigned char *sig, const unsigned char *m, SlhAdrs *adrs, unsigned char *root) {
    const int n = c->p->n, len = SLH_LEN(c->p);
    slh_set_type(adrs, SLH_WOTS_HASH); slh_set_keypair(adrs, idx); slh_wots_pk_from_sig(c, sig, m, adrs, root);
    slh_set_type(adrs, SLH_TREE); slh_set_hash(adrs, idx);
    slh_climb(c, root, idx, idx, sig + len * n, c->p->hp, adrs);
}
/* hiperarvore: d assinaturas XMSS encadeadas */
static void slh_ht_sign(const SlhCtx *c, const unsigned char *m, uint64_t itree, uint32_t ileaf, unsigned char *sig) {
    const int n = c->p->n, xl = (SLH_LEN(c->p) + c->p->hp) * n; unsigned char root[32];
    SlhAdrs adrs; memset(&adrs, 0, sizeof adrs);
    memcpy(root, m, (size_t)n);
    for (int j = 0; j < c->p->d; j++) {
        if (j) { ileaf = (uint32_t)(itree & ((1u << c->p->hp) - 1)); itree >>= c->p->hp; }
        slh_set_layer(&adrs, (uint32_t)j); slh_set_tree(&adrs, itree);
        slh_xmss_sign(c, root, ileaf, &adrs, sig + (size_t)j * xl);
        if (j < c->p->d - 1) { unsigned char r2[32]; slh_xmss_pk_from_sig(c, ileaf, sig + (size_t)j * xl, root, &adrs, r2); memcpy(root, r2, (size_t)n); }
    }
}
static int slh_ht_verify(const SlhCtx *c, const unsigned char *m, const unsigned char *sig, uint64_t itree, uint32_t ileaf, const unsigned char *pkroot) {
    const int n = c->p->n, xl = (SLH_LEN(c->p) + c->p->hp) * n; unsigned char node[32], r2[32];
    SlhAdrs adrs; memset(&adrs, 0, sizeof adrs);
    memcpy(node, m, (size_t)n);
    for (int j = 0; j < c->p->d; j++) {
        if (j) { ileaf = (uint32_t)(itree & ((1u << c->p->hp) - 1)); itree >>= c->p->hp; }
        slh_set_layer(&adrs, (uint32_t)j); slh_set_tree(&adrs, itree);
        slh_xmss_pk_from_sig(c, ileaf, sig + (size_t)j * xl, node, &adrs, r2); memcpy(node, r2, (size_t)n);
    }
    return pq_ct_diff(node, pkroot, (size_t)n) == 0;
}
/* FORS: k arvores de altura a */
static void slh_fors_sk(const SlhCtx *c, const SlhAdrs *adrs, uint32_t idx, unsigned char *out) {
    SlhAdrs ska = *adrs; slh_set_type(&ska, SLH_FORS_PRF); slh_set_keypair(&ska, slh_r32(adrs->b + 20)); slh_set_hash(&ska, idx);
    slh_prf(c, &ska, out);
}
static void slh_fors_node(const SlhCtx *c, uint32_t i, int z, SlhAdrs *adrs, unsigned char *node) {
    const int n = c->p->n;
    if (z == 0) { unsigned char sk[32]; slh_fors_sk(c, adrs, i, sk); slh_set_chain(adrs, 0); slh_set_hash(adrs, i); slh_thash(c, 0, adrs, sk, (size_t)n, node); return; }
    unsigned char lr[64];
    slh_fors_node(c, 2 * i, z - 1, adrs, lr); slh_fors_node(c, 2 * i + 1, z - 1, adrs, lr + n);
    slh_set_chain(adrs, (uint32_t)z); slh_set_hash(adrs, i);
    slh_thash(c, 1, adrs, lr, (size_t)(2 * n), node);
}
static void slh_fors_sign(const SlhCtx *c, const unsigned char *md, SlhAdrs *adrs, unsigned char *sig) {
    const int n = c->p->n, a = c->p->a; uint32_t ind[35];
    slh_base2b(md, a, c->p->k, ind);
    for (int i = 0; i < c->p->k; i++) {
        unsigned char *s = sig + (size_t)i * (size_t)(a + 1) * n;
        slh_fors_sk(c, adrs, ((uint32_t)i << a) + ind[i], s);
        for (int j = 0; j < a; j++) slh_fors_node(c, ((uint32_t)i << (a - j)) + ((ind[i] >> j) ^ 1), j, adrs, s + (size_t)(1 + j) * n);
    }
}
static void slh_fors_pk_from_sig(const SlhCtx *c, const unsigned char *sig, const unsigned char *md, SlhAdrs *adrs, unsigned char *pk) {
    const int n = c->p->n, a = c->p->a; uint32_t ind[35]; unsigned char roots[35 * 32];
    slh_base2b(md, a, c->p->k, ind);
    for (int i = 0; i < c->p->k; i++) {
        const unsigned char *s = sig + (size_t)i * (size_t)(a + 1) * n; const uint32_t ti = ((uint32_t)i << a) + ind[i];
        slh_set_chain(adrs, 0); slh_set_hash(adrs, ti);
        slh_thash(c, 0, adrs, s, (size_t)n, roots + i * n);
        slh_climb(c, roots + i * n, ind[i], ti, s + n, a, adrs);
    }
    SlhAdrs pka = *adrs; slh_set_type(&pka, SLH_FORS_ROOTS); slh_set_keypair(&pka, slh_r32(adrs->b + 20));
    slh_thash(c, 1, &pka, roots, (size_t)(c->p->k * n), pk);
}
/* slh_keygen_internal (Alg. 18): sk = SK.seed || SK.prf || PK.seed || PK.root (4n), pk = PK.seed || PK.root (2n) */
static void slh_keygen_internal(const SlhP *p, const unsigned char *skseed, const unsigned char *skprf, const unsigned char *pkseed, unsigned char *sk, unsigned char *pk) {
    const size_t n = (size_t)p->n; SlhCtx c = {p, pkseed, skseed}; SlhAdrs adrs; unsigned char root[32];
    memset(&adrs, 0, sizeof adrs); slh_set_layer(&adrs, (uint32_t)(p->d - 1));
    slh_xmss_node(&c, 0, p->hp, &adrs, root);
    memcpy(sk, skseed, n); memcpy(sk + n, skprf, n); memcpy(sk + 2 * n, pkseed, n); memcpy(sk + 3 * n, root, n);
    memcpy(pk, pkseed, n); memcpy(pk + n, root, n);
}
/* separa o resumo em md, indice da arvore e indice da folha */
static void slh_split_digest(const SlhP *p, const unsigned char *dg, uint64_t *itree, uint32_t *ileaf) {
    const int mdl = (p->k * p->a + 7) / 8, tl = (p->h - p->h / p->d + 7) / 8, ll = (p->h / p->d + 7) / 8;
    uint64_t t = 0, l = 0;
    for (int i = 0; i < tl; i++) t = t << 8 | dg[mdl + i];
    for (int i = 0; i < ll; i++) l = l << 8 | dg[mdl + tl + i];
    const int tb = p->h - p->h / p->d;
    *itree = tb >= 64 ? t : t & ((1ULL << tb) - 1); *ileaf = (uint32_t)(l & ((1ULL << (p->h / p->d)) - 1));
}
/* slh_sign_internal (Alg. 19): addrnd = NULL na variante deterministica (usa PK.seed) */
static void slh_sign_internal(const SlhP *p, const unsigned char *m, size_t mn, const unsigned char *sk, const unsigned char *addrnd, unsigned char *sig) {
    const size_t n = (size_t)p->n; const unsigned char *skseed = sk, *skprf = sk + n, *pkseed = sk + 2 * n, *pkroot = sk + 3 * n;
    SlhCtx c = {p, pkseed, skseed}; unsigned char dg[64], pkfors[32]; uint64_t itree; uint32_t ileaf; SlhAdrs adrs;
    slh_prf_msg(p, skprf, addrnd ? addrnd : pkseed, m, mn, sig);
    slh_hmsg(p, sig, pkseed, pkroot, m, mn, dg);
    slh_split_digest(p, dg, &itree, &ileaf);
    memset(&adrs, 0, sizeof adrs); slh_set_tree(&adrs, itree); slh_set_type(&adrs, SLH_FORS_TREE); slh_set_keypair(&adrs, ileaf);
    unsigned char *sf = sig + n, *sh = sf + (size_t)p->k * (size_t)(p->a + 1) * n;
    slh_fors_sign(&c, dg, &adrs, sf);
    slh_fors_pk_from_sig(&c, sf, dg, &adrs, pkfors);
    slh_ht_sign(&c, pkfors, itree, ileaf, sh);
}
/* slh_verify_internal (Alg. 20): 1 = valida */
static int slh_verify_internal(const SlhP *p, const unsigned char *m, size_t mn, const unsigned char *sig, size_t sn, const unsigned char *pk) {
    const size_t n = (size_t)p->n;
    if (sn != slh_sig_len(p)) return 0;
    SlhCtx c = {p, pk, NULL}; unsigned char dg[64], pkfors[32]; uint64_t itree; uint32_t ileaf; SlhAdrs adrs;
    slh_hmsg(p, sig, pk, pk + n, m, mn, dg);
    slh_split_digest(p, dg, &itree, &ileaf);
    memset(&adrs, 0, sizeof adrs); slh_set_tree(&adrs, itree); slh_set_type(&adrs, SLH_FORS_TREE); slh_set_keypair(&adrs, ileaf);
    const unsigned char *sf = sig + n, *sh = sf + (size_t)p->k * (size_t)(p->a + 1) * n;
    slh_fors_pk_from_sig(&c, sf, dg, &adrs, pkfors);
    return slh_ht_verify(&c, pkfors, sh, itree, ileaf, pk + n);
}
/* interfaces externas; ph = NULL ou "" para a pura. 0 = falha */
static int slh_keygen(const SlhP *p, unsigned char *sk, unsigned char *pk) {
    unsigned char r[96];
    if (!pq_random(r, (size_t)3 * p->n)) return 0;
    slh_keygen_internal(p, r, r + p->n, r + 2 * p->n, sk, pk);
    return 1;
}
static int slh_sign(const SlhP *p, const unsigned char *sk, const unsigned char *m, size_t mn, const unsigned char *ctx, size_t cn, const char *ph, int deterministic, unsigned char *sig) {
    unsigned char rnd[32]; size_t fn;
    if (!deterministic && !pq_random(rnd, (size_t)p->n)) return 0;
    unsigned char *f = pq_format_msg(m, mn, ctx, cn, ph, &fn);
    if (!f) return 0;
    slh_sign_internal(p, f, fn, sk, deterministic ? NULL : rnd, sig);
    free(f);
    return 1;
}
static int slh_verify(const SlhP *p, const unsigned char *pk, const unsigned char *m, size_t mn, const unsigned char *ctx, size_t cn, const char *ph, const unsigned char *sig, size_t sn) {
    size_t fn; unsigned char *f = pq_format_msg(m, mn, ctx, cn, ph, &fn);
    if (!f) return 0;
    const int ok = slh_verify_internal(p, f, fn, sig, sn, pk);
    free(f);
    return ok;
}
