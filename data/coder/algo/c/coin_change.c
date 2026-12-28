#include <limits.h>
#include <stdlib.h>

/* fewest coins that make amount, or -1 if impossible (or out of memory). Coins > 0 */
int min_coins(const int *coin, int n, int amount) {
    int *best = malloc(((size_t)amount + 1) * sizeof *best);
    if (!best) return -1;
    best[0] = 0;
    for (int a = 1; a <= amount; a++) {
        best[a] = INT_MAX;
        for (int i = 0; i < n; i++)
            if (coin[i] <= a && best[a - coin[i]] != INT_MAX && best[a - coin[i]] + 1 < best[a]) best[a] = best[a - coin[i]] + 1;
    }
    int r = best[amount] == INT_MAX ? -1 : best[amount];
    free(best);
    return r;
}

/* number of multisets of coins (distinct values) that make amount */
unsigned long long count_ways(const int *coin, int n, int amount) {
    unsigned long long *ways = calloc((size_t)amount + 1, sizeof *ways);
    if (!ways) return 0;
    ways[0] = 1;
    for (int i = 0; i < n; i++)                 /* coins outside: order does not count */
        for (int a = coin[i]; a <= amount; a++) ways[a] += ways[a - coin[i]];
    unsigned long long r = ways[amount];
    free(ways);
    return r;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static void all(const int *coin, int n, int rest, int used, int *best, long *ways) {
    if (!n) {
        if (!rest) { ++*ways; if (*best < 0 || used < *best) *best = used; }
        return;
    }
    for (int k = 0; k * coin[0] <= rest; k++) all(coin + 1, n - 1, rest - k * coin[0], used + k, best, ways);
}
int main(void) {
    static const int set[][3] = {{1, 3, 4}, {2, 5, 7}, {3, 6, 9}, {1, 5, 10}};
    for (int s = 0; s < 4; s++) for (int a = 0; a <= 40; a++) {
        int best = -1;
        long ways = 0;
        all(set[s], 3, a, 0, &best, &ways);
        assert(min_coins(set[s], 3, a) == best);
        assert(count_ways(set[s], 3, a) == (unsigned long long)ways);
    }
    puts("ok");
    return 0;
}
