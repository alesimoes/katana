/* ---------- body/make.c: um corpo realista num GLB (docs/body/models.md) ----------
 * Pessoa: o plugin do Blender faz. Animal: o GLB do usuario. Os dois podem receber armadura e pecas da deformacao e passam pelo conferidor. */
#define BODY_KINDS "human|man|woman|child|dog|cat|horse|bird"
static int body_no(StGot *g, const char *next, const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g->error, sizeof g->error, fmt, ap); va_end(ap); snprintf(g->next, sizeof g->next, "%s", next); return 0; }
/* uma linha "HUMAN error: ..." ou "HUMAN next: ..." do plugin */
static int body_line(const char *log, const char *tag, char *out, size_t cap) { const char *p = log ? strstr(log, tag) : NULL; if (!p) return 0; p += strlen(tag); snprintf(out, cap, "%.*s", (int)strcspn(p, "\r\n"), p); return 1; }
/* as chaves da pessoa seguem para o plugin como vieram; quem confere os valores e ele */
static int body_person(const StAsk *a, const char *out, long tris, StGot *g) {
    static const char *const K[] = {"sex", "age", "height", "build", "ancestry", "skin", "hair", "eyes", "outfit", "clothes", "texture", "guides", "top", "bottom", "top_color", "bottom_color", "pattern", "expression", "seed", NULL}; char *js = NULL, *log = NULL, err[1400] = ""; int ok = 0;
    bd_begin(a); if (!setjmp(g_bd.jb)) {
        const BdJ *o = bd_spec(a->spec); BdJ *q = bj_new(BJ_OBJ);
        for (int i = 0; K[i]; i++) if (bj_get(o, K[i])) bj_set(q, K[i], bj_get(o, K[i]));
        if (!strcmp(a->kind, "man")) bj_set(q, "sex", bj_str("male")); if (!strcmp(a->kind, "woman")) bj_set(q, "sex", bj_str("female")); if (!strcmp(a->kind, "child") && !bj_get(o, "age")) bj_set(q, "age", bj_num(8));
        if (!bj_get(o, "height") && a->size[1] > 0) bj_set(q, "height", bj_num(a->size[1]));
        bj_set(q, "max_tris", bj_num((double)tris)); bj_set(q, "out", bj_str(out)); BdBuf b = {0}; bj_write(&b, q); js = xalloc((size_t)b.n + 1, 1); memcpy(js, b.p, (size_t)b.n); js[b.n] = 0;
    } else return bd_end(g, 0);
    g_bd.armed = 0; bd_free_all(); remove(out); log = bck_blender("bl_human.py", js, 0, err, sizeof err); free(js);
    if (!access(out, R_OK) && !err[0]) { ok = 1; body_line(log, "HUMAN made: ", g->note, sizeof g->note); }
    else if (body_line(log, "HUMAN error: ", g->error, sizeof g->error)) body_line(log, "HUMAN next: ", g->next, sizeof g->next);
    else body_no(g, "install Blender with the MPFB extension (plugins/blender/README.md), or give a realistic \"model\":\"person.glb\"", "%s", err[0] ? err : "Blender did not write the person");
    free(log); return ok;
}
static int body_make(const StAsk *a, StGot *g) {
    memset(g, 0, sizeof *g); const char *kind = a->kind ? a->kind : "", *sp = strstr("|dog|cat|horse|bird|", kind) && *kind ? kind : "human"; const long max = a->max_tris > 0 ? a->max_tris : 200000; int ok;         /* sem teto pedido, a pessoa sai inteira, sem reducao */
    char model[4096] = ""; bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); snprintf(model, sizeof model, "%s", bj_s(bd_spec(a->spec), "model", "")); bd_end(g, 1);
    if (model[0]) { if (bd_wants(a->spec)) { StAsk d = *a; d.kind = "dressed"; ok = bd_make(&d, g); } else { bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); BdGlb *m = bd_glb_load(model); bd_write(m, a->out); snprintf(g->note, sizeof g->note, "imported %.150s", model); ok = bd_end(g, 1); } }
    else if (strcmp(sp, "human")) return body_no(g, "add \"model\":\"path/to/animal.glb\", a realistic model with a skeleton; try it with: katana body check animal.glb", "\"model\": a %s is not drawn by code, it comes from a model file", sp);
    else {
        const int more = bd_wants(a->spec); ok = body_person(a, a->out, more ? max * 6 / 10 : max, g);                  /* o que vai por cima da roupa usa o resto dos triangulos */
        if (ok && more) { char who[sizeof g->note], on[sizeof g->note]; snprintf(who, sizeof who, "%s", g->note); if (!bd_dress_file(a->out, a, g)) { remove(a->out); g->note[0] = 0; return 0; } snprintf(on, sizeof on, "%s", g->note); snprintf(g->note, sizeof g->note, "%.110s; %.80s", who, on); }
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
