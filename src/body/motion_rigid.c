/* ---------- body/motion_rigid.c: corpos rigidos ----------
 * Impulsos sequenciais (Catto 2006): cada contato corrige a velocidade relativa na normal e no plano de atrito, com o
 * impulso acumulado preso ao cone de Coulomb (|jt| <= mu jn). Integracao semi-implicita com subpassos.
 * Esferas, capsulas, caixas e cascos; so caixa com caixa tem superficie de contato completa. */
typedef struct {
    MoShape s; MoX x; MoV v, w; double im; MoV ii;      /* im = 1/massa (0 = parado); ii = inverso da inercia local */
    int surf, bullet;                                   /* bullet: varredura continua contra os corpos parados */
} MoRigid;
typedef struct { int a, b; MoV n, p, ra, rb, jt; double depth, jn, target, mn, mus, muk; } MoCon;
typedef struct {
    MoRigid *b; int n, cap; double g; int iters, sub; MoMix mix;
    MoCon *con; int ccap; MoBB *bb; int bcap; MoPairs pairs;
} MoSim;

static void mo_sim_init(MoSim *s) { memset(s, 0, sizeof *s); s->g = MO_G; s->iters = 24; s->sub = 4; s->mix = MO_AVG; }
static void mo_sim_free(MoSim *s) { free(s->b); free(s->con); free(s->bb); free(s->pairs.v); memset(s, 0, sizeof *s); }
static int mo_sim_add(MoSim *s, MoShape sh, MoV p, MoQ q, double mass, int surf) {
    s->b = mo_grow(s->b, &s->cap, s->n + 1, sizeof *s->b);
    MoRigid *r = &s->b[s->n]; memset(r, 0, sizeof *r);
    r->s = sh; r->x.p = p; r->x.q = q; r->surf = surf;
    if (mass > 0) { const MoV i = mo_inertia(&sh, mass); r->im = 1 / mass; r->ii = mo_v(1 / i.x, 1 / i.y, 1 / i.z); }
    return s->n++;
}
static MoV mo_iinv(const MoRigid *r, MoV t) { const MoV l = mo_unrot(r->x.q, t); return mo_rot(r->x.q, mo_v(l.x * r->ii.x, l.y * r->ii.y, l.z * r->ii.z)); }
static MoV mo_velat(const MoRigid *r, MoV arm) { return mo_add(r->v, mo_cross(r->w, arm)); }
static void mo_impulse(MoRigid *r, MoV arm, MoV j) { r->v = mo_mad(r->v, j, r->im); r->w = mo_add(r->w, mo_iinv(r, mo_cross(arm, j))); }
static double mo_effmass(const MoRigid *a, const MoRigid *b, MoV ra, MoV rb, MoV n) {
    const MoV ca = mo_cross(mo_iinv(a, mo_cross(ra, n)), ra), cb = mo_cross(mo_iinv(b, mo_cross(rb, n)), rb);
    return 1 / (a->im + b->im + mo_dot(n, mo_add(ca, cb)));
}
static void mo_sim_sub(MoSim *s, double dt) {
    int nc = 0;
    for (int i = 0; i < s->n; i++) if (s->b[i].im > 0) s->b[i].v.y -= s->g * dt;
    s->bb = mo_grow(s->bb, &s->bcap, s->n, sizeof *s->bb);
    for (int i = 0; i < s->n; i++) s->bb[i] = mo_bounds(&s->b[i].s, s->b[i].x);
    s->pairs.n = 0; mo_sap(s->bb, s->n, &s->pairs);
    for (int k = 0; k < s->pairs.n; k++) {
        const int ia = s->pairs.v[k].a, ib = s->pairs.v[k].b; MoRigid *a = &s->b[ia], *b = &s->b[ib];
        if (a->im + b->im <= 0) continue;
        MoManifold m;
        if (a->s.kind == MO_BOX && b->s.kind == MO_BOX && a->s.r == 0 && b->s.r == 0) { if (!mo_sat_box(a->s.e, a->x, b->s.e, b->x, &m)) continue; }
        else {
            const MoHit h = mo_collide(&a->s, a->x, &b->s, b->x); if (h.dist > 0) continue;
            m.count = 1; m.n = h.n; m.p[0] = mo_mul(mo_add(h.pa, h.pb), 0.5); m.depth[0] = -h.dist;
        }
        const MoSurf *sa = &g_mo_surf[a->surf], *sb = &g_mo_surf[b->surf];
        for (int i = 0; i < m.count; i++) {
            s->con = mo_grow(s->con, &s->ccap, nc + 1, sizeof *s->con); MoCon *c = &s->con[nc++]; memset(c, 0, sizeof *c);
            c->a = ia; c->b = ib; c->n = m.n; c->p = m.p[i]; c->depth = m.depth[i];
            c->ra = mo_sub(c->p, a->x.p); c->rb = mo_sub(c->p, b->x.p);
            c->mus = mo_mix(sa->mus, sb->mus, s->mix); c->muk = mo_mix(sa->muk, sb->muk, s->mix);
            c->mn = mo_effmass(a, b, c->ra, c->rb, c->n);
            const double vn = mo_dot(mo_sub(mo_velat(a, c->ra), mo_velat(b, c->rb)), c->n);
            /* abaixo de 0,5 m/s nao quica: senao o corpo parado treme para sempre */
            c->target = vn < -0.5 ? -mo_mix(sa->rest, sb->rest, s->mix) * vn : 0;
        }
    }
    for (int it = 0; it < s->iters; it++) for (int k = 0; k < nc; k++) {
        MoCon *c = &s->con[k]; MoRigid *a = &s->b[c->a], *b = &s->b[c->b];
        MoV rv = mo_sub(mo_velat(a, c->ra), mo_velat(b, c->rb));
        const double old = c->jn; c->jn = fmax(0, old + (c->target - mo_dot(rv, c->n)) * c->mn);
        mo_impulse(a, c->ra, mo_mul(c->n, c->jn - old)); mo_impulse(b, c->rb, mo_mul(c->n, old - c->jn));
        rv = mo_sub(mo_velat(a, c->ra), mo_velat(b, c->rb));
        const MoV vt = mo_mad(rv, c->n, -mo_dot(rv, c->n)); const double sp = mo_len(vt);
        if (sp < 1e-12) continue;
        const MoV t = mo_mul(vt, 1 / sp), oldt = c->jt; MoV nt = mo_mad(oldt, t, -sp * mo_effmass(a, b, c->ra, c->rb, t));
        const double l = mo_len(nt);
        if (l > c->mus * c->jn) nt = mo_mul(nt, c->muk * c->jn / l);       /* passou do estatico: vale o dinamico */
        c->jt = nt; const MoV dj = mo_sub(nt, oldt);
        mo_impulse(a, c->ra, dj); mo_impulse(b, c->rb, mo_neg(dj));
    }
    for (int i = 0; i < s->n; i++) {
        MoRigid *r = &s->b[i]; if (r->im <= 0) continue;
        double t = dt;
        if (r->bullet) for (int k = 0; k < s->n; k++) if (k != i && s->b[k].im <= 0) {      /* para logo depois do primeiro toque */
            MoCast c; if (mo_sweep(&r->s, r->x, mo_mul(r->v, dt), &s->b[k].s, s->b[k].x, &c)) t = fmin(t, c.t * dt + 1e-4 / fmax(mo_len(r->v), 1e-6));
        }
        r->x = mo_integrate(r->x, r->v, r->w, t);
    }
    /* penetracao: corrige a posicao direto, uma parte por subpasso, sem criar velocidade */
    for (int k = 0; k < nc; k++) {
        const MoCon *c = &s->con[k]; MoRigid *a = &s->b[c->a], *b = &s->b[c->b];
        const double e = 0.2 * fmax(0, c->depth - 0.0005) / (a->im + b->im);
        a->x.p = mo_mad(a->x.p, c->n, e * a->im); b->x.p = mo_mad(b->x.p, c->n, -e * b->im);
    }
}
static void mo_sim_step(MoSim *s, double dt) { for (int i = 0; i < s->sub; i++) mo_sim_sub(s, dt / s->sub); }
