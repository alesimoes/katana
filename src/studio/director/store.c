/* ---------- studio/director/store.c: o projeto em disco ----------
 * <projeto>/design/project.json e um arquivo por coisa: design/places/centro.json, design/missions/a_carta.json... Um nome (id) vale para o
 * projeto inteiro: assim `to: "maria"` nunca e ambiguo. Gravar e sempre mesclar: so o que muda precisa ser dito, e null apaga a chave. */
enum { DR_PLACE, DR_CHAR, DR_CAR, DR_ITEM, DR_CHAP, DR_MISS, DR_NTYPE };
#define DR_ROLES "player|friend|enemy|civil"
#define DR_ITEMS "object|key|weapon|heal"
#define DR_SKY "clear|cloudy|rain|fog"
/* campos: s texto, f arquivo, n numero, b sim ou nao, l lista de nomes, p posicao, o objeto, e=a|b opcoes. open: chaves a mais vao para a ferramenta que faz o recurso */
static const struct { const char *name, *dir; int open; const char *fields; } DR_TYPES[DR_NTYPE] = {
    {"place", "places", 1, "name:s kind:s real:s look:s model:f in:s at:p spots:o fivem_at:o text:s"},
    {"character", "characters", 0, "name:s role:e=" DR_ROLES " look:s model:f place:s at:p count:n health:n damage:n style:e=boxing|kick|capoeira|mix weapon:s mood:s ped:s text:s"},
    {"vehicle", "vehicles", 1, "name:s look:s model:f place:s at:p gta:s text:s"},
    {"item", "items", 0, "name:s kind:e=" DR_ITEMS " look:s model:f place:s at:p damage:n amount:n gta:s text:s"},
    {"chapter", "chapters", 0, "title:s order:n when:s text:s hour:n weather:e=" DR_SKY},
    {"mission", "missions", 0, "title:s chapter:s order:n text:s giver:s place:s at:p after:l any:b if:l steps:a say:a seconds:n money:n gives:l hour:n weather:e=" DR_SKY},
};
typedef struct { char dir[2100]; StJ *root, *t[DR_NTYPE]; StB msg; int nerr, nwarn; char bad[600]; } DrProj;      /* t[i]: objeto id -> definicao, na ordem da historia */

__attribute__((format(printf, 2, 3))) static void dr_say(StB *b, const char *f, ...) {      /* como sb_f, sem limite de tamanho */
    va_list a, c; va_start(a, f); va_copy(c, a); const int n = vsnprintf(NULL, 0, f, a); va_end(a); char *t = n < 0 ? NULL : malloc((size_t)n + 1); if (!t) abort();
    vsnprintf(t, (size_t)n + 1, f, c); va_end(c); sb_add(b, t, (size_t)n); free(t);
}
#define DR_ERR(P, ...) ((P)->nerr++, sb_s(&(P)->msg, "error: "), dr_say(&(P)->msg, __VA_ARGS__), sb_s(&(P)->msg, "\n"))
#define DR_WARN(P, ...) ((P)->nwarn++, sb_s(&(P)->msg, "warning: "), dr_say(&(P)->msg, __VA_ARGS__), sb_s(&(P)->msg, "\n"))

static int dr_type(const char *w) { for (int i = 0; i < DR_NTYPE; i++) if (!strcasecmp(w, DR_TYPES[i].name) || !strcasecmp(w, DR_TYPES[i].dir)) return i; return -1; }
static int dr_word(const char *list, const char *w) { char a[600], b[80]; snprintf(a, sizeof a, "|%s|", list); snprintf(b, sizeof b, "|%.70s|", w); return *w && !strchr(w, '|') && strstr(a, b) != NULL; }
/* "Joao da Silva" (com ou sem acento) -> joao_da_silva */
static void dr_slug(const char *s, char *o, size_t cap) {
    static const char L[] = "aaaaaaaceeeeiiiidnooooo_ouuuuy__aaaaaaaceeeeiiiidnooooo_ouuuuy_y"; size_t n = 0;
    for (const unsigned char *c = (const unsigned char *)s; *c && n + 1 < cap && n < 40; c++) {
        char k = '_'; if (*c == 0xC3 && c[1] >= 0x80 && c[1] < 0xC0) k = L[*++c - 0x80]; else if (*c >= 0x80) { while ((c[1] & 0xC0) == 0x80) c++; } else if (isalnum(*c)) k = (char)tolower(*c);
        if (k != '_' || (n && o[n - 1] != '_')) o[n++] = k;
    }
    while (n && o[n - 1] == '_') n--;
    o[n] = 0;
}
static const char *dr_label(const StJ *t, const char *id) { const char *s = sj_s(t, "name", NULL); if (!s) s = sj_s(t, "title", NULL); return s && *s ? s : id; }
/* acha uma coisa pelo id ou pelo nome escrito; *type recebe o tipo. want: mascara de tipos aceitos, 0 = qualquer */
static StJ *dr_find(const DrProj *p, const char *w, unsigned want, int *type) {
    char s[48]; dr_slug(w, s, sizeof s); if (!s[0]) return NULL;
    for (int byname = 0; byname < 2; byname++) for (int i = 0; i < DR_NTYPE; i++) if (!want || (want >> i & 1)) for (StJ *c = p->t[i]->kid; c; c = c->next) {
        char n[48]; if (byname) dr_slug(dr_label(c, ""), n, sizeof n); else snprintf(n, sizeof n, "%s", c->k); if (!strcmp(n, s)) { if (type) *type = i; return c; } }
    return NULL;
}
static int dr_dist(const char *a, const char *b) {      /* distancia de edicao, para sugerir o nome mais parecido */
    int r[64]; const int n = (int)strlen(b); if (n > 60) return 99; for (int j = 0; j <= n; j++) r[j] = j;
    for (int i = 1; *a; a++, i++) { int d = r[0]; r[0] = i; for (int j = 1; j <= n; j++) { const int k = r[j], c = d + (*a != b[j - 1]); d = k; r[j] = c < k + 1 ? c : k + 1; if (r[j - 1] + 1 < r[j]) r[j] = r[j - 1] + 1; } }
    return r[n];
}
static const char *dr_ids(const DrProj *p, unsigned want, const char *near_) {      /* "did you mean x" ou a lista do que existe */
    static char o[700]; const char *best = NULL; int bd = 4; size_t n = 0; o[0] = 0; char s[48]; dr_slug(near_, s, sizeof s);
    for (int i = 0; i < DR_NTYPE; i++) if (want >> i & 1) for (const StJ *c = p->t[i]->kid; c; c = c->next) { const int d = dr_dist(s, c->k); if (d < bd) { bd = d; best = c->k; } }
    if (best) { snprintf(o, sizeof o, "did you mean \"%s\"?", best); return o; }
    for (int i = 0; i < DR_NTYPE; i++) if (want >> i & 1) for (const StJ *c = p->t[i]->kid; c && n < sizeof o - 60; c = c->next) n += (size_t)snprintf(o + n, sizeof o - n, "%s%s", n ? ", " : "there are: ", c->k);
    return n ? o : "there is none yet";
}

static const char *dr_create(unsigned want, const char *name) {      /* a chamada que cria o que falta */
    static char o[200]; int t = 0; while (t < DR_NTYPE - 1 && !(want >> t & 1)) t++;
    if (t == DR_MISS) snprintf(o, sizeof o, "GameMission(title=\"%.60s\", steps=[...])", name); else if (t == DR_CHAP) snprintf(o, sizeof o, "GameChapter(title=\"%.60s\")", name);
    else snprintf(o, sizeof o, "GameThing(type=\"%s\", name=\"%.60s\")", DR_TYPES[t].name, name);
    return o;
}

/* ---- ler e gravar ---- */
static const char *dr_path(const DrProj *p, const char *f) { return stu_path(p->dir, f); }
static const char *dr_def(const DrProj *p, int type, const char *id) { char f[200]; snprintf(f, sizeof f, "design/%s/%s.json", DR_TYPES[type].dir, id); return dr_path(p, f); }
static StJ *dr_readj(const char *path, char *er, size_t cap) { size_t n; char *t = stu_slurp(path, &n); if (!t) { snprintf(er, cap, "cannot be read"); return NULL; } StJ *j = sj_parse(t, n, er, cap); free(t); if (j && j->t != SJ_OBJ) { sj_free(j); j = NULL; snprintf(er, cap, "is not a JSON object"); } return j; }
static int dr_savej(const char *path, const StJ *j) { StB b = {0}; sj_write(&b, j, 0); sb_s(&b, "\n"); const int ok = stu_save(path, b.p, b.n); free(b.p); return ok; }
static int dr_cmp(const void *a, const void *b) { const StJ *x = *(StJ *const *)a, *y = *(StJ *const *)b; const double p = sj_d(x, "order", 1e6), q = sj_d(y, "order", 1e6); return p < q ? -1 : p > q ? 1 : strcmp(x->k, y->k); }
static void dr_sort(StJ *o, int (*cmp)(const void *, const void *)) {
    const long n = sj_len(o); if (n < 2) return; StJ **v = malloc((size_t)n * sizeof *v); if (!v) abort(); long i = 0; for (StJ *c = o->kid; c; c = c->next) v[i++] = c;
    qsort(v, (size_t)n, sizeof *v, cmp); o->kid = o->last = NULL; for (i = 0; i < n; i++) sj_push(o, v[i]); free(v);
}
static const DrProj *g_dr_sort;      /* qsort nao leva contexto */
static int dr_cmpm(const void *a, const void *b) {      /* missoes: pela ordem do capitulo, depois a propria */
    const StJ *x = *(StJ *const *)a, *y = *(StJ *const *)b; const double p = sj_d(sj_get(g_dr_sort->t[DR_CHAP], sj_s(x, "chapter", "")), "order", 1e6), q = sj_d(sj_get(g_dr_sort->t[DR_CHAP], sj_s(y, "chapter", "")), "order", 1e6);
    return p < q ? -1 : p > q ? 1 : dr_cmp(a, b);
}
static void dr_order(DrProj *p) { for (int i = 0; i < DR_NTYPE; i++) dr_sort(p->t[i], dr_cmp); g_dr_sort = p; dr_sort(p->t[DR_MISS], dr_cmpm); }
static void dr_close(DrProj *p) { sj_free(p->root); for (int i = 0; i < DR_NTYPE; i++) sj_free(p->t[i]); free(p->msg.p); memset(p, 0, sizeof *p); }
/* um grupo (count > 1) nao anda todo com o mesmo corpo: ate DR_LOOKS pessoas parecidas no papel e na roupa, cada uma com altura, porte e rosto seus.
 * As outras (bandido_2, bandido_3) existem so na memoria, com "twin": nao ficam em design/, nao aparecem sozinhas no jogo e somem se count voltar a 1 */
#define DR_LOOKS 3
static int dr_group(const StJ *c) { const char *r = sj_s(c, "role", ""); const double n = sj_d(c, "count", 1); return (!strcmp(r, "civil") || !strcmp(r, "enemy")) && !sj_get(c, "model") && *sj_s(c, "look", "") && n > 1 ? n > DR_LOOKS ? DR_LOOKS : (int)n : 1; }
static void dr_twins(DrProj *p) {
    StJ *C = p->t[DR_CHAR], *end = C->last; for (StJ *c = C->kid; c; c = c->next) {
        const int n = dr_group(c); for (int k = 2; k <= n; k++) { char id[64]; snprintf(id, sizeof id, "%.56s_%d", c->k, k); if (sj_get(C, id)) continue; StJ *t = sj_new(SJ_OBJ); static const char *const K[] = {"name", "role", "look", "weapon", "style", "mood", "health", "damage", "ped"}; for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (sj_get(c, K[i])) sj_set(t, K[i], sj_copy(sj_get(c, K[i]))); sj_set(t, "twin", sj_str(c->k)); sj_set(C, id, t); }
        if (c == end) break; }
}
static int dr_open(DrProj *p, const char *dir) {      /* 0 = nao e um projeto, ou um arquivo esta estragado; p->bad diz o que e o que fazer */
    memset(p, 0, sizeof *p); sb_add(&p->msg, "", 0); char er[200] = ""; if (strlen(dir) > 2000) { snprintf(p->bad, sizeof p->bad, "the folder path is too long"); return 0; }
    snprintf(p->dir, sizeof p->dir, "%s", dir); for (size_t n = strlen(p->dir); n > 1 && p->dir[n - 1] == '/'; ) p->dir[--n] = 0;
    for (int i = 0; i < DR_NTYPE; i++) p->t[i] = sj_new(SJ_OBJ);
    if (access(dr_path(p, "design/project.json"), F_OK)) { snprintf(p->bad, sizeof p->bad, "%.300s is not a game project\nnext: GameProject(op=\"new\", folder=\"%.120s\", title=\"...\")", dir, dir); return 0; }
    if (!(p->root = dr_readj(dr_path(p, "design/project.json"), er, sizeof er))) { snprintf(p->bad, sizeof p->bad, "%.200s/design/project.json: %s\nnext: fix that file", dir, er); return 0; }
    for (int i = 0; i < DR_NTYPE; i++) {
        char f[100]; snprintf(f, sizeof f, "design/%s", DR_TYPES[i].dir); DIR *d = opendir(dr_path(p, f)); if (!d) continue;
        for (struct dirent *e; (e = readdir(d)) != NULL; ) {
            const size_t n = strlen(e->d_name); char id[64], s[48]; if (e->d_name[0] == '.' || n < 6 || n > 60 || strcmp(e->d_name + n - 5, ".json")) continue;
            snprintf(id, sizeof id, "%.*s", (int)n - 5, e->d_name); dr_slug(id, s, sizeof s); if (strcmp(s, id)) { snprintf(p->bad, sizeof p->bad, "%s/%s: the file name must have only a-z 0-9 _\nnext: rename it", f, e->d_name); closedir(d); return 0; }
            StJ *j = dr_readj(dr_def(p, i, id), er, sizeof er); if (!j) { snprintf(p->bad, sizeof p->bad, "%s/%s: %s\nnext: fix that file", f, e->d_name, er); closedir(d); return 0; }
            sj_set(p->t[i], id, j);
        }
        closedir(d);
    }
    dr_order(p); dr_twins(p); return 1;
}
/* sem pasta dita: a atual, se for um projeto, ou o unico projeto que houver dentro dela */
static int dr_folder(const char *said, char *o, size_t cap, char *why, size_t wc) {
    if (said && *said) { snprintf(o, cap, "%s", said); return 1; }
    if (!access("design/project.json", F_OK)) { snprintf(o, cap, "."); return 1; }
    DIR *d = opendir("."); int k = 0; size_t n = 0; char list[300] = "";
    if (d) { for (struct dirent *e; (e = readdir(d)) != NULL; ) { char f[400]; if (e->d_name[0] == '.' || snprintf(f, sizeof f, "%s/design/project.json", e->d_name) >= (int)sizeof f || access(f, F_OK)) continue; if (!k++) snprintf(o, cap, "%s", e->d_name); if (n < sizeof list - 1) n += (size_t)snprintf(list + n, sizeof list - n, " %s", e->d_name); } closedir(d); }
    if (k == 1) return 1;
    if (k) snprintf(why, wc, "there are %d game projects here:%s\nnext: give folder", k, list); else snprintf(why, wc, "folder is missing, and there is no game project here\nnext: GameProject(op=\"new\", folder=\"my-game\", title=\"...\")");
    return 0;
}

/* ---- receber uma coisa do modelo: tipos folgados na entrada, uma forma so no arquivo ---- */
static StJ *dr_list(const StJ *v) {      /* lista, texto "a, b" ou um nome so */
    StJ *o = sj_new(SJ_ARR); if (v->t == SJ_ARR) { for (const StJ *c = v->kid; c; c = c->next) if (c->t == SJ_STR && *c->s) sj_push(o, sj_str(c->s)); return o; }
    if (v->t != SJ_STR) return o; char *t = sj_dup(v->s), *sv = NULL; const char *none = "none";
    for (char *w = strtok_r(t, ",;|", &sv); w; w = strtok_r(NULL, ",;|", &sv)) { while (*w == ' ') w++; size_t n = strlen(w); while (n && w[n - 1] == ' ') w[--n] = 0; if (*w && strcasecmp(w, none)) sj_push(o, sj_str(w)); }
    free(t); return o;
}
static StJ *dr_unwrap(const StJ *v) {      /* um objeto ou lista mandado como texto JSON */
    if (v->t == SJ_STR && (v->s[0] == '[' || v->s[0] == '{')) { char e[200]; StJ *j = sj_parse(v->s, strlen(v->s), e, sizeof e); if (j) return j; }
    return sj_copy(v);
}
/* falas: "maria: Voce veio." ou {"who","text"}; sai sempre {"who","text"}. Sem nome antes dos dois pontos, quem fala e o narrador */
static StJ *dr_lines(const DrProj *p, const StJ *v, char *er, size_t cap) {
    StJ *in = dr_unwrap(v), *o = sj_new(SJ_ARR); if (in->t != SJ_ARR) { StJ *w = sj_new(SJ_ARR); sj_push(w, in); in = w; }
    for (const StJ *c = in->kid; c && !*er; c = c->next) {
        char who[60] = ""; const char *text = NULL; int type = -1;
        if (c->t == SJ_OBJ) { snprintf(who, sizeof who, "%s", sj_s(c, "who", "")); text = sj_s(c, "text", NULL); }
        else if (c->t == SJ_STR) { const char *q = strstr(c->s, ":"); text = c->s; if (q && q - c->s < 40 && q > c->s && q[1] && (q[1] == ' ' || strchr(q, ' '))) { char w[60]; snprintf(w, sizeof w, "%.*s", (int)(q - c->s), c->s); int sp = 0; for (const char *k = w; *k; k++) sp += *k == ' ';
            if (dr_find(p, w, 1u << DR_CHAR, &type) || !strcasecmp(w, "narrator") || !strcasecmp(w, "player") || (!sp && islower((unsigned char)w[0]))) { snprintf(who, sizeof who, "%s", w); text = q + 1; while (*text == ' ') text++; } } }
        if (!text || !*text) { snprintf(er, cap, "a line of say needs text\nnext: say=[\"maria: You came.\", \"player: I did.\"]"); break; }
        StJ *l = sj_new(SJ_OBJ); const StJ *ch = *who ? dr_find(p, who, 1u << DR_CHAR, NULL) : NULL; char id[48]; dr_slug(who, id, sizeof id); sj_set(l, "who", sj_str(ch ? ch->k : *id ? id : "narrator")); sj_set(l, "text", sj_str(text)); sj_push(o, l);
    }
    sj_free(in); return o;
}
/* os objetivos de uma missao. what: de que tipo e o alvo; o primeiro nome de cada linha e o do arquivo, os outros sao aceitos na entrada */
#define DR_M(t) (1u << (t))
static const struct { const char *names, *key; unsigned what; int must; const char *help; } DR_STEPS[] = {
    {"go|goto|reach|arrive|walk|enter", "to", DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM), 1, "{\"do\":\"go\",\"to\":\"church\"}"},
    {"talk|speak|meet", "to", DR_M(DR_CHAR), 1, "{\"do\":\"talk\",\"to\":\"maria\",\"say\":[\"maria: You came.\"]}"},
    {"get|collect|pick|take|find|steal", "item", DR_M(DR_ITEM), 1, "{\"do\":\"get\",\"item\":\"letter\",\"at\":\"church\"}"},
    {"deliver|give|bring", "to", DR_M(DR_CHAR), 1, "{\"do\":\"deliver\",\"item\":\"letter\",\"to\":\"maria\"}"},
    {"drive|ride", "to", DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_ITEM) | DR_M(DR_CAR), 1, "{\"do\":\"drive\",\"vehicle\":\"truck\",\"to\":\"garage\"}"},
    {"defeat|kill|fight|beat", "who", DR_M(DR_CHAR), 1, "{\"do\":\"defeat\",\"who\":\"thug\",\"count\":3}"},
    {"escape|flee|run", "who", DR_M(DR_CHAR), 1, "{\"do\":\"escape\",\"who\":\"thug\"}"},
    {"survive|wait|defend", "who", DR_M(DR_CHAR), 0, "{\"do\":\"survive\",\"seconds\":40}"},
    {"choose|choice|decide", "ask", 0, 1, "{\"do\":\"choose\",\"ask\":\"Help her?\",\"options\":[{\"text\":\"Yes\",\"flag\":\"helped\"},{\"text\":\"No\",\"flag\":\"refused\"}]}"},
};
enum { DS_GO, DS_TALK, DS_GET, DS_DELIVER, DS_DRIVE, DS_DEFEAT, DS_ESCAPE, DS_SURVIVE, DS_CHOOSE, DS_N };
static int dr_step(const char *w) { for (int i = 0; i < DS_N; i++) if (dr_word(DR_STEPS[i].names, w)) return i; return -1; }
static const char *dr_stepname(int k) { static char o[DS_N][16]; snprintf(o[k], sizeof o[k], "%.*s", (int)strcspn(DR_STEPS[k].names, "|"), DR_STEPS[k].names); return o[k]; }
static StJ *dr_steps(const DrProj *p, const StJ *v, char *er, size_t cap) {
    StJ *in = dr_unwrap(v), *o = sj_new(SJ_ARR); int n = 0; if (in->t == SJ_OBJ) { StJ *w = sj_new(SJ_ARR); sj_push(w, in); in = w; }
    if (in->t != SJ_ARR) snprintf(er, cap, "steps must be a list of objects\nnext: steps=[%s, %s]", DR_STEPS[DS_GO].help, DR_STEPS[DS_TALK].help);
    for (const StJ *c = in->kid; c && !*er; c = c->next) {
        n++; const char *w = sj_s(c, "do", ""); const int k = c->t == SJ_OBJ ? dr_step(w) : -1;
        if (k < 0) { snprintf(er, cap, "step %d: do=\"%.30s\" does not exist\nnext: use go, talk, get, deliver, drive, defeat, escape, survive or choose, like %s", n, w, DR_STEPS[DS_GO].help); break; }
        StJ *s = sj_new(SJ_OBJ); sj_push(o, s); sj_set(s, "do", sj_str(dr_stepname(k)));
        static const char *const ALT[] = {"to", "who", "target", "place", "item", "character", "vehicle", "from", NULL}; const char *t = sj_s(c, DR_STEPS[k].key, NULL); const StJ *raw = sj_get(c, DR_STEPS[k].key);
        if (k != DS_CHOOSE && !raw) for (int a = 0; ALT[a] && !raw; a++) { if ((k == DS_DELIVER && !strcmp(ALT[a], "item")) || (k == DS_DRIVE && !strcmp(ALT[a], "vehicle"))) continue; raw = sj_get(c, ALT[a]); t = raw && raw->t == SJ_STR ? raw->s : NULL; }
        if (raw && raw->t == SJ_ARR && (k == DS_GO || k == DS_DRIVE)) sj_set(s, DR_STEPS[k].key, sj_copy(raw));
        else if (t && *t) { const StJ *f = DR_STEPS[k].what ? dr_find(p, t, DR_STEPS[k].what, NULL) : NULL; sj_set(s, DR_STEPS[k].key, sj_str(f ? f->k : t)); }
        else if (DR_STEPS[k].must) { snprintf(er, cap, "step %d (%s) needs %s\nnext: write it like %s", n, dr_stepname(k), DR_STEPS[k].key, DR_STEPS[k].help); break; }
        static const struct { const char *k; unsigned t; } R[] = {{"item", DR_M(DR_ITEM)}, {"vehicle", DR_M(DR_CAR)}};
        for (int r = 0; r < 2; r++) if ((k == DS_DELIVER && !r) || (k == DS_DRIVE && r)) { const char *q = sj_s(c, R[r].k, ""); if (!*q) { snprintf(er, cap, "step %d (%s) needs %s\nnext: write it like %s", n, dr_stepname(k), R[r].k, DR_STEPS[k].help); break; } const StJ *f = dr_find(p, q, R[r].t, NULL); sj_set(s, R[r].k, sj_str(f ? f->k : q)); }
        if (*er) break;
        const StJ *at = sj_get(c, "at"); if (at && (at->t == SJ_STR || at->t == SJ_ARR)) sj_set(s, "at", sj_copy(at));
        if (sj_s(c, "text", NULL)) sj_set(s, "text", sj_str(sj_s(c, "text", "")));
        static const char *const N[] = {"count", "seconds", "distance", NULL}; for (int i = 0; N[i]; i++) { const StJ *q = sj_get(c, N[i]); const double d = q ? q->t == SJ_NUM ? q->n : q->t == SJ_STR ? strtod(q->s, NULL) : 0 : 0; if (d > 0) sj_set(s, N[i], sj_num(d)); }
        if (sj_get(c, "say")) sj_set(s, "say", dr_lines(p, sj_get(c, "say"), er, cap));
        if (k == DS_CHOOSE && !*er) {
            const StJ *op = sj_get(c, "options"); StJ *l = sj_new(SJ_ARR); sj_set(s, "options", l);
            for (const StJ *q = op && op->t == SJ_ARR ? op->kid : NULL; q && !*er; q = q->next) { const char *tx = q->t == SJ_STR ? q->s : sj_s(q, "text", ""); char fl[48]; dr_slug(sj_s(q, "flag", tx), fl, sizeof fl); if (!*tx || !*fl) continue; StJ *e = sj_new(SJ_OBJ); sj_set(e, "text", sj_str(tx)); sj_set(e, "flag", sj_str(fl)); if (sj_get(q, "say")) sj_set(e, "say", dr_lines(p, sj_get(q, "say"), er, cap)); sj_push(l, e); }
            if (!*er && (sj_len(l) < 2 || sj_len(l) > 4)) snprintf(er, cap, "step %d (choose) needs 2 to 4 options\nnext: write it like %s", n, DR_STEPS[k].help);
        }
        for (const StJ *q = c->kid; q && !*er; q = q->next) if (!dr_word("do|to|who|target|place|item|character|vehicle|from|at|text|count|seconds|distance|say|ask|options", q->k)) snprintf(er, cap, "step %d: the key \"%.30s\" does not exist\nnext: a step has do, to, who, item, vehicle, at, text, count, seconds, say, ask, options; for example %s", n, q->k, DR_STEPS[k].help);
    }
    if (!*er && !n) snprintf(er, cap, "a mission needs at least one step\nnext: steps=[%s]", DR_STEPS[DS_GO].help);
    sj_free(in); return o;
}
/* confere um campo e devolve o valor na forma do arquivo; er preenchido = recusado */
static StJ *dr_field(const DrProj *p, const char *key, const char *fmt, const StJ *v, char *er, size_t cap) {
    char s[60]; if (v->t == SJ_NUM) snprintf(s, sizeof s, "%.10g", v->n); else s[0] = 0;
    switch (*fmt) {
        case 's': case 'f': if (v->t == SJ_STR) return sj_copy(v); if (v->t == SJ_NUM) return sj_str(s); snprintf(er, cap, "%s must be a text\nnext: %s=\"...\"", key, key); return NULL;
        case 'n': { double d = v->n; char *e; if (v->t == SJ_STR) { d = strtod(v->s, &e); if (e == v->s) { snprintf(er, cap, "%s must be a number, not \"%.40s\"\nnext: %s=10", key, v->s, key); return NULL; } } else if (v->t != SJ_NUM) { snprintf(er, cap, "%s must be a number\nnext: %s=10", key, key); return NULL; } if (d < 0 || d > 1e7) { snprintf(er, cap, "%s must be from 0 to 10000000\nnext: %s=10", key, key); return NULL; } return sj_num(d); }
        case 'b': return sj_bool(v->t == SJ_STR ? !strcasecmp(v->s, "true") || !strcasecmp(v->s, "yes") : v->n != 0);
        case 'l': return dr_list(v);
        case 'a': return !strcmp(key, "steps") ? dr_steps(p, v, er, cap) : dr_lines(p, v, er, cap);
        case 'o': return dr_unwrap(v);
        case 'p': { StJ *u = dr_unwrap(v); const long n = sj_len(u); int num = u->t == SJ_ARR && (n == 2 || n == 3); for (const StJ *c = u->t == SJ_ARR ? u->kid : NULL; c; c = c->next) num &= c->t == SJ_NUM; if (num || (u->t == SJ_STR && *u->s)) return u; sj_free(u); snprintf(er, cap, "%s must be a name (of a place, a spot, a person) or [x, z] in metres\nnext: leave %s out and a good point is chosen", key, key); return NULL; }
        default: if (v->t == SJ_STR && dr_word(fmt + 2, v->s)) return sj_copy(v); { char l[200]; snprintf(l, sizeof l, "%s", fmt + 2); for (char *c = l; *c; c++) if (*c == '|') *c = ' '; snprintf(er, cap, "%s=\"%.40s\" does not exist\nnext: use one of: %s", key, v->t == SJ_STR ? v->s : "?", l); } return NULL;
    }
}
static const char *dr_fmt(int type, const char *key) {      /* formato do campo, ou NULL */
    static char o[200]; const char *f = DR_TYPES[type].fields; const size_t n = strlen(key);
    while (*f) { const size_t l = strcspn(f, " "); if (l > n && !strncmp(f, key, n) && f[n] == ':') { snprintf(o, sizeof o, "%.*s", (int)(l - n - 1), f + n + 1); return o; } f += l; while (*f == ' ') f++; }
    return NULL;
}
static void dr_keys(int type, char *o, size_t cap) { size_t n = 0; for (const char *f = DR_TYPES[type].fields; *f && n + 2 < cap; ) { const size_t k = strcspn(f, ":"), l = strcspn(f, " "); n += (size_t)snprintf(o + n, cap - n, "%s%.*s", n ? ", " : "", (int)k, f); f += l; while (*f == ' ') f++; } }
