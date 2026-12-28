/* ---------- body/all.c: entrada do modulo de corpos no estudio (docs/studio/architecture.md, secao 4) ----------
 * Cada parte (anatomy, deform, motion, world, check) entra pelo proprio <parte>_all.c quando existe. O unico ponto comum e body_make:
 * quem sabe fazer o tipo grava o GLB, e se a descricao pede roupa, cabelo, armadura, pelo ou simulacao, a deformacao veste o arquivo. */
#include "studio/api.h"
#include "deform_all.c"
static int body_make(const StAsk *ask, StGot *got) {
#ifdef BODY_ANATOMY_MAKE                   /* anatomy_all.c, incluido antes daqui, pode anunciar: funcao no molde StMake */
    if (strcmp(ask->kind, "dressed") && strcmp(ask->kind, "cloth")) return BODY_ANATOMY_MAKE(ask, got) && (!bd_wants(ask->spec) || bd_dress_file(ask->out, ask, got));
#endif
    return bd_make(ask, got);
}
#define ST_MAKER_BODY body_make, "dressed|cloth", "a person, dog or bird with clothes, armor, hair, fur or feathers (or your \"model\"); loose cloth: tablecloth, round_table, sheet, curtain, flag", \
    "{\"kind\":\"dressed\",\"wear\":[\"shirt\",\"pants\",\"boots\"],\"hair\":\"medium\"}"
