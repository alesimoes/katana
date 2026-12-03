/* ---------- ferramenta Edit (ver docs/tools.md) ----------
 * Troca de texto, uma (old_string/new_string), insercao depois de uma linha (insert_after) ou varias no mesmo arquivo (edits: tudo ou nada, na ordem).
 * Exige ter lido o arquivo (ct_seen). Sem casamento exato tenta por linhas ignorando espacos (lugar unico); troca que ja esta no arquivo vira "ja aplicada", sem gravar. */
static const char CT_EDIT_DESC[] =
    "Changes part of a file you have read with Read. Replace: old_string is text copied from the file (without the line numbers Read shows) and new_string what goes in its place; "
    "old_string must be unique in the file (add a line around it, or set replace_all). Spaces at line ends and a different indentation are tolerated if it still matches one place, "
    "and new_string is then indented like the file. Add lines: insert_after is a line of the file and new_string only the new lines, which go right after it "
    "(insert_after \"\" adds at the end of the file); do not repeat the old text in new_string. "
    "If new_string is already in the file the edit is reported as already applied and nothing is written: go on, do not send it again. "
    "Several changes in one file: edits, all or none, one block per change: a line <<<<<<<, the old text, a line =======, the new text, a line >>>>>>> (or an array of {old_string, new_string}). "
    "To create a file use Write. Files that are not valid UTF-8 are refused. A few lines around the change are shown and a syntax check runs. "
    "One function, class, method or variable without Read: symbol (name, Class.name or name:LINE) and new_string written WITHOUT the symbol's own indentation; "
    "where: replace (default, the whole definition), body, before, after or delete. A result with unbalanced brackets, a vanished symbol or a syntax error is refused with the file untouched; "
    "findings are marked structural, derived (callers by name) or lsp.";
static const char CT_EDIT_PROPS[] =
    "\"file_path\": {\"type\": \"string\", \"description\": \"The absolute path of the file to modify\"}, "
    "\"old_string\": {\"type\": \"string\", \"description\": \"The text to replace, copied from the file\"}, "
    "\"new_string\": {\"type\": \"string\", \"description\": \"What goes in its place; with insert_after, only the lines to add\"}, "
    "\"insert_after\": {\"type\": \"string\", \"description\": \"Add new_string after this line of the file instead of replacing (empty: at the end)\"}, "
    "\"replace_all\": {\"type\": \"boolean\", \"description\": \"Replace every occurrence of old_string (default false)\"}, "
    "\"edits\": {\"type\": \"string\", \"description\": \"Several changes, all or none: blocks of a line <<<<<<<, old text, a line =======, new text, a line >>>>>>>\"}, "
    "\"symbol\": {\"type\": \"string\", \"description\": \"Edit one symbol instead of old_string: name, Class.name or name:LINE\"}, "
    "\"where\": {\"type\": \"string\", \"enum\": [\"replace\", \"body\", \"before\", \"after\", \"delete\"], \"description\": \"With symbol: what new_string replaces or where it goes (default replace)\"}";
static const char CT_EDIT_REQ[] = "\"file_path\"";

static void index_touch(const char *path);                   /* src/coder/indexctl.c */
static void ct_edit_symbol(const char *js, const char *end, char *out, size_t cap);   /* src/coder/symedit.c */
/* linhas first..last (1-based) de b, numeradas, para mostrar ao redor de uma mudanca */
static size_t ct_ctx_lines(const char *b, size_t n, long long first, long long last, char *o, size_t cap) {
    size_t w = 0, s = 0;
    long long ln = 1;
    while (ln < first && s < n) { const char *nl = (const char *)memchr(b + s, '\n', n - s); if (!nl) { s = n; break; } s = (size_t)(nl - b) + 1; ln++; }
    for (; ln <= last && s < n; ln++) {
        const char *nl = (const char *)memchr(b + s, '\n', n - s);
        size_t le = nl ? (size_t)(nl - b) : n;
        if (le > s && b[le - 1] == '\r') le--;
        size_t l = le - s;
        if (l > 200) { l = 200; while (l > 0 && ((unsigned char)b[s + l] & 0xC0) == 0x80) l--; }
        if (w + l + 12 >= cap) break;
        w += (size_t)snprintf(o + w, cap - w, "%6lld\t%.*s\n", ln, (int)l, b + s);
        s = nl ? (size_t)(nl - b) + 1 : n;
    }
    return w;
}

/* uma troca; del = bloco de texto sem linhas novas: apaga tambem a quebra de linha que sobraria */
typedef struct { char *os, *ns; int all, del, ins; } CtEd;      /* ins: os e o trecho depois do qual ns entra */
/* texto com cada \n solto virando \r\n (o Read tira o \r das linhas; num arquivo CRLF o modelo escreve com \n). Devolve copia alocada */
static char *ct_to_crlf(const char *s) {
    size_t n = strlen(s), extra = 0;
    for (size_t i = 0; i < n; i++) if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) extra++;
    char *r = (char *)malloc(n + extra + 1);
    if (!r) return NULL;
    size_t o = 0;
    for (size_t i = 0; i < n; i++) { if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) r[o++] = '\r'; r[o++] = s[i]; }
    r[o] = 0;
    return r;
}
static int ct_has_bare_lf(const char *s, size_t n) { for (size_t i = 0; i < n; i++) if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) return 1; return 0; }
#define CT_ED_MAX 64
static void ct_ed_free(CtEd *e, int n) { for (int i = 0; i < n; i++) { free(e[i].os); free(e[i].ns); } }
static char *ct_ed_dup(const char *a, const char *b) {
    const size_t n = b > a ? (size_t)(b - a) : 0;
    char *r = (char *)malloc(n + 1);
    if (r) { memcpy(r, a, n); r[n] = 0; }
    return r;
}
/* linha (sem a quebra) que e so a marca c repetida 7 vezes, com espacos ou um rotulo depois (menos no =) */
static int ct_ed_mark(const char *l, const char *e, char c) {
    if (e > l && e[-1] == '\r') e--;
    for (int i = 0; i < 7; i++) if (l + i >= e || l[i] != c) return 0;
    for (l += 7; c == '=' && l < e; l++) if (*l != ' ' && *l != '\t') return 0;
    return l >= e || *l == ' ' || *l == '\t';
}
/* blocos de texto -> trocas; n, ou -1 com o motivo em out */
static int ct_ed_blocks(const char *t, CtEd *ed, char *out, size_t cap) {
    int n = 0, st = 0;
    const char *a = t, *oe = t, *nb = t;
    for (const char *l = t; *l;) {
        const char *e = strchr(l, '\n'), *nx = e ? e + 1 : l + strlen(l);
        if (!e) e = nx;
        if (st == 0) {
            if (ct_ed_mark(l, e, '<')) { st = 1; a = nx; }
            else for (const char *q = l; q < e; q++) if (!isspace((unsigned char)*q)) { snprintf(out, cap, "error: edits: expected a line <<<<<<< to start block %d, found: %.*s", n + 1, (int)(e - l > 80 ? 80 : e - l), l); return -1 - n; }
        } else if (ct_ed_mark(l, e, '=')) {
            if (st == 2) { snprintf(out, cap, "error: edits: block %d has two ======= lines, so old and new text cannot be told apart; make this change with old_string and new_string", n + 1); return -1 - n; }
            st = 2; oe = l; nb = nx;
        } else if (st == 2 && ct_ed_mark(l, e, '>')) {
            if (n == CT_ED_MAX) { snprintf(out, cap, "error: edits: at most %d changes per call", CT_ED_MAX); return -1 - n; }
            const int cr = oe > a + 1 && oe[-2] == '\r';
            ed[n].os = ct_ed_dup(a, oe > a ? oe - 1 - cr : a);
            const int cn = l > nb + 1 && l[-2] == '\r';
            ed[n].ns = ct_ed_dup(nb, l > nb ? l - 1 - cn : nb);
            ed[n].all = 0; ed[n].del = l == nb; ed[n].ins = 0; n++; st = 0;
        }
        l = nx;
    }
    if (st) { snprintf(out, cap, "error: edits: block %d is not closed (it needs a line ======= and then a line >>>>>>>)", n + 1); return -1 - n; }
    return n;
}
/* le o argumento edits; n de trocas, 0 = nao veio, negativo = erro em out (-1 - trocas a liberar) */
static int ct_ed_parse(const char *js, const char *end, CtEd *ed, char *out, size_t cap) {
    const char *a, *b;
    if (!ct_find(js, end, "edits", &a, &b)) return 0;
    if (*a == '"') {
        char *t = ct_str(js, end, "edits");
        if (!t) return 0;
        int n = 0; const char *q = t; while (isspace((unsigned char)*q)) q++;
        if (*q == '[') {      /* a lista de trocas veio como texto (chamada em XML): le como lista */
            Buf w = {0}; buf_str(&w, "{\"edits\": "); buf_str(&w, q); buf_str(&w, "}");
            n = ct_ed_parse(w.p, w.p + strlen(w.p), ed, out, cap);
            free(w.p); free(t);
            return n;
        }
        if (*q) {
            /* texto sem nenhuma linha <<<<<<<: nao e uma lista de blocos. Com old_string e new_string na mesma chamada (o Gemma 4 repete
               um dos trechos em edits) vale a troca unica; sem eles, o erro mostra as duas formas certas */
            int mark = 0;
            for (const char *l = t; *l && !mark;) { const char *e = strchr(l, '\n'); if (!e) e = l + strlen(l); mark = ct_ed_mark(l, e, '<'); l = *e ? e + 1 : e; }
            if (!mark) {
                char *o1 = ct_str(js, end, "old_string"), *n1 = ct_str(js, end, "new_string");
                const int single = o1 && n1 && *o1;
                free(o1); free(n1); free(t);
                if (single) return 0;
                snprintf(out, cap, "error: edits has no <<<<<<< block, so nothing was changed. For ONE change do not send edits: send old_string (the exact text that is in the file now, "
                                   "without the line numbers) and new_string. For several changes edits is one block per change: a line <<<<<<<, the old text, a line =======, the new text, a line >>>>>>>.");
                return -1;
            }
            n = ct_ed_blocks(t, ed, out, cap);
            if (n == 0) { snprintf(out, cap, "error: edits has no blocks"); n = -1; }
        }
        free(t);
        return n;
    }
    if (*a != '[') { if (!strncmp(a, "null", 4)) return 0; snprintf(out, cap, "error: edits must be an array of {old_string, new_string}, or text blocks (<<<<<<< old ======= new >>>>>>>)"); return -1; }
    int n = 0;
    const char *p = a + 1;
    for (;;) {
        while (p < b && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= b || *p == ']') break;
        const char *e = ct_skip(p, b);
        if (!e || *p != '{') { snprintf(out, cap, "error: edits[%d] must be an object {old_string, new_string}", n); return -1 - n; }
        if (n == CT_ED_MAX) { snprintf(out, cap, "error: edits: at most %d changes per call", CT_ED_MAX); return -1 - n; }
        char *ia = ct_str(p, e, "insert_after");
        ed[n].ins = ia != NULL;
        if (ia) ed[n].os = ia; else ed[n].os = ct_str(p, e, "old_string");
        ed[n].ns = ct_str(p, e, "new_string"); ed[n].all = ct_bool(p, e, "replace_all"); ed[n].del = 0;
        n++;
        if (!ed[n - 1].os || !ed[n - 1].ns) { snprintf(out, cap, "error: edits[%d] needs old_string (or insert_after) and new_string", n - 1); return -1 - n; }
        p = e;
    }
    if (!n) { snprintf(out, cap, "error: edits is empty"); return -1; }
    return n;
}

/* prefixo de linha do Read ("    12<TAB>") em toda linha nao vazia: tira no lugar e devolve 1 */
static int ct_strip_lnum(char *s) {
    int any = 0;
    for (const char *l = s; *l;) {
        const char *e = strchr(l, '\n'); if (!e) e = l + strlen(l);
        if (e > l && !(e == l + 1 && *l == '\r')) {
            const char *q = l; while (q < e && *q == ' ') q++;
            const char *d = q; while (q < e && isdigit((unsigned char)*q)) q++;
            if (q == d || q >= e || *q != '\t') return 0;
            any = 1;
        }
        l = *e ? e + 1 : e;
    }
    if (!any) return 0;
    char *w = s;
    for (const char *l = s; *l;) {
        const char *e = strchr(l, '\n'); if (!e) e = l + strlen(l);
        const char *q = l;
        if (e > l && !(e == l + 1 && *l == '\r')) { while (*q == ' ') q++; while (isdigit((unsigned char)*q)) q++; q++; }
        const size_t k = (size_t)(e - q);
        memmove(w, q, k); w += k;
        const int more = *e != 0;
        l = more ? e + 1 : e;
        if (more) *w++ = '\n';
    }
    *w = 0;
    return 1;
}
/* linhas de t[0..n): inicio e fim (sem \r\n); devolve quantas, em *ls alocado */
typedef struct { size_t s, e; } CtLn;
static int ct_lines(const char *t, size_t n, CtLn **ls) {
    int k = 0, c = 16;
    CtLn *v = (CtLn *)malloc(sizeof *v * (size_t)c);
    size_t s = 0;
    while (v) {
        const char *nl = s < n ? (const char *)memchr(t + s, '\n', n - s) : NULL;
        size_t e = nl ? (size_t)(nl - t) : n;
        const size_t nx = e + 1;
        if (e > s && t[e - 1] == '\r') e--;
        if (k == c) { c *= 2; CtLn *v2 = (CtLn *)realloc(v, sizeof *v * (size_t)c); if (!v2) { free(v); v = NULL; break; } v = v2; }
        v[k].s = s; v[k].e = e; k++;
        if (!nl) break;
        s = nx;
    }
    *ls = v;
    return v ? k : 0;
}
/* compara duas linhas sem o espaco do fim (lvl 1) ou tambem sem a indentacao (lvl 2) */
static int ct_ln_eq(const char *a, size_t as, size_t ae, const char *b, size_t bs, size_t be, int lvl) {
    while (ae > as && (a[ae - 1] == ' ' || a[ae - 1] == '\t' || a[ae - 1] == '\r')) ae--;
    while (be > bs && (b[be - 1] == ' ' || b[be - 1] == '\t' || b[be - 1] == '\r')) be--;
    if (lvl > 1) { while (as < ae && (a[as] == ' ' || a[as] == '\t')) as++; while (bs < be && (b[bs] == ' ' || b[bs] == '\t')) bs++; }
    return ae - as == be - bs && !memcmp(a + as, b + bs, ae - as);
}
/* procura o texto x por linhas inteiras com tolerancia de espacos (lvl 1 ou 2). Devolve quantos lugares; do primeiro: *fs (inicio da
   primeira linha), *fe (fim da ultima, sem a quebra), *fl (linha 1-based), *fx e *ox (linha do arquivo e de x com a primeira indentacao) */
static int ct_fuzzy(const char *b, size_t n, const char *x, int lvl, size_t *fs, size_t *fe, long long *fl, char *where, size_t wcap, size_t *fx, size_t *ox) {
    size_t xl = strlen(x);
    if (xl && x[xl - 1] == '\n') xl--;
    if (xl && x[xl - 1] == '\r') xl--;
    CtLn *fln = NULL, *xln = NULL;
    const int nf = ct_lines(b, n, &fln), nx = ct_lines(x, xl, &xln);
    int cnt = 0, nonblank = 0;
    size_t w = 0;
    for (int j = 0; j < nx; j++) { for (size_t q = xln[j].s; q < xln[j].e; q++) if (!isspace((unsigned char)x[q])) { nonblank = 1; break; } if (nonblank) break; }
    if (where && wcap) where[0] = 0;
    for (int i = 0; nonblank && i + nx <= nf; i++) {
        int j = 0;
        while (j < nx && ct_ln_eq(b, fln[i + j].s, fln[i + j].e, x, xln[j].s, xln[j].e, lvl)) j++;
        if (j < nx) continue;
        if (!cnt) {
            *fs = fln[i].s; *fe = fln[i + nx - 1].e; *fl = i + 1;
            int k = 0;      /* primeira linha nao vazia: de onde sai a diferenca de indentacao */
            while (k < nx - 1 && fln[i + k].s == fln[i + k].e) k++;
            *fx = fln[i + k].s; *ox = xln[k].s;
        }
        if (where && w + 24 < wcap && cnt < 6) w += (size_t)snprintf(where + w, wcap - w, "%s%d", cnt ? ", " : "", i + 1);
        cnt++;
    }
    free(fln); free(xln);
    return cnt;
}
/* new_string com a indentacao corrigida: a diferenca entre a linha casada no arquivo (fi) e a do old_string (oi). Copia alocada */
static char *ct_reindent(const char *ns, const char *fi, const char *oi) {
    size_t fl = 0, ol = 0;
    while (fi[fl] == ' ' || fi[fl] == '\t') fl++;
    while (oi[ol] == ' ' || oi[ol] == '\t') ol++;
    const char *add = "", *cut = "";
    size_t al = 0, cl = 0;
    if (fl > ol && !memcmp(fi + fl - ol, oi, ol)) { add = fi; al = fl - ol; }
    else if (ol > fl && !memcmp(oi + ol - fl, fi, fl)) { cut = oi; cl = ol - fl; }
    Buf r = {0}; buf_str(&r, "");
    for (const char *l = ns; *l;) {
        const char *e = strchr(l, '\n'); if (!e) e = l + strlen(l);
        int blank = 1; for (const char *q = l; q < e; q++) if (!isspace((unsigned char)*q)) { blank = 0; break; }
        if (!blank && al) buf_add(&r, add, al);
        if (!blank && cl && (size_t)(e - l) >= cl && !memcmp(l, cut, cl)) l += cl;
        buf_add(&r, l, (size_t)(e - l));
        if (*e) { buf_add(&r, "\n", 1); l = e + 1; } else l = e;
    }
    return r.p;
}
/* texto que conta como conteudo (4 ou mais caracteres que nao sao espaco): so assim "ja esta no arquivo" vale */
static void ct_note_add(Buf *nb, const char *t) { if (nb->p && *nb->p) buf_str(nb, "; "); buf_str(nb, t); }
static int ct_solid(const char *s) { int k = 0; for (; *s; s++) if (!isspace((unsigned char)*s)) k++; return k >= 4; }

static void ct_edit(const char *js, const char *end, char *out, size_t cap) {
    static char abs[4300], err[1400];
    CtEd ed[CT_ED_MAX];
    size_t pos[CT_ED_MAX];              /* onde ficou a primeira troca de cada item, no texto final */
    int skip[CT_ED_MAX];                /* item que ja estava aplicado no arquivo: nada a trocar */
    char *fp = ct_str(js, end, "file_path"), *b = NULL, *det = NULL;
    int ne = 0;
    Buf notes = {0};
    { char *sym = ct_str(js, end, "symbol"); const int bysym = sym && *sym; free(sym); if (bysym) { free(fp); ct_edit_symbol(js, end, out, cap); return; } }
    do {
        if (!fp) { snprintf(out, cap, "error: missing file_path"); break; }
        ne = ct_ed_parse(js, end, ed, out, cap);
        if (ne < 0) { ne = -1 - ne; break; }
        const int multi = ne > 0;
        char *os1 = ct_str(js, end, "old_string"), *ns1 = ct_str(js, end, "new_string"), *ia = ct_str(js, end, "insert_after");
        if (multi) {
            const int both = (os1 && *os1) || (ns1 && *ns1) || ia;
            free(os1); free(ns1); free(ia);
            if (both) { snprintf(out, cap, "error: send either edits or old_string and new_string, not both"); break; }
        } else if (ia) {      /* acrescentar depois de um trecho: insert_after e o trecho, new_string so as linhas novas */
            free(os1);
            ed[0].os = ia; ed[0].ns = ns1; ed[0].all = 0; ed[0].del = 0; ed[0].ins = 1; ne = 1;
            if (!ns1 || !*ns1) { snprintf(out, cap, "error: insert_after needs new_string with the lines to add"); break; }
        } else {
            ed[0].os = os1; ed[0].ns = ns1; ed[0].all = ct_bool(js, end, "replace_all"); ed[0].del = 0; ed[0].ins = 0; ne = 1;
            if (!os1) { snprintf(out, cap, "error: missing old_string (to add lines after some text, send insert_after with that text instead)"); break; }
            if (!ns1) { snprintf(out, cap, "error: missing new_string (pass an empty string to delete the text)"); break; }
        }
        char pre[80] = "", post[40] = "";
        int bad = 0;
        for (int i = 0; i < ne && !bad; i++) {
            skip[i] = 0; pos[i] = 0;
            if (multi) { snprintf(pre, sizeof pre, "edit %d of %d: ", i + 1, ne); snprintf(post, sizeof post, " Nothing was changed."); }
            if (!ed[i].ins && strcmp(ed[i].os, ed[i].ns) == 0 && !(ed[i].del && ed[i].os[0])) {
                snprintf(out, cap, "error: %snew_string is the same as old_string, so there is nothing to change. If the file is already right, do not call Edit again: "
                                   "mark the step done or answer. To add lines after this text, send insert_after with it and new_string with only the new lines.%s", pre, post);
                bad = 1;
            }
            else if (multi && !ed[i].os[0] && !ed[i].ins) { snprintf(out, cap, "error: %sthe old text is empty.%s", pre, post); bad = 1; }
        }
        if (bad) break;
        if (!ct_f_abs_w(fp, abs, sizeof abs, err, sizeof err)) { snprintf(out, cap, "%s", err); break; }
        struct stat st;
        const int exists = stat(abs, &st) == 0;
        if (exists && S_ISDIR(st.st_mode)) { snprintf(out, cap, "error: %s is a directory; give the path of a file", abs); break; }
        size_t n = 0;
        if (!exists) {
            if (ed[0].os[0] || ed[0].ins) { snprintf(out, cap, "error: %s does not exist. To create it, call Write with file_path and the whole content.", abs); break; }
            const size_t nl = strlen(ed[0].ns);
            char what[4400];
            snprintf(what, sizeof what, "criar o arquivo %s (%zu bytes)", abs, nl);
            if (!agent_act(what, ed[0].ns)) { snprintf(out, cap, "error: the user denied this action"); break; }
            if (!ct_f_save(abs, ed[0].ns, nl, out, cap)) break;
            ct_seen_mark(abs, 0);
            snprintf(out, cap, "File created successfully at: %s (%zu bytes, %lld lines)", abs, nl, ct_count_lines(ed[0].ns, nl));
            ct_noundo_note(out, cap);
            code_check(abs, 0, out, cap);
            break;
        }
        const int sn = ct_seen(abs);
        if (sn == 0) {
            snprintf(out, cap, "error: you have not read %s. Read it with Read first (the part you will change is enough: offset and limit), then Edit.", abs);
            break;
        }
        b = ct_f_slurp(abs, &n, err, sizeof err);
        if (!b) { snprintf(out, cap, "%s", err); break; }
        if (memchr(b, 0, n) || !ct_utf8_ok((const unsigned char *)b, n)) { snprintf(out, cap, "error: %s is not a valid UTF-8 text file; editing would corrupt it. Use Bash for this file.", abs); break; }
        if (!ed[0].os[0] && !ed[0].ins && n) { snprintf(out, cap, "error: old_string is empty but %s already has content. To add at the end send insert_after \"\" and new_string; to replace the whole file use Write.", abs); break; }
        const int crlf = strstr(b, "\r\n") != NULL, pure_crlf = crlf && !ct_has_bare_lf(b, n);      /* arquivo CRLF: o texto do modelo (com \n) e convertido para casar */
        const char *eol = pure_crlf ? "\r\n" : "\n";
        int total = 0;
        Buf dt = {0};
        for (int i = 0; i < ne; i++) {                   /* cada troca no texto que a anterior deixou, em memoria: so grava se todas valem */
            if (multi) { snprintf(pre, sizeof pre, "edit %d of %d: ", i + 1, ne); if (i) buf_str(&dt, "\n---\n"); }
            const char *os = ed[i].os, *ns = ed[i].ns;
            size_t ol = strlen(os), nl = strlen(ns);
            buf_str(&dt, os);
            if (crlf && (pure_crlf || (ol && !strstr(b, os)))) {      /* arquivo so CRLF: sempre; arquivo misto: so se o texto nao casa como veio */
                char *o2 = ct_to_crlf(os), *n2 = ct_to_crlf(ns);
                if (o2 && n2 && (strcmp(o2, os) || strcmp(n2, ns)) && (!ol || pure_crlf || strstr(b, o2))) {
                    free(ed[i].os); free(ed[i].ns); ed[i].os = o2; ed[i].ns = n2; os = o2; ns = n2;
                    ol = strlen(os); nl = strlen(ns);
                } else { free(o2); free(n2); }
            }
            int cnt = 0;
            if (ol) for (const char *p = strstr(b, os); p; p = strstr(p + ol, os)) cnt++;
            else cnt = 1;
            if (ol && !cnt) {      /* copiado do Read com os numeros de linha: tira o prefixo das duas partes */
                char *o2 = strdup(os);
                if (o2 && ct_strip_lnum(o2) && *o2 && strstr(b, o2)) {
                    free(ed[i].os); ed[i].os = o2; os = o2; ol = strlen(os);
                    for (const char *p = strstr(b, os); p; p = strstr(p + ol, os)) cnt++;
                    char *n2 = strdup(ns);
                    if (n2 && ct_strip_lnum(n2)) { free(ed[i].ns); ed[i].ns = n2; ns = n2; nl = strlen(ns); } else free(n2);
                    ct_note_add(&notes, "the line numbers copied from Read were removed from the old text");
                } else free(o2);
            }
            /* sem casamento exato: por linhas, primeiro ignorando espaco no fim, depois tambem a indentacao; so com um lugar unico */
            size_t fs = 0, fe = 0;
            int fz = 0;
            char *rep = NULL;      /* texto que entra no lugar (alocado) */
            if (ol && !cnt) {
                char where[160];
                long long fl = 0;
                size_t fx = 0, ox = 0;
                for (int lvl = 1; lvl <= 2 && !fz; lvl++) {
                    const int k = ct_fuzzy(b, n, os, lvl, &fs, &fe, &fl, where, sizeof where, &fx, &ox);
                    if (k > 1) { snprintf(out, cap, "error: %sold_string is not in %s exactly; ignoring spaces it matches %d places (lines %s). Copy it again from the file with one more line around it so it matches once.%s", pre, abs, k, where, post); bad = 1; break; }
                    if (k == 1) {
                        fz = lvl; cnt = 1;
                        rep = lvl == 2 ? ct_reindent(ns, b + fx, os + ox) : strdup(ns);
                        char nt[160];
                        snprintf(nt, sizeof nt, "%sold_string matched line %lld ignoring %s", pre, fl, lvl == 2 ? "indentation (new_string was indented to match)" : "spaces at line ends");
                        ct_note_add(&notes, nt);
                    }
                }
                if (bad) break;
            }
            if (cnt == 0) {      /* o texto velho nao esta mais ali: se o novo ja esta, a troca foi feita antes */
                const char *hit = NULL;
                if (!ed[i].ins && ct_solid(ns)) {
                    size_t tl = nl; while (tl && (ns[tl - 1] == '\n' || ns[tl - 1] == '\r')) tl--;
                    char *t = ct_ed_dup(ns, ns + tl);
                    if (t) hit = strstr(b, t);
                    if (t && !hit) { long long fl = 0; size_t x1 = 0, x2 = 0; if (ct_fuzzy(b, n, t, 2, &fs, &fe, &fl, NULL, 0, &x1, &x2) >= 1) hit = b + fs; }
                    free(t);
                }
                if (hit) { skip[i] = 1; pos[i] = (size_t)(hit - b); continue; }
                if (ed[i].ins) snprintf(out, cap, "error: %sinsert_after was not found in %s. Copy one whole line from the file as it is now (Read it again if it may have changed).%s", pre, abs, post);
                else snprintf(out, cap, "error: %sold_string was not found in %s, not even ignoring spaces, and new_string is not there either. Read the lines you want to change again and copy old_string from them, without the line numbers.%s", pre, abs, post);
                bad = 1; break;
            }
            if (!fz && ol && !ed[i].ins && nl > ol && ct_solid(ns) && strstr(ns, os)) {      /* new_string contem o texto velho (acrescimo): reenviada depois de feita, casaria de novo */
                int cn = 0;
                for (const char *p = strstr(b, ns); p; p = strstr(p + nl, ns)) cn++;
                if (cn >= cnt) { skip[i] = 1; pos[i] = (size_t)(strstr(b, ns) - b); continue; }
            }
            if (!fz && sn == 1 && cnt > 1) {      /* arquivo lido so em parte: texto que casa em varios lugares nao se troca sem ver o contexto */
                snprintf(out, cap, "error: %sold_string matches %d places in %s and you have only read part of it. Read the lines around the text you are changing (Read with offset and limit) and copy old_string from them, with enough surrounding lines to match once.%s", pre, cnt, abs, post);
                bad = 1; break;
            }
            if (!fz && cnt > 1 && (!ed[i].all || ed[i].ins)) {
                char ra[80] = "";
                if (!ed[i].ins) snprintf(ra, sizeof ra, ", or set replace_all to true to change all %d", cnt);
                snprintf(out, cap, "error: %s%s matches %d places in %s; it must be unique. Add the line before or after it so it matches once%s.%s", pre, ed[i].ins ? "insert_after" : "old_string", cnt, abs, ra, post);
                bad = 1; break;
            }
            if (ed[i].ins) {      /* ponto de insercao: fim da linha do trecho (ou do arquivo, com insert_after vazio) */
                size_t at;
                if (!ol) at = n;
                else if (fz) at = fe;
                else { at = (size_t)(strstr(b, os) - b) + ol; if (os[ol - 1] != '\n') while (at < n && b[at] != '\n' && b[at] != '\r') at++; }
                const int lead = at > 0 && b[at - 1] != '\n';      /* o texto novo comeca numa linha propria */
                size_t tl = nl; while (tl && (ns[tl - 1] == '\n' || ns[tl - 1] == '\r')) tl--;
                Buf r = {0}; buf_str(&r, "");
                if (lead) buf_str(&r, eol);
                buf_add(&r, ns, tl);
                if (!lead || at == n) buf_str(&r, eol);
                /* ja aplicado: as linhas novas ja estao logo depois do trecho (ou no fim do arquivo) */
                const size_t skipnl = at < n && b[at] == '\r' ? 2 : at < n && b[at] == '\n' ? 1 : 0;
                int there = 0;
                size_t tpos = at + skipnl;
                if (ol) there = at + skipnl + tl <= n && !memcmp(b + at + skipnl, ns, tl);
                else { size_t e2 = n; if (e2 && b[e2 - 1] == '\n') e2--; if (e2 && b[e2 - 1] == '\r') e2--; there = e2 >= tl && !memcmp(b + e2 - tl, ns, tl); tpos = e2 - (there ? tl : 0); }
                if (there && ct_solid(ns)) { free(r.p); skip[i] = 1; pos[i] = tpos; continue; }
                fs = fe = at; fz = 1; rep = r.p;
            }
            if (fz) {      /* um trecho so: [fs, fe) vira rep */
                size_t rl = strlen(rep);
                if (!ed[i].ins && rl && rep[rl - 1] == '\n' && ol && os[ol - 1] == '\n') { rep[--rl] = 0; if (rl && rep[rl - 1] == '\r') rep[--rl] = 0; }      /* fe para antes da quebra */
                char *nb = (char *)malloc(n - (fe - fs) + rl + 1);
                if (!nb) { free(rep); snprintf(out, cap, "error: out of memory"); bad = 1; break; }
                memcpy(nb, b, fs); memcpy(nb + fs, rep, rl); memcpy(nb + fs + rl, b + fe, n - fe);
                const size_t nn = n - (fe - fs) + rl;
                nb[nn] = 0;
                pos[i] = fs + (ed[i].ins && rl && (rep[0] == '\n' || rep[0] == '\r') ? strlen(eol) : 0);
                for (int k = 0; k < i; k++) if (pos[k] > fs) pos[k] = pos[k] + rl >= fe - fs ? pos[k] + rl - (fe - fs) : 0;
                free(rep); free(b); b = nb; n = nn; total++;
                continue;
            }
            char *nb = (char *)malloc(n + (size_t)cnt * nl + 1);
            if (!nb) { snprintf(out, cap, "error: out of memory"); bad = 1; break; }
            size_t o = 0;
            const char *p = b;
            int done = 0;
            for (const char *q = ol ? strstr(b, os) : b; q && done < cnt; q = ol ? strstr(p, os) : NULL) {
                size_t ql = ol;
                if (ed[i].del && (q == b || q[-1] == '\n')) { if (q[ql] == '\r' && q[ql + 1] == '\n') ql += 2; else if (q[ql] == '\n') ql++; }
                memcpy(nb + o, p, (size_t)(q - p)); o += (size_t)(q - p);
                if (!done) pos[i] = o;
                for (int k = 0; k < i; k++) if (pos[k] > o) pos[k] = pos[k] + nl >= ql ? pos[k] + nl - ql : 0;      /* trocas anteriores abaixo desta andam junto */
                memcpy(nb + o, ns, nl); o += nl;
                p = q + ql; done++;
            }
            const size_t rest = n - (size_t)(p - b);
            memcpy(nb + o, p, rest); o += rest; nb[o] = 0;
            free(b); b = nb; n = o; total += done;
        }
        det = dt.p;
        if (bad) break;
        int nskip = 0;
        for (int i = 0; i < ne; i++) nskip += skip[i];
        if (nskip == ne) {      /* tudo ja estava no arquivo: nao grava, e diz para seguir */
            long long line = 1;
            for (size_t k = 0; k < pos[0] && k < n; k++) if (b[k] == '\n') line++;
            snprintf(out, cap, "No change needed: %s already contains %s (line %lld), so this edit was already applied. Do not send it again; go on with the next step.",
                     abs, multi ? "the new text of every edit" : "new_string", line);
            break;
        }
        char what[4400];
        snprintf(what, sizeof what, "editar o arquivo %s (%d troca%s)", abs, total, total > 1 ? "s" : "");
        if (!agent_act(what, det ? det : "")) { snprintf(out, cap, "error: the user denied this action"); break; }
        if (!ct_f_save(abs, b, n, out, cap)) break;
        ct_seen_mark(abs, 0);
        const char *note = sn == 3 ? "\n[note: the file had other changes on disk since you last read it; this edit was applied to its current content. Read it again to see them.]" : "";
        size_t w = 0;
        long long shown = 0;
        for (int i = 0; i < ne; i++) {
            long long line = 1, nlines = 1;
            for (size_t k = 0; k < pos[i] && k < n; k++) if (b[k] == '\n') line++;
            for (const char *q = ed[i].ns; *q; q++) if (*q == '\n' && q[1]) nlines++;
            const int around = multi ? 1 : 3, most = multi ? 8 : 24;
            if (!i) {
                if (multi) w = (size_t)snprintf(out, cap, "The file %s has been updated (%d edits, %d replacement%s).%s\n", abs, ne, total, total > 1 ? "s" : "", note);
                else w = (size_t)snprintf(out, cap, "The file %s has been updated (%d %s, first at line %lld).%s\n", abs, total, ed[0].ins ? "insertion" : total > 1 ? "replacements" : "replacement", line, note);
            }
            long long from = line > around ? line - around : 1, to = line + nlines - 1 + around;
            if (to - from > most) to = from + most;
            if (multi && shown + (to - from) > 120) { if (w < cap) w += (size_t)snprintf(out + w, cap - w, "[the other edits are not shown]\n"); break; }
            shown += to - from + 1;
            if (multi && w < cap) w += (size_t)snprintf(out + w, cap - w, skip[i] ? "edit %d, line %lld (already in the file, nothing changed):\n" : "edit %d, line %lld:\n", i + 1, line);
            if (w < cap) w += ct_ctx_lines(b, n, from, to, out + w, cap - w);
        }
        if (w > 0 && w < cap && out[w - 1] == '\n') out[w - 1] = 0;
        if (notes.p && *notes.p) { w = strlen(out); if (w < cap) snprintf(out + w, cap - w, "\n[note: %s]", notes.p); }
        ct_noundo_note(out, cap);
        code_check(abs, 0, out, cap);
    } while (0);
    ct_ed_free(ed, ne);
    free(fp); free(b); free(det); free(notes.p);
}
