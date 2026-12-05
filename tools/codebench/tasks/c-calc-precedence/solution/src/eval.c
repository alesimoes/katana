#include <math.h>
#include <stdio.h>
#include "ast.h"

int eval(const Node *n, double *out, char *err, int errcap) {
    double a = 0, b = 0;
    if (n->kind == N_NUM) { *out = n->value; return 0; }
    if (eval(n->a, &a, err, errcap)) return -1;
    if (n->kind == N_NEG) { *out = -a; return 0; }
    if (eval(n->b, &b, err, errcap)) return -1;
    switch (n->kind) {
    case N_ADD: *out = a + b; return 0;
    case N_SUB: *out = a - b; return 0;
    case N_MUL: *out = a * b; return 0;
    case N_DIV:
        if (b == 0) { snprintf(err, errcap, "division by zero"); return -1; }
        *out = a / b; return 0;
    case N_POW: *out = pow(a, b); return 0;
    default:
        snprintf(err, errcap, "internal error: bad node");
        return -1;
    }
}
