/* advcrypto/adv_zk.c: provas de conhecimento zero sobre a P-256, nao interativas por Fiat-Shamir.
 *   Schnorr (conheco x com Y = xG), Chaum-Pedersen (mesmo logaritmo em duas bases), compromisso de Pedersen e
 *   prova de abertura, prova de bit (OU de duas provas), prova de intervalo por bits, e o argumento de produto
 *   interno dos Bulletproofs (tamanho logaritmico).
 * AVISO: codigo de estudo, nao auditado. A prova de intervalo por bits e linear no numero de bits; o
 * argumento de produto interno aqui nao esconde os vetores (e a peca central dos Bulletproofs, nao a prova
 * de intervalo completa deles). */

/* ---- Schnorr: prova de conhecimento do logaritmo discreto ---- */
typedef struct { AdvPt R; AdvN s; } AdvSchnorrProof;
static void adv_zk_schnorr_c(const AdvCurve *C, const AdvPt *G, const AdvPt *Y, const AdvPt *R, const char *ctx, AdvN *c) {
    AdvTr t; advtr_init(&t, "katana-adv/schnorr-pok"); advtr_bytes(&t, ctx, strlen(ctx));
    advtr_pt(&t, C, G); advtr_pt(&t, C, Y); advtr_pt(&t, C, R); advtr_challenge(&t, C, c);
}
static void adv_zk_schnorr_prove(const AdvCurve *C, const AdvPt *G, const AdvN *x, const char *ctx, AdvSchnorrProof *pf) {
    AdvN k, c, t; AdvPt Y;
    advsc_rand(C, &k); advec_mul(C, G, &k, &pf->R); advec_mul(C, G, x, &Y);
    adv_zk_schnorr_c(C, G, &Y, &pf->R, ctx, &c);
    advsc_mul(C, &c, x, &t); advsc_add(C, &k, &t, &pf->s);
}
static int adv_zk_schnorr_verify(const AdvCurve *C, const AdvPt *G, const AdvPt *Y, const char *ctx, const AdvSchnorrProof *pf) {
    AdvN c; AdvPt l, r;
    adv_zk_schnorr_c(C, G, Y, &pf->R, ctx, &c);
    advec_mul(C, G, &pf->s, &l); advec_mul(C, Y, &c, &r); advec_add(C, &r, &pf->R, &r);
    return advec_eq(C, &l, &r);
}

/* ---- Chaum-Pedersen (DLEQ): Y = xG e Z = xH com o mesmo x ---- */
typedef struct { AdvN c, s; } AdvDleq;
static void adv_dleq_c(const AdvCurve *C, const AdvPt *G, const AdvPt *H, const AdvPt *Y, const AdvPt *Z, const AdvPt *A, const AdvPt *B, AdvN *c) {
    AdvTr t; advtr_init(&t, "katana-adv/dleq");
    advtr_pt(&t, C, G); advtr_pt(&t, C, H); advtr_pt(&t, C, Y); advtr_pt(&t, C, Z); advtr_pt(&t, C, A); advtr_pt(&t, C, B);
    advtr_challenge(&t, C, c);
}
static void adv_dleq_prove(const AdvCurve *C, const AdvPt *G, const AdvPt *H, const AdvN *x, AdvDleq *pf) {
    AdvN k, t; AdvPt Y, Z, A, B;
    advsc_rand(C, &k); advec_mul(C, G, &k, &A); advec_mul(C, H, &k, &B); advec_mul(C, G, x, &Y); advec_mul(C, H, x, &Z);
    adv_dleq_c(C, G, H, &Y, &Z, &A, &B, &pf->c);
    advsc_mul(C, &pf->c, x, &t); advsc_add(C, &k, &t, &pf->s);
}
static int adv_dleq_verify(const AdvCurve *C, const AdvPt *G, const AdvPt *H, const AdvPt *Y, const AdvPt *Z, const AdvDleq *pf) {
    AdvPt A, B, t; AdvN c;
    advec_mul(C, G, &pf->s, &A); advec_mul(C, Y, &pf->c, &t); advec_sub(C, &A, &t, &A);
    advec_mul(C, H, &pf->s, &B); advec_mul(C, Z, &pf->c, &t); advec_sub(C, &B, &t, &B);
    adv_dleq_c(C, G, H, Y, Z, &A, &B, &c);
    return advn_eq(&c, &pf->c);
}

/* ---- Pedersen: C = v*G + r*H, com H derivado por hash (ninguem conhece log_G H) ---- */
static AdvPt adv_ped_h; static int adv_ped_ready;
static const AdvPt *adv_pedersen_h(void) {
    if (!adv_ped_ready) { adv_p256_hash_to_curve((const uint8_t *)"H", 1, "katana-adv/pedersen-generator", &adv_ped_h); adv_ped_ready = 1; }
    return &adv_ped_h;
}
static void adv_pedersen_commit(const AdvN *v, const AdvN *r, AdvPt *out) {
    AdvPt a, b; advec_gmul(&adv_p256, v, &a); advec_mul(&adv_p256, adv_pedersen_h(), r, &b); advec_add(&adv_p256, &a, &b, out);
}
/* prova de abertura (Okamoto): conheco (v, r) do compromisso, sem revelar */
typedef struct { AdvPt T; AdvN s1, s2; } AdvOpenProof;
static void adv_ped_open_c(const AdvPt *Cm, const AdvPt *T, AdvN *c) {
    AdvTr t; advtr_init(&t, "katana-adv/pedersen-open"); advtr_pt(&t, &adv_p256, Cm); advtr_pt(&t, &adv_p256, T); advtr_challenge(&t, &adv_p256, c);
}
static void adv_ped_open_prove(const AdvN *v, const AdvN *r, AdvOpenProof *pf) {
    const AdvCurve *C = &adv_p256; AdvN a, b, c, t; AdvPt Cm;
    advsc_rand(C, &a); advsc_rand(C, &b);
    adv_pedersen_commit(&a, &b, &pf->T); adv_pedersen_commit(v, r, &Cm);
    adv_ped_open_c(&Cm, &pf->T, &c);
    advsc_mul(C, &c, v, &t); advsc_add(C, &a, &t, &pf->s1);
    advsc_mul(C, &c, r, &t); advsc_add(C, &b, &t, &pf->s2);
}
static int adv_ped_open_verify(const AdvPt *Cm, const AdvOpenProof *pf) {
    const AdvCurve *C = &adv_p256; AdvN c; AdvPt l, r;
    adv_ped_open_c(Cm, &pf->T, &c);
    adv_pedersen_commit(&pf->s1, &pf->s2, &l);
    advec_mul(C, Cm, &c, &r); advec_add(C, &r, &pf->T, &r);
    return advec_eq(C, &l, &r);
}

/* ---- prova de bit: o compromisso guarda 0 ou 1 (OU de duas provas de Schnorr na base H) ---- */
typedef struct { AdvPt T0, T1; AdvN c0, c1, s0, s1; } AdvBitProof;
static void adv_bit_c(const AdvPt *Cm, const AdvPt *T0, const AdvPt *T1, AdvN *c) {
    AdvTr t; advtr_init(&t, "katana-adv/bit-proof");
    advtr_pt(&t, &adv_p256, Cm); advtr_pt(&t, &adv_p256, T0); advtr_pt(&t, &adv_p256, T1); advtr_challenge(&t, &adv_p256, c);
}
static void adv_bit_prove(int bit, const AdvN *r, const AdvPt *Cm, AdvBitProof *pf) {
    const AdvCurve *C = &adv_p256; const AdvPt *H = adv_pedersen_h();
    AdvN k, cf, sf, c, cr, sr, t; AdvPt D[2], Tf, Tr, u;
    D[0] = *Cm; advec_sub(C, Cm, &C->g, &D[1]);              /* D[b] = Cm - b*G: no ramo verdadeiro e r*H */
    /* ramo falso (1-bit): simulado de tras para frente */
    advsc_rand(C, &cf); advsc_rand(C, &sf);
    advec_mul(C, H, &sf, &Tf); advec_mul(C, &D[1 - bit], &cf, &u); advec_sub(C, &Tf, &u, &Tf);
    advsc_rand(C, &k); advec_mul(C, H, &k, &Tr);
    if (bit) { pf->T0 = Tf; pf->T1 = Tr; } else { pf->T0 = Tr; pf->T1 = Tf; }
    adv_bit_c(Cm, &pf->T0, &pf->T1, &c);
    advsc_sub(C, &c, &cf, &cr); advsc_mul(C, &cr, r, &t); advsc_add(C, &k, &t, &sr);
    if (bit) { pf->c0 = cf; pf->s0 = sf; pf->c1 = cr; pf->s1 = sr; } else { pf->c0 = cr; pf->s0 = sr; pf->c1 = cf; pf->s1 = sf; }
}
static int adv_bit_verify(const AdvPt *Cm, const AdvBitProof *pf) {
    const AdvCurve *C = &adv_p256; const AdvPt *H = adv_pedersen_h();
    AdvN c, sum; AdvPt D1, l, r;
    adv_bit_c(Cm, &pf->T0, &pf->T1, &c);
    advsc_add(C, &pf->c0, &pf->c1, &sum);
    if (!advn_eq(&sum, &c)) return 0;
    advec_mul(C, H, &pf->s0, &l); advec_mul(C, Cm, &pf->c0, &r); advec_add(C, &r, &pf->T0, &r);
    if (!advec_eq(C, &l, &r)) return 0;
    advec_sub(C, Cm, &C->g, &D1);
    advec_mul(C, H, &pf->s1, &l); advec_mul(C, &D1, &pf->c1, &r); advec_add(C, &r, &pf->T1, &r);
    return advec_eq(C, &l, &r);
}

/* ---- prova de intervalo por bits: v em [0, 2^nbits) ---- */
#define ADV_RANGE_MAX 32
typedef struct { int nbits; AdvPt bitc[ADV_RANGE_MAX]; AdvBitProof bp[ADV_RANGE_MAX]; } AdvRangeProof;
/* devolve o compromisso de v e o fator r (soma de 2^i * r_i) */
static void adv_range_prove(uint64_t v, int nbits, AdvPt *Cm, AdvN *r, AdvRangeProof *pf) {
    const AdvCurve *C = &adv_p256; AdvN ri, w, t, bv;
    pf->nbits = nbits; advn_zero(r); advn_u64(&w, 1);
    for (int i = 0; i < nbits; i++) {
        int bit = (int)(v >> i & 1);
        advsc_rand(C, &ri); advn_u64(&bv, (uint64_t)bit);
        adv_pedersen_commit(&bv, &ri, &pf->bitc[i]);
        adv_bit_prove(bit, &ri, &pf->bitc[i], &pf->bp[i]);
        advsc_mul(C, &ri, &w, &t); advsc_add(C, r, &t, r); advsc_add(C, &w, &w, &w);
    }
    advn_u64(&bv, v); adv_pedersen_commit(&bv, r, Cm);
}
static int adv_range_verify(const AdvPt *Cm, const AdvRangeProof *pf) {
    const AdvCurve *C = &adv_p256; AdvPt sum, t; AdvN w;
    if (pf->nbits < 1 || pf->nbits > ADV_RANGE_MAX) return 0;
    advec_inf(&sum); advn_u64(&w, 1);
    for (int i = 0; i < pf->nbits; i++) {
        if (!adv_bit_verify(&pf->bitc[i], &pf->bp[i])) return 0;
        advec_mul(C, &pf->bitc[i], &w, &t); advec_add(C, &sum, &t, &sum); advsc_add(C, &w, &w, &w);
    }
    return advec_eq(C, &sum, Cm);
}

/* ---- argumento de produto interno (Bulletproofs, Bunz et al. 2018, protocolo 2) ----
 * Enunciado: P = <a,G> + <b,H> + <a,b>*U para vetores a, b de tamanho n = 2^k que o provador conhece.
 * A prova tem 2*log2(n) pontos e 2 escalares. */
#define ADV_IPA_N 8
#define ADV_IPA_LOG 3
typedef struct { AdvPt L[ADV_IPA_LOG], R[ADV_IPA_LOG]; AdvN a, b; } AdvIpaProof;
typedef struct { AdvPt G[ADV_IPA_N], H[ADV_IPA_N], U; } AdvIpaGens;
static void adv_ipa_gens(AdvIpaGens *g) {
    char lab[16];
    for (int i = 0; i < ADV_IPA_N; i++) {
        snprintf(lab, sizeof lab, "G%d", i); adv_p256_hash_to_curve((const uint8_t *)lab, strlen(lab), "katana-adv/ipa-generators", &g->G[i]);
        snprintf(lab, sizeof lab, "H%d", i); adv_p256_hash_to_curve((const uint8_t *)lab, strlen(lab), "katana-adv/ipa-generators", &g->H[i]);
    }
    adv_p256_hash_to_curve((const uint8_t *)"U", 1, "katana-adv/ipa-generators", &g->U);
}
static void adv_ipa_inner(const AdvN *a, const AdvN *b, int n, AdvN *r) {
    AdvN t; advn_zero(r);
    for (int i = 0; i < n; i++) { advsc_mul(&adv_p256, &a[i], &b[i], &t); advsc_add(&adv_p256, r, &t, r); }
}
/* soma de s_i * P_i */
static void adv_msm(const AdvCurve *C, const AdvN *s, const AdvPt *P, int n, AdvPt *out) {
    AdvPt acc, t; advec_inf(&acc);
    for (int i = 0; i < n; i++) { advec_mul(C, &P[i], &s[i], &t); advec_add(C, &acc, &t, &acc); }
    *out = acc;
}
static void adv_ipa_statement(const AdvIpaGens *g, const AdvN *a, const AdvN *b, AdvPt *P) {
    AdvPt t; AdvN c;
    adv_msm(&adv_p256, a, g->G, ADV_IPA_N, P); adv_msm(&adv_p256, b, g->H, ADV_IPA_N, &t); advec_add(&adv_p256, P, &t, P);
    adv_ipa_inner(a, b, ADV_IPA_N, &c); advec_mul(&adv_p256, &g->U, &c, &t); advec_add(&adv_p256, P, &t, P);
}
/* dobra os geradores com o desafio x: G' = x^-1 G_lo + x G_hi, H' = x H_lo + x^-1 H_hi */
static void adv_ipa_fold_gens(AdvPt *G, AdvPt *H, int h, const AdvN *x, const AdvN *xi) {
    const AdvCurve *C = &adv_p256; AdvPt t, u;
    for (int i = 0; i < h; i++) {
        advec_mul(C, &G[i], xi, &t); advec_mul(C, &G[h + i], x, &u); advec_add(C, &t, &u, &G[i]);
        advec_mul(C, &H[i], x, &t); advec_mul(C, &H[h + i], xi, &u); advec_add(C, &t, &u, &H[i]);
    }
}
static void adv_ipa_prove(const AdvIpaGens *gens, const AdvPt *P, const AdvN *a_in, const AdvN *b_in, AdvIpaProof *pf) {
    const AdvCurve *C = &adv_p256; AdvPt G[ADV_IPA_N], H[ADV_IPA_N], t; AdvN a[ADV_IPA_N], b[ADV_IPA_N], cl, cr, x, xi, u, v;
    AdvTr tr; advtr_init(&tr, "katana-adv/ipa"); advtr_pt(&tr, C, P);
    memcpy(G, gens->G, sizeof G); memcpy(H, gens->H, sizeof H); memcpy(a, a_in, sizeof a); memcpy(b, b_in, sizeof b);
    for (int n = ADV_IPA_N, rd = 0; n > 1; n /= 2, rd++) {
        int h = n / 2;
        adv_ipa_inner(a, b + h, h, &cl); adv_ipa_inner(a + h, b, h, &cr);
        adv_msm(C, a, G + h, h, &pf->L[rd]); adv_msm(C, b + h, H, h, &t); advec_add(C, &pf->L[rd], &t, &pf->L[rd]);
        advec_mul(C, &gens->U, &cl, &t); advec_add(C, &pf->L[rd], &t, &pf->L[rd]);
        adv_msm(C, a + h, G, h, &pf->R[rd]); adv_msm(C, b, H + h, h, &t); advec_add(C, &pf->R[rd], &t, &pf->R[rd]);
        advec_mul(C, &gens->U, &cr, &t); advec_add(C, &pf->R[rd], &t, &pf->R[rd]);
        advtr_pt(&tr, C, &pf->L[rd]); advtr_pt(&tr, C, &pf->R[rd]); advtr_challenge(&tr, C, &x);
        advsc_inv(C, &x, &xi);
        for (int i = 0; i < h; i++) {
            advsc_mul(C, &a[i], &x, &u); advsc_mul(C, &a[h + i], &xi, &v); advsc_add(C, &u, &v, &a[i]);
            advsc_mul(C, &b[i], &xi, &u); advsc_mul(C, &b[h + i], &x, &v); advsc_add(C, &u, &v, &b[i]);
        }
        adv_ipa_fold_gens(G, H, h, &x, &xi);
    }
    pf->a = a[0]; pf->b = b[0];
}
static int adv_ipa_verify(const AdvIpaGens *gens, const AdvPt *P, const AdvIpaProof *pf) {
    const AdvCurve *C = &adv_p256; AdvPt G[ADV_IPA_N], H[ADV_IPA_N], acc = *P, t, rhs; AdvN x, xi, x2, xi2, ab;
    AdvTr tr; advtr_init(&tr, "katana-adv/ipa"); advtr_pt(&tr, C, P);
    memcpy(G, gens->G, sizeof G); memcpy(H, gens->H, sizeof H);
    for (int n = ADV_IPA_N, rd = 0; n > 1; n /= 2, rd++) {
        advtr_pt(&tr, C, &pf->L[rd]); advtr_pt(&tr, C, &pf->R[rd]); advtr_challenge(&tr, C, &x);
        advsc_inv(C, &x, &xi); advsc_mul(C, &x, &x, &x2); advsc_mul(C, &xi, &xi, &xi2);
        advec_mul(C, &pf->L[rd], &x2, &t); advec_add(C, &acc, &t, &acc);        /* P' = x^2 L + P + x^-2 R */
        advec_mul(C, &pf->R[rd], &xi2, &t); advec_add(C, &acc, &t, &acc);
        adv_ipa_fold_gens(G, H, n / 2, &x, &xi);
    }
    advec_mul(C, &G[0], &pf->a, &rhs); advec_mul(C, &H[0], &pf->b, &t); advec_add(C, &rhs, &t, &rhs);
    advsc_mul(C, &pf->a, &pf->b, &ab); advec_mul(C, &gens->U, &ab, &t); advec_add(C, &rhs, &t, &rhs);
    return advec_eq(C, &acc, &rhs);
}

static void adv_zk_test(void) {
    adv_curves_init();
    adv_t_group = "zero-knowledge";
    const AdvCurve *C = &adv_p256; AdvN x, v, r, one; AdvPt Y, H, Z, Cm, Cm2, Cs;
    advn_u64(&one, 1);
    advsc_rand(C, &x); advec_gmul(C, &x, &Y);
    AdvSchnorrProof sp; adv_zk_schnorr_prove(C, &C->g, &x, "session-1", &sp);
    adv_check(adv_zk_schnorr_verify(C, &C->g, &Y, "session-1", &sp), "Schnorr proof of knowledge verifies");
    adv_check(!adv_zk_schnorr_verify(C, &C->g, &Y, "session-2", &sp), "Schnorr proof is bound to its context");
    advec_add(C, &Y, &C->g, &Z);
    adv_check(!adv_zk_schnorr_verify(C, &C->g, &Z, "session-1", &sp), "Schnorr proof fails for another key");
    /* DLEQ */
    AdvDleq dq; advsc_rand(C, &r); advec_gmul(C, &r, &H); advec_mul(C, &H, &x, &Z);
    adv_dleq_prove(C, &C->g, &H, &x, &dq);
    adv_check(adv_dleq_verify(C, &C->g, &H, &Y, &Z, &dq), "Chaum-Pedersen: equal discrete logs verify");
    advec_add(C, &Z, &H, &Cs);
    adv_check(!adv_dleq_verify(C, &C->g, &H, &Y, &Cs, &dq), "Chaum-Pedersen: unequal logs are rejected");
    /* Pedersen */
    AdvN v2, r2, vs, rs; AdvOpenProof op;
    advn_u64(&v, 41); advsc_rand(C, &r); advn_u64(&v2, 1); advsc_rand(C, &r2);
    adv_pedersen_commit(&v, &r, &Cm); adv_pedersen_commit(&v2, &r2, &Cm2);
    advec_add(C, &Cm, &Cm2, &Cs); advsc_add(C, &v, &v2, &vs); advsc_add(C, &r, &r2, &rs);
    adv_pedersen_commit(&vs, &rs, &Z);
    adv_check(advec_eq(C, &Cs, &Z), "Pedersen commitments add homomorphically");
    adv_pedersen_commit(&v2, &r, &Z);
    adv_check(!advec_eq(C, &Cm, &Z), "Pedersen: a different value gives a different commitment");
    adv_ped_open_prove(&v, &r, &op);
    adv_check(adv_ped_open_verify(&Cm, &op) && !adv_ped_open_verify(&Cm2, &op), "Pedersen opening proof");
    /* bit e intervalo */
    AdvBitProof bp;
    advn_u64(&v, 1); adv_pedersen_commit(&v, &r, &Cm); adv_bit_prove(1, &r, &Cm, &bp);
    adv_check(adv_bit_verify(&Cm, &bp), "bit proof for 1");
    advn_u64(&v, 0); adv_pedersen_commit(&v, &r, &Cm); adv_bit_prove(0, &r, &Cm, &bp);
    adv_check(adv_bit_verify(&Cm, &bp), "bit proof for 0");
    advn_u64(&v, 2); adv_pedersen_commit(&v, &r, &Cm); adv_bit_prove(1, &r, &Cm, &bp);
    adv_check(!adv_bit_verify(&Cm, &bp), "bit proof fails when the commitment holds 2");
    static AdvRangeProof rp;
    adv_range_prove(201, 8, &Cm, &r, &rp);
    adv_check(adv_range_verify(&Cm, &rp), "range proof: 201 is in [0, 256)");
    advn_u64(&v, 300); adv_pedersen_commit(&v, &r, &Cm2);
    adv_check(!adv_range_verify(&Cm2, &rp), "range proof does not transfer to a commitment of 300");
    /* produto interno */
    static AdvIpaGens gens; AdvN a[ADV_IPA_N], b[ADV_IPA_N]; AdvPt P; AdvIpaProof ip;
    adv_ipa_gens(&gens);
    for (int i = 0; i < ADV_IPA_N; i++) { advsc_rand(C, &a[i]); advsc_rand(C, &b[i]); }
    adv_ipa_statement(&gens, a, b, &P);
    adv_ipa_prove(&gens, &P, a, b, &ip);
    adv_check(adv_ipa_verify(&gens, &P, &ip), "inner-product argument verifies (n = 8, 6 points + 2 scalars)");
    advsc_add(C, &ip.a, &one, &ip.a);
    adv_check(!adv_ipa_verify(&gens, &P, &ip), "inner-product argument rejects a tampered proof");
}
