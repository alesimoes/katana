/* ---------- ferramentas AuthRef e AuthCheck, e `katana auth` (docs/auth.md) ----------
 * AuthRef: o catalogo data/coder/auth/ (quando usar, passos, lista de revisao, codigo de referencia testado) e a varredura de um projeto com os
 * padroes das listas. AuthCheck: conferencias de src/auth/ sobre um token, certificado ou politica. Segredo entra por ARQUIVO, nunca no
 * argumento (que vai para a conversa, o registro e a lista de processos), e nunca sai na resposta. KATANA_AUTH=0 desliga as duas. */
static int au_off(void) { const char *e = getenv("KATANA_AUTH"); return e && !strcmp(e, "0"); }
static int au_hidden(const char *name) { return au_off() && (!strcmp(name, "AuthRef") || !strcmp(name, "AuthCheck")); }
static const char CT_AUTHREF_DESC[] =
    "Reference for authentication and authorization: before writing or reviewing login, tokens, sessions, permissions, certificates or key custody, ask here. "
    "`query` = the subject in a few words (passkeys, jwt, oauth client, refresh token, roles and sharing, threshold signature...): when to use it, the steps, the common failures and tested code. "
    "No arguments: the list of topics. `language` (python, javascript) picks the code. `path` = a folder or file to review: finds the lines that each checklist says to look at "
    "(places to read, not confirmed bugs); with `query`, only that topic.";
static const char CT_AUTHREF_PROPS[] =
    "\"query\": {\"type\": \"string\", \"description\": \"The subject, or the id of a topic\"}, "
    "\"language\": {\"type\": \"string\", \"description\": \"python or javascript\"}, "
    "\"path\": {\"type\": \"string\", \"description\": \"Folder or file to review against the checklists\"}";
static const char CT_AUTHREF_REQ[] = "";
static const char CT_AUTHCHECK_DESC[] =
    "Checks one authentication or authorization item exactly, instead of by eye. `action`: "
    "jwt = token `input`: decoded, or verified with `key_file` (JWK, JWKS, PEM certificate, or a file with the HMAC secret), `issuer`, `audience`, `nonce`; "
    "dpop = proof `input` for `method` and `url` (`access_token_file`); pkce = challenge of verifier `input`, or a new pair; "
    "oauth_request = authorization address `input`; totp = code `input` against the base32 secret in `key_file`; "
    "cert = PEM file `input` (leaf first) with `roots` (PEM), `host`, `usage` server or client; did = key or address of `input`; "
    "sd_jwt = presentation `input` with `key_file`, `issuer`, `audience`, `nonce`; macaroon = token `input` with `key_file`, `with`; "
    "policy = policy file `input`: runs its expect lines, or decides `user`, `do`, `object`, `with`. "
    "Secrets only by file path, never as text.";
static const char CT_AUTHCHECK_PROPS[] =
    "\"action\": {\"type\": \"string\", \"enum\": [\"jwt\", \"dpop\", \"pkce\", \"oauth_request\", \"totp\", \"cert\", \"did\", \"sd_jwt\", \"macaroon\", \"policy\"], \"description\": \"What to check\"}, "
    "\"input\": {\"type\": \"string\", \"description\": \"The token, address or text itself, or the path of a file with it\"}, "
    "\"key_file\": {\"type\": \"string\", \"description\": \"File with the key or secret\"}, \"access_token_file\": {\"type\": \"string\", \"description\": \"dpop: file with the access token\"}, "
    "\"issuer\": {\"type\": \"string\", \"description\": \"Expected iss\"}, \"audience\": {\"type\": \"string\", \"description\": \"Expected aud\"}, \"nonce\": {\"type\": \"string\", \"description\": \"Expected nonce\"}, "
    "\"method\": {\"type\": \"string\", \"description\": \"dpop: HTTP method\"}, \"url\": {\"type\": \"string\", \"description\": \"dpop: address of the request\"}, "
    "\"roots\": {\"type\": \"string\", \"description\": \"cert: PEM file with the trusted roots\"}, \"host\": {\"type\": \"string\", \"description\": \"cert: name that must match\"}, \"usage\": {\"type\": \"string\", \"description\": \"cert: server (default) or client\"}, "
    "\"user\": {\"type\": \"string\", \"description\": \"policy: type:id, such as user:ann\"}, \"do\": {\"type\": \"string\", \"description\": \"policy: action, such as doc.read\"}, \"object\": {\"type\": \"string\", \"description\": \"policy: type:id\"}, "
    "\"with\": {\"type\": \"string\", \"description\": \"policy, macaroon: attributes, name=value separated by spaces\"}";
static const char CT_AUTHCHECK_REQ[] = "\"action\"";

#ifdef _WIN32
static void ct_authref(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: AuthRef is not available on Windows yet"); }
static void ct_authcheck(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: AuthCheck is not available on Windows yet"); }
static int auth_main(int argc, char **argv) { (void)argc; (void)argv; fprintf(stderr, "katana auth: not available on Windows yet\n"); return 2; }
#else
static const char *au_ref_dir(void) {
    static char buf[4300]; struct stat st; const char *e = getenv("KATANA_AUTH_DIR"); if (e && *e) { snprintf(buf, sizeof buf, "%s", e); return buf; }
    char exe[4096]; const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) { exe[n] = 0; char *sl = strrchr(exe, '/'); if (sl) { *sl = 0; static const char *const rel[] = { "data/coder/auth", "../data/coder/auth", "../../data/coder/auth" }; for (int i = 0; i < 3; i++) { snprintf(buf, sizeof buf, "%s/%s", exe, rel[i]); if (stat(buf, &st) == 0) return buf; } } }
    snprintf(buf, sizeof buf, "data/coder/auth"); return buf;
}
/* o arquivo inteiro (ate max bytes); direct = 0 passa pela regra de leitura do agente */
static int au_file(AuB *o, const char *path, size_t max, int direct, char *err) {
    char res[4200]; AuErr e; if (!direct) { if (!agent_read_access(path, 0, res, sizeof res, e, sizeof e)) return au_fail(err, "%s", e); path = res; }
    struct stat st; if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return au_fail(err, "error: cannot read %.150s", path);
    if ((size_t)st.st_size > max) return au_fail(err, "error: %.150s is too large", path);
    FILE *f = fopen(path, "rb"); if (!f) return au_fail(err, "error: cannot read %.150s", path);
    char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0 && o->n <= max) au_add(o, b, n);
    fclose(f); au_room(o, 0); return 1;
}
/* ---- catalogo ---- */
typedef struct { char *id, *name, *words, *code; char *line[40]; int n; } AuTopic;      /* line: "use: ...", "do: ...", "check: ... ~ padrao" */
typedef struct { AuB text; AuTopic t[48]; int n; } AuCat;
static int au_cat_load(AuCat *c, char *err) {
    char p[4400]; snprintf(p, sizeof p, "%s/catalog.txt", au_ref_dir()); memset(c, 0, sizeof *c);
    if (!au_file(&c->text, p, 1 << 20, 1, err)) return 0;
    AuTopic *t = NULL; int ln = 0;
    for (char *s = (char *)c->text.p, *nx; s && *s; s = nx) {
        nx = strchr(s, '\n'); if (nx) *nx++ = 0;
        ln++; if (!*s || *s == '#') continue;
        if (!strncmp(s, "topic ", 6)) { if (c->n == 48) return au_fail(err, "error: too many topics"); t = &c->t[c->n++]; t->id = s + 6; }
        else if (t && !strncmp(s, "name: ", 6)) t->name = s + 6;
        else if (t && !strncmp(s, "words: ", 7)) t->words = s + 7;
        else if (t && !strncmp(s, "code: ", 6)) t->code = s + 6;
        else if (t && t->n < 40 && (!strncmp(s, "use: ", 5) || !strncmp(s, "avoid: ", 7) || !strncmp(s, "do: ", 4) || !strncmp(s, "check: ", 7))) t->line[t->n++] = s;
        else return au_fail(err, "error: catalog line %d", ln);
    }
    for (int i = 0; i < c->n; i++) if (!c->t[i].name || !c->t[i].words) return au_fail(err, "error: topic %s without name or words", c->t[i].id);
    return 1;
}
static void au_fold(char *o, size_t cap, const char *s) {      /* minusculas, sem acento latino, pontuacao vira espaco; com espaco nas pontas */
    static const char T[] = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy"; size_t n = 0; if (cap > 2) o[n++] = ' ';
    for (const unsigned char *p = (const unsigned char *)s; *p && n + 2 < cap; p++) {
        int c = *p; if (c == 0xc3 && p[1] >= 0x80 && p[1] < 0xc0) c = T[*++p - 0x80]; else c = isalnum(c) ? tolower(c) : ' ';
        if (c != ' ' || o[n - 1] != ' ') o[n++] = (char)c;
    }
    if (o[n - 1] != ' ') o[n++] = ' ';
    o[n] = 0;
}
static int au_score(const AuTopic *t, const char *q) {      /* q: pedido ja normalizado, com espaco nas pontas */
    char w[200], f[204]; int sc = 0; snprintf(w, sizeof w, "%s", t->id); au_fold(f, sizeof f, w); if (!strcmp(f, q)) return 1000;
    if (strstr(q, f)) sc += 12;
    for (const char *p = t->words; *p;) {
        const size_t l = strcspn(p, ","); snprintf(w, sizeof w, "%.*s", (int)l, p); au_fold(f, sizeof f, w); if (f[1] && strstr(q, f)) { int k = 0; for (const char *c = f + 1; *c; c++) k += *c == ' '; sc += 6 + 5 * k; }
        else for (const char *a = q + 1; *a;) { const size_t al = strcspn(a, " "); char x[80]; if (al > 3 && al < 70) { snprintf(x, sizeof x, " %.*s ", (int)al, a); if (strstr(f, x)) sc += 2; } a += al; if (*a) a++; }
        p += l; while (*p == ',' || *p == ' ') p++;
    }
    return sc;
}
static char *au_check_rx(char *line) { char *p = strstr(line, " ~ "); return p ? p + 3 : NULL; }
/* ---- varredura ---- */
typedef struct { Rx *re; const char *text; int topic, n, shown; AuB hits; } AuScan;
typedef struct { AuScan *v; int n, per, files, cut; const char *base; double t0; } AuScanCtx;
static double au_clock(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void au_mask(AuB *o, const char *s, size_t n) {      /* a linha do codigo, curta e com os segredos cobertos: a resposta vai para a conversa */
    while (n && isspace((unsigned char)*s)) { s++; n--; }
    if (n > 170) n = 170;
    for (size_t i = 0; i < n;) {
        size_t k = i; int dig = 0; while (k < n && (isalnum((unsigned char)s[k]) || strchr("_-+/=", s[k]))) dig += isdigit((unsigned char)s[k++]) != 0;
        if (k - i >= 16 && dig && (i && (s[i - 1] == '"' || s[i - 1] == '\'' || s[i - 1] == '`'))) { au_add(o, s + i, 3); au_str(o, "...(hidden)"); i = k; }
        else if (k > i) { au_add(o, s + i, k - i); i = k; } else au_put(o, (unsigned char)s[i] < 32 ? ' ' : (unsigned char)s[i]), i++;
    }
}
static void au_scan_file(AuScanCtx *x, const char *path) {
    AuErr e; AuB b = {0}; if (!au_file(&b, path, 512 << 10, 1, e) || memchr(b.p, 0, b.n)) { au_free(&b); return; }
    x->files++; const char *s = (const char *)b.p, *rel = !strncmp(path, x->base, strlen(x->base)) && path[strlen(x->base)] == '/' ? path + strlen(x->base) + 1 : path;
    for (int i = 0; i < x->n; i++) {
        AuScan *c = &x->v[i]; long at = 0, sp[2 * 65];
        while (at < (long)b.n && rx_search(c->re, s, (long)b.n, at, sp) == 1) {
            const char *a = s + sp[0]; while (a > s && a[-1] != '\n') a--;
            const char *z = strchr(s + sp[0], '\n'); if (!z) z = s + b.n;
            if (c->n++ < x->per) { int ln = 1; for (const char *q = s; q < a; q++) ln += *q == '\n'; au_fmt(&c->hits, "    %s:%d: ", rel, ln); au_mask(&c->hits, a, (size_t)(z - a)); au_put(&c->hits, '\n'); }
            at = (long)(z - s) + 1;
        }
    }
    au_free(&b);
}
static void au_scan_dir(AuScanCtx *x, const char *dir, int depth) {
    static const char *const SKIP[] = { "node_modules", "vendor", "dist", "build", "target", "out", "__pycache__", "venv", "third_party", "coverage", NULL };
    DIR *d = depth < 24 ? opendir(dir) : NULL; if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        if (x->files >= 4000 || au_clock() - x->t0 > 20) { x->cut = 1; break; }
        if (e->d_name[0] == '.' && strncmp(e->d_name, ".env", 4)) continue;
        int skip = 0; for (int i = 0; SKIP[i]; i++) skip |= !strcmp(SKIP[i], e->d_name);
        const char *dot = strrchr(e->d_name, '.'); static const char *const EX[] = { ".md", ".txt", ".lock", ".svg", ".map", ".css", ".csv", ".po", ".snap", NULL }; for (int i = 0; dot && EX[i]; i++) skip |= !strcmp(EX[i], dot);
        char p[4200]; struct stat st; if (skip || strstr(e->d_name, ".min.") || (size_t)snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= sizeof p || lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) au_scan_dir(x, p, depth + 1); else if (S_ISREG(st.st_mode)) au_scan_file(x, p);
    }
    closedir(d);
}
static void au_review(AuCat *c, int only, const char *path, AuB *o) {
    char base[4200], err[1300]; struct stat st;
    if (!agent_read_access(path, 1, base, sizeof base, err, sizeof err) || stat(base, &st) != 0) { au_fmt(o, "error: cannot read %.200s", path); return; }
    AuScan *v = calloc(48 * 40, sizeof *v); AuScanCtx x = { v, 0, only >= 0 ? 8 : 2, 0, 0, base, au_clock() }; if (!v) die("sem memoria");
    for (int i = 0; i < c->n; i++) if (only < 0 || i == only) for (int k = 0; k < c->t[i].n; k++) {
        char *l = c->t[i].line[k], *r = strncmp(l, "check: ", 7) ? NULL : au_check_rx(l), e[200]; if (!r) continue;
        Rx *re = rx_compile(r, strlen(r), RX_I, e, sizeof e); if (!re || re->ngroups > 64) { if (re) rx_free(re); continue; }
        v[x.n].re = re; v[x.n].topic = i; v[x.n++].text = l + 7;
    }
    if (S_ISDIR(st.st_mode)) au_scan_dir(&x, base, 0); else au_scan_file(&x, base);
    int last = -1, hit = 0;
    au_fmt(o, "Review of %s: %d files. Each line is a place to read, not a confirmed bug; a check without places is not proof that it is fine.\n", path, x.files);
    for (int i = 0; i < x.n; i++) if (v[i].n) {
        if (v[i].topic != last) au_fmt(o, "\n[%s] %s\n", c->t[v[i].topic].id, c->t[v[i].topic].name);
        last = v[i].topic; hit++; au_fmt(o, "- %.*s (%d)\n%s", (int)(strstr(v[i].text, " ~ ") - v[i].text), v[i].text, v[i].n, (char *)v[i].hits.p);
    }
    au_fmt(o, "\n%d checks, %d with places.%s\n", x.n, hit, x.cut ? " STOPPED at the file or time limit: review a subfolder." : "");
    if (only < 0) au_str(o, "For all places of one topic and its steps, pass query = the topic id.\n");
    for (int i = 0; i < x.n; i++) { rx_free(v[i].re); au_free(&v[i].hits); }
    free(v);
}
static void au_topic(const AuTopic *t, const char *lang, AuB *o) {
    static const struct { const char *k, *title; } S[] = { { "use: ", "Use for" }, { "avoid: ", "Avoid" }, { "do: ", "Steps" }, { "check: ", "Review: what usually goes wrong" } };
    au_fmt(o, "# %s [%s]\n", t->name, t->id);
    for (int k = 0; k < 4; k++) { int first = 1; for (int i = 0; i < t->n; i++) if (!strncmp(t->line[i], S[k].k, strlen(S[k].k))) { char *l = t->line[i] + strlen(S[k].k), *r = k == 3 ? strstr(l, " ~ ") : NULL; if (first) au_fmt(o, "\n%s:\n", S[k].title); first = 0; au_fmt(o, "- %.*s\n", r ? (int)(r - l) : (int)strlen(l), l); } }
    const char *want = !lang || !*lang ? NULL : !strncasecmp(lang, "py", 2) ? "py/" : !strncasecmp(lang, "js", 2) || !strncasecmp(lang, "ja", 2) || !strncasecmp(lang, "ty", 2) || !strncasecmp(lang, "ts", 2) || !strncasecmp(lang, "no", 2) ? "js/" : "?"; int given = 0;
    for (const char *p = t->code; p && *p && !given;) {
        const size_t l = strcspn(p, " "); if (!want || !strncmp(p, want, strlen(want))) {
            char f[4500]; AuErr e; AuB b = {0}; snprintf(f, sizeof f, "%s/%.*s", au_ref_dir(), (int)l, p); given = 1;
            if (au_file(&b, f, 1 << 18, 1, e)) { char *m = strstr((char *)b.p, "--- tests ---"); if (m) { while (m > (char *)b.p && m[-1] != '\n') m--; *m = 0; } au_fmt(o, "\nTested reference code (%.*s, standard library only):\n%s", (int)l, p, (char *)b.p); }
            au_free(&b);
        }
        p += l; while (*p == ' ') p++;
    }
    if (!given) au_fmt(o, "\nNo reference code %s: %s\n", t->code ? "in this language" : "for this topic", t->code ? t->code : "use a maintained library of the platform and follow the steps above.");
}
static void au_out(AuB *o, char *out, size_t cap) { size_t n = o->n < cap ? o->n : cap - 1; while (n && n < o->n && (o->p[n] & 0xc0) == 0x80) n--; if (o->p) memcpy(out, o->p, n); out[n] = 0; au_free(o); }
static void ct_authref(const char *js, const char *end, char *out, size_t cap) {
    if (au_off()) { snprintf(out, cap, "error: AuthRef is off (KATANA_AUTH=0)"); return; }
    char *q = ct_str(js, end, "query"), *lang = ct_str(js, end, "language"), *path = ct_str(js, end, "path"), f[600]; AuErr err = ""; AuB o = {0}; AuCat *c = malloc(sizeof *c); if (!c) die("sem memoria");
    if (!au_cat_load(c, err)) { snprintf(out, cap, "%s", err); goto end; }
    int best = -1, bs = 0, alt[4], na = 0, as[4]; au_fold(f, sizeof f, q ? q : "");
    if (f[1]) for (int i = 0; i < c->n; i++) { const int s = au_score(&c->t[i], f); if (s > bs) bs = s, best = i; }
    if (best >= 0) for (int i = 0; i < c->n && na < 4; i++) { const int s = au_score(&c->t[i], f); if (i != best && s >= 6 && s * 3 >= bs) { as[na] = s; alt[na++] = i; } }
    (void)as;
    if (path && *path && (best >= 0 || !f[1])) au_review(c, best, path, &o);
    else if (best < 0) { if (f[1]) au_fmt(&o, "NOT FOUND: \"%s\". ", q); au_str(&o, "Topics (query = id):\n"); for (int i = 0; i < c->n; i++) au_fmt(&o, "- %s: %s%s%s%s\n", c->t[i].id, c->t[i].name, c->t[i].code ? " [" : "", c->t[i].code ? c->t[i].code : "", c->t[i].code ? "]" : ""); }
    else { if (na) { au_str(&o, "Related topics:"); for (int i = 0; i < na; i++) au_fmt(&o, "%s %s", i ? "," : "", c->t[alt[i]].id); au_str(&o, "\n\n"); } au_topic(&c->t[best], lang, &o); }
    au_out(&o, out, cap);
end: au_free(&c->text); free(c); free(q); free(lang); free(path);
}
/* ---- AuthCheck ---- */
static int au_keys(const char *file, AuKey *k, int max, int hmac, char *err) {      /* JWK, JWKS, certificado PEM ou (hmac) segredo cru */
    AuB b = {0}; int n = 0; if (!au_file(&b, file, 1 << 20, 0, err)) return 0;
    const char *s = (char *)b.p; while (isspace((unsigned char)*s)) s++;
    if (*s == '{') { AuJ *j = au_jparse(s, strlen(s), err); if (j) n = au_jwks(j, k, max, err); au_jfree(j); }
    else if (strstr(s, "-----BEGIN CERTIFICATE")) { AuCert c; AuB d = {0}; if (au_pem(s, &c, &d, 1, err)) { k[0] = c.key; n = c.key.kty != 0; if (!n) au_fail(err, "key type of the certificate not supported"); } au_free(&d); }
    else if (hmac) { size_t l = strlen(s); while (l && (s[l - 1] == '\n' || s[l - 1] == '\r')) l--; memset(&k[0], 0, sizeof *k); n = au_key_oct(&k[0], s, l, err); }
    else au_fail(err, "key_file is not a JWK, a JWKS or a PEM certificate");
    if (!n && !err[0]) au_fail(err, "no usable key in key_file");
    au_free(&b); return n;
}
static void au_when(AuB *o, const AuJ *p, const char *k) { const AuJ *v = au_jget(p, k); if (!v || v->t != AJ_NUM) return; const time_t t = (time_t)v->i; struct tm m; char b[40]; if (gmtime_r(&t, &m) && strftime(b, sizeof b, "%Y-%m-%d %H:%M:%SZ", &m)) au_fmt(o, "%s: %s%s\n", k, b, !strcmp(k, "exp") && t <= time(NULL) ? " (expired)" : ""); }
static int au_kv(char *s, const char **kv, int max) {      /* "a=1 b=2" -> pares; fim com NULL */
    int n = 0; for (char *p = s ? strtok(s, " \t\n,;") : NULL; p && n + 2 < max; p = strtok(NULL, " \t\n,;")) { char *e = strchr(p, '='); if (!e || e == p) return 0; *e = 0; kv[n++] = p; kv[n++] = e + 1; }
    kv[n] = NULL; return 1;
}
static void au_c_jwt(const char *in, const char *kf, const char *iss, const char *aud, const char *nonce, AuB *o) {
    AuErr e = ""; AuTok t; AuKey k[16]; int n = 0; if (!au_tok_open(&t, in, strlen(in), e)) { au_fmt(o, "error: %s\n", e); return; }
    au_fmt(o, "header: %s\n", (char *)t.hb.p); if (t.pb.p && (t.pay = au_jparse((char *)t.pb.p, t.pb.n, e))) { au_fmt(o, "payload: %s\n", (char *)t.pb.p); au_when(o, t.pay, "iat"); au_when(o, t.pay, "nbf"); au_when(o, t.pay, "exp"); } else au_fmt(o, "payload is not usable: %s\n", e);
    const int alg = t.alg; au_tok_free(&t);
    if (!alg) { au_str(o, "RESULT: REFUSED, this algorithm is never accepted (none, or unknown)\n"); return; }
    if (!kf) { au_str(o, "RESULT: NOT VERIFIED (only decoded; anyone can write this). Pass key_file, issuer and audience to verify.\n"); return; }
    e[0] = 0; if (!(n = au_keys(kf, k, 16, alg <= AU_HS512, e))) { au_fmt(o, "error: %s\n", e); return; }
    const AuJwtPol w = { ~0u, iss, aud, NULL, 30, 0, 0 }; int ok = au_jwt_verify(&t, in, strlen(in), k, n, &w, (int64_t)time(NULL), e);
    if (ok) { const char *g = au_jgets(t.pay, "nonce"); if (nonce && (!g || !au_eqs(nonce, g))) ok = au_fail(e, "nonce does not match"); au_tok_free(&t); }
    if (!ok) au_fmt(o, "RESULT: REFUSED, %s\n", e); else au_fmt(o, "RESULT: VALID signature and times%s%s%s\n", iss ? ", issuer" : "; issuer NOT checked", aud ? ", audience" : "; audience NOT checked", nonce ? ", nonce" : "");
    for (int i = 0; i < n; i++) au_key_free(&k[i]);
}
static char *au_qget(const char *url, const char *key, int *count) {      /* parametro da consulta, decodificado; *count diz quantas vezes aparece */
    const char *p = strchr(url, '?'); const size_t kl = strlen(key); char *r = NULL; *count = 0;
    for (p = p ? p + 1 : NULL; p && *p && *p != '#';) {
        const size_t l = strcspn(p, "&#"); if (l > kl && !strncmp(p, key, kl) && p[kl] == '=' && !(*count)++) {
            r = malloc(l + 1); if (!r) die("sem memoria"); char *w = r; for (const char *s = p + kl + 1; s < p + l; s++) { unsigned v; if (*s == '%' && s + 2 < p + l && sscanf(s + 1, "%2x", &v) == 1) { *w++ = (char)v; s += 2; } else *w++ = *s == '+' ? ' ' : *s; } *w = 0;
        }
        p += l; if (*p == '&') p++;
    }
    return r;
}
static void au_c_oauth(const char *u, AuB *o) {
    static const char *const K[] = { "response_type", "client_id", "redirect_uri", "scope", "state", "nonce", "code_challenge", "code_challenge_method", "request_uri", "response_mode" }; char *v[10]; int c[10], bad = 0;
#define AU_BAD(...) (bad++, au_str(o, "- "), au_fmt(o, __VA_ARGS__), au_put(o, '\n'))
    for (int i = 0; i < 10; i++) { v[i] = au_qget(u, K[i], &c[i]); if (c[i] > 1) AU_BAD("%s appears %d times: servers may read different ones", K[i], c[i]); }
    if (strncmp(u, "https://", 8)) AU_BAD("the authorization endpoint is not https");
    if (v[8]) au_str(o, "(request_uri present: the parameters were pushed (PAR) and are not all visible here)\n");
    else {
        if (!v[0] || strcmp(v[0], "code")) AU_BAD("response_type must be code (implicit and hybrid flows leak tokens)");
        if (!v[1]) AU_BAD("client_id missing");
        if (!v[2]) AU_BAD("redirect_uri missing"); else if (strncmp(v[2], "https://", 8) && strncmp(v[2], "http://127.0.0.1", 16) && strncmp(v[2], "http://[::1]", 12)) AU_BAD("redirect_uri is neither https nor a loopback address: %.120s", v[2]); else if (strchr(v[2], '#') || strchr(v[2], '*')) AU_BAD("redirect_uri has a fragment or a wildcard");
        if (!v[6]) AU_BAD("no PKCE code_challenge"); else { if (!v[7] || strcmp(v[7], "S256")) AU_BAD("code_challenge_method must be S256 (missing means plain)"); if (strlen(v[6]) != 43) AU_BAD("code_challenge is not a SHA-256 in base64url (43 characters)"); }
        if (!v[4]) AU_BAD("no state: login can be forced on the victim"); else if (strlen(v[4]) < 22) AU_BAD("state is short: use 32 random bytes");
        if (v[3] && strstr(v[3], "openid") && !v[5]) AU_BAD("OpenID Connect without nonce");
        if (v[9] && !strcmp(v[9], "fragment")) AU_BAD("response_mode fragment exposes the answer to scripts");
    }
#undef AU_BAD
    au_fmt(o, "RESULT: %d problems\n", bad); if (!bad) au_str(o, "The server must still compare redirect_uri by exact string, and the client must compare state and iss on return.\n");
    for (int i = 0; i < 10; i++) free(v[i]);
}
static void au_c_cert(const char *file, const char *roots, const char *host, const char *usage, AuB *o) {
    AuCert c[8], r[16]; AuB cb[8] = {{0}}, rb[16] = {{0}}, t = {0}; AuErr e = ""; int n = 0, nr = 0; const int64_t now = time(NULL);
    if (!au_file(&t, file, 1 << 20, 0, e) || !(n = au_pem((char *)t.p, c, cb, 8, e))) { au_fmt(o, "error: %s\n", e[0] ? e : "no PEM certificate in the file"); au_free(&t); return; }
    for (int i = 0; i < n; i++) {
        char b[2][24], s[300]; for (int k = 0; k < 2; k++) { const time_t x = (time_t)(k ? c[i].to : c[i].from); struct tm m; if (!gmtime_r(&x, &m) || !strftime(b[k], sizeof b[k], "%Y-%m-%d", &m)) strcpy(b[k], "?"); }
        au_fmt(o, "certificate %d: %s, %s to %s%s, key %s%s, signature %s\n", i + 1, c[i].ca == 1 ? "authority" : "leaf", b[0], b[1], now > c[i].to ? " (EXPIRED)" : now < c[i].from ? " (NOT YET VALID)" : "", c[i].key.kty == AU_KRSA ? "RSA " : c[i].key.crv == AU_P256 ? "P-256" : c[i].key.crv == AU_P384 ? "P-384" : "of another type", "", c[i].hash ? "SHA-2" : "unknown or weak (not verifiable here)");
        if (c[i].key.kty == AU_KRSA) au_fmt(o, "  RSA key of %zu bits\n", c[i].key.n.n * 8);
        int pos = 0, ty; while ((ty = au_san(&c[i], &pos, s, sizeof s))) au_fmt(o, "  name: %s\n", s);
        if (c[i].badcrit) au_str(o, "  has a critical extension this reader does not handle: refused\n");
    }
    if (!roots) au_str(o, "RESULT: NOT VERIFIED (only read). Pass roots to check the chain.\n");
    else {
        t.n = 0; e[0] = 0; const int cli = usage && !strcmp(usage, "client");
        if (!au_file(&t, roots, 4 << 20, 0, e) || !(nr = au_pem((char *)t.p, r, rb, 16, e))) au_fmt(o, "error: roots: %s\n", e[0] ? e : "no PEM certificate");
        else if (!au_chain(&c[0], c + 1, n - 1, r, nr, cli ? AU_EKU_CLIENT : AU_EKU_SERVER, now, e)) au_fmt(o, "RESULT: REFUSED, %s\n", e);
        else if (host && !au_host_ok(&c[0], host)) au_fmt(o, "RESULT: REFUSED, the certificate is not for %.200s\n", host);
        else au_fmt(o, "RESULT: VALID chain for %s use%s; revocation NOT checked\n", cli ? "client" : "server", host ? " and name" : "; name NOT checked");
    }
    for (int i = 0; i < n; i++) { au_cert_free(&c[i]); au_free(&cb[i]); }
    for (int i = 0; i < nr; i++) { au_cert_free(&r[i]); au_free(&rb[i]); }
    au_free(&t);
}
static void ct_authcheck(const char *js, const char *end, char *out, size_t cap) {
    if (au_off()) { snprintf(out, cap, "error: AuthCheck is off (KATANA_AUTH=0)"); return; }
    static const char *const K[] = { "action", "input", "key_file", "access_token_file", "issuer", "audience", "nonce", "method", "url", "roots", "host", "usage", "user", "do", "object", "with" };
    enum { A, IN, KF, AT, ISS, AUD, NON, MET, URL, ROOT, HOST, USE, USER, DO, OBJ, WITH, NA }; char *v[NA]; AuErr e = ""; AuB o = {0}, f = {0}; struct stat st;
    for (int i = 0; i < NA; i++) { v[i] = ct_str(js, end, K[i]); if (v[i] && !*v[i]) { free(v[i]); v[i] = NULL; } }
    const char *a = v[A] ? v[A] : "", *in = v[IN]; const int file_in = in && strlen(in) < 4096 && stat(in, &st) == 0 && S_ISREG(st.st_mode); const int64_t now = time(NULL); const char *kv[66] = { NULL };
#define NEED(x, what) if (!(x)) { au_fmt(&o, "error: %s needs %s", a, what); goto end; }
    if (v[WITH] && !au_kv(v[WITH], kv, 66)) { au_str(&o, "error: with must be name=value pairs separated by spaces"); goto end; }
    if (in && file_in && strcmp(a, "cert")) { if (!au_file(&f, in, 1 << 20, 0, e)) { au_str(&o, e); goto end; } if (strcmp(a, "policy")) while (f.n && isspace(f.p[f.n - 1])) f.p[--f.n] = 0; in = (char *)f.p; }
    if (!strcmp(a, "jwt")) { NEED(in, "input (the token)") au_c_jwt(in, v[KF], v[ISS], v[AUD], v[NON], &o); }
    else if (!strcmp(a, "pkce")) {
        if (!in) { au_rand_b64(&f, 32); in = (char *)f.p; au_fmt(&o, "code_verifier: %s\n", in); } else if (strlen(in) < 43 || strlen(in) > 128) { au_str(&o, "error: a verifier has 43 to 128 characters"); goto end; }
        au_str(&o, "code_challenge (S256): "); au_pkce(in, &o); au_put(&o, '\n');
    } else if (!strcmp(a, "oauth_request")) { NEED(in, "input (the authorization address)") au_c_oauth(in, &o); }
    else if (!strcmp(a, "totp")) {
        AuB s = {0}, k = {0}; NEED(in && v[KF], "input (the code) and key_file (base32 secret)") int ok = au_file(&s, v[KF], 4096, 0, e); while (ok && s.n && isspace(s.p[s.n - 1])) s.p[--s.n] = 0;
        if (!ok || !au_b32_dec(&k, (char *)s.p)) au_fmt(&o, "error: %s", ok ? "key_file is not base32" : e);
        else { const int64_t t = au_totp_check(AU_SHA1, k.p, k.n, in, 6, 30, 1, now, -1); if (t < 0) au_str(&o, "RESULT: REFUSED, wrong code for this moment (SHA-1, 6 digits, 30 s, one step of tolerance)"); else au_fmt(&o, "RESULT: VALID, step %lld (store it and refuse it next time)", (long long)t); if (k.n < 16) au_str(&o, "\nThe secret is shorter than 128 bits."); }
        au_free(&s); au_free(&k);
    } else if (!strcmp(a, "dpop")) {
        AuB t = {0}, jkt = {0}; NEED(in && v[MET] && v[URL], "input (the proof), method and url") int ok = !v[AT] || au_file(&t, v[AT], 1 << 16, 0, e); while (t.n && isspace(t.p[t.n - 1])) t.p[--t.n] = 0;
        ok = ok && au_dpop(in, v[MET], v[URL], v[AT] ? (char *)t.p : NULL, v[NON], 60, now, NULL, &jkt, e); if (ok) au_fmt(&o, "RESULT: VALID proof. Key thumbprint: %s (must equal cnf.jkt of the token). jti repetition NOT checked%s", (char *)jkt.p, v[AT] ? "" : "; ath NOT checked"); else au_fmt(&o, "RESULT: REFUSED, %s", e);
        au_free(&t); au_free(&jkt);
    } else if (!strcmp(a, "cert")) { NEED(in, "input (path of a PEM file)") au_c_cert(in, v[ROOT], v[HOST], v[USE], &o); }
    else if (!strcmp(a, "did")) {
        AuKey k; NEED(in, "input (the DID)") if (!strncmp(in, "did:web:", 8)) { au_str(&o, "document: "); if (!au_did_web(&o, in)) { o.n = 0; au_str(&o, "error: bad did:web"); } else au_str(&o, "\nFetch over HTTPS only, refuse private addresses, and require that its id equals the DID."); }
        else if (!au_did_key(&k, in, e)) au_fmt(&o, "error: %s", e); else { if (k.crv == AU_P256) au_jwk_put(&o, &k.q); else au_str(&o, "P-384 key, on the curve"); au_key_free(&k); }
    } else if (!strcmp(a, "sd_jwt")) {
        AuKey k[16]; NEED(in && v[KF] && v[ISS], "input, key_file and issuer") const int n = au_keys(v[KF], k, 16, 0, e); AuB c = {0};
        if ((v[AUD] != NULL) != (v[NON] != NULL)) au_str(&o, "error: audience and nonce go together (key binding)"); else if (!n || !au_sdjwt(in, k, n, v[ISS], v[AUD], v[NON], 300, now, &c, e)) au_fmt(&o, "RESULT: REFUSED, %s", e); else au_fmt(&o, "RESULT: VALID%s\nclaims: %s", v[NON] ? ", holder binding checked" : "; holder binding NOT checked (a copy would pass)", (char *)c.p);
        for (int i = 0; i < n; i++) au_key_free(&k[i]);
        au_free(&c);
    } else if (!strcmp(a, "macaroon")) {
        AuMac m; NEED(in, "input (the token)") if (!au_mac_get(&m, in, e)) { au_fmt(&o, "error: %s", e); goto end; }
        au_fmt(&o, "id: %s\nlocation: %s\n", m.id, m.loc ? m.loc : ""); for (int i = 0; i < m.n; i++) au_fmt(&o, "caveat: %s\n", m.cav[i]);
        AuB k = {0}; if (!v[KF]) au_str(&o, "RESULT: NOT VERIFIED (only read)"); else if (!au_file(&k, v[KF], 4096, 0, e)) au_str(&o, e); else { while (k.n && (k.p[k.n - 1] == '\n' || k.p[k.n - 1] == '\r')) k.p[--k.n] = 0; if (au_mac_verify(&m, k.p, k.n, kv, now, e)) au_str(&o, "RESULT: VALID for these attributes"); else au_fmt(&o, "RESULT: REFUSED, %s", e); }
        au_free(&k); au_mac_free(&m);
    } else if (!strcmp(a, "policy")) {
        AuPolicy p; NEED(in, "input (path of the policy file, or its text)") if (!au_pol_load(&p, in, e)) { au_fmt(&o, "error: %s", e); goto end; }
        if (v[USER] || v[DO] || v[OBJ]) { if (!v[USER] || !v[DO] || !v[OBJ]) au_str(&o, "error: a decision needs user, do and object"); else { const int r = au_pol_eval(&p, v[USER], v[DO], v[OBJ], kv, -1, e); au_fmt(&o, "RESULT: %s (%s)", r ? "ALLOW" : "DENY", e); } }
        else { const int b = au_pol_test(&p, &o); au_fmt(&o, "RESULT: %s", !p.nexp ? "the policy loads; it has no expect lines" : b ? "FAILED" : "PASSED"); }
        au_pol_free(&p);
    } else au_fmt(&o, "error: unknown action \"%.40s\"", a);
end:
#undef NEED
    au_out(&o, out, cap); au_free(&f); for (int i = 0; i < NA; i++) { if (v[i]) au_wipe(v[i], strlen(v[i])); free(v[i]); }
}
/* ---- katana auth ---- */
static int au_catalog_check(void) {      /* cada padrao compila e cada codigo citado existe */
    AuErr e = ""; AuCat *c = malloc(sizeof *c); if (!c || !au_cat_load(c, e)) { printf("%s\n", e); return 1; } int bad = 0, nrx = 0, nf = 0;
    for (int i = 0; i < c->n; i++) {
        AuTopic *t = &c->t[i]; int has[2] = { 0, 0 };
        for (int k = 0; k < t->n; k++) { has[0] |= !strncmp(t->line[k], "do: ", 4); if (strncmp(t->line[k], "check: ", 7)) continue; has[1] = 1; char *r = au_check_rx(t->line[k]), m[200]; Rx *re = r ? rx_compile(r, strlen(r), RX_I, m, sizeof m) : NULL; if (!re) { bad++; printf("%s: bad pattern: %s\n", t->id, t->line[k]); } else { nrx++; rx_free(re); } }
        if (!has[0] || !has[1]) { bad++; printf("%s: no steps or no checks\n", t->id); }
        for (const char *p = t->code; p && *p;) { const size_t l = strcspn(p, " "); char f[4500]; struct stat st; snprintf(f, sizeof f, "%s/%.*s", au_ref_dir(), (int)l, p); nf++; if (stat(f, &st) != 0) { bad++; printf("%s: missing %s\n", t->id, f); } p += l; while (*p == ' ') p++; }
    }
    printf("auth catalog: %d topics, %d patterns, %d code references, %d problems\n", c->n, nrx, nf, bad); au_free(&c->text); free(c); return bad != 0;
}
static int auth_main(int argc, char **argv) {
    static char out[262144]; const char *s = argc ? argv[0] : ""; AuB j = {0};
    if (!strcmp(s, "catalog")) return au_catalog_check();
    if (!strcmp(s, "ref") || (!strcmp(s, "review") && argc > 1)) {
        int i = 1; au_put(&j, '{'); if (s[2] == 'v') { au_str(&j, "\"path\":"); au_jesc(&j, argv[i++]); if (i < argc) au_put(&j, ','); }
        if (i < argc) { AuB q = {0}; for (; i < argc; i++) au_fmt(&q, "%s%s", q.n ? " " : "", argv[i]); au_str(&j, "\"query\":"); au_jesc(&j, (char *)q.p); au_free(&q); }
        au_put(&j, '}'); ct_authref((char *)j.p, (char *)j.p + j.n, out, sizeof out);
    } else if (!strcmp(s, "check") && argc == 2) ct_authcheck(argv[1], argv[1] + strlen(argv[1]), out, sizeof out);
    else if (!strcmp(s, "password") && argc >= 2) {      /* a senha vem da entrada padrao: argumento apareceria na lista de processos */
        char pw[1026]; AuErr e = ""; if (!fgets(pw, sizeof pw, stdin)) return 2;
        size_t n = strlen(pw); if (n && pw[n - 1] != '\n' && n == sizeof pw - 1) { fprintf(stderr, "password too long\n"); return 2; } while (n && (pw[n - 1] == '\n' || pw[n - 1] == '\r')) pw[--n] = 0;
        int rc = 1; if (!strcmp(argv[1], "hash")) { if (!au_pw_policy(pw, NULL, 0, NULL, e)) fprintf(stderr, "%s\n", e); else if (au_pw_hash(&j, pw)) { printf("%s\n", (char *)j.p); rc = 0; } }
        else if (!strcmp(argv[1], "verify") && argc == 3) { int re = 0; if (au_file(&j, argv[2], 4096, 1, e)) { while (j.n && isspace(j.p[j.n - 1])) j.p[--j.n] = 0; rc = !au_pw_verify((char *)j.p, pw, &re); } printf("%s%s\n", rc ? "wrong" : "ok", re ? " (hash with today's parameters again)" : ""); }
        au_wipe(pw, sizeof pw); au_free(&j); return rc;
    } else {
        fprintf(stderr, "katana auth ref [words]               topics, steps, checklist and reference code\n"
                        "katana auth review <path> [topic]     lines of a project that the checklists say to read\n"
                        "katana auth check '<json>'            the AuthCheck tool: {\"action\": \"jwt\", \"input\": ...}\n"
                        "katana auth password hash             password from standard input\n"
                        "katana auth password verify <file>    file with the stored record, password from standard input\n"
                        "katana auth catalog                   checks the catalog itself\n"); return 2;
    }
    printf("%s\n", out); au_free(&j); return !strncmp(out, "error:", 6) || strstr(out, "RESULT: REFUSED") || strstr(out, "RESULT: DENY") || strstr(out, "RESULT: FAILED") ? 1 : 0;
}
#endif
