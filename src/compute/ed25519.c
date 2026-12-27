/* ---------- compute: curve25519: X25519 (RFC 7748) e Ed25519 (RFC 8032) ----------
 * Corpo 2^255 - 19 em cinco palavras de 51 bits; escada de Montgomery e soma completa de Edwards, sem desvio que dependa de segredo. */
typedef uint64_t CyFe[5];
#define CY_M51 0x7FFFFFFFFFFFFull
static void cy_fe_carry(uint64_t *r) { for (int k = 0; k < 2; k++) { uint64_t c = 0; for (int i = 0; i < 5; i++) { r[i] += c; c = r[i] >> 51; r[i] &= CY_M51; } r[0] += 19 * c; } }
static void cy_fe_add(uint64_t *r, const uint64_t *a, const uint64_t *b) { for (int i = 0; i < 5; i++) r[i] = a[i] + b[i]; cy_fe_carry(r); }
static void cy_fe_sub(uint64_t *r, const uint64_t *a, const uint64_t *b) { for (int i = 0; i < 5; i++) r[i] = a[i] + (i ? 0x1FFFFFFFFFFFFCull : 0x1FFFFFFFFFFFB4ull) - b[i]; cy_fe_carry(r); }      /* soma 4p antes: nunca negativo */
static void cy_fe_mul(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    CyU128 t[5] = {0};
    for (int i = 0; i < 5; i++) for (int j = 0; j < 5; j++) t[(i + j) % 5] += (CyU128)a[i] * (i + j > 4 ? 19 * b[j] : b[j]);
    CyU128 c = 0; uint64_t o[5];
    for (int i = 0; i < 5; i++) { t[i] += c; o[i] = (uint64_t)t[i] & CY_M51; c = t[i] >> 51; }
    c = c * 19 + o[0]; o[0] = (uint64_t)c & CY_M51; o[1] += (uint64_t)(c >> 51);
    memcpy(r, o, 40);
}
static void cy_fe_sel(uint64_t *r, const uint64_t *a, uint64_t m) { for (int i = 0; i < 5; i++) r[i] = (a[i] & m) | (r[i] & ~m); }
static void cy_fe_rd(uint64_t *r, const uint8_t *p) {      /* ignora o bit 255 */
    const uint64_t a = cy_r64le(p), b = cy_r64le(p + 8), c = cy_r64le(p + 16), d = cy_r64le(p + 24);
    r[0] = a & CY_M51; r[1] = (a >> 51 | b << 13) & CY_M51; r[2] = (b >> 38 | c << 26) & CY_M51; r[3] = (c >> 25 | d << 39) & CY_M51; r[4] = d >> 12 & CY_M51;
}
static void cy_fe_wr(const uint64_t *a, uint8_t *p) {
    uint64_t t[5], u[5]; memcpy(t, a, 40); cy_fe_carry(t); cy_fe_carry(t);
    uint64_t c = 19; for (int i = 0; i < 5; i++) { u[i] = t[i] + c; c = u[i] >> 51; u[i] &= CY_M51; }      /* t + 19 passa de 2^255 quando t >= p */
    cy_fe_sel(t, u, 0 - c);
    cy_w64le(p, t[0] | t[1] << 51); cy_w64le(p + 8, t[1] >> 13 | t[2] << 38); cy_w64le(p + 16, t[2] >> 26 | t[3] << 25); cy_w64le(p + 24, t[3] >> 39 | t[4] << 12);
}
/* a^(2^k - c): expoentes publicos; bits 254..0 dados por "todos 1 menos os baixos" */
static void cy_fe_pow(uint64_t *r, const uint64_t *a, int top, unsigned low) {      /* expoente: bits top..8 = 1, byte baixo = low */
    CyFe x = {1}; for (int i = top; i >= 0; i--) { cy_fe_mul(x, x, x); if (i >= 8 || (low >> i & 1)) cy_fe_mul(x, x, a); }
    memcpy(r, x, 40);
}
static void cy_fe_inv(uint64_t *r, const uint64_t *a) { cy_fe_pow(r, a, 254, 0xEB); }      /* p - 2 */
static int cy_x25519(uint8_t *out, const uint8_t *priv, const uint8_t *u) {      /* 0 = segredo todo zero (ponto de ordem baixa) */
    uint8_t k[32]; memcpy(k, priv, 32); k[0] &= 248; k[31] = (uint8_t)((k[31] & 127) | 64);
    CyFe x1, x2 = {1}, z2 = {0}, x3, z3 = {1}, a, b, c, d, e, t; const CyFe a24 = {121665}; cy_fe_rd(x1, u); memcpy(x3, x1, 40);
    uint64_t sw = 0;
    for (int i = 254; i >= 0; i--) {
        const uint64_t b1 = k[i / 8] >> (i % 8) & 1, m = 0 - (sw ^ b1); sw = b1;
        for (int j = 0; j < 5; j++) { uint64_t v = (x2[j] ^ x3[j]) & m; x2[j] ^= v; x3[j] ^= v; v = (z2[j] ^ z3[j]) & m; z2[j] ^= v; z3[j] ^= v; }
        cy_fe_add(a, x2, z2); cy_fe_sub(b, x2, z2); cy_fe_add(c, x3, z3); cy_fe_sub(d, x3, z3);
        cy_fe_mul(d, d, a); cy_fe_mul(c, c, b); cy_fe_add(x3, d, c); cy_fe_mul(x3, x3, x3); cy_fe_sub(z3, d, c); cy_fe_mul(z3, z3, z3); cy_fe_mul(z3, z3, x1);
        cy_fe_mul(a, a, a); cy_fe_mul(b, b, b); cy_fe_mul(x2, a, b); cy_fe_sub(e, a, b); cy_fe_mul(t, e, a24); cy_fe_add(t, t, a); cy_fe_mul(z2, e, t);
    }
    const uint64_t m = 0 - sw; cy_fe_sel(x2, x3, m); cy_fe_sel(z2, z3, m);
    cy_fe_inv(z2, z2); cy_fe_mul(x2, x2, z2); cy_fe_wr(x2, out);
    uint8_t z = 0; for (int i = 0; i < 32; i++) z |= out[i];
    cy_wipe(k, 32); cy_wipe(x2, 40); cy_wipe(z2, 40); cy_wipe(x3, 40); cy_wipe(z3, 40);
    return z != 0;
}
typedef struct { CyFe x, y, z, t; } CyEd;
static void cy_ed_k(uint64_t *d2, uint64_t *sq) {      /* 2d e raiz de -1, calculados: d = -121665/121666; raiz = 2^((p-1)/4) */
    const CyFe z = {0}, a = {121665}, b = {121666}; CyFe t;
    if (d2) { cy_fe_inv(t, b); cy_fe_mul(t, t, a); cy_fe_sub(t, z, t); cy_fe_add(d2, t, t); }
    if (sq) { const CyFe two = {2}; cy_fe_pow(sq, two, 252, 0xFB); }
}
static const uint64_t *cy_ed_d2(void) { static CyFe d; if (!d[0]) cy_ed_k(d, NULL); return d; }
static void cy_ed_add(CyEd *r, const CyEd *p, const CyEd *q) {
    CyFe a, b, c, d, e, f, g, h, t;
    cy_fe_sub(a, p->y, p->x); cy_fe_sub(t, q->y, q->x); cy_fe_mul(a, a, t); cy_fe_add(b, p->y, p->x); cy_fe_add(t, q->y, q->x); cy_fe_mul(b, b, t);
    cy_fe_mul(c, p->t, q->t); cy_fe_mul(c, c, cy_ed_d2()); cy_fe_mul(d, p->z, q->z); cy_fe_add(d, d, d);
    cy_fe_sub(e, b, a); cy_fe_sub(f, d, c); cy_fe_add(g, d, c); cy_fe_add(h, b, a);
    cy_fe_mul(r->x, e, f); cy_fe_mul(r->y, g, h); cy_fe_mul(r->t, e, h); cy_fe_mul(r->z, f, g);
}
static void cy_ed_id(CyEd *r) { memset(r, 0, sizeof *r); r->y[0] = r->z[0] = 1; }
static void cy_ed_mul(CyEd *r, const CyEd *p, const uint8_t *k) {      /* k: 32 bytes, menor primeiro */
    CyEd R, S; cy_ed_id(&R);
    for (int i = 255; i >= 0; i--) {
        cy_ed_add(&R, &R, &R); cy_ed_add(&S, &R, p);
        const uint64_t m = 0 - (uint64_t)(k[i / 8] >> (i % 8) & 1); cy_fe_sel(R.x, S.x, m); cy_fe_sel(R.y, S.y, m); cy_fe_sel(R.z, S.z, m); cy_fe_sel(R.t, S.t, m);
    }
    *r = R; cy_wipe(&R, sizeof R); cy_wipe(&S, sizeof S);
}
static void cy_ed_enc(const CyEd *p, uint8_t *o) { CyFe zi, x, y; uint8_t b[32]; cy_fe_inv(zi, p->z); cy_fe_mul(x, p->x, zi); cy_fe_mul(y, p->y, zi); cy_fe_wr(y, o); cy_fe_wr(x, b); o[31] |= (uint8_t)((b[0] & 1) << 7); }
static int cy_fe_sqrt(uint64_t *x, const uint64_t *u, const uint64_t *v) {      /* x = raiz de u / v; 0 = nao e quadrado */
    CyFe v3, t; uint8_t a[32], b[32];
    cy_fe_mul(v3, v, v); cy_fe_mul(v3, v3, v); cy_fe_mul(t, v3, v3); cy_fe_mul(t, t, v); cy_fe_mul(t, t, u);      /* u v^7 */
    cy_fe_pow(t, t, 251, 0xFD); cy_fe_mul(t, t, u); cy_fe_mul(x, t, v3);      /* (p - 5) / 8 */
    cy_fe_mul(t, x, x); cy_fe_mul(t, t, v); cy_fe_wr(t, a); cy_fe_wr(u, b);
    if (!memcmp(a, b, 32)) return 1;
    const CyFe z = {0}; cy_fe_sub(t, z, u); cy_fe_wr(t, b); if (memcmp(a, b, 32)) return 0;
    CyFe sq; cy_ed_k(NULL, sq); cy_fe_mul(x, x, sq); return 1;
}
static int cy_ed_dec(CyEd *p, const uint8_t *s) {      /* recusa y >= p e x = 0 com sinal */
    CyFe y, u, v, x, t, one = {1}, d; uint8_t a[32], b[32]; const int sg = s[31] >> 7;
    cy_fe_rd(y, s); cy_fe_wr(y, a); memcpy(b, s, 32); b[31] &= 127; if (memcmp(a, b, 32)) return 0;
    CyFe half; const CyFe two = {2}; cy_fe_inv(half, two); cy_fe_mul(d, cy_ed_d2(), half);
    cy_fe_mul(t, y, y); cy_fe_sub(u, t, one); cy_fe_mul(v, t, d); cy_fe_add(v, v, one);      /* x^2 = u / v */
    if (!cy_fe_sqrt(x, u, v)) return 0;
    cy_fe_wr(x, a);
    int z = 1; for (int i = 0; i < 32; i++) if (a[i]) z = 0;
    if (z && sg) return 0;
    if ((a[0] & 1) != sg) { const CyFe zz = {0}; cy_fe_sub(x, zz, x); }
    memcpy(p->x, x, 40); memcpy(p->y, y, 40); memset(p->z, 0, 40); p->z[0] = 1; cy_fe_mul(p->t, x, y);
    return 1;
}
static const CyEd *cy_ed_base(void) { static CyEd B; static int on; if (!on) { uint8_t b[32]; memset(b, 0x66, 32); b[0] = 0x58; cy_ed_dec(&B, b); on = 1; } return &B; }      /* y = 4/5 */
static const uint64_t CY_EDL[4] = { 0x5812631a5cf5d3edull, 0x14def9dea2f79cd6ull, 0, 0x1000000000000000ull };
static void cy_le_rd(uint64_t *w, const uint8_t *p, int n) { for (int i = 0; i < n; i++) w[i] = cy_r64le(p + 8 * i); }
static void cy_ed_hmod(uint64_t *r, const CyStr *in, int k) {      /* SHA-512 das partes, mod L */
    uint8_t h[64]; uint64_t w[8]; CyHash c; cy_hash_init(&c, CYH_SHA512); for (int i = 0; i < k; i++) cy_hash_add(&c, in[i].p, in[i].n);
    cy_hash_end(&c, h); cy_le_rd(w, h, 8); cy_mp_mod(r, w, 8, CY_EDL, 4); cy_wipe(h, 64); cy_wipe(w, 64);
}
static void cy_ed_wr(const uint64_t *r, uint8_t *o) { for (int i = 0; i < 4; i++) cy_w64le(o + 8 * i, r[i]); }
static void cy_ed_expand(const uint8_t *seed, uint8_t *h) { cy_hash(CYH_SHA512, seed, 32, h); h[0] &= 248; h[31] = (uint8_t)((h[31] & 127) | 64); }
static void cy_ed_pub(const uint8_t *seed, uint8_t *pub) { uint8_t h[64]; CyEd A; cy_ed_expand(seed, h); cy_ed_mul(&A, cy_ed_base(), h); cy_ed_enc(&A, pub); cy_wipe(h, 64); }
static void cy_ed_sign(const uint8_t *seed, const uint8_t *msg, size_t n, uint8_t *sig) {
    uint8_t h[64], pub[32], rb[32]; uint64_t r[4], k[4], a[4], w[9]; CyEd R;
    cy_ed_expand(seed, h); cy_ed_mul(&R, cy_ed_base(), h); cy_ed_enc(&R, pub);
    const CyStr i1[2] = { {h + 32, 32}, {msg, n} }; cy_ed_hmod(r, i1, 2); cy_ed_wr(r, rb); cy_ed_mul(&R, cy_ed_base(), rb); cy_ed_enc(&R, sig);
    const CyStr i2[3] = { {sig, 32}, {pub, 32}, {msg, n} }; cy_ed_hmod(k, i2, 3);
    cy_le_rd(a, h, 4); cy_mp_mul(w, k, 4, a, 4); w[8] = 0;      /* s = r + k a mod L */
    uint64_t rw[9] = { r[0], r[1], r[2], r[3] }; cy_mp_add(w, w, rw, 9); cy_mp_mod(k, w, 9, CY_EDL, 4); cy_ed_wr(k, sig + 32);
    cy_wipe(h, 64); cy_wipe(rb, 32); cy_wipe(r, 32); cy_wipe(rw, sizeof rw); cy_wipe(a, 32); cy_wipe(w, sizeof w);
}
static int cy_ed_prime(const CyEd *A) {      /* A nao e o neutro e L A e: chave do subgrupo primo, sem parte de ordem baixa */
    uint8_t l[32], b[32]; const uint8_t one[32] = {1}; CyEd T; cy_ed_enc(A, b); if (!memcmp(b, one, 32)) return 0;
    cy_ed_wr(CY_EDL, l); cy_ed_mul(&T, A, l); cy_ed_enc(&T, b); return !memcmp(b, one, 32);
}
static int cy_ed_verify(const uint8_t *pub, const uint8_t *msg, size_t n, const uint8_t *sig) {
    CyEd A, S, K; uint64_t s[4], k[4]; uint8_t b[32]; const CyFe z = {0};
    cy_le_rd(s, sig + 32, 4); if (!cy_mp_lt(s, CY_EDL, 4) || !cy_ed_dec(&A, pub) || !cy_ed_prime(&A)) return 0;
    cy_fe_sub(A.x, z, A.x); cy_fe_sub(A.t, z, A.t);
    const CyStr in[3] = { {sig, 32}, {pub, 32}, {msg, n} }; cy_ed_hmod(k, in, 3); cy_ed_wr(k, b);
    cy_ed_mul(&S, cy_ed_base(), sig + 32); cy_ed_mul(&K, &A, b); cy_ed_add(&S, &S, &K); cy_ed_enc(&S, b);      /* R = sB - kA */
    return !memcmp(b, sig, 32);
}
