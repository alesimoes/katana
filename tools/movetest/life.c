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
#include "studio/motion/arms.c"
#include "studio/motion/sheet.c"
#include "studio/motion/swing.c"
#include "studio/motion/check.c"
#include "studio/motion/life.c"
#include "studio/director/all.c"
static const StMaker WORLD = {NULL, "city|house", "", "", 0, NULL, NULL}, LIFE = {mvl_make, MVL_KIND, MVL_HELP, MVL_SAMPLE, 0, "life", mvl_main};
static const StMaker *stu_part_at(int k) { return k == 0 ? &WORLD : k == 1 ? &LIFE : NULL; }
/* movetest gait pessoa.glb [andar...]: so texto, em menos de um segundo; falha se alguem manca, patina ou quebra o ombro. As curvas de cada passada em 20 pontos, sem gravar nada: joelho, coxa e pe em graus, quadril em mm */
static int gait_main(int c, char **v) {
    int bad = 0;
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!c || !si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); const MvRig *r = &l->r; const int *q = r->map;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int on = c < 2; for (int a = 1; a < c; a++) on |= !strcmp(v[a], k->name); if (!k->hasgait || !on) continue; MvClip g; mvl_clip(l, &m, k, NULL, &g); const int h = (g.n - 1) / 2; double as = 0, y0 = 9, y1 = 0; for (int f = 0; f < g.n; f++) { const SiV a = g.f[f].P[q[SH_LFOOT]], b = g.f[(f + h) % (g.n - 1)].P[q[SH_RFOOT]]; as = si_max(as, si_len(si_v(a.x + b.x, a.y - b.y, a.z - b.z))); const double y = g.f[f].P[q[SH_HIPS]].y; y0 = si_min(y0, y); y1 = si_max(y1, y); }
        l->slip = l->dig = l->limp = l->arms_ = l->elbow = 0; mvl_feet(l, k, &g); printf("%s: T %.2f v %.2f, legs differ %.1f mm, slide %.1f mm, dig %.1f mm, hip %.0f..%.0f mm, passo %.2f m, arms differ %.1f mm, elbow off the back %.0f graus\n", k->name, g.dur, g.speed, as * 1000, l->slip * 1000, l->dig * 1000, y0 * 1000, y1 * 1000, g.speed * g.dur, l->arms_ * 1000, l->elbow);
        if (l->limp > 0.003 || l->slip > 0.016 || l->dig > 0.004 || l->arms_ > 0.003 || l->elbow > 30) { bad++; printf("FAIL %s: limps %.1f mm, slides %.1f, floor %.1f, arms %.1f, elbow %.0f\n", k->name, l->limp * 1000, l->slip * 1000, l->dig * 1000, l->arms_ * 1000, l->elbow); }
        for (int w = 0; w < 4; w++) { printf("  %s", (const char *[]){"knee ", "thigh", "foot ", "hip  "}[w]); for (int e = 0; e < 20; e++) { const MvPose *p = &g.f[e * (g.n - 1) / 20]; const SiV a = p->P[q[SH_LUL]], b = p->P[q[SH_LLL]], f = p->P[q[SH_LFOOT]], t = p->P[q[SH_LTOE]], u = si_unit(si_sub(b, a)), z = si_unit(si_sub(f, b)); printf(" %4.0f", w == 0 ? acos(si_clamp(si_dot(u, z), -1, 1)) / MV_DG : w == 1 ? atan2(u.z, -u.y) / MV_DG : w == 2 ? atan2(t.y - f.y, t.z - f.z) / MV_DG : p->P[q[SH_HIPS]].y * 1000); } printf("\n"); } mv_clipfree(&g); }
    printf("  uma pessoa andando (Winter), joelho: 5 12 18 15 10 7 6 7 12 22 38 55 65 62 50 32 13 3 1 3; correndo: 15 30 42 42 32 22 20 35 60 85 100 105 100 85 65 45 25 12 10 12\n%s\n", bad ? "gait: FAILED" : "gait: ok"); return bad != 0;
}
/* movetest arms pessoa.glb: todos os movimentos, com a arma de cada um; so texto. Lista os que passam do que um braco faz */
static int arms_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); MvArmCheck a; mv_armcheck(&l->r, &g, &a); int f = 0; for (int q = 0; q < MVQ_N; q++) f |= a.v[q] > MVQ_LIM[q]; n++; bad += f;
        if (f || c > 1) { printf("%s %-14s", f ? "FAIL" : "ok  ", k->name); for (int q = 0; q < MVQ_N; q++) { printf("  %s%s %4.0f", (const char *[]){"back+", "cross", "twist", "deg/s"}[q], a.v[q] > MVQ_LIM[q] ? "!" : " ", a.v[q]); if (a.v[q] > MVQ_LIM[q]) printf(" (%c %.2f s)", a.side[q], a.t[q]); } printf("\n"); } mv_clipfree(&g); }
    printf("arms: %d of %d movements past the limits\n", bad, n); return bad != 0;
}
/* movetest floor pessoa.glb [movimentos]: o corpo inteiro (a pele, nao so os ossos) contra o chao, em todo quadro; so texto */
static int floor_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0; const MvRig *r = &l->r;
    static const struct { int b; double rad; const char *n; } K[] = {{SH_HIPS, 0.085, "hips"}, {SH_CHEST, 0.09, "chest"}, {SH_HEAD, 0.075, "head"}, {SH_LUA, 0.05, "shoulderL"}, {SH_RUA, 0.05, "shoulderR"}, {SH_LLA, 0.035, "elbowL"}, {SH_RLA, 0.035, "elbowR"}, {SH_LHAND, 0.02, "handL"}, {SH_RHAND, 0.02, "handR"}, {SH_LLL, 0.045, "kneeL"}, {SH_RLL, 0.045, "kneeR"}, {SH_LFOOT, 0.03, "ankleL"}, {SH_RFOOT, 0.03, "ankleR"}, {SH_LTOE, 0.012, "toesL"}, {SH_RTOE, 0.012, "toesR"}};
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; int want = c < 2 && !k->hasgait; for (int q = 1; q < c; q++) want |= !strcmp(v[q], k->name); if (!want) continue; MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); double low = 1e9, at = 0, fast = 0, fat = 0; const char *who = "", *fw = "";
        for (int f = 0; f < g.n; f++) for (size_t q = 0; q < sizeof K / sizeof *K; q++) { const int b = r->map[K[q].b]; if (b < 0) continue; const double y = g.f[f].P[b].y - K[q].rad * r->L / 0.858; if (y < low) { low = y; at = f * g.dur / (g.n - 1); who = K[q].n; } if (f) { const double s = si_len(si_sub(g.f[f].P[b], g.f[f - 1].P[b])) / (g.dur / (g.n - 1)); if (s > fast) { fast = s; fat = f * g.dur / (g.n - 1); fw = K[q].n; } } }
        const int no = low < -0.03; n++; bad += no; if (no || c > 1) printf("%s %-14s lowest %4.0f mm (%s, %.2f s); fastest %.1f m/s (%s, %.2f s)\n", no ? "FAIL" : "ok  ", k->name, low * 1000, who, at, fast, fw, fat); mv_clipfree(&g); }
    printf("floor: %d of %d movements go through the floor\n", bad, n); return bad != 0;
}
/* movetest sheet pessoa.glb andar saida.png [arma]: 12 quadros do ciclo, de lado em cima e de frente embaixo */
static int sheet_main(int c, char **v) {
    static MvLife L; static SiModel m, w; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); if (c > 3) mvl_arms(l, v[3]);
    const MvMove *k = mv_move(&l->b, v[1]); if (!k) return 1; MvArm *a = c > 3 && l->na ? l->arm[0] : NULL; MvProp pr = {&w, a, 0, 0, 0}; int np = 0; if (a) { const char *p = mvl_weapon(a->name, a); np = p && si_load(p, &w); } MvClip g; mvl_clip(l, &m, k, a, &g); SiPic s = mv_strip(&m, &l->r, &g, &pr, np, 12, 0.72, 90, 0); return !si_png(v[2], s.px, s.w, s.h, 3);
}
/* movetest where pessoa.glb movimento [n]: onde cada mao esta, nos numeros de handL e handR (do ombro, no tronco), e as medidas do braco; para escrever uma chave que continue de onde a mao ja esta */
static int where_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvMove *k = mv_move(&l->b, v[1]); if (!k) return 1; const MvRig *r = &l->r; const int n = c > 2 ? atoi(v[2]) : 12, top = r->spine[r->ns - 1];
    MvClip g; mvl_clip(l, &m, k, k->hold[0] ? mva_find(&l->arms, k->hold) : NULL, &g); for (int i = 0; i <= n; i++) { const int f = (int)((double)i / n * (g.n - 1) + 0.5); const MvPose *p = &g.f[f]; printf("%5.2f s", g.dur * f / (g.n - 1)); for (int s = 0; s < 2; s++) { const SiV h = si_mul(si_qrot(si_qinv(p->D[top]), si_sub(p->P[r->map[s ? SH_RHAND : SH_LHAND]], p->P[r->map[s ? SH_RUA : SH_LUA]])), 1 / r->A); const int a = r->map[s ? SH_RUA : SH_LUA]; double x[MVQ_N]; mv_armuse(si_qnorm(si_qmul(si_qinv(p->D[top]), p->D[a])), si_unit(si_sub(r->J[r->map[s ? SH_RLA : SH_LLA]], r->J[a])), s ? -1 : 1, x); printf("   hand%c [%5.2f,%5.2f,%5.2f] back+ %3.0f cross %3.0f twist %3.0f", s ? 'R' : 'L', h.x, h.y, h.z, x[0], x[1], x[2]); } printf("\n"); } return 0;
}
/* movetest look pessoa.glb folha.png movimentos...: a mesma folha de `katana studio life --sheet`, de quantos se pedir, com a arma de cada um */
static int look_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 3 || !si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who);
    for (int i = 2; i < c; i++) { const MvMove *k = mv_move(&l->b, v[i]); if (!k) { fprintf(stderr, "no movement %s\n", v[i]); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; MvClip g; mvl_clip(l, &m, k, a, &g); mvl_draw(l, &m, k, &g, a); mv_clipfree(&g); }
    return !l->pic.px || !si_png(v[1], l->pic.px, l->pic.w, l->pic.h, 3);
}
/* movetest board pessoa.glb folha.png quadros tamanho andar jab ...: varios movimentos na mesma folha, um embaixo do outro; "-hands" aproxima as maos */
static const char *raw_weapon(const char *name) {      /* a forma da arma sem o acabamento: basta para olhar a mao */
    static char f[300]; const char *t = getenv("TMPDIR"); snprintf(f, sizeof f, "%s/raw_%s.glb", t ? t : ".", name); struct stat st; if (!stat(f, &st)) return f; ObLook k; memset(&k, 0, sizeof k); k.seed = 1; k.tape = 1; for (int i = 0; i < AR_N; i++) if (!strcmp(AR_KINDS[i].name, name)) return ob_shape(AR_KINDS[i].kind, &k, f) ? f : NULL; return NULL;
}
/* movetest hands pessoa.glb folha.png movimento@segundo ...: de perto, a mao principal e a outra, por quatro lados */
static int hands_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 3 || !si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); const int S = 210; SiPic all = si_pic(8 * S, (c - 2) * S);
    for (int i = 2; i < c; i++) { char nm[60]; snprintf(nm, sizeof nm, "%s", v[i]); char *at = strchr(nm, '@'); const double t = at ? atof(at + 1) : 0; if (at) *at = 0; const MvMove *k = mv_move(&l->b, nm); if (!k) { fprintf(stderr, "no movement %s\n", nm); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; const char *p = a ? raw_weapon(a->name) : NULL; const int np = p && si_load(p, &w); MvClip g; mvl_clip(l, &m, k, a, &g);
        const MvPose *f = &g.f[(int)si_clamp(t / g.dur * (g.n - 1), 0, g.n - 1)]; SiModel j; memset(&j, 0, sizeof j); SiTx tx = {0}; mv_join(&j, &tx, &m); if (np) mv_join(&j, &tx, &w); j.has_n = 1; SiV *q = xalloc((size_t)j.nv, sizeof *q), *n = xalloc((size_t)j.nv, sizeof *n); mv_shown(&m, &l->r, f, q, n); if (np) { const MvAt o = mv_weapon_at(&l->r, f, &a->h); for (int e = 0; e < w.nv; e++) { q[m.nv + e] = si_add(o.p, si_qrot(o.q, si_f3(w.V[e].p))); n[m.nv + e] = si_qrot(o.q, si_f3(w.V[e].n)); } }
        for (int s = 0; s < 2; s++) { const int main_ = a ? a->h.hand : 1, h = s ? !main_ : main_; const int hb = l->r.map[h ? SH_RHAND : SH_LHAND]; const SiV ce = si_add(f->P[hb], si_qrot(f->D[hb], si_mul(l->r.hd[h], 0.07))); static const double Y[] = {90, 0, -90, 20}, X[] = {5, 5, 5, 75}; for (int e = 0; e < 4; e++) si_view1(&all, (s * 4 + e) * S, (i - 2) * S, S, S, &j, &tx, q, n, Y[e], X[e], ce, 0.30); }
        free(j.V); free(j.T); free(j.M); free(q); free(n); si_txfree(&tx); mv_clipfree(&g); if (np) si_free(&w); }
    return !si_png(v[1], all.px, all.w, all.h, 3);
}
/* movetest face pessoa.glb movimento@segundo ...: a mao que puxa a corda contra o rosto, so texto. No eixo da cabeca (x para o lado da mao, y para cima, z para a frente), em mm
 * a partir do queixo: onde ficam os nos dos dedos, e quantos pontos da pele da mao e do antebraco entram na cabeca ou no pescoco e quanto */
static int face_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); const MvRig *r = &l->r; int bad = 0; const int hd = r->map[SH_HEAD];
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
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 5 || !si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); SiPic all = {0};
    for (int i = 4; i < c; i++) { const MvMove *k = mv_move(&l->b, v[i]); if (!k) { fprintf(stderr, "no movement %s\n", v[i]); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; int np = 0; if (a) { const char *p = raw_weapon(a->name); np = p && si_load(p, &w); if (!np) fprintf(stderr, "no model of %s: %s\n", a->name, g_si_err); } MvProp pr = {&w, a, 0, 0, 0}; MvClip g; mvl_clip(l, &m, k, a, &g);
        SiPic s = mv_strip(&m, &l->r, &g, &pr, np, atoi(v[2]), atof(v[3]), 90, 25); all.px = realloc(all.px, (size_t)s.w * 3 * (size_t)(all.h + s.h)); memcpy(all.px + (size_t)s.w * 3 * all.h, s.px, (size_t)s.w * 3 * s.h); all.w = s.w; all.h += s.h; free(s.px); mv_clipfree(&g); if (np) si_free(&w); }
    return !all.h || !si_png(v[1], all.px, all.w, all.h, 3);
}
/* movetest views pessoa.glb folha.png quadros altura movimento[@de-ate] ...: cada movimento de lado, de frente e de tres quartos, com a arma na mao; largura igual a 0.8 da altura */
static int views_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (c < 5 || !si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) { fprintf(stderr, "%s\n", g_si_err); return 1; } mv_who(&l->who); SiPic all = {0}; const int fr = atoi(v[2]), H = atoi(v[3]);
    for (int i = 4; i < c; i++) { char nm[60]; snprintf(nm, sizeof nm, "%s", v[i]); char *at = strchr(nm, '@'); double t0 = 0, t1 = 0; if (at) { *at = 0; sscanf(at + 1, "%lf-%lf", &t0, &t1); } const MvMove *k = mv_move(&l->b, nm); if (!k) { fprintf(stderr, "no movement %s\n", nm); continue; } MvArm *a = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; static SiModel w; int np = 0; if (a) { const char *p = raw_weapon(a->name); np = p && si_load(p, &w); } MvProp pr = {&w, a, 0, 0, 0}; MvClip g; mvl_clip(l, &m, k, a, &g); if (k->event > 0) { const double ev = k->event * g.dur / k->dur; if (!strcmp(k->group, "equip")) { if (strcmp(k->base, "stand")) pr.t1 = ev; else pr.t0 = ev, pr.t1 = 99; } else if (!strcmp(k->group, "throw")) pr.t1 = ev; }
        printf("%s %.2f s%s\n", k->name, g.dur, g.loop ? " loop" : ""); MvClip h = g; if (t1 > t0) { const int f0 = (int)(t0 / g.dur * (g.n - 1)), f1 = (int)si_min(g.n - 1, t1 / g.dur * (g.n - 1)); h.f += f0; h.n = f1 - f0 + 1; h.loop = 0; } static const double Y[3] = {90, 0, 40};
        SiPic s = mv_views(&m, &l->r, &h, &pr, np, fr, H * 4 / 5, H, Y, 3); all.px = realloc(all.px, (size_t)s.w * 3 * (size_t)(all.h + s.h)); memcpy(all.px + (size_t)s.w * 3 * all.h, s.px, (size_t)s.w * 3 * s.h); all.w = s.w; all.h += s.h; free(s.px); mv_clipfree(&g); if (np) si_free(&w); }
    return !all.h || !si_png(v[1], all.px, all.w, all.h, 3);
}
/* movetest limbs pessoa.glb [movimentos]: o que o olho estranha e as outras contas nao viam, so texto, em todo quadro: osso que muda de comprimento, clavicula que
 * sai do lugar, pulso alem do que dobra (para o lado do polegar, do minimo, para a palma, para tras), antebraco torcido, mao apoiada no chao com a palma
 * virada para cima, e antebraco ou mao dentro do tronco, contando a roupa */
static int limbs_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int bad = 0, n = 0; const MvRig *r = &l->r; const int *q = r->map, top = r->spine[r->ns - 1];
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
/* movetest check pessoa.glb: a conferencia de `katana studio life check`, so em texto */
static int check_main(int c, char **v) {
    static MvLife L; static SiModel m; MvLife *l = &L; l->who = (MvWho){1, 30, 1, 0, "calm", 0, 0, 0, 0, 0, 0, 0, 0, 0}; if (!si_load(v[0], &m) || !mv_rig(&l->r, &m) || !mvl_data(l, "")) return 1; mv_who(&l->who); int n = 0, bad = 0;
    for (int i = 0; i < l->b.nm; i++) { const MvMove *k = &l->b.M[i]; MvArm *w = k->hold[0] ? mva_find(&l->arms, k->hold) : NULL; if (w && !strcmp(w->kind, "shield")) w = mva_find(&l->arms, w->with); MvClip g; mvl_clip(l, &m, k, w, &g); const MvCheck o = mvc_run(&l->b, &l->r, &m, k, w, &g); char s[300]; n++; if (mvc_bad(&o, k, &g, s, sizeof s)) { bad++; printf("FAIL %-16s %s\n", k->name, s); } mv_clipfree(&g); }
    printf("check: %d of %d movements need a look\n", bad, n); return bad != 0;
}
int main(int c, char **v) { if (c > 2 && !strcmp(v[1], "limbs")) return limbs_main(c - 2, v + 2); if (c > 6 && !strcmp(v[1], "views")) return views_main(c - 2, v + 2); if (c > 3 && !strcmp(v[1], "face")) return face_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "check")) return check_main(c - 2, v + 2); if (c > 3 && !strcmp(v[1], "where")) return where_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "look")) return look_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "hands")) return hands_main(c - 2, v + 2); if (c > 6 && !strcmp(v[1], "board")) return board_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "floor")) return floor_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "arms")) return arms_main(c - 2, v + 2); if (c > 4 && !strcmp(v[1], "sheet")) return sheet_main(c - 2, v + 2); if (c > 2 && !strcmp(v[1], "gait")) return gait_main(c - 2, v + 2); return c > 1 && !strcmp(v[1], "project") ? dr_main_cmd(c - 2, v + 2) : c > 1 && !strcmp(v[1], "life") ? mvl_main(c - 2, v + 2) : 2; }
