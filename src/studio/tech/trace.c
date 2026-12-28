/* ---------- studio/tech/trace.c: imagem de referencia por caminhos de luz, na CPU ----------
 * Lento e certo: e com isto que a versao da placa e comparada. Lampadas retangulares, esferas de luz, sol e ceu; amostragem multipla (Veach 1995);
 * a luz que vidro e agua concentram vem de um mapa de fotons (Jensen 1996), sem pontos soltos. */
typedef struct { TqV c, u, v, L; float r; int hide; } TqLight;      /* retangulo: centro e meias arestas, ilumina para o lado de u x v; r > 0: esfera de luz */
typedef struct { TqV c, up; float r; int mat; } TqBall;
typedef struct { int w, h; TqV *c; float *cdf, *row, sum, add; TqV mean; } TqEnv;      /* ceu em latitude e longitude; y para cima */
typedef struct { TqV p, d, w; } TqPhoton;
typedef struct { TqPhoton *p; int n, *at; uint32_t mask; float r; } TqPhMap;      /* fotons em ordem de celula; at[c]..at[c + 1] sao os da celula c */
typedef struct TqVol TqVol;
typedef struct {
    TqMesh mesh; TqBvh bvh; TqMat *mat; int nmat; TqBall ball[64]; int nball; TqLight light[16]; int nlight; TqEnv env; TqV sun_d, sun_L; float sun_cos;
    TqV bg; int has_bg;                     /* fundo visto pela camera, no lugar do ceu */
    int photons; float photon_r; TqPhMap ph; float clamp; int depth;
    float pick[18]; int npick;              /* chance acumulada: lampadas, sol, ceu */
    const TqVol *vol; TqV vol_mid;
} TqScene;
typedef struct { TqV eye, R, U, F; float k; int w, h; float lens, focus; } TqCam;      /* k: pixels por unidade a 1 de distancia */
static TqCam tq_camera(TqV eye, TqV at, float fov, int w, int h) { TqCam c = {0}; c.eye = eye; c.F = tq_norm(tq_sub(at, eye)); c.R = tq_norm(tq_cross(c.F, fabsf(c.F.y) > .999f ? tq_v(0, 0, -1) : tq_v(0, 1, 0))); c.U = tq_cross(c.R, c.F); c.k = (float)h * .5f / tanf(fov * TQ_PI / 360); c.w = w; c.h = h; return c; }
static void tq_scene_init(TqScene *s) { memset(s, 0, sizeof *s); s->clamp = 6; s->depth = 12; tq_layer_init(); }
static int tq_scene_mat(TqScene *s, const TqMat *m) { s->mat = tq_grow(s->mat, (size_t)s->nmat + 1, sizeof *s->mat); s->mat[s->nmat] = *m; return s->nmat++; }
static void tq_scene_mesh(TqScene *s, const TqMesh *m, int mat) { tq_mesh_add(&s->mesh, m, mat); }
static void tq_scene_ball(TqScene *s, TqV c, float r, TqV up, int mat) { if (s->nball < 64) s->ball[s->nball++] = (TqBall){c, tq_norm(up), r, mat}; }
/* lampada retangular em c apontada para at */
static void tq_scene_light(TqScene *s, TqV c, TqV at, float w, float h, TqV L, int hide) { const TqV f = tq_norm(tq_sub(at, c)); TqV u, v; if (fabsf(f.y) > .999f) { u = tq_v(1, 0, 0); v = tq_norm(tq_cross(f, u)); } else { u = tq_norm(tq_cross(tq_v(0, 1, 0), f)); v = tq_cross(f, u); } if (s->nlight < 16) s->light[s->nlight++] = (TqLight){c, tq_mul(u, w / 2), tq_mul(v, h / 2), L, 0, hide}; }
static void tq_scene_free(TqScene *s) { tq_mesh_free(&s->mesh); tq_bvh_free(&s->bvh); free(s->mat); free(s->env.c); free(s->env.cdf); free(s->env.row); free(s->ph.p); free(s->ph.at); memset(s, 0, sizeof *s); }

/* ---- ceu ---- */
static TqV tq_env_dir(const TqEnv *e, float x, float y) { const float th = TQ_PI * y / e->h, ph = 2 * TQ_PI * x / e->w; return tq_v(sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph)); }
static TqV tq_env_at(const TqEnv *e, TqV d) {
    if (!e->c) return tq_g(0);
    float x = atan2f(d.z, d.x) / (2 * TQ_PI); if (x < 0) x += 1; x = x * e->w - .5f; const float y = tq_clamp(acosf(tq_clamp(d.y, -1, 1)) / TQ_PI * e->h - .5f, 0, e->h - 1.001f); const int j = (int)y, i = (int)floorf(x); const float u = x - i, v = y - j; const TqV *a = e->c + (size_t)j * e->w; const int i0 = (i + e->w) % e->w, i1 = (i + 1) % e->w;
    return tq_mix(tq_mix(a[i0], a[i1], u), tq_mix(a[e->w + i0], a[e->w + i1], u), v);
}
static float tq_env_pdf(const TqEnv *e, TqV d) { float x = atan2f(d.z, d.x) / (2 * TQ_PI); if (x < 0) x += 1; const int i = (int)(x * e->w) % e->w; int j = (int)(acosf(tq_clamp(d.y, -1, 1)) / TQ_PI * e->h); if (j > e->h - 1) j = e->h - 1; return (tq_lum(e->c[(size_t)j * e->w + i]) + e->add) * e->w * e->h / (2 * TQ_PI * TQ_PI * e->sum); }
static void tq_env_done(TqEnv *e) {      /* tabelas de sorteio pela luz de cada ponto */
    e->row = xalloc((size_t)e->h + 1, 4); e->cdf = xalloc((size_t)(e->w + 1) * e->h, 4); double S = 0, A = 0; TqV m = {0}; for (int j = 0; j < e->h; j++) { const double w = sin(TQ_PI * (j + .5) / e->h); for (int i = 0; i < e->w; i++) { S += w * tq_lum(e->c[(size_t)j * e->w + i]); A += w; m = tq_mad(m, e->c[(size_t)j * e->w + i], (float)w); } }
    e->mean = tq_mul(m, (float)(1 / A)); const double add = 1e-3 * S / A + 1e-12; double t = 0; e->add = (float)add;
    for (int j = 0; j < e->h; j++) { const double w = sin(TQ_PI * (j + .5) / e->h); double r = 0; float *c = e->cdf + (size_t)j * (e->w + 1); for (int i = 0; i < e->w; i++) { r += w * (tq_lum(e->c[(size_t)j * e->w + i]) + add); c[i + 1] = (float)r; } for (int i = 1; i <= e->w; i++) c[i] = r > 0 ? (float)(c[i] / r) : (float)i / e->w; t += r; e->row[j + 1] = (float)t; }
    e->sum = (float)t; for (int j = 1; j <= e->h; j++) e->row[j] = t > 0 ? (float)(e->row[j] / t) : (float)j / e->h;
}
static int tq_cdf(const float *c, int n, float u) { int a = 0, b = n; while (b - a > 1) { const int m = (a + b) / 2; if (c[m] <= u) a = m; else b = m; } return a; }
static TqV tq_env_pick(const TqEnv *e, float a, float b) { const int j = tq_cdf(e->row, e->h, b); const float *c = e->cdf + (size_t)j * (e->w + 1); const int i = tq_cdf(c, e->w, a); return tq_env_dir(e, i + tq_sat((a - c[i]) / fmaxf(c[i + 1] - c[i], 1e-9f)), j + tq_sat((b - e->row[j]) / fmaxf(e->row[j + 1] - e->row[j], 1e-9f))); }
/* luz de estudio: teto claro, chao escuro */
static void tq_env_studio(TqScene *s, TqV top, TqV mid, TqV low) { TqEnv *e = &s->env; e->w = 64; e->h = 32; e->c = xalloc(64 * 32, sizeof(TqV)); for (int i = 0; i < 64 * 32; i++) { const float y = tq_env_dir(e, .5f, (float)(i / 64) + .5f).y; e->c[i] = y > 0 ? tq_mix(mid, top, tq_step(0, 1, y)) : tq_mix(mid, low, tq_step(0, .4f, -y)); } tq_env_done(e); }
/* ceu de dia (Nishita 1993: um espalhamento, ar e poeira, mais uma parcela difusa) e sol. haze 1 = limpo */
static void tq_env_sky(TqScene *s, float elev, float azim, float haze, float power, float sun_deg) {
    const float Rg = 6360e3f, Rt = 6420e3f, Hr = 7994, Hm = 1200, g = .76f; const TqV bR = tq_v(5.8e-6f, 13.5e-6f, 33.1e-6f); const float bM = 6e-6f * haze, el = elev * TQ_PI / 180, az = azim * TQ_PI / 180; const TqV sd = tq_v(cosf(el) * sinf(az), sinf(el), cosf(el) * cosf(az)), O = tq_v(0, Rg + 2, 0); TqEnv *e = &s->env; e->w = 512; e->h = 256; e->c = xalloc(512 * 256, sizeof(TqV)); TqV T0 = {0};
    for (int i = -1; i < e->w * e->h; i++) {
        TqV d = i < 0 ? sd : tq_env_dir(e, (float)(i % e->w) + .5f, (float)(i / e->w) + .5f); if (d.y < .004f) d = tq_norm(tq_v(d.x, .004f, d.z)); const float b = tq_dot(O, d), t1 = -b + sqrtf(b * b - tq_dot(O, O) + Rt * Rt), ds = t1 / 32, mu = tq_dot(d, sd), pR = 3 / (16 * TQ_PI) * (1 + mu * mu), pM = 3 / (8 * TQ_PI) * (1 - g * g) * (1 + mu * mu) / ((2 + g * g) * powf(1 + g * g - 2 * g * mu, 1.5f)); float oR = 0, oM = 0; TqV sR = {0}, sM = {0};
        for (int k = 0; k < 32; k++) { const TqV P = tq_mad(O, d, (k + .5f) * ds); const float h = tq_len(P) - Rg, hr = expf(-h / Hr) * ds, hm = expf(-h / Hm) * ds; oR += hr; oM += hm; const float bb = tq_dot(P, sd), tl = -bb + sqrtf(fmaxf(0, bb * bb - tq_dot(P, P) + Rt * Rt)), dl = tl / 12; float lR = 0, lM = 0; for (int q = 0; q < 12; q++) { const float hl = fmaxf(tq_len(tq_mad(P, sd, (q + .5f) * dl)) - Rg, 0); lR += expf(-hl / Hr) * dl; lM += expf(-hl / Hm) * dl; } const TqV T = tq_vexp(tq_mul(tq_add(tq_mul(bR, oR + lR), tq_g(bM * 1.1f * (oM + lM))), -1)); sR = tq_mad(sR, T, hr); sM = tq_mad(sM, T, hm); }
        const TqV L = tq_mul(tq_add(tq_mul(tq_had(sR, bR), pR + .25f / (4 * TQ_PI) * 1.6f), tq_mul(sM, bM * pM)), 20 * power); if (i < 0) { T0 = tq_vexp(tq_mul(tq_add(tq_mul(bR, oR), tq_g(bM * 1.1f * oM)), -1)); continue; }
        const float y = tq_env_dir(e, 0, (float)(i / e->w) + .5f).y; e->c[i] = y >= 0 ? L : tq_mul(L, tq_lerp(1, .35f, tq_step(0, -.08f, y)));
    }
    tq_env_done(e); s->sun_d = sd; s->sun_cos = cosf(sun_deg * TQ_PI / 180); s->sun_L = tq_mul(T0, 20 * power / (2 * TQ_PI * (1 - s->sun_cos)));      /* a mesma energia, seja qual for o tamanho do disco */
}

/* ---- achar o que o raio toca ---- */
typedef struct { TqPoint p; TqV n, ng; int light; } TqTouch;      /* light: indice + 1 */
static int tq_ball_hit(TqV c, float r, const TqRay *q, float *t) { const TqV o = tq_sub(q->o, c); const float b = tq_dot(o, q->d); const TqV m = tq_mad(o, q->d, -b); const float D = r * r - tq_dot(m, m); if (D < 0) return 0; const float s = sqrtf(D); float x = -b - s; if (x <= q->t0) x = -b + s; if (x <= q->t0 || x >= q->t1) return 0; *t = x; return 1; }
static int tq_rect_hit(const TqLight *l, const TqRay *q, float *t) { const TqV n = tq_cross(l->u, l->v); const float dn = tq_dot(q->d, n); if (fabsf(dn) < 1e-12f) return 0; const float x = tq_dot(tq_sub(l->c, q->o), n) / dn; if (x <= q->t0 || x >= q->t1) return 0; const TqV p = tq_sub(tq_mad(q->o, q->d, x), l->c); if (fabsf(tq_dot(p, l->u)) > tq_dot(l->u, l->u) || fabsf(tq_dot(p, l->v)) > tq_dot(l->v, l->v)) return 0; *t = x; return 1; }
static int tq_shadow(const TqScene *s, TqV o, TqV d, float t) { const TqRay r = {o, d, 0, t}; TqHit h; float x; for (int i = 0; i < s->nball; i++) if (tq_ball_hit(s->ball[i].c, s->ball[i].r, &r, &x)) return 1; return tq_bvh_ray(&s->bvh, &r, &h, 1); }
static int tq_touch(const TqScene *s, TqRay r, int cam, TqTouch *o) {
    TqHit h; int kind = 0, id = 0; float t = 0; if (tq_bvh_ray(&s->bvh, &r, &h, 0)) { kind = 1; r.t1 = h.t; } for (int i = 0; i < s->nball; i++) if (tq_ball_hit(s->ball[i].c, s->ball[i].r, &r, &t)) { r.t1 = t; kind = 2; id = i; }
    for (int i = 0; i < s->nlight; i++) { const TqLight *l = &s->light[i]; if (cam && l->hide) continue; if (l->r > 0 ? tq_ball_hit(l->c, l->r, &r, &t) : tq_rect_hit(l, &r, &t) && tq_dot(r.d, tq_cross(l->u, l->v)) < 0) { r.t1 = t; kind = 3; id = i; } }
    if (!kind) return 0;
    memset(o, 0, sizeof *o); TqPoint *p = &o->p; p->t = r.t1; p->p = tq_mad(r.o, r.d, r.t1); p->d = r.d; p->up = tq_v(0, 0, 1); p->r = 1;
    if (kind == 3) { o->light = id + 1; return 1; }
    if (kind == 2) { const TqBall *b = &s->ball[id]; o->n = o->ng = tq_mul(tq_sub(p->p, b->c), 1 / b->r); p->p = tq_mad(b->c, o->n, b->r); p->mat = b->mat; p->id = -1 - id; p->c = b->c; p->r = b->r; p->up = b->up; p->uv[0] = atan2f(o->n.z, o->n.x) / (2 * TQ_PI) + .5f; p->uv[1] = acosf(tq_clamp(o->n.y, -1, 1)) / TQ_PI; p->dpdu = tq_cross(tq_v(0, 1, 0), o->n); return 1; }
    const TqMesh *m = &s->mesh; const int *q = m->t[h.id]; const float w = 1 - h.u - h.v; const TqV a = m->p[q[0]], b = m->p[q[1]], c = m->p[q[2]]; p->id = h.id; p->u = h.u; p->v = h.v; p->mat = m->m[h.id];
    o->ng = tq_norm(tq_cross(tq_sub(b, a), tq_sub(c, a))); o->n = tq_norm(tq_add(tq_add(tq_mul(m->n[q[0]], w), tq_mul(m->n[q[1]], h.u)), tq_mul(m->n[q[2]], h.v))); if (tq_dot(o->n, o->ng) < 0) o->ng = tq_mul(o->ng, -1);
    p->p = tq_add(tq_add(tq_mul(a, w), tq_mul(b, h.u)), tq_mul(c, h.v)); p->k = w * m->k[q[0]] + h.u * m->k[q[1]] + h.v * m->k[q[2]]; for (int k = 0; k < 2; k++) p->uv[k] = w * m->uv[q[0]][k] + h.u * m->uv[q[1]][k] + h.v * m->uv[q[2]][k];
    const float du1 = m->uv[q[1]][0] - m->uv[q[0]][0], dv1 = m->uv[q[1]][1] - m->uv[q[0]][1], du2 = m->uv[q[2]][0] - m->uv[q[0]][0], dv2 = m->uv[q[2]][1] - m->uv[q[0]][1], det = du1 * dv2 - du2 * dv1; if (fabsf(det) > 1e-14f) p->dpdu = tq_mul(tq_sub(tq_mul(tq_sub(b, a), dv2), tq_mul(tq_sub(c, a), dv1)), 1 / det); return 1;
}
static TqV tq_off(TqV p, TqV ng, TqV d) { const float e = 1e-5f + 4e-7f * tq_vmaxc(tq_v(fabsf(p.x), fabsf(p.y), fabsf(p.z))); return tq_mad(p, ng, tq_dot(d, ng) > 0 ? e : -e); }
static void tq_surface(const TqScene *s, const TqTouch *h, TqSurf *q) { const TqMat *m = &s->mat[h->p.mat]; tq_surf0(m, &h->p, h->n, h->ng, q); if (m->fn) m->fn(m, &h->p, q); }

/* ---- luz direta ---- */
static void tq_light_setup(TqScene *s) {
    float w[18]; int n = 0; const float ew = s->env.c ? TQ_PI * tq_lum(s->env.mean) : 0; TqV lo, hi; tq_mesh_box(&s->mesh, &lo, &hi); (void)lo; for (int i = 0; i < s->nlight; i++) { const TqLight *l = &s->light[i]; const TqV c = s->vol ? s->vol_mid : tq_g(0); const float d = fmaxf(tq_len(tq_sub(l->c, c)), .1f); w[n++] = tq_lum(l->L) * (l->r > 0 ? TQ_PI * l->r * l->r : 4 * tq_len(tq_cross(l->u, l->v))) / (d * d); }
    w[n++] = tq_lum(s->sun_L) * 2 * TQ_PI * (1 - s->sun_cos); w[n++] = ew; float t = 0; for (int i = 0; i < n; i++) t += w[i]; float a = 0; for (int i = 0; i < n; i++) { a += t > 0 ? (w[i] > 0 ? .9f * w[i] / t + .1f / n : 0) : 0; s->pick[i] = a; } for (int i = 0; i < n; i++) s->pick[i] /= a > 0 ? a : 1; s->npick = n;
}
static float tq_pick_p(const TqScene *s, int i) { return s->pick[i] - (i ? s->pick[i - 1] : 0); }
/* sorteia um ponto de luz visto de p: direcao, distancia, radiancia sobre a chance total */
static int tq_light_pick(const TqScene *s, TqV p, TqSmp *S, TqV *d, float *dist, TqV *L, float *pdf) {
    const float r = tq_1d(S); float a, b; tq_2d(S, &a, &b); int i = 0; while (i < s->npick - 1 && r >= s->pick[i]) i++; const float pk = tq_pick_p(s, i); if (pk <= 0) return 0; *dist = TQ_BIG;
    if (i < s->nlight) {
        const TqLight *l = &s->light[i];
        if (l->r > 0) { const TqV c = tq_sub(l->c, p); const float D2 = tq_dot(c, c), s2 = l->r * l->r / D2; if (s2 >= 1) return 0; const float cm = sqrtf(1 - s2), z = 1 - a * (1 - cm), q = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * b; const TqV n = tq_norm(c); TqV t, u; tq_basis(n, &t, &u); *d = tq_wld(tq_v(q * cosf(ph), q * sinf(ph), z), t, u, n); *pdf = pk / (2 * TQ_PI * fmaxf(1 - cm, 1e-7f)); const TqRay ry = {p, *d, 0, TQ_BIG}; if (!tq_ball_hit(l->c, l->r, &ry, dist)) *dist = sqrtf(D2 - l->r * l->r); }
        else { const TqV q = tq_sub(tq_mad(tq_mad(l->c, l->u, 2 * a - 1), l->v, 2 * b - 1), p), n = tq_cross(l->u, l->v); const float D2 = tq_dot(q, q), D = sqrtf(D2), A = tq_len(n), c = -tq_dot(q, n) / (A * D); if (c <= 1e-5f || D2 < 1e-10f) return 0; *d = tq_mul(q, 1 / D); *dist = D; *pdf = pk * D2 / (4 * A * c); }
        *L = l->L; *dist *= .9999f; return 1;
    }
    if (i == s->nlight) { const float z = 1 - a * (1 - s->sun_cos), q = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * b; TqV t, u; tq_basis(s->sun_d, &t, &u); *d = tq_wld(tq_v(q * cosf(ph), q * sinf(ph), z), t, u, s->sun_d); *L = s->sun_L; *pdf = pk / (2 * TQ_PI * (1 - s->sun_cos)); return 1; }
    *d = tq_env_pick(&s->env, a, b); *L = tq_env_at(&s->env, *d); *pdf = pk * tq_env_pdf(&s->env, *d); return *pdf > 1e-9f;
}
static float tq_light_pdf(const TqScene *s, int i, TqV p, TqV d, float t) { const TqLight *l = &s->light[i]; if (l->r > 0) { const TqV c = tq_sub(l->c, p); const float s2 = l->r * l->r / tq_dot(c, c); return s2 >= 1 ? 0 : tq_pick_p(s, i) / (2 * TQ_PI * fmaxf(1 - sqrtf(1 - s2), 1e-7f)); } const TqV n = tq_cross(l->u, l->v); const float A = tq_len(n), c = -tq_dot(d, n) / A; return c > 1e-6f ? tq_pick_p(s, i) * t * t / (4 * A * c) : 0; }
static inline float tq_mis(float a, float b) { a *= a; b *= b; return a + b > 0 ? a / (a + b) : 0; }

/* ---- mapa de fotons: so o que passou por vidro ou agua antes de cair numa superficie opaca ---- */
static uint32_t tq_ph_cell(const TqPhMap *m, int x, int y, int z) { return tq_h3(x, y, z) & m->mask; }
typedef struct { const TqScene *s; TqBall tgt[64]; int nt, per, block; TqPhoton *out; int *cnt; } TqPhJob;
static void tq_ph_shoot(void *c, int job) {
    TqPhJob *J = c; const TqScene *s = J->s; TqPhoton *out = J->out + (size_t)job * J->block; int n = 0;
    for (int k = 0; k < J->per; k++) {
        TqSmp S = {(uint32_t)k, tq_hash((uint32_t)job * 7919u + 13), 0}; const float r = tq_1d(&S); int i = 0; const int nl = s->nlight + 1; const float top = s->pick[nl - 1]; if (top <= 0) break; while (i < nl - 1 && r * top >= s->pick[i]) i++; const float pk = tq_pick_p(s, i) / top; if (pk <= 0) continue;
        int ti = (int)(tq_1d(&S) * J->nt); if (ti >= J->nt) ti = J->nt - 1; const TqBall *g = &J->tgt[ti]; float a, b; tq_2d(&S, &a, &b); TqRay ray = {{0}, {0}, 0, TQ_BIG}; TqV w;
        if (i == s->nlight) { const float z = 1 - a * (1 - s->sun_cos), q = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * b; TqV t, u; tq_basis(s->sun_d, &t, &u); const TqV d = tq_wld(tq_v(q * cosf(ph), q * sinf(ph), z), t, u, s->sun_d); tq_2d(&S, &a, &b); tq_basis(d, &t, &u); const float R = g->r * sqrtf(a), p2 = 2 * TQ_PI * b; ray.o = tq_mad(tq_mad(tq_mad(g->c, t, R * cosf(p2)), u, R * sinf(p2)), d, g->r * 4); ray.d = tq_mul(d, -1); w = tq_mul(s->sun_L, 2 * TQ_PI * (1 - s->sun_cos) * TQ_PI * g->r * g->r); }
        else { const TqLight *l = &s->light[i]; TqV x, n; float A; if (l->r > 0) { const float z = 1 - 2 * a, q = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * b; n = tq_v(q * cosf(ph), q * sinf(ph), z); x = tq_mad(l->c, n, l->r); A = 4 * TQ_PI * l->r * l->r; } else { x = tq_mad(tq_mad(l->c, l->u, 2 * a - 1), l->v, 2 * b - 1); n = tq_cross(l->u, l->v); A = 4 * tq_len(n); n = tq_norm(n); }
            const TqV q = tq_sub(g->c, x); const float s2 = g->r * g->r / tq_dot(q, q); if (s2 >= 1) continue; const float cm = sqrtf(1 - s2); tq_2d(&S, &a, &b); const float z = 1 - a * (1 - cm), e = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * b; TqV t, u; const TqV f = tq_norm(q); tq_basis(f, &t, &u); ray.d = tq_wld(tq_v(e * cosf(ph), e * sinf(ph), z), t, u, f); const float cs = tq_dot(ray.d, n); if (cs <= 0) continue; ray.o = tq_mad(x, n, 1e-5f); w = tq_mul(l->L, A * cs * 2 * TQ_PI * (1 - cm)); }
        w = tq_mul(w, J->nt / pk); int spec = 0; TqV in = {0};
        for (int d = 0; d < 12; d++) {
            TqTouch h; if (!tq_touch(s, ray, 1, &h) || h.light) break; const TqMat *m = &s->mat[h.p.mat]; const int glass = m->fn == tq_m_glass || m->fn == tq_m_water; if (!d && (!glass || (g->mat >= 0 ? h.p.id != -1 - g->mat : h.p.id < 0))) break; if (in.x + in.y + in.z > 0) w = tq_had(w, tq_vexp(tq_mul(in, -h.p.t)));
            if (!glass) { if (spec && n < J->block) out[n++] = (TqPhoton){h.p.p, ray.d, w}; break; }
            TqSurf q; tq_surface(s, &h, &q); TqBsdf f; tq_bsdf(&f, &q, tq_mul(ray.d, -1)); TqV wi; float pdf; int dl; const TqV z = tq_sample(&f, &S, &wi, &pdf, &dl); if (tq_vmaxc(z) <= 0) break; w = tq_had(w, z); spec = 1; if ((tq_dot(wi, h.ng) > 0) == (tq_dot(ray.d, h.ng) > 0)) in = tq_dot(wi, h.ng) < 0 ? q.absorb : tq_g(0); ray = (TqRay){tq_off(h.p.p, h.ng, wi), wi, 0, TQ_BIG};
        }
        if (n >= J->block) break;
    }
    J->cnt[job] = n;
}
static void tq_photons(TqScene *s) {
    TqPhJob J = {0}; J.s = s; if (s->photons <= 0) return;
    for (int i = 0; i < s->nball && J.nt < 60; i++) { const TqMat *m = &s->mat[s->ball[i].mat]; if (m->fn == tq_m_glass || m->fn == tq_m_water) { J.tgt[J.nt] = s->ball[i]; J.tgt[J.nt].r *= 1.0001f; J.tgt[J.nt++].mat = i; } }
    TqV lo = tq_g(1e9f), hi = tq_g(-1e9f); int any = 0; for (int f = 0; f < s->mesh.nt; f++) { const TqMat *m = &s->mat[s->mesh.m[f]]; if (m->fn == tq_m_glass || m->fn == tq_m_water) { any = 1; for (int k = 0; k < 3; k++) { lo = tq_vmin(lo, s->mesh.p[s->mesh.t[f][k]]); hi = tq_vmax(hi, s->mesh.p[s->mesh.t[f][k]]); } } }
    if (any) { J.tgt[J.nt].c = tq_mul(tq_add(lo, hi), .5f); J.tgt[J.nt].r = tq_len(tq_sub(hi, lo)) * .5f; J.tgt[J.nt++].mat = -1; }
    if (!J.nt) { s->photons = 0; return; }
    const int jobs = 64; J.per = s->photons / jobs; J.block = J.per; J.out = xalloc((size_t)jobs * J.block, sizeof(TqPhoton)); J.cnt = xalloc(jobs, 4); tq_par(jobs, tq_ph_shoot, &J); TqPhMap *M = &s->ph; const float k = 1.f / ((float)jobs * J.per); M->r = s->photon_r; M->p = J.out;
    for (int j = 0; j < jobs; j++) for (int i = 0; i < J.cnt[j]; i++) { TqPhoton p = J.out[(size_t)j * J.block + i]; p.w = tq_mul(p.w, k); M->p[M->n++] = p; }
    uint32_t cap = 1024; while (cap < (uint32_t)M->n) cap *= 2; M->mask = cap - 1; M->at = xalloc((size_t)cap + 2, 4); const float iv = .5f / M->r; TqPhoton *o = xalloc((size_t)M->n, sizeof *o); uint32_t *c = xalloc((size_t)M->n, 4);
    for (int i = 0; i < M->n; i++) { c[i] = tq_ph_cell(M, (int)floorf(M->p[i].p.x * iv), (int)floorf(M->p[i].p.y * iv), (int)floorf(M->p[i].p.z * iv)); M->at[c[i] + 2]++; }
    for (uint32_t i = 2; i < cap + 2; i++) M->at[i] += M->at[i - 1];
    for (int i = 0; i < M->n; i++) o[M->at[c[i] + 1]++] = M->p[i];
    free(M->p); free(c); free(J.cnt); M->p = o;
}
static TqV tq_ph_gather(const TqPhMap *m, const TqBsdf *f, TqV p, float u) {      /* celula cheia: olha 1 em cada st, com inicio sorteado e peso st */
    TqV L = {0}; if (!m->n) return L; const float iv = .5f / m->r, r2 = m->r * m->r; const int x = (int)floorf(p.x * iv - .5f), y = (int)floorf(p.y * iv - .5f), z = (int)floorf(p.z * iv - .5f); uint32_t seen[8]; int ns = 0;
    for (int k = 0; k < 8; k++) { const uint32_t c = tq_ph_cell(m, x + (k & 1), y + (k >> 1 & 1), z + (k >> 2)); int dup = 0; for (int j = 0; j < ns; j++) dup |= seen[j] == c; if (dup) continue; seen[ns++] = c;
        const int n = m->at[c + 1] - m->at[c], st = 1 + n / 48; for (int i = m->at[c] + (int)(u * st); i < m->at[c + 1]; i += st) { const TqPhoton *q = &m->p[i]; const TqV d = tq_sub(q->p, p); const float d2 = tq_dot(d, d), h = tq_dot(d, f->s.ng); if (d2 >= r2 || h * h > .1f * r2) continue; const TqV wi = tq_mul(q->d, -1); const float cs = tq_dot(wi, f->s.n); if (cs <= .02f || tq_dot(wi, f->s.ng) <= 0) continue; float pdf; L = tq_add(L, tq_mul(tq_had(tq_eval(f, wi, &pdf), q->w), st * 2 * (1 - d2 / r2) / (TQ_PI * r2 * cs))); } }
    return L;
}

#include "studio/tech/medium.c"      /* luz dentro de fumaca, fogo e nuvem */

/* ---- um caminho ---- */
static TqV tq_path(const TqScene *s, TqRay r, TqSmp S, float *z0) {
    TqV T = tq_g(1), O = {0}; float bp = 0; int spec = 1, glassy = 0, rough_seen = 0; TqV from = r.o, in = {0};      /* in: absorcao do meio em que o raio esta; bp: chance da direcao; glassy: vidro desde o ultimo ponto fosco */
    for (int d = 0; d < s->depth + 400; d++) {
        S.dim = 4 + 8 * (uint32_t)d; TqTouch h; const int hit = tq_touch(s, r, d == 0, &h); if (d == 0) *z0 = hit ? h.p.t : TQ_BIG; const float cl = rough_seen ? s->clamp : 1e9f;
#define TQ_OUT(v) do { TqV q_ = v; const float m_ = tq_vmaxc(q_); if (m_ > cl) q_ = tq_mul(q_, cl / m_); O = tq_add(O, q_); } while (0)
        if (s->vol) { TqV e; const int ev = tq_medium(s, &r, hit ? h.p.t : TQ_BIG, &S, &T, &e, spec, &bp); if (tq_vmaxc(e) > 0) TQ_OUT(e); if (ev < 0) break; if (ev > 0) { if (d == 0) *z0 = tq_len(tq_sub(r.o, from)); from = r.o; spec = 0; glassy = 0; rough_seen = 1; if (d > 24) { const float q = tq_clamp(tq_vmaxc(T), .05f, .98f); if (tq_1d(&S) >= q) break; T = tq_mul(T, 1 / q); } continue; } }
        if (!hit) {
            if (d == 0 && s->has_bg) { O = tq_add(O, tq_had(T, s->bg)); break; }
            if (s->env.c) { const float w = spec || glassy ? 1 : tq_mis(bp, tq_pick_p(s, s->npick - 1) * tq_env_pdf(&s->env, r.d)); TQ_OUT(tq_mul(tq_had(T, tq_env_at(&s->env, r.d)), w)); }
            if (s->sun_cos > 0 && tq_dot(r.d, s->sun_d) >= s->sun_cos) { const float w = spec ? 1 : glassy ? (s->ph.n ? 0.f : 1.f) : tq_mis(bp, tq_pick_p(s, s->nlight) / (2 * TQ_PI * (1 - s->sun_cos))); TQ_OUT(tq_mul(tq_had(T, s->sun_L), w)); }
            break;
        }
        if (h.light) { const float w = spec ? 1 : glassy ? (s->ph.n ? 0.f : 1.f) : tq_mis(bp, tq_light_pdf(s, h.light - 1, from, r.d, h.p.t)); TQ_OUT(tq_mul(tq_had(T, s->light[h.light - 1].L), w)); break; }
        TqSurf q; tq_surface(s, &h, &q); if (in.x + in.y + in.z > 0) T = tq_had(T, tq_vexp(tq_mul(in, -h.p.t))); if (tq_vmaxc(q.emit) > 0) TQ_OUT(tq_had(T, q.emit));
        if (d >= s->depth) break;
        if (rough_seen) { q.rough = q.trans > 0 ? q.rough : fmaxf(q.rough, .35f); q.coat_rough = fmaxf(q.coat_rough, .35f); }      /* reflexo de reflexo: liso demais so daria pontos soltos */
        TqBsdf f; tq_bsdf(&f, &q, tq_mul(r.d, -1)); f.even = spec && d < 2;
        if (q.trans < 1) {
            TqV wi, L; float dist, lp, bpdf; const TqV P = h.p.p; S.dim = 6 + 8 * (uint32_t)d;
            if (s->npick && tq_light_pick(s, P, &S, &wi, &dist, &L, &lp)) { const TqV e = tq_eval(&f, wi, &bpdf); if (tq_vmaxc(e) > 0) { const TqV o = tq_off(P, f.s.ng, wi); if (!tq_shadow(s, o, wi, dist)) { TqV tr = tq_g(1); if (s->vol) tr = tq_g(tq_vol_tr(s->vol, o, wi, dist, &S)); TQ_OUT(tq_mul(tq_had(tq_had(T, tr), tq_had(e, L)), (1 - q.trans) * tq_mis(lp, bpdf) / lp)); } } }
            if (s->vol) { const TqV e = tq_fire_light(s, P, f.s.ng, &f, 0, tq_g(0), &S); if (tq_vmaxc(e) > 0) TQ_OUT(tq_mul(tq_had(T, e), 1 - q.trans)); }
            if (s->ph.n) { TqBsdf g = f; if (q.coat > 0 || q.rough < .35f) { TqSurf r2 = q; r2.rough = fmaxf(q.rough, .35f); r2.coat_rough = fmaxf(q.coat_rough, .35f); tq_bsdf(&g, &r2, tq_mul(r.d, -1)); }      /* foton solto num brilho estreito viraria um ponto branco */
                TQ_OUT(tq_mul(tq_had(T, tq_ph_gather(&s->ph, &g, P, tq_1d(&S))), 1 - q.trans)); }
        }
        S.dim = 9 + 8 * (uint32_t)d; TqV wi; float pdf; int dl; const TqV w = tq_sample(&f, &S, &wi, &pdf, &dl); if (tq_vmaxc(w) <= 0) break; T = tq_had(T, w);
        if (dl) { if (!spec) glassy = 1; if ((tq_dot(wi, h.ng) > 0) == (tq_dot(r.d, h.ng) > 0)) in = tq_dot(wi, h.ng) < 0 ? q.absorb : tq_g(0); } else { bp = pdf; spec = 0; glassy = 0; from = h.p.p; if (q.rough > .15f) rough_seen = 1; }
        if (d > 3) { const float p = tq_clamp(tq_vmaxc(T), .05f, .95f); if (tq_1d(&S) >= p) break; T = tq_mul(T, 1 / p); }
        r = (TqRay){tq_off(h.p.p, h.ng, wi), wi, 0, TQ_BIG};
    }
    return O;
}
typedef struct { const TqScene *s; const TqCam *c; TqImg *m; int spp; int done; double t0; } TqDraw;
static void tq_draw_row(void *v, int y) {
    TqDraw *D = v; const TqCam *c = D->c;
    for (int x = 0; x < c->w; x++) {
        TqV a = {0}; double z = 0; int nz = 0; const uint32_t seed = tq_hash2((uint32_t)x, (uint32_t)y * 65537u);
        for (int i = 0; i < D->spp; i++) {
            TqSmp S = {(uint32_t)i, seed, 0}; float u, v2; tq_2d(&S, &u, &v2); u = u < .5f ? sqrtf(2 * u) - 1 : 1 - sqrtf(2 - 2 * u); v2 = v2 < .5f ? sqrtf(2 * v2) - 1 : 1 - sqrtf(2 - 2 * v2);      /* filtro triangular de 2 pixels */
            TqV d = tq_add(tq_mul(c->F, c->k), tq_add(tq_mul(c->R, x + .5f + u - .5f * c->w), tq_mul(c->U, .5f * c->h - y - .5f - v2))); TqRay r = {c->eye, tq_norm(d), 0, TQ_BIG}; if (c->lens > 0) { float p, q; tq_2d(&S, &p, &q); const TqV at = tq_mad(c->eye, d, c->focus / c->k); const float R = c->lens * sqrtf(p); r.o = tq_mad(tq_mad(c->eye, c->R, R * cosf(2 * TQ_PI * q)), c->U, R * sinf(2 * TQ_PI * q)); r.d = tq_norm(tq_sub(at, r.o)); }
            float t; const TqV L = tq_path(D->s, r, S, &t); if (!(tq_vmaxc(L) < 1e8f)) continue; a = tq_add(a, L); if (t < TQ_BIG) { z += t * tq_dot(r.d, c->F); nz++; }
        }
        const size_t i = (size_t)y * c->w + x; D->m->c[i] = tq_mul(a, 1.f / D->spp); D->m->a[i] = (float)nz / D->spp; D->m->z[i] = nz ? (float)(z / nz) : TQ_BIG;
    }
}
static void tq_scene_ready(TqScene *s) { if (!s->bvh.nd) tq_bvh_make(&s->bvh, &s->mesh); tq_light_setup(s); if (s->photons && !s->ph.p) tq_photons(s); }
static void tq_draw(TqScene *s, const TqCam *c, TqImg *m, int spp) { tq_scene_ready(s); TqDraw D = {s, c, m, spp, 0, 0}; tq_par(c->h, tq_draw_row, &D); }
