/* ---------- studio/gpu/cmd.c: katana studio draw ---------- */
typedef struct { const char *style, *beard, *out, *glb, *groom, *save, *tris, *bake, *paint; int bake_n, check, card, frames, lod, w, h, ss, show, strands, sheet; float len, az, el, dist, fov, deep, up, eu, ph, tau, wind, time; } SgOpt;
static void sg_lights(SgFrame *f, float az) {      /* luz de estudio: principal, enchimento, contraluz; acompanha a camera */
    static const float L[3][6] = {{-.75f, .85f, .75f, 2.9f, 2.7f, 2.45f}, {.9f, .15f, .55f, .55f, .62f, .75f}, {.55f, .75f, -.95f, 3.2f, 3.3f, 3.5f}};
    f->nlight = 3; for (int i = 0; i < 3; i++) { const float s = sinf(az), c = cosf(az), x = L[i][0], z = L[i][2]; f->light[i].dir[0] = x * c + z * s; f->light[i].dir[1] = L[i][1]; f->light[i].dir[2] = z * c - x * s; for (int k = 0; k < 3; k++) f->light[i].col[k] = L[i][3 + k]; }
    const float sk[4] = {.62f, .68f, .78f, .80f}, gn[4] = {.24f, .21f, .19f, 0}; memcpy(f->sky, sk, 16); memcpy(f->gnd, gn, 16);
}
/* personagem, distancia ate ele e penteados, comuns a CPU e a placa */
typedef struct { SgChar c; SgSdf sdf; SgGroom g[4]; int ng; SgFrame f; SgSim sim; float (*rest)[4], expo; } SgShot;      /* rest: guias em repouso, quando ha vento */
static void sg_shot_free(SgShot *s) { for (int i = 0; i < s->ng; i++) sg_groom_free(&s->g[i]); free(s->sdf.d); free(s->rest); sg_char_free(&s->c); }
static void sg_shot_cam(SgShot *s, const SgOpt *o) {
    const VwV3 hc = s->c.head.c;
    SgFrame *f = &s->f; f->zn = .05f; const float a = o->az * SG_PI / 180, e = o->el * SG_PI / 180; const VwV3 at = vw_v3(hc.x, hc.y + o->up, hc.z); sg_camera(f, vw3_add(at, vw3_mul(vw_v3(sinf(a) * cosf(e), sinf(e), cosf(a) * cosf(e)), o->dist)), at, o->fov, o->w, o->h); sg_lights(f, a);
    f->sky[3] *= s->expo;      /* a camera mede a luz pela pele: a clara nao estoura e a escura nao some */
}
static void sg_reach(SgGroom *g, const SgGroom *b) {      /* b usa a grade de luz de g */
    const VwV3 m = vw_v3(b->st.len * 1.3f, b->st.len * 1.3f, b->st.len * 1.3f); for (int i = 0; i < b->ns; i++) { const VwV3 p = vw_v3(b->s[i].root[0], b->s[i].root[1], b->s[i].root[2]), lo = vw3_sub(p, m), hi = vw3_add(p, m); g->lo = g->reach ? vw3_min(g->lo, lo) : lo; g->hi = g->reach ? vw3_max(g->hi, hi) : hi; g->reach = 1; }
}
/* debaixo de chapeu, elmo ou capuz nao nasce fio: so os triangulos do couro cabeludo que veem o ar. Devolve copia rasa de scalp com indices proprios */
static SgSurf sg_open_scalp(const SgChar *c) {
    SgSurf o = c->scalp; o.ix = xalloc((size_t)o.nt * 3 + 3, 4); o.nt = 0; const VwV3 h = c->head.c; const float R = 2.2f * fmaxf(c->head.r.y, c->head.r.z); int *q = xalloc((size_t)c->all.nt + 1, sizeof *q), nq = 0;
    if (c->on) for (int t = 0; t < c->all.nt; t++) { const int k = c->cls[c->g.tri[c->tri[t]].inst]; const VwV3 p = c->all.p[c->all.ix[t * 3L]]; if (k != SG_C_SKIN && k != SG_C_EYE && p.y > h.y - .5f * c->head.r.y && vw3_len(vw3_sub(p, h)) < R + .3f && strcasecmp(c->s.node[c->g.inst[c->g.tri[c->tri[t]].inst].node].name, "teeth")) q[nq++] = t; }
    for (int t = 0; t < c->scalp.nt; t++) {
        const uint32_t *x = c->scalp.ix + t * 3L; const VwV3 p = vw3_mul(vw3_add(c->scalp.p[x[0]], vw3_add(c->scalp.p[x[1]], c->scalp.p[x[2]])), 1.f / 3), d = vw3_norm(vw3_add(c->scalp.n[x[0]], vw3_add(c->scalp.n[x[1]], c->scalp.n[x[2]]))); int hit = 0;
        for (int i = 0; i < nq && !hit && p.y > h.y - 1.2f * c->head.r.y; i++) { const uint32_t *y = c->all.ix + q[i] * 3L; const VwV3 a = c->all.p[y[0]], e = vw3_sub(c->all.p[y[1]], a), f = vw3_sub(c->all.p[y[2]], a), s = vw3_sub(p, a), g = vw3_cross(d, f), k = vw3_cross(s, e); const float D = vw3_dot(e, g); if (fabsf(D) < 1e-14f) continue; const float u = vw3_dot(s, g) / D, v = vw3_dot(d, k) / D, w = vw3_dot(f, k) / D; hit = u >= 0 && v >= 0 && u + v <= 1 && w > -.004f && w < .09f; }
        if (!hit) { memcpy(o.ix + o.nt * 3L, x, 12); o.nt++; }
    }
    free(q); return o;
}
static int sg_shot_make(SgShot *s, const SgOpt *o) {
    memset(s, 0, sizeof *s); const double t = sg_now(); if (!sg_char_load(&s->c, o->glb)) return 0; s->expo = vw_clampf(powf(.22f / fmaxf(.3f * s->c.skin.x + .6f * s->c.skin.y + .1f * s->c.skin.z, .01f), .35f), .70f, 1.25f); const VwV3 hc = s->c.head.c; const SgStyle *st = sg_style(o->style); if (!st) { fprintf(stderr, "error: unknown style %s\n", o->style); return 0; } SgStyle q = *st; const int bald = !strcmp(q.name, "none"); if (o->strands && !bald) q.strands = o->strands; if (o->len > 0) q.len = vw_clampf(o->len, .002f, .60f);
    if (o->eu >= 0) q.eu = o->eu; if (o->ph > -5) q.ph = o->ph;      /* negativo tira o amarelo: grisalho e branco */
    sg_sdf_make(&s->sdf, &s->c.all, vw_v3(hc.x - .27f, hc.y - .42f, hc.z - .27f), vw_v3(hc.x + .27f, hc.y + .16f, hc.z + .27f), .003f, .02f);
    SgSurf open = {0}; if (!o->groom) open = sg_open_scalp(&s->c); const int made = o->groom ? sg_groom_load(&s->g[0], o->groom) : sg_groom_make(&s->g[0], &q, &open, &s->c.head, &s->sdf, 1); free(open.ix); if (!made) { fprintf(stderr, "error: cannot make the groom\n"); return 0; }
    if (o->wind > 0 && o->time > 0) { const float a = o->az * SG_PI / 180 + 2.3f; s->sim = (SgSim){{o->wind * sinf(a), .10f * o->wind, o->wind * cosf(a)}, 0, 1.f / 120, 1, s->g[0].ng, (int)(o->time * 120 + .5f), 0}; s->rest = sg_sim_cpu(&s->g[0], &s->sim, &s->sdf); }
    s->ng = 1; if (sg_brows(&s->g[s->ng], &s->c, &q)) s->ng++; if (sg_lashes(&s->g[s->ng], &s->c, &q)) s->ng++; if (o->beard && sg_beard(&s->g[s->ng], &s->c, &q, sg_beard_of(o->beard))) sg_reach(&s->g[0], &s->g[s->ng++]);
    if (o->groom && s->ng == 1) for (int i = 1; i < 4; i++) { char bs[1600]; snprintf(bs, sizeof bs, "%.1500s.%d", o->groom, i); if (sg_groom_load(&s->g[s->ng], bs)) sg_reach(&s->g[0], &s->g[s->ng++]); }      /* o personagem pronto nao tem mais as malhas de guia */
    if (strcmp(s->g[0].st.name, "none")) { const float k = 1 - .58f * vw_clampf((s->g[0].st.eu + .4f * s->g[0].st.ph) / 1.8f, 0, 1); s->c.skin = vw3_mul(s->c.skin, k); }      /* entre as raizes ve-se a pele com fios escuros brotando, nao a pele limpa */
    else memset(s->c.root, 0, (size_t)s->c.all.nv * sizeof(float));      /* careca: a pele da cabeca aparece como e */
    for (int i = 1; i < s->ng; i++) if (s->c.on && sg_is_beard(&s->g[i].st)) { float *w = sg_beard_cover(&s->c, &s->g[i]); const float k = s->g[i].st.len < .005f ? .45f : .85f; for (int v = 0; v < s->c.all.nv; v++) s->c.root[v] = fmaxf(s->c.root[v], k * w[v]); free(w); }      /* a pele debaixo da barba fica na sombra dela, sem brilho: sem isto o fio claro parece salpico */
    sg_shot_cam(s, o);
    fprintf(stderr, "solid %d triangles, %d strands, %d points, %d brow, lash and beard strands: %.1f s\n", s->c.all.nt, s->g[0].ns, s->g[0].ns * s->g[0].st.np, s->g[1].ns + s->g[2].ns + s->g[3].ns, sg_now() - t); return 1;
}
#include "studio/gpu/draw.c"      /* o quadro na placa */
/* uma vista da camera s->f em px; body: as sombras alcancam o corpo inteiro, nao so a cabeca */
static int sg_view(SgShot *s, const SgOpt *o, int body, uint8_t *px) {
    double t = sg_now(); const VwV3 hc = s->c.head.c; VwV3 lo = vw_v3(hc.x - .24f, hc.y - .34f, hc.z - .2f), hi = vw_v3(hc.x + .24f, hc.y + .12f, hc.z + .2f); SgHair h[4]; int bad = 1;
    if (body) for (int i = 0; i < s->c.all.nv; i++) { lo = vw3_min(lo, s->c.all.p[i]); hi = vw3_max(hi, s->c.all.p[i]); }
    for (int i = 0; i < s->ng; i++) sg_hair_build(&h[i], &s->g[i], i ? NULL : &s->sdf, &s->f, i ? hc : lo, i ? hc : hi, i ? 0 : o->deep, &s->c.all, i ? &h[0] : NULL, o->card != 1 || o->check);
    fprintf(stderr, "build %.1f s, mass %d triangles, grid %dx%dx%d, sub %d\n", sg_now() - t, h[0].mass.nt, h[0].vol.n[0], h[0].vol.n[1], h[0].vol.n[2], h[0].f.sub); t = sg_now();
    if (o->check) bad = sg_check(&h[0], &s->g[0], &s->sdf, &s->c, o->out, (const float (*)[4])s->rest, &s->sim);
    else {
        if (o->card) { bad = sg_draw_card(h, s, o, px); if (bad && o->card == 2) fprintf(stderr, "the card did not draw it: drawing on the CPU\n"); }
        if (!o->card || (bad && o->card == 2)) { sg_ref_image(h, s->ng, &s->c, o->ss, o->show, px, NULL); bad = 0; } fprintf(stderr, "draw %.1f s\n", sg_now() - t);
    }
    for (int i = 0; i < s->ng; i++) sg_hair_free(&h[i]); return bad;
}
/* folha: rosto de frente, de lado e a nuca; corpo de frente, de lado e de costas */
static int sg_sheet(SgShot *s, const SgOpt *o, uint8_t *px) {
    const int W = o->w / 3, H = o->h / 2; float y0 = 1e9f, y1 = -1e9f, r = .3f; for (int i = 0; i < s->c.all.nv; i++) { const VwV3 p = s->c.all.p[i]; y0 = fminf(y0, p.y); y1 = fmaxf(y1, p.y); r = fmaxf(r, fmaxf(fabsf(p.x - s->c.head.c.x), fabsf(p.z - s->c.head.c.z))); }
    uint8_t *im = xalloc((size_t)W * H, 4); int bad = 0;
    for (int k = 0; k < 6 && !bad; k++) {
        static const float AZ[6] = {0, 90, 180, 0, 90, 180}; SgOpt q = *o; q.w = W; q.h = H; q.sheet = 0; q.az = AZ[k]; q.el = k < 3 ? 2 : 0; q.fov = 24;
        if (k < 3) { q.dist = 1.05f; q.up = -.04f; } else { const float t = tanf(12 * SG_PI / 180); q.up = (y0 + y1) * .5f - s->c.head.c.y; q.dist = fmaxf((y1 - y0) * .54f / t, r * 1.08f * (float)H / ((float)W * t)) + .2f; }
        sg_shot_cam(s, &q); bad = sg_view(s, &q, k > 2, im); for (int y = 0; y < H && !bad; y++) memcpy(px + ((size_t)(k / 3 * H + y) * o->w + (size_t)(k % 3 * W)) * 4, im + (size_t)y * W * 4, (size_t)W * 4);
    }
    free(im); return bad;
}
#include "studio/gpu/paint.c"     /* o comeco dos fios na textura da pele */
#include "studio/gpu/cards.c"     /* o penteado em triangulos */
static int sg_draw(const SgOpt *o) {
    if (o->beard && strcmp(o->beard, "none") && sg_beard_of(o->beard) < 0) { fprintf(stderr, "error: unknown beard %s: use none, stubble, short, full, goatee or mustache\n", o->beard); return 1; }
    SgShot s; if (!sg_shot_make(&s, o)) return 1;
    { char bs[1600]; int sv = !o->save || sg_groom_save(&s.g[0], o->save); for (int i = 1; o->save && sv && i < s.ng; i++) { snprintf(bs, sizeof bs, "%.1500s.%d", o->save, i); sv = sg_groom_save(&s.g[i], bs); }      /* sobrancelha, cilios e barba em <arquivo>.1, .2 e .3 */
      if (!sv) { fprintf(stderr, "error: cannot write %s\n", o->save); sg_shot_free(&s); return 1; } }
    if (o->tris) { int bad = sg_cards(&s, o->tris); if (!bad && o->paint) { int w, h; uint8_t *q = sg_paint(&s, 2048, &w, &h); if (q) { bad = !rgba_png_write(o->paint, q, w, h); free(q); } } sg_shot_free(&s); return bad; }
    uint8_t *px = xalloc((size_t)o->w * o->h, 4); memset(px, 255, (size_t)o->w * o->h * 4); int bad = o->sheet ? sg_sheet(&s, o, px) : sg_view(&s, o, 0, px); sg_shot_free(&s);
    if (!bad && !o->check && !rgba_png_write(o->out, px, o->w, o->h)) { fprintf(stderr, "error: cannot write %s\n", o->out); bad = 1; }
    free(px); return bad;
}
#include "studio/gpu/bake.c"      /* o cabelo dentro do .glb de um jogo */
static int sg_main(int argc, char **argv) {
    SgOpt o = {.style = "straight", .out = "draw.png", .w = 900, .h = 1100, .ss = 2, .az = 35, .el = 4, .dist = 1.2f, .fov = 24, .deep = 10, .up = -.03f, .eu = -1, .ph = -9, .frames = 16, .lod = 1, .tau = .5f, .time = 1};
    if (!argc) { fprintf(stderr, "katana studio draw --card 2 --glb <person.glb> --style wavy --out <picture.png>   --card 1 only the card, 2 the card or else the CPU, 0 the CPU (docs/studio/renderer.md)\n  --triangles <hair.glb>   no picture: the same hair, eyebrows, lashes and beard as triangles with a strand texture, for a game that does not draw curves (docs/studio/hair.md)\n  --paint <skin.png>   with --triangles: the skin color of the person with the start of every hair painted in it, to go under the strips\n"); return 2; }
    for (int i = 0; i < argc; i++) {
        const char *k = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL; if (!v) { fprintf(stderr, "error: %s needs a value\n", k); return 2; } i++;
        if (!strcmp(k, "--style")) o.style = v; else if (!strcmp(k, "--beard")) o.beard = v; else if (!strcmp(k, "--length")) o.len = (float)atof(v); else if (!strcmp(k, "--out")) o.out = v; else if (!strcmp(k, "--glb")) o.glb = v; else if (!strcmp(k, "--groom")) o.groom = v; else if (!strcmp(k, "--save-groom")) o.save = v; else if (!strcmp(k, "--triangles")) o.tris = v; else if (!strcmp(k, "--bake")) o.bake = v; else if (!strcmp(k, "--paint")) o.paint = v; else if (!strcmp(k, "--lines")) o.bake_n = atoi(v);
        else if (!strcmp(k, "--size")) { if (sscanf(v, "%dx%d", &o.w, &o.h) != 2 || o.w < 16 || o.h < 16 || o.w > 8192 || o.h > 8192) return fprintf(stderr, "error: --size WxH\n"), 2; }
        else if (!strcmp(k, "--ss")) o.ss = atoi(v); else if (!strcmp(k, "--sheet")) o.sheet = atoi(v); else if (!strcmp(k, "--show")) o.show = atoi(v); else if (!strcmp(k, "--strands")) o.strands = atoi(v); else if (!strcmp(k, "--az")) o.az = (float)atof(v); else if (!strcmp(k, "--el")) o.el = (float)atof(v); else if (!strcmp(k, "--dist")) o.dist = (float)atof(v); else if (!strcmp(k, "--fov")) o.fov = (float)atof(v); else if (!strcmp(k, "--check")) o.check = atoi(v); else if (!strcmp(k, "--card")) o.card = atoi(v); else if (!strcmp(k, "--frames")) o.frames = atoi(v); else if (!strcmp(k, "--lod")) o.lod = atoi(v); else if (!strcmp(k, "--error")) o.tau = (float)atof(v); else if (!strcmp(k, "--wind")) o.wind = (float)atof(v); else if (!strcmp(k, "--time")) o.time = (float)atof(v); else if (!strcmp(k, "--up")) o.up = (float)atof(v); else if (!strcmp(k, "--eu")) o.eu = (float)atof(v); else if (!strcmp(k, "--ph")) o.ph = (float)atof(v); else if (!strcmp(k, "--deep")) o.deep = (float)atof(v);
        else { fprintf(stderr, "error: unknown option %s\n", k); return 2; }
    }
    if (o.frames < 1 || o.frames > 1024) o.frames = 16;
    if (o.sheet && (o.w < 96 || o.h < 64)) { fprintf(stderr, "error: a sheet needs at least 96x64\n"); return 2; }
    if (o.ss < 1 || o.ss > 4) o.ss = 2;
    if (o.bake) { if (o.bake_n < 100 || o.bake_n > 100000) o.bake_n = 9000; if (!o.glb || !o.groom) return fprintf(stderr, "error: --bake game.glb needs --glb person.glb --groom person.kgroom\n"), 2; return sg_bake(&o); }
    return sg_draw(&o);
}
