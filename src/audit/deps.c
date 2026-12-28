/* ---------- audit/deps.c: versoes de dependencias com falha conhecida ----------
 * Lista curta, embutida e datada (ver docs/audit.md): so casos publicos e graves. Nada de rede; quem precisa de cobertura completa usa um banco
 * de vulnerabilidades. Versao fixa: confianca alta; faixa (^, ~, >=): media, porque o arquivo de trava pode resolver uma versao corrigida. */
static const struct { char eco; const char *name, *fixed, *id; } g_sx_dep[] = {
    {'n', "lodash", "4.17.21", "CVE-2021-23337"}, {'n', "minimist", "1.2.6", "CVE-2021-44906"}, {'n', "jsonwebtoken", "9.0.0", "CVE-2022-23540"},
    {'n', "express", "4.19.2", "CVE-2024-29041"}, {'n', "axios", "1.7.4", "CVE-2024-39338"}, {'n', "node-fetch", "2.6.7", "CVE-2022-0235"},
    {'p', "pyyaml", "5.4", "CVE-2020-14343"}, {'p', "jinja2", "3.1.3", "CVE-2024-22195"}, {'p', "requests", "2.31.0", "CVE-2023-32681"},
    {'p', "pillow", "10.0.1", "CVE-2023-4863"}, {'p', "flask", "2.3.2", "CVE-2023-30861"}, {'p', "urllib3", "1.26.18", "CVE-2023-45803"},
    {'m', "log4j-core", "2.17.1", "CVE-2021-44228"}, {'m', "commons-text", "1.10.0", "CVE-2022-42889"},
    {'g', "golang.org/x/crypto", "0.31.0", "CVE-2024-45337"}, {'g', "golang.org/x/net", "0.23.0", "CVE-2023-45288"},
};
static int dp_older(const char *v, const char *fixed) {      /* versao v (texto) anterior a fixed? */
    for (int k = 0; k < 4; k++) { char *e1, *e2; const long a = strtol(v, &e1, 10), b = strtol(fixed, &e2, 10); if (a != b) return a < b; v = *e1 == '.' ? e1 + 1 : ""; fixed = *e2 == '.' ? e2 + 1 : ""; if (!*v && !*fixed) break; }
    return 0;
}
static void dp_check(int fi, int line, char eco, const char *name, const char *ver, int pinned) {
    for (size_t i = 0; i < sizeof g_sx_dep / sizeof *g_sx_dep; i++) if (g_sx_dep[i].eco == eco && !strcasecmp(g_sx_dep[i].name, name) && dp_older(ver, g_sx_dep[i].fixed)) {
        SxFind *r = sx_report(SR_DEP, fi, line, -1, pinned ? 2 : 1, sx_note("%.60s %.20s is older than %s (%s)", name, ver, g_sx_dep[i].fixed, g_sx_dep[i].id));
        if (r) sx_steps(r, sx_trace(0, fi, line, r->what));
    }
}
static void sx_deps_file(int fi) {
    SxFile *f = &X->f[fi]; const char *base = strrchr(f->rel, '/'); base = base ? base + 1 : f->rel;
    const int npm = !strcmp(base, "package.json"), py = !strncmp(base, "requirements", 12) && sx_ends(base, ".txt"), pom = !strcmp(base, "pom.xml"), go = !strcmp(base, "go.mod");
    if (!npm && !py && !pom && !go) return;
    const char *p = f->text, *e = p + f->n, *l; size_t n; int ln = 0; char art[80] = "";
    while (sx_ln(&p, e, &l, &n)) {
        ln++; char s[400], name[120] = "", ver[60] = ""; snprintf(s, sizeof s, "%.*s", (int)(n < 399 ? n : 399), l);
        if (npm) { char op[4] = ""; if (sscanf(s, " \"%119[^\"]\" : \"%3[\\^~>=< v]%59[0-9.]", name, op, ver) == 3) dp_check(fi, ln, 'n', name, ver, !strcmp(op, "v") || !strcmp(op, "="));
            else if (sscanf(s, " \"%119[^\"]\" : \"%59[0-9.]", name, ver) == 2) dp_check(fi, ln, 'n', name, ver, 1); }
        else if (py) { char op[4] = ""; if (sscanf(s, " %119[A-Za-z0-9_.-] %3[=<>~!] %59[0-9.]", name, op, ver) == 3 && op[0] != '<' && op[0] != '!') dp_check(fi, ln, 'p', name, ver, !strcmp(op, "==")); }
        else if (go) { const char *q = strstr(s, "golang.org/x/"); if (q && sscanf(q, "%119s v%59[0-9.]", name, ver) == 2) dp_check(fi, ln, 'g', name, ver, 1); }
        else { const char *q; if ((q = strstr(s, "<artifactId>"))) sscanf(q + 12, "%79[^<]", art); if ((q = strstr(s, "<version>")) && art[0] && sscanf(q + 9, "%59[0-9.]", ver) == 1) dp_check(fi, ln, 'm', art, ver, 1); if (strstr(s, "</dependency>")) art[0] = 0; }
    }
}
