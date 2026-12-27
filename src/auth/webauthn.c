/* ---------- auth/webauthn.c: passkeys, lado do servidor (WebAuthn nivel 3, secoes 7.1 e 7.2) ----------
 * Atestado: "none" e "packed" com a propria chave sao conferidos; os outros formatos sao lidos e devolvidos como nao confiaveis
 * (attested = 0), o que serve a quem pede attestation "none", o caso recomendado. */
typedef struct { const uint8_t *p, *e; int depth; } AuCb;
static int au_cbh(AuCb *c, int *mt, uint64_t *v) {      /* cabecalho; so a forma mais curta, sem tamanho indefinido */
    if (c->p >= c->e) return 0;
    const int b = *c->p++, a = b & 31; *mt = b >> 5; if (a < 24) { *v = (uint64_t)a; return 1; }
    if (a > 27) return 0;
    const int k = 1 << (a - 24); if (c->e - c->p < k) return 0;
    *v = au_rbe(c->p, k); c->p += k; return *mt == 7 || *v >= (k == 1 ? 24u : (uint64_t)1 << (4 * k));
}
static int au_cbskip(AuCb *c) {
    int mt; uint64_t v; if (c->depth > 8 || !au_cbh(c, &mt, &v)) return 0;
    if (mt == 2 || mt == 3) { if (v > (uint64_t)(c->e - c->p)) return 0; c->p += v; return 1; }
    if (mt == 4 || mt == 5) { if (v > (uint64_t)(c->e - c->p)) return 0; c->depth++; for (uint64_t i = 0; i < v * (uint64_t)(mt - 3); i++) if (!au_cbskip(c)) return 0; c->depth--; }
    if (mt == 6) { c->depth++; const int ok = au_cbskip(c); c->depth--; return ok; }
    return 1;
}
static int au_cbstr(AuCb *c, int want, AuDer *o) { int mt; uint64_t v; if (!au_cbh(c, &mt, &v) || mt != want || v > (uint64_t)(c->e - c->p)) return 0; o->p = c->p; o->e = c->p += v; return 1; }
static int au_cbis(AuDer v, const char *s) { return (size_t)(v.e - v.p) == strlen(s) && !memcmp(v.p, s, strlen(s)); }
/* chave COSE -> AuKey; ES256 (-7), ES384 (-35) e RS256 (-257). Avanca c ate o fim da chave */
static int au_cose(AuCb *c, AuKey *k, char *err) {
    int mt; uint64_t n, v; int64_t kty = 0, alg = 0, crv = 0; AuDer x = {0}, y = {0}, m = {0}, e = {0}; uint64_t seen = 0; memset(k, 0, sizeof *k);
    if (!au_cbh(c, &mt, &n) || mt != 5 || n > 16) return au_fail(err, "bad COSE key");
    for (uint64_t i = 0; i < n; i++) {
        if (!au_cbh(c, &mt, &v) || mt > 1 || v > 30) return au_fail(err, "bad COSE key label");
        const int64_t l = mt ? -1 - (int64_t)v : (int64_t)v; const uint64_t bit = (uint64_t)1 << (l + 31); if (seen & bit) return au_fail(err, "COSE label twice"); seen |= bit;
        const AuCb s = *c; int64_t iv = 0; if (!au_cbskip(c)) return au_fail(err, "bad COSE key");
        AuCb r = s; int rt; uint64_t rv; if (au_cbh(&r, &rt, &rv) && rt <= 1 && rv < 1u << 20) iv = rt ? -1 - (int64_t)rv : (int64_t)rv;
        AuDer b = {0}; r = s; au_cbstr(&r, 2, &b);
        if (l == 1) kty = iv; else if (l == 3) alg = iv; else if (l == -1) { crv = iv; m = b; } else if (l == -2) { x = b; e = b; } else if (l == -3) y = b;
    }
    if (kty == 2 && ((alg == -7 && crv == 1) || (alg == -35 && crv == 2))) {
        k->kty = AU_KEC; k->crv = alg == -7 ? AU_P256 : AU_P384; k->alg = alg == -7 ? AU_ES256 : AU_ES384; const AuCurve *cv = au_curve(k->crv); uint8_t b[97] = { 4 };
        if (x.e - x.p != cv->nb || y.e - y.p != cv->nb) return au_fail(err, "bad COSE coordinates");
        memcpy(b + 1, x.p, (size_t)cv->nb); memcpy(b + 1 + cv->nb, y.p, (size_t)cv->nb); return au_ptget(cv, &k->q, b, 1 + 2 * (size_t)cv->nb) || au_fail(err, "COSE point is not on the curve");
    }
    if (kty == 3 && alg == -257 && m.p && e.p) { k->kty = AU_KRSA; k->alg = AU_RS256; au_add(&k->n, m.p, (size_t)(m.e - m.p)); au_add(&k->e, e.p, (size_t)(e.e - e.p)); return 1; }
    return au_fail(err, "credential algorithm not allowed (kty %d, alg %d)", (int)kty, (int)alg);
}
typedef struct { const char *rp_id; const char *const *origins; int need_uv, allow_cross; } AuRp;
typedef struct { AuKey key; AuB id; uint32_t count; int uv, be, bs, attested; char fmt[24]; } AuCred;      /* be: pode ser copiada; bs: copiada agora */
static void au_cred_free(AuCred *c) { au_key_free(&c->key); au_free(&c->id); }
static int au_wa_client(const AuRp *rp, const uint8_t *cd, size_t n, const char *type, const uint8_t *chal, size_t cn, char *err) {
    AuJ *j = au_jparse((const char *)cd, n, err); int ok = 0; AuB c = {0}; if (!j) return 0;
    const char *t = au_jgets(j, "type"), *ch = au_jgets(j, "challenge"), *o = au_jgets(j, "origin"); int oo = 0;
    for (const char *const *p = rp->origins; o && *p; p++) oo |= !strcmp(*p, o);
    if (cn < 16) au_fail(err, "challenge shorter than 16 bytes");
    else if (!t || strcmp(t, type)) au_fail(err, "clientData type is not %s", type);
    else if (!ch || !au_b64u_dec(&c, ch, strlen(ch)) || c.n != cn || !au_eq(c.p, chal, cn)) au_fail(err, "challenge does not match");
    else if (!oo) au_fail(err, "origin is not allowed");
    else if ((au_jbool(j, "crossOrigin") || au_jget(j, "topOrigin")) && !rp->allow_cross) au_fail(err, "ceremony ran inside a cross-origin frame");
    else ok = 1;
    au_free(&c); au_jfree(j); return ok;
}
static int au_wa_flags(const AuRp *rp, const uint8_t *a, size_t n, AuCred *c, char *err) {
    uint8_t h[32]; if (n < 37) return au_fail(err, "authenticator data too short");
    au_sha256(rp->rp_id, strlen(rp->rp_id), h); const int f = a[32];
    if (!au_eq(h, a, 32)) return au_fail(err, "credential is for another site (rpIdHash)");
    if (!(f & 1)) return au_fail(err, "user presence flag missing");
    if (rp->need_uv && !(f & 4)) return au_fail(err, "user verification required and not done");
    if ((f & 16) && !(f & 8)) return au_fail(err, "backup flags are inconsistent");
    c->uv = f >> 2 & 1; c->be = f >> 3 & 1; c->bs = f >> 4 & 1; c->count = (uint32_t)au_rbe(a + 33, 4); return 1;
}
static int au_wa_sig(const AuKey *k, const uint8_t *a, size_t an, const uint8_t *cd, size_t cn, const uint8_t *s, size_t sn) {
    AuB m = {0}; uint8_t h[32]; au_sha256(cd, cn, h); au_add(&m, a, an); au_add(&m, h, 32);
    const int ok = au_key_sig(k, au_alghash(k->alg), k->kty == AU_KRSA, m.p, m.n, s, sn); au_free(&m); return ok;
}
/* registro. Depois: recusar se o id ja existe em qualquer conta, e gravar chave, id, count e be */
static int au_wa_register(const AuRp *rp, const uint8_t *chal, size_t cn, const uint8_t *cd, size_t cdn, const uint8_t *att, size_t an, AuCred *c, char *err) {
    memset(c, 0, sizeof *c); if (!au_wa_client(rp, cd, cdn, "webauthn.create", chal, cn, err)) return 0;
    AuCb b = { att, att + an, 0 }; int mt; uint64_t n; AuDer key, fmt = {0}, ad = {0}; AuCb st = {0};
    if (!au_cbh(&b, &mt, &n) || mt != 5 || n != 3) return au_fail(err, "bad attestationObject");
    for (int i = 0; i < 3; i++) {
        if (!au_cbstr(&b, 3, &key)) return au_fail(err, "bad attestationObject");
        if (au_cbis(key, "fmt") && !fmt.p) { if (!au_cbstr(&b, 3, &fmt)) return au_fail(err, "bad fmt"); }
        else if (au_cbis(key, "authData") && !ad.p) { if (!au_cbstr(&b, 2, &ad)) return au_fail(err, "bad authData"); }
        else if (au_cbis(key, "attStmt") && !st.p) { st = b; if (!au_cbskip(&b)) return au_fail(err, "bad attStmt"); }
        else return au_fail(err, "bad attestationObject");
    }
    if (b.p != b.e) return au_fail(err, "bytes after the attestationObject");
    const size_t dn = (size_t)(ad.e - ad.p); if (!au_wa_flags(rp, ad.p, dn, c, err)) return 0;
    if (!(ad.p[32] & 0x40) || dn < 55) return au_fail(err, "no credential in the authenticator data");
    const size_t il = (size_t)au_rbe(ad.p + 53, 2); if (!il || il > 1023 || dn < 55 + il) return au_fail(err, "bad credential id");
    AuCb k = { ad.p + 55 + il, ad.e, 0 }; if (!au_cose(&k, &c->key, err)) { au_cred_free(c); return 0; }
    if (ad.p[32] & 0x80 && !au_cbskip(&k)) { au_cred_free(c); return au_fail(err, "bad extensions"); }
    if (k.p != ad.e) { au_cred_free(c); return au_fail(err, "bytes after the authenticator data"); }
    au_add(&c->id, ad.p + 55, il); snprintf(c->fmt, sizeof c->fmt, "%.*s", (int)(fmt.e - fmt.p < 23 ? fmt.e - fmt.p : 23), (const char *)fmt.p);
    if (au_cbis(fmt, "none")) { if (!au_cbh(&st, &mt, &n) || mt != 5 || n) { au_cred_free(c); return au_fail(err, "attestation none with a statement"); } }
    else if (au_cbis(fmt, "packed")) {
        AuDer sig = {0}; int x5c = 0, alg = 0; if (!au_cbh(&st, &mt, &n) || mt != 5 || n > 3) { au_cred_free(c); return au_fail(err, "bad packed statement"); }
        for (uint64_t i = 0; i < n; i++) {
            if (!au_cbstr(&st, 3, &key)) break;
            if (au_cbis(key, "sig")) { if (!au_cbstr(&st, 2, &sig)) break; continue; }
            AuCb r = st; uint64_t v; if (au_cbis(key, "alg") && au_cbh(&r, &mt, &v) && mt == 1 && v < 1000) alg = -1 - (int)v;
            x5c |= au_cbis(key, "x5c"); if (!au_cbskip(&st)) break;
        }
        const int want = c->key.alg == AU_ES256 ? -7 : c->key.alg == AU_ES384 ? -35 : -257;
        if (!x5c) { if (!sig.p || alg != want || !au_wa_sig(&c->key, ad.p, dn, cd, cdn, sig.p, (size_t)(sig.e - sig.p))) { au_cred_free(c); return au_fail(err, "self attestation does not verify"); } c->attested = 1; }
    }
    return 1;
}
/* entrada. c e a credencial guardada, achada pelo id e pertencente ao usuario; atualiza count, uv e bs so quando tudo confere */
static int au_wa_login(const AuRp *rp, AuCred *c, const uint8_t *chal, size_t cn, const uint8_t *cd, size_t cdn, const uint8_t *ad, size_t an, const uint8_t *sig, size_t sn, char *err) {
    AuCred t; memset(&t, 0, sizeof t); if (!au_wa_client(rp, cd, cdn, "webauthn.get", chal, cn, err) || !au_wa_flags(rp, ad, an, &t, err)) return 0;
    if (t.be != c->be) return au_fail(err, "backup eligibility changed");
    if (ad[32] & 0x40 || (!(ad[32] & 0x80) && an != 37)) return au_fail(err, "unexpected bytes in the authenticator data");
    if (!au_wa_sig(&c->key, ad, an, cd, cdn, sig, sn)) return au_fail(err, "signature does not verify");
    if ((t.count || c->count) && t.count <= c->count) return au_fail(err, "signature counter went back: the credential may have been cloned");
    c->count = t.count; c->uv = t.uv; c->bs = t.bs; return 1;
}
