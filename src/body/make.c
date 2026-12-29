/* ---------- body/make.c: um corpo realista num GLB (docs/body/models.md) ----------
 * Pessoa: feita aqui, com os dados CC0 do MakeHuman (human_*.c). Animal: o GLB do usuario. Os dois podem receber armadura e pecas da deformacao e passam pelo conferidor. */
#define BODY_KINDS "human|man|woman|child|dog|cat|horse|bird"
static int body_no(StGot *g, const char *next, const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g->error, sizeof g->error, fmt, ap); va_end(ap); snprintf(g->next, sizeof g->next, "%s", next); return 0; }
/* o pedido em palavras simples vira os campos de human_words.c; *more: pecas da deformacao que o traje pede por cima (free) */
static int body_person(const StAsk *a, const char *out, long tris, StGot *g, char **more) {
    static const char *const OWN[] = {"kind", "id", "name", "out", "seed", "texture", "guides", "max_tris", "description", "model", NULL}; HwAsk *q = xalloc(1, sizeof *q); char err[400]; *more = NULL;
    if (!hb_need(err, sizeof err)) { free(q); return body_no(g, "connect to the internet and ask again: the files are downloaded once and kept in ~/.katana/human (docs/body/models.md)", "%s", err); }
    bd_begin(a); if (setjmp(g_bd.jb)) { free(q); return bd_end(g, 0); }
    BdJ *o = (BdJ *)bd_spec(a->spec); uint32_t seed = 2166136261u; char t[700], who[sizeof g->note];
    for (int i = 0; i < o->nv; i++) {
        const BdJ *v = o->v[i]; if (v->t == BJ_NUM) snprintf(t, sizeof t, "%g", v->n); else if (v->t == BJ_STR) snprintf(t, sizeof t, "%.690s", v->s); else if (v->t == BJ_ARR) { t[0] = 0; for (int k = 0; k < v->nv; k++) if (v->v[k]->t == BJ_STR && strlen(t) + strlen(v->v[k]->s) + 3 < sizeof t) { if (k) strcat(t, " "); strcat(t, v->v[k]->s); } } else continue;
        int own = 0; for (int k = 0; OWN[k]; k++) own |= !strcmp(v->key, OWN[k]); for (int k = 0; g_bd_keys[k]; k++) own |= !strcmp(v->key, g_bd_keys[k]);
        if (!strcmp(v->key, "description") || !strcmp(v->key, "name") || (!own && strcmp(v->key, "expression"))) seed = hw_hash(t, hw_hash(v->key, seed)); if (!own && !hw_field(q, v->key, t)) hw_say(q, "\"%.24s\" is not a field of a person: ignored", v->key);
    }
    if (!strcmp(a->kind, "man")) hw_put(q, "sex", "male", 2); if (!strcmp(a->kind, "woman")) hw_put(q, "sex", "female", 2); const char *desc = bj_s(o, "description", ""); if (*desc) hw_text(q, desc, 1); if (!strcmp(a->kind, "child") && !*hw_get(q, "age")) hw_put(q, "age", "8", 2);
    if (!*hw_get(q, "height") && a->size[1] > 0) { snprintf(t, sizeof t, "%g", a->size[1]); hw_field(q, "height", t); }
    if (bj_get(o, "seed")) seed = (uint32_t)bd_clamp(bj_d(o, "seed", 1), 0, 4294967295.0); hw_fill(q, seed);
    BdGlb *b = hp_person(q, seed, tris, (int)bj_d(o, "texture", 2048), bj_d(o, "guides", 0) != 0, who, sizeof who); bd_write(b, out);
    const int plate = hw_is(q, "outfit", "armor") && !bj_get(o, "armor"), old = hw_is(q, "outfit", "historical") && !bj_get(o, "wear"); static const char AR[] = "[\"cuirass\",\"fauld\",\"pauldron\",\"rerebrace\",\"couter\",\"vambrace\",\"gauntlet\",\"cuisse\",\"poleyn\",\"greave\"]"; if (plate) bj_set(o, "armor", bj_parse(AR, sizeof AR - 1, "armor")), bj_get(o, "armor_color") ? (void)0 : bj_set(o, "armor_color", bj_str("#7d8288"));      /* sem elmo nem sapato de ferro: o cabelo e o rosto ficam a vista */
    if (old) bj_set(o, "wear", bj_parse(hw_is(q, "sex", "female") ? "[\"robe\"]" : "[\"cape\",\"boots\"]", strlen(hw_is(q, "sex", "female") ? "[\"robe\"]" : "[\"cape\",\"boots\"]"), "wear"));
    if (plate || old) { BdBuf w = {0}; bj_write(&w, o); *more = xalloc(w.n + 1, 1); memcpy(*more, w.p, w.n); }
    snprintf(g->note, sizeof g->note, "%s%s%.300s", who, q->note[0] ? "; note: " : "", q->note); free(q); return bd_end(g, 1);
}
static int body_make(const StAsk *a, StGot *g) {
    memset(g, 0, sizeof *g); const char *kind = a->kind ? a->kind : "", *sp = strstr("|dog|cat|horse|bird|", kind) && *kind ? kind : "human"; const long max = a->max_tris > 0 ? a->max_tris : 200000; int ok;         /* sem teto pedido, a pessoa sai inteira, sem reducao */
    char model[4096] = ""; bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); snprintf(model, sizeof model, "%s", bj_s(bd_spec(a->spec), "model", "")); bd_end(g, 1);
    if (model[0]) { if (bd_wants(a->spec)) { StAsk d = *a; d.kind = "dressed"; ok = bd_make(&d, g); } else { bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); BdGlb *m = bd_glb_load(model); bd_write(m, a->out); snprintf(g->note, sizeof g->note, "imported %.150s", model); ok = bd_end(g, 1); } }
    else if (strcmp(sp, "human")) return body_no(g, "add \"model\":\"path/to/animal.glb\", a realistic model with a skeleton; try it with: katana body check animal.glb", "\"model\": a %s is not drawn by code, it comes from a model file", sp);
    else {
        char *up = NULL; int more = bd_wants(a->spec); ok = body_person(a, a->out, more ? max * 6 / 10 : max, g, &up); StAsk d = *a; if (up) { d.spec = up; more = 1; }                  /* o que vai por cima da roupa usa o resto dos triangulos */
        if (ok && more) { char who[sizeof g->note], on[sizeof g->note]; snprintf(who, sizeof who, "%s", g->note); if (!bd_dress_file(a->out, &d, g)) { remove(a->out); g->note[0] = 0; free(up); return 0; } snprintf(on, sizeof on, "%s", g->note); snprintf(g->note, sizeof g->note, "%.420s; %.150s", who, on); }
        free(up);
    }
    if (!ok) return 0;
    char msg[300], fix[200]; const int e = body_check_file(a->out, sp, 0, msg, sizeof msg, fix, sizeof fix); const size_t n = strlen(g->note);
    if (n < sizeof g->note) { if (e) snprintf(g->note + n, sizeof g->note - n, "; check: %d error(s), %s", e, msg); else snprintf(g->note + n, sizeof g->note - n, "; check: %s", msg[0] ? msg : "OK"); }
    return 1;
}
static int body_make_main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: katana body make '{\"kind\":\"human\",\"sex\":\"female\",\"age\":30}' <out.glb> [triangles]\nkinds: " BODY_KINDS "|dressed|cloth   (docs/body/models.md)\n"); return 2; }
    StAsk a; StGot g; memset(&a, 0, sizeof a); memset(&g, 0, sizeof g); char kind[24] = "human"; a.id = "body"; a.spec = argv[0]; a.out = argv[1]; a.max_tris = argc > 2 ? atol(argv[2]) : 200000; a.seed = 1;
    bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 2; } snprintf(kind, sizeof kind, "%s", bj_s(bd_spec(a.spec), "kind", "human")); bd_end(&g, 1); a.kind = kind;
    char set[80]; snprintf(set, sizeof set, "|%s|", kind); const int cloth = !strcmp(kind, "dressed") || !strcmp(kind, "cloth");
    if (!cloth && !strstr("|" BODY_KINDS "|", set)) { fprintf(stderr, "error: \"kind\": \"%s\" is not known\nnext: use one of " BODY_KINDS "|dressed|cloth\n", kind); return 2; }
    if (!(cloth ? bd_make : body_make)(&a, &g)) { fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 1; } printf("saved %s\n%s\n", a.out, g.note); return 0;
}
