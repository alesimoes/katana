/* ---------- studio/fivem/cmd.c: katana studio fivem ---------- */
static const char FV_HELP[] =
"katana studio fivem: a model becomes a FiveM resource (docs/studio/fivem.md)\n"
"  make <model.glb> -o <folder> --name N [--kind vehicle]   manifest, metas and checks\n"
"      --label \"Name in the game\"  --mass kg  --class VC_OFF_ROAD  --audio raiden  --petrol  --color N  --liveries N\n"
"      --stream <folder>   the game files (.yft .ytd) made by plugins/fivem, copied into the resource\n"
"      <model>_lod1.glb.. and <model>_col.glb beside the model are checked too\n"
"  check <model.glb | resource folder>   limits, bones, direction, game files\n"
"  kinds: vehicle. prop, clothes and ped: not available yet (what is missing is in the document)\n";
static int fv_isname(const char *s) { if (!s || !(*s >= 'a' && *s <= 'z') || strlen(s) > 24) return 0; for (; *s; s++) if (!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '_') return 0; return 1; }
static int fv_word(const char *s) { for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '_') return 0; return 1; }
static int fv_end(FvSay *s, const char *next) { printf("%s", s->out.p ? s->out.p : ""); free(s->out.p); if (next && next[0]) printf("next: %s\n", next); printf("studio fivem: %s\n", s->bad ? "FAILED (defects above)" : s->warn ? "ok, with warnings" : "ok"); return s->bad != 0; }
/* modelo principal, copias de distancia e colisao que estao ao lado dele */
static int fv_models(const char *glb, FvModel *top, FvSay *s) {
    if (!fv_load(glb, top, s)) return 0;
    fv_vehicle(top, "near model (_hi)", 1, s); const size_t n = strlen(glb); if (n < 5 || strcmp(glb + n - 4, ".glb") || n > 4000) return 1;
    char p[4200]; long prev = top->tris; int k = 1; FvModel m;
    for (; k <= 4; k++) { snprintf(p, sizeof p, "%.*s_lod%d.glb", (int)(n - 4), glb, k); if (access(p, R_OK)) break; char w[40]; snprintf(w, sizeof w, "distance level %d", k); if (!fv_load(p, &m, s)) continue; if (k == 1) fv_vehicle(&m, "main model (_lod1)", 0, s); else fv_say(s, 0, "%s: %ld triangles, %ld vertices", w, m.tris, m.verts); if (m.tris >= prev) fv_say(s, 1, "%s is not lighter than the one before", w); prev = m.tris; fv_free(&m); }
    if (k == 1) fv_say(s, 1, "no copies for distance (%.*s_lod1.glb to _lod4.glb): the full model would be drawn from far away", (int)(n - 4), glb);
    snprintf(p, sizeof p, "%.*s_col.glb", (int)(n - 4), glb);
    if (access(p, R_OK)) fv_say(s, 2, "no collision model (%s): a vehicle without collision crashes the game or falls through the ground", p);
    else if (fv_load(p, &m, s)) { fv_say(s, 0, "collision: %ld triangles", m.tris); if (m.tris > 4000) fv_say(s, 1, "collision with %ld triangles: use a few simple solids", m.tris); for (size_t i = 0; i < sizeof FV_NEED / sizeof *FV_NEED; i++) { int has = 0; const FvNode *b = fv_node(&m, FV_NEED[i]); for (int j = 0; b && j < m.nn; j++) has |= m.n[j].mesh >= 0 && m.n[j].parent == (int)(b - m.n); if (!has) fv_say(s, 2, "collision: nothing hangs on %s", FV_NEED[i]); } fv_free(&m); }
    return 1;
}
static int fv_put(const char *dir, const char *f, StB *b, FvSay *s) { const int ok = stu_save(stu_path(dir, f), b->p, b->n); free(b->p); memset(b, 0, sizeof *b); if (!ok) fv_say(s, 2, "%s/%s cannot be written", dir, f); return ok; }
/* os binarios que o jogo carrega; devolve quantos dos obrigatorios existem (2 = yft e ytd) */
static int fv_stream(const char *dir, const char *name, const char *from, FvSay *s) {
    static const struct { const char *f; int need; } F[] = {{"%s.yft", 1}, {"%s_hi.yft", 0}, {"%s.ytd", 1}, {"%s+hi.ytd", 0}}; int have = 0;
    for (size_t i = 0; i < sizeof F / sizeof *F; i++) {
        char f[64], q[90]; snprintf(f, sizeof f, i == 0 ? "%s.yft" : i == 1 ? "%s_hi.yft" : i == 2 ? "%s.ytd" : "%s+hi.ytd", name); snprintf(q, sizeof q, "stream/%s", f);
        if (from) { size_t n; char *b = stu_slurp(stu_path(from, f), &n); if (b) { if (!stu_save(stu_path(dir, q), b, n)) fv_say(s, 2, "%s cannot be written", q); free(b); } }
        const int ok = fv_binary(stu_path(dir, q), q, s); have += ok && F[i].need; if (!ok && !F[i].need) fv_say(s, 1, "%s is missing: %s", q, i == 1 ? "the near detail level is not used" : "textures stay at the size of the main file");
    }
    return have;
}
static int fv_folder(const char *dir) {      /* check de um recurso pronto: o nome do modelo sai do vehicles.meta */
    FvSay s = {{0}, 0, 0}; size_t n; char name[64] = "", *m = stu_slurp(stu_path(dir, "fxmanifest.lua"), &n); if (!m) fv_say(&s, 2, "no fxmanifest.lua: the server does not see this folder as a resource"); free(m);
    static const char *const F[] = {"data/vehicles.meta", "data/handling.meta", "data/carvariations.meta"}; char id[3][64] = {"", "", ""}; static const char *const K[] = {"<modelName>", "<handlingName>", "<modelName>"};
    for (int i = 0; i < 3; i++) { char *t = stu_slurp(stu_path(dir, F[i]), &n); if (!t) { fv_say(&s, 2, "%s is missing", F[i]); continue; } const char *a = strstr(t, K[i]); if (a) sscanf(a + strlen(K[i]), "%63[^< \n]", id[i]); else fv_say(&s, 2, "%s has no %s", F[i], K[i]); free(t); }
    snprintf(name, sizeof name, "%s", id[0]); for (int i = 1; i < 3; i++) if (id[i][0] && name[0] && strcasecmp(id[i], name)) fv_say(&s, 2, "%s is about \"%s\" and vehicles.meta about \"%s\"", F[i], id[i], name);
    const int have = fv_isname(name) ? fv_stream(dir, name, NULL, &s) : 0; if (have < 2) fv_say(&s, 2, "stream/%s.yft and stream/%s.ytd are not there: the game has no model to show", name, name);
    return fv_end(&s, have < 2 ? "make the game files with plugins/fivem (README.md there says what to install)" : "copy the folder to the server's resources and add `ensure <folder>` to server.cfg");
}
static int fv_main(int argc, char **argv) {
    if (argc < 1 || !strcmp(argv[0], "help") || !strcmp(argv[0], "--help")) { fputs(FV_HELP, stdout); return argc < 1 ? 2 : 0; }
    const char *verb = argv[0], *glb = NULL, *out = NULL, *kind = "vehicle", *label = NULL, *from = NULL; FvCar c = {.cls = "VC_OFF_ROAD", .audio = NULL, .mass = 2200, .electric = 1, .livery = -1, .color = 0};
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i]; if (!strcmp(a, "--petrol")) { c.electric = 0; continue; } if (a[0] != '-') { if (glb) { fprintf(stderr, "error: too many arguments: %s\n", a); return 2; } glb = a; continue; }
        if (i + 1 >= argc) { fprintf(stderr, "error: %s needs a value, or is not an option\n", a); return 2; } const char *v = argv[++i];
        if (!strcmp(a, "-o")) out = v; else if (!strcmp(a, "--name")) c.name = v; else if (!strcmp(a, "--kind")) kind = v; else if (!strcmp(a, "--label")) label = v; else if (!strcmp(a, "--class")) c.cls = v; else if (!strcmp(a, "--audio")) c.audio = v; else if (!strcmp(a, "--stream")) from = v; else if (!strcmp(a, "--mass")) c.mass = atof(v); else if (!strcmp(a, "--color")) c.color = atoi(v); else if (!strcmp(a, "--liveries")) c.livery = atoi(v); else { fprintf(stderr, "error: %s is not an option\n", a); return 2; }
    }
    if (!glb) { fputs(FV_HELP, stderr); return 2; }
    if (!strcmp(verb, "check")) { struct stat st; if (!stat(glb, &st) && S_ISDIR(st.st_mode)) return fv_folder(glb); FvSay s = {{0}, 0, 0}; FvModel m; if (fv_models(glb, &m, &s)) fv_free(&m); return fv_end(&s, NULL); }
    if (strcmp(verb, "make")) { fprintf(stderr, "error: %s is not a command\n%s", verb, FV_HELP); return 2; }
    if (strcmp(kind, "vehicle")) {
        static const struct { const char *k, *miss; } K[] = {{"prop", "the .ytyp with the archetype and the .ydr export"}, {"clothes", "the fit to the game's ped skeleton (bone names and weights), the .ydd export and the shop .meta or component .ymt"}, {"ped", "the game's ped skeleton, peds.meta, the .ymt of variations and the .yft/.ydd export"}};
        for (int i = 0; i < 3; i++) if (!strcmp(kind, K[i].k)) { printf("not available: fivem kind %s. Missing: %s. Nothing was written.\nnext: docs/studio/fivem.md, section \"Other kinds\"\n", kind, K[i].miss); return 3; }
        fprintf(stderr, "error: --kind takes vehicle (prop, clothes and ped are not available yet)\n"); return 2;
    }
    if (!out) { fprintf(stderr, "error: say where to write: -o <folder>\n"); return 2; }
    if (!fv_isname(c.name)) { fprintf(stderr, "error: --name takes small letters, digits and _, at most 24, starting with a letter: it is the spawn name\n"); return 2; }
    if (!c.audio) c.audio = c.electric ? "raiden" : "sandking";
    if (!fv_word(c.cls) || !fv_word(c.audio)) { fprintf(stderr, "error: --class and --audio take a name of the game, like VC_OFF_ROAD and raiden\n"); return 2; }
    if (!(c.mass >= 100 && c.mass <= 60000)) { fprintf(stderr, "error: --mass is in kg, 100 to 60000\n"); return 2; }
    if (c.color < 0 || c.color > 160) { fprintf(stderr, "error: --color is a paint number of the game, 0 (black) to 160\n"); return 2; }
    FvSay s = {{0}, 0, 0}; FvModel m; if (!fv_models(glb, &m, &s)) return fv_end(&s, NULL);
    if (s.bad) { fv_free(&m); fv_say(&s, 0, "nothing was written"); return fv_end(&s, "fix the model first"); }
    if (c.livery < 0) { char p[4200]; const size_t n = strlen(glb); snprintf(p, sizeof p, "%.*s_sign_1.png", (int)(n > 4 && n < 4100 ? n - 4 : 0), glb); c.livery = !access(p, R_OK); } if (c.livery > 8) c.livery = 8;
    const FvNode *w = fv_node(&m, "wheel_lf"); c.wheel = w ? .68 * w->at[1] : .27; c.label = label && label[0] ? label : c.name; c.m = &m; StB b = {0};
    fv_manifest(&b, &c); fv_put(out, "fxmanifest.lua", &b, &s); fv_names(&b, &c); fv_put(out, "names.lua", &b, &s); fv_vehicles(&b, &c); fv_put(out, "data/vehicles.meta", &b, &s); fv_handling(&b, &c); fv_put(out, "data/handling.meta", &b, &s); fv_variations(&b, &c); fv_put(out, "data/carvariations.meta", &b, &s);
    fv_free(&m); const int have = fv_stream(out, c.name, from, &s); fv_say(&s, 0, "written: %s (fxmanifest.lua, names.lua, data/*.meta)", out);
    if (have < 2) { fv_say(&s, 0, "NOT READY FOR THE GAME: stream/%s.yft and stream/%s.ytd are missing; katana does not write them", c.name, c.name); char nx[700]; snprintf(nx, sizeof nx, "make them with plugins/fivem (README.md there says what to install), then katana studio fivem make ... --stream <folder>"); printf("%s", s.out.p); free(s.out.p); printf("next: %s\nstudio fivem: %s\n", nx, s.bad ? "FAILED (defects above)" : "INCOMPLETE (no game files)"); return s.bad ? 1 : 3; }
    return fv_end(&s, "copy the folder to the server's resources, add `ensure <folder>` to server.cfg and spawn it by its name");
}
