#include <stddef.h>

/* parent[i] = i and size[i] = 1 to start */
int uf_find(int *parent, int x) {
    while (parent[x] != x) x = parent[x] = parent[parent[x]];     /* path halving */
    return x;
}

/* returns 1 if two sets were joined, 0 if already together */
int uf_union(int *parent, int *size, int a, int b) {
    a = uf_find(parent, a); b = uf_find(parent, b);
    if (a == b) return 0;
    if (size[a] < size[b]) { int t = a; a = b; b = t; }
    parent[b] = a;
    size[a] += size[b];
    return 1;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
int main(void) {
    int p[40], s[40], label[40];
    for (int i = 0; i < 40; i++) { p[i] = i; s[i] = 1; label[i] = i; }
    unsigned x = 12345;
    for (int t = 0; t < 200; t++) {
        x = x * 1103515245u + 12345u; int a = (x >> 8) % 40;
        x = x * 1103515245u + 12345u; int b = (x >> 8) % 40;
        int la = label[a], lb = label[b];
        assert(uf_union(p, s, a, b) == (la != lb));
        for (int i = 0; i < 40; i++) if (label[i] == lb) label[i] = la;
        for (int i = 0; i < 40; i++) assert((uf_find(p, i) == uf_find(p, a)) == (label[i] == label[a]));
    }
    puts("ok");
    return 0;
}
