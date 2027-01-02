/* ---------- studio/director/target.c: de um projeto so, o jogo para cada motor (docs/studio/targets.md) ----------
 * <projeto>/game guarda o jogo neutro: data/game.json (historia, com posicoes ja resolvidas), data/rules.json (as regras de andar e lutar),
 * data/motion/<id>.json (movimentos, golpes e armas de cada pessoa, em segundos e metros), data/<lugar>.ground e os modelos em assets/.
 * Cada alvo e um exportador disso: poe o proprio programa numa pasta e os mesmos dados dentro dela. O alvo e a chave `target` do projeto. */
enum { DR_GODOT, DR_WEB, DR_UNREAL, DR_NTARGET };
static const char *const DR_TARGET[DR_NTARGET] = {"godot", "web", "unreal"};
static int dr_target_of(const char *w) {      /* a palavra que o dono usa -> bit; 0 = nao e um motor */
    if (dr_word("godot", w)) return 1 << DR_GODOT;
    if (dr_word("web|browser|html|html5|navegador|webgl|site", w)) return 1 << DR_WEB;
    if (dr_word("unreal|ue|ue5|unreal_engine|unrealengine", w)) return 1 << DR_UNREAL;
    return dr_word("all|todos", w) ? (1 << DR_NTARGET) - 1 : 0;
}
static int dr_target_bits(const StJ *v, char *bad, size_t cap) {      /* texto "web, unreal" ou lista; 0 = invalido, com a palavra em bad */
    int bits = 0; const StJ *c = v && v->t == SJ_ARR ? v->kid : v; snprintf(bad, cap, "%s", ""); for (; c; c = v->t == SJ_ARR ? c->next : NULL) {
        if (c->t != SJ_STR) return 0;
        for (const char *q = c->s; *q; ) { char w[48]; size_t n = 0; q += strspn(q, " ,;+/|"); while (*q && !strchr(" ,;+/|", *q)) { if (n < sizeof w - 1) w[n++] = (char)tolower((unsigned char)*q); q++; } w[n] = 0; if (!n || dr_word("e|and|engine", w)) continue; const int b = dr_target_of(w); if (!b) { snprintf(bad, cap, "%s", w); return 0; } bits |= b; }
    }
    return bits;
}
static int dr_targets(const DrProj *p) { char w[48]; const StJ *v = sj_get(p->root, "target"); const int b = v ? dr_target_bits(v, w, sizeof w) : 0; return b ? b : 1 << DR_GODOT; }
/* guarda o alvo pedido; 0 = recusado, com o motivo em o; *changed = era outro */
static int dr_target_set(DrProj *p, const StJ *v, StB *o, int *changed) {
    char w[48], t[40] = ""; const int b = dr_target_bits(v, w, sizeof w), was = dr_targets(p); if (!b) { dr_say(o, "error: \"%s\" is not a target\nnext: target is godot, web or unreal; several: \"web, unreal\"\n", w); return 0; }
    for (int i = 0; i < DR_NTARGET; i++) if (b >> i & 1) snprintf(t + strlen(t), sizeof t - strlen(t), "%s%s", *t ? "," : "", DR_TARGET[i]);
    sj_set(p->root, "target", sj_str(t)); if (changed) *changed = b != was; return 1;
}
/* modelo grande: o mesmo arquivo em duas pastas do projeto, sem ocupar o disco duas vezes; noutro disco, copia */
static int dr_link(const char *from, const char *to) {
#ifndef _WIN32
    struct stat a, b; if (stat(from, &a)) return 0;
    if (!stat(to, &b) && a.st_ino == b.st_ino && a.st_dev == b.st_dev) return 1;
    mkdir_parents(to); char t[4600]; snprintf(t, sizeof t, "%.4500s.new", to); remove(t); if (!link(from, t)) { if (!rename(t, to)) return 1; remove(t); } remove(to);
#endif
    return dr_copy(from, to);
}
static int dr_tree(const DrProj *p, const char *from, const char *to) {      /* os arquivos de from (e de dentro) em to */
    char d[4500]; snprintf(d, sizeof d, "%s", dr_path(p, from)); DIR *h = opendir(d); if (!h) return 1; int ok = 1; struct dirent *e;
    while ((e = readdir(h))) {
        if (e->d_name[0] == '.') continue; char a[4800], x[300], y[300]; snprintf(a, sizeof a, "%s/%s", d, e->d_name); if (snprintf(x, sizeof x, "%s/%s", from, e->d_name) >= (int)sizeof x || snprintf(y, sizeof y, "%s/%s", to, e->d_name) >= (int)sizeof y) { ok = 0; continue; } struct stat st; if (stat(a, &st)) continue;
        if (S_ISDIR(st.st_mode)) ok &= dr_tree(p, x, y); else { char b[4500]; snprintf(b, sizeof b, "%s", dr_path(p, y)); const char *t = strrchr(a, '.'); ok &= t && !strcmp(t, ".glb") ? dr_link(a, b) : dr_copy(a, b); }
    }
    closedir(h); return ok;
}
static void dr_only(const DrProj *p, const char *dir) {      /* tira de <dir>/data/motion quem nao tem mais movimentos em game/ */
    char f[300], d[4500]; snprintf(f, sizeof f, "%s/data/motion", dir); snprintf(d, sizeof d, "%s", dr_path(p, f)); DIR *h = opendir(d); if (!h) return; struct dirent *e;
    while ((e = readdir(h))) { const char *t = strrchr(e->d_name, '.'); if (!t || strcmp(t, ".json")) continue; snprintf(f, sizeof f, "game/data/motion/%.200s", e->d_name); if (access(dr_path(p, f), F_OK)) { char x[4800]; snprintf(x, sizeof x, "%s/%s", d, e->d_name); remove(x); } } closedir(h);
}
static void dr_over(StJ *to, const StJ *v) { for (const StJ *c = v->kid; c; c = c->next) { StJ *q = sj_get(to, c->k); if (q && q->t == SJ_OBJ && c->t == SJ_OBJ) dr_over(q, c); else sj_set(to, c->k, sj_copy(c)); } }
static int dr_rules(DrProj *p) {      /* as regras de fabrica com o que design/rules.json mudar por cima */
    char er[200], *t = dr_file("rules.json"); StJ *r = t ? sj_parse(t, strlen(t), er, sizeof er) : NULL, *o = NULL; free(t); if (!r) { DR_ERR(p, "this build has no rules of movement; build with build.sh"); return 0; }
    if (!access(dr_path(p, "design/rules.json"), F_OK)) { o = dr_readj(dr_path(p, "design/rules.json"), er, sizeof er); if (!o || o->t != SJ_OBJ) { DR_ERR(p, "design/rules.json is not a JSON object: %s", o ? "" : er); sj_free(o); sj_free(r); return 0; } dr_over(r, o); sj_free(o); }
    const int ok = dr_savej(dr_path(p, "game/data/rules.json"), r); sj_free(r); return ok;
}
/* os sons, calculados pela parte de audio; um som que falhe, ou a parte desligada, deixa so silencio */
static void dr_sounds(DrProj *p, StB *out) {
    const int era = dr_isera(dr_main(p)); const struct { const char *name, *kind, *city, *era; } S[] = {
        {"music_calm", "music", "{\"mood\":\"explore\",\"seed\":3}", "{\"mood\":\"village\",\"seed\":3}"}, {"music_fight", "music", "{\"mood\":\"combat\",\"seed\":3}", NULL}, {"ambience", "sound_ambience", "{\"type\":\"city\"}", "{\"type\":\"wind\",\"intensity\":0.35}"},
        {"step_1", "sound_step", "{\"type\":\"concrete\",\"variant\":1}", "{\"type\":\"gravel\",\"variant\":1}"}, {"step_2", "sound_step", "{\"type\":\"concrete\",\"variant\":2}", "{\"type\":\"gravel\",\"variant\":2}"}, {"step_3", "sound_step", "{\"type\":\"concrete\",\"variant\":3}", "{\"type\":\"gravel\",\"variant\":3}"},
        {"hit_1", "sound_hit", "{\"type\":\"flesh\",\"variant\":1}", NULL}, {"hit_2", "sound_hit", "{\"type\":\"flesh\",\"variant\":2,\"force\":1.5}", NULL}, {"swing", "sound_fx", "{\"type\":\"whoosh\"}", NULL}, {"clang", "sound_hit", "{\"type\":\"metal\",\"force\":1.5}", NULL}, {"draw", "sound_fx", "{\"type\":\"sword\"}", NULL},
        {"take", "sound_fx", "{\"type\":\"coin\"}", NULL}, {"begin", "sound_ui", "{\"type\":\"notify\"}", NULL}, {"done", "sound_ui", "{\"type\":\"levelup\"}", NULL}, {"failed", "sound_ui", "{\"type\":\"gameover\"}", NULL}, {"line", "sound_ui", "{\"type\":\"click\"}", NULL}};
    int bad = 0; char why[200] = "";
    for (size_t i = 0; i < sizeof S / sizeof *S; i++) {
        char rel[100], to[4500], key[4500], *o = NULL; const char *q = era && S[i].era ? S[i].era : S[i].city; snprintf(rel, sizeof rel, "game/assets/sounds/%s.wav", S[i].name); snprintf(to, sizeof to, "%s", dr_path(p, rel)); snprintf(rel, sizeof rel, "work/sounds/%s.json", S[i].name); snprintf(key, sizeof key, "%s", dr_path(p, rel));
        char *old = stu_slurp(key, NULL); const int same = old && !strcmp(old, q) && !access(to, R_OK); free(old); if (same) continue;      /* pedido igual: o mesmo som */
        mkdir_parents(to); mkdir_parents(key); const char *const a[] = {"studio", "part", S[i].kind, to, q, NULL}; if (dr_run(a, &o) && !access(to, R_OK)) stu_save(key, q, strlen(q)); else if (!bad++) dr_tail(o, "error", why, sizeof why); free(o);
    }
    if (bad) dr_say(out, "%d of %d sounds were not made, the game is silent there: %s\n", bad, (int)(sizeof S / sizeof *S), why);
}
/* as copias para longe de um modelo, ao lado dele no jogo: <id>_lod1.glb... As de quem se move saem do arquivo com os movimentos (os mesmos ossos, na mesma
 * ordem; o cabelo dentro), e so se refazem quando ele muda. O que sobrou de antes sai. Devolve quantas ha */
static int dr_copies(DrProj *p, const char *id, const char *from, int live, StB *out) {
    char base[4500], a[4600], rel[300], *o = NULL; snprintf(base, sizeof base, "%.*s", (int)strlen(from) - 4, from); snprintf(a, sizeof a, "%.4400s_lod1.glb", base); int n = 0, bad = 0;
    if (live && !dr_fresh(a, from)) { const char *const v[] = {"studio", "finish", "lods", from, base, NULL}; if (!dr_run(v, &o)) { char e[300]; dr_tail(o, "error", e, sizeof e); dr_say(out, "%s: no copies for distance, the full model is drawn from far away (%s)\n", id, e); for (int k = 1; k < 6; k++) { snprintf(a, sizeof a, "%.4400s_lod%d.glb", base, k); remove(a); } } free(o); }
    for (int k = 1; k < 6; k++) { char to[4500]; snprintf(a, sizeof a, "%.4400s_lod%d.glb", base, k); snprintf(rel, sizeof rel, "game/assets/%s_lod%d.glb", id, k); snprintf(to, sizeof to, "%s", dr_path(p, rel)); if (!bad && n == k - 1 && !access(a, R_OK) && dr_copy(a, to)) n++; else { bad = 1; remove(to); } }
    return n;
}
static void dr_nofar(const DrProj *p, const char *dir) {      /* tira de dir as copias para longe que o jogo nao tem mais */
    char d[4500]; snprintf(d, sizeof d, "%s", dr_path(p, dir)); DIR *h = opendir(d); if (!h) return; struct dirent *e;
    while ((e = readdir(h))) { const size_t n = strlen(e->d_name); char f[300], x[4800]; if (n < 9 || n > 200 || strncmp(e->d_name + n - 9, "_lod", 4) || strcmp(e->d_name + n - 4, ".glb")) continue; snprintf(f, sizeof f, "game/assets/%.200s", e->d_name); if (access(dr_path(p, f), F_OK)) { snprintf(x, sizeof x, "%s/%s", d, e->d_name); remove(x); } } closedir(h);
}
/* o jogo neutro, em <projeto>/game */
static int dr_neutral(DrProj *p, StJ *game, StB *out) {
    static const char *const G[] = {"places", "characters", "vehicles", "items"}; int bad = !dr_rules(p), real = 0, plain = 0, alive = 0, light = 0; char rel[300], from[4500]; if (p->nerr) return 0; StB miss = {0}; sb_add(&miss, "", 0);
    for (int g = 0; g < 4; g++) for (StJ *c = sj_get(game, G[g])->kid; c; c = c->next) {
        if (!g) { snprintf(rel, sizeof rel, "assets/%s/%s.ground", c->k, c->k); snprintf(from, sizeof from, "%s", dr_path(p, rel)); snprintf(rel, sizeof rel, "game/data/%s.ground", c->k); bad |= !dr_copy(from, dr_path(p, rel)); }
        if (!sj_d(c, "model", 0)) { dr_say(&miss, "%s%s", plain++ ? ", " : "", c->k); continue; }
        snprintf(from, sizeof from, "%s", dr_glb(p, c->k)); real++;
        if (g == 1) {      /* quem se move e luta leva o corpo com as animacoes e os dados medidos nelas */
            char why[400] = "", into[4500], *o = NULL; const StJ *who = sj_get(p->t[DR_CHAR], c->k); snprintf(rel, sizeof rel, "game/data/motion/%s.json", c->k);
            if (who && dr_live(p, who, why, sizeof why)) {
                snprintf(from, sizeof from, "%s", dr_livefile(p, c->k)); snprintf(into, sizeof into, "%s", dr_path(p, "game")); const char *const a[] = {"studio", "life", "data", from, into, c->k, NULL};
                if (!dr_run(a, &o)) { char e[300]; dr_tail(o, "error", e, sizeof e); DR_ERR(p, "%s: %s", c->k, e); } else { alive++; sj_set(c, "life", sj_bool(1)); } free(o);
            } else remove(dr_path(p, rel));
            if (who && why[0]) dr_say(out, "%s: %s\n", c->k, why);
        }
        snprintf(rel, sizeof rel, "game/assets/%s.glb", c->k); bad |= !dr_copy(from, dr_path(p, rel));
        const int nf = !g ? 0 : dr_copies(p, c->k, from, g == 1 && sj_get(c, "life"), out); sj_del(c, "lods"); if (nf) { sj_set(c, "lods", sj_num(nf)); light++; }
    }
    dr_sounds(p, out);
    StB cr = {0}; dr_credits(p, &cr); if (cr.n) bad |= !stu_save(dr_path(p, "game/data/credits.txt"), cr.p, cr.n); else remove(dr_path(p, "game/data/credits.txt")); sj_set(game, "credits", sj_bool(cr.n > 0)); free(cr.p);
    bad |= !dr_savej(dr_path(p, "game/data/game.json"), game);
    if (bad) DR_ERR(p, "some files of the game could not be written in %s/game: check the folder and the free space", p->dir);
    else { dr_say(out, "game: %ld missions, %d models", sj_len(sj_get(game, "missions")), real); if (alive) dr_say(out, ", %d people who move and fight by themselves", alive); if (light) dr_say(out, ", %d with lighter copies for when they are far", light); sb_s(out, "\n"); if (plain) dr_say(out, "stand-ins, plain shapes until the model is made: %s\n", miss.p); }
    free(miss.p); return !bad && !p->nerr;
}
/* o programa do alvo e os dados dentro dele; o que o dono pode ter mudado fica */
static int dr_kit(DrProj *p, int t, const char *name, StB *out) {
    char title[300]; snprintf(title, sizeof title, "%s", name); for (char *c = title; *c; c++) if (*c == '"') *c = '\''; else if (*c == '\\') *c = '/';      /* o titulo entra entre aspas em project.godot e Katana.uproject */
    static const char *const OWN[DR_NTARGET] = {"project.godot|main.tscn|extra.gd", "extra.js", "DefaultEngine.ini|DefaultGame.ini|KatanaExtra.cpp"}; const char *dir = DR_TARGET[t]; char pre[20], rel[300]; snprintf(pre, sizeof pre, "%s/", dir); int n = 0, bad = 0;
    for (int i = 0; DR_FILES[i].path; i++) if (!strncmp(DR_FILES[i].path, pre, strlen(pre))) {
        StFile f = DR_FILES[i]; char to[300]; snprintf(to, sizeof to, "%s", f.path); char *b = strrchr(to, '/') + 1; if (!strcmp(b, "gitignore")) snprintf(b, sizeof to - (size_t)(b - to), ".gitignore"); f.path = to; bad |= !stu_put(p->dir, &f, title, dr_word(OWN[t], b)); n++;
    }
    if (!n) { DR_ERR(p, "this build has no files for %s; build with build.sh", dir); return 0; }
    char in[60]; snprintf(in, sizeof in, "%s%s", dir, t == DR_UNREAL ? "/Content/Katana" : ""); snprintf(rel, sizeof rel, "%s/data", in); bad |= !dr_tree(p, "game/data", rel); dr_only(p, in);
    snprintf(rel, sizeof rel, "%s/%s", dir, t == DR_UNREAL ? "Import" : "assets"); bad |= !dr_tree(p, "game/assets", rel); dr_nofar(p, rel);
    snprintf(rel, sizeof rel, "%s/data/credits.txt", in); char *cr = stu_slurp(dr_path(p, "game/data/credits.txt"), NULL); if (cr) { char f[40]; snprintf(f, sizeof f, "%s/CREDITS.txt", dir); bad |= !stu_save(dr_path(p, f), cr, strlen(cr)); } else remove(dr_path(p, rel)); free(cr);
    if (t == DR_GODOT && dr_has_life()) { char into[4500], *o = NULL; snprintf(into, sizeof into, "%s", dr_path(p, dir)); const char *const a[] = {"studio", "life", "scripts", into, NULL}; if (!dr_run(a, &o)) { char e[300]; dr_tail(o, "error", e, sizeof e); DR_ERR(p, "%s", e); } free(o); }
    if (bad) DR_ERR(p, "some files could not be written in %s/%s: check the folder and the free space", p->dir, dir); else dr_say(out, "%s: wrote %s/%s\n", dir, p->dir, dir); return !bad && !p->nerr;
}
static int dr_export(DrProj *p, StJ *game, StB *out) {      /* o jogo neutro e cada alvo pedido */
    const int want = dr_targets(p); int ok = dr_neutral(p, game, out); for (int i = 0; ok && i < DR_NTARGET; i++) if (want >> i & 1) ok = dr_kit(p, i, sj_s(game, "title", "Game"), out); return ok;
}
/* ---- a prova e o que dizer ao dono ---- */
static int dr_play_one(const DrProj *p, int t) {      /* 0 = jogou e passou, 1 = falhou, 3 = o programa que joga nao esta nesta maquina */
    char dir[4500], f[60], *o = NULL; static const char *const MARK[DR_NTARGET] = {"project.godot", "index.html", "Katana.uproject"}; snprintf(dir, sizeof dir, "%s", dr_path(p, DR_TARGET[t])); snprintf(f, sizeof f, "%s/%s", DR_TARGET[t], MARK[t]);
    if (access(dr_path(p, f), F_OK)) { printf("error: the %s game was not built yet\nnext: GameProject(op=\"build\")\n", DR_TARGET[t]); return 1; }
    const char *const a[] = {"game", "check", dir, "--timeout", "1200", t == DR_UNREAL ? NULL : "--no-shot", NULL}; const int ok = dr_run(a, &o); fputs(o ? o : "", stdout); if (o && *o && o[strlen(o) - 1] != '\n') printf("\n");
    if (o && strstr(o, "no engine plugin")) printf("the plugin that opens %s is not installed for this katana: katana game setup\n", t == DR_GODOT ? "Godot" : "Unreal");
    const int none = o && (strstr(o, "NOT RUN") || strstr(o, "no engine") || strstr(o, "not found")) && !strstr(o, "FAILED"); free(o); return ok ? 0 : none ? 3 : 1;
}
static const char *dr_unplayed(int t) { static const char *const S[DR_NTARGET] = {"written, NOT PLAYED (no Godot found: set KATANA_GODOT to its executable)", "written, NOT PLAYED (no browser found: install google-chrome or chromium, or set KATANA_CHROME)", "written, rules and story tested, NOT OPENED in the engine (no Unreal Engine found: set KATANA_UNREAL to its folder)"}; return S[t]; }
static int dr_play_test(const DrProj *p) {      /* todos os alvos: 1 = algum falhou, 3 = algum nao foi jogado aqui */
    const int want = dr_targets(p); int rc = 0; for (int i = 0; i < DR_NTARGET; i++) if (want >> i & 1) { const int r = dr_play_one(p, i); printf("%s: %s\n", DR_TARGET[i], r == 1 ? "FAILED" : r == 3 ? dr_unplayed(i) : "ok"); fflush(stdout); if (r == 1 || (r && !rc)) rc = r; } return rc;
}
static const char *dr_verdict(int ok, int r) { return !ok || r == 1 ? "FAILED" : r == 3 ? "written, but not every target was played on this machine; the lines above say which" : "ok"; }
static void dr_open_how(const DrProj *p, StB *o) {      /* como abrir cada jogo, e as teclas, iguais em todos */
    const int want = dr_targets(p); int n = 0; for (int i = 0; i < DR_NTARGET; i++) if (want >> i & 1) { if (n++) sb_s(o, "; "); if (i == DR_GODOT) dr_say(o, "katana game play %s godot opens it in a window", p->dir); if (i == DR_WEB) dr_say(o, "katana game play %s web opens it in the browser", p->dir); if (i == DR_UNREAL) dr_say(o, "%s/unreal: open Katana.uproject in Unreal Engine 5; the first time, run Content/Python/katana_import.py from Tools > Execute Python Script", p->dir); }
    sb_s(o, " (WASD walks, Shift runs, Space jumps, E talks, takes and drives, C crouches, left mouse button attacks, right one blocks or aims, Q heavy hit, Alt dodges, Tab changes the weapon, G throws, M map, Esc menu and save)");
}
