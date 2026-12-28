/* ---------- studio/hard/convex.c: solido convexo de poucas faces em volta de um monte de pontos: colisao ---------- */
typedef struct { GV3 *p; int n, cap; } HsPts;
HS_API void hs_pts(HsPts *o, GV3 p) { if (o->n == o->cap) { o->cap = o->cap ? 2 * o->cap : 256; HS_GROW(o->p, o->cap); } o->p[o->n++] = p; }
/* pontos extremos em `dirs` direcoes (espiral de Fibonacci) mais os seis eixos; casco incremental; mat: material do solido. NULL se os pontos sao chatos */
HS_API GeoMesh *hs_convex(const HsPts *s, int dirs, double pad, int mat) {
    GV3 P[128]; int n = 0; if (dirs > 110) dirs = 110; if (s->n < 4) return NULL;
    for (int d = 0; d < dirs + 6; d++) {
        GV3 u; if (d < 6) { static const double A[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}; u = gv(A[d][0], A[d][1], A[d][2]); } else { const double y = 1 - 2 * (d - 5.5) / dirs, r = sqrt(fmax(0, 1 - y * y)), a = (d - 6) * 2.399963229728653; u = gv(r * cos(a), y, r * sin(a)); }
        int b = 0; double m = -1e30; for (int i = 0; i < s->n; i++) { const double e = gv_dot(s->p[i], u); if (e > m) { m = e; b = i; } }
        int dup = 0; for (int i = 0; i < n; i++) dup |= gv_dist(P[i], s->p[b]) < 1e-3; if (!dup) P[n++] = s->p[b];
    }
    GV3 lo = P[0], hi = P[0]; for (int i = 0; i < n; i++) { lo = gv(fmin(lo.x, P[i].x), fmin(lo.y, P[i].y), fmin(lo.z, P[i].z)); hi = gv(fmax(hi.x, P[i].x), fmax(hi.y, P[i].y), fmax(hi.z, P[i].z)); }
    /* peca fina (porta, vidro): engorda ate `pad` no eixo mais fino, duplicando os pontos */
    const GV3 sz = gv_sub(hi, lo); const double th = fmin(sz.x, fmin(sz.y, sz.z)); if (th < pad) { const GV3 ax = th == sz.x ? gv(1, 0, 0) : th == sz.y ? gv(0, 1, 0) : gv(0, 0, 1); const int k = n; for (int i = 0; i < k && n < 127; i++) { P[n++] = gv_mad(P[i], ax, pad / 2); P[i] = gv_mad(P[i], ax, -pad / 2); } }
    /* daqui em diante em milimetros inteiros: o sinal do volume e exato, entao o solido sai fechado e convexo de verdade */
    typedef struct { int64_t x, y, z; } I3; I3 q[128]; int k = 0; for (int i = 0; i < n; i++) { const I3 v = {llround(P[i].x * 1000), llround(P[i].y * 1000), llround(P[i].z * 1000)}; int dup = 0; for (int j = 0; j < k; j++) dup |= q[j].x == v.x && q[j].y == v.y && q[j].z == v.z; if (!dup) q[k++] = v; } n = k;
#define HC_DET(A, B, C, D) ({ const int64_t ax = q[B].x - q[A].x, ay = q[B].y - q[A].y, az = q[B].z - q[A].z, bx = q[C].x - q[A].x, by = q[C].y - q[A].y, bz = q[C].z - q[A].z, cx = q[D].x - q[A].x, cy = q[D].y - q[A].y, cz = q[D].z - q[A].z; (ay * bz - az * by) * cx + (az * bx - ax * bz) * cy + (ax * by - ay * bx) * cz; })      /* > 0: D do lado de fora da face A B C */
    int T[4] = {0, -1, -1, -1}; int64_t m = 0; for (int i = 1; i < n; i++) { const int64_t dx = q[i].x - q[0].x, dy = q[i].y - q[0].y, dz = q[i].z - q[0].z, d = dx * dx + dy * dy + dz * dz; if (d > m) { m = d; T[1] = i; } } if (T[1] < 0) return NULL;
    { double b = 0; for (int i = 0; i < n; i++) { const GV3 u = gv((double)(q[T[1]].x - q[0].x), (double)(q[T[1]].y - q[0].y), (double)(q[T[1]].z - q[0].z)), v = gv((double)(q[i].x - q[0].x), (double)(q[i].y - q[0].y), (double)(q[i].z - q[0].z)); const double a = gv_len(gv_cross(u, v)); if (a > b) { b = a; T[2] = i; } } if (T[2] < 0 || b < 1) return NULL; }
    m = 0; for (int i = 0; i < n; i++) { int64_t d = HC_DET(T[0], T[1], T[2], i); if (d < 0) d = -d; if (d > m) { m = d; T[3] = i; } } if (T[3] < 0) return NULL;
    if (HC_DET(T[0], T[1], T[2], T[3]) > 0) { const int t = T[1]; T[1] = T[2]; T[2] = t; }
    int (*f)[3] = xalloc(4096, sizeof *f), nf = 4; { const int F[4][3] = {{T[0], T[1], T[2]}, {T[0], T[3], T[1]}, {T[1], T[3], T[2]}, {T[2], T[3], T[0]}}; memcpy(f, F, sizeof F); }
    for (int i = 0; i < n; i++) {
        if (i == T[0] || i == T[1] || i == T[2] || i == T[3]) continue; static __thread uint8_t e[128][128]; int w = 0, any = 0; memset(e, 0, sizeof e);
        for (int j = 0; j < nf; j++) { if (HC_DET(f[j][0], f[j][1], f[j][2], i) <= 0) { memmove(f[w++], f[j], sizeof *f); continue; } any = 1; for (int c = 0; c < 3; c++) e[f[j][c]][f[j][(c + 1) % 3]] = 1; }
        nf = w; if (any) for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) if (e[a][b] && !e[b][a] && nf < 4096) { f[nf][0] = a; f[nf][1] = b; f[nf++][2] = i; }      /* o horizonte: aresta com um lado so entre as faces vistas */
    }
#undef HC_DET
    GeoMesh *g = geo_new(); int id[128]; for (int i = 0; i < n; i++) id[i] = -1; for (int j = 0; j < nf; j++) { int v[3]; for (int c = 0; c < 3; c++) { const int x = f[j][c]; if (id[x] < 0) id[x] = geo_vert(g, gv(q[x].x / 1000., q[x].y / 1000., q[x].z / 1000.)); v[c] = id[x]; } geo_tri(g, v[0], v[1], v[2], mat); } free(f); return g;
}
