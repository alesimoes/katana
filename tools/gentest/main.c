/* tools/gentest: o encadeamento do estudio (importar, corpo, cabelo, ver, gerar) sem o resto do katana, para compilar em segundos: sh tools/gentest/build.sh
 * Os mesmos argumentos de `katana studio ...` e `katana body ...`; "selftest" confere subdivisao e relevo. */
#include "engine/base.c"
#include <errno.h>
#include <sys/wait.h>
#include <immintrin.h>
static inline float f16_to_f32(uint16_t h) { return _cvtsh_ss(h); }      /* no katana vem do motor (mm_n.c) */
static int hex_val(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
#include "agent.inc"      /* shq, run_capture, tail_lines, mkdir_parents, map_file: tirados do agente por build.sh */
#include "vision/png.c"
#include "vision/webp.c"
#include "vision/jpeg.c"
#include "vision/resize.c"
#include "compute/cybase.c"
#include "compute/deflate.c"
#include "zip.inc"        /* zp_open, zp_entry: de agent/doctext.c */
#include "vision/rgba.c"
#include "json.inc"
#include "body/all.c"
#define ST_NO_PAGE
#include "studio/api.h"
static const StMaker *stu_part_at(int k);
static const StTech *stu_tech_at(int k) { (void)k; return NULL; }
#include "studio/all.c"
#include "studio/geo/all.c"
#include "studio/import/all.c"
#include "studio/view/all.c"
#include "studio/gpu/all.c"
#include "studio/gen/all.c"
#include "studio/wear/cmd.c"
static const StMaker PARTS[] = {{ST_MAKER_BODY, 0, NULL, NULL}, {ST_MAKER_VIEW, 0, NULL, NULL}, {ST_MAKER_IMPORT, 0, "import", si_main}, {NULL, "", "", "", 1, "draw", sg_main}, {NULL, "", "", "", 1, "generate", sn_main}, {NULL, "", "", "", 1, "wear", sw_main}};
static const StMaker *stu_part_at(int k) { const char *off = getenv("GEN_OFF"); for (size_t i = 0; i < sizeof PARTS / sizeof *PARTS; i++) { const char *n = PARTS[i].verb ? PARTS[i].verb : i ? "view" : "body"; if (!(off && strstr(off, n)) && k-- == 0) return &PARTS[i]; } return NULL; }
#include "selftest.c"
int main(int c, char **v) {
    if (c > 1 && !strcmp(v[1], "selftest")) return gt_selftest();
    if (c > 1 && !strcmp(v[1], "body")) return body_main(c - 2, v + 2);
    if (c > 1 && !strcmp(v[1], "studio")) return studio_main(c - 2, v + 2);
    fprintf(stderr, "usage: gentest selftest | studio ... | body ...\n"); return 2;
}
