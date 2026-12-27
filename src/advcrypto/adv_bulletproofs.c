/* advcrypto/adv_bulletproofs.c: prova de intervalo Bulletproofs completa (Bunz et al. 2018, secoes 4.1 a 4.3), agregada.
 *   Prova que m compromissos de Pedersen V_j = v_j G + g_j H guardam valores em [0, 2^n), sem revelar nada, com
 *   2 log2(n m) + 4 pontos e 5 escalares: os bits de todos os valores viram vetores a_L, a_R = a_L - 1, o provador se
 *   compromete com eles (A) e com mascaras (S), os desafios y, z juntam as n m restricoes de bit num unico produto interno
 *   t(x) = <l(x), r(x)>, T1 e T2 comprometem os coeficientes de t, e o argumento de produto interno (protocolo 2, aqui
 *   generalizado para qualquer potencia de 2 ate 256) prova <l, r> = t^ em log2(n m) rodadas. Fiat-Shamir em tudo.
 *   Diferente de adv_zk.c: la a prova de intervalo e bit a bit (linear) e o produto interno nao esconde os vetores.
 * AVISO: codigo de estudo, nao auditado, nao de tempo constante. Curva P-256 do laboratorio, geradores derivados por hash
 * (RFC 9380); nao interopera com nenhuma biblioteca de Bulletproofs (nao ha vetor publico para esta escolha). */

#define ADBP_NMAX 256
#define ADBP_LOGMAX 8
#define ADBP_MMAX 8
typedef struct {
    int n, m, rounds;
    AdvPt A, S, T1, T2, L[ADBP_LOGMAX], R[ADBP_LOGMAX];
    AdvN taux, mu, that, a, b;
} AdBpProof;
typedef struct { AdvPt G[ADBP_NMAX], H[ADBP_NMAX], U; int ready; } AdBpGens;
static AdBpGens adbp_gens;
static void adbp_gens_init(void) {
    char lab[16];
    if (adbp_gens.ready) return;
    for (int i = 0; i < ADBP_NMAX; i++) {
        snprintf(lab, sizeof lab, "G%d", i); adv_p256_hash_to_curve((const uint8_t *)lab, strlen(lab), "katana-adv/bulletproofs-generators", &adbp_gens.G[i]);
        snprintf(lab, sizeof lab, "H%d", i); adv_p256_hash_to_curve((const uint8_t *)lab, strlen(lab), "katana-adv/bulletproofs-generators", &adbp_gens.H[i]);
    }
    adv_p256_hash_to_curve((const uint8_t *)"U", 1, "katana-adv/bulletproofs-generators", &adbp_gens.U);
    adbp_gens.ready = 1;
}
#define ADBP_C (&adv_p256)
static void adbp_inner(const AdvN *a, const AdvN *b, int n, AdvN *r) {
    AdvN t; advn_zero(r);
    for (int i = 0; i < n; i++) { advsc_mul(ADBP_C, &a[i], &b[i], &t); advsc_add(ADBP_C, r, &t, r); }
}
static void adbp_u64(uint64_t v, AdvN *r) { advn_u64(r, v); }
static void adbp_pow(const AdvN *x, int n, AdvN *out) {          /* out[i] = x^i */
    adbp_u64(1, &out[0]);
    for (int i = 1; i < n; i++) advsc_mul(ADBP_C, &out[i - 1], x, &out[i]);
}
/* transcricao inicial: n, m e os compromissos */
static void adbp_tr_init(AdvTr *tr, int n, int m, const AdvPt *V) {
    uint8_t nm[2] = { (uint8_t)n, (uint8_t)m };
    advtr_init(tr, "katana-adv/bulletproofs-range"); advtr_bytes(tr, nm, 2);
    for (int j = 0; j < m; j++) advtr_pt(tr, ADBP_C, &V[j]);
}
/* argumento de produto interno sobre geradores G, H dados (sao dobrados no lugar) */
static void adbp_ipa_prove(AdvTr *tr, AdvPt *G, AdvPt *H, const AdvPt *U, AdvN *a, AdvN *b, int n, AdBpProof *pf) {
    const AdvCurve *C = ADBP_C; AdvN cl, cr, x, xi, u, v; AdvPt t;
    int rd = 0;
    for (; n > 1; n /= 2, rd++) {
        int h = n / 2;
        adbp_inner(a, b + h, h, &cl); adbp_inner(a + h, b, h, &cr);
        adv_msm(C, a, G + h, h, &pf->L[rd]); adv_msm(C, b + h, H, h, &t); advec_add(C, &pf->L[rd], &t, &pf->L[rd]);
        advec_mul(C, U, &cl, &t); advec_add(C, &pf->L[rd], &t, &pf->L[rd]);
        adv_msm(C, a + h, G, h, &pf->R[rd]); adv_msm(C, b, H + h, h, &t); advec_add(C, &pf->R[rd], &t, &pf->R[rd]);
        advec_mul(C, U, &cr, &t); advec_add(C, &pf->R[rd], &t, &pf->R[rd]);
        advtr_pt(tr, C, &pf->L[rd]); advtr_pt(tr, C, &pf->R[rd]); advtr_challenge(tr, C, &x);
        advsc_inv(C, &x, &xi);
        for (int i = 0; i < h; i++) {
            advsc_mul(C, &a[i], &x, &u); advsc_mul(C, &a[h + i], &xi, &v); advsc_add(C, &u, &v, &a[i]);
            advsc_mul(C, &b[i], &xi, &u); advsc_mul(C, &b[h + i], &x, &v); advsc_add(C, &u, &v, &b[i]);
        }
        adv_ipa_fold_gens(G, H, h, &x, &xi);
    }
    pf->rounds = rd; pf->a = a[0]; pf->b = b[0];
}
static int adbp_ipa_verify(AdvTr *tr, AdvPt *G, AdvPt *H, const AdvPt *U, AdvPt P, int n, const AdBpProof *pf) {
    const AdvCurve *C = ADBP_C; AdvN x, xi, x2, xi2, ab; AdvPt t, rhs; int rd = 0;
    for (; n > 1; n /= 2, rd++) {
        if (rd >= pf->rounds) return 0;
        advtr_pt(tr, C, &pf->L[rd]); advtr_pt(tr, C, &pf->R[rd]); advtr_challenge(tr, C, &x);
        advsc_inv(C, &x, &xi); advsc_mul(C, &x, &x, &x2); advsc_mul(C, &xi, &xi, &xi2);
        advec_mul(C, &pf->L[rd], &x2, &t); advec_add(C, &P, &t, &P);
        advec_mul(C, &pf->R[rd], &xi2, &t); advec_add(C, &P, &t, &P);
        adv_ipa_fold_gens(G, H, n / 2, &x, &xi);
    }
    if (rd != pf->rounds) return 0;
    advec_mul(C, &G[0], &pf->a, &rhs); advec_mul(C, &H[0], &pf->b, &t); advec_add(C, &rhs, &t, &rhs);
    advsc_mul(C, &pf->a, &pf->b, &ab); advec_mul(C, U, &ab, &t); advec_add(C, &rhs, &t, &rhs);
    return advec_eq(C, &P, &rhs);
}
/* z^(1+j) * 2^i no bloco do valor j, para o vetor r e para o verificador */
static void adbp_zpow2(const AdvN *z, int n, int m, AdvN *out) {
    AdvN zj, two, p2;
    advsc_mul(ADBP_C, z, z, &zj); adbp_u64(2, &two);
    for (int j = 0; j < m; j++) {
        adbp_u64(1, &p2);
        for (int i = 0; i < n; i++) { advsc_mul(ADBP_C, &zj, &p2, &out[j * n + i]); advsc_mul(ADBP_C, &p2, &two, &p2); }
        advsc_mul(ADBP_C, &zj, z, &zj);
    }
}
/* prova; v e gamma sao os valores e as aberturas; V recebe os compromissos. n em {8,16,32,64}, m potencia de 2. */
static int adbp_prove(const uint64_t *v, const AdvN *gamma, int n, int m, AdvPt *V, AdBpProof *pf) {
    const AdvCurve *C = ADBP_C; const AdvPt *Bt = adv_pedersen_h(); int N = n * m;
    static AdvN aL[ADBP_NMAX], aR[ADBP_NMAX], sL[ADBP_NMAX], sR[ADBP_NMAX], yN[ADBP_NMAX], zp[ADBP_NMAX], l0[ADBP_NMAX], r0[ADBP_NMAX], r1[ADBP_NMAX], l[ADBP_NMAX], r[ADBP_NMAX], yinv[ADBP_NMAX];
    static AdvPt Hp[ADBP_NMAX], Gc[ADBP_NMAX];
    AdvN alpha, rho, y, z, x, w, t1, t2, tau1, tau2, one, u, zz, yi; AdvPt t; AdvTr tr;
    if (N > ADBP_NMAX || m > ADBP_MMAX || (N & (N - 1))) return 0;
    adbp_gens_init(); adbp_u64(1, &one);
    pf->n = n; pf->m = m;
    for (int j = 0; j < m; j++) { AdvN vv; adbp_u64(v[j], &vv); adv_pedersen_commit(&vv, &gamma[j], &V[j]); }
    for (int j = 0; j < m; j++) for (int i = 0; i < n; i++) {
        adbp_u64(i < 64 ? v[j] >> i & 1 : 0, &aL[j * n + i]); advsc_sub(C, &aL[j * n + i], &one, &aR[j * n + i]);
    }
    advsc_rand(C, &alpha); advsc_rand(C, &rho);
    for (int i = 0; i < N; i++) { advsc_rand(C, &sL[i]); advsc_rand(C, &sR[i]); }
    advec_mul(C, Bt, &alpha, &pf->A); adv_msm(C, aL, adbp_gens.G, N, &t); advec_add(C, &pf->A, &t, &pf->A); adv_msm(C, aR, adbp_gens.H, N, &t); advec_add(C, &pf->A, &t, &pf->A);
    advec_mul(C, Bt, &rho, &pf->S); adv_msm(C, sL, adbp_gens.G, N, &t); advec_add(C, &pf->S, &t, &pf->S); adv_msm(C, sR, adbp_gens.H, N, &t); advec_add(C, &pf->S, &t, &pf->S);
    adbp_tr_init(&tr, n, m, V); advtr_pt(&tr, C, &pf->A); advtr_pt(&tr, C, &pf->S);
    advtr_challenge(&tr, C, &y); advtr_challenge(&tr, C, &z);
    adbp_pow(&y, N, yN); adbp_zpow2(&z, n, m, zp);
    /* l(X) = (aL - z) + sL X ;  r(X) = y^N o (aR + z + sR X) + zp */
    for (int i = 0; i < N; i++) {
        advsc_sub(C, &aL[i], &z, &l0[i]);
        advsc_add(C, &aR[i], &z, &u); advsc_mul(C, &yN[i], &u, &u); advsc_add(C, &u, &zp[i], &r0[i]);
        advsc_mul(C, &yN[i], &sR[i], &r1[i]);
    }
    adbp_inner(l0, r1, N, &t1); adbp_inner(sL, r0, N, &u); advsc_add(C, &t1, &u, &t1);
    adbp_inner(sL, r1, N, &t2);
    advsc_rand(C, &tau1); advsc_rand(C, &tau2);
    adv_pedersen_commit(&t1, &tau1, &pf->T1); adv_pedersen_commit(&t2, &tau2, &pf->T2);
    advtr_pt(&tr, C, &pf->T1); advtr_pt(&tr, C, &pf->T2); advtr_challenge(&tr, C, &x);
    /* taux = tau2 x^2 + tau1 x + soma z^(1+j) gamma_j ; mu = alpha + rho x */
    advsc_mul(C, &tau2, &x, &u); advsc_add(C, &u, &tau1, &u); advsc_mul(C, &u, &x, &pf->taux);
    advsc_mul(C, &z, &z, &zz);
    for (int j = 0; j < m; j++) { advsc_mul(C, &zz, &gamma[j], &u); advsc_add(C, &pf->taux, &u, &pf->taux); advsc_mul(C, &zz, &z, &zz); }
    advsc_mul(C, &rho, &x, &u); advsc_add(C, &alpha, &u, &pf->mu);
    for (int i = 0; i < N; i++) { advsc_mul(C, &sL[i], &x, &u); advsc_add(C, &l0[i], &u, &l[i]); advsc_mul(C, &r1[i], &x, &u); advsc_add(C, &r0[i], &u, &r[i]); }
    adbp_inner(l, r, N, &pf->that);
    { uint8_t b[96]; advn_to_be(&pf->taux, b, 32); advn_to_be(&pf->mu, b + 32, 32); advn_to_be(&pf->that, b + 64, 32); advtr_bytes(&tr, b, 96); }
    advtr_challenge(&tr, C, &w);
    /* H'_i = y^-i H_i ; U' = w U */
    advsc_inv(C, &y, &yi); adbp_pow(&yi, N, yinv);
    for (int i = 0; i < N; i++) { advec_mul(C, &adbp_gens.H[i], &yinv[i], &Hp[i]); Gc[i] = adbp_gens.G[i]; }
    AdvPt Uw; advec_mul(C, &adbp_gens.U, &w, &Uw);
    adbp_ipa_prove(&tr, Gc, Hp, &Uw, l, r, N, pf);
    return 1;
}
static int adbp_verify(const AdvPt *V, const AdBpProof *pf) {
    const AdvCurve *C = ADBP_C; const AdvPt *Bt = adv_pedersen_h(); int n = pf->n, m = pf->m, N = n * m;
    static AdvN yN[ADBP_NMAX], zp[ADBP_NMAX], yinv[ADBP_NMAX], hs[ADBP_NMAX], gs[ADBP_NMAX];
    static AdvPt Hp[ADBP_NMAX], Gc[ADBP_NMAX];
    AdvN y, z, x, w, zz, delta, sum_y, sum_2, u, k, yi, x2; AdvPt lhs, rhs, t, P, Uw; AdvTr tr;
    if (n < 1 || m < 1 || N > ADBP_NMAX || m > ADBP_MMAX || (N & (N - 1)) || n > 64) return 0;
    adbp_gens_init();
    adbp_tr_init(&tr, n, m, V); advtr_pt(&tr, C, &pf->A); advtr_pt(&tr, C, &pf->S);
    advtr_challenge(&tr, C, &y); advtr_challenge(&tr, C, &z);
    advtr_pt(&tr, C, &pf->T1); advtr_pt(&tr, C, &pf->T2); advtr_challenge(&tr, C, &x);
    { uint8_t b[96]; advn_to_be(&pf->taux, b, 32); advn_to_be(&pf->mu, b + 32, 32); advn_to_be(&pf->that, b + 64, 32); advtr_bytes(&tr, b, 96); }
    advtr_challenge(&tr, C, &w);
    adbp_pow(&y, N, yN); adbp_zpow2(&z, n, m, zp);
    /* delta(y,z) = (z - z^2) <1, y^N> - soma_j z^(j+2) <1, 2^n> */
    advn_zero(&sum_y); for (int i = 0; i < N; i++) advsc_add(C, &sum_y, &yN[i], &sum_y);
    advn_zero(&sum_2); { AdvN p2, two; adbp_u64(1, &p2); adbp_u64(2, &two); for (int i = 0; i < n; i++) { advsc_add(C, &sum_2, &p2, &sum_2); advsc_mul(C, &p2, &two, &p2); } }
    advsc_mul(C, &z, &z, &zz); advsc_sub(C, &z, &zz, &delta); advsc_mul(C, &delta, &sum_y, &delta);
    advsc_mul(C, &zz, &z, &k);
    for (int j = 0; j < m; j++) { advsc_mul(C, &k, &sum_2, &u); advsc_sub(C, &delta, &u, &delta); advsc_mul(C, &k, &z, &k); }
    /* t^ B + taux B~ == soma z^(1+j) V_j + delta B + x T1 + x^2 T2 */
    adv_pedersen_commit(&pf->that, &pf->taux, &lhs);
    advec_gmul(C, &delta, &rhs); advsc_mul(C, &z, &z, &k);
    for (int j = 0; j < m; j++) { advec_mul(C, &V[j], &k, &t); advec_add(C, &rhs, &t, &rhs); advsc_mul(C, &k, &z, &k); }
    advsc_mul(C, &x, &x, &x2);
    advec_mul(C, &pf->T1, &x, &t); advec_add(C, &rhs, &t, &rhs); advec_mul(C, &pf->T2, &x2, &t); advec_add(C, &rhs, &t, &rhs);
    if (!advec_eq(C, &lhs, &rhs)) return 0;
    /* P = A + x S - z <1,G> + <z y^N + zp, H'> - mu B~ + t^ U' */
    advsc_inv(C, &y, &yi); adbp_pow(&yi, N, yinv);
    for (int i = 0; i < N; i++) {
        advec_mul(C, &adbp_gens.H[i], &yinv[i], &Hp[i]); Gc[i] = adbp_gens.G[i];
        advsc_mul(C, &z, &yN[i], &u); advsc_add(C, &u, &zp[i], &hs[i]);
        advn_zero(&u); advsc_sub(C, &u, &z, &gs[i]);
    }
    advec_mul(C, &pf->S, &x, &P); advec_add(C, &P, &pf->A, &P);
    adv_msm(C, gs, Gc, N, &t); advec_add(C, &P, &t, &P);
    adv_msm(C, hs, Hp, N, &t); advec_add(C, &P, &t, &P);
    advec_mul(C, Bt, &pf->mu, &t); advec_sub(C, &P, &t, &P);
    advec_mul(C, &adbp_gens.U, &w, &Uw); advec_mul(C, &Uw, &pf->that, &t); advec_add(C, &P, &t, &P);
    return adbp_ipa_verify(&tr, Gc, Hp, &Uw, P, N, pf);
}
static int adbp_points(const AdBpProof *pf) { return 4 + 2 * pf->rounds; }

static void adv_bulletproofs_test(void) {
    adv_curves_init();
    adv_t_group = "bulletproofs";
    const AdvCurve *C = ADBP_C;
    static AdBpProof pf, pf2; AdvPt V[ADBP_MMAX], V2[ADBP_MMAX]; AdvN g[ADBP_MMAX], one; uint64_t v[ADBP_MMAX];
    adbp_u64(1, &one);
    /* um valor de 64 bits, no limite de cima */
    v[0] = UINT64_MAX; advsc_rand(C, &g[0]);
    adv_check(adbp_prove(v, g, 64, 1, V, &pf) && adbp_verify(V, &pf), "range proof: 2^64 - 1 is in [0, 2^64)");
    adv_check(adbp_points(&pf) == 16 && 32 * (adbp_points(&pf) + 5) == 672,
              "proof size: 2 log2(64) + 4 = 16 points and 5 scalars, 672 bytes at 32 bytes each (the paper's figure)");
    pf2 = pf; advsc_add(C, &pf2.that, &one, &pf2.that);
    adv_check(!adbp_verify(V, &pf2), "a tampered t^ is rejected");
    pf2 = pf; advsc_add(C, &pf2.a, &one, &pf2.a);
    adv_check(!adbp_verify(V, &pf2), "a tampered inner-product scalar is rejected");
    { AdvN vv; adbp_u64(5, &vv); adv_pedersen_commit(&vv, &g[0], &V2[0]); }
    adv_check(!adbp_verify(V2, &pf), "the proof does not transfer to another commitment");
    /* agregada: 4 valores de 32 bits numa prova so */
    v[0] = 0; v[1] = 1; v[2] = 4000000000u; v[3] = 0xffffffffu;
    for (int j = 0; j < 4; j++) advsc_rand(C, &g[j]);
    adv_check(adbp_prove(v, g, 32, 4, V, &pf) && adbp_verify(V, &pf), "aggregated range proof: 4 values of 32 bits in one proof");
    adv_check(adbp_points(&pf) == 2 * 7 + 4, "aggregated proof has 2 log2(128) + 4 = 18 points (logarithmic, not 4 times 14)");
    V2[0] = V[1]; V2[1] = V[0]; V2[2] = V[2]; V2[3] = V[3];
    adv_check(!adbp_verify(V2, &pf), "aggregated proof is bound to the order of the commitments");
    /* fora do intervalo: o provador honesto so tem os n bits baixos; o compromisso guarda outra coisa */
    v[0] = 1ull << 32; v[1] = 7; v[2] = 8; v[3] = 9;
    adv_check(adbp_prove(v, g, 32, 4, V, &pf) && !adbp_verify(V, &pf), "a value of 2^32 cannot be proven in [0, 2^32)");
    /* valor negativo: compromisso de q - 1 com bits de 2^8 - 1 */
    {
        AdvN neg, z; advn_zero(&z); advsc_sub(C, &z, &one, &neg);
        v[0] = 255; advsc_rand(C, &g[0]);
        adbp_prove(v, g, 8, 1, V, &pf);
        adv_pedersen_commit(&neg, &g[0], &V2[0]);
        adv_check(adbp_verify(V, &pf) && !adbp_verify(V2, &pf), "8-bit proof: 255 verifies, the same proof fails for -1 (= q - 1)");
    }
}
