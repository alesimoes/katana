/* ---------- auth/oauth.c: OAuth 2.1, OpenID Connect e DPoP (RFC 7636, 8252, 9207, 9449, 9700) ----------
 * Lado servidor: pedido de autorizacao, codigo de uso unico, renovacao com troca e deteccao de reuso. Lado cliente: PKCE, retorno, ID token.
 * Nao faz HTTP: recebe os campos ja lidos e devolve o que responder. Sem implicit, sem senha do usuario, sem PKCE "plain". */
static void au_rand_b64(AuB *o, size_t n) { uint8_t r[64]; if (n > 64) n = 64; au_random(r, n); au_b64u(o, r, n); au_wipe(r, 64); }
static void au_pkce(const char *verifier, AuB *o) { uint8_t h[32]; au_sha256(verifier, strlen(verifier), h); au_b64u(o, h, 32); }
static int au_pkce_ok(const char *verifier, const char *challenge) {
    if (!verifier || !challenge) return 0;
    const size_t n = strlen(verifier); if (n < 43 || n > 128) return 0;
    for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)verifier[i]) && !strchr("-._~", verifier[i])) return 0;
    AuB b = {0}; au_pkce(verifier, &b); const int ok = au_eqs((char *)b.p, challenge); au_free(&b); return ok;
}
typedef struct { const char *id; const char *const *redirects; int confidential; const char *scopes; } AuOaClient;      /* scopes separados por espaco */
/* igualdade exata; so no loopback por IP a porta pode variar (aplicativo nativo, RFC 8252 7.3) */
static int au_redirect_ok(const char *reg, const char *got) {
    static const char *const lo[2] = { "http://127.0.0.1", "http://[::1]" };
    if (!strcmp(reg, got)) return 1;
    for (int i = 0; i < 2; i++) {
        const size_t l = strlen(lo[i]); if (strncmp(reg, lo[i], l) || strncmp(got, lo[i], l)) continue;
        const char *a = reg + l, *b = got + l;
        if ((*a && *a != ':' && *a != '/') || (*b && *b != ':' && *b != '/')) continue;
        if (*a == ':') for (a++; isdigit((unsigned char)*a); a++) ;
        if (*b == ':') { int k = 0; for (b++; isdigit((unsigned char)*b); b++) k++; if (!k || k > 5) return 0; }
        return !strcmp(a, b);
    }
    return 0;
}
static int au_scope_sub(const char *ask, const char *have) {      /* cada palavra pedida existe na lista */
    for (const char *p = ask ? ask : ""; *p;) {
        const size_t l = strcspn(p, " "); int ok = !l;
        for (const char *q = have ? have : ""; *q && !ok;) { const size_t m = strcspn(q, " "); ok = m == l && !memcmp(p, q, l); q += m; while (*q == ' ') q++; }
        if (!ok) return 0;
        p += l; while (*p == ' ') p++;
    }
    return 1;
}
typedef struct { const char *client_id, *redirect_uri, *response_type, *scope, *state, *challenge, *method, *nonce; } AuOaReq;
/* 1 = pode pedir o consentimento. *back = 0: erro que NAO pode ser mandado para redirect_uri (cliente ou endereco nao conferem) */
static int au_oa_authorize(const AuOaClient *c, const AuOaReq *r, int *back, char *err) {
    int ok = 0; *back = 0;
    if (!c || !r->client_id || strcmp(c->id, r->client_id)) return au_fail(err, "invalid_client: unknown client_id");
    for (const char *const *u = c->redirects; r->redirect_uri && *u; u++) ok |= au_redirect_ok(*u, r->redirect_uri);
    if (!ok) return au_fail(err, "invalid_request: redirect_uri is not registered");
    *back = 1;
    if (!r->response_type || strcmp(r->response_type, "code")) return au_fail(err, "unsupported_response_type: only code");
    if (!r->challenge || strlen(r->challenge) != 43) return au_fail(err, "invalid_request: PKCE code_challenge required");
    if (!r->method || strcmp(r->method, "S256")) return au_fail(err, "invalid_request: code_challenge_method must be S256");
    if (!au_scope_sub(r->scope, c->scopes)) return au_fail(err, "invalid_scope");
    if (r->scope && au_scope_sub("openid", r->scope) && !r->nonce && !r->state) return au_fail(err, "invalid_request: send state or nonce");
    return 1;
}
/* concessoes: um codigo e as renovacoes que nascem dele formam uma familia; reuso de qualquer peca derruba a familia inteira */
typedef struct { uint8_t h[32]; int kind, spent; uint64_t family; int64_t exp; char client[64], sub[80], redirect[300], challenge[48], scope[200], nonce[80], jkt[48]; } AuGrant;      /* kind: 1 codigo, 2 renovacao */
typedef struct { AuGrant *v; int cap; uint64_t next; } AuGrants;
static AuGrant *au_gr_new(AuGrants *t, int64_t now, AuB *secret) {
    AuGrant *g = NULL; for (int i = 0; i < t->cap && !g; i++) if (!t->v[i].kind || t->v[i].exp <= now) g = &t->v[i];
    if (!g) return NULL;
    memset(g, 0, sizeof *g); const size_t a = secret->n; au_rand_b64(secret, 32); au_sha256(secret->p + a, secret->n - a, g->h); return g;
}
static void au_gr_kill(AuGrants *t, uint64_t fam) { for (int i = 0; i < t->cap; i++) if (t->v[i].kind && t->v[i].family == fam) { t->v[i].spent = 1; t->v[i].family = fam; } }
static AuGrant *au_gr_find(AuGrants *t, int kind, const char *secret, int64_t now) {
    uint8_t h[32]; if (!secret) return NULL;
    au_sha256(secret, strlen(secret), h);
    for (int i = 0; i < t->cap; i++) if (t->v[i].kind == kind && t->v[i].exp > now && au_eq(t->v[i].h, h, 32)) return &t->v[i];
    return NULL;
}
static int au_cp(char *d, size_t cap, const char *s) { if (!s) s = ""; if (strlen(s) >= cap) return 0; strcpy(d, s); return 1; }
static int au_oa_code(AuGrants *t, const AuOaReq *r, const char *sub, int64_t now, AuB *code) {      /* depois do consentimento */
    AuGrant *g = au_gr_new(t, now, code); if (!g) return 0;
    if (!au_cp(g->client, sizeof g->client, r->client_id) || !au_cp(g->sub, sizeof g->sub, sub) || !au_cp(g->redirect, sizeof g->redirect, r->redirect_uri) || !au_cp(g->challenge, sizeof g->challenge, r->challenge) ||
        !au_cp(g->scope, sizeof g->scope, r->scope) || !au_cp(g->nonce, sizeof g->nonce, r->nonce)) { memset(g, 0, sizeof *g); return 0; }
    g->kind = 1; g->exp = now + 60; g->family = ++t->next; return 1;
}
static int au_oa_refresh_new(AuGrants *t, const AuGrant *from, const char *scope, const char *jkt, int64_t now, int life, AuB *tok) {
    const AuGrant src = *from; AuGrant *g = au_gr_new(t, now, tok); uint8_t h[32]; if (!g) return 0;
    memcpy(h, g->h, 32); *g = src; memcpy(g->h, h, 32); g->kind = 2; g->spent = 0; g->exp = now + life; g->challenge[0] = g->redirect[0] = 0;
    return au_cp(g->scope, sizeof g->scope, scope) && au_cp(g->jkt, sizeof g->jkt, jkt);
}
/* troca do codigo. client_id ja autenticado quando confidencial; jkt = chave DPoP do pedido ou NULL. Em *g a concessao para emitir o token */
static int au_oa_exchange(AuGrants *t, const char *code, const char *client, const char *redirect, const char *verifier, const char *jkt, int64_t now, AuGrant *g, AuB *refresh, char *err) {
    AuGrant *c = au_gr_find(t, 1, code, now); if (!c) return au_fail(err, "invalid_grant: unknown or expired code");
    if (c->spent) { au_gr_kill(t, c->family); return au_fail(err, "invalid_grant: code used twice, every token from it was revoked"); }
    c->spent = 1; c->exp = now + 600;                                     /* fica na tabela para reconhecer o reuso */
    if (!client || strcmp(client, c->client)) return au_fail(err, "invalid_grant: code belongs to another client");
    if (!redirect || strcmp(redirect, c->redirect)) return au_fail(err, "invalid_grant: redirect_uri differs from the request");
    if (!au_pkce_ok(verifier, c->challenge)) return au_fail(err, "invalid_grant: PKCE verification failed");
    *g = *c; if (jkt && !au_cp(g->jkt, sizeof g->jkt, jkt)) return au_fail(err, "invalid_dpop_proof");
    return !refresh || au_oa_refresh_new(t, c, c->scope, jkt, now, 30 * 86400, refresh) || au_fail(err, "server_error: grant table full");
}
static int au_oa_refresh(AuGrants *t, const char *tok, const char *client, const char *scope, const char *jkt, int64_t now, AuGrant *g, AuB *next, char *err) {
    AuGrant *r = au_gr_find(t, 2, tok, now); if (!r) return au_fail(err, "invalid_grant: unknown or expired refresh token");
    if (r->spent) { au_gr_kill(t, r->family); return au_fail(err, "invalid_grant: refresh token reused, the whole family was revoked"); }
    if (!client || strcmp(client, r->client)) return au_fail(err, "invalid_grant: refresh token belongs to another client");
    if (r->jkt[0] && (!jkt || strcmp(jkt, r->jkt))) return au_fail(err, "invalid_grant: refresh token is bound to another key");
    if (scope && !au_scope_sub(scope, r->scope)) return au_fail(err, "invalid_scope: cannot grow the scope");
    const AuGrant old = *r; const size_t mark = next->n;
    if (!au_oa_refresh_new(t, &old, old.scope, old.jkt, now, 30 * 86400, next)) { next->n = mark; return au_fail(err, "server_error: grant table full"); }
    r->spent = 1; *g = old; if (scope) au_cp(g->scope, sizeof g->scope, scope);
    return 1;
}
/* cliente: o retorno. iss e exigido quando o servidor anuncia authorization_response_iss_parameter_supported (ataque de mistura) */
static int au_oa_callback(const char *want_state, const char *state, const char *want_iss, const char *iss, int need_iss, const char *error, const char *code, char *err) {
    if (!want_state || !*want_state || !state || !au_eqs(want_state, state)) return au_fail(err, "state does not match this browser session");
    if ((need_iss && !iss) || (iss && (!want_iss || strcmp(iss, want_iss)))) return au_fail(err, "response came from another issuer (mix-up)");
    if (error) return au_fail(err, "authorization failed: %.80s", error);
    return (code && *code) || au_fail(err, "no code in the response");
}
/* ID token: assinatura e claims pela politica (iss e aud = client_id), mais azp, nonce, auth_time e at_hash */
static int au_oidc_idtoken(AuTok *t, const char *s, const AuKey *k, int nk, unsigned allow, const char *iss, const char *client, const char *nonce, const char *access, int max_age, int64_t now, char *err) {
    const AuJwtPol w = { allow, iss, client, NULL, 60, 0, 0 };
    if (!iss || !client) return au_fail(err, "issuer and client_id are required");
    if (!au_jwt_verify(t, s, strlen(s), k, nk, &w, now, err)) return 0;
    const AuJ *aud = au_jget(t->pay, "aud"); const char *azp = au_jgets(t->pay, "azp"), *n = au_jgets(t->pay, "nonce"), *ah = au_jgets(t->pay, "at_hash"), *sub = au_jgets(t->pay, "sub"); int ok = 1;
    if (!sub || !*sub || strlen(sub) > 255) ok = au_fail(err, "ID token without sub");
    else if (au_jint(t->pay, "iat", -1) < 0) ok = au_fail(err, "ID token without iat");
    else if (aud->t == AJ_ARR && aud->kid && aud->kid->next && !azp) ok = au_fail(err, "several audiences and no azp");
    else if (azp && strcmp(azp, client)) ok = au_fail(err, "azp is another client");
    else if (nonce && (!n || !au_eqs(nonce, n))) ok = au_fail(err, "nonce does not match (replayed ID token)");
    else if (max_age && (au_jint(t->pay, "auth_time", -1) < 0 || now - au_jint(t->pay, "auth_time", 0) > max_age + 60)) ok = au_fail(err, "login is older than max_age");
    if (ok && access && ah) {
        uint8_t h[64]; AuB b = {0}; const int hl = au_hash(au_alghash(t->alg), access, strlen(access), h); au_b64u(&b, h, (size_t)hl / 2);
        if (!au_eqs((char *)b.p, ah)) ok = au_fail(err, "at_hash does not match the access token");
        au_free(&b);
    }
    if (!ok) au_tok_free(t);
    return ok;
}

/* ---- DPoP: o token so vale com a prova da chave ---- */
typedef struct { uint8_t h[256][32]; int64_t until[256]; } AuReplay;      /* cheio = recusa: nunca esquece um jti que ainda vale */
static int au_replay(AuReplay *r, const char *a, const char *b, int64_t now, int64_t until) {      /* 1 = primeira vez */
    AuHash h; uint8_t d[32]; int k = -1; au_hinit(&h, AU_SHA256); au_hadd(&h, a, strlen(a) + 1); au_hadd(&h, b, strlen(b)); au_hend(&h, d);
    for (int i = 0; i < 256; i++) { if (r->until[i] <= now) { if (k < 0) k = i; } else if (!memcmp(r->h[i], d, 32)) return 0; }
    if (k < 0) return 0;
    memcpy(r->h[k], d, 32); r->until[k] = until; return 1;
}
static int au_htu(AuB *o, const char *u) {      /* esquema e host em minusculas, porta padrao fora, sem consulta nem fragmento */
    const char *h = strstr(u, "://"); if (!h) return 0;
    h += 3; const size_t hl = strcspn(h, "/?#"); const int tls = !strncasecmp(u, "https://", 8), plain = !strncasecmp(u, "http://", 7);
    if (!hl || (!tls && !plain) || memchr(h, '@', hl)) return 0;
    for (const char *p = u; p < h + hl; p++) au_put(o, (unsigned)tolower((unsigned char)*p));
    const char *dp = tls ? ":443" : ":80"; const size_t dl = strlen(dp);
    if (o->n > dl && !memcmp(o->p + o->n - dl, dp, dl)) { o->n -= dl; o->p[o->n] = 0; }
    const size_t pl = strcspn(h + hl, "?#"); if (pl) au_add(o, h + hl, pl); else au_put(o, '/');
    return 1;
}
/* confere a prova; em jkt sai a impressao da chave, a comparar com cnf.jkt do token. access: o token apresentado (exige ath); nonce: o que o
   servidor pediu, ou NULL. window: idade maxima da prova em segundos */
static int au_dpop(const char *proof, const char *htm, const char *htu, const char *access, const char *nonce, int window, int64_t now, AuReplay *rp, AuB *jkt, char *err) {
    AuTok t; AuKey k; AuB a = {0}, b = {0}, th = {0}; int ok = 0, havek = 0; jkt->n = 0;      /* sobra de outra chamada mudaria a chave da tabela de repetidos */
    if (!au_tok_open(&t, proof, strlen(proof), err)) return 0;
    const AuJ *jw = au_jget(t.hdr, "jwk");
    if (!au_typ_ok(au_jgets(t.hdr, "typ"), "dpop+jwt")) { au_fail(err, "proof typ is not dpop+jwt"); goto end; }
    if (!jw || au_jget(jw, "d") || au_jget(jw, "k") || au_jget(jw, "p")) { au_fail(err, "proof must carry a public jwk"); goto end; }
    if (!au_jwk(&k, jw, err)) goto end;
    havek = 1; k.kid[0] = 0;
    if (!au_tok_sig(&t, &k, 1, AU_ALLOW_ASYM, err)) goto end;      /* so assimetrico */
    if (!t.pb.p || !(t.pay = au_jparse((char *)t.pb.p, t.pb.n, err))) goto end;
    const char *jti = au_jgets(t.pay, "jti"), *m = au_jgets(t.pay, "htm"), *u = au_jgets(t.pay, "htu"), *ath = au_jgets(t.pay, "ath"), *no = au_jgets(t.pay, "nonce"); const int64_t iat = au_jint(t.pay, "iat", -1);
    if (!jti || strlen(jti) < 8 || strlen(jti) > 256) au_fail(err, "proof without a usable jti");
    else if (!m || strcmp(m, htm)) au_fail(err, "proof is for another method");
    else if (!u || !au_htu(&a, u) || !au_htu(&b, htu) || strcmp((char *)a.p, (char *)b.p)) au_fail(err, "proof is for another address");
    else if (iat < 0 || iat > now + 5 || now - iat > window) au_fail(err, "proof too old or from the future");
    else if (nonce && (!no || !au_eqs(nonce, no))) au_fail(err, "use_dpop_nonce");
    else {
        ok = 1;
        if (access) { uint8_t h[32]; au_sha256(access, strlen(access), h); au_b64u(&th, h, 32); if (!ath || !au_eqs((char *)th.p, ath)) ok = au_fail(err, "proof is for another access token (ath)"); }
        if (ok) ok = au_thumb(jw, jkt) || au_fail(err, "bad jwk");
        if (ok && rp && !au_replay(rp, (char *)jkt->p, jti, now, iat + window + 1)) ok = au_fail(err, "proof replayed (jti)");
    }
end:
    if (havek) au_key_free(&k);
    au_free(&a); au_free(&b); au_free(&th); au_tok_free(&t); return ok;
}
/* token preso a chave: cnf.jkt (DPoP) ou cnf.x5t#S256 (certificado do cliente, RFC 8705). Token com cnf nunca vale como Bearer */
static int au_cnf_ok(const AuJ *pay, const char *jkt, const uint8_t *cert, size_t cn, char *err) {
    const AuJ *c = au_jget(pay, "cnf"); const char *a = au_jgets(c, "jkt"), *x = au_jgets(c, "x5t#S256");
    if (!c) return !jkt || au_fail(err, "DPoP scheme with a token that is not bound to a key");
    if (!a && !x) return au_fail(err, "token bound by a method this server does not know");
    if (a && (!jkt || !au_eqs(a, jkt))) return au_fail(err, "token is bound to another key");
    if (x) { uint8_t h[32]; AuB b = {0}; if (!cert) return au_fail(err, "token needs its client certificate"); au_sha256(cert, cn, h); au_b64u(&b, h, 32); const int ok = au_eqs((char *)b.p, x); au_free(&b); if (!ok) return au_fail(err, "token is bound to another certificate"); }
    return 1;
}
