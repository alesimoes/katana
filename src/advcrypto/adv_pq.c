/* advcrypto/adv_pq.c: outros pos-quanticos, como ESTUDO (os padronizados FIPS 203/204/205 ficam em outro modulo).
 *   1. KEM de LWE sem estrutura no formato do FrodoKEM-640 (matriz por SHAKE128, erro pela tabela de distribuicao,
 *      transformada de Fujisaki-Okamoto com rejeicao implicita).
 *   2. Niederreiter/McEliece com codigo de Goppa binario pequeno (GF(2^7), n = 127, t = 8), decodificado por
 *      Berlekamp-Massey.
 *   3. SIDH de brinquedo (p = 431): troca de chaves por isogenias entre curvas supersingulares, com formulas de Velu.
 * AVISO: nada aqui e auditado nem seguro para uso.
 *   - O KEM de LWE segue os parametros e a estrutura do FrodoKEM-640-SHAKE, mas NAO foi conferido contra os vetores
 *     oficiais e nao empacota os bytes como a especificacao: nao e interoperavel.
 *   - O codigo de Goppa tem parametros minusculos (quebravel a mao); mostra a estrutura do Classic McEliece.
 *   - O SIDH foi QUEBRADO em 2022 (Castryck-Decru): fica so para estudar isogenias. Com p = 431 nem precisa do ataque. */

/* ================= 1. KEM de LWE no formato FrodoKEM-640 ================= */
#define ADV_FR_N 640
#define ADV_FR_NB 8
#define ADV_FR_Q 0x7fff                            /* q = 2^15, como mascara */
#define ADV_FR_CT (ADV_FR_NB * ADV_FR_N + ADV_FR_NB * ADV_FR_NB)
typedef struct { uint8_t seed_a[16], s[16], pkh[16]; uint16_t B[ADV_FR_N * ADV_FR_NB], S[ADV_FR_NB * ADV_FR_N]; } AdvFrodoKey;   /* S guardado transposto */
typedef struct { uint16_t c[ADV_FR_CT]; } AdvFrodoCt;                                                                           /* B' (8 x 640) e C (8 x 8) */
static uint16_t adv_fr_A[ADV_FR_N * ADV_FR_N];
/* A a partir da semente: cada linha e SHAKE128(indice || semente) */
static void adv_fr_gen_a(const uint8_t seed[16]) {
    uint8_t in[18], row[2 * ADV_FR_N];
    memcpy(in + 2, seed, 16);
    for (int i = 0; i < ADV_FR_N; i++) {
        in[0] = (uint8_t)i; in[1] = (uint8_t)(i >> 8);
        adv_shake(128, in, 18, row, sizeof row);
        for (int j = 0; j < ADV_FR_N; j++) adv_fr_A[i * ADV_FR_N + j] = (uint16_t)((row[2 * j] | row[2 * j + 1] << 8) & ADV_FR_Q);
    }
}
/* erro pequeno pela tabela de distribuicao acumulada do FrodoKEM-640 (desvio padrao 2.8), a partir de 16 bits */
static uint16_t adv_fr_sample(uint16_t r) {
    static const uint16_t cdf[13] = { 4643, 13363, 20579, 25843, 29227, 31145, 32103, 32525, 32689, 32745, 32762, 32766, 32767 };
    uint16_t t = r >> 1, e = 0;
    for (int j = 0; j < 12; j++) e += (uint16_t)(cdf[j] < t);
    return (r & 1) ? (uint16_t)(0 - e) : e;
}
static void adv_fr_samples(uint8_t tag, const uint8_t seed[16], uint16_t *out, int n) {
    uint8_t in[17], b[2]; AdvKeccak k;
    in[0] = tag; memcpy(in + 1, seed, 16);
    adv_keccak_init(&k, 168, 0x1f); adv_keccak_absorb(&k, in, 17);
    for (int i = 0; i < n; i++) { adv_keccak_squeeze(&k, b, 2); out[i] = adv_fr_sample((uint16_t)(b[0] | b[1] << 8)); }
}
static void adv_fr_hash(const void *a, size_t an, const void *b, size_t bn, const void *c, size_t cn, uint8_t *out, size_t on) {
    AdvKeccak k; adv_keccak_init(&k, 168, 0x1f);
    adv_keccak_absorb(&k, a, an); if (b) adv_keccak_absorb(&k, b, bn); if (c) adv_keccak_absorb(&k, c, cn);
    adv_keccak_squeeze(&k, out, on);
}
static void adv_frodo_keygen(AdvFrodoKey *k) {
    static uint16_t se[2 * ADV_FR_N * ADV_FR_NB]; uint8_t z[16], seed_se[16];
    adv_random(k->s, 16); adv_random(seed_se, 16); adv_random(z, 16);
    adv_shake(128, z, 16, k->seed_a, 16);
    adv_fr_gen_a(k->seed_a);
    adv_fr_samples(0x5f, seed_se, se, 2 * ADV_FR_N * ADV_FR_NB);
    memcpy(k->S, se, sizeof k->S);                               /* S^T: 8 linhas de 640 */
    const uint16_t *E = se + ADV_FR_N * ADV_FR_NB;               /* E: 640 x 8 */
    for (int i = 0; i < ADV_FR_N; i++) for (int j = 0; j < ADV_FR_NB; j++) {
        uint32_t acc = E[i * ADV_FR_NB + j];
        for (int l = 0; l < ADV_FR_N; l++) acc += (uint32_t)adv_fr_A[i * ADV_FR_N + l] * k->S[j * ADV_FR_N + l];
        k->B[i * ADV_FR_NB + j] = (uint16_t)(acc & ADV_FR_Q);      /* B = A*S + E */
    }
    adv_fr_hash(k->seed_a, 16, k->B, sizeof k->B, NULL, 0, k->pkh, 16);
}
/* cifragem deterministica a partir de mu (16 bytes = 64 valores de 2 bits); devolve tambem k */
static void adv_frodo_encrypt(const uint8_t seed_a[16], const uint16_t *B, const uint8_t pkh[16], const uint8_t mu[16], AdvFrodoCt *ct, uint8_t kk[16]) {
    static uint16_t r[2 * ADV_FR_NB * ADV_FR_N + ADV_FR_NB * ADV_FR_NB]; uint8_t sk[32];
    adv_fr_hash(pkh, 16, mu, 16, NULL, 0, sk, 32);               /* semente do ruido || k */
    memcpy(kk, sk + 16, 16);
    adv_fr_samples(0x96, sk, r, 2 * ADV_FR_NB * ADV_FR_N + ADV_FR_NB * ADV_FR_NB);
    const uint16_t *S1 = r, *E1 = r + ADV_FR_NB * ADV_FR_N, *E2 = r + 2 * ADV_FR_NB * ADV_FR_N;
    adv_fr_gen_a(seed_a);
    for (int i = 0; i < ADV_FR_NB; i++) for (int j = 0; j < ADV_FR_N; j++) {
        uint32_t acc = E1[i * ADV_FR_N + j];
        for (int l = 0; l < ADV_FR_N; l++) acc += (uint32_t)S1[i * ADV_FR_N + l] * adv_fr_A[l * ADV_FR_N + j];
        ct->c[i * ADV_FR_N + j] = (uint16_t)(acc & ADV_FR_Q);     /* B' = S'*A + E' */
    }
    for (int i = 0; i < ADV_FR_NB; i++) for (int j = 0; j < ADV_FR_NB; j++) {
        uint32_t acc = E2[i * ADV_FR_NB + j]; int idx = i * ADV_FR_NB + j;
        for (int l = 0; l < ADV_FR_N; l++) acc += (uint32_t)S1[i * ADV_FR_N + l] * B[l * ADV_FR_NB + j];
        acc += (uint32_t)(mu[idx / 4] >> (2 * (idx % 4)) & 3) << 13;                 /* V + codifica(mu): 2 bits no topo */
        ct->c[ADV_FR_NB * ADV_FR_N + idx] = (uint16_t)(acc & ADV_FR_Q);
    }
}
static void adv_frodo_encaps(const AdvFrodoKey *pk, AdvFrodoCt *ct, uint8_t ss[16]) {
    uint8_t mu[16], kk[16];
    adv_random(mu, 16);
    adv_frodo_encrypt(pk->seed_a, pk->B, pk->pkh, mu, ct, kk);
    adv_fr_hash(ct, sizeof *ct, kk, 16, NULL, 0, ss, 16);
}
static void adv_frodo_decaps(const AdvFrodoKey *k, const AdvFrodoCt *ct, uint8_t ss[16]) {
    static AdvFrodoCt re; uint8_t mu[16] = { 0 }, kk[16];
    for (int i = 0; i < ADV_FR_NB; i++) for (int j = 0; j < ADV_FR_NB; j++) {
        uint32_t acc = ct->c[ADV_FR_NB * ADV_FR_N + i * ADV_FR_NB + j]; int idx = i * ADV_FR_NB + j;
        for (int l = 0; l < ADV_FR_N; l++) acc -= (uint32_t)ct->c[i * ADV_FR_N + l] * k->S[j * ADV_FR_N + l];      /* M = C - B'*S */
        mu[idx / 4] |= (uint8_t)((((acc & ADV_FR_Q) + (1u << 12)) >> 13 & 3) << (2 * (idx % 4)));               /* arredonda para o multiplo de q/4 */
    }
    adv_frodo_encrypt(k->seed_a, k->B, k->pkh, mu, &re, kk);
    /* recifra e compara; se nao bate, usa o segredo s no lugar de k (rejeicao implicita, sem desvio) */
    uint64_t same = (uint64_t)adv_ct_eq(&re, ct, sizeof re);
    for (int i = 0; i < 16; i++) kk[i] = (uint8_t)adv_ct_select(same, kk[i], k->s[i]);
    adv_fr_hash(ct, sizeof *ct, kk, 16, NULL, 0, ss, 16);
}

/* ================= 2. Niederreiter com codigo de Goppa binario ================= */
#define ADV_GM 7
#define ADV_GN 127                                  /* suporte: os elementos nao nulos de GF(2^7) */
#define ADV_GT 8                                    /* erros corrigidos */
#define ADV_GR (ADV_GM * ADV_GT)                    /* 56 linhas de paridade */
typedef struct { uint64_t w[2]; } AdvBits;          /* vetor de ate 128 bits */
typedef struct {
    uint8_t g[ADV_GT + 1], L[ADV_GN];               /* privado: polinomio de Goppa e suporte permutado */
    AdvBits H[ADV_GR];                              /* publico: paridade na forma sistematica [I | T] */
} AdvGoppaKey;
static uint8_t adv_gf_exp[256], adv_gf_log[128]; static int adv_gf_ready;
static void adv_gf_init(void) {
    if (adv_gf_ready) return;
    int x = 1;
    for (int i = 0; i < 127; i++) { adv_gf_exp[i] = adv_gf_exp[i + 127] = (uint8_t)x; adv_gf_log[x] = (uint8_t)i; x <<= 1; if (x & 0x80) x ^= 0x83; }    /* x^7 + x + 1 */
    adv_gf_ready = 1;
}
static uint8_t adv_gf_mul(uint8_t a, uint8_t b) { return a && b ? adv_gf_exp[adv_gf_log[a] + adv_gf_log[b]] : 0; }
static uint8_t adv_gf_inv(uint8_t a) { return adv_gf_exp[127 - adv_gf_log[a]]; }
static uint8_t adv_gf_poly_eval(const uint8_t *p, int deg, uint8_t x) { uint8_t r = 0; for (int i = deg; i >= 0; i--) r = adv_gf_mul(r, x) ^ p[i]; return r; }
static int adv_gf_poly_deg(const uint8_t *p, int max) { while (max > 0 && !p[max]) max--; return max; }
/* grau do mdc(a, b) (so interessa se e zero: polinomio sem fator repetido) */
static int adv_gf_poly_gcd_deg(const uint8_t *a_in, const uint8_t *b_in, int n) {
    uint8_t a[ADV_GT + 2], b[ADV_GT + 2], t[ADV_GT + 2];
    memcpy(a, a_in, (size_t)n + 1); memcpy(b, b_in, (size_t)n + 1);
    for (;;) {
        int da = adv_gf_poly_deg(a, n), db = adv_gf_poly_deg(b, n);
        if (db == 0 && !b[0]) return da;
        while (da >= db && (da > 0 || a[0])) {                        /* a = a mod b */
            uint8_t f = adv_gf_mul(a[da], adv_gf_inv(b[db]));
            for (int i = 0; i <= db; i++) a[da - db + i] ^= adv_gf_mul(f, b[i]);
            int nd = adv_gf_poly_deg(a, n);
            if (nd == da) break;                                      /* a ficou zero */
            da = nd;
        }
        memcpy(t, a, (size_t)n + 1); memcpy(a, b, (size_t)n + 1); memcpy(b, t, (size_t)n + 1);
    }
}
static int adv_bits_get(const AdvBits *b, int i) { return (int)(b->w[i / 64] >> (i % 64) & 1); }
static void adv_bits_flip(AdvBits *b, int i) { b->w[i / 64] ^= 1ULL << (i % 64); }
static void adv_goppa_keygen(AdvGoppaKey *k) {
    adv_gf_init();
    for (;;) {
        /* g monico de grau t, sem raiz no corpo e sem fator repetido */
        uint8_t d[ADV_GT + 2] = { 0 }; int bad = 0;
        for (int i = 0; i < ADV_GT; i++) k->g[i] = (uint8_t)adv_rand_below(128);
        k->g[ADV_GT] = 1;
        for (int a = 0; a < 128 && !bad; a++) bad = adv_gf_poly_eval(k->g, ADV_GT, (uint8_t)a) == 0;
        for (int i = 1; i <= ADV_GT; i += 2) d[i - 1] = k->g[i];       /* derivada em caracteristica 2 */
        if (bad || adv_gf_poly_gcd_deg(k->g, d, ADV_GT) != 0) continue;
        for (int i = 0; i < ADV_GN; i++) k->L[i] = (uint8_t)(i + 1);
        for (int i = ADV_GN - 1; i > 0; i--) { int j = (int)adv_rand_below((uint64_t)i + 1); uint8_t t = k->L[i]; k->L[i] = k->L[j]; k->L[j] = t; }
        /* H[i][j] = L_j^i / g(L_j), cada elemento aberto em 7 bits */
        memset(k->H, 0, sizeof k->H);
        for (int j = 0; j < ADV_GN; j++) {
            uint8_t v = adv_gf_inv(adv_gf_poly_eval(k->g, ADV_GT, k->L[j]));
            for (int i = 0; i < ADV_GT; i++) {
                for (int b = 0; b < ADV_GM; b++) if (v >> b & 1) adv_bits_flip(&k->H[i * ADV_GM + b], j);
                v = adv_gf_mul(v, k->L[j]);
            }
        }
        /* eliminacao de Gauss ate [I | T]; se as primeiras colunas nao tem posto cheio, sorteia outra chave */
        int ok = 1;
        for (int c = 0; c < ADV_GR && ok; c++) {
            int p = -1;
            for (int r = c; r < ADV_GR; r++) if (adv_bits_get(&k->H[r], c)) { p = r; break; }
            if (p < 0) { ok = 0; break; }
            AdvBits t = k->H[c]; k->H[c] = k->H[p]; k->H[p] = t;
            for (int r = 0; r < ADV_GR; r++) if (r != c && adv_bits_get(&k->H[r], c)) { k->H[r].w[0] ^= k->H[c].w[0]; k->H[r].w[1] ^= k->H[c].w[1]; }
        }
        if (ok) return;
    }
}
/* sindrome publica: s = H * e (56 bits) */
static uint64_t adv_goppa_syndrome(const AdvGoppaKey *k, const AdvBits *e) {
    uint64_t s = 0;
    for (int r = 0; r < ADV_GR; r++) s |= (uint64_t)(__builtin_parityll(k->H[r].w[0] & e->w[0]) ^ __builtin_parityll(k->H[r].w[1] & e->w[1])) << r;
    return s;
}
/* erro aleatorio de peso t */
static void adv_goppa_error(AdvBits *e) {
    memset(e, 0, sizeof *e);
    for (int n = 0; n < ADV_GT;) { int i = (int)adv_rand_below(ADV_GN); if (!adv_bits_get(e, i)) { adv_bits_flip(e, i); n++; } }
}
/* KEM: o texto cifrado e a sindrome; o segredo e o hash do erro */
static uint64_t adv_goppa_encaps(const AdvGoppaKey *pk, uint8_t ss[32]) {
    AdvBits e; adv_goppa_error(&e); adv_sha256(&e, sizeof e, ss);
    return adv_goppa_syndrome(pk, &e);
}
/* decodifica a sindrome: 1 e o erro em e, ou 0 se nao ha erro de peso t com essa sindrome */
static int adv_goppa_decode(const AdvGoppaKey *k, uint64_t s, AdvBits *e) {
    uint8_t S[2 * ADV_GT], C[2 * ADV_GT + 2] = { 1 }, Bp[2 * ADV_GT + 2] = { 1 }, T[2 * ADV_GT + 2]; int L = 0, m = 1; uint8_t b = 1;
    /* v = (s, 0...0) tem a mesma sindrome que o erro; sindrome dupla (com g^2): S_j = soma de L_i^j / g(L_i)^2 */
    memset(S, 0, sizeof S);
    for (int i = 0; i < ADV_GR; i++) if (s >> i & 1) {
        uint8_t y = adv_gf_inv(adv_gf_poly_eval(k->g, ADV_GT, k->L[i])); y = adv_gf_mul(y, y);
        for (int j = 0; j < 2 * ADV_GT; j++) { S[j] ^= y; y = adv_gf_mul(y, k->L[i]); }
    }
    /* Berlekamp-Massey: menor recorrencia linear que gera S; C e o polinomio localizador */
    for (int n = 0; n < 2 * ADV_GT; n++) {
        uint8_t d = S[n];
        for (int i = 1; i <= L; i++) d ^= adv_gf_mul(C[i], S[n - i]);
        if (!d) { m++; continue; }
        uint8_t f = adv_gf_mul(d, adv_gf_inv(b));
        memcpy(T, C, sizeof T);
        for (int i = 0; i + m < 2 * ADV_GT + 2; i++) C[i + m] ^= adv_gf_mul(f, Bp[i]);
        if (2 * L <= n) { L = n + 1 - L; memcpy(Bp, T, sizeof Bp); b = d; m = 1; } else m++;
    }
    if (L != ADV_GT) return 0;
    /* raizes do localizador: erro na posicao i quando C(1 / L_i) = 0 */
    memset(e, 0, sizeof *e); int found = 0;
    for (int i = 0; i < ADV_GN; i++) if (adv_gf_poly_eval(C, L, adv_gf_inv(k->L[i])) == 0) { adv_bits_flip(e, i); found++; }
    return found == ADV_GT && adv_goppa_syndrome(k, e) == s;
}
static int adv_goppa_decaps(const AdvGoppaKey *k, uint64_t ct, uint8_t ss[32]) {
    AdvBits e;
    if (!adv_goppa_decode(k, ct, &e)) return 0;
    adv_sha256(&e, sizeof e, ss);
    return 1;
}

/* ================= 3. SIDH de brinquedo, p = 431 = 2^4 * 3^3 - 1 ================= */
#define ADV_SP 431
typedef struct { int a, b; } AdvQ2;                 /* a + b*i, i^2 = -1, mod 431 */
typedef struct { AdvQ2 x, y; int inf; } AdvSPt;
typedef struct { AdvQ2 A, B; } AdvSCurve;           /* y^2 = x^3 + A*x + B */
static AdvQ2 advq_mk(int a, int b) { AdvQ2 r = { ((a % ADV_SP) + ADV_SP) % ADV_SP, ((b % ADV_SP) + ADV_SP) % ADV_SP }; return r; }
static AdvQ2 advq_add(AdvQ2 x, AdvQ2 y) { return advq_mk(x.a + y.a, x.b + y.b); }
static AdvQ2 advq_sub(AdvQ2 x, AdvQ2 y) { return advq_mk(x.a - y.a, x.b - y.b); }
static AdvQ2 advq_mul(AdvQ2 x, AdvQ2 y) { return advq_mk(x.a * y.a - x.b * y.b, x.a * y.b + x.b * y.a); }
static AdvQ2 advq_small(int k) { return advq_mk(k, 0); }
static int advq_eq(AdvQ2 x, AdvQ2 y) { return x.a == y.a && x.b == y.b; }
static int advq_zero(AdvQ2 x) { return !x.a && !x.b; }
static AdvQ2 advq_inv(AdvQ2 x) {
    int n = (x.a * x.a + x.b * x.b) % ADV_SP, r = 1, e = ADV_SP - 2, b = n;
    while (e) { if (e & 1) r = r * b % ADV_SP; b = b * b % ADV_SP; e >>= 1; }
    return advq_mk(x.a * r, -x.b * r);
}
/* raiz quadrada por forca bruta (o corpo tem 431^2 elementos) */
static int advq_sqrt(AdvQ2 v, AdvQ2 *r) {
    for (int a = 0; a < ADV_SP; a++) for (int b = 0; b < ADV_SP; b++) { AdvQ2 c = { a, b }; if (advq_eq(advq_mul(c, c), v)) { *r = c; return 1; } }
    return 0;
}
static AdvSPt advs_add(const AdvSCurve *E, AdvSPt P, AdvSPt Q) {
    AdvSPt R = { { 0, 0 }, { 0, 0 }, 1 }; AdvQ2 lam;
    if (P.inf) return Q;
    if (Q.inf) return P;
    if (advq_eq(P.x, Q.x)) {
        if (!advq_eq(P.y, Q.y) || advq_zero(P.y)) return R;
        lam = advq_mul(advq_add(advq_mul(advq_small(3), advq_mul(P.x, P.x)), E->A), advq_inv(advq_add(P.y, P.y)));
    } else lam = advq_mul(advq_sub(Q.y, P.y), advq_inv(advq_sub(Q.x, P.x)));
    R.x = advq_sub(advq_sub(advq_mul(lam, lam), P.x), Q.x);
    R.y = advq_sub(advq_mul(lam, advq_sub(P.x, R.x)), P.y); R.inf = 0;
    return R;
}
static AdvSPt advs_mul(const AdvSCurve *E, AdvSPt P, int k) {
    AdvSPt R = { { 0, 0 }, { 0, 0 }, 1 };
    for (int i = 30; i >= 0; i--) { R = advs_add(E, R, R); if (k >> i & 1) R = advs_add(E, R, P); }
    return R;
}
static int advs_on(const AdvSCurve *E, AdvSPt P) {
    if (P.inf) return 1;
    return advq_eq(advq_mul(P.y, P.y), advq_add(advq_add(advq_mul(P.x, advq_mul(P.x, P.x)), advq_mul(E->A, P.x)), E->B));
}
static AdvQ2 advs_j(const AdvSCurve *E) {            /* invariante j: 1728 * 4A^3 / (4A^3 + 27B^2) */
    AdvQ2 a3 = advq_mul(advq_small(4), advq_mul(E->A, advq_mul(E->A, E->A))), b2 = advq_mul(advq_small(27), advq_mul(E->B, E->B));
    return advq_mul(advq_mul(advq_small(1728), a3), advq_inv(advq_add(a3, b2)));
}
static AdvSPt advs_random(const AdvSCurve *E) {
    for (;;) {
        AdvSPt P; P.x = advq_mk((int)adv_rand_below(ADV_SP), (int)adv_rand_below(ADV_SP)); P.inf = 0;
        if (advq_sqrt(advq_add(advq_add(advq_mul(P.x, advq_mul(P.x, P.x)), advq_mul(E->A, P.x)), E->B), &P.y)) return P;
    }
}
/* isogenia de nucleo <K> (ordem ord) pelas formulas de Velu: devolve a curva imagem e leva ate 3 pontos junto */
static void advs_velu(const AdvSCurve *E, AdvSPt K, int ord, AdvSCurve *Eo, AdvSPt *pts, int npts) {
    AdvSPt ker[14]; AdvQ2 gx[14], gy[14], vq[14], uq[14], v = { 0, 0 }, w = { 0, 0 }; int ns = ord / 2;
    AdvSPt cur = K;
    for (int i = 0; i < ns; i++) {                   /* um representante de cada par {Q, -Q}; o ultimo e de 2-torsao se ord e par */
        ker[i] = cur;
        gx[i] = advq_add(advq_mul(advq_small(3), advq_mul(cur.x, cur.x)), E->A);
        gy[i] = advq_mul(advq_small(-2), cur.y);
        if (advq_zero(cur.y)) { vq[i] = gx[i]; uq[i] = advq_small(0); } else { vq[i] = advq_add(gx[i], gx[i]); uq[i] = advq_mul(gy[i], gy[i]); }
        v = advq_add(v, vq[i]); w = advq_add(w, advq_add(uq[i], advq_mul(cur.x, vq[i])));
        cur = advs_add(E, cur, K);
    }
    Eo->A = advq_sub(E->A, advq_mul(advq_small(5), v)); Eo->B = advq_sub(E->B, advq_mul(advq_small(7), w));
    for (int p = 0; p < npts; p++) {
        AdvSPt P = pts[p]; AdvQ2 X = P.x, Y = P.y; int hit = P.inf;
        for (int i = 0; i < ns && !hit; i++) {
            AdvQ2 d = advq_sub(P.x, ker[i].x);
            if (advq_zero(d)) { hit = 1; break; }
            AdvQ2 di = advq_inv(d), di2 = advq_mul(di, di), di3 = advq_mul(di2, di);
            X = advq_add(X, advq_add(advq_mul(vq[i], di), advq_mul(uq[i], di2)));
            AdvQ2 t = advq_mul(advq_mul(uq[i], advq_add(P.y, P.y)), di3);
            t = advq_add(t, advq_mul(advq_mul(vq[i], advq_sub(P.y, ker[i].y)), di2));
            t = advq_sub(t, advq_mul(advq_mul(gx[i], gy[i]), di2));
            Y = advq_sub(Y, t);
        }
        pts[p].x = X; pts[p].y = Y; pts[p].inf = hit;     /* ponto do nucleo vai para o infinito */
    }
}
/* base da torsao l^e: P, Q de ordem l^e com subgrupos de ordem l diferentes (independentes) */
static void advs_basis(const AdvSCurve *E, int l, int le, AdvSPt *P, AdvSPt *Q) {
    int cof = (ADV_SP + 1) / le;
    for (;;) { *P = advs_mul(E, advs_random(E), cof); if (!advs_mul(E, *P, le / l).inf) break; }
    for (;;) {
        *Q = advs_mul(E, advs_random(E), cof);
        AdvSPt q1 = advs_mul(E, *Q, le / l), p1 = advs_mul(E, *P, le / l);
        if (q1.inf) continue;
        int dep = 0;
        for (int i = 1; i < l; i++) { AdvSPt m = advs_mul(E, p1, i); if (!m.inf && advq_eq(m.x, q1.x) && advq_eq(m.y, q1.y)) dep = 1; }
        if (!dep) break;
    }
}

static void adv_pq_test(void) {
    adv_t_group = "lwe-kem";
    static AdvFrodoKey fk; static AdvFrodoCt fct; uint8_t s1[16], s2[16], s3[16];
    adv_frodo_keygen(&fk); adv_frodo_encaps(&fk, &fct, s1); adv_frodo_decaps(&fk, &fct, s2);
    adv_check(memcmp(s1, s2, 16) == 0, "Frodo-shaped LWE KEM: decapsulation recovers the shared secret");
    fct.c[5] ^= 0x100; adv_frodo_decaps(&fk, &fct, s3);
    adv_check(memcmp(s1, s3, 16) != 0, "LWE KEM: a modified ciphertext yields an unrelated secret (implicit rejection)");
    adv_check(adv_fr_sample(0) == 0 && adv_fr_sample(0xffff) == (uint16_t)-12 && adv_fr_sample(0xfffe) == 12, "LWE KEM: error sampler range is [-12, 12]");

    adv_t_group = "code-based";
    static AdvGoppaKey gk; uint8_t g1[32], g2[32]; AdvBits e, e2;
    adv_goppa_keygen(&gk);
    int ok = 1;
    for (int i = 0; i < ADV_GR; i++) for (int j = 0; j < ADV_GR; j++) ok &= adv_bits_get(&gk.H[i], j) == (i == j);
    adv_check(ok, "Goppa code: public parity-check matrix is systematic [I | T]");
    ok = 1;
    for (int n = 0; n < 20; n++) { adv_goppa_error(&e); ok &= adv_goppa_decode(&gk, adv_goppa_syndrome(&gk, &e), &e2) && memcmp(&e, &e2, sizeof e) == 0; }
    adv_check(ok, "Goppa code: Berlekamp-Massey corrects 8 errors (20 random patterns)");
    uint64_t gct = adv_goppa_encaps(&gk, g1);
    adv_check(adv_goppa_decaps(&gk, gct, g2) && memcmp(g1, g2, 32) == 0, "Niederreiter KEM: decapsulation recovers the shared secret");

    adv_t_group = "isogeny";
    AdvSCurve E0 = { { 1, 0 }, { 0, 0 } }, EA, EB, EAB, EBA; AdvSPt PA, QA, PB, QB, pts[3];
    advs_basis(&E0, 2, 16, &PA, &QA); advs_basis(&E0, 3, 27, &PB, &QB);
    adv_check(advs_mul(&E0, PA, 16).inf && !advs_mul(&E0, PA, 8).inf && advs_mul(&E0, PB, 27).inf && !advs_mul(&E0, PB, 9).inf, "SIDH toy: torsion bases have order 16 and 27");
    int a = (int)adv_rand_below(16), b = (int)adv_rand_below(27);
    /* Alice: nucleo PA + a*QA; publica EA e as imagens da base de Bob */
    pts[0] = PB; pts[1] = QB; pts[2] = advs_random(&E0);
    advs_velu(&E0, advs_add(&E0, PA, advs_mul(&E0, QA, a)), 16, &EA, pts, 3);
    AdvSPt aPB = pts[0], aQB = pts[1];
    adv_check(advs_on(&EA, pts[0]) && advs_on(&EA, pts[1]) && advs_on(&EA, pts[2]), "SIDH toy: Velu images lie on the image curve");
    adv_check(advs_mul(&EA, aPB, 27).inf && !advs_mul(&EA, aPB, 9).inf, "SIDH toy: the isogeny preserves the order of coprime torsion");
    /* Bob: nucleo PB + b*QB; publica EB e as imagens da base de Alice */
    pts[0] = PA; pts[1] = QA;
    advs_velu(&E0, advs_add(&E0, PB, advs_mul(&E0, QB, b)), 27, &EB, pts, 2);
    AdvSPt bPA = pts[0], bQA = pts[1];
    /* segredo: cada um aplica o seu nucleo na curva do outro; as curvas finais sao isomorfas (mesmo j) */
    advs_velu(&EB, advs_add(&EB, bPA, advs_mul(&EB, bQA, a)), 16, &EBA, NULL, 0);
    advs_velu(&EA, advs_add(&EA, aPB, advs_mul(&EA, aQB, b)), 27, &EAB, NULL, 0);
    adv_check(advq_eq(advs_j(&EAB), advs_j(&EBA)), "SIDH toy: both sides reach the same j-invariant");
    adv_check(!advq_eq(advs_j(&EA), advs_j(&E0)) || !advq_eq(advs_j(&EB), advs_j(&E0)), "SIDH toy: public curves differ from the starting curve");
}
