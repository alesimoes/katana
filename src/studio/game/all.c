/* ---------- studio/game/all.c: modulo de mecanicas do estudio (docs/studio/gameplay.md, contrato em docs/studio/architecture.md) ----------
 *   json.c     arvore JSON        spec.c    game.json -> regras prontas em inteiros, com os erros explicados
 *   sim.c      movimento e dano   level.c   fases geradas e provadas       balance.c  campanhas simuladas
 *   export.c   grava o jogo para o navegador ou para o Godot; as mecanicas em si moram em data/studio/game/js e .../gd
 * Para o estudio: ST_MAKER_GAME. Para `katana game new --mechanics`: GAME_MECHANICS. Prefixos gk_, gkj_, gks_. So precisa da libc.
 * Modulo plugavel: este arquivo e a unica entrada; sem o include dele em katana.c o resto compila e roda sem as mecanicas. */
#include "studio/api.h"
#include "studio/game/json.c"
#include "studio/game/sim.c"
#include "studio/game/spec.c"
#include "studio/game/level.c"
#include "studio/game/balance.c"
#include "studio/game/export.c"

/* pedido do estudio: {"kind": "level" | "mechanics" | "balance", "game": {descricao}}; sem "game", vale o proprio pedido, com "map" no lugar de kind */
static int game_make(const StAsk *q, StGot *got) {
    GkCtx x; memset(&x, 0, sizeof x); GkMade m; memset(&m, 0, sizeof m); GkS s = {0}; int ok = 0; memset(got, 0, sizeof *got);
    GkJ *spec = gkj_parse(&x.a, q->spec ? q->spec : "{}", x.error, sizeof x.error);
    if (!spec) { snprintf(x.next, sizeof x.next, "send {\"kind\": \"level\", \"game\": {\"kind\": \"rooms\"}}"); goto end; }
    x.error[0] = 0; const GkJ *g = gkj_get(spec, "game"); GkJ *in;
    if (g && g->t == 'o') in = gkj_copy(&x.a, g); else { in = gkj_copy(&x.a, spec); if (in->t == 'o') gkj_sets(&x.a, in, "kind", gk_str(spec, "map", "rooms")); }
    if (in->t == 'o' && !gkj_get(in, "seed")) gkj_put(in, "seed", gkj_num(&x.a, (double)(q->seed & 0xffffffffu)), &x.a);
    if (!gk_in("level|mechanics|balance", q->kind)) { gk_fail(&x, "use level, mechanics or balance", "kind: unknown \"%.40s\"", q->kind); goto end; }
    if (in->t == 'o' && !strcmp(q->kind, "level") && !gkj_get(in, "levels")) gkj_seti(&x.a, in, "levels", 1);      /* maps quer uma fase; o jogo pronto do tipo traria varias, numa lista */
    if (!gkj_get(in, "things") && in->t == 'o') { GkS w = {0}; char kind[40]; snprintf(kind, sizeof kind, "%s", gk_str(in, "kind", "rooms")); GkJ *base = gk_about(&x, kind, &w); free(w.p); if (!base) goto end; in = gkj_merge(&x.a, base, in); }      /* descricao vazia ja da um jogo */
    if (!gk_build(&x, in, &m)) goto end;
    if (!strcmp(q->kind, "level")) { gkj_write(&s, gkj_len(m.levels) == 1 ? m.levels->kid : m.levels, 0); snprintf(got->note, sizeof got->note, "%d level(s) of kind %s, each with a proof that it can be finished", gkj_len(m.levels), gk_str(m.def, "kind", "")); }
    else if (!strcmp(q->kind, "balance")) { if (!m.balance) { gk_fail(&x, "use it on a game with enemies", "a puzzle has nothing to balance"); goto end; } gkj_write(&s, m.balance, 0); snprintf(got->note, sizeof got->note, "average player wins %g%% of 400 simulated campaigns of duels", gkj_get(gkj_get(m.balance, "win_rate"), "average")->d); }
    else {      /* um arquivo so: mecanicas, regras e fases, para carregar antes das regras do jogo */
        const size_t l = strlen(q->out); if (l < 3 || strcmp(q->out + l - 3, ".js")) { gk_fail(&x, "ask for a .js file", "mechanics: the output must end in .js"); goto end; }
        if (!gk_bundle(&x, &m, &s)) goto end;
        snprintf(got->note, sizeof got->note, "%d mechanics and %d level(s)", GK_NMOD, gkj_len(m.levels));
    }
    if (!(ok = gk_write(q->out, s.p, s.n))) gk_fail(&x, "check the folder", "cannot write %.200s", q->out);
end:
    if (!ok) { snprintf(got->error, sizeof got->error, "%s", x.error); snprintf(got->next, sizeof got->next, "%s", x.next); }
    free(s.p); free(m.report.p); free(x.warn.p); gk_free(&x.a); return ok;
}
#define ST_MAKER_GAME game_make, "level|mechanics|balance", "proved levels (.json), ready mechanics (.js) and simulated balance (.json)", "{\"kind\":\"level\",\"game\":{\"kind\":\"caves\",\"seed\":7}}"

/* katana game new <pasta> --mechanics <arquivo.json | texto livre> [--engine web|godot]; devolve o codigo de saida */
#define GAME_MECHANICS game_mechanics
static int game_mechanics(const char *dir, const char *title, const char *engine, const char *what) {
    GkCtx x; memset(&x, 0, sizeof x); GkMade m; memset(&m, 0, sizeof m); GkS rep = {0}, said = {0}; GkJ *in = NULL; int rc = 1; char *t = NULL;
    if (*what == '@') what++;
    const size_t l = strlen(what); const int file = l > 5 && !strcmp(what + l - 5, ".json");
    if (file) { if (!(t = gk_read(&x.a, what))) { char p[4400]; snprintf(p, sizeof p, "%s/%s", dir, what); t = gk_read(&x.a, p); } if (!t) gk_fail(&x, "give the path of a game.json, or words such as \"dungeon with quests and a shop\"", "cannot read %.200s", what); }
    else if (*what == '{') t = (char *)what;
    if (t) { in = gkj_parse(&x.a, t, x.error, sizeof x.error); if (!in) snprintf(x.next, sizeof x.next, "fix this line of the JSON"); }
    else if (!x.error[0]) { in = gk_about(&x, what, &said); if (in) printf("mechanics: %s\n", said.p); }
    if (in && in->t == 'o') {
        if (!gkj_get(in, "title")) gkj_sets(&x.a, in, "title", title);
        gks_put(&rep, "", 0);
        if (gk_build(&x, in, &m) && gk_can_export(&x, dir, engine) && gk_playtest(&x, &m, dir) && gk_export(&x, &m, dir, engine, &rep)) rc = 0;
        fputs(m.report.p, stdout); fputs(rep.p, stdout);
    } else if (in) gk_fail(&x, "start with {\"kind\": \"rooms\"}", "the description is not a JSON object");
    if (rc) fprintf(stderr, "error: %s\nnext: %s\n", x.error, x.next); else printf("game new: created %s (%s, ready mechanics). Next: katana game check %s\n", dir, !strcmp(engine, "godot") ? "Godot project" : "browser game", dir);
    free(m.report.p); free(rep.p); free(said.p); free(x.warn.p); gk_free(&x.a); return rc;
}
