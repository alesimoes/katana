/* ---------- studio/city/heights.c: altura das construcoes medida do alto, so do pedaco pedido (docs/studio/city.md) ----------
 * Conjunto aberto Open Buildings 2.5D (altura e presenca de construcao, 0,5 m por pixel; America Latina, Africa, sul e sudeste da Asia). Um ladrilho
 * passa de 1 GB: a ferramenta le o cabecalho e depois so os blocos da copia reduzida de 1 m que tocam o lugar, por intervalo de bytes, e grava um
 * GeoTIFF pequeno (0 = sem construcao, -1 = sem dado). */
#define CF_OB "https://storage.googleapis.com/open-buildings-temporal-data/v1/"
#define CF_OB_YEAR "2023_06_30"
#define CF_CREDIT_OB "Google Open Buildings 2.5D Temporal Dataset, CC BY 4.0 (sites.research.google/gr/open-buildings/temporal)"
static int ch_tif(const char *path, const float *v, int w, int h, double x0, double y0, int epsg) {      /* float32 sem compressao, UTM, 1 m */
    enum { NT = 14 }; uint8_t H[8 + 2 + NT * 12 + 4 + 24 + 48 + 32]; memset(H, 0, sizeof H); const uint32_t dbl = 8 + 2 + NT * 12 + 4, tie = dbl + 24, geo = tie + 48, dat = geo + 32; memcpy(H, "II*\0\10\0\0\0", 8); H[8] = NT;
    const uint32_t T[NT][4] = {{256, 4, 1, (uint32_t)w}, {257, 4, 1, (uint32_t)h}, {258, 3, 1, 32}, {259, 3, 1, 1}, {262, 3, 1, 1}, {273, 4, 1, dat}, {277, 3, 1, 1}, {278, 4, 1, (uint32_t)h}, {279, 4, 1, (uint32_t)w * (uint32_t)h * 4}, {284, 3, 1, 1}, {339, 3, 1, 3}, {33550, 12, 3, dbl}, {33922, 12, 6, tie}, {34735, 3, 16, geo}};
    for (int i = 0; i < NT; i++) { uint8_t *p = H + 10 + i * 12; const uint16_t a = (uint16_t)T[i][0], t = (uint16_t)T[i][1]; memcpy(p, &a, 2); memcpy(p + 2, &t, 2); memcpy(p + 4, &T[i][2], 4); memcpy(p + 8, &T[i][3], 4); }
    const double sc[3] = {1, 1, 0}, tp[6] = {0, 0, 0, x0, y0, 0}; memcpy(H + dbl, sc, 24); memcpy(H + tie, tp, 48); const uint16_t g[16] = {1, 1, 0, 3, 1024, 0, 1, 1, 1025, 0, 1, 1, 3072, 0, 1, (uint16_t)epsg}; memcpy(H + geo, g, 32);
    StB o = {0}; sb_add(&o, (const char *)H, sizeof H); sb_add(&o, (const char *)v, (size_t)w * h * 4); const int ok = stu_save(path, o.p, o.n); free(o.p); return ok;
}
static int ch_range(const char *url, const char *tmp, size_t from, size_t n, uint8_t **b, size_t *got) { char r[60]; snprintf(r, sizeof r, "%zu-%zu", from, from + n - 1); g_cf_range = r; const int rc = cf_get(url, tmp, 120, NULL, NULL); g_cf_range = NULL; if (rc) return rc; *b = (uint8_t *)stu_slurp(tmp, got); remove(tmp); return *b && *got && *got <= n ? 0 : -1; }
/* um ladrilho: escreve em v o que ele tem do quadro. 0 = ok */
static int ch_tile(const char *url, const char *tmp, double tx, double ty, double tw, float *v, int w, int h, double x0, double y0) {
    uint8_t *hd = NULL; size_t hn = 0; if (ch_range(url, tmp, 0, 262144, &hd, &hn)) return -1;
    const CiTf t = {hd, hn, hd[0] == 'I'}; size_t ifd = ci_t32(&t, 4); int bad = ci_t16(&t, 2) != 42; double W = 0; CiTg of = {0, 0, 0}, cn = of; int tl = 0;
    for (int k = 0; k < 20 && !bad && ifd; k++) { W = ci_tval(&t, ci_ttag(&t, ifd, 256), 0, 0); if (W > 0 && tw / W > 0.9 && tw / W < 1.9) { tl = (int)ci_tval(&t, ci_ttag(&t, ifd, 322), 0, 0); of = ci_ttag(&t, ifd, 324); cn = ci_ttag(&t, ifd, 325); bad = ci_tval(&t, ci_ttag(&t, ifd, 258), 0, 0) != 32 || ci_tval(&t, ci_ttag(&t, ifd, 259), 0, 0) != 8 || ci_tval(&t, ci_ttag(&t, ifd, 284), 0, 0) != 2 || ci_tval(&t, ci_ttag(&t, ifd, 317), 0, 0) != 3 || ci_tval(&t, ci_ttag(&t, ifd, 323), 0, 0) != tl || tl < 16 || tl > 4096; break; } ifd = ci_t32(&t, ifd + 2 + (size_t)ci_t16(&t, ifd) * 12); }
    if (!tl || !of.n || !cn.n || tw / W > 2.1) bad = 1;
    if (!bad) {
        const double px = tw / W; const int nx = ((int)W + tl - 1) / tl; const size_t row = (size_t)tl * 4, full = row * tl; uint8_t *raw[2];
        for (int bj = (int)fmax(0, (ty - y0) / px / tl); !bad && bj < nx && ty - bj * px * tl > y0 - h; bj++) for (int bi = (int)fmax(0, (x0 - tx) / px / tl); !bad && bi < nx && tx + bi * px * tl < x0 + w; bi++) {
            raw[0] = raw[1] = NULL; for (int c = 1; c < 3 && !bad; c++) { const uint32_t k = (uint32_t)(c * nx * nx + bj * nx + bi); const size_t o = (size_t)ci_tval(&t, of, k, 0), n = (size_t)ci_tval(&t, cn, k, 0); if (!o || !n || n > full * 2) break; uint8_t *z = NULL; size_t zn = 0, m = 0; if (ch_range(url, tmp, o, n, &z, &zn)) { bad = 1; break; } raw[c - 1] = inflate_dyn(z, zn, 1, full + 64, 1, &m); free(z); if (raw[c - 1] && m < full) { free(raw[c - 1]); raw[c - 1] = NULL; } }
            if (raw[0] && raw[1]) for (int j = 0; j < tl; j++) {
                for (int c = 0; c < 2; c++) { uint8_t *p = raw[c] + row * j; for (size_t i = 1; i < row; i++) p[i] = (uint8_t)(p[i] + p[i - 1]); }
                const int y = (int)floor(y0 - (ty - (bj * (double)tl + j + 0.5) * px)); if (y < 0 || y >= h) continue;
                for (int i = 0; i < tl; i++) { const int x = (int)floor(tx + (bi * (double)tl + i + 0.5) * px - x0); if (x < 0 || x >= w) continue; float f[2]; for (int c = 0; c < 2; c++) { const uint8_t *p = raw[c] + row * j; const uint32_t u = (uint32_t)p[i] << 24 | (uint32_t)p[tl + i] << 16 | (uint32_t)p[2 * tl + i] << 8 | p[3 * tl + i]; memcpy(&f[c], &u, 4); } if (!(f[0] > -90 && f[0] < 900 && f[1] > -90)) continue; float *d = &v[(size_t)y * w + x]; const float q = f[1] >= 0.34f ? f[0] : 0; if (q > *d) *d = q; }
            }
            free(raw[0]); free(raw[1]);
        }
    }
    free(hd); return bad ? -1 : 0;
}
static void cf_heights(const double *b, const char *cache, CfFiles *f) {      /* falta de dado nao e erro: a altura sai das regras */
    const double lo = (b[1] + b[3]) / 2; const int zone = (int)floor((lo + 180) / 6) + 1, south = b[0] + b[2] < 0, epsg = (south ? 32700 : 32600) + zone; double x0 = 1e18, x1 = -1e18, y0 = 1e18, y1 = -1e18; for (int i = 0; i < 4; i++) { double e, n; ci_tm(b[i & 1 ? 2 : 0], b[i & 2 ? 3 : 1] - (zone * 6 - 183), &e, &n); e = 5e5 + 0.9996 * e; n = 0.9996 * n + (south ? 1e7 : 0); x0 = fmin(x0, e); x1 = fmax(x1, e); y0 = fmin(y0, n); y1 = fmax(y1, n); }
    x0 = floor(x0); y1 = ceil(y1); const int w = (int)(x1 - x0) + 1, h = (int)(y1 - y0) + 1; char key[120], p[1400], u[900], keep[400]; snprintf(key, sizeof key, "%d %.0f %.0f %d %d", epsg, x0, y1, w, h); snprintf(f->heights, sizeof f->heights, "%s/heights-%016llx.tif", cache, (unsigned long long)stu_hash(key, strlen(key))); snprintf(keep, sizeof keep, "%s", g_cf_err);
    if (!cf_have(f->heights)) {
        snprintf(p, sizeof p, "%s/heights-index-%d.json", cache, epsg); snprintf(u, sizeof u, "https://storage.googleapis.com/storage/v1/b/open-buildings-temporal-data/o?matchGlob=v1/manifests/*_EPSG_%d_" CF_OB_YEAR ".json&fields=items(name)", epsg); StJ *ix = cf_ask(u, p, 60, NULL, "heights"); int bad = !ix, hit = 0; float *v = malloc((size_t)w * h * sizeof *v); for (size_t i = 0; i < (size_t)w * h; i++) v[i] = -1;
        for (const StJ *it = sj_get(ix, "items") ? sj_get(ix, "items")->kid : NULL; it && !bad; it = it->next) {
            const char *nm = sj_s(it, "name", ""); if (strncmp(nm, "v1/manifests/", 13) || strstr(nm, "..") || strlen(nm) > 120) continue; snprintf(p, sizeof p, "%s/heights-%s", cache, nm + 13); snprintf(u, sizeof u, CF_OB "%s", nm + 3); StJ *mf = cf_ask(u, p, 180, NULL, "heights"); if (!mf) { bad = 1; break; } const char *pre = sj_s(mf, "uriPrefix", "");
            if (!strncmp(pre, "gs://open-buildings-temporal-data/v1/", 37)) for (const StJ *s = sj_get(sj_at(sj_get(mf, "tilesets"), 0), "sources") ? sj_get(sj_at(sj_get(mf, "tilesets"), 0), "sources")->kid : NULL; s && !bad; s = s->next) {
                const StJ *a = sj_get(s, "affineTransform"), *uri = sj_at(sj_get(s, "uris"), 0), *dm = sj_get(s, "dimensions"); const double sc = sj_d(a, "scaleX", 0), tx = sj_d(a, "translateX", 0), ty = sj_d(a, "translateY", 0), tw = sc * sj_d(dm, "width", 0), th = sc * sj_d(dm, "height", 0); if (!(tw > 0) || !uri || uri->t != SJ_STR || tx > x1 || tx + tw < x0 || ty < y0 || ty - th > y1) continue;
                snprintf(u, sizeof u, CF_OB "%s%s", pre + 37, uri->s); snprintf(p, sizeof p, "%s.part-tile", f->heights); if (ch_tile(u, p, tx, ty, tw, v, w, h, x0, y1)) bad = 1; else hit++;
            }
            sj_free(mf);
        }
        sj_free(ix); if (!bad) { if (hit) bad = !ch_tif(f->heights, v, w, h, x0, y1, epsg); else { free(v); f->heights[0] = 0; snprintf(f->noheights, sizeof f->noheights, "not published for this region"); snprintf(g_cf_err, sizeof g_cf_err, "%s", keep); return; } }
        free(v); if (bad) { remove(f->heights); f->heights[0] = 0; snprintf(f->noheights, sizeof f->noheights, "could not be read"); snprintf(g_cf_err, sizeof g_cf_err, "%s", keep); return; }
    }
    sb_f(&f->credits, "Building heights: %s\n", CF_CREDIT_OB);
}
