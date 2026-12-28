/* ---------- modulo perf: desempenho de programas por processador (docs/perf.md) ---------- */
#ifndef _WIN32
/* nome desta maquina nas tabelas de custo, pela deteccao do modulo hardware; NULL = sem tabela */
static const char *pf_intel(int model, int ecore);
static const char *pf_host(void) {
    static char id[32]; if (id[0]) return id;
    HwdInfo *h = (HwdInfo *)calloc(1, sizeof *h); if (!h) return NULL; const char *r = NULL; char z[8];
#ifdef HWD_X86
    hwd_x86(h);
    if (h->zen >= 2 && h->zen <= 5) { snprintf(z, sizeof z, "zen%d", h->zen); r = z; }
    else if (!strcmp(h->vendor, "GenuineIntel") && h->family == 6) r = pf_intel(h->model, 0);
#elif defined(__aarch64__) && defined(__linux__)
    (void)z; hwd_linux_topology(h); hwd_a64(h);
    if (strstr(h->brand, "Neoverse-N1") || strstr(h->brand, "Neoverse N1")) r = "neoverse-n1"; else if (strstr(h->brand, "Neoverse-V2") || strstr(h->brand, "Neoverse V2")) r = "neoverse-v2";
#else
    (void)z;
#endif
    if (r) snprintf(id, sizeof id, "%s", r);
    free(h); return id[0] ? id : NULL;
}
#define PF_SH(c, t, m, r) run_collect(c, t, m, r)
#define PF_KID(p) ((p) > 0 ? reap_add(p) : (void)0)
#define PF_HOST pf_host
#endif
#include "perf/all.c"
#include "tools/perf.c"

static const CtTool MOD_PERF_TOOLS[] = {
    {"Perf", ct_perf, 0, CT_PERF_DESC, CT_PERF_PROPS, CT_PERF_REQ, CTF_STEP},
};
static const ModCmd MOD_PERF_CMDS[] = {
    {"perf", perf_cmd, "  katana perf <profile|counters|compare|asm|vectorize|estimate|check|cost|cpus> [chave=valor]   desempenho de um programa\n"},
};
static const Module MOD_perf = {
    .name = "perf",
    .desc = "performance analysis of native programs: profile, generated code, vectorization, cycle estimates, before and after",
    .needs = "hardware",
    MOD_LIST(tools, MOD_PERF_TOOLS),
    MOD_LIST(cmds, MOD_PERF_CMDS),
};
