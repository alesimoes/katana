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
    "The answer counts what came from the map and what was assumed. If the name fits several places the answer lists them: ask the user which one. op=\"fetch\" only downloads, into the folder out: map, relief, outlines, heights, places, photos, credits, with sizes and what was missing. For an invented city use StudioWorld.";
static const char CT_STCITY_PROPS[] =
    "\"op\": {\"type\": \"string\", \"enum\": [\"make\", \"fetch\"], \"description\": \"make (default): the whole model; fetch: only the data, out is a folder\"}, \"place\": {\"type\": \"string\", \"description\": \"Neighbourhood, city, state or country, separated by commas\"}, \"out\": {\"type\": \"string\", \"description\": \".glb to write; with fetch, a folder\"}, "
    "\"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, 0, z] in metres, 40 to 2000 (default 300)\"}, "
    "\"center\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[latitude, longitude]; default the middle of the place\"}, "
    "\"previews\": {\"type\": \"integer\", \"description\": \"Pictures to take, 0 to 6 (default 0)\"}, \"photos\": {\"type\": \"string\", \"description\": \"Folder with photos of the place taken by the user: their colours go to the facades\"}, "
    "\"map\": {\"type\": \"string\", \"description\": \"Instead of place, the user's own .osm or .osm.pbf file; nothing is downloaded\"}, \"relief\": {\"type\": \"string\", \"description\": \"With map: .hgt or .tif file (or a list)\"}, "
    "\"fill\": {\"type\": \"boolean\", \"description\": \"Add the houses, poles, walls, corner signs and trees that maps leave out (default true)\"}, "
    "\"interiors\": {\"type\": \"integer\", \"description\": \"How many buildings near the center get rooms (default 0)\"}, \"vegetation\": {\"type\": \"number\", \"description\": \"0 to 1\"}, "
    "\"drive\": {\"type\": \"string\", \"enum\": [\"right\", \"left\"], \"description\": \"Side of the traffic; default from the country\"}, "
    "\"models\": {\"type\": \"object\", \"description\": \"Your .glb files by kind, as in StudioWorld: tree pine palm shrub car streetlamp bench busstop bin hydrant sign\"}, "
    "\"textures\": {\"type\": \"object\", \"description\": \"Your photo textures by surface, as in StudioWorld\"}, \"max_tris\": {\"type\": \"integer\"}, \"seed\": {\"type\": \"integer\"}";
static const char CT_CITY_SKILL[] =
    "---\nname: real-city\nwhen: Get the map, data or photos of a real city or neighbourhood, or build it in 3D, or take a picture of one already built\nneeds: place\nargs: place\n---\nsteps:\n"
    "1. Only the map, the data or the photos: StudioCity(op=\"fetch\", place=\"$place\", size=[400,0,400], out=\"maps/NAME\") => a list of files with sizes, then `missing:`\n"
    "2. The city in 3D: StudioCity(place=\"$place\", size=[400,0,400], previews=2, out=\"parts/NAME.glb\"); it downloads by itself, fetch is not needed before => \"studio part: ok\"\n"
    "3. If the answer lists several places with the same name, show the list, ask the user which one and repeat with state and country in place => one place\n"
    "4. Another picture: Bash(katana studio city shot parts/NAME.glb view.png X Y Z X Y Z), from where and to where in metres, eyes 1.6 above the ground; points are in parts/NAME-places.json and in extras.world.spots of the .glb => view.png exists\n"
    "5. Tell the user what came from the map, what was measured and what was assumed, as the answer counts them, and what was missing => said\n"
    "done: the files exist and the user knows what is real and what is assumed\n"
    "report: folder or .glb, pictures, what was missing, and that the credits file must be shown with the game\n"
    "fail: do only what the error says under Next. Never look for maps or photos in another way, never invent streets. For a whole game use the skill game-project\n";
static char *ct_city_skill(void) { return strdup(CT_CITY_SKILL); }
STT_TOOL(ct_stcity, {
    char *op = ct_str(js, end, "op"); const int fetch = op && !strcmp(op, "fetch"); if (op && op[0] && !fetch && strcmp(op, "make")) { snprintf(out, cap, "error: op \"%.40s\" does not exist. Use one of: make, fetch", op); free(op); return; } free(op);
    if (fetch) {
        static const char EX[] = "StudioCity(op=\"fetch\", place=\"<neighbourhood, city, country>\", out=\"maps/centre\")"; char *pl = stt_need(js, end, "place", EX, out, cap), *d = pl ? stt_need(js, end, "out", EX, out, cap) : NULL; if (!d) { free(pl); return; }
        const char *a, *b; double sz[3] = {0, 0, 0}; char s[60]; if (ct_find(js, end, "size", &a, &b) && *a == '[') { char *e = (char *)a + 1; for (int i = 0; i < 3 && e < b; i++) { sz[i] = strtod(e, &e); while (e < b && (*e == ',' || *e == ' ')) e++; } if (!(sz[2] > 0)) sz[2] = sz[1]; }
        StRun r = stt_new("studio"); stt_word(&r, "city"); stt_word(&r, "fetch"); stt_word(&r, pl); stt_word(&r, "-o"); stt_word(&r, d); if (sz[0] > 0) { snprintf(s, sizeof s, "%.0f,%.0f", sz[0], sz[2] > 0 ? sz[2] : sz[0]); stt_word(&r, "--size"); stt_word(&r, s); }
        if (!ct_find(js, end, "photos", &a, &b) || *a != 'f') stt_word(&r, "--photos"); free(pl); free(d); stt_go(&r, out, cap); return;
    }
    stt_part(js, end, out, cap, "citymap", "citymap", NULL, "StudioCity(place=\"<neighbourhood, city, country>\", size=[400,0,400], previews=2, out=\"parts/centre.glb\")");
})
