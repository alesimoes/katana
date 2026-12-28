/* Arvore de segmentos com propagacao preguicosa: soma um valor num intervalo e consulta soma e minimo, tudo em [l, r). */
#include <limits.h>
#include <stdlib.h>

typedef struct { int n; long long *sum, *min, *add; } SegTree;

static void st_pull(SegTree *t, int x) {
    t->sum[x] = t->sum[2 * x] + t->sum[2 * x + 1];
    t->min[x] = t->min[2 * x] < t->min[2 * x + 1] ? t->min[2 * x] : t->min[2 * x + 1];
}
static void st_apply(SegTree *t, int x, int len, long long v) { t->sum[x] += v * len; t->min[x] += v; t->add[x] += v; }
static void st_push(SegTree *t, int x, int lo, int hi) {
    if (!t->add[x]) return;
    int m = (lo + hi) / 2;
    st_apply(t, 2 * x, m - lo, t->add[x]); st_apply(t, 2 * x + 1, hi - m, t->add[x]); t->add[x] = 0;
}
static void st_build(SegTree *t, const long long *a, int x, int lo, int hi) {
    if (hi - lo == 1) { t->sum[x] = t->min[x] = a[lo]; return; }
    int m = (lo + hi) / 2;
    st_build(t, a, 2 * x, lo, m); st_build(t, a, 2 * x + 1, m, hi); st_pull(t, x);
}
/* n >= 1; devolve 0 se faltar memoria */
int st_init(SegTree *t, const long long *a, int n) {
    size_t c = 4 * (size_t)n;
    t->n = n; t->sum = calloc(c, sizeof(long long)); t->min = calloc(c, sizeof(long long)); t->add = calloc(c, sizeof(long long));
    if (!t->sum || !t->min || !t->add) return 0;
    st_build(t, a, 1, 0, n); return 1;
}
static void st_add_at(SegTree *t, int x, int lo, int hi, int l, int r, long long v) {
    if (r <= lo || hi <= l) return;
    if (l <= lo && hi <= r) { st_apply(t, x, hi - lo, v); return; }
    st_push(t, x, lo, hi);
    int m = (lo + hi) / 2;
    st_add_at(t, 2 * x, lo, m, l, r, v); st_add_at(t, 2 * x + 1, m, hi, l, r, v); st_pull(t, x);
}
static void st_query_at(SegTree *t, int x, int lo, int hi, int l, int r, long long *sum, long long *min) {
    if (r <= lo || hi <= l) return;
    if (l <= lo && hi <= r) { *sum += t->sum[x]; if (t->min[x] < *min) *min = t->min[x]; return; }
    st_push(t, x, lo, hi);
    int m = (lo + hi) / 2;
    st_query_at(t, 2 * x, lo, m, l, r, sum, min); st_query_at(t, 2 * x + 1, m, hi, l, r, sum, min);
}
void st_add(SegTree *t, int l, int r, long long v) { if (l < r) st_add_at(t, 1, 0, t->n, l, r, v); }
/* intervalo vazio: soma 0 e minimo LLONG_MAX */
void st_query(SegTree *t, int l, int r, long long *sum, long long *min) { *sum = 0; *min = LLONG_MAX; if (l < r) st_query_at(t, 1, 0, t->n, l, r, sum, min); }
void st_free(SegTree *t) { free(t->sum); free(t->min); free(t->add); }

/* --- tests --- */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
int main(void) {
    long long a[137]; unsigned s = 7; SegTree t;
    for (int i = 0; i < 137; i++) a[i] = i * 31 % 50 - 20;
    assert(st_init(&t, a, 137));
    for (int k = 0; k < 4000; k++) {
        s = s * 1103515245u + 12345u; int l = (s >> 8) % 138, r = (s >> 17) % 138;
        if (l > r) { int x = l; l = r; r = x; }
        if (k & 1) { long long v = (long long)(s >> 25) - 60; st_add(&t, l, r, v); for (int i = l; i < r; i++) a[i] += v; }
        else {
            long long sum, min, es = 0, em = LLONG_MAX; st_query(&t, l, r, &sum, &min);
            for (int i = l; i < r; i++) { es += a[i]; if (a[i] < em) em = a[i]; }
            assert(sum == es && min == em);
        }
    }
    st_free(&t); puts("ok"); return 0;
}
