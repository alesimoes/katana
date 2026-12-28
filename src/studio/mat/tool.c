/* ---------- studio/mat/tool.c: ferramenta do modulo studio_materials ---------- */
static const char CT_STMAT_DESC[] =
    "Put a realistic material (color, relief, roughness, metal textures) on a .glb model, or write it alone. material is a name (wood, leather, steel, concrete, skin, denim, ...) or words like \"wet cobblestone\"; an unknown one is answered with the names.";
static const char CT_STMAT_PROPS[] =
    "\"material\": {\"type\": \"string\"}, \"file\": {\"type\": \"string\", \"description\": \"The .glb that receives it; without it, a sample is written\"}, "
    "\"target\": {\"type\": \"string\", \"description\": \"Which material or part of the model to replace. Default all\"}, \"out\": {\"type\": \"string\", \"description\": \".glb to write\"}, "
    "\"tiles\": {\"type\": \"number\", \"description\": \"Repetition of the texture. Default 1\"}, \"px\": {\"type\": \"integer\", \"description\": \"Texture side in pixels\"}, \"color\": {\"type\": \"string\", \"description\": \"#rrggbb\"}";
STT_TOOL(ct_stmat, { const char *a, *b; stt_part(js, end, out, cap, "material|ground|card|atlas", "material", ct_find(js, end, "file", &a, &b) ? "on" : NULL, "StudioMaterial(material=\"leather\", file=\"art/chair.glb\", out=\"parts/chair.glb\")"); })
