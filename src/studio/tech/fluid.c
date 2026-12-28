/* ---------- studio/tech/fluid.c: grade de densidade e temperatura, e as contas que a enchem: fumaca, fogo, nuvem (docs/studio/techniques.md) ----------
 * Fumaca e fogo: fluido sem viscosidade em grade com velocidades nas faces (Fedkiw, Stam e Jensen 2001), arrasto de MacCormack com trava
 * (Selle et al. 2008), reforco de redemoinhos, pressao por SOR vermelho e preto. Nuvem: bolhas corroidas por ruido, sem simulacao. */
typedef struct TqVol TqVol;
struct TqVol {
    int n[3]; TqV o; float h, *d, *t;               /* pontos no centro das celulas; d: densidade; t: temperatura em kelvin, so no fogo */
    float sigma; TqV albedo; float g, emit;         /* sigma: extincao por metro com d = 1; g: para onde a luz segue (HG); emit: brilho do fogo a 1500 K, por metro */
    int mb[3]; float *maj, *hot; int *hv; float *hc; int nhot; double hsum;      /* blocos de 8: maior densidade e se ha fogo; celulas quentes para sortear */
};
static void tq_vol_alloc(TqVol *v, int nx, int ny, int nz, TqV o, float h, int fire) { memset(v, 0, sizeof *v); v->n[0] = nx; v->n[1] = ny; v->n[2] = nz; v->o = o; v->h = h; const size_t n = (size_t)nx * ny * nz; v->d = xalloc(n, 4); if (fire) v->t = xalloc(n, 4); v->sigma = 1; v->albedo = tq_g(.9f); }
static void tq_vol_free(TqVol *v) { free(v->d); free(v->t); free(v->maj); free(v->hot); free(v->hv); free(v->hc); memset(v, 0, sizeof *v); }
static float tq_tri3(const float *f, const int *n, float x, float y, float z) {      /* em celulas; fora da grade: 0 */
    x -= .5f; y -= .5f; z -= .5f; if (x < -1 || y < -1 || z < -1 || x >= n[0] || y >= n[1] || z >= n[2]) return 0; const int i = (int)floorf(x), j = (int)floorf(y), k = (int)floorf(z); const float u = x - i, v = y - j, w = z - k; float s = 0;
    if (i >= 0 && j >= 0 && k >= 0 && i + 1 < n[0] && j + 1 < n[1] && k + 1 < n[2]) { const float *p = f + ((size_t)k * n[1] + j) * n[0] + i, *q = p + n[0], *r = p + (size_t)n[0] * n[1], *t = r + n[0]; return tq_lerp(tq_lerp(tq_lerp(p[0], p[1], u), tq_lerp(q[0], q[1], u), v), tq_lerp(tq_lerp(r[0], r[1], u), tq_lerp(t[0], t[1], u), v), w); }
    for (int c = 0; c < 8; c++) { const int a = i + (c & 1), b = j + (c >> 1 & 1), e = k + (c >> 2); if (a >= 0 && b >= 0 && e >= 0 && a < n[0] && b < n[1] && e < n[2]) s += f[((size_t)e * n[1] + b) * n[0] + a] * (c & 1 ? u : 1 - u) * (c & 2 ? v : 1 - v) * (c & 4 ? w : 1 - w); } return s;
}
static inline float tq_vol_d(const TqVol *v, TqV p) { const float k = 1 / v->h; return tq_tri3(v->d, v->n, (p.x - v->o.x) * k, (p.y - v->o.y) * k, (p.z - v->o.z) * k); }
/* corpo negro em RGB linear: Planck vezes as curvas do olho (ajuste de Wyman et al. 2013); 1 de luminancia a 1500 K */
static TqV tq_bb_raw(float T) { double X = 0, Y = 0, Z = 0; if (T < 500) return tq_g(0); for (int i = 0; i < 40; i++) { const double l = 385 + 9 * i, m = l * 1e-3, B = 1 / (m * m * m * m * m * (exp(14387.77 / (m * T)) - 1)); 
#define TQ_GS(a, mu, s1, s2) (a * exp(-.5 * (l - mu) * (l - mu) * (l < mu ? s1 * s1 : s2 * s2)))
        X += B * (TQ_GS(1.056, 599.8, .0264, .0323) + TQ_GS(.362, 442.0, .0624, .0374) + TQ_GS(-.065, 501.1, .0490, .0382)); Y += B * (TQ_GS(.821, 568.8, .0213, .0247) + TQ_GS(.286, 530.9, .0613, .0322)); Z += B * (TQ_GS(1.217, 437.0, .0845, .0278) + TQ_GS(.681, 459.0, .0385, .0725)); }
    return tq_vmax(tq_v((float)(3.2406 * X - 1.5372 * Y - .4986 * Z), (float)(-.9689 * X + 1.8758 * Y + .0415 * Z), (float)(.0557 * X - .2040 * Y + 1.0570 * Z)), tq_g(0)); }
static TqV tq_bb[128];      /* 500 a 3040 K, de 20 em 20 */
static void tq_bb_init(void) { static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static int done; pthread_mutex_lock(&mu); if (!done) { const float k = 1 / tq_lum(tq_bb_raw(1500)); for (int i = 0; i < 128; i++) tq_bb[i] = tq_mul(tq_bb_raw(500 + 20.f * i), k); done = 1; } pthread_mutex_unlock(&mu); }
static inline TqV tq_black(float T) { const float x = tq_clamp((T - 500) / 20, 0, 126.99f); const int i = (int)x; return tq_mix(tq_bb[i], tq_bb[i + 1], x - i); }
static void tq_vol_ready(TqVol *v) {      /* depois de mudar d ou t */
    tq_bb_init(); free(v->maj); free(v->hot); free(v->hv); free(v->hc); v->hv = NULL; v->hc = NULL; v->nhot = 0; v->hsum = 0; for (int k = 0; k < 3; k++) v->mb[k] = (v->n[k] + 7) / 8; const size_t nb = (size_t)v->mb[0] * v->mb[1] * v->mb[2]; v->maj = xalloc(nb, 4); v->hot = xalloc(nb, 4);
    for (int k = 0; k < v->n[2]; k++) for (int j = 0; j < v->n[1]; j++) for (int i = 0; i < v->n[0]; i++) { const size_t c = ((size_t)k * v->n[1] + j) * v->n[0] + i; const float d = v->d[c], t = v->t ? v->t[c] : 0; if (d <= 0 && t < 700) continue;
        for (int q = 0; q < 8; q++) { const int a = (i + (q & 1 ? 1 : -1)) >> 3, b = (j + (q & 2 ? 1 : -1)) >> 3, e = (k + (q & 4 ? 1 : -1)) >> 3; if (a < 0 || b < 0 || e < 0 || a >= v->mb[0] || b >= v->mb[1] || e >= v->mb[2]) continue; const size_t m = ((size_t)e * v->mb[1] + b) * v->mb[0] + a; v->maj[m] = fmaxf(v->maj[m], d); v->hot[m] = fmaxf(v->hot[m], t); } }      /* a interpolacao usa vizinhos: cada celula conta nos blocos ao lado */
    if (v->t && v->emit > 0) { const size_t n = (size_t)v->n[0] * v->n[1] * v->n[2]; for (int pass = 0; pass < 2; pass++) { int m = 0; double s = 0; for (size_t c = 0; c < n; c++) if (v->t[c] > 800) { const float e = tq_lum(tq_black(v->t[c])); if (e < 1e-3f) continue; if (pass) { v->hv[m] = (int)c; s += e; v->hc[m] = (float)s; } m++; } if (!pass) { v->hv = xalloc((size_t)m, 4); v->hc = xalloc((size_t)m, 4); } else { v->nhot = m; v->hsum = s; } } }
}
static int tq_vol_save(const TqVol *v, const char *path) {      /* KVOL1: cabecalho e grades em 16 bits */
    FILE *f = fopen(path, "wb"); if (!f) return 0; const size_t n = (size_t)v->n[0] * v->n[1] * v->n[2]; float m[2] = {0, 0}; for (size_t i = 0; i < n; i++) { m[0] = fmaxf(m[0], v->d[i]); if (v->t) m[1] = fmaxf(m[1], v->t[i]); } const float q[12] = {v->o.x, v->o.y, v->o.z, v->h, v->sigma, v->albedo.x, v->albedo.y, v->albedo.z, v->g, v->emit, m[0], m[1]}; fwrite("KVOL1\0\0", 1, 8, f); fwrite(v->n, 4, 3, f); fwrite(q, 4, 12, f);
    uint16_t *b = xalloc(n, 2); for (int g = 0; g < 2; g++) { const float *s = g ? v->t : v->d; if (!s || m[g] <= 0) continue; for (size_t i = 0; i < n; i++) b[i] = (uint16_t)(tq_sat(s[i] / m[g]) * 65535 + .5f); fwrite(b, 2, n, f); } free(b); const int e = ferror(f); return fclose(f) == 0 && !e;
}
static int tq_vol_load(TqVol *v, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0; char h[8]; int n[3]; float q[12]; int ok = fread(h, 1, 8, f) == 8 && !memcmp(h, "KVOL1", 6) && fread(n, 4, 3, f) == 3 && fread(q, 4, 12, f) == 12; for (int k = 0; ok && k < 3; k++) ok = n[k] > 0 && n[k] <= 2048; for (int k = 0; ok && k < 12; k++) ok = q[k] > -1e9f && q[k] < 1e9f; ok = ok && q[3] > 0 && (double)n[0] * n[1] * n[2] < 5e8; if (!ok) { fclose(f); return 0; }
    tq_vol_alloc(v, n[0], n[1], n[2], tq_v(q[0], q[1], q[2]), q[3], q[11] > 0); v->sigma = q[4]; v->albedo = tq_v(q[5], q[6], q[7]); v->g = q[8]; v->emit = q[9]; const size_t N = (size_t)n[0] * n[1] * n[2]; uint16_t *b = xalloc(N, 2); for (int g = 0; ok && g < 2; g++) { float *s = g ? v->t : v->d; if (!s || q[10 + g] <= 0) continue; ok = fread(b, 2, N, f) == N; for (size_t i = 0; i < N; i++) s[i] = b[i] * q[10 + g] / 65535; } free(b); fclose(f); if (!ok) tq_vol_free(v); return ok;
}

/* ======== fluido ======== */
typedef struct { TqV c; float r, dens, temp, fuel; TqV vel; } TqSource;
typedef struct {
    int n[3]; float h; TqV o; float *u[3], *d, *t, *f, *p, *a, *b, *w[3]; uint8_t *solid; TqSource src[8]; int nsrc; double time;
    float buoy, weight, cool, fade, swirl, burn, swell; TqV wind; uint32_t seed;      /* buoy m/s2 por kelvin; cool: esfria com T^4; fade: some por segundo; burn: combustivel por segundo; swell: expansao ao queimar */
    float dt; const float *q0; float *q1; int ax, col; double res[256]; float om;
} TqFluid;
#define TQ_CI(F, i, j, k) (((size_t)(k) * (F)->n[1] + (j)) * (F)->n[0] + (i))
static void tq_fluid_init(TqFluid *F, int nx, int ny, int nz, TqV o, float h) { memset(F, 0, sizeof *F); F->n[0] = nx; F->n[1] = ny; F->n[2] = nz; F->o = o; F->h = h; const size_t n = (size_t)nx * ny * nz; for (int k = 0; k < 3; k++) { F->u[k] = xalloc(n, 4); F->w[k] = xalloc(n, 4); } F->d = xalloc(n, 4); F->t = xalloc(n, 4); F->f = xalloc(n, 4); F->p = xalloc(n, 4); F->a = xalloc(n, 4); F->b = xalloc(n, 4); F->solid = xalloc(n, 1); F->buoy = .012f; F->weight = .3f; F->cool = 900; F->fade = .15f; F->swirl = 6; F->burn = 2.2f; F->swell = 1.5f; F->seed = 1; }
static void tq_fluid_free(TqFluid *F) { for (int k = 0; k < 3; k++) { free(F->u[k]); free(F->w[k]); } free(F->d); free(F->t); free(F->f); free(F->p); free(F->a); free(F->b); free(F->solid); memset(F, 0, sizeof *F); }
/* u[k] mora na face de baixo da celula no eixo k; interpolacao com a borda repetida */
static float tq_fl_at(const TqFluid *F, const float *q, float x, float y, float z, int ax) {
    x -= ax == 0 ? 0 : .5f; y -= ax == 1 ? 0 : .5f; z -= ax == 2 ? 0 : .5f; x = tq_clamp(x, 0, F->n[0] - 1.001f); y = tq_clamp(y, 0, F->n[1] - 1.001f); z = tq_clamp(z, 0, F->n[2] - 1.001f); const int i = (int)x, j = (int)y, k = (int)z; const float u = x - i, v = y - j, w = z - k; const float *p = q + TQ_CI(F, i, j, k), *r = p + F->n[0], *s = p + (size_t)F->n[0] * F->n[1], *t = s + F->n[0];
    return tq_lerp(tq_lerp(tq_lerp(p[0], p[1], u), tq_lerp(r[0], r[1], u), v), tq_lerp(tq_lerp(s[0], s[1], u), tq_lerp(t[0], t[1], u), v), w);
}
static inline TqV tq_fl_vel(const TqFluid *F, float x, float y, float z) { return tq_v(tq_fl_at(F, F->u[0], x, y, z, 0), tq_fl_at(F, F->u[1], x, y, z, 1), tq_fl_at(F, F->u[2], x, y, z, 2)); }
static void tq_fl_adv(void *c, int k) {      /* MacCormack: vai, volta, corrige, e nao passa dos vizinhos */
    TqFluid *F = c; const float *q = F->q0; float *o = F->q1; const float s = F->dt / F->h, ox = F->ax == 0 ? 0 : .5f, oy = F->ax == 1 ? 0 : .5f, oz = F->ax == 2 ? 0 : .5f;
    for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) {
        const float x = i + ox, y = j + oy, z = k + oz; TqV v = tq_fl_vel(F, x, y, z); const size_t id = TQ_CI(F, i, j, k); if (F->ax < 0 && q[id] == 0 && tq_dot(v, v) * s * s < 1e-6f) { o[id] = 0; continue; } v = tq_fl_vel(F, x - .5f * s * v.x, y - .5f * s * v.y, z - .5f * s * v.z); const float X = x - s * v.x, Y = y - s * v.y, Z = z - s * v.z; const float a = tq_fl_at(F, q, X, Y, Z, F->ax);
        v = tq_fl_vel(F, X, Y, Z); const float b = tq_fl_at(F, q, X + s * v.x, Y + s * v.y, Z + s * v.z, F->ax); float r = a + .5f * (q[id] - b);
        const int I = (int)tq_clamp(X - ox, 0, F->n[0] - 2.f), J = (int)tq_clamp(Y - oy, 0, F->n[1] - 2.f), K = (int)tq_clamp(Z - oz, 0, F->n[2] - 2.f); float lo = 1e30f, hi = -1e30f; for (int e = 0; e < 8; e++) { const float w = q[TQ_CI(F, I + (e & 1), J + (e >> 1 & 1), K + (e >> 2))]; lo = fminf(lo, w); hi = fmaxf(hi, w); } o[id] = r < lo || r > hi ? a : r;
    }
}
static void tq_fl_force(void *c, int k) {
    TqFluid *F = c; const float dt = F->dt;
    for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) {
        const size_t id = TQ_CI(F, i, j, k); const float x = i + .5f, y = j + .5f, z = k + .5f;
        for (int s = 0; s < F->nsrc; s++) { const TqSource *q = &F->src[s]; const TqV p = tq_sub(tq_mad(F->o, tq_v(x, y, z), F->h), q->c); const float l = tq_len(p) / q->r; if (l > 1.6f) continue; const float n = tq_fbm(tq_v(p.x / q->r * 2.2f, p.y / q->r * 2.2f - (float)F->time * 5, p.z / q->r * 2.2f + (float)F->seed * 7 + s * 11), 3), w = tq_step(1.1f, .55f, l + .9f * n); if (w <= 0) continue; const float r = 1 - expf(-dt * 18 * w); F->d[id] += (fmaxf(F->d[id], q->dens) - F->d[id]) * r; F->t[id] += (fmaxf(F->t[id], q->temp) - F->t[id]) * r; F->f[id] += (fmaxf(F->f[id], q->fuel) - F->f[id]) * r; for (int e = 0; e < 3; e++) F->u[e][id] += (tq_ax(q->vel, e) - F->u[e][id]) * r * .5f; }
        if (F->f[id] > 0) { const float q = fminf(F->f[id], F->burn * dt * (.3f + F->f[id])); F->f[id] -= q; F->t[id] = fminf(F->t[id] + q * 2600, 2050); F->d[id] += q * .28f; F->b[id] = q / dt * F->swell; } else F->b[id] = 0;
        const float T = F->t[id] / 1000; F->t[id] = fmaxf(F->t[id] - dt * (F->cool * T * T * T * T * .55f + 130 * T), 0); F->d[id] *= 1 - F->fade * dt; if (F->d[id] < 1e-5f) F->d[id] = 0; if (F->t[id] < 1) F->t[id] = 0;
        if (j) F->u[1][id] += dt * .5f * (F->buoy * (F->t[id] + F->t[id - F->n[0]]) - F->weight * (F->d[id] + F->d[id - F->n[0]]));
        F->u[0][id] += dt * F->wind.x; F->u[2][id] += dt * F->wind.z;
    }
}
static void tq_fl_curl(void *c, int k) {      /* redemoinho no centro da celula */
    TqFluid *F = c; const float s = .5f / F->h; if (!k || k == F->n[2] - 1) return; const size_t dx = 1, dy = F->n[0], dz = (size_t)F->n[0] * F->n[1];
    for (int j = 1; j < F->n[1] - 1; j++) for (int i = 1; i < F->n[0] - 1; i++) { const size_t q = TQ_CI(F, i, j, k); const float *u = F->u[0], *v = F->u[1], *w = F->u[2]; F->w[0][q] = s * (w[q + dy] - w[q - dy] - v[q + dz] + v[q - dz]); F->w[1][q] = s * (u[q + dz] - u[q - dz] - w[q + dx] + w[q - dx]); F->w[2][q] = s * (v[q + dx] - v[q - dx] - u[q + dy] + u[q - dy]); }
}
static void tq_fl_swirl(void *c, int k) {
    TqFluid *F = c; if (k < 2 || k > F->n[2] - 3) return; const size_t dy = F->n[0], dz = (size_t)F->n[0] * F->n[1];
#define TQ_WL(q) sqrtf(F->w[0][q] * F->w[0][q] + F->w[1][q] * F->w[1][q] + F->w[2][q] * F->w[2][q])
    for (int j = 2; j < F->n[1] - 2; j++) for (int i = 2; i < F->n[0] - 2; i++) { const size_t q = TQ_CI(F, i, j, k); if (F->d[q] <= 0 && F->t[q] <= 0) continue; const TqV g = tq_v(TQ_WL(q + 1) - TQ_WL(q - 1), TQ_WL(q + dy) - TQ_WL(q - dy), TQ_WL(q + dz) - TQ_WL(q - dz)); const float l = tq_len(g); if (l < 1e-6f) continue; const TqV fo = tq_mul(tq_cross(tq_mul(g, 1 / l), tq_v(F->w[0][q], F->w[1][q], F->w[2][q])), F->swirl * F->h * F->dt); F->u[0][q] += fo.x; F->u[1][q] += fo.y; F->u[2][q] += fo.z; }
}
static void tq_fl_div(void *c, int k) { TqFluid *F = c; const size_t dy = F->n[0], dz = (size_t)F->n[0] * F->n[1]; for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) { const size_t q = TQ_CI(F, i, j, k); if (F->solid[q]) { F->a[q] = 0; continue; } const float x = i + 1 < F->n[0] ? F->u[0][q + 1] : F->u[0][q], y = j + 1 < F->n[1] ? F->u[1][q + dy] : F->u[1][q], z = k + 1 < F->n[2] ? F->u[2][q + dz] : F->u[2][q]; F->a[q] = -(x - F->u[0][q] + y - F->u[1][q] + z - F->u[2][q]) * F->h + F->b[q] * F->h * F->h; } }
static void tq_fl_sor(void *c, int k) {      /* p = 0 fora (aberto), parede no chao e nos solidos */
    TqFluid *F = c; const size_t dy = F->n[0], dz = (size_t)F->n[0] * F->n[1]; float *p = F->p;
    for (int j = 0; j < F->n[1]; j++) for (int i = (j + k + F->col) & 1; i < F->n[0]; i += 2) { const size_t q = TQ_CI(F, i, j, k); if (F->solid[q]) continue; float s = 0; int n = 6; if (i && !F->solid[q - 1]) s += p[q - 1]; else if (i) n--; if (i + 1 < F->n[0]) { if (!F->solid[q + 1]) s += p[q + 1]; else n--; } if (j && !F->solid[q - dy]) s += p[q - dy]; else n--; if (j + 1 < F->n[1]) { if (!F->solid[q + dy]) s += p[q + dy]; else n--; } if (k && !F->solid[q - dz]) s += p[q - dz]; else if (k) n--; if (k + 1 < F->n[2]) { if (!F->solid[q + dz]) s += p[q + dz]; else n--; } if (n) p[q] += F->om * ((s + F->a[q]) / n - p[q]); }
}
static void tq_fl_proj(void *c, int k) {
    TqFluid *F = c; const size_t dy = F->n[0], dz = (size_t)F->n[0] * F->n[1]; const float s = 1 / F->h, *p = F->p;
    for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) { const size_t q = TQ_CI(F, i, j, k); const int S = F->solid[q]; F->u[0][q] = i && (S || F->solid[q - 1]) ? 0 : F->u[0][q] - s * (p[q] - (i ? p[q - 1] : 0)); F->u[1][q] = !j || S || F->solid[q - dy] ? 0 : F->u[1][q] - s * (p[q] - p[q - dy]); F->u[2][q] = k && (S || F->solid[q - dz]) ? 0 : F->u[2][q] - s * (p[q] - (k ? p[q - dz] : 0)); if (S) { F->d[q] = 0; F->t[q] = 0; F->f[q] = 0; } }
}
static void tq_fluid_ball(TqFluid *F, TqV c, float r) { for (int k = 0; k < F->n[2]; k++) for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) if (tq_len(tq_sub(tq_mad(F->o, tq_v(i + .5f, j + .5f, k + .5f), F->h), c)) < r) F->solid[TQ_CI(F, i, j, k)] = 1; }
static void tq_fluid_step(TqFluid *F, float dt) {
    F->dt = dt; float *old[3]; const int nz = F->n[2]; tq_par(nz, tq_fl_force, F); if (F->swirl > 0) { tq_par(nz, tq_fl_curl, F); tq_par(nz, tq_fl_swirl, F); }
    tq_par(nz, tq_fl_div, F); const int m = F->n[0] > F->n[1] ? (F->n[0] > nz ? F->n[0] : nz) : (F->n[1] > nz ? F->n[1] : nz); F->om = 2 / (1 + sinf(TQ_PI / m)); if (F->om > 1.93f) F->om = 1.93f; for (int it = 0; it < 45; it++) for (F->col = 0; F->col < 2; F->col++) tq_par(nz, tq_fl_sor, F); tq_par(nz, tq_fl_proj, F);
    float *sc[3] = {F->d, F->t, F->f}; for (int e = 0; e < 3; e++) { F->ax = -1; F->q0 = sc[e]; F->q1 = F->a; tq_par(nz, tq_fl_adv, F); float *z = F->a; F->a = sc[e]; sc[e] = z; } F->d = sc[0]; F->t = sc[1]; F->f = sc[2];
    for (int e = 0; e < 3; e++) { F->ax = e; F->q0 = F->u[e]; F->q1 = F->w[e]; tq_par(nz, tq_fl_adv, F); } for (int e = 0; e < 3; e++) { old[e] = F->u[e]; F->u[e] = F->w[e]; F->w[e] = old[e]; memset(F->w[e], 0, (size_t)F->n[0] * F->n[1] * nz * 4); } F->time += dt;
}
static void tq_fluid_vol(const TqFluid *F, TqVol *v, int fire) { tq_vol_alloc(v, F->n[0], F->n[1], F->n[2], F->o, F->h, fire); const size_t n = (size_t)F->n[0] * F->n[1] * F->n[2]; memcpy(v->d, F->d, n * 4); for (int k = 0; k < F->n[2]; k++) for (int j = 0; j < F->n[1]; j++) for (int i = 0; i < F->n[0]; i++) { int e = i < k ? i : k; const int x = F->n[0] - 1 - i, y = F->n[1] - 1 - j, z = F->n[2] - 1 - k; if (x < e) e = x; if (y < e) e = y; if (z < e) e = z; if (e < 12) v->d[TQ_CI(F, i, j, k)] *= tq_step(0, 12, (float)e); }      /* a borda da grade some aos poucos, sem corte reto */
    if (fire) memcpy(v->t, F->t, n * 4); }

/* ======== nuvem de bom tempo: base reta, topo em couve-flor. size: largura em metros ======== */
typedef struct { TqVol *v; TqV b[96]; float r[96]; int nb; float base, unit; uint32_t seed; } TqCloudJob;
static void tq_cloud_job(void *c, int k) {
    TqCloudJob *J = c; TqVol *v = J->v; const float u = J->unit;
    for (int j = 0; j < v->n[1]; j++) for (int i = 0; i < v->n[0]; i++) {
        const TqV p = tq_mad(v->o, tq_v(i + .5f, j + .5f, k + .5f), v->h); float s = 1e9f; for (int q = 0; q < J->nb; q++) { const float d = tq_len(tq_sub(p, J->b[q])) - J->r[q], h = tq_sat(.5f + .5f * (s - d) / (.10f * u)); s = tq_lerp(s, d, h) - .10f * u * h * (1 - h); } if (s > .22f * u) continue;
        const TqV z = tq_mad(tq_v(p.x / u, p.y / u, p.z / u), tq_v(tq_noise(tq_mul(p, 3 / u)), tq_noise(tq_mul(tq_add(p, tq_g(u)), 3 / u)), tq_noise(tq_mul(tq_add(p, tq_g(2 * u)), 3 / u))), .10f); float n = 0, a = .5f, f = 4.5f; for (int o = 0; o < 6; o++) { float f1, f2; tq_cell(tq_add(tq_mul(z, f), tq_g((float)J->seed * 3.1f + o * 5)), &f1, &f2, NULL); n += a * (1 - 1.35f * f1); a *= .56f; f *= 2.07f; }      /* bolhas de bolhas */
        const float up = tq_step(-.02f, .35f, (p.y - J->base) / u); s -= u * (.10f + .20f * up) * (n - .10f); s = fmaxf(s, (J->base - p.y) + .035f * u * tq_fbm(tq_mul(p, 5 / u), 4)); const float d = tq_step(0, -.016f * u, s); v->d[((size_t)k * v->n[1] + j) * v->n[0] + i] = d * (.35f + .65f * tq_step(0, .5f, (p.y - J->base) / u));
    }
}
static void tq_vol_cloud(TqVol *v, float size, int n, uint32_t seed) {
    const float h = size * 1.25f / n; tq_vol_alloc(v, n, (int)(n * .72f), (int)(n * .8f), tq_v(-.5f * n * h, -.06f * size, -.4f * n * h), h, 0); TqCloudJob J = {.v = v, .unit = size, .base = 0, .seed = seed}; uint32_t r = tq_hash(seed); J.nb = 96; float hx[6], hz[6], hh[6]; for (int i = 0; i < 6; i++) { hx[i] = -.36f + .144f * i + .06f * (tq_rnd(&r) - .5f); hz[i] = .20f * (tq_rnd(&r) - .5f); hh[i] = .34f * expf(-hx[i] * hx[i] / .05f) * (.7f + .5f * tq_rnd(&r)) + .03f; }      /* seis torres de alturas diferentes, com bolhas empilhadas e menores no alto */
    for (int i = 0; i < J.nb; i++) { const int k = i % 6; const float a = tq_rnd(&r) * 2 * TQ_PI, up = tq_rnd(&r), q = sqrtf(tq_rnd(&r)) * (1 - .55f * up), x = hx[k] + q * cosf(a) * .15f, z = hz[k] + q * sinf(a) * .15f, y = hh[k] * up; J.r[i] = size * (.035f + .17f * hh[k] - .10f * hh[k] * up) * (.65f + .7f * tq_rnd(&r)); J.b[i] = tq_v(x * size, fmaxf(y * size, .3f * J.r[i]), z * size); }
    v->sigma = 95.f / size; v->albedo = tq_g(.9995f); v->g = .82f; tq_par(v->n[2], tq_cloud_job, &J);
}
