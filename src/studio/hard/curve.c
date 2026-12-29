/* ---------- studio/hard/curve.c: curvas com vinco e raio; poligonos com distancia assinada ---------- */
#define HS_API static __attribute__((unused))
typedef struct { double x, y, r; } HsCP;            /* r < 0: ponto suave da curva; r >= 0: vinco arredondado com esse raio */
static inline GV2 hs2(double x, double y) { GV2 p = {x, y}; return p; }
static inline double hs_step(double a, double b, double x) { const double t = geo_clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static inline double hs_mix(double a, double b, double t) { return a + (b - a) * t; }

static GV2 hs_cr(const HsCP *q, int a, int b, int i, double t) {      /* Catmull-Rom centripeta no trecho [a, b] sem vinco no meio, entre os pontos i e i+1 */
    GV2 p[4]; for (int k = 0; k < 4; k++) { const int j = i - 1 + k; if (j < a) p[k] = hs2(2 * q[a].x - q[a + 1].x, 2 * q[a].y - q[a + 1].y); else if (j > b) p[k] = hs2(2 * q[b].x - q[b - 1].x, 2 * q[b].y - q[b - 1].y); else p[k] = hs2(q[j].x, q[j].y); }
    if (b - a == 1) return hs2(hs_mix(p[1].x, p[2].x, t), hs_mix(p[1].y, p[2].y, t));
    double u[4] = {0}; for (int k = 1; k < 4; k++) u[k] = u[k - 1] + fmax(1e-6, sqrt(hypot(p[k].x - p[k - 1].x, p[k].y - p[k - 1].y)));
    const double x = hs_mix(u[1], u[2], t); GV2 A[3], B[2];
    for (int k = 0; k < 3; k++) { const double w = (x - u[k]) / (u[k + 1] - u[k]); A[k] = hs2(hs_mix(p[k].x, p[k + 1].x, w), hs_mix(p[k].y, p[k + 1].y, w)); }
    for (int k = 0; k < 2; k++) { const double w = (x - u[k]) / (u[k + 2] - u[k]); B[k] = hs2(hs_mix(A[k].x, A[k + 1].x, w), hs_mix(A[k].y, A[k + 1].y, w)); }
    const double w = (x - u[1]) / (u[2] - u[1]); return hs2(hs_mix(B[0].x, B[1].x, w), hs_mix(B[0].y, B[1].y, w));
}
static GV2 hs_along(const GV2 *p, const double *l, int n, double s) { int a = 0, b = n - 1; if (s <= 0) return p[0]; if (s >= l[b]) return p[b]; while (b - a > 1) { const int m = (a + b) / 2; if (l[m] <= s) a = m; else b = m; } const double t = (s - l[a]) / fmax(1e-12, l[b] - l[a]); return hs2(hs_mix(p[a].x, p[b].x, t), hs_mix(p[a].y, p[b].y, t)); }
/* quantos pontos hs_curve grava: so depende dos numeros pedidos, nunca da forma, para que secoes vizinhas casem */
HS_API int hs_curve_n(const HsCP *q, int n, const int *span, int fil) { int t = 1, k = 0; for (int i = 1; i < n; i++) if (i == n - 1 || q[i].r >= 0) { t += span[k++]; if (i < n - 1) t += fil; } return t; }
/* trechos entre vincos: spline; vinco: ligacao de grau 4 com curvatura zero nas pontas. span[k] = divisoes do trecho k; fil = divisoes de cada vinco */
HS_API int hs_curve(const HsCP *q, int n, const int *span, int fil, GV2 *o) {
    enum { D = 24 }; int no = 0, k = 0; GV2 end = {0, 0}, cor = {0, 0}; int have = 0; double cut0 = 0;
    GV2 *p = GEO_NEW(GV2, (size_t)n * D + 1); double *l = GEO_NEW(double, (size_t)n * D + 1);
    for (int a = 0; a < n - 1; k++) {
        int b = a + 1; while (b < n - 1 && q[b].r < 0) b++;
        int m = 0; for (int i = a; i < b; i++) for (int j = 0; j < D; j++) p[m++] = hs_cr(q, a, b, i, (double)j / D);
        p[m++] = hs2(q[b].x, q[b].y); l[0] = 0; for (int i = 1; i < m; i++) l[i] = l[i - 1] + hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
        const double L = l[m - 1]; double c1 = 0;
        if (b < n - 1) {      /* quanto o raio tira deste trecho e do seguinte: raio * tan(metade do desvio) */
            const GV2 A = p[m - 2 > 0 ? m - 2 : 0], N = hs_cr(q, b, b + 1 < n - 1 && q[b + 1].r < 0 ? b + 2 : b + 1, b, 1. / D); const double x1 = q[b].x - A.x, y1 = q[b].y - A.y, x2 = N.x - q[b].x, y2 = N.y - q[b].y, turn = fabs(atan2(x1 * y2 - y1 * x2, x1 * x2 + y1 * y2));
            c1 = fmin(q[b].r * tan(fmin(turn, 2.6) / 2) * 1.35, .45 * L); double Ln = hypot(q[b + 1].x - q[b].x, q[b + 1].y - q[b].y); c1 = fmin(c1, .45 * Ln);
        }
        const GV2 s0 = hs_along(p, l, m, cut0), s1 = hs_along(p, l, m, L - c1);
        if (have) for (int i = 1; i <= fil; i++) {
            const double t = (double)i / fil, u = 1 - t, w[5] = {u * u * u * u, 4 * u * u * u * t, 6 * u * u * t * t, 4 * u * t * t * t, t * t * t * t}; const GV2 c[5] = {end, hs2((end.x + cor.x) / 2, (end.y + cor.y) / 2), cor, hs2((s0.x + cor.x) / 2, (s0.y + cor.y) / 2), s0};
            GV2 r = {0, 0}; for (int j = 0; j < 5; j++) { r.x += w[j] * c[j].x; r.y += w[j] * c[j].y; } o[no++] = r;
        }
        else o[no++] = s0;
        for (int i = 1; i <= span[k]; i++) o[no++] = hs_along(p, l, m, cut0 + (L - c1 - cut0) * i / span[k]);
        end = s1; cor = hs2(q[b].x, q[b].y); cut0 = c1; have = 1; a = b;
    }
    free(p); free(l); return no;
}
/* funcao y(x) tabelada a partir de uma curva que anda sempre no mesmo sentido em x */
typedef struct { int n; GV2 *p; } HsFn;
HS_API HsFn hs_fn(const HsCP *q, int n, int per, int fil) { int span[32]; for (int i = 0; i < 32; i++) span[i] = per; HsFn f; f.n = hs_curve_n(q, n, span, fil); f.p = GEO_NEW(GV2, f.n); hs_curve(q, n, span, fil, f.p); if (f.p[0].x > f.p[f.n - 1].x) for (int i = 0, j = f.n - 1; i < j; i++, j--) { const GV2 t = f.p[i]; f.p[i] = f.p[j]; f.p[j] = t; } return f; }
HS_API double hs_at(const HsFn *f, double x) { int a = 0, b = f->n - 1; if (x < f->p[0].x) b = 1; else if (x > f->p[b].x) a = b - 1; while (b - a > 1) { const int m = (a + b) / 2; if (f->p[m].x <= x) a = m; else b = m; } const double d = f->p[b].x - f->p[a].x; return f->p[a].y + (f->p[b].y - f->p[a].y) * (d > 1e-12 ? (x - f->p[a].x) / d : 0); }

/* ---- poligono com cantos arredondados e distancia assinada exata (negativa dentro) ---- */
typedef struct { int n; GV2 *p; } HsPoly;
HS_API HsPoly hs_poly(const HsCP *q, int n) {      /* r do ponto = raio do canto (0 = vivo) */
    HsPoly o = {0, GEO_NEW(GV2, (size_t)n * 10)};
    for (int i = 0; i < n; i++) {
        const HsCP a = q[(i + n - 1) % n], b = q[i], c = q[(i + 1) % n]; const double la = hypot(a.x - b.x, a.y - b.y), lc = hypot(c.x - b.x, c.y - b.y); if (b.r <= 1e-9 || la < 1e-9 || lc < 1e-9) { o.p[o.n++] = hs2(b.x, b.y); continue; }
        const double ux = (a.x - b.x) / la, uy = (a.y - b.y) / la, vx = (c.x - b.x) / lc, vy = (c.y - b.y) / lc, co = geo_clamp(ux * vx + uy * vy, -1, 1), half = acos(co) / 2, t = fmin(b.r / fmax(1e-6, tan(half)), .48 * fmin(la, lc)), r = t * tan(half), h = r / fmax(1e-6, sin(half)); double mx = ux + vx, my = uy + vy; const double ml = hypot(mx, my);
        if (ml < 1e-6) { o.p[o.n++] = hs2(b.x, b.y); continue; }
        mx = b.x + mx / ml * h; my = b.y + my / ml * h; const double a0 = atan2(b.y + uy * t - my, b.x + ux * t - mx); double da = atan2(b.y + vy * t - my, b.x + vx * t - mx) - a0; while (da > GEO_PI) da -= 2 * GEO_PI; while (da < -GEO_PI) da += 2 * GEO_PI;
        for (int k = 0; k <= 8; k++) o.p[o.n++] = hs2(mx + r * cos(a0 + da * k / 8), my + r * sin(a0 + da * k / 8));
    }
    return o;
}
HS_API HsPoly hs_circle(double x, double y, double r, int n) { HsPoly o = {n, GEO_NEW(GV2, n)}; for (int i = 0; i < n; i++) o.p[i] = hs2(x + r * cos(2 * GEO_PI * i / n), y + r * sin(2 * GEO_PI * i / n)); return o; }
HS_API double hs_poly_sd(const HsPoly *g, double x, double y) {
    double d = 1e30; int in = 0; for (int i = 0, j = g->n - 1; i < g->n; j = i++) {
        const GV2 a = g->p[j], b = g->p[i]; const double ex = b.x - a.x, ey = b.y - a.y, wx = x - a.x, wy = y - a.y, e2 = ex * ex + ey * ey, t = e2 > 0 ? geo_clamp((wx * ex + wy * ey) / e2, 0, 1) : 0, dx = wx - t * ex, dy = wy - t * ey, q = dx * dx + dy * dy; if (q < d) d = q;
        if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) * ex / ey) in = !in;
    } d = sqrt(d); return in ? -d : d;
}
