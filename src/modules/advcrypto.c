/* ---------- modulo advcrypto: laboratorio de criptografia avancada (katana advcrypto; docs/compute/crypto-advanced.md) ----------
 * Codigo de estudo, nao auditado. Usa de compute/ os hashes do nucleo e, do modulo crypto, o AEAD e a secp256k1. */
#include "advcrypto/all.c"             /* entrada unica: adv_main */

static const ModCmd MOD_ADVCRYPTO_CMDS[] = {
    {"advcrypto", adv_main, "  katana advcrypto [selftest | matrix | shamir | merkle]   laboratorio de criptografia avancada, codigo de estudo\n"},
};
static const Module MOD_advcrypto = {
    .name = "advcrypto",
    .desc = "study lab of advanced cryptography: zero-knowledge proofs, pairings, threshold and post-quantum schemes (not audited)",
    .needs = "crypto",
    MOD_LIST(cmds, MOD_ADVCRYPTO_CMDS),
};
