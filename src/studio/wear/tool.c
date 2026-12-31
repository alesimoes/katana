/* ---------- studio/wear/tool.c: a ferramenta StudioWear: qualquer roupa, uma ferramenta ---------- */
static const char CT_STWEAR_DESC[] =
    "Make any clothing and put it on a person, with one call: StudioWear(request=\"tunica medieval de la marrom com capuz\", on=\"characters/ana/ana.glb\"). There is no other tool per garment: tunic, dress, robe, cape, hood, chain mail, plate armor, coat, trousers, skirt, boots, sneakers, cap, hat, helmet, crown, belt, gloves, whole sets (peasant, noble, knight, monk, wizard, viking, pirate). "
    "request = the user's own words, Portuguese or English: color, fabric, length, sleeves, collar, embroidery, emblem, old or new. The clothing is cut to that body, follows the movements and has its own textures. Without on, a new person is made from person. "
    "save writes the clothes alone, and that .glb as request dresses someone else. A unique object from StudioMake: request=\"head:objects/helmet/helmet.glb\". fivem=true also makes the clothes resource. It also puts things in the hands or on the body: request=\"elmo debaixo do braco, espada na cintura\". Repeat to the user every NOT DONE line of the answer. Takes about 3 minutes. op=list shows every piece.";
static const char CT_STWEAR_PROPS[] =
    "\"request\": {\"type\": \"string\", \"description\": \"The clothes in words, or a saved .glb\"}, \"on\": {\"type\": \"string\", \"description\": \"The person: a .glb made by StudioCharacter or StudioWear\"}, \"person\": {\"type\": \"string\", \"description\": \"Without on: who wears it, in words\"}, "
    "\"only\": {\"type\": \"boolean\", \"description\": \"true: take off what the wardrobe put before. Default: keep what does not conflict\"}, \"save\": {\"type\": \"string\", \"description\": \".glb for the clothes alone\"}, \"out\": {\"type\": \"string\", \"description\": \"Folder\"}, "
    "\"fivem\": {\"type\": \"boolean\"}, \"role\": {\"type\": \"string\", \"enum\": [\"main\", \"medium\", \"distant\"]}, \"op\": {\"type\": \"string\", \"enum\": [\"make\", \"list\"]}";
STT_TOOL(ct_stwear, {
    static const char EX[] = "StudioWear(request=\"armadura de placas\", on=\"characters/leo/leo.glb\")"; char *op = ct_str(js, end, "op"), *req = NULL; StRun r;
    if (op && !strcmp(op, "list")) { r = stt_new("studio"); stt_word(&r, "wear"); stt_word(&r, "list"); stt_go(&r, out, cap); }
    else if (op && op[0] && strcmp(op, "make")) snprintf(out, cap, "error: op must be make or list");
    else if ((req = stt_need(js, end, "request", EX, out, cap))) {
        r = stt_new("studio"); stt_word(&r, "wear"); stt_word(&r, req); static const char *const O[] = {"on", "person", "save", "role"}; for (int i = 0; i < 4; i++) { char o[16]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(&r, js, end, O[i], o); } stt_opt(&r, js, end, "out", "-o"); if (ct_bool(js, end, "only")) stt_word(&r, "--only"); if (ct_bool(js, end, "fivem")) stt_word(&r, "--fivem"); r.card = 1; stt_go(&r, out, cap);
    }
    free(op); free(req);
})
