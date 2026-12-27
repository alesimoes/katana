/* ---------- coder/codegentool.c: Codegen, a ferramenta CodeGen (docs/codegen.md, secoes 9 e 10) ----------
 * O unico arquivo do codegen que conhece o katana. O caminho de um pedido:
 *   especificacao -> cgx_parse + cgx_check_ex (validador e inferencia) -> ciclos de constantes (codegendep.c) -> analises (codegenflow.c) -> gerador do alvo
 *   -> conferencia da saida pelo scanner do coder -> `test` no executor isolado (codegenrun.c) -> so entao grava.
 * Erro em qualquer passo: nada e gravado e a resposta traz so os erros, com a linha e o texto dela. Gravacao:
 *   arquivo novo            o codigo inteiro (com o runtime, em C e Go);
 *   .py que ja existe       AST incremental (codegeninc.c): so muda o que a especificacao muda, por simbolo, pelo Edit por simbolo;
 *   .js e .ts que ja existem   cada definicao gerada pelo Edit por simbolo (troca a de mesmo nome, ou entra depois da ultima);
 *   .c e .go que ja existem    so um arquivo que o proprio codegen gerou (o runtime e do arquivo inteiro).
 * O relatorio diz o grau de cada afirmacao: [structural], [tested], [derived], [untrusted]; nunca "exato". KATANA_CODEGEN=0 desliga a ferramenta,
 * KATANA_CODEGEN_RUN=0 so a execucao dos testes. */
static int cgt_off(void) { const char *e = getenv("KATANA_CODEGEN"); return e && !strcmp(e, "0"); }
#ifndef _WIN32
static const char *const CGT_OPS[] = {"merge", "add-function", "add-method", "replace-function", "replace-body", "rename", "add-param", "insert", "insert-py", "delete-function", NULL};
/* a especificacao e uma lista de mudancas (primeira linha com uma operacao da AST incremental)? */
static int cgt_is_change(const char *s) {
    for (; *s; ) {
        while (*s == '\n' || *s == '\r' || *s == ' ' || *s == '\t') s++;
        if (*s != '#') break;
        while (*s && *s != '\n') s++;
    }
    const size_t l = strcspn(s, " \n\r\t");
    for (int i = 0; CGT_OPS[i]; i++) if (strlen(CGT_OPS[i]) == l && !strncmp(s, CGT_OPS[i], l)) return s[l] != ' ' || !strchr("=(.[", s[l + 1] ? s[l + 1] : ' ');
    return 0;
}
static void cgt_line(const char *t, int n, char *o, size_t cap) {
    o[0] = 0; for (int l = 1; t && *t; l++) { const size_t k = strcspn(t, "\n"); if (l == n) { while (*t == ' ') { t++; } snprintf(o, cap, "%.*s", (int)(strcspn(t, "\n") < cap ? strcspn(t, "\n") : cap - 1), t); return; } t += k; if (*t) t++; }
}
static void cgt_errors(const Cgx *g, const char *src, CgxB *o) {
    const char *t = g->norm ? g->norm : src;
    cgx_bf(o, "error: the spec has %d problem%s; nothing was generated or written. Fix the spec and call CodeGen again.", g->nerr_all, g->nerr_all == 1 ? "" : "s");
    for (int i = 0; i < g->nerr; i++) {
        char ln[200]; cgt_line(t, g->err[i].line, ln, sizeof ln);
        cgx_bf(o, "\n  line %d: %s", g->err[i].line, g->err[i].msg); if (ln[0]) cgx_bf(o, "\n    | %s", ln);
    }
    if (g->nerr_all > g->nerr) cgx_bf(o, "\n  (+%d more)", g->nerr_all - g->nerr);
    if (g->norm) cgx_bs(o, "\n  (line numbers are of the text form the JSON was converted to)");
}
static int cgt_nlines(const char *s, size_t n) { int l = 0; for (size_t i = 0; i < n; i++) if (s[i] == '\n') l++; return l + (n && s[n - 1] != '\n'); }

/* ---- blocos raw: a lista para o relatorio, com o balanco de delimitadores ---- */
static void cgt_raw(const CgxNode *n, CgxB *o, int *cnt) {
    if (!n) return;
    if (n->k == CGN_RAW) {
        static const char *const LN[4] = {"python", "js", "ts", "c"}; static const int LL[4] = {CL_PY, CL_JS, CL_TS, CL_C};
        for (int i = 0; i < 4; i++) if (n->raw[i]) {
            const size_t l = strlen(n->raw[i]); SeErr e; char *m = se_mask(LL[i], n->raw[i], l); const int bad = m && se_balance(m, l, 0, l, se_brk(LL[i]), 0, &e);
            cgx_bf(o, "\n[untrusted] line %d: raw %s, %d line%s written by you, content not understood by the engine; %s", n->line, LN[i], cgt_nlines(n->raw[i], l), cgt_nlines(n->raw[i], l) == 1 ? "" : "s", bad ? "delimiters NOT balanced: " : "delimiters balanced");
            if (bad) cgx_bs(o, e.err);
            free(m); (*cnt)++;
        }
    }
    cgt_raw(n->a, o, cnt); cgt_raw(n->b, o, cnt); cgt_raw(n->c, o, cnt);
    for (int i = 0; i < n->b1.n; i++) cgt_raw(n->b1.p[i], o, cnt);
    for (int i = 0; i < n->b2.n; i++) cgt_raw(n->b2.p[i], o, cnt);
    for (int i = 0; i < n->b3.n; i++) cgt_raw(n->b3.p[i], o, cnt);
}
/* ---- o scanner do coder ve na saida cada funcao e classe da especificacao, os delimitadores fecham e a ferramenta da linguagem aceita ---- */
static int cgt_validate(const Cgx *g, const CgxBackend *be, const char *code, size_t n, CgxB *o, char *err, size_t ecap) {
    char fake[40]; snprintf(fake, sizeof fake, "/codegen%s", be->ext); CoderFile f; coder_parse(fake, code, n, &f);
    int ok = 1, seen = 0; SeErr be1; char sm[600];
    char *m = se_mask(f.lang, code, n);
    if (m && se_brk(f.lang) && se_balance(m, n, 0, n, se_brk(f.lang), 1, &be1)) { snprintf(err, ecap, "the generated code has unbalanced delimiters: %s", be1.err); ok = 0; }
    free(m);
    for (int i = 0; ok && i < g->prog->b1.n; i++) {
        const CgxNode *d = g->prog->b1.p[i]; if (d->k != CGN_FN && d->k != CGN_CLASS) continue;
        int hit = 0; const size_t dl = strlen(d->s);
        for (int k = 0; k < f.nsym && !hit; k++) {                       /* C e Go prefixam o nome (u_soma, C_Conta) */
            const size_t sl = strlen(f.sym[k].name); const char *t = sl >= dl ? f.sym[k].name + sl - dl : "";
            hit = !strcmp(t, d->s) && (sl == dl || (!strcmp(be->name, "c") && t[-1] == '_'));
        }
        if (hit) seen++; else { snprintf(err, ecap, "the scanner does not find `%s` in the generated %s code", d->s, be->name); ok = 0; }
    }
    coder_file_free(&f);
    if (!ok) return 0;
    const int sx = se_ext_syntax(fake, code, n, sm, sizeof sm);
    if (sx == 0) { snprintf(err, ecap, "the generated %s code does not pass its syntax check: %s", be->name, sm); return 0; }
    cgx_bf(o, "\n[structural] spec checked (names, scopes, types); %d definition%s found in the output, delimiters balanced%s", seen, seen == 1 ? "" : "s", sx == 1 ? ", syntax ok" : "");
    return 1;
}
/* ---- achados das analises de fluxo que merecem um aviso ---- */
static void cgt_findings(Cgx *g, CgxB *o) {
    CgxIr *ir = cgx_ir_build(g); if (!ir) return;
    CgxFlowReport r; cgx_flow_run(ir, &r); int sh = 0;
    for (int i = 0; i < r.n && sh < 8; i++) {
        if (!r.f[i].warn || r.f[i].kind == FK_UNDEFNAME) continue;       /* nome de fora da especificacao: o validador ja conferiu */
        cgx_bf(o, "\n[%s] line %d: %s", r.f[i].cert == CERT_STRUCT ? "structural" : "derived", r.f[i].line, r.f[i].msg); sh++;
    }
    cgx_report_free(&r); cgx_ir_free(ir);
}
/* ---- testes no executor isolado. 1 = pode gravar (passaram, ou nao rodaram e o relatorio diz por que); 0 = falharam ---- */
static int cgt_nth_test(const Cgx *g, int n) { for (int i = 0; i < g->prog->b1.n; i++) if (g->prog->b1.p[i]->k == CGN_TEST && --n == 0) return g->prog->b1.p[i]->line; return 0; }
static int cgt_run(Cgx *g, const CgxBackend *be, const CgxGenOpts *op, const char *src, int ntest, int nraw, int ext, int want, CgxB *o, CgxB *fail) {
    const char *e = getenv("KATANA_CODEGEN_RUN"); const int off = (e && !strcmp(e, "0")) || want == 0; const int compiled = !strcmp(be->name, "c") || !strcmp(be->name, "go");
    if (ext) { if (ntest) cgx_bs(o, "\n[not tested] the spec uses names of the destination file, so its `test` lines cannot run alone; run the project's tests"); return 1; }
    if (off) { if (ntest) cgx_bf(o, "\n[not tested] %d test line%s not run (%s)", ntest, ntest == 1 ? "" : "s", want == 0 ? "run=false" : "KATANA_CODEGEN_RUN=0"); return 1; }
    if (nraw && want != 1) { cgx_bf(o, "\n[not tested] a spec with raw code is not run unless you ask: call again with run=true (it runs isolated: no network, no access to your files)"); return 1; }
    if (!ntest && !compiled) { cgx_bs(o, "\n[not tested] the spec has no `test` lines"); return 1; }
    CgxB c = {0}, t = {0}; CgxRun r; const char *how = ""; const CgxBackend *rb = be; int ok = 1;
    if (!rb->gen(g, op, &c, ntest ? &t : NULL)) { free(c.p); free(t.p); cgx_bs(fail, "error: internal: the generator refused its own spec"); return 0; }
    cgx_run(rb->name, c.p, ntest ? t.p : NULL, ntest, 0, &r);
    if (r.status == CGR_NOTOOL && !strcmp(be->name, "typescript")) {       /* sem tsc: o mesmo gerador em JavaScript roda os testes; os tipos ficam sem conferir */
        CgxB c2 = {0}, t2 = {0}; rb = cgx_backend("javascript");
        if (rb->gen(g, op, &c2, ntest ? &t2 : NULL)) { cgx_run(rb->name, c2.p, t2.p, ntest, 0, &r); how = "; run as JavaScript, the types were not checked: no `tsc` here"; }
        free(c2.p); free(t2.p);
    }
    if (r.status == CGR_NOTOOL) cgx_bf(o, "\n[not tested] `%s` is not installed here", r.tool);
    else if (r.status == CGR_NOBOX) cgx_bf(o, "\n[not tested] generated code only runs isolated, and it cannot be isolated here: %.300s", r.detail);
    else if (r.status == CGR_FAILED) cgx_bf(o, "\n[not tested] %.300s", r.detail);
    else if (r.status == CGR_BUILD) { ok = 0; cgx_bf(fail, "error: the generated %s code does not compile with %s%s; nothing was written.\n%.1500s", be->name, r.tool, nraw ? " (look at your raw block first)" : "", r.detail); }
    else if (!ntest) cgx_bf(o, "\n[structural] compiles with %s; the spec has no `test` lines", r.tool);
    else if (r.odd) { ok = 0; cgx_bs(fail, "error: the program printed lines that look like test results (`test N: ...`), so the result cannot be trusted; nothing was written. Print something else."); }
    else if (r.fail || r.missing) {
        ok = 0; cgx_bf(fail, "error: %d of %d test line%s passed; nothing was written. Fix the spec (or the test, if the expected value is wrong) and call CodeGen again.", r.pass, ntest, ntest == 1 ? "" : "s");
        for (const char *p = r.detail; *p;) {
            const size_t l = strcspn(p, "\n"); int n = 0; char ln[200] = "";
            if (sscanf(p, "test %d:", &n) == 1 && n > 0 && n <= ntest) { const int sl = cgt_nth_test(g, n); cgt_line(g->norm ? g->norm : src, sl, ln, sizeof ln); cgx_bf(fail, "\n  line %d: %s\n   ", sl, ln); } else cgx_bs(fail, "\n  ");
            cgx_bf(fail, " %.*s", (int)(l < 400 ? l : 400), p); p += l; if (*p) p++;
        }
    } else cgx_bf(o, "\n[tested] %d of %d test lines pass (%s, isolated, %.1f s%s)", r.pass, ntest, r.tool, r.secs, how);
    free(c.p); free(t.p); return ok;
}

/* ---- arquivo que ja existe ---- */
static char *cgt_payload(const char *cmd, const char *spec) { CgxB b = {0}; cgx_bs(&b, cmd); cgx_bs(&b, "\n"); cgx_inc_indent_lines(spec, "  ", 0, &b); cgx_bs(&b, "\n"); return b.p; }
/* Python: a lista de mudancas da AST incremental que este pedido quer dizer */
static char *cgt_py_change(const char *spec, const char *sym, const char *where, char *err, size_t ecap) {
    char cmd[600];
    if (!sym || !*sym) return cgt_payload("merge", spec);
    const char *dot = strrchr(sym, '.');
    if (!strcmp(where, "replace")) snprintf(cmd, sizeof cmd, "replace-function %.300s", sym);
    else if (!strcmp(where, "body")) snprintf(cmd, sizeof cmd, "replace-body %.300s", sym);
    else if (!dot) snprintf(cmd, sizeof cmd, "add-function %s %.300s", where, sym);
    else if (!strcmp(where, "after")) snprintf(cmd, sizeof cmd, "add-method %.*s after %.200s", (int)(dot - sym < 200 ? dot - sym : 200), sym, dot + 1);
    else { snprintf(err, ecap, "where=before is not available for a method: use where=after with the method that comes before"); return NULL; }
    return cgt_payload(cmd, spec);
}
static int cgt_apply_py(const char *abs, const char *change, CgxB *o, char *err, size_t ecap) {
    CgxIncResult R; CgxIncActs A = {0}; CgxB rep = {0}; memset(&R, 0, sizeof R);
    const int ok = cgx_inc_apply_file(abs, change, cgx_inc_write_symedit, &rep, 0, &R, &A, err, ecap);
    if (ok) {
        if (R.changed) cgx_bf(o, "\nChanged %s: ", abs); else cgx_bf(o, "\nNo change in %s: ", abs);
        for (int i = 0; i < R.nrep; i++) { if (i) cgx_bs(o, "; "); cgx_bs(o, R.rep[i].msg); }
        if (rep.n) { cgx_bs(o, "\n"); cgx_bs(o, rep.p); }
    }
    cgx_inc_result_free(&R); cgx_inc_acts_free(&A); free(rep.p); return ok;
}
static int cgt_edit(const char *abs, const char *sym, const char *where, const char *text, CgxB *o, char *err, size_t ecap) {
    static char res[8192]; CgxB js = {0}; cgx_bs(&js, "{\"file_path\":"); cgx_inc_json_str(abs, &js); cgx_bs(&js, ",\"symbol\":"); cgx_inc_json_str(sym, &js); cgx_bf(&js, ",\"where\":\"%s\",\"new_string\":", where); cgx_inc_json_str(text, &js); cgx_bs(&js, "}");
    res[0] = 0; ct_edit_symbol(js.p, js.p + js.n, res, sizeof res); free(js.p);
    if (!strncmp(res, "error:", 6)) { snprintf(err, ecap, "%.2300s", res + 6 + (res[6] == ' ')); return 0; }
    cgx_bs(o, "\n"); cgx_bs(o, res); return 1;
}
/* os simbolos de topo do arquivo viram nomes que a especificacao pode usar */
static void cgt_ext_js(const CoderFile *f) {
    cgx_ext_clear();
    for (int i = 0; i < f->nsym; i++) {
        const CoderSym *s = &f->sym[i]; if (s->parent >= 0) continue;
        if (s->kind == CK_FUNC) { const int n = s->sig && !strpbrk(s->sig, "=?") && !strstr(s->sig, "...") ? se_nparams(s->sig) : -1; cgx_ext_add(s->name, n < 0 ? 0 : n, n); }
        else if (s->kind == CK_CONST || s->kind == CK_VAR) cgx_ext_add(s->name, CGX_EXT_VAR, 0);
    }
}
static int cgt_top(const CoderFile *f, const char *name) { for (int i = 0; i < f->nsym; i++) if (f->sym[i].parent < 0 && !strcmp(f->sym[i].name, name)) return i; return -1; }
/* o texto de um simbolo, sem espacos no fim; b0 e a posicao de onde o texto comeca */
static size_t cgt_sym_end(const char *t, size_t n, const CoderSym *s) { size_t e = s->byte1; if (e < n && t[e] == ';') e++; return e; }
static int cgt_has_doc(const CgxNode *d) { for (int i = 0; i < d->b1.n; i++) if (d->b1.p[i]->k == CGN_DOC) return 1; return 0; }
/* JS e TS: cada definicao gerada entra pelo Edit por simbolo. Falha no meio: o arquivo volta ao que era */
static int cgt_apply_js(const Cgx *g, const char *abs, const char *code, size_t cn, const char *sym, const char *where, CgxB *o, char *err, size_t ecap) {
    CoderFile gf; char e2[600]; size_t on = 0; int ok = 1, nch = 0, nsame = 0, wrote = 0; char last[200] = "";
    char *orig = ct_f_slurp(abs, &on, err, ecap); if (!orig) return 0;
    char fake[40]; snprintf(fake, sizeof fake, "/codegen%s", strrchr(abs, '.')); coder_parse(fake, code, cn, &gf);
    int nmain = 0; for (int i = 0; i < g->prog->b1.n; i++) if (g->prog->b1.p[i]->k == CGN_FN || g->prog->b1.p[i]->k == CGN_CLASS) nmain++;
    if (sym && *sym && nmain != 1) { snprintf(err, ecap, "with symbol the spec must have exactly one fn or class (it has %d); without symbol every definition is merged by name", nmain); ok = 0; }
    CgxB rep = {0};
    for (int i = 0; ok && i < gf.nsym; i++) {
        const CoderSym *s = &gf.sym[i]; if (s->parent >= 0) continue;
        int mine = 0, def = 0, doc = 0; for (int k = 0; k < g->prog->b1.n; k++) { const CgxNode *d = g->prog->b1.p[k]; if (d->s && !strcmp(d->s, s->name) && (d->k == CGN_FN || d->k == CGN_CLASS || d->k == CGN_LET)) { mine = 1; def = d->k != CGN_LET; doc = cgt_has_doc(d); } }
        const size_t ls = se_ls(code, s->byte0), a = se_attach_top(code, cn, ls, gf.lang), e = cgt_sym_end(code, cn, s);
        CgxB t = {0}; cgx_bn(&t, code + a, e - a);
        size_t fn = 0; char *cur = ct_f_slurp(abs, &fn, err, ecap); if (!cur) { free(t.p); ok = 0; break; }
        CoderFile f; coder_parse(abs, cur, fn, &f);
        const int main1 = sym && *sym && def; int at = main1 ? -1 : cgt_top(&f, s->name);
        size_t pre = 0;                                                   /* `export` que a definicao trocada tem no arquivo: continua */
        const int tgt = main1 ? (!strcmp(where, "replace") ? cgt_top(&f, sym) : -1) : at;
        if (tgt >= 0) {
            const char *xt = cur + f.sym[tgt].byte0;
            if (!strncmp(xt, "export default ", 15)) pre = 15; else if (!strncmp(xt, "export ", 7)) pre = 7;
            if (pre && (main1 || mine)) { const size_t h = ls > a ? ls - a : 0; CgxB q = {0}; cgx_bn(&q, t.p, h); cgx_bn(&q, xt, pre); cgx_bs(&q, t.p + h); free(t.p); t = q; }
        }
        if (tgt >= 0 && !doc && ls > a) {                                 /* o cabecalho gerado so tem os tipos: o comentario que o usuario escreveu acima da definicao fica */
            const size_t fl = se_ls(cur, f.sym[tgt].byte0);
            if (se_attach_top(cur, fn, fl, f.lang) < fl) { CgxB q = {0}; cgx_bs(&q, t.p + (ls - a)); free(t.p); t = q; }
        }
        if (main1) { ok = cgt_edit(abs, sym, where, t.p, &rep, err, ecap); nch++; snprintf(last, sizeof last, "%s", !strcmp(where, "replace") ? s->name : sym); }
        else if (at >= 0) {
            const CoderSym *x = &f.sym[at]; const size_t xe = cgt_sym_end(cur, fn, x), dl = e - s->byte0;
            const size_t xl = xe - x->byte0; const char *xt = cur + x->byte0;
            if (xl - pre == dl && !memcmp(xt + pre, code + s->byte0, dl)) nsame++;
            else if (!mine) { snprintf(err, ecap, "the generated code needs its helper `%s`, and the file already has a different `%s`; generate to another file, or rename the one in the file", s->name, s->name); ok = 0; }
            else {
                ok = cgt_edit(abs, s->name, "replace", t.p, &rep, err, ecap); nch++;
            }
            snprintf(last, sizeof last, "%s", s->name);
        } else {                                                          /* nova: depois da ultima tocada, ou da ultima do arquivo */
            int z = last[0] ? cgt_top(&f, last) : -1; const char *w = "after";
            if (z < 0 && !mine) for (int k = 0; k < f.nsym && z < 0; k++) if (f.sym[k].parent < 0) { z = k; w = "before"; }                 /* auxiliar: antes de tudo */
            if (z < 0) for (int k = 0; k < f.nsym; k++) if (f.sym[k].parent < 0) z = k;
            if (z >= 0) ok = cgt_edit(abs, f.sym[z].name, w, t.p, &rep, err, ecap);
            else {
                CgxB q = {0}; cgx_bn(&q, cur, fn); if (fn && cur[fn - 1] != '\n') cgx_bs(&q, "\n"); if (fn) cgx_bs(&q, "\n"); cgx_bs(&q, t.p); cgx_bs(&q, "\n");
                char what[4400]; snprintf(what, sizeof what, "editar o arquivo %.4300s", abs);
                if (!agent_act(what, t.p)) { snprintf(err, ecap, "the user denied this action"); ok = 0; } else ok = ct_f_save(abs, q.p, q.n, err, ecap);
                free(q.p);
            }
            nch++; snprintf(last, sizeof last, "%s", s->name);
        }
        if (ok) wrote = nch;
        coder_file_free(&f); free(cur); free(t.p);
    }
    if (!ok && wrote && !ct_f_save(abs, orig, on, e2, sizeof e2)) snprintf(err + strlen(err), ecap - strlen(err), " (part of the change stayed in the file; /undo restores it)");
    if (ok) { if (nch) cgx_bf(o, "\nChanged %s (%d definition%s, %d already as in the spec)", abs, nch, nch == 1 ? "" : "s", nsame); else cgx_bf(o, "\nNo change in %s: every definition is already as in the spec", abs); if (rep.p) cgx_bs(o, rep.p); }
    coder_file_free(&gf); free(orig); free(rep.p); return ok;
}

/* ---- a ferramenta ---- */
static void codegen_tool(const char *js, const char *end, char *out, size_t cap) {
    static char abs[4300]; char err[2400] = "";
    char *spec = ct_str(js, end, "spec"), *target = ct_str(js, end, "target"), *fp = ct_str(js, end, "file_path"), *sym = ct_str(js, end, "symbol"), *where = ct_str(js, end, "where");
    const int want = ct_has(js, end, "run") ? ct_bool(js, end, "run") : -1, comments = ct_has(js, end, "comments") ? ct_bool(js, end, "comments") : 1;
    CgxB o = {0}, fail = {0}, code = {0}; Cgx g; CgxTypes T; int have_g = 0; char *old = NULL; size_t on = 0; int seen = 0; const CgxBackend *be = NULL;
    memset(&g, 0, sizeof g); cgx_ext_clear(); cgx_ty_init(&T);
#define CGT_FAIL(...) do { cgx_bf(&fail, "error: " __VA_ARGS__); goto done; } while (0)
    if (cgt_off()) CGT_FAIL("CodeGen is off (KATANA_CODEGEN=0); write the code with Write or Edit");
    if (!spec || !spec[strspn(spec, " \t\r\n")]) CGT_FAIL("missing spec (the code spec text: fn, class, const and test lines)");
    if (fp && !*fp) { free(fp); fp = NULL; }
    if (sym && !*sym) { free(sym); sym = NULL; }
    if (where && !*where) { free(where); where = NULL; }
    if (!where) where = strdup("replace");
    if (target && *target) {
        for (char *p = target; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (!(be = cgx_backend(target))) CGT_FAIL("unknown target `%.40s` (python, javascript, typescript, c, go)", target);
    }
    if (fp) {
        const char *ext = strrchr(fp, '.'), *sl = strrchr(fp, '/'); const CgxBackend *fb = NULL;
        if (ext && !(sl && ext < sl)) for (int i = 0; CGX_BACKENDS[i].name; i++) if (!strcmp(CGX_BACKENDS[i].ext, ext)) fb = &CGX_BACKENDS[i];
        if (ext && !fb && (!strcmp(ext, ".mjs") || !strcmp(ext, ".cjs"))) fb = cgx_backend("js");
        if (!fb) CGT_FAIL("file_path must end in .py, .js, .mjs, .cjs, .ts, .c or .go (got `%.200s`)", fp);
        if (be && be != fb) CGT_FAIL("target %s does not match the file %.200s", be->name, fp);
        be = fb;
        if (!ct_f_abs_w(fp, abs, sizeof abs, err, sizeof err)) { cgx_bs(&fail, err); goto done; }
        struct stat st;
        if (stat(abs, &st) == 0) {
            if (S_ISDIR(st.st_mode)) CGT_FAIL("%.1000s is a directory; give the path of a file", abs);
            old = ct_f_slurp(abs, &on, err, sizeof err); if (!old) { cgx_bs(&fail, err); goto done; }
            if (memchr(old, 0, on) || !ct_utf8_ok((const unsigned char *)old, on)) CGT_FAIL("%.1000s is not a UTF-8 text file", abs);
            if (!old[strspn(old, " \t\r\n")]) { free(old); old = NULL; }          /* vazio: como um arquivo novo */
            seen = ct_seen(abs);
            if (old && strcmp(be->name, "python") && strcmp(be->name, "javascript") && strcmp(be->name, "typescript") && !strstr(old, "Generated by codegen (")) CGT_FAIL("%.1000s exists and was not generated by CodeGen; %s code carries its own runtime and cannot be merged into it. Give another file_path", abs, be->name);
        }
    }
    if (!be) be = cgx_backend("python");
    if (strcmp(where, "replace") && strcmp(where, "body") && strcmp(where, "before") && strcmp(where, "after")) CGT_FAIL("where must be replace, body, before or after (got `%.40s`)", where);
    const int py = !strcmp(be->name, "python"), jst = !strcmp(be->name, "javascript") || !strcmp(be->name, "typescript"), body = sym && !strcmp(where, "body");
    if (sym && !old) CGT_FAIL("symbol needs a file_path that exists (%s)", fp ? "it does not exist yet: leave symbol out to create it" : "no file_path was given");
    if (sym && !py && !jst) CGT_FAIL("symbol is not available for %s: the generated file carries its own runtime; generate a whole file", be->name);
    if (body && !py) CGT_FAIL("where=body is only available for Python; use where=replace with the whole fn");
    const int change = cgt_is_change(spec);
    if (change && (!py || !old)) CGT_FAIL("a change spec (add-method, rename, ...) edits an existing .py file: give its file_path");

    /* mudanca que so faz sentido dentro do arquivo (lista de mudancas, corpo, metodo): a AST incremental valida cada carga */
    if (change || body || (sym && py && strchr(sym, '.'))) {
        char *c = change ? strdup(spec) : cgt_py_change(spec, sym, where, err, sizeof err);
        if (!c) CGT_FAIL("%s", err);
        const int ok = cgt_apply_py(abs, c, &o, err, sizeof err); free(c);
        if (!ok) CGT_FAIL("%s", err);
        if (seen == 2) ct_seen_mark(abs, 0);
        cgx_bs(&o, "\n[not tested] a change inside a file has no `test` lines of its own; run the project's tests");
        goto done;
    }
    /* nomes do arquivo de destino que a especificacao pode usar */
    if (old && py) { CgxInc ic; if (cgx_inc_parse(&ic, old, on)) cgx_inc_ext(&ic); cgx_inc_free(&ic); }
    else if (old && jst) { CoderFile f; coder_parse(abs, old, on, &f); cgt_ext_js(&f); coder_file_free(&f); }
    g_cgx_ext_used = 0; have_g = 1;
    if (!cgx_parse(&g, spec) || !cgx_check_ex(&g, &T, 1)) { cgt_errors(&g, spec, &fail); goto done; }
    const int ext = g_cgx_ext_used; CgxStats st; cgx_stats(&g, &st);
    if (!st.nfunc && !st.nclass && !st.nraw && !g.prog->b1.n) CGT_FAIL("the spec is empty: write at least one fn or class");
    { CgxDep d; CgxB m = {0}; int nrec = 0; cgx_dep_init(&d, 1); cgx_dep_add_spec(&d, &g, "main"); const int bad = cgx_dep_cycles(&d, 1, &m, &nrec); cgx_dep_free(&d);
      if (bad) { cgx_bs(&fail, "error: the spec has a cycle; nothing was generated or written.\n"); cgx_bs(&fail, m.p ? m.p : ""); free(m.p); goto done; } free(m.p); }
    CgxGenOpts op = {88, comments, 4};
    if (!be->gen(&g, &op, &code, NULL)) { cgt_errors(&g, spec, &fail); goto done; }
    const size_t rt0 = g_cgx_rt0, rt1 = g_cgx_rt1; const int rt = !py && !jst && rt1 > rt0 && rt1 <= code.n;
    cgx_bf(&o, "CodeGen %s: %d function%s, %d class%s, %d lines", be->name, st.nfunc, st.nfunc == 1 ? "" : "s", st.nclass, st.nclass == 1 ? "" : "es", cgt_nlines(code.p, code.n) - (rt ? cgt_nlines(code.p + rt0, rt1 - rt0) : 0));
    if (rt) cgx_bf(&o, " and a runtime of %d lines", cgt_nlines(code.p + rt0, rt1 - rt0));
    if (!cgt_validate(&g, be, code.p, code.n, &o, err, sizeof err)) CGT_FAIL("%s; nothing was written%s", err, st.nraw ? " (look at your raw block first)" : "");
    int nraw = 0; cgt_raw(g.prog, &o, &nraw);
    cgt_findings(&g, &o);
    if (!cgt_run(&g, be, &op, spec, st.ntest, nraw, ext, want, &o, &fail)) goto done;

    if (!fp) {                                                            /* sem arquivo: o codigo vai na resposta; o runtime de C e Go fica de fora */
        cgx_bs(&o, "\nNothing was written (no file_path). The code:\n");
        if (rt) { cgx_bn(&o, code.p, rt0); cgx_bf(&o, "[... runtime, %d lines, left out here: give file_path to write the whole file ...]\n", cgt_nlines(code.p + rt0, rt1 - rt0)); cgx_bn(&o, code.p + rt1, code.n - rt1); }
        else cgx_bn(&o, code.p, code.n);
    } else if (!old || (!py && !jst)) {
        if (old && on == code.n && !memcmp(old, code.p, on)) { cgx_bf(&o, "\nNo change in %s: it is already the code of this spec", abs); goto done; }
        char what[4400]; snprintf(what, sizeof what, "%s o arquivo %.4300s", old ? "sobrescrever" : "criar", abs);
        if (!agent_act(what, code.p)) CGT_FAIL("the user denied this action");
        if (!ct_f_save(abs, code.p, code.n, err, sizeof err)) { cgx_bs(&fail, err); goto done; }
        ct_seen_mark(abs, 0); cgx_bf(&o, "\nFile %s: %s (%zu bytes)", old ? "regenerated" : "created", abs, code.n);
    } else {
        int ok;
        if (py) { char *c = cgt_py_change(g.norm ? g.norm : spec, sym, where, err, sizeof err); ok = c && cgt_apply_py(abs, c, &o, err, sizeof err); free(c); }
        else ok = cgt_apply_js(&g, abs, code.p, code.n, sym, where, &o, err, sizeof err);
        if (!ok) CGT_FAIL("%s", err);
        if (seen == 2) ct_seen_mark(abs, 0);                                /* o modelo ja tinha o arquivo inteiro e sabe o que mudou */
    }
done:
    if (fail.n) snprintf(out, cap, "%s", fail.p);
    else {
        snprintf(out, cap, "%s", o.p ? o.p : "");
        if (o.n >= cap && cap > 200) snprintf(out + cap - 120, 120, "\n[... cut: the result is larger than the buffer; give file_path and Read the file]");
        ct_noundo_note(out, cap);
    }
#undef CGT_FAIL
    if (have_g) cgx_free(&g);
    cgx_ext_clear(); cgx_ty_free(&T); free(o.p); free(fail.p); free(code.p); free(old); free(spec); free(target); free(fp); free(sym); free(where);
}
#else
static void codegen_tool(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: not available on Windows yet"); }
#endif
