/* ---------- studio/fivem/tool.c: ferramenta StudioFivem (docs/studio/tools.md) ---------- */
static const char CT_STFIVEM_DESC[] =
    "Turn a .glb into a finished FiveM (GTA V) server resource: game files (.yft or .ydr, .ytd, collision), fxmanifest.lua, metas; then reads them back and checks bones, limits and textures. kind=vehicle, prop, interior, map, ped or clothes. map takes a large open-world .glb (StudioWorld city, farm) and needs `at`: blocks with near and far levels, collision and shared texture dictionaries. ped: a person .glb with skin and bones becomes a new model the player can be. clothes: the garments of a dressed person, or one garment or armour with skin, become pieces for the freemode person, male and female; a helmet or glasses become props (slot p_head, p_eyes). A weapon only as prop with hold=yes: carried in the hand, it does not shoot. interior takes a building made by StudioWorld (house, shop, apartments, barn) and needs `at`: rooms, portals, doors that swing, collision and lights (MLO). "
    "Beside the model it uses <model>_lod1.glb to _lod4.glb, <model>_col.glb (needed for a vehicle) and <model>_sign_1.png (livery). op=open turns a .yft, .ydr or .ydd, or the folder of an interior, map, ped or clothes, back into a .glb to look at.";
static const char CT_STFIVEM_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"check\", \"open\"], \"description\": \"Default make\"}, "
    "\"file\": {\"type\": \"string\", \"description\": \"The .glb; for check, also a resource folder or a game file; for open, a .yft, .ydr, .ydd or a folder\"}, "
    "\"kind\": {\"type\": \"string\", \"enum\": [\"vehicle\", \"prop\", \"interior\", \"map\", \"clothes\", \"ped\"], \"description\": \"Default vehicle\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"Folder of the resource; for open, the .glb to write\"}, \"name\": {\"type\": \"string\", \"description\": \"Spawn name: a-z 0-9 _\"}, "
    "\"label\": {\"type\": \"string\", \"description\": \"Name shown in the game\"}, \"mass\": {\"type\": \"number\", \"description\": \"kg, vehicle only\"}, "
    "\"at\": {\"type\": \"string\", \"description\": \"Interior and map: place in the world, x,y,z,heading (heading optional for a map)\"}, "
    "\"slot\": {\"type\": \"string\", \"description\": \"Clothes only: auto (default, by the names of the materials), jbib top, lowr legs, feet, task armour, accs undershirt, berd mask, hand bag, p_head, p_eyes...\"}, "
    "\"sex\": {\"type\": \"string\", \"enum\": [\"m\", \"f\", \"both\"], \"description\": \"ped: m or f; clothes: default both\"}, \"only\": {\"type\": \"string\", \"description\": \"Clothes: materials or meshes to take, separated by commas\"}, "
    "\"bone\": {\"type\": \"string\", \"description\": \"Clothes without skin: the bone that holds the piece, like SKEL_Spine3\"}, \"hold\": {\"type\": \"string\", \"enum\": [\"yes\", \"no\"], \"description\": \"prop: a command puts it in the right hand\"}";
STT_TOOL(ct_stfivem, {
    static const char EX[] = "StudioFivem(file=\"truck.glb\", name=\"wedge\", out=\"resources/wedge\")"; char *op = ct_str(js, end, "op"); char *f = stt_need(js, end, "file", EX, out, cap); StRun r;
    if (f && op && !strcmp(op, "check")) { r = stt_new("studio"); stt_word(&r, "fivem"); stt_word(&r, "check"); stt_word(&r, f); stt_opt(&r, js, end, "kind", "--kind"); stt_go(&r, out, cap); }
    else if (f && op && !strcmp(op, "open")) { char *d = stt_need(js, end, "out", EX, out, cap); if (d) { r = stt_new("studio"); stt_word(&r, "fivem"); stt_word(&r, "open"); stt_word(&r, f); stt_word(&r, "-o"); stt_word(&r, d); stt_go(&r, out, cap); } free(d); }
    else if (f && op && op[0] && strcmp(op, "make")) snprintf(out, cap, "error: op must be make, check or open");
    else if (f) {
        char *d = stt_need(js, end, "out", EX, out, cap), *n = d ? stt_need(js, end, "name", EX, out, cap) : NULL;
        if (n) { r = stt_new("studio"); stt_word(&r, "fivem"); stt_word(&r, "make"); stt_word(&r, f); stt_word(&r, "-o"); stt_word(&r, d); stt_word(&r, "--name"); stt_word(&r, n);
            char *h = ct_str(js, end, "hold"); if (h && !strcmp(h, "yes")) stt_word(&r, "--hold"); free(h);
            static const char *const O[] = {"kind", "label", "mass", "at", "slot", "sex", "only", "bone"}; for (int i = 0; i < 8; i++) { char o[20]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(&r, js, end, O[i], o); } stt_go(&r, out, cap); }
        free(d); free(n);
    }
    free(op); free(f);
})
