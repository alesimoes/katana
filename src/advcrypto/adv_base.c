/* advcrypto/adv_base.c: base do laboratorio de criptografia avancada (katana advcrypto).
 * Nomes adv_ do SHA-256, HMAC, HKDF, Keccak e ChaCha20 (as contas estao em hash.c, kdf.c e aead.c), gerador aleatorio e o arnes de teste.
 * AVISO: codigo de estudo. Nao foi auditado, nao e de tempo constante e nao deve proteger dado real.
 * Tudo aqui tem o prefixo adv_ / Adv para nao colidir com as outras partes da unidade de compilacao. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- arnes de teste: cada verificacao conta; a falha diz o grupo e o nome ---- */
static int adv_t_n, adv_t_fail, adv_t_verbose;
static const char *adv_t_group = "";
static void adv_check(int ok, const char *name) {
    adv_t_n++;
    if (!ok) { adv_t_fail++; printf("  FAIL [%s] %s\n", adv_t_group, name); }
    else if (adv_t_verbose) printf("  ok   [%s] %s\n", adv_t_group, name);
}

/* ---- hex ---- */
static int adv_hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
/* le hex (ignora espacos); devolve o numero de bytes gravados */
static int adv_unhex(const char *s, uint8_t *out, int max) {
    int n = 0, hi = -1;
    for (; *s; s++) {
        int v = adv_hexval((unsigned char)*s);
        if (v < 0) continue;
        if (hi < 0) hi = v; else { if (n < max) out[n++] = (uint8_t)(hi << 4 | v); hi = -1; }
    }
    return n;
}
static void adv_hex(const uint8_t *b, int n, char *out) {
    static const char *d = "0123456789abcdef";
    for (int i = 0; i < n; i++) { out[2 * i] = d[b[i] >> 4]; out[2 * i + 1] = d[b[i] & 15]; }
    out[2 * n] = 0;
}
/* compara bytes com um texto hex */
static int adv_eqhex(const uint8_t *b, int n, const char *hex) {
    uint8_t t[1024];
    int m = adv_unhex(hex, t, (int)sizeof t);
    return m == n && memcmp(b, t, (size_t)n) == 0;
}

/* ---- nomes adv_ das primitivas de compute/hash.c, kdf.c e aead.c: SHA-256 (FIPS 180-4), HMAC (RFC 2104), HKDF (RFC 5869) ---- */
typedef CyHash AdvSha256;      /* copiar o estado bifurca o resumo; final apaga o estado */
static void adv_sha256_init(AdvSha256 *s) { cy_hash_init(s, CYH_SHA256); }
static void adv_sha256_update(AdvSha256 *s, const void *d, size_t n) { cy_hash_add(s, d, n); }
static void adv_sha256_final(AdvSha256 *s, uint8_t out[32]) { cy_hash_end(s, out); }
static void adv_sha256(const void *d, size_t n, uint8_t out[32]) { cy_hash(CYH_SHA256, d, n, out); }
typedef CyHmac AdvHmac;
static void adv_hmac_init(AdvHmac *h, const uint8_t *key, size_t kn) { cy_hmac_init(h, CYH_SHA256, key, kn); }
static void adv_hmac_update(AdvHmac *h, const void *d, size_t n) { cy_hash_add(&h->in, d, n); }
static void adv_hmac_final(AdvHmac *h, uint8_t out[32]) { cy_hmac_end(h, out); }
static void adv_hmac(const uint8_t *key, size_t kn, const void *d, size_t n, uint8_t out[32]) { cy_hmac(CYH_SHA256, key, kn, d, n, out); }
static void adv_hkdf_extract(const uint8_t *salt, size_t sn, const uint8_t *ikm, size_t in, uint8_t prk[32]) { adv_hmac(salt, sn, ikm, in, prk); }
static void adv_hkdf_expand(const uint8_t prk[32], const uint8_t *info, size_t in, uint8_t *out, size_t on) { if (!cy_hkdf_expand(CYH_SHA256, prk, info, in, out, on)) die("hkdf: tamanho"); }
static void adv_hkdf(const uint8_t *salt, size_t sn, const uint8_t *ikm, size_t in, const char *info, uint8_t *out, size_t on) {
    if (!cy_hkdf(CYH_SHA256, ikm, in, salt, sn, (const uint8_t *)info, strlen(info), out, on)) die("hkdf: tamanho");
}
/* SHA3-256 e SHAKE (FIPS 202) */
typedef CySponge AdvKeccak;
static void adv_keccak_init(AdvKeccak *k, int rate, uint8_t dsuf) { cy_sponge_init(k, (unsigned)rate, dsuf); }
static void adv_keccak_absorb(AdvKeccak *k, const void *d, size_t n) { cy_sponge_absorb(k, d, n); }
static void adv_keccak_squeeze(AdvKeccak *k, uint8_t *out, size_t n) { cy_sponge_squeeze(k, out, n); }
static void adv_shake(int bits, const void *in, size_t n, uint8_t *out, size_t on) {
    AdvKeccak k; adv_keccak_init(&k, bits == 128 ? 168 : 136, 0x1f);
    adv_keccak_absorb(&k, in, n); adv_keccak_squeeze(&k, out, on);
}
static void adv_sha3_256(const void *in, size_t n, uint8_t out[32]) { cy_hash(CYH_SHA3_256, in, n, out); }
/* ChaCha20 (RFC 8439): cifra de fluxo, usada na catraca e no gerador deterministico */
static void adv_chacha20_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], const uint8_t *in, uint8_t *out, size_t n) { cy_chacha(key, counter, nonce, in, n, out); }
static void adv_chacha20_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64]) { static const uint8_t z[64]; cy_chacha(key, counter, nonce, z, 64, out); }

/* ---- gerador aleatorio: do sistema por padrao; nos testes, ChaCha20 com semente fixa (reproduzivel) ---- */
static int adv_rng_det;
static uint8_t adv_rng_key[32];
static uint32_t adv_rng_ctr;
static void adv_rng_seed(const char *seed) { adv_sha256(seed, strlen(seed), adv_rng_key); adv_rng_ctr = 0; adv_rng_det = 1; }
static void adv_rng_system(void) { adv_rng_det = 0; }
static void adv_random(void *out, size_t n) {
    uint8_t *p = (uint8_t *)out;
    if (!adv_rng_det) {
        if (cy_random(p, n)) return;
        /* sem fonte do sistema: recusa em vez de gerar chave previsivel */
        fprintf(stderr, "advcrypto: no system random source available\n");
        exit(1);
    }
    static const uint8_t nonce[12] = { 0 };
    uint8_t ks[64];
    while (n) {
        adv_chacha20_block(adv_rng_key, adv_rng_ctr++, nonce, ks);
        size_t k = n < 64 ? n : 64;
        memcpy(p, ks, k); p += k; n -= k;
    }
}
static uint64_t adv_rand64(void) { uint64_t v; adv_random(&v, 8); return v; }
/* uniforme em [0, n) por rejeicao */
static uint64_t adv_rand_below(uint64_t n) {
    uint64_t lim = UINT64_MAX - UINT64_MAX % n, v;
    do v = adv_rand64(); while (v >= lim);
    return v % n;
}

/* ---- vetores publicos da base ---- */
static void adv_base_test(void) {
    uint8_t d[64], buf[256]; char hx[200];
    adv_t_group = "base";
    adv_sha256("abc", 3, d);
    adv_check(adv_eqhex(d, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "SHA-256 abc (FIPS 180-4)");
    adv_sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, d);
    adv_check(adv_eqhex(d, 32, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"), "SHA-256 two blocks (FIPS 180-4)");
    /* RFC 4231 caso 2 */
    adv_hmac((const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, d);
    adv_check(adv_eqhex(d, 32, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"), "HMAC-SHA256 (RFC 4231 case 2)");
    /* RFC 5869 caso 1 */
    {
        uint8_t ikm[22], salt[13], info[10], prk[32], okm[42];
        memset(ikm, 0x0b, 22);
        for (int i = 0; i < 13; i++) salt[i] = (uint8_t)i;
        for (int i = 0; i < 10; i++) info[i] = (uint8_t)(0xf0 + i);
        adv_hkdf_extract(salt, 13, ikm, 22, prk);
        adv_hkdf_expand(prk, info, 10, okm, 42);
        adv_check(adv_eqhex(prk, 32, "077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5"), "HKDF extract (RFC 5869 case 1)");
        adv_check(adv_eqhex(okm, 42, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"), "HKDF expand (RFC 5869 case 1)");
    }
    adv_sha3_256("", 0, d);
    adv_check(adv_eqhex(d, 32, "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a"), "SHA3-256 empty (FIPS 202)");
    adv_shake(128, "", 0, d, 32);
    adv_check(adv_eqhex(d, 32, "7f9c2ba4e88f827d616045507605853ed73b8093f6efbc88eb1a6eacfa66ef26"), "SHAKE128 empty (FIPS 202)");
    adv_shake(256, "", 0, d, 32);
    adv_check(adv_eqhex(d, 32, "46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762f"), "SHAKE256 empty (FIPS 202)");
    /* RFC 8439 2.3.2: bloco do ChaCha20 */
    {
        uint8_t key[32], nonce[12] = { 0, 0, 0, 9, 0, 0, 0, 0x4a, 0, 0, 0, 0 };
        for (int i = 0; i < 32; i++) key[i] = (uint8_t)i;
        adv_chacha20_block(key, 1, nonce, buf);
        adv_hex(buf, 16, hx);
        adv_check(adv_eqhex(buf, 64, "10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4e"
                                     "d2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e"), "ChaCha20 block (RFC 8439 2.3.2)");
    }
}
