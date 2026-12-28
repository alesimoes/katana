/* ---------- studio/fivem/tool.c: ferramenta StudioFivem (docs/studio/tools.md) ---------- */
static const char CT_STFIVEM_DESC[] =
    "Turn a .glb into a FiveM (GTA V) server resource: checks bones, direction, triangles and textures, writes fxmanifest.lua and the vehicle metas, checks the game files. kind=vehicle only; prop, clothes and ped are not available yet. "
    "The game files (.yft .ytd) come from the external plugin plugins/fivem: without them the answer says INCOMPLETE and the car does not appear in the game.";
static const char CT_STFIVEM_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"check\"], \"description\": \"Default make\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The .glb; for check, also a resource folder\"}, "
    "\"kind\": {\"type\": \"string\", \"enum\": [\"vehicle\", \"prop\", \"clothes\", \"ped\"], \"description\": \"Default vehicle\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder of the resource\"}, \"name\": {\"type\": \"string\", \"description\": \"Spawn name: a-z 0-9 _\"}, "
    "\"label\": {\"type\": \"string\", \"description\": \"Name shown in the game\"}, \"mass\": {\"type\": \"number\", \"description\": \"kg\"}, "
    "\"stream\": {\"type\": \"string\", \"description\": \"Folder with the .yft and .ytd made by the plugin\"}";
STT_TOOL(ct_stfivem, {
    static const char EX[] = "StudioFivem(file=\"truck.glb\", name=\"wedge\", out=\"resources/wedge\")"; char *op = ct_str(js, end, "op"); char *f = stt_need(js, end, "file", EX, out, cap); StRun r;
    if (f && op && !strcmp(op, "check")) { r = stt_new("studio"); stt_word(&r, "fivem"); stt_word(&r, "check"); stt_word(&r, f); stt_go(&r, out, cap); }
    else if (f && op && op[0] && strcmp(op, "make")) snprintf(out, cap, "error: op must be make or check");
    else if (f) {
        char *d = stt_need(js, end, "out", EX, out, cap), *n = d ? stt_need(js, end, "name", EX, out, cap) : NULL;
        if (n) { r = stt_new("studio"); stt_word(&r, "fivem"); stt_word(&r, "make"); stt_word(&r, f); stt_word(&r, "-o"); stt_word(&r, d); stt_word(&r, "--name"); stt_word(&r, n);
            static const char *const O[] = {"kind", "label", "mass", "stream"}; for (int i = 0; i < 4; i++) { char o[20]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(&r, js, end, O[i], o); } stt_go(&r, out, cap); }
        free(d); free(n);
    }
    free(op); free(f);
})
