/* Arvore de Fenwick (BIT): soma de prefixo e atualizacao pontual. t tem n+1 posicoes; t[0] nao e usada. */
#include <stddef.h>

void fw_add(long long *t, size_t n, size_t i, long long v) { for (i++; i <= n; i += i & -i) t[i] += v; }
/* soma de a[0..i) */
long long fw_sum(const long long *t, size_t i) { long long s = 0; for (; i; i &= i - 1) s += t[i]; return s; }
/* constroi em O(n) */
void fw_build(long long *t, const long long *a, size_t n) {
    t[0] = 0;
    for (size_t i = 1; i <= n; i++) t[i] = a[i - 1];
    for (size_t i = 1; i <= n; i++) { size_t j = i + (i & -i); if (j <= n) t[j] += t[i]; }
}
/* menor i com soma de a[0..i] > x, ou n; exige valores >= 0 (serve para o k-esimo e para sorteio com peso) */
size_t fw_find(const long long *t, size_t n, long long x) {
    size_t p = 0, b = 1;
    while (b * 2 <= n) b *= 2;
    for (; b; b /= 2) if (p + b <= n && t[p + b] <= x) { p += b; x -= t[p]; }
    return p;
}

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    enum { N = 100 }; long long a[N], t[N + 1]; unsigned s = 3;
    for (int i = 0; i < N; i++) a[i] = i * 17 % 11;
    fw_build(t, a, N);
    for (int k = 0; k < 2000; k++) {
        s = s * 1103515245u + 12345u; size_t i = (s >> 8) % N;
        fw_add(t, N, i, 5); a[i] += 5;
        long long e = 0; size_t j = (s >> 17) % (N + 1);
        for (size_t q = 0; q < j; q++) e += a[q];
        assert(fw_sum(t, j) == e);
        size_t f = 0; long long acc = 0; while (f < N && acc + a[f] <= e) acc += a[f++];
        assert(fw_find(t, N, e) == f);
    }
    puts("ok"); return 0;
}
