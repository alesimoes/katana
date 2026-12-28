/* ---------- modulo auth: autenticacao e autorizacao (docs/auth.md) ---------- */
/* autenticacao e autorizacao (docs/auth.md); o binario usa parte destas funcoes, as outras tem teste em tools/authtest */
#ifndef _WIN32
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "auth/prim.c"                 /* auth: primitivas (hashes, HMAC e KDFs sao os de src/compute/) */
#include "auth/text.c"                 /* auth: base64url, base32, base58, JSON estrito */
#include "auth/otp.c"                  /* auth: HOTP, TOTP */
#include "auth/password.c"             /* auth: guarda e regra de senha */
#include "auth/jwt.c"                  /* auth: JWS, JWT, JWK */
#include "auth/session.c"              /* auth: sessoes, CSRF, revogacao, anel de chaves */
#include "auth/oauth.c"                /* auth: OAuth 2.1, OIDC, DPoP */
#include "auth/x509.c"                 /* auth: certificados, cadeia, TLS mutuo */
#include "auth/webauthn.c"             /* auth: passkeys */
#include "auth/token.c"                /* auth: macaroon, DID, credenciais verificaveis, SD-JWT */
#include "auth/threshold.c"            /* auth: derivacao hierarquica, Shamir, DKG, FROST, OPRF */
#include "auth/opaque.c"               /* auth: OPAQUE */
#include "auth/policy.c"               /* auth: papeis, atributos, relacoes, confianca zero */
#pragma GCC diagnostic pop
#endif
#include "tools/auth.c"                /* AuthRef, AuthCheck, katana auth */

static const CtTool MOD_AUTH_TOOLS[] = {
    {"AuthRef", ct_authref, 1, CT_AUTHREF_DESC, CT_AUTHREF_PROPS, CT_AUTHREF_REQ},
    {"AuthCheck", ct_authcheck, 1, CT_AUTHCHECK_DESC, CT_AUTHCHECK_PROPS, CT_AUTHCHECK_REQ, 0, "input"},
};
static const ModCmd MOD_AUTH_CMDS[] = {
    {"auth", auth_main, NULL},
};
static const Module MOD_auth = {
    .name = "auth",
    .desc = "authentication and authorization: reference, review and checks of tokens, certificates and policies",
    MOD_LIST(tools, MOD_AUTH_TOOLS),
    MOD_LIST(cmds, MOD_AUTH_CMDS),
    .data = "data/coder/auth",
};
