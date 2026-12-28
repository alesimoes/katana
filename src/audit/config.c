/* ---------- audit/config.c: uso inseguro de bibliotecas, configuracao, shell e pipelines ---------- */
static int sx_pwname(const char *s, size_t n) { return sx_cistr(s, n, "passw") || sx_cistr(s, n, "senha") || (n >= 3 && sx_cistr(s, n, "pwd")) ; }
static int a_haspw(const SxW *w, int a, int b) { for (int i = a; i < b; i++) if (TT(i)->t == T_ID && sx_pwname(TT(i)->s, TT(i)->n) && !sx_cistr(TT(i)->s, TT(i)->n, "hash") && !t_op(w, i + 1, O1('('))) return 1; return 0; }
static void misuse_call(SxW *w, const char *nm, SxArgs *A, int line) {
    if (!X->report) return;
    const int L = w->L; const char *l = strrchr(nm, '.'); l = l ? l + 1 : nm;
    #define REP(rule, sev, conf, ...) do { SxFind *r_ = sx_report(rule, w->fi, line, sev, conf, sx_note(__VA_ARGS__)); if (r_) sx_steps(r_, sx_trace(0, w->fi, line, r_->what)); } while (0)
    /* senha com funcao de resumo rapida */
    const int fast = sx_inl("md5 sha1 sha256 sha512 md5sum hash MD5 SHA1 SHA256", l) && !sx_inl("bcrypt.hash argon2.hash password_hash ph.hash", nm) && strcmp(nm, "hash") && !sx_ends(nm, ".hash"), upd = (strstr(nm, "createHash") && sx_ends(nm, ".update")) || (sx_ends(nm, ".digest") && L == CL_JAVA) || (L == CL_GO && sx_inl("md5.Sum sha1.Sum sha256.Sum256 sha512.Sum512", nm));
    if (fast || upd || (L == CL_PHP && !strcmp(nm, "hash"))) for (int i = 0; i < A->n; i++) if (a_haspw(w, A->a[i], A->b[i])) { REP(SR_HASH, -1, 2, "`%.60s` of a password", nm); break; }
    /* cifras fracas */
    int weak = sx_inl("DES.new DES3.new ARC4.new ARC2.new des.NewCipher rc4.NewCipher des.NewTripleDESCipher EVP_des_cbc EVP_des_ecb EVP_rc4 EVP_aes_128_ecb EVP_aes_256_ecb EVP_aes_192_ecb DES_ecb_encrypt RC4 DES.Create RC2.Create TripleDES.Create", nm);
    if (sx_inl("AES.new", nm)) for (int j = A->n ? A->a[0] : 0; A->n && j < A->b[A->n - 1]; j++) if (t_is(w, j, "MODE_ECB")) weak = 1;
    if (sx_inl("getInstance createCipheriv createCipher createDecipheriv openssl_encrypt openssl_decrypt", l)) { const int i = strstr(l, "openssl") ? 1 : 0; if (A->n > i && TT(A->a[i])->t == T_STR) { const SxTok *t = TT(A->a[i]); if (sx_cistr(t->s, t->n, "ecb") || (sx_cistr(t->s, t->n, "des") == t->s) || sx_cistr(t->s, t->n, "rc4") || (t->n == 3 && !memcmp(t->s, "AES", 3) && !strncmp(nm, "Cipher", 6))) weak = 1; } }
    if (weak) REP(SR_CIPHER, -1, 2, "`%.60s` with a broken cipher or with ECB, which shows repeated blocks", nm);
    /* argumentos com nome */
    for (int i = 0; i < A->n; i++) {
        const int off = t_in(w, A->a[i], "False false"), on = t_in(w, A->a[i], "True true");
        if (A->kw[i] && !strcmp(A->kw[i], "verify") && off) { if (strstr(nm, "jwt")) REP(SR_JWT, -1, 2, "`%.60s` with verify=False", nm); else REP(SR_TLS, -1, 2, "`%.60s` with verify=False", nm); }
        if (A->kw[i] && !strcmp(A->kw[i], "debug") && on && sx_ends(nm, "app.run")) REP(SR_DEBUG, SV_HIGH, 2, "`%.60s` with debug=True opens a console that runs code", nm);
        if (A->kw[i] && !strcmp(A->kw[i], "check_hostname") && off) REP(SR_TLS, -1, 2, "check_hostname=False");
        if (A->kw[i] && !strcmp(A->kw[i], "resolve_entities") && on) REP(SR_XXE, -1, 2, "resolve_entities=True");
        if (A->kw[i] && !strcmp(A->kw[i], "autoescape") && off && strstr(nm, "Environment")) REP(SR_XSS, SV_MED, 1, "templates of this environment are not escaped (autoescape=False)");
        for (int j = A->a[i]; j + 2 < A->b[i]; j++) if (TT(j)->t == T_STR && TT(j)->n == 16 && !memcmp(TT(j)->s, "verify_signature", 16) && t_is(w, j + 2, "False")) REP(SR_JWT, -1, 2, "`%.60s` with verify_signature False", nm);
        if (strstr(nm, "jwt") || strstr(nm, "jws")) for (int j = A->a[i]; j + 1 < A->b[i]; j++) if (t_op(w, j, O1('[')) || t_op(w, j, O1(','))) if (TT(j + 1)->t == T_STR && TT(j + 1)->n == 4 && !strncasecmp(TT(j + 1)->s, "none", 4)) REP(SR_JWT, -1, 2, "`%.60s` accepts the algorithm none", nm);
    }
    if (sx_inl("ssl._create_unverified_context", nm)) REP(SR_TLS, -1, 2, "`%s`", nm);
    if (sx_inl("curl_easy_setopt curl_setopt", nm) && A->n > 2 && (t_is(w, A->a[1], "CURLOPT_SSL_VERIFYPEER") || t_is(w, A->a[1], "CURLOPT_SSL_VERIFYHOST")) && (t_in(w, A->a[2], "false FALSE") || c_int(w, A->a[2], A->b[2]) == 0)) REP(SR_TLS, -1, 2, "%.*s is turned off", (int)TT(A->a[1])->n, TT(A->a[1])->s);
    if (sx_inl("chmod fchmod os.chmod fs.chmod fs.chmodSync os.Chmod mkdir os.mkdir os.makedirs", nm)) for (int i = 1; i < A->n; i++) { const SxTok *t = TT(A->a[i]); if (t->t == T_NUM && t->n >= 3 && (t->s[0] == '0') && !strncmp(t->s + t->n - 3, nm[0] == 'm' || strstr(nm, "mkdir") ? "\1" : "777", 3)) REP(SR_PERM, -1, 2, "`%.60s` with mode 777", nm); else if (t->t == T_NUM && t->n >= 3 && t->s[0] == '0' && strstr(nm, "chmod") && !strncmp(t->s + t->n - 3, "666", 3)) REP(SR_PERM, -1, 2, "`%.60s` with mode 666", nm); }
    if ((sx_c(L) && sx_inl("mktemp tmpnam tempnam", nm)) || !strcmp(nm, "tempfile.mktemp")) REP(SR_TMPF, -1, 2, "`%s` returns a name, not an open file", nm);
    if (sx_js(L) && (!strcmp(nm, "cors") || !strcmp(l, "enableCors"))) { int any = 0, cred = 0; for (int i = 0; i < A->n; i++) for (int j = A->a[i]; j + 2 < A->b[i]; j++) { if (t_is(w, j, "origin") && t_op(w, j + 1, O1(':')) && (t_is(w, j + 2, "true") || (TT(j + 2)->t == T_STR && TT(j + 2)->n == 1 && TT(j + 2)->s[0] == '*'))) any = 1; if (t_is(w, j, "credentials") && t_is(w, j + 2, "true")) cred = 1; } if (any && cred) REP(SR_CORS, -1, 2, "any origin, with credentials"); }
    if (!strcmp(nm, "CORS") && L == CL_PY) { int cred = 0, org = 0; for (int i = 0; i < A->n; i++) if (A->kw[i]) { if (!strcmp(A->kw[i], "supports_credentials") && t_is(w, A->a[i], "True")) cred = 1; if (sx_inl("origins resources", A->kw[i]) && !(TT(A->a[i])->t == T_STR && TT(A->a[i])->s[0] == '*')) org = 1; } if (cred && !org) REP(SR_CORS, -1, 2, "any origin, with credentials"); }
    if (L == CL_JAVA && sx_inl("DocumentBuilderFactory.newInstance SAXParserFactory.newInstance XMLInputFactory.newInstance XMLInputFactory.newFactory SAXReader", nm) && !strstr(w->f->text, "disallow-doctype-decl") && !strstr(w->f->text, "external-general-entities") && !strstr(w->f->text, "SUPPORT_DTD") && !strstr(w->f->text, "ACCESS_EXTERNAL_DTD")) REP(SR_XXE, -1, 1, "`%.60s` without turning DTDs off", nm);
    for (int i = 0; i < A->n; i++) for (int j = A->a[i]; j < A->b[i]; j++) if (t_in(w, j, "LIBXML_NOENT XML_PARSE_NOENT")) REP(SR_XXE, -1, 2, "`%.60s` with %.*s", nm, (int)TT(j)->n, TT(j)->s);
}
/* o que se ve sem fluxo: percorre os tokens do arquivo uma vez */
static void misuse_file(int fi) {
    SxFile *f = &X->f[fi]; SxW W; memset(&W, 0, sizeof W); SxW *w = &W; w->f = f; w->fi = fi; w->L = f->lang; w->fnx = -1; const int L = f->lang;
    const char *base = strrchr(f->rel, '/'); base = base ? base + 1 : f->rel;
    const int mrand = L == CL_GO && strstr(f->text, "\"math/rand") != NULL && !strstr(f->text, "\"crypto/rand\""); int acao = 0, acac = 0, line;
    for (int i = 0; i + 2 < f->nt; i++) { const SxTok *t = TT(i); line = t->line;
        if (t->t == T_STR && t->n == 27 && !strncasecmp(t->s, "Access-Control-Allow-Origin", 27)) { for (int j = i + 1; j < i + 10 && j < f->nt && !t_op(w, j, O1(';')); j++) if (t_is(w, j, "origin") || (TT(j)->t == T_STR && TT(j)->n == 6 && !strncasecmp(TT(j)->s, "origin", 6))) acao = line; }
        if (t->t == T_STR && t->n == 32 && !strncasecmp(t->s, "Access-Control-Allow-Credentials", 32)) acac = line;
        if (t->t != T_ID) continue;
        const int asg = t_op(w, i + 1, O1('=')) || t_op(w, i + 1, O1(':')); const int v = i + 2;
        if (asg && t_is(w, i, "rejectUnauthorized") && t_is(w, v, "false")) REP(SR_TLS, -1, 2, "rejectUnauthorized: false");
        if (asg && t_is(w, i, "InsecureSkipVerify") && t_is(w, v, "true")) REP(SR_TLS, -1, 2, "InsecureSkipVerify: true");
        if (t_is(w, i, "NODE_TLS_REJECT_UNAUTHORIZED") && t_op(w, i + 1, O1('=')) && TT(v)->s[0] == '0') REP(SR_TLS, -1, 2, "NODE_TLS_REJECT_UNAUTHORIZED = 0");
        if (asg && t_is(w, i, "verify_mode") && t_is(w, v, "ssl") && t_is(w, v + 2, "CERT_NONE")) REP(SR_TLS, -1, 2, "verify_mode = CERT_NONE");
        if (L == CL_CS && t_in(w, i, "ServerCertificateValidationCallback ServerCertificateCustomValidationCallback")) for (int j = i; j < i + 24 && j + 1 < f->nt && !t_op(w, j, O1(';')); j++) if (t_op(w, j, O2('=', '>')) && t_is(w, j + 1, "true")) REP(SR_TLS, -1, 2, "the validation callback accepts everything");
        if (L == CL_JAVA && t_in(w, i, "checkServerTrusted") && t_op(w, i + 1, O1('('))) { int c = t_close(w, i + 1, f->nt) + 1; while (c < f->nt && !t_op(w, c, O1('{')) && !t_op(w, c, O1(';'))) c++; if (t_op(w, c, O1('{')) && t_close(w, c, f->nt) == c + 1) REP(SR_TLS, -1, 2, "checkServerTrusted is empty: every certificate is accepted"); }
        if (L == CL_JAVA && t_in(w, i, "NoopHostnameVerifier ALLOW_ALL_HOSTNAME_VERIFIER") && !t_is(w, 0, "import")) REP(SR_TLS, -1, 1, "host names are not checked");
        if (L == CL_PY && t_is(w, i, "DEBUG") && t_op(w, i + 1, O1('=')) && t_is(w, v, "True") && !strncmp(base, "settings", 8)) REP(SR_DEBUG, -1, 1, "DEBUG = True in %.60s", base);
        /* valor secreto de gerador previsivel */
        int rnd = 0; if (sx_js(L)) rnd = t_is(w, i, "Math") && t_is(w, v, "random"); else if (L == CL_PY) rnd = t_is(w, i, "random") && t_op(w, i + 1, O1('.')) && t_in(w, v, "random randint choice choices randrange getrandbits sample uniform"); else if (L == CL_PHP) rnd = t_in(w, i, "rand mt_rand uniqid") && t_op(w, i + 1, O1('(')); else if (sx_c(L)) rnd = t_in(w, i, "rand random drand48") && t_op(w, i + 1, O1('(')); else if (L == CL_GO) rnd = mrand && t_is(w, i, "rand") && t_op(w, i + 1, O1('.')) && t_in(w, v, "Int Intn Int63 Read Uint64 Uint32 Perm Int31n"); else if (L == CL_JAVA || L == CL_CS) rnd = (t_is(w, i, "new") && t_is(w, i + 1, "Random")) || (t_is(w, i, "Math") && t_is(w, v, "random"));
        if (rnd) { int s = i; while (s > 0 && !t_op(w, s - 1, O1(';')) && !(t_op(w, s - 1, O1('{')) || t_op(w, s - 1, O1('}')))) s--;
            const char *hit = NULL; size_t hn = 0; static const char *const SN[] = {"token", "secret", "passw", "session", "otp", "csrf", "nonce", "salt", "apikey", "api_key", "resetcode", "reset_code", "senha", "verification", NULL};
            for (int j = s; j < i && !hit; j++) if (TT(j)->t == T_ID) for (int k = 0; SN[k]; k++) if (sx_cistr(TT(j)->s, TT(j)->n, SN[k]) && !sx_cistr(TT(j)->s, TT(j)->n, "tokens_") && !sx_cistr(TT(j)->s, TT(j)->n, "tokeniz") && !(k == 4 && (sx_cistr(TT(j)->s, TT(j)->n, "opt") || TT(j)->n > 9))) { hit = TT(j)->s; hn = TT(j)->n; }
            int fnhit = -1; if (!hit) for (int k = 0; k < X->nfn; k++) if (X->fn[k].file == fi && X->fn[k].b0 <= i && i < X->fn[k].b1) fnhit = k;
            if (fnhit >= 0) { const char *n = X->fn[fnhit].name; for (int k = 0; SN[k]; k++) if (sx_cistr(n, strlen(n), SN[k]) && !sx_cistr(n, strlen(n), "tokeniz") && k != 4 && (sx_cistr(n, strlen(n), "gen") || sx_cistr(n, strlen(n), "make") || sx_cistr(n, strlen(n), "create") || sx_cistr(n, strlen(n), "new") || sx_cistr(n, strlen(n), "random"))) { hit = n; hn = strlen(n); } }
            if (hit) REP(SR_RAND, -1, 2, "`%.*s` is made with a generator that can be predicted", (int)(hn < 60 ? hn : 60), hit); }
    }
    if (acao && acac) { line = acao; REP(SR_CORS, -1, 2, "the origin of the request is copied to the answer, with credentials"); }
}

/* ---- arquivos de configuracao, shell, pipelines: linha a linha ---- */
static int sx_ln(const char **p, const char *e, const char **l, size_t *n) { if (*p >= e) return 0; *l = *p; const char *q = memchr(*p, '\n', (size_t)(e - *p)); if (!q) q = e; *n = (size_t)(q - *p); *p = q + 1; return 1; }
static void conf_rep(int fi, int rule, int line, int sev, int conf, const char *what) { SxFind *r = sx_report(rule, fi, line, sev, conf, what); if (r) sx_steps(r, sx_trace(0, fi, line, r->what)); }
static int sh_code(const char *l, size_t n) { while (n && isspace((unsigned char)*l)) l++, n--; return n && *l != '#'; }
static void conf_file(int fi) {
    SxFile *f = &X->f[fi]; const char *base = strrchr(f->rel, '/'); base = base ? base + 1 : f->rel; const char *p = f->text, *e = p + f->n, *l; size_t n; int ln = 0;
    const int sh = f->lang == CL_SH, dock = f->lang == CL_DOCKER, yml = sx_ends(base, ".yml") || sx_ends(base, ".yaml"), wf = yml && strstr(f->rel, ".github/workflows") != NULL, tf = sx_ends(base, ".tf");
    if (!sh && !dock && !yml && !tf) return;
    const int prt = wf && strstr(f->text, "pull_request_target"); int runblk = -1, sens = 0, ingress = 0; const int setu = sh && (strstr(f->text, "set -u") || strstr(f->text, "set -eu") || strstr(f->text, "nounset"));
    while (sx_ln(&p, e, &l, &n)) { ln++; char s[1200]; snprintf(s, sizeof s, "%.*s", (int)(n < 1199 ? n : 1199), l); if (!sh_code(l, n)) continue;
        const char *run = strstr(s, "RUN "); const char *c, *q;
        if (sh || dock || wf) {
            if ((c = strstr(s, "curl ")) || (c = strstr(s, "wget "))) { q = strchr(c, '|'); if (q && q[1] != '|') { q++; while (*q == ' ') q++; if (!strncmp(q, "sudo ", 5)) q += 5; if ((!strncmp(q, "sh", 2) || !strncmp(q, "bash", 4)) && (!isalnum((unsigned char)q[*q == 'b' ? 4 : 2]))) { const int plain = strstr(c, "http://") != NULL; conf_rep(fi, SR_DEPSRC, ln, plain ? SV_HIGH : SV_LOW, plain ? 2 : 1, plain ? "a script fetched without TLS is run" : "a script from the network is run without checking it"); } }
                if (!strncmp(c, "curl", 4) && (strstr(c, " -k ") || strstr(c, " --insecure"))) conf_rep(fi, SR_TLS, ln, -1, 2, "curl -k accepts any certificate");
                if (!strncmp(c, "wget", 4) && strstr(c, "--no-check-certificate")) conf_rep(fi, SR_TLS, ln, -1, 2, "wget accepts any certificate"); }
            if (strstr(s, "pip install") && (strstr(s, "--index-url http://") || strstr(s, "-i http://") || strstr(s, "--trusted-host"))) conf_rep(fi, SR_DEPSRC, ln, -1, 2, "packages come over a channel that is not verified");
            if ((c = strstr(s, "chmod ")) && (c == s || !isalnum((unsigned char)c[-1])) && (strstr(c, " 777 ") || strstr(c, " 0777 ") || strstr(c, " a+rwx "))) conf_rep(fi, SR_PERM, ln, -1, 2, "chmod 777");
        }
        (void)run;
        if (sh) {
            const char *b = s; while (isspace((unsigned char)*b)) b++;
            if ((c = strstr(b, "eval ")) && (c == b || strchr(" ;&|(", c[-1]))) { q = c + 5; const char *d = strchr(q, '$'); if (d && d[1] != '(' && d[1] != '\'') { const int arg = isdigit((unsigned char)d[1]) || d[1] == '@' || d[1] == '*' || !strncmp(d, "$QUERY_STRING", 13) || (d[1] == '{' && isdigit((unsigned char)d[2])); conf_rep(fi, SR_SHVAR, ln, arg ? SV_HIGH : SV_MED, arg ? 2 : 0, "eval runs the content of a variable as commands"); } }
            if (((c = strstr(b, "sh -c \"")) || (c = strstr(b, "bash -c \""))) && (q = strchr(c, '$')) && (isdigit((unsigned char)q[1]) || q[1] == '@' || q[1] == '*')) conf_rep(fi, SR_SHVAR, ln, -1, 2, "an argument of the script is pasted into sh -c");
            if ((c = strstr(b, "rm -")) && (c == b || strchr(" ;&|(", c[-1])) && strchr(c, 'r')) { q = strchr(c, '$'); if (q) { const int br = q[1] == '{'; const char *nm = q + 1 + br; size_t k = 0; while (isalnum((unsigned char)nm[k]) || nm[k] == '_') k++; const char *z = nm + k; const int guard = br && *z == ':'; if (br && *z == '}') z++; if (*z == '"') z++; char as[80]; snprintf(as, sizeof as, "%.*s=", (int)(k < 60 ? k : 60), nm);
                    if (k && *z == '/' && !guard && !setu && (!z[1] || z[1] == '*' || z[1] == '"' || z[1] == ' ')) { const char *def = strstr(f->text, as); const int cst = def && def < l && def[k + 1] && !strchr("$\"'`\n", def[k + 1]); const int cst2 = def && def < l && (def[k + 1] == '"' || def[k + 1] == '\'') && isgraph((unsigned char)def[k + 2]) && !strchr("$`\"'", def[k + 2]); if (!cst && !cst2) conf_rep(fi, SR_SHVAR, ln, SV_MED, 1, "if the variable is empty this deletes from the root folder"); } } }
        }
        if (dock && (c = strstr(s, "ADD http://"))) conf_rep(fi, SR_DEPSRC, ln, -1, 2, "ADD over http");
        if (yml || tf) {
            if ((c = strstr(s, "privileged")) && (strstr(c, ": true") || strstr(c, "= true"))) conf_rep(fi, SR_PRIV, ln, -1, 2, "privileged: true");
            if (strstr(s, "/var/run/docker.sock:")) conf_rep(fi, SR_PRIV, ln, -1, 2, "the docker socket is mounted: whoever controls the container controls the host");
        }
        if (tf) { if (strstr(s, "ingress")) { ingress = 1; sens = 0; } if (ingress && (c = strstr(s, "from_port"))) { while (*c && !isdigit((unsigned char)*c)) c++; const int pt = atoi(c); sens = pt == 22 || pt == 3389 || pt == 3306 || pt == 5432 || pt == 6379 || pt == 27017 || pt == 9200 || pt == 0; }
            if (ingress && sens && strstr(s, "cidr") && strstr(s, "0.0.0.0/0")) conf_rep(fi, SR_EXPOSED, ln, -1, 2, "an administration or database port is open to the internet"); if (strchr(s, '}')) ingress = strstr(s, "ingress") != NULL;
            if (strstr(s, "acl") && (strstr(s, "\"public-read\"") || strstr(s, "\"public-read-write\""))) conf_rep(fi, SR_EXPOSED, ln, -1, 2, "the bucket is public"); }
        if (wf) { int ind = 0; while (s[ind] == ' ') ind++; if (runblk >= 0 && ind <= runblk) runblk = -1; if ((c = strstr(s, "run:"))) runblk = ind;
            if (runblk >= 0) for (c = s; (c = strstr(c, "${{")); c += 3) { q = c + 3; while (*q == ' ') q++; static const char *const U[] = {"github.event.issue.title", "github.event.issue.body", "github.event.pull_request.title", "github.event.pull_request.body", "github.event.pull_request.head.ref", "github.event.pull_request.head.label", "github.event.comment.body", "github.event.review.body", "github.event.head_commit.message", "github.event.discussion.title", "github.event.discussion.body", "github.head_ref", NULL}; for (int k = 0; U[k]; k++) if (!strncmp(q, U[k], strlen(U[k]))) conf_rep(fi, SR_CI, ln, -1, 2, sx_note("%s is pasted into the script", U[k])); }
            if (prt && strstr(s, "ref:") && (strstr(s, "pull_request.head.") || strstr(s, "github.head_ref"))) conf_rep(fi, SR_CI, ln, SV_CRIT, 2, "pull_request_target checks out the code of the pull request, with the secrets of the repository"); }
    }
}
#undef REP
