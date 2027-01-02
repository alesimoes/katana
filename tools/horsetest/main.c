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
#include <termios.h>      /* os mesmos nomes tomados que no katana inteiro */
static void die(const char *msg) { fprintf(stderr, "%s\n", msg); exit(1); }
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
static const char *models_dir(void) { return "models"; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
static void pool_for(void (*f)(void *, int, int), void *x, int n, int step) { (void)step; f(x, 0, n); }      /* sem as threads do motor */
#include "vision/resize.c"
static const uint8_t *map_file(const char *p, int64_t *n) { FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); uint8_t *b = xalloc((size_t)*n, 1); const size_t g = fread(b, 1, (size_t)*n, f); fclose(f); return g == (size_t)*n ? b : NULL; }
#include "vision/rgba.c"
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
#include "studio/motion/grip.c"
#include "studio/motion/keys.c"
#include "studio/motion/frames.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/swing.c"
#include "studio/motion/check.c"
#include "studio/motion/twist.c"
#include "studio/motion/life.c"
#include "studio/horse/all.c"
#include "studio/horse/order.c"
static const StMaker *stu_part_at(int k) { (void)k; return NULL; }
/* quadros lado a lado, parados, num .glb so, para uma imagem: cavalo e cavaleiro no mesmo instante, com a arma na mao */
static void add_still(SiModel *o, const SiModel *m, const SiM *N, double dz, int *mat, int *img) {
    SiM *G = xalloc((size_t)m->nb + 1, sizeof *G), *K = xalloc((size_t)m->nb + 1, sizeof *K); si_globals(m, G); for (int i = 0; i < m->nb; i++) K[i] = si_mm(N[i], si_minv(G[i]));
    if (*mat < 0) { *img = o->ni; for (int i = 0; i < m->ni; i++) { uint8_t *b = xalloc(m->I[i].n, 1); memcpy(b, m->I[i].p, m->I[i].n); si_iadd(o, b, m->I[i].n, m->I[i].name); } *mat = o->nm; for (int i = 0; i < m->nm; i++) { SiMat x = m->M[i]; int *t[] = {&x.tb, &x.tmr, &x.tn, &x.to, &x.te}; for (int e = 0; e < 5; e++) if (*t[e] >= 0) *t[e] += *img; si_madd(o, x); } }
    const int v0 = o->nv; for (int i = 0; i < m->nv; i++) { SiVx x = m->V[i]; if (!m->has_c) memset(x.c, 255, sizeof x.c); SiV p = {0, 0, 0}, n = {0, 0, 0}; double w = 0; for (int k = 0; k < 4 && m->nb; k++) if (x.w[k] > 0) { p = si_add(p, si_mul(si_mp(&K[x.j[k]], si_f3(x.p)), x.w[k])); n = si_add(n, si_mul(si_md(&K[x.j[k]], si_f3(x.n)), x.w[k])); w += x.w[k]; } if (w <= 0) { p = si_f3(x.p); n = si_f3(x.n); if (!m->nb) { p = si_mp(N, p); n = si_md(N, n); } } else p = si_mul(p, 1 / w); p.z += dz; si_put3(x.p, p); si_put3(x.n, si_unit(n)); memset(x.w, 0, sizeof x.w); memset(x.j, 0, sizeof x.j); x.mid = 0; si_vadd(o, &x); }
    for (int i = 0; i < m->nt; i++) si_tadd(o, m->T[i].v[0] + v0, m->T[i].v[1] + v0, m->T[i].v[2] + v0, m->T[i].mat + *mat, 0); o->has_n = 1; o->has_uv = 1; o->has_c = 1; free(G); free(K);
}
static const SiClip *clip_of(const SiModel *m, const char *n) { for (int i = 0; i < m->nc; i++) if (!strcmp(m->C[i].name, n)) return &m->C[i]; return NULL; }
/* row cavalo.glb cavaleiro.glb|- clipe_do_cavalo clipe_do_cavaleiro|- quadros saida.glb [espaco] */
static int row(int c, char **v) {
    static SiModel h, r, w, o; const int man = strcmp(v[3], "-") != 0, n = atoi(v[6]); const double gap = c > 8 ? atof(v[8]) : 2.9; if (!si_load(v[2], &h) || (man && !si_load(v[3], &r))) { puts(g_si_err); return 1; } const SiClip *a = clip_of(&h, v[4]), *b = man ? clip_of(&r, v[5]) : NULL; if (!a || (man && !b)) { puts("no such clip"); return 1; } const double T = b ? b->dur : a->dur; int mh = -1, ih = 0, mr = -1, ir = 0, mw = -1, iw = 0; si_oadd(&o, "row");
    static MvArms arms; const MvArm *arm = NULL; static MvRig rig; if (man && (strstr(v[5], "sword") || strstr(v[5], "bow"))) { char *t = mvl_file("weapons.json"); mva_read(&arms, t, strlen(t), 0); arm = mva_find(&arms, strstr(v[5], "sword") ? "sword" : "bow"); const char *p = mvl_weapon(arm->name, arm); if (!p || !si_load(p, &w) || !mv_rig(&rig, &r)) { puts(g_si_err); arm = NULL; } }
    const int loop = !strcmp(v[4], "idle") || strcmp(v[4], v[5]) ? 1 : 1; SiM *N = xalloc(1000, sizeof *N); for (int i = 0; i < n; i++) { const double t = T * i / (b && !strstr(v[5], "ready") && (strstr(v[5], "ord_") || strstr(v[5], "mount") || strstr(v[5], "bow_")) ? n - 1 : n), dz = -gap * i; si_pose(&h, a, loop ? fmod(t, a->dur) : t, N); if (man && !strncmp(v[5], "ride_s", 6)) si_pose(&h, a, 0, N); add_still(&o, &h, N, dz, &mh, &ih);
        if (man) { si_pose(&r, b, t, N); add_still(&o, &r, N, dz, &mr, &ir); if (arm) { static MvPose p; SiM *G = xalloc((size_t)r.nb, sizeof *G); si_globals(&r, G); for (int e = 0; e < r.nb; e++) { p.D[e] = si_qmul(si_mrot(&N[e]), si_qinv(si_mrot(&G[e]))); p.P[e] = si_col(&N[e], 3); } free(G); const MvAt at = mv_weapon_at(&rig, &p, &arm->h); const float tt[3] = {(float)at.p.x, (float)at.p.y, (float)at.p.z}, q[4] = {(float)at.q.x, (float)at.q.y, (float)at.q.z, (float)at.q.w}, s1[3] = {1, 1, 1}; SiM W = si_trs(tt, q, s1); if (!w.nb) add_still(&o, &w, &W, dz, &mw, &iw); else { SiM K[60]; si_globals(&w, K); for (int e = 0; e < w.nb && e < 60; e++) K[e] = si_mm(W, K[e]); add_still(&o, &w, K, dz, &mw, &iw); } } } }
    printf("row: %d triangles\n", o.nt); return !si_glb_write(&o, "row", NULL, v[7]);
}
int main(int c, char **v) {
    if (c > 7 && !strcmp(v[1], "row")) return row(c, v);
    if (c > 1 && !strcmp(v[1], "horse")) return ho_main(c - 2, v + 2);      /* = katana studio horse ... */
    if (c > 2 && !strcmp(v[1], "hint")) { char o[900]; ho_hint(v[2], o, sizeof o); puts(o); return 0; }
    if (c > 2 && !strcmp(v[1], "make")) { HzSpec s; static SiModel m; HzRide r; hz_spec0(&s); s.tack = c > 3 ? atoi(v[3]) : 0; s.blanket = 1; s.look.coat = &HZ_COATS[c > 4 ? atoi(v[4]) : 0]; s.bulk = c > 5 ? atof(v[5]) : 0; s.armor = s.tack == 3; s.cut.feather = s.bulk > 0.5; s.look.face = 2; s.look.socks[2] = 0.3; if (!hz_make(&s, &m, &r)) { puts(g_si_err); return 1; } for (int i = 0; i < HZ_NCLIP; i++) { HzClip k; hz_clip(i, s.cut.side, &k); hz_store(&m, &k, s.height / HZ_W); hz_clipfree(&k); } printf("%d triangles %d points\n", m.nt, m.nv); return !si_glb_write(&m, "horse", NULL, v[2]); }
    if (c > 1 && !strcmp(v[1], "outline")) { static HzField f; hz_field(&f, c > 2 ? atof(v[2]) : 0); hz_ascii(&f, 0, 0.02); hz_ascii(&f, 1, 0.02); return 0; }
    if (c > 1 && !strcmp(v[1], "check")) return hz_check(c > 2, c > 2 && strcmp(v[2], "all") ? v[2] : NULL);
    if (c > 2 && !strcmp(v[1], "rider")) {      /* rider pessoa.glb [saida.glb]: o cavaleiro no cavalo de 1,60 m com sela */
        static SiModel m, h; static HrMan q; static HzClip bank[HZ_NCLIP]; HzRide r; HzSpec s; hz_spec0(&s); s.tack = 1; s.tris = 3000; s.tex = 256; s.cut.mane = 0; s.cut.tail = 0; if (!si_load(v[2], &m) || !hz_make(&s, &h, &r) || !hr_open(&q, &m, &r, 1, 0)) { puts(g_si_err); return 1; } printf("seat %.3f treads %.3f %.3f %.3f hold %.3f %.3f %.3f, leg %.3f arm %.3f\n", r.seat, r.tread[0].x, r.tread[0].y, r.tread[0].z, r.hold.x, r.hold.y, r.hold.z, q.r.L, q.r.A); int bad = 0; char why[300]; const char *only = c > 4 ? v[4] : NULL;
        for (int i = 0; i < HR_NCLIP + 2; i++) { MvClip k; const MvMove *u = NULL; const char *n = i < HR_NCLIP ? HR_CLIPS[i].name : i == HR_NCLIP ? "mount" : "dismount"; if (only && !strstr(n, only)) continue; if (!(i < HR_NCLIP ? hr_fit(&q, bank, &HR_CLIPS[i], &k, &u, why, sizeof why) >= 0 : hr_mount(&q, bank, i > HR_NCLIP, &k))) { puts(g_si_err); return 1; } bad += i < HR_NCLIP ? hr_check1(&q, bank, &HR_CLIPS[i], &k, u, 1, why, sizeof why) : hr_checkmount(&q, bank, n, &k, 1); mvl_bake(&m, &q.r, &k, n); mv_clipfree(&k); }
        printf("rider: %d past the limits\n", bad); return c > 3 && strcmp(v[3], "-") ? !si_glb_write(&m, "rider", NULL, v[3]) : bad != 0; }
    return 2;
}
