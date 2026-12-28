/* advcrypto/adv_proto.c: estruturas e protocolos de sessao.
 *   Arvore de Merkle (RFC 6962/9162: hash de folha e de no separados, prova de inclusao), acordo de chaves
 *   autenticado de tres Diffie-Hellman com pre-chave assinada (estilo X3DH, sobre a P-256) e a catraca dupla
 *   (catraca de DH + catraca simetrica, com chaves de mensagens puladas).
 * AVISO: codigo de estudo, nao auditado. O acordo e a catraca seguem a ESTRUTURA dos protocolos publicados, mas
 * com outras primitivas (P-256, HKDF-SHA256, ChaCha20 + HMAC truncado): nao conversam com nenhuma implementacao
 * real e nao tem pre-chaves de uso unico nem protecao contra repeticao da mensagem inicial. */

/* ---- arvore de Merkle ---- */
typedef struct { const uint8_t *p; size_t n; } AdvLeaf;
static void adv_merkle_leaf(const AdvLeaf *l, uint8_t out[32]) {
    AdvSha256 s; uint8_t z = 0; adv_sha256_init(&s); adv_sha256_update(&s, &z, 1); adv_sha256_update(&s, l->p, l->n); adv_sha256_final(&s, out);
}
static void adv_merkle_node(const uint8_t *l, const uint8_t *r, uint8_t out[32]) {
    AdvSha256 s; uint8_t o = 1; adv_sha256_init(&s); adv_sha256_update(&s, &o, 1); adv_sha256_update(&s, l, 32); adv_sha256_update(&s, r, 32); adv_sha256_final(&s, out);
}
static size_t adv_merkle_split(size_t n) { size_t k = 1; while (k * 2 < n) k *= 2; return k; }      /* maior potencia de 2 menor que n */
static void adv_merkle_root(const AdvLeaf *d, size_t n, uint8_t out[32]) {
    uint8_t l[32], r[32];
    if (n == 0) { adv_sha256("", 0, out); return; }
    if (n == 1) { adv_merkle_leaf(d, out); return; }
    size_t k = adv_merkle_split(n);
    adv_merkle_root(d, k, l); adv_merkle_root(d + k, n - k, r); adv_merkle_node(l, r, out);
}
/* caminho de auditoria da folha m; devolve o numero de hashes gravados em path (32 bytes cada) */
static int adv_merkle_path(const AdvLeaf *d, size_t n, size_t m, uint8_t *path) {
    if (n <= 1) return 0;
    size_t k = adv_merkle_split(n); int c;
    if (m < k) { c = adv_merkle_path(d, k, m, path); adv_merkle_root(d + k, n - k, path + 32 * c); }
    else { c = adv_merkle_path(d + k, n - k, m - k, path); adv_merkle_root(d, k, path + 32 * c); }
    return c + 1;
}
/* confere a inclusao so com a folha, o indice, o tamanho da arvore, o caminho e a raiz (RFC 9162 2.1.3.2) */
static int adv_merkle_verify(const AdvLeaf *leaf, size_t m, size_t n, const uint8_t *path, int np, const uint8_t root[32]) {
    uint8_t r[32]; size_t fn = m, sn = n - 1;
    if (m >= n) return 0;
    adv_merkle_leaf(leaf, r);
    for (int i = 0; i < np; i++) {
        const uint8_t *p = path + 32 * i;
        if (sn == 0) return 0;
        if ((fn & 1) || fn == sn) {
            adv_merkle_node(p, r, r);
            if (!(fn & 1)) while (fn && !(fn & 1)) { fn >>= 1; sn >>= 1; }
        } else adv_merkle_node(r, p, r);
        fn >>= 1; sn >>= 1;
    }
    return sn == 0 && adv_ct_eq(r, root, 32);
}

/* ---- Diffie-Hellman na P-256: o segredo e a coordenada x ---- */
typedef struct { AdvN sk; AdvPt pk; } AdvKeyPair;
static void adv_kp_gen(AdvKeyPair *k) { advsc_rand(&adv_p256, &k->sk); advec_gmul(&adv_p256, &k->sk, &k->pk); }
static void adv_ecdh(const AdvN *sk, const AdvPt *pk, uint8_t out[32]) {
    AdvPt s; AdvN x; advec_mul(&adv_p256, pk, sk, &s); advec_get_affine(&adv_p256, &s, &x, NULL); advn_to_be(&x, out, 32);
}

/* ---- acordo de tres DH com pre-chave assinada ----
 * Bob publica: chave de identidade IKb e pre-chave SPKb assinada por IKb. Alice confere a assinatura, gera uma
 * chave efemera EKa e calcula DH(IKa, SPKb) | DH(EKa, IKb) | DH(EKa, SPKb). As duas primeiras autenticam cada
 * lado; a terceira da sigilo futuro. */
typedef struct { AdvPt ik, spk; AdvN sig_r, sig_s; } AdvPrekeyBundle;
static void adv_ake_bundle(const AdvKeyPair *ikb, const AdvKeyPair *spkb, AdvPrekeyBundle *b) {
    uint8_t enc[33]; b->ik = ikb->pk; b->spk = spkb->pk;
    advec_encode(&adv_p256, &spkb->pk, enc); adv_ecdsa_sign(&adv_p256, &ikb->sk, enc, 33, &b->sig_r, &b->sig_s);
}
static void adv_ake_kdf(const uint8_t dh[96], uint8_t sk[32]) { adv_hkdf(NULL, 0, dh, 96, "katana-adv/3dh", sk, 32); }
/* Alice: 0 se a pre-chave nao esta assinada pela identidade de Bob */
static int adv_ake_initiate(const AdvKeyPair *ika, const AdvPrekeyBundle *b, AdvKeyPair *eka, uint8_t sk[32]) {
    uint8_t enc[33], dh[96];
    advec_encode(&adv_p256, &b->spk, enc);
    if (!adv_ecdsa_verify(&adv_p256, &b->ik, enc, 33, &b->sig_r, &b->sig_s)) return 0;
    adv_kp_gen(eka);
    adv_ecdh(&ika->sk, &b->spk, dh); adv_ecdh(&eka->sk, &b->ik, dh + 32); adv_ecdh(&eka->sk, &b->spk, dh + 64);
    adv_ake_kdf(dh, sk);
    return 1;
}
/* Bob: recebe a identidade e a efemera de Alice */
static void adv_ake_respond(const AdvKeyPair *ikb, const AdvKeyPair *spkb, const AdvPt *ika_pub, const AdvPt *eka_pub, uint8_t sk[32]) {
    uint8_t dh[96];
    adv_ecdh(&spkb->sk, ika_pub, dh); adv_ecdh(&ikb->sk, eka_pub, dh + 32); adv_ecdh(&spkb->sk, eka_pub, dh + 64);
    adv_ake_kdf(dh, sk);
}

/* ---- catraca dupla ---- */
#define ADV_RT_SKIP 16
#define ADV_RT_MAXMSG 256
typedef struct { uint8_t pub[33]; uint32_t n; uint8_t mk[32]; int used; } AdvSkipped;
typedef struct {
    AdvKeyPair dhs; AdvPt dhr; int have_dhr, have_cks, have_ckr;
    uint8_t rk[32], cks[32], ckr[32];
    uint32_t ns, nr, pn;
    AdvSkipped skip[ADV_RT_SKIP];
} AdvRatchet;
typedef struct { uint8_t dh[33]; uint32_t pn, n; int len; uint8_t ct[ADV_RT_MAXMSG], tag[16]; } AdvRMsg;
/* catraca raiz: (rk, ck) = HKDF(sal = rk, DH) */
static void adv_rt_kdf_rk(uint8_t rk[32], const uint8_t dh[32], uint8_t ck[32]) {
    uint8_t o[64]; adv_hkdf(rk, 32, dh, 32, "katana-adv/ratchet-root", o, 64); memcpy(rk, o, 32); memcpy(ck, o + 32, 32);
}
/* catraca simetrica: chave da mensagem = HMAC(ck, 1); proxima ck = HMAC(ck, 2). A ck antiga some. */
static void adv_rt_kdf_ck(uint8_t ck[32], uint8_t mk[32]) {
    uint8_t n[32]; adv_hmac(ck, 32, "\x01", 1, mk); adv_hmac(ck, 32, "\x02", 1, n); memcpy(ck, n, 32);
}
static void adv_rt_init_alice(AdvRatchet *r, const uint8_t sk[32], const AdvPt *bob_pub) {
    uint8_t dh[32]; memset(r, 0, sizeof *r);
    adv_kp_gen(&r->dhs); r->dhr = *bob_pub; r->have_dhr = 1; memcpy(r->rk, sk, 32);
    adv_ecdh(&r->dhs.sk, &r->dhr, dh); adv_rt_kdf_rk(r->rk, dh, r->cks); r->have_cks = 1;
}
static void adv_rt_init_bob(AdvRatchet *r, const uint8_t sk[32], const AdvKeyPair *bob) {
    memset(r, 0, sizeof *r); r->dhs = *bob; memcpy(r->rk, sk, 32);
}
/* cifra com chave de uso unico: ChaCha20 e HMAC sobre cabecalho + texto cifrado */
static void adv_rt_seal(const uint8_t mk[32], AdvRMsg *m, const uint8_t *in, int open, uint8_t *out, uint8_t tag[16]) {
    uint8_t k[76], hdr[41], t[32]; AdvHmac h;
    adv_hkdf(NULL, 0, mk, 32, "katana-adv/ratchet-msg", k, 76);
    memcpy(hdr, m->dh, 33);
    for (int i = 0; i < 4; i++) { hdr[33 + i] = (uint8_t)(m->pn >> (24 - 8 * i)); hdr[37 + i] = (uint8_t)(m->n >> (24 - 8 * i)); }
    if (!open) adv_chacha20_xor(k, 1, k + 64, in, out, (size_t)m->len);
    adv_hmac_init(&h, k + 32, 32); adv_hmac_update(&h, hdr, 41); adv_hmac_update(&h, open ? in : out, (size_t)m->len); adv_hmac_final(&h, t);
    memcpy(tag, t, 16);
    if (open) adv_chacha20_xor(k, 1, k + 64, in, out, (size_t)m->len);
}
static int adv_rt_encrypt(AdvRatchet *r, const uint8_t *pt, int len, AdvRMsg *m) {
    uint8_t mk[32];
    if (!r->have_cks || len > ADV_RT_MAXMSG) return 0;
    adv_rt_kdf_ck(r->cks, mk);
    advec_encode(&adv_p256, &r->dhs.pk, m->dh); m->pn = r->pn; m->n = r->ns++; m->len = len;
    adv_rt_seal(mk, m, pt, 0, m->ct, m->tag);
    return 1;
}
/* guarda as chaves das mensagens que ainda nao chegaram (ate o numero until) */
static int adv_rt_skip(AdvRatchet *r, uint32_t until) {
    if (!r->have_ckr) return 1;
    if (until - r->nr > ADV_RT_SKIP) return 0;
    while (r->nr < until) {
        int slot = -1;
        for (int i = 0; i < ADV_RT_SKIP; i++) if (!r->skip[i].used) { slot = i; break; }
        if (slot < 0) return 0;
        advec_encode(&adv_p256, &r->dhr, r->skip[slot].pub); r->skip[slot].n = r->nr++; r->skip[slot].used = 1;
        adv_rt_kdf_ck(r->ckr, r->skip[slot].mk);
    }
    return 1;
}
/* devolve o tamanho do texto ou -1; o estado so muda se a autenticacao passar */
static int adv_rt_decrypt(AdvRatchet *state, const AdvRMsg *msg, uint8_t *pt) {
    AdvRatchet r = *state; AdvRMsg m = *msg; uint8_t mk[32], tag[16], cur[33], dh[32]; AdvPt their;
    if (m.len < 0 || m.len > ADV_RT_MAXMSG) return -1;
    for (int i = 0; i < ADV_RT_SKIP; i++) if (r.skip[i].used && r.skip[i].n == m.n && memcmp(r.skip[i].pub, m.dh, 33) == 0) {
        adv_rt_seal(r.skip[i].mk, &m, m.ct, 1, pt, tag);
        if (!adv_ct_eq(tag, m.tag, 16)) return -1;
        state->skip[i].used = 0; memset(state->skip[i].mk, 0, 32);
        return m.len;
    }
    memset(cur, 0, 33);
    if (r.have_dhr) advec_encode(&adv_p256, &r.dhr, cur);
    if (memcmp(cur, m.dh, 33) != 0) {
        /* chave de DH nova do outro lado: fecha a cadeia antiga e gira a catraca de DH duas vezes */
        if (!advec_decode(&adv_p256, m.dh, &their) || !adv_rt_skip(&r, m.pn)) return -1;
        r.pn = r.ns; r.ns = 0; r.nr = 0; r.dhr = their; r.have_dhr = 1;
        adv_ecdh(&r.dhs.sk, &r.dhr, dh); adv_rt_kdf_rk(r.rk, dh, r.ckr); r.have_ckr = 1;
        adv_kp_gen(&r.dhs);
        adv_ecdh(&r.dhs.sk, &r.dhr, dh); adv_rt_kdf_rk(r.rk, dh, r.cks); r.have_cks = 1;
    }
    if (m.n < r.nr || !adv_rt_skip(&r, m.n)) return -1;
    adv_rt_kdf_ck(r.ckr, mk); r.nr++;
    adv_rt_seal(mk, &m, m.ct, 1, pt, tag);
    if (!adv_ct_eq(tag, m.tag, 16)) return -1;
    *state = r;
    return m.len;
}

static void adv_proto_test(void) {
    adv_curves_init();
    adv_t_group = "merkle";
    uint8_t root[32], path[8 * 32], buf[64];
    /* arvore de teste publica do Certificate Transparency: 8 folhas */
    static const char *lh[8] = { "", "00", "10", "2021", "3031", "40414243", "5051525354555657", "606162636465666768696a6b6c6d6e6f" };
    uint8_t store[8][16]; AdvLeaf d[8];
    for (int i = 0; i < 8; i++) { d[i].n = (size_t)adv_unhex(lh[i], store[i], 16); d[i].p = store[i]; }
    adv_merkle_root(d, 0, root);
    adv_check(adv_eqhex(root, 32, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), "empty tree root (RFC 6962)");
    adv_merkle_root(d, 1, root);
    adv_check(adv_eqhex(root, 32, "6e340b9cffb37a989ca544e6bb780a2c78901d3fb33738768511a30617afa01d"), "single-leaf root (CT test tree)");
    adv_merkle_root(d, 8, root);
    adv_check(adv_eqhex(root, 32, "5dc9da79a70659a9ad559cb701ded9a2ab9d823aad2f4960cfe370eff4604328"), "8-leaf root (CT test tree)");
    int ok = 1;
    for (size_t n = 1; n <= 8; n++) {
        adv_merkle_root(d, n, root);
        for (size_t m = 0; m < n; m++) { int np = adv_merkle_path(d, n, m, path); ok &= adv_merkle_verify(&d[m], m, n, path, np, root); }
    }
    adv_check(ok, "inclusion proofs verify for every leaf of every tree size 1..8");
    adv_merkle_root(d, 7, root); int np = adv_merkle_path(d, 7, 3, path);
    adv_check(!adv_merkle_verify(&d[4], 3, 7, path, np, root) && !adv_merkle_verify(&d[3], 2, 7, path, np, root), "inclusion proof rejects another leaf or index");

    adv_t_group = "key-agreement";
    AdvKeyPair ika, ikb, spkb, eka, evil; AdvPrekeyBundle b; uint8_t ska[32], skb[32];
    adv_kp_gen(&ika); adv_kp_gen(&ikb); adv_kp_gen(&spkb); adv_kp_gen(&evil);
    adv_ake_bundle(&ikb, &spkb, &b);
    ok = adv_ake_initiate(&ika, &b, &eka, ska); adv_ake_respond(&ikb, &spkb, &ika.pk, &eka.pk, skb);
    adv_check(ok && memcmp(ska, skb, 32) == 0, "3-DH key agreement: both sides derive the same key");
    b.spk = evil.pk;
    adv_check(!adv_ake_initiate(&ika, &b, &eka, ska), "3-DH: a substituted prekey fails the signature check");
    adv_ake_bundle(&ikb, &spkb, &b); adv_ake_initiate(&ika, &b, &eka, ska);
    adv_ake_respond(&ikb, &spkb, &evil.pk, &eka.pk, skb);
    adv_check(memcmp(ska, skb, 32) != 0, "3-DH: an impersonated identity does not get the same key");

    adv_t_group = "double-ratchet";
    static AdvRatchet A, B; static AdvRMsg m1, m2, m3, m4, m5;
    adv_ake_respond(&ikb, &spkb, &ika.pk, &eka.pk, skb);
    adv_rt_init_alice(&A, ska, &spkb.pk); adv_rt_init_bob(&B, skb, &spkb);
    adv_rt_encrypt(&A, (const uint8_t *)"hi bob", 6, &m1);
    adv_check(adv_rt_decrypt(&B, &m1, buf) == 6 && memcmp(buf, "hi bob", 6) == 0, "ratchet: first message decrypts");
    adv_rt_encrypt(&B, (const uint8_t *)"hi alice", 8, &m2);
    adv_check(adv_rt_decrypt(&A, &m2, buf) == 8 && memcmp(buf, "hi alice", 8) == 0, "ratchet: reply decrypts after a DH ratchet step");
    /* fora de ordem: tres mensagens, chegam 3, 1, 2 */
    adv_rt_encrypt(&A, (const uint8_t *)"one", 3, &m3); adv_rt_encrypt(&A, (const uint8_t *)"two", 3, &m4); adv_rt_encrypt(&A, (const uint8_t *)"three", 5, &m5);
    ok = adv_rt_decrypt(&B, &m5, buf) == 5 && memcmp(buf, "three", 5) == 0;
    ok &= adv_rt_decrypt(&B, &m3, buf) == 3 && memcmp(buf, "one", 3) == 0;
    ok &= adv_rt_decrypt(&B, &m4, buf) == 3 && memcmp(buf, "two", 3) == 0;
    adv_check(ok, "ratchet: out-of-order messages decrypt with skipped keys");
    adv_check(adv_rt_decrypt(&B, &m4, buf) == -1, "ratchet: a replayed message is rejected (key was erased)");
    adv_check(memcmp(m1.dh, m3.dh, 33) != 0, "ratchet: the DH key changes after each round trip");
    adv_rt_encrypt(&B, (const uint8_t *)"secret", 6, &m2); m2.ct[0] ^= 1;
    adv_check(adv_rt_decrypt(&A, &m2, buf) == -1, "ratchet: a tampered ciphertext is rejected");
    m2.ct[0] ^= 1;
    adv_check(adv_rt_decrypt(&A, &m2, buf) == 6, "ratchet: state is untouched by the failed attempt");
}
