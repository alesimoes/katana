/* ---------- body/world_check.c: invariantes medidos na geometria pronta, sem confiar no que o gerador quis fazer ----------
 *  1. nada flutua: grafo de contato entre todas as pecas; cada grupo ligado precisa tocar o chao;
 *  2. sem sobreposicao: pecas solidas de objetos diferentes nao se atravessam (eixos separadores, tolerancia de 1,5 cm);
 *  3. portas: vao dentro da escala, livre de obstaculo, com piso dos dois lados;
 *  4. degraus iguais e dentro da escala; o relevo nao entra em piso; a estrada assenta no relevo; o rio so desce e cabe no leito;
 *  5. faixa livre da calcada vazia ate 2,10 m;
 *  6. uma pessoa (0,40 m de largura, 2,00 m de altura livre, degrau de ate 0,19 m) anda da rua ate cada comodo. */
typedef struct { int fails; char first[240]; int parts, contacts, doors, rooms, cells, steps; double secs; } WoReport;
static WoReport g_rep;
static void wo_bad(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void wo_bad(const char *fmt, ...) {
    if (!g_rep.fails++) { va_list ap; va_start(ap, fmt); vsnprintf(g_rep.first, sizeof g_rep.first, fmt, ap); va_end(ap); }
    if (getenv("WO_CHECK_ALL")) { va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap); fputc('\n', stderr); }
}
/* penetracao entre duas caixas orientadas: menor sobreposicao entre os 15 eixos; negativa = separadas (limite inferior da distancia) */
static double wo_pen(const WoPart *a, const WoPart *b, double ka, double kb) {
    const double d[3] = {b->c[0] - a->c[0], b->c[1] - a->c[1], b->c[2] - a->c[2]}; double best = 1e9;
    for (int i = 0; i < 15; i++) {
        double L[3];
        if (i < 3) memcpy(L, a->r + i * 3, sizeof L); else if (i < 6) memcpy(L, b->r + (i - 3) * 3, sizeof L);
        else { const double *u = a->r + (i - 6) / 3 * 3, *v = b->r + (i - 6) % 3 * 3; L[0] = u[1] * v[2] - u[2] * v[1]; L[1] = u[2] * v[0] - u[0] * v[2]; L[2] = u[0] * v[1] - u[1] * v[0]; const double q = sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]); if (q < 1e-3) continue; for (int k = 0; k < 3; k++) L[k] /= q; }
        double s = 0; for (int k = 0; k < 3; k++) s += ka * a->h[k] * fabs(a->r[k * 3] * L[0] + a->r[k * 3 + 1] * L[1] + a->r[k * 3 + 2] * L[2]) + kb * b->h[k] * fabs(b->r[k * 3] * L[0] + b->r[k * 3 + 1] * L[1] + b->r[k * 3 + 2] * L[2]);
        s -= fabs(d[0] * L[0] + d[1] * L[1] + d[2] * L[2]); if (s < best) best = s;
        if (best < -0.05) return best;
    }
    return best;
}
/* grade 3D de pecas; caixas enormes (asfalto) entram em todas as celulas que tocam */
#define WO_HC 3.0
typedef struct { int nx, ny, nz; double o[3]; int *head, *next, *part; int n; float *lo, *hi; int *stamp, mark; } WoHash;
static WoHash g_hs;
static void wo_hash_build(void) {
    const int n = g_sc.np; memset(&g_hs, 0, sizeof g_hs); g_hs.lo = wo_alloc((size_t)(n + 1) * 12); g_hs.hi = wo_alloc((size_t)(n + 1) * 12); g_hs.stamp = wo_alloc((size_t)(n + 1) * sizeof(int)); double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) { const WoPart *p = &g_sc.p[i]; const double e = p->h[0] * fabs(p->r[k]) + p->h[1] * fabs(p->r[3 + k]) + p->h[2] * fabs(p->r[6 + k]) + 0.03; g_hs.lo[i * 3 + k] = (float)(p->c[k] - e); g_hs.hi[i * 3 + k] = (float)(p->c[k] + e); lo[k] = wo_min(lo[k], p->c[k] - e); hi[k] = wo_max(hi[k], p->c[k] + e); }
    memcpy(g_hs.o, lo, sizeof lo); g_hs.nx = (int)((hi[0] - lo[0]) / WO_HC) + 1; g_hs.ny = (int)((hi[1] - lo[1]) / WO_HC) + 1; g_hs.nz = (int)((hi[2] - lo[2]) / WO_HC) + 1; size_t N = (size_t)g_hs.nx * g_hs.ny * g_hs.nz; if (N > 50000000) N = 50000000; g_hs.head = wo_alloc(N * sizeof(int)); for (size_t i = 0; i < N; i++) g_hs.head[i] = -1;
    int m = 0;
    for (int i = 0; i < n; i++) { int a[3], b[3]; for (int k = 0; k < 3; k++) { a[k] = (int)((g_hs.lo[i * 3 + k] - lo[k]) / WO_HC); b[k] = (int)((g_hs.hi[i * 3 + k] - lo[k]) / WO_HC); if (a[k] < 0) a[k] = 0; }
        for (int z = a[2]; z <= b[2] && z < g_hs.nz; z++) for (int y = a[1]; y <= b[1] && y < g_hs.ny; y++) for (int x = a[0]; x <= b[0] && x < g_hs.nx; x++) { const size_t c = ((size_t)z * g_hs.ny + y) * g_hs.nx + x; const int used = m; int m2 = m; *WO_PUSH(g_hs.next, m2) = g_hs.head[c]; *WO_PUSH(g_hs.part, m) = i; g_hs.head[c] = used; } }
    g_hs.n = m;
}
/* pecas cuja caixa alinhada toca a regiao; devolve quantas (ate cap) */
static int wo_query(const double lo[3], const double hi[3], int *out, int cap) {
    int a[3], b[3], n = 0; const int dim[3] = {g_hs.nx, g_hs.ny, g_hs.nz}; g_hs.mark++;
    for (int k = 0; k < 3; k++) { a[k] = (int)floor((lo[k] - g_hs.o[k]) / WO_HC); b[k] = (int)floor((hi[k] - g_hs.o[k]) / WO_HC); if (a[k] < 0) a[k] = 0; if (b[k] >= dim[k]) b[k] = dim[k] - 1; }
    for (int z = a[2]; z <= b[2]; z++) for (int y = a[1]; y <= b[1]; y++) for (int x = a[0]; x <= b[0]; x++) for (int e = g_hs.head[((size_t)z * g_hs.ny + y) * g_hs.nx + x]; e >= 0; e = g_hs.next[e]) {
        const int i = g_hs.part[e]; if (g_hs.stamp[i] == g_hs.mark) continue;
        g_hs.stamp[i] = g_hs.mark; const float *l = g_hs.lo + i * 3, *h = g_hs.hi + i * 3; if (l[0] > hi[0] || l[1] > hi[1] || l[2] > hi[2] || h[0] < lo[0] || h[1] < lo[1] || h[2] < lo[2]) continue;
        if (n < cap) out[n++] = i;
    }
    return n;
}
static int wo_find(int *p, int i) { while (p[i] != i) { p[i] = p[p[i]]; i = p[i]; } return i; }
static WoV wo_corner(const WoPart *p, double a, double b, double c) { a *= p->h[0]; b *= p->h[1]; c *= p->h[2]; return wo_v(p->c[0] + p->r[0] * a + p->r[3] * b + p->r[6] * c, p->c[1] + p->r[1] * a + p->r[4] * b + p->r[7] * c, p->c[2] + p->r[2] * a + p->r[5] * b + p->r[8] * c); }
static double wo_ground(double x, double z) { return g_sc.ter.h ? wo_h(x, z) : 0; }
static const char *wo_where(const WoPart *p, char *b, size_t n) { snprintf(b, n, "%s at %.2f %.2f %.2f (half %.2f %.2f %.2f, object %d)", g_wm[p->mat].name, p->c[0], p->c[1], p->c[2], p->h[0], p->h[1], p->h[2], p->ent); return b; }
/* altura da face de cima da peca na vertical do ponto; -1e9 se o ponto esta fora dela */
static double wo_top(const WoPart *p, double x, double z) {
    const double d[3] = {x - p->c[0], 0, z - p->c[2]}; double t0 = -1e9, t1 = 1e9;
    for (int k = 0; k < 3; k++) { const double *r = p->r + k * 3, o = r[0] * d[0] + r[2] * d[2], v = r[1]; if (fabs(v) < 1e-9) { if (fabs(o) > p->h[k] + 1e-6) return -1e9; continue; } const double a = (-p->h[k] - o) / v, b = (p->h[k] - o) / v; t0 = wo_max(t0, wo_min(a, b)); t1 = wo_min(t1, wo_max(a, b)); }
    if (t0 > t1) return -1e9;
    if (p->shape == WP_WEDGE) return p->c[1] - p->h[1] + p->h[1] * (1 + (p->r[6] * d[0] + p->r[8] * d[2]) / p->h[2]);
    return p->c[1] + t1;
}
/* apoio para o pe: maior superficie entre y - 0,19 e y + 0,19 */
static double wo_support(double x, double y, double z, const int *c, int n) {
    double best = wo_ground(x, z); if (best > y + 0.19 || best < y - 0.19) best = -1e9;
    for (int i = 0; i < n; i++) { const WoPart *p = &g_sc.p[c[i]]; if (!(p->flags & WF_SOLID) || (p->flags & WF_LEAF)) continue; const double t = wo_top(p, x, z); if (t <= y + 0.19 && t >= y - 0.19 && t > best) best = t; }
    if (best < -1e8) for (int k = 0; k < g_nrd && g_rd; k++) if (hypot(g_rd[k].x - x, g_rd[k].z - z) < 1.8 && fabs(g_rd[k].y - y) < 0.19) return g_rd[k].y;
    return best;
}
static int wo_blocked(double x, double y, double z, double hw, double y0, double y1, const int *c, int n, double yaw) {
    WoPart q; memset(&q, 0, sizeof q); q.c[0] = x; q.c[1] = y + (y0 + y1) / 2; q.c[2] = z; q.h[0] = q.h[2] = hw; q.h[1] = (y1 - y0) / 2; q.r[0] = q.r[8] = cos(yaw); q.r[2] = -sin(yaw); q.r[6] = sin(yaw); q.r[4] = 1;
    for (int i = 0; i < n; i++) { const WoPart *p = &g_sc.p[c[i]]; if ((p->flags & WF_SOLID) && !(p->flags & WF_LEAF) && wo_pen(&q, p, 1, 1) > 0.003) return c[i] + 1; }
    return 0;
}
/* giro da casa em que o ponto esta (ou a menos de 0,6 m): a pessoa de 0,40 m e medida no rumo das paredes, nao na diagonal delas */
static double wo_house_yaw(const WoNav *nv, double x, double y, double z) {
    for (int t = nv->t0; t < nv->t1; t++) { const WoTarget *m = &g_sc.t[t]; if (fabs(m->y - y) > 0.4 || x < m->x0 - 0.6 || x > m->x1 + 0.6 || z < m->z0 - 0.6 || z > m->z1 + 0.6) continue; const double dx = x - m->f.x, dz = z - m->f.z, lx = m->f.c * dx - m->f.s * dz, lz = m->f.s * dx + m->f.c * dz; if (lx > m->lx0 - 0.6 && lx < m->lx1 + 0.6 && lz > m->lz0 - 0.6 && lz < m->lz1 + 0.6) return m->f.yaw; }
    return 0;
}
static void wo_check_nav(const WoNav *nv) {
    const double g = 0.2; const int nx = (int)((nv->x1 - nv->x0) / g) + 1, nz = (int)((nv->z1 - nv->z0) / g) + 1; enum { LV = 10, QC = 400 };
    float *seen = wo_alloc((size_t)nx * nz * LV * sizeof *seen); unsigned char *cnt = wo_alloc((size_t)nx * nz); int *q = NULL, nq = 0, near[QC]; int *hit = wo_alloc((size_t)(nv->t1 - nv->t0 + 1) * sizeof *hit);
#define VISIT(i, j, yy) (seen[((size_t)(j) * nx + (i)) * LV + cnt[(size_t)(j) * nx + (i)]] = (float)(yy), *WO_PUSH(q, nq) = ((j) * nx + (i)) * LV + cnt[(size_t)(j) * nx + (i)]++)
    const int si = (int)((nv->start.x - nv->x0) / g + 0.5), sj = (int)((nv->start.z - nv->z0) / g + 0.5); if (si < 0 || sj < 0 || si >= nx || sj >= nz) { wo_bad("%s: the walk starts outside its area", nv->what); return; }
    VISIT(si, sj, nv->start.y);
    for (int h = 0; h < nq; h++) {
        const int cell = q[h] / LV, i = cell % nx, j = cell / nx; const double x = nv->x0 + i * g, z = nv->z0 + j * g, y = seen[q[h]]; g_rep.cells++;
        for (int t = nv->t0; t < nv->t1; t++) { const WoTarget *m = &g_sc.t[t]; if (fabs(m->y - y) > 0.1 || x < m->x0 || x > m->x1 || z < m->z0 || z > m->z1) continue; const double dx = x - m->f.x, dz = z - m->f.z, lx = m->f.c * dx - m->f.s * dz, lz = m->f.s * dx + m->f.c * dz; if (lx > m->lx0 && lx < m->lx1 && lz > m->lz0 && lz < m->lz1) hit[t - nv->t0]++; }
        const double lo[3] = {x - 0.45, y - 0.4, z - 0.45}, hi[3] = {x + 0.45, y + 2.3, z + 0.45}; const int n = wo_query(lo, hi, near, QC);
        for (int k = 0; k < 4; k++) {
            const int a = i + (k == 0) - (k == 1), b = j + (k == 2) - (k == 3); if (a < 0 || b < 0 || a >= nx || b >= nz) continue;
            const double X = nv->x0 + a * g, Z = nv->z0 + b * g, Y = wo_support(X, y, Z, near, n); if (Y < -1e8) continue;
            const size_t c = (size_t)b * nx + a; int old = cnt[c] >= LV; for (int e = 0; e < cnt[c] && !old; e++) old = fabs(seen[c * LV + e] - Y) < 0.09;
            if (old || wo_blocked(X, Y, Z, 0.2, 0.2, 2.0, near, n, wo_house_yaw(nv, X, Y, Z))) continue;
            VISIT(a, b, Y);
        }
    }
#undef VISIT
    for (int t = nv->t0; t < nv->t1; t++) { const WoTarget *m = &g_sc.t[t]; g_rep.rooms++; if (hit[t - nv->t0] < 2) wo_bad("%s: no walkable path from the street to the %s at %.1f %.1f %.1f", nv->what, g_wr_name[m->type], (m->x0 + m->x1) / 2, m->y, (m->z0 + m->z1) / 2); }
    wo_free(seen); wo_free(cnt); wo_free(hit); wo_free(q);
}
static void wo_check_doors(void) {
    int near[400];
    for (int i = 0; i < g_sc.nd; i++) {
        const WoDoor *d = &g_sc.d[i]; const WoF f = d->f; g_rep.doors++;
        if (d->w < g_wo_ws[WS_DOOR_W].min - 1e-6 || d->w > g_wo_ws[WS_DOOR_W].max || d->h < g_wo_ws[WS_DOOR_H].min - 1e-6 || d->h > g_wo_ws[WS_DOOR_H].max) wo_bad("door of %.2f x %.2f m is out of human scale", d->w, d->h);
        const double lo[3] = {f.x - 1, f.y - 0.4, f.z - 1}, hi[3] = {f.x + 1, f.y + 2.3, f.z + 1}; const int n = wo_query(lo, hi, near, 400);
        WoPart q; memset(&q, 0, sizeof q); const double e = d->kind == WD_ELEV ? 0 : 0.3; q.c[0] = f.x; q.c[1] = f.y + d->h / 2 + 0.01; q.c[2] = f.z; q.h[0] = d->w / 2 - 0.005; q.h[1] = d->h / 2 - 0.02; q.h[2] = d->t / 2 + e; q.r[0] = q.r[8] = f.c; q.r[2] = -f.s; q.r[6] = f.s; q.r[4] = 1;
        for (int k = 0; k < n; k++) { const WoPart *p = &g_sc.p[near[k]]; char b[160]; if ((p->flags & WF_SOLID) && !(p->flags & (WF_LEAF | WF_FLOOR | WF_GROUND)) && wo_pen(&q, p, 1, 1) > 0.004) { wo_bad("door at %.2f %.2f %.2f is blocked by %s", f.x, f.y, f.z, wo_where(p, b, sizeof b)); break; } }
        if (d->kind == WD_ELEV) continue;
        for (int s = -1; s <= 1; s += 2) { const WoV p = wo_at(f, 0, 0, s * (d->t / 2 + 0.3)); if (wo_support(p.x, f.y, p.z, near, n) < -1e8) wo_bad("door at %.2f %.2f %.2f has no floor on side %d", f.x, f.y, f.z, s); }
    }
}
static void wo_check(void) {
    memset(&g_rep, 0, sizeof g_rep); if (g_sc.bad) { wo_bad("%s", g_sc.bad); return; } const int n = g_sc.np; wo_hash_build(); int *uf = wo_alloc((size_t)(n + 2) * sizeof *uf), *near = wo_alloc(8192 * sizeof *near); char b1[160], b2[160]; g_rep.parts = n;
    for (int i = 0; i <= n; i++) uf[i] = i;      /* n: o chao */
    for (int i = 0; i < n; i++) {
        const WoPart *p = &g_sc.p[i]; int touch = 0, all = 1;
        for (int k = 0; k < 9; k++) { const WoV c = wo_corner(p, k == 8 ? 0 : k & 1 ? 1 : -1, k == 8 ? -1 : k & 2 ? 1 : -1, k == 8 ? 0 : k & 4 ? 1 : -1); const int g = wo_ground(c.x, c.z) >= c.y - 0.02; touch |= g; if (!(k & 2) && k < 8) all &= g; }
        if (p->flags & WF_FOOT) { all = 1; for (int k = 0; k < 4; k++) { const WoV c = wo_corner(p, k & 1 ? 0.5 : -0.5, -0.85, k & 2 ? 0.5 : -0.5); all &= wo_ground(c.x, c.z) >= c.y - 0.02; } }      /* pedra: a base do elipsoide, nao a quina da caixa */
        if (touch) uf[wo_find(uf, i)] = wo_find(uf, n);
        if (g_sc.ter.h && !all && (p->flags & WF_FOUND) && p->h[0] > 0.5 && p->h[2] > 0.5) {      /* canto sobre um piso externo tambem vale */
            all = 1;
            for (int k = 0; k < 4; k++) { const WoV c = wo_corner(p, k & 1 ? 1 : -1, -1, k & 2 ? 1 : -1); int held = wo_ground(c.x, c.z) >= c.y - 0.02; const double lo[3] = {c.x, c.y - 0.1, c.z}, hi[3] = {c.x, c.y + 3, c.z}; const int m = wo_query(lo, hi, near, 8192); for (int q = 0; q < m && !held; q++) held = (g_sc.p[near[q]].flags & WF_GROUND) && wo_top(&g_sc.p[near[q]], c.x, c.z) >= c.y - 0.02; all &= held; }
        }
        if (g_sc.ter.h && !all && ((p->flags & WF_FOOT) || ((p->flags & WF_FOUND) && p->h[0] > 0.5 && p->h[2] > 0.5))) wo_bad("base not on the ground: %s", wo_where(p, b1, sizeof b1));
        if (!isfinite(p->c[0] + p->c[1] + p->c[2]) || p->h[0] <= 0 || p->h[1] <= 0 || p->h[2] <= 0) wo_bad("bad piece: %s", wo_where(p, b1, sizeof b1));
        if (p->flags & WF_FLOOR) for (int k = 0; k < 25; k++) { const WoV c = wo_corner(p, (k % 5 - 2) / 2.0, 1, (k / 5 - 2) / 2.0); if (wo_ground(c.x, c.z) > c.y + 0.001) { wo_bad("the ground comes through a floor: %s", wo_where(p, b1, sizeof b1)); break; } }
    }
    for (int i = 0; i < n; i++) {
        const WoPart *p = &g_sc.p[i]; const double lo[3] = {g_hs.lo[i * 3], g_hs.lo[i * 3 + 1], g_hs.lo[i * 3 + 2]}, hi[3] = {g_hs.hi[i * 3], g_hs.hi[i * 3 + 1], g_hs.hi[i * 3 + 2]}; const int m = p->h[0] > 25 && p->h[2] > 25 ? 0 : wo_query(lo, hi, near, 8192); double rise = 1e9, run = 0;
        for (int k = 0; k < m; k++) {
            const int j = near[k]; if (j == i) continue;
            const WoPart *q = &g_sc.p[j]; const int big = q->h[0] > 25 && q->h[2] > 25; if (j < i && !big && !(p->flags & WF_STEP)) continue;      /* cada par uma vez; o degrau olha os dois lados */
            const int o = p->flags | q->flags, a = p->flags & q->flags, same = p->ent == q->ent; const int over = !same && !(o & WF_DECAL) && !(a & (WF_SOFT | WF_GROUND)) && !((p->flags & WF_GROUND) && (q->flags & (WF_FOUND | WF_SOFT))) && !((q->flags & WF_GROUND) && (p->flags & (WF_FOUND | WF_SOFT))) && (p->flags & (WF_SOLID | WF_SOFT)) && (q->flags & (WF_SOLID | WF_SOFT));
            const int linked = wo_find(uf, i) == wo_find(uf, j), step = same && (a & WF_STEP) && q->c[1] + q->h[1] > p->c[1] + p->h[1] + 0.01; if (linked && !over && !step) continue;
            const double pen = wo_pen(p, q, 1, 1); if (pen > -0.02) { uf[wo_find(uf, i)] = wo_find(uf, j); g_rep.contacts++; }
            if (over && pen > 0.015 && (!(o & WF_SOFT) || wo_pen(p, q, p->flags & WF_SOFT ? 0.78 : 1, q->flags & WF_SOFT ? 0.78 : 1) > 0.015)) wo_bad("overlap of %.3f m: %s with %s", pen, wo_where(p, b1, sizeof b1), wo_where(q, b2, sizeof b2));
            if (step && pen > -0.02) { const double d = q->c[1] + q->h[1] - p->c[1] - p->h[1]; if (d < rise) { rise = d; run = fabs(p->h[0] - q->h[0]) < 1e-6 && fabs(p->h[2] - q->h[2]) < 1e-6 ? hypot(p->c[0] - q->c[0], p->c[2] - q->c[2]) : 0; } }
        }
        if (rise < 1e8) { g_rep.steps++; if (rise < g_wo_ws[WS_RISER].min || rise > g_wo_ws[WS_RISER].max) wo_bad("step of %.3f m: %s", rise, wo_where(p, b1, sizeof b1)); if (run > 0.01 && (run < g_wo_ws[WS_TREAD].min - 0.001 || run > g_wo_ws[WS_TREAD].max)) wo_bad("tread of %.3f m: %s", run, wo_where(p, b1, sizeof b1)); }
    }
    for (int i = 0, g = wo_find(uf, n); i < n; i++) if (wo_find(uf, i) != g) wo_bad("floating: %s", wo_where(&g_sc.p[i], b1, sizeof b1));
    for (int i = 0; i < g_sc.nb; i++) {
        const WoBand *b = &g_sc.b[i]; const double R = hypot(b->hx, b->hz), lo[3] = {b->f.x - R, b->f.y, b->f.z - R}, hi[3] = {b->f.x + R, b->f.y + 2.1, b->f.z + R}; const int m = wo_query(lo, hi, near, 8192); WoPart q; memset(&q, 0, sizeof q); q.c[0] = b->f.x; q.c[1] = b->f.y + 1.08; q.c[2] = b->f.z; q.h[0] = b->hx; q.h[1] = 1.02; q.h[2] = b->hz; q.r[0] = q.r[8] = b->f.c; q.r[2] = -b->f.s; q.r[6] = b->f.s; q.r[4] = 1;
        for (int k = 0; k < m; k++) { const WoPart *p = &g_sc.p[near[k]]; if ((p->flags & (WF_SOLID | WF_SOFT)) && !(p->flags & (WF_GROUND | WF_DECAL)) && wo_pen(&q, p, 1, p->flags & WF_SOFT ? 0.85 : 1) > 0.01) { wo_bad("sidewalk free band blocked by %s", wo_where(p, b1, sizeof b1)); break; } }
    }
    for (int i = 0; i < g_sc.nm; i++) if (!strcmp(g_sc.m[i].name, "road") || !strcmp(g_sc.m[i].name, "driveway")) for (int k = 0; k < g_sc.m[i].ni; k += 3) {
        const WoMesh *m = &g_sc.m[i]; const float *a = m->v[m->ix[k]].p, *b = m->v[m->ix[k + 1]].p, *c = m->v[m->ix[k + 2]].p; const double x = (a[0] + b[0] + c[0]) / 3, y = (a[1] + b[1] + c[1]) / 3, z = (a[2] + b[2] + c[2]) / 3, h = wo_h(x, z); if (y < h || y > h + 0.6) wo_bad("%s %s the ground by %.2f m at %.1f %.1f", m->name, y < h ? "is under" : "is above", fabs(y - h), x, z); }
    for (int k = 0; k < g_sc.nr; k++) for (int i = g_sc.rseg[k][0]; i < g_sc.rseg[k][1]; i++) {
        const WoRiv *p = &g_sc.rv[i]; const double y = wo_h(p->x, p->z); if (y > p->level - 0.05) wo_bad("the river is dry at %.1f %.1f (ground %.2f, water %.2f)", p->x, p->z, y, p->level);
        if (i > g_sc.rseg[k][0] && p->level > p[-1].level + 1e-9) wo_bad("the river runs uphill at %.1f %.1f", p->x, p->z);
        if (i > g_sc.rseg[k][0] + 1 && i + 2 < g_sc.rseg[k][1]) { const WoV u = wo_norm(wo_v(p[1].x - p[-1].x, 0, p[1].z - p[-1].z)); const double w = p->w / 2 + 1.8 * g_sc.ter.cell; for (int s = -1; s <= 1; s += 2) { const double x = p->x + s * u.z * w, z = p->z - s * u.x * w; if (fabs(x) < -g_sc.ter.ox && fabs(z) < -g_sc.ter.oz && wo_river_near(x, z, NULL) > 1.77 * g_sc.ter.cell && wo_h(x, z) < p->level - 0.08) wo_bad("water hangs over its bank at %.1f %.1f (ground %.2f, water %.2f)", x, z, wo_h(x, z), p->level); } }
    }
    for (int i = 1; i < g_nrd && g_rd; i++) { const double g = fabs(g_rd[i].y - g_rd[i - 1].y) / wo_max(0.2, hypot(g_rd[i].x - g_rd[i - 1].x, g_rd[i].z - g_rd[i - 1].z)); if (g > g_wo_ws[WS_ROAD_GRADE].max) wo_bad("road grade of %.0f%% at %.1f %.1f", g * 100, g_rd[i].x, g_rd[i].z); }
    wo_check_doors(); for (int i = 0; i < g_sc.nnav; i++) wo_check_nav(&g_sc.nav[i]);
}
