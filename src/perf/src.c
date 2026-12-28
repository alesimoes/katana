/* ---------- perf/src.c: leitura leve do fonte C e C++ (sem analisador de verdade): lacos, variavel que anda, indices ---------- */
typedef struct { int kw, h0, h1, b0, b1, parent, inner, depth, isfor; char var[48]; } PfSl;      /* posicoes no texto: palavra, cabecalho (entre parenteses), corpo */
typedef struct { char *s; size_t n; int *ls; int nls; PfSl *l; int nl, cl; } PfText;
static void pf_text_free(PfText *t) { free(t->s); free(t->ls); free(t->l); memset(t, 0, sizeof *t); }
static int pf_id(int c) { return isalnum((unsigned char)c) || c == '_'; }
static int pf_lineof(const PfText *t, int pos) { int lo = 0, hi = t->nls - 1; while (lo < hi) { const int m = (lo + hi + 1) / 2; if (t->ls[m] <= pos) lo = m; else hi = m - 1; } return lo + 1; }
static int pf_posof(const PfText *t, int line, int col) { return line < 1 || line > t->nls ? -1 : t->ls[line - 1] + (col > 0 ? col - 1 : 0); }
static int pf_close(const PfText *t, int p) {      /* fecha o ( [ { que esta em p */
    const char o = t->s[p], c = o == '(' ? ')' : o == '[' ? ']' : '}'; int d = 0;
    for (size_t i = (size_t)p; i < t->n; i++) { if (t->s[i] == o) d++; else if (t->s[i] == c && !--d) return (int)i; }
    return (int)t->n - 1;
}
static int pf_ws(const PfText *t, int p) { while ((size_t)p < t->n && isspace((unsigned char)t->s[p])) p++; return p; }
static int pf_isword(const PfText *t, int p, const char *w) { const size_t k = strlen(w); return (size_t)p + k <= t->n && !strncmp(t->s + p, w, k) && !pf_id(t->s[(size_t)p + k]) && (p == 0 || !pf_id(t->s[p - 1])); }
static int pf_stmt_end(const PfText *t, int p, int depth) {      /* fim do comando que comeca em p */
    p = pf_ws(t, p); if ((size_t)p >= t->n) return (int)t->n - 1;
    if (t->s[p] == '{') return pf_close(t, p);
    if (depth < 60 && (pf_isword(t, p, "for") || pf_isword(t, p, "while") || pf_isword(t, p, "if") || pf_isword(t, p, "switch"))) {
        const int isif = t->s[p] == 'i'; const char *q = strchr(t->s + p, '('); if (!q) return (int)t->n - 1;
        int e = pf_stmt_end(t, pf_close(t, (int)(q - t->s)) + 1, depth + 1); if (isif) { const int k = pf_ws(t, e + 1); if (pf_isword(t, k, "else")) e = pf_stmt_end(t, k + 4, depth + 1); } return e;
    }
    if (depth < 60 && pf_isword(t, p, "do")) p = pf_stmt_end(t, p + 2, depth + 1);
    for (size_t i = (size_t)p; i < t->n; i++) { if (strchr("([{", t->s[i]) && t->s[i]) { i = (size_t)pf_close(t, (int)i); continue; } if (t->s[i] == ';' || t->s[i] == '}') return (int)i; }
    return (int)t->n - 1;
}
/* palavra w dentro de [a, b) */
static int pf_hasid(const PfText *t, int a, int b, const char *w) { const size_t k = strlen(w); if (!k) return 0; for (int i = a; i + (int)k <= b; i++) if (!strncmp(t->s + i, w, k) && (i == 0 || !pf_id(t->s[i - 1])) && !pf_id(t->s[i + (int)k])) return 1; return 0; }
static int pf_text_load(PfText *t, const char *path) {
    memset(t, 0, sizeof *t); if (!(t->s = pf_slurp(path, 16u << 20, &t->n))) return 0;
    char *s = t->s; const size_t n = t->n; int k = 1; for (size_t i = 0; i < n; i++) k += s[i] == '\n';
    if (!(t->ls = (int *)malloc((size_t)k * sizeof *t->ls))) { pf_text_free(t); return pf_err("out of memory"); }
    t->ls[t->nls++] = 0; for (size_t i = 0; i < n; i++) if (s[i] == '\n') t->ls[t->nls++] = (int)i + 1;
    int bol = 1;      /* comentarios, textos e linhas de preprocessador viram espacos, na mesma posicao */
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '/' && s[i + 1] == '/') { while (i < n && s[i] != '\n') s[i++] = ' '; i--; continue; }
        if (s[i] == '/' && s[i + 1] == '*') { const char *e = strstr(s + i + 2, "*/"); const size_t z = e ? (size_t)(e - s) + 2 : n; for (; i < z; i++) if (s[i] != '\n') s[i] = ' '; i--; continue; }
        if (s[i] == '#' && bol) { while (i < n && s[i] != '\n') { if (s[i] == '\\' && s[i + 1] == '\n') { s[i] = ' '; i += 2; } else s[i++] = ' '; } i--; continue; }
        if (s[i] == '"' || (s[i] == '\'' && !(i && isxdigit((unsigned char)s[i - 1])))) { const char q = s[i++]; while (i < n && s[i] != q && s[i] != '\n') { if (s[i] == '\\' && i + 1 < n && s[i + 1] != '\n') s[i++] = ' '; s[i++] = ' '; } bol = 0; continue; }
        if (s[i] == '\n') bol = 1; else if (!isspace((unsigned char)s[i])) bol = 0;
    }
    for (int i = 0; (size_t)i < n; i++) {
        const int f = pf_isword(t, i, "for"), w = !f && pf_isword(t, i, "while"), d = !f && !w && pf_isword(t, i, "do"); if (!f && !w && !d) continue;
        if (!pf_grow((void **)&t->l, &t->cl, t->nl, sizeof *t->l)) { pf_text_free(t); return 0; }
        PfSl *l = &t->l[t->nl]; memset(l, 0, sizeof *l); l->kw = i; l->parent = -1; l->inner = 1; l->isfor = f;
        if (d) { l->b0 = pf_ws(t, i + 2); l->b1 = pf_stmt_end(t, l->b0, 0); const int q = pf_ws(t, l->b1 + 1); if (!pf_isword(t, q, "while")) { i++; continue; } l->h0 = pf_ws(t, q + 5); if (s[l->h0] != '(') { i++; continue; } l->h1 = pf_close(t, l->h0); l->b1 = l->h1; }
        else {
            const int q = pf_ws(t, i + (f ? 3 : 5)); if (s[q] != '(') { i += 2; continue; }
            int dw = 0; for (int j = 0; j < t->nl; j++) dw |= t->l[j].h0 == q; if (dw) { i += 4; continue; }      /* o while que fecha um do */
            l->h0 = q; l->h1 = pf_close(t, q); l->b0 = pf_ws(t, l->h1 + 1); l->b1 = pf_stmt_end(t, l->b0, 0);
            if (f) {      /* variavel: a do ultimo trecho do cabecalho (i++, i += 4, p = p->next) */
                int sc = -1, m = 0; for (int j = q + 1; j < l->h1; j++) { if (s[j] == '(') { j = pf_close(t, j); continue; } if (s[j] == ';') { sc = j; m++; } }
                if (m == 2) { int j = sc + 1; while (j < l->h1 && !(isalpha((unsigned char)s[j]) || s[j] == '_')) j++; size_t k2 = 0; while (j < l->h1 && pf_id(s[j]) && k2 + 1 < sizeof l->var) l->var[k2++] = s[j++]; l->var[k2] = 0; }
            }
        }
        t->nl++;
    }
    for (int i = 0; i < t->nl; i++) for (int j = i - 1; j >= 0; j--) if (t->l[j].kw < t->l[i].kw && t->l[j].b1 >= t->l[i].b1 && t->l[j].b0 <= t->l[i].kw) { t->l[i].parent = j; t->l[i].depth = t->l[j].depth + 1; t->l[j].inner = 0; break; }
    return 1;
}
/* laco mais interno que contem a posicao */
static int pf_loopat(const PfText *t, int pos) { int b = -1; for (int i = 0; i < t->nl; i++) if (t->l[i].kw <= pos && pos <= t->l[i].b1 && (b < 0 || t->l[i].kw >= t->l[b].kw)) b = i; return b; }
/* o mais interno que contem as linhas [a, b] inteiras */
static int pf_looplines(const PfText *t, int a, int b) { int r = -1; for (int i = 0; i < t->nl; i++) if (pf_lineof(t, t->l[i].kw) <= a && b <= pf_lineof(t, t->l[i].b1) && (r < 0 || t->l[i].kw > t->l[r].kw)) r = i; return r; }
