/* ---------- auth/threshold.c: fatores deterministicos e distribuidos (P-256) ----------
 * HD: uma semente da todas as chaves, sempre as mesmas (SLIP-0010; uma por servico, no caminho da SLIP-0013).
 * Limiar: a chave nunca existe inteira num lugar. Geracao distribuida (Pedersen com compromissos de Feldman e prova de posse), assinatura
 * FROST(P-256, SHA-256) da RFC 9591, troca das partes sem trocar a chave publica, e OPRF t-de-n: o mesmo fator deterministico sai de
 * quaisquer t servidores e nenhum deles o conhece. O canal entre participantes tem de ser autenticado e, para as partes, secreto. */
typedef struct { AuSc k; AuPt K; uint8_t cc[32], fp[4]; int priv, depth; } AuHd;
static void au_hd_pub(const AuHd *h, uint8_t o[33]) { au_ptput(au_curve(AU_P256), o, &h->K, 1); }
static int au_hd_seed(AuHd *h, const uint8_t *seed, size_t n) {
    const AuCurve *c = au_curve(AU_P256); uint8_t I[64]; if (n < 16 || n > 64) return 0;
    memset(h, 0, sizeof *h); au_hmac(AU_SHA512, "Nist256p1 seed", 14, seed, n, I);
    while (!au_scget(c, &h->k, I, 32) || au_sczero(c, &h->k)) au_hmac(AU_SHA512, "Nist256p1 seed", 14, I, 64, I);
    memcpy(h->cc, I + 32, 32); au_gmul(c, &h->K, &h->k); h->priv = 1; au_wipe(I, 64); return 1;
}
#define AU_HARD 0x80000000u
static int au_hd_child(AuHd *h, uint32_t i) {      /* i >= AU_HARD exige a chave privada; o filho comum de uma chave publica sai so dela */
    const AuCurve *c = au_curve(AU_P256); uint8_t d[37] = {0}, I[64], pub[33]; AuSc l, k = {{0}}; AuPt P;
    if ((i & AU_HARD) && !h->priv) return 0;
    au_hd_pub(h, pub); if (i & AU_HARD) au_scput(c, d + 1, &h->k); else memcpy(d, pub, 33);
    au_wbe(d + 33, i, 4); au_hmac(AU_SHA512, h->cc, 32, d, 37, I);
    for (;;) {
        int ok = au_scget(c, &l, I, 32);
        if (ok && h->priv) { au_scadd(c, &k, &l, &h->k); ok = !au_sczero(c, &k); au_gmul(c, &P, &k); } else if (ok) { au_gmul(c, &P, &l); au_ptadd(c, &P, &P, &h->K); ok = !au_ptinf(c, &P); }
        if (ok) break;
        d[0] = 1; memcpy(d + 1, I + 32, 32); au_hmac(AU_SHA512, h->cc, 32, d, 37, I);
    }
    uint8_t s[32]; au_sha256(pub, 33, s); memcpy(h->fp, s, 4);      /* impressao do pai: aqui SHA-256; a SLIP usa RIPEMD-160(SHA-256), so informativo */
    h->k = k; h->K = P; memcpy(h->cc, I + 32, 32); h->depth++; au_wipe(I, 64); au_wipe(d, 37); au_wipe(&k, sizeof k); return 1;
}
static int au_hd_path(AuHd *h, const char *p) {      /* m/13'/0/5 */
    if (*p++ != 'm') return 0;
    while (*p) { char *e; if (*p++ != '/' || !isdigit((unsigned char)*p)) return 0; const unsigned long v = strtoul(p, &e, 10); if (v >= AU_HARD) return 0; p = e; const int hd = *p == '\'' || *p == 'h'; p += hd; if (!au_hd_child(h, (uint32_t)v | (hd ? AU_HARD : 0))) return 0; }
    return 1;
}
static int au_hd_service(AuHd *h, const char *uri, uint32_t index) {      /* SLIP-0013: m/13'/a'/b'/c'/d', uma chave por servico */
    AuB b = {0}; uint8_t d[32]; for (int i = 0; i < 4; i++) au_put(&b, index >> (8 * i) & 255);
    au_str(&b, uri); au_sha256(b.p, b.n, d); au_free(&b); if (!au_hd_child(h, 13 | AU_HARD)) return 0;
    for (int i = 0; i < 4; i++) { const uint32_t v = (uint32_t)d[4 * i] | (uint32_t)d[4 * i + 1] << 8 | (uint32_t)d[4 * i + 2] << 16 | (uint32_t)d[4 * i + 3] << 24; if (!au_hd_child(h, v | AU_HARD)) return 0; }
    return 1;
}
/* ---- partilha de Shamir com compromissos de Feldman ---- */
#define AU_TMAX 16
typedef struct { int id; AuSc s; } AuShare;
static int au_ids_ok(const int *ids, int n) { if (n < 1 || n > AU_TMAX) return 0; for (int i = 0; i < n; i++) { if (ids[i] < 1 || ids[i] > 255) return 0; for (int j = 0; j < i; j++) if (ids[i] == ids[j]) return 0; } return 1; }
static void au_poly(const AuSc *a, int t, int x, AuSc *r) { const AuCurve *c = au_curve(AU_P256); AuSc X; au_scint(c, &X, (uint64_t)x); *r = a[t - 1]; for (int j = t - 2; j >= 0; j--) { au_scmul(c, r, r, &X); au_scadd(c, r, r, &a[j]); } }
static int au_lagrange(const int *ids, int n, int i, AuSc *r) {      /* coeficiente de ids[i] em x = 0 */
    const AuCurve *c = au_curve(AU_P256); AuSc num, den, a, b, t; if (!au_ids_ok(ids, n)) return 0;
    au_scint(c, &num, 1); den = num; au_scint(c, &a, (uint64_t)ids[i]);
    for (int j = 0; j < n; j++) if (j != i) { au_scint(c, &b, (uint64_t)ids[j]); au_scmul(c, &num, &num, &b); au_scsub(c, &t, &b, &a); au_scmul(c, &den, &den, &t); }
    au_scinv(c, &den, &den); au_scmul(c, r, &num, &den); return 1;
}
static int au_share_ok(const AuPt *C, int t, int id, const AuSc *s) {      /* s*G = soma C_j * id^j */
    const AuCurve *c = au_curve(AU_P256); AuPt a, r = C[t - 1]; AuSc x; au_scint(c, &x, (uint64_t)id);
    for (int j = t - 2; j >= 0; j--) { au_ptmul(c, &r, &x, &r); au_ptadd(c, &r, &r, &C[j]); }
    au_gmul(c, &a, s); return au_pteq(c, &a, &r);
}
/* ---- geracao distribuida; refresh = 1 troca as partes de uma chave que ja existe (o termo livre e zero) ---- */
typedef struct { int id, t, n, refresh; AuSc a[AU_TMAX]; } AuDkg;                      /* segredo do participante; apagado no fim */
typedef struct { int id, t; AuPt C[AU_TMAX], R; AuSc z; } AuDkgPub;                    /* vai para todos */
typedef struct { int id, t, n; AuSc s; AuPt Y, PK[AU_TMAX + 1]; } AuPart;              /* parte final, chave do grupo, chave de cada um [id] */
static void au_dkg_chal(AuSc *r, const AuDkgPub *p, const char *ctx) {
    AuB b = {0}; const AuCurve *c = au_curve(AU_P256); uint8_t e[33]; au_be(&b, strlen(ctx), 2); au_str(&b, ctx); au_be(&b, (uint64_t)p->id, 2); au_be(&b, (uint64_t)p->t, 2);
    au_ptput(c, e, &p->C[0], 1); au_add(&b, e, 33); au_ptput(c, e, &p->R, 1); au_add(&b, e, 33); au_h2s(r, b.p, b.n, "katana-dkg-p256-v1", 18); au_free(&b);
}
static int au_dkg1(AuDkg *d, AuDkgPub *p, int id, int t, int n, int refresh, const char *ctx) {      /* ctx: nome unico desta cerimonia */
    const AuCurve *c = au_curve(AU_P256); if (t < 2 || t > n || n > AU_TMAX || id < 1 || id > n) return 0;
    memset(d, 0, sizeof *d); memset(p, 0, sizeof *p); d->id = p->id = id; d->t = p->t = t; d->n = n; d->refresh = refresh;
    for (int j = refresh ? 1 : 0; j < t; j++) au_scrand(c, &d->a[j]);
    for (int j = 0; j < t; j++) au_gmul(c, &p->C[j], &d->a[j]);
    if (!refresh) { AuSc k, e; au_scrand(c, &k); au_gmul(c, &p->R, &k); au_dkg_chal(&e, p, ctx); au_scmul(c, &e, &e, &d->a[0]); au_scadd(c, &p->z, &k, &e); au_wipe(&k, sizeof k); }
    return 1;
}
static void au_dkg2(const AuDkg *d, int to, AuShare *s) { s->id = d->id; au_poly(d->a, d->t, to, &s->s); }      /* so para `to`, canal cifrado */
/* pub[n] de todos e got[n] recebidos (com o proprio). old: a parte antiga na troca. *bad = quem trapaceou */
static int au_dkg3(AuDkg *d, const AuDkgPub *pub, const AuShare *got, const AuPart *old, const char *ctx, AuPart *o, int *bad, char *err) {
    const AuCurve *c = au_curve(AU_P256); AuPt C[AU_TMAX]; AuSc s = {{0}}; uint64_t seen = 0; *bad = 0;
    if (d->refresh && (!old || old->id != d->id || old->t != d->t || old->n != d->n)) return au_fail(err, "refresh needs the current share, with the same t and n");
    for (int j = 0; j < d->t; j++) au_ptzero(c, &C[j]);
    for (int i = 0; i < d->n; i++) {
        const AuDkgPub *p = &pub[i]; *bad = p->id;
        if (p->id < 1 || p->id > d->n || (seen >> p->id & 1) || p->t != d->t || got[i].id != p->id) return au_fail(err, "package %d: bad participant or threshold", i);
        seen |= (uint64_t)1 << p->id;
        if (d->refresh) { if (!au_ptinf(c, &p->C[0])) return au_fail(err, "participant %d tried to change the group key", p->id); }
        else { AuSc e; AuPt a, b; if (au_ptinf(c, &p->C[0]) || au_ptinf(c, &p->R)) return au_fail(err, "participant %d: empty key", p->id); au_dkg_chal(&e, p, ctx); au_gmul(c, &a, &p->z); au_ptmul(c, &b, &e, &p->C[0]); au_ptadd(c, &b, &b, &p->R); if (!au_pteq(c, &a, &b)) return au_fail(err, "participant %d: proof of possession fails", p->id); }
        if (!au_share_ok(p->C, d->t, d->id, &got[i].s)) return au_fail(err, "participant %d sent a share that does not match its commitments", p->id);
        au_scadd(c, &s, &s, &got[i].s); for (int j = 0; j < d->t; j++) au_ptadd(c, &C[j], &C[j], &p->C[j]);
    }
    *bad = 0; AuPart r; memset(&r, 0, sizeof r); r.id = d->id; r.t = d->t; r.n = d->n; r.s = s; r.Y = C[0];
    for (int i = 1; i <= d->n; i++) { AuSc x; au_scint(c, &x, (uint64_t)i); r.PK[i] = C[d->t - 1]; for (int j = d->t - 2; j >= 0; j--) { au_ptmul(c, &r.PK[i], &x, &r.PK[i]); au_ptadd(c, &r.PK[i], &r.PK[i], &C[j]); } if (old) au_ptadd(c, &r.PK[i], &r.PK[i], &old->PK[i]); }
    if (old) { au_scadd(c, &r.s, &r.s, &old->s); r.Y = old->Y; }
    if (au_ptinf(c, &r.Y)) return au_fail(err, "group key is empty");
    *o = r; au_wipe(d, sizeof *d); au_wipe(&r, sizeof r); return 1;
}
/* ---- FROST ---- */
#define AU_FCTX "FROST-P256-SHA256-v1"
typedef struct { AuSc d, e; int ready; } AuNonce;                  /* segredo de uma assinatura so */
typedef struct { int id; AuPt D, E; } AuCommit;
static void au_fh(AuSc *r, const char *tag, const AuB *m) { char dst[40]; const int n = snprintf(dst, sizeof dst, AU_FCTX "%s", tag); au_h2s(r, m->p, m->n, dst, (size_t)n); }
static void au_frost_commit(const AuPart *p, AuNonce *n, AuCommit *cm) {      /* rodada 1 */
    const AuCurve *c = au_curve(AU_P256); AuSc *k[2] = { &n->d, &n->e };
    for (int i = 0; i < 2; i++) { AuB b = {0}; uint8_t r[64]; au_random(r, 32); au_scput(c, r + 32, &p->s); au_add(&b, r, 64); au_fh(k[i], "nonce", &b); au_free(&b); au_wipe(r, 64); }
    cm->id = p->id; au_gmul(c, &cm->D, &n->d); au_gmul(c, &cm->E, &n->e); n->ready = 1;
}
typedef struct { AuSc rho[AU_TMAX], c; AuPt R; int ids[AU_TMAX]; } AuFs;
static int au_frost_bind(AuFs *f, const AuPt *Y, const AuCommit *cm, int n, const void *msg, size_t mn) {
    const AuCurve *c = au_curve(AU_P256); AuB b = {0}, l = {0}; uint8_t e[33], h[32]; AuHash x; if (n < 1 || n > AU_TMAX) return 0;
    for (int i = 0; i < n; i++) {
        f->ids[i] = cm[i].id; if (cm[i].id < 1 || (i && cm[i].id <= cm[i - 1].id) || au_ptinf(c, &cm[i].D) || au_ptinf(c, &cm[i].E)) { au_free(&l); return 0; }      /* em ordem crescente */
        memset(e, 0, 32); au_wbe(e + 24, (uint64_t)cm[i].id, 8); au_add(&l, e, 32); au_ptput(c, e, &cm[i].D, 1); au_add(&l, e, 33); au_ptput(c, e, &cm[i].E, 1); au_add(&l, e, 33);
    }
    au_ptput(c, e, Y, 1); au_add(&b, e, 33);
    au_hinit(&x, AU_SHA256); au_hadd(&x, AU_FCTX "msg", sizeof AU_FCTX + 2); au_hadd(&x, msg, mn); au_hend(&x, h); au_add(&b, h, 32);
    au_hinit(&x, AU_SHA256); au_hadd(&x, AU_FCTX "com", sizeof AU_FCTX + 2); au_hadd(&x, l.p, l.n); au_hend(&x, h); au_add(&b, h, 32);
    const size_t mark = b.n; au_ptzero(c, &f->R);
    for (int i = 0; i < n; i++) { AuPt t; b.n = mark; memset(e, 0, 32); au_wbe(e + 24, (uint64_t)cm[i].id, 8); au_add(&b, e, 32); au_fh(&f->rho[i], "rho", &b); au_ptmul(c, &t, &f->rho[i], &cm[i].E); au_ptadd(c, &t, &t, &cm[i].D); au_ptadd(c, &f->R, &f->R, &t); }
    b.n = 0; const int ok = au_ptput(c, e, &f->R, 1) != 0; au_add(&b, e, 33); au_ptput(c, e, Y, 1); au_add(&b, e, 33); au_add(&b, msg, mn); au_fh(&f->c, "chal", &b);
    au_free(&b); au_free(&l); return ok;
}
static int au_frost_sign(const AuPart *p, AuNonce *n, const AuCommit *cm, int k, const void *msg, size_t mn, AuSc *z) {      /* rodada 2; o nonce morre aqui */
    const AuCurve *c = au_curve(AU_P256); AuFs f; AuSc la, t; AuPt D, E; int me = -1; if (!n->ready || k < p->t || !au_frost_bind(&f, &p->Y, cm, k, msg, mn)) return 0;
    for (int i = 0; i < k; i++) if (cm[i].id == p->id) me = i;
    au_gmul(c, &D, &n->d); au_gmul(c, &E, &n->e); if (me < 0 || !au_pteq(c, &D, &cm[me].D) || !au_pteq(c, &E, &cm[me].E) || !au_lagrange(f.ids, k, me, &la)) return 0;
    au_scmul(c, z, &n->e, &f.rho[me]); au_scadd(c, z, z, &n->d); au_scmul(c, &t, &la, &p->s); au_scmul(c, &t, &t, &f.c); au_scadd(c, z, z, &t); au_wipe(n, sizeof *n); au_wipe(&t, sizeof t); return 1;
}
static int au_frost_verify(const AuPt *Y, const void *msg, size_t mn, const uint8_t sig[65]) {
    const AuCurve *c = au_curve(AU_P256); AuPt R, a, b; AuSc z, e; AuB m = {0}; uint8_t y[33]; if (!au_ptget(c, &R, sig, 33) || !au_scget(c, &z, sig + 33, 32) || !au_ptput(c, y, Y, 1)) return 0;
    au_add(&m, sig, 33); au_add(&m, y, 33); au_add(&m, msg, mn); au_fh(&e, "chal", &m); au_free(&m); au_gmul(c, &a, &z); au_ptmul(c, &b, &e, Y); au_ptadd(c, &b, &b, &R); return au_pteq(c, &a, &b);
}
/* junta as partes; se a assinatura nao fecha, *bad aponta quem mandou parte errada */
static int au_frost_join(const AuPart *g, const AuCommit *cm, const AuSc *z, int k, const void *msg, size_t mn, uint8_t sig[65], int *bad) {
    const AuCurve *c = au_curve(AU_P256); AuFs f; AuSc s = {{0}}; *bad = 0; if (k < g->t || !au_frost_bind(&f, &g->Y, cm, k, msg, mn)) return 0;
    for (int i = 0; i < k; i++) au_scadd(c, &s, &s, &z[i]);
    au_ptput(c, sig, &f.R, 1); au_scput(c, sig + 33, &s); if (au_frost_verify(&g->Y, msg, mn, sig)) return 1;
    for (int i = 0; i < k && !*bad; i++) {
        AuSc la; AuPt a, b, t; if (cm[i].id > g->n || !au_lagrange(f.ids, k, i, &la)) return 0;
        au_scmul(c, &la, &la, &f.c); au_gmul(c, &a, &z[i]); au_ptmul(c, &b, &la, &g->PK[cm[i].id]); au_ptmul(c, &t, &f.rho[i], &cm[i].E); au_ptadd(c, &b, &b, &t); au_ptadd(c, &b, &b, &cm[i].D); if (!au_pteq(c, &a, &b)) *bad = cm[i].id;
    }
    au_wipe(sig, 65); return 0;
}
/* ---- OPRF(P-256, SHA-256), RFC 9497, e a versao t-de-n ---- */
#define AU_OCTX "OPRFV1-\0-P256-SHA256"
#define AU_OCTXN 20
static void au_oprf_dst(uint8_t *d, size_t *n, const char *tag) { *n = strlen(tag); memcpy(d, tag, *n); memcpy(d + *n, AU_OCTX, AU_OCTXN); *n += AU_OCTXN; }
static int au_oprf_blind(const void *in, size_t n, AuSc *blind, uint8_t out[33]) {
    const AuCurve *c = au_curve(AU_P256); uint8_t d[64]; size_t dn; AuPt P; au_oprf_dst(d, &dn, "HashToGroup-"); au_h2c(&P, in, n, d, dn); if (au_ptinf(c, &P)) return 0;
    au_scrand(c, blind); au_ptmul(c, &P, blind, &P); return au_ptput(c, out, &P, 1) != 0;
}
static int au_oprf_eval(const AuSc *k, const uint8_t in[33], uint8_t out[33]) { const AuCurve *c = au_curve(AU_P256); AuPt P; if (!au_ptget(c, &P, in, 33)) return 0; au_ptmul(c, &P, k, &P); return au_ptput(c, out, &P, 1) != 0; }
static int au_oprf_finish(const void *in, size_t n, const AuSc *blind, const uint8_t ev[33], uint8_t out[32]) {
    const AuCurve *c = au_curve(AU_P256); AuSc i; uint8_t N[33]; AuB b = {0}; if (n > 65535) return 0;
    au_scinv(c, &i, blind); if (!au_oprf_eval(&i, ev, N)) return 0;
    au_be(&b, n, 2); au_add(&b, in, n); au_be(&b, 33, 2); au_add(&b, N, 33); au_str(&b, "Finalize"); au_sha256(b.p, b.n, out); au_free(&b); au_wipe(&i, sizeof i); return 1;
}
static int au_oprf_key(const uint8_t seed[32], const char *info, AuSc *k) {      /* DeriveKeyPair */
    AuB b = {0}; uint8_t d[64]; size_t dn; int ok = 0; au_oprf_dst(d, &dn, "DeriveKeyPair"); au_add(&b, seed, 32); au_be(&b, strlen(info), 2); au_str(&b, info); au_put(&b, 0);
    for (int i = 0; i < 256 && !ok; i++) { b.p[b.n - 1] = (uint8_t)i; au_h2s(k, b.p, b.n, d, dn); ok = !au_sczero(au_curve(AU_P256), k); }
    au_free(&b); return ok;
}
/* junta t avaliacoes parciais (cada uma feita com a parte de um servidor): o mesmo ponto que a chave inteira daria */
static int au_oprf_join(const int *ids, const uint8_t (*part)[33], int n, uint8_t out[33]) {
    const AuCurve *c = au_curve(AU_P256); AuPt s, p; AuSc l; au_ptzero(c, &s);
    for (int i = 0; i < n; i++) { if (!au_lagrange(ids, n, i, &l) || !au_ptget(c, &p, part[i], 33)) return 0; au_ptmul(c, &p, &l, &p); au_ptadd(c, &s, &s, &p); }
    return n > 0 && au_ptput(c, out, &s, 1) != 0;
}
