/* ---------- studio/vehicle/render.c: a foto de estudio do veiculo, pelo tracado de caminhos de studio/tech ----------
 * Luz de estudio de carro: paineis grandes com borda em degrade, que o verniz reflete como faixas suaves em vez de estourar. */
typedef struct { float base[3], metal, rough, coat, coat_rough, emit, trans, flake; int tex, two; const char *name, *klass; } VhMat;
typedef struct { const VhMat *m; const TqTex *base, *mr; } VhShade;
static VhShade g_vh_shade[48];
static TqV vh_texel(const TqTex *t, float u, float v, int linear) {
    u = u * t->w - .5f; v = v * t->h - .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float fx = u - x, fy = v - y; TqV c = {0};
    for (int k = 0; k < 4; k++) { const int X = (int)tq_clamp(x + (k & 1), 0, t->w - 1), Y = (int)tq_clamp(y + (k >> 1), 0, t->h - 1); const uint8_t *q = t->px + 4 * ((size_t)Y * t->w + X); const TqV e = tq_v(q[0] / 255.f, q[1] / 255.f, q[2] / 255.f); c = tq_mad(c, linear ? e : tq_vlinear(e), (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy)); } return c;
}
static void vh_shade(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const VhShade *q = &g_vh_shade[(int)m->a[0]]; const VhMat *v = q->m; s->base = tq_v(v->base[0], v->base[1], v->base[2]); s->metal = v->metal; s->rough = v->rough; s->coat = v->coat; s->coat_rough = v->coat_rough;
    if (q->base) s->base = vh_texel(q->base, p->uv[0], p->uv[1], 0);
    if (q->mr) { const TqV r = vh_texel(q->mr, p->uv[0], p->uv[1], 1); s->rough = r.y; s->metal = r.z; }
    if (v->flake > 0 && s->metal > .2f) {      /* lascas: brilho que varia de ponto a ponto, como na tinta de verdade */
        float f1, f2; uint32_t id; tq_cell(tq_mul(p->p, 1800), &f1, &f2, &id); const float a = (float)(id & 255) / 255.f, b = (float)(id >> 8 & 255) / 255.f, r = .16f * v->flake * sqrtf(a), ph = 2 * TQ_PI * b; TqV t, u; tq_basis(s->n, &t, &u); s->n = tq_norm(tq_mad(tq_mad(s->n, t, r * cosf(ph)), u, r * sinf(ph))); s->t = tq_g(0);
    }
    if (v->emit > 0) s->emit = tq_mul(s->base, v->emit);
    if (v->trans > 0) { s->trans = v->trans; s->thin = 1; s->ior = v->two ? 1.03f : 1.5f; }
}
/* caixa de luz no ceu do estudio: direcao (graus, em relacao a camera), tamanho, borda macia */
typedef struct { float az, el, w, h, soft, power; TqV col; } VhBox;
static void vh_sky(TqScene *s, float cam_az) {      /* cam_az: de onde a camera olha; 0 = atras da camera, 90 = a direita dela */
    static const VhBox B[] = {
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
/* dia claro: ceu em degrade, sol atras de nuvem fina, linha de arvores ao longe; e o que entra pelos vidros quando a camera esta dentro do carro */
static void vh_sky_day(TqScene *s) {
    TqEnv *e = &s->env; e->w = 720; e->h = 360; e->c = xalloc((size_t)e->w * e->h, sizeof(TqV)); const TqV sun = tq_norm(tq_v(.62f, .74f, .30f));
    for (int i = 0; i < e->w * e->h; i++) { const TqV d = tq_env_dir(e, (float)(i % e->w) + .5f, (float)(i / e->w) + .5f); TqV c = tq_mix(tq_v(1.02f, 1.06f, 1.12f), tq_v(.34f, .55f, .98f), tq_step(0, .75f, d.y)); const float g = tq_sat(tq_dot(d, sun)); c = tq_mad(c, tq_v(1, .94f, .84f), 26.f * tq_step(.965f, .995f, g) + 1.1f * powf(g, 9)); const float cl = tq_fbm(tq_v(d.x * 3 / (d.y + .25f), 4, d.z * 3 / (d.y + .25f)), 5); c = tq_mix(c, tq_g(1.45f), .55f * tq_step(.02f, .5f, cl) * tq_step(.02f, .2f, d.y));
        const float az = atan2f(d.x, d.z), t = .030f + .028f * tq_fbm(tq_v(cosf(az) * 7, 2, sinf(az) * 7), 5); if (d.y < t) c = tq_mix(tq_v(.16f, .21f, .17f), tq_v(.34f, .40f, .42f), tq_sat(d.y / t)); if (d.y < 0) c = tq_g(.16f); e->c[i] = c; }
    tq_env_done(e);
}
static void vh_road(const TqMat *m, const TqPoint *p, TqSurf *s) { (void)m; const float n = tq_fbm(tq_mul(p->p, 9), 4), x = fabsf(p->p.x + .0f), z = p->p.z - 6 * floorf(p->p.z / 6); s->rough = .85f; s->base = tq_mul(tq_v(.105f, .106f, .110f), 1 + .35f * n); if (fabsf(x - 1.85f) < .06f && (z < 3 || p->p.x < 0)) s->base = tq_g(.72f + .1f * n); if (x > 5.6f) s->base = tq_mul(tq_v(.12f, .17f, .07f), 1 + .6f * n); }
static void vh_floor(const TqMat *m, const TqPoint *p, TqSurf *s) { (void)m; const float n = tq_fbm(tq_mul(p->p, 3), 4); s->rough = .5f; s->coat = .6f; s->coat_rough = .22f + .04f * n; const float d2 = p->p.x * p->p.x + p->p.z * p->p.z; s->base = tq_mul(s->base, (1 + .15f * n) * (.10f + .90f * expf(-d2 / 42))); s->coat *= .35f + .65f * expf(-d2 / 90);      /* a luz morre longe do carro */ }
static void vh_tq(TqMesh *o, const HsSurf *s) {
    tq_mesh_alloc(o, s->nv, s->nt); o->m = xalloc((size_t)s->nt + 1, 2); for (int i = 0; i < s->nv; i++) { o->p[i] = tq_v((float)s->p[i].x, (float)s->p[i].y, (float)s->p[i].z); o->n[i] = tq_v((float)s->n[i].x, (float)s->n[i].y, (float)s->n[i].z); memcpy(o->uv[i], s->uv[i], sizeof *o->uv); } for (int i = 0; i < s->nt; i++) { memcpy(o->t[i], s->t[i], sizeof *o->t); o->m[i] = (uint16_t)s->mat[i]; }
}
typedef struct { double az, el, dist, fov; GV3 at; int w, h, spp; double exposure; int day, open; } VhView;      /* day: rua de dia, para as fotos tiradas de dentro */
static TqTex g_vh_screen;      /* textura das telas do painel (screen.c) */
/* s: peca unica com tudo; mats[VM_N]; as texturas sao da pintura */
static int vh_photo(const TqMesh *mesh, const VhMat *mats, int nmat, const TqTex *base, const TqTex *mr, const VhView *v, double len, const char *out) {
    TqScene S; tq_scene_init(&S); for (int i = 0; i < nmat; i++) { g_vh_shade[i] = (VhShade){&mats[i], mats[i].tex == 2 ? &g_vh_screen : mats[i].tex ? base : NULL, mats[i].tex == 1 ? mr : NULL}; TqMat q = {0}; q.fn = vh_shade; q.ior = 1.5f; q.rough = .5f; q.a[0] = (float)i; tq_scene_mat(&S, &q); }
    tq_scene_mesh(&S, mesh, -1); TqMesh f; if (v->day) { tq_mesh_alloc(&f, 4, 2); for (int i = 0; i < 4; i++) { f.p[i] = tq_v(i & 1 ? 200 : -200, 0, i & 2 ? 200 : -200); f.n[i] = tq_v(0, 1, 0); } const int T[2][3] = {{0, 2, 1}, {1, 2, 3}}; memcpy(f.t, T, sizeof T); TqMat q = {0}; q.fn = vh_road; q.ior = 1.5f; q.rough = .8f; tq_scene_mesh(&S, &f, tq_scene_mat(&S, &q)); tq_mesh_free(&f); vh_sky_day(&S); }
    const double a = v->az * GEO_PI / 180, e = v->el * GEO_PI / 180; if (!v->day) { tq_sweep(&f, 120, 40, 34, 14, 18); TqMat q = {vh_floor, {.075f, .076f, .082f}, {0}, {0}, 0, .5f}; q.ior = 1.5f; { const float ca = (float)cos(a), sa = (float)sin(a); for (int i = 0; i < f.nv; i++) { const TqV p = f.p[i], n = f.n[i]; f.p[i] = tq_v(p.x * ca + p.z * sa, p.y, -p.x * sa + p.z * ca); f.n[i] = tq_v(n.x * ca + n.z * sa, n.y, -n.x * sa + n.z * ca); } } tq_scene_mesh(&S, &f, tq_scene_mat(&S, &q)); tq_mesh_free(&f);
    vh_sky(&S, (float)v->az); } (void)len;
    const TqV at = tq_v((float)v->at.x, (float)v->at.y, (float)v->at.z), eye = tq_add(at, tq_mul(tq_v((float)(sin(a) * cos(e)), (float)sin(e), (float)(cos(a) * cos(e))), (float)v->dist)); const TqCam cam = tq_camera(eye, at, (float)v->fov, v->w, v->h); S.clamp = 4; S.depth = 10; const int ok = tq_render_png(&S, &cam, v->spp, (float)v->exposure, out); tq_scene_free(&S); return ok;
}
