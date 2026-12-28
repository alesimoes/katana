/* ---------- studio/phys/world.c: o mundo de corpos rigidos ----------
 * Cada passo acha os contatos uma vez e anda em subpassos curtos: velocidade, restricoes macias com impulso guardado do passo
 * anterior, posicao e uma passada sem a correcao de posicao (que senao viraria energia). O momento angular e integrado direto, entao
 * um corpo livre conserva o dele. A ordem de tudo depende so da ordem de criacao: a mesma cena da sempre os mesmos bits. */
enum { GP_STATIC, GP_MOVED, GP_DYN };                    /* MOVED: segue a velocidade dada (elevador, personagem do jogo) */
enum { GP_BALL, GP_HINGE, GP_FIXED, GP_SLIDER, GP_ROPE, GP_CONE };
typedef struct {
    int type, awake, dead, round; GpX x; GpV v, w; double m, im; GpM il, ii, iw;      /* x.p e o centro de massa; il, ii no corpo, iw no mundo */
    GpV f, tq; double damp, spin_damp, gravity, still; GpV org; int tag; double ext;      /* f, tq valem por um passo; org: origem do usuario */
} GpBody;
typedef struct {
    int type, a, b, collide, broken; GpV la, lb; GpQ fa, fb;      /* ancoras a partir dos centros; o eixo da junta e o X dos quadros */
    int limit; double lo, hi, swing;                     /* angulo (rad) ou curso (m); swing: abertura do cone */
    int motor; double speed, max;                        /* motor de velocidade: torque ou forca maxima */
    int drive; double hertz, zeta; GpQ target; double goal;      /* mola ate um alvo: GpQ em BALL/CONE, goal em HINGE/SLIDER/ROPE */
    double break_f, break_t;                             /* 0 = nao quebra */
    GpV jp, ja, jd; double jl, jh, jm, js, jb, jc, force, torque, avf, avt;      /* force, torque: do passo; avf, avt: media curta, que decide a quebra */
} GpJoint;
typedef struct { int a, b; GpV p, n; double speed, impulse; } GpEvent;      /* formas que comecaram a se tocar */
typedef struct GpWorld GpWorld;
typedef void (*GpHook)(GpWorld *w, void *ctx, double h);
struct GpWorld {
    GpBody *b; int nb, cb; GpShape *s; int ns, cs; GpJoint *j; int nj, cj; GpMans m; GpEvent *ev; int nev, cev;
    GpV gravity; int substeps, sleep; double time; uint64_t steps;
    struct { GpHook fn; void *ctx; int sub; } hook[32]; int nhook;      /* sub: chamado em cada subpasso; senao, no comeco do passo */
    GpKey *key; int ckey; uint64_t *pair; int npair, cpair; int *uf; int cuf; uint64_t *nojoin; int nnojoin, cnojoin, joins_dirty;
};

static int gp_body(GpWorld *w, int type, GpV p, GpQ q) {
    GP_ROOM(w->b, w->nb, w->cb, 1); GpBody *b = &w->b[w->nb]; memset(b, 0, sizeof *b); b->type = type; b->awake = 1; b->x.p = p; b->x.q = gp_qnorm(q); b->gravity = 1; b->tag = -1; return w->nb++;
}
static GpWorld *gp_world(void) { GpWorld *w = gp_zero(sizeof *w); w->gravity = gp_v(0, -GP_G, 0); w->substeps = 4; w->sleep = 1; gp_body(w, GP_STATIC, gp_v(0, 0, 0), gp_q1()); return w; }      /* o corpo 0 e o mundo parado */
static void gp_shape_drop(GpShape *s) { if (s->dead) return; gp_hull_free(s->hull); gp_ground_free(s->ground); s->hull = NULL; s->ground = NULL; s->dead = 1; }
static void gp_world_free(GpWorld *w) { if (!w) return; for (int i = 0; i < w->ns; i++) gp_shape_drop(&w->s[i]); free(w->b); free(w->s); free(w->j); free(w->m.m); free(w->ev); free(w->key); free(w->pair); free(w->uf); free(w->nojoin); free(w); }
static int gp_hook(GpWorld *w, GpHook fn, void *ctx, int sub) { if (w->nhook >= 32) return 0; w->hook[w->nhook].fn = fn; w->hook[w->nhook].ctx = ctx; w->hook[w->nhook++].sub = sub; return 1; }

static GpShape *gp_shape(GpWorld *w, int body, int type, GpX at, double density) {
    GP_ROOM(w->s, w->ns, w->cs, 1); GpShape *s = &w->s[w->ns++]; memset(s, 0, sizeof *s); s->type = type; s->body = body; s->chunk = -1; s->at = at; s->density = density; s->friction = 0.6; s->group = 1; s->mask = 0xFFFFFFFFu; s->rgb = 0xAAAAAA; return s;
}
static GpShape *gp_ball(GpWorld *w, int body, GpV at, double r, double density) { const GpX x = {at, {0, 0, 0, 1}}; GpShape *s = gp_shape(w, body, GP_ROUND, x, density); s->r = r; return s; }
static GpShape *gp_capsule(GpWorld *w, int body, GpV a, GpV b, double r, double density) { const GpV d = gp_sub(b, a); const double l = gp_len(d); GpX x = {gp_mul(gp_add(a, b), 0.5), l > 1e-9 ? gp_qbetween(gp_v(0, 1, 0), gp_mul(d, 1 / l)) : gp_q1()}; GpShape *s = gp_shape(w, body, GP_ROUND, x, density); s->r = r; s->hh = l / 2; return s; }
static GpShape *gp_solid(GpWorld *w, int body, GpX at, GpPoly *p, double density) { GpHull *h = gp_hull_make(p); gp_poly_free(p); if (!h) return NULL; GpShape *s = gp_shape(w, body, GP_HULL, at, density); s->hull = h; return s; }      /* fica com p */
static GpShape *gp_box(GpWorld *w, int body, GpX at, GpV size, double density) { const GpV h = gp_mul(size, 0.5); GpPoly p = gp_poly_box(gp_neg(h), h); return gp_solid(w, body, at, &p, density); }
static GpShape *gp_plane(GpWorld *w, GpV p, GpV n) { const GpX x = {p, gp_qbetween(gp_v(0, 1, 0), gp_norm(n))}; return gp_shape(w, 0, GP_PLANE, x, 0); }
static GpShape *gp_ground(GpWorld *w, GpV p, GpGround *g) { const GpX x = {p, {0, 0, 0, 1}}; GpShape *s = gp_shape(w, 0, g->h ? GP_TERRAIN : GP_MESH, x, 0); s->ground = g; return s; }

static double gp_shape_mass(const GpShape *s, GpV *c, GpM *i) {      /* volume, centro e inercia (densidade 1) no espaco do corpo */
    GpM t; memset(&t, 0, sizeof t); double v = 0; GpV m = {0, 0, 0};
    if (s->type == GP_HULL) { const GpPoly p = {s->hull->v, s->hull->nv, 0, s->hull->fs, s->hull->nf, 0, s->hull->fi, 0, 0, NULL, 0}; v = gp_poly_mass(&p, &m, &t); }
    else if (s->type == GP_ROUND || s->type == GP_OUTSIDE) { const double r = s->r, h = 2 * s->hh, vs = 4.0 / 3 * GP_PI * r * r * r, vc = GP_PI * r * r * h; v = vs + vc;
        t.m[4] = vc * r * r / 2 + vs * 0.4 * r * r; t.m[0] = t.m[8] = vc * (r * r / 4 + h * h / 12) + vs * (0.4 * r * r + h * h / 4 + 3 * h * r / 8); }
    *c = gp_xp(s->at, m); *i = gp_rotate_tensor(s->at.q, &t); return v;
}
static void gp_refresh(GpBody *b) { b->iw = b->round ? b->ii : gp_rotate_tensor(b->x.q, &b->ii); }
/* massa, centro e inercia a partir das formas; chame depois de por as formas. mass > 0 troca a massa mantendo a distribuicao */
static void gp_ready(GpWorld *w, int id, double mass) {
    GpBody *b = &w->b[id]; double m = 0; GpV c = {0, 0, 0}; GpM I; memset(&I, 0, sizeof I); GpV sc; GpM si;
    if (b->type == GP_DYN) for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || s->body != id) continue; const double k = gp_shape_mass(s, &sc, &si) * s->density; m += k; c = gp_mad(c, sc, k); }
    if (m > 0) {
        c = gp_mul(c, 1 / m);
        for (int i = 0; i < w->ns; i++) { GpShape *s = &w->s[i]; if (s->dead || s->body != id) continue; const double v = gp_shape_mass(s, &sc, &si) * s->density, d = s->density; const GpV r = gp_sub(sc, c); const double rr = gp_dot(r, r);
            for (int k = 0; k < 9; k++) I.m[k] += si.m[k] * d + v * ((k % 4 == 0 ? rr : 0) - gp_at(r, k / 3) * gp_at(r, k % 3)); s->at.p = gp_sub(s->at.p, c); }
        const double k = mass > 0 ? mass / m : 1; for (int i = 0; i < 9; i++) I.m[i] *= k;
        b->m = m * k; b->im = 1 / b->m; b->il = I; b->ii = gp_minv(&I); b->x.p = gp_xp(b->x, c); b->org = gp_sub(b->org, c);
        const double e = 1e-9 * (I.m[0] + I.m[4] + I.m[8]); b->round = fabs(I.m[0] - I.m[4]) < e && fabs(I.m[4] - I.m[8]) < e && fabs(I.m[1]) + fabs(I.m[2]) + fabs(I.m[5]) < e; if (b->round) { b->ii.m[1] = b->ii.m[2] = b->ii.m[3] = b->ii.m[5] = b->ii.m[6] = b->ii.m[7] = 0; }
    }
    b->ext = 0; for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || s->body != id || s->type == GP_PLANE) continue; GpV lo, hi; gp_box_of(s, s->at, &lo, &hi); b->ext = gp_max(b->ext, gp_len(gp_vmax(gp_vmax(lo, gp_neg(lo)), gp_vmax(hi, gp_neg(hi))))); }
    gp_refresh(b);
}
static GpV gp_origin(const GpBody *b) { return gp_xp(b->x, b->org); }
static void gp_wake(GpWorld *w, int id) { GpBody *b = &w->b[id]; b->awake = 1; b->still = 0; }
static void gp_push(GpBody *b, GpV p, GpV j) { b->v = gp_mad(b->v, j, b->im); if (b->im > 0) b->w = gp_add(b->w, gp_mv(&b->iw, gp_cross(gp_sub(p, b->x.p), j))); }      /* impulso j no ponto p */
static GpV gp_vel(const GpBody *b, GpV p) { return gp_add(b->v, gp_cross(b->w, gp_sub(p, b->x.p))); }
static void gp_remove(GpWorld *w, int id) {
    for (int i = 0; i < w->m.n; i++) { const GpMan *m = &w->m.m[i]; if (w->s[m->a].body == id) gp_wake(w, w->s[m->b].body); if (w->s[m->b].body == id) gp_wake(w, w->s[m->a].body); }
    for (int i = 0; i < w->ns; i++) if (w->s[i].body == id) gp_shape_drop(&w->s[i]);
    for (int i = 0; i < w->nj; i++) if (!w->j[i].broken && (w->j[i].a == id || w->j[i].b == id)) { w->j[i].broken = 1; gp_wake(w, w->j[i].a); gp_wake(w, w->j[i].b); }
    w->b[id].dead = 1; w->b[id].im = 0; w->joins_dirty = 1;
}
static double gp_mix_volume(const GpWorld *w, int id) { double v = 0; GpV c; GpM i; for (int k = 0; k < w->ns; k++) if (!w->s[k].dead && w->s[k].body == id) v += gp_shape_mass(&w->s[k], &c, &i); return v; }
static int gp_ray(const GpWorld *w, GpV o, GpV d, double tmax, int skip, uint32_t mask, GpHit *h) {
    int hit = 0; h->t = tmax; for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || s->body == skip || !(s->group & mask)) continue; const GpX x = gp_xmul(w->b[s->body].x, s->at);
        if (s->type != GP_PLANE && s->type != GP_TERRAIN) { GpV lo, hi; gp_box_of(s, x, &lo, &hi); const GpV c = gp_sub(gp_mul(gp_add(lo, hi), 0.5), o), e = gp_mul(gp_sub(hi, lo), 0.5); const double k = gp_clamp(gp_dot(c, d), 0, h->t); const GpV q = gp_sub(c, gp_mul(d, k)); if (gp_dot(q, q) > gp_dot(e, e) * (1 + 1e-9)) continue; }
        double t; GpV n; if (gp_ray_shape(s, x, o, d, h->t, &t, &n)) { h->t = t; h->n = n; h->shape = i; h->body = s->body; hit = 1; } }
    if (hit) h->p = gp_mad(o, d, h->t); return hit;
}
/* junta entre a e b no ponto p com eixo ax (mundo), na pose atual */
static GpJoint *gp_joint(GpWorld *w, int type, int a, int b, GpV p, GpV ax) {
    GP_ROOM(w->j, w->nj, w->cj, 1); GpJoint *j = &w->j[w->nj++]; memset(j, 0, sizeof *j); const GpBody *A = &w->b[a], *B = &w->b[b]; const GpQ f = gp_qx(ax);
    j->type = type; j->a = a; j->b = b; j->la = gp_xinv(A->x, p); j->lb = gp_xinv(B->x, p); j->fa = gp_qmul(gp_qconj(A->x.q), f); j->fb = gp_qmul(gp_qconj(B->x.q), f); j->target = gp_q1(); j->zeta = 1; w->joins_dirty = 1; return j;
}
static GpJoint *gp_rope(GpWorld *w, int a, GpV pa, int b, GpV pb, double lo, double hi) { GpJoint *j = gp_joint(w, GP_ROPE, a, b, pa, gp_v(1, 0, 0)); j->lb = gp_xinv(w->b[b].x, pb); j->limit = 1; j->lo = lo; j->hi = hi; j->collide = 1; return j; }

/* ---- restricoes ---- */
typedef struct { double rate, mass, imp; } GpSoft;       /* mola implicita: puxa a uma taxa, com parte da massa e perda de impulso */
static GpSoft gp_soft(double hertz, double zeta, double h) { if (!(hertz > 0)) { GpSoft s = {0, 1, 0}; return s; } const double o = 2 * GP_PI * hertz, a = 2 * zeta + h * o, b = h * o * a, c = 1 / (1 + b); GpSoft s = {o / a, b * c, c}; return s; }
typedef struct { GpBody *a, *b; double h; int phase; GpSoft soft; } GpSolve;      /* phase 0: impulso guardado; 1: com correcao; 2: sem */

/* uma linha: Cdot = n.(vb - va) + jb.wb - ja.wa; erro C; impulso entre lo e hi */
static void gp_row(const GpSolve *s, GpV n, GpV ja, GpV jb, double C, GpSoft k, double *imp, double lo, double hi) {
    GpBody *a = s->a, *b = s->b; const GpV ia = gp_mv(&a->iw, ja), ib = gp_mv(&b->iw, jb); double d;
    if (s->phase == 0) d = *imp;
    else { const double nn = gp_dot(n, n), e = nn * (a->im + b->im) + gp_dot(ja, ia) + gp_dot(jb, ib); if (!(e > 1e-300)) return;
        const double cd = gp_dot(n, gp_sub(b->v, a->v)) + gp_dot(jb, b->w) - gp_dot(ja, a->w); d = -(cd + k.rate * C) * k.mass / e - k.imp * *imp; const double o = *imp; *imp = gp_clamp(o + d, lo, hi); d = *imp - o; }
    a->v = gp_mad(a->v, n, -d * a->im); b->v = gp_mad(b->v, n, d * b->im); a->w = gp_mad(a->w, ia, -d); b->w = gp_mad(b->w, ib, d);
}
/* limite: C e quanto falta (>= 0 livre); o impulso so empurra no sentido de aumentar C */
static void gp_limit(const GpSolve *s, GpV n, GpV ja, GpV jb, double C, double *imp) {
    GpSoft k = {0, 1, 0}; if (C > 0) k.rate = 1 / s->h; else if (s->phase == 1) k = s->soft;
    gp_row(s, n, ja, jb, C, k, imp, 0, 1e300);
}
static void gp_point3(const GpSolve *s, GpV ra, GpV rb, GpV C, GpV *imp) {
    GpBody *a = s->a, *b = s->b; GpV d = *imp;
    if (s->phase) { GpM K; for (int i = 0; i < 3; i++) { const GpV e = gp_v(i == 0, i == 1, i == 2), k = gp_add(gp_mul(e, a->im + b->im), gp_add(gp_cross(gp_mv(&a->iw, gp_cross(ra, e)), ra), gp_cross(gp_mv(&b->iw, gp_cross(rb, e)), rb))); K.m[i] = k.x; K.m[3 + i] = k.y; K.m[6 + i] = k.z; }
        const GpM inv = gp_minv(&K); const GpSoft k = s->phase == 1 ? s->soft : (GpSoft){0, 1, 0}; const GpV cd = gp_sub(gp_add(b->v, gp_cross(b->w, rb)), gp_add(a->v, gp_cross(a->w, ra)));
        d = gp_sub(gp_mul(gp_mv(&inv, gp_mad(cd, C, k.rate)), -k.mass), gp_mul(*imp, k.imp)); *imp = gp_add(*imp, d); }
    a->v = gp_mad(a->v, d, -a->im); a->w = gp_sub(a->w, gp_mv(&a->iw, gp_cross(ra, d))); b->v = gp_mad(b->v, d, b->im); b->w = gp_add(b->w, gp_mv(&b->iw, gp_cross(rb, d)));
}
static void gp_angle3(const GpSolve *s, GpV C, GpSoft k, GpV *imp, double max) {
    GpBody *a = s->a, *b = s->b; GpV d = *imp;
    if (s->phase) { GpM K; for (int i = 0; i < 9; i++) K.m[i] = a->iw.m[i] + b->iw.m[i]; const GpM inv = gp_minv(&K); const GpV o = *imp; GpV n = gp_add(o, gp_sub(gp_mul(gp_mv(&inv, gp_mad(gp_sub(b->w, a->w), C, k.rate)), -k.mass), gp_mul(o, k.imp))); const double l = gp_len(n); if (l > max) n = gp_mul(n, max / l); *imp = n; d = gp_sub(n, o); }
    a->w = gp_sub(a->w, gp_mv(&a->iw, d)); b->w = gp_add(b->w, gp_mv(&b->iw, d));
}
static double gp_wrap(double a) { return a > GP_PI ? a - 2 * GP_PI : a < -GP_PI ? a + 2 * GP_PI : a; }
static double gp_joint_angle(const GpWorld *w, const GpJoint *j) {      /* dobradica: angulo; trilho: curso; corda: comprimento; cone: torcao */
    const GpBody *a = &w->b[j->a], *b = &w->b[j->b]; const GpQ fa = gp_qmul(a->x.q, j->fa); const GpV d = gp_sub(gp_xp(b->x, j->lb), gp_xp(a->x, j->la));
    if (j->type == GP_SLIDER) return gp_dot(d, gp_rot(fa, gp_v(1, 0, 0)));
    if (j->type == GP_ROPE) return gp_len(d);
    const GpQ r = gp_qmul(gp_qconj(fa), gp_qmul(b->x.q, j->fb)); return gp_wrap(2 * gp_atan2(r.x, r.w));
}
static double gp_joint_swing(const GpWorld *w, const GpJoint *j) { const GpV x = gp_v(1, 0, 0); return gp_acos(gp_dot(gp_rot(gp_qmul(w->b[j->a].x.q, j->fa), x), gp_rot(gp_qmul(w->b[j->b].x.q, j->fb), x))); }
static void gp_joint_solve(GpWorld *w, GpJoint *j, double h, int phase) {
    GpSolve s = {&w->b[j->a], &w->b[j->b], h, phase, gp_soft(gp_min(120, 0.25 / h), 2, h)}; GpBody *a = s.a, *b = s.b; const GpV ra = gp_rot(a->x.q, j->la), rb = gp_rot(b->x.q, j->lb), d = gp_sub(gp_add(b->x.p, rb), gp_add(a->x.p, ra)), z = {0, 0, 0};
    const GpQ fa = gp_qmul(a->x.q, j->fa), fb = gp_qmul(b->x.q, j->fb); const GpV xa = gp_rot(fa, gp_v(1, 0, 0)), xb = gp_rot(fb, gp_v(1, 0, 0)); const GpSoft hard = {0, 1, 0}, fix = phase == 1 ? s.soft : hard;
    if (j->type == GP_ROPE) {
        const double l = gp_len(d); const GpV n = l > 1e-9 ? gp_mul(d, 1 / l) : gp_v(0, 1, 0), ja = gp_cross(ra, n), jb = gp_cross(rb, n);
        if (j->drive) { const GpSoft k = gp_soft(j->hertz, j->zeta, h); gp_row(&s, n, ja, jb, l - j->goal, k, &j->jm, -j->max * h, j->max * h); }
        if (j->limit && j->hi - j->lo < 1e-9) gp_row(&s, n, ja, jb, l - j->hi, fix, &j->jl, -1e300, 1e300);
        else if (j->limit) { gp_limit(&s, n, ja, jb, l - j->lo, &j->jl); gp_limit(&s, gp_neg(n), gp_neg(ja), gp_neg(jb), j->hi - l, &j->jh); }
        j->force = fabs(j->jl - j->jh + j->jm) / h; return;
    }
    const double at = j->limit || j->motor || j->drive ? gp_joint_angle(w, j) : 0;
    if (j->type == GP_SLIDER) {
        const GpV y = gp_rot(fa, gp_v(0, 1, 0)), q = gp_rot(fa, gp_v(0, 0, 1)), rd = gp_add(ra, d), ja = gp_cross(rd, xa), jb = gp_cross(rb, xa);
        if (j->motor) { GpSoft k = {1, 1, 0}; gp_row(&s, xa, ja, jb, -j->speed, k, &j->jm, -j->max * h, j->max * h); }
        else if (j->drive) gp_row(&s, xa, ja, jb, at - j->goal, gp_soft(j->hertz, j->zeta, h), &j->jm, -j->max * h, j->max * h);
        if (j->limit) { gp_limit(&s, xa, ja, jb, at - j->lo, &j->jl); gp_limit(&s, gp_neg(xa), gp_neg(ja), gp_neg(jb), j->hi - at, &j->jh); }
        GpQ e = gp_qmul(fb, gp_qconj(fa)); if (e.w < 0) { e.x = -e.x; e.y = -e.y; e.z = -e.z; } gp_angle3(&s, gp_v(2 * e.x, 2 * e.y, 2 * e.z), fix, &j->ja, 1e300);
        gp_row(&s, y, gp_cross(rd, y), gp_cross(rb, y), gp_dot(d, y), fix, &j->jb, -1e300, 1e300); gp_row(&s, q, gp_cross(rd, q), gp_cross(rb, q), gp_dot(d, q), fix, &j->jc, -1e300, 1e300);
        j->force = sqrt(j->jb * j->jb + j->jc * j->jc + (j->jm + j->jl - j->jh) * (j->jm + j->jl - j->jh)) / h; j->torque = gp_len(j->ja) / h; return;
    }
    if (j->type == GP_HINGE) {
        if (j->motor) { GpSoft k = {1, 1, 0}; gp_row(&s, z, xa, xa, -j->speed, k, &j->jm, -j->max * h, j->max * h); }
        else if (j->drive) gp_row(&s, z, xa, xa, gp_wrap(at - j->goal), gp_soft(j->hertz, j->zeta, h), &j->jm, -j->max * h, j->max * h);
        if (j->limit) { gp_limit(&s, z, xa, xa, at - j->lo, &j->jl); gp_limit(&s, z, gp_neg(xa), gp_neg(xa), j->hi - at, &j->jh); }
        const GpV y = gp_rot(fa, gp_v(0, 1, 0)), q = gp_rot(fa, gp_v(0, 0, 1)), e = gp_cross(xa, xb); gp_row(&s, z, y, y, gp_dot(e, y), fix, &j->jb, -1e300, 1e300); gp_row(&s, z, q, q, gp_dot(e, q), fix, &j->jc, -1e300, 1e300);
        j->torque = sqrt(j->jb * j->jb + j->jc * j->jc) / h;
    } else if (j->type == GP_FIXED) { GpQ e = gp_qmul(fb, gp_qconj(fa)); if (e.w < 0) { e.x = -e.x; e.y = -e.y; e.z = -e.z; } gp_angle3(&s, gp_v(2 * e.x, 2 * e.y, 2 * e.z), fix, &j->ja, 1e300); j->torque = gp_len(j->ja) / h; }
    else {
        if (j->drive) { GpQ e = gp_qmul(fb, gp_qconj(gp_qmul(fa, j->target))); if (e.w < 0) { e.x = -e.x; e.y = -e.y; e.z = -e.z; } gp_angle3(&s, gp_v(2 * e.x, 2 * e.y, 2 * e.z), gp_soft(j->hertz, j->zeta, h), &j->jd, j->max * h); }
        if (j->limit) { gp_limit(&s, z, xb, xb, at - j->lo, &j->jl); gp_limit(&s, z, gp_neg(xb), gp_neg(xb), j->hi - at, &j->jh); }
        if (j->type == GP_CONE) { const GpV c = gp_cross(xa, xb); const double l = gp_len(c); if (l > 1e-6) { const GpV k = gp_mul(c, -1 / l); gp_limit(&s, z, k, k, j->swing - gp_atan2(l, gp_dot(xa, xb)), &j->js); } else if (phase) j->js = 0; }
    }
    gp_point3(&s, ra, rb, d, &j->jp); j->force = gp_len(j->jp) / h;
}
static void gp_man_solve(GpWorld *w, GpMan *m, double h, int phase, int back) {      /* back: pontos na ordem inversa, para a ordem nao entortar a pilha sempre para o mesmo lado */
    const GpShape *sa = &w->s[m->a], *sb = &w->s[m->b]; GpBody *a = &w->b[sa->body], *b = &w->b[sb->body]; const GpV n = m->n; const double im = a->im + b->im, mu = sqrt(sa->friction * sb->friction), roll = gp_max(sa->roll, sb->roll); double load = 0;
    const GpSoft soft = gp_soft(gp_min(60, 0.125 / h) * (a->im > 0 && b->im > 0 ? 1 : 2), 10, h);
    for (int i = 0; i < m->np; i++) {      /* atrito primeiro, no cone de Coulomb: a passada termina sem penetracao. O peso e o do subpasso anterior ou o desta passada, o que for maior */
        GpPoint *p = &m->p[back ? m->np - 1 - i : i]; const GpV ra = gp_add(gp_rot(a->x.q, p->la), p->oa), rb = gp_add(gp_rot(b->x.q, p->lb), p->ob); GpV d;
        if (phase == 0) { d = gp_mad(p->jt, n, p->jn); p->load = p->jn; load += p->jn; }
        else { const GpV v = gp_sub(gp_add(b->v, gp_cross(b->w, rb)), gp_add(a->v, gp_cross(a->w, ra))); GpV t = gp_mad(v, n, -gp_dot(v, n)); const double l = gp_len(t); const double nn = gp_max(p->load, p->jn), top = mu * nn; load += nn; GpV o = p->jt, k = o;
            if (l > 1e-12) { t = gp_mul(t, 1 / l); const GpV ca = gp_cross(ra, t), cb = gp_cross(rb, t); k = gp_mad(o, t, -l / (im + gp_dot(ca, gp_mv(&a->iw, ca)) + gp_dot(cb, gp_mv(&b->iw, cb)))); }
            const double q = gp_len(k); if (q > top) k = gp_mul(k, q > 0 ? top / q : 0); p->jt = k; d = gp_sub(k, o); }
        a->v = gp_mad(a->v, d, -a->im); a->w = gp_sub(a->w, gp_mv(&a->iw, gp_cross(ra, d))); b->v = gp_mad(b->v, d, b->im); b->w = gp_add(b->w, gp_mv(&b->iw, gp_cross(rb, d)));
    }
    if (roll > 0) { const GpSolve s = {a, b, h, phase, {0, 1, 0}}; gp_angle3(&s, gp_v(0, 0, 0), s.soft, &m->jr, roll * load); }
    for (int i = 0; i < m->np && phase; i++) {
        GpPoint *p = &m->p[back ? m->np - 1 - i : i]; const GpV ra = gp_add(gp_rot(a->x.q, p->la), p->oa), rb = gp_add(gp_rot(b->x.q, p->lb), p->ob), ca = gp_cross(ra, n), cb = gp_cross(rb, n), ia = gp_mv(&a->iw, ca), ib = gp_mv(&b->iw, cb);
        const double c = gp_dot(gp_sub(gp_add(b->x.p, rb), gp_add(a->x.p, ra)), n) + p->sep, vn = gp_dot(gp_sub(b->v, a->v), n) + gp_dot(b->w, cb) - gp_dot(a->w, ca); double bias = 0, ms = 1, is = 0;
        if (c > 0) bias = c / h; else if (phase == 1) { bias = gp_max(soft.rate * gp_min(0, c + 0.0005), -3); ms = soft.mass; is = soft.imp; }
        const double nj = gp_max(0, p->jn - ms * (vn + bias) / (im + gp_dot(ca, ia) + gp_dot(cb, ib)) - is * p->jn), d = nj - p->jn; p->jn = nj;
        a->v = gp_mad(a->v, n, -d * a->im); a->w = gp_mad(a->w, ia, -d); b->v = gp_mad(b->v, n, d * b->im); b->w = gp_mad(b->w, ib, d);
    }
}
/* ---- passo ---- */
static int gp_u64_cmp(const void *a, const void *b) { const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return (x > y) - (x < y); }
static uint64_t gp_pack(int a, int b) { return a < b ? (uint64_t)(uint32_t)a << 32 | (uint32_t)b : (uint64_t)(uint32_t)b << 32 | (uint32_t)a; }
static int gp_find(int *u, int i) { while (u[i] != i) { u[i] = u[u[i]]; i = u[i]; } return i; }
static int gp_moves(const GpBody *b) { return b->type == GP_DYN ? b->awake : b->type == GP_MOVED && gp_dot(b->v, b->v) + gp_dot(b->w, b->w) > 0; }
static void gp_pairs(GpWorld *w, double dt) {
    GpV mean = {0, 0, 0}, sq = {0, 0, 0}; int n = 0; if (w->ckey < w->ns) { w->ckey = w->ns * 3 / 2 + 8; w->key = gp_grow(w->key, sizeof(GpKey) * (size_t)w->ckey); }
    for (int i = 0; i < w->ns; i++) { GpShape *s = &w->s[i]; if (s->dead) continue; const GpBody *b = &w->b[s->body]; w->key[n++].i = i;
        gp_box_of(s, gp_xmul(b->x, s->at), &s->lo, &s->hi); if (s->type == GP_PLANE) continue;
        const double e = 0.02 + (gp_len(b->v) + gp_len(b->w) * b->ext) * dt; const GpV k = gp_v(e, e, e); s->lo = gp_sub(s->lo, k); s->hi = gp_add(s->hi, k);
        if (b->type == GP_DYN) { const GpV c = gp_mul(gp_add(s->lo, s->hi), 0.5); mean = gp_add(mean, c); sq = gp_add(sq, gp_v(c.x * c.x, c.y * c.y, c.z * c.z)); } }
    const double k = n ? 1.0 / n : 0; const GpV var = gp_v(sq.x * k - mean.x * mean.x * k * k, sq.y * k - mean.y * mean.y * k * k, sq.z * k - mean.z * mean.z * k * k); const int ax = var.x >= var.y && var.x >= var.z ? 0 : var.y >= var.z ? 1 : 2;
    for (int i = 0; i < n; i++) w->key[i].k = gp_at(w->s[w->key[i].i].lo, ax);
    qsort(w->key, (size_t)n, sizeof(GpKey), gp_key_cmp);
    if (w->joins_dirty) { w->joins_dirty = 0; w->nnojoin = 0; for (int i = 0; i < w->nj; i++) if (!w->j[i].broken && !w->j[i].collide) { GP_ROOM(w->nojoin, w->nnojoin, w->cnojoin, 1); w->nojoin[w->nnojoin++] = gp_pack(w->j[i].a, w->j[i].b); } qsort(w->nojoin, (size_t)w->nnojoin, 8, gp_u64_cmp); }
    w->npair = 0;
    for (int i = 0; i < n; i++) { const int ia = w->key[i].i; const GpShape *a = &w->s[ia]; const GpBody *ba = &w->b[a->body]; const double top = gp_at(a->hi, ax);
        for (int j = i + 1; j < n && w->key[j].k <= top; j++) { const int ib = w->key[j].i; const GpShape *b = &w->s[ib]; const GpBody *bb = &w->b[b->body];
            if (a->body == b->body || (ba->type != GP_DYN && bb->type != GP_DYN) || a->lo.x > b->hi.x || b->lo.x > a->hi.x || a->lo.y > b->hi.y || b->lo.y > a->hi.y || a->lo.z > b->hi.z || b->lo.z > a->hi.z || !(a->group & b->mask) || !(b->group & a->mask)) continue;
            if (w->nnojoin) { const uint64_t q = gp_pack(a->body, b->body); if (bsearch(&q, w->nojoin, (size_t)w->nnojoin, 8, gp_u64_cmp)) continue; }
            GP_ROOM(w->pair, w->npair, w->cpair, 1); w->pair[w->npair++] = gp_pack(ia, ib); } }
    qsort(w->pair, (size_t)w->npair, 8, gp_u64_cmp);
}
static void gp_contacts(GpWorld *w, double dt) {
    gp_pairs(w, dt); GpMans old = w->m, out = {0}; w->nev = 0; int o = 0;
    for (int i = 0; i < w->npair; i++) {
        const int ia = (int)(w->pair[i] >> 32), ib = (int)(uint32_t)w->pair[i]; GpShape *a = &w->s[ia], *b = &w->s[ib]; GpBody *A = &w->b[a->body], *B = &w->b[b->body];
        while (o < old.n && gp_pack(old.m[o].a, old.m[o].b) < w->pair[i]) o++;
        int oe = o; while (oe < old.n && old.m[oe].a == ia && old.m[oe].b == ib) oe++;
        if (!gp_moves(A) && !gp_moves(B)) { for (int k = o; k < oe; k++) { GP_ROOM(out.m, out.n, out.c, 1); out.m[out.n] = old.m[k]; for (int r = 0; r < out.m[out.n].np; r++) out.m[out.n].p[r].sum = 0; out.n++; } continue; }
        const int from = out.n; const double margin = 0.02 + (gp_len(gp_sub(A->v, B->v)) + (A->type ? gp_len(A->w) * A->ext : 0) + (B->type ? gp_len(B->w) * B->ext : 0)) * dt; gp_collide(a, gp_xmul(A->x, a->at), b, gp_xmul(B->x, b->at), margin, &out);
        int touch = 0, was = 0; double speed = 0; for (int r = o; r < oe; r++) was |= old.m[r].touch; GpV at = {0, 0, 0}, an = {0, 1, 0};
        for (int k = from; k < out.n; k++) { GpMan *m = &out.m[k]; m->a = ia; m->b = ib; GpMan *q = NULL; double like = 0.9; for (int r = o; r < oe; r++) { const double c = gp_dot(old.m[r].n, m->n); if (c > like + 1e-9) { like = c; q = &old.m[r]; } } if (q) m->jr = q->jr;
            for (int r = 0; r < m->np; r++) { GpPoint *p = &m->p[r]; p->oa = a->type == GP_ROUND ? gp_mul(m->n, a->r) : gp_v(0, 0, 0); p->ob = b->type == GP_ROUND ? gp_mul(m->n, -b->r) : gp_v(0, 0, 0);      /* numa esfera que rola o ponto de contato fica embaixo, nao gira junto */
                p->la = gp_unrot(A->x.q, gp_sub(gp_sub(p->p, p->oa), A->x.p)); p->lb = gp_unrot(B->x.q, gp_sub(gp_sub(p->p, p->ob), B->x.p)); const GpV v = gp_sub(gp_vel(B, p->p), gp_vel(A, p->p)); p->vn = gp_dot(v, m->n);
                if (p->vn < speed) { speed = p->vn; at = p->p; an = m->n; }
                if (p->sep + p->vn * dt < 0.005) touch = 1;
                }
            /* impulso do passo anterior: mesma origem ou, no chao de triangulos, o mesmo canto do corpo */
            int got[4] = {0}; for (int pass = 0; pass < 2 && q; pass++) for (int r = 0; r < m->np; r++) { if (got[r]) continue; GpPoint *p = &m->p[r]; for (int u = 0; u < q->np; u++) { GpPoint *z = &q->p[u]; if (z->sum < 0) continue; const GpV e = gp_sub(z->la, p->la), f = gp_sub(z->lb, p->lb); if (pass ? gp_min(gp_dot(e, e), gp_dot(f, f)) < 4e-4 : z->id == p->id) { p->jn = z->jn; p->jt = gp_mad(z->jt, m->n, -gp_dot(z->jt, m->n)); z->sum = -1; got[r] = 1; break; } } } }
        for (int k = from; k < out.n; k++) out.m[k].touch = touch;
        if (touch && !was && speed < -0.2) { GP_ROOM(w->ev, w->nev, w->cev, 1); GpEvent e = {ia, ib, at, an, -speed, 0}; w->ev[w->nev++] = e; }
    }
    free(old.m); w->m = out;
}
static void gp_islands(GpWorld *w) {
    if (w->cuf < w->nb) { w->cuf = w->nb * 3 / 2 + 8; w->uf = gp_grow(w->uf, sizeof(int) * (size_t)w->cuf); }
    for (int i = 0; i < w->nb; i++) w->uf[i] = i;
    for (int i = 0; i < w->m.n; i++) { const GpMan *m = &w->m.m[i]; const int a = w->s[m->a].body, b = w->s[m->b].body; double sep = 1; for (int k = 0; k < m->np; k++) sep = gp_min(sep, m->p[k].sep); if (sep > 0.005) continue;
        if (w->b[a].type == GP_DYN && w->b[b].type == GP_DYN) { const int x = gp_find(w->uf, a), y = gp_find(w->uf, b); if (x < y) w->uf[y] = x; else w->uf[x] = y; } else if (w->b[a].type == GP_MOVED && gp_moves(&w->b[a])) gp_wake(w, b); else if (w->b[b].type == GP_MOVED && gp_moves(&w->b[b])) gp_wake(w, a); }
    for (int i = 0; i < w->nj; i++) { const GpJoint *j = &w->j[i]; if (j->broken || w->b[j->a].type != GP_DYN || w->b[j->b].type != GP_DYN) continue; const int x = gp_find(w->uf, j->a), y = gp_find(w->uf, j->b); if (x < y) w->uf[y] = x; else w->uf[x] = y; }
}
static void gp_move(GpBody *b, double h) {      /* posicao; o momento angular fica, a velocidade angular acompanha a inercia que girou */
    b->x.p = gp_mad(b->x.p, b->v, h); const double s = gp_len(b->w); if (!(s > 0)) return;
    if (b->type != GP_DYN || b->round) { b->x.q = gp_qnorm(gp_qmul(gp_qaxis(b->w, s * h), b->x.q)); return; }
    const GpV L = gp_rot(b->x.q, gp_mv(&b->il, gp_unrot(b->x.q, b->w))); const GpQ m = gp_qmul(gp_qaxis(b->w, s * h * 0.5), b->x.q); const GpV wm = gp_rot(m, gp_mv(&b->ii, gp_unrot(m, L)));
    b->x.q = gp_qnorm(gp_qmul(gp_qaxis(wm, gp_len(wm) * h), b->x.q)); gp_refresh(b); b->w = gp_mv(&b->iw, L);
}
static void gp_step(GpWorld *w, double dt) {
    const unsigned fp = gp_fp_enter(); for (int i = 0; i < w->nhook; i++) if (!w->hook[i].sub) w->hook[i].fn(w, w->hook[i].ctx, dt);
    gp_contacts(w, dt); gp_islands(w);
    /* ilha com alguem acordado acorda inteira */
    int *any = gp_zero(sizeof(int) * (size_t)w->nb); for (int i = 0; i < w->nb; i++) if (w->b[i].type == GP_DYN && !w->b[i].dead) any[gp_find(w->uf, i)] |= w->b[i].awake ? 1 : 2;
    for (int i = 0; i < w->nb; i++) if (w->b[i].type == GP_DYN && !w->b[i].awake && any[gp_find(w->uf, i)] == 3) gp_wake(w, i);
    const int ns = w->substeps > 0 ? w->substeps : 1; const double h = dt / ns; int *act = gp_grow(NULL, sizeof(int) * (size_t)(w->m.n + 1)), na = 0;
    for (int i = 0; i < w->m.n; i++) { const GpBody *a = &w->b[w->s[w->m.m[i].a].body], *b = &w->b[w->s[w->m.m[i].b].body]; if (gp_moves(a) || gp_moves(b)) act[na++] = i; }
#define GP_JOINTS(ph) for (int i = 0; i < w->nj; i++) { GpJoint *j = &w->j[i]; if (!j->broken && (gp_moves(&w->b[j->a]) || gp_moves(&w->b[j->b]))) gp_joint_solve(w, j, h, ph); }
    for (int k = 0; k < ns; k++) {
        for (int i = 0; i < w->nhook; i++) if (w->hook[i].sub) w->hook[i].fn(w, w->hook[i].ctx, h);
        for (int i = 0; i < w->nb; i++) { GpBody *b = &w->b[i]; if (b->type != GP_DYN || !b->awake || b->dead) continue; b->v = gp_mad(gp_mad(b->v, w->gravity, h * b->gravity), b->f, h * b->im); b->w = gp_add(b->w, gp_mul(gp_mv(&b->iw, b->tq), h)); b->v = gp_mul(b->v, 1 / (1 + h * b->damp)); b->w = gp_mul(b->w, 1 / (1 + h * b->spin_damp)); }
        GP_JOINTS(0) for (int i = 0; i < na; i++) gp_man_solve(w, &w->m.m[act[i]], h, 0, 0);
        GP_JOINTS(1) for (int i = 0; i < na; i++) gp_man_solve(w, &w->m.m[act[k & 1 ? na - 1 - i : i]], h, 1, k & 1);
        for (int i = 0; i < w->nb; i++) { GpBody *b = &w->b[i]; if (!b->dead && b->type != GP_STATIC && (b->awake || b->type == GP_MOVED)) gp_move(b, h); }
        GP_JOINTS(2) for (int i = 0; i < na; i++) { GpMan *m = &w->m.m[act[k & 1 ? i : na - 1 - i]]; gp_man_solve(w, m, h, 2, !(k & 1)); for (int r = 0; r < m->np; r++) m->p[r].sum += m->p[r].jn; }
    }
    for (int i = 0; i < na; i++) {      /* quique */
        GpMan *m = &w->m.m[act[i]]; const double e = gp_max(w->s[m->a].rest, w->s[m->b].rest); if (!(e > 0)) continue; GpBody *a = &w->b[w->s[m->a].body], *b = &w->b[w->s[m->b].body];
        for (int r = 0; r < m->np; r++) { GpPoint *p = &m->p[r]; if (p->vn > -0.5 || !(p->sum > 0)) continue; const GpV ra = gp_add(gp_rot(a->x.q, p->la), p->oa), rb = gp_add(gp_rot(b->x.q, p->lb), p->ob), ca = gp_cross(ra, m->n), cb = gp_cross(rb, m->n), ia = gp_mv(&a->iw, ca), ib = gp_mv(&b->iw, cb);
            const double vn = gp_dot(gp_sub(b->v, a->v), m->n) + gp_dot(b->w, cb) - gp_dot(a->w, ca), d = gp_max(0, p->jn - (vn + e * p->vn) / (a->im + b->im + gp_dot(ca, ia) + gp_dot(cb, ib))) - p->jn; p->jn += d; p->sum += d; a->v = gp_mad(a->v, m->n, -d * a->im); a->w = gp_mad(a->w, ia, -d); b->v = gp_mad(b->v, m->n, d * b->im); b->w = gp_mad(b->w, ib, d); }
    }
    for (int i = 0; i < w->nev; i++) for (int k = 0; k < w->m.n; k++) if (w->m.m[k].a == w->ev[i].a && w->m.m[k].b == w->ev[i].b) for (int r = 0; r < w->m.m[k].np; r++) w->ev[i].impulse += w->m.m[k].p[r].sum;
    for (int i = 0; i < w->nj; i++) { GpJoint *j = &w->j[i]; j->avf += 0.4 * (j->force - j->avf); j->avt += 0.4 * (j->torque - j->avt); if (!j->broken && ((j->break_f > 0 && j->avf > j->break_f) || (j->break_t > 0 && j->avt > j->break_t))) { j->broken = 1; w->joins_dirty = 1; gp_wake(w, j->a); gp_wake(w, j->b); } }
    /* sono: a ilha inteira parada por meio segundo */
    double *min = gp_grow(NULL, sizeof(double) * (size_t)w->nb); for (int i = 0; i < w->nb; i++) min[i] = 1e300;
    for (int i = 0; i < w->nb; i++) { GpBody *b = &w->b[i]; b->f = b->tq = gp_v(0, 0, 0); if (b->type != GP_DYN || b->dead) continue; if (gp_dot(b->v, b->v) > 0.0025 || gp_dot(b->w, b->w) > 0.01) b->still = 0; else b->still += dt; double *m = &min[gp_find(w->uf, i)]; *m = gp_min(*m, b->still); }
    if (w->sleep) for (int i = 0; i < w->nb; i++) { GpBody *b = &w->b[i]; if (b->type == GP_DYN && !b->dead && b->awake && min[gp_find(w->uf, i)] > 0.5) { b->awake = 0; b->v = b->w = gp_v(0, 0, 0); } }
    free(any); free(act); free(min); w->time += dt; w->steps++; gp_fp_leave(fp);
}
static uint64_t gp_world_hash(const GpWorld *w) { uint64_t h = GP_HASH0; for (int i = 0; i < w->nb; i++) { h = gp_fnv(h, &w->b[i].x, sizeof(GpX)); h = gp_fnv(h, &w->b[i].v, sizeof(GpV)); h = gp_fnv(h, &w->b[i].w, sizeof(GpV)); } return h; }
static double gp_energy(const GpWorld *w) { double e = 0; for (int i = 0; i < w->nb; i++) { const GpBody *b = &w->b[i]; if (b->type != GP_DYN || b->dead) continue; const GpV l = gp_unrot(b->x.q, b->w); e += 0.5 * b->m * gp_dot(b->v, b->v) + 0.5 * gp_dot(l, gp_mv(&b->il, l)) - b->m * b->gravity * gp_dot(w->gravity, b->x.p); } return e; }
