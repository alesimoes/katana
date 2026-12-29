/* ---------- studio/city/tool.c: ferramenta do modulo studio_city (docs/studio/city.md) ----------
 * A cena sai de src/body/city_*.c; as texturas e os modelos do usuario entram pelo mesmo caminho do StudioWorld (studio/world/dress.c). */
static int ct_city_make(const StAsk *ask, StGot *got) { return wd_make_by(city_make, ask, got); }
static const char CT_STCITY_DESC[] =
    "Make a real place as one .glb from map files the user has: an OpenStreetMap extract (.osm or .osm.pbf) and a relief file (.hgt or GeoTIFF). Real streets, crossings, sidewalks, bridges, water, parks and buildings on their outline; "
    "nothing is downloaded. The answer counts what came from the map and what was assumed. Show the credit \"\xc2\xa9 OpenStreetMap contributors\" with the result. For an invented city use StudioWorld.";
static const char CT_STCITY_PROPS[] =
    "\"map\": {\"type\": \"string\", \"description\": \".osm or .osm.pbf file\"}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, "
    "\"relief\": {\"type\": \"string\", \"description\": \".hgt or .tif file (or a list of files); without it the ground is flat\"}, "
    "\"center\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[latitude, longitude]; default the middle of the map\"}, "
    "\"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, 0, z] in metres, 40 to 2000\"}, "
    "\"fill\": {\"type\": \"boolean\", \"description\": \"Add the poles, wires, front walls, corner signs and trees that maps leave out (default true)\"}, "
    "\"interiors\": {\"type\": \"integer\", \"description\": \"How many buildings near the center get rooms (default 0)\"}, \"vegetation\": {\"type\": \"number\", \"description\": \"0 to 1\"}, "
    "\"drive\": {\"type\": \"string\", \"enum\": [\"right\", \"left\"], \"description\": \"Side of the traffic; default from the place\"}, "
    "\"models\": {\"type\": \"object\", \"description\": \"Your .glb files by kind, as in StudioWorld: tree pine palm shrub car streetlamp bench busstop bin hydrant sign\"}, "
    "\"textures\": {\"type\": \"object\", \"description\": \"Your photo textures by surface, as in StudioWorld\"}, \"max_tris\": {\"type\": \"integer\"}, \"seed\": {\"type\": \"integer\"}";
STT_TOOL(ct_stcity, { stt_part(js, end, out, cap, "citymap", "citymap", NULL, "StudioCity(map=\"maps/centre.osm\", relief=\"maps/S23W044.hgt\", size=[400,0,300], out=\"parts/centre.glb\")"); })
