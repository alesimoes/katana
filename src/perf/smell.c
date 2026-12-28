/* ---------- perf/smell.c: padroes que costumam custar caro, achados no codigo gerado e no fonte ----------
 * Dois graus: SEEN = esta nas instrucoes que o compilador gerou; POSSIBLE = so o texto do fonte sugere. Nenhum achado e medida: o texto diz
 * o custo da tabela do processador escolhido, e quem decide e profile e compare. */
typedef struct { int line, l1, seen; char what[90], ev[260], why[420], fix[420]; } PfHit;
typedef struct { PfHit v[80]; int n; } PfHits;
static PfHit *pf_hit(PfHits *h, int seen, int line, int l1, const char *what) {
    for (int i = 0; i < h->n; i++) if (h->v[i].line == line && !strcmp(h->v[i].what, what)) return NULL;
    if (h->n >= 80) return NULL;
    PfHit *x = &h->v[h->n++]; memset(x, 0, sizeof *x); x->seen = seen; x->line = line; x->l1 = l1 < line ? line : l1; snprintf(x->what, sizeof x->what, "%s", what); return x;
}
#define PF_SET(f, ...) snprintf(f, sizeof f, __VA_ARGS__)
/* "latencia 11 a 15, uma a cada 6.00 ciclos" */
static void pf_costtxt(const PfVal *v, char *o, size_t cap) {
    if (!v) { snprintf(o, cap, "no published cost"); return; }
    const int L = v->reg > v->mem ? v->reg : v->mem; size_t n = 0; if (L >= 0) n = (size_t)snprintf(o, cap, "latency %d, ", L); if (n < cap) snprintf(o + n, cap - n, "one every %.2f cycles", v->tp ? v->tp / 100.0 : atoi(v->ports) > 1 ? (double)atoi(v->ports) : 1.0);
}
static const PfVal *pf_c1(const PfCpu *c, const char *x86, const char *mn, const char *cls) { return !c ? NULL : c->isa ? mn ? pf_aval(mn, cls, c->col) : NULL : x86 ? pf_xval(x86, c->col) : NULL; }
static void pf_smell_asm(const PfAsm *a, const char *fn, const PfCpu *c, PfHits *h) {
    char k1[90], k2[90]; const char *const cn = c ? c->label : "this processor";
    for (int li = 0; li < a->nlp; li++) {
        const PfLoop *l = &a->lp[li]; if (!l->inner || !l->l0 || l->b - l->a > 1500 || !pf_fn_match(a, l->fn, fn)) continue;
        const int n = l->b - l->a + 1; PfI *x = (PfI *)malloc((size_t)n * sizeof *x); if (!x) return;
        unsigned char w[PF_MAXREG] = {0}, fromload[PF_MAXREG] = {0}; int sd = -1, ds = -1;
        for (int i = 0; i < n; i++) { pf_decode(a, &a->v[l->a + i], c, &x[i]); for (int k = 0; k < x[i].nwr; k++) w[x[i].wr[k]] = 1; }
        for (int i = 0; i < n; i++) {
            const PfIns *q = &a->v[l->a + i]; const PfI *y = &x[i]; const char *m = y->mn; const int ln = q->line > 0 && pf_inmain(a, q) ? q->line : l->l0; PfHit *H;
            const char oc = y->nop ? y->op[0].cls[0] : 0;
            if (!strcmp(m, "div") || !strcmp(m, "idiv") || !strcmp(m, "sdiv") || !strcmp(m, "udiv")) {
                if ((H = pf_hit(h, 1, ln, 0, "integer division in a loop"))) {
                    const int wide = strstr(y->op[0].cls, "64") != NULL || oc == 'x'; pf_costtxt(y->v, k1, sizeof k1); pf_costtxt(pf_c1(c, wide ? "imul r64,r64" : "imul r32,r32", "mul", wide ? "x" : "w"), k2, sizeof k2);
                    PF_SET(H->ev, "%s", q->t); PF_SET(H->why, "On %s this division has %s; a multiplication has %s.%s", cn, k1, k2, wide ? "" : "");
                    if (wide) { char k3[90]; pf_costtxt(pf_c1(c, *m == 'i' ? "idiv r32" : "div r32", m, "w"), k3, sizeof k3); snprintf(H->why + strlen(H->why), sizeof H->why - strlen(H->why), " The same division on 32-bit values has %s.", k3); }
                    PF_SET(H->fix, "If the divisor is the same in the whole loop, compute its reciprocal once and multiply; if it is a power of two use a shift or a mask (x & (n - 1), for unsigned x); if it is a compile-time constant write it as one, and the compiler does this by itself.%s", wide ? " If the values fit in 32 bits, use 32-bit types." : "");
                }
            } else if ((strstr(m, "div") || strstr(m, "sqrt")) && !strstr(m, "rsqrt") && (!a->isa || *m == 'f')) {
                if ((H = pf_hit(h, 1, ln, 0, strstr(m, "sqrt") ? "square root in a loop" : "floating-point division in a loop"))) {
                    pf_costtxt(y->v, k1, sizeof k1); char mk[90]; snprintf(mk, sizeof mk, "%s", y->key); char *d = strstr(mk, "div"); if (d) memcpy(d, "mul", 3); const PfVal *mv = c && !c->isa ? pf_xval(mk, c->col) : c ? pf_aval("fmul", y->op[0].cls, c->col) : NULL; pf_costtxt(mv, k2, sizeof k2);
                    PF_SET(H->ev, "%s", q->t); if (d && mv) PF_SET(H->why, "On %s this instruction has %s; the multiplication has %s.", cn, k1, k2); else PF_SET(H->why, "On %s this instruction has %s, and it does not overlap with the next one.", cn, k1);
                    if (strstr(m, "sqrt")) PF_SET(H->fix, "Compare squared values instead of taking the root; if a few digits are enough, use the reciprocal square root estimate with one correction step."); else PF_SET(H->fix, "If the divisor does not change in the loop, divide once and multiply by the reciprocal: the last digit can change. -ffast-math (-freciprocal-math) lets the compiler do it.");
                }
            }
            if (pf_iscall(a->isa, m) && (H = pf_hit(h, 1, ln, 0, "function call in the innermost loop"))) {
                const char *t = y->nop ? y->op[0].key : ""; const int al = strstr(t, "alloc") || !strncmp(t, "free", 4) || !strncmp(t, "_Zn", 3) || !strncmp(t, "_Zd", 3), len = strstr(t, "strlen") != NULL, io = strstr(t, "printf") || strstr(t, "puts") || strstr(t, "write") || strstr(t, "putc");
                PF_SET(H->ev, "%s", q->t); PF_SET(H->why, "The compiler cannot vectorize across the call, and must keep values in memory or in saved registers around it.");
                if (al) PF_SET(H->fix, "Allocate once before the loop and reuse the memory."); else if (len) PF_SET(H->fix, "Take the length once before the loop; strlen in every iteration makes the loop quadratic."); else if (io) PF_SET(H->fix, "Format into a buffer and write it once after the loop.");
                else PF_SET(H->fix, "If the function is yours, make it visible and static inline (or build with -flto). If it is from the math library, compute it in a separate loop or use a vector version (gcc: -ffast-math with glibc's libmvec; clang: -fveclib=).");
            }
            if (!strcmp(m, "cvtss2sd") || !strcmp(m, "vcvtss2sd")) sd = i; if (!strcmp(m, "cvtsd2ss") || !strcmp(m, "vcvtsd2ss")) ds = i;
            if (a->isa && !strcmp(m, "fcvt") && y->nop == 2) { if (oc == 'd' && y->op[1].cls[0] == 's') sd = i; if (oc == 's' && y->op[1].cls[0] == 'd') ds = i; }
            if (!strncmp(q->t, "lock ", 5) || (!strcmp(m, "xchg") && (y->rdmem || y->wrmem)) || (a->isa && (!strncmp(m, "ldadd", 5) || !strncmp(m, "ldaxr", 5) || !strncmp(m, "ldxr", 4) || !strncmp(m, "cas", 3) || !strncmp(m, "swp", 3)))) {
                if ((H = pf_hit(h, 1, ln, 0, "atomic operation in every iteration"))) {
                    pf_costtxt(y->v, k1, sizeof k1); PF_SET(H->ev, "%s", q->t); PF_SET(H->why, "On %s it has %s with the line already in this core's L1; when another core writes the same line, the line travels between the cores every time and the cost is much higher.", cn, k1);
                    PF_SET(H->fix, "Count in a local variable and do one atomic addition after the loop, or keep one counter per thread, each on its own 64-byte cache line, and add them up at the end.");
                }
            }
            if (strstr(m, "gather") && (H = pf_hit(h, 1, ln, 0, "gather: elements read from scattered addresses"))) {
                pf_costtxt(y->v, k1, sizeof k1); pf_costtxt(pf_c1(c, "vmovups y,m256", NULL, NULL), k2, sizeof k2); PF_SET(H->ev, "%s", q->t); PF_SET(H->why, "On %s this gather has %s, with every element in L1; one 32-byte load has %s. Each element can also miss the cache on its own.", cn, k1, k2);
                PF_SET(H->fix, "Put the elements used together next to each other (sort or copy them once). On processors where the gather is slow, compare with a build that has -mno-avx2 or explicit scalar loads: measure with action=compare.");
            }
            /* desvio que depende de um valor lido no proprio laco */
            const int cond = pf_isbranch(a->isa, m) == 1;
            if (cond && i < n - 1) {
                int src = -1; if (a->isa && (*m == 'c' || *m == 't')) src = i; else for (int j = i - 1; j >= 0 && src < 0; j--) for (int k = 0; k < x[j].nwr; k++) if (x[j].wr[k] == PF_FL) src = j;
                int dep = 0; if (src >= 0) { dep = x[src].rdmem; for (int k = 0; k < x[src].nrd; k++) dep |= fromload[x[src].rd[k]]; if (x[src].acc >= 0) dep |= fromload[x[src].acc]; }
                if (dep && (H = pf_hit(h, 1, ln, 0, "branch that depends on the data"))) {
                    PF_SET(H->ev, "%s ; %s", a->v[l->a + src].t, q->t); PF_SET(H->why, "If the data make it go both ways without a pattern, each wrong guess throws away the work in flight (LLVM's models for Neoverse N1 and V2 use 10 to 11 cycles, for Zen 2 use 17). If it almost always goes the same way, it is nearly free: the code alone does not say which.");
                    PF_SET(H->fix, "Look at the share of missed branches first (action=counters). If it is high: choose with ?: and no writes inside, use a table, or sort or group the data by the condition.");
                }
            }
            for (int k = 0; k < y->nwr; k++) if (y->wr[k] != PF_FL) { int f = y->rdmem; for (int j = 0; j < y->nrd; j++) f |= fromload[y->rd[j]]; fromload[y->wr[k]] = (unsigned char)f; }
            /* mesmo endereco fixo lido e escrito em toda volta */
            if (y->wrmem) {
                const PfOp *mo = NULL; for (int k = 0; k < y->nop; k++) if (y->op[k].kind == PF_MEM) mo = &y->op[k];
                int inv = mo != NULL; for (int k = 0; inv && k < mo->nar; k++) inv = !w[mo->ar[k]];
                int rd = y->rdmem; for (int j = 0; inv && !rd && j < n; j++) if (x[j].rdmem) for (int k = 0; k < x[j].nop; k++) rd |= x[j].op[k].kind == PF_MEM && !strcmp(x[j].op[k].key, mo->key);
                if (inv && rd && strncmp(q->t, "lock", 4) && strcmp(m, "xchg") && (H = pf_hit(h, 1, ln, 0, "a running value kept in memory instead of in a register"))) {
                    PF_SET(H->ev, "%s", q->t); PF_SET(H->why, "The same address is read and written in every iteration: each one waits for the previous write, and nothing can be vectorized. The compiler does this when another pointer in the loop might point to that address, or when the variable is volatile or the build has no optimization.");
                    PF_SET(H->fix, "Accumulate in a local variable and store it once after the loop; or declare the pointers restrict (__restrict in C++).");
                }
            }
        }
        if (sd >= 0 && ds >= 0) {
            const PfIns *q = &a->v[l->a + sd]; PfHit *H = pf_hit(h, 1, q->line > 0 && pf_inmain(a, q) ? q->line : l->l0, 0, "float converted to double and back in every iteration");
            if (H) { pf_costtxt(x[sd].v, k1, sizeof k1); PF_SET(H->ev, "%s ... %s", q->t, a->v[l->a + ds].t); PF_SET(H->why, "A double constant or function (0.1, sqrt, fabs) in a float expression makes the whole expression double. On %s each conversion has %s, and half as many numbers fit in a vector.", cn, k1); PF_SET(H->fix, "Write float constants with f (0.1f) and use the float functions (sqrtf, fabsf)."); }
        }
        int pk, sc, wd; pf_simd(a, l, &pk, &sc, &wd);
        if (!pk && sc >= 1 && c && sd < 0) { PfHit *H = pf_hit(h, 1, l->l0, l->l1, "floating-point loop without vector instructions"); if (H) { PF_SET(H->ev, "%d scalar operations, no vector ones, in %s", sc, a->fn[l->fn].name); PF_SET(H->why, "%s works on up to %d float values per instruction; this loop does one at a time.", cn, c->simd / 4); PF_SET(H->fix, "action=vectorize with this file and line=%d says why the compiler did not do it. Leftover iterations after a vector loop also look like this: check that this is the main loop.", l->l0); } }
        free(x);
    }
}
/* tipo e indices no fonte. [b0, b1) = corpo */
static int pf_idrev(const PfText *t, int p) { while (p > 0 && pf_id(t->s[p - 1])) p--; return p; }
static void pf_cut(const PfText *t, int a, int b, char *o, size_t cap) { size_t n = 0; int sp = 0; for (int i = a; i <= b && (size_t)i < t->n && n + 2 < cap; i++) { if (isspace((unsigned char)t->s[i])) { sp = 1; continue; } if (sp && n) o[n++] = ' '; sp = 0; o[n++] = t->s[i]; } o[n] = 0; }
static void pf_smell_src(const PfText *t, PfHits *h) {
    const char *s = t->s; char e[120];
    for (int li = 0; li < t->nl; li++) {
        const PfSl *l = &t->l[li]; const int l0 = pf_lineof(t, l->kw), l1 = pf_lineof(t, l->b1); PfHit *H;
        /* lista ligada: p = p->x */
        for (int i = l->isfor ? l->h0 : l->b0; i < l->b1; i++) {
            if (s[i] != '=' || s[i + 1] == '=' || (i && strchr("=<>!+-*/|&^%", s[i - 1]))) continue;
            int b = i; while (b > l->kw && isspace((unsigned char)s[b - 1])) b--;
            const int a = pf_idrev(t, b), k = b - a; const int r = pf_ws(t, i + 1);
            if (k <= 0 || strncmp(s + r, s + a, (size_t)k) || strncmp(s + r + k, "->", 2) || (a > 0 && (s[a - 1] == '.' || s[a - 1] == '>'))) continue;
            if (pf_loopat(t, i) != li && !(l->isfor && i < l->h1)) continue;
            if ((H = pf_hit(h, 0, l0, l1, "linked list walked in a loop"))) { pf_cut(t, a, r + k + 12 < (int)t->n ? r + k + 11 : (int)t->n - 1, e, sizeof e); e[strcspn(e, ";)")] = 0; PF_SET(H->ev, "%.200s", e); PF_SET(H->why, "The address of the next element is only known after this one arrives, so the processor cannot fetch ahead; when the nodes are spread in memory every step can be a cache miss."); PF_SET(H->fix, "Keep the elements in an array (or in blocks of several elements per node); if the list must stay, allocate the nodes together from one pool, in the order they are walked."); }
        }
        if (!l->inner || !l->var[0]) continue;
        const char *v = l->var; const size_t vl = strlen(v);
        char ob[60] = ""; int of = 0, multi = 0;      /* campo unico de um vetor de estruturas */
        for (int i = l->b0; i < l->b1; i++) {
            if (s[i] != '[' || i == 0 || !(pf_id(s[i - 1]) || s[i - 1] == ')')) continue;
            int p[6][2], n = 0, q = i; while (n < 6 && s[q] == '[') { const int c = pf_close(t, q); p[n][0] = q + 1; p[n++][1] = c; q = pf_ws(t, c + 1); }
            const int a = pf_idrev(t, i); int at = -1; for (int k = 0; k < n; k++) if (pf_hasid(t, p[k][0], p[k][1], v)) at = k;
            const char *const out = l->parent >= 0 ? t->l[l->parent].var : "";
            if (n >= 2 && at >= 0 && at < n - 1 && !pf_hasid(t, p[n - 1][0], p[n - 1][1], v)) {
                const int sw = *out && pf_hasid(t, p[n - 1][0], p[n - 1][1], out);
                if ((H = pf_hit(h, 0, pf_lineof(t, i), 0, "array walked across its rows"))) { pf_cut(t, a, p[n - 1][1], e, sizeof e); PF_SET(H->ev, "%s, and the innermost loop moves %s", e, v); PF_SET(H->why, "Each iteration jumps a whole row, so it uses one element of each 64-byte cache line it reads (a line has 16 floats or 8 doubles) and a new page every few rows."); if (sw) PF_SET(H->fix, "Swap the two loops, so that %s, the last index, is the innermost one; if the other order is needed too, work in blocks that fit in L1 or L2.", out); else PF_SET(H->fix, "Make the innermost loop walk the last index, store the transposed array, or work in blocks that fit in L1 or L2."); }
            } else if (n == 1 && at == 0) {
                /* i * n dentro do indice: anda n elementos por vez */
                for (int k = p[0][0]; k < p[0][1]; k++) {
                    if (strncmp(s + k, v, vl) || pf_id(s[k + (int)vl]) || (k && pf_id(s[k - 1]))) continue;
                    int r = pf_ws(t, k + (int)vl), z = k; while (z > p[0][0] && isspace((unsigned char)s[z - 1])) z--;
                    int fa = -1, fb = -1; if (s[r] == '*') { fa = pf_ws(t, r + 1); fb = fa; while (pf_id(s[fb])) fb++; } else if (z > p[0][0] && s[z - 1] == '*') { fb = z - 1; while (fb > p[0][0] && isspace((unsigned char)s[fb - 1])) fb--; fa = pf_idrev(t, fb); }
                    if (fa < 0 || fb <= fa || (isdigit((unsigned char)s[fa]) && atoi(s + fa) < 16)) continue;
                    if ((H = pf_hit(h, 0, pf_lineof(t, i), 0, "array walked with a stride"))) { pf_cut(t, a, p[0][1], e, sizeof e); char f[48]; snprintf(f, sizeof f, "%.*s", fb - fa < 40 ? fb - fa : 40, s + fa); PF_SET(H->ev, "%s, and the innermost loop moves %s", e, v); PF_SET(H->why, "Each iteration jumps %s elements: when that is a cache line (64 bytes) or more, every access reads a new line and uses one element of it.", f); if (*out && pf_hasid(t, p[0][0], p[0][1], out)) PF_SET(H->fix, "Swap the two loops, so that the innermost one moves %s; if that is not possible, work in blocks that fit in L1 or L2.", out); else PF_SET(H->fix, "Make the innermost loop move one element at a time, or copy the column to a buffer first."); }
                    break;
                }
                /* indice lido de outro vetor */
                const char *in = memchr(s + p[0][0], '[', (size_t)(p[0][1] - p[0][0])); if (in && (H = pf_hit(h, 0, pf_lineof(t, i), 0, "index read from memory"))) { pf_cut(t, a, p[0][1], e, sizeof e); PF_SET(H->ev, "%s", e); PF_SET(H->why, "The addresses follow the data, not the loop: the hardware cannot fetch ahead, and each access may miss the cache when the array is larger than it."); PF_SET(H->fix, "Sort or group the indexes so that near ones come together; a software prefetch some iterations ahead can help when the array is much larger than the last cache: measure it."); }
                /* a[i].x: so um campo usado */
                if (s[q] == '.' && p[0][1] - p[0][0] == (int)vl) { char fld[60]; int z = pf_ws(t, q + 1), y = z; while (pf_id(s[y])) y++; snprintf(fld, sizeof fld, "%.*s.%.*s", i - a < 28 ? i - a : 28, s + a, y - z < 28 ? y - z : 28, s + z); if (!*ob) { snprintf(ob, sizeof ob, "%s", fld); of = pf_lineof(t, i); } else if (strcmp(ob, fld)) multi = 1; }
                else if (s[q] == '.' || s[q] == '-') multi = 1;
            }
        }
        if (*ob && !multi && (H = pf_hit(h, 0, of, 0, "one field of an array of structures"))) { PF_SET(H->ev, "%s is the only field this loop uses", ob); PF_SET(H->why, "The other fields come along in every 64-byte cache line and are thrown away, and vector loads cannot take the field from several elements at once."); PF_SET(H->fix, "If the structure is larger than the field by several times, keep this field in an array of its own (structure of arrays)."); }
    }
    /* falso compartilhamento: vetor indexado pela thread, e estruturas com varios atomicos juntos */
    static const char *const tid[] = {"tid", "thread_id", "threadid", "thread_num", "thread", "thr", "worker", "worker_id", "wid", "cpu", "core", "rank", "omp_get_thread_num", NULL};
    for (int i = 1; (size_t)i < t->n; i++) if (s[i] == '[' && pf_id(s[i - 1])) {
        const int c = pf_close(t, i); int k = 0; const int z0 = pf_ws(t, i + 1); int z1 = z0; while (pf_id(s[z1])) z1++;
        for (; tid[k]; k++) if ((int)strlen(tid[k]) == z1 - z0 && !strncmp(s + z0, tid[k], (size_t)(z1 - z0))) break;
        if (!tid[k]) continue;
        int q = pf_ws(t, c + 1); const int fld = s[q] == '.'; if (fld) { q = pf_ws(t, q + 1); while (pf_id(s[q])) q++; q = pf_ws(t, q); }
        const int upd = (s[q] == '+' && s[q + 1] == '+') || (strchr("+-|&^*", s[q]) && s[q] && s[q + 1] == '='); const int lp = pf_loopat(t, i); PfHit *H; if (!upd || lp < 0) continue;
        if ((H = pf_hit(h, 0, pf_lineof(t, i), 0, "false sharing: counters of several threads in one cache line"))) { pf_cut(t, pf_idrev(t, i), q + 1, e, sizeof e); PF_SET(H->ev, "%s inside a loop", e); PF_SET(H->why, "Neighbouring elements belong to different threads but share a 64-byte line, so each write takes the line away from the other cores%s.", fld ? ", unless the structure is aligned to 64 bytes" : ""); PF_SET(H->fix, "Accumulate in a local variable and store it once at the end; or give each thread its own line: struct { _Alignas(64) long n; } c[THREADS]. With hardware counters allowed, \"perf c2c record\" shows the lines that are really fought over."); }
    }
    for (int i = 0; (size_t)i < t->n; i++) if (pf_isword(t, i, "struct") || pf_isword(t, i, "class")) {
        int b = i; while ((size_t)b < t->n && s[b] != '{' && s[b] != ';' && s[b] != '(' && s[b] != ')') b++;
        if ((size_t)b >= t->n || s[b] != '{') continue;
        const int c = pf_close(t, b); int at = 0, al = 0; char nm[2][40] = {"", ""};
        for (int j = i; j < c; j++) { if (!strncmp(s + j, "lignas", 6) || !strncmp(s + j, "aligned", 7) || !strncasecmp(s + j, "pad", 3)) al = 1; }
        for (int j = b + 1; j < c; ) { int z = j; while (z < c && s[z] != ';') { if (s[z] == '{') z = pf_close(t, z); z++; } char m[160]; pf_cut(t, j, z - 1, m, sizeof m); if (!strchr(m, '(') || strstr(m, "_Atomic(")) if (strstr(m, "_Atomic") || strstr(m, "atomic<") || strstr(m, "atomic_") || strstr(m, "pthread_mutex_t") || strstr(m, "pthread_spinlock_t")) { if (at < 2) { const char *g = m + strlen(m); while (g > m && pf_id(g[-1])) g--; snprintf(nm[at], sizeof nm[0], "%.39s", g); } at++; } j = z + 1; }
        PfHit *H; if (at >= 2 && !al && (H = pf_hit(h, 0, pf_lineof(t, i), pf_lineof(t, c), "false sharing: several atomics or locks side by side"))) { PF_SET(H->ev, "%s and %s in the same structure", nm[0], nm[1]); PF_SET(H->why, "Fields used by different threads that sit in the same 64-byte line slow each other down even when nobody reads the other's field. It costs nothing if the same thread uses them all."); PF_SET(H->fix, "Put _Alignas(64) (alignas(64) in C++) on each field written by a different thread; for example the head and the tail of a queue."); }
        i = b;
    }
}
static int pf_hitcmp(const void *a, const void *b) { const PfHit *x = (const PfHit *)a, *y = (const PfHit *)b; return x->line != y->line ? x->line - y->line : y->seen - x->seen; }
static void pf_hits_show(PfHits *h, const char *path, const PfCpu *c, long line, long limit, PfOut *o) {
    qsort(h->v, (size_t)h->n, sizeof h->v[0], pf_hitcmp); int k = 0;
    for (int i = 0; i < h->n; i++) {
        const PfHit *x = &h->v[i]; if (line && (line < x->line || line > x->l1)) continue;
        if (k >= limit) { pf_p(o, "\n... more findings: pass function=, line= or a larger limit=\n"); break; }
        k++; pf_p(o, "\n%s:%d: %s: %s\n    %.150s\n  evidence: %s\n  why: %s\n  what to do: %s\n", pf_base(path), x->line, x->seen ? "SEEN in the generated code" : "POSSIBLE, from the source text", x->what, pf_srcline(path, x->line), x->ev, x->why, x->fix);
    }
    if (!k) pf_p(o, "\nNo known costly pattern%s. That is not proof that the code is fast: action=profile shows where the time goes.\n", line ? " at that line" : "");
    else if (c) pf_p(o, "\nCosts quoted above: %s. They are per instruction, not a measurement of this program.\n", pf_src(c));
}
static int pf_check(const PfReq *r, const PfCpu *c, PfOut *o) {
    PfAsm a; if (!pf_asm_load(&a, r, c)) { pf_asm_free(&a); return 0; }
    if (r->function && *r->function && !pf_fn_any(&a, r->function)) { pf_asm_free(&a); return 0; }
    PfHits *h = (PfHits *)calloc(1, sizeof *h); if (!h) { pf_asm_free(&a); return pf_err("out of memory"); }
    const char *src = a.bin || !strcasecmp(pf_ext(r->path), "s") ? a.mainf >= 0 ? a.file[a.mainf] : r->path : r->path;
    pf_smell_asm(&a, r->function, c, h);
    PfText t; char keep[sizeof g_pf_err]; memcpy(keep, g_pf_err, sizeof keep); const int has = !(r->function && *r->function) && (!strcmp(pf_ext(src), "c") || pf_iscpp(src) || !strcmp(pf_ext(src), "h")) && pf_text_load(&t, src);
    if (has) { pf_smell_src(&t, h); pf_text_free(&t); } else memcpy(g_pf_err, keep, sizeof keep);
    pf_p(o, "Costly patterns in %s, for %s\nCommand: %s\n", pf_base(src), c ? c->label : "no particular processor", a.cmd);
    if (r->function && *r->function) pf_p(o, "Only the generated code of %s was read (the checks on the source text cover whole files: call without function).\n", r->function);
    pf_hits_show(h, src, c, r->line, r->limit > 0 ? r->limit : 20, o); free(h); pf_asm_free(&a); return 1;
}
