#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

static void copy_bad(const char *in) {
    char buf[16];
    strcpy(buf, in);                      // BUG:buffer-overflow
    puts(buf);
}
static void copy_ok(const char *in) {
    char buf[16];
    snprintf(buf, sizeof buf, "%s", in);
    puts(buf);
}
static void uaf_bad(void) {
    char *p = malloc(32);
    if (!p) return;
    free(p);
    printf("%s", p);                      // BUG:use-after-free
}
static void dfree_bad(void) {
    char *p = malloc(32);
    free(p);
    free(p);                              // BUG:double-free
}
static void free_ok(int x) {
    char *p = malloc(32);
    if (!p) return;
    if (x) { free(p); return; }
    p[0] = 0;
    free(p);
}
static int leak_bad(int x) {
    char *p = malloc(64);
    if (!p) return -1;
    if (x) return 0;                      // BUG:resource-leak
    free(p);
    return 1;
}
static void null_bad(void) {
    char *p = malloc(8);
    if (p == NULL) {
        p[0] = 1;                         // BUG:null-dereference
    }
    free(p);
}
static void off_bad(void) {
    int v[10];
    for (int i = 0; i <= 10; i++) v[i] = i;   // BUG:off-by-one
    printf("%d", v[0]);
}
static void off_ok(void) {
    int v[10];
    for (int i = 0; i < 10; i++) v[i] = i;
    printf("%d", v[0]);
}
static char *ret_bad(void) {
    char tmp[32] = "x";
    return tmp;                           // BUG:return-local-address
}
static void size_bad(int *out) {
    memset(out, 0, sizeof(out));          // BUG:sizeof-pointer
}
struct item { int a, b; };
static void alloc_ok(void) {
    struct item *a = (struct item *)malloc(sizeof *a);
    if (!a) return;
    a->a = 1;
    free(a);
}
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static int lock_bad(int x) {
    pthread_mutex_lock(&mu);
    if (x) return -1;                     // BUG:lock-not-released
    pthread_mutex_unlock(&mu);
    return 0;
}
static int lock_ok(int x) {
    pthread_mutex_lock(&mu);
    if (x) { pthread_mutex_unlock(&mu); return -1; }
    pthread_mutex_unlock(&mu);
    return 0;
}
static void toctou_bad(const char *path) {
    if (access(path, R_OK) == 0) {
        FILE *f = fopen(path, "r");       // BUG:check-then-use
        if (f) fclose(f);
    }
}
int main(int argc, char **argv) {
    if (argc < 2) return 1;
    printf(argv[1]);                      // BUG:format-string
    copy_bad(argv[1]);
    copy_ok(argv[1]);
    system(argv[1]);                      // BUG:command-injection
    char name[8];
    int n = atoi(argv[1]);
    if (n >= 0 && n < 8) name[n] = 0;
    name[atoi(argv[1])] = 1;              // BUG:unchecked-length
    printf("%s\n", name);
    return 0;
}
