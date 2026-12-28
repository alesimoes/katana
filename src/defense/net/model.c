/* ---------- defense/net/model.c: modelagem de ameacas (STRIDE) e catalogo de ataques ----------
 * Entrada: pecas e fluxos em JSON. Cada regra olha tipo, zona, dado e protecao declarada e gera a ameaca com nota (chance x dano), conserto e como conferir.
 * O que nao foi declarado vira pergunta, nao suposicao. O catalogo (data/defense/net/attacks.txt) explica por sinais e defesa, sem passo de ataque. */
typedef struct { char name[60], type[24], zone[24], data[200], ctl[400]; int seen; } NdPart;
typedef struct { char from[60], to[60], proto[40], auth[40], data[200], ctl[400]; int enc, a, b; } NdFlowM;
typedef struct { char cat, what[300]; const char *fix, *check; int score; } NdThreat;
typedef struct { NdPart p[60]; int np; NdFlowM f[120]; int nf; NdThreat *t; int nt, ct; AuB ask; } NdModel;
static int nd_arr(const char **p, const char *e, const char **vs, const char **ve) { while (*p < e && (isspace((unsigned char)**p) || **p == ',' || **p == '[')) ++*p; if (*p >= e || **p == ']') return 0; const char *z = ct_skip(*p, e); if (!z) return 0; *vs = *p; *ve = z; *p = z; return 1; }
static void nd_field(const char *s, const char *e, const char *k, char *o, size_t cap) {      /* texto, numero ou lista de textos (juntada com espaco) */
    const char *a, *b; o[0] = 0; if (!ct_find(s, e, k, &a, &b)) return;
    if (*a == '[') { const char *p = a, *x, *y; size_t n = 0; while (nd_arr(&p, b, &x, &y) && n + 1 < cap) { if (*x == '"' && y - x >= 2) x++, y--; n += (size_t)snprintf(o + n, cap - n, "%s%.*s", n ? " " : "", (int)(y - x), x); } }
    else { if (*a == '"' && b - a >= 2) a++, b--; snprintf(o, cap, "%.*s", (int)(b - a), a); }
}
static int nd_any(const char *s, const char *list) { for (const char *p = list; *p;) { const size_t l = strcspn(p, "|"); char w[40]; snprintf(w, sizeof w, "%.*s", (int)l, p); if (nd_has_ci(s, strlen(s), w)) return 1; p += l + (p[l] == '|'); } return 0; }
#define ND_SENS "personal|pessoa|credential|senha|password|payment|pagamento|health|saude|secret|segredo|token|key|card|financ|cpf"
static void nd_threat(NdModel *M, char cat, int score, const char *fix, const char *check, const char *fmt, ...) __attribute__((format(printf, 6, 7)));
static void nd_threat(NdModel *M, char cat, int score, const char *fix, const char *check, const char *fmt, ...) { NdThreat *t = ND_PUSH(M->t, M->nt, M->ct); va_list a; va_start(a, fmt); vsnprintf(t->what, sizeof t->what, fmt, a); va_end(a); t->cat = cat; t->score = score > 25 ? 25 : score < 1 ? 1 : score; t->fix = fix; t->check = check; }
static int nd_zone(const char *z) { return nd_any(z, "internet|public|user|cliente|external|terceiro|third") ? 0 : nd_any(z, "dmz|edge|borda|office") ? 1 : 2; }
static int nd_thr_cmp(const void *a, const void *b) { return ((const NdThreat *)b)->score - ((const NdThreat *)a)->score; }
static const char ND_TEMPLATE[] =
    "Threat model: pass input with the parts and flows of the system. Example:\n"
    "{\"op\":\"model\",\"input\":{\"name\":\"shop\",\n"
    " \"parts\":[{\"name\":\"browser\",\"type\":\"browser\",\"zone\":\"internet\"},{\"name\":\"api\",\"type\":\"api\",\"zone\":\"dmz\",\"controls\":[\"rate limit\",\"input validation\"]},\n"
    "          {\"name\":\"db\",\"type\":\"database\",\"zone\":\"internal\",\"data\":[\"personal\",\"credentials\"],\"controls\":[\"backup\"]}],\n"
    " \"flows\":[{\"from\":\"browser\",\"to\":\"api\",\"protocol\":\"https\",\"auth\":\"session cookie\",\"data\":[\"credentials\"]},{\"from\":\"api\",\"to\":\"db\",\"protocol\":\"postgres\",\"auth\":\"password\"}]}}\n"
    "type: browser mobile web api worker database cache queue storage external admin device llm. zone: internet dmz internal. controls (free words): rate limit, input validation, output escaping, csp, csrf token, "
    "mfa, audit log, backup, encryption at rest, authorization, least privilege, waf, signature, sandbox, network policy, monitoring. auth none is a valid answer. Read the code first and describe what exists, not what should exist.\n";
static void nd_op_model(const char *js, const char *end, AuB *o) {
    const char *a, *b, *x, *y, *p; if (!js || !(p = ct_obj(js, end)) || !ct_find(p, end, "parts", &a, &b)) { au_str(o, ND_TEMPLATE); return; }
    NdModel *M = calloc(1, sizeof *M); if (!M) die("sem memoria"); char nm[100], t[8]; nd_field(p, end, "name", nm, sizeof nm); const char *q = a;
    while (M->np < 60 && nd_arr(&q, b, &x, &y)) if (*x == '{') { NdPart *c = &M->p[M->np++]; nd_field(x, y, "name", c->name, sizeof c->name); nd_field(x, y, "type", c->type, sizeof c->type); nd_field(x, y, "zone", c->zone, sizeof c->zone); nd_field(x, y, "data", c->data, sizeof c->data); nd_field(x, y, "controls", c->ctl, sizeof c->ctl); }
    if (ct_find(p, end, "flows", &a, &b)) for (q = a; M->nf < 120 && nd_arr(&q, b, &x, &y);) if (*x == '{') { NdFlowM *f = &M->f[M->nf++]; nd_field(x, y, "from", f->from, sizeof f->from); nd_field(x, y, "to", f->to, sizeof f->to); nd_field(x, y, "protocol", f->proto, sizeof f->proto); nd_field(x, y, "auth", f->auth, sizeof f->auth); nd_field(x, y, "data", f->data, sizeof f->data); nd_field(x, y, "controls", f->ctl, sizeof f->ctl); nd_field(x, y, "encrypted", t, sizeof t); f->enc = t[0] ? *t == 't' || *t == '1' : -1; f->a = f->b = -1; for (int i = 0; i < M->np; i++) { if (!strcasecmp(M->p[i].name, f->from)) f->a = i; if (!strcasecmp(M->p[i].name, f->to)) f->b = i; } }
    if (!M->np) { au_str(o, "error: parts is empty.\n"); au_str(o, ND_TEMPLATE); goto end; }
    for (int i = 0; i < M->nf; i++) { NdFlowM *f = &M->f[i]; if (f->a < 0 || f->b < 0) { au_fmt(o, "error: the flow %s -> %s names a part that is not in parts\n", f->from, f->to); goto end; } M->p[f->a].seen = M->p[f->b].seen = 1; }
    for (int i = 0; i < M->nf; i++) {
        NdFlowM *f = &M->f[i]; NdPart *A = &M->p[f->a], *B = &M->p[f->b]; const int za = nd_zone(A->zone), zb = nd_zone(B->zone), cross = za != zb, far = za == 0 && zb > 0, sens = nd_any(f->data, ND_SENS) || nd_any(B->data, ND_SENS);
        const int plain = nd_any(f->proto, "http|ftp|telnet|smtp|mqtt|ldap|tcp|udp|ws") && !nd_any(f->proto, "https|ftps|sftp|smtps|mqtts|ldaps|wss|tls"), enc = f->enc >= 0 ? f->enc : nd_any(f->proto, "https|tls|wss|ssh|sftp|mqtts|ldaps") ? 1 : plain ? 0 : -1; const char *ctl = f->ctl; char all[820]; snprintf(all, sizeof all, "%s %s", f->ctl, B->ctl); (void)ctl;
        #define ND_FL "%s -> %s: "
        if (!enc) nd_threat(M, 'I', (cross ? 4 : 2) * (sens || (f->auth[0] && !nd_any(f->auth, "none|nenhum")) ? 5 : 3), "TLS 1.2 or newer with the certificate checked; for a site, HSTS.", "op=pcap on a capture of a test: nothing readable; op=site for the headers.", ND_FL "%s has no encryption; who is on the path reads and changes the data", A->name, B->name, f->proto);
        else if (enc < 0) au_fmt(&M->ask, "- Is the connection %s -> %s (%s) encrypted?\n", A->name, B->name, f->proto[0] ? f->proto : "protocol not given");
        if (!f->auth[0]) au_fmt(&M->ask, "- How does %s know who is calling in %s -> %s?\n", B->name, A->name, B->name);
        else if (nd_any(f->auth, "none|nenhum")) nd_threat(M, 'S', (far ? 5 : cross ? 4 : 3) * (sens ? 5 : 3), "Authenticate the caller: passkey or session for people, mTLS or short-lived signed tokens for services (AuthRef).", "Call it without a credential: the answer must be 401.", ND_FL "no authentication; anyone who reaches %s can pose as %s", A->name, B->name, B->name, A->name);
        else {
            if (far && nd_any(f->auth, "password|senha|basic|session") && !nd_any(all, "mfa|2fa|passkey|webauthn")) nd_threat(M, 'S', sens ? 16 : 12, "Second factor or passkeys, limit per account and address, refusal of leaked passwords.", "op=log on the login log: failures in a row must be cut.", ND_FL "guessed or leaked passwords", A->name, B->name);
            if (nd_any(f->auth, "cookie|session") && !nd_any(all, "csrf|samesite")) nd_threat(M, 'S', 9, "SameSite=Lax, a token per session in changes, origin check (AuthRef csrf).", "Send the form from another origin: it must be refused.", ND_FL "another site makes the browser act in the user's name (CSRF)", A->name, B->name);
            if (nd_any(f->auth, "api key|apikey|static|shared")) nd_threat(M, 'S', cross ? 12 : 8, "Short-lived tokens, one per client, with a way to revoke (AuthRef api-key).", "Look for the key in the repository, in logs and in the app's package (op=code, check hardcoded-secret).", ND_FL "a fixed key leaks and is valid for ever", A->name, B->name);
        }
        if (cross && za < zb) {
            if (!nd_any(all, "validation|validacao|schema|sanitiz")) nd_threat(M, 'T', (far ? 4 : 3) * 4, "Check every field against a schema on the server: type, size, range, allowed list.", "op=code on the project: places where input reaches a dangerous call.", ND_FL "input crosses into a more trusted zone without declared validation (injection)", A->name, B->name);
            if (far && !nd_any(all, "rate|limit|waf|cdn")) nd_threat(M, 'D', 12, "Limits per account and address, maximum size and time, cache, and a provider that absorbs volume.", "A load test on your own test environment.", ND_FL "too many or too heavy requests stop %s", A->name, B->name, B->name);
            if (!nd_any(all, "authoriz|autoriz|rbac|permission|least|acl")) nd_threat(M, 'E', sens ? 15 : 10, "Decide on the server, per object, denied by default (AuthRef policy).", "With user A's session ask for user B's object: it must be 403 or 404.", ND_FL "a normal user reaches data or functions of others", A->name, B->name);
        }
        if (far && !nd_any(all, "audit|log|monitor")) nd_threat(M, 'R', 8, "A record of who did what, when and from where, sent to another machine, without secrets.", "Do an action and find it in the log.", ND_FL "an action cannot be traced to its author", A->name, B->name);
        if (nd_any(B->type, "external") && !nd_any(f->auth, "none") && sens) nd_threat(M, 'I', 12, "Send only the needed fields; contract; keys that can be revoked.", "List the fields that go out.", ND_FL "sensitive data goes to a third party", A->name, B->name);
        if (nd_any(A->type, "external") && !nd_any(all, "signature|assinatura|hmac|mtls")) nd_threat(M, 'S', 12, "Check the signature over the raw body and the time of the message (AuthRef api-key, webhooks).", "Send an unsigned message: it must be refused.", ND_FL "messages forged in the name of the third party", A->name, B->name);
    }
    for (int i = 0; i < M->np; i++) {
        NdPart *c = &M->p[i]; const int z = nd_zone(c->zone), sens = nd_any(c->data, ND_SENS); if (!c->zone[0]) au_fmt(&M->ask, "- In which zone is %s (internet, dmz, internal)?\n", c->name); if (!c->seen) au_fmt(&M->ask, "- %s has no flow: who talks to it?\n", c->name);
        if (nd_any(c->type, "database|storage|cache|bucket")) {
            if (z < 2) nd_threat(M, 'I', 20, "Move it to the internal network, only the application's address allowed.", "op=host check=ports on the machine; look at the cloud rules.", "%s: data store in an exposed zone", c->name);
            if (!nd_any(c->ctl, "encrypt|cript|cifr")) nd_threat(M, 'I', sens ? 12 : 6, "Encryption at rest with the key in another place; passwords only as hashes.", "Open a copy of the disk or of the backup: the data must not be readable.", "%s: a copied disk or backup gives the data away", c->name);
            if (!nd_any(c->ctl, "backup|copia")) nd_threat(M, 'D', 15, "Daily copies, one of them out of reach of the system's own credentials, and a restore test.", "Restore into an empty machine and time it.", "%s: loss or ransom of the data without a copy", c->name);
            if (!nd_any(c->ctl, "least|privil|role")) nd_threat(M, 'E', sens ? 12 : 8, "One account per service with only the rights it uses; migrations with another account.", "List the rights of the application's account.", "%s: the application's account can do everything", c->name);
        }
        if (nd_any(c->type, "web|browser") && z && !nd_any(c->ctl, "escap|csp")) nd_threat(M, 'T', 12, "Escaping by the template and a Content-Security-Policy with nonces.", "op=site for the header, op=code check=xss.", "%s: script injected in the page (XSS)", c->name);
        if (nd_any(c->type, "admin")) { if (!nd_any(c->ctl, "mfa|passkey|vpn")) nd_threat(M, 'E', 20, "Passkey or second factor, access only by the private network, short sessions.", "Try to open it from outside.", "%s: one stolen password gives control of everything", c->name); }
        if (nd_any(c->type, "worker|queue") && !nd_any(c->ctl, "signature|valid|schema")) nd_threat(M, 'T', 9, "Validate each message, limit retries, separate queue for failures.", "Put a malformed message in the test queue.", "%s: a forged or malformed message is processed", c->name);
        if (nd_any(c->type, "mobile|browser|device")) nd_threat(M, 'T', 9, "No secret and no decision in the client: repeat every check on the server.", "Change the request by hand and see the server refuse it.", "%s: the client is changed by whoever owns it", c->name);
        if (nd_any(c->type, "device") && !nd_any(c->ctl, "signature|assinatura")) nd_threat(M, 'T', 12, "Signed updates, one identity per device, no default password.", "Try an unsigned update.", "%s: false update or cloned device", c->name);
        if (nd_any(c->type, "llm|agent")) { nd_threat(M, 'E', 16, "The text it reads is data: minimum rights, list of actions, confirmation for what leaves the machine.", "Put an instruction in a document it reads and see that nothing happens.", "%s: an instruction hidden in content makes it act (prompt injection)", c->name); nd_threat(M, 'I', 12, "Keep other users' data and keys out of the context.", "Ask it for them.", "%s: reveals what is in its context", c->name); }
        if (nd_any(c->type, "api|web|worker")) nd_threat(M, 'T', 10, "Fixed versions with hashes, automatic update of dependencies, few of them.", "List the dependencies and their open advisories.", "%s: a dependency with a flaw or taken over (supply chain)", c->name);
        if (nd_any(c->type, "api|worker|llm") && !nd_any(c->ctl, "network policy|egress|saida")) nd_threat(M, 'I', 8, "Allow outgoing connections only to the needed destinations; block the cloud metadata address.", "From the service, try to reach an address that is not on the list.", "%s: once taken, it reaches the internal network and sends data out", c->name);
    }
    qsort(M->t, (size_t)M->nt, sizeof *M->t, nd_thr_cmp); static const struct { char c; const char *n; } N[] = { { 'S', "Spoofing" }, { 'T', "Tampering" }, { 'R', "Repudiation" }, { 'I', "Information disclosure" }, { 'D', "Denial of service" }, { 'E', "Elevation of privilege" } };
    au_fmt(o, "# Threat model%s%s\n%d parts, %d flows, %d threats. Score = chance x damage (1 to 25) by fixed rules over what was declared: adjust it with what you know.\n\nTrust boundaries crossed:\n", nm[0] ? ": " : "", nm, M->np, M->nf, M->nt); int c = 0; for (int i = 0; i < M->nf; i++) { NdFlowM *f = &M->f[i]; if (nd_zone(M->p[f->a].zone) != nd_zone(M->p[f->b].zone)) { c++; au_fmt(o, "- %s (%s) -> %s (%s), %s\n", f->from, M->p[f->a].zone, f->to, M->p[f->b].zone, f->proto[0] ? f->proto : "?"); } } if (!c) au_str(o, "- none declared\n");
    for (int i = 0; i < M->nt; i++) { const char *k = ""; for (int j = 0; j < 6; j++) if (N[j].c == M->t[i].cat) k = N[j].n; au_fmt(o, "\n%d. [%d, %s] %s\n   do: %s\n   check: %s\n", i + 1, M->t[i].score, k, M->t[i].what, M->t[i].fix, M->t[i].check); }
    if (M->ask.n) au_fmt(o, "\nMissing information (answer and run again):\n%s", (char *)M->ask.p);
end: au_free(&M->ask); free(M->t); free(M);
}
/* ---- catalogo de ataques: "attack id" e linhas "chave: texto" ---- */
static void nd_op_attack(const char *query, AuB *o) {
    char p[4400]; AuB b = {0}; snprintf(p, sizeof p, "%s/attacks.txt", nd_dir()); if (!nd_slurp(p, 1 << 20, &b)) { au_fmt(o, "error: cannot read %s (set KATANA_NETDEF_DIR)", p); return; }
    char *s = (char *)b.p, q[300]; au_fold(q, sizeof q, query ? query : ""); int bs = 0; char *best = NULL; AuB list = {0}; char *alt[4]; int na = 0;
    for (int pass = 0; pass < 2; pass++) for (char *a = strncmp(s, "attack ", 7) ? strstr(s, "\nattack ") : s - 1; a; a = strstr(a + 1, "\nattack ")) {
        a++; char id[60], nm[160] = "", w[900] = "", f[960]; snprintf(id, sizeof id, "%.*s", (int)strcspn(a + 7, "\n"), a + 7); char *z = strstr(a, "\nattack "); const size_t n = z ? (size_t)(z - a) : strlen(a); char *k = memmem(a, n, "\nname: ", 7); if (k) snprintf(nm, sizeof nm, "%.*s", (int)strcspn(k + 7, "\n"), k + 7); k = memmem(a, n, "\nwords: ", 8); if (k) snprintf(w, sizeof w, "%.*s", (int)strcspn(k + 8, "\n"), k + 8);
        int sc = 0; if (q[1]) { char all[1200]; au_fold(f, sizeof f, id); if (!strcmp(f, q)) sc = 1000; else if (strstr(q, f)) sc += 15; snprintf(all, sizeof all, "%s,%s,%s", id, nm, w); for (const char *e = all; *e;) { const size_t l = strcspn(e, ","); char t[200]; snprintf(t, sizeof t, "%.*s", (int)l, e); au_fold(f, sizeof f, t); if (f[1] && strstr(q, f)) sc += 8 + (int)strlen(f) / 4; else for (const char *g = q + 1; *g;) { const size_t gl = strcspn(g, " "); if (gl > 2 && gl < 60 && !strstr(" com que dos das uma por the and for ataque attack rede network para uma ", (snprintf(t, sizeof t, " %.*s ", (int)gl, g), t))) { snprintf(t, sizeof t, " %.*s ", (int)gl, g); if (strstr(f, t)) sc += 3; } g += gl; if (*g) g++; } e += l; if (*e) e++; } }
        if (!pass) { au_fmt(&list, "- %s: %s\n", id, nm); if (sc > bs) { bs = sc; best = a; } } else if (a != best && sc * 2 >= bs && sc >= 8 && na < 4) alt[na++] = a;
    }
    if (!best) { if (q[1]) au_fmt(o, "NOT FOUND: \"%s\". ", nd_cs(query, 80)); au_fmt(o, "Attacks (query = id or words):\n%s", (char *)list.p); }
    else {
        static const char *const K[][2] = { { "name", "" }, { "words", NULL }, { "class", "Class" }, { "what", "What it is" }, { "signs", "Signs" }, { "detect", "Find it with" }, { "defend", "Prevent" }, { "respond", "If it is happening" }, { "limits", "Careful" } }; const char *e = strstr(best, "\nattack "), *q2 = best, *l; if (!e) e = best + strlen(best); size_t n; char last[12] = "";
        nd_line(&q2, e, &l, &n); while (nd_line(&q2, e, &l, &n)) { if (!n || *l == '#') continue; for (int i = 0; i < 9; i++) { const size_t kl = strlen(K[i][0]); if (n > kl + 2 && !strncmp(l, K[i][0], kl) && l[kl] == ':') { if (!K[i][1]) break; if (!i) { au_fmt(o, "# %.*s\n", (int)(n - kl - 2), l + kl + 2); break; } if (strcmp(last, K[i][0])) au_fmt(o, "\n%s:\n", K[i][1]); snprintf(last, sizeof last, "%s", K[i][0]); au_fmt(o, "- %.*s\n", (int)(n - kl - 2), l + kl + 2); break; } } }
        if (na) { au_str(o, "\nRelated:"); for (int i = 0; i < na; i++) au_fmt(o, "%s %.*s", i ? "," : "", (int)strcspn(alt[i] + 7, "\n"), alt[i] + 7); au_str(o, "\n"); }
    }
    au_free(&b); au_free(&list);
}
