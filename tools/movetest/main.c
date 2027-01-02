/* tools/movetest: os movimentos de pessoa fora do katana, para compilar em segundos e olhar. sh tools/movetest/build.sh; movetest sheet <pessoa.glb> <pasta> [movimento ...] */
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
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
static void pool_for(void (*f)(void *, int, int), void *x, int n, int step) { (void)step; f(x, 0, n); }      /* sem as threads do motor */
#include "vision/resize.c"
static const uint8_t *map_file(const char *p, int64_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); uint8_t *b = xalloc((size_t)*n, 1); const size_t g = fread(b, 1, (size_t)*n, f); fclose(f); return g == (size_t)*n ? b : NULL; }
#include "vision/rgba.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "studio/import/all.c"
#include "studio/geo/all.c"
#include "studio/object/shape.c"
#include "studio/motion/human.c"
#include "studio/motion/keys.c"
#include "studio/motion/frames.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
static int bad(void) { fprintf(stderr, "error: %s\nnext: %s\n", g_si_err, g_si_next); return 1; }
/* as armas, densas, de lado e de quina: movetest arm <pasta> [nome ...] */
static int arms(int c, char **v) {
    for (int i = 0; i < AR_N; i++) { int want = c == 3; for (int q = 3; q < c; q++) want |= !strcmp(v[q], AR_KINDS[i].name); if (!want) continue; ObLook k; memset(&k, 0, sizeof k); k.seed = 1; k.tape = 1; if (AR_KINDS[i].kind == 'e') { ob_hex(0x7a1712, k.body); k.has_body = 1; } char p[700]; snprintf(p, sizeof p, "%s/%s.glb", v[2], AR_KINDS[i].name); if (!ob_shape(AR_KINDS[i].kind, &k, p)) return bad(); SiModel m; if (!si_load(p, &m)) return bad(); SiV lo, hi; si_box(&m, &lo, &hi); printf("%-10s %d v %d t  x %.3f %.3f  y %.3f %.3f  z %.3f %.3f\n", AR_KINDS[i].name, m.nv, m.nt, lo.x, hi.x, lo.y, hi.y, lo.z, hi.z);
        const int W = 460, H = 900; SiPic o = si_pic(3 * W, H); SiTx tx = si_textures(&m, 1); SiV *a = xalloc((size_t)m.nv, sizeof *a), *n = xalloc((size_t)m.nv, sizeof *n); for (int q = 0; q < m.nv; q++) { a[q] = si_f3(m.V[q].p); n[q] = si_f3(m.V[q].n); } const double sp = 1.06 * si_max(hi.y - lo.y, si_max(hi.x - lo.x, hi.z - lo.z) * 1.9); const SiV ce = si_mul(si_add(lo, hi), 0.5); static const double Y[3] = {90, 20, 215}; for (int e = 0; e < 3; e++) si_view1(&o, e * W, 0, W, H, &m, &tx, a, n, Y[e], e == 1 ? 25 : 8, ce, sp); snprintf(p, sizeof p, "%s/%s.png", v[2], AR_KINDS[i].name); if (!si_png(p, o.px, o.w, o.h, 3)) return bad(); free(o.px); free(a); free(n); si_txfree(&tx); si_free(&m); } return 0;
}
static int mv_sheet(const SiModel *m, const MvRig *r, const MvClip *c, const MvProp *pr, int np, int frames, double big, double y0, double y1, const char *path) { SiPic o = mv_strip(m, r, c, pr, np, frames, big, y0, y1); const int ok = si_png(path, o.px, o.w, o.h, 3); free(o.px); return ok; }
int main(int c, char **v) {
    if (c >= 3 && !strcmp(v[1], "arm")) return arms(c, v);
    if (c < 4) return 2; static SiModel m; static MvRig r; static MvBook b; static MvLib l[2]; if (!si_load(v[2], &m) || !mv_rig(&r, &m)) return bad(); { const int *q = r.map; printf("foot %.3f ank %.3f hip %.3f hipy %.3f\n", r.J[q[SH_LTOE]].z, r.J[q[SH_LFOOT]].z, r.J[q[SH_HIPS]].z, r.J[q[SH_LUL]].y - r.J[q[SH_LFOOT]].y); } printf("L %.3f A %.3f H %.3f spine %d neck %d fin %d\n", r.L, r.A, r.H, r.ns, r.nn, r.fin[0][1][0]);
    size_t n; const char *mf = getenv("MOVES"); char *t = (char *)si_read(mf ? mf : "data/motion/moves.json", &n, 1 << 24); if (!t || !mv_read(&b, &r, t, n, 0)) return bad();
    static MvArms wa; char *wt = (char *)si_read("data/motion/weapons.json", &n, 1 << 24); if (!wt || !mva_read(&wa, wt, n, 0)) return bad(); static SiModel wm[MV_MAXA], am[2]; const char *ad = getenv("ARMS"); if (ad) for (int i = 0; i < 2; i++) { char p[600]; snprintf(p, sizeof p, "%s/%s.glb", ad, i ? "bolt" : "arrow"); if (!si_load(p, &am[i])) return bad(); }
    const char *lp = getenv("LIB"); for (int i = 0; lp && i < 2; i++) { char p[600]; snprintf(p, sizeof p, "%s/UAL%d.glb", lp, i + 1); l[i].ok = si_load(p, &l[i].m) && mv_rig(&l[i].r, &l[i].m); if (!l[i].ok) return bad(); }
    MvWho w = {1, 30, 1, 0, "calm"}; if (getenv("WHO")) sscanf(getenv("WHO"), "%lf,%lf,%lf,%11s", &w.weight, &w.age, &w.female, w.mood); mv_who(&w); const int fr = getenv("FRAMES") ? atoi(getenv("FRAMES")) : 8;
    for (int i = 0; i < b.nm; i++) { MvMove *k = &b.M[i]; int want = c == 4; for (int q = 4; q < c; q++) want |= !strcmp(v[q], k->name) || !strcmp(v[q], k->group) || !strcmp(v[q], k->style); if (!want) continue; MvClip o; const MvLib *at = NULL; const SiClip *s = k->from[0] && lp ? mv_libclip(l, 2, k->from, &at) : NULL;
        if (s) mv_retarget(&r, m.B, at, s, k, &o); else mv_code(&b, &r, m.B, k, mva_hold(&wa, k->hold), &o); mv_vary(&r, m.B, &w, k, &o); MvProp pr[4]; int np = 0; if (ad && k->hold[0]) { MvArm *a = mva_find(&wa, k->hold), *a2 = a->with[0] ? mva_find(&wa, a->with) : NULL; for (int e = 0; e < 2; e++, a = a2) if (a) { SiModel *x = &wm[a - wa.a]; if (!x->nv) { char q[600]; snprintf(q, sizeof q, "%s/%s.glb", ad, a->name); if (!si_load(q, x)) return bad(); mva_dress(x, a); } pr[np++] = (MvProp){x, a, 0, 0, 0}; if (a->ammo[0]) pr[np++] = (MvProp){&am[a->h.str == 2], a, 1, 0, 0}; } } for (int e = 0; e < np; e++) if (k->event > 0 && !pr[e].ammo) { const double ev = k->event * o.dur / k->dur; if (!strcmp(k->group, "equip") && strcmp(k->base, "stand")) pr[e].t1 = ev; else if (!strcmp(k->group, "equip")) pr[e].t0 = ev, pr[e].t1 = 99; else if (!strcmp(k->group, "throw")) pr[e].t1 = ev; } char p[700]; snprintf(p, sizeof p, "%s/%s.png", v[3], k->name);
        printf("%-16s %c %.2fs %d frames speed %.2f dir %.0f slip %.3f zmp %.3f fall %.2f\n", k->name, o.src, o.dur, o.n, o.speed, o.dir, o.slip, o.zmp, o.fall); fflush(stdout); if (!mv_sheet(&m, &r, &o, pr, np, fr, getenv("SHEET") ? atof(getenv("SHEET")) : 1, 90, 30, p)) return bad(); mv_clipfree(&o); }
    return 0;
}
