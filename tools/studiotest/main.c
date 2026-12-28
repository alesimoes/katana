/* o estudio sozinho, sem o resto do katana: sh tools/studiotest/run.sh */
#define _GNU_SOURCE
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define ST_NO_PAGE
#include "studio/api.h"
/* modulos de mentira: uma fase em .json e um som em .wav, para testar o encaixe sem os modulos de verdade */
static int fake_level(const StAsk *a, StGot *g) {
    if (strstr(a->spec, "refuse")) { snprintf(g->error, sizeof g->error, "refuse is not a layout"); snprintf(g->next, sizeof g->next, "use \"layout\":\"hall\""); return 0; }
    FILE *f = fopen(a->out, "w"); if (!f) return 0;
    fprintf(f, "{\"w\":9,\"h\":3,\"rows\":[\"#########\",\"#.......#\",\"#########\"],\"start\":[1,1],\"things\":[{\"id\":\"c\",\"x\":3,\"y\":1},{\"id\":\"%s\",\"x\":7,\"y\":1}]}", strstr(a->spec, "other") ? "nobody" : "g"); fclose(f); return 1;
}
static int fake_sound(const StAsk *a, StGot *g) {
    (void)g; FILE *f = fopen(a->out, "wb"); if (!f) return 0;
    const int amp = strstr(a->spec, "loud") ? 32000 : 8000, n = 4410; const uint32_t h[] = {0x46464952, 36 + 2 * n, 0x45564157, 0x20746d66, 16, 0x00010001, 44100, 88200, 0x00100002, 0x61746164, 2 * n}; fwrite(h, 4, 11, f);
    for (int i = 0; i < n; i++) { const int16_t v = (int16_t)(i / 50 % 2 ? amp : -amp); fwrite(&v, 2, 1, f); }
    fclose(f); return 1;
}
static const StMaker FAKE[] = {{fake_level, "fakelevel", "test level", "{}", 0, NULL, NULL}, {fake_sound, "fakesound", "test sound", "{}", 0, NULL, NULL}, {fake_level, "fakeshape", "shape for tests", "{}", 1, NULL, NULL}};
static const StMaker *stu_part_at(int k) { const char *off = getenv("FAKE_OFF"); for (size_t i = 0; i < sizeof FAKE / sizeof *FAKE; i++) if (!(off && !strcmp(FAKE[i].kinds, off)) && k-- == 0) return &FAKE[i]; return NULL; }      /* o lugar do registro de modulos; FAKE_OFF desliga uma */
static void mkdir_parents(const char *f) { char t[4500]; snprintf(t, sizeof t, "%s", f); for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0755); *q = '/'; } }      /* a do agente faz o mesmo */
static const StTech FAKE_TECH = {"curves", fake_level, NULL, "test", "{}"};
static const StTech *stu_tech_at(int k) { return k ? NULL : &FAKE_TECH; }
#include "studio/all.c"
int main(int c, char **v) { return studio_main(c - 1, v + 1); }
