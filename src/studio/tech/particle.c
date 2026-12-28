/* ---------- studio/tech/particle.c: particulas: faiscas, brasas, chuva, poeira (docs/studio/techniques.md) ----------
 * Cada uma cai, sofre o ar (ou o vento de um fluido), bate na malha e quica; a faisca esfria e se parte na batida. O desenho e um rastro
 * do tempo de obturador, com a cor de corpo negro da temperatura, escondido pelo que esta na frente e apagado pela fumaca. */
#define TQ_TRAIL 9
typedef struct { TqV p, v; float age, life, size, temp; uint32_t rs; int kids; TqV tr[TQ_TRAIL]; } TqPart;      /* size: raio em metros; temp 0: nao brilha, usa tint; tr: posicoes recentes */
typedef struct { TqPart *p; int n, cap; TqV gravity, wind, tint; float drag, swirl, bounce, cool, floor_y; int has_floor, split; const TqBvh *hit; const TqFluid *air; uint32_t rs; double t; } TqParts;
static void tq_parts_init(TqParts *s, uint32_t seed) { memset(s, 0, sizeof *s); s->gravity = tq_v(0, -9.81f, 0); s->drag = .8f; s->bounce = .45f; s->cool = 1.3f; s->rs = tq_hash(seed + 5); s->tint = tq_g(.5f); }
static void tq_parts_free(TqParts *s) { free(s->p); memset(s, 0, sizeof *s); }
static TqPart *tq_parts_add(TqParts *s, TqV p, TqV v, float life, float size, float temp) { if (s->n == s->cap) { s->cap = s->cap * 2 + 256; s->p = tq_grow(s->p, (size_t)s->cap, sizeof *s->p); } TqPart *q = &s->p[s->n++]; memset(q, 0, sizeof *q); q->p = p; q->v = v; q->life = life; q->size = size; q->temp = temp; q->rs = tq_hash(s->rs + (uint32_t)s->n * 7919u); for (int k = 0; k < TQ_TRAIL; k++) q->tr[k] = p; return q; }
/* n particulas num cone em volta de dir (spread em graus), velocidade de 40 a 100 por cento de speed */
static void tq_parts_emit(TqParts *s, int n, TqV at, TqV dir, float spread, float speed, float life, float size, float temp) {
    TqV x, y; dir = tq_norm(dir); tq_basis(dir, &x, &y); const float cm = cosf(spread * TQ_PI / 180); for (int i = 0; i < n; i++) { const float z = 1 - tq_rnd(&s->rs) * (1 - cm), r = sqrtf(fmaxf(0, 1 - z * z)), ph = 2 * TQ_PI * tq_rnd(&s->rs); const TqV d = tq_wld(tq_v(r * cosf(ph), r * sinf(ph), z), x, y, dir); const float k = .4f + .6f * tq_rnd(&s->rs); tq_parts_add(s, at, tq_mul(d, speed * k), life * (.4f + .6f * tq_rnd(&s->rs)), size * (.5f + tq_rnd(&s->rs)), temp > 0 ? temp * (.88f + .12f * tq_rnd(&s->rs)) : 0); }
}
static void tq_parts_step(TqParts *s, float dt) {
    int n = 0; const int n0 = s->n;
    for (int i = 0; i < n0; i++) {
        TqPart q = s->p[i]; q.age += dt; if (q.age > q.life) continue; TqV w = s->wind;
        if (s->air) { const TqV c = tq_mul(tq_sub(q.p, s->air->o), 1 / s->air->h); if (c.x > 0 && c.y > 0 && c.z > 0 && c.x < s->air->n[0] && c.y < s->air->n[1] && c.z < s->air->n[2]) w = tq_add(w, tq_fl_vel(s->air, c.x, c.y, c.z)); }
        if (s->swirl > 0) { const TqV z = tq_mul(q.p, 7); w = tq_add(w, tq_mul(tq_v(tq_noise(tq_v(z.y, z.z, (float)s->t)), tq_noise(tq_v(z.z + 9, z.x, (float)s->t)), tq_noise(tq_v(z.x + 5, z.y, (float)s->t))), s->swirl)); }
        q.v = tq_mad(q.v, s->gravity, dt); q.v = tq_mix(w, q.v, expf(-s->drag * dt)); TqV to = tq_mad(q.p, q.v, dt); TqHit h; const TqV d = tq_sub(to, q.p); const float l = tq_len(d); TqV hn = {0}; float ht = 2;
        if (s->hit && l > 1e-9f) { const TqRay r = {q.p, tq_mul(d, 1 / l), 1e-6f, l + q.size}; if (tq_bvh_ray(s->hit, &r, &h, 0)) { const int *t = s->hit->m->t[h.id]; hn = tq_norm(tq_cross(tq_sub(s->hit->m->p[t[1]], s->hit->m->p[t[0]]), tq_sub(s->hit->m->p[t[2]], s->hit->m->p[t[0]]))); if (tq_dot(hn, d) > 0) hn = tq_mul(hn, -1); ht = tq_clamp((h.t - q.size) / l, 0, 1); } }
        if (s->has_floor && to.y < s->floor_y + q.size && d.y < 0) { const float t = tq_sat((q.p.y - s->floor_y - q.size) / -d.y); if (t < ht) { ht = t; hn = tq_v(0, 1, 0); } }
        if (ht <= 1) { q.p = tq_mad(q.p, d, ht); const float vn = tq_dot(q.v, hn); const TqV tg = tq_mad(q.v, hn, -vn); const TqV j = tq_v(tq_rnd(&q.rs) - .5f, tq_rnd(&q.rs) - .5f, tq_rnd(&q.rs) - .5f); q.v = tq_add(tq_add(tq_mul(tg, .72f), tq_mul(hn, -vn * s->bounce * (.5f + tq_rnd(&q.rs)))), tq_mul(j, fminf(s->bounce * 1.1f, .5f) * fabsf(vn))); if (q.temp <= 0 && !q.kids) { q.kids = 1; q.size *= .6f; q.life = fminf(q.life, q.age + .12f); }      /* gota vira respingo */
            if (s->split && q.kids < 2 && q.temp > 1100 && -vn > 1.2f) { const int m = 1 + (int)(tq_rnd(&q.rs) * 3); q.kids++; for (int k = 0; k < m; k++) { const TqV e = tq_v(tq_rnd(&q.rs) - .5f, tq_rnd(&q.rs) * .7f, tq_rnd(&q.rs) - .5f); TqPart *c = tq_parts_add(s, q.p, tq_mad(tq_mul(q.v, .8f), e, .9f * -vn), q.life * .6f, q.size * .6f, q.temp * .97f); c->kids = q.kids; c->age = 0; } } }
        else q.p = to;
        if (q.temp > 0) { const float T = q.temp / 1000; q.temp = fmaxf(q.temp - dt * s->cool * 1000 * (.10f * T * T * T * T + .18f) * .5f, 300); }
        memmove(q.tr, q.tr + 1, sizeof q.tr - sizeof *q.tr); q.tr[TQ_TRAIL - 1] = q.p; s->p[n++] = q;
    }
    for (int i = n0; i < s->n; i++) s->p[n++] = s->p[i]; s->n = n; s->t += dt;
}
static int tq_proj(const TqCam *c, TqV p, float *o) { const TqV e = tq_sub(p, c->eye); const float z = tq_dot(e, c->F); if (z < 1e-3f) return 0; o[0] = tq_dot(e, c->R) * c->k / z + .5f * c->w; o[1] = -tq_dot(e, c->U) * c->k / z + .5f * c->h; o[2] = z; return 1; }
/* os ultimos passos simulados sao o tempo de obturador: rastro de TQ_TRAIL posicoes. m precisa de z (tq_draw o preenche) */
static void tq_parts_draw(const TqParts *s, const TqCam *c, TqImg *m, float gain, const TqVol *v) {
    tq_bb_init(); for (int i = 0; i < s->n; i++) {
        const TqPart *q = &s->p[i]; TqV L = q->temp > 0 ? tq_mul(tq_black(q->temp), gain) : tq_mul(s->tint, gain); if (tq_vmaxc(L) < 1e-6f) continue; L = tq_mul(L, tq_step(1, .85f, q->age / q->life)); if (v) { TqV d = tq_sub(q->p, c->eye); const float l = tq_len(d), st = 2 * v->h; d = tq_mul(d, 1 / l); TqWalk w; if (tq_walk(&w, v, c->eye, d, l)) { float tau = 0; for (float x = w.t + .5f * st; x < w.t1; x += st) tau += tq_vol_d(v, tq_mad(c->eye, d, x)) * st * v->sigma; L = tq_mul(L, expf(-tau)); } }
        for (int k = 0; k + 1 < TQ_TRAIL; k++) {
            float a[3], b[3]; if (!tq_proj(c, q->tr[k], a) || !tq_proj(c, q->tr[k + 1], b)) continue; const float r = q->size * c->k / b[2], R = fmaxf(r, .55f), dx = b[0] - a[0], dy = b[1] - a[1], l = sqrtf(dx * dx + dy * dy), e = (r < .55f ? r * r / (.55f * .55f) : 1) * fminf(1, 2 * R / (l + 2 * R) * 1.2f) / (TQ_TRAIL - 1); const float M = 2.6f * R;
            const int x0 = (int)fmaxf(fminf(a[0], b[0]) - M, 0), x1 = (int)fminf(fmaxf(a[0], b[0]) + M, c->w - 1.f), y0 = (int)fmaxf(fminf(a[1], b[1]) - M, 0), y1 = (int)fminf(fmaxf(a[1], b[1]) + M, c->h - 1.f); if ((x1 - x0) * (float)(y1 - y0) > 4e6f) continue;
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const float px = x + .5f - a[0], py = y + .5f - a[1], t = l > 1e-4f ? tq_sat((px * dx + py * dy) / (l * l)) : 0, ex = px - t * dx, ey = py - t * dy, d2 = ex * ex + ey * ey; if (d2 > M * M) continue; const size_t j = (size_t)y * c->w + x; if (m->z[j] < tq_lerp(a[2], b[2], t) - q->size * 2 - 1e-3f) continue; m->c[j] = tq_mad(m->c[j], L, e * expf(-d2 / (.72f * R * R))); }
        }
    }
}
/* brilho que a lente espalha em volta do que e muito claro */
static void tq_glare(TqImg *m, float k) {
    const int W = m->w, H = m->h; TqV *a = xalloc((size_t)W * H, sizeof(TqV)), *b = xalloc((size_t)W * H, sizeof(TqV)), *s = xalloc((size_t)W * H, sizeof(TqV)); memcpy(a, m->c, (size_t)W * H * sizeof(TqV)); float tot = 0;
    for (int l = 0; l < 4; l++) { const int r = (int)(H * .004f * (float)(1 << l)) + 1; for (int pass = 0; pass < 4; pass++) { const int hz = !(pass & 1), n = hz ? H : W, q = hz ? W : H; for (int i = 0; i < n; i++) { TqV t = {0}; const size_t st = hz ? 1 : (size_t)W, o = hz ? (size_t)i * W : (size_t)i; for (int j = -r; j < q; j++) { if (j + r < q) t = tq_add(t, a[o + (size_t)(j + r) * st]); if (j - r - 1 >= 0) t = tq_sub(t, a[o + (size_t)(j - r - 1) * st]); if (j >= 0) b[o + (size_t)j * st] = tq_mul(t, 1.f / (2 * r + 1)); } } TqV *z = a; a = b; b = z; } const float w = 1.f / (float)(1 << l); tot += w; for (int i = 0; i < W * H; i++) s[i] = tq_mad(s[i], a[i], w); }
    for (int i = 0; i < W * H; i++) m->c[i] = tq_vmax(tq_mix(m->c[i], tq_mul(s[i], 1 / tot), k), tq_g(0)); free(a); free(b); free(s);
}
