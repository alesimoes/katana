/* tools/horsetest: o cavalo do estudio sem o katana inteiro, para compilar em segundos: sh tools/horsetest/build.sh (docs/studio/horse.md) */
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
#include <pthread.h>
#define ST_NO_PAGE
#include "studio/api.h"
static void die(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("out of memory"); return p; }
static const StMaker *stu_part_at(int k);
static int stt_in(const char *list, const char *w) { char a[600], b[80]; snprintf(a, sizeof a, "|%s|", list); snprintf(b, sizeof b, "|%.70s|", w); return w[0] && !strchr(w, '|') && strstr(a, b) != NULL; }
static int fs_is_abs(const char *p) { return *p == '/'; }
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
#include "studio/motion/ground.c"
#include "studio/motion/keys.c"
#include "studio/motion/frames.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/swing.c"
#include "studio/motion/check.c"
#include "studio/motion/life.c"
#include "studio/horse/all.c"
static const StMaker *stu_part_at(int k) { (void)k; return NULL; }
int main(int c, char **v) {
    if (c > 2 && !strcmp(v[1], "make")) { HzSpec s; static SiModel m; HzRide r; hz_spec0(&s); s.tack = c > 3 ? atoi(v[3]) : 0; s.blanket = 1; s.look.coat = &HZ_COATS[c > 4 ? atoi(v[4]) : 0]; s.bulk = c > 5 ? atof(v[5]) : 0; s.armor = s.tack == 3; s.cut.feather = s.bulk > 0.5; s.look.face = 2; s.look.socks[2] = 0.3; if (!hz_make(&s, &m, &r)) { puts(g_si_err); return 1; } for (int i = 0; i < HZ_NCLIP; i++) { HzClip k; hz_clip(i, s.cut.side, &k); hz_store(&m, &k, s.height / HZ_W); hz_clipfree(&k); } printf("%d triangles %d points\n", m.nt, m.nv); return !si_glb_write(&m, "horse", NULL, v[2]); }
    if (c > 1 && !strcmp(v[1], "outline")) { static HzField f; hz_field(&f, c > 2 ? atof(v[2]) : 0); hz_ascii(&f, 0, 0.02); hz_ascii(&f, 1, 0.02); return 0; }
    if (c > 1 && !strcmp(v[1], "check")) return hz_check(c > 2, c > 2 && strcmp(v[2], "all") ? v[2] : NULL);
    return 2;
}
