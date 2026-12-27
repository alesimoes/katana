/* advcrypto/adv_snark.c: um SNARK didatico de ponta a ponta, Groth16 sobre a BLS12-381.
 *   Circuito -> R1CS -> QAP -> cerimonia (CRS) -> prova de 3 elementos de grupo -> verificacao com emparelhamentos.
 *   O circuito e o exemplo classico "conheco x com x^3 + x + 5 = 35" (o artigo "Quadratic Arithmetic Programs: from Zero to
 *   Hero", 2016): variaveis [1, x, out, sym1, y, sym2], 4 restricoes. O teste confere os polinomios do QAP e o quociente h(x)
 *   contra os numeros publicados nesse artigo e roda o Groth16 (Groth 2016) com entradas publicas (1, out).
 *   Prova: A, C em G1, B em G2. Verificacao: e(A, B) = e(alfa, beta) * e(soma a_i IC_i, gama) * e(C, delta).
 * AVISO: codigo de estudo, nao auditado, nao de tempo constante. A cerimonia tem um participante so e guarda o "lixo toxico"
 * (tau, alfa, beta, gama, delta) na memoria do teste: quem o conhece forja provas. Nao ha compilador de circuitos; a R1CS e
 * escrita a mao. */

#define ADG16_V 6                                  /* variaveis */
#define ADG16_R 4                                  /* restricoes = pontos 1..4 do QAP */
#define ADG16_D (2 * ADG16_R)                      /* espaco para os produtos */
#define ADG16_F (&adv_bls1)                        /* escalares mod r */
static const int adg16_A[ADG16_R][ADG16_V] = { {0,1,0,0,0,0}, {0,0,0,1,0,0}, {0,1,0,0,1,0}, {5,0,0,0,0,1} };
static const int adg16_B[ADG16_R][ADG16_V] = { {0,1,0,0,0,0}, {0,1,0,0,0,0}, {1,0,0,0,0,0}, {1,0,0,0,0,0} };
static const int adg16_C[ADG16_R][ADG16_V] = { {0,0,0,1,0,0}, {0,0,0,0,1,0}, {0,0,0,0,0,1}, {0,0,1,0,0,0} };
static const int adg16_pub[ADG16_V] = { 1, 0, 1, 0, 0, 0 };   /* publicas: 1 e out */

static void adg16_int(long long v, AdvN *r) { AdvN t; advn_u64(&t, (uint64_t)(v < 0 ? -v : v)); if (v < 0) { AdvN z; advn_zero(&z); advsc_sub(ADG16_F, &z, &t, r); } else *r = t; }
static void adg16_frac(long long num, long long den, AdvN *r) { AdvN a, b; adg16_int(num, &a); adg16_int(den, &b); advsc_inv(ADG16_F, &b, &b); advsc_mul(ADG16_F, &a, &b, r); }
/* polinomios como coeficientes AdvN[0..ADG16_D) */
typedef struct { AdvN c[ADG16_D]; } AdG16Poly;
static void adg16_pzero(AdG16Poly *p) { memset(p, 0, sizeof *p); }
static void adg16_pmul(const AdG16Poly *a, const AdG16Poly *b, AdG16Poly *r) {
    AdG16Poly o; AdvN t; adg16_pzero(&o);
    for (int i = 0; i < ADG16_D; i++) if (!advn_iszero(&a->c[i])) for (int j = 0; i + j < ADG16_D; j++) { advsc_mul(ADG16_F, &a->c[i], &b->c[j], &t); advsc_add(ADG16_F, &o.c[i + j], &t, &o.c[i + j]); }
    *r = o;
}
static void adg16_padd_scaled(AdG16Poly *r, const AdG16Poly *a, const AdvN *k) {
    AdvN t; for (int i = 0; i < ADG16_D; i++) { advsc_mul(ADG16_F, &a->c[i], k, &t); advsc_add(ADG16_F, &r->c[i], &t, &r->c[i]); }
}
static void adg16_peval(const AdG16Poly *p, const AdvN *x, AdvN *y) { adv_poly_eval(ADG16_F, p->c, ADG16_D, x, y); }
/* Lagrange pelos pontos 1..R com os valores vals */
static void adg16_interp(const AdvN *vals, AdG16Poly *out) {
    adg16_pzero(out);
    for (int i = 0; i < ADG16_R; i++) {
        AdG16Poly term; adg16_pzero(&term); term.c[0] = vals[i];
        for (int j = 0; j < ADG16_R; j++) if (j != i) {
            AdG16Poly lin; AdvN den; adg16_pzero(&lin);
            adg16_int(i - j, &den); advsc_inv(ADG16_F, &den, &den);              /* (x - (j+1)) / ((i+1) - (j+1)) */
            adg16_int(-(j + 1), &lin.c[0]); advsc_mul(ADG16_F, &lin.c[0], &den, &lin.c[0]); lin.c[1] = den;
            adg16_pmul(&term, &lin, &term);
        }
        AdvN one; advn_u64(&one, 1); adg16_padd_scaled(out, &term, &one);
    }
}
typedef struct { AdG16Poly u[ADG16_V], v[ADG16_V], w[ADG16_V], t; } AdG16Qap;
static void adg16_qap(AdG16Qap *q) {
    AdvN va[ADG16_R], vb[ADG16_R], vc[ADG16_R];
    for (int k = 0; k < ADG16_V; k++) {
        for (int r = 0; r < ADG16_R; r++) { adg16_int(adg16_A[r][k], &va[r]); adg16_int(adg16_B[r][k], &vb[r]); adg16_int(adg16_C[r][k], &vc[r]); }
        adg16_interp(va, &q->u[k]); adg16_interp(vb, &q->v[k]); adg16_interp(vc, &q->w[k]);
    }
    adg16_pzero(&q->t); advn_u64(&q->t.c[0], 1);
    for (int j = 1; j <= ADG16_R; j++) { AdG16Poly lin; adg16_pzero(&lin); adg16_int(-j, &lin.c[0]); advn_u64(&lin.c[1], 1); adg16_pmul(&q->t, &lin, &q->t); }
}
/* h = (A B - C) / t; devolve 0 se o resto nao e zero (testemunha nao satisfaz a R1CS) */
static int adg16_h(const AdG16Qap *q, const AdvN *a, AdG16Poly *h, AdG16Poly *Ap, AdG16Poly *Bp, AdG16Poly *Cp) {
    AdG16Poly p, rem; AdvN t;
    adg16_pzero(Ap); adg16_pzero(Bp); adg16_pzero(Cp);
    for (int k = 0; k < ADG16_V; k++) { adg16_padd_scaled(Ap, &q->u[k], &a[k]); adg16_padd_scaled(Bp, &q->v[k], &a[k]); adg16_padd_scaled(Cp, &q->w[k], &a[k]); }
    adg16_pmul(Ap, Bp, &p);
    for (int i = 0; i < ADG16_D; i++) advsc_sub(ADG16_F, &p.c[i], &Cp->c[i], &p.c[i]);
    rem = p; adg16_pzero(h);
    for (int i = ADG16_D - 1; i >= ADG16_R; i--) {                   /* t e monico de grau R */
        h->c[i - ADG16_R] = rem.c[i];
        for (int j = 0; j <= ADG16_R; j++) { advsc_mul(ADG16_F, &h->c[i - ADG16_R], &q->t.c[j], &t); advsc_sub(ADG16_F, &rem.c[i - ADG16_R + j], &t, &rem.c[i - ADG16_R + j]); }
    }
    for (int i = 0; i < ADG16_R; i++) if (!advn_iszero(&rem.c[i])) return 0;
    return 1;
}

/* ---- Groth16 ---- */
typedef struct {
    AdvPt alpha1, beta1, delta1, tau1[ADG16_D], ic[ADG16_V], lk[ADG16_V], ht[ADG16_D];   /* ic: publicas (/gama); lk: privadas (/delta) */
    AdvG2 beta2, gamma2, delta2, tau2[ADG16_D];
} AdG16Crs;
typedef struct { AdvPt A, C; AdvG2 B; } AdG16Proof;
typedef struct { AdvN tau, alpha, beta, gamma, delta; } AdG16Toxic;
static void adg16_setup(const AdG16Qap *q, AdG16Crs *crs, AdG16Toxic *tx) {
    const AdvCurve *C = ADG16_F; AdvN pw, ui, vi, wi, t, gi, di, tt;
    advsc_rand(C, &tx->tau); advsc_rand(C, &tx->alpha); advsc_rand(C, &tx->beta); advsc_rand(C, &tx->gamma); advsc_rand(C, &tx->delta);
    advec_gmul(C, &tx->alpha, &crs->alpha1); advec_gmul(C, &tx->beta, &crs->beta1); advec_gmul(C, &tx->delta, &crs->delta1);
    advg2_mul(&adv_g2_gen, &tx->beta, &crs->beta2); advg2_mul(&adv_g2_gen, &tx->gamma, &crs->gamma2); advg2_mul(&adv_g2_gen, &tx->delta, &crs->delta2);
    advn_u64(&pw, 1);
    for (int i = 0; i < ADG16_D; i++) { advec_gmul(C, &pw, &crs->tau1[i]); advg2_mul(&adv_g2_gen, &pw, &crs->tau2[i]); advsc_mul(C, &pw, &tx->tau, &pw); }
    advsc_inv(C, &tx->gamma, &gi); advsc_inv(C, &tx->delta, &di);
    for (int k = 0; k < ADG16_V; k++) {
        adg16_peval(&q->u[k], &tx->tau, &ui); adg16_peval(&q->v[k], &tx->tau, &vi); adg16_peval(&q->w[k], &tx->tau, &wi);
        advsc_mul(C, &tx->beta, &ui, &t); advsc_mul(C, &tx->alpha, &vi, &tt); advsc_add(C, &t, &tt, &t); advsc_add(C, &t, &wi, &t);
        if (adg16_pub[k]) { advsc_mul(C, &t, &gi, &t); advec_gmul(C, &t, &crs->ic[k]); advec_inf(&crs->lk[k]); }
        else { advsc_mul(C, &t, &di, &t); advec_gmul(C, &t, &crs->lk[k]); advec_inf(&crs->ic[k]); }
    }
    adg16_peval(&q->t, &tx->tau, &tt); advsc_mul(C, &tt, &di, &tt); advn_u64(&pw, 1);
    for (int i = 0; i < ADG16_D; i++) { advsc_mul(C, &pw, &tt, &t); advec_gmul(C, &t, &crs->ht[i]); advsc_mul(C, &pw, &tx->tau, &pw); }
}
/* soma de coef_i [tau^i] em G2 */
static void adg16_msm2(const AdvN *c, const AdvG2 *P, int n, AdvG2 *out) {
    AdvG2 t; memset(out, 0, sizeof *out); out->inf = 1;
    for (int i = 0; i < n; i++) if (!advn_iszero(&c[i])) { advg2_mul(&P[i], &c[i], &t); advg2_add(out, &t, out); }
}
/* o provador so usa a CRS (nao conhece tau); force_h ignora o resto da divisao (para testar a soundness) */
static int adg16_prove(const AdG16Qap *q, const AdG16Crs *crs, const AdvN *a, int force_h, AdG16Proof *pf) {
    const AdvCurve *C = ADG16_F; AdG16Poly h, Ap, Bp, Cp; AdvN r, s, rs; AdvPt B1, t;
    int ok = adg16_h(q, a, &h, &Ap, &Bp, &Cp);
    if (!ok && !force_h) return 0;
    advsc_rand(C, &r); advsc_rand(C, &s);
    adv_msm(C, Ap.c, crs->tau1, ADG16_D, &pf->A); advec_add(C, &pf->A, &crs->alpha1, &pf->A);
    advec_mul(C, &crs->delta1, &r, &t); advec_add(C, &pf->A, &t, &pf->A);
    adg16_msm2(Bp.c, crs->tau2, ADG16_D, &pf->B); advg2_add(&pf->B, &crs->beta2, &pf->B);
    { AdvG2 u; advg2_mul(&crs->delta2, &s, &u); advg2_add(&pf->B, &u, &pf->B); }
    adv_msm(C, Bp.c, crs->tau1, ADG16_D, &B1); advec_add(C, &B1, &crs->beta1, &B1);
    advec_mul(C, &crs->delta1, &s, &t); advec_add(C, &B1, &t, &B1);
    advec_inf(&pf->C);
    for (int k = 0; k < ADG16_V; k++) if (!adg16_pub[k]) { advec_mul(C, &crs->lk[k], &a[k], &t); advec_add(C, &pf->C, &t, &pf->C); }
    adv_msm(C, h.c, crs->ht, ADG16_D - ADG16_R, &t); advec_add(C, &pf->C, &t, &pf->C);
    advec_mul(C, &pf->A, &s, &t); advec_add(C, &pf->C, &t, &pf->C);
    advec_mul(C, &B1, &r, &t); advec_add(C, &pf->C, &t, &pf->C);
    advsc_mul(C, &r, &s, &rs); advec_mul(C, &crs->delta1, &rs, &t); advec_sub(C, &pf->C, &t, &pf->C);
    return ok;
}
/* pub[k] so e lido onde adg16_pub[k] = 1 */
static int adg16_verify(const AdG16Crs *crs, const AdvN *pub, const AdG16Proof *pf) {
    const AdvCurve *C = ADG16_F; AdvPt ic, t, na, nic, nc; AdvF12 f, g, one;
    if (!advec_on_curve(C, &pf->A) || !advec_on_curve(C, &pf->C) || !advg2_on_curve(&pf->B)) return 0;
    advec_inf(&ic);
    for (int k = 0; k < ADG16_V; k++) if (adg16_pub[k]) { advec_mul(C, &crs->ic[k], &pub[k], &t); advec_add(C, &ic, &t, &ic); }
    advec_neg(C, &crs->alpha1, &na); advec_neg(C, &ic, &nic); advec_neg(C, &pf->C, &nc);
    adv_miller(&pf->A, &pf->B, &f);
    adv_miller(&na, &crs->beta2, &g); advf12_mul(&f, &g, &f);
    adv_miller(&nic, &crs->gamma2, &g); advf12_mul(&f, &g, &f);
    adv_miller(&nc, &crs->delta2, &g); advf12_mul(&f, &g, &f);
    adv_final_exp(&f, &g); advf12_one(&one);
    return advf12_eq(&g, &one);
}

static void adv_snark_test(void) {
    adv_pairing_init();
    adv_t_group = "snark";
    static AdG16Qap q; static AdG16Crs crs; AdG16Toxic tx; AdG16Proof pf, pf2; AdvN a[ADG16_V], pub[ADG16_V], e; int ok;
    adg16_qap(&q);
    /* QAP do artigo: colunas de A (coeficientes de grau 0..3) e o quociente h para a testemunha [1, 3, 35, 9, 27, 30] */
    static const long long pubA[ADG16_V][4][2] = {
        { {-5,1}, {55,6}, {-5,1}, {5,6} }, { {8,1}, {-34,3}, {5,1}, {-2,3} }, { {0,1}, {0,1}, {0,1}, {0,1} },
        { {-6,1}, {19,2}, {-4,1}, {1,2} }, { {4,1}, {-7,1}, {7,2}, {-1,2} }, { {-1,1}, {11,6}, {-1,1}, {1,6} } };
    ok = 1;
    for (int k = 0; k < ADG16_V; k++) for (int i = 0; i < 4; i++) { adg16_frac(pubA[k][i][0], pubA[k][i][1], &e); if (!advn_eq(&e, &q.u[k].c[i])) ok = 0; }
    adv_check(ok, "QAP: the A polynomials equal the published ones (-5 + 55/6 x - 5 x^2 + 5/6 x^3, ...)");
    static const long long sol[ADG16_V] = { 1, 3, 35, 9, 27, 30 };
    for (int k = 0; k < ADG16_V; k++) adg16_int(sol[k], &a[k]);
    {
        AdG16Poly h, Ap, Bp, Cp; AdvN h0, h1, h2;
        ok = adg16_h(&q, a, &h, &Ap, &Bp, &Cp);
        adg16_frac(-11, 3, &h0); adg16_frac(307, 18, &h1); adg16_frac(-31, 9, &h2);
        adv_check(ok && advn_eq(&h.c[0], &h0) && advn_eq(&h.c[1], &h1) && advn_eq(&h.c[2], &h2) && advn_iszero(&h.c[3]),
                  "QAP: t(x) = (x-1)(x-2)(x-3)(x-4) divides A B - C, quotient h = -11/3 + 307/18 x - 31/9 x^2 (published)");
        AdvN bad[ADG16_V]; memcpy(bad, a, sizeof bad); adg16_int(4, &bad[1]);
        adv_check(!adg16_h(&q, bad, &h, &Ap, &Bp, &Cp), "QAP: a witness with x = 4 leaves a remainder (no h exists)");
    }
    adg16_setup(&q, &crs, &tx);
    adv_check(adg16_prove(&q, &crs, a, 0, &pf), "Groth16: the prover builds a proof from the CRS alone");
    memset(pub, 0, sizeof pub); adg16_int(1, &pub[0]); adg16_int(35, &pub[2]);
    adv_check(adg16_verify(&crs, pub, &pf), "Groth16: proof of x^3 + x + 5 = 35 verifies (2 G1 + 1 G2 elements, 4 Miller loops)");
    adg16_int(36, &pub[2]);
    adv_check(!adg16_verify(&crs, pub, &pf), "Groth16: the same proof fails for the public output 36");
    adg16_int(35, &pub[2]);
    adg16_prove(&q, &crs, a, 0, &pf2);
    adv_check(adg16_verify(&crs, pub, &pf2) && !advec_eq(ADG16_F, &pf.A, &pf2.A), "Groth16: proofs are randomized (r, s) and both verify");
    {
        AdvN bad[ADG16_V]; memcpy(bad, a, sizeof bad); adg16_int(4, &bad[1]);
        adg16_prove(&q, &crs, bad, 1, &pf2);
        adv_check(!adg16_verify(&crs, pub, &pf2), "Groth16: a proof forced from a false witness is rejected");
    }
    pf2 = pf; advec_add(ADG16_F, &pf2.C, &adv_bls1.g, &pf2.C);
    adv_check(!adg16_verify(&crs, pub, &pf2), "Groth16: a tampered C is rejected");
    /* quem guardou o lixo toxico forja: A = a G, B = b G2, C = (ab - alfa beta - soma pub) / delta */
    {
        const AdvCurve *C = ADG16_F; AdvN fa, fb, t, u, ui, vi, wi, s; AdG16Proof fk;
        adg16_int(36, &pub[2]);
        advsc_rand(C, &fa); advsc_rand(C, &fb);
        advsc_mul(C, &fa, &fb, &t); advsc_mul(C, &tx.alpha, &tx.beta, &u); advsc_sub(C, &t, &u, &t);
        advn_zero(&s);
        for (int k = 0; k < ADG16_V; k++) if (adg16_pub[k]) {
            adg16_peval(&q.u[k], &tx.tau, &ui); adg16_peval(&q.v[k], &tx.tau, &vi); adg16_peval(&q.w[k], &tx.tau, &wi);
            advsc_mul(C, &tx.beta, &ui, &u); advsc_mul(C, &tx.alpha, &vi, &vi); advsc_add(C, &u, &vi, &u); advsc_add(C, &u, &wi, &u);
            advsc_mul(C, &u, &pub[k], &u); advsc_add(C, &s, &u, &s);
        }
        advsc_sub(C, &t, &s, &t); advsc_inv(C, &tx.delta, &u); advsc_mul(C, &t, &u, &t);
        advec_gmul(C, &fa, &fk.A); advg2_mul(&adv_g2_gen, &fb, &fk.B); advec_gmul(C, &t, &fk.C);
        adv_check(adg16_verify(&crs, pub, &fk), "Groth16: whoever kept the setup trapdoor forges a proof for out = 36 (why ceremonies matter)");
    }
}
