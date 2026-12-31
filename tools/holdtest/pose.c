/* ---------- tools/holdtest/pose.c: poe coisas numa pessoa pronta e mede: a coisa entra no corpo? a mao encosta? em quantos quadros o braco a atravessa? ----------
 * gcc -O2 -Isrc tools/holdtest/pose.c -o pose -lm && ./pose pessoa.glb saida "tag;nome;lugar;L|R;tipo;duas maos;arquivo.glb" ...
 * O tag de uma coisa que ja esta no arquivo (held1_) dispensa o arquivo. Sai saida.glb, saida.png, saida-near.png e uma linha por coisa; saida "-": so o texto. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static void die(const char *f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); fputc('\n', stderr); exit(1); }
static void *xalloc(size_t n, size_t s) { void *p = calloc(n ? n : 1, s); if (!p) die("out of memory"); return p; }
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "studio/import/all.c"
int main(int c, char **v) {
    if (c < 4) { fprintf(stderr, "usage: pose person.glb out \"tag;name;place;L|R;kind;two;file\" ...\n"); return 2; }
    static SiModel m; int map[SH_N], bad = 0; if (!si_load(v[1], &m)) { printf("error: %s\n", g_si_err); return 1; } if (si_mapbones(&m, map)) { printf("error: no skeleton\n"); return 1; }
    int have = 0; for (int i = 0; i < m.nc; i++) have |= !strcmp(m.C[i].name, "walk"); if (!have) { si_gait(&m, map, "idle", 0, 1); si_gait(&m, map, "walk", 1, 1); }
    for (int i = 3; i < c; i++) {
        char f[7][400] = {{0}}; const char *p = v[i]; for (int k = 0; k < 7 && p; k++) { const char *e = strchr(p, ';'); snprintf(f[k], sizeof f[k], "%.*s", e ? (int)(e - p) : (int)strlen(p), p); p = e ? e + 1 : NULL; }
        HdItem it; memset(&it, 0, sizeof it); snprintf(it.tag, sizeof it.tag, "%.15s", f[0]); snprintf(it.what, sizeof it.what, "%.119s", f[1]); snprintf(it.place, sizeof it.place, "%.9s", f[2]); it.side = f[3][0]; it.kind = f[4][0] ? f[4][0] : 'o'; it.two = atoi(f[5]);
        if (f[6][0]) { SiModel a; memset(&a, 0, sizeof a); if (!si_load(f[6], &a)) { printf("FAIL %s: %s\n", it.what, g_si_err); bad++; continue; } hd_join(&m, &a, it.tag); si_free(&a); }
        char note[500] = ""; CyBuf ex = {0}; if (hd_put(&m, map, &it, &ex, note, sizeof note)) printf("ok   %s\n", note); else { printf("FAIL %s: %s\n", it.what, g_si_err); bad++; } cy_free(&ex);
    }
    if (!strcmp(v[2], "-")) return bad != 0; si_compact(&m); char o[1300]; snprintf(o, sizeof o, "%s.glb", v[2]); if (!si_glb_write(&m, "held", "{}", o)) { printf("error: %s\n", g_si_err); return 1; } snprintf(o, sizeof o, "%s.png", v[2]); si_sheet(&m, "walk", o);
    {   /* de perto, no primeiro quadro de idle: frente, tres quartos dos dois lados e de lado */
        const SiClip *k = NULL; for (int i = 0; i < m.nc; i++) if (!strcmp(m.C[i].name, "idle")) k = &m.C[i]; SiTx tx = si_textures(&m, 1); SiPic q = si_pic(4 * 480, 640); SiM *R = xalloc((size_t)m.nb, sizeof *R), *N = xalloc((size_t)m.nb, sizeof *N); SiV *p = xalloc((size_t)m.nv + 1, sizeof *p), *n = xalloc((size_t)m.nv + 1, sizeof *n); si_globals(&m, R); si_pose(&m, k, 0, N); si_skin(&m, R, N, p, n);
        static const double Y[4] = {0, 40, 90, -40}; const SiV at = si_mp(&N[map[SH_CHEST] >= 0 ? map[SH_CHEST] : map[SH_SPINE]], si_v(0, 0, 0)); for (int i = 0; i < 4; i++) si_view1(&q, i * 480, 0, 480, 640, &m, &tx, p, n, Y[i], 6, si_add(at, si_v(0, -.02, 0)), 1.25); snprintf(o, sizeof o, "%s-near.png", v[2]); si_png(o, q.px, q.w, q.h, 3);
    }
    return bad != 0;
}
