/* ---------- studio/vehicle/tool.c: a ferramenta StudioVehicle: um pedido basta; tipo, cor, desenho, nome e recurso saem do codigo ---------- */
static const char CT_STVEH_DESC[] =
    "Make a car or pickup, and its finished FiveM resource, from one sentence. request = the user's own words, in any order, English or Portuguese; nothing else is needed: "
    "StudioVehicle(request=\"carro preto com chamas\", fivem=true). fivem=true also exports, checks, and installs in the server when its folder is configured; the answer gives the ensure line and the chat command. "
    "Doors, hood and trunk that open, glass, lamps, cabin, engine, copies for distance, collision and pictures are always made. Generic designs, no brands. Takes a few minutes.";
static const char CT_STVEH_PROPS[] =
    "\"request\": {\"type\": \"string\", \"description\": \"The user's words: picape vermelha fosca com faixas brancas e rodas pretas\"}, "
    "\"fivem\": {\"type\": \"boolean\", \"description\": \"true when the user wants it in FiveM or GTA\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"Only if the user gave one; else it is chosen\"}, "
    "\"body\": {\"type\": \"string\", \"description\": \"Only to correct the request: sedan, hatch, sport (esportivo), pickup (picape), wedge (picape angular)\"}, "
    "\"color\": {\"type\": \"string\", \"description\": \"Only to correct: a name (preto, dark blue) or #rrggbb\"}, "
    "\"decal\": {\"type\": \"string\", \"description\": \"Only to correct: none, flames (chamas), stripes (faixas), two_tone (duas cores)\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder; default vehicles/<name>\"}";
STT_TOOL(ct_stvehicle, {
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[610];
    if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object. Example: StudioVehicle(request=\"carro preto com chamas\", fivem=true)"); return; }
    { const char *q = p + 1; while (q < e && isspace((unsigned char)*q)) q++; if (*q == '}') { snprintf(out, cap, "error: request is missing. Example: StudioVehicle(request=\"carro preto com chamas\", fivem=true)"); return; } }
    StRun r = stt_new("studio"); stt_word(&r, "vehicle"); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap);
})
