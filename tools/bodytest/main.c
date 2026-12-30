/* tools/bodytest: a pessoa em numeros, sem desenhar nada e sem o resto do katana: sh tools/bodytest/build.sh <saida>
 *   bodytest                 proporcao de cada segmento contra a faixa real e pesos da pele em volta das juntas, em varios corpos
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
        if (h->age >= 16) { snprintf(t, sizeof t, "upper arm %.3f shorter than the forearm %.3f", now[0], now[1]); bt_ok(now[0] > now[1], WHO[i], t); }
        HuBone *B = BD_NEW(HuBone, HU_NB); const int nb = hu_rig(h, B); int *J; double *W; hu_weights(h, B, nb, &J, &W); const double el = bt_fold(h, B, nb, J, W, "upper_arm_L", "forearm_L"), kn = bt_fold(h, B, nb, J, W, "thigh_L", "shin_L"); printf("  %+.1f %+.1f\n", el, kn); snprintf(t, sizeof t, "the skin folds %.1f cm from the elbow and %.1f cm from the knee", el, kn); bt_ok(fabs(el) < 3 && fabs(kn) < 4, WHO[i], t);
        bd_end(&g, 1);
    }
}
int main(int argc, char **argv) {
    if (argc > 1) return body_main(argc - 1, argv + 1); char err[400]; setenv("KATANA_OFFLINE", "1", 0); if (!hb_need(err, sizeof err)) { printf("not tested: %s\n", err); return 3; }
    bt_proportions(); printf("body: %d checks, %d failures\n", g_n, g_bad); return g_bad != 0;
}
