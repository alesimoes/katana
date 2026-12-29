/* ---------- utilitarios de execucao: aspas de shell, captura de saida, linhas finais ---------- */


/* json: valor booleano (true, "true" ou 1) da chave */
static int json_bool(const char *js, const char *end, const char *key) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *q = strstr(js, pat);
    if (!q || q >= end) return 0;
    q += strlen(pat);
    while (q < end && (*q == ' ' || *q == ':' || *q == '\n' || *q == '\t' || *q == '\r')) q++;
    if (q < end && *q == '"') q++;
    return q < end && (strncmp(q, "true", 4) == 0 || *q == '1');
}

/* argumento entre aspas simples para o shell; 0 se nao couber */
static int shq(const char *s, char *o, size_t cap) {
    size_t n = 0;
    if (n + 2 >= cap) return 0;
    o[n++] = '\'';
    for (; *s; s++) {
        if (*s == '\'') { if (n + 5 >= cap) return 0; memcpy(o + n, "'\\''", 4); n += 4; }
        else { if (n + 2 >= cap) return 0; o[n++] = *s; }
    }
    o[n++] = '\'';
    o[n] = 0;
    return 1;
}

/* executa o comando (com 2>&1 dentro dele) e devolve a saida (ate maxb bytes) num buffer novo; *rc = codigo de saida */
static void (*g_cmd_tap)(const char *, size_t);      /* agent/exec.c */
static char *run_capture(const char *cmd, size_t maxb, int *rc, size_t *nout) {
    FILE *f = popen(cmd, "r");
    char *b = (char *)malloc(maxb + 1);
    if (!f || !b) { if (f) pclose(f); free(b); *rc = -1; *nout = 0; return NULL; }
    size_t n = 0, r;
    char sink[4096];
#ifndef _WIN32
    if (g_cmd_tap) for (ssize_t k; (k = read(fileno(f), sink, sizeof sink)) > 0 || (k < 0 && errno == EINTR); ) if (k > 0) {      /* a medida que chega, para quem mostra o andamento */
        g_cmd_tap(sink, (size_t)k); const size_t t = (size_t)k < maxb - n ? (size_t)k : maxb - n; memcpy(b + n, sink, t); n += t;
    }
#endif
    while (n < maxb && (r = fread(b + n, 1, maxb - n, f)) > 0) n += r;
    while (fread(sink, 1, sizeof sink, f) > 0) ;
    const int st = pclose(f);
    *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    b[n] = 0; *nout = n;
    return b;
}

/* inicio das ultimas `nl` linhas de s (no maximo maxb bytes) */
static const char *tail_lines(const char *s, size_t n, int nl, size_t maxb) {
    const char *e = s + n;
    while (e > s && (e[-1] == '\n' || e[-1] == '\r')) e--;
    const char *p = e;
    int k = 0;
    while (p > s && (size_t)(e - p) < maxb) { p--; if (*p == '\n' && ++k >= nl) { p++; break; } }
    return p;
}


static void code_check(const char *path, int partial, char *out, size_t cap);

static int sudo_prepare(const char *cmd, int force);
static char *run_collect(const char *cmd, int tmo, size_t maxb, int *rc);
