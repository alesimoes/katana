/* tools/bodytest: a pessoa em numeros, sem desenhar nada e sem o resto do katana: sh tools/bodytest/build.sh <saida>
 *   bodytest                 proporcao de cada segmento contra a faixa real, pesos da pele em volta das juntas, e quanto as pessoas diferem entre si
 *   bodytest make|check ...  os mesmos argumentos de `katana body`
 * Precisa dos dados do MakeHuman (docs/body/models.md); sem eles diz e sai com 3. */
#include "engine/base.c"
#include <errno.h>
#include <sys/wait.h>
#include <immintrin.h>
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "vision/resize.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "parts.inc"      /* tirados do agente por build.sh */
#include "vision/rgba.c"
#include "body/all.c"
static int g_n, g_bad;
static int bt_ok(int c, const char *who, const char *what) { g_n++; if (!c) { g_bad++; printf("FAIL %s: %s\n", who, what); } return c; }
static HuMan *bt_man(const char *text, uint32_t seed) { HwAsk *q = BD_NEW(HwAsk, 1); hw_text(q, text, 1); hw_fill(q, seed); HuMan *h = BD_NEW(HuMan, 1); hu_make(h, q, seed); return h; }
/* onde a pele passa de um osso ao outro, em cm ao longo do osso de cima, a partir da junta: e ali que ela dobra */
static double bt_fold(const HuMan *h, const HuBone *B, int nb, const int *J, const double *W, const char *up, const char *low) {
    int a = -1, b = -1; for (int i = 0; i < nb; i++) { if (!strcmp(B[i].name, up)) a = i; if (!strcmp(B[i].name, low)) b = i; } const BdV d = bv_norm(bv_sub(B[a].b, B[a].a)); double s = 0, n = 0;
    for (int v = 0; v < HU_SKIN; v++) { double wa = 0, wb = 0; for (int e = 0; e < BD_K; e++) { if (J[v * BD_K + e] == a) wa += W[v * BD_K + e]; if (J[v * BD_K + e] == b) wb += W[v * BD_K + e]; } const double k = wa * wb; if (k > .05) { s += k * bv_dot(bv_sub(h->p[v], B[b].a), d); n += k; } } return n > 0 ? 100 * s / n * h->tall / hu_high(h->p) : 99;
}
static void bt_proportions(void) {
    static const char *const WHO[] = {"homem de 30 anos", "homem de 35 anos forte alto", "homem de 28 anos corpo atletico", "homem de 45 anos gordo", "homem de 25 anos muito magro baixo", "homem de 75 anos", "mulher de 30 anos", "mulher de 40 anos gorda", "mulher de 25 anos muito magra alta", "mulher de 70 anos", "homem negro de 33 anos", "mulher japonesa de 33 anos", "menino de 2 anos", "menina de 5 anos", "menino de 9 anos", "menina de 13 anos", "rapaz de 16 anos"};
    static const char *const SEG[HU_NSEG] = {"upper arm", "forearm", "hand", "thigh", "shin"}; printf("%-38s %5s  share of the height between joints: base mesh > corrected (reference)\n%38s ", "", "m", ""); for (int k = 0; k < HU_NSEG; k++) printf(" %-20s", SEG[k]); printf(" skin folds at elbow, knee (cm from the joint)\n");
    for (size_t i = 0; i < sizeof WHO / sizeof *WHO; i++) {
        StAsk a; memset(&a, 0, sizeof a); a.id = "test"; a.spec = "{}"; StGot g; memset(&g, 0, sizeof g); bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); bt_ok(0, WHO[i], g.error); continue; }
        HuMan *h = bt_man(WHO[i], (uint32_t)i + 1), *z = BD_NEW(HuMan, 1); *z = *h; z->rng = 1; hu_body(z); double was[HU_NSEG], now[HU_NSEG]; const int tip = hu_tip(h); hu_measure(z, z->p, tip, was); hu_measure(h, h->p, tip, now); char t[200]; printf("%-38s %5.2f ", WHO[i], h->tall);
        for (int k = 0; k < HU_NSEG; k++) { const double r = hu_ref(k, h->age, h->woman); printf(" %.3f>%.3f (%.3f)", was[k], now[k], r); snprintf(t, sizeof t, "%s is %.3f of the height, expected %.3f to %.3f", SEG[k], now[k], r - HU_SEG[k].tol, r + HU_SEG[k].tol); bt_ok(fabs(now[k] - r) <= HU_SEG[k].tol, WHO[i], t); }
        if (h->age >= 16) { snprintf(t, sizeof t, "upper arm %.3f and forearm %.3f of the height do not fit each other", now[0], now[1]); bt_ok(now[0] > .98 * now[1] && now[0] < 1.22 * now[1], WHO[i], t); }
        HuBone *B = BD_NEW(HuBone, HU_NB); const int nb = hu_rig(h, B); int *J; double *W; hu_weights(h, B, nb, &J, &W); const double el = bt_fold(h, B, nb, J, W, "upper_arm_L", "forearm_L"), kn = bt_fold(h, B, nb, J, W, "thigh_L", "shin_L"); printf("  %+.1f %+.1f\n", el, kn); snprintf(t, sizeof t, "the skin folds %.1f cm from the elbow and %.1f cm from the knee", el, kn); bt_ok(fabs(el) < 3 && fabs(kn) < 4, WHO[i], t);
        bd_end(&g, 1);
    }
}
/* ----- grossura dos membros: a volta medida na pele, em cm, contra o alvo e contra as pessoas de verdade ----- */
static void bt_girths(void) {
    static const struct { const char *who; double lo, hi; } P[] = {      /* faixa do braco relaxado: percentis 5 e 95 da idade e do sexo, NCHS 3(46), 2015-2018 */
        {"homem de 35 anos corpo medio", 29.2, 45.2}, {"homem de 35 anos muito magro", 26.5, 45.2}, {"homem de 35 anos magro", 28, 45.2}, {"homem de 35 anos corpo atletico", 29.2, 45.2}, {"homem de 35 anos forte", 29.2, 45.2}, {"homem de 45 anos gordo", 29.2, 45.2}, {"homem de 75 anos", 26.7, 39.6}, {"mulher de 35 anos corpo medio", 25.1, 43.1}, {"mulher de 35 anos muito magra", 23.7, 43.1}, {"mulher de 28 anos atletica", 23.7, 42}, {"mulher de 45 anos gorda", 25.7, 43.5}, {"mulher de 75 anos", 24.9, 41.3}, {"menino de 6 anos", 15.9, 23.5}, {"menina de 10 anos", 17.9, 31}, {"menino de 15 anos", 22.2, 38}};
    printf("\nlimbs: around the skin, cm (wanted)\n%-34s %-13s %-13s %-13s %-13s %-13s %-13s %-13s\n", "", "upper arm", "elbow", "forearm", "wrist", "palm", "thigh", "calf");
    for (size_t i = 0; i < sizeof P / sizeof *P; i++) {
        StAsk a; memset(&a, 0, sizeof a); a.id = "test"; a.spec = "{}"; StGot g; memset(&g, 0, sizeof g); bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); bt_ok(0, P[i].who, g.error); continue; }
        HuMan *h = bt_man(P[i].who, (uint32_t)i + 3); double w[HU_G_N], c[HU_G_N]; hu_girths(h, w); HuBone *B = BD_NEW(HuBone, HU_NB); const int nb = hu_rig(h, B); int *J; double *W; hu_weights(h, B, nb, &J, &W); hu_tape(h, B, nb, J, W, 0, 'L', c); hu_tape(h, B, nb, J, W, 1, 'L', c); printf("%-34s", P[i].who); const double k = 100 * h->tall / hu_high(h->p); char t[200];
        for (int e = 0; e < HU_G_N; e++) { printf(" %4.1f (%4.1f) ", c[e] * k, w[e] * 100); const int leg = e >= HU_G_THIGH; snprintf(t, sizeof t, "limb %d is %.1f cm around, wanted %.1f", e, c[e] * k, w[e] * 100); bt_ok(c[e] * k > w[e] * 97 && (leg || c[e] * k < w[e] * 103), P[i].who, t); } printf("\n"); snprintf(t, sizeof t, "upper arm %.1f cm, people have %.1f to %.1f", c[0] * k, P[i].lo, P[i].hi); bt_ok(c[0] * k >= P[i].lo && c[0] * k <= P[i].hi, P[i].who, t); bd_end(&g, 1); }
}
/* ----- nenhum personagem igual ao outro ----- */
enum { BV_N = 13 };
static const struct { const char *name; double sd, lo, hi; } BV[BV_N] = {{"height", .065, 1.45, 2.06}, {"weight", .12, 0, 1}, {"muscle", .12, 0, 1}, {"upper arm", .006, .1435, .1775}, {"forearm", .007, .133, .171}, {"hand", .005, .0925, .1195}, {"thigh", .011, .212, .269}, {"shin", .009, .223, .271}, {"shoulders", .012, .165, .270}, {"hips", .007, .085, .160}, {"neck", .004, .035, .095}, {"head width", .004, .085, .140}, {"waist depth", .012, .08, .28}};      /* desvio entre pessoas e faixa aceita; comprimentos em parte da altura */
static void bt_vector(HuMan *h, double *o) {
    double m[HU_NSEG]; const double H = hu_high(h->p); hu_measure(h, h->p, hu_tip(h), m); o[0] = h->tall; o[1] = h->weight; o[2] = h->muscle; for (int k = 0; k < HU_NSEG; k++) o[3 + k] = m[k]; o[8] = 2 * hu_joint(h, h->p, "shoulder").x / H; o[9] = 2 * hu_joint(h, h->p, "upper-leg").x / H;
    HuBone *B = BD_NEW(HuBone, HU_NB); const int nb = hu_rig(h, B); double hy = 0, ny = 0, sy = 0; for (int i = 0; i < nb; i++) { if (!strcmp(B[i].name, "head")) hy = B[i].a.y; if (!strcmp(B[i].name, "neck_1")) ny = B[i].a.y; if (!strcmp(B[i].name, "spine_2")) sy = B[i].a.y; } o[10] = (hy - ny) / H;
    double w = 0, z0 = 9, z1 = -9; for (int i = 0; i < HU_SKIN; i++) { const BdV p = h->p[i]; if (p.y > hy) w = fmax(w, p.x); if (fabs(p.y - sy) < .012 * H && fabs(p.x) < .03 * H) { z0 = fmin(z0, p.z); z1 = fmax(z1, p.z); } } o[11] = 2 * w / H; o[12] = (z1 - z0) / H;
}
static double bt_far(const double *a, const double *b) { double s = 0; for (int k = 0; k < BV_N; k++) { const double d = (a[k] - b[k]) / BV[k].sd; s += d * d; } return sqrt(s / BV_N); }
static void bt_people(const char *title, const char *text, int crowd, double (*v)[BV_N]) {
    printf("\n%s\n%-34s", title, ""); for (int k = 0; k < BV_N; k++) printf(" %-11s", BV[k].name); printf("\n"); double near_ = 99, sum = 0, sq = 0; int a = 0, b = 0;
    for (int i = 0; i < 10; i++) {
        StAsk ask; memset(&ask, 0, sizeof ask); ask.id = "test"; ask.spec = "{}"; StGot g; memset(&g, 0, sizeof g); bd_begin(&ask); if (setjmp(g_bd.jb)) { bd_end(&g, 0); bt_ok(0, title, g.error); return; }
        HwAsk *q = BD_NEW(HwAsk, 1); const uint32_t seed = hw_hash(title, 1000u + (uint32_t)i); hw_text(q, text, 1); if (crowd) hw_crowd(q, seed); hw_fill(q, seed); HuMan *h = BD_NEW(HuMan, 1); hu_make(h, q, seed); bt_vector(h, v[i]); char t[200], who[80]; snprintf(who, sizeof who, "%s %.0f %s %s", h->woman ? "woman" : "man", h->age, hw_get(q, "build"), hw_get(q, "muscle")); printf("%-34.34s", who);
        for (int k = 0; k < BV_N; k++) { printf(" %-11.3f", v[i][k]); snprintf(t, sizeof t, "%s %.3f, expected %.3f to %.3f", BV[k].name, v[i][k], BV[k].lo, BV[k].hi); bt_ok(v[i][k] >= BV[k].lo && v[i][k] <= BV[k].hi, who, t); } printf("\n"); bd_end(&g, 1);
        sum += v[i][0]; sq += v[i][0] * v[i][0]; for (int j = 0; j < i; j++) { const double d = bt_far(v[i], v[j]); if (d < near_) { near_ = d; a = j; b = i; } }
    }
    const double sd = sqrt(fmax(0, sq / 10 - sum * sum / 100)); char t[200]; snprintf(t, sizeof t, "the two most alike (%d and %d) are %.2f deviations apart on average, wanted 0.45; height varies %.1f cm, wanted 3", a + 1, b + 1, near_, sd * 100); printf("%s\n", t); bt_ok(near_ >= .45 && sd > .03, title, t);
}
static void bt_words(void) {      /* o que a pessoa pede aparece no corpo, na mesma semente */
    static const struct { const char *more, *less; int k; double by; } W[] = {{"homem alto", "homem baixo", 0, .18}, {"homem muito alto", "homem alto", 0, .03}, {"homem gordo", "homem magro", 1, .4}, {"homem forte", "homem franzino", 2, .3}, {"homem fisiculturista", "homem fraco", 2, .5}, {"mulher forte", "mulher fraca", 2, .2}, {"homem de pernas longas", "homem de pernas curtas", 6, .02}, {"homem de ombros largos", "homem de ombros estreitos", 8, .02}, {"mulher de quadril largo", "mulher de quadril estreito", 9, .008}, {"homem de pescoco comprido", "homem de pescoco curto", 10, .003}, {"homem de maos grandes", "homem de maos pequenas", 5, .01}, {"homem cabecudo", "homem de cabeca pequena", 11, .004}, {"tall strong man", "short man, puny", 0, .18}};
    printf("\nwords\n"); for (size_t i = 0; i < sizeof W / sizeof *W; i++) { double v[2][BV_N]; StAsk a; memset(&a, 0, sizeof a); a.id = "test"; a.spec = "{}"; StGot g; memset(&g, 0, sizeof g); bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); bt_ok(0, W[i].more, g.error); continue; } for (int e = 0; e < 2; e++) bt_vector(bt_man(e ? W[i].less : W[i].more, 5), v[e]); char t[200]; snprintf(t, sizeof t, "%s: %.3f against %.3f for \"%s\"", BV[W[i].k].name, v[0][W[i].k], v[1][W[i].k], W[i].less); printf("  %-28s %s\n", W[i].more, t); bt_ok(v[0][W[i].k] - v[1][W[i].k] > W[i].by, W[i].more, t); bd_end(&g, 1); }
}
static void bt_origin(void) {      /* sem ninguem dizer, a origem varia; idoso e homem, idosa e mulher */
    char seen[400] = ""; int n = 0; for (uint32_t i = 0; i < 40; i++) { HwAsk q; memset(&q, 0, sizeof q); hw_text(&q, i & 1 ? "idoso" : "idosa", 1); hw_fill(&q, hw_hash("origin", i)); bt_ok(hw_is(&q, "sex", i & 1 ? "male" : "female"), i & 1 ? "idoso" : "idosa", "wrong sex"); const char *a = hw_get(&q, "ancestry"); if (!strstr(seen, a)) { n++; snprintf(seen + strlen(seen), sizeof seen - strlen(seen), " %s", a); } }
    printf("\norigins in 40 people:%s\n", seen); bt_ok(n >= 4, "origins", seen);
}
int main(int argc, char **argv) {
    if (argc > 1) return body_main(argc - 1, argv + 1); char err[400]; setenv("KATANA_OFFLINE", "1", 0); if (!hb_need(err, sizeof err)) { printf("not tested: %s\n", err); return 3; }
    bt_proportions(); bt_girths(); { static double v[10][BV_N]; bt_people("ten people nobody described", "adulto", 0, v); bt_people("ten people of one crowd: mulher de 30 anos, corpo medio, cabelo castanho longo", "mulher de 30 anos, corpo medio, cabelo castanho longo", 1, v); bt_people("ten people with the same words: homem de 28 anos", "homem de 28 anos", 0, v); } bt_words(); bt_origin(); printf("body: %d checks, %d failures\n", g_n, g_bad); return g_bad != 0;
}
