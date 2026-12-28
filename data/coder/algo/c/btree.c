/* Arvore B em memoria: cada no guarda de T-1 a 2T-1 chaves. Insercao com divisao preventiva na descida.
 * Sem remocao: use marca de apagado, ou implemente emprestimo/fusao de irmaos. */
#include <stdlib.h>
#include <string.h>

#define BT_T 16                       /* em disco: escolha T para o no ocupar uma pagina */
typedef struct BNode { int n, leaf; long key[2 * BT_T - 1], val[2 * BT_T - 1]; struct BNode *kid[2 * BT_T]; } BNode;
typedef struct { BNode *root; size_t len; } BTree;

static BNode *bt_node(int leaf) { BNode *x = calloc(1, sizeof *x); if (!x) abort(); x->leaf = leaf; return x; }
/* primeiro indice com key >= k */
static int bt_pos(const BNode *x, long k) {
    int lo = 0, hi = x->n;
    while (lo < hi) { int m = (lo + hi) / 2; if (x->key[m] < k) lo = m + 1; else hi = m; }
    return lo;
}
long *bt_get(const BTree *t, long k) {
    for (BNode *x = t->root; x;) {
        int i = bt_pos(x, k);
        if (i < x->n && x->key[i] == k) return &x->val[i];
        x = x->leaf ? NULL : x->kid[i];
    }
    return NULL;
}
/* divide o filho cheio p->kid[i]; a chave do meio sobe para p */
static void bt_split(BNode *p, int i) {
    BNode *y = p->kid[i], *z = bt_node(y->leaf);
    z->n = BT_T - 1;
    memcpy(z->key, y->key + BT_T, sizeof(long) * (BT_T - 1));
    memcpy(z->val, y->val + BT_T, sizeof(long) * (BT_T - 1));
    if (!y->leaf) memcpy(z->kid, y->kid + BT_T, sizeof(BNode *) * BT_T);
    y->n = BT_T - 1;
    memmove(p->kid + i + 2, p->kid + i + 1, sizeof(BNode *) * (size_t)(p->n - i));
    memmove(p->key + i + 1, p->key + i, sizeof(long) * (size_t)(p->n - i));
    memmove(p->val + i + 1, p->val + i, sizeof(long) * (size_t)(p->n - i));
    p->kid[i + 1] = z; p->key[i] = y->key[BT_T - 1]; p->val[i] = y->val[BT_T - 1]; p->n++;
}
/* insere ou troca o valor */
void bt_put(BTree *t, long k, long v) {
    if (!t->root) t->root = bt_node(1);
    if (t->root->n == 2 * BT_T - 1) { BNode *r = bt_node(0); r->kid[0] = t->root; t->root = r; bt_split(r, 0); }
    BNode *x = t->root;
    for (;;) {
        int i = bt_pos(x, k);
        if (i < x->n && x->key[i] == k) { x->val[i] = v; return; }
        if (x->leaf) {
            memmove(x->key + i + 1, x->key + i, sizeof(long) * (size_t)(x->n - i));
            memmove(x->val + i + 1, x->val + i, sizeof(long) * (size_t)(x->n - i));
            x->key[i] = k; x->val[i] = v; x->n++; t->len++; return;
        }
        if (x->kid[i]->n == 2 * BT_T - 1) {
            bt_split(x, i);
            if (x->key[i] == k) { x->val[i] = v; return; }
            if (x->key[i] < k) i++;
        }
        x = x->kid[i];
    }
}
/* visita lo <= chave <= hi em ordem */
void bt_range(const BNode *x, long lo, long hi, void (*fn)(long k, long v, void *u), void *u) {
    if (!x) return;
    for (int i = bt_pos(x, lo);; i++) {
        if (!x->leaf) bt_range(x->kid[i], lo, hi, fn, u);
        if (i >= x->n || x->key[i] > hi) return;
        fn(x->key[i], x->val[i], u);
    }
}
void bt_free(BNode *x) { if (!x) return; if (!x->leaf) for (int i = 0; i <= x->n; i++) bt_free(x->kid[i]); free(x); }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
static long last, cnt;
static void see(long k, long v, void *u) { (void)u; assert(k > last && v == k * 3); last = k; cnt++; }
int main(void) {
    BTree t = {0}; const long n = 20011;
    assert(!bt_get(&t, 1));
    for (long i = 0; i < n; i++) bt_put(&t, i * 7919 % n, 0);
    for (long i = 0; i < n; i++) bt_put(&t, i, i * 3);
    assert(t.len == (size_t)n);
    for (long i = 0; i < n; i++) assert(*bt_get(&t, i) == i * 3);
    assert(!bt_get(&t, n) && !bt_get(&t, -1));
    last = -1; bt_range(t.root, 100, 5000, see, NULL); assert(cnt == 4901 && last == 5000);
    bt_free(t.root); puts("ok"); return 0;
}
