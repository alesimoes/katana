/* teste isolado de src/perf: compila sem o resto do katana. Uso: perftest acao [chave=valor ...] (as chaves da ferramenta Perf) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
static const char *t_host(void);
static char *t_sh(const char *cmd, int tmo, size_t max, int *rc) {
    (void)tmo; FILE *f = popen(cmd, "r"); char *b = (char *)malloc(max + 1); if (!f || !b) { if (f) pclose(f); free(b); *rc = -1; return NULL; }
    size_t n = fread(b, 1, max, f); b[n] = 0; const int st = pclose(f); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128; char *s = (char *)realloc(b, n + 1); return s ? s : b;
}
#define PF_SH(c, t, m, r) t_sh(c, t, m, r)
#define PF_KID(p) ((void)(p))
#define PF_HOST t_host
#include "../../src/perf/all.c"
static const char *t_host(void) { const char *e = getenv("PF_TEST_HOST"); return e ? e : "tigerlake"; }
#ifdef PF_MEASURE
#include "measure.c"
#endif
int main(int argc, char **argv) {
#ifdef PF_MEASURE
    if (argc > 1 && !strcmp(argv[1], "measure")) return t_measure();
#endif
    PfReq r; memset(&r, 0, sizeof r); if (argc > 1) r.action = argv[1];
    for (int i = 2; i < argc; i++) {
        char *e = strchr(argv[i], '='); if (!e) continue; *e = 0; const char *k = argv[i], *v = e + 1;
        if (!strcmp(k, "command")) r.command = v; else if (!strcmp(k, "other")) r.other = v; else if (!strcmp(k, "path")) r.path = v; else if (!strcmp(k, "function")) r.function = v;
        else if (!strcmp(k, "flags")) r.flags = v; else if (!strcmp(k, "compiler")) r.compiler = v; else if (!strcmp(k, "cpu")) r.cpu = v; else if (!strcmp(k, "line")) r.line = atol(v);
        else if (!strcmp(k, "runs")) r.runs = atol(v); else if (!strcmp(k, "seconds")) r.seconds = atol(v); else if (!strcmp(k, "limit")) r.limit = atol(v); else { fprintf(stderr, "chave %s?\n", k); return 2; }
    }
    static char out[1 << 17]; pf_run(&r, out, sizeof out); puts(out); return !strncmp(out, "error:", 6);
}
