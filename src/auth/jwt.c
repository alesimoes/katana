/* ---------- auth/jwt.c: JWS compacto e JWT (RFC 7515, 7517, 7518, 7519, 7638, 8725) ----------
 * Defesas: "none" e qualquer algoritmo desconhecido nao tem numero aqui, logo nunca passam; o servidor diz quais aceita (politica) e cada
 * chave so serve ao tipo dela, entao uma chave publica RSA/EC nunca vira segredo de HMAC; jwk, jku, x5u e x5c do cabecalho sao ignorados
 * (a chave vem do servidor); "crit" e recusado; exp e obrigatorio salvo ordem contraria. JWE (5 partes) nao e aceito. */
enum { AU_HS256 = 1, AU_HS384, AU_HS512, AU_RS256, AU_RS384, AU_RS512, AU_PS256, AU_PS384, AU_PS512, AU_ES256, AU_ES384, AU_NALG };
static const char *const AU_ALGN[AU_NALG] = { "", "HS256", "HS384", "HS512", "RS256", "RS384", "RS512", "PS256", "PS384", "PS512", "ES256", "ES384" };
#define AU_ALLOW(a) (1u << (a))
#define AU_ALLOW_ASYM (AU_ALLOW(AU_RS256) | AU_ALLOW(AU_PS256) | AU_ALLOW(AU_ES256) | AU_ALLOW(AU_ES384))
static int au_algid(const char *s) { for (int i = 1; s && i < AU_NALG; i++) if (!strcmp(AU_ALGN[i], s)) return i; return 0; }
static int au_alghash(int a) { return a >= AU_ES256 ? (a == AU_ES256 ? AU_SHA256 : AU_SHA384) : AU_SHA256 + (a - 1) % 3; }
enum { AU_KOCT = 1, AU_KRSA, AU_KEC };
typedef struct { int kty, alg, crv; char kid[128]; AuB k, n, e; AuPt q; } AuKey;      /* alg = 0: qualquer um do tipo da chave */
static void au_key_free(AuKey *k) { au_free(&k->k); au_free(&k->n); au_free(&k->e); }
static int au_alg_fits(const AuKey *k, int a) {
    if (k->alg && k->alg != a) return 0;
    return k->kty == AU_KOCT ? a <= AU_HS512 : k->kty == AU_KRSA ? a >= AU_RS256 && a <= AU_PS512 : k->kty == AU_KEC && a == (k->crv == AU_P256 ? AU_ES256 : AU_ES384);
}
static int au_key_oct(AuKey *k, const void *s, size_t n, char *err) {
    memset(k, 0, sizeof *k);
    if (n < 32) return au_fail(err, "HMAC key shorter than 32 bytes");
    if ((n > 10 && !memcmp(s, "-----BEGIN", 10)) || (n > 60 && ((const uint8_t *)s)[0] == 0x30 && ((const uint8_t *)s)[1] >= 0x59)) return au_fail(err, "this HMAC key is a public key or certificate (key confusion)");
    k->kty = AU_KOCT; au_add(&k->k, s, n); return 1;
}
static int au_jb64(const AuJ *o, const char *k, AuB *b) { const char *s = au_jgets(o, k); return s && *s && au_b64u_dec(b, s, strlen(s)); }
static int au_jwk(AuKey *k, const AuJ *j, char *err) {
    const char *t = au_jgets(j, "kty"), *kid = au_jgets(j, "kid"), *al = au_jgets(j, "alg"), *use = au_jgets(j, "use"); int ok = 0; memset(k, 0, sizeof *k);
    if (!t) return au_fail(err, "JWK without kty");
    if (use && strcmp(use, "sig")) return au_fail(err, "JWK use is not \"sig\"");
    if (!strcmp(t, "oct")) { AuB b = {0}; ok = au_jb64(j, "k", &b) ? au_key_oct(k, b.p, b.n, err) : au_fail(err, "bad k in JWK"); au_free(&b); if (!ok) return 0; }
    else if (!strcmp(t, "RSA")) { k->kty = AU_KRSA; ok = au_jb64(j, "n", &k->n) && au_jb64(j, "e", &k->e) && k->n.n >= 256; if (!ok) au_fail(err, "bad RSA JWK (n, e; at least 2048 bits)"); }
    else if (!strcmp(t, "EC")) {
        const char *c = au_jgets(j, "crv"); AuB p = {0}; k->kty = AU_KEC; k->crv = c && !strcmp(c, "P-256") ? AU_P256 : c && !strcmp(c, "P-384") ? AU_P384 : 0;
        au_put(&p, 4); ok = k->crv && au_jb64(j, "x", &p) && p.n == 1 + (size_t)au_curve(k->crv)->nb && au_jb64(j, "y", &p) && au_ptget(au_curve(k->crv), &k->q, p.p, p.n);
        au_free(&p); if (!ok) au_fail(err, "bad EC JWK (curve P-256 or P-384, point on the curve)");
    } else au_fail(err, "JWK kty \"%.20s\" not supported", t);
    if (ok && al) { const int a = au_algid(al); if (!a || !au_alg_fits(k, a)) ok = au_fail(err, "JWK alg does not match its kty"); k->alg = a; }
    if (ok && kid) { if (strlen(kid) >= sizeof k->kid) ok = au_fail(err, "kid too long"); else strcpy(k->kid, kid); }
    if (!ok) au_key_free(k);
    return ok;
}
/* JWKS ou uma JWK so; as chaves de tipo desconhecido sao puladas. Devolve quantas leu */
static int au_jwks(const AuJ *j, AuKey *v, int max, char *err) {
    const AuJ *a = au_jget(j, "keys"); int n = 0;
    if (!a) return max > 0 && au_jwk(v, j, err) ? 1 : 0;
    for (const AuJ *k = a->kid; k && n < max; k = k->next) n += au_jwk(&v[n], k, err);
    return n;
}
static void au_ptb64(const AuPt *q, AuB *x, AuB *y) { uint8_t b[65]; au_ptput(au_curve(AU_P256), b, q, 0); au_b64u(x, b + 1, 32); au_b64u(y, b + 33, 32); }
static void au_jwk_put(AuB *o, const AuPt *q) { AuB x = {0}, y = {0}; au_ptb64(q, &x, &y); au_fmt(o, "{\"crv\":\"P-256\",\"kty\":\"EC\",\"x\":\"%s\",\"y\":\"%s\"}", x.p, y.p); au_free(&x); au_free(&y); }
/* impressao da chave, RFC 7638 (base64url do SHA-256 dos campos obrigatorios em ordem) */
static int au_thumb(const AuJ *j, AuB *o) {
    static const char *const f[4][5] = { { "EC", "crv", "kty", "x", "y" }, { "RSA", "e", "kty", "n", NULL }, { "oct", "k", "kty", NULL, NULL }, { "OKP", "crv", "kty", "x", NULL } };
    const char *t = au_jgets(j, "kty"); AuB b = {0}; uint8_t h[32]; int r = 0;
    while (t && r < 4 && strcmp(f[r][0], t)) r++;
    if (!t || r == 4) return 0;
    for (int i = 1; i < 5 && f[r][i]; i++) { const char *v = au_jgets(j, f[r][i]); if (!v) { au_free(&b); return 0; } au_fmt(&b, "%s\"%s\":", i > 1 ? "," : "{", f[r][i]); au_jesc(&b, v); }
    au_put(&b, '}'); au_sha256(b.p, b.n, h); au_b64u(o, h, 32); au_free(&b); return 1;
}
static int au_sig_check(const AuKey *k, int alg, const void *msg, size_t mn, const uint8_t *sig, size_t sn) {
    uint8_t h[64]; const int ha = au_alghash(alg), hl = au_hlen(ha);
    if (!alg || !au_alg_fits(k, alg)) return 0;
    if (k->kty == AU_KOCT) { if (k->k.n < (size_t)hl) return 0; au_hmac(ha, k->k.p, k->k.n, msg, mn, h); return sn == (size_t)hl && au_eq(h, sig, sn); }
    au_hash(ha, msg, mn, h);
    if (k->kty == AU_KEC) { const AuCurve *c = au_curve(k->crv); return sn == 2 * (size_t)c->nb && au_ecdsa_verify(c, &k->q, h, (size_t)hl, sig, sig + c->nb); }
    return (alg <= AU_RS512 ? au_rsa_pkcs1 : au_rsa_pss)(ha, k->n.p, k->n.n, k->e.p, k->e.n, h, sig, sn);
}
/* token aberto: hdr e pay apontam para dentro de hb e pb */
typedef struct { AuB hb, pb, sig; AuJ *hdr, *pay; const char *tok; size_t signedn, n; int alg; } AuTok;
static void au_tok_free(AuTok *t) { au_jfree(t->hdr); au_jfree(t->pay); au_free(&t->hb); au_free(&t->pb); au_free(&t->sig); memset(t, 0, sizeof *t); }
static int au_tok_open(AuTok *t, const char *s, size_t n, char *err) {      /* so le: nada aqui prova que o token e verdadeiro */
    memset(t, 0, sizeof *t);
    const char *a = memchr(s, '.', n), *b = a ? memchr(a + 1, '.', n - (size_t)(a + 1 - s)) : NULL;
    if (n > 65536) return au_fail(err, "token over 64 KB");
    if (!b || memchr(b + 1, '.', n - (size_t)(b + 1 - s))) return au_fail(err, "not a signed compact token (three parts)");
    if (!au_b64u_dec(&t->hb, s, (size_t)(a - s)) || !au_b64u_dec(&t->pb, a + 1, (size_t)(b - a - 1)) || !au_b64u_dec(&t->sig, b + 1, n - (size_t)(b + 1 - s))) { au_tok_free(t); return au_fail(err, "token is not strict base64url"); }
    if (!t->hb.p || !(t->hdr = au_jparse((char *)t->hb.p, t->hb.n, err)) || t->hdr->t != AJ_OBJ) { au_tok_free(t); return au_fail(err, "bad token header"); }
    t->tok = s; t->n = n; t->signedn = (size_t)(b - s); t->alg = au_algid(au_jgets(t->hdr, "alg"));
    return 1;
}
/* so a assinatura */
static int au_tok_sig(AuTok *t, const AuKey *k, int nk, unsigned allow, char *err) {
    const char *al = au_jgets(t->hdr, "alg"), *kid = au_jgets(t->hdr, "kid");
    if (!t->alg) return au_fail(err, "algorithm \"%.20s\" is never accepted", al ? al : "(missing)");
    if (!(allow & AU_ALLOW(t->alg))) return au_fail(err, "algorithm %s is not in the allowed list", al);
    if (au_jget(t->hdr, "crit")) return au_fail(err, "token has a critical header this verifier does not know");
    int seen = 0;
    for (int i = 0; i < nk; i++) {
        if (kid && k[i].kid[0] && strcmp(kid, k[i].kid)) continue;
        if (!au_alg_fits(&k[i], t->alg)) continue;
        seen = 1;
        if (au_sig_check(&k[i], t->alg, t->tok, t->signedn, t->sig.p, t->sig.n)) return 1;
    }
    return au_fail(err, seen ? "signature does not verify" : "no key of the right type and kid for %s", al);
}
typedef struct {
    unsigned allow; const char *iss, *aud, *typ;      /* iss e aud: exigidos quando dados; typ: "at+jwt", "dpop+jwt"... */
    int leeway, max_age, no_exp;                      /* segundos; no_exp = 1 aceita token sem exp */
} AuJwtPol;
static int au_typ_ok(const char *got, const char *want) { if (!got) return 0; if (!strncasecmp(got, "application/", 12)) got += 12; return !strcasecmp(got, want); }
static int au_claims(const AuJ *p, const AuJwtPol *w, int64_t now, char *err) {
    static const char *const num[3] = { "exp", "nbf", "iat" }; const int64_t lw = w->leeway < 0 ? 0 : w->leeway > 300 ? 300 : w->leeway;
    if (!p || p->t != AJ_OBJ) return au_fail(err, "token payload is not a JSON object");
    for (int i = 0; i < 3; i++) { const AuJ *v = au_jget(p, num[i]); if (v && (v->t != AJ_NUM || v->i < 0 || v->i > (int64_t)1 << 40)) return au_fail(err, "%s is not a valid time", num[i]); }
    const int64_t exp = au_jint(p, "exp", -1), nbf = au_jint(p, "nbf", -1), iat = au_jint(p, "iat", -1); const char *iss = au_jgets(p, "iss");
    if (exp < 0 && !w->no_exp) return au_fail(err, "token without exp");
    if (exp >= 0 && now >= exp + lw) return au_fail(err, "token expired");
    if (nbf >= 0 && now + lw < nbf) return au_fail(err, "token not valid yet (nbf)");
    if (iat >= 0 && now + lw < iat) return au_fail(err, "token issued in the future (iat)");
    if (w->max_age && (iat < 0 || now - iat > w->max_age + lw)) return au_fail(err, "token too old");
    if (w->iss && (!iss || strcmp(iss, w->iss))) return au_fail(err, "wrong issuer");
    if (w->aud && !au_jhas(au_jget(p, "aud"), w->aud)) return au_fail(err, "token is not for this audience");
    return 1;
}
static int au_jwt_verify(AuTok *t, const char *s, size_t n, const AuKey *k, int nk, const AuJwtPol *w, int64_t now, char *err) {
    if (!au_tok_open(t, s, n, err)) return 0;
    if (!au_tok_sig(t, k, nk, w->allow, err)) goto no;
    if (w->typ && !au_typ_ok(au_jgets(t->hdr, "typ"), w->typ)) { au_fail(err, "token typ is not %s", w->typ); goto no; }
    if (!t->pb.p || !(t->pay = au_jparse((char *)t->pb.p, t->pb.n, err)) || !au_claims(t->pay, w, now, err)) goto no;
    return 1;
no: au_tok_free(t); return 0;
}
/* assina: hdr e o JSON do cabecalho com o "alg" certo. HS* com key->k; ES256 com d */
static int au_jwt_sign(AuB *o, int alg, const char *hdr, const char *pay, const AuKey *k, const AuSc *d) {
    uint8_t h[64]; const size_t a = o->n; const int ha = au_alghash(alg);
    if ((alg <= AU_HS512 && (!k || k->kty != AU_KOCT || k->k.n < (size_t)au_hlen(ha))) || (alg > AU_HS512 && (alg != AU_ES256 || !d))) return 0;
    au_b64u(o, hdr, strlen(hdr)); au_put(o, '.'); au_b64u(o, pay, strlen(pay));
    size_t hn; if (alg <= AU_HS512) hn = (size_t)au_hmac(ha, k->k.p, k->k.n, o->p + a, o->n - a, h);
    else { uint8_t m[32]; au_sha256(o->p + a, o->n - a, m); if (!au_ecdsa_sign(d, m, h)) return 0; hn = 64; }
    au_put(o, '.'); au_b64u(o, h, hn); return 1;
}
