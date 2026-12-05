/* ---------- katana codebench forge: a fabrica de tarefas (mutantes e reescritas a partir das tarefas existentes) ----------
 * Toma as tarefas do codebench que tem solucao de referencia em arquivos (solution/ sem solve.sh e sem setup.py) e
 * monta o projeto correto (repo/ + solution/). Dele saem duas especies de tarefa nova, cada uma conferida pelos testes
 * escondidos da tarefa de origem:
 *  - mutante (<origem>.mNN): um defeito injetado num arquivo .py da solucao (troca de comparacao, troca de + e -, troca
 *    de and e or, erro de um, constante errada, separador errado, ramo removido, argumentos trocados; e combinacoes de
 *    dois). Fica so o mutante que compila, faz os testes escondidos falharem sem estourar o prazo, e cujo conjunto de
 *    testes que falham ainda nao apareceu naquele arquivo. O pedido e escrito como um usuario escreveria: o sintoma (o
 *    nome do teste que falha vira uma frase), as vezes o erro colado, as vezes o arquivo ou a funcao, em ingles ou
 *    portugues; nunca o conserto.
 *  - reescrita (<origem>.sNN): os corpos das funcoes de um arquivo viram `raise NotImplementedError`; o pedido diz o
 *    que o modulo faz (o pedido da tarefa de origem) e pede a implementacao.
 * O conserto de referencia (solution/) e o arquivo original. A familia de uma tarefa forjada e a da origem
 * (src/app/heldout.c): mutante de tarefa do portao e do portao tambem, e nunca vira treino.
 *
 *   katana codebench forge [--tasks 'a,b-*'] [--out PASTA] [--per-task N] [--combined N] [--seed S] [--no-spec]
 *   katana codebench forge --rate RUNS.jsonl [--out PASTA]     dificuldade de cada tarefa pela taxa de acerto do modelo base
 *
 * Saida padrao: ~/.katana/codebench/forged (uma pasta de codebench: tasks/<nome>/, usavel com --dir). Cada tarefa leva
 * forge.json (origem, especie, operadores, arquivo, linha, testes que falham, taxa de acerto e dificuldade). */

#ifndef _WIN32
typedef struct { int off, len; char rep[96]; const char *op; int line; } FgMut;
typedef struct { FgMut *m; int n; } FgMuts;

static uint64_t g_fg_rng;
static uint32_t fg_rand(void) { g_fg_rng ^= g_fg_rng << 13; g_fg_rng ^= g_fg_rng >> 7; g_fg_rng ^= g_fg_rng << 17; return (uint32_t)(g_fg_rng >> 11); }
static int fg_pick(int n) { return n > 0 ? (int)(fg_rand() % (uint32_t)n) : 0; }

static void fg_add(FgMuts *ms, int off, int len, const char *rep, const char *op, int line) {
    ms->m = realloc(ms->m, sizeof(FgMut) * (size_t)(ms->n + 1));
    FgMut *m = &ms->m[ms->n++];
    m->off = off; m->len = len; snprintf(m->rep, sizeof m->rep, "%s", rep); m->op = op; m->line = line;
}

static int fg_idch(char c) { return isalnum((unsigned char)c) || c == '_'; }

/* mascara do texto: 1 onde o caractere e codigo (fora de texto entre aspas e de comentario) */
static char *fg_codemask(const char *s, int n) {
    char *m = calloc((size_t)n + 1, 1);
    for (int i = 0; i < n; ) {
        if (s[i] == '#') { while (i < n && s[i] != '\n') i++; continue; }
        if (s[i] == '"' || s[i] == '\'') {
            const char q = s[i];
            if (i + 2 < n && s[i + 1] == q && s[i + 2] == q) {          /* aspas triplas */
                i += 3;
                while (i < n && !(s[i] == q && i + 2 < n && s[i + 1] == q && s[i + 2] == q)) { if (s[i] == '\\') i++; i++; }
                i += 3; continue;
            }
            i++;
            while (i < n && s[i] != q && s[i] != '\n') { if (s[i] == '\\') i++; i++; }
            i++; continue;
        }
        m[i] = 1; i++;
    }
    return m;
}

static int fg_line_of(const char *s, int off) { int l = 1; for (int i = 0; i < off; i++) l += s[i] == '\n'; return l; }
static int fg_indent(const char *l) { int k = 0; while (l[k] == ' ') k++; return k; }

/* todos os pontos de mutacao do arquivo */
static void fg_sites(const char *s, FgMuts *ms) {
    const int n = (int)strlen(s);
    char *cm = fg_codemask(s, n);
    for (int i = 0; i < n; i++) {
        if (!cm[i]) {
            /* separador errado: texto de um caractere de pontuacao */
            if ((s[i] == '"' || s[i] == '\'') && i + 2 < n && s[i + 2] == s[i] && (i == 0 || cm[i - 1]) && s[i + 1] != s[i]) {
                static const char *from = ",-_:;.|/", *to = ";_-;:,/|";
                const char *f = strchr(from, s[i + 1]);
                if (f && s[i + 1]) { char r[4] = { s[i], to[f - from], s[i], 0 }; fg_add(ms, i, 3, r, "const", fg_line_of(s, i)); }
            }
            continue;
        }
        const char c = s[i], d = i + 1 < n ? s[i + 1] : 0, p = i > 0 ? s[i - 1] : 0;
        const int line = 0;
        /* comparacoes */
        if (c == '<' && d == '=') { fg_add(ms, i, 2, "<", "cmp", line); i++; continue; }
        if (c == '>' && d == '=') { fg_add(ms, i, 2, ">", "cmp", line); i++; continue; }
        if (c == '=' && d == '=') { fg_add(ms, i, 2, "!=", "cmp", line); i++; continue; }
        if (c == '!' && d == '=') { fg_add(ms, i, 2, "==", "cmp", line); i++; continue; }
        if (c == '<' && d != '<' && p != '<') { fg_add(ms, i, 1, "<=", "cmp", line); continue; }
        if (c == '>' && d != '>' && p != '>' && p != '-') { fg_add(ms, i, 1, ">=", "cmp", line); continue; }
        /* + e - binarios (o anterior significativo e nome, numero ou fecha) */
        if ((c == '+' || c == '-') && d != '=' && d != '>') {
            int k = i - 1; while (k >= 0 && s[k] == ' ') k--;
            if (k >= 0 && (fg_idch(s[k]) || s[k] == ')' || s[k] == ']') && !(k >= 0 && (s[k] == 'e' || s[k] == 'E') && k > 0 && isdigit((unsigned char)s[k - 1]))) {
                fg_add(ms, i, 1, c == '+' ? "-" : "+", "arith", line);
            }
            continue;
        }
        /* and / or */
        if ((p == ' ') && !strncmp(s + i, "and ", 4)) { fg_add(ms, i, 3, "or", "bool", line); i += 2; continue; }
        if ((p == ' ') && !strncmp(s + i, "or ", 3)) { fg_add(ms, i, 2, "and", "bool", line); i += 1; continue; }
        /* numeros inteiros: erro de um (n+1, n-1) e constante errada (n*2, ate 1000) */
        if (isdigit((unsigned char)c) && !(p && (fg_idch(p) || p == '.'))) {
            int j = i; while (j < n && isdigit((unsigned char)s[j])) j++;
            if (j < n && (s[j] == '.' || s[j] == 'e' || s[j] == 'E' || s[j] == 'x' || s[j] == 'j' || fg_idch(s[j]))) { i = j - 1; continue; }
            const long v = strtol(s + i, NULL, 10);
            char r[40];
            snprintf(r, sizeof r, "%ld", v + 1); fg_add(ms, i, j - i, r, "off1", line);
            if (v > 0) { snprintf(r, sizeof r, "%ld", v - 1); fg_add(ms, i, j - i, r, "off1", line); }
            if (v >= 2 && v <= 1000) { snprintf(r, sizeof r, "%ld", v * 2); fg_add(ms, i, j - i, r, "const", line); }
            i = j - 1; continue;
        }
        /* argumentos trocados: nome(a, b) com dois argumentos simples, fora de def */
        if (c == '(' && p && fg_idch(p)) {
            int ls = i; while (ls > 0 && s[ls - 1] != '\n') ls--;
            const char *lp = s + ls; while (*lp == ' ') lp++;
            if (!strncmp(lp, "def ", 4) || !strncmp(lp, "class ", 6)) continue;
            int j = i + 1, a0 = j, comma = -1, ok = 1;
            for (; j < n && s[j] != ')'; j++) {
                if (!cm[j] && s[j] != '"' && s[j] != '\'') continue;
                if (s[j] == ',') { if (comma >= 0) { ok = 0; break; } comma = j; }
                else if (s[j] == '(' || s[j] == '[' || s[j] == '{' || s[j] == '=' || s[j] == '\n' || s[j] == '*' || s[j] == ':') { ok = 0; break; }
            }
            if (!ok || j >= n || comma < 0) continue;
            char a[64], b[64];
            int al = comma - a0, bs = comma + 1; while (bs < j && s[bs] == ' ') bs++;
            const int bl = j - bs;
            while (al > 0 && s[a0 + al - 1] == ' ') al--;
            if (al <= 0 || bl <= 0 || al >= 60 || bl >= 60) continue;
            snprintf(a, sizeof a, "%.*s", al, s + a0); snprintf(b, sizeof b, "%.*s", bl, s + bs);
            if (!strcmp(a, b)) continue;
            char r[96]; snprintf(r, sizeof r, "%s, %s", b, a);
            fg_add(ms, a0, j - a0, r, "args", line);
        }
    }
    /* ramos removidos: elif inteiro, ou if sem elif/else depois (cabecalho e corpo) */
    int lines_n = 0; int *lo = NULL;
    for (int i = 0; i <= n; i++) if (i == 0 || s[i - 1] == '\n') { lo = realloc(lo, sizeof(int) * (size_t)(lines_n + 1)); lo[lines_n++] = i; if (i == n) break; }
    for (int L = 0; L < lines_n; L++) {
        const char *l = s + lo[L]; const int ind = fg_indent(l);
        if (!cm[lo[L] + ind]) continue;
        const int is_elif = !strncmp(l + ind, "elif ", 5), is_if = !strncmp(l + ind, "if ", 3);
        if (!is_elif && !is_if) continue;
        int E = L + 1;
        while (E < lines_n) {
            const char *m = s + lo[E]; int k = fg_indent(m);
            if (m[k] == '\n' || m[k] == 0) { E++; continue; }
            if (k <= ind) break;
            E++;
        }
        const char *after = E < lines_n ? s + lo[E] : NULL;
        if (is_if && after) { const int k = fg_indent(after); if (k == ind && (!strncmp(after + k, "elif", 4) || !strncmp(after + k, "else", 4))) continue; }
        const int end = E < lines_n ? lo[E] : n;
        fg_add(ms, lo[L], end - lo[L], "", "branch", L + 1);
    }
    free(lo);
    for (int i = 0; i < ms->n; i++) if (!ms->m[i].line) ms->m[i].line = fg_line_of(s, ms->m[i].off);
    free(cm);
}

static char *fg_apply(const char *s, const FgMut *a, const FgMut *b) {      /* b pode ser NULL; nao se sobrepoem */
    if (b && b->off < a->off) { const FgMut *t = a; a = b; b = t; }
    Buf o = {0};
    buf_add(&o, s, (size_t)a->off); buf_str(&o, a->rep);
    const char *rest = s + a->off + a->len;
    if (b) { buf_add(&o, rest, (size_t)(s + b->off - rest)); buf_str(&o, b->rep); rest = s + b->off + b->len; }
    buf_str(&o, rest);
    return o.p ? o.p : strdup("");
}

/* nome da funcao em volta de um ponto (def mais proximo acima com recuo menor) */
static void fg_func_at(const char *s, int off, char *out, size_t cap) {
    out[0] = 0;
    int ls = off; while (ls > 0 && s[ls - 1] != '\n') ls--;
    int ind = fg_indent(s + ls);
    for (int p = ls; p > 0; ) {
        int q = p - 1; while (q > 0 && s[q - 1] != '\n') q--;
        const char *l = s + q; const int k = fg_indent(l);
        if (l[k] != '\n' && k < ind && !strncmp(l + k, "def ", 4)) {
            const char *nm = l + k + 4; size_t z = strcspn(nm, "(");
            snprintf(out, cap, "%.*s", (int)(z < cap ? z : cap - 1), nm); return;
        }
        if (l[k] != '\n' && k < ind) ind = k;
        p = q;
    }
}

/* corpos das funcoes viram raise NotImplementedError (menos os metodos __x__ e corpos de uma linha); nomes em fns */
static char *fg_stub(const char *s, Buf *fns, int *nstub) {
    Buf o = {0}; *nstub = 0;
    const char *p = s;
    while (*p) {
        const char *nl = strchr(p, '\n'); const char *ln_end = nl ? nl + 1 : p + strlen(p);
        const int ind = fg_indent(p);
        if (!strncmp(p + ind, "def ", 4) && strncmp(p + ind + 4, "__", 2)) {
            /* cabecalho ate o ':' do fim com parenteses fechados */
            const char *h = p; int depth = 0; const char *hend = NULL;
            for (const char *q = p; *q; q++) {
                if (*q == '(' || *q == '[') depth++;
                else if (*q == ')' || *q == ']') depth--;
                else if (*q == '\n' && depth == 0) { hend = q + 1; break; }
            }
            if (!hend) hend = p + strlen(p);
            /* corpo: linhas com recuo maior */
            const char *b = hend, *bend = hend; int body_ind = -1, stmts = 0;
            const char *doc_end = NULL;
            for (const char *q = b; *q; ) {
                const char *qe = strchr(q, '\n'); qe = qe ? qe + 1 : q + strlen(q);
                const int k = fg_indent(q);
                if (q[k] == '\n' || q[k] == 0) { q = qe; continue; }
                if (k <= ind) break;
                if (body_ind < 0) {
                    body_ind = k;
                    if (!strncmp(q + k, "\"\"\"", 3) || !strncmp(q + k, "'''", 3)) {       /* docstring fica */
                        const char *cl = strstr(q + k + 3, q[k] == '"' ? "\"\"\"" : "'''");
                        if (cl) { const char *ce = strchr(cl, '\n'); doc_end = ce ? ce + 1 : cl + strlen(cl); qe = doc_end; }
                    } else stmts++;
                } else stmts++;
                q = qe; bend = qe;
            }
            if (body_ind > 0 && stmts >= 2) {
                buf_add(&o, h, (size_t)(hend - h));
                if (doc_end) buf_add(&o, hend, (size_t)(doc_end - hend));
                for (int k = 0; k < body_ind; k++) buf_str(&o, " ");
                buf_str(&o, "raise NotImplementedError\n");
                const char *nm = p + ind + 4; const size_t z = strcspn(nm, "(");
                if (fns->n) buf_str(fns, ", ");
                buf_add(fns, nm, z); buf_str(fns, "()");
                (*nstub)++;
                /* linhas em branco do fim do corpo continuam separando */
                p = bend; continue;
            }
        }
        buf_add(&o, p, (size_t)(ln_end - p));
        p = ln_end;
    }
    return o.p ? o.p : strdup("");
}

/* testes que falharam (FAIL:/ERROR: test_x) e a primeira linha de erro, da saida do unittest */
static void fg_failures(const char *out, char *names, size_t ncap, char *err, size_t ecap) {
    names[0] = 0; err[0] = 0;
    for (const char *p = out; p && *p; ) {
        const char *nl = strchr(p, '\n'); const size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if ((!strncmp(p, "FAIL: ", 6) || !strncmp(p, "ERROR: ", 7))) {
            const char *t = strchr(p, ' ') + 1; const size_t z = strcspn(t, " \n");
            char nm[160]; snprintf(nm, sizeof nm, "%.*s", (int)(z < 150 ? z : 150), t);
            if (!strstr(names, nm) && strlen(names) + z + 2 < ncap) { if (names[0]) strcat(names, ","); strcat(names, nm); }
        }
        if (!err[0] && len > 5 && isupper((unsigned char)*p)) {       /* "NomeError: mensagem" */
            size_t k = 0; while (k < len && (isalnum((unsigned char)p[k]) || p[k] == '.' || p[k] == '_')) k++;
            if (k < len && p[k] == ':' && ((k >= 5 && !strncmp(p + k - 5, "Error", 5)) || (k >= 9 && !strncmp(p + k - 9, "Exception", 9))))
                snprintf(err, ecap, "%.*s", (int)(len < 160 ? len : 160), p);
        }
        p = nl ? nl + 1 : NULL;
    }
}

/* "test_merge_touching" -> "merge touching" */
static void fg_phrase(const char *test, char *out, size_t cap) {
    const char *t = !strncmp(test, "test_", 5) ? test + 5 : test;
    size_t k = 0;
    for (; *t && k + 1 < cap; t++) out[k++] = *t == '_' ? ' ' : *t;
    out[k] = 0;
    while (k && out[k - 1] == ' ') out[--k] = 0;
}

static void fg_instruction_mut(Buf *o, const char *file, const char *func, const char *fails, const char *err) {
    char first[160] = "", ph[200];
    snprintf(first, sizeof first, "%s", fails); char *c = strchr(first, ','); if (c) *c = 0;
    fg_phrase(first, ph, sizeof ph);
    const int pt = fg_pick(2), show_file = fg_pick(3) != 0, show_func = func[0] && fg_pick(3) == 0, show_err = err[0] && fg_pick(2);
    const int crash = err[0] && strncmp(err, "AssertionError", 14);
    char where[300] = "";
    if (show_func) snprintf(where, sizeof where, pt ? " (acho que em %s() de %s)" : " (probably in %s() in %s)", func, file);
    else if (show_file) snprintf(where, sizeof where, pt ? " no %s" : " in %s", file);
    char sym[400];
    if (pt) snprintf(sym, sizeof sym, crash ? "a verificacao \"%s\" quebra com erro" : "a verificacao \"%s\" da resultado errado", ph);
    else snprintf(sym, sizeof sym, crash ? "the \"%s\" check crashes" : "the \"%s\" check gives the wrong result", ph);
    char errs[260] = ""; if (show_err) snprintf(errs, sizeof errs, pt ? " O erro: `%s`." : " The error: `%s`.", err);
    static const char *en[] = {
        "Something broke%s after the last change: %s.%s Find the bug and fix it, keep everything else as it is.",
        "Bug report%s: %s.%s Please fix the code (not the tests).",
        "There is a regression%s: %s.%s Track it down and fix it.",
        "Users say that %2$s%1$s.%3$s Can you find out why and fix it?" };
    static const char *ptx[] = {
        "Alguma coisa quebrou%s depois da ultima mudanca: %s.%s Acha o bug e corrige, sem mexer no resto.",
        "Ta com bug%s: %s.%s Corrige pra mim? So o codigo, nao os testes.",
        "Regressao%s: %s.%s Descobre o motivo e arruma.",
        "Me avisaram que %2$s%1$s.%3$s Ve o que e e conserta." };
    char text[1400];
    const int v = fg_pick(4);
    snprintf(text, sizeof text, pt ? ptx[v] : en[v], where, sym, errs);
    buf_str(o, text); buf_str(o, "\n");
}

/* o pedido da origem descreve o modulo, mas tambem o defeito antigo: as frases do defeito ("Currently ...", "Fix it.",
   "Hoje ...") saem; o que o modulo deve fazer fica */
static char *fg_spec_text(const char *in) {
    static const char *bugw[] = { "Fix it", "fix it", "Currently", "currently", "Right now", "right now", "Today", "today", "At the moment", "is broken", "Corrige",
                                  "corrige", "Hoje", "hoje", "Agora ", "agora ", "Arruma", "arruma", "Conserta", "conserta", NULL };
    Buf o = {0};
    const char *p = in;
    while (*p) {
        const char *e = p;
        while (*e && !((*e == '.' || *e == '!' || *e == '?') && (e[1] == ' ' || e[1] == 0))) e++;
        if (*e) e++;
        char sent[2000]; snprintf(sent, sizeof sent, "%.*s", (int)(e - p), p);
        int bug = 0; for (int i = 0; bugw[i]; i++) if (strstr(sent, bugw[i])) bug = 1;
        if (!bug) buf_str(&o, sent);
        p = e; while (*p == ' ') { if (!bug && o.n) buf_str(&o, " "); p++; }
    }
    while (o.n && o.p[o.n - 1] == ' ') o.p[--o.n] = 0;
    return o.p ? o.p : strdup(in);
}

static void fg_instruction_spec(Buf *o, const char *file, const char *fns, const char *orig) {
    const int pt = fg_pick(2), v = fg_pick(2);
    char text[3000];
    if (pt) snprintf(text, sizeof text, v ? "Em %s sobraram so as assinaturas: %s levantam NotImplementedError. Reescreve a implementacao. O que o modulo tem que fazer: %s"
                                          : "Perdi o corpo das funcoes %s de %s (so tem raise NotImplementedError). Implementa de novo. Descricao: %s",
                     v ? file : fns, v ? fns : file, orig);
    else snprintf(text, sizeof text, v ? "In %s only the signatures are left: %s raise NotImplementedError. Write the implementation. What the module must do: %s"
                                       : "The bodies of %s in %s were lost (they just raise NotImplementedError). Implement them again. Description: %s",
                  v ? file : fns, v ? fns : file, orig);
    buf_str(o, text); buf_str(o, "\n");
}

static int fg_write(const char *path, const char *s) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    const size_t n = strlen(s); const int ok = fwrite(s, 1, n, f) == n;
    fclose(f); return ok ? 0 : -1;
}
static void fg_mkdirs(const char *path) {                                   /* mkdir -p do diretorio do arquivo */
    char t[4096]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(t, 0777); *p = '/'; }
}

/* .py da solucao (relativos), menos __init__.py e testes */
static int fg_pyfiles(const char *dir, const char *rel, char ***out, int n) {
    char p[2600]; snprintf(p, sizeof p, "%s%s%s", dir, rel[0] ? "/" : "", rel);
    DIR *d = opendir(p); if (!d) return n;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char r[1200]; snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", de->d_name);
        char full[2600]; snprintf(full, sizeof full, "%s/%s", dir, r);
        if (cb_isdir(full)) { if (strcmp(de->d_name, "tests")) n = fg_pyfiles(dir, r, out, n); continue; }
        const size_t l = strlen(de->d_name);
        if (l < 4 || strcmp(de->d_name + l - 3, ".py") || !strcmp(de->d_name, "__init__.py") || !strncmp(de->d_name, "test", 4)) continue;
        *out = realloc(*out, sizeof(char *) * (size_t)(n + 1)); (*out)[n++] = strdup(r);
    }
    closedir(d);
    if (n > 1) qsort(*out, (size_t)n, sizeof(char *), cb_cmp_str);
    return n;
}

/* roda os testes escondidos da origem numa copia do projeto com um arquivo trocado; 1 passou, 0 falhou, -1 nao compila ou estourou o prazo */
static int fg_check(const CbOpt *src, const char *name, const char *corr, const char *rel, const char *text, Buf *out) {
    char w[1100];
    if (cb_mkdtemp("cbf_", w, sizeof w)) return -1;
    cb_copy_tree(corr, w);
    char fp[2600]; snprintf(fp, sizeof fp, "%s/%s", w, rel);
    int rc = -1;
    if (!text || !fg_write(fp, text)) {
        CbRes r; char **e = cb_env_new();
        char *av[] = { (char *)src->python, "-c", "import ast,sys; ast.parse(open(sys.argv[1], encoding='utf-8').read())", fp, NULL };
        cb_exec(av, w, e, NULL, 20, &r); cb_env_free(e);
        const int compiles = r.rc == 0 && !r.timed_out; cb_res_free(&r);
        if (compiles) {
            CbCtx c; memset(&c, 0, sizeof c); char tail[700];
            Buf full = {0};
            const int pass = cb_hidden_full(src, w, name, &c, tail, sizeof tail, &full);
            if (full.p && !strcmp(full.p, "hidden tests timed out")) rc = -1; else rc = pass;
            if (out) { if (full.p) buf_str(out, full.p); }
            free(full.p);
        }
    }
    cb_rmtree(w);
    return rc;
}

static void fg_meta(const char *path, const char *source, const char *kind, const char *ops, const char *file, int line, const char *fails, unsigned seed,
                    int runs, int passes) {
    Buf j = {0}; char num[200];
    buf_str(&j, "{\"source\": "); cb_json_str(&j, source);
    buf_str(&j, ", \"kind\": "); cb_json_str(&j, kind);
    buf_str(&j, ", \"ops\": "); cb_json_str(&j, ops);
    buf_str(&j, ", \"file\": "); cb_json_str(&j, file);
    snprintf(num, sizeof num, ", \"line\": %d", line); buf_str(&j, num);
    buf_str(&j, ", \"fails\": "); cb_json_str(&j, fails);
    snprintf(num, sizeof num, ", \"seed\": %u, \"runs\": %d", seed, runs); buf_str(&j, num);
    if (runs) {
        const double r = (double)passes / runs;
        snprintf(num, sizeof num, ", \"solve_rate\": %.3f, \"difficulty\": \"%s\"}\n", r, r >= 0.9 ? "easy" : r >= 0.5 ? "medium" : r >= 0.1 ? "hard" : "unsolved");
    } else snprintf(num, sizeof num, ", \"solve_rate\": null, \"difficulty\": null}\n");
    buf_str(&j, num);
    fg_write(path, j.p);
    free(j.p);
}

/* grava a tarefa: repo = projeto correto com o arquivo trocado; hidden = o da origem; solution = o arquivo original */
static int fg_emit(const CbOpt *src, const char *outdir, const char *name, const char *source, const char *corr, const char *rel, const char *text,
                   const char *orig, const char *instr) {
    char td[2600], p[2800];
    snprintf(td, sizeof td, "%s/tasks/%s", outdir, name);
    cb_rmtree(td); mkdir(td, 0777);
    snprintf(p, sizeof p, "%s/repo", td); mkdir(p, 0777); cb_copy_tree(corr, p);
    snprintf(p, sizeof p, "%s/repo/%s", td, rel); if (fg_write(p, text)) return -1;
    snprintf(p, sizeof p, "%s/solution/%s", td, rel); fg_mkdirs(p); if (fg_write(p, orig)) return -1;
    char hs[2600]; snprintf(hs, sizeof hs, "%s/tasks/%s/hidden", src->dir, source);
    snprintf(p, sizeof p, "%s/hidden", td); mkdir(p, 0777); cb_copy_tree(hs, p);
    snprintf(p, sizeof p, "%s/instruction.md", td); return fg_write(p, instr);
}

typedef struct { int tried, kept, nocompile, survived, timeout, dup; } FgStat;

static void fg_forge_one(const CbOpt *o, const char *outdir, const char *source, int per_task, int ncomb, unsigned seed, int with_spec, FgStat *fs) {
    char base[2600], t[2800];
    snprintf(base, sizeof base, "%s/tasks/%s", o->dir, source);
    snprintf(t, sizeof t, "%s/setup.py", base); if (cb_exists(t)) return;
    snprintf(t, sizeof t, "%s/solution/solve.sh", base); if (cb_exists(t)) return;
    snprintf(t, sizeof t, "%s/solution", base); if (!cb_isdir(t)) return;
    char **files = NULL; const int nf = fg_pyfiles(t, "", &files, 0);
    if (!nf) { free(files); return; }
    char corr[1100];
    if (cb_mkdtemp("cbf_corr_", corr, sizeof corr)) { for (int i = 0; i < nf; i++) free(files[i]); free(files); return; }
    snprintf(t, sizeof t, "%s/repo", base); cb_copy_tree(t, corr);
    snprintf(t, sizeof t, "%s/solution", base); cb_copy_tree(t, corr);
    if (fg_check(o, source, corr, files[0], NULL, NULL) != 1) {
        printf("%-20s skipped: the reference project does not pass its hidden tests\n", source);
        cb_rmtree(corr); for (int i = 0; i < nf; i++) free(files[i]); free(files); return;
    }
    /* apaga as tarefas forjadas antigas desta origem na saida */
    { char td[2600]; snprintf(td, sizeof td, "%s/tasks", outdir); DIR *d = opendir(td);
      if (d) { struct dirent *de; const size_t sl = strlen(source);
               while ((de = readdir(d))) if (!strncmp(de->d_name, source, sl) && de->d_name[sl] == '.') { char x[2900]; snprintf(x, sizeof x, "%s/%s", td, de->d_name); cb_rmtree(x); }
               closedir(d); } }
    char *orig_instr = NULL;
    { snprintf(t, sizeof t, "%s/instruction.md", base); char *r = cb_slurp(t, NULL); Buf b = {0}; cb_collapse_ws(r ? r : "", &b); free(r);
      orig_instr = fg_spec_text(b.p ? b.p : ""); free(b.p); }
    int kept = 0, num = 0;
    typedef struct { int file; FgMut m; char fails[600]; } FgKept;
    FgKept *kp = NULL; int nk = 0;
    char **sigs = NULL; int nsig = 0;
    for (int fi = 0; fi < nf && kept < per_task; fi++) {
        char fp[2800]; snprintf(fp, sizeof fp, "%s/%s", corr, files[fi]);
        char *src = cb_slurp(fp, NULL); if (!src) continue;
        FgMuts ms = {0}; fg_sites(src, &ms);
        /* ordem: embaralhada, depois intercalada por operador (variedade antes de quantidade) */
        for (int i = ms.n - 1; i > 0; i--) { const int j = fg_pick(i + 1); FgMut x = ms.m[i]; ms.m[i] = ms.m[j]; ms.m[j] = x; }
        static const char *ops[] = { "cmp", "off1", "branch", "arith", "args", "bool", "const" };
        int *used = calloc((size_t)ms.n + 1, sizeof(int)); int left = ms.n;
        const int quota = (per_task - kept + (nf - fi) - 1) / (nf - fi);          /* reparte entre os arquivos */
        int kept_here = 0;
        while (left > 0 && kept_here < quota) {
            int progressed = 0;
            for (int oi = 0; oi < 7 && kept_here < quota; oi++) {
                int pick = -1;
                for (int i = 0; i < ms.n; i++) if (!used[i] && !strcmp(ms.m[i].op, ops[oi])) { pick = i; break; }
                if (pick < 0) continue;
                used[pick] = 1; left--; progressed = 1; fs->tried++;
                char *mt = fg_apply(src, &ms.m[pick], NULL);
                Buf out = {0};
                const int r = fg_check(o, source, corr, files[fi], mt, &out);
                if (r == -1) { if (out.p && strstr(out.p, "timed out")) fs->timeout++; else fs->nocompile++; }
                else if (r == 1) fs->survived++;
                else {
                    char fails[600], err[200]; fg_failures(out.p ? out.p : "", fails, sizeof fails, err, sizeof err);
                    char sig[900]; snprintf(sig, sizeof sig, "%s|%s", files[fi], fails);
                    int dup = 0; for (int k = 0; k < nsig; k++) if (!strcmp(sigs[k], sig)) dup = 1;
                    if (dup || !fails[0]) fs->dup++;
                    else {
                        sigs = realloc(sigs, sizeof(char *) * (size_t)(nsig + 1)); sigs[nsig++] = strdup(sig);
                        char name[400], func[100]; snprintf(name, sizeof name, "%s.m%02d", source, ++num);
                        fg_func_at(src, ms.m[pick].off, func, sizeof func);
                        Buf in = {0}; fg_instruction_mut(&in, files[fi], func, fails, err);
                        if (!fg_emit(o, outdir, name, source, corr, files[fi], mt, src, in.p)) {
                            char mp[2800]; snprintf(mp, sizeof mp, "%s/tasks/%s/forge.json", outdir, name);
                            fg_meta(mp, source, "mutant", ms.m[pick].op, files[fi], ms.m[pick].line, fails, seed, 0, 0);
                            printf("%-20s %-7s %s:%d  fails %s\n", name, ms.m[pick].op, files[fi], ms.m[pick].line, fails);
                            kp = realloc(kp, sizeof(FgKept) * (size_t)(nk + 1)); kp[nk].file = fi; kp[nk].m = ms.m[pick]; snprintf(kp[nk].fails, sizeof kp[nk].fails, "%s", fails); nk++;
                            kept++; kept_here++; fs->kept++;
                        }
                        free(in.p);
                    }
                }
                free(out.p); free(mt);
            }
            if (!progressed) break;
        }
        free(used); free(ms.m); free(src);
    }
    /* combinados: dois defeitos ja aceitos no mesmo arquivo, em pontos que nao se tocam */
    for (int c = 0, tries = 0; c < ncomb && nk >= 2 && tries < 40; tries++) {
        const int a = fg_pick(nk), b = fg_pick(nk);
        if (a == b || kp[a].file != kp[b].file) continue;
        const FgMut *ma = &kp[a].m, *mb = &kp[b].m;
        if (!(ma->off + ma->len <= mb->off || mb->off + mb->len <= ma->off)) continue;
        char fp[2800]; snprintf(fp, sizeof fp, "%s/%s", corr, files[kp[a].file]);
        char *src = cb_slurp(fp, NULL); if (!src) break;
        char *mt = fg_apply(src, ma, mb);
        Buf out = {0}; fs->tried++;
        if (fg_check(o, source, corr, files[kp[a].file], mt, &out) == 0) {
            char fails[600], err[200]; fg_failures(out.p ? out.p : "", fails, sizeof fails, err, sizeof err);
            char name[400], func[100], ops2[64]; snprintf(name, sizeof name, "%s.m%02d", source, ++num);
            snprintf(ops2, sizeof ops2, "%s+%s", ma->op, mb->op);
            fg_func_at(src, ma->off, func, sizeof func);
            Buf in = {0}; fg_instruction_mut(&in, files[kp[a].file], func, fails, err);
            if (!fg_emit(o, outdir, name, source, corr, files[kp[a].file], mt, src, in.p)) {
                char mp[2800]; snprintf(mp, sizeof mp, "%s/tasks/%s/forge.json", outdir, name);
                fg_meta(mp, source, "mutant", ops2, files[kp[a].file], ma->line, fails, seed, 0, 0);
                printf("%-20s %-7s %s:%d+%d  fails %s\n", name, ops2, files[kp[a].file], ma->line, mb->line, fails);
                c++; fs->kept++;
            }
            free(in.p);
        }
        free(out.p); free(mt); free(src);
    }
    /* reescrita: o maior arquivo da solucao com pelo menos uma funcao de corpo de duas linhas ou mais */
    if (with_spec) {
        int best = -1; size_t bl = 0;
        for (int fi = 0; fi < nf; fi++) {
            char fp[2800]; snprintf(fp, sizeof fp, "%s/%s", corr, files[fi]);
            char *s = cb_slurp(fp, NULL); if (!s) continue;
            Buf fn = {0}; int ns = 0; char *st = fg_stub(s, &fn, &ns);
            if (ns && strlen(s) > bl && strlen(s) < 8000) { bl = strlen(s); best = fi; }
            free(st); free(fn.p); free(s);
        }
        if (best >= 0) {
            char fp[2800]; snprintf(fp, sizeof fp, "%s/%s", corr, files[best]);
            char *s = cb_slurp(fp, NULL);
            Buf fn = {0}; int ns = 0; char *st = fg_stub(s, &fn, &ns);
            Buf out = {0}; fs->tried++;
            if (fg_check(o, source, corr, files[best], st, &out) == 0) {
                char fails[600], err[200]; fg_failures(out.p ? out.p : "", fails, sizeof fails, err, sizeof err);
                char name[400]; snprintf(name, sizeof name, "%s.s01", source);
                Buf in = {0}; fg_instruction_spec(&in, files[best], fn.p ? fn.p : "", orig_instr);
                if (!fg_emit(o, outdir, name, source, corr, files[best], st, s, in.p)) {
                    char mp[2800]; snprintf(mp, sizeof mp, "%s/tasks/%s/forge.json", outdir, name);
                    fg_meta(mp, source, "spec", "stub", files[best], 0, fails, seed, 0, 0);
                    printf("%-20s %-7s %s  stubs %s\n", name, "spec", files[best], fn.p ? fn.p : "");
                    fs->kept++;
                }
                free(in.p);
            }
            free(out.p); free(st); free(fn.p); free(s);
        }
    }
    for (int k = 0; k < nsig; k++) free(sigs[k]);
    free(sigs); free(kp); free(orig_instr);
    cb_rmtree(corr);
    for (int i = 0; i < nf; i++) free(files[i]);
    free(files);
}

/* dificuldade: taxa de acerto de cada tarefa num arquivo de resultados (codebench run), gravada no forge.json */
static int fg_rate(const char *runs, const char *outdir) {
    CbRecs rs; cb_load_all(runs, &rs);
    if (!rs.n) { fprintf(stderr, "forge: %s vazio ou ilegivel\n", runs); return 1; }
    int done = 0;
    for (int i = 0; i < rs.n; i++) {
        const char *t = cb_str(&rs.r[i].o, "task"); if (!t) continue;
        int seen = 0; for (int k = 0; k < i; k++) { const char *u = cb_str(&rs.r[k].o, "task"); if (u && !strcmp(u, t)) seen = 1; }
        if (seen) continue;
        int runs_n = 0, pass = 0;
        for (int k = i; k < rs.n; k++) {
            const char *u = cb_str(&rs.r[k].o, "task");
            if (!u || strcmp(u, t) || cb_num(&rs.r[k].o, "skipped", 0) != 0) continue;
            runs_n++; pass += cb_num(&rs.r[k].o, "passed", 0) != 0;
        }
        char mp[2800]; snprintf(mp, sizeof mp, "%s/tasks/%s/forge.json", outdir, t);
        char *m = cb_slurp(mp, NULL); if (!m || !runs_n) { free(m); continue; }
        CbObj ob;
        if (cb_parse_obj(m, &ob)) {
            const char *src = cb_str(&ob, "source"), *kind = cb_str(&ob, "kind"), *ops = cb_str(&ob, "ops"), *file = cb_str(&ob, "file"), *fails = cb_str(&ob, "fails");
            fg_meta(mp, src ? src : "", kind ? kind : "", ops ? ops : "", file ? file : "", (int)cb_num(&ob, "line", 0), fails ? fails : "", (unsigned)cb_num(&ob, "seed", 0), runs_n, pass);
            printf("%-20s %d/%d\n", t, pass, runs_n);
            done++;
            cb_obj_free(&ob);
        }
        free(m);
    }
    cb_free_recs(&rs);
    printf("%d forged tasks rated\n", done);
    return 0;
}

static int cb_forge_main(CbOpt *o, const char *out, int per_task, int ncomb, unsigned seed, int with_spec, const char *rate) {
    char outdir[2400];
    if (out) snprintf(outdir, sizeof outdir, "%s", out);
    else { const char *h = getenv("HOME"); snprintf(outdir, sizeof outdir, "%s/.katana/codebench/forged", h ? h : "."); }
    if (rate) return fg_rate(rate, outdir);
    { char t[2600]; snprintf(t, sizeof t, "%s/tasks/x", outdir); fg_mkdirs(t); }
    char **names; const int n = cb_select(o, &names);
    if (!n) { fprintf(stderr, "forge: nenhuma tarefa de origem em %s/tasks\n", o->dir); return 1; }
    g_cb_hidden_tmo = 20;                                         /* mutante em laco infinito: prazo curto */
    HoList ho; const int have_ho = ho_load(o->dir, &ho);
    FgStat fs; memset(&fs, 0, sizeof fs);
    int sources = 0;
    for (int i = 0; i < n; i++) {
        if (strchr(names[i], '.')) { free(names[i]); continue; }   /* tarefa ja forjada nao vira origem */
        g_fg_rng = 0x9E3779B97F4A7C15ULL ^ seed;
        for (const char *p = names[i]; *p; p++) { g_fg_rng ^= (unsigned char)*p; g_fg_rng *= 1099511628211ULL; }
        if (!g_fg_rng) g_fg_rng = 1;
        const int before = fs.kept;
        fg_forge_one(o, outdir, names[i], per_task, ncomb, seed, with_spec, &fs);
        if (fs.kept > before) { sources++; if (have_ho && ho_is_heldout(&ho, names[i])) printf("%-20s (gate family: these tasks are held out, never training data)\n", names[i]); }
        free(names[i]);
    }
    free(names);
    if (have_ho) ho_free(&ho);
    printf("forge: %d tasks from %d sources in %s/tasks; %d candidates tried: %d kept, %d did not compile, %d survived the hidden tests, %d timed out, %d duplicates\n",
           fs.kept, sources, outdir, fs.tried, fs.kept, fs.nocompile, fs.survived, fs.timeout, fs.dup);
    return 0;
}
#endif
