#ifndef AST_H
#define AST_H

typedef enum { N_NUM, N_NEG, N_ADD, N_SUB, N_MUL, N_DIV, N_POW } NodeKind;

typedef struct Node {
    NodeKind kind;
    double value;
    struct Node *a, *b;
} Node;

Node *node_num(double v);
Node *node_un(NodeKind k, Node *a);
Node *node_bin(NodeKind k, Node *a, Node *b);
void node_free(Node *n);

/* parser.c: devolve NULL e preenche err em caso de erro de sintaxe */
Node *parse(const char *src, char *err, int errcap);

/* eval.c: devolve 0 se ok, -1 em erro (err preenchido) */
int eval(const Node *n, double *out, char *err, int errcap);

#endif
