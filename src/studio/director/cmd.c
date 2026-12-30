/* ---------- studio/director/cmd.c: katana studio project ... ---------- */
static const char DR_HELP[] =
"katana studio project <operation> <folder> [...]\n"
"  continue <folder> ['{\"city\":\"...\",\"area\":\"...\"}']   does all that is missing, in order: city, people, cars, game; each call says how far it is\n"
"  new <folder> ['{\"title\":\"...\",\"about\":\"...\",\"language\":\"pt\"}']      starts a project, or changes these keys\n"
"  set <folder> <place|character|vehicle|item|chapter|mission> <JSON | @file>   creates or changes one thing; null removes a key\n"
"  remove <folder> <name>          show <folder> [name]          check <folder>\n"
"  make <folder> [name]            makes the 3D models that are missing or whose description changed\n"
"  build <folder> [--no-test]      writes the game for its target and plays it without a screen, when the engine is on the machine\n"
"  target: godot (default), web (a browser, nothing to install) or unreal; a key of new, continue and build, one or several: '{\"target\":\"web, unreal\"}'\n"
"  test <folder>                   plays the game that was built          fivem <folder>   writes the missions as a FiveM resource\n";
static int dr_open_issues(DrProj *p, StB *o, int most) {      /* o que ainda falta, sem ser erro do comando */
    dr_check(p); int n = 0; for (const char *q = p->msg.p; *q; ) { const size_t l = strcspn(q, "\n"); if (n++ < most) dr_say(o, "  %.*s\n", (int)l, q); q += l; if (*q) q++; } if (n > most) dr_say(o, "  ... and %d more: GameProject(op=\"check\")\n", n - most); return n;
}
static void dr_next(DrProj *p, StB *o) {      /* a proxima acao util */
    int none = 0, old = 0; const StJ *mp = dr_main(p); const char *first = ""; for (int t = 0; t <= DR_ITEM; t++) for (const StJ *c = p->t[t]->kid; c; c = c->next) { const int s = dr_state(p, t, c); if (s == DA_NONE && t != DR_ITEM) { if (!none++) first = c->k; } else if (s == DA_OLD) { if (!old++ && !none) first = c->k; } }
    if (!sj_len(p->t[DR_PLACE])) sb_s(o, "next: create the main place: GameThing(type=\"place\", name=\"...\", kind=\"city\")\n");
    else if (!dr_player(p)) sb_s(o, "next: create who the user plays: GameThing(type=\"character\", name=\"...\", role=\"player\", look=\"age, body, hair, clothes\")\n");
    else if (!sj_len(p->t[DR_MISS])) sb_s(o, "next: create the first mission: GameMission(title=\"...\", giver=\"...\", steps=[...])\n");
    else if (p->nerr) sb_s(o, "next: fix the first error above\n");
    else if (none + old && ((void)(mp && dr_state(p, DR_PLACE, mp) != DA_READY ? first = mp->k : first), 1)) dr_say(o, "next: GameProject(op=\"continue\") makes the %d model(s) that are missing (first %s) and builds the game; or go on adding things before that\n", none + old, first);
    else sb_s(o, "next: GameProject(op=\"continue\") builds and plays the game\n");
}
static void dr_canon(const DrProj *p, StJ *t, const char *key, unsigned want) { StJ *v = sj_get(t, key); if (v && v->t == SJ_STR) { const StJ *f = dr_find(p, v->s, want, NULL); if (f) sj_set(t, key, sj_str(f->k)); } else if (v && v->t == SJ_ARR && want == DR_M(DR_MISS)) for (StJ *c = v->kid; c; c = c->next) if (c->t == SJ_STR) { const StJ *f = dr_find(p, c->s, want, NULL); if (f) { free(c->s); c->s = sj_dup(f->k); } } }
/* o que uma missao ja citava pelo nome passa a ter o id do que acabou de nascer */
static void dr_named(DrProj *p, int type) {
    const char *const key = type == DR_CHAP ? "chapter" : type == DR_CHAR ? "giver" : NULL; if (!key) return;
    for (StJ *m = p->t[DR_MISS]->kid; m; m = m->next) { char was[200]; snprintf(was, sizeof was, "%s", sj_s(m, key, "")); if (!*was) continue; dr_canon(p, m, key, DR_M(type)); if (strncmp(was, sj_s(m, key, ""), sizeof was - 1)) dr_savej(dr_def(p, DR_MISS, m->k), m); }
}
static int dr_set(DrProj *p, int type, const StJ *a, StB *o) {
    char id[48], er[600] = ""; const char *said = sj_s(a, "id", NULL), *name = sj_s(a, "name", NULL); if (!name) name = sj_s(a, "title", NULL); const StJ *f = said || name ? dr_find(p, said ? said : name, DR_M(type), NULL) : NULL;
    if (f) snprintf(id, sizeof id, "%s", f->k); else dr_slug(said ? said : name ? name : "", id, sizeof id);
    if (!id[0]) { dr_say(o, "error: give a %s\nnext: %s\n", type >= DR_CHAP ? "title" : "name", type == DR_MISS ? "GameMission(title=\"The letter\", steps=[...])" : type == DR_CHAP ? "GameChapter(title=\"The return\")" : "GameThing(type=\"character\", name=\"Maria\", role=\"friend\", look=\"...\")"); return 0; }
    for (int i = 0; i < DR_NTYPE; i++) if (i != type && sj_get(p->t[i], id)) { dr_say(o, "error: \"%s\" is already the name of a %s\nnext: use another name, or id=\"%s_%s\"\n", id, DR_TYPES[i].name, id, DR_TYPES[type].name); return 0; }
    const char *st = sj_s(p->root, "starter", ""); if (type == DR_MISS && *st && strcmp(st, id)) { remove(dr_def(p, DR_MISS, st)); sj_del(p->t[DR_MISS], st); sj_del(p->root, "starter"); dr_savej(dr_path(p, "design/project.json"), p->root); }      /* a primeira missao de verdade toma o lugar da de partida */
    const int fresh = f == NULL; if (fresh && strlen(id) > 40) id[40] = 0; StJ *t = fresh ? sj_new(SJ_OBJ) : sj_copy(f);
    for (const StJ *c = a->kid; c && !*er; c = c->next) {
        const char *k = c->k; if (dr_word("id|type|folder|op|remove", k)) continue; if (type >= DR_CHAP && !strcmp(k, "name")) k = "title"; if (type < DR_CHAP && !strcmp(k, "title")) k = "name"; if (type < DR_CHAP && !strcmp(k, "description")) k = "look"; if (type >= DR_CHAP && dr_word("description|about", k)) k = "text";
        if (c->t == SJ_NULL || (c->t == SJ_STR && !*c->s && strcmp(k, "after"))) { sj_del(t, k); continue; }
        const char *fm = dr_fmt(type, k); if (!fm) { if (DR_TYPES[type].open) { sj_set(t, k, dr_unwrap(c)); continue; } char keys[400]; dr_keys(type, keys, sizeof keys); snprintf(er, sizeof er, "a %s has no \"%.40s\"\nnext: use: %s", DR_TYPES[type].name, k, keys); break; }
        StJ *v = dr_field(p, k, fm, c, er, sizeof er); if (v) sj_set(t, k, v);
    }
    if (*er) { dr_say(o, "error: %s %s: %s\nNothing was saved.\n", DR_TYPES[type].name, id, er); sj_free(t); return 0; }
    dr_canon(p, t, "place", DR_M(DR_PLACE)); dr_canon(p, t, "in", DR_M(DR_PLACE)); dr_canon(p, t, "giver", DR_M(DR_CHAR)); dr_canon(p, t, "chapter", DR_M(DR_CHAP)); dr_canon(p, t, "after", DR_M(DR_MISS)); if (type != DR_MISS && type != DR_CHAP) dr_canon(p, t, "at", DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM));
    if (type == DR_CHAR && !sj_get(t, "role")) sj_set(t, "role", sj_str(dr_player(p) ? "friend" : "player"));
    if (type == DR_CHAR && !strcmp(sj_s(t, "role", ""), "player")) for (const StJ *c = p->t[DR_CHAR]->kid; c; c = c->next) if (!strcmp(sj_s(c, "role", ""), "player") && strcmp(c->k, id)) { dr_say(o, "error: %s is already the player\nnext: change %s first: GameThing(type=\"character\", id=\"%s\", role=\"friend\")\n", c->k, c->k, c->k); sj_free(t); return 0; }
    if (type >= DR_CHAP && !sj_get(t, "order")) { double m = 0; for (const StJ *c = p->t[type]->kid; c; c = c->next) if (sj_d(c, "order", 0) > m) m = sj_d(c, "order", 0); sj_set(t, "order", sj_num(m + 10)); }
    if (type == DR_MISS) {
        if (!sj_get(t, "chapter")) { if (!p->t[DR_CHAP]->kid) { StJ *c = sj_new(SJ_OBJ); sj_set(c, "title", sj_str(dr_pt(p) ? "Capitulo 1" : "Chapter 1")); sj_set(c, "order", sj_num(10)); if (!dr_savej(dr_def(p, DR_CHAP, "chapter_1"), c)) { sj_free(c); goto disk; } sj_set(p->t[DR_CHAP], "chapter_1", c); } sj_set(t, "chapter", sj_str(p->t[DR_CHAP]->last->k)); }
        if (!sj_get(t, "after")) { StJ *l = sj_new(SJ_ARR); const StJ *b = NULL; const int ci = dr_index(p->t[DR_CHAP], sj_s(t, "chapter", "")); for (const StJ *c = p->t[DR_MISS]->kid; c; c = c->next) { const int k = dr_index(p->t[DR_CHAP], sj_s(c, "chapter", "")); if (strcmp(c->k, id) && (k < ci || (k == ci && sj_d(c, "order", 0) < sj_d(t, "order", 0)))) b = c; } if (b) sj_push(l, sj_str(b->k)); sj_set(t, "after", l); }
    }
    if (0) { disk: dr_say(o, "error: cannot write in %s/design\n", p->dir); sj_free(t); return 0; }
    if (!dr_savej(dr_def(p, type, id), t)) goto disk;
    if (type == DR_PLACE && !dr_find(p, sj_s(p->root, "place", ""), DR_M(DR_PLACE), NULL)) { sj_set(p->root, "place", sj_str(id)); dr_savej(dr_path(p, "design/project.json"), p->root); }
    sj_set(p->t[type], id, t); if (fresh) dr_named(p, type); dr_order(p); dr_say(o, "%s %s %s", fresh ? "created" : "changed", DR_TYPES[type].name, id);
    if (type == DR_CHAR) dr_say(o, ", role %s", sj_s(t, "role", "")); if (type == DR_PLACE) dr_say(o, ", %s", dr_placekind(t)); if (type == DR_MISS) { dr_say(o, ", chapter %s, %ld step(s)", sj_s(t, "chapter", ""), sj_len(sj_get(t, "steps"))); const StJ *l = sj_get(t, "after"); if (l && l->kid) { sb_s(o, ", after"); for (const StJ *c = l->kid; c; c = c->next) dr_say(o, " %s", c->s); } }
    sb_s(o, "\n");
    if (type <= DR_ITEM && dr_state(p, type, t) == DA_OLD) dr_say(o, "its model was made from another description: GameProject(op=\"make\", only=\"%s\") makes it again\n", id);
    StB is = {0}; if (dr_open_issues(p, &is, 5)) dr_say(o, "still open:\n%s", is.p); free(is.p); dr_next(p, o); return 1;
}
static void dr_show(DrProj *p, const char *only, StB *o) {
    if (*only) { int ty = 0; const StJ *f = dr_find(p, only, 0, &ty); if (!f) { dr_say(o, "error: there is nothing named \"%s\"; %s\n", only, dr_ids(p, DR_ANY, only)); return; } StB j = {0}; sj_write(&j, f, 0); dr_say(o, "%s %s: %s\n", DR_TYPES[ty].name, f->k, j.p); free(j.p); return; }
    static const char *const S[] = {"no model yet", "description changed", "ready"}; const StJ *mp = dr_main(p); dr_say(o, "game: %s (%s, %s)\n", sj_s(p->root, "title", "?"), p->dir, dr_pt(p) ? "pt" : "en"); if (*sj_s(p->root, "about", "")) dr_say(o, "about: %s\n", sj_s(p->root, "about", ""));
    for (int t = 0; t <= DR_ITEM; t++) { if (!p->t[t]->kid) continue; dr_say(o, "%s:\n", DR_TYPES[t].dir); for (const StJ *c = p->t[t]->kid; c; c = c->next) { dr_say(o, "  %s \"%s\"", c->k, dr_label(c, c->k)); if (t == DR_PLACE) dr_say(o, ", %s%s", dr_placekind(c), c == mp ? ", main" : ""); if (t == DR_CHAR) dr_say(o, ", %s", sj_s(c, "role", "friend")); if (sj_s(c, "place", NULL)) dr_say(o, ", in %s", sj_s(c, "place", "")); dr_say(o, " [%s]\n", S[dr_state(p, t, c)]); } }
    if (p->t[DR_CHAP]->kid) sb_s(o, "story:\n");
    for (const StJ *h = p->t[DR_CHAP]->kid; h; h = h->next) { dr_say(o, "  chapter %s \"%s\"%s%s\n", h->k, dr_label(h, h->k), sj_get(h, "when") ? ", " : "", sj_s(h, "when", ""));
        for (const StJ *m = p->t[DR_MISS]->kid; m; m = m->next) if (!strcmp(sj_s(m, "chapter", ""), h->k)) { dr_say(o, "    %s \"%s\"", m->k, dr_label(m, m->k)); if (sj_get(m, "giver")) dr_say(o, " from %s", sj_s(m, "giver", "")); sb_s(o, ":"); for (const StJ *s = sj_get(m, "steps") ? sj_get(m, "steps")->kid : NULL; s; s = s->next) { const int d = dr_step(sj_s(s, "do", "")); const StJ *v = d >= 0 ? sj_get(s, DR_STEPS[d].key) : NULL; dr_say(o, "%s %s", s == sj_get(m, "steps")->kid ? "" : ",", sj_s(s, "do", "?")); if (v && d != DS_CHOOSE) { StB j = {0}; if (v->t == SJ_STR) sb_s(&j, v->s); else sj_write(&j, v, -1); dr_say(o, " %s", j.p); free(j.p); } if (sj_d(s, "count", 0) > 1) dr_say(o, " x%g", sj_d(s, "count", 0)); }
            const StJ *a = sj_get(m, "after"), *i = sj_get(m, "if"); if (a && a->kid) { sb_s(o, " | after"); for (const StJ *c = a->kid; c; c = c->next) dr_say(o, " %s", c->s); if (sj_d(m, "any", 0)) sb_s(o, " (any)"); } if (i && i->kid) { sb_s(o, " | if"); for (const StJ *c = i->kid; c; c = c->next) dr_say(o, " %s", c->s); } sb_s(o, "\n"); } }
    StB is = {0}; const int n = dr_open_issues(p, &is, 8); if (n) dr_say(o, "check: %d error(s), %d warning(s)\n%s", p->nerr, p->nwarn, is.p); else sb_s(o, "check: ok\n"); free(is.p); dr_next(p, o);
}
static int dr_makeall(DrProj *p, const char *only) {
    int made = 0, kept = 0, pend = 0, bad = 0, seen = 0; char note[700];
    for (int t = 0; t <= DR_ITEM; t++) for (const StJ *c = p->t[t]->kid; c; c = c->next) {
        if (*only && dr_find(p, only, DR_M(t), NULL) != c) continue; seen++; const int s = dr_state(p, t, c); if (s == DA_READY && !*only) { kept++; continue; } if (s == DA_READY) { printf("%s: ready, and its description did not change. To get another one, change look or seed\n", c->k); kept++; continue; }
        if (isatty(2)) fprintf(stderr, "making %s %s...\n", DR_TYPES[t].name, c->k); note[0] = 0; const int r = dr_make1(p, t, c, note, sizeof note); printf("%s %s: %s%s\n", DR_TYPES[t].name, c->k, r > 0 ? "" : r < 0 ? "pending: " : "FAILED: ", note); fflush(stdout); if (r > 0) made++; else if (r < 0) pend++; else bad++; }
    if (!seen) { if (*only) fprintf(stderr, "error: there is no place, character, vehicle or item named \"%s\"; %s\n", only, dr_ids(p, 0xf, only)); else fprintf(stderr, "error: the project has nothing to make yet\nnext: GameThing(type=\"place\", name=\"...\", kind=\"city\")\n"); return 1; }
    printf("project make: %d made, %d already ready, %d pending, %d failed\n%s\n", made, kept, pend, bad, bad ? "next: correct what the FAILED line says and call make again; what is ready is not repeated" : "next: GameProject(op=\"build\")"); return bad ? 1 : 0;
}
#include "studio/director/run.c"
static int dr_main_cmd(int argc, char **argv) {
    if (argc < 1 || !strcmp(argv[0], "help") || argc < 2) { fputs(DR_HELP, argc ? stdout : stderr); return argc == 1 && !strcmp(argv[0], "help") ? 0 : 2; }
    const char *op = argv[0]; char dir[2100], why[700], er[200] = ""; DrProj p; StB o = {0}; sb_add(&o, "", 0); int rc = 0, at = 2; StJ *a = NULL; if (!dr_word("new|continue|set|remove|show|check|make|build|test|fivem", op)) { fprintf(stderr, "error: \"%.40s\" is not an operation\n%s", op, DR_HELP); return 2; }
    if (!dr_folder(argv[1], dir, sizeof dir, why, sizeof why)) { fprintf(stderr, "error: %s\n", why); return 1; }
    int type = -1; if (!strcmp(op, "set")) { type = argc > 2 ? dr_type(argv[2]) : -1; if (type < 0) { fprintf(stderr, "error: type must be place, character, vehicle, item, chapter or mission\n"); return 1; } at = 3; }
    const int go = !strcmp(op, "continue"); if (!strcmp(op, "set") || !strcmp(op, "new") || go || (!strcmp(op, "build") && argc > 2 && argv[2][0] != '-')) { const char *t = argc > at ? argv[at] : "{}"; size_t n = strlen(t); char *own = NULL; if (*t == '@' && !(t = own = stu_slurp(t + 1, &n))) { fprintf(stderr, "error: cannot read %s\n", argv[at] + 1); return 1; } a = sj_parse(t, n, er, sizeof er); free(own); if (!a || a->t != SJ_OBJ) { fprintf(stderr, "error: the fields are not a JSON object: %s\n", er); sj_free(a); return 1; } }
    if (!strcmp(op, "new")) {
        const int again = dr_open(&p, dir); if (!again && p.root == NULL && !access(dr_path(&p, "design/project.json"), F_OK)) { fprintf(stderr, "error: %s\n", p.bad); sj_free(a); return 1; } if (!again) { p.root = sj_new(SJ_OBJ); sj_set(p.root, "format", sj_num(1)); const char *l = getenv("LANG"); sj_set(p.root, "language", sj_str(l && !strncmp(l, "pt", 2) ? "pt" : "en")); }
        for (const StJ *c = a->kid; c; c = c->next) if (dr_word("title|about|language|place|fivem_at|city|area|era|target", c->k)) { if (!strcmp(c->k, "target") && c->t != SJ_NULL) { if (dr_target_set(&p, c, &o, NULL)) continue; fputs(o.p, stderr); free(o.p); sj_free(a); dr_close(&p); return 1; } if (dr_word("city|area", c->k)) sj_del(p.root, "area_ok"); if (c->t == SJ_NULL) sj_del(p.root, c->k); else sj_set(p.root, c->k, dr_unwrap(c)); }
        if (!sj_get(p.root, "title") && *sj_s(p.root, "city", "")) { char t[200]; const char *c = sj_s(p.root, "city", ""); snprintf(t, sizeof t, "%.*s", (int)strcspn(c, ","), c); sj_set(p.root, "title", sj_str(t)); }
        if (!sj_get(p.root, "title") && *sj_s(p.root, "era", "")) sj_set(p.root, "title", sj_str(dr_pt(&p) ? "Reino" : "Realm"));
        if (!sj_get(p.root, "title")) { const char *b = strrchr(p.dir, '/'); sj_set(p.root, "title", sj_str(b ? b + 1 : p.dir)); } if (!dr_savej(dr_path(&p, "design/project.json"), p.root)) { fprintf(stderr, "error: cannot write in %s\n", dir); rc = 1; } else { dr_say(&o, "%s: %s in %s\n", again ? "changed" : "created", sj_s(p.root, "title", ""), dir); if ((*sj_s(p.root, "city", "") || *sj_s(p.root, "era", "")) && !sj_get(p.root, "area_ok")) rc = dr_continue(&p, &o); else { if (!again) dr_check(&p); dr_next(&p, &o); } }
        fputs(o.p, stdout); free(o.p); sj_free(a); dr_close(&p); return rc;
    }
    if (!dr_open(&p, dir)) { fprintf(stderr, "error: %s\n", p.bad); sj_free(a); dr_close(&p); free(o.p); return 1; } const char *only = argc > 2 && argv[2][0] != '-' ? argv[2] : "";
    if (!go && type < 0 && a && sj_get(a, "target")) { int ch = 0; if (!dr_target_set(&p, sj_get(a, "target"), &o, &ch)) { fputs(o.p, stdout); free(o.p); sj_free(a); dr_close(&p); return 1; } if (ch) dr_saveroot(&p); }
    if (type >= 0) rc = !dr_set(&p, type, a, &o);
    else if (go) {
        int ch = 0; const StJ *tg = sj_get(a, "target"); if (tg && !dr_target_set(&p, tg, &o, &ch)) { fputs(o.p, stdout); free(o.p); sj_free(a); dr_close(&p); return 1; } for (const StJ *c = a->kid; c; c = c->next) if (dr_word("city|area|era", c->k) && c->t == SJ_STR && *c->s && strcmp(sj_s(p.root, c->k, ""), c->s)) { if (!strcmp(c->s, "none")) sj_del(p.root, c->k); else sj_set(p.root, c->k, sj_str(c->s)); sj_del(p.root, "area_ok"); ch = 1; }
        if (ch) dr_saveroot(&p); rc = dr_continue(&p, &o);
    }
    else if (!strcmp(op, "remove")) { int ty = 0; const StJ *f = dr_find(&p, only, 0, &ty); if (!f) { dr_say(&o, "error: there is nothing named \"%s\"; %s\n", only, dr_ids(&p, DR_ANY, only)); rc = 1; } else { char id[60]; snprintf(id, sizeof id, "%s", f->k); if (remove(dr_def(&p, ty, id))) { dr_say(&o, "error: cannot remove %s\n", dr_def(&p, ty, id)); rc = 1; } else { sj_del(p.t[ty], id); if (!strcmp(sj_s(p.root, "place", ""), id)) { sj_del(p.root, "place"); if (p.t[DR_PLACE]->kid) sj_set(p.root, "place", sj_str(p.t[DR_PLACE]->kid->k)); dr_savej(dr_path(&p, "design/project.json"), p.root); } dr_say(&o, "removed %s %s (its model, if any, stays in assets/%s)\n", DR_TYPES[ty].name, id, id); StB is = {0}; if (dr_open_issues(&p, &is, 8)) dr_say(&o, "now open:\n%s", is.p); free(is.p); dr_next(&p, &o); } } }
    else if (!strcmp(op, "show")) dr_show(&p, only, &o);
    else if (!strcmp(op, "make")) rc = dr_makeall(&p, only);
    else if (!strcmp(op, "test")) rc = dr_play_test(&p);
    else {      /* check, build, fivem: partem do jogo compilado */
        StJ *g = dr_compile(&p); int ok = g != NULL, t = 0; if (ok && !strcmp(op, "build")) ok = dr_export(&p, g, &o); if (ok && !strcmp(op, "fivem")) ok = dr_fivem(&p, g, &o); sb_s(&o, p.msg.p); fputs(o.p, stdout); fflush(stdout); o.n = 0; o.p[0] = 0; sj_free(g);
        const int build = !strcmp(op, "build"); if (ok && build && !(argc > 2 && !strcmp(argv[argc - 1], "--no-test"))) t = dr_play_test(&p);
        dr_say(&o, "project %s: %s\n", op, dr_verdict(ok, t)); if (!ok) sb_s(&o, "next: fix the first error above; the message says what to change\n"); else if (t == 1) sb_s(&o, "next: the first error above names the script or the mission\n"); else if (!strcmp(op, "check")) dr_next(&p, &o); else if (build) { sb_s(&o, "next: tell the user how to play: "); dr_open_how(&p, &o); sb_s(&o, "\n"); } rc = !ok || t == 1;
    }
    fputs(o.p, stdout); free(o.p); sj_free(a); dr_land_free(); dr_close(&p); return rc;
}
