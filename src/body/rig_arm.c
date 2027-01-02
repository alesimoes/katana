/* ---------- body/rig_arm.c: de quem e cada ponto perto da axila, do braco ou do tronco (docs/body/models.md) ----------
 * A manga larga (gola de pelo, ombreira) encosta no tronco: pelo ponto mais perto do doador, a borda de dentro dela pegava pesos do peito e, com o braco
 * erguido, ficava para tras numa teia em ponta. Aqui a dona e quem tem o caminho mais curto por dentro do volume do corpo (o ar custa mais), decidida
 * com os vizinhos da malha, e so na dobra a passagem e gradual, com largura em metros e nao em pontos. Nao usa as normais: a rede da forro e faces viradas. */
typedef struct { int u; double t, lab, keep; } RfArmPt;      /* t: ao longo do braco, em metros; lab: 1 braco, 0 tronco; keep: quanto fica do peso antigo */
/* o caminho mais curto de cada cubo ate os de partida (from: 1), em metros. Por dentro do corpo custa 1; pelo ar, RF_AIR: a borda da manga a 4 cm do tronco
 * fica perto do braco e longe do tronco, e a jaqueta solta ainda e do tronco. Para em far_; 1e9: longe demais. side: so esse lado de x0 */
#define RF_AIR 3.f
static float *rf_way(const RfVol *w, const char *from, double x0, int side, double far_) {
    const size_t N = (size_t)w->n[0] * w->n[1] * w->n[2]; float *d = BD_NEW(float, N); int *q = BD_NEW(int, N + 1); char *on = BD_NEW(char, N); size_t h = 0, t = 0; for (size_t i = 0; i < N; i++) { d[i] = 1e9f; if (from[i]) { d[i] = 0; q[t++] = (int)i; on[i] = 1; } }
    while (h != t) { const int i = q[h]; h = h == N ? 0 : h + 1; on[i] = 0; const int x = i % w->n[0], y = i / w->n[0] % w->n[1], z = i / (w->n[0] * w->n[1]);
        for (int e = 0; e < 27; e++) { const int a = e % 3 - 1, b = e / 3 % 3 - 1, c = e / 9 - 1, k = a * a + b * b + c * c; if (!k || x + a < 0 || y + b < 0 || z + c < 0 || x + a >= w->n[0] || y + b >= w->n[1] || z + c >= w->n[2]) continue; const size_t j = rf_vid(w, x + a, y + b, z + c);
            const float v = d[i] + (float)w->h * (k == 1 ? 1 : k == 2 ? 1.4142f : 1.7321f) * (w->d[j] < 0 ? RF_AIR : 1); if (v >= d[j] - 1e-6f || v > far_ || (w->o.x + (x + a) * w->h - x0) * side < 0) continue; d[j] = v; if (!on[j]) { on[j] = 1; q[t] = (int)j; t = t == N ? 0 : t + 1; } } }
    bd_free(q); bd_free(on); return d;
}
static double rf_way_at(const RfVol *w, const float *d, BdV p) { const BdV f = bv_mul(bv_sub(p, w->o), 1 / w->h); const int x = (int)floor(f.x), y = (int)floor(f.y), z = (int)floor(f.z); return x >= 0 && y >= 0 && z >= 0 && x < w->n[0] && y < w->n[1] && z < w->n[2] ? d[rf_vid(w, x, y, z)] : 1e9; }
/* media com os vizinhos, so entre os pontos da regiao. ed: pares de indices; w: k valores por ponto; pin: quanto cada ponto volta ao valor de origem */
static void rf_diffuse(const int *ed, int ne, int n, double *w, int k, int times, const double *pin) {
    double *s = BD_NEW(double, (size_t)n * k), *w0 = NULL; int *deg = BD_NEW(int, n); if (pin) { w0 = BD_NEW(double, (size_t)n * k); for (size_t i = 0; i < (size_t)n * (size_t)k; i++) w0[i] = w[i]; }
    for (int e = 0; e < 2 * ne; e++) deg[ed[e]]++;
    for (int it = 0; it < times; it++) { memset(s, 0, sizeof(double) * (size_t)n * (size_t)k);
        for (int e = 0; e < ne; e++) { const int a = ed[2 * e], b = ed[2 * e + 1]; for (int i = 0; i < k; i++) { s[(size_t)a * k + i] += w[(size_t)b * k + i]; s[(size_t)b * k + i] += w[(size_t)a * k + i]; } }
        for (int v = 0; v < n; v++) if (deg[v]) for (int i = 0; i < k; i++) { const size_t x = (size_t)v * k + i; const double m = .5 * w[x] + .5 * s[x] / deg[v]; w[x] = pin ? (m + pin[v] * w0[x]) / (1 + pin[v]) : m; } }
    bd_free(s); bd_free(deg); if (w0) bd_free(w0);
}
/* devolve, por ponto, o bit do lado s quando ele e com certeza desse braco */
static char *rf_arms(const RfMesh *M, const int *weld, const BdV *up, int nu, float *acc, const HuBone *B, int nb, const BdV *dp, const int *J, const double *W, int nd, const BdV *NA, double top, double H) {
    enum { NEAR = 6 }; char *cloth = BD_NEW(char, nu); int *loc = BD_NEW(int, nu); char *mine = BD_NEW(char, nu);
    for (int q = 0; q < M->np; q++) if (!rf_piece(M, q, "head") && !rf_piece(M, q, "bust")) for (int v = M->part[q].first; v < M->part[q].first + M->part[q].count; v++) cloth[weld[v]] = 1;
    char *all_ = BD_NEW(char, M->nt); memset(all_, 1, (size_t)M->nt); RfVol V = rf_volume(M, all_, bv(NA[0].x, 0, NA[0].z), top, H); bd_free(all_); const size_t VN = (size_t)V.n[0] * V.n[1] * V.n[2];
    for (int s = 0; s < 2; s++) { const int ua = rf_bone(B, nb, "upper_arm", s), fa = rf_bone(B, nb, "forearm", s); if (ua < 0 || fa < 0) continue;
        const BdV S = NA[ua], d = bv_norm(bv_sub(NA[fa], S)); const double L = bv_dist(NA[fa], S), sg = s ? -1 : 1; char *in = BD_NEW(char, nb); for (int i = 0; i < nb; i++) in[i] = (char)rf_under(B, i, ua);
        /* a dobra da axila no doador: o ponto mais baixo em que ele e meio braco, meio tronco */
        double *ds = BD_NEW(double, nd), low = 1e9, pit = .3 * L; for (int v = 0; v < nd; v++) { double a = 0, all = 0; for (int e = 0; e < BD_K; e++) { const double w = W[v * BD_K + e]; if (w <= 0) continue; all += w; if (in[J[v * BD_K + e]]) a += w; } ds[v] = all > 0 ? a / all : 0; if (ds[v] > .3 && ds[v] < .7 && dp[v].y < low) { low = dp[v].y; pit = bv_dot(bv_sub(dp[v], S), d); } } pit = bd_clamp(pit, .15 * L, .6 * L);
        int *dl = BD_NEW(int, nd), ndl = 0; for (int v = 0; v < nd; v++) if (bv_dist(dp[v], S) < 1.3 * L && (dp[v].x - NA[0].x) * sg > -.02 * H) dl[ndl++] = v;
        /* a regiao: em volta do ombro e do braco ate o cotovelo */
        int n = 0; RfArmPt *R = BD_NEW(RfArmPt, nu); for (int u = 0; u < nu; u++) { loc[u] = -1; if (!cloth[u]) continue; const BdV r = bv_sub(up[u], S); const double t = bv_dot(r, d), rad = bv_len(bv_mad(r, d, -t)); if (t < -.09 * H || t > L || rad > .15 * H || (up[u].x - NA[0].x) * sg < .02 * H) continue; loc[u] = n; R[n].u = u; R[n].t = t;
            R[n].keep = fmax(bd_smooth(.8 * L, L, t), fmax(bd_smooth(.12 * H, .15 * H, rad), bd_smooth(-.05 * H, -.09 * H, t))); n++; }
        if (!n) { bd_free(R); bd_free(dl); bd_free(ds); bd_free(in); continue; }
        int ne = 0, *ed = BD_NEW(int, (size_t)6 * M->nt); double el = 0; for (int t = 0; t < M->nt; t++) for (int e = 0; e < 3; e++) { const int a = loc[weld[M->tri[3 * t + e]]], c = loc[weld[M->tri[3 * t + (e + 1) % 3]]]; if (a < 0 || c < 0 || a == c) continue; ed[2 * ne] = a; ed[2 * ne++ + 1] = c; el += bv_dist(up[R[a].u], up[R[c].u]); } el = ne ? el / ne : .003 * H;
        /* os pesos como braco e como tronco, e qual dos dois combina com o ponto */
        double *A = BD_NEW(double, (size_t)n * nb), *T = BD_NEW(double, (size_t)n * nb), *p = BD_NEW(double, n), *pin = BD_NEW(double, n);
        /* de onde se mede: o miolo do braco (em volta do osso, passada a axila) e o do tronco (85% da largura do tronco do doador) */
        double half = .06 * H; for (int v = 0; v < nd; v++) if (ds[v] < .1 && dp[v].y < S.y - .08 * H && dp[v].y > S.y - .14 * H && fabs(dp[v].x - NA[0].x) < .15 * H) half = fmax(half, .85 * fabs(dp[v].x - NA[0].x));
        float *way[2]; { char *from = BD_NEW(char, VN); for (int k = 0; k < 2; k++) { memset(from, 0, VN); for (int z = 0; z < V.n[2]; z++) for (int y = 0; y < V.n[1]; y++) for (int x = 0; x < V.n[0]; x++) { const BdV P = bv_mad(V.o, bv(x + .5, y + .5, z + .5), V.h), g = bv_sub(P, S); const double t = bv_dot(g, d);
                from[rf_vid(&V, x, y, z)] = k ? t > .35 * L && t < 1.1 * L && bv_len(bv_mad(g, d, -t)) < .028 * H : fabs(P.x - NA[0].x) < half && P.y < S.y + .02 * H && fabs(P.z - S.z) < .05 * H; } way[k] = rf_way(&V, from, NA[0].x, s ? -1 : 1, .2 * H); } bd_free(from); }
        for (int i = 0; i < n; i++) { const int u = R[i].u; const BdV P = up[u];
            for (int k = 0; k < 2; k++) { int id[NEAR], got = 0; double d2[NEAR]; for (int x = 0; x < ndl; x++) { const int v = dl[x]; if ((ds[v] > .5) != k) continue; const BdV g = bv_sub(dp[v], P); const double q = bv_dot(g, g); if (got < NEAR) { id[got] = v; d2[got++] = q; } else { int m = 0; for (int y = 1; y < NEAR; y++) if (d2[y] > d2[m]) m = y; if (q < d2[m]) { id[m] = v; d2[m] = q; } } }
                double *o = (k ? A : T) + (size_t)i * nb, all = 0; for (int y = 0; y < got; y++) for (int e = 0; e < BD_K; e++) { const int b = J[id[y] * BD_K + e]; const double w = W[id[y] * BD_K + e] / (d2[y] + 4e-6 * H * H); if (w > 0 && in[b] == k) { o[b] += w; all += w; } } if (all > 0) for (int b = 0; b < nb; b++) o[b] /= all; else o[k ? ua : B[ua].parent] = 1; }
            const double wa = rf_way_at(&V, way[1], P), wt = rf_way_at(&V, way[0], P); if (wa > 1e8 && wt > 1e8) { const float *a = acc + (size_t)u * nb; for (int b = 0; b < nb; b++) if (in[b]) p[i] += a[b]; pin[i] = .01; } else { p[i] = bd_smooth(-.03 * H, .03 * H, wt - wa); pin[i] = .01 + .05 * fabs(2 * p[i] - 1); } }
        bd_free(way[0]); bd_free(way[1]);
        /* vizinhos decidem juntos; uma ilha cercada pela outra dona troca de lado */
        double *q = BD_NEW(double, n); for (int i = 0; i < n; i++) q[i] = p[i]; rf_diffuse(ed, ne, n, q, 1, 120, pin); for (int i = 0; i < n; i++) R[i].lab = q[i] > .5;
        { int *root = BD_NEW(int, n), *size = BD_NEW(int, n); for (int i = 0; i < n; i++) root[i] = i;
          #define RF_ROOT(x) while (root[x] != x) { root[x] = root[root[x]]; x = root[x]; }
          for (int e = 0; e < ne; e++) { int a = ed[2 * e], c = ed[2 * e + 1]; if (R[a].lab != R[c].lab) continue; RF_ROOT(a) RF_ROOT(c) root[a] = c; } for (int i = 0; i < n; i++) { int r = i; RF_ROOT(r) size[r]++; }
          int big[2] = {0, 0}; for (int i = 0; i < n; i++) { const int k = R[i].lab > .5; if (root[i] == i && size[i] > big[k]) big[k] = size[i]; }
          double *flip = BD_NEW(double, n); char *touch = BD_NEW(char, n); for (int e = 0; e < ne; e++) { int a = ed[2 * e], c = ed[2 * e + 1]; if (R[a].lab == R[c].lab) continue; RF_ROOT(a) RF_ROOT(c) touch[a] = touch[c] = 1; } for (int i = 0; i < n; i++) { int r = i; RF_ROOT(r) flip[i] = touch[r] && size[r] < big[R[i].lab > .5] / 8; } for (int i = 0; i < n; i++) if (flip[i]) R[i].lab = 1 - R[i].lab;
          bd_free(flip); bd_free(touch); bd_free(root); bd_free(size);
          #undef RF_ROOT
        }
        /* em cima do ombro vale a passagem do doador; por baixo do braco e alem da dobra, a dona. Depois a largura: desvio de .032 H pela malha. Por baixo a
         * passagem fica mais na manga que no tronco: o lado do tronco quase nao sobe com o braco, e e a manga que estica */
        const BdV iw = bv_norm(bv_mad(bv(-sg, 0, 0), d, sg * d.x)); double *g = BD_NEW(double, n);
        for (int i = 0; i < n; i++) { const float *a = acc + (size_t)R[i].u * nb; double s0 = 0; for (int b = 0; b < nb; b++) if (in[b]) s0 += a[b]; const double low_ = bd_smooth(-.005 * H, .03 * H, bv_dot(bv_sub(up[R[i].u], S), iw)) * bd_smooth(-.03 * H, .01 * H, R[i].t); g[i] = fmax(low_, bd_smooth(pit - .05 * H, pit + .01 * H, R[i].t)); q[i] = s0 + (R[i].lab - s0) * g[i]; g[i] = low_; }
        const int times = (int)bd_clamp(4 * pow(.032 * H / el, 2), 8, 400); rf_diffuse(ed, ne, n, q, 1, times, NULL); rf_diffuse(ed, ne, n, g, 1, times, NULL); rf_diffuse(ed, ne, n, A, nb, 12, NULL); rf_diffuse(ed, ne, n, T, nb, 12, NULL);
        for (int i = 0; i < n; i++) q[i] *= 1 - g[i] * (1 - q[i]); bd_free(g);
        for (int i = 0; i < n; i++) { float *a = acc + (size_t)R[i].u * nb; if (R[i].lab > .5) mine[R[i].u] |= (char)(1 << s); for (int b = 0; b < nb; b++) a[b] = (float)(R[i].keep * a[b] + (1 - R[i].keep) * (q[i] * A[(size_t)i * nb + b] + (1 - q[i]) * T[(size_t)i * nb + b])); }
        bd_free(A); bd_free(T); bd_free(p); bd_free(pin); bd_free(q); bd_free(ed); bd_free(R); bd_free(dl); bd_free(ds); bd_free(in); }
    bd_free(V.d); bd_free(V.cloth); bd_free(V.by); bd_free(cloth); bd_free(loc); return mine;
}
