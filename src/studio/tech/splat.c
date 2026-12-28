/* ---------- studio/tech/splat.c: manchas gaussianas (docs/studio/techniques.md) ----------
 * Kerbl et al. 2023: cada mancha e uma gaussiana em 3D com cor que muda com a vista (harmonicos esfericos ate grau 3). Le o .ply que as
 * ferramentas de captura gravam (e nuvem de pontos comum), desenha projetando cada uma (Zwicker 2001) e misturando da frente para tras em
 * ladrilhos. Tambem faz manchas de uma cena do estudio (para o longe), com a luz ja dentro. As cores vivem em sRGB, como nos arquivos. */
typedef struct { TqV p; float q[4], s[3], a; } TqSplat;      /* q: w x y z; s: desvios em metros; a: opacidade */
typedef struct { int n, deg; TqSplat *s; float *sh; } TqSplats;      /* sh: n * (deg+1)^2 * 3, cor junta por coeficiente */
static int tq_shn(int deg) { return (deg + 1) * (deg + 1); }
static void tq_splats_free(TqSplats *g) { free(g->s); free(g->sh); memset(g, 0, sizeof *g); }
static void tq_sh_basis(TqV d, int deg, float *b) {      /* reais, com os sinais usados pelos arquivos de captura */
    const float x = d.x, y = d.y, z = d.z; b[0] = .28209479f; if (deg < 1) return; b[1] = -.48860251f * y; b[2] = .48860251f * z; b[3] = -.48860251f * x; if (deg < 2) return;
    b[4] = 1.09254843f * x * y; b[5] = -1.09254843f * y * z; b[6] = .94617470f * z * z - .31539157f; b[7] = -1.09254843f * x * z; b[8] = .54627422f * (x * x - y * y); if (deg < 3) return;
    b[9] = -.59004359f * y * (3 * x * x - y * y); b[10] = 2.89061144f * x * y * z; b[11] = -.45705280f * y * (5 * z * z - 1); b[12] = .37317633f * z * (5 * z * z - 3); b[13] = -.45705280f * x * (5 * z * z - 1); b[14] = 1.44530572f * z * (x * x - y * y); b[15] = -.59004359f * x * (x * x - 3 * y * y);
}

/* ======== .ply ======== */
static int tq_ply_type(const char *t) { static const char *N[] = {"char", "uchar", "short", "ushort", "int", "uint", "float", "double", "int8", "uint8", "int16", "uint16", "int32", "uint32", "float32", "float64"}; for (int i = 0; i < 16; i++) if (!strcmp(t, N[i])) return i % 8 + 1; return 0; }
static double tq_ply_num(const uint8_t *p, int t, int be) {
    static const int Z[] = {0, 1, 1, 2, 2, 4, 4, 4, 8}; uint8_t b[8]; const int n = Z[t]; for (int i = 0; i < n; i++) b[i] = p[be ? n - 1 - i : i];
    switch (t) { case 1: return (int8_t)b[0]; case 2: return b[0]; case 3: { int16_t v; memcpy(&v, b, 2); return v; } case 4: { uint16_t v; memcpy(&v, b, 2); return v; } case 5: { int32_t v; memcpy(&v, b, 4); return v; } case 6: { uint32_t v; memcpy(&v, b, 4); return v; }
        case 7: { uint32_t u; float v; memcpy(&u, b, 4); if ((u >> 23 & 255) == 255) return 0; memcpy(&v, b, 4); return v; } default: { uint64_t u; double v; memcpy(&u, b, 8); if ((u >> 52 & 2047) == 2047) return 0; memcpy(&v, b, 8); return v; } }
}
enum { TQ_PX, TQ_PY, TQ_PZ, TQ_PO, TQ_PS, TQ_PQ = TQ_PS + 3, TQ_PD = TQ_PQ + 4, TQ_PR = TQ_PD + 3, TQ_PC = TQ_PR + 45, TQ_PN = TQ_PC + 3 };
static int tq_ply_slot(const char *n) {
    static const struct { const char *n; int s; } S[] = {{"x", TQ_PX}, {"y", TQ_PY}, {"z", TQ_PZ}, {"opacity", TQ_PO}, {"red", TQ_PC}, {"green", TQ_PC + 1}, {"blue", TQ_PC + 2}, {"r", TQ_PC}, {"g", TQ_PC + 1}, {"b", TQ_PC + 2}}; for (size_t i = 0; i < sizeof S / sizeof *S; i++) if (!strcmp(n, S[i].n)) return S[i].s; int k;
    if (sscanf(n, "scale_%d", &k) == 1 && k >= 0 && k < 3) return TQ_PS + k; if (sscanf(n, "rot_%d", &k) == 1 && k >= 0 && k < 4) return TQ_PQ + k; if (sscanf(n, "f_dc_%d", &k) == 1 && k >= 0 && k < 3) return TQ_PD + k; if (sscanf(n, "f_rest_%d", &k) == 1 && k >= 0 && k < 45) return TQ_PR + k; return -1;
}
static void tq_cloud_size(TqSplats *g) {      /* nuvem de pontos sem tamanho: a distancia media dos 3 vizinhos, por uma grade */
    TqV lo = tq_g(1e9f), hi = tq_g(-1e9f); for (int i = 0; i < g->n; i++) { lo = tq_vmin(lo, g->s[i].p); hi = tq_vmax(hi, g->s[i].p); } const TqV e = tq_sub(hi, lo); const float A = 2 * (e.x * e.y + e.y * e.z + e.z * e.x), c = fmaxf(sqrtf(fmaxf(A, 1e-12f) / g->n) * 2, 1e-6f);
    uint32_t cap = 1024; while (cap < (uint32_t)g->n) cap *= 2; int *hd = xalloc(cap, 4), *nx = xalloc((size_t)g->n, 4); for (uint32_t i = 0; i < cap; i++) hd[i] = -1;
#define TQ_CC(v, l) (int)floorf(((v) - (l)) / c)
    for (int i = 0; i < g->n; i++) { const TqV p = g->s[i].p; const uint32_t h = tq_h3(TQ_CC(p.x, lo.x), TQ_CC(p.y, lo.y), TQ_CC(p.z, lo.z)) & (cap - 1); nx[i] = hd[h]; hd[h] = i; }
    for (int i = 0; i < g->n; i++) { const TqV p = g->s[i].p; float d[3] = {c * c, c * c, c * c}; int seen = 0; for (int k = 0; k < 27; k++) for (int j = hd[tq_h3(TQ_CC(p.x, lo.x) + k % 3 - 1, TQ_CC(p.y, lo.y) + k / 3 % 3 - 1, TQ_CC(p.z, lo.z) + k / 9 - 1) & (cap - 1)]; j >= 0 && seen < 4000; j = nx[j], seen++) if (j != i) { const TqV q = tq_sub(g->s[j].p, p); const float r = tq_dot(q, q); if (r < d[0]) { d[2] = d[1]; d[1] = d[0]; d[0] = r; } else if (r < d[1]) { d[2] = d[1]; d[1] = r; } else if (r < d[2]) d[2] = r; } const float s = fmaxf((sqrtf(d[0]) + sqrtf(d[1]) + sqrtf(d[2])) / 3 * .6f, 1e-7f); for (int k = 0; k < 3; k++) g->s[i].s[k] = s; }
    free(hd); free(nx);
}
static int tq_splats_load(TqSplats *g, const char *path, char *err, size_t cap) {
    memset(g, 0, sizeof *g); int64_t sz = 0; const uint8_t *b = map_file(path, &sz); if (!b) { snprintf(err, cap, "cannot open %s", path); return 0; }
    static const int Z[] = {0, 1, 1, 2, 2, 4, 4, 4, 8}; int fmt = -1, in_v = 0, before = 0, np = 0, ok = 0, slot[256], type[256], off[256], stride = 0; long nv = -1; uint64_t have[2] = {0}; const char *p = (const char *)b, *end = p + sz; char ln[512];
    if (sz < 10 || memcmp(b, "ply", 3)) { snprintf(err, cap, "%s is not a .ply file", path); goto out; }
    for (;;) {
        size_t l = 0; while (p < end && *p != '\n') { if (l < sizeof ln - 1 && *p != '\r') ln[l++] = *p; p++; } if (p >= end) { snprintf(err, cap, "%s: the header has no end", path); goto out; } p++; ln[l] = 0; char a[64], c[64], d[64]; long k;
        if (!strcmp(ln, "end_header")) break;
        if (sscanf(ln, "format %63s", a) == 1) fmt = !strcmp(a, "ascii") ? 0 : !strcmp(a, "binary_little_endian") ? 1 : !strcmp(a, "binary_big_endian") ? 2 : -1;
        else if (sscanf(ln, "element %63s %ld", a, &k) == 2) { in_v = !strcmp(a, "vertex"); if (in_v) nv = k; else if (nv < 0 && k > 0) before = 1; }
        else if (in_v && sscanf(ln, "property %63s %63s %63s", a, c, d) >= 2) { const int t = tq_ply_type(a); if (!t || np >= 256) { snprintf(err, cap, "%s: unsupported vertex property: %.100s", path, ln); goto out; } type[np] = t; off[np] = stride; stride += Z[t]; slot[np] = tq_ply_slot(c); if (slot[np] >= 0) have[slot[np] >> 6] |= 1ull << (slot[np] & 63); np++; }
    }
#define TQ_HAVE(s) (have[(s) >> 6] >> ((s) & 63) & 1)
    if (fmt < 0 || before || nv < 1 || nv > 200000000L || !TQ_HAVE(TQ_PX) || !TQ_HAVE(TQ_PY) || !TQ_HAVE(TQ_PZ)) { snprintf(err, cap, "%s: no vertex list with x, y and z was found", path); goto out; }
    if (fmt ? (double)nv * stride > (double)(end - p) : (double)nv * np * 2 > (double)(end - p) + 1) { snprintf(err, cap, "%s is cut short: %ld points announced", path, nv); goto out; }
    { const int gs = TQ_HAVE(TQ_PS) && TQ_HAVE(TQ_PQ), rest = TQ_HAVE(TQ_PR + 44) ? 45 : TQ_HAVE(TQ_PR + 23) ? 24 : TQ_HAVE(TQ_PR + 8) ? 9 : 0, dc = (int)TQ_HAVE(TQ_PD), op = (int)TQ_HAVE(TQ_PO); g->deg = rest == 45 ? 3 : rest == 24 ? 2 : rest == 9 ? 1 : 0; const int K = tq_shn(g->deg); int cu = 0; for (int i = 0; i < np; i++) if (slot[i] == TQ_PC && type[i] <= 2) cu = 1;
        g->s = xalloc((size_t)nv, sizeof *g->s); g->sh = xalloc((size_t)nv * K * 3, 4);
        for (long i = 0; i < nv; i++) {
            float v[TQ_PN]; memset(v, 0, sizeof v); for (int k = 0; k < np; k++) { double x; if (fmt) x = tq_ply_num((const uint8_t *)p + off[k], type[k], fmt == 2); else { char t[64]; int l = 0; while (p < end && isspace((unsigned char)*p)) p++; while (p < end && !isspace((unsigned char)*p) && l < 63) t[l++] = *p++; t[l] = 0; x = strtod(t, NULL); if (!(x > -1e30 && x < 1e30)) x = 0; } if (slot[k] >= 0) v[slot[k]] = (float)x; } if (fmt) p += stride;
            TqSplat *s = &g->s[g->n]; float *h = g->sh + (size_t)g->n * K * 3; s->p = tq_v(v[TQ_PX], v[TQ_PY], v[TQ_PZ]); s->a = op ? 1 / (1 + expf(-tq_clamp(v[TQ_PO], -30, 30))) : .9f; if (s->a < 1 / 512.f || fabsf(s->p.x) > 1e8f || fabsf(s->p.y) > 1e8f || fabsf(s->p.z) > 1e8f) continue;
            float l = 0; for (int k = 0; k < 4; k++) l += v[TQ_PQ + k] * v[TQ_PQ + k]; l = l > 1e-20f ? 1 / sqrtf(l) : 0; for (int k = 0; k < 4; k++) s->q[k] = l > 0 ? v[TQ_PQ + k] * l : k == 0; for (int k = 0; k < 3; k++) s->s[k] = gs ? expf(tq_clamp(v[TQ_PS + k], -30, 12)) : 0;
            for (int c = 0; c < 3; c++) { h[c] = dc ? v[TQ_PD + c] : (TQ_HAVE(TQ_PC) ? v[TQ_PC + c] / (cu ? 255.f : 1.f) - .5f : 0) / .28209479f; for (int k = 1; k < K; k++) h[3 * k + c] = v[TQ_PR + c * (K - 1) + k - 1]; } g->n++;
        }
        if (g->n && !gs) tq_cloud_size(g); ok = g->n > 0; if (!ok) snprintf(err, cap, "%s: every point is transparent", path); }
out:
#ifndef _WIN32
    munmap((void *)(uintptr_t)b, (size_t)sz);
#endif
    if (!ok) tq_splats_free(g);
    return ok;
}
static int tq_splats_save(const TqSplats *g, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return 0; const int K = tq_shn(g->deg), nr = (K - 1) * 3; fprintf(f, "ply\nformat binary_little_endian 1.0\nelement vertex %d\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty float ny\nproperty float nz\n", g->n); for (int i = 0; i < 3; i++) fprintf(f, "property float f_dc_%d\n", i); for (int i = 0; i < nr; i++) fprintf(f, "property float f_rest_%d\n", i); fprintf(f, "property float opacity\n"); for (int i = 0; i < 3; i++) fprintf(f, "property float scale_%d\n", i); for (int i = 0; i < 4; i++) fprintf(f, "property float rot_%d\n", i); fprintf(f, "end_header\n");
    for (int i = 0; i < g->n; i++) { const TqSplat *s = &g->s[i]; const float *h = g->sh + (size_t)i * K * 3; float v[64] = {s->p.x, s->p.y, s->p.z, 0, 0, 0, h[0], h[1], h[2]}; int n = 9; for (int c = 0; c < 3; c++) for (int k = 1; k < K; k++) v[n++] = h[3 * k + c]; const float a = tq_clamp(s->a, 1e-6f, 1 - 1e-6f); v[n++] = logf(a / (1 - a)); for (int k = 0; k < 3; k++) v[n++] = logf(fmaxf(s->s[k], 1e-12f)); for (int k = 0; k < 4; k++) v[n++] = s->q[k]; fwrite(v, 4, (size_t)n, f); }
    const int e = ferror(f); return fclose(f) == 0 && !e;
}

/* ======== desenho ======== */
typedef struct { float x, y, z, a, i00, i01, i11, r, g, b; int x0, y0, x1, y1; } TqDot;      /* i: inversa da covariancia na tela */
typedef struct { const TqSplats *g; const TqCam *c; TqDot *d; float blur; int *ord, *bin, *at, tw, th; TqImg *m; TqV bg; int n; } TqSpDraw;
static void tq_sp_proj(void *v, int b) {
    TqSpDraw *D = v; const TqCam *c = D->c; const int K = tq_shn(D->g->deg);
    for (int i = b * 4096; i < (b + 1) * 4096 && i < D->g->n; i++) {
        const TqSplat *s = &D->g->s[i]; TqDot *o = &D->d[i]; o->a = 0; const TqV e = tq_sub(s->p, c->eye); const float X = tq_dot(e, c->R), Y = -tq_dot(e, c->U), Z = tq_dot(e, c->F); if (Z < .01f * tq_len(e) || Z < 1e-4f) continue;
        const float w = s->q[0], x = s->q[1], y = s->q[2], z = s->q[3], k = c->k / Z; const TqV ax[3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)}, {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)}, {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)}}; float a = 0, bb = 0, d = 0;
        for (int q = 0; q < 3; q++) { const float r = tq_dot(ax[q], c->R) * s->s[q], u = -tq_dot(ax[q], c->U) * s->s[q], f = tq_dot(ax[q], c->F) * s->s[q], jx = k * (r - X / Z * f), jy = k * (u - Y / Z * f); a += jx * jx; bb += jx * jy; d += jy * jy; }
        const float det0 = fmaxf(a * d - bb * bb, 0); a += fabsf(D->blur); d += fabsf(D->blur); const float det = a * d - bb * bb; if (det <= 0) continue; float al = s->a; if (D->blur < 0) al *= sqrtf(det0 / det);      /* blur < 0: conserva a tinta (Yu et al. 2024), sem engordar o que e fino */
        const float ex = 3.33f * sqrtf(a), ey = 3.33f * sqrtf(d); o->x = X * k + .5f * c->w; o->y = Y * k + .5f * c->h; if (o->x + ex < 0 || o->y + ey < 0 || o->x - ex > c->w || o->y - ey > c->h || al < 1 / 512.f || ex > 4e3f) continue;
        o->z = Z; o->i00 = d / det; o->i01 = -bb / det; o->i11 = a / det; o->x0 = (int)fmaxf(floorf(o->x - ex), 0); o->y0 = (int)fmaxf(floorf(o->y - ey), 0); o->x1 = (int)fminf(o->x + ex, c->w - 1.f); o->y1 = (int)fminf(o->y + ey, c->h - 1.f); float B[16]; tq_sh_basis(tq_norm(e), D->g->deg, B); const float *h = D->g->sh + (size_t)i * K * 3; float q[3] = {.5f, .5f, .5f}; for (int j = 0; j < K; j++) for (int t = 0; t < 3; t++) q[t] += B[j] * h[3 * j + t]; o->r = fmaxf(q[0], 0); o->g = fmaxf(q[1], 0); o->b = fmaxf(q[2], 0); o->a = al;
    }
}
#define TQ_TILE 32
static void tq_sp_tile(void *v, int t) {
    TqSpDraw *D = v; const int X = t % D->tw * TQ_TILE, Y = t / D->tw * TQ_TILE, W = D->m->w, H = D->m->h; float T[TQ_TILE * TQ_TILE], c[TQ_TILE * TQ_TILE][4]; memset(c, 0, sizeof c); for (int i = 0; i < TQ_TILE * TQ_TILE; i++) T[i] = 1; int since = 0;
    for (int k = D->at[t]; k < D->at[t + 1]; k++) {
        const TqDot *o = &D->d[D->bin[k]]; const int x0 = o->x0 > X ? o->x0 : X, y0 = o->y0 > Y ? o->y0 : Y, x1 = o->x1 < X + TQ_TILE - 1 ? o->x1 : X + TQ_TILE - 1, y1 = o->y1 < Y + TQ_TILE - 1 ? o->y1 : Y + TQ_TILE - 1;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { const float dx = x + .5f - o->x, dy = y + .5f - o->y, e = o->i00 * dx * dx + 2 * o->i01 * dx * dy + o->i11 * dy * dy; if (e > 11.1f) continue; const int i = (y - Y) * TQ_TILE + x - X; const float a = o->a * expf(-.5f * e), q = T[i] * a; c[i][0] += q * o->r; c[i][1] += q * o->g; c[i][2] += q * o->b; c[i][3] += q * o->z; T[i] *= 1 - a; }
        if (++since == 64) { since = 0; float m = 0; for (int i = 0; i < TQ_TILE * TQ_TILE; i++) m = fmaxf(m, T[i]); if (m < 1 / 1024.f) break; }
    }
    for (int y = 0; y < TQ_TILE && Y + y < H; y++) for (int x = 0; x < TQ_TILE && X + x < W; x++) { const int i = y * TQ_TILE + x; const size_t j = (size_t)(Y + y) * W + X + x; const float q = T[i]; D->m->c[j] = tq_v(tq_linear(tq_sat(c[i][0] + q * D->bg.x)), tq_linear(tq_sat(c[i][1] + q * D->bg.y)), tq_linear(tq_sat(c[i][2] + q * D->bg.z))); D->m->a[j] = 1 - q; D->m->z[j] = q < .999f ? c[i][3] / (1 - q) : TQ_BIG; }
}
/* blur: variancia somada na tela, em pixels ao quadrado. .3 e o que as capturas esperam; negativo conserva a tinta. bg em sRGB. m: linear, para tq_img_png(..., 1, 0) */
static int tq_splats_draw(const TqSplats *g, const TqCam *c, float blur, TqV bg, TqImg *m) {
    TqSpDraw D = {.g = g, .c = c, .blur = blur, .m = m, .bg = bg}; D.d = xalloc((size_t)g->n, sizeof *D.d); tq_par((g->n + 4095) / 4096, tq_sp_proj, &D); int n = 0; uint32_t *k = xalloc((size_t)g->n, 4), *o = xalloc((size_t)g->n, 4), *o2 = xalloc((size_t)g->n, 4);
    for (int i = 0; i < g->n; i++) if (D.d[i].a > 0) { memcpy(&k[i], &D.d[i].z, 4); o[n++] = (uint32_t)i; }
    for (int s = 0; s < 32; s += 8) { size_t at[257] = {0}; for (int i = 0; i < n; i++) at[(k[o[i]] >> s & 255) + 1]++; for (int i = 0; i < 256; i++) at[i + 1] += at[i]; for (int i = 0; i < n; i++) o2[at[k[o[i]] >> s & 255]++] = o[i]; uint32_t *t = o; o = o2; o2 = t; }      /* z > 0: a ordem dos bits e a ordem do numero */
    D.tw = (c->w + TQ_TILE - 1) / TQ_TILE; D.th = (c->h + TQ_TILE - 1) / TQ_TILE; D.at = xalloc((size_t)D.tw * D.th + 2, 4); size_t tot = 0; int fail = 0;
    for (int pass = 0; pass < 2 && !fail; pass++) { for (int i = 0; i < n; i++) { const TqDot *q = &D.d[o[i]]; for (int y = q->y0 / TQ_TILE; y <= q->y1 / TQ_TILE; y++) for (int x = q->x0 / TQ_TILE; x <= q->x1 / TQ_TILE; x++) { const int t = y * D.tw + x; if (!pass) { D.at[t + 2]++; tot++; } else D.bin[D.at[t + 1]++] = (int)o[i]; } } if (!pass) { if (tot > 2000000000u) fail = 1; else { D.bin = xalloc(tot, 4); for (int t = 2; t < D.tw * D.th + 2; t++) D.at[t] += D.at[t - 1]; } } }
    if (!fail) tq_par(D.tw * D.th, tq_sp_tile, &D);
    free(D.d); free(k); free(o); free(o2); free(D.at); free(D.bin); return fail ? 0 : n + 1;
}

/* ======== da cena do estudio para manchas ======== */
typedef struct { const TqScene *s; TqSplats *g; const double *cum; int dirs, spp; float expo; TqV ctr; float rad; } TqBake;
static int tq_chol(double *A, double *b, int n, int m) {      /* A simetrica positiva n x n; m lados direitos em b[i * m + j] */
    for (int j = 0; j < n; j++) { for (int k = 0; k < j; k++) A[j * n + j] -= A[j * n + k] * A[j * n + k]; if (A[j * n + j] <= 0) return 0; A[j * n + j] = sqrt(A[j * n + j]); for (int i = j + 1; i < n; i++) { for (int k = 0; k < j; k++) A[i * n + j] -= A[i * n + k] * A[j * n + k]; A[i * n + j] /= A[j * n + j]; } }
    for (int c = 0; c < m; c++) { for (int i = 0; i < n; i++) { for (int k = 0; k < i; k++) b[i * m + c] -= A[i * n + k] * b[k * m + c]; b[i * m + c] /= A[i * n + i]; } for (int i = n - 1; i >= 0; i--) { for (int k = i + 1; k < n; k++) b[i * m + c] -= A[k * n + i] * b[k * m + c]; b[i * m + c] /= A[i * n + i]; } } return 1;
}
static void tq_bake_job(void *v, int b) {
    TqBake *B = v; const TqMesh *m = &B->s->mesh; const int K = tq_shn(B->g->deg);
    for (int i = b * 64; i < (b + 1) * 64 && i < B->g->n; i++) {
        uint32_t rs = tq_hash((uint32_t)i * 31u + 7); const double want = (i + tq_rnd(&rs)) / (double)B->g->n * B->cum[m->nt]; int lo = 0, hi = m->nt; while (hi - lo > 1) { const int q = (lo + hi) / 2; if (B->cum[q] <= want) lo = q; else hi = q; } const int *t = m->t[lo]; const float r1 = sqrtf(tq_rnd(&rs)), r2 = tq_rnd(&rs), u = r1 * (1 - r2), w = r1 * r2;
        const TqV p = tq_add(tq_add(tq_mul(m->p[t[0]], 1 - u - w), tq_mul(m->p[t[1]], u)), tq_mul(m->p[t[2]], w)), n = tq_norm(tq_cross(tq_sub(m->p[t[1]], m->p[t[0]]), tq_sub(m->p[t[2]], m->p[t[0]]))); TqV tx, ty; tq_basis(n, &tx, &ty); TqSplat *s = &B->g->s[i]; s->p = p; s->a = .97f; s->s[0] = s->s[1] = B->rad; s->s[2] = B->rad * .08f;
        /* rotacao que leva z para n */ float q[4] = {1 + n.z, -n.y, n.x, 0}; if (n.z < -.9999f) { q[0] = 0; q[1] = 1; q[2] = 0; } const float l = 1 / sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]); for (int k = 0; k < 4; k++) s->q[k] = q[k] * l;
        double A[256] = {0}, y[48] = {0}; float *h = B->g->sh + (size_t)i * K * 3; TqSmp S = {0, tq_hash((uint32_t)i + 99), 0};
        for (int d = 0; d < B->dirs; d++) { S.i = (uint32_t)d; S.dim = 900; float a, c; tq_2d(&S, &a, &c); const float z = .03f + .97f * a, r = sqrtf(1 - z * z), ph = 2 * TQ_PI * c; const TqV wv = tq_wld(tq_v(r * cosf(ph), r * sinf(ph), z), tx, ty, n); TqV L = {0}; for (int e = 0; e < B->spp; e++) { S.i = (uint32_t)(d * B->spp + e); S.dim = 0; float zz; const TqRay ry = {tq_mad(p, wv, 3e-4f + 2e-6f * tq_len(p)), tq_mul(wv, -1), 0, TQ_BIG}; const TqV q2 = tq_path(B->s, ry, S, &zz); L = tq_add(L, tq_vmin(q2, tq_g(8 / B->expo))); }
            L = tq_tone(tq_mul(L, B->expo * 1.6f / B->spp)); const float col[3] = {tq_srgb(L.x) - .5f, tq_srgb(L.y) - .5f, tq_srgb(L.z) - .5f}; float sb[16]; tq_sh_basis(tq_mul(wv, -1), B->g->deg, sb); for (int j = 0; j < K; j++) { for (int k = 0; k <= j; k++) A[j * K + k] += sb[j] * sb[k]; for (int k = 0; k < 3; k++) y[3 * j + k] += sb[j] * col[k]; } }
        for (int j = 0; j < K; j++) A[j * K + j] += B->dirs * (j == 0 ? 1e-6 : j < 4 ? 2e-3 : j < 9 ? 6e-3 : 1.2e-2);      /* so meia esfera foi vista: segura os graus altos */
        if (tq_chol(A, y, K, 3)) for (int j = 0; j < K * 3; j++) h[j] = (float)y[j];
    }
}
/* n manchas espalhadas pela superficie das malhas da cena, com a luz que sai de cada ponto em dirs direcoes; expo: a exposicao da imagem */
static void tq_splats_bake(TqScene *s, int n, int deg, int dirs, int spp, float expo, TqSplats *g) {
    tq_scene_ready(s); memset(g, 0, sizeof *g); g->n = n; g->deg = deg; g->s = xalloc((size_t)n, sizeof *g->s); g->sh = xalloc((size_t)n * tq_shn(deg) * 3, 4); double *cum = xalloc((size_t)s->mesh.nt + 1, 8), a = 0; for (int f = 0; f < s->mesh.nt; f++) { const int *t = s->mesh.t[f]; a += .5 * tq_len(tq_cross(tq_sub(s->mesh.p[t[1]], s->mesh.p[t[0]]), tq_sub(s->mesh.p[t[2]], s->mesh.p[t[0]]))); cum[f + 1] = a; }
    TqBake B = {s, g, cum, dirs, spp, expo, {0}, .75f * sqrtf((float)a / n)}; tq_par((n + 63) / 64, tq_bake_job, &B); free(cum);
}
