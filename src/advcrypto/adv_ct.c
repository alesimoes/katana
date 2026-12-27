/* advcrypto/adv_ct.c: tecnicas de implementacao em tempo constante (o nivel "implementacao segura").
 *   Comparacao sem saida antecipada, selecao e troca sem desvio, busca em tabela que le todas as entradas, e a
 *   escada de Montgomery (mesma sequencia de operacoes para qualquer bit do escalar).
 * AVISO: isto mostra as TECNICAS. O resto do laboratorio nao e de tempo constante: a aritmetica de inteiros
 * grandes por baixo (reducao condicional, casos especiais da soma de pontos) ainda depende dos dados, e nada
 * aqui foi verificado com ferramenta de analise de tempo. A escada abaixo e constante na ESTRUTURA (quais
 * operacoes de ponto roda), nao no tempo de cada operacao de corpo. */

/* 1 se iguais, 0 se nao; percorre tudo sempre */
static int adv_ct_eq(const void *a, const void *b, size_t n) {
    const volatile uint8_t *x = (const volatile uint8_t *)a, *y = (const volatile uint8_t *)b; uint8_t acc = 0;
    for (size_t i = 0; i < n; i++) acc |= x[i] ^ y[i];
    return (int)(1 & ((uint32_t)acc - 1) >> 8);
}
/* bit ? a : b sem desvio */
static uint64_t adv_ct_select(uint64_t bit, uint64_t a, uint64_t b) { uint64_t m = (uint64_t)0 - (bit & 1); return (a & m) | (b & ~m); }
/* troca a e b (n limbs) se bit = 1, com mascara */
static void adv_ct_cswap(uint64_t *a, uint64_t *b, size_t n, uint64_t bit) {
    uint64_t m = (uint64_t)0 - (bit & 1);
    for (size_t i = 0; i < n; i++) { uint64_t t = (a[i] ^ b[i]) & m; a[i] ^= t; b[i] ^= t; }
}
/* tabela[idx] lendo todas as entradas: o padrao de acesso a memoria nao revela idx */
static uint64_t adv_ct_lookup(const uint64_t *table, size_t n, size_t idx) {
    uint64_t r = 0;
    for (size_t i = 0; i < n; i++) { uint64_t d = (uint64_t)i ^ (uint64_t)idx; uint64_t m = ((d | ((uint64_t)0 - d)) >> 63) - 1; r |= table[i] & m; }
    return r;
}
/* k*P pela escada de Montgomery: uma soma e uma duplicacao por bit, sempre, sobre um numero fixo de bits */
static void advec_mul_ladder(const AdvCurve *C, const AdvPt *P, const AdvN *k, AdvPt *R) {
    AdvPt r0, r1 = *P; int nbits = advn_bits(&C->q.m);
    advec_inf(&r0);
    for (int i = nbits - 1; i >= 0; i--) {
        uint64_t b = (uint64_t)advn_bit(k, i);
        adv_ct_cswap((uint64_t *)&r0, (uint64_t *)&r1, sizeof r0 / 8, b);
        advec_add(C, &r0, &r1, &r1); advec_dbl(C, &r0, &r0);
        adv_ct_cswap((uint64_t *)&r0, (uint64_t *)&r1, sizeof r0 / 8, b);
    }
    *R = r0;
}

static void adv_ct_test(void) {
    adv_curves_init();
    adv_t_group = "constant-time";
    uint8_t a[32], b[32]; uint64_t x[4] = { 1, 2, 3, 4 }, y[4] = { 5, 6, 7, 8 }, tab[8] = { 10, 11, 12, 13, 14, 15, 16, 17 };
    adv_random(a, 32); memcpy(b, a, 32);
    int ok = adv_ct_eq(a, b, 32); b[31] ^= 1; ok &= !adv_ct_eq(a, b, 32); b[31] ^= 1; b[0] ^= 0x80; ok &= !adv_ct_eq(a, b, 32);
    adv_check(ok, "constant-time compare");
    adv_check(adv_ct_select(1, 7, 9) == 7 && adv_ct_select(0, 7, 9) == 9, "branch-free select");
    adv_ct_cswap(x, y, 4, 0); ok = x[0] == 1 && y[3] == 8; adv_ct_cswap(x, y, 4, 1); ok &= x[0] == 5 && y[3] == 4;
    adv_check(ok, "masked conditional swap");
    ok = 1; for (size_t i = 0; i < 8; i++) ok &= adv_ct_lookup(tab, 8, i) == tab[i];
    adv_check(ok, "full-scan table lookup");
    AdvN k; AdvPt p1, p2;
    advsc_rand(&adv_p256, &k); advec_gmul(&adv_p256, &k, &p1); advec_mul_ladder(&adv_p256, &adv_p256.g, &k, &p2);
    adv_check(advec_eq(&adv_p256, &p1, &p2), "Montgomery ladder equals double-and-add");
}
