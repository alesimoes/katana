/* ---------- perf/run.c: escolha da acao ---------- */
static const char PF_ACTIONS[] = "profile, counters, asm, vectorize, estimate, check, compare, cost, cpus";
static int pf_asm_show(const PfReq *r, const PfCpu *c, PfOut *o) {
    PfAsm a; if (!pf_asm_load(&a, r, c) || (r->function && *r->function && !pf_fn_any(&a, r->function))) { pf_asm_free(&a); return 0; }
    const long max = r->limit > 0 ? r->limit : 150; long k = 0; const char *src = a.mainf >= 0 && a.bin ? a.file[a.mainf] : r->path; pf_p(o, "Generated code of %s\nCommand: %s\n", pf_base(r->path), a.cmd);
    if (!(r->function && *r->function) && !r->line) {      /* sem funcao: o indice */
        pf_p(o, "Functions (instructions, loops); pass function= or line= to read one:\n");
        for (int f = 0; f < a.nfn; f++) { if (a.fn[f].a == a.fn[f].b) continue; int nl = 0; for (int i = 0; i < a.nlp; i++) nl += a.lp[i].fn == f; if (k++ >= max) { pf_p(o, "  ...\n"); break; } pf_p(o, "  %s  %d instructions, %d loops\n", a.fn[f].name, a.fn[f].b - a.fn[f].a, nl); }
        pf_asm_free(&a); return 1;
    }
    unsigned char *head = (unsigned char *)calloc((size_t)a.n, 1); if (head) for (int i = 0; i < a.nlp; i++) { head[a.lp[i].a] |= 1; head[a.lp[i].b] |= 2; }
    for (int i = 0; i < a.n; i++) if (a.v[i].target >= 0 && head) head[a.v[i].target] |= 4;
    int last = -1, lf = -1, cut = 0;
    for (int f = 0; f < a.nfn && !cut; f++) {
        if (!pf_fn_match(&a, f, r->function)) continue; int hdr = 0;
        for (int i = a.fn[f].a; i < a.fn[f].b; i++) {
            const PfIns *q = &a.v[i]; if (r->line && !(q->line == r->line && pf_inmain(&a, q))) continue;
            if (k++ >= max) { cut = 1; break; }
            if (!hdr) { pf_p(o, "\n%s:\n", a.fn[f].name); hdr = 1; last = -1; }
            if (q->line > 0 && (q->line != last || q->file != lf)) { const int in = pf_inmain(&a, q); const char *fl = q->file >= 0 && q->file < a.nfile ? a.file[q->file] : ""; pf_p(o, "; %s:%d  %.120s\n", in ? pf_base(src) : pf_base(fl), q->line, pf_srcline(in ? src : fl, q->line)); last = q->line; lf = q->file; }
            const int h = head ? head[i] : 0; char to[40] = ""; if (q->target >= 0) snprintf(to, sizeof to, "   -> #%d", q->target - a.fn[f].a);
            pf_p(o, "%c%5d  %s%s\n", h & 1 ? '*' : h & 4 ? '+' : ' ', i - a.fn[f].a, q->t, to);
        }
    }
    if (!k) pf_p(o, "No instruction came from line %ld: it was optimized away, or the code is on another line of the same statement.\n", r->line); else pf_p(o, "(* starts a loop, + is the target of a jump, #n is the instruction number)\n"); if (cut) pf_p(o, "... cut at %ld instructions: pass a larger limit=\n", max);
    free(head); pf_asm_free(&a); return 1;
}
static int pf_est_run(const PfReq *r, const PfCpu *c, PfOut *o) {
    PfAsm a; if (!pf_asm_load(&a, r, c) || (r->function && *r->function && !pf_fn_any(&a, r->function))) { pf_asm_free(&a); return 0; }
    if (c->isa != a.isa) { pf_asm_free(&a); return pf_err("the program is for %s and cpu=%s is not; choose a processor of the same kind", a.isa ? "AArch64" : "x86-64", c->id); }
    pf_p(o, "ESTIMATE, not a measurement. Costs: %s.\nEach number is the lowest cycle count the tables allow: data already in L1, every branch guessed right. Real code takes at least as long; confirm with action=compare.\nCommand: %s\n\n", pf_src(c), a.cmd);
    const int det = r->limit > 0 ? (int)r->limit : 2; int k = 0, more = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < a.nlp; i++) {      /* primeiro os lacos internos em detalhe, depois a lista dos outros */
        const PfLoop *l = &a.lp[i]; if (!pf_fn_match(&a, l->fn, r->function) || (r->line && !(l->l0 <= r->line && r->line <= l->l1))) continue;
        if (!l->inner) continue;
        if (!pass) { if (k < det) { if (!pf_loop_show(&a, l, c, 1, o)) { pf_asm_free(&a); return 0; } pf_p(o, "\n"); } k++; } else if (++more > det && more <= det + 40) pf_loop_show(&a, l, c, 0, o);
    }
    if (!k) pf_p(o, "No loop in the generated code%s: there is nothing repeated to estimate.\n", r->line ? " at that line" : ""); else if (k > det) pf_p(o, "Pass function=, line= or a larger limit= to see the others in detail.\n");
    pf_asm_free(&a); return 1;
}
/* custo de uma instrucao em todos os processadores: function = "vdivps ymm0, ymm1, ymm2" ou so o nome */
static int pf_cost(const PfReq *r, PfOut *o) {
    if (!r->function || !*r->function) return pf_err("cost needs function: an instruction in Intel syntax such as \"vdivps ymm0, ymm1, ymm2\", or only its name");
    char t[200]; snprintf(t, sizeof t, "%.190s", r->function); pf_norm(t); const char *sp = strchr(t, ' '); int any = 0; pf_p(o, "Published cost of \"%s\" (not measured here)\n", t);
    if (!sp) { char m[32]; pf_xmn(t, m, sizeof m); const size_t n = strlen(m); pf_p(o, "Forms in the x86 table:"); for (int i = 0; i < PF_NXROW; i++) if (!strncmp(PF_XROW[i].k, m, n) && (PF_XROW[i].k[n] == ' ' || !PF_XROW[i].k[n])) { pf_p(o, "%s %s", any ? "," : "", PF_XROW[i].k); any = 1; } pf_p(o, "%s\n", any ? "\n(x, y, z = 128, 256 and 512-bit registers, m = memory with its size, r = integer register, i = constant.) Give the operands to see the numbers." : " none"); }
    for (int isa = 0; isa < 2; isa++) {
        int hd = 0; for (int i = 0; i < PF_NCPU; i++) {
            const PfCpu *c = &PF_CPU[i]; if (c->isa != isa || (!sp && !isa)) continue;
            PfAsm a; memset(&a, 0, sizeof a); a.isa = isa; char b[200]; snprintf(b, sizeof b, "%s", t); PfIns q; memset(&q, 0, sizeof q); q.t = b; PfI x; pf_decode(&a, &q, c, &x); if (!x.v) continue;
            if (!hd) { pf_p(o, "%s: %s\n  processor        latency  from address  one every  uops on ports\n", isa ? "AArch64" : "x86-64", pf_src(c)); hd = 1; }
            char u[80], l[12] = "-", m[12] = "-", p[16] = "-"; pf_uops_human(c, x.v, u, sizeof u); if (x.v->reg >= 0) snprintf(l, sizeof l, "%d", x.v->reg); if (x.v->mem >= 0) snprintf(m, sizeof m, "%d", x.v->mem); if (x.v->tp) snprintf(p, sizeof p, "%.2f", x.v->tp / 100.0);
            pf_p(o, "  %-16s %7s  %12s  %9s  %s%s%s\n", c->id, l, m, p, u, x.fl & PF_SPLIT ? " + load" : "", x.fl & PF_MASKED ? " [without the mask]" : ""); any = 1;
        }
    }
    if (!any) return pf_err("no published cost for \"%s\" in the tables", t);
    return 1;
}
static int pf_do(const PfReq *r, PfOut *o) {
    const char *a = r->action; if (!a || !*a) return pf_err("action is missing. Actions: %s", PF_ACTIONS);
    if (!strcmp(a, "compare")) return pf_compare(r, o);
    if (!strcmp(a, "counters")) return pf_counters(r, o);
    if (!strcmp(a, "cost")) return pf_cost(r, o);
    if (!strcmp(a, "cpus")) { const char *h = PF_HOST(); for (int i = 0; i < PF_NCPU; i++) pf_p(o, "%s%-16s %s; %s\n", h && !strcmp(h, PF_CPU[i].id) ? "* " : "  ", PF_CPU[i].id, PF_CPU[i].label, pf_src(&PF_CPU[i])); pf_p(o, h ? "* is this machine\n" : "The processor of this machine has no table.\n"); return 1; }
    const int prof = !strcmp(a, "profile"), est = !strcmp(a, "estimate"), chk = !strcmp(a, "check"), as = !strcmp(a, "asm"), vec = !strcmp(a, "vectorize");
    if (!prof && !est && !chk && !as && !vec) return pf_err("unknown action \"%.40s\". Actions: %s", a, PF_ACTIONS);
    const PfCpu *c = pf_cpu(r->cpu); if (!c) { if (est || (r->cpu && *r->cpu)) return 0; g_pf_err[0] = 0; }      /* sem tabela para esta maquina: as outras acoes seguem, sem custos */
    if (prof) return pf_profile(r, c, o);
    if (est) return pf_est_run(r, c, o);
    if (chk) return pf_check(r, c, o);
    if (vec) return pf_vec(r, c, o);
    return pf_asm_show(r, c, o);
}
static void pf_run(const PfReq *r, char *out, size_t cap) {
    PfOut o = { out, 0, cap }; out[0] = 0; g_pf_err[0] = 0; if (!pf_do(r, &o)) { o.n = 0; pf_p(&o, "error: %s", g_pf_err[0] ? g_pf_err : "it failed"); }
    pf_src_reset(); if (o.n + 1 >= o.cap && cap > 80) snprintf(out + cap - 60, 60, "\n... cut: ask for one function or a smaller limit=");
}
