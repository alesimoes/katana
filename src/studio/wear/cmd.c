/* ---------- studio/wear/cmd.c: katana studio wear: veste, troca e guarda roupas num personagem (docs/body/wardrobe.md) ----------
 * As pecas sao feitas no modulo body, sob medida para cada corpo. Aqui: ler a receita gravada no personagem, trocar as pecas e refazer o arquivo
 * inteiro pela mesma cadeia do StudioCharacter: mesmo corpo, mesmo rosto, roupa nova. */
static const char SW_HELP[] =
"katana studio wear \"<clothes in words>\" [--on hero.glb] [-o folder] [--person \"a strong man of 40\"] [--only] [--save piece.glb] [--fivem] [--role main|medium|distant]\n"
"  Words, Portuguese or English: \"tunica medieval de la marrom com capuz e cinto\", \"plate armor\", \"white sneakers\", \"black cap\", \"long red silk dress\".\n"
"  Several pieces: separated by commas. A saved piece: its .glb. An own object fitted to a place: head:helmet.glb, foot:boot.glb, hand:..., torso:...\n"
"  --on    a person made by this katana: the same person gets the clothes; pieces of other places stay, unless --only\n"
"  --save  also writes the clothes alone, to wear on any other person\n"
"  katana studio wear list   every piece it knows, and the words for each\n";
static int sw_no(const char *next, const char *fmt, ...) { va_list a; va_start(a, fmt); fputs("error: ", stderr); vfprintf(stderr, fmt, a); va_end(a); fprintf(stderr, "\nnext: %s\n", next); return 1; }
static StJ *sw_saved(const char *glb) {      /* extras.wear do arquivo pronto, ou NULL */
    size_t n; char *b = stu_slurp(glb, &n), er[200]; uint32_t jl = 0; if (b && n > 20) memcpy(&jl, b + 12, 4); StJ *r = jl && jl <= n - 20 && !memcmp(b, "glTF", 4) ? sj_parse(b + 20, jl, er, sizeof er) : NULL, *w = NULL; free(b); if (!r) return NULL;
    const StJ *a[3] = {sj_get(r, "asset"), sj_at(sj_get(r, "scenes"), 0), NULL}; for (int i = 0; i < 2 && !w; i++) { const StJ *x = sj_get(a[i], "extras"); const StJ *k = sj_get(x, "katana"); const StJ *v = sj_get(k ? k : x, "wear"); if (v) w = sj_copy(v); } for (long i = 0; !w && i < sj_len(sj_get(r, "nodes")); i++) { const StJ *v = sj_get(sj_get(sj_at(sj_get(r, "nodes"), i), "extras"), "wear"); if (v) w = sj_copy(v); }
    sj_free(r); return w;
}
/* so as malhas das pecas, com o esqueleto e as linhas que as descrevem: veste outra pessoa */
static int sw_save(const char *glb, const StJ *pieces, const char *out) {
    SiModel m; memset(&m, 0, sizeof m); if (!si_load(glb, &m)) { si_errout(); return 0; } char *on = xalloc((size_t)m.no + 1, 1); int any = 0;
    for (int o = 0; o < m.no; o++) for (long i = 0; i < sj_len(pieces); i++) { const char *l = sj_at(pieces, i)->s; const size_t k = strcspn(l, " "); if (!strncmp(m.O[o].name, l, k) && (!m.O[o].name[k] || (m.O[o].name[k] == '_' && isdigit((unsigned char)m.O[o].name[k + 1])))) any |= on[o] = 1; }
    int k = 0; for (int t = 0; t < m.nt; t++) if (on[m.T[t].obj]) m.T[k++] = m.T[t]; m.nt = k; free(on); StJ *w = sj_new(SJ_OBJ), *x = sj_new(SJ_OBJ); sj_set(w, "pieces", sj_copy(pieces)); sj_set(x, "kind", sj_str("wear")); sj_set(x, "wear", w); StB s = {0}; sj_write(&s, x, -1); sj_free(x);
    if (any) si_compact(&m); const int ok = any && si_glb_write(&m, "wear", s.p, out); if (any && !ok) si_errout(); free(s.p); si_free(&m); return ok;
}
static int sw_main(int argc, char **argv) {
    const char *req = NULL, *on = NULL, *out = NULL, *person = NULL, *save = NULL, *role = NULL, *name = NULL, *seed = NULL; int only = 0, fivem = 0;
    if (argc < 1 || !strcmp(argv[0], "help")) { fputs(SW_HELP, argc ? stdout : stderr); return argc ? 0 : 2; }
    if (!strcmp(argv[0], "list")) { char *o = NULL; const char *const a[] = {"body", "wardrobe", NULL}; const int ok = sn_run(a, &o); if (o) fputs(o, stdout); free(o); return !ok; }
    for (int i = 0; i < argc; i++) {
        const char *k = argv[i]; if (!strcmp(k, "--only")) { only = 1; continue; } if (!strcmp(k, "--fivem")) { fivem = 1; continue; } if (k[0] != '-') { req = k; continue; }
        const struct { const char *k; const char **v; } O[] = {{"--on", &on}, {"-o", &out}, {"--out", &out}, {"--person", &person}, {"--save", &save}, {"--role", &role}, {"--name", &name}, {"--seed", &seed}}; int hit = 0; for (size_t z = 0; z < sizeof O / sizeof *O; z++) if (!strcmp(k, O[z].k) && i + 1 < argc) { *O[z].v = argv[++i]; hit = 1; break; } if (!hit) return sw_no("katana studio wear help", "\"%s\" is not an option, or its value is missing", k);
    }
    if (!req || !*req) return sw_no("katana studio wear \"tunica medieval marrom com capuz\" --on hero.glb", "say which clothes"); if (!sn_has("human")) return sw_no("katana module on body", "the module body, which makes people and clothes, is off or not in this katana");
    StJ *q = NULL, *old = on ? sw_saved(on) : NULL, *pc = sj_new(SJ_ARR); if (on && (!old || !sj_get(old, "spec"))) { sj_free(old); sj_free(pc); return sw_no("make the person with StudioCharacter or with --person, or dress your own model with katana body make '{\"kind\":\"dressed\",...}'", "%s is not a person made by this katana (or was made before the wardrobe existed)", on); }
    q = old ? sj_copy(sj_get(old, "spec")) : sj_new(SJ_OBJ); if (person) sj_set(q, "description", sj_str(person)); if (only) sj_del(q, "hold"); if (role) sj_set(q, "role", sj_str(role)); if (seed) sj_set(q, "seed", sj_num(atof(seed))); if (old && !only) for (long i = 0; i < sj_len(sj_get(old, "pieces")); i++) sj_push(pc, sj_copy(sj_at(sj_get(old, "pieces"), i))); sj_push(pc, sj_str(req)); sj_set(q, "clothes", pc); if (fivem) { sj_set(q, "fivem", sj_bool(1)); sj_set(q, "kind", sj_str("clothes")); }
    char dir[1200], nm[64], f[1500]; if (out) snprintf(dir, sizeof dir, "%s", out); else snprintf(dir, sizeof dir, "characters/wear_%04x", hw_hash(req, hw_hash(on ? on : person ? person : "", 5)) >> 16); size_t dn = strlen(dir); while (dn > 1 && dir[dn - 1] == '/') dir[--dn] = 0; { const char *b = strrchr(dir, '/'); si_mkname(name ? name : b && b[1] ? b + 1 : dir, nm, sizeof nm); if (!si_isname(nm)) snprintf(nm, sizeof nm, "person"); } sj_set(q, "name", sj_str(nm));
    StB s = {0}; sj_write(&s, q, -1); char *a[] = {(char *)"person", dir, s.p}; int rc = sn_main(3, a); snprintf(f, sizeof f, "%s/%s.glb", dir, nm);
    if (!rc && save) { StJ *w = sw_saved(f); if (!w || !sj_len(sj_get(w, "pieces")) || !sw_save(f, sj_get(w, "pieces"), save)) rc = sw_no("ask for a piece of the wardrobe (katana studio wear list)", "the clothes alone were not saved"); else printf("saved piece: %s (wear it on anyone: katana studio wear %s --on other.glb)\n", save, save); sj_free(w); }
    if (!rc && on) { StJ *w = sw_saved(f); (void)w; sj_free(w); printf("note: the new file has idle, walk and run; other movements put on %s before: ask StudioMotion again on %s\n", on, f); }
    free(s.p); sj_free(q); sj_free(old); return rc;
}
