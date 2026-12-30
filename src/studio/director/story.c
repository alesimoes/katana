/* ---------- studio/director/story.c: a historia pode ser jogada ate o fim? ----------
 * Referencias que existem, dependencias sem ciclo e na ordem da linha do tempo, itens que alguem da antes de serem entregues, gente que ainda
 * esta viva, e toda missao alcancavel: a historia e percorrida com cada combinacao de escolhas (ate DR_PLAYS; acima disso, um sorteio delas). */
enum { DR_PLAYS = 4096 };
#define DR_ANY 0x3fu
static const StJ *dr_main(const DrProj *p) { const StJ *c = sj_get(p->t[DR_PLACE], sj_s(p->root, "place", "")); return c ? c : p->t[DR_PLACE]->kid; }
static const StJ *dr_player(const DrProj *p) { for (const StJ *c = p->t[DR_CHAR]->kid; c; c = c->next) if (!strcmp(sj_s(c, "role", ""), "player")) return c; return NULL; }
static int dr_index(const StJ *o, const char *k) { int i = 0; for (const StJ *c = o->kid; c; c = c->next, i++) if (!strcmp(c->k, k)) return i; return -1; }
static int dr_pt(const DrProj *p) { return !strncmp(sj_s(p->root, "language", "en"), "pt", 2); }

/* um nome usado em `at` ou `to`: uma coisa do projeto, ou um ponto com nome de algum lugar */
static int dr_isspot(const DrProj *p, const char *w, const char **place) {
    char s[48], n[48]; dr_slug(w, s, sizeof s);
    for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next) { const StJ *o = sj_get(c, "spots"); for (const StJ *q = o ? o->kid : NULL; q; q = q->next) { dr_slug(q->k ? q->k : "", n, sizeof n); if (!strcmp(n, s)) { if (place) *place = c->k; return 1; } } }
    return 0;
}
static int dr_isera(const StJ *t);
static int dr_mapspot(const DrProj *p, const char *w);      /* idem, nos nomes que vem no proprio mapa (ground.c) */
static void dr_ref(DrProj *p, const char *who, const char *key, const StJ *v, unsigned want) {
    if (!v || v->t != SJ_STR || dr_find(p, v->s, want, NULL)) return;
    if (want & (1u << DR_PLACE) && (dr_isspot(p, v->s, NULL) || dr_mapspot(p, v->s))) return;
    char kinds[100] = ""; size_t n = 0; for (int i = 0; i < DR_NTYPE; i++) if (want >> i & 1) n += (size_t)snprintf(kinds + n, sizeof kinds - n, "%s%s", n ? " or " : "", DR_TYPES[i].name);
    if (want & DR_M(DR_PLACE)) for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next) if (sj_get(c, "real") || dr_isera(c)) { char f[200]; snprintf(f, sizeof f, "assets/%s/%s.glb", c->k, c->k); if (access(dr_path(p, f), F_OK)) { DR_WARN(p, "%s: \"%s\" is not in the project; it will be looked for among the named points of %s once that place is made", who, v->s, c->k); return; } }
    DR_ERR(p, "%s: %s is \"%s\", and there is no %s with that name; %s Or create it: %s", who, key, v->s, kinds, dr_ids(p, want, v->s), dr_create(want & DR_M(DR_CHAR) ? DR_M(DR_CHAR) : want, v->s));
}

typedef struct { int n, *ord, *any, *nafter, **after, *nstep; const StJ **m; char *up; } DrStory;      /* up[i * n + j]: j vem sempre antes de i */
static void dr_story_free(DrStory *s) { for (int i = 0; i < s->n; i++) free(s->after[i]); free(s->ord); free(s->any); free(s->nafter); free(s->after); free(s->nstep); free(s->m); free(s->up); memset(s, 0, sizeof *s); }
static void *dr_new(size_t n, size_t k) { void *q = calloc(n + 1, k); if (!q) abort(); return q; }
static int dr_cycle(DrProj *p, DrStory *s, int i, int *mark, int *way, int d) {      /* 1 = achou e contou um ciclo */
    mark[i] = 1; way[d] = i;
    for (int k = 0; k < s->nafter[i]; k++) { const int j = s->after[i][k]; if (mark[j] == 2) continue;
        if (mark[j] == 1) { StB b = {0}; int a = d; while (way[a] != j) a--; for (; a <= d; a++) dr_say(&b, "%s waits for ", s->m[way[a]]->k); DR_ERR(p, "missions wait for each other in a circle: %s%s. Change `after` in one of them", b.p, s->m[j]->k); free(b.p); return 1; }
        if (dr_cycle(p, s, j, mark, way, d + 1)) return 1; }
    mark[i] = 2; return 0;
}
static int dr_story(DrProj *p, DrStory *s) {      /* monta o grafo; 0 = ha ciclo */
    memset(s, 0, sizeof *s); const int n = s->n = (int)sj_len(p->t[DR_MISS]); s->m = dr_new((size_t)n, sizeof *s->m); s->any = dr_new((size_t)n, sizeof(int)); s->nafter = dr_new((size_t)n, sizeof(int)); s->nstep = dr_new((size_t)n, sizeof(int)); s->ord = dr_new((size_t)n, sizeof(int)); s->after = dr_new((size_t)n, sizeof *s->after); s->up = dr_new((size_t)n * (size_t)n, 1);
    int i = 0; for (const StJ *c = p->t[DR_MISS]->kid; c; c = c->next, i++) { s->m[i] = c; s->any[i] = sj_d(c, "any", 0) != 0; s->nstep[i] = (int)sj_len(sj_get(c, "steps")); const StJ *a = sj_get(c, "after"); s->after[i] = dr_new((size_t)sj_len(a), sizeof(int)); for (const StJ *q = a ? a->kid : NULL; q; q = q->next) { const StJ *f = q->t == SJ_STR ? dr_find(p, q->s, DR_M(DR_MISS), NULL) : NULL; if (f) s->after[i][s->nafter[i]++] = dr_index(p->t[DR_MISS], f->k); } }
    int *mark = dr_new((size_t)n, sizeof(int)), *way = dr_new((size_t)n, sizeof(int)), bad = 0; for (i = 0; i < n && !bad; i++) if (!mark[i]) bad = dr_cycle(p, s, i, mark, way, 0);
    if (!bad) for (int done = 0, turn = 0; turn <= n && done < n; turn++) for (i = 0, done = 0; i < n; i++) {      /* antecessores certos: com `any`, so os comuns a todos os ramos */
        for (int j = 0; j < n; j++) { int k = 0, c = 0; for (int a = 0; a < s->nafter[i]; a++) { const int q = s->after[i][a]; c++; k += q == j || s->up[q * n + j]; } if (c && (s->any[i] ? k == c : k > 0) && !s->up[i * n + j]) { s->up[i * n + j] = 1; done = -n - 1; } } done++; }
    free(mark); free(way); return !bad;
}

/* ---- jogar a historia no papel ---- */
typedef struct { int m, step, n; } DrFork;      /* uma escolha: missao, passo, quantas opcoes */
static int dr_hasflag(const DrProj *p, const DrFork *f, int nf, const int *pick, const char *done, const char *flag) {
    char want[48], a[48]; dr_slug(flag, want, sizeof want);
    for (int i = 0; i < nf; i++) if (done[f[i].m]) { const StJ *m = p->t[DR_MISS]->kid; for (int k = 0; k < f[i].m; k++) m = m->next; const StJ *op = sj_at(sj_get(sj_at(sj_get(m, "steps"), f[i].step), "options"), pick[i]); dr_slug(sj_s(op, "flag", ""), a, sizeof a); if (!strcmp(a, want)) return 1; }
    return 0;
}
/* itens que a missao entrega ou usa sem pegar antes nela mesma */
static void dr_needs(const DrProj *p, const StJ *m, StJ *out) {
    const StJ *st = sj_get(m, "steps"); for (const StJ *s = st ? st->kid : NULL; s; s = s->next) {
        if (dr_step(sj_s(s, "do", "")) != DS_DELIVER) continue; const StJ *it = dr_find(p, sj_s(s, "item", ""), DR_M(DR_ITEM), NULL); if (!it) continue; int own = 0;
        for (const StJ *q = st->kid; q != s; q = q->next) { const StJ *g = dr_step(sj_s(q, "do", "")) == DS_GET ? dr_find(p, sj_s(q, "item", ""), DR_M(DR_ITEM), NULL) : NULL; own |= g == it; }
        for (const StJ *q = out->kid; q; q = q->next) own |= !strcmp(q->s, it->k);
        if (!own) sj_push(out, sj_str(it->k));
    }
}
static int dr_freeitem(const DrProj *p, const char *id) {      /* o item fica no mundo desde o comeco: tem lugar proprio e nenhum objetivo o faz aparecer */
    const StJ *it = sj_get(p->t[DR_ITEM], id); if (!it || (!sj_get(it, "at") && !sj_get(it, "place"))) return 0;
    for (const StJ *m = p->t[DR_MISS]->kid; m; m = m->next) for (const StJ *s = sj_get(m, "steps") ? sj_get(m, "steps")->kid : NULL; s; s = s->next) if (dr_step(sj_s(s, "do", "")) == DS_GET) { const StJ *g = dr_find(p, sj_s(s, "item", ""), DR_M(DR_ITEM), NULL); if (g == it) return 0; }
    return 1;
}
static int dr_supply(const DrProj *p, const DrStory *s, const char *done, const char *item) {
    if (dr_freeitem(p, item)) return 1;
    for (int i = 0; i < s->n; i++) if (done[i]) { const StJ *g = sj_get(s->m[i], "gives"); for (const StJ *q = g ? g->kid : NULL; q; q = q->next) { const StJ *f = dr_find(p, q->s, DR_M(DR_ITEM), NULL); if (f && !strcmp(f->k, item)) return 1; }
        for (const StJ *q = sj_get(s->m[i], "steps") ? sj_get(s->m[i], "steps")->kid : NULL; q; q = q->next) if (dr_step(sj_s(q, "do", "")) == DS_GET) { const StJ *f = dr_find(p, sj_s(q, "item", ""), DR_M(DR_ITEM), NULL); if (f && !strcmp(f->k, item)) return 1; } }
    return 0;
}
static void dr_play(const DrProj *p, const DrStory *s, StJ *const *needs, const DrFork *f, int nf, const int *pick, char *done) {
    memset(done, 0, (size_t)s->n + 1);
    for (int more = 1; more; ) { more = 0; for (int i = 0; i < s->n; i++) if (!done[i]) {
        int k = 0, ok; for (int a = 0; a < s->nafter[i]; a++) k += done[s->after[i][a]] != 0;
        ok = !s->nafter[i] || (s->any[i] ? k > 0 : k == s->nafter[i]);
        const StJ *fl = sj_get(s->m[i], "if"); for (const StJ *q = fl ? fl->kid : NULL; q && ok; q = q->next) ok = dr_hasflag(p, f, nf, pick, done, q->s);
        for (const StJ *q = needs[i]->kid; q && ok; q = q->next) ok = dr_supply(p, s, done, q->s);
        if (ok) done[i] = 1, more = 1; } }
}
static void dr_reach(DrProj *p, DrStory *s) {
    int nf = 0; DrFork *f = dr_new(64, sizeof *f); double all = 1; StJ **needs = dr_new((size_t)s->n, sizeof *needs); char *done = dr_new((size_t)s->n, 1), *ever = dr_new((size_t)s->n, 1);
    for (int i = 0; i < s->n; i++) { needs[i] = sj_new(SJ_ARR); dr_needs(p, s->m[i], needs[i]); int k = 0; for (const StJ *q = sj_get(s->m[i], "steps") ? sj_get(s->m[i], "steps")->kid : NULL; q; q = q->next, k++) if (dr_step(sj_s(q, "do", "")) == DS_CHOOSE && nf < 64) { f[nf] = (DrFork){i, k, (int)sj_len(sj_get(q, "options"))}; if (f[nf].n < 1) f[nf].n = 1; all *= f[nf++].n; } }
    const int last = s->n ? dr_index(p->t[DR_CHAP], sj_s(s->m[s->n - 1], "chapter", "")) : -1, plays = all > DR_PLAYS ? DR_PLAYS : (int)all; int *pick = dr_new(64, sizeof(int)), dead = 0; uint64_t seed = 7; char *deadsay = NULL;
    for (int t = 0; t < plays; t++) {
        if (all > DR_PLAYS) for (int i = 0; i < nf; i++) pick[i] = stu_ri(&seed, f[i].n); else { int r = t; for (int i = 0; i < nf; i++) { pick[i] = r % f[i].n; r /= f[i].n; } }
        dr_play(p, s, needs, f, nf, pick, done); int end = 0; for (int i = 0; i < s->n; i++) { ever[i] |= done[i]; if (done[i] && dr_index(p->t[DR_CHAP], sj_s(s->m[i], "chapter", "")) == last) end = 1; }
        if (!end && s->n && !dead++) { StB b = {0}; sb_add(&b, "", 0); for (int i = 0; i < nf; i++) if (done[f[i].m]) { const StJ *q = sj_at(sj_get(s->m[f[i].m], "steps"), f[i].step); dr_say(&b, "%s\"%s\" in %s", b.n ? ", " : "", sj_s(sj_at(sj_get(q, "options"), pick[i]), "text", "?"), s->m[f[i].m]->k); } deadsay = b.p; }
    }
    int lost = 0; for (int i = 0; i < s->n; i++) if (!ever[i]) {
        lost++; int told = 0;
        for (const StJ *q = needs[i]->kid; q; q = q->next) if (!dr_supply(p, s, ever, q->s)) { DR_ERR(p, "mission %s delivers \"%s\", and nothing gives it before. Add the step {\"do\":\"get\",\"item\":\"%s\"} before the delivery, or gives=\"%s\" in an earlier mission", s->m[i]->k, q->s, q->s, q->s); told = 1; }
        const StJ *fl = sj_get(s->m[i], "if"); for (const StJ *q = fl ? fl->kid : NULL; q; q = q->next) { int any = 0; for (int k = 0; k < nf && !any; k++) for (int o = 0; o < f[k].n && !any; o++) {  char *one = dr_new((size_t)s->n, 1); one[f[k].m] = ever[f[k].m]; any = dr_hasflag(p, f + k, 1, &o, one, q->s); free(one); } if (!any) { DR_ERR(p, "mission %s needs the choice \"%s\", and no option of a choose step that can be reached has that flag", s->m[i]->k, q->s); told = 1; } }
        int up = 0; for (int a = 0; a < s->nafter[i]; a++) up += !ever[s->after[i][a]];
        if (!told && !up) DR_ERR(p, "mission %s can never be played: the choices it needs exclude each other. Use \"any\": true if one of the missions in `after` is enough, or remove one name from `if`", s->m[i]->k);
        else if (!told && up) DR_ERR(p, "mission %s can never be played, because a mission it waits for cannot be reached either", s->m[i]->k);
    }
    if (dead && !lost) DR_WARN(p, "with %s the story stops before the last chapter. Give that path a mission with if=\"<flag>\", or let the next mission come after both paths with any=true", deadsay && *deadsay ? deadsay : "no choice at all");
    if (all > DR_PLAYS) DR_WARN(p, "there are %.3g combinations of choices; %d of them, drawn at random, were tried", all, DR_PLAYS);
    for (int i = 0; i < s->n; i++) sj_free(needs[i]);
    free(needs); free(done); free(ever); free(pick); free(f); free(deadsay);
}

/* ---- a conferencia inteira do que esta escrito; a do chao (pontos alcancaveis a pe e de carro) e feita ao montar o jogo ---- */
static void dr_lines_ok(DrProj *p, const char *who, const StJ *say) {
    for (const StJ *l = say && say->t == SJ_ARR ? say->kid : NULL; l; l = l->next) { const char *w = sj_s(l, "who", ""); if (strcmp(w, "narrator") && strcmp(w, "player") && !dr_find(p, w, DR_M(DR_CHAR), NULL)) DR_ERR(p, "%s: \"%s\" speaks and is not a character; %s For a voice without a face write \"narrator: ...\"", who, w, dr_ids(p, DR_M(DR_CHAR), w)); }
}
static void dr_check(DrProj *p) {
    p->msg.n = 0; sb_add(&p->msg, "", 0); p->nerr = p->nwarn = 0; const StJ *mp = dr_main(p), *pl = dr_player(p); int players = 0; char w[200];
    for (int i = 0; i < DR_NTYPE; i++) for (const StJ *c = p->t[i]->kid; c; c = c->next) for (int j = i + 1; j < DR_NTYPE; j++) if (sj_get(p->t[j], c->k)) DR_ERR(p, "\"%s\" is the name of a %s and of a %s. Rename one of them", c->k, DR_TYPES[i].name, DR_TYPES[j].name);
    if (!mp) DR_ERR(p, "the game has no place. Create one: GameThing(type=\"place\", name=\"downtown\", kind=\"city\")");
    for (const StJ *c = p->t[DR_CHAR]->kid; c; c = c->next) players += !strcmp(sj_s(c, "role", ""), "player");
    if (!players) DR_ERR(p, "nobody is the player. Create the character: GameThing(type=\"character\", name=\"...\", role=\"player\", look=\"...\")");
    if (players > 1) DR_ERR(p, "%d characters have role player; leave it in one only", players);
    for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next) { snprintf(w, sizeof w, "place %s", c->k); dr_ref(p, w, "in", sj_get(c, "in"), DR_M(DR_PLACE)); dr_ref(p, w, "at", sj_get(c, "at"), DR_ANY & ~DR_M(DR_CHAP) & ~DR_M(DR_MISS));
        const StJ *q = c; int hop = 0; while (q && q != mp && hop++ < 50) { const char *in = sj_s(q, "in", NULL); q = in ? dr_find(p, in, DR_M(DR_PLACE), NULL) : mp; } if (hop >= 50) DR_ERR(p, "place %s: the places are inside each other in a circle. Remove `in` from one of them", c->k); }
    static const int G[3] = {DR_CHAR, DR_CAR, DR_ITEM};
    for (int g = 0; g < 3; g++) for (const StJ *c = p->t[G[g]]->kid; c; c = c->next) { snprintf(w, sizeof w, "%s %s", DR_TYPES[G[g]].name, c->k); dr_ref(p, w, "place", sj_get(c, "place"), DR_M(DR_PLACE)); dr_ref(p, w, "at", sj_get(c, "at"), DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM));
        const StJ *at = sj_get(c, "at"); if (at && at->t == SJ_STR && dr_find(p, at->s, 0, NULL) == c) DR_ERR(p, "%s: it cannot be at itself. Use a place, a spot or [x, z]", w); }
    DrStory s; const int flat = dr_story(p, &s); if (!s.n) DR_WARN(p, "there is no mission yet: GameMission(title=\"...\", steps=[%s])", DR_STEPS[DS_GO].help);
    for (int i = 0; i < s.n; i++) {
        const StJ *m = s.m[i]; snprintf(w, sizeof w, "mission %s", m->k); dr_ref(p, w, "giver", sj_get(m, "giver"), DR_M(DR_CHAR)); dr_ref(p, w, "place", sj_get(m, "place"), DR_M(DR_PLACE)); dr_ref(p, w, "at", sj_get(m, "at"), DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM)); dr_lines_ok(p, w, sj_get(m, "say"));
        const char *ch = sj_s(m, "chapter", ""); const int ci = dr_index(p->t[DR_CHAP], ch); if (ci < 0) DR_ERR(p, "mission %s: chapter \"%s\" does not exist; %s Or create it: %s", m->k, ch, dr_ids(p, DR_M(DR_CHAP), ch), dr_create(DR_M(DR_CHAP), ch));
        for (const StJ *q = sj_get(m, "after") ? sj_get(m, "after")->kid : NULL; q; q = q->next) { dr_ref(p, w, "after", q, DR_M(DR_MISS)); const StJ *f = dr_find(p, q->s, DR_M(DR_MISS), NULL); const int fi = f ? dr_index(p->t[DR_CHAP], sj_s(f, "chapter", "")) : -1; if (fi > ci && ci >= 0) DR_ERR(p, "mission %s is in chapter %s and waits for %s, which only happens later, in chapter %s. Move one of them or change `after`", m->k, ch, f->k, sj_s(f, "chapter", "")); }
        for (const StJ *q = sj_get(m, "gives") ? sj_get(m, "gives")->kid : NULL; q; q = q->next) dr_ref(p, w, "gives", q, DR_M(DR_ITEM));
        const StJ *giver = dr_find(p, sj_s(m, "giver", ""), DR_M(DR_CHAR), NULL); if (giver && giver == pl) DR_ERR(p, "mission %s: the giver is the player. Leave giver out: the mission then starts by itself", m->k);
        int k = 0; for (const StJ *q = sj_get(m, "steps") ? sj_get(m, "steps")->kid : NULL; q; q = q->next) {
            const int d = dr_step(sj_s(q, "do", "")); snprintf(w, sizeof w, "mission %s, step %d", m->k, ++k); if (d < 0) { DR_ERR(p, "%s: unknown do", w); continue; }
            if (DR_STEPS[d].what) dr_ref(p, w, DR_STEPS[d].key, sj_get(q, DR_STEPS[d].key), DR_STEPS[d].what);
            if (d == DS_DELIVER) dr_ref(p, w, "item", sj_get(q, "item"), DR_M(DR_ITEM));
            if (d == DS_DRIVE) dr_ref(p, w, "vehicle", sj_get(q, "vehicle"), DR_M(DR_CAR));
            dr_ref(p, w, "at", sj_get(q, "at"), DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM)); dr_lines_ok(p, w, sj_get(q, "say")); for (const StJ *o = sj_get(q, "options") ? sj_get(q, "options")->kid : NULL; o; o = o->next) dr_lines_ok(p, w, sj_get(o, "say"));
            const StJ *who = d == DS_TALK || d == DS_DELIVER || d == DS_DEFEAT || d == DS_ESCAPE ? dr_find(p, sj_s(q, DR_STEPS[d].key, ""), DR_M(DR_CHAR), NULL) : NULL; if (who && who == pl) DR_ERR(p, "%s: the target is the player. Use another character", w);
            if (flat && who && d != DS_DEFEAT && d != DS_ESCAPE) for (int j = 0; j < s.n; j++) { const int before = s.up[i * s.n + j] || j == i; if (!before) continue; int k2 = 0; for (const StJ *r = sj_get(s.m[j], "steps") ? sj_get(s.m[j], "steps")->kid : NULL; r && !(j == i && k2 + 1 >= k); r = r->next, k2++) if (dr_step(sj_s(r, "do", "")) == DS_DEFEAT && dr_find(p, sj_s(r, "who", ""), DR_M(DR_CHAR), NULL) == who) DR_ERR(p, "%s: %s was already defeated in mission %s. Use someone else here", w, who->k, s.m[j]->k); }
            if (d == DS_DEFEAT && who && strcmp(sj_s(who, "role", ""), "enemy")) DR_WARN(p, "%s: %s has role %s and will be fought. If that is not wanted, use a character with role enemy", w, who->k, sj_s(who, "role", "friend"));
        }
        if (giver && flat) for (int j = 0; j < s.n; j++) if (s.up[i * s.n + j]) for (const StJ *r = sj_get(s.m[j], "steps") ? sj_get(s.m[j], "steps")->kid : NULL; r; r = r->next) if (dr_step(sj_s(r, "do", "")) == DS_DEFEAT && dr_find(p, sj_s(r, "who", ""), DR_M(DR_CHAR), NULL) == giver) DR_ERR(p, "mission %s: its giver %s was already defeated in mission %s. Choose another giver", m->k, giver->k, s.m[j]->k);
    }
    for (const StJ *c = p->t[DR_CHAP]->kid; c && s.n; c = c->next) { int k = 0; for (int i = 0; i < s.n; i++) k += !strcmp(sj_s(s.m[i], "chapter", ""), c->k); if (!k) DR_WARN(p, "chapter %s has no mission", c->k); }
    if (flat && !p->nerr && s.n) dr_reach(p, &s);
    dr_story_free(&s);
}
