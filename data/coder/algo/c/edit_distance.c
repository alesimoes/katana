#include <stdlib.h>
#include <string.h>

/* Levenshtein distance over bytes, one row of memory; -1 if out of memory */
int edit_distance(const char *a, const char *b) {
    size_t n = strlen(a), m = strlen(b);
    int *row = malloc((m + 1) * sizeof *row);
    if (!row) return -1;
    for (size_t j = 0; j <= m; j++) row[j] = (int)j;
    for (size_t i = 1; i <= n; i++) {
        int diag = row[0];
        row[0] = (int)i;
        for (size_t j = 1; j <= m; j++) {
            int best = diag + (a[i - 1] != b[j - 1]);
            if (row[j] + 1 < best) best = row[j] + 1;
            if (row[j - 1] + 1 < best) best = row[j - 1] + 1;
            diag = row[j];
            row[j] = best;
        }
    }
    int d = row[m];
    free(row);
    return d;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static void word(char *s, int max) {
    int n = rand() % max;
    for (int i = 0; i < n; i++) s[i] = 'a' + rand() % 3;
    s[n] = 0;
}

static int naive(const char *a, const char *b) {
    if (!*a) return (int)strlen(b);
    if (!*b) return (int)strlen(a);
    int x = naive(a + 1, b + 1) + (*a != *b), y = naive(a + 1, b) + 1, z = naive(a, b + 1) + 1;
    return x < y ? (x < z ? x : z) : (y < z ? y : z);
}
int main(void) {
    for (int t = 0; t < 1000; t++) {
        char a[8], b[8];
        word(a, 7); word(b, 7);
        assert(edit_distance(a, b) == naive(a, b));
    }
    assert(edit_distance("kitten", "sitting") == 3);
    puts("ok");
    return 0;
}
