/* ---------- studio/finish/tool.c: ferramenta do modulo studio_finish ---------- */
static const char CT_STFIN_DESC[] =
    "Make any 3D model ready for a game or for FiveM: a mesh made from a photo (heavy, messy, no scale) or any .glb .gltf .obj .fbx. One call does everything: real size and direction by class, "
    "clean closed mesh, fewer triangles, UV, color, normal, roughness and metal baked from the heavy mesh, copies for distance, collision, pivot, wheels apart. "
    "class says what it is: pistol, rifle, sword, shoe, chair, table, crate, door, house, building, tree, rock, statue, sedan, suv, truck, moto... Then look at the picture it writes. With fivem=true the same call also makes the FiveM resource. "
    "To keep every triangle use StudioModel; a person goes to StudioModel(kind=\"person\").";
static const char CT_STFIN_PROPS[] =
    "\"file\": {\"type\": \"string\", \"description\": \"The model\"}, \"class\": {\"type\": \"string\", \"description\": \"What it is, one word; gives size, direction, pivot and triangles\"}, \"out\": {\"type\": \"string\", \"description\": \"Folder to write\"}, " STT_FIVEM
    "\"name\": {\"type\": \"string\", \"description\": \"a-z 0-9 _\"}, \"size\": {\"type\": \"number\", \"description\": \"Real size in metres, when it is not the usual of the class\"}, \"axis\": {\"type\": \"string\", \"enum\": [\"height\", \"width\", \"length\", \"longest\"], \"description\": \"What size measures\"}, "
    "\"up\": {\"type\": \"string\"}, \"front\": {\"type\": \"string\", \"description\": \"Where the front points in the file: +z, -z, +x or -x; only if the picture shows it wrong\"}, "
    "\"tris\": {\"type\": \"integer\"}, \"texture\": {\"type\": \"integer\", \"description\": \"Pixels\"}, \"lods\": {\"type\": \"integer\"}, \"pivot\": {\"type\": \"string\", \"enum\": [\"base\", \"center\", \"grip\", \"handle\", \"hinge\", \"top\"]}, "
    "\"mesh\": {\"type\": \"string\", \"enum\": [\"auto\", \"keep\", \"shell\"], \"description\": \"shell: a new closed surface, for a broken mesh\"}, \"parts\": {\"type\": \"string\", \"enum\": [\"auto\", \"none\", \"loose\"], \"description\": \"loose: each large loose piece is a part\"}";
STT_TOOL(ct_stfin, {
    static const char EX[] = "StudioFinish(file=\"gun.glb\", class=\"rifle\", out=\"parts\")"; char *f = stt_need(js, end, "file", EX, out, cap), *c = f ? stt_need(js, end, "class", EX, out, cap) : NULL, *d = c ? stt_need(js, end, "out", EX, out, cap) : NULL;
    if (d) { StRun r = stt_new("studio"); stt_word(&r, "finish"); stt_word(&r, f); stt_word(&r, "-o"); stt_word(&r, d); static const char *const O[] = {"class", "name", "size", "axis", "up", "front", "tris", "texture", "lods", "pivot", "mesh", "parts"}; for (size_t i = 0; i < sizeof O / sizeof *O; i++) { char o[20]; snprintf(o, sizeof o, "--%s", O[i]); stt_opt(&r, js, end, O[i], o); } stt_go(&r, out, cap); stt_ship(js, end, out, cap, "prop", "model: "); }
    free(f); free(c); free(d);
})
