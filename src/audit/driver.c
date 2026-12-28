/* ---------- audit/driver.c: junta os arquivos, separa as funcoes, roda as passadas e escreve o relatorio ----------
 * Passadas: ate 4 mudas (montam os resumos de cada funcao) e uma que acusa. Uma analise por vez; no fim tudo e liberado. */
#define SX_MAXSRC (1u << 20)
#define SX_MAXFILES 4000
typedef struct { const char *path; int groups, minconf, minsev, notests; long from, limit; const char *rule; double tmax; } SxReq;

static int sx_dv_skipdir(const char *n) { return sx_inl(".git .svn .hg node_modules vendor third_party dist build target out venv .venv __pycache__ .next .cache models ref .claude", n); }
static int sx_dv_flowlang(int L) { return L == CL_C || L == CL_CPP || L == CL_JS || L == CL_TS || L == CL_PY || L == CL_PHP || L == CL_JAVA || L == CL_KT || L == CL_GO || L == CL_CS || L == CL_HTML; }
static void sx_dv_add(const char *path, const char *rel) {
    struct stat st; if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return;
    if (st.st_size > SX_MAXSRC) { X->toobig++; return; }
    if (X->nf >= SX_MAXFILES) { X->truncated = 1; return; }
    FILE *fp = fopen(path, "rb"); if (!fp) { X->unread++; return; }
    char *t = (char *)calloc((size_t)st.st_size + 8, 1); const size_t n = fread(t, 1, (size_t)st.st_size, fp); fclose(fp);
    if (memchr(t, 0, n < 4096 ? n : 4096)) { free(t); X->skipped++; return; }      /* binario */
    SxFile *f = SX_PUSH(X->f, X->nf, X->cf); f->path = strdup(path); f->rel = strdup(rel); f->text = t; f->n = n; f->scope = 1;
    f->lang = coder_lang_of(path); if (f->lang == CL_UNKNOWN) f->lang = coder_lang_sniff(t, n);
    f->test = sx_cistr(rel, strlen(rel), "test") || sx_cistr(rel, strlen(rel), "spec/") || sx_cistr(rel, strlen(rel), "fixture") || sx_cistr(rel, strlen(rel), "example") || sx_cistr(rel, strlen(rel), "mock");
    f->hascp = strstr(t, "child_process") != NULL; f->hasmongo = sx_cistr(t, n, "mongo") != NULL;
    for (const char *p = t; (p = memchr(p, '\n', n - (size_t)(p - t))); p++) X->lines++;
}
static void sx_dv_walk(const char *dir, const char *rel, int depth) {
    DIR *d = opendir(dir); if (!d) { X->unread++; return; }
    struct dirent *e; char **nm = NULL; int nn = 0, cn = 0;
    while ((e = readdir(d))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; char **s = SX_PUSH(nm, nn, cn); *s = strdup(e->d_name); }
    closedir(d);
    for (int i = 1; i < nn; i++) { char *k = nm[i]; int j = i; while (j && strcmp(nm[j - 1], k) > 0) { nm[j] = nm[j - 1]; j--; } nm[j] = k; }      /* ordem fixa */
    for (int i = 0; i < nn; i++) {
        char p[4300], r[4300]; snprintf(p, sizeof p, "%s/%s", dir, nm[i]); snprintf(r, sizeof r, "%s%s%s", rel, *rel ? "/" : "", nm[i]);
        struct stat st; if (lstat(p, &st) == 0) { if (S_ISDIR(st.st_mode)) { if (depth < 24 && !sx_dv_skipdir(nm[i])) sx_dv_walk(p, r, depth + 1); } else if (S_ISREG(st.st_mode)) sx_dv_add(p, r); }
        free(nm[i]);
    }
    free(nm);
}

/* ---- funcoes: o indice de codigo da os intervalos em bytes; aqui viram intervalos de tokens ---- */
static int sx_dv_tokat(const SxFile *f, size_t byte) { int a = 0, b = f->nt; while (a < b) { const int m = (a + b) / 2; if (f->tk[m].off < byte) a = m + 1; else b = m; } return a; }
static void sx_dv_funcs(int fi) {
    SxFile *f = &X->f[fi]; if (!f->nt) return;
    f->fnat = (int *)malloc(sizeof(int) * (size_t)f->nt); for (int i = 0; i < f->nt; i++) f->fnat[i] = -1;
    if (coder_parse(f->path, f->text, f->n, &f->cf) != 0 && !f->cf.nsym) return;
    SxW W; memset(&W, 0, sizeof W); SxW *w = &W; w->f = f; w->fi = fi; w->L = f->lang; w->fnx = -1;
    for (int s = 0; s < f->cf.nsym; s++) {
        const CoderSym *y = &f->cf.sym[s];
        if (y->kind != CK_FUNC && y->kind != CK_METHOD && y->kind != CK_CTOR) continue;
        if (y->byte1 <= y->byte0 || y->byte1 > f->n || (y->flags & CSF_DECL)) continue;
        const int t0 = sx_dv_tokat(f, y->byte0), t1 = sx_dv_tokat(f, y->byte1); if (t0 >= t1) continue;
        const char *nm = sx_ins(y->name); const char *dot = strrchr(nm, '.'); if (dot && dot[1]) nm = sx_ins(dot + 1);
        int at = -1; for (int i = t0; i < t1; i++) if (t_is(w, i, nm)) { at = i; break; }
        int po = -1; for (int i = at < 0 ? t0 : at + 1; i < t1; i++) { if (t_op(w, i, O1('('))) { po = i; break; } if (t_op(w, i, O1('{')) || t_op(w, i, O1(';'))) break; }
        SxFn *F = SX_PUSH(X->fn, X->nfn, X->cfn); F->name = nm; F->file = fi; F->sym = s; F->t0 = t0; F->t1 = t1; F->line = y->line0; F->isctor = y->kind == CK_CTOR || !strcmp(nm, "__init__") || !strcmp(nm, "constructor");
        if (y->parent >= 0 && y->parent < f->cf.nsym) F->cls = sx_ins(f->cf.sym[y->parent].name);
        int from = at < 0 ? t0 : at + 1;
        if (po >= 0) { F->p0 = po + 1; F->p1 = t_close(w, po, t1); from = F->p1 + 1; }
        F->b0 = F->b1 = t1;
        int k = from; while (k < t1 && !t_op(w, k, O1('{'))) k = t_skip(w, k, t1);
        if (k < t1) { F->b0 = k + 1; F->b1 = t_close(w, k, t1); }
        else { for (k = from; k < t1; k++) { if (t_op(w, k, O2('=', '>'))) { F->b0 = k + 1; F->b1 = t1; F->expr = 1; break; } if (w->L == CL_PY && t_op(w, k, O1(':'))) { F->b0 = k + 1; F->b1 = t1; break; } } }
        if (at > t0) {      /* decoradores e anotacoes antes do nome; em Go, o nome do receptor */
            if (w->L == CL_GO) { if (t_op(w, t0 + 1, O1('(')) && t0 + 2 < at && TT(t0 + 2)->t == T_ID) { const char *rv = sx_in(TT(t0 + 2)->s, TT(t0 + 2)->n); int e = t_close(w, t0 + 1, at); if (e > t0 + 2 && TT(e - 1)->t == T_ID) F->cls = sx_in(TT(e - 1)->s, TT(e - 1)->n); F->deco = rv; F->ndeco = strlen(rv); } }
            else if (TT(at)->off > y->byte0) { F->deco = f->text + y->byte0; F->ndeco = TT(at)->off - y->byte0; }
        }
        f->fnat[t0] = X->nfn - 1;
    }
}
static void sx_dv_fnhash(void) {
    X->nfnh = 64; while (X->nfnh < X->nfn * 2 + 8) X->nfnh *= 2;
    X->fnh = (int *)malloc(sizeof(int) * (size_t)X->nfnh); for (int i = 0; i < X->nfnh; i++) X->fnh[i] = -1;
    for (int i = 0; i < X->nfn; i++) { int h = sx_fnhash(X->fn[i].name); while (X->fnh[h] >= 0) h = (h + 1) & (X->nfnh - 1); X->fnh[h] = i; }
}

/* ---- uma passada ---- */
static int sx_dv_route(const SxFn *F) { static const char *const R[] = {".route(", ".get(", ".post(", ".put(", ".delete(", ".patch("}; if (!F->deco || !memchr(F->deco, '@', F->ndeco)) return 0; for (int i = 0; i < 6; i++) if (sx_cistr(F->deco, F->ndeco, R[i])) return 1; return 0; }
static void sx_dv_top(int fi) {
    SxFile *f = &X->f[fi]; SxW w; memset(&w, 0, sizeof w); w.f = f; w.fi = fi; w.L = f->lang; w.fnx = -1;
    s_free(&f->gs); w_block(&w, 0, f->nt); w.s.dead = 0; s_move(&f->gs, &w.s);
}
static void sx_dv_fn(int gi) {
    SxFn *F = &X->fn[gi]; SxFile *f = &X->f[F->file]; SxW W; memset(&W, 0, sizeof W); SxW *w = &W; w->f = f; w->fi = F->file; w->L = f->lang; w->fn = F; w->fnx = gi;
    const char *pn[SX_NP] = {0}; int pt[SX_NP] = {0}, np = 0;
    if (F->p1 > F->p0) w_params(w, F->p0, F->p1, pn, pt, &np, 1);
    if (np > SX_NP) np = SX_NP;
    F->np = np; memcpy(F->pn, pn, sizeof pn); memcpy(F->pt, pt, sizeof pt);
    const int route = f->lang == CL_PY && sx_dv_route(F);
    for (int k = 0; k < np; k++) {
        if (!pn[k] || sx_inl("self cls", pn[k])) continue;
        SxVar *x = s_get(&w->s, pn[k]); x->ps = PS_OTHER; x->fl |= XF_PARAM | ((pt[k] & 2) ? XF_PTR : 0) | ((pt[k] & 1) ? XF_NUM : 0);
        const uint16_t all = (pt[k] & 1) ? TC_MEM : TC_ALL;
        x->v.pc[k] = all; x->v.fl &= (uint8_t)~VF_CONST;
        if (k == 1 && sx_c(f->lang) && !strcmp(F->name, "main")) { x->v.cls = all; x->v.fl |= VF_LOCAL; x->v.tr = sx_trace(0, F->file, F->line, sx_note("`%.80s`: data from outside (command line)", pn[k])); }
        if ((pt[k] & 8) || (route && !(pt[k] & 1))) { x->v.cls = all; x->v.tr = sx_trace(0, F->file, F->line, sx_note("`%.80s`: parameter filled by the HTTP request", pn[k])); }
    }
    w->nx = 0;
    if (F->b0 < F->b1) { if (F->expr) w_ret(w, F->b0, F->b1, t_ln(w, F->b0)); else w_block(w, F->b0, F->b1); }
    if (!w->s.dead) { const int line = t_ln(w, F->b1 < f->nt ? F->b1 : f->nt - 1); sx_mem_exit(w, line, NULL); sx_conc_exit(w, line); }
    for (int k = 0; k < np; k++) F->frees[k] = w->nx && w->xfree[k] == w->nx;
    s_free(&w->s); for (int z = 0; z < w->nlab; z++) s_free(&w->lab[z].s);
}
static void sx_dv_pass(void) {
    X->changed = 0; X->nlp = X->nacc = X->nthr = X->nsig = 0;
    for (int i = 0; i < X->nfn; i++) { X->fn[i].reach = 0; X->fn[i].called = 0; X->fn[i].nclk = 0; }
    for (int i = 0; i < X->nf; i++) if (X->f[i].nt) sx_dv_top(i);
    for (int i = 0; i < X->nfn; i++) { if (X->tmax > 0 && sx_now() - X->t0 > X->tmax) { X->truncated = 1; break; } sx_dv_fn(i); }
}
static void sx_dv_analyze(void) {
    for (int i = 0; i < X->nf; i++) if (sx_dv_flowlang(X->f[i].lang) && X->f[i].n) { sx_lex_file(&X->f[i]); sx_dv_funcs(i); }
    sx_dv_fnhash();
    X->report = 0; for (int p = 0; p < 4; p++) { sx_dv_pass(); if (!X->changed) break; }
    X->report = 1; sx_dv_pass();
    if (X->groups & SG_CONC) sx_conc_final();
    for (int i = 0; i < X->nf; i++) {
        SxFile *f = &X->f[i]; if (f->nt) sx_misuse_file(i);
        sx_conf_file(i); sx_deps_file(i);
        if (!ign_secret_name(f->rel)) sx_sec_file(i);      /* .env e afins: e o lugar deles, se o git nao os rastreia (sx_sec_git) */
    }
    sx_sec_git();
}

/* ---- relatorio ---- */
static int sx_dv_cmp(const void *a, const void *b) {
    const SxFind *x = (const SxFind *)a, *y = (const SxFind *)b;
    if (x->sev != y->sev) return y->sev - x->sev;
    if (x->conf != y->conf) return y->conf - x->conf;
    const int c = strcmp(X->f[x->file].rel, X->f[y->file].rel); return c ? c : x->line - y->line;
}
static int sx_dv_secretline(int file, int line) { for (int i = 0; i < X->nr; i++) if (X->r[i].file == file && X->r[i].line == line && g_sx_rule[X->r[i].rule].group == SG_SECRET) return 1; return 0; }
typedef struct { char *out; size_t n, cap; long line, from, limit, shown; int more; } SxOut;
__attribute__((format(printf, 2, 3))) static void dv_line(SxOut *o, const char *fmt, ...) {
    char l[900]; va_list ap; va_start(ap, fmt); int k = vsnprintf(l, sizeof l, fmt, ap); va_end(ap); if (k < 0) return; if ((size_t)k >= sizeof l) k = (int)sizeof l - 1;
    for (int i = 0; i < k; i++) if ((unsigned char)l[i] < 32 && l[i] != '\t') l[i] = ' ';      /* o texto vem de arquivos estranhos */
    if (o->line++ < o->from || o->more) return;
    if (o->shown >= o->limit || o->n + (size_t)k + 80 > o->cap) { o->more = 1; o->line--; return; }
    memcpy(o->out + o->n, l, (size_t)k); o->n += (size_t)k; o->out[o->n++] = '\n'; o->out[o->n] = 0; o->shown++;
}
static void sx_dv_report(const SxReq *q, char *out, size_t cap) {
    SxOut o = {out, 0, cap, 0, q->from < 0 ? 0 : q->from, q->limit <= 0 ? 120 : q->limit > 4000 ? 4000 : q->limit, 0, 0}; if (cap) out[0] = 0;
    if (X->nr) qsort(X->r, (size_t)X->nr, sizeof *X->r, sx_dv_cmp);
    int ns[4] = {0}, hidden = 0, shown = 0;
    for (int i = 0; i < X->nr; i++) { const SxFind *r = &X->r[i]; if (r->conf < q->minconf || r->sev < q->minsev || (q->rule && *q->rule && strcmp(q->rule, g_sx_rule[r->rule].id))) hidden++; else { ns[r->sev]++; shown++; } }
    dv_line(&o, "audit of %s: %d files, %lld lines, %d findings (%d critical, %d high, %d medium, %d low)%s", q->path, X->nf, X->lines, shown, ns[3], ns[2], ns[1], ns[0], shown ? "" : ". Nothing found by these rules is not proof of safety.");
    if (hidden) dv_line(&o, "%d more hidden by min_confidence, severity or rule (min_confidence=low shows the uncertain ones)", hidden);
    if (X->toobig || X->unread || X->skipped) dv_line(&o, "not read: %d larger than 1 MB, %d unreadable, %d binary", X->toobig, X->unread, X->skipped);
    if (X->truncated) dv_line(&o, "incomplete: the time or file limit was reached; audit a smaller folder");
    int num = 0;
    for (int i = 0; i < X->nr && !o.more; i++) {
        const SxFind *r = &X->r[i]; const SxRule *R = &g_sx_rule[r->rule];
        if (r->conf < q->minconf || r->sev < q->minsev || (q->rule && *q->rule && strcmp(q->rule, R->id))) continue;
        dv_line(&o, "%s", "");
        dv_line(&o, "%d. [%s, confidence %s] %s CWE-%d  %s:%d", ++num, g_sx_sev[r->sev], g_sx_conf[r->conf], R->id, R->cwe, X->f[r->file].rel, r->line);
        if (!sx_dv_secretline(r->file, r->line)) { size_t n; const char *l = sx_line(&X->f[r->file], r->line, &n); if (n) dv_line(&o, "   code: %.*s", (int)(n < 160 ? n : 160), l); }
        dv_line(&o, "   why: %s: %s%s", R->title, r->what, r->more ? " (and other cases on this line)" : "");
        if (r->nst > 1) { char t[800] = ""; size_t m = 0; for (int k = 0; k < r->nst && m + 160 < sizeof t; k++) m += (size_t)snprintf(t + m, sizeof t - m, "%s%s:%d %.100s", k ? " -> " : "", X->f[r->st[k].file].rel, r->st[k].line, r->st[k].note); dv_line(&o, "   path: %s", t); }
        dv_line(&o, "   fix: %s", R->fix);
    }
    if (o.more) o.n += (size_t)snprintf(out + o.n, cap - o.n, "[more: call again with from=%ld]\n", o.line);
}

static void sx_dv_free(void) {
    for (int i = 0; i < X->nf; i++) { SxFile *f = &X->f[i]; free(f->path); free(f->rel); free(f->text); free(f->tk); free(f->fnat); free(f->sup); free(f->supr); s_free(&f->gs); coder_file_free(&f->cf); }
    for (int i = 0; i < X->nfn; i++) free(X->fn[i].sink);
    for (int i = 0; i < X->nblk; i++) free(X->blk[i]);
    free(X->f); free(X->fn); free(X->tr); free(X->r); free(X->mac); free(X->fld); free(X->cl); free(X->lp); free(X->acc); free(X->thr); free(X->sig); free(X->blk); free(X->ih); free(X->fnh); free(X->note.p);
    free(X); X = NULL;
    for (int i = 0; i < g_sx_nmc; i++) free(g_sx_nm[i]);
    free(g_sx_nm); g_sx_nm = NULL; g_sx_nmn = g_sx_nmc = 0;      /* as chaves apontavam para a arena */
}
/* a analise inteira de um arquivo ou pasta; erro comeca com "error:" */
static void sx_run(const SxReq *q, char *out, size_t cap) {
    struct stat st; if (!q->path || !*q->path) { snprintf(out, cap, "error: missing path (the file or folder to audit)"); return; }
    if (stat(q->path, &st) != 0) { snprintf(out, cap, "error: cannot open %.300s: %s", q->path, strerror(errno)); return; }
    X = (SxX *)calloc(1, sizeof *X); if (!X) { snprintf(out, cap, "error: out of memory"); return; }
    X->groups = q->groups ? q->groups : SG_ALL; X->t0 = sx_now(); X->tmax = q->tmax > 0 ? q->tmax : 90;
    if (S_ISDIR(st.st_mode)) { snprintf(X->root, sizeof X->root, "%s", q->path); sx_dv_walk(q->path, "", 0); }
    else { const char *b = strrchr(q->path, '/'); snprintf(X->root, sizeof X->root, "%.*s", b ? (int)(b - q->path) : 1, b ? q->path : "."); sx_dv_add(q->path, b ? b + 1 : q->path); }
    if (q->notests) for (int i = 0; i < X->nf; i++) if (X->f[i].test) X->f[i].scope = 0;
    sx_dv_analyze(); sx_dv_report(q, out, cap); sx_dv_free();
}
