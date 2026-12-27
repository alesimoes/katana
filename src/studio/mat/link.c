/* ---------- studio/mat/link.c: textura pelo gerador de imagem da casa (katana render generate, docs/render.md) ----------
 * So quando o pedido traz "prompt" e os modelos estao na maquina. Sem eles, ou se a geracao falha, quem chama usa o material
 * procedural e diz isso no resultado. A imagem fica em ~/.katana/cache/textures: o estudio refaz as pecas varias vezes e cada
 * imagem custa minutos. KATANA_RENDER_BIN troca o executavel (teste sem modelo), como na ferramenta Render. */
#ifdef _WIN32
static int mtl_render(const char *prompt, uint32_t seed, char *path, size_t cap, char *why, size_t wcap) { (void)prompt; (void)seed; (void)path; (void)cap; snprintf(why, wcap, "the image generator is not available on Windows yet"); return 0; }
#else
#ifdef MTL_ALONE      /* teste isolado: sem o resto do katana */
typedef int RenderGpu;
static void render_gpu_release(RenderGpu *r) { (void)r; }
static void render_gpu_restore(RenderGpu *r) { (void)r; }
static int render_have(int flux) { (void)flux; return 0; }
static const char *models_dir(void) { return "."; }
static void mtl_home(char *o, size_t cap) { const char *h = getenv("HOME"); snprintf(o, cap, "%s", h ? h : "."); }
#else
static const char *models_dir(void);
static void mtl_home(char *o, size_t cap) { agent_home(o, cap); }
#endif
static void mtl_quote(CyBuf *b, const char *s) { cy_put(b, '\''); for (; *s; s++) { if (*s == '\'') cy_str(b, "'\\''"); else cy_put(b, (uint8_t)*s); } cy_put(b, '\''); }
static int mtl_render(const char *prompt, uint32_t seed, char *path, size_t cap, char *why, size_t wcap) {      /* 1 = path e a imagem */
    const char *bin = getenv("KATANA_RENDER_BIN"); char self[1100], d[1100]; struct stat st;
    if ((!bin || !bin[0]) && !render_have(0)) { snprintf(why, wcap, "no image model on this machine"); return 0; }
    if (!bin || !bin[0]) { const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1); if (n <= 0) { snprintf(why, wcap, "cannot find the katana executable"); return 0; } self[n] = 0; bin = self; }
    char full[700]; snprintf(full, sizeof full, "seamless tileable texture of %.400s, flat surface seen straight from above, even diffuse lighting, no shadows, no objects, no text, high detail", prompt);
    const char *cd = getenv("KATANA_CACHE_DIR"); if (cd && cd[0]) snprintf(d, sizeof d, "%.900s/textures", cd); else { char h[900]; mtl_home(h, sizeof h); snprintf(d, sizeof d, "%s/.katana/cache/textures", h); }
    for (char *p = d + 1; ; p++) if (*p == '/' || !*p) { const char c = *p; *p = 0; mkdir(d, 0755); *p = c; if (!c) break; }
    snprintf(path, cap, "%s/%08x%08x.png", d, mtl_h(mtl_hstr(full), seed, 1), mtl_h(mtl_hstr(full), seed, 2));
    if (stat(path, &st) == 0 && st.st_size > 0) return 1;
    CyBuf c = {0}; char lcm[4200]; snprintf(lcm, sizeof lcm, "%s/render/sd15-realistic-vision-lcm.gguf", models_dir());
    mtl_quote(&c, bin); mtl_pf(&c, " render generate --engine stable --size 512x512 --seed %u%s --prompt ", seed & 0x7FFFFFFF, access(lcm, R_OK) == 0 ? " --lcm" : ""); mtl_quote(&c, full); cy_str(&c, " --out "); mtl_quote(&c, path); cy_str(&c, " 2>&1 </dev/null");
    RenderGpu rg; memset(&rg, 0, sizeof rg); render_gpu_release(&rg);
    char tail[160] = ""; int rc = -1; FILE *f = popen((char *)c.p, "r");
    if (f) { char l[400]; while (fgets(l, sizeof l, f)) if (strspn(l, " \r\n") != strlen(l)) { snprintf(tail, sizeof tail, "%.150s", l); tail[strcspn(tail, "\r\n")] = 0; } rc = pclose(f); }
    render_gpu_restore(&rg); cy_free(&c);
    if (rc != 0 || stat(path, &st) || st.st_size <= 0) { remove(path); snprintf(why, wcap, "the image generator failed: %.90s", tail); return 0; }
    return 1;
}
#endif
