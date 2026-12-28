/* teste isolado dos materiais do estudio (docs/studio/materials.md), sem o resto do katana: sh tools/mattest/build.sh
 *   mattest selftest                          verificacoes com resposta conhecida
 *   mattest make <tipo> '<json>' saida.glb [x y z]   a entrada do modulo, como a espinha chama
 *   mattest sheet saida.png nome [nome...]    folha para olhar: bola, chao 2x2, cor, relevo, normal, ORM
 *   mattest graph <nome>  |  mattest maps '<json>' pasta   texto do material; PNGs separados (relevo em 16 bits) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <time.h>
static void die(const char *m) { fprintf(stderr, "%s\n", m); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("sem memoria"); return p; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#define MTL_ALONE
#include "studio/mat/all.c"
#include "view.c"
#include "checks.c"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
static void save(const char *path, const uint8_t *px, int w, int h, int ch, int bits) { CyBuf o = {0}; mtl_png(&o, px, w, h, ch, bits); if (!mtl_write(path, o.p, o.n)) die(g_mtl_err); cy_free(&o); }
static int run(const char *kind, const char *spec, const char *out, const double *size, uint64_t seed, long tris, StGot *g) { StAsk a = { "part", kind, spec, out, {size ? size[0] : 0, size ? size[1] : 0, size ? size[2] : 0}, seed, tris }; return mtl_make(&a, g); }
static void sheet(const char *out, int n, char **nm) {
    const int S = 256, W = S * 6; uint8_t *px = calloc((size_t)W * (size_t)S * (size_t)n, 3);
    for (int i = 0; i < n; i++) {
        MtlMat t; const double t0 = now(); char js[4000]; if (nm[i][0] == '{') snprintf(js, sizeof js, "%s", nm[i]); else snprintf(js, sizeof js, "{\"material\":\"%s\"}", nm[i]);
        g_mtl_err[0] = g_mtl_next[0] = 0; if (!mtl_material(mtl_jparse(js, strlen(js)), "concrete", 512, 7, 32, &t)) { printf("%s: %s | %s\n", nm[i], g_mtl_err, g_mtl_next); continue; }
        const double t1 = now(); float *v = calloc((size_t)(2 * S * S) * 3, sizeof *v); ViewJob j = { &t, v, S, 1 }; mtl_rows(view_row, &j, S, 4);
        MtlBuf a = t.m[MO_ALBEDO], h = t.m[MO_HEIGHT], nr = t.nrm; double lo = 1, hi = 0; for (size_t k = 0; k < 512 * 512; k++) { const double l = (a.p[k * 3] + a.p[k * 3 + 1] + a.p[k * 3 + 2]) / 3; if (l < lo) lo = l; if (l > hi) hi = l; }
        for (int y = 0; y < S; y++) for (int x = 0; x < W; x++) {
            uint8_t *d = px + ((size_t)(i * S + y) * (size_t)W + (size_t)x) * 3; const int c = x / S, q = x % S; const size_t k = (size_t)(y * 2) * 512 + (size_t)(q * 2);
            for (int e = 0; e < 3; e++) d[e] = c < 2 ? mtl_u8(v[((size_t)y * (size_t)(2 * S) + (size_t)x) * 3 + (size_t)e]) : c == 2 ? mtl_u8(a.p[k * 3 + (size_t)e]) : c == 3 ? mtl_u8(h.p[k]) : c == 4 ? mtl_u8(nr.p[k * 3 + (size_t)e] * .5f + .5f) : mtl_u8(t.m[e == 0 ? MO_AO : e == 1 ? MO_ROUGH : MO_METAL].p[k]);
        }
        printf("%-14s %5.0f ms  seam color %.2f height %.2f  mean rough %.2f ao %.2f height %.2f  color %.2f..%.2f\n", nm[i][0] == '{' ? "custom" : nm[i], (t1 - t0) * 1000, mtl_seam(&a), mtl_seam(&h), mtl_mean(&t.m[MO_ROUGH], 0), mtl_mean(&t.m[MO_AO], 0), mtl_mean(&h, 0), lo, hi);
        free(v); mtl_free_all();
    }
    save(out, px, W, S * n, 3, 8); free(px);
}
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc >= 4 && !strcmp(argv[1], "sheet")) { sheet(argv[2], argc - 3, argv + 3); return 0; }
    if (argc >= 3 && !strcmp(argv[1], "graph")) { const MtlPreset *p = mtl_preset(argv[2]); if (!p) return 1; puts(p->graph); return 0; }
    if (argc >= 5 && !strcmp(argv[1], "make")) { StGot g; double z[3] = {0, 0, 0}; for (int i = 0; i < 3 && 5 + i < argc; i++) z[i] = atof(argv[5 + i]); const int ok = run(argv[2], argv[3], argv[4], z, 7, 0, &g); if (ok) printf("%s\n", g.note); else printf("error: %s\nnext: %s\n", g.error, g.next); return !ok; }
    if (argc >= 4 && !strcmp(argv[1], "maps")) {
        MtlMat t; if (!mtl_material(mtl_jparse(argv[2], strlen(argv[2])), "concrete", 512, 7, 32, &t)) { printf("error: %s\nnext: %s\n", g_mtl_err, g_mtl_next); return 1; }
        char p[1200]; MtlTex x; mtl_pack(&t, &x); static const char *const N[] = {"color", "normal", "orm", "emissive"}; mkdir(argv[3], 0755);
        for (int k = 0; k < MT_N; k++) if (x.ch[k]) { snprintf(p, sizeof p, "%s/%s_%s.png", argv[3], t.name, N[k]); save(p, x.px[k], x.w, x.h, x.ch[k], 8); }
        uint8_t *h = calloc((size_t)x.w * (size_t)x.h, 2); for (size_t i = 0; i < (size_t)x.w * (size_t)x.h; i++) { const unsigned v = (unsigned)(t.m[MO_HEIGHT].p[i] * 65535 + 0.5f); h[i * 2] = (uint8_t)(v >> 8); h[i * 2 + 1] = (uint8_t)v; }
        snprintf(p, sizeof p, "%s/%s_height.png", argv[3], t.name); save(p, h, x.w, x.h, 1, 16); free(h); mtl_free_all(); return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "selftest")) return checks(argc >= 3 ? argv[2] : "/tmp");
    fprintf(stderr, "mattest selftest [pasta] | make | sheet | graph | maps\n"); return 2;
}
