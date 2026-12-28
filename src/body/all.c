/* ---------- body/all.c: entrada do modulo de corpos e ambientes para o estudio (docs/studio/architecture.md, secao 4) ----------
 * Cada parte da pasta oferece uma funcao de peca e a lista dos seus tipos; aqui so se soma a lista e se escolhe quem faz. */
#include "../studio/api.h"
#include "world_all.c"       /* ambientes urbanos e rurais: world_make, WORLD_KINDS */
__attribute__((unused)) static int body_make(const StAsk *ask, StGot *got) { return world_make(ask, got); }
#define ST_MAKER_BODY body_make, WORLD_KINDS, WORLD_HELP, WORLD_SAMPLE
