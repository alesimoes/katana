/* Skip list: lista ordenada com niveis sorteados (probabilidade 1/4). Mapa ordenado sem rebalanceamento. */
#include <stdint.h>
#include <stdlib.h>

#define SL_MAX 16
typedef struct SlNode { long key, val; int lv; struct SlNode *next[]; } SlNode;
typedef struct { SlNode *head; int lv; uint64_t rng; size_t len; } SkipList;

static SlNode *sl_node(long k, long v, int lv) {
    SlNode *x = calloc(1, sizeof *x + (size_t)lv * sizeof(SlNode *)); if (!x) abort();
    x->key = k; x->val = v; x->lv = lv; return x;
}
void sl_init(SkipList *s, uint64_t seed) { s->head = sl_node(0, 0, SL_MAX); s->lv = 1; s->rng = seed | 1; s->len = 0; }
static int sl_level(SkipList *s) {
    s->rng ^= s->rng << 13; s->rng ^= s->rng >> 7; s->rng ^= s->rng << 17;
    int lv = 1; for (uint64_t r = s->rng >> 8; lv < SL_MAX && !(r & 3); r >>= 2) lv++;
    return lv;
}
/* prev[i] = ultimo no do nivel i com chave < k; devolve o primeiro no com chave >= k */
static SlNode *sl_seek(const SkipList *s, long k, SlNode **prev) {
    SlNode *x = s->head;
    for (int i = s->lv - 1; i >= 0; i--) { while (x->next[i] && x->next[i]->key < k) x = x->next[i]; if (prev) prev[i] = x; }
    return x->next[0];
}
long *sl_get(const SkipList *s, long k) { SlNode *x = sl_seek(s, k, NULL); return x && x->key == k ? &x->val : NULL; }
void sl_put(SkipList *s, long k, long v) {
    SlNode *prev[SL_MAX], *x = sl_seek(s, k, prev);
    if (x && x->key == k) { x->val = v; return; }
    int lv = sl_level(s);
    while (s->lv < lv) prev[s->lv++] = s->head;
    x = sl_node(k, v, lv);
    for (int i = 0; i < lv; i++) { x->next[i] = prev[i]->next[i]; prev[i]->next[i] = x; }
    s->len++;
}
int sl_del(SkipList *s, long k) {
    SlNode *prev[SL_MAX], *x = sl_seek(s, k, prev);
    if (!x || x->key != k) return 0;
    for (int i = 0; i < x->lv; i++) prev[i]->next[i] = x->next[i];
    while (s->lv > 1 && !s->head->next[s->lv - 1]) s->lv--;
    free(x); s->len--; return 1;
}
void sl_free(SkipList *s) { for (SlNode *x = s->head, *n; x; x = n) { n = x->next[0]; free(x); } s->head = NULL; }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    SkipList s; sl_init(&s, 42); static long ref[2000]; static char on[2000]; unsigned r = 5; size_t len = 0;
    for (int i = 0; i < 50000; i++) {
        r = r * 1103515245u + 12345u; long k = (r >> 8) % 2000;
        if ((r >> 24) & 1) { sl_put(&s, k, i); len += !on[k]; on[k] = 1; ref[k] = i; }
        else { assert(sl_del(&s, k) == on[k]); len -= on[k]; on[k] = 0; }
    }
    assert(s.len == len);
    for (long k = 0; k < 2000; k++) { long *v = sl_get(&s, k); assert(!!v == on[k] && (!v || *v == ref[k])); }
    long last = -1; for (SlNode *x = s.head->next[0]; x; x = x->next[0]) { assert(x->key > last); last = x->key; }
    sl_free(&s); puts("ok"); return 0;
}
