/* ---------- body/world_make.c: os tipos que este modulo faz, a leitura do pedido e o detalhe dentro do teto de triangulos ----------
 * Contrato em src/studio/api.h: grava um arquivo, nao imprime, nao encerra o processo; erro com a chave e a proxima acao.
 * O gerador confere a propria cena (world_check.c) e, se um sorteio sai ruim, tenta outro derivado da mesma semente. */
#define WORLD_KINDS "city|hillside|farm|landscape|house|apartments|shop|barn|tree|pine|palm|shrub|rock|streetlamp|bench|busstop|car"
#define WORLD_HELP "surroundings to human scale: streets, hillside homes, farms, terrain with rivers, buildings with rooms, trees, street furniture"
#define WORLD_SAMPLE "{\"kind\":\"city\",\"size\":[130,0,70],\"storeys\":4}"
enum { WK_CITY, WK_HILL, WK_FARM, WK_LAND, WK_HOUSE, WK_APT, WK_SHOP, WK_BARN, WK_TREE, WK_PINE, WK_PALM, WK_SHRUB, WK_ROCK, WK_LAMP, WK_BENCH, WK_BUS, WK_CAR, WK_REALM, WK_CASTLE, WK_VILLAGE, WK_COTTAGE, WK_TOWNHOUSE, WK_TAVERN, WK_SMITHY, WK_CHURCH, WK_WINDMILL, WK_HALL, WK_KEEP, WK_TUFT, WK_WHEAT, WK_N };
#define ERA_KINDS "realm|castle|village|cottage|townhouse|tavern|smithy|church|windmill|great_hall|keep"
static int wk_land(int k) { return k <= WK_LAND || (k >= WK_REALM && k <= WK_VILLAGE); }      /* cena com relevo */
static int wk_era(int k) { return k >= WK_REALM; }
/* medida padrao e limites de x e z (cenas e construcoes) ou de altura (plantas) */
static const struct { const char *name; double dx, dz, lo, hi; } g_wk[WK_N] = {
    {"city", 130, 70, 40, 400}, {"hillside", 48, 44, 26, 160}, {"farm", 130, 110, 100, 500}, {"landscape", 160, 160, 40, 800}, {"house", 9, 10, 5.2, 14}, {"apartments", 16, 16, 12, 22}, {"shop", 10, 12, 5.2, 16}, {"barn", 9, 13, 9, 13},
    {"tree", 8, 0, 2.5, 22}, {"pine", 11, 0, 2.5, 30}, {"palm", 8, 0, 3, 18}, {"shrub", 1.4, 0, 0.4, 3}, {"rock", 0.9, 0, 0.15, 6}, {"streetlamp", 6, 0, 3.5, 12}, {"bench", 0, 0, 0, 0}, {"busstop", 0, 0, 0, 0}, {"car", 0, 0, 0, 0},
    {"realm", 240, 240, 200, 420}, {"castle", 130, 130, 112, 300}, {"village", 170, 180, 140, 400}, {"cottage", 0, 0, 5.4, 11}, {"townhouse", 0, 0, 6.8, 10}, {"tavern", 0, 0, 8.6, 15}, {"smithy", 0, 0, 6.2, 11}, {"church", 0, 0, 9, 40}, {"windmill", 0, 0, 0, 0}, {"great_hall", 0, 0, 9.6, 26}, {"keep", 0, 0, 10.6, 14}, {"era_tuft", 0, 0, 0, 0}, {"era_wheat", 0, 0, 0, 0}};
/* valor de uma chave do primeiro nivel do JSON do pedido; NULL se nao houver */
static const char *wo_key(const char *js, const char *key) {
    int depth = 0; const size_t n = strlen(key);
    for (const char *p = js ? js : ""; *p; p++) {
        if (*p == '"') {
            const char *s = ++p; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
            if (!*p) return NULL;
            if (depth == 1 && (size_t)(p - s) == n && !memcmp(s, key, n)) { const char *q = p + 1; while (isspace((unsigned char)*q)) q++; if (*q == ':') { q++; while (isspace((unsigned char)*q)) q++; return q; } }
        } else if (*p == '{' || *p == '[') depth++; else if (*p == '}' || *p == ']') depth--;
    }
    return NULL;
}
static double wo_num(const char *js, const char *key, double def, double lo, double hi, double good) {
    const char *v = wo_key(js, key); if (!v || !strncmp(v, "null", 4)) return def;
    char *e; const double x = strtod(*v == '"' ? v + 1 : v, &e);
    if (e == (*v == '"' ? v + 1 : v) || !(x >= lo && x <= hi)) { wo_next_step("use \"%s\":%g", key, good); wo_fail("%s: must be a number from %g to %g", key, lo, hi); }
    return x;
}
static int wo_flag(const char *js, const char *key, int def) {
    const char *v = wo_key(js, key); if (!v || !strncmp(v, "null", 4)) return def;
    if (*v == '"') v++;
    if (!strncmp(v, "true", 4) || *v == '1') return 1;
    if (!strncmp(v, "false", 5) || *v == '0') return 0;
    wo_next_step("use \"%s\":true", key); wo_fail("%s: must be true or false", key);
}
/* indice do texto do pedido na lista a|b|c; -1 se a chave nao veio */
static int wo_word(const char *js, const char *key, const char *list) {
    const char *v = wo_key(js, key); if (!v || !strncmp(v, "null", 4)) return -1;
    if (*v == '"') { const char *e = strchr(++v, '"'); int i = 0; for (const char *p = list; e; i++) { const char *q = strchr(p, '|'); const size_t n = q ? (size_t)(q - p) : strlen(p); if (n == (size_t)(e - v) && !memcmp(p, v, n)) return i; if (!q) break; p = q + 1; } }
    wo_next_step("use one of %s", list); wo_fail("%s: unknown value", key);
}
/* "rooms": ["living","kitchen",...] para o terreo, ou uma lista por andar */
static void wo_read_rooms(const char *js, int kind, WoRooms *R) {
    memset(R, 0, sizeof *R); const char *v = wo_key(js, "rooms"); if (!v || !strncmp(v, "null", 4)) return;
    const char *ex = kind == WK_SHOP ? "use \"rooms\":[\"shop\",\"storage\",\"office\",\"bathroom\"]" : "use \"rooms\":[\"living\",\"kitchen\",\"bedroom\",\"bathroom\"]";
    if (kind != WK_HOUSE && kind != WK_SHOP) { wo_next_step("remove \"rooms\", or use \"kind\":\"house\""); wo_fail("rooms: only a house or a shop takes a list of rooms"); }
    static const struct { const char *n; int t, shop; } N[] = {{"living", WR_LIVING, 0}, {"kitchen", WR_KITCHEN, 0}, {"bedroom", WR_BED, 0}, {"bathroom", WR_BATH, 2}, {"office", WR_OFFICE, 2}, {"storage", WR_STORE, 2}, {"dining", WR_DINING, 0}, {"laundry", WR_LAUNDRY, 0}, {"closet", WR_CLOSET, 0}, {"shop", WR_SHOP, 1}}; enum { NN = sizeof N / sizeof N[0] };
    if (*v != '[') { wo_next_step("%s", ex); wo_fail("rooms: must be a list"); }
    const char *p = v + 1; while (isspace((unsigned char)*p)) p++; const int nested = *p == '[';
    for (int depth = 1; *p && depth; p++) {
        if (*p == '[') { if (depth++ != 1 || R->storeys == 4) break; R->storeys++; }
        else if (*p == ']') depth--;
        else if (*p == '"') {
            const char *s = ++p; while (*p && *p != '"') p++; if (!*p) break;
            if (!nested) R->storeys = 1;
            int k = -1; for (int i = 0; i < NN; i++) if (strlen(N[i].n) == (size_t)(p - s) && !memcmp(N[i].n, s, (size_t)(p - s)) && (kind == WK_SHOP ? N[i].shop : N[i].shop != 1)) k = i;
            if (k < 0 || !R->storeys || R->n[R->storeys - 1] == 8) { wo_next_step("%s", ex); wo_fail("rooms: \"%.*s\" is not a room of a %s, or more than 8 on a storey", (int)(p - s > 30 ? 30 : p - s), s, g_wk[kind].name); }
            R->type[R->storeys - 1][R->n[R->storeys - 1]++] = N[k].t;
        }
    }
    if (!R->storeys) { wo_next_step("%s", ex); wo_fail("rooms: the list is empty"); }
}
typedef struct { int kind, era, storeys, river, furnished, inside, style, roof, paint; WoRooms rooms; double X, Z, H, relief, veg; } WoAsk;
static void wo_scene(const WoAsk *a, uint64_t seed) {
    wo_scene_begin(seed); g_rd = NULL; g_nrd = 0; WoRng r = wo_rng(seed, 3); g_wo_style = a->style; g_wo_roofask = a->roof; g_wo_paintask = a->paint; g_wo_rooms = a->rooms; g_wo_fy = 0; g_er = &g_era[a->era]; g_wo_uv = wk_era(a->kind); g_wo_fine = wk_era(a->kind) ? g_cfg.lod : a->kind == WK_HOUSE || a->kind == WK_SHOP ? g_cfg.lod : a->kind == WK_APT || a->kind == WK_FARM ? g_cfg.lod > 0 : 0;
    switch (a->kind) {
        case WK_CITY: wo_city(a->X, a->Z, a->storeys, seed); break;
        case WK_HILL: wo_hillside(a->X, a->Z, a->storeys, seed); break;
        case WK_FARM: wo_rural(a->X, a->Z, a->relief, a->river, 1, seed); break;
        case WK_LAND: wo_rural(a->X, a->Z, a->relief, a->river, 0, seed); break;
        case WK_HOUSE: case WK_APT: case WK_SHOP: {
            WoPlan P; const int k = a->kind - WK_HOUSE, st = a->storeys ? a->storeys : k == 1 ? 4 : 1;
            if (!wo_plan(&P, k, a->X, a->Z, st, &r)) { if (a->rooms.storeys) { wo_next_step("use \"size\":[%g,0,%g], or fewer rooms", wo_min(a->X + 2, 14), wo_min(a->Z + 3, k ? 16 : 14)); wo_fail("rooms: they do not fit in %.1f x %.1f m (depth of each: bathroom 1.6 m, kitchen 2.2 m, bedroom 2.6 m, living 3 m; two columns, the stairs take part of one)", a->X, a->Z); } wo_next_step(k == 1 ? "use \"size\":[16,0,16]" : st > 1 ? "use \"size\":[10,0,11]" : "use \"size\":[9,0,10]"); wo_fail("size: a %s of %d storeys does not fit in %.1f x %.1f m with rooms, corridor and stairs to human scale", g_wk[a->kind].name, st, a->X, a->Z); }
            const int t0 = g_sc.nt, in = wo_inside(k == 1); const WoF o = wo_enter(0, WO_SLAB, 0, 0); wo_build(&P, in, &r); wo_leave(o); const double gx = (P.cx0 + P.cx1) / 2;
            if (in) wo_nav(-a->X / 2 - 0.5, a->X / 2 + 0.5, -a->Z / 2 - 0.5, a->Z / 2 + 2.4, wo_v(gx, 0, a->Z / 2 + 1.4), t0, g_wk[a->kind].name);
            g_sc.spawn = wo_v(gx, 0, a->Z / 2 + 1.4);
        } break;
        case WK_BARN: {      /* sozinho, o piso fica um degrau acima do zero e a laje para no zero */
            const int t0 = g_sc.nt, was = g_sc.np; const WoF o = wo_enter(0, WO_SLAB, 0, 0); wo_barn(&r); wo_leave(o); WoPart *p = &g_sc.p[was]; const double top = p->c[1] + p->h[1]; p->h[1] = p->c[1] = top / 2;
            wo_nav(-a->X / 2 - 0.5, a->X / 2 + 0.5, -a->Z / 2 - 0.5, a->Z / 2 + 2.4, wo_v(0, 0, a->Z / 2 + 1.4), t0, "barn"); g_sc.spawn = wo_v(0, 0, a->Z / 2 + 1.4);
        } break;
        case WK_REALM: case WK_CASTLE: case WK_VILLAGE: er_realm(a->X, a->Z, a->relief, a->river, a->kind != WK_VILLAGE, a->kind != WK_CASTLE, seed); break;
        case WK_TUFT: er_tuft(&r); break;
        case WK_WHEAT: er_wheat(&r); break;
        case WK_COTTAGE: case WK_TOWNHOUSE: case WK_TAVERN: case WK_SMITHY: case WK_CHURCH: case WK_WINDMILL: case WK_HALL: case WK_KEEP: er_alone(a->kind - WK_COTTAGE, a->X, a->Z, &r); break;
        case WK_LAMP: wu_lamp(a->H, 1); break;
        case WK_BENCH: wu_bench(); break;
        case WK_BUS: wu_busstop(); break;
        case WK_CAR: wu_car(&r, 1); break;
        default: wo_plant(a->kind == WK_TREE ? WT_BROAD : a->kind == WK_PINE ? WT_PINE : a->kind == WK_PALM ? WT_PALM : a->kind == WK_SHRUB ? WT_SHRUB : WT_ROCK, a->H, &r, 2);
            for (int i = 0; i < g_sc.np; i++) { WoPart *p = &g_sc.p[i]; if (p->shape == WP_CYL && p->c[1] - p->h[1] * fabs(p->r[4]) < -0.001 && p->r[4] > 0.9) { const double top = p->c[1] + p->h[1]; p->h[1] = top / 2; p->c[1] = top / 2; } if (p->shape == WP_BLOB && p->mat == WM_ROCK) { p->c[1] = p->h[1] * 0.8; } }      /* sem raiz enterrada: a peca pousa no zero */
    }
}
static int world_make(const StAsk *ask, StGot *got) {
    memset(got, 0, sizeof *got); wo_mem_begin((size_t)1200 << 20); g_wo.err[0] = g_wo.next[0] = 0; 
    volatile int attempt = 0;
    if (setjmp(g_wo.jb)) {
        snprintf(got->error, sizeof got->error, "%s", g_wo.err); snprintf(got->next, sizeof got->next, "%s", g_wo.next[0] ? g_wo.next : "use another \"seed\""); wo_mem_end(); memset(&g_sc, 0, sizeof g_sc); return 0;
    }
    g_wo_uv = 0; WoAsk a; memset(&a, 0, sizeof a); a.kind = -1; for (int i = 0; i < WK_N; i++) if (ask->kind && !strcmp(ask->kind, g_wk[i].name)) a.kind = i;
    if (a.kind < 0) { wo_next_step("use one of %s", "city, hillside, farm, landscape, house, apartments, shop, barn, tree"); wo_fail("kind: this module does not make \"%.40s\"", ask->kind ? ask->kind : ""); }
    if (a.kind >= WK_HOUSE && a.kind <= WK_CAR) g_wo_have &= ~(1ull << WG_HOUSE | 1ull << WG_SHOP | 1ull << WG_APT | 1ull << WG_BARN);      /* a construcao pedida sozinha e ela mesma */
    const char *js = ask->spec; const double *sz = ask->size; const int k = a.kind; const long cap = ask->max_tris > 0 ? ask->max_tris : 4000000;      /* sem pedido, sem teto que se note: todo o detalhe */
    for (int i = 0; i < 3; i++) if (!(sz[i] >= 0 && sz[i] < 1e6)) { wo_next_step("use \"size\":[%g,0,%g]", g_wk[k].dx, g_wk[k].dz); wo_fail("size: must be three numbers in metres, 0 where it is free"); }
    a.X = sz[0] > 0 ? sz[0] : g_wk[k].dx; a.Z = sz[2] > 0 ? sz[2] : g_wk[k].dz;
    if ((k <= WK_BARN || (wk_era(k) && (a.X > 0 || a.Z > 0) && g_wk[k].hi > 0)) && (a.X < g_wk[k].lo || a.Z < g_wk[k].lo || a.X > g_wk[k].hi || a.Z > g_wk[k].hi)) { if (g_wk[k].dx > 0) wo_next_step("use \"size\":[%g,0,%g]", g_wk[k].dx, g_wk[k].dz); else wo_next_step("leave \"size\" out: this building has its own measure"); wo_fail("size: a %s goes from %g to %g m in x and z", g_wk[k].name, g_wk[k].lo, g_wk[k].hi); }
    if (k >= WK_TREE && k <= WK_LAMP) { a.H = sz[1] > 0 ? sz[1] : g_wk[k].dx; if (a.H < g_wk[k].lo || a.H > g_wk[k].hi) { wo_next_step("use \"size\":[0,%g,0]", g_wk[k].dx); wo_fail("size: a %s goes from %g to %g m high (y)", g_wk[k].name, g_wk[k].lo, g_wk[k].hi); } }
    a.storeys = (int)wo_num(js, "storeys", 0, 1, 12, k == WK_APT || k == WK_CITY ? 4 : 2); if (!a.storeys && sz[1] > 0 && k >= WK_HOUSE && k <= WK_SHOP) a.storeys = (int)wo_clamp(floor(sz[1] / 3), 1, 12);
    if (k == WK_APT && a.storeys == 1) { wo_next_step("use \"storeys\":3, or \"kind\":\"house\""); wo_fail("storeys: apartments have 2 storeys or more"); }
    if ((k == WK_HOUSE || k == WK_SHOP) && a.storeys > 3) { wo_next_step("use \"storeys\":2, or \"kind\":\"apartments\" for a tall building"); wo_fail("storeys: a %s has at most 3 storeys", g_wk[k].name); }
    a.relief = wo_num(js, "relief", wo_max(a.X, a.Z) * (wk_era(k) ? 0.05 : k == WK_FARM ? 0.075 : 0.11), 0, 200, 14); a.river = wo_flag(js, "river", 1); a.furnished = wo_flag(js, "furnished", 1); a.inside = wo_flag(js, "interiors", 1); a.veg = wo_num(js, "vegetation", 0.7, 0, 1, 0.5);
    if (wk_era(k)) { a.era = wo_word(js, "era", ER_AGES); if (a.era < 0) a.era = 0; }
    if (k >= WK_HOUSE && k <= WK_SHOP) {      /* construcao sozinha: fachada com acabamento; sem pedido, o estilo sai da semente */
        a.style = wo_word(js, "style", "plain|modern|classic|brick"); if (a.style < 0) a.style = 1 + (int)(wo_mix(ask->seed + 11) % 3);
        a.roof = 1 + wo_word(js, "roof", "flat|pitched"); if (a.roof && k != WK_HOUSE) { wo_next_step("remove \"roof\", or use \"kind\":\"house\""); wo_fail("roof: only a house chooses its roof"); }
        const int c = wo_word(js, "color", "white|cream|ochre|rose|blue|green|grey|brick"); a.paint = c < 0 ? 0 : g_wo_paint[c] + 1;
        wo_read_rooms(js, k, &a.rooms); if (a.rooms.storeys && !a.storeys) a.storeys = a.rooms.storeys;
        if (a.rooms.storeys > (a.storeys ? a.storeys : 1)) { wo_next_step("use \"storeys\":%d", a.rooms.storeys); wo_fail("storeys: the list of rooms has more storeys than the building"); }
    }
    if (a.relief > 0.3 * wo_max(a.X, a.Z) && g_wk[k].dx > 0) { wo_next_step("use \"relief\":%.0f", wo_max(a.X, a.Z) * 0.12); wo_fail("relief: %.0f m is too steep for a scene of %.0f m", a.relief, wo_max(a.X, a.Z)); }
    /* do mais rico ao mais leve; fica com o primeiro que cabe no teto */
    static const struct { int inside, tower, furnish, lod; } lv[] = {{999, 1, 1, 2}, {999, 1, 1, 1}, {999, 0, 1, 1}, {24, 0, 1, 1}, {16, 0, 1, 1}, {12, 0, 1, 1}, {8, 0, 1, 1}, {6, 0, 1, 1}, {4, 0, 1, 1}, {4, 0, 1, 0}, {3, 0, 1, 0}, {2, 0, 1, 0}, {1, 0, 1, 0}, {1, 0, 0, 0}, {0, 0, 0, 1}, {0, 0, 0, 0}};
    const int nl = (int)(sizeof lv / sizeof lv[0]); long tris = 0, least = 0; int fit = -1; uint64_t seed = ask->seed;
#define WO_FIT(first) do { fit = -1; for (int i = (first); i < nl && fit < 0; i++) { \
        wo_mem_end(); g_cfg = (WoCfg){a.inside ? lv[i].inside : 0, lv[i].tower || k == WK_APT, a.furnished && lv[i].furnish, lv[i].lod, a.veg, cap}; wo_scene(&a, seed); tris = wo_count_tris(); if (!least || tris < least) least = tris; \
        if (tris <= cap) fit = i; } } while (0)
    WO_FIT(0);
    if (fit < 0) { if (wk_land(k)) wo_next_step("ask for a smaller \"size\", or raise max_tris to %ld", least + least / 50 + 1); else wo_next_step("raise max_tris to %ld", least + least / 50 + 1); wo_fail("max_tris: this %s needs at least %ld triangles and the limit is %ld", g_wk[k].name, least, cap); }
    const int scene = k <= WK_BARN || (wk_era(k) && k < WK_TUFT);
    while (scene) {
        wo_check(); if (!g_rep.fails) break;
        if (++attempt >= 12) { char why[240]; snprintf(why, sizeof why, "%s", g_rep.first); wo_next_step("use another \"seed\", like %llu", (unsigned long long)(ask->seed + 1)); wo_fail("seed: no sound %s came out of this seed (%.200s)", g_wk[k].name, why); }
        do { seed = wo_mix(wo_mix(ask->seed) + 1000 + (uint64_t)attempt); WO_FIT(0); } while (fit < 0 && ++attempt < 12);      /* outro sorteio pode pedir outro nivel de detalhe */
        if (fit < 0) { wo_next_step("raise max_tris to %ld", tris + tris / 50); wo_fail("max_tris: this %s needs %ld triangles and the limit is %ld", g_wk[k].name, tris, cap); }
    }
#undef WO_FIT
    double lo = 1e9; for (int i = 0; i < g_sc.np; i++) { const WoPart *p = &g_sc.p[i]; lo = wo_min(lo, p->c[1] - p->h[0] * fabs(p->r[1]) - p->h[1] * fabs(p->r[4]) - p->h[2] * fabs(p->r[7])); } if (g_sc.ter.h) for (int i = 0; i < g_sc.ter.nx * g_sc.ter.nz; i++) lo = wo_min(lo, g_sc.ter.h[i]);
    double box[6]; wo_write_glb(ask->out, g_wk[k].name, wk_land(k) ? -lo : 0, box);
    if (scene) snprintf(got->note, sizeof got->note, "%s %.0f x %.0f x %.0f m, %ld triangles, %d buildings (%d with rooms), %d doors, %d plants; checked: nothing floats or overlaps, %d rooms reachable", g_wk[k].name, box[3] - box[0], box[5] - box[2], box[4] - box[1], tris, g_sc.buildings, g_sc.enterable, g_sc.nd, g_sc.plants, g_rep.rooms);
    else snprintf(got->note, sizeof got->note, "%s %.2f x %.2f x %.2f m, %ld triangles", g_wk[k].name, box[3] - box[0], box[4] - box[1], box[5] - box[2], tris);
    wo_mem_end(); return 1;
}
