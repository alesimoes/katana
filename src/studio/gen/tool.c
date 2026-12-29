/* ---------- studio/gen/tool.c: as ferramentas StudioCharacter e StudioGenerate: o modelo descreve, o codigo escolhe os numeros ---------- */
#define STG_ROLE "\"role\": {\"type\": \"string\", \"enum\": [\"main\", \"medium\", \"distant\"], \"description\": \"How close it is seen. Default main, the best quality\"}, "
#define STG_OUT "\"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}"
static const char CT_STCHAR_DESC[] =
    "Make a realistic person, complete, from a description: body, face and expression, clothes and their colors, skeleton with idle, walk and run, skin pores, hair, eyebrows and lashes in curves, copies for distance, check and pictures. "
    "description and out are enough; quality is chosen by the program. Takes about 2 minutes. With fivem=true the same call also makes the FiveM resource, of the person, of the clothes or of both. op=style: measure only the colors of hair and clothes in a photo, never the face.";
static const char CT_STCHAR_PROPS[] =
    "\"description\": {\"type\": \"string\", \"description\": \"The person in words: a smiling 45-year-old man with short black hair, in a green plaid shirt and jeans\"}, " STG_OUT ", " STG_ROLE STT_FIVEM
    "\"kind\": {\"type\": \"string\", \"enum\": [\"ped\", \"clothes\", \"both\"], \"description\": \"For fivem: ped (default), the person as a new model; clothes, only the garments, for the freemode person; both\"}, \"name\": {\"type\": \"string\", \"description\": \"Name of the files and of the resource\"}, "
    "\"model\": {\"type\": \"string\", \"description\": \"Use this realistic character file instead of a new body\"}, "
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"style\"], \"description\": \"Default make\"}, \"photo\": {\"type\": \"string\", \"description\": \"For style; out is then a .json\"}";
static const char CT_STGEN_DESC[] =
    "Finish an object, a vehicle or a scene from a realistic model file: materials by part, subdivision of soft parts, fine relief, copies for distance, check and pictures. "
    "The program chooses the quality. It needs model. A car or pickup from words alone: StudioVehicle.";
static const char CT_STGEN_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"object\", \"vehicle\", \"scene\"]}, \"model\": {\"type\": \"string\", \"description\": \".glb .gltf .obj .fbx\"}, " STG_ROLE STG_OUT;
/* fivem e kind falam do recurso, nao da pessoa: saem do pedido, e o arquivo pronto vira recurso conferido e instalado (studio/ship.c) */
static void stg_go(const char *js, const char *end, char *out, size_t cap, const char *kind, const char *dst);
static void stg_person(const char *js, const char *end, char *out, size_t cap, const char *dst) {
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char er[200], *k = ct_str(js, end, "kind"); StJ *j = e ? sj_parse(p, (size_t)(e - p), er, sizeof er) : NULL; const char *K = k && k[0] ? k : "ped"; const int fm = ct_bool(js, end, "fivem"), both = !strcmp(K, "both");
    if (!j || j->t != SJ_OBJ) snprintf(out, cap, "error: the arguments are not a JSON object"); else if (!stt_in("ped|clothes|both", K)) snprintf(out, cap, "error: kind is ped, clothes or both: what the FiveM resource holds");
    else {
        int on = !fm; for (int i = 0; !on && stu_part_at(i); i++) on = stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "fivem"); sj_del(j, "fivem"); sj_del(j, "kind"); StB b = {0}; sj_write(&b, j, -1);
        if (!on) snprintf(out, cap, "error: the FiveM exporter is off, so nothing was made\nnext: katana module on studio_fivem"); else stg_go(b.p, b.p + strlen(b.p), out, cap, "person", dst); free(b.p);
        const int made = strstr(out, ": ok") != NULL; if (fm && on && !made) { const size_t n = strlen(out); if (n + 1 < cap) snprintf(out + n, cap - n, "\nfivem: not made, because the person above has defects or was not finished\nnext: fix it, or send the .glb as it is: katana studio ship <file.glb> --kind ped"); }
        for (int i = 0; fm && on && made && i < 1 + both; i++) {      /* os dois juntos sao dois recursos, cada um com o seu nome */
            char w[24], nw[40], sx[12] = ""; const char *t = strstr(out, "\nsex: "), *d = strrchr(dst, '/'); if (t) sscanf(t, "\nsex: %11s", sx); if (sx[0]) sj_set(j, "sex", sj_str(sx)); sj_set(j, "fivem", sj_bool(1));
            if (i) { sh_name(sj_s(j, "name", d && d[1] ? d + 1 : dst), w, 14); snprintf(nw, sizeof nw, "%s_wear", w); sj_set(j, "name", sj_str(nw)); }
            StB c = {0}; sj_write(&c, j, -1); stt_ship(c.p, c.p + strlen(c.p), out, cap, both ? i ? "clothes" : "ped" : K, "\nfile: "); free(c.p);
        }
    }
    sj_free(j); free(k);
}
static void stg_go(const char *js, const char *end, char *out, size_t cap, const char *kind, const char *dst) {      /* os argumentos inteiros sao o pedido */
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[610]; if (!e) { snprintf(out, cap, "error: the arguments are not a JSON object"); return; }
    StRun r = stt_new("studio"); stt_word(&r, "generate"); stt_word(&r, kind); stt_word(&r, dst); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); r.card = !strcmp(kind, "person"); stt_go(&r, out, cap);
}
STT_TOOL(ct_stchar, {
    char *op = ct_str(js, end, "op"), *dst = stt_need(js, end, "out", "StudioCharacter(description=\"a tall young woman with curly red hair\", out=\"parts/hero\")", out, cap), *ph = NULL;
    if (!dst) { free(op); return; }
    if (op && !strcmp(op, "style")) {
        if ((ph = stt_need(js, end, "photo", "StudioCharacter(op=\"style\", photo=\"ref.jpg\", out=\"style.json\")", out, cap)) != NULL) { StRun r = stt_new("studio"); stt_word(&r, "import"); stt_word(&r, "style"); stt_word(&r, ph); stt_word(&r, "-o"); stt_word(&r, dst); stt_go(&r, out, cap); }
    } else if (op && op[0] && strcmp(op, "make")) snprintf(out, cap, "error: op must be make or style");
    else stg_person(js, end, out, cap, dst);
    free(op); free(dst); free(ph);
})
STT_TOOL(ct_stgen, {
    static const char EX[] = "StudioGenerate(kind=\"object\", model=\"chest.glb\", out=\"parts/chest\")"; char *k = ct_str(js, end, "kind"), *dst = stt_need(js, end, "out", EX, out, cap);
    if (dst && !stt_in("object|vehicle|scene", k ? k : "")) snprintf(out, cap, "error: kind must be object, vehicle or scene (a person: StudioCharacter). Example: %s", EX);
    else if (dst) stg_go(js, end, out, cap, k, dst);
    free(k); free(dst);
})
