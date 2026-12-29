/* o projeto de jogo sozinho, sem o resto do katana: sh tools/directortest/run.sh. KATANA_BIN: o katana pronto, para fazer modelos e jogar no Godot */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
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
static const StMaker WORLD = {NULL, "city|hillside|farm|landscape|house|apartments|shop|barn", "", "", 0, NULL, NULL};
static const StMaker ERA = {NULL, "realm|castle|village|tavern", "", "", 0, NULL, NULL};
static const StMaker CITY = {NULL, "", "", "", 1, "city", NULL};
static const StMaker *stu_part_at(int k) { return k == 0 ? &WORLD : k == 1 ? &CITY : k == 2 ? &ERA : NULL; }
static int ex_rmtree(const char *p) { (void)p; return 0; }
static void agent_home(char *o, size_t cap) { const char *h = getenv("HOME"); snprintf(o, cap, "%s", h && *h ? h : "."); }
static const StTech *stu_tech_at(int k) { (void)k; return NULL; }
static void mkdir_parents(const char *f) { char t[4500]; snprintf(t, sizeof t, "%s", f); for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(t, 0755); *q = '/'; } }
static int shq(const char *s, char *o, size_t cap) { size_t n = 0; if (cap < 3) return 0; o[n++] = '\''; for (; *s; s++) { if (n + 6 > cap) return 0; if (*s == '\'') { memcpy(o + n, "'\\''", 4); n += 4; } else o[n++] = *s; } o[n++] = '\''; o[n] = 0; return 1; }
static char *run_capture(const char *cmd, size_t maxb, int *rc, size_t *nout) {
    FILE *f = popen(cmd, "r"); char *b = malloc(maxb + 1), sink[4096]; size_t n = 0, r; if (!f || !b) { *rc = -1; return b; }
    while (n < maxb && (r = fread(b + n, 1, maxb - n, f)) > 0) n += r;
    while (fread(sink, 1, sizeof sink, f) > 0) { }
    const int st = pclose(f); *rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128; b[n] = 0; *nout = n; return b;
}
static void agent_home(char *o, size_t cap) { const char *h = getenv("HOME"); snprintf(o, cap, "%s", h ? h : "."); }
static int ex_rmtree(const char *p) {
    struct stat st; if (lstat(p, &st)) return 0; if (!S_ISDIR(st.st_mode)) return unlink(p) == 0;
    DIR *d = opendir(p); for (struct dirent *e; d && (e = readdir(d)); ) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) { char c[4600]; snprintf(c, sizeof c, "%.4200s/%.300s", p, e->d_name); ex_rmtree(c); }
    if (d) closedir(d); return rmdir(p) == 0;
}
#define DR_SELF(o, n) (snprintf(o, n, "%s", getenv("KATANA_BIN") ? getenv("KATANA_BIN") : "/bin/false"), 1)
#include "studio/all.c"
#include "studio/director/all.c"
int main(int c, char **v) { return dr_main_cmd(c - 1, v + 1); }
