/* ---------- studio/import/tool.c: ferramentas do modulo studio_import (docs/studio/tools.md) ---------- */
static const char CT_STMODEL_DESC[] =
    "Bring a 3D model made elsewhere (.glb .gltf .obj .fbx) into a game with every triangle, texture and bone weight, plus lighter copies for distance (50%, 20%, 8%). "
    "kind=person: skeleton if missing, idle, walk, run. kind=vehicle: wheels that turn. kind=model: anything else. op=check: only list the defects of a file.";
static const char CT_STMODEL_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"import\", \"check\"], \"description\": \"Default import\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The model\"}, "
    "\"kind\": {\"type\": \"string\", \"enum\": [\"person\", \"vehicle\", \"model\"], \"description\": \"Default model\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"Name of the part: a-z 0-9 _\"}, "
    "\"height\": {\"type\": \"number\", \"description\": \"Metres\"}, \"length\": {\"type\": \"number\", \"description\": \"Metres, for vehicles\"}, "
    "\"front\": {\"type\": \"string\", \"description\": \"Where the front points: +z, -z, +x or -x\"}, \"up\": {\"type\": \"string\"}, "
    "\"lods\": {\"type\": \"integer\", \"description\": \"Copies for distance, 0 to 5. Default 3\"}, "
    "\"tris\": {\"type\": \"integer\", \"description\": \"Only to reduce the main model on purpose\"}";
static const char CT_STANIM_DESC[] =
    "Animations of a character. op=add: put idle, walk and run on a model of a person (skeleton made if missing); other actions are not made, they come from files that already have them. op=show: a picture sheet of one animation of a .glb, with a check of what moves.";
static const char CT_STANIM_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"add\", \"show\"]}, \"file\": {\"type\": \"string\", \"description\": \"The model\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder for add; .png for show\"}, \"animation\": {\"type\": \"string\", \"description\": \"For show: its name\"}, \"height\": {\"type\": \"number\", \"description\": \"Metres\"}";
static const char CT_STSCENE_DESC[] =
    "Place a model in the scene of a Godot project: copies it with collision (and controls for a person or vehicle) and adds it at a position. Levels of a Studio game are written in its description, with Studio. Terrain, cities and buildings are made by StudioWorld; weather and other engines are not available yet.";
static const char CT_STSCENE_PROPS[] =
    "\"project\": {\"type\": \"string\", \"description\": \"Folder of the Godot project\"}, \"scene\": {\"type\": \"string\", \"description\": \"Scene inside it, like main.tscn\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The model\"}, \"kind\": {\"type\": \"string\", \"enum\": [\"person\", \"vehicle\", \"model\"], \"description\": \"Default model\"}, "
    "\"at\": {\"type\": \"string\", \"description\": \"x,y,z in metres. Default 0,0,0\"}, \"name\": {\"type\": \"string\"}, \"height\": {\"type\": \"number\", \"description\": \"Metres\"}";
static const char CT_STEXPORT_DESC[] =
    "Send a 3D model to a Godot or Unreal project, with collision and the code to use it. Exporting a whole Studio game is not available; to start a game in Godot use StudioMechanics(kind=\"project\").";
static const char CT_STEXPORT_PROPS[] =
    "\"engine\": {\"type\": \"string\", \"enum\": [\"godot\", \"unreal\"]}, \"project\": {\"type\": \"string\", \"description\": \"Folder of the engine project\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The model\"}, \"kind\": {\"type\": \"string\", \"enum\": [\"person\", \"vehicle\", \"model\"], \"description\": \"Default model\"}, "
    "\"name\": {\"type\": \"string\"}, \"height\": {\"type\": \"number\", \"description\": \"Metres\"}";
#ifndef _WIN32
/* katana studio import <kind> <file> -o <out> ...; 0 = kind invalido (erro escrito) */
static int stt_import(StRun *r, const char *js, const char *end, const char *kind, const char *file, const char *dst, char *out, size_t cap) {
    char *k = kind ? strdup(kind) : ct_str(js, end, "kind"); const char *v = k && k[0] ? k : "model";
    if (!stt_in("person|vehicle|model", v)) { snprintf(out, cap, "error: kind must be person, vehicle or model"); free(k); return 0; }
    *r = stt_new("studio"); stt_word(r, "import"); stt_word(r, v); stt_word(r, file); stt_word(r, "-o"); stt_word(r, dst);
    static const char *const O[] = {"name", "height", "length", "front", "up", "lods", "tris"}; for (size_t i = 0; i < sizeof O / sizeof *O; i++) { char o[20]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(r, js, end, O[i], o); }
    free(k); return 1;
}
#endif
STT_TOOL(ct_stmodel, {
    static const char EX[] = "StudioModel(file=\"art/hero.glb\", kind=\"person\", out=\"parts\")"; char *op = ct_str(js, end, "op"), *f = stt_need(js, end, "file", EX, out, cap), *d = NULL; StRun r;
    if (!f) goto done;
    if (op && !strcmp(op, "check")) { r = stt_new("studio"); stt_word(&r, "import"); stt_word(&r, "check"); stt_word(&r, f); stt_opt(&r, js, end, "kind", NULL); stt_go(&r, out, cap); goto done; }
    if (op && op[0] && strcmp(op, "import")) { snprintf(out, cap, "error: op must be import or check"); goto done; }
    if ((d = stt_need(js, end, "out", EX, out, cap)) && stt_import(&r, js, end, NULL, f, d, out, cap)) stt_go(&r, out, cap);
done:
    free(op); free(f); free(d);
})
STT_TOOL(ct_stanim, {
    static const char EX[] = "StudioAnimation(op=\"add\", file=\"art/hero.glb\", out=\"parts\")"; char *op = ct_str(js, end, "op"), *f = NULL, *d = NULL; StRun r;
    if (op && !strcmp(op, "show")) {
        const char *a, *b; char *p = stt_need(js, end, "out", "StudioAnimation(op=\"show\", file=\"parts/hero.glb\", animation=\"walk\", out=\"walk.png\")", out, cap); f = p ? stt_need(js, end, "file", EX, out, cap) : NULL;
        if (f) { StB s = {0}; sb_f(&s, "{\"glb\":"); ct_find(js, end, "file", &a, &b); sb_add(&s, a, (size_t)(b - a)); if (ct_find(js, end, "animation", &a, &b)) { sb_f(&s, ",\"animation\":"); sb_add(&s, a, (size_t)(b - a)); }
            sb_f(&s, "}"); r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, "animation"); stt_word(&r, p); stt_word(&r, s.p); free(s.p); stt_go(&r, out, cap); }
        free(p);
    } else if (!op || strcmp(op, "add")) snprintf(out, cap, "error: op must be add or show");
    else if ((f = stt_need(js, end, "file", EX, out, cap)) && (d = stt_need(js, end, "out", EX, out, cap)) && stt_import(&r, js, end, "person", f, d, out, cap)) stt_go(&r, out, cap);
    free(op); free(f); free(d);
})
#ifndef _WIN32
/* leva o modelo para o projeto de um motor; a folha de imagem e o .glb de trabalho ficam em <projeto>/.katana/studio */
static void stt_send(const char *js, const char *end, char *out, size_t cap, const char *opt, const char *place, const char *ex) {
    char *p = stt_need(js, end, "project", ex, out, cap), *f = p ? stt_need(js, end, "file", ex, out, cap) : NULL; struct stat st; StRun r;
    if (f && !stat(f, &st) && S_ISDIR(st.st_mode)) snprintf(out, cap, "not available: exporting a whole game folder. Nothing was written.\nnext: send its models one by one (file=\"<folder>/parts/<name>.glb\"), or start the game in Godot with StudioMechanics(kind=\"project\", engine=\"godot\")");
    else if (f) {
        char w[4300]; snprintf(w, sizeof w, "%.4200s/.katana/studio", p);
        if (stt_import(&r, js, end, NULL, f, w, out, cap)) { stt_word(&r, opt); stt_word(&r, p); if (place) { stt_word(&r, "--place"); stt_word(&r, place); stt_opt(&r, js, end, "at", "--at"); } stt_go(&r, out, cap); }
    }
    free(p); free(f);
}
#endif
STT_TOOL(ct_stscene, { static const char EX[] = "StudioScene(project=\"my-game\", scene=\"main.tscn\", file=\"art/tree.glb\", at=\"4,0,-2\")"; char *s = stt_need(js, end, "scene", EX, out, cap); if (s) stt_send(js, end, out, cap, "--godot", s, EX); free(s); })
STT_TOOL(ct_stexport, {
    char *e = ct_str(js, end, "engine"); const int g = e && !strcmp(e, "godot"); if (!g && (!e || strcmp(e, "unreal"))) snprintf(out, cap, "error: engine must be godot or unreal");
    else stt_send(js, end, out, cap, g ? "--godot" : "--unreal", NULL, "StudioExport(engine=\"godot\", project=\"my-game\", file=\"parts/hero.glb\", kind=\"person\")");
    free(e);
})
