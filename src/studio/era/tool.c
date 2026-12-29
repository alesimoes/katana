/* ---------- studio/era/tool.c: ferramenta do modulo studio_era (docs/studio/medieval.md) ----------
 * A cena sai de src/body/world_era_*.c, conferida como as outras; texturas e modelos do usuario entram por studio/world/dress.c. As plantas sao as de
 * city_tree.c, e o capim e o trigo as manchas de world_era_realm.c: cada uma entra uma vez no arquivo e se repete por referencia. */
#define ERA_HELP "places of another age, medieval first: realm (castle, moat, village, fields), castle, village, or one furnished building"
#define ERA_SAMPLE "{\"kind\":\"realm\",\"era\":\"medieval\",\"size\":[240,0,240]}"
typedef struct { TqV eye, at; char what[40]; } SeView;
static int se_views(const MtlGlb *g, SeView *v, int cap) {      /* vistas pelos pontos com nome do proprio arquivo */
    const MtlJ *w = mtl_jget(mtl_jget(mtl_jat(mtl_jget(g->j, "nodes"), 0), "extras"), "world"), *sp = mtl_jget(w, "spots"); static const struct { const char *from, *to, *what; double up0, up1; } V[] = {
        {"market", "church", "the market square", 1.65, 5}, {"drawbridge", "gate", "the castle gate", 1.65, 5}, {"great_hall", "throne", "the great hall", 1.65, 2.2}, {"tavern", NULL, "inside the tavern", 1.6, 1.3}, {"courtyard", "great_hall", "the castle yard", 1.65, 3}};
    int n = 0; for (size_t i = 0; i < sizeof V / sizeof *V && n < cap; i++) {
        const MtlJ *a = mtl_jget(sp, V[i].from), *b = V[i].to ? mtl_jget(sp, V[i].to) : NULL; if (!a || (V[i].to && !b)) continue;
        double p[3], q[3]; for (int k = 0; k < 3; k++) { p[k] = mtl_jval(mtl_jat(a, k), 0); q[k] = b ? mtl_jval(mtl_jat(b, k), 0) : p[k]; }
        if (!b) q[0] = p[0] + 3; const double dx = q[0] - p[0], dz = q[2] - p[2], L = hypot(dx, dz) + 1e-6, bk = !strcmp(V[i].from, "drawbridge") ? 14 : !strcmp(V[i].from, "courtyard") ? 6 : 0;
        v[n].eye = tq_v((float)(p[0] - dx / L * bk), (float)(p[1] + V[i].up0), (float)(p[2] - dz / L * bk)); v[n].at = tq_v((float)q[0], (float)(q[1] + V[i].up1), (float)q[2]); snprintf(v[n].what, sizeof v[n].what, "%s", V[i].what); n++;
    }
    return n;
}
static int se_above(const MtlGlb *g, SeView *v) {      /* do alto, de lado: o lugar inteiro */
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9}; MTL_FOR(m, g->j, "meshes") if (mtl_streq(mtl_jget(m, "name"), "terrain")) MTL_FOR(p, m, "primitives") { const MtlJ *a = mtl_jat(mtl_jget(g->j, "accessors"), (int)mtl_jnum(mtl_jget(p, "attributes"), "POSITION", -1)); for (int k = 0; k < 3; k++) { lo[k] = fmin(lo[k], mtl_jval(mtl_jat(mtl_jget(a, "min"), k), 0)); hi[k] = fmax(hi[k], mtl_jval(mtl_jat(mtl_jget(a, "max"), k), 0)); } }
    if (lo[0] > hi[0]) return 0; const double R = fmax(hi[0] - lo[0], hi[2] - lo[2]) / 2; v->at = tq_v(0, (float)((lo[1] + hi[1]) / 2), 0); v->eye = tq_v((float)(0.62 * R), (float)(hi[1] + 0.62 * R), (float)(1.0 * R)); snprintf(v->what, sizeof v->what, "from above"); return 1;
}
static int se_shots(const char *glb, const char *base, int n) {
    pthread_mutex_lock(&g_mtl_mx); static MtlGlb g; static SeView v[8]; volatile int made = 0; memset(&g, 0, sizeof g); g_mtl_jmp_on = 1;
    if (!setjmp(g_mtl_jmp) && mtl_glb_read(glb, &g)) { int k = se_views(&g, v, n > 1 ? n - 1 : n); if (k < n) k += se_above(&g, &v[k]); for (int i = 0; i < k; i++) { char p[1400]; snprintf(p, sizeof p, "%s-%d.png", base, made + 1); CF_STEP("preview %d of %d: %s", i + 1, k, v[i].what); if (cph_photo(&g, v[i].eye, v[i].at, 60, 1280, 720, 64, 38, 40, .8f, p)) made++; } }
    g_mtl_jmp_on = 0; cph_free(); cy_free(&g.bin); mtl_drop(); mtl_free_all(); pthread_mutex_unlock(&g_mtl_mx); return made;
}
static int se_make(const StAsk *ask, StGot *got) {
    static const struct { const char *model, *kind; int n, own; } P[] = {{"tree", "broad", 2, 0}, {"tree", "round", 1, 0}, {"pine", "pine", 1, 0}, {"shrub", "shrub", 2, 0}, {"tuft", "era_tuft", 4, 1}, {"wheat", "era_wheat", 2, 1}}; enum { NP = 6 }; char (*tmp)[1300] = xalloc(16, 1300); int nt = 0, bad = 0, ok = 0; char e[200]; memset(got, 0, sizeof *got);
    const char *sp = ask->spec && ask->spec[0] ? ask->spec : "{}"; StJ *j = sj_parse(sp, strlen(sp), e, sizeof e); if (!j || j->t != SJ_OBJ) { snprintf(got->error, sizeof got->error, "the description is not a JSON object"); snprintf(got->next, sizeof got->next, "write %s", ERA_SAMPLE); sj_free(j); free(tmp); return 0; }
    const int land = ask->kind && stt_in("realm|castle|village", ask->kind), plants = land && sj_d(j, "plain", 0) == 0 && sj_d(j, "vegetation", 1) > 0; int shots = (int)sj_d(j, "previews", 0); if (shots > 6) shots = 6;
    StJ *m = sj_get(j, "models"); if (plants && (!m || m->t != SJ_OBJ)) { sj_set(j, "models", sj_new(SJ_OBJ)); m = sj_get(j, "models"); } const char *keep = sj_s(j, "plants", NULL); int own[NP]; for (int i = 0; i < NP; i++) own[i] = m && sj_get(m, P[i].model) != NULL;
    for (int i = 0; i < NP && plants && !bad; i++) for (int k = 0; k < P[i].n && !own[i] && !bad; k++) {
        char *f = tmp[nt]; if (keep) snprintf(f, 1300, "%s/plant-%s-%d.glb", keep, P[i].kind, k); else snprintf(f, 1300, "%s.plant%d.glb", ask->out, nt); nt++;
        if (!keep || access(f, R_OK)) { const StAsk a = {P[i].own ? "part" : "plant", P[i].kind, "{\"px\":512}", f, {0, 0, 0}, 11 + (uint64_t)k * 7, 0}; StGot g; if (!wd_make_by(P[i].own ? world_make : city_tree, &a, &g)) { *got = g; bad = 1; break; } }
        StJ *l = sj_get(m, P[i].model); if (!l) { sj_set(m, P[i].model, sj_new(SJ_ARR)); l = sj_get(m, P[i].model); } sj_push(l, sj_str(f));
    }
    if (!bad) { StB s = {0}; sj_write(&s, j, 0); StAsk a = *ask; a.spec = s.p; ok = wd_make_by(world_make, &a, got); free(s.p); if (ok && land) cw_file(ask->out); char *y = strstr(got->note, "\nyour models: "); if (ok && y) memcpy(y, "\nplaced once:  ", 14); }
    if (!keep) for (int i = 0; i < nt; i++) remove(tmp[i]);
    if (ok && shots > 0) { char base[1200]; const size_t l = strlen(ask->out); snprintf(base, sizeof base, "%.*s", (int)(l > 4 && !strcmp(ask->out + l - 4, ".glb") ? l - 4 : l), ask->out); const int k = se_shots(ask->out, base, shots); const size_t u = strlen(got->note); if (k) snprintf(got->note + u, sizeof got->note - u, "\npictures: %s-1.png%s", base, k > 1 ? " and the next numbers" : ""); }
    sj_free(j); free(tmp); return ok;
}
static const char CT_STERA_DESC[] =
    "Make an invented place of another age, as one .glb to walk in. The age is a parameter, era; medieval is the one that exists. realm is the whole place: castle with moat, drawbridge, towers, great hall and keep, a village with church, tavern, smithy, market, well and windmill, "
    "dirt roads, stone bridge, river, fields and woods. castle or village alone, or one building. Every building is furnished and open, with exact collision, lit by fires. The seed changes the layout.";
static const char CT_STERA_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"realm\", \"castle\", \"village\", \"cottage\", \"townhouse\", \"tavern\", \"smithy\", \"church\", \"windmill\", \"great_hall\", \"keep\"]}, \"era\": {\"type\": \"string\", \"enum\": [\"medieval\"]}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, "
    "\"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, 0, z] in metres; realm 200 to 420 (default 240)\"}, \"previews\": {\"type\": \"integer\", \"description\": \"Pictures to take, 0 to 6 (default 0)\"}, "
    "\"river\": {\"type\": \"boolean\"}, \"relief\": {\"type\": \"number\", \"description\": \"Height of the hills in metres\"}, \"vegetation\": {\"type\": \"number\", \"description\": \"0 to 1\"}, "
    "\"models\": {\"type\": \"object\", \"description\": \"Your .glb files by kind: tree pine shrub rock tuft wheat\"}, \"textures\": {\"type\": \"object\", \"description\": \"Your photo textures by surface, a folder with diff, nor and rough: castle_wall daub thatch clay_roof slate_roof beam old_planks street grass soil ...\"}, \"max_tris\": {\"type\": \"integer\"}, \"seed\": {\"type\": \"integer\"}";
STT_TOOL(ct_stera, { stt_part(js, end, out, cap, ERA_KINDS, "realm", NULL, "StudioEra(kind=\"realm\", era=\"medieval\", size=[240,0,240], previews=3, out=\"parts/realm.glb\")"); })
