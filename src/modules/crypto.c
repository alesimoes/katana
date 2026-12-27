/* ---------- modulo crypto: codificacoes e criptografia (docs/compute/crypto-classic.md) e o laboratorio avancado ---------- */
#include "compute/cybase.c"            /* codificacoes e criptografia (docs/compute/crypto-classic.md): base, aleatoriedade do sistema */
#include "compute/codec.c"             /* hex, base32/58/64/85, URL, UTF-16, punycode */
#include "compute/deflate.c"           /* deflate, zlib, gzip, CRC, Adler */
#include "compute/hash.c"              /* MD5, SHA-1, SHA-2, SHA-3, BLAKE2 */
#include "compute/kdf.c"               /* HMAC, HKDF, PBKDF2, scrypt, Argon2 */
#include "compute/aead.c"              /* AES, GCM, ChaCha20-Poly1305 */
#include "compute/cymp.c"              /* inteiros grandes e Montgomery, so da criptografia */
#include "compute/ecc.c"               /* P-256, P-384, P-521, secp256k1: pontos, ECDH, ECDSA, Schnorr */
#include "compute/ed25519.c"           /* X25519 e Ed25519 */
#include "compute/rsa.c"               /* RSA: chaves, CRT, OAEP, PSS, PKCS#1 */
#include "compute/keyfile.c"           /* chaves em PEM */
#include "compute/modes.c"             /* outros modos do AES, CMAC, HPKE */
#include "compute/h2c.c"               /* hash-to-curve */
#include "compute/classic.c"           /* cifras classicas, so para estudo */
#include "compute/ecstudy.c"           /* corpo, pontos e coordenadas para estudo */
#include "compute/failures.c"          /* falhas classicas demonstradas */
#include "compute/cytest.c"            /* conferencia com os vetores oficiais */
#include "tools/crypto.c"              /* Crypto */
/* laboratorio de criptografia avancada (katana advcrypto; docs/compute/crypto-advanced.md). Codigo de estudo, nao auditado. */
#include "compute/adv_base.c"          /* SHA-256, HMAC, HKDF, Keccak, ChaCha20, gerador aleatorio, arnes de teste */
#include "compute/adv_bn.c"            /* inteiros grandes, Montgomery, primos */
#include "compute/adv_ec.c"            /* curvas de Weierstrass (P-256, BLS12-381 G1), hash para a curva, ECDSA com RFC 6979 */
#include "compute/adv_ct.c"            /* tecnicas de tempo constante: comparacao, selecao, troca, escada de Montgomery */
#include "compute/adv_share.c"         /* compartilhamento de segredo: Shamir, Feldman */
#include "compute/adv_zk.c"            /* conhecimento zero: Schnorr, Chaum-Pedersen, Pedersen, intervalo, produto interno */
#include "compute/adv_sig.c"           /* Schnorr, multiassinatura, FROST, assinaturas cegas, ECVRF */
#include "compute/adv_pairing.c"       /* emparelhamento BLS12-381, assinaturas BLS, KZG */
#include "compute/adv_he.c"            /* homomorfica: Paillier e um esquema de reticulado */
#include "compute/adv_mpc.c"           /* multipartidaria: triplas de Beaver, transferencia cega, porta embaralhada, OPRF */
#include "compute/adv_proto.c"         /* arvore de Merkle, acordo de chaves de tres DH, catraca dupla */
#include "compute/adv_pq.c"            /* pos-quanticos de estudo: KEM de LWE, Goppa, SIDH de brinquedo */
#include "compute/adv_attack.c"        /* criptoanalise de livro-texto sobre exemplos proprios */
#include "compute/adv_cli.c"           /* katana advcrypto: testes, matriz, shamir, merkle */

static const CtTool MOD_CRYPTO_TOOLS[] = {
    {"Crypto", ct_crypto, 0, CT_CRYPTO_DESC, CT_CRYPTO_PROPS, CT_CRYPTO_REQ, CTF_STEP, "input"},
};
static const ModCmd MOD_CRYPTO_CMDS[] = {
    {"advcrypto", adv_main, NULL},
};
static const Module MOD_crypto = {
    .name = "crypto",
    .desc = "encodings, hashes, encryption, signatures and keys, and a lab of advanced schemes",
    MOD_LIST(tools, MOD_CRYPTO_TOOLS),
    MOD_LIST(cmds, MOD_CRYPTO_CMDS),
};
