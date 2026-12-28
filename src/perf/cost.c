/* ---------- perf/cost.c: custo de uma instrucao num processador, de tabela publicada ---------- */
typedef struct { int acc, reg, mem, st, tp, slots, fus; const char *ports; } PfVal;
typedef struct { const char *k; unsigned short v[PF_NX]; } PfRow;
typedef struct { const char *mn, *cls; PfVal v[PF_NA]; } PfARow;
#include "x86tab.inc"
#include "armtab.inc"
static const unsigned char PF_AWIDTH[PF_NA] = {8, 6};      /* IssueWidth dos mesmos arquivos .td */
static const char PF_SRC_X86[] = "uops.info measurements (instructions.xml of 2026-03-29)";
static const char PF_SRC_ARM[] = "LLVM 21.1.0 scheduling model, which cites Arm's optimization guide";
static const char *pf_src(const PfCpu *c) { return c->isa ? PF_SRC_ARM : PF_SRC_X86; }
static int pf_width(const PfCpu *c) { return c->isa ? PF_AWIDTH[c->col] : PF_XWIDTH[c->col]; }
static const PfVal *pf_xval(const char *key, int col) {
    int lo = 0, hi = PF_NXROW - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2, c = strcmp(PF_XROW[m].k, key); if (!c) return PF_XROW[m].v[col] ? &PF_XVAL[PF_XROW[m].v[col]] : NULL; if (c < 0) lo = m + 1; else hi = m - 1; }
    return NULL;
}
static int pf_inlist(const char *l, const char *w) { const size_t k = strlen(w); for (const char *p = l; (p = strstr(p, w)); p += k) if ((p == l || p[-1] == ',') && (p[k] == ',' || !p[k])) return 1; return 0; }
static const PfVal *pf_aval(const char *mn, const char *cls, int col) {
    for (int i = 0; i < PF_NAROW; i++) if ((*PF_AROW[i].cls == '*' || (cls[0] && strchr(PF_AROW[i].cls, cls[0]))) && pf_inlist(PF_AROW[i].mn, mn)) return PF_AROW[i].v[col].slots && PF_AROW[i].v[col].ports[0] ? &PF_AROW[i].v[col] : NULL;
    return NULL;
}
/* menor vazao medida de um uop so numa porta com nome de grupo (ALU, LD, ...): diz quantas iguais ha */
static double pf_group_tp(const char *g, size_t n, int col) {
    double b = 1e9; char k[24]; snprintf(k, sizeof k, "1*%.*s", (int)n, g);
    for (int i = 0; i < PF_NXROW; i++) { const PfVal *v = &PF_XVAL[PF_XROW[i].v[col]]; if (PF_XROW[i].v[col] && !strcmp(v->ports, k) && v->tp > 0 && v->tp < b) b = v->tp; }
    return b < 1e9 ? b / 100 : 1;
}
