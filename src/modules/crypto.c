/* ---------- modulo crypto: codificacoes e criptografia (docs/compute/crypto-classic.md) ---------- */
#include "compute/codec.c"             /* hex, base32/58/64/85, URL, UTF-16, punycode */
#include "compute/aead.c"              /* AES, GCM, ChaCha20-Poly1305 */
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

static const CtTool MOD_CRYPTO_TOOLS[] = {
    {"Crypto", ct_crypto, 0, CT_CRYPTO_DESC, CT_CRYPTO_PROPS, CT_CRYPTO_REQ, CTF_STEP, "input"},
};
static const Module MOD_crypto = {
    .name = "crypto",
    .desc = "encodings, hashes, encryption, signatures and keys",
    MOD_LIST(tools, MOD_CRYPTO_TOOLS),
};
