/* ---------- audit/secrets.c: segredos no codigo ----------
 * Formatos conhecidos, credencial dentro de URL, chave privada com corpo, e nome = "valor" quando o valor parece mesmo um segredo. O achado mostra so o
 * comeco e o tamanho. Arquivo que a regra do indice chama de segredo (.env, *.pem) nao e lido: so se confere se o git o rastreia. */
static double sx_se_entropy(const char *s, size_t n) { int c[256] = {0}; double h = 0; for (size_t i = 0; i < n; i++) c[(unsigned char)s[i]]++; for (int i = 0; i < 256; i++) if (c[i]) { const double p = (double)c[i] / (double)n; h -= p * log2(p); } return h; }
static int sx_se_place(const char *s, size_t n) {      /* texto de exemplo, nao segredo */
    static const char *const P[] = {"example", "changeme", "change_me", "change-me", "your", "xxx", "placeholder", "dummy", "sample", "todo", "insert", "replace", "redacted", "fake", "mock", "***", "...", "${", "{{", "<", "%s", "%(", "process.env", "getenv", "env.", "none", "null", "undefined", "secret", "password", "passwd", "senha", "default", "test", "foobar", "abc123", "123456", "abcdef", "localhost", NULL};
    for (int i = 0; P[i]; i++) if (sx_cistr(s, n, P[i])) return 1;
    int same = 1; for (size_t i = 1; i < n; i++) if (s[i] != s[0]) same = 0;
    return same;
}
static void sx_se_rep(int fi, int line, int conf, const char *name, size_t nl, const char *v, size_t vl, const char *kind) {
    const char *w = nl ? sx_note("`%.*s` holds %s: %.4s... (%d characters)", (int)(nl < 50 ? nl : 50), name, kind, vl > 12 ? v : "****", (int)vl) : sx_note("%s: %.4s... (%d characters)", kind, vl > 12 ? v : "****", (int)vl);
    SxFind *r = sx_report(SR_SECRET, fi, line, -1, conf, w); if (r) sx_steps(r, sx_trace(0, fi, line, r->what));
}
static size_t sx_se_run(const char *s, const char *e, const char *extra) { size_t n = 0; while (s + n < e && (isalnum((unsigned char)s[n]) || (s[n] && strchr(extra, s[n])))) n++; return n; }
static int sx_ln(const char **p, const char *e, const char **l, size_t *n) { if (*p >= e) return 0; *l = *p; const char *q = memchr(*p, '\n', (size_t)(e - *p)); if (!q) q = e; *n = (size_t)(q - *p); *p = q + 1; return 1; }
static void sx_sec_file(int fi) {
    SxFile *f = &X->f[fi]; const char *p = f->text, *e = p + f->n, *l; size_t n; int ln = 0; const char *base = strrchr(f->rel, '/'); base = base ? base + 1 : f->rel;
    if (sx_ends(base, "package-lock.json") || sx_ends(base, ".lock") || sx_ends(base, "go.sum") || sx_ends(base, "pnpm-lock.yaml") || sx_ends(base, ".map") || sx_ends(base, ".min.js") || sx_ends(base, ".ipynb") || sx_ends(base, ".svg")) return;
    static const struct { const char *pre; int min, max; const char *kind; } K[] = {{"AKIA", 16, 16, "an AWS access key"}, {"ASIA", 16, 16, "an AWS temporary key"}, {"ghp_", 36, 40, "a GitHub token"}, {"gho_", 36, 40, "a GitHub token"}, {"ghs_", 36, 40, "a GitHub token"}, {"github_pat_", 60, 100, "a GitHub token"}, {"glpat-", 20, 30, "a GitLab token"}, {"xoxb-", 30, 90, "a Slack token"}, {"xoxp-", 30, 90, "a Slack token"},
        {"sk_live_", 20, 120, "a Stripe live key"}, {"rk_live_", 20, 120, "a Stripe live key"}, {"AIza", 35, 35, "a Google API key"}, {"npm_", 36, 36, "an npm token"}, {"SG.", 60, 70, "a SendGrid key"}, {"sk-ant-", 40, 140, "an API key"}, {"sk-proj-", 40, 200, "an API key"}, {"dop_v1_", 64, 64, "a DigitalOcean token"}, {"hf_", 34, 37, "a Hugging Face token"}, {"pypi-AgE", 60, 250, "a PyPI token"}, {"shpat_", 32, 32, "a Shopify token"}};
    const int cfg = f->lang == CL_YAML || f->lang == CL_TOML || f->lang == CL_PROPS || f->lang == CL_SH || f->lang == CL_DOCKER || f->lang == CL_TF; const int doc = f->lang == CL_MD || f->lang == CL_DOC;
    while (sx_ln(&p, e, &l, &n)) { ln++; if (n > 4000) continue;
        const char *le = l + n; int hit = 0;
        for (const char *q = l; q < le && !hit; q++) {
            if (q > l && (isalnum((unsigned char)q[-1]) || q[-1] == '_')) continue;
            for (size_t k = 0; k < sizeof K / sizeof *K; k++) { const size_t pl = strlen(K[k].pre); if (q + pl >= le || memcmp(q, K[k].pre, pl)) continue; const size_t r = sx_se_run(q + pl, le, K[k].pre[0] == 'A' ? (K[k].pre[1] == 'I' ? "-_" : "") : "-_."); if ((int)r < K[k].min || (int)r > K[k].max || sx_se_place(q, pl + r) || sx_se_entropy(q + pl, r) < 3.0) continue; sx_se_rep(fi, ln, 2, "", 0, q, pl + r, K[k].kind); hit = 1; break; }
            if (!hit && q + 3 < le && !memcmp(q, "-----BEGIN ", (size_t)(le - q < 11 ? le - q : 11))) { const char *z = sx_cistr(q, (size_t)(le - q), "PRIVATE KEY-----"); if (z) { z += 16; int nb = 0; const char *y = z; while (y < e && y - z < 40) { if (*y == '\\' && y + 1 < e) { y += 2; continue; } if (isalnum((unsigned char)*y) || *y == '+' || *y == '/') { nb++; y++; } else if (strchr("\n\r\"' +,", *y)) y++; else break; } if (nb >= 30) { sx_se_rep(fi, ln, 2, "", 0, "****", 4, "a private key"); hit = 1; } } }
            if (!hit && q + 3 < le && !memcmp(q, "://", 3)) {} }
        const char *u = l; while (!hit && (u = sx_cistr(u, (size_t)(le - u), "://"))) { u += 3; const char *at = u; while (at < le && !strchr("@/ \"'<>`", *at)) at++; const char *c = memchr(u, ':', (size_t)(at - u)); if (at < le && *at == '@' && c && at - c > 4 && !(at[1] == '$' || at[1] == '{') && !sx_se_place(c + 1, (size_t)(at - c - 1)) && !memchr(c, '$', (size_t)(at - c)) && !memchr(c, '{', (size_t)(at - c)) && !memchr(c, '%', (size_t)(at - c)) && !((at - c - 1) == (c - u) && !memcmp(u, c + 1, (size_t)(c - u))) && strncmp(at + 1, "localhost", 9) && strncmp(at + 1, "127.", 4) && strncmp(at + 1, "host", 4) && !sx_cistr(at, (size_t)(le - at), "example")) { sx_se_rep(fi, ln, doc ? 0 : 2, "", 0, c + 1, (size_t)(at - c - 1), "a password inside an address"); hit = 1; } }
        if (hit || doc) continue;
        /* nome = "valor" */
        for (const char *q = l; q < le; q++) if (*q == '=' || *q == ':') {
            if (q + 1 < le && (q[1] == '=' || q[1] == ':')) { q++; if (q[0] == '=' ) { q++; continue; } }
            const char *a = q; while (a > l && (a[-1] == ' ' || a[-1] == '"' || a[-1] == '\'' || a[-1] == ':' || a[-1] == ']')) a--; const char *ne = a; while (a > l && (isalnum((unsigned char)a[-1]) || a[-1] == '_' || a[-1] == '-')) a--; const size_t nl = (size_t)(ne - a); if (nl < 3 || nl > 60) continue;
            static const char *const N[] = {"password", "passwd", "secret", "api_key", "apikey", "api-key", "access_key", "accesskey", "auth_token", "authtoken", "private_key", "client_secret", "access_token", "senha", "encryption_key", "signing_key", "token", "pwd", NULL}; int ok = -1; for (int k = 0; N[k] && ok < 0; k++) if (sx_cistr(a, nl, N[k])) ok = k; if (ok < 0) continue;
            static const char *const NX[] = {"file", "path", "url", "name", "field", "_id", "env", "header", "type", "prefix", "label", "regex", "pattern", "placeholder", "hash", "hint", "message", "error", "title", "text", "tokenizer", "tokens", "public", "column", "param", "rule", "policy", "length", "min", "max", NULL}; int bad = 0; for (int k = 0; NX[k]; k++) if (sx_cistr(a, nl, NX[k])) bad = 1; if (bad) continue;
            const char *v = q + 1; while (v < le && *v == ' ') v++;
            const char *ve; if (v < le && (*v == '"' || *v == '\'')) { const char qc = *v++; ve = v; while (ve < le && *ve != qc) ve++; if (ve >= le) continue; } else if (cfg) { ve = v; while (ve < le && !isspace((unsigned char)*ve) && *ve != '#' && *ve != ',') ve++; } else continue;
            const size_t vl = (size_t)(ve - v); if (vl < 8 || vl > 300 || sx_se_place(v, vl)) continue;
            int dg = 0, up = 0, lo = 0, sy = 0, sp = 0; for (const char *z = v; z < ve; z++) { if (isdigit((unsigned char)*z)) dg++; else if (isupper((unsigned char)*z)) up++; else if (islower((unsigned char)*z)) lo++; else if (isspace((unsigned char)*z) || strchr("()[]{}$;,", *z)) sp++; else sy++; }
            if (sp || *v == '/' || *v == '.' || *v == '@' || sx_cistr(v, vl, "://") || sx_cistr(v, vl, "::") || sx_cistr(v, vl, "/etc")) continue;
            const double h = sx_se_entropy(v, vl); const int pw = ok <= 1 || ok == 13 || ok == 17; const int kinds = (dg > 0) + (up > 0) + (lo > 0) + (sy > 0);
            if (pw ? !(dg && kinds >= 2) : !(vl >= 16 && dg >= 2 && kinds >= 2 && h >= 3.2)) continue;
            if (nl == vl && !strncasecmp(a, v, nl)) continue;
            sx_se_rep(fi, ln, h >= 3.3 && vl >= 12 ? 2 : 1, a, nl, v, vl, pw ? "a password" : "a secret"); break; }
    }
}
/* nomes rastreados pelo git, lidos direto do indice (sem chamar o git, que pode rodar comandos configurados no repositorio) */
static void sx_sec_git(void) {
    char p[4300]; snprintf(p, sizeof p, "%s/.git/index", X->root); FILE *f = fopen(p, "rb"); if (!f) return;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET); if (n < 12 || n > 200000000) { fclose(f); return; }
    unsigned char *b = (unsigned char *)malloc((size_t)n + 1); const size_t r = fread(b, 1, (size_t)n, f); fclose(f); b[r] = 0;
    #define BE(q) ((uint32_t)(q)[0] << 24 | (uint32_t)(q)[1] << 16 | (uint32_t)(q)[2] << 8 | (q)[3])
    if (!memcmp(b, "DIRC", 4) && (BE(b + 4) == 2 || BE(b + 4) == 3)) { const uint32_t c = BE(b + 8); size_t o = 12; for (uint32_t i = 0; i < c && o + 62 < r; i++) { const unsigned fl = (unsigned)b[o + 60] << 8 | b[o + 61]; const size_t h = 62 + ((fl & 0x4000) ? 2 : 0); const char *nm = (const char *)b + o + h; const size_t l = strnlen(nm, r - o - h);
            const char *why = ign_secret_name(nm); if (why && !sx_ends(nm, ".npmrc") && !sx_ends(nm, ".tfvars") && !sx_cistr(nm, l, "test") && !sx_cistr(nm, l, "example") && !sx_cistr(nm, l, "fixture") && !sx_ends(nm, ".pub.pem") && !sx_ends(nm, ".md")) {
                int fi = -1; for (int k = 0; k < X->nf; k++) if (!strcmp(X->f[k].rel, nm)) fi = k;
                if (fi < 0) { SxFile *g = SX_PUSH(X->f, X->nf, X->cf); g->rel = strdup(nm); g->path = strdup(nm); g->text = strdup(""); g->scope = 1; g->lang = CL_UNKNOWN; fi = X->nf - 1; }
                sx_report(SR_SECFILE, fi, 1, -1, 1, sx_note("it matches %s and git tracks it", why)); }
            o += (h + l + 8) & ~(size_t)7; } }
    #undef BE
    free(b);
}
