/* ---------- auth/token.c: tokens com atenuacao (macaroon), identificadores descentralizados e credenciais verificaveis ----------
 * Macaroon: quem tem o token acrescenta restricoes sem falar com o servidor e ninguem as tira (cadeia de HMAC). So restricoes proprias;
 * as de terceiros sao recusadas na leitura. DID: did:key e did:jwk (a chave esta no nome, nada vai a rede); de did:web so sai o endereco.
 * Credenciais: SD-JWT com prova do portador (RFC 9901) e VC 2.0 em JWT (vc+jwt), ES256. */
static int au_iso(const char *s, int64_t *t) {      /* AAAA-MM-DDTHH:MM[:SS][.fff]Z (sem Z tambem: UTC) */
    int f[6] = {0}, k = 0, n = 0; if (sscanf(s, "%4d-%2d-%2dT%2d:%2d%n", &f[0], &f[1], &f[2], &f[3], &f[4], &n) != 5 || n != 16) return 0;
    s += n; if (*s == ':') { if (sscanf(s, ":%2d%n", &f[5], &k) != 1 || k != 3) return 0; s += 3; if (*s == '.') { s++; if (!isdigit((unsigned char)*s)) return 0; while (isdigit((unsigned char)*s)) s++; } }
    if (*s == 'Z') s++;
    if (*s) return 0;
    char b[40]; for (int i = 0; i < 6; i++) if (f[i] < 0 || f[i] > 9999 || (i && f[i] > 99)) return 0;
    snprintf(b, sizeof b, "%04d%02d%02d%02d%02d%02dZ", f[0], f[1], f[2], f[3], f[4], f[5]);
    uint8_t d[17] = { 0x18, 15 }; memcpy(d + 2, b, 15); AuDer x = { d, d + 17 }; return au_dtime(&x, t);
}
/* ---- macaroon v2 ---- */
#define AU_MAC_MAX 32
typedef struct { char *loc, *id, *cav[AU_MAC_MAX]; int n; uint8_t sig[32]; } AuMac;
static char *au_dup(const char *s, size_t n) { char *r = malloc(n + 1); if (!r) die("sem memoria"); memcpy(r, s, n); r[n] = 0; return r; }
static void au_mac_free(AuMac *m) { free(m->loc); free(m->id); for (int i = 0; i < m->n; i++) free(m->cav[i]); memset(m, 0, sizeof *m); }
static void au_mac_step(uint8_t sig[32], const char *s) { uint8_t t[32]; au_hmac(AU_SHA256, sig, 32, s, strlen(s), t); memcpy(sig, t, 32); }
static void au_mac_root(const uint8_t *key, size_t kn, const char *id, uint8_t sig[32]) { uint8_t g[32] = "macaroons-key-generator"; au_hmac(AU_SHA256, g, 32, key, kn, sig); au_mac_step(sig, id); }
static void au_mac_new(AuMac *m, const uint8_t *key, size_t kn, const char *id, const char *loc) { memset(m, 0, sizeof *m); m->id = au_dup(id, strlen(id)); m->loc = au_dup(loc, strlen(loc)); au_mac_root(key, kn, id, m->sig); }
static int au_mac_caveat(AuMac *m, const char *c) { if (m->n == AU_MAC_MAX || !*c || strlen(c) > 1000) return 0; m->cav[m->n++] = au_dup(c, strlen(c)); au_mac_step(m->sig, c); return 1; }
static void au_mac_field(AuB *o, int type, const void *p, size_t n) { au_put(o, (unsigned)type); for (size_t v = n;; v >>= 7) { au_put(o, (unsigned)(v & 127) | (v > 127 ? 128u : 0)); if (v < 128) break; } au_add(o, p, n); }
static void au_mac_put(const AuMac *m, AuB *o) {      /* base64url do formato binario v2 */
    AuB b = {0}; au_put(&b, 2); if (*m->loc) au_mac_field(&b, 1, m->loc, strlen(m->loc));
    au_mac_field(&b, 2, m->id, strlen(m->id)); au_put(&b, 0);
    for (int i = 0; i < m->n; i++) { au_mac_field(&b, 2, m->cav[i], strlen(m->cav[i])); au_put(&b, 0); }
    au_put(&b, 0); au_mac_field(&b, 6, m->sig, 32); au_b64u(o, b.p, b.n); au_free(&b);
}
static int au_mac_get(AuMac *m, const char *s, char *err) {
    AuB b = {0}; memset(m, 0, sizeof *m); int ok = 0, sect = 0; if (strlen(s) > 65536 || !au_b64u_dec(&b, s, strlen(s)) || b.n < 2 || b.p[0] != 2) { au_free(&b); return au_fail(err, "not a macaroon v2"); }
    const uint8_t *p = b.p + 1, *e = b.p + b.n; int last = 0;
    while (p < e) {
        const int t = *p++; if (!t) { if (!last) { sect = 2; continue; } last = 0; sect = 1; if (!m->id) break; continue; }
        size_t n = 0; int sh = 0; while (p < e && sh < 28) { const int c = *p++; n |= (size_t)(c & 127) << sh; sh += 7; if (!(c & 128)) break; }
        if (n > (size_t)(e - p) || t <= last) break;
        if (sect == 2) { if (t == 6 && n == 32 && p + n == e) { memcpy(m->sig, p, 32); ok = 1; } break; }
        if ((t != 1 && t != 2) || memchr(p, 0, n) || (t == 1 && sect)) break;      /* tipo 4: restricao de terceiro, sem suporte */
        char *v = au_dup((const char *)p, n); p += n; last = t;
        if (t == 1) m->loc = v; else if (!sect) m->id = v; else if (m->n < AU_MAC_MAX) m->cav[m->n++] = v; else { free(v); break; }
    }
    if (ok && !m->loc) m->loc = au_dup("", 0);
    au_free(&b); if (!ok) { au_mac_free(m); return au_fail(err, "malformed macaroon (or third-party caveats)"); }
    return 1;
}
/* restricoes: "time < data", "campo = valor", "campo in a,b,c", "campo prefix texto". ctx: pares nome, valor, NULL. Desconhecida = nega */
static int au_mac_ok(const char *c, const char *const *ctx, int64_t now) {
    char k[64], op[8]; int n = 0; if (sscanf(c, "%63s %7s %n", k, op, &n) != 2 || !n || !c[n]) return 0;
    const char *v = c + n, *have = NULL; if (!strcmp(k, "time")) { int64_t t; return !strcmp(op, "<") && au_iso(v, &t) && now < t; }
    for (; ctx && ctx[0]; ctx += 2) if (!strcmp(ctx[0], k)) have = ctx[1];
    if (!have || !*have) return 0;
    if (!strcmp(op, "=")) return !strcmp(have, v);
    if (!strcmp(op, "prefix")) return !strncmp(have, v, strlen(v)) && !strstr(have, "..") && (v[strlen(v) - 1] == '/' || !have[strlen(v)] || have[strlen(v)] == '/');
    if (!strcmp(op, "in")) for (const char *p = v; *p;) { const size_t l = strcspn(p, ","); if (l == strlen(have) && !memcmp(p, have, l)) return 1; p += l; if (*p) p++; }
    return 0;
}
static int au_mac_verify(const AuMac *m, const uint8_t *key, size_t kn, const char *const *ctx, int64_t now, char *err) {
    uint8_t s[32]; au_mac_root(key, kn, m->id, s); for (int i = 0; i < m->n; i++) au_mac_step(s, m->cav[i]);
    if (!au_eq(s, m->sig, 32)) return au_fail(err, "macaroon signature does not verify");
    for (int i = 0; i < m->n; i++) if (!au_mac_ok(m->cav[i], ctx, now)) return au_fail(err, "caveat not met: %.120s", m->cav[i]);
    return 1;
}
/* ---- DID ---- */
static void au_did_key_put(AuB *o, const AuPt *q) { uint8_t b[35] = { 0x80, 0x24 }; au_ptput(au_curve(AU_P256), b + 2, q, 1); au_str(o, "did:key:z"); au_b58(o, b, 35, 0); }
static int au_did_key(AuKey *k, const char *did, char *err) {      /* did:key (P-256, P-384) e did:jwk */
    AuB b = {0}; int ok = 0; memset(k, 0, sizeof *k); const size_t n = strcspn(did, "#");
    if (!strncmp(did, "did:key:z", 9) && au_b58(&b, (const uint8_t *)did + 9, n - 9, 1) && b.n > 2 && (b.p[0] == 0x80 || b.p[0] == 0x81) && b.p[1] == 0x24) {
        k->kty = AU_KEC; k->crv = b.p[0] == 0x80 ? AU_P256 : AU_P384; ok = b.p[2] != 4 && au_ptget(au_curve(k->crv), &k->q, b.p + 2, b.n - 2);
    } else if (!strncmp(did, "did:jwk:", 8) && au_b64u_dec(&b, did + 8, n - 8) && b.n) {
        AuJ *j = au_jparse((char *)b.p, b.n, err); if (j) { ok = !au_jget(j, "d") && !au_jget(j, "k") && au_jwk(k, j, err) && k->kty != AU_KOCT; au_jfree(j); }
    }
    au_free(&b); return ok || au_fail(err, "DID not supported or malformed (did:key and did:jwk with P-256 or P-384)");
}
static int au_did_web(AuB *o, const char *did) {      /* endereco do documento; quem busca exige HTTPS e recusa IP interno */
    if (strncmp(did, "did:web:", 8) || !did[8]) return 0;
    const char *p = did + 8; const size_t h = strcspn(p, ":#"); au_str(o, "https://");
    for (size_t i = 0; i < h; i++) { if (p[i] == '%') { if (strncasecmp(p + i, "%3A", 3)) return 0; au_put(o, ':'); i += 2; } else if (isalnum((unsigned char)p[i]) || strchr(".-", p[i])) au_put(o, (uint8_t)p[i]); else return 0; }
    p += h; if (*p != ':') { au_str(o, "/.well-known/did.json"); return h > 0; }
    for (; *p && *p != '#'; p++) { if (*p == ':') { if (!p[1] || p[1] == ':' || p[1] == '.') return 0; au_put(o, '/'); } else if (isalnum((unsigned char)*p) || strchr(".-_", *p)) au_put(o, (uint8_t)*p); else return 0; }
    au_str(o, "/did.json"); return h > 0;
}
/* VC 2.0 em JWT. trusted: emissores aceitos (lista terminada em NULL); a chave sai do proprio DID do emissor */
static int au_vc(AuTok *t, const char *s, const char *const *trusted, int64_t now, char *err) {
    AuKey k; int64_t a, b; if (!au_tok_open(t, s, strlen(s), err)) return 0;
    if (!t->pb.p || !(t->pay = au_jparse((char *)t->pb.p, t->pb.n, err))) goto no;
    const AuJ *is = au_jget(t->pay, "issuer"); const char *iss = is && is->t == AJ_OBJ ? au_jgets(is, "id") : is && is->t == AJ_STR ? is->s : NULL, *kid = au_jgets(t->hdr, "kid"), *jiss = au_jgets(t->pay, "iss"); int ok = 0;
    for (; iss && *trusted; trusted++) ok |= !strcmp(*trusted, iss);
    if (!ok) { au_fail(err, "credential issuer is not trusted"); goto no; }
    if ((jiss && strcmp(jiss, iss)) || (kid && (strncmp(kid, iss, strlen(iss)) || (kid[strlen(iss)] && kid[strlen(iss)] != '#')))) { au_fail(err, "kid or iss does not belong to the issuer"); goto no; }
    if (!au_did_key(&k, iss, err)) goto no;
    ok = au_tok_sig(t, &k, 1, AU_ALLOW_ASYM, err); au_key_free(&k); if (!ok) goto no;
    const AuJwtPol w = { 0, NULL, NULL, NULL, 60, 0, 1 }; const char *f = au_jgets(t->pay, "validFrom"), *u = au_jgets(t->pay, "validUntil");
    if (!au_typ_ok(au_jgets(t->hdr, "typ"), "vc+jwt") || !au_jhas(au_jget(t->pay, "@context"), "https://www.w3.org/ns/credentials/v2") || !au_jhas(au_jget(t->pay, "type"), "VerifiableCredential") || !au_jget(t->pay, "credentialSubject")) { au_fail(err, "not a VC 2.0 (vc+jwt)"); goto no; }
    if ((au_jget(t->pay, "validFrom") && (!f || !au_iso(f, &a) || now + 60 < a)) || (au_jget(t->pay, "validUntil") && (!u || !au_iso(u, &b) || now >= b))) { au_fail(err, "credential outside its validity"); goto no; }
    if (!au_claims(t->pay, &w, now, err)) goto no;
    if (au_jget(t->pay, "credentialStatus")) au_fail(err, "status not checked: fetch the status list before trusting this credential");      /* aceita, mas avisa */
    return 1;
no: au_tok_free(t); return 0;
}
/* ---- SD-JWT ---- */
typedef struct { AuJ *j; char dig[44]; int used; AuB raw; } AuDisc;
typedef struct { AuDisc d[64]; int n, bad; } AuSd;
static void au_sd_emit(AuSd *x, const AuJ *v, AuB *o, int depth) {
    if (depth > 32) { x->bad = 1; return; }
    if (v->t == AJ_OBJ) {
        const AuJ *sd = au_jget(v, "_sd"); int k = 0; au_put(o, '{');
        if (au_jget(v, "...")) x->bad = 1;
        for (const AuJ *c = v->kid; c; c = c->next) { if (!strcmp(c->key, "_sd") || (!depth && !strcmp(c->key, "_sd_alg"))) continue; if (k++) au_put(o, ','); au_jesc(o, c->key); au_put(o, ':'); au_sd_emit(x, c, o, depth + 1); }
        if (sd && sd->t != AJ_ARR) x->bad = 1;
        const char *names[64]; int nn = 0;
        for (const AuJ *g = sd ? sd->kid : NULL; g; g = g->next) for (int i = 0; i < x->n; i++) {
            if (g->t != AJ_STR || strcmp(g->s, x->d[i].dig)) continue;
            const AuJ *nm = x->d[i].j->kid ? x->d[i].j->kid->next : NULL, *val = nm ? nm->next : NULL;
            if (x->d[i].used++ || !val || val->next || nm->t != AJ_STR || !strcmp(nm->s, "_sd") || !strcmp(nm->s, "...") || au_jget(v, nm->s)) { x->bad = 1; continue; }
            for (int q = 0; q < nn; q++) if (!strcmp(names[q], nm->s)) x->bad = 1;
            names[nn++] = nm->s; if (k++) au_put(o, ',');
            au_jesc(o, nm->s); au_put(o, ':'); au_sd_emit(x, val, o, depth + 1);
        }
        au_put(o, '}');
    } else if (v->t == AJ_ARR) {
        int k = 0; au_put(o, '[');
        for (const AuJ *c = v->kid; c; c = c->next) {
            const char *g = c->t == AJ_OBJ && c->kid && !c->kid->next ? au_jgets(c, "...") : NULL; const AuJ *e = c;
            if (g) { e = NULL; for (int i = 0; i < x->n; i++) if (!strcmp(g, x->d[i].dig)) { const AuJ *q = x->d[i].j->kid ? x->d[i].j->kid->next : NULL; if (x->d[i].used++ || !q || q->next) x->bad = 1; else e = q; } }
            if (e) { if (k++) au_put(o, ','); au_sd_emit(x, e, o, depth + 1); }
        }
        au_put(o, ']');
    } else au_add(o, v->raw, v->rawn);
}
/* confere a apresentacao inteira. aud e nonce dados = exige a prova do portador (KB-JWT). Em out sai o JSON so com o que foi revelado */
static int au_sdjwt(const char *s, const AuKey *k, int nk, const char *iss, const char *aud, const char *nonce, int window, int64_t now, AuB *out, char *err) {
    AuTok t, kb; AuSd *x; const char *e = strchr(s, '~'), *lastt = strrchr(s, '~'); int ok = 0; const AuJwtPol w = { AU_ALLOW_ASYM, iss, NULL, NULL, 60, 0, 0 };
    if (!e) return au_fail(err, "not an SD-JWT");
    if (!au_jwt_verify(&t, s, (size_t)(e - s), k, nk, &w, now, err)) return 0;
    if (!(x = calloc(1, sizeof *x))) die("sem memoria");
    const char *al = au_jgets(t.pay, "_sd_alg"); if (au_jget(t.pay, "_sd_alg") && (!al || strcmp(al, "sha-256"))) { au_fail(err, "_sd_alg not supported"); goto end; }
    for (const char *p = e + 1; p < lastt + 1 && *p;) {
        const char *q = strchr(p, '~'); if (!q) break;
        if (x->n == 64) { au_fail(err, "too many disclosures"); goto end; }
        AuDisc *d = &x->d[x->n++]; uint8_t h[32]; AuB g = {0}; au_sha256(p, (size_t)(q - p), h); au_b64u(&g, h, 32); memcpy(d->dig, g.p, 44); au_free(&g);
        if (!au_b64u_dec(&d->raw, p, (size_t)(q - p)) || !d->raw.n || !(d->j = au_jparse((char *)d->raw.p, d->raw.n, err)) || d->j->t != AJ_ARR) { au_fail(err, "bad disclosure"); goto end; }
        p = q + 1;
    }
    au_sd_emit(x, t.pay, out, 0);
    for (int i = 0; i < x->n; i++) if (x->d[i].used != 1) x->bad = 1;
    if (x->bad) { au_fail(err, "a disclosure is unused, repeated or conflicts with a claim"); goto end; }
    if (aud || nonce) {
        AuKey hk; const AuJ *jw = au_jget(au_jget(t.pay, "cnf"), "jwk"); uint8_t h[32]; AuB g = {0}; const AuJwtPol kw = { AU_ALLOW_ASYM, NULL, aud, "kb+jwt", 5, window, 1 };
        if (!aud || !nonce || !lastt[1]) { au_fail(err, "holder proof (KB-JWT) missing"); goto end; }
        if (!jw || !au_jwk(&hk, jw, err)) { au_fail(err, "credential is not bound to a holder key"); goto end; }
        hk.kid[0] = 0; const int kv = au_jwt_verify(&kb, lastt + 1, strlen(lastt + 1), &hk, 1, &kw, now, err); au_key_free(&hk); if (!kv) goto end;
        au_sha256(s, (size_t)(lastt + 1 - s), h); au_b64u(&g, h, 32); const char *sh = au_jgets(kb.pay, "sd_hash"), *n = au_jgets(kb.pay, "nonce");
        ok = sh && au_eqs(sh, (char *)g.p) && n && au_eqs(n, nonce); au_free(&g); au_tok_free(&kb); if (!ok) au_fail(err, "holder proof is for another presentation or nonce");
    } else ok = !lastt[1] || au_fail(err, "holder proof present and nobody asked for it: pass aud and nonce");
end:
    if (!ok) { au_free(out); }
    for (int i = 0; i < x->n; i++) { au_jfree(x->d[i].j); au_free(&x->d[i].raw); }
    free(x); au_tok_free(&t); return ok;
}
