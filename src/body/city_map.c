/* ---------- body/city_map.c: OpenStreetMap em XML (.osm) ou em protobuf (.osm.pbf) ----------
 * O arquivo vem de fora: todo numero e tamanho e conferido antes de usar. Formato: wiki.openstreetmap.org/wiki/OSM_XML e /PBF_Format. */
typedef struct { uint32_t k, v; } CiTag;                                   /* posicoes no texto comum; cada texto existe uma vez */
typedef struct { int64_t id; double lat, lon; int t0, nt; } CiNode;
typedef struct { int64_t id; int r0, nr, t0, nt; } CiWay;                  /* refs em CiMap.ref; depois de ci_link, indices de no (-1: falta no arquivo) */
typedef struct { int64_t id; int m0, nm, t0, nt; } CiRel;
typedef struct { int64_t ref; int type, inner; } CiMem;                    /* type: 0 no, 1 via, 2 relacao */
typedef struct {
    CiNode *nd; int nnd; CiWay *wy; int nwy; CiRel *re; int nre; CiTag *tg; int ntg; int64_t *ref; int nref; CiMem *mb; int nmb;
    char *s; int ns; uint32_t *sh; int nsh, usedsh;      /* texto comum e a tabela de espalhamento dele */
    int *nh, nnh, *wh, nwh; double bb[4]; int hasbb;      /* bb: sul, oeste, norte, leste */
} CiMap;
static CiMap g_cm;

static uint32_t ci_str(const char *p, size_t n) {
    if (n > 1000) n = 1000;
    if (g_cm.usedsh * 2 >= g_cm.nsh) {      /* dobra a tabela */
        const int m = g_cm.nsh ? g_cm.nsh * 2 : 4096; uint32_t *h = wo_alloc((size_t)m * 4);
        for (int i = 0; i < g_cm.nsh; i++) if (g_cm.sh[i]) { const char *q = g_cm.s + g_cm.sh[i]; uint64_t x = 1469598103934665603ull; for (; *q; q++) x = (x ^ (unsigned char)*q) * 1099511628211ull; uint32_t a = (uint32_t)(x ^ x >> 32) & (uint32_t)(m - 1); while (h[a]) a = (a + 1) & (uint32_t)(m - 1); h[a] = g_cm.sh[i]; }
        wo_free(g_cm.sh); g_cm.sh = h; g_cm.nsh = m;
    }
    uint64_t x = 1469598103934665603ull; for (size_t i = 0; i < n; i++) x = (x ^ (unsigned char)p[i]) * 1099511628211ull;
    uint32_t a = (uint32_t)(x ^ x >> 32) & (uint32_t)(g_cm.nsh - 1);
    for (; g_cm.sh[a]; a = (a + 1) & (uint32_t)(g_cm.nsh - 1)) { const char *q = g_cm.s + g_cm.sh[a]; if (!strncmp(q, p, n) && !q[n]) return g_cm.sh[a]; }
    if (!g_cm.ns) { g_cm.s = wo_grow(NULL, 0, 256); g_cm.ns = 1; }      /* 0 fica para "sem texto" */
    if (g_cm.ns > 1900000000) wo_fail("map: too much text in the file");
    g_cm.s = wo_grow(g_cm.s, (size_t)g_cm.ns, (size_t)g_cm.ns + n + 1); memcpy(g_cm.s + g_cm.ns, p, n); g_cm.s[(size_t)g_cm.ns + n] = 0;
    g_cm.sh[a] = (uint32_t)g_cm.ns; g_cm.usedsh++; g_cm.ns += (int)n + 1; return g_cm.sh[a];
}
/* valor da etiqueta, ou NULL */
static const char *ci_tag(int t0, int nt, const char *key) { for (int i = t0; i < t0 + nt; i++) if (!strcmp(g_cm.s + g_cm.tg[i].k, key)) return g_cm.s + g_cm.tg[i].v; return NULL; }
static int ci_is(int t0, int nt, const char *key, const char *list) {      /* list: a|b|c, ou * para qualquer valor menos "no" */
    const char *v = ci_tag(t0, nt, key); if (!v) return 0;
    if (*list == '*') return strcmp(v, "no") != 0;
    const size_t n = strlen(v); for (const char *p = list; p; p = strchr(p, '|'), p = p ? p + 1 : NULL) if (!strncmp(p, v, n) && (p[n] == '|' || !p[n])) return 1;
    return 0;
}
/* medida em metros: "7", "7.5 m", "24 ft", "24'", "7,5"; def se nao for numero */
static double ci_len(const char *v, double def) {
    if (!v) return def;
    char b[40]; snprintf(b, sizeof b, "%s", v); for (char *p = b; *p; p++) if (*p == ',') *p = '.';
    char *e; double x = strtod(b, &e); if (e == b || !(x > -1000 && x < 10000)) return def;
    while (*e == ' ') e++;
    return !strncmp(e, "ft", 2) || *e == '\'' ? x * 0.3048 : !strncmp(e, "km", 2) ? x * 1000 : x;
}

/* ---- XML ---- */
typedef struct { const char *p, *e; } CiX;
static uint32_t ci_xml_str(const char *a, const char *b) {      /* desfaz &amp; &#233; ... */
    char t[1000]; size_t n = 0;
    for (; a < b && n < sizeof t - 5; a++) {
        if (*a != '&') { t[n++] = *a; continue; }
        const char *q = memchr(a, ';', (size_t)(b - a)); if (!q) { t[n++] = *a; continue; }
        const size_t l = (size_t)(q - a - 1); uint32_t c = 0;
        if (l == 3 && !memcmp(a + 1, "amp", 3)) c = '&'; else if (l == 2 && !memcmp(a + 1, "lt", 2)) c = '<'; else if (l == 2 && !memcmp(a + 1, "gt", 2)) c = '>'; else if (l == 4 && !memcmp(a + 1, "quot", 4)) c = '"'; else if (l == 4 && !memcmp(a + 1, "apos", 4)) c = '\'';
        else if (l > 1 && a[1] == '#') { char d[12] = ""; if (l < 11) memcpy(d, a + 2, l - 1); c = (uint32_t)strtoul(d[0] == 'x' ? d + 1 : d, NULL, d[0] == 'x' ? 16 : 10); }
        if (!c || c > 0x10ffff) { t[n++] = *a; continue; }
        if (c < 0x80) t[n++] = (char)c; else if (c < 0x800) { t[n++] = (char)(0xc0 | c >> 6); t[n++] = (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { t[n++] = (char)(0xe0 | c >> 12); t[n++] = (char)(0x80 | (c >> 6 & 63)); t[n++] = (char)(0x80 | (c & 63)); } else { t[n++] = (char)(0xf0 | c >> 18); t[n++] = (char)(0x80 | (c >> 12 & 63)); t[n++] = (char)(0x80 | (c >> 6 & 63)); t[n++] = (char)(0x80 | (c & 63)); }
        a = q;
    }
    return ci_str(t, n);
}
/* atributo de uma etiqueta aberta em [a, b): devolve o inicio do valor e o fim em *end */
static const char *ci_attr(const char *a, const char *b, const char *name, const char **end) {
    const size_t n = strlen(name);
    while (a < b) {
        while (a < b && isspace((unsigned char)*a)) a++;
        const char *k = a; while (a < b && *a != '=' && !isspace((unsigned char)*a)) a++;
        const size_t kn = (size_t)(a - k); while (a < b && *a != '"' && *a != '\'') a++;
        if (a >= b) return NULL;
        const char q = *a++, *v = a; while (a < b && *a != q) a++;
        if (a >= b) return NULL;
        if (kn == n && !memcmp(k, name, n)) { *end = a; return v; }
        a++;
    }
    return NULL;
}
static double ci_attr_d(const char *a, const char *b, const char *name, double def) { const char *e, *v = ci_attr(a, b, name, &e); if (!v) return def; char t[40]; const size_t n = (size_t)(e - v); if (!n || n >= sizeof t) return def; memcpy(t, v, n); t[n] = 0; char *q; const double x = strtod(t, &q); return q == t || !isfinite(x) ? def : x; }
static int64_t ci_attr_i(const char *a, const char *b, const char *name, int *ok) { const char *e, *v = ci_attr(a, b, name, &e); char t[24]; if (!v || e == v || e - v >= (long)sizeof t) { *ok = 0; return 0; } memcpy(t, v, (size_t)(e - v)); t[e - v] = 0; return strtoll(t, NULL, 10); }
static void ci_read_xml(const char *p, size_t n) {
    const char *e = p + n; int in = 0, live = 1; const char *root = NULL;      /* in: 1 no, 2 via, 3 relacao aberta */
    while (p < e) {
        const char *a = memchr(p, '<', (size_t)(e - p)); if (!a) break;
        if (e - a > 4 && !memcmp(a, "<!--", 4)) { const char *q = a + 4; while (q + 2 < e && memcmp(q, "-->", 3)) q++; p = q + 3; continue; }
        const char *b = a + 1; char q = 0; for (; b < e; b++) { if (q) { if (*b == q) q = 0; } else if (*b == '"' || *b == '\'') q = *b; else if (*b == '>') break; }
        if (b >= e) { wo_next_step("export or cut the extract again"); wo_fail("map: the .osm file ends in the middle of an element"); }
        p = b + 1; a++; if (a >= b || *a == '?' || *a == '!') continue;
        if (*a == '/') { if (!strncmp(a, "/node", 5) || !strncmp(a, "/way", 4) || !strncmp(a, "/relation", 9)) in = 0; continue; }
        const int empty = b[-1] == '/'; const char *s = a, *z = empty ? b - 1 : b; while (a < z && !isspace((unsigned char)*a)) a++;
        const size_t k = (size_t)(a - s); int ok = 1;
#define IS(w) (k == sizeof(w) - 1 && !memcmp(s, w, k))
        if (!root) { root = s; if (!IS("osm") && !IS("osmChange")) { wo_next_step("export it from openstreetmap.org, or cut an extract with osmium"); wo_fail("map: this is not an OpenStreetMap file (it starts with <%.*s>)", (int)(k > 20 ? 20 : k), s); } continue; }
        if (IS("node") || IS("way") || IS("relation")) {
            const int64_t id = ci_attr_i(a, z, "id", &ok); const char *ve, *v = ci_attr(a, z, "visible", &ve), *ae, *ac = ci_attr(a, z, "action", &ae);
            live = ok && !(v && ve - v == 5 && !memcmp(v, "false", 5)) && !(ac && ae - ac == 6 && !memcmp(ac, "delete", 6)); in = 0;
            if (IS("node")) { const double la = ci_attr_d(a, z, "lat", 999), lo = ci_attr_d(a, z, "lon", 999); live &= fabs(la) <= 90 && fabs(lo) <= 180; if (live) { CiNode *N = WO_PUSH(g_cm.nd, g_cm.nnd); *N = (CiNode){id, la, lo, g_cm.ntg, 0}; in = 1; } }
            else if (IS("way")) { if (live) { CiWay *W = WO_PUSH(g_cm.wy, g_cm.nwy); *W = (CiWay){id, g_cm.nref, 0, g_cm.ntg, 0}; in = 2; } }
            else if (live) { CiRel *R = WO_PUSH(g_cm.re, g_cm.nre); *R = (CiRel){id, g_cm.nmb, 0, g_cm.ntg, 0}; in = 3; }
            if (empty) in = 0;
        } else if (IS("nd") && in == 2) { const int64_t r = ci_attr_i(a, z, "ref", &ok); if (ok) { *WO_PUSH(g_cm.ref, g_cm.nref) = r; g_cm.wy[g_cm.nwy - 1].nr++; } }
        else if (IS("member") && in == 3) {
            const int64_t r = ci_attr_i(a, z, "ref", &ok); const char *te, *t = ci_attr(a, z, "type", &te), *re, *ro = ci_attr(a, z, "role", &re);
            if (ok && t) { CiMem *M = WO_PUSH(g_cm.mb, g_cm.nmb); M->ref = r; M->type = *t == 'w' ? 1 : *t == 'r' ? 2 : 0; M->inner = ro && re - ro == 5 && !memcmp(ro, "inner", 5); g_cm.re[g_cm.nre - 1].nm++; }
        } else if (IS("tag") && in) {
            const char *ke, *kv = ci_attr(a, z, "k", &ke), *ve, *vv = ci_attr(a, z, "v", &ve); if (!kv || !vv) continue;
            const CiTag t = {ci_xml_str(kv, ke), ci_xml_str(vv, ve)}; *WO_PUSH(g_cm.tg, g_cm.ntg) = t;
            if (in == 1) g_cm.nd[g_cm.nnd - 1].nt++; else if (in == 2) g_cm.wy[g_cm.nwy - 1].nt++; else g_cm.re[g_cm.nre - 1].nt++;
        } else if (IS("bounds") && !g_cm.hasbb) { static const char *const N[4] = {"minlat", "minlon", "maxlat", "maxlon"}; int good = 1; for (int i = 0; i < 4; i++) { g_cm.bb[i] = ci_attr_d(a, z, N[i], 999); good &= g_cm.bb[i] < 900; } g_cm.hasbb = good; }
#undef IS
    }
    if (!root) wo_fail("map: the file has no OpenStreetMap data");
}

/* ---- protobuf ---- */
typedef struct { const uint8_t *p, *e; int bad; } CiPb;
static uint64_t ci_vi(CiPb *b) { uint64_t v = 0; for (int s = 0; s < 64; s += 7) { if (b->p >= b->e) { b->bad = 1; return 0; } const uint8_t c = *b->p++; v |= (uint64_t)(c & 127) << s; if (!(c & 128)) return v; } b->bad = 1; return 0; }
static int64_t ci_zz(CiPb *b) { const uint64_t v = ci_vi(b); return (int64_t)(v >> 1) ^ -(int64_t)(v & 1); }
/* proximo campo: numero em *f; wire 0 deixa o valor em *v, wire 2 deixa o miolo em *in. 0 = fim */
static int ci_field(CiPb *b, int *f, uint64_t *v, CiPb *in) {
    if (b->bad || b->p >= b->e) return 0;
    const uint64_t k = ci_vi(b); *f = (int)(k >> 3); *v = 0; *in = (CiPb){NULL, NULL, 0};
    switch (k & 7) {
        case 0: *v = ci_vi(b); break;
        case 1: if (b->e - b->p < 8) b->bad = 1; else b->p += 8; break;
        case 2: { const uint64_t n = ci_vi(b); if (b->bad || n > (uint64_t)(b->e - b->p)) { b->bad = 1; return 0; } *in = (CiPb){b->p, b->p + n, 0}; b->p += n; } break;
        case 5: if (b->e - b->p < 4) b->bad = 1; else b->p += 4; break;
        default: b->bad = 1;
    }
    return !b->bad;
}
static void ci_pbf_bad(void) { wo_next_step("cut the extract again, or give the .osm (XML) form"); wo_fail("map: the .pbf file is damaged"); }
static void ci_pbf_tags(CiPb k, CiPb v, const uint32_t *st, int nst) {
    while (k.p < k.e && v.p < v.e) { const uint64_t a = ci_vi(&k), b = ci_vi(&v); if (k.bad || v.bad || a >= (uint64_t)nst || b >= (uint64_t)nst) ci_pbf_bad(); *WO_PUSH(g_cm.tg, g_cm.ntg) = (CiTag){st[a], st[b]}; }
}
static void ci_pbf_block(const uint8_t *p, size_t n) {
    CiPb b = {p, p + n, 0}, in, x, y; int f, g; uint64_t v, w; uint32_t *st = NULL; int nst = 0; double gran = 100, la0 = 0, lo0 = 0;
    while (ci_field(&b, &f, &v, &in)) { if (f == 1) while (ci_field(&in, &g, &w, &x)) { if (g == 1) *WO_PUSH(st, nst) = ci_str((const char *)x.p, strnlen((const char *)x.p, (size_t)(x.e - x.p))); } else if (f == 17) gran = (double)v; else if (f == 19) la0 = (double)(int64_t)v; else if (f == 20) lo0 = (double)(int64_t)v; }
    if (b.bad) ci_pbf_bad();
    b = (CiPb){p, p + n, 0};
    while (ci_field(&b, &f, &v, &in)) if (f == 2) while (ci_field(&in, &g, &w, &x)) {
        int h; uint64_t u; CiPb k = {0}, vl = {0}, ids = {0}, las = {0}, los = {0}, kv = {0}, rl = {0}, ty = {0}; int64_t id = 0, la = 0, lo = 0;
        while (ci_field(&x, &h, &u, &y)) {      /* os numeros de campo dos quatro tipos nao se chocam, menos 8 e 9 */
            if (h == 1) { ids = y; id = (int64_t)u; } else if (h == 2) k = y; else if (h == 3) vl = y;
            else if (h == 8) { las = y; la = (int64_t)(u >> 1) ^ -(int64_t)(u & 1); } else if (h == 9) { los = y; lo = (int64_t)(u >> 1) ^ -(int64_t)(u & 1); } else if (h == 10) kv = ty = y;
        }
        if (x.bad) ci_pbf_bad();
        if (g == 1) { const int t0 = g_cm.ntg; ci_pbf_tags(k, vl, st, nst); const uint64_t z = (uint64_t)id; *WO_PUSH(g_cm.nd, g_cm.nnd) = (CiNode){(int64_t)(z >> 1) ^ -(int64_t)(z & 1), (la0 + gran * (double)la) / 1e9, (lo0 + gran * (double)lo) / 1e9, t0, g_cm.ntg - t0}; }
        else if (g == 2) {
            int64_t i = 0, a = 0, o = 0;
            while (ids.p < ids.e) {
                i += ci_zz(&ids); a += ci_zz(&las); o += ci_zz(&los); if (ids.bad || las.bad || los.bad) ci_pbf_bad();
                const int t0 = g_cm.ntg; while (kv.p < kv.e) { const uint64_t s = ci_vi(&kv); if (!s) break; const uint64_t t = ci_vi(&kv); if (kv.bad || s >= (uint64_t)nst || t >= (uint64_t)nst) ci_pbf_bad(); *WO_PUSH(g_cm.tg, g_cm.ntg) = (CiTag){st[s], st[t]}; }
                *WO_PUSH(g_cm.nd, g_cm.nnd) = (CiNode){i, (la0 + gran * (double)a) / 1e9, (lo0 + gran * (double)o) / 1e9, t0, g_cm.ntg - t0};
            }
        } else if (g == 3) {
            const int t0 = g_cm.ntg, r0 = g_cm.nref; ci_pbf_tags(k, vl, st, nst); int64_t r = 0; while (las.p < las.e) { r += ci_zz(&las); if (las.bad) ci_pbf_bad(); *WO_PUSH(g_cm.ref, g_cm.nref) = r; }
            *WO_PUSH(g_cm.wy, g_cm.nwy) = (CiWay){id, r0, g_cm.nref - r0, t0, g_cm.ntg - t0};
        } else if (g == 4) {
            const int t0 = g_cm.ntg, m0 = g_cm.nmb; ci_pbf_tags(k, vl, st, nst); rl = las; int64_t r = 0;
            while (los.p < los.e) { r += ci_zz(&los); const uint64_t ro = ci_vi(&rl), t = ci_vi(&ty); if (los.bad || rl.bad || ty.bad || ro >= (uint64_t)nst || t > 2) ci_pbf_bad(); *WO_PUSH(g_cm.mb, g_cm.nmb) = (CiMem){r, (int)t, !strcmp(g_cm.s + st[ro], "inner")}; }
            *WO_PUSH(g_cm.re, g_cm.nre) = (CiRel){id, m0, g_cm.nmb - m0, t0, g_cm.ntg - t0};
        }
    }
    if (b.bad) ci_pbf_bad();
    wo_free(st);
}
static void ci_read_pbf(const uint8_t *p, size_t n) {
    const uint8_t *e = p + n; int seen = 0;
    while (p < e) {
        if (e - p < 4) ci_pbf_bad();
        const uint32_t hn = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; p += 4; if (hn > 65536 || hn > (size_t)(e - p)) ci_pbf_bad();
        CiPb h = {p, p + hn, 0}, x, type = {0}; int f; uint64_t v, sz = 0; while (ci_field(&h, &f, &v, &x)) { if (f == 1) type = x; else if (f == 3) sz = v; }
        p += hn; if (h.bad || sz > ((uint64_t)33 << 20) || sz > (uint64_t)(e - p)) ci_pbf_bad();
        CiPb b = {p, p + sz, 0}, raw = {0}, z = {0}; int other = 0; uint64_t rs = 0; while (ci_field(&b, &f, &v, &x)) { if (f == 1) raw = x; else if (f == 2) rs = v; else if (f == 3) z = x; else if (f >= 4 && f <= 7) other = f; }
        p += sz; if (b.bad) ci_pbf_bad();
        if (other) { wo_next_step("write it again with zlib blocks: osmium cat in.pbf -o out.osm.pbf -f pbf,pbf_compression=zlib"); wo_fail("map: the .pbf uses %s blocks, and only zlib is read", other == 7 ? "zstd" : other == 6 ? "lz4" : "lzma"); }
        uint8_t *own = NULL; const uint8_t *d = raw.p; size_t dn = (size_t)(raw.e - raw.p);
        if (z.p) { own = inflate_dyn(z.p, (size_t)(z.e - z.p), 1, (size_t)34 << 20, 0, &dn); if (!own || (rs && dn != rs)) { free(own); ci_pbf_bad(); } d = own; }
        if (own) { uint8_t *q = wo_alloc(dn + 1); memcpy(q, own, dn); free(own); own = q; d = q; }      /* passa para a memoria contada: um erro adiante nao vaza */
        const size_t tn = (size_t)(type.e - type.p);
        if (tn == 9 && !memcmp(type.p, "OSMHeader", 9)) {
            CiPb q = {d, d + dn, 0}; seen = 1;
            while (ci_field(&q, &f, &v, &x)) {
                if (f == 4) { const size_t l = (size_t)(x.e - x.p); if (!(l == 14 && !memcmp(x.p, "OsmSchema-V0.6", 14)) && !(l == 10 && !memcmp(x.p, "DenseNodes", 10))) { wo_next_step("write a plain extract with osmium cat"); wo_fail("map: the .pbf needs the feature %.*s, which is not read", (int)(l > 40 ? 40 : l), (const char *)x.p); } }
                if (f == 1) { double c[5] = {0}; int g, got = 0; uint64_t w; CiPb y; while (ci_field(&x, &g, &w, &y)) if (g >= 1 && g <= 4) { c[g] = (double)((int64_t)(w >> 1) ^ -(int64_t)(w & 1)) / 1e9; got++; } if (got == 4) { g_cm.bb[0] = c[4]; g_cm.bb[1] = c[1]; g_cm.bb[2] = c[3]; g_cm.bb[3] = c[2]; g_cm.hasbb = 1; } }
            }
        } else if (tn == 7 && !memcmp(type.p, "OSMData", 7)) { if (!seen) ci_pbf_bad(); ci_pbf_block(d, dn); }
        wo_free(own);
    }
    if (!seen) ci_pbf_bad();
}

/* ---- ligacao: refs viram indices ---- */
static int ci_hash_get(const int *h, int m, int64_t id, int way) { if (!m) return -1; for (uint32_t a = (uint32_t)wo_mix((uint64_t)id) & (uint32_t)(m - 1); h[a]; a = (a + 1) & (uint32_t)(m - 1)) if ((way ? g_cm.wy[h[a] - 1].id : g_cm.nd[h[a] - 1].id) == id) return h[a] - 1; return -1; }
static int *ci_hash_make(int n, int way, int *m) { *m = 16; while (*m < n * 2) *m *= 2; int *h = wo_alloc((size_t)*m * sizeof *h); for (int i = 0; i < n; i++) { uint32_t a = (uint32_t)wo_mix((uint64_t)(way ? g_cm.wy[i].id : g_cm.nd[i].id)) & (uint32_t)(*m - 1); while (h[a]) a = (a + 1) & (uint32_t)(*m - 1); h[a] = i + 1; } return h; }
static void ci_link(void) {
    g_cm.nh = ci_hash_make(g_cm.nnd, 0, &g_cm.nnh); g_cm.wh = ci_hash_make(g_cm.nwy, 1, &g_cm.nwh);
    for (int i = 0; i < g_cm.nref; i++) g_cm.ref[i] = ci_hash_get(g_cm.nh, g_cm.nnh, g_cm.ref[i], 0);
    for (int i = 0; i < g_cm.nwy; i++) { CiWay *w = &g_cm.wy[i]; int k = 0; for (int j = 0; j < w->nr; j++) { const int64_t r = g_cm.ref[w->r0 + j]; if (r >= 0 && !(k && g_cm.ref[w->r0 + k - 1] == r)) g_cm.ref[w->r0 + k++] = r; } w->nr = k; }      /* sem os nos que o recorte deixou de fora */
    if (!g_cm.hasbb && g_cm.nnd) { g_cm.bb[0] = g_cm.bb[1] = 999; g_cm.bb[2] = g_cm.bb[3] = -999; for (int i = 0; i < g_cm.nnd; i++) { g_cm.bb[0] = wo_min(g_cm.bb[0], g_cm.nd[i].lat); g_cm.bb[2] = wo_max(g_cm.bb[2], g_cm.nd[i].lat); g_cm.bb[1] = wo_min(g_cm.bb[1], g_cm.nd[i].lon); g_cm.bb[3] = wo_max(g_cm.bb[3], g_cm.nd[i].lon); } }
}
static uint8_t *ci_slurp(const char *path, const char *key, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { wo_next_step("give the path of a file that exists; nothing is downloaded"); wo_fail("%s: cannot open %.200s", key, path); }
    long z = -1; if (!fseek(f, 0, SEEK_END)) z = ftell(f);
    if (z <= 0 || z > (900L << 20)) { fclose(f); wo_next_step("cut a smaller extract, for example with osmium extract -b"); wo_fail("%s: %.180s is empty, or over 900 MB", key, path); }
    rewind(f); uint8_t *b = g_wo.live + (size_t)z + 1 > g_wo.cap ? NULL : wo_alloc((size_t)z + 1); const int ok = b && fread(b, 1, (size_t)z, f) == (size_t)z; fclose(f);
    if (!ok) { wo_next_step("cut a smaller extract, for example with osmium extract -b"); wo_fail("%s: %.180s could not be read into memory", key, path); }
    *n = (size_t)z; return b;
}
static void ci_read_map(const char *path) {
    memset(&g_cm, 0, sizeof g_cm); ci_str("", 0); size_t n; uint8_t *b = ci_slurp(path, "map", &n);
    int xml = 0; for (size_t i = 0; i < n && i < 200; i++) if (!isspace(b[i]) && !(i < 3 && b[i] >= 0xBB)) { xml = b[i] == '<'; break; }
    if (n > 2 && b[0] == 'B' && b[1] == 'Z') { wo_next_step("unpack it first: bunzip2 file.osm.bz2"); wo_fail("map: the file is packed with bzip2"); }
    if (n > 2 && b[0] == 0x1f && b[1] == 0x8b) { size_t m; uint8_t *u = inflate_dyn(b + 10, n - 10, 0, (size_t)800 << 20, 1, &m); if (!u || b[3]) { free(u); wo_next_step("unpack it first: gunzip file.osm.gz"); wo_fail("map: the file is packed with gzip"); } wo_free(b); b = wo_alloc(m + 1); memcpy(b, u, m); free(u); n = m; xml = 1; }
    if (xml) ci_read_xml((const char *)b, n); else ci_read_pbf(b, n);
    wo_free(b); ci_link();
    if (!g_cm.nnd || !g_cm.nwy) { wo_next_step("export an area with streets and buildings"); wo_fail("map: the file has %d points and %d ways, which is not enough for a city", g_cm.nnd, g_cm.nwy); }
}
