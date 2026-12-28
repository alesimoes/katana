/* ---------- studio/import/rig.c: esqueleto e pesos de um humanoide a partir so da malha ----------
 * A malha vira um solido de voxels (o lado de fora e o que a agua alcanca pela borda). As pernas saem das fatias horizontais; as maos sao os pontos mais
 * longe do peito andando por DENTRO do corpo, e o braco e o caminho de volta; o pescoco e a cintura entre a cabeca e os ombros. Os pesos usam a mesma
 * distancia por dentro (geodesic voxel binding, Dionne e de Lasa 2013), entao malha aberta ou em varias pecas nao atrapalha. */
enum { SH_HIPS, SH_SPINE, SH_CHEST, SH_UCHEST, SH_NECK, SH_HEAD, SH_LSHO, SH_LUA, SH_LLA, SH_LHAND, SH_RSHO, SH_RUA, SH_RLA, SH_RHAND, SH_LUL, SH_LLL, SH_LFOOT, SH_LTOE, SH_RUL, SH_RLL, SH_RFOOT, SH_RTOE, SH_N };
static const char *const SH_NAME[SH_N] = {"Hips", "Spine", "Chest", "UpperChest", "Neck", "Head", "LeftShoulder", "LeftUpperArm", "LeftLowerArm", "LeftHand", "RightShoulder", "RightUpperArm", "RightLowerArm", "RightHand", "LeftUpperLeg", "LeftLowerLeg", "LeftFoot", "LeftToes", "RightUpperLeg", "RightLowerLeg", "RightFoot", "RightToes"};      /* os nomes do perfil humanoide do Godot e do VRM */
static const char *const SH_UE[SH_N] = {"pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r"};
static const int SH_PAR[SH_N] = {-1, SH_HIPS, SH_SPINE, SH_CHEST, SH_UCHEST, SH_NECK, SH_UCHEST, SH_LSHO, SH_LUA, SH_LLA, SH_UCHEST, SH_RSHO, SH_RUA, SH_RLA, SH_HIPS, SH_LUL, SH_LLL, SH_LFOOT, SH_HIPS, SH_RUL, SH_RLL, SH_RFOOT};

typedef struct { int x, y, z; double h; SiV o; uint8_t *s; int n; } SiVox;      /* s: 1 = solido */
#define SI_VI(v, i, j, k) (((j) * (v)->z + (k)) * (v)->x + (i))
static SiV si_vc(const SiVox *v, int id) { const int i = id % v->x, r = id / v->x; return si_v(v->o.x + (i + 0.5) * v->h, v->o.y + (r / v->z + 0.5) * v->h, v->o.z + (r % v->z + 0.5) * v->h); }
static int si_vat(const SiVox *v, SiV p) { const int i = (int)si_clamp((p.x - v->o.x) / v->h, 0, v->x - 1), j = (int)si_clamp((p.y - v->o.y) / v->h, 0, v->y - 1), k = (int)si_clamp((p.z - v->o.z) / v->h, 0, v->z - 1); return SI_VI(v, i, j, k); }
static int si_voxels(const SiModel *m, double h, SiVox *v) {
    SiV lo, hi; si_box(m, &lo, &hi); memset(v, 0, sizeof *v); v->h = h; v->o = si_sub(lo, si_v(2 * h, 2 * h, 2 * h)); const double nx = ceil((hi.x - lo.x) / h) + 4, ny = ceil((hi.y - lo.y) / h) + 4, nz = ceil((hi.z - lo.z) / h) + 4; if (nx * ny * nz > 60e6) return 0;
    v->x = (int)nx; v->y = (int)ny; v->z = (int)nz; v->n = v->x * v->y * v->z; v->s = xalloc((size_t)v->n, 1);
    for (int t = 0; t < m->nt; t++) {
        const SiV a = si_f3(m->V[m->T[t].v[0]].p), b = si_f3(m->V[m->T[t].v[1]].p), c = si_f3(m->V[m->T[t].v[2]].p); const double L = si_max(si_len(si_sub(b, a)), si_max(si_len(si_sub(c, a)), si_len(si_sub(c, b)))); const int k = (int)ceil(L / (0.6 * h)) + 1;
        for (int i = 0; i <= k; i++) for (int j = 0; j + i <= k; j++) v->s[si_vat(v, si_add(a, si_add(si_mul(si_sub(b, a), (double)i / k), si_mul(si_sub(c, a), (double)j / k))))] = 1;
    }
    int *q = xalloc((size_t)v->n, sizeof *q), nq = 0; q[nq++] = 0; v->s[0] = 2;      /* o canto e sempre de fora */
    for (int e = 0; e < nq; e++) { const int id = q[e], i = id % v->x, r = id / v->x, j = r / v->z, k = r % v->z; const int nb[6][3] = {{i - 1, j, k}, {i + 1, j, k}, {i, j - 1, k}, {i, j + 1, k}, {i, j, k - 1}, {i, j, k + 1}}; for (int w = 0; w < 6; w++) { const int *c = nb[w]; if (c[0] < 0 || c[1] < 0 || c[2] < 0 || c[0] >= v->x || c[1] >= v->y || c[2] >= v->z) continue; const int d = SI_VI(v, c[0], c[1], c[2]); if (!v->s[d]) { v->s[d] = 2; q[nq++] = d; } } }
    for (int i = 0; i < v->n; i++) v->s[i] = v->s[i] != 2;
    /* barra de calca e manga abertas: buraco pequeno de uma fatia conta como corpo */
    const int wd = v->x * v->z, most = (int)(0.02 * (hi.y - lo.y) * (hi.y - lo.y) / (h * h)); uint8_t *seen = xalloc((size_t)wd, 1);
    for (int y = 0; y < v->y; y++) {
        uint8_t *s = v->s + (size_t)y * wd; memset(seen, 0, (size_t)wd);
        for (int a = 0; a < wd; a++) if (!s[a] && !seen[a]) { int nq = 0, edge = 0; q[nq++] = a; seen[a] = 1; for (int e = 0; e < nq; e++) { const int x = q[e] % v->x, z = q[e] / v->x; if (!x || !z || x == v->x - 1 || z == v->z - 1) edge = 1; for (int k = 0; k < 4; k++) { const int X = x + (k == 0) - (k == 1), Z = z + (k == 2) - (k == 3), t = Z * v->x + X; if (X >= 0 && Z >= 0 && X < v->x && Z < v->z && !s[t] && !seen[t]) { seen[t] = 1; q[nq++] = t; } } } if (!edge && nq <= most) for (int e = 0; e < nq; e++) s[q[e]] = 1; }
    }
    free(seen); free(q); return 1;
}
/* distancia por dentro a partir das sementes (d = 0 ja posto, as outras em 1e30); fila por baldes. pre: de onde veio (ou NULL) */
static void si_geo(const SiVox *v, const uint8_t *ok, float *d, int *pre) {
    const double st = 0.25; int nbk = 64, *hd = xalloc((size_t)nbk, sizeof *hd), *nx = NULL, *id = NULL, n = 0, cap = 0, live = 0;
#define SI_PUSH(i_, dist_) { int bk_ = (int)((dist_) / st); if (bk_ >= nbk) { const int o_ = nbk; while (nbk <= bk_) nbk *= 2; hd = realloc(hd, (size_t)nbk * sizeof *hd); memset(hd + o_, 0, (size_t)(nbk - o_) * sizeof *hd); } if (n == cap) { cap = cap ? cap * 2 : 65536; nx = realloc(nx, (size_t)cap * sizeof *nx); id = realloc(id, (size_t)cap * sizeof *id); if (!nx || !id) die("out of memory"); } id[n] = (i_); nx[n] = hd[bk_]; hd[bk_] = ++n; live++; }
    for (int i = 0; i < v->n; i++) if (ok[i] && d[i] < 1e29f) SI_PUSH(i, d[i])
    for (int b = 0; live > 0 && b < nbk; b++) while (hd[b]) {
        const int e = hd[b] - 1, i = id[e]; hd[b] = nx[e]; live--; if ((int)(d[i] / st) != b) continue; const int x = i % v->x, r = i / v->x, y = r / v->z, z = r % v->z;
        for (int dy = -1; dy <= 1; dy++) for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const int s = abs(dx) + abs(dy) + abs(dz); if (!s) continue; const int X = x + dx, Y = y + dy, Z = z + dz; if (X < 0 || Y < 0 || Z < 0 || X >= v->x || Y >= v->y || Z >= v->z) continue; const int c = SI_VI(v, X, Y, Z); if (!ok[c]) continue; const float nd = d[i] + (s == 1 ? 1.0f : s == 2 ? 1.41421f : 1.73205f); if (nd < d[c] - 1e-4f) { d[c] = nd; if (pre) pre[c] = i; SI_PUSH(c, nd) } }
    }
#undef SI_PUSH
    free(hd); free(nx); free(id);
}
typedef struct { int n; double cx, cz, x0, x1, z0, z1; } SiCo;      /* parte de uma fatia horizontal */
static int si_slice(const SiVox *v, int y, int *lab, SiCo *co, int max) {      /* lab: x*z rotulos (1..), devolve quantas partes */
    const int w = v->x, d = v->z, base = y * d * w; int nc = 0, *q = xalloc((size_t)w * d, sizeof *q); memset(lab, 0, (size_t)w * d * sizeof *lab);
    for (int s = 0; s < w * d; s++) if (v->s[base + s] && !lab[s]) { int nq = 0; q[nq++] = s; lab[s] = ++nc; SiCo c = {0, 0, 0, 1e9, -1e9, 1e9, -1e9}; for (int e = 0; e < nq; e++) { const int x = q[e] % w, z = q[e] / w; c.n++; c.cx += x; c.cz += z; c.x0 = si_min(c.x0, x); c.x1 = si_max(c.x1, x); c.z0 = si_min(c.z0, z); c.z1 = si_max(c.z1, z); for (int k = 0; k < 4; k++) { const int X = x + (k == 0) - (k == 1), Z = z + (k == 2) - (k == 3); if (X < 0 || Z < 0 || X >= w || Z >= d) continue; const int t = Z * w + X; if (v->s[base + t] && !lab[t]) { lab[t] = nc; q[nq++] = t; } } }
        c.cx = v->o.x + (c.cx / c.n + 0.5) * v->h; c.cz = v->o.z + (c.cz / c.n + 0.5) * v->h; c.x0 = v->o.x + c.x0 * v->h; c.x1 = v->o.x + (c.x1 + 1) * v->h; c.z0 = v->o.z + c.z0 * v->h; c.z1 = v->o.z + (c.z1 + 1) * v->h; if (nc <= max) co[nc - 1] = c; }
    free(q); return nc < max ? nc : max;
}
typedef struct { SiV j[SH_N], tip[4]; double H, crotch, half, hem; int arms[2], legs, neck; double sure; } SiHum;      /* tip: ponta da mao E, D, do pe E, D; half: meia largura do quadril; hem: altura da barra da saia, 0 = nao ha */
#define SI_MAXCO 64
/* m ja de pe sobre y=0, centrado. face: +1 se olha para +Z, -1 para -Z, 0 = nao se sabe (dos pes) */
static int si_landmarks(const SiModel *m, const SiVox *v, SiHum *u, int *face, uint8_t *legmask) {
    SiV lo, hi; si_box(m, &lo, &hi); memset(u, 0, sizeof *u); const double H = u->H = hi.y - lo.y, h = v->h; const int wd = v->x * v->z; int *lab = xalloc((size_t)wd, sizeof *lab), *old = xalloc((size_t)wd, sizeof *old); SiCo co[SI_MAXCO]; int cur[2] = {-1, -1}, ytop = -1; SiCo *leg = xalloc((size_t)v->y, 2 * sizeof *leg);
#define SI_YI(y_) ((int)si_clamp(((y_) - v->o.y) / h, 0, v->y - 1))
#define SI_YC(i_) (v->o.y + ((i_) + 0.5) * h)
    /* pernas: as duas maiores partes na altura da canela, seguidas para cima ate se juntarem */
    for (int y0 = SI_YI(0.12 * H); y0 < SI_YI(0.3 * H) && cur[0] < 0; y0++) {
        const int n = si_slice(v, y0, lab, co, SI_MAXCO); int a = -1, b = -1; for (int i = 0; i < n; i++) if (a < 0 || co[i].n > co[a].n) { b = a; a = i; } else if (b < 0 || co[i].n > co[b].n) b = i;
        if (b < 0 || co[b].n < 0.3 * co[a].n || fabs(co[a].cx - co[b].cx) + fabs(co[a].cz - co[b].cz) < 0.03 * H) continue; if (co[a].cx < co[b].cx) { const int t = a; a = b; b = t; } cur[0] = a; cur[1] = b; ytop = y0; leg[2 * y0] = co[a]; leg[2 * y0 + 1] = co[b]; memcpy(old, lab, (size_t)wd * sizeof *lab);
        for (int i = 0; i < wd; i++) if (lab[i] == a + 1 || lab[i] == b + 1) legmask[y0 * wd + i] = (uint8_t)(lab[i] == a + 1 ? 1 : 2);
    }
    const int yst = ytop; if (cur[0] >= 0) for (int dir = 1; dir >= -1; dir -= 2) {
        int c[2] = {cur[0], cur[1]}; si_slice(v, yst, old, co, SI_MAXCO); for (int y = yst + dir; y >= 0 && y < SI_YI(0.75 * H); y += dir) {
            const int n = si_slice(v, y, lab, co, SI_MAXCO); int best[2] = {-1, -1}; for (int s = 0; s < 2; s++) { int hit[SI_MAXCO + 1] = {0}; for (int i = 0; i < wd; i++) if (old[i] == c[s] + 1 && lab[i] && lab[i] <= n) hit[lab[i]]++; for (int i = 1; i <= n; i++) if (hit[i] && (best[s] < 0 || hit[i] > hit[best[s] + 1])) best[s] = i - 1; }
            if (dir > 0 && (best[0] < 0 || best[1] < 0 || best[0] == best[1])) break; if (dir > 0) ytop = y; for (int s = 0; s < 2; s++) if (best[s] >= 0) { c[s] = best[s]; leg[2 * y + s] = co[best[s]]; } if (best[0] == best[1]) break; memcpy(old, lab, (size_t)wd * sizeof *lab);
            for (int i = 0; i < wd; i++) for (int s = 0; s < 2; s++) if (best[s] >= 0 && lab[i] == best[s] + 1) legmask[y * wd + i] = (uint8_t)(s + 1);
        }
    }
    u->legs = cur[0] >= 0 && SI_YC(ytop) > 0.22 * H; if (!u->legs) memset(legmask, 0, (size_t)v->n); u->crotch = u->legs ? SI_YC(ytop) : 0.47 * H; double cr = u->crotch;
    /* tronco e pescoco: a parte que contem o eixo do corpo */
    double *axl = xalloc((size_t)v->y, 8), *axr = xalloc((size_t)v->y, 8); double *wy = xalloc((size_t)v->y, 8), *cz = xalloc((size_t)v->y, 8), *cx = xalloc((size_t)v->y, 8); double ax = 0, az = 0; if (u->legs) { ax = (leg[2 * ytop].cx + leg[2 * ytop + 1].cx) / 2; az = (leg[2 * ytop].cz + leg[2 * ytop + 1].cz) / 2; }
    for (int y = SI_YI(cr) + 1; y < v->y; y++) { const int n = si_slice(v, y, lab, co, SI_MAXCO); int b = -1; double bd = 1e9; for (int i = 0; i < n; i++) { const double d = si_max(0, si_max(co[i].x0 - ax, ax - co[i].x1)) + si_max(0, si_max(co[i].z0 - az, az - co[i].z1)) - 1e-6 * co[i].n; if (co[i].n > 2 && d < bd) { bd = d; b = i; } } if (b < 0 || bd > 0.08 * H) { wy[y] = 0; cx[y] = ax; cz[y] = az; continue; } wy[y] = co[b].x1 - co[b].x0; cz[y] = (co[b].z0 + co[b].z1) / 2; cx[y] = co[b].cx; axl[y] = co[b].x0; axr[y] = co[b].x1; if (wy[y] < 0.35 * H) { ax = 0.8 * ax + 0.2 * co[b].cx; az = 0.8 * az + 0.2 * co[b].cz; } }
    const int ytp = SI_YI(H - 0.5 * h); double mx = 0, mn = 1e9; int ny = -1; for (int y = ytp; y > SI_YI(cr + 0.45 * (H - cr)); y--) { if (!(wy[y] > 0)) continue; if (ny < 0 && wy[y] > mx) { mx = wy[y]; mn = 1e9; } if (mx > 0.05 * H && wy[y] < mn) mn = wy[y]; if (mn < 0.85 * mx && wy[y] > 1.35 * mn) { double b = 1e9; for (int q = y; q <= ytp; q++) if (wy[q] > 0 && wy[q] <= mn * 1.02 && SI_YC(q) < H - 0.05 * H && wy[q] < b) { b = wy[q]; ny = q; } break; } }
    u->neck = ny > 0; const double yn = u->neck ? si_clamp(SI_YC(ny), cr + 0.18 * H, 0.93 * H) : cr < 0.42 * H ? 0.84 * H : cr + 0.70 * (H - cr); const double zn = u->neck ? cz[SI_YI(yn)] : 0.4 * cz[SI_YI(yn)] + 0.6 * cz[SI_YI(cr + 0.06 * H)], xn = cx[SI_YI(yn)];
    if (yn - cr > 2.7 * (H - yn) && cr < 0.40 * H) { u->hem = cr; cr = u->crotch = si_min(0.5 * H, yn - 2.1 * (H - yn)); }      /* tronco comprido demais para a cabeca: e a barra de uma saia */
    /* pernas: juntas */
    const double yh = cr + 0.078 * H * (cr / (0.47 * H)), ya = 0.105 * cr; int f = 0;
    for (int s = 0; s < 2; s++) {
        const double sg = s ? -1 : 1; SiV hip, kn, an, toe; const int o = s ? SH_RUL : SH_LUL; int y0 = 0; if (u->legs) { while (y0 < yst && !leg[2 * y0 + s].n) y0++; } const double lift = u->legs ? si_clamp(SI_YC(y0) - 1.5 * h, 0, 0.3 * H) : 0, yk = lift + ya + 0.52 * (yh - ya - lift);
#define SI_LEGC(y_) (leg[2 * SI_YI(y_) + s].n ? si_v(leg[2 * SI_YI(y_) + s].cx, y_, leg[2 * SI_YI(y_) + s].cz) : si_v(leg[2 * yst + s].cx, y_, leg[2 * yst + s].cz))
        if (u->legs) { const SiV t = SI_LEGC(si_min(cr, SI_YC(ytop)) - 1.5 * h); hip = si_v(xn + 0.92 * (t.x - xn), yh, 0.5 * (t.z + cz[SI_YI(yh)])); kn = SI_LEGC(yk); an = SI_LEGC(lift + ya * 1.6); an.y = lift + ya; } else { hip = si_v(xn + sg * 0.055 * H, yh, cz[SI_YI(yh)]); kn = si_v(hip.x, yk, hip.z); an = si_v(hip.x, ya, hip.z); }
        const int yf = SI_YI(lift + ya * 0.45); double z0 = an.z - 0.04 * H, z1 = an.z + 0.10 * H; if (u->legs && leg[2 * yf + s].n) { z0 = leg[2 * yf + s].z0; z1 = leg[2 * yf + s].z1; } const double df = z1 - an.z, db = an.z - z0; if (df > 1.25 * db) f++; else if (db > 1.25 * df) f--;
        toe = si_v(an.x, lift + 0.35 * ya, an.z + 0.55 * df); if (u->legs) { const SiV t = SI_LEGC(lift + ya * 0.45); toe.x = 0.4 * an.x + 0.6 * t.x; } u->j[o] = hip; u->j[o + 1] = kn; u->j[o + 2] = an; u->j[o + 3] = toe; u->tip[2 + s] = si_v(toe.x, toe.y, z1 - 0.3 * h);
    }
    if (face) *face = u->legs ? f : 0;
    u->half = si_max(u->j[SH_LUL].x - u->j[SH_RUL].x, 0.08 * H) / 2 + 0.05 * H;
    /* tronco */
    const double yp = yh + 0.012 * H; u->j[SH_HIPS] = si_v(xn, yp, cz[SI_YI(yp)] - 0.012 * H); const double fr[3] = {0.22, 0.46, 0.68}; for (int i = 0; i < 3; i++) { const double y = yp + fr[i] * (yn - yp); u->j[SH_SPINE + i] = si_v(xn, y, cz[SI_YI(y)] - 0.028 * H); }
    const double yb = yn - 0.012 * H; u->j[SH_NECK] = si_v(xn, yb, zn - 0.02 * H); u->j[SH_HEAD] = si_v(xn, yn + si_min(0.034 * H, 0.25 * (H - yn)), zn - 0.006 * H);
    /* bracos */
    uint8_t *ok = xalloc((size_t)v->n, 1); float *d = xalloc((size_t)v->n, 4); int *pre = xalloc((size_t)v->n, sizeof *pre); const double ych = yn - 0.11 * H; const SiV chest = si_v(xn, ych, cz[SI_YI(ych)]);
    for (int i = 0; i < v->n; i++) { ok[i] = v->s[i] && !legmask[i]; d[i] = 1e30f; pre[i] = -1; } int sd = si_vat(v, chest); if (!ok[sd]) { double b = 1e30; for (int i = 0; i < v->n; i++) if (ok[i]) { const double q = si_len(si_sub(si_vc(v, i), chest)); if (q < b) { b = q; sd = i; } } } d[sd] = 0; si_geo(v, ok, d, pre);
    const double wt = si_max(0.09 * H, u->half); int *mark = xalloc((size_t)v->n, sizeof *mark), *q = xalloc((size_t)v->n, sizeof *q), tag = 0;
    for (int s = 0; s < 2; s++) {
        const double sg = s ? -1 : 1; const int o = s ? SH_RSHO : SH_LSHO; int tip = -1; for (int i = 0; i < v->n; i++) if (ok[i] && d[i] < 1e29f) { const SiV p = si_vc(v, i); if ((p.x - xn) * sg < 0.6 * wt ) continue; const int yi = i / wd; if (p.y < cr + 0.06 * H && axr[yi] > axl[yi] && p.x > axl[yi] - 0.01 * H && p.x < axr[yi] + 0.01 * H) continue; if (u->legs && yi <= ytop + 2) { const SiCo *g = &leg[2 * (yi < ytop ? yi : ytop) + s]; if (g->n && (p.x - xn) * sg < si_max((g->x0 - xn) * sg, (g->x1 - xn) * sg) + 0.01 * H) continue; } if (p.y > yn && fabs(p.x - xn) < 0.75 * mx && u->neck) continue; if (tip < 0 || d[i] > d[tip]) tip = i; }
        SiV sh = si_v(xn + sg * 0.105 * H, yn - 0.045 * H, zn), el, wr, hd; int got = 0;
        if (tip >= 0 && d[tip] * h > 0.33 * H) {
            int np = 0; for (int i = tip; i >= 0; i = pre[i]) np++; SiV *c = xalloc((size_t)np + 1, sizeof *c); double *ar = xalloc((size_t)np + 1, 8), *L = xalloc((size_t)np + 1, 8), *so = xalloc((size_t)np + 1, 8); int k = 0, join = -1;
            for (int i = tip; i >= 0; i = pre[i], k++) {      /* fatia do corpo a mesma distancia do peito, ligada ao caminho */
                int nq = 0; tag++; q[nq++] = i; mark[i] = tag; SiV a = {0, 0, 0}; for (int e = 0; e < nq; e++) { a = si_add(a, si_vc(v, q[e])); const int id = q[e], x = id % v->x, r = id / v->x, y = r / v->z, z = r % v->z; for (int dy = -1; dy <= 1; dy++) for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const int X = x + dx, Y = y + dy, Z = z + dz; if (X < 0 || Y < 0 || Z < 0 || X >= v->x || Y >= v->y || Z >= v->z) continue; const int t = SI_VI(v, X, Y, Z); if (ok[t] && mark[t] != tag && fabsf(d[t] - d[i]) < 1.5f) { mark[t] = tag; q[nq++] = t; } } }
                c[k] = si_mul(a, 1.0 / nq); ar[k] = nq; L[k] = k ? L[k - 1] + si_len(si_sub(c[k], c[k - 1])) : 0;
                if (L[k] > 0.12 * H && join < 0) { memcpy(so, ar + k / 3, (size_t)(k - k / 3) * 8); const int w = k - k / 3; for (int e = 1; e < w; e++) for (int g = e; g && so[g] < so[g - 1]; g--) { const double z = so[g]; so[g] = so[g - 1]; so[g - 1] = z; } if (ar[k] > 2.4 * so[w / 2]) { join = k; break; } }
            }
            if (join < 0) join = k - 1; int e = join; while (e > 0 && L[join] - L[e] < 0.012 * H) e--; if (L[e] > 0.2 * H) {
#define SI_AT(l_, out_) { int z_ = 0; while (z_ < e && L[z_ + 1] < (l_)) z_++; const double g_ = z_ < e ? si_clamp(((l_) - L[z_]) / (L[z_ + 1] - L[z_] + 1e-12), 0, 1) : 0; out_ = si_mix(c[z_], c[z_ < e ? z_ + 1 : z_], g_); }
                const double r = sqrt(ar[e / 2] / 3 * h * h / SI_PI); SiV q0; SI_AT(L[e] - 0.05 * H, q0) const SiV dir = si_unit(si_sub(c[e], q0)); sh = si_add(c[e], si_mul(dir, si_min(0.9 * r, 0.035 * H))); for (int z = 0; z < 24 && fabs(sh.x - xn) > 0.104 * H && sh.y < yn - 0.05 * H; z++) sh = si_add(sh, si_mul(dir, 0.003 * H));      /* a junta fica dentro do ombro, na linha do braco */
                const double half = fabs(sh.x - xn); if (half < 0.055 * H) sh.x = xn + sg * 0.055 * H; if (half > 0.13 * H) sh.x = xn + sg * 0.13 * H; sh.y = si_clamp(sh.y, yn - 0.09 * H, yb);
                const double A = L[e] + si_len(si_sub(sh, c[e])); SI_AT(0.245 * A, wr) SI_AT(0.577 * A, el) hd = c[0]; got = A > 0.24 * H; }
#undef SI_AT
            free(c); free(ar); free(L); free(so);
        }
        if (!got) { el = si_add(sh, si_v(sg * 0.02 * H, -0.18 * H, -0.005 * H)); wr = si_add(el, si_v(sg * 0.01 * H, -0.145 * H, 0.015 * H)); hd = si_add(wr, si_v(0, -0.10 * H, 0.01 * H)); }
        u->arms[s] = got; u->j[o] = si_mix(si_v(xn, sh.y + 0.01 * H, zn), sh, 0.22); u->j[o + 1] = sh; u->j[o + 2] = el; u->j[o + 3] = wr; u->tip[s] = hd;
    }
    free(axl); free(axr); free(mark); free(q); free(ok); free(d); free(pre); free(lab); free(old); free(leg); free(wy); free(cz); free(cx); return 1;
#undef SI_LEGC
#undef SI_YI
#undef SI_YC
}
/* segmentos que representam cada osso no solido */
static int si_segs(const SiHum *u, int b, SiV (*s)[2]) {
    const SiV *j = u->j; int n = 0;
#define SI_S(a_, b_) { s[n][0] = a_; s[n++][1] = b_; }
    switch (b) {
    case SH_HIPS: SI_S(j[SH_HIPS], j[SH_SPINE]) SI_S(j[SH_HIPS], si_mix(j[SH_HIPS], j[SH_LUL], 0.75)) SI_S(j[SH_HIPS], si_mix(j[SH_HIPS], j[SH_RUL], 0.75)) break;
    case SH_UCHEST: SI_S(j[SH_UCHEST], j[SH_NECK]) SI_S(j[SH_UCHEST], j[SH_LSHO]) SI_S(j[SH_UCHEST], j[SH_RSHO]) break;
    case SH_HEAD: SI_S(j[SH_HEAD], si_v(j[SH_HEAD].x, u->H - 0.35 * (u->H - j[SH_HEAD].y), j[SH_HEAD].z)) break;
    case SH_LHAND: SI_S(j[b], u->tip[0]) break; case SH_RHAND: SI_S(j[b], u->tip[1]) break; case SH_LTOE: SI_S(j[b], u->tip[2]) break; case SH_RTOE: SI_S(j[b], u->tip[3]) break;
    default: SI_S(j[b], j[b + 1]) }
#undef SI_S
    return n;
}
static void si_top4(SiVx *v, const float *w) { double s = 0; int k[4] = {0, 0, 0, 0}; float b[4] = {0}; for (int i = 0; i < SH_N; i++) { float x = w[i]; int q = i; for (int e = 0; e < 4; e++) if (x > b[e]) { const float t = b[e]; const int z = k[e]; b[e] = x; k[e] = q; x = t; q = z; } } for (int e = 0; e < 4; e++) { if (b[e] < 0.02f * b[0]) b[e] = 0; s += b[e]; } for (int e = 0; e < 4; e++) { v->w[e] = (float)(b[e] / s); v->j[e] = (uint16_t)(b[e] > 0 ? k[e] : 0); } }
static void si_weights(SiModel *m, const SiVox *v, const SiHum *u, const uint8_t *legmask) {
    int np, npc; int *pid = si_posid(m, &np), *rep = xalloc((size_t)np + 1, sizeof *rep), *vox = xalloc((size_t)np + 1, sizeof *vox); float *D = xalloc((size_t)np * SH_N + 1, 4), *W = xalloc((size_t)np * SH_N + 1, 4), *d = xalloc((size_t)v->n, 4); uint8_t *ok = xalloc((size_t)v->n, 1); for (int i = 0; i < m->nv; i++) rep[pid[i]] = i;
    for (int i = 0; i < np; i++) vox[i] = si_vat(v, si_f3(m->V[rep[i]].p));
    for (int b = 0; b < SH_N; b++) {
        /* uma perna nao pega peso da outra, nem de osso de braco, mesmo que as partes se encostem */
        const int side = b >= SH_RUL ? 2 : b >= SH_LUL ? 1 : 0; for (int i = 0; i < v->n; i++) { ok[i] = v->s[i] && !(side && legmask[i] && legmask[i] != side) && !(b >= SH_LSHO && b < SH_LUL && legmask[i]); d[i] = 1e30f; }
        SiV s[3][2]; const int ns = si_segs(u, b, s); int any = 0; for (int pass = 0; pass < 2 && !any; pass++) for (int e = 0; e < ns; e++) { const int k = (int)(si_len(si_sub(s[e][1], s[e][0])) / (0.5 * v->h)) + 1; for (int i = 0; i <= k; i += pass ? k : 1) { const SiV p = si_mix(s[e][0], s[e][1], (double)i / k); int c = si_vat(v, p); if (!ok[c] && pass) { double bd = 1e30; int bi = -1; for (int q = 0; q < v->n; q++) if (ok[q]) { const double z = si_len(si_sub(si_vc(v, q), p)); if (z < bd) { bd = z; bi = q; } } c = bi; } if (c >= 0 && ok[c]) { d[c] = 0; any = 1; } } }
        si_geo(v, ok, d, NULL); for (int i = 0; i < np; i++) D[i * SH_N + b] = d[vox[i]] < 1e29f ? (float)si_max(d[vox[i]] * v->h, 0.25 * v->h) : 1e6f;
    }
    double rad[SH_N], cnt[SH_N]; for (int b = 0; b < SH_N; b++) rad[b] = cnt[b] = 0;
    for (int i = 0; i < np; i++) { int b = 0; for (int k = 1; k < SH_N; k++) if (D[i * SH_N + k] < D[i * SH_N + b]) b = k; if (D[i * SH_N + b] < 1e5f) { rad[b] += D[i * SH_N + b]; cnt[b]++; } } for (int b = 0; b < SH_N; b++) rad[b] = si_max(cnt[b] > 20 ? rad[b] / cnt[b] : 0.03 * u->H, 0.012 * u->H);
    for (int i = 0; i < np; i++) { float s = 0; for (int b = 0; b < SH_N; b++) { const double x = D[i * SH_N + b] / rad[b]; W[i * SH_N + b] = (float)(1 / (x * x * x * x * x + 1e-9)); s += W[i * SH_N + b]; } for (int b = 0; b < SH_N; b++) W[i * SH_N + b] /= s; }
    /* suaviza pelas arestas, mais vezes em malha fina: alcance de uns 2% da altura */
    int ne, f; SiEd *e = si_edges(m, pid, &ne); double el = 0; int nu = 0; for (int i = 0, j; i < ne; i = j) { j = si_edrun(e, ne, i, &f); el += si_len(si_sub(si_f3(m->V[rep[e[i].a]].p), si_f3(m->V[rep[e[i].b]].p))); e[nu++] = e[i]; } el /= nu + 1e-9; const int it = (int)si_clamp(si_max(1, 0.02 * u->H / (el + 1e-9)) * si_max(1, 0.02 * u->H / (el + 1e-9)), 2, 30); int *deg = xalloc((size_t)np + 1, sizeof *deg); for (int i = 0; i < nu; i++) { deg[e[i].a]++; deg[e[i].b]++; }
    for (int k = 0; k < it; k++) { memcpy(D, W, (size_t)np * SH_N * 4); memset(W, 0, (size_t)np * SH_N * 4); for (int i = 0; i < nu; i++) { float *a = W + e[i].a * SH_N, *b = W + e[i].b * SH_N; const float *x = D + e[i].a * SH_N, *y = D + e[i].b * SH_N; for (int c = 0; c < SH_N; c++) { a[c] += y[c]; b[c] += x[c]; } } for (int i = 0; i < np; i++) for (int c = 0; c < SH_N; c++) W[i * SH_N + c] = deg[i] ? 0.5f * D[i * SH_N + c] + 0.5f * W[i * SH_N + c] / (float)deg[i] : D[i * SH_N + c]; }
    /* pecas soltas e pequenas (oculos, botoes, brincos) andam inteiras: peso medio */
    int *pc = si_pieces(m, pid, np, &npc); SiV *a0 = xalloc((size_t)npc + 1, sizeof *a0), *a1 = xalloc((size_t)npc + 1, sizeof *a1); float *aw = xalloc((size_t)npc * SH_N + 1, 4); for (int i = 0; i < npc; i++) { a0[i] = si_v(1e30, 1e30, 1e30); a1[i] = si_v(-1e30, -1e30, -1e30); }
    for (int i = 0; i < np; i++) { const int c = pc[i]; const SiV p = si_f3(m->V[rep[i]].p); a0[c] = si_v(si_min(a0[c].x, p.x), si_min(a0[c].y, p.y), si_min(a0[c].z, p.z)); a1[c] = si_v(si_max(a1[c].x, p.x), si_max(a1[c].y, p.y), si_max(a1[c].z, p.z)); for (int b = 0; b < SH_N; b++) aw[c * SH_N + b] += W[i * SH_N + b]; }
    for (int i = 0; i < m->nv; i++) { const int c = pc[pid[i]]; si_top4(&m->V[i], npc > 1 && si_len(si_sub(a1[c], a0[c])) < 0.09 * u->H ? aw + c * SH_N : W + pid[i] * SH_N);
        if (u->hem > 0) {      /* saia: as duas pernas puxam o tecido por igual no meio; nada de rasgar */
            const double y = m->V[i].p[1], hy = u->j[SH_HIPS].y; const float ax = fabsf(m->V[i].p[0]); if (y < u->hem - 0.01 * u->H || y > hy || ax > 0.16 * u->H) continue; const double t = si_clamp((hy - y) / (hy - u->hem), 0, 1), x = si_clamp((m->V[i].p[0] - u->j[SH_HIPS].x) / (0.09 * u->H), -1, 1), l = 0.5 + 0.75 * (x - x * x * x / 3), hp = 1 - si_min(1, 1.15 * t); SiVx *q = &m->V[i];
            q->j[0] = SH_HIPS; q->j[1] = SH_LUL; q->j[2] = SH_RUL; q->j[3] = 0; q->w[0] = (float)hp; q->w[1] = (float)((1 - hp) * l); q->w[2] = (float)((1 - hp) * (1 - l)); q->w[3] = 0;
        } }
    free(pid); free(rep); free(vox); free(D); free(W); free(d); free(ok); free(e); free(deg); free(pc); free(a0); free(a1); free(aw);
}
static void si_dropbones(SiModel *m) { for (int c = 0; c < m->nc; c++) si_clipfree(&m->C[c]); free(m->C); m->C = NULL; m->nc = 0; free(m->B); m->B = NULL; m->nb = 0; }
static void si_bones(SiModel *m, const SiHum *u, const char *const *names) {      /* sem giro no descanso: cada osso alinhado ao mundo */
    si_dropbones(m); m->B = xalloc(SH_N, sizeof *m->B); m->nb = SH_N;
    for (int b = 0; b < SH_N; b++) { SiBone *q = &m->B[b]; snprintf(q->name, sizeof q->name, "%s", names[b]); q->parent = SH_PAR[b]; si_put3(q->t, SH_PAR[b] < 0 ? u->j[b] : si_sub(u->j[b], u->j[SH_PAR[b]])); q->q[3] = q->s[0] = q->s[1] = q->s[2] = 1; }
}
/* giro em torno de Y pela forma: ombros e bracos fazem o corpo mais largo que fundo */
static double si_body_yaw(const SiModel *m) {
    SiV lo, hi; si_box(m, &lo, &hi); const double H = hi.y - lo.y; double A = 0, mx = 0, mz = 0, xx = 0, xz = 0, zz = 0; for (int p = 0; p < 2; p++) for (int t = 0; t < m->nt; t++) { const SiV c = si_mul(si_add(si_f3(m->V[m->T[t].v[0]].p), si_add(si_f3(m->V[m->T[t].v[1]].p), si_f3(m->V[m->T[t].v[2]].p))), 1 / 3.0); if (c.y < lo.y + 0.55 * H || c.y > lo.y + 0.85 * H) continue; const double a = si_len(si_tn(m, t)); if (!p) { A += a; mx += a * c.x; mz += a * c.z; } else { const double x = c.x - mx / A, z = c.z - mz / A; xx += a * x * x; xz += a * x * z; zz += a * z * z; } } if (A <= 0) return 0;
    return 0.5 * atan2(2 * xz, xx - zz);      /* angulo do eixo largo em relacao a X, no plano x-z */
}
/* tudo: endireita, mede, acha as juntas, pesa. front: NULL = achar sozinho */
static int si_rig_human(SiModel *m, double height, const char *front, const char *const *names, SiHum *u) {
    si_dropbones(m); SiV f; if (front && *front) { if (!si_axis(front, &f) || f.y != 0) return si_fail("use --front +z, -z, +x or -x", "\"%s\" is not a horizontal direction", front); si_front(m, f); } else { double a = si_body_yaw(m); const double q = floor(a / (SI_PI / 2) + 0.5) * SI_PI / 2; if (fabs(a - q) < 8 * SI_PI / 180) a = q; if (fabs(a) > 1e-3) si_xform(m, si_qaxis(si_v(0, 1, 0), a), 1, si_v(0, 0, 0)); }
    SiV lo, hi; si_ground(m); si_box(m, &lo, &hi); if (hi.y <= 0) return si_fail("check the model", "the model is flat"); si_xform(m, (SiQ){0, 0, 0, 1}, height / hi.y, si_v(0, 0, 0));
    for (int turn = 0; turn < 2; turn++) {
        int N = 170, best = 0; for (;; N += 70) {      /* braco perto do corpo pede voxel menor */
            SiVox v; if (!si_voxels(m, height / N, &v)) return si_fail("give the model of one person only", "the model is too wide for a person"); uint8_t *lm = xalloc((size_t)v.n, 1); int face = 0; si_landmarks(m, &v, u, &face, lm);
            if (!turn && !(front && *front) && face < 0) { free(lm); free(v.s); si_xform(m, si_qaxis(si_v(0, 1, 0), SI_PI), 1, si_v(0, 0, 0)); best = -1; break; }
            if ((u->arms[0] && u->arms[1] && u->legs) || N >= 240) { si_weights(m, &v, u, lm); free(lm); free(v.s); si_bones(m, u, names); best = 1; if (!face && !(front && *front)) si_note(m, "which way the person faces was not clear from the feet: look at the picture, use --front -z if it is turned"); break; }
            free(lm); free(v.s);
        }
        if (best > 0) break;
    }
    if (!u->legs) si_note(m, "DEFECT: the legs are joined (skirt, robe or bad mesh): their joints were placed by proportion"); for (int s = 0; s < 2; s++) if (!u->arms[s]) si_note(m, "DEFECT: the %s arm is stuck to the body: its joints were placed by proportion and the skin will stretch. Make the model again with the arms away from the body (A pose)", s ? "right" : "left"); if (!u->neck) si_note(m, "the neck was not visible (hair or hood): placed by proportion");
    return 1;
}
