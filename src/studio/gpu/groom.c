/* ---------- studio/gpu/groom.c: penteado em curvas (docs/studio/hair.md) ----------
 * Um penteado e: guias (centenas, simuladas), fios (cada um com raiz, tres guias e pesos) e um estilo. O fio desenhado nao e guardado:
 * sg_expand o refaz das guias, com mechas, ondas e arrepio, na CPU aqui e na placa em shaders/expand.comp, com as mesmas contas. */
#define SG_GP 32                /* pontos de cada guia */
#define SG_NP_MAX 160           /* pontos de cada fio */
#define SG_PI 3.14159265358979f

typedef struct { int nv, nt; VwV3 *p, *n; uint32_t *ix; } SgSurf;                 /* superficie de onde o cabelo nasce e em que bate */
typedef struct { VwV3 o; float h; int n[3]; float *d; } SgSdf;                    /* distancia com sinal (dentro < 0) numa grade */
typedef struct {
    char name[24]; int comb;                /* 0 cai do repartido, 1 para tras, 2 para fora, 3 curto para a frente */
    float len, len_rnd, fade;               /* metros; variacao; fracao do comprimento na borda do cabelo */
    float lift, grav, part;                 /* o quanto levanta na raiz; peso; posicao do repartido (-1..1 da meia largura) */
    float wave_r, wave_l, flat, frizz;      /* raio e passo da onda (m); 1 = helice, 0 = onda no plano; arrepio (fracao do comprimento) */
    float vol, bend;                        /* espessura do cabelo deitado sobre a cabeca (m); raio em que o peso dobra o fio (m): maior = mais rigido */
    float clump; int per_clump;             /* forca e tamanho das mechas */
    float rad, tip;                         /* raio do fio (m) e fracao dele na ponta */
    float eu, ph, bm, bn, alpha;            /* melanina escura e clara, rugosidades, inclinacao da escama (graus) */
    int strands, guides, np;
} SgStyle;
typedef struct { float root[3]; uint32_t g01, g2, w, clump, seed; } SgStrand;     /* 32 bytes; g01/g2: guias em 16 bits; w: dois pesos em 16 bits */
typedef struct { SgStyle st; int ng, ns; float (*gp)[4]; float *glen; VwV3 *gn; SgStrand *s; int reach; VwV3 lo, hi; } SgGroom;      /* gp: ng * SG_GP pontos, w = 1/massa; reach: a grade da luz tambem cobre lo..hi (a barba, que usa os mapas do cabelo) */

static const SgStyle SG_STYLE[] = {
    /* nome      comb len   rnd  fade  lift grav part   raio   passo  flat frizz  vol    curva clump n raio_fio tip   eu    ph   bm   bn  alfa fios   guias np */
    {"straight", 0, .36f, .10f, .80f, .14f, 1.f,  .25f, .0014f, .120f, 0.f, .0060f, .018f, .024f, .54f, 40, 36e-6f, .25f, 1.6f, .30f, .22f, .30f, 2.5f, 120000, 900, 48},
    {"wavy",     0, .35f, .14f, .75f, .11f, 1.f, -.20f, .0095f, .088f, .40f, .0060f, .016f, .021f, .74f, 70, 36e-6f, .28f, .75f, .65f, .25f, .32f, 2.5f, 120000, 900, 72},
    {"curly",    0, .33f, .18f, .70f, .26f, 1.f,  .20f, .0085f, .034f, 1.f, .0060f, .023f, .026f, .95f, 190, 36e-6f, .35f, 2.6f, .30f, .28f, .35f, 2.5f, 110000, 900, 112},
    {"coily",    2, .095f, .16f, .62f, 1.0f, .04f, 9.f, .0030f, .0080f, 1.f, .060f, 0, 0, .55f, 24, 36e-6f, .50f, 6.0f, .20f, .32f, .38f, 2.5f, 130000, 700, 128},
    {"back",     1, .17f, .12f, .55f, .22f, 1.f,  9.f, .0012f, .080f, 0.f, .009f, .010f, .034f, .62f, 45, 38e-6f, .35f, 3.2f, .25f, .22f, .30f, 2.5f, 120000, 900, 40},
    {"crop",     3, .040f, .30f, .30f, .40f, .10f, 9.f, .0008f, .040f, .3f, .022f, 0, 0, .38f, 18, 38e-6f, .30f, 4.0f, .20f, .25f, .32f, 2.5f, 120000, 900, 20},
    {"fade",     2, .012f, .25f, .30f, .60f, .02f, 9.f, .0011f, .0045f, 1.f, .050f, 0, 0, .35f, 12, 38e-6f, .60f, 6.0f, .20f, .32f, .38f, 2.5f, 130000, 700, 40},
    {"braids",   0, .30f, .10f, .85f, .22f, 1.f, -.15f, .0044f, .0230f, 0.f, 0, .020f, .020f, 0, 1, 56e-6f, 1.f, 5.0f, .20f, .25f, .32f, 2.5f, 130000, 125, 28},      /* aqui raio e passo sao os da tranca; guias = trancas */
    {"none",     2, .0012f, .20f, .60f, 1.0f, .02f, 9.f, 0, .010f, 1.f, 0, 0, 0, .00f, 1, 30e-6f, .60f, 6.0f, .20f, .30f, .35f, 2.5f, 500, 64, 6},      /* careca: uns poucos fios de um milimetro */
    {"buzz",     2, .007f, .20f, .60f, 1.0f, .02f, 9.f, .0002f, .010f, 1.f, .080f, 0, 0, .00f, 1, 38e-6f, .60f, 6.0f, .20f, .30f, .35f, 2.5f, 110000, 700, 6},
};
#define SG_NSTYLE ((int)(sizeof SG_STYLE / sizeof SG_STYLE[0]))
static const SgStyle *sg_style(const char *n) { for (int i = 0; i < SG_NSTYLE; i++) if (!strcmp(SG_STYLE[i].name, n)) return &SG_STYLE[i]; return NULL; }

/* ---- sorteio: as mesmas contas em shaders/common.glsl ---- */
static uint32_t sg_hash(uint32_t v) { v = v * 747796405u + 2891336453u; v = ((v >> ((v >> 28) + 4u)) ^ v) * 277803737u; return (v >> 22) ^ v; }
static float sg_rnd(uint32_t seed, uint32_t k) { return (float)(sg_hash(seed ^ sg_hash(k)) >> 8) * (1.f / 16777216.f); }
static float sg_smooth(float a, float b, float x) { x = vw_clampf((x - a) / (b - a), 0, 1);      /* a > b inverte */ return x * x * (3 - 2 * x); }
static VwV3 sg_mix(VwV3 a, VwV3 b, float t) { return vw3_add(a, vw3_mul(vw3_sub(b, a), t)); }

/* ---- distancia ate a cabeca ---- */
static float sg_tri_dist2(VwV3 p, VwV3 a, VwV3 b, VwV3 c, float *u, float *v) {      /* ponto mais perto de um triangulo (Ericson 2004) */
    const VwV3 ab = vw3_sub(b, a), ac = vw3_sub(c, a), ap = vw3_sub(p, a); const float d1 = vw3_dot(ab, ap), d2 = vw3_dot(ac, ap); float s = 0, t = 0;
    const VwV3 bp = vw3_sub(p, b), cp = vw3_sub(p, c); const float d3 = vw3_dot(ab, bp), d4 = vw3_dot(ac, bp), d5 = vw3_dot(ab, cp), d6 = vw3_dot(ac, cp);
    const float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4;
    if (d1 <= 0 && d2 <= 0) { } else if (d3 >= 0 && d4 <= d3) s = 1; else if (d6 >= 0 && d5 <= d6) t = 1;
    else if (vc <= 0 && d1 >= 0 && d3 <= 0) s = d1 / (d1 - d3); else if (vb <= 0 && d2 >= 0 && d6 <= 0) t = d2 / (d2 - d6);
    else if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { t = (d4 - d3) / ((d4 - d3) + (d5 - d6)); s = 1 - t; }
    else { const float k = 1 / (va + vb + vc); s = vb * k; t = vc * k; }
    const VwV3 q = vw3_add(a, vw3_add(vw3_mul(ab, s), vw3_mul(ac, t))), d = vw3_sub(p, q); *u = s; *v = t; return vw3_dot(d, d);
}
/* faixa de `band` metros em volta da superficie; longe dela fora vale +band, e dentro (alcancado por varredura) -band */
static void sg_sdf_make(SgSdf *g, const SgSurf *m, VwV3 lo, VwV3 hi, float h, float band) {
    g->o = lo; g->h = h; g->n[0] = (int)((hi.x - lo.x) / h) + 2; g->n[1] = (int)((hi.y - lo.y) / h) + 2; g->n[2] = (int)((hi.z - lo.z) / h) + 2;
    const int nx = g->n[0], ny = g->n[1], nz = g->n[2]; const size_t N = (size_t)nx * ny * nz; g->d = xalloc(N, sizeof(float)); float *best = xalloc(N, sizeof(float)); int8_t *sg = xalloc(N, 1);
    for (size_t i = 0; i < N; i++) best[i] = band * band;
    for (int t = 0; t < m->nt; t++) {
        const uint32_t *ix = m->ix + (size_t)t * 3; const VwV3 a = m->p[ix[0]], b = m->p[ix[1]], c = m->p[ix[2]], l = vw3_min(a, vw3_min(b, c)), u = vw3_max(a, vw3_max(b, c));
        int r[6]; const float lo3[3] = {l.x - lo.x, l.y - lo.y, l.z - lo.z}, hi3[3] = {u.x - lo.x, u.y - lo.y, u.z - lo.z}; int skip = 0;
        for (int k = 0; k < 3; k++) { r[k] = (int)floorf((lo3[k] - band) / h); r[k + 3] = (int)ceilf((hi3[k] + band) / h); if (r[k] < 0) r[k] = 0; if (r[k + 3] > g->n[k] - 1) r[k + 3] = g->n[k] - 1; if (r[k] > r[k + 3]) skip = 1; }
        if (skip) continue;
        for (int z = r[2]; z <= r[5]; z++) for (int y = r[1]; y <= r[4]; y++) for (int x = r[0]; x <= r[3]; x++) {
            const VwV3 p = vw_v3(lo.x + x * h, lo.y + y * h, lo.z + z * h); float s, v; const float d2 = sg_tri_dist2(p, a, b, c, &s, &v); const size_t i = ((size_t)z * ny + y) * nx + x;
            if (d2 >= best[i]) continue;
            best[i] = d2; const VwV3 q = vw3_add(a, vw3_add(vw3_mul(vw3_sub(b, a), s), vw3_mul(vw3_sub(c, a), v)));
            const VwV3 n = vw3_add(vw3_mul(m->n[ix[0]], 1 - s - v), vw3_add(vw3_mul(m->n[ix[1]], s), vw3_mul(m->n[ix[2]], v))); sg[i] = vw3_dot(vw3_sub(p, q), n) < 0 ? -1 : 1;
        }
    }
    for (int z = 0; z < nz; z++) for (int y = 0; y < ny; y++) {      /* longe da faixa: o sinal do ultimo ponto conhecido na linha */
        int s = 1; for (int x = 0; x < nx; x++) { const size_t i = ((size_t)z * ny + y) * nx + x; if (sg[i]) s = sg[i]; g->d[i] = sqrtf(best[i]) * (float)s; }
    }
    free(best); free(sg);
}
static float sg_sdf_at(const SgSdf *g, VwV3 p, VwV3 *grad) {
    if (!g || !g->d) return 1;
    float f[3] = {(p.x - g->o.x) / g->h, (p.y - g->o.y) / g->h, (p.z - g->o.z) / g->h}; int c[3];
    for (int k = 0; k < 3; k++) { if (f[k] < 0 || f[k] >= (float)(g->n[k] - 1)) return 1; c[k] = (int)f[k]; f[k] -= (float)c[k]; }
    const size_t nx = (size_t)g->n[0], ny = (size_t)g->n[1]; const float *d = g->d + ((size_t)c[2] * ny + (size_t)c[1]) * nx + (size_t)c[0], *e = d + nx * ny; const float x = f[0], y = f[1], z = f[2];
#define L(a, b, t) ((a) + ((b) - (a)) * (t))
    const float a0 = L(d[0], d[1], x), a1 = L(d[nx], d[nx + 1], x), b0 = L(e[0], e[1], x), b1 = L(e[nx], e[nx + 1], x), a = L(a0, a1, y), b = L(b0, b1, y);
    if (grad) *grad = vw3_norm(vw_v3(L(L(d[1] - d[0], d[nx + 1] - d[nx], y), L(e[1] - e[0], e[nx + 1] - e[nx], y), z), L(a1 - a0, b1 - b0, z), b - a));
    return L(a, b, z);
#undef L
}
static VwV3 sg_push(const SgSdf *g, VwV3 p, float gap) { VwV3 n; const float d = sg_sdf_at(g, p, &n); return d < gap ? vw3_add(p, vw3_mul(n, gap - d)) : p; }

/* ---- onde nasce cabelo: a linha do cabelo em volta do centro da cabeca ---- */
typedef struct { VwV3 c; VwV3 r; } SgHead;      /* centro e meias medidas da cabeca (largura, altura, fundo); o rosto olha para +z */
/* graus acima da linha do cabelo (negativo fora); back: 0 na testa, 1 na nuca. Angulos: az 0 = testa, 180 = nuca */
static float sg_margin(const SgHead *h, VwV3 p, float *back) {
    const VwV3 d = vw_v3((p.x - h->c.x) / h->r.x, (p.y - h->c.y) / h->r.y, (p.z - h->c.z) / h->r.z); const float az = fabsf(atan2f(d.x, d.z)) * 180 / SG_PI, el = atan2f(d.y, sqrtf(d.x * d.x + d.z * d.z)) * 180 / SG_PI;
    static const float K[][2] = {{0, 38}, {20, 38}, {38, 36}, {54, 25}, {68, 8}, {78, 2}, {88, 8}, {104, 5}, {122, -15}, {145, -32}, {180, -37}};      /* testa, entrada, costeleta, orelha, nuca */
    float lim = K[10][1]; for (int i = 0; i < 10; i++) if (az <= K[i + 1][0]) { lim = K[i][1] + (K[i + 1][1] - K[i][1]) * sg_smooth(0, 1, (az - K[i][0]) / (K[i + 1][0] - K[i][0])); break; }
    lim += 1.1f * sinf(d.x * 23.f + 1.3f) + .8f * sinf(d.x * 51.f + d.z * 37.f) + .5f * sinf(d.x * 117.f + d.z * 71.f) - 1.f; *back = sg_smooth(80, 125, az); return el - lim;      /* a linha de verdade nao e lisa */
}
/* 0 fora, 1 dentro, entre os dois perto da borda; na nuca a borda some mais devagar que na testa */
static float sg_scalp(const SgHead *h, VwV3 p) { float b; const float m = sg_margin(h, p, &b); return sg_smooth(-3.f - 2.f * b, 3.f + 9.f * b, m); }
/* quantos fios nascem ali (0..1): a cauda e longa, poucos fios soltos bem antes de o cabelo fechar, e a borda tem falhas e pontas em varias escalas */
static float sg_density(const SgHead *h, VwV3 p) {
    float b; const VwV3 d = vw_v3((p.x - h->c.x) / h->r.x, (p.y - h->c.y) / h->r.y, (p.z - h->c.z) / h->r.z); float m = sg_margin(h, p, &b); const float f = 1 - b;
    m += f * (1.6f * sinf(d.x * 31.f + 2.f * sinf(d.y * 17.f)) + 1.3f * sinf(d.x * 67.f - d.y * 59.f + .7f) + .9f * sinf(d.x * 139.f + d.y * 113.f));
    const float e = sg_smooth(-9.f + 3.f * b, 8.f + 4.f * b, m); return e * e * (b + f * e);
}

/* corte curto: o comprimento por lugar. Inteiro no alto, maquina nos lados e na nuca */
static float sg_cut(const SgStyle *st, const SgHead *h, VwV3 p) {
    const float ly = (p.y - h->c.y) / h->r.y, lz = (p.z - h->c.z) / h->r.z;
    if (st->comb == 0) return .84f + .22f * sg_smooth(-.6f, .9f, ly);      /* o que nasce no alto percorre mais cabeca ate a barra do corte */
    if (!strcmp(st->name, "coily")) return .55f + .45f * sg_smooth(-.80f, .45f, ly);      /* redondo: mais curto junto da nuca e das orelhas */
    const int fade = !strcmp(st->name, "fade"); if (st->comb != 3 && !fade) return 1; const float k = sg_smooth(.18f, .78f, ly + .10f * sg_smooth(0, 1, lz) - .34f * sg_smooth(-.05f, -.65f, lz)); float b; const float m = sg_margin(h, p, &b), low = 1 - b * (1 - (.08f + .92f * sg_smooth(0, 46, m)));      /* a nuca e raspada em degrade */
    return low * (fade ? .55f + .45f * k : .45f + .55f * k - .06f * (1 - k) * sg_smooth(-.10f, -.60f, lz));
}

/* ---- guias ---- */
static float sg_part(const SgStyle *st, const SgHead *h, VwV3 p) {      /* distancia ate a risca, com o sinal do lado; a risca nao e reta */
    const float lx = (p.x - h->c.x) / h->r.x, lz = (p.z - h->c.z) / h->r.z; return lx - st->part * sg_smooth(-.9f, -.1f, lz) - .022f * sinf(lz * 19.f) - .012f * sinf(lz * 47.f + 1.f);
}
static VwV3 sg_comb(const SgStyle *st, const SgHead *h, VwV3 root, VwV3 n) {      /* para onde a raiz e penteada, rente a cabeca */
    const float lx = (root.x - h->c.x) / h->r.x, lz = (root.z - h->c.z) / h->r.z, ly = (root.y - h->c.y) / h->r.y; VwV3 d;
    if (st->comb == 1) d = sg_mix(vw_v3(.15f * lx, .10f, -1), vw_v3(.3f * lx, -1, -.40f), sg_smooth(-.05f, -.50f, lz));
    else if (st->comb == 2) d = n;
    else if (st->comb == 3) { const float hi = .28f * sg_smooth(.15f, -.35f, lz), k = sg_smooth(.35f + hi, .80f + .5f * hi, ly) * sg_smooth(-.62f, -.18f, lz) /* o redemoinho fica no alto; atras dele tudo cai rente */, f = sg_smooth(.15f, .60f, lz), q = sg_smooth(.0f, .75f, lx); d = sg_mix(vw_v3(0, -1, -.25f * sg_smooth(-.8f, .2f, lz)), sg_mix(vw_v3(.55f, .05f - .9f * q, .75f - .5f * q), vw_v3(.80f, .50f - 1.4f * q, -.10f - .2f * q), f), k); }      /* lados para baixo, alto para a frente e para o lado, testa para cima e para o lado */
    else {      /* repartido ate o redemoinho; dali para tras o cabelo desce em leque */
        const float s = sg_part(st, h, root), side = (s >= 0 ? 1.f : -1.f) * (.30f + .70f * sg_smooth(.02f, .35f, fabsf(s))), k = sg_smooth(.55f, 1.f, ly), f = sg_smooth(-.10f, .55f, lz), q = (1 - k) * sg_smooth(.32f, .72f, fabsf(lx));      /* junto da risca o fio corre ao longo dela antes de cair: ela fica fina */
        d = vw_v3(side * (.45f + .55f * k), -.30f - .5f * (1 - k), -.55f); d = sg_mix(d, vw_v3(side * .85f, .05f - .75f * q, -.70f + .37f * q), f); d = sg_mix(d, vw_v3(.5f * lx, -1, -.55f), sg_smooth(-.05f, -.45f, lz));
    }
    const VwV3 t = vw3_sub(d, vw3_mul(n, vw3_dot(d, n))); return st->comb == 2 ? n : vw3_norm(t);
}
/* cabelo repartido ou para tras: a guia e uma haste pesada. A cada passo a direcao vira para baixo tao depressa quanto a rigidez deixa (st->bend); perto
 * da cabeca ela se apoia na camada de baixo, a altura que essa camada tem ali (st->vol), e e atraida para ela: o peso assenta o cabelo. A
 * batida so tira a parte da direcao que entra no corpo, nunca joga o fio para fora */
static void sg_fall(const SgStyle *st, const SgHead *h, const SgSdf *sdf, VwV3 root, VwV3 n, float len, uint32_t seed, float (*o)[4]) {
    enum { SUB = 5 }; const float by = st->comb ? 1.f : 1.f - .85f * sg_smooth(.50f, .02f, fabsf(sg_part(st, h, root))) * sg_smooth(-.60f, -.20f, (root.z - h->c.z) / h->r.z);      /* junto da risca o cabelo nasce deitado: os dois lados se encontram sem degrau */
    const VwV3 comb = sg_comb(st, h, root, n); VwV3 p = root, d = vw3_norm(vw3_add(vw3_mul(n, .06f + st->lift * by), comb)); const float ds = len / ((SG_GP - 1) * SUB), side = (st->comb ? root.x - h->c.x : sg_part(st, h, root)) >= 0 ? 1.f : -1.f;
    d = vw3_norm(vw3_add(d, vw_v3((sg_rnd(seed, 1) - .5f) * .16f, (sg_rnd(seed, 2) - .5f) * .08f, (sg_rnd(seed, 3) - .5f) * .16f)));
    const float zlim = .22f + .26f * sg_rnd(seed, 4), front = root.z > h->c.z - .15f * h->r.z ? 1.f : -1.f, thick = st->vol * (.75f + .5f * sg_rnd(seed, 5)) * (.55f + .45f * by), stray = (sg_rnd(seed, 6) - .5f) * 6.f;
    for (int k = 0; k < SG_GP * SUB; k++) {
        if (k % SUB == 0) { float *q = o[k / SUB]; q[0] = p.x; q[1] = p.y; q[2] = p.z; q[3] = k / SUB < 2 ? 0.f : 1.f; }
        const float t = (float)k * ds, lx = (p.x - h->c.x) / h->r.x, ly = (p.y - h->c.y) / h->r.y, lz = (p.z - h->c.z) / h->r.z; VwV3 gn = {0, 0, 0}, a = vw_v3(0, -st->grav / st->bend * (.12f + .88f * sg_smooth(.0f, .055f, t)), 0); const float dist = sg_sdf_at(sdf, p, &gn);
        a = vw3_add(a, vw3_mul(comb, 70.f * (1 - sg_smooth(.01f, .075f, t))));      /* o pente */
        const float gap = .0025f + thick * (.45f * by * sg_smooth(0, .05f, t) + .55f * sg_smooth(0, .10f, root.y - p.y)) + (st->comb ? 0.f : .0055f * by * sg_smooth(.15f, .60f, (root.z - h->c.z) / h->r.z) * sg_smooth(.01f, .04f, t)) + .012f * sg_smooth(.85f, .30f, ly) * sg_smooth(.45f, .80f, lx * side) * sg_smooth(0, .03f, t);      /* faz ponte ate a orelha em vez de descer e saltar por cima dela */
        if (dist < .019f) {      /* mola amortecida ate a altura da camada; a borda da faixa de distancia fica de fora */
            const float w = sg_smooth(.019f, .013f, dist) * (ly > -.95f ? 1.f : 0.f), vn = vw3_dot(d, gn); a = vw3_sub(a, vw3_mul(gn, w * (vw_clampf(2600.f * (dist - gap), -14.f, 26.f) + 100.f * vn)));
        }
        if (ly < .95f && ly > -1.05f) a.z -= 95.f * vw_clampf(lz - zlim - .55f * sg_smooth(.35f, .95f, ly), 0, .6f);      /* o cabelo passa pela tempora e desce junto da orelha: o rosto fica livre, tambem de perfil */
        if (ly < -.75f) { const float w = sg_smooth(-.75f, -1.3f, ly); a.x -= side * 26.f * w * vw_clampf(lx * side - 1.02f, 0, 1); a.x += stray * w; }      /* solto, o conjunto se fecha em vez de abrir em cone */
        d = vw3_norm(vw3_add(d, vw3_mul(a, ds))); VwV3 q = vw3_add(p, vw3_mul(d, ds)), g2; const float near = .0025f + (ly < -1.f ? .5f * thick * sg_rnd(seed, 7) : 0.f), e = sg_sdf_at(sdf, q, &g2);
        if (e < near) {
            const float in = vw3_dot(d, g2); if (in < 0) d = vw3_sub(d, vw3_mul(g2, in));
            if (ly < -.95f && g2.y > .2f) { if (d.x * side > 0) d.x *= .55f; d.z += front * .30f; }      /* no ombro o cabelo cai para a frente ou para tras, nao se deita ao longo do braco */
            d = vw3_norm(d); q = vw3_add(vw3_add(p, vw3_mul(d, ds)), vw3_mul(g2, fminf(near - e, ds)));
        }
        p = q;
    }
}
static void sg_grow(const SgStyle *st, const SgHead *h, const SgSdf *sdf, VwV3 root, VwV3 n, float len, uint32_t seed, float (*o)[4]) {
    if (st->comb < 2) { sg_fall(st, h, sdf, root, n, len, seed, o); return; }
    const float lift = st->lift * (st->comb == 3 ? 1 - .92f * sg_smooth(.05f, -.45f, (root.z - h->c.z) / h->r.z) : 1.f);      /* corte curto: atras fica deitado */
    const VwV3 comb = sg_comb(st, h, root, n); VwV3 d = vw3_norm(vw3_add(vw3_mul(n, .08f + lift), vw3_mul(comb, st->comb == 2 ? .2f : 1.f))), p = root; const float step = len / (SG_GP - 1);
    d = vw3_norm(vw3_add(d, vw_v3((sg_rnd(seed, 1) - .5f) * .22f, (sg_rnd(seed, 2) - .5f) * .16f, (sg_rnd(seed, 3) - .5f) * .22f)));
    for (int k = 0; k < SG_GP; k++) {
        o[k][0] = p.x; o[k][1] = p.y; o[k][2] = p.z; o[k][3] = k < 2 ? 0.f : 1.f;
        const float t = (float)k * step, g = st->grav * vw_clampf(t / .05f, .20f, 1.f) * step * 95.f;      /* o peso vence a raiz ao longo de uns 5 cm */
        d = vw3_norm(vw3_add(vw3_mul(d, 1), vw_v3(0, -g, 0)));
        if (st->comb == 3) { VwV3 gb; const float e = sg_sdf_at(sdf, p, &gb), w = sg_smooth(.05f, -.45f, (root.z - h->c.z) / h->r.z); if (e < .019f) d = vw3_norm(vw3_sub(d, vw3_mul(gb, w * step * 70.f * sg_smooth(.003f, .008f, e)))); }      /* atras o fio curto acompanha a curva da cabeca */
        if (st->comb != 2 && t < .07f) d = vw3_norm(vw3_add(d, vw3_mul(comb, step * 45.f * (1 - t / .07f))));
        VwV3 q = vw3_add(p, vw3_mul(d, step)), gn; const float gap = fminf(.0025f, .0006f + .20f * t) + .010f * lift * vw_clampf(t / .03f, 0, 1), dist = sg_sdf_at(sdf, q, &gn);
        if (dist < gap) {
            const float in = vw3_dot(d, gn); if (in < .12f) d = vw3_norm(vw3_add(d, vw3_mul(gn, .12f - in)));      /* corre rente a pele; empurrar o ponto para fora punha o fio curto de pe */
            q = vw3_add(vw3_add(p, vw3_mul(d, step)), vw3_mul(gn, fminf(gap - dist, .3f * step)));
        }
        p = q;
    }
}
/* o fio cobre o olho, a sobrancelha ou o meio do rosto? */
static int sg_on_face(const SgHead *h, const float (*p)[4], int np) {
    int f = 0; for (int k = np / 12 + 1; k < np; k++) { const float x = fabsf(p[k][0] - h->c.x) / h->r.x, y = (p[k][1] - h->c.y) / h->r.y, z = (p[k][2] - h->c.z) / h->r.z; if (y <= -1.05f && y > -3.2f && x < .60f && z > -.25f) return 2;      /* na garganta e no decote o fio perdido parece pelo */ if (z < .25f || y < -1.05f || y > .45f) continue; if (z > .62f && y < .25f) return 2; if (y < .32f && y > -.35f && x < .72f) return 2; if (x < .66f) f = 1; }
    return f;
}
typedef struct { float cell; int n[3]; VwV3 o; int *head, *next; } SgGrid;      /* busca de vizinhos em grade */
static void sg_grid_make(SgGrid *g, const VwV3 *p, int n, float cell) {
    VwV3 lo = p[0], hi = p[0]; for (int i = 1; i < n; i++) { lo = vw3_min(lo, p[i]); hi = vw3_max(hi, p[i]); }
    g->cell = cell; g->o = lo; g->n[0] = (int)((hi.x - lo.x) / cell) + 1; g->n[1] = (int)((hi.y - lo.y) / cell) + 1; g->n[2] = (int)((hi.z - lo.z) / cell) + 1;
    const size_t N = (size_t)g->n[0] * g->n[1] * g->n[2]; g->head = xalloc(N, sizeof(int)); g->next = xalloc((size_t)n, sizeof(int)); for (size_t i = 0; i < N; i++) g->head[i] = -1;
    for (int i = 0; i < n; i++) { const size_t c = ((size_t)((p[i].z - lo.z) / cell) * g->n[1] + (size_t)((p[i].y - lo.y) / cell)) * g->n[0] + (size_t)((p[i].x - lo.x) / cell); g->next[i] = g->head[c]; g->head[c] = i; }
}
static int sg_grid_near(const SgGrid *g, const VwV3 *p, VwV3 q, int want, int *id, float *d2) {      /* os `want` mais perto; aumenta o raio ate garantir */
    const int c[3] = {(int)floorf((q.x - g->o.x) / g->cell), (int)floorf((q.y - g->o.y) / g->cell), (int)floorf((q.z - g->o.z) / g->cell)}; int k = 0; const int far = g->n[0] + g->n[1] + g->n[2];
    for (int r = 0; r <= far; r++) {
        for (int z = c[2] - r; z <= c[2] + r; z++) { if (z < 0 || z >= g->n[2]) continue; for (int y = c[1] - r; y <= c[1] + r; y++) { if (y < 0 || y >= g->n[1]) continue; for (int x = c[0] - r; x <= c[0] + r; x++) {
            if (x < 0 || x >= g->n[0] || (abs(x - c[0]) != r && abs(y - c[1]) != r && abs(z - c[2]) != r)) continue;
            for (int i = g->head[((size_t)z * g->n[1] + y) * g->n[0] + x]; i >= 0; i = g->next[i]) {
                const VwV3 e = vw3_sub(p[i], q); const float d = vw3_dot(e, e); int a = k < want ? k++ : want; if (a == want) { if (d >= d2[want - 1]) continue; a = want - 1; }
                while (a && d2[a - 1] > d) { d2[a] = d2[a - 1]; id[a] = id[a - 1]; a--; } d2[a] = d; id[a] = i;
            }
        } } }
        if (k == want && d2[want - 1] <= (float)(r * r) * g->cell * g->cell) break;
    }
    return k;
}
static void sg_grid_free(SgGrid *g) { free(g->head); free(g->next); }

typedef struct { VwV3 p, n; float edge; } SgRoot;
/* fracao do comprimento: na borda a maioria dos fios e nova, curta e fina (de 1 a 5 cm); para dentro eles crescem ate o corte */
static float sg_baby(const SgStyle *st, float edge, uint32_t seed) {
    if (sg_rnd(seed, 16) < .02f + .98f * sg_smooth(.02f, .55f, edge)) return 1;
    const float q = sg_rnd(seed, 15), len = .010f + (.012f + .045f * sg_smooth(0, .5f, edge)) * q * q; return vw_clampf(len / st->len, .03f, st->len < .06f ? .9f : .45f);
}
/* n raizes espalhadas por igual na area do couro cabeludo; `edge` rareia os fios na borda */
static int sg_roots(const SgSurf *m, const SgHead *h, int n, uint32_t seed, int edge, SgRoot *out) {
    double *cum = xalloc((size_t)m->nt + 1, sizeof *cum); double tot = 0;
    for (int t = 0; t < m->nt; t++) {
        const uint32_t *x = m->ix + (size_t)t * 3; const VwV3 a = m->p[x[0]], b = m->p[x[1]], c = m->p[x[2]]; const float w = fmaxf(fmaxf(sg_scalp(h, a), sg_density(h, a)), fmaxf(fmaxf(sg_scalp(h, b), sg_density(h, b)), fmaxf(sg_scalp(h, c), sg_density(h, c))));
        const VwV3 N = vw3_add(m->n[x[0]], vw3_add(m->n[x[1]], m->n[x[2]])), rel = vw3_sub(a, h->c);
        if (w > 0 && vw3_dot(N, rel) > 0) tot += vw3_len(vw3_cross(vw3_sub(b, a), vw3_sub(c, a)));
        cum[t] = tot;
    }
    int k = 0; if (tot > 0) for (uint32_t i = 0; k < n && i < (uint32_t)n * 24u; i++) {
        const double u = tot * fmod((double)i * 0.6180339887498949 + sg_rnd(seed, 77), 1.0); int a = 0, b = m->nt - 1; while (a < b) { const int c = (a + b) / 2; if (cum[c] > u) b = c; else a = c + 1; }
        const uint32_t *x = m->ix + (size_t)a * 3; float s = sg_rnd(seed + i, 11), t = sg_rnd(seed + i, 12); if (s + t > 1) { s = 1 - s; t = 1 - t; }
        const VwV3 p = vw3_add(vw3_mul(m->p[x[0]], 1 - s - t), vw3_add(vw3_mul(m->p[x[1]], s), vw3_mul(m->p[x[2]], t))); const float e = edge ? sg_density(h, p) : sg_scalp(h, p);
        if (e <= (edge ? .0005f : .02f) || (edge && sg_rnd(seed + i, 13) > e * .75f)) continue;
        out[k].p = p; out[k].n = vw3_norm(vw3_add(vw3_mul(m->n[x[0]], 1 - s - t), vw3_add(vw3_mul(m->n[x[1]], s), vw3_mul(m->n[x[2]], t)))); out[k++].edge = e;
    }
    free(cum); return k;
}
static void sg_groom_free(SgGroom *g) { free(g->gp); free(g->glen); free(g->gn); free(g->s); memset(g, 0, sizeof *g); }
static void sg_expand(const SgGroom *g, const float (*gp)[4], const SgSdf *sdf, int i, float (*o)[4]);
static VwV3 sg_guide_at(const SgGroom *g, const float (*gp)[4], int id, float u) {      /* deslocamento desde a raiz da guia; u em [0, SG_GP - 1] */
    const float (*p)[4] = gp + (size_t)id * SG_GP; int i = (int)u; if (i > SG_GP - 2) i = SG_GP - 2; const float t = u - (float)i; const float *a = p[i ? i - 1 : 0], *b = p[i], *c = p[i + 1], *d = p[i + 2 < SG_GP ? i + 2 : SG_GP - 1]; float o[3]; (void)g;
    for (int k = 0; k < 3; k++) { const float m0 = .5f * (c[k] - a[k]), m1 = .5f * (d[k] - b[k]), t2 = t * t, t3 = t2 * t; o[k] = (2 * t3 - 3 * t2 + 1) * b[k] + (t3 - 2 * t2 + t) * m0 + (3 * t2 - 2 * t3) * c[k] + (t3 - t2) * m1 - p[0][k]; }
    return vw_v3(o[0], o[1], o[2]);
}
static VwV3 sg_v3(const float *p) { return vw_v3(p[0], p[1], p[2]); }
/* das candidatas fica sempre a mais longe das escolhidas, o que cobre a cabeca por igual */
static int sg_spread(const SgRoot *r, int n, int want, SgRoot *o) {
    float *dd = xalloc((size_t)n + 1, sizeof(float)); for (int i = 0; i < n; i++) dd[i] = 1e9f; if (want > n) want = n;
    for (int k = 0, cur = 0; k < want; k++) { o[k] = r[cur]; dd[cur] = -1; float best = -1; for (int i = 0; i < n; i++) { if (dd[i] < 0) continue; const VwV3 v = vw3_sub(r[i].p, o[k].p); const float q = vw3_dot(v, v); if (q < dd[i]) dd[i] = q; if (dd[i] > best) { best = dd[i]; cur = i; } } } free(dd); return want;
}
/* trancas de tres pernas. O couro cabeludo e dividido em quadros; o cabelo de cada quadro corre rente a pele ate a tranca, que cai como uma guia comum.
 * Cada perna e uma fila de guias emendadas (uma guia so nao tem pontos para as voltas), e o fio e a guia mais um afastamento fixo: por isso as emendas nao aparecem */
#define SG_RIM 8
static int sg_braids(SgGroom *g, const SgStyle *st, const SgSurf *m, const SgHead *h, const SgSdf *sdf, uint32_t seed) {
    memset(g, 0, sizeof *g); g->st = *st; g->st.wave_r = 0; const int nb = st->guides; SgRoot *r = xalloc((size_t)nb * 8, sizeof *r), *B = xalloc((size_t)nb, sizeof *B); const int nr = sg_roots(m, h, nb * 8, seed, 0, r); if (nr < nb) { free(r); free(B); return 0; } sg_spread(r, nr, nb, B); free(r);
    const float rb = st->wave_r, sl = .045f; const int ns = (int)ceilf(st->len / sl), per = 3 * ns + SG_RIM + 1, M = ns * (SG_GP - 1) + 1; g->ng = nb * per; if (g->ng > 65000) { free(B); return 0; } g->gp = xalloc((size_t)g->ng * SG_GP, sizeof *g->gp); g->glen = xalloc((size_t)g->ng, 4); g->gn = xalloc((size_t)g->ng, sizeof(VwV3)); VwV3 *bp = xalloc((size_t)nb, sizeof *bp); for (int b = 0; b < nb; b++) bp[b] = B[b].p;
    SgGrid gg; sg_grid_make(&gg, bp, nb, .02f); VwV3 *C = xalloc((size_t)M, sizeof *C); float *cut = xalloc((size_t)nb, 4), *rim = xalloc((size_t)nb, 4);
    #define SG_PUT(id, k, q) do { float *o_ = g->gp[(size_t)(id) * SG_GP + (size_t)(k)]; o_[0] = (q).x; o_[1] = (q).y; o_[2] = (q).z; o_[3] = 0; } while (0)
    for (int b = 0; b < nb; b++) {
        const uint32_t sd = seed + (uint32_t)b * 7919u; int nn[2]; float dd[2]; sg_grid_near(&gg, bp, bp[b], 2, nn, dd); rim[b] = vw_clampf(sqrtf(dd[1]) * .95f, .006f, .022f);
        SgGroom one; memset(&one, 0, sizeof one); float c[SG_GP][4]; SgStyle q = *st; const float len = st->len * sg_cut(st, h, bp[b]) * (1 + st->len_rnd * (sg_rnd(sd, 21) - .5f)); sg_fall(&q, h, sdf, bp[b], B[b].n, len, sd, c); if (sg_on_face(h, (const float (*)[4])c, SG_GP)) { q.comb = 1; q.lift = .1f; sg_fall(&q, h, sdf, bp[b], B[b].n, len, sd, c); } cut[b] = len; one.gp = c; const VwV3 r0 = sg_v3(c[0]);
        for (int k = 0; k < M; k++) { const float u = (float)k / (float)(M - 1) * (SG_GP - 1); C[k] = sg_push(sdf, vw3_add(r0, sg_guide_at(&one, (const float (*)[4])c, 0, u)), rb * .95f); }
        VwV3 fr = B[b].n; const float ph = 2 * SG_PI * sg_rnd(sd, 31);
        for (int k = 0; k < M; k++) {
            const VwV3 T = vw3_norm(vw3_sub(C[k + 1 < M ? k + 1 : k], C[k ? k - 1 : 0])); fr = vw3_norm(vw3_sub(fr, vw3_mul(T, vw3_dot(fr, T)))); const VwV3 N = vw3_cross(T, fr); const float s = (float)k / (float)(M - 1) * len, ta = (1 - .30f * (s / len) * (s / len)) * sg_smooth(-.004f, .008f, s);
            for (int j = 0; j < 3; j++) { const float f = ph + 2 * SG_PI * (s / st->wave_l + (float)j / 3); const VwV3 p = vw3_add(C[k], vw3_add(vw3_mul(N, .60f * rb * ta * sinf(f)), vw3_mul(fr, .34f * rb * ta * sinf(2 * f)))); const int e = k / (SG_GP - 1), i = k % (SG_GP - 1); if (e < ns) SG_PUT(b * per + 3 * e + j, i, p); if (!i && e) SG_PUT(b * per + 3 * (e - 1) + j, SG_GP - 1, p); }
        }
        const VwV3 S = C[(int)(rb * 1.5f / len * (float)(M - 1)) + 1], t1 = vw3_norm(vw3_cross(B[b].n, fabsf(B[b].n.y) < .8f ? vw_v3(0, 1, 0) : vw_v3(1, 0, 0))), t2 = vw3_cross(B[b].n, t1);
        for (int i = 0; i <= SG_RIM; i++) {      /* do contorno do quadro (e do meio dele) ate a tranca */
            const float a = 2 * SG_PI * (float)i / SG_RIM; VwV3 p = i < SG_RIM ? vw3_add(bp[b], vw3_add(vw3_mul(t1, rim[b] * cosf(a)), vw3_mul(t2, rim[b] * sinf(a)))) : bp[b], gn; const float d = sg_sdf_at(sdf, p, &gn); if (d < .019f) p = vw3_sub(p, vw3_mul(gn, d));
            for (int k = 0; k < SG_GP; k++) { const float t = (float)k / (SG_GP - 1); SG_PUT(b * per + 3 * ns + i, k, sg_push(sdf, sg_mix(p, S, t), rb * .9f * sg_smooth(0, .7f, t))); }
        }
        for (int i = 0; i < per; i++) { g->glen[b * per + i] = i < 3 * ns ? sl : rim[b]; g->gn[b * per + i] = B[b].n; }
    }
    const int flat = st->strands / 4, per_leg = (st->strands - flat) / (nb * 3 * ns), nh = per_leg > 4 ? per_leg : 4; r = xalloc((size_t)flat + 1, sizeof *r); const int nf = sg_roots(m, h, flat, seed + 1000003u, 1, r); g->s = xalloc((size_t)nf + (size_t)nb * 3 * (size_t)ns * (size_t)nh + 1, sizeof *g->s); int n = 0;
    for (int i = 0; i < nf; i++) {
        int id[1]; float d[1]; if (!sg_grid_near(&gg, bp, r[i].p, 1, id, d)) continue; const int b = id[0]; const VwV3 t1 = vw3_norm(vw3_cross(B[b].n, fabsf(B[b].n.y) < .8f ? vw_v3(0, 1, 0) : vw_v3(1, 0, 0))), t2 = vw3_cross(B[b].n, t1), v = vw3_sub(r[i].p, bp[b]);
        float a = atan2f(vw3_dot(v, t2), vw3_dot(v, t1)) / (2 * SG_PI) * SG_RIM; if (a < 0) a += SG_RIM; int k = (int)a; if (k > SG_RIM - 1) k = SG_RIM - 1; const float f = a - (float)k, w = fminf(sqrtf(d[0]) / rim[b], 1.f), wa = w * (1 - f), wb = w * f; if (sqrtf(d[0]) > rim[b] * 1.8f) continue; const int G0 = b * per + 3 * ns;
        SgStrand *s = &g->s[n++]; s->root[0] = r[i].p.x; s->root[1] = r[i].p.y; s->root[2] = r[i].p.z; s->g01 = (uint32_t)(G0 + k) | (uint32_t)(G0 + (k + 1) % SG_RIM) << 16; s->g2 = (uint32_t)(G0 + SG_RIM) | 65535u << 16; s->w = (uint32_t)(wa * 65535.f) | (uint32_t)(wb * 65535.f) << 16;
    }
    for (int b = 0; b < nb; b++) for (int j = 0; j < 3; j++) for (int q = 0; q < nh; q++) {
        const uint32_t sd = seed + (uint32_t)(b * 3 + j) * 4099u + (uint32_t)q * 131u; const float z = 2 * sg_rnd(sd, 1) - 1, a = 2 * SG_PI * sg_rnd(sd, 2), R = rb * .50f * (.70f + .30f * sg_rnd(sd, 3)), xy = sqrtf(1 - z * z); const VwV3 off = vw_v3(R * xy * cosf(a), R * z, R * xy * sinf(a)); const int to = ns - (sg_rnd(sd, 4) < .4f);
        for (int e = 0; e < to; e++) { const int id = b * per + 3 * e + j; const float *p = g->gp[(size_t)id * SG_GP]; SgStrand *s = &g->s[n++]; s->root[0] = p[0] + off.x; s->root[1] = p[1] + off.y; s->root[2] = p[2] + off.z; s->g01 = (uint32_t)id | (uint32_t)id << 16; s->g2 = (uint32_t)id | 65535u << 16; s->w = 65535u; }
    }
    for (int i = n - 1; i > 0; i--) { const int j = (int)(sg_rnd(seed + (uint32_t)i, 41) * (float)(i + 1)) % (i + 1); const SgStrand t = g->s[i]; g->s[i] = g->s[j]; g->s[j] = t; }      /* de longe desenha-se so o comeco da lista: ela tem de cobrir tudo por igual */
    for (int i = 0; i < n; i++) { g->s[i].clump = (uint32_t)i; g->s[i].seed = sg_hash(seed + (uint32_t)i * 2654435761u); } g->ns = n; g->st.len_rnd = 0; sg_grid_free(&gg); free(C); free(cut); free(rim); free(bp); free(B); free(r); return n > 0;
}
static int sg_groom_make(SgGroom *g, const SgStyle *st, const SgSurf *m, const SgHead *h, const SgSdf *sdf, uint32_t seed) {
    if (!strcmp(st->name, "braids")) return sg_braids(g, st, m, h, sdf, seed);
    memset(g, 0, sizeof *g); g->st = *st; const int want = st->guides * 6;
    SgRoot *r = xalloc((size_t)want, sizeof *r); int n = sg_roots(m, h, want, seed, 0, r); if (n < 16) { free(r); return 0; }
    /* guias: das candidatas fica sempre a mais longe das escolhidas, o que cobre a cabeca por igual */
    float *dd = xalloc((size_t)n, sizeof(float)); for (int i = 0; i < n; i++) dd[i] = 1e9f;
    g->ng = n < st->guides ? n : st->guides; g->gp = xalloc((size_t)g->ng * SG_GP, sizeof *g->gp); g->glen = xalloc((size_t)g->ng, sizeof(float)); g->gn = xalloc((size_t)g->ng, sizeof(VwV3)); VwV3 *gr = xalloc((size_t)g->ng, sizeof *gr);
    for (int k = 0, cur = 0; k < g->ng; k++) {
        const SgRoot R = r[cur]; gr[k] = R.p; g->gn[k] = R.n; const float e = sg_smooth(0.f, 1.f, R.edge);
        g->glen[k] = st->len * sg_cut(st, h, R.p) * (st->fade + (1 - st->fade) * e) * (1 + st->len_rnd * (sg_rnd(seed + (uint32_t)k, 21) - .5f));
        sg_grow(st, h, sdf, R.p, R.n, g->glen[k], seed + (uint32_t)k * 7919u, g->gp + (size_t)k * SG_GP);
        dd[cur] = -1; float best = -1; for (int i = 0; i < n; i++) { if (dd[i] < 0) continue; const VwV3 v = vw3_sub(r[i].p, R.p); const float q = vw3_dot(v, v); if (q < dd[i]) dd[i] = q; if (dd[i] > best) { best = dd[i]; cur = i; } }
    }
    free(dd); free(r);
    r = xalloc((size_t)st->strands, sizeof *r); g->ns = sg_roots(m, h, st->strands, seed + 1000003u, 1, r); g->s = xalloc((size_t)g->ns + 1, sizeof *g->s);
    const int nc = st->per_clump > 1 ? g->ns / st->per_clump + 1 : 0; VwV3 *cr = xalloc((size_t)nc + 1, sizeof *cr); for (int i = 0; i < nc; i++) cr[i] = r[i].p;      /* os primeiros nc fios sao os centros das mechas; deles, os primeiros nm sao os das mechas grandes, que juntam as pequenas */
    const int nm = nc / 9 + (nc > 0);
    SgGrid gg, cg, mg; sg_grid_make(&gg, gr, g->ng, .012f); if (nc) { sg_grid_make(&cg, cr, nc, .006f); sg_grid_make(&mg, cr, nm, .016f); }
    VwV3 (*cd)[2] = xalloc((size_t)nc + 1, sizeof *cd);      /* para onde cada centro de mecha cai, a um quarto e a dois tercos da guia */
    for (int i = 0; i < g->ns; i++) {
        SgStrand *s = &g->s[i]; int id[4] = {0, 0, 0, 0}, ci = i; float d[4]; s->root[0] = r[i].p.x; s->root[1] = r[i].p.y; s->root[2] = r[i].p.z; s->seed = sg_hash(seed + (uint32_t)i * 2654435761u);
        const int k = sg_grid_near(&gg, gr, r[i].p, 4, id, d); float w[3] = {1, 0, 0}, sum = 0; const float R = k > 3 ? d[3] : d[k - 1] * 1.2f + 1e-12f;
        /* guias que caem para lados opostos do repartido nao se misturam: o fio iria reto pelo meio */
        const VwV3 t0 = vw3_sub(vw_v3(g->gp[id[0] * SG_GP + 9][0], g->gp[id[0] * SG_GP + 9][1], g->gp[id[0] * SG_GP + 9][2]), gr[id[0]]);
        for (int j = 0; j < 3; j++) { w[j] = j < k ? powf(vw_clampf(1 - d[j] / R, 0.001f, 1), 2) : 0; const VwV3 tj = vw3_sub(vw_v3(g->gp[id[j] * SG_GP + 9][0], g->gp[id[j] * SG_GP + 9][1], g->gp[id[j] * SG_GP + 9][2]), gr[id[j]]); w[j] *= sg_smooth(.6f, .92f, vw3_dot(vw3_norm(t0), vw3_norm(tj))); sum += w[j]; }
        s->g01 = (uint32_t)id[0] | (uint32_t)id[1] << 16; s->g2 = (uint32_t)id[2] | (uint32_t)(65535.f * sg_baby(st, r[i].edge, s->seed)) << 16;
        s->w = (uint32_t)(w[0] / sum * 65535.f + .5f) | (uint32_t)(w[1] / sum * 65535.f + .5f) << 16;
        VwV3 to[2]; for (int j = 0; j < 2; j++) { const float *q = g->gp[id[0] * SG_GP + (j ? 21 : 8)]; to[j] = vw3_norm(vw3_sub(vw_v3(q[0], q[1], q[2]), gr[id[0]])); } if (i < nc) { cd[i][0] = to[0]; cd[i][1] = to[1]; }
        if (nc && i >= nm) {      /* o centro mais perto que caia para o mesmo lado: uma mecha nunca puxa o fio por cima da risca */
            int c1[5]; float e2[5]; const int kc = sg_grid_near(i < nc ? &mg : &cg, cr, r[i].p, nm < 5 ? nm : 5, c1, e2); for (int j = 0; j < kc; j++) if (vw3_dot(to[0], cd[c1[j]][0]) > .80f && vw3_dot(to[1], cd[c1[j]][1]) > .90f) { ci = c1[j]; break; }
        }
        s->clump = (uint32_t)ci;
    }
    sg_grid_free(&gg); if (nc) { sg_grid_free(&cg); sg_grid_free(&mg); }
    if (st->comb == 0) {      /* tira o fio que mesmo assim passaria na frente do olho ou da garganta (tambem o da nuca, que da a volta no pescoco), e quase todos os do rosto; os centros das mechas ficam (sao poucos) mas encurtam */
        float (*p)[4] = xalloc((size_t)st->np, sizeof *p); int k = nc; for (int i = 0; i < g->ns; i++) { int f = 0; { sg_expand(g, (const float (*)[4])g->gp, sdf, i, p); f = sg_on_face(h, (const float (*)[4])p, st->np); } const int cut = f == 2 || (f && sg_rnd(g->s[i].seed, 17) > .002f); if (i < nc) { if (cut) g->s[i].g2 = (g->s[i].g2 & 65535u) | 1500u << 16; } else if (!cut) g->s[k++] = g->s[i]; }
        free(p); g->ns = k;
    }
    free(cd); free(cr); free(gr); free(r); return g->ns > 0;
}

/* ---- o fio desenhado, a partir das guias (igual a shaders/expand.comp) ---- */
static VwV3 sg_base(const SgGroom *g, const float (*gp)[4], const SgStrand *s, float u) {
    const float a = (float)(s->w & 65535u) / 65535.f, b = (float)(s->w >> 16) / 65535.f, c = 1 - a - b; VwV3 r = vw3_add(vw_v3(s->root[0], s->root[1], s->root[2]), vw3_mul(sg_guide_at(g, gp, (int)(s->g01 & 65535u), u), a));
    if (b > 0) r = vw3_add(r, vw3_mul(sg_guide_at(g, gp, (int)(s->g01 >> 16), u), b));
    if (c > 1e-4f) r = vw3_add(r, vw3_mul(sg_guide_at(g, gp, (int)(s->g2 & 65535u), u), c));
    return r;
}
/* np pontos: x, y, z, raio */
static void sg_expand(const SgGroom *g, const float (*gp)[4], const SgSdf *sdf, int i, float (*o)[4]) {
    const SgStyle *st = &g->st; const SgStrand *s = &g->s[i], *c = &g->s[s->clump], *m = &g->s[c->clump]; const int np = st->np; const float r1 = sg_rnd(s->seed, 1), cut = (1 - fminf(.85f, st->len_rnd * (1.1f * sg_rnd(c->seed, 12) + .6f * r1 + 2.6f * r1 * r1 * r1 * r1 * r1))) * (float)(s->g2 >> 16) / 65535.f;      /* a mecha varia, o fio varia, e poucos ficam bem mais curtos: ponta desfiada */
    const float sm = fminf(1.f, cut * 2); const int fly = sg_rnd(s->seed, 2) < .025f; const float cl = fly || s->g2 >> 16 < 29491u ? 0.f : st->clump * (.75f + .5f * sg_rnd(s->seed, 3)), fz = st->frizz * (fly ? 3.f : .35f + sg_rnd(s->seed, 4)) * st->len * sm * sm;
    const float ph0 = 2 * SG_PI * (sg_rnd(m->seed, 5) + (.30f + .30f * st->flat) * (sg_rnd(c->seed, 5) - .5f) + (.10f + .9f * (1 - st->clump)) * (sg_rnd(s->seed, 6) - .5f)), wr = st->wave_r * sm * sm * (.75f + .5f * sg_rnd(c->seed, 7)), wl = st->wave_l * (.8f + .4f * sg_rnd(m->seed, 8));
    const float by = sg_smooth(.45f, .12f, (float)(s->g2 >> 16) / 65535.f), rd = st->rad * (1 - .45f * by), zb = by * .30f * cut * st->len;      /* fio novo da borda: mais fino e menos penteado */
    const float f1 = 2 * SG_PI * sg_rnd(s->seed, 9), f2 = 2 * SG_PI * sg_rnd(s->seed, 10), f3 = 2 * SG_PI * sg_rnd(s->seed, 11);
    const VwV3 off = vw_v3(s->root[0] - c->root[0], s->root[1] - c->root[1], s->root[2] - c->root[2]), ofm = vw_v3(c->root[0] - m->root[0], c->root[1] - m->root[1], c->root[2] - m->root[2]); VwV3 prev = vw_v3(0, 0, 0), T = vw_v3(0, 1, 0), N = vw_v3(1, 0, 0); float arc = 0;
    for (int k = 0; k < np; k++) {
        const float t = (float)k / (float)(np - 1), u = t * cut * (SG_GP - 1); VwV3 p = sg_base(g, gp, s, u);
        if (cl > 0 && s->clump != (uint32_t)i) {      /* a mecha se fecha para a ponta; as pequenas se juntam nas grandes */
            const float e = vw_clampf(cl * sg_smooth(0.f, .55f, t), 0, .97f); VwV3 b = sg_base(g, gp, c, u); if (m != c) b = sg_mix(b, vw3_add(sg_base(g, gp, m, u), vw3_mul(ofm, .80f - .35f * t)), .75f * st->clump * sg_smooth(.05f, .80f, t));
            p = sg_mix(p, vw3_add(b, vw3_mul(off, .55f - .40f * t)), e);
        }
        const VwV3 e = k ? vw3_sub(p, prev) : vw3_sub(sg_base(g, gp, s, u + .25f), p), T2 = vw3_norm(e); if (k) arc += vw3_len(e);
        if (!k) N = vw3_norm(vw3_cross(T2, fabsf(T2.y) < .8f ? vw_v3(0, 1, 0) : vw_v3(1, 0, 0))); else N = vw3_norm(vw3_sub(N, vw3_mul(T2, vw3_dot(N, T2))));
        T = T2; prev = p; const VwV3 B = vw3_cross(T, N); const float ph = ph0 + 2 * SG_PI * arc / wl, r = wr * sg_smooth(.05f * (1 - st->flat), .16f + .20f * (1 - st->flat), t);
        VwV3 q = vw3_add(p, vw3_add(vw3_mul(N, r * cosf(ph)), vw3_mul(B, r * st->flat * sinf(ph))));
        const float z = fz * t + zb * t * (.4f + .6f * t); q = vw3_add(q, vw_v3(z * sinf(f1 + 7.3f * t) , z * .7f * sinf(f2 + 9.1f * t), z * sinf(f3 + 8.2f * t)));
        if (k) q = sg_push(sdf, q, .0006f + .0016f * vw_clampf(t * 8, 0, 1)); 
        o[k][0] = q.x; o[k][1] = q.y; o[k][2] = q.z; o[k][3] = rd * (1 - (1 - st->tip) * t * t * t);
    }
}

/* ---- arquivo .kgroom: cabecalho, estilo, guias em 16 bits (relativas a raiz) e fios ---- */
typedef struct { char magic[8]; uint32_t ver, ng, ns, gp, st; float scale; } SgHdr;
static int sg_groom_save(const SgGroom *g, const char *path) {
    SgHdr h = {"KGROOM1", 2, (uint32_t)g->ng, (uint32_t)g->ns, SG_GP, sizeof(SgStyle), 0}; float m = 1e-6f;
    for (int i = 0; i < g->ng * SG_GP; i++) for (int c = 0; c < 3; c++) m = fmaxf(m, fabsf(g->gp[i][c] - g->gp[i / SG_GP * SG_GP][c]));
    h.scale = m / 32767.f; FILE *f = fopen(path, "wb"); if (!f) return 0; int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(&g->st, sizeof g->st, 1, f) == 1;
    for (int k = 0; k < g->ng && ok; k++) {
        int16_t q[SG_GP][3]; const float (*p)[4] = g->gp + (size_t)k * SG_GP; const float hd[7] = {p[0][0], p[0][1], p[0][2], g->gn[k].x, g->gn[k].y, g->gn[k].z, g->glen[k]};
        for (int i = 0; i < SG_GP; i++) for (int c = 0; c < 3; c++) q[i][c] = (int16_t)lrintf((p[i][c] - p[0][c]) / h.scale);
        ok = fwrite(hd, sizeof hd, 1, f) == 1 && fwrite(q, sizeof q, 1, f) == 1;
    }
    ok = ok && fwrite(g->s, sizeof *g->s, (size_t)g->ns, f) == (size_t)g->ns; return fclose(f) == 0 && ok;
}
static int sg_groom_load(SgGroom *g, const char *path) {
    memset(g, 0, sizeof *g); FILE *f = fopen(path, "rb"); SgHdr h; if (!f) return 0;
    int ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "KGROOM1", 8) && h.ver == 2 && h.gp == SG_GP && h.st == sizeof(SgStyle) && h.ng > 0 && h.ng < 65536 && h.ns > 0 && h.ns < 2000000 && fread(&g->st, sizeof g->st, 1, f) == 1 && g->st.np >= 4 && g->st.np <= SG_NP_MAX;
    if (ok) { g->ng = (int)h.ng; g->ns = (int)h.ns; g->gp = xalloc((size_t)h.ng * SG_GP, sizeof *g->gp); g->glen = xalloc(h.ng, sizeof(float)); g->gn = xalloc(h.ng, sizeof(VwV3)); g->s = xalloc(h.ns, sizeof *g->s); }
    for (int k = 0; ok && k < g->ng; k++) {
        int16_t q[SG_GP][3]; float hd[7]; ok = fread(hd, sizeof hd, 1, f) == 1 && fread(q, sizeof q, 1, f) == 1; if (!ok) break;
        g->gn[k] = vw_v3(hd[3], hd[4], hd[5]); g->glen[k] = hd[6];
        for (int i = 0; i < SG_GP; i++) { for (int c = 0; c < 3; c++) g->gp[k * SG_GP + i][c] = hd[c] + (float)q[i][c] * h.scale; g->gp[k * SG_GP + i][3] = i < 2 || !strcmp(g->st.name, "braids") ? 0.f : 1.f; }      /* a tranca, em pedacos emendados, nao balanca */
    }
    ok = ok && fread(g->s, sizeof *g->s, h.ns, f) == h.ns;
    for (int i = 0; ok && i < g->ns; i++) ok = (g->s[i].g01 & 65535u) < h.ng && (g->s[i].g01 >> 16) < h.ng && (g->s[i].g2 & 65535u) < h.ng && g->s[i].clump < h.ns;
    fclose(f); if (!ok) sg_groom_free(g); return ok;
}
