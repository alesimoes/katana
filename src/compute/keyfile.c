/* ---------- compute: chaves em PEM (RFC 7468): PKCS#8 para a privada (RFC 5958), SPKI para a publica (RFC 5280) ----------
 * Os mesmos arquivos que as ferramentas do sistema leem e gravam; na leitura tambem vale o formato antigo de RSA e de curva. Chave com senha
 * nao e lida. */
enum { CYK_RSA = 1, CYK_EC, CYK_ED, CYK_X };
typedef struct { int type, curve, priv; uint8_t d[66], pub[133]; size_t pn; CyRsa *rsa; } CyKey;
static void cy_key_free(CyKey *k) { if (k->rsa) { cy_wipe(k->rsa, sizeof *k->rsa); free(k->rsa); } cy_wipe(k, sizeof *k); }
static void cy_key_name(const CyKey *k, char *o, size_t cap) {
    if (k->type == CYK_RSA) snprintf(o, cap, "rsa-%d", k->rsa->bits); else snprintf(o, cap, "%s", k->type == CYK_ED ? "ed25519" : k->type == CYK_X ? "x25519" : CY_CURVES[k->curve].name);
}
static const uint8_t CY_OID_RSA[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,1,1,1}, CY_OID_EC[] = {0x2A,0x86,0x48,0xCE,0x3D,2,1}, CY_OID_ED[] = {0x2B,0x65,0x70}, CY_OID_X[] = {0x2B,0x65,0x6E};
/* ---- DER ---- */
static void cy_der(CyBuf *o, int tag, const uint8_t *p, size_t n) {
    cy_put(o, (unsigned)tag);
    if (n < 128) cy_put(o, (unsigned)n); else if (n < 256) { cy_put(o, 0x81); cy_put(o, (unsigned)n); } else { cy_put(o, 0x82); cy_put(o, (unsigned)(n >> 8)); cy_put(o, n & 255); }
    cy_add(o, p, n);
}
static void cy_der_wrap(CyBuf *o, int tag, CyBuf *in) { cy_der(o, tag, in->p, in->n); cy_free(in); }
static void cy_der_num(CyBuf *o, const uint8_t *p, size_t n) {
    while (n > 1 && !*p) p++, n--;
    CyBuf t = {0}; if (n && *p & 0x80) cy_put(&t, 0);
    cy_add(&t, p, n); cy_der_wrap(o, 2, &t);
}
static void cy_der_big(CyBuf *o, const uint64_t *a, int n) { uint8_t b[512]; cy_mp_wr(a, b, (size_t)n * 8); cy_der_num(o, b, (size_t)n * 8); cy_wipe(b, sizeof b); }
static int cy_der_get(const uint8_t **p, const uint8_t *end, int tag, CyStr *v) {      /* so a forma minima do tamanho */
    const uint8_t *q = *p; if (end - q < 2 || *q++ != tag) return 0;
    size_t n = *q++;
    if (n & 0x80) { int k = (int)(n & 127); if (k < 1 || k > 3 || end - q < k || !*q) return 0; n = 0; while (k--) n = n << 8 | *q++; if (n < 128) return 0; }
    if ((size_t)(end - q) < n) return 0;
    v->p = q; v->n = n; *p = q + n; return 1;
}
static int cy_der_uint(const uint8_t **p, const uint8_t *end, uint64_t *w, int n) {
    CyStr v; if (!cy_der_get(p, end, 2, &v) || !v.n || v.p[0] & 0x80 || (v.n > 1 && !v.p[0] && !(v.p[1] & 0x80))) return 0;
    if (!v.p[0]) { v.p++; v.n--; }
    if (v.n > (size_t)n * 8) return 0;
    cy_mp_rd(w, n, v.p, v.n); return 1;
}
/* ---- assinatura de curva: SEQUENCE { r, s } <-> r | s ---- */
static void cy_sig_der(CyBuf *o, const uint8_t *rs, size_t f) { CyBuf t = {0}; cy_der_num(&t, rs, f); cy_der_num(&t, rs + f, f); cy_der_wrap(o, 0x30, &t); }
static int cy_sig_raw(const uint8_t *p, size_t n, uint8_t *rs, size_t f) {
    const uint8_t *e = p + n, *q; CyStr s; uint64_t w[CY_ECW + 1];
    if (!cy_der_get(&p, e, 0x30, &s) || p != e) return 0;
    q = s.p; e = s.p + s.n;
    for (int i = 0; i < 2; i++) { if (!cy_der_uint(&q, e, w, CY_ECW) || (size_t)cy_mp_bits(w, CY_ECW) > 8 * f) return 0; w[CY_ECW] = 0; cy_mp_wr(w, rs + (size_t)i * f, f); }
    return q == e;
}
/* ---- escrita ---- */
static void cy_alg_id(CyBuf *o, const CyKey *k) {
    CyBuf t = {0};
    if (k->type == CYK_RSA) { cy_der(&t, 6, CY_OID_RSA, sizeof CY_OID_RSA); cy_der(&t, 5, NULL, 0); }
    else if (k->type == CYK_EC) { cy_der(&t, 6, CY_OID_EC, sizeof CY_OID_EC); cy_der(&t, 6, CY_CURVES[k->curve].oid, (size_t)CY_CURVES[k->curve].oidn); }
    else cy_der(&t, 6, k->type == CYK_ED ? CY_OID_ED : CY_OID_X, 3);
    cy_der_wrap(o, 0x30, &t);
}
static void cy_pem(CyBuf *o, const char *label, CyBuf *der) {
    CyBuf b = {0}; cy_b64_enc(&b, der->p, der->n); cy_free(der);
    cy_str(o, "-----BEGIN "); cy_str(o, label); cy_str(o, "-----\n");
    for (size_t i = 0; i < b.n; i += 64) { cy_add(o, b.p + i, b.n - i < 64 ? b.n - i : 64); cy_put(o, '\n'); }
    cy_str(o, "-----END "); cy_str(o, label); cy_str(o, "-----\n"); cy_free(&b);
}
static void cy_key_wr_pub(CyBuf *o, const CyKey *k) {
    CyBuf s = {0}, b = {0}, d = {0}; cy_alg_id(&s, k); cy_put(&b, 0);
    if (k->type == CYK_RSA) { CyBuf r = {0}; const uint64_t e[1] = { k->rsa->e }; cy_der_big(&r, k->rsa->N, k->rsa->n); cy_der_big(&r, e, 1); cy_der_wrap(&b, 0x30, &r); } else cy_add(&b, k->pub, k->pn);
    cy_der_wrap(&s, 3, &b); cy_der_wrap(&d, 0x30, &s); cy_pem(o, "PUBLIC KEY", &d);
}
static void cy_key_wr_priv(CyBuf *o, const CyKey *k) {
    CyBuf s = {0}, b = {0}, r = {0}, d = {0}; const uint8_t z = 0, one = 1; cy_der(&s, 2, &z, 1); cy_alg_id(&s, k);
    if (k->type == CYK_RSA) {
        const CyRsa *a = k->rsa; const uint64_t e[1] = { a->e }; cy_der(&r, 2, &z, 1); cy_der_big(&r, a->N, a->n); cy_der_big(&r, e, 1); cy_der_big(&r, a->D, a->n);
        cy_der_big(&r, a->P, a->pn); cy_der_big(&r, a->Q, a->pn); cy_der_big(&r, a->DP, a->pn); cy_der_big(&r, a->DQ, a->pn); cy_der_big(&r, a->QI, a->pn); cy_der_wrap(&b, 0x30, &r);
    } else if (k->type == CYK_EC) {
        CyBuf t = {0}, u = {0}; cy_der(&r, 2, &one, 1); cy_der(&r, 4, k->d, (size_t)cy_curve(k->curve)->fb); cy_put(&t, 0); cy_add(&t, k->pub, k->pn); cy_der_wrap(&u, 3, &t); cy_der_wrap(&r, 0xA1, &u); cy_der_wrap(&b, 0x30, &r);
    } else cy_der(&b, 4, k->d, 32);
    cy_der_wrap(&s, 4, &b); cy_der_wrap(&d, 0x30, &s); cy_pem(o, "PRIVATE KEY", &d);
}
/* ---- geracao e leitura ---- */
static int cy_key_derive(CyKey *k) {      /* publica a partir da privada (curvas) */
    k->priv = 1;
    if (k->type == CYK_EC) { k->pn = (size_t)cy_curve(k->curve)->fb * 2 + 1; return cy_ec_pub(cy_curve(k->curve), k->d, k->pub); }
    k->pn = 32;
    if (k->type == CYK_ED) { cy_ed_pub(k->d, k->pub); return 1; }
    const uint8_t nine[32] = {9}; return cy_x25519(k->pub, k->d, nine);
}
static int cy_key_gen(CyKey *k, const char *alg) {      /* 1 certo; 0 sem aleatoriedade; -1 algoritmo desconhecido */
    memset(k, 0, sizeof *k);
    if (!strcmp(alg, "rsa") || !strncmp(alg, "rsa-", 4)) {
        const int bits = alg[3] ? atoi(alg + 4) : 3072; if (bits != 2048 && bits != 3072 && bits != 4096) return -1;
        k->type = CYK_RSA; k->priv = 1; k->rsa = calloc(1, sizeof *k->rsa); if (!k->rsa) die("sem memoria");
        return cy_rsa_keygen(k->rsa, bits);
    }
    for (int i = 0; i < CYC_N; i++) if (!strcmp(alg, CY_CURVES[i].name)) { k->type = CYK_EC; k->curve = i; return cy_ec_keygen(cy_curve(i), k->d) && cy_key_derive(k); }
    k->type = !strcmp(alg, "ed25519") ? CYK_ED : !strcmp(alg, "x25519") ? CYK_X : 0; if (!k->type) return -1;
    return cy_random(k->d, 32) && cy_key_derive(k);
}
static int cy_rd_rsa_priv(CyKey *k, CyStr s) {
    const uint8_t *p = s.p, *e = s.p + s.n; CyStr q; uint64_t v[1], ex[1], N[64], D[64]; CyRsa *r = k->rsa;
    if (!cy_der_get(&p, e, 0x30, &q)) return 0;
    p = q.p; e = q.p + q.n;
    if (!cy_der_uint(&p, e, v, 1) || v[0] || !cy_der_uint(&p, e, N, 64) || !cy_der_uint(&p, e, ex, 1) || !cy_der_uint(&p, e, D, 64) || !cy_der_uint(&p, e, r->P, 32) || !cy_der_uint(&p, e, r->Q, 32)) return 0;
    const int a = cy_mp_bits(r->P, 32), b = cy_mp_bits(r->Q, 32), m = a > b ? a : b; cy_wipe(D, sizeof D);
    if (a < 256 || b < 256 || !(r->P[0] & r->Q[0] & 1) || !memcmp(r->P, r->Q, sizeof r->P)) return 0;
    r->pn = (m + 63) / 64; r->e = ex[0];
    if (!cy_rsa_from_pq(r) || memcmp(N, r->N, sizeof N)) return 0;
    while (r->n > 1 && !r->N[r->n - 1]) r->n--;
    return 1;
}
static int cy_rd_ec_priv(CyKey *k, CyStr s) {
    const uint8_t *p = s.p, *e = s.p + s.n; CyStr q, d, a, o; uint64_t v[1]; if (!cy_der_get(&p, e, 0x30, &q)) return 0;
    p = q.p; e = q.p + q.n; if (!cy_der_uint(&p, e, v, 1) || v[0] != 1 || !cy_der_get(&p, e, 4, &d)) return 0;
    if (k->curve < 0) { if (!cy_der_get(&p, e, 0xA0, &a)) return 0; const uint8_t *ap = a.p; if (!cy_der_get(&ap, a.p + a.n, 6, &o)) return 0; for (int i = 0; i < CYC_N; i++) if (o.n == (size_t)CY_CURVES[i].oidn && !memcmp(o.p, CY_CURVES[i].oid, o.n)) k->curve = i; }
    if (k->curve < 0) return 0;
    const size_t f = (size_t)cy_curve(k->curve)->fb; if (!d.n || d.n > f) return 0;
    memset(k->d, 0, f); memcpy(k->d + f - d.n, d.p, d.n); return cy_key_derive(k);
}
static const char *cy_key_read(CyKey *k, const uint8_t *txt, size_t n) {      /* NULL = certo */
    static const char bad[] = "the key is damaged, or of a kind that is not supported (RSA up to 4096 bits, p256, p384, p521, secp256k1, ed25519, x25519)";
    memset(k, 0, sizeof *k); k->curve = -1;
    CyBuf t = {0}, der = {0}; cy_add(&t, txt, n); const char *b = (const char *)t.p; int kind = -1; const char *res = bad;
    static const char *const lab[] = {"PRIVATE KEY-----", "PUBLIC KEY-----", "RSA PRIVATE KEY-----", "EC PRIVATE KEY-----"};
    while ((b = strstr(b, "-----BEGIN "))) { b += 11; for (int i = 0; i < 4; i++) if (!strncmp(b, lab[i], strlen(lab[i]))) { kind = i; b += strlen(lab[i]); break; } if (kind >= 0 || !strncmp(b, "ENC", 3)) break; }
    if (kind < 0) { res = b ? "the key is protected by a password; write a copy without it first" : "not a PEM key (-----BEGIN PRIVATE KEY----- or -----BEGIN PUBLIC KEY-----)"; goto done; }
    { const char *e = strstr(b, "-----END"); if (!e) goto done;
      if (memchr(b, ':', (size_t)(e - b))) { res = "the key is protected by a password; write a copy without it first"; goto done; }
      if (!cy_b64_dec(&der, (const uint8_t *)b, (size_t)(e - b))) goto done; }
    { const uint8_t *p = der.p, *e = der.p + der.n; CyStr s, a, o, v; uint64_t ver[1]; CyStr all = { der.p, der.n };
      k->rsa = calloc(1, sizeof *k->rsa); if (!k->rsa) die("sem memoria");
      if (kind == 2) { k->type = CYK_RSA; k->priv = 1; if (cy_rd_rsa_priv(k, all)) res = NULL; goto done; }
      if (kind == 3) { k->type = CYK_EC; if (cy_rd_ec_priv(k, all)) res = NULL; goto done; }
      if (!cy_der_get(&p, e, 0x30, &s)) goto done;
      p = s.p; e = s.p + s.n;
      if (kind == 0 && !cy_der_uint(&p, e, ver, 1)) goto done;
      if (!cy_der_get(&p, e, 0x30, &a)) goto done;
      const uint8_t *ap = a.p, *ae = a.p + a.n; if (!cy_der_get(&ap, ae, 6, &o)) goto done;
      if (o.n == 9 && !memcmp(o.p, CY_OID_RSA, 9)) k->type = CYK_RSA; else if (o.n == 7 && !memcmp(o.p, CY_OID_EC, 7)) k->type = CYK_EC;
      else if (o.n == 3 && !memcmp(o.p, CY_OID_ED, 3)) k->type = CYK_ED; else if (o.n == 3 && !memcmp(o.p, CY_OID_X, 3)) k->type = CYK_X; else goto done;
      if (k->type == CYK_EC) { if (!cy_der_get(&ap, ae, 6, &o)) goto done; for (int i = 0; i < CYC_N; i++) if (o.n == (size_t)CY_CURVES[i].oidn && !memcmp(o.p, CY_CURVES[i].oid, o.n)) k->curve = i; if (k->curve < 0) goto done; }
      if (!cy_der_get(&p, e, kind == 0 ? 4 : 3, &v)) goto done;
      if (kind == 0) {
          if (k->type == CYK_RSA) { k->priv = 1; if (cy_rd_rsa_priv(k, v)) res = NULL; }
          else if (k->type == CYK_EC) { if (cy_rd_ec_priv(k, v)) res = NULL; }
          else { const uint8_t *q = v.p; if (cy_der_get(&q, v.p + v.n, 4, &o) && o.n == 32) { memcpy(k->d, o.p, 32); if (cy_key_derive(k)) res = NULL; } }
          goto done;
      }
      if (v.n < 2 || v.p[0]) goto done;
      v.p++; v.n--;
      if (k->type == CYK_RSA) {
          CyRsa *r = k->rsa; const uint8_t *q = v.p, *qe = v.p + v.n; uint64_t ex[1]; if (!cy_der_get(&q, qe, 0x30, &o)) goto done;
          q = o.p; qe = o.p + o.n; if (!cy_der_uint(&q, qe, r->N, 64) || !cy_der_uint(&q, qe, ex, 1) || !(r->N[0] & 1) || ex[0] < 3 || !(ex[0] & 1)) goto done;
          r->e = ex[0]; r->bits = cy_mp_bits(r->N, 64); r->n = (r->bits + 63) / 64; if (r->bits >= 1024) res = NULL;
      } else {
          CyPt P; if (k->type == CYK_EC ? !cy_pt_dec(cy_curve(k->curve), &P, v.p, v.n) : v.n != 32) goto done;
          if (k->type == CYK_EC) k->pn = cy_pt_enc(cy_curve(k->curve), &P, k->pub, 0); else { memcpy(k->pub, v.p, 32); k->pn = 32; }
          res = NULL;
      }
    }
done:
    cy_free(&t); cy_free(&der); if (res) cy_key_free(k);
    return res;
}
