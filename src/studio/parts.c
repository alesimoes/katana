/* ---------- studio/parts.c: classe de material e tecnica de cada parte de um asset (docs/studio/representation.md) ----------
 * Parte = um material do GLB. O que foi escolhido fica no proprio arquivo, em materials[i].extras.katana:
 *   {"class": "cloth", "technique": "clusters", "also": "cloth,displacement,curves"}
 * So a classe basta: a tecnica vem da tabela. Quem nao conhece a chave ignora (e o lugar que o glTF reserva para isso). */
typedef struct { const char *code, *name, *what; } StTechName;
static const StTechName ST_TECHS[] = {
    {"T", "clusters", "triangle clusters with continuous detail: solid and skinned surfaces"},
    {"D", "displacement", "micro displacement over triangles: pores, stitches, scratches, stone grain"},
    {"C", "curves", "curves: hair, fur, threads, grass"},
    {"G", "splats", "Gaussian splats: captured places and far scenery"},
    {"V", "volume", "density grids: smoke, fog, fire, clouds"},
    {"P", "particles", "sparks, debris, rain, spray"},
    {"A", "layers", "analytic layered shading over triangles: eyes, water, glass, car paint"},
    {"S", "cloth", "simulated cloth over triangles, with thickness at the edges"} };
enum { ST_NTECH = sizeof ST_TECHS / sizeof *ST_TECHS };
typedef struct { const char *name, *main, *also, *words; } StClass;      /* words: pedacos de nome de material que sugerem a classe, em ordem de prioridade na tabela */
static const StClass ST_CLASSES[] = {
    {"hair", "curves", "clusters", "hair|cabelo|beard|barba|eyebrow|eyelash|brow|sobrancelha|lash|cilio|mustache|bigode"},
    {"fur", "curves", "clusters", "fur|pelo|pelagem|mane|crina"},
    {"feather", "clusters", "curves", "feather|pena|plume"},
    {"eye", "clusters", "layers", "eye|olho|iris|cornea|sclera"},
    {"teeth", "clusters", "", "teeth|tooth|dente|tongue|lingua|gum"},
    {"scales", "clusters", "displacement,layers", "scale|escama"},
    {"leather", "clusters", "displacement,layers", "leather|couro|boot|bota|shoe|sapato|belt|cinto|glove|luva|sandal"},
    {"cloth", "clusters", "cloth,displacement,curves", "cloth|fabric|tecido|shirt|camisa|pants|calca|jean|denim|skirt|saia|dress|vestido|jacket|jaqueta|coat|casaco|wool|cotton|suit|sock|meia|short|roupa|uniform"},
    {"skin", "clusters", "displacement,layers,curves", "skin|pele|flesh|body|corpo|face|rosto|head|cabeca|nail|unha|lip"},
    {"glass", "clusters", "layers", "glass|vidro|lens|lente|window|janela"},
    {"paint", "clusters", "layers", "paint|pintura|lacquer|verniz"},
    {"metal", "clusters", "displacement,layers", "metal|steel|aco|iron|ferro|gold|ouro|silver|prata|armor|armadura|blade|lamina|gun|arma|chrome|copper|brass"},
    {"wood", "clusters", "displacement", "wood|madeira|bark|casca|trunk|tronco"},
    {"stone", "clusters", "displacement", "stone|pedra|rock|rocha|concrete|concreto|brick|tijolo|wall|parede|ground|chao|soil|terra|asphalt|sand"},
    {"foliage", "clusters", "curves,splats", "leaf|leaves|folha|foliage|plant|tree|arvore"},
    {"grass", "curves", "clusters", "grass|grama|needle"},
    {"water", "clusters", "layers,particles", "water|agua|river"},
    {"smoke", "volume", "particles", "smoke|fumaca|fog|cloud|nuvem|dust|poeira"},
    {"fire", "volume", "particles", "fire|fogo|flame|chama|spark"},
    {"scenery", "splats", "clusters", "scenery|cenario|backdrop|panorama"},
    {"plastic", "clusters", "", "plastic|plastico|rubber|borracha|tire|pneu"},
    {"other", "clusters", "", ""} };
enum { ST_NCLASS = sizeof ST_CLASSES / sizeof *ST_CLASSES };
/* tecnica pelo encaixe "studio.tech"; NULL = ninguem a oferece nesta compilacao */
static const StTech *stu_tech(const char *name) { const StTech *t; for (int i = 0; (t = stu_tech_at(i)) != NULL; i++) if (!strcmp(t->name, name)) return t; return NULL; }
static const char *stu_techname(const char *w) { for (int i = 0; i < ST_NTECH; i++) if (!strcasecmp(w, ST_TECHS[i].name) || !strcasecmp(w, ST_TECHS[i].code)) return ST_TECHS[i].name; return NULL; }
static const StClass *stu_class(const char *w) { for (int i = 0; i < ST_NCLASS; i++) if (!strcasecmp(w, ST_CLASSES[i].name)) return &ST_CLASSES[i]; return NULL; }
/* palpite pelo nome: a palavra tem de comecar onde comeca uma palavra do nome ("Head_Hair" -> hair) */
static const StClass *stu_guess(const char *name) {
    for (int i = 0; i < ST_NCLASS; i++) for (const char *w = ST_CLASSES[i].words; *w; ) {
        const size_t n = strcspn(w, "|");
        for (const char *p = name; *p; p++) if (!strncasecmp(p, w, n) && (p == name || !isalpha((unsigned char)p[-1]) || (islower((unsigned char)p[-1]) && isupper((unsigned char)*p)))) return &ST_CLASSES[i];
        w += n; if (*w) w++;
    }
    return &ST_CLASSES[ST_NCLASS - 1];
}
/* GLB aberto: a arvore do JSON e o resto do arquivo (os blocos binarios) como estava */
typedef struct { char *f; size_t n, rest; StJ *j; } StAsset;
static int sa_open(StAsset *a, const char *path) {
    memset(a, 0, sizeof *a); a->f = stu_slurp(path, &a->n); if (!a->f) { fprintf(stderr, "error: cannot read %s\n", path); return 0; }
    const uint8_t *b = (const uint8_t *)a->f; StGlb g; char er[200] = "";
    if (!stu_glb_check(b, a->n, 0, &g)) { fprintf(stderr, "error: %s is not a valid .glb: %s\nnext: bring it in with StudioModel first\n", path, g.err[0]); return 0; }
    const size_t jn = sg_u32(b + 12); a->rest = 20 + jn; a->j = sj_parse(a->f + 20, jn, er, sizeof er); if (!a->j) { fprintf(stderr, "error: %s: %s\n", path, er); return 0; }
    if (!sj_len(sj_get(a->j, "materials"))) { fprintf(stderr, "error: %s has no materials, so it has no parts to choose for\nnext: give it one with StudioMaterial\n", path); return 0; }
    return 1;
}
static void sa_close(StAsset *a) { free(a->f); sj_free(a->j); }
static int sa_save(StAsset *a, const char *path) {
    StB s = {0}, o = {0}; sj_write(&s, a->j, -1); while (s.n & 3) sb_s(&s, " ");
    const uint32_t h[5] = {0x46546c67, 2, (uint32_t)(20 + s.n + a->n - a->rest), (uint32_t)s.n, 0x4e4f534a}; sb_add(&o, h, 20); sb_add(&o, s.p, s.n); sb_add(&o, a->f + a->rest, a->n - a->rest);
    const int ok = stu_save(path, o.p, o.n); if (!ok) fprintf(stderr, "error: cannot write %s\n", path);
    free(s.p); free(o.p); return ok;
}
static const StJ *sa_tag(const StJ *mat) { return sj_get(sj_get(mat, "extras"), "katana"); }
typedef struct { const StClass *c; const char *cls, *tech, *also; int set, own; } StPick;      /* set: classe escolhida; own: tecnica trocada */
static StPick sa_pick(const StJ *mat) {
    const StJ *t = sa_tag(mat); const char *c = sj_s(t, "class", ""), *k = sj_s(t, "technique", ""); StPick p; memset(&p, 0, sizeof p);
    p.c = stu_class(c); p.set = p.c != NULL; if (!p.c) p.c = stu_guess(sj_s(mat, "name", ""));
    p.own = stu_techname(k) != NULL; p.tech = p.own ? stu_techname(k) : p.c->main; p.also = sj_get(t, "also") ? sj_s(t, "also", "") : p.own ? "" : p.c->also; p.cls = p.c->name; return p;
}
static long sa_tris(const StJ *j, long mat) {
    long n = 0; const StJ *ac = sj_get(j, "accessors"); const StJ *ms = sj_get(j, "meshes");
    if (ms) for (const StJ *m = ms->kid; m; m = m->next) { const StJ *ps = sj_get(m, "primitives"); if (ps) for (const StJ *p = ps->kid; p; p = p->next) if ((long)sj_d(p, "material", -1) == mat) n += (long)sj_d(sj_at(ac, (long)sj_d(p, "indices", sj_d(sj_get(p, "attributes"), "POSITION", -1))), "count", 0) / 3; }
    return n;
}
static void sa_list(const StAsset *a, FILE *f) {
    long i = 0; char need[400] = ""; int guess = 0;
    for (const StJ *m = sj_get(a->j, "materials")->kid; m; m = m->next, i++) {
        const StPick p = sa_pick(m); guess += !p.set;
        fprintf(f, "#%ld %s: %ld triangles, class %s%s, technique %s%s%s%s\n", i + 1, sj_s(m, "name", "(no name)"), sa_tris(a->j, i), p.cls, p.set ? "" : " (guessed from the name)", p.tech, p.also[0] ? " + " : "", p.also, p.own ? " (chosen)" : "");
        char all[200]; snprintf(all, sizeof all, "%s,%s", p.tech, p.also); for (char *sv = NULL, *w = strtok_r(all, ",", &sv); w; w = strtok_r(NULL, ",", &sv)) if (!stu_tech(w) && !strstr(need, w) && strlen(need) + strlen(w) + 3 < sizeof need) { strcat(need, need[0] ? ", " : ""); strcat(need, w); }
    }
    if (guess) fprintf(f, "next: check the guessed classes and set the wrong ones\n");
    if (need[0]) fprintf(f, "not available in this katana yet: %s. The choice is kept in the file; the preview draws the triangles\n", need);
}
static int stu_parts_cmd(int argc, char **argv) {
    if (argc == 1 && !strcmp(argv[0], "techniques")) {
        for (int i = 0; i < ST_NTECH; i++) { const StTech *t = stu_tech(ST_TECHS[i].name); printf("%s (%s): %s. %s\n", ST_TECHS[i].name, ST_TECHS[i].code, ST_TECHS[i].what, !t ? "Not available yet" : t->make && t->draw ? "Makes and draws" : t->make ? "Makes, does not draw yet" : "Draws"); }
        printf("classes, with the technique each one starts with:\n"); for (int i = 0; i < ST_NCLASS; i++) printf("  %s: %s%s%s\n", ST_CLASSES[i].name, ST_CLASSES[i].main, ST_CLASSES[i].also[0] ? " + " : "", ST_CLASSES[i].also);
        return 0;
    }
    if (argc < 1 || (argc > 1 && argc < 3)) { fprintf(stderr, "usage: katana studio parts techniques\n       katana studio parts <file.glb>\n       katana studio parts <file.glb> <name | #number | *> [class=NAME] [technique=NAME|default] [also=NAME,NAME] [out=file.glb]\n"); return 2; }
    const char *part = argc > 1 ? argv[1] : NULL, *cls = NULL, *tech = NULL, *also = NULL, *out = argv[0]; char al[200] = ""; StAsset a; int rc = 1, hit = 0;
    for (int i = 2; i < argc; i++) {
        const char *v = strchr(argv[i], '='); const size_t k = v ? (size_t)(v++ - argv[i]) : 0;
        if (k == 5 && !strncmp(argv[i], "class", 5)) { const StClass *c = stu_class(v); if (!c) { fprintf(stderr, "error: class \"%.40s\" does not exist\nnext: use one of:", v); for (int q = 0; q < ST_NCLASS; q++) fprintf(stderr, " %s", ST_CLASSES[q].name); fprintf(stderr, "\n"); return 1; } cls = c->name; }
        else if (k == 9 && !strncmp(argv[i], "technique", 9)) tech = v;
        else if (k == 4 && !strncmp(argv[i], "also", 4)) also = v;
        else if (k == 3 && !strncmp(argv[i], "out", 3)) out = v;
        else { fprintf(stderr, "error: %s is not an option\n", argv[i]); return 2; }
    }
    const char *bad = NULL; if (tech && strcmp(tech, "default")) { const char *t = stu_techname(tech); if (!t) bad = tech; tech = t; }
    if (also) { char t[200]; snprintf(t, sizeof t, "%s", also); for (char *sv = NULL, *w = strtok_r(t, ", ", &sv); w && !bad; w = strtok_r(NULL, ", ", &sv)) { const char *n = stu_techname(w); if (!n) { bad = also; break; } if (strlen(al) + strlen(n) + 2 < sizeof al) { strcat(al, al[0] ? "," : ""); strcat(al, n); } } }
    if (bad) { fprintf(stderr, "error: technique \"%.60s\" does not exist\nnext: use one of:", bad); for (int q = 0; q < ST_NTECH; q++) fprintf(stderr, " %s", ST_TECHS[q].name); fprintf(stderr, "\n"); return 1; }
    if (part && !cls && !tech && !also) { fprintf(stderr, "error: say what to change: class, technique or also\n"); return 2; }
    if (!sa_open(&a, argv[0])) goto end;
    if (part) {
        long i = 0; for (StJ *m = sj_get(a.j, "materials")->kid; m; m = m->next) if (i++, !strcmp(part, "*") || (part[0] == '#' ? atol(part + 1) == i : !strcasecmp(part, sj_s(m, "name", "")))) {      /* #N: material sem nome, ou nome repetido */
            hit++; StJ *e = sj_get(m, "extras"), *t; if (!e || e->t != SJ_OBJ) { sj_set(m, "extras", sj_new(SJ_OBJ)); e = sj_get(m, "extras"); }
            t = sj_get(e, "katana"); if (!t || t->t != SJ_OBJ) { sj_set(e, "katana", sj_new(SJ_OBJ)); t = sj_get(e, "katana"); }
            if (cls) { sj_set(t, "class", sj_str(cls)); if (!tech) sj_del(t, "technique"); if (!also) sj_del(t, "also"); }      /* classe nova: volta para a tecnica dela */
            if (tech) { if (!strcmp(tech, "default")) sj_del(t, "technique"); else sj_set(t, "technique", sj_str(tech)); if (!also) sj_del(t, "also"); }
            if (also) sj_set(t, "also", sj_str(al));
        }
        if (!hit) { fprintf(stderr, "error: no part is called \"%.60s\"\nparts:", part); i = 0; for (const StJ *m = sj_get(a.j, "materials")->kid; m; m = m->next) fprintf(stderr, "%s #%ld %s", i ? "," : "", i + 1, sj_s(m, "name", "(no name)")), i++; fprintf(stderr, "\n"); goto end; }
        if (!sa_save(&a, out)) goto end;
        printf("%d part(s) changed in %s\n", hit, out);
    }
    sa_list(&a, stdout); rc = 0;
end:
    sa_close(&a); return rc;
}
