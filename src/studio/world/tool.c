/* ---------- studio/world/tool.c: ferramenta do modulo studio_world (docs/studio/world.md) ---------- */
#define WD_KINDS "city|hillside|farm|landscape|house|apartments|shop|barn"
static const char CT_STWORLD_DESC[] =
    "Make a place to walk in, as one .glb: city, hillside homes, farm, terrain with rivers, or one building with rooms and stairs, to human scale, with textures and exact collision. With fivem=true the same call also makes the FiveM resource: a building becomes an interior with rooms and doors, the others a map. "
    "A house, shop or apartments asked alone comes furnished, with mouldings and working lights. Trees, cars, street lamps and benches come from realistic files you give in models; without a file they are plain test shapes, and the answer lists them.";
static const char CT_STWORLD_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"city\", \"hillside\", \"farm\", \"landscape\", \"house\", \"apartments\", \"shop\", \"barn\"]}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, " STT_FIVEM
    "\"name\": {\"type\": \"string\", \"description\": \"For fivem: name of the resource\"}, \"at\": {\"type\": \"string\", \"description\": \"For fivem: place in the game world, x,y,z,heading; without it a free place is chosen\"}, "
    "\"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, 0, z] in metres\"}, \"storeys\": {\"type\": \"integer\"}, "
    "\"style\": {\"type\": \"string\", \"enum\": [\"modern\", \"classic\", \"brick\", \"plain\"], \"description\": \"Facade of a house, shop or apartments\"}, \"roof\": {\"type\": \"string\", \"enum\": [\"flat\", \"pitched\"]}, "
    "\"color\": {\"type\": \"string\", \"enum\": [\"white\", \"cream\", \"ochre\", \"rose\", \"blue\", \"green\", \"grey\", \"brick\"]}, "
    "\"rooms\": {\"type\": \"array\", \"description\": \"House or shop: rooms of the ground floor, the first at the front, or one list per storey: living dining kitchen laundry bedroom closet bathroom office storage shop. Left-over depth becomes extra small rooms\"}, "
    "\"models\": {\"type\": \"object\", \"description\": \"Your .glb or .gltf files by kind of object, one or a list: {\\\"tree\\\": [\\\"art/oak.glb\\\"], \\\"car\\\": \\\"art/van.glb\\\"}. Kinds: tree pine palm shrub rock car streetlamp bench busstop bin hydrant sign house shop apartments barn, and furniture (bed sofa table desk ...)\"}, "
    "\"textures\": {\"type\": \"object\", \"description\": \"Your photo textures by surface, a folder with diff, nor and rough pictures: {\\\"asphalt\\\": \\\"art/asphalt\\\"}. Without it, made here\"}, "
    "\"vegetation\": {\"type\": \"number\", \"description\": \"0 to 1\"}, \"relief\": {\"type\": \"number\", \"description\": \"Height of the hills in metres\"}, \"river\": {\"type\": \"boolean\"}, \"seed\": {\"type\": \"integer\"}";
STT_TOOL(ct_stworld, { stt_part(js, end, out, cap, WD_KINDS, "", NULL, "StudioWorld(kind=\"city\", size=[130,0,70], models={\"tree\":\"art/oak.glb\"}, out=\"parts/city.glb\")"); char *k = ct_str(js, end, "kind"); stt_ship(js, end, out, cap, k && stt_in("house|apartments|shop|barn", k) ? "interior" : "map", NULL); free(k); })
