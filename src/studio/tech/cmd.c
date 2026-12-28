/* ---------- studio/tech/cmd.c: katana studio-tech <tecnica> ... ---------- */
typedef struct { const char *k[48], *v[48]; int n; } TqArg;
static const char *tq_opt(const TqArg *a, const char *k, const char *def) { for (int i = a->n - 1; i >= 0; i--) if (!strcmp(a->k[i], k)) return a->v[i]; return def; }
static float tq_optf(const TqArg *a, const char *k, float def) { const char *v = tq_opt(a, k, NULL); return v ? (float)atof(v) : def; }
static int tq_opti(const TqArg *a, const char *k, int def) { const char *v = tq_opt(a, k, NULL); return v ? atoi(v) : def; }
static int tq_size(const TqArg *a, int *w, int *h) { const char *v = tq_opt(a, "size", NULL); if (v && (sscanf(v, "%dx%d", w, h) != 2 || *w < 16 || *h < 16 || *w > 8192 || *h > 8192)) { fprintf(stderr, "error: --size is WxH, for example 1200x800\n"); return 0; } return 1; }
static int tq_color(const char *v, TqV *c) { return !v || sscanf(v, "%f,%f,%f", &c->x, &c->y, &c->z) == 3 || (fprintf(stderr, "error: a color is r,g,b in linear light, for example 0.2,0.05,0.04\n"), 0); }
static int tq_render_png(TqScene *s, const TqCam *c, int spp, float exposure, const char *out) {
    const double t = tq_now(); TqImg m = tq_img(c->w, c->h); tq_draw(s, c, &m, spp); const int ok = tq_img_png(&m, out, exposure, 1); tq_img_free(&m); if (!ok) fprintf(stderr, "error: cannot write %s\n", out); else printf("%s: %dx%d, %d paths per pixel, %d triangles, %.1f s\n", out, c->w, c->h, spp, s->mesh.nt, tq_now() - t); return ok;
}
/* estudio neutro: fundo em curva, tres lampadas grandes */
static void tq_studio(TqScene *s, float r, TqV floor_col) {      /* r: tamanho do assunto */
    TqMesh f; tq_sweep(&f, 60 * r, 30 * r, 9 * r, 5 * r, 40 * r); TqMat m = *tq_mat_find("plain"); m.base = floor_col; m.rough = .6f; tq_scene_mesh(s, &f, tq_scene_mat(s, &m)); tq_mesh_free(&f);
    tq_env_studio(s, tq_g(.34f), tq_v(.20f, .21f, .23f), tq_g(.10f)); const TqV at = tq_v(0, r, 0);
    tq_scene_light(s, tq_v(-5 * r, 6.5f * r, 5.5f * r), at, 4 * r, 4 * r, tq_v(11.5f, 10.8f, 9.8f), 1); tq_scene_light(s, tq_v(6.5f * r, 4 * r, 2.5f * r), at, 2.2f * r, 6 * r, tq_v(3.4f, 3.9f, 4.8f), 1); tq_scene_light(s, tq_v(1.5f * r, 8 * r, -5.5f * r), at, 6 * r, 2 * r, tq_v(6.5f, 6.5f, 6.8f), 1);
}
static int tq_cmd_shade(const TqArg *a) {      /* os materiais em camadas, cada um na forma neutra que o mostra melhor, ou num modelo de fora */
    int w = 1500, h = 900; if (!tq_size(a, &w, &h)) return 2;
    char list[512]; snprintf(list, sizeof list, "%s", tq_opt(a, "mat", "eye,glass,carpaint,varnish,glass_tinted,worn_metal,leather,gold")); const char *out = tq_opt(a, "out", "shade.png"), *glb = tq_opt(a, "glb", NULL), *shape = tq_opt(a, "shape", "auto"); TqScene s; tq_scene_init(&s); TqV c1 = {-1, 0, 0}, c2 = c1; if (!tq_color(tq_opt(a, "color", NULL), &c1) || !tq_color(tq_opt(a, "color2", NULL), &c2)) return 2;
    const float R = .05f; int n = 0; char *nm[32], *sv; for (char *t = strtok_r(list, ",", &sv); t && n < 32; t = strtok_r(NULL, ",", &sv)) nm[n++] = t; const int cols = n > 4 ? (n + 1) / 2 : n; TqGlb g = {0}; float ext = R;
    if (glb) { char e[300]; if (!tq_glb_load(&g, glb, e, sizeof e)) { fprintf(stderr, "error: %s\n", e); return 1; } n = 1; }
    for (int i = 0; i < n; i++) {
        const TqMat *b = tq_mat_find(nm[i]); if (!b) { fprintf(stderr, "error: no material is named %s. They are:", nm[i]); for (size_t k = 0; k < sizeof TQ_MATS / sizeof *TQ_MATS; k++) fprintf(stderr, " %s", TQ_MATS[k].name); fprintf(stderr, "\n"); return 2; }
        TqMat m = *b; if (c1.x >= 0) m.base = c1; if (c2.x >= 0) m.c2 = c2; m.amount = tq_optf(a, "amount", m.amount); m.scale = tq_optf(a, "scale", m.scale); m.seed = (uint32_t)tq_opti(a, "seed", (int)m.seed + i); const int id = tq_scene_mat(&s, &m), row = i / cols; const float x = (i % cols - .5f * ((row ? n - cols : cols) - 1) + (n > cols ? (row ? .25f : -.25f) : 0)) * 2.75f * R, z = n > cols ? (row ? 1.7f : -1.7f) * R : 0; TqMesh q = {0};
        const int block = !strcmp(shape, "block") || (!strcmp(shape, "auto") && m.fn == tq_m_wornmetal), cap = !strcmp(shape, "capsule") || (!strcmp(shape, "auto") && m.fn == tq_m_leather);
        if (glb) { TqV lo, hi; tq_mesh_box(&g.mesh, &lo, &hi); ext = tq_len(tq_sub(hi, lo)) * .5f; for (int f = 0; f < g.mesh.nt; f++) g.mesh.m[f] = 0; tq_mesh_move(&g.mesh, 1, tq_v(-.5f * (lo.x + hi.x), -lo.y, -.5f * (lo.z + hi.z))); tq_mesh_refine(&g.mesh, ext * .005f, 3000000); tq_mesh_curve(&g.mesh, ext * tq_optf(a, "edge", .009f)); tq_scene_mesh(&s, &g.mesh, id); }
        else if (block) { tq_block(&q, tq_v(1.7f * R, 1.7f * R, 1.7f * R), .09f * R, 160); tq_mesh_curve(&q, .07f * R); tq_mesh_turn(&q, tq_v(0, 1, 0), 32); tq_mesh_move(&q, 1, tq_v(x, .85f * R, z)); tq_scene_mesh(&s, &q, id); }
        else if (cap) { tq_capsule(&q, .55f * R, 1.5f * R, 256, 256); tq_mesh_turn(&q, tq_v(0, 0, 1), 90); tq_mesh_turn(&q, tq_v(0, 1, 0), 20); tq_mesh_move(&q, 1, tq_v(x, .55f * R, z)); tq_scene_mesh(&s, &q, id); }
        else tq_scene_ball(&s, tq_v(x, R, z), R, tq_v(-.06f * x / R - .1f, .10f, 1), id);
        tq_mesh_free(&q);
    }
    tq_studio(&s, ext * (glb ? .8f : 1.9f), tq_g(.32f)); s.photons = tq_opti(a, "photons", 4000000); s.photon_r = ext * .035f; const float wd = glb ? 1.3f * ext : .5f * (cols + .4f) * 2.75f * R; const float fov = 22, az = tq_optf(a, "az", 0) * TQ_PI / 180, el = tq_optf(a, "el", n > cols ? 30 : 15) * TQ_PI / 180, D = fmaxf(wd * h / w, .55f * wd) / tanf(fov * TQ_PI / 360) * tq_optf(a, "dist", 1.12f);
    const TqV at = tq_v(0, glb ? .5f * ext : .7f * R, 0); const TqCam c = tq_camera(tq_add(at, tq_mul(tq_v(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el)), D)), at, fov, w, h); const int ok = tq_render_png(&s, &c, tq_opti(a, "spp", 192), tq_optf(a, "exposure", 1), out); tq_scene_free(&s); tq_glb_free(&g); return !ok;
}
/* ondas: soma de senos com varias direcoes e a dispersao da agua (agua funda, w2 = g k), crista mais fina que o vale */
static float tq_wave(float x, float z, float t, float wind, float amp, uint32_t seed) {
    float h = 0, tot = 0; for (int i = 0; i < 48; i++) { const uint32_t a = tq_hash(seed * 977u + (uint32_t)i * 3u), b = tq_hash(a + 1), c = tq_hash(a + 2); const float L = .07f * powf(18, (i + (float)(a & 255) / 255.f) / 48.f), k = 2 * TQ_PI / L, th = wind + 1.5f * ((float)(b & 65535) / 65535.f - .5f) * 2, ph = (float)(c & 65535) / 65535.f * 2 * TQ_PI, w = L; const float s = sinf(k * (x * cosf(th) + z * sinf(th)) - sqrtf(9.81f * k) * t + ph); h += w * (powf(.5f + .5f * s, 1.35f) * 2 - .85f); tot += w * w; } return h * amp / sqrtf(tot);
}
static void tq_water_mesh(TqMesh *m, float w, float d, int nu, int nv, float t, float amp, uint32_t seed) { tq_plane(m, w, d, nu, nv); for (int i = 0; i < m->nv; i++) m->p[i].y = tq_wave(m->p[i].x, m->p[i].z, t, .6f, amp, seed); tq_mesh_normals(m, 180); }
static int tq_cmd_water(const TqArg *a) {      /* tanque de ladrilho ao sol: refracao, absorcao, reflexo do ceu e a luz concentrada no fundo */
    int w = 1400, h = 860; if (!tq_size(a, &w, &h)) return 2; TqScene s; tq_scene_init(&s); const float W = 2.4f, D = 1.7f, Z = .42f, e = .12f; TqMat ti = *tq_mat_find("tile"), pl = *tq_mat_find("plain"), wa = *tq_mat_find("water"); pl.base = tq_v(.55f, .52f, .47f); pl.rough = .8f; wa.amount = tq_optf(a, "ripple", .35f); const int mt = tq_scene_mat(&s, &ti), mp = tq_scene_mat(&s, &pl), mw = tq_scene_mat(&s, &wa); TqMesh q;
    tq_block(&q, tq_v(W + 2 * e, .1f, D + 2 * e), .01f, 24); tq_mesh_move(&q, 1, tq_v(0, -Z - .05f, 0)); tq_scene_mesh(&s, &q, mt); tq_mesh_free(&q);
    for (int k = 0; k < 4; k++) { const int x = k < 2; const float sg = k & 1 ? 1 : -1; tq_block(&q, x ? tq_v(e, Z + .05f, D + 2 * e) : tq_v(W + 2 * e, Z + .05f, e), .012f, 48); tq_mesh_move(&q, 1, x ? tq_v(sg * (W + e) / 2, (.05f - Z) / 2, 0) : tq_v(0, (.05f - Z) / 2 + .0005f, sg * (D + e) / 2)); tq_scene_mesh(&s, &q, mt); tq_mesh_free(&q); }
    tq_plane(&q, 60, 60, 2, 2); tq_mesh_move(&q, 1, tq_v(0, -Z, 0)); tq_scene_mesh(&s, &q, mp); tq_mesh_free(&q); tq_water_mesh(&q, W + .004f, D + .004f, 900, 640, tq_optf(a, "time", 0), tq_optf(a, "wave", .0065f), (uint32_t)tq_opti(a, "seed", 5)); tq_scene_mesh(&s, &q, mw); tq_mesh_free(&q);
    TqMat b = *tq_mat_find("carpaint"); tq_scene_ball(&s, tq_v(.50f, .05f, .18f), .17f, tq_v(0, 0, 1), tq_scene_mat(&s, &b)); b = *tq_mat_find("gold"); tq_scene_ball(&s, tq_v(-.42f, -Z + .13f, .22f), .13f, tq_v(0, 0, 1), tq_scene_mat(&s, &b)); b = pl; b.base = tq_v(.75f, .73f, .70f); tq_scene_ball(&s, tq_v(-.02f, -Z + .10f, -.42f), .10f, tq_v(0, 0, 1), tq_scene_mat(&s, &b));
    tq_env_sky(&s, tq_optf(a, "sun", 48), tq_optf(a, "sunaz", 200), 1.2f, 1, .45f); s.photons = tq_opti(a, "photons", 12000000); s.photon_r = .0045f; const TqCam c = tq_camera(tq_v(-.75f, 1.02f, 2.25f), tq_v(.02f, -.17f, .10f), 42, w, h); const int ok = tq_render_png(&s, &c, tq_opti(a, "spp", 192), tq_optf(a, "exposure", .15f), tq_opt(a, "out", "water.png")); tq_scene_free(&s); return !ok;
}
static int tq_load_tex(const char *path, TqTex *t) { RgbaImg im; if (!rgba_load(path, &im)) return 0; t->px = im.rgba; t->w = im.w; t->h = im.h; return 1; }
static int tq_cmd_displace(const TqArg *a) {      /* relevos nas formas neutras, ou um relevo num modelo de fora (--glb, grava com --save) */
    int w = 1500, h = 900; if (!tq_size(a, &w, &h)) return 2; char list[512]; const char *glb = tq_opt(a, "glb", NULL), *out = tq_opt(a, "out", "displace.png"), *save = tq_opt(a, "save", NULL), *img = tq_opt(a, "image", NULL); snprintf(list, sizeof list, "%s", tq_opt(a, "relief", "weave,knit,scales,stone,leather,hammer")); TqTex tex = {0}; if (img && !tq_load_tex(img, &tex)) return 1;
    static const struct { const char *relief, *mat; TqV c; float rough; } LOOK[] = {{"weave", "cloth", {.10f, .17f, .30f}, .8f}, {"twill", "cloth", {.06f, .09f, .17f}, .8f}, {"knit", "cloth", {.42f, .09f, .07f}, .9f}, {"scales", "carpaint", {.05f, .16f, .05f}, .35f}, {"hammer", "gold", {.85f, .48f, .30f}, .22f}, {"leather", "varnish", {.10f, .035f, .015f}, .5f}, {"pores", "plain", {.55f, .33f, .24f}, .45f}, {"stone", "plain", {.36f, .33f, .29f}, .9f}, {"scratch", "steel", {.56f, .55f, .53f}, .25f}, {"image", "plain", {.5f, .5f, .5f}, .5f}};
    const float R = .05f; TqScene s; tq_scene_init(&s); int n = 0; char *nm[16], *sv; for (char *t = strtok_r(list, ",", &sv); t && n < 16; t = strtok_r(NULL, ",", &sv)) nm[n++] = t; const int cols = n > 3 ? (n + 1) / 2 : n; TqGlb g = {0}; float ext = R; if (glb) { char e[300]; if (!tq_glb_load(&g, glb, e, sizeof e)) { fprintf(stderr, "error: %s\n", e); return 1; } n = 1; TqV lo, hi; tq_mesh_box(&g.mesh, &lo, &hi); ext = .5f * tq_len(tq_sub(hi, lo)); tq_mesh_move(&g.mesh, 1, tq_v(-.5f * (lo.x + hi.x), -lo.y, -.5f * (lo.z + hi.z))); }
    const float wd = glb ? 1.3f * ext : .5f * (cols + .4f) * 2.75f * R, fov = 22, az = tq_optf(a, "az", 0) * TQ_PI / 180, el = tq_optf(a, "el", n > cols ? 30 : 15) * TQ_PI / 180, D = fmaxf(wd * h / w, .55f * wd) / tanf(fov * TQ_PI / 360) * tq_optf(a, "dist", 1.12f); const TqV at = tq_v(0, glb ? .5f * ext : .7f * R, 0); const TqCam c = tq_camera(tq_add(at, tq_mul(tq_v(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el)), D)), at, fov, w, h);
    for (int i = 0; i < n; i++) {
        const TqRelief *b = tq_relief_find(nm[i]); if (!b) { fprintf(stderr, "error: no relief is named %s. They are:", nm[i]); for (size_t k = 0; k < sizeof TQ_RELIEFS / sizeof *TQ_RELIEFS; k++) fprintf(stderr, " %s", TQ_RELIEFS[k].name); fprintf(stderr, "\n"); return 2; }
        TqRelief q = *b; q.amp = tq_optf(a, "depth", q.amp); q.scale = tq_optf(a, "scale", q.scale); q.img = &tex; TqMesh m = {0}, d; int L = 0; while (strcmp(LOOK[L].relief, b->name)) L++; TqMat mt = *tq_mat_find(tq_opt(a, "mat", LOOK[L].mat)); if (!tq_opt(a, "mat", NULL)) { mt.base = LOOK[L].c; mt.rough = LOOK[L].rough; if (mt.fn == tq_m_varnish) { mt.fn = NULL; mt.rough = .42f; } if (mt.fn == tq_m_carpaint) { mt.fn = NULL; mt.metal = 0; mt.rough = .28f; } } if (!tq_color(tq_opt(a, "color", NULL), &mt.base)) return 2;
        const int row = i / cols; const float x = (i % cols - .5f * ((row ? n - cols : cols) - 1) + (n > cols ? (row ? .25f : -.25f) : 0)) * 2.75f * R, z = n > cols ? (row ? 1.7f : -1.7f) * R : 0; float dy = R;
        if (glb) { m = g.mesh; if (m.m) for (int f = 0; f < m.nt; f++) m.m[f] = 0; dy = 0; }
        else if (q.f2) { tq_plane(&m, 1, 1, 48, 48); const float W = 1.9f * R; for (int k = 0; k < m.nv; k++) { const float u = m.uv[k][0] - .5f, v = m.uv[k][1] - .5f, an = u * 2.6f; m.p[k] = tq_v(W / 2.6f * 1.25f * sinf(an), W / 2.6f * 1.25f * (cosf(an) - 1) + .55f * R * (.5f - v) + .012f * R * sinf(9 * v), v * W); } tq_mesh_normals(&m, 180); TqMesh sh; tq_shell(&m, 1.5e-3f, &sh); tq_mesh_free(&m); m = sh; q.uv_m[0] = W * 1.25f; q.uv_m[1] = W; dy = 1.02f * R; }      /* amostra curva: mostra o contorno */
        else tq_capsule(&m, R, 0, 96, 64);
        TqDispOpt o = {.edge = tq_optf(a, "edge", 0), .cam = &c, .px = tq_optf(a, "px", .8f), .max_tris = tq_opti(a, "tris", 6000000), .round = !glb}; if (o.edge > 0) o.cam = NULL; TqDispGot got; const double t0 = tq_now(); if (!glb) tq_mesh_move(&m, 1, tq_v(x, dy, z)); if (!tq_displace(&m, tq_relief_h, &q, &o, &d, &got)) return 1;
        printf("%s: %d -> %ld triangles, longest edge %.3f mm, height %.3f to %.3f mm%s, %.1f s\n", b->name, m.nt, got.tris, got.edge * 1e3f, got.lo * 1e3f, got.hi * 1e3f, got.full ? ", stopped at the triangle limit (--tris)" : "", tq_now() - t0);
        if (save && !tq_glb_save(&d, save, b->name, mt.base, mt.metal, mt.rough)) { fprintf(stderr, "error: cannot write %s\n", save); return 1; }
        tq_scene_mesh(&s, &d, tq_scene_mat(&s, &mt)); tq_mesh_free(&d); if (!glb) tq_mesh_free(&m);
    }
    tq_studio(&s, ext * (glb ? .8f : 1.9f), tq_g(.32f)); const int ok = tq_render_png(&s, &c, tq_opti(a, "spp", 128), tq_optf(a, "exposure", 1), out); tq_scene_free(&s); tq_glb_free(&g); free(tex.px); return !ok;
}
typedef struct { const char *name; int (*fn)(const TqArg *); const char *help; } TqCmd;
static const TqCmd TQ_CMDS[] = {
    {"shade", tq_cmd_shade, "  shade     layered materials: --mat eye,glass,carpaint,... (list: katana studio-tech mats) [--glb model.glb] [--amount 0..1] [--color r,g,b] [--color2 r,g,b]\n"},
    {"displace", tq_cmd_displace, "  displace  micro relief as real geometry: --relief weave,twill,knit,scales,hammer,leather,pores,stone,scratch,image [--image gray.png] [--glb model.glb] [--save out.glb]\n            [--px pixels per edge | --edge metres] [--depth metres] [--scale metres] [--tris limit]\n"},
    {"water", tq_cmd_water, "  water     a tiled pool in the sun: waves, refraction, absorption, caustics: [--wave metres] [--ripple 0..1] [--time s] [--sun degrees]\n"},
};
static int tq_main(int argc, char **argv) {
    if (argc > 0 && !strcmp(argv[0], "mats")) { for (size_t k = 0; k < sizeof TQ_MATS / sizeof *TQ_MATS; k++) printf("%-14s %s\n", TQ_MATS[k].name, TQ_MATS[k].help); return 0; }
    for (size_t i = 0; argc > 0 && i < sizeof TQ_CMDS / sizeof *TQ_CMDS; i++) if (!strcmp(argv[0], TQ_CMDS[i].name)) {
        TqArg a = {.n = 0}; for (int k = 1; k < argc; k += 2) { if (strncmp(argv[k], "--", 2) || k + 1 >= argc || a.n >= 48) { fprintf(stderr, "error: options are --name value; got %s\n", argv[k]); return 2; } a.k[a.n] = argv[k] + 2; a.v[a.n++] = argv[k + 1]; }
        return TQ_CMDS[i].fn(&a);
    }
    fprintf(stderr, "katana studio-tech <technique> [--out x.png] [--size WxH] [--spp n]   reference pictures of the studio techniques (docs/studio/techniques.md)\n"); for (size_t i = 0; i < sizeof TQ_CMDS / sizeof *TQ_CMDS; i++) fputs(TQ_CMDS[i].help, stderr); fputs("  mats      the material list\n", stderr); return 2;
}
