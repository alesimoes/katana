/* ---------- compute: inteiros de tamanho fixo so para a criptografia ----------
 * Palavras de 64 bits, a menos significativa primeiro, ate 4096 bits. Montgomery com o numero de passos fixo pelo tamanho do modulo, sem
 * desvio que dependa do valor. Os lacos basicos (soma, subtracao, produto, passo de Montgomery) sao os unicos do katana com palavras de 64 bits:
 * auth/prim.c, adv_bn.c, chain_base.c e a potencia modular do Calc (bigint.c) usam estes. Numero de tamanho livre continua em bigint.c. */
#define CY_MPMAX 64
static uint64_t cy_mp_add(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) { uint64_t c = 0; for (int i = 0; i < n; i++) { const CyU128 t = (CyU128)a[i] + b[i] + c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64); } return c; }
static uint64_t cy_mp_sub(uint64_t *r, const uint64_t *a, const uint64_t *b, int n) { uint64_t c = 0; for (int i = 0; i < n; i++) { const CyU128 t = (CyU128)a[i] - b[i] - c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64) & 1; } return c; }
static void cy_mp_sel(uint64_t *r, const uint64_t *a, uint64_t mask, int n) { for (int i = 0; i < n; i++) r[i] = (a[i] & mask) | (r[i] & ~mask); }      /* mask = tudo 1: r = a */
static int cy_mp_zero(const uint64_t *a, int n) { uint64_t d = 0; for (int i = 0; i < n; i++) d |= a[i]; return d == 0; }
static int cy_mp_lt(const uint64_t *a, const uint64_t *b, int n) { uint64_t t[CY_MPMAX]; const uint64_t c = cy_mp_sub(t, a, b, n); cy_wipe(t, (size_t)n * 8); return (int)c; }
static void cy_mp_mul(uint64_t *r, const uint64_t *a, int an, const uint64_t *b, int bn) {
    memset(r, 0, (size_t)(an + bn) * 8);
    for (int i = 0; i < an; i++) { uint64_t c = 0; for (int j = 0; j < bn; j++) { const CyU128 t = (CyU128)a[i] * b[j] + r[i + j] + c; r[i + j] = (uint64_t)t; c = (uint64_t)(t >> 64); } r[i + bn] = c; }
}
static void cy_mp_rd(uint64_t *r, int n, const uint8_t *p, size_t len) {      /* bytes, maior primeiro; o que nao cabe tem de ser zero (quem chama confere) */
    memset(r, 0, (size_t)n * 8);
    for (size_t i = 0; i < len; i++) { const size_t k = len - 1 - i; if (k / 8 < (size_t)n) r[k / 8] |= (uint64_t)p[i] << 8 * (k % 8); }
}
static void cy_mp_wr(const uint64_t *a, uint8_t *p, size_t len) { for (size_t i = 0; i < len; i++) { const size_t k = len - 1 - i; p[i] = (uint8_t)(a[k / 8] >> 8 * (k % 8)); } }
static int cy_mp_bits(const uint64_t *a, int n) { while (n && !a[n - 1]) n--; return n ? 64 * n - __builtin_clzll(a[n - 1]) : 0; }
/* r = a mod m, bit a bit (a tem an palavras): lento e de passos fixos */
static void cy_mp_mod(uint64_t *r, const uint64_t *a, int an, const uint64_t *m, int n) {
    uint64_t t[CY_MPMAX], u[CY_MPMAX]; memset(t, 0, (size_t)n * 8);
    for (int i = an * 64 - 1; i >= 0; i--) {
        uint64_t c = a[i / 64] >> (i % 64) & 1;
        for (int j = 0; j < n; j++) { const uint64_t x = t[j] >> 63; t[j] = t[j] << 1 | c; c = x; }
        const uint64_t b = cy_mp_sub(u, t, m, n); cy_mp_sel(t, u, 0 - (uint64_t)(c | !b), n);
    }
    memcpy(r, t, (size_t)n * 8); cy_wipe(t, sizeof t); cy_wipe(u, sizeof u);
}
static uint64_t cy_mp_n0(uint64_t m) { uint64_t v = 1; for (int i = 0; i < 6; i++) v *= 2 - m * v; return 0 - v; }      /* -1/m mod 2^64, m impar (Newton) */
/* a*b/2^(64n) mod m sem a subtracao final: t (n + 2 palavras, de quem chama, sem limite de tamanho) fica com n + 1 palavras, menor que 2m */
static void cy_mp_cios(uint64_t *t, const uint64_t *a, const uint64_t *b, const uint64_t *m, uint64_t n0, int n) {
    memset(t, 0, (size_t)(n + 2) * 8);
    for (int i = 0; i < n; i++) {
        uint64_t c = 0; CyU128 x;
        for (int j = 0; j < n; j++) { x = (CyU128)a[j] * b[i] + t[j] + c; t[j] = (uint64_t)x; c = (uint64_t)(x >> 64); }
        x = (CyU128)t[n] + c; t[n] = (uint64_t)x; t[n + 1] = (uint64_t)(x >> 64);
        const uint64_t q = t[0] * n0;
        x = (CyU128)q * m[0] + t[0]; c = (uint64_t)(x >> 64);
        for (int j = 1; j < n; j++) { x = (CyU128)q * m[j] + t[j] + c; t[j - 1] = (uint64_t)x; c = (uint64_t)(x >> 64); }
        x = (CyU128)t[n] + c; t[n - 1] = (uint64_t)x; t[n] = t[n + 1] + (uint64_t)(x >> 64);
    }
}
typedef struct { int n; uint64_t n0, m[CY_MPMAX], one[CY_MPMAX], rr[CY_MPMAX]; } CyMont;      /* one = R mod m (o 1 em Montgomery), rr = R^2 mod m */
static void cy_mt_mul(uint64_t *r, const uint64_t *a, const uint64_t *b, const CyMont *M) {
    const int n = M->n; uint64_t t[CY_MPMAX + 2], u[CY_MPMAX]; cy_mp_cios(t, a, b, M->m, M->n0, n);
    const uint64_t b2 = cy_mp_sub(u, t, M->m, n); cy_mp_sel(t, u, 0 - (uint64_t)(t[n] | !b2), n);
    memcpy(r, t, (size_t)n * 8);
}
static void cy_mt_add(uint64_t *r, const uint64_t *a, const uint64_t *b, const CyMont *M) {
    uint64_t t[CY_MPMAX], u[CY_MPMAX]; const uint64_t c = cy_mp_add(t, a, b, M->n), d = cy_mp_sub(u, t, M->m, M->n);
    cy_mp_sel(t, u, 0 - (uint64_t)(c | !d), M->n); memcpy(r, t, (size_t)M->n * 8);
}
static void cy_mt_sub(uint64_t *r, const uint64_t *a, const uint64_t *b, const CyMont *M) {
    uint64_t t[CY_MPMAX], u[CY_MPMAX]; const uint64_t c = cy_mp_sub(t, a, b, M->n); cy_mp_add(u, t, M->m, M->n);
    cy_mp_sel(t, u, 0 - c, M->n); memcpy(r, t, (size_t)M->n * 8);
}
static void cy_mt_init(CyMont *M, const uint64_t *m, int n) {      /* m impar, com a palavra mais alta diferente de zero */
    memset(M, 0, sizeof *M); M->n = n; memcpy(M->m, m, (size_t)n * 8);
    M->n0 = cy_mp_n0(m[0]);
    uint64_t w[CY_MPMAX + 1] = {0}; w[n] = 1; cy_mp_mod(M->one, w, n + 1, m, n);
    memcpy(M->rr, M->one, (size_t)n * 8);
    for (int i = 0; i < 64 * n; i++) cy_mt_add(M->rr, M->rr, M->rr, M);
}
static void cy_mt_to(uint64_t *r, const uint64_t *a, const CyMont *M) { cy_mt_mul(r, a, M->rr, M); }
static void cy_mt_from(uint64_t *r, const uint64_t *a, const CyMont *M) { uint64_t o[CY_MPMAX] = {1}; cy_mt_mul(r, a, o, M); }
/* r = a^e, a e r em Montgomery; janela de 4 bits, a tabela inteira e lida a cada passo */
static void cy_mt_pow(uint64_t *r, const uint64_t *a, const uint64_t *e, int en, const CyMont *M) {
    const int n = M->n; uint64_t (*T)[CY_MPMAX] = malloc(16 * sizeof *T), x[CY_MPMAX], y[CY_MPMAX] = {0}; if (!T) die("sem memoria");
    memcpy(T[0], M->one, (size_t)n * 8);
    for (int i = 1; i < 16; i++) cy_mt_mul(T[i], T[i - 1], a, M);
    memcpy(x, M->one, (size_t)n * 8);
    for (int i = en * 16 - 1; i >= 0; i--) {
        for (int k = 0; k < 4; k++) cy_mt_mul(x, x, x, M);
        const uint64_t w = e[i / 16] >> 4 * (i % 16) & 15;
        for (uint64_t k = 0; k < 16; k++) cy_mp_sel(y, T[k], 0 - (uint64_t)(((k ^ w) - 1) >> 63), n);
        cy_mt_mul(x, x, y, M);
    }
    memcpy(r, x, (size_t)n * 8); cy_wipe(T, 16 * sizeof *T); free(T); cy_wipe(x, sizeof x); cy_wipe(y, sizeof y);
}
static void cy_mt_inv(uint64_t *r, const uint64_t *a, const CyMont *M) {      /* modulo primo: a^(m-2) */
    uint64_t e[CY_MPMAX], two[CY_MPMAX] = {2}; cy_mp_sub(e, M->m, two, M->n); cy_mt_pow(r, a, e, M->n, M);
}
