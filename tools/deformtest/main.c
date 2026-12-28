/* teste isolado de src/body/deform_* (sem o resto do katana): sh tools/deformtest/build.sh && tools/deformtest/deformtest */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#define BODY_ALONE
#include "../../src/body/all.c"
#include "../../src/body/deform_test.c"
int main(int argc, char **argv) {
    if (argc > 3 && !strcmp(argv[1], "make")) return bt_make(argv[2], argv[3], argc > 4 ? atol(argv[4]) : 0);
    struct { const char *n; void (*f)(void); } t[] = {{"geometry", bt_geometry}, {"skin", bt_skin}, {"soft", bt_soft}, {"bend", bt_cloth_bend}, {"friction", bt_cloth_friction}, {"sphere", bt_cloth_sphere}, {"hair", bt_hair}};
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (argc < 2 || !strcmp(argv[1], t[i].n)) bt_run(t[i].n, t[i].f);
    printf("body deform: %d checks, %d failures\n", g_bt_n, g_bt_f); return g_bt_f != 0;
}
