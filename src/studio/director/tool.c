/* ---------- studio/director/tool.c: as quatro ferramentas do projeto de jogo ----------
 * O modelo descreve uma coisa por chamada; nomes, posicoes, ordem e modelos 3D sao do codigo. Cada resposta acaba com a proxima acao. */
static const char CT_GPROJ_DESC[] =
    "A whole game that grows with the user: a real or invented city, people, cars, story in missions, playable in Godot, in a web browser or in Unreal: say which with target. When the user asks for a game in a city: GameProject(op=\"new\", city=\"Belo Horizonte, MG\", language=\"pt\"). For a medieval game: GameProject(op=\"new\", era=\"medieval\", title=\"...\", language=\"pt\"). "
    "Then do what the next: line says. continue does all that is missing by itself, in order (map, photos, models, game), and goes on from where it stopped. Add the story with GameThing, GameChapter and GameMission, then continue again. "
    "show says what exists; check looks for missions nobody can reach; fivem writes the missions for a FiveM server.";
static const char CT_GPROJ_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"new\", \"continue\", \"show\", \"check\", \"make\", \"build\", \"test\", \"fivem\"]}, "
    "\"city\": {\"type\": \"string\", \"description\": \"A real city, with its state or country\"}, \"area\": {\"type\": \"string\", \"description\": \"The neighbourhood the user chose\"}, "
    "\"era\": {\"type\": \"string\", \"enum\": [\"medieval\"], \"description\": \"Instead of city: an invented place of that age, with castle and village\"}, "
    "\"target\": {\"type\": \"string\", \"enum\": [\"godot\", \"web\", \"unreal\", \"all\"], \"description\": \"new, continue, build: the engine of the game; web runs in a browser with nothing to install. Default godot\"}, "
    "\"folder\": {\"type\": \"string\", \"description\": \"The project; may be left out when there is only one here\"}, "
    "\"title\": {\"type\": \"string\"}, \"about\": {\"type\": \"string\", \"description\": \"The story in one or two sentences\"}, \"language\": {\"type\": \"string\", \"enum\": [\"pt\", \"en\"]}, "
    "\"only\": {\"type\": \"string\", \"description\": \"show, make: one thing, by name\"}";
static const char CT_GTHING_DESC[] =
    "Create or change one place, character, vehicle or item of the game project. Send only what changes; positions are chosen when not said. Only what a mission mentions has to exist.";
static const char CT_GTHING_PROPS[] =
    "\"type\": {\"type\": \"string\", \"enum\": [\"place\", \"character\", \"vehicle\", \"item\"]}, \"name\": {\"type\": \"string\"}, "
    "\"look\": {\"type\": \"string\", \"description\": \"What it looks like: age, body, hair and clothes of a person; body and color of a car\"}, "
    "\"kind\": {\"type\": \"string\", \"description\": \"Invented place: city, house, shop, apartments; medieval: realm, castle, village, tavern, church, smithy, keep. Item: object, key, weapon, heal\"}, "
    "\"real\": {\"type\": \"string\", \"description\": \"Place: a real neighbourhood to add: Lourdes, Belo Horizonte, MG\"}, "
    "\"role\": {\"type\": \"string\", \"enum\": [\"player\", \"friend\", \"enemy\", \"civil\"]}, "
    "\"place\": {\"type\": \"string\", \"description\": \"Where it is\"}, \"in\": {\"type\": \"string\", \"description\": \"Place: the city whose door leads to it\"}, "
    "\"model\": {\"type\": \"string\", \"description\": \"A .glb of the user, instead of making one\"}, \"remove\": {\"type\": \"boolean\"}, \"folder\": {\"type\": \"string\"}";
static const char CT_GCHAP_DESC[] = "Create or change a chapter of the timeline of the game project. Chapters come in the order they are created, unless order says otherwise.";
static const char CT_GCHAP_PROPS[] =
    "\"title\": {\"type\": \"string\"}, \"when\": {\"type\": \"string\", \"description\": \"Shown to the player: May 1998\"}, \"text\": {\"type\": \"string\"}, \"hour\": {\"type\": \"number\", \"description\": \"0 to 24\"}, "
    "\"weather\": {\"type\": \"string\", \"enum\": [\"clear\", \"cloudy\", \"rain\", \"fog\"]}, \"order\": {\"type\": \"number\"}, \"remove\": {\"type\": \"boolean\"}, \"folder\": {\"type\": \"string\"}";
static const char CT_GMISS_DESC[] =
    "Create or change one mission of the game project. A step is one of: {do:go,to} {do:talk,to,say} {do:get,item,count} {do:deliver,item,to} {do:drive,vehicle,to} {do:defeat,who,count} {do:escape,who} {do:survive,seconds,who} "
    "{do:choose,ask,options:[{text,flag}]}; any step takes text, seconds and at. say is a list like \\\"maria: You came.\\\". Without after it follows the mission before it.";
static const char CT_GMISS_PROPS[] =
    "\"title\": {\"type\": \"string\"}, \"steps\": {\"type\": \"array\", \"items\": {\"type\": \"object\"}}, \"giver\": {\"type\": \"string\", \"description\": \"Character who offers it; without one it starts alone\"}, "
    "\"chapter\": {\"type\": \"string\"}, \"after\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"Missions that come before\"}, "
    "\"if\": {\"type\": \"string\", \"description\": \"Flag of a choice made before\"}, \"gives\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"Items\"}, \"money\": {\"type\": \"number\"}, "
    "\"text\": {\"type\": \"string\"}, \"remove\": {\"type\": \"boolean\"}, \"folder\": {\"type\": \"string\"}";

/* katana studio project <op> <pasta> [tipo] [@pedido | nome] */
static void dr_tool(const char *js, const char *end, char *out, size_t cap, const char *op, const char *type, const char *only) {
    char *dir = ct_str(js, end, "folder"), at[610]; if (dir && dir[0] == '-') { snprintf(out, cap, "error: folder cannot begin with -\nnext: give another folder"); free(dir); return; }
    StRun r = stt_new("studio"); stt_word(&r, "project"); stt_word(&r, op);
    if ((!dir || !*dir) && !strcmp(op, "new")) { char *t = ct_str(js, end, "title"), s[48] = ""; if (!t || !*t) { free(t); t = ct_str(js, end, "city"); if (t) t[strcspn(t, ",")] = 0; } if (!t || !*t) { free(t); t = ct_str(js, end, "era"); } if (t) dr_slug(t, s, sizeof s); stt_word(&r, s); free(t); } else stt_word(&r, dir ? dir : "");
    if (type) stt_word(&r, type);
    if (only) { if (*only) stt_word(&r, only); }
    else { const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; if (!e) r.bad = 1; else { stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); } }
    if (g_rt_on && dr_word("new|continue|build", op)) {      /* na conversa a chamada espera o jogo ficar pronto, com o andamento na tela: devolver a cada minuto fazia o modelo desistir de esperar */
        if (!getenv("KATANA_PROJECT_WAIT")) setenv("KATANA_PROJECT_WAIT", "7200", 1);
        stt_live(&r, out, cap, 1);
    } else stt_go(&r, out, cap);
    free(dir);
}
static void dr_toolset(const char *js, const char *end, char *out, size_t cap, const char *type) {
    char *rm = ct_str(js, end, "remove"), *id = ct_str(js, end, "id"), *nm = ct_str(js, end, "name"), *ti = ct_str(js, end, "title"); const char *w = id && *id ? id : nm && *nm ? nm : ti && *ti ? ti : NULL; const char *a, *b; int drop = rm && !strcmp(rm, "true"); if (!drop && ct_find(js, end, "remove", &a, &b)) drop = b - a >= 4 && !strncmp(a, "true", 4);
    if (drop && (!w || *w == '-')) snprintf(out, cap, "error: say what to remove, by name"); else dr_tool(js, end, out, cap, drop ? "remove" : "set", drop ? NULL : type, drop ? w : NULL);
    free(rm); free(id); free(nm); free(ti);
}
STT_TOOL(ct_gproject, {
    char *op = ct_str(js, end, "op"), *only = ct_str(js, end, "only"); if (!op || !dr_word("new|continue|show|check|make|build|test|fivem", op)) snprintf(out, cap, "error: op must be new, continue, show, check, make, build, test or fivem\nnext: GameProject(op=\"new\", title=\"...\", about=\"...\") starts a game; GameProject(op=\"show\") says where it stands");
    else { const int one = only && *only && *only != '-' && dr_word("show|make", op); dr_tool(js, end, out, cap, op, NULL, dr_word("new|continue|build", op) ? NULL : one ? only : ""); }
    free(op); free(only);
})
STT_TOOL(ct_gthing, {
    char *t = ct_str(js, end, "type"); const int k = t ? dr_type(t) : -1;
    if (k < 0 || k > DR_ITEM) snprintf(out, cap, "error: type must be place, character, vehicle or item\nnext: GameThing(type=\"character\", name=\"Maria\", role=\"friend\", look=\"...\"); chapters and missions have GameChapter and GameMission"); else dr_toolset(js, end, out, cap, DR_TYPES[k].name);
    free(t);
})
STT_TOOL(ct_gchapter, { dr_toolset(js, end, out, cap, "chapter"); })
STT_TOOL(ct_gmission, { dr_toolset(js, end, out, cap, "mission"); })
static char *dr_skill_text(void) { return dr_file("skill/SKILL.md"); }
