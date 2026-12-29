/* ---------- studio/director/build.c: do projeto para o jogo ----------
 * dr_compile junta historia, chao e recursos num game.json so, com posicoes em metros ja conferidas; o jogo em Godot e o recurso de FiveM partem dele. */
#if defined(__has_include)
#if __has_include("studio/director/files.inc")
#include "studio/director/files.inc"
#define DR_HAVE_FILES 1
#endif
#endif
#ifndef DR_HAVE_FILES
static const StFile DR_FILES[] = {{0, 0}};
#endif
typedef struct { DrGround *g; char *tried; DrUsed *used; int n; const DrProj *p; } DrLand;      /* o chao de cada lugar, aberto quando alguem precisa */
typedef struct { int place, node, state; double p[3], yaw; } DrAt;      /* state: 0 = por resolver, 1 = em curso, 2 = pronto, 3 = falhou */
static DrLand g_dr_land;
static void dr_land_free(void) { DrLand *l = &g_dr_land; for (int i = 0; i < l->n; i++) dg_free(&l->g[i]); free(l->g); free(l->tried); free(l->used); memset(l, 0, sizeof *l); }
static DrGround *dr_land(DrProj *p, int i) {      /* NULL = o lugar nao tem chao que sirva (o erro ja foi dito) */
    DrLand *l = &g_dr_land; if (l->p != p || l->n != (int)sj_len(p->t[DR_PLACE])) { dr_land_free(); l->p = p; l->n = (int)sj_len(p->t[DR_PLACE]); l->g = dr_new((size_t)l->n, sizeof *l->g); l->tried = dr_new((size_t)l->n, 1); l->used = dr_new((size_t)l->n, sizeof *l->used); }
    if (i < 0 || i >= l->n) return NULL; if (l->tried[i]) return l->g[i].nn ? &l->g[i] : NULL; l->tried[i] = 1;
    const StJ *t = p->t[DR_PLACE]->kid; for (int k = 0; k < i; k++) t = t->next; char glb[4500], cf[100], er[400] = ""; snprintf(glb, sizeof glb, "%s", dr_glb(p, t->k)); snprintf(cf, sizeof cf, "assets/%s/%s.ground", t->k, t->k); const int has = !access(glb, R_OK);
    if (!dr_ground(&l->g[i], has ? glb : NULL, dr_path(p, cf), er, sizeof er)) { DR_ERR(p, "place %s: %s", t->k, er); return NULL; }
    l->used[i].n = 1; for (int k = 0; k < 3; k++) l->used[i].p[0][k] = l->g[i].spawn[k]; return &l->g[i];
}
static const StJ *dr_mapspot_at(const DrProj *p, const char *w, int *place) {      /* ponto com nome que veio no arquivo do lugar */
    char s[48], n[48]; dr_slug(w, s, sizeof s); int i = 0; if (!s[0]) return NULL;
    for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next, i++) { if (access(dr_glb(p, c->k), R_OK)) continue; const DrGround *g = dr_land((DrProj *)p, i); if (g) for (const StJ *q = g->info->kid; q; q = q->next) { dr_slug(q->k, n, sizeof n); if (!strcmp(n, s)) { *place = i; return q; } } }
    return NULL;
}
static int dr_mapspot(const DrProj *p, const char *w) { int i; return dr_mapspot_at(p, w, &i) != NULL; }

typedef struct { DrProj *p; DrAt *t[DR_NTYPE]; int main; } DrWorld;
static const StJ *dr_nth(const DrProj *p, int type, int i) { const StJ *c = p->t[type]->kid; while (c && i--) c = c->next; return c; }
static void dr_take(int place, const double *q) { DrUsed *u = &g_dr_land.used[place]; if (u->n < 64) memcpy(u->p[u->n++], q, 24); }
static int dr_settle(DrWorld *w, const char *who, int place, const double *q, int hasy, int car, DrAt *o) {      /* coordenada escrita: encosta no ponto livre mais perto, e diz quando ele esta longe */
    DrGround *g = dr_land(w->p, place); if (!g) return 0; const int i = dg_near(g, q[0], q[2], q[1], hasy, 60, car ? DG_CAR : 0, -1);
    if (i < 0) { DR_ERR(w->p, "%s: [%g, %g] is far from any point of %s where %s can be. That place goes from [%.0f, %.0f] to [%.0f, %.0f]; or leave `at` out", who, q[0], q[2], dr_nth(w->p, DR_PLACE, place)->k, car ? "a car" : "a person", g->x0, g->z0, g->x0 + g->w * g->cell, g->z0 + g->h * g->cell); return 0; }
    dg_pos(g, i, o->p); const double d = hypot(o->p[0] - q[0], o->p[2] - q[2]); if (d > 4 + g->cell) DR_WARN(w->p, "%s: [%g, %g] is inside something or cannot be reached; moved %.0f m, to [%.1f, %.1f]", who, q[0], q[2], d, o->p[0], o->p[2]); o->place = place; o->node = i; return 1;
}
static int dr_thing_at(DrWorld *w, int type, int i);
/* onde fica o que `v` diz: um nome ou uma coordenada (no lugar hint). near_: perto, sem ficar em cima */
static int dr_where(DrWorld *w, const char *who, const StJ *v, int hint, int near_, int car, const char *seed, DrAt *o) {
    DrProj *p = w->p; double q[3] = {0, 0, 0}; int type = -1, pl = hint;
    if (v->t == SJ_ARR) { const int three = sj_len(v) == 3; q[0] = v->kid->n; q[1] = three ? v->kid->next->n : 0; q[2] = v->last->n; return dr_settle(w, who, hint, q, three, car, o); }
    const StJ *f = dr_find(p, v->s, DR_M(DR_PLACE) | DR_M(DR_CHAR) | DR_M(DR_CAR) | DR_M(DR_ITEM), &type); const DrGround *g;
    if (f && type == DR_PLACE) { pl = dr_index(p->t[DR_PLACE], f->k); if (!(g = dr_land(p, pl))) return 0; for (int k = 0; k < 3; k++) q[k] = g->spawn[k]; }
    else if (f) { const int i = dr_index(p->t[type], f->k); if (!dr_thing_at(w, type, i)) return 0; pl = w->t[type][i].place; memcpy(q, w->t[type][i].p, 24); }
    else { const StJ *s = NULL; char a[48], b[48]; dr_slug(v->s, a, sizeof a); int i = 0; for (const StJ *c = p->t[DR_PLACE]->kid; c && !s; c = c->next, i++) { const StJ *so = sj_get(c, "spots"); for (const StJ *e = so ? so->kid : NULL; e; e = e->next) { dr_slug(e->k, b, sizeof b); if (!strcmp(a, b) && sj_len(e) >= 2) { s = e; pl = i; break; } } }
        if (!s) s = dr_mapspot_at(p, v->s, &pl); if (!s) return 0;      /* o erro de nome ja saiu na conferencia */
        const int three = sj_len(s) == 3; q[0] = s->kid->n; q[1] = three ? s->kid->next->n : 0; q[2] = s->last->n; if (!near_) return dr_settle(w, who, pl, q, three, car, o); DrAt c; if (!dr_settle(w, who, pl, q, three, 0, &c)) return 0; memcpy(q, c.p, 24); }
    if (!(g = dr_land(p, pl))) return 0;
    o->place = pl; o->node = near_ || car ? dg_choose(g, dr_seedof(who, seed, 0), car, &g_dr_land.used[pl], q, car ? 4 : 1.5, car ? 30 : 6) : dg_near(g, q[0], q[2], q[1], 1, 8, 0, -1); if (o->node < 0) { DR_ERR(p, "%s: there is no room for %s near %s", who, car ? "a car" : "a person", v->s); return 0; }
    dg_pos(g, o->node, o->p); return 1;
}
static int dr_thing_at(DrWorld *w, int type, int i) {      /* posicao de uma coisa do projeto; a entrada, se for um lugar */
    DrAt *o = &w->t[type][i]; if (o->state == 2) return 1; if (o->state == 3) return 0; DrProj *p = w->p; const StJ *t = dr_nth(p, type, i); char who[100]; snprintf(who, sizeof who, "%s %s", DR_TYPES[type].name, t->k);
    if (o->state == 1) { DR_ERR(p, "%s: its place depends on itself. Give it at=[x, z]", who); o->state = 3; return 0; }
    o->state = 1; const char *in = sj_s(t, type == DR_PLACE ? "in" : "place", NULL); const StJ *f = in ? dr_find(p, in, DR_M(DR_PLACE), NULL) : NULL, *at = sj_get(t, "at"); const int hint = f ? dr_index(p->t[DR_PLACE], f->k) : w->main, car = type == DR_CAR; int ok; const DrGround *g;
    if (at) ok = dr_where(w, who, at, hint, 1, car, t->k, o);
    else if (type == DR_CHAR && !strcmp(sj_s(t, "role", ""), "player")) { if ((ok = (g = dr_land(p, hint)) != NULL)) { o->place = hint; for (int k = 0; k < 3; k++) o->p[k] = g->spawn[k]; o->node = dg_near(g, o->p[0], o->p[2], o->p[1], 1, 3, 0, -1); } }
    else { ok = (g = dr_land(p, hint)) != NULL; if (ok) { o->place = hint; o->node = dg_choose(g, dr_seedof(t->k, DR_TYPES[type].name, 0), car, &g_dr_land.used[hint], NULL, type == DR_CAR ? 8 : 14, type == DR_PLACE ? 90 : 70); if ((ok = o->node >= 0)) dg_pos(g, o->node, o->p); else DR_ERR(p, "%s: there is no room for %s in %s. Use a bigger place", who, car ? "a car" : "it", dr_nth(p, DR_PLACE, hint)->k); } }
    if (ok) { g = dr_land(p, o->place); dr_take(o->place, o->p); o->yaw = car ? dg_heading(g, o->node) : atan2(-(g->spawn[0] - o->p[0]), -(g->spawn[2] - o->p[2])) * 180 / M_PI; }
    o->state = ok ? 2 : 3; return ok;
}
static StJ *dr_vec(const double *q) { StJ *a = sj_new(SJ_ARR); for (int k = 0; k < 3; k++) sj_push(a, sj_num(floor(q[k] * 1000 + .5) / 1000)); return a; }
static StJ *dr_pick(const StJ *from, const char *keys) { StJ *o = sj_new(SJ_OBJ); for (const StJ *c = from->kid; c; c = c->next) if (dr_word(keys, c->k)) sj_set(o, c->k, sj_copy(c)); return o; }
static double dr_len(const DrGround *g, int a, int b, int car) {      /* metros a pe ou de carro entre dois pontos; < 0 = nao ha caminho */
    int *d = dr_new((size_t)g->nn, sizeof(int)), *q = dr_new((size_t)g->nn, sizeof(int)), n = 0, k = 0; for (int i = 0; i < g->nn; i++) d[i] = -1; d[a] = 0; q[n++] = a;
    while (k < n && d[b] < 0) { const int i = q[k++]; for (int e = 0; e < 4; e++) { const int j = g->link[4 * i + e]; if (j >= 0 && d[j] < 0 && (!car || (g->fl[j] & DG_CAR))) { d[j] = d[i] + 1; q[n++] = j; } } }
    const double r = d[b] < 0 ? -1 : d[b] * g->cell * .85; free(d); free(q); return r;      /* 4 vizinhos contam a mais nas diagonais */
}
static StJ *dr_spots(DrWorld *w, const char *who, const DrAt *at, int n, double far_) { StJ *a = sj_new(SJ_ARR); const DrGround *g = dr_land(w->p, at->place); DrUsed u = {0}; for (int i = 0; i < n && g; i++) { const int k = dg_choose(g, dr_seedof(who, "spots", i), 0, &u, at->p, 0, far_); double q[3]; if (k < 0) memcpy(q, at->p, 24); else dg_pos(g, k, q); if (u.n < 64) memcpy(u.p[u.n++], q, 24); sj_push(a, dr_vec(q)); } return a; }

/* roda, medidas e centro de um carro, lidos do modelo; sem modelo, um carro de tamanho comum */
static void dr_carinfo(const char *glb, StJ *o) {
    DrGlb g; char er[300]; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, r = .34, mass = 1500; static const char *const W[4] = {"wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"}; StJ *wh = sj_new(SJ_OBJ); sj_set(o, "wheels", wh);
    if (glb && dg_open(&g, glb, er, sizeof er)) {
        for (int i = 0; i < g.nnd; i++) if (g.on[i]) { dg_mesh(&g, i, NULL, lo, hi); const char *n = sj_s(g.nd[i], "name", ""); for (int k = 0; k < 4; k++) if (!strcmp(n, W[k])) { const double q[3] = {g.m[i][3], g.m[i][7], g.m[i][11]}; sj_set(wh, W[k], dr_vec(q)); } const StJ *x = sj_get(sj_get(g.nd[i], "extras"), "katana"); r = sj_d(x, "wheel_radius", r); mass = sj_d(x, "mass", mass); }
        dg_close(&g);
    }
    if (hi[0] < lo[0]) { const double a[3] = {-.9, 0, -2.2}, b[3] = {.9, 1.45, 2.2}; memcpy(lo, a, 24); memcpy(hi, b, 24); }
    if (sj_len(wh) != 4) { for (int k = 0; k < 4; k++) { const double hx = (hi[0] - lo[0]) / 2 - .13, q[3] = {(lo[0] + hi[0]) / 2 + (k & 1 ? hx : -hx), lo[1] + r, (lo[2] + hi[2]) / 2 + (k < 2 ? -1 : 1) * (hi[2] - lo[2]) * .3}; sj_set(wh, W[k], dr_vec(q)); } }
    sj_set(o, "radius", sj_num(r)); sj_set(o, "mass", sj_num(mass)); sj_set(o, "low", dr_vec(lo)); sj_set(o, "high", dr_vec(hi));
}
static double dr_tall(const char *glb) { DrGlb g; char er[300]; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; if (!dg_open(&g, glb, er, sizeof er)) return 1.75; for (int i = 0; i < g.nnd; i++) if (g.on[i]) dg_mesh(&g, i, NULL, lo, hi); dg_close(&g); return hi[1] > lo[1] ? hi[1] - lo[1] : 1.75; }

static int dr_goal(DrWorld *w, const StJ *m, const StJ *s, int k, DrAt *last, StJ *o) {      /* um objetivo com o alvo resolvido; last: onde o jogador esta quando ele comeca */
    DrProj *p = w->p; const int d = dr_step(sj_s(s, "do", "")); char who[120], seed[80]; snprintf(who, sizeof who, "mission %s, step %d", m->k, k + 1); snprintf(seed, sizeof seed, "%s:%d", m->k, k); DrAt at = *last; const StJ *own = sj_get(s, "at"), *f; int has = 0, count = (int)sj_d(s, "count", 0);
    const char *key = DR_STEPS[d].key; const StJ *to = sj_get(s, key); double car = -1;
    if ((d == DS_GO || d == DS_DRIVE) && to->t == SJ_STR) { const StJ *n = dr_find(p, to->s, 0, NULL); sj_set(o, "name", sj_str(n ? dr_label(n, n->k) : to->s)); }
    if (d == DS_GO) { if (!dr_where(w, who, to, last->place, 0, 0, seed, &at)) return 0; has = 1; f = to->t == SJ_STR ? dr_find(p, to->s, DR_M(DR_CHAR), NULL) : NULL; if (f) sj_set(o, "who", sj_str(f->k)); }
    else if (d == DS_TALK || d == DS_DELIVER || d == DS_ESCAPE || d == DS_DEFEAT) {
        f = dr_find(p, to->s, DR_M(DR_CHAR), NULL); const int i = dr_index(p->t[DR_CHAR], f->k); if (!dr_thing_at(w, DR_CHAR, i)) return 0; at = w->t[DR_CHAR][i]; if (own && (d == DS_DEFEAT || d == DS_ESCAPE) && !dr_where(w, who, own, last->place, 0, 0, seed, &at)) return 0; has = 1;
        if (d == DS_DEFEAT) { if (!count) count = (int)sj_d(f, "count", 1); if (count > 40) { DR_WARN(p, "%s: count %d is too many at once; 40 will come", who, count); count = 40; } sj_set(o, "spots", dr_spots(w, seed, &at, count, 7)); }
        if (d == DS_ESCAPE) { const DrGround *g = dr_land(p, at.place); const double ext = (g->w < g->h ? g->w : g->h) * g->cell; sj_set(o, "distance", sj_num(fmin(sj_d(s, "distance", 50), floor(ext * .4)))); }
    } else if (d == DS_GET) {
        f = dr_find(p, to->s, DR_M(DR_ITEM), NULL); const int i = dr_index(p->t[DR_ITEM], f->k); if (own) { if (!dr_where(w, who, own, last->place, 1, 0, seed, &at)) return 0; } else if (sj_get(f, "at") || sj_get(f, "place")) { if (!dr_thing_at(w, DR_ITEM, i)) return 0; at = w->t[DR_ITEM][i]; } else { const DrGround *g = dr_land(p, last->place); const int n = g ? dg_choose(g, dr_seedof(seed, f->k, 1), 0, &g_dr_land.used[last->place], NULL, 14, 70) : -1; if (n < 0) return 0; at.place = last->place; at.node = n; dg_pos(g, n, at.p); dr_take(at.place, at.p); }
        has = 1; if (!count) count = 1; if (count > 40) count = 40; sj_set(o, "spots", dr_spots(w, seed, &at, count, count > 1 ? 14 : 0));
    } else if (d == DS_DRIVE) {
        f = dr_find(p, sj_s(s, "vehicle", ""), DR_M(DR_CAR), NULL); const int vi = dr_index(p->t[DR_CAR], f->k); if (!dr_thing_at(w, DR_CAR, vi)) return 0; const DrAt *c = &w->t[DR_CAR][vi]; int type = -1; const StJ *pl = to->t == SJ_STR ? dr_find(p, to->s, DR_M(DR_PLACE), &type) : NULL;
        if (pl && dr_index(p->t[DR_PLACE], pl->k) != c->place) { const int i = dr_index(p->t[DR_PLACE], pl->k); if (!dr_thing_at(w, DR_PLACE, i)) return 0; at = w->t[DR_PLACE][i]; } else if (!dr_where(w, who, to, c->place, 0, 0, seed, &at)) return 0;      /* de fora, o carro para na entrada */
        for (int up = 0; up < 8 && at.place != c->place && at.place != w->main; up++) { const int i = at.place; if (!dr_thing_at(w, DR_PLACE, i)) return 0; at = w->t[DR_PLACE][i]; }      /* quem esta dentro de uma casa: para na porta dela */
        if (at.place != c->place) { DR_ERR(p, "%s: %s is in %s and the destination is in %s; a vehicle does not go from one place to another. Choose a destination in the same place", who, f->k, dr_nth(p, DR_PLACE, c->place)->k, dr_nth(p, DR_PLACE, at.place)->k); return 0; }
        const DrGround *g = dr_land(p, c->place); const int comp = g->comp[c->node], n = dg_near(g, at.p[0], at.p[2], at.p[1], 1, 45, DG_CAR, comp); if (n < 0) { double q[3]; const int e = dg_choose(g, dr_seedof(seed, "way", 0), 1, NULL, at.p, 0, 400); if (e >= 0) dg_pos(g, e, q); DR_ERR(p, "%s: there is no road for %s up to that point%s. Choose a destination on a street", who, f->k, e >= 0 ? "" : " or anywhere near it"); if (e >= 0) DR_ERR(p, "%s: a point a car reaches: at or to = [%.0f, %.0f]", who, q[0], q[2]); return 0; }
        at.node = n; dg_pos(g, n, at.p); has = 1; car = dr_len(g, c->node, n, 1); sj_set(o, "vehicle", sj_str(f->k));
    } else if (d == DS_SURVIVE) { f = to && to->t == SJ_STR ? dr_find(p, to->s, DR_M(DR_CHAR), NULL) : NULL; if (f) { sj_set(o, "who", sj_str(f->k)); if (!count) count = (int)sj_d(f, "count", 3); if (count > 40) count = 40; } if (!sj_get(s, "seconds")) sj_set(o, "seconds", sj_num(30)); }
    if (has) { sj_set(o, "place", sj_str(dr_nth(p, DR_PLACE, at.place)->k)); sj_set(o, "pos", dr_vec(at.p)); }
    if (count) sj_set(o, "count", sj_num(count));
    const double lim = sj_d(s, "seconds", 0); if (lim > 0 && has) { double t = 0; if (car >= 0) t = car / 11 + 6; else if (at.place == last->place) { const DrGround *g = dr_land(p, at.place); const double l = dr_len(g, last->node, at.node, 0); t = l < 0 ? 0 : l / 5 + 2; } else t = 10; if (lim < t) DR_ERR(p, "%s: %.0f seconds are not enough: the way there takes about %.0f. Use seconds=%.0f", who, lim, t, ceil(t * 1.5 / 5) * 5); }
    *last = at; return 1;
}
static StJ *dr_compile(DrProj *p) {      /* NULL = ha erros em p->msg */
    dr_check(p); if (p->nerr) return NULL;
    DrWorld w; memset(&w, 0, sizeof w); w.p = p; w.main = dr_index(p->t[DR_PLACE], dr_main(p)->k); for (int i = 0; i < DR_NTYPE; i++) w.t[i] = dr_new((size_t)sj_len(p->t[i]), sizeof(DrAt)); w.t[DR_PLACE][w.main].state = 2; w.t[DR_PLACE][w.main].place = w.main;
    for (int pass = 0; pass < 2; pass++) for (int t = 0; t <= DR_ITEM; t++) { int i = 0; for (const StJ *c = p->t[t]->kid; c; c = c->next, i++) if ((sj_get(c, "at") != NULL) == !pass && (t != DR_ITEM || dr_freeitem(p, c->k))) dr_thing_at(&w, t, i); }      /* primeiro o que tem ponto escrito */
    StJ *o = sj_new(SJ_OBJ), *q; const int pt = dr_pt(p); sj_set(o, "format", sj_num(1)); sj_set(o, "title", sj_str(sj_s(p->root, "title", "Game"))); sj_set(o, "about", sj_str(sj_s(p->root, "about", ""))); sj_set(o, "language", sj_str(pt ? "pt" : "en")); sj_set(o, "place", sj_str(dr_main(p)->k)); sj_set(o, "player", sj_str(dr_player(p)->k));
    sj_set(o, "places", q = sj_new(SJ_OBJ)); int i = 0; for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next, i++) { const DrGround *g = dr_land(p, i); if (!g) continue; StJ *e = dr_pick(c, "fivem_at"); const double s[3] = {g->spawn[0], g->spawn[1], g->spawn[2]}; sj_set(e, "name", sj_str(dr_label(c, c->k))); sj_set(e, "model", sj_bool(dr_state(p, DR_PLACE, c) != DA_NONE)); sj_set(e, "spawn", dr_vec(s)); if (i != w.main && w.t[DR_PLACE][i].state == 2) { sj_set(e, "in", sj_str(dr_nth(p, DR_PLACE, w.t[DR_PLACE][i].place)->k)); sj_set(e, "at", dr_vec(w.t[DR_PLACE][i].p)); } sj_set(q, c->k, e); }
    static const struct { int t; const char *key, *keep; } K[3] = {{DR_CHAR, "characters", "role|health|damage|count|ped|weapon"}, {DR_CAR, "vehicles", "gta"}, {DR_ITEM, "items", "kind|damage|amount|gta"}};
    for (int t = 0; t < 3; t++) { sj_set(o, K[t].key, q = sj_new(SJ_OBJ)); i = 0; for (const StJ *c = p->t[K[t].t]->kid; c; c = c->next, i++) {
        StJ *e = dr_pick(c, K[t].keep); const DrAt *a = &w.t[K[t].t][i]; const int has = dr_state(p, K[t].t, c) != DA_NONE; sj_set(e, "name", sj_str(dr_label(c, c->k))); sj_set(e, "model", sj_bool(has)); if (a->state == 2) { sj_set(e, "place", sj_str(dr_nth(p, DR_PLACE, a->place)->k)); sj_set(e, "pos", dr_vec(a->p)); sj_set(e, "yaw", sj_num(floor(a->yaw + .5))); }
        if (t == 0) { if (!sj_get(e, "role")) sj_set(e, "role", sj_str("friend")); sj_set(e, "tall", sj_num(has ? dr_tall(dr_glb(p, c->k)) : 1.75)); } if (t == 1) dr_carinfo(has ? dr_glb(p, c->k) : NULL, e); if (t == 2 && !sj_get(e, "kind")) sj_set(e, "kind", sj_str("object")); sj_set(q, c->k, e); } }
    sj_set(o, "chapters", q = sj_new(SJ_ARR)); for (const StJ *c = p->t[DR_CHAP]->kid; c; c = c->next) { StJ *e = dr_pick(c, "when|text|hour|weather"); sj_set(e, "id", sj_str(c->k)); sj_set(e, "title", sj_str(dr_label(c, c->k))); sj_push(q, e); }
    sj_set(o, "missions", q = sj_new(SJ_ARR)); i = 0; const int pi = dr_index(p->t[DR_CHAR], dr_player(p)->k);
    for (const StJ *m = p->t[DR_MISS]->kid; m; m = m->next, i++) {
        StJ *e = dr_pick(m, "chapter|text|any|if|say|seconds|money|hour|weather"), *l; sj_set(e, "id", sj_str(m->k)); sj_set(e, "title", sj_str(dr_label(m, m->k))); static const struct { const char *k; int t; } R[2] = {{"after", DR_MISS}, {"gives", DR_ITEM}};
        for (int r = 0; r < 2; r++) { sj_set(e, R[r].k, l = sj_new(SJ_ARR)); for (const StJ *c = sj_get(m, R[r].k) ? sj_get(m, R[r].k)->kid : NULL; c; c = c->next) { const StJ *f = dr_find(p, c->s, DR_M(R[r].t), NULL); if (f) sj_push(l, sj_str(f->k)); } }
        sj_set(e, "needs", l = sj_new(SJ_ARR)); dr_needs(p, m, l); DrAt last = w.t[DR_CHAR][pi]; char who[100]; snprintf(who, sizeof who, "mission %s", m->k); const StJ *pf = dr_find(p, sj_s(m, "place", ""), DR_M(DR_PLACE), NULL); const int hint = pf ? dr_index(p->t[DR_PLACE], pf->k) : w.main; if (pf && hint != last.place) { const DrGround *g = dr_land(p, hint); if (g) { last.place = hint; for (int k = 0; k < 3; k++) last.p[k] = g->spawn[k]; last.node = dg_near(g, last.p[0], last.p[2], last.p[1], 1, 3, 0, -1); } }
        const StJ *gv = dr_find(p, sj_s(m, "giver", ""), DR_M(DR_CHAR), NULL), *at = sj_get(m, "at"); if (gv) { const int k = dr_index(p->t[DR_CHAR], gv->k); sj_set(e, "giver", sj_str(gv->k)); if (dr_thing_at(&w, DR_CHAR, k)) last = w.t[DR_CHAR][k]; } else if (at && dr_where(&w, who, at, hint, 0, 0, m->k, &last)) { sj_set(e, "place", sj_str(dr_nth(p, DR_PLACE, last.place)->k)); sj_set(e, "pos", dr_vec(last.p)); }
        sj_set(e, "steps", l = sj_new(SJ_ARR)); int k = 0; for (const StJ *s = sj_get(m, "steps") ? sj_get(m, "steps")->kid : NULL; s; s = s->next, k++) { StJ *g = dr_pick(s, "do|who|item|vehicle|text|seconds|say|ask|options"); if (dr_step(sj_s(s, "do", "")) == DS_TALK || dr_step(sj_s(s, "do", "")) == DS_DELIVER) sj_set(g, "who", sj_str(dr_find(p, sj_s(s, "to", ""), DR_M(DR_CHAR), NULL)->k)); dr_goal(&w, m, s, k, &last, g); sj_push(l, g); }
        sj_push(q, e);
    }
    for (int k = 0; k < DR_NTYPE; k++) free(w.t[k]); if (p->nerr) { sj_free(o); return NULL; } return o;
}

/* ---- Godot ---- */
static char *dr_file(const char *path) { for (int i = 0; DR_FILES[i].path; i++) if (!strcmp(DR_FILES[i].path, path)) { StB t = {0}; stu_unb64(&t, DR_FILES[i].b64); return t.p; } return NULL; }
/* os creditos dos mapas e das fotos: a licenca pede que aparecam junto do lugar */
static void dr_credits(const DrProj *p, StB *o) { for (const StJ *c = p->t[DR_PLACE]->kid; c; c = c->next) { char f[200]; snprintf(f, sizeof f, "assets/%s/%s-credits.txt", c->k, c->k); char *t = stu_slurp(dr_path(p, f), NULL); if (t) dr_say(o, "%s\n", t); free(t); } }
static int dr_godot(DrProj *p, const StJ *game, StB *out) {      /* grava <projeto>/godot; o que o dono pode ter mudado (project.godot, main.tscn, extra.gd) fica */
    int nf = 0, bad = 0; char rel[300]; const char *title = sj_s(game, "title", "Game");
    for (int i = 0; DR_FILES[i].path; i++) if (!strncmp(DR_FILES[i].path, "godot/", 6)) { StFile f = DR_FILES[i]; char to[300]; snprintf(to, sizeof to, "%s", f.path); if (!strcmp(f.path, "godot/gitignore")) snprintf(to, sizeof to, "godot/.gitignore"); f.path = to; const int own = strstr(to, "project.godot") || strstr(to, "main.tscn") || strstr(to, "extra.gd"); bad |= !stu_put(p->dir, &f, title, own); nf++; }
    if (!nf) { DR_ERR(p, "this build has no Godot files; build with build.sh"); return 0; }
    bad |= !dr_savej(dr_path(p, "godot/data/game.json"), game); static const char *const G[] = {"places", "characters", "vehicles", "items"}; int real = 0, plain = 0, alive = 0; StB miss = {0}; sb_add(&miss, "", 0);
    for (int g = 0; g < 4; g++) for (const StJ *c = sj_get(game, G[g])->kid; c; c = c->next) {
        if (!g) { char from[4500]; snprintf(rel, sizeof rel, "assets/%s/%s.ground", c->k, c->k); snprintf(from, sizeof from, "%s", dr_path(p, rel)); snprintf(rel, sizeof rel, "godot/data/%s.ground", c->k); bad |= !dr_copy(from, dr_path(p, rel)); }
        if (sj_d(c, "model", 0)) { char from[4500]; snprintf(from, sizeof from, "%s", dr_glb(p, c->k)); if (g == 1) { char why[400], file[200]; const StJ *who = sj_get(p->t[DR_CHAR], c->k); const int live = who && dr_live(p, who, why, sizeof why); snprintf(file, sizeof file, "godot/data/motion/%s.json", c->k); if (live) { char into[4500], *o = NULL; snprintf(from, sizeof from, "%s", dr_livefile(p, c->k)); snprintf(into, sizeof into, "%s", dr_path(p, "godot")); const char *const a[] = {"studio", "life", "game", from, into, c->k, NULL}; if (!dr_run(a, &o)) { char e[300]; dr_tail(o, "error", e, sizeof e); DR_ERR(p, "%s: %s", c->k, e); } else alive++; free(o); } else remove(dr_path(p, file)); if (who && why[0]) dr_say(out, "%s: %s\n", c->k, why); } snprintf(rel, sizeof rel, "godot/assets/%s.glb", c->k); bad |= !dr_copy(from, dr_path(p, rel)); real++; } else { dr_say(&miss, "%s%s", plain ? ", " : "", c->k); plain++; } }
    { StB cr = {0}; dr_credits(p, &cr); if (cr.n) bad |= !stu_save(dr_path(p, "godot/data/credits.txt"), cr.p, cr.n) || !stu_save(dr_path(p, "godot/CREDITS.txt"), cr.p, cr.n); else remove(dr_path(p, "godot/data/credits.txt")); free(cr.p); }
    if (bad) DR_ERR(p, "some files of the game could not be written in %s/godot: check the folder and the free space", p->dir);
    else { dr_say(out, "godot: wrote %s/godot (%ld missions, %d models)\n", p->dir, sj_len(sj_get(game, "missions")), real); if (alive) dr_say(out, "people who move and fight by themselves: %d\n", alive); if (plain) dr_say(out, "stand-ins, plain shapes until the model is made: %s\n", miss.p); }
    free(miss.p); return !bad;
}
