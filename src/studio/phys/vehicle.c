/* ---------- studio/phys/vehicle.c: carro ----------
 * Chassi e um corpo do mundo; a roda e um raio com mola, e o pneu uma formula magica com atraso (comprimento de relaxacao). O atraso e o que
 * deixa o carro parar e ficar parado numa ladeira sem caso especial: com velocidade zero o pneu vira uma mola. */
typedef struct {
    GpV at; double r, rest, k, c, c_out, width, inertia; int steer, drive, brake, hand;      /* at: topo da suspensao no corpo; rest: curso livre; k N/m; c compressao, c_out retorno */
    double omega, spin, angle, sag, load, sx, sy, fx, fy; int ground; GpV n, p; double top;      /* estado: giro, curso usado, carga, escorregamentos, contato */
} GpWheel;
typedef struct {
    int body, nw; GpWheel w[8]; double mu, B, C, E, relax, sens;      /* pneu: atrito e forma da curva; sens: perda de atrito com a carga */
    double anti_roll, brake_torque, hand_torque, steer_max, cda, lift, roll_res;      /* cda: arrasto x area; lift > 0 empurra para baixo */
    double torque, rpm_peak, rpm_max, idle, gear[8], final, locked; int gears;      /* motor e cambio; locked 0..1: diferencial aberto a travado */
    double throttle, brake, steer, hand; int now, reverse; double rpm, shift; const GpWind *wind;
} GpCar;
static double gp_magic(const GpCar *c, double s) { const double b = c->B * s; return gp_sin(c->C * gp_atan(b - c->E * (b - gp_atan(b)))); }
static double gp_engine(const GpCar *c, double rpm) { if (rpm > c->rpm_max) return 0; const double x = (rpm - c->rpm_peak) / c->rpm_max; return c->torque * gp_max(0.3, 1 - 1.6 * x * x); }
static void gp_car_ray(GpWorld *w, void *ctx, double dt) {
    GpCar *c = ctx; GpBody *b = &w->b[c->body]; (void)dt; if (c->throttle > 0 || c->brake > 0 || gp_len(b->v) > 0.05) gp_wake(w, c->body);
    const GpV down = gp_rot(b->x.q, gp_v(0, -1, 0)); for (int i = 0; i < c->nw; i++) { GpWheel *q = &c->w[i]; GpHit h; const GpV o = gp_xp(b->x, q->at); q->ground = gp_ray(w, o, down, q->rest + q->r + 0.1, c->body, 0xFFFFFFFFu, &h) && gp_dot(h.n, down) < -0.3; if (q->ground) { q->n = h.n; q->top = gp_dot(h.n, h.p); q->p = h.p; } }
}
static void gp_car_step(GpWorld *w, void *ctx, double h) {
    GpCar *c = ctx; GpBody *b = &w->b[c->body]; if (!b->awake) return; const GpV up = gp_rot(b->x.q, gp_v(0, 1, 0)), fwd = gp_rot(b->x.q, gp_v(0, 0, 1)); const double vf = gp_dot(b->v, fwd);
    /* motor e cambio */
    double wd = 0; int nd = 0; for (int i = 0; i < c->nw; i++) if (c->w[i].drive) { wd += c->w[i].omega; nd++; } if (nd) wd /= nd;
    const double ratio = c->gears ? (c->reverse ? -c->gear[0] : c->gear[c->now]) * c->final : 0; c->rpm = gp_max(c->idle, fabs(wd * ratio) * 60 / (2 * GP_PI)); c->shift = gp_max(0, c->shift - h);
    if (!c->reverse && c->gears && !(c->shift > 0)) { if (c->rpm > 0.92 * c->rpm_max && c->now + 1 < c->gears) { c->now++; c->shift = 0.25; } else if (c->now > 0 && c->rpm * c->gear[c->now - 1] / c->gear[c->now] < 0.6 * c->rpm_max) { c->now--; c->shift = 0.25; } }
    double tq = c->shift > 0.1 ? 0 : (c->throttle > 0 ? gp_engine(c, c->rpm) * c->throttle : 0) * ratio; if (!(c->throttle > 0) && c->gears && fabs(wd) > 1) tq = -0.08 * c->torque * fabs(ratio) * (wd > 0 ? 1 : -1);
    /* suspensao */
    for (int i = 0; i < c->nw; i++) { GpWheel *q = &c->w[i]; q->sag = 0; q->load = 0; if (!q->ground) continue; const GpV o = gp_xp(b->x, q->at); const double un = gp_dot(up, q->n), len = (gp_dot(q->n, o) - q->top) / gp_max(un, 0.2) - q->r; q->sag = q->rest - len; if (q->sag < 0) q->sag = 0; }
    for (int i = 0; i < c->nw; i++) { GpWheel *q = &c->w[i]; if (!(q->sag > 0)) continue; const GpV o = gp_xp(b->x, q->at); const double un = gp_max(gp_dot(up, q->n), 0.2), dv = -gp_dot(gp_vel(b, o), q->n) / un; double f = q->k * q->sag + (dv > 0 ? q->c : q->c_out) * dv; const int m = i ^ 1; if (m < c->nw) f += c->anti_roll * (q->sag - c->w[m].sag);
        if (q->sag > q->rest) f += 10 * q->k * (q->sag - q->rest);
        q->load = gp_max(0, f); }
    const double fz0 = b->m * GP_G / c->nw;
    /* direcao de Ackermann: a roda de dentro vira mais */
    double zf = -1e300, zr = 1e300, tw = 0; for (int i = 0; i < c->nw; i++) { zf = gp_max(zf, c->w[i].at.z); zr = gp_min(zr, c->w[i].at.z); tw = gp_max(tw, fabs(c->w[i].at.x)); } GpV pt[8], imp[8]; for (int i = 0; i < 8; i++) { pt[i] = b->x.p; imp[i] = gp_v(0, 0, 0); } const double base = zf - zr, st = gp_clamp(c->steer, -1, 1) * c->steer_max;
    for (int i = 0; i < c->nw; i++) {
        GpWheel *q = &c->w[i]; q->angle = 0; if (q->steer && fabs(st) > 1e-9) { double s, cs; gp_sincos(st, &s, &cs); q->angle = gp_atan2(base * s, base * cs - q->at.x * s); }      /* steer > 0 vira para +X (esquerda de quem olha +Z) */
        const double lock = nd ? c->locked : 0; double drive = q->drive && nd ? tq / nd + lock * 200 * (wd - q->omega) : 0, br = (q->brake ? c->brake * c->brake_torque : 0) + (q->hand ? c->hand * c->hand_torque : 0);
        const GpV wf = gp_rot(gp_qaxis(up, q->angle), fwd); GpV fx = gp_v(0, 0, 0), sd = fx, o = fx; double vx = 0, vy = 0, D = 0, km = 0;
        if (q->load > 0) { fx = gp_norm(gp_mad(wf, q->n, -gp_dot(wf, q->n))); sd = gp_cross(q->n, fx); o = gp_mad(gp_xp(b->x, q->at), up, -(q->rest - q->sag + q->r)); const GpV v = gp_vel(b, o); vx = gp_dot(v, fx); vy = gp_dot(v, sd); D = c->mu * q->load * gp_max(0.3, 1 - c->sens * (q->load / fz0 - 1)); km = 2 * sqrt(b->m / c->nw / c->relax * D * c->B * c->C) / (D * c->B * c->C + 1e-9); }
        double jx = 0, jy = 0; const int sub = 4; const double hs = h / sub;
        for (int s = 0; s < sub; s++) {      /* a roda e leve: anda em passos menores */
            const double a = q->omega + hs * drive / q->inertia; double f = 0;
            if (q->load > 0) { const double den = 1 + hs * fabs(vx) / c->relax, slip = a * q->r - vx; q->sx = gp_clamp((q->sx + hs * slip / c->relax) / den, -3, 3); q->sy = gp_clamp((q->sy - hs * vy / c->relax) / den, -3, 3);
                const double low = 1 / (1 + vx * vx * 0.25), ex = q->sx + km * low * slip * 0.5, ey = q->sy - km * low * vy, t = sqrt(ex * ex + ey * ey); if (t > 1e-12) { const double g = D * gp_magic(c, t) / t; f = g * ex; jy += g * ey * hs; } jx += f * hs; }
            else q->sx = q->sy = 0;
            double n = a - hs * f * q->r / q->inertia; const double stop = hs * (br + c->roll_res * q->load * q->r) / q->inertia; n = n > stop ? n - stop : n < -stop ? n + stop : 0; q->omega = n; q->spin += n * hs;
        }
        q->fx = jx / h; q->fy = jy / h; if (q->load > 0) { pt[i] = o; imp[i] = gp_add(gp_mul(q->n, q->load * h), gp_add(gp_mul(fx, jx), gp_mul(sd, jy))); }
        if (q->spin > 1e4 || q->spin < -1e4) q->spin -= 2 * GP_PI * floor(q->spin / (2 * GP_PI));
    }
    for (int i = 0; i < c->nw; i++) gp_push(b, pt[i], imp[i]);      /* todas de uma vez: a ordem das rodas nao puxa o carro para um lado */
    const GpV air = gp_sub(c->wind ? gp_wind_at(c->wind, b->x.p, w->time) : gp_v(0, 0, 0), b->v); const double la = gp_len(air); gp_push(b, b->x.p, gp_mad(gp_mul(air, 0.5 * GP_AIR * c->cda * la * h), up, -0.5 * GP_AIR * c->lift * vf * vf * h));
}
/* carro de passeio com chassi size (x largura, y altura, z comprimento) e a massa dada; posto no lugar com as rodas no chao */
static GpCar *gp_car(GpWorld *w, GpX at, GpV size, double kg) {
    GpCar *c = gp_zero(sizeof *c); const double r = 0.24 * size.y, sag = 0.08 * size.y; const int id = gp_body(w, GP_DYN, at.p, at.q); GpX low = {{0, r + 0.28 * size.y, 0}, {0, 0, 0, 1}}, cab = {{0, r + 0.60 * size.y, -0.05 * size.z}, {0, 0, 0, 1}};
    gp_box(w, id, low, gp_v(size.x * 0.98, size.y * 0.36, size.z), 1000)->friction = 0.4; gp_box(w, id, cab, gp_v(size.x * 0.8, size.y * 0.30, size.z * 0.5), 200)->friction = 0.4; gp_ready(w, id, kg);
    GpBody *b = &w->b[id]; c->body = id; c->nw = 4; c->mu = 1.0; c->B = 10; c->C = 1.5; c->E = 0.6; c->relax = 0.4; c->sens = 0.1; c->steer_max = 0.6; c->cda = 0.30 * 0.85 * size.x * size.y; c->lift = 0.02; c->roll_res = 0.012;
    c->torque = kg * 0.16; c->rpm_peak = 3800; c->rpm_max = 6500; c->idle = 800; const double g[6] = {3.6, 2.1, 1.45, 1.1, 0.88, 0.73}; c->gears = 6; for (int i = 0; i < 6; i++) c->gear[i] = g[i]; c->final = 3.7; c->locked = 0.1; c->brake_torque = kg * GP_G * r * 0.45; c->hand_torque = kg * GP_G * r * 0.5;
    const double k = kg * GP_G / 4 / sag; for (int i = 0; i < 4; i++) { GpWheel *q = &c->w[i]; const double rest = 0.22 * size.y; q->at = gp_add(b->org, gp_v((i & 1 ? -1 : 1) * size.x * 0.43, r + rest - sag, (i < 2 ? 0.31 : -0.31) * size.z)); q->r = r; q->rest = rest; q->k = k; q->c = 2 * 0.35 * sqrt(k * kg / 4); q->c_out = 2 * 0.55 * sqrt(k * kg / 4); q->width = 0.12 * size.x; q->inertia = 0.5 * 18 * r * r * (kg / 1300); q->steer = i < 2; q->drive = i < 2; q->brake = 1; q->hand = i >= 2; }
    c->anti_roll = 0.3 * k; gp_hook(w, gp_car_ray, c, 0); gp_hook(w, gp_car_step, c, 1); return c;
}
