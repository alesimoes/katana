/* ---------- studio/gpu/cmd.c: katana studio draw ---------- */
typedef struct { const char *style, *out, *glb, *groom, *save; int check, card, frames, lod, w, h, ss, show, strands, cpu; float az, el, dist, fov, deep, up, eu, ph, tau, wind, time; } SgOpt;
static void sg_lights(SgFrame *f, float az) {      /* luz de estudio: principal, enchimento, contraluz; acompanha a camera */
    static const float L[3][6] = {{-.75f, .85f, .75f, 2.9f, 2.7f, 2.45f}, {.9f, .15f, .55f, .55f, .62f, .75f}, {.55f, .75f, -.95f, 3.2f, 3.3f, 3.5f}};
    f->nlight = 3; for (int i = 0; i < 3; i++) { const float s = sinf(az), c = cosf(az), x = L[i][0], z = L[i][2]; f->light[i].dir[0] = x * c + z * s; f->light[i].dir[1] = L[i][1]; f->light[i].dir[2] = z * c - x * s; for (int k = 0; k < 3; k++) f->light[i].col[k] = L[i][3 + k]; }
    const float sk[4] = {.62f, .68f, .78f, .80f}, gn[4] = {.24f, .21f, .19f, 0}; memcpy(f->sky, sk, 16); memcpy(f->gnd, gn, 16);
}
/* personagem, distancia ate ele e penteados, comuns a CPU e a placa */
typedef struct { SgChar c; SgSdf sdf; SgGroom g[3]; int ng; SgFrame f; SgSim sim; float (*rest)[4]; } SgShot;      /* rest: guias em repouso, quando ha vento */
static void sg_shot_free(SgShot *s) { for (int i = 0; i < s->ng; i++) sg_groom_free(&s->g[i]); free(s->sdf.d); free(s->rest); sg_char_free(&s->c); }
static int sg_shot_make(SgShot *s, const SgOpt *o) {
    memset(s, 0, sizeof *s); const double t = sg_now(); if (!sg_char_load(&s->c, o->glb)) return 0; const VwV3 hc = s->c.head.c; const SgStyle *st = sg_style(o->style); if (!st) { fprintf(stderr, "error: unknown style %s\n", o->style); return 0; } SgStyle q = *st; if (o->strands) q.strands = o->strands;
    if (o->eu >= 0) q.eu = o->eu; if (o->ph >= 0) q.ph = o->ph;
    sg_sdf_make(&s->sdf, &s->c.all, vw_v3(hc.x - .27f, hc.y - .42f, hc.z - .27f), vw_v3(hc.x + .27f, hc.y + .16f, hc.z + .27f), .003f, .02f);
    if (o->groom ? !sg_groom_load(&s->g[0], o->groom) : !sg_groom_make(&s->g[0], &q, &s->c.scalp, &s->c.head, &s->sdf, 1)) { fprintf(stderr, "error: cannot make the groom\n"); return 0; }
    if (o->wind > 0 && o->time > 0) { const float a = o->az * SG_PI / 180 + 2.3f; s->sim = (SgSim){{o->wind * sinf(a), .10f * o->wind, o->wind * cosf(a)}, 0, 1.f / 120, 1, s->g[0].ng, (int)(o->time * 120 + .5f), 0}; s->rest = sg_sim_cpu(&s->g[0], &s->sim, &s->sdf); }
    s->ng = 1; if (sg_brows(&s->g[s->ng], &s->c, &q)) s->ng++; if (sg_lashes(&s->g[s->ng], &s->c, &q)) s->ng++;
    if (o->groom && s->ng == 1) for (int i = 1; i < 3; i++) { char bs[1600]; snprintf(bs, sizeof bs, "%.1500s.%d", o->groom, i); if (sg_groom_load(&s->g[s->ng], bs)) s->ng++; }      /* o personagem pronto nao tem mais as malhas de guia */
    SgFrame *f = &s->f; f->zn = .05f; const float a = o->az * SG_PI / 180, e = o->el * SG_PI / 180; const VwV3 at = vw_v3(hc.x, hc.y + o->up, hc.z); sg_camera(f, vw3_add(at, vw3_mul(vw_v3(sinf(a) * cosf(e), sinf(e), cosf(a) * cosf(e)), o->dist)), at, o->fov, o->w, o->h); sg_lights(f, a);
    fprintf(stderr, "solid %d triangles, %d strands, %d points, %d brow and lash strands: %.1f s\n", s->c.all.nt, s->g[0].ns, s->g[0].ns * s->g[0].st.np, s->g[1].ns + s->g[2].ns, sg_now() - t); return 1;
}
#include "studio/gpu/draw.c"      /* o quadro na placa */
static int sg_draw(const SgOpt *o) {
    SgShot s; if (!sg_shot_make(&s, o)) return 1;
    { char bs[1600]; int sv = !o->save || sg_groom_save(&s.g[0], o->save); for (int i = 1; o->save && sv && i < s.ng; i++) { snprintf(bs, sizeof bs, "%.1500s.%d", o->save, i); sv = sg_groom_save(&s.g[i], bs); }      /* sobrancelha e cilios em <arquivo>.1 e .2 */
      if (!sv) { fprintf(stderr, "error: cannot write %s\n", o->save); sg_shot_free(&s); return 1; } }
    double t = sg_now(); const VwV3 hc = s.c.head.c, lo = vw_v3(hc.x - .24f, hc.y - .34f, hc.z - .2f), hi = vw_v3(hc.x + .24f, hc.y + .12f, hc.z + .2f); SgHair h[3];
    for (int i = 0; i < s.ng; i++) sg_hair_build(&h[i], &s.g[i], i ? NULL : &s.sdf, &s.f, i ? hc : lo, i ? hc : hi, i ? 0 : o->deep, &s.c.all, i ? &h[0] : NULL, o->card != 1 || o->check);
    fprintf(stderr, "build %.1f s, mass %d triangles, grid %dx%dx%d, sub %d\n", sg_now() - t, h[0].mass.nt, h[0].vol.n[0], h[0].vol.n[1], h[0].vol.n[2], h[0].f.sub); t = sg_now();
    if (o->check) { const int r = sg_check(&h[0], &s.g[0], &s.sdf, &s.c, o->out, (const float (*)[4])s.rest, &s.sim); for (int i = 0; i < s.ng; i++) sg_hair_free(&h[i]); sg_shot_free(&s); return r; }
    if (o->card) { const int r = sg_draw_card(h, &s, o); if (r && o->card == 2) fprintf(stderr, "the card did not draw it: drawing on the CPU\n"); else { for (int i = 0; i < s.ng; i++) sg_hair_free(&h[i]); sg_shot_free(&s); return r; } }
    uint8_t *px = xalloc((size_t)o->w * o->h, 4); sg_ref_image(h, s.ng, &s.c, o->ss, o->show, px, NULL); fprintf(stderr, "draw %.1f s\n", sg_now() - t); int ok = rgba_png_write(o->out, px, o->w, o->h);
    free(px); for (int i = 0; i < s.ng; i++) sg_hair_free(&h[i]); sg_shot_free(&s); return !ok;
}
static int sg_main(int argc, char **argv) {
    SgOpt o = {.style = "straight", .out = "draw.png", .w = 900, .h = 1100, .ss = 2, .az = 35, .el = 4, .dist = 1.2f, .fov = 24, .deep = 10, .up = -.03f, .eu = -1, .ph = -1, .frames = 16, .lod = 1, .tau = .5f, .time = 1};
    if (!argc) { fprintf(stderr, "katana studio draw --card 2 --glb <person.glb> --style wavy --out <picture.png>   --card 1 only the card, 2 the card or else the CPU, 0 the CPU (docs/studio/renderer.md)\n"); return 2; }
    for (int i = 0; i < argc; i++) {
        const char *k = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL; if (!v) { fprintf(stderr, "error: %s needs a value\n", k); return 2; } i++;
        if (!strcmp(k, "--style")) o.style = v; else if (!strcmp(k, "--out")) o.out = v; else if (!strcmp(k, "--glb")) o.glb = v; else if (!strcmp(k, "--groom")) o.groom = v; else if (!strcmp(k, "--save-groom")) o.save = v;
        else if (!strcmp(k, "--size")) { if (sscanf(v, "%dx%d", &o.w, &o.h) != 2 || o.w < 16 || o.h < 16 || o.w > 8192 || o.h > 8192) return fprintf(stderr, "error: --size WxH\n"), 2; }
        else if (!strcmp(k, "--ss")) o.ss = atoi(v); else if (!strcmp(k, "--show")) o.show = atoi(v); else if (!strcmp(k, "--strands")) o.strands = atoi(v); else if (!strcmp(k, "--az")) o.az = (float)atof(v); else if (!strcmp(k, "--el")) o.el = (float)atof(v); else if (!strcmp(k, "--dist")) o.dist = (float)atof(v); else if (!strcmp(k, "--fov")) o.fov = (float)atof(v); else if (!strcmp(k, "--check")) o.check = atoi(v); else if (!strcmp(k, "--card")) o.card = atoi(v); else if (!strcmp(k, "--frames")) o.frames = atoi(v); else if (!strcmp(k, "--lod")) o.lod = atoi(v); else if (!strcmp(k, "--error")) o.tau = (float)atof(v); else if (!strcmp(k, "--wind")) o.wind = (float)atof(v); else if (!strcmp(k, "--time")) o.time = (float)atof(v); else if (!strcmp(k, "--up")) o.up = (float)atof(v); else if (!strcmp(k, "--eu")) o.eu = (float)atof(v); else if (!strcmp(k, "--ph")) o.ph = (float)atof(v); else if (!strcmp(k, "--deep")) o.deep = (float)atof(v);
        else { fprintf(stderr, "error: unknown option %s\n", k); return 2; }
    }
    if (o.frames < 1 || o.frames > 1024) o.frames = 16;
    if (o.ss < 1 || o.ss > 4) o.ss = 2;
    return sg_draw(&o);
}
