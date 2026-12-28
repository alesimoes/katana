/* ---------- studio/motion/tool.c: ferramentas do modulo studio_motion ---------- */
static const char CT_STMOTION_DESC[] =
    "Movement. op=animate: put animations on your realistic .glb of an animal or person that already has a skeleton: gaits with feet that stay on the ground (walk, trot, pace, canter, gallop, run, hop), fly, glide, idle, jump, fall, hit, die, attack; every triangle is kept, and the result is checked. "
    "op=walk: a person walks a whole scene with collision, steps, slopes and friction, and the answer says which places are reached. See an animation with StudioAnimation(op=\"show\").";
static const char CT_STMOTION_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"animate\", \"walk\"]}, \"file\": {\"type\": \"string\", \"description\": \"The model, or the scene .glb\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"animate: .glb to write. walk: .png map, optional\"}, "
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
    } else if (op && strcmp(op, "animate")) snprintf(out, cap, "error: op must be animate or walk");
    else if ((f = stt_need(js, end, "file", EA, out, cap)) && (p = stt_need(js, end, "out", EA, out, cap))) {
        StB s = {0}; ct_find(js, end, "file", &a, &b); sb_f(&s, "{\"kind\":\"motion\",\"model\":"); sb_add(&s, a, (size_t)(b - a)); static const char *const K[] = {"clips", "like", "walk_speed", "run_speed"};
        for (int i = 0; i < 4; i++) if (ct_find(js, end, K[i], &a, &b)) { sb_f(&s, ",\"%s\":", K[i]); sb_add(&s, a, (size_t)(b - a)); }
        sb_f(&s, "}"); r = stt_new("studio"); stt_word(&r, "part"); stt_word(&r, "motion"); stt_word(&r, p); stt_file(&r, s.p, s.n); char at[60]; snprintf(at, sizeof at, "@%s", r.tmp); stt_word(&r, at); free(s.p); stt_go(&r, out, cap);
    }
    free(op); free(f); free(p);
})
