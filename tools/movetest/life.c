/* tools/movetest: a vida das pessoas e o projeto de jogo sem o katana inteiro, para compilar em segundos: sh tools/movetest/build.sh.
 * movetest life ... = katana studio life ...; movetest project ... = katana studio project ... KATANA_BIN: o katana pronto, para o acabamento das armas */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <setjmp.h>
#include <strings.h>
#include <time.h>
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
static void die(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("out of memory"); return p; }
static const StMaker *stu_part_at(int k);
static int stt_in(const char *list, const char *w) { char a[600], b[80]; snprintf(a, sizeof a, "|%s|", list); snprintf(b, sizeof b, "|%.70s|", w); return w[0] && !strchr(w, '|') && strstr(a, b) != NULL; }
static int ex_rmtree(const char *p) { (void)p; return 0; }
static const StTech *stu_tech_at(int k) { (void)k; return NULL; }
static void agent_home(char *o, size_t cap) { const char *h = getenv("HOME"); snprintf(o, cap, "%s", h && *h ? h : "."); }
static void mkdir_parents(const char *f) { char t[4500]; snprintf(t, sizeof t, "%s", f); for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0755); *q = '/'; } }
static int shq(const char *s, char *o, size_t cap) { size_t n = 0; if (cap < 3) return 0; o[n++] = '\''; for (; *s; s++) { if (n + 6 > cap) return 0; if (*s == '\'') { memcpy(o + n, "'\\''", 4); n += 4; } else o[n++] = *s; } o[n++] = '\''; o[n] = 0; return 1; }
static char *run_capture(const char *cmd, size_t maxb, int *rc, size_t *nout) {
    FILE *f = popen(cmd, "r"); char *b = malloc(maxb + 1), sink[4096]; size_t n = 0, r; if (!f || !b) { *rc = -1; return b; }
    while (n < maxb && (r = fread(b + n, 1, maxb - n, f)) > 0) n += r;
    while (fread(sink, 1, sizeof sink, f) > 0) { }
    const int st = pclose(f); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128; b[n] = 0; *nout = n; return b;
}
#define DR_SELF(o, n) (snprintf(o, n, "%s", getenv("KATANA_BIN") ? getenv("KATANA_BIN") : "/bin/false"), 1)
#define MVL_SELF(o, n) DR_SELF(o, n)
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "studio/all.c"
#include "studio/import/all.c"
#include "studio/geo/all.c"
#include "body/motion_all.c"
#include "studio/motion/rig.c"
#include "studio/motion/make.c"
#include "studio/object/shape.c"
#include "studio/motion/human.c"
#include "studio/motion/keys.c"
#include "studio/motion/frames.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/life.c"
#include "studio/director/all.c"
static const StMaker WORLD = {NULL, "city|house", "", "", 0, NULL, NULL}, LIFE = {mvl_make, MVL_KIND, MVL_HELP, MVL_SAMPLE, 0, "life", mvl_main};
static const StMaker *stu_part_at(int k) { return k == 0 ? &WORLD : k == 1 ? &LIFE : NULL; }
int main(int c, char **v) { return c > 1 && !strcmp(v[1], "project") ? dr_main_cmd(c - 2, v + 2) : c > 1 && !strcmp(v[1], "life") ? mvl_main(c - 2, v + 2) : 2; }
