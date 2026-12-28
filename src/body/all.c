/* ---------- body/all.c: entrada unica do modulo de corpos ----------
 * Cada parte (anatomy, deform, check; motion e world quando existirem) entra pelo proprio <parte>_all.c. O nucleo nao chama nada daqui alem de
 * body_main (katana body). Para o estudio (docs/studio/architecture.md, secao 4) o modulo so se anuncia por ST_MAKER_* e ST_CHECK_BODY.
 * BODY_ALONE: so as partes que nao usam o resto do katana, para os testes isolados (tools/bodytest, tools/deformtest). */
#include "body/anatomy_all.c"
#include "body/deform_all.c"
/* o corpo sai da anatomia; se a descricao pede roupa, cabelo, armadura, pelo ou simulacao, a deformacao veste o mesmo arquivo */
__attribute__((unused)) static int body_make(const StAsk *ask, StGot *got) {
    if (!bd_wants(ask->spec)) return an_make(ask, got);
    const long max = ask->max_tris > 0 ? ask->max_tris : ST_TRIS_PART; StAsk nu = *ask; nu.max_tris = max * 45 / 100;          /* o resto dos triangulos fica para o que veste */
    if (nu.max_tris < 3000) { memset(got, 0, sizeof *got); snprintf(got->error, sizeof got->error, "\"max_tris\": %ld is too few for a dressed body", max); snprintf(got->next, sizeof got->next, "set \"max_tris\":%d", ST_TRIS_PART); return 0; }
    if (!an_make(&nu, got)) return 0;
    char bare[sizeof got->note], dress[sizeof got->note]; snprintf(bare, sizeof bare, "%s", got->note);
    if (!bd_dress_file(ask->out, ask, got)) { remove(ask->out); got->note[0] = 0; return 0; }                                 /* nao deixa o corpo nu no lugar do pedido */
    snprintf(dress, sizeof dress, "%s", got->note); char *c = strstr(bare, ", box "); if (c) *c = 0; snprintf(got->note, sizeof got->note, "%.90s; %.*s", bare, (int)sizeof got->note - 93, dress); return 1;
}
#define ST_MAKER_ANATOMY body_make, AN_KINDS, "a body with skeleton and real proportions; keys sex, age, height, mass, build, breed, skin, coat, and to dress it wear, armor, hair, fur", "{\"kind\":\"human\",\"sex\":\"female\",\"age\":30,\"wear\":[\"shirt\",\"pants\"],\"hair\":\"medium\"}"
#define ST_MAKER_DEFORM bd_make, "dressed|cloth", "clothes, armor, hair or fur over your own \"model\"; loose cloth: tablecloth, round_table, sheet, curtain, flag", "{\"kind\":\"cloth\",\"shape\":\"tablecloth\"}"
#ifndef BODY_ALONE
#include "body/check_all.c"
/* katana body <parte> ...: argv ja sem "katana body" */
static int body_main(int argc, char **argv) {
    if (argc >= 1 && !strcmp(argv[0], "check")) return body_check_main(argc - 1, argv + 1);
    fprintf(stderr, "usage: katana body check <file.glb> [options]   (docs/body/check.md)\n"); return 2;
}
#endif
