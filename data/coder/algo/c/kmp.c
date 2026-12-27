#include <stdlib.h>
#include <string.h>

/* writes up to max start positions of p in s (overlaps included) and returns the total found; -1 if out of memory */
long kmp_search(const char *s, const char *p, long *out, long max) {
    size_t m = strlen(p), k = 0;
    long found = 0;
    if (!m) return 0;
    size_t *fail = calloc(m, sizeof *fail);
    if (!fail) return -1;
    for (size_t i = 1; i < m; i++) {
        while (k && p[i] != p[k]) k = fail[k - 1];
        if (p[i] == p[k]) k++;
        fail[i] = k;
    }
    k = 0;
    for (size_t i = 0; s[i]; i++) {
        while (k && s[i] != p[k]) k = fail[k - 1];
        if (s[i] == p[k]) k++;
        if (k == m) {
            if (found < max) out[found] = (long)(i + 1 - m);
            found++;
            k = fail[k - 1];
        }
    }
    free(fail);
    return found;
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
    for (int t = 0; t < 3000; t++) {
        char s[40], p[6];
        long out[40], n = 0;
        word(s, 40); word(p, 6);
        long got = kmp_search(s, p, out, 40);
        for (size_t i = 0; *p && i + strlen(p) <= strlen(s); i++)
            if (!strncmp(s + i, p, strlen(p))) { assert(n < got && out[n] == (long)i); n++; }
        assert(got == n);
    }
    puts("ok");
    return 0;
}
