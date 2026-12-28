# C
checked: gcc 15.2 and clang 21 (examples compiled with warnings as errors and run under AddressSanitizer), 2026-12-27

## card
- Every malloc/realloc/fopen/read result is checked; realloc goes to a temporary pointer; one exit path frees everything (goto cleanup).
- Buffers travel with their size; snprintf, never sprintf/strcpy/strcat/gets; its return >= size means it was cut.
- Sizes are size_t; check n * size for overflow before malloc; do not compare signed with unsigned.
- Test: gcc -std=c17 -Wall -Wextra -g -fsanitize=address,undefined x.c -o x && ./x

## idioms
- State who owns each pointer in the function comment: "caller frees". Pair every T_new with a T_free that accepts NULL.
- Allocate from the variable, not from the type: p = malloc(n * sizeof *p). Use calloc for arrays that must start at zero (it also checks the product).
- Return 0 / -1 (or an enum) for the status and write the result through a pointer; keep errno handling next to the call that set it.
- static for every function not used outside the file; the header declares only the public ones, has an include guard and includes what it uses.
- f(void), not f(), for no parameters: before C23, f() means "any arguments". gcc 15 defaults to C23, where bool, true and false are keywords; pass -std= to be explicit.
- Read text by line with getline (POSIX) or fgets; loop on the read result, never on feof().
- strtol/strtod with endptr and errno to parse numbers; atoi cannot report an error.

## mistakes
- while (!feof(f)): processes the last line twice. Use while (fgets(b, sizeof b, f)).
- char c = getchar(): EOF is lost. getchar returns int.
- isalpha(c) with a negative char is undefined: isalpha((unsigned char)c).
- sizeof p on a pointer (or an array parameter) gives the pointer size, not the array size.
- p = realloc(p, n): on failure the old block leaks. Use a temporary.
- Returning the address of a local array; keeping a pointer into a buffer after realloc moved it.
- strncpy does not write the final 0 when the source fills the buffer. Prefer snprintf or memcpy plus the 0.
- printf formats: size_t %zu, ptrdiff_t %td, int64_t PRId64. A wrong format is undefined behaviour.
- Signed overflow is undefined, so "if (a + b < a)" may be removed. Test before: if (b > INT_MAX - a), or __builtin_add_overflow.
- for (size_t i = n - 1; i >= 0; i--) never ends. Use for (size_t i = n; i-- > 0;).
- memcpy with overlapping regions: use memmove. memcmp on structs also compares padding.
- Comparing by subtraction in qsort (return a - b) overflows: return (a > b) - (a < b).
- A missing prototype is an error in current gcc and clang, not a warning: include the header the man page names.

## memory
- After free(p) set p = NULL when the variable stays alive. Free in the reverse order of allocation.
- Growable array: capacity doubles, length and capacity in size_t, overflow checked (see example).
- Flexible array member: struct S { size_t n; char data[]; }; malloc(sizeof(struct S) + n).
- Large or input-sized buffers go on the heap; a VLA of user size overflows the stack.
- AddressSanitizer finds use after free, overflow and leaks; UBSan finds signed overflow, bad shifts and misalignment. valgrind when a rebuild is not possible.

## concurrency
- pthread: link with -pthread; check the return value (it is the error, errno is not set); join or detach every thread.
- Do not pass the address of a loop variable to pthread_create: give each thread its own struct.
- pthread_cond_wait always inside while (!condition), with the mutex held.
- Shared counters and flags: _Atomic with <stdatomic.h> or a mutex. volatile does not synchronize threads.
- In a signal handler only write a volatile sig_atomic_t or call async-signal-safe functions (no printf, no malloc).
- Data races: -fsanitize=thread (alone, not together with address).

## check
- one file: gcc -std=c17 -Wall -Wextra -Wshadow -Wconversion -g -fsanitize=address,undefined x.c -o x -lm && ./x
- syntax and types only: gcc -fsyntax-only -Wall -Wextra x.c
- project: make, or cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON && cmake --build build && ctest --test-dir build --output-on-failure
- static analysis: gcc -fanalyzer -c x.c, or clang-tidy x.c -- -Iinclude
- install (Debian/Ubuntu): sudo apt install build-essential clang clang-tidy cmake

## errors
- Fix the first error, then rebuild: the following ones are often its consequence.
- "implicit declaration of function": header missing, or a POSIX function under -std=c17: use -std=gnu17 or #define _POSIX_C_SOURCE 200809L before any include.
- "undefined reference to f" comes from the linker: the .c file or library with f is missing from the command. Libraries go after the sources; -lm for math.
- "multiple definition": a variable or function is defined in a header. Put extern in the header and the definition in one .c.
- "expected ';' before": look at the end of the line above. "unknown type name": header missing or included in a cycle.
- AddressSanitizer: read the first "#n" line that is in your file, then "allocated by" / "freed by".

## example
A growable array with overflow checks and one owner.
```c run
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int *v; size_t n, cap; } IntVec;

/* 0 ok, -1 out of memory; on failure the vector is unchanged */
static int vec_push(IntVec *a, int x) {
    if (a->n == a->cap) {
        size_t cap = a->cap ? a->cap * 2 : 8;
        if (cap < a->cap || cap > SIZE_MAX / sizeof *a->v) return -1;
        int *t = realloc(a->v, cap * sizeof *t);
        if (!t) return -1;
        a->v = t; a->cap = cap;
    }
    a->v[a->n++] = x;
    return 0;
}
static void vec_free(IntVec *a) { free(a->v); memset(a, 0, sizeof *a); }
static int cmp_int(const void *pa, const void *pb) {
    const int a = *(const int *)pa, b = *(const int *)pb;
    return (a > b) - (a < b);
}

int main(void) {
    IntVec a = {0};
    int rc = 1;
    for (int i = 0; i < 100; i++) if (vec_push(&a, 100 - i)) goto done;
    qsort(a.v, a.n, sizeof *a.v, cmp_int);
    if (a.n != 100 || a.v[0] != 1 || a.v[99] != 100) goto done;
    printf("%zu values\n", a.n);
    rc = 0;
done:
    vec_free(&a);
    return rc;
}
```
Parsing a number and reporting every failure.
```c run
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

/* 0 ok, -1 not a number, -2 out of range */
static int parse_int(const char *s, int *out) {
    char *end;
    errno = 0;
    const long v = strtol(s, &end, 10);
    if (end == s || *end) return -1;
    if (errno == ERANGE || v < INT_MIN || v > INT_MAX) return -2;
    *out = (int)v;
    return 0;
}
int main(void) {
    int v = 0;
    if (parse_int("42", &v) || v != 42) return 1;
    if (parse_int("4x", &v) != -1 || parse_int("", &v) != -1) return 2;
    return parse_int("99999999999999999999", &v) == -2 ? 0 : 3;
}
```
Threads that share a counter.
```c run
#include <pthread.h>
#include <stdatomic.h>

typedef struct { _Atomic long *total; int times; } Job;
static void *work(void *p) {
    Job *j = p;
    for (int i = 0; i < j->times; i++) atomic_fetch_add(j->total, 1);
    return NULL;
}
int main(void) {
    _Atomic long total = 0;
    pthread_t t[4];
    Job job[4];
    int started = 0;
    for (int i = 0; i < 4; i++) {
        job[i] = (Job){&total, 1000};
        if (pthread_create(&t[i], NULL, work, &job[i])) break;
        started++;
    }
    for (int i = 0; i < started; i++) pthread_join(t[i], NULL);
    return atomic_load(&total) == started * 1000L ? 0 : 1;
}
```

## sources
https://gcc.gnu.org/onlinedocs/gcc/ https://gcc.gnu.org/gcc-15/porting_to.html https://clang.llvm.org/docs/AddressSanitizer.html https://pubs.opengroup.org/onlinepubs/9799919799/ https://en.cppreference.com/w/c
