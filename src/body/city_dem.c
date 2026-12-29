/* ---------- body/city_dem.c: de latitude e longitude para metros, e o relevo ----------
 * Projecao: Mercator transversa no elipsoide WGS 84 com o centro da cena na origem (serie de Krueger, C. F. F. Karney, 2011): distancias
 * certas a menos de 1 mm nos poucos km de uma cena. Relevo: .hgt do SRTM e GeoTIFF (Copernicus DEM, SRTM, cartas em UTM). */
static struct { double lat0, lon0, n0, k; } g_cp;      /* origem da cena; k: metros por radiano perto dela */
#define CI_RAD 0.017453292519943295
static void ci_tm(double lat, double dlon, double *E, double *N) {      /* graus; escala 1 no meridiano central */
    static const double f = 1 / 298.257223563, a = 6378137.0; const double n = f / (2 - f), n2 = n * n, n3 = n2 * n, A = a / (1 + n) * (1 + n2 / 4 + n2 * n2 / 64), q = 2 * sqrt(n) / (1 + n);
    const double al[3] = {n / 2 - 2 * n2 / 3 + 5 * n3 / 16, 13 * n2 / 48 - 3 * n3 / 5, 61 * n3 / 240}, s = sin(lat * CI_RAD), t = sinh(atanh(s) - q * atanh(q * s)), l = dlon * CI_RAD, x = atan2(t, cos(l)), y = atanh(sin(l) / sqrt(1 + t * t));
    double e = y, m = x; for (int j = 1; j <= 3; j++) { e += al[j - 1] * cos(2 * j * x) * sinh(2 * j * y); m += al[j - 1] * sin(2 * j * x) * cosh(2 * j * y); }
    *E = A * e; *N = A * m;
}
static void ci_proj_begin(double lat, double lon) { double e; g_cp.lat0 = lat; g_cp.lon0 = lon; ci_tm(lat, 0, &e, &g_cp.n0); g_cp.k = 6371000; }
static void ci_to_m(double lat, double lon, double *x, double *z) { double e, n; ci_tm(lat, lon - g_cp.lon0, &e, &n); *x = e; *z = g_cp.n0 - n; }
static void ci_to_ll(double x, double z, double *lat, double *lon) {      /* a volta, por aproximacoes seguidas */
    const double c = cos(g_cp.lat0 * CI_RAD); double la = g_cp.lat0 - z / g_cp.k / CI_RAD, lo = g_cp.lon0 + x / (g_cp.k * c) / CI_RAD;
    for (int i = 0; i < 4; i++) { double a, b; ci_to_m(la, lo, &a, &b); la -= (z - b) / g_cp.k / CI_RAD; lo += (x - a) / (g_cp.k * c) / CI_RAD; }
    *lat = la; *lon = lo;
}

/* janela do relevo: o pixel (i, j) tem o centro em (x0 + i dx, y0 - j dy), em graus ou em metros UTM. Falta de dado: CI_NONE */
#define CI_NONE -1e9
typedef struct { double x0, y0, dx, dy; int w, h, zone, south, W, H; float *v; const char *credit; } CiDem;      /* zone 0: graus; w h: o que foi guardado; W H: o arquivo */
static CiDem g_cd[16]; static int g_ncd;
static void ci_dem_at(const CiDem *d, double lat, double lon, double *u, double *v) {      /* posicao em pixels */
    double x = lon, y = lat;
    if (d->zone) { ci_tm(lat, lon - (d->zone * 6 - 183), &x, &y); x = 500000 + 0.9996 * x; y = 0.9996 * y + (d->south ? 1e7 : 0); }
    *u = (x - d->x0) / d->dx; *v = (d->y0 - y) / d->dy;
}
/* pixels do arquivo que a cena usa; 0 se nao ha nenhum. box: sul, oeste, norte, leste */
static int ci_dem_window(CiDem *d, const double *box, int r[4]) {
    double lo[2] = {1e18, 1e18}, hi[2] = {-1e18, -1e18}; for (int i = 0; i < 4; i++) { double u, v; ci_dem_at(d, box[i & 1 ? 2 : 0], box[i & 2 ? 3 : 1], &u, &v); lo[0] = wo_min(lo[0], u); hi[0] = wo_max(hi[0], u); lo[1] = wo_min(lo[1], v); hi[1] = wo_max(hi[1], v); }
    if (hi[0] < 0 || hi[1] < 0 || lo[0] > d->W - 1 || lo[1] > d->H - 1 || !(hi[0] - lo[0] < 1e7)) return 0;
    r[0] = (int)wo_max(0, floor(lo[0]) - 4); r[1] = (int)wo_min(d->W - 1, ceil(hi[0]) + 4); r[2] = (int)wo_max(0, floor(lo[1]) - 4); r[3] = (int)wo_min(d->H - 1, ceil(hi[1]) + 4);
    d->w = r[1] - r[0] + 1; d->h = r[3] - r[2] + 1; if ((double)d->w * d->h > 6e7) { wo_next_step("ask for a smaller \"size\""); wo_fail("relief: the scene covers too many points of the elevation file"); }
    d->v = wo_alloc((size_t)d->w * d->h * 4); for (size_t i = 0; i < (size_t)d->w * d->h; i++) d->v[i] = (float)CI_NONE;
    d->x0 += r[0] * d->dx; d->y0 -= r[2] * d->dy; return 1;
}
static void ci_hgt(const char *path, const uint8_t *b, size_t n, const double *box) {      /* N12W046.hgt: inteiros de 16 bits, do norte para o sul */
    const char *s = strrchr(path, '/'); s = s ? s + 1 : path; int la, lo; char ns, ew;
    if (sscanf(s, "%c%2d%c%3d", &ns, &la, &ew, &lo) != 4 || !strchr("NSns", ns) || !strchr("EWew", ew)) { wo_next_step("keep the original name, like S24W047.hgt"); wo_fail("relief: the place of an .hgt file is in its name, and \"%.60s\" does not say it", s); }
    const int W = n == 1201 * 1201 * 2 ? 1201 : n == 3601 * 3601 * 2 ? 3601 : 0; if (!W) { wo_next_step("unpack the .hgt.zip or .gz first"); wo_fail("relief: %.80s has %zu bytes, not the 1201 or 3601 points a side of an .hgt", s, n); }
    if (ns == 'S' || ns == 's') la = -la;
    if (ew == 'W' || ew == 'w') lo = -lo;
    CiDem d = {.x0 = lo, .y0 = la + 1, .dx = 1.0 / (W - 1), .dy = 1.0 / (W - 1), .W = W, .H = W, .credit = "Elevation: SRTM, NASA / USGS"}; int r[4]; if (!ci_dem_window(&d, box, r)) return;
    for (int j = r[2]; j <= r[3]; j++) for (int i = r[0]; i <= r[1]; i++) { const uint8_t *p = b + ((size_t)j * W + i) * 2; const int v = (int16_t)(p[0] << 8 | p[1]); if (v > -1000 && v < 9000) d.v[(size_t)(j - r[2]) * d.w + (i - r[0])] = (float)v; }
    g_cd[g_ncd++] = d;
}
/* ---- TIFF ---- */
typedef struct { const uint8_t *b; size_t n; int le; } CiTf;
static uint32_t ci_t16(const CiTf *t, size_t o) { if (o + 2 > t->n) return 0; const uint8_t *p = t->b + o; return t->le ? (uint32_t)p[1] << 8 | p[0] : (uint32_t)p[0] << 8 | p[1]; }
static uint32_t ci_t32(const CiTf *t, size_t o) { return t->le ? ci_t16(t, o) | ci_t16(t, o + 2) << 16 : ci_t16(t, o) << 16 | ci_t16(t, o + 2); }
static double ci_tdb(const CiTf *t, size_t o) { uint8_t q[8]; if (o + 8 > t->n) return 0; for (int i = 0; i < 8; i++) q[t->le ? i : 7 - i] = t->b[o + (size_t)i]; double v; memcpy(&v, q, 8); return v; }
typedef struct { int type; uint32_t n; size_t at; } CiTg;
static CiTg ci_ttag(const CiTf *t, size_t ifd, int id) {
    static const int sz[13] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8}; const uint32_t k = ci_t16(t, ifd);
    for (uint32_t i = 0; i < k; i++) { const size_t o = ifd + 2 + (size_t)i * 12; if ((int)ci_t16(t, o) != id) continue; CiTg g = {(int)ci_t16(t, o + 2), ci_t32(t, o + 4), o + 8}; if (g.type < 1 || g.type > 12) break; const uint64_t z = (uint64_t)g.n * (uint64_t)sz[g.type]; if (z > 4) g.at = ci_t32(t, o + 8); if (g.at + z > t->n) break; return g; }
    return (CiTg){0, 0, 0};
}
static double ci_tval(const CiTf *t, CiTg g, uint32_t i, double def) { if (i >= g.n) return def; switch (g.type) { case 1: return t->b[g.at + i]; case 3: return ci_t16(t, g.at + (size_t)i * 2); case 4: return ci_t32(t, g.at + (size_t)i * 4); case 12: return ci_tdb(t, g.at + (size_t)i * 8); default: return def; } }
static size_t ci_lzw(const uint8_t *p, size_t n, uint8_t *o, size_t cap) {      /* LZW do TIFF: codigos de 9 a 12 bits, do bit mais alto */
    static uint16_t pre[4096]; static uint8_t suf[4096], st[4096]; size_t w = 0, i = 0; uint32_t acc = 0; int nb = 0, bits = 9, next = 258, old = -1; uint8_t first = 0;
    for (;;) {
        while (nb < bits) { if (i >= n) return w; acc = acc << 8 | p[i++]; nb += 8; }
        const int c = (int)(acc >> (nb - bits) & ((1u << bits) - 1)); nb -= bits;
        if (c == 257) return w;
        if (c == 256) { bits = 9; next = 258; old = -1; continue; }
        int k = 0, x = c; if (x >= next) { if (old < 0 || x > next) return w; st[k++] = first; x = old; }
        while (x > 257 && k < 4095) { st[k++] = suf[x]; x = pre[x]; }
        first = (uint8_t)x; st[k++] = first; while (k && w < cap) o[w++] = st[--k];
        if (old >= 0 && next < 4096) { pre[next] = (uint16_t)old; suf[next++] = first; }
        old = c; bits = next >= 2047 ? 12 : next >= 1023 ? 11 : next >= 511 ? 10 : 9;
    }
}
static void ci_tiff(const char *path, const uint8_t *b, size_t n, const double *box) {
    CiTf t = {b, n, b[0] == 'I'}; const char *nm = strrchr(path, '/'); nm = nm ? nm + 1 : path;
    if (ci_t16(&t, 2) == 43) { wo_next_step("write it again: gdal_translate -co BIGTIFF=NO in.tif out.tif"); wo_fail("relief: %.80s is a BigTIFF, which is not read", nm); }
    const size_t ifd = ci_t32(&t, 4); if (ci_t16(&t, 2) != 42 || ifd + 2 > n) wo_fail("relief: %.80s is not a TIFF file", nm);
#define TG(id) ci_ttag(&t, ifd, id)
#define TV(id, def) ci_tval(&t, TG(id), 0, def)
    CiDem d = {0}; d.W = (int)TV(256, 0); d.H = (int)TV(257, 0); const int bits = (int)TV(258, 1), comp = (int)TV(259, 1), spp = (int)TV(277, 1), pred = (int)TV(317, 1), fmt = (int)TV(339, 1), tiled = TG(322).n > 0;
    if (d.W < 2 || d.H < 2 || d.W > 200000 || d.H > 200000 || spp != 1 || !((bits == 16 && fmt <= 2) || (bits == 32 && fmt <= 3) || (bits == 64 && fmt == 3))) { wo_next_step("write it again: gdal_translate -ot Float32 -b 1 in.tif out.tif"); wo_fail("relief: %.80s is not one band of elevations (16 or 32 bits)", nm); }
    if (comp != 1 && comp != 5 && comp != 8 && comp != 32946) { wo_next_step("write it again: gdal_translate -co COMPRESS=DEFLATE in.tif out.tif"); wo_fail("relief: %.80s uses compression %d; plain, LZW and deflate are read", nm, comp); }
    const CiTg ps = TG(33550), tp = TG(33922), gk = TG(34735), nd = TG(42113);
    if (ps.n < 2 || tp.n < 6 || gk.n < 4) { wo_next_step("use a GeoTIFF, like the ones of Copernicus DEM"); wo_fail("relief: %.80s does not say where on Earth it is", nm); }
    int model = 2, point = 0, epsg = 0; const int nk = (int)ci_tval(&t, gk, 3, 0); for (int i = 1; i <= nk; i++) { const int id = (int)ci_tval(&t, gk, (uint32_t)i * 4, 0), at = (int)ci_tval(&t, gk, (uint32_t)i * 4 + 1, 1), v = (int)ci_tval(&t, gk, (uint32_t)i * 4 + 3, 0); if (at) continue; if (id == 1024) model = v; else if (id == 1025) point = v == 2; else if (id == 3072) epsg = v; }
    if (model == 1) {
        if (epsg > 32600 && epsg <= 32660) d.zone = epsg - 32600; else if (epsg > 32700 && epsg <= 32760) { d.zone = epsg - 32700; d.south = 1; } else if (epsg >= 31965 && epsg <= 31976) d.zone = epsg - 31954; else if (epsg >= 31977 && epsg <= 31985) { d.zone = epsg - 31960; d.south = 1; }
        else { wo_next_step("reproject it: gdalwarp -t_srs EPSG:4326 in.tif out.tif"); wo_fail("relief: %.80s uses the projection EPSG:%d; degrees, WGS 84 UTM and SIRGAS 2000 UTM are read", nm, epsg); }
    }
    d.dx = ci_tval(&t, ps, 0, 0); d.dy = ci_tval(&t, ps, 1, 0); if (!(d.dx > 0) || !(d.dy > 0)) wo_fail("relief: %.80s has no pixel size", nm);
    const double half = point ? 0 : 0.5; d.x0 = ci_tval(&t, tp, 3, 0) + (half - ci_tval(&t, tp, 0, 0)) * d.dx; d.y0 = ci_tval(&t, tp, 4, 0) - (half - ci_tval(&t, tp, 1, 0)) * d.dy;
    double none = CI_NONE; if (nd.n && nd.type == 2) { char q[32] = ""; memcpy(q, b + nd.at, nd.n < 31 ? nd.n : 31); none = strtod(q, NULL); }
    d.credit = strstr(nm, "opernicus") ? "Elevation: produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and (c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved" : strcasestr(nm, "srtm") ? "Elevation: SRTM, NASA / USGS" : "Elevation: from the file of the user";
    int r[4]; if (!ci_dem_window(&d, box, r)) return;
    const int tw = tiled ? (int)TV(322, 0) : d.W, th = tiled ? (int)TV(323, 0) : (int)wo_min(d.H, TV(278, d.H)), by = bits / 8; if (tw < 1 || th < 1 || tw > 65536 || (double)tw * th * by > 1e9) wo_fail("relief: %.80s has blocks of a wrong size", nm);
    const CiTg of = TG(tiled ? 324 : 273), cn = TG(tiled ? 325 : 279); const int nx = (d.W + tw - 1) / tw; const size_t full = (size_t)tw * th * by; uint8_t *buf = wo_alloc(full + 16), *row = wo_alloc((size_t)tw * by + 16);
    for (int bj = r[2] / th; bj <= r[3] / th; bj++) for (int bi = r[0] / tw; bi <= r[1] / tw; bi++) {
        const uint32_t k = (uint32_t)(bj * nx + bi); const size_t o = (size_t)ci_tval(&t, of, k, 0), c = (size_t)ci_tval(&t, cn, k, 0); if (!o || !c) continue;      /* bloco vazio: sem dado */
        if (o > n || c > n - o) wo_fail("relief: %.80s is cut short", nm);
        size_t got = 0; memset(buf, 0, full); if (comp == 1) { got = c < full ? c : full; memcpy(buf, b + o, got); } else if (comp == 5) got = ci_lzw(b + o, c, buf, full); else { size_t m; uint8_t *u = inflate_dyn(b + o, c, 1, full + 64, 1, &m); if (u) { got = m < full ? m : full; memcpy(buf, u, got); free(u); } }
        const int rows = (int)(got / ((size_t)tw * by));
        for (int j = 0; j < rows; j++) {
            uint8_t *p = buf + (size_t)j * tw * by; const int y = bj * th + j; if (y < r[2] || y > r[3]) continue;
            int le = t.le;
            if (pred == 3) { for (size_t i = 1; i < (size_t)tw * by; i++) p[i] = (uint8_t)(p[i] + p[i - 1]); for (int i = 0; i < tw; i++) for (int q = 0; q < by; q++) row[i * by + q] = p[(size_t)q * tw + i]; p = row; le = 0; }      /* bytes separados por peso, do mais alto */
            uint32_t acc = 0;
            for (int i = 0; i < tw; i++) {
                const uint8_t *s = p + (size_t)i * by; double v; uint8_t q[8]; for (int a = 0; a < by; a++) q[le ? a : by - 1 - a] = s[a];
                if (by == 2) { uint16_t u; memcpy(&u, q, 2); if (pred == 2) { acc = (uint16_t)(acc + u); u = (uint16_t)acc; } v = fmt == 2 ? (int16_t)u : u; }
                else if (by == 8) memcpy(&v, q, 8);
                else { uint32_t u; memcpy(&u, q, 4); if (pred == 2) { acc += u; u = acc; } if (fmt == 3) { float f; memcpy(&f, &u, 4); v = f; } else v = fmt == 2 ? (double)(int32_t)u : (double)u; }
                const int x = bi * tw + i; if (x < r[0] || x > r[1] || !(v > -1000 && v < 9000) || v == none) continue;
                d.v[(size_t)(y - r[2]) * d.w + (x - r[0])] = (float)v;
            }
        }
    }
    wo_free(buf); wo_free(row); g_cd[g_ncd++] = d;
#undef TG
#undef TV
}
static void ci_read_dem(const char *path, const double *box) {
    if (g_ncd == 16) wo_fail("relief: at most 16 files");
    size_t n; uint8_t *b = ci_slurp(path, "relief", &n); const size_t l = strlen(path);
    if (n > 8 && ((b[0] == 'I' && b[1] == 'I') || (b[0] == 'M' && b[1] == 'M'))) ci_tiff(path, b, n, box);
    else if (l > 4 && !strcasecmp(path + l - 4, ".hgt")) ci_hgt(path, b, n, box);
    else { wo_next_step("give an .hgt (SRTM) or a GeoTIFF .tif (Copernicus DEM)"); wo_fail("relief: %.180s is neither .hgt nor GeoTIFF", path); }
    wo_free(b);
}
/* altitude: superficie B-spline cubica sobre os pixels (lisa entre pontos a 30 m um do outro). Falta de dado: CI_NONE */
static double ci_elev(double x, double z) {
    double la, lo; ci_to_ll(x, z, &la, &lo);
    for (int q = 0; q < g_ncd; q++) {
        const CiDem *d = &g_cd[q]; double u, v; ci_dem_at(d, la, lo, &u, &v); if (u < -0.6 || v < -0.6 || u > d->w - 0.4 || v > d->h - 0.4) continue;
        const int i = (int)floor(u), j = (int)floor(v); const double a = u - i, b = v - j, wx[4] = {(1 - a) * (1 - a) * (1 - a) / 6, (3 * a * a * a - 6 * a * a + 4) / 6, (-3 * a * a * a + 3 * a * a + 3 * a + 1) / 6, a * a * a / 6}, wy[4] = {(1 - b) * (1 - b) * (1 - b) / 6, (3 * b * b * b - 6 * b * b + 4) / 6, (-3 * b * b * b + 3 * b * b + 3 * b + 1) / 6, b * b * b / 6};
        double s = 0, k = 0;
        for (int m = 0; m < 4; m++) for (int c = 0; c < 4; c++) { int p = i + c - 1, r = j + m - 1; p = p < 0 ? 0 : p >= d->w ? d->w - 1 : p; r = r < 0 ? 0 : r >= d->h ? d->h - 1 : r; const float h = d->v[(size_t)r * d->w + p]; if (h > -1e8f) { s += wx[c] * wy[m] * h; k += wx[c] * wy[m]; } }
        if (k > 0.2) return s / k;
    }
    return CI_NONE;
}
