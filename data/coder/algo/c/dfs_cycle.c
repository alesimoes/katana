#include <stdlib.h>

typedef struct { int u, v, w; } Edge;

/* 1 if the directed graph has a cycle, 0 if not, -1 if out of memory. Iterative DFS with three colours. */
int has_cycle(int n, int m, const Edge *e) {
    int *head = malloc(n * sizeof *head), *next = malloc((m ? m : 1) * sizeof *next), *stack = malloc(n * sizeof *stack);
    char *colour = calloc(n, 1);       /* 0 new, 1 on the stack, 2 done */
    int found = 0;
    if (!head || !next || !stack || !colour) { found = -1; goto out; }
    for (int i = 0; i < n; i++) head[i] = -1;
    for (int i = 0; i < m; i++) { next[i] = head[e[i].u]; head[e[i].u] = i; }
    for (int r = 0; r < n && !found; r++) {
        if (colour[r]) continue;
        int top = 0;
        stack[top++] = r; colour[r] = 1;
        while (top && !found) {
            int u = stack[top - 1], i = head[u];
            if (i < 0) { colour[u] = 2; top--; continue; }
            head[u] = next[i];                      /* consume the edge */
            int v = e[i].v;
            if (colour[v] == 1) found = 1;
            else if (!colour[v]) { colour[v] = 1; stack[top++] = v; }
        }
    }
out:
    free(head); free(next); free(stack); free(colour);
    return found;
}

/* --- tests --- */
#include <assert.h>
#include <stdio.h>
static int random_graph(Edge *e, int n, int lo, int hi) {
    int m = rand() % (2 * n + 1);
    for (int i = 0; i < m; i++) e[i] = (Edge){rand() % n, rand() % n, lo + rand() % (hi - lo + 1)};
    return m;
}

int main(void) {
    for (int t = 0; t < 2000; t++) {
        int n = 1 + rand() % 7;
        Edge e[15];
        int m = random_graph(e, n, 1, 1), reach[7][7] = {{0}}, want = 0;
        for (int i = 0; i < m; i++) reach[e[i].u][e[i].v] = 1;
        for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (reach[i][k] && reach[k][j]) reach[i][j] = 1;
        for (int i = 0; i < n; i++) want |= reach[i][i];
        assert(has_cycle(n, m, e) == want);
    }
    puts("ok");
    return 0;
}
