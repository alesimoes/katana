/* ---------- perf/vec.c: o que o compilador vetorizou, o que nao, por que, e o que fazer ----------
 * As mensagens sao do proprio compilador (gcc -fopt-info-vec, clang -Rpass). Cada laco do fonte e depois conferido no codigo gerado:
 * o gcc diz "vectorized" tambem para uma soma feita em ordem, que nao ganha nada. */
static const struct { const char *msg, *why, *fix; } PF_WHY[] = {
    {"reorder floating-point", "adding floating-point numbers in another order changes the rounding, so the compiler keeps the order", "if the last digits do not matter, use -ffast-math (or only -fassociative-math -fno-signed-zeros -fno-trapping-math), or write several accumulators by hand"},
    {"unsupported use in stmt", "the sum (or other reduction) is not one the compiler can split; for floating point the usual cause is the fixed order of the additions, or a conversion between float and double in the middle", "use one type (0.1f instead of 0.1), and -ffast-math if the last digits do not matter"},
    {"not been identified as reduction", "a value computed in the loop is used after it, or in the next iteration, in a way that is not a simple sum, minimum or maximum", "keep one accumulator per operation, updated by a single statement"},
    {"could not be identified as reduction", "a value computed in the loop is used after it, or in the next iteration, in a way that is not a simple sum, minimum or maximum", "keep one accumulator per operation, updated by a single statement"},
    {"number of iterations cannot be computed", "the compiler cannot know before the loop how many iterations there are: the end depends on data read inside it", "count the elements first, or loop over a known length; a linked list cannot be vectorized"},
    {"could not determine number of loop iterations", "the compiler cannot know before the loop how many iterations there are: the end depends on data read inside it", "count the elements first, or loop over a known length; a linked list cannot be vectorized"},
    {"uncountable loop", "the compiler cannot know before the loop how many iterations there are", "count the elements first, or loop over a known length"},
    {"early exit", "the loop can stop in the middle (break or return), and reading ahead could touch memory that does not exist", "test a whole block of elements without leaving, then look for the position in the block that matched"},
    {"multiple exits", "the loop has more than one exit (break or return)", "test a whole block of elements without leaving, then look for the position in the block that matched"},
    {"possible aliasing", "two pointers may overlap: the compiler emitted a run-time test and two versions of the loop", "declare the pointers restrict (__restrict in C++) if they never overlap; the test and the slow version disappear"},
    {"unsafe dependent memory", "an iteration reads what an earlier one wrote", "if the arrays never overlap, declare them restrict; if a[i] really needs a[i-1], the chain cannot be vectorized as written"},
    {"data dependence", "an iteration may read what an earlier one wrote", "if the arrays never overlap, declare them restrict; if a[i] really needs a[i-1], the chain cannot be vectorized as written"},
    {"no vectype for stmt", "one statement has no vector form here: usually a value carried from one element to the next (a[i] from a[i-1]), a call, or an index read from memory", "separate that part into its own loop, so the rest can be vectorized"},
    {"cannot identify array bounds", "the address written depends on an index read from memory (a[ix[i]]), so two iterations may touch the same element", "nothing simple: sort the indexes and process runs, or accept a scalar loop"},
    {"call instruction cannot be vectorized", "the loop calls a function that has no vector version", "make the function inline and visible, compute it in a separate loop, or use a vector math library (-fveclib= or -mveclibabi=)"},
    {"statement clobbers memory", "the loop calls a function that the compiler cannot see through", "make the function inline and visible, or move the call out of the loop"},
    {"function calls or data references", "the loop calls a function, or reads memory in a way the compiler cannot analyse", "make the function inline and visible, or move the call out of the loop"},
    {"complicated access pattern", "the elements are not next to each other in memory (a stride, a pointer read from memory, or an outer loop)", "make the innermost loop walk the last index, or change the layout"},
    {"unsupported data-type", "an operation has no vector instruction for this type (integer division and remainder are the usual case)", "divide by a constant, precompute the reciprocal, or use floating point if the values fit"},
    {"control flow", "there is an if, break or call in the loop that could not be turned into a selection", "compute both sides and choose with ?:, without writes or calls inside the if"},
    {"not beneficial", "the compiler's cost model says that the vector version is not faster here", "believe it only after measuring: force it with #pragma GCC ivdep or #pragma clang loop vectorize(enable) and use action=compare"},
    {"not profitable", "the compiler's cost model says that the vector version is not faster here", "believe it only after measuring: force it with #pragma GCC ivdep or #pragma clang loop vectorize(enable) and use action=compare"},
    {"cost model", "the compiler's cost model says that the vector version is not faster here", "believe it only after measuring, with action=compare"},
    {"relevant stmt not supported", "this operation has no vector instruction on the chosen processor", "check cpu= and -march, or rewrite the operation"},
};
/* contas do laco no codigo gerado: em vetor (packed) ou um numero por vez */
static int pf_arith(int isa, const char *mn, const PfOp *op, int nop, int *width) {      /* 2 = vetor, 1 = escalar de ponto flutuante, 0 = outra coisa */
    if (isa) {
        if (!nop || op[0].kind != PF_REG || !strncmp(mn, "ld", 2) || !strncmp(mn, "st", 2) || !strncmp(mn, "mov", 3) || !strcmp(mn, "fmov") || !strcmp(mn, "dup")) return 0;
        const char c = op[0].cls[0]; if (c == 'v' || c == 'z') { *width = 16; return 2; }
        return (c == 's' || c == 'd') && *mn == 'f' && strncmp(mn, "fcvt", 4) ? 1 : 0;
    }
    const char *m = *mn == 'v' ? mn + 1 : mn; const size_t n = strlen(m); if (n < 4) return 0;
    const int f = !strncmp(m, "add", 3) || !strncmp(m, "sub", 3) || !strncmp(m, "mul", 3) || !strncmp(m, "div", 3) || !strncmp(m, "min", 3) || !strncmp(m, "max", 3) || !strncmp(m, "sqrt", 4) || !strncmp(m, "fm", 2) || !strncmp(m, "fnm", 3);
    const char c = nop ? op[0].cls[0] : 0;
    if (f && (!strcmp(m + n - 2, "ss") || !strcmp(m + n - 2, "sd"))) return 1;
    if ((f && (!strcmp(m + n - 2, "ps") || !strcmp(m + n - 2, "pd"))) || (*m == 'p' && strchr("asmcd", m[1]) && (c == 'x' || c == 'y' || c == 'z') && strncmp(m, "pshuf", 5))) { *width = c == 'z' ? 64 : c == 'y' ? 32 : 16; return 2; }
    return 0;
}
static void pf_simd(const PfAsm *a, const PfLoop *l, int *packed, int *scalar, int *width) {
    *packed = *scalar = *width = 0; PfOp op[5]; char m[32];
    for (int i = l->a; i <= l->b; i++) { const char *p = pf_mn(a->v[i].t, m, sizeof m); int w = 0; const int n = pf_ops(a->isa, p, op, 5), k = pf_arith(a->isa, m, op, n, &w); if (k == 2) { ++*packed; if (w > *width) *width = w; } else if (k == 1) ++*scalar; }
}
typedef struct { int vec, bytes; char msg[6][220]; int nmsg; } PfVl;
static int pf_vec(const PfReq *r, const PfCpu *c, PfOut *o) {
    if (!r->path || !*r->path) return pf_err("path is missing: the C or C++ source");
    if (strcmp(pf_ext(r->path), "c") && !pf_iscpp(r->path)) return pf_err("vectorize reads the compiler's report, so path must be a C or C++ source");
    PfText t; if (!pf_text_load(&t, r->path)) return 0;
    char cc[300], op[3300], q[2100], cmd[6500], full[1030]; int clang = 0; snprintf(full, sizeof full, "%s%.1020s", *r->path == '-' ? "./" : "", r->path);
    if (!pf_cc(r, c, cc, sizeof cc, &clang) || !pf_ccopts(r, c, clang, op, sizeof op) || !pf_q(full, q, sizeof q)) { pf_text_free(&t); return 0; }
    snprintf(cmd, sizeof cmd, "%s%s %s -c %s -o /dev/null", cc, op, clang ? "-Rpass=loop-vectorize -Rpass-missed=loop-vectorize -Rpass-analysis=loop-vectorize" : "-fopt-info-vec-optimized-missed", q);
    char *e = pf_ccrun(cmd, 1); if (!e) { pf_text_free(&t); return 0; }
    PfVl *v = (PfVl *)calloc((size_t)t.nl + 1, sizeof *v); if (!v) { free(e); pf_text_free(&t); return pf_err("out of memory"); }
    const char *base = pf_base(r->path);
    for (char *l = e, *nx; l && *l; l = nx) {
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        char *m = strstr(l, clang ? ": remark: " : ": missed: "); int ok = 0; if (!m && !clang) { m = strstr(l, ": optimized: "); ok = m != NULL; } if (!m) continue;
        char *body = m + (clang ? 10 : ok ? 13 : 10); while (*body == ' ') body++;
        *m = 0; char *c2 = strrchr(l, ':'); if (!c2) continue;
        const int col = atoi(c2 + 1); *c2 = 0; char *c1 = strrchr(l, ':'); if (!c1) continue;
        const int ln = atoi(c1 + 1); *c1 = 0; if (strcmp(pf_base(l), base)) continue;
        const int k = pf_loopat(&t, pf_posof(&t, ln, col)); if (k < 0) continue;
        if (clang) { ok = strstr(body, "vectorized loop (") != NULL; char *b = strstr(body, " [-R"); if (b) *b = 0; if (!strncmp(body, "loop not vectorized: ", 21)) body += 21; else if (!strcmp(body, "loop not vectorized")) continue; }
        else { if (!strcmp(body, "couldn't vectorize loop")) continue; if (!strncmp(body, "not vectorized: ", 16)) body += 16; }
        if (ok && (strstr(body, "loop vectorized using") || clang)) { v[k].vec = 1; const char *b = strstr(body, "using "); const int w = b ? atoi(b + 6) : 0; if (w > v[k].bytes) v[k].bytes = w; }
        int dup = 0; for (int i = 0; i < v[k].nmsg; i++) dup |= !strncmp(v[k].msg[i], body, 219);
        if (!dup && v[k].nmsg < 6) snprintf(v[k].msg[v[k].nmsg++], sizeof v[k].msg[0], "%s", body);
    }
    free(e);
    PfAsm a; const int has = pf_asm_load(&a, r, c); if (!has) pf_asm_free(&a);
    pf_p(o, "Vectorization report of %s: %s%s\n", clang ? "clang" : "gcc", base, r->line ? "" : ", every loop");
    pf_p(o, "Command: %s%s\n", cc, op); int shown = 0, nv = 0, nn = 0;
    for (int i = 0; i < t.nl; i++) { if (v[i].vec) nv++; else nn++; }
    pf_p(o, "%d loops in the source: %d reported as vectorized, %d not.\n", t.nl, nv, nn);
    for (int i = 0; i < t.nl; i++) {
        const int l0 = pf_lineof(&t, t.l[i].kw), l1 = pf_lineof(&t, t.l[i].b1); if (r->line && (r->line < l0 || r->line > l1)) continue;
        if (shown >= (r->limit > 0 ? r->limit : 40)) { pf_p(o, "... more loops: pass line= or a larger limit=\n"); break; }
        shown++;
        /* o codigo: lacos internos do assembly cujas linhas caem neste laco e em nenhum mais interno */
        int pk = 0, sc = 0, w = 0, found = 0;
        for (int k = 0; has && k < a.nlp; k++) { const PfLoop *L = &a.lp[k]; if (!L->inner || !L->l0 || L->l0 < l0 || L->l1 > l1) continue; int in = pf_looplines(&t, L->l0, L->l1); while (in >= 0 && in != i && l0 == pf_lineof(&t, t.l[in].kw) && l1 == pf_lineof(&t, t.l[in].b1)) in = t.l[in].parent; if (in != i) continue; int p1, s1, w1; pf_simd(&a, L, &p1, &s1, &w1); pk += p1; sc += s1; if (w1 > w) w = w1; found++; }
        pf_p(o, "\n%s:%d: %.110s\n", base, l0, pf_srcline(r->path, l0));
        if (v[i].vec) { if (v[i].bytes) pf_p(o, "  the compiler says: vectorized, %d-byte vectors\n", v[i].bytes); else pf_p(o, "  the compiler says: %s\n", v[i].msg[0]); }
        else pf_p(o, "  not vectorized\n");
        if (found && v[i].vec && !pk && sc) pf_p(o, "  BUT the generated loop has %d floating-point operations on one number at a time and none on vectors: it keeps the order of the additions, so there is no gain from SIMD.\n  why: adding floating-point numbers in another order changes the rounding\n  what to do: if the last digits do not matter, use -ffast-math (or -fassociative-math -fno-signed-zeros -fno-trapping-math), or write several accumulators by hand\n", sc);
        else if (found && pk) pf_p(o, "  generated code: vector operations of up to %d bytes%s\n", w, c && w < c->simd ? " (this processor has wider vectors; gcc and clang prefer 32 bytes on several of them, -mprefer-vector-width=512 changes it: measure both)" : "");
        int adv = 0;
        for (int k = 0; k < v[i].nmsg; k++) {
            const int info = strstr(v[i].msg[k], "loop vectorized using") || strstr(v[i].msg[k], "vectorized loop ("); if (info || (v[i].vec && !strstr(v[i].msg[k], "alias"))) continue;
            int h = -1; for (size_t j = 0; j < sizeof PF_WHY / sizeof PF_WHY[0]; j++) if (strstr(v[i].msg[k], PF_WHY[j].msg)) { h = (int)j; break; }
            if (h < 0 && adv) continue;
            pf_p(o, "  compiler: %s\n", v[i].msg[k]); if (h >= 0 && adv < 2) { pf_p(o, "  why: %s\n  what to do: %s\n", PF_WHY[h].why, PF_WHY[h].fix); adv++; }
        }
        if (!v[i].vec && !v[i].nmsg) pf_p(o, "  the compiler gave no reason%s\n", t.l[i].inner ? " (the loop may have been removed, turned into a library call, or unrolled completely)" : ": it looks at the inner loops first");
    }
    if (!shown) pf_p(o, r->line ? "No loop at line %ld.\n" : "No loops.\n", r->line);
    if (!has) pf_p(o, "\n(the generated code could not be checked: %.200s)\n", g_pf_err);
    pf_asm_free(&a); free(v); pf_text_free(&t); return 1;
}
