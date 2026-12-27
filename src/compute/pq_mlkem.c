/* ---------- compute/pq_mlkem.c: ML-KEM (FIPS 203), encapsulamento de chave baseado em reticulados ----------
 * ML-KEM-512, 768 e 1024: geracao de chaves, encapsulamento e desencapsulamento, com as conferencias de entrada da norma
 * (secao 7.2 e 7.3). As funcoes _internal recebem a aleatoriedade (d, z, m) para conferir com os vetores oficiais.
 * AVISO: codigo nao auditado; a aritmetica usa o operador % e nao foi verificada contra canais laterais de tempo. */

#define MLKEM_Q 3329
typedef struct { int k, eta1, eta2, du, dv; } MlkemP;
/* nivel 512, 768 ou 1024; devolve 0 se o nivel nao existe */
static int mlkem_params(int level, MlkemP *p) {
    if (level == 512) *p = (MlkemP){2, 3, 2, 10, 4};
    else if (level == 768) *p = (MlkemP){3, 2, 2, 10, 4};
    else if (level == 1024) *p = (MlkemP){4, 2, 2, 11, 5};
    else return 0;
    return 1;
}
static size_t mlkem_ek_len(const MlkemP *p) { return (size_t)384 * p->k + 32; }
static size_t mlkem_dk_len(const MlkemP *p) { return (size_t)768 * p->k + 96; }
static size_t mlkem_ct_len(const MlkemP *p) { return (size_t)32 * (p->du * p->k + p->dv); }

/* potencias de 17 (raiz 256-esima primitiva da unidade mod q) na ordem de bits invertidos: zeta[i] = 17^brv7(i), gamma[i] = 17^(2 brv7(i) + 1) */
static uint16_t g_mlkem_zeta[128], g_mlkem_gamma[128];
static int g_mlkem_ready;
static void mlkem_init(void) {
    if (g_mlkem_ready) return;
    uint16_t pw[256]; pw[0] = 1;
    for (int i = 1; i < 256; i++) pw[i] = (uint16_t)((uint32_t)pw[i - 1] * 17 % MLKEM_Q);
    for (int i = 0; i < 128; i++) {
        int r = 0; for (int b = 0; b < 7; b++) r |= ((i >> b) & 1) << (6 - b);
        g_mlkem_zeta[i] = pw[r]; g_mlkem_gamma[i] = pw[2 * r + 1];
    }
    g_mlkem_ready = 1;
}
static void mlkem_ntt(uint16_t f[256]) {
    int k = 1;
    for (int len = 128; len >= 2; len >>= 1)
        for (int st = 0; st < 256; st += 2 * len) {
            const uint32_t z = g_mlkem_zeta[k++];
            for (int j = st; j < st + len; j++) {
                const uint16_t t = (uint16_t)(z * f[j + len] % MLKEM_Q);
                f[j + len] = (uint16_t)((f[j] + MLKEM_Q - t) % MLKEM_Q); f[j] = (uint16_t)((f[j] + t) % MLKEM_Q);
            }
        }
}
static void mlkem_intt(uint16_t f[256]) {
    int k = 127;
    for (int len = 2; len <= 128; len <<= 1)
        for (int st = 0; st < 256; st += 2 * len) {
            const uint32_t z = g_mlkem_zeta[k--];
            for (int j = st; j < st + len; j++) {
                const uint16_t t = f[j];
                f[j] = (uint16_t)((t + f[j + len]) % MLKEM_Q); f[j + len] = (uint16_t)(z * (uint32_t)(f[j + len] + MLKEM_Q - t) % MLKEM_Q);
            }
        }
    for (int i = 0; i < 256; i++) f[i] = (uint16_t)((uint32_t)f[i] * 3303 % MLKEM_Q);
}
/* h += f * g no dominio NTT (produto de 128 polinomios de grau 1) */
static void mlkem_mul_acc(uint16_t h[256], const uint16_t f[256], const uint16_t g[256]) {
    for (int i = 0; i < 128; i++) {
        const uint32_t a0 = f[2 * i], a1 = f[2 * i + 1], b0 = g[2 * i], b1 = g[2 * i + 1];
        const uint32_t c0 = (a0 * b0 + a1 * b1 % MLKEM_Q * g_mlkem_gamma[i]) % MLKEM_Q, c1 = (a0 * b1 + a1 * b0) % MLKEM_Q;
        h[2 * i] = (uint16_t)((h[2 * i] + c0) % MLKEM_Q); h[2 * i + 1] = (uint16_t)((h[2 * i + 1] + c1) % MLKEM_Q);
    }
}
/* ByteEncode_d / ByteDecode_d: 256 inteiros de d bits em 32 d bytes, bits em ordem little-endian */
static void mlkem_encode(unsigned char *out, const uint16_t f[256], int d) {
    memset(out, 0, (size_t)32 * d);
    size_t bit = 0;
    for (int i = 0; i < 256; i++) for (int b = 0; b < d; b++, bit++) out[bit >> 3] |= (unsigned char)(((f[i] >> b) & 1) << (bit & 7));
}
static void mlkem_decode(uint16_t f[256], const unsigned char *in, int d) {
    size_t bit = 0;
    for (int i = 0; i < 256; i++) {
        uint16_t v = 0;
        for (int b = 0; b < d; b++, bit++) v |= (uint16_t)(((in[bit >> 3] >> (bit & 7)) & 1) << b);
        f[i] = d == 12 ? (uint16_t)(v % MLKEM_Q) : v;
    }
}
static uint16_t mlkem_compress(uint16_t x, int d) { return (uint16_t)(((((uint32_t)x << d) + MLKEM_Q / 2) / MLKEM_Q) & ((1u << d) - 1)); }
static uint16_t mlkem_decompress(uint16_t y, int d) { return (uint16_t)(((uint32_t)y * MLKEM_Q + (1u << (d - 1))) >> d); }
/* SampleNTT: amostra uniforme mod q por rejeicao, a partir de SHAKE128(rho || j || i) */
static void mlkem_sample_ntt(uint16_t a[256], const unsigned char rho[32], unsigned char j, unsigned char i) {
    PqXof x; unsigned char c[3]; int n = 0;
    pq_shake128_init(&x); pq_xof_absorb(&x, rho, 32); pq_xof_absorb(&x, &j, 1); pq_xof_absorb(&x, &i, 1);
    while (n < 256) {
        pq_xof_squeeze(&x, c, 3);
        const uint16_t d1 = (uint16_t)(c[0] + 256 * (c[1] & 15)), d2 = (uint16_t)((c[1] >> 4) + 16 * c[2]);
        if (d1 < MLKEM_Q) a[n++] = d1;
        if (d2 < MLKEM_Q && n < 256) a[n++] = d2;
    }
}
/* SamplePolyCBD_eta(PRF_eta(sigma, N)): distribuicao binomial centrada */
static void mlkem_cbd(uint16_t f[256], const unsigned char sigma[32], unsigned char N, int eta) {
    unsigned char in[33], b[192];
    memcpy(in, sigma, 32); in[32] = N;
    pq_shake256(b, (size_t)64 * eta, in, 33);
    for (int i = 0; i < 256; i++) {
        int x = 0, y = 0;
        for (int j = 0; j < eta; j++) {
            const int p = 2 * i * eta + j, q = 2 * i * eta + eta + j;
            x += (b[p >> 3] >> (p & 7)) & 1; y += (b[q >> 3] >> (q & 7)) & 1;
        }
        f[i] = (uint16_t)((x - y + MLKEM_Q) % MLKEM_Q);
    }
}

/* K-PKE.KeyGen (Algoritmo 13) */
static void mlkem_pke_keygen(const MlkemP *p, const unsigned char d[32], unsigned char *ek, unsigned char *dkp) {
    const int k = p->k; unsigned char g[64], in[33]; uint16_t s[4][256], e[4][256], t[4][256], a[256];
    mlkem_init();
    memcpy(in, d, 32); in[32] = (unsigned char)k; pq_sha3(512, g, in, 33);
    const unsigned char *rho = g, *sigma = g + 32; unsigned char N = 0;
    for (int i = 0; i < k; i++) { mlkem_cbd(s[i], sigma, N++, p->eta1); }
    for (int i = 0; i < k; i++) { mlkem_cbd(e[i], sigma, N++, p->eta1); }
    for (int i = 0; i < k; i++) { mlkem_ntt(s[i]); mlkem_ntt(e[i]); }
    for (int i = 0; i < k; i++) {
        memcpy(t[i], e[i], sizeof t[i]);
        for (int j = 0; j < k; j++) { mlkem_sample_ntt(a, rho, (unsigned char)j, (unsigned char)i); mlkem_mul_acc(t[i], a, s[j]); }
    }
    for (int i = 0; i < k; i++) { mlkem_encode(ek + 384 * i, t[i], 12); mlkem_encode(dkp + 384 * i, s[i], 12); }
    memcpy(ek + 384 * k, rho, 32);
}
/* K-PKE.Encrypt (Algoritmo 14) */
static void mlkem_pke_encrypt(const MlkemP *p, const unsigned char *ek, const unsigned char m[32], const unsigned char r[32], unsigned char *c) {
    const int k = p->k; uint16_t t[4][256], y[4][256], u[4][256], e1[256], e2[256], v[256], a[256], mu[256];
    const unsigned char *rho = ek + 384 * k; unsigned char N = 0;
    mlkem_init();
    for (int i = 0; i < k; i++) mlkem_decode(t[i], ek + 384 * i, 12);
    for (int i = 0; i < k; i++) mlkem_cbd(y[i], r, N++, p->eta1);
    for (int i = 0; i < k; i++) mlkem_ntt(y[i]);
    for (int i = 0; i < k; i++) {
        mlkem_cbd(e1, r, N++, p->eta2);
        memset(u[i], 0, sizeof u[i]);
        for (int j = 0; j < k; j++) { mlkem_sample_ntt(a, rho, (unsigned char)i, (unsigned char)j); mlkem_mul_acc(u[i], a, y[j]); }   /* A transposta */
        mlkem_intt(u[i]);
        for (int n = 0; n < 256; n++) u[i][n] = (uint16_t)((u[i][n] + e1[n]) % MLKEM_Q);
    }
    mlkem_cbd(e2, r, N++, p->eta2);
    mlkem_decode(mu, m, 1);
    memset(v, 0, sizeof v);
    for (int i = 0; i < k; i++) mlkem_mul_acc(v, t[i], y[i]);
    mlkem_intt(v);
    for (int n = 0; n < 256; n++) v[n] = (uint16_t)((v[n] + e2[n] + mlkem_decompress(mu[n], 1)) % MLKEM_Q);
    for (int i = 0; i < k; i++) { for (int n = 0; n < 256; n++) u[i][n] = mlkem_compress(u[i][n], p->du); mlkem_encode(c + 32 * p->du * i, u[i], p->du); }
    for (int n = 0; n < 256; n++) v[n] = mlkem_compress(v[n], p->dv);
    mlkem_encode(c + 32 * p->du * k, v, p->dv);
}
/* K-PKE.Decrypt (Algoritmo 15) */
static void mlkem_pke_decrypt(const MlkemP *p, const unsigned char *dkp, const unsigned char *c, unsigned char m[32]) {
    const int k = p->k; uint16_t u[256], s[256], v[256], w[256];
    mlkem_init();
    mlkem_decode(v, c + 32 * p->du * k, p->dv);
    for (int n = 0; n < 256; n++) v[n] = mlkem_decompress(v[n], p->dv);
    memset(w, 0, sizeof w);
    for (int i = 0; i < k; i++) {
        mlkem_decode(u, c + 32 * p->du * i, p->du);
        for (int n = 0; n < 256; n++) u[n] = mlkem_decompress(u[n], p->du);
        mlkem_ntt(u); mlkem_decode(s, dkp + 384 * i, 12); mlkem_mul_acc(w, s, u);
    }
    mlkem_intt(w);
    for (int n = 0; n < 256; n++) w[n] = mlkem_compress((uint16_t)((v[n] + MLKEM_Q - w[n]) % MLKEM_Q), 1);
    mlkem_encode(m, w, 1);
}
/* ML-KEM.KeyGen_internal(d, z) (Algoritmo 16) */
static void mlkem_keygen_internal(const MlkemP *p, const unsigned char d[32], const unsigned char z[32], unsigned char *ek, unsigned char *dk) {
    const size_t ekl = mlkem_ek_len(p), dpl = (size_t)384 * p->k;
    mlkem_pke_keygen(p, d, ek, dk);
    memcpy(dk + dpl, ek, ekl); pq_sha3(256, dk + dpl + ekl, ek, ekl); memcpy(dk + dpl + ekl + 32, z, 32);
}
/* ML-KEM.Encaps_internal(ek, m) (Algoritmo 17) */
static void mlkem_encaps_internal(const MlkemP *p, const unsigned char *ek, const unsigned char m[32], unsigned char *c, unsigned char K[32]) {
    unsigned char in[64], g[64];
    memcpy(in, m, 32); pq_sha3(256, in + 32, ek, mlkem_ek_len(p)); pq_sha3(512, g, in, 64);
    memcpy(K, g, 32); mlkem_pke_encrypt(p, ek, m, g + 32, c);
}
/* ML-KEM.Decaps_internal(dk, c) (Algoritmo 18): rejeicao implicita, a chave falsa sai de J(z || c) */
static void mlkem_decaps_internal(const MlkemP *p, const unsigned char *dk, const unsigned char *c, unsigned char K[32]) {
    const size_t ekl = mlkem_ek_len(p), dpl = (size_t)384 * p->k, cl = mlkem_ct_len(p);
    const unsigned char *ek = dk + dpl, *h = dk + dpl + ekl, *z = h + 32;
    unsigned char in[64], g[64], kbar[32], c2[1568]; PqXof x;
    mlkem_pke_decrypt(p, dk, c, in); memcpy(in + 32, h, 32); pq_sha3(512, g, in, 64);
    pq_shake256_init(&x); pq_xof_absorb(&x, z, 32); pq_xof_absorb(&x, c, cl); pq_xof_squeeze(&x, kbar, 32);
    mlkem_pke_encrypt(p, ek, in, g + 32, c2);
    const unsigned char mask = (unsigned char)(0 - (unsigned char)(pq_ct_diff(c, c2, cl) != 0));
    for (int i = 0; i < 32; i++) K[i] = (unsigned char)((g[i] & ~mask) | (kbar[i] & mask));
}
/* conferencia da chave de encapsulamento (7.2): tamanho e modulo (decodificar e recodificar da o mesmo) */
static int mlkem_ek_check(const MlkemP *p, const unsigned char *ek, size_t n) {
    if (n != mlkem_ek_len(p)) return 0;
    uint16_t f[256]; unsigned char b[384];
    for (int i = 0; i < p->k; i++) { mlkem_decode(f, ek + 384 * i, 12); mlkem_encode(b, f, 12); if (memcmp(b, ek + 384 * i, 384)) return 0; }
    return 1;
}
/* conferencia da chave de desencapsulamento (7.3): tamanho e H(ek) guardado */
static int mlkem_dk_check(const MlkemP *p, const unsigned char *dk, size_t n) {
    if (n != mlkem_dk_len(p)) return 0;
    unsigned char h[32]; const size_t ekl = mlkem_ek_len(p), dpl = (size_t)384 * p->k;
    pq_sha3(256, h, dk + dpl, ekl);
    return memcmp(h, dk + dpl + ekl, 32) == 0;
}
/* interfaces externas com aleatoriedade do sistema; 0 = falha (sem fonte aleatoria ou entrada invalida) */
static int mlkem_keygen(const MlkemP *p, unsigned char *ek, unsigned char *dk) {
    unsigned char r[64];
    if (!pq_random(r, 64)) return 0;
    mlkem_keygen_internal(p, r, r + 32, ek, dk);
    return 1;
}
static int mlkem_encaps(const MlkemP *p, const unsigned char *ek, size_t ekn, unsigned char *c, unsigned char K[32]) {
    unsigned char m[32];
    if (!mlkem_ek_check(p, ek, ekn) || !pq_random(m, 32)) return 0;
    mlkem_encaps_internal(p, ek, m, c, K);
    return 1;
}
static int mlkem_decaps(const MlkemP *p, const unsigned char *dk, size_t dkn, const unsigned char *c, size_t cn, unsigned char K[32]) {
    if (cn != mlkem_ct_len(p) || !mlkem_dk_check(p, dk, dkn)) return 0;
    mlkem_decaps_internal(p, dk, c, K);
    return 1;
}
