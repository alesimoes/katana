/* ---------- studio/tech/photo.c: a foto de estudio, a mesma do carro e do objeto: paineis grandes com borda em degrade, chao que reflete ----------
 * katana studio-tech photo --glb m.glb: qualquer modelo pronto, com todas as texturas (cor, metal e rugosidade, normal, brilho). */
/* caixa de luz no ceu do estudio: direcao (graus, em relacao a camera), tamanho, borda macia */
typedef struct { float az, el, w, h, soft, power; TqV col; } TqBox;
static void tq_photo_sky(TqScene *s, float cam_az) {      /* cam_az: de onde a camera olha; 0 = atras da camera, 90 = a direita dela */
    static const TqBox B[] = {
        {0, 80, 150, 26, 14, 3.4f, {1, .985f, .96f}}, {-58, 30, 70, 18, 11, 4.0f, {.93f, .97f, 1}}, {58, 26, 60, 14, 9, 2.6f, {1, .965f, .92f}}, {-4, 42, 60, 10, 9, 2.6f, {1, 1, 1}},
        {-142, 30, 40, 7, 5, 9.f, {.84f, .92f, 1}}, {146, 27, 38, 7, 5, 7.5f, {1, .94f, .86f}}, {-102, 44, 46, 13, 11, 3.0f, {.95f, .98f, 1}}, {102, 40, 46, 13, 11, 3.0f, {1, .97f, .94f}}};
    TqEnv *e = &s->env; e->w = 720; e->h = 360; e->c = xalloc((size_t)e->w * e->h, sizeof(TqV));
    for (int i = 0; i < e->w * e->h; i++) {
        const TqV d = tq_env_dir(e, (float)(i % e->w) + .5f, (float)(i / e->w) + .5f); const float up = tq_sat(d.y); TqV c = tq_mix(tq_v(.030f, .031f, .036f), tq_v(.10f, .104f, .115f), tq_step(0, .8f, up)); if (d.y < 0) c = tq_g(.03f);
        for (size_t k = 0; k < sizeof B / sizeof *B; k++) { const float az = (cam_az + B[k].az) * TQ_PI / 180, el = B[k].el * TQ_PI / 180; const TqV n = tq_v(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el)), r = tq_norm(tq_cross(tq_v(0, 1, 0), n)), u = tq_cross(n, r); const float z = tq_dot(d, n); if (z < .1f) continue;
            const float a = atan2f(tq_dot(d, r), z) * 180 / TQ_PI, b = asinf(tq_clamp(tq_dot(d, u), -1, 1)) * 180 / TQ_PI, m = tq_step(B[k].w / 2 + B[k].soft, B[k].w / 2 - B[k].soft, fabsf(a)) * tq_step(B[k].h / 2 + B[k].soft, B[k].h / 2 - B[k].soft, fabsf(b)); c = tq_mad(c, B[k].col, B[k].power * m); }
        e->c[i] = c;
    }
    tq_env_done(e);
}
static void tq_photo_floor(const TqMat *m, const TqPoint *p, TqSurf *s) { (void)m; const float n = tq_fbm(tq_mul(p->p, 3), 4); s->rough = .5f; s->coat = .6f; s->coat_rough = .22f + .04f * n; const float d2 = p->p.x * p->p.x + p->p.z * p->p.z; s->base = tq_mul(s->base, (1 + .15f * n) * (.10f + .90f * expf(-d2 / 42))); s->coat *= .35f + .65f * expf(-d2 / 90);      /* a luz morre longe do assunto */ }
/* chao e luz em volta da origem, para um assunto de uns 4 a 5 m; az: de onde a camera olha, em graus */
static void tq_photo_set(TqScene *s, float az) {
    TqMesh f; const float a = az * TQ_PI / 180, ca = cosf(a), sa = sinf(a); tq_sweep(&f, 120, 40, 34, 14, 18); TqMat q = {tq_photo_floor, {.075f, .076f, .082f}, {0}, {0}, 0, .5f}; q.ior = 1.5f;
    for (int i = 0; i < f.nv; i++) { const TqV p = f.p[i], n = f.n[i]; f.p[i] = tq_v(p.x * ca + p.z * sa, p.y, -p.x * sa + p.z * ca); f.n[i] = tq_v(n.x * ca + n.z * sa, n.y, -n.x * sa + n.z * ca); }
    tq_scene_mesh(s, &f, tq_scene_mat(s, &q)); tq_mesh_free(&f); tq_photo_sky(s, az);
}
static struct { const TqGlb *g; const TqMesh *m; } g_tq_photo;
static TqV tq_texel(const TqTex *t, const float *uv, int linear) {      /* com repeticao */
    const float u = (uv[0] - floorf(uv[0])) * t->w - .5f, v = (uv[1] - floorf(uv[1])) * t->h - .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float fx = u - x, fy = v - y; TqV c = {0};
    for (int k = 0; k < 4; k++) { const int X = (x + (k & 1) + t->w) % t->w, Y = (y + (k >> 1) + t->h) % t->h; const uint8_t *q = t->px + 4 * ((size_t)Y * t->w + X); TqV e = tq_v(q[0] / 255.f, q[1] / 255.f, q[2] / 255.f); if (!linear) e = tq_v(tq_linear(e.x), tq_linear(e.y), tq_linear(e.z)); c = tq_mad(c, e, (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy)); } return c;
}
static const TqTex *tq_photo_tex(int i) { const TqGlb *g = g_tq_photo.g; return i >= 0 && i < g->ntex && g->tex[i].px ? &g->tex[i] : NULL; }
static void tq_photo_mat(const TqMat *q, const TqPoint *p, TqSurf *s) {
    const TqGMat *m = &g_tq_photo.g->mat[(int)q->a[0]]; const TqTex *t; s->metal = m->metal1; s->rough = m->rough1;
    if ((t = tq_photo_tex(m->mr))) { const TqV r = tq_texel(t, p->uv, 1); s->rough *= r.y; s->metal *= r.z; }
    if ((t = tq_photo_tex(m->nrm)) && tq_dot(p->dpdu, p->dpdu) > 0) {
        const TqMesh *w = g_tq_photo.m; const int *v = w->t[p->id]; const float det = (w->uv[v[1]][0] - w->uv[v[0]][0]) * (w->uv[v[2]][1] - w->uv[v[0]][1]) - (w->uv[v[2]][0] - w->uv[v[0]][0]) * (w->uv[v[1]][1] - w->uv[v[0]][1]);
        const TqV c = tq_texel(t, p->uv, 1), T = tq_norm(tq_mad(p->dpdu, s->n, -tq_dot(p->dpdu, s->n))), B = tq_mul(tq_cross(s->n, T), det > 0 ? -1 : 1); s->n = s->coat_n = tq_norm(tq_add(tq_mul(s->n, fmaxf(2 * c.z - 1, .05f)), tq_add(tq_mul(T, 2 * c.x - 1), tq_mul(B, 2 * c.y - 1)))); s->t = T;
    }
    if ((t = tq_photo_tex(m->emi))) s->emit = tq_had(m->emit, tq_texel(t, p->uv, 0)); else s->emit = m->emit;
    if (m->blend) { s->trans = 1; s->thin = 1; s->ior = 1.5f; s->rough = fmaxf(s->rough, .02f); }
}
/* o grao do chao e do fundo: media so entre pontos de chao com luz parecida; o objeto fica como foi tracado. nt: triangulos antes do chao */
typedef struct { const TqImg *m; const TqV *in; TqV *out; const uint8_t *fl; int step; } TqCalm;
static void tq_calm_row(void *v, int y) {
    const TqCalm *q = v; const int w = q->m->w, h = q->m->h; for (int x = 0; x < w; x++) {
        const size_t i = (size_t)y * w + x; if (!q->fl[i]) { q->out[i] = q->in[i]; continue; } const TqV c = q->in[i]; const float l = tq_lum(c); TqV s = {0}; float ws = 0;
        for (int b = -2; b < 3; b++) for (int a = -2; a < 3; a++) { const int X = x + a * q->step, Y = y + b * q->step; if (X < 0 || Y < 0 || X >= w || Y >= h) continue; const size_t j = (size_t)Y * w + X; if (!q->fl[j]) continue; const float d = (tq_lum(q->in[j]) - l) / (.35f * l + .004f), g = expf(-.5f * d * d / (q->step > 1 ? .3f : 2)) * (float[]){6, 4, 1}[abs(a)] * (float[]){6, 4, 1}[abs(b)]; s = tq_mad(s, q->in[j], g); ws += g; }
        q->out[i] = tq_mul(s, 1 / ws);
    }
}
static void tq_calm(const TqScene *s, const TqCam *c, TqImg *m, int nt) {
    const size_t N = (size_t)m->w * m->h; uint8_t *f = xalloc(N, 1); for (int y = 0; y < m->h; y++) for (int x = 0; x < m->w; x++) { const TqV d = tq_add(tq_mul(c->F, c->k), tq_add(tq_mul(c->R, x + .5f - .5f * c->w), tq_mul(c->U, .5f * c->h - y - .5f))); const TqRay r = {c->eye, tq_norm(d), 0, TQ_BIG}; TqHit h; f[(size_t)y * m->w + x] = !tq_bvh_ray(&s->bvh, &r, &h, 0) || h.id >= nt; }
    uint8_t *g = xalloc(N, 1); for (int y = 0; y < m->h; y++) for (int x = 0; x < m->w; x++) { int ok = 1; for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) { const int X = x + a, Y = y + b; if (X >= 0 && Y >= 0 && X < m->w && Y < m->h) ok &= f[(size_t)Y * m->w + X]; } g[(size_t)y * m->w + x] = (uint8_t)ok; }
    TqV *t = xalloc(N, sizeof *t); for (int k = 0; k < 4; k++) { TqCalm q = {m, k & 1 ? t : m->c, k & 1 ? m->c : t, g, 1 << k}; tq_par(m->h, tq_calm_row, &q); } free(t); free(f); free(g);
}
static int tq_cmd_photo(const TqArg *a) {      /* az e el em graus; zoom > 1 chega perto de at (fracao da caixa) */
    int w = 960, h = 720; if (!tq_size(a, &w, &h)) return 2; const char *glb = tq_opt(a, "glb", NULL), *out = tq_opt(a, "out", "photo.png"); if (!glb) { fprintf(stderr, "error: --glb model.glb is missing\n"); return 2; }
    TqGlb g; char e[300]; g_tq_maps = 1; const int got = tq_glb_load(&g, glb, e, sizeof e); g_tq_maps = 0; if (!got) { fprintf(stderr, "error: %s\n", e); return 1; }
    TqV lo, hi; tq_mesh_box(&g.mesh, &lo, &hi); { const TqV b = tq_sub(hi, lo); if (b.x < .4f * b.y && b.z > 2 * b.y && !tq_opt(a, "az", NULL)) { for (int i = 0; i < g.mesh.nv; i++) { TqV *p = &g.mesh.p[i], *n = &g.mesh.n[i]; *p = tq_v(-p->y, p->x, p->z); *n = tq_v(-n->y, n->x, n->z); } tq_mesh_box(&g.mesh, &lo, &hi); } }      /* espada, faca: deitada, com a face para cima */
    const TqV d0 = tq_sub(hi, lo); const float k = 4.6f / fmaxf(tq_len(d0), 1e-9f); tq_mesh_move(&g.mesh, k, tq_v(-.5f * k * (lo.x + hi.x), -k * lo.y + .002f, -.5f * k * (lo.z + hi.z))); const TqV d = tq_mul(d0, k);
    const int thin = d.z > 3 * fmaxf(d.x, d.y); const float az = tq_optf(a, "az", thin ? 68 : 35), el = tq_optf(a, "el", thin ? 38 : 16), fov = 27, A = az * TQ_PI / 180, E = el * TQ_PI / 180, zoom = fmaxf(tq_optf(a, "zoom", 1), .1f); const TqV dir = tq_v(sinf(A) * cosf(E), sinf(E), cosf(A) * cosf(E));
    TqV at = tq_v(0, .5f * d.y, 0); { const char *s = tq_opt(a, "at", NULL); TqV f; if (s && sscanf(s, "%f,%f,%f", &f.x, &f.y, &f.z) == 3) at = tq_v((f.x - .5f) * d.x, f.y * d.y, (f.z - .5f) * d.z); }
    float D = 0; { const TqCam c = tq_camera(tq_add(at, dir), at, fov, w, h); const float ty = .5f * h / c.k * .84f, tx = .5f * w / c.k * .84f; for (int i = 0; i < 8; i++) { const TqV p = tq_sub(tq_v((i & 1 ? .5f : -.5f) * d.x, i & 2 ? d.y : 0, (i & 4 ? .5f : -.5f) * d.z), tq_v(0, .5f * d.y, 0)); D = fmaxf(D, fmaxf(fabsf(tq_dot(p, c.R)) / tx, fabsf(tq_dot(p, c.U)) / ty) - tq_dot(p, c.F)); } }
    TqScene s; tq_scene_init(&s); for (int i = 0; i < g.nmat; i++) { TqMat q = {0}; q.fn = tq_photo_mat; q.base = g.mat[i].base; q.tex = g.mat[i].tex >= 0 && g.tex[g.mat[i].tex].px ? &g.tex[g.mat[i].tex] : NULL; q.ior = 1.5f; q.rough = .5f; q.a[0] = (float)i; tq_scene_mat(&s, &q); }
    tq_scene_mesh(&s, &g.mesh, -1); tq_photo_set(&s, az); s.mat[s.nmat - 1].base = tq_mul(s.mat[s.nmat - 1].base, .4f); g_tq_photo.g = &g; g_tq_photo.m = &s.mesh; s.clamp = 4; s.depth = 8;
    const TqCam c = tq_camera(tq_add(at, tq_mul(dir, D / zoom)), at, fov, w, h); const double t0 = tq_now(); const int spp = tq_opti(a, "spp", 64); TqImg im = tq_img(w, h); tq_draw(&s, &c, &im, spp); tq_calm(&s, &c, &im, g.mesh.nt);
    const int ok = tq_img_png(&im, out, tq_optf(a, "exposure", 1), 1); tq_img_free(&im); if (!ok) fprintf(stderr, "error: cannot write %s\n", out); else printf("%s: %dx%d, %d paths per pixel, %d triangles, %.1f s\n", out, w, h, spp, g.mesh.nt, tq_now() - t0); tq_scene_free(&s); tq_glb_free(&g); return !ok;
}
