/* ---------- body/motion_character.c: controlador de personagem ----------
 * Capsula cinematica: nao e corpo rigido, anda por varreduras. Andando: desloca no plano do piso, desliza nas paredes,
 * sobe degrau (cima, frente, baixo) e cola no piso ao descer. Caindo: parabola exata, com pouso so em piso caminhavel.
 * A aceleracao no chao e limitada pelo atrito: no gelo demora a partir e a parar. */
typedef struct {
    double radius, height, step, slope, speed, accel, brake, jump, air, gravity, gap;      /* slope em radianos */
    int sole;                          /* material da sola */
    MoV pos, vel; int ground; MoV gn; int gid;      /* pos: o ponto mais baixo; gn: normal do piso; gid: objeto do piso */
    int hits, steps;                   /* contagem do ultimo passo */
} MoChar;

static void mo_char_init(MoChar *c, MoV pos) {
    memset(c, 0, sizeof *c);
    c->radius = 0.30; c->height = 1.80; c->step = 0.35; c->slope = 45 * MO_DEG; c->speed = 4; c->accel = 20; c->brake = 20;
    c->jump = 4.4; c->air = 0.3; c->gravity = MO_G; c->gap = 0.002; c->sole = mo_surf("sole"); c->pos = pos; c->gn = mo_v(0, 1, 0); c->gid = -1;
}
static MoShape mo_char_shape(const MoChar *c) { return mo_capsule(c->radius, fmax(0, c->height / 2 - c->radius)); }
static MoX mo_char_x(const MoChar *c, MoV pos) { return mo_xat(mo_v(pos.x, pos.y + fmax(c->height / 2, c->radius), pos.z)); }
static int mo_char_sweep(const MoChar *c, const MoWorld *w, MoV pos, MoV d, MoTrace *t) { const MoShape s = mo_char_shape(c); return mo_world_sweep(w, &s, mo_char_x(c, pos), d, t); }
/* A base redonda toca a quina do degrau com a normal inclinada: quem diz se da para pisar e a face de cima, achada por
 * um raio um pouco para dentro do contato. Devolve 1 e a normal se o piso e caminhavel. */
static int mo_char_walkable(const MoChar *c, const MoWorld *w, const MoTrace *t, MoV *n) {
    const double lim = cos(c->slope) - 1e-9;
    if (t->n.y >= lim && t->fn.y >= lim) { *n = t->fn; return 1; }
    if (t->n.y <= 0.01) return 0;
    const MoV in = mo_norm(mo_v(-t->n.x, 0, -t->n.z)); MoTrace r;
    if (!mo_world_ray(w, mo_add(mo_mad(t->p, in, 0.01), mo_v(0, 0.02, 0)), mo_v(0, -0.05, 0), &r) || r.n.y < lim) return 0;
    *n = r.n;
    return 1;
}
static void mo_char_unstick(MoChar *c, const MoWorld *w) {
    const MoShape s = mo_char_shape(c); MoHit h;
    for (int i = 0; i < 12; i++) {
        if (mo_world_deepest(w, &s, mo_char_x(c, c->pos), 0, &h) < 0 || h.dist >= -1e-7) return;
        c->pos = mo_mad(c->pos, h.n, -h.dist + 1e-4);
    }
}
/* tenta subir: devolve 1 e move o personagem se achou um topo caminhavel, mais alto que o piso atual e ate a altura do degrau */
static int mo_char_step(MoChar *c, const MoWorld *w, MoV d) {
    MoTrace t; MoV n; double up = c->step + c->gap; const double base = c->pos.y - c->gap;
    d.y = 0; const double len = mo_len(d); if (len < 1e-7) return 0;
    if (mo_char_sweep(c, w, c->pos, mo_v(0, up, 0), &t)) up = t.t * up - 1e-4;
    if (up < 1e-3) return 0;
    const MoV p1 = mo_add(c->pos, mo_v(0, up, 0)); double go = 1;
    if (mo_char_sweep(c, w, p1, d, &t)) go = t.t - 1e-4 / len;
    if (go * len < 1e-5) return 0;
    const MoV p2 = mo_mad(p1, d, go);
    if (!mo_char_sweep(c, w, p2, mo_v(0, -(up + c->step), 0), &t) || t.start) return 0;
    if (t.p.y - base < 1e-3 || t.p.y - base > c->step + 1e-6 || !mo_char_walkable(c, w, &t, &n)) return 0;
    c->pos = mo_v(p2.x, p2.y - t.t * (up + c->step) + c->gap, p2.z); c->gn = n; c->gid = t.id; c->steps++;
    return 1;
}
/* desloca d com deslizamento; walk: paredes viram verticais e degraus sao tentados. Devolve 1 se pousou (so no ar) */
static int mo_char_slide(MoChar *c, const MoWorld *w, MoV d, int walk) {
    MoV pl[6]; int np = 0; const MoV want = d;
    for (int i = 0; i < 6 && mo_len(d) > 1e-9; i++) {
        MoTrace t; MoV n;
        if (!mo_char_sweep(c, w, c->pos, d, &t)) { c->pos = mo_add(c->pos, d); return 0; }
        c->hits++;
        c->pos = mo_mad(mo_mad(c->pos, d, t.t), t.n, 1e-3 * c->radius);
        d = mo_mul(d, 1 - t.t);
        const int floor = mo_char_walkable(c, w, &t, &n);
        if (walk && floor && t.n.y >= cos(c->slope) - 1e-9) {      /* comeco de rampa: segue o novo plano com a mesma projecao horizontal */
            /* na quina a normal do contato e inclinada: segue a propria base redonda por cima dela */
            d.y = -(t.n.x * d.x + t.n.z * d.z) / t.n.y; c->gn = n; continue;
        }
        if (walk && mo_char_step(c, w, d)) return 0;
        if (!walk && floor && c->vel.y <= 0) { c->gn = n; c->gid = t.id; c->ground = 1; return 1; }
        n = t.n;
        if (walk) { n.y = 0; if (mo_len(n) < 1e-6) return 0; n = mo_norm(n); d.y = 0; }
        if (np < 6) pl[np++] = n;
        /* tira a parte contra todos os planos ja tocados; duas paredes: so resta a aresta entre elas */
        MoV r = mo_mad(d, n, -fmin(0, mo_dot(d, n)));
        for (int k = 0; k < np - 1; k++) if (mo_dot(r, pl[k]) < -1e-12) {
            const MoV e = mo_norm(mo_cross(n, pl[k])); r = mo_mul(e, mo_dot(d, e));
            for (int q = 0; q < np; q++) if (mo_dot(r, pl[q]) < -1e-9) r = mo_v(0, 0, 0);
            break;
        }
        c->vel = mo_mad(c->vel, n, -fmin(0, mo_dot(c->vel, n)));
        if (walk && mo_dot(r, want) <= 0) return 0;                 /* nunca volta para tras: evita tremer no canto */
        d = r;
    }
    return 0;
}
static void mo_char_sub(MoChar *c, const MoWorld *w, MoV wish, int jump, double dt) {
    wish.y = 0; { const double l = mo_len(wish); if (l > 1) wish = mo_mul(wish, 1 / l); }
    const MoV target = mo_mul(wish, c->speed);
    mo_char_unstick(c, w);
    if (c->ground && jump) { c->ground = 0; c->vel.y = c->jump; }
    if (c->ground) {
        const MoSurf *f = &g_mo_surf[c->gid >= 0 ? w->b[c->gid].surf : 0], *s = &g_mo_surf[c->sole];
        const double mus = mo_mix(f->mus, s->mus, MO_AVG), muk = mo_mix(f->muk, s->muk, MO_AVG), ny = mo_clamp(c->gn.y, 0.01, 1), tn = sqrt(1 - ny * ny) / ny;
        MoV v = mo_v(c->vel.x, 0, c->vel.z); const MoV dv = mo_sub(target, v); const double l = mo_len(dv);
        if (tn > mus) {                                             /* escorrega: a gravidade ganha do atrito */
            const MoV down = mo_norm(mo_v(c->gn.x, 0, c->gn.z));
            v = mo_mad(v, down, mo_slope_accel(atan(tn), mus, muk) * ny * dt);
        } else if (l > 0) {
            const double a = mo_len2(target) > 0 ? fmin(c->accel, mus * c->gravity * ny) : fmin(c->brake, muk * c->gravity * ny);
            v = mo_mad(v, dv, fmin(1, a * dt / l));
        }
        c->vel = v;
        const MoV p0 = c->pos; const int h0 = c->hits; MoV d = mo_mul(v, dt);
        d.y = -(c->gn.x * d.x + c->gn.z * d.z) / ny;
        mo_char_slide(c, w, d, 1);
        MoTrace t; MoV n; const double down = c->step + 2 * c->gap;
        c->ground = 0;
        if (mo_char_sweep(c, w, mo_add(c->pos, mo_v(0, c->gap, 0)), mo_v(0, -down, 0), &t) && !t.start && mo_char_walkable(c, w, &t, &n)) {
            c->pos.y += c->gap - t.t * down + c->gap; c->gn = n; c->gid = t.id; c->ground = 1;
        }
        if (c->hits != h0) {                                        /* bateu: a velocidade e a que sobrou de fato */
            const MoV r = mo_mul(mo_sub(c->pos, p0), 1 / dt); const double a = hypot(r.x, r.z), b = mo_len(v);
            if (a < b) c->vel = mo_v(r.x, 0, r.z);
        }
        c->vel.y = 0;
        return;
    }
    const MoV hv = mo_v(c->vel.x, 0, c->vel.z), dv = mo_sub(target, hv); const double l = mo_len(dv);
    if (mo_len2(target) > 0 && l > 0) { const double k = fmin(1, c->air * c->accel * dt / l); c->vel.x += dv.x * k; c->vel.z += dv.z * k; }
    const MoV d = mo_v(c->vel.x * dt, c->vel.y * dt - c->gravity * dt * dt / 2, c->vel.z * dt);
    c->vel.y -= c->gravity * dt;
    if (mo_char_slide(c, w, d, 0)) c->vel.y = 0;
}
/* wish: direcao desejada (modulo ate 1 = velocidade cheia); passos longos sao divididos */
static void mo_char_move(MoChar *c, const MoWorld *w, MoV wish, int jump, double dt) {
    const int n = (int)ceil(dt * 60 - 1e-6) > 0 ? (int)ceil(dt * 60 - 1e-6) : 1;
    c->hits = c->steps = 0;
    for (int i = 0; i < n; i++) mo_char_sub(c, w, wish, jump && i == 0, dt / n);
}
