/* ---------- compute/chain_base.c: base da parte de blockchain (docs/compute/blockchain.md) ----------
 * Entrada em JSON, bytes, hashes (Keccak-256, SHA-256 duplo, RIPEMD-160, SHA-512/HMAC), inteiros de 256 bits, RLP, Base58Check e Bech32.
 * AVISO: codigo didatico, nao auditado, sem tempo constante. Tudo roda em simulacao local: nada aqui abre conexao, gera chave
 * ou assina. Prefixo bc_ em tudo. Assinaturas e provas ficam com outro modulo: os pontos de ligacao sao os ponteiros abaixo. */
#include <stddef.h>
typedef struct { const char *a, *z; } BcSpan;
typedef struct { uint8_t *p; size_t n, cap; } BcBytes;
typedef struct { uint64_t w[4]; } BcU;               /* inteiro sem sinal de 256 bits, w[0] e o menos significativo */
typedef unsigned __int128 BcU128;

/* pontos de ligacao (NULL = nao ligado; quem usa diz na saida que nao conferiu) */
enum { BC_SIG_ECDSA = 1, BC_SIG_SCHNORR = 2, BC_SIG_BLS = 3 };
typedef int (*BcSigVerify)(int scheme, const uint8_t *pub, size_t npub, const uint8_t msg[32], const uint8_t *sig, size_t nsig);
typedef int (*BcPubkey)(const uint8_t priv[32], uint8_t pub33[33]);                        /* secp256k1, forma comprimida */
typedef int (*BcProofVerify)(const uint8_t *proof, size_t n, const uint8_t pre[32], const uint8_t post[32], const uint8_t batch[32]);
static BcSigVerify g_bc_sig_verify;
static BcPubkey g_bc_pubkey;
static BcProofVerify g_bc_proof_verify;

/* contexto de uma operacao: saida, erro e a memoria que ela pediu (solta no fim, mesmo quando ha erro) */
typedef struct { Buf out; char err[240]; void **mem; int nm, cm; } Bc;
static void *bc_alloc(Bc *b, size_t n) {
    void *p = calloc(1, n ? n : 1); if (!p) die("sem memoria");
    if (b->nm == b->cm) { b->cm = b->cm ? 2 * b->cm : 32; b->mem = realloc(b->mem, sizeof(void *) * (size_t)b->cm); if (!b->mem) die("sem memoria"); }
    return b->mem[b->nm++] = p;
}
static void bc_release(Bc *b) { for (int i = 0; i < b->nm; i++) free(b->mem[i]); free(b->mem); free(b->out.p); memset(b, 0, sizeof *b); }
__attribute__((format(printf, 2, 3))) static void bc_p(Bc *b, const char *f, ...) {
    char t[2048]; va_list v; va_start(v, f); const int n = vsnprintf(t, sizeof t, f, v); va_end(v);
    if (n > 0) buf_add(&b->out, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
__attribute__((format(printf, 2, 3))) static int bc_fail(Bc *b, const char *f, ...) {
    if (!b->err[0]) { va_list v; va_start(v, f); vsnprintf(b->err, sizeof b->err, f, v); va_end(v); }
    return 0;
}

/* ---- bytes e hexadecimal ---- */
static void bc_add(BcBytes *b, const void *p, size_t n) {
    if (b->n + n > b->cap) { size_t c = b->cap ? b->cap : 64; while (c < b->n + n) c *= 2; b->p = realloc(b->p, c); if (!b->p) die("sem memoria"); b->cap = c; }
    if (n) memcpy(b->p + b->n, p, n);
    b->n += n;
}
static void bc_put(BcBytes *b, unsigned c) { const uint8_t x = (uint8_t)c; bc_add(b, &x, 1); }
static void bc_le(BcBytes *b, uint64_t v, int n) { for (int i = 0; i < n; i++) bc_put(b, (unsigned)(v >> (8 * i)) & 255); }
static void bc_bfree(BcBytes *b) { free(b->p); memset(b, 0, sizeof *b); }
static uint8_t *bc_own(Bc *b, BcBytes *x) { uint8_t *p = bc_alloc(b, x->n); if (x->n) memcpy(p, x->p, x->n); bc_bfree(x); return p; }
static int bc_hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int bc_unhex_n(const char *s, size_t n, BcBytes *o) {
    if (n >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { s += 2; n -= 2; }
    if (n & 1) return 0;
    for (size_t i = 0; i < n; i += 2) { const int h = bc_hexv((unsigned char)s[i]), l = bc_hexv((unsigned char)s[i + 1]); if (h < 0 || l < 0) return 0; bc_put(o, (unsigned)(h << 4 | l)); }
    return 1;
}
static char *bc_hexs(const uint8_t *p, size_t n, char *o) { for (size_t i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", p[i]); o[2 * n] = 0; return o; }
static void bc_phex(Bc *b, const uint8_t *p, size_t n) { char t[3]; for (size_t i = 0; i < n; i++) { snprintf(t, 3, "%02x", p[i]); buf_add(&b->out, t, 2); } }
static void bc_rev(uint8_t *p, size_t n) { for (size_t i = 0; i < n / 2; i++) { const uint8_t t = p[i]; p[i] = p[n - 1 - i]; p[n - 1 - i] = t; } }

/* ---- leitura da entrada em JSON (sobre ct_skip e ct_find de tools/common.c) ---- */
static BcSpan bc_trim(BcSpan s) { while (s.a < s.z && isspace((unsigned char)*s.a)) s.a++; while (s.z > s.a && isspace((unsigned char)s.z[-1])) s.z--; return s; }
static int bc_get(BcSpan o, const char *k, BcSpan *v) {
    if (o.a >= o.z || *o.a != '{') return 0;
    const char *p = o.a + 1; const size_t kl = strlen(k);
    for (;;) {
        while (p < o.z && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= o.z || *p != '"') return 0;
        const char *ks = p + 1, *ke = ct_skip(p, o.z); if (!ke) return 0;
        for (p = ke; p < o.z && (isspace((unsigned char)*p) || *p == ':'); p++) {}
        const char *e = ct_skip(p, o.z); if (!e) return 0;
        if ((size_t)(ke - 1 - ks) == kl && !memcmp(ks, k, kl)) { if (e - p == 4 && !memcmp(p, "null", 4)) return 0; *v = (BcSpan){p, e}; return 1; }
        p = e;
    }
}
/* percorre um vetor: *it comeca em arr.a; 1 enquanto ha item */
static int bc_next(BcSpan arr, const char **it, BcSpan *v) {
    if (arr.a >= arr.z || *arr.a != '[') return 0;
    const char *p = *it == arr.a ? arr.a + 1 : *it;
    while (p < arr.z && (isspace((unsigned char)*p) || *p == ',')) p++;
    if (p >= arr.z || *p == ']') return 0;
    const char *e = ct_skip(p, arr.z); if (!e || e == p) return 0;
    *v = (BcSpan){p, e}; *it = e; return 1;
}
static int bc_len(BcSpan arr) { const char *it = arr.a; BcSpan v; int n = 0; while (bc_next(arr, &it, &v)) n++; return n; }
static int bc_at(BcSpan arr, int i, BcSpan *v) { const char *it = arr.a; while (bc_next(arr, &it, v)) if (!i--) return 1; return 0; }
/* texto de um valor (numero e booleano viram o proprio texto) */
static char *bc_txt(Bc *b, BcSpan v) {
    if (v.a < v.z && *v.a == '"') { char *t = ct_unquote(v.a, v.z, NULL), *o = bc_alloc(b, strlen(t) + 1); strcpy(o, t); free(t); return o; }
    char *o = bc_alloc(b, (size_t)(v.z - v.a) + 1); memcpy(o, v.a, (size_t)(v.z - v.a)); return o;
}
static char *bc_str(Bc *b, BcSpan o, const char *k, const char *def) { BcSpan v; return bc_get(o, k, &v) ? bc_txt(b, v) : (char *)def; }
static double bc_num(Bc *b, BcSpan o, const char *k, double def) { const char *s = bc_str(b, o, k, NULL); if (!s || !*s) return def; char *e; const double d = strtod(s, &e); if (*e) { bc_fail(b, "%s must be a number", k); return def; } return d; }
/* inteiro entre lo e hi; fora disso e erro */
static long long bc_int(Bc *b, BcSpan o, const char *k, long long def, long long lo, long long hi) {
    const char *s = bc_str(b, o, k, NULL); if (!s || !*s) return def;
    char *e; const long long v = strtoll(s, &e, 0);
    if (*e || v < lo || v > hi) { bc_fail(b, "%s must be an integer from %lld to %lld", k, lo, hi); return def; }
    return v;
}
static int bc_flag(Bc *b, BcSpan o, const char *k, int def) { const char *s = bc_str(b, o, k, NULL); return !s ? def : !strcmp(s, "true") || !strcmp(s, "1"); }
/* bytes em hexadecimal; want > 0 exige o tamanho */
static int bc_hexarg(Bc *b, BcSpan v, const char *what, int want, BcBytes *o) {
    const char *s = bc_txt(b, v); BcBytes t = {0};
    if (!bc_unhex_n(s, strlen(s), &t)) { bc_bfree(&t); return bc_fail(b, "%s is not valid hexadecimal", what); }
    if (want > 0 && t.n != (size_t)want) { const size_t n = t.n; bc_bfree(&t); return bc_fail(b, "%s must have %d bytes, got %zu", what, want, n); }
    o->n = t.n; o->p = bc_own(b, &t); o->cap = 0; return 1;
}
static int bc_hexkey(Bc *b, BcSpan o, const char *k, int want, BcBytes *r) { BcSpan v; if (!bc_get(o, k, &v)) return bc_fail(b, "missing %s", k); return bc_hexarg(b, v, k, want, r); }
/* dado livre: 0x... e hexadecimal, o resto e o proprio texto */
static int bc_data(Bc *b, BcSpan v, const char *what, BcBytes *o) {
    const char *s = bc_txt(b, v);
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return bc_hexarg(b, v, what, 0, o);
    o->p = (uint8_t *)s; o->n = strlen(s); o->cap = 0; return 1;
}

/* conjunto de bits */
static int bc_has(const uint64_t *s, int i) { return s[i / 64] >> (i % 64) & 1; }
static void bc_set(uint64_t *s, int i) { s[i / 64] |= 1ull << (i % 64); }

/* confere {signature, public_key} da entrada contra o resumo, se houver verificador ligado; sem ele, diz que nao conferiu */
static int bc_sig_note(Bc *b, BcSpan in, int scheme, const uint8_t h[32]) {
    BcSpan v; BcBytes s, p; if (!bc_get(in, "signature", &v)) return 1;
    if (!bc_hexarg(b, v, "signature", 0, &s) || !bc_hexkey(b, in, "public_key", 0, &p)) return 0;
    if (!g_bc_sig_verify) bc_p(b, "\nsignature: NOT CHECKED, no verifier is linked (signature module, g_bc_sig_verify)"); else bc_p(b, "\nsignature: %s", g_bc_sig_verify(scheme, p.p, p.n, h, s.p, s.n) ? "valid" : "INVALID");
    return 1;
}

/* ---- gerador das simulacoes: deterministico pela semente, SEM valor criptografico ---- */
static uint64_t bc_rand(uint64_t *s) { uint64_t z = (*s += 0x9E3779B97F4A7C15ull); z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; return z ^ z >> 31; }
static double bc_rnd01(uint64_t *s) { return (double)(bc_rand(s) >> 11) / 9007199254740992.0; }
static int bc_rndn(uint64_t *s, int n) { return (int)(bc_rand(s) % (uint64_t)n); }

/* ---- hashes ---- */
static void bc_keccak(const void *data, size_t n, uint8_t pad, uint8_t out[32]) {
    static const uint64_t RC[24] = {
        0x0000000000000001ull, 0x0000000000008082ull, 0x800000000000808aull, 0x8000000080008000ull, 0x000000000000808bull, 0x0000000080000001ull,
        0x8000000080008081ull, 0x8000000000008009ull, 0x000000000000008aull, 0x0000000000000088ull, 0x0000000080008009ull, 0x000000008000000aull,
        0x000000008000808bull, 0x800000000000008bull, 0x8000000000008089ull, 0x8000000000008003ull, 0x8000000000008002ull, 0x8000000000000080ull,
        0x000000000000800aull, 0x800000008000000aull, 0x8000000080008081ull, 0x8000000000008080ull, 0x0000000080000001ull, 0x8000000080008008ull };
    static const uint8_t rot[24] = {1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44};
    static const uint8_t pil[24] = {10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1};
    uint64_t s[25] = {0}; const uint8_t *p = data; const size_t rate = 136;
    for (int last = 0; !last;) {
        uint8_t blk[136];
        if (n >= rate) { memcpy(blk, p, rate); p += rate; n -= rate; }
        else { memset(blk, 0, rate); if (n) memcpy(blk, p, n); blk[n] = pad; blk[rate - 1] |= 0x80; last = 1; }
        for (size_t i = 0; i < rate; i++) s[i / 8] ^= (uint64_t)blk[i] << (8 * (i % 8));
        for (int r = 0; r < 24; r++) {
            uint64_t c[5], t;
            for (int i = 0; i < 5; i++) c[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
            for (int i = 0; i < 5; i++) { t = c[(i + 4) % 5] ^ (c[(i + 1) % 5] << 1 | c[(i + 1) % 5] >> 63); for (int j = 0; j < 25; j += 5) s[j + i] ^= t; }
            t = s[1];
            for (int i = 0; i < 24; i++) { const int j = pil[i]; const uint64_t u = s[j]; s[j] = t << rot[i] | t >> (64 - rot[i]); t = u; }
            for (int j = 0; j < 25; j += 5) { for (int i = 0; i < 5; i++) c[i] = s[j + i]; for (int i = 0; i < 5; i++) s[j + i] ^= ~c[(i + 1) % 5] & c[(i + 2) % 5]; }
            s[0] ^= RC[r];
        }
    }
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(s[i / 8] >> (8 * (i % 8)));
}
/* Keccak-256 das redes de conta usa o preenchimento original (0x01); o SHA3-256 do padrao usa 0x06: os resultados sao diferentes */
static void bc_keccak256(const void *d, size_t n, uint8_t o[32]) { bc_keccak(d, n, 0x01, o); }
static void bc_sha3_256(const void *d, size_t n, uint8_t o[32]) { bc_keccak(d, n, 0x06, o); }
static void bc_sha256(const void *data, size_t n, uint8_t out[32]) {       /* sobre sha_block de engine/shards.c */
    Sha s = { { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }, 0, { 0 }, 0 };
    const uint8_t *p = data; uint8_t t[128] = {0}; size_t i = 0;
    for (; i + 64 <= n; i += 64) sha_block(&s, p + i);
    const size_t r = n - i, tot = r + 9 <= 64 ? 64 : 128;
    if (r) memcpy(t, p + i, r);
    t[r] = 0x80;
    for (int k = 0; k < 8; k++) t[tot - 1 - (size_t)k] = (uint8_t)((uint64_t)n * 8 >> (8 * k));
    sha_block(&s, t); if (tot == 128) sha_block(&s, t + 64);
    for (int k = 0; k < 32; k++) out[k] = (uint8_t)(s.h[k / 4] >> (24 - 8 * (k % 4)));
}
static void bc_sha256d(const void *d, size_t n, uint8_t o[32]) { uint8_t t[32]; bc_sha256(d, n, t); bc_sha256(t, 32, o); }
static void bc_ripemd160(const void *data, size_t n, uint8_t out[20]) {
    static const uint8_t R1[80] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15, 7,4,13,1,10,6,15,3,12,0,9,5,2,14,11,8, 3,10,14,4,9,15,8,1,2,7,0,6,13,11,5,12, 1,9,11,10,0,8,12,4,13,3,7,15,14,5,6,2, 4,0,5,9,7,12,2,10,14,1,3,8,11,6,15,13};
    static const uint8_t R2[80] = {5,14,7,0,9,2,11,4,13,6,15,8,1,10,3,12, 6,11,3,7,0,13,5,10,14,15,8,12,4,9,1,2, 15,5,1,3,7,14,6,9,11,8,12,2,10,0,4,13, 8,6,4,1,3,11,15,0,5,12,2,13,9,7,10,14, 12,15,10,4,1,5,8,7,6,2,13,14,0,3,9,11};
    static const uint8_t S1[80] = {11,14,15,12,5,8,7,9,11,13,14,15,6,7,9,8, 7,6,8,13,11,9,7,15,7,12,15,9,11,7,13,12, 11,13,6,7,14,9,13,15,14,8,13,6,5,12,7,5, 11,12,14,15,14,15,9,8,9,14,5,6,8,6,5,12, 9,15,5,11,6,8,13,12,5,12,13,14,11,8,5,6};
    static const uint8_t S2[80] = {8,9,9,11,13,15,15,5,7,7,8,11,14,14,12,6, 9,13,15,7,12,8,9,11,7,7,12,7,6,15,13,11, 9,7,15,11,8,6,6,14,12,13,5,14,13,13,7,5, 15,5,8,11,14,14,6,14,6,9,12,9,12,5,15,8, 8,5,12,9,12,5,14,6,8,13,6,5,15,13,11,11};
    static const uint32_t K1[5] = {0, 0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xa953fd4e}, K2[5] = {0x50a28be6, 0x5c4dd124, 0x6d703ef3, 0x7a6d76e9, 0};
    uint32_t h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    const size_t tot = (n + 9 + 63) / 64 * 64; const uint8_t *d = data;
#define BC_L(x, k) ((x) << (k) | (x) >> (32 - (k)))
#define BC_F(j, x, y, z) ((j) == 0 ? (x) ^ (y) ^ (z) : (j) == 1 ? ((x) & (y)) | (~(x) & (z)) : (j) == 2 ? ((x) | ~(y)) ^ (z) : (j) == 3 ? ((x) & (z)) | ((y) & ~(z)) : (x) ^ ((y) | ~(z)))
    for (size_t o = 0; o < tot; o += 64) {
        uint32_t x[16] = {0};
        for (size_t i = 0; i < 64; i++) {
            const size_t q = o + i;
            const uint8_t c = q < n ? d[q] : q == n ? 0x80 : q >= tot - 8 ? (uint8_t)((uint64_t)n * 8 >> (8 * (q - (tot - 8)))) : 0;
            x[i / 4] |= (uint32_t)c << (8 * (i % 4));
        }
        uint32_t a[5], b[5]; memcpy(a, h, 20); memcpy(b, h, 20);
        for (int i = 0; i < 80; i++) {
            const int j = i / 16;
            uint32_t t = a[0] + BC_F(j, a[1], a[2], a[3]) + x[R1[i]] + K1[j]; t = BC_L(t, S1[i]) + a[4];
            a[0] = a[4]; a[4] = a[3]; a[3] = BC_L(a[2], 10); a[2] = a[1]; a[1] = t;
            t = b[0] + BC_F(4 - j, b[1], b[2], b[3]) + x[R2[i]] + K2[j]; t = BC_L(t, S2[i]) + b[4];
            b[0] = b[4]; b[4] = b[3]; b[3] = BC_L(b[2], 10); b[2] = b[1]; b[1] = t;
        }
        const uint32_t t = h[1] + a[2] + b[3]; h[1] = h[2] + a[3] + b[4]; h[2] = h[3] + a[4] + b[0]; h[3] = h[4] + a[0] + b[1]; h[4] = h[0] + a[1] + b[2]; h[0] = t;
    }
#undef BC_F
#undef BC_L
    for (int i = 0; i < 20; i++) out[i] = (uint8_t)(h[i / 4] >> (8 * (i % 4)));
}
static void bc_hash160(const void *d, size_t n, uint8_t o[20]) { uint8_t t[32]; bc_sha256(d, n, t); bc_ripemd160(t, 32, o); }
/* constantes do SHA-512: parte fracionaria das raizes cubicas (e quadradas) dos primeiros primos, calculadas com inteiros na primeira chamada */
static uint64_t g_bc_k512[80], g_bc_h512[8];
static uint64_t bc_root_frac(unsigned p, int cube) {      /* floor(p^(1/k) * 2^64) mod 2^64, por busca binaria com 256 bits */
    BcU128 lo = 0, hi = (BcU128)32 << 64;
    while (hi - lo > 1) {
        const BcU128 m = lo + (hi - lo) / 2;
        /* m^k comparado com p * 2^(64k), em limbs de 32 bits */
        uint32_t a[3] = {(uint32_t)m, (uint32_t)(m >> 32), (uint32_t)(m >> 64)}, r[10] = {1};
        for (int k = 0; k < (cube ? 3 : 2); k++) {
            uint32_t t[10] = {0};
            for (int i = 0; i < 7; i++) { uint64_t c = 0; for (int j = 0; j < 3; j++) { c += (uint64_t)r[i] * a[j] + t[i + j]; t[i + j] = (uint32_t)c; c >>= 32; } t[i + 3] += (uint32_t)c; }
            memcpy(r, t, sizeof r);
        }
        const int top = cube ? 6 : 4; uint64_t head = (uint64_t)r[top + 1] << 32 | r[top];
        if (head >= p) hi = m; else lo = m;      /* m^k >= p*2^(64k); p nao e potencia exata, entao nao ha empate */
    }
    return (uint64_t)lo;
}
static void bc_sha512_init(void) {
    if (g_bc_k512[0]) return;
    int n = 0;
    for (unsigned p = 2; n < 80; p++) {
        int prime = 1; for (unsigned q = 2; q * q <= p; q++) if (p % q == 0) prime = 0;
        if (!prime) continue;
        if (n < 8) g_bc_h512[n] = bc_root_frac(p, 0);
        g_bc_k512[n++] = bc_root_frac(p, 1);
    }
}
static void bc_sha512(const void *data, size_t n, uint8_t out[64]) {
#define BC_R(x, k) ((x) >> (k) | (x) << (64 - (k)))
    bc_sha512_init();
    uint64_t h[8]; memcpy(h, g_bc_h512, 64);
    const uint8_t *d = data; const size_t tot = (n + 17 + 127) / 128 * 128;
    for (size_t o = 0; o < tot; o += 128) {
        uint64_t w[80] = {0}, a[8];
        for (size_t i = 0; i < 128; i++) { const size_t q = o + i; const uint8_t c = q < n ? d[q] : q == n ? 0x80 : q >= tot - 8 ? (uint8_t)((uint64_t)n * 8 >> (8 * (tot - 1 - q))) : 0; w[i / 8] = w[i / 8] << 8 | c; }
        for (int i = 16; i < 80; i++) w[i] = w[i - 16] + (BC_R(w[i - 15], 1) ^ BC_R(w[i - 15], 8) ^ w[i - 15] >> 7) + w[i - 7] + (BC_R(w[i - 2], 19) ^ BC_R(w[i - 2], 61) ^ w[i - 2] >> 6);
        memcpy(a, h, 64);
        for (int i = 0; i < 80; i++) {
            const uint64_t t1 = a[7] + (BC_R(a[4], 14) ^ BC_R(a[4], 18) ^ BC_R(a[4], 41)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + g_bc_k512[i] + w[i];
            const uint64_t t2 = (BC_R(a[0], 28) ^ BC_R(a[0], 34) ^ BC_R(a[0], 39)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
            memmove(a + 1, a, 56); a[4] += t1; a[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h[i] += a[i];
    }
#undef BC_R
    for (int i = 0; i < 64; i++) out[i] = (uint8_t)(h[i / 8] >> (56 - 8 * (i % 8)));
}
static void bc_hmac512(const uint8_t *key, size_t nk, const uint8_t *msg, size_t n, uint8_t out[64]) {
    uint8_t k[128] = {0}, h[64]; if (nk > 128) bc_sha512(key, nk, k); else if (nk) memcpy(k, key, nk);
    BcBytes t = {0}; for (int i = 0; i < 128; i++) bc_put(&t, k[i] ^ 0x36u);
    bc_add(&t, msg, n); bc_sha512(t.p, t.n, h); t.n = 0;
    for (int i = 0; i < 128; i++) bc_put(&t, k[i] ^ 0x5cu);
    bc_add(&t, h, 64); bc_sha512(t.p, t.n, out); bc_bfree(&t);
}

/* ---- 256 bits ---- */
static BcU bc_u(uint64_t v) { return (BcU){{v, 0, 0, 0}}; }
static int bc_uz(BcU a) { return !(a.w[0] | a.w[1] | a.w[2] | a.w[3]); }
static int bc_ucmp(BcU a, BcU b) { for (int i = 3; i >= 0; i--) if (a.w[i] != b.w[i]) return a.w[i] < b.w[i] ? -1 : 1; return 0; }
static BcU bc_uadd(BcU a, BcU b, int *carry) { BcU128 c = 0; for (int i = 0; i < 4; i++) { c += (BcU128)a.w[i] + b.w[i]; a.w[i] = (uint64_t)c; c >>= 64; } if (carry) *carry = (int)c; return a; }
static BcU bc_usub(BcU a, BcU b) { uint64_t br = 0; for (int i = 0; i < 4; i++) { const BcU128 t = (BcU128)a.w[i] - b.w[i] - br; a.w[i] = (uint64_t)t; br = (uint64_t)(t >> 64) & 1; } return a; }
static void bc_umulw(BcU a, BcU b, uint64_t r[8]) {
    memset(r, 0, 64);
    for (int i = 0; i < 4; i++) { uint64_t c = 0; for (int j = 0; j < 4; j++) { const BcU128 t = (BcU128)a.w[i] * b.w[j] + r[i + j] + c; r[i + j] = (uint64_t)t; c = (uint64_t)(t >> 64); } r[i + 4] = c; }
}
static BcU bc_umul(BcU a, BcU b, int *over) { uint64_t r[8]; bc_umulw(a, b, r); if (over) *over = (r[4] | r[5] | r[6] | r[7]) != 0; BcU o; memcpy(o.w, r, 32); return o; }
static BcU bc_ushl(BcU a, unsigned n) { BcU r = {{0}}; if (n < 256) for (int i = 3; i >= 0; i--) { const int k = i - (int)(n / 64); if (k >= 0) r.w[i] = a.w[k] << (n % 64); if (n % 64 && k >= 1) r.w[i] |= a.w[k - 1] >> (64 - n % 64); } return r; }
static BcU bc_ushr(BcU a, unsigned n) { BcU r = {{0}}; if (n < 256) for (int i = 0; i < 4; i++) { const int k = i + (int)(n / 64); if (k < 4) r.w[i] = a.w[k] >> (n % 64); if (n % 64 && k < 3) r.w[i] |= a.w[k + 1] << (64 - n % 64); } return r; }
/* resto (e os 256 bits baixos do quociente) de um numero de 512 bits: divisao longa de Knuth (algoritmo D) em limbos de 64 bits.
 * Divisor zero devolve zero, como na maquina de contrato */
static BcU bc_udivw(const uint64_t n[8], BcU d, BcU *rem) {
    BcU q = {{0}}, r = {{0}}; int k = 4; while (k && !d.w[k - 1]) k--;
    if (k) {
        const int s = __builtin_clzll(d.w[k - 1]); uint64_t v[4], u[9]; for (int i = k - 1; i >= 0; i--) v[i] = d.w[i] << s | (s && i ? d.w[i - 1] >> (64 - s) : 0);
        u[8] = s ? n[7] >> (64 - s) : 0; for (int i = 7; i >= 0; i--) u[i] = n[i] << s | (s && i ? n[i - 1] >> (64 - s) : 0);
        for (int j = 8 - k; j >= 0; j--) {
            const BcU128 t = (BcU128)u[j + k] << 64 | u[j + k - 1]; BcU128 qh, rh;
            if (u[j + k] >= v[k - 1]) { qh = ~(uint64_t)0; rh = t - qh * v[k - 1]; } else { qh = t / v[k - 1]; rh = t % v[k - 1]; }
            while (k > 1 && !(rh >> 64) && qh * v[k - 2] > (rh << 64 | u[j + k - 2])) { qh--; rh += v[k - 1]; }
            uint64_t c = 0, br = 0; for (int i = 0; i < k; i++) { const BcU128 p = qh * v[i] + c, x = (BcU128)u[i + j] - (uint64_t)p - br; c = (uint64_t)(p >> 64); u[i + j] = (uint64_t)x; br = (uint64_t)(x >> 64) & 1; }
            const BcU128 x = (BcU128)u[j + k] - c - br; u[j + k] = (uint64_t)x;
            if (x >> 64) { qh--; BcU128 a = 0; for (int i = 0; i < k; i++) { a += (BcU128)u[i + j] + v[i]; u[i + j] = (uint64_t)a; a >>= 64; } u[j + k] += (uint64_t)a; }
            if (j < 4) q.w[j] = (uint64_t)qh;
        }
        for (int i = 0; i < k; i++) r.w[i] = u[i] >> s | (s ? u[i + 1] << (64 - s) : 0);
    }
    if (rem) *rem = r;
    return q;
}
static BcU bc_udiv(BcU a, BcU d, BcU *rem) { uint64_t n[8] = {a.w[0], a.w[1], a.w[2], a.w[3]}; return bc_udivw(n, d, rem); }
static BcU bc_umulmod(BcU a, BcU b, BcU m) { uint64_t n[8]; BcU r; bc_umulw(a, b, n); bc_udivw(n, m, &r); return r; }
static BcU bc_uaddmod(BcU a, BcU b, BcU m) { int c; uint64_t n[8] = {0}; BcU r; a = bc_uadd(a, b, &c); memcpy(n, a.w, 32); n[4] = (uint64_t)c; bc_udivw(n, m, &r); return r; }
static BcU bc_upowmod(BcU a, BcU e, BcU m) { BcU r = bc_u(1); for (int i = 255; i >= 0; i--) { r = bc_umulmod(r, r, m); if (e.w[i / 64] >> (i % 64) & 1) r = bc_umulmod(r, a, m); } return r; }
static BcU bc_ube(const uint8_t *p, size_t n) { BcU r = {{0}}; for (size_t i = 0; i < n && i < 32; i++) r.w[i / 8] |= (uint64_t)p[n - 1 - i] << (8 * (i % 8)); return r; }
static void bc_ube32(BcU a, uint8_t o[32]) { for (int i = 0; i < 32; i++) o[31 - i] = (uint8_t)(a.w[i / 8] >> (8 * (i % 8))); }
static int bc_uparse(const char *s, BcU *o) {      /* decimal ou 0x; 0 se invalido ou maior que 256 bits */
    BcU r = {{0}}; const int hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X'); if (hex) s += 2;
    if (!*s) return 0;
    for (; *s; s++) {
        const int d = bc_hexv((unsigned char)*s); if (d < 0 || (!hex && d > 9)) return 0;
        int ov, c; r = bc_umul(r, bc_u(hex ? 16 : 10), &ov); r = bc_uadd(r, bc_u((uint64_t)d), &c); if (ov || c) return 0;
    }
    *o = r; return 1;
}
static char *bc_udec(BcU a, char o[80]) {
    char t[80]; int n = 0;
    do { BcU128 r = 0; for (int i = 3; i >= 0; i--) { r = r << 64 | a.w[i]; a.w[i] = (uint64_t)(r / 10); r %= 10; } t[n++] = (char)('0' + (int)r); } while (!bc_uz(a));
    for (int i = 0; i < n; i++) o[i] = t[n - 1 - i];
    o[n] = 0; return o;
}
static double bc_udbl(BcU a) { double r = 0; for (int i = 3; i >= 0; i--) r = r * 18446744073709551616.0 + (double)a.w[i]; return r; }
static BcU bc_uarg(Bc *b, BcSpan o, const char *k, uint64_t def) { BcU r = bc_u(def); const char *s = bc_str(b, o, k, NULL); if (s && !bc_uparse(s, &r)) bc_fail(b, "%s must be a non-negative integer (decimal or 0x, up to 256 bits)", k); return r; }

/* ---- RLP ---- */
static void bc_rlp_head(BcBytes *o, size_t n, int base) {
    if (n < 56) { bc_put(o, (unsigned)(base + (int)n)); return; }
    int k = 0; for (size_t t = n; t; t >>= 8) k++;
    bc_put(o, (unsigned)(base + 55 + k)); while (k--) bc_put(o, (unsigned)(n >> (8 * k)) & 255);
}
static void bc_rlp_str(BcBytes *o, const uint8_t *p, size_t n) { if (n == 1 && p[0] < 0x80) { bc_put(o, p[0]); return; } bc_rlp_head(o, n, 0x80); bc_add(o, p, n); }
static void bc_rlp_u(BcBytes *o, BcU v) { uint8_t t[32]; bc_ube32(v, t); int i = 0; while (i < 32 && !t[i]) i++; bc_rlp_str(o, t + i, (size_t)(32 - i)); }
static void bc_rlp_wrap(BcBytes *o, const BcBytes *in) { bc_rlp_head(o, in->n, 0xc0); bc_add(o, in->p, in->n); }
/* le um item e recusa forma nao canonica: 1 se certo; *list, conteudo em *c, *nc e o tamanho total em *tot */
static int bc_rlp_item(const uint8_t *p, size_t n, int *list, const uint8_t **c, size_t *nc, size_t *tot) {
    if (!n) return 0;
    const uint8_t x = p[0]; *list = x >= 0xc0;
    if (x < 0x80) { *c = p; *nc = 1; *tot = 1; return 1; }
    const unsigned k = x - (x >= 0xc0 ? 0xc0u : 0x80u);
    if (k < 56) { if (n - 1 < k) return 0; *c = p + 1; *nc = k; *tot = 1 + k; return !(x == 0x81 && p[1] < 0x80); }
    const unsigned ll = k - 55; size_t l = 0;
    if (n - 1 < ll || !p[1]) return 0;
    for (unsigned i = 0; i < ll; i++) l = l << 8 | p[1 + i];
    if (l < 56 || n - 1 - ll < l) return 0;
    *c = p + 1 + ll; *nc = l; *tot = 1 + ll + l; return 1;
}

/* ---- Base58Check e Bech32 ---- */
static const char BC_B58[] = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
static int bc_b58enc(const uint8_t *p, size_t n, char *out, size_t cap) {      /* p sem o resumo de conferencia, que e somado aqui */
    uint8_t d[128], h[32]; if (n + 4 > sizeof d) return 0;
    memcpy(d, p, n); bc_sha256d(p, n, h); memcpy(d + n, h, 4); n += 4;
    size_t z = 0; while (z < n && !d[z]) z++;
    char t[200]; size_t k = 0;
    for (size_t s = z; s < n;) { unsigned r = 0; for (size_t i = s; i < n; i++) { r = r << 8 | d[i]; d[i] = (uint8_t)(r / 58); r %= 58; } t[k++] = BC_B58[r]; while (s < n && !d[s]) s++; }
    if (z + k + 1 > cap) return 0;
    memset(out, '1', z); for (size_t i = 0; i < k; i++) out[z + i] = t[k - 1 - i];
    out[z + k] = 0; return 1;
}
static int bc_b58dec(const char *s, uint8_t *out, size_t cap) {      /* tamanho do conteudo, ou -1 */
    uint8_t d[128] = {0}; const size_t L = strlen(s); size_t z = 0; if (L > 170) return -1;
    while (s[z] == '1') z++;
    for (size_t i = z; i < L; i++) { const char *q = strchr(BC_B58, s[i]); if (!q) return -1; unsigned c = (unsigned)(q - BC_B58); for (int j = 127; j >= 0; j--) { c += 58u * d[j]; d[j] = (uint8_t)c; c >>= 8; } if (c) return -1; }
    size_t f = 0; while (f < 128 && !d[f]) f++;
    if (f < z) return -1;
    f -= z; const size_t n = 128 - f; if (n < 4 || n - 4 > cap) return -1;
    uint8_t h[32]; bc_sha256d(d + f, n - 4, h); if (memcmp(h, d + 128 - 4, 4)) return -1;
    memcpy(out, d + f, n - 4); return (int)(n - 4);
}
static const char BC_B32[] = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
static uint32_t bc_b32mod(uint32_t c, int v) { static const uint32_t G[5] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3}; const uint32_t t = c >> 25; c = (c & 0x1ffffff) << 5 ^ (uint32_t)v; for (int i = 0; i < 5; i++) if (t >> i & 1) c ^= G[i]; return c; }
static uint32_t bc_b32hrp(const char *hrp, size_t n) { uint32_t c = 1; for (size_t i = 0; i < n; i++) c = bc_b32mod(c, hrp[i] >> 5); c = bc_b32mod(c, 0); for (size_t i = 0; i < n; i++) c = bc_b32mod(c, hrp[i] & 31); return c; }
/* endereco segwit: versao 0 usa Bech32, 1 em diante Bech32m (constante final diferente) */
static int bc_segwit_enc(const char *hrp, int ver, const uint8_t *prog, size_t n, char *out, size_t cap) {
    uint8_t d[80]; int k = 0; unsigned acc = 0; int bits = 0;
    if (ver < 0 || ver > 16 || n < 2 || n > 40 || (ver == 0 && n != 20 && n != 32) || strlen(hrp) + n * 2 + 12 > cap) return 0;
    d[k++] = (uint8_t)ver;
    for (size_t i = 0; i < n; i++) { acc = acc << 8 | prog[i]; bits += 8; while (bits >= 5) { bits -= 5; d[k++] = acc >> bits & 31; } }
    if (bits) d[k++] = acc << (5 - bits) & 31;
    uint32_t c = bc_b32hrp(hrp, strlen(hrp)); for (int i = 0; i < k; i++) c = bc_b32mod(c, d[i]);
    for (int i = 0; i < 6; i++) c = bc_b32mod(c, 0);
    c ^= ver ? 0x2bc830a3u : 1u;
    int o = sprintf(out, "%s1", hrp); for (int i = 0; i < k; i++) out[o++] = BC_B32[d[i]];
    for (int i = 0; i < 6; i++) out[o++] = BC_B32[c >> (5 * (5 - i)) & 31];
    out[o] = 0; return 1;
}
static int bc_segwit_dec(const char *s, char hrp[16], int *ver, uint8_t prog[40]) {      /* tamanho do programa, ou -1 */
    char t[100]; const size_t L = strlen(s); if (L < 8 || L > 90) return -1;
    int up = 0, lo = 0; for (size_t i = 0; i < L; i++) { if (isupper((unsigned char)s[i])) up = 1; if (islower((unsigned char)s[i])) lo = 1; t[i] = (char)tolower((unsigned char)s[i]); }
    t[L] = 0; if (up && lo) return -1;
    const char *sep = strrchr(t, '1'); if (!sep || sep == t || sep - t > 15 || L - (size_t)(sep - t) < 8) return -1;
    const size_t hn = (size_t)(sep - t); memcpy(hrp, t, hn); hrp[hn] = 0;
    uint32_t c = bc_b32hrp(hrp, hn); int n = 0, bits = 0; unsigned acc = 0; const char *e = t + L - 6;
    for (const char *p = sep + 1; *p; p++) {
        const char *q = strchr(BC_B32, *p); if (!q) return -1;
        const int v = (int)(q - BC_B32); c = bc_b32mod(c, v);
        if (p >= e) continue;
        if (p == sep + 1) { *ver = v; continue; }
        acc = (acc << 5 | (unsigned)v) & 0xfff; bits += 5; if (bits >= 8) { bits -= 8; if (n >= 40) return -1; prog[n++] = (uint8_t)(acc >> bits); }
    }
    if (bits >= 5 || (acc & ((1u << bits) - 1)) || *ver > 16 || n < 2 || (*ver == 0 && n != 20 && n != 32) || c != (*ver ? 0x2bc830a3u : 1u)) return -1;
    return n;
}
