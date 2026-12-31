/* ---------- studio/horse/tool.c: a ferramenta StudioHorse: um pedido basta; o cavaleiro e uma pessoa ja feita ---------- */
static const char CT_STHORSE_DESC[] =
    "Make a realistic horse from one sentence, with skeleton, skin and every movement: idle, walk, trot, canter, gallop, back, jump, rear, kick, graze, hit, die. request = the user's own words, English or Portuguese: "
    "StudioHorse(request=\"cavalo preto de guerra com crina longa e manta vermelha\"). Size, coat, mane, tail, white marks, saddle, bridle and armor come from the words. "
    "rider = the .glb of a person made with StudioCharacter: it gets the movements on this saddle: mount, dismount, seated in every gait, sword and bow on horseback. Writes horse.glb and rider.glb; both have the same origin.";
static const char CT_STHORSE_PROPS[] =
    "\"request\": {\"type\": \"string\", \"description\": \"The user's words: ponei malhado sem sela\"}, "
    "\"rider\": {\"type\": \"string\", \"description\": \"The .glb of a person, when somebody rides\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder; default horses/<coat>\"}, "
    "\"height\": {\"type\": \"number\", \"description\": \"Only to correct: metres at the withers, common horse 1.60\"}, "
    "\"coat\": {\"type\": \"string\", \"description\": \"Only to correct: bay, dark_bay, chestnut, black, gray, white, palomino, buckskin, dun, pinto, appaloosa or #rrggbb\"}, "
    "\"saddle\": {\"type\": \"string\", \"enum\": [\"none\", \"english\", \"western\", \"war\"], \"description\": \"Only to correct\"}";
STT_TOOL(ct_sthorse, {
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[610];
    if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object. Example: StudioHorse(request=\"cavalo alazao com sela\")"); return; }
    { const char *q = p + 1; while (q < e && isspace((unsigned char)*q)) q++; if (*q == '}') { snprintf(out, cap, "error: request is missing. Example: StudioHorse(request=\"cavalo alazao com sela\")"); return; } }
    StRun r = stt_new("studio"); stt_word(&r, "horse"); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap);
})
