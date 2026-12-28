/* ---------- studio/tech/core.c: base das tecnicas do estudio (docs/studio/techniques.md) ----------
 * Vetores, sorteio de baixa discrepancia, ruido, trabalho em paralelo, imagem. Unidades: metros, segundos, luz linear. */
#ifndef _WIN32                          /* no Windows as threads vem de engine/wincompat.h */
#include <pthread.h>
#endif
#define TQ_PI 3.14159265358979f
#define TQ_BIG 1e18f
typedef struct { float x, y, z; } TqV;
static inline TqV tq_v(float x, float y, float z) { return (TqV){x, y, z}; }
static inline TqV tq_g(float a) { return (TqV){a, a, a}; }
static inline TqV tq_add(TqV a, TqV b) { return (TqV){a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline TqV tq_sub(TqV a, TqV b) { return (TqV){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline TqV tq_mul(TqV a, float k) { return (TqV){a.x * k, a.y * k, a.z * k}; }
static inline TqV tq_had(TqV a, TqV b) { return (TqV){a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline TqV tq_mad(TqV a, TqV b, float k) { return (TqV){a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }      /* a + b k */
static inline float tq_dot(TqV a, TqV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline TqV tq_cross(TqV a, TqV b) { return (TqV){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float tq_len(TqV a) { return sqrtf(tq_dot(a, a)); }
static inline TqV tq_norm(TqV a) { const float l = tq_dot(a, a); return l > 1e-30f ? tq_mul(a, 1 / sqrtf(l)) : (TqV){0, 1, 0}; }
static inline TqV tq_mix(TqV a, TqV b, float t) { return tq_mad(a, tq_sub(b, a), t); }
static inline TqV tq_vmin(TqV a, TqV b) { return (TqV){fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z)}; }
static inline TqV tq_vmax(TqV a, TqV b) { return (TqV){fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z)}; }
static inline float tq_vmaxc(TqV a) { return fmaxf(a.x, fmaxf(a.y, a.z)); }
static inline float tq_lum(TqV a) { return .2126f * a.x + .7152f * a.y + .0722f * a.z; }
static inline float tq_clamp(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float tq_sat(float x) { return tq_clamp(x, 0, 1); }
static inline float tq_step(float a, float b, float x) { const float t = tq_sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }
static inline float tq_lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline TqV tq_vexp(TqV a) { return (TqV){expf(a.x), expf(a.y), expf(a.z)}; }
static inline float tq_ax(TqV a, int k) { return k == 0 ? a.x : k == 1 ? a.y : a.z; }
static void tq_basis(TqV n, TqV *t, TqV *b) {      /* Duff et al. 2017 */
    const float s = n.z >= 0 ? 1.f : -1.f, a = -1 / (s + n.z), c = n.x * n.y * a;
    *t = tq_v(1 + s * n.x * n.x * a, s * c, -s * n.x); *b = tq_v(c, s + n.y * n.y * a, -n.y);
}

/* ---- sorteio: Sobol de 2 dimensoes com embaralhamento de Owen por hash (Burley 2020); cada par de dimensoes tem o seu ---- */
typedef struct { uint32_t i, seed, dim; } TqSmp;
static inline uint32_t tq_hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }
static inline uint32_t tq_hash2(uint32_t a, uint32_t b) { return tq_hash(a ^ (tq_hash(b) + 0x9e3779b9u + (a << 6) + (a >> 2))); }
static inline uint32_t tq_rev(uint32_t x) { x = x << 16 | x >> 16; x = (x & 0x00ff00ffu) << 8 | (x & 0xff00ff00u) >> 8; x = (x & 0x0f0f0f0fu) << 4 | (x & 0xf0f0f0f0u) >> 4; x = (x & 0x33333333u) << 2 | (x & 0xccccccccu) >> 2; return (x & 0x55555555u) << 1 | (x & 0xaaaaaaaau) >> 1; }
static inline uint32_t tq_owen(uint32_t x, uint32_t s) { x = tq_rev(x); x += s; x ^= x * 0x6c50b47cu; x ^= x * 0xb82f1e52u; x ^= x * 0xc7afe638u; x ^= x * 0x8d22f6e6u; return tq_rev(x); }
static inline void tq_2d(TqSmp *s, float *a, float *b) {
    const uint32_t h = tq_hash2(s->seed, s->dim++); uint32_t i = tq_owen(s->i, h), y = 0; const uint32_t x = tq_rev(i);
    for (uint32_t v = 1u << 31; i; i >>= 1, v ^= v >> 1) if (i & 1) y ^= v;
    *a = (float)(tq_owen(x, tq_hash(h ^ 0xa511e9b3u)) >> 8) * 0x1p-24f; *b = (float)(tq_owen(y, tq_hash(h ^ 0x63d83595u)) >> 8) * 0x1p-24f;
}
static inline float tq_1d(TqSmp *s) { const uint32_t h = tq_hash2(s->seed, s->dim++); return (float)(tq_owen(tq_rev(tq_owen(s->i, h)), tq_hash(h ^ 0xa511e9b3u)) >> 8) * 0x1p-24f; }
static inline float tq_rnd(uint32_t *s) { *s = *s * 747796405u + 2891336453u; uint32_t w = ((*s >> ((*s >> 28) + 4)) ^ *s) * 277803737u; return (float)((w >> 22 ^ w) >> 8) * 0x1p-24f; }

/* ---- ruido ---- */
static inline uint32_t tq_h3(int x, int y, int z) { return tq_hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u); }
static inline float tq_grad(uint32_t h, float x, float y, float z) { h &= 15; const float u = h < 8 ? x : y, v = h < 4 ? y : h == 12 || h == 14 ? x : z; return (h & 1 ? -u : u) + (h & 2 ? -v : v); }
static float tq_noise(TqV p) {      /* Perlin 2002, em [-1, 1] */
    const float fx = floorf(p.x), fy = floorf(p.y), fz = floorf(p.z); const int X = (int)fx, Y = (int)fy, Z = (int)fz; const float x = p.x - fx, y = p.y - fy, z = p.z - fz;
    const float u = x * x * x * (x * (x * 6 - 15) + 10), v = y * y * y * (y * (y * 6 - 15) + 10), w = z * z * z * (z * (z * 6 - 15) + 10); float c[2];
    for (int k = 0; k < 2; k++) { const float a = tq_lerp(tq_grad(tq_h3(X, Y, Z + k), x, y, z - k), tq_grad(tq_h3(X + 1, Y, Z + k), x - 1, y, z - k), u), b = tq_lerp(tq_grad(tq_h3(X, Y + 1, Z + k), x, y - 1, z - k), tq_grad(tq_h3(X + 1, Y + 1, Z + k), x - 1, y - 1, z - k), u); c[k] = tq_lerp(a, b, v); }
    return tq_lerp(c[0], c[1], w);
}
static float tq_fbm(TqV p, int oct) { float a = .5f, s = 0; for (int i = 0; i < oct; i++) { s += a * tq_noise(p); p = tq_v(p.x * 2.03f + 17.1f, p.y * 2.03f + 5.7f, p.z * 2.03f + 9.3f); a *= .5f; } return s; }
/* Worley: distancia ao ponto mais proximo e ao segundo; id do primeiro */
static void tq_cell(TqV p, float *f1, float *f2, uint32_t *id) {
    const int X = (int)floorf(p.x), Y = (int)floorf(p.y), Z = (int)floorf(p.z); float a = 1e9f, b = 1e9f; uint32_t best = 0;
    for (int k = -1; k <= 1; k++) for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        const uint32_t h = tq_h3(X + i, Y + j, Z + k); const float dx = (float)(X + i) + (float)(h & 1023) / 1023.f - p.x, dy = (float)(Y + j) + (float)(h >> 10 & 1023) / 1023.f - p.y, dz = (float)(Z + k) + (float)(h >> 20 & 1023) / 1023.f - p.z, d = dx * dx + dy * dy + dz * dz;
        if (d < a) { b = a; a = d; best = h; } else if (d < b) b = d;
    }
    *f1 = sqrtf(a); *f2 = sqrtf(b); if (id) *id = best;
}

/* ---- trabalho em paralelo: no maximo 4 threads (KATANA_THREADS muda para menos) ---- */
typedef struct { void (*fn)(void *, int); void *c; int n, *next; } TqPar;
static void *tq_par_run(void *p) { TqPar *a = p; for (;;) { const int i = __atomic_fetch_add(a->next, 1, __ATOMIC_RELAXED); if (i >= a->n) return NULL; a->fn(a->c, i); } }
static void tq_par(int n, void (*fn)(void *, int), void *c) {
    const char *e = getenv("KATANA_THREADS"); int m = e ? atoi(e) : 4, next = 0, k = 0; if (m > 4 || m < 1) m = 4;
    TqPar a = {fn, c, n, &next}; pthread_t t[4]; if (n > 1) for (; k < m - 1; k++) if (pthread_create(&t[k], NULL, tq_par_run, &a)) break;
    tq_par_run(&a); while (k--) pthread_join(t[k], NULL);
}
static double tq_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

/* ---- imagem linear -> PNG ---- */
typedef struct { int w, h; TqV *c; float *z, *a; } TqImg;      /* cor linear, distancia ao longo do eixo da camera, cobertura */
static TqImg tq_img(int w, int h) { TqImg m = {w, h, xalloc((size_t)w * h, sizeof(TqV)), xalloc((size_t)w * h, 4), xalloc((size_t)w * h, 4)}; return m; }
static void tq_img_free(TqImg *m) { free(m->c); free(m->z); free(m->a); memset(m, 0, sizeof *m); }
static inline float tq_srgb(float x) { x = tq_sat(x); return x <= .0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - .055f; }
static inline float tq_linear(float x) { return x <= .04045f ? x / 12.92f : powf((x + .055f) / 1.055f, 2.4f); }
static inline TqV tq_vlinear(TqV c) { return tq_v(tq_linear(c.x), tq_linear(c.y), tq_linear(c.z)); }
static TqV tq_tone(TqV c) {      /* curva ACES, ajuste de Stephen Hill: brancos fortes perdem a cor aos poucos em vez de estourar num canal */
    const float r = .59719f * c.x + .35458f * c.y + .04823f * c.z, g = .07600f * c.x + .90834f * c.y + .01566f * c.z, b = .02840f * c.x + .13383f * c.y + .83777f * c.z;
#define TQ_RRT(v) (((v) * ((v) + .0245786f) - .000090537f) / ((v) * (.983729f * (v) + .4329510f) + .238081f))
    const float R = TQ_RRT(r), G = TQ_RRT(g), B = TQ_RRT(b);
    return tq_v(tq_sat(1.60475f * R - .53108f * G - .07367f * B), tq_sat(-.10208f * R + 1.10813f * G - .00605f * B), tq_sat(-.00327f * R - .07276f * G + 1.07602f * B));
}
/* tone: 1 = curva de filme; 0 = a cor ja esta pronta para a tela (linear) */
static int tq_img_png(const TqImg *m, const char *path, float exposure, int tone) {
    uint8_t *o = xalloc((size_t)m->w * m->h, 4);
    for (int i = 0; i < m->w * m->h; i++) {
        const TqV c = tone ? tq_tone(tq_mul(m->c[i], exposure * 1.6f)) : tq_mul(m->c[i], exposure); const float d = (float)(tq_hash((uint32_t)i) & 0xffff) / 65536.f;
        const float v[3] = {tq_srgb(c.x), tq_srgb(c.y), tq_srgb(c.z)}; for (int k = 0; k < 3; k++) o[4 * i + k] = (uint8_t)tq_clamp(v[k] * 255 + d, 0, 255); o[4 * i + 3] = 255;
    }
    const int ok = rgba_png_write(path, o, m->w, m->h); free(o); return ok;
}
