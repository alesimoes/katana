/* ---------- perf/base.c: saida com limite, pedido, processadores conhecidos ---------- */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

typedef struct { char *p; size_t n, cap; } PfOut;
static void pf_p(PfOut *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void pf_p(PfOut *o, const char *fmt, ...) {
    if (o->n + 1 >= o->cap) return;
    va_list ap; va_start(ap, fmt); const int k = vsnprintf(o->p + o->n, o->cap - o->n, fmt, ap); va_end(ap);
    if (k > 0) o->n += (size_t)k < o->cap - o->n ? (size_t)k : o->cap - o->n - 1;
}
typedef struct {
    const char *action, *command, *other, *path, *function, *flags, *compiler, *cpu;
    long line, runs, seconds, limit;
} PfReq;
static char g_pf_err[600];
static int pf_err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int pf_err(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g_pf_err, sizeof g_pf_err, fmt, ap); va_end(ap); return 0; }

static double pf_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
/* argumento entre aspas simples para o shell; 0 se nao couber */
static int pf_q(const char *s, char *o, size_t cap) {
    size_t n = 0; if (cap < 3) return 0;
    o[n++] = '\'';
    for (; *s; s++) { if (n + 6 >= cap) return 0; if (*s == '\'') { memcpy(o + n, "'\\''", 4); n += 4; } else o[n++] = *s; }
    o[n++] = '\''; o[n] = 0; return 1;
}
static int pf_which(const char *nm) {
    char q[300], c[360]; int rc = 1; if (!pf_q(nm, q, sizeof q)) return 0;
    snprintf(c, sizeof c, "command -v %s >/dev/null 2>&1", q); char *o = PF_SH(c, 10, 4096, &rc); free(o); return rc == 0;
}
static const char *pf_base(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
/* arquivo inteiro na memoria, com zero no fim */
static char *pf_slurp(const char *path, size_t max, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { pf_err("cannot open %.300s: %s", path, strerror(errno)); return NULL; }
    char *b = (char *)malloc(max + 1); if (!b) { fclose(f); pf_err("out of memory"); return NULL; }
    *n = fread(b, 1, max, f); b[*n] = 0; const int more = fgetc(f) != EOF; fclose(f);
    if (more) { free(b); pf_err("%.300s is larger than %zu MB", path, max >> 20); return NULL; }
    char *s = (char *)realloc(b, *n + 1); return s ? s : b;
}
/* linhas do fonte, para mostrar ao lado das medidas; guarda os ultimos arquivos abertos */
typedef struct { char path[1024]; char *txt; char **ln; int n; } PfSrc;
static PfSrc g_pf_src[8]; static int g_pf_nsrc;
static void pf_src_reset(void) { for (int i = 0; i < g_pf_nsrc; i++) { free(g_pf_src[i].txt); free(g_pf_src[i].ln); } g_pf_nsrc = 0; }
static const char *pf_srcline(const char *path, int line) {
    PfSrc *s = NULL; for (int i = 0; i < g_pf_nsrc; i++) if (!strcmp(g_pf_src[i].path, path)) s = &g_pf_src[i];
    if (!s) {
        if (g_pf_nsrc == 8) { free(g_pf_src[7].txt); free(g_pf_src[7].ln); g_pf_nsrc = 7; }
        s = &g_pf_src[g_pf_nsrc++]; memset(s, 0, sizeof *s); snprintf(s->path, sizeof s->path, "%s", path);
        size_t n = 0; struct stat st; if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return ""; char keep[sizeof g_pf_err]; memcpy(keep, g_pf_err, sizeof keep);
        s->txt = pf_slurp(path, 32u << 20, &n); memcpy(g_pf_err, keep, sizeof keep); if (!s->txt) return "";
        int k = 1; for (size_t i = 0; i < n; i++) k += s->txt[i] == '\n';
        s->ln = (char **)calloc((size_t)k + 1, sizeof *s->ln); if (!s->ln) return "";
        for (char *p = s->txt; p; ) { s->ln[s->n++] = p; char *e = strchr(p, '\n'); if (!e) break; *e = 0; if (e > p && e[-1] == '\r') e[-1] = 0; p = e + 1; }
    }
    if (line < 1 || line > s->n) return "";
    const char *p = s->ln[line - 1]; while (*p == ' ' || *p == '\t') p++; return p;
}

/* ---- processadores ---- */
#define PF_NX 14      /* colunas de x86tab.inc */
#define PF_NA 2       /* colunas de armtab.inc */
typedef struct {
    const char *id, *label;
    int isa;                  /* 0 = x86-64, 1 = AArch64 */
    int col;                  /* coluna na tabela da arquitetura */
    const char *gcc, *clang;  /* alvo do compilador (-march no x86, -mcpu no ARM) */
    int simd;                 /* largura SIMD em bytes usavel */
} PfCpu;
static const PfCpu PF_CPU[] = {
    {"haswell", "Intel Haswell", 0, 0, "haswell", "haswell", 32},
    {"skylake", "Intel Skylake client", 0, 1, "skylake", "skylake", 32},
    {"skylake-server", "Intel Skylake server (AVX-512)", 0, 2, "skylake-avx512", "skylake-avx512", 64},
    {"icelake", "Intel Ice Lake", 0, 3, "icelake-client", "icelake-client", 64},
    {"tigerlake", "Intel Tiger Lake", 0, 4, "tigerlake", "tigerlake", 64},
    {"alderlake-p", "Intel Alder Lake, performance core", 0, 5, "alderlake", "alderlake", 32},
    {"alderlake-e", "Intel Alder Lake, efficient core", 0, 6, "alderlake", "gracemont", 32},
    {"arrowlake-p", "Intel Arrow Lake, performance core", 0, 7, "arrowlake", "arrowlake", 32},
    {"arrowlake-e", "Intel Arrow Lake, efficient core", 0, 8, "arrowlake", "arrowlake", 32},
    {"emeraldrapids", "Intel Emerald Rapids (AVX-512)", 0, 9, "emeraldrapids", "emeraldrapids", 64},
    {"zen2", "AMD Zen 2", 0, 10, "znver2", "znver2", 32},
    {"zen3", "AMD Zen 3", 0, 11, "znver3", "znver3", 32},
    {"zen4", "AMD Zen 4", 0, 12, "znver4", "znver4", 64},
    {"zen5", "AMD Zen 5", 0, 13, "znver5", "znver5", 64},
    {"neoverse-n1", "Arm Neoverse N1", 1, 0, "neoverse-n1", "neoverse-n1", 16},
    {"neoverse-v2", "Arm Neoverse V2", 1, 1, "neoverse-v2", "neoverse-v2", 16},
};
#define PF_NCPU ((int)(sizeof PF_CPU / sizeof PF_CPU[0]))
/* modelo do CPUID (familia 6) -> tabela, pelos numeros de arch/x86/include/asm/intel-family.h do Linux; so os medidos na fonte */
static const char *pf_intel(int model, int ecore) {
    switch (model) {
    case 0x3C: case 0x3F: case 0x45: case 0x46: return "haswell";
    case 0x4E: case 0x5E: case 0x8E: case 0x9E: case 0xA5: case 0xA6: return "skylake";      /* Kaby, Coffee e Comet Lake: o mesmo nucleo, segundo aquele arquivo */
    case 0x55: return "skylake-server";
    case 0x7D: case 0x7E: case 0x6A: case 0x6C: return "icelake";
    case 0x8C: case 0x8D: return "tigerlake";
    case 0x97: case 0x9A: return ecore ? "alderlake-e" : "alderlake-p";
    case 0xC5: case 0xC6: return ecore ? "arrowlake-e" : "arrowlake-p";
    case 0xCF: return "emeraldrapids";
    }
    return NULL;
}
static const PfCpu *pf_cpu_find(const char *id) { for (int i = 0; i < PF_NCPU; i++) if (!strcasecmp(PF_CPU[i].id, id) || !strcasecmp(PF_CPU[i].gcc, id)) return &PF_CPU[i]; return NULL; }
static void pf_cpu_list(char *o, size_t cap) { size_t n = 0; o[0] = 0; for (int i = 0; i < PF_NCPU && n < cap; i++) n += (size_t)snprintf(o + n, cap - n, "%s%s", i ? ", " : "", PF_CPU[i].id); }
/* cpu pedida ou a desta maquina. NULL com g_pf_err quando nao ha tabela: nunca troca por uma parecida em silencio */
static const PfCpu *pf_cpu(const char *want) {
    char l[400]; pf_cpu_list(l, sizeof l);
    if (want && *want && strcasecmp(want, "native")) { const PfCpu *c = pf_cpu_find(want); if (!c) pf_err("no cost table for \"%.60s\". Processors: %s", want, l); return c; }
    const char *h = PF_HOST(); const PfCpu *c = h ? pf_cpu_find(h) : NULL;
    if (!c) pf_err("there is no cost table for the processor of this machine; choose the closest with cpu=. Processors: %s", l);
    return c;
}
