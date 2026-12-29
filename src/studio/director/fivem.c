/* ---------- studio/director/fivem.c: a historia como recurso de FiveM ----------
 * <projeto>/fivem/<jogo>_story: config.lua sai do mesmo game.json do Godot; client.lua (data/director/fivem) e fixo e le o config. Os modelos viram
 * recursos proprios por `studio fivem make`; o que ele ainda nao converte usa um modelo que ja existe no GTA V, e o relatorio diz qual.
 * Coordenadas: (x, y, z) do lugar -> (x, -z, y) no mapa do jogo, mais a origem do lugar (fivem_at). */
static void dr_lua(StB *b, const StJ *j, int ind) {
    if (j->t == SJ_NULL) sb_s(b, "nil"); else if (j->t == SJ_BOOL) sb_s(b, j->n ? "true" : "false"); else if (j->t == SJ_NUM) sb_f(b, "%.10g", j->n);
    else if (j->t == SJ_STR) { sb_s(b, "\""); for (const unsigned char *c = (const unsigned char *)j->s; *c; c++) { if (*c == '"' || *c == '\\') { sb_f(b, "\\%c", *c); } else if (*c < 32) sb_f(b, "\\%03d", *c); else sb_add(b, c, 1); } sb_s(b, "\""); }
    else { StB t = {0}; if (ind >= 0) { dr_lua(&t, j, -1); if (ind > 0 && t.n <= 110) { sb_add(b, t.p, t.n); free(t.p); return; } free(t.p); }
        sb_s(b, "{"); for (const StJ *c = j->kid; c; c = c->next) { if (ind >= 0) sb_f(b, "\n%*s", ind + 2, ""); if (j->t == SJ_OBJ) { const StJ k = {SJ_STR, 0, c->k, NULL, NULL, NULL, NULL}; sb_s(b, "["); dr_lua(b, &k, -1); sb_s(b, "] = "); } dr_lua(b, c, ind < 0 ? -1 : ind + 2); if (c->next) sb_s(b, ind < 0 ? ", " : ","); } if (ind >= 0 && j->kid) sb_f(b, "\n%*s", ind, ""); sb_s(b, "}"); }
}
static int dr_fresh(const char *made, const char *from) { struct stat a, b; return !stat(made, &a) && !stat(from, &b) && a.st_mtime >= b.st_mtime; }
/* um modelo -> recurso proprio; 1 = ha um recurso pronto */
static int dr_fxmake(const DrProj *p, const char *id, const char *kind, const double *at, char *why, size_t cap) {
    char rel[200], dir[4500], fx[4600], glb[4500], pos[120], *o = NULL; snprintf(rel, sizeof rel, "fivem/%s", id); snprintf(dir, sizeof dir, "%s", dr_path(p, rel)); snprintf(fx, sizeof fx, "%s/fxmanifest.lua", dir); snprintf(glb, sizeof glb, "%s", dr_glb(p, id)); if (!at && dr_fresh(fx, glb)) return 1;
    if (at) snprintf(pos, sizeof pos, "%g,%g,%g,0", at[0], at[1], at[2]); const char *const a[] = {"studio", "fivem", "make", glb, "-o", dir, "--name", id, "--kind", kind, at ? "--at" : NULL, pos, NULL};
    const int ok = dr_run(a, &o) && !access(fx, R_OK); why[0] = 0; if (!ok) { dr_tail(o, "error", why, cap); if (strncmp(why, "error", 5)) dr_tail(o, "not available", why, cap); } free(o); return ok;
}
static int dr_uses(const StJ *m, const char *place) { if (!strcmp(sj_s(m, "place", ""), place)) return 1; for (const StJ *s = sj_get(m, "steps")->kid; s; s = s->next) if (!strcmp(sj_s(s, "place", ""), place)) return 1; return 0; }
static int dr_fivem(DrProj *p, StJ *game, StB *out) {
    char name[60], base[4500], why[300], slug[48]; dr_slug(sj_s(game, "title", "game"), slug, sizeof slug); snprintf(name, sizeof name, "%.40s_story", *slug ? slug : "game"); { char f[100]; snprintf(f, sizeof f, "fivem/%s", name); snprintf(base, sizeof base, "%s", dr_path(p, f)); }
    double org[3] = {1700, 3250, 41}; const StJ *oa = sj_get(p->root, "fivem_at"); if (sj_len(oa) >= 3) { int i = 0; for (const StJ *c = oa->kid; c && i < 3; c = c->next) org[i++] = c->n; }
    StB deps = {0}, need = {0}; sb_add(&deps, "", 0); sb_add(&need, "", 0); int n = 0, lost = 0; const char *mp = sj_s(game, "place", "");
    for (StJ *c = sj_get(game, "places")->kid; c; c = c->next, n++) {
        const int main = !strcmp(c->k, mp), made = sj_d(c, "model", 0) != 0; double at[3] = {org[0], org[1], org[2]}; const StJ *own = sj_get(c, "fivem_at"); const int said = sj_len(own) >= 3; if (said) { int i = 0; for (const StJ *q = own->kid; q && i < 3; q = q->next) at[i++] = q->n; } else if (!main) at[2] += 900 + 60 * n;      /* interior sem endereco: no alto, longe de tudo */
        const char *kind = dr_placekind(sj_get(p->t[DR_PLACE], c->k)); const int in = dr_word("house|shop|apartments", kind); int ok = 0; why[0] = 0; if (made) { ok = dr_fxmake(p, c->k, in ? "interior" : "city", at, why, sizeof why); if (ok) dr_say(&deps, "    '%s',\n", c->k); }
        StJ *v = sj_new(SJ_ARR); for (int i = 0; i < 3; i++) sj_push(v, sj_num(at[i])); sj_set(c, "origin", v); sj_set(c, "streamed", sj_bool(ok)); sj_del(c, "fivem_at");
        if (!ok && main) dr_say(&need, "place %s: no FiveM version yet (%s). The missions run on the map of the game, from [%g, %g, %g]; change it with fivem_at of the project\n", c->k, made ? why : "the model is not made", at[0], at[1], at[2]);
        else if (!ok && !said) { sj_set(c, "missing", sj_bool(1)); dr_say(&need, "place %s: no FiveM version yet (%s); its missions are left out. Give it fivem_at=[x, y, z] to use a spot of the game map instead\n", c->k, made ? why : "the model is not made"); } }
    static const struct { const char *set, *kind, *key, *def; } K[2] = {{"vehicles", "vehicle", "gta", "asea"}, {"characters", "ped", "ped", ""}}; int own = 0;
    for (int k = 0; k < 2; k++) { int i = 0, told = 0; for (StJ *c = sj_get(game, K[k].set)->kid; c; c = c->next, i++) {
        const char *said = sj_s(c, K[k].key, NULL); if (!said && sj_d(c, "model", 0) && dr_fxmake(p, c->k, K[k].kind, NULL, why, sizeof why)) { sj_set(c, "gta", sj_str(c->k)); dr_say(&deps, "    '%s',\n", c->k); own++; continue; }
        static const char *const P[] = {"a_m_y_business_01", "a_f_y_business_01", "a_m_m_farmer_01", "a_f_m_bevhills_01", "a_m_y_latino_01"}, *const E[] = {"g_m_y_mexgoon_01", "g_m_y_lost_01", "g_m_y_ballaorig_01"}; const char *use = said ? said : k ? !strcmp(sj_s(c, "role", ""), "enemy") ? E[i % 3] : P[i % 5] : K[k].def; sj_set(c, "gta", sj_str(use));
        if (!said && strcmp(sj_s(c, "role", ""), "player")) { if (k && !told++) dr_say(&need, "characters: people made here are not converted to FiveM yet (%s); models of the game stand in, choose them with ped=\"...\"\n", sj_d(c, "model", 0) ? why : "no model made"); if (!k) dr_say(&need, "vehicle %s: the model %s of the game stands in (%s)\n", c->k, use, sj_d(c, "model", 0) ? why : "the model is not made"); } } }
    /* missoes que dependem de um lugar que nao existe la saem, e as que esperam por elas tambem */
    StJ *ms = sj_get(game, "missions"); for (int more = 1; more; ) { more = 0; for (StJ *m = ms->kid; m; m = m->next) if (!sj_get(m, "out")) { int bad = 0; for (const StJ *c = sj_get(game, "places")->kid; c; c = c->next) if (sj_get(c, "missing")) bad |= dr_uses(m, c->k); int k = 0, gone = 0; for (const StJ *a = sj_get(m, "after")->kid; a; a = a->next) { k++; for (const StJ *q = ms->kid; q; q = q->next) if (!strcmp(sj_s(q, "id", ""), a->s)) gone += sj_get(q, "out") != NULL; } bad |= gone && (sj_d(m, "any", 0) ? gone == k : 1); if (bad) { sj_set(m, "out", sj_bool(1)); lost++; more = 1; dr_say(&need, "mission %s left out\n", sj_s(m, "id", "")); } } }
    { StJ *keep = sj_new(SJ_ARR); for (const StJ *m = ms->kid; m; m = m->next) if (!sj_get(m, "out")) sj_push(keep, sj_copy(m)); for (StJ *m = keep->kid; m; m = m->next) { free(m->k); m->k = NULL; } sj_set(game, "missions", keep); }
    for (StJ *m = sj_get(game, "missions")->kid; m; m = m->next) { StJ *fl = sj_get(m, "if"); for (StJ *c = fl ? fl->kid : NULL; c; c = c->next) { char q[48]; dr_slug(c->s, q, sizeof q); free(c->s); c->s = sj_dup(q); } }
    StB lua = {0}, fx = {0}; sb_s(&lua, "-- generated from the project by katana (GameProject op=fivem); do not edit\nGame = "); dr_lua(&lua, game, 0); sb_s(&lua, "\n");
    dr_say(&fx, "-- generated by katana from the game project\nfx_version 'cerulean'\ngame 'gta5'\nname '%s'\nversion '1.0.0'\nlua54 'yes'\nclient_scripts { 'config.lua', 'client.lua' }\n%s%s%s", name, deps.n ? "dependencies {\n" : "", deps.p, deps.n ? "}\n" : "");
    char *cl = dr_file("fivem/client.lua"), f[4600]; int ok = cl != NULL; if (!cl) DR_ERR(p, "this build has no FiveM files; build with build.sh");
    snprintf(f, sizeof f, "%s/config.lua", base); ok = ok && stu_save(f, lua.p, lua.n); snprintf(f, sizeof f, "%s/fxmanifest.lua", base); ok = ok && stu_save(f, fx.p, fx.n); snprintf(f, sizeof f, "%s/client.lua", base); ok = ok && stu_save(f, cl, strlen(cl));
    { StB cr = {0}; dr_credits(p, &cr); snprintf(f, sizeof f, "%s/CREDITS.txt", base); if (cr.n) ok = ok && stu_save(f, cr.p, cr.n); free(cr.p); }
    if (ok) dr_say(out, "fivem: wrote %s (%ld missions, %d left out) and %d resources of its own models beside it\nserver.cfg: ensure %s, after the resources it depends on. In the game: /story shows the mission, /story reset starts again\n%s", base, sj_len(sj_get(game, "missions")), lost, own, name, need.p); else if (cl) DR_ERR(p, "cannot write in %s", base);
    free(cl); free(lua.p); free(fx.p); free(deps.p); free(need.p); return ok;
}
