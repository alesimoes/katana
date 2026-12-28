/* ---------- studio/vehicle/tool.c: a ferramenta StudioVehicle: o modelo escolhe tipo, cor e desenho; o resto e do codigo ---------- */
static const char CT_STVEH_DESC[] =
    "Make a car or pickup from words, with no model file: body with separate doors, hood and trunk, glass, lamps, mirrors, wheels, cabin, paint with flames or stripes, bones named as the game expects, "
    "copies for distance, collision and pictures. Generic designs, no brands. body and color are enough; the program does the rest in about 2 minutes.";
static const char CT_STVEH_PROPS[] =
    "\"body\": {\"type\": \"string\", \"enum\": [\"sedan\", \"hatch\", \"sport\", \"pickup\", \"wedge\"], \"description\": \"wedge is the angular pickup of flat steel planes\"}, "
    "\"color\": {\"type\": \"string\", \"description\": \"Name or #rrggbb\"}, \"finish\": {\"type\": \"string\", \"enum\": [\"metallic\", \"gloss\", \"pearl\", \"satin\", \"matte\"]}, "
    "\"decal\": {\"type\": \"string\", \"enum\": [\"none\", \"flames\", \"stripes\", \"two_tone\"], \"description\": \"Flames run along the sides\"}, "
    "\"decal_colors\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"1 to 3 colors, from the root of the flame to its tips\"}, "
    "\"wheel_color\": {\"type\": \"string\"}, \"name\": {\"type\": \"string\", \"description\": \"File name\"}, \"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}";
STT_TOOL(ct_stvehicle, {
    char *dst = stt_need(js, end, "out", "StudioVehicle(body=\"wedge\", color=\"black\", decal=\"flames\", out=\"parts/truck\")", out, cap); if (!dst) return;
    const char *p = ct_obj(js, end), *e = p ? ct_skip(p, end) : NULL; char at[610];
    if (!e) snprintf(out, cap, "error: the arguments are not a JSON object");
    else { StRun r = stt_new("studio"); stt_word(&r, "vehicle"); stt_word(&r, dst); stt_file(&r, p, (size_t)(e - p)); snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); stt_go(&r, out, cap); }
    free(dst);
})
