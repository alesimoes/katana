/* ---------- body/world_shape.c: formas curvas para o que fica dentro de casa ----------
 * Um objeto (sofa, luminaria, moldura) junta vertices por material entre wq_begin e wq_end; cada material vira uma peca WP_MESH, que se ve
 * mas nao colide. A colisao do objeto sao caixas simples a parte (wq_solid), que nao se veem. Coordenadas no referencial corrente, com um
 * giro livre opcional (wq_push) para o que fica inclinado. */
static int g_wo_fine;      /* detalhe do interior: 0 cidade cheia (caixas), 1 medio, 2 construcao sozinha */
static WoShape g_wq[WM_N]; static struct { WoV x, y, z, o; } g_wqm; typedef struct { WoV x, y, z, o; } WoTilt;
static int wq_seg(int n) { return g_wo_fine > 1 ? n : g_wo_fine ? (n + 1) / 2 < 6 ? 6 : (n + 1) / 2 : 5; }
static void wq_begin(void) { memset(g_wq, 0, sizeof g_wq); g_wqm.x = wo_v(1, 0, 0); g_wqm.y = wo_v(0, 1, 0); g_wqm.z = wo_v(0, 0, 1); g_wqm.o = wo_v(0, 0, 0); }
static WoV wq_dir(WoV v) { return wo_add(wo_add(wo_mul(g_wqm.x, v.x), wo_mul(g_wqm.y, v.y)), wo_mul(g_wqm.z, v.z)); }
/* origem deslocada e giros em graus: em Y, depois em X (deitar para tras) e em Z (tombar de lado) */
static WoTilt wq_push(double x, double y, double z, double ry, double rx, double rz) {
    const WoTilt old = {g_wqm.x, g_wqm.y, g_wqm.z, g_wqm.o}; const double k = 0.017453292519943295, a = ry * k, b = rx * k, c = rz * k; const WoV o = wo_add(g_wqm.o, wq_dir(wo_v(x, y, z)));
    WoV e[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; i++) { WoV v = e[i]; v = wo_v(v.x * cos(c) - v.y * sin(c), v.x * sin(c) + v.y * cos(c), v.z); v = wo_v(v.x, v.y * cos(b) - v.z * sin(b), v.y * sin(b) + v.z * cos(b)); v = wo_v(v.x * cos(a) + v.z * sin(a), v.y, -v.x * sin(a) + v.z * cos(a)); e[i] = wq_dir(v); }
    g_wqm.x = e[0]; g_wqm.y = e[1]; g_wqm.z = e[2]; g_wqm.o = o; return old;
}
static void wq_pop(WoTilt t) { g_wqm.x = t.x; g_wqm.y = t.y; g_wqm.z = t.z; g_wqm.o = t.o; }
static float g_wquv[2];
static int wq_wood(int mat) { return g_wm[mat].surface[0] == 'w' && g_wm[mat].surface[2] == 'o'; }
static int wq_v(int mat, WoV p, WoV n) {
    WoShape *q = &g_wq[mat]; const WoF f = g_sc.f; p = wo_add(g_wqm.o, wq_dir(p)); n = wo_norm(wq_dir(n)); const WoV w = wo_at(f, p.x, p.y, p.z);
    q->v = wo_grow(q->v, (size_t)q->nv * 48, (size_t)(q->nv + 1) * 48); double *d = q->v + (size_t)q->nv * 6; d[0] = w.x; d[1] = w.y; d[2] = w.z; d[3] = f.c * n.x + f.s * n.z; d[4] = n.y; d[5] = -f.s * n.x + f.c * n.z; if (g_wo_uv) { q->uv = wo_grow(q->uv, (size_t)q->nv * 8, (size_t)(q->nv + 1) * 8); q->uv[q->nv * 2] = g_wquv[0]; q->uv[q->nv * 2 + 1] = g_wquv[1]; } return q->nv++;
}
static void wq_t(int mat, int a, int b, int c) { WoShape *q = &g_wq[mat]; *WO_PUSH(q->ix, q->ni) = (uint32_t)a; *WO_PUSH(q->ix, q->ni) = (uint32_t)b; *WO_PUSH(q->ix, q->ni) = (uint32_t)c; }
static void wq_quad(int mat, WoV a, WoV b, WoV c, WoV d) { const WoV n = wo_norm(wo_cross(wo_sub(b, a), wo_sub(d, a))); const WoV q[4] = {a, b, c, d}; int v = 0, w = 0; if (g_wo_uv && wq_wood(mat)) { float e[3][2]; wo_plane(a, n, 0, e[0]); wo_plane(b, n, 0, e[1]); wo_plane(d, n, 0, e[2]); w = fabs(e[1][0] - e[0][0]) + fabs(e[2][0] - e[0][0]) > fabs(e[1][1] - e[0][1]) + fabs(e[2][1] - e[0][1]); } for (int k = 0; k < 4; k++) { if (g_wo_uv) wo_plane(q[k], n, w, g_wquv); const int e = wq_v(mat, q[k], n); if (!k) v = e; } wq_t(mat, v, v + 1, v + 2); wq_t(mat, v, v + 2, v + 3); }
/* fecha o objeto: uma peca por material, com os vertices relativos ao centro dela */
static void wq_end(void) {
    const WoF f = g_sc.f;
    for (int m = 0; m < WM_N; m++) {
        WoShape *q = &g_wq[m]; if (!q->ni) continue;
        double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
        for (int i = 0; i < q->nv; i++) {
            double *d = q->v + (size_t)i * 6; const double x = d[0] - f.x, z = d[2] - f.z, nx = d[3], nz = d[5]; d[0] = f.c * x - f.s * z; d[1] -= f.y; d[2] = f.s * x + f.c * z; d[3] = f.c * nx - f.s * nz; d[5] = f.s * nx + f.c * nz;
            for (int k = 0; k < 3; k++) { lo[k] = wo_min(lo[k], d[k]); hi[k] = wo_max(hi[k], d[k]); }
        }
        WoPart *p = wo_part(WP_MESH, (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2, wo_max(5e-4, (hi[0] - lo[0]) / 2), wo_max(5e-4, (hi[1] - lo[1]) / 2), wo_max(5e-4, (hi[2] - lo[2]) / 2), m, WF_DECAL);
        for (int i = 0; i < q->nv; i++) for (int k = 0; k < 3; k++) q->v[(size_t)i * 6 + (size_t)k] -= (lo[k] + hi[k]) / 2;
        p->mesh = g_sc.nx; *WO_PUSH(g_sc.x, g_sc.nx) = *q; memset(q, 0, sizeof *q);
    }
}
static void wq_solid(double x0, double x1, double y0, double y1, double z0, double z1, int mat) { wo_b(x0, x1, y0, y1, z0, z1, mat, WF_SOLID | WF_HIDE); }

/* ---- superficies ---- */
/* grade nu x nv com normais suaves; wrap: a ultima coluna repete a primeira. Fora = (coluna) x (linha) */
static double g_wq_round = 2; static int g_wq_down;      /* volta fechada: a textura se ajusta para emendar a cada tantos metros; 1: a linha 0 da grade e a de cima */
static void wq_grid(int mat, const WoV *p, int nu, int nv, int wrap, int both) {
    WoV *n = wo_alloc((size_t)nu * (size_t)nv * sizeof *n);
    for (int j = 0; j + 1 < nv; j++) for (int i = 0; i + 1 < nu; i++) {
        const int a = j * nu + i, b = a + 1, c = a + nu, d = c + 1; const WoV n1 = wo_cross(wo_sub(p[b], p[a]), wo_sub(p[c], p[a])), n2 = wo_cross(wo_sub(p[d], p[b]), wo_sub(p[c], p[b]));
        n[a] = wo_add(n[a], n1); n[b] = wo_add(n[b], wo_add(n1, n2)); n[c] = wo_add(n[c], wo_add(n1, n2)); n[d] = wo_add(n[d], n2);
    }
    if (wrap) for (int j = 0; j < nv; j++) { const WoV s = wo_add(n[j * nu], n[j * nu + nu - 1]); n[j * nu] = n[j * nu + nu - 1] = s; }
    for (int e = 0; e < 2; e++) {      /* polo: todos os pontos da linha juntos */
        const int j = e ? nv - 1 : 0; WoV s = wo_v(0, 0, 0); double w = 0; for (int i = 0; i < nu; i++) { s = wo_add(s, n[j * nu + i]); w = wo_max(w, wo_len(wo_sub(p[j * nu + i], p[j * nu]))); }
        if (w < 1e-6) for (int i = 0; i < nu; i++) n[j * nu + i] = s;
    }
    double *lu = NULL, *lv = NULL;
    if (g_wo_uv) {      /* metros ao longo da linha mais comprida e ao longo das colunas */
        lu = wo_alloc((size_t)nu * sizeof *lu); lv = wo_alloc((size_t)nv * sizeof *lv); int best = 0; double top = -1; for (int j = 0; j < nv; j++) { double s = 0; for (int i = 1; i < nu; i++) s += wo_len(wo_sub(p[j * nu + i], p[j * nu + i - 1])); if (s > top) { top = s; best = j; } }
        for (int i = 1; i < nu; i++) lu[i] = lu[i - 1] + wo_len(wo_sub(p[best * nu + i], p[best * nu + i - 1])); for (int j = 1; j < nv; j++) lv[j] = lv[j - 1] + wo_len(wo_sub(p[j * nu + nu / 2], p[(j - 1) * nu + nu / 2]));
        const double w = top / wo_max(1, floor(top / g_wq_round + 0.5)) / g_wq_round; if (wrap && top > g_wq_round) for (int i = 0; i < nu; i++) lu[i] /= w;
    }
    for (int side = 0; side < (both ? 2 : 1); side++) {
        int v0 = -1; for (int i = 0; i < nu * nv; i++) { if (lu) { g_wquv[0] = (float)lu[i % nu]; g_wquv[1] = (float)(g_wq_down ? lv[i / nu] : -lv[i / nu]); } const int k = wq_v(mat, p[i], side ? wo_mul(n[i], -1) : n[i]); if (!i) v0 = k; }
        for (int j = 0; j + 1 < nv; j++) for (int i = 0; i + 1 < nu; i++) {
            const int a = j * nu + i, b = a + 1, c = a + nu, d = c + 1;
            if (wo_len(wo_cross(wo_sub(p[b], p[a]), wo_sub(p[c], p[a]))) > 1e-12) wq_t(mat, v0 + a, v0 + (side ? c : b), v0 + (side ? b : c));
            if (wo_len(wo_cross(wo_sub(p[d], p[b]), wo_sub(p[c], p[b]))) > 1e-12) wq_t(mat, v0 + b, v0 + (side ? c : d), v0 + (side ? d : c));
        }
    }
    wo_free(n); wo_free(lu); wo_free(lv);
}
static double wq_pow(double v, double e) { return v < 0 ? -pow(-v, e) : pow(v, e); }
/* cortes empilhados de baixo para cima por fora (e de cima para baixo por dentro): superelipses de meias medidas rx, rz e quina e (1 = elipse,
 * perto de 0 = retangulo). Um canto vivo no perfil separa as normais */
typedef struct { double y, x, z, rx, rz, e; } WoCut;
static void wq_loft(int mat, const WoCut *c, int n, int seg) {
    const int nu = wq_seg(seg) + 1; WoV *p = wo_alloc((size_t)nu * (size_t)n * sizeof *p); int row = 0;
#define WQ_ROW(k) do { for (int i_ = 0; i_ < nu; i_++) { const double a_ = 6.283185307179586 * (i_ % (nu - 1)) / (nu - 1) + (c[k].e < 0.6 && nu < 9 ? 0.7853981634 : 0); p[row * nu + i_] = wo_v(c[k].x + c[k].rx * wq_pow(cos(a_), c[k].e), c[k].y, c[k].z - c[k].rz * wq_pow(sin(a_), c[k].e)); } row++; } while (0)
    for (int k = 0; k < n; k++) {
        WQ_ROW(k); if (!k || k == n - 1) continue;
        const double ax = c[k].rx - c[k - 1].rx + c[k].rz - c[k - 1].rz, ay = 2 * (c[k].y - c[k - 1].y), bx = c[k + 1].rx - c[k].rx + c[k + 1].rz - c[k].rz, by = 2 * (c[k + 1].y - c[k].y), la = hypot(ax, ay), lb = hypot(bx, by);
        if (la > 1e-9 && lb > 1e-9 && (ax * bx + ay * by) / (la * lb) < 0.72) { wq_grid(mat, p, nu, row, 1, 0); row = 0; WQ_ROW(k); }
    }
#undef WQ_ROW
    if (row > 1) wq_grid(mat, p, nu, row, 1, 0);
    wo_free(p);
}
/* torneado: pares raio, altura */
static void wq_lathe(int mat, double x, double z, const double (*pr)[2], int n, int seg) { WoCut c[24]; for (int i = 0; i < n && i < 24; i++) c[i] = (WoCut){pr[i][1], x, z, wo_max(pr[i][0], 0), wo_max(pr[i][0], 0), 1}; wq_loft(mat, c, n < 24 ? n : 24, seg); }
static void wq_disc(int mat, double x, double y, double z, double r, double h, int seg) { const double p[4][2] = {{0, y}, {r, y}, {r, y + h}, {0, y + h}}; wq_lathe(mat, x, z, p, 4, seg); }
/* caixa com as quinas arredondadas: raio r, n divisoes ate o meio da quina; r = 0 ou detalhe 0: caixa viva */
static void wq_rbox(int mat, double x0, double x1, double y0, double y1, double z0, double z1, double r, int n) {
    const double h[3] = {(x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2}, c[3] = {(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2}; r = wo_min(r, 0.98 * wo_min(h[0], wo_min(h[1], h[2])));
    if (r < 1e-4 || !g_wo_fine) { n = 0; r = 0; } else if (g_wo_fine < 2) n = 1;
    if (n > 4) n = 4;
    const int k = n ? 2 * n + 2 : 2; double g[3][10]; for (int a = 0; a < 3; a++) for (int i = 0; i < k; i++) { const int m = i < k / 2 ? i : k - 1 - i; const double t = n ? r * (1 - tan(0.7853981633974483 * (n - m) / n)) : 0; g[a][i] = (i < k / 2 ? -1 : 1) * (h[a] - t); }
    for (int f = 0; f < 6; f++) {
        const int ax = f / 2, s = f & 1 ? -1 : 1, u = (ax + 1) % 3, w = (ax + 2) % 3; int v0 = -1;
        for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
            double q[3], p[3], m[3]; q[ax] = s * h[ax]; q[u] = g[u][i]; q[w] = g[w][j]; double l = 0; for (int e = 0; e < 3; e++) { const double b = wo_clamp(q[e], -(h[e] - r), h[e] - r); m[e] = q[e] - b; p[e] = b; l += m[e] * m[e]; }
            if (!n) { m[0] = m[1] = m[2] = 0; m[ax] = s; l = 1; } l = sqrt(l); for (int e = 0; e < 3; e++) { m[e] /= l; p[e] += c[e] + r * m[e]; }
            if (g_wo_uv) { const int lg = wq_wood(mat) ? h[u] > h[w] : ax == 0 ? 1 : 0, sw = wq_wood(mat) ? lg : ax == 0 ? 1 : ax == 2 ? 0 : 1; g_wquv[sw ? 1 : 0] = (float)(q[u] + c[u]) * (!wq_wood(mat) && u == 1 ? -1 : 1); g_wquv[sw ? 0 : 1] = (float)(q[w] + c[w]) * (!wq_wood(mat) && w == 1 ? -1 : 1); }
            const int v = wq_v(mat, wo_v(p[0], p[1], p[2]), wo_v(m[0], m[1], m[2])); if (v0 < 0) v0 = v;
        }
        for (int j = 0; j + 1 < k; j++) for (int i = 0; i + 1 < k; i++) { const int a = v0 + j * k + i, b = a + 1, d = a + k, e = d + 1; if (s > 0) { wq_t(mat, a, b, e); wq_t(mat, a, e, d); } else { wq_t(mat, a, e, b); wq_t(mat, a, d, e); } }
    }
}
static void wq_b(int mat, double x0, double x1, double y0, double y1, double z0, double z1) { wq_rbox(mat, x0, x1, y0, y1, z0, z1, 0, 0); }
static void wq_r(int mat, double x0, double x1, double y0, double y1, double z0, double z1) { wq_rbox(mat, x0, x1, y0, y1, z0, z1, 0.004, 1); }      /* marcenaria: quina quebrada de 4 mm */
/* almofada: superelipsoide; e: quina na horizontal, ev: na vertical (menor = mais quadrado) */
static void wq_puff(int mat, double x, double y, double z, double hx, double hy, double hz, double e, double ev, int nu, int nv) {
    if (!g_wo_fine) { wq_b(mat, x - hx, x + hx, y - hy, y + hy, z - hz, z + hz); return; }
    nu = wq_seg(nu) / 4 * 4 + 1; nv = wq_seg(nv) / 2 * 2 + 1; WoV *p = wo_alloc((size_t)nu * (size_t)nv * sizeof *p);
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { const double a = 6.283185307179586 * (i % (nu - 1)) / (nu - 1), b = 3.141592653589793 * ((double)j / (nv - 1) - 0.5), cb = j == 0 || j == nv - 1 ? 0 : wq_pow(cos(b), ev); p[j * nu + i] = wo_v(x + hx * cb * wq_pow(cos(a), e), y + hy * wq_pow(sin(b), ev), z - hz * cb * wq_pow(sin(a), e)); }
    wq_grid(mat, p, nu, nv, 1, 0); wo_free(p);
}
static void wq_ball(int mat, double x, double y, double z, double r, int seg) { wq_puff(mat, x, y, z, r, r, r, 1, 1, seg, seg / 2 + 1); }
/* cano por uma linha de pontos, raio de r0 a r1, com tampas */
static void wq_tube(int mat, const WoV *q, int n, double r0, double r1, int seg) {
    const int nu = (g_wo_fine ? wq_seg(seg) : 4) + 1; WoV *p = wo_alloc((size_t)nu * (size_t)(n + 2) * sizeof *p), N = wo_v(0, 0, 0);
    for (int j = 0; j < n; j++) {
        const WoV T = wo_norm(wo_sub(q[j + 1 < n ? j + 1 : j], q[j ? j - 1 : 0])); if (!j) N = wo_norm(wo_cross(fabs(T.y) > 0.9 ? wo_v(1, 0, 0) : wo_v(0, 1, 0), T));
        N = wo_norm(wo_sub(N, wo_mul(T, wo_dot(N, T)))); const WoV Bn = wo_cross(T, N); const double r = wo_lerp(r0, r1, n > 1 ? (double)j / (n - 1) : 0);
        for (int i = 0; i < nu; i++) { const double a = 6.283185307179586 * (i % (nu - 1)) / (nu - 1); p[j * nu + i] = wo_add(q[j], wo_add(wo_mul(N, r * cos(a)), wo_mul(Bn, r * sin(a)))); }
    }
    wq_grid(mat, p, nu, n, 1, 0);
    for (int e = 0; e < 2; e++) { const int j = e ? n - 1 : 0; const WoV c = q[j], d = wo_norm(wo_sub(q[e ? n - 1 : 0], q[e ? n - 2 : 1])); const int v = wq_v(mat, c, d); for (int i = 0; i < nu; i++) wq_v(mat, p[j * nu + i], d); for (int i = 0; i + 1 < nu; i++) wq_t(mat, v, v + 1 + (e ? i : i + 1), v + 1 + (e ? i + 1 : i)); }
    wo_free(p);
}
static void wq_bar(int mat, double x0, double y0, double z0, double x1, double y1, double z1, double r0, double r1, int seg) { const WoV q[2] = {{x0, y0, z0}, {x1, y1, z1}}; wq_tube(mat, q, 2, r0, r1, seg); }
/* arco suave (Bezier de grau 2) em n passos */
static void wq_bend(int mat, WoV a, WoV b, WoV c, double r, int n, int seg) { WoV q[17]; if (n > 16) n = 16; if (!g_wo_fine) n = 2; for (int i = 0; i <= n; i++) { const double t = (double)i / n, u = 1 - t; q[i] = wo_add(wo_add(wo_mul(a, u * u), wo_mul(b, 2 * u * t)), wo_mul(c, t * t)); } wq_tube(mat, q, n + 1, r, r, seg); }
/* perfil (d, h) levado de a ate b: ponto = a + d*out + h*up; m0, m1: quanto a ponta recua por unidade de d (esquadria) */
static void wq_extr(int mat, WoV a, WoV b, WoV out, WoV up, const double (*pr)[2], int n, double m0, double m1, WoV see) {
    const WoV t = wo_norm(wo_sub(b, a));
    for (int i = 0; i + 1 < n; i++) {
        WoV q[4]; for (int k = 0; k < 4; k++) { const double *e = pr[k == 0 || k == 3 ? i : i + 1]; q[k] = wo_add(wo_add(wo_add(k < 2 ? a : b, wo_mul(out, e[0])), wo_mul(up, e[1])), wo_mul(t, (k < 2 ? m0 : -m1) * e[0])); }
        const WoV nn = wo_cross(wo_sub(q[1], q[0]), wo_sub(q[3], q[0])); if (wo_dot(nn, see) >= 0) wq_quad(mat, q[0], q[1], q[2], q[3]); else wq_quad(mat, q[3], q[2], q[1], q[0]);
    }
}
/* moldura em esquadria num plano vertical (x, y) com a face em +Z: caixilho de quadro e de espelho */
static void wq_frame(int mat, double x0, double x1, double y0, double y1, double z, double w, double d) {
    const double pr[4][2] = {{0, 0}, {0, d}, {w * 0.6, d}, {w, d * 0.45}}; const WoV Z = {0, 0, 1};
    wq_extr(mat, wo_v(x0, y0, z), wo_v(x1, y0, z), wo_v(0, 1, 0), Z, pr, 4, 1, 1, wo_v(0, -0.2, 1)); wq_extr(mat, wo_v(x0, y1, z), wo_v(x1, y1, z), wo_v(0, -1, 0), Z, pr, 4, 1, 1, wo_v(0, 0.2, 1));
    wq_extr(mat, wo_v(x0, y0, z), wo_v(x0, y1, z), wo_v(1, 0, 0), Z, pr, 4, 1, 1, wo_v(-0.2, 0, 1)); wq_extr(mat, wo_v(x1, y0, z), wo_v(x1, y1, z), wo_v(-1, 0, 0), Z, pr, 4, 1, 1, wo_v(0.2, 0, 1));
}
/* luz do interior: ponto no referencial corrente, com o giro de wq_push; candelas */
static void wo_light(double x, double y, double z, double cd, double range) { const WoV p = wo_add(g_wqm.o, wq_dir(wo_v(x, y, z))), w = wo_at(g_sc.f, p.x, p.y, p.z); WoLight *l = WO_PUSH(g_sc.l, g_sc.nl); l->p = w; l->cd = cd; l->range = range; }
