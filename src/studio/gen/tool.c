/* ---------- studio/gen/tool.c: as ferramentas StudioCharacter e StudioGenerate: o modelo descreve, o codigo escolhe os numeros ---------- */
#define STG_ROLE "\"role\": {\"type\": \"string\", \"enum\": [\"main\", \"medium\", \"distant\"], \"description\": \"How close it is seen. Default main, the best quality\"}, "
#define STG_OUT "\"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}"
static const char CT_STCHAR_DESC[] =
    "Make a realistic person, complete, from a description: body, face and expression, clothes and their colors, skeleton with idle, walk and run, skin pores, hair, eyebrows and lashes in curves, copies for distance, check and pictures. "
    "description and out are enough; quality is chosen by the program. Takes about 2 minutes. op=style: measure only the colors of hair and clothes in a photo, never the face.";
static const char CT_STCHAR_PROPS[] =
    "\"description\": {\"type\": \"string\", \"description\": \"The person in words: a smiling 45-year-old man with short black hair, in a green plaid shirt and jeans\"}, " STG_OUT ", " STG_ROLE
    "\"model\": {\"type\": \"string\", \"description\": \"Use this realistic character file instead of a new body\"}, "
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"style\"], \"description\": \"Default make\"}, \"photo\": {\"type\": \"string\", \"description\": \"For style; out is then a .json\"}";
static const char CT_STGEN_DESC[] =
    "Finish an object, a vehicle or a scene from a realistic model file: materials by part, subdivision of soft parts, fine relief, copies for distance, check and pictures. "
    "The program chooses the quality. It needs model: nothing here makes these from words alone.";
static const char CT_STGEN_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"object\", \"vehicle\", \"scene\"]}, \"model\": {\"type\": \"string\", \"description\": \".glb .gltf .obj .fbx\"}, " STG_ROLE STG_OUT;
#ifndef _WIN32
static void stg_go(const char *js, const char *end, char *out, size_t cap, const char *kind, const char *dst) {      /* os argumentos inteiros sao o pedido */
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[60]; if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object"); return; }
    StRun r = stt_new("studio"); stt_word(&r, "generate"); stt_word(&r, kind); stt_word(&r, dst); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); r.card = !strcmp(kind, "person"); stt_go(&r, out, cap);
}
#endif
STT_TOOL(ct_stchar, {
    char *op = ct_str(js, end, "op"), *dst = stt_need(js, end, "out", "StudioCharacter(description=\"a tall young woman with curly red hair\", out=\"parts/hero\")", out, cap), *ph = NULL;
    if (!dst) { free(op); return; }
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
