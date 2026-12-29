/* ---------- studio/city/place.c: do nome do lugar aos arquivos dele (docs/studio/city.md) ----------
 * Acha o lugar, baixa o mapa, o relevo, os contornos abertos de construcoes e fotos de licenca livre, com cache: o que ja veio nao vem de novo.
 * So roda quando o usuario pede uma cidade. O pedido leva so o lugar; nada sobre o usuario ou o projeto sai da maquina. Prefixo cf_. */
#define CF_AGENT "katana-studio/1.0"
#define CF_CREDIT_MS "Microsoft Global ML Building Footprints, ODbL 1.0 (github.com/microsoft/GlobalMLBuildingFootprints)"
static int g_cf_talk;      /* 1: uma linha por etapa na saida padrao */
static char g_cf_err[400], g_cf_next[300]; static const char *g_cf_range;      /* intervalo de bytes do proximo pedido, ou NULL */
static int cf_fail(const char *next, const char *f, ...) { va_list a; va_start(a, f); vsnprintf(g_cf_err, sizeof g_cf_err, f, a); va_end(a); snprintf(g_cf_next, sizeof g_cf_next, "%s", next); return 0; }
static void cf_step(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); fflush(stdout); }
static int cf_have(const char *p) { struct stat s; return !stat(p, &s) && S_ISREG(s.st_mode) && s.st_size > 0; }
static void cf_enc(StB *o, const char *s) { for (; *s; s++) if (isalnum((unsigned char)*s) || strchr("-_.~", *s)) sb_add(o, s, 1); else sb_f(o, "%%%02X", (unsigned char)*s); }
/* curl do sistema, sem shell. secret: cabecalho que vai pela entrada padrao, para nao aparecer na lista de processos; body: arquivo do POST. 0 = ok; > 0: codigo do curl */
static int cf_get(const char *url, const char *out, int secs, const char *secret, const char *body) {
    char part[1400], tm[20], data[1400]; snprintf(part, sizeof part, "%s.part", out); snprintf(tm, sizeof tm, "%d", secs); snprintf(data, sizeof data, "data@%s", body ? body : ""); 
#ifdef _WIN32
    char wo[PATH_MAX + 8], wb[PATH_MAX + 8]; { char t[1400]; snprintf(t, sizeof t, "%s", wc_msys(part, wo, sizeof wo)); snprintf(part, sizeof part, "%s", t); } if (body) snprintf(data, sizeof data, "data@%s", wc_msys(body, wb, sizeof wb));      /* o curl do Windows nao entende /c/pasta nem /tmp */
    const int zip = 0;      /* o curl que vem com o Windows pode nao ter descompressao, e ai recusa --compressed */
#else
    int pi[2]; if (pipe(pi)) return -1;
    const int zip = 1;
#endif
    const char *av[34]; int n = 0; static const char *const A[] = {"curl", "-sS", "-f", "-L", "--compressed", "--retry", "2", "--retry-delay", "3", "--proto", "=https", "--proto-redir", "=https", "--max-filesize", "2000000000", "-A", CF_AGENT, "-K", "-"}; for (size_t i = 0; i < sizeof A / sizeof *A; i++) if ((zip && !g_cf_range) || strcmp(A[i], "--compressed")) av[n++] = A[i];
    if (g_cf_range) { av[n++] = "-r"; av[n++] = g_cf_range; }
    av[n++] = "--max-time"; av[n++] = tm; if (body) { av[n++] = "--data-urlencode"; av[n++] = data; } av[n++] = "-o"; av[n++] = part; av[n++] = "--"; av[n++] = url; av[n] = NULL;
#ifdef _WIN32
    WinProc w; if (!win_which("curl", NULL, 0)) return 127;
    if (!win_spawn_argv(&w, (char *const *)av, WP_IN)) return -1;
    if (secret) { char h[700]; DWORD wr; const int k = snprintf(h, sizeof h, "header = \"%s\"\n", secret); WriteFile(w.in, h, (DWORD)k, &wr, NULL); memset(h, 0, sizeof h); }
    CloseHandle(w.in); w.in = NULL; int rc = 128; win_exited(&w, (secs + 60) * 1000 * 3, &rc); win_close(&w, 1);
    if (rc) { remove(part); return rc; }
#else
    fflush(stdout); const pid_t p = fork(); if (p < 0) { close(pi[0]); close(pi[1]); return -1; }
    if (!p) { dup2(pi[0], 0); close(pi[0]); close(pi[1]); const int nul = open("/dev/null", O_WRONLY); if (nul >= 0) dup2(nul, 2); execvp("curl", (char *const *)av); _exit(127); }
    close(pi[0]); if (secret) { char h[700]; const int k = snprintf(h, sizeof h, "header = \"%s\"\n", secret); if (write(pi[1], h, (size_t)k) != k) { /* o curl acabou antes */ } memset(h, 0, sizeof h); } close(pi[1]);
    int st = 0; while (waitpid(p, &st, 0) < 0 && errno == EINTR) ; const int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128; if (rc) { remove(part); return rc; }
#endif
    return rename(part, out) ? -1 : 0;
}
static int cf_net(int rc, const char *what) {
    if (rc == 127) return cf_fail("install curl and ask again", "curl is not installed");
    if (rc == 6 || rc == 7 || rc == 28 || rc == 35 || rc == 56) return cf_fail("check the internet connection and ask again: what already came is kept", "%s: no answer from the network", what);
    return cf_fail("wait a minute and ask again: what already came is kept", "%s: the server refused (curl %d)", what, rc);
}
static StJ *cf_json(const char *path) { size_t n; char *s = stu_slurp(path, &n), e[200]; if (!s) return NULL; StJ *j = sj_parse(s, n, e, sizeof e); free(s); return j; }
static StJ *cf_ask(const char *url, const char *file, int secs, const char *secret, const char *what) {      /* JSON com cache */
    if (!cf_have(file)) { static double last; const double now = tq_now(); if (last > 0 && now - last < 1.1) usleep((useconds_t)((1.1 - now + last) * 1e6)); const int rc = cf_get(url, file, secs, secret, NULL); last = tq_now(); if (rc) { cf_net(rc, what); return NULL; } }
    StJ *j = cf_json(file); if (!j) { remove(file); cf_fail("ask again", "%s: the answer could not be read", what); } return j;
}

/* ---- o lugar ---- */
typedef struct { char name[300], cc[4]; double lat, lon, bb[4]; int64_t osm; int rel; } CfPlace;
static void cf_fold(const char *s, char *o, size_t cap) {      /* minusculas sem acento */
    size_t n = 0; for (const unsigned char *p = (const unsigned char *)s; *p && n + 1 < cap; p++) { int c = *p; if (c == 0xC3 && p[1]) { static const char L[] = "aaaaaaaceeeeiiiidnooooo ouuuuy s"; c = L[*++p & 31]; } o[n++] = (char)tolower(c); } o[n] = 0;
}
/* a parte pedida aparece neste resultado: no endereco, ou como sigla do estado (ISO 3166-2) ou do pais */
static int cf_part(const StJ *r, const char *w) {
    char d[900]; cf_fold(sj_s(r, "display_name", ""), d, sizeof d); if (strlen(w) > 3 && strstr(d, w)) return 1;
    const StJ *a = sj_get(r, "address"); char k[60]; if (strlen(w) > 3) { cf_fold(sj_s(a, "country", ""), d, sizeof d); return strstr(d, w) != NULL; }
    for (const StJ *v = a && a->t == SJ_OBJ ? a->kid : NULL; v; v = v->next) { if (v->t != SJ_STR) continue; cf_fold(v->s, k, sizeof k); if (!strcmp(k, w)) return 1; if (!strncmp(v->k, "ISO3166-2", 9)) { const char *h = strchr(k, '-'); if (h && !strcmp(h + 1, w)) return 1; } }
    return 0;
}
static double cf_km(double a, double b, double c, double d) { return hypot((a - c) * 111.2, (b - d) * 111.2 * cos(a * M_PI / 180)); }
/* um lugar so. Dois lugares diferentes com o mesmo nome e fama parecida: nao escolhe, lista com estado e pais */
static int cf_find(const char *place, const char *cache, CfPlace *o) {
    StB u = {0}; char f[1300]; sb_s(&u, "https://nominatim.openstreetmap.org/search?format=jsonv2&addressdetails=1&limit=12&q="); cf_enc(&u, place); snprintf(f, sizeof f, "%s/find-%016llx.json", cache, (unsigned long long)stu_hash(place, strlen(place)));
    StJ *j = cf_ask(u.p, f, 40, NULL, "place search"); free(u.p); if (!j) return 0;
    char want[8][120]; int nw = 0; { char b[600]; snprintf(b, sizeof b, "%s", place); char *sv; for (char *t = strtok_r(b, ",", &sv); t && nw < 8; t = strtok_r(NULL, ",", &sv)) { while (*t == ' ') t++; char w[120]; cf_fold(t, w, sizeof w); size_t n = strlen(w); while (n && w[n - 1] == ' ') w[--n] = 0; if (n) snprintf(want[nw++], 120, "%s", w); } }
    const StJ *c[12]; double sc[12]; int n = 0;
    for (const StJ *r = j->t == SJ_ARR ? j->kid : NULL; r && n < 12; r = r->next) {
        int hit = 0; for (int i = 0; i < nw; i++) hit += cf_part(r, want[i]); if (hit < nw) continue;
        const char *cat = sj_s(r, "category", ""); char nm[300]; cf_fold(sj_s(r, "name", ""), nm, sizeof nm); const int area = !strcmp(cat, "boundary") || !strcmp(cat, "place"); if (!area && strcmp(cat, "highway")) continue;
        c[n] = r; sc[n++] = sj_d(r, "importance", 0) + (area ? 1 : 0) + (nw && !strcmp(nm, want[0]) ? 0.5 : 0);
    }
    int b = -1; for (int i = 0; i < n; i++) if (b < 0 || sc[i] > sc[b]) b = i;
    if (b < 0) { sj_free(j); remove(f); return cf_fail("write the name with city and state or country, separated by commas", "place: \"%.200s\" was not found", place); }
    StB l = {0}; int others = 0; const double la = atof(sj_s(c[b], "lat", "0")), lo = atof(sj_s(c[b], "lon", "0"));
    for (int i = 0; i < n; i++) { if (sc[b] - sc[i] > 0.12) continue; int seen = 0; const double a = atof(sj_s(c[i], "lat", "0")), d = atof(sj_s(c[i], "lon", "0")); if (i != b && cf_km(a, d, la, lo) < 25) continue; for (int k = 0; k < i && !seen; k++) seen = sc[b] - sc[k] <= 0.12 && cf_km(a, d, atof(sj_s(c[k], "lat", "0")), atof(sj_s(c[k], "lon", "0"))) < 25; if (seen) continue; const StJ *ad = sj_get(c[i], "address"); others += i != b; if (l.n < 230) sb_f(&l, "%s%.40s, %.30s, %.20s", l.n ? "; " : "", sj_s(c[i], "name", ""), sj_s(ad, "state", sj_s(ad, "county", "")), sj_s(ad, "country", "")); }
    if (others) { cf_fail("ask the user which one, and write it with the state and the country", "place: there is more than one: %.270s", l.p); free(l.p); sj_free(j); return 0; }
    free(l.p); const StJ *q = c[b]; if (strcmp(sj_s(q, "osm_type", ""), "relation")) for (int i = 0; i < n; i++) if (!strcmp(sj_s(c[i], "osm_type", ""), "relation") && cf_km(atof(sj_s(c[i], "lat", "0")), atof(sj_s(c[i], "lon", "0")), la, lo) < 3 && !strcmp(sj_s(c[i], "name", ""), sj_s(q, "name", "?"))) { q = c[i]; break; }      /* a mesma area, com o contorno */
    memset(o, 0, sizeof *o); snprintf(o->name, sizeof o->name, "%s", sj_s(q, "display_name", place)); snprintf(o->cc, sizeof o->cc, "%.2s", sj_s(sj_get(q, "address"), "country_code", "")); o->lat = la; o->lon = lo; o->osm = (int64_t)sj_d(q, "osm_id", 0); o->rel = !strcmp(sj_s(q, "osm_type", ""), "relation"); for (int i = 0; i < 4; i++) { const StJ *v = sj_at(sj_get(q, "boundingbox"), i); o->bb[i] = v && v->t == SJ_STR ? atof(v->s) : i < 2 ? o->lat : o->lon; }
    sj_free(j); return 1;
}
/* pais de um ponto, quando o pedido so traz a posicao */
static void cf_country(double la, double lo, const char *cache, char cc[4]) {
    char u[300], f[1300], keep[400]; snprintf(keep, sizeof keep, "%s", g_cf_err); snprintf(u, sizeof u, "https://nominatim.openstreetmap.org/reverse?format=jsonv2&zoom=3&lat=%.2f&lon=%.2f", la, lo); snprintf(f, sizeof f, "%s/country-%.2f-%.2f.json", cache, la, lo); StJ *j = cf_ask(u, f, 40, NULL, "country"); snprintf(cc, 4, "%.2s", sj_s(sj_get(j, "address"), "country_code", "")); sj_free(j); snprintf(g_cf_err, sizeof g_cf_err, "%s", keep);
}
static const char *const CF_OVER[] = {"https://overpass-api.de/api/interpreter", "https://overpass.kumi.systems/api/interpreter", "https://maps.mail.ru/osm/tools/overpass/api/interpreter"};
static int cf_overpass(const char *query, const char *out, const char *what) {
    if (cf_have(out)) return 1;
    char q[1300]; snprintf(q, sizeof q, "%s.query", out); if (!stu_save(q, query, strlen(query))) return cf_fail("give a cache folder that can be written", "cannot write %.200s", q); int rc = -1;
    for (int t = 0; t < 6 && rc; t++) { if (t) sleep(4); rc = cf_get(CF_OVER[t % 3], out, 240, NULL, q); if (rc == 127) break; if (!rc) { size_t n; char *s = stu_slurp(out, &n); if (!s || !n || (strstr(query, "[out:xml]") ? !strstr(s, "</osm>") : !strstr(s, "\"elements\"")) || strstr(s, "runtime error")) { rc = 22; remove(out); } free(s); } }
    remove(q); return rc ? cf_net(rc, what) : 1;
}
static int cf_areas(const CfPlace *p, const char *cache, StB *o) {      /* bairros do municipio, os mais conhecidos primeiro */
    char q[500], f[1300]; if (p->rel) snprintf(q, sizeof q, "[out:json][timeout:90];area(%lld)->.a;nwr(area.a)[place~\"^(suburb|neighbourhood|quarter|city_block|village|hamlet)$\"][name];out center tags;", 3600000000ll + (long long)p->osm); else snprintf(q, sizeof q, "[out:json][timeout:90];nwr(%.5f,%.5f,%.5f,%.5f)[place~\"^(suburb|neighbourhood|quarter|village)$\"][name];out center tags;", p->bb[0], p->bb[2], p->bb[1], p->bb[3]);
    snprintf(f, sizeof f, "%s/areas-%lld.json", cache, (long long)p->osm); if (!cf_overpass(q, f, "list of areas")) return 0;
    StJ *j = cf_json(f); typedef struct { const char *n; double la, lo, s; } A; A *a = NULL; int n = 0; for (const StJ *e = sj_get(j, "elements") ? sj_get(j, "elements")->kid : NULL; e; e = e->next) {
        const StJ *t = sj_get(e, "tags"), *c = sj_get(e, "center") ? sj_get(e, "center") : e; const char *nm = sj_s(t, "name", ""), *pl = sj_s(t, "place", ""); if (!nm[0]) continue; int dup = 0; for (int i = 0; i < n; i++) dup |= !strcmp(a[i].n, nm); if (dup) continue;
        const double la = sj_d(c, "lat", 0), lo = sj_d(c, "lon", 0), km = hypot((la - p->lat) * 111, (lo - p->lon) * 111 * cos(p->lat * M_PI / 180)); a = realloc(a, (size_t)(n + 1) * sizeof *a); a[n++] = (A){nm, la, lo, (sj_get(t, "wikidata") || sj_get(t, "wikipedia") ? 6 : 0) + (sj_get(t, "population") ? 2 : 0) + (!strcmp(pl, "suburb") ? 2 : !strcmp(pl, "quarter") ? 1 : 0) + (0) - km * 0.35}; }
    for (int i = 1; i < n; i++) for (int k = i; k && a[k].s > a[k - 1].s; k--) { const A t = a[k]; a[k] = a[k - 1]; a[k - 1] = t; }
    for (int i = 0; i < n && i < 60; i++) { sb_f(o, "%s{\"name\":", i ? "," : ""); sj_quote(o, a[i].n); sb_f(o, ",\"center\":[%.6f,%.6f]}", a[i].la, a[i].lo); }
    free(a); sj_free(j); return 1;
}

/* o lugar, ou o bairro dele quando a busca nao conhece "bairro, cidade" */
static int cf_where(const char *place, const char *cache, CfPlace *p) {
    if (cf_find(place, cache, p)) return 1;
    const char *c = strchr(place, ','); if (!c || strncmp(g_cf_err, "place: \"", 8)) return 0; char city[400], want[300], got[300], one[300]; snprintf(city, sizeof city, "%s", c + 1 + strspn(c + 1, " ")); snprintf(one, sizeof one, "%.*s", (int)(c - place), place); cf_fold(one, want, sizeof want);
    char keep[400], next[300]; snprintf(keep, sizeof keep, "%s", g_cf_err); snprintf(next, sizeof next, "%s", g_cf_next); CfPlace q; StB a = {0}; int ok = 0; if (!cf_find(city, cache, &q) || !cf_areas(&q, cache, &a)) { free(a.p); return 0; }
    StB l = {0}; sb_s(&l, "["); if (a.n) sb_add(&l, a.p, a.n); sb_s(&l, "]"); char e[200]; StJ *j = sj_parse(l.p, l.n, e, sizeof e); for (const StJ *k = j ? j->kid : NULL; k && !ok; k = k->next) { cf_fold(sj_s(k, "name", ""), got, sizeof got); if (strcmp(got, want)) continue; const StJ *o = sj_get(k, "center"); *p = q; p->lat = sj_at(o, 0)->n; p->lon = sj_at(o, 1)->n; p->rel = 0; snprintf(p->name, sizeof p->name, "%.100s, %.180s", sj_s(k, "name", ""), q.name); ok = 1; }
    sj_free(j); free(l.p); free(a.p); if (!ok) { snprintf(g_cf_err, sizeof g_cf_err, "%s", keep); snprintf(g_cf_next, sizeof g_cf_next, "%s", next); } return ok;
}

/* ---- os arquivos do lugar. box: sul, oeste, norte, leste ---- */
typedef struct { char map[1300], relief[4][1300], foot[1300], heights[1300], photos[1300], noheights[80], got[300]; int nrelief, nfoot, nphoto, passed; StB credits, palette, tints, old; } CfFiles;
static int cf_map(const double *b, const char *cache, CfFiles *f) {
    char q[500]; snprintf(q, sizeof q, "[out:xml][timeout:180];(node(%.6f,%.6f,%.6f,%.6f);way(%.6f,%.6f,%.6f,%.6f);relation(%.6f,%.6f,%.6f,%.6f)[type=multipolygon];);(._;>;);out body;", b[0], b[1], b[2], b[3], b[0], b[1], b[2], b[3], b[0], b[1], b[2], b[3]);
    snprintf(f->map, sizeof f->map, "%s/map-%016llx.osm", cache, (unsigned long long)stu_hash(q, strlen(q))); sb_f(&f->credits, "Map: \xc2\xa9 OpenStreetMap contributors, ODbL 1.0 (openstreetmap.org/copyright)\n"); return cf_overpass(q, f->map, "map");
}
static void cf_relief(const double *b, const char *cache, CfFiles *f) {      /* ladrilhos de um grau do modelo de 30 m; no mar nao ha arquivo */
    for (int la = (int)floor(b[0]); la <= (int)floor(b[2]); la++) for (int lo = (int)floor(b[1]); lo <= (int)floor(b[3]); lo++) {
        char n[120], u[500], p[1300]; snprintf(n, sizeof n, "Copernicus_DSM_COG_10_%c%02d_00_%c%03d_00_DEM", la < 0 ? 'S' : 'N', abs(la), lo < 0 ? 'W' : 'E', abs(lo)); snprintf(u, sizeof u, "https://copernicus-dem-30m.s3.amazonaws.com/%s/%s.tif", n, n); snprintf(p, sizeof p, "%s/%s.tif", cache, n);
        if (!cf_have(p) && cf_get(u, p, 900, NULL, NULL)) continue;
        if (f->nrelief < 4) snprintf(f->relief[f->nrelief++], 1300, "%s", p);
    }
    if (f->nrelief) sb_f(&f->credits, "Elevation: produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and (c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved\n");
}
static void cf_quad(double la, double lo, char o[10]) { const int n = 512, x = (int)((lo + 180) / 360 * n), y = (int)((0.5 - asinh(tan(la * M_PI / 180)) / (2 * M_PI)) * n); for (int i = 0; i < 9; i++) o[i] = (char)('0' + (x >> (8 - i) & 1) + 2 * (y >> (8 - i) & 1)); o[9] = 0; }
static void cf_foot(const double *b, const char *cache, CfFiles *f) {      /* contornos vistos do alto: preenchem o que o mapa nao desenhou */
    char key[200]; snprintf(key, sizeof key, "%.5f %.5f %.5f %.5f", b[0], b[1], b[2], b[3]); snprintf(f->foot, sizeof f->foot, "%s/buildings-%016llx.geojsonl", cache, (unsigned long long)stu_hash(key, strlen(key))); struct stat st; const int had = !stat(f->foot, &st);
    if (!had) {
        char idx[1300]; snprintf(idx, sizeof idx, "%s/footprint-tiles.csv", cache); if (!cf_have(idx) && cf_get("https://minedbuildings.z5.web.core.windows.net/global-buildings/dataset-links.csv", idx, 120, NULL, NULL)) { f->foot[0] = 0; return; }
        size_t n; char *s = stu_slurp(idx, &n); StB o = {0}; sb_s(&o, ""); char done[4][10]; int nd = 0, bad = 0;
        for (int c = 0; s && c < 4; c++) {
            char q[10]; cf_quad(b[c & 1 ? 2 : 0], b[c & 2 ? 3 : 1], q); int dup = 0; for (int k = 0; k < nd; k++) dup |= !strcmp(done[k], q); if (dup) continue; snprintf(done[nd++], 10, "%s", q); char pat[16]; snprintf(pat, sizeof pat, ",%s,", q);
            for (const char *l = s; (l = strstr(l, pat)) != NULL;) {      /* uma linha por pais que toca o ladrilho */
                l += strlen(pat); const char *e = strchr(l, ','); char u[700], gz[1300]; if (!e || e - l >= (long)sizeof u) break; snprintf(u, sizeof u, "%.*s", (int)(e - l), l); snprintf(gz, sizeof gz, "%s/footprints-%016llx.csv.gz", cache, (unsigned long long)stu_hash(u, strlen(u))); if (strncmp(u, "https://minedbuildings.z5.web.core.windows.net/", 47)) continue;
                if (!cf_have(gz)) { cf_step("building outlines: %.*s", (int)strcspn(e + 1, ","), e + 1); if (cf_get(u, gz, 3000, NULL, NULL)) { bad = 1; continue; } }
                char cmd[1500], w[1400], *line = NULL; size_t cap = 0; ssize_t k; if (!shq(gz, w, sizeof w)) continue; snprintf(cmd, sizeof cmd, "gzip -dc %s", w); FILE *p = popen(cmd, "r"); if (!p) { bad = 1; continue; }
                while ((k = getline(&line, &cap, p)) > 0) { const char *g = strstr(line, "\"coordinates\""); if (!g || !(g = strpbrk(g, "-0123456789"))) continue; char *e2; const double lo = strtod(g, &e2); while (*e2 == ',' || *e2 == ' ') e2++; const double la = strtod(e2, NULL); if (la > b[0] && la < b[2] && lo > b[1] && lo < b[3]) sb_add(&o, line, (size_t)k); }
                free(line); bad |= pclose(p) != 0;
            }
        }
        free(s); if (!bad) stu_save(f->foot, o.p, o.n); else f->foot[0] = 0; free(o.p); if (bad) return;
    }
    size_t n; char *s = stu_slurp(f->foot, &n); for (char *l = s; l && (l = strchr(l, '\n')); l++) f->nfoot++; free(s); if (f->nfoot) sb_f(&f->credits, "Building outlines: %s\n", CF_CREDIT_MS); else f->foot[0] = 0;
}

/* ---- fotos: so de licenca livre, com autor e licenca anotados ---- */
typedef struct { char file[300], source[40], author[160], license[60], page[400]; double lat, lon, head; int has; uint32_t col[3]; int nc; } CfPhoto;
static void cf_plain(const char *s, char *o, size_t cap) { size_t n = 0; int tag = 0; for (; *s && n + 1 < cap; s++) { if (*s == '<') tag = 1; else if (*s == '>') tag = 0; else if (!tag) o[n++] = (unsigned char)*s < 32 ? ' ' : *s; } o[n] = 0; }
/* cores de fachada de uma foto: a faixa do meio, sem ceu, mato, sombra e asfalto; os tres tons claros que mais aparecem */
static int cf_colors(const char *path, uint32_t col[3]) {
    size_t n; uint8_t *f = (uint8_t *)stu_slurp(path, &n); if (!f) return 0; Img im; char e[200]; memset(&im, 0, sizeof im); const int ok = img_decode(f, n, &im, 0, e, sizeof e); free(f); if (!ok) return 0;
    static double h[24 * 6 * 6][4]; memset(h, 0, sizeof h); double all = 0; const int st = im.w * im.h > 400000 ? 3 : 1;
    for (int y = im.h * 3 / 10; y < im.h * 3 / 4; y += st) for (int x = 0; x < im.w; x += st) {
        const uint8_t *p = im.rgb + ((size_t)y * im.w + x) * 3; const double r = p[0] / 255.0, g = p[1] / 255.0, b = p[2] / 255.0, mx = fmax(r, fmax(g, b)), mn = fmin(r, fmin(g, b)), s = mx > 0 ? (mx - mn) / mx : 0; double hu = 0; if (mx > mn) hu = mx == r ? fmod((g - b) / (mx - mn) + 6, 6) : mx == g ? (b - r) / (mx - mn) + 2 : (r - g) / (mx - mn) + 4; hu *= 60; all++;
        if (mx < 0.5 || (s > 0.18 && hu > 65 && hu < 165) || (s > 0.2 && hu > 185 && hu < 255 && mx > 0.6) || s > 0.75 || (mx > 0.97 && s < 0.03)) continue;
        double *q = h[(int)(hu / 15) % 24 * 36 + (int)fmin(5, s * 8) * 6 + (int)fmin(5, (mx - 0.5) * 12)]; q[0]++; q[1] += p[0]; q[2] += p[1]; q[3] += p[2];
    }
    free(im.rgb); free(im.alpha); int nc = 0; for (; nc < 3; nc++) { int b = 0; for (int i = 1; i < 24 * 36; i++) if (h[i][0] > h[b][0]) b = i; if (h[b][0] < 0.04 * all) break; col[nc] = (uint32_t)(h[b][1] / h[b][0]) << 16 | (uint32_t)(h[b][2] / h[b][0]) << 8 | (uint32_t)(h[b][3] / h[b][0]); h[b][0] = 0; } return nc;
}
static int cf_exif(const char *path, double *la, double *lo) {      /* posicao gravada pela camera num JPEG */
    size_t n; uint8_t *b = (uint8_t *)stu_slurp(path, &n); int ok = 0; if (!b) return 0; size_t t = 0; for (size_t i = 2; i + 12 < n && i < 70000 && b[i] == 0xFF; ) { const size_t l = (size_t)b[i + 2] << 8 | b[i + 3]; if (b[i + 1] == 0xE1 && !memcmp(b + i + 4, "Exif\0", 6)) { t = i + 10; break; } i += 2 + l; }
    if (t && t + 8 < n) { const uint8_t *x = b + t; const size_t N = n - t; const int be = x[0] == 'M';
#define E2(o) ((o) + 2 <= N ? be ? (uint32_t)x[o] << 8 | x[(o) + 1] : (uint32_t)x[(o) + 1] << 8 | x[o] : 0)
#define E4(o) ((size_t)(o) + 4 <= N ? be ? E2(o) << 16 | E2((o) + 2) : E2((o) + 2) << 16 | E2(o) : 0)
        uint32_t d = E4(4), gps = 0; for (uint32_t i = 0, c = E2(d); i < c && i < 200; i++) if (E2(d + 2 + 12 * i) == 0x8825) gps = E4(d + 2 + 12 * i + 8);
        if (gps) { double v[2] = {0, 0}; int got = 0, neg[2] = {0, 0}; for (uint32_t i = 0, c = E2(gps); i < c && i < 60; i++) { const uint32_t en = gps + 2 + 12 * i, tg = E2(en); if ((tg == 1 || tg == 3) && (size_t)en + 9 <= N) neg[tg == 3] = x[en + 8] == 'S' || x[en + 8] == 'W'; if (tg == 2 || tg == 4) { const uint32_t o = E4(en + 8); double s = 0, k = 1; for (int q = 0; q < 3; q++, k /= 60) { const uint32_t dn = E4(o + 8 * (uint32_t)q + 4); if (dn) s += k * E4(o + 8 * (uint32_t)q) / dn; } v[tg == 4] = s; got |= 1 << (tg == 4); } } if (got == 3) { *la = neg[0] ? -v[0] : v[0]; *lo = neg[1] ? -v[1] : v[1]; ok = 1; } }
#undef E2
#undef E4
    }
    free(b); return ok;
}
typedef struct { CfPhoto *p; int n, cap; char dir[1200]; } CfSet;
/* foto do Commons: so serve a de rua ou fachada. Quem diz e o titulo, as categorias e a descricao; na duvida, fica sem foto */
static int cf_word(const char *list, const char *w, size_t n) { if (!n || n > 30) return 0; char k[36]; snprintf(k, sizeof k, " %.*s ", (int)n, w); return strstr(list, k) != NULL; }
static int cf_any(const char *text, const char *list) { static char d[6000]; cf_fold(text, d, sizeof d); for (const char *p = d; *p;) { const size_t n = strcspn(p, " \t\r\n|,.;:()[]{}<>\"'/_-+=!?&#"); if (cf_word(list, p, n)) return 1; p += n; if (*p) p++; } return 0; }
static int cf_street(const char *title, const char *cats, const char *text, const char *date) {
    static const char YES[] = " street streets streetscape road avenue alley lane square plaza building buildings house houses townhouse townhouses facade facades architecture apartment apartments storefront rua ruas avenida travessa beco ladeira largo praca edificio edificios predio predios casa casas casarao casaroes sobrado sobrados fachada fachadas arquitetura arquitectura calle calles edificaciones rue rues place immeuble immeubles maison maisons strasse platz gebaude haus wohnhaus via piazza palazzo edifici straat huis ulica kamienica gata hus ";
    static const char CAT[] = " street streets streetscape streetscapes building buildings house houses townhouse townhouses facade facades architecture apartments storefronts edificios predios casas casarao casaroes sobrados fachadas arquitetura arquitectura edificaciones immeubles maisons wohnhaus palazzi kamienice ";      /* nas categorias nome de rua ou praca so diz onde foi */
    static const char NO[] = " hair cosplay party selfie crowd crowds pride portrait portraits people person persons politician politicians infancia childhood child children crianca criancas retrato pessoas men women man woman protest protests protesto protestos manifestacao manifestacoes manifestacion demonstration demonstrations rally rallies strike greve concert concerts show event events evento eventos festival festivals festa carnival carnaval parade marathon football soccer futebol interior interiors inside indoor indoors museum museums museu exhibition exhibitions exposicao painting paintings pintura drawing drawings map maps mapa plan plans logo logos poster banner advertisement document documents statue statues estatua sculpture sculptures escultura bust busto memorial graffiti mural murals grafite food comida bird birds flower flowers plant plants animal animals cat dog bus buses onibus tram trams train trains metro subway station aerial aerea drone panorama night noite noturna sunset sunrise fire incendio accident ruins demolition construction wikimedia wikipedia wikipedian wikipedians meetup wikisampa band banda election elections president governor mayor prefeito governador senador deputado minister church churches igreja igrejas chapel capela cathedral catedral altar cemetery cemiterio ";
    if (!cf_any(title, YES) && !cf_any(cats, CAT)) return 0;
    if (cf_any(title, NO) || cf_any(cats, NO) || cf_any(text, NO)) return 0;
    for (const char *p = date; *p; p++) if (isdigit((unsigned char)*p)) { const int y = atoi(p); if (y >= 1800 && y < 2200) return y >= 2005; while (isdigit((unsigned char)p[1])) p++; }      /* foto antiga ou sem data nao diz a cor de hoje */
    return 0;
}
static CfPhoto *cf_photo(CfSet *s, const char *url, const char *src, const char *id, double la, double lo) {      /* baixa uma foto; NULL se nao veio */
    char p[1500]; CfPhoto q; memset(&q, 0, sizeof q); snprintf(q.file, sizeof q.file, "%s-%016llx.jpg", src, (unsigned long long)stu_hash(id, strlen(id))); snprintf(p, sizeof p, "%s/%s", s->dir, q.file); if (s->n >= s->cap || strncmp(url, "https://", 8) || (!cf_have(p) && cf_get(url, p, 60, NULL, NULL))) return NULL;
    snprintf(q.source, sizeof q.source, "%s", src); q.lat = la; q.lon = lo; q.has = 1; q.head = -1; q.nc = cf_colors(p, q.col); s->p = realloc(s->p, (size_t)(s->n + 1) * sizeof *s->p); s->p[s->n] = q; return &s->p[s->n++];
}
static int cf_token(char *o, size_t cap) {      /* nunca impresso, nunca gravado */
    const char *e = getenv("MAPILLARY_TOKEN"), *h = getenv("HOME"); if (e && e[0]) snprintf(o, cap, "%s", e); else { char p[600]; snprintf(p, sizeof p, "%s/.config/katana/mapillary.token", h ? h : ""); size_t n; char *s = stu_slurp(p, &n); if (!s) return 0; snprintf(o, cap, "%s", s); free(s); }
    size_t n = strcspn(o, "\r\n \t"); o[n] = 0; for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)o[i]) && !strchr("|_-.", o[i])) return 0; return n > 8;
}
static void cf_photos(const double *b, double la, double lo, double rad, const char *cache, const char *own, CfFiles *f) {
    CfSet s; memset(&s, 0, sizeof s); snprintf(s.dir, sizeof s.dir, "%s/photos", cache); { char x[1300]; snprintf(x, sizeof x, "%s/x", s.dir); mkdir_parents(x); } char u[900], j1[1400], got[300] = ""; const unsigned long long key = stu_hash(b, 32); StJ *j; int n0, asked = 0;
    char keep[400]; snprintf(keep, sizeof keep, "%s", g_cf_err);
    s.cap = 24; snprintf(u, sizeof u, "https://commons.wikimedia.org/w/api.php?action=query&format=json&generator=geosearch&ggscoord=%.6f%%7C%.6f&ggsradius=%.0f&ggslimit=60&ggsnamespace=6&prop=imageinfo%%7Ccoordinates&colimit=60&iiprop=url%%7Cextmetadata%%7Cmime&iiurlwidth=960", la, lo, fmin(10000, fmax(150, rad))); snprintf(j1, sizeof j1, "%s/commons-%016llx.json", s.dir, key);
    if ((j = cf_ask(u, j1, 60, NULL, "Commons")) != NULL) { for (const StJ *p = sj_get(sj_get(j, "query"), "pages") ? sj_get(sj_get(j, "query"), "pages")->kid : NULL; p; p = p->next) {
        const StJ *i = sj_at(sj_get(p, "imageinfo"), 0), *x = sj_get(i, "extmetadata"), *c = sj_at(sj_get(p, "coordinates"), 0); const char *lic = sj_s(sj_get(x, "LicenseShortName"), "value", ""); if (strcmp(sj_s(i, "mime", ""), "image/jpeg") || (strncmp(lic, "CC BY", 5) && strncmp(lic, "CC0", 3) && strncasecmp(lic, "Public domain", 13)) || strstr(lic, "NC") || strstr(lic, "ND")) continue;
        const char *cat = sj_s(sj_get(x, "Categories"), "value", ""), *desc = sj_s(sj_get(x, "ImageDescription"), "value", ""), *date = sj_s(sj_get(x, "DateTimeOriginal"), "value", sj_s(sj_get(x, "DateTime"), "value", "")); asked++;
        if (c && (strcasestr(cat, "heritage monument") || strcasestr(cat, "listed building") || strcasestr(cat, "colonial") || strcasestr(cat, "baroque")) && !strcasestr(cat, "modern")) sb_f(&f->old, "%s[%.6f,%.6f]", f->old.n ? "," : "", sj_d(c, "lat", 0), sj_d(c, "lon", 0));      /* patrimonio fotografado ali: sinal de bairro antigo */
        { char pl[3000]; cf_plain(desc, pl, sizeof pl); if (!cf_street(sj_s(p, "title", ""), cat, pl, date)) continue; }
        CfPhoto *q = cf_photo(&s, sj_s(i, "thumburl", ""), "commons", sj_s(p, "title", ""), c ? sj_d(c, "lat", 0) : la, c ? sj_d(c, "lon", 0) : lo); if (!q) continue; cf_plain(sj_s(sj_get(x, "Artist"), "value", "unknown"), q->author, sizeof q->author); snprintf(q->license, sizeof q->license, "%s", lic); snprintf(q->page, sizeof q->page, "%s", sj_s(i, "descriptionurl", "")); } sj_free(j); }
    snprintf(got + strlen(got), sizeof got - strlen(got), "Commons %d of %d (streets and facades only)", s.n, asked); n0 = s.n; char tk[400];
    if (cf_token(tk, sizeof tk)) {
        char h[500]; snprintf(h, sizeof h, "Authorization: OAuth %s", tk); memset(tk, 0, sizeof tk); s.cap = s.n + 60; const double cx = fmin(0.0045, (b[3] - b[1]) / 2), cy = fmin(0.0045, (b[2] - b[0]) / 2); snprintf(u, sizeof u, "https://graph.mapillary.com/images?fields=id,thumb_1024_url,computed_geometry,geometry,compass_angle,creator&limit=60&bbox=%.6f,%.6f,%.6f,%.6f", lo - cx, la - cy, lo + cx, la + cy); snprintf(j1, sizeof j1, "%s/mapillary-%016llx.json", s.dir, key); remove(j1);      /* os enderecos das fotos vencem: a lista e pedida de novo */
        if ((j = cf_ask(u, j1, 60, h, "Mapillary")) != NULL) { for (const StJ *p = sj_get(j, "data") ? sj_get(j, "data")->kid : NULL; p; p = p->next) { const StJ *g = sj_get(sj_get(p, "computed_geometry") ? sj_get(p, "computed_geometry") : sj_get(p, "geometry"), "coordinates"); const char *id = sj_s(p, "id", ""); CfPhoto *q = g ? cf_photo(&s, sj_s(p, "thumb_1024_url", ""), "mapillary", id, sj_at(g, 1)->n, sj_at(g, 0)->n) : NULL; if (!q) continue; q->head = sj_d(p, "compass_angle", -1); snprintf(q->author, sizeof q->author, "%s", sj_s(sj_get(p, "creator"), "username", "Mapillary contributor")); snprintf(q->license, sizeof q->license, "CC BY-SA 4.0"); snprintf(q->page, sizeof q->page, "https://www.mapillary.com/app/?pKey=%s", id); } sj_free(j); }
        remove(j1); memset(h, 0, sizeof h); snprintf(got + strlen(got), sizeof got - strlen(got), ", Mapillary %d", s.n - n0); n0 = s.n;
    } else snprintf(got + strlen(got), sizeof got - strlen(got), ", Mapillary not asked (no token)");
    s.cap = s.n + 30; snprintf(u, sizeof u, "https://api.panoramax.xyz/api/search?limit=30&bbox=%.6f,%.6f,%.6f,%.6f", b[1], b[0], b[3], b[2]); snprintf(j1, sizeof j1, "%s/panoramax-%016llx.json", s.dir, key);
    if ((j = cf_ask(u, j1, 60, NULL, "Panoramax")) != NULL) { for (const StJ *p = sj_get(j, "features") ? sj_get(j, "features")->kid : NULL; p; p = p->next) { const StJ *g = sj_get(sj_get(p, "geometry"), "coordinates"), *pr = sj_get(p, "properties"); const char *lic = sj_s(pr, "license", ""); if (sj_len(g) < 2 || (strncasecmp(lic, "CC-BY", 5) && strncasecmp(lic, "etalab", 6)) || strstr(lic, "NC")) continue; CfPhoto *q = cf_photo(&s, sj_s(sj_get(sj_get(p, "assets"), "sd"), "href", ""), "panoramax", sj_s(p, "id", ""), sj_at(g, 1)->n, sj_at(g, 0)->n); if (!q) continue; q->head = sj_d(pr, "view:azimuth", -1); snprintf(q->author, sizeof q->author, "%s", sj_s(sj_at(sj_get(p, "providers"), 0), "name", "Panoramax contributor")); snprintf(q->license, sizeof q->license, "%s", lic); snprintf(q->page, sizeof q->page, "https://api.panoramax.xyz/?pic=%s", sj_s(p, "id", "")); } sj_free(j); }
    snprintf(got + strlen(got), sizeof got - strlen(got), ", Panoramax %d", s.n - n0); n0 = s.n; s.cap = s.n + 30; snprintf(u, sizeof u, "https://api.openstreetcam.org/2.0/photo/?lat=%.6f&lng=%.6f&zoomLevel=17&radius=%.0f&itemsPerPage=30", la, lo, fmin(500, rad)); snprintf(j1, sizeof j1, "%s/kartaview-%016llx.json", s.dir, key);
    if ((j = cf_ask(u, j1, 60, NULL, "KartaView")) != NULL) { const StJ *d = sj_get(sj_get(j, "result"), "data"); for (const StJ *p = d && d->t == SJ_ARR ? d->kid : NULL; p; p = p->next) { const double pl = atof(sj_s(p, "lat", "0")), pn = atof(sj_s(p, "lng", "0")); if (pl < b[0] || pl > b[2] || pn < b[1] || pn > b[3]) continue; CfPhoto *q = cf_photo(&s, sj_s(p, "fileurlLTh", sj_s(p, "fileurlProc", "")), "kartaview", sj_s(p, "id", ""), pl, pn); if (!q) continue; q->head = atof(sj_s(p, "heading", "-1")); snprintf(q->author, sizeof q->author, "KartaView contributor"); snprintf(q->license, sizeof q->license, "CC BY-SA 4.0"); snprintf(q->page, sizeof q->page, "https://kartaview.org/map/@%.6f,%.6f,18z", pl, pn); } sj_free(j); }
    snprintf(got + strlen(got), sizeof got - strlen(got), ", KartaView %d", s.n - n0); n0 = s.n;
    if (own && own[0]) {      /* as do usuario: ficam onde estao */
        DIR *d = opendir(own); for (struct dirent *e; d && (e = readdir(d)) && s.n < n0 + 400;) { const char *x = strrchr(e->d_name, '.'); if (!x || (strcasecmp(x, ".jpg") && strcasecmp(x, ".jpeg") && strcasecmp(x, ".png")) || strlen(e->d_name) >= 300) continue; char p[1600]; snprintf(p, sizeof p, "%.1200s/%.299s", own, e->d_name); CfPhoto q; memset(&q, 0, sizeof q); snprintf(q.file, sizeof q.file, "%s", e->d_name); snprintf(q.source, sizeof q.source, "yours"); q.head = -1; q.has = cf_exif(p, &q.lat, &q.lon); q.nc = cf_colors(p, q.col); if (!q.nc) continue; s.p = realloc(s.p, (size_t)(s.n + 1) * sizeof *s.p); s.p[s.n++] = q; }
        if (d) closedir(d); snprintf(got + strlen(got), sizeof got - strlen(got), ", yours %d", s.n - n0);
    }
    snprintf(g_cf_err, sizeof g_cf_err, "%s", keep); snprintf(f->got, sizeof f->got, "%s", got); if (g_cf_talk) cf_step("photos: %s", got); f->nphoto = s.n; StB o = {0}; sb_s(&o, "["); int np = 0, nt = 0, nc = 0, good = 0; for (int i = 0; i < s.n; i++) good += s.p[i].nc > 0;
    for (int i = 0; i < s.n; i++) {
        const CfPhoto *q = &s.p[i]; sb_s(&o, i ? ",\n" : "\n"); sb_s(&o, "{\"file\":"); sj_quote(&o, q->file); sb_f(&o, ",\"source\":\"%s\",\"author\":", q->source); sj_quote(&o, q->author); sb_s(&o, ",\"license\":"); sj_quote(&o, q->license); sb_s(&o, ",\"page\":"); sj_quote(&o, q->page); if (q->has) sb_f(&o, ",\"at\":[%.6f,%.6f]", q->lat, q->lon); if (q->head >= 0) sb_f(&o, ",\"heading\":%.1f", q->head); sb_s(&o, ",\"colors\":["); for (int k = 0; k < q->nc; k++) sb_f(&o, "%s\"#%06x\"", k ? "," : "", q->col[k]); sb_s(&o, "]}");
        if (good > 3) for (int k = 0; k < q->nc && np < 200; k++) { sb_f(&f->palette, "%s\"#%06x\"", np++ ? "," : "", q->col[k]); } if (q->has && q->nc && q->head >= 0) sb_f(&f->tints, "%s[%.6f,%.6f,\"#%06x\",%.1f]", nt++ ? "," : "", q->lat, q->lon, q->col[0], q->head); if (strcmp(q->source, "yours")) { if (!nc++) sb_s(&f->credits, "Photos used to choose colours:\n"); sb_f(&f->credits, "  %s, %s, %s\n", q->author, q->license, q->page); }
    }
    sb_s(&o, "\n]\n"); snprintf(f->photos, sizeof f->photos, "%s/list-%016llx.json", s.dir, key); stu_save(f->photos, o.p, o.n); free(o.p); free(s.p);
}
