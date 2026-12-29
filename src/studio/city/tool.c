/* ---------- studio/city/tool.c: ferramenta do modulo studio_city (docs/studio/city.md) ----------
 * A cena sai de src/body/city_*.c; as texturas e os modelos do usuario entram pelo mesmo caminho do StudioWorld (studio/world/dress.c). */
#include "weld.c"
/* planta sem modelo do usuario: as de city_tree.c, cada uma uma vez no arquivo e repetida por referencia */
static int ct_city_dress(const StAsk *ask, StGot *got) {
    static const struct { const char *model, *kind; int n; } P[] = {{"tree", "broad", 2}, {"tree", "round", 2}, {"pine", "pine", 1}, {"palm", "palm", 1}, {"shrub", "shrub", 2}}; char tmp[16][1300]; int nt = 0, bad = 0;
    char e[200]; StJ *j = sj_parse(ask->spec, strlen(ask->spec), e, sizeof e); if (!j || j->t != SJ_OBJ || sj_d(j, "plain", 0) != 0 || sj_d(j, "vegetation", 1) <= 0) { sj_free(j); return wd_make_by(city_make, ask, got); }
    StJ *m = sj_get(j, "models"); if (!m || m->t != SJ_OBJ) { sj_set(j, "models", sj_new(SJ_OBJ)); m = sj_get(j, "models"); } const char *keep = sj_s(j, "plants", NULL); int own[5]; for (int i = 0; i < 5; i++) own[i] = sj_get(m, P[i].model) != NULL;
    for (int i = 0; i < 5 && !bad; i++) for (int k = 0; k < P[i].n && !own[i] && !bad; k++) {
        char *f = tmp[nt]; if (keep) snprintf(f, 1300, "%s/plant-%s-%d.glb", keep, P[i].kind, k); else snprintf(f, 1300, "%s.plant%d.glb", ask->out, nt); nt++;
        if (!keep || access(f, R_OK)) { const StAsk a = {"plant", P[i].kind, "{\"px\":512}", f, {0, 0, 0}, 11 + (uint64_t)k * 7, 0}; StGot g; if (!wd_make_by(city_tree, &a, &g)) { *got = g; bad = 1; break; } }
        StJ *l = sj_get(m, P[i].model); if (!l) { sj_set(m, P[i].model, sj_new(SJ_ARR)); l = sj_get(m, P[i].model); } sj_push(l, sj_str(f));
    }
    int ok = 0; if (!bad) { StB s = {0}; sj_write(&s, j, 0); StAsk a = *ask; a.spec = s.p; ok = wd_make_by(city_make, &a, got); free(s.p); if (ok) cw_file(ask->out); char *y = strstr(got->note, "\nyour models: "); if (ok && y) memcpy(y, "\nplaced once:  ", 14); }
    if (!keep) for (int i = 0; i < nt; i++) remove(tmp[i]);
    sj_free(j); return ok;
}
static int cf_tool(const StAsk *ask, StGot *got);
static int ct_city_make(const StAsk *ask, StGot *got) { return cf_tool(ask, got); }
static const char CT_STCITY_DESC[] =
    "Make a real place, in any city of the world, as one .glb: give its name in place and the tool does the rest: finds it, downloads the map, the relief, building outlines and freely licensed photos (kept in a cache), "
    "models streets, crossings, sidewalks, bridges, water, parks, trees and buildings on their outline in the style of the country, puts the names of shops and services on them, takes pictures and writes the credits. "
    "The answer counts what came from the map and what was assumed. If the name fits several places the answer lists them: ask the user which one. For an invented city use StudioWorld.";
static const char CT_STCITY_PROPS[] =
    "\"place\": {\"type\": \"string\", \"description\": \"Neighbourhood, city, state or country, separated by commas\"}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, "
    "\"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, 0, z] in metres, 40 to 2000 (default 300)\"}, "
    "\"center\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[latitude, longitude]; default the middle of the place\"}, "
    "\"previews\": {\"type\": \"integer\", \"description\": \"Pictures to take, 0 to 6 (default 0)\"}, \"photos\": {\"type\": \"string\", \"description\": \"Folder with photos of the place taken by the user: their colours go to the facades\"}, "
    "\"map\": {\"type\": \"string\", \"description\": \"Instead of place, the user's own .osm or .osm.pbf file; nothing is downloaded\"}, \"relief\": {\"type\": \"string\", \"description\": \"With map: .hgt or .tif file (or a list)\"}, "
    "\"fill\": {\"type\": \"boolean\", \"description\": \"Add the houses, poles, walls, corner signs and trees that maps leave out (default true)\"}, "
    "\"interiors\": {\"type\": \"integer\", \"description\": \"How many buildings near the center get rooms (default 0)\"}, \"vegetation\": {\"type\": \"number\", \"description\": \"0 to 1\"}, "
    "\"drive\": {\"type\": \"string\", \"enum\": [\"right\", \"left\"], \"description\": \"Side of the traffic; default from the country\"}, "
    "\"models\": {\"type\": \"object\", \"description\": \"Your .glb files by kind, as in StudioWorld: tree pine palm shrub car streetlamp bench busstop bin hydrant sign\"}, "
    "\"textures\": {\"type\": \"object\", \"description\": \"Your photo textures by surface, as in StudioWorld\"}, \"max_tris\": {\"type\": \"integer\"}, \"seed\": {\"type\": \"integer\"}";
STT_TOOL(ct_stcity, { stt_part(js, end, out, cap, "citymap", "citymap", NULL, "StudioCity(place=\"<neighbourhood, city, country>\", size=[400,0,400], previews=2, out=\"parts/centre.glb\")"); })
