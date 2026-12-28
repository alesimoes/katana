/* ---------- body/all.c: entrada unica do modulo de corpos (docs/body/models.md) ----------
 * Nenhum corpo e desenhado por codigo: pessoa vem do plugin do Blender (plugins/blender/bl_human.py), animal vem de um GLB realista do usuario.
 * Cada parte (deform, check; motion e world quando existirem) entra pelo proprio <parte>_all.c. O nucleo nao chama nada daqui alem de
 * body_main (katana body). Para o estudio (docs/studio/architecture.md, secao 4) o modulo so se anuncia por ST_MAKER_* e ST_CHECK_BODY.
 * BODY_ALONE: so a deformacao, que nao usa o resto do katana, para o teste isolado (tools/deformtest). */
#include "body/deform_all.c"
#define ST_MAKER_DEFORM bd_make, "dressed|cloth", "clothes, armor, hair or fur over your own \"model\"; loose cloth: tablecloth, round_table, sheet, curtain, flag", "{\"kind\":\"cloth\",\"shape\":\"tablecloth\"}"
#ifndef BODY_ALONE
#include "body/check_all.c"
#include "body/make.c"
#define ST_MAKER_BODY body_make, BODY_KINDS, "a realistic body with skeleton; person: sex, age, height, build, ancestry, hair, outfit (Blender plugin); animal: your own realistic \"model\" .glb", "{\"kind\":\"human\",\"sex\":\"female\",\"age\":30,\"outfit\":\"casual\",\"hair\":\"medium\"}"
/* katana body <parte> ...: argv ja sem "katana body" */
static int body_main(int argc, char **argv) {
    if (argc >= 1 && !strcmp(argv[0], "check")) return body_check_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "make")) return body_make_main(argc - 1, argv + 1);
    fprintf(stderr, "usage: katana body check <file.glb> [options]            (docs/body/check.md)\n       katana body make '<description in JSON>' <out.glb> [triangles]   (docs/body/models.md)\n"); return 2;
}
#endif
