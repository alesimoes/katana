/* ---------- auth/opaque.c: OPAQUE-3DH (RFC 9807), P256-SHA256, HKDF e HMAC com SHA-256 ----------
 * O servidor nunca ve a senha, nem no cadastro, e quem rouba o banco ainda tem de atacar senha por senha. ksf = 1 aplica scrypt
 * (N=32768, r=8, p=1, a configuracao da RFC); ksf = 0 (identidade) existe so para os vetores. Para usuario inexistente, chame
 * au_op_fake uma vez e responda com ela. A OPRF pode ser t-de-n: passe em `eval` o ponto juntado por au_oprf_join. */
#define AU_KE1 98
#define AU_KE2 259
#define AU_REC 129
typedef struct { const char *ctx, *client, *server; int ksf; } AuOp;      /* client/server NULL: valem as chaves publicas */
typedef struct { AuSc blind, eph; uint8_t ke1[AU_KE1]; AuB pw; } AuOpClient;
static void au_op_client_free(AuOpClient *s) { au_free(&s->pw); au_wipe(s, sizeof *s); }
static void au_op_exp(const uint8_t prk[32], const void *a, size_t an, const char *label, uint8_t *out, size_t n) { AuB b = {0}; if (an) au_add(&b, a, an); au_str(&b, label); au_hkdf_expand(prk, b.p, b.n, out, n); au_free(&b); }
static void au_op_dhkey(const uint8_t seed[32], AuSc *k, uint8_t pub[33]) { AuPt P; if (!au_oprf_key(seed, "OPAQUE-DeriveDiffieHellmanKeyPair", k)) die("opaque: chave"); au_gmul(au_curve(AU_P256), &P, k); au_ptput(au_curve(AU_P256), pub, &P, 1); }
static void au_op_ident(AuB *b, const char *id, const uint8_t pub[33]) { const size_t n = id ? strlen(id) : 33; au_be(b, n, 2); if (id) au_str(b, id); else au_add(b, pub, 33); }
static int au_op_rpw(const AuOp *o, const AuB *pw, const AuSc *blind, const uint8_t ev[33], uint8_t rpw[32]) {
    uint8_t y[64], z[16] = {0}; if (!au_oprf_finish(pw->p, pw->n, blind, ev, y)) return 0;
    if (!o->ksf) memcpy(y + 32, y, 32); else if (!au_scrypt(y, 32, z, 16, 32768, 8, 1, y + 32, 32)) return 0;
    au_hmac(AU_SHA256, NULL, 0, y, 64, rpw); au_wipe(y, 64); return 1;
}
/* do envelope: chave privada do cliente, chave de exportacao e a marca que o autentica */
static void au_op_env(const AuOp *o, const uint8_t rpw[32], const uint8_t nonce[32], const uint8_t spk[33], AuSc *k, uint8_t cpk[33], uint8_t exp[32], uint8_t tag[32]) {
    uint8_t ak[32], seed[32]; AuB b = {0}; au_op_exp(rpw, nonce, 32, "AuthKey", ak, 32); au_op_exp(rpw, nonce, 32, "ExportKey", exp, 32); au_op_exp(rpw, nonce, 32, "PrivateKey", seed, 32); au_op_dhkey(seed, k, cpk);
    au_add(&b, nonce, 32); au_add(&b, spk, 33); au_op_ident(&b, o->server, spk); au_op_ident(&b, o->client, cpk); au_hmac(AU_SHA256, ak, 32, b.p, b.n, tag); au_free(&b); au_wipe(ak, 32); au_wipe(seed, 32);
}
/* cadastro: cliente -> req (33) -> servidor -> resp (66) -> cliente -> rec (129), que o servidor guarda */
static int au_op_reg1(AuOpClient *s, const char *pw, uint8_t req[33]) { memset(s, 0, sizeof *s); au_add(&s->pw, pw, strlen(pw)); return au_oprf_blind(s->pw.p, s->pw.n, &s->blind, req); }
static int au_op_oprfkey(const uint8_t seed[32], const char *cred, AuSc *k) { uint8_t s[32]; au_op_exp(seed, cred, strlen(cred), "OprfKey", s, 32); const int ok = au_oprf_key(s, "OPAQUE-DeriveKeyPair", k); au_wipe(s, 32); return ok; }
static int au_op_eval(const uint8_t seed[32], const char *cred, const uint8_t in[33], uint8_t out[33]) { AuSc k; const int ok = au_op_oprfkey(seed, cred, &k) && au_oprf_eval(&k, in, out); au_wipe(&k, sizeof k); return ok; }
static int au_op_reg2(const uint8_t seed[32], const char *cred, const uint8_t spk[33], const uint8_t req[33], uint8_t resp[66]) { memcpy(resp + 33, spk, 33); return au_op_eval(seed, cred, req, resp); }
static int au_op_reg3(const AuOp *o, AuOpClient *s, const uint8_t resp[66], uint8_t rec[AU_REC], uint8_t exp[32]) {
    uint8_t rpw[32]; AuSc k; AuPt P; int ok = au_ptget(au_curve(AU_P256), &P, resp + 33, 33) && au_op_rpw(o, &s->pw, &s->blind, resp, rpw);
    if (ok) { au_random(rec + 65, 32); au_op_exp(rpw, NULL, 0, "MaskingKey", rec + 33, 32); au_op_env(o, rpw, rec + 65, resp + 33, &k, rec, exp, rec + 97); }
    au_wipe(rpw, 32); au_wipe(&k, sizeof k); au_op_client_free(s); return ok;
}
static void au_op_fake(uint8_t rec[AU_REC]) { AuSc k; AuPt P; au_scrand(au_curve(AU_P256), &k); au_gmul(au_curve(AU_P256), &P, &k); au_ptput(au_curve(AU_P256), rec, &P, 1); au_random(rec + 33, 32); memset(rec + 65, 0, 64); }
/* entrada */
static int au_op_ke1(AuOpClient *s, const char *pw, uint8_t ke1[AU_KE1]) {
    uint8_t seed[32]; if (!au_op_reg1(s, pw, s->ke1)) return 0;
    au_random(s->ke1 + 33, 32); au_random(seed, 32); au_op_dhkey(seed, &s->eph, s->ke1 + 65); memcpy(ke1, s->ke1, AU_KE1); au_wipe(seed, 32); return 1;
}
static void au_op_label(const uint8_t sec[32], const char *label, const uint8_t *ctx, size_t cn, uint8_t out[32]) { AuB b = {0}; au_be(&b, 32, 2); au_put(&b, (unsigned)strlen(label) + 7); au_str(&b, "OPAQUE-"); au_str(&b, label); au_put(&b, (unsigned)cn); if (cn) au_add(&b, ctx, cn); au_hkdf_expand(sec, b.p, b.n, out, 32); au_free(&b); }
/* das tres trocas Diffie-Hellman: marca do servidor, marca do cliente e chave da sessao. ke2 ate a chave efemera do servidor (227 bytes) */
static void au_op_keys(const AuOp *o, const uint8_t ikm[99], const uint8_t *ke1, const uint8_t *ke2, const uint8_t cpk[33], const uint8_t spk[33], uint8_t sm[32], uint8_t cm[32], uint8_t sess[32]) {
    AuB b = {0}; uint8_t h[32], prk[32], hs[32], k[32]; au_str(&b, "OPAQUEv1-"); au_be(&b, strlen(o->ctx), 2); au_str(&b, o->ctx); au_op_ident(&b, o->client, cpk); au_add(&b, ke1, AU_KE1); au_op_ident(&b, o->server, spk); au_add(&b, ke2, 227);
    au_sha256(b.p, b.n, h); au_hmac(AU_SHA256, NULL, 0, ikm, 99, prk); au_op_label(prk, "HandshakeSecret", h, 32, hs); au_op_label(prk, "SessionKey", h, 32, sess);
    au_op_label(hs, "ServerMAC", NULL, 0, k); au_hmac(AU_SHA256, k, 32, h, 32, sm); au_add(&b, sm, 32); au_sha256(b.p, b.n, h); au_op_label(hs, "ClientMAC", NULL, 0, k); au_hmac(AU_SHA256, k, 32, h, 32, cm);
    au_free(&b); au_wipe(prk, 32); au_wipe(hs, 32); au_wipe(k, 32);
}
static int au_op_ke2(const AuOp *o, const uint8_t seed[32], const char *cred, const AuSc *sk, const uint8_t rec[AU_REC], const uint8_t ke1[AU_KE1], const uint8_t *eval, uint8_t ke2[AU_KE2], uint8_t want[32], uint8_t sess[32]) {
    AuPt S; uint8_t spk[33], pad[97], es[32], ikm[99]; AuSc e; au_gmul(au_curve(AU_P256), &S, sk); au_ptput(au_curve(AU_P256), spk, &S, 1);
    if (eval) memcpy(ke2, eval, 33); else if (!au_op_eval(seed, cred, ke1, ke2)) return 0;
    au_random(ke2 + 33, 32); au_op_exp(rec + 33, ke2 + 33, 32, "CredentialResponsePad", pad, 97);
    for (int i = 0; i < 97; i++) ke2[65 + i] = pad[i] ^ (i < 33 ? spk[i] : rec[65 + i - 33]);
    au_random(ke2 + 162, 32); au_random(es, 32); au_op_dhkey(es, &e, ke2 + 194); const int ok = au_oprf_eval(&e, ke1 + 65, ikm) && au_oprf_eval(sk, ke1 + 65, ikm + 33) && au_oprf_eval(&e, rec, ikm + 66);
    if (ok) au_op_keys(o, ikm, ke1, ke2, rec, spk, ke2 + 227, want, sess);
    au_wipe(ikm, 99); au_wipe(&e, sizeof e); au_wipe(es, 32); return ok;
}
static int au_op_ke3(const AuOp *o, AuOpClient *s, const uint8_t ke2[AU_KE2], uint8_t ke3[32], uint8_t sess[32], uint8_t exp[32]) {      /* 0: senha errada ou servidor falso, sem distinguir */
    uint8_t rpw[32], mk[32], pad[97], cpk[33], tag[32], ikm[99], sm[32]; AuSc k; AuPt P; int ok = au_op_rpw(o, &s->pw, &s->blind, ke2, rpw);
    if (ok) {
        au_op_exp(rpw, NULL, 0, "MaskingKey", mk, 32); au_op_exp(mk, ke2 + 33, 32, "CredentialResponsePad", pad, 97); for (int i = 0; i < 97; i++) pad[i] ^= ke2[65 + i];
        au_op_env(o, rpw, pad + 33, pad, &k, cpk, exp, tag);
        ok = au_eq(tag, pad + 65, 32) && au_ptget(au_curve(AU_P256), &P, pad, 33) && au_oprf_eval(&s->eph, ke2 + 194, ikm) && au_oprf_eval(&s->eph, pad, ikm + 33) && au_oprf_eval(&k, ke2 + 194, ikm + 66);
        if (ok) { au_op_keys(o, ikm, s->ke1, ke2, cpk, pad, sm, ke3, sess); ok = au_eq(sm, ke2 + 227, 32); }
    }
    if (!ok) { au_wipe(ke3, 32); au_wipe(sess, 32); au_wipe(exp, 32); }
    au_wipe(rpw, 32); au_wipe(mk, 32); au_wipe(pad, 97); au_wipe(ikm, 99); au_wipe(&k, sizeof k); au_op_client_free(s); return ok;
}
static int au_op_finish(const uint8_t want[32], const uint8_t ke3[32]) { return au_eq(want, ke3, 32); }      /* so depois disto a chave da sessao vale */
