/* ---------- studio/object/tool.c: a ferramenta StudioMake: um pedido basta ---------- */
static const char CT_STMAKE_DESC[] =
    "Make any 3D object from one sentence, and its finished FiveM resource. One call does the whole request, no other tool is needed: StudioMake(request=\"taco de beisebol\", fivem=true). "
    "Use it for: faca, crie, gere, monte, modele um objeto, item, prop, movel, arma, brinquedo, comida (bat, crate, chair, helmet, bottle, tree...). request = the user's own words, Portuguese or English. "
    "fivem=true also exports, checks, and installs in the server when its folder is configured. A bat, crate, barrel, drum, sword, knife, axe, spear, staff, shield, bow or crossbow with only a color or material takes about a minute; anything else, or any other detail, is drawn and turned into 3D here, about half an hour: tell the user before. "
    "If it stops, the same call goes on from there. A car goes to the car maker by itself; a person is StudioCharacter, a building is StudioWorld. Then give the user the last lines of the answer.";
static const char CT_STMAKE_PROPS[] =
    "\"request\": {\"type\": \"string\", \"description\": \"The user's words: cadeira vermelha de madeira\"}, \"fivem\": {\"type\": \"boolean\", \"description\": \"true when the user wants it in FiveM or GTA\"}, "
    "\"photo\": {\"type\": \"string\", \"description\": \"Only if the user gave a photo of the object: its path\"}, \"size\": {\"type\": \"number\", \"description\": \"Real size of the longest side, in metres; give it when the object is unusual\"}, "
    "\"look\": {\"type\": \"string\", \"description\": \"The object in English, one phrase with materials and colors, for an unusual object: red wooden kitchen chair with a straw seat\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"Only if the user gave one\"}, \"out\": {\"type\": \"string\", \"description\": \"Folder; default objects/<name>\"}, \"seed\": {\"type\": \"integer\", \"description\": \"Another number makes another version\"}";
/* roda com a saida ao vivo (terminal e desktop); a placa do modelo de linguagem so e solta quando ha rede para rodar */
static void ct_stmake(const char *js, const char *end, char *out, size_t cap) {
    char *req = ct_str(js, end, "request"), *look = ct_str(js, end, "look"), *photo = ct_str(js, end, "photo"); ObAsk a; char err[600];
    if ((!req || !req[0]) && (!look || !look[0])) { snprintf(out, cap, "error: request is missing. Example: StudioMake(request=\"taco de beisebol\", fivem=true)"); goto end; }
    const char *t = req && req[0] ? req : look; const int heavy = ob_read(t, look, &a, err, sizeof err) && ((photo && photo[0] && a.way != 'v') || !a.way || a.way == 'V'); while (*t == '-' || *t == ' ') t++;      /* o texto nao vira opcao */
    StRun r = stt_new("studio"); stt_word(&r, "make-object"); stt_word(&r, t); if (ct_bool(js, end, "fivem")) stt_word(&r, "--fivem"); static const char *const O[] = {"photo", "size", "look", "name", "seed"}; for (size_t i = 0; i < sizeof O / sizeof *O; i++) { char o[20]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(&r, js, end, O[i], o); } stt_opt(&r, js, end, "out", "-o");
    if (r.bad) snprintf(out, cap, "error: the command could not be prepared (an argument is too long)");
    else {
        sb_f(&r.cmd, " 2>&1 </dev/null"); RenderGpu g; if (heavy) render_gpu_release(&g); int rc = 0; g_ui_live = 1; g_live_total = 0; char *o = run_collect(r.cmd.p, 0, 12000, &rc); g_ui_live = 0; if (heavy) render_gpu_restore(&g);
        if (!o) snprintf(out, cap, "error: the command could not be started");
        else {      /* o andamento ja foi visto: para o modelo ficam as linhas do resultado */
            size_t k = 0; out[0] = 0; for (const char *l = o; *l && k + 2 < cap; ) { const size_t m = strcspn(l, "\n"); if (l[0] != '[' && m) k += (size_t)snprintf(out + k, cap - k, "%.*s\n", (int)m, l); l += m + (l[m] == '\n'); }
            if (rc && k < cap && !strstr(out, "error")) snprintf(out + k, cap - k, "error: it stopped before the end (exit code %d). The same call goes on from there\n", rc);
        }
        free(o);
    }
    free(r.cmd.p);
end: free(req); free(look); free(photo);
}
/* a conversa pede um objeto 3D? a chamada pronta vai junto do pedido */
static size_t ob_hint(const char *req, char *out, size_t cap) {
    out[0] = 0; if (!req || !*req || strlen(req) > 1200) return 0; char *f = malloc(strlen(req) + 1), *sv = NULL; if (!f) return 0; sh_fold(req, f, ""); int make = 0, three = 0, code = 0;
    for (char *w = strtok_r(f, " ", &sv); w; w = strtok_r(NULL, " ", &sv)) { make |= ob_in("crie|cria|criar|gere|gera|gerar|faca|faz|fazer|monte|quero|modele|exporte|make|create|generate|build|model|export", w); three |= ob_in("fivem|gta|3d|glb|prop|props|objeto|object|modelo", w); code |= ob_in("classe|class|funcao|function|script|codigo|code|site|pagina|page|app|aplicativo|tabela|table|imagem|image|desenho|picture|video|api|teste|tests|json|banco", w); }
    free(f); if (!make || !three || code) return 0; ObAsk a; char err[600]; if (!ob_read(req, NULL, &a, err, sizeof err) || !a.n || strchr("vph", a.way ? a.way : ' ')) return 0;
    return (size_t)snprintf(out, cap, "[katana: this katana makes 3D objects by itself. One call does the whole request: StudioMake(request=\"<the user's words>\"%s). It takes %s and needs no other tool; then give the user its last lines.]", a.fivem ? ", fivem=true" : "", a.way && a.way != 'V' ? "about a minute" : "about half an hour (say so first)");
}
