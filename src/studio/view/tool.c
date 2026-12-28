/* ---------- studio/view/tool.c: ferramenta do modulo studio_view ---------- */
static const char CT_STRENDER_DESC[] =
    "See a .glb model: a picture (.png) with several views, a turntable, one animation in frames, or an .html page that turns the model in 3D. Then look at the file with Read. The text of the result also lists defects. It is a preview with one fixed light; quality=final (realistic light, hair, skin) is not available yet.";
static const char CT_STRENDER_PROPS[] =
    "\"file\": {\"type\": \"string\", \"description\": \"The .glb\"}, \"out\": {\"type\": \"string\", \"description\": \".png, or .html for page\"}, "
    "\"kind\": {\"type\": \"string\", \"enum\": [\"sheet\", \"turntable\", \"animation\", \"page\"], \"description\": \"Default sheet\"}, "
    "\"views\": {\"type\": \"array\", \"description\": \"front, left, back, right, top, bottom, three_quarter, back_three_quarter, or [yaw, pitch] in degrees\"}, "
    "\"mode\": {\"type\": \"string\", \"enum\": [\"shaded\", \"clay\", \"normals\", \"uv\", \"wire\", \"weights\", \"faces\"]}, \"focus\": {\"type\": \"string\", \"description\": \"Bone or part to frame, like head\"}, "
    "\"animation\": {\"type\": \"string\"}, \"tile\": {\"type\": \"integer\", \"description\": \"Pixels of one view, 96 to 1024\"}, \"quality\": {\"type\": \"string\", \"enum\": [\"preview\", \"final\"]}";
STT_TOOL(ct_strender, {
    char *q = ct_str(js, end, "quality"); if (q && !strcmp(q, "final")) snprintf(out, cap, "not available: the renderer with realistic light, hair and skin is not built yet. Nothing was written.\nnext: call again without quality for the preview, and tell the user that it is a preview");
    else stt_part(js, end, out, cap, "sheet|turntable|animation|page", "sheet", "glb", "StudioRender(file=\"parts/hero.glb\", out=\"hero.png\")");
    free(q);
})
