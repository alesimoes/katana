/* ---------- compute/pq_mldsa.c: ML-DSA (FIPS 204), assinatura digital baseada em reticulados ----------
 * ML-DSA-44, 65 e 87: geracao de chaves, assinatura (hedged ou deterministica) e verificacao; interface externa com contexto,
 * variante com pre-hash (HashML-DSA) e as funcoes _internal (mensagem ja formatada, ou mu externo) para os vetores oficiais.
 * Coeficientes sempre em [0, q). AVISO: codigo nao auditado; sem garantia de tempo constante. */

#define MLDSA_Q 8380417
#define MLDSA_D 13
typedef struct { int k, l, eta, tau, beta, omega, lambda; int32_t gamma1, gamma2; } MldsaP;
static int mldsa_params(int level, MldsaP *p) {
    if (level == 44) *p = (MldsaP){4, 4, 2, 39, 78, 80, 128, 1 << 17, (MLDSA_Q - 1) / 88};
    else if (level == 65) *p = (MldsaP){6, 5, 4, 49, 196, 55, 192, 1 << 19, (MLDSA_Q - 1) / 32};
    else if (level == 87) *p = (MldsaP){8, 7, 2, 60, 120, 75, 256, 1 << 19, (MLDSA_Q - 1) / 32};
    else return 0;
    return 1;
}
static int mldsa_eta_bits(const MldsaP *p) { return p->eta == 2 ? 3 : 4; }
static int mldsa_g1_bits(const MldsaP *p) { return p->gamma1 == (1 << 17) ? 18 : 20; }
static int mldsa_w1_bits(const MldsaP *p) { return p->gamma2 == (MLDSA_Q - 1) / 88 ? 6 : 4; }
static size_t mldsa_pk_len(const MldsaP *p) { return (size_t)32 + 320 * p->k; }
static size_t mldsa_sk_len(const MldsaP *p) { return (size_t)128 + 32 * ((p->l + p->k) * mldsa_eta_bits(p) + MLDSA_D * p->k); }
static size_t mldsa_sig_len(const MldsaP *p) { return (size_t)p->lambda / 4 + (size_t)p->l * 32 * mldsa_g1_bits(p) + p->omega + p->k; }

typedef struct { int32_t c[256]; } MldsaPoly;
static int32_t g_mldsa_zeta[256];
static int g_mldsa_ready;
static void mldsa_init(void) {
    if (g_mldsa_ready) return;
    static int32_t pw[256]; pw[0] = 1;
    for (int i = 1; i < 256; i++) pw[i] = (int32_t)((int64_t)pw[i - 1] * 1753 % MLDSA_Q);
    for (int i = 0; i < 256; i++) { int r = 0; for (int b = 0; b < 8; b++) r |= ((i >> b) & 1) << (7 - b); g_mldsa_zeta[i] = pw[r]; }
    g_mldsa_ready = 1;
}
static int32_t mldsa_mod(int64_t x) { x %= MLDSA_Q; return (int32_t)(x < 0 ? x + MLDSA_Q : x); }
static void mldsa_ntt(MldsaPoly *w) {
    int m = 0;
    for (int len = 128; len >= 1; len >>= 1)
        for (int st = 0; st < 256; st += 2 * len) {
            const int64_t z = g_mldsa_zeta[++m];
            for (int j = st; j < st + len; j++) {
                const int32_t t = (int32_t)(z * w->c[j + len] % MLDSA_Q);
                w->c[j + len] = mldsa_mod((int64_t)w->c[j] - t); w->c[j] = mldsa_mod((int64_t)w->c[j] + t);
            }
        }
}
static void mldsa_intt(MldsaPoly *w) {
    int m = 256;
    for (int len = 1; len < 256; len <<= 1)
        for (int st = 0; st < 256; st += 2 * len) {
            const int64_t z = MLDSA_Q - g_mldsa_zeta[--m];
            for (int j = st; j < st + len; j++) {
                const int32_t t = w->c[j];
                w->c[j] = mldsa_mod((int64_t)t + w->c[j + len]);
                w->c[j + len] = (int32_t)(z * mldsa_mod((int64_t)t - w->c[j + len]) % MLDSA_Q);
            }
        }
    for (int i = 0; i < 256; i++) w->c[i] = (int32_t)((int64_t)w->c[i] * 8347681 % MLDSA_Q);
}
/* r += a * b, coeficiente a coeficiente (dominio NTT) */
static void mldsa_mul_acc(MldsaPoly *r, const MldsaPoly *a, const MldsaPoly *b) { for (int i = 0; i < 256; i++) r->c[i] = (int32_t)(((int64_t)a->c[i] * b->c[i] + r->c[i]) % MLDSA_Q); }
/* valor centrado em (-q/2, q/2] */
static int32_t mldsa_center(int32_t x) { return x > MLDSA_Q / 2 ? x - MLDSA_Q : x; }
static int32_t mldsa_absnorm(const MldsaPoly *a) { int32_t m = 0; for (int i = 0; i < 256; i++) { int32_t v = mldsa_center(a->c[i]); if (v < 0) v = -v; if (v > m) m = v; } return m; }

/* empacotamento de bits: cada coeficiente vira (b - w) em nb bits (BitPack), ou w direto quando b = 0 (SimpleBitPack) */
static void mldsa_pack(unsigned char *out, const MldsaPoly *w, int nb, int32_t b) {
    memset(out, 0, (size_t)32 * nb);
    size_t bit = 0;
    for (int i = 0; i < 256; i++) {
        const uint32_t v = b ? (uint32_t)(b - mldsa_center(w->c[i])) : (uint32_t)w->c[i];
        for (int j = 0; j < nb; j++, bit++) out[bit >> 3] |= (unsigned char)(((v >> j) & 1) << (bit & 7));
    }
}
static void mldsa_unpack(MldsaPoly *w, const unsigned char *in, int nb, int32_t b) {
    size_t bit = 0;
    for (int i = 0; i < 256; i++) {
        uint32_t v = 0;
        for (int j = 0; j < nb; j++, bit++) v |= (uint32_t)((in[bit >> 3] >> (bit & 7)) & 1) << j;
        w->c[i] = b ? mldsa_mod((int64_t)b - (int64_t)v) : (int32_t)v;
    }
}
/* RejNTTPoly (Alg. 30): uniforme mod q a partir de SHAKE128(rho || s || r) */
static void mldsa_rej_ntt(MldsaPoly *a, const unsigned char rho[32], unsigned char s, unsigned char r) {
    PqXof x; unsigned char c[3]; int n = 0;
    pq_shake128_init(&x); pq_xof_absorb(&x, rho, 32); pq_xof_absorb(&x, &s, 1); pq_xof_absorb(&x, &r, 1);
    while (n < 256) {
        pq_xof_squeeze(&x, c, 3);
        const int32_t z = (int32_t)(c[2] & 127) << 16 | (int32_t)c[1] << 8 | c[0];
        if (z < MLDSA_Q) a->c[n++] = z;
    }
}
/* RejBoundedPoly (Alg. 31): coeficientes em [-eta, eta] a partir de SHAKE256(rho' || indice de 2 bytes) */
static void mldsa_rej_bounded(MldsaPoly *a, const unsigned char rho2[64], int idx, int eta) {
    PqXof x; unsigned char ib[2] = {(unsigned char)idx, (unsigned char)(idx >> 8)}, z; int n = 0;
    pq_shake256_init(&x); pq_xof_absorb(&x, rho2, 64); pq_xof_absorb(&x, ib, 2);
    while (n < 256) {
        pq_xof_squeeze(&x, &z, 1);
        for (int h = 0; h < 2 && n < 256; h++) {
            const int b = h ? z >> 4 : z & 15;
            if (eta == 2 && b < 15) a->c[n++] = mldsa_mod(2 - b % 5);
            else if (eta == 4 && b < 9) a->c[n++] = mldsa_mod(4 - b);
        }
    }
}
/* SampleInBall (Alg. 29): polinomio com tau coeficientes +-1 */
static void mldsa_sample_in_ball(MldsaPoly *c, const unsigned char *seed, size_t sn, int tau) {
    PqXof x; unsigned char s[8], j;
    pq_shake256_init(&x); pq_xof_absorb(&x, seed, sn); pq_xof_squeeze(&x, s, 8);
    memset(c, 0, sizeof *c);
    for (int i = 256 - tau; i < 256; i++) {
        do pq_xof_squeeze(&x, &j, 1); while (j > i);
        const int hb = i + tau - 256;
        c->c[i] = c->c[j]; c->c[j] = (s[hb >> 3] >> (hb & 7)) & 1 ? MLDSA_Q - 1 : 1;
    }
}
/* Decompose (Alg. 36) */
static void mldsa_decompose(const MldsaP *p, int32_t r, int32_t *r1, int32_t *r0) {
    const int32_t g2 = 2 * p->gamma2;
    int32_t a = r % g2; if (a > p->gamma2) a -= g2;
    if (r - a == MLDSA_Q - 1) { *r1 = 0; *r0 = a - 1; } else { *r1 = (r - a) / g2; *r0 = a; }
}
static int32_t mldsa_highbits(const MldsaP *p, int32_t r) { int32_t r1, r0; mldsa_decompose(p, r, &r1, &r0); return r1; }
static int32_t mldsa_usehint(const MldsaP *p, int h, int32_t r) {
    const int32_t m = (MLDSA_Q - 1) / (2 * p->gamma2); int32_t r1, r0;
    mldsa_decompose(p, r, &r1, &r0);
    if (h && r0 > 0) return (r1 + 1) % m;
    if (h) return (r1 + m - 1) % m;
    return r1;
}
/* ExpandA (Alg. 32): a matriz k x l no dominio NTT; a deve ter k*l polinomios */
static void mldsa_expand_a(const MldsaP *p, const unsigned char rho[32], MldsaPoly *a) {
    for (int r = 0; r < p->k; r++) for (int s = 0; s < p->l; s++) mldsa_rej_ntt(&a[r * p->l + s], rho, (unsigned char)s, (unsigned char)r);
}

/* ML-DSA.KeyGen_internal(xi) (Alg. 6) */
static void mldsa_keygen_internal(const MldsaP *p, const unsigned char xi[32], unsigned char *pk, unsigned char *sk) {
    const int k = p->k, l = p->l, eb = mldsa_eta_bits(p);
    unsigned char in[34], h[128];
    MldsaPoly *a = malloc(sizeof(MldsaPoly) * (size_t)(k * l + 2 * l + 2 * k)), *s1 = a + k * l, *s1h = s1 + l, *s2 = s1h + l, *t = s2 + k;
    mldsa_init();
    memcpy(in, xi, 32); in[32] = (unsigned char)k; in[33] = (unsigned char)l;
    pq_shake256(h, 128, in, 34);
    const unsigned char *rho = h, *rho2 = h + 32, *K = h + 96;
    mldsa_expand_a(p, rho, a);
    for (int i = 0; i < l; i++) { mldsa_rej_bounded(&s1[i], rho2, i, p->eta); s1h[i] = s1[i]; mldsa_ntt(&s1h[i]); }
    for (int i = 0; i < k; i++) mldsa_rej_bounded(&s2[i], rho2, i + l, p->eta);
    memcpy(pk, rho, 32); memcpy(sk, rho, 32); memcpy(sk + 32, K, 32);
    unsigned char *sp = sk + 128;
    for (int i = 0; i < l; i++, sp += 32 * eb) mldsa_pack(sp, &s1[i], eb, p->eta);
    for (int i = 0; i < k; i++, sp += 32 * eb) mldsa_pack(sp, &s2[i], eb, p->eta);
    for (int i = 0; i < k; i++) {
        memset(&t[i], 0, sizeof t[i]);
        for (int j = 0; j < l; j++) mldsa_mul_acc(&t[i], &a[i * l + j], &s1h[j]);
        mldsa_intt(&t[i]);
        MldsaPoly t1, t0;
        for (int n = 0; n < 256; n++) {          /* Power2Round */
            const int32_t r = mldsa_mod((int64_t)t[i].c[n] + s2[i].c[n]);
            int32_t r0 = r % (1 << MLDSA_D); if (r0 > (1 << (MLDSA_D - 1))) r0 -= 1 << MLDSA_D;
            t1.c[n] = (r - r0) >> MLDSA_D; t0.c[n] = mldsa_mod(r0);
        }
        mldsa_pack(pk + 32 + 320 * i, &t1, 10, 0);
        mldsa_pack(sp + 32 * MLDSA_D * i, &t0, MLDSA_D, 1 << (MLDSA_D - 1));
    }
    pq_shake256(sk + 64, 64, pk, mldsa_pk_len(p));
    free(a);
}
/* w1Encode de k polinomios, absorvido direto no XOF */
static void mldsa_absorb_w1(const MldsaP *p, PqXof *x, const MldsaPoly *w1) {
    unsigned char b[192]; const int nb = mldsa_w1_bits(p);
    for (int i = 0; i < p->k; i++) { mldsa_pack(b, &w1[i], nb, 0); pq_xof_absorb(x, b, (size_t)32 * nb); }
}
/* ML-DSA.Sign_internal (Alg. 7). Se mu_ext != NULL ele e usado no lugar de H(tr || M') (interface externalMu).
 * rnd: 32 bytes (zeros na variante deterministica). Devolve 1. */
static int mldsa_sign_internal(const MldsaP *p, const unsigned char *sk, const unsigned char *m, size_t mn, const unsigned char *mu_ext, const unsigned char rnd[32], unsigned char *sig) {
    const int k = p->k, l = p->l, eb = mldsa_eta_bits(p), gb = mldsa_g1_bits(p), cl = p->lambda / 4;
    const unsigned char *rho = sk, *K = sk + 32, *tr = sk + 64, *sp = sk + 128;
    unsigned char mu[64], rho3[64], ct[64], buf[640];
    MldsaPoly *a = malloc(sizeof(MldsaPoly) * (size_t)(k * l + 4 * l + 6 * k + 2));
    MldsaPoly *s1 = a + k * l, *s2 = s1 + l, *t0 = s2 + k, *y = t0 + k, *yh = y + l, *z = yh + l, *w = z + l, *w1 = w + k, *hh = w1 + k, *r = hh + k, *c = r + k, *tmp = c + 1;
    PqXof x;
    mldsa_init();
    for (int i = 0; i < l; i++, sp += 32 * eb) { mldsa_unpack(&s1[i], sp, eb, p->eta); mldsa_ntt(&s1[i]); }
    for (int i = 0; i < k; i++, sp += 32 * eb) { mldsa_unpack(&s2[i], sp, eb, p->eta); mldsa_ntt(&s2[i]); }
    for (int i = 0; i < k; i++, sp += 32 * MLDSA_D) { mldsa_unpack(&t0[i], sp, MLDSA_D, 1 << (MLDSA_D - 1)); mldsa_ntt(&t0[i]); }
    mldsa_expand_a(p, rho, a);
    if (mu_ext) memcpy(mu, mu_ext, 64);
    else { pq_shake256_init(&x); pq_xof_absorb(&x, tr, 64); pq_xof_absorb(&x, m, mn); pq_xof_squeeze(&x, mu, 64); }
    pq_shake256_init(&x); pq_xof_absorb(&x, K, 32); pq_xof_absorb(&x, rnd, 32); pq_xof_absorb(&x, mu, 64); pq_xof_squeeze(&x, rho3, 64);
    for (int kappa = 0;; kappa += l) {
        for (int i = 0; i < l; i++) {            /* ExpandMask */
            unsigned char in[66]; memcpy(in, rho3, 64); in[64] = (unsigned char)(kappa + i); in[65] = (unsigned char)((kappa + i) >> 8);
            pq_shake256(buf, (size_t)32 * gb, in, 66);
            mldsa_unpack(&y[i], buf, gb, p->gamma1);
            yh[i] = y[i]; mldsa_ntt(&yh[i]);
        }
        for (int i = 0; i < k; i++) {
            memset(&w[i], 0, sizeof w[i]);
            for (int j = 0; j < l; j++) mldsa_mul_acc(&w[i], &a[i * l + j], &yh[j]);
            mldsa_intt(&w[i]);
            for (int n = 0; n < 256; n++) w1[i].c[n] = mldsa_highbits(p, w[i].c[n]);
        }
        pq_shake256_init(&x); pq_xof_absorb(&x, mu, 64); mldsa_absorb_w1(p, &x, w1); pq_xof_squeeze(&x, ct, (size_t)cl);
        mldsa_sample_in_ball(c, ct, (size_t)cl, p->tau); mldsa_ntt(c);
        int ok = 1;
        for (int i = 0; i < l && ok; i++) {
            memset(tmp, 0, sizeof *tmp); mldsa_mul_acc(tmp, c, &s1[i]); mldsa_intt(tmp);
            for (int n = 0; n < 256; n++) z[i].c[n] = mldsa_mod((int64_t)y[i].c[n] + tmp->c[n]);
            if (mldsa_absnorm(&z[i]) >= p->gamma1 - p->beta) ok = 0;
        }
        int nh = 0;
        for (int i = 0; i < k && ok; i++) {
            memset(tmp, 0, sizeof *tmp); mldsa_mul_acc(tmp, c, &s2[i]); mldsa_intt(tmp);
            for (int n = 0; n < 256; n++) {      /* r = w - c s2; r0 = LowBits(r) */
                int32_t r1, r0; r[i].c[n] = mldsa_mod((int64_t)w[i].c[n] - tmp->c[n]);
                mldsa_decompose(p, r[i].c[n], &r1, &r0);
                if (r0 < 0) r0 = -r0;
                if (r0 >= p->gamma2 - p->beta) ok = 0;
            }
            if (!ok) break;
            memset(tmp, 0, sizeof *tmp); mldsa_mul_acc(tmp, c, &t0[i]); mldsa_intt(tmp);
            if (mldsa_absnorm(tmp) >= p->gamma2) { ok = 0; break; }
            for (int n = 0; n < 256; n++) {      /* MakeHint(-ct0, w - cs2 + ct0) */
                const int32_t v = mldsa_mod((int64_t)r[i].c[n] + tmp->c[n]);
                hh[i].c[n] = mldsa_highbits(p, v) != mldsa_highbits(p, r[i].c[n]);
                nh += hh[i].c[n];
            }
        }
        if (!ok || nh > p->omega) continue;
        /* sigEncode: c~ || z || dica */
        memcpy(sig, ct, (size_t)cl);
        unsigned char *o = sig + cl;
        for (int i = 0; i < l; i++, o += 32 * gb) mldsa_pack(o, &z[i], gb, p->gamma1);
        memset(o, 0, (size_t)(p->omega + k));
        int idx = 0;
        for (int i = 0; i < k; i++) { for (int n = 0; n < 256; n++) if (hh[i].c[n]) o[idx++] = (unsigned char)n; o[p->omega + i] = (unsigned char)idx; }
        break;
    }
    free(a);
    return 1;
}
/* ML-DSA.Verify_internal (Alg. 8); mu_ext como na assinatura. 1 = assinatura valida */
static int mldsa_verify_internal(const MldsaP *p, const unsigned char *pk, const unsigned char *m, size_t mn, const unsigned char *mu_ext, const unsigned char *sig, size_t sn) {
    const int k = p->k, l = p->l, gb = mldsa_g1_bits(p), cl = p->lambda / 4;
    if (sn != mldsa_sig_len(p)) return 0;
    unsigned char mu[64], tr[64], ct2[64]; PqXof x; int ok = 1;
    MldsaPoly *a = malloc(sizeof(MldsaPoly) * (size_t)(k * l + l + 2 * k + 3));
    MldsaPoly *z = a + k * l, *h = z + l, *w1 = h + k, *c = w1 + k, *t1 = c + 1, *w = t1 + 1;
    mldsa_init();
    const unsigned char *zp = sig + cl, *hp = zp + (size_t)l * 32 * gb;
    for (int i = 0; i < l; i++) { mldsa_unpack(&z[i], zp + (size_t)i * 32 * gb, gb, p->gamma1); if (mldsa_absnorm(&z[i]) >= p->gamma1 - p->beta) ok = 0; mldsa_ntt(&z[i]); }
    /* HintBitUnpack (Alg. 21) */
    memset(h, 0, sizeof(MldsaPoly) * (size_t)k);
    int idx = 0;
    for (int i = 0; i < k && ok; i++) {
        const int lim = hp[p->omega + i];
        if (lim < idx || lim > p->omega) { ok = 0; break; }
        const int first = idx;
        for (; idx < lim; idx++) { if (idx > first && hp[idx - 1] >= hp[idx]) { ok = 0; break; } h[i].c[hp[idx]] = 1; }
    }
    for (int i = idx; i < p->omega && ok; i++) if (hp[i]) ok = 0;
    if (ok) {
        mldsa_expand_a(p, pk, a);
        if (mu_ext) memcpy(mu, mu_ext, 64);
        else {
            pq_shake256(tr, 64, pk, mldsa_pk_len(p));
            pq_shake256_init(&x); pq_xof_absorb(&x, tr, 64); pq_xof_absorb(&x, m, mn); pq_xof_squeeze(&x, mu, 64);
        }
        mldsa_sample_in_ball(c, sig, (size_t)cl, p->tau); mldsa_ntt(c);
        for (int i = 0; i < k; i++) {
            mldsa_unpack(t1, pk + 32 + 320 * i, 10, 0);
            for (int n = 0; n < 256; n++) t1->c[n] = t1->c[n] << MLDSA_D;
            mldsa_ntt(t1);
            memset(w, 0, sizeof *w);
            for (int j = 0; j < l; j++) mldsa_mul_acc(w, &a[i * l + j], &z[j]);
            for (int n = 0; n < 256; n++) w->c[n] = mldsa_mod((int64_t)w->c[n] - (int64_t)c->c[n] * t1->c[n] % MLDSA_Q);
            mldsa_intt(w);
            for (int n = 0; n < 256; n++) w1[i].c[n] = mldsa_usehint(p, h[i].c[n], w->c[n]);
        }
        pq_shake256_init(&x); pq_xof_absorb(&x, mu, 64); mldsa_absorb_w1(p, &x, w1); pq_xof_squeeze(&x, ct2, (size_t)cl);
        ok = pq_ct_diff(sig, ct2, (size_t)cl) == 0;
    }
    free(a);
    return ok;
}
/* mensagem formatada M' da interface externa: 0 || |ctx| || ctx || M (pura) ou 1 || |ctx| || ctx || OID || PH(M) (pre-hash).
 * ph = NULL ou "" para a pura. Devolve o buffer (free) e o tamanho; NULL se o contexto passa de 255 bytes ou o hash e desconhecido. */
static unsigned char *pq_format_msg(const unsigned char *m, size_t mn, const unsigned char *ctx, size_t cn, const char *ph, size_t *outn) {
    if (cn > 255) return NULL;
    unsigned char *b = malloc(mn + cn + 96); size_t o = 0;
    const int pre = ph && ph[0];
    b[o++] = (unsigned char)pre; b[o++] = (unsigned char)cn;
    if (cn) memcpy(b + o, ctx, cn);
    o += cn;
    if (pre) {
        static const unsigned char oid[10] = {0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02};
        unsigned char dg[64], last; const int dl = pq_hash_named(ph, m, mn, dg, &last);
        if (!dl) { free(b); return NULL; }
        memcpy(b + o, oid, 10); o += 10; b[o++] = last; memcpy(b + o, dg, (size_t)dl); o += (size_t)dl;
    } else { if (mn) memcpy(b + o, m, mn); o += mn; }
    *outn = o;
    return b;
}
/* interfaces externas (Alg. 1, 2, 3 e as variantes Hash). deterministic = 1 usa rnd de zeros. 0 = falha */
static int mldsa_keygen(const MldsaP *p, unsigned char *pk, unsigned char *sk) {
    unsigned char xi[32];
    if (!pq_random(xi, 32)) return 0;
    mldsa_keygen_internal(p, xi, pk, sk);
    return 1;
}
static int mldsa_sign(const MldsaP *p, const unsigned char *sk, const unsigned char *m, size_t mn, const unsigned char *ctx, size_t cn, const char *ph, int deterministic, unsigned char *sig) {
    unsigned char rnd[32] = {0}; size_t fn;
    if (!deterministic && !pq_random(rnd, 32)) return 0;
    unsigned char *f = pq_format_msg(m, mn, ctx, cn, ph, &fn);
    if (!f) return 0;
    mldsa_sign_internal(p, sk, f, fn, NULL, rnd, sig);
    free(f);
    return 1;
}
static int mldsa_verify(const MldsaP *p, const unsigned char *pk, const unsigned char *m, size_t mn, const unsigned char *ctx, size_t cn, const char *ph, const unsigned char *sig, size_t sn) {
    size_t fn; unsigned char *f = pq_format_msg(m, mn, ctx, cn, ph, &fn);
    if (!f) return 0;
    const int ok = mldsa_verify_internal(p, pk, f, fn, NULL, sig, sn);
    free(f);
    return ok;
}
