/* ---------- studio/tech/layer.c: sombreamento em camadas (docs/studio/techniques.md) ----------
 * De cima para baixo: verniz (dieletrico com cor e espessura), pelo de tecido, reflexo da base (metal ou dieletrico), difuso; ou vidro.
 * Metodos: GGX com normais visiveis (Heitz 2018; amostragem de Dupuy e Benyoub 2023), refracao rugosa (Walter 2007), albedo direcional
 * em tabela para o que uma camada deixa passar e para os rebotes perdidos na rugosidade (Kulla e Conty 2017), tecido de Estevez e Kulla 2017.
 * O olho segue Francois et al. 2009: a vista refrata na cornea e a iris e desenhada no plano de dentro. */
typedef struct {
    TqV n, ng, t;                                   /* normal de desenho, normal da malha (as duas do lado de fora), tangente */
    TqV base; float metal, rough, aniso, spec;      /* spec: refletancia de frente do dieletrico; aniso 0..1 ao longo de t */
    float coat, coat_rough, coat_ior; TqV coat_n, coat_tint;      /* verniz; tint: transmissao de uma passada de frente */
    float trans, ior; TqV absorb;                   /* vidro e agua: absorcao por metro */
    float sheen, sheen_rough; TqV sheen_col;
    TqV emit; int thin; int eye; TqV eye_n;                   /* eye: o difuso esta dentro da cornea, com esta normal */
} TqSurf;
typedef struct { TqV p, d; float t, u, v; int id, mat, inside; float k, uv[2]; TqV c; float r; TqV up; TqV dpdu; } TqPoint;      /* c, r, up: centro, raio e eixo do objeto (esfera); k: relevo */
typedef struct TqMat { void (*fn)(const struct TqMat *, const TqPoint *, TqSurf *); TqV base, c2, absorb; float metal, rough, amount, scale, ior; const TqTex *tex; float a[4]; uint32_t seed; } TqMat;

/* ---- microfacetas ---- */
#define TQ_LN 32
static float (*tq_lut)[2];      /* [rugosidade][cos] -> A e B: E = F0 A + B */
static float tq_fresnel(float c, float eta) {      /* dieletrico exato; eta = n de la sobre n de ca; c > 0 */
    const float s2 = (1 - c * c) / (eta * eta); if (s2 >= 1) return 1; const float ct = sqrtf(1 - s2), a = (c - eta * ct) / (c + eta * ct), b = (eta * c - ct) / (eta * c + ct); return .5f * (a * a + b * b);
}
static inline float tq_p5(float x) { const float y = 1 - x, z = y * y; return z * z * y; }
static inline float tq_ggx_l(TqV v, float ax, float ay) { const float z = v.z * v.z; return z < 1e-12f ? 1e6f : .5f * (sqrtf(1 + (ax * ax * v.x * v.x + ay * ay * v.y * v.y) / z) - 1); }
static inline float tq_ggx_d(TqV h, float ax, float ay) { const float a = h.x / ax, b = h.y / ay, c = a * a + b * b + h.z * h.z; return 1 / (TQ_PI * ax * ay * c * c); }
static TqV tq_ggx_h(TqV o, float ax, float ay, float a, float b) { const TqV w = tq_norm(tq_v(o.x * ax, o.y * ay, o.z)); const float ph = 2 * TQ_PI * a, z = (1 - b) * (1 + w.z) - w.z, s = sqrtf(fmaxf(0, 1 - z * z)); return tq_norm(tq_v((s * cosf(ph) + w.x) * ax, (s * sinf(ph) + w.y) * ay, fmaxf(z + w.z, 1e-7f))); }
static void tq_layer_init(void) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&mu);
    if (!tq_lut) { float (*l)[2] = xalloc(TQ_LN * TQ_LN, sizeof *l);
        for (int r = 0; r < TQ_LN; r++) for (int c = 0; c < TQ_LN; c++) {
            const float ro = fmaxf((float)r / (TQ_LN - 1), .03f), a = ro * ro, mu_ = fmaxf((float)c / (TQ_LN - 1), .004f); const TqV o = tq_v(sqrtf(1 - mu_ * mu_), 0, mu_); double A = 0, B = 0; TqSmp s = {0, (uint32_t)(r * 64 + c), 0}; const int N = 1024;
            for (int i = 0; i < N; i++) { s.i = (uint32_t)i; s.dim = 0; float x, y; tq_2d(&s, &x, &y); const TqV h = tq_ggx_h(o, a, a, x, y); const float oh = tq_dot(o, h); const TqV w = tq_sub(tq_mul(h, 2 * oh), o); if (w.z <= 0) continue; const float lo = tq_ggx_l(o, a, a), g = (1 + lo) / (1 + lo + tq_ggx_l(w, a, a)), f = tq_p5(oh); A += g * (1 - f); B += g * f; }
            l[r * TQ_LN + c][0] = (float)(A / N); l[r * TQ_LN + c][1] = (float)(B / N); }
        __atomic_store_n(&tq_lut, l, __ATOMIC_RELEASE); }
    pthread_mutex_unlock(&mu);
}
static void tq_e(float rough, float mu, float *A, float *B) {
    const float x = tq_sat(mu) * (TQ_LN - 1), y = tq_sat(rough) * (TQ_LN - 1); const int i = x >= TQ_LN - 2 ? TQ_LN - 2 : (int)x, j = y >= TQ_LN - 2 ? TQ_LN - 2 : (int)y; const float u = x - i, v = y - j; float o[2];
    for (int k = 0; k < 2; k++) o[k] = tq_lerp(tq_lerp(tq_lut[j * TQ_LN + i][k], tq_lut[j * TQ_LN + i + 1][k], u), tq_lerp(tq_lut[(j + 1) * TQ_LN + i][k], tq_lut[(j + 1) * TQ_LN + i + 1][k], u), v);
    *A = o[0]; *B = o[1];
}

/* ---- a superficie pronta para um raio que chega: pesos das camadas calculados uma vez ---- */
typedef struct { TqSurf s; TqV b, o, co, f0, dw, sw, cb, cc; float ax, ay, ca, cf0, ms, pc, ps, pd, psh, ec; int in, even; } TqBsdf;      /* in: o raio vem de dentro; even: sorteia reflexo e refracao em partes parecidas (superficie vista pela camera) */
static inline TqV tq_loc(TqV v, TqV t, TqV b, TqV n) { return tq_v(tq_dot(v, t), tq_dot(v, b), tq_dot(v, n)); }
static inline TqV tq_wld(TqV v, TqV t, TqV b, TqV n) { return tq_add(tq_add(tq_mul(t, v.x), tq_mul(b, v.y)), tq_mul(n, v.z)); }
static TqV tq_fix_n(TqV n, TqV ng, TqV o) {      /* normal de desenho que da as costas para o olho: volta ate ficar de lado */
    const float c = tq_dot(n, o); if (c < .02f) n = tq_norm(tq_mad(n, o, .02f - c)); (void)ng; return n;
}
static void tq_bsdf(TqBsdf *f, const TqSurf *s, TqV o) {      /* o: para o olho */
    f->s = *s; f->in = f->even = 0; TqSurf *q = &f->s; q->rough = tq_clamp(q->rough, .02f, 1); q->coat_rough = tq_clamp(q->coat_rough, .02f, 1); if (tq_dot(q->ng, o) < 0) { q->ng = tq_mul(q->ng, -1); q->n = tq_mul(q->n, -1); q->coat_n = tq_mul(q->coat_n, -1); f->in = 1; }
    q->n = tq_fix_n(q->n, q->ng, o); if (q->coat > 0) q->coat_n = tq_fix_n(q->coat_n, q->ng, o);
    q->t = tq_mad(q->t, q->n, -tq_dot(q->t, q->n)); TqV t, b; if (tq_dot(q->t, q->t) < 1e-8f) { tq_basis(q->n, &t, &b); q->t = t; } else q->t = tq_norm(q->t); f->b = tq_cross(q->n, q->t);
    f->o = tq_loc(o, q->t, f->b, q->n); tq_basis(q->coat_n, &f->cb, &f->cc); f->co = tq_loc(o, f->cb, f->cc, q->coat_n);
    const float a = q->rough * q->rough, as = sqrtf(1 - .9f * tq_sat(q->aniso)); f->ax = fmaxf(a / as, 4e-4f); f->ay = fmaxf(a * as, 4e-4f); f->ca = q->coat_rough * q->coat_rough;
    float A, B; TqV thr = tq_g(1); f->ec = 0;
    if (q->coat > 0) { const float r = (q->coat_ior - 1) / (q->coat_ior + 1); f->cf0 = r * r; tq_e(q->coat_rough, f->co.z, &A, &B); f->ec = q->coat * (f->cf0 * A + B); thr = tq_g(1 - f->ec); }
    if (q->sheen > 0) { const float e = q->sheen * tq_vmaxc(q->sheen_col) * (.1f + .5f * powf(1 - tq_sat(f->o.z), 3)); thr = tq_mul(thr, 1 - tq_sat(e)); }
    f->f0 = tq_mix(tq_g(q->spec), q->base, q->metal); tq_e(q->rough, f->o.z, &A, &B); const TqV E = tq_add(tq_mul(f->f0, A), tq_g(B)); f->ms = 1 / fmaxf(A + B, .1f) - 1;
    f->sw = thr; f->dw = tq_had(thr, tq_mul(tq_had(tq_sub(tq_g(1), E), q->base), 1 - q->metal));
    f->pc = q->coat > 0 ? fmaxf(f->ec, .1f) : 0; f->ps = tq_lum(tq_had(thr, E)); f->pd = tq_lum(f->dw); f->psh = q->sheen > 0 ? .3f * q->sheen : 0; const float S = f->pc + f->ps + f->pd + f->psh; const float k = S > 1e-9f ? 1 / S : 0; f->pc *= k; f->ps *= k; f->pd *= k; f->psh *= k;
}
static float tq_charlie(const TqBsdf *f, TqV i) {      /* fibras em pe: D de Estevez e Kulla, visibilidade de Neubelt */
    const float r = tq_clamp(f->s.sheen_rough, .07f, 1); const TqV h = tq_norm(tq_add(f->o, i)); const float iv = 1 / (r * r), s = sqrtf(fmaxf(1 - h.z * h.z, 1e-6f)); return (2 + iv) * powf(s, iv) / (2 * TQ_PI) / (4 * (f->o.z + i.z - f->o.z * i.z) + 1e-4f);
}
/* refletancia vezes cosseno na direcao wi e densidade da amostragem */
static TqV tq_eval(const TqBsdf *f, TqV wi, float *pdf) {
    const TqSurf *q = &f->s; const TqV i = tq_loc(wi, q->t, f->b, q->n); TqV r = {0}; float p = 0; *pdf = 0; if (tq_dot(wi, q->ng) <= 0) return r;
    TqV down = tq_g(1);
    if (q->coat > 0) {
        const TqV c = tq_loc(wi, f->cb, f->cc, q->coat_n);
        if (c.z > 0) { const TqV h = tq_norm(tq_add(c, f->co)); const float oh = tq_dot(f->co, h), lo = tq_ggx_l(f->co, f->ca, f->ca), D = tq_ggx_d(h, f->ca, f->ca), F = f->cf0 + (1 - f->cf0) * tq_p5(oh); r = tq_g(q->coat * F * D / (4 * f->co.z * (1 + lo + tq_ggx_l(c, f->ca, f->ca)))); p += f->pc * D / (4 * f->co.z * (1 + lo)); }
        const float e2 = 1 / (q->coat_ior * q->coat_ior), mo = sqrtf(1 - e2 * (1 - f->co.z * f->co.z)), mi = sqrtf(1 - e2 * (1 - c.z * c.z)), L = .5f * (1 / mo + 1 / mi); const float F = tq_fresnel(fmaxf(c.z, 1e-3f), q->coat_ior);
        down = tq_mix(tq_g(1), tq_mul(tq_v(powf(q->coat_tint.x, 2 * L), powf(q->coat_tint.y, 2 * L), powf(q->coat_tint.z, 2 * L)), (1 - F) / (1 - f->cf0)), q->coat);
    }
    if (i.z > 0) {
        const TqV h = tq_norm(tq_add(i, f->o)); const float oh = tq_dot(f->o, h), lo = tq_ggx_l(f->o, f->ax, f->ay), D = tq_ggx_d(h, f->ax, f->ay), g = D / (4 * f->o.z * (1 + lo + tq_ggx_l(i, f->ax, f->ay)));
        const TqV F = tq_add(f->f0, tq_mul(tq_sub(tq_g(1), f->f0), tq_p5(oh))), m = tq_add(tq_g(1), tq_mul(f->f0, f->ms)); r = tq_add(r, tq_had(tq_had(down, f->sw), tq_mul(tq_had(F, m), g))); p += f->ps * D / (4 * f->o.z * (1 + lo));
        float dc = i.z; if (q->eye) { const float e = 1 / 1.376f, c = i.z, k = sqrtf(1 - e * e * (1 - c * c)); const TqV in = tq_mad(tq_mul(wi, e), q->n, k - e * c); dc = tq_sat(tq_dot(in, q->eye_n)) * tq_step(0, .25f, c); }
        r = tq_add(r, tq_mul(tq_had(down, f->dw), dc / TQ_PI)); p += f->pd * i.z / TQ_PI;
        if (q->sheen > 0) { r = tq_add(r, tq_mul(tq_had(down, q->sheen_col), q->sheen * tq_charlie(f, i) * i.z)); p += f->psh / (2 * TQ_PI); }
    }
    *pdf = p; return r;
}
/* sorteia a direcao; devolve o peso (f cos / pdf). delta: direcao unica (vidro liso) */
static TqV tq_sample(const TqBsdf *f, TqSmp *S, TqV *wi, float *pdf, int *delta) {
    const TqSurf *q = &f->s; float a, b; tq_2d(S, &a, &b); float c = tq_1d(S); *delta = 0;
    if (q->thin && c < q->trans) {      /* chapa fina de vidro: reflete dos dois lados ou passa reto, tingida */
        const float F = tq_fresnel(fmaxf(f->o.z, 1e-3f), q->ior), R = 2 * F / (1 + F), P = f->even ? .5f : tq_clamp(R, .1f, .9f), u = c / q->trans; *pdf = 1; *delta = 1; if (u < P) { *wi = tq_norm(tq_wld(tq_v(-f->o.x, -f->o.y, f->o.z), q->t, f->b, q->n)); return tq_dot(*wi, q->ng) > 0 ? tq_g(R / P) : tq_g(0); }
        *wi = tq_mul(tq_wld(f->o, q->t, f->b, q->n), -1); const float l = .5f + .5f / fmaxf(f->o.z, .35f); return tq_mul(tq_v(powf(q->base.x, l), powf(q->base.y, l), powf(q->base.z, l)), (1 - R) / (1 - P));
    }
    if (q->trans > 0 && c < q->trans) {      /* vidro: reflete ou refrata com a probabilidade de Fresnel; a rugosidade entra pela microfaceta */
        c /= q->trans; const float al = q->rough <= .021f ? 0 : q->rough * q->rough, eta = f->in ? 1 / q->ior : q->ior; const TqV h = al > 0 ? tq_ggx_h(f->o, al, al, a, b) : tq_v(0, 0, 1); const float oh = tq_dot(f->o, h), F = tq_fresnel(fmaxf(oh, 1e-4f), eta); const float P = F >= 1 || !f->even ? F : tq_clamp(F, .3f, .7f); const int up = c < P; TqV w; *delta = 1; *pdf = 1;
        float G = 1; if (up) w = tq_sub(tq_mul(h, 2 * oh), f->o); else { const float k = 1 / eta, ct = sqrtf(fmaxf(0, 1 - k * k * (1 - oh * oh))); w = tq_sub(tq_mul(h, k * oh - ct), tq_mul(f->o, k)); }
        if (up != (w.z > 0)) return tq_g(0);
        if (al > 0) { const float lo = tq_ggx_l(f->o, al, al), li = tq_ggx_l(tq_v(w.x, w.y, fabsf(w.z)), al, al); G = (1 + lo) / (1 + lo + li); }
        *wi = tq_norm(tq_wld(w, q->t, f->b, q->n)); if ((tq_dot(*wi, q->ng) > 0) != up) return tq_g(0);
        return tq_g(G * (up ? F / P : (1 - F) / (1 - P)));      /* sem amostragem da lampada: o caminho conta a luz que achar */
    }
    if (q->trans > 0) c = (c - q->trans) / (1 - q->trans);
    TqV w;
    if (c < f->pc) { const TqV h = tq_ggx_h(f->co, f->ca, f->ca, a, b); *wi = tq_wld(tq_sub(tq_mul(h, 2 * tq_dot(f->co, h)), f->co), f->cb, f->cc, q->coat_n); }
    else {
        if (c < f->pc + f->ps) { const TqV h = tq_ggx_h(f->o, f->ax, f->ay, a, b); w = tq_sub(tq_mul(h, 2 * tq_dot(f->o, h)), f->o); }
        else if (c < f->pc + f->ps + f->pd) { const float r = sqrtf(a), ph = 2 * TQ_PI * b; w = tq_v(r * cosf(ph), r * sinf(ph), sqrtf(fmaxf(0, 1 - a))); }
        else { const float r = sqrtf(fmaxf(0, 1 - a * a)), ph = 2 * TQ_PI * b; w = tq_v(r * cosf(ph), r * sinf(ph), a); }
        *wi = tq_wld(w, q->t, f->b, q->n);
    }
    *wi = tq_norm(*wi); const TqV r = tq_eval(f, *wi, pdf); return *pdf > 1e-9f ? tq_mul(r, 1 / *pdf) : tq_g(0);
}

/* ======== os materiais ======== */
static void tq_surf0(const TqMat *m, const TqPoint *p, TqV n, TqV ng, TqSurf *s) {
    memset(s, 0, sizeof *s); s->n = s->coat_n = n; s->ng = ng; s->t = p->dpdu; s->base = m->base; s->metal = m->metal; s->rough = m->rough; s->spec = .04f; s->coat_rough = .03f; s->coat_ior = 1.5f; s->coat_tint = tq_g(1); s->ior = m->ior > 1 ? m->ior : 1.5f; s->sheen_rough = .4f;
    if (m->tex && m->tex->px) { const TqTex *t = m->tex; float u = p->uv[0] - floorf(p->uv[0]), v = p->uv[1] - floorf(p->uv[1]); u = u * t->w - .5f; v = v * t->h - .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float fx = u - x, fy = v - y; TqV c = {0};
        for (int k = 0; k < 4; k++) { const int X = ((x + (k & 1)) % t->w + t->w) % t->w, Y = ((y + (k >> 1)) % t->h + t->h) % t->h; const uint8_t *q = t->px + 4 * ((size_t)Y * t->w + X); c = tq_mad(c, tq_v(tq_linear(q[0] / 255.f), tq_linear(q[1] / 255.f), tq_linear(q[2] / 255.f)), (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy)); }
        s->base = tq_had(s->base, c); }
}
/* relevo so na luz: inclina a normal pela altura h(p) em metros */
static TqV tq_bump(const TqMat *m, float (*h)(const TqMat *, TqV), TqV p, TqV n, float e, float gain) {
    const float c = h(m, p); TqV t, b; tq_basis(n, &t, &b); const float a = h(m, tq_mad(p, t, e)) - c, d = h(m, tq_mad(p, b, e)) - c; return tq_norm(tq_mad(tq_mad(n, t, -gain * a / e), b, -gain * d / e));
}
static void tq_m_glass(const TqMat *m, const TqPoint *p, TqSurf *s) { (void)p; s->trans = 1; s->absorb = m->absorb; }
static float tq_h_water(const TqMat *m, TqV p) { const float k = m->scale; return .010f / k * tq_fbm(tq_v(p.x * k * 1.3f, m->a[0], p.z * k), 4); }
static void tq_m_water(const TqMat *m, const TqPoint *p, TqSurf *s) { s->trans = 1; s->ior = 1.333f; s->absorb = m->absorb; s->rough = .02f; if (m->amount > 0) { const int f = s->n.y < 0; const TqV n = tq_bump(m, tq_h_water, p->p, f ? tq_mul(s->n, -1) : s->n, .0008f, m->amount); s->n = f ? tq_mul(n, -1) : n; } }
/* pintura de carro: base escura, lascas de metal (celulas com normal propria), verniz */
static void tq_m_carpaint(const TqMat *m, const TqPoint *p, TqSurf *s) {
    s->coat = 1; s->coat_rough = .025f; s->metal = 1; s->rough = .38f; float f1, f2; uint32_t id; tq_cell(tq_mul(p->p, m->scale), &f1, &f2, &id); const float a = (float)(id & 255) / 255.f, b = (float)(id >> 8 & 255) / 255.f, c = (float)(id >> 16 & 255) / 255.f; TqV t, u; tq_basis(s->n, &t, &u);
    const float r = .26f * sqrtf(a), ph = 2 * TQ_PI * b; s->n = tq_norm(tq_mad(tq_mad(s->n, t, r * cosf(ph)), u, r * sinf(ph))); s->rough = .22f; const float mu = tq_sat(-tq_dot(p->d, s->coat_n)); s->base = tq_mul(tq_mix(m->c2, m->base, tq_step(.1f, .9f, mu)), .75f + .5f * c); s->t = tq_g(0);
}
/* madeira envernizada: aneis de crescimento cortados pela superficie, poros, verniz ambar com leve casca de laranja */
static float tq_h_peel(const TqMat *m, TqV p) { return 1.2e-5f * tq_noise(tq_mul(p, 420 + 0 * m->scale)); }
static void tq_m_varnish(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const TqV q = tq_mul(tq_add(p->p, tq_v(.013f * (float)(m->seed % 97), .021f, .017f)), m->scale), w = tq_v(q.x + .35f * tq_noise(tq_v(q.x * .7f, q.y * .25f, q.z * .7f)), q.y, q.z + .35f * tq_noise(tq_v(q.x * .7f + 9, q.y * .25f, q.z * .7f)));
    const float r = sqrtf(w.x * w.x + w.z * w.z) * 7 + .25f * tq_noise(tq_v(q.x * 3, q.y * .6f, q.z * 3)), f = r - floorf(r), late = tq_step(.35f, .92f, f) * (1 - tq_step(.94f, 1, f)), fib = tq_noise(tq_v(q.x * 60, q.y * 2.5f, q.z * 60)), pore = tq_step(.42f, .62f, tq_noise(tq_v(q.x * 38, q.y * 1.6f, q.z * 38)));
    s->base = tq_mul(tq_mix(m->base, m->c2, .85f * late), (1 + .16f * fib) * (1 - .5f * pore)); s->rough = .5f; s->spec = .03f; s->aniso = .3f; s->t = tq_v(0, 1, 0); s->coat = 1; s->coat_rough = .05f; s->coat_tint = tq_v(.93f, .84f, .66f); s->coat_n = tq_bump(m, tq_h_peel, p->p, s->n, .0004f, 1);
}
/* metal pintado e gasto: a tinta sai das quinas, embaixo ha fundo, aco e, nos cantos e em volta do que saiu, ferrugem */
static float tq_wear_n(const TqMat *m, TqV p) { const float k = m->scale; return .55f * tq_fbm(tq_mul(p, k), 5) + .35f * tq_fbm(tq_mul(p, k * 6.3f), 3); }
static float tq_scratch(TqV p, float k, uint32_t seed) {      /* riscos: linhas finas em varias direcoes, cada celula sorteia os seus */
    float s = 0; for (int l = 0; l < 3; l++) { const float a = 1.1f * l + .4f, c = cosf(a), z = sinf(a); const TqV q = tq_v((p.x * c + p.z * z + .31f * p.y) * k * .09f, (p.y * c - p.x * z) * k + 3.f * tq_noise(tq_mul(p, 9)), (float)(seed + l * 7)); float f1, f2; uint32_t id; tq_cell(tq_v(q.x, q.y * .5f, q.z), &f1, &f2, &id); const float d = fabsf(q.y * .5f - floorf(q.y * .5f) - .5f); if ((id & 7) < 3) s = fmaxf(s, tq_step(.035f, .008f, d) * tq_step(.75f, .3f, f1)); } return s;
}
static float tq_h_wear(const TqMat *m, TqV p) {      /* altura das camadas perto de uma beirada da tinta; a[0] = relevo local, posto por quem chama */
    const float w = m->a[0] + tq_wear_n(m, p); return 9e-5f * (1 - tq_step(m->a[1] - .015f, m->a[1] + .015f, w)) + 2.5e-5f * tq_noise(tq_mul(p, 900)) * tq_step(m->a[1] + .1f, m->a[1], w) * .25f;
}
static float tq_h_rust(const TqMat *m, TqV p) { return 3e-4f * tq_fbm(tq_mul(p, 420 + 0 * m->scale), 4); }
static void tq_m_wornmetal(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const float k = p->k, n = tq_wear_n(m, p->p), cut = .62f - .75f * m->amount; TqMat q = *m; q.a[0] = 1.5f * fmaxf(k, 0) - .5f * fmaxf(-k, 0); q.a[1] = cut; const float w = q.a[0] + n, sc = tq_scratch(p->p, 420, m->seed) * tq_step(-.35f, .25f, n + .3f * m->amount);
    const float bare = fmaxf(tq_step(cut - .012f, cut + .012f, w), .0f), prim = tq_step(cut - .07f, cut - .05f, w) * (1 - bare), cav = tq_sat(-2.2f * k), rn = tq_fbm(tq_mul(p->p, m->scale * 2.1f), 5);
    const float rust = tq_sat(tq_step(.02f, .30f, rn + .5f * cav + .35f * m->amount - .33f) * fmaxf(bare * tq_step(.9f, .35f, w - cut), cav) + .8f * tq_step(.5f, .75f, rn + .5f * cav)) * tq_step(0, .15f, m->amount); const TqV n0 = s->n;
    /* tinta */ const float grime = tq_sat(.55f * cav + .25f + .5f * tq_fbm(tq_mul(p->p, m->scale * .8f), 4)); s->base = tq_mul(tq_mix(m->base, tq_v(.05f, .042f, .034f), .55f * grime), 1 + .1f * n); s->metal = 0; s->rough = .42f + .25f * grime; s->coat = .55f * (1 - grime); s->coat_rough = .22f + .2f * grime;
    s->base = tq_mix(s->base, tq_v(.30f, .29f, .27f), .55f * sc * (1 - bare)); s->rough = tq_lerp(s->rough, .6f, sc * .6f);
    if (prim > 0) { s->base = tq_mix(s->base, tq_v(.23f, .17f, .13f), prim); s->rough = tq_lerp(s->rough, .7f, prim); s->coat *= 1 - prim; }
    if (bare > 0) { const float pol = tq_step(.2f, 1, k); s->metal = bare; s->base = tq_mix(s->base, tq_mul(tq_v(.56f, .55f, .53f), .75f + .35f * pol + .18f * tq_noise(tq_mul(p->p, 60)) - .25f * sc), bare); s->rough = tq_lerp(s->rough, tq_clamp(.42f - .16f * pol + .22f * tq_fbm(tq_mul(p->p, 150), 3) + .15f * sc, .15f, .8f), bare); s->coat *= 1 - bare; s->aniso = .4f * bare; }
    s->n = tq_bump(&q, tq_h_wear, p->p, n0, 9e-5f, 1); s->coat_n = tq_norm(tq_mix(n0, s->n, .6f));
    if (rust > 0) { const float v = tq_fbm(tq_mul(p->p, 330), 4), v2 = tq_noise(tq_mul(p->p, 60)); const TqV c = tq_mix(tq_mix(tq_v(.17f, .050f, .016f), tq_v(.42f, .155f, .035f), tq_sat(.5f + 1.3f * v)), tq_v(.05f, .020f, .012f), tq_sat(.4f * v2 + .3f)); s->base = tq_mix(s->base, c, rust); s->metal *= 1 - rust; s->rough = tq_lerp(s->rough, .92f, rust); s->coat *= 1 - rust; s->n = tq_norm(tq_mix(s->n, tq_bump(m, tq_h_rust, p->p, n0, 2e-4f, 1), rust)); }
}
/* couro gasto: grao de celulas, tinta que sai do alto do grao e das quinas, sujeira nos sulcos */
static float tq_h_leather(const TqMat *m, TqV p) {
    const TqV q = tq_mad(p, tq_v(tq_noise(tq_mul(p, m->scale * .5f)), tq_noise(tq_mul(tq_add(p, tq_g(3)), m->scale * .5f)), tq_noise(tq_mul(tq_add(p, tq_g(7)), m->scale * .5f))), .6f / m->scale); float a, b, c, d; tq_cell(tq_mul(q, m->scale), &a, &b, NULL); tq_cell(tq_mul(q, m->scale * 2.7f), &c, &d, NULL);
    return (.75f * tq_step(-.05f, .42f, b - a) + .25f * tq_step(-.05f, .4f, d - c) + .30f * tq_fbm(tq_mul(q, m->scale * .55f), 3) + .05f) * .16f / m->scale;      /* gomos baixos e desiguais, sulcos rasos */
}
static void tq_m_leather(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const float H = tq_h_leather(m, p->p) * m->scale / .16f, n = tq_fbm(tq_mul(p->p, m->scale * .06f), 5), k = p->k, w = tq_step(.0f, .55f, 1.3f * fmaxf(k, 0) + .9f * n + .55f * m->amount - .28f), top = tq_step(.45f, 1.05f, H), cav = 1 - tq_step(.05f, .5f, H);
    s->base = tq_mul(m->base, .8f + .35f * tq_fbm(tq_mul(p->p, m->scale * .25f), 3)); s->base = tq_mix(s->base, m->c2, w * (.30f + .55f * top)); const float sc = tq_scratch(p->p, 300, m->seed) * m->amount; s->base = tq_mix(s->base, tq_mul(m->c2, 1.15f), .6f * sc); s->base = tq_mul(s->base, 1 - .42f * cav * (1 - .3f * w));
    s->rough = tq_clamp(.52f - .1f * n + .16f * w - .10f * tq_step(.35f, 1, k) + .2f * cav, .28f, .9f); s->spec = .045f; s->n = tq_bump(m, tq_h_leather, p->p, s->n, .05f / m->scale, 1.0f - .35f * tq_sat(k)); s->coat = .35f * (1 - w) * (1 - cav); s->coat_rough = .3f; s->coat_n = s->n; s->sheen = .0f;
}
/* tecido: difuso com fibras em pe */
static void tq_m_cloth(const TqMat *m, const TqPoint *p, TqSurf *s) { s->rough = fmaxf(m->rough, .65f); s->spec = .035f; s->sheen = m->amount; s->sheen_rough = .35f; s->sheen_col = tq_mix(tq_g(tq_lum(s->base) + .02f), s->base, .6f); if (m->scale > 0) s->base = tq_mul(s->base, 1 + .12f * tq_noise(tq_mul(p->p, m->scale))); }
/* olho sobre uma esfera lisa: a cornea, a iris no fundo dela, o limbo e a esclera saem todos daqui. Medidas em raios do olho */
static float tq_vein(TqV q, float rho) {      /* vasos: cristas de ruido torcido, mais fortes longe da iris */
    float v = 0; for (int l = 0; l < 3; l++) { const float f = 3.1f * (float)(1 << l); const TqV a = tq_v(q.x * f + .8f * tq_noise(tq_mul(q, 5.f * (l + 1))) + 3 * l, q.y * f + .8f * tq_noise(tq_mul(tq_add(q, tq_g(5)), 5.f * (l + 1))), q.z * f); const float r = 1 - fabsf(tq_noise(a)) * 2.2f, g = .5f + .5f * tq_noise(tq_mul(tq_add(q, tq_g(2.f + l)), 2.6f)); v += tq_step(.90f - .02f * l, 1.f, r) * g * g * 1.6f / (1 + .5f * l); } return v * tq_step(.55f, 1.0f, rho);
}
static float tq_fiber(float a, float r, float s) {      /* fibras radiais da iris, sem emenda no angulo */
    const float c = cosf(a), d = sinf(a); return .6f * tq_noise(tq_v(c * 17 + s, d * 17, r * 1.6f + s)) + .5f * tq_noise(tq_v(c * 38, d * 38 + s, r * 2.6f + .9f * tq_noise(tq_v(c * 6, d * 6, r * 4)))) + .3f * tq_noise(tq_v(c * 80, d * 80, r * 4 + s));
}
static void tq_m_eye(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const TqV z = tq_norm(p->up), P = tq_mul(tq_sub(p->p, p->c), 1 / p->r); TqV x, y; tq_basis(z, &x, &y); const TqV q = tq_loc(P, x, y, z); const float rho = q.z > 0 ? sqrtf(q.x * q.x + q.y * q.y) : 2, ri = .49f, rc = .65f, zl = sqrtf(1 - ri * ri), cz = zl - sqrtf(rc * rc - ri * ri), pup = m->amount > 0 ? m->amount : .30f;
    const float lim = tq_step(ri + .05f, ri - .055f, rho); const TqV n0 = s->n;
    /* esclera: branca de verdade so no meio; amarela e avermelha para tras; umida */
    TqV scl = tq_mix(tq_v(.80f, .765f, .72f), tq_v(.72f, .56f, .48f), tq_step(.75f, 1.15f, rho)); const float ve = tq_sat(tq_vein(q, rho)); scl = tq_mix(scl, tq_v(.52f, .075f, .05f), .8f * ve); scl = tq_mul(scl, 1 + .04f * tq_noise(tq_mul(q, 9)));
    s->base = scl; s->metal = 0; s->rough = .45f; s->spec = .02f; s->coat = 1; s->coat_ior = 1.376f; s->coat_rough = .035f; const TqV wob = tq_v(tq_noise(tq_mul(q, 16)), tq_noise(tq_mul(tq_add(q, tq_g(4)), 16)), 0); s->coat_n = tq_norm(tq_add(n0, tq_wld(tq_mul(wob, .022f * (1 - lim)), x, y, z)));
    if (lim <= 0) return;
    const float rr = fminf(rho, rc * .98f), zc = cz + sqrtf(rc * rc - rr * rr), f = rho > 1e-6f ? rr / rho : 1; const TqV nc = tq_v(q.x * f / rc, q.y * f / rc, (zc - cz) / rc), d = tq_loc(p->d, x, y, z);
    const float e = 1 / 1.376f, ci = fmaxf(-tq_dot(d, nc), .02f), ct = sqrtf(1 - e * e * (1 - ci * ci)); const TqV in = tq_norm(tq_mad(tq_mul(d, e), nc, e * ci - ct)); const float zi = zl - .055f, t = in.z < -.05f ? (zi - zc) / in.z : 0; const float ix = q.x * f + in.x * t, iy = q.y * f + in.y * t, r = sqrtf(ix * ix + iy * iy) / ri, a = atan2f(iy, ix);
    const float sd = (float)(m->seed % 101), rp = tq_sat((r - pup) / (1 - pup)), fk = 1 - .85f * tq_step(.72f, 1.02f, r), aw = a + .05f * tq_noise(tq_v(cosf(a) * 5, sinf(a) * 5, r * 3 + sd)), fb = fk * tq_fiber(aw, r, sd), fa = fk * tq_fiber(aw + .004f, r, sd), col = .30f + .05f * tq_noise(tq_v(cosf(a) * 7, sinf(a) * 7, sd)), cr = tq_step(.38f, .62f, tq_noise(tq_v(cosf(a) * 9 + sd, sinf(a) * 9, r * 7)) + .1f);      /* criptas */
    TqV iris = tq_mix(m->c2, m->base, tq_step(col - .10f, col + .14f, rp + .10f * fb)); iris = tq_mul(iris, tq_clamp(.78f + 1.15f * fb, .22f, 1.9f)); iris = tq_mul(iris, 1 - .55f * cr * tq_step(.15f, .35f, rp) * tq_step(.95f, .7f, rp)); iris = tq_mul(iris, 1 + .35f * expf(-300 * (rp - col) * (rp - col)));
    iris = tq_mul(iris, 1 - .80f * tq_step(.72f, 1.0f, r)); iris = tq_mul(iris, .35f + .65f * tq_step(0, .10f, rp)); const float pu = tq_step(pup + .012f * (1 + fb) + .010f, pup - .006f, r); iris = tq_mix(iris, tq_g(.0015f), pu); if (r > 1) iris = tq_mix(iris, tq_mul(scl, .25f), tq_step(1, 1.25f, r));
    const float sl = tq_clamp((fa - fb) * 9, -.7f, .7f); const TqV ni = tq_norm(tq_v(-.42f * ix / ri - sl * sinf(a), -.42f * iy / ri + sl * cosf(a), 1));
    s->base = tq_mix(scl, iris, lim); s->eye = lim > .5f; s->eye_n = tq_wld(ni, x, y, z); s->n = tq_norm(tq_mix(n0, tq_wld(nc, x, y, z), lim)); s->coat_n = tq_norm(tq_mix(s->coat_n, s->n, lim)); s->coat_rough = tq_lerp(.035f, .02f, lim); s->spec = 0;
}

/* ladrilho com rejunte, lado scale em metros; c2 e a cor do rejunte */
static void tq_m_tile(const TqMat *m, const TqPoint *p, TqSurf *s) {
    const TqV a = tq_v(fabsf(s->ng.x), fabsf(s->ng.y), fabsf(s->ng.z)); const float u = (a.x > a.y && a.x > a.z ? p->p.z : p->p.x) / m->scale + .5f, v = (a.y > a.x && a.y > a.z ? p->p.z : p->p.y) / m->scale + .5f, fu = u - floorf(u) - .5f, fv = v - floorf(v) - .5f, e = .5f - fmaxf(fabsf(fu), fabsf(fv)), g = tq_step(.030f, .042f, e); const uint32_t h = tq_h3((int)floorf(u), (int)floorf(v), (int)(3 * a.x + 9 * a.y + .5f));
    s->base = tq_mix(m->c2, tq_mul(m->base, .82f + .36f * (float)(h & 255) / 255.f), g); s->rough = tq_lerp(.85f, .4f, g); s->coat = .8f * g; s->coat_rough = .06f;
}
/* ---- catalogo: nome -> material pronto; c1 e c2 trocam as cores, amount e o quanto de desgaste, pupila ou ondas ---- */
typedef struct { const char *name, *help; TqMat m; } TqMatDef;
static const TqMatDef TQ_MATS[] = {
    {"plain", "matte dielectric", {NULL, {.6f, .6f, .6f}, {0}, {0}, 0, .55f}},
    {"steel", "bare steel", {NULL, {.56f, .55f, .53f}, {0}, {0}, 1, .28f}},
    {"gold", "polished gold", {NULL, {1.0f, .71f, .29f}, {0}, {0}, 1, .16f}},
    {"glass", "clear glass, ior 1.52", {tq_m_glass, {1, 1, 1}, {0}, {1.2f, .5f, .9f}, 0, .02f, 0, 0, 1.52f}},
    {"glass_frosted", "etched glass", {tq_m_glass, {1, 1, 1}, {0}, {3, 1, 1.5f}, 0, .38f, 0, 0, 1.52f}},
    {"glass_tinted", "tinted glass (absorption per metre in absorb)", {tq_m_glass, {1, 1, 1}, {0}, {3, 14, 32}, 0, .02f, 0, 0, 1.52f}},
    {"water", "water with small waves; amount = wave strength", {tq_m_water, {1, 1, 1}, {0}, {.9f, .14f, .06f}, 0, .02f, 0, 30, 1.333f}},
    {"tile", "glazed tiles, side = scale in metres", {tq_m_tile, {.36f, .60f, .66f}, {.16f, .17f, .17f}, {0}, 0, .4f, 0, .08f}},
    {"carpaint", "metallic flakes under clear coat", {tq_m_carpaint, {.55f, .035f, .02f}, {.10f, .004f, .012f}, {0}, 1, .3f, 0, 5200}},
    {"varnish", "wood under tinted varnish", {tq_m_varnish, {.50f, .24f, .085f}, {.17f, .062f, .020f}, {0}, 0, .5f, 0, 16}},
    {"worn_metal", "painted metal: worn edges, primer, steel, rust; amount = wear 0..1", {tq_m_wornmetal, {.045f, .115f, .10f}, {0}, {0}, 0, .4f, .5f, 26}},
    {"leather", "worn leather; amount = wear 0..1", {tq_m_leather, {.135f, .046f, .018f}, {.40f, .205f, .09f}, {0}, 0, .5f, .5f, 620}},
    {"cloth", "woven cloth with standing fibres; amount = fuzz 0..1", {tq_m_cloth, {.25f, .05f, .06f}, {0}, {0}, 0, .8f, .6f, 0}},
    {"eye", "wet eye on a plain sphere: refracted iris, limbus, veins; amount = pupil size", {tq_m_eye, {.09f, .17f, .22f}, {.30f, .17f, .06f}, {0}, 0, .3f, .30f, 0, 1.376f, NULL, {0}, 7}},
};
static const TqMat *tq_mat_find(const char *name) { for (size_t i = 0; i < sizeof TQ_MATS / sizeof *TQ_MATS; i++) if (!strcmp(TQ_MATS[i].name, name)) return &TQ_MATS[i].m; return NULL; }
