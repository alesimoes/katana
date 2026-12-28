/* ---------- audit/mem.c: memoria em C e C++ ----------
 * Declaracoes, estado de cada ponteiro (alocado, liberado, nulo, desconhecido), tamanho dos vetores e limite conhecido dos inteiros. Um uso de memoria
 * liberada so e acusado quando TODOS os caminhos ate ali liberaram; um estouro, quando os numeros provam ou quando o dado de fora chega sem conferencia. */
static long c_tysize(const SxW *w, int a, int b) {      /* tamanho do tipo escrito em [a, b), ou -1 */
    long r = -1; int lg = 0;
    for (int i = a; i < b; i++) { if (t_op(w, i, O1('*'))) return 8;
        if (t_in(w, i, "char int8_t uint8_t bool _Bool byte BYTE u8 i8 uchar")) r = 1; else if (t_in(w, i, "short int16_t uint16_t u16 i16")) { r = 2; lg = 9; } else if (t_in(w, i, "int32_t uint32_t float u32 i32")) r = 4; else if (t_in(w, i, "int unsigned signed")) { if (r < 0) r = 4; } else if (t_in(w, i, "double int64_t uint64_t size_t ssize_t long intptr_t uintptr_t u64 i64")) r = 8;
        else if (!t_in(w, i, "const volatile static register extern inline")) return -1; }
    (void)lg; return r;
}
static long c_mac(const char *k, int depth);
static long c_num(const SxTok *t) { char s[40]; snprintf(s, sizeof s, "%.*s", (int)(t->n < 39 ? t->n : 39), t->s); if (strchr(s, '.') || (strpbrk(s, "eE") && strncasecmp(s, "0x", 2))) return -1; char *e; const unsigned long long v = strtoull(s, &e, 0); while (*e && strchr("uUlL", *e)) e++; return *e || v > 0x7fffffffffffLL ? -1 : (long)v; }
/* inteiro constante, com * / + - << e parenteses; -1 = nao sabe */
static long c_int(SxW *w, int a, int b) {
    while (a < b && t_op(w, a, O1('(')) && t_close(w, a, b) == b - 1) { a++; b--; }
    if (a >= b) return -1;
    static const uint32_t P[3][2] = {{O2('<', '<'), 0}, {O1('+'), O1('-')}, {O1('*'), O1('/')}};
    for (int p = 0; p < 3; p++) { int f = -1; for (int i = a; i < b; i = t_skip(w, i, b)) if (i > a && (t_op(w, i, P[p][0]) || (P[p][1] && t_op(w, i, P[p][1]))) && !(TT(i - 1)->t == T_P && !strchr(")]", TT(i - 1)->s[0]))) f = i;
        if (f > 0) { const long x = c_int(w, a, f), y = c_int(w, f + 1, b); if (x < 0 || y < 0) return -1; const uint32_t o = TT(f)->op; long r = o == O2('<', '<') ? (y < 40 ? x << y : -1) : o == O1('+') ? x + y : o == O1('-') ? x - y : o == O1('*') ? (x && y > 0x7fffffffffL / (x ? x : 1) ? -1 : x * y) : y ? x / y : -1; return r < 0 ? -1 : r; } }
    if (b == a + 1) { const SxTok *t = TT(a); if (t->t == T_NUM) return c_num(t); if (t->t == T_STR && t->q == '\'') return -1; if (t->t == T_ID) return c_mac(sx_in(t->s, t->n), 0); return -1; }
    if (t_is(w, a, "sizeof")) { int x = a + 1, y = b; if (t_op(w, x, O1('(')) && t_close(w, x, b) == b - 1) { x++; y--; }
        const char *k = w_chainof(w, x, y); if (k && !t_op(w, x, O1('*'))) { SxVar *v = s_find(&w->s, k); if (!v && w->fnx >= 0) v = s_find(&w->f->gs, k); if (v) { if (v->fl & XF_ARR) return v->buf; if (v->fl & XF_PTR) return 8; }
            const char *d = strrchr(k, '.'); if (d) { const char *q = sx_ins(d + 1); for (int i = 0; i < X->nfld; i++) if (X->fld[i].k == q) return X->fld[i].state ? -1 : X->fld[i].v; } }
        if (t_op(w, x, O1('*'))) { SxVar *v = s_find(&w->s, w_chainof(w, x + 1, y) ? w_chainof(w, x + 1, y) : ""); return v && v->el > 0 ? v->el : -1; }
        return c_tysize(w, x, y); }
    return -1;
}
static long c_mac(const char *k, int depth) {      /* valor de um #define: numero, outro nome ou conta simples */
    for (int i = 0; i < X->nmac; i++) if (X->mac[i].k == k) { SxMac *m = &X->mac[i]; if (m->state == 2 || depth > 6) return -1; if (m->state == 1) return m->v;
        char s[120]; if (m->nb >= sizeof s || !m->nb) return -1; memcpy(s, m->body, m->nb); s[m->nb] = 0;
        SxFile f; memset(&f, 0, sizeof f); f.text = s; f.n = m->nb; f.lang = CL_C; sx_lex_file(&f); SxW w; memset(&w, 0, sizeof w); w.f = &f; w.L = CL_C; w.fnx = -1; m->state = 2; long v = c_int(&w, 0, f.nt); free(f.tk); free(f.sup); free(f.supr); m->state = 1; m->v = v; return v; }
    return -1;
}
static long c_ub(SxW *w, int a, int b) {      /* maior valor possivel de uma conta simples; -1 = nao sabe */
    const long c = c_int(w, a, b); if (c >= 0) return c;
    if (b == a + 1 || w_chainof(w, a, b)) { const char *k = w_chainof(w, a, b); SxVar *x = k ? s_find(&w->s, k) : NULL; return x ? x->ub : -1; }
    for (int i = a + 1; i < b; i = t_skip(w, i, b)) if (t_op(w, i, O1('+')) || t_op(w, i, O1('-'))) { const long x = c_ub(w, a, i), y = c_int(w, i + 1, b); if (x < 0 || y < 0) return -1; return t_op(w, i, O1('+')) ? x + y : x >= y ? x - y : -1; }
    return -1;
}
/* tamanho em bytes do destino escrito em [a, b): vetor local, do arquivo ou campo de struct */
static long c_bufof(SxW *w, int a, int b, const char **name) {
    if (t_op(w, a, O1('&')) && b - a > 4 && t_op(w, b - 1, O1(']'))) { int o = a + 1; while (o < b && !t_op(w, o, O1('['))) o++; if (c_int(w, o + 1, b - 1) == 0) { a++; b = o; } }
    const char *k = w_chainof(w, a, b); if (name) *name = k; if (!k) return -1;
    if (t_op(w, a, O1('&'))) return -1;
    SxVar *v = s_find(&w->s, k); if (!v && w->fnx >= 0) v = s_find(&w->f->gs, k);
    if (v) return v->buf;
    const char *d = strrchr(k, '.'); if (d) { const char *q = sx_ins(d + 1); for (int i = 0; i < X->nfld; i++) if (X->fld[i].k == q) return X->fld[i].state ? -1 : X->fld[i].v; }
    return -1;
}
static void sx_mem_rep(SxW *w, int rule, int line, int sev, int conf, const char *what, int at, const char *atnote) {
    SxFind *r = sx_report(rule, w->fi, line, sev, conf, what); if (!r) return;
    if (at) sx_steps(r, sx_trace(0, w->fi, at, sx_ins(atnote)));
    sx_steps(r, sx_trace(0, w->fi, line, sx_ins(what)));
}
static void sx_mem_touch(SxW *w, const char *k, int line, const char *how) {      /* o que k aponta e lido ou escrito */
    if (!sx_c(w->L)) return;
    SxVar *x = s_find(&w->s, k); if (!x) return;
    if (x->ps == PS_FREED) { sx_mem_rep(w, SR_UAF, line, -1, 2, sx_note("`%.80s` is %s after it was freed", k, how), x->fline, sx_note("`%.80s` is freed here", k)); x->ps = PS_OTHER; }
    else if (x->ps == PS_NULL && (x->fl & XF_CHECKED)) { sx_mem_rep(w, SR_NULLP, line, -1, 2, sx_note("`%.80s` is NULL here", k), 0, NULL); x->ps = PS_OTHER; }
    else if ((x->ps & PS_NULL) && (x->ps & PS_ALLOC) && !(x->ps & (PS_OTHER | PS_FREED)) && !(x->fl & (XF_CHECKED | XF_FILE))) { sx_mem_rep(w, SR_NOCHK, line, -1, 2, sx_note("`%.80s` may be NULL: the allocation was not checked", k), x->aline, "allocated here"); x->ps &= ~PS_NULL; }
    if ((x->fl & XF_PARAM) && w->fnx >= 0) for (int i = 0; i < w->fn->np && i < SX_NP; i++) if (w->fn->pn[i] == k) w->fn->deref[i] = 1;
}
static void sx_mem_index(SxW *w, const char *k, int a, int b, int line) {
    const SxVal iv = w_expr(w, a, b); long buf = -1, el = 0; SxVar *x = s_find(&w->s, k); if (!x && w->fnx >= 0) x = s_find(&w->f->gs, k);
    if (x) { buf = x->buf; el = x->el; }
    if (buf >= 0 && el > 0) { const long n = buf / el, u = c_ub(w, a, b), c = c_int(w, a, b);
        const int addr = t_op(w, a - 2, O1('&')) || t_op(w, b + 1, O1('-'));
        if (c >= 0 && c >= n && !(addr && c == n)) sx_mem_rep(w, SR_OVF, line, -1, 2, sx_note("index %ld of `%.60s`, which has %ld elements", c, k, n), x->aline, "declared here");
        else if (c < 0 && u >= 0 && u >= n && !(addr && u == n)) sx_mem_rep(w, u == n ? SR_OFF1 : SR_OVF, line, -1, u == n ? 2 : 1, sx_note("the index of `%.60s` can be %ld, and it has %ld elements", k, u, n), x->aline, "declared here"); }
    if ((iv.cls & TC_MEM) || v_dirty(&iv, TC_MEM)) { const char *ik = w_chainof(w, a, b); SxVar *y = ik ? s_find(&w->s, ik) : NULL; if (!(y && y->ub >= 0) && (y ? !(y->fl & XF_ARR) : 1) && !t_op(w, a + 1, O1('%')) && t_find(w, a, b, O1('%')) < 0 && t_find(w, a, b, O1('&')) < 0) { if (x && (x->fl & XF_ARR)) { SxVal q = iv; if (q.fl & VF_STR) return; w_hit(w, SR_OVFN, TC_MEM, q, a, sx_note("it is the index of `%.60s`", k), -1, 2); } } }
}
/* valor novo de uma variavel: apelido, alocacao, limite */
static void sx_mem_set(SxW *w, SxVar *x, SxVal v, int ra, int rb, int line) {
    const int keep = x->fl & (XF_ARR | XF_PTR | XF_STATIC | XF_DECL | XF_PARAM | XF_NUM | XF_ATOMIC | XF_VLA); x->fl = keep | XF_REASSIGNED; x->ub = -1; x->lenof = NULL; x->id = 0; x->ps = PS_OTHER; x->aline = keep & XF_ARR ? x->aline : line; (void)v;
    const char *xk = x->k; if (ra >= rb) return;
    while (ra < rb && t_op(w, ra, O1('(')) && ((t_close(w, ra, rb) == rb - 1) || (TT(ra + 1)->t == T_ID && t_close(w, ra, rb) + 1 < rb))) { const int c = t_close(w, ra, rb); if (c == rb - 1) { ra++; rb--; } else ra = c + 1; }      /* moldes e parenteses */
    if (w_isnull(w, ra, rb)) { if (x->fl & XF_PTR || TT(ra)->t == T_ID) x->ps = PS_NULL; if (TT(ra)->t == T_NUM) x->ub = 0; if (w->loop) x->ps |= PS_OTHER; return; }
    const long c = c_ub(w, ra, rb); if (c >= 0) x->ub = c;
    const char *k = w_chainof(w, ra, rb);
    if (k && !t_op(w, ra, O1('&')) && !t_op(w, ra, O1('*'))) { SxVar *y = s_find(&w->s, k); if (y && !(y->fl & XF_ARR)) { x = s_find(&w->s, xk); if (y->ps & (PS_ALLOC | PS_FREED)) { if (!y->id) y->id = ++X->nid; x->id = y->id; x->ps = y->ps; x->fl |= y->fl & (XF_FILE | XF_NEW | XF_NEWARR | XF_CHECKED | XF_ESC); x->aline = y->aline; x->fline = y->fline; if (strchr(xk, '.') || !(x->fl & XF_DECL)) { x->fl |= XF_ESC; y->fl |= XF_ESC; } } x->ub = y->ub; if (y->buf >= 0 && !(x->fl & XF_ARR)) { x->buf = y->buf; } } return; }
    if (TT(ra)->t != T_ID) return;
    int o = ra; while (o < rb && (TT(o)->t == T_ID || t_op(w, o, O2(':', ':')) || t_op(w, o, O2('-', '>')) || t_op(w, o, O1('.')))) o++;
    if (t_is(w, ra, "new")) { x->ps = PS_ALLOC; x->id = ++X->nid; x->fl |= XF_NEW; for (int i = ra; i < rb; i = t_skip(w, i, rb)) if (t_op(w, i, O1('['))) { x->fl |= XF_NEWARR; const long n = c_int(w, i + 1, t_close(w, i, rb)); const long el = c_tysize(w, ra + 1, i); if (n >= 0 && el > 0) { x->buf = n * el; x->el = el; } } return; }
    if (o >= rb || !t_op(w, o, O1('(')) || o != ra + 1 || t_close(w, o, rb) != rb - 1) return;
    SxArgs A; w_args(w, o + 1, rb - 1, &A); const char *fn = sx_in(TT(ra)->s, TT(ra)->n);
    if (!(x->fl & XF_ARR)) x->buf = -1;
    if (sx_inl("malloc calloc realloc strdup strndup xmalloc aligned_alloc reallocarray", fn)) {
        x->ps = PS_ALLOC | PS_NULL; x->id = ++X->nid; if (fn[0] == 'x') x->ps = PS_ALLOC;
        const int si = !strcmp(fn, "realloc") ? 1 : 0; long n = -1;
        if (!strcmp(fn, "calloc") && A.n == 2) { const long p = c_int(w, A.a[0], A.b[0]), q = c_int(w, A.a[1], A.b[1]); if (p >= 0 && q >= 0) n = p * q; } else if (strncmp(fn, "str", 3) && A.n > si) n = c_int(w, A.a[si], A.b[si]);
        if (n >= 0) { x->buf = n; if (!x->el) x->el = 1; }
        if (!strcmp(fn, "malloc") && A.n == 1 && A.b[0] - A.a[0] == 4 && t_is(w, A.a[0], "strlen")) x->lenof = w_chainof(w, A.a[0] + 2, A.a[0] + 3);
        if (!strcmp(fn, "malloc") && A.n == 1 && t_is(w, A.a[0], "sizeof")) { const char *p = w_chainof(w, A.a[0] + 1 + t_op(w, A.a[0] + 1, O1('(')), A.b[0] - t_op(w, A.b[0] - 1, O1(')'))); if (p == xk && !t_op(w, A.a[0] + 1, O1('*')) && !t_op(w, A.a[0] + 2, O1('*')) && (x->fl & XF_PTR)) sx_mem_rep(w, SR_SIZEP, line, -1, 2, sx_note("the allocation has the size of the pointer `%.60s`, not of what it points to", xk), 0, NULL); }
        if (!strcmp(fn, "realloc") && A.n && w_chainof(w, A.a[0], A.b[0]) == xk) x->ps = PS_ALLOC;
        return; }
    if (sx_inl("fopen fdopen popen opendir tmpfile", fn)) { x->ps = PS_ALLOC | PS_NULL; x->id = ++X->nid; x->fl |= XF_FILE; return; }
    if (sx_inl("read recv fread recvfrom", fn) && A.n >= 3) { const int s = !strcmp(fn, "fread") ? 2 : 2; long n = c_int(w, A.a[s], A.b[s]); if (!strcmp(fn, "fread")) { const long el = c_int(w, A.a[1], A.b[1]); if (el != 1) n = -1; } if (n >= 0) x->ub = n; x->v = v_none(); return; }
    const int gi = w_resolve(w, fn, A.n); if (gi >= 0 && X->fn[gi].retalloc) { x->ps = PS_ALLOC | PS_NULL; x->id = ++X->nid; if (X->fn[gi].retalloc == 2) x->fl |= XF_FILE; else x->fl |= XF_CHECKED; }
}
static void sx_mem_freeid(SxW *w, const char *k, int line) {
    SxVar *x = s_get(&w->s, k); const int id = x->id; x->ps = PS_FREED; x->fline = line; if (id) for (int i = 0; i < w->s.n; i++) if (w->s.v[i].id == id) { w->s.v[i].ps = PS_FREED; w->s.v[i].fline = line; }
    s_dropsub(&w->s, k);
}
static int sx_mem_free(SxW *w, const char *nm, const char *k, int line) {
    if (!k) return 1;
    SxVar *x = s_find(&w->s, k);
    if (x && x->ps == PS_FREED) { sx_mem_rep(w, SR_DFREE, line, -1, 2, sx_note("`%.80s` was already freed", k), x->fline, "freed here the first time"); return 1; }
    if (x && (x->ps & PS_ALLOC) && !(x->ps & PS_OTHER) && !(x->fl & XF_FILE)) { const int isnew = (x->fl & XF_NEW) != 0, d = nm[0] == 'd';
        if (isnew != d || (d && ((x->fl & XF_NEWARR) != 0) != (nm[strlen(nm) - 1] == ']'))) sx_mem_rep(w, SR_MISM, line, -1, 2, sx_note("`%.60s` was allocated with %s and is released with %s", k, isnew ? (x->fl & XF_NEWARR ? "new[]" : "new") : "malloc", nm), x->aline, "allocated here"); }
    if (x && x->ps == PS_NULL) return 1;
    sx_mem_freeid(w, k, line); return 1;
}
static const char g_sx_noesc[] = "strlen strcmp strncmp strcpy strncpy strcat strncat memcpy memmove memset memcmp printf fprintf sprintf snprintf vsnprintf fwrite fread fgets fputs fputc fgetc getc puts atoi atol strtol strtod sscanf fscanf fseek ftell feof ferror fflush rewind qsort read write send recv strcasecmp strncasecmp isspace isalpha getline perror assert fileno strspn strcspn bzero getdelim";
static int sx_mem_call(SxW *w, const char *nm, SxArgs *A, int line, SxVal *rv) {      /* 1 = o resultado (rv) ja e conhecido */
    *rv = v_none();
    if (sx_inl("free delete delete[] cfree", nm)) return A->n ? sx_mem_free(w, nm, A->ch[0] && !t_op(w, A->a[0], O1('&')) && !t_op(w, A->a[0], O1('*')) ? A->ch[0] : NULL, line) : 1;
    if (sx_inl("fclose pclose closedir", nm) && A->n && A->ch[0]) { SxVar *x = s_find(&w->s, A->ch[0]); if (x && x->ps == PS_FREED) sx_mem_rep(w, SR_DFREE, line, -1, 2, sx_note("`%.80s` was already closed", A->ch[0]), x->fline, "closed here the first time"); else { sx_mem_freeid(w, A->ch[0], line); } return 1; }
    const int gi = w_resolve(w, nm, A->n); const int known = sx_inl(g_sx_noesc, nm); const int realoc = !strcmp(nm, "realloc") || !strcmp(nm, "reallocarray");
    for (int i = 0; i < A->n; i++) { const char *k = A->ch[i]; if (!k || t_op(w, A->a[i], O1('&')) || t_op(w, A->a[i], O1('*'))) { if (k && t_op(w, A->a[i], O1('&'))) { SxVar *x = s_find(&w->s, k); if (x && !(x->fl & XF_ARR)) { x->ps = PS_OTHER; x->ub = -1; x->fl |= XF_ESC; } } continue; }
        SxVar *x = s_find(&w->s, k); if (!x) { if (gi >= 0 && i < SX_NP && X->fn[gi].frees[i]) sx_mem_freeid(w, k, line); continue; }
        if (x->ps == PS_FREED && !(gi >= 0 && i < SX_NP && X->fn[gi].frees[i])) { if (nm[0] >= 'A' && nm[0] <= 'Z' && nm[1] >= 'A' && nm[1] <= 'Z') { x->ps = PS_OTHER; continue; } sx_mem_rep(w, SR_UAF, line, -1, 2, sx_note("`%.60s` is passed to `%.60s` after it was %s", k, nm, x->fl & XF_FILE ? "closed" : "freed"), x->fline, sx_note("`%.60s` is freed here", k)); x->ps = PS_OTHER; continue; }
        if (realoc && i == 0) { x->ps = PS_OTHER; x->fl |= XF_ESC; continue; }
        if (gi >= 0 && i < SX_NP) { const SxFn *F = &X->fn[gi]; if (F->frees[i]) { if (x->ps == PS_FREED) { sx_mem_rep(w, SR_DFREE, line, -1, 2, sx_note("`%.60s` was already freed, and `%.60s` frees it again", k, nm), x->fline, "freed here the first time"); } else sx_mem_freeid(w, k, line); continue; } if (F->esc[i]) x->fl |= XF_ESC; if (F->deref[i] && x->ps == PS_NULL && (x->fl & XF_CHECKED)) sx_mem_touch(w, k, line, "read"); continue; }
        if (!known) { x->fl |= XF_ESC; if (nm[0] >= 'A' && nm[0] <= 'Z' && nm[1] >= 'A' && nm[1] <= 'Z') x->ps = PS_OTHER; }
        else if (sx_inl("strlen strcpy strcmp memcpy strcat", nm) && (x->ps == PS_NULL || (x->ps & PS_ALLOC))) sx_mem_touch(w, k, line, "read"); }
    #define AI(i) A->a[i], A->b[i]
    /* formato */
    static const struct { const char *n; int f; } FM[] = {{"printf vprintf wprintf", 0}, {"fprintf sprintf syslog vfprintf vsprintf dprintf asprintf", 1}, {"snprintf vsnprintf", 2}};
    for (int z = 0; z < 3; z++) if (sx_inl(FM[z].n, nm)) { const int f = FM[z].f; if (A->n > f && !(A->v[f].fl & VF_CONST)) { if (v_dirty(&A->v[f], TC_FMT)) w_hit(w, SR_FMT, TC_FMT, A->v[f], A->a[f], sx_note("it is the format of `%s`", nm), -1, 2); if (!(A->v[f].cls & TC_FMT) && A->n == f + 1 && nm[0] != 'v' && !v_dirty(&A->v[f], TC_FMT) && A->ch[f] && s_find(&w->s, A->ch[f]) && (s_find(&w->s, A->ch[f])->fl & XF_DECL)) sx_mem_rep(w, SR_FMT, line, SV_MED, 1, sx_note("`%s` gets `%.60s` as the format, with no arguments", nm, A->ch[f]), 0, NULL); } }
    /* copias */
    const char *dk = NULL; long d = A->n ? c_bufof(w, AI(0), &dk) : -1;
    if (!strcmp(nm, "gets")) { sx_mem_rep(w, SR_OVF, line, -1, 2, "`gets` cannot limit how much it writes", 0, NULL); return 0; }
    if (sx_inl("strcpy strcat stpcpy", nm) && A->n == 2) {
        const SxTok *s = TT(A->a[1]); SxVar *y = A->ch[1] ? s_find(&w->s, A->ch[1]) : NULL; if (!y && A->ch[1] && w->fnx >= 0) y = s_find(&w->f->gs, A->ch[1]); SxVar *x = dk ? s_find(&w->s, dk) : NULL;
        if (A->b[1] == A->a[1] + 1 && s->t == T_STR) { long n = 1; for (uint32_t i = 0; i < s->n; i++, n++) if (s->s[i] == '\\') i++; if (d >= 0 && n > d) sx_mem_rep(w, SR_OVF, line, -1, 2, sx_note("%ld bytes are copied to `%.60s`, which has %ld", n, dk, d), 0, NULL); }
        else if (x && x->lenof && x->lenof == A->ch[1] && !strcmp(nm, "strcpy")) sx_mem_rep(w, SR_OFF1, line, -1, 2, sx_note("`%.40s` was allocated with strlen(%.40s), without room for the terminator", dk, x->lenof), x->aline, "allocated here");
        else if (d >= 0 && y && (y->fl & XF_ARR) && y->buf >= 0 && y->buf <= d && !strcmp(nm, "strcpy")) {}
        else if (d >= 0 || (dk && x && (x->fl & XF_ARR))) { if (v_dirty(&A->v[1], TC_MEM)) w_hit(w, SR_OVF, TC_MEM, A->v[1], A->a[1], d >= 0 ? sx_note("`%s` copies it to `%.60s`, which has %ld bytes, without a limit", nm, dk, d) : sx_note("`%s` copies it to `%.60s` without a limit", nm, dk), -1, 2); }
        if (x) { x->v = v_union(x->v, A->v[1]); if (!(A->v[1].fl & VF_CONST)) x->v.fl &= (uint8_t)~VF_CONST; }
        return 0; }
    if (sx_inl("sprintf vsprintf", nm) && A->n >= 2) { const SxTok *f = TT(A->a[1]);
        if (d >= 0 && f->t == T_STR) { long n = 1; int arg = 2, unk = 0; for (uint32_t i = 0; i < f->n; i++) { if (f->s[i] == '\\') { i++; n++; continue; } if (f->s[i] != '%') { n++; continue; } i++; if (i < f->n && f->s[i] == '%') { n++; continue; } int prec = 0; while (i < f->n && strchr("0123456789.-+ #lhzj*", f->s[i])) { if (f->s[i] == '.') prec = 1; i++; }
                if (i < f->n && f->s[i] == 's' && !prec) { if (arg < A->n) { const SxVal v = A->v[arg]; if (v_dirty(&v, TC_MEM)) w_hit(w, SR_OVF, TC_MEM, v, A->a[arg], sx_note("`%s` writes it to `%.60s`, which has %ld bytes, without a limit", nm, dk, d), -1, 2); const SxTok *q = TT(A->a[arg]); if (q->t == T_STR) n += q->n; else unk = 1; } } else n++; arg++; }
            (void)unk; if (n > d) sx_mem_rep(w, SR_OVF, line, -1, 2, sx_note("at least %ld bytes are written to `%.60s`, which has %ld", n, dk, d), 0, NULL); }
        SxVar *x = dk ? s_find(&w->s, dk) : NULL; if (x) { SxVal u = v_const(); for (int i = 1; i < A->n; i++) u = v_union(u, A->v[i]); x->v = u; }
        return 0; }
    if (sx_inl("scanf fscanf sscanf", nm)) { const int fi = !strcmp(nm, "scanf") ? 0 : 1; if (A->n > fi && TT(A->a[fi])->t == T_STR) { const SxTok *f = TT(A->a[fi]); int arg = fi + 1; for (uint32_t i = 0; i < f->n; i++) { if (f->s[i] != '%') continue; i++; if (i < f->n && (f->s[i] == '%')) continue; if (i < f->n && f->s[i] == '*') { while (i < f->n && !isalpha((unsigned char)f->s[i])) i++; continue; } long wd = 0; while (i < f->n && isdigit((unsigned char)f->s[i])) wd = wd * 10 + f->s[i++] - '0'; if (i < f->n && f->s[i] == 'm') { arg++; continue; }
                if (i < f->n && (f->s[i] == 's' || f->s[i] == '[')) { if (arg < A->n) { const char *q = NULL; const long bs = c_bufof(w, AI(arg), &q); if (!wd && (fi == 0 || !strcmp(nm, "fscanf") || v_dirty(&A->v[1 - 1], TC_MEM))) sx_mem_rep(w, SR_OVF, line, -1, 2, sx_note("%%s without a width can write past `%.60s`", q ? q : "the buffer"), 0, NULL); else if (wd && bs >= 0 && wd >= bs) sx_mem_rep(w, SR_OFF1, line, -1, 2, sx_note("%%%lds needs %ld bytes and `%.60s` has %ld", wd, wd + 1, q ? q : "?", bs), 0, NULL); } if (f->s[i] == '[') while (i < f->n && f->s[i] != ']') i++; }
                arg++; } } 
        return 0; }
    static const struct { const char *n; int len, mul; } CP[] = {{"memcpy memmove strncpy memset bcopy strlcpy", 2, -1}, {"read recv recvfrom SSL_read", 2, -1}, {"fgets", 1, -1}, {"snprintf vsnprintf", 1, -1}, {"fread", 1, 2}, {"strncat", 2, -1}};
    for (int z = 0; z < 6; z++) if (sx_inl(CP[z].n, nm) && A->n > CP[z].len) {
        const int li = CP[z].len, di = z == 1 ? 1 : 0; const char *k = NULL; const long bs = c_bufof(w, AI(di), &k); long n = c_int(w, AI(li)); if (CP[z].mul >= 0) { const long m = A->n > 2 ? c_int(w, AI(CP[z].mul)) : -1; n = n >= 0 && m >= 0 ? n * m : -1; }
        if (n < 0 && CP[z].mul < 0) { const long u = c_ub(w, AI(li)); if (u >= 0 && bs >= 0 && u > bs) n = u; }
        if (bs >= 0 && n >= 0 && n > bs) sx_mem_rep(w, SR_OVF, line, -1, 2, sx_note("`%s` can write %ld bytes to `%.60s`, which has %ld", nm, n, k, bs), 0, NULL);
        else if (z == 5 && bs > 0 && n == bs) sx_mem_rep(w, SR_OFF1, line, SV_MED, 2, sx_note("the limit of strncat is what still fits, not the size of `%.60s`", k), 0, NULL);
        /* sizeof(ponteiro) como tamanho */
        if ((z == 0 || z == 2 || z == 3) && t_is(w, A->a[li], "sizeof") && k) { const int p = t_op(w, A->a[li] + 1, O1('(')); const char *q = w_chainof(w, A->a[li] + 1 + p, A->b[li] - p); SxVar *x = q ? s_find(&w->s, q) : NULL; if (q && !t_op(w, A->a[li] + 1 + p, O1('*')) && x && ((x->fl & XF_PTR) || ((x->fl & XF_PARAM) && (x->fl & XF_ARR))) && (q == k || (A->n > 1 && q == A->ch[1])) && x->el != 8) sx_mem_rep(w, SR_SIZEP, line, -1, 2, sx_note("sizeof(%.60s) is the size of the pointer (8), not of the data", q), 0, NULL); }
        if (n < 0 && li < A->n) { SxVal v = A->v[li]; if (CP[z].mul >= 0) v = v_union(v, A->v[CP[z].mul]);
            /* memcpy(d, s, strlen(s)) com s de fora */
            if (z == 0 && !v_dirty(&v, TC_MEM) && bs >= 0) for (int j = A->a[li]; j + 2 < A->b[li]; j++) if (t_is(w, j, "strlen")) { const char *q = w_chainof(w, j + 2, t_close(w, j + 1, A->b[li])); SxVar *y = q ? s_find(&w->s, q) : NULL; if (y && !((y->fl & XF_ARR) && y->buf >= 0 && y->buf <= bs)) v = y->v; }
            if (v_dirty(&v, TC_MEM) && (z < 2 || z == 4 || z == 5) && !(v.fl & VF_STR && z != 0) && strcmp(nm, "memset")) { SxVar *x = k ? s_find(&w->s, k) : NULL; int samelen = 0; if (x && !(x->fl & XF_ARR) && bs < 0) samelen = 1;      /* vetor alocado: o tamanho pode ser o mesmo */
                if (!samelen) w_hit(w, SR_OVFN, TC_MEM, v, A->a[li], bs >= 0 ? sx_note("it is the length of `%s` into `%.60s`, which has %ld bytes", nm, k, bs) : sx_note("it is the length of `%s`", nm), -1, bs >= 0 ? 2 : 0); } } }
    if (sx_inl("malloc alloca realloc", nm)) { const int i = !strcmp(nm, "realloc"); if (A->n > i && v_dirty(&A->v[i], TC_MEM) && t_find(w, A->a[i], A->b[i], O1('*')) > 0) w_hit(w, SR_INTO, TC_MEM, A->v[i], A->a[i], sx_note("it is multiplied in the size given to `%s`", nm), -1, 2); }
    if (sx_inl("memcpy memmove strncpy stpncpy strlcpy", nm) && A->n > 1 && A->ch[0]) { SxVar *x = s_find(&w->s, A->ch[0]); if (x) { SxVal u = A->v[1]; x->v = v_union(x->v, u); x->v = v_mask(x->v, nm[0] == 's' ? (uint16_t)~TC_MEM : TC_ALL); } }
    if (sx_inl("snprintf vsnprintf asprintf", nm) && A->ch[0]) { SxVar *x = s_get(&w->s, A->ch[0]); SxVal u = v_const(); int nq = 0; for (int i = 2; i < A->n; i++) u = nq++ ? v_union(u, A->v[i]) : A->v[i]; x->v = v_mask(u, (uint16_t)~TC_MEM); if (u.fl & VF_CONST) x->v.fl |= VF_CONST; }
    if (sx_inl("strlen", nm) && A->n) { SxVal v = A->v[0]; if (v_dirty(&v, TC_MEM)) { v = v_mask(v, TC_MEM); v.fl &= (uint8_t)~VF_STR; if (A->ch[0]) { SxVar *y = s_find(&w->s, A->ch[0]); if (y && (y->fl & XF_ARR)) v = v_none(); } *rv = v; return 1; } }
    if (known && !sx_inl("atoi atol strtol", nm)) return 1;
    #undef AI
    return 0;
}
static void sx_mem_exit(SxW *w, int line, const char *retk) {      /* fim de um caminho: resumo dos parametros e vazamentos */
    SxFn *F = w->fn; if (w->fnx < 0) return;
    w->nx++;
    for (int k = 0; k < F->np && k < SX_NP; k++) { if (!F->pn[k]) continue; const SxVar *x = s_find(&w->s, F->pn[k]); if (!x) continue;
        if ((x->ps & PS_FREED) && !(x->ps & (PS_OTHER | PS_ALLOC))) w->xfree[k]++; else if (x->ps == PS_NULL) w->xclean[k]++;
        if (x->fl & XF_ESC) F->esc[k] = 1; }
    if (!sx_c(w->L) || !strcmp(F->name, "main")) return;
    for (int i = 0; i < w->s.n; i++) { SxVar *x = &w->s.v[i]; if (!(x->fl & XF_DECL) || (x->fl & (XF_ESC | XF_STATIC | XF_PARAM | XF_ARR)) || !(x->ps & PS_ALLOC) || (x->ps & (PS_FREED | PS_OTHER)) || strchr(x->k, '.') || x->k == retk) continue;
        int other = 0; for (int j = 0; j < w->s.n; j++) if (j != i && x->id && w->s.v[j].id == x->id && ((w->s.v[j].fl & XF_ESC) || !(w->s.v[j].fl & XF_DECL) || (w->s.v[j].ps & (PS_FREED | PS_OTHER)) || j < i)) other = 1;
        if (other) continue;
        sx_mem_rep(w, SR_LEAK, line, x->fl & XF_FILE ? SV_LOW : SV_LOW, x->fl & XF_NEW ? 0 : 1, sx_note("`%.60s` is not %s before this exit", x->k, x->fl & XF_FILE ? "closed" : "freed"), x->aline, "acquired here"); }
}
/* declaracao em C/C++: tipo nome[=...][, ...]; devolve onde continua, ou i se nao for */
static int w_decl(SxW *w, int i, int e) {
    if (!sx_c(w->L)) return i;
    int k = i, fl = 0, ty0 = i, seen = 0; const int line = t_ln(w, i);
    while (k < e && t_in(w, k, "const static volatile register extern inline constexpr thread_local _Thread_local __thread _Atomic unsigned signed long short struct union enum typename mutable")) { if (t_is(w, k, "static")) fl |= XF_STATIC; if (t_in(w, k, "_Atomic thread_local _Thread_local __thread const constexpr volatile")) fl |= t_is(w, k, "volatile") || t_in(w, k, "const constexpr") ? 0 : XF_ATOMIC; if (t_in(w, k, "unsigned signed long short")) seen = 1; k++; if (t_op(w, k, O1('(')) && t_is(w, k - 1, "_Atomic")) k = t_close(w, k, e) + 1; }
    if (k < e && TT(k)->t == T_ID && !(seen && (t_op(w, k + 1, O1('=')) || t_op(w, k + 1, O1(';')) || t_op(w, k + 1, O1('[')) || t_op(w, k + 1, O1(','))))) {
        if (!seen || t_in(w, k, "int char long double short")) { k++; while (t_in(w, k, "int long char double unsigned")) k++; }
        while (k + 1 < e && t_op(w, k, O2(':', ':')) && TT(k + 1)->t == T_ID) k += 2;
        if (w->L == CL_CPP && t_op(w, k, O1('<'))) { int d = 0, z = k; for (; z < e && z < k + 40; z++) { if (t_op(w, z, O1('<'))) d++; else if (t_op(w, z, O1('>'))) { if (!--d) break; } else if (t_op(w, z, O1(';')) || t_op(w, z, O1('{'))) return i; } if (d || z >= e) return i; k = z + 1; while (k + 1 < e && t_op(w, k, O2(':', ':'))) k += 2; } }
    if (k == i || k >= e) return i;
    while (t_is(w, k, "const")) k++;
    const int ty1 = k; int p = k; while (t_op(w, p, O1('*')) || t_op(w, p, O1('&')) || t_op(w, p, O2('&', '&')) || t_in(w, p, "const restrict __restrict volatile")) p++;
    if (p >= e || TT(p)->t != T_ID || (p == i)) return i;
    { const SxTok *n = TT(p + 1); if (p + 1 < e && !(n->t == T_P && (n->op == O1('=') || n->op == O1('[') || n->op == O1(';') || n->op == O1(',') || n->op == O1('(') || n->op == O1('{') || n->op == O1(')') || n->op == O1(':')))) return i; }
    if (t_op(w, p + 1, O1('(')) && w->L == CL_C) { const int c = t_close(w, p + 1, e); if (t_op(w, c + 1, O1('{'))) { return i; } const int z = s_end(w, p, e); return p > ty0 + 0 && ty1 > i ? z + 1 : i; }
    if (t_op(w, p + 1, O1('(')) && t_op(w, t_close(w, p + 1, e) + 1, O1('{'))) return i;
    const long el = c_tysize(w, ty0, ty1); const int end = s_end(w, k, e); int mutexty = 0, guard = 0; for (int z = ty0; z < ty1; z++) { if (TT(z)->t == T_ID && (sx_cistr(TT(z)->s, TT(z)->n, "mutex") || sx_cistr(TT(z)->s, TT(z)->n, "atomic") || sx_cistr(TT(z)->s, TT(z)->n, "cond"))) mutexty = 1; if (t_in(w, z, "lock_guard unique_lock scoped_lock shared_lock")) guard = 1; }
    for (int s = k; s < end;) { int q = s; while (q < end && !t_op(w, q, O1(','))) q = t_skip(w, q, end);
        int st = 0, n = s; while (n < q && TT(n)->t == T_P && !t_op(w, n, O1('('))) { if (t_op(w, n, O1('*'))) st++; n++; } while (n < q && t_in(w, n, "const restrict __restrict volatile")) n++; while (n < q && t_op(w, n, O1('*'))) { st++; n++; }
        if (n < q && TT(n)->t == T_ID) { const char *nm = sx_in(TT(n)->s, TT(n)->n); long cnt = 1; int arr = 0, z = n + 1; long inner = 1; while (t_op(w, z, O1('[')) && z < q) { const int c = t_close(w, z, q); if (c > z + 1) (void)0; const long d = c_int(w, z + 1, c); if (!arr) cnt = c == z + 1 ? -2 : d; else inner = d < 0 || inner < 0 ? -1 : inner * d; arr = 1; if (d < 0 && c > z + 1) fl |= 0; z = c + 1; }
            const int asg = t_op(w, z, O1('=')) ? z + 1 : -1; SxVal v = v_none(); 
            if (guard && t_op(w, z, O1('('))) { SxArgs A = {0}; SxNm N = {0}; N.lock = 1; const int c = t_close(w, z, q); const int nl = w->s.nlk; int c1 = z + 1; while (c1 < c && !t_op(w, c1, O1(','))) c1++; const char *lk = w_chainof(w, z + 1, c1); if (lk) { sx_conc_call(w, &N, "lock_guard", lk, &A, line); if (w->s.nlk > nl) w->s.lkl[w->s.nlk - 1] = -line; } s = q + 1; continue; }
            if (asg > 0) v = w_expr(w, asg, q); else if (t_op(w, z, O1('(')) && z < q) v = w_expr(w, z + 1, t_close(w, z, q)); else if (t_op(w, z, O1('{')) && z < q) v = w_expr(w, z + 1, t_close(w, z, q));
            if (w->s.dead) return end + 1;
            s_dropsub(&w->s, nm); SxVar *x = s_get(&w->s, nm); const SxVar keep = {.k = nm, .ps = PS_OTHER, .buf = -1, .ub = -1}; *x = keep; x->fl = XF_DECL | (fl & (XF_STATIC | XF_ATOMIC)) | (mutexty ? XF_ATOMIC : 0) | (st ? XF_PTR : 0); x->depth = w->depth; x->aline = t_ln(w, n); x->el = arr ? (st ? 8 : el > 0 && inner > 0 ? el * inner : 0) : st > 1 ? 8 : el > 0 ? el : 0;
            if (arr) { x->fl |= XF_ARR; if (cnt == -2 && asg > 0 && TT(asg)->t == T_STR) { long m = 1; for (uint32_t y = 0; y < TT(asg)->n; y++, m++) if (TT(asg)->s[y] == '\\') y++; cnt = m; if (!x->el) x->el = 1; } x->buf = cnt >= 0 && x->el > 0 ? cnt * x->el : -1; x->v = v; if (cnt >= 0 && x->buf >= 0 && asg > 0 && TT(asg)->t == T_STR && q == asg + 1 && x->el == 1) { long m = 0; for (uint32_t y = 0; y < TT(asg)->n; y++, m++) if (TT(asg)->s[y] == '\\') y++; if (m > x->buf) sx_mem_rep(w, SR_OVF, line, -1, 1, sx_note("the text has %ld characters and `%.60s` has %ld", m, nm, x->buf), 0, NULL); } }
            else { const int f0 = x->fl; if (v.cls) v.tr = sx_trace(v.tr, w->fi, line, sx_note("stored in `%.80s`", nm)); if (st == 0 && el > 0 && el != 1 && (v.fl & VF_STR)) v.fl &= (uint8_t)~VF_STR; x->v = v; if (asg > 0) { sx_mem_set(w, x, v, asg, q, line); x = s_find(&w->s, nm); x->fl |= f0; x->fl &= ~XF_REASSIGNED; } } }
        s = q + 1; }
    return end + 1;
}
