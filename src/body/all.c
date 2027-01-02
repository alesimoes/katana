/* ---------- body/all.c: entrada unica do modulo de corpos (docs/body/models.md) ----------
 * Nenhum corpo e desenhado por codigo: pessoa vem dos dados CC0 do MakeHuman (human_*.c), animal vem de um GLB realista do usuario.
 * Cada parte (deform, check; motion e world quando existirem) entra pelo proprio <parte>_all.c. Entra no katana por
 * src/modules/body.c (katana body). Para o estudio (docs/studio/architecture.md, secao 4) o modulo so se anuncia por ST_MAKER_* e ST_CHECK_BODY.
 * BODY_ALONE: so a deformacao, que nao usa o resto do katana, para o teste isolado (tools/deformtest). */
#include "body/deform_all.c"
#define ST_MAKER_DEFORM bd_make, "dressed|cloth", "clothes, armor or feathers over your own \"model\"; loose cloth: tablecloth, round_table, sheet, curtain, flag", "{\"kind\":\"cloth\",\"shape\":\"tablecloth\"}"
#ifndef BODY_ALONE
#include "body/check_all.c"
#include "body/human_words.c"
#include "body/hold_words.c"
#include "body/human_data.c"
#include "body/human_shape.c"
#include "body/human_cloth.c"
#include "body/human_mesh.c"
#include "body/wear_surf.c"
#include "body/wear_cloth.c"
#include "body/wear_paint.c"
#include "body/wear_shell.c"
#include "body/wear_grow.c"
#include "body/wear_spec.c"
#include "body/wear_make.c"
#include "body/wear_swing.c"
#include "body/human_suit.c"
#include "body/human_mech.c"
#include "body/human_armor.c"
#include "body/human_make.c"
#include "body/make.c"
#include "body/rig_fit.c"
#define ST_MAKER_BODY body_make, BODY_KINDS, "a realistic body with skeleton; person: sex, age, height, build, ancestry, hair, outfit, in plain words, all optional; animal: your own realistic \"model\" .glb", "{\"kind\":\"human\",\"sex\":\"female\",\"age\":30,\"outfit\":\"casual\"}"
/* katana body <parte> ...: argv ja sem "katana body" */
static int body_main(int argc, char **argv) {
    if (argc >= 1 && !strcmp(argv[0], "check")) return body_check_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "make")) return body_make_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "head")) return body_head_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "weapon")) return body_weapon_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "rig")) return body_rig_main(argc - 1, argv + 1);
    if (argc >= 1 && !strcmp(argv[0], "wardrobe")) return wr_list_main(argc > 1 ? argv[1] : NULL);
    fprintf(stderr, "usage: katana body check <file.glb> [options]            (docs/body/check.md)\n       katana body make '<description in JSON>' <out.glb> [triangles]   (docs/body/models.md)\n       katana body wardrobe [\"clothes in words\"]                       (docs/body/wardrobe.md)\n"); return 2;
}
#endif
