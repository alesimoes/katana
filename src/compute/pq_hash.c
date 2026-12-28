/* ---------- compute/pq_hash.c: funcoes de hash usadas pela criptografia pos-quantica ----------
 * Nomes pq_ para os resumos de compute/hash.c (FIPS 202: SHA-3 e SHAKE em modo incremental; FIPS 180-4: SHA-2). So o que ML-KEM, ML-DSA e
 * SLH-DSA pedem; nenhuma conta de hash mora aqui. Precisa de cybase.c, hash.c e kdf.c antes.
 * AVISO: codigo nao auditado; nao ha garantia de tempo constante nem de limpeza de segredos da memoria. */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* esponja incremental: absorve, fecha com o byte de dominio (0x06 SHA-3, 0x1F SHAKE) e espreme quantos bytes forem pedidos */
typedef CySponge PqXof;
static void pq_xof_init(PqXof *x, unsigned rate, unsigned char ds) { cy_sponge_init(x, rate, ds); }
static void pq_xof_absorb(PqXof *x, const unsigned char *in, size_t n) { cy_sponge_absorb(x, in, n); }
static void pq_xof_squeeze(PqXof *x, unsigned char *out, size_t n) { cy_sponge_squeeze(x, out, n); }
static void pq_shake128_init(PqXof *x) { pq_xof_init(x, 168, 0x1F); }
static void pq_shake256_init(PqXof *x) { pq_xof_init(x, 136, 0x1F); }
static void pq_shake256(unsigned char *out, size_t on, const unsigned char *in, size_t n) { PqXof x; pq_shake256_init(&x); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, on); }
static void pq_shake128(unsigned char *out, size_t on, const unsigned char *in, size_t n) { PqXof x; pq_shake128_init(&x); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, on); }
/* SHA3-<bits>: taxa = 200 - 2*bits/8 */
static void pq_sha3(int bits, unsigned char *out, const unsigned char *in, size_t n) { PqXof x; pq_xof_init(&x, 200 - 2 * (unsigned)bits / 8, 0x06); pq_xof_absorb(&x, in, n); pq_xof_squeeze(&x, out, (size_t)bits / 8); }
/* SHA-2: final apaga o estado */
typedef CyHash PqSha256;
static void pq_sha256_init(PqSha256 *c, int bits) { cy_hash_init(c, bits == 224 ? CYH_SHA224 : CYH_SHA256); }
static void pq_sha256_update(PqSha256 *c, const unsigned char *in, size_t n) { cy_hash_add(c, in, n); }
static void pq_sha256_final(PqSha256 *c, unsigned char *out) { cy_hash_end(c, out); }
typedef CyHash PqSha512;
static void pq_sha512_init(PqSha512 *c, int bits) { cy_hash_init(c, bits == 384 ? CYH_SHA384 : CYH_SHA512); }
static void pq_sha512_update(PqSha512 *c, const unsigned char *in, size_t n) { cy_hash_add(c, in, n); }
static void pq_sha512_final(PqSha512 *c, unsigned char *out) { cy_hash_end(c, out); }

/* ---- hash por nome, para o pre-hash das assinaturas (HashML-DSA, HashSLH-DSA) ----
 * Devolve o tamanho do resumo (0 = nome desconhecido) e o ultimo byte do OID 2.16.840.1.101.3.4.2.x em *oid. */
static int pq_hash_named(const char *name, const unsigned char *in, size_t n, unsigned char *out, unsigned char *oid) {
    static const struct { const char *nm; int alg; unsigned char oid; } T[] = {
        {"SHA2-224", CYH_SHA224, 4}, {"SHA2-256", CYH_SHA256, 1}, {"SHA2-384", CYH_SHA384, 2}, {"SHA2-512", CYH_SHA512, 3}, {"SHA2-512/224", CYH_SHA512_224, 5}, {"SHA2-512/256", CYH_SHA512_256, 6},
        {"SHA3-224", CYH_SHA3_224, 7}, {"SHA3-256", CYH_SHA3_256, 8}, {"SHA3-384", CYH_SHA3_384, 9}, {"SHA3-512", CYH_SHA3_512, 10}, {"SHAKE-128", CYH_SHAKE128, 11}, {"SHAKE-256", CYH_SHAKE256, 12}};
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) if (!strcmp(T[i].nm, name)) { *oid = T[i].oid; return cy_hash(T[i].alg, in, n, out); }
    return 0;
}

/* ---- utilitarios comuns ---- */
/* bytes aleatorios do sistema; 0 se nao houver fonte (a chamada falha em vez de usar algo fraco) */
static int pq_random(unsigned char *out, size_t n) { return cy_random(out, n); }
/* comparacao sem saida antecipada: 0 se iguais */
static int pq_ct_diff(const unsigned char *a, const unsigned char *b, size_t n) { unsigned char d = 0; for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i]; return d; }
