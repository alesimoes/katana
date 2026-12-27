/* advcrypto/adv_dkg.c: geracao distribuida de chave (DKG de Pedersen, como no artigo do FROST) e renovacao proativa das partes.
 *   Ninguem conhece a chave privada do grupo em momento algum: cada participante sorteia o proprio polinomio de grau t-1,
 *   publica os compromissos de Feldman dos coeficientes com uma prova de Schnorr de que conhece o termo livre (isso impede o
 *   ataque de chave forjada, em que o ultimo a falar escolhe a chave do grupo), e manda a cada outro a avaliacao do polinomio
 *   no indice dele. A parte final de cada um e a soma do que recebeu; a chave do grupo e a soma dos termos livres publicados.
 *   As partes saem prontas para o FROST de adv_sig.c (RFC 9591, P-256).
 *   Renovacao proativa: todos repartem o zero; as partes mudam, a chave do grupo nao, e partes antigas misturadas com novas
 *   deixam de servir.
 * AVISO: codigo de estudo, nao auditado, nao de tempo constante. Roda todos os participantes no mesmo processo (os canais
 * privados e o broadcast confiavel que o protocolo exige sao so arrays aqui); a queixa contra quem mandou parte errada e
 * apenas detectada e atribuida, sem a rodada de resolucao. */

#define ADDKG_MAX 8
typedef struct {
    int n, t;
    AdvN coef[ADDKG_MAX][ADV_MAXDEG];          /* polinomio secreto de cada participante */
    AdvPt com[ADDKG_MAX][ADV_MAXDEG];          /* compromissos publicos phi_ij = a_ij G */
    AdvSchnorrProof pok[ADDKG_MAX];            /* prova de conhecimento de a_i0 */
    AdvN sent[ADDKG_MAX][ADDKG_MAX];           /* sent[i][l] = f_i(l+1), canal privado de i para l */
} AdDkg;

static void addkg_ctx(int i, char *ctx, size_t cap) { snprintf(ctx, cap, "katana-adv/frost-dkg/participant-%d", i + 1); }
/* rodada 1 do participante i */
static void addkg_round1(AdDkg *d, int i) {
    const AdvCurve *C = &adv_p256; char ctx[64];
    for (int k = 0; k < d->t; k++) advsc_rand(C, &d->coef[i][k]);
    adv_feldman_commit(C, d->coef[i], d->t, d->com[i]);
    addkg_ctx(i, ctx, sizeof ctx);
    adv_zk_schnorr_prove(C, &C->g, &d->coef[i][0], ctx, &d->pok[i]);
}
/* todos conferem a prova de cada um; devolve o indice do primeiro que falha ou -1 */
static int addkg_check_pok(const AdDkg *d) {
    const AdvCurve *C = &adv_p256; char ctx[64];
    for (int i = 0; i < d->n; i++) { addkg_ctx(i, ctx, sizeof ctx); if (!adv_zk_schnorr_verify(C, &C->g, &d->com[i][0], ctx, &d->pok[i])) return i; }
    return -1;
}
/* rodada 2: i avalia o seu polinomio no indice de cada um */
static void addkg_round2(AdDkg *d, int i) {
    AdvN x;
    for (int l = 0; l < d->n; l++) { advn_u64(&x, (uint64_t)l + 1); adv_poly_eval(&adv_p256, d->coef[i], d->t, &x, &d->sent[i][l]); }
}
/* o participante l confere o que recebeu e soma; devolve -1 ou o indice de quem mandou parte errada */
static int addkg_finish(const AdDkg *d, int l, AdvN *share) {
    const AdvCurve *C = &adv_p256;
    advn_zero(share);
    for (int i = 0; i < d->n; i++) {
        if (!adv_feldman_verify(C, d->com[i], d->t, (uint64_t)l + 1, &d->sent[i][l])) return i;
        advsc_add(C, share, &d->sent[i][l], share);
    }
    return -1;
}
static void addkg_group_key(const AdDkg *d, AdvPt *Y) {
    advec_inf(Y);
    for (int i = 0; i < d->n; i++) advec_add(&adv_p256, Y, &d->com[i][0], Y);
}
/* parte publica de verificacao do participante l, so com dados publicos: soma de sum_k (l+1)^k phi_ik */
static void addkg_public_share(const AdDkg *d, int l, AdvPt *Yl) {
    const AdvCurve *C = &adv_p256; AdvN x, pw; AdvPt t;
    advec_inf(Yl); advn_u64(&x, (uint64_t)l + 1);
    for (int i = 0; i < d->n; i++) { advn_u64(&pw, 1); for (int k = 0; k < d->t; k++) { advec_mul(C, &d->com[i][k], &pw, &t); advec_add(C, Yl, &t, Yl); advsc_mul(C, &pw, &x, &pw); } }
}
/* FROST com as partes do DKG: signatarios ids (1-based) */
static int addkg_frost_run(const AdvN *shares, const uint64_t *ids, int m, const AdvPt *PK, const char *msg) {
    const AdvCurve *C = &adv_p256; AdvN d[ADV_MS_MAX], e[ADV_MS_MAX], z[ADV_MS_MAX], zz; AdvPt R; AdvFrostCommit cl[ADV_MS_MAX]; uint8_t rnd[32];
    for (int i = 0; i < m; i++) {
        adv_random(rnd, 32); adv_frost_nonce(rnd, &shares[ids[i] - 1], &d[i]);
        adv_random(rnd, 32); adv_frost_nonce(rnd, &shares[ids[i] - 1], &e[i]);
        cl[i].id = ids[i]; advec_gmul(C, &d[i], &cl[i].D); advec_gmul(C, &e[i], &cl[i].E);
    }
    for (int i = 0; i < m; i++) adv_frost_sign(&shares[ids[i] - 1], &d[i], &e[i], PK, cl, m, i, (const uint8_t *)msg, strlen(msg), &z[i]);
    adv_frost_aggregate(PK, cl, m, (const uint8_t *)msg, strlen(msg), z, &R, &zz);
    return adv_frost_verify(PK, (const uint8_t *)msg, strlen(msg), &R, &zz);
}

static void adv_dkg_test(void) {
    adv_curves_init();
    adv_t_group = "dkg";
    const AdvCurve *C = &adv_p256;
    static AdDkg d; AdvN share[ADDKG_MAX], secret, rec, t; AdvPt Y, Yl, P; int ok;
    d.n = 5; d.t = 3;
    for (int i = 0; i < d.n; i++) addkg_round1(&d, i);
    adv_check(addkg_check_pok(&d) < 0, "DKG round 1: every proof of knowledge of the constant term verifies");
    for (int i = 0; i < d.n; i++) addkg_round2(&d, i);
    ok = 1;
    for (int l = 0; l < d.n; l++) if (addkg_finish(&d, l, &share[l]) >= 0) ok = 0;
    adv_check(ok, "DKG round 2: every received share matches the sender's Feldman commitments");
    addkg_group_key(&d, &Y);
    ok = 1;
    for (int l = 0; l < d.n; l++) { addkg_public_share(&d, l, &Yl); advec_gmul(C, &share[l], &P); if (!advec_eq(C, &P, &Yl)) ok = 0; }
    adv_check(ok, "each final share s_l satisfies s_l G = verification share computed from public data");
    /* o segredo do grupo (so o teste o conhece, somando os termos livres) e o que as partes interpolam */
    advn_zero(&secret);
    for (int i = 0; i < d.n; i++) advsc_add(C, &secret, &d.coef[i][0], &secret);
    advec_gmul(C, &secret, &P);
    adv_check(advec_eq(C, &P, &Y), "group key = sum of the published constant terms = (sum of secrets) G");
    { uint64_t ids[3] = { 1, 3, 5 }; AdvN sh[3] = { share[0], share[2], share[4] }; adv_shamir_join(C, ids, sh, 3, &rec); }
    adv_check(advn_eq(&rec, &secret), "any 3 of the 5 DKG shares interpolate to the group secret");
    { uint64_t ids[2] = { 2, 4 }; AdvN sh[2] = { share[1], share[3] }; adv_shamir_join(C, ids, sh, 2, &rec); }
    adv_check(!advn_eq(&rec, &secret), "2 shares interpolate to something else (threshold 3)");
    { uint64_t ids[3] = { 2, 4, 5 }; adv_check(addkg_frost_run(share, ids, 3, &Y, "epoch 41"), "FROST signs with DKG shares (3 of 5) and verifies under the DKG group key"); }
    { uint64_t ids[2] = { 1, 2 }; adv_check(!addkg_frost_run(share, ids, 2, &Y, "epoch 41"), "FROST with only 2 DKG shares fails"); }
    /* participante 2 manda parte errada para o 4: detectado e atribuido */
    { AdvN one; advn_u64(&one, 1); advsc_add(C, &d.sent[1][3], &one, &t); d.sent[1][3] = t; }
    adv_check(addkg_finish(&d, 3, &rec) == 1, "a wrong share is detected by its receiver and blamed on its sender");
    /* ataque de chave forjada: o ultimo publica phi_50 = T - soma dos outros, sem conhecer o logaritmo */
    {
        static AdDkg r; AdvN tt; AdvPt T, s;
        r = d; advsc_rand(C, &tt); advec_gmul(C, &tt, &T); advec_inf(&s);
        for (int i = 0; i < 4; i++) advec_add(C, &s, &r.com[i][0], &s);
        advec_sub(C, &T, &s, &r.com[4][0]);
        addkg_group_key(&r, &P);
        adv_check(advec_eq(C, &P, &T) && addkg_check_pok(&r) == 4, "rogue-key attempt: the forced group key is caught by the missing proof of knowledge");
    }
    /* renovacao proativa: todos repartem zero */
    {
        static AdDkg z; AdvN nsh[ADDKG_MAX]; AdvPt Z;
        z.n = d.n; z.t = d.t;
        for (int i = 0; i < z.n; i++) { addkg_round1(&z, i); advn_zero(&z.coef[i][0]); adv_feldman_commit(C, z.coef[i], z.t, z.com[i]); addkg_round2(&z, i); }
        addkg_group_key(&z, &Z);
        ok = advec_isinf(&Z);
        /* as partes velhas de d ja foram alteradas no teste de culpa; refaz a de 4 */
        addkg_round2(&d, 1); addkg_finish(&d, 3, &share[3]);
        for (int l = 0; l < d.n; l++) { if (addkg_finish(&z, l, &t) >= 0) ok = 0; advsc_add(C, &share[l], &t, &nsh[l]); }
        adv_check(ok, "refresh: every participant shares zero (commitment to the constant term is the point at infinity)");
        { uint64_t ids[3] = { 1, 2, 3 }; adv_check(addkg_frost_run(nsh, ids, 3, &Y, "epoch 42"), "refreshed shares still sign under the same group key"); }
        { uint64_t ids[3] = { 1, 2, 3 }; AdvN mix[3] = { share[0], nsh[1], nsh[2] }; adv_shamir_join(C, ids, mix, 3, &rec); }
        adv_check(!advn_eq(&rec, &secret), "an old share mixed with refreshed ones no longer reconstructs the secret");
    }
}
