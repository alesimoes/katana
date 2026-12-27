/* compute/adv_pairing.c: emparelhamento sobre a BLS12-381 e o que se constroi com ele.
 *   Torre Fp2/Fp6/Fp12, grupo G2 na curva torcida, emparelhamento ate (laco de Miller em coordenadas afins +
 *   exponenciacao final), assinaturas BLS (simples, agregadas, com prova de posse, em limiar) e compromisso
 *   polinomial KZG.
 * AVISO: codigo de estudo, nao auditado, lento de proposito (formulas de livro, sem as otimizacoes usuais) e nao
 * de tempo constante. O hash para a curva e por tentativa e incremento, NAO o da RFC 9380: as assinaturas BLS
 * daqui nao sao interoperaveis com as suites padronizadas. O KZG usa uma cerimonia de um participante so (quem
 * gera conhece tau e pode forjar aberturas). */

typedef struct { AdvN a, b; } AdvF2;              /* a + b*u, u^2 = -1 */
typedef struct { AdvF2 c0, c1, c2; } AdvF6;       /* c0 + c1*v + c2*v^2, v^3 = xi = 1 + u */
typedef struct { AdvF6 a, b; } AdvF12;            /* a + b*w, w^2 = v */
typedef struct { AdvF2 x, y; int inf; } AdvG2;    /* afim, na torcida y^2 = x^3 + 4(1+u) */

#define ADV_BF (&adv_bls1.p)
static AdvG2 adv_g2_gen;
static AdvF2 adv_g2_b, adv_frob_g[6];             /* 4(1+u); gama^i com gama = xi^((p-1)/6) */
static AdvN adv_bls_z, adv_bls_h1, adv_bls_hard;  /* |z|, cofator de G1, (p^4 - p^2 + 1)/r */
static int adv_pairing_ready, adv_bls_hard_exact;

/* ---- Fp2 ---- */
static void advf2_add(const AdvF2 *x, const AdvF2 *y, AdvF2 *r) { advmod_add(ADV_BF, &x->a, &y->a, &r->a); advmod_add(ADV_BF, &x->b, &y->b, &r->b); }
static void advf2_sub(const AdvF2 *x, const AdvF2 *y, AdvF2 *r) { advmod_sub(ADV_BF, &x->a, &y->a, &r->a); advmod_sub(ADV_BF, &x->b, &y->b, &r->b); }
static void advf2_neg(const AdvF2 *x, AdvF2 *r) { advmod_neg(ADV_BF, &x->a, &r->a); advmod_neg(ADV_BF, &x->b, &r->b); }
static void advf2_conj(const AdvF2 *x, AdvF2 *r) { r->a = x->a; advmod_neg(ADV_BF, &x->b, &r->b); }
static int advf2_iszero(const AdvF2 *x) { return advn_iszero(&x->a) && advn_iszero(&x->b); }
static int advf2_eq(const AdvF2 *x, const AdvF2 *y) { return advn_eq(&x->a, &y->a) && advn_eq(&x->b, &y->b); }
static void advf2_mul(const AdvF2 *x, const AdvF2 *y, AdvF2 *r) {       /* Karatsuba: 3 produtos em Fp */
    AdvN t0, t1, s0, s1, m;
    adv_mm(ADV_BF, &x->a, &y->a, &t0); adv_mm(ADV_BF, &x->b, &y->b, &t1);
    advmod_add(ADV_BF, &x->a, &x->b, &s0); advmod_add(ADV_BF, &y->a, &y->b, &s1); adv_mm(ADV_BF, &s0, &s1, &m);
    advmod_sub(ADV_BF, &t0, &t1, &r->a);
    advmod_sub(ADV_BF, &m, &t0, &m); advmod_sub(ADV_BF, &m, &t1, &r->b);
}
static void advf2_mulxi(const AdvF2 *x, AdvF2 *r) {                     /* (a + bu)(1 + u) = (a - b) + (a + b)u */
    AdvN t; advmod_sub(ADV_BF, &x->a, &x->b, &t); advmod_add(ADV_BF, &x->a, &x->b, &r->b); r->a = t;
}
static void advf2_inv(const AdvF2 *x, AdvF2 *r) {                       /* (a - bu) / (a^2 + b^2) */
    AdvN n, t;
    adv_mm(ADV_BF, &x->a, &x->a, &n); adv_mm(ADV_BF, &x->b, &x->b, &t); advmod_add(ADV_BF, &n, &t, &n);
    advmod_minv(ADV_BF, &n, &n);
    adv_mm(ADV_BF, &x->a, &n, &r->a); adv_mm(ADV_BF, &x->b, &n, &t); advmod_neg(ADV_BF, &t, &r->b);
}
static void advf2_pow(const AdvF2 *x, const AdvN *e, AdvF2 *r) {
    AdvF2 acc; memset(&acc, 0, sizeof acc); acc.a = ADV_BF->one;
    for (int i = advn_bits(e) - 1; i >= 0; i--) { advf2_mul(&acc, &acc, &acc); if (advn_bit(e, i)) advf2_mul(&acc, x, &acc); }
    *r = acc;
}

/* ---- Fp6 ---- */
static void advf6_add(const AdvF6 *x, const AdvF6 *y, AdvF6 *r) { advf2_add(&x->c0, &y->c0, &r->c0); advf2_add(&x->c1, &y->c1, &r->c1); advf2_add(&x->c2, &y->c2, &r->c2); }
static void advf6_sub(const AdvF6 *x, const AdvF6 *y, AdvF6 *r) { advf2_sub(&x->c0, &y->c0, &r->c0); advf2_sub(&x->c1, &y->c1, &r->c1); advf2_sub(&x->c2, &y->c2, &r->c2); }
static void advf6_neg(const AdvF6 *x, AdvF6 *r) { advf2_neg(&x->c0, &r->c0); advf2_neg(&x->c1, &r->c1); advf2_neg(&x->c2, &r->c2); }
static void advf6_mul(const AdvF6 *x, const AdvF6 *y, AdvF6 *r) {
    AdvF2 t, u; AdvF6 o;
    advf2_mul(&x->c1, &y->c2, &t); advf2_mul(&x->c2, &y->c1, &u); advf2_add(&t, &u, &t); advf2_mulxi(&t, &t);
    advf2_mul(&x->c0, &y->c0, &u); advf2_add(&t, &u, &o.c0);
    advf2_mul(&x->c2, &y->c2, &t); advf2_mulxi(&t, &t);
    advf2_mul(&x->c0, &y->c1, &u); advf2_add(&t, &u, &t); advf2_mul(&x->c1, &y->c0, &u); advf2_add(&t, &u, &o.c1);
    advf2_mul(&x->c0, &y->c2, &t); advf2_mul(&x->c1, &y->c1, &u); advf2_add(&t, &u, &t); advf2_mul(&x->c2, &y->c0, &u); advf2_add(&t, &u, &o.c2);
    *r = o;
}
static void advf6_mulv(const AdvF6 *x, AdvF6 *r) { AdvF6 o; advf2_mulxi(&x->c2, &o.c0); o.c1 = x->c0; o.c2 = x->c1; *r = o; }
static void advf6_inv(const AdvF6 *x, AdvF6 *r) {
    AdvF2 t0, t1, t2, d, u;
    advf2_mul(&x->c0, &x->c0, &t0); advf2_mul(&x->c1, &x->c2, &u); advf2_mulxi(&u, &u); advf2_sub(&t0, &u, &t0);
    advf2_mul(&x->c2, &x->c2, &t1); advf2_mulxi(&t1, &t1); advf2_mul(&x->c0, &x->c1, &u); advf2_sub(&t1, &u, &t1);
    advf2_mul(&x->c1, &x->c1, &t2); advf2_mul(&x->c0, &x->c2, &u); advf2_sub(&t2, &u, &t2);
    advf2_mul(&x->c2, &t1, &d); advf2_mul(&x->c1, &t2, &u); advf2_add(&d, &u, &d); advf2_mulxi(&d, &d);
    advf2_mul(&x->c0, &t0, &u); advf2_add(&d, &u, &d); advf2_inv(&d, &d);
    advf2_mul(&t0, &d, &r->c0); advf2_mul(&t1, &d, &r->c1); advf2_mul(&t2, &d, &r->c2);
}

/* ---- Fp12 ---- */
static void advf12_one(AdvF12 *r) { memset(r, 0, sizeof *r); r->a.c0.a = ADV_BF->one; }
static void advf12_fp(const AdvN *x, AdvF12 *r) { memset(r, 0, sizeof *r); r->a.c0.a = *x; }      /* x em Fp (Montgomery) */
static void advf12_f2(const AdvF2 *x, AdvF12 *r) { memset(r, 0, sizeof *r); r->a.c0 = *x; }
static int advf12_eq(const AdvF12 *x, const AdvF12 *y) { return memcmp(x, y, sizeof *x) == 0; }
static void advf12_add(const AdvF12 *x, const AdvF12 *y, AdvF12 *r) { advf6_add(&x->a, &y->a, &r->a); advf6_add(&x->b, &y->b, &r->b); }
static void advf12_sub(const AdvF12 *x, const AdvF12 *y, AdvF12 *r) { advf6_sub(&x->a, &y->a, &r->a); advf6_sub(&x->b, &y->b, &r->b); }
static void advf12_mul(const AdvF12 *x, const AdvF12 *y, AdvF12 *r) {   /* Karatsuba: 3 produtos em Fp6 */
    AdvF6 t0, t1, s0, s1, m; AdvF12 o;
    advf6_mul(&x->a, &y->a, &t0); advf6_mul(&x->b, &y->b, &t1);
    advf6_add(&x->a, &x->b, &s0); advf6_add(&y->a, &y->b, &s1); advf6_mul(&s0, &s1, &m);
    advf6_sub(&m, &t0, &m); advf6_sub(&m, &t1, &o.b);
    advf6_mulv(&t1, &t1); advf6_add(&t0, &t1, &o.a);
    *r = o;
}
static void advf12_conj(const AdvF12 *x, AdvF12 *r) { r->a = x->a; advf6_neg(&x->b, &r->b); }       /* x^(p^6) */
static void advf12_inv(const AdvF12 *x, AdvF12 *r) {                    /* (a - bw) / (a^2 - v*b^2) */
    AdvF6 d, t;
    advf6_mul(&x->a, &x->a, &d); advf6_mul(&x->b, &x->b, &t); advf6_mulv(&t, &t); advf6_sub(&d, &t, &d); advf6_inv(&d, &d);
    advf6_mul(&x->a, &d, &r->a); advf6_mul(&x->b, &d, &t); advf6_neg(&t, &r->b);
}
static void advf12_pow(const AdvF12 *x, const AdvN *e, AdvF12 *r) {
    AdvF12 acc; advf12_one(&acc);
    for (int i = advn_bits(e) - 1; i >= 0; i--) { advf12_mul(&acc, &acc, &acc); if (advn_bit(e, i)) advf12_mul(&acc, x, &acc); }
    *r = acc;
}
/* Frobenius x^p: como soma de c_i * w^i (c_i em Fp2), cada c_i vira conj(c_i) * gama^i */
static void advf12_frob(const AdvF12 *x, AdvF12 *r) {
    const AdvF2 *in[6] = { &x->a.c0, &x->b.c0, &x->a.c1, &x->b.c1, &x->a.c2, &x->b.c2 };
    AdvF2 *out[6] = { &r->a.c0, &r->b.c0, &r->a.c1, &r->b.c1, &r->a.c2, &r->b.c2 };
    for (int i = 0; i < 6; i++) { AdvF2 t; advf2_conj(in[i], &t); advf2_mul(&t, &adv_frob_g[i], out[i]); }
}

/* ---- G2 (afim sobre Fp2) ---- */
static int advg2_on_curve(const AdvG2 *P) {
    AdvF2 l, r;
    if (P->inf) return 1;
    advf2_mul(&P->y, &P->y, &l); advf2_mul(&P->x, &P->x, &r); advf2_mul(&r, &P->x, &r); advf2_add(&r, &adv_g2_b, &r);
    return advf2_eq(&l, &r);
}
static void advg2_neg(const AdvG2 *P, AdvG2 *R) { *R = *P; advf2_neg(&P->y, &R->y); }
static void advg2_add(const AdvG2 *P, const AdvG2 *Q, AdvG2 *R) {
    AdvF2 lam, t, x3, y3;
    if (P->inf) { *R = *Q; return; }
    if (Q->inf) { *R = *P; return; }
    if (advf2_eq(&P->x, &Q->x)) {
        if (!advf2_eq(&P->y, &Q->y) || advf2_iszero(&P->y)) { memset(R, 0, sizeof *R); R->inf = 1; return; }
        advf2_mul(&P->x, &P->x, &lam); advf2_add(&lam, &lam, &t); advf2_add(&lam, &t, &lam);         /* 3x^2 / 2y */
        advf2_add(&P->y, &P->y, &t); advf2_inv(&t, &t); advf2_mul(&lam, &t, &lam);
    } else {
        advf2_sub(&Q->y, &P->y, &lam); advf2_sub(&Q->x, &P->x, &t); advf2_inv(&t, &t); advf2_mul(&lam, &t, &lam);
    }
    advf2_mul(&lam, &lam, &x3); advf2_sub(&x3, &P->x, &x3); advf2_sub(&x3, &Q->x, &x3);
    advf2_sub(&P->x, &x3, &t); advf2_mul(&lam, &t, &y3); advf2_sub(&y3, &P->y, &y3);
    R->x = x3; R->y = y3; R->inf = 0;
}
static void advg2_mul(const AdvG2 *P, const AdvN *k, AdvG2 *R) {
    AdvG2 acc, base = *P; memset(&acc, 0, sizeof acc); acc.inf = 1;
    for (int i = advn_bits(k) - 1; i >= 0; i--) { advg2_add(&acc, &acc, &acc); if (advn_bit(k, i)) advg2_add(&acc, &base, &acc); }
    *R = acc;
}
static int advg2_eq(const AdvG2 *P, const AdvG2 *Q) {
    if (P->inf || Q->inf) return P->inf && Q->inf;
    return advf2_eq(&P->x, &Q->x) && advf2_eq(&P->y, &Q->y);
}
static void advg2_encode(const AdvG2 *P, uint8_t out[192]) {
    const AdvN *c[4] = { &P->x.a, &P->x.b, &P->y.a, &P->y.b };
    memset(out, 0, 192);
    if (P->inf) return;
    for (int i = 0; i < 4; i++) { AdvN t; advmod_from(ADV_BF, c[i], &t); advn_to_be(&t, out + 48 * i, 48); }
}

static AdvF2 advf2_hex(const char *a, const char *b) {
    AdvF2 r; AdvN t;
    t = advn_hex(a); advmod_to(ADV_BF, &t, &r.a); t = advn_hex(b); advmod_to(ADV_BF, &t, &r.b);
    return r;
}
static void adv_pairing_init(void) {
    AdvN t, e, one, six, p2, p4, r; AdvF2 xi;
    if (adv_pairing_ready) return;
    adv_curves_init();
    advn_u64(&one, 1);
    adv_g2_gen.x = advf2_hex("024aa2b2f08f0a91260805272dc51051c6e47ad4fa403b02b4510b647ae3d1770bac0326a805bbefd48056c8c121bdb8",
                             "13e02b6052719f607dacd3a088274f65596bd0d09920b61ab5da61bbdc7f5049334cf11213945d57e5ac7d055d042b7e");
    adv_g2_gen.y = advf2_hex("0ce5d527727d6e118cc9cdc6da2e351aadfd9baa8cbdd3a76d429a695160d12c923ac9cc3baca289e193548608b82801",
                             "0606c4a02ea734cc32acd2b02bc28b99cb3e287e85a763af267492ab572e99ab3f370d275cec1da1aaa9075ff05f79be");
    adv_g2_gen.inf = 0;
    adv_g2_b = advf2_hex("4", "4");
    adv_bls_z = advn_hex("d201000000010000");
    /* cofator de G1: (z-1)^2 / 3, com z negativo: (|z|+1)^2 / 3 */
    advn_add(&t, &adv_bls_z, &one); advn_mul(&t, &t, &t); advn_u64(&e, 3); advn_divmod(&t, &e, &adv_bls_h1, NULL);
    /* gama = xi^((p-1)/6) e as suas potencias */
    xi = advf2_hex("1", "1");
    advn_sub(&e, &ADV_BF->m, &one); advn_u64(&six, 6); advn_divmod(&e, &six, &e, NULL);
    memset(&adv_frob_g[0], 0, sizeof adv_frob_g[0]); adv_frob_g[0].a = ADV_BF->one;
    advf2_pow(&xi, &e, &adv_frob_g[1]);
    for (int i = 2; i < 6; i++) advf2_mul(&adv_frob_g[i - 1], &adv_frob_g[1], &adv_frob_g[i]);
    /* parte dificil do expoente final: (p^4 - p^2 + 1) / r */
    advn_mul(&p2, &ADV_BF->m, &ADV_BF->m); advn_mul(&p4, &p2, &p2);
    advn_sub(&t, &p4, &p2); advn_add(&t, &t, &one);
    advn_divmod(&t, &adv_bls1.q.m, &adv_bls_hard, &r);
    adv_bls_hard_exact = advn_iszero(&r);
    adv_pairing_ready = 1;
}

/* ---- emparelhamento ate: e(P, Q), P em G1, Q em G2 ----
 * Q vai para E(Fp12) por (x, y) -> (x / w^2, y / w^3); o laco de Miller usa retas em coordenadas afins. */
static void adv_miller(const AdvPt *P, const AdvG2 *Q, AdvF12 *f) {
    AdvN px, py; AdvF12 xp, yp, qx, qy, tx, ty, w, wi, w2, w3, lam, l, t, u;
    advf12_one(f);
    if (advec_isinf(P) || Q->inf) return;
    advec_get_affine(&adv_bls1, P, &px, &py);
    advmod_to(ADV_BF, &px, &px); advmod_to(ADV_BF, &py, &py); advf12_fp(&px, &xp); advf12_fp(&py, &yp);
    memset(&w, 0, sizeof w); w.b.c0.a = ADV_BF->one;
    advf12_inv(&w, &wi); advf12_mul(&wi, &wi, &w2); advf12_mul(&w2, &wi, &w3);
    advf12_f2(&Q->x, &qx); advf12_mul(&qx, &w2, &qx); advf12_f2(&Q->y, &qy); advf12_mul(&qy, &w3, &qy);
    tx = qx; ty = qy;
    for (int i = advn_bits(&adv_bls_z) - 2; i >= 0; i--) {
        /* tangente em T: lam = 3*Tx^2 / (2*Ty) */
        advf12_mul(&tx, &tx, &lam); advf12_add(&lam, &lam, &t); advf12_add(&lam, &t, &lam);
        advf12_add(&ty, &ty, &t); advf12_inv(&t, &t); advf12_mul(&lam, &t, &lam);
        advf12_sub(&xp, &tx, &t); advf12_mul(&lam, &t, &t); advf12_sub(&yp, &ty, &l); advf12_sub(&l, &t, &l);
        advf12_mul(f, f, f); advf12_mul(f, &l, f);
        advf12_mul(&lam, &lam, &u); advf12_sub(&u, &tx, &u); advf12_sub(&u, &tx, &u);
        advf12_sub(&tx, &u, &t); advf12_mul(&lam, &t, &t); advf12_sub(&t, &ty, &ty); tx = u;
        if (advn_bit(&adv_bls_z, i)) {
            /* corda por T e Q */
            advf12_sub(&qy, &ty, &lam); advf12_sub(&qx, &tx, &t); advf12_inv(&t, &t); advf12_mul(&lam, &t, &lam);
            advf12_sub(&xp, &tx, &t); advf12_mul(&lam, &t, &t); advf12_sub(&yp, &ty, &l); advf12_sub(&l, &t, &l);
            advf12_mul(f, &l, f);
            advf12_mul(&lam, &lam, &u); advf12_sub(&u, &tx, &u); advf12_sub(&u, &qx, &u);
            advf12_sub(&tx, &u, &t); advf12_mul(&lam, &t, &t); advf12_sub(&t, &ty, &ty); tx = u;
        }
    }
    advf12_conj(f, f);                                   /* z e negativo */
}
/* f^((p^12 - 1)/r) = f^((p^6 - 1)(p^2 + 1)) elevado a (p^4 - p^2 + 1)/r */
static void adv_final_exp(const AdvF12 *f, AdvF12 *r) {
    AdvF12 a, b;
    advf12_conj(f, &a); advf12_inv(f, &b); advf12_mul(&a, &b, &a);
    advf12_frob(&a, &b); advf12_frob(&b, &b); advf12_mul(&a, &b, &a);
    advf12_pow(&a, &adv_bls_hard, r);
}
static void adv_pairing(const AdvPt *P, const AdvG2 *Q, AdvF12 *r) { AdvF12 f; adv_miller(P, Q, &f); adv_final_exp(&f, r); }
/* e(P1, Q1) == e(P2, Q2)?  Um so expoente final: e(P1, Q1) * e(-P2, Q2) == 1 */
static int adv_pairing_eq(const AdvPt *P1, const AdvG2 *Q1, const AdvPt *P2, const AdvG2 *Q2) {
    AdvF12 f, g, one; AdvPt n;
    advec_neg(&adv_bls1, P2, &n);
    adv_miller(P1, Q1, &f); adv_miller(&n, Q2, &g); advf12_mul(&f, &g, &f); adv_final_exp(&f, &g);
    advf12_one(&one);
    return advf12_eq(&g, &one);
}

/* ---- BLS: assinatura em G1, chave publica em G2 ---- */
/* hash para G1 por tentativa e incremento (didatico; nao e o da RFC 9380) */
static void adv_bls_hash(const void *msg, size_t n, const char *dst, AdvPt *H) {
    uint8_t in[4], b[64]; AdvN x, y; AdvSha256 s; uint8_t d[32];
    for (uint32_t ctr = 0;; ctr++) {
        in[0] = (uint8_t)(ctr >> 24); in[1] = (uint8_t)(ctr >> 16); in[2] = (uint8_t)(ctr >> 8); in[3] = (uint8_t)ctr;
        adv_sha256_init(&s); adv_sha256_update(&s, in, 4); adv_sha256_update(&s, msg, n); adv_sha256_final(&s, d);
        adv_expand_xmd(d, 32, (const uint8_t *)dst, strlen(dst), b, 64);
        advn_bytes_mod(&x, b, 64, &ADV_BF->m); advmod_to(ADV_BF, &x, &x);
        advec_rhs(&adv_bls1, &x, &y);
        if (!advmod_msqrt(ADV_BF, &y, &y)) continue;
        if (d[0] & 1) advmod_neg(ADV_BF, &y, &y);
        H->X = x; H->Y = y; H->Z = ADV_BF->one;
        advec_mul(&adv_bls1, H, &adv_bls_h1, H);        /* limpa o cofator: cai no subgrupo de ordem r */
        if (!advec_isinf(H)) return;
    }
}
#define ADV_BLS_DST "katana-adv/bls-sig"
#define ADV_BLS_POP "katana-adv/bls-pop"
static void adv_bls_keygen(AdvN *sk, AdvG2 *pk) { advsc_rand(&adv_bls1, sk); advg2_mul(&adv_g2_gen, sk, pk); }
static void adv_bls_sign(const AdvN *sk, const void *msg, size_t n, AdvPt *sig) { AdvPt H; adv_bls_hash(msg, n, ADV_BLS_DST, &H); advec_mul(&adv_bls1, &H, sk, sig); }
static int adv_bls_verify(const AdvG2 *pk, const void *msg, size_t n, const AdvPt *sig) {
    AdvPt H;
    if (pk->inf || advec_isinf(sig) || !advec_on_curve(&adv_bls1, sig)) return 0;
    adv_bls_hash(msg, n, ADV_BLS_DST, &H);
    return adv_pairing_eq(sig, &adv_g2_gen, &H, pk);
}
/* prova de posse: assinatura da propria chave publica, com outro dominio; sem ela, a agregacao de chaves
 * permite o ataque de chave forjada */
static void adv_bls_pop_prove(const AdvN *sk, const AdvG2 *pk, AdvPt *pop) {
    uint8_t enc[192]; AdvPt H; advg2_encode(pk, enc); adv_bls_hash(enc, 192, ADV_BLS_POP, &H); advec_mul(&adv_bls1, &H, sk, pop);
}
static int adv_bls_pop_verify(const AdvG2 *pk, const AdvPt *pop) {
    uint8_t enc[192]; AdvPt H; advg2_encode(pk, enc); adv_bls_hash(enc, 192, ADV_BLS_POP, &H);
    return adv_pairing_eq(pop, &adv_g2_gen, &H, pk);
}
/* agregada sobre mensagens diferentes: produto de e(H(m_i), pk_i) == e(sig, G2) */
static int adv_bls_verify_multi(const AdvG2 *pk, const char **msgs, int n, const AdvPt *sig) {
    AdvF12 f, g, one; AdvPt H, neg;
    advec_neg(&adv_bls1, sig, &neg); adv_miller(&neg, &adv_g2_gen, &f);
    for (int i = 0; i < n; i++) { adv_bls_hash(msgs[i], strlen(msgs[i]), ADV_BLS_DST, &H); adv_miller(&H, &pk[i], &g); advf12_mul(&f, &g, &f); }
    adv_final_exp(&f, &g); advf12_one(&one);
    return advf12_eq(&g, &one);
}

/* ---- KZG: compromisso com um polinomio, abertura em um ponto com uma prova de um elemento de G1 ---- */
#define ADV_KZG_N 8
typedef struct { AdvPt g1[ADV_KZG_N]; AdvG2 tau2; } AdvKzgSrs;
static void adv_kzg_setup(AdvKzgSrs *s) {
    const AdvCurve *C = &adv_bls1; AdvN tau, pw;
    advsc_rand(C, &tau); advn_u64(&pw, 1);
    for (int i = 0; i < ADV_KZG_N; i++) { advec_gmul(C, &pw, &s->g1[i]); advsc_mul(C, &pw, &tau, &pw); }
    advg2_mul(&adv_g2_gen, &tau, &s->tau2);
    /* tau e descartado aqui; numa cerimonia real ninguem o conhece inteiro */
}
static void adv_kzg_commit(const AdvKzgSrs *s, const AdvN *coef, int n, AdvPt *Cm) { adv_msm(&adv_bls1, coef, s->g1, n, Cm); }
/* abre em z: y = f(z) e prova = compromisso de q(x) = (f(x) - y) / (x - z) */
static void adv_kzg_open(const AdvKzgSrs *s, const AdvN *coef, int n, const AdvN *z, AdvN *y, AdvPt *proof) {
    const AdvCurve *C = &adv_bls1; AdvN q[ADV_KZG_N], t;
    advn_zero(&q[n - 1]);
    for (int i = n - 1; i >= 1; i--) { advsc_mul(C, &q[i], z, &t); advsc_add(C, &coef[i], &t, &q[i - 1]); }   /* divisao sintetica */
    advsc_mul(C, &q[0], z, &t); advsc_add(C, &coef[0], &t, y);
    /* q tem grau n-2: coeficientes q[0..n-2] */
    adv_msm(C, q, s->g1, n - 1, proof);
}
/* e(C - y*G1, G2) == e(prova, tau*G2 - z*G2) */
static int adv_kzg_verify(const AdvKzgSrs *s, const AdvPt *Cm, const AdvN *z, const AdvN *y, const AdvPt *proof) {
    const AdvCurve *C = &adv_bls1; AdvPt l, t; AdvG2 r, zg;
    advec_gmul(C, y, &t); advec_sub(C, Cm, &t, &l);
    advg2_mul(&adv_g2_gen, z, &zg); advg2_neg(&zg, &zg); advg2_add(&s->tau2, &zg, &r);
    return adv_pairing_eq(&l, &adv_g2_gen, proof, &r);
}

static void adv_pairing_test(void) {
    adv_pairing_init();
    adv_t_group = "pairings";
    const AdvCurve *C = &adv_bls1; AdvN a, b, ab, t, u, one; AdvPt P; AdvG2 Q; AdvF12 e1, e2, e3, f1;
    advn_u64(&one, 1);
    /* as constantes da curva saem do parametro z: r = z^4 - z^2 + 1, p = (z-1)^2 * r / 3 + z */
    advn_mul(&t, &adv_bls_z, &adv_bls_z); advn_mul(&u, &t, &t); advn_sub(&u, &u, &t); advn_add(&u, &u, &one);
    adv_check(advn_eq(&u, &C->q.m), "BLS12-381: r = z^4 - z^2 + 1");
    advn_mul(&t, &adv_bls_h1, &C->q.m); advn_sub(&t, &t, &adv_bls_z);
    adv_check(advn_eq(&t, &C->p.m), "BLS12-381: p = (z-1)^2 r / 3 + z");
    adv_check(adv_bls_hard_exact, "r divides p^4 - p^2 + 1 (embedding degree 12)");
    adv_check(advg2_on_curve(&adv_g2_gen), "G2 generator is on the twist");
    advg2_mul(&adv_g2_gen, &C->q.m, &Q);
    adv_check(Q.inf, "G2: r*G is the point at infinity");
    /* Frobenius contra a potencia direta */
    adv_miller(&C->g, &adv_g2_gen, &f1);
    advf12_frob(&f1, &e1); advf12_pow(&f1, &C->p.m, &e2);
    adv_check(advf12_eq(&e1, &e2), "Fp12 Frobenius equals x^p");
    advf12_inv(&f1, &e1); advf12_mul(&e1, &f1, &e1); advf12_one(&e2);
    adv_check(advf12_eq(&e1, &e2), "Fp12 inverse");
    /* bilinearidade */
    advsc_rand(C, &a); advsc_rand(C, &b); advsc_mul(C, &a, &b, &ab);
    adv_final_exp(&f1, &e1);
    adv_check(!advf12_eq(&e1, &e2), "pairing is non-degenerate: e(G1, G2) != 1");
    advf12_pow(&e1, &C->q.m, &e3);
    adv_check(advf12_eq(&e3, &e2), "e(G1, G2) has order r");
    advec_gmul(C, &a, &P); advg2_mul(&adv_g2_gen, &b, &Q);
    adv_pairing(&P, &Q, &e3); advf12_pow(&e1, &ab, &e2);
    adv_check(advf12_eq(&e3, &e2), "bilinearity: e(aP, bQ) = e(P, Q)^(ab)");

    adv_t_group = "bls";
    AdvN sk[3]; AdvG2 pk[3], apk; AdvPt sig[3], agg, pop, H;
    for (int i = 0; i < 3; i++) adv_bls_keygen(&sk[i], &pk[i]);
    adv_bls_hash("m", 1, ADV_BLS_DST, &H); advec_mul(C, &H, &C->q.m, &P);
    adv_check(advec_on_curve(C, &H) && advec_isinf(&P), "hash to G1 lands in the order-r subgroup");
    adv_bls_sign(&sk[0], "block 1", 7, &sig[0]);
    adv_check(adv_bls_verify(&pk[0], "block 1", 7, &sig[0]), "BLS signature verifies");
    adv_check(!adv_bls_verify(&pk[0], "block 2", 7, &sig[0]) , "BLS signature rejects another message");
    /* multiassinatura: mesma mensagem, chaves somadas, com prova de posse */
    memset(&apk, 0, sizeof apk); apk.inf = 1; advec_inf(&agg);
    for (int i = 0; i < 3; i++) { adv_bls_sign(&sk[i], "block 1", 7, &sig[i]); advec_add(C, &agg, &sig[i], &agg); advg2_add(&apk, &pk[i], &apk); }
    adv_check(adv_bls_verify(&apk, "block 1", 7, &agg), "BLS multisignature: 3 signatures aggregate into one");
    adv_bls_pop_prove(&sk[1], &pk[1], &pop);
    adv_check(adv_bls_pop_verify(&pk[1], &pop) && !adv_bls_pop_verify(&pk[2], &pop), "BLS proof of possession");
    /* agregada sobre mensagens diferentes */
    const char *msgs[2] = { "tx a", "tx b" };
    adv_bls_sign(&sk[0], msgs[0], 4, &sig[0]); adv_bls_sign(&sk[1], msgs[1], 4, &sig[1]); advec_add(C, &sig[0], &sig[1], &agg);
    adv_check(adv_bls_verify_multi(pk, msgs, 2, &agg), "BLS aggregate over distinct messages");
    /* limiar 2 de 3: partes de Shamir da chave; a combinacao e a propria assinatura da chave inteira */
    AdvN msk, coef[2], sh[3], lam; AdvG2 mpk; AdvPt part[2], comb, direct; uint64_t ids[2] = { 1, 3 };
    adv_bls_keygen(&msk, &mpk); adv_shamir_split(C, &msk, 3, 2, coef, sh);
    adv_bls_sign(&sh[0], "epoch 9", 7, &part[0]); adv_bls_sign(&sh[2], "epoch 9", 7, &part[1]);
    advec_inf(&comb);
    for (int i = 0; i < 2; i++) { adv_lagrange0(C, ids, 2, i, &lam); advec_mul(C, &part[i], &lam, &P); advec_add(C, &comb, &P, &comb); }
    adv_bls_sign(&msk, "epoch 9", 7, &direct);
    adv_check(advec_eq(C, &comb, &direct), "threshold BLS: 2 of 3 partial signatures give the unique group signature");
    adv_check(adv_bls_verify(&mpk, "epoch 9", 7, &comb), "threshold BLS signature verifies under the group key");

    adv_t_group = "kzg";
    static AdvKzgSrs srs; AdvN f[5], z, y; AdvPt Cm, pf;
    adv_kzg_setup(&srs);
    for (int i = 0; i < 5; i++) advsc_rand(C, &f[i]);
    advsc_rand(C, &z);
    adv_kzg_commit(&srs, f, 5, &Cm); adv_kzg_open(&srs, f, 5, &z, &y, &pf);
    adv_poly_eval(C, f, 5, &z, &t);
    adv_check(advn_eq(&t, &y), "KZG: opened value equals f(z)");
    adv_check(adv_kzg_verify(&srs, &Cm, &z, &y, &pf), "KZG: opening proof verifies");
    advsc_add(C, &y, &one, &y);
    adv_check(!adv_kzg_verify(&srs, &Cm, &z, &y, &pf), "KZG: a wrong value is rejected");
}
