/* teste isolado do registro de modulos (src/module/registry.c) com modulos falsos: dependencia, fecho, chamada em andamento, geracao.
   Uso: sh tools/tooltest/modreg.sh */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#pragma GCC diagnostic ignored "-Wunused-function"
#define CPU_RELAX() ((void)0)
#define MKDIR(p) mkdir(p, 0755)
typedef struct { char *p; size_t n, cap; } Buf;
static void buf_str(Buf *b, const char *s) { const size_t l = strlen(s); b->p = realloc(b->p, b->n + l + 1); memcpy(b->p + b->n, s, l + 1); b->n += l; }
static void agent_home(char *h, size_t cap) { snprintf(h, cap, "%s", getenv("HOME")); }
#include "module/registry.c"
static void js_escape(Buf *b, const char *s, size_t n) { (void)n; buf_str(b, s); }

static int closed[4];
static void ca(void) { closed[0]++; }
static void cb(void) { closed[1]++; }
static void cc(void) { closed[2]++; }
static void fn(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "x"); }
static const CtTool TA[] = {{"ToolA", fn, 1, "", "", ""}}, TB[] = {{"ToolB", fn, 1, "", "", "", 0, "history,code!", "p,q"}};
static const ModSkill SC[] = {{"skill-c", "text of c"}};
static const Module A = {.name = "base", .desc = "a", MOD_LIST(tools, TA), .close = ca}, B = {.name = "mid", .desc = "b", .needs = "base", MOD_LIST(tools, TB), .close = cb},
                    C = {.name = "top", .desc = "c", .needs = "mid", MOD_LIST(skills, SC), .close = cc}, D = {.name = "net", .desc = "d", .off = 1}, E = {.name = "orphan", .desc = "e", .needs = "missing"};
static const Module *const ALL[] = {&A, &B, &C, &D, &E, NULL};
static const Module *mod_at(int i) { return ALL[i]; }
static const char *mod_left_out(int i) { return i == 0 ? "missing" : NULL; }

static int nt, nf;
#define T(name, c) do { nt++; if (c) printf("ok   %s\n", name); else { nf++; printf("FAIL %s (line %d)\n", name, __LINE__); } } while (0)
int main(void) {
    char m[2000], big[600]; char path[1200]; mod_file(path, sizeof path);
    T("default: on", mod_on("base") && mod_on("mid") && mod_on("top"));
    T(".off starts off", !mod_on("net"));
    T("a module whose base is not in the build stays off", !mod_on("orphan"));
    T("unknown name is off", !mod_on("nosuch"));
    unsigned g = g_mod.gen;
    T("off base", mod_set("base", 0, m, sizeof m) && !mod_on("base") && !mod_on("mid") && !mod_on("top"));
    T("off closes each one once", closed[0] == 1 && closed[1] == 1 && closed[2] == 1);
    T("generation goes up", g_mod.gen != g);
    T("note names what left", mod_take_note(big, sizeof big) && strstr(big, "ToolB") && !mod_take_note(big, sizeof big));
    int ow = -1; T("the tool is known but its module is off", mod_tool("ToolB", &ow) && !mod_is_on(ow));
    T("no tool left in the list", !mod_tool_at(0) && !mod_skill_at(0));
    T("base on again brings back the ones that need it", mod_set("base", 1, m, sizeof m) && mod_on("top"));
    mod_set("all", 0, m, sizeof m);
    T("on top turns on what it needs, and only that", mod_set("top", 1, m, sizeof m) && mod_on("base") && mod_on("mid") && !mod_on("net"));
    T("long text and extra arguments", mod_tool("ToolB", &ow) && mod_tool_text("ToolB", "history") == 1 && mod_tool_text("ToolB", "code") == 2 && mod_tool_also(mod_tool("ToolB", &ow), "q", 1) && !mod_tool_also(mod_tool("ToolB", &ow), "z", 1));
    memset(closed, 0, sizeof closed);
    const int ib = mod_index("base");
    T("enter", mod_enter(ib));
    mod_set("base", 0, m, sizeof m);
    T("off during a call: not closed yet, no new call", closed[0] == 0 && !mod_enter(ib));
    mod_leave(ib);
    T("closed when the call ends", closed[0] == 1);
    mod_set("top", 1, m, sizeof m); mod_enter(ib); mod_set("base", 0, m, sizeof m); mod_set("base", 1, m, sizeof m); closed[0] = 0; mod_leave(ib);
    T("off and on during a call: not closed", closed[0] == 0 && mod_on("base"));
    /* outro processo muda o arquivo */
    FILE *f = fopen(path, "w"); fprintf(f, "mid off\nsomeother off\n"); fclose(f);
    mod_poll(); T("a change made by another process", mod_on("base") && !mod_on("mid") && !mod_on("top"));
    mod_set("net", 1, m, sizeof m);
    f = fopen(path, "r"); size_t n = fread(big, 1, sizeof big - 1, f); big[n] = 0; fclose(f);
    T("choices for modules of another build are kept", strstr(big, "someother off") && strstr(big, "net on") && strstr(big, "mid off"));
    T("left out: said so", !mod_set("missing", 1, m, sizeof m) && strstr(m, "left out"));
    T("a wrong name changes nothing", !mod_set("base,nosuch", 0, m, sizeof m) && mod_on("base"));
    setenv("KATANA_MODULES", "-all,+net", 1); g_mod.st.size = -2; mod_poll();
    T("KATANA_MODULES", mod_on("net") && !mod_on("base"));
    Buf b = {0}; mod_json(&b); T("json", strstr(b.p, "\"name\":\"net\",\"on\":true") && strstr(b.p, "\"left_out\":[\"missing\"]")); free(b.p);
    printf("%s %d checks, %d failed\n", nf ? "FAIL" : "OK", nt, nf);
    return nf != 0;
}
