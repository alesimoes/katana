#include <stdlib.h>

/* lowercase a-z only */
typedef struct Trie { struct Trie *child[26]; int count, end; } Trie;

Trie *trie_new(void) { return calloc(1, sizeof(Trie)); }

int trie_insert(Trie *t, const char *w) {
    for (t->count++; *w; w++) {
        int c = *w - 'a';
        if (c < 0 || c > 25) return -1;
        if (!t->child[c] && !(t->child[c] = trie_new())) return -1;
        t = t->child[c];
        t->count++;
    }
    t->end++;
    return 0;
}

static const Trie *trie_walk(const Trie *t, const char *p) {
    for (; t && *p; p++) t = *p >= 'a' && *p <= 'z' ? t->child[*p - 'a'] : NULL;
    return t;
}

int trie_contains(const Trie *t, const char *w) { t = trie_walk(t, w); return t && t->end > 0; }
int trie_count_prefix(const Trie *t, const char *p) { t = trie_walk(t, p); return t ? t->count : 0; }

void trie_free(Trie *t) {
    if (!t) return;
    for (int i = 0; i < 26; i++) trie_free(t->child[i]);
    free(t);
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    static const char *w[] = {"car", "cart", "cat", "dog", "do", "car"};
    Trie *t = trie_new();
    for (int i = 0; i < 6; i++) assert(trie_insert(t, w[i]) == 0);
    static const char *q[] = {"", "c", "ca", "car", "cart", "d", "do", "dog", "x", "carts"};
    for (int i = 0; i < 10; i++) {
        int pre = 0, full = 0;
        for (int k = 0; k < 6; k++) { pre += !strncmp(w[k], q[i], strlen(q[i])); full |= !strcmp(w[k], q[i]); }
        assert(trie_count_prefix(t, q[i]) == pre);
        assert(trie_contains(t, q[i]) == full);
    }
    trie_free(t);
    puts("ok");
    return 0;
}
