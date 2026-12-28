/* ---------- tools/audit.c: Audit, o analisador defensivo de src/audit/ como ferramenta e como `katana audit` (docs/audit.md) ----------
 * So le o codigo; nada dele e executado. */
static const char CT_AUDIT_DESC[] =
    "Finds security and reliability defects in source code, read-only: injection (SQL, command, code, XSS, path, SSRF, deserialization) followed across "
    "functions and files, memory errors in C and C++, locks and races, secrets in the code, vulnerable dependencies and unsafe configuration (shell, "
    "Docker, CI). Give path (a file or a folder). Each finding has file, line, evidence, path of the data, severity, confidence and the fix. "
    "A clean report is not proof of safety. Long output is paged: from and limit. A line with the comment audit:ignore is skipped.";
static const char CT_AUDIT_PROPS[] =
    "\"path\": {\"type\": \"string\", \"description\": \"The file or folder to audit\"}, "
    "\"groups\": {\"type\": \"string\", \"description\": \"Only these, separated by commas: injection, memory, secrets, dependencies, config, concurrency, crypto\"}, "
    "\"rule\": {\"type\": \"string\", \"description\": \"Only this rule, like sql-injection\"}, "
    "\"min_confidence\": {\"type\": \"string\", \"description\": \"low, medium (default) or high\"}, "
    "\"severity\": {\"type\": \"string\", \"description\": \"Least severity shown: low (default), medium, high or critical\"}, "
    "\"tests\": {\"type\": \"boolean\", \"description\": \"Also report in test and example code (default true)\"}, "
    "\"from\": {\"type\": \"integer\", \"description\": \"First output line (paging)\"}, "
    "\"limit\": {\"type\": \"integer\", \"description\": \"Output lines (default 120)\"}";
static const char CT_AUDIT_REQ[] = "\"path\"";
/* valores por nome; devolve 0 e escreve o erro quando o nome nao existe */
static int ad_pick(const char *v, const char *const *names, int n, int def, int *out, const char *what, char *err, size_t cap) {
    *out = def; if (!v || !*v) return 1;
    for (int i = 0; i < n; i++) if (!strcasecmp(v, names[i])) { *out = i; return 1; }
    snprintf(err, cap, "error: unknown %s \"%.30s\"", what, v); return 0;
}
static int ad_groups(const char *v, int *out, char *err, size_t cap) {
    *out = SG_ALL; if (!v || !*v) return 1;
    *out = 0;
    for (const char *p = v; *p;) {
        while (*p == ',' || *p == ' ') p++;
        const size_t l = strcspn(p, ", "); if (!l) break;
        int hit = 0; for (int i = 0; i < 7; i++) if (strlen(g_sx_group[i]) == l && !strncasecmp(p, g_sx_group[i], l)) { *out |= 1 << i; hit = 1; }
        if (!hit) { snprintf(err, cap, "error: unknown group \"%.*s\". Groups: injection, memory, secrets, dependencies, config, concurrency, crypto", (int)(l < 30 ? l : 30), p); return 0; }
        p += l;
    }
    return 1;
}
static void ct_audit(const char *js, const char *end, char *out, size_t cap) {
    char *path = ct_str(js, end, "path"), *gr = ct_str(js, end, "groups"), *rule = ct_str(js, end, "rule"), *mc = ct_str(js, end, "min_confidence"), *sv = ct_str(js, end, "severity"), *ts = ct_str(js, end, "tests");
    SxReq q; memset(&q, 0, sizeof q); q.path = path; q.rule = rule; q.from = (long)ct_int(js, end, "from", 0); q.limit = (long)ct_int(js, end, "limit", 0);
    q.notests = ts && (!strcasecmp(ts, "false") || !strcmp(ts, "0"));
    if (ad_groups(gr, &q.groups, out, cap) && ad_pick(mc, g_sx_conf, 3, 1, &q.minconf, "min_confidence", out, cap) && ad_pick(sv, g_sx_sev, 4, 0, &q.minsev, "severity", out, cap)) sx_run(&q, out, cap);
    free(path); free(gr); free(rule); free(mc); free(sv); free(ts);
}
/* katana audit <pasta ou arquivo> [--low] [--groups g,h] */
static int audit_main(int argc, char **argv) {
    SxReq q; memset(&q, 0, sizeof q); q.path = "."; q.minconf = 1; q.limit = 4000; q.tmax = 600; q.groups = SG_ALL; char err[300];
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--low")) q.minconf = 0;
        else if (!strcmp(argv[i], "--groups") && i + 1 < argc) { if (!ad_groups(argv[++i], &q.groups, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 2; } }
        else if (argv[i][0] == '-') { fprintf(stderr, "uso: katana audit [pasta ou arquivo] [--low] [--groups injection,memory,...]\n"); return 2; }
        else q.path = argv[i];
    }
    const size_t cap = 1u << 20; char *out = (char *)malloc(cap); if (!out) return 1;
    sx_run(&q, out, cap); fputs(out, stdout); const int bad = !strncmp(out, "error:", 6); free(out); return bad;
}
