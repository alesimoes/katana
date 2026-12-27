#include <stdlib.h>

/* int -> int cache: chained hash table plus a doubly linked list by recency */
typedef struct Node { int key, val; struct Node *prev, *next, *chain; } Node;
typedef struct { Node **bucket; Node head; int cap, n; } Lru;   /* head.next = most recent */

Lru *lru_new(int cap) {
    Lru *c = calloc(1, sizeof *c);
    if (!c || cap < 1 || !(c->bucket = calloc((size_t)cap, sizeof *c->bucket))) { free(c); return NULL; }
    c->cap = cap;
    c->head.prev = c->head.next = &c->head;
    return c;
}

static void unlink_node(Node *x) { x->prev->next = x->next; x->next->prev = x->prev; }
static void push_front(Lru *c, Node *x) {
    x->next = c->head.next; x->prev = &c->head;
    c->head.next->prev = x; c->head.next = x;
}
static Node **find(Lru *c, int key) {
    Node **p = &c->bucket[(unsigned)key % (unsigned)c->cap];
    while (*p && (*p)->key != key) p = &(*p)->chain;
    return p;
}

int lru_get(Lru *c, int key, int *val) {
    Node *x = *find(c, key);
    if (!x) return 0;
    unlink_node(x); push_front(c, x);
    *val = x->val;
    return 1;
}

int lru_put(Lru *c, int key, int val) {
    Node *x = *find(c, key);
    if (x) { x->val = val; unlink_node(x); push_front(c, x); return 0; }
    if (c->n == c->cap) {                       /* reuse the least recently used node */
        x = c->head.prev;
        unlink_node(x);
        Node **p = find(c, x->key);
        *p = x->chain;
    } else {
        if (!(x = malloc(sizeof *x))) return -1;
        c->n++;
    }
    Node **b = &c->bucket[(unsigned)key % (unsigned)c->cap];
    x->key = key; x->val = val; x->chain = *b; *b = x;
    push_front(c, x);
    return 0;
}

void lru_free(Lru *c) {
    for (Node *x = c->head.next, *next; x != &c->head; x = next) { next = x->next; free(x); }
    free(c->bucket);
    free(c);
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    Lru *c = lru_new(4);
    int key[4], val[4], n = 0, v;            /* reference: most recent first */
    for (int t = 0; t < 5000; t++) {
        int k = rand() % 9, i = 0;
        while (i < n && key[i] != k) i++;
        if (rand() % 2) {
            assert(lru_put(c, k, t) == 0);
            if (i == n) { if (n < 4) n++; i = n - 1; }
            v = t;
        } else {
            int got = lru_get(c, k, &v);
            assert(got == (i < n));
            if (!got) continue;
            assert(v == val[i]);
        }
        for (; i > 0; i--) { key[i] = key[i - 1]; val[i] = val[i - 1]; }
        key[0] = k; val[0] = v;
    }
    lru_free(c);
    puts("ok");
    return 0;
}
