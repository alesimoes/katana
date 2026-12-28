/* ---------- studio/phys/fluid.c: agua e fumaca ----------
 * Uma grade com a velocidade nas faces e uma so projecao de pressao servem as duas: fumaca leva densidade e calor na grade; agua leva
 * particulas que guardam tambem o giro local (APIC), o que segura redemoinho sem ruido. Lago e rio usam aguas rasas, bem mais barato. */
enum { GP_AIRC, GP_WET, GP_WALL };
typedef struct {
    int nx, ny, nz; double dx; GpV o; double *u, *v, *w, *p, *smoke, *heat; unsigned char *cell, *fix; GpV *vs;      /* fix: parede da cena; vs: velocidade da parede */
    int open;                                            /* bits 1 -x, 2 +x, 4 -y, 8 +y, 16 -z, 32 +z: lado aberto (pressao zero) */
    GpV *pp, *pv; GpM *pc; int np, cp; double buoy, weight, swirl, fade, rho, gravity; int iters; double err;
} GpGrid;
#define GP_C(g, i, j, k) ((size_t)(i) + (size_t)(g)->nx * ((size_t)(j) + (size_t)(g)->ny * (size_t)(k)))
#define GP_FU(g, i, j, k) ((size_t)(i) + (size_t)((g)->nx + 1) * ((size_t)(j) + (size_t)(g)->ny * (size_t)(k)))
#define GP_FV(g, i, j, k) ((size_t)(i) + (size_t)(g)->nx * ((size_t)(j) + (size_t)((g)->ny + 1) * (size_t)(k)))
#define GP_FW(g, i, j, k) ((size_t)(i) + (size_t)(g)->nx * ((size_t)(j) + (size_t)(g)->ny * (size_t)(k)))
#define GP_EACH(g) for (int k = 0; k < (g)->nz; k++) for (int j = 0; j < (g)->ny; j++) for (int i = 0; i < (g)->nx; i++)
static size_t gp_cells(const GpGrid *g, int ax) { return (size_t)(g->nx + (ax == 0)) * (size_t)(g->ny + (ax == 1)) * (size_t)(g->nz + (ax == 2)); }
static GpGrid *gp_grid(int nx, int ny, int nz, double dx, GpV o) {
    GpGrid *g = gp_zero(sizeof *g); g->nx = nx; g->ny = ny; g->nz = nz; g->dx = dx; g->o = o; g->rho = 1000; g->gravity = GP_G; const size_t n = gp_cells(g, 3);
    g->u = gp_zero(8 * gp_cells(g, 0)); g->v = gp_zero(8 * gp_cells(g, 1)); g->w = gp_zero(8 * gp_cells(g, 2)); g->p = gp_zero(8 * n); g->smoke = gp_zero(8 * n); g->heat = gp_zero(8 * n); g->cell = gp_zero(n); g->fix = gp_zero(n); g->vs = gp_zero(sizeof(GpV) * n); return g;
}
static void gp_grid_free(GpGrid *g) { if (!g) return; free(g->u); free(g->v); free(g->w); free(g->p); free(g->smoke); free(g->heat); free(g->cell); free(g->fix); free(g->vs); free(g->pp); free(g->pv); free(g->pc); free(g); }
static int gp_cell_at(const GpGrid *g, int i, int j, int k) {
    if (i < 0) return g->open & 1 ? GP_AIRC : GP_WALL; if (i >= g->nx) return g->open & 2 ? GP_AIRC : GP_WALL; if (j < 0) return g->open & 4 ? GP_AIRC : GP_WALL; if (j >= g->ny) return g->open & 8 ? GP_AIRC : GP_WALL;
    if (k < 0) return g->open & 16 ? GP_AIRC : GP_WALL; if (k >= g->nz) return g->open & 32 ? GP_AIRC : GP_WALL; return g->cell[GP_C(g, i, j, k)];
}
static double gp_wall_v(const GpGrid *g, int i, int j, int k, int ax) { return i < 0 || j < 0 || k < 0 || i >= g->nx || j >= g->ny || k >= g->nz ? 0 : gp_at(g->vs[GP_C(g, i, j, k)], ax); }
/* pressao que zera a divergencia nas celulas molhadas: gradiente conjugado com Cholesky incompleto modificado */
static double gp_project(GpGrid *g, double tol, int maxit) {
    const size_t n = gp_cells(g, 3); double *b = gp_zero(8 * n * 6), *d = b + n, *pre = d + n, *z = pre + n, *s = z + n, *q = s + n; int loose = 0; double sum = 0; size_t wet = 0;
#define GP_FACES(fn) for (int k = 0; k <= g->nz; k++) for (int j = 0; j <= g->ny; j++) for (int i = 0; i <= g->nx; i++) { if (j < g->ny && k < g->nz) fn(g->u[GP_FU(g, i, j, k)], i - 1, j, k, 0) if (i < g->nx && k < g->nz) fn(g->v[GP_FV(g, i, j, k)], i, j - 1, k, 1) if (i < g->nx && j < g->ny) fn(g->w[GP_FW(g, i, j, k)], i, j, k - 1, 2) }
#define GP_BC(f, I, J, K, ax) { if (gp_cell_at(g, i, j, k) == GP_WALL) f = gp_wall_v(g, i, j, k, ax); else if (gp_cell_at(g, I, J, K) == GP_WALL) f = gp_wall_v(g, I, J, K, ax); }
    GP_FACES(GP_BC)
    GP_EACH(g) { const size_t c = GP_C(g, i, j, k); if (g->cell[c] != GP_WET) continue; wet++; b[c] = -(g->u[GP_FU(g, i + 1, j, k)] - g->u[GP_FU(g, i, j, k)] + g->v[GP_FV(g, i, j + 1, k)] - g->v[GP_FV(g, i, j, k)] + g->w[GP_FW(g, i, j, k + 1)] - g->w[GP_FW(g, i, j, k)]); sum += b[c];
        const int t[6] = {gp_cell_at(g, i - 1, j, k), gp_cell_at(g, i + 1, j, k), gp_cell_at(g, i, j - 1, k), gp_cell_at(g, i, j + 1, k), gp_cell_at(g, i, j, k - 1), gp_cell_at(g, i, j, k + 1)}; for (int e = 0; e < 6; e++) { d[c] += t[e] != GP_WALL; loose |= t[e] == GP_AIRC; } }
    if (!loose && wet) for (size_t c = 0; c < n; c++) if (g->cell[c] == GP_WET) b[c] -= sum / wet;      /* caixa fechada: so resolve o que tem solucao */
#define GP_NB(x, I, J, K, ok) ((ok) && g->cell[GP_C(g, I, J, K)] == GP_WET ? (x)[GP_C(g, I, J, K)] : 0)
    GP_EACH(g) { const size_t c = GP_C(g, i, j, k); if (g->cell[c] != GP_WET || !(d[c] > 0)) continue; double e = d[c]; const int st[3] = {1, g->nx, g->nx * g->ny}, ok[3] = {i > 0, j > 0, k > 0}, hi[3] = {i + 1 < g->nx, j + 1 < g->ny, k + 1 < g->nz}; (void)hi;
        for (int a = 0; a < 3; a++) if (ok[a] && g->cell[c - (size_t)st[a]] == GP_WET) { const size_t m = c - (size_t)st[a]; const double r = pre[m] * pre[m]; int extra = 0; const int mi[3] = {i - (a == 0), j - (a == 1), k - (a == 2)}; for (int f = 0; f < 3; f++) if (f != a && mi[f] + 1 < (f == 0 ? g->nx : f == 1 ? g->ny : g->nz) && g->cell[m + (size_t)st[f]] == GP_WET) extra++; e -= r + 0.97 * extra * r; }
        if (e < 0.25 * d[c]) e = d[c]; pre[c] = 1 / sqrt(e); }
#define GP_PRE() do { GP_EACH(g) { const size_t c = GP_C(g, i, j, k); if (g->cell[c] != GP_WET) continue; double t = b[c]; if (i) t += pre[c - 1] * z[c - 1]; if (j) t += pre[c - (size_t)g->nx] * z[c - (size_t)g->nx]; if (k) t += pre[c - (size_t)g->nx * (size_t)g->ny] * z[c - (size_t)g->nx * (size_t)g->ny]; z[c] = t * pre[c]; } \
        for (int k = g->nz - 1; k >= 0; k--) for (int j = g->ny - 1; j >= 0; j--) for (int i = g->nx - 1; i >= 0; i--) { const size_t c = GP_C(g, i, j, k); if (g->cell[c] != GP_WET) continue; const double t = z[c] + pre[c] * (GP_NB(z, i + 1, j, k, i + 1 < g->nx) + GP_NB(z, i, j + 1, k, j + 1 < g->ny) + GP_NB(z, i, j, k + 1, k + 1 < g->nz)); z[c] = t * pre[c]; } } while (0)
    memset(g->p, 0, 8 * n); double top = 0; for (size_t c = 0; c < n; c++) top = gp_max(top, fabs(b[c])); double rz = 0, err = top; g->iters = 0; GP_PRE(); for (size_t c = 0; c < n; c++) { s[c] = z[c]; rz += z[c] * b[c]; }
    const double goal = tol * g->dx; for (int it = 0; it < maxit && err > goal && rz > 0; it++) { double sq = 0; g->iters = it + 1;
        GP_EACH(g) { const size_t c = GP_C(g, i, j, k); if (g->cell[c] != GP_WET) continue; q[c] = d[c] * s[c] - (GP_NB(s, i - 1, j, k, i > 0) + GP_NB(s, i + 1, j, k, i + 1 < g->nx) + GP_NB(s, i, j - 1, k, j > 0) + GP_NB(s, i, j + 1, k, j + 1 < g->ny) + GP_NB(s, i, j, k - 1, k > 0) + GP_NB(s, i, j, k + 1, k + 1 < g->nz)); sq += s[c] * q[c]; }
        if (!(sq > 0)) break; const double al = rz / sq; err = 0; for (size_t c = 0; c < n; c++) if (g->cell[c] == GP_WET) { g->p[c] += al * s[c]; b[c] -= al * q[c]; err = gp_max(err, fabs(b[c])); }
        GP_PRE(); double nz = 0; for (size_t c = 0; c < n; c++) nz += z[c] * b[c]; const double be = nz / rz; rz = nz; for (size_t c = 0; c < n; c++) s[c] = z[c] + be * s[c]; }
#define GP_GRAD(f, I, J, K, ax) { const int A = gp_cell_at(g, i, j, k), B = gp_cell_at(g, I, J, K); if (A != GP_WALL && B != GP_WALL && (A == GP_WET || B == GP_WET)) f -= (A == GP_WET ? g->p[GP_C(g, i, j, k)] : 0) - (B == GP_WET ? g->p[GP_C(g, I, J, K)] : 0); }
    GP_FACES(GP_GRAD) free(b); g->err = err / g->dx; return g->err;      /* maior divergencia que sobrou, em 1/s */
}
static double gp_tri_lerp(const double *a, int nx, int ny, int nz, double x, double y, double z) {
    x = gp_clamp(x, 0, nx - 1); y = gp_clamp(y, 0, ny - 1); z = gp_clamp(z, 0, nz - 1); const int i = (int)gp_min(x, gp_max(0, nx - 2)), j = (int)gp_min(y, gp_max(0, ny - 2)), k = (int)gp_min(z, gp_max(0, nz - 2)); const double fx = x - i, fy = y - j, fz = z - k; const size_t sx = nx > 1, sy = ny > 1 ? (size_t)nx : 0, sz = nz > 1 ? (size_t)nx * (size_t)ny : 0, c = (size_t)i + (size_t)nx * ((size_t)j + (size_t)ny * (size_t)k);
#define GP_L(s) ((a[c + (s)] * (1 - fx) + a[c + (s) + sx] * fx))
    return (GP_L(0) * (1 - fy) + GP_L(sy) * fy) * (1 - fz) + (GP_L(sz) * (1 - fy) + GP_L(sy + sz) * fy) * fz;
}
static GpV gp_grid_vel(const GpGrid *g, GpV p) { const double x = (p.x - g->o.x) / g->dx, y = (p.y - g->o.y) / g->dx, z = (p.z - g->o.z) / g->dx; return gp_v(gp_tri_lerp(g->u, g->nx + 1, g->ny, g->nz, x, y - 0.5, z - 0.5), gp_tri_lerp(g->v, g->nx, g->ny + 1, g->nz, x - 0.5, y, z - 0.5), gp_tri_lerp(g->w, g->nx, g->ny, g->nz + 1, x - 0.5, y - 0.5, z)); }
/* celulas dentro de corpos do mundo viram parede com a velocidade deles */
static void gp_grid_solids(GpGrid *g, const GpWorld *w) {
    const size_t n = gp_cells(g, 3); for (size_t c = 0; c < n; c++) { g->cell[c] = g->fix[c] ? GP_WALL : GP_AIRC; g->vs[c] = gp_v(0, 0, 0); }
    if (w) for (int s = 0; s < w->ns; s++) { const GpShape *q = &w->s[s]; if (q->dead || (q->type != GP_ROUND && q->type != GP_HULL)) continue; const GpBody *b = &w->b[q->body]; const GpX x = gp_xmul(b->x, q->at); GpV lo, hi; gp_box_of(q, x, &lo, &hi); const GpV a = gp_mul(gp_sub(lo, g->o), 1 / g->dx), e = gp_mul(gp_sub(hi, g->o), 1 / g->dx);
        for (int k = (int)gp_clamp(floor(a.z), 0, g->nz); k < g->nz && k <= e.z; k++) for (int j = (int)gp_clamp(floor(a.y), 0, g->ny); j < g->ny && j <= e.y; j++) for (int i = (int)gp_clamp(floor(a.x), 0, g->nx); i < g->nx && i <= e.x; i++) { const GpV wp = gp_mad(g->o, gp_v(i + 0.5, j + 0.5, k + 0.5), g->dx), p = gp_xinv(x, wp); int in;
            if (q->type == GP_ROUND) { const GpV m = gp_v(p.x, p.y - gp_clamp(p.y, -q->hh, q->hh), p.z); in = gp_dot(m, m) < q->r * q->r; } else { in = 1; for (int f = 0; f < q->hull->nf && in; f++) in = gp_dot(q->hull->fn[f], p) < q->hull->fd[f]; }
            if (in) { const size_t c = GP_C(g, i, j, k); g->cell[c] = GP_WALL; g->vs[c] = gp_vel(b, wp); } } }
}
/* leva um campo com a corrente, com correcao de segunda ordem limitada aos vizinhos de onde veio */
static void gp_advect(const GpGrid *g, double **field, int nx, int ny, int nz, GpV off, double h) {
    const size_t n = (size_t)nx * (size_t)ny * (size_t)nz; double *a = *field, *f = gp_grow(NULL, 8 * n), *r = gp_grow(NULL, 8 * n);
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const GpV p = gp_mad(g->o, gp_add(gp_v(i, j, k), off), g->dx); const double s = pass ? -h : h; const GpV m = gp_mad(p, gp_grid_vel(g, p), -0.5 * s), q = gp_sub(gp_mul(gp_sub(gp_mad(p, gp_grid_vel(g, m), -s), g->o), 1 / g->dx), off); const size_t c = (size_t)i + (size_t)nx * ((size_t)j + (size_t)ny * (size_t)k);
        if (!pass) f[c] = gp_tri_lerp(a, nx, ny, nz, q.x, q.y, q.z); else r[c] = gp_tri_lerp(f, nx, ny, nz, q.x, q.y, q.z); }
    for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const size_t c = (size_t)i + (size_t)nx * ((size_t)j + (size_t)ny * (size_t)k); const GpV p = gp_mad(g->o, gp_add(gp_v(i, j, k), off), g->dx), m = gp_mad(p, gp_grid_vel(g, p), -0.5 * h), q = gp_sub(gp_mul(gp_sub(gp_mad(p, gp_grid_vel(g, m), -h), g->o), 1 / g->dx), off);
        const int x = (int)gp_clamp(floor(q.x), 0, gp_max(0, nx - 2)), y = (int)gp_clamp(floor(q.y), 0, gp_max(0, ny - 2)), z = (int)gp_clamp(floor(q.z), 0, gp_max(0, nz - 2)); double lo = 1e300, hi = -1e300; for (int e = 0; e < 8; e++) { const double t = a[(size_t)(x + (e & 1 && nx > 1)) + (size_t)nx * ((size_t)(y + (e & 2 && ny > 1)) + (size_t)ny * (size_t)(z + (e & 4 && nz > 1)))]; lo = gp_min(lo, t); hi = gp_max(hi, t); }
        r[c] = gp_clamp(f[c] + 0.5 * (a[c] - r[c]), lo, hi); }
    free(f); *field = r; free(a);
}
static void gp_advect_all(GpGrid *g, double h, int scalars) {
    double *u = gp_grow(NULL, 8 * gp_cells(g, 0)), *v = gp_grow(NULL, 8 * gp_cells(g, 1)), *w = gp_grow(NULL, 8 * gp_cells(g, 2)); memcpy(u, g->u, 8 * gp_cells(g, 0)); memcpy(v, g->v, 8 * gp_cells(g, 1)); memcpy(w, g->w, 8 * gp_cells(g, 2));
    if (scalars) { gp_advect(g, &g->smoke, g->nx, g->ny, g->nz, gp_v(0.5, 0.5, 0.5), h); gp_advect(g, &g->heat, g->nx, g->ny, g->nz, gp_v(0.5, 0.5, 0.5), h); }
    gp_advect(g, &u, g->nx + 1, g->ny, g->nz, gp_v(0, 0.5, 0.5), h); gp_advect(g, &v, g->nx, g->ny + 1, g->nz, gp_v(0.5, 0, 0.5), h); gp_advect(g, &w, g->nx, g->ny, g->nz + 1, gp_v(0.5, 0.5, 0), h); free(g->u); free(g->v); free(g->w); g->u = u; g->v = v; g->w = w;
}
/* fumaca: buoy = subida por grau (g / 300 K para ar), weight = peso da fumaca, swirl = devolve o redemoinho que a grade come */
static void gp_smoke_step(GpGrid *g, const GpWorld *w, double h) {
    const unsigned fp = gp_fp_enter(); gp_grid_solids(g, w); const size_t n = gp_cells(g, 3); for (size_t c = 0; c < n; c++) if (g->cell[c] != GP_WALL) g->cell[c] = GP_WET;
    gp_advect_all(g, h, 1);
    for (int k = 0; k < g->nz; k++) for (int j = 1; j < g->ny; j++) for (int i = 0; i < g->nx; i++) { const size_t a = GP_C(g, i, j, k), b = GP_C(g, i, j - 1, k); g->v[GP_FV(g, i, j, k)] += h * 0.5 * (g->buoy * (g->heat[a] + g->heat[b]) - g->weight * (g->smoke[a] + g->smoke[b])); }
    if (g->swirl > 0) {
        GpV *c = gp_zero(sizeof(GpV) * n), *u = gp_zero(sizeof(GpV) * n); GP_EACH(g) u[GP_C(g, i, j, k)] = gp_mul(gp_v(g->u[GP_FU(g, i, j, k)] + g->u[GP_FU(g, i + 1, j, k)], g->v[GP_FV(g, i, j, k)] + g->v[GP_FV(g, i, j + 1, k)], g->w[GP_FW(g, i, j, k)] + g->w[GP_FW(g, i, j, k + 1)]), 0.5);
#define GP_IN(g, M) for (int k = 1; k + 1 < (g)->nz; k++) for (int j = 1; j + 1 < (g)->ny; j++) for (int i = 1; i + 1 < (g)->nx; i++) M
        const size_t sx = 1, sy = (size_t)g->nx, sz = sy * (size_t)g->ny; const double q = 0.5 / g->dx; GP_IN(g, { const size_t e = GP_C(g, i, j, k); c[e] = gp_mul(gp_v(u[e + sy].z - u[e - sy].z - u[e + sz].y + u[e - sz].y, u[e + sz].x - u[e - sz].x - u[e + sx].z + u[e - sx].z, u[e + sx].y - u[e - sx].y - u[e + sy].x + u[e - sy].x), q); })
        GP_IN(g, { const size_t e = GP_C(g, i, j, k); const GpV gr = gp_v(gp_len(c[e + sx]) - gp_len(c[e - sx]), gp_len(c[e + sy]) - gp_len(c[e - sy]), gp_len(c[e + sz]) - gp_len(c[e - sz])); const double l = gp_len(gr); if (l < 1e-9) continue; const GpV f = gp_mul(gp_cross(gp_mul(gr, 1 / l), c[e]), 0.5 * h * g->swirl * g->dx); g->u[GP_FU(g, i, j, k)] += f.x; g->u[GP_FU(g, i + 1, j, k)] += f.x; g->v[GP_FV(g, i, j, k)] += f.y; g->v[GP_FV(g, i, j + 1, k)] += f.y; g->w[GP_FW(g, i, j, k)] += f.z; g->w[GP_FW(g, i, j, k + 1)] += f.z; })
        free(c); free(u);
    }
    if (g->fade > 0) { const double q = gp_exp(-g->fade * h); for (size_t c = 0; c < n; c++) { g->smoke[c] *= q; g->heat[c] *= q; } }
    gp_project(g, 1e-4, 400); gp_fp_leave(fp);
}
/* ---- agua com particulas ---- */
static void gp_water_fill(GpGrid *g, GpV lo, GpV hi, GpRng *r) {      /* 8 particulas por celula, sorteadas dentro do seu octante */
    const double q = g->dx / 2; for (double z = lo.z + q / 2; z < hi.z; z += q) for (double y = lo.y + q / 2; y < hi.y; y += q) for (double x = lo.x + q / 2; x < hi.x; x += q) { if (g->np + 1 > g->cp) { g->cp = (g->np + 1) * 3 / 2 + 64; g->pp = gp_grow(g->pp, sizeof(GpV) * (size_t)g->cp); g->pv = gp_grow(g->pv, sizeof(GpV) * (size_t)g->cp); g->pc = gp_grow(g->pc, sizeof(GpM) * (size_t)g->cp); }
        g->pp[g->np] = gp_v(x + gp_range(r, -0.2, 0.2) * q, y + gp_range(r, -0.2, 0.2) * q, z + gp_range(r, -0.2, 0.2) * q); g->pv[g->np] = gp_v(0, 0, 0); memset(&g->pc[g->np++], 0, sizeof(GpM)); }
}
static void gp_water_faces(GpGrid *g, double *wt[3], int out) {      /* out 0: particula -> faces; 1: faces -> particula */
    const GpV off[3] = {{0, .5, .5}, {.5, 0, .5}, {.5, .5, 0}}; double *f[3] = {g->u, g->v, g->w};
    for (int a = 0; a < 3; a++) { const int nx = g->nx + (a == 0), ny = g->ny + (a == 1), nz = g->nz + (a == 2);
        for (int p = 0; p < g->np; p++) { const GpV q = gp_sub(gp_mul(gp_sub(g->pp[p], g->o), 1 / g->dx), off[a]); const int i = (int)floor(q.x), j = (int)floor(q.y), k = (int)floor(q.z); const double fx = q.x - i, fy = q.y - j, fz = q.z - k; double v = 0; GpV gr = {0, 0, 0}; const double *C = g->pc[p].m + 3 * a, pv = gp_at(g->pv[p], a);
            for (int e = 0; e < 8; e++) { const int dx = e & 1, dy = e >> 1 & 1, dz = e >> 2, x = i + dx, y = j + dy, z = k + dz; if (x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz) continue; const double wx = dx ? fx : 1 - fx, wy = dy ? fy : 1 - fy, wz = dz ? fz : 1 - fz, m = wx * wy * wz; const size_t c = (size_t)x + (size_t)nx * ((size_t)y + (size_t)ny * (size_t)z);
                if (!out) { wt[a][c] += m; f[a][c] += m * (pv + (C[0] * (dx - fx) + C[1] * (dy - fy) + C[2] * (dz - fz)) * g->dx); }
                else { v += m * f[a][c]; gr.x += (dx ? 1 : -1) * wy * wz * f[a][c]; gr.y += (dy ? 1 : -1) * wx * wz * f[a][c]; gr.z += (dz ? 1 : -1) * wx * wy * f[a][c]; } }
            if (out) { double *D = g->pc[p].m + 3 * a; D[0] = gr.x / g->dx; D[1] = gr.y / g->dx; D[2] = gr.z / g->dx; if (a == 0) g->pv[p].x = v; else if (a == 1) g->pv[p].y = v; else g->pv[p].z = v; } } }
}
static void gp_water_step(GpGrid *g, const GpWorld *w, double h) {
    const unsigned fp = gp_fp_enter(); gp_grid_solids(g, w); double *f[3] = {g->u, g->v, g->w}, *wt[3]; for (int a = 0; a < 3; a++) { wt[a] = gp_zero(8 * gp_cells(g, a)); memset(f[a], 0, 8 * gp_cells(g, a)); }
    gp_water_faces(g, wt, 0); for (int a = 0; a < 3; a++) { const size_t n = gp_cells(g, a); for (size_t c = 0; c < n; c++) if (wt[a][c] > 0) f[a][c] /= wt[a][c]; }
    for (int p = 0; p < g->np; p++) { const GpV q = gp_mul(gp_sub(g->pp[p], g->o), 1 / g->dx); const int i = (int)floor(q.x), j = (int)floor(q.y), k = (int)floor(q.z); if (i < 0 || j < 0 || k < 0 || i >= g->nx || j >= g->ny || k >= g->nz) continue; unsigned char *c = &g->cell[GP_C(g, i, j, k)]; if (*c != GP_WALL) *c = GP_WET; }
    { const size_t n = gp_cells(g, 1); for (size_t c = 0; c < n; c++) g->v[c] -= g->gravity * h; }
    gp_project(g, 1e-3, 400);
    for (int a = 0; a < 3; a++) {      /* espalha a velocidade para o ar em volta, por tres camadas, para a particula da borda ler algo certo */
        const int nx = g->nx + (a == 0), ny = g->ny + (a == 1), nz = g->nz + (a == 2); const size_t n = gp_cells(g, a); unsigned char *ok = gp_zero(n); const int di = a == 0, dj = a == 1, dk = a == 2;
        for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const int A = gp_cell_at(g, i, j, k), B = gp_cell_at(g, i - di, j - dj, k - dk); ok[(size_t)i + (size_t)nx * ((size_t)j + (size_t)ny * (size_t)k)] = A == GP_WET || B == GP_WET ? 1 : 0; }
        for (int lay = 1; lay <= 3; lay++) for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const size_t c = (size_t)i + (size_t)nx * ((size_t)j + (size_t)ny * (size_t)k); if (ok[c]) continue; double s = 0; int m = 0; const int st[3] = {1, nx, nx * ny}, x[3] = {i, j, k}, N[3] = {nx, ny, nz}; for (int e = 0; e < 3; e++) { if (x[e] > 0 && ok[c - (size_t)st[e]] && ok[c - (size_t)st[e]] <= lay) { s += f[a][c - (size_t)st[e]]; m++; } if (x[e] + 1 < N[e] && ok[c + (size_t)st[e]] && ok[c + (size_t)st[e]] <= lay) { s += f[a][c + (size_t)st[e]]; m++; } } if (m) { f[a][c] = s / m; ok[c] = (unsigned char)(lay + 1); } }
        free(ok);
    }
    gp_water_faces(g, wt, 1);
    const double e = 0.01 * g->dx; for (int p = 0; p < g->np; p++) { const GpV a = gp_mad(g->pp[p], g->pv[p], 0.5 * h); GpV q = gp_mad(g->pp[p], gp_grid_vel(g, a), h); const GpV lo = gp_v(g->open & 1 ? -1e9 : g->o.x + e, g->open & 4 ? -1e9 : g->o.y + e, g->open & 16 ? -1e9 : g->o.z + e), hi = gp_v(g->open & 2 ? 1e9 : g->o.x + g->nx * g->dx - e, g->open & 8 ? 1e9 : g->o.y + g->ny * g->dx - e, g->open & 32 ? 1e9 : g->o.z + g->nz * g->dx - e); q = gp_vmin(gp_vmax(q, lo), hi);
        const GpV c = gp_mul(gp_sub(q, g->o), 1 / g->dx); const int i = (int)floor(c.x), j = (int)floor(c.y), k = (int)floor(c.z); if (i >= 0 && j >= 0 && k >= 0 && i < g->nx && j < g->ny && k < g->nz && g->cell[GP_C(g, i, j, k)] == GP_WALL) q = g->pp[p];      /* entrou numa parede: fica onde estava */
        g->pp[p] = q; }
    int m = 0; for (int p = 0; p < g->np; p++) { const GpV c = gp_mul(gp_sub(g->pp[p], g->o), 1 / g->dx); if (c.x < -4 || c.y < -4 || c.z < -4 || c.x > g->nx + 4 || c.y > g->ny + 64 || c.z > g->nz + 4) continue; g->pp[m] = g->pp[p]; g->pv[m] = g->pv[p]; g->pc[m++] = g->pc[p]; } g->np = m;      /* saiu por um lado aberto */
    for (int a = 0; a < 3; a++) free(wt[a]);
    gp_fp_leave(fp);
}
/* ---- aguas rasas: lago, rio, enchente ---- */
typedef struct { int nx, nz; double dx, *h, *b, *u, *w, damp; GpV o; } GpLake;      /* h: coluna de agua; b: fundo; u, w nas faces */
static GpLake *gp_lake(int nx, int nz, double dx, GpV o) { GpLake *l = gp_zero(sizeof *l); l->nx = nx; l->nz = nz; l->dx = dx; l->o = o; l->h = gp_zero(8 * (size_t)nx * (size_t)nz); l->b = gp_zero(8 * (size_t)nx * (size_t)nz); l->u = gp_zero(8 * (size_t)(nx + 1) * (size_t)nz); l->w = gp_zero(8 * (size_t)nx * (size_t)(nz + 1)); return l; }
static void gp_lake_free(GpLake *l) { if (l) { free(l->h); free(l->b); free(l->u); free(l->w); free(l); } }
static void gp_lake_step(GpLake *l, double dt) {
    const unsigned fp = gp_fp_enter(); const int nx = l->nx, nz = l->nz; double *qx = gp_grow(NULL, 8 * (size_t)(nx + 1) * (size_t)nz), *qz = gp_grow(NULL, 8 * (size_t)nx * (size_t)(nz + 1)), *out = gp_grow(NULL, 8 * (size_t)nx * (size_t)nz);
#define GP_H(i, j) l->h[(size_t)(j) * (size_t)nx + (size_t)(i)]
#define GP_B(i, j) l->b[(size_t)(j) * (size_t)nx + (size_t)(i)]
#define GP_LU(i, j) l->u[(size_t)(j) * (size_t)(nx + 1) + (size_t)(i)]
#define GP_LW(i, j) l->w[(size_t)(j) * (size_t)nx + (size_t)(i)]
#define GP_QX(i, j) qx[(size_t)(j) * (size_t)(nx + 1) + (size_t)(i)]
#define GP_QZ(i, j) qz[(size_t)(j) * (size_t)nx + (size_t)(i)]
    double left = dt; while (left > 1e-12) {
        double c = 1e-9; for (int k = 0; k < nx * nz; k++) c = gp_max(c, sqrt(GP_G * l->h[k])); for (int k = 0; k < (nx + 1) * nz; k++) c = gp_max(c, fabs(l->u[k])); for (int k = 0; k < nx * (nz + 1); k++) c = gp_max(c, fabs(l->w[k])); const double h = gp_min(left, 0.35 * l->dx / c); left -= h; const double k = h / l->dx;
        /* velocidade: desnivel da superficie; face seca contra um degrau nao deixa passar */
        for (int j = 0; j < nz; j++) for (int i = 1; i < nx; i++) { const double a = GP_H(i - 1, j), b = GP_H(i, j), sa = a + GP_B(i - 1, j), sb = b + GP_B(i, j); double u = GP_LU(i, j); if ((a < 1e-6 && sa >= sb) || (b < 1e-6 && sb >= sa)) u = 0; else u -= GP_G * k * (sb - sa); GP_LU(i, j) = gp_clamp(u, -0.5 / k, 0.5 / k) / (1 + h * l->damp); }
        for (int j = 1; j < nz; j++) for (int i = 0; i < nx; i++) { const double a = GP_H(i, j - 1), b = GP_H(i, j), sa = a + GP_B(i, j - 1), sb = b + GP_B(i, j); double u = GP_LW(i, j); if ((a < 1e-6 && sa >= sb) || (b < 1e-6 && sb >= sa)) u = 0; else u -= GP_G * k * (sb - sa); GP_LW(i, j) = gp_clamp(u, -0.5 / k, 0.5 / k) / (1 + h * l->damp); }
        for (int j = 0; j < nz; j++) for (int i = 0; i <= nx; i++) GP_QX(i, j) = i && i < nx ? GP_LU(i, j) * k * GP_H(GP_LU(i, j) > 0 ? i - 1 : i, j) : 0;      /* agua que sai de quem esta contra a corrente */
        for (int j = 0; j <= nz; j++) for (int i = 0; i < nx; i++) GP_QZ(i, j) = j && j < nz ? GP_LW(i, j) * k * GP_H(i, GP_LW(i, j) > 0 ? j - 1 : j) : 0;
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { const double o = gp_max(0, GP_QX(i + 1, j)) + gp_max(0, -GP_QX(i, j)) + gp_max(0, GP_QZ(i, j + 1)) + gp_max(0, -GP_QZ(i, j)); out[j * nx + i] = o > GP_H(i, j) ? GP_H(i, j) / o : 1; }      /* nunca tira mais do que tem */
        for (int j = 0; j < nz; j++) for (int i = 1; i < nx; i++) GP_QX(i, j) *= out[j * nx + (GP_QX(i, j) > 0 ? i - 1 : i)];
        for (int j = 1; j < nz; j++) for (int i = 0; i < nx; i++) GP_QZ(i, j) *= out[(GP_QZ(i, j) > 0 ? j - 1 : j) * nx + i];
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) GP_H(i, j) = gp_max(0, GP_H(i, j) + GP_QX(i, j) - GP_QX(i + 1, j) + GP_QZ(i, j) - GP_QZ(i, j + 1));
    }
    free(qx); free(qz); free(out); gp_fp_leave(fp);
}
static double gp_lake_level(const GpLake *l, double x, double z, GpV *n) {      /* altura da superficie no mundo; n = normal */
    const double fx = (x - l->o.x) / l->dx - 0.5, fz = (z - l->o.z) / l->dx - 0.5; const int i = (int)gp_clamp(floor(fx), 0, l->nx - 2), j = (int)gp_clamp(floor(fz), 0, l->nz - 2); const double a = gp_clamp(fx - i, 0, 1), b = gp_clamp(fz - j, 0, 1); const int nx = l->nx;
    const double s0 = GP_H(i, j) + GP_B(i, j), s1 = GP_H(i + 1, j) + GP_B(i + 1, j), s2 = GP_H(i, j + 1) + GP_B(i, j + 1), s3 = GP_H(i + 1, j + 1) + GP_B(i + 1, j + 1); if (n) *n = gp_norm(gp_v(-((s1 - s0) * (1 - b) + (s3 - s2) * b) / l->dx, 1, -((s2 - s0) * (1 - a) + (s3 - s1) * a) / l->dx)); return l->o.y + (s0 * (1 - a) + s1 * a) * (1 - b) + (s2 * (1 - a) + s3 * a) * b;
}
/* empuxo exato do volume submerso (casco cortado pelo plano da agua; esfera pela calota) e arrasto da agua. l NULL: superficie plana em level */
static double gp_float(GpWorld *w, int id, const GpLake *l, double level, double rho, double cd, double h) {
    GpBody *b = &w->b[id]; double wet = 0, lift = 0; const int up = b->awake; if (b->type != GP_DYN || b->dead) return 0;
    for (int i = 0; i < w->ns; i++) { const GpShape *s = &w->s[i]; if (s->dead || s->body != id) continue; const GpX x = gp_xmul(b->x, s->at); GpV n = {0, 1, 0}; const double y = l ? gp_lake_level(l, x.p.x, x.p.z, &n) : level; GpV c = {0, 0, 0}; double V = 0, all = 0; const GpV sp = {x.p.x, y, x.p.z};
        if (s->type == GP_ROUND && s->hh <= 0) { const double t = gp_clamp(s->r - gp_dot(n, gp_sub(x.p, sp)), 0, 2 * s->r), r = s->r; all = 4.0 / 3 * GP_PI * r * r * r; V = GP_PI * t * t * (3 * r - t) / 3; if (V > 0) c = gp_mad(x.p, n, -0.75 * (2 * r - t) * (2 * r - t) / (3 * r - t)); }
        else if (s->type == GP_HULL || s->type == GP_ROUND) { GpPoly p = s->type == GP_HULL ? gp_hull_poly(s->hull) : gp_poly_prism(16, s->r * 1.0129, s->r * 1.0129, 2 * s->hh + 4.0 / 3 * s->r); all = gp_poly_mass(&p, NULL, NULL); const GpV ln = gp_unrot(x.q, n); gp_poly_cut(&p, ln, gp_dot(n, gp_sub(sp, x.p)), 0); V = gp_poly_mass(&p, &c, NULL); c = gp_xp(x, c); gp_poly_free(&p); }
        if (!(V > 0)) continue; wet += V; lift += n.y * rho * gp_len(w->gravity) * V; if (up) gp_push(b, c, gp_mul(n, rho * gp_len(w->gravity) * V * h));
        if (!up) continue;
        const GpV u = gp_neg(gp_vel(b, c)); const double sp2 = gp_len(u), area = gp_pow(all, 2.0 / 3) * V / all, q = 0.5 * rho * cd * area * sp2 * h; gp_push(b, c, gp_mul(u, q / gp_max(1, q * b->im)));
        if (V < 0.999 * all) { const double k = 0.3 * sqrt(gp_len(w->gravity) / gp_pow(all, 1.0 / 3)) * rho * V * h; gp_push(b, c, gp_mul(n, gp_dot(u, n) * k / (1 + k * b->im))); }      /* quem balanca na superficie faz onda e perde energia com ela */
        const double k = h * 2 * V / all * rho * all * b->im; b->w = gp_mul(b->w, 1 / (1 + k)); }
    if (fabs(lift - b->m * gp_len(w->gravity)) > 0.01 * b->m * gp_len(w->gravity) && wet > 0) gp_wake(w, id);      /* subindo devagar ainda nao e repouso; a agua que mudou acorda quem dormia */
    return wet;
}
