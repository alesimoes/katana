/* ---------- body/city_foot.c: contornos de um segundo arquivo e cores tiradas de fotos ----------
 * "footprints": um poligono por linha (GeoJSON), como nos conjuntos abertos de telhados vistos do alto. Entra so onde o mapa nao desenhou nada.
 * "palette": cores de fachada do lugar. "tints": [lat, lon, "#rrggbb", rumo] de uma foto: a construcao na frente da camera ganha a cor. */
#define CI_FOOT (1ll << 40)      /* numero do contorno: -CI_FOOT - linha; os supostos ficam entre -CI_FOOT e 0 */
typedef struct { double x, z; uint32_t c; } CiTint;
static struct { uint32_t pal[256]; int np, nt, feet; CiTint *t; char path[1200]; } g_cf2;
static const char *ci_foot_path(void) { return g_cf2.path[0] ? g_cf2.path : NULL; }
static int ci_hexs(const char *p, uint32_t *c) { char *e; if (p[0] != '"' || p[1] != '#') return 0; *c = (uint32_t)strtoul(p + 2, &e, 16); return e == p + 8; }
static void ci_colors(const char *js) {
    g_cf2.np = g_cf2.nt = 0; g_cf2.t = NULL; const char *v = wo_key(js, "palette");
    if (v && *v == '[') for (v++; *v && *v != ']' && g_cf2.np < 256; v++) if (*v == '"') { if (!ci_hexs(v, &g_cf2.pal[g_cf2.np++])) { wo_next_step("use \"palette\":[\"#e3b271\",\"#f4f1e8\"]"); wo_fail("palette: a list of colours \"#rrggbb\""); } v += 8; }
    v = wo_key(js, "tints");
    if (v && *v == '[') for (v++; *v && *v != ']'; v++) if (*v == '[') {
        char *e; const double la = strtod(v + 1, &e); double lo = 0, hd = -1; uint32_t c = 0; int ok = *e == ','; if (ok) lo = strtod(e + 1, &e); ok &= *e == ',' && ci_hexs(e + 1, &c); if (ok && e[10] == ',') hd = strtod(e + 11, &e); v = ok ? strchr(e, ']') : NULL;
        if (!v) { wo_next_step("use \"tints\":[[-19.77,-43.85,\"#e3b271\"]]"); wo_fail("tints: a list of [latitude, longitude, \"#rrggbb\"]"); }
        double x, z; ci_to_m(la, lo, &x, &z); if (hd >= 0) { x += 11 * sin(hd * CI_RAD); z -= 11 * cos(hd * CI_RAD); } if (ci_inbox(x, z, 30)) *WO_PUSH(g_cf2.t, g_cf2.nt) = (CiTint){x, z, c};
    }
}
static int ci_photo_color(const CiPoly *q, double cx, double cz, WoRng *r, double c[3]) {
    int b = -1; double d = 12; for (int i = 0; i < g_cf2.nt; i++) { const CiTint *t = &g_cf2.t[i]; if (hypot(t->x - cx, t->z - cz) > 60) continue; const double e = wo_max(0, ci_sdf(q, t->x, t->z)); if (e < d) { d = e; b = i; } }
    if (b >= 0) { ci_hex(g_cf2.t[b].c, c); return 1; }
    if (g_cf2.np < 5 || !wo_chance(r, 0.6)) return 0;
    ci_hex(g_cf2.pal[wo_i(r, 0, g_cf2.np - 1)], c); return 1;
}
static void ci_feet(const char *path) {
    size_t n; char *s = (char *)ci_slurp(path, "footprints", &n); s = wo_grow(s, n, n + 1); s[n] = 0; const int was = g_cn.nbd; int line = 0;
    for (char *l = s; l && *l; line++) {
        char *e = strchr(l, '\n'); if (e) *e = 0; const char *g = strstr(l, "\"coordinates\""); CiPt *p = NULL; int np = 0; if (g) g = strchr(g, '[');
        while (g && *g) {      /* so o anel de fora */
            while (*g == '[' || *g == ' ' || *g == ',') g++;
            if (*g == ']') break;
            char *q; const double lo = strtod(g, &q); if (q == g || *q != ',') break; const double la = strtod(q + 1, &q); double x, z; ci_to_m(la, lo, &x, &z); *WO_PUSH(p, np) = (CiPt){x, z}; g = strchr(q, ']'); if (g) g++;
        }
        l = e ? e + 1 : NULL; if (np > 1 && hypot(p[0].x - p[np - 1].x, p[0].z - p[np - 1].z) < 0.05) np--;
        double cx = 0, cz = 0, ar = 0; for (int i = 0; i < np; i++) { cx += p[i].x / np; cz += p[i].z / np; const CiPt b = p[(i + 1) % np]; ar += (p[i].x * b.z - b.x * p[i].z) / 2; } ar = fabs(ar);
        if (np < 3 || np > 400 || ar < 9 || !ci_inbox(cx, cz, 0)) { wo_free(p); continue; }
        int hit = 0; double x0 = 1e18, x1 = -1e18, z0 = 1e18, z1 = -1e18; for (int i = 0; i < np; i++) { x0 = wo_min(x0, p[i].x); x1 = wo_max(x1, p[i].x); z0 = wo_min(z0, p[i].z); z1 = wo_max(z1, p[i].z); hit |= !ci_inbox(p[i].x, p[i].z, -0.4); }
        for (int i = 0; i < was && !hit; i++) { const CiPoly *P = &g_cn.bd[i]; if (P->x0 > x1 || P->x1 < x0 || P->z0 > z1 || P->z1 < z0) continue; hit = ci_in(P, cx, cz) || ci_in_ring(p, np, (P->x0 + P->x1) / 2, (P->z0 + P->z1) / 2); for (int k = 0; k < np && !hit; k++) hit = ci_in(P, p[k].x, p[k].z); }
        for (int i = 0; i < g_cn.nst && !hit; i++) { const CiSt *t = &g_cn.st[i]; if (t->bridge) continue; for (int k = 0; k + 1 < t->nv; k++) { const CiPt a = {ST_V(t, k)->x, ST_V(t, k)->z}, b = {ST_V(t, k + 1)->x, ST_V(t, k + 1)->z}; double u, v; if (wo_max(a.x, b.x) < x0 || wo_min(a.x, b.x) > x1 || wo_max(a.z, b.z) < z0 || wo_min(a.z, b.z) > z1) continue; for (int j = 0; j < np && !hit; j++) hit = ci_cross(p[j], p[(j + 1) % np], a, b, &u, &v); hit |= ci_in_ring(p, np, a.x, a.z); } }      /* telhado em cima da rua: contorno errado */
        if (!hit) { const int t0 = g_cm.ntg; ci_put_tag("building", ar < 24 ? "shed" : "yes"); CiRing R = {0}; R.p = p; R.n = np; const int n0 = g_cn.nbd; ci_poly_add(&g_cn.bd, &g_cn.nbd, &R, 1, -CI_FOOT - line, 0, t0, g_cm.ntg - t0); g_cf2.feet += g_cn.nbd > n0; }
        wo_free(p);
    }
    wo_free(s);
}
