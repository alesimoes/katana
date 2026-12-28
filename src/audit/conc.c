/* ---------- audit/conc.c: concorrencia ----------
 * Travas presas em cada ponto (so as certas: na juncao de dois caminhos fica a intersecao), ordem entre pares de travas, escritas em dados do arquivo ou
 * do objeto com as travas do momento, e funcoes que rodam em thread. A corrida so e acusada quando ha prova dos dois lados: outra escrita usa a trava,
 * ou a mesma funcao roda em varias threads e faz leitura-e-escrita sem trava nenhuma. */
static const char *lk_key(SxW *w, const char *k) {      /* nome da trava valido em todo o projeto, ou NULL se for de um objeto qualquer */
    if (!strncmp(k, "self.", 5) || !strncmp(k, "this.", 5)) return w->fn && w->fn->cls ? sx_note("%s.%s", w->fn->cls, k + 5) : NULL;
    char r[120]; snprintf(r, sizeof r, "%.*s", (int)strcspn(k, "."), k); const char *root = sx_ins(r);
    if (w->fnx >= 0 && w->L == CL_GO && w->fn->cls && strchr(k, '.') && w->fn->deco && !strcmp(w->fn->deco, root)) return sx_note("%s.%s", w->fn->cls, strchr(k, '.') + 1);
    if (w->fnx >= 0 && !s_find(&w->s, root)) { if (s_find(&w->f->gs, root)) return k; if (w->fn->cls && !strchr(k, '.') && (w->L == CL_JAVA || w->L == CL_CPP || w->L == CL_CS || w->L == CL_KT)) return sx_note("%s.%s", w->fn->cls, k); return sx_c(w->L) ? k : NULL; }
    return NULL;
}
static void sx_conc_call(SxW *w, const SxNm *N, const char *nm, const char *recv, SxArgs *A, int line) {
    if (N->lock || N->unlock) {
        const char *k = recv ? recv : A->n ? A->ch[0] : NULL; if (!k) return;
        const char *l = strrchr(nm, '.'); if (l && (!strcmp(l, ".lock") || !strcmp(l, ".unlock") || !strcmp(l, ".acquire") || !strcmp(l, ".release")) && !sx_cistr(k, strlen(k), "lock") && !sx_cistr(k, strlen(k), "mutex") && !sx_cistr(k, strlen(k), "mtx") && !(w->L == CL_CPP) && strcmp(strrchr(k, '.') ? strrchr(k, '.') + 1 : k, "mu") && strcmp(k, "m")) return;
        for (int i = 0; i < A->n; i++) if (w->L == CL_PY && (A->kw[i] ? !strcmp(A->kw[i], "blocking") || !strcmp(A->kw[i], "timeout") : t_in(w, A->a[i], "False"))) return;
        int at = -1; for (int i = 0; i < w->s.nlk; i++) if (w->s.lk[i] == k) at = i;
        if (N->unlock) { if (at >= 0) { for (int i = at; i + 1 < w->s.nlk; i++) { w->s.lk[i] = w->s.lk[i + 1]; w->s.lkl[i] = w->s.lkl[i + 1]; } w->s.nlk--; } return; }
        if (at >= 0) { if (!strstr(nm, "rdlock") && !strstr(nm, "RLock") && !sx_cistr(k, strlen(k), "rlock") && !sx_cistr(k, strlen(k), "recursive") && w->L != CL_JAVA && w->L != CL_KT && w->L != CL_CS && w->s.lkl[at] != line && w->s.lkl[at] != -line) sx_mem_rep(w, SR_DLOCK, line, -1, w->L == CL_PY ? 1 : 2, sx_note("`%.60s` is already held", k), abs(w->s.lkl[at]), "taken here"); return; }
        if (X->report) { const char *kb = lk_key(w, k); if (kb) for (int i = 0; i < w->s.nlk; i++) { const char *ka = lk_key(w, w->s.lk[i]); if (ka && ka != kb) { SxPair *p = SX_PUSH(X->lp, X->nlp, X->clp); p->a = ka; p->b = kb; p->file = w->fi; p->line = line; p->fn = w->fnx; } } }
        if (w->fnx >= 0 && w->fn->nacq < 6) { const char *kb = lk_key(w, k); int has = 0; for (int i = 0; i < w->fn->nacq; i++) if (w->fn->acq[i] == kb) has = 1; if (kb && !has) { w->fn->acq[w->fn->nacq++] = kb; X->changed = 1; } }
        if (w->s.nlk < 8) { w->s.lk[w->s.nlk] = k; w->s.lkl[w->s.nlk++] = line; }
        return;
    }
    /* chamada com trava presa: as travas que a funcao toma entram na ordem */
    if (w->s.nlk) { const int gi = w_resolve(w, nm, A->n); if (gi >= 0 && gi != w->fnx) { SxFn *F = &X->fn[gi]; for (int j = 0; j < F->nacq; j++) for (int i = 0; i < w->s.nlk; i++) { const char *ka = lk_key(w, w->s.lk[i]); if (!ka) continue;
            if (ka == F->acq[j]) { if (X->report && !sx_cistr(ka, strlen(ka), "rlock") && !sx_cistr(ka, strlen(ka), "recursive") && (sx_c(w->L) || w->L == CL_GO) && F->file == w->fi) sx_mem_rep(w, SR_DLOCK, line, -1, 1, sx_note("`%.60s` takes `%.60s`, which is already held", nm, ka), abs(w->s.lkl[i]), "taken here"); }
            else if (X->report) { SxPair *p = SX_PUSH(X->lp, X->nlp, X->clp); p->a = ka; p->b = F->acq[j]; p->file = w->fi; p->line = line; p->fn = w->fnx; }
            else if (w->fnx >= 0 && w->fn->nacq < 6) { int has = 0; for (int z = 0; z < w->fn->nacq; z++) if (w->fn->acq[z] == F->acq[j]) has = 1; if (!has) w->fn->acq[w->fn->nacq++] = F->acq[j]; } } } }
    const char *l = strrchr(nm, '.'); l = l ? l + 1 : nm;
    /* quem roda em outra thread */
    int ti = -1; if (!strcmp(nm, "pthread_create") || !strcmp(nm, "thrd_create")) ti = nm[0] == 'p' ? 2 : 1; else if (w->L == CL_CPP && (!strcmp(l, "thread") || !strcmp(l, "jthread") || !strcmp(l, "async"))) ti = 0; else if (w->L == CL_PY && !strcmp(l, "Thread")) { for (int i = 0; i < A->n; i++) if (A->kw[i] && !strcmp(A->kw[i], "target")) ti = i; } else if (w->L == CL_PY && !strcmp(l, "submit")) ti = 0; else if (w->L == CL_PY && !strcmp(l, "start_new_thread")) ti = 0;
    if (ti >= 0 && ti < A->n) { const char *f = A->ch[ti]; if (f) { const char *d = strrchr(f, '.'); SxThr *t = SX_PUSH(X->thr, X->nthr, X->cthr); t->name = d ? sx_ins(d + 1) : f; t->file = w->fi; t->line = line; t->many = w->loop > 0 || w->incl > 0; } }
    if (w->L == CL_CPP && !strcmp(l, "emplace_back") && A->n && A->ch[0] && recv && sx_cistr(recv, strlen(recv), "thread")) { SxThr *t = SX_PUSH(X->thr, X->nthr, X->cthr); t->name = A->ch[0]; t->file = w->fi; t->line = line; t->many = w->loop > 0; }
    if (sx_c(w->L) && !strcmp(nm, "signal") && A->n == 2 && A->ch[1]) { SxThr *t = SX_PUSH(X->sig, X->nsig, X->csig); t->name = A->ch[1]; t->file = w->fi; t->line = line; }
    /* espera por condicao fora de laco */
    if (!w->loop) { int bad = 0; if (!strcmp(nm, "pthread_cond_wait") || !strcmp(nm, "pthread_cond_timedwait") || !strcmp(nm, "cnd_wait")) bad = 1; else if (w->L == CL_CPP && !strcmp(l, "wait") && recv && A->n == 1 && (sx_cistr(recv, strlen(recv), "cv") || sx_cistr(recv, strlen(recv), "cond"))) bad = 1; else if (w->L == CL_PY && !strcmp(l, "wait") && recv && sx_cistr(recv, strlen(recv), "cond")) bad = 1; else if (w->L == CL_JAVA && !strcmp(l, "wait") && (!recv || w->s.nlk) && A->n <= 1) bad = 1;
        if (bad) sx_mem_rep(w, SR_CONDIF, line, -1, 2, sx_note("`%.80s` runs once, not in a loop", nm), 0, NULL); }
    /* conferir o nome e depois abrir */
    if (sx_c(w->L) && sx_inl("access stat lstat", nm) && A->n && A->ch[0]) { SxVar *x = s_get(&w->s, sx_note("%s.?chk", A->ch[0])); x->aline = line; x->ps = PS_ALLOC; }
    if (sx_c(w->L) && sx_inl("open fopen unlink chmod chown rename remove execv", nm) && A->n && A->ch[0]) { SxVar *x = s_find(&w->s, sx_note("%s.?chk", A->ch[0])); if (x && x->aline) sx_mem_rep(w, SR_TOCTOU, line, -1, 1, sx_note("`%.60s` was checked by name and is used by name again in `%s`", A->ch[0], nm), x->aline, "checked here"); }
}
static void sx_conc_access(SxW *w, const char *k, int wr, int rmw, int line) {
    if (!X->report || w->fnx < 0) return;
    const char *key = NULL; char r[120]; snprintf(r, sizeof r, "%.*s", (int)strcspn(k, "."), k); const char *root = sx_ins(r);
    if (!strcmp(root, "self") || !strcmp(root, "this")) { if (!w->fn->cls || !strchr(k, '.') || strchr(strchr(k, '.') + 1, '.')) return; key = sx_note("%s.%s", w->fn->cls, strchr(k, '.') + 1); }
    else { SxVar *x = s_find(&w->s, root); int g = 0; for (int i = 0; i < w->nglob; i++) if (w->glob[i] == root) g = 1;
        if (x && !g) {      /* variavel capturada por uma goroutine */
            if (w->gdepth && x->depth < w->gdepth && w->depth >= w->gdepth && (rmw || (wr && (x->fl & XF_MAP))) && w->gloop && !w->s.nlk && !w->s.ndefer) sx_mem_rep(w, SR_RACE, line, -1, 2, sx_note("several goroutines change `%.60s` without a lock", k), 0, NULL);
            return; }
        if (w->L == CL_PY && wr && !g && !strchr(k, '.')) return;
        SxVar *y = s_find(&w->f->gs, root);
        if (!y) { if (w->fn->cls && (w->L == CL_JAVA || w->L == CL_CPP || w->L == CL_CS)) { if (strchr(k, '.')) return; key = sx_note("%s.%s", w->fn->cls, k); } else return; } else { if (y->fl & XF_ATOMIC) return; key = (y->fl & XF_STATIC) || !sx_c(w->L) ? sx_note("%s:%s", X->f[w->fi].rel, root) : root; } }
    SxAcc *a = SX_PUSH(X->acc, X->nacc, X->cacc); a->k = key; a->fn = w->fnx; a->file = w->fi; a->line = line; a->wr = wr; a->rmw = rmw; a->nlk = 0; for (int i = 0; i < w->s.nlk && i < 6; i++) a->lk[a->nlk++] = w->s.lk[i];
}
static void sx_conc_exit(SxW *w, int line) {      /* line < 0: saida por excecao */
    if (w->fnx < 0 || w->incl) return;
    for (int i = 0; i < w->s.nlk; i++) { if (w->s.lkl[i] < 0) continue; int d = 0; for (int j = 0; j < w->s.ndefer; j++) if (w->s.defer[j] == w->s.lk[i]) d = 1; if (d) continue;
        /* so se a propria funcao solta esta trava em outro caminho: senao e uma funcao que trava de proposito */
        const char *k = w->s.lk[i]; int un = 0; const size_t kl = strlen(k); const char *lc = strrchr(k, '.'); lc = lc ? lc + 1 : k; (void)kl;
        for (int j = w->fn->b0; j < w->fn->b1; j++) if (TT(j)->t == T_ID && (sx_cistr(TT(j)->s, TT(j)->n, "unlock") || t_is(w, j, "release") || t_is(w, j, "LeaveCriticalSection"))) { for (int z = j > w->fn->b0 + 8 ? j - 8 : w->fn->b0; z < j + 10 && z < w->fn->b1; z++) if (t_is(w, z, lc)) un = 1; }
        if (un) sx_mem_rep(w, SR_LOCKL, abs(line), -1, line < 0 ? 1 : 2, sx_note("`%.60s` is still held at this exit", k), w->s.lkl[i], "taken here"); }
}
/* depois do percurso final: ordem das travas, corridas, tratadores de sinal */
static void sx_conc_reach(int fi, int depth) {
    SxFn *F = &X->fn[fi]; if (F->reach || depth > 6) return;
    F->reach = 1; const CoderFile *c = &X->f[F->file].cf;
    for (int r = 0; r < c->nref; r++) if (c->ref[r].from == F->sym && c->ref[r].kind == CR_CALL) { const char *n = sx_ins(c->ref[r].name); for (int h = sx_fnhash(n); X->fnh[h] >= 0; h = (h + 1) & (X->nfnh - 1)) { const SxFn *G = &X->fn[X->fnh[h]]; if (G->name == n && G->file == F->file) sx_conc_reach(X->fnh[h], depth + 1); } }
}
static int sx_acccmp(const void *a, const void *b) { const SxAcc *x = (const SxAcc *)a, *y = (const SxAcc *)b; if (x->k != y->k) return x->k < y->k ? -1 : 1; if (x->file != y->file) return x->file - y->file; return x->line - y->line; }
static void sx_conc_final(void) {
    for (int i = 0; i < X->nlp; i++) for (int j = i + 1; j < X->nlp; j++) if (X->lp[i].a == X->lp[j].b && X->lp[i].b == X->lp[j].a && X->lp[i].fn != X->lp[j].fn) {
        const SxPair *p = &X->lp[i], *q = &X->lp[j]; SxFind *r = sx_report(SR_ORDER, q->file, q->line, -1, 2, sx_note("`%.60s` is taken while `%.60s` is held", q->b, q->a));
        if (r) { sx_steps(r, sx_trace(0, p->file, p->line, sx_note("the other order: `%.60s` while `%.60s` is held", p->b, p->a))); sx_steps(r, sx_trace(0, q->file, q->line, r->what)); } }
    for (int i = 0; i < X->nthr; i++) for (int f = 0; f < X->nfn; f++) if (X->fn[f].name == X->thr[i].name && X->fn[f].file == X->thr[i].file) { sx_conc_reach(f, 0); int m = X->thr[i].many; for (int j = 0; j < X->nthr; j++) if (j != i && X->thr[j].name == X->thr[i].name && X->thr[j].file == X->thr[i].file && X->thr[j].line != X->thr[i].line) m = 1; if (m) X->fn[f].reach = 2; }
    if (X->nacc > 1) qsort(X->acc, (size_t)X->nacc, sizeof *X->acc, sx_acccmp);
    for (int i = 0; i < X->nacc;) { int e = i; while (e < X->nacc && X->acc[e].k == X->acc[i].k) e++;
        const char *lk = NULL; int nl = 0, nu = 0, ex = -1; for (int j = i; j < e; j++) { SxAcc *a = &X->acc[j]; const SxFn *F = &X->fn[a->fn]; if (F->isctor) continue;
            for (int z = 0; z < F->nclk && a->nlk < 6; z++) a->lk[a->nlk++] = F->clk[z];
            if (a->wr && a->nlk) { lk = a->lk[0]; nl++; ex = j; } else if (a->wr) nu++; }
        if (nl && nu) for (int j = i; j < e; j++) { const SxAcc *a = &X->acc[j]; const SxFn *F = &X->fn[a->fn]; if (F->isctor || !a->wr || a->nlk || a->fn == X->acc[ex].fn) continue; int th = F->reach; for (int z = i; z < e; z++) if (X->fn[X->acc[z].fn].reach) th = 1; const int obj = strchr(a->k, '.') && !strchr(a->k, ':');
                if (!th && !obj) continue;
                if (sx_cistr(F->name, strlen(F->name), "init") || !strcmp(F->name, "main") || sx_cistr(F->name, strlen(F->name), "unlocked") || sx_cistr(F->name, strlen(F->name), "locked")) continue;
                SxFind *r = sx_report(SR_RACE, a->file, a->line, -1, th ? 2 : 1, sx_note("`%.60s` is written here without `%.60s`", strrchr(a->k, ':') ? strrchr(a->k, ':') + 1 : a->k, lk)); if (r) { sx_steps(r, sx_trace(0, X->acc[ex].file, X->acc[ex].line, sx_note("written here holding `%.60s`", lk))); sx_steps(r, sx_trace(0, a->file, a->line, r->what)); } }
        if (!nl) for (int j = i; j < e; j++) { const SxAcc *a = &X->acc[j]; if (a->rmw && !a->nlk && X->fn[a->fn].reach == 2) { SxFind *r = sx_report(SR_RACE, a->file, a->line, -1, 2, sx_note("`%.60s` is changed by several threads without a lock", strrchr(a->k, ':') ? strrchr(a->k, ':') + 1 : a->k)); if (r) sx_steps(r, sx_trace(0, a->file, a->line, r->what)); } }
        i = e; }
    for (int i = 0; i < X->nsig; i++) for (int f = 0; f < X->nfn; f++) if (X->fn[f].name == X->sig[i].name && X->fn[f].file == X->sig[i].file) { const CoderFile *c = &X->f[X->fn[f].file].cf;
        for (int r = 0; r < c->nref; r++) if (c->ref[r].from == X->fn[f].sym && c->ref[r].kind == CR_CALL && sx_inl("printf fprintf malloc free calloc realloc syslog exit pthread_mutex_lock fopen fclose puts snprintf sprintf", c->ref[r].name)) { SxFind *q = sx_report(SR_SIGN, X->fn[f].file, c->ref[r].line, -1, 2, sx_note("`%s` runs inside the signal handler `%.60s`", c->ref[r].name, X->fn[f].name)); if (q) { sx_steps(q, sx_trace(0, X->sig[i].file, X->sig[i].line, "the handler is installed here")); sx_steps(q, sx_trace(0, q->file, q->line, q->what)); } } }
}
