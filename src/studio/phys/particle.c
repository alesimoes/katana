/* ---------- studio/phys/particle.c: particulas ----------
 * Faisca, poeira, chuva, folha. Peso e arrasto linear tem solucao exata em cada passo, entao o passo grande nao muda a trajetoria. */
typedef struct { GpV p, v; double age, life, size, spin; int id; } GpDot;
typedef struct {
    GpV p, dir; double radius, cone, speed0, speed1, life0, life1, size0, size1, rate; int burst;      /* de onde e como nascem; cone em rad */
    double gravity, drag, bounce, slide; int hit;        /* drag em 1/s; hit: bate no mundo */
} GpEmit;
typedef struct { GpEmit e; GpDot *d; int n, c, max, born; double owed; GpRng r; } GpDust;
static void gp_dust_init(GpDust *s, GpEmit e, int max, uint64_t seed) { memset(s, 0, sizeof *s); s->e = e; s->max = max; s->r.s = seed; s->owed = e.burst; }
static void gp_dust_step(GpDust *s, const GpWorld *w, const GpWind *wind, double t, double h) {
    const GpEmit *e = &s->e; int k = 0; const GpV g = gp_mul(w ? w->gravity : gp_v(0, -GP_G, 0), e->gravity);
    for (int i = 0; i < s->n; i++) {
        GpDot d = s->d[i]; d.age += h; if (d.age >= d.life) continue; const GpV u = wind ? gp_wind_at(wind, d.p, t) : gp_v(0, 0, 0), p0 = d.p;
        if (e->drag > 1e-9) { const double q = gp_exp(-e->drag * h), a = (1 - q) / e->drag; const GpV vt = gp_mad(u, g, 1 / e->drag), r = gp_sub(d.v, vt); d.p = gp_add(d.p, gp_add(gp_mul(vt, h), gp_mul(r, a))); d.v = gp_mad(vt, r, q); }
        else { d.p = gp_mad(gp_mad(d.p, d.v, h), g, 0.5 * h * h); d.v = gp_mad(d.v, g, h); }
        if (e->hit && w) { const GpV m = gp_sub(d.p, p0); const double l = gp_len(m), r = d.size * 0.5; GpHit c; if (l > 1e-12 && gp_ray(w, p0, gp_mul(m, 1 / l), l + r, -1, 0xFFFFFFFFu, &c)) { d.p = gp_mad(c.p, c.n, r); const double vn = gp_dot(d.v, c.n); if (vn < 0) { const GpV vt = gp_mad(d.v, c.n, -vn); d.v = gp_mad(gp_mul(vt, 1 - e->slide), c.n, -vn * e->bounce); } } }
        s->d[k++] = d;
    }
    s->n = k; s->owed += e->rate * h;
    while (s->owed >= 1) { s->owed -= 1; if (s->n >= s->max) continue; GP_ROOM(s->d, s->n, s->c, 1); GpDot d; const double c = gp_cos(e->cone * sqrt(gp_u(&s->r))), a = gp_range(&s->r, 0, 2 * GP_PI), sn = sqrt(gp_max(0, 1 - c * c)); const GpV z = gp_norm(e->dir), x = gp_perp(z), y = gp_cross(z, x);
        d.p = gp_mad(e->p, gp_dir(&s->r), e->radius * gp_pow(gp_u(&s->r), 1.0 / 3)); d.v = gp_mul(gp_add(gp_mul(z, c), gp_add(gp_mul(x, sn * gp_cos(a)), gp_mul(y, sn * gp_sin(a)))), gp_range(&s->r, e->speed0, e->speed1)); d.life = gp_range(&s->r, e->life0, e->life1); d.size = gp_range(&s->r, e->size0, e->size1); d.spin = gp_range(&s->r, -6, 6); d.age = 0; d.id = s->born++; s->d[s->n++] = d; }
}
