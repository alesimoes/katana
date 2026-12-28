/* ---------- perf/asm.c: assembly do compilador (-S) ou de um binario pronto (objdump), com funcoes, linhas do fonte, lacos e operandos ----------
 * x86 sempre em sintaxe Intel; AArch64 na sintaxe da Arm. O texto fica na memoria e cada instrucao aponta para ele. */
typedef struct { char *t; int fn, file, line, target, inl; uint64_t addr; } PfIns;      /* target: indice da instrucao de destino de um desvio, -1 se fora; inl: veio de asm embutido */
typedef struct { char name[200]; int a, b; } PfFn;                                      /* instrucoes [a, b) */
typedef struct { int fn, a, b, inner, l0, l1; } PfLoop;                                 /* instrucoes [a, b]; linhas do arquivo principal */
typedef struct { const char *s; int i; } PfLab;
typedef struct {
    char *buf; PfIns *v; int n, cap; PfFn *fn; int nfn, cfn; PfLoop *lp; int nlp, clp; char (*file)[512]; int nfile, cfile, mainf;
    int isa, bin, inl; char cmd[1400];
} PfAsm;
static void pf_asm_free(PfAsm *a) { free(a->buf); free(a->v); free(a->fn); free(a->lp); free(a->file); memset(a, 0, sizeof *a); }
static int pf_grow(void **p, int *cap, int n, size_t sz) {
    if (n < *cap) return 1;
    const int c = *cap ? *cap * 2 : 256; void *q = realloc(*p, (size_t)c * sz); if (!q) return pf_err("out of memory");
    *p = q; *cap = c; return 1;
}
static int pf_labcmp(const void *a, const void *b) { const PfLab *x = (const PfLab *)a, *y = (const PfLab *)b; const int c = strcmp(x->s, y->s); return c ? c : x->i - y->i; }
/* mnemonico em o; devolve o inicio dos operandos */
static const char *pf_mn(const char *t, char *o, size_t cap) {
    size_t n = 0; const char *p = t;
    for (;;) {
        n = 0; while (*p && *p != ' ' && n + 1 < cap) o[n++] = *p++;
        o[n] = 0; while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
        if (!strcmp(o, "notrack") || !strcmp(o, "bnd") || !strcmp(o, "{vex}") || !strcmp(o, "{evex}")) { if (*p) continue; }
        return p;
    }
}
static int pf_isbranch(int isa, const char *m) {      /* 1 = condicional, 2 = incondicional, 0 = nao e desvio dentro da funcao */
    if (!isa) return !strcmp(m, "jmp") ? 2 : *m == 'j' ? 1 : 0;
    if (!strcmp(m, "b")) return 2;
    return !strncmp(m, "b.", 2) || !strcmp(m, "cbz") || !strcmp(m, "cbnz") || !strcmp(m, "tbz") || !strcmp(m, "tbnz") ||
           (*m == 'b' && strlen(m) == 3 && strstr("beq bne blt ble bgt bge bhi bhs blo bls bcs bcc bmi bpl bvs bvc", m)) || !strcmp(m, "b.any") ? 1 : 0;
}
static int pf_iscall(int isa, const char *m) { return !isa ? !strcmp(m, "call") : !strcmp(m, "bl") || !strcmp(m, "blr"); }
static void pf_norm(char *s) {      /* minusculas so no mnemonico e nos nomes de tamanho e registrador; espacos unicos */
    char *o = s; int sp = 0; while (*s == ' ' || *s == '\t') s++;
    for (; *s; s++) { if (*s == ' ' || *s == '\t') { sp = 1; continue; } if (sp && o[-1] != ',') *o++ = ' '; sp = 0; *o++ = *s; }
    *o = 0;
}
static int pf_file(PfAsm *a, int num, const char *nm) {
    while (a->nfile <= num) { if (!pf_grow((void **)&a->file, &a->cfile, a->nfile, sizeof *a->file)) return 0; a->file[a->nfile++][0] = 0; }
    snprintf(a->file[num], sizeof a->file[num], "%s", nm); return 1;
}
static int pf_add(PfAsm *a, char *t, int file, int line, uint64_t addr, int inl) {
    if (a->n >= 400000) return pf_err("more than 400000 instructions: pass function= or a smaller file");
    if (!pf_grow((void **)&a->v, &a->cap, a->n, sizeof *a->v)) return 0;
    PfIns *i = &a->v[a->n++]; i->t = t; i->fn = a->nfn - 1; i->file = file; i->line = line; i->target = -1; i->addr = addr; i->inl = inl; return 1;
}
static int pf_newfn(PfAsm *a, const char *nm) {
    if (a->nfn) a->fn[a->nfn - 1].b = a->n;
    if (!pf_grow((void **)&a->fn, &a->cfn, a->nfn, sizeof *a->fn)) return 0;
    PfFn *f = &a->fn[a->nfn++]; snprintf(f->name, sizeof f->name, "%s", nm); f->a = f->b = a->n; return 1;
}
/* "10 "dir" "nome" md5 ..." de .file */
static void pf_dotfile(PfAsm *a, char *p) {
    char *e; const long k = strtol(p, &e, 10); if (e == p || k < 0 || k > 5000) return;
    char s[2][400] = {"", ""}; int n = 0;
    while (n < 2 && (e = strchr(e, '"'))) { char *f = strchr(e + 1, '"'); if (!f) break; snprintf(s[n++], sizeof s[0], "%.*s", (int)(f - e - 1), e + 1); e = f + 1; }
    char r[820]; if (n == 2 && s[1][0] != '/') snprintf(r, sizeof r, "%s/%s", s[0], s[1]); else snprintf(r, sizeof r, "%s", n == 2 ? s[1] : s[0]);
    if (n) pf_file(a, (int)k, r);
}
static int pf_parse_s(PfAsm *a) {
    int file = 0, line = 0, inl = 0, nl = 0, cl = 0, ok = 1; PfLab *lb = NULL; char *next, *fnames = (char *)calloc(1, 1 << 16); size_t fnn = 0;
    if (!fnames) return pf_err("out of memory");
    for (char *l = a->buf; l && ok; l = next) {
        next = strchr(l, '\n'); if (next) *next++ = 0;
        while (*l == ' ' || *l == '\t') l++;
        if (*l == '#') { if (!strncmp(l, "#APP", 4)) inl = 1; else if (!strncmp(l, "#NO_APP", 7)) inl = 0; continue; }
        if (!strncmp(l, "//APP", 5) || !strncmp(l, "// APP", 6)) { inl = 1; continue; }
        if (!strncmp(l, "//NO_APP", 8) || !strncmp(l, "// NO_APP", 9)) { inl = 0; continue; }
        if (*l == '.' && l[1] != 'L' && !strchr(l, ':')) {
            if (!strncmp(l, ".loc", 4) && isspace((unsigned char)l[4])) sscanf(l + 5, "%d %d", &file, &line);
            else if (!strncmp(l, ".file", 5)) pf_dotfile(a, l + 5);
            else if (!strncmp(l, ".type", 5) && strstr(l, "function")) {      /* o rotulo seguinte com este nome abre a funcao */
                char nm[200]; if (sscanf(l + 5, " %199[^, \t]", nm) == 1) { const size_t k = strlen(nm) + 2; if (fnn + k + 1 < 1 << 16) fnn += (size_t)snprintf(fnames + fnn, (1 << 16) - fnn, "%s\n", nm); else { fnn = (size_t)snprintf(fnames, 1 << 16, "%s\n", nm); } }
            }
            continue;
        }
        char *q = l; int str = 0;
        for (; *q; q++) { if (*q == '"') str = !str; if (!str && ((!a->isa && *q == '#') || (a->isa && *q == '/' && q[1] == '/'))) { *q = 0; break; } }
        for (;;) {
            size_t k = strcspn(l, ": \t\"[,"); if (*l == '"') { char *e = strchr(l + 1, '"'); k = e ? (size_t)(e - l) + 1 : k; }
            if (l[k] != ':' || !k) break;
            l[k] = 0; if (!pf_grow((void **)&lb, &cl, nl, sizeof *lb)) { ok = 0; break; }
            lb[nl].s = l; lb[nl++].i = a->n;
            char key[210]; snprintf(key, sizeof key, "%.200s\n", l); const char *h = strncmp(l, ".L", 2) ? strstr(fnames, key) : NULL;
            if (h && (h == fnames || h[-1] == '\n')) ok = pf_newfn(a, l);
            l += k + 1; while (*l == ' ' || *l == '\t') l++;
        }
        if (!ok || !*l || *l == '.') continue;
        pf_norm(l); if (!*l) continue;
        if (!a->nfn && !(ok = pf_newfn(a, "(start)"))) break;
        ok = pf_add(a, l, file, line, 0, inl);
    }
    free(fnames);
    if (a->nfn) a->fn[a->nfn - 1].b = a->n;
    if (ok) {
        if (nl) qsort(lb, (size_t)nl, sizeof *lb, pf_labcmp);
        for (int i = 0; i < a->n; i++) {
            char m[32]; const char *p = pf_mn(a->v[i].t, m, sizeof m); if (!pf_isbranch(a->isa, m)) continue;
            const char *c = strrchr(p, ','); if (c) p = c + 1; while (*p == ' ') p++;
            char nm[210]; snprintf(nm, sizeof nm, "%.*s", (int)strcspn(p, " "), p); PfLab k = { nm, -1 };
            int lo = 0, hi = nl; while (lo < hi) { const int md = (lo + hi) / 2; if (pf_labcmp(&lb[md], &k) < 0) lo = md + 1; else hi = md; }
            int best = -1; for (; lo < nl && !strcmp(lb[lo].s, nm); lo++) best = lb[lo].i;
            if (best >= 0 && best < a->n && a->v[best].fn == a->v[i].fn) a->v[i].target = best;
        }
    }
    free(lb); return ok;
}
static int pf_parse_dump(PfAsm *a) {
    int file = -1, line = 0, ok = 1; char *next;
    for (char *l = a->buf; l && ok; l = next) {
        next = strchr(l, '\n'); if (next) *next++ = 0;
        char *e; const uint64_t ad = strtoull(l, &e, 16);
        if (e != l && *e == ' ' && e[1] == '<') { char *g = strrchr(e, '>'); if (g && g[1] == ':') { *g = 0; ok = pf_newfn(a, e + 2); file = -1; line = 0; } continue; }
        if (e != l && *e == ':' && (l[0] == ' ' || isxdigit((unsigned char)l[0]))) {
            char *t = e + 1, *c = strstr(t, a->isa ? "//" : " #"); if (c) *c = 0;
            pf_norm(t); if (!*t || *t == '.' || !strcmp(t, "(bad)")) continue;
            if (!a->nfn && !(ok = pf_newfn(a, "(start)"))) break;
            ok = pf_add(a, t, file, line, ad, 0); continue;
        }
        char *c = strrchr(l, ':'); if (!c || c == l || !isdigit((unsigned char)c[1])) continue;      /* "/pasta/a.c:12 (discriminator 1)" */
        *c = 0; line = atoi(c + 1); if (file >= 0 && !strcmp(a->file[file], l)) continue;
        for (file = 0; file < a->nfile && strcmp(a->file[file], l); file++) ;
        if (file == a->nfile) ok = pf_file(a, a->nfile, l);
    }
    if (a->nfn) a->fn[a->nfn - 1].b = a->n;
    for (int i = 0; ok && i < a->n; i++) {
        char m[32]; const char *p = pf_mn(a->v[i].t, m, sizeof m); if (!pf_isbranch(a->isa, m)) continue;
        const char *c = strrchr(p, ','); if (c) p = c + 1; const uint64_t to = strtoull(p, NULL, 16); const PfFn *f = &a->fn[a->v[i].fn];
        int lo = f->a, hi = f->b; while (lo < hi) { const int md = (lo + hi) / 2; if (a->v[md].addr < to) lo = md + 1; else hi = md; }
        if (lo < f->b && a->v[lo].addr == to) a->v[i].target = lo;
    }
    return ok;
}
static int pf_loopcmp(const void *a, const void *b) { const PfLoop *x = (const PfLoop *)a, *y = (const PfLoop *)b; return x->a != y->a ? x->a - y->a : y->b - x->b; }
static int pf_loops(PfAsm *a) {
    for (int i = 0; i < a->n; i++) {
        const int t = a->v[i].target; if (t < 0 || t > i) continue;
        int k = -1; for (int j = a->nlp - 1; j >= 0 && j > a->nlp - 200; j--) if (a->lp[j].a == t) { k = j; break; }      /* mesmo inicio: um laco so, ate o ultimo desvio */
        if (k >= 0) { a->lp[k].b = i; continue; }
        if (!pf_grow((void **)&a->lp, &a->clp, a->nlp, sizeof *a->lp)) return 0;
        PfLoop *l = &a->lp[a->nlp++]; memset(l, 0, sizeof *l); l->fn = a->v[i].fn; l->a = t; l->b = i; l->inner = 1;
    }
    if (a->nlp) qsort(a->lp, (size_t)a->nlp, sizeof *a->lp, pf_loopcmp);
    for (int i = 0; i < a->nlp; i++) {
        PfLoop *l = &a->lp[i];
        for (int j = i + 1; j < a->nlp && a->lp[j].a <= l->b; j++) if (a->lp[j].b <= l->b) { l->inner = 0; break; }
        for (int k = l->a; k <= l->b; k++) if (a->v[k].file == a->mainf && a->v[k].line > 0) { if (!l->l0 || a->v[k].line < l->l0) l->l0 = a->v[k].line; if (a->v[k].line > l->l1) l->l1 = a->v[k].line; }
    }
    return 1;
}
/* ---- comando ---- */
/* palavras de flags, cada uma entre aspas; recusa as que fazem o compilador executar outro programa ou ler opcoes de um arquivo */
static int pf_flags(const char *f, char *o, size_t cap) {
    size_t n = 0; o[0] = 0;
    static const char *const bad[] = {"-wrapper", "-fplugin", "-specs", "--specs", "-B", "@", "-Xclang", "-load", "-o", "-fuse-ld", "--config", "-Clinker", "-ld-path", "--ld-path", NULL};
    for (const char *p = f ? f : ""; *p; ) {
        while (isspace((unsigned char)*p)) p++;
        const size_t k = strcspn(p, " \t\r\n"); if (!k) break;
        char w[600], q[700]; if (k >= sizeof w) return pf_err("a flag is too long");
        memcpy(w, p, k); w[k] = 0; p += k;
        if (w[0] != '-') return pf_err("flags takes compiler options only; \"%.80s\" is not one (write -Idir and -DNAME=1 as one word)", w);
        for (int i = 0; bad[i]; i++) if (!strncmp(w, bad[i], strlen(bad[i]))) return pf_err("the option %.80s is not accepted here", w);
        if (strpbrk(w, "'\"`$\\;|&<>")) return pf_err("the option %.80s has a character that is not accepted here", w);
        if (!pf_q(w, q, sizeof q) || n + strlen(q) + 2 >= cap) return pf_err("too many flags");
        n += (size_t)snprintf(o + n, cap - n, " %s", q);
    }
    return 1;
}
static int pf_elf(const char *path, int *isa) {      /* 1 = ELF; isa 0 x86-64, 1 AArch64, -1 outro */
    unsigned char h[20]; FILE *f = fopen(path, "rb"); const size_t k = f ? fread(h, 1, sizeof h, f) : 0; if (f) fclose(f);
    if (k < 20 || memcmp(h, "\177ELF", 4)) return 0;
    const int m = h[18] | h[19] << 8; *isa = m == 62 ? 0 : m == 183 ? 1 : -1; return 1;
}
static const char *pf_ext(const char *p) { const char *e = strrchr(pf_base(p), '.'); return e ? e + 1 : ""; }
static int pf_iscpp(const char *path) { const char *e = pf_ext(path); return !strcmp(e, "cc") || !strcmp(e, "cpp") || !strcmp(e, "cxx") || !strcmp(e, "C") || !strcmp(e, "c++"); }
/* compilador: o pedido, ou o gcc/clang que houver para a arquitetura. clang = 1 quando as mensagens sao as do clang */
static int pf_cc(const PfReq *r, const PfCpu *c, char *cc, size_t cap, int *clang) {
    const int xx = pf_iscpp(r->path), arm = c && c->isa == 1;
#ifdef __aarch64__
    const int cross = !arm;
#else
    const int cross = arm;
#endif
    if (r->compiler && *r->compiler) {
        if (strspn(r->compiler, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+-./") != strlen(r->compiler) || r->compiler[0] == '-') return pf_err("compiler must be the name or the path of a C or C++ compiler");
        const char *b = pf_base(r->compiler); if (!strstr(b, "gcc") && !strstr(b, "g++") && !strstr(b, "clang") && strcmp(b, "cc") && strcmp(b, "c++")) return pf_err("compiler must be a gcc or a clang, not %.80s", r->compiler);
        if (!pf_which(r->compiler)) return pf_err("the compiler %.200s was not found", r->compiler);
        *clang = strstr(b, "clang") != NULL; snprintf(cc, cap, "%s%s", r->compiler, *clang && cross ? arm ? " --target=aarch64-linux-gnu" : " --target=x86_64-linux-gnu" : ""); return 1;
    }
    const char *const g = cross ? arm ? xx ? "aarch64-linux-gnu-g++" : "aarch64-linux-gnu-gcc" : xx ? "x86_64-linux-gnu-g++" : "x86_64-linux-gnu-gcc" : xx ? "g++" : "gcc";
    *clang = 0; if (pf_which(g)) { snprintf(cc, cap, "%s", g); return 1; }
    *clang = 1; const char *const k = xx ? "clang++" : "clang";
    if (pf_which(k)) { snprintf(cc, cap, "%s%s", k, cross ? arm ? " --target=aarch64-linux-gnu" : " --target=x86_64-linux-gnu" : ""); return 1; }
    return pf_err("no compiler found: %s or %s", g, k);
}
/* opcoes comuns: nivel (O3 se o pedido nao diz) e processador */
static int pf_ccopts(const PfReq *r, const PfCpu *c, int clang, char *o, size_t cap) {
    char f[3000]; if (!pf_flags(r->flags, f, sizeof f)) return 0;
    char m[80] = " -march=native"; if (c || strstr(f, "'-march=") || strstr(f, "'-mcpu=")) m[0] = 0;
    if (c && !strstr(f, "'-march=") && !strstr(f, "'-mcpu=")) snprintf(m, sizeof m, " %s=%s", c->isa ? "-mcpu" : "-march", clang ? c->clang : c->gcc);
    if ((size_t)snprintf(o, cap, "%s%s%s", strstr(f, "'-O") ? "" : " -O3", m, f) >= cap) return pf_err("too many flags");
    return 1;
}
static int pf_tmp(char *t, size_t cap) { const char *d = getenv("TMPDIR"); snprintf(t, cap, "%s/katana-perf-XXXXXX", d && *d ? d : "/tmp"); const int fd = mkstemp(t); if (fd < 0) return pf_err("cannot create a temporary file: %s", strerror(errno)); close(fd); return 1; }
/* executa cc com a saida de erro separada; devolve a saida normal */
static char *pf_ccrun(const char *cmd, int want_err) {
    char t[300], q[340]; if (!pf_tmp(t, sizeof t)) return NULL;
    pf_q(t, q, sizeof q); const size_t k = strlen(cmd) + 800; char *c = (char *)malloc(k); int rc = -1; if (!c) { unlink(t); return NULL; }
    snprintf(c, k, want_err ? "{ %s; } 2>%s >/dev/null" : "{ %s; } 2>%s", cmd, q); char *o = PF_SH(c, 180, (size_t)96 << 20, &rc);
    size_t n = 0; char *e = pf_slurp(t, (size_t)64 << 20, &n); unlink(t); free(c);
    if (rc != 0) {
        const char *w = e ? strstr(e, "error") : NULL; if (w) while (w > e && w[-1] != '\n') w--;
        pf_err("%s (exit code %d): %.420s", rc == 124 ? "the command took more than 180 s" : "it did not compile", rc, w ? w : e && *e ? e : "no message"); free(o); free(e); return NULL;
    }
    if (want_err) { free(o); return e; }
    free(e); return o;
}
/* le o assembly de r->path para o processador c. Fonte C/C++: compila; .s: le; binario ou .o: objdump */
static int pf_asm_load(PfAsm *a, const PfReq *r, const PfCpu *c) {
    memset(a, 0, sizeof *a); a->mainf = -1; char q[2100], op[3300], cc[300]; int isa = 0, clang = 0;
    if (!r->path || !*r->path) return pf_err("path is missing: a C or C++ source, an assembly file (.s) or a compiled program");
    struct stat st; if (stat(r->path, &st) != 0) return pf_err("cannot open %.300s: %s", r->path, strerror(errno));
    if (!S_ISREG(st.st_mode)) return pf_err("%.300s is not a file", r->path);
    char full[1024]; if (*r->path == '-') snprintf(full, sizeof full, "./%.1000s", r->path); else snprintf(full, sizeof full, "%.1020s", r->path);
    if (!pf_q(full, q, sizeof q)) return pf_err("the path is too long");
    const char *e = pf_ext(r->path); int ok;
    if (pf_elf(r->path, &isa)) {
        if (isa < 0) return pf_err("only x86-64 and AArch64 programs are read here");
        const char *od = "objdump";
#ifdef __aarch64__
        if (!isa) od = "x86_64-linux-gnu-objdump";
#else
        if (isa) od = "aarch64-linux-gnu-objdump";
#endif
        if (!pf_which(od)) od = "llvm-objdump";
        if (!pf_which(od)) return pf_err("reading a compiled program needs objdump (package binutils); or pass the source file");
        char fn[500] = "", fq[450]; if (r->function && *r->function && od[0] != 'l') { if (!pf_q(r->function, fq, sizeof fq)) return pf_err("the function name is too long"); snprintf(fn, sizeof fn, " --disassemble=%s", fq); }
        snprintf(a->cmd, sizeof a->cmd, "%s -d -l --no-show-raw-insn%s%s %.600s", od, isa ? "" : " -M intel", fn, q); a->isa = isa; a->bin = 1;
        if (!(a->buf = pf_ccrun(a->cmd, 0))) return 0;
        ok = pf_parse_dump(a);
    } else {
        a->isa = c ? c->isa : 0;
        if (!strcasecmp(e, "s")) {
            size_t n; if (!(a->buf = pf_slurp(r->path, (size_t)96 << 20, &n))) return 0;
            snprintf(a->cmd, sizeof a->cmd, "%s, as written", pf_base(r->path));
            if (!a->isa && !strstr(a->buf, ".intel_syntax")) return pf_err("this x86 assembly file is in AT&T syntax; pass the C source or the compiled object instead (gcc -c %.200s), which are read in Intel syntax", r->path);
        } else {
            if (strcmp(e, "c") && !pf_iscpp(r->path)) return pf_err("only C and C++ sources (.c, .cc, .cpp, .cxx), assembly (.s) and compiled programs are read; for another language pass the compiled program, built with debug information");
            if (!pf_cc(r, c, cc, sizeof cc, &clang) || !pf_ccopts(r, c, clang, op, sizeof op)) return 0;
            if ((size_t)snprintf(a->cmd, sizeof a->cmd, "%s%s -g1 -S%s -o - %s", cc, op, a->isa ? "" : " -masm=intel", q) >= sizeof a->cmd) return pf_err("too many flags");
            if (!(a->buf = pf_ccrun(a->cmd, 0))) return 0;
        }
        ok = pf_parse_s(a);
    }
    if (!ok) return 0;
    if (!a->n) return pf_err("no instructions found%s%.100s", r->function && *r->function ? " for the function " : "", r->function ? r->function : "");
    /* arquivo principal: o que tem o nome pedido; num binario, o da funcao pedida ou o mais frequente */
    if (!a->bin) { for (int i = 0; i < a->nfile && a->mainf < 0; i++) if (!strcmp(pf_base(a->file[i]), pf_base(r->path))) a->mainf = i; }
    else if (a->nfile) { int *h = (int *)calloc((size_t)a->nfile, sizeof *h); if (h) { for (int i = 0; i < a->n; i++) if (a->v[i].file >= 0) h[a->v[i].file]++; a->mainf = 0; for (int i = 1; i < a->nfile; i++) if (h[i] > h[a->mainf]) a->mainf = i; free(h); } }
    return pf_loops(a);
}
/* mesmo arquivo pode ter dois numeros em .file (gcc: 0 e 1) */
static int pf_inmain(const PfAsm *a, const PfIns *i) { return a->mainf >= 0 && i->file >= 0 && i->file < a->nfile && (i->file == a->mainf || !strcmp(pf_base(a->file[i->file]), pf_base(a->file[a->mainf]))); }
/* funcao pelo nome: exato, sem o sufixo do compilador (.constprop, .cold), depois pedaco do nome (C++) */
static int pf_fn_match(const PfAsm *a, int f, const char *want) {
    if (!want || !*want) return 1;
    const char *n = a->fn[f].name; const size_t k = strlen(want); if (!strcmp(n, want) || (!strncmp(n, want, k) && n[k] == '.')) return 1;
    for (int i = 0; i < a->nfn; i++) if (!strcmp(a->fn[i].name, want)) return 0;
    return strstr(n, want) != NULL;
}
static int pf_fn_any(const PfAsm *a, const char *want) {
    for (int i = 0; i < a->nfn; i++) if (a->fn[i].b > a->fn[i].a && pf_fn_match(a, i, want)) return 1;
    char l[360] = ""; size_t n = 0; int k = 0; for (int i = 0; i < a->nfn && n + 60 < sizeof l; i++) if (a->fn[i].b > a->fn[i].a && k++ < 12) n += (size_t)snprintf(l + n, sizeof l - n, "%s%.50s", n ? ", " : "", a->fn[i].name);
    return pf_err("no function \"%.100s\" in the generated code (it may have been inlined into its callers). Functions: %s", want, l);
}

/* ---- operandos ---- */
enum { PF_NONE, PF_REG, PF_MEM, PF_IMM, PF_LABEL };
typedef struct { int kind; char cls[6]; int reg; int ar[3], nar; char key[72]; int mask, zero; } PfOp;      /* reg: numero unico; ar: registradores do endereco; key: texto do endereco */
/* numeros unicos: 0-31 inteiros, 32 zero do AArch64, depois os de baixo */
#define PF_VEC 64
#define PF_K 96
#define PF_FL 112
#define PF_MAXREG 120
static int pf_xreg(const char *s, char *cls) {      /* registrador x86: numero e classe */
    static const char *const g[16] = {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di"}; const size_t n = strlen(s); if (n < 2 || n > 6) return -1;
    if ((s[0] == 'x' || s[0] == 'y' || s[0] == 'z') && s[1] == 'm' && s[2] == 'm' && isdigit((unsigned char)s[3])) { const int k = atoi(s + 3); if (k > 31) return -1; cls[0] = s[0]; cls[1] = 0; return PF_VEC + k; }
    if (s[0] == 'k' && n == 2 && s[1] >= '0' && s[1] <= '7') { strcpy(cls, "k"); return PF_K + s[1] - '0'; }
    if (s[0] == 'r' && isdigit((unsigned char)s[1])) { char *e; const long k = strtol(s + 1, &e, 10); if (k < 8 || k > 15 || strlen(e) > 1) return -1; strcpy(cls, !*e ? "r64" : *e == 'd' ? "r32" : *e == 'w' ? "r16" : "r8"); return (int)k; }
    const char *b = s; if (n == 3 && (s[0] == 'r' || s[0] == 'e')) { strcpy(cls, s[0] == 'r' ? "r64" : "r32"); b++; } else strcpy(cls, "r16");
    if (strlen(b) == 2) for (int i = 0; i < 8; i++) if (!strcmp(b, g[i])) return i;
    strcpy(cls, "r8");
    if (n == 2 && strchr("abcd", s[0]) && (s[1] == 'l' || s[1] == 'h')) return s[0] == 'a' ? 0 : s[0] == 'c' ? 1 : s[0] == 'd' ? 2 : 3;
    if (n == 3 && s[2] == 'l') { char t[3] = {s[0], s[1], 0}; for (int i = 4; i < 8; i++) if (!strcmp(t, g[i])) return i; }
    return -1;
}
static int pf_areg(const char *s, char *cls) {      /* AArch64: w x (sp, zr), b h s d q v z p; a classe e a letra */
    if (!strcmp(s, "sp") || !strcmp(s, "wsp")) { strcpy(cls, "x"); return 31; }
    if (!strcmp(s, "xzr") || !strcmp(s, "wzr")) { cls[0] = *s; cls[1] = 0; return 32; }      /* zero: nunca tem dependencia */
    if (!strchr("wxbhsdqvzp", *s) || !isdigit((unsigned char)s[1])) return -1;
    char *e; const long k = strtol(s + 1, &e, 10); if (k > 31 || (*e && *e != '.' && *e != '/')) return -1;
    cls[0] = *s; cls[1] = 0; if (*s == 'v' && (!strncmp(e, ".8b", 3) || !strncmp(e, ".4h", 3) || !strncmp(e, ".2s", 3))) cls[0] = 'd';      /* metade do vetor */
    return *s == 'w' || *s == 'x' ? (int)k : *s == 'p' ? PF_K + (int)(k & 15) : PF_VEC + (int)k;
}
static void pf_op(int isa, char *s, PfOp *o) {
    memset(o, 0, sizeof *o); o->reg = -1; o->mask = -1; while (*s == ' ') s++;
    char *b = strchr(s, '{'); if (!isa && b) { char *k = strstr(b, "{k"); if (k) o->mask = PF_K + k[2] - '0'; o->zero = strstr(b, "{z}") != NULL; if (strchr(s, '[') == NULL || b > strchr(s, '[')) *b = 0; }
    if (isa && *s == '{') s++;
    size_t n = strlen(s); while (n && (s[n - 1] == ' ' || (isa && (s[n - 1] == '}' || s[n - 1] == '!')))) s[--n] = 0;
    char *m = strchr(s, '[');
    if (m || strstr(s, " ptr ") || strstr(s, " PTR ")) {
        o->kind = PF_MEM; int w = 0; char lo[24] = ""; for (size_t i = 0; i < 20 && s[i]; i++) lo[i] = (char)tolower((unsigned char)s[i]);
        static const struct { const char *n; int w; } W[] = {{"byte ", 8}, {"word ", 16}, {"dword ", 32}, {"qword ", 64}, {"xmmword ", 128}, {"ymmword ", 256}, {"zmmword ", 512}, {"oword ", 128}};
        for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) if (!strncmp(lo, W[i].n, strlen(W[i].n))) w = W[i].w;
        if (w) snprintf(o->cls, sizeof o->cls, "m%d", w); else strcpy(o->cls, "m");
        char *k = strstr(s, "PTR "); if (!k) k = strstr(s, "ptr "); snprintf(o->key, sizeof o->key, "%s", k ? k + 4 : s);
        for (char *p = m ? m + 1 : s; *p && o->nar < 3; ) {
            const size_t l = strcspn(p, "+-*[], \t"); char t[16], c[6]; if (l && l < sizeof t) { memcpy(t, p, l); t[l] = 0; const int r = isa ? pf_areg(t, c) : pf_xreg(t, c); if (r >= 0 && !(isa && r == 32)) o->ar[o->nar++] = r; if (r >= PF_VEC && !isa) { strcpy(o->cls, c[0] == 'x' ? "vx" : c[0] == 'y' ? "vy" : "vz"); } }
            p += l; if (*p) p++;
        }
        return;
    }
    const int r = isa ? pf_areg(s, o->cls) : pf_xreg(s, o->cls);
    if (r >= 0) { o->kind = PF_REG; o->reg = r; return; }
    if (isdigit((unsigned char)*s) || *s == '-' || *s == '#') { o->kind = PF_IMM; strcpy(o->cls, "i"); snprintf(o->key, sizeof o->key, "%s", s); return; }
    o->kind = PF_LABEL; strcpy(o->cls, "rel"); snprintf(o->key, sizeof o->key, "%s", s);
}
/* separa pelos operandos (virgulas fora de colchetes e chaves). Devolve quantos */
static int pf_ops(int isa, const char *p, PfOp *o, int max) {
    int n = 0, d = 0; char t[160]; size_t k = 0;
    for (;; p++) {
        if (*p == '[' || *p == '(') d++;
        if (*p == ']' || *p == ')') d--;
        if (!*p || (*p == ',' && !d)) { t[k] = 0; if (k && n < max) pf_op(isa, t, &o[n++]); k = 0; if (!*p) return n; continue; }
        if (k + 1 < sizeof t) t[k++] = *p;
    }
}
