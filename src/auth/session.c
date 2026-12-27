/* ---------- auth/session.c: sessoes opacas, revogacao e anel de chaves ----------
 * O navegador recebe 256 bits sorteados; o servidor guarda so o SHA-256 deles (vazar a tabela nao da sessao a ninguem). Prazo ocioso e
 * absoluto, id novo a cada login ou aumento de privilegio, saida de uma sessao ou de todas. Quem chama cuida da trava entre threads. */
typedef struct { uint8_t h[32]; char user[80]; int64_t created, seen, authed; int aal, used; } AuSess;      /* aal: nivel NIST 1..3 */
typedef struct { AuSess *v; int cap, idle, absolute; uint8_t csrf[32]; } AuSessTab;
static void au_ss_init(AuSessTab *t, int cap, int idle, int absolute) { memset(t, 0, sizeof *t); t->v = calloc((size_t)cap, sizeof *t->v); if (!t->v) die("sem memoria"); t->cap = cap; t->idle = idle; t->absolute = absolute; au_random(t->csrf, 32); }
static void au_ss_free(AuSessTab *t) { free(t->v); au_wipe(t, sizeof *t); }
static int au_ss_live(const AuSessTab *t, const AuSess *s, int64_t now) { return s->used && now - s->seen < t->idle && now - s->created < t->absolute; }
static AuSess *au_ss_get(AuSessTab *t, const char *id, int64_t now) {
    uint8_t h[32]; AuSess *hit = NULL; if (!id || strlen(id) != 43) return NULL;
    au_sha256(id, 43, h);
    for (int i = 0; i < t->cap; i++) if (t->v[i].used && au_eq(t->v[i].h, h, 32)) hit = &t->v[i];
    if (!hit) return NULL;
    if (!au_ss_live(t, hit, now)) { au_wipe(hit, sizeof *hit); return NULL; }
    hit->seen = now; return hit;
}
static AuSess *au_ss_new(AuSessTab *t, const char *user, int aal, int64_t now, char id[44]) {
    AuSess *s = NULL; uint8_t r[32]; AuB b = {0}; if (!*user || strlen(user) >= sizeof s->user) return NULL;
    for (int i = 0; i < t->cap && !s; i++) if (!au_ss_live(t, &t->v[i], now)) s = &t->v[i];
    if (!s) return NULL;                                     /* cheio: recusa, nunca derruba a sessao de outro */
    au_random(r, 32); au_b64u(&b, r, 32); memcpy(id, b.p, 44); au_free(&b); au_wipe(r, 32);
    memset(s, 0, sizeof *s); au_sha256(id, 43, s->h); strcpy(s->user, user); s->created = s->seen = s->authed = now; s->aal = aal; s->used = 1; return s;
}
/* login, segundo fator, troca de senha: id novo e o velho morre (fixacao de sessao). O prazo absoluto continua o da primeira entrada */
static AuSess *au_ss_rotate(AuSessTab *t, const char *old, int aal, int64_t now, char id[44]) {
    AuSess *s = au_ss_get(t, old, now); uint8_t r[32]; AuB b = {0}; if (!s) return NULL;
    au_random(r, 32); au_b64u(&b, r, 32); memcpy(id, b.p, 44); au_free(&b); au_wipe(r, 32);
    au_sha256(id, 43, s->h); s->seen = s->authed = now; s->aal = aal; return s;
}
static int au_ss_drop(AuSessTab *t, const char *id, int64_t now) { AuSess *s = au_ss_get(t, id, now); if (s) au_wipe(s, sizeof *s); return s != NULL; }
static int au_ss_drop_user(AuSessTab *t, const char *user) { int n = 0; for (int i = 0; i < t->cap; i++) if (t->v[i].used && !strcmp(t->v[i].user, user)) { au_wipe(&t->v[i], sizeof t->v[i]); n++; } return n; }
/* ficha contra CSRF, presa a sessao: vai no formulario ou num cabecalho, nunca em cookie */
static void au_csrf(const AuSessTab *t, const char *id, AuB *o) { uint8_t h[32]; au_hmac(AU_SHA256, t->csrf, 32, id, strlen(id), h); au_b64u(o, h, 32); }
static int au_csrf_ok(const AuSessTab *t, const char *id, const char *got) { AuB b = {0}; au_csrf(t, id, &b); const int ok = got && au_eqs((char *)b.p, got); au_free(&b); return ok; }
/* __Host-: o navegador so aceita com Secure, Path=/ e sem Domain (um subdominio nao consegue plantar o cookie) */
static void au_cookie(AuB *o, const char *id, int max_age) { au_fmt(o, "Set-Cookie: __Host-sid=%s; Path=/; Secure; HttpOnly; SameSite=Lax; Max-Age=%d\r\n", id, max_age); }

/* ---- revogacao de tokens que valem sozinhos: lista por jti ate o exp, e corte por pessoa ("tudo o que saiu antes de T morreu") ---- */
typedef struct { uint8_t h[32]; int64_t until, before; } AuRev;
typedef struct { AuRev *v; int n, cap; uint64_t epoch; } AuRevTab;      /* epoch cresce a cada mudanca: replica atrasada e percebida */
static void au_rev_put(AuRevTab *t, char kind, const char *id, int64_t until, int64_t before, int64_t now) {
    AuHash h; uint8_t d[32]; int k = -1; au_hinit(&h, AU_SHA256); au_hadd(&h, &kind, 1); au_hadd(&h, id, strlen(id)); au_hend(&h, d);
    for (int i = 0; i < t->n; i++) { if (!memcmp(t->v[i].h, d, 32)) { k = i; break; } if (k < 0 && t->v[i].until <= now) k = i; }
    if (k < 0) { if (t->n == t->cap) { t->cap = t->cap ? 2 * t->cap : 16; t->v = realloc(t->v, (size_t)t->cap * sizeof *t->v); if (!t->v) die("sem memoria"); } k = t->n++; memset(&t->v[k], 0, sizeof t->v[k]); }
    const int same = !memcmp(t->v[k].h, d, 32); memcpy(t->v[k].h, d, 32);
    t->v[k].until = same && t->v[k].until > until ? t->v[k].until : until; t->v[k].before = same && t->v[k].before > before ? t->v[k].before : before; t->epoch++;
}
static void au_revoke_jti(AuRevTab *t, const char *jti, int64_t exp, int64_t now) { au_rev_put(t, 'j', jti, exp, 0, now); }
static void au_revoke_subject(AuRevTab *t, const char *sub, int64_t now, int max_life) { au_rev_put(t, 's', sub, now + max_life, now, now); }
/* min_epoch: a versao que o emissor ja publicou; uma lista mais velha que ela nao decide (falha fechada) */
static int au_revoked(const AuRevTab *t, const char *jti, const char *sub, int64_t iat, uint64_t min_epoch, char *err) {
    if (t->epoch < min_epoch) { au_fail(err, "revocation list is stale (epoch %llu, need %llu)", (unsigned long long)t->epoch, (unsigned long long)min_epoch); return 1; }
    for (int k = 0; k < 2; k++) {
        const char kind = k ? 's' : 'j', *id = k ? sub : jti; AuHash h; uint8_t d[32]; if (!id) continue;
        au_hinit(&h, AU_SHA256); au_hadd(&h, &kind, 1); au_hadd(&h, id, strlen(id)); au_hend(&h, d);
        for (int i = 0; i < t->n; i++) if (!memcmp(t->v[i].h, d, 32) && (!k || iat <= t->v[i].before)) { au_fail(err, k ? "every token of this subject was revoked" : "token revoked"); return 1; }
    }
    return 0;
}

/* ---- anel de chaves: cada chave e publicada antes de assinar e continua valendo para conferir depois que para de assinar ---- */
typedef struct { char kid[64]; int64_t publish, sign_from, sign_until, verify_until; int revoked; } AuRing;
/* agenda da proxima chave: lead = tempo para os caches do JWKS verem a chave; token_life = vida do token mais longo */
static int au_ring_next(AuRing *r, const AuRing *cur, const char *kid, int64_t now, int period, int lead, int token_life) {
    if (strlen(kid) >= sizeof r->kid || lead >= period) return 0;
    memset(r, 0, sizeof *r); strcpy(r->kid, kid); r->publish = now; r->sign_from = cur ? (cur->sign_until > now + lead ? cur->sign_until : now + lead) : now;
    r->sign_until = r->sign_from + period; r->verify_until = r->sign_until + token_life; return 1;
}
static const AuRing *au_ring_signer(const AuRing *r, int n, int64_t now) { const AuRing *b = NULL; for (int i = 0; i < n; i++) if (!r[i].revoked && now >= r[i].sign_from && now < r[i].sign_until && (!b || r[i].sign_from > b->sign_from)) b = &r[i]; return b; }
static int au_ring_verifies(const AuRing *r, int n, const char *kid, int64_t now) { for (int i = 0; i < n; i++) if (!strcmp(r[i].kid, kid)) return !r[i].revoked && now >= r[i].publish && now < r[i].verify_until; return 0; }
