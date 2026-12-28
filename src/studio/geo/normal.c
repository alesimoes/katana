/* ---------- studio/geo/normal.c: normais por canto e tangentes ---------- */
static double geo_angle(GV3 a, GV3 b) { return atan2(gv_len(gv_cross(a, b)), gv_dot(a, b)); }
GEO_API void geo_normals(GeoMesh *m, double deg) {
    geo_attr(m, GEO_NR); int n = 3 * m->nt, *opp = geo_opposites(m), *u = GEO_NEW(int, n); GV3 *fn = GEO_NEW(GV3, m->nt), *s = GEO_NEW(GV3, n); double c = deg <= 0 || deg >= 180 ? -2 : cos(deg * GEO_PI / 180);
    for (int t = 0; t < m->nt; t++) fn[t] = gv_norm(geo_tn(m, t));
    for (int h = 0; h < n; h++) u[h] = h;
    for (int h = 0; h < n; h++) if (opp[h] > h) {
        int o = opp[h], g = m->grp[h / 3], q = m->grp[o / 3]; if (g >= 0 && q >= 0 ? g != q : gv_dot(fn[h / 3], fn[o / 3]) < c && gv_len(fn[h / 3]) > .5 && gv_len(fn[o / 3]) > .5) continue;
        uf_join(u, h, o / 3 * 3 + (o + 1) % 3); uf_join(u, h / 3 * 3 + (h + 1) % 3, o);
    }
    for (int h = 0; h < n; h++) { const int *v = m->t[h / 3]; int k = h % 3; GV3 p = m->p[v[k]]; int r = uf_find(u, h); s[r] = gv_mad(s[r], fn[h / 3], geo_angle(gv_sub(m->p[v[(k + 1) % 3]], p), gv_sub(m->p[v[(k + 2) % 3]], p))); }
    for (int h = 0; h < n; h++) { GV3 x = gv_norm(s[uf_find(u, h)]); if (gv_len(x) < .5) x = fn[h / 3]; if (gv_len(x) < .5) x = gv(0, 1, 0); m->nr[h][0] = (float)x.x; m->nr[h][1] = (float)x.y; m->nr[h][2] = (float)x.z; }
    free(opp); free(u); free(fn); free(s);
}
/* soma por canto, junta quem tem a mesma posicao, normal, UV e lado; ortogonaliza no fim */
GEO_API int geo_tangents(GeoMesh *m) {
    if (!m->uv || !m->nr) return geo_fail("tangents need UV and normals");
    geo_attr(m, GEO_TG); int n = 3 * m->nt, nw; GV3 *s = GEO_NEW(GV3, n); int *id = GEO_NEW(int, n), *next = GEO_NEW(int, n); int8_t *sg = GEO_NEW(int8_t, m->nt); GeoMap g; gm_init(&g, (size_t)n);
    for (int h = 0; h < n; h++) {
        int t = h / 3, k = h % 3; const int *v = m->t[t]; GV3 e1 = gv_sub(m->p[v[1]], m->p[v[0]]), e2 = gv_sub(m->p[v[2]], m->p[v[0]]);
        double x1 = (double)m->uv[3 * t + 1][0] - m->uv[3 * t][0], x2 = (double)m->uv[3 * t + 2][0] - m->uv[3 * t][0], y1 = (double)m->uv[3 * t + 1][1] - m->uv[3 * t][1], y2 = (double)m->uv[3 * t + 2][1] - m->uv[3 * t][1], det = x1 * y2 - x2 * y1;
        sg[t] = det < 0 ? -1 : 1; GV3 T = gv_mul(gv_sub(gv_mul(e1, y2), gv_mul(e2, y1)), sg[t]), N = gv(m->nr[h][0], m->nr[h][1], m->nr[h][2]); T = gv_norm(gv_mad(T, N, -gv_dot(T, N)));
        int *q = gm_put(&g, geo_cell(v[k], (int64_t)llround(m->uv[h][0] * 65536.0) * 2 + (sg[t] > 0), llround(m->uv[h][1] * 65536.0)), &nw), r = -1;
        for (int j = *q; j >= 0; j = next[j]) if (m->t[j / 3][j % 3] == v[k] && sg[j / 3] == sg[t] && !memcmp(m->nr[j], m->nr[h], 12) && fabs(m->uv[j][0] - m->uv[h][0]) < 1e-4 && fabs(m->uv[j][1] - m->uv[h][1]) < 1e-4) { r = j; break; }
        if (r < 0) { r = h; next[h] = *q; *q = h; }
        id[h] = r; GV3 p = m->p[v[k]]; s[r] = gv_mad(s[r], T, geo_angle(gv_sub(m->p[v[(k + 1) % 3]], p), gv_sub(m->p[v[(k + 2) % 3]], p)));
    }
    for (int h = 0; h < n; h++) {
        GV3 N = gv(m->nr[h][0], m->nr[h][1], m->nr[h][2]), T = s[id[h]]; T = gv_norm(gv_mad(T, N, -gv_dot(T, N))); if (gv_len(T) < .5) T = gv_perp(N);
        m->tg[h][0] = (float)T.x; m->tg[h][1] = (float)T.y; m->tg[h][2] = (float)T.z; m->tg[h][3] = (float)-sg[h / 3];      /* v cresce para baixo: o bitangente do glTF aponta para cima da imagem */
    }
    free(s); free(id); free(next); free(sg); gm_free(&g); return 1;
}
