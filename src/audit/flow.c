/* ---------- audit/flow.c: fluxo de dados ----------
 * Um percurso por funcao, sensivel a ordem e a ramos, sobre os tokens de lex.c. Cada variavel guarda de que classes de destino o valor e perigoso
 * (SxVal.cls), e o mesmo SE o parametro i da funcao for (SxVal.pc[i]): disso sai o resumo da funcao (parametro -> destino, parametro -> retorno,
 * origem -> retorno), aplicado em cada chamada, em qualquer arquivo. Uma condicao que confere o valor (lista fixa, regex, prefixo, limite) o limpa
 * so no ramo em que vale. Memoria (mem.c) e travas (conc.c) usam o mesmo percurso. Na duvida entre calar e acusar, cala: ver docs/audit.md. */
typedef struct { const char *k; int L; const SxSrc *src; const SxSnk *snk[4]; int nsnk; uint16_t san; uint8_t scalar, prop, store, lock, unlock, valid, issan; } SxNm;
typedef struct SxW { SxFile *f; int fi, L; SxFn *fn; int fnx; SxState s; int loop, sw, depth, gdepth, gloop, stmt0; SxState *brk, *cont; struct { const char *k; SxState s; } lab[24]; int nlab;
                     SxVal cbv, cret; int incl; int nx, xfree[SX_NP], xclean[SX_NP]; uint16_t xcl[SX_NP]; const char *glob[32]; int nglob; } SxW;
typedef struct { SxVal v; const char *chain, *base; int nx, call; } SxPx;
typedef struct { int n, a[12], b[12]; const char *kw[12]; SxVal v[12]; const char *ch[12]; int more; } SxArgs;
static SxNm **g_sx_nm; static int g_sx_nmn, g_sx_nmc;
static SxVal w_expr(SxW *w, int a, int b);
static SxPx w_one(SxW *w, int i, int b);
static int w_stmt(SxW *w, int i, int e);
static void w_block(SxW *w, int a, int b);
static void w_refine(SxW *w, int a, int b, int truth);
static void sx_mem_touch(SxW *w, const char *k, int line, const char *how);
static int sx_mem_call(SxW *w, const char *nm, SxArgs *A, int line, SxVal *rv);
static void sx_mem_exit(SxW *w, int line, const char *retk);
static void sx_mem_decl(SxW *w, SxVar *v, int line);
static void sx_mem_index(SxW *w, const char *k, int a, int b, int line);
static long c_int(SxW *w, int a, int b);
static void sx_conc_call(SxW *w, const SxNm *N, const char *nm, const char *recv, SxArgs *A, int line);
static void sx_conc_access(SxW *w, const char *k, int wr, int rmw, int line);
static void sx_conc_exit(SxW *w, int line);
static void sx_misuse_call(SxW *w, const char *nm, SxArgs *A, int line);

/* a tabela guarda ponteiros: quem chama segura o SxNm enquanto avalia outras expressoes, e a tabela pode crescer no meio */
static const SxNm *sx_nm(const char *k, int L) {
    if (g_sx_nmn * 2 >= g_sx_nmc) { SxNm **o = g_sx_nm; const int oc = g_sx_nmc; g_sx_nmc = oc ? oc * 2 : 4096; g_sx_nm = (SxNm **)calloc((size_t)g_sx_nmc, sizeof *o);
        for (int i = 0; i < oc; i++) if (o[i]) { size_t h = (((uintptr_t)o[i]->k >> 3) * 31 + (size_t)o[i]->L) & (size_t)(g_sx_nmc - 1); while (g_sx_nm[h]) h = (h + 1) & (size_t)(g_sx_nmc - 1); g_sx_nm[h] = o[i]; } free(o); }
    size_t h = (((uintptr_t)k >> 3) * 31 + (size_t)L) & (size_t)(g_sx_nmc - 1); while (g_sx_nm[h] && (g_sx_nm[h]->k != k || g_sx_nm[h]->L != L)) h = (h + 1) & (size_t)(g_sx_nmc - 1);
    if (g_sx_nm[h]) return g_sx_nm[h];
    SxNm *N = g_sx_nm[h] = (SxNm *)calloc(1, sizeof *N);
    g_sx_nmn++; N->k = k; N->L = L; const int lb = sx_lbit(L);
    for (size_t i = 0; i < sizeof g_sx_src / sizeof *g_sx_src; i++) if ((g_sx_src[i].langs & lb) && sx_match(g_sx_src[i].names, k, L == CL_C || L == CL_CPP)) { N->src = &g_sx_src[i]; break; }
    for (size_t i = 0; i < sizeof g_sx_snk / sizeof *g_sx_snk && N->nsnk < 4; i++) if ((g_sx_snk[i].langs & lb) && sx_match(g_sx_snk[i].names, k, g_sx_snk[i].fl & SF_NOMETH)) N->snk[N->nsnk++] = &g_sx_snk[i];
    for (size_t i = 0; i < sizeof g_sx_san / sizeof *g_sx_san; i++) if ((g_sx_san[i].langs & lb) && sx_match(g_sx_san[i].names, k, 0)) N->san |= g_sx_san[i].cls;
    const char *l = strrchr(k, '.'); const int meth = l != NULL; l = l ? l + 1 : k;
    N->scalar = meth && sx_inl(g_sx_scalar, l); N->store = meth && sx_inl(g_sx_store, l); N->prop = (uint8_t)sx_match(g_sx_prop, k, 0);
    N->lock = (uint8_t)sx_match(g_sx_locks, k, 0); N->unlock = (uint8_t)sx_match(g_sx_unlocks, k, 0); N->valid = (uint8_t)sx_isvalid(k); N->issan = (uint8_t)sx_issan(k);
    return N;
}

/* ---- valores e estado ---- */
static SxVal v_const(void) { SxVal v = {0}; v.fl = VF_CONST; return v; }
static SxVal v_none(void) { SxVal v = {0}; return v; }
static int v_dirty(const SxVal *v, uint16_t c) { if (v->cls & c) return 1; for (int i = 0; i < SX_NP; i++) if (v->pc[i] & c) return 1; return 0; }
static SxVal v_union(SxVal a, SxVal b) {
    SxVal r = a; r.cls |= b.cls; for (int i = 0; i < SX_NP; i++) r.pc[i] |= b.pc[i];
    r.fl = (uint8_t)(((a.fl | b.fl) & (VF_SQL | VF_HTML | VF_STR | VF_CREDS)) | (a.fl & b.fl & VF_CONST));
    /* marcas de origem: valem se todo lado contaminado as tem */
    for (int k = VF_WEAK; k <= VF_OBJ; k <<= 1) if (k == VF_WEAK || k == VF_LOCAL || k == VF_OBJ) { const int ta = v_dirty(&a, TC_ALL), tb = v_dirty(&b, TC_ALL); if ((ta || tb) && (!ta || (a.fl & k)) && (!tb || (b.fl & k))) r.fl |= (uint8_t)k; }
    if (!a.cls) r.tr = b.tr;
    if (!a.ptr) r.ptr = b.ptr;
    return r;
}
static SxVal v_mask(SxVal v, uint16_t keep) { v.cls &= keep; int any = v.cls; for (int i = 0; i < SX_NP; i++) any |= v.pc[i] &= keep; if (!any) v.tr = v.ptr = 0; v.fl &= (uint8_t)~VF_CONST; return v; }
static SxVal v_weak(SxVal v) { if (v_dirty(&v, TC_ALL)) v.fl |= VF_WEAK; return v; }
static SxVal v_num(SxVal v) { const int c = v.fl & VF_CONST; v = v_mask(v, TC_MEM); v.fl = (uint8_t)((v.fl & (VF_WEAK | VF_LOCAL)) | c); return v; }
static SxVar *s_find(SxState *s, const char *k) { for (int i = s->n - 1; i >= 0; i--) if (s->v[i].k == k) return &s->v[i]; return NULL; }
static SxVar *s_get(SxState *s, const char *k) {
    SxVar *v = s_find(s, k); if (v) return v;
    v = SX_PUSH(s->v, s->n, s->cap); v->k = k; v->ps = PS_OTHER; v->buf = v->ub = -1; v->el = 0; return v;
}
static SxState s_copy(const SxState *s) { SxState r = *s; r.cap = s->n + 8; r.v = (SxVar *)malloc(sizeof(SxVar) * (size_t)r.cap); if (s->n) memcpy(r.v, s->v, sizeof(SxVar) * (size_t)s->n); return r; }
static void s_free(SxState *s) { free(s->v); memset(s, 0, sizeof *s); }
static void s_move(SxState *d, SxState *s) { free(d->v); *d = *s; memset(s, 0, sizeof *s); }
/* junta b em a (dois caminhos que se encontram); b continua valido */
static void s_join(SxState *a, const SxState *b) {
    if (b->dead) return;
    if (a->dead) { SxState c = s_copy(b); free(a->v); *a = c; return; }
    for (int i = 0; i < a->n; i++) { SxVar *x = &a->v[i]; const SxVar *y = s_find((SxState *)b, x->k);
        if (!y) { x->ps |= PS_OTHER; x->ub = -1; continue; }
        x->v = v_union(x->v, y->v); x->ps |= y->ps; x->fl = ((x->fl | y->fl) & ~XF_CHECKED) | (x->fl & y->fl & XF_CHECKED);
        if (x->id != y->id && y->id) { if (!x->id) x->id = y->id; }
        if (!x->aline) x->aline = y->aline;
        if (!x->fline) x->fline = y->fline;
        x->buf = x->buf == y->buf ? x->buf : -1; x->ub = x->ub >= 0 && y->ub >= 0 ? (x->ub > y->ub ? x->ub : y->ub) : -1; if (x->lenof != y->lenof) x->lenof = NULL; }
    const int n0 = a->n; for (int i = 0; i < b->n; i++) { int has = 0; for (int j = 0; j < n0; j++) if (a->v[j].k == b->v[i].k) { has = 1; break; } if (!has) { SxVar *x = SX_PUSH(a->v, a->n, a->cap); *x = b->v[i]; x->ps |= PS_OTHER; x->ub = -1; } }
    int n = 0; for (int i = 0; i < a->nlk; i++) for (int j = 0; j < b->nlk; j++) if (a->lk[i] == b->lk[j]) { a->lk[n] = a->lk[i]; a->lkl[n++] = a->lkl[i]; break; }
    a->nlk = n; if (b->ndefer > a->ndefer) { memcpy(a->defer, b->defer, sizeof a->defer); a->ndefer = b->ndefer; }
}
static void s_dropsub(SxState *s, const char *k) { const size_t l = strlen(k); int n = 0; for (int i = 0; i < s->n; i++) { if (!strncmp(s->v[i].k, k, l) && s->v[i].k[l] == '.') continue; s->v[n++] = s->v[i]; } s->n = n; }

/* ---- acesso a tokens ---- */
#define TT(i) (&w->f->tk[i])
static int t_is(const SxW *w, int i, const char *s) { if (i < 0 || i >= w->f->nt) return 0; const SxTok *t = TT(i); return t->t == T_ID && strlen(s) == t->n && !memcmp(t->s, s, t->n); }
static int t_in(const SxW *w, int i, const char *l) { return i >= 0 && i < w->f->nt && TT(i)->t == T_ID && sx_word(l, TT(i)->s, TT(i)->n); }
static int t_op(const SxW *w, int i, uint32_t op) { return i >= 0 && i < w->f->nt && TT(i)->t == T_P && TT(i)->op == op; }
static int t_skip(const SxW *w, int i, int b) { const SxTok *t = TT(i); if (t->t == T_P && (t->op == O1('(') || t->op == O1('[') || t->op == O1('{'))) { const int m = t->mt; return m < 0 || m >= b ? b : m + 1; } return i + 1; }
static int t_find(const SxW *w, int a, int b, uint32_t op) { for (int i = a; i < b; i = t_skip(w, i, b)) if (t_op(w, i, op)) return i; return -1; }
static int t_has(const SxW *w, int a, int b, const char *id) { for (int i = a; i < b; i++) if (t_is(w, i, id)) return 1; return 0; }
static int t_close(const SxW *w, int i, int b) { const int m = TT(i)->mt; return m < 0 || m > b ? b : m; }
static int t_ln(const SxW *w, int i) { return i < w->f->nt ? TT(i)->line : w->f->nt ? TT(w->f->nt - 1)->line : 1; }

/* ---- origem de uma cadeia ---- */
static SxVal v_src(SxW *w, const SxSrc *s, const char *k, int line, int whole) {
    SxVal v = {0}; v.cls = s->cls; v.fl = (uint8_t)(s->fl & ~VF_OBJ); if ((s->fl & VF_OBJ) && whole) v.fl |= VF_OBJ;
    v.tr = sx_trace(0, w->fi, line, sx_note("`%.80s`: data from outside (%s)", k, s->what)); return v;
}
static SxVal v_field(SxW *w, const char *k) {      /* campo do objeto ou variavel do arquivo, gravados em outra funcao */
    if ((!strncmp(k, "self.", 5) || !strncmp(k, "this.", 5) || !strncmp(k, "$this.", 6)) && w->fn && w->fn->cls) {
        const char *q = sx_note("%s|%s", w->fn->cls, strchr(k, '.') + 1); for (int i = 0; i < X->ncl; i++) if (X->cl[i].k == q) return X->cl[i].v;
    }
    if (w->fnx >= 0) { SxVar *g = s_find(&w->f->gs, k); if (g) { SxVal v = g->v; memset(v.pc, 0, sizeof v.pc); v.ptr = 0; return v; } }
    return v_none();
}
static SxVal v_var(SxW *w, const char *k, int line) {
    SxVar *x = s_find(&w->s, k);
    if (x) { SxVal v = x->v; if (!(v.fl & VF_CONST)) { const size_t l = strlen(k); for (int i = 0; i < w->s.n; i++) if (!strncmp(w->s.v[i].k, k, l) && w->s.v[i].k[l] == '.') v = v_union(v, w->s.v[i].v); } return v; }
    const SxNm *N = sx_nm(k, w->L); if (N->src && !(N->src->names[0] == '.' && 0)) return v_src(w, N->src, k, line, 1);
    SxVal v = v_none(); const size_t l = strlen(k); int sub = 0;
    for (int i = 0; i < w->s.n; i++) if (!strncmp(w->s.v[i].k, k, l) && w->s.v[i].k[l] == '.') { v = sub++ ? v_union(v, w->s.v[i].v) : w->s.v[i].v; }
    if (sub) return v;
    char t[240]; if (l < sizeof t) { memcpy(t, k, l + 1); char *d; while ((d = strrchr(t, '.')) && d != t) { *d = 0; const char *p = sx_ins(t); x = s_find(&w->s, p); if (x) { v = x->v; v.fl &= (uint8_t)~(VF_CONST | VF_OBJ); return v; } N = sx_nm(p, w->L); if (N->src) return v_src(w, N->src, k, line, 0); } }
    return v_field(w, k);
}

/* ---- destinos ---- */
static void w_hit(SxW *w, int rule, uint16_t bit, SxVal v, int tok, const char *what, int sev, int conf) {
    const int line = t_ln(w, tok);
    if (v.cls & bit) {
        if (v.fl & VF_WEAK) conf = 0;
        if (sev < 0) sev = g_sx_rule[rule].sev;
        if ((v.fl & VF_LOCAL) && sev > SV_MED && rule != SR_FMT && rule != SR_OVF) sev--;
        SxFind *r = sx_report(rule, w->fi, line, sev, conf, what);
        if (r) { sx_steps(r, v.tr); sx_steps(r, sx_trace(0, w->fi, line, sx_ins(what))); }
    }
    if (w->fnx < 0) return;
    for (int k = 0; k < SX_NP; k++) if (v.pc[k] & bit) {
        SxFn *F = w->fn; int has = 0; for (int i = 0; i < F->nsink; i++) if (F->sink[i].k == k && F->sink[i].rule == rule && F->sink[i].line == line && F->sink[i].file == w->fi) { has = 1; F->sink[i].fl &= (uint8_t)(v.fl | ~VF_WEAK); }
        if (has || F->nsink >= 24) continue;
        SxSink *s = SX_PUSH(F->sink, F->nsink, F->csink); s->k = k; s->rule = rule; s->line = line; s->file = w->fi; s->bit = bit; s->fl = v.fl & VF_WEAK; s->ptr = sx_trace(v.ptr, w->fi, line, sx_ins(what)); X->changed = 1;
    }
}
static uint16_t sx_bit(int rule) { static const uint16_t B[] = {[SR_SQL] = TC_SQL, [SR_CMD] = TC_CMD, [SR_CODE] = TC_CODE, [SR_XSS] = TC_XSS, [SR_PATH] = TC_PATH, [SR_URL] = TC_URL, [SR_DESER] = TC_DESER, [SR_REDIR] = TC_REDIR, [SR_TMPL] = TC_TMPL, [SR_NOSQL] = TC_NOSQL, [SR_LDAP] = TC_LDAP}; return (size_t)rule < sizeof B / sizeof *B ? B[rule] : 0; }
static int a_kwtrue(const SxW *w, const SxArgs *A, const char *k) {      /* shell=True / {shell: true} */
    for (int i = 0; i < A->n; i++) { if (A->kw[i] && !strcmp(A->kw[i], k)) return t_in(w, A->a[i], "True true 1");
        for (int j = A->a[i]; j + 2 < A->b[i]; j++) if (t_is(w, j, k) && t_op(w, j + 1, O1(':'))) return !t_in(w, j + 2, "false False"); }
    return 0;
}
static int a_shell(const SxW *w, int a, int b) {      /* sh -c no meio dos argumentos: os seguintes sao texto de shell. Devolve o token do -c, ou -1 */
    int sh = 0; for (int i = a; i < b; i++) if (TT(i)->t == T_STR) { char s[24]; snprintf(s, sizeof s, "%.*s", (int)(TT(i)->n < 23 ? TT(i)->n : 23), TT(i)->s);
        if (sx_ends(s, "sh") || !strcmp(s, "cmd") || !strcmp(s, "cmd.exe") || !strcmp(s, "powershell")) sh = 1; else if (sh && (!strcmp(s, "-c") || !strcasecmp(s, "/c") || !strcmp(s, "-lc") || !strcmp(s, "-Command"))) return i; }
    return -1;
}
static int sx_dbrecv(const char *r) {
    if (!r) return 0;
    const char *p = strrchr(r, '.'); char t[64]; snprintf(t, sizeof t, "%s", p ? p + 1 : r); for (char *c = t; *c; c++) *c = (char)tolower((unsigned char)*c);
    char *e = strchr(t, '('); if (e) *e = 0;
    const char *b = t[0] == '$' || t[0] == '_' ? t + 1 : t;
    return sx_inl("cursor cur c db conn connection con pool sequelize knex session engine stmt statement jdbc jdbctemplate em entitymanager pdo mysqli database tx sqlite mysql pg pgclient client prisma objects dbh wpdb link sqlitedatabase createstatement getconnection", b) || sx_ends(b, "db") || sx_ends(b, "conn") || sx_ends(b, "cursor");
}
static void w_sinks(SxW *w, const SxNm *N, const char *nm, const char *recv, SxVal rv, SxArgs *A, int tok) {
    for (int z = 0; z < N->nsnk; z++) {
        const SxSnk *S = N->snk[z]; const uint16_t bit = sx_bit(S->rule); int from = -1, conf = 2;
        if ((S->fl & SF_CP) && !w->f->hascp) continue;
        if ((S->fl & SF_MONGO) && !w->f->hasmongo) continue;
        if ((S->fl & SF_SHELLKW) && !a_kwtrue(w, A, "shell")) { if (!A->n || (from = a_shell(w, A->a[0], A->b[A->n - 1])) < 0) continue; }
        if (S->fl & SF_SHELLARG) { if (!A->n || (from = a_shell(w, A->a[0], A->b[A->n - 1])) < 0) continue; }
        if (S->fl & SF_YAML) { int safe = 0; for (int i = 0; i < A->n; i++) for (int j = A->a[i]; j < A->b[i]; j++) if (TT(j)->t == T_ID && sx_cistr(TT(j)->s, TT(j)->n, "safe")) safe = 1; if (safe) continue; }
        if (S->rule == SR_CODE && w->L == CL_PHP && A->n && t_op(w, A->a[0], O1('(')) && 0) continue;
        if (S->rule == SR_XSS && (S->fl & SF_RESP)) { if (w->L == CL_GO && !(A->n && A->ch[0] && (sx_inl("w rw res writer resp", A->ch[0]) || sx_ends(A->ch[0], ".Writer")))) continue; if (!strncmp(nm, "System.", 7)) continue; }
        if (S->rule == SR_REDIR && w->L == CL_PHP) { int k = A->n ? A->a[0] : -1; while (k >= 0 && k < A->b[0] && TT(k)->t != T_STR) k++; if (k < 0 || k >= A->b[0] || strncasecmp(TT(k)->s, "location:", 9)) continue; }
        if (S->rule == SR_XSS && !strcmp(nm, "document.write") && !A->n) continue;
        if (S->fl & SF_ALLARGS) { w_hit(w, S->rule, bit, rv, tok, sx_note("`%.80s` opens a path chosen by it", nm), -1, 2); continue; }
        for (int i = 0; i < A->n && i < 8; i++) {
            if (from < 0 && !(S->args >> i & 1)) continue;
            SxVal v = A->v[i];
            if (from >= 0) { if (A->b[i] <= from + 1) continue; if (A->a[i] <= from) { SxVal u = v_none(); int j = from + 1; if (t_op(w, j, O1(','))) j++; u = w_expr(w, j, t_op(w, A->b[i] - 1, O1(']')) || t_op(w, A->b[i] - 1, O1('}')) ? A->b[i] - 1 : A->b[i]); v = u; } }
            if (A->kw[i] && !sx_inl("args query sql statement command cmd url path file filename location data content body string source", A->kw[i])) continue;
            if (!v_dirty(&v, bit)) continue;
            if ((S->fl & SF_SQLISH) && !(v.fl & VF_SQL) && !sx_dbrecv(recv) && !strstr(nm, "Command") && !strstr(nm, "Raw")) continue;
            if ((S->fl & SF_SQLISH) && sx_ends(nm, ".exec") && !(v.fl & VF_SQL) && !sx_dbrecv(recv)) continue;
            if ((S->fl & SF_HTMLISH) && !(v.fl & VF_HTML)) { if ((S->fl & SF_RESP) || (v.fl & VF_OBJ)) continue; conf = 1; }
            if (S->rule == SR_NOSQL) { conf = 1; }
            const char *what = S->rule == SR_CODE && strstr(nm, "clude") ? sx_note("`%.80s` includes a file chosen by it", nm) : sx_note("it reaches `%.80s`", nm);
            w_hit(w, S->rule, bit, v, tok, what, -1, conf);
        }
    }
}

/* ---- chamada de funcao do projeto ---- */
static int sx_fnhash(const char *k) { return (int)((((uintptr_t)k >> 3) * 2654435761u) & (size_t)(X->nfnh - 1)); }
static int w_resolve(const SxW *w, const char *nm, int nargs) {      /* a funcao chamada: a do mesmo arquivo; senao a unica do projeto com este nome */
    const char *l = strrchr(nm, '.'); const char *s = l ? sx_ins(l + 1) : nm; int best = -1, n = 0, same = -1, ns = 0;
    const int selfc = !strncmp(nm, "self.", 5) || !strncmp(nm, "this.", 5) || !strncmp(nm, "$this.", 6);
    for (int h = sx_fnhash(s); X->fnh[h] >= 0; h = (h + 1) & (X->nfnh - 1)) { const SxFn *F = &X->fn[X->fnh[h]]; if (F->name != s) continue;
        const int fl = X->f[F->file].lang; if (fl != w->L && !(sx_c(fl) && sx_c(w->L)) && !(sx_js(fl) && sx_js(w->L))) continue;
        int np = F->np; if (np && (F->pn[0] == NULL || sx_inl("self cls", F->pn[0]))) np--;
        if (nargs > np && np < SX_NP && !sx_js(w->L) && !(F->pt[F->np ? F->np - 1 : 0] & 1024)) continue;
        if (F->file == w->fi) { if (selfc && w->fn && w->fn->cls && F->cls != w->fn->cls) continue; same = X->fnh[h]; ns++; }
        best = X->fnh[h]; n++; }
    if (ns == 1) { if (l && !selfc && !X->fn[same].cls && !sx_c(w->L) && w->L != CL_GO && w->L != CL_JS && w->L != CL_TS) return -1; return same; }
    if (n != 1 || ns > 1) return -1;
    if (l && !selfc && X->fn[best].cls && sx_inl("get set add run execute query open close read write find update delete remove send start stop save load init create append push pop apply call next format parse render build", s)) return -1;      /* nome comum: pode ser de outra biblioteca */
    return best;
}
static SxVal w_apply(SxW *w, int gi, const char *nm, SxArgs *A, int tok) {
    SxFn *F = &X->fn[gi]; SxVal r = {0}; const int line = t_ln(w, tok);
    const int off = F->np && F->pn[0] && sx_inl("self cls", F->pn[0]) ? 1 : 0;
    int map[SX_NP]; for (int k = 0; k < SX_NP; k++) map[k] = -1;
    for (int i = 0; i < A->n; i++) { int k = i + off; if (A->kw[i]) { k = -1; for (int j = 0; j < F->np && j < SX_NP; j++) if (F->pn[j] == A->kw[i]) k = j; } if (k >= 0 && k < SX_NP && k < F->np) map[k] = i; }
    if (X->report) { F->called++; int n = 0; const char *held[8]; int nh = 0; for (int i = 0; i < w->s.nlk; i++) held[nh++] = w->s.lk[i];
        if (F->called == 1) { F->nclk = nh < 6 ? nh : 6; memcpy(F->clk, held, sizeof(char *) * (size_t)F->nclk); } else { for (int i = 0; i < F->nclk; i++) for (int j = 0; j < nh; j++) if (F->clk[i] == held[j]) { F->clk[n++] = F->clk[i]; break; } F->nclk = n; } }
    for (int k = 0; k < SX_NP; k++) { const int i = map[k]; if (i < 0) continue; const SxVal v = A->v[i];
        for (int j = 0; j < F->nsink; j++) { SxSink s = F->sink[j]; if (s.k != k) continue;
            if (v.cls & s.bit) {
                int sev = g_sx_rule[s.rule].sev; if ((v.fl & VF_LOCAL) && sev > SV_MED && s.rule != SR_FMT && s.rule != SR_OVF) sev--;
                SxFind *q = sx_report(s.rule, s.file, s.line, sev, (v.fl | s.fl) & VF_WEAK ? 0 : 2, X->tr[s.ptr].note);
                if (q) { sx_steps(q, v.tr); sx_steps(q, sx_trace(0, w->fi, line, sx_note("passed to `%.80s`", nm))); sx_steps(q, s.ptr); }
            }
            for (int p = 0; p < SX_NP; p++) if ((v.pc[p] & s.bit) && w->fnx >= 0 && w->fnx != gi) {
                SxFn *G = w->fn; int has = 0; for (int z = 0; z < G->nsink; z++) if (G->sink[z].k == p && G->sink[z].rule == s.rule && G->sink[z].line == s.line && G->sink[z].file == s.file) has = 1;
                if (has || G->nsink >= 24) continue;
                int t = sx_trace(v.ptr, w->fi, line, sx_note("passed to `%.80s`", nm)); int st[16], ns = 0; for (int y = s.ptr; y && ns < 16; y = X->tr[y].prev) st[ns++] = y; while (ns--) t = sx_trace(t, X->tr[st[ns]].file, X->tr[st[ns]].line, X->tr[st[ns]].note);
                SxSink *q = SX_PUSH(G->sink, G->nsink, G->csink); *q = s; q->k = p; q->ptr = t; q->fl |= v.fl & VF_WEAK; X->changed = 1;
            } }
        SxVal t = v; int any = 0; const uint16_t m = F->ret.pc[k]; t.cls &= m; any |= t.cls; for (int p = 0; p < SX_NP; p++) any |= t.pc[p] &= m;
        if (any) { t.fl &= (uint8_t)~VF_CONST; t.fl |= F->ret.fl & (VF_SQL | VF_HTML); if (t.cls) t.tr = sx_trace(t.tr, w->fi, line, sx_note("through `%.80s`", nm)); r = v_dirty(&r, TC_ALL) ? v_union(r, t) : t; }
        if (A->ch[i]) { SxVar *x = s_find(&w->s, A->ch[i]);
            if (F->cleans[k] && x) { x->v = v_mask(x->v, (uint16_t)~F->cleans[k]); }
            if (F->outc[k]) { x = s_get(&w->s, A->ch[i]); SxVal o = {0}; o.cls = F->outc[k]; o.tr = sx_trace(F->outtr[k], w->fi, line, sx_note("filled by `%.80s`", nm)); o.fl = VF_STR; x->v = v_union(x->v, o); x->v.fl &= (uint8_t)~VF_CONST; x->ub = -1; } }
    }
    if (F->ret.cls) { SxVal t = {0}; t.cls = F->ret.cls; t.fl = F->ret.fl & (uint8_t)~VF_CONST; t.tr = sx_trace(F->ret.tr, w->fi, line, sx_note("returned by `%.80s`", nm)); r = v_dirty(&r, TC_ALL) ? v_union(r, t) : t; }
    return r;
}

/* ---- argumentos e chamadas ---- */
static int sx_prefix(const SxTok *t) {      /* o que um comeco constante de texto fixa: 1 = o host do endereco, 2 = caminho local */
    char s[120]; snprintf(s, sizeof s, "%.*s", (int)(t->n < 119 ? t->n : 119), t->s);
    const char *p = strstr(s, "://"); if (p && p[3] && !strchr("{%$", p[3])) { const char *e = p + 3 + strcspn(p + 3, "/?#"); if (*e && !memchr(p + 3, '{', (size_t)(e - p - 3)) && !memchr(p + 3, '%', (size_t)(e - p - 3))) return 1; }
    if (!strncasecmp(s, "location:", 9)) { const char *q = s + 9; while (*q == ' ') q++; if (*q == '/' && q[1] && q[1] != '/') return 2; }
    return (s[0] == '/' && s[1] != '/' && (s[1] || 0) && !strchr("%{\\", s[1])) || (isalnum((unsigned char)s[0]) && strchr(s, '?') && !p) ? 2 : 0;
}
static uint16_t sx_prefcls(const SxTok *t) { const int p = sx_prefix(t); return p ? TC_URL | TC_REDIR : 0; }
static void w_args(SxW *w, int a, int b, SxArgs *A) {
    memset(A, 0, sizeof *A);
    for (int i = a; i < b;) { int e = i; while (e < b && !t_op(w, e, O1(','))) e = t_skip(w, e, b);
        if (e > i) { if (A->n == 12) { A->more = 1; (void)w_expr(w, i, e); } else { const int n = A->n++; int s = i; if (e - i > 2 && TT(i)->t == T_ID && ((w->L == CL_PY && t_op(w, i + 1, O1('='))) || ((w->L == CL_KT) && t_op(w, i + 1, O1('='))) || ((w->L == CL_PHP || w->L == CL_CS) && t_op(w, i + 1, O1(':'))))) { A->kw[n] = sx_in(TT(i)->s, TT(i)->n); s = i + 2; }
            if (w->L == CL_PY) while (s < e && (t_op(w, s, O1('*')) || t_op(w, s, O2('*', '*')))) s++;
            if (w->L == CL_CS && t_in(w, s, "ref out in")) s++;
            A->a[n] = s; A->b[n] = e; } }
        i = e + 1; }
}
static const char *w_chainof(SxW *w, int a, int b) {      /* nome se [a, b) for so uma variavel (com & ou moldes na frente), sem avaliar */
    while (a < b && (t_op(w, a, O1('&')) || t_op(w, a, O1('*')))) a++;
    if (sx_c(w->L) && t_op(w, a, O1('(')) && t_close(w, a, b) < b - 1) a = t_close(w, a, b) + 1;
    if (a >= b || TT(a)->t != T_ID) return NULL;
    char t[240]; size_t n = 0; for (int i = a; i < b; i++) { const SxTok *k = TT(i); if (k->t == T_ID) { if (n + k->n + 2 > sizeof t) return NULL; memcpy(t + n, k->s, k->n); n += k->n; } else if (i > a && (k->op == O2('-', '>') || (k->op == O1('.') && w->L != CL_PHP) || k->op == O2(':', ':') || k->op == O2('?', '.'))) t[n++] = '.'; else return NULL; }
    return sx_in(t, n);
}
static int sx_isrecv(const SxW *w, const char *k) { const SxVar *v = k ? s_find((SxState *)&w->s, k) : NULL; return v != NULL; }
static SxVal w_call(SxW *w, const char *nm, const char *recv, SxVal rv, int o, int c, int tok) {
    const SxNm *N = sx_nm(nm, w->L); SxArgs A; const int line = t_ln(w, tok); w_args(w, o + 1, c, &A);
    const char *l = strrchr(nm, '.'); l = l ? l + 1 : nm;
    const SxVal cb = w->cbv; w->cbv = v_dirty(&rv, TC_ALL) && sx_inl("map forEach filter flatMap some every find reduce then each sort let apply also run", l) ? rv : v_none();
    for (int i = 0; i < A.n; i++) { A.ch[i] = w_chainof(w, A.a[i], A.b[i]); A.v[i] = w_expr(w, A.a[i], A.b[i]); }
    w->cbv = cb;
    if (sx_c(w->L) && !strcmp(nm, "assert") && A.n) { w_refine(w, A.a[0], A.b[0], 1); return v_none(); }
    sx_misuse_call(w, nm, &A, line);
    sx_conc_call(w, N, nm, recv, &A, line);
    w_sinks(w, N, nm, recv, rv, &A, tok);
    const int gi = recv && !sx_c(w->L) && N->nsnk ? -1 : w_resolve(w, nm, A.n);
    SxVal mv = v_none(); int done = 0;
    if (sx_c(w->L)) { done = sx_mem_call(w, nm, &A, line, &mv);
        for (size_t i = 0; i < sizeof g_sx_out / sizeof *g_sx_out; i++) if (sx_inl(g_sx_out[i].names, nm)) { const int a0 = g_sx_out[i].arg; if (gi >= 0) break;
            for (int k = a0 < 0 ? -a0 : a0; k < A.n && (a0 < 0 || k == a0); k++) { if (!A.ch[k]) { const char *bs = NULL; int j = A.a[k]; while (j < A.b[k] && !(TT(j)->t == T_ID)) j++; if (j < A.b[k]) bs = sx_in(TT(j)->s, TT(j)->n); A.ch[k] = bs; } if (!A.ch[k]) continue;
                SxVar *x = s_get(&w->s, A.ch[k]); SxVal s = {0}; s.cls = g_sx_out[i].cls; s.fl = g_sx_out[i].fl | VF_STR; s.tr = sx_trace(0, w->fi, line, sx_note("`%s` filled by %s: data from outside (%s)", A.ch[k], nm, g_sx_out[i].what)); x->v = s; if (k == a0) { x->fl |= 0; } x->ub = -1; } } }
    if (sx_inl("exit _exit abort sys.exit os._exit process.exit die os.Exit log.Fatal log.Fatalf log.Fatalln panic err errx quick_exit _Exit System.exit exitProcess notFound", nm) || (w->L == CL_PY && !strcmp(nm, "abort"))) { w->s.dead = 1; return v_none(); }
    if (N->unlock || N->lock) return v_none();
    if (gi >= 0) { const SxVal r = w_apply(w, gi, nm, &A, tok); if (X->fn[gi].noret && !w->incl) w->s.dead = 1; if (N->issan) return v_mask(r, 0); return done ? v_union(mv, r) : r; }
    if (done) return mv;
    if (N->src) return v_src(w, N->src, nm, line, 0);
    SxVal u = rv; int any = v_dirty(&rv, TC_ALL); u.fl &= (uint8_t)~(VF_CONST | VF_OBJ);
    if (recv && !any) u = v_none();
    SxVal au = v_none(); int cst = A.n > 0, d0 = 0; for (int i = 0; i < A.n; i++) { if (!(A.v[i].fl & VF_CONST)) cst = 0; if (v_dirty(&A.v[i], TC_ALL)) au = d0++ ? v_union(au, A.v[i]) : A.v[i]; }
    uint8_t txt = 0; for (int i = 0; i < A.n; i++) txt |= A.v[i].fl & (VF_SQL | VF_HTML);
    au.fl &= (uint8_t)~(VF_CONST | VF_OBJ); au.fl |= txt;
    if (N->san) { SxVal r = recv && !any && !d0 ? v_none() : v_union(u, au); return v_mask(r, (uint16_t)~N->san); }
    if (N->issan) return v_none();
    if (N->valid) { if (tok == w->stmt0 || (tok > w->stmt0 && t_op(w, c + 1, O1(';')) && t_op(w, w->stmt0 + 1, O1('.')))) for (int i = 0; i < A.n; i++) if (A.ch[i]) { SxVar *x = s_find(&w->s, A.ch[i]); if (x) x->v = v_mask(x->v, 0); } return v_none(); }
    if (N->store && recv && d0) { SxVar *x = s_find(&w->s, recv); if (x || !strchr(recv, '(')) { if (!x) x = s_get(&w->s, recv); if (!strcmp(l, "put") || !strcmp(l, "set") || !strcmp(l, "setdefault")) { x->v = v_union(x->v, A.n > 1 ? A.v[1] : au); } else x->v = v_union(x->v, au); x->v.fl &= (uint8_t)~VF_CONST; } return v_union(u, au); }
    if (N->scalar) return v_none();
    if (N->prop) {
        const int fmt = strstr(nm, "ormat") || strstr(nm, "rintf"); const SxTok *k = fmt && A.n && !(recv && !strcmp(l, "format") && w->L == CL_PY) && TT(A.a[0])->t == T_STR ? TT(A.a[0]) : NULL;
        SxVal r = any && d0 ? v_union(u, au) : any ? u : au; r.fl |= rv.fl & (VF_SQL | VF_HTML);
        if (cst && !any) r.fl |= VF_CONST;
        if (!strcmp(nm, "URL") && A.n > 1 && (A.v[1].fl & VF_CONST) && 0) r = v_mask(r, 0);
        if (k) { const uint8_t fl = r.fl; r = v_mask(r, (uint16_t)~sx_prefcls(k)); r.fl = fl; }
        else if (recv && !strcmp(l, "format") && (rv.fl & VF_CREDS)) { const uint8_t fl = r.fl; r = v_mask(r, (uint16_t)~(TC_URL | TC_REDIR)); r.fl = fl & (uint8_t)~VF_CREDS; }
        return r;
    }
    if (any) return d0 ? v_union(u, v_weak(au)) : u;      /* metodo do proprio valor: trim, replace, get, [..] */
    if (cst && !recv) return v_const();
    if (sx_c(w->L)) return v_none();
    return v_weak(au);
}

/* funcao anonima: percorre o corpo no estado de quem a cria */
static void w_params(SxW *w, int a, int b, const char **pn, int *pt, int *np, int bind);
static SxVal w_closure(SxW *w, int p0, int p1, int b0, int b1, int block) {
    if (w->incl > 6) return v_none();
    SxState s0 = s_copy(&w->s), *ob = w->brk, *oc = w->cont; const SxVal ocr = w->cret, cb = w->cbv; const int ol = w->loop, ost = w->stmt0; w->loop = 0; w->brk = w->cont = NULL; w->cret = v_none(); w->incl++; w->depth++;
    if (p1 > p0) w_params(w, p0, p1, NULL, NULL, NULL, 1);
    w->cbv = v_none();
    SxVal r; if (block) { w_block(w, b0, b1); r = w->cret; } else r = w_expr(w, b0, b1);
    w->depth--; w->incl--; w->loop = ol; w->brk = ob; w->cont = oc; w->cret = ocr; w->cbv = cb; w->stmt0 = ost;
    w->s.dead = 0; memcpy(w->s.lk, s0.lk, sizeof s0.lk); memcpy(w->s.lkl, s0.lkl, sizeof s0.lkl); w->s.nlk = s0.nlk; w->s.ndefer = s0.ndefer;
    /* variaveis do corpo somem; as de fora juntam os dois caminhos (rodou ou nao) */
    int n = 0; for (int i = 0; i < w->s.n; i++) if (w->s.v[i].depth <= w->depth) w->s.v[n++] = w->s.v[i];
    w->s.n = n; s_join(&w->s, &s0); s_free(&s0); return r;
}

/* ---- um operando: nome, chamadas, campos, indices ---- */
static SxPx w_one(SxW *w, int i, int b) {
    SxPx p = {0}; const int L = w->L; int unary = 0, addr = 0, newx = 0; p.v = v_none();
    while (i < b) { const SxTok *t = TT(i);
        if (t->t == T_P && (t->op == O1('*') || t->op == O2('*', '*')) && sx_c(L)) { unary++; i++; continue; }
        if (t->t == T_P && t->op == O1('&')) { addr = 1; i++; continue; }
        if (t->t == T_P && (t->op == O2('+', '+') || t->op == O2('-', '-'))) { const char *k = w_chainof(w, i + 1, i + 2); if (k) { sx_conc_access(w, k, 1, 1, t->line); SxVar *x = s_find(&w->s, k); if (x) x->ub = -1; } i++; continue; }
        if (t->t == T_P && (strchr("-+~!@", t->s[0]) && t->n == 1)) { i++; continue; }
        if (t->t == T_P && t->op == O3('.', '.', '.')) { i++; continue; }
        if (t->t == T_P && t->op == O2('<', '-')) { i++; continue; }
        if (t->t == T_ID && sx_word("new await yield typeof delete void not async co_await throw clone go defer print_ return", t->s, t->n) && i + 1 < b && !t_op(w, i + 1, O1('.')) && !(t_op(w, i + 1, O1('(')) && sx_c(L))) { if (t->s[0] == 'n' && t->s[1] == 'e') newx = 1; if (t_is(w, i, "delete") && L == CL_CPP) { int k = i + 1, ar = 0; if (t_op(w, k, O1('['))) { ar = 1; k += 2; } SxArgs A = {0}; A.n = 1; A.a[0] = k; A.b[0] = b; A.ch[0] = w_chainof(w, k, b); SxVal rv; sx_mem_call(w, ar ? "delete[]" : "delete", &A, t->line, &rv); p.nx = b; return p; } i++; continue; }
        break; }
    if (i >= b) { p.nx = b; return p; }
    const SxTok *t = TT(i); const int i0 = i;
    if (t->t == T_NUM) { p.v = v_const(); p.nx = i + 1; return p; }
    if (t->t == T_STR) {
        p.v = v_const(); p.v.fl |= VF_STR;
        for (int j = i; j < b && TT(j)->t == T_STR; j++, i = j) { const SxTok *k = TT(j); if (k->q == '/') continue; const size_t n = k->n < 4000 ? k->n : 4000;
            if (sx_cistr(k->s, n, "select ") || sx_cistr(k->s, n, "insert into") || sx_cistr(k->s, n, "delete from") || sx_cistr(k->s, n, " where ") || (sx_cistr(k->s, n, "update ") && sx_cistr(k->s, n, " set ")) || sx_cistr(k->s, n, "order by")) p.v.fl |= VF_SQL;
            for (size_t z = 0; z + 1 < n; z++) if (k->s[z] == '<' && (isalpha((unsigned char)k->s[z + 1]) || k->s[z + 1] == '/' || k->s[z + 1] == '!')) { p.v.fl |= VF_HTML; break; }
            if (j == i0 && sx_prefcls(k)) p.v.fl |= VF_CREDS; }      /* VF_CREDS num texto constante: ja fixa o host ou o caminho */
        p.nx = i; if (t_op(w, i, O1('.')) && i + 2 < b && TT(i + 1)->t == T_ID && L != CL_PHP && t_op(w, i + 2, O1('('))) { const int c = t_close(w, i + 2, b); const char *nm = sx_note("str.%.*s", (int)TT(i + 1)->n, TT(i + 1)->s); p.v = w_call(w, nm, "str", p.v, i + 2, c, i + 1); p.nx = c + 1; i = c + 1; goto post; }
        return p;
    }
    if (t->t == T_P) {
        if (t->op == O1('(')) {
            const int c = t_close(w, i, b);
            if (c + 1 < b && (t_op(w, c + 1, O2('=', '>')) || ((L == CL_JAVA) && t_op(w, c + 1, O2('-', '>'))))) { const int bl = t_op(w, c + 2, O1('{')); const int e = bl ? t_close(w, c + 2, b) : b; p.v = w_closure(w, i + 1, c, bl ? c + 3 : c + 2, e, bl); p.nx = bl ? e + 1 : b; return p; }
            if (sx_js(L) && t_op(w, c + 1, O1(':'))) { const int ar = t_find(w, c + 1, b, O2('=', '>')); if (ar > 0) { const int bl = t_op(w, ar + 1, O1('{')); const int e = bl ? t_close(w, ar + 1, b) : b; p.v = w_closure(w, i + 1, c, bl ? ar + 2 : ar + 1, e, bl); p.nx = bl ? e + 1 : b; return p; } }
            if ((sx_c(L) || L == CL_JAVA || L == CL_CS || L == CL_PHP) && c + 1 < b && c > i + 1 && TT(i + 1)->t == T_ID && (TT(c + 1)->t == T_ID || TT(c + 1)->t == T_NUM || TT(c + 1)->t == T_STR || t_op(w, c + 1, O1('(')) || (sx_c(L) && (t_op(w, c - 1, O1('*')) || c == i + 2) && (t_op(w, c + 1, O1('*')) || t_op(w, c + 1, O1('&')))))) {      /* molde (tipo)x */
                int ty = 1; for (int k = i + 1; k < c; k++) if (TT(k)->t != T_ID && !t_op(w, k, O1('*')) && !t_op(w, k, O2(':', ':')) && !t_op(w, k, O1('<')) && !t_op(w, k, O1('>')) && !t_op(w, k, O1('.')) && !t_op(w, k, O1('[')) && !t_op(w, k, O1(']'))) ty = 0;
                if (ty) { const int num = c == i + 2 && t_in(w, i + 1, "int float double long bool boolean Integer Long short byte"); p = w_one(w, c + 1, b); if (num && !sx_c(L)) p.v = v_num(p.v); return p; } }
            p.v = w_expr(w, i + 1, c); if (c == i + 2 || TT(i + 1)->op == O1('*') || TT(i + 1)->op == O1('&')) p.chain = w_chainof(w, i + 1, c); p.nx = i = c + 1; if (unary && p.chain) sx_mem_touch(w, p.chain, t->line, "read"); goto post;
        }
        if (t->op == O1('[')) {
            const int c = t_close(w, i, b);
            if (L == CL_CPP && c + 1 < b && (t_op(w, c + 1, O1('(')) || t_op(w, c + 1, O1('{')))) { int pc = c + 1, p0 = c + 1, p1 = c + 1; if (t_op(w, c + 1, O1('('))) { p0 = c + 2; p1 = t_close(w, c + 1, b); pc = p1 + 1; } while (pc < b && !t_op(w, pc, O1('{'))) pc++; if (pc < b) { const int e = t_close(w, pc, b); p.v = w_closure(w, p0, p1, pc + 1, e, 1); p.nx = e + 1; return p; } }
            p.v = w_expr(w, i + 1, c); p.v.fl &= (uint8_t)~VF_OBJ; p.nx = i = c + 1; goto post;
        }
        if (t->op == O1('{')) {      /* objeto, dicionario, inicializador */
            const int c = t_close(w, i, b); SxVal u = v_const(); int n = 0;
            for (int k = i + 1; k < c;) { int e = k; while (e < c && !t_op(w, e, O1(',')) && !t_op(w, e, O1(';'))) e = t_skip(w, e, c);
                int s = k; const int col = t_find(w, k, e, O1(':')); const SxTok *key = col > 0 ? TT(col - 1) : NULL;
                if (col > 0) s = col + 1;
                SxVal v; if (col < 0 && e - k > 3 && TT(k)->t == T_ID) { int q = k; while (q < e && !t_op(w, q, O1('('))) q++; const int qc = q < e ? t_close(w, q, e) : e; if (qc + 1 < e && t_op(w, qc + 1, O1('{'))) v = w_closure(w, q + 1, qc, qc + 2, t_close(w, qc + 1, c), 1); else v = w_expr(w, s, e); } else v = w_expr(w, s, e);
                if (key && key->n == 6 && !memcmp(key->s, "__html", 6)) w_hit(w, SR_XSS, TC_XSS, v, s, "it reaches `dangerouslySetInnerHTML`", -1, 2);
                u = n++ ? v_union(u, v) : v; k = e + 1; }
            u.fl &= (uint8_t)~VF_OBJ; p.v = u; p.nx = i = c + 1; goto post;
        }
        p.nx = i + 1; return p;
    }
    /* nome */
    if (t_in(w, i, "function func") || (L == CL_PHP && t_is(w, i, "fn"))) { int o = i; while (o < b && !t_op(w, o, O1('('))) o++; if (o < b) { const int c = t_close(w, o, b); int k = c + 1; while (k < b && !t_op(w, k, O1('{')) && !t_op(w, k, O2('=', '>'))) k = t_op(w, k, O1('(')) ? t_skip(w, k, b) : k + 1; if (k < b) { const int bl = t_op(w, k, O1('{')); const int e = bl ? t_close(w, k, b) : b; p.v = w_closure(w, o + 1, c, k + 1, e, bl); p.nx = i = bl ? e + 1 : b; if (t_op(w, i, O1('(')) && i < b) { const int cc = t_close(w, i, b); (void)w_expr(w, i + 1, cc); p.nx = cc + 1; } return p; } } }
    if (L == CL_PY && t_is(w, i, "lambda")) { const int c = t_find(w, i, b, O1(':')); if (c > 0) { p.v = w_closure(w, i + 1, c, c + 1, b, 0); p.nx = b; return p; } }
    if (i + 1 < b && (t_op(w, i + 1, O2('=', '>')) || ((L == CL_JAVA) && t_op(w, i + 1, O2('-', '>')))) && L != CL_PHP) { const int bl = t_op(w, i + 2, O1('{')); const int e = bl ? t_close(w, i + 2, b) : b; p.v = w_closure(w, i, i + 1, bl ? i + 3 : i + 2, e, bl); p.nx = bl ? e + 1 : b; return p; }
    if (t_in(w, i, "true false null None True False nullptr NULL undefined nil")) { p.v = v_const(); p.nx = i + 1; return p; }
    char nm[240]; size_t n = t->n < 200 ? t->n : 200; memcpy(nm, t->s, n); nm[n] = 0;
    if (L == CL_CS && nm[0] == '@') { memmove(nm, nm + 1, n); n--; }
    const char *k = sx_in(nm, n); p.chain = p.base = k; i++;
    if (sx_c(L) && !strcmp(k, "sizeof")) { p.v = v_const(); p.nx = t_op(w, i, O1('(')) ? t_close(w, i, b) + 1 : i + 1; p.chain = NULL; return p; }
    int have = 0;      /* 1: p.v ja vale (depois de chamada ou indice); senao o valor e o da cadeia */
    if (0) { post: have = 1; nm[0] = 0; n = 0; k = p.chain; if (k) { snprintf(nm, sizeof nm, "%s", k); n = strlen(nm); p.base = k; have = 0; } }
    for (;;) {
        if (i >= b) break;
        const SxTok *q = TT(i);
        if (q->t == T_P && (q->op == O1('.') || q->op == O2('?', '.')) && L == CL_PHP) break;
        if ((L == CL_CPP || L == CL_JAVA || L == CL_CS || L == CL_KT || L == CL_TS || L == CL_GO) && q->op == O1('<') && !have) {      /* Tipo<...>( */
            int d = 0, e = i; for (; e < b && e < i + 24; e++) { const SxTok *z = TT(e); if (z->op == O1('<')) d++; else if (z->op == O1('>')) { if (!--d) break; } else if (z->t != T_ID && z->op != O1(',') && z->op != O1('.') && z->op != O2(':', ':') && z->op != O1('*') && z->op != O1('?') && z->op != O1('[') && z->op != O1(']') && z->op != O1('&')) { e = b; break; } }
            if (e < b && TT(e)->op == O1('>') && !d && (t_op(w, e + 1, O1('(')) || t_op(w, e + 1, O2(':', ':')) || t_op(w, e + 1, O1('{')))) { i = e + 1; continue; } break; }
        if (q->t == T_P && (q->op == O1('.') || q->op == O2('-', '>') || q->op == O2(':', ':') || q->op == O2('?', '.')) && i + 1 < b) {
            if (L == CL_KT && q->op == O2('-', '>')) break;
            if (q->op == O2('?', '.') && (t_op(w, i + 1, O1('(')) || t_op(w, i + 1, O1('[')))) { i++; continue; }
            if (TT(i + 1)->t != T_ID) { i += 1; if (t_op(w, i, O1('('))) { i = t_close(w, i, b) + 1; } continue; }      /* tipo.(T) do Go */
            if (sx_c(L) && q->op == O2('-', '>') && k) sx_mem_touch(w, k, q->line, "read");
            if (have && !k) { snprintf(nm, sizeof nm, "()"); n = 2; }
            const SxTok *m = TT(i + 1); if (n + m->n + 2 >= sizeof nm) { i += 2; continue; }
            nm[n++] = '.'; memcpy(nm + n, m->s, m->n); n += m->n; nm[n] = 0; i += 2;
            const char *pk = k; k = sx_in(nm, n);
            if (t_op(w, i, O1('(')) && i < b) {
                const int c = t_close(w, i, b); const SxVal rv = have ? p.v : pk ? v_var(w, pk, m->line) : v_none();
                if (pk && !have) sx_conc_access(w, pk, 0, 0, m->line);
                p.v = w_call(w, k, pk ? pk : "()", rv, i, c, i - 1); p.call = 1; have = 1; if (n + 3 < sizeof nm) { nm[n++] = '('; nm[n++] = ')'; nm[n] = 0; } k = sx_in(nm, n); p.chain = NULL; i = c + 1; if (L == CL_KT && t_op(w, i, O1('{')) && i < b) { const int e = t_close(w, i, b); SxVal cv = w->cbv; w->cbv = rv; w_closure(w, i, i, i + 1, e, 1); w->cbv = cv; i = e + 1; } if (w->s.dead) break;
                continue;
            }
            if (have) { p.v.fl &= (uint8_t)~VF_OBJ; const SxNm *N = sx_nm(k, L); if (N->src && !v_dirty(&p.v, TC_ALL)) p.v = v_src(w, N->src, k, m->line, 1); else if (N->scalar && !N->src) p.v = v_none(); p.chain = NULL; }
            else { p.chain = k; const SxNm *N = sx_nm(k, L); if (N->scalar && !N->src && !s_find(&w->s, k)) { p.v = v_none(); have = 1; p.chain = NULL; } }
            continue;
        }
        if (q->op == O1('[') && !(q->nl && L == CL_KT)) {
            const int c = t_close(w, i, b); if (sx_c(L) && k && !have) { sx_mem_touch(w, k, q->line, "read"); sx_mem_index(w, k, i + 1, c, q->line); } else if (sx_c(L)) (void)w_expr(w, i + 1, c); else (void)w_expr(w, i + 1, c);
            if (!have) { if (k) sx_conc_access(w, k, 0, 0, q->line);
                if (c == i + 2 && TT(i + 1)->t == T_STR && k && n + TT(i + 1)->n + 2 < sizeof nm && !sx_c(L)) { nm[n++] = '.'; memcpy(nm + n, TT(i + 1)->s, TT(i + 1)->n); n += TT(i + 1)->n; nm[n] = 0; k = sx_in(nm, n); p.chain = k; i = c + 1; continue; }
                p.v = k ? v_var(w, k, q->line) : v_none(); have = 1; }
            p.v.fl &= (uint8_t)~(VF_OBJ | VF_CONST); p.chain = NULL; k = NULL; i = c + 1; continue;
        }
        if (q->op == O1('(') && !(q->nl && (L == CL_GO || L == CL_PY))) {
            const int c = t_close(w, i, b); if (k && !have) {
                char nn[260]; const char *kk = k; if (newx) { snprintf(nn, sizeof nn, "%s", k); kk = sx_ins(nn); }
                p.v = w_call(w, kk, NULL, v_none(), i, c, i - 1); }
            else (void)w_expr(w, i + 1, c);
            p.call = 1; p.chain = NULL; have = 1; if (n + 3 < sizeof nm && k) { nm[n++] = '('; nm[n++] = ')'; nm[n] = 0; k = sx_in(nm, n); }
            i = c + 1; if (L == CL_JAVA && newx && t_op(w, i, O1('{')) && i < b) { const int e = t_close(w, i, b); w_closure(w, i, i, i + 1, e, 1); i = e + 1; }
            if (L == CL_KT && t_op(w, i, O1('{')) && i < b) { const int e = t_close(w, i, b); w_closure(w, i, i, i + 1, e, 1); i = e + 1; }
            if (w->s.dead) break;
            continue;
        }
        if (L == CL_KT && q->op == O1('{') && !q->nl && !have) { const int e = t_close(w, i, b); p.v = w_closure(w, i, i, i + 1, e, 1); have = 1; p.chain = NULL; i = e + 1; continue; }
        if ((L == CL_GO || newx) && q->op == O1('{') && !q->nl && k && isupper((unsigned char)(strrchr(k, '.') ? strrchr(k, '.')[1] : k[0]))) { const SxPx z = w_one(w, i, b); p.v = z.v; have = 1; p.chain = NULL; i = z.nx; continue; }
        if (q->op == O2('+', '+') || q->op == O2('-', '-')) { if (p.chain) { sx_conc_access(w, p.chain, 1, 1, q->line); SxVar *x = s_find(&w->s, p.chain); if (x) x->ub = -1; if (unary) sx_mem_touch(w, p.chain, q->line, "read"); } i++; continue; }
        if (q->op == O1('!') && (L == CL_TS || L == CL_KT || L == CL_CS) && !(i + 1 < b && t_op(w, i + 1, O1('=')))) { i++; continue; }
        break;
    }
    if (!have && p.chain) { p.v = v_var(w, p.chain, t->line); if (!addr) sx_conc_access(w, p.chain, 0, 0, t->line); if (unary) { sx_mem_touch(w, p.chain, t->line, "read"); p.chain = NULL; } }
    if (addr) { if (p.chain && sx_c(L)) { SxVar *x = s_find(&w->s, p.chain); if (x) { x->fl |= XF_ESC; x->ub = -1; if (!(x->fl & XF_ARR)) x->ps = PS_OTHER; } } p.chain = NULL; }
    p.nx = i > i0 ? i : i0 + 1; return p;
}

/* ---- expressao ---- */
static void w_assign(SxW *w, int a, int b, SxVal v, int ra, int rb, uint32_t op);
static uint32_t t_asg(const SxW *w, int i) {      /* operador de atribuicao em i? */
    const SxTok *t = TT(i); if (t->t != T_P) return 0;
    if (t->op == O1('=') || t->op == O2(':', '=')) return t->op;
    if (t->n == 2 && t->s[1] == '=' && strchr("+-*/%.|&^", t->s[0])) return t->op;
    if (t->n == 3 && t->s[2] == '=' && t->op != O3('=', '=', '=') && t->op != O3('!', '=', '=')) return t->op;
    return 0;
}
static int t_rel(const SxTok *t) { return t->t == T_P && (t->op == O2('=', '=') || t->op == O2('!', '=') || t->op == O2('<', '=') || t->op == O2('>', '=') || t->op == O1('<') || t->op == O1('>') || t->op == O3('=', '=', '=') || t->op == O3('!', '=', '=')); }
static SxVal w_expr(SxW *w, int a, int b) {
    while (a < b && t_op(w, a, O1(';'))) a++;
    if (a >= b || w->s.dead) return v_none();
    const int L = w->L; int i;
    if (L == CL_PY && t_is(w, a, "lambda")) return w_one(w, a, b).v;
    for (i = a; i < b; i = t_skip(w, i, b)) if (t_op(w, i, O1(','))) {      /* lista */
        SxVal u = v_none(); int n = 0; for (int s = a; s < b;) { int e = s; while (e < b && !t_op(w, e, O1(','))) e = t_skip(w, e, b); if (e > s) { const SxVal v = w_expr(w, s, e); u = n++ ? v_union(u, v) : v; } s = e + 1; } return u; }
    int arrow = 0; for (i = a; i < b; i = t_skip(w, i, b)) { if (t_op(w, i, O2('=', '>')) || t_is(w, i, "function") || (t_op(w, i, O2('-', '>')) && L == CL_JAVA)) { arrow = i; break; } if (TT(i)->t == T_P && (t_asg(w, i) || TT(i)->op == O1('?') || TT(i)->op == O2('&', '&') || TT(i)->op == O2('|', '|'))) break; }
    if (L == CL_PHP && arrow && t_op(w, arrow, O2('=', '>'))) { (void)w_expr(w, a, arrow); return w_expr(w, arrow + 1, b); }      /* chave => valor */
    if (!arrow) {
        for (i = a; i < b; i = t_skip(w, i, b)) { const uint32_t op = t_asg(w, i); if (op && i > a) { const SxVal v = w_expr(w, i + 1, b); w_assign(w, a, i, v, i + 1, b, op); return v; } }
        if (L == CL_PY) {
            for (i = a; i < b; i = t_skip(w, i, b)) if (t_is(w, i, "for") && i > a) {      /* f(x) for x in xs if cond */
                int j = i; const SxState s0 = s_copy(&w->s);
                while (j < b && t_is(w, j, "for")) { int in = j; while (in < b && !t_is(w, in, "in")) in = t_skip(w, in, b); int e = in + 1; while (e < b && !t_is(w, e, "for") && !t_is(w, e, "if")) e = t_skip(w, e, b); SxVal v = w_expr(w, in + 1, e); v.fl &= (uint8_t)~(VF_CONST | VF_OBJ); w_assign(w, j + 1, in, v, in + 1, in + 1, O1('=')); while (e < b && t_is(w, e, "if")) { int z = e + 1; while (z < b && !t_is(w, z, "for") && !t_is(w, z, "if")) z = t_skip(w, z, b); w_refine(w, e + 1, z, 1); e = z; } if (e <= j) break; j = e; }
                const int col = t_find(w, a, i, O1(':')); const SxVal v = w_expr(w, col > 0 ? col + 1 : a, i); SxState t = s0; s_move(&w->s, &t); return v; }
            for (i = a; i < b; i = t_skip(w, i, b)) if (t_is(w, i, "if") && i > a) { int e = i; while (e < b && !t_is(w, e, "else")) e = t_skip(w, e, b); (void)w_expr(w, i + 1, e); SxState s0 = s_copy(&w->s); w_refine(w, i + 1, e, 1); const SxVal x = w_expr(w, a, i); SxState s1 = s_copy(&s0); s_move(&w->s, &s1); w_refine(w, i + 1, e, 0); const SxVal y = w_expr(w, e + 1, b); s_move(&w->s, &s0); return v_union(x, y); }
        }
        for (i = a; i < b; i = t_skip(w, i, b)) if (t_op(w, i, O1('?')) && i > a) {
            int d = 0, e = i + 1; for (; e < b; e = t_skip(w, e, b)) { if (t_op(w, e, O1('?'))) d++; else if (t_op(w, e, O1(':')) && !d--) break; }
            if (e < b) { (void)w_expr(w, a, i); SxState s0 = s_copy(&w->s); w_refine(w, a, i, 1); SxVal x = e > i + 1 ? w_expr(w, i + 1, e) : w_expr(w, a, i); SxState s1 = s_copy(&s0); s_move(&w->s, &s1); w_refine(w, a, i, 0); const SxVal y = w_expr(w, e + 1, b); s_move(&w->s, &s0); return v_union(x, y); } }
        for (int pass = 0; pass < 2; pass++) for (i = a; i < b; i = t_skip(w, i, b)) {
            const int isor = t_op(w, i, O2('|', '|')) || t_op(w, i, O2('?', '?')) || (L == CL_PY && t_is(w, i, "or")), isand = t_op(w, i, O2('&', '&')) || (L == CL_PY && t_is(w, i, "and"));
            if (i > a && (pass ? isand : isor)) { const SxVal x = w_expr(w, a, i); SxState s0 = s_copy(&w->s); if (!t_op(w, i, O2('?', '?'))) w_refine(w, a, i, isand); const SxVal y = w_expr(w, i + 1, b); for (int z = 0; z < s0.n; z++) { const SxVar *q = s_find(&w->s, s0.v[z].k); if (q && q->fline != s0.v[z].fline) { s0.v[z].ps |= q->ps; s0.v[z].fline = q->fline; } else if (q && s0.v[z].v.fl != q->v.fl && q->v.cls && !s0.v[z].v.cls) s0.v[z].v = q->v; } s_move(&w->s, &s0);
                return sx_c(L) ? v_none() : isand ? y : v_union(x, y); } }
        for (i = a; i < b; i = t_skip(w, i, b)) { if ((t_rel(TT(i)) && i > a) || ((L == CL_PY || sx_js(L) || L == CL_KT) && i > a && t_in(w, i, L == CL_PY ? "in is not" : "in instanceof is"))) {
            if (TT(i)->op == O1('<') && L != CL_PY && !sx_js(L) && L != CL_PHP && L != CL_C) { int d = 0, e = i; for (; e < b && e < i + 24; e++) { if (t_op(w, e, O1('<'))) d++; else if (t_op(w, e, O1('>'))) { if (!--d) break; } else if (TT(e)->t != T_ID && TT(e)->op != O1(',') && TT(e)->op != O1('*') && TT(e)->op != O1('.') && TT(e)->op != O2(':', ':') && TT(e)->op != O1('?')) { d = 99; break; } } if (!d && e < b && (t_op(w, e + 1, O1('(')) || t_op(w, e + 1, O1('{')) || t_op(w, e + 1, O2(':', ':')))) { i = e; continue; } }
            (void)w_expr(w, a, i); (void)w_expr(w, i + 1, b); return v_none(); } }
        if (t_op(w, a, O1('!')) || (L == CL_PY && t_is(w, a, "not"))) { (void)w_expr(w, a + 1, b); return v_none(); }
    }
    /* soma, concatenacao e o resto */
    SxVal u = v_none(); int n = 0, num = 0, first = 1, pref = 0;
    for (i = a; i < b;) {
        if (w->s.dead) break;
        const SxTok *t = TT(i);
        if (t->t == T_P && n && i > a) { const uint32_t op = t->op;
            if (op == O1('-') || op == O1('*') || op == O2('<', '<') || op == O2('>', '>') || op == O1('&') || op == O1('|') || op == O1('^') || (op == O1('/') && L != CL_PY) || (op == O1('%') && !(u.fl & VF_STR)) || (op == O2('*', '*') && L == CL_PY)) { if (!(op == O2('<', '<') && L == CL_CPP)) num = 1; i++; continue; }
            if (op == O1('+') || op == O1('.') || op == O1('%') || op == O1('/')) { i++; continue; }
            if (op == O1(':') || op == O1('?') || op == O2('-', '>') || op == O2('=', '>') || op == O1(')') || op == O1(']') || op == O1('}')) { i++; continue; } }
        const SxPx p = w_one(w, i, b); SxVal v = p.v;
        if (first && (v.fl & VF_CONST) && (v.fl & VF_CREDS)) pref = 1;      /* comeco constante que fixa host ou caminho */
        first = 0;
        if (n) { v.fl &= (uint8_t)~VF_OBJ; u.fl &= (uint8_t)~VF_OBJ; }
        u = n++ ? v_union(u, v) : v; i = p.nx > i ? p.nx : i + 1;
    }
    if (num) return v_num(u);
    if (pref && n > 1) { const uint8_t fl = u.fl; u = v_mask(u, (uint16_t)~(TC_URL | TC_REDIR)); u.fl = fl; }
    if (n > 1 && !(u.fl & VF_CONST)) u.fl &= (uint8_t)~VF_CREDS;
    return u;
}

/* ---- atribuicao ---- */
static void w_setfield(SxW *w, const char *k, SxVal v) {
    if (!v.cls || !w->fn || !w->fn->cls || (strncmp(k, "self.", 5) && strncmp(k, "this.", 5) && strncmp(k, "$this.", 6))) return;
    const char *q = sx_note("%s|%s", w->fn->cls, strchr(k, '.') + 1); memset(v.pc, 0, sizeof v.pc); v.ptr = 0;
    for (int i = 0; i < X->ncl; i++) if (X->cl[i].k == q) { const uint16_t o = X->cl[i].v.cls; X->cl[i].v = o ? v_union(X->cl[i].v, v) : v; if (X->cl[i].v.cls != o) X->changed = 1; return; }
    SxFld *f = SX_PUSH(X->cl, X->ncl, X->ccl); f->k = q; f->v = v; X->changed = 1;
}
static void sx_mem_set(SxW *w, SxVar *x, SxVal v, int ra, int rb, int line);
static void w_setvar(SxW *w, const char *k, SxVal v, int ra, int rb, uint32_t op, int line, int weak, int decl) {
    if (op != O1('=') && op != O2(':', '=')) weak = 1;
    const int isnew = !s_find(&w->s, k);
    if (!decl && op != O2(':', '=')) sx_conc_access(w, k, 1, op != O1('=') || (ra < rb && w_chainof(w, ra, ra + 1) == k) || (ra + 1 < rb && t_is(w, ra, "append") && w_chainof(w, ra + 2, ra + 3) == k), line);
    SxVar *x = s_get(&w->s, k);
    if (isnew || decl || op == O2(':', '=')) { x->depth = w->depth; if (decl) x->fl |= XF_DECL; }
    if (!weak) { s_dropsub(&w->s, k); x = s_find(&w->s, k); }
    if (v.cls) v.tr = sx_trace(v.tr, w->fi, line, sx_note("stored in `%.80s`", k));
    const int num = op == O2('-', '=') || op == O2('*', '=') || op == O2('/', '=');
    if (weak) { const SxVal o = x->v; x->v = isnew ? v : v_union(o, v); if (isnew) x->v.fl &= (uint8_t)~VF_CONST; else if (!(o.fl & v.fl & VF_CONST)) x->v.fl &= (uint8_t)~VF_CONST; x->ub = -1; if (num) x->v = v_num(x->v); if (!v_dirty(&v, TC_ALL) && !isnew) { x->v.tr = o.tr; } }
    else { x->v = v; x->fl |= XF_REASSIGNED; if (sx_c(w->L)) sx_mem_set(w, x, v, ra, rb, line); }
    if (ra < rb && (t_is(w, ra, "map") || (t_is(w, ra, "make") && t_is(w, ra + 2, "map")))) x->fl |= XF_MAP;
    w_setfield(w, k, v);
}
static void w_assign(SxW *w, int a, int b, SxVal v, int ra, int rb, uint32_t op) {
    const int L = w->L; int decl = 0; const int line = t_ln(w, a);
    while (a < b && t_in(w, a, "const let var val final auto my private public protected static readonly mutable global export declare local lateinit")) { decl = 1; a++; }
    if (a >= b) return;
    if (L != CL_PHP || t_is(w, a, "list")) if (t_op(w, a, O1('{')) || t_op(w, a, O1('[')) || (t_op(w, a, O1('(')) && L != CL_PY && !sx_c(L))) {      /* desestruturacao */
        const int c = t_close(w, a, b); const char *rk = w_chainof(w, ra, rb);
        for (int i = a + 1; i < c; i++) if (TT(i)->t == T_ID && (t_op(w, i - 1, O1('{')) || t_op(w, i - 1, O1('[')) || t_op(w, i - 1, O1(',')) || t_op(w, i - 1, O1('(')) || t_op(w, i - 1, O3('.', '.', '.')))) {
            int nmt = i; if (t_op(w, i + 1, O1(':')) && TT(i + 2)->t == T_ID) nmt = i + 2;
            SxVal u = v; u.fl &= (uint8_t)~VF_OBJ; if (rk) { const char *fk = sx_note("%s.%.*s", rk, (int)TT(i)->n, TT(i)->s); u = v_var(w, fk, line); }
            w_setvar(w, sx_in(TT(nmt)->s, TT(nmt)->n), u, ra, rb, O1('='), line, 0, 1); }
        return; }
    int comma = 0; for (int i = a; i < b; i = t_skip(w, i, b)) if (t_op(w, i, O1(','))) comma = 1;
    if (comma || (L == CL_PY && t_op(w, a, O1('(')))) {
        if (t_op(w, a, O1('('))) { b = t_close(w, a, b); a++; }
        /* a, b = x, y: um a um quando os dois lados tem o mesmo tamanho */
        int na = 1, nr = 1; for (int i = a; i < b; i = t_skip(w, i, b)) na += t_op(w, i, O1(',')); for (int i = ra; i < rb; i = t_skip(w, i, rb)) nr += t_op(w, i, O1(','));
        SxVal rv[8]; int rs = ra, k = 0; if (na == nr && na <= 8) for (int z = 0; z < na; z++) { int e = rs; while (e < rb && !t_op(w, e, O1(','))) e = t_skip(w, e, rb); rv[z] = w_expr(w, rs, e); rs = e + 1; }
        for (int s = a; s < b; k++) { int e = s; while (e < b && !t_op(w, e, O1(','))) e = t_skip(w, e, b); SxVal u = na == nr && na <= 8 ? rv[k] : v; u.fl &= (uint8_t)~VF_OBJ; if (L == CL_GO && k > 0 && na != nr && t_is(w, e - 1, "err")) u = v_none(); if (e > s) w_assign(w, s, e, u, rb, rb, op); s = e + 1; }
        return; }
    if (L == CL_PY || L == CL_TS || L == CL_KT) { const int c = t_find(w, a, b, O1(':')); if (c > a) b = c; }
    if (sx_c(L) && t_op(w, a, O1('*'))) { (void)w_one(w, a, b); return; }
    /* ultimo operando do lado esquerdo (antes dele, o tipo) */
    int s = a; if (L == CL_JAVA || L == CL_CS || L == CL_GO || L == CL_PHP) { for (int i = a; i + 1 < b; i = t_skip(w, i, b)) if ((TT(i)->t == T_ID || TT(i)->op == O1('>') || TT(i)->op == O1(']')) && TT(i + 1)->t == T_ID) { s = i + 1; decl = 1; } }
    const int num = decl && s > a && t_in(w, s - 1, "int long double float boolean bool Integer Long Double Boolean UUID short byte Guid");
    if (TT(s)->t != T_ID) { (void)w_one(w, s, b); return; }
    /* x[i] = v e a.b[i].c = v: escrita parcial no objeto */
    int idx = 0; for (int i = s; i < b; i++) if (t_op(w, i, O1('[')) && !(L == CL_PY && 0)) { idx = i; break; }
    int call = 0; for (int i = s; i < (idx ? idx : b); i++) if (t_op(w, i, O1('('))) call = 1;
    if (call) {      /* document.getElementById('x').innerHTML = v: o destino e o nome no fim, depois de uma chamada */
        if (sx_js(L) && b - s >= 3 && t_op(w, b - 2, O1('.')) && t_in(w, b - 1, "innerHTML outerHTML srcdoc")) w_hit(w, SR_XSS, TC_XSS, v, b - 1, sx_note("it is written to `%.*s`", (int)TT(b - 1)->n, TT(b - 1)->s), -1, 2);
        (void)w_one(w, s, b); return; }
    const char *k = w_chainof(w, s, idx ? idx : b); if (!k) { (void)w_one(w, s, b); return; }
    if (idx) { const int c = t_close(w, idx, b); if (sx_c(L)) { sx_mem_touch(w, k, line, "written"); sx_mem_index(w, k, idx + 1, c, line); } else (void)w_expr(w, idx + 1, c); if (c == idx + 2 && TT(idx + 1)->t == T_STR && !sx_c(L) && c + 1 == b) { k = sx_note("%s.%.*s", k, (int)TT(idx + 1)->n, TT(idx + 1)->s); idx = 0; } }
    else if (sx_c(L)) for (int i = s; i < b; i++) if (t_op(w, i, O2('-', '>'))) { const char *bk = w_chainof(w, s, i); if (bk) sx_mem_touch(w, bk, line, "written"); }
    if (sx_js(L)) { const char *p = strrchr(k, '.'); p = p ? p + 1 : "";
        if (!strcmp(p, "innerHTML") || !strcmp(p, "outerHTML") || !strcmp(p, "srcdoc")) w_hit(w, SR_XSS, TC_XSS, v, s, sx_note("it is written to `%.80s`", k), -1, 2);
        if (!strcmp(k, "location") || sx_ends(k, "location.href") || !strcmp(k, "window.location")) w_hit(w, SR_REDIR, TC_REDIR, v, s, sx_note("it is written to `%.80s`", k), -1, 2); }
    if (num) v = v_num(v);
    if (idx) { SxVar *g = s_find(&w->s, k); if (sx_c(L) || (g && !(g->fl & XF_MAP) && L == CL_GO)) { if (v_dirty(&v, TC_ALL)) { SxVar *x = s_get(&w->s, k); x->v = v_union(x->v, v); x->v.fl &= (uint8_t)~VF_CONST; } if (sx_c(L)) sx_conc_access(w, k, 1, 0, line); return; }
        w_setvar(w, k, v, rb, rb, O2('+', '='), line, 1, 0); return; }
    w_setvar(w, k, v, ra, rb, op, line, 0, decl && s <= b);
}

/* ---- condicoes ---- */
static void r_clean(SxW *w, const char *k, uint16_t cls) {
    if (!k) return;
    SxVar *x = s_find(&w->s, k); if (!x) { const SxVal v = v_var(w, k, 0); if (!v_dirty(&v, cls)) return; x = s_get(&w->s, k); x->v = v; }
    x->v = v_mask(x->v, (uint16_t)~cls);
}
static void r_cleanall(SxW *w, int a, int b, uint16_t cls) {      /* limpa cada variavel citada em [a, b), menos nomes de funcao */
    for (int i = a; i < b; i++) if (TT(i)->t == T_ID && !(i > a && (t_op(w, i - 1, O1('.')) || t_op(w, i - 1, O2('-', '>'))) && w->L != CL_PHP)) {
        int e = i + 1; while (e + 1 < b && (t_op(w, e, O2('-', '>')) || (t_op(w, e, O1('.')) && w->L != CL_PHP) || t_op(w, e, O2('?', '.'))) && TT(e + 1)->t == T_ID && !t_op(w, e + 2, O1('('))) e += 2;
        if (e < b && t_op(w, e, O1('('))) continue;
        if (e + 2 < b && t_op(w, e, O1('[')) && TT(e + 1)->t == T_STR && t_op(w, e + 2, O1(']'))) { const char *q = w_chainof(w, i, e); if (q) r_clean(w, sx_note("%s.%.*s", q, (int)TT(e + 1)->n, TT(e + 1)->s), cls); continue; }
        r_clean(w, w_chainof(w, i, e), cls); }
}
static void r_null(SxW *w, const char *k, int isnull) {
    if (!k || !sx_c(w->L)) return;
    SxVar *x = s_find(&w->s, k); if (!x) { if (!isnull) return; x = s_get(&w->s, k); }
    if (isnull) { if (!(x->ps & (PS_NULL | PS_OTHER)) && x->ps) return; x->ps = PS_NULL; x->fl |= XF_CHECKED; } else { x->ps &= ~PS_NULL; if (!x->ps) x->ps = PS_OTHER; x->fl |= XF_CHECKED; }
}
static int w_isnull(const SxW *w, int a, int b) { return b == a + 1 && (t_in(w, a, "NULL nullptr null None nil") || (TT(a)->t == T_NUM && TT(a)->n == 1 && TT(a)->s[0] == '0')); }
static void w_refine(SxW *w, int a, int b, int truth) {
    while (a < b && t_op(w, a, O1('(')) && t_close(w, a, b) == b - 1) { a++; b--; }
    if (a >= b) return;
    int i, nor = 0, nand = 0; for (i = a; i < b; i = t_skip(w, i, b)) { nor += t_op(w, i, O2('|', '|')) || (w->L == CL_PY && t_is(w, i, "or")); nand += t_op(w, i, O2('&', '&')) || (w->L == CL_PY && t_is(w, i, "and")); }
    if (nor || nand) { if ((nor && truth) || (!nor && !truth)) return;      /* so o que vale em todos os casos */
        for (int s = a; s < b;) { int e = s; while (e < b && !(nor ? t_op(w, e, O2('|', '|')) || (w->L == CL_PY && t_is(w, e, "or")) : t_op(w, e, O2('&', '&')) || (w->L == CL_PY && t_is(w, e, "and")))) e = t_skip(w, e, b); w_refine(w, s, e, truth); s = e + 1; } return; }
    if (t_op(w, a, O1('!')) || (w->L == CL_PY && t_is(w, a, "not"))) { w_refine(w, a + 1, b, !truth); return; }
    for (i = a; i < b; i = t_skip(w, i, b)) if (t_asg(w, i) && i > a) { r_null(w, w_chainof(w, a, i), !truth); return; }      /* if ((p = f())) */
    for (i = a; i < b; i = t_skip(w, i, b)) if (i > a && w->L == CL_PY && (t_is(w, i, "in") || (t_is(w, i, "not") && t_is(w, i + 1, "in")))) {
        const int neg = t_is(w, i, "not"), r0 = i + 1 + neg; const int in = truth ^ neg;
        if (TT(a)->t == T_STR && i == a + 1) { if (!in && TT(a)->n >= 1 && (!memcmp(TT(a)->s, "..", 2) || TT(a)->s[0] == '/')) r_cleanall(w, r0, b, TC_PATH); }
        else if (in) { const SxVal rv = w_expr(w, r0, b); if (!(rv.cls)) r_cleanall(w, a, i, TC_ALL); }
        return; }
    for (i = a; i < b; i = t_skip(w, i, b)) if (t_rel(TT(i)) && i > a) {
        const uint32_t op = TT(i)->op; const int eq = op == O2('=', '=') || op == O3('=', '=', '='), ne = op == O2('!', '=') || op == O3('!', '=', '=');
        if (eq || ne) { const int same = truth ^ ne; int x0 = a, x1 = i, c0 = i + 1, c1 = b; if (TT(a)->t == T_STR || TT(a)->t == T_NUM || w_isnull(w, a, i)) { x0 = i + 1; x1 = b; c0 = a; c1 = i; }
            const int isz = w_isnull(w, c0, c1);
            if (isz) r_null(w, w_chainof(w, x0, x1), same);
            if (t_is(w, x0, "typeof")) { if (same && TT(c0)->t == T_STR) r_cleanall(w, x0 + 1, x1, TT(c0)->n == 6 && !memcmp(TT(c0)->s, "string", 6) ? TC_NOSQL : TC_ALL); return; }
            for (int j = x0; j + 1 < x1; j++) if (TT(j)->t == T_ID && t_op(w, j + 1, O1('('))) {      /* strcmp(x, "a") == 0, x.indexOf("..") == -1 */
                const int o = j + 1, c = t_close(w, o, x1); if (t_in(w, j, "strcmp strcasecmp strncmp memcmp") && isz) { if (same) r_cleanall(w, o + 1, c, TC_ALL); return; }
                if (t_in(w, j, "indexOf strpos strstr find")) { int has = 0; for (int z = o; z < c; z++) if (TT(z)->t == T_STR && TT(z)->n >= 2 && !memcmp(TT(z)->s, "..", 2)) has = 1; const int absent = (t_op(w, c0, O1('-')) || (isz && t_is(w, j, "strstr")) || t_in(w, c0, "false npos NULL")) ? same : 0; if (absent && has) r_cleanall(w, x0, x1, TC_PATH); else if (!has && !same && t_op(w, c0, O1('-'))) r_cleanall(w, o + 1, c, TC_ALL); return; }
                if (same && t_in(c0 < c1 ? w : w, c0, "true True 1")) w_refine(w, x0, x1, 1);
                else if (t_in(w, c0, "true false True False") || (isz && !sx_c(w->L)) || (isz && t_in(w, j, "preg_match"))) w_refine(w, x0, x1, t_in(w, c0, "true True") ? same : !same);
                return; }
            if (same && !isz) { SxVal cv = w_expr(w, c0, c1); if (!cv.cls && !sx_c(w->L)) r_cleanall(w, x0, x1, TC_ALL); else if (!cv.cls) { r_cleanall(w, x0, x1, TC_ALL); } }
            if (ne && !truth && 0) return;
            return; }
        /* limite: qualquer comparacao com algo diferente de zero conta como conferencia do tamanho */
        const int z1 = w_isnull(w, i + 1, b), z0 = w_isnull(w, a, i);
        if (!z1 && !z0) { r_cleanall(w, a, b, TC_MEM); for (int j = a; j + 1 < b; j++) if (t_in(w, j, "strlen sizeof") && t_op(w, j + 1, O1('('))) r_cleanall(w, j + 2, t_close(w, j + 1, b), TC_MEM); }
        const char *k = w_chainof(w, a, i); long c = c_int(w, i + 1, b); int lt = op == O1('<') || op == O2('<', '='), incl = op == O2('<', '=') || op == O2('>', '=');
        if (!k || c < 0) { k = w_chainof(w, i + 1, b); c = c_int(w, a, i); lt = !lt; }
        if (k && c >= 0) { SxVar *x = s_find(&w->s, k); if (x || sx_c(w->L)) { if (!x) x = s_get(&w->s, k); if (lt == truth) { const long u = truth ? (incl ? c : c - 1) : (incl ? c - 1 : c); if (x->ub < 0 || u < x->ub) x->ub = u; } else x->ub = -1; } }
        return; }
    /* uma chamada de conferencia, ou a propria variavel */
    int o = -1; for (i = a; i < b; i = t_skip(w, i, b)) if (t_op(w, i, O1('('))) o = i;
    if (o < 0) { r_null(w, w_chainof(w, a, b), !truth); SxVar *x = b == a + 1 ? s_find(&w->s, w_chainof(w, a, b)) : NULL; if (x && x->lenof && truth) r_clean(w, x->lenof, TC_ALL); return; }
    if (o == a) return;
    const int c = t_close(w, o, b); const char *fn = sx_in(TT(o - 1)->s, TT(o - 1)->n); int r1 = o - 2; if (r1 < a || !(t_op(w, r1, O1('.')) || t_op(w, r1, O2('?', '.')) || t_op(w, r1, O2('-', '>')))) r1 = a;
    int dots = 0; for (int z = o + 1; z < c; z++) if (TT(z)->t == T_STR && TT(z)->n >= 2 && !memcmp(TT(z)->s, "..", 2)) dots = 1;
    int strarg = o + 1 < c && TT(o + 1)->t == T_STR && TT(o + 1)->q != '/';
    if (sx_inl("includes contains strstr str_contains Contains", fn)) { if (dots) { if (!truth) r_cleanall(w, a, c, TC_PATH); } else if (truth && !strarg) r_cleanall(w, o + 1, c, TC_ALL); return; }
    if (sx_inl("startswith startsWith HasPrefix StartsWith is_relative_to str_starts_with", fn)) { const int lit = sx_inl("HasPrefix str_starts_with", fn) ? 0 : strarg; if (truth && !(lit && (TT(o + 1)->n < 8 || !strncasecmp(TT(o + 1)->s, "http", 4)))) r_cleanall(w, r1 > a ? a : o + 1, r1 > a ? r1 : c, TC_PATH | TC_URL | TC_REDIR); if (truth && r1 > a && sx_inl("HasPrefix", fn)) r_cleanall(w, o + 1, c, TC_PATH | TC_URL | TC_REDIR); return; }
    if (!truth) { if (sx_inl("preg_match", fn)) return; return; }
    if (sx_inl("isdigit isalnum isalpha isnumeric isdecimal isidentifier matches", fn)) { r_cleanall(w, a, r1, TC_ALL); if (r1 == a) r_cleanall(w, o + 1, c, TC_ALL); }
    else if (sx_inl("match fullmatch test search MatchString has preg_match in_array ctype_digit ctype_alnum ctype_alpha is_numeric filter_var isInteger isSafeInteger isNumber hasOwnProperty array_key_exists containsKey ContainsKey is_int IsLocalUrl url_has_allowed_host_and_scheme isinstance IsLocal exec isFinite", fn)) { r_cleanall(w, o + 1, c, TC_ALL); if (r1 > a && sx_inl("match", fn)) r_cleanall(w, a, r1, TC_ALL); }
    else if (sx_isvalid(fn)) { r_cleanall(w, o + 1, c, TC_ALL); if (r1 > a) r_cleanall(w, a, r1, TC_ALL); }
}

/* ---- instrucoes ---- */
static void w_ret(SxW *w, int a, int b, int line) {
    SxVal v = a < b ? w_expr(w, a, b) : v_none();
    if (w->incl) { w->cret = v_dirty(&w->cret, TC_ALL) ? v_union(w->cret, v) : v; w->s.dead = 1; return; }
    if (w->s.dead) return;
    if (w->fnx >= 0) {
        SxFn *F = w->fn;
        if (F->deco && w->L == CL_PY && v_dirty(&v, TC_XSS) && !(v.fl & VF_OBJ) && a < b && !t_op(w, a, O1('{')) && (sx_cistr(F->deco, F->ndeco, "route(") || sx_cistr(F->deco, F->ndeco, "bp.")) && !sx_cistr(F->deco, F->ndeco, "json")) w_hit(w, SR_XSS, TC_XSS, v, a, "it is returned as the page", -1, v.fl & VF_HTML ? 2 : 1);
        const SxVal o = F->ret; F->ret = v_dirty(&o, TC_ALL) ? v_union(o, v) : v; F->ret.fl |= o.fl & (VF_SQL | VF_HTML);
        if (F->ret.cls != o.cls || memcmp(F->ret.pc, o.pc, sizeof o.pc)) X->changed = 1;
        const char *rk = a < b ? w_chainof(w, a, b) : NULL;
        if (sx_c(w->L)) {
            SxVar *x = rk ? s_find(&w->s, rk) : NULL; if (x && !strchr(rk, '.')) { if ((x->fl & XF_ARR) && !(x->fl & (XF_STATIC | XF_PARAM)) && (x->fl & XF_DECL) && !t_op(w, a, O1('*'))) { SxFind *r = sx_report(SR_RETL, w->fi, line, -1, 2, sx_note("`%s` is an array of this function", rk)); if (r) sx_steps(r, sx_trace(0, w->fi, x->aline ? x->aline : line, "declared here")); }
                if ((x->ps & PS_ALLOC) && !(x->ps & (PS_FREED | PS_OTHER)) && !(x->fl & XF_ESC) && !F->retalloc) { F->retalloc = 1 + ((x->fl & XF_FILE) != 0); X->changed = 1; } }
            for (int i = a; i < b; i++) if (TT(i)->t == T_ID) { x = s_find(&w->s, sx_in(TT(i)->s, TT(i)->n)); if (x) x->fl |= XF_ESC; }
            sx_mem_exit(w, line, rk);
        }
    }
    sx_conc_exit(w, line); w->s.dead = 1;
}
static int s_end(const SxW *w, int i, int e) { while (i < e && !t_op(w, i, O1(';'))) i = t_skip(w, i, e); return i; }
static int w_body(SxW *w, int i, int e) {      /* corpo: bloco ou uma instrucao; devolve onde continua */
    if (i < e && t_op(w, i, O1('{'))) { const int c = t_close(w, i, e); w_block(w, i + 1, c); return c + 1; }
    return i < e ? w_stmt(w, i, e) : e;
}
static int s_skipbody(const SxW *w, int i, int e);
/* a condicao comeca em i: [*a, *b) sem os parenteses; devolve o comeco do corpo */
static int w_cond(const SxW *w, int i, int e, int *a, int *b) {
    const int L = w->L;
    if (L == CL_PY) { int c = i, lam = 0; while (c < e && !(t_op(w, c, O1(':')) && !lam)) { if (t_is(w, c, "lambda")) lam = 1; else if (lam && t_op(w, c, O1(':'))) lam = 0; c = t_skip(w, c, e); } *a = i; *b = c; return c + 1; }
    if (L == CL_GO) { int c = i; while (c < e && !(t_op(w, c, O1('{')) && !(TT(c - 1)->t == T_ID && isupper((unsigned char)TT(c - 1)->s[0]) && t_op(w, c - 2, O1('.')) && 0))) c = t_op(w, c, O1('{')) ? c : t_skip(w, c, e); *a = i; *b = c; return c; }
    if (t_op(w, i, O1('('))) { const int c = t_close(w, i, e); *a = i + 1; *b = c; return c + 1; }
    *a = *b = i; return i;
}
static void w_loopbody(SxW *w, int ca, int cb, int inf, int sa, int sb, int bi, int e, int *nx) {      /* corpo de laco: duas voltas */
    SxState brk = {0}, cont = {0}, *ob = w->brk, *oc = w->cont; brk.dead = cont.dead = 1; SxState out = {0}; out.dead = 1; *nx = e;
    w->loop++;
    for (int it = 0; it < 2; it++) {
        if (ca < cb) (void)w_expr(w, ca, cb);
        if (!inf) { SxState q = s_copy(&w->s); if (ca < cb) { SxState t = w->s; w->s = q; w_refine(w, ca, cb, 0); q = w->s; w->s = t; } s_join(&out, &q); s_free(&q); }
        if (ca < cb) w_refine(w, ca, cb, 1);
        w->brk = &brk; w->cont = &cont; const int r = w_body(w, bi, e); *nx = r; w->brk = ob; w->cont = oc;
        s_join(&w->s, &cont); s_free(&cont); cont.dead = 1;
        if (w->s.dead) break;
        if (sa < sb) (void)w_expr(w, sa, sb);
        if (inf && it == 1) break;
    }
    if (!inf) { if (!w->s.dead && ca < cb) w_refine(w, ca, cb, 0); s_join(&out, &w->s); }
    s_join(&out, &brk); s_free(&brk); s_free(&cont); s_move(&w->s, &out); w->loop--;
}
/* parametros: nome, tipo, origem. pt: 1 numero, 2 ponteiro, 4 vetor, 8 origem por anotacao, 1024 variavel (*args, ...) */
static void w_params(SxW *w, int a, int b, const char **pn, int *pt, int *np, int bind) {
    int k = 0; const int L = w->L;
    for (int s = a; s < b;) {
        int e = s, d = 0; while (e < b && !(t_op(w, e, O1(',')) && d <= 0)) { if (L == CL_JAVA || L == CL_CPP || L == CL_CS || L == CL_KT || L == CL_TS) { if (t_op(w, e, O1('<'))) d++; else if (t_op(w, e, O1('>'))) d--; } e = t_skip(w, e, b); }
        int ne = e; for (int i = s; i < e; i = t_skip(w, i, e)) if (t_op(w, i, O1('=')) || ((L == CL_PY || sx_js(L) || L == CL_KT) && t_op(w, i, O1(':')))) { ne = i; break; }
        int nt = -1, fl = 0; for (int i = s; i < e; i++) if (t_op(w, i, O3('.', '.', '.'))) fl |= 1024;
        if (L == CL_PY || sx_js(L) || L == CL_GO || L == CL_KT) { if (sx_js(L) && (t_op(w, s, O1('{')) || t_op(w, s, O1('[')))) { if (bind) { const int c = t_close(w, s, e); for (int i = s + 1; i < c; i++) if (TT(i)->t == T_ID && (t_op(w, i - 1, O1('{')) || t_op(w, i - 1, O1(',')))) { SxVar *x = s_get(&w->s, sx_in(TT(i)->s, TT(i)->n)); x->v = w->cbv; x->depth = w->depth; } } nt = -1; } else for (int i = s; i < ne; i++) if (TT(i)->t == T_ID && !t_in(w, i, "vararg val var private public readonly")) { nt = i; break; } else if (t_op(w, i, O1('*')) || t_op(w, i, O2('*', '*'))) fl |= 1024; }
        else if (L == CL_PHP) { for (int i = s; i < ne; i++) if (TT(i)->t == T_ID && TT(i)->s[0] == '$') nt = i; }
        else { int z = ne; for (int i = s; i < ne; i = t_skip(w, i, ne)) if (t_op(w, i, O1('['))) { z = i; fl |= 4; break; } for (int i = s; i < z; i++) { if (TT(i)->t == T_ID) nt = i; if (t_op(w, i, O1('*')) || t_op(w, i, O1('&'))) fl |= 2; if (t_op(w, i, O1('@')) || t_op(w, i, O1('['))) { if (t_in(w, i + 1, "RequestParam PathVariable RequestBody RequestHeader CookieValue QueryParam PathParam FormParam FromQuery FromBody FromRoute FromForm")) fl |= 8; } } if (L == CL_CS && t_op(w, s, O1('[')) && t_in(w, s + 1, "FromQuery FromBody FromRoute FromForm FromHeader")) { fl |= 8; for (int i = s; i < ne; i = t_skip(w, i, ne)) if (TT(i)->t == T_ID) nt = i; } }
        for (int i = s; i < e; i++) if (i != nt && t_in(w, i, "int float bool boolean long double Integer Long Double UUID uuid number Int Boolean Guid int64 uint size_t uint32_t uint64_t int32_t")) fl |= 1;
        if (bind && nt >= 0) { SxVar *x = s_get(&w->s, sx_in(TT(nt)->s, TT(nt)->n)); s_dropsub(&w->s, x->k); x = s_get(&w->s, sx_in(TT(nt)->s, TT(nt)->n)); memset(&x->v, 0, sizeof x->v); x->ps = PS_OTHER; x->fl = XF_PARAM; x->depth = w->depth; if (!k) x->v = w->cbv; if (!v_dirty(&x->v, TC_ALL)) { const char *nm = x->k; if (sx_js(L) || L == CL_GO || L == CL_JAVA) { /* req, ctx, r: a origem vem do nome da cadeia */ w->s.n--; if (w->s.v + w->s.n != x) { *x = w->s.v[w->s.n]; } (void)nm; } } }
        if (pn && k < SX_NP) { pn[k] = nt >= 0 ? sx_in(TT(nt)->s, TT(nt)->n) : NULL; pt[k] = fl; }
        k++; s = e + 1;
    }
    if (np) *np = k;
}
static int w_decl(SxW *w, int i, int e);
static int w_stmt(SxW *w, int i, int e) {
    const int L = w->L; if (i >= e) return e;
    const SxTok *t = TT(i); const int line = t->line; int a, b; w->stmt0 = i;
    if (t->op == O1(';')) return i + 1;
    if (t->op == O1('{')) { const int c = t_close(w, i, e); w_block(w, i + 1, c); return c + 1; }
    if (t->op == O1('}') || t->op == O1(')') || t->op == O1(']')) return i + 1;
    if (X->tmax > 0 && !(i & 255) && sx_now() - X->t0 > X->tmax) { X->truncated = 1; return e; }
    /* definicao de funcao que o indice ja separou: analisada a parte */
    if (w->f->fnat && w->f->fnat[i] >= 0 && w->f->fnat[i] != w->fnx && (w->fnx < 0 || X->fn[w->f->fnat[i]].cls != w->fn->cls || L != CL_PY) && !(w->fnx >= 0 && (sx_js(L) || L == CL_PHP || L == CL_KT))) { const int z = X->fn[w->f->fnat[i]].t1; return z > i ? (z < e ? z : e) : i + 1; }
    if (t->op == O1('@') && (L == CL_PY || L == CL_JAVA || L == CL_KT || L == CL_TS)) { int k = i + 1; if (L == CL_PY) return s_end(w, i, e) + 1; while (k < e && (TT(k)->t == T_ID || t_op(w, k, O1('.')))) { k++; if (TT(k - 1)->t == T_ID && !t_op(w, k, O1('.'))) break; } if (t_op(w, k, O1('('))) k = t_close(w, k, e) + 1; return k > i ? k : i + 1; }
    if (t->t == T_ID) {
        #define KW(s) t_is(w, i, s)
        if (i + 1 < e && t_op(w, i + 1, O1(':')) && !t_op(w, i + 2, O1(':')) && (sx_c(L) || L == CL_JAVA || L == CL_GO || sx_js(L)) && !KW("default") && !KW("case") && !KW("else")) {      /* rotulo */
            const char *k = sx_in(t->s, t->n); for (int z = 0; z < w->nlab; z++) if (w->lab[z].k == k) { s_join(&w->s, &w->lab[z].s); s_free(&w->lab[z].s); w->lab[z].k = NULL; } return i + 2; }
        if (KW("goto") && sx_c(L)) { const char *k = sx_in(TT(i + 1)->s, TT(i + 1)->n); int z = 0; for (; z < w->nlab; z++) if (w->lab[z].k == k) break; if (z == w->nlab && z < 24) { w->nlab++; memset(&w->lab[z], 0, sizeof w->lab[z]); w->lab[z].k = k; w->lab[z].s.dead = 1; } if (z < 24) s_join(&w->lab[z].s, &w->s); w->s.dead = 1; return s_end(w, i, e) + 1; }
        if (KW("if") || (L == CL_PY && KW("elif")) || (L == CL_PHP && KW("elseif")) || (L == CL_PHP && KW("unless"))) {
            int k = i + 1; if (t_is(w, k, "constexpr")) k++;
            int body = w_cond(w, k, e, &a, &b);
            if (L == CL_GO) { const int sc = s_end(w, a, b); if (sc < b) { w_stmt(w, a, sc + 1); a = sc + 1; } }
            (void)w_expr(w, a, b); if (w->s.dead) { w->s.dead = 0; }
            SxState s0 = s_copy(&w->s); w_refine(w, a, b, 1); int nx;
            if (L == CL_PHP && t_op(w, body, O1(':'))) { nx = body + 1; int d = 0; while (nx < e) { if (t_is(w, nx, "if") && 0) d++; if (!d && t_in(w, nx, "endif else elseif")) break; nx = w_stmt(w, nx, e); } if (t_is(w, nx, "endif")) nx += 1; }
            else nx = w_body(w, body, e);
            SxState s1 = w->s; w->s = s0; w_refine(w, a, b, 0);
            while (nx < e && t_op(w, nx, O1(';')) && (t_is(w, nx + 1, "else")) && L != CL_PY) nx++;
            if (nx < e && (t_is(w, nx, "else") || t_is(w, nx, "elif") || (L == CL_PHP && t_is(w, nx, "elseif")))) { int k2 = nx; if (t_is(w, nx, "else")) { k2++; if (t_op(w, k2, O1(':'))) k2++; } nx = w_body(w, k2, e); }
            s_join(&w->s, &s1); s_free(&s1); return nx; }
        if (KW("while") || KW("until")) { const int body = w_cond(w, i + 1, e, &a, &b); int nx; const int inf = b == a + 1 && (t_in(w, a, "true True") || (TT(a)->t == T_NUM && TT(a)->s[0] == '1')); w_loopbody(w, a, b, inf, 0, 0, t_op(w, body, O1(':')) ? body + 1 : body, e, &nx); return nx; }
        if (KW("do") && (sx_c(L) || sx_js(L) || L == CL_JAVA || L == CL_PHP || L == CL_CS || L == CL_KT)) { SxState brk = {0}, *ob = w->brk; brk.dead = 1; w->brk = &brk; w->loop++; int nx = w_body(w, i + 1, e); w->loop--; w->brk = ob; if (t_is(w, nx, "while")) { w_cond(w, nx + 1, e, &a, &b); (void)w_expr(w, a, b); if (!w->s.dead) w_refine(w, a, b, 0); nx = s_end(w, nx, e) + 1; } s_join(&w->s, &brk); s_free(&brk); return nx; }
        if (KW("for") || KW("foreach")) {
            int k = i + 1, nx; if (t_is(w, k, "await") || t_is(w, k, "each")) k++;
            const int body = w_cond(w, k, e, &a, &b); int in = -1; for (int z = a; z < b; z = t_skip(w, z, b)) if (t_in(w, z, "in of as") || (t_op(w, z, O1(':')) && L != CL_PY && t_find(w, a, b, O1(';')) < 0) || t_is(w, z, "range")) { in = z; break; }
            if (in >= 0) {      /* for x in xs; foreach (xs as x); for i, x := range xs */
                SxVal v; if (L == CL_PHP) { v = w_expr(w, a, in); v.fl &= (uint8_t)~(VF_OBJ | VF_CONST); int s = in + 1; const int ar = t_find(w, s, b, O2('=', '>')); if (ar > 0) { w_assign(w, s, ar, v, b, b, O1('=')); s = ar + 1; } w_assign(w, s, b, v, b, b, O1('=')); }
                else { v = w_expr(w, in + 1, b); v.fl &= (uint8_t)~VF_OBJ; int z = in; if (t_is(w, in, "range")) { z = in - 1; if (z < a) z = a; } if (z > a) { if (sx_c(L) || L == CL_JAVA || L == CL_CS) { const char *kn = TT(z - 1)->t == T_ID ? sx_in(TT(z - 1)->s, TT(z - 1)->n) : NULL; if (kn) w_setvar(w, kn, v, b, b, O1('='), line, 0, 1); } else w_assign(w, a, z, v, b, b, L == CL_GO ? O2(':', '=') : O1('=')); } }
                w_loopbody(w, 0, 0, 0, 0, 0, L == CL_PHP && t_op(w, body, O1(':')) ? body + 1 : body, e, &nx); if (L == CL_PY && t_is(w, nx, "else")) nx = w_body(w, nx + 2, e); return nx; }
            const int s1 = s_end(w, a, b); if (s1 >= b) { w_loopbody(w, a, b, a >= b, 0, 0, body, e, &nx); return nx; }      /* for cond {} do Go */
            const int s2 = s_end(w, s1 + 1, b); if (s1 > a) w_stmt(w, a, s1 + 1);
            w_loopbody(w, s1 + 1, s2, s2 <= s1 + 1, s2 + 1, b, body, e, &nx); return nx; }
        if (KW("switch") || (KW("match") && (L == CL_PY || L == CL_PHP) && !t_op(w, i + 1, O1('='))&& !t_op(w, i + 1, O1('.'))) || KW("select") || (KW("when") && L == CL_KT)) {
            int body = w_cond(w, i + 1, e, &a, &b); if (L == CL_GO) { const int sc = s_end(w, a, b); if (sc < b) { w_stmt(w, a, sc + 1); a = sc + 1; } }
            (void)w_expr(w, a, b); if (t_op(w, body, O1('{'))) { const int c = t_close(w, body, e); SxState s0 = s_copy(&w->s), brk = {0}, *ob = w->brk; brk.dead = 1; w->brk = &brk; int def = 0; w->s.dead = 1;
                for (int k = body + 1; k < c;) { if (t_is(w, k, "case") || t_is(w, k, "default") || (L == CL_PY && t_is(w, k, "_"))) { if (!t_is(w, k, "case")) def = 1; int z = k + 1; while (z < c && !t_op(w, z, O1(':')) && !(t_op(w, z, O2('-', '>')) && L == CL_JAVA)) z = t_skip(w, z, c);
                            if (L != CL_C && L != CL_CPP && L != CL_JAVA && L != CL_CS && !sx_js(L) && L != CL_PHP) { s_join(&brk, &w->s); w->s.dead = 1; } s_join(&w->s, &s0);
                            if (t_is(w, k, "case") && z > k + 1 && a < b) { int cst = 1; for (int y = k + 1; y < z; y++) if (TT(y)->t == T_ID && L == CL_PY) cst = 0; if (cst) r_cleanall(w, a, b, TC_ALL); } if (t_op(w, z + 1, O1('{')) && L == CL_PY) { k = w_body(w, z + 1, c); } else k = z + 1; continue; }
                    k = w_stmt(w, k, c); }
                w->brk = ob; s_join(&w->s, &brk); if (!def) s_join(&w->s, &s0); s_free(&brk); s_free(&s0); return c + 1; }
            return body; }
        if (KW("try")) { int k = i + 1; if (t_op(w, k, O1(':'))) k++; if (t_op(w, k, O1('('))) { const int c = t_close(w, k, e); for (int z = k + 1; z < c;) z = w_stmt(w, z, c); k = c + 1; }
            SxState s0 = s_copy(&w->s); int nx = w_body(w, k, e); SxState mid = s_copy(&w->s); mid.dead = 0; s_join(&mid, &s0); SxState out = w->s; memset(&w->s, 0, sizeof w->s);
            while (nx < e && (t_in(w, nx, "catch except") || (L == CL_PY && t_is(w, nx, "else")))) { const int els = t_is(w, nx, "else"); int z = nx + 1; if (L == CL_PY) { while (z < e && !t_op(w, z, O1(':'))) z = t_skip(w, z, e); z++; } else if (t_op(w, z, O1('('))) z = t_close(w, z, e) + 1; SxState m = els ? s_copy(&out) : s_copy(&mid); s_move(&w->s, &m); nx = w_body(w, z, e); if (els) s_move(&out, &w->s); else { s_join(&out, &w->s); s_free(&w->s); } }
            s_move(&w->s, &out); s_free(&s0);
            if (t_is(w, nx, "finally")) { const int d = w->s.dead; if (d) { SxState m = s_copy(&mid); s_move(&w->s, &m); w->s.dead = 0; } nx = w_body(w, nx + (L == CL_PY ? 2 : 1), e); if (d) w->s.dead = 1; }
            s_free(&mid); return nx; }
        if (KW("with") && L == CL_PY) { const int body = w_cond(w, i + 1, e, &a, &b); if (t_op(w, a, O1('(')) && t_close(w, a, b) == b - 1) { a++; b--; } const int nl = w->s.nlk;
            for (int s = a; s < b;) { int z = s; while (z < b && !t_op(w, z, O1(','))) z = t_skip(w, z, b); int as = s; while (as < z && !t_is(w, as, "as")) as = t_skip(w, as, z); const SxVal v = w_expr(w, s, as); if (as < z) { SxVal u = v; if (!v_dirty(&u, TC_ALL)) u = v_none(); if (sx_cistr(TT(s)->s, TT(s)->n, "open")) u = v_none(); w_assign(w, as + 1, z, u, z, z, O1('=')); } const char *k = w_chainof(w, s, as); if (k && (sx_cistr(k, strlen(k), "lock") || sx_cistr(k, strlen(k), "mutex") || sx_cistr(k, strlen(k), "cond"))) { SxArgs A = {0}; SxNm N = {0}; N.lock = 1; sx_conc_call(w, &N, "with", k, &A, line); if (w->s.nlk > nl) w->s.lkl[w->s.nlk - 1] = -line; } s = z + 1; }
            const int nx = w_body(w, body, e); if (w->s.nlk > nl) w->s.nlk = nl; return nx; }
        if (KW("synchronized") && t_op(w, i + 1, O1('('))) { const int c = t_close(w, i + 1, e), nl = w->s.nlk; const char *k = w_chainof(w, i + 2, c); if (k) { SxArgs A = {0}; SxNm N = {0}; N.lock = 1; sx_conc_call(w, &N, "synchronized", k, &A, line); if (w->s.nlk > nl) w->s.lkl[w->s.nlk - 1] = -line; } const int nx = w_body(w, c + 1, e); if (w->s.nlk > nl) w->s.nlk = nl; return nx; }
        if ((KW("using") || KW("lock")) && L == CL_CS && t_op(w, i + 1, O1('('))) { const int c = t_close(w, i + 1, e); (void)w_expr(w, i + 2, c); return w_body(w, c + 1, e); }
        if (KW("return") || (KW("yield") && L == CL_PY)) { const int z = s_end(w, i, e); if (KW("yield")) { (void)w_expr(w, i + 1, z); return z + 1; } w_ret(w, i + 1, z, line); return z + 1; }
        if (KW("throw") || KW("raise")) { const int z = s_end(w, i, e); (void)w_expr(w, i + 1, z); if (!w->s.dead) sx_conc_exit(w, -line); w->s.dead = 1; return z + 1; }
        if (KW("break") || KW("continue")) { SxState *q = KW("break") ? w->brk : w->cont; if (q) s_join(q, &w->s); if (q || w->loop) w->s.dead = 1; return s_end(w, i, e) + 1; }
        if (KW("else") || KW("finally") || KW("unsafe") || KW("catch") || KW("except")) { int k = i + 1; if (t_op(w, k, O1('('))) k = t_close(w, k, e) + 1; while (L == CL_PY && k < e && !t_op(w, k, O1(':'))) k++; if (t_op(w, k, O1(':'))) k++; return w_body(w, k, e); }
        if (KW("import") || KW("package") || (KW("using") && !t_op(w, i + 1, O1('('))) || (KW("from") && L == CL_PY) || KW("typedef") || KW("extern") || KW("namespace") || KW("use")) { const int z = s_end(w, i, e); if (KW("extern") || KW("namespace")) { for (int k = i; k < z; k++) if (t_op(w, k, O1('{'))) { const int c = t_close(w, k, e); w_block(w, k + 1, c); return c + 1; } if (KW("namespace")) return z + 1; if (!KW("extern")) return z + 1; w_decl(w, i + 1, z); } return z + 1; }
        if (KW("global") && (L == CL_PY || L == CL_PHP)) { const int z = s_end(w, i, e); for (int k = i + 1; k < z; k++) if (TT(k)->t == T_ID && w->nglob < 32) w->glob[w->nglob++] = sx_in(TT(k)->s, TT(k)->n); return z + 1; }
        if (KW("echo") || (KW("print") && L == CL_PHP) || ((KW("include") || KW("include_once") || KW("require") || KW("require_once")) && L == CL_PHP)) { const int z = s_end(w, i, e); SxArgs A = {0}; for (int s = i + 1; s < z && A.n < 8;) { int q = s; while (q < z && !t_op(w, q, O1(','))) q = t_skip(w, q, z); A.a[A.n] = s; A.b[A.n] = q; A.v[A.n++] = w_expr(w, s, q); s = q + 1; } const char *nm = sx_in(t->s, t->n); w_sinks(w, sx_nm(nm, L), nm, NULL, v_none(), &A, i); return z + 1; }
        if ((KW("go") || KW("defer")) && L == CL_GO) { const int z = s_end(w, i, e); if (KW("defer")) { const int cl = t_is(w, i + 1, "func"); if (cl) { for (int k = i + 1; k < z; k++) if (t_in(w, k, "Unlock RUnlock") && k > 2) { int s = k - 1; while (s > i && (TT(s - 1)->t == T_ID || t_op(w, s - 1, O1('.')))) s--; const char *q = w_chainof(w, s, k - 1); if (q && w->s.ndefer < 8) w->s.defer[w->s.ndefer++] = q; } return z + 1; }
                if (z - i > 4 && t_in(w, z - 3, "Unlock RUnlock")) { const char *q = w_chainof(w, i + 1, z - 4); if (q && w->s.ndefer < 8) w->s.defer[w->s.ndefer++] = q; return z + 1; } (void)w_expr(w, i + 1, z); return z + 1; }
            const int og = w->gdepth, ol = w->gloop, nl = w->s.nlk; w->gdepth = w->depth + 1; w->gloop = w->loop > 0; w->s.nlk = 0; if (t_is(w, i + 1, "func")) (void)w_expr(w, i + 1, z); else { const char *q = NULL; for (int k = i + 1; k < z; k++) if (t_op(w, k, O1('('))) { q = w_chainof(w, i + 1, k); break; } if (q) { SxThr *h = SX_PUSH(X->thr, X->nthr, X->cthr); const char *d = strrchr(q, '.'); h->name = d ? sx_ins(d + 1) : q; h->file = w->fi; h->line = line; h->many = w->loop > 0; } (void)w_expr(w, i + 1, z); } w->gdepth = og; w->gloop = ol; w->s.nlk = nl; return z + 1; }
        if (t_in(w, i, "class struct interface enum trait object record union impl type abstract") || (t_in(w, i, "public private protected static final export internal sealed data open partial abstract default") && L != CL_CPP)) {
            int k = i, z = s_end(w, i, e), cls = 0; for (; k < z; k++) { if (t_in(w, k, "class interface trait object record")) cls = 1; if (t_in(w, k, "struct union") && sx_c(L)) cls = 2; if (t_in(w, k, "enum type")) cls = 3; if (t_op(w, k, O1('{')) || t_op(w, k, O1('(')) || t_op(w, k, O1('='))) break; }
            if (cls && t_op(w, k, O1('('))) while (k < z && !t_op(w, k, O1('{'))) k = t_op(w, k, O1('(')) ? t_skip(w, k, z) : k + 1;
            if (cls && t_op(w, k, O1('{'))) { const int c = t_close(w, k, e);
                if (cls == 1 || (cls == 2 && L == CL_CPP)) w_block(w, k + 1, c);
                if (cls == 2) return t_op(w, c + 1, O1(';')) ? c + 2 : w_decl(w, c + 1, s_end(w, c + 1, e)) + 1;
                return c + 1; }
            if (cls == 3) return z + 1; }
        if (L == CL_CPP && (KW("public") || KW("private") || KW("protected")) && t_op(w, i + 1, O1(':'))) return i + 2;
        if (L == CL_PY && KW("class")) { const int body = w_cond(w, i + 1, e, &a, &b); return w_body(w, body, e); }
        if (KW("def") && L == CL_PY) { int o = i; while (o < e && !t_op(w, o, O1('('))) o++; const int c = t_close(w, o, e); int k = c + 1; while (k < e && !t_op(w, k, O1(':'))) k = t_skip(w, k, e); k++; const int bl = t_op(w, k, O1('{')); const int z = bl ? t_close(w, k, e) : s_end(w, k, e); w_closure(w, o + 1, c, bl ? k + 1 : k, z, 1); return z + 1; }
        if (KW("async") && L == CL_PY) return w_stmt(w, i + 1, e);
        if (KW("function") || (KW("async") && t_is(w, i + 1, "function")) || (KW("fun") && L == CL_KT)) { int o = i; while (o < e && !t_op(w, o, O1('('))) o++; if (o < e) { const int c = t_close(w, o, e); int k = c + 1; while (k < e && !t_op(w, k, O1('{')) && !t_op(w, k, O1(';'))) k++; if (t_op(w, k, O1('{'))) { const int z = t_close(w, k, e); w_closure(w, o + 1, c, k + 1, z, 1); return z + 1; } return k + 1; } }
        if (sx_c(L) || L == CL_JAVA || L == CL_CS) { const int z = w_decl(w, i, e); if (z > i) return z; }
        #undef KW
    }
    /* expressao, atribuicao, ou metodo dentro de objeto e classe anonima */
    int z = i; while (z < e && !t_op(w, z, O1(';'))) {
        if (t_op(w, z, O1('{')) && z > i && (t_op(w, z - 1, O1(')')) || t_in(w, z - 1, "const override noexcept")) && L != CL_PY && L != CL_KT) { int o = i; while (o < z && !t_op(w, o, O1('('))) o++; int eq = 0; for (int k = i; k < o; k++) if (t_asg(w, k)) eq = 1; int nw = 0; for (int k = i; k < z; k++) if (t_is(w, k, "new") || t_is(w, k, "function") || t_is(w, k, "func")) nw = 1;
            if (!eq && !nw && o < z) { const int c = t_close(w, z, e); const int macro = t->t == T_ID && t_op(w, i + 1, O1('(')); if (macro && sx_c(L)) { (void)w_expr(w, o + 1, t_close(w, o, z)); w->loop++; SxState s0 = s_copy(&w->s); w_block(w, z + 1, c); s_join(&w->s, &s0); s_free(&s0); w->loop--; } else w_closure(w, o + 1, t_close(w, o, z), z + 1, c, 1); return c + 1; } }
        z = t_skip(w, z, e); }
    if (L == CL_PY || L == CL_GO) (void)w_expr(w, i, z);
    else { int asg = 0; for (int k = i; k < z && !asg; k = t_skip(w, k, z)) if (t_asg(w, k)) asg = 1;
        if (asg && t_op(w, i, O1('['))) (void)w_expr(w, i, z); else for (int s = i; s < z;) { int q = s; while (q < z && !t_op(w, q, O1(','))) q = t_skip(w, q, z); if (sx_js(L) && s > i && t_in(w, i, "let var const") && 0) {} (void)w_expr(w, s, q); s = q + 1; } }
    return z + 1;
}
static void w_block(SxW *w, int a, int b) {
    const int nl = w->s.nlk; int i = a;
    while (i < b) {
        if (w->s.dead) {      /* codigo morto: so um rotulo ou case o revive */
            int f = -1; for (int k = i; k < b; k = t_skip(w, k, b)) if (sx_c(w->L) && TT(k)->t == T_ID && t_op(w, k + 1, O1(':')) && (k == a || t_op(w, k - 1, O1(';')) || t_op(w, k - 1, O1('}'))) && w->nlab) { const char *l = sx_in(TT(k)->s, TT(k)->n); for (int z = 0; z < w->nlab; z++) if (w->lab[z].k == l) f = k; if (f >= 0) break; }
            if (f < 0) break;
            i = f;
        }
        const int n = w_stmt(w, i, b); i = n > i ? n : i + 1;
    }
    while (w->s.nlk > nl && w->s.lkl[w->s.nlk - 1] < 0) w->s.nlk--;      /* trava com escopo */
}
