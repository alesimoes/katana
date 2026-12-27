#include <stdlib.h>
#include <string.h>

/* longest substring without a repeated byte */
size_t longest_unique(const char *s) {
    size_t last[256] = {0}, start = 0, best = 0;      /* last[c]: position after the last c */
    for (size_t i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if (last[c] > start) start = last[c];
        last[c] = i + 1;
        if (i + 1 - start > best) best = i + 1 - start;
    }
    return best;
}

/* maximum of every window of size k (1 <= k <= n) into out[n - k + 1]; monotonic deque, O(n) */
int window_max(const int *v, int n, int k, int *out) {
    int *q = malloc(n * sizeof *q), h = 0, t = 0;
    if (!q) return -1;
    for (int i = 0; i < n; i++) {
        while (t > h && v[q[t - 1]] <= v[i]) t--;
        q[t++] = i;
        if (q[h] <= i - k) h++;
        if (i >= k - 1) out[i - k + 1] = v[q[h]];
    }
    free(q);
    return 0;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static void word(char *s, int max) {
    int n = rand() % max;
    for (int i = 0; i < n; i++) s[i] = 'a' + rand() % 3;
    s[n] = 0;
}

int main(void) {
    for (int t = 0; t < 2000; t++) {
        char s[30];
        word(s, 30);
        size_t want = 0, len = strlen(s);
        for (size_t i = 0; i < len; i++)
            for (size_t j = i; j < len && !memchr(s + i, s[j], j - i); j++)
                if (j - i + 1 > want) want = j - i + 1;
        assert(longest_unique(s) == want);
        int v[30], out[30], n = 1 + rand() % 30, k = 1 + rand() % n;
        for (int i = 0; i < n; i++) v[i] = rand() % 50;
        assert(window_max(v, n, k, out) == 0);
        for (int i = 0; i + k <= n; i++) {
            int m = v[i];
            for (int j = i; j < i + k; j++) if (v[j] > m) m = v[j];
            assert(out[i] == m);
        }
    }
    puts("ok");
    return 0;
}
