/* ---------- studio/tech/medium.c: luz dentro da grade ----------
 * Sorteio de colisoes com teto por bloco (Woodcock 1965; Szirmay-Kalos 2011), sombra por razao (Novak et al. 2014), fase de Henyey e
 * Greenstein. Depois de alguns rebotes a nuvem vira uma equivalente mais rala e sem direcao preferida (relacao de similaridade), muito mais
 * barata e igual aos olhos. O fogo brilha pela soma ao longo do raio, e ilumina o resto por celulas quentes sorteadas. */
#define TQ_SIMILAR 8
typedef struct { const TqVol *v; float t, t1, dt[3], tn[3]; int i[3], st[3], in; TqV o, d; } TqWalk;      /* passeio pelos blocos de 8 celulas */
static int tq_walk(TqWalk *w, const TqVol *v, TqV o, TqV d, float tmax) {
    const float B = 8 * v->h; float a = 0, b = tmax; for (int k = 0; k < 3; k++) { const float x = tq_ax(o, k) - tq_ax(v->o, k), y = tq_ax(d, k), e = v->n[k] * v->h; if (fabsf(y) < 1e-9f) { if (x < 0 || x > e) return 0; continue; } float p = -x / y, q = (e - x) / y; if (p > q) { const float z = p; p = q; q = z; } a = fmaxf(a, p); b = fminf(b, q); } if (a >= b) return 0;
    w->v = v; w->t = a; w->t1 = b; w->o = o; w->d = d; for (int k = 0; k < 3; k++) { const float y = tq_ax(d, k), x = tq_ax(o, k) - tq_ax(v->o, k) + y * (a + 1e-5f * v->h); int i = (int)floorf(x / B); if (i < 0) i = 0; if (i >= v->mb[k]) i = v->mb[k] - 1; w->i[k] = i; w->st[k] = y > 0 ? 1 : -1; if (fabsf(y) < 1e-9f) { w->tn[k] = w->dt[k] = TQ_BIG; continue; } w->dt[k] = B / fabsf(y); w->tn[k] = ((i + (y > 0)) * B - (tq_ax(o, k) - tq_ax(v->o, k))) / y; } w->in = 1; return 1;
}
/* o trecho seguinte: de *a a *b no bloco *c; 0 = saiu */
static int tq_walk_next(TqWalk *w, float *a, float *b, size_t *c) {
    if (!w->in || w->t >= w->t1) return 0; const int k = w->tn[0] < w->tn[1] ? (w->tn[0] < w->tn[2] ? 0 : 2) : (w->tn[1] < w->tn[2] ? 1 : 2); *c = ((size_t)w->i[2] * w->v->mb[1] + w->i[1]) * w->v->mb[0] + w->i[0]; *a = w->t; *b = fminf(fmaxf(w->tn[k], w->t), w->t1); w->t = *b; w->tn[k] += w->dt[k]; w->i[k] += w->st[k]; if (w->i[k] < 0 || w->i[k] >= w->v->mb[k]) w->in = 0; return 1;
}
static float tq_vol_trk(const TqVol *v, TqV o, TqV d, float t, uint32_t *rs, float k) { TqWalk w; float T = 1, a, b; size_t c; if (!tq_walk(&w, v, o, d, t)) return 1; while (tq_walk_next(&w, &a, &b, &c)) { const float m = v->maj[c] * v->sigma * k; if (m <= 0) continue; for (;;) { a -= logf(1 - tq_rnd(rs) + 1e-12f) / m; if (a >= b) break; T *= 1 - fminf(tq_vol_d(v, tq_mad(o, d, a)) / v->maj[c], 1); if (T < .05f) { if (tq_rnd(rs) > .25f) return 0; T *= 4; } } } return T; }
static float tq_vol_tr(const TqVol *v, TqV o, TqV d, float t, TqSmp *S) { uint32_t rs = tq_hash2(tq_hash2(S->seed, S->i), S->dim + 77); return tq_vol_trk(v, o, d, t, &rs, 1); }
static inline float tq_hg(float c, float g) { const float k = 1 + g * g - 2 * g * c; return (1 - g * g) / (4 * TQ_PI * k * sqrtf(k)); }
/* o fogo ilumina um ponto: f = superficie, ou NULL para um ponto no ar com fase g e raio que chegou por wo */
static TqV tq_fire_at(const TqScene *s, TqV p, const TqBsdf *f, float g, TqV dir, uint32_t *rs, float k) {
    const TqVol *v = s->vol; if (!v->nhot) return tq_g(0); const float u = tq_rnd(rs) * v->hc[v->nhot - 1]; int a = -1, b = v->nhot - 1; while (b - a > 1) { const int m = (a + b) / 2; if (v->hc[m] <= u) a = m; else b = m; } const int c = v->hv[b], i = c % v->n[0], j = c / v->n[0] % v->n[1], z = c / v->n[0] / v->n[1]; const float T = v->t[c], pr = tq_lum(tq_black(T)) / (float)v->hsum;
    const TqV q = tq_mad(v->o, tq_v(i + tq_rnd(rs), j + tq_rnd(rs), z + tq_rnd(rs)), v->h), e = tq_sub(q, p); const float r2 = fmaxf(tq_dot(e, e), 4 * v->h * v->h), l = tq_len(e); const TqV wi = tq_mul(e, 1 / fmaxf(l, 1e-6f)); float pdf; const TqV w = f ? tq_eval(f, wi, &pdf) : tq_g(tq_hg(tq_dot(dir, wi), g)); if (tq_vmaxc(w) <= 0) return tq_g(0); const TqV o = f ? tq_off(p, f->s.ng, wi) : p; if (tq_shadow(s, o, wi, l)) return tq_g(0);
    return tq_mul(tq_had(w, tq_black(T)), v->emit * v->h * v->h * v->h / (r2 * pr) * tq_vol_trk(v, o, wi, l, rs, k));
}
static TqV tq_fire_light(const TqScene *s, TqV p, TqV ng, const TqBsdf *f, float g, TqV wo, TqSmp *S) { (void)ng; uint32_t rs = tq_hash2(tq_hash2(S->seed, S->i), S->dim + 311); return tq_fire_at(s, p, f, g, wo, &rs, 1); }
/* e: luz ganha no trecho; devolve 1 se bateu numa particula (r passa a ser o raio novo), 0 se passou reto */
static int tq_medium(const TqScene *s, TqRay *r, float tmax, TqSmp *S, TqV *T, TqV *e, int spec, float *bp, int *ns) {
    const TqVol *v = s->vol; TqWalk w; float a, b; size_t c; *e = tq_g(0); if (!tq_walk(&w, v, r->o, r->d, tmax)) return 0; uint32_t rs = tq_hash2(tq_hash2(S->seed, S->i), S->dim + 1); const int sim = *ns >= TQ_SIMILAR; const float k = sim ? 1 - v->g : 1, g = sim ? 0 : v->g;
    if (spec && v->nhot) {      /* o proprio fogo, visto direto */
        TqWalk q = w; const float st = .8f * v->h; float x = q.t + st * tq_rnd(&rs), tau = 0; while (tq_walk_next(&q, &a, &b, &c)) { if (v->hot[c] < 700 && v->maj[c] <= 0) { if (x < b) x += ceilf((b - x) / st) * st; continue; } for (; x < b; x += st) { const TqV p = tq_mad(r->o, r->d, x); const float i = 1 / v->h, t = tq_tri3(v->t, v->n, (p.x - v->o.x) * i, (p.y - v->o.y) * i, (p.z - v->o.z) * i); tau += tq_vol_d(v, p) * v->sigma * st; if (t > 700) *e = tq_mad(*e, tq_black(t), v->emit * st * expf(-tau)); } if (tau > 12) break; } *e = tq_had(*e, *T);
    }
    while (tq_walk_next(&w, &a, &b, &c)) {
        const float m = v->maj[c] * v->sigma * k; if (m <= 0) continue;
        for (;;) {
            a -= logf(1 - tq_rnd(&rs) + 1e-12f) / m; if (a >= b) break; if (tq_rnd(&rs) * v->maj[c] >= tq_vol_d(v, tq_mad(r->o, r->d, a))) continue;
            const TqV p = tq_mad(r->o, r->d, a); *T = tq_had(*T, v->albedo); TqV wi, L; float dist, lp; S->dim += 2; ++*ns;
            if (s->npick && tq_light_pick(s, p, S, &wi, &dist, &L, &lp)) { const float ph = tq_hg(tq_dot(r->d, wi), g); if (ph * tq_vmaxc(L) / lp > 1e-6f && !tq_shadow(s, p, wi, dist)) *e = tq_add(*e, tq_mul(tq_had(*T, L), ph / lp * tq_mis(lp, ph) * tq_vol_trk(v, p, wi, dist, &rs, k))); }
            if (v->nhot) *e = tq_add(*e, tq_had(*T, tq_fire_at(s, p, NULL, g, r->d, &rs, k)));
            const float u = tq_rnd(&rs), ph = 2 * TQ_PI * tq_rnd(&rs); float cs; if (g < 1e-3f) cs = 1 - 2 * u; else { const float q = (1 - g * g) / (1 - g + 2 * g * u); cs = tq_clamp((1 + g * g - q * q) / (2 * g), -1, 1); } const float sn = sqrtf(fmaxf(0, 1 - cs * cs)); TqV x, y; tq_basis(r->d, &x, &y); const TqV nd = tq_norm(tq_wld(tq_v(sn * cosf(ph), sn * sinf(ph), cs), x, y, r->d)); *bp = tq_hg(cs, g); *r = (TqRay){p, nd, 0, TQ_BIG}; return 1;
        }
    }
    return 0;
}
