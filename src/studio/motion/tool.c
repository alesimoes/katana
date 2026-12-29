/* ---------- studio/motion/tool.c: ferramentas do modulo studio_motion ---------- */
static const char CT_STMOTION_DESC[] =
    "Movement. For a person, only file and request are needed: StudioMotion(file=\"hero.glb\", request=\"capoeirista com faca, bravo\") puts every movement on the skeleton: breathe, walk, run, jump, crouch, roll, dodge, punches, kicks, capoeira, blocks, falls, and the weapons named (sword, katana, knife, axe, bat, spear, staff, shield, bow, crossbow), with hit times, reach and combos for the game. "
    "op=animate: put animations on your realistic .glb of an animal that already has a skeleton: gaits with feet that stay on the ground (walk, trot, pace, canter, gallop, run, hop), fly, glide, idle, jump, fall, hit, die, attack; every triangle is kept, and the result is checked. "
    "op=walk: a person walks a whole scene with collision, steps, slopes and friction, and the answer says which places are reached. See an animation with StudioAnimation(op=\"show\").";
static const char CT_STMOTION_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"life\", \"animate\", \"walk\"], \"description\": \"Default life: a person\"}, \"file\": {\"type\": \"string\", \"description\": \"The model, or the scene .glb\"}, "
    "\"request\": {\"type\": \"string\", \"description\": \"life: how this person fights, moves and feels, in the words of the user\"}, "
    "\"style\": {\"type\": \"string\", \"enum\": [\"boxing\", \"kick\", \"capoeira\", \"mix\"]}, \"weapon\": {\"type\": \"string\", \"description\": \"life: one or more, separated by commas\"}, \"moves\": {\"type\": \"string\", \"description\": \"life: only these movements\"}, \"sheet\": {\"type\": \"string\", \"description\": \"life: .png with frames of the movements\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"life, animate: .glb to write. walk: .png map, optional\"}, "
    "\"clips\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"Default idle, walk, run, jump, fall, hit, die, attack\"}, "
    "\"like\": {\"type\": \"string\", \"enum\": [\"human\", \"dog\", \"cat\", \"horse\", \"bird\"], \"description\": \"Whose movement. Default: from the skeleton and size\"}, "
    "\"walk_speed\": {\"type\": \"number\", \"description\": \"m/s\"}, \"run_speed\": {\"type\": \"number\", \"description\": \"m/s\"}, "
    "\"from\": {\"type\": \"string\", \"description\": \"walk: start, x,y,z in metres\"}, \"to\": {\"type\": \"array\", \"items\": {\"type\": \"string\"}, \"description\": \"walk: places that must be reached, each x,y,z\"}";
STT_TOOL(ct_stmotion, {
    static const char EA[] = "StudioMotion(op=\"animate\", file=\"art/horse.glb\", clips=[\"idle\",\"walk\",\"gallop\"], out=\"parts/horse.glb\")"; static const char EW[] = "StudioMotion(op=\"walk\", file=\"parts/city.glb\", to=[\"12,0,-4\"], out=\"map.png\")";
    char *op = ct_str(js, end, "op"), *f = NULL, *p = NULL; const char *a, *b; StRun r;
    if (op && !strcmp(op, "walk")) {
        if ((f = stt_need(js, end, "file", EW, out, cap))) {
            r = stt_new("studio"); stt_word(&r, "walk"); stt_word(&r, f); stt_opt(&r, js, end, "from", "--from"); stt_opt(&r, js, end, "out", "--map");
            if (ct_find(js, end, "to", &a, &b)) { char w[80]; if (*a == '"') stt_opt(&r, js, end, "to", "--to"); else for (const char *q = a; q < b; q++) if (*q == '"') { const char *z = ++q; while (q < b && *q != '"') q++; snprintf(w, sizeof w, "%.*s", (int)(q - z), z); stt_word(&r, "--to"); stt_word(&r, w); } }
            stt_go(&r, out, cap);
        }
    } else if (!op || !*op || !strcmp(op, "life")) {
        static const char EL[] = "StudioMotion(file=\"art/hero.glb\", request=\"capoeirista com faca\")"; if ((f = stt_need(js, end, "file", EL, out, cap))) { const char *o = ct_obj(js, end), *e = o ? ct_skip(o, end) : NULL; r = stt_new("studio"); stt_word(&r, "life"); if (!e) r.bad = 1; else { stt_file(&r, o, (size_t)(e - o)); char at[610]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); } stt_go(&r, out, cap); }
    } else if (strcmp(op, "animate")) snprintf(out, cap, "error: op must be life, animate or walk");
    else if ((f = stt_need(js, end, "file", EA, out, cap)) && (p = stt_need(js, end, "out", EA, out, cap))) {
        StB s = {0}; ct_find(js, end, "file", &a, &b); sb_f(&s, "{\"kind\":\"motion\",\"model\":"); sb_add(&s, a, (size_t)(b - a)); static const char *const K[] = {"clips", "like", "walk_speed", "run_speed"};
        for (int i = 0; i < 4; i++) if (ct_find(js, end, K[i], &a, &b)) { sb_f(&s, ",\"%s\":", K[i]); sb_add(&s, a, (size_t)(b - a)); }
        sb_f(&s, "}"); r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, "motion"); stt_word(&r, p); stt_file(&r, s.p, s.n); char at[60]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); free(s.p); stt_go(&r, out, cap);
    }
    free(op); free(f); free(p);
})
