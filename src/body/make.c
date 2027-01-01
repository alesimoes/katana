/* ---------- body/make.c: um corpo realista num GLB (docs/body/models.md) ----------
 * Pessoa: feita aqui, com os dados CC0 do MakeHuman (human_*.c). Animal: o GLB do usuario. Os dois podem receber armadura e pecas da deformacao e passam pelo conferidor. */
#define BODY_KINDS "human|man|woman|child|dog|cat|horse|bird"
static int body_no(StGot *g, const char *next, const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g->error, sizeof g->error, fmt, ap); va_end(ap); snprintf(g->next, sizeof g->next, "%s", next); return 0; }
/* o pedido em palavras simples vira os campos de human_words.c */
static char g_body_undone[1600];      /* linhas "NOT DONE" do ultimo pedido: o que ele diz e nada aqui faz */
/* tira do texto o que o guarda-roupa sabe ler; o que sobra das tabelas da pessoa e da roupa nao foi entendido */
static void body_undone(const char *text) {
    char t[3000], w[700]; hw_plain(text, t, sizeof t); for (char *c = t; *c; c++) *c = (char)tolower((unsigned char)*c); if (strstr(t, " : ")) return;
    WrBook *b = wr_book(); for (int i = 0; i < b->n; i++) { wr_field(b->l[i], 1, w, sizeof w); hw_blank(t, w); } for (int i = 0; WR_ADJ[i]; i++) { snprintf(w, sizeof w, "%.*s", (int)(strstr(WR_ADJ[i], " : ") - WR_ADJ[i]), WR_ADJ[i]); hw_blank(t, w); } for (size_t i = 0; i < sizeof WR_COL / sizeof *WR_COL; i++) hw_blank(t, WR_COL[i].w); hw_undone(t, g_body_undone, sizeof g_body_undone);
}
static int body_person(const StAsk *a, const char *out, long tris, StGot *g) {
    static const char *const OWN[] = {"kind", "id", "name", "out", "seed", "texture", "guides", "max_tris", "description", "model", "clothes", "held", NULL}; HwAsk *q = xalloc(1, sizeof *q); char err[400];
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
    /* roupas: o campo clothes, ou o que a descricao cita e o pacote nao tem; os trajes de epoca sao conjuntos do guarda-roupa */
    WrList *L = BD_NEW(WrList, 1); const int woman = hw_is(q, "sex", "female"); const BdJ *cl = bj_get(o, "clothes"); if (cl) wr_take_json(L, cl, woman); else if (*desc) { wr_read(L, desc, woman); wr_unpack(L); }
    if (!L->n && !cl) { if (hw_is(q, "outfit", "armor")) wr_take(L, "plate armor", woman); else if (hw_is(q, "outfit", "historical")) wr_take(L, "peasant", woman); } 
    if (cl && !*hw_get(q, "damage")) for (int i = 0; i < L->n; i++) { const char *n = L->v[i].name, *dye = L->v[i].p[0].dye; const int up = !strcmp(n, "tshirt"), low = !strcmp(n, "shorts") || !strcmp(n, "trousers"); if (!up && !low) continue;
        hw_put(q, up ? "top" : "bottom", up ? "tee" : !strcmp(n, "shorts") ? "shorts" : "jeans", 2); if (*dye && *dye != '#') hw_put(q, up ? "top_color" : "bottom_color", dye, 2); if (hw_is(q, "outfit", "none")) hw_put(q, "outfit", "casual", 2); memmove(L->v + i, L->v + i + 1, sizeof(WrPiece) * (size_t)(L->n - i - 1)); L->n--; i--; }
    {   /* armadura ou traje do corpo todo: da descricao so ficam a capa, o que nasce no corpo e o que vai na cabeca descoberta */
        SuitAsk hs; suit_read(q, &hs); int whole = 1; for (int k = SUIT_TORSO; k <= SUIT_SHINS; k++) whole &= (hs.metal[k][0] | hs.paint[k][0]) && (hs.metal[k][1] | hs.paint[k][1]);
        if (whole && !cl) for (int i = 0; i < L->n; i++) { const char *ty = L->v[i].p[0].type; const int keep = !strcmp(ty, "grow") || !strcmp(ty, "cape") || !strcmp(ty, "made") || (L->v[i].cover & WR_H && !hs.helmet); if (!keep) { memmove(L->v + i, L->v + i + 1, sizeof(WrPiece) * (size_t)(L->n - i - 1)); L->n--; i--; } }
        const char *dm = hw_get(q, "damage"); if (*dm) {      /* roupa rasgada: a do pacote nao rasga, entao camiseta e calca viram pecas do guarda-roupa */
            int cov = 0; for (int i = 0; i < L->n; i++) cov |= L->v[i].cover; const int dressed = !whole && !hw_is(q, "outfit", "none");
            for (int s = 0; s < 2; s++) { if (s && hw_is(q, "bottom", "torn_shorts") && !woman) continue; if (!dressed || (cov & (s ? WR_B : WR_T)) || (!s && hw_is(q, "top", "none") && !woman)) continue; const char *lo = hw_get(q, "bottom"), *name = !s ? "tshirt" : strstr(lo, "shorts") ? "shorts" : !strcmp(lo, "skirt") ? "skirt" : "trousers", *col = hw_get(q, s ? "bottom_color" : "top_color"); WrBook *bk = wr_book(); WrPiece *p = wr_new(L, wr_line(bk, name)); if (*col) { char op[40]; snprintf(op, sizeof op, "dye=%s", col); wr_all(p, op, 1); } }
            for (int i = 0; i < L->n; i++) for (int k = 0; k < L->v[i].n; k++) { WrPart *z = &L->v[i].p[k]; if (!strcmp(z->type, "cloth") || !strcmp(z->type, "cape") || !strcmp(z->type, "hood")) { z->v[WP_torn] = !strcmp(dm, "shredded") ? 1.7 : fmax(z->v[WP_torn], 1); z->v[WP_old] = fmax(z->v[WP_old], .6); } }
            if (L->n) wr_finish(L);
        }
    }
    g_body_undone[0] = 0; { BdBuf u = {0}; bb_str(&u, desc); if (cl && cl->t == BJ_STR) { bb_str(&u, ", "); bb_str(&u, cl->s); } else for (int i = 0; cl && i < cl->nv; i++) if (cl->v[i]->t == BJ_STR && !strstr(cl->v[i]->s, " : ") && !strstr(cl->v[i]->s, ".glb")) { bb_str(&u, ", "); bb_str(&u, cl->v[i]->s); } bb_put(&u, "", 1); body_undone(u.p); }
    char *saved; { BdJ *w = bj_new(BJ_OBJ), *sp = bj_new(BJ_OBJ), *pc = bj_new(BJ_ARR); for (int i = 0; i < o->nv; i++) { const char *k = o->v[i]->key; if (!strcmp(k, "clothes") || !strcmp(k, "out") || !strcmp(k, "id")) continue; BdBuf j = {0}; bj_write(&j, o->v[i]); bj_set(sp, k, bj_parse(j.p, j.n, "spec")); bd_free(j.p); } bj_set(sp, "seed", bj_num(seed)); if (!bj_get(sp, "kind")) bj_set(sp, "kind", bj_str(a->kind)); if (!bj_get(sp, "height") && a->size[1] > 0) bj_set(sp, "height", bj_num(a->size[1])); for (int i = 0; i < L->n; i++) { BdBuf t2 = {0}; wr_text(L->v + i, &t2); bb_put(&t2, "", 1); bj_push(pc, bj_str(t2.p)); } bj_set(w, "spec", sp); bj_set(w, "pieces", pc); BdBuf j = {0}; bj_write(&j, w); bb_put(&j, "", 1); saved = j.p; }
    { const BdJ *hd = bj_get(o, "held"); for (int i = 0; hd && i < hd->nv; i++) if (hd->v[i]->t == BJ_STR) {      /* depois da receita: na mao nao e roupa. A mesma peca, ou outra do mesmo lugar, sai do corpo */
        WrList *H = BD_NEW(WrList, 1); wr_take(H, hd->v[i]->s, woman); int k = -1; for (int z = 0; z < H->n; z++) if (H->v[z].cover & WR_H) k = z; if (k < 0) continue; for (int z = 0; z < L->n; z++) if (!strcmp(L->v[z].name, H->v[k].name) || (L->v[z].cover & (WR_H | WR_OVER)) == WR_H) { memmove(L->v + z, L->v + z + 1, sizeof(WrPiece) * (size_t)(L->n - z - 1)); L->n--; z--; }
        L->v = bd_realloc(L->v, sizeof(WrPiece) * (size_t)(L->n + 1)); L->v[L->n] = H->v[k]; L->v[L->n++].held = i + 1; } }
    BdGlb *b = hp_person(q, seed, tris, (int)bj_d(o, "texture", 2048), bj_d(o, "guides", 0) != 0, L, saved, who, sizeof who); bd_write(b, out);
    snprintf(g->note, sizeof g->note, "%s%s%.300s%s%.200s", who, q->note[0] ? "; note: " : "", q->note, L->note[0] ? "; note: " : "", L->note); free(q); return bd_end(g, 1);
}
static int body_make(const StAsk *a, StGot *g) {
    memset(g, 0, sizeof *g); const char *kind = a->kind ? a->kind : "", *sp = strstr("|dog|cat|horse|bird|", kind) && *kind ? kind : "human"; const long max = a->max_tris > 0 ? a->max_tris : 200000; int ok;         /* sem teto pedido, a pessoa sai inteira, sem reducao */
    char model[4096] = ""; bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); snprintf(model, sizeof model, "%s", bj_s(bd_spec(a->spec), "model", "")); bd_end(g, 1);
    if (model[0]) { if (bd_wants(a->spec)) { StAsk d = *a; d.kind = "dressed"; ok = bd_make(&d, g); } else { bd_begin(a); if (setjmp(g_bd.jb)) return bd_end(g, 0); BdGlb *m = bd_glb_load(model); bd_write(m, a->out); snprintf(g->note, sizeof g->note, "imported %.150s", model); ok = bd_end(g, 1); } }
    else if (strcmp(sp, "human")) return body_no(g, "add \"model\":\"path/to/animal.glb\", a realistic model with a skeleton; try it with: katana body check animal.glb", "\"model\": a %s is not drawn by code, it comes from a model file", sp);
    else {
        const int more = bd_wants(a->spec); ok = body_person(a, a->out, more ? max * 6 / 10 : max, g); StAsk d = *a;                  /* o que vai por cima da roupa usa o resto dos triangulos */
        if (ok && more) { char who[sizeof g->note], on[sizeof g->note]; snprintf(who, sizeof who, "%s", g->note); if (!bd_dress_file(a->out, &d, g)) { remove(a->out); g->note[0] = 0; return 0; } snprintf(on, sizeof on, "%s", g->note); snprintf(g->note, sizeof g->note, "%.420s; %.150s", who, on); }
    }
    if (!ok) return 0;
    char msg[300], fix[200]; const int e = body_check_file(a->out, sp, strstr(g->note, "stylized build") != NULL || strstr(g->note, "metal parts") != NULL, msg, sizeof msg, fix, sizeof fix); const size_t n = strlen(g->note);
    if (n < sizeof g->note) { if (e) snprintf(g->note + n, sizeof g->note - n, "; check: %d error(s), %s", e, msg); else snprintf(g->note + n, sizeof g->note - n, "; check: %s", msg[0] ? msg : "OK"); }
    return 1;
}
static int body_make_main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: katana body make '{\"kind\":\"human\",\"sex\":\"female\",\"age\":30}' <out.glb> [triangles]\nkinds: " BODY_KINDS "|dressed|cloth   (docs/body/models.md)\n"); return 2; }
    StAsk a; StGot g; memset(&a, 0, sizeof a); memset(&g, 0, sizeof g); char kind[24] = "human"; a.id = "body"; a.spec = argv[0]; a.out = argv[1]; a.max_tris = argc > 2 ? atol(argv[2]) : 200000; a.seed = 1;
    bd_begin(&a); if (setjmp(g_bd.jb)) { bd_end(&g, 0); fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 2; } snprintf(kind, sizeof kind, "%s", bj_s(bd_spec(a.spec), "kind", "human")); bd_end(&g, 1); a.kind = kind;
    char set[80]; snprintf(set, sizeof set, "|%s|", kind); const int cloth = !strcmp(kind, "dressed") || !strcmp(kind, "cloth");
    if (!cloth && !strstr("|" BODY_KINDS "|", set)) { fprintf(stderr, "error: \"kind\": \"%s\" is not known\nnext: use one of " BODY_KINDS "|dressed|cloth\n", kind); return 2; }
    if (!(cloth ? bd_make : body_make)(&a, &g)) { fprintf(stderr, "error: %s\nnext: %s\n", g.error, g.next); return 1; } printf("saved %s\n%s\n%s", a.out, g.note, g_body_undone); return 0;
}
