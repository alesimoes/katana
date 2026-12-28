/* ---------- studio/game/balance.c: balanceamento por simulacao ----------
 * Joga a campanha inteira muitas vezes com o dano de verdade (sim.c): cada inimigo de cada fase, experiencia, niveis, dinheiro, curas e vidas.
 * Tres jogadores de mentira (cuidadoso, medio, afobado) erram e apanham em proporcoes fixas. E um modelo de duelos, sem mapa nem posicao:
 * serve para experiencia, dinheiro e extremos; quem mede a dificuldade e data/studio/game/web/playtest.js, com as regras e o mapa de verdade. */
#define GK_PLAYERS 3
static const char *const GK_WHO[GK_PLAYERS] = {"careful", "average", "careless"};
static const int GK_HITS[GK_PLAYERS] = {90, 78, 62}, GK_TAKES[GK_PLAYERS] = {28, 45, 68};      /* % dos golpes do jogador que acertam; % dos golpes do inimigo que o acertam */
typedef struct { const char *id; int hp, atk, def, xp, money, touch, wait; GkHit hit; const GkJ *loot; } GkFoe;
typedef struct { int hp, atk, def, ghp, gatk, gdef, wait, lives, money, nxp, safe; int xp[200]; GkHit hit; } GkHero;
typedef struct { int nf, nl; GkFoe f[64]; GkHero h; int count[40][64], heals[40], heal, gold[40]; const GkJ *def; } GkGame;
typedef struct { double win, level, money, ttk[64], loss[64], stage[40]; } GkScore;

static GkHit gk_hit(const GkJ *a, int *wait) { *wait = gk_ctl_int(a, "wait") + gk_ctl_int(a, "windup"); if (*wait < 1) *wait = 1; const int n = gk_ctl_int(a, "count"); return (GkHit){gk_ctl_int(a, "power") * (n > 1 ? (n + 1) / 2 : 1), gk_ctl_int(a, "vary"), gk_ctl_int(a, "crit"), gk_ctl_int(a, "critBy")}; }
static void gk_game(GkGame *g, const GkJ *def, const GkJ *levels) {
    memset(g, 0, sizeof *g); g->def = def; GkHero *h = &g->h; const GkJ *b = gkj_get(def, "base"), *w = gkj_get(def, "grow");
    h->hp = gk_ctl_int(b, "hp"); h->atk = gk_ctl_int(b, "atk"); h->def = gk_ctl_int(b, "def"); h->ghp = gk_ctl_int(w, "hp"); h->gatk = gk_ctl_int(w, "atk"); h->gdef = gk_ctl_int(w, "def");
    h->lives = gk_ctl_int(def, "lives"); h->money = gk_ctl_int(def, "money"); h->safe = gk_ctl_int(def, "safe"); h->hit = gk_hit(gkj_get(gkj_get(def, "attacks"), "player"), &h->wait); for (const GkJ *k = gkj_get(def, "xp")->kid; k && h->nxp < 200; k = k->next) h->xp[h->nxp++] = (int)k->d;
    for (const GkJ *t = gkj_get(def, "things")->kid; t; t = t->next) if (!strcmp(gk_str(t, "role", ""), "enemy") && g->nf < 64) {
        GkFoe *f = &g->f[g->nf++]; const GkJ *s = gkj_get(t, "stats"); f->id = t->key; f->hp = gk_ctl_int(s, "hp"); f->atk = gk_ctl_int(s, "atk"); f->def = gk_ctl_int(s, "def"); f->xp = gk_ctl_int(t, "xp"); f->money = gk_ctl_int(t, "money"); f->touch = gk_ctl_int(t, "touch"); f->hit = gk_hit(gkj_get(t, "attack"), &f->wait); f->loot = gkj_get(t, "loot"); if (f->touch && h->safe > 0 && h->safe < f->wait) f->wait = h->safe + 12;      /* encostado, machuca assim que o jogador volta a poder apanhar */
    }
    for (const GkJ *l = levels->kid; l && g->nl < 40; l = l->next, g->nl++) {
        for (const GkJ *t = gkj_get(l, "things")->kid; t; t = t->next) { const char *id = gk_str(t, "id", ""); const GkJ *d = gkj_get(gkj_get(def, "things"), id); if (!strcmp(gk_str(d, "role", ""), "heal")) { g->heals[g->nl]++; g->heal = gk_ctl_int(d, "heal"); } g->gold[g->nl] += gk_ctl_int(d, "money") * (strcmp(gk_str(d, "role", ""), "enemy") != 0); for (int i = 0; i < g->nf; i++) if (!strcmp(g->f[i].id, id)) g->count[g->nl][i]++; }
        for (const GkJ *v = gkj_get(def, "waves")->kid; v; v = v->next) for (const GkJ *q = v->kid; q; q = q->next) for (int i = 0; i < g->nf; i++) if (!strcmp(g->f[i].id, q->kid->s)) g->count[g->nl][i] += (int)q->last->d;
    }
}
/* uma campanha; devolve a fase em que acabou (nl = venceu) */
static int gk_campaign(const GkGame *g, int who, uint32_t *s, GkScore *sc, long *nf, long *lost) {
    const GkHero *h = &g->h; int level = 1, xp = 0, hp = h->hp, lives = h->lives, money = h->money, potions = 0, heal = 0;
    for (int st = 0; st < g->nl; st++) {
        int left[64], total = 0, ground = g->heals[st]; for (int i = 0; i < g->nf; i++) total += left[i] = g->count[st][i];
        while (total > 0) {
            int r = gk_int(s, total), i = 0; while (r >= left[i]) r -= left[i++]; left[i]--; total--;
            const GkFoe *f = &g->f[i]; int fh = f->hp, t = 0, pw = 0, fw = f->wait / 2, safe = 0;
            while (fh > 0 && t < 60 * 120) {
                t++; if (safe > 0) safe--;
                if (--pw <= 0) { pw = h->wait; if (gk_int(s, 100) < GK_HITS[who]) fh -= gk_damage(s, h->atk + h->gatk * (level - 1), f->def, &h->hit, 0); }
                if (fh > 0 && --fw <= 0) { fw = f->wait; if (!safe && gk_int(s, 100) < GK_TAKES[who] && (f->hit.power || f->touch)) { const GkHit touch = {100, 0, 0, 100}; const int d = gk_damage(s, f->atk, h->def + h->gdef * (level - 1), f->hit.power ? &f->hit : &touch, 0); hp -= d; safe = h->safe; lost[i] += d; } }
                if (hp <= 0) { if (--lives <= 0) return st; hp = h->hp + h->ghp * (level - 1); }
            }
            sc->ttk[i] += t; nf[i]++; xp += f->xp; money += f->money;
            while (level - 1 < h->nxp && xp >= h->xp[level - 1]) { level++; hp = h->hp + h->ghp * (level - 1); }
            if (f->loot && f->loot->kid) { int sum = 0, q; for (const GkJ *l = f->loot->kid; l; l = l->next) sum += (int)l->kid->d; if (sum > 0) { q = gk_int(s, sum); for (const GkJ *l = f->loot->kid; l; l = l->next) { q -= (int)l->kid->d; if (q < 0) { const GkJ *it = gkj_get(gkj_get(g->def, "items"), l->kid->next->s); const int hh = gk_ctl_int(it, "heal"); if (hh) { potions += (int)l->kid->next->next->d; heal = hh; } break; } } } }
            const int max = h->hp + h->ghp * (level - 1);
            while (hp * 100 < max * 55 && (ground > 0 || potions > 0)) { int v; if (ground > 0) { ground--; v = g->heal; } else { potions--; v = heal; } hp = hp + v < max ? hp + v : max; }
        }
        money += g->gold[st] * 7 / 10; sc->stage[st]++;      /* acha uns 70% do dinheiro espalhado */
    }
    sc->level += level; sc->money += money; return g->nl;
}
static GkScore gk_score(const GkGame *g, int who, int runs, uint32_t seed) {
    GkScore sc; memset(&sc, 0, sizeof sc); long nf[64] = {0}, lost[64] = {0}; int won = 0; uint32_t s = seed;
    for (int i = 0; i < runs; i++) won += gk_campaign(g, who, &s, &sc, nf, lost) == g->nl;
    for (int i = 0; i < g->nf; i++) if (nf[i]) { sc.ttk[i] /= 60.0 * (double)nf[i]; sc.loss[i] = (double)lost[i] * 100 / (double)nf[i] / g->h.hp; }
    for (int i = 0; i < g->nl; i++) sc.stage[i] = sc.stage[i] * 100 / runs;
    if (won) { sc.level /= won; sc.money /= won; }
    sc.win = won * 100.0 / runs; return sc;
}
static double gk_r1(double v) { return floor(v * 10 + 0.5) / 10; }
static GkJ *gk_balance(GkCtx *x, const GkJ *in, const GkJ *def, const GkJ *levels, int runs, uint32_t seed) {
    GkA *a = &x->a; static GkGame g; gk_game(&g, def, levels); GkJ *o = gkj_new(a, 'o'), *t, *w = gkj_new(a, 'a'); char b[300]; int foes = 0; for (int l = 0; l < g.nl; l++) for (int i = 0; i < g.nf; i++) foes += g.count[l][i];
    gkj_seti(a, o, "runs", runs); GkScore sc[GK_PLAYERS]; t = gkj_sub(a, o, "win_rate", 'o');
    for (int p = 0; p < GK_PLAYERS; p++) { sc[p] = gk_score(&g, p, runs, seed + (uint32_t)p); gkj_put(t, GK_WHO[p], gkj_num(a, gk_r1(sc[p].win)), a); }
    const char *dif = gk_str(in, "difficulty", "normal"); const int lo = !strcmp(dif, "easy") ? 85 : !strcmp(dif, "hard") ? 40 : 65, hi = !strcmp(dif, "easy") ? 100 : !strcmp(dif, "hard") ? 70 : 90;
    t = gkj_sub(a, o, "band", 'a'); gkj_put(t, NULL, gkj_num(a, lo), a); gkj_put(t, NULL, gkj_num(a, hi), a);
    t = gkj_sub(a, o, "stages", 'a'); for (int l = 0; l < g.nl; l++) gkj_put(t, NULL, gkj_num(a, gk_r1(sc[1].stage[l])), a);
    t = gkj_sub(a, o, "foes", 'o'); for (int i = 0; i < g.nf; i++) { GkJ *f = gkj_sub(a, t, g.f[i].id, 'o'); gkj_put(f, "seconds_to_kill", gkj_num(a, gk_r1(sc[1].ttk[i])), a); gkj_put(f, "health_lost_percent", gkj_num(a, gk_r1(sc[1].loss[i])), a); if (sc[1].ttk[i] > 15) { snprintf(b, sizeof b, "%.40s takes %.0f s to kill: lower its health", g.f[i].id, sc[1].ttk[i]); gkj_put(w, NULL, gkj_str(a, b), a); } }
    gkj_put(o, "level_at_end", gkj_num(a, gk_r1(sc[1].level)), a); gkj_put(o, "money_at_end", gkj_num(a, gk_r1(sc[1].money)), a);

    /* economia: dinheiro de graca e coisas que ninguem consegue comprar */
    const GkJ *S = gkj_get(def, "shops"), *I = gkj_get(def, "items"), *R = gkj_get(def, "recipes");
    #define GK_SELL(id) ({ double m_ = 0; for (const GkJ *q_ = S->kid; q_; q_ = q_->next) { const double v_ = gk_ctl_int(gkj_get(I, id), "price") * (double)gk_ctl_int(q_, "payout") * (100 + (gkj_get(gkj_get(q_, "stock"), id) ? gk_ctl_int(q_, "swing") : 0)) / 10000; if (v_ > m_) m_ = v_; } m_; })
    #define GK_BUY(id) ({ double m_ = 1e18; for (const GkJ *q_ = S->kid; q_; q_ = q_->next) if (gkj_get(gkj_get(q_, "stock"), id)) { const double v_ = gk_ctl_int(gkj_get(I, id), "price") * (double)gk_ctl_int(q_, "markup") / 100; if (v_ < m_) m_ = v_; } m_; })
    for (const GkJ *k = I->kid; k; k = k->next) {
        const double buy = GK_BUY(k->key), sell = GK_SELL(k->key); int shops = 0; for (const GkJ *q = S->kid; q; q = q->next) shops++;
        if (shops > 1 && buy < sell) { snprintf(b, sizeof b, "free money: %.40s costs %.0f in one shop and sells for up to %.0f in another", k->key, buy, sell); gkj_put(w, NULL, gkj_str(a, b), a); }
        if (buy < 1e17 && foes && sc[1].win > 0 && buy > 3 * (sc[1].money > 0 ? sc[1].money : 1)) { snprintf(b, sizeof b, "%.40s costs %.0f, but a player ends the game with about %.0f", k->key, buy, sc[1].money); gkj_put(w, NULL, gkj_str(a, b), a); }
    }
    for (const GkJ *r = R->kid; r; r = r->next) { double cost = 0; for (const GkJ *f = gkj_get(r, "from")->kid; f; f = f->next) cost += f->d * GK_BUY(f->key); const double gain = gk_ctl_int(r, "n") * GK_SELL(gk_str(r, "item", "")); if (cost < gain) { snprintf(b, sizeof b, "free money: recipe %.40s uses %.0f of bought parts and sells for up to %.0f", r->key, cost, gain); gkj_put(w, NULL, gkj_str(a, b), a); } }
    for (const GkJ *k = gkj_get(def, "skills")->kid; k; k = k->next) if (foes && sc[1].win > 0 && gk_ctl_int(k, "level") > sc[1].level + 0.5) { snprintf(b, sizeof b, "skill %.40s needs level %d, but the game ends near level %.0f: give more xp or lower it", k->key, gk_ctl_int(k, "level"), sc[1].level); gkj_put(w, NULL, gkj_str(a, b), a); }
    gkj_put(o, "warnings", w, a); gkj_put(o, "ok", ({ GkJ *v = gkj_new(a, 'b'); v->d = !w->kid; v; }), a);
    return o;
}
