/* compute/adv_musig2.c: assinatura de Schnorr da BIP-340 e multiassinatura de duas rodadas MuSig2 (BIP-327), sobre a secp256k1.
 *   BIP-340: chaves so com x, nonce derivado com hash marcado (tagged hash), verificacao com R de y par.
 *   MuSig2: agregacao de chaves (KeyAgg, com a otimizacao da segunda chave), ajustes (tweaks) simples e so-x, agregacao de
 *   nonces (dois nonces por signatario: e isso que permite duas rodadas em vez das tres da multiassinatura antiga de
 *   adv_sig.c), assinatura parcial, verificacao parcial e agregacao. Conferido contra os vetores oficiais das duas BIPs
 *   (adv_musig2_vectors.inc).
 * AVISO: codigo de estudo, nao auditado e nao de tempo constante. A geracao de nonce da BIP-327 (NonceGen) nao esta aqui:
 * os testes usam os nonces dos vetores ou o gerador do laboratorio. Reusar um secnonce entrega a chave privada. */

static AdvCurve adm_k1;
static int adm_ready;
static void adm_init(void) {
    if (adm_ready) return;
    adv_curves_init();
    advec_setup(&adm_k1,
        "fffffffffffffffffffffffffffffffffffffffffffffffffffffffefffffc2f",
        "fffffffffffffffffffffffffffffffebaaedce6af48a03bbfd25e8cd0364141",
        "0", "7",
        "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798",
        "483ada7726a3c4655da4fbfc0e1108a8fd17b448a68554199c47d08ffb10d4b8", 32, 32);
    adm_ready = 1;
}
#define ADM_C (&adm_k1)

/* hash marcado: SHA256(SHA256(tag) || SHA256(tag) || dados) */
static void adm_th_init(AdvSha256 *s, const char *tag) {
    uint8_t h[32]; adv_sha256(tag, strlen(tag), h);
    adv_sha256_init(s); adv_sha256_update(s, h, 32); adv_sha256_update(s, h, 32);
}
static int adm_even(const AdvPt *P) { AdvN x, y; advec_get_affine(ADM_C, P, &x, &y); return !(y.v[0] & 1); }
static void adm_xbytes(const AdvPt *P, uint8_t out[32]) { AdvN x; advec_get_affine(ADM_C, P, &x, NULL); advn_to_be(&x, out, 32); }
static void adm_be32(const AdvN *a, uint8_t out[32]) { advn_to_be(a, out, 32); }
/* lift_x: o ponto de y par com esse x; 0 se x >= p ou se nao ha ponto */
static int adm_lift_x(const uint8_t x[32], AdvPt *P) { uint8_t c[33]; c[0] = 2; memcpy(c + 1, x, 32); return advec_decode(ADM_C, c, P); }
/* ponto comprimido de 33 bytes; com ext, 33 zeros e o infinito */
static int adm_cpoint(const uint8_t *b, int ext, AdvPt *P) {
    if (ext) { int z = 1; for (int i = 0; i < 33; i++) if (b[i]) z = 0; if (z) { advec_inf(P); return 1; } }
    return advec_decode(ADM_C, b, P);
}
static void adm_neg_sc(const AdvN *a, AdvN *r) { AdvN z; advn_zero(&z); advsc_sub(ADM_C, &z, a, r); }

/* ---- BIP-340 ---- */
static int adm_bip340_sign(const uint8_t sk[32], const uint8_t *msg, size_t mn, const uint8_t aux[32], uint8_t sig[64]) {
    const AdvCurve *C = ADM_C; AdvN d0, d, k0, k, e, s, t; AdvPt P, R; uint8_t px[32], rx[32], h[32], tb[32]; AdvSha256 st;
    advn_from_be(&d0, sk, 32);
    if (advn_iszero(&d0) || advn_cmp(&d0, &C->q.m) >= 0) return 0;
    advec_gmul(C, &d0, &P);
    if (adm_even(&P)) d = d0; else adm_neg_sc(&d0, &d);
    adm_xbytes(&P, px);
    adm_th_init(&st, "BIP0340/aux"); adv_sha256_update(&st, aux, 32); adv_sha256_final(&st, h);
    adm_be32(&d, tb); for (int i = 0; i < 32; i++) tb[i] ^= h[i];
    adm_th_init(&st, "BIP0340/nonce"); adv_sha256_update(&st, tb, 32); adv_sha256_update(&st, px, 32); adv_sha256_update(&st, msg, mn); adv_sha256_final(&st, h);
    advn_bytes_mod(&k0, h, 32, &C->q.m);
    if (advn_iszero(&k0)) return 0;
    advec_gmul(C, &k0, &R);
    if (adm_even(&R)) k = k0; else adm_neg_sc(&k0, &k);
    adm_xbytes(&R, rx);
    adm_th_init(&st, "BIP0340/challenge"); adv_sha256_update(&st, rx, 32); adv_sha256_update(&st, px, 32); adv_sha256_update(&st, msg, mn); adv_sha256_final(&st, h);
    advn_bytes_mod(&e, h, 32, &C->q.m);
    advsc_mul(C, &e, &d, &t); advsc_add(C, &k, &t, &s);
    memcpy(sig, rx, 32); adm_be32(&s, sig + 32);
    return 1;
}
static int adm_bip340_verify(const uint8_t pk[32], const uint8_t *msg, size_t mn, const uint8_t sig[64]) {
    const AdvCurve *C = ADM_C; AdvPt P, R, t; AdvN r, s, e, rx; uint8_t h[32]; AdvSha256 st;
    if (!adm_lift_x(pk, &P)) return 0;
    advn_from_be(&r, sig, 32); advn_from_be(&s, sig + 32, 32);
    if (advn_cmp(&r, &C->p.m) >= 0 || advn_cmp(&s, &C->q.m) >= 0) return 0;
    adm_th_init(&st, "BIP0340/challenge"); adv_sha256_update(&st, sig, 32); adv_sha256_update(&st, pk, 32); adv_sha256_update(&st, msg, mn); adv_sha256_final(&st, h);
    advn_bytes_mod(&e, h, 32, &C->q.m);
    advec_gmul(C, &s, &R); advec_mul(C, &P, &e, &t); advec_sub(C, &R, &t, &R);
    if (advec_isinf(&R) || !adm_even(&R)) return 0;
    advec_get_affine(C, &R, &rx, NULL);
    return advn_eq(&rx, &r);
}

/* ---- MuSig2 (BIP-327) ---- */
#define ADM_MAX 8
typedef struct { AdvPt Q; AdvN gacc, tacc; } AdmKeyCtx;
/* coeficiente a_i da chave pk dentro da lista pks (n chaves de 33 bytes) */
static void adm_keyagg_coef(const uint8_t (*pks)[33], int n, const uint8_t pk[33], AdvN *a) {
    AdvSha256 st; uint8_t L[32], h[32]; int second = -1;
    adm_th_init(&st, "KeyAgg list"); for (int i = 0; i < n; i++) adv_sha256_update(&st, pks[i], 33); adv_sha256_final(&st, L);
    for (int j = 1; j < n; j++) if (memcmp(pks[j], pks[0], 33)) { second = j; break; }
    if (second >= 0 && !memcmp(pk, pks[second], 33)) { advn_u64(a, 1); return; }    /* segunda chave distinta: coeficiente 1 */
    adm_th_init(&st, "KeyAgg coefficient"); adv_sha256_update(&st, L, 32); adv_sha256_update(&st, pk, 33); adv_sha256_final(&st, h);
    advn_bytes_mod(a, h, 32, &ADM_C->q.m);
}
/* 0 se alguma chave e invalida (bad recebe o indice) */
static int adm_keyagg(const uint8_t (*pks)[33], int n, AdmKeyCtx *k, int *bad) {
    AdvPt P, t; AdvN a; advec_inf(&k->Q);
    for (int i = 0; i < n; i++) {
        if (!adm_cpoint(pks[i], 0, &P)) { if (bad) *bad = i; return 0; }
        adm_keyagg_coef(pks, n, pks[i], &a); advec_mul(ADM_C, &P, &a, &t); advec_add(ADM_C, &k->Q, &t, &k->Q);
    }
    if (advec_isinf(&k->Q)) return 0;
    advn_u64(&k->gacc, 1); advn_zero(&k->tacc);
    return 1;
}
static int adm_apply_tweak(AdmKeyCtx *k, const uint8_t tw[32], int xonly) {
    const AdvCurve *C = ADM_C; AdvN g, t, u; AdvPt a, b;
    advn_u64(&g, 1); if (xonly && !adm_even(&k->Q)) adm_neg_sc(&g, &g);
    advn_from_be(&t, tw, 32);
    if (advn_cmp(&t, &C->q.m) >= 0) return 0;
    advec_mul(C, &k->Q, &g, &a); advec_gmul(C, &t, &b); advec_add(C, &a, &b, &k->Q);
    if (advec_isinf(&k->Q)) return 0;
    advsc_mul(C, &g, &k->gacc, &k->gacc);
    advsc_mul(C, &g, &k->tacc, &u); advsc_add(C, &t, &u, &k->tacc);
    return 1;
}
/* soma dos nonces publicos (cada um com 66 bytes: R1 || R2); saida no formato estendido */
static int adm_nonce_agg(const uint8_t (*pn)[66], int n, uint8_t out[66], int *bad) {
    for (int j = 0; j < 2; j++) {
        AdvPt R, P; advec_inf(&R);
        for (int i = 0; i < n; i++) { if (!adm_cpoint(pn[i] + 33 * j, 0, &P)) { if (bad) *bad = i; return 0; } advec_add(ADM_C, &R, &P, &R); }
        advec_encode(ADM_C, &R, out + 33 * j);
    }
    return 1;
}
typedef struct { AdmKeyCtx k; AdvN b, e; AdvPt R; uint8_t (*pks)[33]; int n; } AdmSession;
static int adm_session(const uint8_t an[66], uint8_t (*pks)[33], int n, const uint8_t (*tw)[32], const int *xo, int nt,
                       const uint8_t *msg, size_t mn, AdmSession *s) {
    const AdvCurve *C = ADM_C; AdvSha256 st; uint8_t qx[32], rx[32], h[32]; AdvPt R1, R2, t;
    if (!adm_keyagg(pks, n, &s->k, NULL)) return 0;
    for (int i = 0; i < nt; i++) if (!adm_apply_tweak(&s->k, tw[i], xo[i])) return 0;
    adm_xbytes(&s->k.Q, qx);
    adm_th_init(&st, "MuSig/noncecoef"); adv_sha256_update(&st, an, 66); adv_sha256_update(&st, qx, 32); adv_sha256_update(&st, msg, mn); adv_sha256_final(&st, h);
    advn_bytes_mod(&s->b, h, 32, &C->q.m);
    if (!adm_cpoint(an, 1, &R1) || !adm_cpoint(an + 33, 1, &R2)) return 0;
    advec_mul(C, &R2, &s->b, &t); advec_add(C, &R1, &t, &s->R);
    if (advec_isinf(&s->R)) s->R = C->g;
    adm_xbytes(&s->R, rx);
    adm_th_init(&st, "BIP0340/challenge"); adv_sha256_update(&st, rx, 32); adv_sha256_update(&st, qx, 32); adv_sha256_update(&st, msg, mn); adv_sha256_final(&st, h);
    advn_bytes_mod(&s->e, h, 32, &C->q.m);
    s->pks = pks; s->n = n;
    return 1;
}
/* secnonce: k1 (32) || k2 (32) || chave publica (33) */
static int adm_sign(const uint8_t secn[97], const uint8_t sk[32], const AdmSession *s, uint8_t psig[32]) {
    const AdvCurve *C = ADM_C; AdvN k1, k2, d0, d, a, g, t, u, sc; AdvPt P; uint8_t pk[33]; int in = 0;
    advn_from_be(&k1, secn, 32); advn_from_be(&k2, secn + 32, 32);
    if (advn_iszero(&k1) || advn_iszero(&k2) || advn_cmp(&k1, &C->q.m) >= 0 || advn_cmp(&k2, &C->q.m) >= 0) return 0;
    if (!adm_even(&s->R)) { adm_neg_sc(&k1, &k1); adm_neg_sc(&k2, &k2); }
    advn_from_be(&d0, sk, 32);
    if (advn_iszero(&d0) || advn_cmp(&d0, &C->q.m) >= 0) return 0;
    advec_gmul(C, &d0, &P); advec_encode(C, &P, pk);
    if (memcmp(pk, secn + 64, 33)) return 0;
    for (int i = 0; i < s->n; i++) if (!memcmp(pk, s->pks[i], 33)) in = 1;
    if (!in) return 0;
    adm_keyagg_coef((const uint8_t (*)[33])s->pks, s->n, pk, &a);
    advn_u64(&g, 1); if (!adm_even(&s->k.Q)) adm_neg_sc(&g, &g);
    advsc_mul(C, &g, &s->k.gacc, &t); advsc_mul(C, &t, &d0, &d);
    advsc_mul(C, &s->b, &k2, &u); advsc_add(C, &k1, &u, &sc);
    advsc_mul(C, &s->e, &a, &t); advsc_mul(C, &t, &d, &t); advsc_add(C, &sc, &t, &sc);
    adm_be32(&sc, psig);
    return 1;
}
static int adm_partial_verify(const uint8_t psig[32], const uint8_t pn[66], const uint8_t pk[33], const AdmSession *s) {
    const AdvCurve *C = ADM_C; AdvN sv, a, g, t; AdvPt R1, R2, Rs, P, l, r;
    advn_from_be(&sv, psig, 32);
    if (advn_cmp(&sv, &C->q.m) >= 0) return 0;
    if (!adm_cpoint(pn, 0, &R1) || !adm_cpoint(pn + 33, 0, &R2) || !adm_cpoint(pk, 0, &P)) return 0;
    advec_mul(C, &R2, &s->b, &Rs); advec_add(C, &R1, &Rs, &Rs);
    if (!adm_even(&s->R)) advec_neg(C, &Rs, &Rs);
    advn_u64(&g, 1); if (!adm_even(&s->k.Q)) adm_neg_sc(&g, &g);
    advsc_mul(C, &g, &s->k.gacc, &g);
    adm_keyagg_coef((const uint8_t (*)[33])s->pks, s->n, pk, &a);
    advsc_mul(C, &s->e, &a, &t); advsc_mul(C, &t, &g, &t);
    advec_gmul(C, &sv, &l); advec_mul(C, &P, &t, &r); advec_add(C, &r, &Rs, &r);
    return advec_eq(C, &l, &r);
}
static int adm_partial_agg(const uint8_t (*ps)[32], int n, const AdmSession *s, uint8_t sig[64]) {
    const AdvCurve *C = ADM_C; AdvN sum, x, g, t;
    advn_zero(&sum);
    for (int i = 0; i < n; i++) { advn_from_be(&x, ps[i], 32); if (advn_cmp(&x, &C->q.m) >= 0) return 0; advsc_add(C, &sum, &x, &sum); }
    advn_u64(&g, 1); if (!adm_even(&s->k.Q)) adm_neg_sc(&g, &g);
    advsc_mul(C, &s->e, &g, &t); advsc_mul(C, &t, &s->k.tacc, &t); advsc_add(C, &sum, &t, &sum);
    adm_xbytes(&s->R, sig); adm_be32(&sum, sig + 32);
    return 1;
}

#include "adv_musig2_vectors.inc"
static int adm_hexn(const char *h, uint8_t *out, int max) { return adv_unhex(h, out, max); }

static void adv_musig2_test(void) {
    adm_init();
    adv_t_group = "musig2";
    uint8_t sk[32], aux[32], msg[256], sig[64], out[66];
    char nm[96];
    /* BIP-340: assinatura (onde ha chave privada) e verificacao, todas as linhas do CSV oficial */
    int nb = (int)(sizeof adm_bip340 / sizeof *adm_bip340), sign_ok = 1, ver_ok = 1;
    for (int i = 0; i < nb; i++) {
        const AdmBip340 *v = &adm_bip340[i]; uint8_t pkx[32], es[64];
        int mn = adm_hexn(v->msg, msg, 256); adm_hexn(v->pk, pkx, 32); adm_hexn(v->sig, es, 64);
        if (*v->sk) {
            adm_hexn(v->sk, sk, 32); adm_hexn(v->aux, aux, 32);
            if (!adm_bip340_sign(sk, msg, (size_t)mn, aux, sig) || memcmp(sig, es, 64)) { sign_ok = 0; printf("  BIP-340 sign row %d differs\n", i); }
        }
        if (adm_bip340_verify(pkx, msg, (size_t)mn, es) != v->ok) { ver_ok = 0; printf("  BIP-340 verify row %d differs\n", i); }
    }
    adv_check(sign_ok, "BIP-340 signatures equal the official vectors");
    snprintf(nm, sizeof nm, "BIP-340 verification gives the official result on all %d rows", nb);
    adv_check(ver_ok, nm);
    /* KeyAgg */
    {
        uint8_t pks[8][33]; int ok = 1;
        for (size_t c = 0; c < sizeof adm_ka_ok / sizeof *adm_ka_ok; c++) {
            AdmKeyCtx k; uint8_t qx[32];
            for (int i = 0; i < adm_ka_ok[c].n; i++) adm_hexn(adm_ka_pk[adm_ka_ok[c].idx[i]], pks[i], 33);
            if (!adm_keyagg((const uint8_t (*)[33])pks, adm_ka_ok[c].n, &k, NULL)) { ok = 0; continue; }
            adm_xbytes(&k.Q, qx);
            if (!adv_eqhex(qx, 32, adm_ka_ok[c].exp)) { ok = 0; printf("  KeyAgg case %d differs\n", (int)c); }
        }
        adv_check(ok, "MuSig2 KeyAgg equals the BIP-327 vectors (5 cases)");
        int bad = -1;
        adm_hexn(adm_ka_pk[0], pks[0], 33); adm_hexn(adm_ka_pk[3], pks[1], 33);
        AdmKeyCtx k; int r1 = adm_keyagg((const uint8_t (*)[33])pks, 2, &k, &bad);
        adm_hexn(adm_ka_pk[4], pks[1], 33);
        int r2 = adm_keyagg((const uint8_t (*)[33])pks, 2, &k, NULL);
        adv_check(!r1 && bad == 1 && !r2, "KeyAgg rejects a key off the curve and a key above the field size");
    }
    /* NonceAgg */
    {
        int ok = 1; uint8_t pn[2][66];
        for (size_t c = 0; c < sizeof adm_na_ok / sizeof *adm_na_ok; c++) {
            adm_hexn(adm_na_pn[adm_na_ok[c].i], pn[0], 66); adm_hexn(adm_na_pn[adm_na_ok[c].j], pn[1], 66);
            if (!adm_nonce_agg((const uint8_t (*)[66])pn, 2, out, NULL) || !adv_eqhex(out, 66, adm_na_ok[c].exp)) ok = 0;
        }
        adv_check(ok, "MuSig2 NonceAgg equals the BIP-327 vectors (including the point at infinity)");
        int bad = -1; adm_hexn(adm_na_pn[0], pn[0], 66); adm_hexn(adm_na_pn[4], pn[1], 66);
        adv_check(!adm_nonce_agg((const uint8_t (*)[66])pn, 2, out, &bad) && bad == 1, "NonceAgg rejects a nonce with a wrong tag");
    }
    /* Sign e PartialSigVerify */
    {
        int ok = 1, vok = 1, fok = 1; uint8_t pks[4][33], pns[4][66], an[66], secn[97], ps[32];
        adm_hexn(adm_sv_sk, sk, 32); adm_hexn(adm_sv_secn[0], secn, 97);
        for (size_t c = 0; c < sizeof adm_sv_ok / sizeof *adm_sv_ok; c++) {
            const AdmSv *v = &adm_sv_ok[c]; AdmSession s; uint8_t an2[66];
            for (int i = 0; i < v->n; i++) { adm_hexn(adm_sv_pk[v->keys[i]], pks[i], 33); adm_hexn(adm_sv_pn[v->nonces[i]], pns[i], 66); }
            adm_hexn(adm_sv_an[v->an], an, 66);
            int mn = adm_hexn(adm_sv_msg[v->msg], msg, 64);
            if (!adm_session(an, pks, v->n, NULL, NULL, 0, msg, (size_t)mn, &s) || !adm_sign(secn, sk, &s, ps) || !adv_eqhex(ps, 32, v->exp)) { ok = 0; printf("  sign case %d differs\n", (int)c); continue; }
            /* a verificacao refaz o nonce agregado a partir dos nonces publicos */
            if (!adm_nonce_agg((const uint8_t (*)[66])pns, v->n, an2, NULL) || !adm_session(an2, pks, v->n, NULL, NULL, 0, msg, (size_t)mn, &s) ||
                !adm_partial_verify(ps, pns[v->signer], pks[v->signer], &s)) vok = 0;
        }
        for (size_t c = 0; c < sizeof adm_sv_bad / sizeof *adm_sv_bad; c++) {
            const AdmSv *v = &adm_sv_bad[c]; AdmSession s;
            for (int i = 0; i < v->n; i++) { adm_hexn(adm_sv_pk[v->keys[i]], pks[i], 33); adm_hexn(adm_sv_pn[v->nonces[i]], pns[i], 66); }
            int mn = adm_hexn(adm_sv_msg[v->msg], msg, 64); adm_hexn(v->exp, ps, 32);
            if (adm_nonce_agg((const uint8_t (*)[66])pns, v->n, an, NULL) && adm_session(an, pks, v->n, NULL, NULL, 0, msg, (size_t)mn, &s) &&
                adm_partial_verify(ps, pns[v->signer], pks[v->signer], &s)) fok = 0;
        }
        adv_check(ok, "MuSig2 partial signatures equal the BIP-327 sign vectors");
        adv_check(vok, "MuSig2 partial signature verification accepts the valid vectors");
        adv_check(fok, "MuSig2 partial signature verification rejects the BIP-327 failure vectors");
    }
    /* ajustes (tweaks) */
    {
        int ok = 1; uint8_t pks[4][33], pns[4][66], an[66], secn[97], ps[32], tw[5][32];
        adm_hexn(adm_tw_sk, sk, 32); adm_hexn(adm_tw_secn, secn, 97); adm_hexn(adm_tw_an, an, 66);
        int mn = adm_hexn(adm_tw_msg, msg, 64);
        for (int i = 0; i < 5; i++) adm_hexn(adm_tw_tw[i], tw[i], 32);
        for (size_t c = 0; c < sizeof adm_tw_ok / sizeof *adm_tw_ok; c++) {
            const AdmTw *v = &adm_tw_ok[c]; AdmSession s; uint8_t twl[4][32];
            for (int i = 0; i < v->n; i++) { adm_hexn(adm_tw_pk[v->keys[i]], pks[i], 33); adm_hexn(adm_tw_pn[v->nonces[i]], pns[i], 66); }
            for (int i = 0; i < v->nt; i++) memcpy(twl[i], tw[v->tw[i]], 32);
            if (!adm_session(an, pks, v->n, (const uint8_t (*)[32])twl, v->xo, v->nt, msg, (size_t)mn, &s) || !adm_sign(secn, sk, &s, ps) ||
                !adv_eqhex(ps, 32, v->exp) || !adm_partial_verify(ps, pns[v->signer], pks[v->signer], &s)) { ok = 0; printf("  tweak case %d differs\n", (int)c); }
        }
        adv_check(ok, "MuSig2 with plain and x-only tweaks equals the BIP-327 tweak vectors (6 cases)");
        AdmKeyCtx k; adm_hexn(adm_tw_pk[0], pks[0], 33); adm_keyagg((const uint8_t (*)[33])pks, 1, &k, NULL);
        adv_check(!adm_apply_tweak(&k, tw[4], 1), "a tweak equal to the group order is rejected");
    }
    /* PartialSigAgg */
    {
        int ok = 1, bok = 1; uint8_t pks[4][33], an[66], tw[3][32], ps[12][32];
        int mn = adm_hexn(adm_sa_msg, msg, 64);
        for (int i = 0; i < 3; i++) adm_hexn(adm_sa_tw[i], tw[i], 32);
        for (int i = 0; i < 12; i++) adm_hexn(adm_sa_ps[i], ps[i], 32);
        for (size_t c = 0; c < sizeof adm_sa_ok / sizeof *adm_sa_ok; c++) {
            const AdmSa *v = &adm_sa_ok[c]; AdmSession s; uint8_t twl[4][32], psl[4][32], qx[32];
            for (int i = 0; i < v->n; i++) { adm_hexn(adm_sa_pk[v->keys[i]], pks[i], 33); memcpy(psl[i], ps[v->ps[i]], 32); }
            for (int i = 0; i < v->nt; i++) memcpy(twl[i], tw[v->tw[i]], 32);
            adm_hexn(v->an, an, 66);
            if (!adm_session(an, pks, v->n, (const uint8_t (*)[32])twl, v->xo, v->nt, msg, (size_t)mn, &s) ||
                !adm_partial_agg((const uint8_t (*)[32])psl, v->n, &s, sig) || !adv_eqhex(sig, 64, v->exp)) { ok = 0; printf("  sig agg case %d differs\n", (int)c); continue; }
            adm_xbytes(&s.k.Q, qx);
            if (!adm_bip340_verify(qx, msg, (size_t)mn, sig)) bok = 0;
        }
        adv_check(ok, "MuSig2 aggregate signatures equal the BIP-327 sig_agg vectors (6 cases)");
        adv_check(bok, "every aggregate signature verifies as a plain BIP-340 signature under the aggregate key");
    }
    /* volta completa com chaves e nonces do laboratorio: 3 signatarios, duas rodadas */
    {
        const AdvCurve *C = ADM_C; uint8_t sks[3][32], pks[3][33], secn[3][97], pn[3][66], an[66], ps[3][32], qx[32];
        for (int i = 0; i < 3; i++) {
            AdvN x, k1, k2; AdvPt P, R;
            advsc_rand(C, &x); advn_to_be(&x, sks[i], 32); advec_gmul(C, &x, &P); advec_encode(C, &P, pks[i]);
            advsc_rand(C, &k1); advsc_rand(C, &k2);                               /* rodada 1: cada um publica R1 = k1 G, R2 = k2 G */
            advn_to_be(&k1, secn[i], 32); advn_to_be(&k2, secn[i] + 32, 32); memcpy(secn[i] + 64, pks[i], 33);
            advec_gmul(C, &k1, &R); advec_encode(C, &R, pn[i]); advec_gmul(C, &k2, &R); advec_encode(C, &R, pn[i] + 33);
        }
        AdmSession s; int ok = adm_nonce_agg((const uint8_t (*)[66])pn, 3, an, NULL) && adm_session(an, pks, 3, NULL, NULL, 0, (const uint8_t *)"block 812", 9, &s);
        for (int i = 0; i < 3 && ok; i++) ok = adm_sign(secn[i], sks[i], &s, ps[i]) && adm_partial_verify(ps[i], pn[i], pks[i], &s);   /* rodada 2 */
        ok = ok && adm_partial_agg((const uint8_t (*)[32])ps, 3, &s, sig);
        adm_xbytes(&s.k.Q, qx);
        adv_check(ok && adm_bip340_verify(qx, (const uint8_t *)"block 812", 9, sig), "MuSig2 round trip: 3 signers, 2 rounds, one BIP-340 signature");
        adv_check(!adm_bip340_verify(qx, (const uint8_t *)"block 813", 9, sig), "the aggregate signature rejects another message");
    }
}
