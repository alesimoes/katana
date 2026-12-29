/* teste isolado dos ambientes (sem o resto do katana e sem modelo): sh tools/worldtest/build.sh
 *   worldtest                 invariantes, limites e repeticao, em varias sementes
 *   worldtest <tipo> <saida.glb> [semente] [x y z] [max_tris] [json] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include "../../src/body/world_all.c"
static int g_n, g_bad;
static void ok(int c, const char *what, const char *more) { g_n++; if (!c) { g_bad++; printf("FAIL %s: %s\n", what, more); } }
static int mk(const char *kind, uint64_t seed, double x, double y, double z, long cap, const char *js, const char *out, StGot *g) { StAsk a = {"part", kind, js, out, {x, y, z}, seed, cap}; return world_make(&a, g); }
static unsigned char *slurp(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); unsigned char *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) *n = 0; fclose(f); return b; }
/* a conferencia precisa enxergar defeito: estraga uma cena boa e espera a queixa certa */
static void broken(void) {
    static const char *const want[] = {"floating", "overlap", "door", "step", "no walkable path", "comes through a floor"};
    for (int k = 0; k < 6; k++) {
        wo_mem_begin((size_t)1 << 30); if (setjmp(g_wo.jb)) { ok(0, "broken scene", g_wo.err); wo_mem_end(); continue; }
        WoAsk a = {.kind = k == 5 ? WK_FARM : WK_HOUSE, .storeys = k == 5 ? 0 : 2, .river = 1, .X = k == 5 ? 130 : 10, .Z = k == 5 ? 110 : 11, .relief = 12, .veg = 0.3}; g_cfg = (WoCfg){99, 1, 1, 1, 0.3, 60000}; uint64_t s = 1; for (;; s++) { wo_mem_end(); wo_scene(&a, s); wo_check(); if (!g_rep.fails || s > 30) break; }
        ok(!g_rep.fails, "sound scene before breaking", g_rep.first);
        if (k == 0) { wo_entity(); wo_b(0, 1, 20, 21, 0, 1, WM_WOOD, WF_SOLID); }
        if (k == 1) { wo_entity(); wo_b(-4.95, -4.0, 0.1, 1, -1, 1, WM_WOOD, WF_SOLID); }
        if (k == 2) g_sc.d[0].w = 0.6;
        if (k == 3) { for (int i = 0; i < g_sc.np; i++) if (g_sc.p[i].flags & WF_STEP) { g_sc.p[i + 2].c[1] += 0.05; break; } }
        if (k == 4) { const WoDoor *d = &g_sc.d[g_sc.nd - 1]; for (int i = 0; i < g_sc.nd; i++) if (g_sc.d[i].kind == WD_ENTRY) { d = &g_sc.d[i]; const WoF o = g_sc.f; g_sc.f = d->f; g_sc.ent = d->ent; wo_b(-0.6, 0.6, 0, 2.2, -0.05, 0.05, WM_BRICK, WF_SOLID); g_sc.f = o; } }
        if (k == 5) for (int i = 0; i < g_sc.ter.nx * g_sc.ter.nz; i++) g_sc.ter.h[i] += 0.8;
        setenv("WO_CHECK_ALL", "0", 1); unsetenv("WO_CHECK_ALL"); wo_check(); ok(g_rep.fails > 0, "defect is seen", want[k]); if (k < 2 || k == 5) ok(strstr(g_rep.first, want[k]) != NULL, want[k], g_rep.first); wo_mem_end();
    }
}
int main(int argc, char **argv) {
    StGot g; setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 2) {
        const int r = mk(argv[1], argc > 3 ? strtoull(argv[3], 0, 10) : 1, argc > 6 ? atof(argv[4]) : 0, argc > 6 ? atof(argv[5]) : 0, argc > 6 ? atof(argv[6]) : 0, argc > 7 ? atol(argv[7]) : 0, argc > 8 ? argv[8] : "{}", argv[2], &g);
        if (r) printf("%s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next);
        return !r;
    }
    const char *t = getenv("TMPDIR"); char f1[400], f2[400], w[200]; snprintf(f1, sizeof f1, "%s/worldtest-a.glb", t ? t : "/tmp"); snprintf(f2, sizeof f2, "%s/worldtest-b.glb", t ? t : "/tmp");
    static const struct { const char *kind; double x, y, z; long cap; const char *js; int seeds; } C[] = {
        {"city", 0, 0, 0, 0, "{}", 12}, {"city", 200, 0, 130, 150000, "{\"storeys\":6}", 4}, {"city", 45, 0, 60, 60000, "{}", 6}, {"hillside", 0, 0, 0, 0, "{}", 12}, {"hillside", 80, 0, 70, 200000, "{}", 5}, {"farm", 0, 0, 0, 0, "{}", 14}, {"farm", 220, 0, 180, 60000, "{\"relief\":26}", 6}, {"farm", 0, 0, 0, 0, "{\"river\":false}", 5},
        {"landscape", 0, 0, 0, 0, "{}", 8}, {"landscape", 400, 0, 300, 40000, "{\"relief\":60}", 5}, {"house", 0, 0, 0, 0, "{}", 25}, {"house", 10, 0, 11, 0, "{\"storeys\":2}", 25}, {"house", 5.6, 0, 11, 0, "{}", 10}, {"apartments", 0, 0, 0, 60000, "{}", 10}, {"apartments", 17, 0, 17, 90000, "{\"storeys\":8}", 4}, {"shop", 0, 0, 0, 0, "{\"storeys\":2}", 20}, {"barn", 0, 0, 0, 0, "{}", 3},
        {"tree", 0, 0, 0, 0, "{}", 5}, {"pine", 0, 20, 0, 0, "{}", 3}, {"palm", 0, 0, 0, 0, "{}", 3}, {"shrub", 0, 0, 0, 0, "{}", 3}, {"rock", 0, 0, 0, 0, "{}", 3}, {"streetlamp", 0, 8, 0, 0, "{}", 1}, {"bench", 0, 0, 0, 0, "{}", 1}, {"busstop", 0, 0, 0, 0, "{}", 1}, {"car", 0, 0, 0, 0, "{}", 3},
        {"realm", 0, 0, 0, 0, "{\"era\":\"medieval\"}", 6}, {"realm", 320, 0, 280, 0, "{\"river\":false}", 2}, {"castle", 0, 0, 0, 0, "{}", 3}, {"village", 0, 0, 0, 0, "{}", 6}, {"village", 260, 0, 220, 0, "{}", 2}, {"cottage", 0, 0, 0, 0, "{}", 12}, {"townhouse", 0, 0, 0, 0, "{}", 8}, {"tavern", 0, 0, 0, 0, "{}", 4}, {"smithy", 0, 0, 0, 0, "{}", 3}, {"church", 0, 0, 0, 0, "{}", 2}, {"windmill", 0, 0, 0, 0, "{}", 2}, {"great_hall", 0, 0, 0, 0, "{}", 2}, {"great_hall", 24, 0, 11, 0, "{}", 2}, {"keep", 0, 0, 0, 0, "{}", 2}, {"era_tuft", 0, 0, 0, 0, "{}", 2}, {"era_wheat", 0, 0, 0, 0, "{}", 2}};
    for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) for (int s = 1; s <= C[i].seeds; s++) { snprintf(w, sizeof w, "%s case %zu seed %d", C[i].kind, i, s); ok(mk(C[i].kind, (uint64_t)s, C[i].x, C[i].y, C[i].z, C[i].cap, C[i].js, f1, &g), w, g.error); }
    /* mesma semente, mesmos bytes; outra semente, outro arquivo */
    static const char *const same[] = {"city", "hillside", "farm", "landscape", "house", "tree", "realm", "cottage"};
    for (int i = 0; i < 8; i++) { size_t n1 = 0, n2 = 0; mk(same[i], 5, 0, 0, 0, 0, "{}", f1, &g); mk(same[i], 5, 0, 0, 0, 0, "{}", f2, &g); unsigned char *a = slurp(f1, &n1), *b = slurp(f2, &n2); ok(n1 && n1 == n2 && !memcmp(a, b, n1), "same seed, same bytes", same[i]); free(b); mk(same[i], 6, 0, 0, 0, 0, "{}", f2, &g); b = slurp(f2, &n2); ok(n1 != n2 || memcmp(a, b, n1), "other seed, other file", same[i]); free(a); free(b); }
    /* pedido errado: a chave no erro e uma proxima acao */
    static const struct { const char *kind; double x, y, z; long cap; const char *js, *want; } E[] = {{"dragon", 0, 0, 0, 0, "{}", "kind:"}, {"house", 3, 0, 3, 0, "{}", "size:"}, {"house", 0, 0, 0, 0, "{\"storeys\":9}", "storeys:"}, {"house", 7, 0, 7.8, 0, "{\"storeys\":2}", "size:"}, {"city", 0, 0, 0, 300, "{}", "max_tris:"}, {"farm", 0, 0, 0, 0, "{\"river\":\"maybe\"}", "river:"}, {"landscape", 0, 0, 0, 0, "{\"relief\":150}", "relief:"}, {"city", 0, 0, 0, 0, "{\"vegetation\":7}", "vegetation:"}, {"apartments", 0, 0, 0, 0, "{\"storeys\":1}", "storeys:"}, {"realm", 50, 0, 50, 0, "{}", "size:"}, {"cottage", 3, 0, 3, 0, "{}", "size:"}, {"realm", 0, 0, 0, 0, "{\"era\":\"roman\"}", "era:"}};
    /* a cena de epoca leva os pontos que a historia usa, e coordenadas de textura em toda superficie */
    { size_t n; mk("realm", 3, 0, 0, 0, 0, "{}", f1, &g); unsigned char *b = slurp(f1, &n); static const char *const P[] = {"\"castle\":[", "\"gate\":[", "\"great_hall\":[", "\"throne\":[", "\"keep\":[", "\"church\":[", "\"tavern\":[", "\"smithy\":[", "\"market\":[", "\"well\":[", "\"mill\":[", "\"bridge\":[", "TEXCOORD_0"}; uint32_t jl = 0; if (n > 20) memcpy(&jl, b + 12, 4); if (n > 20) b[20 + jl] = 0; for (size_t i = 0; i < sizeof P / sizeof *P; i++) ok(n > 20 && strstr((char *)b + 20, P[i]) != NULL, "realm carries", P[i]); free(b); }
    for (size_t i = 0; i < sizeof E / sizeof E[0]; i++) { const int r = mk(E[i].kind, 1, E[i].x, E[i].y, E[i].z, E[i].cap, E[i].js, f1, &g); ok(!r && !strncmp(g.error, E[i].want, strlen(E[i].want)) && g.next[0], E[i].want, g.error); }
    { const int r = mk("bench", 1, 0, 0, 0, 0, "{}", "/nonexistent-dir/x.glb", &g); ok(!r && strstr(g.error, "cannot write"), "unwritable output", g.error); }
    broken(); remove(f1); remove(f2); printf("worldtest: %d checks, %d failures\n", g_n, g_bad); return g_bad != 0;
}
