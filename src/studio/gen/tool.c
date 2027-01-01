/* ---------- studio/gen/tool.c: as ferramentas StudioCharacter e StudioGenerate: o modelo descreve, o codigo escolhe os numeros ---------- */
#define STG_ROLE "\"role\": {\"type\": \"string\", \"enum\": [\"main\", \"medium\", \"distant\"], \"description\": \"How close it is seen. Default main, the best quality\"}, "
#define STG_OUT "\"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}"
static const char CT_STCHAR_DESC[] =
    "Make a realistic person with one call: body, face, hair and beard in strands, clothes, skeleton with idle, walk and run, copies for distance, check and pictures. "
    "For a named or unusual character (a wizard, a superhero-like brute, a cyborg, an orc) turn what is known about its look into the fields: age, height, proportions, skin, hair, beard, eyes, clothes with colors, hold. "
    "Only pass what the user asked, in plain words, English or Portuguese; every field is optional and the program chooses the rest, so do not ask the user for more. An unknown word uses the nearest one and the answer says which. The answer has one line NOT DONE for each detail that was asked and not made: repeat them to the user, or fix them with the call the line gives. "
    "description alone is enough. fivem=true: the same call also makes the FiveM resource, of the person, of the clothes or of both. Takes about 2 minutes. op=style: measure only the colors of hair and clothes in a photo, never the face.";
#define STG_WORD(k, d) "\"" k "\": {\"type\": \"string\", \"description\": \"" d "\"}, "
static const char CT_STCHAR_PROPS[] =
    STG_WORD("description", "The person in words: homem de uns 40 anos, alto e forte, cabelo curto preto, de jaqueta") STG_WORD("sex", "man or woman") STG_WORD("age", "30, child, idoso") STG_WORD("height", "tall, short, 1.80 m") STG_WORD("build", "slim, average, athletic, strong, chubby, heavy") STG_WORD("muscle", "weak, average, strong, very strong, huge (giant brute)")
    STG_WORD("proportions", "Any body that is not an ordinary person (hero, monster, ogre, dwarf, elf, cartoon): multipliers, 1 = normal. muscle 0.5-3; head neck shoulders chest waist hips arms forearms hands thighs calves feet 0.5-2.5; pointed_ears 0-1.5. Ex: muscle 2, shoulders 1.3, arms 1.7, head 0.9") STG_WORD("ancestry", "black, white, mixed, indigenous, east asian, south asian, arab, latino...; two = a mix") STG_WORD("skin", "very light to very dark; green, blue, red, purple, gray or any color #rrggbb") STG_WORD("face", "round, square, long, oval, heart") STG_WORD("eyes", "Color or shape") STG_WORD("nose", "big, small, wide, narrow, hooked, flat") STG_WORD("mouth", "full, thin, wide, small")
    STG_WORD("hair", "short black, long curly red, braids, afro, bald") STG_WORD("beard", "none, stubble, short, full, long, goatee, mustache") STG_WORD("outfit", "casual, social, sport, work, urban, historical, armor, or pieces: red jacket and jeans") STG_WORD("clothes", "Any garment or part, in words (robe, wizard hat, cape, hood, armor, belt; extra plates over a cyborg part: cyber arm, robotic leg), with colors; also what grows on the body: horns, ram horns, tusks, fangs, antennae, back spikes, tail, dragon wings, angel wings, halo (colors work: red horns); over or instead of the outfit. Always pass the signature pieces of a known character here") STG_WORD("metal", "Cyborg and robot parts (arms and legs become exposed machinery) or, with helmet, smooth powered armor: left_arm, right_arm, left_leg, right_leg, torso, head, half_face, all, helmet (closed smooth helmet); several with commas") STG_WORD("metal_color", "Colors of the metal by part: red; head gold; forearms gold. Parts: head, torso, arms, forearms, hands, legs, shins, feet, left, right") STG_WORD("suit", "Skin-tight suit (superhero, diver, space, ninja) with colors by part, same writing: blue; legs red; hands black") STG_WORD("gear", "Equipment of a modern armor or cyborg, several with commas: thrusters, flames (thrusters firing), jetpack, repulsors (in the palms), wrist_blasters, shoulder_cannon, missile_pods") STG_WORD("glow", "What lights up and the color: eyes red; eyes and chest cyan") STG_WORD("damage", "torn or shredded: ripped clothes with holes and ragged hems") STG_WORD("expression", "smile, serious, angry, sad, laugh")
    STG_WORD("hold", "What the person carries and where, also understood in description: elmo debaixo do braco esquerdo; espada na cintura; objects/livro/livro.glb na mao direita. Places: under the arm, hand, both hands, waist, back, shoulder") STT_FIVEM "\"kind\": {\"type\": \"string\", \"enum\": [\"ped\", \"clothes\", \"both\"], \"description\": \"For fivem: ped (default), the person as a new model; clothes, only the garments, for the freemode person; both\"}, \"name\": {\"type\": \"string\", \"description\": \"Name of the files and of the resource\"}, " STG_OUT ", " STG_ROLE
    "\"model\": {\"type\": \"string\", \"description\": \"Use this realistic character file instead of a new body\"}, "
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"style\"], \"description\": \"Default make\"}, \"photo\": {\"type\": \"string\", \"description\": \"For style; out is then a .json\"}";
static const char CT_STGEN_DESC[] =
    "Finish an object, a vehicle or a scene from a realistic model file: materials by part, subdivision of soft parts, fine relief, copies for distance, check and pictures. "
    "The program chooses the quality. It needs model. A car or pickup from words alone: StudioVehicle.";
static const char CT_STGEN_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"object\", \"vehicle\", \"scene\"]}, \"model\": {\"type\": \"string\", \"description\": \".glb .gltf .obj .fbx\"}, " STG_ROLE STG_OUT;
static void stg_go(const char *js, const char *end, char *out, size_t cap, const char *kind, const char *dst) {      /* os argumentos inteiros sao o pedido */
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[610]; if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object"); return; }
    StRun r = stt_new("studio"); stt_word(&r, "generate"); stt_word(&r, kind); stt_word(&r, dst); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); r.card = !strcmp(kind, "person"); stt_go(&r, out, cap);
}
STT_TOOL(ct_stchar, {
    char *op = ct_str(js, end, "op"), *dst = ct_str(js, end, "out"), *ph = NULL;
    if (!dst || !dst[0] || dst[0] == '-') { const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : p; uint32_t h = 2166136261u; for (; p && p < e; p++) h = (h ^ (unsigned char)*p) * 16777619u; free(dst); dst = xalloc(40, 1); snprintf(dst, 40, "characters/person_%04x", h >> 16); }      /* sem pasta dita: uma por pedido */
    if (op && !strcmp(op, "style")) {
        if ((ph = stt_need(js, end, "photo", "StudioCharacter(op=\"style\", photo=\"ref.jpg\", out=\"style.json\")", out, cap)) != NULL) { StRun r = stt_new("studio"); stt_word(&r, "import"); stt_word(&r, "style"); stt_word(&r, ph); stt_word(&r, "-o"); stt_word(&r, dst); stt_go(&r, out, cap); }
    } else if (op && op[0] && strcmp(op, "make")) snprintf(out, cap, "error: op must be make or style");
    else stg_go(js, end, out, cap, "person", dst);
    free(op); free(dst); free(ph);
})
STT_TOOL(ct_stgen, {
    static const char EX[] = "StudioGenerate(kind=\"object\", model=\"chest.glb\", out=\"parts/chest\")"; char *k = ct_str(js, end, "kind"), *dst = stt_need(js, end, "out", EX, out, cap);
    if (dst && !stt_in("object|vehicle|scene", k ? k : "")) snprintf(out, cap, "error: kind must be object, vehicle or scene (a person: StudioCharacter). Example: %s", EX);
    else if (dst) stg_go(js, end, out, cap, k, dst);
    free(k); free(dst);
})
