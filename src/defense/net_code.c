/* ---------- defense/net_code.c: revisao de codigo contra falhas web e de rede ----------
 * As conferencias ficam em data/defense/net/code.txt (linguagens, padrao, o que descarta, conserto). Login, sessao, token e permissao NAO estao
 * aqui: sao as listas de data/coder/auth (ferramenta AuthRef com path). Alem do padrao, uma passada simples segue no mesmo arquivo as variaveis que
 * receberam dado do pedido: um achado que usa uma delas sobe para "input reaches it". Acha lugares para ler; nao prova falha nem ausencia. */
typedef struct { char id[40], cwe[24], ext[160], text[200], fix[300]; int sev; Rx *re, *un, *wi; int n, sure, shown; AuB hits; } NdChk;
typedef struct { NdChk *v; int n, cap, files, cut, only; long long lines; Rx *src, *asg, *clean, *fn; const char *base; double t0; } NdCode;
static int nd_chk_load(NdCode *C, AuB *o) {
    char p[4400], e[160]; AuB b = {0}; snprintf(p, sizeof p, "%s/code.txt", nd_dir()); if (!nd_slurp(p, 1 << 20, &b)) { au_fmt(o, "error: cannot read %s (set KATANA_NETDEF_DIR)", p); return 0; }
    const char *q = (char *)b.p, *z = q + b.n, *l; size_t n; int ln = 0, ok = 1; NdChk *c = NULL;
    while (nd_line(&q, z, &l, &n) && ok) {
        ln++; if (!n || *l == '#') continue;
        const char *k = nd_find(l, n, ": "); if (!k) { ok = 0; break; } const char *v = k + 2; const int vl = (int)(l + n - v);
        #define ND_K(s) ((size_t)(k - l) == sizeof s - 1 && !memcmp(l, s, sizeof s - 1))
        if (ND_K("check")) { c = ND_PUSH(C->v, C->n, C->cap); snprintf(c->id, sizeof c->id, "%.*s", vl, v); c->sev = ND_MED; }
        else if (!c) ok = 0;
        else if (ND_K("cwe")) snprintf(c->cwe, sizeof c->cwe, "%.*s", vl, v); else if (ND_K("in")) snprintf(c->ext, sizeof c->ext, " %.*s ", vl, v); else if (ND_K("text")) snprintf(c->text, sizeof c->text, "%.*s", vl, v); else if (ND_K("fix")) snprintf(c->fix, sizeof c->fix, "%.*s", vl, v);
        else if (ND_K("severity")) { static const char *const S[] = { "info", "low", "medium", "high" }; c->sev = nd_word(v, (size_t)vl, S, 4); ok = c->sev >= 0; }
        else if (ND_K("find") || ND_K("unless") || ND_K("with-input")) { Rx *re = rx_compile(v, (size_t)vl, *l == 'u' ? RX_I : 0, e, sizeof e); if (!re || re->ngroups > 64) { au_fmt(o, "error: %s:%d: %s", p, ln, re ? "too many groups" : e); if (re) rx_free(re); au_free(&b); return 0; } if (*l == 'f') c->re = re; else if (*l == 'w') c->wi = re; else c->un = re; }
        else ok = 0;
    }
    au_free(&b); if (!ok) { au_fmt(o, "error: %s:%d: bad line", p, ln); return 0; }
    for (int i = 0; i < C->n; i++) if (!C->v[i].re || !C->v[i].ext[0] || !C->v[i].text[0]) { au_fmt(o, "error: %s: check %s needs in, find and text", p, C->v[i].id); return 0; }
    static const char SRC[] = "(?<!urllib\\.)\\breq(uest)?\\.(query|params|body|headers|cookies|args|form|values|json|files|GET|POST|COOKIES|META|url|path|get_json|query_params|data|FormValue|URL\\.Query|PathValue|getParameter|getHeader|QueryString)\\b|\\$_(GET|POST|REQUEST|COOKIE|SERVER|FILES)\\b|\\bparams\\[|\\b(ctx|c)\\.(query|param|params|request\\.body|Query|Param|PostForm)\\b|\\blocation\\.(hash|search|href)|\\bURLSearchParams|\\bevent\\.data\\b|\\b(Query|Path|Body|Form|Header)\\(|@(RequestParam|PathVariable|RequestBody|RequestHeader)|\\bgetParameter\\(|\\brecv(from)?\\(|\\bgetenv\\(\"QUERY_STRING";
    static const char ASG[] = "(?:^|[\\s({,;])(?:const|let|var|auto|final|my)?\\s*\\$?([A-Za-z_]\\w*)\\s*(?::\\s*[\\w<>\\[\\], ]+)?\\s*(?::=|\\.=|\\+=|=(?![=>~]))\\s*(.*)$";
    static const char CLN[] = "\\b(int|float|parseInt|Number|Integer\\.parseInt|atoi|strtol|uuid|UUID|intval|htmlspecialchars|htmlentities|escape(Html|HTML|Shell(Arg|Cmd))?|escapeshellarg|quote|shlex\\.quote|secure_filename|basename|DOMPurify\\.sanitize|encodeURIComponent|filepath\\.Base)\\s*\\(";
    static const char FN[] = "^\\s*(async\\s+)?(def|function|func|fn)\\s|^\\s*(public|private|protected)\\s.*\\(|\\b(app|router|server|api)\\.(get|post|put|delete|patch|use|all)\\s*\\(|^@(app|router|bp|blueprint)\\.";
    C->src = rx_compile(SRC, sizeof SRC - 1, 0, e, sizeof e); C->asg = rx_compile(ASG, sizeof ASG - 1, 0, e, sizeof e); C->clean = rx_compile(CLN, sizeof CLN - 1, 0, e, sizeof e); C->fn = rx_compile(FN, sizeof FN - 1, 0, e, sizeof e);
    if (!C->src || !C->asg || !C->clean || !C->fn) { au_fmt(o, "error: internal pattern: %s", e); return 0; }
    return 1;
}
static int nd_uses(const char *s, size_t n, char (*t)[64], int nt, const char **w) {      /* a linha usa uma variavel marcada? */
    for (size_t i = 0; i < n;) { if (!isalpha((unsigned char)s[i]) && s[i] != '_') { i++; continue; } size_t k = i; while (k < n && (isalnum((unsigned char)s[k]) || s[k] == '_')) k++; if (!i || s[i - 1] != '.') for (int j = 0; j < nt; j++) if (strlen(t[j]) == k - i && !memcmp(t[j], s + i, k - i)) { *w = t[j]; return 1; } i = k; } return 0;
}
static int nd_ext_ok(const char *list, const char *file) {      /* " .py .js Dockerfile .github/workflows " */
    const char *b = strrchr(file, '/'); b = b ? b + 1 : file; const char *d = strrchr(b, '.');
    for (const char *p = list; *p;) { while (*p == ' ') p++; const size_t l = strcspn(p, " "); if (!l) break; if (memchr(p, '/', l)) { if (memmem(file, strlen(file), p, l)) return 1; } else if (*p == '.' ? (d && strlen(d) == l && !strncasecmp(d, p, l)) || (!strncmp(b, p, l) && (!b[l] || b[l] == '.')) : !strncasecmp(b, p, l)) return 1; p += l; } return 0;
}
static void nd_code_file(NdCode *C, const char *path) {
    int use[200], nu = 0; for (int i = 0; i < C->n && nu < 200; i++) if (nd_ext_ok(C->v[i].ext, path)) use[nu++] = i; if (!nu) return;
    AuB b = {0}; if (!nd_slurp(path, 1 << 20, &b) || (b.n && memchr(b.p, 0, b.n))) { au_free(&b); return; }
    C->files++; const char *p = (char *)b.p, *e = p + b.n, *l; size_t n; int ln = 0, nt = 0, blk = 0; char tn[64][64]; long sp[2 * 65]; const size_t bl = strlen(C->base); const char *rel = !strncmp(path, C->base, bl) && path[bl] == '/' ? path + bl + 1 : path;
    while (nd_line(&p, e, &l, &n)) {
        ln++; C->lines++; if (n > 4000) continue; size_t a = 0; while (a < n && isspace((unsigned char)l[a])) a++;
        if (blk) { if (nd_find(l, n, "*/")) blk = 0; continue; } if (n - a >= 2 && !memcmp(l + a, "/*", 2)) { blk = !nd_find(l + a, n - a, "*/"); continue; }
        if (a == n || (l[a] == '#' && strncmp(l + a, "#include", 8)) || (n - a > 1 && !memcmp(l + a, "//", 2)) || (l[a] == '*' && n - a > 1 && l[a + 1] == ' ')) continue;
        if (rx_search(C->fn, l, (long)n, 0, sp) == 1) nt = 0;      /* funcao nova: as marcas da anterior nao valem */
        const char *w = NULL; const int direct = rx_search(C->src, l, (long)n, 0, sp) == 1, tainted = direct || nd_uses(l, n, tn, nt, &w);
        for (int k = 0; k < nu; k++) {
            NdChk *c = &C->v[use[k]]; long s2[2 * 65]; if ((rx_search(c->re, l, (long)n, 0, s2) != 1 && !(c->wi && tainted && rx_search(c->wi, l, (long)n, 0, s2) == 1)) || (c->un && rx_search(c->un, l, (long)n, 0, sp) == 1)) continue;
            const int cl = rx_search(C->clean, l, (long)n, 0, sp) == 1, in = tainted && !cl; c->n++; c->sure += in;
            if (c->shown < (in ? 12 : 5)) { c->shown++; char s[200]; snprintf(s, sizeof s, "%s", nd_clean(l + a, n - a, 150));
                if (!strcmp(c->id, "hardcoded-secret")) { size_t w0 = (size_t)s2[0], w1 = w0; while (w1 < n && (isalnum((unsigned char)l[w1]) || l[w1] == '_')) w1++; const int named = w1 < n && strchr("=:\"' ", l[w1]) && !isupper((unsigned char)l[w0 + (w1 - w0 > 3 ? 3 : 0)]); snprintf(s, sizeof s, "%.*s (value hidden)", named ? (int)(w1 - w0 > 40 ? 40 : w1 - w0) : 4, l + w0); }      /* o valor nunca vai para a conversa */
                au_fmt(&c->hits, "    %s:%d%s%s%s%s: %s\n", rel, ln, in ? " [input reaches it" : "", in && !direct ? " through " : "", in && !direct ? w : "", in ? "]" : "", s); }
        }
        long g[2 * 65]; memset(g, -1, sizeof g); if (rx_search(C->asg, l, (long)n, 0, g) == 1 && g[2] >= 0) {
            char id[64]; snprintf(id, sizeof id, "%.*s", (int)(g[3] - g[2]), l + g[2]); int at = -1; for (int j = 0; j < nt; j++) if (!strcmp(tn[j], id)) at = j;
            const char *w2; const char *rh = g[4] >= 0 ? l + g[4] : l; const size_t rn = g[4] >= 0 ? (size_t)(g[5] - g[4]) : 0; const int mark = (rx_search(C->src, rh, (long)rn, 0, sp) == 1 || nd_uses(rh, rn, tn, nt, &w2)) && rx_search(C->clean, rh, (long)rn, 0, sp) != 1;
            if (mark && at < 0 && nt < 64) snprintf(tn[nt++], 64, "%s", id); else if (!mark && at >= 0) { memcpy(tn[at], tn[nt - 1], 64); nt--; }
        }
    }
    au_free(&b);
}
static void nd_code_dir(NdCode *C, const char *dir, int depth) {
    static const char *const SKIP[] = { "node_modules", "vendor", "dist", "build", "target", "out", "__pycache__", "venv", "third_party", "coverage", "site-packages", NULL };
    struct dirent **de; const int c = depth < 24 ? scandir(dir, &de, NULL, alphasort) : -1; if (c < 0) return;
    for (int i = 0; i < c; i++) {
        const char *nm = de[i]->d_name; int skip = !strcmp(nm, ".") || !strcmp(nm, "..") || strstr(nm, ".min.") || (nm[0] == '.' && strncmp(nm, ".env", 4) && strcmp(nm, ".github") && strcmp(nm, ".gitlab-ci.yml")); for (int k = 0; SKIP[k]; k++) skip |= !strcmp(SKIP[k], nm);
        if (C->files >= 6000 || nd_cpu() - C->t0 > 40) { C->cut = 1; skip = 1; }
        char p[4300]; struct stat st; if (!skip && (size_t)snprintf(p, sizeof p, "%s/%s", dir, nm) < sizeof p && !lstat(p, &st)) { if (S_ISDIR(st.st_mode)) nd_code_dir(C, p, depth + 1); else if (S_ISREG(st.st_mode)) nd_code_file(C, p); }
        free(de[i]);
    }
    free(de);
}
static void nd_op_code(const char *path, const char *query, AuB *o) {
    NdCode C; memset(&C, 0, sizeof C); struct stat st; if (stat(path, &st)) { au_fmt(o, "error: cannot read %s", path); return; }
    if (nd_chk_load(&C, o)) {
        if (query && *query) { int k = 0; for (int i = 0; i < C.n; i++) { if (nd_has_ci(C.v[i].id, strlen(C.v[i].id), query) || nd_has_ci(C.v[i].cwe, strlen(C.v[i].cwe), query)) k++; else C.v[i].ext[0] = 0; } if (!k) { au_fmt(o, "error: no check named \"%s\". Checks:", query); for (int i = 0; i < C.n; i++) au_fmt(o, " %s", C.v[i].id); goto end; } }
        C.base = path; C.t0 = nd_cpu(); if (S_ISDIR(st.st_mode)) nd_code_dir(&C, path, 0); else nd_code_file(&C, path);
        int hit = 0, sure = 0; for (int i = 0; i < C.n; i++) { hit += C.v[i].n > 0; sure += C.v[i].sure; }
        au_fmt(o, "Review of %s: %d files, %lld lines, %d checks, %d with places, %d place(s) where data from the request reaches the call in the same function.\nEach line is a place to read, not a confirmed flaw; no places is not proof that the code is fine.\n", path, C.files, C.lines, C.n, hit, sure);
        for (int pass = 0; pass < 2; pass++) for (int s = ND_HIGH; s >= 0; s--) for (int i = 0; i < C.n; i++) { NdChk *c = &C.v[i]; if (!c->n || c->sev != s || (c->sure > 0) == pass) continue; au_fmt(o, "\n[%s%s] %s (%s, %s): %d place(s)\n%s", g_nd_sev[s], c->sure ? ", input reaches it" : "", c->text, c->id, c->cwe, c->n, (char *)c->hits.p); au_fmt(o, "  do: %s\n", c->fix); }
        au_str(o, "\nLogin, sessions, tokens and permissions are not in this review: call AuthRef with path = the same folder.\n"); if (C.cut) au_str(o, "STOPPED at the file or time limit: review a subfolder.\n");
    }
end: for (int i = 0; i < C.n; i++) { if (C.v[i].re) rx_free(C.v[i].re); if (C.v[i].un) rx_free(C.v[i].un); if (C.v[i].wi) rx_free(C.v[i].wi); au_free(&C.v[i].hits); }
    free(C.v); if (C.src) rx_free(C.src); if (C.asg) rx_free(C.asg); if (C.clean) rx_free(C.clean); if (C.fn) rx_free(C.fn);
}
