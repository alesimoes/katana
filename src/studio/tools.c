/* ---------- studio/tools.c: uma ferramenta por capacidade do estudio (docs/studio/tools.md) ----------
 * Cada parte registra a sua (src/studio/<parte>/tool.c, no modulo dela); aqui ficam o ajudante comum e as que nao sao de uma parte so.
 * O trabalho roda noutro processo (o proprio binario): defeito numa peca nao derruba a conversa. O que ainda nao existe responde
 * "not available" com o que usar no lugar; nenhuma ferramenta finge um resultado. */
#ifdef _WIN32
#define STT_TOOL(fn, ...) static void fn(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: the studio only works on Linux"); }
#else
#define STT_TOOL(fn, ...) static void fn(const char *js, const char *end, char *out, size_t cap) __VA_ARGS__
typedef struct { StB cmd; char tmp[40]; int bad; } StRun;      /* linha de comando em construcao e o arquivo temporario do pedido */
static void stt_word(StRun *r, const char *w) { const size_t n = strlen(w) * 4 + 8; char *q = malloc(n); if (!q || !shq(w, q, n)) r->bad = 1; else sb_f(&r->cmd, "%s%s", r->cmd.n ? " " : "", q); free(q); }
static StRun stt_new(const char *sub) {      /* katana <sub> ... */
    StRun r = {{0}, "", 0}; char self[1100]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) { r.bad = 1; return r; }
    self[n] = 0; stt_word(&r, self); stt_word(&r, sub); return r;
}
/* argumento do pedido -> opcao do comando; opt NULL = posicional */
static void stt_opt(StRun *r, const char *js, const char *end, const char *key, const char *opt) { char *v = ct_str(js, end, key); if (v && v[0]) { if (opt) stt_word(r, opt); stt_word(r, v); } free(v); }
static void stt_file(StRun *r, const char *s, size_t n) {      /* o pedido vai por arquivo: qualquer tamanho, nada passa pelo shell */
    snprintf(r->tmp, sizeof r->tmp, "/tmp/katana-studio-XXXXXX"); const int fd = mkstemp(r->tmp); if (fd < 0) { r->tmp[0] = 0; r->bad = 1; return; }
    if (write(fd, s, n) != (ssize_t)n) r->bad = 1;
    close(fd);
}
static void stt_go(StRun *r, char *out, size_t cap) {
    if (r->bad) snprintf(out, cap, "error: the studio command could not be prepared (no temporary file, or an argument is too long)");
    else {
        sb_f(&r->cmd, " 2>&1 </dev/null"); int rc; size_t rn; char *res = run_capture(r->cmd.p, 60000, &rc, &rn);
        if (!res || !rn) snprintf(out, cap, "error: the studio gave no answer (exit code %d)", res ? rc : -1);
        else if (rn < cap) snprintf(out, cap, "%s", res);
        else { const size_t h = cap / 3; const char *t = res + rn - (cap - h - 40); while (*t && *t != '\n') t++; snprintf(out, cap, "%.*s\n...%s", (int)h, res, t); }      /* o fim traz a proxima acao */
        free(res);
    }
    if (r->tmp[0]) unlink(r->tmp);
    free(r->cmd.p);
}
/* valor de key; se faltar, escreve o erro com o exemplo e devolve NULL. Nome que comeca com '-' viraria opcao do comando */
static char *stt_need(const char *js, const char *end, const char *key, const char *ex, char *out, size_t cap) {
    char *v = ct_str(js, end, key); if (v && v[0] && v[0] != '-') return v;
    snprintf(out, cap, "error: %s is %s. Example: %s", key, v && v[0] ? "not a valid path" : "missing", ex); free(v); return NULL;
}
static int stt_in(const char *list, const char *w) { char a[600], b[80]; snprintf(a, sizeof a, "|%s|", list); snprintf(b, sizeof b, "|%.70s|", w); return w[0] && !strchr(w, '|') && strstr(a, b) != NULL; }
/* chama a parte que faz `kind`: os argumentos inteiros sao a descricao. as: nome que a parte da para `file` ("glb", "on"), ou NULL */
static void stt_part(const char *js, const char *end, char *out, size_t cap, const char *kinds, const char *def, const char *as, const char *ex) {
    char *kind = ct_str(js, end, "kind"), *dst = stt_need(js, end, "out", ex, out, cap), *file = NULL; const char *k = kind && kind[0] ? kind : def;
    if (dst && !stt_in(kinds, k)) { snprintf(out, cap, "error: kind \"%.60s\" does not exist. Use one of: %s", k, kinds); goto done; }
    if (!dst || (as && !(file = stt_need(js, end, "file", ex, out, cap)))) goto done;
    {
        const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL, *a, *b; if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object. Example: %s", ex); goto done; }
        StB s = {0}; sb_f(&s, "{"); if (as && ct_find(js, end, "file", &a, &b)) { sb_f(&s, "\"%s\":", as); sb_add(&s, a, (size_t)(b - a)); sb_f(&s, ","); }
        sb_add(&s, p + 1, (size_t)(e - p - 1));
        StRun r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, k); stt_word(&r, dst); stt_file(&r, s.p, s.n); char at[60]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); free(s.p); stt_go(&r, out, cap);
    }
done:
    free(kind); free(dst); free(file);
}
#endif

/* ---- personagem: o modulo body (Blender com MPFB, instalados pelo usuario) quando esta nesta compilacao ---- */
static const char CT_STCHAR_DESC[] =
    "Make a realistic person as a .glb with skin, face, clothes and skeleton (needs Blender with the MPFB extension, installed by the user). No hair: that is StudioHair. "
    "For a character model you already have, use StudioModel(kind=\"person\"). op=style: measure only the colors of hair and clothes in a photo, never the face.";
static const char CT_STCHAR_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"style\"], \"description\": \"Default make\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"File to write: .glb for make, .json for style\"}, "
    "\"sex\": {\"type\": \"string\", \"enum\": [\"female\", \"male\"]}, \"age\": {\"type\": \"number\"}, \"height\": {\"type\": \"number\", \"description\": \"Metres\"}, "
    "\"build\": {\"type\": \"string\", \"enum\": [\"slim\", \"average\", \"athletic\", \"strong\", \"heavy\"]}, "
    "\"outfit\": {\"type\": \"string\", \"enum\": [\"casual\", \"work\", \"elegant\", \"sport\"]}, "
    "\"photo\": {\"type\": \"string\", \"description\": \"For style: the picture\"}";
STT_TOOL(ct_stchar, {
    char *op = ct_str(js, end, "op"), *dst = stt_need(js, end, "out", "StudioCharacter(sex=\"female\", age=30, out=\"parts/hero.glb\")", out, cap), *ph = NULL; const ModCmd *c;
    if (!dst) goto done;
    if (op && !strcmp(op, "style")) {
        if (!(ph = stt_need(js, end, "photo", "StudioCharacter(op=\"style\", photo=\"ref.jpg\", out=\"style.json\")", out, cap))) goto done;
        StRun r = stt_new("studio"); stt_word(&r, "import"); stt_word(&r, "style"); stt_word(&r, ph); stt_word(&r, "-o"); stt_word(&r, dst); stt_go(&r, out, cap); goto done;
    }
    if (op && op[0] && strcmp(op, "make")) { snprintf(out, cap, "error: op must be make or style"); goto done; }
    if (mod_cmd_owner("body", &c) < 0) { snprintf(out, cap, "not available: this katana has no character maker (module body). Nothing was written.\nnext: use a realistic model with a skeleton that the user has, with StudioModel(op=\"import\", kind=\"person\", file=..., out=...)"); goto done; }
    { const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char *j = e ? strndup(p, (size_t)(e - p)) : strdup("{}"); StRun r = stt_new("body"); stt_word(&r, "make"); stt_word(&r, j ? j : "{}"); stt_word(&r, dst); free(j); stt_go(&r, out, cap); }
done:
    free(op); free(dst); free(ph);
})

/* ---- tecnicas de desenho: uma ferramenta por tecnica, pelo encaixe "studio.tech" (studio/api.h) ---- */
#define STT_NOTYET " If this katana does not have it yet, the call only says so and writes nothing."
#define STT_FPART "\"file\": {\"type\": \"string\", \"description\": \"The .glb\"}, \"part\": {\"type\": \"string\", \"description\": \"Its material: the name or #number listed by StudioParts\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}"
#ifndef _WIN32
static void stt_tech(const char *js, const char *end, char *out, size_t cap, const char *name, const char *now) {
    const StTech *t = stu_tech(name);
    if (!t || !t->make) { snprintf(out, cap, "not available: %s is not built in this katana yet (docs/studio/representation.md). Nothing was written.\nnext: %s", name, now); return; }
    char *d = stt_need(js, end, "out", t->example, out, cap); if (!d) return;
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; StRun r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, name); stt_word(&r, d); free(d);
    if (e) stt_file(&r, p, (size_t)(e - p)); else r.bad = 1;
    char at[60]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap);
}
#endif
#define STT_TECH(fn, name, now) STT_TOOL(fn, { stt_tech(js, end, out, cap, name, now); })
static const char STT_KEEP[] = "tell the user; the choice for this part can already be recorded with StudioParts, and StudioRender draws a preview of the triangles";
static const char CT_STCLUS_DESC[] = "Triangle clusters: split a dense model into clusters with continuous level of detail, so millions of triangles can be drawn." STT_NOTYET;
static const char CT_STDISP_DESC[] = "Micro displacement: pores, stitches, scratches or stone grain as real relief on a part." STT_NOTYET;
static const char CT_STCURV_DESC[] = "Curves on a part: fur, peach fuzz, threads, fringe, grass. For the hair of a person use StudioHair." STT_NOTYET;
static const char CT_STSPLA_DESC[] = "Gaussian splats: a place or far scenery made from photos." STT_NOTYET;
static const char CT_STVOLU_DESC[] = "Volumes: smoke, fog, fire, clouds or dust as a density grid." STT_NOTYET;
static const char CT_STPART_DESC[] = "Particles: sparks, debris, rain, spray, leaves in the wind." STT_NOTYET;
static const char CT_STLAYE_DESC[] = "Layered shading of a part: eyes, water, glass, lenses, car paint, wet or worn surfaces." STT_NOTYET;
static const char CT_STCLOT_DESC[] = "Cloth: a garment simulated on a body, with real thickness at the edges." STT_NOTYET;
static const char CT_STHAIR_DESC[] = "Hair, beard, eyebrows and lashes for a character: curves over an inner mass of triangles." STT_NOTYET;
static const char CT_STLIGHT_DESC[] = "Lights and camera of a scene: sun, sky, lamps, shadows, lens. The points of view of a preview are chosen in StudioRender (views, focus)." STT_NOTYET;
static const char CT_STPARTFILE_PROPS[] = STT_FPART ", \"look\": {\"type\": \"string\", \"description\": \"What it should look like\"}";
static const char CT_STEFFECT_PROPS[] = "\"look\": {\"type\": \"string\", \"description\": \"What it should look like\"}, \"seconds\": {\"type\": \"number\"}, \"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, y, z] in metres\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}";
static const char CT_STSPLA_PROPS[] = "\"photos\": {\"type\": \"string\", \"description\": \"Folder with the photos\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}";
static const char CT_STHAIR_PROPS[] = "\"file\": {\"type\": \"string\", \"description\": \"The character .glb\"}, \"style\": {\"type\": \"string\", \"description\": \"Length, shape and curl in words\"}, \"color\": {\"type\": \"string\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}";
static const char CT_STLIGHT_PROPS[] = "\"file\": {\"type\": \"string\", \"description\": \"The scene or .glb\"}, \"light\": {\"type\": \"string\", \"description\": \"The light in words\"}, \"camera\": {\"type\": \"string\", \"description\": \"The camera in words\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}";
STT_TECH(ct_stclus, "clusters", "tell the user; StudioModel already keeps every triangle and writes copies for distance")
STT_TECH(ct_stdisp, "displacement", STT_KEEP)
STT_TECH(ct_stcurv, "curves", STT_KEEP)
STT_TECH(ct_stspla, "splats", "tell the user")
STT_TECH(ct_stvolu, "volume", "tell the user; StudioPhysics(kind=\"smoke\") makes a simple column of smoke out of triangles")
STT_TECH(ct_stpart, "particles", "tell the user; StudioPhysics has simple burst, splash and shatter effects made of triangles")
STT_TECH(ct_stlaye, "layers", STT_KEEP)
STT_TECH(ct_stclot, "cloth", STT_KEEP)
STT_TECH(ct_sthair, "hair", "tell the user; hair that is already in an imported model is kept by StudioModel")
STT_TECH(ct_stlight, "light", "tell the user; to look at a model from chosen angles use StudioRender(views=[\"front\",[30,15]], focus=\"head\"), which has one fixed light")

/* ---- classe e tecnica de cada parte; comparar duas tecnicas ---- */
static const char CT_STPARTS_DESC[] =
    "What each part (material) of a .glb is made of and how it is drawn, kept in the file. op=list: class, technique and triangles of each part; a class guessed from the name is marked. "
    "op=set: give a part its class (hair, fur, eye, skin, cloth, leather, metal, glass, wood, stone, foliage...), which brings its usual technique, or another technique. op=techniques: every class and technique, and which ones work now.";
static const char CT_STPARTS_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"list\", \"set\", \"techniques\"]}, \"file\": {\"type\": \"string\", \"description\": \"The .glb\"}, "
    "\"part\": {\"type\": \"string\", \"description\": \"For set: name of the part, its #number in the list, or * for all\"}, \"class\": {\"type\": \"string\"}, "
    "\"technique\": {\"type\": \"string\", \"enum\": [\"clusters\", \"displacement\", \"curves\", \"splats\", \"volume\", \"particles\", \"layers\", \"cloth\", \"default\"], \"description\": \"The main one\"}, "
    "\"also\": {\"type\": \"string\", \"description\": \"Added techniques: displacement,curves\"}, \"out\": {\"type\": \"string\", \"description\": \"Default: the same file\"}";
STT_TOOL(ct_stparts, {
    static const char EX[] = "StudioParts(op=\"set\", file=\"parts/hero.glb\", part=\"jacket\", class=\"leather\")"; char *op = ct_str(js, end, "op"), *f = NULL, *p = NULL; StRun r;
    if (op && !strcmp(op, "techniques")) { r = stt_new("studio"); stt_word(&r, "parts"); stt_word(&r, op); stt_go(&r, out, cap); }
    else if (!op || (strcmp(op, "list") && strcmp(op, "set"))) snprintf(out, cap, "error: op must be list, set or techniques");
    else if ((f = stt_need(js, end, "file", EX, out, cap)) != NULL && (*op == 'l' || (p = stt_need(js, end, "part", EX, out, cap)) != NULL)) {
        r = stt_new("studio"); stt_word(&r, "parts"); stt_word(&r, f); if (p) stt_word(&r, p); int n = 0;
        static const char *const K[] = {"class", "technique", "also", "out"}; for (int i = 0; p && i < 4; i++) { char *v = ct_str(js, end, K[i]); if (v && (v[0] || i == 2)) { StB s = {0}; sb_f(&s, "%s=", K[i]); sb_s(&s, v); stt_word(&r, s.p); free(s.p); n += i < 3; } free(v); }
        if (p && !n) { snprintf(out, cap, "error: give class, technique or also. Example: %s", EX); free(r.cmd.p); } else stt_go(&r, out, cap);
    }
    free(op); free(f); free(p);
})
static const char CT_STCOMP_DESC[] =
    "Compare two techniques for a part against a reference picture (photo or path traced), with the same camera and light. a and b are techniques, drawn now, or pictures that already exist. Says which is closer and writes the three side by side; the user has the last word. A technique that nothing here can draw is answered with not available.";
static const char CT_STCOMP_PROPS[] =
    "\"reference\": {\"type\": \"string\", \"description\": \"The picture to match\"}, \"a\": {\"type\": \"string\", \"description\": \"Technique or picture\"}, \"b\": {\"type\": \"string\", \"description\": \"Technique or picture\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The .glb, when a or b is a technique\"}, \"part\": {\"type\": \"string\"}, \"camera\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[yaw, pitch] in degrees; [0, 0] is the front\"}, "
    "\"light\": {\"type\": \"string\"}, \"out\": {\"type\": \"string\", \"description\": \"Folder for the pictures\"}";
STT_TOOL(ct_stcomp, {
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object"); return; }
    StRun r = stt_new("studio"); stt_word(&r, "compare"); stt_file(&r, p, (size_t)(e - p)); char at[60]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap);
})

/* ---- testar e jogar: jogo do estudio (game.json) ou projeto de motor ---- */
static const char CT_STTEST_DESC[] =
    "Test a game folder by building and playing it automatically: every level, errors, a picture of the page or of the engine. For a game made with Studio it also repairs what it can; for a Godot, Unreal or browser project it runs the project's check. Can take minutes.";
static const char CT_STTEST_PROPS[] = "\"folder\": {\"type\": \"string\", \"description\": \"The game folder\"}";
STT_TOOL(ct_sttest, {
    char *d = stt_need(js, end, "folder", "StudioTest(folder=\"ember-vault\")", out, cap); struct stat st; char p[4500]; if (!d) return;
    if (stat(d, &st) || !S_ISDIR(st.st_mode)) snprintf(out, cap, "error: %.300s is not a folder. Make the game first with Studio(op=\"make\")", d);
    else { snprintf(p, sizeof p, "%.4000s/game.json", d); const int own = access(p, F_OK) == 0; StRun r = stt_new(own ? "studio" : "game"); stt_word(&r, own ? "make" : "check"); stt_word(&r, d); stt_go(&r, out, cap); }
    free(d);
})

/* ---- mecanicas e IA: a parte e o modulo studio_mechanics; a ferramenta fica aqui porque ele tambem serve sem o estudio ---- */
static const char CT_STMECH_DESC[] =
    "Ready game mechanics: inventory, quests, shops, skills, enemy AI, levels proved to be finishable, balance measured by simulated players. "
    "kind=project: a playable project in out (a new folder) for engine web or godot. kind=level: levels (.json). kind=mechanics: one script (.js). kind=balance: numbers (.json). "
    "game says only what differs, like {\"kind\":\"caves\",\"levels\":3}; a wrong value is answered with the valid ones.";
static const char CT_STMECH_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"project\", \"level\", \"mechanics\", \"balance\"]}, "
    "\"game\": {\"type\": \"object\", \"description\": \"The game: kind (rooms, caves, ...), levels, things, quests...\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"New folder for project; file for the others\"}, "
    "\"engine\": {\"type\": \"string\", \"enum\": [\"web\", \"godot\"], \"description\": \"For project. Default web\"}";
STT_TOOL(ct_stmech, {
    static const char EX[] = "StudioMechanics(kind=\"level\", game={\"kind\":\"caves\"}, out=\"level.json\")"; char *k = ct_str(js, end, "kind"); const char *a, *b;
    if (!k || strcmp(k, "project")) { free(k); stt_part(js, end, out, cap, "project|level|mechanics|balance", "", NULL, EX); return; }
    free(k); char *d = stt_need(js, end, "out", "StudioMechanics(kind=\"project\", game={\"kind\":\"caves\"}, engine=\"godot\", out=\"my-game\")", out, cap); if (!d) return;
    char *t = ct_str(js, end, "game"); const int has = ct_find(js, end, "game", &a, &b); char *g = t ? t : has ? strndup(a, (size_t)(b - a)) : strdup("{}");
    StRun r = stt_new("game"); stt_word(&r, "new"); stt_word(&r, d); stt_word(&r, "--mechanics"); stt_word(&r, g ? g : "{}"); stt_opt(&r, js, end, "engine", "--engine"); stt_go(&r, out, cap); free(g); free(d);
})
