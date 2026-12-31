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
#include "studio/motion/twist.c"
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/swing.c"
#include "studio/motion/check.c"
#include "studio/motion/life.c"
#include "studio/director/all.c"
static const StMaker WORLD = {NULL, "city|house", "", "", 0, NULL, NULL}, LIFE = {mvl_make, MVL_KIND, MVL_HELP, MVL_SAMPLE, 0, "life", mvl_main};
static const StMaker *stu_part_at(int k) { return k == 0 ? &WORLD : k == 1 ? &LIFE : NULL; }
static int mt_load(const char *f, SiModel *m) { if (!si_load(f, m)) return 0; mvt_add(m); return 1; }      /* a pessoa como o jogo a recebe, com os ossos auxiliares */
/* movetest gait pessoa.glb [andar...]: so texto, em menos de um segundo; falha se alguem manca, patina ou quebra o ombro. As curvas de cada passada em 20 pontos, sem gravar nada: joelho, coxa e pe em graus, quadril em mm */
static int gait_main(int c, char **v) {
    int bad = 0;
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!c || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); const MvRig *r = &l->r; const int *q = r->map;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!k->hasgait || !on) continue; MvClip g; mvl_clip(l, &m, k, NULL, &g); const int h = (g.n - 1) / 2; double as = 0, y0 = 9, y1 = 0; for (int f = 0; f < g.n; f++) { const SiV a = g.f[f].P[q[SH_LFOOT]], b = g.f[(f + h) % (g.n - 1)].P[q[SH_RFOOT]]; as = si_max(as, si_len(si_v(a.x + b.x, a.y - b.y, a.z - b.z))); const double y = g.f[f].P[q[SH_HIPS]].y; y0 = si_min(y0, y); y1 = si_max(y1, y); }
        l->slip = l->dig = l->limp = l->arms_ = l->elbow = 0; mvl_feet(l, k, &g); printf("%s: T %.2f v %.2f, legs differ %.1f mm, slide %.1f mm, dig %.1f mm, hip %.0f..%.0f mm, passo %.2f m, arms differ %.1f mm, elbow off the back %.0f graus\n", k->name, g.dur, g.speed, as * 1000, l->slip * 1000, l->dig * 1000, y0 * 1000, y1 * 1000, g.speed * g.dur, l->arms_ * 1000, l->elbow);
        if (l->limp > 0.003 || l->slip > 0.016 || l->dig > 0.004 || l->arms_ > 0.003 || l->elbow > 30) { bad++; printf("FAIL %s: limps %.1f mm, slides %.1f, floor %.1f, arms %.1f, elbow %.0f\n", k->name, l->limp * 1000, l->slip * 1000, l->dig * 1000, l->arms_ * 1000, l->elbow); }
        for (int w = 0; w < 4; w++) { printf("  %s", (const char *[]){"knee ", "thigh", "foot ", "hip  "}[w]); for (int e = 0; e < 20; e++) { const MvPose *p = &g.f[e * (g.n - 1) / 20]; const SiV a = p->P[q[SH_LUL]], b = p->P[q[SH_LLL]], f = p->P[q[SH_LFOOT]], t = p->P[q[SH_LTOE]], u = si_unit(si_sub(b, a)), z = si_unit(si_sub(f, b)); printf(" %4.0f", w == 0 ? acos(si_clamp(si_dot(u, z), -1, 1)) / MV_DG : w == 1 ? atan2(u.z, -u.y) / MV_DG : w == 2 ? atan2(t.y - f.y, t.z - f.z) / MV_DG : p->P[q[SH_HIPS]].y * 1000); } printf("\n"); } mv_clipfree(&g); }
    printf("  uma pessoa andando (Winter), joelho: 5 12 18 15 10 7 6 7 12 22 38 55 65 62 50 32 13 3 1 3; correndo: 15 30 42 42 32 22 20 35 60 85 100 105 100 85 65 45 25 12 10 12\n%s\n", bad ? "gait: FAILED" : "gait: ok"); return bad != 0;
}
/* movetest arms pessoa.glb [movimentos]: todos os movimentos, com a arma de cada um; so texto. Lista os que passam do que um braco faz */
static int arms_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int e = 1; e < c; e++) on |= !strcmp(v[e], k->name); if (!on) continue; MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); MvArmCheck a; mv_armcheck(&l->r, &g, &a); int f = 0; for (int q = 0; q < MVQ_N; q++) f |= a.v[q] > MVQ_LIM[q]; n++; bad += f;
        if (f || c > 1) { printf("%s %-14s", f ? "FAIL" : "ok  ", k->name); for (int q = 0; q < MVQ_N; q++) { printf("  %s%s %4.0f", (const char *[]){"back+", "cross", "twist", "deg/s"}[q], a.v[q] > MVQ_LIM[q] ? "!" : " ", a.v[q]); if (a.v[q] > MVQ_LIM[q]) printf(" (%c %.2f s)", a.side[q], a.t[q]); } printf("\n"); } mv_clipfree(&g); }
    printf("arms: %d of %d movements past the limits\n", bad, n); return bad != 0;
}
/* movetest floor pessoa.glb [movimentos]: o corpo inteiro (a pele, nao so os ossos) contra o chao, em todo quadro; so texto */
static int floor_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0; const MvRig *r = &l->r;
    static const struct { int b; double rad; const char *n; } K[] = {{SH_HIPS, 0.085, "hips"}, {SH_CHEST, 0.09, "chest"}, {SH_HEAD, 0.075, "head"}, {SH_LUA, 0.05, "shoulderL"}, {SH_RUA, 0.05, "shoulderR"}, {SH_LLA, 0.035, "elbowL"}, {SH_RLA, 0.035, "elbowR"}, {SH_LHAND, 0.02, "handL"}, {SH_RHAND, 0.02, "handR"}, {SH_LLL, 0.045, "kneeL"}, {SH_RLL, 0.045, "kneeR"}, {SH_LFOOT, 0.03, "ankleL"}, {SH_RFOOT, 0.03, "ankleR"}, {SH_LTOE, 0.012, "toesL"}, {SH_RTOE, 0.012, "toesR"}};
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int want = c < 2 && !k->hasgait; for (int q = 1; q < c; q++) want |= !strcmp(v[q], k->name); if (!want) continue; MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); double low = 1e9, at = 0, fast = 0, fat = 0; const char *who = "", *fw = "";
        for (int f = 0; f < g.n; f++) for (size_t q = 0; q < sizeof K / sizeof *K; q++) { const int b = r->map[K[q].b]; if (b < 0) continue; const double y = g.f[f].P[b].y - K[q].rad * r->L / 0.858; if (y < low) { low = y; at = f * g.dur / (g.n - 1); who = K[q].n; } if (f) { const double s = si_len(si_sub(g.f[f].P[b], g.f[f - 1].P[b])) / (g.dur / (g.n - 1)); if (s > fast) { fast = s; fat = f * g.dur / (g.n - 1); fw = K[q].n; } } }
        const int no = low < -0.03; n++; bad += no; if (no || c > 1) printf("%s %-14s lowest %4.0f mm (%s, %.2f s); fastest %.1f m/s (%s, %.2f s)\n", no ? "FAIL" : "ok  ", k->name, low * 1000, who, at, fast, fw, fat); mv_clipfree(&g); }
    printf("floor: %d of %d movements go through the floor\n", bad, n); return bad != 0;
}
/* movetest sheet pessoa.glb andar saida.png [arma]: 12 quadros do ciclo, de lado em cima e de frente embaixo */
static int sheet_main(int c, char **v) {
    static MvLife L; static SiModel m, w; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); if (c > 3) mvl_arms(l, v[3]);
    const MvMove *k = mv_move(&l->b, v[1]); if (!k) return 1; MvArm *a = c > 3 && l->na ? l->arm[0] : NULL; MvProp pr = {&w, a, 0, 0, 0}; int np = 0; if (a) { const char *p = mvl_weapon(a->name, a); np = p && si_load(p, &w); } MvClip g; mvl_clip(l, &m, k, a, &g); SiPic s = mv_strip(&m, &l->r, &g, &pr, np, 12, 0.72, 90, 0); return !si_png(v[2], s.px, s.w, s.h, 3);
}
/* movetest where pessoa.glb movimento [n]: onde cada mao esta, nos numeros de handL e handR (do ombro, no tronco), e as medidas do braco; para escrever uma chave que continue de onde a mao ja esta */
static int where_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvMove *k = mv_move(&l->b, v[1]); if (!k) return 1; const MvRig *r = &l->r; const int n = c > 2 ? atoi(v[2]) : 12, top = r->spine[r->ns - 1];
    MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); for (int i = 0; i <= n; i++) { const int f = (int)((double)i / n * (g.n - 1) + 0.5); const MvPose *p = &g.f[f]; printf("%5.2f s", g.dur * f / (g.n - 1)); for (int s = 0; s < 2; s++) { const SiV h = si_mul(si_qrot(si_qinv(p->D[top]), si_sub(p->P[r->map[s ? SH_RHAND : SH_LHAND]], p->P[r->map[s ? SH_RUA : SH_LUA]])), 1 / r->A); const int a = r->map[s ? SH_RUA : SH_LUA]; double x[MVQ_N]; mv_armuse(si_qnorm(si_qmul(si_qinv(p->D[top]), p->D[a])), si_unit(si_sub(r->J[r->map[s ? SH_RLA : SH_LLA]], r->J[a])), s ? -1 : 1, x); printf("   hand%c [%5.2f,%5.2f,%5.2f] back+ %3.0f cross %3.0f twist %3.0f", s ? 'R' : 'L', h.x, h.y, h.z, x[0], x[1], x[2]); } printf("\n"); } return 0;
}
/* movetest look pessoa.glb folha.png movimentos...: a mesma folha de `katana studio life --sheet`, de quantos se pedir, com a arma de cada um */
static int look_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 3 || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who);
    for (int i = 2; i < c; i++) { const MvMove *k = mv_move(&l->b, v[i]); if (!k) { fprintf(stderr, "no movement %s\n", v[i]); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, a, &g); mvl_draw(l, &m, k, &g, a); mv_clipfree(&g); }
    return !l->pic.px || !si_png(v[1], l->pic.px, l->pic.w, l->pic.h, 3);
}
/* movetest board pessoa.glb folha.png quadros tamanho andar jab ...: varios movimentos na mesma folha, um embaixo do outro; "-hands" aproxima as maos */
static const char *raw_weapon(const char *name) {      /* a forma da arma sem o acabamento: basta para olhar a mao */
    static char f[300]; const char *t = getenv("TMPDIR"); snprintf(f, sizeof f, "%s/raw_%s.glb", t ? t : ".", name); struct stat st; if (!stat(f, &st)) return f; ObLook k; memset(&k, 0, sizeof k); k.seed = 1; k.tape = 1; for (int i = 0; i < AR_N; i++) if (!strcmp(AR_KINDS[i].name, name)) return ob_shape(AR_KINDS[i].kind, &k, f) ? f : NULL; return NULL;
}
/* movetest hands pessoa.glb folha.png movimento@segundo ...: de perto, a mao principal e a outra, por quatro lados */
static int hands_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 3 || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); const int S = 210; SiPic all = si_pic(8 * S, (c - 2) * S);
    for (int i = 2; i < c; i++) { char nm[60]; snprintf(nm, sizeof nm, "%s", v[i]); char *at = strchr(nm, '@'); const double t = at ? atof(at + 1) : 0; if (at) *at = 0; const MvMove *k = mv_move(&l->b, nm); if (!k) { fprintf(stderr, "no movement %s\n", nm); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; const char *p = a ? raw_weapon(a->name) : NULL; const int np = p && si_load(p, &w); MvClip g; mvl_clip(l, &m, k, a, &g);
        const MvPose *f = &g.f[(int)si_clamp(t / g.dur * (g.n - 1), 0, g.n - 1)]; SiModel j; memset(&j, 0, sizeof j); SiTx tx = {0}; mv_join(&j, &tx, &m); if (np) mv_join(&j, &tx, &w); j.has_n = 1; SiV *q = xalloc((size_t)j.nv, sizeof *q), *n = xalloc((size_t)j.nv, sizeof *n); mv_shown(&m, &l->r, f, q, n); if (np) { const MvAt o = mv_weapon_at(&l->r, f, &a->h); for (int e = 0; e < w.nv; e++) { q[m.nv + e] = si_add(o.p, si_qrot(o.q, si_f3(w.V[e].p))); n[m.nv + e] = si_qrot(o.q, si_f3(w.V[e].n)); } }
        for (int s = 0; s < 2; s++) { const int main_ = a ? a->h.hand : 1, h = s ? !main_ : main_; const int hb = l->r.map[h ? SH_RHAND : SH_LHAND]; const SiV ce = si_add(f->P[hb], si_qrot(f->D[hb], si_mul(l->r.hd[h], 0.07))); static const double Y[] = {90, 0, -90, 20}, X[] = {5, 5, 5, 75}; for (int e = 0; e < 4; e++) si_view1(&all, (s * 4 + e) * S, (i - 2) * S, S, S, &j, &tx, q, n, Y[e], X[e], ce, 0.30); }
        free(j.V); free(j.T); free(j.M); free(q); free(n); si_txfree(&tx); mv_clipfree(&g); if (np) si_free(&w); }
    return !si_png(v[1], all.px, all.w, all.h, 3);
}
/* movetest face pessoa.glb movimento@segundo ...: a mao que puxa a corda contra o rosto, so texto. No eixo da cabeca (x para o lado da mao, y para cima, z para a frente), em mm
 * a partir do queixo: onde ficam os nos dos dedos, e quantos pontos da pele da mao e do antebraco entram na cabeca ou no pescoco e quanto */
static int face_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvRig *r = &l->r; int bad = 0; const int hd = r->map[SH_HEAD];
    for (int a = 1; a < c; a++) { char nm[60]; snprintf(nm, sizeof nm, "%s", v[a]); char *at = strchr(nm, '@'); const double t = at ? atof(at + 1) : 0; if (at) *at = 0; const MvMove *k = mv_move(&l->b, nm); if (!k) return 1; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g);
        const MvPose *f = &g.f[(int)si_clamp(t / g.dur * (g.n - 1), 0, g.n - 1)]; const int s = w ? !w->h.hand : 1, hb = r->map[s ? SH_RHAND : SH_LHAND]; SiV *q = xalloc((size_t)m.nv, sizeof *q), *n = xalloc((size_t)m.nv, sizeof *n); mv_shown(&m, r, f, q, n); char *mine = xalloc((size_t)m.nv, 1);
        SiV lo = si_v(1e9, 1e9, 1e9), hi = si_v(-1e9, -1e9, -1e9), chin = {0, 0, 0}; double best = -1e9; for (int i = 0; i < m.nv; i++) { int b = 0; for (int e = 1; e < 4; e++) if (m.V[i].w[e] > m.V[i].w[b]) b = e; b = m.V[i].j[b]; if (b == hd) { mine[i] = 1; const SiV o = si_sub(si_sub(si_f3(m.V[i].p), si_v(0, r->gy, 0)), r->J[hd]); lo = si_v(si_min(lo.x, o.x), si_min(lo.y, o.y), si_min(lo.z, o.z)); hi = si_v(si_max(hi.x, o.x), si_max(hi.y, o.y), si_max(hi.z, o.z)); const double y = o.z - 1.2 * o.y; if (fabs(o.x) < 0.02 && y > best) { best = y; chin = o; } } else { for (int e = 0; e < r->nn; e++) if (b == r->neck[e]) mine[i] = 1; int u = 0; for (int e = b; e >= 0 && u < 6; e = m.B[e].parent, u++) if (e == hb || e == r->map[s ? SH_RLA : SH_LLA]) mine[i] = 2; } }
        const SiQ iq = si_qinv(f->D[hd]); const double sg = s ? -1 : 1; printf("%s %.2f s  head x +-%.0f, y %.0f..%.0f, z %.0f..%.0f\n  knuckles", v[a], t, (hi.x - lo.x) * 500, (lo.y - chin.y) * 1000, (hi.y - chin.y) * 1000, (lo.z - chin.z) * 1000, (hi.z - chin.z) * 1000);
        for (int e = -1; e < 5; e++) for (int j = 0; j < (e < 0 ? 1 : 3); j++) { const int b = e < 0 ? hb : r->fin[s][e][j]; if (b < 0) continue; const SiV o = si_sub(si_qrot(iq, si_sub(f->P[b], f->P[hd])), chin); printf(" %s%d[%.0f %.0f %.0f]", (const char *[]){"wrist", "thumb", "index", "middle", "ring", "pinky"}[e + 1], j, sg * (o.x + chin.x) * 1000, o.y * 1000, o.z * 1000); }
        if (w) { const MvAt o = mv_weapon_at(r, f, &w->h); const SiV z = si_qrot(o.q, si_v(0, 0, 1)), y = si_qrot(o.q, si_v(0, 1, 0)), x = si_qrot(f->D[hd], si_v(0, 0, 1)); printf("\n  arrow yaw %.0f el %.0f, limb up %.2f, face yaw %.0f", atan2(z.x, z.z) / MV_DG, asin(z.y) / MV_DG, y.y, atan2(x.x, x.z) / MV_DG); }
        int in = 0; double deep = 0, near = 1e9; for (int i = 0; i < m.nv; i++) if (mine[i] == 2) { double d2 = 1e9; int at_ = -1; for (int j = 0; j < m.nv; j++) if (mine[j] == 1) { const SiV x = si_sub(q[i], q[j]); const double y = si_dot(x, x); if (y < d2) { d2 = y; at_ = j; } } if (at_ < 0) continue; const double d = sqrt(d2); double y = 0; if (d < 0.08) for (int e = 0; e < m.nt; e++) {      /* dentro ou fora: a soma dos angulos solidos, que vale mesmo com o pescoco aberto embaixo */
                const int *x = m.T[e].v; if (mine[x[0]] != 1 || mine[x[1]] != 1 || mine[x[2]] != 1) continue; const SiV A = si_sub(q[x[0]], q[i]), B = si_sub(q[x[1]], q[i]), C = si_sub(q[x[2]], q[i]); const double la = si_len(A), lb = si_len(B), lc = si_len(C); y += atan2(si_dot(A, si_cross(B, C)), la * lb * lc + si_dot(A, B) * lc + si_dot(B, C) * la + si_dot(C, A) * lb) / (2 * SI_PI); }
            if (fabs(y) > 0.5) { in++; deep = si_max(deep, d); } else near = si_min(near, d); }
        printf("\n  %d points of the hand inside the head or the neck, deepest %.0f mm; nearest outside %.0f mm\n", in, deep * 1000, near * 1000); bad += deep > 0.008; free(q); free(n); free(mine); mv_clipfree(&g); }
    return bad != 0;
}
static int board_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 5 || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); SiPic all = {0};
    for (int i = 4; i < c; i++) { const MvMove *k = mv_move(&l->b, v[i]); if (!k) { fprintf(stderr, "no movement %s\n", v[i]); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; int np = 0; if (a) { const char *p = raw_weapon(a->name); np = p && si_load(p, &w); if (!np) fprintf(stderr, "no model of %s: %s\n", a->name, g_si_err); } MvProp pr = {&w, a, 0, 0, 0}; MvClip g; mvl_clip(l, &m, k, a, &g);
        SiPic s = mv_strip(&m, &l->r, &g, &pr, np, atoi(v[2]), atof(v[3]), 90, 25); all.px = realloc(all.px, (size_t)s.w * 3 * (size_t)(all.h + s.h)); memcpy(all.px + (size_t)s.w * 3 * all.h, s.px, (size_t)s.w * 3 * s.h); all.w = s.w; all.h += s.h; free(s.px); mv_clipfree(&g); if (np) si_free(&w); }
    return !all.h || !si_png(v[1], all.px, all.w, all.h, 3);
}
/* objetos simples de cena (muro, banco, barra, bola, veiculo), so para olhar: tools/movetest/props.json. Metros de uma pessoa de 1,75 m; "keys": [t,x,y,z] e, se quiser, mais os tres giros, ligadas em linha reta
 * (com "arc", em parabola); "hold": L, R ou both = preso na mao; "flow": metros por segundo; "from"/"to": so aparece nesse tempo */
typedef struct { char shape[8]; SiV size, at, rot, flow; char hold[8]; double key[24][7]; int nk, arc; double t0, t1; float col[3]; } RvObj;
static SiV rv_v(const StJ *j) { SiV v = {0, 0, 0}; const StJ *k = j ? j->kid : NULL; if (k) { v.x = k->n; k = k->next; } if (k) { v.y = k->n; k = k->next; } if (k) v.z = k->n; return v; }
static int rv_props(const char *name, RvObj *o, int cap) {
    static StJ *root; if (!root) { char f[1000]; snprintf(f, sizeof f, "%s", __FILE__); char *e = strrchr(f, '/'); snprintf(e ? e + 1 : f, sizeof f - (e ? (size_t)(e + 1 - f) : 0), "props.json"); const char *u = getenv("MT_PROPS"); size_t n; char er[200]; char *t = stu_slurp(u ? u : f, &n); root = t ? sj_parse(t, n, er, sizeof er) : NULL; if (!root) { fprintf(stderr, "no props\n"); root = sj_new(SJ_OBJ); } free(t); }
    const StJ *a = sj_get(root, name); if (a && a->t == SJ_STR) a = sj_get(root, a->s); int n = 0; if (a) for (const StJ *k = a->kid; k && n < cap; k = k->next) { RvObj *q = &o[n++]; memset(q, 0, sizeof *q); const StJ *x; static const char *const S[] = {"box", "ball", "rod"}; for (int i = 0; i < 3; i++) if ((x = sj_get(k, S[i]))) { snprintf(q->shape, sizeof q->shape, "%s", S[i]); q->size = x->t == SJ_ARR ? rv_v(x) : si_v(x->n, x->n, x->n); }
        q->at = rv_v(sj_get(k, "at")); q->rot = rv_v(sj_get(k, "rot")); q->flow = rv_v(sj_get(k, "flow")); if ((x = sj_get(k, "hold"))) snprintf(q->hold, sizeof q->hold, "%s", x->s); if ((x = sj_get(k, "from"))) q->t0 = x->n; if ((x = sj_get(k, "to"))) q->t1 = x->n; q->arc = sj_get(k, "arc") != NULL; SiV c = si_v(0.55, 0.55, 0.58); if ((x = sj_get(k, "color"))) c = rv_v(x); q->col[0] = (float)c.x; q->col[1] = (float)c.y; q->col[2] = (float)c.z;
        if ((x = sj_get(k, "keys"))) for (const StJ *e = x->kid; e && q->nk < 24; e = e->next, q->nk++) { int i = 0; for (const StJ *z = e->kid; z && i < 7; z = z->next) q->key[q->nk][i++] = z->n; } }
    return n;
}
static void rv_shape(const RvObj *o, double k, SiModel *m) {      /* box: largura, altura, fundo; ball: raio; rod: raio, comprimento, deitado em x */
    memset(m, 0, sizeof *m); const int box = !strcmp(o->shape, "box"), ball = !strcmp(o->shape, "ball"), A = box ? 0 : 18, B = ball ? 10 : 3; m->nm = 1; m->M = xalloc(1, sizeof *m->M); SiMat *t = m->M; snprintf(t->name, sizeof t->name, "prop"); for (int i = 0; i < 3; i++) t->base[i] = o->col[i]; t->base[3] = 1; t->rough = 0.8f; t->nscale = 1; t->two = 1; t->tb = t->tmr = t->tn = t->to = t->te = -1; m->has_n = 1;
    if (box) { m->V = xalloc(24, sizeof *m->V); m->T = xalloc(12, sizeof *m->T); for (int f = 0; f < 6; f++) { const int a = f / 2, b = (a + 1) % 3, c = (a + 2) % 3; const double s = f & 1 ? 1 : -1, h[3] = {o->size.x * k / 2, o->size.y * k / 2, o->size.z * k / 2}; for (int e = 0; e < 4; e++) { double p[3], n[3] = {0, 0, 0}; p[a] = s * h[a]; p[b] = (e == 1 || e == 2 ? 1 : -1) * s * h[b]; p[c] = (e > 1 ? 1 : -1) * h[c]; n[a] = s; SiVx x = si_vx0(); si_put3(x.p, si_v(p[0], p[1], p[2])); si_put3(x.n, si_v(n[0], n[1], n[2])); m->V[m->nv++] = x; } for (int e = 0; e < 2; e++) { SiT q = {{f * 4, f * 4 + 1 + e, f * 4 + 2 + e}, 0, 0}; m->T[m->nt++] = q; } } return; }
    m->V = xalloc((size_t)(A + 1) * (size_t)(B + 1), sizeof *m->V); m->T = xalloc((size_t)A * (size_t)B * 2, sizeof *m->T);
    for (int j = 0; j <= B; j++) for (int i = 0; i <= A; i++) { const double u = 2 * SI_PI * i / A, w = SI_PI * j / B; SiVx x = si_vx0(); SiV p, n; if (ball) { n = si_v(cos(w), sin(w) * cos(u), sin(w) * sin(u)); p = si_mul(n, o->size.x * k); } else { const double r = j == 0 || j == B ? 0 : o->size.x * k, e = (j < 2 ? -1 : 1) * o->size.y * k / 2; p = si_v(e, r * cos(u), r * sin(u)); n = si_v(0, cos(u), sin(u)); } si_put3(x.p, p); si_put3(x.n, n); m->V[m->nv++] = x; }
    for (int j = 0; j < B; j++) for (int i = 0; i < A; i++) { const int a = j * (A + 1) + i, b = a + A + 1; SiT q = {{a, b, a + 1}, 0, 0}, z = {{a + 1, b, b + 1}, 0, 0}; m->T[m->nt++] = q; m->T[m->nt++] = z; }
}
static MvAt *rv_path(const RvObj *o, const MvRig *r, const MvClip *g) {
    const double k = r->H / 1.75; MvAt *p = xalloc((size_t)g->n, sizeof *p); const SiQ rq = mv_euler(o->rot.x, o->rot.y, o->rot.z);
    for (int f = 0; f < g->n; f++) { const double t = g->dur * f / (g->n - 1); SiV a = o->at; SiQ rk = {0, 0, 0, 1}; if (o->nk) { int i = 0; while (i < o->nk - 1 && t > o->key[i + 1][0]) i++; const double *x = o->key[i], *y = o->key[i < o->nk - 1 ? i + 1 : i]; const double d = y[0] - x[0], u = d > 1e-6 ? si_clamp((t - x[0]) / d, 0, 1) : 0; a = si_v(x[1] + (y[1] - x[1]) * u, x[2] + (y[2] - x[2]) * u + (o->arc && hypot(y[1] - x[1], y[3] - x[3]) > 0.08 ? 4.9 * d * d * u * (1 - u) : 0), x[3] + (y[3] - x[3]) * u); rk = mv_euler(x[4] + (y[4] - x[4]) * u, x[5] + (y[5] - x[5]) * u, x[6] + (y[6] - x[6]) * u); }
        a = si_mul(si_add(a, si_mul(o->flow, t)), k); p[f].p = a; p[f].q = si_qmul(rk, rq); const MvPose *q = &g->f[f];
        if (o->hold[0]) { SiV c[2]; for (int s = 0; s < 2; s++) { const int h = r->map[s ? SH_RHAND : SH_LHAND]; c[s] = si_add(q->P[h], si_qrot(q->D[h], si_add(si_mul(r->hd[s], 0.085 * k), si_mul(r->pn[s], 0.035 * k)))); } if (o->hold[0] == 'b') p[f].p = si_add(si_mul(si_add(c[0], c[1]), 0.5), a); else { const int s = o->hold[0] == 'R', h = r->map[s ? SH_RHAND : SH_LHAND]; p[f].q = si_qmul(q->D[h], rq); p[f].p = si_add(c[s], si_qrot(q->D[h], a)); } }
        if (!strcmp(o->shape, "ball")) for (int it = 0; it < 12; it++) {      /* a bola encosta na pele da mao, nao entra: sai por onde esta mais perto */
            SiV go = {0, 0, 0}; for (int s = 0; s < 2; s++) { SiV x[24], y[24]; double w[24]; const int m = mvg_rays(r, q, s, x, y, w); for (int e = 0; e < m; e++) { SiV out; const double d = o->size.x * k + w[e] - mvg_segs(p[f].p, p[f].p, x[e], y[e], &out); if (d > 0 && si_len(out) > 1e-6 && d > si_len(go)) go = si_mul(si_unit(out), d); } }
            if (si_len(go) < 0.0008) break; p[f].p = si_add(p[f].p, si_mul(go, 0.8)); }
        if (o->t1 > 0 && (t < o->t0 || t > o->t1)) p[f].p.y -= 50; }
    return p;
}
/* movetest scene pessoa.glb: por movimento, quanto o corpo anda em cada quadro e onde estao os objetos de cena, em JSON (uma linha cada), para o .glb de revisao */
static int scene_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 1 || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who);
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, a, &g); printf("{\"name\":\"%s\",\"dur\":%.4f,\"loop\":%d,\"go\":[", k->name, g.dur, g.loop); for (int f = 0; f < g.n; f++) printf("%s[%.4f,%.4f,%.4f]", f ? "," : "", g.f[f].go[0], g.f[f].rise, g.f[f].go[1]);
        printf("],\"pts\":["); for (int f = 0; f < g.n; f++) { const MvPose *p = &g.f[f]; const MvRig *r = &l->r; const double z = r->H / 1.75; SiV x[5]; for (int s = 0; s < 2; s++) { const int h = r->map[s ? SH_RHAND : SH_LHAND]; x[s] = si_add(p->P[h], si_qrot(p->D[h], si_add(si_mul(r->hd[s], 0.085 * z), si_mul(r->pn[s], 0.035 * z)))); x[2 + s] = p->P[r->map[s ? SH_RTOE : SH_LTOE]]; } x[4] = p->P[r->map[SH_HEAD]]; printf("%s[", f ? "," : ""); for (int e = 0; e < 5; e++) printf("%s%.3f,%.3f,%.3f", e ? "," : "", x[e].x / z, x[e].y / z, x[e].z / z); printf("]"); }
        RvObj o[16]; const int n = rv_props(k->name, o, 16); printf("],\"props\":["); for (int e = 0; e < n; e++) { const double z = l->r.H / 1.75; MvAt *p = rv_path(&o[e], &l->r, &g); printf("%s{\"shape\":\"%s\",\"size\":[%.4f,%.4f,%.4f],\"color\":[%.3f,%.3f,%.3f],\"path\":[", e ? "," : "", o[e].shape, o[e].size.x * z, o[e].size.y * z, o[e].size.z * z, o[e].col[0], o[e].col[1], o[e].col[2]); for (int f = 0; f < g.n; f++) printf("%s[%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f]", f ? "," : "", p[f].p.x, p[f].p.y, p[f].p.z, p[f].q.x, p[f].q.y, p[f].q.z, p[f].q.w); printf("]}"); free(p); } printf("]}\n"); mv_clipfree(&g); }
    return 0;
}
/* movetest touch pessoa.glb [movimentos]: so texto, medido na pele: quantos milimetros a mao (palma e dedos) entra no objeto de cena, na outra mao e na cabeca, em todo quadro.
 * MT_TOUCH: o limite em mm (6: a polpa cede) */
typedef struct { int *i, n; SiV *p, *q; } TcSkin;
static void tc_pose(const SiModel *m, const MvRig *r, const MvPose *p, TcSkin *k) { for (int e = 0; e < k->n; e++) { const SiVx *x = &m->V[k->i[e]]; SiV a = {0, 0, 0}, b = {0, 0, 0}; const SiV q0 = si_sub(si_f3(x->p), si_v(0, r->gy, 0)), n0 = si_f3(x->n); for (int z = 0; z < 4; z++) if (x->w[z] > 0) { const int j = x->j[z]; a = si_add(a, si_mul(si_add(p->P[j], si_qrot(p->D[j], si_sub(q0, r->J[j]))), x->w[z])); b = si_add(b, si_mul(si_qrot(p->D[j], n0), x->w[z])); } k->p[e] = a; k->q[e] = si_unit(b); } }
static double tc_in(const TcSkin *a, const TcSkin *b, SiV *at) {      /* a dentro de b: atras da pele mais proxima */
    SiV lo = si_v(1e9, 1e9, 1e9), hi = si_v(-1e9, -1e9, -1e9); for (int i = 0; i < b->n; i++) { const SiV q = b->p[i]; lo = si_v(si_min(lo.x, q.x), si_min(lo.y, q.y), si_min(lo.z, q.z)); hi = si_v(si_max(hi.x, q.x), si_max(hi.y, q.y), si_max(hi.z, q.z)); }
    double deep = 0; for (int i = 0; i < a->n; i += 3) { const SiV q = a->p[i]; if (q.x < lo.x || q.y < lo.y || q.z < lo.z || q.x > hi.x || q.y > hi.y || q.z > hi.z) continue; double best = 1e9; int w = -1; for (int k = 0; k < b->n; k++) { const SiV d = si_sub(a->p[i], b->p[k]); const double l = si_dot(d, d); if (l < best) { best = l; w = k; } } if (w < 0 || best > 0.03 * 0.03) continue; const double z = -si_dot(si_sub(a->p[i], b->p[w]), b->q[w]); if (z > deep && z > 0.6 * sqrt(best)) { deep = z; if (at) *at = a->p[i]; } } return deep;
}
static double tc_obj(const RvObj *o, double k, MvAt at, SiV p) {
    const SiV l = si_qrot(si_qinv(at.q), si_sub(p, at.p)); if (!strcmp(o->shape, "ball")) return o->size.x * k - si_len(l); if (!strcmp(o->shape, "rod")) return si_min(o->size.x * k - hypot(l.y, l.z), o->size.y * k / 2 - fabs(l.x)); return si_min(o->size.x * k / 2 - fabs(l.x), si_min(o->size.y * k / 2 - fabs(l.y), o->size.z * k / 2 - fabs(l.z)));
}
static int touch_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvRig *r = &l->r; const double k = r->H / 1.75, lim = getenv("MT_TOUCH") ? atof(getenv("MT_TOUCH")) : 6; TcSkin S[3]; int bad = 0, n = 0;
    char *skip = xalloc((size_t)m.nv, 1); for (int i = 0; i < m.nt; i++) { const char *a = m.T[i].mat >= 0 && m.T[i].mat < m.nm ? m.M[m.T[i].mat].name : ""; if (strstr(a, "hair") || strstr(a, "lash") || strstr(a, "beard") || strstr(a, "eye") || strstr(a, "teeth") || strstr(a, "tongue") || strstr(a, "mouth")) for (int e = 0; e < 3; e++) skip[m.T[i].v[e]] = 1; }
    for (int s = 0; s < 3; s++) { TcSkin *t = &S[s]; memset(t, 0, sizeof *t); t->i = xalloc((size_t)m.nv, sizeof *t->i); for (int i = 0; i < m.nv; i++) { if (skip[i]) continue; double w = 0; for (int e = 0; e < 4; e++) if (m.V[i].w[e] > 0) { int b = m.V[i].j[e], u = 0; for (; b >= 0 && u < 30; b = m.B[b].parent, u++) if (b == r->map[s == 2 ? SH_HEAD : s ? SH_RHAND : SH_LHAND]) { w += m.V[i].w[e]; break; } } if (w > 0.6) t->i[t->n++] = i; } t->p = xalloc((size_t)t->n + 1, sizeof *t->p); t->q = xalloc((size_t)t->n + 1, sizeof *t->q); }
    for (int i = 0; i < l->b.nm; i++) { const MvMove *mv = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], mv->name); if (!on) continue; MvArm *w = mv->hold[0] ? mva_find(&l->arms, mv->hold) : NULL; MvClip g; mvl_clip(l, &m, mv, w, &g); RvObj ob[16]; const int no = rv_props(mv->name, ob, 16); MvAt *pt[16]; for (int e = 0; e < no; e++) pt[e] = rv_path(&ob[e], r, &g); double x[3] = {0}, at[3] = {0}, near_ = 1e9; char sd[3] = {'-', '-', '-'}; int which = 0; n++;
        for (int f = 0; f < g.n; f += 2) { const MvPose *p = &g.f[f]; const double t = f * g.dur / (g.n - 1); for (int s = 0; s < 3; s++) tc_pose(&m, r, p, &S[s]); SiV hp[2]; for (int s = 0; s < 2; s++) hp[s] = p->P[r->map[s ? SH_RHAND : SH_LHAND]];
            for (int s = 0; s < 2; s++) { for (int e = 0; e < no; e++) for (int z = 0; z < S[s].n; z++) { const double d = tc_obj(&ob[e], k, pt[e][f], S[s].p[z]); near_ = si_min(near_, -d); if (d > x[0]) { x[0] = d; at[0] = t; sd[0] = s ? 'R' : 'L'; which = e; } }
                if (si_len(si_sub(hp[0], hp[1])) < 0.32 * k) { const double d = tc_in(&S[s], &S[!s], NULL); if (d > x[1]) { x[1] = d; at[1] = t; sd[1] = s ? 'R' : 'L'; } } if (si_len(si_sub(hp[s], p->P[r->map[SH_HEAD]])) < 0.40 * k) { const double d = tc_in(&S[s], &S[2], NULL); if (d > x[2]) { x[2] = d; at[2] = t; sd[2] = s ? 'R' : 'L'; } } } }
        const int fail = x[0] * 1000 > lim || x[1] * 1000 > lim || x[2] * 1000 > lim; bad += fail; if (fail || c > 1) { printf("%s %-22s", fail ? "FAIL" : "ok  ", mv->name); if (no) printf(" object %.0f mm (%s %d, %c %.2f; nearest %.0f)", x[0] * 1000, ob[which].shape, which, sd[0], at[0], near_ * 1000); printf(" hand %.0f (%c %.2f) head %.0f (%c %.2f)\n", x[1] * 1000, sd[1], at[1], x[2] * 1000, sd[2], at[2]); } for (int e = 0; e < no; e++) free(pt[e]); mv_clipfree(&g); }
    printf("touch: %d of %d movements with a hand more than %.0f mm inside something\n", bad, n, lim); return bad != 0;
}
/* movetest volume pessoa.glb [movimentos]: so texto, medido na pele do braco: a grossura (raiz da area da secao) no meio do umero, no cotovelo, no meio do antebraco e no pulso, em cada
 * quadro, contra a pose de descanso, e quanto a ponta do cotovelo sai do plano em que ele dobra. MT_PLAIN=1: sem os ossos auxiliares, para comparar */
static double vl_area(SiV *p, int n, SiV c, SiV d) {      /* area do contorno convexo, visto ao longo de d */
    if (n < 3) return 0; SiV u = mv_orth(fabs(d.y) > 0.8 ? si_v(1, 0, 0) : si_v(0, 1, 0), d), v = si_cross(d, u); double best[48]; double a = 0; for (int k = 0; k < 48; k++) { const double w = 2 * SI_PI * k / 48; const SiV e = si_add(si_mul(u, cos(w)), si_mul(v, sin(w))); best[k] = -1e9; for (int i = 0; i < n; i++) best[k] = si_max(best[k], si_dot(si_sub(p[i], c), e)); }
    for (int k = 0; k < 48; k++) { const double q = 2 * SI_PI / 48, h = best[k], h2 = best[(k + 1) % 48], h0 = best[(k + 47) % 48]; a += 0.5 * h * ((h2 - h * cos(q)) + (h0 - h * cos(q))) / sin(q); } return a;
}
static int volume_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!(getenv("MT_PLAIN") ? si_load(v[0], &m) : mt_load(v[0], &m)) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvRig *r = &l->r; const int *q = r->map; enum { NB = 4 }; static const char *const NM[NB] = {"upper arm", "elbow", "forearm", "wrist"}; TcSkin S[2][NB]; TcSkin tip[2]; double rest[2][NB]; int bad = 0, n = 0; double all[NB] = {9, 9, 9, 9}, sum[NB] = {0}; long cnt = 0; double off = 0;
    for (int s = 0; s < 2; s++) { const SiV A = r->J[q[s ? SH_RUA : SH_LUA]], E = r->J[q[s ? SH_RLA : SH_LLA]], H = r->J[q[s ? SH_RHAND : SH_LHAND]]; const SiV u = si_sub(E, A), f = si_sub(H, E); double far = -1; memset(&tip[s], 0, sizeof tip[s]); tip[s].i = xalloc(1, sizeof(int)); tip[s].p = xalloc(1, sizeof(SiV)); tip[s].q = xalloc(1, sizeof(SiV));
        for (int b = 0; b < NB; b++) { TcSkin *t = &S[s][b]; memset(t, 0, sizeof *t); t->i = xalloc((size_t)m.nv, sizeof *t->i); for (int i = 0; i < m.nv; i++) { double w = 0; for (int e = 0; e < 4; e++) if (m.V[i].w[e] > 0) { int z = m.V[i].j[e], g = 0; for (; z >= 0 && g < 30; z = m.B[z].parent, g++) if (z == q[s ? SH_RUA : SH_LUA]) { w += m.V[i].w[e]; break; } } if (w < 0.9) continue; const SiV p = si_sub(si_f3(m.V[i].p), si_v(0, r->gy, 0)); const double tu = si_dot(si_sub(p, A), u) / si_dot(u, u), tf = si_dot(si_sub(p, E), f) / si_dot(f, f); int in; if (b == 0) in = fabs(tu - 0.62) < 0.05 && tf < 0; else if (b == 1) in = fabs(si_dot(si_sub(p, E), si_unit(si_add(si_unit(u), si_unit(f))))) < 0.014 && si_len(si_sub(p, E)) < 0.09; else in = fabs(tf - (b == 2 ? 0.45 : 0.90)) < 0.04; if (in) t->i[t->n++] = i; if (b == 1 && in) { const SiV o = si_sub(p, E); const double z = -o.z; if (z > far) { far = z; tip[s].i[0] = i; tip[s].n = 1; } } }
            t->p = xalloc((size_t)t->n + 1, sizeof *t->p); t->q = xalloc((size_t)t->n + 1, sizeof *t->q); for (int i = 0; i < t->n; i++) t->p[i] = si_sub(si_f3(m.V[t->i[i]].p), si_v(0, r->gy, 0)); const SiV d = b == 0 ? si_unit(u) : b == 1 ? si_unit(si_add(si_unit(u), si_unit(f))) : si_unit(f); rest[s][b] = sqrt(vl_area(t->p, t->n, b == 0 ? si_mix(A, E, 0.62) : b == 1 ? E : si_mix(E, H, b == 2 ? 0.45 : 0.9), d)); } }
    for (int s = 0; s < 2; s++) for (int b = 0; b < NB; b++) if (S[s][b].n < 6) { printf("the skin of this person has too few points at the %s to measure\n", NM[b]); return 2; }
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!on) continue; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g); double x[NB] = {9, 9, 9, 9}, at[NB] = {0}, side = 0, sat = 0; char sd[NB] = {0}; n++;
        for (int f = 0; f < g.n; f += 3) for (int s = 0; s < 2; s++) { const MvPose *p = &g.f[f]; const SiV A = p->P[q[s ? SH_RUA : SH_LUA]], E = p->P[q[s ? SH_RLA : SH_LLA]], H = p->P[q[s ? SH_RHAND : SH_LHAND]]; const SiV u = si_unit(si_sub(E, A)), h = si_unit(si_sub(H, E)); cnt++;
            for (int b = 0; b < NB; b++) { TcSkin *t = &S[s][b]; if (t->n < 6) continue; tc_pose(&m, r, p, t); const double y = sqrt(vl_area(t->p, t->n, b == 0 ? si_mix(A, E, 0.62) : b == 1 ? E : si_mix(E, H, b == 2 ? 0.45 : 0.9), b == 0 ? u : b == 1 ? si_unit(si_add(u, h)) : h)) / rest[s][b]; sum[b] += y; if (y < x[b]) { x[b] = y; at[b] = f * g.dur / (g.n - 1); sd[b] = s ? 'R' : 'L'; } }
            const SiV nr = si_cross(u, h); if (tip[s].n && si_len(nr) > 0.35) { tc_pose(&m, r, p, &tip[s]); const SiV o = si_sub(tip[s].p[0], E), bk = si_unit(si_sub(u, h)); const double an = fabs(atan2(si_dot(o, si_unit(nr)), si_dot(o, bk))) / MV_DG; if (an > side) side = an, sat = f * g.dur / (g.n - 1); } }
        int fail = side > 40; for (int b = 0; b < NB; b++) { fail |= x[b] < 0.80; all[b] = si_min(all[b], x[b]); } off = si_max(off, side); bad += fail; if (fail || c > 1) { printf("%s %-20s", fail ? "FAIL" : "ok  ", k->name); for (int b = 0; b < NB; b++) printf(" %s %.0f%% (%c %.2f)", NM[b], x[b] * 100, sd[b], at[b]); printf(" elbow off its plane %.0f (%.2f)\n", side, sat); } mv_clipfree(&g); }
    printf("volume: %d of %d movements; thinnest", bad, n); for (int b = 0; b < NB; b++) printf(" %s %.0f%%, mean %.0f%%;", NM[b], all[b] * 100, 100 * sum[b] / (double)cnt); printf(" elbow off its plane at most %.0f deg\n", off); return bad != 0;
}
/* movetest views pessoa.glb folha.png quadros altura movimento[@de-ate] ...: cada movimento de lado, de frente e de tres quartos, com a arma na mao; largura igual a 0.8 da altura */
static int views_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 5 || !mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); SiPic all = {0}; const int fr = atoi(v[2]), H = atoi(v[3]);
    for (int i = 4; i < c; i++) { char nm[60]; snprintf(nm, sizeof nm, "%s", v[i]); char *at = strchr(nm, '@'); double t0 = 0, t1 = 0; if (at) { *at = 0; sscanf(at + 1, "%lf-%lf", &t0, &t1); } const MvMove *k = mv_move(&l->b, nm); if (!k) { fprintf(stderr, "no movement %s\n", nm); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; int np = 0; if (a) { const char *p = raw_weapon(a->name); np = p && si_load(p, &w); } MvProp pr = {&w, a, 0, 0, 0}; MvClip g; mvl_clip(l, &m, k, a, &g); if (k->event > 0) { const double ev = k->event * g.dur / k->dur; if (!strcmp(k->group, "equip")) { if (strcmp(k->base, "stand")) pr.t1 = ev; else pr.t0 = ev, pr.t1 = 99; } else if (!strcmp(k->group, "throw")) pr.t1 = ev; }
        printf("%s %.2f s%s\n", k->name, g.dur, g.loop ? " loop" : ""); MvClip h = g; if (t1 > t0) { const int f0 = (int)(t0 / g.dur * (g.n - 1)), f1 = (int)si_min(g.n - 1, t1 / g.dur * (g.n - 1)); h.f += f0; h.n = f1 - f0 + 1; h.loop = 0; } double Y[3] = {90, 0, 40}; if (getenv("MT_YAW")) sscanf(getenv("MT_YAW"), "%lf,%lf,%lf", &Y[0], &Y[1], &Y[2]);
        RvObj ob[16]; const int no = rv_props(k->name, ob, 16), f0 = (int)(h.f - g.f); SiModel om[16]; MvProp ps[17]; MvAt *pt[16]; ps[0] = pr; for (int e = 0; e < no; e++) { rv_shape(&ob[e], l->r.H / 1.75, &om[e]); pt[e] = rv_path(&ob[e], &l->r, &g); ps[np + e] = (MvProp){&om[e], NULL, 0, 0, 0, pt[e] + f0}; }
        SiPic s = mv_views(&m, &l->r, &h, ps, np + no, fr, H * 4 / 5, H, Y, 3); all.px = realloc(all.px, (size_t)s.w * 3 * (size_t)(all.h + s.h)); memcpy(all.px + (size_t)s.w * 3 * all.h, s.px, (size_t)s.w * 3 * s.h); all.w = s.w; all.h += s.h; free(s.px); for (int e = 0; e < no; e++) { free(pt[e]); si_free(&om[e]); } mv_clipfree(&g); if (np) si_free(&w); }
    return !all.h || !si_png(v[1], all.px, all.w, all.h, 3);
}
/* movetest limbs pessoa.glb [movimentos]: o que o olho estranha e as outras contas nao viam, so texto, em todo quadro: osso que muda de comprimento, clavicula que
 * sai do lugar, pulso alem do que dobra (para o lado do polegar, do minimo, para a palma, para tras), antebraco torcido, mao apoiada no chao com a palma
 * virada para cima, e antebraco ou mao dentro do tronco, contando a roupa */
static int limbs_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0; const MvRig *r = &l->r; const int *q = r->map, top = r->spine[r->ns - 1];
    enum { LEN, CLAV, RAD, ULN, FLX, EXT, TWI, UP, IN, NT }; static const char *const NM[] = {"length mm", "clavicle", "thumbward", "littleward", "palmward", "backward", "forearm twist", "palm up", "in clothes mm"}; static const double LIM[] = {0.5, 35, 28, 54, 75, 74, 115, 60, 12};
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!on) continue; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g); double x[NT] = {0}, at[NT] = {0}; char sd[NT] = {0}; n++;
        for (int f = 0; f < g.n; f++) { const MvPose *p = &g.f[f]; const double t = f * g.dur / (g.n - 1); double y[NT]; for (int b = 0; b < r->nb; b++) { const int a = m.B[b].parent; if (a < 0 || b == q[SH_HIPS]) continue; const double d = fabs(si_len(si_sub(p->P[b], p->P[a])) - si_len(si_sub(r->J[b], r->J[a]))) * 1000; if (d > x[LEN]) { x[LEN] = d; at[LEN] = t; } }
            for (int s = 0; s < 2; s++) { memset(y, 0, sizeof y); const int h = q[s ? SH_RHAND : SH_LHAND], e = q[s ? SH_RLA : SH_LLA], cl = q[s ? SH_RSHO : SH_LSHO]; if (cl >= 0) y[CLAV] = mv_angle(si_qmul(si_qinv(p->D[top]), p->D[cl])) / MV_DG;
                const SiV fo = si_unit(si_sub(p->P[h], p->P[e])), hd = si_qrot(p->D[h], r->hd[s]), th = si_qrot(p->D[h], r->th[s]), pn = si_qrot(p->D[h], r->pn[s]); const double fl = -asin(si_clamp(si_dot(fo, pn), -1, 1)) / MV_DG, dv = -asin(si_clamp(si_dot(fo, th), -1, 1)) / MV_DG; y[RAD] = dv; y[ULN] = -dv; y[FLX] = fl; y[EXT] = -fl;
                if (p->P[h].y < 0.12 * r->H / 1.75) { y[RAD] -= 10; y[ULN] -= 8; y[EXT] -= 18; }      /* apoiada no chao a mao dobra mais */ y[TWI] = fabs(p->tw[s]) / MV_DG; if (k->rest && p->P[h].y < 0.07 * r->H / 1.75) y[UP] = asin(si_clamp(pn.y, -1, 1)) / MV_DG; double ny; y[IN] = mvg_inside(r, p, s, &ny, NULL) * 1000; for (int a = CLAV; a < NT; a++) if (y[a] > x[a]) { x[a] = y[a]; at[a] = t; sd[a] = s ? 'R' : 'L'; } } }
        if (getenv("MT_WRIST")) for (int f = 0; f < g.n; f += 3) { const MvPose *p = &g.f[f]; printf("  %.2f", f * g.dur / (g.n - 1)); for (int s = 0; s < 2; s++) { const int h = q[s ? SH_RHAND : SH_LHAND], e = q[s ? SH_RLA : SH_LLA]; const SiV pn = si_qrot(p->D[h], r->pn[s]), hd = si_qrot(p->D[h], r->hd[s]), fo = si_unit(si_sub(p->P[h], p->P[e])); printf("  %c y %.3f elbow y %.3f turn %.0f side %.0f bend %.0f palm(%.2f %.2f %.2f) hand(%.2f %.2f %.2f) fore(%.2f %.2f %.2f)", s ? 'R' : 'L', p->P[h].y, p->P[e].y, p->wr[s][0], p->wr[s][1], p->wr[s][2], pn.x, pn.y, pn.z, hd.x, hd.y, hd.z, fo.x, fo.y, fo.z); } printf("\n"); }
        int fail = 0; for (int a = 0; a < NT; a++) fail |= x[a] > LIM[a]; bad += fail; if (fail || c > 1) { printf("%s %-20s", fail ? "FAIL" : "ok  ", k->name); for (int a = 0; a < NT; a++) if (c > 1 || x[a] > LIM[a]) printf(" %s%s %.0f (%c %.2f)", x[a] > LIM[a] ? "!" : "", NM[a], x[a], sd[a] ? sd[a] : '-', at[a]); printf("\n"); } mv_clipfree(&g); }
    printf("limbs: %d of %d movements\n", bad, n); return bad != 0;
}
/* movetest range pessoa.glb [movimentos]: quanto cada junta do braco gira no movimento (a maior diferenca entre dois quadros, em graus), so texto: clavicula no peito, umero na clavicula,
 * dobra do cotovelo, giro do antebraco, dobra do pulso, dedos (as tres falanges do medio); e o caminho da mao em volta do peito. Falha a mao solta que anda e deixa parados o cotovelo, o pulso ou os dedos, ou gira a clavicula demais. MT_EACH=1: todos */
static int range_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!on) continue; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g);
        for (int s = 0; s < 2; s++) { double x[6], path; const int no = mvc_still(&l->r, k, &g, s, x, &path); n++; bad += no; if (no || c > 1 || getenv("MT_EACH")) printf("%s %-22s %-9s %c clavicle %3.0f upper %3.0f elbow %3.0f roll %3.0f wrist %3.0f fingers %3.0f path %.2f\n", no ? "FAIL" : "ok  ", k->name, k->group, "LR"[s], x[0], x[1], x[2], x[3], x[4], x[5], path); } mv_clipfree(&g); }
    printf("range: %d of %d arms whose shoulder does the work of the elbow, the wrist or the fingers\n", bad, n); return bad != 0;
}
/* movetest elbows pessoa.glb [movimentos]: para onde o cotovelo aponta, no eixo do peito, so texto. arm: o umero, em graus para fora (+) ou para dentro (-) do ombro; side, back, up: para que lado o
 * cotovelo sai da linha do ombro a mao (seno; side + = para fora), com MT_EACH=1. Falha quando ele fica para dentro do corpo em mais de 35% do movimento */
static int elbows_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0; const MvRig *r = &l->r; const int *q = r->map, top = r->spine[r->ns - 1];
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!on) continue; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g);
        { double ov, fr, lg; char sd; mv_elbowin(r, &g, &ov, &fr, &sd, &lg); const int no = !k->rest && (fr > 0.35 || lg > 0.13); n++; bad += no; if (no || c > 1) printf("%s %-20s elbow inward %c in %.0f%% of the frames, at most %.0f deg past what the hand asks; %.2f s in front of the chest with the hand out\n", no ? "FAIL" : "ok  ", k->name, sd, fr * 100, ov, lg); }
        if (getenv("MT_EACH")) for (int f = 0; f < g.n; f += 2) for (int s = 0; s < 2; s++) { const MvPose *p = &g.f[f]; const SiQ iv = si_qinv(p->D[top]); const double sg = s ? -1 : 1; const SiV A = p->P[q[s ? SH_RUA : SH_LUA]], E = si_qrot(iv, si_sub(p->P[q[s ? SH_RLA : SH_LLA]], A)), H = si_qrot(iv, si_sub(p->P[q[s ? SH_RHAND : SH_LHAND]], A)); const SiV d = si_unit(H), o = si_sub(E, si_mul(d, si_dot(E, d))), u = si_unit(E), z = si_unit(o); const double b = acos(si_clamp(si_dot(u, si_unit(si_sub(H, E))), -1, 1)) / MV_DG;
            printf("%-22s %s %c %.2f arm %4.0f bend %3.0f off %3.0f mm side %5.2f back %5.2f up %5.2f hand %5.2f %5.2f %5.2f\n", k->name, k->group, "LR"[s], f * g.dur / (g.n - 1), asin(si_clamp(sg * u.x, -1, 1)) / MV_DG, b, si_len(o) * 1000, sg * z.x, -z.z, z.y, sg * H.x / r->A, H.y / r->A, H.z / r->A); }
        mv_clipfree(&g); }
    printf("elbows: %d of %d movements with an elbow that points into the body\n", bad, n); return bad != 0;
}
/* movetest check pessoa.glb: a conferencia de `katana studio life check`, so em texto; com nomes, so eles e as variantes nome#1, nome#2, com todos os numeros */
static int check_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int n = 0, bad = 0;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strncmp(v[a], k->name, strlen(v[a])) && (!k->name[strlen(v[a])] || k->name[strlen(v[a])] == '#'); if (!on) continue; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; if (w && !strcmp(w->kind, "shield")) w = mva_find(&l->arms, w->with); MvClip g; mvl_clip(l, &m, k, w, &g); const MvCheck o = mvc_run(&l->b, &l->r, &m, k, w, &g); char s[300]; n++; if (mvc_bad(&o, k, &g, s, sizeof s)) { bad++; printf("FAIL %-16s %s\n", k->name, s); } else if (c > 1) printf("ok   %s\n", k->name); if (c > 1) { printf("     floor %.0f jump %.0f palm %.0f into %.1f open %.1f back %.0f cross %.0f twist %.0f seam %.0f; clothes", o.dig * 1000, o.jump, o.palm * 1000, o.into * 1000, o.open * 1000, o.back, o.cross, o.twist, o.seam * 1000); for (int s2 = 0; s2 < 2; s2++) { double d = 0, t = 0; for (int f = 0; f < g.n; f++) { double at; const double z = mvg_inside(&l->r, &g.f[f], s2, &at, NULL); if (z > d) d = z, t = f * g.dur / (g.n - 1); } printf(" %c %.0f (%.2f)", s2 ? 'R' : 'L', d * 1000, t); } if (w && !w->h.level) { printf(" aim"); for (int z = 0; z < 7; z++) { const double hz = k->hit ? 0.5 * (k->h.t0 + k->h.t1) : g.dur / 2, t = hz + (z - 2) * 0.07; const MvAt x = mv_weapon_at(&l->r, &g.f[(int)si_clamp(t / g.dur * (g.n - 1) + 0.5, 0, g.n - 1)], &w->h); const SiV d = si_qrot(x.q, si_v(0, 1, 0)); printf(" %.0f %.0f %.2f %.2f %.2f;", atan2(d.x, d.z) / MV_DG, asin(d.y) / MV_DG, x.p.x, x.p.y, x.p.z); } } printf("\n"); } mv_clipfree(&g); }
    printf("check: %d of %d movements need a look\n", bad, n); return bad != 0;
}
/* movetest trace pessoa.glb movimento [L|R]: cada quadro em texto: ombro, cotovelo e mao no peito, limites do ombro, giro por segundo do braco e da mao, pulso, roupa, para onde a arma aponta */
static int trace_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!mt_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvRig *r = &l->r; const int *q = r->map, top = r->spine[r->ns - 1]; const MvMove *k = mv_move(&l->b, v[1]); if (!k) return 2; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, w, &g); const double dt = g.dur / (g.n - 1);
    for (int s = 0; s < 2; s++) { if (c > 2 && (v[2][0] == 'R') != s) continue; const int a = q[s ? SH_RUA : SH_LUA], e = q[s ? SH_RLA : SH_LLA], h = q[s ? SH_RHAND : SH_LHAND]; const SiV rest = si_unit(si_sub(r->J[e], r->J[a])); printf("%c   t  back cross twist | upper fore hand deg/s | elbow | wrist roll side bend | clothes | hand from the shoulder | elbow dir | hand y%s\n", s ? 'R' : 'L', w ? " | weapon yaw elev tip" : "");
        for (int i = 0; i < g.n; i++) { const MvPose *p = &g.f[i], *o = &g.f[i ? i - 1 : 0]; const SiQ iv = si_qinv(p->D[top]), io = si_qinv(o->D[top]); double x[MVQ_N], at, sp[3]; mv_armuse(si_qnorm(si_qmul(iv, p->D[a])), rest, s ? -1 : 1, x); const int b[3] = {a, e, h}; for (int z = 0; z < 3; z++) sp[z] = mv_angle(si_qmul(si_qmul(iv, p->D[b[z]]), si_qinv(si_qmul(io, o->D[b[z]])))) / MV_DG / dt; const SiV u = si_qrot(iv, si_sub(p->P[e], p->P[a])), f = si_qrot(iv, si_sub(p->P[h], p->P[a]));
            printf("%5.2f %5.0f %4.0f %5.0f | %4.0f %4.0f %4.0f | %3.0f | %4.0f %3.0f %3.0f | %3.0f | %5.2f %5.2f %5.2f | %5.2f %5.2f %5.2f | %.2f", i * dt, x[0], x[1], x[2], sp[0], sp[1], sp[2], mvc_ang(si_sub(p->P[e], p->P[a]), si_sub(p->P[h], p->P[e])), p->wr[s][0], p->wr[s][1], p->wr[s][2], mvg_inside(r, p, s, &at, NULL) * 1000, f.x / r->A, f.y / r->A, f.z / r->A, si_unit(u).x, si_unit(u).y, si_unit(u).z, p->P[h].y);
            if (w) { const MvAt z = mv_weapon_at(r, p, &w->h); const SiV d = si_qrot(z.q, si_v(0, w->h.level ? 0 : 1, w->h.level ? 1 : 0)), tip = si_add(z.p, d); printf(" | %4.0f %3.0f  %.2f %.2f %.2f grip %.2f %.2f %.2f", atan2(d.x, d.z) / MV_DG, asin(d.y) / MV_DG, tip.x, tip.y, tip.z, z.p.x, z.p.y, z.p.z); } printf("\n"); } }
    mv_clipfree(&g); return 0;
}
int main(int c, char **v) { if (c > 2 && !strcmp(v[1], "range")) return range_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "elbows")) return elbows_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "volume")) return volume_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "touch")) return touch_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "limbs")) return limbs_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "scene")) return scene_main(c - 2, v + 2); if (c > 6 && !strcmp(v[1], "views")) return views_main(c - 2, v + 2); if (c > 3 && !strcmp(v[1], "face")) return face_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "check")) return check_main(c - 2, v + 2); if (c > 3 && !strcmp(v[1], "trace")) return trace_main(c - 2, v + 2); if (c > 3 && !strcmp(v[1], "where")) return where_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "look")) return look_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "hands")) return hands_main(c - 2, v + 2); if (c > 6 && !strcmp(v[1], "board")) return board_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "floor")) return floor_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "arms")) return arms_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "sheet")) return sheet_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "gait")) return gait_main(c - 2, v + 2); return c > 1 && !strcmp(v[1], "project") ? dr_main_cmd(c - 2, v + 2) : c > 1 && !strcmp(v[1], "life") ? mvl_main(c - 2, v + 2) : 2; }
