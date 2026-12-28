/* ---------- auth/policy.c: autorizacao por papeis (RBAC), atributos (ABAC) e relacoes (ReBAC) ----------
 * Um arquivo de texto (sintaxe em docs/auth.md), um avaliador puro: mesma politica, mesma versao, mesmo pedido = mesma resposta em qualquer
 * no. Nega por padrao; deny ganha de allow; um deny que depende de atributo ausente nega (falha fechada).
 * Distribuido: cada tuple e untuple avanca a versao e encadeia um resumo. O token de consistencia ("versao.resumo") obriga a replica a
 * estar tao nova quanto a ultima mudanca que o chamador viu; o recibo da decisao tem bytes canonicos, para t de n nos assinarem com FROST. */
typedef struct { char *name, *par[8], *perm[64]; int np, nm; } AuRole;
typedef struct { char *lhs, *op, *rhs; int quoted; } AuCond;
typedef struct { int deny, line, nc; char *act; AuCond c[8]; } AuRule;
typedef struct { char *type, *name, *term[16]; int n; } AuRel;
typedef struct { char *obj, *rel, *sub; int add, del; } AuTuple;      /* vale nas versoes [add, del) */
typedef struct { char *user, *role; } AuBind;
typedef struct { int allow, line, at, nk; char *user, *act, *obj, *kv[34]; } AuExpect;
typedef struct {
    char *text; uint8_t rules[32]; int version, nrole, nrule, nrel, ntup, nbind, nperm, nexp, nex, cr, cu, cl, ct, cb, cp, ce, cx, cv;
    AuRole *role; AuRule *rule; AuRel *rel; AuTuple *tup; AuBind *bind, *perm, *excl; AuExpect *exp; uint8_t (*dig)[32];
} AuPolicy;
#define AU_GROW(p, arr, n, cap) do { if ((n) == (cap)) { (cap) = (cap) ? 2 * (cap) : 16; (p)->arr = realloc((p)->arr, (size_t)(cap) * sizeof *(p)->arr); if (!(p)->arr) die("sem memoria"); } memset(&(p)->arr[n], 0, sizeof *(p)->arr); } while (0)
static void au_pol_free(AuPolicy *p) { free(p->text); free(p->role); free(p->rule); free(p->rel); free(p->tup); free(p->bind); free(p->perm); free(p->excl); free(p->exp); free(p->dig); memset(p, 0, sizeof *p); }
static int au_words(char *s, char **w, char *q, int max) {      /* separa no lugar; q[i] = veio entre aspas; # comeca comentario */
    int n = 0;
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == '\r') s++;
        if (!*s || *s == '#') return n;
        if (n == max) return -1;
        if (*s == '"') { q[n] = 1; w[n++] = ++s; while (*s && *s != '"') s++; if (!*s) return -1; *s++ = 0; if (*s && *s != ' ' && *s != '\t' && *s != '\r') return -1; }
        else { q[n] = 0; w[n++] = s; while (*s && *s != ' ' && *s != '\t' && *s != '\r') s++; if (*s) *s++ = 0; }
    }
}
static int au_entity(const char *s, int userset) { const char *c = strchr(s, ':'), *h = strchr(s, '#'); return c && c != s && c[1] && (!h || (userset && h > c + 1 && h[1])); }
static void au_pol_step(AuPolicy *p, int del, const char *o, const char *r, const char *s) {      /* versao nova: resumo = H(anterior, operacao) */
    AuHash h; const uint8_t op = (uint8_t)del; AU_GROW(p, dig, p->version + 1, p->cv);
    au_hinit(&h, AU_SHA256); au_hadd(&h, p->dig[p->version], 32); au_hadd(&h, &op, 1); au_hadd(&h, o, strlen(o) + 1); au_hadd(&h, r, strlen(r) + 1); au_hadd(&h, s, strlen(s) + 1); au_hend(&h, p->dig[++p->version]);
}
static int au_pol_write(AuPolicy *p, int del, char *o, char *r, char *s, char *err) {      /* os textos precisam viver com a politica */
    if (!au_entity(o, 0) || !au_entity(s, 1) || strpbrk(r, ":#.")) return au_fail(err, "tuple needs type:id relation type:id[#relation]");
    for (int i = 0; i < p->ntup; i++) { AuTuple *t = &p->tup[i]; if (t->del || strcmp(t->obj, o) || strcmp(t->rel, r) || strcmp(t->sub, s)) continue; if (!del) return au_fail(err, "tuple already present"); au_pol_step(p, 1, o, r, s); t->del = p->version; return 1; }
    if (del) return au_fail(err, "tuple to remove is not present");
    au_pol_step(p, 0, o, r, s); AU_GROW(p, tup, p->ntup, p->ct); p->tup[p->ntup++] = (AuTuple){ o, r, s, p->version, 0 }; return 1;
}
static const AuRole *au_role(const AuPolicy *p, const char *n) { for (int i = 0; i < p->nrole; i++) if (!strcmp(p->role[i].name, n)) return &p->role[i]; return NULL; }
static int au_role_has(const AuPolicy *p, const char *have, const char *want, int depth) { const AuRole *r = au_role(p, have); if (!strcmp(have, want)) return 1; if (r && depth < 16) for (int i = 0; i < r->np; i++) if (au_role_has(p, r->par[i], want, depth + 1)) return 1; return 0; }
static int au_role_loop(const AuPolicy *p, const AuRole *r, const char *root, int depth) { if (depth > 16) return 1; for (int i = 0; i < r->np; i++) { const AuRole *q = au_role(p, r->par[i]); if (!strcmp(r->par[i], root) || (q && au_role_loop(p, q, root, depth + 1))) return 1; } return 0; }
static int au_pol_line(AuPolicy *p, char *s, int line, char *err) {
    char *w[96], q[96]; static const char *const ops = " == != < <= > >= in prefix ";
    if (!strncmp(s + strspn(s, " \t"), "role ", 5)) for (char *c = s; *c; c++) if (*c == ',') *c = ' ';
    const int n = au_words(s, w, q, 96); if (n < 0) return au_fail(err, "too many words or a bad quote"); if (!n) return 1;
    if (!strcmp(w[0], "role") && n >= 2) {
        if (au_role(p, w[1])) return au_fail(err, "role %s defined twice", w[1]);
        AU_GROW(p, role, p->nrole, p->cr); AuRole *r = &p->role[p->nrole++]; r->name = w[1]; int i = 2;
        if (i < n && !strcmp(w[i], ":")) for (i++; i < n && strcmp(w[i], "="); i++) { if (r->np == 8) return au_fail(err, "over 8 parent roles"); r->par[r->np++] = w[i]; }
        if (i < n && !strcmp(w[i], "=")) for (i++; i < n; i++) { if (r->nm == 64) return au_fail(err, "over 64 permissions"); r->perm[r->nm++] = w[i]; }
        return i == n || au_fail(err, "role name [: parent...] = action...");
    }
    if (!strcmp(w[0], "grant") && n == 3 && au_entity(w[1], 0)) { AU_GROW(p, bind, p->nbind, p->cb); p->bind[p->nbind++] = (AuBind){ w[1], w[2] }; return 1; }
    if (!strcmp(w[0], "exclusive") && n == 3) { AU_GROW(p, excl, p->nex, p->cx); p->excl[p->nex++] = (AuBind){ w[1], w[2] }; return 1; }
    if (!strcmp(w[0], "permit") && n == 4 && !strcmp(w[2], "by")) { AU_GROW(p, perm, p->nperm, p->cp); p->perm[p->nperm++] = (AuBind){ w[1], w[3] }; return 1; }
    if ((!strcmp(w[0], "allow") || !strcmp(w[0], "deny")) && n >= 2) {
        AU_GROW(p, rule, p->nrule, p->cu); AuRule *r = &p->rule[p->nrule++]; r->deny = w[0][0] == 'd'; r->act = w[1]; r->line = line; int i = 2;
        if (n == 2) return r->deny || au_fail(err, "allow without a condition: use a role, or write a condition");
        if (strcmp(w[i], "if")) return au_fail(err, "expected: if");
        for (i++;; i++) {
            char k[12]; if (r->nc == 8 || i + 3 > n) return au_fail(err, "condition is: attribute operator value [and ...], up to 8");
            snprintf(k, sizeof k, " %.8s ", w[i + 1]); if (!strstr(ops, k) || q[i] || q[i + 1]) return au_fail(err, "unknown operator %.10s", w[i + 1]);
            r->c[r->nc++] = (AuCond){ w[i], w[i + 1], w[i + 2], q[i + 2] }; i += 3; if (i == n) return 1; if (strcmp(w[i], "and")) return au_fail(err, "expected: and (for \"or\" write another rule)");
        }
    }
    if (!strcmp(w[0], "relation") && n >= 5 && !strcmp(w[3], "=")) {
        AU_GROW(p, rel, p->nrel, p->cl); AuRel *r = &p->rel[p->nrel++]; r->type = w[1]; r->name = w[2];
        for (int i = 4; i < n; i++) { if ((i & 1) ? strcmp(w[i], "|") != 0 : !strcmp(w[i], "|")) return au_fail(err, "relation type name = self | other | parent.other"); if (!(i & 1)) { if (r->n == 16) return au_fail(err, "over 16 terms"); r->term[r->n++] = w[i]; } }
        return (n & 1) || au_fail(err, "relation ends in |");
    }
    if ((!strcmp(w[0], "tuple") || !strcmp(w[0], "untuple")) && n == 4) return au_pol_write(p, w[0][0] == 'u', w[1], w[2], w[3], err);
    if (!strcmp(w[0], "expect") && n >= 5 && (!strcmp(w[1], "allow") || !strcmp(w[1], "deny"))) {
        AU_GROW(p, exp, p->nexp, p->ce); AuExpect *e = &p->exp[p->nexp++]; e->allow = w[1][0] == 'a'; e->user = w[2]; e->act = w[3]; e->obj = w[4]; e->line = line; e->at = -1; int i = 5;
        if (i + 1 < n && !strcmp(w[i], "at")) { e->at = atoi(w[i + 1]); i += 2; }
        if (i < n && !strcmp(w[i], "with")) for (i++; i < n; i++) { char *c = strchr(w[i], '='); if (!c || e->nk == 32) return au_fail(err, "with name=value"); *c = 0; e->kv[e->nk++] = w[i]; e->kv[e->nk++] = c + 1; }
        return i == n || au_fail(err, "expect allow|deny user action object [at N] [with name=value ...]");
    }
    return au_fail(err, "unknown or incomplete statement \"%.30s\"", w[0]);
}
static int au_pol_load(AuPolicy *p, const char *text, char *err) {
    memset(p, 0, sizeof *p); p->text = au_dup(text, strlen(text)); AU_GROW(p, dig, 0, p->cv); AuHash h; au_hinit(&h, AU_SHA256); int line = 0, ok = 1; AuErr e = "";
    for (char *s = p->text; ok && s; ) {
        char *nl = strchr(s, '\n'); if (nl) *nl = 0;
        line++; const char *f = s + strspn(s, " \t"); if (*f && *f != '#' && strncmp(f, "tuple", 5) && strncmp(f, "untuple", 7) && strncmp(f, "expect", 6)) { au_hadd(&h, f, strlen(f) + 1); }
        ok = au_pol_line(p, s, line, e); s = nl ? nl + 1 : NULL;
    }
    au_hend(&h, p->rules);
    for (int i = 0; ok && i < p->nrole; i++) { for (int j = 0; j < p->role[i].np; j++) if (!au_role(p, p->role[i].par[j])) ok = au_fail(e, "role %s: unknown parent %s", p->role[i].name, p->role[i].par[j]); if (ok && au_role_loop(p, &p->role[i], p->role[i].name, 0)) ok = au_fail(e, "role %s inherits from itself", p->role[i].name); line = 0; }
    for (int i = 0; ok && i < p->nbind; i++) { line = 0; if (!au_role(p, p->bind[i].role)) ok = au_fail(e, "grant: unknown role %s", p->bind[i].role); }
    for (int x = 0; ok && x < p->nex; x++) for (int i = 0; ok && i < p->nbind; i++) for (int j = 0; ok && j < p->nbind; j++) if (!strcmp(p->bind[i].user, p->bind[j].user) && au_role_has(p, p->bind[i].role, p->excl[x].user, 0) && au_role_has(p, p->bind[j].role, p->excl[x].role, 0)) ok = au_fail(e, "separation of duties: %s has both %s and %s", p->bind[i].user, p->excl[x].user, p->excl[x].role);
    if (!ok) { if (line) au_fail(err, "line %d: %.200s", line, e); else au_fail(err, "%s", e); au_pol_free(p); }
    return ok;
}
static int au_act_ok(const char *pat, const char *a) { const size_t n = strlen(pat); return !strcmp(pat, "*") || !strcmp(pat, a) || (n > 2 && !strcmp(pat + n - 2, ".*") && !strncmp(pat, a, n - 1)); }
typedef struct { const AuPolicy *p; const char *user, *act, *obj, *const *kv; int ver, budget; const char *so[32], *sr[32]; size_t sl[32]; int depth, over; } AuEv;
static const char *au_attr(const AuEv *e, const char *k) {
    if (!strcmp(k, "user.id")) return e->user;
    if (!strcmp(k, "resource.id")) return e->obj;
    if (!strcmp(k, "action")) return e->act;
    for (const char *const *v = e->kv; v && v[0]; v += 2) if (!strcmp(v[0], k)) return v[1];
    return NULL;
}
static int au_cond(const AuEv *e, const AuCond *c) {      /* 1, 0, ou -1 = falta atributo ou o tipo nao serve */
    const char *a = au_attr(e, c->lhs), *b = c->rhs; char *x, *y; if (!a) return -1;
    if (!c->quoted && strchr(b, '.') && !isdigit((unsigned char)*b) && *b != '-' && strcmp(c->op, "in") && !(b = au_attr(e, b))) return -1;
    if (!strcmp(c->op, "==")) return !strcmp(a, b);
    if (!strcmp(c->op, "!=")) return strcmp(a, b) != 0;
    if (!strcmp(c->op, "prefix")) return !strncmp(a, b, strlen(b));
    if (!strcmp(c->op, "in")) { for (const char *p = b; *p;) { const size_t l = strcspn(p, ","); if (l == strlen(a) && !memcmp(p, a, l)) return 1; p += l; if (*p) p++; } return 0; }
    if (!*a || !*b) return -1;
    const double u = strtod(a, &x), v = strtod(b, &y); if (*x || *y || strpbrk(a, "nNxX") || strpbrk(b, "nNxX")) return -1;
    return c->op[0] == '<' ? (c->op[1] ? u <= v : u < v) : (c->op[1] ? u >= v : u > v);
}
static int au_rebac(AuEv *e, const char *o, size_t ol, const char *rel, size_t rl);
static int au_tuples(AuEv *e, const char *o, size_t ol, const char *rel, size_t rl, const char *via) {      /* via: relacao a seguir no alvo, ou NULL = as proprias tuplas */
    for (int i = 0; i < e->p->ntup; i++) {
        const AuTuple *t = &e->p->tup[i]; if (t->add > e->ver || (t->del && t->del <= e->ver) || strncmp(t->obj, o, ol) || t->obj[ol] || strncmp(t->rel, rel, rl) || t->rel[rl]) continue;
        const char *h = strchr(t->sub, '#'); const size_t sl = h ? (size_t)(h - t->sub) : strlen(t->sub);
        if (via) { if (!h && au_rebac(e, t->sub, sl, via, strlen(via))) return 1; continue; }
        if (h) { if (au_rebac(e, t->sub, sl, h + 1, strlen(h + 1))) return 1; }
        else if (!strcmp(t->sub, e->user) || (sl > 2 && !strcmp(t->sub + sl - 2, ":*") && !strncmp(t->sub, e->user, sl - 1))) return 1;
    }
    return 0;
}
static int au_rebac(AuEv *e, const char *o, size_t ol, const char *rel, size_t rl) {
    if (--e->budget < 0 || e->depth == 32) { e->over = 1; return 0; }
    for (int i = 0; i < e->depth; i++) if (e->sl[i] == ol && !memcmp(e->so[i], o, ol) && strlen(e->sr[i]) >= rl && !strncmp(e->sr[i], rel, rl) && !e->sr[i][rl]) return 0;      /* ciclo: nada novo por aqui */
    e->so[e->depth] = o; e->sl[e->depth] = ol; e->sr[e->depth++] = rel; int hit = 0, def = 0;
    for (int i = 0; i < e->p->nrel && !hit; i++) {
        const AuRel *r = &e->p->rel[i]; const size_t tl = strlen(r->type); if (tl >= ol || strncmp(r->type, o, tl) || o[tl] != ':' || strncmp(r->name, rel, rl) || r->name[rl]) continue;
        def = 1; for (int j = 0; j < r->n && !hit; j++) { const char *d = strchr(r->term[j], '.'); hit = !strcmp(r->term[j], "self") ? au_tuples(e, o, ol, rel, rl, NULL) : d ? au_tuples(e, o, ol, r->term[j], (size_t)(d - r->term[j]), d + 1) : au_rebac(e, o, ol, r->term[j], strlen(r->term[j])); }
    }
    if (!def) hit = au_tuples(e, o, ol, rel, rl, NULL);
    e->depth--; return hit;
}
/* decide. kv: pares nome, valor, NULL (atributos vindos do SERVIDOR, nunca do pedido). ver < 0: a versao atual. why: a regra que decidiu */
static int au_pol_eval(const AuPolicy *p, const char *user, const char *act, const char *obj, const char *const *kv, int ver, char *why) {
    AuEv e = { .p = p, .user = user, .act = act, .obj = obj, .kv = kv, .ver = ver < 0 ? p->version : ver, .budget = 20000 };
    if (ver > p->version) return au_fail(why, "this replica is at version %d, the decision needs %d", p->version, ver);
    if (!au_entity(user, 0) || !au_entity(obj, 0) || strchr(user, '*')) return au_fail(why, "user and object must be type:id");
    for (int k = 1; k >= 0; k--) for (int i = 0; i < p->nrule; i++) {
        const AuRule *r = &p->rule[i]; int all = 1, miss = 0; if (r->deny != k || !au_act_ok(r->act, act)) continue;
        for (int j = 0; j < r->nc; j++) { const int c = au_cond(&e, &r->c[j]); if (!c) all = 0; if (c < 0) miss = 1; }
        if (!all || (miss && !k)) continue;
        if (k) return au_fail(why, miss ? "denied by line %d (an attribute it needs is missing)" : "denied by line %d", r->line);
        au_fail(why, "allowed by line %d", r->line); return 1;
    }
    for (int i = 0; i < p->nbind; i++) if (!strcmp(p->bind[i].user, user)) for (int j = 0; j < p->nrole; j++) if (au_role_has(p, p->bind[i].role, p->role[j].name, 0)) for (int m = 0; m < p->role[j].nm; m++) if (au_act_ok(p->role[j].perm[m], act)) { au_fail(why, "allowed by role %s", p->role[j].name); return 1; }
    for (int i = 0; i < p->nperm; i++) if (au_act_ok(p->perm[i].user, act) && au_rebac(&e, obj, strlen(obj), p->perm[i].role, strlen(p->perm[i].role))) { au_fail(why, "allowed by relation %s on %s", p->perm[i].role, obj); return 1; }
    return au_fail(why, e.over ? "denied: relation graph too deep" : "denied: nothing allows it");
}
/* roda os expect do arquivo; o relatorio vai para o. Devolve quantos falharam */
static int au_pol_test(const AuPolicy *p, AuB *o) {
    int bad = 0; for (int i = 0; i < p->nexp; i++) { const AuExpect *e = &p->exp[i]; AuErr why; const int r = au_pol_eval(p, e->user, e->act, e->obj, (const char *const *)e->kv, e->at, why); if (r != e->allow) { bad++; au_fmt(o, "FAIL line %d: expected %s for %s %s %s, got: %s\n", e->line, e->allow ? "allow" : "deny", e->user, e->act, e->obj, why); } }
    au_fmt(o, "%d of %d expectations hold\n", p->nexp - bad, p->nexp); return bad;
}
static void au_pol_token(const AuPolicy *p, AuB *o) { au_fmt(o, "%d.", p->version); au_hex(o, p->dig[p->version], 16); }
static int au_pol_fresh(const AuPolicy *p, const char *tok, char *err) {      /* esta replica ja viu a mudanca que o token marca? */
    AuB h = {0}; int v = -1, n = 0; if (sscanf(tok, "%9d.%n", &v, &n) != 1 || !n || v < 0) return au_fail(err, "bad consistency token");
    if (v > p->version) return au_fail(err, "replica is behind: version %d, token asks %d", p->version, v);
    au_hex(&h, p->dig[v], 16); const int ok = !strcmp((char *)h.p, tok + n); au_free(&h); return ok || au_fail(err, "replica diverged: another history at version %d", v);
}
/* bytes canonicos de uma decisao: cada no avalia sozinho e so assina se chegou ao mesmo resultado (au_frost_sign sobre isto) */
static int au_pol_receipt(const AuPolicy *p, const char *user, const char *act, const char *obj, const char *const *kv, int64_t until, AuB *o) {
    AuErr why; const int r = au_pol_eval(p, user, act, obj, kv, -1, why); const char *f[3] = { user, act, obj }; int ix[64], n = 0;
    au_str(o, "katana-decision-v1"); au_put(o, (unsigned)r); au_be(o, (uint64_t)until, 8); au_add(o, p->rules, 32); au_be(o, (uint64_t)p->version, 8); au_add(o, p->dig[p->version], 32);
    for (int i = 0; i < 3; i++) { au_be(o, strlen(f[i]), 4); au_str(o, f[i]); }
    for (; kv && kv[2 * n] && n < 64; n++) { int j = n; while (j > 0 && strcmp(kv[2 * ix[j - 1]], kv[2 * n]) > 0) { ix[j] = ix[j - 1]; j--; } ix[j] = n; }
    au_be(o, (uint64_t)n, 4); for (int i = 0; i < n; i++) for (int k = 0; k < 2; k++) { const char *s = kv[2 * ix[i] + k]; au_be(o, strlen(s), 4); au_str(o, s); }
    return r;
}
/* ---- confianca zero: a cada pedido, o que se sabe agora sobre quem pede contra o que o recurso exige ---- */
typedef struct { int aal, bound, device_ok, revoked; int64_t auth_time; } AuSignal;      /* bound: token preso a chave (DPoP ou TLS mutuo) ja conferido */
typedef struct { int aal, max_age, bound, device; } AuNeed;
enum { AU_DENY = 0, AU_ALLOWED = 1, AU_STEPUP = 2 };
static int au_zt(const AuSignal *s, const AuNeed *n, int64_t now, char *why) {      /* a rede de origem nao entra na conta de proposito */
    if (s->revoked) return au_fail(why, "session or token revoked");
    if (n->bound && !s->bound) return au_fail(why, "token is not bound to a key");
    if (n->device && !s->device_ok) return au_fail(why, "device does not meet the requirements");
    if (s->aal < n->aal) { au_fail(why, "insufficient_user_authentication: needs AAL%d", n->aal); return AU_STEPUP; }      /* RFC 9470 */
    if (n->max_age && (s->auth_time > now + 60 || now - s->auth_time > n->max_age)) { au_fail(why, "insufficient_user_authentication: log in again"); return AU_STEPUP; }
    au_fail(why, "ok"); return AU_ALLOWED;
}
