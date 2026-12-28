/* advcrypto/adv_h2c_bls.c: hash para a curva BLS12-381 G1 pela suite padronizada BLS12381G1_XMD:SHA-256_SSWU_RO_ (RFC 9380).
 *   expand_message_xmd -> dois elementos do corpo -> SSWU simplificado na curva isogena E' (A'B' != 0) -> mapa de isogenia de
 *   grau 11 de volta para E: y^2 = x^3 + 4 -> soma dos dois pontos -> limpeza do cofator por h_eff = 1 - z.
 *   Com isso, as assinaturas BLS com assinatura em G1 (variante "min-sig") passam a usar o hash interoperavel; o hash por
 *   tentativa e incremento de adv_pairing.c continua la como exemplo didatico.
 *   Conferido com os vetores da RFC 9380 J.9.1 (u, Q0 e P de cada mensagem).
 * AVISO: codigo de estudo, nao auditado e nao de tempo constante (a raiz quadrada e o SSWU ramificam no dado). */

#include "adv_h2c_bls_consts.inc"

static AdvCurve adh2b_iso;                         /* E': y^2 = x^3 + A'x + B' sobre o mesmo corpo */
static AdvN adh2b_k[4][16], adh2b_heff;            /* coeficientes da isogenia (Montgomery) e h_eff */
static const int adh2b_len[4] = { 12, 10, 16, 15 };
static int adh2b_ready;
static void adh2b_init(void) {
    if (adh2b_ready) return;
    adv_pairing_init();
    advec_setup(&adh2b_iso,
        "1a0111ea397fe69a4b1ba7b6434bacd764774b84f38512bf6730d2a0f6b0f6241eabfffeb153ffffb9feffffffffaaab",
        "73eda753299d7d483339d80809a1d80553bda402fffe5bfeffffffff00000001",
        "144698a3b8e9433d693a02c96d4982b0ea985383ee66a8d8e8981aefd881ac98936f8da0e0f97f5cf428082d584c1d",
        "12e2908d11688030018b12e8753eee3b2016c1f0f24f4070a0b9c14fcef35ef55a23215a316ceaa5d1cc48e98e172be0",
        "0", "0", 48, 32);
    const char *const *tab[4] = { adh2b_k1, adh2b_k2, adh2b_k3, adh2b_k4 };
    for (int j = 0; j < 4; j++) for (int i = 0; i < adh2b_len[j]; i++) { AdvN t = advn_hex(tab[j][i]); advmod_to(ADV_BF, &t, &adh2b_k[j][i]); }
    adh2b_heff = advn_hex("d201000000010001");
    adh2b_ready = 1;
}
/* Horner: soma de k[i] x^i (i < n), com coeficiente lider 1 implicito em x^n se monic */
static void adh2b_horner(const AdvN *k, int n, int monic, const AdvN *x, AdvN *r) {
    const AdvMod *F = ADV_BF; AdvN acc;
    if (monic) acc = F->one; else { acc = k[n - 1]; n--; }
    for (int i = n - 1; i >= 0; i--) { adv_mm(F, &acc, x, &acc); advmod_add(F, &acc, &k[i], &acc); }
    *r = acc;
}
/* mapa de isogenia E' -> E; P' afim (Z = 1, Montgomery) */
static void adh2b_iso_map(const AdvPt *Pp, AdvPt *P) {
    const AdvMod *F = ADV_BF; AdvN xn, xd, yn, yd, t;
    adh2b_horner(adh2b_k[0], 12, 0, &Pp->X, &xn); adh2b_horner(adh2b_k[1], 10, 1, &Pp->X, &xd);
    adh2b_horner(adh2b_k[2], 16, 0, &Pp->X, &yn); adh2b_horner(adh2b_k[3], 15, 1, &Pp->X, &yd);
    if (advn_iszero(&xd) || advn_iszero(&yd)) { advec_inf(P); return; }         /* caso excepcional: identidade */
    advmod_minv(F, &xd, &t); adv_mm(F, &xn, &t, &P->X);
    advmod_minv(F, &yd, &t); adv_mm(F, &yn, &t, &t); adv_mm(F, &Pp->Y, &t, &P->Y);
    P->Z = F->one;
}
static void adh2b_map_to_curve(const AdvN *u, AdvPt *Q) { AdvPt Pp; adv_sswu(&adh2b_iso, u, 11, &Pp); adh2b_iso_map(&Pp, Q); }
/* hash_to_curve da suite; opcionalmente devolve u[0..1] e Q0 para conferir passos intermediarios */
static void adh2b_hash_to_g1(const uint8_t *msg, size_t mn, const char *dst, AdvPt *P, AdvN *u_out, AdvPt *q0_out) {
    AdvN u[2]; AdvPt Q0, Q1, R;
    adh2b_init();
    adv_hash_to_field(msg, mn, dst, &ADV_BF->m, 2, u);
    adh2b_map_to_curve(&u[0], &Q0); adh2b_map_to_curve(&u[1], &Q1);
    advec_add(&adv_bls1, &Q0, &Q1, &R);
    advec_mul(&adv_bls1, &R, &adh2b_heff, P);
    if (u_out) { u_out[0] = u[0]; u_out[1] = u[1]; }
    if (q0_out) *q0_out = Q0;
}

/* BLS com assinatura em G1 e o hash da RFC 9380 (esquema basico, DST da suite NUL) */
#define ADH2B_SIG_DST "BLS_SIG_BLS12381G1_XMD:SHA-256_SSWU_RO_NUL_"
static void adh2b_bls_sign(const AdvN *sk, const void *msg, size_t n, AdvPt *sig) {
    AdvPt H; adh2b_hash_to_g1((const uint8_t *)msg, n, ADH2B_SIG_DST, &H, NULL, NULL); advec_mul(&adv_bls1, &H, sk, sig);
}
static int adh2b_bls_verify(const AdvG2 *pk, const void *msg, size_t n, const AdvPt *sig) {
    AdvPt H;
    if (pk->inf || advec_isinf(sig) || !advec_on_curve(&adv_bls1, sig)) return 0;
    adh2b_hash_to_g1((const uint8_t *)msg, n, ADH2B_SIG_DST, &H, NULL, NULL);
    return adv_pairing_eq(sig, &adv_g2_gen, &H, pk);
}

static void adv_h2c_bls_test(void) {
    adh2b_init();
    adv_t_group = "h2c-bls";
    const char *dst = "QUUX-V01-CS02-with-BLS12381G1_XMD:SHA-256_SSWU_RO_";
    int n = (int)(sizeof adh2b_vec / sizeof *adh2b_vec), okp = 1, oksub = 1;
    for (int i = 0; i < n; i++) {
        const AdH2bVec *v = &adh2b_vec[i]; AdvPt P, Q0, T; AdvN u[2], x, y, ex, ey;
        adh2b_hash_to_g1((const uint8_t *)v->msg, strlen(v->msg), dst, &P, u, &Q0);
        if (i == 0) {
            ex = advn_hex(v->u0); ey = advn_hex(v->u1);
            adv_check(advn_eq(&u[0], &ex) && advn_eq(&u[1], &ey), "hash_to_field u[0], u[1] (RFC 9380 J.9.1, empty message)");
            advec_get_affine(&adv_bls1, &Q0, &x, &y); ex = advn_hex(v->q0x); ey = advn_hex(v->q0y);
            adv_check(advn_eq(&x, &ex) && advn_eq(&y, &ey), "SSWU + 11-isogeny: Q0 = map_to_curve(u[0]) (RFC 9380 J.9.1)");
        }
        advec_get_affine(&adv_bls1, &P, &x, &y); ex = advn_hex(v->px); ey = advn_hex(v->py);
        if (!advn_eq(&x, &ex) || !advn_eq(&y, &ey)) { okp = 0; printf("  h2c vector %d differs\n", i); }
        advec_mul(&adv_bls1, &P, &adv_bls1.q.m, &T);
        if (!advec_isinf(&T)) oksub = 0;
    }
    char nm[96]; snprintf(nm, sizeof nm, "hash_to_curve BLS12381G1_XMD:SHA-256_SSWU_RO_ equals all %d RFC 9380 J.9.1 vectors", n);
    adv_check(okp, nm);
    adv_check(oksub, "every hashed point lies in the order-r subgroup");
    /* assinatura BLS com o hash padronizado */
    AdvN sk; AdvG2 pk; AdvPt sig;
    adv_bls_keygen(&sk, &pk);
    adh2b_bls_sign(&sk, "slot 77", 7, &sig);
    adv_check(adh2b_bls_verify(&pk, "slot 77", 7, &sig) && !adh2b_bls_verify(&pk, "slot 78", 7, &sig), "BLS (min-sig) with the RFC 9380 hash signs and verifies");
}
