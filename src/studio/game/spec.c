/* ---------- studio/game/spec.c: a descricao do jogo (game.json) vira regras prontas ----------
 * Entra o que o modelo escreveu, em metros, segundos e nomes; sai um JSON com TODOS os valores preenchidos e em unidades inteiras do jogo
 * (1 celula = 8192, tempo em passos de 1/60 s). O jogo exportado so le esse resultado: nao ha valor padrao nem conta com fracao fora daqui.
 * Erro = chave, o que esta errado e um valor que funciona. */
typedef struct { GkA a; char error[300], next[200]; GkS warn; int nwarn; } GkCtx;
static int gk_fail(GkCtx *x, const char *next, const char *f, ...) __attribute__((format(printf, 3, 4)));
static int gk_fail(GkCtx *x, const char *next, const char *f, ...) {
    if (x->error[0]) return 0;      /* o primeiro erro manda: os outros costumam ser consequencia */
    va_list v; va_start(v, f); vsnprintf(x->error, sizeof x->error, f, v); va_end(v); snprintf(x->next, sizeof x->next, "%s", next);
    return 0;
}
static void gk_warn(GkCtx *x, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void gk_warn(GkCtx *x, const char *f, ...) {
    char b[400]; va_list v; va_start(v, f); vsnprintf(b, sizeof b, f, v); va_end(v);
    if (x->nwarn++ < 20) gks_f(&x->warn, "warning: %s\n", b);
}
static double gk_get(GkCtx *x, const GkJ *o, const char *path, const char *key, double def, double lo, double hi) {
    const GkJ *v = gkj_get(o, key); if (!v) return def;
    if (v->t == 'b') return v->d;
    char n[160];
    if (v->t != 'n' || v->d < lo || v->d > hi) { snprintf(n, sizeof n, "use a number from %g to %g, for example \"%s\": %g", lo, hi, key, def); gk_fail(x, n, "%s.%s: expected a number from %g to %g", path, key, lo, hi); return def; }
    return v->d;
}
static const char *gk_str(const GkJ *o, const char *key, const char *def) { const GkJ *v = gkj_get(o, key); return v && v->t == 's' ? v->s : def; }
static const GkJ *gk_obj(GkCtx *x, const GkJ *o, const char *path, const char *key) {      /* objeto, ou NULL se nao veio */
    const GkJ *v = gkj_get(o, key); if (!v || !v->t) return NULL;
    if (v->t != 'o') { gk_fail(x, "write it as an object: {\"name\": {...}}", "%s%s%s: expected an object", path, *path ? "." : "", key); return NULL; }
    return v;
}
static long gk_round(double v) { return (long)floor(v + 0.5); }
static long gk_pos(double m) { return (gk_round(m * 1000) * GK_CELL * 2 + 1000) / 2000; }
static long gk_vel(double m) { return (gk_round(m * 1000) * GK_CELL * 2 + 60000) / 120000; }
static long gk_acc(double m) { return (gk_round(m * 1000) * GK_CELL * 2 + 3600000) / 7200000; }
static long gk_sec(double s) { return gk_round(s * 60); }

/* a chave existe na lista "a|b|c"? */
static int gk_in(const char *list, const char *k) {
    const size_t l = strlen(k);
    for (const char *p = list; *p;) { const char *e = strchr(p, '|'); const size_t n = e ? (size_t)(e - p) : strlen(p); if (n == l && !strncmp(p, k, l)) return 1; if (!e) break; p = e + 1; }
    return 0;
}
static int gk_edits(const char *a, const char *b, size_t n) {      /* distancia de edicao, para sugerir a chave certa */
    int d[40]; const size_t m = strlen(a); if (m > 30 || n > 38) return 99;
    for (size_t j = 0; j <= n; j++) d[j] = (int)j;
    for (size_t i = 1; i <= m; i++) { int p = d[0]; d[0] = (int)i; for (size_t j = 1; j <= n; j++) { const int q = d[j], s = p + (a[i - 1] != b[j - 1]); d[j] = s < q + 1 ? s : q + 1; if (d[j - 1] + 1 < d[j]) d[j] = d[j - 1] + 1; p = q; } }
    return d[n];
}
static void gk_known(GkCtx *x, const GkJ *o, const char *path, const char *list) {
    if (o) for (const GkJ *k = o->kid; k; k = k->next) {
        if (gk_in(list, k->key)) continue;
        int best = 3; char s[40] = "";
        for (const char *p = list; *p;) { const char *e = strchr(p, '|'); const size_t n = e ? (size_t)(e - p) : strlen(p); const int q = gk_edits(k->key, p, n); if (q < best && n < sizeof s) { best = q; memcpy(s, p, n); s[n] = 0; } if (!e) break; p = e + 1; }
        if (s[0]) gk_warn(x, "%s.%s is not used; did you mean %s?", path, k->key, s); else gk_warn(x, "%s.%s is not used", path, k->key);
    }
}
static int gk_ref(GkCtx *x, const GkJ *all, const char *id, const char *path, const char *what) {      /* o nome citado existe? */
    if (gkj_get(all, id)) return 1;
    char n[200], l[120] = ""; size_t k = 0;
    if (all) for (const GkJ *v = all->kid; v && k < 90; v = v->next) k += (size_t)snprintf(l + k, sizeof l - k, "%s%s", k ? ", " : "", v->key);
    if (k) snprintf(n, sizeof n, "use one of: %.110s; or add \"%.40s\" to %s", l, id, what); else snprintf(n, sizeof n, "add \"%.40s\" to \"%s\"", id, what);
    return gk_fail(x, n, "%s: there is no \"%.40s\" in %s", path, id, what);
}
static GkJ *gk_nums(GkCtx *x, const GkJ *o, const char *path) {      /* copia {nome: inteiro} */
    GkJ *r = gkj_new(&x->a, 'o');
    if (o) for (const GkJ *k = o->kid; k; k = k->next) { if (k->t != 'n') { gk_fail(x, "write {\"atk\": 3}", "%s.%s: expected a number", path, k->key); break; } gkj_seti(&x->a, r, k->key, gk_round(k->d)); }
    return r;
}
static GkJ *gk_list(GkCtx *x, const GkJ *v) {      /* copia uma lista; um valor so vira lista de um */
    GkJ *r = gkj_new(&x->a, 'a');
    if (v && v->t == 'a') return gkj_copy(&x->a, v);
    if (v && v->t) gkj_put(r, NULL, gkj_copy(&x->a, v), &x->a);
    return r;
}

/* ataque: "melee", "shoot", "none" ou um objeto */
static void gk_attack(GkCtx *x, GkJ *all, const GkJ *v, const char *id, const char *path, const char *kind, double power, double wait, double windup, const GkJ *effects, const GkJ *combat) {
    const GkJ *o = v && v->t == 'o' ? v : NULL; GkA *a = &x->a;
    if (v && v->t == 's') kind = v->s;
    kind = gk_str(o, "kind", kind);
    if (!strcmp(kind, "shoot") || !strcmp(kind, "ranged")) kind = "shot";
    if (strcmp(kind, "shot") && strcmp(kind, "melee") && strcmp(kind, "none")) { gk_fail(x, "use \"attack\": \"melee\" or \"attack\": \"shoot\"", "%s: unknown attack \"%.40s\"", path, kind); return; }
    gk_known(x, o, path, "kind|power|vary|crit|crit_by|reach|every|windup|speed|range|count|spread|knock|element|effect|chance");
    const int shot = !strcmp(kind, "shot"); GkJ *t = gkj_sub(a, all, id, 'o');
    gkj_sets(a, t, "id", id); gkj_sets(a, t, "kind", kind);
    gkj_seti(a, t, "power", !strcmp(kind, "none") ? 0 : gk_round(gk_get(x, o, path, "power", power, 0, 10000)));
    gkj_seti(a, t, "vary", gk_round(gk_get(x, o, path, "vary", gk_get(x, combat, "combat", "vary", 10, 0, 90), 0, 90)));
    gkj_seti(a, t, "crit", gk_round(gk_get(x, o, path, "crit", gk_get(x, combat, "combat", "crit", 5, 0, 100), 0, 100)));
    gkj_seti(a, t, "critBy", gk_round(gk_get(x, o, path, "crit_by", gk_get(x, combat, "combat", "crit_by", 200, 100, 1000), 100, 1000)));
    const double speed = gk_get(x, o, path, "speed", shot ? 9 : 0, 0, 50), range = gk_get(x, o, path, "range", 7, 0.5, 100);
    gkj_seti(a, t, "reach", gk_pos(gk_get(x, o, path, "reach", shot ? range : 0.9, 0.3, 100)));
    const long w = gk_sec(gk_get(x, o, path, "every", wait, 0.05, 60)); gkj_seti(a, t, "wait", w < 1 ? 1 : w);
    gkj_seti(a, t, "windup", gk_sec(gk_get(x, o, path, "windup", windup, 0, 10)));
    gkj_seti(a, t, "speed", gk_vel(speed)); gkj_seti(a, t, "life", shot && speed > 0 ? gk_sec(range / speed) + 1 : 1);
    gkj_seti(a, t, "count", gk_round(gk_get(x, o, path, "count", 1, 1, 24))); gkj_seti(a, t, "spread", gk_round(gk_get(x, o, path, "spread", 20, 0, 200)));
    gkj_seti(a, t, "knock", gk_vel(gk_get(x, o, path, "knock", 5, 0, 40)));
    gkj_sets(a, t, "element", gk_str(o, "element", "plain"));
    const char *e = gk_str(o, "effect", ""); if (*e) gk_ref(x, effects, e, path, "effects");
    gkj_sets(a, t, "effect", e); gkj_seti(a, t, "chance", gk_round(gk_get(x, o, path, "chance", 100, 0, 100)));
}

/* sorteio: {"potion": 30, "": 70} ou [["potion", peso, min, max], ...] ou "potion" -> [[peso, item, min, max], ...] */
static GkJ *gk_loot(GkCtx *x, const GkJ *v, const GkJ *items, const char *path) {
    GkJ *r = gkj_new(&x->a, 'a'); if (!v || !v->t) return r;
    if (v->t == 's') { gk_ref(x, items, v->s, path, "items"); GkJ *l = gkj_new(&x->a, 'a'); gkj_put(l, NULL, gkj_num(&x->a, 1), &x->a); gkj_put(l, NULL, gkj_str(&x->a, v->s), &x->a); gkj_put(l, NULL, gkj_num(&x->a, 1), &x->a); gkj_put(l, NULL, gkj_num(&x->a, 1), &x->a); gkj_put(r, NULL, l, &x->a); return r; }
    for (const GkJ *k = v->kid; k; k = k->next) {
        const char *id = v->t == 'o' ? k->key : k->kid && k->kid->t == 's' ? k->kid->s : NULL; double q[3] = {1, 1, 1}; int n = 0;
        if (v->t == 'o' && k->t == 'n') { q[0] = k->d; n = 1; } else for (const GkJ *z = k->t == 'a' ? v->t == 'o' ? k->kid : k->kid ? k->kid->next : NULL : NULL; z && n < 3; z = z->next) q[n++] = z->d;
        if (!id || !n) { gk_fail(x, "write \"loot\": {\"potion\": 30, \"\": 70}, where \"\" means nothing", "%s.loot: expected item names with weights", path); return r; }
        if (n == 2) q[2] = q[1];
        if (*id && !gk_ref(x, items, id, path, "items")) return r;
        if (q[0] < 0 || q[1] < 1 || q[2] < q[1]) { gk_fail(x, "write [\"potion\", 30, 1, 2]: weight, least, most", "%s.loot.%s: bad weight or amount", path, id); return r; }
        GkJ *l = gkj_new(&x->a, 'a'); gkj_put(l, NULL, gkj_num(&x->a, (double)gk_round(q[0])), &x->a); gkj_put(l, NULL, gkj_str(&x->a, id), &x->a);
        gkj_put(l, NULL, gkj_num(&x->a, (double)gk_round(q[1])), &x->a); gkj_put(l, NULL, gkj_num(&x->a, (double)gk_round(q[2])), &x->a); gkj_put(r, NULL, l, &x->a);
    }
    return r;
}

#define GK_CONDS "item|n|flag|quest|is|level|money|kill|got|all|clear|reach|solved|not|any"
/* condicao: confere chaves e nomes; def ainda esta sendo montado, entao os nomes vem da descricao */
static void gk_cond(GkCtx *x, const GkJ *c, const GkJ *in, const char *path) {
    if (!c || !c->t) return;
    if (c->t != 'o') { gk_fail(x, "write {\"flag\": \"met\"}", "%s: a condition is an object", path); return; }
    for (const GkJ *k = c->kid; k; k = k->next) {
        if (!gk_in(GK_CONDS, k->key)) { gk_fail(x, "use item, flag, quest, level, money, kill, got, all, clear, reach, solved, not or any", "%s: unknown condition \"%.40s\"", path, k->key); return; }
        const char *of = !strcmp(k->key, "item") ? "items" : !strcmp(k->key, "quest") ? "quests" : gk_in("kill|got|all|reach", k->key) ? "things" : NULL;
        if (of) { if (k->t != 's') gk_fail(x, "give a name in quotes", "%s.%s: expected a name", path, k->key); else gk_ref(x, gkj_get(in, of), k->s, path, of); }
        if (!strcmp(k->key, "not")) gk_cond(x, k, in, path);
        if (!strcmp(k->key, "any")) for (const GkJ *z = k->kid; z; z = z->next) gk_cond(x, z, in, path);
    }
}
static GkJ *gk_does(GkCtx *x, const GkJ *v, const GkJ *in, const char *path) {
    GkJ *l = gk_list(x, v);
    for (const GkJ *e = l->kid; e; e = e->next) {
        if (e->t != 'o') { gk_fail(x, "write [{\"give\": \"potion\", \"n\": 1}, {\"flag\": \"met\"}]", "%s: an effect is an object", path); break; }
        for (const GkJ *k = e->kid; k; k = k->next) {
            if (!gk_in("give|take|flag|clear|money|xp|heal|quest|n", k->key)) { gk_fail(x, "use give, take, flag, clear, money, xp, heal or quest", "%s: unknown effect \"%.40s\"", path, k->key); return l; }
            if ((!strcmp(k->key, "give") || !strcmp(k->key, "take")) && k->t == 's') gk_ref(x, gkj_get(in, "items"), k->s, path, "items");
            if (!strcmp(k->key, "quest") && k->t == 's') gk_ref(x, gkj_get(in, "quests"), k->s, path, "quests");
        }
    }
    return l;
}

/* ---- inteligencia ---- */
#define GK_ACTS "patrol|chase|goto|return|flee|strafe|attack|rest|face|wait"
#define GK_ASKS "sees|knows|near|inreach|hp|ready|hurt|home|allies|always"
static void gk_phrase(GkCtx *x, const char *s, const char *list, const char *path) {
    char b[60]; while (!strncmp(s, "not ", 4)) s += 4;
    snprintf(b, sizeof b, "%s", s); size_t n = strlen(b); if (n && b[n - 1] == '?') b[n - 1] = 0;
    char *c = strchr(b, ':'); if (c) *c = 0;
    if (!gk_in(list, b)) { char m[220]; snprintf(m, sizeof m, "use one of: %s", list); gk_fail(x, m, "%s: the brain does not know \"%.40s\"", path, s); }
}
static void gk_tree(GkCtx *x, const GkJ *n, const char *path) {
    if (n->t == 's') { const size_t l = strlen(n->s); gk_phrase(x, n->s, l && n->s[l - 1] == '?' ? GK_ASKS : GK_ACTS, path); return; }
    const char *k = n->t == 'a' && n->kid && n->kid->t == 's' ? n->kid->s : ""; const int len = gkj_len(n);
    if (!gk_in("sel|seq|par|not|cool|wait", k)) { gk_fail(x, "write [\"sel\", [\"seq\", \"sees?\", \"chase\"], \"patrol\"]", "%s.brain: bad tree node \"%.20s\"", path, k); return; }
    const int num = gk_in("par|cool|wait", k);
    if ((num && (len < 2 || n->kid->next->t != 'n')) || len < (num && strcmp(k, "wait") ? 3 : 2)) { gk_fail(x, "write [\"cool\", 60, \"attack\"] or [\"par\", 1, \"attack\", \"strafe\"]", "%s.brain: \"%s\" needs %s", path, k, num ? "a number and a child" : "a child"); return; }
    for (const GkJ *c = num ? n->kid->next->next : n->kid->next; c; c = c->next) gk_tree(x, c, path);
}
static void gk_brain(GkCtx *x, const GkJ *b, const char *path) {
    const char *kind = gk_str(b, "kind", ""); const GkJ *d = gkj_get(b, "def");
    if (!gk_in("fsm|tree|utility|goap", kind) || !d) { gk_fail(x, "use \"move\": \"chase\", or \"brain\": {\"kind\": \"tree\", \"def\": [\"sel\", \"chase\"]}", "%s.brain: kind must be fsm, tree, utility or goap, with \"def\"", path); return; }
    if (!strcmp(kind, "tree")) gk_tree(x, d, path);
    else if (!strcmp(kind, "fsm")) {
        const GkJ *st = gkj_get(d, "states"); gk_ref(x, st, gk_str(d, "start", ""), path, "brain.def.states");
        if (st) for (const GkJ *s = st->kid; s; s = s->next) {
            gk_phrase(x, gk_str(s, "do", ""), GK_ACTS, path);
            if (!gkj_get(s, "to")) { gk_fail(x, "write \"to\": [] for a state without a way out", "%s.brain: state %s has no \"to\"", path, s->key); return; }
            for (const GkJ *t = gkj_get(s, "to")->kid; t; t = t->next) { if (gkj_len(t) != 2 || t->kid->t != 's' || t->last->t != 's') { gk_fail(x, "write [[\"sees\", \"chase\"]]", "%s.brain: bad exit of state %s", path, s->key); return; } gk_phrase(x, t->kid->s, GK_ASKS, path); gk_ref(x, st, t->last->s, path, "brain.def.states"); }
        }
    } else if (!strcmp(kind, "utility")) for (const GkJ *o = d->kid; o; o = o->next) {
        gk_phrase(x, gk_str(o, "do", ""), GK_ACTS, path);
        if (!gkj_get(o, "base") || !gkj_get(o, "of")) { gk_fail(x, "write {\"do\": \"chase\", \"base\": 50, \"of\": [[\"knows\", \"up\"]]}", "%s.brain: an option needs do, base and of", path); return; }
        for (const GkJ *f = gkj_get(o, "of")->kid; f; f = f->next) { if (gkj_len(f) != 2 || f->kid->t != 's' || f->last->t != 's') { gk_fail(x, "write [\"hp\", \"under:30\"]", "%s.brain: bad measure", path); return; } gk_phrase(x, f->kid->s, "hp|sees|knows|ready|closeness|allies|always", path); gk_phrase(x, f->last->s, "up|down|square|over|under", path); }
    } else {
        const GkJ *ac = gkj_get(d, "actions"), *go = gkj_get(d, "goals"), *fa = gkj_get(d, "facts");
        if (!ac || !go || !fa) { gk_fail(x, "see the brain \"hunt\" in data/studio/game/presets/brains.json", "%s.brain: goap needs facts, goals and actions", path); return; }
        for (const GkJ *f = fa->kid; f; f = f->next) gk_phrase(x, f->t == 's' ? f->s : "", GK_ASKS, path);
        for (const GkJ *f = ac->kid; f; f = f->next) { gk_phrase(x, f->key, GK_ACTS, path); if (gk_get(x, f, path, "cost", 0, 0, 1000) < 1 || !gkj_get(f, "needs") || !gkj_get(f, "makes")) gk_fail(x, "write {\"cost\": 1, \"needs\": {}, \"makes\": {\"reach\": 1}}", "%s.brain: action %s needs cost of 1 or more, needs and makes", path, f->key); }
        for (const GkJ *g = go->kid; g; g = g->next) { if (!gkj_get(g, "if") || !gkj_get(g, "want")) { gk_fail(x, "write {\"if\": [\"always\"], \"want\": {\"won\": 1}}", "%s.brain: a goal needs if and want", path); return; } for (const GkJ *c = gkj_get(g, "if")->kid; c; c = c->next) gk_phrase(x, c->t == 's' ? c->s : "", GK_ASKS, path); }
    }
}

/* ---- movimento ---- */
static GkJ *gk_control(GkCtx *x, const GkJ *pl, const GkJ *c, int side, double speed) {
    GkJ *o = gkj_new(&x->a, 'o'); GkA *a = &x->a; const char *P = "control";
    gk_known(x, c, P, "accel|friction|air_accel|jump|jump_time|fall|jump_cut|coyote|buffer|air_jumps|wall_jump|dash|dash_time|dash_every");
    const double h = gk_get(x, c, P, "jump", gk_get(x, pl, "player", "jump", 3.2, 0, 20), 0, 20), t = gk_get(x, c, P, "jump_time", 0.38, 0.1, 3), dash = gk_get(x, c, P, "dash", 0, 0, 60);
    gkj_seti(a, o, "speed", gk_vel(speed)); gkj_seti(a, o, "accel", gk_acc(gk_get(x, c, P, "accel", side ? 60 : 50, 1, 2000))); gkj_seti(a, o, "friction", gk_acc(gk_get(x, c, P, "friction", side ? 70 : 60, 1, 2000)));
    gkj_seti(a, o, "turn", gk_acc(gk_get(x, c, P, "air_accel", 45, 1, 2000))); gkj_seti(a, o, "gravity", side ? gk_acc(2 * (h > 0 ? h : 3) / (t * t)) : 0);
    gkj_seti(a, o, "fall", gk_vel(gk_get(x, c, P, "fall", 18, 1, 59))); gkj_seti(a, o, "jump", h > 0 ? gk_vel(2 * h / t) : 0);
    gkj_seti(a, o, "cut", gk_round(gk_get(x, c, P, "jump_cut", 45, 0, 100)));
    long k = gk_sec(gk_get(x, c, P, "coyote", 0.1, 0, 1)); gkj_seti(a, o, "coyote", k < 1 ? 1 : k); k = gk_sec(gk_get(x, c, P, "buffer", 0.1, 0, 1)); gkj_seti(a, o, "buffer", k < 1 ? 1 : k);
    gkj_seti(a, o, "airJumps", gk_round(gk_get(x, c, P, "air_jumps", 0, 0, 9))); gkj_seti(a, o, "wallJump", gk_get(x, c, P, "wall_jump", 0, 0, 1) != 0);
    gkj_seti(a, o, "dash", gk_vel(dash)); gkj_seti(a, o, "dashFor", gk_sec(gk_get(x, c, P, "dash_time", 0.15, 0.02, 3))); gkj_seti(a, o, "dashWait", gk_sec(gk_get(x, c, P, "dash_every", 0.8, 0.02, 60)));
    return o;
}
static int gk_ctl_int(const GkJ *c, const char *k) { const GkJ *v = gkj_get(c, k); return v ? (int)v->d : 0; }
static GkCtl gk_ctl(const GkJ *c) {
    return (GkCtl){gk_ctl_int(c, "speed"), gk_ctl_int(c, "accel"), gk_ctl_int(c, "friction"), gk_ctl_int(c, "turn"), gk_ctl_int(c, "gravity"), gk_ctl_int(c, "fall"), gk_ctl_int(c, "jump"), gk_ctl_int(c, "cut"),
        gk_ctl_int(c, "coyote"), gk_ctl_int(c, "buffer"), gk_ctl_int(c, "airJumps"), gk_ctl_int(c, "wallJump"), 0, 0, 0};
}

/* de onde um item pode vir: algum sorteio, loja, missao, receita, kit, coisa da fase ou conversa? */
static int gk_mentions(const GkJ *v, const char *key, const char *id) {      /* procura {key: id} em qualquer nivel */
    if (!v) return 0;
    if (v->t == 's' && v->key && !strcmp(v->key, key) && !strcmp(v->s, id)) return 1;
    for (const GkJ *k = v->kid; k; k = k->next) if (gk_mentions(k, key, id)) return 1;
    return 0;
}
static int gk_source(const GkJ *in, const GkJ *def, const char *id) {
    if (gkj_get(gkj_get(in, "kit"), id)) return 1;
    const GkJ *v = gkj_get(def, "things");
    for (const GkJ *t = v ? v->kid : NULL; t; t = t->next) { if (!strcmp(gk_str(t, "item", ""), id)) return 1; const GkJ *l = gkj_get(t, "loot"); if (l) for (const GkJ *e = l->kid; e; e = e->next) if (!strcmp(e->kid->next->s, id) && e->kid->d > 0) return 1; }
    v = gkj_get(def, "shops"); for (const GkJ *s = v ? v->kid : NULL; s; s = s->next) if (gkj_get(gkj_get(s, "stock"), id)) return 1;
    v = gkj_get(def, "recipes"); for (const GkJ *s = v ? v->kid : NULL; s; s = s->next) if (!strcmp(gk_str(s, "item", ""), id)) return 1;
    return gk_mentions(gkj_get(in, "quests"), "give", id) || gk_mentions(gkj_get(in, "talks"), "give", id);
}
static int gk_cycle(const GkJ *all, const GkJ *v, int depth) {      /* quests e skills: needs em circulo */
    if (depth > gkj_len(all)) return 1;
    const GkJ *n = gkj_get(v, "needs"); if (n) for (const GkJ *k = n->kid; k; k = k->next) { const GkJ *w = k->t == 's' ? gkj_get(all, k->s) : NULL; if (w && gk_cycle(all, w, depth + 1)) return 1; }
    return 0;
}

static const char *gk_brains_text(void);      /* data/studio/game/presets/brains.json (export.c) */
static GkJ *gk_compile(GkCtx *x, const GkJ *in) {
    GkA *a = &x->a; GkJ *def = gkj_new(a, 'o'); char P[120];
    if (!in || in->t != 'o') { gk_fail(x, "start with {\"kind\": \"rooms\"}", "the description is not a JSON object"); return NULL; }
    const char *kind = gk_str(in, "kind", "rooms");
    if (!gk_in("maze|rooms|caves|arena|platformer|puzzle", kind)) { gk_fail(x, "use maze, rooms, caves, arena, platformer or puzzle", "kind: unknown \"%.40s\"", kind); return NULL; }
    const int side = !strcmp(kind, "platformer"), grid = !strcmp(kind, "puzzle");
    const char *dif = gk_str(in, "difficulty", "normal"); if (!gk_in("easy|normal|hard", dif)) gk_fail(x, "use easy, normal or hard", "difficulty: unknown \"%.40s\"", dif);
    const int hardness = !strcmp(dif, "easy") ? 75 : !strcmp(dif, "hard") ? 130 : 100;
    gkj_sets(a, def, "title", gk_str(in, "title", "Game")); gkj_sets(a, def, "kind", kind); gkj_sets(a, def, "view", side ? "side" : grid ? "grid" : "top");
    const GkJ *pl = gk_obj(x, in, "", "player"), *cb = gk_obj(x, in, "", "combat"), *ef = gk_obj(x, in, "", "effects"), *it = gk_obj(x, in, "", "items");
    gk_known(x, pl, "player", "speed|health|power|defense|attack|aim|jump|lives|bag|money|look|color|resist");
    gk_known(x, cb, "combat", "vary|crit|crit_by|safe");
    if (x->error[0]) return NULL;

    const double hp = gk_get(x, pl, "player", "health", 30, 1, 1e6), power = gk_get(x, pl, "player", "power", hp >= 10 ? hp / 3 : hp, 1, 1e6);
    GkJ *o = gkj_sub(a, def, "size", 'a'); gkj_put(o, NULL, gkj_num(a, side ? 5120 : 5632), a); gkj_put(o, NULL, gkj_num(a, side ? 7168 : 5632), a);
    gkj_put(def, "control", gk_control(x, pl, gk_obj(x, in, "", "control"), side, gk_get(x, pl, "player", "speed", side ? 6 : 4, 0.5, 30)), a);
    GkJ *base = gkj_sub(a, def, "base", 'o');
    gkj_seti(a, base, "hp", gk_round(hp)); gkj_seti(a, base, "atk", gk_round(power)); gkj_seti(a, base, "def", gk_round(gk_get(x, pl, "player", "defense", 0, 0, 1e6))); gkj_seti(a, base, "speed", 100);
    gkj_put(base, "resist", gk_nums(x, gk_obj(x, pl, "player", "resist"), "player.resist"), a);
    gkj_seti(a, def, "lives", gk_round(gk_get(x, pl, "player", "lives", 3, 1, 999))); gkj_seti(a, def, "slots", gk_round(gk_get(x, pl, "player", "bag", 16, 1, 200)));
    gkj_seti(a, def, "safe", gk_sec(gk_get(x, cb, "combat", "safe", 0.7, 0, 10))); gkj_seti(a, def, "money", gk_round(gk_get(x, pl, "player", "money", 0, 0, 1e9))); gkj_seti(a, def, "loud", 6 * GK_CELL); gkj_seti(a, def, "aim", gk_get(x, pl, "player", "aim", 1, 0, 1) != 0); gkj_seti(a, def, "hard", hardness);

    GkJ *E = gkj_sub(a, def, "effects", 'o');
    if (ef) for (const GkJ *k = ef->kid; k; k = k->next) {
        snprintf(P, sizeof P, "effects.%.40s", k->key); gk_known(x, k, P, "damage|every|time|speed|stun"); GkJ *e = gkj_sub(a, E, k->key, 'o');
        gkj_seti(a, e, "damage", gk_round(gk_get(x, k, P, "damage", 0, 0, 1e6))); const long ev = gk_sec(gk_get(x, k, P, "every", 0.5, 0.02, 60)); gkj_seti(a, e, "every", ev < 1 ? 1 : ev);
        gkj_seti(a, e, "time", gk_sec(gk_get(x, k, P, "time", 3, 0.05, 600))); gkj_seti(a, e, "speed", gk_round(gk_get(x, k, P, "speed", 100, 0, 400))); gkj_seti(a, e, "stun", gk_get(x, k, P, "stun", 0, 0, 1) != 0);
    }
    GkJ *A = gkj_sub(a, def, "attacks", 'o');
    gk_attack(x, A, gkj_get(pl, "attack"), "player", "player.attack", "melee", 100, 0.35, 0, E, cb);
    { GkJ *t = gkj_new(a, 'o'); gkj_sets(a, t, "kind", "melee"); gkj_seti(a, t, "crit", 0); gk_attack(x, A, t, "touch", "touch", "melee", 100, 1, 0, E, cb); }

    /* itens, receitas, lojas */
    GkJ *I = gkj_sub(a, def, "items", 'o');
    if (it) for (const GkJ *k = it->kid; k; k = k->next) {
        snprintf(P, sizeof P, "items.%.40s", k->key); gk_known(x, k, P, "kind|name|price|stack|heal|cure|attack|mod|look");
        const char *ik = gk_str(k, "kind", gkj_get(k, "attack") ? "weapon" : gkj_get(k, "heal") || gkj_get(k, "cure") ? "use" : gkj_get(k, "mod") ? "armor" : "material");
        if (!gk_in("use|weapon|armor|key|material", ik)) gk_fail(x, "use weapon, armor, use, key or material", "%s.kind: unknown \"%.40s\"", P, ik);
        const int worn = gk_in("weapon|armor", ik); GkJ *e = gkj_sub(a, I, k->key, 'o');
        gkj_sets(a, e, "name", gk_str(k, "name", k->key)); gkj_sets(a, e, "kind", ik); gkj_seti(a, e, "price", gk_round(gk_get(x, k, P, "price", 10, 0, 1e7)));
        gkj_seti(a, e, "stack", gk_round(gk_get(x, k, P, "stack", worn ? 1 : 20, 1, 9999))); gkj_seti(a, e, "heal", gk_round(gk_get(x, k, P, "heal", 0, 0, 1e6))); gkj_seti(a, e, "cure", gk_get(x, k, P, "cure", 0, 0, 1) != 0);
        gkj_put(e, "mod", gk_nums(x, gk_obj(x, k, P, "mod"), P), a);
        if (!strcmp(ik, "weapon")) gk_attack(x, A, gkj_get(k, "attack"), k->key, P, "melee", 100, 0.35, 0, E, cb);
        if (!strcmp(k->key, "player") || !strcmp(k->key, "touch") || !strcmp(k->key, "money")) gk_fail(x, "rename it, for example \"coin\"", "%s: this name is reserved", P);
    }
    GkJ *kit = gkj_sub(a, def, "kit", 'a'); const GkJ *v = gk_obj(x, in, "", "kit");
    if (v) for (const GkJ *k = v->kid; k; k = k->next) { gk_ref(x, I, k->key, "kit", "items"); GkJ *l = gkj_new(a, 'a'); gkj_put(l, NULL, gkj_str(a, k->key), a); gkj_put(l, NULL, gkj_num(a, k->d), a); gkj_put(kit, NULL, l, a); }
    GkJ *R = gkj_sub(a, def, "recipes", 'o'); v = gk_obj(x, in, "", "recipes");
    if (v) for (const GkJ *k = v->kid; k; k = k->next) {
        snprintf(P, sizeof P, "recipes.%.40s", k->key); gk_known(x, k, P, "from|item|n"); const GkJ *f = gk_obj(x, k, P, "from"); const char *out = gk_str(k, "item", k->key);
        if (!f || !f->kid) gk_fail(x, "write {\"from\": {\"wood\": 2}, \"item\": \"bow\"}", "%s: needs \"from\"", P);
        if (f) for (const GkJ *q = f->kid; q; q = q->next) { gk_ref(x, I, q->key, P, "items"); if (q->t != 'n' || q->d < 1) gk_fail(x, "use 1 or more", "%s.from.%s: bad amount", P, q->key); }
        gk_ref(x, I, out, P, "items"); GkJ *e = gkj_sub(a, R, k->key, 'o'); gkj_put(e, "from", gk_nums(x, f, P), a); gkj_sets(a, e, "item", out); gkj_seti(a, e, "n", gk_round(gk_get(x, k, P, "n", 1, 1, 999)));
    }
    GkJ *S = gkj_sub(a, def, "shops", 'o'); v = gk_obj(x, in, "", "shops");
    if (v) for (const GkJ *k = v->kid; k; k = k->next) {
        snprintf(P, sizeof P, "shops.%.40s", k->key); gk_known(x, k, P, "name|stock|markup|payout|swing|restock"); GkJ *e = gkj_sub(a, S, k->key, 'o'); const GkJ *st = gk_obj(x, k, P, "stock");
        gkj_sets(a, e, "name", gk_str(k, "name", k->key)); gkj_put(e, "stock", gk_nums(x, st, P), a); if (st) for (const GkJ *q = st->kid; q; q = q->next) gk_ref(x, I, q->key, P, "items");
        const double mk = gk_get(x, k, P, "markup", 100, 1, 10000), py = gk_get(x, k, P, "payout", 50, 0, 10000);
        if (py > mk) gk_fail(x, "keep payout below markup, for example 50 and 100", "%s: payout %g is above markup %g, so buying and selling gives free money", P, py, mk);
        gkj_seti(a, e, "markup", gk_round(mk)); gkj_seti(a, e, "payout", gk_round(py)); gkj_seti(a, e, "swing", gk_round(gk_get(x, k, P, "swing", 20, 0, 90))); gkj_seti(a, e, "restock", gk_sec(gk_get(x, k, P, "restock", 30, 0, 36000)));
    }

    /* niveis e habilidades */
    const GkJ *pr = gk_obj(x, in, "", "progress"), *sk = gk_obj(x, in, "", "skills"); gk_known(x, pr, "progress", "levels|first|growth|grow");
    const int lv = (int)gk_get(x, pr, "progress", "levels", pr ? 10 : 1, 1, 200); double need = gk_get(x, pr, "progress", "first", 20, 1, 1e6), sum = 0; const double gr = gk_get(x, pr, "progress", "growth", 140, 100, 400);
    GkJ *X = gkj_sub(a, def, "xp", 'a'); for (int i = 1; i < lv; i++) { sum += floor(need + 0.5); if (sum > 2e9) { gk_fail(x, "use fewer levels or \"growth\": 130", "progress: level %d needs more experience than fits", i + 1); break; } gkj_put(X, NULL, gkj_num(a, sum), a); need = need * gr / 100; }
    { const GkJ *g = gk_obj(x, pr, "progress", "grow"); GkJ *w = gkj_sub(a, def, "grow", 'o'); if (g) gkj_put(def, "grow", gk_nums(x, g, "progress.grow"), a); else if (pr) { gkj_seti(a, w, "hp", gk_round(hp / 6 < 1 ? 1 : hp / 6)); gkj_seti(a, w, "atk", gk_round(power / 8 < 1 ? 1 : power / 8)); } }
    GkJ *K = gkj_sub(a, def, "skills", 'o');
    if (sk) for (const GkJ *k = sk->kid; k; k = k->next) {
        snprintf(P, sizeof P, "skills.%.40s", k->key); gk_known(x, k, P, "name|cost|level|needs|mod"); GkJ *e = gkj_sub(a, K, k->key, 'o'), *n = gk_list(x, gkj_get(k, "needs"));
        gkj_sets(a, e, "name", gk_str(k, "name", k->key)); gkj_seti(a, e, "cost", gk_round(gk_get(x, k, P, "cost", 1, 0, 100))); gkj_seti(a, e, "level", gk_round(gk_get(x, k, P, "level", 1, 1, 200)));
        for (const GkJ *q = n->kid; q; q = q->next) gk_ref(x, sk, q->t == 's' ? q->s : "?", P, "skills");
        gkj_put(e, "needs", n, a); gkj_put(e, "mod", gk_nums(x, gk_obj(x, k, P, "mod"), P), a);
        if (gk_get(x, k, P, "level", 1, 1, 200) > lv) gk_fail(x, "raise progress.levels or lower the level of the skill", "%s: asks for level %g, but the game stops at %d", P, gk_get(x, k, P, "level", 1, 1, 200), lv);
        if (!x->error[0] && gk_cycle(sk, k, 0)) gk_fail(x, "remove one of the \"needs\"", "%s: the skills need each other in a circle", P);
    }

    /* coisas */
    GkA *ba = a; char e2[200]; GkJ *brains = gkj_parse(ba, gk_brains_text(), e2, sizeof e2); const GkJ *th = gk_obj(x, in, "", "things"); GkJ *T = gkj_sub(a, def, "things", 'o');
    if (!brains) { gk_fail(x, "build with build.sh", "brains.json: %s", e2); return NULL; }
    if (!th && !gkj_get(in, "win") && !gkj_get(in, "waves") && !grid && strcmp(kind, "arena")) th = gkj_parse(ba, "{\"exit\":{\"role\":\"goal\"}}", e2, sizeof e2);      /* pedido minimo: chegar a saida ja e um jogo */
    if (th) for (const GkJ *k = th->kid; k; k = k->next) {
        snprintf(P, sizeof P, "things.%.40s", k->key); const char *role = gk_str(k, "role", ""); int r = 0; while (r < GR_N && strcmp(role, GK_ROLE[r])) r++;
        if (r == GR_N) { gk_fail(x, "use collect, key, door, enemy, hazard, heal, boost, goal, npc, shop, chest, checkpoint, spawn, block or target", "%s.role: unknown \"%.40s\"", P, role); return NULL; }
        GkJ *e = gkj_sub(a, T, k->key, 'o'); gkj_sets(a, e, "role", role); gkj_sets(a, e, "name", gk_str(k, "name", k->key));
        gkj_seti(a, e, "money", gk_round(gk_get(x, k, P, "money", 0, 0, 1e6))); gkj_seti(a, e, "score", gk_round(gk_get(x, k, P, "score", r == GR_COLLECT ? 10 : r == GR_ENEMY ? 25 : 0, 0, 1e6)));
        const GkJ *look = gkj_get(k, "look"); gkj_sets(a, e, "color", gk_str(look, "color", gk_str(k, "color", "")));
        if (r != GR_ENEMY) gk_known(x, k, P, "role|name|count|symbol|look|color|money|score|item|needs|heal|damage|effect|talk|shop|loot|rolls|sound");
        if (r == GR_COLLECT) { const char *i = gk_str(k, "item", ""); if (*i) gk_ref(x, I, i, P, "items"); gkj_sets(a, e, "item", i); }
        if (r == GR_DOOR) { const char *n = gk_str(k, "needs", ""); if (gk_ref(x, th, n, P, "things") && strcmp(gk_str(gkj_get(th, n), "role", ""), "key")) gk_fail(x, "point \"needs\" to a thing with role key", "%s.needs: \"%.40s\" is not a key", P, n); gkj_sets(a, e, "needs", n); }
        if (r == GR_HAZARD) gkj_seti(a, e, "damage", gk_round(gk_get(x, k, P, "damage", hp / 5 < 1 ? 1 : hp / 5, 0, 1e6)));
        if (r == GR_HEAL) gkj_seti(a, e, "heal", gk_round(gk_get(x, k, P, "heal", hp / 3 < 1 ? 1 : hp / 3, 1, 1e6)));
        if (r == GR_BOOST) { const char *f = gk_str(k, "effect", ""); if (*f) gk_ref(x, E, f, P, "effects"); else { f = "boost"; if (!gkj_get(E, f)) { GkJ *b = gkj_sub(a, E, f, 'o'); gkj_seti(a, b, "damage", 0); gkj_seti(a, b, "every", 60); gkj_seti(a, b, "time", 300); gkj_seti(a, b, "speed", 150); gkj_seti(a, b, "stun", 0); } } gkj_sets(a, e, "effect", f); }
        if (r == GR_NPC) { const char *t = gk_str(k, "talk", k->key); gk_ref(x, gkj_get(in, "talks"), t, P, "talks"); gkj_sets(a, e, "talk", t); }
        if (r == GR_SHOP) { const char *t = gk_str(k, "shop", k->key); gk_ref(x, S, t, P, "shops"); gkj_sets(a, e, "shop", t); }
        if (r == GR_CHEST) { gkj_put(e, "loot", gk_loot(x, gkj_get(k, "loot"), I, P), a); gkj_seti(a, e, "rolls", gkj_get(k, "loot") ? gk_round(gk_get(x, k, P, "rolls", 1, 0, 50)) : 0); }
        if (r == GR_ENEMY) {
            gk_known(x, k, P, "role|name|count|symbol|look|color|money|score|move|brain|speed|health|power|defense|resist|attack|touch|sight|fov|hearing|memory|xp|loot|size|fly|jump|sound");
            const char *mv = gk_str(k, "move", "chase"); const GkJ *br = gkj_get(k, "brain"); if (br && br->t == 's') { mv = br->s; br = NULL; }
            if (!br && gk_ref(x, brains, mv, P, "the built-in moves")) br = gkj_get(brains, mv);
            if (!br) return NULL;
            gk_brain(x, br, P); const int swarm = !strcmp(mv, "swarm"), fly = gk_get(x, k, P, "fly", 0, 0, 1) != 0; const double sz = gk_get(x, k, P, "size", 0.65, 0.2, 0.95), sp = gk_get(x, k, P, "speed", 2.2, 0, 30);
            GkJ *q = gkj_sub(a, e, "size", 'a'); gkj_put(q, NULL, gkj_num(a, (double)gk_pos(sz)), a); gkj_put(q, NULL, gkj_num(a, (double)gk_pos(sz)), a);
            q = gkj_sub(a, e, "stats", 'o'); const double fhp = gk_get(x, k, P, "health", power * 2, 1, 1e7), fp = gk_get(x, k, P, "power", hp * 0.27 < 1 ? 1 : hp * 0.27, 0, 1e6);
            #define GK_HARD(v) (gk_round((v) * hardness / 100) < 1 ? 1 : gk_round((v) * hardness / 100))
            gkj_seti(a, q, "hp", GK_HARD(fhp)); gkj_seti(a, q, "atk", fp > 0 ? GK_HARD(fp) : 0); gkj_seti(a, q, "def", gk_round(gk_get(x, k, P, "defense", 0, 0, 1e6))); gkj_put(q, "resist", gk_nums(x, gk_obj(x, k, P, "resist"), P), a);
            gkj_seti(a, e, "speed", gk_vel(sp)); gkj_seti(a, e, "accel", gk_acc(30)); gkj_seti(a, e, "fly", fly);
            { const double t0 = gk_get(x, k, P, "touch", !strcmp(mv, "shoot") ? 0 : 1, 0, 1e6); gkj_seti(a, e, "touch", t0 == 0 ? 0 : t0 == 1 ? (long)gk_ctl_int(q, "atk") : gk_round(t0)); }
            gk_attack(x, A, gkj_get(k, "attack"), k->key, P, !strcmp(mv, "shoot") ? "shot" : "melee", 100, 1.2, 0.35, E, cb); gkj_put(e, "attack", gkj_copy(a, gkj_get(A, k->key)), a);
            q = gkj_sub(a, e, "sense", 'o'); gkj_seti(a, q, "sight", gk_pos(gk_get(x, k, P, "sight", 7, 0, 200))); const long fov = gk_round(gk_get(x, k, P, "fov", 120, 0, 360) / 30) * 30; gkj_seti(a, q, "fov", fov);
            gkj_seti(a, q, "near", gk_pos(1.5)); gkj_seti(a, q, "hearing", gk_pos(gk_get(x, k, P, "hearing", 1, 0, 100))); gkj_seti(a, q, "memory", gk_sec(gk_get(x, k, P, "memory", 3, 0, 600)) / 8 + 1); gkj_seti(a, q, "all", swarm);
            gkj_put(e, "brain", gkj_copy(a, br), a); gkj_seti(a, e, "xp", gk_round(gk_get(x, k, P, "xp", 5, 0, 1e6))); gkj_put(e, "loot", gk_loot(x, gkj_get(k, "loot"), I, P), a);
            if (side) { GkJ *co = gkj_new(a, 'o'); gkj_seti(a, co, "jump", gk_round(gk_get(x, k, P, "jump", 1.5, 0, 10))); q = gk_control(x, NULL, co, 1, sp); gkj_seti(a, q, "cut", 100); gkj_seti(a, q, "coyote", 1); gkj_seti(a, q, "buffer", 1); gkj_put(e, "control", q, a); }
            if (gkj_get(I, k->key)) gk_fail(x, "give the enemy another name", "%s: an item has the same name", P);
        }
    }
    if (x->error[0]) return NULL;

    /* missoes e conversas */
    const GkJ *qs = gk_obj(x, in, "", "quests"), *tk = gk_obj(x, in, "", "talks"); GkJ *Q = gkj_sub(a, def, "quests", 'o'), *D = gkj_sub(a, def, "talks", 'o'), *W = gkj_sub(a, def, "waves", 'a');
    v = gkj_get(in, "waves"); if (v && v->t == 'a') for (const GkJ *k = v->kid; k; k = k->next) {
        GkJ *l = gkj_new(a, 'a'); if (k->t != 'o' || !k->kid) { gk_fail(x, "write \"waves\": [{\"slime\": 3}, {\"slime\": 5}]", "waves: each wave is an object of enemy names and amounts"); break; }
        for (const GkJ *q = k->kid; q; q = q->next) { if (!gk_ref(x, T, q->key, "waves", "things")) break; if (strcmp(gk_str(gkj_get(T, q->key), "role", ""), "enemy") || q->t != 'n' || q->d < 1 || q->d > 200) { gk_fail(x, "use an enemy and 1 to 200", "waves: bad entry \"%s\"", q->key); break; } GkJ *z = gkj_new(a, 'a'); gkj_put(z, NULL, gkj_str(a, q->key), a); gkj_put(z, NULL, gkj_num(a, floor(q->d)), a); gkj_put(l, NULL, z, a); }
        gkj_put(W, NULL, l, a);
    }
    if (qs) for (const GkJ *k = qs->kid; k; k = k->next) {
        snprintf(P, sizeof P, "quests.%.40s", k->key); gk_known(x, k, P, "name|goals|needs|auto|give"); GkJ *e = gkj_sub(a, Q, k->key, 'o'), *n = gk_list(x, gkj_get(k, "needs")), *g = gkj_new(a, 'a');
        gkj_sets(a, e, "name", gk_str(k, "name", k->key)); for (const GkJ *q = n->kid; q; q = q->next) gk_ref(x, qs, q->t == 's' ? q->s : "?", P, "quests"); gkj_put(e, "needs", n, a);
        if (!x->error[0] && gk_cycle(qs, k, 0)) gk_fail(x, "remove one of the \"needs\"", "%s: the quests need each other in a circle", P);
        gkj_seti(a, e, "auto", gk_get(x, k, P, "auto", !gk_mentions(tk, "quest", k->key), 0, 1) != 0); const GkJ *gl = gkj_get(k, "goals");
        for (const GkJ *q = gl ? gl->kid : NULL; q; q = q->next) {      /* {"kill": "slime", "n": 3} */
            const GkJ *w = q->t == 'o' ? q->kid : NULL; while (w && !gk_in("kill|collect|talk|reach", w->key)) w = w->next;
            if (!w || w->t != 's') { gk_fail(x, "write \"goals\": [{\"kill\": \"slime\", \"n\": 3}]", "%s.goals: use kill, collect, talk or reach", P); break; }
            const int item = !strcmp(w->key, "collect") && gkj_get(I, w->s); if (!strcmp(w->key, "talk")) gk_ref(x, tk, w->s, P, "talks"); else if (!item) gk_ref(x, T, w->s, P, "things");
            if (item && !gk_source(in, def, w->s)) gk_fail(x, "put it in a loot, a shop, a recipe or a chest", "%s: nothing in the game gives \"%s\"", P, w->s);
            if (!strcmp(w->key, "kill") && !gkj_get(in, "maps") && gkj_get(gkj_get(th, w->s), "count") && gk_ctl_int(gkj_get(th, w->s), "count") == 0 && !W->kid) gk_fail(x, "give it a \"count\"", "%s: there is no \"%s\" to kill", P, w->s);
            GkJ *z = gkj_new(a, 'o'); gkj_sets(a, z, "do", w->key); gkj_sets(a, z, "what", w->s); gkj_seti(a, z, "n", gk_round(gk_get(x, q, P, "n", 1, 1, 100000))); gkj_put(g, NULL, z, a);
        }
        if (!g->kid) gk_fail(x, "write \"goals\": [{\"kill\": \"slime\", \"n\": 3}]", "%s: needs goals", P);
        gkj_put(e, "goals", g, a); gkj_put(e, "give", gk_does(x, gkj_get(k, "give"), in, P), a);
    }
    if (tk) for (const GkJ *k = tk->kid; k; k = k->next) {
        snprintf(P, sizeof P, "talks.%.40s", k->key); gk_known(x, k, P, "name|start|nodes"); const GkJ *nodes = gk_obj(x, k, P, "nodes"); if (!nodes || !nodes->kid) { gk_fail(x, "write {\"nodes\": {\"hello\": {\"text\": \"Hi.\", \"say\": [{\"text\": \"Bye.\"}]}}}", "%s: needs nodes", P); break; }
        GkJ *e = gkj_sub(a, D, k->key, 'o'), *N; const char *start = gk_str(k, "start", nodes->kid->key); gk_ref(x, nodes, start, P, "nodes"); gkj_sets(a, e, "name", gk_str(k, "name", k->key)); gkj_sets(a, e, "start", start); N = gkj_sub(a, e, "nodes", 'o');
        for (const GkJ *n = nodes->kid; n; n = n->next) {
            char p2[200]; snprintf(p2, sizeof p2, "%s.%.40s", P, n->key); gk_known(x, n, p2, "text|do|say"); GkJ *z = gkj_sub(a, N, n->key, 'o'), *l = gkj_new(a, 'a'); gkj_sets(a, z, "text", gk_str(n, "text", "")); gkj_put(z, "do", gk_does(x, gkj_get(n, "do"), in, p2), a);
            const GkJ *say = gkj_get(n, "say"); for (const GkJ *s = say ? say->kid : NULL; s; s = s->next) {
                gk_known(x, s, p2, "text|if|do|to|shop"); GkJ *t = gkj_new(a, 'o'); const char *to = gk_str(s, "to", ""), *sh = gk_str(s, "shop", ""); if (*to) gk_ref(x, nodes, to, p2, "nodes"); if (*sh) gk_ref(x, S, sh, p2, "shops");
                const GkJ *c = gkj_get(s, "if"); gk_cond(x, c, in, p2); gkj_sets(a, t, "text", gk_str(s, "text", "...")); gkj_put(t, "if", c && c->t == 'o' ? gkj_copy(a, c) : gkj_new(a, 'o'), a); gkj_put(t, "do", gk_does(x, gkj_get(s, "do"), in, p2), a); gkj_sets(a, t, "to", to); gkj_sets(a, t, "shop", sh); gkj_put(l, NULL, t, a);
            }
            gkj_put(z, "say", l, a);
        }
        if (x->error[0]) break;
        /* no que nenhuma resposta alcanca: texto que o jogador nunca le */
        const char *seen[256]; int ns = 0, done = 0; seen[ns++] = start;
        while (done < ns) { const GkJ *say = gkj_get(gkj_get(N, seen[done++]), "say"); for (const GkJ *s = say->kid; s; s = s->next) { const char *to = gk_str(s, "to", ""); int dup = !*to; for (int i = 0; i < ns; i++) dup |= !strcmp(seen[i], to); if (!dup && ns < 256) seen[ns++] = to; } }
        for (const GkJ *n = N->kid; n; n = n->next) { int ok = 0; for (int i = 0; i < ns; i++) ok |= !strcmp(seen[i], n->key); if (!ok) gk_warn(x, "%s.%s is never reached", P, n->key); }
    }

    /* vitoria: win = condicao que vale no jogo; path = a parte de lugar e coleta, que a prova da fase cobre */
    const GkJ *wi = gk_obj(x, in, "", "win"); GkJ *win = gkj_sub(a, def, "win", 'o'), *path = gkj_sub(a, def, "path", 'o'); const char *goal = NULL;
    for (const GkJ *k = T->kid; k; k = k->next) if (!goal && !strcmp(gk_str(k, "role", ""), "goal")) goal = k->key;
    if (wi) {
        for (const GkJ *k = wi->kid; k; k = k->next) {
            const char *key = k->key;
            if (!strcmp(key, "collect")) { if (k->t == 's' && gk_ref(x, T, k->s, "win", "things")) gkj_sets(a, win, "all", k->s); }
            else gkj_put(win, key, gkj_copy(a, k), a);
        }
        gk_cond(x, win, in, "win");
    } else if (grid) gkj_seti(a, win, "solved", 1);
    else if (goal) gkj_sets(a, win, "reach", goal);
    else if (W->kid || strcmp(kind, "arena") == 0) gkj_seti(a, win, "clear", 1);
    if (!win->kid) gk_fail(x, "add \"things\": {\"exit\": {\"role\": \"goal\"}}, or \"win\": {\"clear\": 1}", "win: the game has no way to be won");
    for (const GkJ *k = win->kid; k; k = k->next) if (gk_in("reach|all|got|n|solved", k->key)) gkj_put(path, k->key, gkj_copy(a, k), a);
    if (!gkj_get(path, "reach") && !gkj_get(path, "solved")) { if (goal) gkj_sets(a, path, "reach", goal); else if (!gkj_get(path, "all") && !gkj_get(path, "got")) gkj_sets(a, path, "reach", "-"); }
    if (x->error[0]) return NULL;

    const GkJ *cam = gk_obj(x, in, "", "camera"); GkJ *C = gkj_sub(a, def, "camera", 'o'); gk_known(x, cam, "camera", "tile|dead|ahead|smooth|shake");
    const long tile = gk_round(gk_get(x, cam, "camera", "tile", 32, 8, 128)); gkj_seti(a, C, "tile", tile); gkj_seti(a, C, "deadX", gk_round(gk_get(x, cam, "camera", "dead", 0.5, 0, 10) * (double)tile)); gkj_seti(a, C, "deadY", gk_round(gk_get(x, cam, "camera", "dead", 0.5, 0, 10) * (double)tile));
    gkj_seti(a, C, "ahead", gk_round(gk_get(x, cam, "camera", "ahead", side ? 2 : 0, 0, 10) * (double)tile)); gkj_seti(a, C, "smooth", gk_round(gk_get(x, cam, "camera", "smooth", 12, 1, 100))); gkj_seti(a, C, "shake", gk_round(gk_get(x, cam, "camera", "shake", 0.3, 0, 3) * (double)tile));
    if (x->error[0]) return NULL;
    { GkS s = {0}; gkj_write(&s, def, -1); uint32_t h = 2166136261u; for (size_t i = 0; i < s.n; i++) h = (h ^ (uint8_t)s.p[i]) * 16777619u; free(s.p); gkj_put(def, "hash", gkj_num(a, h), a); }      /* a gravacao de outro jogo nao carrega neste */
    return def;
}

/* tipos de coisa para o gerador e o resolvedor de fases */
static int gk_kinds(GkCtx *x, const GkJ *in, const GkJ *def, GkKind *k, int max) {
    static const int COUNT[GR_N] = {5, 1, 1, 3, 3, 1, 1, 1, 1, 1, 1, 0, 4, 3, 3}; int n = 0; const GkJ *T = gkj_get(def, "things"), *win = gkj_get(def, "path"), *th = gkj_get(in, "things");
    for (const GkJ *t = T->kid; t; t = t->next) {
        if (n == max) return gk_fail(x, "use fewer kinds of things", "things: more than %d kinds", max) - 1;
        char P[80]; snprintf(P, sizeof P, "things.%.40s", t->key); const GkJ *src = gkj_get(th, t->key); const char *sy = gk_str(src, "symbol", ""); int r = 0; while (strcmp(gk_str(t, "role", ""), GK_ROLE[r])) r++;
        k[n] = (GkKind){t->key, r, -1, (int)gk_get(x, src, P, "count", r == GR_ENEMY && gkj_len(gkj_get(def, "waves")) ? 0 : COUNT[r], 0, 200), 0, *sy ? *sy : t->key[0]};
        if (strchr("#.-P", k[n].symbol)) return gk_fail(x, "choose a letter other than P", "%s.symbol: \"%c\" already has a meaning", P, k[n].symbol) - 1;
        const char *all = gk_str(win, "all", gk_str(win, "got", "")); if (r == GR_COLLECT && !strcmp(all, t->key)) k[n].must = 1;
        n++;
    }
    for (int i = 0; i < n; i++) if (k[i].role == GR_DOOR) { const char *id = gk_str(gkj_get(T, k[i].id), "needs", ""); for (int j = 0; j < n; j++) if (!strcmp(k[j].id, id)) k[i].needs = j; }
    return n;
}
