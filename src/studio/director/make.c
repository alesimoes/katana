/* ---------- studio/director/make.c: os recursos do projeto, pelas ferramentas que ja existem ----------
 * Cada coisa guarda o seu em assets/<id>/<id>.glb. O pedido que o gerou fica ao lado (request.json): igual, nada e refeito; mudou, refaz.
 * Lugar: qualquer tipo que uma parte ligada anuncie em "studio.part" (cidade, casa, e o que vier de fora, como um mapa real); pessoa:
 * `studio generate person`; veiculo: `studio vehicle`; o que o dono ja tem (model): `studio import`. O que ninguem faz fica pendente, dito. */
#ifndef DR_SELF
static int dr_self(char *o, size_t cap) { const ssize_t n = readlink("/proc/self/exe", o, cap - 1); if (n <= 0) return 0; o[n] = 0; return 1; }
#define DR_SELF(o, n) dr_self(o, n)
#endif
static const char *g_dr_log;      /* andamento de `continue`: cada linha do que roda vai para la na hora */
static char *dr_capture(const char *cmd, int *rc) {
    FILE *f = popen(cmd, "r"); StB b = {0}; char l[2000]; sb_add(&b, "", 0); *rc = -1; if (!f) return b.p;
    while (fgets(l, sizeof l, f)) { if (b.n < 200000) sb_s(&b, l); FILE *g = fopen(g_dr_log, "a"); if (g) { fputs(l, g); fclose(g); } }
    *rc = pclose(f); return b.p;
}
enum { DA_NONE, DA_OLD, DA_READY };      /* sem recurso; feito com um pedido que ja mudou; pronto */
static int dr_run(const char *const *a, char **out) {      /* roda `katana a[0] a[1] ...`; 1 = codigo 0 */
    char self[1100]; StB c = {0}; int rc = -1, bad = !DR_SELF(self, sizeof self); size_t n = 0; *out = NULL;
    for (int i = -1; !bad && (i < 0 || a[i]); i++) { const char *w = i < 0 ? self : a[i]; const size_t q = strlen(w) * 4 + 8; char *s = dr_new(q, 1); if (!shq(w, s, q)) bad = 1; dr_say(&c, "%s%s", i < 0 ? "" : " ", s); free(s); }
    if (!bad) { sb_s(&c, " 2>&1 </dev/null"); *out = g_dr_log ? dr_capture(c.p, &rc) : run_capture(c.p, 200000, &rc, &n); }
    free(c.p); return !bad && *out && rc == 0;
}
static void dr_tail(const char *s, const char *tag, char *o, size_t cap) {      /* a linha que comeca com tag; sem ela, a ultima */
    const char *p = NULL; const size_t l = strlen(tag); for (const char *q = s ? s : ""; *q; ) { if (!strncmp(q, tag, l)) { p = q; break; } q += strcspn(q, "\n"); if (*q) q++; }
    if (!p && s) { const char *e = s + strlen(s); while (e > s && e[-1] == '\n') e--; for (p = e; p > s && p[-1] != '\n'; ) p--; } snprintf(o, cap, "%.*s", p ? (int)strcspn(p, "\n") : 0, p ? p : "");
}
static const char *dr_glb(const DrProj *p, const char *id) { char f[200]; snprintf(f, sizeof f, "assets/%s/%s.glb", id, id); return dr_path(p, f); }
static const char *dr_req(const DrProj *p, const char *id) { char f[200]; snprintf(f, sizeof f, "assets/%s/request.json", id); return dr_path(p, f); }
static int dr_has(const char *low, const char *words) {      /* uma das palavras aparece no texto? */
    for (const char *w = words; *w; ) { const size_t n = strcspn(w, "|"); for (const char *q = low; *q; q++) if (!strncmp(q, w, n) && (q == low || !isalnum((unsigned char)q[-1]))) return 1; w += n; if (*w) w++; } return 0;
}
static void dr_low(const char *s, char *o, size_t cap) { static const char L[] = "aaaaaaaceeeeiiiidnooooo ouuuuy  aaaaaaaceeeeiiiidnooooo ouuuuy y"; size_t n = 0; for (const unsigned char *c = (const unsigned char *)s; *c && n + 1 < cap; c++) { if (*c == 0xC3 && c[1] >= 0x80 && c[1] < 0xC0) o[n++] = L[*++c - 0x80]; else o[n++] = (char)tolower(*c); } o[n] = 0; }
/* "picape preta com chamas" -> body, color, decal; o que o pedido ja diz por chave nao muda */
static void dr_carlook(StJ *q, const char *look) {
    static const char *const B[][2] = {{"wedge", "wedge|angular|cyber|futur|flat steel"}, {"pickup", "pickup|picape|caminhonete|truck"}, {"sport", "sport|esportiv|coupe|cupe|race|corrida"}, {"hatch", "hatch|compact|popular"}, {"sedan", "sedan|seda|saloon"}},
        *const D[][2] = {{"flames", "flame|chama|labareda|fogo"}, {"stripes", "stripe|listra|faixa"}, {"two_tone", "two tone|two-tone|two_tone|duas cores|bicolor"}}, *const F[][2] = {{"matte", "matte|fosc"}, {"pearl", "pearl|perol"}, {"satin", "satin|acetinad"}, {"gloss", "gloss|brilhant"}},
        *const C[][2] = {{"dark red", "dark red|vinho|bordo"}, {"dark blue", "dark blue|navy|azul escur|azul marinho"}, {"dark green", "dark green|verde escur"}, {"black", "black|pret"}, {"white", "white|branc"}, {"silver", "silver|prat"}, {"graphite", "graphite|grafite|chumbo"}, {"gray", "gray|grey|cinza"}, {"red", "red|vermelh"}, {"orange", "orange|laranja"}, {"yellow", "yellow|amarel"}, {"green", "green|verde"}, {"blue", "blue|azul"}, {"purple", "purple|rox"}, {"pink", "pink|rosa"}, {"brown", "brown|marrom"}, {"beige", "beige|bege"}, {"gold", "gold|dourad"}, {"bronze", "bronze"}};
    char low[600]; dr_low(look, low, sizeof low); const struct { const char *k; const char *const (*w)[2]; size_t n; } T[] = {{"body", B, 5}, {"decal", D, 3}, {"finish", F, 4}, {"color", C, sizeof C / sizeof *C}};
    for (size_t t = 0; t < 4; t++) if (!sj_get(q, T[t].k)) for (size_t i = 0; i < T[t].n; i++) if (dr_has(low, T[t].w[i][1])) { sj_set(q, T[t].k, sj_str(T[t].w[i][0])); break; }
}
static const char *dr_placekind(const StJ *t) {      /* o tipo pedido, ou o que as palavras dizem */
    if (sj_get(t, "real")) return "real"; const char *k = sj_s(t, "kind", ""); if (*k) return k; char low[600]; dr_low(sj_s(t, "look", dr_label(t, t->k)), low, sizeof low);
    static const char *const W[][2] = {{"realm", "medieval|idade media|middle ages|reino|kingdom|realm|feudal"}, {"castle", "castle|castelo|fortaleza"}, {"village", "aldeia|vilarejo|hamlet"}, {"tavern", "tavern|estalagem"}, {"smithy", "smithy|blacksmith|ferraria|forja"}, {"church", "church|igreja|capela|chapel"}, {"windmill", "windmill|moinho"}, {"hillside", "hillside|favela|morro|slum|comunidade"}, {"farm", "farm|fazenda|sitio|roca|chacara"}, {"landscape", "landscape|forest|floresta|mountain|montanha|desert|deserto|mata|campo"}, {"apartments", "apartment|apartamento|predio|edificio"}, {"shop", "shop|store|loja|mercado|bar|padaria|oficina|garage"}, {"barn", "barn|celeiro|galpao"}, {"house", "house|home|casa|mansion|mansao"}};
    for (size_t i = 0; i < sizeof W / sizeof *W; i++) if (dr_has(low, W[i][1])) return W[i][0]; return "city";
}
/* um veiculo que e um cavalo: feito pelo modulo de cavalos, com andamentos; no jogo monta-se nele */
static int dr_horse(const StJ *t) {
    if (!strcmp(sj_s(t, "kind", ""), "horse")) return 1; char low[700], q[720]; snprintf(q, sizeof q, "%.90s %.600s", dr_label(t, t->k), sj_s(t, "look", "")); dr_low(q, low, sizeof low); size_t n = 0; q[n++] = ' '; for (const char *s = low; *s && n + 2 < sizeof q; s++) q[n++] = isalnum((unsigned char)*s) || (unsigned char)*s > 127 ? *s : ' '; q[n++] = ' '; q[n] = 0;
    static const char *const W[] = {" cavalo ", " egua ", " ponei ", " garanhao ", " corcel ", " alazao ", " horse ", " pony ", " mare ", " stallion ", " steed "}; if (strstr(q, "cavalo de pau") || strstr(q, "cavalo vapor") || strstr(q, "horse power") || strstr(q, " carro ") || strstr(q, " car ") || strstr(q, "carroca") || strstr(q, "carriage")) return 0; for (size_t i = 0; i < sizeof W / sizeof *W; i++) if (strstr(q, W[i])) return 1; return 0;
}
/* o pedido completo de uma coisa: tudo o que muda o recurso, e nada mais (posicao e papel na historia nao o refazem) */
static StJ *dr_request(int type, const StJ *t) {
    StJ *q = sj_new(SJ_OBJ); const char *look = sj_s(t, "look", ""); sj_set(q, "name", sj_str(t->k)); if (sj_get(t, "model")) sj_set(q, "model", sj_copy(sj_get(t, "model")));
    if (type == DR_CHAR) { sj_set(q, "description", sj_str(look)); if (sj_get(t, "twin")) { sj_set(q, "crowd", sj_num(1)); sj_set(q, "role", sj_str("medium")); } }
    else if (type == DR_ITEM) { if (*look) sj_set(q, "description", sj_str(look)); }
    else { for (const StJ *c = t->kid; c; c = c->next) if (!dr_fmt(type, c->k)) sj_set(q, c->k, sj_copy(c)); if (type == DR_CAR && dr_horse(t)) { StB b = {0}; dr_say(&b, "%s, %s", dr_label(t, t->k), look); sj_set(q, "kind", sj_str("horse")); sj_set(q, "request", sj_str(b.p)); free(b.p); } else if (type == DR_CAR) dr_carlook(q, look); else { sj_set(q, "kind", sj_str(dr_placekind(t))); sj_set(q, "title", sj_str(dr_label(t, t->k))); if (*look) sj_set(q, "description", sj_str(look)); if (sj_get(t, "real")) sj_set(q, "place", sj_copy(sj_get(t, "real"))); if (!sj_get(q, "seed")) sj_set(q, "seed", sj_num((double)(stu_hash(t->k, strlen(t->k)) % 9000 + 1))); } }
    return q;
}
static int dr_state(const DrProj *p, int type, const StJ *t) {
    if (access(dr_glb(p, t->k), R_OK)) return DA_NONE; char *old = stu_slurp(dr_req(p, t->k), NULL); if (!old) return DA_READY;      /* arquivo posto a mao: vale */
    StJ *q = dr_request(type, t); StB b = {0}; sj_write(&b, q, 0); const int same = !strncmp(old, b.p, b.n); free(old); free(b.p); sj_free(q); return same ? DA_READY : DA_OLD;
}
static int dr_fresh(const char *made, const char *from) { struct stat a, b; return !stat(made, &a) && !stat(from, &b) && a.st_mtime >= b.st_mtime; }
static int dr_copy(const char *from, const char *to) { size_t n; struct stat a, b; if (!stat(from, &a) && !stat(to, &b) && a.st_size == b.st_size && b.st_mtime >= a.st_mtime) return 1; char *t = stu_slurp(from, &n); const int ok = t && stu_save(to, t, n); free(t); return ok; }
static int dr_bring(const DrProj *p, int type, const StJ *t, const char *model, char *note, size_t cap) {      /* o modelo do dono */
    struct stat st; char from[4500], to[4500], *o = NULL; snprintf(from, sizeof from, "%.4400s", model); if (stat(from, &st) && *model != '/') snprintf(from, sizeof from, "%s", dr_path(p, model));
    if (stat(from, &st)) { snprintf(note, cap, "cannot read the model %.200s. Give an existing file in model", model); return 0; }
    const size_t l = strlen(from); const int glb = l > 4 && !strcasecmp(from + l - 4, ".glb"); int whole = type == DR_PLACE || type == DR_ITEM; snprintf(to, sizeof to, "%s", dr_glb(p, t->k));
    if (glb) for (int i = -1; i < 5; i++) { char a[4600], b[4600]; if (i < 0) { snprintf(a, sizeof a, "%.*s_col.glb", (int)l - 4, from); snprintf(b, sizeof b, "%.*s_col.glb", (int)strlen(to) - 4, to); } else { if (!i || !stu_far(from, i, a, sizeof a)) snprintf(a, sizeof a, "%.*s_lod%d.glb", (int)l - 4, from, i); snprintf(b, sizeof b, "%.*s_lod%d.glb", (int)strlen(to) - 4, to, i); } if (!access(a, R_OK)) { dr_copy(a, b); whole = 1; } }
    if (glb && !whole) { DrGlb g; char e[300]; if (dg_open(&g, from, e, sizeof e)) { const StJ *an = sj_get(g.j, "animations"); for (const StJ *c = an ? an->kid : NULL; c; c = c->next) whole |= strstr(sj_s(c, "name", ""), "walk") != NULL; dg_close(&g); } }
    if (glb && whole) { snprintf(note, cap, "your model, copied"); return dr_copy(from, to); }
    char dir[4500]; snprintf(dir, sizeof dir, "%s", to); *strrchr(dir, '/') = 0; const char *const a[] = {"studio", "import", type == DR_CHAR ? "person" : type == DR_CAR ? "vehicle" : "model", from, "-o", dir, "--name", t->k, NULL};
    if (dr_run(a, &o) && !access(to, R_OK)) { snprintf(note, cap, "your model, imported"); free(o); return 1; } char why[200]; dr_tail(o, "error", why, sizeof why); free(o);
    if (glb && dr_copy(from, to)) { snprintf(note, cap, "your model, copied as it is (the import said: %.150s)", why); return 1; } snprintf(note, cap, "%.190s", why); return 0;
}
static int dr_has_city(void) { for (int i = 0; stu_part_at(i); i++) if (stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "city")) return 1; return 0; }
static int dr_isera(const StJ *t) { return !sj_get(t, "real") && dr_word("realm|castle|village|cottage|townhouse|tavern|smithy|church|windmill|great_hall|keep", dr_placekind(t)); }      /* lugar de outra epoca (modulo studio_era) */
/* a pessoa que se move e luta (modulo de movimento, se estiver ligado): assets/<id>/<id>-live.glb, refeita so quando o pedido ou o modelo muda.
 * As armas que o jogador pode achar vao no pedido dele. 1 = ha uma pessoa viva; 0 = fica o modelo sem golpes, e *note diz por que */
static int dr_has_horse(void) { for (int i = 0; stu_part_at(i); i++) if (stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "horse")) return 1; return 0; }
static int dr_has_life(void) { for (int i = 0; stu_part_at(i); i++) if (stu_part_at(i)->verb && !strcmp(stu_part_at(i)->verb, "life")) return 1; return 0; }
static const char *dr_livefile(const DrProj *p, const char *id) { char f[200]; snprintf(f, sizeof f, "assets/%s/%s-live.glb", id, id); return dr_path(p, f); }
static int dr_live(DrProj *p, const StJ *c, char *note, size_t cap) {
    char from[4500], to[4500], rq[4600], at[4700], *o = NULL; note[0] = 0; snprintf(from, sizeof from, "%s", dr_glb(p, c->k)); snprintf(to, sizeof to, "%s", dr_livefile(p, c->k)); if (!dr_has_life() || access(from, R_OK)) return 0;
    const char *role = sj_s(c, "role", "friend"), *w = sj_s(c, "weapon", ""), *look = sj_s(c, "look", ""); const int fights = !strcmp(role, "player") || !strcmp(role, "enemy"); StJ *q = sj_new(SJ_OBJ); sj_set(q, "file", sj_str(from)); sj_set(q, "out", sj_str(to)); if (*look) sj_set(q, "request", sj_str(look));
    if (*w) sj_set(q, "weapon", sj_str(w)); if (*sj_s(c, "style", "")) sj_set(q, "style", sj_str(sj_s(c, "style", ""))); if (*sj_s(c, "mood", "")) sj_set(q, "mood", sj_str(sj_s(c, "mood", "")));
    if (!strcmp(role, "player")) { StJ *k = sj_new(SJ_OBJ); for (const StJ *i = p->t[DR_ITEM]->kid; i; i = i->next) if (!strcmp(sj_s(i, "kind", ""), "weapon")) { StB s = {0}; dr_say(&s, "%s, %s", dr_label(i, i->k), sj_s(i, "look", "")); sj_set(k, i->k, sj_str(s.p)); free(s.p); } sj_set(q, "carry", k);
        if (dr_has_horse()) { StJ *l = sj_new(SJ_ARR); for (const StJ *h = p->t[DR_CAR]->kid; h; h = h->next) if (dr_horse(h) && !access(dr_glb(p, h->k), R_OK)) sj_push(l, dr_request(DR_CAR, h)); if (sj_len(l)) sj_set(q, "horses", l); else sj_free(l); } }      /* quem joga monta: os movimentos dele em cada cavalo do projeto */
    if (!fights && !*w) sj_set(q, "moves", sj_str("idle, talk, walk, run, jump, fall, land, hit_head, hit_body, knockdown, get_up, die, die_back, die_head, scared, surrender, sit_down, sit, stand_up, push_back, hit_by_car_front, hit_by_car_side, hit_by_car_back"));
    char gr[4500]; { char f[200]; snprintf(f, sizeof f, "assets/%s/%s.kgroom", c->k, c->k); snprintf(gr, sizeof gr, "%s", dr_path(p, f)); } const int hair = !access(gr, R_OK); if (hair) sj_set(q, "hair", sj_num(1));
    snprintf(rq, sizeof rq, "%.4400s/life.json", dr_path(p, "assets")); { char f[200]; snprintf(f, sizeof f, "assets/%s/life.json", c->k); snprintf(rq, sizeof rq, "%s", dr_path(p, f)); }
    char *old = stu_slurp(rq, NULL); StB b = {0}; sj_write(&b, q, 0); struct stat a, l; const int same = old && !strncmp(old, b.p, b.n) && !stat(from, &a) && !stat(to, &l) && l.st_mtime >= a.st_mtime; free(old); free(b.p); if (same) { sj_free(q); return 1; }
    remove(to); int ok = dr_savej(rq, q); sj_free(q); snprintf(at, sizeof at, "@%s", rq); const char *const v[] = {"studio", "life", at, NULL}; ok = ok && dr_run(v, &o) && !access(to, R_OK); if (!ok) { remove(rq); dr_tail(o, "error", note, cap); } else if (o && strstr(o, "weapon model missing")) dr_tail(o, "weapon model missing", note, cap); free(o);
    if (ok && hair) { const char *const h[] = {"studio", "draw", "--glb", from, "--groom", gr, "--bake", to, NULL}; o = NULL; if (!dr_run(h, &o)) dr_tail(o, "error", note, cap); free(o); }      /* o jogo nao le .kgroom: os fios entram no modelo */
    int nth = 0; if (ok && !strcmp(role, "player") && dr_has_horse()) for (const StJ *h = p->t[DR_CAR]->kid; h; h = h->next) if (dr_horse(h) && !access(dr_glb(p, h->k), R_OK)) {      /* o primeiro cavalo sem sobrenome nos movimentos; os outros com @nome */
        StJ *r = dr_request(DR_CAR, h); char rf[4600], as[80] = ""; if (nth++) snprintf(as, sizeof as, "@%.70s", h->k); sj_set(r, "rider", sj_str(to)); sj_set(r, "out", sj_str(to)); sj_set(r, "only", sj_num(1)); sj_set(r, "as", sj_str(as)); snprintf(rf, sizeof rf, "%.4400s.ride.json", to); snprintf(at, sizeof at, "@%s", rf); const char *const v2[] = {"studio", "horse", at, NULL}; o = NULL; if (!dr_savej(rf, r) || !dr_run(v2, &o)) { dr_tail(o, "error", note, cap); remove(rq); } sj_free(r); free(o); remove(rf); }
    return ok;
}
static const char *dr_failfile(const DrProj *p, const char *id) { char f[200]; snprintf(f, sizeof f, "assets/%s/failed.json", id); return dr_path(p, f); }
static int dr_make1(DrProj *p, int type, const StJ *t, char *note, size_t cap) {      /* 1 = o recurso existe agora; 0 = falhou; -1 = nada aqui sabe fazer */
    const char *model = sj_s(t, "model", ""); StJ *q = dr_request(type, t); char dir[4500], to[4500], rq[4500], at[4600], *o = NULL; int ok = 0; snprintf(to, sizeof to, "%s", dr_glb(p, t->k)); snprintf(dir, sizeof dir, "%s", to); *strrchr(dir, '/') = 0; snprintf(rq, sizeof rq, "%.4400s/request.json", dir); mkdir_parents(to);
    if (*model) ok = dr_bring(p, type, t, model, note, cap);
    else if (type == DR_ITEM) { snprintf(note, cap, "an object needs a realistic file: give model=\"file.glb\" (StudioFinish prepares one made from a photo). Until then the game shows a point of light"); ok = -1; }
    else {
        const char *kind = type == DR_PLACE ? sj_s(q, "kind", "") : ""; const StMaker *m = type == DR_PLACE ? stu_maker(kind) : NULL;
        const int real = type == DR_PLACE && !strcmp(kind, "real"); if (real && !dr_has_city()) { snprintf(note, cap, "this katana has no maker of real cities: katana module on studio_city"); sj_free(q); return -1; }
        if (type == DR_PLACE && !real && (!m || m->test)) { size_t n = (size_t)snprintf(note, cap, "no part that is on makes the kind \"%.40s\". Kinds now:", kind); for (int i = 0; stu_part_at(i) && n < cap; i++) if (!stu_part_at(i)->test && strstr(stu_part_at(i)->kinds, "house")) n += (size_t)snprintf(note + n, cap - n, " %s", stu_part_at(i)->kinds); sj_free(q); return -1; }
        if (type == DR_CHAR && !*sj_s(q, "description", "")) { snprintf(note, cap, "say what this person looks like: look=\"a 40-year-old woman with short gray hair, in a blue dress\""); sj_free(q); return 0; }
        const int horse = type == DR_CAR && dr_horse(t); if (horse && !dr_has_horse()) { snprintf(note, cap, "this katana has no maker of horses: katana module on studio_horse"); sj_free(q); return -1; }
        char tmp[4500]; snprintf(tmp, sizeof tmp, "%.4400s/asking.json", dir); snprintf(at, sizeof at, "@%s", tmp); StJ *ask = sj_copy(q); if (real) { sj_set(ask, "cache", sj_str(dr_path(p, "work/map"))); if (!sj_get(ask, "previews")) sj_set(ask, "previews", sj_num(2)); } else if (type == DR_PLACE && dr_isera(t) && !sj_get(ask, "previews")) sj_set(ask, "previews", sj_num(2)); if (type == DR_CHAR && !sj_get(ask, "hold")) sj_set(ask, "hold", sj_bool(0));      /* as armas de quem luta vem com os movimentos; o que o texto poe num lugar do corpo fica */
        const int put = dr_savej(tmp, ask); sj_free(ask); if (!put) { snprintf(note, cap, "cannot write in %.200s", dir); sj_free(q); return 0; }
        char fresh[4600]; snprintf(fresh, sizeof fresh, "%s/new.glb", dir); remove(fresh);      /* um lugar so troca o antigo quando o novo esta inteiro */
        const char *const A[][6] = {{"studio", "city", "make", fresh, at, NULL}, {"studio", "part", kind, fresh, at, NULL}, {"studio", "generate", "person", dir, at, NULL}, {"studio", "vehicle", dir, at, NULL, NULL}, {"studio", "horse", at, "-o", to, NULL}}; const char *const *a = A[real ? 0 : type == DR_PLACE ? 1 : type == DR_CHAR ? 2 : horse ? 4 : 3];
        if (type != DR_PLACE) remove(to); ok = dr_run(a, &o) && (type == DR_PLACE ? !rename(fresh, to) : !access(to, R_OK)); if (!ok && !access(to, R_OK) && type == DR_CHAR) ok = 1;      /* a pessoa saiu; a conferencia dela apontou algo */
        if (ok && (real || (type == DR_PLACE && dr_isera(t)))) {      /* o que a cidade deixa ao lado: creditos, nomes e fotografias */
            static const char *const S[] = {"-credits.txt", "-places.json", "-1.png", "-2.png"}; for (int i = 0; i < 4; i++) { char a1[4700], b1[4700]; snprintf(a1, sizeof a1, "%s/new%s", dir, S[i]); snprintf(b1, sizeof b1, "%s/%s%s", dir, t->k, S[i]); if (!access(a1, F_OK)) rename(a1, b1); }
        }
        remove(tmp); dr_tail(o, ok ? real ? "\x01" : type == DR_PLACE ? "" : horse ? "horse:" : "studio" : "error", note, cap);      /* da cidade vale a ultima linha: as outras sao andamento */
        if (ok && type == DR_PLACE) { const char *q2 = o ? strstr(o, "plain test shapes") : NULL; const size_t n = strlen(note); if (q2 && n < cap) snprintf(note + n, cap - n, "; %.*s", (int)strcspn(q2, "\n"), q2); }
        for (const char *u = ok ? o : NULL; u && (u = strstr(u, "NOT DONE (tell the user): ")) != NULL; u += 26) { const size_t n = strlen(note); if (n + 40 < cap) snprintf(note + n, cap - n, "; NOT DONE: %.*s", (int)strcspn(u + 26, "\n"), u + 26); }      /* o que o pedido diz e nao saiu */
        if (!ok) { char nx[200]; dr_tail(o, "next:", nx, sizeof nx); const size_t n = strlen(note); if (!strncmp(nx, "next:", 5) && n < cap) snprintf(note + n, cap - n, " (%s)", nx + 6); if (strstr(note, "not available") || strstr(note, "install ")) ok = -1; }
        free(o);
    }
    if (ok > 0) { dr_savej(rq, q); remove(dr_failfile(p, t->k)); }
    sj_free(q); return ok;
}
