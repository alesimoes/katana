/* ---------- studio/director/run.c: o projeto anda sozinho ----------
 * GameProject(op="new", city="Belo Horizonte, MG") e depois sempre GameProject(op="continue"): a ordem das etapas esta aqui, nao na cabeca do modelo.
 * Etapas: bairro (pergunta ao dono) -> lugar, personagem, carro e missao de partida -> modelos que faltam -> jogo montado e jogado. O que ja
 * esta pronto e reconhecido pelos arquivos, entao parar no meio (ou desligar a maquina) nao perde nada. O trabalho longo roda num processo a
 * parte, um por projeto (work/lock); cada chamada espera um pouco e devolve o andamento.
 * Quem faz a cidade: `studio city find <nome>` e `studio city make <saida.glb> @pedido` (docs/studio/director.md, Interfaces). */
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#endif
static void dr_step_log(const char *f, int k, int n, const char *text) { FILE *o = fopen(f, "a"); if (o) { fprintf(o, "step %d of %d: %s\n", k, n, text); fclose(o); } }
static int dr_put(DrProj *p, int type, const char *json, StB *o) { char er[200]; StJ *a = sj_parse(json, strlen(json), er, sizeof er); const int ok = a && dr_set(p, type, a, o); sj_free(a); return ok; }
static int dr_saveroot(DrProj *p) { return dr_savej(dr_path(p, "design/project.json"), p->root); }

/* 1 = o recorte da cidade esta decidido; 0 = falta o dono escolher, ou houve erro: `o` ja diz o que fazer */
static int dr_area(DrProj *p, StB *o) {
    const char *era = sj_s(p->root, "era", ""); if (*era && !*sj_s(p->root, "city", "") && !sj_get(p->root, "area_ok")) {      /* outra epoca: o lugar e inventado, inteiro, sem pergunta */
        const StMaker *m = stu_maker("realm"); if (!m) { sb_s(o, "error: this katana has no maker of other ages (module studio_era)\nnext: katana module on studio_era\n"); return 0; }
        if (strcmp(era, "medieval")) { dr_say(o, "error: era \"%.40s\" does not exist yet\nnext: GameProject(op=\"continue\", era=\"medieval\")\n", era); return 0; }
        if (!dr_main(p)) { const int pt = dr_pt(p); const char *nm = pt ? "Reino" : "Realm"; char id[48]; dr_slug(nm, id, sizeof id); StJ *q = sj_new(SJ_OBJ); sj_set(q, "name", sj_str(nm)); sj_set(q, "kind", sj_str("realm")); sj_set(q, "era", sj_str(era)); sj_set(q, "seed", sj_num((double)(stu_hash(p->dir, strlen(p->dir)) % 9000 + 1))); StB quiet = {0}; sb_add(&quiet, "", 0); const int ok = dr_set(p, DR_PLACE, q, &quiet); if (!ok) sb_s(o, quiet.p); free(quiet.p); sj_free(q); if (!ok) return 0; sj_set(p->root, "place", sj_str(id)); }
        sj_set(p->root, "area_ok", sj_bool(1)); return dr_saveroot(p);
    }
    const char *city = sj_s(p->root, "city", ""), *area = sj_s(p->root, "area", ""); if (!*city || sj_get(p->root, "area_ok")) return 1;
    if (!dr_has_city()) { sb_s(o, "error: this katana has no maker of real cities (module studio_city)\nnext: katana module on studio_city; or make an invented one: GameThing(type=\"place\", name=\"...\", kind=\"city\") and GameProject(op=\"continue\", city=\"none\")\n"); return 0; }
    char er[200], why[300]; StJ *j = dr_readj(dr_path(p, "work/city.json"), er, sizeof er); if (j && strcmp(sj_s(j, "asked", ""), city)) { sj_free(j); j = NULL; }
    if (!j) {
        const char *const a[] = {"studio", "city", "find", city, NULL}; char *t = NULL; const int ok = dr_run(a, &t); const char *b = t ? strchr(t, '{') : NULL; if (ok && b) j = sj_parse(b, strlen(b), er, sizeof er);
        if (!j || j->t != SJ_OBJ) { dr_tail(t, "error", why, sizeof why); dr_say(o, "error: the map did not find \"%s\": %s\nnext: check the name with the user (city, state) and the internet, then GameProject(op=\"continue\", city=\"...\")\n", city, why); free(t); sj_free(j); return 0; }
        free(t); sj_set(j, "asked", sj_str(city)); dr_savej(dr_path(p, "work/city.json"), j);
    }
    const StJ *l = sj_get(j, "areas"), *sz = sj_get(j, "size"), *hit = NULL; const int any = dr_word("any|qualquer|center|centre", area), two = sz && sz->kid && sz->kid->next; const double sx = two ? sz->kid->n : 0, sy = two ? sz->last->n : 0, big = fmax(sx, sy); char want[48], s[48]; dr_slug(area, want, sizeof want);
    for (const StJ *c = l ? l->kid : NULL; c && *want && !hit; c = c->next) { dr_slug(sj_s(c, "name", ""), s, sizeof s); if (!strcmp(s, want)) hit = c; }
    if (!*area && sj_len(l) > 1 && big > 1200) {
        dr_say(o, "question for the user: %s is too big for one map (%.0f x %.0f km); the game begins in one neighbourhood and others can be added later. Which one? For example:", sj_s(j, "name", city), sx / 1000, sy / 1000); int n = 0; for (const StJ *c = l->kid; c && n < 8; c = c->next, n++) dr_say(o, "%s %s", n ? "," : "", sj_s(c, "name", "?"));
        sb_s(o, "\nnext: ask the user now, and stop. With the answer: GameProject(op=\"continue\", area=\"...\"); if the user has no preference, area=\"any\"\n"); sj_free(j); return 0;
    }
    if (any && l && l->kid) hit = l->kid;
    const char *an = hit ? sj_s(hit, "name", area) : any ? "" : area; StJ *q = sj_new(SJ_OBJ), *v = sj_new(SJ_ARR); StB r = {0}; dr_say(&r, "%s%s%s", an, *an ? ", " : "", city); sj_set(q, "name", sj_str(*an ? an : city)); sj_set(q, "real", sj_str(r.p)); free(r.p);
    for (int i = 0; i < 3; i++) sj_push(v, sj_num(i == 1 ? 0 : 600));
    sj_set(q, "size", v); const StJ *ce = sj_get(hit ? hit : *an ? NULL : j, "center"); if (ce) sj_set(q, "center", sj_copy(ce));
    char id[48]; dr_slug(*an ? an : city, id, sizeof id); StB quiet = {0}; sb_add(&quiet, "", 0); const int ok = dr_set(p, DR_PLACE, q, &quiet); if (!ok) sb_s(o, quiet.p); free(quiet.p); sj_free(q); sj_free(j); if (!ok) return 0;
    sj_set(p->root, "place", sj_str(id)); sj_set(p->root, "area_ok", sj_bool(1)); return dr_saveroot(p);
}
/* o minimo para a cidade ja ser jogavel; o dono troca tudo depois */
static void dr_starter(DrProj *p, StB *o) {
    const int pt = dr_pt(p); StB q = {0}; sb_add(&q, "", 0); int n = 0; if (!dr_main(p)) { free(q.p); return; }
    if (dr_isera(dr_main(p))) {      /* sem carro nem roupa de hoje; a missao anda pelos pontos que a cena traz */
        if (!dr_player(p)) { dr_put(p, DR_CHAR, pt ? "{\"name\":\"Protagonista\",\"role\":\"player\",\"look\":\"homem de 28 anos, corpo atletico, cabelo castanho curto, barba curta, camisa creme de manga comprida, calca marrom e botas marrons\"}" : "{\"name\":\"Hero\",\"role\":\"player\",\"look\":\"28-year-old man, athletic body, short brown hair, short beard, cream long-sleeve shirt, brown trousers and brown boots\"}", &q); n++; }
        if (!p->t[DR_MISS]->kid && !strcmp(dr_placekind(dr_main(p)), "realm")) {
            const int alone = sj_len(p->t[DR_CHAR]) <= 1; char m[2000];      /* uma missao inteira, com fala, busca, luta e volta: ja e um jogo do comeco ao fim */
            if (alone) {
                dr_put(p, DR_CHAR, pt ? "{\"name\":\"Taverneiro\",\"role\":\"friend\",\"at\":\"tavern\",\"look\":\"homem de 50 anos, corpo forte, cabelo grisalho curto, barba, camisa branca, calca marrom e botas marrons\"}" : "{\"name\":\"Innkeeper\",\"role\":\"friend\",\"at\":\"tavern\",\"look\":\"50-year-old man, strong body, short gray hair, beard, white shirt, brown trousers and brown boots\"}", &q);
                dr_put(p, DR_CHAR, pt ? "{\"name\":\"Bandido\",\"role\":\"enemy\",\"count\":2,\"health\":60,\"weapon\":\"espada\",\"at\":\"drawbridge\",\"look\":\"homem de 35 anos, corpo forte, cabelo preto curto, barba, camisa preta, calca marrom e botas pretas\"}" : "{\"name\":\"Bandit\",\"role\":\"enemy\",\"count\":2,\"health\":60,\"weapon\":\"sword\",\"at\":\"drawbridge\",\"look\":\"35-year-old man, strong body, short black hair, beard, black shirt, brown trousers and black boots\"}", &q);
                dr_put(p, DR_CHAR, pt ? "{\"name\":\"Aldeã\",\"role\":\"civil\",\"count\":5,\"at\":\"market\",\"look\":\"mulher de 30 anos, corpo medio, cabelo castanho longo, camisa bege de manga comprida, calca marrom e botas marrons\"}" : "{\"name\":\"Villager\",\"role\":\"civil\",\"count\":5,\"at\":\"market\",\"look\":\"30-year-old woman, average body, long brown hair, beige long-sleeve shirt, brown trousers and brown boots\"}", &q);
                dr_put(p, DR_ITEM, pt ? "{\"name\":\"Espada\",\"kind\":\"weapon\",\"look\":\"espada longa de aco\"}" : "{\"name\":\"Sword\",\"kind\":\"weapon\",\"look\":\"long steel sword\"}", &q);
                snprintf(m, sizeof m, "%s", pt ?
                    "{\"title\":\"A ponte tomada\",\"hour\":16,\"money\":50,\"steps\":["
                    "{\"do\":\"talk\",\"to\":\"taverneiro\",\"say\":[\"taverneiro: Forasteiro, dois bandidos tomaram a ponte do castelo.\",\"player: E ninguém os enfrentou?\",\"taverneiro: Ninguém tem coragem. Há uma espada na ferraria. Pegue-a e livre o caminho.\"]},"
                    "{\"do\":\"get\",\"item\":\"espada\",\"at\":\"smithy\",\"text\":\"Pegue a espada na ferraria\"},"
                    "{\"do\":\"defeat\",\"who\":\"bandido\",\"count\":2,\"at\":\"drawbridge\",\"text\":\"Livre a ponte dos bandidos\"},"
                    "{\"do\":\"go\",\"to\":\"great_hall\",\"text\":\"Vá ao salão do castelo\",\"say\":[\"narrator: O salão está em paz outra vez. O senhor do castelo manda uma bolsa de moedas para quem limpou a ponte.\"]},"
                    "{\"do\":\"talk\",\"to\":\"taverneiro\",\"text\":\"Volte e conte ao taverneiro\",\"say\":[\"player: A ponte está livre.\",\"taverneiro: O reino deve a você, forasteiro. Hoje a comida é por minha conta.\"]}]}" :
                    "{\"title\":\"The taken bridge\",\"hour\":16,\"money\":50,\"steps\":["
                    "{\"do\":\"talk\",\"to\":\"innkeeper\",\"say\":[\"innkeeper: Stranger, two bandits took the bridge of the castle.\",\"player: And nobody faced them?\",\"innkeeper: Nobody dares. There is a sword at the smithy. Take it and clear the way.\"]},"
                    "{\"do\":\"get\",\"item\":\"sword\",\"at\":\"smithy\",\"text\":\"Take the sword at the smithy\"},"
                    "{\"do\":\"defeat\",\"who\":\"bandit\",\"count\":2,\"at\":\"drawbridge\",\"text\":\"Clear the bridge of bandits\"},"
                    "{\"do\":\"go\",\"to\":\"great_hall\",\"text\":\"Go to the great hall of the castle\",\"say\":[\"narrator: The hall is at peace again. The lord of the castle sends a purse of coins to whoever cleared the bridge.\"]},"
                    "{\"do\":\"talk\",\"to\":\"innkeeper\",\"text\":\"Go back and tell the innkeeper\",\"say\":[\"player: The bridge is clear.\",\"innkeeper: The realm owes you, stranger. Today the food is on me.\"]}]}");
            } else snprintf(m, sizeof m, "{\"title\":\"%s\",\"steps\":[{\"do\":\"go\",\"to\":\"gate\"},{\"do\":\"go\",\"to\":\"great_hall\"}]}", pt ? "Primeiros passos" : "First steps");
            if (dr_put(p, DR_MISS, m, &q)) { sj_set(p->root, "starter", sj_str(alone ? pt ? "a_ponte_tomada" : "the_taken_bridge" : pt ? "primeiros_passos" : "first_steps")); dr_saveroot(p); } n++;
        }
        if (n) sb_s(o, "started with a plain hero and one whole mission (an innkeeper, a sword at the smithy, two bandits on the bridge, the castle hall): it is a complete small game; a story of the user takes its place\n");
        free(q.p); return;
    }
    if (!dr_player(p)) { dr_put(p, DR_CHAR, pt ? "{\"name\":\"Protagonista\",\"role\":\"player\",\"look\":\"homem de 30 anos, corpo medio, cabelo preto curto, camiseta cinza, jeans azul e tenis\"}" : "{\"name\":\"Hero\",\"role\":\"player\",\"look\":\"30-year-old man, average body, short black hair, gray t-shirt, blue jeans and sneakers\"}", &q); n++; }
    if (!p->t[DR_MISS]->kid) {
        if (!p->t[DR_CAR]->kid) dr_put(p, DR_CAR, pt ? "{\"name\":\"Carro\",\"look\":\"hatch prata\"}" : "{\"name\":\"Car\",\"look\":\"silver hatch\"}", &q);
        char m[300]; snprintf(m, sizeof m, "{\"title\":\"%s\",\"steps\":[{\"do\":\"go\",\"to\":\"%s\"}]}", pt ? "Primeiros passos" : "First steps", p->t[DR_CAR]->kid ? p->t[DR_CAR]->kid->k : "");
        if (dr_put(p, DR_MISS, m, &q)) { sj_set(p->root, "starter", sj_str(pt ? "primeiros_passos" : "first_steps")); dr_saveroot(p); } n++;
    }
    if (n) sb_s(o, "started with a plain hero, a car and one small mission, only so that the place can be played; the user's story takes their place\n");
    free(q.p);
}
static int dr_newer(const char *a, const char *b) {      /* a foi gravado depois de b, ou b nao existe */
    struct stat x, y; if (stat(b, &y)) return 1;
    if (stat(a, &x)) return 0;
    if (x.st_mtime == y.st_mtime) return x.st_mtim.tv_nsec > y.st_mtim.tv_nsec;
    return x.st_mtime > y.st_mtime;
}
static int dr_stale(DrProj *p) {      /* o jogo montado e mais velho que o projeto? */
    char g[4500]; snprintf(g, sizeof g, "%s", dr_path(p, "work/built")); if (dr_newer(dr_path(p, "design/project.json"), g)) return 1;
    for (int t = 0; t < DR_NTYPE; t++) { char d[100]; snprintf(d, sizeof d, "design/%s", DR_TYPES[t].dir); if (dr_newer(dr_path(p, d), g)) return 1; for (const StJ *c = p->t[t]->kid; c; c = c->next) if (dr_newer(dr_def(p, t, c->k), g) || (t <= DR_ITEM && dr_newer(dr_glb(p, c->k), g))) return 1; }
    return 0;
}
static int dr_todo(DrProj *p, int t, const StJ *c) {      /* o que falhou com este mesmo pedido nao e refeito sozinho; o lugar principal sempre tenta: sem ele nao ha jogo */
    if (t == DR_ITEM && !sj_get(c, "model")) return 0;
    if (dr_state(p, t, c) == DA_READY) return 0;
    if (c == dr_main(p)) return 1;
    char *old = stu_slurp(dr_failfile(p, c->k), NULL); if (!old) return 1; StJ *q = dr_request(t, c); StB b = {0}; sj_write(&b, q, 0); const int same = !strncmp(old, b.p, b.n); free(old); free(b.p); sj_free(q); return !same;
}
static int dr_count(DrProj *p) { int n = 0; for (int t = 0; t <= DR_ITEM; t++) for (const StJ *c = p->t[t]->kid; c; c = c->next) n += dr_todo(p, t, c); return n + (n || dr_stale(p)); }
static int dr_worker(const char *dir) {      /* todas as etapas em ordem; stdout e o relatorio, work/log o andamento. O projeto e relido a cada etapa: pode mudar no meio */
    DrProj p; char lg[2200], note[700], line[900]; int k = 0, rc = 0; snprintf(lg, sizeof lg, "%s/work/log", dir); g_dr_log = lg;
    for (int more = 1; more && !rc && k < 500; ) {
        more = 0; if (!dr_open(&p, dir)) { printf("error: %s\n", p.bad); dr_close(&p); rc = 1; break; } const StJ *mp = dr_main(&p), *c = NULL; int t = DR_PLACE; if (mp && dr_todo(&p, DR_PLACE, mp)) c = mp;
        for (int i = 0; i <= DR_ITEM && !c; i++) for (const StJ *q = p.t[i]->kid; q && !c; q = q->next) if (dr_todo(&p, i, q)) { c = q; t = i; }
        if (c) {
            k++; more = 1; snprintf(line, sizeof line, "making the %s %.200s", DR_TYPES[t].name, dr_label(c, c->k)); dr_step_log(lg, k, k - 1 + dr_count(&p), line); note[0] = 0; const int r = dr_make1(&p, t, c, note, sizeof note); printf("%s %s: %s%s\n", DR_TYPES[t].name, c->k, r > 0 ? "" : r < 0 ? "stays a stand-in: " : "FAILED: ", note);
            { char pic[200]; snprintf(pic, sizeof pic, "assets/%s/%s-1.png", c->k, c->k); if (r > 0 && t == DR_PLACE && !access(dr_path(&p, pic), F_OK)) printf("pictures of the place to show the user: %s\n", dr_path(&p, pic)); } fflush(stdout);
            if (r > 0) remove(dr_failfile(&p, c->k)); else { StJ *q = dr_request(t, c); dr_savej(dr_failfile(&p, c->k), q); sj_free(q); if (c == mp) { rc = 1; printf("next: tell the user what the line above says. When it is solved: GameProject(op=\"continue\"); what was already downloaded or made is kept\n"); } }
        } else if (dr_stale(&p)) {
            more = 1; k++; dr_step_log(lg, k, k, "building the game and playing it from beginning to end"); stu_save(dr_path(&p, "work/building"), "", 0); StJ *g = dr_compile(&p); StB o = {0}; sb_add(&o, "", 0); const int ok = g && dr_export(&p, g, &o); int r = 1; sj_free(g); sb_s(&o, p.msg.p); fputs(o.p, stdout); fflush(stdout); free(o.p); if (ok) r = dr_play_test(&p);
            printf("project build: %s\n", dr_verdict(ok, r)); if (r == 1) { rc = 1; printf("next: correct what the first error above says, then GameProject(op=\"continue\")\n"); }
            else { char from[4500]; snprintf(from, sizeof from, "%s", dr_path(&p, "work/building")); if (rename(from, dr_path(&p, "work/built"))) rc = 1; }      /* a hora e a do inicio: o que mudou durante a montagem monta de novo */
        }
        dr_land_free(); dr_close(&p);
    }
    g_dr_log = NULL; fflush(stdout); return rc;
}
static void dr_story_next(DrProj *p, StB *o) {
    if (sj_get(p->root, "starter")) sb_s(o, "This is already a whole game, with its mission played to the end. Call no more tools in this answer: a story is only written after the user says which one\n");
    sb_s(o, "next: tell the user the game is ready and how to play: "); dr_open_how(p, o);
    if (sj_get(p->root, "starter")) sb_s(o, ", and ask what the story should be: who is the hero, what does he want, who is in the way. When the user answers, record it with GameThing and GameMission, one call each, then GameProject(op=\"continue\")\n"); else sb_s(o, ", and ask what comes next: a mission, a person, a place, another neighbourhood. Record it, then GameProject(op=\"continue\")\n");
}
static int dr_locked(const DrProj *p) {      /* ha um trabalho em curso neste projeto? */
#ifdef _WIN32
    (void)p; return 0;
#else
    const int fd = open(dr_path(p, "work/lock"), O_RDWR | O_CREAT | O_CLOEXEC, 0644); if (fd < 0) return 0; const int busy = flock(fd, LOCK_EX | LOCK_NB) != 0; close(fd); return busy;
#endif
}
static int dr_continue(DrProj *p, StB *o) {
    char out[4500], lg[4500], res[4500]; snprintf(out, sizeof out, "%s", dr_path(p, "work/report")); snprintf(lg, sizeof lg, "%s", dr_path(p, "work/log")); snprintf(res, sizeof res, "%s", dr_path(p, "work/result")); mkdir_parents(out); int rc = 0;
    if (!dr_locked(p) && access(lg, F_OK)) {      /* o log existe do comeco do trabalho ate o relatorio ser entregue */
        if (!dr_area(p, o)) return !strncmp(o->p, "error", 5);
        if (!dr_main(p)) { dr_next(p, o); return 0; }
        dr_starter(p, o); dr_check(p); if (p->nerr && dr_state(p, DR_PLACE, dr_main(p)) != DA_NONE) { dr_say(o, "%snext: correct the first error above, then GameProject(op=\"continue\")\n", p->msg.p); return 1; }
        if (!dr_count(p)) { sb_s(o, "nothing to do: everything is made and the game is built\n"); dr_story_next(p, o); return 0; }
        remove(res); fputs(o->p, stdout); fflush(stdout); o->n = 0; o->p[0] = 0;
#ifdef _WIN32
        rc = dr_worker(p->dir); remove(lg); if (!rc) dr_story_next(p, o); return rc;
#else
        const int lock = open(dr_path(p, "work/lock"), O_RDWR | O_CREAT | O_CLOEXEC, 0644); if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) { sb_s(o, "error: cannot start the work in this folder\n"); return 1; }
        stu_save(lg, "", 0); const pid_t pid = fork(); if (pid < 0) { close(lock); remove(lg); sb_s(o, "error: cannot start the work\n"); return 1; }
        if (!pid) { setsid(); const int nul = open("/dev/null", O_RDONLY), f = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (nul >= 0) dup2(nul, 0); if (f >= 0) { dup2(f, 1); dup2(f, 2); } const int r = dr_worker(p->dir); stu_save(res, r ? "1\n" : "0\n", 2); _exit(r); }      /* o cadeado cai com o processo */
        close(lock);
#endif
    }
#ifndef _WIN32
    const char *w = getenv("KATANA_PROJECT_WAIT"); const double lim = w ? atof(w) : 90; char was[300] = "";
    for (double t = 0; t < lim && dr_locked(p); t += .2) {
        usleep(200000); if (lim <= 90 || fmod(t, 5) >= .2) continue;      /* espera longa: cada passo novo aparece na tela */
        char *l = stu_slurp(lg, NULL), now[300] = ""; for (const char *q = l; q && *q; ) { const size_t n = strcspn(q, "\n"); if (!strncmp(q, "step ", 5)) snprintf(now, sizeof now, "%.*s", (int)n, q); q += n; if (*q) q++; } free(l);
        if (now[0] && strcmp(now, was)) { printf("[%s]\n", now); fflush(stdout); snprintf(was, sizeof was, "%s", now); }
    }
#endif
    if (dr_locked(p)) {
        char *l = stu_slurp(lg, NULL), head[900] = "starting", last[300] = ""; for (char *q = l; q && *q; ) { const int n = (int)strcspn(q, "\n"); if (!strncmp(q, "step ", 5)) { snprintf(head, sizeof head, "%.*s", n, q); last[0] = 0; } else if (n) snprintf(last, sizeof last, "%.*s", n, q); q += n; if (*q) q++; } free(l);
        dr_say(o, "working, %s%s%s\nnext: tell the user this progress in one short line, then GameProject(op=\"continue\") to go on waiting. It goes on by itself even if the conversation closes\n", head, *last ? ": " : "", last); return 0;
    }
    size_t n = 0; char *r = stu_slurp(out, &n), *q = stu_slurp(res, NULL); rc = !q || q[0] != '0'; if (r) { const char *s = r; if (n > 4000) { s = r + n - 4000; s += strcspn(s, "\n"); } sb_s(o, s); }
    if (!q) sb_s(o, "\nerror: the work stopped before the end (machine turned off, or out of memory)\nnext: GameProject(op=\"continue\") goes on from where it stopped\n");
    free(r); free(q); remove(res); remove(lg); if (!rc) dr_story_next(p, o); return rc;
}
