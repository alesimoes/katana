/* Parser de descida recursiva.
 *
 * Gramatica:
 *   expr   := term (('+' | '-') term)*
 *   term   := unary (('*' | '/') unary)*
 *   unary  := '-' unary | power
 *   power  := primary ('^' unary)?
 *   primary:= NUMBER | '(' expr ')'
 */
#include <stdio.h>
#include <stdlib.h>
#include "ast.h"
#include "lexer.h"

typedef struct {
    Lexer lx;
    char *err;
    int errcap;
    int failed;
} Parser;

static Node *p_expr(Parser *p);

static void fail(Parser *p, const char *what) {
    if (p->failed) return;
    p->failed = 1;
    snprintf(p->err, p->errcap, "syntax error at column %d: %s (found %s)", p->lx.cur.pos + 1, what, tok_name(p->lx.cur.kind));
}

Node *node_num(double v) {
    Node *n = calloc(1, sizeof *n);
    n->kind = N_NUM;
    n->value = v;
    return n;
}

Node *node_un(NodeKind k, Node *a) {
    Node *n = calloc(1, sizeof *n);
    n->kind = k;
    n->a = a;
    return n;
}

Node *node_bin(NodeKind k, Node *a, Node *b) {
    Node *n = calloc(1, sizeof *n);
    n->kind = k;
    n->a = a;
    n->b = b;
    return n;
}

void node_free(Node *n) {
    if (!n) return;
    node_free(n->a);
    node_free(n->b);
    free(n);
}

static Node *p_primary(Parser *p) {
    if (p->lx.cur.kind == T_NUM) {
        Node *n = node_num(p->lx.cur.value);
        lexer_next(&p->lx);
        return n;
    }
    if (p->lx.cur.kind == T_LPAREN) {
        lexer_next(&p->lx);
        Node *n = p_expr(p);
        if (p->lx.cur.kind != T_RPAREN) { fail(p, "expected ')'"); node_free(n); return NULL; }
        lexer_next(&p->lx);
        return n;
    }
    fail(p, "expected a number or '('");
    return NULL;
}

static Node *p_unary(Parser *p);

/* power := primary ('^' unary)?  (associativa a direita; o expoente pode ter menos unario) */
static Node *p_power(Parser *p) {
    Node *left = p_primary(p);
    if (left && p->lx.cur.kind == T_CARET) {
        lexer_next(&p->lx);
        Node *right = p_unary(p);
        if (!right) { node_free(left); return NULL; }
        left = node_bin(N_POW, left, right);
    }
    return left;
}

/* unary := '-' unary | power  (o menos vale depois da potencia: -2^2 = -4) */
static Node *p_unary(Parser *p) {
    if (p->lx.cur.kind == T_MINUS) {
        lexer_next(&p->lx);
        Node *a = p_unary(p);
        if (!a) return NULL;
        return node_un(N_NEG, a);
    }
    return p_power(p);
}

static Node *p_term(Parser *p) {
    Node *left = p_unary(p);
    while (left && (p->lx.cur.kind == T_STAR || p->lx.cur.kind == T_SLASH)) {
        NodeKind k = p->lx.cur.kind == T_STAR ? N_MUL : N_DIV;
        lexer_next(&p->lx);
        Node *right = p_unary(p);
        if (!right) { node_free(left); return NULL; }
        left = node_bin(k, left, right);
    }
    return left;
}

static Node *p_expr(Parser *p) {
    Node *left = p_term(p);
    while (left && (p->lx.cur.kind == T_PLUS || p->lx.cur.kind == T_MINUS)) {
        NodeKind k = p->lx.cur.kind == T_PLUS ? N_ADD : N_SUB;
        lexer_next(&p->lx);
        Node *right = p_term(p);
        if (!right) { node_free(left); return NULL; }
        left = node_bin(k, left, right);
    }
    return left;
}

Node *parse(const char *src, char *err, int errcap) {
    Parser p;
    p.err = err;
    p.errcap = errcap;
    p.failed = 0;
    lexer_init(&p.lx, src);
    Node *n = p_expr(&p);
    if (n && p.lx.cur.kind != T_END) { fail(&p, "unexpected token"); node_free(n); return NULL; }
    if (!n && !p.failed) fail(&p, "empty expression");
    return n;
}
