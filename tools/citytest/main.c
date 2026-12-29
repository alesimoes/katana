/* teste isolado da cidade real (sem o resto do katana e sem modelo): python3 tools/citytest/sample.py <pasta>; sh tools/citytest/build.sh
 *   citytest <pasta>                                 invariantes, formatos, pedidos errados e repeticao
 *   citytest <saida.glb> '<json>' [semente] [x z] [max_tris] */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
static void *xalloc(size_t n, size_t sz) { void *p = calloc(n ? n : 1, sz); if (!p) abort(); return p; }
#include "../../src/vision/png.c"
#include "../../src/body/world_all.c"
#include "../../src/body/city_all.c"
static int g_n, g_bad;
static void ok(int c, const char *what, const char *more) { g_n++; if (!c) { g_bad++; printf("FAIL %s: %s\n", what, more); } }
static int mk(const char *js, uint64_t seed, double x, double z, long cap, const char *out, StGot *g) { StAsk a = {"part", "citymap", js, out, {x, 0, z}, seed, cap}; return city_make(&a, g); }
static unsigned char *slurp(const char *p, size_t *n) { *n = 0; FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f); unsigned char *b = malloc(*n + 1); if (fread(b, 1, *n, f) != *n) *n = 0; fclose(f); return b; }
static int same(const char *a, const char *b) { size_t n, m; unsigned char *p = slurp(a, &n), *q = slurp(b, &m); const int r = n && n == m && !memcmp(p, q, n); free(p); free(q); return r; }
int main(int argc, char **argv) {
    StGot g; setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 3 && !strcmp(argv[1], "tree")) { StAsk a = {"plant", argv[2], "{}", argv[3], {0, 0, 0}, 7, 0}; const int r = city_tree(&a, &g); printf("%s%s\n", g.note, g.error); return !r; }
    if (argc > 2) { const int r = mk(argv[2], argc > 3 ? strtoull(argv[3], 0, 10) : 1, argc > 5 ? atof(argv[4]) : 0, argc > 5 ? atof(argv[5]) : 0, argc > 6 ? atol(argv[6]) : 0, argv[1], &g); if (r) printf("%s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next); return !r; }
    if (argc < 2) { printf("citytest <folder of sample.py>\n"); return 2; }
    const char *d = argv[1]; char a[600], b[600], js[1500]; snprintf(a, sizeof a, "%s/a.glb", d); snprintf(b, sizeof b, "%s/b.glb", d);
    /* o mesmo lugar em XML e em PBF, e o mesmo pedido duas vezes: os mesmos bytes */
    snprintf(js, sizeof js, "{\"map\":\"%s/sample.osm\",\"relief\":\"%s/S28W041.hgt\"}", d, d); ok(mk(js, 3, 300, 240, 900000, a, &g), "xml + hgt", g.error); printf("%s\n", g.note);
    ok(mk(js, 3, 300, 240, 900000, b, &g) && same(a, b), "same seed, same bytes", g.error);
    ok(mk(js, 4, 300, 240, 900000, b, &g) && !same(a, b), "other seed, other file", g.error);
    snprintf(js, sizeof js, "{\"map\":\"%s/sample.osm.pbf\",\"relief\":\"%s/S28W041.hgt\"}", d, d); ok(mk(js, 3, 300, 240, 900000, b, &g) && same(a, b), "pbf equals xml", g.error);
    { size_t n; unsigned char *p = slurp(a, &n); ok(p && memmem(p, n, "\"copyright\":\"\xc2\xa9 OpenStreetMap contributors, ODbL", strlen("\"copyright\":\"\xc2\xa9 OpenStreetMap contributors, ODbL")) && memmem(p, n, "\"map\":{\"attribution\"", 20), "credit in the file", ""); free(p); }
    snprintf(js, sizeof js, "{\"map\":\"%s/sample.osm\",\"relief\":\"%s/dem.tif\"}", d, d); ok(mk(js, 3, 300, 240, 900000, b, &g), "xml + geotiff", g.error); printf("%s\n", g.note); ok(g_cn.minclear_bad == 0, "bridge clearance", g.note);
    ok(g_ck.sunk == 0, "no ground inside a building", g.note);
    for (int s = 1; s <= 4; s++) { snprintf(js, sizeof js, "{\"map\":\"%s/sample.osm\",\"relief\":[\"%s/dem.tif\"],\"fill\":%s,\"interiors\":%d,\"vegetation\":0.4,\"drive\":\"%s\"}", d, d, s & 1 ? "true" : "false", s, s & 2 ? "left" : "right"); ok(mk(js, (uint64_t)s, 160 + 60 * s, 200, s == 4 ? 250000 : 0, b, &g), "variation", g.error); }
    /* pedido errado: a chave no erro e uma proxima acao */
    static const struct { const char *js; double x; long cap; const char *want; } E[] = {{"{}", 0, 0, "map:"}, {"{\"map\":\"%s/none.osm\"}", 0, 0, "map:"}, {"{\"map\":\"%s/dem.tif\"}", 0, 0, "map:"}, {"{\"map\":\"%s/broken.osm.pbf\"}", 0, 0, "map:"}, {"{\"map\":\"%s/broken.osm\"}", 0, 0, "map:"}, {"{\"map\":\"%s/sample.osm\",\"center\":[1,1]}", 0, 0, "center:"}, {"{\"map\":\"%s/sample.osm\",\"center\":\"x\"}", 0, 0, "center:"}, {"{\"map\":\"%s/sample.osm\",\"relief\":\"%s/sample.osm\"}", 0, 0, "relief:"}, {"{\"map\":\"%s/sample.osm\",\"relief\":\"%s/far.tif\"}", 0, 0, "relief:"}, {"{\"map\":\"%s/sample.osm\",\"relief\":\"%s/broken.tif\"}", 0, 0, "relief:"}, {"{\"map\":\"%s/sample.osm\"}", 9000, 0, "size:"}, {"{\"map\":\"%s/sample.osm\"}", 0, 900, "max_tris:"}, {"{\"map\":\"%s/sample.osm\",\"fill\":7}", 0, 0, "fill:"}, {"{\"map\":\"%s/sample.osm\",\"drive\":\"up\"}", 0, 0, "drive:"}};
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
#pragma GCC diagnostic ignored "-Wformat-security"
    for (size_t i = 0; i < sizeof E / sizeof *E; i++) { snprintf(js, sizeof js, E[i].js, d, d); const int r = mk(js, 1, E[i].x, E[i].x, E[i].cap, b, &g); ok(!r && !strncmp(g.error, E[i].want, strlen(E[i].want)) && g.next[0], E[i].js, r ? "accepted" : g.error); }
    remove(a); remove(b); printf("citytest: %d checks, %d failures\n", g_n, g_bad); return g_bad != 0;
}
