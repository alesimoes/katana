/* advcrypto/adv_mpc.c: computacao multipartidaria e funcao pseudoaleatoria cega.
 *   Partes aditivas com multiplicacao por tripla de Beaver (3 participantes, distribuidor confiavel das triplas),
 *   transferencia cega 1-de-2 (Chou-Orlandi), porta AND embaralhada de Yao entregue com a transferencia cega, e
 *   OPRF (RFC 9497, suite P256-SHA256, modo OPRF, com o vetor publico).
 * AVISO: codigo de estudo, nao auditado. Tudo aqui supoe participantes que seguem o protocolo (semi-honestos);
 * nao ha verificacao contra participante malicioso (sem MACs nas partes, sem prova na transferencia cega). */

/* ---- partes aditivas mod q: x = x_0 + x_1 + x_2 ---- */
#define ADV_MPC_N 3
static void adv_mpc_share(const AdvCurve *C, const AdvN *x, AdvN *sh) {
    AdvN acc; advn_zero(&acc);
    for (int i = 1; i < ADV_MPC_N; i++) { advn_rand_below(&sh[i], &C->q.m); advsc_add(C, &acc, &sh[i], &acc); }
    advsc_sub(C, x, &acc, &sh[0]);
}
static void adv_mpc_open(const AdvCurve *C, const AdvN *sh, AdvN *x) {
    advn_zero(x);
    for (int i = 0; i < ADV_MPC_N; i++) advsc_add(C, x, &sh[i], x);
}
/* tripla de Beaver: partes de a, b e c = a*b (aqui vinda de um distribuidor) */
typedef struct { AdvN a[ADV_MPC_N], b[ADV_MPC_N], c[ADV_MPC_N]; } AdvBeaver;
static void adv_beaver_deal(const AdvCurve *C, AdvBeaver *t) {
    AdvN a, b, c;
    advn_rand_below(&a, &C->q.m); advn_rand_below(&b, &C->q.m); advsc_mul(C, &a, &b, &c);
    adv_mpc_share(C, &a, t->a); adv_mpc_share(C, &b, t->b); adv_mpc_share(C, &c, t->c);
}
/* z = x*y: abrem d = x - a e e = y - b (nao revelam nada: a e b sao mascaras de uso unico) e cada um calcula
 * z_i = c_i + d*b_i + e*a_i; um deles soma d*e */
static void adv_mpc_mul(const AdvCurve *C, const AdvN *x, const AdvN *y, const AdvBeaver *t, AdvN *z) {
    AdvN ds[ADV_MPC_N], es[ADV_MPC_N], d, e, u;
    for (int i = 0; i < ADV_MPC_N; i++) { advsc_sub(C, &x[i], &t->a[i], &ds[i]); advsc_sub(C, &y[i], &t->b[i], &es[i]); }
    adv_mpc_open(C, ds, &d); adv_mpc_open(C, es, &e);
    for (int i = 0; i < ADV_MPC_N; i++) {
        advsc_mul(C, &d, &t->b[i], &u); advsc_add(C, &t->c[i], &u, &z[i]);
        advsc_mul(C, &e, &t->a[i], &u); advsc_add(C, &z[i], &u, &z[i]);
    }
    advsc_mul(C, &d, &e, &u); advsc_add(C, &z[0], &u, &z[0]);
}

/* ---- transferencia cega 1-de-2 (Chou-Orlandi 2015): o receptor leva uma de duas mensagens; o remetente nao
 * sabe qual, o receptor nao aprende a outra ---- */
typedef struct { AdvN a; AdvPt A; } AdvOtSender;
typedef struct { AdvN b; AdvPt B; int choice; uint8_t key[32]; } AdvOtReceiver;
static void adv_ot_key(const AdvPt *P, uint8_t key[32]) { uint8_t e[33]; advec_encode(&adv_p256, P, e); adv_sha256(e, 33, key); }
static void adv_ot_sender_init(AdvOtSender *s) { advsc_rand(&adv_p256, &s->a); advec_gmul(&adv_p256, &s->a, &s->A); }
static void adv_ot_receiver(AdvOtReceiver *r, const AdvPt *A, int choice) {
    const AdvCurve *C = &adv_p256; AdvPt t;
    r->choice = choice; advsc_rand(C, &r->b); advec_gmul(C, &r->b, &r->B);
    if (choice) advec_add(C, &r->B, A, &r->B);            /* B = bG + c*A */
    advec_mul(C, A, &r->b, &t); adv_ot_key(&t, r->key);    /* chave do receptor: H(b*A) */
}
/* o remetente cifra as duas mensagens (ate 32 bytes) com k0 = H(a*B) e k1 = H(a*(B - A)) */
static void adv_ot_send(const AdvOtSender *s, const AdvPt *B, const uint8_t *m0, const uint8_t *m1, int len, uint8_t *c0, uint8_t *c1) {
    const AdvCurve *C = &adv_p256; AdvPt t, u; uint8_t k0[32], k1[32];
    advec_mul(C, B, &s->a, &t); adv_ot_key(&t, k0);
    advec_sub(C, B, &s->A, &u); advec_mul(C, &u, &s->a, &t); adv_ot_key(&t, k1);
    for (int i = 0; i < len; i++) { c0[i] = m0[i] ^ k0[i]; c1[i] = m1[i] ^ k1[i]; }
}
static void adv_ot_recv(const AdvOtReceiver *r, const uint8_t *c0, const uint8_t *c1, int len, uint8_t *m) {
    const uint8_t *c = r->choice ? c1 : c0;
    for (int i = 0; i < len; i++) m[i] = c[i] ^ r->key[i];
}

/* ---- porta AND embaralhada (Yao): rotulos de 16 bytes por valor de fio, tabela de 4 linhas, bit de selecao ---- */
typedef struct { uint8_t la[2][16], lb[2][16], lo[2][16], table[4][16]; } AdvGarbled;
static void adv_garble_h(const uint8_t *ka, const uint8_t *kb, uint8_t out[16]) {
    uint8_t in[32], d[32]; memcpy(in, ka, 16); memcpy(in + 16, kb, 16); adv_sha256(in, 32, d); memcpy(out, d, 16);
}
static void adv_garble_and(AdvGarbled *g) {
    uint8_t pa, pb, h[16];
    adv_random(g->la, sizeof g->la); adv_random(g->lb, sizeof g->lb); adv_random(g->lo, sizeof g->lo);
    adv_random(&pa, 1); adv_random(&pb, 1); pa &= 1; pb &= 1;
    /* bit de selecao no ultimo byte do rotulo: valor XOR permutacao aleatoria (nao revela o valor) */
    for (int v = 0; v < 2; v++) { g->la[v][15] = (uint8_t)((g->la[v][15] & 0xfe) | (v ^ pa)); g->lb[v][15] = (uint8_t)((g->lb[v][15] & 0xfe) | (v ^ pb)); }
    for (int va = 0; va < 2; va++) for (int vb = 0; vb < 2; vb++) {
        int row = (va ^ pa) * 2 + (vb ^ pb);
        adv_garble_h(g->la[va], g->lb[vb], h);
        for (int i = 0; i < 16; i++) g->table[row][i] = h[i] ^ g->lo[va & vb][i];
    }
}
/* quem avalia tem um rotulo por fio de entrada e a tabela; sai com o rotulo da saida, sem saber os valores */
static void adv_garble_eval(const uint8_t table[4][16], const uint8_t *ka, const uint8_t *kb, uint8_t out[16]) {
    uint8_t h[16]; int row = (ka[15] & 1) * 2 + (kb[15] & 1);
    adv_garble_h(ka, kb, h);
    for (int i = 0; i < 16; i++) out[i] = h[i] ^ table[row][i];
}
/* AND de dois participantes: Alice embaralha e manda o rotulo do bit dela; Bob busca o rotulo do bit dele por
 * transferencia cega, avalia, e a saida e decodificada */
static int adv_yao_and(int alice_bit, int bob_bit) {
    AdvGarbled g; AdvOtSender s; AdvOtReceiver r; uint8_t c0[16], c1[16], kb[16], out[16];
    adv_garble_and(&g);
    adv_ot_sender_init(&s); adv_ot_receiver(&r, &s.A, bob_bit);
    adv_ot_send(&s, &r.B, g.lb[0], g.lb[1], 16, c0, c1); adv_ot_recv(&r, c0, c1, 16, kb);
    adv_garble_eval(g.table, g.la[alice_bit], kb, out);
    if (memcmp(out, g.lo[1], 16) == 0) return 1;
    if (memcmp(out, g.lo[0], 16) == 0) return 0;
    return -1;
}

/* ---- OPRF (RFC 9497), P256-SHA256, modo base: o cliente obtem F(k, entrada) sem o servidor ver a entrada ---- */
#define ADV_OPRF_CTX "OPRFV1-\x00-P256-SHA256"
#define ADV_OPRF_CTX_LEN 20
static void adv_oprf_hash_to_group(const uint8_t *in, size_t n, AdvPt *P) {
    /* o DST tem um byte zero no meio (o modo): monta a mao e usa a forma com tamanho explicito */
    uint8_t dst[40], buf[96]; AdvN u[2]; AdvPt q0, q1; size_t dn = 12 + ADV_OPRF_CTX_LEN;
    memcpy(dst, "HashToGroup-", 12); memcpy(dst + 12, ADV_OPRF_CTX, ADV_OPRF_CTX_LEN);
    adv_expand_xmd(in, n, dst, dn, buf, 96);
    for (int i = 0; i < 2; i++) advn_bytes_mod(&u[i], buf + 48 * i, 48, &adv_p256.p.m);
    adv_sswu(&adv_p256, &u[0], -10, &q0); adv_sswu(&adv_p256, &u[1], -10, &q1); advec_add(&adv_p256, &q0, &q1, P);
}
static void adv_oprf_blind(const uint8_t *in, size_t n, const AdvN *blind, AdvPt *blinded) {
    AdvPt P; adv_oprf_hash_to_group(in, n, &P); advec_mul(&adv_p256, &P, blind, blinded);
}
static void adv_oprf_evaluate(const AdvN *sk, const AdvPt *blinded, AdvPt *evaluated) { advec_mul(&adv_p256, blinded, sk, evaluated); }
static void adv_oprf_finalize(const uint8_t *in, size_t n, const AdvN *blind, const AdvPt *evaluated, uint8_t out[32]) {
    const AdvCurve *C = &adv_p256; AdvN bi; AdvPt N; uint8_t enc[33], l1[2] = { (uint8_t)(n >> 8), (uint8_t)n }, l2[2] = { 0, 33 }; AdvSha256 s;
    advsc_inv(C, blind, &bi); advec_mul(C, evaluated, &bi, &N); advec_encode(C, &N, enc);
    adv_sha256_init(&s); adv_sha256_update(&s, l1, 2); adv_sha256_update(&s, in, n); adv_sha256_update(&s, l2, 2); adv_sha256_update(&s, enc, 33);
    adv_sha256_update(&s, "Finalize", 8); adv_sha256_final(&s, out);
}

static void adv_mpc_test(void) {
    adv_curves_init();
    adv_t_group = "mpc";
    const AdvCurve *C = &adv_p256; AdvN x, y, w, xs[3], ys[3], ws[3], zs[3], z, want; AdvBeaver tr;
    advsc_rand(C, &x); advsc_rand(C, &y); advsc_rand(C, &w);
    adv_mpc_share(C, &x, xs); adv_mpc_share(C, &y, ys); adv_mpc_share(C, &w, ws);
    adv_mpc_open(C, xs, &z);
    adv_check(advn_eq(&z, &x) && !advn_eq(&xs[0], &x), "additive shares open to the secret; one share is not the secret");
    adv_beaver_deal(C, &tr); adv_mpc_mul(C, xs, ys, &tr, zs);
    for (int i = 0; i < 3; i++) advsc_add(C, &zs[i], &ws[i], &zs[i]);
    adv_mpc_open(C, zs, &z); advsc_mul(C, &x, &y, &want); advsc_add(C, &want, &w, &want);
    adv_check(advn_eq(&z, &want), "3-party computation of x*y + w with a Beaver triple");
    /* transferencia cega */
    AdvOtSender s; AdvOtReceiver r; uint8_t m0[16] = "left  message..", m1[16] = "right message..", c0[16], c1[16], got[16];
    int ok = 1;
    for (int ch = 0; ch < 2; ch++) {
        adv_ot_sender_init(&s); adv_ot_receiver(&r, &s.A, ch); adv_ot_send(&s, &r.B, m0, m1, 16, c0, c1); adv_ot_recv(&r, c0, c1, 16, got);
        ok &= memcmp(got, ch ? m1 : m0, 16) == 0;
        r.choice ^= 1; adv_ot_recv(&r, c0, c1, 16, got);       /* com a chave que tem, a outra mensagem nao abre */
        ok &= memcmp(got, ch ? m0 : m1, 16) != 0;
    }
    adv_check(ok, "1-of-2 oblivious transfer: receiver gets its choice and not the other message");
    ok = 1;
    for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) ok &= adv_yao_and(a, b) == (a & b);
    adv_check(ok, "Yao garbled AND gate with oblivious transfer, all four inputs");
    /* OPRF: RFC 9497 A.3.1.1 */
    AdvN sk = advn_hex("159749d750713afe245d2d39ccfaae8381c53ce92d098a9375ee70739c7ac0bf");
    AdvN blind = advn_hex("3338fa65ec36e0290022b48eb562889d89dbfa691d1cde91517fa222ed7ad364");
    uint8_t in[1] = { 0 }, enc[33], out[32], out2[32]; AdvPt be, ev;
    adv_oprf_blind(in, 1, &blind, &be); advec_encode(C, &be, enc);
    adv_check(adv_eqhex(enc, 33, "03723a1e5c09b8b9c18d1dcbca29e8007e95f14f4732d9346d490ffc195110368d"), "OPRF blinded element (RFC 9497 A.3.1.1)");
    adv_oprf_evaluate(&sk, &be, &ev); advec_encode(C, &ev, enc);
    adv_check(adv_eqhex(enc, 33, "030de02ffec47a1fd53efcdd1c6faf5bdc270912b8749e783c7ca75bb412958832"), "OPRF evaluation element (RFC 9497 A.3.1.1)");
    adv_oprf_finalize(in, 1, &blind, &ev, out);
    adv_check(adv_eqhex(out, 32, "a0b34de5fa4c5b6da07e72af73cc507cceeb48981b97b7285fc375345fe495dd"), "OPRF output (RFC 9497 A.3.1.1)");
    /* outro fator de cegamento da a mesma saida: a saida so depende da chave e da entrada */
    advsc_rand(C, &blind); adv_oprf_blind(in, 1, &blind, &be); adv_oprf_evaluate(&sk, &be, &ev); adv_oprf_finalize(in, 1, &blind, &ev, out2);
    adv_check(memcmp(out, out2, 32) == 0, "OPRF output does not depend on the blind");
}
