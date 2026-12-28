/* ---------- audit/lex.c: do texto para tokens iguais em todas as linguagens ----------
 * Duas simplificacoes fazem um so percurso (flow.c) servir a todas: (1) texto com interpolacao vira concatenacao entre parenteses:
 * f"a {x} b" -> ("a " + (x) + " b"); (2) o bloco por recuo do Python e o fim de linha de JS, Kotlin e Go viram { } e ;. Fora disso o token aponta
 * para o texto original. Em #if/#else fica um ramo so (o que nao e do Windows). */
typedef struct { SxFile *f; int L, nl, *stk, ns, cs, line; const char *base; int last; } SxLx;
static int sx_ender(const SxLx *x, const SxTok *p) {      /* p pode terminar uma instrucao? */
    if (p->t == T_NUM || p->t == T_STR) return 1;
    if (p->t == T_ID) return !sx_word("return typeof new in of instanceof else do case throw delete void await extends import from export const let var async function class yield default if while for try finally static public private get set as is val fun override package", p->s, p->n) || (sx_word("return", p->s, p->n) && x->L != CL_KT);
    return p->op == O1(')') || p->op == O1(']') || p->op == O1('}') || p->op == O2('+', '+') || p->op == O2('-', '-');
}
static void sx_tok(SxLx *x, int t, const char *s, size_t n, uint32_t op, int q) {
    SxFile *f = x->f; const int L = x->L;
    if (x->nl && f->nt && t && op != O1(';') && x->last >= 0) {      /* fim de instrucao sem ponto e virgula */
        const SxTok *p = &f->tk[f->nt - 1]; const char top = x->ns ? f->tk[x->stk[x->ns - 1]].s[0] : '{';
        if (top == '{' && (sx_js(L) || L == CL_KT || L == CL_GO) && sx_ender(x, p)) {
            int cont = 0;
            if (L != CL_GO) {
                if (t == T_P) cont = op != O1('}') && op != O1('@') && op != O1('!') && op != O1('~') && op != O2('+', '+') && op != O2('-', '-') && !(op == O1('{') && p->op != O1(')')) && !(op == O1('[') && L == CL_KT) && !(op == O1('(') && p->op == O1('}'));
                else if (t == T_ID) cont = sx_word("in instanceof of else catch finally as is", s, n) || (p->op == O1('}') && sx_word("while", s, n) && 0);
                else if (t == T_STR && q == '`' && p->t == T_ID) cont = 1;
                if (!cont && p->op == O1(')')) {      /* if (x)<fim de linha>instrucao */
                    int d = 0, k = f->nt - 1; for (; k >= 0; k--) { if (f->tk[k].op == O1(')')) d++; else if (f->tk[k].op == O1('(') && --d == 0) break; }
                    if (k > 0 && f->tk[k - 1].t == T_ID && sx_word("if while for with", f->tk[k - 1].s, f->tk[k - 1].n)) cont = 1;
                }
            }
            if (!cont) { SxTok *k = SX_PUSH(f->tk, f->nt, f->ct); k->s = ";"; k->n = 1; k->t = T_P; k->op = O1(';'); k->line = f->tk[f->nt - 2].line; k->off = f->tk[f->nt - 2].off + f->tk[f->nt - 2].n; k->mt = -1; }
        }
    }
    SxTok *k = SX_PUSH(f->tk, f->nt, f->ct);
    k->s = s; k->n = (uint32_t)n; k->t = (uint8_t)t; k->op = op; k->q = (uint8_t)q; k->line = x->line; k->nl = (uint8_t)x->nl; k->mt = -1; k->off = s >= f->text && s <= f->text + f->n ? (uint32_t)(s - f->text) : f->nt > 1 ? f->tk[f->nt - 2].off : 0;
    x->nl = 0; x->last = f->nt - 1;
    if (op == O1('(') || op == O1('[') || op == O1('{')) { int *p = SX_PUSH(x->stk, x->ns, x->cs); *p = f->nt - 1; }
    else if (op == O1(')') || op == O1(']') || op == O1('}')) {
        const char w = op == O1(')') ? '(' : op == O1(']') ? '[' : '{'; int i = x->ns - 1; while (i >= 0 && f->tk[x->stk[i]].s[0] != w) i--;
        if (i >= 0) { for (int z = x->ns - 1; z > i; z--) f->tk[x->stk[z]].mt = f->nt - 1; f->tk[x->stk[i]].mt = f->nt - 1; f->tk[f->nt - 1].mt = x->stk[i]; x->ns = i; }
    }
}
#define SX_OP(s1) sx_tok(x, T_P, s1, 1, O1(*(s1)), 0)
static void sx_lex(SxLx *x, size_t a, size_t b);
/* texto interpolado: kind 1 = ${expr} (JS, Kotlin), 2 = {expr} (Python, C#), 3 = $var e {$expr} (PHP), 4 = $var e ${expr} (Kotlin) */
static void sx_interp(SxLx *x, size_t a, size_t b, int kind, int q) {
    const char *t = x->f->text; size_t s = a, i = a; int any = 0;
    #define SX_PIECE(e) do { if (!any) { SX_OP("("); any = 1; sx_tok(x, T_STR, t + s, (e) - s, 0, q); } else if ((e) > s) { SX_OP("+"); sx_tok(x, T_STR, t + s, (e) - s, 0, q); } } while (0)
    while (i < b) {
        const char c = t[i];
        if (c == '\\' && kind != 2) { i += 2; continue; }
        if (kind == 2 && (c == '{' || c == '}') && i + 1 < b && t[i + 1] == c) { i += 2; continue; }
        size_t e0 = 0, e1 = 0, nx = 0;
        if ((kind == 1 || kind == 4) && c == '$' && i + 1 < b && t[i + 1] == '{') e0 = i + 2;
        else if (kind == 2 && c == '{') e0 = i + 1;
        else if (kind == 3 && c == '{' && i + 1 < b && t[i + 1] == '$') e0 = i + 1;
        if (e0) { int d = 1; for (e1 = e0; e1 < b; e1++) { if (t[e1] == '{') d++; else if (t[e1] == '}' && !--d) break; } nx = e1 + 1; if (kind == 2) { size_t z = e0; int p = 0; for (; z < e1; z++) { if (strchr("([{", t[z])) p++; else if (strchr(")]}", t[z])) p--; else if (!p && ((t[z] == '!' && z + 1 < e1 && t[z + 1] != '=') || (t[z] == ':' && t[z + 1] != ':'))) break; } e1 = z; } }
        else if ((kind == 3 || kind == 4) && c == '$' && i + 1 < b && (isalpha((unsigned char)t[i + 1]) || t[i + 1] == '_')) {
            e0 = kind == 3 ? i : i + 1; e1 = i + 1; while (e1 < b && (isalnum((unsigned char)t[e1]) || t[e1] == '_')) e1++;
            if (kind == 3 && e1 < b && t[e1] == '[') { while (e1 < b && t[e1] != ']') e1++; if (e1 < b) e1++; }
            else if (kind == 3 && e1 + 2 < b && t[e1] == '-' && t[e1 + 1] == '>' && isalpha((unsigned char)t[e1 + 2])) { e1 += 2; while (e1 < b && (isalnum((unsigned char)t[e1]) || t[e1] == '_')) e1++; }
            nx = e1;
        }
        if (!e0) { if (c == '\n') x->line++; i++; continue; }
        SX_PIECE(i); SX_OP("+"); SX_OP("("); const int sl = x->line, onl = x->nl; x->nl = 0; sx_lex(x, e0, e1); x->line = sl; x->nl = onl;
        for (size_t z = i; z < nx && z < b; z++) if (t[z] == '\n') x->line++;
        SX_OP(")"); i = s = nx;
    }
    if (any) { if (b > s) { SX_OP("+"); sx_tok(x, T_STR, t + s, b - s, 0, q); } SX_OP(")"); } else sx_tok(x, T_STR, t + a, b > a ? b - a : 0, 0, q);
    #undef SX_PIECE
}
static void sx_sup(SxLx *x, const char *s, size_t n) {      /* comentario "audit:ignore [regra]" */
    const char *p = sx_cistr(s, n, "audit:ignore"); if (!p) return;
    SxFile *f = x->f; p += 12; while (p < s + n && *p == ' ') p++;
    size_t l = 0; while (p + l < s + n && (isalnum((unsigned char)p[l]) || p[l] == '-' || p[l] == ',')) l++;
    if (f->nsup == f->csup) { f->csup = f->csup ? f->csup * 2 : 8; f->sup = (int *)realloc(f->sup, sizeof(int) * (size_t)f->csup); f->supr = (const char **)realloc(f->supr, sizeof(char *) * (size_t)f->csup); }
    f->supr[f->nsup] = sx_in(p, l); f->sup[f->nsup++] = x->line;
}
static size_t sx_skipif(SxLx *x, size_t i, size_t b, int toelse) {      /* pula ate #else/#elif (toelse) ou ate #endif do mesmo nivel; devolve o fim daquela linha */
    const char *t = x->f->text; int d = 0;
    while (i < b) {
        size_t e = i; while (e < b && t[e] != '\n') e++;
        size_t k = i; while (k < e && isspace((unsigned char)t[k])) k++;
        if (k < e && t[k] == '#') { k++; while (k < e && t[k] == ' ') k++;
            if (!strncmp(t + k, "if", 2)) d++; else if (!strncmp(t + k, "endif", 5)) { if (!d--) return e; } else if (!d && toelse && !strncmp(t + k, "el", 2)) return e; }
        if (e < b) x->line++;
        i = e + 1;
    }
    return b;
}
static size_t sx_directive(SxLx *x, size_t i, size_t b) {
    const char *t = x->f->text; size_t k = i + 1; while (k < b && (t[k] == ' ' || t[k] == '\t')) k++;
    size_t e = k; int nl = 0; while (e < b && t[e] != '\n') { if (t[e] == '\\' && e + 1 < b && t[e + 1] == '\n') { e += 2; nl++; continue; } e++; }
    if (!strncmp(t + k, "define", 6)) {
        size_t s = k + 6; while (s < e && isspace((unsigned char)t[s])) s++;
        size_t n = s; while (n < e && (isalnum((unsigned char)t[n]) || t[n] == '_')) n++;
        if (n > s && n < e && (t[n] == ' ' || t[n] == '\t')) {
            const char *nm = sx_in(t + s, n - s); SxMac *m = NULL; for (int j = 0; j < X->nmac; j++) if (X->mac[j].k == nm) m = &X->mac[j];
            while (n < e && isspace((unsigned char)t[n])) n++;
            size_t z = n; while (z < e && !(t[z] == '/' && (t[z + 1] == '*' || t[z + 1] == '/'))) z++;
            while (z > n && isspace((unsigned char)t[z - 1])) z--;
            if (!m) { m = SX_PUSH(X->mac, X->nmac, X->cmac); m->k = nm; m->body = t + n; m->nb = z - n; } else if (m->nb != z - n || memcmp(m->body, t + n, z - n)) m->state = 2;      /* dois valores: desconhecido */
        }
    } else if (!strncmp(t + k, "if", 2)) {
        const char *c = sx_cistr(t + k, e - k, "_WIN32"); if (!c) c = sx_cistr(t + k, e - k, "_MSC_VER"); if (!c) c = sx_cistr(t + k, e - k, "_WIN64");
        const int neg = !strncmp(t + k, "ifndef", 6) || sx_cistr(t + k, e - k, "!def") != NULL; const char *z = t + k + 2; while (z < t + e && *z == ' ') z++;
        if ((c && !neg) || (*z == '0' && !isalnum((unsigned char)z[1]))) { x->line += nl + 1; const size_t r = sx_skipif(x, e + 1, b, 1); return r; }
    } else if (!strncmp(t + k, "el", 2)) { x->line += nl + 1; return sx_skipif(x, e + 1, b, 0); }
    x->line += nl; return e;
}
static void sx_lex(SxLx *x, size_t a, size_t b) {
    SxFile *f = x->f; const char *t = f->text; const int L = x->L, py = L == CL_PY, js = sx_js(L), php = L == CL_PHP;
    int ind[64], ni = 0, bol = a == 0; ind[0] = 0; const int top = a == 0; size_t i = a; int html = (php || L == CL_HTML) && top;
    while (i < b) {
        const char c = t[i];
        if (html) {      /* fora do codigo: pula ate <?php, <?= ou <script> */
            if (c == '\n') x->line++;
            if (php && c == '<' && i + 1 < b && t[i + 1] == '?') { html = 0; if (t[i + 2] == '=') { sx_tok(x, T_ID, "echo", 4, 0, 0); i += 3; } else i += !strncasecmp(t + i, "<?php", 5) ? 5 : 2; x->nl = 1; continue; }
            if (!php && c == '<' && i + 7 < b && !strncasecmp(t + i, "<script", 7)) { while (i < b && t[i] != '>') { if (t[i] == '\n') x->line++; i++; } i++; html = 0; x->nl = 1; continue; }
            i++; continue;
        }
        if (php && c == '?' && i + 1 < b && t[i + 1] == '>') { SX_OP(";"); html = 1; i += 2; continue; }
        if (L == CL_HTML && top && c == '<' && !strncasecmp(t + i, "</script", 8)) { SX_OP(";"); html = 1; i++; continue; }
        if (py && bol && top) {      /* recuo */
            size_t k = i; int w = 0; while (k < b && (t[k] == ' ' || t[k] == '\t')) { w = t[k] == '\t' ? (w / 8 + 1) * 8 : w + 1; k++; }
            if (k >= b || t[k] == '\n' || t[k] == '\r' || t[k] == '#') { if (k < b && t[k] == '#') { size_t e = k; while (e < b && t[e] != '\n') e++; sx_sup(x, t + k, e - k); k = e; } if (k < b) x->line++; i = k + 1; continue; }
            if (w > ind[ni] && ni < 63) { ind[++ni] = w; SX_OP("{"); }
            else while (ni && w < ind[ni]) { ni--; SX_OP("}"); }
            bol = 0; i = k; x->nl = 1; continue;
        }
        if (c == '\n') {
            x->line++; i++;
            if (py && top) {      /* fim de linha logica: so fora de ( [ { do texto (o { do recuo nao aponta para o texto) */
                const char *k = x->ns ? f->tk[x->stk[x->ns - 1]].s : NULL;
                if (!k || k < t || k >= t + f->n) { const uint32_t o = f->nt ? f->tk[f->nt - 1].op : O1(';'); if (o != O1(';') && o != O1('{') && o != O1('}') && o != O1(':')) { x->line--; SX_OP(";"); x->line++; } bol = 1; }
            }
            else if (L == CL_GO && f->nt && !x->nl && sx_ender(x, &f->tk[f->nt - 1])) { x->line--; const int o = x->nl; x->nl = 0; SX_OP(";"); x->line++; x->nl = o; }
            x->nl = 1; continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') { i++; continue; }
        if (py && c == '\\' && i + 1 < b && t[i + 1] == '\n') { x->line++; i += 2; continue; }
        if (sx_c(L) && c == '\\') { i++; continue; }
        if (((py || php) && c == '#' && !(php && i + 1 < b && t[i + 1] == '[')) || (!py && c == '/' && i + 1 < b && t[i + 1] == '/')) { size_t e = i; while (e < b && t[e] != '\n' && !(php && t[e] == '?' && e + 1 < b && t[e + 1] == '>')) e++; sx_sup(x, t + i, e - i); i = e; continue; }
        if (!py && c == '/' && i + 1 < b && t[i + 1] == '*') { size_t e = i + 2; while (e + 1 < b && !(t[e] == '*' && t[e + 1] == '/')) e++; sx_sup(x, t + i, e - i); for (size_t z = i; z < e; z++) if (t[z] == '\n') x->line++; i = e + 2; continue; }
        if (sx_c(L) && c == '#') { int first = 1; for (size_t z = i; z-- > 0 && t[z] != '\n';) if (!isspace((unsigned char)t[z])) { first = 0; break; } if (first) { i = sx_directive(x, i, b); x->nl = 1; continue; } }
        if (L == CL_CS && c == '#') { while (i < b && t[i] != '\n') i++; continue; }
        /* textos */
        size_t s = i; int pre = 0, raw = 0, fs = 0;
        if ((py || sx_c(L)) && isalpha((unsigned char)c)) { size_t k = i; while (k < b && k - i < 3 && isalpha((unsigned char)t[k])) { if (tolower((unsigned char)t[k]) == 'r') raw = 1; if (tolower((unsigned char)t[k]) == 'f') fs = 1; k++; } if (k < b && (t[k] == '"' || (t[k] == '\'' && py)) && sx_word("r u b f fr rf br rb R U B F L u8 u8R Rb Fr bR LR", t + i, k - i)) { s = k; pre = 1; } }
        if (L == CL_CS && (c == '$' || c == '@')) { size_t k = i; while (k < b && (t[k] == '$' || t[k] == '@')) { if (t[k] == '$') fs = 1; else raw = 1; k++; } if (k < b && t[k] == '"') { s = k; pre = 1; } }
        const char q = t[s];
        if (q == '"' || q == '\'' || (q == '`' && (js || L == CL_GO || php))) {
            if (!pre) raw = fs = 0;
            size_t e; int tri = 0;
            if (sx_c(L) && raw && q == '"') { size_t k = s + 1; char d[24]; size_t dl = 0; while (k < b && t[k] != '(' && dl < 16) d[1 + dl++] = t[k++]; d[0] = ')'; d[1 + dl] = '"'; e = k + 1; while (e + dl + 2 <= b && memcmp(t + e, d, dl + 2)) e++; sx_tok(x, T_STR, t + k + 1, e > k ? e - k - 1 : 0, 0, q); for (size_t z = s; z < e && z < b; z++) if (t[z] == '\n') x->line++; i = e + dl + 2; continue; }
            if (q != '`' && s + 2 < b && t[s + 1] == q && t[s + 2] == q && (py || ((L == CL_JAVA || L == CL_KT || L == CL_CS) && q == '"'))) { tri = 1; e = s + 3; while (e < b && !(t[e] == q && !strncmp(t + e, q == '"' ? "\"\"\"" : "'''", 3))) e += t[e] == '\\' && !raw ? 2 : 1; }
            else if (q == '`' && js) { int d = 0; for (e = s + 1; e < b; e++) { if (t[e] == '\\') { e++; continue; } if (t[e] == '$' && t[e + 1] == '{') { d++; e++; } else if (d && t[e] == '{') d++; else if (d && t[e] == '}') d--; else if (!d && t[e] == '`') break; } }
            else { const int ml = q == '`' || php || (L == CL_CS && raw); for (e = s + 1; e < b && t[e] != q && (ml || t[e] != '\n'); e++) if (t[e] == '\\' && !(raw && L == CL_CS) && !(q == '`' && L == CL_GO)) { if (e + 1 < b && t[e + 1] == '\n' ) x->line++; e++; } }
            if (e > b) e = b;
            const size_t s0 = s + (tri ? 3 : 1); const int l0 = x->line;
            const int kind = (js && q == '`') ? 1 : (fs && (py || L == CL_CS)) ? 2 : (php && q != '\'') ? 3 : (L == CL_KT && q == '"') ? 4 : 0;
            if (php && q == '`') { sx_tok(x, T_ID, "shell_exec", 10, 0, 0); SX_OP("("); sx_interp(x, s0, e, 3, q); SX_OP(")"); }
            else if (kind) sx_interp(x, s0, e, kind, q); else sx_tok(x, T_STR, t + s0, e > s0 ? e - s0 : 0, 0, q);
            x->line = l0; for (size_t z = s; z < e && z < b; z++) if (t[z] == '\n') x->line++;
            i = e + (tri ? 3 : 1); if (i < s + 1) i = s + 1; continue;
        }
        if (php && c == '<' && !strncmp(t + i, "<<<", 3)) {      /* heredoc */
            size_t k = i + 3; while (k < b && (t[k] == ' ' || t[k] == '\'' || t[k] == '"')) k++;
            const int nowd = t[k - 1] == '\''; size_t w = k; while (w < b && (isalnum((unsigned char)t[w]) || t[w] == '_')) w++;
            size_t e = w; while (e < b && t[e] != '\n') e++;
            const size_t s0 = e + 1; size_t z = s0;
            while (z < b) { size_t y = z; while (y < b && (t[y] == ' ' || t[y] == '\t')) y++; if (w > k && y + (w - k) <= b && !memcmp(t + y, t + k, w - k) && !isalnum((unsigned char)t[y + (w - k)])) { e = z; z = y + (w - k); break; } while (z < b && t[z] != '\n') z++; z++; e = z; }
            const int l0 = x->line; if (w > k && s0 < b) { x->line++; if (nowd) sx_tok(x, T_STR, t + s0, e > s0 ? e - s0 : 0, 0, '\''); else sx_interp(x, s0, e < b ? e : b, 3, '"'); }
            x->line = l0; for (size_t y = i; y < z && y < b; y++) if (t[y] == '\n') x->line++;
            i = z > i ? z : i + 3; continue;
        }
        if (js && c == '/') {      /* expressao regular */
            const SxTok *p = f->nt ? &f->tk[f->nt - 1] : NULL;
            if (!p || (p->t == T_P && !strchr(")]}", p->s[0])) || (p->t == T_ID && sx_word("return typeof case in of", p->s, p->n))) {
                size_t e = i + 1; int cl = 0; for (; e < b && t[e] != '\n'; e++) { if (t[e] == '\\') e++; else if (t[e] == '[') cl = 1; else if (t[e] == ']') cl = 0; else if (t[e] == '/' && !cl) break; }
                if (e < b && t[e] == '/') { sx_tok(x, T_STR, t + i + 1, e - i - 1, 0, '/'); i = e + 1; while (i < b && isalpha((unsigned char)t[i])) i++; continue; }
            }
        }
        if (isalpha((unsigned char)c) || c == '_' || (c & 0x80) || (c == '$' && (js || php || L == CL_JAVA)) || (c == '@' && L == CL_CS)) {
            size_t e = i + 1; while (e < b && (isalnum((unsigned char)t[e]) || t[e] == '_' || (t[e] & 0x80) || (t[e] == '$' && js))) e++;
            sx_tok(x, T_ID, t + i, e - i, 0, 0); i = e; continue;
        }
        if (isdigit((unsigned char)c)) { size_t e = i + 1; while (e < b && (isalnum((unsigned char)t[e]) || t[e] == '_' || (t[e] == '.' && e + 1 < b && isdigit((unsigned char)t[e + 1])))) e++; sx_tok(x, T_NUM, t + i, e - i, 0, 0); i = e; continue; }
        static const char *const O[] = {"===", "!==", "**=", "...", "<<=", ">>=", "??=", "<=>", "&&=", "||=", "==", "!=", "<=", ">=", "=>", "->", "::", "?.", "??", "&&", "||", "+=", "-=", "*=", "/=", "%=", ".=", "|=", "&=", "^=", ":=", "<<", ">>", "++", "--", "**", "<-", NULL};
        size_t n = 1; for (int k = 0; O[k]; k++) { const size_t l = strlen(O[k]); if (i + l <= b && !memcmp(t + i, O[k], l)) { n = l; break; } }
        if (n == 2 && ((!memcmp(t + i, ".=", 2) && !php) || (!memcmp(t + i, "<-", 2) && L != CL_GO) || (!memcmp(t + i, "**", 2) && sx_c(L)) || (!memcmp(t + i, "?.", 2) && i + 2 < b && isdigit((unsigned char)t[i + 2])) || (!memcmp(t + i, ">>", 2) && (L == CL_JAVA || L == CL_CS || L == CL_KT || L == CL_TS || L == CL_CPP)))) n = 1;
        if (n == 1 && c == '?' && php && i + 2 < b && !memcmp(t + i, "?->", 3)) { sx_tok(x, T_P, "->", 2, O2('-', '>'), 0); i += 3; continue; }
        sx_tok(x, T_P, t + i, n, n == 1 ? O1(c) : n == 2 ? O2(c, t[i + 1]) : O3(c, t[i + 1], t[i + 2]), 0); i += n;
    }
    if (py && top) { if (f->nt && f->tk[f->nt - 1].op != O1(';')) SX_OP(";"); while (ni--) SX_OP("}"); }
}
static void sx_lex_file(SxFile *f) {
    SxLx x = {0}; x.f = f; x.L = f->lang; x.line = 1; x.nl = 1; x.last = -1;
    sx_lex(&x, 0, f->n);
    for (int z = 0; z < x.ns; z++) f->tk[x.stk[z]].mt = f->nt;
    free(x.stk);
}
