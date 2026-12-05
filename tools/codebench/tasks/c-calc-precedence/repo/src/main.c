/* calc: avalia uma expressao aritmetica.
 *   ./calc "1 + 2 * 3"      -> 7
 *   echo "2^10" | ./calc    -> 1024 (uma expressao por linha)
 * Erros vao para stderr com "error: ..." e o programa sai com 1. */
#include <stdio.h>
#include <string.h>
#include "ast.h"

static int run(const char *line) {
    char err[256] = "";
    Node *n = parse(line, err, sizeof err);
    if (!n) { fprintf(stderr, "error: %s\n", err); return 1; }
    double v;
    int rc = eval(n, &v, err, sizeof err);
    node_free(n);
    if (rc) { fprintf(stderr, "error: %s\n", err); return 1; }
    printf("%.10g\n", v);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        char buf[4096] = "";
        for (int i = 1; i < argc; i++) {
            if (i > 1) strncat(buf, " ", sizeof buf - strlen(buf) - 1);
            strncat(buf, argv[i], sizeof buf - strlen(buf) - 1);
        }
        return run(buf);
    }
    char line[4096];
    int status = 0;
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0]) continue;
        if (run(line)) status = 1;
    }
    return status;
}
