/* ---------- body/city_make.c: o pedido, o detalhe dentro do teto de triangulos, a conferencia e os creditos ----------
 * Mesmo contrato de world_make.c: grava um arquivo, nao imprime, nao encerra o processo; erro com a chave e a proxima acao. */
#define CITY_HELP "any real place by its name (or from your own map file): real streets, bridges, buildings, water, parks, street details"
#define CITY_SAMPLE "{\"kind\":\"citymap\",\"place\":\"<neighbourhood, city, country>\",\"size\":[400,0,400]}"
#define CI_CREDIT "\xc2\xa9 OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)"
static struct { int nan, sunk, onroad; char first[160]; } g_ck;
static void ci_put_str(WoStr *s, const char *v) { wo_sf(s, "\""); for (; v && *v; v++) if (*v == '"' || *v == '\\') wo_sf(s, "\\%c", *v); else if ((unsigned char)*v < 32) wo_sf(s, " "); else wo_sf(s, "%c", *v); wo_sf(s, "\""); }
static void ci_verify(void) {      /* na geometria pronta: numeros finitos; relevo que entra em construcao; construcao sobre a pista */
    memset(&g_ck, 0, sizeof g_ck);
    for (int i = 0; i < g_sc.np; i++) for (int k = 0; k < 3; k++) if (!(fabs(g_sc.p[i].c[k]) < 1e5) || !(g_sc.p[i].h[k] >= 0 && g_sc.p[i].h[k] < 1e4)) { g_ck.nan++; snprintf(g_ck.first, sizeof g_ck.first, "part of %s", g_wm[g_sc.p[i].mat].name); }
    for (int i = 0; i < g_sc.nm; i++) for (int v = 0; v < g_sc.m[i].nv; v++) for (int k = 0; k < 3; k++) if (!(fabs(g_sc.m[i].v[v].p[k]) < 1e5f) || !(fabs(g_sc.m[i].v[v].n[k]) < 1.01f)) { g_ck.nan++; snprintf(g_ck.first, sizeof g_ck.first, "%s", g_sc.m[i].name); }
    for (int i = 0; i < g_cb.n; i++) {
        const CiB *b = &g_cb.b[i]; const CiPoly *q = b->q; int in = 0, road = 0, sunk = 0; if (b->minh > 0.1 || b->kind == CB_CARPORT) continue;
        for (int k = 0; k < 144; k++) { const double x = wo_lerp(q->x0, q->x1, (k % 12 + 0.5) / 12), z = wo_lerp(q->z0, q->z1, (k / 12 + 0.5) / 12); if (!ci_inbox(x, z, 0) || !ci_in(q, x, z)) continue; in++; if (ci_sdf(q, x, z) > -2 * g_cgr.ter.cell) { road += ci_f(g_cgr.fr, x, z) < -0.3; continue; } road += ci_f(g_cgr.fr, x, z) < -0.3; sunk += wo_h(x, z) > b->floor + 0.02; }
        g_ck.sunk += sunk > 0; g_ck.onroad += in && road * 12 > in;
    }
    if (g_ck.nan) { wo_next_step("use another \"center\", or a smaller size"); wo_fail("map: %d values out of range in the scene (%s)", g_ck.nan, g_ck.first); }
}
static void ci_place1(WoStr *s, int *first, const char *name, int t0, int nt, double la, double lo) {
    static const char *const K[] = {"shop", "amenity", "tourism", "historic", "leisure", "office", "craft", "healthcare", "building", "landuse", "natural"}; const char *k = "place", *v = "yes"; for (size_t i = 0; i < sizeof K / sizeof *K; i++) { const char *t = ci_tag(t0, nt, K[i]); if (t) { k = K[i]; v = t; break; } }
    wo_sf(s, "%s{\"name\":", *first ? "" : ","); *first = 0; ci_put_str(s, name); wo_sf(s, ",\"kind\":"); char b[200]; snprintf(b, sizeof b, "%s=%.150s", k, v); ci_put_str(s, b); wo_sf(s, ",\"at\":[%.6f,%.6f]}", la, lo);
}
static void ci_extras(WoStr *s, double base) {      /* de onde veio cada coisa: quem usa a cidade confere e corrige */
    static const char *const H[] = {"height", "levels", "neighbours", "rule", "measured"}; double la, lo; ci_to_ll(0, 0, &la, &lo);
    wo_sf(s, "\"map\":{\"attribution\":\"%s\",\"license\":\"https://opendatacommons.org/licenses/odbl/1-0/\"", CI_CREDIT); if (g_ncd) { wo_sf(s, ",\"relief\":"); ci_put_str(s, g_cd[0].credit); }
    wo_sf(s, ",\"origin\":{\"lat\":%.7f,\"lon\":%.7f,\"elevation\":%.2f},\"axes\":\"+x east, -z north, metres\",\"country\":\"%s\",\"size\":[%.1f,%.1f],\"streets\":[", la, lo, base, g_rg_cc, g_cn.X, g_cn.Z); int f = 1;
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *t = &g_cn.st[i]; if (t->cls == CS_RAIL) continue; wo_sf(s, "%s{\"way\":%lld,\"class\":\"%s\",\"name\":", f ? "" : ",", (long long)g_cm.wy[t->way].id, ci_tag(g_cm.wy[t->way].t0, g_cm.wy[t->way].nt, "highway")); f = 0; ci_put_str(s, t->name ? t->name : ""); wo_sf(s, ",\"width\":%.2f,\"lanes\":%d,\"oneway\":%d,\"bridge\":%s,\"line\":[", 2 * t->hw, t->lanes, t->oneway, t->bridge ? "true" : "false"); for (int k = 0; k < t->nv; k++) { const CiV *v = ST_V(t, k); wo_sf(s, "%s%.2f,%.2f,%.2f", k ? "," : "", v->x, v->y, v->z); } wo_sf(s, "]}"); }
    wo_sf(s, "],\"buildings\":["); f = 1;
    for (int i = 0; i < g_cb.n; i++) { const CiB *b = &g_cb.b[i]; if (b->q->id < 0) wo_sf(s, "%s{\"%s\":true,\"kind\":\"%s\",\"name\":", f ? "" : ",", b->q->id <= -CI_FOOT ? "outline" : "assumed", g_cb_name[b->kind]); else wo_sf(s, "%s{\"%s\":%lld,\"kind\":\"%s\",\"name\":", f ? "" : ",", b->q->rel ? "relation" : "way", (long long)b->q->id, g_cb_name[b->kind]); f = 0; ci_put_str(s, b->name ? b->name : ""); wo_sf(s, ",\"look\":\"%s\",\"levels\":%d,\"height\":%.2f,\"height_from\":\"%s\",\"roof\":\"%s\",\"roof_from\":\"%s\",\"at\":[%.2f,%.2f,%.2f]}", b->look == 1 ? "old" : b->look == 3 ? "recent" : "common", b->levels, b->wall + (b->shape == CR_FLAT ? 0 : b->rise), H[b->hsrc], g_cr_name[b->shape], b->shaped ? "map" : "rule", b->cx, b->floor, b->cz); }
    wo_sf(s, "],\"places\":["); f = 1;      /* o que tem nome e tipo no mapa: comercio, servicos, atracoes */
    for (int i = 0; i < g_cp2.n; i++) { const CiPoi *p = &g_cp2.p[i]; const CiNode *n = &g_cm.nd[p->node]; ci_place1(s, &f, p->name, n->t0, n->nt, n->lat, n->lon); }
    for (int i = 0; i < g_cb.n; i++) { const CiB *b = &g_cb.b[i]; if (b->part || b->q->id < 0 || !ci_tag(b->q->t0, b->q->nt, "name")) continue; double pa, po; ci_to_ll(b->cx, b->cz, &pa, &po); ci_place1(s, &f, ci_tag(b->q->t0, b->q->nt, "name"), b->q->t0, b->q->nt, pa, po); }
    for (int i = 0; i < g_cn.nld; i++) { const CiPoly *q = &g_cn.ld[i].q; const char *nm = ci_tag(q->t0, q->nt, "name"); double pa, po; if (!nm) continue; ci_to_ll((q->x0 + q->x1) / 2, (q->z0 + q->z1) / 2, &pa, &po); ci_place1(s, &f, nm, q->t0, q->nt, pa, po); }
    wo_sf(s, "]}");
}
static void ci_patch(const char *path, const WoStr *ex, const WoStr *sp) {      /* credito em asset.copyright e origem em extras da raiz do GLB pronto */
    size_t n; uint8_t *b = ci_slurp(path, "out", &n); uint32_t h[5]; memcpy(h, b, 20); size_t jl = h[3]; while (jl && b[20 + jl - 1] == ' ') jl--;
    static const char A[] = "{\"asset\":{"; if (n < 28 || memcmp(b + 20, A, sizeof A - 1) || b[20 + jl - 1] != '}') wo_fail("the GLB did not take the credit of the map");
    WoStr j = {0}; wo_sf(&j, "%s\"copyright\":\"%s", A, CI_CREDIT); if (g_ncd) wo_sf(&j, "; %s", g_cd[0].credit); wo_sf(&j, "\",");
    { static const char W[] = "\"world\":{\"kind\":"; char *at = memmem(b + 20, jl, W, sizeof W - 1); if (!at) wo_fail("the GLB did not take the named places"); const size_t p = (size_t)((uint8_t *)at - b) + 9, extra = sp->n; uint8_t *nb = wo_alloc(n + extra + 1); memcpy(nb, b, p); memcpy(nb + p, sp->p, extra); memcpy(nb + p + extra, b + p, n - p); wo_free(b); b = nb; n += extra; h[3] += (uint32_t)extra; jl += extra; }
    const size_t mid = jl - (sizeof A - 1) - 1; j.p = wo_grow(j.p, j.n + 1, j.n + mid + ex->n + 40); memcpy(j.p + j.n, b + 20 + sizeof A - 1, mid); j.n += mid; j.p[j.n] = 0; wo_sf(&j, ",\"extras\":{"); j.p = wo_grow(j.p, j.n + 1, j.n + ex->n + 40); memcpy(j.p + j.n, ex->p, ex->n + 1); j.n += ex->n; wo_sf(&j, "}}"); while (j.n & 3) wo_sf(&j, " ");
    const size_t rest = 20 + (size_t)h[3]; h[2] = (uint32_t)(20 + j.n + n - rest); h[3] = (uint32_t)j.n; FILE *f = fopen(path, "wb"); int ok = f && fwrite(h, 4, 5, f) == 5 && fwrite(j.p, 1, j.n, f) == j.n && fwrite(b + rest, 1, n - rest, f) == n - rest; if (f) ok &= fclose(f) == 0;
    if (!ok) { remove(path); wo_next_step("free some disk space and ask again"); wo_fail("the disk did not take the whole file"); }
    wo_free(b);
}
/* so a lista do que tem nome no mapa, sem modelar (katana studio city fetch); devolve quantos, -1 = erro */
static int city_places(const char *map, double la, double lo, double sx, double sz, const char *out, char *err, size_t ecap) {
    wo_mem_begin((size_t)2 << 30); g_wo.err[0] = 0; memset(&g_cn, 0, sizeof g_cn); if (setjmp(g_wo.jb)) { snprintf(err, ecap, "%s", g_wo.err); wo_mem_end(); return -1; }
    ci_read_map(map); ci_proj_begin(la, lo); g_cn.X = sx; g_cn.Z = sz; WoStr s = {0}; int f = 1, n = 0; double x, z; wo_sf(&s, "[");
    for (int i = 0; i < g_cm.nnd; i++) { const CiNode *d = &g_cm.nd[i]; const char *nm = d->nt ? ci_tag(d->t0, d->nt, "name") : NULL; if (!nm || ci_poi_type(d->t0, d->nt) < 0) continue; ci_to_m(d->lat, d->lon, &x, &z); if (!ci_inbox(x, z, 0)) continue; ci_place1(&s, &f, nm, d->t0, d->nt, d->lat, d->lon); n++; }
    for (int i = 0; i < g_cm.nwy; i++) { const CiWay *w = &g_cm.wy[i]; const char *nm = w->nt ? ci_tag(w->t0, w->nt, "name") : NULL; if (!nm || !w->nr || (ci_poi_type(w->t0, w->nt) < 0 && !ci_is(w->t0, w->nt, "building", "*") && !ci_is(w->t0, w->nt, "leisure", "*") && !ci_is(w->t0, w->nt, "tourism", "*"))) continue; const CiNode *a = &g_cm.nd[g_cm.ref[w->r0]], *b = &g_cm.nd[g_cm.ref[w->r0 + w->nr / 2]]; const double pa = (a->lat + b->lat) / 2, po = (a->lon + b->lon) / 2; ci_to_m(pa, po, &x, &z); if (!ci_inbox(x, z, 0)) continue; ci_place1(&s, &f, nm, w->t0, w->nt, pa, po); n++; }
    wo_sf(&s, "]\n"); FILE *o = fopen(out, "wb"); if (!o || fwrite(s.p, 1, s.n, o) != s.n) n = -1; if (o && fclose(o)) n = -1; if (n < 0) snprintf(err, ecap, "%s could not be written", out); wo_mem_end(); return n;
}
static int city_make(const StAsk *ask, StGot *got) {
    memset(got, 0, sizeof *got); wo_mem_begin((size_t)3 << 30); g_wo.err[0] = g_wo.next[0] = 0; memset(&g_sc, 0, sizeof g_sc); g_ncd = 0; memset(&g_cn, 0, sizeof g_cn); memset(&g_cu, 0, sizeof g_cu);
    if (setjmp(g_wo.jb)) { snprintf(got->error, sizeof got->error, "%s", g_wo.err); snprintf(got->next, sizeof got->next, "%s", g_wo.next[0] ? g_wo.next : "use another \"center\""); wo_mem_end(); memset(&g_sc, 0, sizeof g_sc); return 0; }
    const char *js = ask->spec; char path[1200]; const char *v = wo_key(js, "map");
    if (!v || !ci_json_str(v, path, sizeof path)) { wo_next_step("use \"map\":\"maps/centre.osm\" (exported from openstreetmap.org, or cut with osmium)"); wo_fail("map: give the path of an .osm or .osm.pbf file"); }
    const double drive_auto = wo_word(js, "drive", "right|left"); g_cu.fill = wo_flag(js, "fill", 1); g_cu.veg = wo_num(js, "vegetation", 0.7, 0, 1, 0.5); g_cb.askinside = 0; const int inside = (int)wo_num(js, "interiors", 0, 0, 200, 4); const int have_car = wo_has(WG_CAR);
    double sx = ask->size[0], sz = ask->size[2]; for (int i = 0; i < 3; i++) if (!(ask->size[i] >= 0 && ask->size[i] < 1e6)) { wo_next_step("use \"size\":[400,0,300]"); wo_fail("size: must be three numbers in metres, 0 where it is free"); }
    ci_read_map(path);
    double la = (g_cm.bb[0] + g_cm.bb[2]) / 2, lo = (g_cm.bb[1] + g_cm.bb[3]) / 2; v = wo_key(js, "center");
    if (v && strncmp(v, "null", 4)) { char *e, *g; int ok = *v == '['; if (ok) { la = strtod(v + 1, &e); while (isspace((unsigned char)*e)) e++; ok = e > v + 1 && *e == ','; if (ok) { lo = strtod(e + 1, &g); ok = g > e + 1; } }
        if (!ok || la < g_cm.bb[0] || la > g_cm.bb[2] || lo < g_cm.bb[1] || lo > g_cm.bb[3]) { wo_next_step("use \"center\":[%.5f,%.5f]", (g_cm.bb[0] + g_cm.bb[2]) / 2, (g_cm.bb[1] + g_cm.bb[3]) / 2); wo_fail("center: must be [latitude, longitude] inside the map, which goes from %.5f,%.5f to %.5f,%.5f", g_cm.bb[0], g_cm.bb[1], g_cm.bb[2], g_cm.bb[3]); } }
    ci_proj_begin(la, lo); double x0, z0, x1, z1; ci_to_m(g_cm.bb[0], g_cm.bb[1], &x0, &z0); ci_to_m(g_cm.bb[2], g_cm.bb[3], &x1, &z1);
    if (!(sx > 0)) sx = wo_clamp(2 * wo_min(-x0, x1), 40, 600);
    if (!(sz > 0)) sz = wo_clamp(2 * wo_min(z0, -z1), 40, 600);
    if (sx < 40 || sz < 40 || sx > 2000 || sz > 2000) { wo_next_step("use \"size\":[400,0,300]"); wo_fail("size: a real place goes from 40 to 2000 m in x and z"); }
    const long cap = ask->max_tris > 0 ? ask->max_tris : 4000000; const double cell = wo_max(sx, sz) > 1300 ? 4 : wo_max(sx, sz) > 900 ? 3 : 2; g_cn.X = 2 * cell * ceil(sx / 2 / cell - 1e-9); g_cn.Z = 2 * cell * ceil(sz / 2 / cell - 1e-9); g_cn.seed = ask->seed; g_cn.cosr = cos(la * CI_RAD);
    ci_region(js); g_cu.lefty = drive_auto < 0 ? ci_has_cc(g_rg_left, g_rg_cc) : drive_auto > 0; g_cu.yellow = ci_has_cc(g_rg_yellow, g_rg_cc) ? (la < 13 ? 2 : 1) : 0;
    /* relevo: um arquivo ou uma lista deles */
    v = wo_key(js, "relief"); g_cn.flat = !v || !strncmp(v, "null", 4);
    if (!g_cn.flat) {
        double box[4] = {90, 180, -90, -180}; for (int i = 0; i < 4; i++) { double a, o; ci_to_ll((i & 1 ? 1 : -1) * (g_cn.X / 2 + 150), (i & 2 ? 1 : -1) * (g_cn.Z / 2 + 150), &a, &o); box[0] = wo_min(box[0], a); box[1] = wo_min(box[1], o); box[2] = wo_max(box[2], a); box[3] = wo_max(box[3], o); }
        const int list = *v == '['; if (list) v++;
        do { while (isspace((unsigned char)*v) || *v == ',') v++; const char *e = ci_json_str(v, path, sizeof path); if (!e) { wo_next_step("use \"relief\":\"maps/S23W044.hgt\""); wo_fail("relief: give the path of an .hgt or GeoTIFF file, or a list of paths"); } ci_read_dem(path, box); v = e; while (isspace((unsigned char)*v)) v++; } while (list && *v == ',');
        int miss = 0; double low = 1e9; for (int i = 0; i < 400; i++) { const double h = ci_elev(wo_lerp(-0.5, 0.5, (i % 20) / 19.0) * g_cn.X, wo_lerp(-0.5, 0.5, (i / 20) / 19.0) * g_cn.Z); if (h < -1e8) miss++; else low = wo_min(low, h); }
        if (miss > 8) { wo_next_step("give the relief file that covers latitude %.3f, longitude %.3f, or leave relief out for flat ground", la, lo); wo_fail("relief: the files cover only %d%% of the place", (400 - miss) / 4); }
        g_cn.base = low;
    }
    { double box[4] = {90, 180, -90, -180}; for (int i = 0; i < 4; i++) { double a, o; ci_to_ll((i & 1 ? 1 : -1) * (g_cn.X / 2 + 60), (i & 2 ? 1 : -1) * (g_cn.Z / 2 + 60), &a, &o); box[0] = wo_min(box[0], a); box[1] = wo_min(box[1], o); box[2] = wo_max(box[2], a); box[3] = wo_max(box[3], o); } ci_heights(js, box); g_ci_js = js; }
    g_cf2.feet = 0; g_cf2.path[0] = 0; v = wo_key(js, "footprints"); if (v && strncmp(v, "null", 4) && !ci_json_str(v, g_cf2.path, sizeof g_cf2.path)) { wo_next_step("use \"footprints\":\"maps/buildings.geojsonl\""); wo_fail("footprints: give the path of a file with one GeoJSON polygon per line"); }
    ci_colors(js); g_cn.infill = wo_flag(js, "infill", g_cu.fill); ci_collect(); if (!g_cn.nst && !g_cn.nbd) { wo_next_step("use a \"center\" on a mapped street"); wo_fail("center: the map has no street and no building there"); }
    ci_water(); ci_levels(); ci_fields(cell); wo_scene_begin(ask->seed); g_sc.ter = g_cgr.ter; g_wo_uv = 0; ci_plan_all(); g_cb.askinside = inside; g_cu.cars = have_car ? 0.35 : 0;
    /* do mais rico ao mais leve; fica com o primeiro que cabe. near mid: ate onde vai a fachada completa e a janela com vao */
    static const struct { double near, mid, tile; int lod; double veg; } lv[] = {{1e9, 1e9, 60, 2, 1}, {1e9, 1e9, 45, 1, 1}, {1e9, 1e9, 30, 1, 1}, {170, 1e9, 30, 1, 1}, {120, 1e9, 30, 1, 1}, {90, 1e9, 30, 1, 1}, {90, 300, 30, 1, 0.8}, {60, 180, 25, 1, 0.6}, {40, 110, 0, 0, 0.6}, {25, 70, 0, 0, 0.4}, {0, 45, 0, 0, 0.3}, {0, 0, 0, 0, 0.15}, {0, 0, 0, 0, 0}}; const double veg = g_cu.veg;
    const int nl = (int)(sizeof lv / sizeof *lv); long tris = 0; int fit = -1, i; void *mark = wo_alloc(8);
    for (i = 0; i < nl && fit < 0; i++) {
        while ((void *)(g_wo.head.next + 1) != mark) wo_free(g_wo.head.next + 1);
        wo_scene_begin(ask->seed); g_sc.ter = g_cgr.ter; memset(&g_ci_mh, 0, sizeof g_ci_mh); g_cb.flat = 0; g_cb.askinside = i + 3 < nl ? inside : 0; g_wo_style = g_wo_roofask = 0; g_wo_paintask = 0; memset(&g_wo_rooms, 0, sizeof g_wo_rooms); g_cfg = (WoCfg){inside, 1, 1, lv[i].lod, veg, cap};
        const int fill = g_cu.fill, lefty = g_cu.lefty, yellow = g_cu.yellow; const double cars = g_cu.cars; memset(&g_cu, 0, sizeof g_cu); g_cu.fill = fill; g_cu.lefty = lefty; g_cu.yellow = yellow; g_cu.cars = cars; g_cu.veg = veg * lv[i].veg; g_cu.lod = lv[i].lod; g_cu.left = cap;
        g_cb.tile = lv[i].tile; ci_ground(); ci_buildings(lv[i].near, lv[i].mid); tris = wo_count_tris(); if (tris > cap && i + 1 < nl) continue;
        ci_details(); tris = wo_count_tris(); if (tris <= cap) fit = i;
    }
    if (fit < 0) { wo_next_step("ask for a smaller \"size\", or raise max_tris to %ld", tris + tris / 50 + 1); wo_fail("max_tris: this place needs at least %ld triangles and the limit is %ld", tris, cap); }
    ci_verify();
    g_sc.spawn = wo_v(0, ci_top(0, 0), 0); for (int k = 0; k < 4000; k++) { const double r = 0.6 * sqrt(k) * 1.2, x = r * cos(k * 2.399963), z = r * sin(k * 2.399963); if (ci_inbox(x, z, -2) && ci_f(g_cgr.fr, x, z) > 0.6 && (ci_f(g_cgr.fs, x, z) < -0.4 || ci_f(g_cgr.fp, x, z) < -0.5) && ci_free(x, z, 0.5)) { g_sc.spawn = wo_v(x, ci_top(x, z), z); break; } }
    double low = 1e9; for (int k = 0; k < g_cgr.ter.nx * g_cgr.ter.nz; k++) low = wo_min(low, g_cgr.ter.h[k]);
    double box[6]; wo_write_glb(ask->out, "citymap", -low, box); for (int k = 0; k < g_cn.nv; k++) g_cn.v[k].y -= low; for (int k = 0; k < g_cb.n; k++) g_cb.b[k].floor -= low;
    WoStr ex = {0}, sp = {0}; ci_spots(&sp, low); ci_extras(&ex, g_cn.base + low); ci_patch(ask->out, &ex, &sp);
    double km = 0; int cross = 0; for (int k = 0; k < g_cn.nst; k++) if (!g_cs[g_cn.st[k].cls].path) km += g_cn.st[k].len; for (int k = 0; k < g_cgr.ncr; k++) cross += g_cgr.cr[k].paint;
    char clr[40] = ""; if (g_cn.bridges && g_cn.clear < 1e8) snprintf(clr, sizeof clr, " (%.1f m clear)", g_cn.clear);
    int n = snprintf(got->note, sizeof got->note, "%.0f x %.0f m at %.5f,%.5f, relief %s, %ld triangles; %.1f km of streets, %d bridges%s, %d crossings; %d buildings (%d on outlines from footprints, %d assumed on frontage nobody drew; %d with rooms), height from the map in %d, measured from above in %d, from neighbours in %d, by rule in %d; from the map: %d poles and lamps, %d trees; assumed: %d poles, %d plants, %d front walls", g_cn.X, g_cn.Z, la, lo, g_cn.flat ? "none (flat)" : strstr(g_cd[0].credit, "Copernicus") ? "Copernicus" : strstr(g_cd[0].credit, "SRTM") ? "SRTM" : "from your file", tris, km / 1000, g_cn.bridges, clr, cross, g_cb.n, g_cf2.feet, g_cp2.made, g_cb.inside, g_cb.by[0] + g_cb.by[1], g_cb.by[4], g_cb.by[2], g_cb.by[3], g_cu.poles + g_cu.lamps, g_cu.trees, g_cu.gp, g_cu.gt, g_cu.gw);
    if (g_ck.onroad && n < 540) n += snprintf(got->note + n, sizeof got->note - (size_t)n, "; %d buildings touch a street", g_ck.onroad);
    if (g_ck.sunk && n < 540) n += snprintf(got->note + n, sizeof got->note - (size_t)n, "; %d with ground above the floor", g_ck.sunk);
    if (g_cn.minclear_bad && n < 540) n += snprintf(got->note + n, sizeof got->note - (size_t)n, "; %d bridge spans too low", g_cn.minclear_bad);
    if (n < 500) snprintf(got->note + n, sizeof got->note - (size_t)n, ". Show the credit: \xc2\xa9 OpenStreetMap contributors (ODbL)");
    wo_mem_end(); memset(&g_sc, 0, sizeof g_sc); return 1;
}
