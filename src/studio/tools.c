/* ---------- studio/tools.c: uma ferramenta por capacidade do estudio (docs/studio/tools.md) ----------
 * Cada parte registra a sua (src/studio/<parte>/tool.c, no modulo dela); aqui ficam o ajudante comum e as que nao sao de uma parte so.
 * O trabalho roda noutro processo (o proprio binario): defeito numa peca nao derruba a conversa. O que ainda nao existe responde
 * "not available" com o que usar no lugar; nenhuma ferramenta finge um resultado. */
#define STT_TOOL(fn, ...) static void fn(const char *js, const char *end, char *out, size_t cap) __VA_ARGS__
typedef struct { StB cmd; char tmp[600]; int bad, card; } StRun;      /* linha de comando em construcao e o arquivo temporario do pedido; card: o comando desenha na placa */
static void stt_word(StRun *r, const char *w) { const size_t n = strlen(w) * 4 + 8; char *q = malloc(n); if (!q || !shq(w, q, n)) r->bad = 1; else sb_f(&r->cmd, "%s%s", r->cmd.n ? " " : "", q); free(q); }
static StRun stt_new(const char *sub) {      /* katana <sub> ... */
    StRun r = {{0}, "", 0}; char self[1100]; const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) { r.bad = 1; return r; }
    self[n] = 0; stt_word(&r, self); stt_word(&r, sub); return r;
}
/* argumento do pedido -> opcao do comando; opt NULL = posicional */
static void stt_opt(StRun *r, const char *js, const char *end, const char *key, const char *opt) { char *v = ct_str(js, end, key); if (v && v[0]) { if (opt) stt_word(r, opt); stt_word(r, v); } free(v); }
static void stt_file(StRun *r, const char *s, size_t n) {      /* o pedido vai por arquivo: qualquer tamanho, nada passa pelo shell */
    stu_tmpname(r->tmp, sizeof r->tmp); const int fd = mkstemp(r->tmp); if (fd < 0) { r->tmp[0] = 0; r->bad = 1; return; }
    if (write(fd, s, n) != (ssize_t)n) r->bad = 1;
    close(fd);
}
static void stt_go(StRun *r, char *out, size_t cap) {
    if (r->bad) snprintf(out, cap, "error: the studio command could not be prepared (no temporary file, or an argument is too long)");
    else {
        sb_f(&r->cmd, " 2>&1 </dev/null"); int rc; size_t rn; const int freed = r->card && stu_card_free(); char *res = run_capture(r->cmd.p, 60000, &rc, &rn); stu_card_back(freed);
        if (!res || !rn) snprintf(out, cap, "error: the studio gave no answer (exit code %d)", res ? rc : -1);
        else if (rn < cap) snprintf(out, cap, "%s", res);
        else { const size_t h = cap / 3; const char *t = res + rn - (cap - h - 40); while (*t && *t != '\n') t++; snprintf(out, cap, "%.*s\n...%s", (int)h, res, t); }      /* o fim traz a proxima acao */
        free(res);
    }
    if (r->tmp[0]) unlink(r->tmp);
    free(r->cmd.p);
}
/* idem para o que demora: a saida aparece ao vivo (terminal e desktop); heavy: solta a placa do modelo de linguagem enquanto roda */
static void stt_live(StRun *r, char *out, size_t cap, int heavy) {
    if (r->bad) snprintf(out, cap, "error: the command could not be prepared (an argument is too long)");
    else {
        sb_f(&r->cmd, " 2>&1 </dev/null"); RenderGpu g; if (heavy) render_gpu_release(&g); int rc = 0; g_ui_live = 1; g_live_total = 0; char *o = run_collect(r->cmd.p, 0, 12000, &rc); g_ui_live = 0; if (heavy) render_gpu_restore(&g);
        if (!o) snprintf(out, cap, "error: the command could not be started");
        else {      /* o andamento ja foi visto: para o modelo ficam as linhas do resultado */
            size_t k = 0; out[0] = 0; for (const char *l = o; *l && k + 2 < cap; ) { const size_t m = strcspn(l, "\n"); if (l[0] != '[' && m) k += (size_t)snprintf(out + k, cap - k, "%.*s\n", (int)m, l); l += m + (l[m] == '\n'); }
            if (rc && k < cap && !strstr(out, "error")) snprintf(out + k, cap - k, "error: it stopped before the end (exit code %d). The same call goes on from there\n", rc);
        }
        free(o);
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
        StRun r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, k); stt_word(&r, dst); stt_file(&r, s.p, s.n); char at[610]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); free(s.p); stt_go(&r, out, cap);
    }
done:
    free(kind); free(dst); free(file);
}

/* `fivem` nas ferramentas que gravam um .glb: o modelo pronto vira recurso conferido e instalado (studio/ship.c), na mesma chamada. mark: o que
 * vem antes do caminho do .glb na resposta; NULL = o proprio `out`. O resultado do estudio fica curto: o que vale agora e o recurso */
#define STT_FIVEM "\"fivem\": {\"type\": \"boolean\", \"description\": \"true: also the finished FiveM resource, checked, and installed when the server folder is configured\"}, "
static void stt_ship(const char *js, const char *end, char *out, size_t cap, const char *kind, const char *mark) {
    if (!ct_bool(js, end, "fivem") || !strstr(out, ": ok")) return;
    char glb[1500] = "", *d = ct_str(js, end, "out"); if (!mark) snprintf(glb, sizeof glb, "%s", d ? d : ""); else { const char *l = strstr(out, mark); if (l) { l += strlen(mark); const char *e = strstr(l, ".glb"); if (e && e - l < 1400) snprintf(glb, sizeof glb, "%.*s", (int)(e - l + 4), l); } }
    free(d); if (!glb[0]) return; char car[1600]; const char *k = kind, *s = strrchr(glb, '/'); snprintf(car, sizeof car, "%.*sfivem/%s", s ? (int)(s - glb + 1) : 0, glb, s ? s + 1 : glb); const char *use = glb; if (!strcmp(kind, "prop") && !access(car, R_OK)) { use = car; k = "vehicle"; }      /* StudioFinish deixa ali o carro com os ossos do jogo */
    StRun r = stt_new("studio"); stt_word(&r, "ship"); stt_word(&r, use); stt_word(&r, "--kind"); stt_word(&r, k); stt_opt(&r, js, end, "name", "--name"); stt_opt(&r, js, end, "label", "--label"); if (!strcmp(k, "interior") || !strcmp(k, "map")) stt_opt(&r, js, end, "at", "--at"); if (!strcmp(k, "ped") || !strcmp(k, "clothes")) stt_opt(&r, js, end, "sex", "--sex"); if (!strcmp(k, "clothes")) stt_opt(&r, js, end, "only", "--only");
    size_t n = strlen(out); if (n + 2 < cap) { if (n && out[n - 1] != '\n') out[n++] = '\n'; out[n] = 0; stt_go(&r, out + n, cap - n); } else free(r.cmd.p);
}

/* ---- tecnicas de desenho: uma ferramenta por tecnica, pelo encaixe "studio.tech" (studio/api.h) ---- */
#define STT_NOTYET " If this katana does not have it yet, the call only says so and writes nothing."
#define STT_AUTO " Without part, every material whose class asks for it gets it."
#define STT_FPART "\"file\": {\"type\": \"string\", \"description\": \"The .glb\"}, \"part\": {\"type\": \"string\", \"description\": \"Its material: the name or #number listed by StudioParts\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}"
static void stt_tech(const char *js, const char *end, char *out, size_t cap, const char *name, const char *now) {
    const StTech *t = stu_tech(name);
    if (!t || !t->make) { snprintf(out, cap, "not available: %s is not built in this katana yet (docs/studio/representation.md). Nothing was written.\nnext: %s", name, now); return; }
    char *d = stt_need(js, end, "out", t->example, out, cap); if (!d) return;
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; StRun r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, name); stt_word(&r, d); free(d);
    if (e) stt_file(&r, p, (size_t)(e - p)); else r.bad = 1;
    char at[610]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); r.card = !strcmp(name, "hair"); stt_go(&r, out, cap);
}
#define STT_TECH(fn, name, now) STT_TOOL(fn, { stt_tech(js, end, out, cap, name, now); })
static const char STT_KEEP[] = "tell the user; the choice for this part can already be recorded with StudioParts, and StudioRender draws a preview of the triangles";
static const char CT_STCLUS_DESC[] = "Triangle clusters: split a dense model into clusters with continuous level of detail, so millions of triangles can be drawn." STT_NOTYET;
static const char CT_STDISP_DESC[] = "Micro displacement: pores, leather grain, weave, scales, scratches or stone grain as real geometry, chosen by the class of the material. Keeps textures and skeleton. A large part can be too big for fine grain; the answer says so." STT_AUTO;
static const char CT_STCURV_DESC[] = "Curves on a part: fur, peach fuzz, threads, fringe, grass. For the hair of a person use StudioHair." STT_NOTYET;
static const char CT_STSPLA_DESC[] = "Gaussian splats (.ply) for far scenery, made from a .glb model with its light baked in. Training from photos is not available. Takes minutes.";
static const char CT_STVOLU_DESC[] = "Volumes: fire, smoke (fog, steam, dust) or cloud as a density grid (.kvol) with a picture, or only the picture (.png). A ready scene of that kind; takes minutes.";
static const char CT_STPART_DESC[] = "A picture (.png) of sparks or rain. Not a part a game plays; for debris and splashes in a game use StudioPhysics.";
static const char CT_STLAYE_DESC[] = "Layered shading: clear coat, transmission and refraction for eyes, glass, water, car paint, leather, scales and skin, chosen by the class of the material, written in the .glb." STT_AUTO;
static const char CT_STCLOT_DESC[] = "Cloth: a garment already in the model, settled on the body by simulation, with thickness at its borders. Keeps textures and skeleton. Takes minutes." STT_AUTO;
static const char CT_STHAIR_DESC[] = "Hair for a character that already exists: curves over an inner mass of triangles, as a .kgroom file, with a portrait picture beside it. StudioCharacter already gives hair; use this to change it." STT_NOTYET;
static const char CT_STLIGHT_DESC[] = "Lights and camera of a scene: sun, sky, lamps, shadows, lens. The points of view of a preview are chosen in StudioRender (views, focus)." STT_NOTYET;
static const char CT_STPARTFILE_PROPS[] = STT_FPART ", \"look\": {\"type\": \"string\", \"description\": \"What it should look like\"}";
static const char CT_STEFFECT_PROPS[] = "\"look\": {\"type\": \"string\", \"description\": \"fire, smoke or cloud for volumes; sparks or rain for particles\"}, \"out\": {\"type\": \"string\", \"description\": \"File to write\"}";
static const char CT_STSPLA_PROPS[] = "\"file\": {\"type\": \"string\", \"description\": \"The .glb\"}, \"out\": {\"type\": \"string\", \"description\": \"The .ply to write\"}";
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
    StRun r = stt_new("studio"); stt_word(&r, "compare"); stt_file(&r, p, (size_t)(e - p)); char at[610]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap);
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
