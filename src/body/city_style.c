/* ---------- body/city_style.c: altura medida do alto e a idade do bairro, pelos dados do lugar ----------
 * O pais diz so como sao uma casa antiga e uma casa atual ali. Se o quarteirao e antigo ou atual quem diz sao os dados perto dele: ano e patrimonio
 * nas etiquetas, calcamento de pedra, altura e tipo das construcoes. Sem nenhum sinal de antigo, nada fica antigo.
 * "heights": GeoTIFF com a altura das construcoes sobre o chao (0 onde nao ha), em metros. "old": [lat, lon] de patrimonio historico conhecido. */
static CiDem g_csh; static struct { int sky, towers, blocks; } g_csk;
typedef struct { double x, z, old, now; } CiAge; static CiAge *g_csa; static int g_ncsa; static int g_cp_new;      /* 1: os sinais mudaram */
static void ci_heights(const char *js, const double *box) {
    memset(&g_csh, 0, sizeof g_csh); memset(&g_csk, 0, sizeof g_csk); char path[1200]; const char *v = wo_key(js, "heights"); if (!v || !strncmp(v, "null", 4)) return;
    if (!ci_json_str(v, path, sizeof path)) { wo_next_step("use \"heights\":\"maps/heights.tif\""); wo_fail("heights: give the path of a GeoTIFF with the height of the buildings"); }
    const int was = g_ncd; ci_read_dem(path, box); if (g_ncd > was) { g_csh = g_cd[was]; g_ncd = was; }
}
/* altura da construcao no ponto; 0 = chao; -1 = sem dado */
static double ci_hi(double x, double z) {
    if (!g_csh.v) return -1;
    double la, lo, u, v; ci_to_ll(x, z, &la, &lo); ci_dem_at(&g_csh, la, lo, &u, &v); const int i = (int)floor(u + 0.5), j = (int)floor(v + 0.5); if (i < 0 || j < 0 || i >= g_csh.w || j >= g_csh.h) return -1;
    const double h = g_csh.v[(size_t)j * g_csh.w + i]; return h < 0 ? -1 : h;
}
/* quadrilatero: parte dele com construcao vista do alto (-1: sem dado) e a altura tipica dela */
static double ci_hi_quad(const CiPt *q, double *h) {
    double v[100]; int n = 0, all = 0; for (int k = 0; k < 100; k++) { const double s = (k % 10 + 0.5) / 10, t = (k / 10 + 0.5) / 10, x = wo_lerp(wo_lerp(q[0].x, q[1].x, s), wo_lerp(q[3].x, q[2].x, s), t), z = wo_lerp(wo_lerp(q[0].z, q[1].z, s), wo_lerp(q[3].z, q[2].z, s), t), y = ci_hi(x, z); if (y < 0) continue; all++; if (y > 1.8) v[n++] = y; }
    if (all < 60) return -1;
    qsort(v, (size_t)n, sizeof *v, ci_dcmp); *h = n ? v[n * 7 / 10] : 0; return (double)n / all;
}
static void ci_retag(CiPoly *q) { const int t0 = g_cm.ntg; for (int i = 0; i < q->nt; i++) { const CiTag t = g_cm.tg[q->t0 + i]; *WO_PUSH(g_cm.tg, g_cm.ntg) = t; } q->t0 = t0; }
static void ci_put_num(const char *k, double v) { char s[24]; snprintf(s, sizeof s, "%.1f", v); ci_put_tag(k, s); }
static int ci_add_quad(const CiPt *q, int64_t id, int t0) { CiRing R = {0}; CiPt *p = wo_alloc(4 * sizeof *p); double a = 0; for (int i = 0; i < 4; i++) { const CiPt c = q[(i + 1) & 3]; a += q[i].x * c.z - c.x * q[i].z; p[i] = q[i]; } (void)a; R.p = p; R.n = 4; const int n0 = g_cn.nbd; ci_poly_add(&g_cn.bd, &g_cn.nbd, &R, 1, id, 0, t0, g_cm.ntg - t0); return g_cn.nbd > n0; }
/* manchas altas de um quadro de 1 m: cada uma vira o retangulo que a cobre. m: 1 = alta, ainda livre */
typedef struct { CiPt q[4]; double h, area; } CiBlk;
static int ci_blobs(char *m, const float *h, int w, int d, double x0, double z0, double least, CiBlk *o, int cap) {
    int n = 0, *st = wo_alloc((size_t)w * d * sizeof *st); CiPt *p = wo_alloc((size_t)w * d * sizeof *p); double *v = wo_alloc((size_t)w * d * sizeof *v);
    for (int s = 0; s < w * d && n < cap; s++) {
        if (m[s] != 1) continue;
        int top = 0, np = 0; st[top++] = s; m[s] = 2;
        while (top) { const int c = st[--top], i = c % w, j = c / w; p[np] = (CiPt){x0 + i, z0 + j}; v[np++] = h[c]; static const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; for (int k = 0; k < 4; k++) { const int a = i + D[k][0], b = j + D[k][1]; if (a >= 0 && b >= 0 && a < w && b < d && m[b * w + a] == 1) { m[b * w + a] = 2; st[top++] = b * w + a; } } }
        if (np < least) continue;
        /* eixo pelo contorno: o menor retangulo entre 45 direcoes */
        double best = 1e18, bc = 1, bs = 0, br[4] = {0}; for (int k = 0; k < 45; k++) { const double c = cos(k * 2 * CI_RAD), e = sin(k * 2 * CI_RAD); double r[4] = {1e18, -1e18, 1e18, -1e18}; for (int i = 0; i < np; i++) { const double a = p[i].x * c + p[i].z * e, b = -p[i].x * e + p[i].z * c; r[0] = wo_min(r[0], a); r[1] = wo_max(r[1], a); r[2] = wo_min(r[2], b); r[3] = wo_max(r[3], b); } const double A = (r[1] - r[0] + 1) * (r[3] - r[2] + 1); if (A < best) { best = A; bc = c; bs = e; memcpy(br, r, sizeof br); } }
        if (np < 0.55 * best) { const double k = sqrt(np / (0.75 * best)), mx = (br[0] + br[1]) / 2, mz = (br[2] + br[3]) / 2; for (int i = 0; i < 4; i++) br[i] = (i < 2 ? mx : mz) + (br[i] - (i < 2 ? mx : mz)) * wo_min(1, k); }      /* mancha torta: retangulo da mesma area */
        qsort(v, (size_t)np, sizeof *v, ci_dcmp); CiBlk *B = &o[n++]; B->h = v[np * 8 / 10]; B->area = (br[1] - br[0] + 1) * (br[3] - br[2] + 1); static const int Q[4][2] = {{0, 2}, {1, 2}, {1, 3}, {0, 3}}; for (int i = 0; i < 4; i++) { const double a = br[Q[i][0]] + (Q[i][0] ? 0.5 : -0.5), b = br[Q[i][1]] + (Q[i][1] == 3 ? 0.5 : -0.5); B->q[i] = (CiPt){a * bc - b * bs, a * bs + b * bc}; }
    }
    wo_free(st); wo_free(p); wo_free(v); return n;
}
/* construcao sem altura no mapa: a medida do alto. Contorno largo com uma torre em cima: base baixa e a torre a parte */
static void ci_measure(void) {
    if (!g_csh.v) return;
    const int was = g_cn.nbd;
    for (int i = 0; i < was; i++) {
        CiPoly *q = &g_cn.bd[i]; if (ci_len(ci_tag(q->t0, q->nt, "height"), 0) > 1.5 || ci_len(ci_tag(q->t0, q->nt, "building:levels"), 0) >= 1 || ci_is(q->t0, q->nt, "building", "roof|carport|canopy")) continue;
        const int w = (int)(q->x1 - q->x0) + 2, d = (int)(q->z1 - q->z0) + 2; if ((double)w * d > 4e5) continue;
        float *h = wo_alloc((size_t)w * d * sizeof *h); char *m = wo_alloc((size_t)w * d + 1); double *v = wo_alloc((size_t)w * d * sizeof *v); int n = 0, in = 0;
        for (int c = 0; c < w * d; c++) { const double x = q->x0 + c % w, z = q->z0 + c / w; m[c] = 0; h[c] = 0; if (!ci_in(q, x, z)) continue; const double y = ci_hi(x, z); if (y < 0) continue; in++; h[c] = (float)y; if (y > 1.8) v[n++] = y; }
        if (in > 5 && n * 5 > in * 2) {
            qsort(v, (size_t)n, sizeof *v, ci_dcmp); double H = v[n * 7 / 10]; const double lo = v[n * 3 / 10], hi = v[n * 95 / 100], cut = (lo + hi) / 2; CiBlk B[6]; int nb = 0;
            if (q->area > 260 && hi > 13 && hi > 1.8 * lo) { for (int c = 0; c < w * d; c++) m[c] = h[c] > cut; nb = ci_blobs(m, h, w, d, q->x0, q->z0, 70, B, 6); double cov = 0; for (int k = 0; k < nb; k++) cov += B[k].area; if (cov > 0.8 * q->area) nb = 0; else if (nb) H = wo_max(3.2, lo); }
            const double base = H; ci_retag(q); ci_put_num("height", H); ci_put_tag("katana:sky", "1"); q->nt = g_cm.ntg - q->t0; g_csk.sky++;
            for (int k = 0; k < nb; k++) {      /* a torre cabe dentro do contorno */
                CiBlk *b = &B[k]; double cx = 0, cz = 0; for (int e = 0; e < 4; e++) { cx += b->q[e].x / 4; cz += b->q[e].z / 4; } int ok = 0; for (int t = 0; t < 12 && !ok; t++) { ok = 1; for (int e = 0; e < 4; e++) ok &= ci_in(&g_cn.bd[i], b->q[e].x, b->q[e].z); if (!ok) for (int e = 0; e < 4; e++) { b->q[e].x = cx + (b->q[e].x - cx) * 0.94; b->q[e].z = cz + (b->q[e].z - cz) * 0.94; } }
                if (!ok || b->h < base + 5) continue;
                const int t0 = g_cm.ntg; ci_put_tag("building", ci_is(g_cn.bd[i].t0, g_cn.bd[i].nt, "building", "office|commercial") ? "office" : "apartments"); ci_put_num("height", b->h); ci_put_num("min_height", base - 1.2); ci_put_tag("katana:sky", "1"); g_csk.towers += ci_add_quad(b->q, -2 * CI_FOOT - g_csk.towers, t0);
            }
        }
        wo_free(h); wo_free(m); wo_free(v);
    }
}
/* predio alto visto do alto e que nem o mapa nem os contornos tem. Chamado com os corredores das ruas prontos (city_lots.c) */
static int ci_lot_ok(const CiPt *q, int own, double front);
static void ci_blocks(void) {
    if (!g_csh.v) return;
    const int w = (int)g_cn.X, d = (int)g_cn.Z; float *h = wo_alloc((size_t)w * d * sizeof *h); char *m = wo_alloc((size_t)w * d + 1);
    for (int c = 0; c < w * d; c++) { const double y = ci_hi(c % w - g_cn.X / 2, c / w - g_cn.Z / 2); h[c] = (float)wo_max(0, y); m[c] = y > 11; }
    for (int i = 0; i < g_cn.nbd; i++) { const CiPoly *q = &g_cn.bd[i]; for (int z = (int)wo_max(0, q->z0 + g_cn.Z / 2 - 2); z < d && z < q->z1 + g_cn.Z / 2 + 2; z++) for (int x = (int)wo_max(0, q->x0 + g_cn.X / 2 - 2); x < w && x < q->x1 + g_cn.X / 2 + 2; x++) if (m[z * w + x] && ci_sdf(q, x - g_cn.X / 2, z - g_cn.Z / 2) < 1.5) m[z * w + x] = 0; }
    CiBlk *B = wo_alloc(600 * sizeof *B); const int n = ci_blobs(m, h, w, d, -g_cn.X / 2, -g_cn.Z / 2, 80, B, 600);
    for (int k = 0; k < n; k++) {
        CiBlk *b = &B[k]; double cx = 0, cz = 0; for (int e = 0; e < 4; e++) { cx += b->q[e].x / 4; cz += b->q[e].z / 4; } int ok = ci_lot_ok(b->q, -2, 0); for (int t = 0; t < 9 && !ok; t++) { for (int e = 0; e < 4; e++) { b->q[e].x = cx + (b->q[e].x - cx) * 0.93; b->q[e].z = cz + (b->q[e].z - cz) * 0.93; } ok = ci_lot_ok(b->q, -2, 0); }
        if (!ok || hypot(b->q[1].x - b->q[0].x, b->q[1].z - b->q[0].z) < 6 || hypot(b->q[2].x - b->q[1].x, b->q[2].z - b->q[1].z) < 6) continue;
        const int t0 = g_cm.ntg; ci_put_tag("building", "apartments"); ci_put_num("height", b->h); ci_put_tag("katana:sky", "1"); g_csk.blocks += ci_add_quad(b->q, -3 * CI_FOOT - g_csk.blocks, t0);
    }
    wo_free(B); wo_free(h); wo_free(m);
}
/* ---- idade ---- */
static int ci_year(int t0, int nt) {      /* ano de uma etiqueta; "C18" = seculo; 0 = nao diz */
    static const char *const K[] = {"start_date", "year_of_construction", "construction_date"}; for (int k = 0; k < 3; k++) { const char *s = ci_tag(t0, nt, K[k]); if (!s) continue; for (const char *p = s; *p; p++) { if ((*p == 'C' || *p == 'c') && isdigit((unsigned char)p[1])) return (atoi(p + 1) - 1) * 100 + 50; if (isdigit((unsigned char)*p)) { const int y = atoi(p); if (y > 500 && y < 2200) return y; while (isdigit((unsigned char)p[1])) p++; } } }
    return 0;
}
static int ci_heir(int t0, int nt) {      /* 1: a etiqueta diz antigo; -1: diz recente; 0: nao diz */
    const int y = ci_year(t0, nt); if (y) return y < 1930 ? 1 : y > 1945 ? -1 : 0;
    if (ci_is(t0, nt, "building:architecture", "modern|modernism|modernist|contemporary|brutalist|brutalism|international_style|postmodern")) return -1;
    if (ci_is(t0, nt, "building:architecture", "*") || ci_is(t0, nt, "heritage", "*")) return 1;
    return ci_is(t0, nt, "historic", "*") && !ci_is(t0, nt, "historic", "memorial|monument|artwork|tomb|grave|toilets|boundary_stone|milestone|plaque|no|aircraft|locomotive|vehicle|tank|cannon|district");
}
static void ci_age_put(double x, double z, double old, double now) { if (ci_inbox(x, z, 260)) *WO_PUSH(g_csa, g_ncsa) = (CiAge){x, z, old, now}; }
static void ci_ages(const char *js) {      /* junta os sinais; depois de ci_measure */
    g_csa = NULL; g_ncsa = 0; g_cp_new = 1; const int low = g_region->levels < 3;
    for (int i = 0; i < g_cn.nbd; i++) {
        const CiPoly *q = &g_cn.bd[i]; const int e = ci_heir(q->t0, q->nt); const double H = ci_len(ci_tag(q->t0, q->nt, "height"), 0), L = wo_max(ci_len(ci_tag(q->t0, q->nt, "building:levels"), 0), H / 3.1), x = (q->x0 + q->x1) / 2, z = (q->z0 + q->z1) / 2; const double now = L >= 8 ? 1 : L > 5.5 ? 0.6 : L > 3.6 && low ? 0.4 : 0;
        if (e > 0) ci_age_put(x, z, 2, 0); else if (e < 0) ci_age_put(x, z, 0, 2); else if (now > 0) ci_age_put(x, z, 0, now); else if (ci_is(q->t0, q->nt, "building", "office|commercial")) ci_age_put(x, z, 0, 0.3);
    }
    for (int i = 0; i < g_cm.nnd; i++) { const CiNode *n = &g_cm.nd[i]; if (!n->nt || ci_heir(n->t0, n->nt) <= 0) continue; double x, z; ci_to_m(n->lat, n->lon, &x, &z); ci_age_put(x, z, 1, 0); }
    for (int i = 0; i < g_cn.nst; i++) { const CiSt *s = &g_cn.st[i]; const CiWay *w = &g_cm.wy[s->way]; if (!ci_is(w->t0, w->nt, "surface", "sett|cobblestone|unhewn_cobblestone|pebblestone")) continue; for (int k = 0; k + 1 < s->nv; k++) { const CiV *a = ST_V(s, k), *b = ST_V(s, k + 1); ci_age_put((a->x + b->x) / 2, (a->z + b->z) / 2, 0.0075 * hypot(b->x - a->x, b->z - a->z), 0); } }
    const char *v = wo_key(js, "old"); if (v && *v == '[') for (v++; *v && *v != ']'; v++) if (*v == '[') { char *e; const double la = strtod(v + 1, &e), lo = *e == ',' ? strtod(e + 1, &e) : 999; v = strchr(e, ']'); if (!v || !(fabs(lo) <= 180)) { wo_next_step("use \"old\":[[-19.77,-43.85]]"); wo_fail("old: a list of [latitude, longitude] of historic places"); } double x, z; ci_to_m(la, lo, &x, &z); ci_age_put(x, z, 1.5, 0); }
}
/* parte de casas antigas e de atuais que se espera ali, 0 a 1 */
static void ci_age(double x, double z, double *old, double *now) {
    double o = 0, n = 0; for (int i = 0; i < g_ncsa; i++) { const double d = hypot(g_csa[i].x - x, g_csa[i].z - z); if (d < 150) { const double w = 1 - d / 150; o += w * g_csa[i].old; n += w * g_csa[i].now; } }
    *old = wo_min(g_region->old, 1.4 * o / (o + n + 2)); if (*old < 0.08) *old = 0;
    *now = wo_min(0.95, 1.2 * n / (o + n + 2));
}
