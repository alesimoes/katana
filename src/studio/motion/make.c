/* ---------- studio/motion/make.c: a peca "motion": poe animacoes num modelo realista com esqueleto ---------- */
#define SMM_KIND "motion"
#define SMM_HELP "walk, trot, gallop, run, fly, jump, attack, die and others on the skeleton of your realistic animal or person"
#define SMM_SAMPLE "{\"kind\":\"motion\",\"model\":\"art/horse.glb\",\"clips\":[\"idle\",\"walk\",\"gallop\"]}"
static int smm_say(StGot *g) { snprintf(g->error, sizeof g->error, "%.299s", g_si_err[0] ? g_si_err : "the animation could not be made"); snprintf(g->next, sizeof g->next, "%.199s", g_si_next); return 0; }
static int smm_make(const StAsk *ask, StGot *got) {
    const char *spec = ask->spec ? ask->spec : "{}"; SiJ j; char file[1200] = "", like[12] = "", names[16][16]; int nn = 0; double v[2] = {0, 0};
    if (!si_jopen(&j, spec, strlen(spec))) { si_jclose(&j); return mo_bad(got, "the request is not valid JSON", SMM_SAMPLE); }
    snprintf(file, sizeof file, "%s", si_jtxt(&j, 0, "model", "")); snprintf(like, sizeof like, "%.11s", si_jtxt(&j, 0, "like", "")); v[0] = si_jnum(&j, 0, "walk_speed", 0); v[1] = si_jnum(&j, 0, "run_speed", 0);
    const int cl = si_jget(&j, 0, "clips"); int bad = cl >= 0 && j.v[cl].t != 'a' && j.v[cl].t != 'z'; if (cl >= 0 && j.v[cl].t == 'a') for (int q = j.v[cl].kid; q >= 0; q = j.v[q].next) { if (j.v[q].t != 's' || nn == 16 || strlen(j.v[q].s) > 15) { bad = 1; break; } int dup = 0; for (int i = 0; i < nn; i++) dup |= !strcmp(names[i], j.v[q].s); if (!dup) snprintf(names[nn++], 16, "%s", j.v[q].s); }
    si_jclose(&j);
    if (!file[0]) return mo_bad(got, "\"model\" is missing: the animation goes on a model that has a skeleton", SMM_SAMPLE);
    if (bad) return mo_bad(got, "\"clips\" must be a list of up to 16 names", "use \"clips\":[\"idle\",\"walk\"]");
    if (like[0] && !stt_in("human|dog|cat|horse|bird", like)) return mo_bad(got, "\"like\" is not a kind of body", "use human, dog, cat, horse or bird, or leave it out");
    for (int i = 0; i < 2; i++) if (v[i] != 0 && !(v[i] >= 0.05 && v[i] <= 30)) return mo_bad(got, "\"walk_speed\" and \"run_speed\" are metres per second, from 0.05 to 30", "leave them out to use the natural speed for the size");
    static SiModel m; static SmRig r; static MoClip c[16]; memset(c, 0, sizeof c); if (!si_load(file, &m)) return smm_say(got);
    volatile int ok = smm_rig(&r, &m, like[0] ? like : NULL); if (!ok) { si_free(&m); return smm_say(got); }
    if (!nn) for (; nn < 8; nn++) snprintf(names[nn], sizeof names[nn], "%s", g_mo_std[nn]);
    const MoCre cre = r.s.cre; g_mo_armed = 1;
    if (setjmp(g_mo_jb)) ok = mo_bad(got, "out of memory while making the animations", "ask for fewer names in \"clips\"");
    else for (int i = 0; i < nn && ok; i++) {
        if (mo_clip_make(&c[i], &r.s, names[i], !strcmp(names[i], "walk") ? v[0] : !strcmp(names[i], "run") ? v[1] : 0)) { smm_bake(&m, &r, &c[i]); continue; }
        snprintf(got->error, sizeof got->error, "\"clips\" has \"%s\", which a %s does not have", names[i], g_mo_cre[cre].name); snprintf(got->next, sizeof got->next, "use names from: %s", mo_clip_names(cre)); ok = 0;
    }
    g_mo_armed = 0;
    if (ok) {
        CyBuf ex = {0}; SiV lo, hi; si_box(&m, &lo, &hi); si_pf(&ex, "{\"collision\":{\"shape\":\"box\",\"size\":[%.4g,%.4g,%.4g],\"mass\":%.4g},\"motion\":{", hi.x - lo.x, hi.y - lo.y, hi.z - lo.z, r.s.mass);
        for (int i = 0; i < nn; i++) si_pf(&ex, "%s\"%s\":{\"speed\":%.4g,\"loop\":%s}", i ? "," : "", c[i].name, c[i].speed, c[i].loop ? "true" : "false");
        cy_str(&ex, "}}"); cy_put(&ex, 0); const char *base = strrchr(file, '/'); char nm[64]; snprintf(nm, sizeof nm, "%.60s", base ? base + 1 : file); char *dot = strrchr(nm, '.'); if (dot) *dot = 0;
        ok = si_glb_write(&m, nm, (const char *)ex.p, ask->out) || smm_say(got); free(ex.p);
    }
    if (ok) {      /* quem confere le o arquivo gravado */
        static SiModel w; SiRep rep; memset(&rep, 0, sizeof rep); size_t n = 0;
        if (!si_load(ask->out, &w)) ok = smm_say(got);
        else {
            for (int i = 0; i < nn; i++) smm_check(&rep, &w, &r, &c[i]);
            cy_put(&rep.o, 0);
            n = (size_t)snprintf(got->note, sizeof got->note, "%s skeleton, %d of %d bones move, %.2f m to the hip, all %d triangles kept;", g_mo_cre[cre].name, r.s.n - 1, m.nb, r.s.hip, w.nt);
            for (int i = 0; i < nn && n < sizeof got->note; i++) n += (size_t)snprintf(got->note + n, sizeof got->note - n, c[i].speed > 0 ? " %s %.2f m/s" : " %s", c[i].name, c[i].speed);
            if (!rep.bad && n < sizeof got->note) snprintf(got->note + n, sizeof got->note - n, "; checked: no foot slides, no skin tears or enters the floor");
            for (char *p = (char *)rep.o.p, *q; rep.bad && p && *p && n < sizeof got->note; p = q) { q = strchr(p, '\n'); if (q) *q++ = 0; else q = p + strlen(p); if (!strncmp(p, "DEFECT: ", 8)) n += (size_t)snprintf(got->note + n, sizeof got->note - n, "; look at %s", p + 8); }
            si_free(&w);
        }
        free(rep.o.p);
    }
    for (int i = 0; i < 16; i++) mo_clip_free(&c[i]);
    si_free(&m); return ok;
}
