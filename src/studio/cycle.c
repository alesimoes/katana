/* ---------- studio/cycle.c: jogar, corrigir, abrir a pagina; katana studio ----------
 * Saida curta: a primeira linha diz o jogo, a penultima `next:` diz a proxima acao e a ultima `studio make: ok|FAILED|NOT RUN`. */
static const double ST_BAND[SD_N][2] = {{0.75, 1}, {0.45, 0.95}, {0.15, 0.7}, {0, 1}};      /* parte das partidas que o jogador simulado medio vence */
#define ST_ROUNDS 6

static int stu_xy(const StJ *a, int i) { const StJ *v = sj_at(a, i); return v && v->t == SJ_NUM ? (int)v->n + 1 : 0; }      /* coluna ou linha contada de 1 */
/* o ajuste de dificuldade estragou uma fase que ja tinha saida: volta ao ultimo ajuste bom e para de ajustar */
static int stu_back(StLv *L) { if (!L->has_good || L->accepted || L->good.seed_add != L->tu.seed_add) return 0; L->tu = L->good; L->accepted = 1; return 1; }
/* le o resultado de uma fase; devolve o motivo de refazer (em why) ou NULL. Fase desenhada pelo modelo nunca e refeita: vira erro */
static const char *stu_judge(const StGame *g, int i, StLv *L, const StJ *r, StSay *s, char *why, size_t cap) {
    const StJ *f = sj_get(r, "fault"), *tr = sj_get(r, "traps"), *wn = sj_get(r, "wins"); char n[240];
    L->step_us = sj_d(r, "step_us", 0); L->secs = (int)sj_d(r, "seconds", 0);
    if (f) { const char *at = sj_s(f, "at", ""); ss_bad(s, "fix extra.js at that line, then call make again", "level %d: %s%s%s", i + 1, at, at[0] ? ": " : "", sj_s(f, "text", "?")); return NULL; }      /* so extra.js pode ter um */
    if (sj_d(r, "frozen", 0)) {
        if (L->mapped) { ss_bad(s, "open a cell next to P in the map", "level %d: the player cannot move from the start", i + 1); return NULL; }
        L->tu.seed_add++; return "the player could not move";
    }
    if (!sj_d(r, "won", 0)) {
        const StJ *m = sj_get(r, "missing"), *fa = sj_get(r, "farthest"); const char *what = m && m->kid && m->kid->s ? m->kid->s : "the end";
        if (L->mapped) {
            snprintf(n, sizeof n, "change maps.%d so that %.40s can be reached%s", i + 1, what, g->kind == SK_PLAT ? " (lower steps, shorter gaps or a higher player.jump)" : "");
            ss_bad(s, n, "level %d: no way to win was found: %.40s was not reached; the best try ended at column %d row %d", i + 1, what, stu_xy(fa, 0), stu_xy(fa, 1)); return NULL;
        }
        if (stu_back(L)) return "the last change of difficulty was too much";
        L->tu.seed_add++; if (L->tries > 2 && L->tu.speed > 0.5) L->tu.speed *= 0.8;
        snprintf(why, cap, "no way to win was found (%.40s was not reached)", what); return why;
    }
    const StJ *in = sj_get(r, "inputs"); sj_free(L->inputs); L->inputs = in ? sj_copy(in) : NULL; for (int k = 0; k < 3; k++) L->win[k] = sj_at(wn, k) ? sj_at(wn, k)->n : 0;
    if (tr && tr->kid) {
        const int x = stu_xy(tr->kid, 0), y = stu_xy(tr->kid, 1);
        if (L->mapped) { snprintf(n, sizeof n, "give a way out near column %d row %d of maps.%d", x, y, i + 1); ss_bad(s, n, "level %d: suspected dead end at column %d row %d: no way to win was found from there", i + 1, x, y); return NULL; }
        if (stu_back(L)) return "the last change of difficulty was too much";
        L->tu.seed_add++; snprintf(why, cap, "suspected dead end at column %d row %d", x, y); return why;
    }
    if (g->diff == SD_FIXED || L->accepted || !stu_danger(g)) return NULL;
    const double *B = ST_BAND[g->diff]; const int d = L->win[1] < B[0] ? -1 : L->win[1] > B[1] ? 1 : 0; int foes = 0; for (int k = 0; k < g->n; k++) foes += g->th[k].role == SR_ENEMY && g->th[k].count;
    if (!d) return NULL;
    if (L->dir == 1 && d < 0 && stu_back(L)) return "the last change of difficulty was too much";
    if (L->dir == -d || !foes) { L->accepted = 1; return NULL; }      /* passou do alvo para o outro lado, ou nao ha o que ajustar */
    const StTune old = L->tu; L->good = old; L->has_good = 1;
    if (d < 0) { if (L->tu.speed > 0.65 || L->mapped) L->tu.speed *= 0.82; else L->tu.enemies--; } else { L->tu.speed *= 1.2; if (!L->mapped) L->tu.enemies++; }
    if (L->tu.speed < 0.3 || L->tu.speed > 2 || L->tries + 1 >= (d > 0 ? 3 : ST_ROUNDS)) { L->tu = old; L->accepted = 1; return NULL; }
    L->dir = d; return d < 0 ? "too hard for the average simulated player" : "too easy for the average simulated player";
}
/* 1 = jogou tudo (os defeitos estao em s); -1 = nao deu para jogar */
static int stu_play(const char *dir, const StGame *g, StLv *v, StB *log, StSay *s, int *rounds) {
    char q[4200], list[128], cmd[9000]; if (!stu_quote_sh(dir, q, sizeof q)) return -1;
    if (!stu_has("node")) { sb_s(log, "play: NOT RUN, node is not installed\n"); return -1; }
    for (*rounds = 1; *rounds <= 40; (*rounds)++) {
        size_t ln = 0; list[0] = 0; for (int i = 0; i < g->levels; i++) if (!v[i].done) ln += (size_t)snprintf(list + ln, sizeof list - ln, "%s%d", ln ? "," : "", i + 1);
        if (!ln) break;
        snprintf(cmd, sizeof cmd, "timeout -k 2 600 node %s/runtime/bot.js %s %s 2>&1 </dev/null", q, q, list);
        int rc = 0, seen = 0, again = 0; char *o = stu_run(cmd, &rc);
        for (char *p = o; p && *p; ) {
            char *e = strchr(p, '\n'); const size_t l = e ? (size_t)(e - p) : strlen(p); StJ *r = *p == '{' ? sj_parse(p, l, NULL, 0) : NULL; const int i = (int)sj_d(r, "level", 0) - 1;
            p = e ? e + 1 : p + l; if (!r || i < 0 || i >= g->levels || v[i].done) { sj_free(r); continue; }
            StLv *L = &v[i]; char why[200] = ""; const StTune old = L->tu; const char *redo = stu_judge(g, i, L, r, s, why, sizeof why); seen++;
            if (redo && ++L->tries >= ST_ROUNDS && !L->accepted) { ss_bad(s, "change the seed, make size larger, or lower the counts", "level %d: %s, after %d tries", i + 1, redo, ST_ROUNDS); redo = NULL; }
            if (redo) {
                if (L->tu.seed_add != old.seed_add) sb_f(log, "repair: level %d, %s: another layout\n", i + 1, redo);      /* os ajustes de dificuldade saem juntos no fim */
                again++; if (!stu_make_level(dir, g, i, L, s)) L->done = 1;
            } else L->done = 1;
            sj_free(r);
        }
        if (seen && !again) for (int i = 0; i < g->levels; i++) if (v[i].tu.speed != 1 || v[i].tu.enemies) sb_f(log, "repair: level %d, difficulty: enemies at %.0f%% of their speed, %+d of each kind\n", i + 1, v[i].tu.speed * 100, v[i].tu.enemies);
        if (!seen) { ss_bad(s, rc == 124 ? "look for a loop that never ends in extra.js" : "fix the line it names in extra.js, then call make again", "the automatic player stopped: %.250s", rc == 124 ? "it did not end in 10 minutes" : o && *o ? o : "no output"); free(o); return 1; }
        free(o);
        if (again && !stu_write_game(dir, g, v)) { ss_bad(s, "check the free space", "cannot write in %s", dir); return 1; }
    }
    return 1;
}
static int stu_page(const char *dir, StB *log, StSay *s) {      /* o katana game check abre a pagina; -1 = sem navegador */
#ifdef ST_NO_PAGE
    (void)dir; (void)s; sb_s(log, "page: NOT RUN in this test build\n"); return -1;
#else
    char ex[1100], qe[1200], qd[4200], cmd[6000]; const ssize_t n = readlink("/proc/self/exe", ex, sizeof ex - 1); if (n <= 0) return -1;
    ex[n] = 0; if (!stu_quote_sh(ex, qe, sizeof qe) || !stu_quote_sh(dir, qd, sizeof qd)) return -1;
    snprintf(cmd, sizeof cmd, "%s game check %s --timeout 40 2>&1 </dev/null", qe, qd); int rc = 0, left = 4; char *o = stu_run(cmd, &rc); if (!o) return -1;
    if (rc == 3) { sb_s(log, "page: NOT RUN, no browser on this machine\n"); free(o); return -1; }
    for (char *p = o; *p; ) {
        char *e = strchr(p, '\n'); if (e) *e = 0;
        if (!strncmp(p, "error: ", 7) && left-- > 0) ss_bad(s, "read that line; if it is in extra.js fix it, then call make again", "page: %.300s", p + 7);
        else if (!strncmp(p, "warning: ", 9) || !strncmp(p, "drawn: ", 7) || !strncmp(p, "picture: ", 9)) sb_f(log, "page %s\n", p);
        if (!e) break;
        p = e + 1;
    }
    if (rc && !s->bad) ss_bad(s, "run `katana game check` on the folder", "the page check failed"); else if (!rc) sb_s(log, "page: opens, draws and answers the keys\n");
    free(o); return rc == 0;
#endif
}
static int stu_finish(const char *dir, const StB *log, StSay *s, const char *verdict, const char *next) {
    StB o = {0}; if (log->n) sb_s(&o, log->p);
    if (s->warn.n) sb_s(&o, s->warn.p);
    if (s->err.n) sb_s(&o, s->err.p);
    if (s->bad > 6) sb_f(&o, "error: %d more\n", s->bad - 6);
    sb_f(&o, "next: %s\nstudio make: %s\n", next, verdict); fputs(o.p, stdout); stu_save(stu_path(dir, ".katana/studio/report.txt"), o.p, o.n); free(o.p);
    return !strcmp(verdict, "ok") ? 0 : !strcmp(verdict, "NOT RUN") ? 3 : 1;
}
static int stu_stop(const char *err, const char *next) { printf("error: %s\nnext: %s\nstudio make: FAILED\n", err, next); return 1; }
/* tudo de que o resultado do jogador automatico depende, num numero: se nao mudou, a ultima partida vale */
static void stu_rules_id(const char *dir, const StGame *g, char *o, size_t cap) {
    StB b = {0}; size_t n; stu_rules(&b, g); sb_f(&b, "%d %d %d %d %d", g->kind, g->levels, g->w, g->h, g->diff); if (g->maps) sj_write(&b, g->maps, -1);
    for (int i = 0; i < g->n; i++) sb_f(&b, " %d%c", g->th[i].count, g->th[i].sym);
    char *x = stu_slurp(stu_path(dir, "extra.js"), &n); if (x) sb_add(&b, x, n);
    free(x); sb_s(&b, stu_file_text("runtime/rules.js")); sb_s(&b, stu_file_text("runtime/bot.js")); snprintf(o, cap, "%016llx", (unsigned long long)stu_hash(b.p, b.n)); free(b.p);
}
static void stu_told(StB *o, const StGame *g, const StLv *v) {      /* o que o jogador automatico viu, uma linha por fase */
    const double *B = ST_BAND[g->diff]; double us = 0;
    for (int i = 0; i < g->levels; i++) if (v[i].inputs) {
        const double *w = v[i].win; sb_f(o, "level %d: can be won (recorded in %d s); careful, average and careless simulated players win %.0f%%, %.0f%%, %.0f%%", i + 1, v[i].secs, w[0] * 100, w[1] * 100, w[2] * 100);
        if (stu_danger(g) && g->diff != SD_FIXED && (w[1] < B[0] || w[1] > B[1])) sb_f(o, " (%s than %s asks)", w[1] < B[0] ? "harder" : "easier", ST_DIFF[g->diff]);
        sb_s(o, "\n"); if (v[i].step_us > us) us = v[i].step_us;
    }
    if (us > 0) sb_f(o, "speed: a step of the rules takes up to %.1f us here; a frame has 16667 us\n", us);
}
static int stu_make(const char *dir, const char *patch, size_t np) {
    if (!ST_FILES[0].path) { fprintf(stderr, "error: this build has no studio files (build with build.sh)\n"); return 3; }
    char er[300] = "", gp[4500], msg[5000]; snprintf(gp, sizeof gp, "%s", stu_path(dir, "game.json")); const int there = access(gp, F_OK) == 0;
    if (!there && access(stu_path(dir, "index.html"), F_OK) == 0) return stu_stop("the folder has a page but no game.json: it is another project", "use a new folder");
    StJ *j = there ? stu_load(gp, er, sizeof er) : sj_new(SJ_OBJ);
    if (!j) { snprintf(msg, sizeof msg, "%s cannot be read: %s", gp, er); return stu_stop(msg, "correct that place in game.json with Edit, or delete the file and send the whole game again"); }
    if (np) {
        StJ *p = sj_parse(patch, np, er, sizeof er);
        if (p && p->t == SJ_STR) { StJ *q = sj_parse(p->s, strlen(p->s), er, sizeof er); sj_free(p); p = q; }      /* o objeto veio como texto */
        if (!p || p->t != SJ_OBJ) { snprintf(msg, sizeof msg, "game is not a JSON object: %s", p ? "it is another kind of value" : er); sj_free(p); sj_free(j); return stu_stop(msg, "send game as {\"title\":\"...\",\"kind\":\"maze\"}; nothing was changed"); }
        sj_merge(j, p); sj_free(p);
    }
    if (!sj_get(j, "format")) sj_set(j, "format", sj_num(ST_FORMAT));
    if (!sj_get(j, "title")) sj_set(j, "title", sj_str("Untitled game"));
    { StB b = {0}; sj_write(&b, j, 0); sb_s(&b, "\n"); const int ok = stu_save(gp, b.p, b.n); free(b.p); if (!ok) { sj_free(j); snprintf(msg, sizeof msg, "cannot write %s", gp); return stu_stop(msg, "use a folder where you can write"); } }
    StSay s = {0}; StB log = {0}, told = {0}, pj = {0}, plain = {0}; sb_add(&log, "", 0); sb_add(&told, "", 0);
    StJ *old = stu_load(stu_path(dir, ".katana/studio/state.json"), er, sizeof er), *def = NULL, *cache = sj_get(old, "parts") ? sj_copy(sj_get(old, "parts")) : sj_new(SJ_OBJ); StGame g; StLv *v = NULL; int rc = 1;
    if (!stu_spec(j, &g, &def, &s)) {      /* a descricao fica gravada: a proxima chamada manda so o conserto */
        sb_s(&log, "game.json was saved, but the game was not built\n"); stu_state(dir, &(StState){.stage = "describe", .error = s.err.p, .next = s.next.p, .parts = cache});
        rc = stu_finish(dir, &log, &s, "FAILED", s.next.n ? s.next.p : "correct the description"); goto end;
    }
    v = calloc((size_t)g.levels, sizeof *v); if (!v) abort();
    sb_f(&log, "%s: %s, %d level%s of %dx%d m, %d kind%s of thing\n", g.title, ST_KIND[g.kind], g.levels, g.levels > 1 ? "s" : "", g.w, g.h, g.n, g.n == 1 ? "" : "s");
    for (int i = 0; ST_FILES[i].path; i++) if (!stu_put(dir, &ST_FILES[i], g.title, !strcmp(ST_FILES[i].path, "extra.js"))) ss_bad(&s, "check the folder and the free space", "cannot write %s", ST_FILES[i].path);
    long tris = 0; int stand = 0, made = 0, nparts = 0; sb_s(&pj, "Studio.parts={};\n");
    for (int i = -2; i < g.n; i++) { if (i == -2 && g.attack != SA_SHOOT) continue; const long t = stu_part(dir, &g, i, cache, &pj, &s, &stand, &made, &plain); nparts++; if (t > 0) tris += t * (i < 0 ? 1 : g.th[i].count); }
    int nsnd = 0; stu_sounds(dir, &g, &pj, &s, &nsnd); if (nsnd) sb_f(&log, "sounds: %d valid\n", nsnd);
    if (!stu_save(stu_path(dir, "data/parts.js"), pj.p, pj.n)) ss_bad(&s, "check the folder and the free space", "cannot write data/parts.js");
    sb_f(&log, "parts: %d valid (%d made now), about %ld triangles in a level%s\n", nparts, made, tris, stand ? "; simple shapes stand in for the ones that failed" : "");
    if (plain.n) sb_f(&log, "placeholders: %s are simple generated shapes, good only to test the rules. For the look of a real game give each a realistic model: {\"kind\":\"import_model\",\"path\":\"art/x.glb\"} (import_person, import_vehicle) or {\"kind\":\"file\",...}\n", plain.p);
    if (pj.n > (size_t)30 << 20) sb_f(&log, "warning: the parts take %zu MB; the page will open slowly\n", pj.n >> 20);

    char rules[40]; stu_rules_id(dir, &g, rules, sizeof rules); const StJ *tn = sj_get(old, "tune");
    const int same = !strcmp(sj_s(old, "rules", ""), rules) && sj_len(tn) == g.levels && access(stu_path(dir, "data/wins.json"), F_OK) == 0; int built = 1, played = 0, rounds = 0, page = -1; const char *stage = "build";
    for (int i = 0; i < g.levels && built; i++) {
        v[i].tu.speed = 1; if (same) { const StJ *t = sj_at(tn, i); v[i].tu.seed_add = (int)sj_d(t, "seed_add", 0); v[i].tu.speed = sj_d(t, "speed", 1); v[i].tu.enemies = (int)sj_d(t, "enemies", 0); }
        built = stu_make_level(dir, &g, i, &v[i], &s);
    }
    if (built && !stu_write_game(dir, &g, v)) { ss_bad(&s, "check the folder and the free space", "cannot write data/game.js"); built = 0; }
    if (built && same) { sb_s(&told, sj_s(old, "played", "")); sb_s(&log, "play: the rules did not change, the last result holds\n"); played = 1; }
    else if (built) {
        stage = "solve"; stu_state(dir, &(StState){.stage = stage, .next = "the last make did not end: call make again", .parts = cache});
        const int before = s.bad; played = stu_play(dir, &g, v, &log, &s, &rounds); const int sound = played > 0 && s.bad == before;
        StB w = {0}; int k = 0; sb_s(&w, "{"); for (int i = 0; i < g.levels; i++) if (v[i].inputs) { sb_f(&w, "%s\"%d\":", k++ ? ",\n" : "", i + 1); sj_write(&w, v[i].inputs, -1); }
        sb_s(&w, "}\n"); if (sound) stu_save(stu_path(dir, "data/wins.json"), w.p, w.n); else remove(stu_path(dir, "data/wins.json"));
        free(w.p); if (played > 0) stu_told(&told, &g, v);
        if (!sound) rules[0] = 0;
    }
    if (told.n) sb_s(&log, told.p);
    if (built && s.bad <= stand && played > 0) { stage = "page"; page = stu_page(dir, &log, &s); }
    const int run = played > 0 && page >= 0, ok = !s.bad && run;
    if (s.bad) snprintf(msg, sizeof msg, "%s", s.next.n ? s.next.p : "correct the first error");
    else if (!run) snprintf(msg, sizeof msg, "the game was built but not checked: install %s", played <= 0 ? "node" : "google-chrome or chromium");
    else snprintf(msg, sizeof msg, "send %s/.katana/game/shot.png to the user, or change one thing with make", dir);
    stu_state(dir, &(StState){.stage = s.bad ? stage : "done", .ok = ok, .rounds = rounds, .rules = built && played > 0 ? rules : NULL, .played = told.p, .error = s.err.p, .next = msg, .lv = v, .nlv = g.levels, .parts = cache});
    rc = stu_finish(dir, &log, &s, s.bad ? "FAILED" : run ? "ok" : "NOT RUN", msg);
end:
    for (int i = 0; v && i < g.levels; i++) { free(v[i].js); sj_free(v[i].inputs); }
    free(v); free(plain.p); free(told.p); free(pj.p); free(log.p); free(s.err.p); free(s.warn.p); free(s.next.p); sj_free(cache); sj_free(j); sj_free(old); sj_free(def);
    return rc;
}

static int stu_status(const char *dir) {
    char er[300] = ""; size_t n; StJ *j = stu_load(stu_path(dir, "game.json"), er, sizeof er);
    if (!j) { printf("error: %s has no game.json that can be read%s%s\nnext: Studio(op=\"make\", folder=\"%s\", game={\"title\":\"...\",\"kind\":\"maze\"})\n", dir, er[0] ? ": " : "", er, dir); return 1; }
    StB b = {0}; sj_write(&b, j, 0); printf("game.json: %.*s%s\n", b.n > 2500 ? 2500 : (int)b.n, b.p, b.n > 2500 ? "\n... (Read game.json for the rest)" : ""); free(b.p); sj_free(j);
    char *x = stu_slurp(stu_path(dir, "extra.js"), &n);
    if (x) { int own = 0; for (char *p = x; *p; ) { char *e = strchr(p, '\n'); if (*p != '/' && *p != '\n') own++; if (!e) break; p = e + 1; } printf("extra.js: %s\n", own ? "has rules of this game" : "no rules yet"); free(x); }
    j = stu_load(stu_path(dir, ".katana/studio/state.json"), er, sizeof er);
    if (!j) { printf("state: never built\nnext: Studio(op=\"make\", folder=\"%s\")\n", dir); return 0; }
    printf("state: %s, stage %s\n%s%snext: %s\n", sj_d(j, "ok", 0) ? "ok" : "not finished", sj_s(j, "stage", "?"), sj_s(j, "error", ""), sj_s(j, "played", ""), sj_s(j, "next", "call make")); sj_free(j);
    return 0;
}
static int stu_glb_cmd(const char *path) {
    size_t n; char *b = stu_slurp(path, &n); if (!b) { fprintf(stderr, "error: cannot read %s\n", path); return 2; }
    StGlb g; const int ok = stu_glb_check((const uint8_t *)b, n, 0, &g); free(b);
    if (g.tris) printf("%ld triangles, %ld vertices, %d primitives, %d materials, %d images, %d skins, %d animations\nsize: %.3f x %.3f x %.3f m, lowest point y = %.3f\n", g.tris, g.verts, g.prims, g.mats, g.images, g.skins, g.anims, g.hi[0] - g.lo[0], g.hi[1] - g.lo[1], g.hi[2] - g.lo[2], g.lo[1]);
    for (int i = 0; i < g.nerr && i < 8; i++) printf("error: %s\n", g.err[i]);
    for (int i = 0; i < g.nwarn && i < 8; i++) printf("warning: %s\n", g.warn[i]);
    printf("studio glb: %s\n", ok ? "ok" : "FAILED"); return !ok;
}
static int stu_usage(FILE *f, int rc) {
    fprintf(f, "katana studio make <folder> [--game JSON | --game @file]   create or change a game from its description, then build, check, play and repair it\n"
               "katana studio status <folder>   where the work stopped and the next action\n"
               "katana studio catalog   what a description can say\n"
               "katana studio glb <file.glb>   validate a 3D model\n"
               "katana studio part <kind> <file> [JSON | @file]   make one part, sound or picture and check it\n"
               "katana studio parts <file.glb> [<part> class=NAME technique=NAME]   material class and drawing technique of each part\n"
               "katana studio ship <file.glb> [--kind K]   a model becomes a FiveM resource, checked and installed in the server\n"
               );
    for (int i = 0; stu_part_at(i); i++) if (stu_part_at(i)->verb) fprintf(f, "katana studio %s ...   %s; alone, it lists its commands\n", stu_part_at(i)->verb, stu_part_at(i)->help);
    return rc;
}
static int studio_main(int argc, char **argv) {
    const char *v = argc ? argv[0] : "help";
    if (!strcmp(v, "help") || !strcmp(v, "--help")) return stu_usage(stdout, 0);
    if (!strcmp(v, "catalog")) {
        stu_catalog(stdout); for (int i = 0; stu_part_at(i); i++) { const StMaker *m = stu_part_at(i); if (!m->test) printf("  %s: %s, for example %s\n", m->help, m->kinds, m->example); }
        printf("  file: a finished .glb as it is, every triangle kept, {\"kind\":\"file\",\"path\":\"art/hero.glb\"}\nextra.js: rules of your own, when no role fits (read the comments in the file)\n"); return 0;
    }
    for (int i = 0; stu_part_at(i); i++) if (stu_part_at(i)->verb && !strcmp(v, stu_part_at(i)->verb)) return stu_part_at(i)->cmd(argc - 1, argv + 1);
    if (!strcmp(v, "import")) { fprintf(stderr, "katana studio import: that part is off. Turn it on with: katana module on studio_import\n"); return 3; }
    if (!strcmp(v, "part")) return stu_part_cmd(argc - 1, argv + 1);
    if (!strcmp(v, "parts")) return stu_parts_cmd(argc - 1, argv + 1);
    if (!strcmp(v, "ship")) return sh_main(argc - 1, argv + 1);
    if (argc < 2 || argv[1][0] == '-') return stu_usage(stderr, 2);
    if (!strcmp(v, "glb")) return stu_glb_cmd(argv[1]);
    char dir[4001]; snprintf(dir, sizeof dir, "%s", argv[1]); { size_t l = strlen(dir); while (l > 1 && dir[l - 1] == '/') dir[--l] = 0; }
    if (!strcmp(v, "status")) return stu_status(dir);
    if (strcmp(v, "make")) return stu_usage(stderr, 2);
    char *own = NULL; const char *patch = ""; size_t np = 0;
    if (argc == 4 && !strcmp(argv[2], "--game")) { patch = argv[3]; np = strlen(patch); if (*patch == '@') { own = stu_slurp(patch + 1, &np); if (!own) { fprintf(stderr, "error: cannot read %s\n", patch + 1); return 2; } patch = own; } }
    else if (argc > 2) return stu_usage(stderr, 2);
    const int rc = stu_make(dir, patch, np); free(own); return rc;
}
