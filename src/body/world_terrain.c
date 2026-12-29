/* ---------- body/world_terrain.c: relevo com erosao, drenagem e rios ----------
 * O relevo e simulado numa malha fina fixa (a paisagem nao muda com o nivel de detalhe) e depois amostrado na malha final.
 *  - erosao por gotas: cada gota desce o gradiente, carrega ou deposita conforme velocidade, inclinacao e agua que resta;
 *  - queda de encosta: o que passa do angulo de repouso escorrega;
 *  - drenagem: inundacao a partir da foz com fila de prioridade (Barnes, Lehman e Mulla, 2014), que da a cada celula o caminho
 *    ate a foz sem depressoes; a largura cresce com a raiz da vazao (Leopold e Maddock, USGS PP 252, rio abaixo b = 0,5). */
#define WO_FINE 193
typedef struct { int n; double dx, dz, X, Z; float *h; uint32_t *acc; int *down; } WoFine;

static double wo_fine_at(const WoFine *f, double x, double z) {      /* x, z do mundo, origem no centro */
    const double u = wo_clamp((x + f->X / 2) / f->dx, 0, f->n - 1.001), v = wo_clamp((z + f->Z / 2) / f->dz, 0, f->n - 1.001);
    const int i = (int)u, j = (int)v; const double a = u - i, b = v - j; const float *h = f->h + (size_t)j * f->n + i;
    return (h[0] * (1 - a) + h[1] * a) * (1 - b) + (h[f->n] * (1 - a) + h[f->n + 1] * a) * b;
}
static void wo_erode_drops(WoFine *f, WoRng *r, int drops) {
    const int n = f->n; const double cell = (f->dx + f->dz) / 2;
    for (int d = 0; d < drops; d++) {
        double x = wo_r(r, 1, n - 2.01), z = wo_r(r, 1, n - 2.01), vx = 0, vz = 0, water = 1, load = 0, speed = 1;
        for (int step = 0; step < 48; step++) {
            const int i = (int)x, j = (int)z; const double a = x - i, b = z - j; float *h = f->h + (size_t)j * n + i;
            const double gx = (h[1] - h[0]) * (1 - b) + (h[n + 1] - h[n]) * b, gz = (h[n] - h[0]) * (1 - a) + (h[n + 1] - h[1]) * a;
            const double y0 = (h[0] * (1 - a) + h[1] * a) * (1 - b) + (h[n] * (1 - a) + h[n + 1] * a) * b;
            vx = vx * 0.1 - gx * 0.9; vz = vz * 0.1 - gz * 0.9;
            const double l = sqrt(vx * vx + vz * vz); if (l < 1e-9) break;
            vx /= l; vz /= l;
            const double nx = x + vx, nz = z + vz; if (nx < 1 || nz < 1 || nx > n - 2.01 || nz > n - 2.01) break;
            const int i2 = (int)nx, j2 = (int)nz; const double a2 = nx - i2, b2 = nz - j2; const float *q = f->h + (size_t)j2 * n + i2;
            const double y1 = (q[0] * (1 - a2) + q[1] * a2) * (1 - b2) + (q[n] * (1 - a2) + q[n + 1] * a2) * b2, dy = y1 - y0;
            const double capac = wo_max(-dy / cell, 0.01) * speed * water * 1.6;
            double move;      /* >0 deposita aqui, <0 arranca */
            if (dy > 0) move = wo_min(dy, load);
            else if (load > capac) move = (load - capac) * 0.3;
            else move = -wo_min((capac - load) * 0.3, -dy * 0.5);
            load -= move;
            h[0] += (float)(move * (1 - a) * (1 - b)); h[1] += (float)(move * a * (1 - b)); h[n] += (float)(move * (1 - a) * b); h[n + 1] += (float)(move * a * b);
            speed = sqrt(wo_max(speed * speed - dy * 4 / cell, 0.05)); if (speed > 4) speed = 4;
            water *= 0.97; x = nx; z = nz;
        }
    }
}
static void wo_erode_slide(WoFine *f, int rounds, double talus) {      /* talus: tangente do angulo de repouso */
    const int n = f->n; float *d = wo_alloc((size_t)n * n * sizeof *d);
    static const int ox[4] = {1, 0, 1, -1}, oz[4] = {0, 1, 1, 1};
    for (int k = 0; k < rounds; k++) {
        memset(d, 0, (size_t)n * n * sizeof *d);
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) for (int q = 0; q < 4; q++) {
            const int a = i + ox[q], b = j + oz[q]; if (a < 0 || a >= n || b >= n) continue;
            const double run = sqrt(ox[q] * ox[q] * f->dx * f->dx + oz[q] * oz[q] * f->dz * f->dz);
            const size_t s = (size_t)j * n + i, t = (size_t)b * n + a; const double diff = f->h[s] - f->h[t], over = fabs(diff) - talus * run;
            if (over > 0) { const float m = (float)(over * 0.12 * (diff > 0 ? 1 : -1)); d[s] -= m; d[t] += m; }
        }
        for (size_t s = 0; s < (size_t)n * n; s++) f->h[s] += d[s];
    }
    wo_free(d);
}
/* fila de prioridade (monte binario) por altura; empate pela celula, para o resultado nao depender da ordem de insercao */
typedef struct { float h; int c; } WoHp;
static int wo_hp_less(WoHp a, WoHp b) { return a.h < b.h || (a.h == b.h && a.c < b.c); }
static void wo_drain(WoFine *f, int outlet) {
    const int n = f->n, N = n * n; WoHp *q = wo_alloc((size_t)N * sizeof *q); int nq = 0, no = 0; int *ord = wo_alloc((size_t)N * sizeof *ord); char *seen = wo_alloc((size_t)N);
    f->down = wo_alloc((size_t)N * sizeof *f->down); f->acc = wo_alloc((size_t)N * sizeof *f->acc);
    q[nq++] = (WoHp){f->h[outlet], outlet}; seen[outlet] = 1; f->down[outlet] = -1;
    while (nq) {
        const WoHp t = q[0]; WoHp e = q[--nq]; int i = 0;
        for (;;) { int c = 2 * i + 1; if (c >= nq) break; if (c + 1 < nq && wo_hp_less(q[c + 1], q[c])) c++; if (!wo_hp_less(q[c], e)) break; q[i] = q[c]; i = c; }
        q[i] = e; ord[no++] = t.c;
        const int x = t.c % n, z = t.c / n;
        for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
            const int a = x + dx, b = z + dz; if ((!dx && !dz) || a < 0 || b < 0 || a >= n || b >= n) continue;
            const int c = b * n + a; if (seen[c]) continue;
            seen[c] = 1; f->down[c] = t.c; e = (WoHp){f->h[c] > t.h ? f->h[c] : t.h, c};
            i = nq++; while (i && wo_hp_less(e, q[(i - 1) / 2])) { q[i] = q[(i - 1) / 2]; i = (i - 1) / 2; }
            q[i] = e;
        }
    }
    for (int i = 0; i < N; i++) f->acc[i] = 1;
    for (int i = no - 1; i > 0; i--) f->acc[f->down[ord[i]]] += f->acc[ord[i]];
    wo_free(q); wo_free(ord); wo_free(seen);
}
/* caminho de celulas -> pontos do rio suavizados, com nivel que so desce. joinlvl: nivel do rio em que desagua (-1e9: foz livre) */
static void wo_river_add(const WoFine *f, const int *path, int np, double w0, double w1, double joinlvl) {
    if (np < 6 || g_sc.nr >= 8) return;
    const int first = g_sc.nrv; double s = 0, lvl = 1e9, px = 0, pz = 0;
    for (int i = 0; i < np; i++) {
        double x = 0, z = 0, k = 0; const int R = (int)wo_min(9, wo_min(i, np - 1 - i));
        for (int j = i - R; j <= i + R; j++) { const double g = R + 1 - abs(j - i); x += g * (path[j] % f->n); z += g * (path[j] / f->n); k += g; }
        x = x / k * f->dx - f->X / 2; z = z / k * f->dz - f->Z / 2;
        if (i) s += hypot(x - px, z - pz);
        px = x; pz = z;
        const double w = wo_lerp(w0, w1, sqrt((double)i / (np - 1))); lvl = wo_min(lvl - 0.002, wo_fine_at(f, x, z) - 0.6);
        WoRiv *r = WO_PUSH(g_sc.rv, g_sc.nrv); r->x = x; r->z = z; r->w = w; r->level = wo_max(lvl, joinlvl); r->s = s;
        r->bed = r->level - wo_clamp(w * 0.16, 0.5, 1.8);
    }
    g_sc.rseg[g_sc.nr][0] = first; g_sc.rseg[g_sc.nr++][1] = g_sc.nrv;
}
/* ponto do rio mais perto: distancia ao eixo e os valores ali */
static double wo_river_near(double x, double z, WoRiv *out) {
    double best = 1e18;
    for (int k = 0; k < g_sc.nr; k++) for (int i = g_sc.rseg[k][0]; i + 1 < g_sc.rseg[k][1]; i++) {
        const WoRiv *a = &g_sc.rv[i], *b = a + 1; const double dx = b->x - a->x, dz = b->z - a->z, l2 = dx * dx + dz * dz;
        const double t = l2 > 0 ? wo_clamp(((x - a->x) * dx + (z - a->z) * dz) / l2, 0, 1) : 0, ex = a->x + dx * t - x, ez = a->z + dz * t - z;
        const double d = sqrt(ex * ex + ez * ez), key = d - wo_lerp(a->w, b->w, t) / 2;
        if (key < best) { best = key; if (out) { out->x = a->x + dx * t; out->z = a->z + dz * t; out->w = wo_lerp(a->w, b->w, t); out->level = wo_lerp(a->level, b->level, t); out->bed = wo_lerp(a->bed, b->bed, t); } }
    }
    return best;      /* distancia a margem: negativa dentro da agua */
}

static double *wo_node(int i, int j) { return &g_sc.ter.h[(size_t)j * g_sc.ter.nx + i]; }
/* altura do relevo no ponto, no mesmo triangulo que a malha desenha */
static double wo_h(double x, double z) {
    const WoTer *t = &g_sc.ter; if (!t->h) return 0;
    const double u = wo_clamp((x - t->ox) / t->cell, 0, t->nx - 1.000001), v = wo_clamp((z - t->oz) / t->cell, 0, t->nz - 1.000001);
    const int i = (int)u, j = (int)v; const double a = u - i, b = v - j; const double *h = t->h + (size_t)j * t->nx + i;
    if (a >= b) return h[0] + (h[1] - h[0]) * a + (h[t->nx + 1] - h[1]) * b;
    return h[0] + (h[t->nx] - h[0]) * b + (h[t->nx + 1] - h[t->nx]) * a;
}
static double wo_slope(double x, double z) {
    const double e = wo_max(g_sc.ter.cell, 0.5); return hypot(wo_h(x + e, z) - wo_h(x - e, z), wo_h(x, z + e) - wo_h(x, z - e)) / (2 * e);
}
static void wo_grid(double X, double Z, double cell) {      /* malha final; a celula se ajusta para dividir X, e Z arredonda */
    WoTer *t = &g_sc.ter; t->nx = (int)wo_max(4, floor(X / cell + 0.5)) + 1; t->cell = X / (t->nx - 1); t->nz = (int)wo_max(4, floor(Z / t->cell + 0.5)) + 1;
    t->ox = -X / 2; t->oz = -t->cell * (t->nz - 1) / 2; t->h = wo_alloc((size_t)t->nx * t->nz * sizeof *t->h);
}
/* paisagem: relevo natural com um vale que corre de -X para +X. relief: desnivel aproximado em metros; farm: o rio corre de um lado e deixa a varzea larga para a sede */
static void wo_landscape(double X, double Z, double cell, double relief, int river, int farm, uint64_t seed) {
    WoFine f = {.n = WO_FINE, .dx = X / (WO_FINE - 1), .dz = Z / (WO_FINE - 1), .X = X, .Z = Z}; const int n = f.n; WoRng r = wo_rng(seed, 1);
    f.h = wo_alloc((size_t)n * n * sizeof *f.h);
    const double L = wo_max(X, Z), zc = (farm ? (wo_chance(&r, 0.5) ? 1 : -1) * wo_r(&r, 0.24, 0.3) : wo_r(&r, -0.12, 0.12)) * Z, amp = (farm ? wo_r(&r, 0.03, 0.06) : wo_r(&r, 0.06, 0.13)) * Z, ph = wo_r(&r, 0, 6.28), wl = wo_r(&r, 1.0, 1.7), fr = 3.2 * wo_clamp(L / 250, 0.7, 2.2);
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        const double x = i * f.dx - X / 2, z = j * f.dz - Z / 2, u = x / L * fr, v = z / L * fr;
        const double wx = wo_noise(seed + 11, u * 0.7, v * 0.7) * 0.5, wz = wo_noise(seed + 12, u * 0.7 + 9, v * 0.7) * 0.5;      /* dominio torcido: cristas menos regulares */
        double h = 0.6 * wo_fbm(seed + 13, u + wx, v + wz, 6) + 0.4 * (0.5 - fabs(wo_fbm(seed + 14, u * 0.8 + wz, v * 0.8 + wx, 5)) * 1.6);
        const double d = (z - zc - amp * sin(ph + x / X * 6.28 * wl)) / (0.2 * Z);
        h = h * (river ? 0.35 + 0.65 * (1 - exp(-d * d)) : 1) - (river ? 0.55 * exp(-d * d) : 0) - x / X * 0.22; if (g_wo_uv && river) h -= 0.8 * exp(-9 * d * d);      /* outra epoca: vale marcado, o rio nao foge para a vila */
        f.h[(size_t)j * n + i] = (float)(h * relief * 0.8);
    }
    wo_erode_drops(&f, &r, n * n); wo_erode_slide(&f, 24, 0.75);
    if (river) {
        int in = 0, out = n - 1;
        for (int j = n / 8; j < n - n / 8; j++) { if (f.h[(size_t)j * n] < f.h[(size_t)in * n] || !in) in = j; if (f.h[(size_t)j * n + n - 1] < f.h[(size_t)(out / n) * n + n - 1] || out == n - 1) out = j * n + n - 1; }
        /* a borda da cena nao e parede: barra as celulas da beira, menos na nascente e na foz, para o rio nao correr colado nela */
        float *keep = wo_alloc((size_t)n * n * sizeof *keep); memcpy(keep, f.h, (size_t)n * n * sizeof *keep); const int M = n / 12;
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) { const int d = (int)wo_min(wo_min(i, n - 1 - i), wo_min(j, n - 1 - j)); if (d < M && !(i < M && abs(j - in) < 4) && !(i > n - 1 - M && abs(j - out / n) < 4)) f.h[(size_t)j * n + i] += (float)(relief * 2.0 * (M - d) / M); }
        wo_drain(&f, out); memcpy(f.h, keep, (size_t)n * n * sizeof *keep);
        int *path = wo_alloc((size_t)n * n * sizeof *path), np = 0; char *on = wo_alloc((size_t)n * n);
        for (int c = in * n; c >= 0; c = f.down[c]) { path[np++] = c; on[c] = 1; }
        const double w1 = wo_clamp(0.032 * L, wo_max(3.5, 1.7 * cell), 14);
        wo_river_add(&f, path, np, w1 * 0.72, w1, -1e9);
        const int main_np = np;
        for (int k = 0; k < (g_wo_uv ? 0 : 2); k++) {      /* afluentes: as maiores bacias que chegam ao rio pelos lados */
            int best = -1, at = 0; const int mainlen = main_np;
            for (int i = mainlen / 5; i < mainlen * 9 / 10; i++) for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                const int c = path[i] + dz * n + dx; if (c < 0 || c >= n * n || on[c] || f.down[c] != path[i]) continue;
                if (best < 0 || f.acc[c] > f.acc[best]) { best = c; at = i; }
            }
            if (best < 0 || f.acc[best] < (uint32_t)(n * n / 30)) break;
            int *up = wo_alloc((size_t)n * n * sizeof *up), nu = 0;
            for (int c = best; c >= 0 && f.acc[c] > (uint32_t)(n * n / 160);) {
                up[nu++] = c; int nx = -1;
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const int xx = c % n + dx, zz = c / n + dz; if (xx < 0 || zz < 0 || xx >= n || zz >= n) continue; const int q = zz * n + xx; if (f.down[q] == c && (nx < 0 || f.acc[q] > f.acc[nx])) nx = q; }
                c = nx;
            }
            for (int i = 0; i < nu; i++) on[up[i]] = 1;
            for (int i = 0; i < nu / 2; i++) { const int t = up[i]; up[i] = up[nu - 1 - i]; up[nu - 1 - i] = t; }
            if (nu > 14) { up[nu++] = path[at]; const WoRiv *j = &g_sc.rv[g_sc.rseg[0][0] + at]; wo_river_add(&f, up, nu, wo_max(1.4 * cell, w1 * 0.25), wo_max(1.6 * cell, w1 * 0.45), j->level); }
            wo_free(up);
        }
        wo_free(path); wo_free(on);
    }
    wo_grid(X, Z, cell);
    const WoTer *t = &g_sc.ter;
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) {
        const double x = t->ox + i * t->cell, z = t->oz + j * t->cell; double y = wo_fine_at(&f, x, z);
        if (g_sc.nr) {      /* leito e margens: corta a encosta alta, levanta a margem baixa */
            WoRiv q; const double d = wo_river_near(x, z, &q), half = q.w / 2;
            if (d <= 0.35 * t->cell) { const double e = wo_min(1, (d + half) / half); y = q.bed + (q.level - q.bed) * 0.5 * e * e; }
            else {
                if (d < 3.4 * t->cell) for (int k = 0; k < g_sc.nrv; k++) { const WoRiv *p = &g_sc.rv[k]; if (p->level > q.level && hypot(p->x - x, p->z - z) - p->w / 2 < 3.0 * t->cell) q.level = p->level; }      /* a margem segura o trecho mais alto que passa por perto */
                y = wo_min(y, q.level + 0.45 + d * 0.8); y = wo_max(y, q.level + 0.45 - wo_max(0, d - 3.4 * t->cell) * 0.35); }
        }
        *wo_node(i, j) = y;
    }
}
/* nivela um retangulo girado (meias medidas hx, hz) na altura y e volta ao relevo em margin metros; nao mexe perto da agua */
static void wo_level(double cx, double cz, double yaw, double hx, double hz, double y, double margin) {
    const WoTer *t = &g_sc.ter; const double c = cos(yaw), s = sin(yaw);
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) {
        const double x = t->ox + i * t->cell - cx, z = t->oz + j * t->cell - cz, u = fabs(c * x - s * z) - hx, v = fabs(s * x + c * z) - hz;
        const double d = u > 0 && v > 0 ? hypot(u, v) : wo_max(u, v); if (d > margin) continue;
        if (g_sc.nr && d > 0 && wo_river_near(x + cx, z + cz, NULL) < 1 + 0.5 * t->cell) continue;
        double *h = wo_node(i, j); *h = wo_lerp(y, *h, wo_smooth(0, margin, d));
    }
}
/* triangulo que deve olhar para cima: em curva fechada a fita se dobra e a ordem inverte */
static void wo_tri_up(WoMesh *m, int a, int b, int c) {
    const float *p = m->v[a].p, *q = m->v[b].p, *r = m->v[c].p; const double y = ((double)q[2] - p[2]) * ((double)r[0] - p[0]) - ((double)q[0] - p[0]) * ((double)r[2] - p[2]);
    if (fabs(y) < 1e-6) return;
    if (y > 0) wo_tri(m, a, b, c); else wo_tri(m, a, c, b);
}
/* malha do relevo com cor por vertice: relva, terra, pedra na encosta, areia e lodo no rio. tint: cor imposta por no (lavoura), ou NULL */
static void wo_terrain_mesh(uint64_t seed, const double *tint) {
    const WoTer *t = &g_sc.ter; WoMesh *m = wo_mesh("terrain", WM_TERRAIN, 1, 1);
    static const double grass[3] = {0.11, 0.2, 0.05}, grass2[3] = {0.2, 0.24, 0.075}, soil[3] = {0.22, 0.13, 0.065}, rock[3] = {0.25, 0.235, 0.215}, sand[3] = {0.45, 0.36, 0.23}, mud[3] = {0.12, 0.09, 0.055};
    for (int j = 0; j < t->nz; j++) for (int i = 0; i < t->nx; i++) {
        const double x = t->ox + i * t->cell, z = t->oz + j * t->cell, y = *wo_node(i, j);
        const double gx = (*wo_node(i < t->nx - 1 ? i + 1 : i, j) - *wo_node(i ? i - 1 : 0, j)) / ((i && i < t->nx - 1 ? 2 : 1) * t->cell);
        const double gz = (*wo_node(i, j < t->nz - 1 ? j + 1 : j) - *wo_node(i, j ? j - 1 : 0)) / ((j && j < t->nz - 1 ? 2 : 1) * t->cell), sl = hypot(gx, gz);
        const double ns = wo_fbm(seed + 31, x * 0.045, z * 0.045, 3), dirt = wo_smooth(0.35, 0.65, sl + ns * 0.3), stone = wo_smooth(0.6, 0.95, sl + ns * 0.2); double c[3];
        for (int k = 0; k < 3; k++) c[k] = wo_lerp(wo_lerp(wo_lerp(grass[k], grass2[k], wo_smooth(-0.3, 0.4, ns)), soil[k], dirt), rock[k], stone);
        if (g_sc.nr) { const double d = wo_river_near(x, z, NULL); for (int k = 0; k < 3; k++) c[k] = d < 0 ? mud[k] : wo_lerp(sand[k], c[k], wo_smooth(0.2 * t->cell, 1.2 * t->cell, d)); }
        if (tint) { const double *q = tint + ((size_t)j * t->nx + i) * 4; for (int k = 0; k < 3; k++) c[k] = wo_lerp(c[k], q[k], q[3]); }
        const int vi = wo_vtx(m, wo_v(x, y, z), wo_norm(wo_v(-gx, 1, -gz)), c); double w[4] = {(1 - dirt) * (1 - stone), dirt * (1 - stone), stone, 0};
        if (g_sc.nr) { const double d = wo_river_near(x, z, NULL), k = d < 0 ? 0 : wo_smooth(0.2 * t->cell, 1.2 * t->cell, d); for (int q = 0; q < 4; q++) w[q] *= k; w[d < 0 ? 1 : 3] += 1 - k; }
        if (tint) { const double *q = tint + ((size_t)j * t->nx + i) * 4; for (int k = 0; k < 4; k++) w[k] *= 1 - q[3]; w[1] += q[3]; }
        for (int k = 0; k < 4; k++) m->v[vi].w[k] = (float)w[k];
        m->v[vi].w[4] = (float)ns;
    }
    for (int j = 0; j + 1 < t->nz; j++) for (int i = 0; i + 1 < t->nx; i++) { const int a = j * t->nx + i, b = a + 1, c = a + t->nx, d = c + 1; wo_tri(m, a, d, b); wo_tri(m, a, c, d); }
}
/* fita: secao transversal reta entre a esquerda e a direita de cada ponto do eixo */
static void wo_water_mesh(void) {
    if (!g_sc.nr) return;
    WoMesh *m = wo_mesh("water", WM_WATER, 0, 0); const WoTer *t = &g_sc.ter; const double xm = -t->ox, zm = -t->oz;
    for (int k = 0; k < g_sc.nr; k++) {
        const int a = g_sc.rseg[k][0], n = g_sc.rseg[k][1] - a, step = (int)wo_max(1, floor(t->cell * 0.8 / wo_max(0.3, g_sc.rv[a + n - 1].s / (n - 1)))); int prev = -1;
        for (int i = 0;; i = i + step < n - 1 ? i + step : n - 1) {
            const WoRiv *p = &g_sc.rv[a + i], *q = &g_sc.rv[a + (i + 3 < n ? i + 3 : n - 1)], *o = &g_sc.rv[a + (i > 3 ? i - 3 : 0)]; const WoV u = wo_norm(wo_v(q->x - o->x, 0, q->z - o->z));
            const double hw = p->w / 2 + 1.8 * t->cell; const WoV up = wo_v(0, 1, 0);
            const int v = wo_vtx(m, wo_v(wo_clamp(p->x + u.z * hw, -xm, xm), p->level, wo_clamp(p->z - u.x * hw, -zm, zm)), up, NULL);
            wo_vtx(m, wo_v(wo_clamp(p->x - u.z * hw, -xm, xm), p->level, wo_clamp(p->z + u.x * hw, -zm, zm)), up, NULL);
            if (prev >= 0) { wo_tri_up(m, prev, prev + 1, v); wo_tri_up(m, prev + 1, v + 1, v); }
            prev = v; if (i == n - 1) break;
        }
    }
}
