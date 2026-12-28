/* ---------- studio/spec.c: game.json -> descricao completa, com um padrao para tudo e erros que dizem o que por no lugar ---------- */
enum { SK_MAZE, SK_ROOMS, SK_ARENA, SK_PLAT, SK_N };
enum { SR_COLLECT, SR_KEY, SR_DOOR, SR_ENEMY, SR_HAZARD, SR_HEAL, SR_BOOST, SR_GOAL, SPEC_SR_N };
enum { SM_STILL, SM_PATROL, SM_CHASE, SM_FLY, SM_N };
enum { SA_NONE, SA_SHOOT, SA_SWING, SA_N };
enum { SD_EASY, SD_NORMAL, SD_HARD, SD_FIXED, SD_N };
static const char *const ST_KIND[] = {"maze", "rooms", "arena", "platformer", NULL}, *const ST_ROLE[] = {"collect", "key", "door", "enemy", "hazard", "heal", "boost", "goal", NULL},
    *const ST_MOVE[] = {"still", "patrol", "chase", "fly", NULL}, *const ST_ATT[] = {"none", "shoot", "swing", NULL}, *const ST_DIFF[] = {"easy", "normal", "hard", "fixed", NULL};
#define ST_THINGS 24
typedef struct { char id[32], needs[32], sym; int role, move, count; double speed, amount, health; const StJ *look; } StThing;
typedef struct {
    char title[80]; int kind, levels, w, h, diff; uint64_t seed;
    double speed, jump, health; int attack; const StJ *look;
    StThing th[ST_THINGS]; int n;
    uint32_t collect, defeat; int reach; double survive, limit;      /* vitoria: mascaras de coisas, a coisa a alcancar (-1), segundos */
    const StJ *maps, *colors, *sounds;
} StGame;
typedef struct { StB err, warn, next; int bad; } StSay;      /* o que esta errado e o que fazer: so o primeiro `next` vale */

__attribute__((format(printf, 3, 4))) static void ss_bad(StSay *s, const char *next, const char *f, ...) {
    char t[400]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a);
    if (s->bad++ < 6) sb_f(&s->err, "error: %s\n", t);
    if (!s->next.n) sb_s(&s->next, next);
}
static int ss_pick(const char *const *v, const char *s) { for (int i = 0; v[i]; i++) if (!strcmp(v[i], s)) return i; return -1; }
static void ss_list(const char *const *v, char *o, size_t cap) { size_t n = 0; o[0] = 0; for (int i = 0; v[i] && n < cap; i++) n += (size_t)snprintf(o + n, cap - n, "%s%s", i ? ", " : "", v[i]); }
static int ss_enum(StSay *s, const StJ *o, const char *where, const char *key, const char *const *v, int def) {
    const StJ *j = sj_get(o, key); if (!j) return def;
    const int i = j->t == SJ_STR ? ss_pick(v, j->s) : -1; if (i >= 0) return i;
    char l[200], n[300]; ss_list(v, l, sizeof l); snprintf(n, sizeof n, "set %s%s to one of: %s", where, key, l);
    ss_bad(s, n, "%s%s has a value that does not exist%s%.40s%s; it can be %s", where, key, j->t == SJ_STR ? ": \"" : "", j->t == SJ_STR ? j->s : "", j->t == SJ_STR ? "\"" : "", l);
    return def;
}
static double ss_num(StSay *s, const StJ *o, const char *where, const char *key, double lo, double hi, double def) {
    const StJ *j = sj_get(o, key); if (!j) return def;
    if (j->t == SJ_NUM && j->n >= lo && j->n <= hi) return j->n;
    char n[200]; snprintf(n, sizeof n, "set %s%s to a number from %g to %g, for example %g", where, key, lo, hi, def);
    ss_bad(s, n, "%s%s must be a number from %g to %g", where, key, lo, hi);
    return def;
}
static void ss_known(StSay *s, const StJ *o, const char *where, const char *list) {      /* chave que ninguem le: aviso, nao erro */
    if (!o || o->t != SJ_OBJ) return;
    for (const StJ *c = o->kid; c; c = c->next) { char q[64]; snprintf(q, sizeof q, "|%.60s|", c->k); if (!strstr(list, q)) sb_f(&s->warn, "warning: %s%.40s is not a key of the description and was ignored; keys here: %.200s\n", where, c->k, list); }
}
static int ss_find(const StGame *g, const char *id) { for (int i = 0; i < g->n; i++) if (!strcmp(g->th[i].id, id)) return i; return -1; }
/* nomes de coisas em texto ou lista -> mascara; todas precisam ter o papel pedido */
static uint32_t ss_mask(StSay *s, const StGame *g, const StJ *v, const char *key, int role) {
    uint32_t m = 0; char have[300]; size_t hn = 0; have[0] = 0;
    for (int i = 0; i < g->n; i++) if (g->th[i].role == role && hn < sizeof have) hn += (size_t)snprintf(have + hn, sizeof have - hn, "%s\"%s\"", hn ? ", " : "", g->th[i].id);
    for (const StJ *c = v->t == SJ_ARR ? v->kid : v; c; c = v->t == SJ_ARR ? c->next : NULL) {
        const int i = c->t == SJ_STR ? ss_find(g, c->s) : -1;
        if (i >= 0 && g->th[i].role == role) { m |= 1u << i; continue; }
        char n[400]; if (hn) snprintf(n, sizeof n, "set win.%s to %s", key, have); else snprintf(n, sizeof n, "add a thing with \"role\":\"%s\", or remove win.%s", ST_ROLE[role], key);
        ss_bad(s, n, "win.%s names \"%.40s\", which is not a thing with role %s (there %s %s)", key, c->t == SJ_STR ? c->s : "?", ST_ROLE[role], hn ? "is" : "is", hn ? have : "none");
    }
    return m;
}
static int ss_drawn(const StJ *j) { const StJ *m = sj_get(j, "maps"); if (m) for (const StJ *c = m->kid; c; c = c->next) if (c->t == SJ_ARR) return 1; return 0; }      /* ha fase desenhada a mao? */
static const char *stu_default_things(int kind) {
    return kind == SK_ARENA ? "{\"spark\":{\"role\":\"collect\",\"count\":6},\"hunter\":{\"role\":\"enemy\",\"move\":\"chase\",\"count\":2}}"
         : kind == SK_PLAT ? "{\"spark\":{\"role\":\"collect\",\"count\":4},\"crawler\":{\"role\":\"enemy\",\"count\":2},\"thorns\":{\"role\":\"hazard\",\"count\":2},\"beacon\":{\"role\":\"goal\"}}"
         : "{\"spark\":{\"role\":\"collect\",\"count\":4},\"warden\":{\"role\":\"enemy\",\"count\":2},\"beacon\":{\"role\":\"goal\"}}";
}
/* preenche g; `def` guarda as coisas padrao quando a descricao nao traz nenhuma (vive junto com g) */
static int stu_spec(const StJ *j, StGame *g, StJ **def, StSay *s) {
    memset(g, 0, sizeof *g); *def = NULL;
    if (sj_d(j, "format", ST_FORMAT) != ST_FORMAT) ss_bad(s, "remove the key format", "format %g is not known here; this katana writes format %d", sj_d(j, "format", 0), ST_FORMAT);
    ss_known(s, j, "", "|format|title|kind|seed|levels|size|difficulty|player|things|win|time|maps|colors|sounds|about|");
    snprintf(g->title, sizeof g->title, "%s", sj_s(j, "title", "Untitled game"));
    g->kind = ss_enum(s, j, "", "kind", ST_KIND, SK_MAZE); g->diff = ss_enum(s, j, "", "difficulty", ST_DIFF, SD_NORMAL);
    g->seed = (uint64_t)ss_num(s, j, "", "seed", 0, 4e9, 1); g->levels = (int)ss_num(s, j, "", "levels", 1, 20, 3); g->limit = ss_num(s, j, "", "time", 0, 3600, 0);
    static const int DW[SK_N] = {17, 25, 21, 48}, DH[SK_N] = {13, 17, 15, 12}; g->w = DW[g->kind]; g->h = DH[g->kind];
    const StJ *z = sj_get(j, "size");
    if (z) {
        const StJ *a = sj_at(z, 0), *b = sj_at(z, 1);
        if (sj_len(z) != 2 || !a || !b || a->t != SJ_NUM || b->t != SJ_NUM || a->n < 9 || a->n > 120 || b->n < 9 || b->n > 48) { char n[80]; snprintf(n, sizeof n, "set size to [%d, %d]", g->w, g->h); ss_bad(s, n, "size must be [width, height] in metres, width 9 to 120 and height 9 to 48"); }
        else { g->w = (int)a->n; g->h = (int)b->n; if (g->kind == SK_MAZE) { g->w |= 1; g->h |= 1; } if (g->kind == SK_PLAT && g->w < 24) g->w = 24; }
    }
    const StJ *p = sj_get(j, "player"); ss_known(s, p, "player.", "|speed|jump|health|attack|look|");
    const int side = g->kind == SK_PLAT;
    g->speed = ss_num(s, p, "player.", "speed", 1, 15, side ? 5 : 4); g->jump = ss_num(s, p, "player.", "jump", 1, 8, 2.6); g->health = ss_num(s, p, "player.", "health", 1, 20, 3);
    g->attack = ss_enum(s, p, "player.", "attack", ST_ATT, SA_NONE); g->look = sj_get(p, "look"); g->colors = sj_get(j, "colors");
    ss_known(s, g->colors, "colors.", "|wall|floor|sky|"); if (g->colors) for (const StJ *c = g->colors->kid; c; c = c->next) { uint32_t q; if (!stu_color(c->t == SJ_STR ? c->s : NULL, &q)) ss_bad(s, "use six hex digits, for example \"#334455\"", "colors.%.20s must be a color such as \"#334455\"", c->k); }
    const StJ *t = sj_get(j, "things");
    if (!t || (t->t == SJ_OBJ && !t->kid)) { const char *d = stu_default_things(g->kind); t = *def = sj_parse(d, strlen(d), NULL, 0); }
    if (t->t != SJ_OBJ) { ss_bad(s, "write things as an object keyed by name: \"things\":{\"coin\":{\"role\":\"collect\",\"count\":5}}", "things must be an object keyed by name, not a list"); return 0; }
    char used[ST_THINGS + 1] = ""; int nu = 0;
    for (const StJ *c = t->kid; c; c = c->next) {
        char wh[64]; snprintf(wh, sizeof wh, "things.%.31s.", c->k);
        int okid = strlen(c->k) > 0 && strlen(c->k) < 32; for (const char *q = c->k; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || *q == '_')) okid = 0;
        if (!okid || !strcmp(c->k, "player")) { ss_bad(s, "rename it with a-z, 0-9 and _ only, for example \"gold_key\"", "the name \"%.40s\" in things is not valid", c->k); continue; }
        if (c->t != SJ_OBJ) { ss_bad(s, "write it as an object, for example {\"role\":\"collect\",\"count\":5}", "things.%s must be an object", c->k); continue; }
        if (g->n == ST_THINGS) { ss_bad(s, "keep at most 24 kinds of thing", "too many kinds of thing"); break; }
        ss_known(s, c, wh, "|role|move|count|speed|damage|gives|health|needs|symbol|look|about|");
        StThing *h = &g->th[g->n]; snprintf(h->id, sizeof h->id, "%s", c->k); h->look = sj_get(c, "look");
        if (!sj_get(c, "role")) { char l[200], n[300]; ss_list(ST_ROLE, l, sizeof l); snprintf(n, sizeof n, "add \"role\" to things.%s: %s", c->k, l); ss_bad(s, n, "things.%s has no role", c->k); }
        h->role = ss_enum(s, c, wh, "role", ST_ROLE, SR_COLLECT); h->move = ss_enum(s, c, wh, "move", ST_MOVE, SM_PATROL);
        const int one = h->role == SR_KEY || h->role == SR_DOOR || h->role == SR_GOAL;
        h->count = (int)ss_num(s, c, wh, "count", 0, 60, one ? 1 : h->role == SR_COLLECT ? 4 : 2);
        if (one && h->count > 1) { ss_bad(s, "set its count to 1; for more, add another thing with another name", "things.%s: a %s has count 1", c->k, ST_ROLE[h->role]); }
        h->speed = ss_num(s, c, wh, "speed", 0, 12, h->move == SM_CHASE ? g->speed * 0.55 : g->speed * 0.45); h->health = ss_num(s, c, wh, "health", 1, 50, 1);
        h->amount = h->role == SR_BOOST ? ss_num(s, c, wh, "gives", 1, 60, 5) : h->role == SR_HEAL ? ss_num(s, c, wh, "gives", 1, 20, 1) : ss_num(s, c, wh, "damage", 0, 20, 1);
        snprintf(h->needs, sizeof h->needs, "%s", sj_s(c, "needs", ""));
        static const char SYM[] = "*KDE^+BG"; h->sym = SYM[h->role]; const char *y = sj_s(c, "symbol", NULL);
        if (y && (strlen(y) != 1 || strchr("#.P ", *y) || (unsigned char)*y < 33)) ss_bad(s, "use one other character, for example a letter", "things.%s.symbol must be one character other than # . P and space", c->k); else if (y) h->sym = *y;
        if (strchr(used, h->sym)) { if (y || sj_get(j, "maps")) { char n[160]; const char *f = "abcdefghijklmnopqrstuvwxyz"; while (*f && strchr(used, *f)) f++; snprintf(n, sizeof n, "add \"symbol\":\"%c\" to things.%s and use it in the maps", *f ? *f : 'z', c->k); if (ss_drawn(j)) ss_bad(s, n, "two things use the symbol %c in the maps", h->sym); } }
        used[nu++] = h->sym; used[nu] = 0; g->n++;
    }
    for (int i = 0; i < g->n; i++) if (g->th[i].role == SR_DOOR) {
        const int k = ss_find(g, g->th[i].needs); char n[200];
        if (k >= 0 && g->th[k].role == SR_KEY) continue;
        int any = -1; for (int q = 0; q < g->n; q++) if (g->th[q].role == SR_KEY) any = q;
        if (any >= 0 && !g->th[i].needs[0]) { memcpy(g->th[i].needs, g->th[any].id, sizeof g->th[i].needs); continue; }
        if (any >= 0) snprintf(n, sizeof n, "set things.%s.needs to \"%s\"", g->th[i].id, g->th[any].id); else snprintf(n, sizeof n, "add a key, for example \"%s_key\":{\"role\":\"key\"}, and set things.%s.needs to \"%s_key\"", g->th[i].id, g->th[i].id, g->th[i].id);
        ss_bad(s, n, "things.%s is a door and needs a thing with role key; needs is \"%s\"", g->th[i].id, g->th[i].needs);
    }
    g->reach = -1; const StJ *w = sj_get(j, "win");
    if (w && w->t == SJ_OBJ && w->kid) {
        ss_known(s, w, "win.", "|collect|reach|defeat|survive|"); const StJ *v;
        if ((v = sj_get(w, "collect"))) g->collect = ss_mask(s, g, v, "collect", SR_COLLECT);
        if ((v = sj_get(w, "defeat"))) g->defeat = ss_mask(s, g, v, "defeat", SR_ENEMY);
        if ((v = sj_get(w, "reach"))) { const uint32_t m = ss_mask(s, g, v, "reach", SR_GOAL); for (int i = 0; i < g->n; i++) if (m >> i & 1) g->reach = i; }
        g->survive = ss_num(s, w, "win.", "survive", 0, 600, 0);
    } else if (w && w->t != SJ_OBJ) ss_bad(s, "write win as an object, for example {\"reach\":\"exit\"}", "win must be an object with collect, reach, defeat or survive");
    if (!g->collect && !g->defeat && g->reach < 0 && g->survive <= 0 && !s->bad) {      /* sem vitoria escrita: a que as coisas permitem */
        for (int i = 0; i < g->n; i++) { if (g->th[i].role == SR_GOAL) g->reach = i; if (g->th[i].role == SR_COLLECT) g->collect |= 1u << i; }
        if (!g->collect && g->reach < 0) g->survive = 30;
    }
    if (g->defeat && g->attack == SA_NONE && !side) ss_bad(s, "set player.attack to \"shoot\" or \"swing\"", "win.defeat asks to defeat enemies but the player has no attack");
    if (g->defeat && g->attack == SA_NONE && side) for (int i = 0; i < g->n; i++) if (g->defeat >> i & 1 && g->th[i].move == SM_FLY) ss_bad(s, "set player.attack to \"shoot\"", "win.defeat asks to defeat %s, which flies: jumping on it may be impossible", g->th[i].id);
    g->maps = sj_get(j, "maps"); g->sounds = sj_get(j, "sounds");
    if (g->maps && g->maps->t == SJ_OBJ) for (const StJ *c = g->maps->kid; c; c = c->next) if (c->t == SJ_OBJ) for (int a = 0; a < g->n; a++) for (int b = 0; b < a; b++) if (g->th[a].sym == g->th[b].sym) { g->th[a].sym = (char)('a' + a); }      /* fase feita por modulo: o simbolo e so interno */
    if (g->maps && g->maps->t != SJ_OBJ) ss_bad(s, "write maps keyed by the level number: \"maps\":{\"1\":[\"#####\",\"#P.G#\",\"#####\"]}", "maps must be an object keyed by level number");
    else if (g->maps) for (const StJ *c = g->maps->kid; c; c = c->next) if (atoi(c->k) < 1 || atoi(c->k) > g->levels) { char n[100]; snprintf(n, sizeof n, "set levels to at least %d, or use keys from \"1\" to \"%d\" in maps", atoi(c->k), g->levels); ss_bad(s, n, "maps has a level \"%.20s\" and the game has %d", c->k, g->levels); }
    return s->bad == 0;
}
static void stu_catalog(FILE *f) {
    fprintf(f, "Studio describes a game in one object; send only what differs from the defaults. A change is a merge: null removes a key.\n"
        "kind: maze, rooms, arena (from above) | platformer (from the side)\n"
        "title, seed, levels 1-20, size [w,h] in metres, time (seconds, 0 = none), difficulty: easy, normal, hard, fixed (fixed = never rebalance)\n"
        "player: speed, jump (metres, platformer), health, attack: none, shoot, swing; look\n"
        "things: {\"name\": {\"role\": ..., \"count\": n, \"look\": {...}}}\n"
        "  collect | key | door (needs: name of a key) | goal | heal (gives) | boost (gives: seconds of speed) | hazard (damage)\n"
        "  enemy (move: still, patrol, chase, fly; speed, damage, health)\n"
        "win: any of collect (name or list), reach (a goal), defeat (enemies), survive (seconds); all must be met\n"
        "colors: wall, floor, sky as \"#rrggbb\"\n"
        "maps: {\"1\": [\"#######\",\"#P.*.G#\",\"#######\"]} draws a level by hand: # wall, . empty, P player,\n"
        "  collect *, key K, door D, enemy E, hazard ^, heal +, boost B, goal G, or the thing's own \"symbol\"\n"
        "  a level can also be made by a module: {\"2\": {\"kind\": ...}}, with a kind from below that makes levels\n"
        "sounds: {\"collect\": {\"kind\": ...}}, one for each event: music, jump, collect, key, open, hurt, attack, hit, defeat, heal, boost, won, lost\n"
        "look: {\"kind\": ..., \"size\": [x,y,z] in metres, y up}. The parts of a real game are realistic models made elsewhere, taken in by an import kind or by file.\n"
        "  Without look, a thing gets a placeholder shape, good only to test the rules\n");
    fprintf(f, "  placeholders (with \"color\"): %s\n", SM_KINDS);
}
