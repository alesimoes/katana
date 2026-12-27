#include <stdlib.h>
#include <string.h>

/* writes the longest common subsequence in out (room for min(len) + 1) and returns its length; -1 if out of memory */
int lcs(const char *a, const char *b, char *out) {
    size_t n = strlen(a), m = strlen(b), w = m + 1;
    int *d = calloc((n + 1) * w, sizeof *d);
    if (!d) return -1;
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;)
            d[i * w + j] = a[i] == b[j] ? d[(i + 1) * w + j + 1] + 1
                         : d[(i + 1) * w + j] >= d[i * w + j + 1] ? d[(i + 1) * w + j] : d[i * w + j + 1];
    int len = d[0], k = 0;
    for (size_t i = 0, j = 0; i < n && j < m;) {
        if (a[i] == b[j]) { out[k++] = a[i]; i++; j++; }
        else if (d[(i + 1) * w + j] >= d[i * w + j + 1]) i++;
        else j++;
    }
    out[k] = 0;
    free(d);
    return len;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static void word(char *s, int max) {
    int n = rand() % max;
    for (int i = 0; i < n; i++) s[i] = 'a' + rand() % 3;
    s[n] = 0;
}

static int subsequence(const char *s, const char *of) {
    for (; *of && *s; of++) if (*s == *of) s++;
    return !*s;
}
int main(void) {
    for (int t = 0; t < 1000; t++) {
        char a[10], b[10], out[10], s[10];
        word(a, 9); word(b, 9);
        int n = (int)strlen(a), best = 0;
        for (int mask = 0; mask < 1 << n; mask++) {
            int k = 0;
            for (int i = 0; i < n; i++) if (mask >> i & 1) s[k++] = a[i];
            s[k] = 0;
            if (k > best && subsequence(s, b)) best = k;
        }
        assert(lcs(a, b, out) == best && (int)strlen(out) == best);
        assert(subsequence(out, a) && subsequence(out, b));
    }
    puts("ok");
    return 0;
}
