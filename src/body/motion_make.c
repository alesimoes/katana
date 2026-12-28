/* ---------- body/motion_make.c: o maker (contrato em src/studio/api.h) ----------
 * Tipos human_rig, dog_rig, cat_rig, horse_rig, bird_rig: esqueleto, malha simples e animacoes no lugar.
 * Chaves: "clips" (lista de nomes; sem ela, as oito do formato comum), "walk_speed" e "run_speed" (m/s), "color" (#rrggbb). */
#define MO_KINDS "human_rig|dog_rig|cat_rig|horse_rig|bird_rig"
/* valor de uma chave do primeiro nivel do objeto; NULL se nao ha. So acha o comeco: quem chama le o tipo que espera */
static const char *mo_json_key(const char *p, const char *key) {
    int depth = 0; const size_t kl = strlen(key);
    for (; p && *p; p++) {
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') depth--;
        else if (*p == '"') {
            const char *b = ++p; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
            if (!*p) return NULL;
            const char *q = p + 1; while (*q && isspace((unsigned char)*q)) q++;
            if (depth == 1 && *q == ':' && (size_t)(p - b) == kl && !strncmp(b, key, kl)) { q++; while (*q && isspace((unsigned char)*q)) q++; return q; }
        }
    }
    return NULL;
}
static int mo_bad(StGot *g, const char *err, const char *next) { snprintf(g->error, sizeof g->error, "%s", err); snprintf(g->next, sizeof g->next, "%s", next); return 0; }
static int mo_speed_key(const char *spec, const char *key, double *v, StGot *got) {
    const char *p = mo_json_key(spec, key); *v = 0;
    if (!p || !strncmp(p, "null", 4)) return 1;
    char *e; *v = strtod(p, &e); if (e != p && *v >= 0.05 && *v <= 30) return 1;
    char m[120], n[120]; snprintf(m, sizeof m, "\"%s\" must be a number of metres per second from 0.05 to 30", key); snprintf(n, sizeof n, "remove \"%s\" to use the natural speed of the animal", key);
    return mo_bad(got, m, n);
}
static int mo_make_body(const StAsk *ask, StGot *got) {
    volatile int cre = -1; for (int i = 0; i < MO_NCRE; i++) { char k[24]; snprintf(k, sizeof k, "%s_rig", g_mo_cre[i].name); if (ask->kind && !strcmp(k, ask->kind)) cre = i; }
    if (cre < 0) return mo_bad(got, "\"kind\" is not a rig of this module", "use one of human_rig, dog_rig, cat_rig, horse_rig, bird_rig");
    const char *spec = ask->spec ? ask->spec : "{}", *p; double vw, vr, rgb[3] = {0.72, 0.62, 0.52};
    if (!mo_speed_key(spec, "walk_speed", &vw, got) || !mo_speed_key(spec, "run_speed", &vr, got)) return 0;
    if ((p = mo_json_key(spec, "color")) && strncmp(p, "null", 4)) {
        unsigned c[3]; int n = 0;
        if (sscanf(p, "\"#%2x%2x%2x%n", &c[0], &c[1], &c[2], &n) != 3 || n != 8 || p[8] != '"') return mo_bad(got, "\"color\" must be written as #rrggbb", "use \"color\":\"#b89a7a\"");
        for (int i = 0; i < 3; i++) rgb[i] = c[i] / 255.0;
    }
    char names[16][16]; int nn = 0;
    if ((p = mo_json_key(spec, "clips")) && strncmp(p, "null", 4)) {
        if (*p != '[') return mo_bad(got, "\"clips\" must be a list of names", "use \"clips\":[\"idle\",\"walk\"]");
        for (p++; *p && *p != ']'; p++) {
            if (*p == ',' || isspace((unsigned char)*p)) continue;
            if (*p != '"') return mo_bad(got, "\"clips\" may hold only names in quotes", "use \"clips\":[\"idle\",\"walk\"]");
            const char *b = ++p; while (*p && *p != '"') p++;
            if (!*p || p - b > 15 || nn >= 16) return mo_bad(got, "\"clips\" has a name that is too long or more than 16 names", "remove \"clips\" to get the eight common animations");
            memcpy(names[nn], b, (size_t)(p - b)); names[nn][p - b] = 0;
            int dup = 0; for (int i = 0; i < nn; i++) dup |= !strcmp(names[i], names[nn]);
            nn += !dup;
        }
        if (!nn) return mo_bad(got, "\"clips\" is empty", "remove \"clips\" to get the eight common animations");
    } else for (; nn < 8; nn++) snprintf(names[nn], sizeof names[nn], "%s", g_mo_std[nn]);

    /* tamanho: escala uniforme que cabe na caixa pedida */
    static MoSkel s; mo_skel_init(&s, (MoCre)cre, 1); double ext[3] = {0, mo_skel_height(&s), 0}, lo = 0, hi = 0, scale = 0; int limbs = 0;
    for (int i = 1; i < s.n; i++) {
        const MoBone *b = &s.b[i]; const double r = fmax(b->r0, b->r1); limbs += b->r0 > 0;
        ext[0] = fmax(ext[0], 2 * (fmax(fabs(b->p.x), fabs(b->tail.x)) + r)); lo = fmin(lo, fmin(b->p.z, b->tail.z) - r); hi = fmax(hi, fmax(b->p.z, b->tail.z) + r);
    }
    ext[2] = hi - lo;
    for (int i = 0; i < 3; i++) if (ask->size[i] > 0) { const double r = ask->size[i] / ext[i]; if (!scale || r < scale) scale = r; }
    if (!scale) scale = 1;
    if (!(scale >= 0.1 && scale <= 10)) {
        char n[200]; snprintf(n, sizeof n, "use \"size\":[0,%.2g,0] (natural height), or any height from %.2g to %.2g", ext[1], ext[1] * 0.1, ext[1] * 10);
        return mo_bad(got, "\"size\" is out of range for this animal", n);
    }
    mo_skel_init(&s, (MoCre)cre, scale);
    int sides = ask->max_tris > 0 && ask->max_tris < 96L * limbs ? (int)(ask->max_tris / (8 * limbs)) : 12;
    if (sides < 4) { char n[120]; snprintf(n, sizeof n, "allow at least %d triangles for this part", 32 * limbs); return mo_bad(got, "the triangle budget is too small for this skeleton", n); }

    static MoClip c[16]; memset(c, 0, sizeof c); volatile int ok = 0; g_mo_armed = 1;
    if (setjmp(g_mo_jb)) ok = mo_bad(got, "out of memory while making the animations", "ask for fewer names in \"clips\"");
    else {
        ok = 1;
        for (int i = 0; i < nn && ok; i++) {
            const double v = !strcmp(names[i], "walk") ? vw : !strcmp(names[i], "run") ? vr : 0;
            if (mo_clip_make(&c[i], &s, names[i], v)) continue;
            snprintf(got->error, sizeof got->error, "\"clips\" has \"%s\", which a %s does not have", names[i], g_mo_cre[cre].name);
            snprintf(got->next, sizeof got->next, "use names from: %s", mo_clip_names((MoCre)cre)); ok = 0;
        }
        if (ok) {
            const int t = mo_glb_write(ask->out, &s, c, nn, rgb, sides);
            if (!t) ok = mo_bad(got, "could not write the output file", "check that the project folder exists and has free space");
            else {
                double w = 0, r = 0; for (int i = 0; i < nn; i++) { if (!strcmp(c[i].name, "walk")) w = c[i].speed; if (!strcmp(c[i].name, "run")) r = c[i].speed; }
                snprintf(got->note, sizeof got->note, "%s rig: %d bones, %d triangles, %d animations, %.2f m tall, walk %.2f m/s, run %.2f m/s", g_mo_cre[cre].name, s.n, t, nn, mo_skel_height(&s), w, r);
            }
        }
    }
    g_mo_armed = 0; for (int i = 0; i < 16; i++) mo_clip_free(&c[i]);
    return ok;
}
#define MO_MAKER mo_make_body, MO_KINDS, "skeletons with idle, walk, run, jump, fall, hit, die, attack; animals also trot, gallop; birds also fly", "{\"kind\":\"dog_rig\",\"clips\":[\"idle\",\"walk\",\"trot\"]}"
