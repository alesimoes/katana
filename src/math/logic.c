/* ---------- math/logic.c: logica proposicional e SAT ----------
 * Resolvedor CDCL (dois literais vigiados, aprendizado pelo primeiro UIP, atividade de variaveis com heap, salvamento de fase,
 * reinicios de Luby). Entrada em DIMACS ou formula (! & | ^ -> <->), que vira CNF por Tseitin. Daqui saem satisfatibilidade com
 * modelo conferido, tautologia (com contraexemplo), equivalencia, tabela verdade e forma minima em soma de produtos
 * (Quine-McCluskey com cobertura exata quando cabe). */

/* ---- CDCL ---- */
typedef struct { int *a; int n, c; } XIv;
static void xiv_push(XIv *v, int x) { if (v->n == v->c) { v->c = v->c ? 2 * v->c : 4; v->a = (int *)xm_realloc(v->a, sizeof(int) * (size_t)v->c); } v->a[v->n++] = x; }
typedef struct {
    int nv;
    XIv lits; XIv cstart, csize;      /* clausulas em vetor unico */
    XIv *watch;                       /* por literal */
    signed char *val; int *level, *reason, *trail, ntrail, qhead;
    XIv lim;                          /* inicio de cada nivel no trail */
    double *act, inc; int *heap, nheap, *hpos; signed char *phase;
    char *seen;
    long long conflicts, decisions, props;
    int unsat;
} XSat;
#define XS_VAR(l) ((l) >> 1)
static int xsat_val(const XSat *S, int l) { const int v = S->val[XS_VAR(l)]; return v < 0 ? -1 : (v ^ (l & 1)); }
static void xh_up(XSat *S, int i) { const int v = S->heap[i]; while (i > 0) { const int p = (i - 1) / 2; if (S->act[S->heap[p]] >= S->act[v]) break; S->heap[i] = S->heap[p]; S->hpos[S->heap[i]] = i; i = p; } S->heap[i] = v; S->hpos[v] = i; }
static void xh_down(XSat *S, int i) { const int v = S->heap[i]; for (;;) { int c = 2 * i + 1; if (c >= S->nheap) break; if (c + 1 < S->nheap && S->act[S->heap[c + 1]] > S->act[S->heap[c]]) c++; if (S->act[S->heap[c]] <= S->act[v]) break; S->heap[i] = S->heap[c]; S->hpos[S->heap[i]] = i; i = c; } S->heap[i] = v; S->hpos[v] = i; }
static void xh_insert(XSat *S, int v) { if (S->hpos[v] >= 0) return; S->heap[S->nheap] = v; S->hpos[v] = S->nheap; S->nheap++; xh_up(S, S->nheap - 1); }
static int xh_pop(XSat *S) { const int v = S->heap[0]; S->hpos[v] = -1; S->nheap--; if (S->nheap) { S->heap[0] = S->heap[S->nheap]; S->hpos[S->heap[0]] = 0; xh_down(S, 0); } return v; }
static void xsat_bump(XSat *S, int v) {
    S->act[v] += S->inc;
    if (S->act[v] > 1e100) { for (int i = 0; i < S->nv; i++) S->act[i] *= 1e-100; S->inc *= 1e-100; }
    if (S->hpos[v] >= 0) xh_up(S, S->hpos[v]);
}
static void xsat_init(XSat *S, int nv) {
    memset(S, 0, sizeof *S); S->nv = nv;
    S->watch = (XIv *)xm_alloc(sizeof(XIv) * (size_t)(2 * nv + 2));
    S->val = (signed char *)xm_alloc((size_t)nv + 1); memset(S->val, -1, (size_t)nv + 1);
    S->level = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1)); S->reason = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1));
    S->trail = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1));
    S->act = (double *)xm_alloc(sizeof(double) * (size_t)(nv + 1)); S->inc = 1;
    S->heap = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1)); S->hpos = (int *)xm_alloc(sizeof(int) * (size_t)(nv + 1));
    S->phase = (signed char *)xm_alloc((size_t)nv + 1); S->seen = (char *)xm_alloc((size_t)nv + 1);
    for (int v = 0; v < nv; v++) { S->hpos[v] = -1; S->reason[v] = -1; xh_insert(S, v); }
}
static void xsat_assign(XSat *S, int l, int reason) { const int v = XS_VAR(l); S->val[v] = (signed char)!(l & 1); S->level[v] = S->lim.n; S->reason[v] = reason; S->trail[S->ntrail++] = l; }
static int *xsat_clause(const XSat *S, int c) { return &S->lits.a[S->cstart.a[c]]; }
/* acrescenta clausula (literais 2v | sinal); devolve indice ou -1 se unitaria/vazia (ja tratada) */
static int xsat_add(XSat *S, const int *l, int n, int learnt) {
    if (!learnt) {
        /* remove repetidos; clausula com l e -l e sempre verdadeira */
        int *t = (int *)xm_alloc(sizeof(int) * (size_t)(n ? n : 1)); int m = 0;
        for (int i = 0; i < n; i++) { int dup = 0; for (int k = 0; k < m; k++) { if (t[k] == l[i]) dup = 1; if (t[k] == (l[i] ^ 1)) { xm_free(t); return -1; } } if (!dup) t[m++] = l[i]; }
        if (m == 0) { S->unsat = 1; xm_free(t); return -1; }
        if (m == 1) { const int v = xsat_val(S, t[0]); if (v == 0) S->unsat = 1; else if (v < 0) xsat_assign(S, t[0], -1); xm_free(t); return -1; }
        l = t; n = m;
    }
    const int c = S->cstart.n;
    xiv_push(&S->cstart, S->lits.n); xiv_push(&S->csize, n);
    for (int i = 0; i < n; i++) xiv_push(&S->lits, l[i]);
    xiv_push(&S->watch[l[0]], c); xiv_push(&S->watch[l[1]], c);
    return c;
}
static int xsat_propagate(XSat *S) {
    while (S->qhead < S->ntrail) {
        const int p = S->trail[S->qhead++], fl = p ^ 1;
        XIv *ws = &S->watch[fl]; int i = 0, j = 0;
        S->props++;
        while (i < ws->n) {
            const int c = ws->a[i++]; int *L = xsat_clause(S, c); const int n = S->csize.a[c];
            if (L[0] == fl) { L[0] = L[1]; L[1] = fl; }
            if (xsat_val(S, L[0]) == 1) { ws->a[j++] = c; continue; }
            int moved = 0;
            for (int k = 2; k < n; k++) if (xsat_val(S, L[k]) != 0) { L[1] = L[k]; L[k] = fl; xiv_push(&S->watch[L[1]], c); moved = 1; break; }
            if (moved) continue;
            ws->a[j++] = c;
            if (xsat_val(S, L[0]) == 0) { while (i < ws->n) ws->a[j++] = ws->a[i++]; ws->n = j; return c; }
            xsat_assign(S, L[0], c);
        }
        ws->n = j;
    }
    return -1;
}
static void xsat_backtrack(XSat *S, int lev) {
    if (S->lim.n <= lev) return;
    for (int i = S->ntrail - 1; i >= S->lim.a[lev]; i--) { const int v = XS_VAR(S->trail[i]); S->phase[v] = S->val[v]; S->val[v] = -1; S->reason[v] = -1; xh_insert(S, v); }
    S->ntrail = S->lim.a[lev]; S->qhead = S->ntrail; S->lim.n = lev;
}
static int xsat_analyze(XSat *S, int confl, XIv *out) {
    out->n = 0; xiv_push(out, -1);
    int pathC = 0, p = -1, idx = S->ntrail - 1, c = confl; const int cur = S->lim.n;
    do {
        int *L = xsat_clause(S, c); const int n = S->csize.a[c];
        for (int k = p < 0 ? 0 : 1; k < n; k++) {
            const int q = L[k], v = XS_VAR(q);
            if (!S->seen[v] && S->level[v] > 0) { S->seen[v] = 1; xsat_bump(S, v); if (S->level[v] >= cur) pathC++; else xiv_push(out, q); }
        }
        while (!S->seen[XS_VAR(S->trail[idx])]) idx--;
        p = S->trail[idx--]; c = S->reason[XS_VAR(p)]; S->seen[XS_VAR(p)] = 0; pathC--;
    } while (pathC > 0);
    out->a[0] = p ^ 1;
    int bl = 0, bi = 1;
    for (int i = 1; i < out->n; i++) { S->seen[XS_VAR(out->a[i])] = 0; if (S->level[XS_VAR(out->a[i])] > bl) { bl = S->level[XS_VAR(out->a[i])]; bi = i; } }
    if (out->n > 1) { const int t = out->a[1]; out->a[1] = out->a[bi]; out->a[bi] = t; }
    return bl;
}
static int xsat_luby(int i) { int k = 1; while ((1 << k) - 1 < i + 1) k++; while ((1 << k) - 1 != i + 1) { i -= (1 << (k - 1)) - 1; k = 1; while ((1 << k) - 1 < i + 1) k++; } return 1 << (k - 1); }
/* 1 SAT, 0 UNSAT */
static int xsat_solve(XSat *S) {
    if (S->unsat) return 0;
    XIv learnt = {0}; int restarts = 0; long long budget = 100LL * xsat_luby(0), since = 0;
    xm_stage("SAT search (CDCL)", "The instance is hard for this solver in the time given; pass a larger time_ms.");
    for (;;) {
        const int confl = xsat_propagate(S);
        if (confl >= 0) {
            S->conflicts++; since++;
            if (S->lim.n == 0) return 0;
            const int bl = xsat_analyze(S, confl, &learnt);
            xsat_backtrack(S, bl);
            if (learnt.n == 1) xsat_assign(S, learnt.a[0], -1);
            else { const int c = xsat_add(S, learnt.a, learnt.n, 1); xsat_assign(S, learnt.a[0], c); }
            S->inc *= 1.0 / 0.95;
            xm_tick();
        } else {
            if (since >= budget) { since = 0; restarts++; budget = 100LL * xsat_luby(restarts); xsat_backtrack(S, 0); continue; }
            int v = -1;
            while (S->nheap) { const int u = xh_pop(S); if (S->val[u] < 0) { v = u; break; } }
            if (v < 0) return 1;
            S->decisions++;
            xiv_push(&S->lim, S->ntrail);
            xsat_assign(S, 2 * v + (S->phase[v] == 1 ? 0 : 1), -1);
        }
    }
}

/* ---- formulas ---- */
enum { XB_VAR, XB_CONST, XB_NOT, XB_AND, XB_OR, XB_XOR, XB_IMP, XB_IFF };
typedef struct XB { int k, v; struct XB *a, *b; } XB;
typedef struct { const char *p; char **names; int nn; } XBP;
static XB *xb_new(int k, XB *a, XB *b) { XB *e = (XB *)xm_alloc(sizeof(XB)); e->k = k; e->a = a; e->b = b; return e; }
static void xbp_ws(XBP *P) { while (isspace((unsigned char)*P->p)) P->p++; }
static XB *xb_iff(XBP *P);
static int xb_var(XBP *P, const char *s, int n) {
    for (int i = 0; i < P->nn; i++) if ((int)strlen(P->names[i]) == n && !strncmp(P->names[i], s, (size_t)n)) return i;
    if (P->nn >= 4096) xm_fail("more than 4096 variables in the formula.");
    P->names = (char **)xm_realloc(P->names, sizeof(char *) * (size_t)(P->nn + 1)); P->names[P->nn] = xm_strndup(s, (size_t)n); return P->nn++;
}
static XB *xb_atom(XBP *P) {
    xbp_ws(P);
    const char c = *P->p;
    if (c == '!' || c == '~' || c == '-') { P->p++; return xb_new(XB_NOT, xb_atom(P), NULL); }
    if (!strncmp(P->p, "not ", 4)) { P->p += 4; return xb_new(XB_NOT, xb_atom(P), NULL); }
    if (c == '(') { P->p++; XB *e = xb_iff(P); xbp_ws(P); if (*P->p != ')') xm_fail("missing ) in the formula near \"%.20s\".", P->p); P->p++; return e; }
    if (isalpha((unsigned char)c) || c == '_' || isdigit((unsigned char)c)) {
        const char *s = P->p; while (isalnum((unsigned char)*P->p) || *P->p == '_' || *P->p == '\'') P->p++;
        const int n = (int)(P->p - s);
        if ((n == 4 && !strncmp(s, "true", 4)) || (n == 1 && *s == '1') || (n == 1 && *s == 'T')) { XB *e = xb_new(XB_CONST, NULL, NULL); e->v = 1; return e; }
        if ((n == 5 && !strncmp(s, "false", 5)) || (n == 1 && *s == '0') || (n == 1 && *s == 'F')) { XB *e = xb_new(XB_CONST, NULL, NULL); e->v = 0; return e; }
        XB *e = xb_new(XB_VAR, NULL, NULL); e->v = xb_var(P, s, n); return e;
    }
    xm_fail("unexpected \"%.20s\" in the formula. Use variables, ! & | ^ -> <-> and parentheses.", P->p);
    return NULL;
}
static int xb_op(XBP *P, const char *const *ops) { xbp_ws(P); for (int i = 0; ops[i]; i++) { const size_t n = strlen(ops[i]); if (!strncmp(P->p, ops[i], n)) { P->p += n; return 1; } } return 0; }
static XB *xb_and(XBP *P) { XB *e = xb_atom(P); static const char *const o[] = {"&&", "&", "*", "and ", "/\\", NULL}; while (xb_op(P, o)) e = xb_new(XB_AND, e, xb_atom(P)); return e; }
static XB *xb_xor(XBP *P) { XB *e = xb_and(P); static const char *const o[] = {"^", "xor ", NULL}; while (xb_op(P, o)) e = xb_new(XB_XOR, e, xb_and(P)); return e; }
static XB *xb_or(XBP *P) { XB *e = xb_xor(P); static const char *const o[] = {"||", "|", "+", "or ", "\\/", NULL}; while (xb_op(P, o)) e = xb_new(XB_OR, e, xb_xor(P)); return e; }
static XB *xb_imp(XBP *P) { XB *e = xb_or(P); static const char *const o[] = {"->", "=>", NULL}; xbp_ws(P); if (!strncmp(P->p, "<->", 3) || !strncmp(P->p, "<=>", 3)) return e; if (xb_op(P, o)) return xb_new(XB_IMP, e, xb_imp(P)); return e; }
static XB *xb_iff(XBP *P) { XB *e = xb_imp(P); static const char *const o[] = {"<->", "<=>", "==", NULL}; while (xb_op(P, o)) e = xb_new(XB_IFF, e, xb_imp(P)); return e; }
static XB *xb_parse(XBP *P, const char *s) { P->p = s; XB *e = xb_iff(P); xbp_ws(P); if (*P->p) xm_fail("unexpected \"%.20s\" at the end of the formula.", P->p); return e; }
static int xb_eval(const XB *e, const int *a) {
    switch (e->k) {
    case XB_VAR: return a[e->v]; case XB_CONST: return e->v; case XB_NOT: return !xb_eval(e->a, a);
    case XB_AND: return xb_eval(e->a, a) && xb_eval(e->b, a); case XB_OR: return xb_eval(e->a, a) || xb_eval(e->b, a);
    case XB_XOR: return xb_eval(e->a, a) != xb_eval(e->b, a); case XB_IMP: return !xb_eval(e->a, a) || xb_eval(e->b, a);
    default: return xb_eval(e->a, a) == xb_eval(e->b, a);
    }
}
/* Tseitin: devolve o literal que representa e; variaveis novas a partir de *nv */
typedef struct { int *l; int n, c; int nv; } XCnf;
static void xcnf_clause(XCnf *F, const int *l, int n) {
    if (F->n + n + 1 > F->c) { F->c = 2 * (F->n + n + 1) + 64; F->l = (int *)xm_realloc(F->l, sizeof(int) * (size_t)F->c); }
    for (int i = 0; i < n; i++) F->l[F->n++] = l[i];
    F->l[F->n++] = -1;      /* separador */
}
static int xb_tseitin(const XB *e, XCnf *F) {
    if (e->k == XB_VAR) return 2 * e->v;
    if (e->k == XB_CONST) { const int t = 2 * F->nv++; int c[1] = {e->v ? t : t ^ 1}; xcnf_clause(F, c, 1); return t; }
    if (e->k == XB_NOT) return xb_tseitin(e->a, F) ^ 1;
    const int a = xb_tseitin(e->a, F), b = xb_tseitin(e->b, F), t = 2 * F->nv++;
    int c[3];
    switch (e->k) {
    case XB_AND: c[0] = t ^ 1; c[1] = a; xcnf_clause(F, c, 2); c[1] = b; xcnf_clause(F, c, 2); c[0] = t; c[1] = a ^ 1; c[2] = b ^ 1; xcnf_clause(F, c, 3); break;
    case XB_OR: c[0] = t; c[1] = a ^ 1; xcnf_clause(F, c, 2); c[1] = b ^ 1; xcnf_clause(F, c, 2); c[0] = t ^ 1; c[1] = a; c[2] = b; xcnf_clause(F, c, 3); break;
    case XB_IMP: c[0] = t; c[1] = a; xcnf_clause(F, c, 2); c[1] = b ^ 1; xcnf_clause(F, c, 2); c[0] = t ^ 1; c[1] = a ^ 1; c[2] = b; xcnf_clause(F, c, 3); break;
    case XB_XOR: case XB_IFF: {
        const int x = e->k == XB_XOR ? t : t ^ 1;      /* x <-> a xor b */
        c[0] = x ^ 1; c[1] = a; c[2] = b; xcnf_clause(F, c, 3); c[1] = a ^ 1; c[2] = b ^ 1; xcnf_clause(F, c, 3);
        c[0] = x; c[1] = a ^ 1; c[2] = b; xcnf_clause(F, c, 3); c[1] = a; c[2] = b ^ 1; xcnf_clause(F, c, 3);
        break;
    }
    }
    return t;
}
/* resolve "f e verdadeira?"; devolve 1 com modelo em a[] (variaveis da formula) */
static int xb_sat(const XB *e, int nvars, int *a, XSat *Sout) {
    XCnf F; memset(&F, 0, sizeof F); F.nv = nvars;
    const int r = xb_tseitin(e, &F); int u[1] = {r}; xcnf_clause(&F, u, 1);
    XSat S; xsat_init(&S, F.nv);
    for (int i = 0, s = 0; i < F.n; i++) if (F.l[i] < 0) { xsat_add(&S, &F.l[s], i - s, 0); s = i + 1; }
    const int ok = xsat_solve(&S);
    if (ok) for (int v = 0; v < nvars; v++) a[v] = S.val[v] == 1;
    if (Sout) *Sout = S;
    return ok;
}
static void xb_put_assign(const XBP *P, const int *a) { for (int i = 0; i < P->nn; i++) xm_p("%s%s=%d", i ? ", " : "", P->names[i], a[i]); }

static void xo_sat(void) {
    const char *f = xa_str("formula", NULL), *cnf = xa_str("cnf", xa_str("dimacs", NULL));
    const long long php = xa_int("pigeonhole", 0);
    XSat S; int nv = 0;
    XmS gen = {0};
    if (php > 0) {
        /* n+1 pombos em n casas: insatisfazivel, dificil para resolucao */
        if (php > 12) xm_fail("pigeonhole n must be <= 12.");
        const int n = (int)php; xs_printf(&gen, "p cnf %d 0\n", (n + 1) * n);
        for (int i = 0; i <= n; i++) { for (int h = 0; h < n; h++) xs_printf(&gen, "%d ", i * n + h + 1); xs_puts(&gen, "0\n"); }
        for (int h = 0; h < n; h++) for (int i = 0; i <= n; i++) for (int k = i + 1; k <= n; k++) xs_printf(&gen, "-%d -%d 0\n", i * n + h + 1, k * n + h + 1);
        cnf = xs_str(&gen);
    }
    if (cnf) {
        /* DIMACS: p cnf V C; clausulas terminadas em 0; linhas c sao comentario */
        const char *p = cnf; int declared = 0;
        XIv all = {0}; int maxv = 0;
        while (*p) {
            while (isspace((unsigned char)*p)) p++;
            if (*p == 'c') { while (*p && *p != '\n') p++; continue; }
            if (*p == 'p') { if (sscanf(p, "p cnf %d", &declared) != 1) xm_fail("bad DIMACS header: expected \"p cnf <vars> <clauses>\"."); while (*p && *p != '\n') p++; continue; }
            if (!*p) break;
            char *e; long v = strtol(p, &e, 10); if (e == p) xm_fail("bad DIMACS near \"%.20s\": clauses are integers ending in 0.", p);
            p = e; xiv_push(&all, (int)v); if (labs(v) > maxv) maxv = (int)labs(v);
        }
        nv = maxv > declared ? maxv : declared;
        if (nv > 2000000) xm_fail("too many variables.");
        xsat_init(&S, nv);
        int *cl = (int *)xm_alloc(sizeof(int) * (size_t)(all.n + 1)); int m = 0, ncl = 0;
        for (int i = 0; i < all.n; i++) { if (all.a[i] == 0) { xsat_add(&S, cl, m, 0); m = 0; ncl++; } else cl[m++] = 2 * (abs(all.a[i]) - 1) + (all.a[i] < 0); }
        if (m) { xsat_add(&S, cl, m, 0); ncl++; }
        const int ok = xsat_solve(&S);
        xm_p("%s (%d variables, %d clauses; %lld conflicts, %lld decisions)\n", ok ? "SATISFIABLE" : "UNSATISFIABLE", nv, ncl, S.conflicts, S.decisions);
        if (ok) {
            /* confere o modelo contra a entrada */
            m = 0; int bad = 0;
            for (int i = 0; i < all.n; i++) { if (all.a[i] == 0) { if (!m) bad = 1; m = 0; continue; } if (m) continue; const int v = abs(all.a[i]) - 1; if ((S.val[v] == 1) == (all.a[i] > 0)) m = 1; }
            xm_ps(bad ? "INTERNAL ERROR: the model does not satisfy every clause\n" : "model checked against every clause\nv");
            if (!bad) { const int shown = nv < 200 ? nv : 200; for (int v = 0; v < shown; v++) xm_p(" %d", S.val[v] == 1 ? v + 1 : -(v + 1)); xm_ps(nv > 200 ? " ... (first 200)\n" : " 0\n"); }
        }
        return;
    }
    if (!f) xm_fail("pass formula (like \"(a|b)&(!a|c)\"), cnf (DIMACS text) or pigeonhole=n.");
    XBP P; memset(&P, 0, sizeof P); XB *e = xb_parse(&P, f);
    int *a = (int *)xm_alloc(sizeof(int) * (size_t)(P.nn + 1));
    const int ok = xb_sat(e, P.nn, a, &S);
    if (!ok) { xm_ps("UNSATISFIABLE (no assignment makes the formula true)\n"); return; }
    xm_ps("SATISFIABLE: "); xb_put_assign(&P, a); xm_ps(xb_eval(e, a) ? "\n(checked by evaluating the formula)\n" : "\nINTERNAL ERROR: the model does not satisfy the formula\n");
}
static void xo_tautology(void) {
    const char *f = xa_main((const char *const[]){"formula", "expr", NULL});
    if (!f) xm_fail("missing formula.");
    XBP P; memset(&P, 0, sizeof P); XB *e = xb_parse(&P, f);
    int *a = (int *)xm_alloc(sizeof(int) * (size_t)(P.nn + 1));
    if (!xb_sat(xb_new(XB_NOT, e, NULL), P.nn, a, NULL)) { xm_ps("tautology: true under every assignment (its negation is unsatisfiable)\n"); return; }
    xm_ps("not a tautology; counterexample (formula false): "); xb_put_assign(&P, a); xm_ps("\n");
    const int sat = xb_sat(e, P.nn, a, NULL);
    xm_ps(sat ? "satisfiable (true for some assignments)\n" : "contradiction (false under every assignment)\n");
}
static void xo_equivalent(void) {
    const char *f = xa_need("a", "the first formula"), *g = xa_need("b", "the second formula");
    XBP P; memset(&P, 0, sizeof P); XB *e1 = xb_parse(&P, f), *e2 = xb_parse(&P, g);
    int *a = (int *)xm_alloc(sizeof(int) * (size_t)(P.nn + 1));
    if (!xb_sat(xb_new(XB_XOR, e1, e2), P.nn, a, NULL)) { xm_ps("equivalent: same value under every assignment\n"); return; }
    xm_ps("not equivalent; they differ at: "); xb_put_assign(&P, a); xm_p("\n(a = %d, b = %d there)\n", xb_eval(e1, a), xb_eval(e2, a));
}
/* ---- tabela verdade e Quine-McCluskey ---- */
static void xo_truth_table(void) {
    const char *f = xa_main((const char *const[]){"formula", "expr", NULL});
    if (!f) xm_fail("missing formula.");
    XBP P; memset(&P, 0, sizeof P); XB *e = xb_parse(&P, f);
    if (P.nn > 10) xm_fail("the truth table is limited to 10 variables (%d given); use tautology or sat for larger formulas.", P.nn);
    int a[16];
    for (int i = 0; i < P.nn; i++) xm_p("%s ", P.names[i]);
    xm_ps("| f\n");
    int ones = 0;
    for (int m = 0; m < (1 << P.nn); m++) {
        for (int i = 0; i < P.nn; i++) a[i] = (m >> (P.nn - 1 - i)) & 1;
        const int v = xb_eval(e, a); ones += v;
        for (int i = 0; i < P.nn; i++) xm_p("%*d ", (int)strlen(P.names[i]), a[i]);
        xm_p("| %d\n", v);
    }
    xm_p("%d of %d rows true\n", ones, 1 << P.nn);
}
typedef struct { unsigned v, mask; } XQm;       /* mask: bits que importam */
static void xo_simplify_bool(void) {
    const char *f = xa_main((const char *const[]){"formula", "expr", NULL});
    if (!f) xm_fail("missing formula.");
    XBP P; memset(&P, 0, sizeof P); XB *e = xb_parse(&P, f);
    const int n = P.nn;
    if (n > 12) xm_fail("minimization is limited to 12 variables (%d given).", n);
    const unsigned full = (1u << n) - 1;
    int a[16]; unsigned *mins = (unsigned *)xm_alloc(sizeof(unsigned) * (size_t)(1u << n)); int nm = 0;
    for (unsigned m = 0; m <= full; m++) { for (int i = 0; i < n; i++) a[i] = (m >> (n - 1 - i)) & 1; if (xb_eval(e, a)) mins[nm++] = m; }
    if (nm == 0) { xm_ps("false (a contradiction)\n"); return; }
    if ((unsigned)nm == full + 1) { xm_ps("true (a tautology)\n"); return; }
    /* implicantes primos por combinacao */
    int cap = nm * 4 + 16, cur_n = nm; XQm *cur = (XQm *)xm_alloc(sizeof(XQm) * (size_t)cap), *pr = (XQm *)xm_alloc(sizeof(XQm) * 4096); int npr = 0;
    for (int i = 0; i < nm; i++) { cur[i].v = mins[i]; cur[i].mask = full; }
    while (cur_n) {
        char *used = (char *)xm_alloc((size_t)cur_n); XQm *nx = (XQm *)xm_alloc(sizeof(XQm) * (size_t)(cur_n * cur_n / 2 + 4)); int nn2 = 0;
        for (int i = 0; i < cur_n; i++) for (int j = i + 1; j < cur_n; j++) {
            if (cur[i].mask != cur[j].mask) continue;
            const unsigned d = (cur[i].v ^ cur[j].v) & cur[i].mask;
            if (d && !(d & (d - 1))) {
                used[i] = used[j] = 1; XQm t = {cur[i].v & ~d, cur[i].mask & ~d}; int dup = 0;
                for (int k = 0; k < nn2; k++) if (nx[k].v == t.v && nx[k].mask == t.mask) { dup = 1; break; }
                if (!dup) nx[nn2++] = t;
            }
            xm_tick();
        }
        for (int i = 0; i < cur_n; i++) if (!used[i]) { if (npr >= 4096) xm_fail("too many prime implicants."); pr[npr++] = cur[i]; }
        cur = nx; cur_n = nn2;
    }
    /* cobertura: essenciais e depois exata por busca (ate 24 primos restantes) ou gulosa */
    char *chosen = (char *)xm_alloc((size_t)npr), *covered = (char *)xm_alloc((size_t)nm);
    for (int m = 0; m < nm; m++) {
        int cnt = 0, who = -1; for (int k = 0; k < npr; k++) if ((mins[m] & pr[k].mask) == pr[k].v) { cnt++; who = k; }
        if (cnt == 1) chosen[who] = 1;
    }
    for (int m = 0; m < nm; m++) for (int k = 0; k < npr; k++) if (chosen[k] && (mins[m] & pr[k].mask) == pr[k].v) covered[m] = 1;
    int rest[64], nr = 0; for (int k = 0; k < npr && nr < 64; k++) if (!chosen[k]) rest[nr++] = k;
    int exact = 1, left = 0; for (int m = 0; m < nm; m++) if (!covered[m]) left++;
    if (left) {
        if (nr <= 24) {
            unsigned best = 0; int bestc = 99;
            for (unsigned s = 1; s < (1u << nr); s++) {
                const int c = __builtin_popcount(s); if (c >= bestc) continue;
                int ok = 1; for (int m = 0; m < nm && ok; m++) { if (covered[m]) continue; int hit = 0; for (int k = 0; k < nr; k++) if ((s >> k & 1) && (mins[m] & pr[rest[k]].mask) == pr[rest[k]].v) { hit = 1; break; } if (!hit) ok = 0; }
                if (ok) { best = s; bestc = c; }
                if ((s & 1023) == 0) xm_tick();
            }
            for (int k = 0; k < nr; k++) if (best >> k & 1) chosen[rest[k]] = 1;
        } else {
            exact = 0;
            while (left) { int bk = -1, bc = 0; for (int k = 0; k < npr; k++) { if (chosen[k]) continue; int c = 0; for (int m = 0; m < nm; m++) if (!covered[m] && (mins[m] & pr[k].mask) == pr[k].v) c++; if (c > bc) { bc = c; bk = k; } } chosen[bk] = 1; for (int m = 0; m < nm; m++) if ((mins[m] & pr[bk].mask) == pr[bk].v && !covered[m]) { covered[m] = 1; left--; } }
        }
    }
    XmS out = {0}; int terms = 0;
    for (int k = 0; k < npr; k++) {
        if (!chosen[k]) continue;
        xs_puts(&out, terms ? " | " : ""); int lits = 0;
        for (int i = 0; i < n; i++) { const unsigned bit = 1u << (n - 1 - i); if (!(pr[k].mask & bit)) continue; xs_printf(&out, "%s%s%s", lits ? "&" : "", (pr[k].v & bit) ? "" : "!", P.names[i]); lits++; }
        terms++;
    }
    xm_p("%s\n(minimal sum of products%s; %d prime implicants, %d used)\n", xs_str(&out), exact ? ", exact" : ", greedy cover (may not be minimal)", npr, terms);
}

#define XM_OPS_LOGIC \
    {"sat", "logic", "formula | cnf (DIMACS) | pigeonhole n", "satisfiability with a checked model (CDCL)", xo_sat}, \
    {"tautology", "logic", "formula (! & | ^ -> <->)", "tautology check with counterexample", xo_tautology}, \
    {"equivalent", "logic", "a, b (formulas)", "logical equivalence with a distinguishing assignment", xo_equivalent}, \
    {"truth_table", "logic", "formula (<= 10 variables)", "truth table", xo_truth_table}, \
    {"simplify_bool", "logic", "formula (<= 12 variables)", "minimal sum of products (Quine-McCluskey)", xo_simplify_bool},
#define XM_TESTS_LOGIC \
    {"{\"op\":\"sat\",\"formula\":\"(a|b)&(!a|c)&(!b|!c)&(a|!c)\"}", "(checked by evaluating the formula)"}, \
    {"{\"op\":\"sat\",\"cnf\":\"p cnf 3 8\\n1 2 3 0\\n1 2 -3 0\\n1 -2 3 0\\n1 -2 -3 0\\n-1 2 3 0\\n-1 2 -3 0\\n-1 -2 3 0\\n-1 -2 -3 0\"}", "UNSATISFIABLE"}, \
    {"{\"op\":\"sat\",\"pigeonhole\":7}", "UNSATISFIABLE (56 variables"}, \
    {"{\"op\":\"sat\",\"cnf\":\"p cnf 4 3\\n1 -2 0\\n2 3 0\\n-1 -3 4 0\"}", "model checked"}, \
    {"{\"op\":\"tautology\",\"formula\":\"(p->q)<->(!q->!p)\"}", "tautology: true"}, \
    {"{\"op\":\"tautology\",\"formula\":\"(p->q)->(q->p)\"}", "counterexample (formula false): p=0, q=1"}, \
    {"{\"op\":\"tautology\",\"formula\":\"((p->q)&(q->r))->(p->r)\"}", "tautology: true"}, \
    {"{\"op\":\"equivalent\",\"a\":\"!(a&b)\",\"b\":\"!a|!b\"}", "equivalent: same value"}, \
    {"{\"op\":\"equivalent\",\"a\":\"a->b\",\"b\":\"b->a\"}", "not equivalent"}, \
    {"{\"op\":\"truth_table\",\"formula\":\"a^b\"}", "2 of 4 rows true"}, \
    {"{\"op\":\"simplify_bool\",\"formula\":\"a&b | a&!b\"}", "a\n"}, \
    {"{\"op\":\"simplify_bool\",\"formula\":\"a&b | a&c | b&c | a&b&c\"}", "b&c | a&c | a&b\n"},
