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
    {      /* cabeca de mentira: uma bola de 10 cm de pele, com outra virada para dentro 2 mm abaixo, como a boca */
        enum { U = 96, V = 48 }; static VwV3 p[2 * (U + 1) * (V + 1)], n[2 * (U + 1) * (V + 1)]; static uint32_t ix[2 * U * V * 6]; static int tri[2 * U * V * 2]; int nv = 0, nt = 0;
        for (int k = 0; k < 2; k++) { const int o = nv; for (int v = 0; v <= V; v++) for (int u = 0; u <= U; u++) { const float a = 2 * SG_PI * (float)u / U, b = SG_PI * (float)v / V; const VwV3 d = vw_v3(sinf(b) * cosf(a), cosf(b), sinf(b) * sinf(a)); p[nv] = vw3_mul(d, k ? .098f : .1f); n[nv++] = vw3_mul(d, k ? -1.f : 1.f); }
            for (int v = 0; v < V; v++) for (int u = 0; u < U; u++) { const uint32_t q = (uint32_t)(o + v * (U + 1) + u), w = q + U + 1, T[6] = {q, q + 1, w, q + 1, w + 1, w}; for (int e = 0; e < 6; e += 3) { const uint32_t *x = T + e; ix[nt * 3] = x[0]; ix[nt * 3 + 1] = x[k ? 2 : 1]; ix[nt * 3 + 2] = x[k ? 1 : 2]; nt++; } } }
        SgChar c; memset(&c, 0, sizeof c); c.on = 1; c.all.p = p; c.all.n = n; c.all.ix = ix; c.all.nv = nv; c.all.nt = nt; c.tri = tri; VwTri one; memset(&one, 0, sizeof one); c.g.tri = &one; uint8_t cls = SG_C_SKIN; c.cls = (void *)&cls;
        SgSkin sk; sg_skin_make(&sk, &c); float r[8][4], lo = 9, u, v; VwV3 q, m; for (int i = 0; i < 8; i++) { r[i][0] = .02f + .004f * (float)i; r[i][1] = .01f; r[i][2] = sqrtf(.0985f * .0985f - r[i][0] * r[i][0] - .0001f); r[i][3] = 0; } const int hit = sg_skin_at(&sk, sg_v3(r[3]), &u, &v, &q, &m);
        hair_ck("the skin found is the outer one, not the inside of the mouth", hit >= 0 && vw3_len(q) > .0995f && vw3_dot(q, m) > 0); sg_skin_lift(&sk, r, 8, .0005f, .003f); for (int i = 0; i < 8; i++) lo = fminf(lo, vw3_len(sg_v3(r[i]))); hair_ck("a strand sunk in the skin comes out", lo > .1002f && vw3_len(sg_v3(r[7])) > .1025f && vw3_len(sg_v3(r[7])) < .1035f); sg_skin_free(&sk);
    }
    printf("%s\n", hair_bad ? "hair: FAILED" : "hair: ok"); return hair_bad != 0;
}
int main(int argc, char **argv) { return argc > 1 && !strcmp(argv[1], "selftest") ? hair_test() : sg_main(argc - 1, argv + 1); }
