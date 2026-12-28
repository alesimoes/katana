/* ---------- studio/phys/tool.c: ferramenta do modulo studio_physics. O carro e o boneco simples do criador nao entram: sao corpos de teste ---------- */
static const char CT_STPHYS_DESC[] =
    "Simulate a physical effect and write it as a .glb with the animation inside: shatter (glass, stone, wood...), collapse (a wall hit by a ball), splash, smoke, burst (sparks). Works on its own simple shapes, not on your models. Collision and vehicle physics of a model come with StudioModel and StudioExport.";
static const char CT_STPHYS_PROPS[] =
    "\"kind\": {\"type\": \"string\", \"enum\": [\"shatter\", \"collapse\", \"splash\", \"smoke\", \"burst\"]}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, "
    "\"material\": {\"type\": \"string\", \"description\": \"shatter, collapse: glass, stone, concrete, brick, wood, ice, clay\"}, \"pieces\": {\"type\": \"integer\", \"description\": \"shatter: 2 to 80\"}, "
    "\"force\": {\"type\": \"number\", \"description\": \"m/s\"}, \"seconds\": {\"type\": \"number\"}, \"size\": {\"type\": \"array\", \"items\": {\"type\": \"number\"}, \"description\": \"[x, y, z] in metres\"}, \"seed\": {\"type\": \"integer\"}";
STT_TOOL(ct_stphys, { stt_part(js, end, out, cap, "shatter|collapse|splash|smoke|burst", "", NULL, "StudioPhysics(kind=\"shatter\", material=\"glass\", out=\"parts/window.glb\")"); })
