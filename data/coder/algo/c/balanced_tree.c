#include <stdlib.h>

/* treap: search tree by key, heap by random priority; a set of ints. Start with root = NULL */
typedef struct T { int key; unsigned pri; struct T *l, *r; } T;

static void split(T *t, int key, T **l, T **r) {      /* l: keys < key, r: the rest */
    if (!t) { *l = *r = NULL; return; }
    if (t->key < key) { *l = t; split(t->r, key, &t->r, r); }
    else { *r = t; split(t->l, key, l, &t->l); }
}
static T *join(T *a, T *b) {                          /* every key of a < every key of b */
    if (!a) return b;
    if (!b) return a;
    if (a->pri > b->pri) { a->r = join(a->r, b); return a; }
    b->l = join(a, b->l);
    return b;
}

int tree_has(const T *t, int key) {
    while (t && t->key != key) t = key < t->key ? t->l : t->r;
    return t != NULL;
}

/* smallest key >= key; returns 0 if there is none */
int tree_ceiling(const T *t, int key, int *out) {
    int found = 0;
    while (t) {
        if (t->key >= key) { *out = t->key; found = 1; t = t->l; }
        else t = t->r;
    }
    return found;
}

int tree_insert(T **root, int key) {
    if (tree_has(*root, key)) return 0;
    T *n = calloc(1, sizeof *n), *l, *r;
    if (!n) return -1;
    n->key = key;
    n->pri = (unsigned)rand();
    split(*root, key, &l, &r);
    *root = join(join(l, n), r);
    return 1;
}

int tree_delete(T **root, int key) {
    while (*root && (*root)->key != key) root = key < (*root)->key ? &(*root)->l : &(*root)->r;
    if (!*root) return 0;
    T *x = *root;
    *root = join(x->l, x->r);
    free(x);
    return 1;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    T *root = NULL;
    char in[200] = {0};
    for (int t = 0; t < 20000; t++) {
        int k = rand() % 200, op = rand() % 3, c;
        if (op == 0) { assert(tree_insert(&root, k) == !in[k]); in[k] = 1; }
        else if (op == 1) { assert(tree_delete(&root, k) == in[k]); in[k] = 0; }
        else {
            assert(tree_has(root, k) == in[k]);
            int want = k;
            while (want < 200 && !in[want]) want++;
            assert(tree_ceiling(root, k, &c) == (want < 200));
            if (want < 200) assert(c == want);
        }
    }
    for (int k = 0; k < 200; k++) tree_delete(&root, k);
    assert(!root);
    puts("ok");
    return 0;
}
