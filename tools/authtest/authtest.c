/* Testes de src/auth/ com os vetores das RFC. Compila sozinho, sem o motor: sh tools/tooltest/auth.sh */
#define _GNU_SOURCE
#define AU_TEST 1
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
static void die(const char *m) { fprintf(stderr, "die: %s\n", m); exit(2); }
#include "compute/cybase.c"
#include "compute/hash.c"
#include "compute/kdf.c"
#include "compute/cymp.c"
#include "auth/prim.c"
#include "auth/text.c"
#include "auth/otp.c"
#include "auth/password.c"
#include "auth/jwt.c"
#include "auth/session.c"
#include "auth/oauth.c"
#include "auth/x509.c"
#include "auth/webauthn.c"
#include "auth/token.c"
#include "auth/threshold.c"
#include "auth/opaque.c"
#include "auth/policy.c"
static int N, F;
static void ck(const char *n, int ok) { N++; if (!ok) { F++; printf("FAIL %s\n", n); } }
#include "vectors.h"
typedef struct { uint8_t b[2048]; size_t n; } Hx;
static Hx hx(const char *s) { Hx h; h.n = au_unhex(s, h.b, sizeof h.b); return h; }
static int is(const void *p, size_t n, const char *hex) { const Hx h = hx(hex); return h.n == n && !memcmp(h.b, p, n); }
static uint8_t g_seq[512];
static void fake(int n, const char *const *v) { size_t o = 0; for (int i = 0; i < n; i++) { const Hx h = hx(v[i]); memcpy(g_seq + o, h.b, h.n); o += h.n; } g_au_fake = g_seq; g_au_fake_n = o; }
static AuSc sc(const char *h) { AuSc r; const Hx x = hx(h); if (!au_scget(au_curve(AU_P256), &r, x.b, 32)) die("escalar"); return r; }
#define P256 au_curve(AU_P256)

static void t_prim(void) {
    uint8_t o[128]; AuB b = {0};
    au_hash(AU_SHA1, "abc", 3, o); ck("sha1", is(o, 20, "a9993e364706816aba3e25717850c26c9cd0d89d"));
    au_hash(AU_SHA256, "abc", 3, o); ck("sha256", is(o, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    au_hash(AU_SHA384, "abc", 3, o); ck("sha384", is(o, 48, "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed8086072ba1e7cc2358baeca134c825a7"));
    au_hash(AU_SHA512, "abc", 3, o); ck("sha512", is(o, 64, "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"));
    AuHash h; au_hinit(&h, AU_SHA256); for (int i = 0; i < 1000000; i++) au_hadd(&h, "a", 1); au_hend(&h, o); ck("sha256 1M a", is(o, 32, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    au_hmac(AU_SHA256, "Jefe", 4, "what do ya want for nothing?", 28, o); ck("hmac rfc4231", is(o, 32, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
    const Hx ikm = hx("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"), salt = hx("000102030405060708090a0b0c"), info = hx("f0f1f2f3f4f5f6f7f8f9"); uint8_t prk[32];
    au_hmac(AU_SHA256, salt.b, salt.n, ikm.b, ikm.n, prk); au_hkdf_expand(prk, info.b, info.n, o, 42); ck("hkdf rfc5869", is(o, 42, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"));
    au_pbkdf2(AU_SHA256, "passwd", 6, "salt", 4, 1, o, 64); ck("pbkdf2 rfc7914", is(o, 64, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"));
    ck("scrypt rfc7914 N=16", au_scrypt("", 0, "", 0, 16, 1, 1, o, 64) && is(o, 64, "77d6576238657b203b19ca42c18a0497f16b4844e3074ae8dfdffa3fede21442fcd0069ded0948f8326a753a0fc81f17e8d3e0fb2e0d3628cf35e20c38d18906"));
    ck("scrypt rfc7914 N=1024", au_scrypt("password", 8, "NaCl", 4, 1024, 8, 16, o, 64) && is(o, 64, "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640"));
    ck("scrypt recusa N absurdo", !au_scrypt("", 0, "", 0, 1u << 31, 8, 1, o, 64) && !au_scrypt("", 0, "", 0, 1000, 8, 1, o, 64));
    static const char *const msg[3] = { "", "abc", "abcdef0123456789" }, *const h2c[3] = { H2C0, H2C1, H2C2 }; const char *dst = "QUUX-V01-CS02-with-P256_XMD:SHA-256_SSWU_RO_";
    for (int i = 0; i < 3; i++) { AuPt p; au_h2c(&p, msg[i], strlen(msg[i]), dst, strlen(dst)); ck("hash_to_curve rfc9380", au_ptput(P256, o, &p, 0) == 65 && is(o, 65, h2c[i])); }
    AuSc d = sc("C9AFA9D845BA75166B5C215767B1D6934E50C3DB36E89B127B8A622B120F6721"); uint8_t m[48]; AuPt Q; au_sha256("sample", 6, m); au_ecdsa_sign(&d, m, o);
    ck("ecdsa rfc6979 assina", is(o, 64, "EFD48B2AACB6A8FD1140DD9CD45E81D69D2C877B56AAF991C34D0EA84EAF3716F7CB1C942D657C41D436C7A1B6E29F65F3E900DBB9AFF4064DC4AB2F843ACDA8"));
    au_gmul(P256, &Q, &d); ck("ecdsa confere", au_ecdsa_verify(P256, &Q, m, 32, o, o + 32)); m[0] ^= 1; ck("ecdsa mensagem trocada", !au_ecdsa_verify(P256, &Q, m, 32, o, o + 32)); m[0] ^= 1;
    const uint8_t z[48] = {0}; ck("ecdsa r=0", !au_ecdsa_verify(P256, &Q, m, 32, z, o + 32)); ck("ecdsa s=0", !au_ecdsa_verify(P256, &Q, m, 32, o, z));
    const Hx q3 = hx("04EC3A4E415B4E19A4568618029F427FA5DA9A8BC4AE92E02E06AAE5286B300C64DEF8F0EA9055866064A254515480BC138015D9B72D7D57244EA8EF9AC0C621896708A59367F9DFB9F54CA84B3F1C9DB1288B231C3AE0D4FE7344FD2533264720"),
        s3 = hx("94EDBB92A5ECB8AAD4736E56C691916B3F88140666CE9FA73D64C4EA95AD133C81A648152E44ACF96E36DD1E80FABE4699EF4AEB15F178CEA1FE40DB2603138F130E740A19624526203B6351D0A3A94FA329C145786E679E7B82C71A38628AC8");
    au_hash(AU_SHA384, "sample", 6, m); ck("ecdsa p384 rfc6979", au_ptget(au_curve(AU_P384), &Q, q3.b, 97) && au_ecdsa_verify(au_curve(AU_P384), &Q, m, 48, s3.b, s3.b + 48));
    Hx bad = q3; bad.b[96] ^= 1; ck("ponto fora da curva", !au_ptget(au_curve(AU_P384), &Q, bad.b, 97)); ck("infinito recusado", !au_ptget(P256, &Q, (const uint8_t *)"\0", 1));
    AuSc one; au_scint(P256, &one, 1); AuSc nm1, zero = {{0}}; au_scsub(P256, &nm1, &zero, &one); AuPt a; au_gmul(P256, &a, &nm1); au_ptadd(P256, &a, &a, &P256->g); ck("(n-1)G + G = infinito", au_ptinf(P256, &a));
    au_ptzero(P256, &a); au_ptadd(P256, &a, &a, &P256->g); ck("O + G = G", au_pteq(P256, &a, &P256->g));
    ck("base64url estrito", !au_b64u_dec(&b, "QQ==", 4) && !au_b64u_dec(&b, "QR", 2) && !au_b64u_dec(&b, "Q Q", 3) && !au_b64u_dec(&b, "Q", 1)); b.n = 0; ck("base64url", au_b64u_dec(&b, "-_8", 3) && b.n == 2 && b.p[0] == 0xfb && b.p[1] == 0xff); au_free(&b);
}
static void t_json(void) {
    static const char *const no[] = { "{\"a\":1,\"a\":2}", "{\"a\":1,\"\\u0061\":2}", "{\"a\":1}x", "[1,]", "{\"a\"}", "\"\\u0000\"", "01", "1.", "\"\x01\"", "\"\xff\"", "\"\\ud800\"", "nul", "", "[1 2]", "{,}" };
    for (size_t i = 0; i < sizeof no / sizeof *no; i++) { AuErr e; AuJ *j = au_jparse(no[i], strlen(no[i]), e); ck(no[i], !j); au_jfree(j); }
    char deep[200]; memset(deep, '[', 199); deep[199] = 0; AuErr e; ck("json fundo demais", !au_jparse(deep, 199, e));
    const char *ok = "{\"a\":[1,-2.5e3,true,null,\"\\ud83d\\ude00\"],\"b\":{\"c\":\"x\"}}"; AuJ *j = au_jparse(ok, strlen(ok), e); ck("json certo", j && au_jget(j, "a")->kid->i == 1 && !strcmp(au_jgets(au_jget(j, "b"), "c"), "x")); au_jfree(j);
}
static void t_otp(void) {
    const uint8_t *k = (const uint8_t *)"1234567890123456789012345678901234567890123456789012345678901234"; char c[11];
    static const char *const h[10] = { "755224", "287082", "359152", "969429", "338314", "254676", "287922", "162583", "399871", "520489" };
    for (int i = 0; i < 10; i++) ck("hotp rfc4226", au_hotp(AU_SHA1, k, 20, (uint64_t)i, 6, c) && !strcmp(c, h[i]));
    static const struct { int64_t t; const char *a, *b, *c; } v[6] = { { 59, "94287082", "46119246", "90693936" }, { 1111111109, "07081804", "68084774", "25091201" }, { 1111111111, "14050471", "67062674", "99943326" }, { 1234567890, "89005924", "91819424", "93441116" }, { 2000000000, "69279037", "90698825", "38618901" }, { 20000000000, "65353130", "77737706", "47863826" } };
    for (int i = 0; i < 6; i++) ck("totp rfc6238", au_totp_check(AU_SHA1, k, 20, v[i].a, 8, 30, 0, v[i].t, -1) == v[i].t / 30 && au_totp_check(AU_SHA256, k, 32, v[i].b, 8, 30, 0, v[i].t, -1) >= 0 && au_totp_check(AU_SHA512, k, 64, v[i].c, 8, 30, 0, v[i].t, -1) >= 0);
    ck("totp repetido", au_totp_check(AU_SHA1, k, 20, "94287082", 8, 30, 1, 59, 1) == -1); ck("totp fora da janela", au_totp_check(AU_SHA1, k, 20, "94287082", 8, 30, 1, 59 + 90, -1) == -1); ck("totp tamanho errado", au_totp_check(AU_SHA1, k, 20, "287082", 8, 30, 1, 59, -1) == -1);
    AuB b = {0}; ck("base32", au_b32_dec(&b, "gezd gnbv gy3t qojq") && b.n == 10 && !memcmp(b.p, "1234567890", 10)); au_free(&b);
}
static void t_password(void) {
    AuB h = {0}; int re; AuErr e; ck("senha grava", au_pw_hash(&h, "correct horse battery")); ck("senha certa", au_pw_verify((char *)h.p, "correct horse battery", &re) && !re); ck("senha errada", !au_pw_verify((char *)h.p, "Correct horse battery", &re)); au_free(&h);
    ck("usuario inexistente", !au_pw_verify(NULL, "x", &re));
    ck("pbkdf2 antigo pede regravar", au_pw_verify("$pbkdf2-sha256$i=4096$c2FsdHNhbHQ$" "vXDfHLbHUoB6zWfjJAEBAR2RbA4VJKRSwpqL6EBuLYo", "x", &re) == 0);
    ck("formatos ruins", !au_pw_verify("$scrypt$ln=60,r=8,p=1$AAAAAAAAAAAAAAAAAAAAAA$AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "x", &re) && !au_pw_verify("5f4dcc3b5aa765d61d8327deb882cf99", "password", &re) && !au_pw_verify("", "", &re));
    ck("regra de senha", !au_pw_policy("short", NULL, 1, NULL, e) && !au_pw_policy("twelve chars", NULL, 0, NULL, e) && au_pw_policy("a long enough phrase", "bob", 0, NULL, e) && !au_pw_policy("aaaaaaaaaaaaaaaaaa", NULL, 0, NULL, e) && !au_pw_policy("marialice-marialice", "marialice", 0, NULL, e));
}
static AuJ *J(const char *s) { AuErr e; AuJ *j = au_jparse(s, strlen(s), e); if (!j) die(e); return j; }
static AuKey jk(const char *s) { AuErr e; AuKey k; AuJ *j = J(s); if (!au_jwk(&k, j, e)) die(e); au_jfree(j); return k; }
static void t_jwt(void) {
    const int64_t T = 1300819000; AuErr e; AuTok t; AuKey k1 = jk(A1_jwk), k2 = jk(A2_jwk), k3 = jk(A3_jwk); AuJwtPol w = { AU_ALLOW(AU_HS256) | AU_ALLOW_ASYM, "joe", NULL, NULL, 0, 0, 0 };
    ck("rfc7515 A.1 HS256", au_jwt_verify(&t, A1_jws, strlen(A1_jws), &k1, 1, &w, T, e)); au_tok_free(&t); ck("rfc7515 A.2 RS256", au_jwt_verify(&t, A2_jws, strlen(A2_jws), &k2, 1, &w, T, e)); au_tok_free(&t);
    ck("rfc7515 A.3 ES256", au_jwt_verify(&t, A3_jws, strlen(A3_jws), &k3, 1, &w, T, e)); au_tok_free(&t);
    ck("expirado", !au_jwt_verify(&t, A1_jws, strlen(A1_jws), &k1, 1, &w, T + 1000, e) && strstr(e, "expired")); w.iss = "ann"; ck("emissor errado", !au_jwt_verify(&t, A1_jws, strlen(A1_jws), &k1, 1, &w, T, e)); w.iss = NULL;
    w.aud = "api"; ck("sem audiencia", !au_jwt_verify(&t, A1_jws, strlen(A1_jws), &k1, 1, &w, T, e)); w.aud = NULL; w.allow = AU_ALLOW_ASYM; ck("algoritmo fora da lista", !au_jwt_verify(&t, A1_jws, strlen(A1_jws), &k1, 1, &w, T, e)); w.allow |= AU_ALLOW(AU_HS256);
    char x[2000]; snprintf(x, sizeof x, "%s", A3_jws); x[strlen(x) - 10] ^= 1; ck("assinatura mexida", !au_jwt_verify(&t, x, strlen(x), &k3, 1, &w, T, e));
    static const char *const hd[] = { "{\"alg\":\"none\"}", "{\"alg\":\"None\"}", "{\"alg\":\"NONE\"}", "{}", "{\"alg\":null}", "{\"alg\":\"HS256\",\"alg\":\"none\"}", "{\"alg\":[\"HS256\"]}" };
    for (size_t i = 0; i < sizeof hd / sizeof *hd; i++) { AuB b = {0}; au_b64u(&b, hd[i], strlen(hd[i])); au_str(&b, ".eyJleHAiOjk5OTk5OTk5OTl9."); w.allow = ~0u; ck(hd[i], !au_jwt_verify(&t, (char *)b.p, b.n, &k1, 1, &w, T, e)); au_free(&b); }
    /* confusao de chave: HS256 assinado com os bytes da chave publica */
    AuKey pub; const char *pem = "-----BEGIN PUBLIC KEY-----\nMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE"; ck("PEM como segredo HMAC", !au_key_oct(&pub, pem, strlen(pem), e)); au_key_free(&pub);
    AuKey raw; memset(&raw, 0, sizeof raw); raw.kty = AU_KOCT; au_add(&raw.k, k2.n.p, k2.n.n); AuB f = {0}; au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\"}", "{\"exp\":9999999999}", &raw, NULL); ck("HS256 contra chave RSA", !au_jwt_verify(&t, (char *)f.p, f.n, &k2, 1, &w, T, e)); au_key_free(&raw); f.n = 0;
    ck("segredo curto", !au_key_oct(&pub, "secret", 6, e));
    au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\",\"crit\":[\"x\"],\"x\":1}", "{\"exp\":9999999999}", &k1, NULL); ck("crit", !au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); f.n = 0;
    au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\"}", "{\"sub\":\"a\"}", &k1, NULL); ck("sem exp", !au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); f.n = 0;
    au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\"}", "{\"exp\":\"9999999999\"}", &k1, NULL); ck("exp em texto", !au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); f.n = 0;
    au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\"}", "{\"exp\":9999999999,\"nbf\":9999999990}", &k1, NULL); ck("nbf", !au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); f.n = 0;
    au_jwt_sign(&f, AU_HS256, "{\"alg\":\"HS256\",\"typ\":\"at+jwt\"}", "{\"exp\":9999999999,\"aud\":[\"x\",\"api\"]}", &k1, NULL); w.aud = "api"; w.typ = "at+jwt"; ck("aud em lista e typ", au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); au_tok_free(&t); w.typ = "jwt"; ck("typ errado", !au_jwt_verify(&t, (char *)f.p, f.n, &k1, 1, &w, T, e)); au_free(&f);
    ck("JWE e lixo", !au_tok_open(&t, "a.b.c.d.e", 9, e) && !au_tok_open(&t, "", 0, e) && !au_tok_open(&t, "..", 2, e));
    AuJ *j = J("{\"kty\":\"RSA\",\"n\":\"0vx7agoebGcQSuuPiLJXZptN9nndrQmbXEps2aiAFbWhM78LhWx4cbbfAAtVT86zwu1RK7aPFFxuhDR1L6tSoc_BJECPebWKRXjBZCiFV4n3oknjhMstn64tZ_2W-5JsGY4Hc5n9yBXArwl93lqt7_RN5w6Cf0h4QyQ5v-65YGjQR0_FDW2QvzqY368QQMicAtaSqzs8KJZgnYb9c7d0zgdAZHzu6qMQvRL5hajrn1n91CbOpbISD08qNLyrdkt-bFTWhAI4vMQFh6WeZu0fM4lFd2NcRwr3XPksINHaQ-G_xBniIqbw0Ls1jF44-csFCur-kEgU8awapJzKnqDKgw\",\"e\":\"AQAB\",\"alg\":\"RS256\",\"kid\":\"2011-04-29\"}");
    AuB th = {0}; ck("rfc7638 impressao", au_thumb(j, &th) && !strcmp((char *)th.p, "NzbLsXh8uDCcd-6MNwXF4W_7noWXFZAfHkxZsRGC9Xs")); au_free(&th); au_jfree(j); au_key_free(&k1); au_key_free(&k2); au_key_free(&k3);
}
static void t_session(void) {
    AuSessTab t; char a[44], b[44], c[44]; AuErr e; au_ss_init(&t, 4, 100, 1000); ck("sessao nova", au_ss_new(&t, "ann", 1, 0, a) && au_ss_get(&t, a, 50)); ck("id errado", !au_ss_get(&t, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", 50));
    ck("troca de id", au_ss_rotate(&t, a, 2, 60, b) && !au_ss_get(&t, a, 60) && au_ss_get(&t, b, 60)->aal == 2); AuB x = {0}; au_csrf(&t, b, &x); ck("csrf", au_csrf_ok(&t, b, (char *)x.p) && !au_csrf_ok(&t, a, (char *)x.p) && !au_csrf_ok(&t, b, NULL)); au_free(&x);
    for (int i = 100; i <= 1000; i += 50) { au_ss_get(&t, b, i); }
    ck("prazo absoluto", !au_ss_get(&t, b, 1001)); au_ss_new(&t, "ann", 1, 2000, a); ck("prazo ocioso", !au_ss_get(&t, a, 2101)); au_ss_new(&t, "ann", 1, 3000, a); au_ss_new(&t, "ann", 1, 3000, b); au_ss_new(&t, "bob", 1, 3000, c); ck("sair de todas", au_ss_drop_user(&t, "ann") == 2 && !au_ss_get(&t, a, 3001) && au_ss_get(&t, c, 3001)); au_ss_free(&t);
    AuRevTab r = {0}; au_revoke_jti(&r, "j1", 500, 0); au_revoke_subject(&r, "ann", 100, 3600); ck("revogacao", au_revoked(&r, "j1", "bob", 1, 0, e) && au_revoked(&r, "j2", "ann", 100, 0, e) && !au_revoked(&r, "j2", "ann", 101, 0, e) && !au_revoked(&r, "j2", "bob", 1, 2, e)); ck("lista atrasada", au_revoked(&r, "j2", "bob", 1, 3, e)); free(r.v);
    AuRing k[2]; au_ring_next(&k[0], NULL, "k1", 0, 1000, 100, 300); au_ring_next(&k[1], &k[0], "k2", 800, 1000, 100, 300); ck("anel de chaves", au_ring_signer(k, 2, 999) == &k[0] && au_ring_signer(k, 2, 1000) == &k[1] && au_ring_verifies(k, 2, "k1", 1299) && !au_ring_verifies(k, 2, "k1", 1300) && au_ring_verifies(k, 2, "k2", 800)); k[1].revoked = 1; ck("chave revogada", !au_ring_verifies(k, 2, "k2", 1100) && !au_ring_signer(k, 2, 1100));
}
static void t_oauth(void) {
    AuErr e; AuB b = {0}, rt = {0}, r2 = {0}; const char *ver = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk", *cha = "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"; ck("pkce rfc7636", au_pkce_ok(ver, cha) && !au_pkce_ok("short", cha) && !au_pkce_ok(cha, cha));
    ck("redirect exato", au_redirect_ok("https://a.com/cb", "https://a.com/cb") && !au_redirect_ok("https://a.com/cb", "https://a.com/cb/") && !au_redirect_ok("https://a.com/cb", "https://a.com.evil.com/cb") && !au_redirect_ok("https://a.com/cb", "https://a.com/cb?x=1"));
    ck("redirect loopback", au_redirect_ok("http://127.0.0.1/cb", "http://127.0.0.1:5123/cb") && !au_redirect_ok("http://127.0.0.1/cb", "http://127.0.0.1:5123/x") && !au_redirect_ok("http://127.0.0.1/cb", "http://127.0.0.1.evil.com/cb") && !au_redirect_ok("http://127.0.0.1/cb", "http://127.0.0.1:80@evil.com/cb"));
    const char *const uris[] = { "https://a.com/cb", NULL }; const AuOaClient cl = { "app", uris, 0, "openid read write" }; AuOaReq q = { "app", "https://a.com/cb", "code", "openid read", "st", cha, "S256", "n1" }; int back;
    ck("autorizacao", au_oa_authorize(&cl, &q, &back, e)); q.method = "plain"; ck("pkce plain", !au_oa_authorize(&cl, &q, &back, e) && back); q.method = "S256"; q.scope = "admin"; ck("escopo maior", !au_oa_authorize(&cl, &q, &back, e)); q.scope = "openid read"; q.redirect_uri = "https://evil.com"; ck("redirect falso nao volta", !au_oa_authorize(&cl, &q, &back, e) && !back); q.redirect_uri = uris[0]; q.response_type = "token"; ck("implicit", !au_oa_authorize(&cl, &q, &back, e)); q.response_type = "code";
    AuGrants g = { calloc(16, sizeof(AuGrant)), 16, 0 }; AuGrant got; au_oa_code(&g, &q, "ann", 100, &b); ck("troca do codigo", au_oa_exchange(&g, (char *)b.p, "app", uris[0], ver, "JKT", 110, &got, &rt, e) && !strcmp(got.sub, "ann"));
    ck("renovacao com outra chave", !au_oa_refresh(&g, (char *)rt.p, "app", NULL, "OTHER", 200, &got, &r2, e)); ck("renovacao", au_oa_refresh(&g, (char *)rt.p, "app", "read", "JKT", 200, &got, &r2, e) && !strcmp(got.scope, "read")); AuB r3 = {0}; ck("escopo nao cresce", !au_oa_refresh(&g, (char *)r2.p, "app", "write", "JKT", 201, &got, &r3, e));
    ck("renovacao reusada", !au_oa_refresh(&g, (char *)rt.p, "app", NULL, "JKT", 210, &got, &r3, e) && strstr(e, "reused")); ck("familia caiu", !au_oa_refresh(&g, (char *)r2.p, "app", NULL, "JKT", 220, &got, &r3, e));
    b.n = rt.n = 0; au_oa_code(&g, &q, "ann", 1000, &b); ck("pkce errado queima o codigo", !au_oa_exchange(&g, (char *)b.p, "app", uris[0], cha, NULL, 1001, &got, &rt, e) && !au_oa_exchange(&g, (char *)b.p, "app", uris[0], ver, NULL, 1002, &got, &rt, e));
    b.n = rt.n = 0; au_oa_code(&g, &q, "ann", 2000, &b); au_oa_exchange(&g, (char *)b.p, "app", uris[0], ver, NULL, 2001, &got, &rt, e); ck("codigo reusado derruba os tokens", !au_oa_exchange(&g, (char *)b.p, "app", uris[0], ver, NULL, 2002, &got, &r3, e) && !au_oa_refresh(&g, (char *)rt.p, "app", NULL, NULL, 2003, &got, &r3, e));
    b.n = 0; au_oa_code(&g, &q, "ann", 3000, &b); ck("codigo vencido", !au_oa_exchange(&g, (char *)b.p, "app", uris[0], ver, NULL, 3061, &got, &r3, e)); free(g.v);
    ck("retorno", au_oa_callback("s1", "s1", "https://as", "https://as", 1, NULL, "c", e) && !au_oa_callback("s1", "s2", "https://as", "https://as", 1, NULL, "c", e) && !au_oa_callback("s1", "s1", "https://as", "https://evil", 1, NULL, "c", e) && !au_oa_callback("s1", "s1", "https://as", NULL, 1, NULL, "c", e) && !au_oa_callback("", "", NULL, NULL, 0, NULL, "c", e));
    AuKey k = jk(A1_jwk); AuTok t; AuB i = {0}; uint8_t h[32]; AuB ah = {0}; au_sha256("tok", 3, h); au_b64u(&ah, h, 16); char pay[400]; const unsigned hs = AU_ALLOW(AU_HS256);
    snprintf(pay, sizeof pay, "{\"iss\":\"https://as\",\"aud\":\"app\",\"sub\":\"ann\",\"iat\":1000,\"exp\":2000,\"nonce\":\"n1\",\"at_hash\":\"%s\"}", ah.p); au_jwt_sign(&i, AU_HS256, "{\"alg\":\"HS256\"}", pay, &k, NULL);
    ck("id token", au_oidc_idtoken(&t, (char *)i.p, &k, 1, hs, "https://as", "app", "n1", "tok", 0, 1500, e)); au_tok_free(&t); ck("nonce", !au_oidc_idtoken(&t, (char *)i.p, &k, 1, hs, "https://as", "app", "n2", NULL, 0, 1500, e)); ck("at_hash", !au_oidc_idtoken(&t, (char *)i.p, &k, 1, hs, "https://as", "app", "n1", "other", 0, 1500, e)); ck("max_age sem auth_time", !au_oidc_idtoken(&t, (char *)i.p, &k, 1, hs, "https://as", "app", "n1", NULL, 60, 1500, e));
    i.n = 0; au_jwt_sign(&i, AU_HS256, "{\"alg\":\"HS256\"}", "{\"iss\":\"https://as\",\"aud\":[\"app\",\"x\"],\"sub\":\"a\",\"iat\":1000,\"exp\":2000}", &k, NULL); ck("azp ausente", !au_oidc_idtoken(&t, (char *)i.p, &k, 1, hs, "https://as", "app", NULL, NULL, 0, 1500, e)); au_key_free(&k); au_free(&i); au_free(&ah);
    AuReplay *rp = calloc(1, sizeof *rp); AuB j = {0}; const int64_t T = 1562262618; const char *u = "https://resource.example.org/protectedresource"; int d = au_dpop(DP_proof, "GET", u, DP_access, NULL, 60, T, rp, &j, e); ck("dpop rfc9449", d && !strcmp((char *)j.p, "0ZcOCORZNYy-DWpqq30jZyJGHTN0d2HglBV3uiguA4I")); if (!d) puts(e);
    ck("dpop repetido", !au_dpop(DP_proof, "GET", u, DP_access, NULL, 60, T, rp, &j, e) && strstr(e, "replayed")); ck("dpop metodo", !au_dpop(DP_proof, "POST", u, DP_access, NULL, 60, T, NULL, &j, e)); ck("dpop endereco", !au_dpop(DP_proof, "GET", "https://resource.example.org/other", DP_access, NULL, 60, T, NULL, &j, e)); j.n = 0;
    ck("dpop htu normalizado", au_dpop(DP_proof, "GET", "HTTPS://Resource.Example.org:443/protectedresource?x=1#f", DP_access, NULL, 60, T, NULL, &j, e)); ck("dpop outro token", !au_dpop(DP_proof, "GET", u, "x", NULL, 60, T, NULL, &j, e)); ck("dpop velho", !au_dpop(DP_proof, "GET", u, DP_access, NULL, 60, T + 100, NULL, &j, e)); ck("dpop nonce", !au_dpop(DP_proof, "GET", u, DP_access, "z", 60, T, NULL, &j, e));
    AuJ *c = J("{\"cnf\":{\"jkt\":\"K\"}}"), *n = J("{}"); ck("cnf", au_cnf_ok(c, "K", NULL, 0, e) && !au_cnf_ok(c, NULL, NULL, 0, e) && !au_cnf_ok(c, "L", NULL, 0, e) && au_cnf_ok(n, NULL, NULL, 0, e) && !au_cnf_ok(n, "K", NULL, 0, e)); au_jfree(c); au_jfree(n); free(rp); au_free(&j); au_free(&b); au_free(&rt); au_free(&r2); au_free(&r3);
}
static void t_webauthn(void) {
    static const char *const v[3][7] = { { W1r_challenge, W1r_clientDataJSON, W1r_attestationObject, W1a_challenge, W1a_clientDataJSON, W1a_authenticatorData, W1a_signature }, { W2r_challenge, W2r_clientDataJSON, W2r_attestationObject, W2a_challenge, W2a_clientDataJSON, W2a_authenticatorData, W2a_signature }, { W3r_challenge, W3r_clientDataJSON, W3r_attestationObject, W3a_challenge, W3a_clientDataJSON, W3a_authenticatorData, W3a_signature } };
    const char *const og[] = { "https://example.org", NULL }; AuErr e = "";
    for (int i = 0; i < 3; i++) {
        AuRp rp = { "example.org", og, 0, i == 2 }; AuCred c; Hx h[7]; for (int k = 0; k < 7; k++) h[k] = hx(v[i][k]);
        const int r = au_wa_register(&rp, h[0].b, h[0].n, h[1].b, h[1].n, h[2].b, h[2].n, &c, e); ck("webauthn registro", r); if (!r) { puts(e); continue; } ck("webauthn atestado", c.attested == (i == 1));
        const int l = au_wa_login(&rp, &c, h[3].b, h[3].n, h[4].b, h[4].n, h[5].b, h[5].n, h[6].b, h[6].n, e); ck("webauthn entrada", l); if (!l) puts(e);
        ck("desafio trocado", !au_wa_login(&rp, &c, h[0].b, h[0].n, h[4].b, h[4].n, h[5].b, h[5].n, h[6].b, h[6].n, e)); ck("registro no lugar de entrada", !au_wa_login(&rp, &c, h[0].b, h[0].n, h[1].b, h[1].n, h[5].b, h[5].n, h[6].b, h[6].n, e));
        c.count = 5; ck("contador para tras", !au_wa_login(&rp, &c, h[3].b, h[3].n, h[4].b, h[4].n, h[5].b, h[5].n, h[6].b, h[6].n, e)); c.count = 0; h[6].b[h[6].n - 1] ^= 1; ck("webauthn assinatura", !au_wa_login(&rp, &c, h[3].b, h[3].n, h[4].b, h[4].n, h[5].b, h[5].n, h[6].b, h[6].n, e)); au_cred_free(&c);
        AuRp ev = rp; ev.rp_id = "evil.org"; ck("outro site", !au_wa_register(&ev, h[0].b, h[0].n, h[1].b, h[1].n, h[2].b, h[2].n, &c, e)); const char *const eo[] = { "https://evil.org", NULL }; ev = rp; ev.origins = eo; ck("outra origem", !au_wa_register(&ev, h[0].b, h[0].n, h[1].b, h[1].n, h[2].b, h[2].n, &c, e)); if (i == 2) { rp.allow_cross = 0; ck("dentro de iframe", !au_wa_register(&rp, h[0].b, h[0].n, h[1].b, h[1].n, h[2].b, h[2].n, &c, e)); }
        for (size_t n = 0; n < h[2].n; n += 3) if (au_wa_register(&ev, h[0].b, h[0].n, h[1].b, h[1].n, h[2].b, n, &c, e)) ck("cbor cortado", 0);
        ev = rp; ev.allow_cross = 1; for (size_t n = 0; n < h[2].n; n++) { Hx m = h[2]; m.b[n] ^= 0x41; uint8_t *p = malloc(m.n); memcpy(p, m.b, m.n); if (au_wa_register(&ev, h[0].b, h[0].n, h[1].b, h[1].n, p, m.n, &c, e)) au_cred_free(&c); free(p); }      /* bytes trocados: nada de ler fora (ASan) */
    }
}
static void t_token(void) {
    AuMac m, r; AuErr e; const char *k = "this is our super secret key; only we should know it"; au_mac_new(&m, (const uint8_t *)k, strlen(k), "we used our secret key", "http://mybank/"); ck("macaroon raiz", is(m.sig, 32, "e3d9e02908526c4c0039ae15114115d97fdd68bf2ba379b342aaf0f617d0552f"));
    au_mac_caveat(&m, "account = 3735928559"); ck("macaroon 1", is(m.sig, 32, "1efe4763f290dbce0c1d08477367e11f4eee456a64933cf662d79772dbb82128")); au_mac_caveat(&m, "time < 2020-01-01T00:00"); ck("macaroon 2", is(m.sig, 32, "b5f06c8c8ef92f6c82c6ff282cd1f8bd1849301d09a2db634ba182536a611c49")); au_mac_caveat(&m, "email = alice@example.org"); ck("macaroon 3", is(m.sig, 32, "ddf553e46083e55b8d71ab822be3d8fcf21d6bf19c40d617bb9fb438934474b6"));
    AuB b = {0}; au_mac_put(&m, &b); ck("macaroon ida e volta", au_mac_get(&r, (char *)b.p, e) && r.n == 3 && !memcmp(r.sig, m.sig, 32)); const char *ctx[] = { "account", "3735928559", "email", "alice@example.org", NULL };
    ck("macaroon vale", au_mac_verify(&r, (const uint8_t *)k, strlen(k), ctx, 1500000000, e)); ck("macaroon vencido", !au_mac_verify(&r, (const uint8_t *)k, strlen(k), ctx, 1600000000, e)); ctx[1] = "1"; ck("macaroon outra conta", !au_mac_verify(&r, (const uint8_t *)k, strlen(k), ctx, 1500000000, e)); ctx[1] = "3735928559"; free(r.cav[--r.n]); ck("restricao removida", !au_mac_verify(&r, (const uint8_t *)k, strlen(k), ctx, 1500000000, e)); au_mac_free(&r);
    for (size_t n = 0; n < b.n; n++) { AuB c = {0}; au_add(&c, b.p, n); if (au_mac_get(&r, (char *)au_room(&c, 0) - n, e)) { ck("macaroon cortado", 0); au_mac_free(&r); } au_free(&c); } au_mac_free(&m); b.n = 0;
    const char *const cx[] = { "path", "/a/../b", "op", "read", NULL }; ck("restricoes", !au_mac_ok("path prefix /a/", cx, 0) && au_mac_ok("op in write,read", cx, 0) && !au_mac_ok("op in write,reads", cx, 0) && !au_mac_ok("strange = 1", cx, 0) && !au_mac_ok("op ~ x", cx, 0));
    AuKey dk; const char *did = "did:key:zDnaerDaTF5BXEavCrfRZEk316dpbLsfPDZ3WJ5hRTPFU2169"; ck("did:key", au_did_key(&dk, did, e)); au_did_key_put(&b, &dk.q); ck("did:key volta", !strcmp((char *)b.p, did)); ck("did desconhecido", !au_did_key(&dk, "did:key:z6MkhaXgBZDvotDkL5257faiztiGiC2QtKLGpbnnEGta2doK", e)); b.n = 0;
    ck("did:web", au_did_web(&b, "did:web:example.com%3A3000:user:alice") && !strcmp((char *)b.p, "https://example.com:3000/user/alice/did.json")); ck("did:web fuga", !au_did_web(&b, "did:web:example.com:..:x") && !au_did_web(&b, "did:web:a@b") && !au_did_web(&b, "did:web:a%2Fb")); b.n = 0;
    AuKey is = jk("{\"kty\":\"EC\",\"crv\":\"P-256\",\"x\":\"b28d4MwZMjw8-00CG4xfnn9SLMVMM19SlqZpVb_uNtQ\",\"y\":\"Xv5zWwuoaTgdS6hV43yI6gBwTnjukmFQQnJ_kCxzqk8\"}"); const char *i = "https://issuer.example.com", *au = "https://verifier.example.org", *nn = "1234567890"; AuTok kb; au_tok_open(&kb, strrchr(SD_kb, '~') + 1, strlen(strrchr(SD_kb, '~') + 1), e); kb.pay = au_jparse((char *)kb.pb.p, kb.pb.n, e); const int64_t T = au_jint(kb.pay, "iat", 0) + 10; au_tok_free(&kb);
    int ok = au_sdjwt(SD_kb, &is, 1, i, au, nn, 300, T, &b, e); ck("sd-jwt rfc9901", ok); if (!ok) puts(e); else ck("sd-jwt revela so o pedido", strstr((char *)b.p, "\"family_name\":\"Doe\"") && strstr((char *)b.p, "\"nationalities\":[\"US\"]") && !strstr((char *)b.p, "_sd") && !strstr((char *)b.p, "email")); au_free(&b);
    ck("sd-jwt nonce", !au_sdjwt(SD_kb, &is, 1, i, au, "x", 300, T, &b, e)); ck("sd-jwt sem prova pedida", !au_sdjwt(SD_kb, &is, 1, i, NULL, NULL, 300, T, &b, e)); char *cut = strdup(SD_kb); strrchr(cut, '~')[1] = 0; ck("sd-jwt sem prova", !au_sdjwt(cut, &is, 1, i, au, nn, 300, T, &b, e)); ck("sd-jwt so emissor", au_sdjwt(cut, &is, 1, i, NULL, NULL, 300, T, &b, e)); b.n = 0;
    char *dup = malloc(2 * strlen(cut) + 8); const char *f = strchr(cut, '~') + 1; sprintf(dup, "%s%.*s~", cut, (int)strcspn(f, "~"), f); ck("divulgacao repetida", !au_sdjwt(dup, &is, 1, i, NULL, NULL, 300, T, &b, e)); sprintf(dup, "%sWyJhIiwiYiIsImMiXQ~", cut); ck("divulgacao estranha", !au_sdjwt(dup, &is, 1, i, NULL, NULL, 300, T, &b, e)); free(cut); free(dup); au_key_free(&is);
    AuSc d = sc(FR_group_secret_key); AuPt Q; au_gmul(P256, &Q, &d); AuB who = {0}, vc = {0}; au_did_key_put(&who, &Q); char h[300], p[900]; snprintf(h, sizeof h, "{\"alg\":\"ES256\",\"typ\":\"vc+jwt\",\"kid\":\"%s#0\"}", who.p); snprintf(p, sizeof p, "{\"@context\":[\"https://www.w3.org/ns/credentials/v2\"],\"type\":[\"VerifiableCredential\"],\"issuer\":\"%s\",\"validFrom\":\"2026-01-01T00:00:00Z\",\"validUntil\":\"2027-01-01T00:00:00Z\",\"credentialSubject\":{\"id\":\"did:example:1\"}}", who.p);
    au_jwt_sign(&vc, AU_ES256, h, p, NULL, &d); const char *tr[] = { (char *)who.p, NULL }, *nt[] = { "did:key:zother", NULL }; AuTok t; ck("vc", au_vc(&t, (char *)vc.p, tr, 1780000000, e)); au_tok_free(&t); ck("vc emissor nao aceito", !au_vc(&t, (char *)vc.p, nt, 1780000000, e)); ck("vc vencida", !au_vc(&t, (char *)vc.p, tr, 1800000000, e)); au_free(&who); au_free(&vc);
    int64_t ts; ck("datas", au_iso("1970-01-01T00:00:00Z", &ts) && ts == 0 && au_iso("2000-02-29T12:30:15.5Z", &ts) && ts == 951827415 && !au_iso("2000-13-01T00:00:00Z", &ts) && !au_iso("2000-01-01", &ts) && !au_iso("2000-01-01T00:00:00+01:00", &ts));
}
static void t_threshold(void) {
    uint8_t o[65]; AuErr e;
#define SLIP(S, seed) for (size_t i = 0; i < sizeof S / sizeof *S; i++) { AuHd h; const Hx s = hx(seed); uint8_t k[32]; const int r = au_hd_seed(&h, s.b, s.n) && au_hd_path(&h, S[i][0]); au_scput(P256, k, &h.k); au_hd_pub(&h, o); ck("slip-0010", r && is(h.cc, 32, S[i][1]) && is(k, 32, S[i][2]) && is(o, 33, S[i][3])); }
    SLIP(S1, S1_seed) SLIP(S2, S2_seed) SLIP(S3, S3_seed)
    { AuHd a, b; const Hx s = hx(S1_seed); au_hd_seed(&a, s.b, s.n); b = a; memset(&b.k, 0, sizeof b.k); b.priv = 0; ck("filho pela chave publica", au_hd_path(&a, "m/7/9") && au_hd_path(&b, "m/7/9") && au_pteq(P256, &a.K, &b.K) && !au_hd_path(&b, "m/1'")); AuHd x, y; au_hd_seed(&x, s.b, s.n); y = x; AuHd z = x; au_hd_service(&x, "https://a.com", 0); au_hd_service(&y, "https://a.com", 0); au_hd_service(&z, "https://b.com", 0); ck("chave por servico", au_pteq(P256, &x.K, &y.K) && !au_pteq(P256, &x.K, &z.K)); ck("caminho ruim", !au_hd_path(&x, "m//1") && !au_hd_path(&x, "m/x") && !au_hd_path(&x, "m/2147483648")); }
    /* FROST, RFC 9591 E.4 */
    AuSc a[2] = { sc(FR_group_secret_key), sc(FR_share_polynomial_coefficients1) }; AuPart p[4]; memset(p, 0, sizeof p); static const char *const sh[4] = { "", FR_P1_participant_share, FR_P2_participant_share, FR_P3_participant_share };
    for (int i = 1; i <= 3; i++) { p[i].id = i; p[i].t = 2; p[i].n = 3; au_poly(a, 2, i, &p[i].s); au_scput(P256, o, &p[i].s); ck("shamir rfc9591", is(o, 32, sh[i])); au_gmul(P256, &p[i].Y, &a[0]); for (int j = 1; j <= 3; j++) { AuSc s; au_poly(a, 2, j, &s); au_gmul(P256, &p[i].PK[j], &s); } }
    AuNonce n[2]; AuCommit c[2]; AuSc z[2]; const Hx msg = hx(FR_message); fake(2, (const char *const[]){ FR_P1_hiding_nonce_randomness, FR_P1_binding_nonce_randomness }); au_frost_commit(&p[1], &n[0], &c[0]); fake(2, (const char *const[]){ FR_P3_hiding_nonce_randomness, FR_P3_binding_nonce_randomness }); au_frost_commit(&p[3], &n[1], &c[1]);
    au_scput(P256, o, &n[0].d); ck("frost nonce", is(o, 32, FR_P1_hiding_nonce)); au_ptput(P256, o, &c[1].E, 1); ck("frost compromisso", is(o, 33, FR_P3_binding_nonce_commitment)); ck("frost assina", au_frost_sign(&p[1], &n[0], c, 2, msg.b, msg.n, &z[0]) && au_frost_sign(&p[3], &n[1], c, 2, msg.b, msg.n, &z[1]));
    au_scput(P256, o, &z[0]); ck("frost parte 1", is(o, 32, FR_P1_sig_share)); au_scput(P256, o, &z[1]); ck("frost parte 3", is(o, 32, FR_P3_sig_share)); int bad; ck("frost junta", au_frost_join(&p[1], c, z, 2, msg.b, msg.n, o, &bad) && is(o, 65, FR_sig)); ck("frost confere", au_frost_verify(&p[2].Y, msg.b, msg.n, o) && !au_frost_verify(&p[2].Y, "x", 1, o));
    ck("nonce nao repete", !au_frost_sign(&p[1], &n[0], c, 2, "other", 5, &z[0])); au_scadd(P256, &z[1], &z[1], &a[0]); ck("frost aponta o culpado", !au_frost_join(&p[1], c, z, 2, msg.b, msg.n, o, &bad) && bad == 3); ck("frost abaixo do limiar", !au_frost_join(&p[1], c, z, 1, msg.b, msg.n, o, &bad));
    /* geracao distribuida 3 de 5, assina, troca as partes, assina de novo com a mesma chave publica */
    AuPart cur[6], nx[6]; AuPt Y0; memset(cur, 0, sizeof cur);
    for (int rf = 0; rf < 2; rf++) {
        AuDkg d[6]; AuDkgPub pub[5]; AuShare all[6][5]; const char *ctx = rf ? "troca-1" : "chave-1"; for (int i = 1; i <= 5; i++) au_dkg1(&d[i], &pub[i - 1], i, 3, 5, rf, ctx);
        for (int i = 1; i <= 5; i++) for (int j = 1; j <= 5; j++) au_dkg2(&d[j], i, &all[i][j - 1]);
        for (int i = 1; i <= 5; i++) {
            const AuShare *got = all[i];
            if (i == 1) { AuDkg t = d[1]; AuShare g2[5]; memcpy(g2, got, sizeof g2); au_scadd(P256, &g2[3].s, &g2[3].s, &a[0]); ck("dkg parte trocada", !au_dkg3(&t, pub, g2, rf ? &cur[1] : NULL, ctx, &nx[1], &bad, e) && bad == 4); if (!rf) { t = d[1]; ck("dkg de outra cerimonia", !au_dkg3(&t, pub, got, NULL, "outra", &nx[1], &bad, e)); } else { AuDkgPub q2[5]; memcpy(q2, pub, sizeof pub); q2[1].C[0] = P256->g; t = d[1]; ck("troca que mexe na chave", !au_dkg3(&t, q2, got, &cur[1], ctx, &nx[1], &bad, e) && bad == 2); } }
            ck("dkg", au_dkg3(&d[i], pub, got, rf ? &cur[i] : NULL, ctx, &nx[i], &bad, e));
        }
        if (rf) ck("partes mudaram", memcmp(&cur[2].s, &nx[2].s, 32) != 0); 
        AuPart old = cur[2]; memcpy(cur, nx, sizeof cur); if (!rf) Y0 = cur[1].Y; ck("mesma chave publica", au_pteq(P256, &Y0, &cur[4].Y));
        const int who[3] = { 2, 3, 5 }; AuNonce nn[3]; AuCommit cc[3]; AuSc zz[3]; for (int mix = 0; mix <= rf; mix++) { for (int i = 0; i < 3; i++) au_frost_commit(&cur[who[i]], &nn[i], &cc[i]); for (int i = 0; i < 3; i++) au_frost_sign(mix && !i ? &old : &cur[who[i]], &nn[i], cc, 3, "m", 1, &zz[i]); const int r = au_frost_join(&cur[1], cc, zz, 3, "m", 1, o, &bad); ck(mix ? "parte antiga nao serve" : "frost 3 de 5", mix ? !r && bad == 2 : r); }
    }
    /* OPRF e OPRF t-de-n */
    AuSc sk, bl; uint8_t in[33], ev[33], out[32]; const Hx sd = hx(OP_Seed); ck("oprf chave", au_oprf_key(sd.b, "test key", &sk)); au_scput(P256, out, &sk); ck("oprf rfc9497 chave", is(out, 32, OP_skSm)); fake(1, (const char *const[]){ OP_Blind }); au_oprf_blind("\0", 1, &bl, in); ck("oprf cega", is(in, 33, OP_BlindedElement)); au_oprf_eval(&sk, in, ev); ck("oprf avalia", is(ev, 33, OP_EvaluationElement)); au_oprf_finish("\0", 1, &bl, ev, out); ck("oprf saida", is(out, 32, OP_Output));
    AuSc po[3] = { sk }; au_scrand(P256, &po[1]); au_scrand(P256, &po[2]); const int ids[3] = { 4, 1, 7 }; uint8_t part[3][33]; for (int i = 0; i < 3; i++) { AuSc s; au_poly(po, 3, ids[i], &s); au_oprf_eval(&s, in, part[i]); } ck("oprf 3 de n da o mesmo fator", au_oprf_join(ids, (const uint8_t (*)[33])part, 3, ev) && is(ev, 33, OP_EvaluationElement)); ck("oprf com 2 nao da", au_oprf_join(ids, (const uint8_t (*)[33])part, 2, ev) && !is(ev, 33, OP_EvaluationElement)); const int dupi[3] = { 4, 4, 7 }; ck("oprf id repetido", !au_oprf_join(dupi, (const uint8_t (*)[33])part, 3, ev));
}
static void t_opaque(void) {
    for (int v = 0; v < 2; v++) {
        const AuOp o = { "OPAQUE-POC", v ? "alice" : NULL, v ? "bob" : NULL, 0 }; const char *pw = "CorrectHorseBatteryStaple", *cred = "1234"; const Hx seed = hx(O5_oprf_seed), spk = hx(O5_server_public_key); const AuSc sk = sc(O5_server_private_key);
        AuOpClient c; uint8_t rq[33], rs[66], rec[AU_REC], ex[32], k1[AU_KE1], k2[AU_KE2], k3[32], want[32], ss[32], cs[32];
        fake(1, (const char *const[]){ O5_blind_registration }); au_op_reg1(&c, pw, rq); ck("opaque pedido", is(rq, 33, O5_registration_request)); ck("opaque resposta", au_op_reg2(seed.b, cred, spk.b, rq, rs) && is(rs, 66, O5_registration_response));
        fake(1, (const char *const[]){ O5_envelope_nonce }); ck("opaque registro", au_op_reg3(&o, &c, rs, rec, ex) && is(rec, AU_REC, v ? O6_registration_upload : O5_registration_upload) && is(ex, 32, O5_export_key));
        fake(3, (const char *const[]){ O5_blind_login, O5_client_nonce, O5_client_keyshare_seed }); au_op_ke1(&c, pw, k1); ck("opaque KE1", is(k1, AU_KE1, O5_KE1));
        fake(3, (const char *const[]){ O5_masking_nonce, O5_server_nonce, O5_server_keyshare_seed }); ck("opaque KE2", au_op_ke2(&o, seed.b, cred, &sk, rec, k1, NULL, k2, want, ss) && is(k2, AU_KE2, v ? O6_KE2 : O5_KE2));
        ck("opaque KE3", au_op_ke3(&o, &c, k2, k3, cs, ex) && is(k3, 32, v ? O6_KE3 : O5_KE3) && is(cs, 32, v ? O6_session_key : O5_session_key) && is(ex, 32, O5_export_key)); ck("opaque fim", au_op_finish(want, k3) && !memcmp(ss, cs, 32));
        au_op_ke1(&c, "wrong password", k1); au_op_ke2(&o, seed.b, cred, &sk, rec, k1, NULL, k2, want, ss); ck("opaque senha errada", !au_op_ke3(&o, &c, k2, k3, cs, ex)); uint8_t fk[AU_REC]; au_op_fake(fk); au_op_ke1(&c, pw, k1); ck("opaque usuario falso responde", au_op_ke2(&o, seed.b, "nobody", &sk, fk, k1, NULL, k2, want, ss) && !au_op_ke3(&o, &c, k2, k3, cs, ex));
        /* OPRF do servidor dividida em 2 de 3 */
        AuSc po[2]; au_op_oprfkey(seed.b, cred, &po[0]); au_scrand(P256, &po[1]); au_op_ke1(&c, pw, k1); const int ids[2] = { 1, 3 }; uint8_t pt[2][33], ev[33]; for (int i = 0; i < 2; i++) { AuSc s; au_poly(po, 2, ids[i], &s); au_oprf_eval(&s, k1, pt[i]); } au_oprf_join(ids, (const uint8_t (*)[33])pt, 2, ev); ck("opaque com oprf dividida", au_op_ke2(&o, NULL, cred, &sk, rec, k1, ev, k2, want, ss) && au_op_ke3(&o, &c, k2, k3, cs, ex) && au_op_finish(want, k3));
    }
}
static const char POL[] =
    "# papeis\nrole viewer = doc.read, doc.list\nrole editor : viewer = doc.write\nrole auditor = log.*\nrole payer = pay.send\nrole approver = pay.approve\nexclusive payer approver\ngrant user:ann editor\ngrant user:eve payer\n"
    "deny doc.write if resource.locked == true\ndeny doc.delete if device.trusted != true\nallow doc.approve if user.dept == resource.dept and user.level >= 3\nallow doc.delete if user.level > 8\nallow doc.tag if resource.state in draft,review\n"
    "relation doc owner = self\nrelation doc parent = self\nrelation doc viewer = self | owner | parent.viewer\npermit doc.read by viewer\npermit doc.share by owner\n"
    "tuple doc:1 owner user:bob\ntuple doc:1 parent folder:a\ntuple folder:a viewer group:eng#member\ntuple group:eng member user:carl\ntuple group:eng member group:ops#member\ntuple group:ops member group:eng#member\ntuple group:ops member user:dan\ntuple doc:pub viewer user:*\nuntuple group:eng member user:carl\n"
    "expect allow user:ann doc.read doc:9\nexpect allow user:ann doc.write doc:9 with resource.locked=false\nexpect deny user:ann doc.write doc:9 with resource.locked=true\nexpect deny user:ann doc.write doc:9\nexpect deny user:ann log.read log:1\n"
    "expect allow user:x doc.approve doc:1 with user.dept=fin resource.dept=fin user.level=3\nexpect deny user:x doc.approve doc:1 with user.dept=fin resource.dept=fin user.level=2\nexpect deny user:x doc.approve doc:1 with user.dept=fin user.level=9\nexpect deny user:x doc.approve doc:1 with user.dept=fin resource.dept=fin user.level=nan\nexpect allow user:x doc.tag doc:1 with resource.state=draft\nexpect deny user:x doc.tag doc:1 with resource.state=dra\n"
    "expect deny user:x doc.delete doc:1 with user.level=9\nexpect allow user:x doc.delete doc:1 with user.level=9 device.trusted=true\nexpect allow user:bob doc.read doc:1\nexpect allow user:bob doc.share doc:1\nexpect deny user:dan doc.share doc:1\nexpect allow user:dan doc.read doc:1\nexpect deny user:carl doc.read doc:1\nexpect allow user:carl doc.read doc:1 at 8\nexpect allow user:zed doc.read doc:pub\nexpect deny user:zed doc.read doc:1\n";
static void t_policy(void) {
    AuPolicy p, q; AuErr e = ""; AuB o = {0}, tk = {0}; const int ok = au_pol_load(&p, POL, e); ck("politica carrega", ok); if (!ok) { puts(e); return; } const int b = au_pol_test(&p, &o); ck("politica: todos os expect", !b); if (b) puts((char *)o.p);
    static const char *const no[] = { "role a : b = x\n", "role a : a = x\n", "role a : b = x\nrole b : a = y\n", "grant user:a nobody\n", "allow doc.read\n", "allow x if a ~ b\n", "tuple a b c\n", "untuple doc:1 owner user:a\n", "permission x\n", "role a = x\nrole b = y\nexclusive a b\ngrant user:u a\ngrant user:u b\n", "allow x if a == b or c == d\n", "expect maybe user:a b c:d\n" };
    for (size_t i = 0; i < sizeof no / sizeof *no; i++) { const int r = au_pol_load(&q, no[i], e); ck(no[i], !r); if (r) au_pol_free(&q); }
    /* duas replicas: a atrasada recusa; a que divergiu e percebida */
    au_pol_load(&q, POL, e); au_pol_write(&p, 0, "doc:1", "viewer", "user:new", e); au_pol_token(&p, &tk); ck("replica atrasada", !au_pol_fresh(&q, (char *)tk.p, e) && au_pol_fresh(&p, (char *)tk.p, e)); au_pol_write(&q, 0, "doc:1", "viewer", "user:other", e); ck("replica divergente", !au_pol_fresh(&q, (char *)tk.p, e) && strstr(e, "diverged")); ck("versao futura", !au_pol_eval(&q, "user:bob", "doc.read", "doc:1", NULL, 99, e)); au_pol_free(&q);
    /* decisao de 2 de 3 nos: cada um avalia e assina os mesmos bytes; o que ve outra politica nao fecha a assinatura */
    AuPolicy nd[3]; AuDkg d[4]; AuDkgPub pub[3]; AuPart pt[4]; int bad; for (int i = 0; i < 3; i++) { au_pol_load(&nd[i], POL, e); au_dkg1(&d[i + 1], &pub[i], i + 1, 2, 3, 0, "politica"); } au_pol_write(&nd[2], 0, "doc:1", "viewer", "user:zed", e);
    AuShare g[4][3]; for (int i = 1; i <= 3; i++) for (int j = 1; j <= 3; j++) au_dkg2(&d[j], i, &g[i][j - 1]);
    for (int i = 1; i <= 3; i++) ck("dkg 2 de 3", au_dkg3(&d[i], pub, g[i], NULL, "politica", &pt[i], &bad, e));
    const char *const kv[] = { "b.x", "1", "a.y", "2", NULL }, *const vk[] = { "a.y", "2", "b.x", "1", NULL }; for (int w = 1; w < 3; w++) { AuB r[2] = {{0}}; const int who[2] = { 0, w }; const int a0 = au_pol_receipt(&nd[0], "user:zed", "doc.read", "doc:1", kv, 5000, &r[0]), a1 = au_pol_receipt(&nd[w], "user:zed", "doc.read", "doc:1", vk, 5000, &r[1]); AuNonce n[2]; AuCommit c[2]; AuSc z[2]; uint8_t s[65]; for (int i = 0; i < 2; i++) au_frost_commit(&pt[who[i] + 1], &n[i], &c[i]); for (int i = 0; i < 2; i++) au_frost_sign(&pt[who[i] + 1], &n[i], c, 2, r[i].p, r[i].n, &z[i]); const int j = au_frost_join(&pt[1], c, z, 2, r[0].p, r[0].n, s, &bad); ck("decisao distribuida", w == 1 ? j && a0 == 0 && a1 == 0 : !j && bad == 3 && a1 == 1); au_free(&r[0]); au_free(&r[1]); }
    for (int i = 0; i < 3; i++) { au_pol_free(&nd[i]); }
    au_pol_free(&p); au_free(&o); au_free(&tk);
    const AuSignal s = { 1, 1, 1, 0, 1000 }; AuNeed n = { 1, 600, 1, 1 }; ck("confianca zero", au_zt(&s, &n, 1500, e) == AU_ALLOWED && au_zt(&s, &n, 1700, e) == AU_STEPUP); n.aal = 2; ck("sobe o nivel", au_zt(&s, &n, 1500, e) == AU_STEPUP); AuSignal r = s; r.revoked = 1; ck("revogado", au_zt(&r, &n, 1500, e) == AU_DENY); r = s; r.bound = 0; ck("token solto", au_zt(&r, &n, 1500, e) == AU_DENY);
}
static char *slurp(const char *dir, const char *f) { char p[600]; snprintf(p, sizeof p, "%s/%s", dir, f); FILE *h = fopen(p, "rb"); if (!h) die(p); char *b = calloc(1, 65536); if (!fread(b, 1, 65535, h)) die(p); fclose(h); return b; }
static void t_x509(const char *dir) {      /* pasta feita por tools/tooltest/auth.sh com openssl */
    static const char *const nm[] = { "root.pem", "mid.pem", "server.pem", "client.pem", "rsa.pem", "old.pem", "fake.pem", "crit.pem", "midleaf.pem" }; AuCert c[9]; AuB b[9] = {{0}}; AuErr e = ""; const int64_t T = time(NULL);
    for (int i = 0; i < 9; i++) { char *s = slurp(dir, nm[i]); const int n = au_pem(s, &c[i], &b[i], 1, e); ck(nm[i], n == 1); if (n != 1) { puts(e); return; } free(s); }
    int r = au_chain(&c[2], &c[1], 1, &c[0], 1, AU_EKU_SERVER, T, e); ck("cadeia p384 > p256", r); if (!r) puts(e); ck("sem intermediario", !au_chain(&c[2], NULL, 0, &c[0], 1, AU_EKU_SERVER, T, e)); ck("servidor como cliente", !au_chain(&c[2], &c[1], 1, &c[0], 1, AU_EKU_CLIENT, T, e));
    r = au_chain(&c[4], &c[1], 1, &c[0], 1, AU_EKU_SERVER, T, e); ck("folha rsa", r && c[4].key.kty == AU_KRSA); ck("vencido", !au_chain(&c[2], &c[1], 1, &c[0], 1, AU_EKU_SERVER, T + 86400LL * 4000, e)); ck("ainda nao vale", !au_chain(&c[2], &c[1], 1, &c[0], 1, AU_EKU_SERVER, T - 86400LL * 30, e));
    ck("intermediario vencido", !au_chain(&c[2], &c[5], 1, &c[0], 1, AU_EKU_SERVER, T, e)); ck("mesmo nome, outra chave", !au_chain(&c[2], &c[6], 1, &c[0], 1, AU_EKU_SERVER, T, e)); ck("extensao critica", !au_chain(&c[7], &c[1], 1, &c[0], 1, AU_EKU_SERVER, T, e) && strstr(e, "critical")); const AuCert m2[2] = { c[1], c[3] }; ck("folha assinando folha", !au_chain(&c[8], m2, 2, &c[0], 1, AU_EKU_SERVER, T, e));
    ck("nome", au_host_ok(&c[2], "www.example.com") && au_host_ok(&c[2], "A.api.example.com") && !au_host_ok(&c[2], "a.b.api.example.com") && !au_host_ok(&c[2], "api.example.com") && !au_host_ok(&c[2], "example.com") && !au_host_ok(&c[2], "cn-only.example.com") && au_host_ok(&c[2], "10.0.0.7") && !au_host_ok(&c[2], "10.0.0.8"));
    char id[200]; r = au_mtls(&c[3], &c[1], 1, &c[0], 1, "spiffe://corp/", T, id, sizeof id, e); ck("tls mutuo", r && !strcmp(id, "spiffe://corp/billing")); if (!r) puts(e); ck("tls mutuo outro dominio", !au_mtls(&c[3], &c[1], 1, &c[0], 1, "spiffe://other/", T, id, sizeof id, e)); ck("servidor no tls mutuo", !au_mtls(&c[2], &c[1], 1, &c[0], 1, "spiffe://corp/", T, id, sizeof id, e));
    for (int k = 0; k < 9; k++) for (size_t i = 0; i < b[k].n; i++) { uint8_t *d = malloc(b[k].n); memcpy(d, b[k].p, b[k].n); d[i] ^= 1 << (i % 8); AuCert x; if (au_cert(&x, d, b[k].n, e)) { int pos = 0; char n[300]; while (au_san(&x, &pos, n, sizeof n)) ; if (k == 2 && i % 9 == 0) ck("certificado mexido", !au_chain(&x, &c[1], 1, &c[0], 1, AU_EKU_SERVER, T, e)); au_cert_free(&x); } free(d); d = malloc(i + 1); memcpy(d, b[k].p, i); if (au_cert(&x, d, i, e)) ck("certificado cortado", 0); free(d); }
    /* RSA-PSS e PKCS#1 v1.5 feitos pelo openssl */
    char *ps = slurp(dir, "pss.jwt"), *es = slurp(dir, "es384.jwt"); AuTok t; const AuJwtPol w = { ~0u, NULL, NULL, NULL, 0, 0, 0 }; ps[strcspn(ps, "\r\n")] = es[strcspn(es, "\r\n")] = 0; r = au_jwt_verify(&t, ps, strlen(ps), &c[4].key, 1, &w, T, e); ck("PS256 do openssl", r); if (r) au_tok_free(&t); else puts(e); r = au_jwt_verify(&t, es, strlen(es), &c[0].key, 1, &w, T, e); ck("ES384 do openssl", r); if (r) au_tok_free(&t); else puts(e); free(ps); free(es);
    for (int i = 0; i < 9; i++) { au_cert_free(&c[i]); au_free(&b[i]); }
}
int main(int argc, char **argv) {
    t_prim(); t_json(); t_otp(); t_password(); t_jwt(); t_session(); t_oauth(); t_webauthn(); t_token(); t_threshold(); t_opaque(); t_policy(); if (argc > 1) t_x509(argv[1]);
    printf("auth: %d checks, %d failed\n", N, F); return F != 0;
}
