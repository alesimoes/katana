/* Analisador de expressoes por precedencia (Pratt): numeros, + - * / ^, menos unario, parenteses. Avalia direto; para gerar
 * uma arvore, troque os calculos por criacao de nos. Compile com -lm. */
#include <ctype.h>
#include <math.h>
#include <stdlib.h>

typedef struct { const char *p; const char *err; int depth; } Pratt;

static void pr_ws(Pratt *s) { while (isspace((unsigned char)*s->p)) s->p++; }
/* forca a esquerda e a direita; direita menor que esquerda = associa a direita */
static int pr_power(char op, int *right) {
    switch (op) {
    case '+': case '-': *right = 11; return 10;
    case '*': case '/': *right = 21; return 20;
    case '^': *right = 40; return 41;
    default: return -1;
    }
}
static double pr_expr(Pratt *s, int min) {
    double a = 0;
    if (++s->depth > 500) { s->err = "expressao funda demais"; return 0; }
    pr_ws(s);
    if (*s->p == '(') {
        s->p++; a = pr_expr(s, 0); pr_ws(s);
        if (*s->p == ')') s->p++; else if (!s->err) s->err = "falta )";
    } else if (*s->p == '-') { s->p++; a = -pr_expr(s, 30); }          /* entre * e ^: -2^2 = -4 */
    else if (isdigit((unsigned char)*s->p) || *s->p == '.') {
        char *e; a = strtod(s->p, &e); if (e == s->p) s->err = "numero invalido"; else s->p = e;
    } else s->err = "esperado um valor";
    while (!s->err) {
        int right = 0; pr_ws(s);
        char op = *s->p; int left = pr_power(op, &right);
        if (left < min || left < 0) break;
        s->p++;
        double b = pr_expr(s, right);
        a = op == '+' ? a + b : op == '-' ? a - b : op == '*' ? a * b : op == '/' ? a / b : pow(a, b);
    }
    s->depth--; return a;
}
/* 1 = ok; em erro *err aponta a mensagem */
int pr_eval(const char *text, double *out, const char **err) {
    Pratt s = {text, NULL, 0}; *out = pr_expr(&s, 0); pr_ws(&s);
    if (!s.err && *s.p) s.err = "sobra texto";
    *err = s.err; return !s.err;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static double ev(const char *t) { double v; const char *e; assert(pr_eval(t, &v, &e)); return v; }
int main(void) {
    assert(ev("1 + 2 * 3") == 7); assert(ev("(1+2)*3") == 9); assert(ev("10-4-3") == 3); assert(ev("2^3^2") == 512);
    assert(ev("-2^2") == -4); assert(ev("2*-3") == -6); assert(ev("2^-1") == 0.5); assert(ev("8/4/2") == 1); assert(ev("--5") == 5);
    const char *bad[] = {"", "1+", "(1", "1 2", "*3", ")", "."}; double v; const char *e;
    for (int i = 0; i < 7; i++) assert(!pr_eval(bad[i], &v, &e) && e);
    char deep[2001]; for (int i = 0; i < 2000; i++) deep[i] = '('; deep[2000] = 0; assert(!pr_eval(deep, &v, &e));
    puts("ok"); return 0;
}
