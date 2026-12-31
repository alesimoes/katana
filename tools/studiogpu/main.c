/* o renderizador do estudio como programa isolado: sh tools/studiogpu/build.sh; mesmos argumentos de `katana studio draw`; `studiogpu selftest` confere a cor dos fios em texto */
#include "engine/base.c"
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
static const uint8_t *map_file(const char *p, int64_t *n) { (void)p; (void)n; return NULL; }      /* so a escrita do PNG e usada aqui */
#include "vision/rgba.c"
static float f16_to_f32(uint16_t h) { return _cvtsh_ss(h); }      /* no katana vem do motor */
#include "json.inc"
#include "studio/api.h"
#include <limits.h>
#include <dirent.h>
#include "studio/json.c"
#include "studio/glb.c"
static const char *stu_path(const char *dir, const char *f) { static char p[4][4500]; static int i; i = (i + 1) & 3; snprintf(p[i], sizeof p[i], "%.4000s/%.400s", dir, f); return p[i]; }      /* no katana vem do estudio */
#include "studio/geo/all.c"
#include "studio/view/all.c"
#include "studio/gpu/all.c"
/* so numeros e texto: cor dos fios. Uso: studiogpu selftest */
static int hair_bad;
static void hair_ck(const char *what, int good) { printf("%s %s\n", good ? "ok  " : "FAIL", what); hair_bad += !good; }
static float hair_y(VwV3 c) { return .3f * c.x + .6f * c.y + .1f * c.z; }
static int hair_test(void) {
    SgStyle fair = {.eu = .15f, .ph = .3f, .len = .1f}, dark = {.eu = 3, .ph = .1f, .len = .1f}, gray = {.eu = .3f, .ph = -.3f, .len = .1f}, white = {.eu = .03f, .ph = -.05f, .len = .1f}, lash = {.len = .010f, .rad = 48e-6f}; const SgStyle lf = sg_lash_tint(&lash, &fair), ld = sg_lash_tint(&lash, &dark), lg = sg_lash_tint(&lash, &gray);
    const VwV3 g = sg_hair_rgb(&gray); hair_ck("lashes are darker than fair hair", hair_y(sg_hair_rgb(&lf)) < .7f * hair_y(sg_hair_rgb(&fair))); hair_ck("lashes of fair and gray people are brown, not black", hair_y(sg_hair_rgb(&lf)) > 1.5f * hair_y(sg_hair_rgb(&ld)) && lg.eu < ld.eu); hair_ck("a lash keeps its own length and width", lf.len == lash.len && lf.rad == lash.rad);
    hair_ck("gray has no brown in it", fmaxf(g.x, fmaxf(g.y, g.z)) - fminf(g.x, fminf(g.y, g.z)) < .05f); hair_ck("white is lighter than gray, gray than dark", hair_y(sg_hair_rgb(&white)) > hair_y(g) && hair_y(g) > hair_y(sg_hair_rgb(&dark)));
    int lo = 0, lw = 0, plain = 0; double sum = 0; for (int i = 0; i < 4000; i++) { SgStrand s = {{(float)(i % 61) * .003f, 1.5f + (float)(i % 37) * .003f, .1f}, 0, 0, 0, 0, sg_hash((uint32_t)i * 2654435761u)}; const float t = sg_strand_tone(&s, sg_salt(&gray)); sum += t; lo += sg_tone1(&gray, s.seed) < .6f; lw += sg_tone1(&white, s.seed) < .6f; plain += sg_strand_tone(&s, sg_salt(&fair)) != 1; }
    hair_ck("gray mixes dark and light strands", lo > 400 && lo < 2000); hair_ck("white has no dark strand", lw == 0); hair_ck("the mix keeps the hair near its color", sum / 4000 > .7 && sum / 4000 < 1.1); hair_ck("hair with color is not mixed", plain == 0);
    printf("%s\n", hair_bad ? "hair: FAILED" : "hair: ok"); return hair_bad != 0;
}
int main(int argc, char **argv) { return argc > 1 && !strcmp(argv[1], "selftest") ? hair_test() : sg_main(argc - 1, argv + 1); }
