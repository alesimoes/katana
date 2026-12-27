/* ---------- auth/x509.c: DER, certificado X.509 (RFC 5280), cadeia e identidade para TLS mutuo ----------
 * Leitor DER estrito (tamanho definido e minimo). Extensao critica que o leitor nao trata = certificado recusado (name constraints e
 * policy constraints entram ai). Nao faz o aperto de mao TLS nem consulta CRL/OCSP: revogacao e por validade curta ou lista de fora. */
typedef struct { const uint8_t *p, *e; } AuDer;
static int au_der(AuDer *d, int tag, AuDer *v, AuDer *whole) {      /* proximo elemento; tag < 0 aceita qualquer um. Devolve a tag */
    const uint8_t *s = d->p; if (d->e - s < 2) return 0;
    const int t = s[0]; size_t l = s[1]; s += 2;
    if ((t & 31) == 31 || (tag >= 0 && t != tag)) return 0;
    if (l & 0x80) { const int k = (int)(l & 0x7f); if (!k || k > 4 || d->e - s < k || !s[0]) return 0; l = (size_t)au_rbe(s, k); if (l < 128) return 0; s += k; }
    if ((size_t)(d->e - s) < l) return 0;
    v->p = s; v->e = s + l; if (whole) { whole->p = d->p; whole->e = v->e; } d->p = v->e; return t ? t : -1;
}
static int au_oid(AuDer v, const char *hex) { uint8_t b[16]; const size_t n = au_unhex(hex, b, 16); return (size_t)(v.e - v.p) == n && !memcmp(v.p, b, n); }
static int au_dtime(AuDer *d, int64_t *t) {
    AuDer v; const int g = au_der(d, -1, &v, NULL); int y = 0, f[5]; const int yl = g == 0x18 ? 4 : 2;
    if ((g != 0x17 && g != 0x18) || v.e - v.p != yl + 11 || v.e[-1] != 'Z') return 0;
    for (const uint8_t *p = v.p; p < v.e - 1; p++) if (!isdigit(*p)) return 0;
    for (int i = 0; i < yl; i++) y = y * 10 + v.p[i] - '0';
    if (yl == 2) y += y < 50 ? 2000 : 1900;
    for (int i = 0; i < 5; i++) f[i] = (v.p[yl + 2 * i] - '0') * 10 + v.p[yl + 2 * i + 1] - '0';
    if (f[0] < 1 || f[0] > 12 || f[1] < 1 || f[1] > 31 || f[2] > 23 || f[3] > 59 || f[4] > 60) return 0;
    const int64_t a = y - (f[0] <= 2), era = a / 400, yoe = a - era * 400, doy = (153 * (f[0] + (f[0] > 2 ? -3 : 9)) + 2) / 5 + f[1] - 1;      /* dias desde 1970 */
    *t = (era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468) * 86400 + f[2] * 3600 + f[3] * 60 + f[4]; return 1;
}
#define AU_KU_SIGN 0x80
#define AU_KU_CERT 0x04
enum { AU_EKU_SERVER = 1, AU_EKU_CLIENT = 2, AU_EKU_ANY = 4, AU_EKU_OTHER = 8 };
typedef struct { const uint8_t *der; size_t n; AuDer tbs, serial, issuer, subject, spki, sig, san; int hash, sigrsa, ca, pathlen, ku, eku, badcrit, v3; int64_t from, to; AuKey key; } AuCert;
static int au_cert_exts(AuCert *c, AuDer x, char *err) {
    AuDer seq, e, v, oid, val; AuDer seen[40]; int ns = 0;
    if (!au_der(&x, 0x30, &seq, NULL) || x.p != x.e) return au_fail(err, "bad extensions");
    while (seq.p < seq.e) {
        int crit = 0; if (!au_der(&seq, 0x30, &e, NULL) || !au_der(&e, 6, &oid, NULL)) return au_fail(err, "bad extension");
        if (e.p < e.e && *e.p == 1) { if (!au_der(&e, 1, &v, NULL) || v.e - v.p != 1 || *v.p != 0xff) return au_fail(err, "bad critical flag"); crit = 1; }
        if (!au_der(&e, 4, &val, NULL) || e.p != e.e || ns == 40) return au_fail(err, "bad extension");
        for (int i = 0; i < ns; i++) if (seen[i].e - seen[i].p == oid.e - oid.p && !memcmp(seen[i].p, oid.p, (size_t)(oid.e - oid.p))) return au_fail(err, "extension appears twice");
        seen[ns++] = oid;
        if (au_oid(oid, "551d13")) {
            if (!au_der(&val, 0x30, &v, NULL)) return au_fail(err, "bad basicConstraints");
            AuDer w; if (v.p < v.e && *v.p == 1) { if (!au_der(&v, 1, &w, NULL) || w.e - w.p != 1 || *w.p != 0xff) return au_fail(err, "bad basicConstraints"); c->ca = 1; }
            if (v.p < v.e) { if (!au_der(&v, 2, &w, NULL) || w.e - w.p != 1 || *w.p > 127) return au_fail(err, "bad pathLen"); c->pathlen = *w.p; }
        } else if (au_oid(oid, "551d0f")) { if (!au_der(&val, 3, &v, NULL) || v.e - v.p < 2) return au_fail(err, "bad keyUsage"); c->ku = v.p[1]; }
        else if (au_oid(oid, "551d25")) {
            if (!au_der(&val, 0x30, &v, NULL)) return au_fail(err, "bad extendedKeyUsage");
            c->eku = 0; while (v.p < v.e) { AuDer o; if (!au_der(&v, 6, &o, NULL)) return au_fail(err, "bad extendedKeyUsage"); c->eku |= au_oid(o, "2b06010505070301") ? AU_EKU_SERVER : au_oid(o, "2b06010505070302") ? AU_EKU_CLIENT : au_oid(o, "551d2500") ? AU_EKU_ANY : AU_EKU_OTHER; }
        } else if (au_oid(oid, "551d11")) { if (!au_der(&val, 0x30, &c->san, NULL)) return au_fail(err, "bad subjectAltName"); }
        else if (crit) c->badcrit = 1;
    }
    return 1;
}
static void au_cert_free(AuCert *c) { au_key_free(&c->key); }
static int au_cert(AuCert *c, const uint8_t *der, size_t n, char *err) {      /* os ponteiros apontam para der */
    AuDer d = { der, der + n }, cert, tbs, v, w, a, oid, alg2, s2; memset(c, 0, sizeof *c); c->der = der; c->n = n; c->pathlen = -1; c->ku = -1; c->eku = -1;
    if (!au_der(&d, 0x30, &cert, NULL) || d.p != d.e || !au_der(&cert, 0x30, &tbs, &c->tbs) || !au_der(&cert, 0x30, &a, &alg2) || !au_der(&cert, 3, &c->sig, NULL) || cert.p != cert.e || c->sig.p == c->sig.e || *c->sig.p++) return au_fail(err, "not a DER certificate");
    if (tbs.p < tbs.e && *tbs.p == 0xa0) { if (!au_der(&tbs, 0xa0, &v, NULL) || !au_der(&v, 2, &w, NULL) || w.e - w.p != 1) return au_fail(err, "bad version"); c->v3 = *w.p == 2; }
    if (!au_der(&tbs, 2, &c->serial, NULL) || !au_der(&tbs, 0x30, &v, &s2) || s2.e - s2.p != alg2.e - alg2.p || memcmp(s2.p, alg2.p, (size_t)(s2.e - s2.p))) return au_fail(err, "signature algorithms inside and outside differ");
    if (!au_der(&a, 6, &oid, NULL)) return au_fail(err, "bad signature algorithm");
    static const char *const so[6] = { "2a8648ce3d040302", "2a8648ce3d040303", "2a8648ce3d040304", "2a864886f70d01010b", "2a864886f70d01010c", "2a864886f70d01010d" };
    for (int i = 0; i < 6; i++) if (au_oid(oid, so[i])) { c->hash = AU_SHA256 + i % 3; c->sigrsa = i >= 3; }      /* outro (SHA-1, MD5, PSS): hash = 0, nao verifica */
    if (!au_der(&tbs, 0x30, &v, &c->issuer) || !au_der(&tbs, 0x30, &v, NULL) || !au_dtime(&v, &c->from) || !au_dtime(&v, &c->to) || !au_der(&tbs, 0x30, &w, &c->subject)) return au_fail(err, "bad names or dates");
    if (!au_der(&tbs, 0x30, &v, &c->spki) || !au_der(&v, 0x30, &a, NULL) || !au_der(&a, 6, &oid, NULL) || !au_der(&v, 3, &w, NULL) || w.p == w.e || *w.p++) return au_fail(err, "bad public key");
    if (au_oid(oid, "2a8648ce3d0201")) {
        if (!au_der(&a, 6, &oid, NULL)) return au_fail(err, "EC key without a named curve");
        c->key.crv = au_oid(oid, "2a8648ce3d030107") ? AU_P256 : au_oid(oid, "2b81040022") ? AU_P384 : 0;
        if (c->key.crv) { c->key.kty = AU_KEC; if (!au_ptget(au_curve(c->key.crv), &c->key.q, w.p, (size_t)(w.e - w.p))) return au_fail(err, "EC key is not on the curve"); }
    } else if (au_oid(oid, "2a864886f70d010101")) {
        AuDer r, m, e; if (!au_der(&w, 0x30, &r, NULL) || !au_der(&r, 2, &m, NULL) || !au_der(&r, 2, &e, NULL) || m.p == m.e || e.p == e.e) return au_fail(err, "bad RSA key");
        if (!*m.p) m.p++;
        c->key.kty = AU_KRSA; au_add(&c->key.n, m.p, (size_t)(m.e - m.p)); au_add(&c->key.e, e.p, (size_t)(e.e - e.p));
    }                                                     /* outro tipo de chave: kty = 0, le mas nao verifica nada com ela */
    int ok = 1;
    while (ok && tbs.p < tbs.e) { const int t = au_der(&tbs, -1, &v, NULL); if (t == 0xa3 && c->v3) ok = au_cert_exts(c, v, err); else if (t != 0x81 && t != 0x82) ok = au_fail(err, "bad certificate field"); }
    if (!ok) au_cert_free(c);
    return ok;
}
static int au_ecdsa_der(const uint8_t *s, size_t n, int nb, uint8_t *out) {      /* SEQUENCE { r, s } -> r || s */
    AuDer d = { s, s + n }, q, v; if (!au_der(&d, 0x30, &q, NULL) || d.p != d.e) return 0;
    for (int i = 0; i < 2; i++) {
        if (!au_der(&q, 2, &v, NULL) || v.p == v.e || (*v.p & 0x80) || (v.e - v.p > 1 && !v.p[0] && !(v.p[1] & 0x80))) return 0;
        if (!*v.p) v.p++;
        if (v.e - v.p > nb) return 0;
        memset(out + i * nb, 0, (size_t)nb); memcpy(out + (i + 1) * nb - (v.e - v.p), v.p, (size_t)(v.e - v.p));
    }
    return q.p == q.e;
}
static int au_key_sig(const AuKey *k, int hash, int rsa, const uint8_t *m, size_t mn, const uint8_t *s, size_t sn) {      /* assinatura no formato do X.509 */
    uint8_t h[64], rs[96]; if (!hash) return 0;
    const int hl = au_hash(hash, m, mn, h);
    if (rsa) return k->kty == AU_KRSA && au_rsa_pkcs1(hash, k->n.p, k->n.n, k->e.p, k->e.n, h, s, sn);
    return k->kty == AU_KEC && au_ecdsa_der(s, sn, au_curve(k->crv)->nb, rs) && au_ecdsa_verify(au_curve(k->crv), &k->q, h, (size_t)hl, rs, rs + au_curve(k->crv)->nb);
}
static int au_deq(AuDer a, AuDer b) { return a.e - a.p == b.e - b.p && !memcmp(a.p, b.p, (size_t)(a.e - a.p)); }
static int au_cert_signed(const AuCert *c, const AuCert *by) { return au_deq(c->issuer, by->subject) && au_key_sig(&by->key, c->hash, c->sigrsa, c->tbs.p, (size_t)(c->tbs.e - c->tbs.p), c->sig.p, (size_t)(c->sig.e - c->sig.p)); }
static int au_cert_common(const AuCert *c, int64_t now, int eku, char *err) {
    if (now < c->from) return au_fail(err, "certificate not valid yet");
    if (now > c->to) return au_fail(err, "certificate expired");
    if (c->badcrit) return au_fail(err, "certificate has a critical extension this verifier does not handle");
    if (c->eku >= 0 && !(c->eku & (eku | AU_EKU_ANY))) return au_fail(err, "certificate is not for this use (extendedKeyUsage)");
    return 1;
}
static int au_chain_up(const AuCert *c, const AuCert *mid, int nm, const AuCert *roots, int nr, int eku, int below, int64_t now, int *budget, char *err) {
    if (--*budget < 0) return au_fail(err, "certificate chain search too long");
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < (pass ? nm : nr); i++) {
        const AuCert *p = pass ? &mid[i] : &roots[i]; if (p == c || !au_deq(c->issuer, p->subject)) continue;
        if (!p->ca || (p->ku >= 0 && !(p->ku & AU_KU_CERT))) { au_fail(err, "issuer is not a certificate authority"); continue; }
        if (p->pathlen >= 0 && below > p->pathlen) { au_fail(err, "chain longer than the authority allows (pathLen)"); continue; }
        if (!au_cert_common(p, now, eku, err)) continue;
        if (!au_cert_signed(c, p)) { au_fail(err, "certificate signature does not verify"); continue; }
        if (!pass) return 1;
        if (below < 6 && au_chain_up(p, mid, nm, roots, nr, eku, below + 1, now, budget, err)) return 1;
    }
    return 0;
}
static int au_chain(const AuCert *leaf, const AuCert *mid, int nm, const AuCert *roots, int nr, int eku, int64_t now, char *err) {
    int budget = 64; au_fail(err, "no path to a trusted root");
    if (!au_cert_common(leaf, now, eku, err)) return 0;
    if (eku == AU_EKU_CLIENT && leaf->eku < 0) return au_fail(err, "client certificate without extendedKeyUsage clientAuth");
    if (leaf->ku >= 0 && !(leaf->ku & AU_KU_SIGN)) return au_fail(err, "leaf key cannot sign (keyUsage)");
    if (!au_chain_up(leaf, mid, nm, roots, nr, eku, 0, now, &budget, err)) return 0;
    err[0] = 0; return 1;
}
/* percorre o subjectAltName: 1 email, 2 dns, 6 uri, 7 ip. Nome com byte zero ou fora do ASCII visivel e pulado */
static int au_san(const AuCert *c, int *pos, char *out, size_t cap) {
    AuDer s = c->san, v; int i = 0;
    while (s.p && s.p < s.e) {
        const int t = au_der(&s, -1, &v, NULL); if (!t) return 0;
        if (i++ < *pos) continue;
        *pos = i; const size_t n = (size_t)(v.e - v.p); int ok = n < cap && (t == 0x81 || t == 0x82 || t == 0x86 || t == 0x87);
        if (t == 0x87) { if (n == 4) snprintf(out, cap, "%d.%d.%d.%d", v.p[0], v.p[1], v.p[2], v.p[3]); else if (n == 16 && cap > 40) for (int k = 0; k < 8; k++) snprintf(out + 5 * k, cap - 5 * (size_t)k, "%02x%02x%s", v.p[2 * k], v.p[2 * k + 1], k < 7 ? ":" : ""); else ok = 0; }
        else if (ok) { for (size_t k = 0; k < n; k++) if (v.p[k] <= 32 || v.p[k] > 126) ok = 0; memcpy(out, v.p, n); out[n] = 0; }
        if (ok) return t & 31;
    }
    return 0;
}
static int au_host_ok(const AuCert *c, const char *host) {      /* RFC 9525: so o SAN; curinga vale um rotulo inteiro, o da esquerda */
    char n[260]; int pos = 0, t; size_t hl = strlen(host); if (hl && host[hl - 1] == '.') hl--;
    const char *dot = memchr(host, '.', hl); int ip = strspn(host, "0123456789.") == strlen(host) || strchr(host, ':') != NULL;
    while ((t = au_san(c, &pos, n, sizeof n))) {
        if (ip) { if (t == 7 && !strcasecmp(n, host)) return 1; continue; }
        if (t != 2) continue;
        if (strlen(n) == hl && !strncasecmp(n, host, hl)) return 1;
        if (n[0] == '*' && n[1] == '.' && strchr(n + 2, '.') && dot && dot != host && strlen(n + 1) == hl - (size_t)(dot - host) && !strncasecmp(n + 1, dot, strlen(n + 1))) return 1;
    }
    return 0;
}
/* identidade do cliente no TLS mutuo: a cadeia (raizes SO dos clientes, nao as publicas) e um URI do SAN com o prefixo dado, ex. "spiffe://empresa/" */
static int au_mtls(const AuCert *leaf, const AuCert *mid, int nm, const AuCert *roots, int nr, const char *prefix, int64_t now, char *id, size_t cap, char *err) {
    char n[300]; int pos = 0, t, found = 0; if (!au_chain(leaf, mid, nm, roots, nr, AU_EKU_CLIENT, now, err)) return 0;
    while ((t = au_san(leaf, &pos, n, sizeof n))) if (t == 6) { if (found++) return au_fail(err, "client certificate has more than one URI identity"); if (strncmp(n, prefix, strlen(prefix)) || strlen(n) >= cap || strstr(n, "/../")) return au_fail(err, "client identity outside the trusted domain"); snprintf(id, cap, "%s", n); }
    return found || au_fail(err, "client certificate without a URI identity");
}
/* le os CERTIFICATE de um texto PEM; bufs guarda os bytes. Devolve quantos */
static int au_pem(const char *s, AuCert *v, AuB *bufs, int max, char *err) {
    static const char A[] = "-----BEGIN CERTIFICATE-----", Z[] = "-----END CERTIFICATE-----"; int n = 0;
    while (n < max && (s = strstr(s, A))) {
        s += sizeof A - 1; const char *e = strstr(s, Z); if (!e) { au_fail(err, "PEM without an end line"); break; }
        if (!au_b64_any(&bufs[n], s, (size_t)(e - s)) || !au_cert(&v[n], bufs[n].p, bufs[n].n, err)) { au_free(&bufs[n]); if (err && !err[0]) au_fail(err, "bad base64 in PEM"); break; }
        n++; s = e + sizeof Z - 1;
    }
    return n;
}
