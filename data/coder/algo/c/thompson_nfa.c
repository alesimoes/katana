/* Expressao regular por automato de Thompson: tempo O(texto x expressao), sem retrocesso exponencial. Aceita literais, '.', '*', '+',
 * '?', '|' e parenteses; '\' escapa. Casa o texto inteiro. */
#include <string.h>

#define RX_MAX 512
typedef struct { int kind, ch, a, b; } RxState;               /* kind: 0 caractere (ch -1 = qualquer), 1 divisao vazia para a e b, 2 aceita */
typedef struct { RxState s[RX_MAX]; int n, start; const char *p; int bad, depth; } Regex;
typedef struct { int in, out; } RxFrag;                       /* out = estado vazio cuja saida a ainda sera ligada */

static int rx_new(Regex *r, int kind, int ch, int a, int b) { if (r->n >= RX_MAX) { r->bad = 1; return 0; } r->s[r->n] = (RxState){kind, ch, a, b}; return r->n++; }
static RxFrag rx_alt(Regex *r);
static RxFrag rx_atom(Regex *r) {
    int c = (unsigned char)*r->p;
    if (c == '(') { r->p++; RxFrag f = rx_alt(r); if (*r->p == ')') r->p++; else r->bad = 1; return f; }
    if (c == '\\') c = (unsigned char)*++r->p; else if (c == '.') c = -1; else if (c == '*' || c == '+' || c == '?') r->bad = 1;
    if (!c) { r->bad = 1; return (RxFrag){0, 0}; }
    r->p++; int e = rx_new(r, 1, 0, -1, -1); return (RxFrag){rx_new(r, 0, c, e, -1), e};
}
static RxFrag rx_seq(Regex *r) {
    int e = rx_new(r, 1, 0, -1, -1); RxFrag f = {e, e};       /* sequencia vazia */
    while (*r->p && *r->p != '|' && *r->p != ')' && !r->bad) {
        RxFrag x = rx_atom(r);
        for (; *r->p == '*' || *r->p == '+' || *r->p == '?'; r->p++) {
            int out = rx_new(r, 1, 0, -1, -1), sp = rx_new(r, 1, 0, x.in, out);
            r->s[x.out].a = *r->p == '?' ? out : sp; if (*r->p != '+') x.in = sp;
            x.out = out;
        }
        r->s[f.out].a = x.in; f.out = x.out;
    }
    return f;
}
static RxFrag rx_alt(Regex *r) {
    if (++r->depth > 100) { r->bad = 1; return (RxFrag){0, 0}; }
    RxFrag f = rx_seq(r);
    while (*r->p == '|' && !r->bad) { r->p++; RxFrag g = rx_seq(r); int out = rx_new(r, 1, 0, -1, -1); r->s[f.out].a = r->s[g.out].a = out; f = (RxFrag){rx_new(r, 1, 0, f.in, g.in), out}; }
    r->depth--; return f;
}
/* 0 = expressao invalida ou grande demais */
int rx_compile(Regex *r, const char *pattern) {
    memset(r, 0, sizeof *r); r->p = pattern; RxFrag f = rx_alt(r); if (*r->p) r->bad = 1;
    int end = rx_new(r, 2, 0, -1, -1); r->s[f.out].a = end; r->start = f.in; return !r->bad;
}
static void rx_add(const Regex *r, int *list, int *n, char *on, int from) {      /* fecho por transicoes vazias, com pilha */
    int st[2 * RX_MAX + 2], k = 0; st[k++] = from;
    while (k) { int x = st[--k]; if (x < 0 || on[x]) continue; on[x] = 1; if (r->s[x].kind == 1) { st[k++] = r->s[x].a; st[k++] = r->s[x].b; } else list[(*n)++] = x; }
}
int rx_match(const Regex *r, const char *t) {
    int l[2][RX_MAX], n = 0, c = 0; char on[RX_MAX] = {0}; rx_add(r, l[0], &n, on, r->start);
    for (; *t && n; t++, c ^= 1) {                            /* conjunto de estados avanca junto, um caractere por vez */
        int m = 0; memset(on, 0, sizeof on);
        for (int i = 0; i < n; i++) { const RxState *s = &r->s[l[c][i]]; if (s->kind == 0 && (s->ch < 0 || s->ch == (unsigned char)*t)) rx_add(r, l[c ^ 1], &m, on, s->a); }
        n = m;
    }
    for (int i = 0; i < n; i++) if (r->s[l[c][i]].kind == 2) return !*t;
    return 0;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <regex.h>
#include <stdio.h>
int main(void) {
    static Regex r; const char *bad[] = {"(", ")", "*a", "a|*", "a)", "\\"}; for (int i = 0; i < 6; i++) assert(!rx_compile(&r, bad[i]));
    assert(rx_compile(&r, "a\\*b") && rx_match(&r, "a*b") && !rx_match(&r, "aab")); assert(rx_compile(&r, "") && rx_match(&r, "") && !rx_match(&r, "a"));
    char pat[200] = "", txt[60] = ""; for (int i = 0; i < 28; i++) strcat(pat, "a?"); for (int i = 0; i < 28; i++) { strcat(pat, "a"); strcat(txt, "a"); }
    assert(rx_compile(&r, pat) && rx_match(&r, txt));         /* com retrocesso ingenuo levaria 2^28 passos */
    const char *ps[] = {"a*b", "(a|b)*abb", "a(bc|d)+e?", "(ab?)*c|a.b", "((a|b)+c)*", "a**b", "(a*)*b", ".*a.b?"}; unsigned s = 1;
    for (int k = 0; k < 8; k++) {                             /* contra a biblioteca do sistema */
        char full[80]; regex_t x; snprintf(full, sizeof full, "^(%s)$", k == 5 ? "a*b" : ps[k]); assert(!regcomp(&x, full, REG_EXTENDED | REG_NOSUB)); assert(rx_compile(&r, ps[k]));
        for (int i = 0; i < 2000; i++) { char t[10]; s = s * 1103515245u + 12345u; int n = (s >> 8) % 9; for (int j = 0; j < n; j++) { s = s * 1103515245u + 12345u; t[j] = "abcde"[(s >> 8) % (k == 2 ? 5 : 3)]; } t[n] = 0; assert(rx_match(&r, t) == !regexec(&x, t, 0, NULL, 0)); }
        regfree(&x);
    }
    puts("ok"); return 0;
}
