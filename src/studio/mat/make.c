/* ---------- studio/mat/make.c: a entrada do modulo (contrato em studio/api.h) ----------
 *   material: um material numa forma simples (shape box|ball|cylinder|slab|card), ou aplicado a um GLB que ja existe ("on", "target")
 *   ground: chao; card: folhas cruzadas com recorte; atlas: varios materiais numa textura so, um material no arquivo
 * De onde vem o material, nesta ordem: "graph" (texto do grafo), "image" (arquivo), "prompt" (gerador de imagem), "material" (pronto). */
#include "studio/api.h"

static const char MTL_PHOTO_GRAPH[] =
    "param invert 0 // 1 when the dark parts are the high ones\nset size_m=1 height_m=0.01 density=1500\n"
    "p = photo\ng = gray p\nf = curv g r=0.006 gain=2.5\nm = curv g r=0.04 gain=1.6\na = mul f 0.5\nb = mul m 0.5\nh = add a b\nhi = inv h\nheight = mix h hi $invert\nalbedo = photo\n";

static float mtl_mean(const MtlBuf *b, float d) { if (!b->p) return d; double s = 0; const size_t n = (size_t)b->w * (size_t)b->h; for (size_t i = 0; i < n; i++) s += b->p[i * (size_t)b->ch]; return (float)(s / (double)n); }
/* parametros do pedido: "params":{...} e tambem soltos na raiz ("color", "melanin"); so os que o material declara */
static MtlJ *mtl_params(const char *txt, const MtlJ *spec, char *note, size_t cap) {
    MtlGraph *g = mtl_alloc(sizeof *g); MtlJ *o = mtl_jnew('o', NULL, 0); const MtlJ *ps = mtl_jget(spec, "params"); if (!mtl_parse(g, txt, NULL)) return NULL;
    if (ps && ps->t != 'o') { mtl_next("write \"params\":{\"color\":\"#8a5a3c\"}"); mtl_fail("params must be an object"); return NULL; }
    for (const MtlJ *c = ps ? ps->c : NULL; c; c = c->next) { char *v = mtl_jtext(c); if (!v) { mtl_next("give a number or a colour #rrggbb"); mtl_fail("params.%.40s is not a number or a colour", c->k); return NULL; } mtl_jadd(o, c->k, mtl_js(v)); }
    for (int i = 0; i < g->np; i++) { char *v = mtl_jstr(spec, g->pk[i]); if (v && !mtl_jget(o, g->pk[i])) mtl_jadd(o, g->pk[i], mtl_js(v)); }
    if (mtl_jget(spec, "color") && !mtl_jget(o, "color")) { char *v = mtl_jstr(spec, "color"); float c[3]; if (!v || !mtl_color(v, c)) { mtl_next("write \"color\":\"#8a5a3c\""); mtl_fail("color is not #rrggbb"); return NULL; } snprintf(note, cap, "; this material has no color setting, color was not used"); }
    mtl_free(g); return o;
}
static int mtl_run(const char *txt, const MtlJ *over, const char *name, int px, uint32_t seed, MtlMat *t) {      /* grafo -> mapas; calcula no dobro e reduz: tira o serrilhado */
    MtlGraph *g = mtl_alloc(sizeof *g); memset(t, 0, sizeof *t); if (!mtl_parse(g, txt, over)) return 0;
    const int ss = px <= 1024 ? 2 : 1; t->p = g->p; t->w = t->h = px; snprintf(t->name, sizeof t->name, "%s", name);
    if (!mtl_eval(g, px * ss, px * ss, seed, t->m)) return 0;
    if (ss == 2) for (int k = 0; k < MO_N; k++) mtl_half(&t->m[k], k == MO_ALBEDO || k == MO_EMISSIVE);
    mtl_free(g); return 1;
}
static int mtl_list(char *o, size_t cap) { size_t n = 0; for (int i = 0; i < MTL_NPRE && n + 24 < cap; i++) n += (size_t)snprintf(o + n, cap - n, "%s%s", i ? " " : "", g_mtl_presets[i].name); return 0; }

/* monta o material de um pedido; def = nome quando o pedido nao diz nenhum */
static int mtl_material(const MtlJ *spec, const char *def, int px, uint32_t seed, int rays, MtlMat *t) {
    char *gr = mtl_jstr(spec, "graph"), *im = mtl_jstr(spec, "image"), *pr = mtl_jstr(spec, "prompt"), *nm = mtl_jstr(spec, "material"), note[120] = "", why[180] = "", path[1300] = "";
    const MtlPreset *p = NULL; const char *how = "procedural", *name = "custom", *txt; float r0 = 0.75f, m0 = 0; MtlProps pp = MTL_PROPS0; int photo = 0;
    if (nm && nm[0] && !(p = mtl_preset(nm))) { char l[170]; mtl_list(l, sizeof l); mtl_next("use one of: %s ...", l); return mtl_fail("material \"%.60s\" is unknown", nm); }
    if (!p && pr) p = mtl_preset(pr);
    if (!p && !gr) p = mtl_preset(mtl_jget(spec, "color") && !strcmp(def, "concrete") ? "plastic" : def);
    if (gr && gr[0]) { p = NULL; txt = gr; }
    else {
        txt = p->graph; name = p->name;
        if (im && im[0]) { if (!mtl_photo_load(im)) return 0; photo = 1; how = "from the picture"; }
        else if (pr && pr[0]) {
            if (mtl_render(pr, seed, path, sizeof path, why, sizeof why)) { if (!mtl_photo_load(path)) return 0; photo = 1; how = "image model"; }
            else snprintf(note, sizeof note, "; prompt not used: %.95s", why);
        }
        if (photo) {      /* rugosidade, metal, brilho e escala vem do material pronto mais proximo */
            MtlMat q; if (!mtl_run(txt, NULL, name, 64, seed, &q)) return 0;
            r0 = mtl_mean(&q.m[MO_ROUGH], (float)q.p.rough0); m0 = mtl_mean(&q.m[MO_METAL], 0); pp = q.p; for (int k = 0; k < MO_N; k++) mtl_bfree(&q.m[k]);
            txt = MTL_PHOTO_GRAPH;
        }
    }
    MtlJ *ov = mtl_params(txt, spec, note[0] ? path : note, note[0] ? sizeof path : sizeof note); if (!ov || !mtl_run(txt, ov, name, px, seed, t)) return 0;
    if (photo) {
        t->p = pp; t->p.alpha = 0; t->p.twosided = 0; mtl_bfree(&g_mtl_photo);
        const MtlBuf *a = &t->m[MO_ALBEDO]; const size_t n = (size_t)px * (size_t)px; mtl_bnew(&t->m[MO_ROUGH], px, px, 1); mtl_bnew(&t->m[MO_METAL], px, px, 1); const float mean = mtl_mean(a, 0.5f);
        for (size_t i = 0; i < n; i++) { t->m[MO_ROUGH].p[i] = mtl_sat(r0 - 0.25f * (a->p[i * 3] - mean)); t->m[MO_METAL].p[i] = m0 > 0.5f; }      /* mais claro = um pouco mais liso */
    }
    const double tm = mtl_jnum(spec, "tile_m", t->p.size_m), rl = mtl_jnum(spec, "relief", 1);
    if (!(tm >= 0.005 && tm <= 500)) { mtl_next("write \"tile_m\":%g", t->p.size_m); return mtl_fail("tile_m is how many metres one repeat covers: 0.005 to 500"); }
    if (!(rl >= 0 && rl <= 10)) { mtl_next("write \"relief\":1"); return mtl_fail("relief must be 0 to 10"); }
    t->p.height_m *= tm / t->p.size_m * rl; t->p.size_m = tm;
    snprintf(t->how, sizeof t->how, "%s%.108s", how, note);
    return mtl_finish(t, rays);
}
static void mtl_mfree(MtlMat *t) { for (int k = 0; k < MO_N; k++) mtl_bfree(&t->m[k]); mtl_bfree(&t->nrm); }
static int mtl_px(const MtlJ *s, int d) {
    const double v = mtl_jnum(s, "px", d); const int p = (int)v;
    if (p != v || p < 64 || p > 2048 || (p & (p - 1))) { mtl_next("write \"px\":512"); mtl_fail("px is the side of the texture: 64, 128, 256, 512, 1024 or 2048"); return 0; }
    return p;
}

/* ---- atlas: retangulos na linha do ceu (skyline), do maior para o menor; margem de MTL_PAD pontos copiada do proprio material ---- */
#define MTL_ITEMS 64
#define MTL_PAD 8
typedef struct { int s, x, y; } MtlRect;
static int mtl_pack_rects(MtlRect *r, int n, int W, int H) {      /* 1 = coube; r ja em ordem decrescente */
    int *top = mtl_alloc((size_t)W * sizeof *top), ok = 1;
    for (int i = 0; i < n && ok; i++) {
        const int s = r[i].s; int bx = -1, by = H + 1;
        for (int x = 0; x + s <= W; x += 16) { int y = 0; for (int k = x; k < x + s; k++) if (top[k] > y) y = top[k]; if (y < by) { by = y; bx = x; } }
        if (bx < 0 || by + s > H) ok = 0; else { r[i].x = bx; r[i].y = by; for (int k = bx; k < bx + s; k++) top[k] = by + s; }
    }
    mtl_free(top); return ok;
}
/* o que nao sai de mtl_alloc (bytes do GLB, PNGs) fica aqui, para mtl_make soltar tambem quando o pedido falha no meio */
static MtlGlb g_mtl_glb; static MtlTex g_mtl_tex;
static void mtl_drop(void) { cy_free(&g_mtl_glb.bin); for (int k = 0; k < MT_N; k++) cy_free(&g_mtl_tex.png[k]); memset(&g_mtl_glb, 0, sizeof g_mtl_glb); memset(&g_mtl_tex, 0, sizeof g_mtl_tex); }
static int mtl_atlas(const MtlJ *spec, const StAsk *ask, StGot *got, int px, uint32_t seed, int rays) {
    const MtlJ *l = mtl_jget(spec, "atlas"); const int n = l && l->t == 'a' ? mtl_jlen(l) : 0;
    if (n < 1 || n > MTL_ITEMS) { mtl_next("write \"atlas\":[\"wood\",\"steel\",\"brick\"]"); return mtl_fail("atlas needs a list of 1 to %d materials", MTL_ITEMS); }
    if (ask->max_tris && 2L * n > ask->max_tris) { mtl_next("allow %d triangles", 2 * n); return mtl_fail("an atlas of %d materials needs %d triangles", n, 2 * n); }
    MtlRect r[MTL_ITEMS], sr[MTL_ITEMS]; int ord[MTL_ITEMS], area = 0, W = 0, H = 0; const MtlJ *it[MTL_ITEMS]; int k = 0;
    for (const MtlJ *c = l->c; c; c = c->next, k++) {
        if (c->t == 's') { MtlJ *o = mtl_jnew('o', NULL, 0); mtl_jadd(o, "material", mtl_jnew('s', c->s, strlen(c->s))); it[k] = o; } else it[k] = c;
        if (it[k]->t != 'o') { mtl_next("write {\"material\":\"wood\"}"); return mtl_fail("atlas[%d] is not a name or an object", k); }
        const int p = mtl_px(it[k], px); if (!p) return 0;
        r[k].s = p + 2 * MTL_PAD; area += r[k].s * r[k].s; ord[k] = k;
    }
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && r[ord[b]].s > r[ord[b - 1]].s; b--) { const int t = ord[b]; ord[b] = ord[b - 1]; ord[b - 1] = t; }
    for (int a = 0; a < n; a++) sr[a] = r[ord[a]];
    for (int w = 128; !W && w <= MTL_MAX_SIDE; w *= 2) for (int h = w / 2; h <= w; h *= 2) if (w * h >= area && mtl_pack_rects(sr, n, w, h)) { W = w; H = h; break; }
    if (!W) { mtl_next("write \"px\":%d", px / 2 < 64 ? 64 : px / 2); return mtl_fail("%d textures of this size do not fit in %d x %d pixels", n, MTL_MAX_SIDE, MTL_MAX_SIDE); }
    for (int a = 0; a < n; a++) r[ord[a]] = sr[a];
    g_mtl_tex.w = W; g_mtl_tex.h = H; mtl_glb_new(&g_mtl_glb); MtlJ *items = mtl_jnew('o', NULL, 0), *kids = mtl_jnew('a', NULL, 0), *ns = mtl_jget(g_mtl_glb.j, "nodes"), *root; MtlProps P = MTL_PROPS0; int lost = 0;
    g_mtl_tex.ch[MT_COLOR] = 4; g_mtl_tex.ch[MT_NORMAL] = g_mtl_tex.ch[MT_ORM] = g_mtl_tex.ch[MT_EMIT] = 3; for (int m = 0; m < MT_N; m++) g_mtl_tex.px[m] = mtl_alloc((size_t)W * (size_t)H * (size_t)g_mtl_tex.ch[m]);
    for (size_t i = 0; i < (size_t)W * (size_t)H; i++) { g_mtl_tex.px[MT_NORMAL][i * 3] = g_mtl_tex.px[MT_NORMAL][i * 3 + 1] = 128; g_mtl_tex.px[MT_NORMAL][i * 3 + 2] = g_mtl_tex.px[MT_ORM][i * 3] = g_mtl_tex.px[MT_ORM][i * 3 + 1] = 255; }      /* sobra: normal plana, sem sombra */
    int emit = 0; float strength = 1; mtl_jadd(ns, NULL, root = mtl_jnew('o', NULL, 0));
    for (k = 0; k < n; k++) {
        MtlMat t; const int p = r[k].s - 2 * MTL_PAD; if (!mtl_material(it[k], "plaster", p, seed + (uint32_t)k, rays, &t)) return 0;
        MtlTex x; mtl_pack(&t, &x); if (x.ch[MT_COLOR] == 4) P.alpha = 1;
        if (x.ch[MT_EMIT]) { emit = 1; if (t.p.emissive > strength) strength = (float)t.p.emissive; }
        lost += t.p.clearcoat > 0 || t.p.transmission > 0 || t.p.sheen[0] + t.p.sheen[1] + t.p.sheen[2] > 0; if (t.p.twosided) P.twosided = 1;
        for (int m = 0; m < MT_N; m++) if (x.ch[m]) for (int y = 0; y < r[k].s; y++) for (int q = 0; q < r[k].s; q++) {
            const int sx = mtl_mod(q - MTL_PAD, p); int sy = y - MTL_PAD; sy = t.p.alpha ? (sy < 0 ? 0 : sy >= p ? p - 1 : sy) : mtl_mod(sy, p);
            const uint8_t *s = x.px[m] + ((size_t)sy * (size_t)p + (size_t)sx) * (size_t)x.ch[m]; uint8_t *d = g_mtl_tex.px[m] + ((size_t)(r[k].y + y) * (size_t)W + (size_t)(r[k].x + q)) * (size_t)g_mtl_tex.ch[m];
            for (int c = 0; c < g_mtl_tex.ch[m]; c++) d[c] = c < x.ch[m] ? s[c] : 255;
        }
        const double uv[4] = { (double)(r[k].x + MTL_PAD) / W, (double)(r[k].y + MTL_PAD) / H, (double)(r[k].x + MTL_PAD + p) / W, (double)(r[k].y + MTL_PAD + p) / H };
        char nm[48]; snprintf(nm, sizeof nm, "%s", t.name); for (int e = 2; mtl_jget(items, nm); e++) snprintf(nm, sizeof nm, "%.30s_%d", t.name, e);
        MtlMesh M; mtl_mnew(&M, 4, 6); mtl_quad(&M, (double[]){k * 1.1 - (n - 1) * 0.55, 0.5, 0}, (double[]){0.5, 0, 0}, (double[]){0, 0.5, 0}, uv);
        mtl_jadd(kids, NULL, mtl_jn(mtl_jlen(ns))); mtl_jadd(ns, NULL, mtl_jfmt("{\"name\":\"%s\",\"mesh\":%d}", nm, mtl_mesh_json(&g_mtl_glb, &M, nm, 0)));
        mtl_jadd(items, nm, mtl_jfmt("{\"uv\":[%.8g,%.8g,%.8g,%.8g],\"size_m\":%.6g}", uv[0], uv[1], uv[2], uv[3], t.p.size_m)); mtl_mfree(&t); for (int m = 0; m < MT_N; m++) mtl_free(x.px[m]);
    }
    if (!P.alpha) { for (size_t i = 0; i < (size_t)W * (size_t)H; i++) memmove(g_mtl_tex.px[0] + i * 3, g_mtl_tex.px[0] + i * 4, 3); g_mtl_tex.ch[MT_COLOR] = 3; }
    if (!emit) g_mtl_tex.ch[MT_EMIT] = 0;
    P.emissive = strength; mtl_encode(&g_mtl_tex); mtl_embed(&g_mtl_glb, &g_mtl_tex, &P, "atlas", "atlas", seed);
    mtl_jadd(root, "name", mtl_js(ask->id && ask->id[0] ? ask->id : "atlas")); mtl_jadd(root, "children", kids); MtlJ *ex = mtl_jnew('o', NULL, 0), *at = mtl_jfmt("{\"size\":[%d,%d],\"padding\":%d}", W, H, MTL_PAD); mtl_jadd(at, "items", items); mtl_jadd(ex, "atlas", at); mtl_jadd(root, "extras", ex);
    if (!mtl_glb_write(ask->out, &g_mtl_glb)) return 0;
    snprintf(got->note, sizeof got->note, "atlas %dx%d with %d materials, %.0f%% used%s", W, H, n, 100.0 * area / ((double)W * H), lost ? "; sheen, clear coat and glass do not fit in one shared material and were left out" : "");
    return 1;
}

static int mtl_make1(const StAsk *ask, StGot *got) {
    const char *s = ask->spec && ask->spec[0] ? ask->spec : "{}"; MtlJ *spec = mtl_jparse(s, strlen(s)); const char *kind = ask->kind ? ask->kind : "material";
    if (!spec || spec->t != 'o') { mtl_next("write {\"kind\":\"material\",\"material\":\"wood\"}"); return mtl_fail("the description is not a JSON object"); }
    const size_t ol = ask->out ? strlen(ask->out) : 0; if (ol < 5 || strcmp(ask->out + ol - 4, ".glb")) { mtl_next("ask for a path ending in .glb"); return mtl_fail("materials are written as .glb"); }
    const int px = mtl_px(spec, !strcmp(kind, "atlas") ? 256 : 512), rays = 32; const uint32_t seed = (uint32_t)(ask->seed ^ ask->seed >> 32); if (!px) return 0;
    if (!strcmp(kind, "atlas")) return mtl_atlas(spec, ask, got, px, seed, rays);
    static const char *const SH[] = { "box", "ball", "cylinder", "slab", "card" }; int sh = !strcmp(kind, "ground") ? 3 : !strcmp(kind, "card") ? 4 : 0; char *want = mtl_jstr(spec, "shape"), *on = mtl_jstr(spec, "on");
    if (want && want[0] && !strcmp(kind, "material")) { for (sh = 0; sh < 5 && strcmp(SH[sh], want); sh++) { } if (sh == 5) { mtl_next("use \"shape\":\"box\", ball, cylinder, slab or card"); return mtl_fail("shape \"%.40s\" is unknown", want); } }
    double z[3]; for (int c = 0; c < 3; c++) { z[c] = ask->size[c]; if (!(z[c] >= 0 && z[c] <= 1000)) { mtl_next("write \"size\":[1,1,1]"); return mtl_fail("size is outside 0 to 1000 metres"); } }
    static const double DEF[5][3] = { {1, 1, 1}, {1, 1, 1}, {0.5, 1, 0.5}, {4, 0.1, 4}, {0.5, 0.5, 0.5} };
    for (int c = 0; c < 3; c++) if (z[c] <= 0) z[c] = DEF[sh][c];
    MtlMat t; if (!mtl_material(spec, sh == 4 ? "grass_card" : sh == 3 ? "grass" : "concrete", px, seed, rays, &t)) return 0;
    mtl_pack(&t, &g_mtl_tex); mtl_encode(&g_mtl_tex); size_t bytes = 0; for (int k = 0; k < MT_N; k++) bytes += g_mtl_tex.png[k].n;
    if (on && on[0]) {
        char *tg = mtl_jstr(spec, "target"), *uv = mtl_jstr(spec, "uv"); const double tl = mtl_jnum(spec, "tiles", 1); long tris;
        if (!(tl > 0 && tl <= 1000)) { mtl_next("write \"tiles\":1"); return mtl_fail("tiles must be above 0 and at most 1000"); }
        if (!mtl_glb_read(on, &g_mtl_glb)) return 0;
        const int m = mtl_embed(&g_mtl_glb, &g_mtl_tex, &t.p, t.name, t.how, seed), hit = mtl_apply(&g_mtl_glb, tg && tg[0] ? tg : "*", m, t.p.size_m, tl, uv && !strcmp(uv, "box"), &tris); if (!hit) return 0;
        if (ask->max_tris && tris > ask->max_tris) { mtl_next("allow %ld triangles, or simplify the model first", tris); return mtl_fail("the model already has %ld triangles, the limit is %ld", tris, ask->max_tris); }
        mtl_prune(&g_mtl_glb);
        if (!mtl_glb_write(ask->out, &g_mtl_glb)) return 0;
        snprintf(got->note, sizeof got->note, "%.24s %dpx on %d part%s of the model, %zu KB (%.119s)", t.name, px, hit, hit > 1 ? "s" : "", bytes >> 10, t.how); return 1;
    }
    MtlMesh M; double vol; const long lim = ask->max_tris > 0 ? ask->max_tris : ST_TRIS_PART; long need = sh == 0 || sh == 3 ? 12 : sh == 4 ? 2 : sh == 1 ? 48 : 32;
    if (lim < need) { mtl_next("allow %ld triangles", need); return mtl_fail("a %s needs %ld triangles, the limit is %ld", SH[sh], need, lim); }
    if (sh == 0 || sh == 3) { mtl_mbox(&M, z[0], z[1], z[2], t.p.size_m); vol = z[0] * z[1] * z[2]; }
    else if (sh == 1) { int sg = 64; while (sg > 8 && sg * (sg - 2) > lim) sg -= 4; mtl_mround(&M, 0, z[0], z[1], z[2], t.p.size_m, sg); vol = z[0] * z[1] * z[2] * MTL_PI / 6; }
    else if (sh == 2) { int sg = 48; while (sg > 8 && sg * 4 > lim) sg -= 4; mtl_mround(&M, 1, z[0], z[1], z[2], t.p.size_m, sg); vol = z[0] * z[1] * z[2] * MTL_PI / 4; }
    else {
        const double q = mtl_jnum(spec, "sheets", 3); if (!(q >= 1 && q <= 16) || q != floor(q)) { mtl_next("write \"sheets\":3"); return mtl_fail("sheets must be a whole number from 1 to 16"); }
        if (2 * q > lim) { mtl_next("write \"sheets\":%ld", lim / 2); return mtl_fail("%g sheets need %g triangles, the limit is %ld", q, 2 * q, lim); }
        mtl_mcard(&M, z[0], z[1], z[2], (int)q); vol = 0;
    }
    mtl_glb_new(&g_mtl_glb); mtl_embed(&g_mtl_glb, &g_mtl_tex, &t.p, t.name, t.how, seed); const char *id = ask->id && ask->id[0] ? ask->id : t.name; const int me = mtl_mesh_json(&g_mtl_glb, &M, t.name, 0);
    MtlJ *nd = mtl_jnew('o', NULL, 0); mtl_jadd(nd, "name", mtl_js(id)); mtl_jadd(nd, "mesh", mtl_jn(me));
    const int ball = sh == 1 && z[0] == z[1] && z[1] == z[2]; double mass = vol * t.p.density; if (mass < 0.01) mass = 0.01;
    mtl_jadd(nd, "extras", mtl_jfmt("{\"collision\":{\"shape\":\"%s\",\"size\":[%.6g,%.6g,%.6g],\"mass\":%.6g}}", ball ? "sphere" : "box", z[0], z[1], z[2], mass)); mtl_jadd(mtl_jget(g_mtl_glb.j, "nodes"), NULL, nd);
    if (!mtl_glb_write(ask->out, &g_mtl_glb)) return 0;
    snprintf(got->note, sizeof got->note, "%.24s %dpx on a %s of %.4gx%.4gx%.4g m, %d triangles, %zu KB (%.119s)", t.name, px, SH[sh], z[0], z[1], z[2], M.ni / 3, bytes >> 10, t.how);
    return 1;
}
#ifndef _WIN32
static pthread_mutex_t g_mtl_mx = PTHREAD_MUTEX_INITIALIZER;
#endif
__attribute__((unused)) static int mtl_make(const StAsk *ask, StGot *got) {
#ifndef _WIN32
    pthread_mutex_lock(&g_mtl_mx);
#endif
    volatile int ok = 0; memset(got, 0, sizeof *got); g_mtl_err[0] = g_mtl_next[0] = 0; memset(&g_mtl_photo, 0, sizeof g_mtl_photo); g_mtl_jmp_on = 1;
    if (!setjmp(g_mtl_jmp)) ok = mtl_make1(ask, got);
    g_mtl_jmp_on = 0; mtl_drop(); mtl_free_all(); memset(&g_mtl_photo, 0, sizeof g_mtl_photo);
    if (!ok) { got->note[0] = 0; snprintf(got->error, sizeof got->error, "%s", g_mtl_err[0] ? g_mtl_err : "the material could not be made"); snprintf(got->next, sizeof got->next, "%s", g_mtl_next[0] ? g_mtl_next : "try {\"kind\":\"material\",\"material\":\"wood\"}"); }
#ifndef _WIN32
    pthread_mutex_unlock(&g_mtl_mx);
#endif
    return ok;
}
#define ST_MAKER_MAT mtl_make, "material|ground|card|atlas", "a surface that looks real (wood, stone, metal, cloth, skin, fur...) on a simple shape, or on a model with \"on\"", "{\"kind\":\"material\",\"material\":\"wood\",\"shape\":\"box\",\"color\":\"#a9774a\"}"
