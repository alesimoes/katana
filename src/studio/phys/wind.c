/* ---------- studio/phys/wind.c: vento ----------
 * A velocidade do ar em qualquer ponto e instante, sem estado guardado: roupa, cabelo, folha, fumaca e corpo perguntam a mesma funcao.
 * Media com perfil logaritmico de altura, rajada no tempo e turbulencia feita de ondas transversais (sem divergencia por construcao,
 * entao particulas nao se amontoam). */
#define GP_AIR 1.225
enum { GP_FAN, GP_SWIRL, GP_BLAST };                     /* jato, redemoinho em volta de um eixo, estouro */
typedef struct { int type; GpV p, axis; double r, power, t0; } GpZone;
#define GP_WAVES 16
typedef struct {
    GpV dir; double speed, z0, gust, turb;               /* speed a 10 m; z0 rugosidade (0.0002 mar, 0.03 campo, 0.5 bairro, 1.5 centro); gust e turb: desvio relativo */
    double gf[8], gp[8]; GpV k[GP_WAVES], a[GP_WAVES]; double ph[GP_WAVES], om[GP_WAVES]; GpZone zone[16]; int nzone;
} GpWind;
static void gp_wind_init(GpWind *w, GpV dir, double speed, double z0, double gust, double turb, double scale, uint64_t seed) {
    memset(w, 0, sizeof *w); w->dir = gp_norm(gp_v(dir.x, 0, dir.z)); w->speed = speed; w->z0 = gp_max(z0, 1e-5); w->gust = gust; w->turb = turb; GpRng r = {seed}; double s2 = 0;
    for (int i = 0; i < 8; i++) { w->gf[i] = 0.02 * gp_pow(2, i * 0.7) * gp_range(&r, 0.8, 1.2); w->gp[i] = gp_range(&r, 0, 2 * GP_PI); }
    for (int i = 0; i < GP_WAVES; i++) { const double l = scale * gp_pow(2, -3.0 * i / GP_WAVES), kn = 2 * GP_PI / l; w->k[i] = gp_mul(gp_dir(&r), kn); const double amp = gp_pow(l / scale, 1.0 / 3);      /* velocidade ~ tamanho^(1/3), como na cascata de Kolmogorov */
        w->a[i] = gp_mul(gp_norm(gp_cross(w->k[i], gp_dir(&r))), amp); s2 += amp * amp / 2; w->ph[i] = gp_range(&r, 0, 2 * GP_PI); w->om[i] = gp_range(&r, 0.3, 1) * amp / l; }
    for (int i = 0; i < GP_WAVES; i++) w->a[i] = gp_mul(w->a[i], sqrt(3 / s2));      /* desvio 1 por componente */
}
static GpV gp_wind_at(const GpWind *w, GpV p, double t) {
    const double y = gp_max(p.y, 0), prof = w->speed * gp_log((y + w->z0) / w->z0) / gp_log((10 + w->z0) / w->z0); double g = 0;
    if (w->gust > 0) for (int i = 0; i < 8; i++) g += 0.5 * gp_sin(2 * GP_PI * w->gf[i] * t + w->gp[i]);      /* oito ondas de meio: variancia 1 */
    GpV v = gp_mul(w->dir, prof * gp_max(0, 1 + w->gust * g));
    if (w->turb > 0) { const GpV q = gp_mad(p, w->dir, -w->speed * t); for (int i = 0; i < GP_WAVES; i++) v = gp_mad(v, w->a[i], w->turb * w->speed * gp_cos(gp_dot(w->k[i], q) + w->ph[i] + w->om[i] * w->speed * t)); }
    for (int i = 0; i < w->nzone; i++) { const GpZone *z = &w->zone[i]; const GpV d = gp_sub(p, z->p), ax = gp_norm(z->axis); const double al = gp_dot(d, ax);
        if (z->type == GP_FAN) { const GpV q = gp_mad(d, ax, -al); if (al < 0) continue; const double rr = z->r + 0.1 * al; v = gp_mad(v, ax, z->power * z->r / rr * gp_exp(-gp_dot(q, q) / (rr * rr))); }      /* jato que abre 0.1 m por metro */
        else if (z->type == GP_SWIRL) { const GpV q = gp_mad(d, ax, -al); const double l2 = gp_dot(q, q); if (l2 > 1e-12) v = gp_mad(v, gp_cross(ax, q), z->power * z->r / l2 * (1 - gp_exp(-1.25643 * l2 / (z->r * z->r))) * 1.39795); }      /* Lamb-Oseen, power = velocidade no raio r */
        else { const double l = gp_len(d), s = t - z->t0; if (s >= 0 && l > 1e-9 && l < z->r) { const double tr = z->r / 340, k = 1 - l / z->r; v = gp_mad(v, d, z->power / l * k * k * gp_exp(-s / (4 * tr + 0.02))); } } }
    return v;
}
/* arrasto do ar num corpo: casco pela area de cada face virada para o vento (da torque), redondo pela area projetada. Nunca inverte a
 * velocidade relativa num subpasso */
static void gp_air_drag(GpWorld *w, int id, const GpWind *wind, double cd, double h) {
    GpBody *b = &w->b[id]; if (b->type != GP_DYN || !b->awake || b->dead) return;
    for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || s->body != id) continue; const GpX x = gp_xmul(b->x, s->at);
        const GpV u = gp_sub(wind ? gp_wind_at(wind, x.p, w->time) : gp_v(0, 0, 0), gp_vel(b, x.p)); const double l = gp_len(u); if (l < 1e-9) continue; const GpV d = gp_mul(u, 1 / l); const double q = 0.5 * GP_AIR * cd * l * l / gp_max(1, 0.5 * GP_AIR * cd * l * h * b->im * GP_PI * b->ext * b->ext);
        if (s->type == GP_HULL) { const GpHull *k = s->hull; for (int f = 0; f < k->nf; f++) { const double c = -gp_dot(gp_rot(x.q, k->fn[f]), d); if (c <= 0) continue; GpV m = {0, 0, 0}, ar = {0, 0, 0}; const int n = k->fs[f + 1] - k->fs[f]; for (int e = 0; e < n; e++) { const GpV p = k->v[k->fi[k->fs[f] + e]], r = k->v[k->fi[k->fs[f] + (e + 1) % n]]; m = gp_mad(m, p, 1.0 / n); ar = gp_add(ar, gp_cross(p, r)); } gp_push(b, gp_xp(x, m), gp_mul(d, q * c * 0.5 * gp_len(ar) * h)); } }
        else if (s->type == GP_ROUND) { const double c = gp_dot(gp_rot(x.q, gp_v(0, 1, 0)), d); gp_push(b, x.p, gp_mul(d, q * (GP_PI * s->r * s->r + 4 * s->r * s->hh * sqrt(gp_max(0, 1 - c * c))) * h)); } }
}
/* estouro: impulso para fora nos corpos dentro do raio, conforme a area virada para ele; power em N.s por m2 junto ao centro */
static void gp_blast(GpWorld *w, GpV p, double power, double r) {
    for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || w->b[s->body].type != GP_DYN) continue; GpBody *b = &w->b[s->body]; const GpX x = gp_xmul(b->x, s->at); GpV lo, hi; gp_box_of(s, x, &lo, &hi); const GpV c = gp_mul(gp_add(lo, hi), 0.5), d = gp_sub(c, p), e = gp_sub(hi, lo); const double l = gp_len(d); if (l > r) continue;
        const double k = 1 - l / r, area = 0.25 * GP_PI * gp_pow(e.x * e.y * e.z + 1e-12, 2.0 / 3); gp_wake(w, s->body); gp_push(b, c, gp_mul(l > 1e-6 ? gp_mul(d, 1 / l) : gp_v(0, 1, 0), power * k * k * area)); }
}
