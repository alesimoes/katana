/* ---------- studio/city/cmd.c: um comando do nome do lugar a cidade pronta (docs/studio/city.md) ----------
 *   katana studio city "<bairro, cidade, pais>" -o pasta
 *   katana studio city find "<cidade>"                      um JSON: nome, pais, centro, tamanho, bairros
 *   katana studio city make saida.glb @pedido.json           {"place","size":[x,0,z],"center":[lat,lon],"cache","photos","previews","seed"} e as chaves do citymap
 *   katana studio city fetch "<lugar>" -o pasta [--photos]   so baixa: mapa, relevo, contornos, alturas, fotos, estabelecimentos, creditos
 *   katana studio city shot cidade.glb foto.png x y z x y z  fotografa um ponto: de onde, para onde */
#define CF_STEP(...) do { if (g_cf_talk) cf_step(__VA_ARGS__); } while (0)

/* ---- previas: escolhe sozinho de onde olhar ---- */
typedef struct { TqV eye, at; float fov, sun; double score; char what[160]; } CphView;
static int cph_views(const MtlGlb *g, CphView *v, int want) {
    const MtlJ *mp = mtl_jget(mtl_jget(g->j, "extras"), "map"), *bs = mtl_jget(mp, "buildings"); const double hx = mtl_jval(mtl_jat(mtl_jget(mp, "size"), 0), 1e6) / 2, hz = mtl_jval(mtl_jat(mtl_jget(mp, "size"), 1), 1e6) / 2; int nb = 0, n = 0; double (*b)[4] = mtl_alloc((size_t)(mtl_jlen(bs) + 1) * sizeof *b);
    for (const MtlJ *q = bs ? bs->c : NULL; q; q = q->next) { const MtlJ *a = mtl_jget(q, "at"); b[nb][0] = mtl_jval(mtl_jat(a, 0), 0); b[nb][1] = mtl_jval(mtl_jat(a, 2), 0); b[nb][2] = mtl_jnum(q, "height", 4); b[nb++][3] = mtl_jget(q, "way") || mtl_jget(q, "relation"); }
    for (int k = 0; k < want; k++) {
        CphView best; memset(&best, 0, sizeof best); best.score = -1;
        MTL_FOR(s, mp, "streets") {
            static const char *const NO[] = {"footway", "steps", "path", "service", "track", "motorway", "cycleway", "corridor", "motorway_link", "trunk"};
            const MtlJ *ln = mtl_jget(s, "line"), *cl = mtl_jget(s, "class"), *br = mtl_jget(s, "bridge"); int m = 0, no = 0; double p[600][3]; for (const MtlJ *q = ln ? ln->c : NULL; q && m < 600; q = q->next) { p[m][0] = mtl_jval(q, 0); q = q->next; if (!q) break; p[m][1] = mtl_jval(q, 0); q = q->next; if (!q) break; p[m++][2] = mtl_jval(q, 0); }
            for (size_t i = 0; cl && i < sizeof NO / sizeof *NO; i++) no |= mtl_streq(cl, NO[i]);
            if (m < 2 || !cl || no || (br && br->s && !strcmp(br->s, "true"))) continue;
            const double w = mtl_jnum(s, "width", 6); double tot = 0, len = 0; for (int i = 1; i < m; i++) len += hypot(p[i][0] - p[i - 1][0], p[i][2] - p[i - 1][2]); if (len < 45) continue;
            for (tot = 3; tot + 34 < len; tot += 7) for (int back = 0; back < 2; back++) {
                double at[2][3] = {{0}}, wn[2] = {back ? len - tot : tot, back ? len - tot - 30 : tot + 30}; for (int e = 0; e < 2; e++) { double a = 0; for (int i = 1; i < m; i++) { const double L = hypot(p[i][0] - p[i - 1][0], p[i][2] - p[i - 1][2]); if (a + L >= wn[e] || i == m - 1) { const double t = L > 0 ? fmin(1, (wn[e] - a) / L) : 0; for (int c = 0; c < 3; c++) at[e][c] = p[i - 1][c] + (p[i][c] - p[i - 1][c]) * t; break; } a += L; } }
                double ux = at[1][0] - at[0][0], uz = at[1][2] - at[0][2]; const double L = hypot(ux, uz); if (L < 20 || fabs(at[0][0]) > hx - 3 || fabs(at[0][2]) > hz - 3 || fabs(at[1][0]) > hx - 20 || fabs(at[1][2]) > hz - 20) continue; ux /= L; uz /= L; double sd[2] = {0, 0}, real = 0;
                for (int i = 0; i < nb; i++) { const double dx = b[i][0] - at[0][0], dz = b[i][1] - at[0][2], al = dx * ux + dz * uz, ac = dz * ux - dx * uz; if (al > 4 && al < 55 && fabs(ac) < 22 && fabs(ac) > w / 2) { sd[ac > 0] += fmin(2, b[i][2] / 4); real += b[i][3]; } }
                double sc = fmin(9, fmin(sd[0], sd[1])) * 2 + fmin(12, sd[0] + sd[1]) + fmin(2, real * 0.3) - fabs(at[1][1] - at[0][1]) * 0.25 - hypot(at[0][0], at[0][2]) * 0.004; for (int i = 0; i < k; i++) if (hypot(v[i].eye.x - at[0][0], v[i].eye.z - at[0][2]) < 60) sc = -1;
                if (sc <= best.score) continue;
                const double o = fmin(w / 2 - 0.7, 2.6), side = back ? 1 : -1; best.score = sc; best.eye = tq_v((float)(at[0][0] - uz * o * side), (float)(at[0][1] + 1.62), (float)(at[0][2] + ux * o * side)); best.at = tq_v((float)(at[1][0] + uz * 2.5 * side), (float)(at[1][1] + 2.1), (float)(at[1][2] - ux * 2.5 * side)); best.fov = 52;
                /* sol por tras e de lado, na fachada para onde se olha */
                const double sx = -ux * 0.75 - uz * side * 0.66, sz = -uz * 0.75 + ux * side * 0.66; best.sun = (float)(atan2(sx, sz) * 180 / M_PI); const MtlJ *nm = mtl_jget(s, "name"); snprintf(best.what, sizeof best.what, "%s", nm && nm->s ? nm->s : "");
            }
        }
        if (best.score < 0) break;
        v[n++] = best;
    }
    return n;
}
/* do alto, de lado: cabe o lugar inteiro */
static int cph_above(const MtlGlb *g, CphView *o) {
    double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9}, y = 0; int c = 0; MTL_FOR(q, mtl_jget(mtl_jget(g->j, "extras"), "map"), "buildings") { const MtlJ *a = mtl_jget(q, "at"); const double x = mtl_jval(mtl_jat(a, 0), 0), z = mtl_jval(mtl_jat(a, 2), 0); lo[0] = fmin(lo[0], x); hi[0] = fmax(hi[0], x); lo[1] = fmin(lo[1], z); hi[1] = fmax(hi[1], z); y += mtl_jval(mtl_jat(a, 1), 0); c++; }
    if (!c) return 0;
    const double R = fmin(260, fmax(60, 0.5 * fmax(hi[0] - lo[0], hi[1] - lo[1]))); memset(o, 0, sizeof *o); o->at = tq_v(0, (float)(y / c), 0); o->eye = tq_v((float)(0.55 * R), (float)(y / c + 0.55 * R), (float)(0.95 * R)); o->fov = 46; o->sun = 60; snprintf(o->what, sizeof o->what, "from above"); return 1;
}
/* n fotos (a ultima do alto) em base-1.png, base-2.png, ...; devolve quantas gravou */
static int cph_shots(const char *glb, const char *base, int n, int w, int h, int spp) {
    pthread_mutex_lock(&g_mtl_mx); static MtlGlb g; static CphView v[9]; volatile int made = 0; memset(&g, 0, sizeof g); g_mtl_jmp_on = 1; if (n > 8) n = 8;
    if (!setjmp(g_mtl_jmp) && mtl_glb_read(glb, &g)) {
        const int road = n > 1 ? n - 1 : n, nv = cph_views(&g, v, road < 5 ? road + 3 : 8); CphView up; int left = n; char p[1400]; g_cph_try = 1;      /* candidatas a mais: a que estiver tapada da lugar a seguinte */
        for (int i = 0; i < nv && made < road; i++) { snprintf(p, sizeof p, "%s-%d.png", base, made + 1); CF_STEP("preview %d of %d: %s", made + 1, n, v[i].what[0] ? v[i].what : "street"); if (cph_photo(&g, v[i].eye, v[i].at, v[i].fov, w, h, spp, 40, v[i].sun, .8f, p)) { made++; left--; } else CF_STEP("preview %d: the view is blocked, trying another street", made + 1); }
        g_cph_try = 0; if (left > 0 && cph_above(&g, &up)) { snprintf(p, sizeof p, "%s-%d.png", base, made + 1); CF_STEP("preview %d of %d: from above", made + 1, n); if (cph_photo(&g, up.eye, up.at, up.fov, w, h, spp, 40, up.sun, .8f, p)) made++; }
    }
    if (!made && g_mtl_err[0]) CF_STEP("no previews: %s", g_mtl_err);
    g_cph_try = 0; g_mtl_jmp_on = 0; cph_free(); cy_free(&g.bin); mtl_drop(); mtl_free_all(); pthread_mutex_unlock(&g_mtl_mx); return made;
}
static int cph_places(const char *glb, const char *out) {      /* a lista do que tem nome: o que o jogo usa e o que o usuario confere */
    size_t n; char *s = stu_slurp(glb, &n); if (!s || n < 20) { free(s); return 0; } uint32_t jl; memcpy(&jl, s + 12, 4); if (jl > n - 20) jl = (uint32_t)(n - 20); char e[200]; StJ *j = sj_parse(s + 20, jl, e, sizeof e); free(s); const StJ *p = sj_get(sj_get(sj_get(j, "extras"), "map"), "places"); const int k = (int)sj_len(p); if (p) { StB b = {0}; sj_write(&b, p, 1); stu_save(out, b.p, b.n); free(b.p); } sj_free(j); return k;
}
/* ---- o que o lugar precisa, baixado ---- */
typedef struct { CfPlace p; CfFiles f; double la, lo, sx, sz; char cache[1200]; StB spec; } CfJob;
static void cf_job_free(CfJob *J) { free(J->f.credits.p); free(J->f.palette.p); free(J->f.tints.p); free(J->f.old.p); free(J->spec.p); }
static int cf_bring(const StJ *j, const double *size, const char *cache, int shots, CfJob *J) {      /* 1 = ok; senao g_cf_err. spec: o pedido para city_make */
    memset(J, 0, sizeof *J); g_cf_err[0] = g_cf_next[0] = 0; const char *place = sj_s(j, "place", ""); const StJ *c = sj_get(j, "center"); snprintf(J->cache, sizeof J->cache, "%.1190s", cache); { char x[1210]; snprintf(x, sizeof x, "%s/x", J->cache); mkdir_parents(x); }
    if (sj_len(c) == 2) { J->la = sj_at(c, 0)->n; J->lo = sj_at(c, 1)->n; snprintf(J->p.name, sizeof J->p.name, "%.290s", place); } else { CF_STEP("place: %s", place); if (!cf_where(place, J->cache, &J->p)) return 0; J->la = J->p.lat; J->lo = J->p.lon; }
    const double la = J->la, lo = J->lo; if (!(la > -85 && la < 85 && lo >= -180 && lo <= 180)) return cf_fail("use \"center\":[latitude, longitude]", "center: must be [latitude, longitude]");
    if (!J->p.cc[0]) cf_country(la, lo, J->cache, J->p.cc);
    J->sx = size[0] > 0 ? size[0] : 300; J->sz = size[2] > 0 ? size[2] : 300; if (J->sx < 40 || J->sz < 40 || J->sx > 2000 || J->sz > 2000) return cf_fail("use \"size\":[400,0,400]", "size: a real place goes from 40 to 2000 m in x and z");
    const double my = 111200, mx = my * cos(la * M_PI / 180), gx = J->sx / 2 + 200, gz = J->sz / 2 + 200, box[4] = {la - gz / my, lo - gx / mx, la + gz / my, lo + gx / mx}; CfFiles *f = &J->f; char e[200];
    CF_STEP("map: OpenStreetMap, %.0f x %.0f m", 2 * gx, 2 * gz); if (!cf_map(box, J->cache, f)) return 0;
    CF_STEP("relief: Copernicus 30 m"); cf_relief(box, J->cache, f); if (sj_d(j, "outlines", 1) != 0) { CF_STEP("building outlines: open footprints"); cf_foot(box, J->cache, f); CF_STEP("building heights: measured from above"); cf_heights(box, J->cache, f); if (f->noheights[0]) CF_STEP("building heights: %s", f->noheights); }
    if (shots) { CF_STEP("photos: free licences"); cf_photos(box, la, lo, fmax(J->sx, J->sz) / 2 + 100, J->cache, shots > 1 ? NULL : sj_s(j, "photos", NULL), f); }
    StJ *q = sj_copy(j); static const char *const DROP[] = {"place", "cache", "photos", "previews", "outlines", "center", "op", "out", "size"}; for (size_t i = 0; i < sizeof DROP / sizeof *DROP; i++) sj_del(q, DROP[i]);
    StB t = {0}; sb_s(&t, "{\"map\":"); sj_quote(&t, f->map); if (f->nrelief) { sb_s(&t, ",\"relief\":["); for (int i = 0; i < f->nrelief; i++) { if (i) sb_s(&t, ","); sj_quote(&t, f->relief[i]); } sb_s(&t, "]"); } if (f->foot[0]) { sb_s(&t, ",\"footprints\":"); sj_quote(&t, f->foot); } if (f->heights[0]) { sb_s(&t, ",\"heights\":"); sj_quote(&t, f->heights); } if (strlen(J->p.cc) == 2) sb_f(&t, ",\"country\":\"%s\"", J->p.cc);
    sb_f(&t, ",\"center\":[%.7f,%.7f],\"size\":[%.0f,0,%.0f]", la, lo, J->sx, J->sz); const struct { const char *k; const StB *b; } L[3] = {{"palette", &f->palette}, {"tints", &f->tints}, {"old", &f->old}}; for (int i = 0; i < 3; i++) if (L[i].b->n) { sb_f(&t, ",\"%s\":[", L[i].k); sb_add(&t, L[i].b->p, L[i].b->n); sb_s(&t, "]"); } sb_s(&t, "}");
    StJ *x = sj_parse(t.p, t.n, e, sizeof e); sj_merge(x, q); sj_write(&J->spec, x, 0); free(t.p); sj_free(x); sj_free(q); return 1;
}
static void cf_credits(const CfJob *J, const char *path) { StB b = {0}; sb_f(&b, "%s\n%.6f, %.6f\n\nShow these credits with the game:\n", J->p.name, J->la, J->lo); sb_add(&b, J->f.credits.p, J->f.credits.n); stu_save(path, b.p, b.n); free(b.p); }
static StJ *cf_spec(const StAsk *ask, StGot *got) {      /* o pedido conferido, ou NULL com o erro em got */
    memset(got, 0, sizeof *got); char e[200]; const char *sp = ask->spec && ask->spec[0] ? ask->spec : "{}"; StJ *j = sj_parse(sp, strlen(sp), e, sizeof e);
    if (!j || j->t != SJ_OBJ) { sj_free(j); snprintf(got->error, sizeof got->error, "the description is not a JSON object"); snprintf(got->next, sizeof got->next, "write {\"place\":\"<neighbourhood, city, country>\"}"); return NULL; }
    if (!sj_get(j, "map") && !sj_s(j, "place", "")[0] && sj_len(sj_get(j, "center")) != 2) { sj_free(j); snprintf(got->error, sizeof got->error, "place: say which place"); snprintf(got->next, sizeof got->next, "write \"place\":\"<neighbourhood, city, country>\""); return NULL; }
    return j;
}
static int cf_bad(StGot *got) { got->note[0] = 0; snprintf(got->error, sizeof got->error, "%.290s", g_cf_err[0] ? g_cf_err : "the place could not be made"); snprintf(got->next, sizeof got->next, "%.190s", g_cf_next[0] ? g_cf_next : "ask again"); return 0; }
/* o pedido inteiro. 1 = gravou */
static int cf_tool(const StAsk *ask, StGot *got) {
    StJ *j = cf_spec(ask, got); if (!j) return 0;
    char dir[1100], cache[1200], base[1200], o[1300]; snprintf(dir, sizeof dir, "%.1000s", ask->out); char *sl = strrchr(dir, '/'); if (sl) *sl = 0; else snprintf(dir, sizeof dir, "."); snprintf(base, sizeof base, "%.1100s", ask->out); { char *d = strrchr(base, '.'); if (d && !strchr(d, '/')) *d = 0; }
    int want = (int)sj_d(j, "previews", 0); if (want > 6) want = 6;
    if (sj_get(j, "map")) {      /* arquivos do usuario, ou a pasta de um fetch */
        const char *cr = sj_s(j, "credits", NULL); CF_STEP("model: streets, buildings, plants, street details"); const int ok = ct_city_dress(ask, got); if (ok) { snprintf(o, sizeof o, "%s-places.json", base); cph_places(ask->out, o); if (cr) { size_t n; char *s = stu_slurp(cr, &n); if (s) { snprintf(o, sizeof o, "%s-credits.txt", base); stu_save(o, s, n); free(s); } } if (want > 0) cph_shots(ask->out, base, want, 1280, 720, 96); }
        sj_free(j); return ok;
    }
    { const char *k = sj_s(j, "cache", NULL); if (k && k[0]) snprintf(cache, sizeof cache, "%.1100s", k); else snprintf(cache, sizeof cache, "%s/cache", dir); }
    CfJob J; int ok = cf_bring(j, ask->size, cache, 1, &J);
    if (ok) {
        char e[200]; StJ *x = sj_parse(J.spec.p, J.spec.n, e, sizeof e); sj_set(x, "plants", sj_str(cache)); StB s = {0}; sj_write(&s, x, 0); sj_free(x); StAsk a = *ask; a.kind = "citymap"; a.spec = s.p; a.size[0] = J.sx; a.size[2] = J.sz; CF_STEP("model: streets, buildings, plants, street details"); ok = ct_city_dress(&a, got); free(s.p);
        if (!ok) { snprintf(g_cf_err, sizeof g_cf_err, "%s", got->error); snprintf(g_cf_next, sizeof g_cf_next, "%s", got->next); }
    }
    if (ok) {
        snprintf(o, sizeof o, "%s-places.json", base); const int np = cph_places(ask->out, o); snprintf(o, sizeof o, "%s-credits.txt", base); cf_credits(&J, o); CF_STEP("written: %s-places.json, %s-credits.txt", base, base);
        const int made = want > 0 ? cph_shots(ask->out, base, want, 1280, 720, 96) : 0; char tail[400]; const char *bn = strrchr(base, '/'); bn = bn ? bn + 1 : base; snprintf(tail, sizeof tail, "\n%.90s; %d named places, %d photos%s; beside the file: %.60s-places.json, %.60s-credits.txt", J.p.name, np, J.f.nphoto, J.f.nrelief ? "" : ", no relief here", bn, bn); if (made) { const size_t k = strlen(tail); snprintf(tail + k, sizeof tail - k, ", %.60s-1.png to -%d.png", bn, made); }
        const size_t r = sizeof got->note - strlen(tail) - 1; if (strlen(got->note) > r) got->note[r] = 0; strcat(got->note, tail);
    } else cf_bad(got);
    cf_job_free(&J); sj_free(j); return ok;
}
/* ---- fetch: a pasta com tudo do lugar, sem modelar ---- */
static int cf_copy(const char *from, const char *to) {
    remove(to); if (!link(from, to)) return 1;      /* mesmo disco: nao gasta espaco */
    FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL; static char q[1 << 16]; size_t n; int ok = a && b; while (ok && (n = fread(q, 1, sizeof q, a)) > 0) ok = fwrite(q, 1, n, b) == n; if (a) fclose(a); if (b) ok &= !fclose(b); if (!ok) remove(to); return ok;
}
static void cf_size(StB *o, const char *what, const char *path, const char *name, const char *more) { struct stat s; if (stat(path, &s)) return; const double k = (double)s.st_size / 1024; sb_f(o, "  %-9s %s, ", what, name); if (k >= 1024) sb_f(o, "%.1f MB", k / 1024); else sb_f(o, "%.0f KB", k); sb_f(o, "%s%s\n", more[0] ? ", " : "", more); }
/* ask->out: a pasta. o: o relato */
static int cf_fetch(const StAsk *ask, const char *cache, int photos, StB *o, StGot *got) {
    StJ *j = cf_spec(ask, got); if (!j) return 0;
    char dir[1100], real[4200], p[1500], n[300]; snprintf(dir, sizeof dir, "%.1000s", ask->out); { size_t k = strlen(dir); while (k > 1 && dir[k - 1] == '/') dir[--k] = 0; } snprintf(p, sizeof p, "%s/photos/x", dir); mkdir_parents(p); if (!realpath(dir, real) || strlen(real) > 1000) { sj_free(j); cf_fail("give another folder", "%.200s: this folder cannot be used", dir); return cf_bad(got); }
    CfJob J; if (!cf_bring(j, ask->size, cache, photos ? 2 : 0, &J)) { cf_job_free(&J); sj_free(j); return cf_bad(got); }
    CfFiles *f = &J.f; StB miss = {0}; char e[200]; StJ *x = sj_parse(J.spec.p, J.spec.n, e, sizeof e); int bad = 0; sb_f(o, "%s: %.0f x %.0f m at %.5f,%.5f, in %s\n", J.p.name, J.sx, J.sz, J.la, J.lo, dir);
#define PUT_(what, from, name, key, more) do { snprintf(p, sizeof p, "%s/%s", real, name); if (cf_copy(from, p)) { if (key[0]) sj_set(x, key, sj_str(p)); cf_size(o, what, p, name, more); } else bad = 1; } while (0)
    PUT_("map", f->map, "map.osm", "map", "");
    if (f->nrelief) { StJ *l = sj_new(SJ_ARR); for (int i = 0; i < f->nrelief; i++) { const char *b = strrchr(f->relief[i], '/') + 1; PUT_("relief", f->relief[i], b, "", ""); sj_push(l, sj_str(p)); } sj_set(x, "relief", l); } else sb_s(&miss, "  relief: no file for this place (sea, or no answer); the ground will be flat\n");
    if (f->foot[0]) { snprintf(n, sizeof n, "%d buildings", f->nfoot); PUT_("outlines", f->foot, "outlines.geojsonl", "footprints", n); } else sb_s(&miss, "  outlines: none here\n");
    if (f->heights[0]) PUT_("heights", f->heights, "heights.tif", "heights", "1 m per pixel"); else sb_f(&miss, "  heights: %s; heights come from the map and from rules\n", f->noheights[0] ? f->noheights : "not asked");
    snprintf(p, sizeof p, "%s/places.json", real); e[0] = 0; const int np = city_places(f->map, J.la, J.lo, J.sx, J.sz, p, e, sizeof e); if (np >= 0) { snprintf(n, sizeof n, "%d named shops, services and buildings", np); cf_size(o, "places", p, "places.json", n); } else { sb_f(&miss, "  places: %s\n", e); } if (!np) sb_s(&miss, "  places: the map has no named shop or service here\n");
    if (photos) {
        int k = 0; StJ *l = f->photos[0] ? cf_json(f->photos) : NULL; for (const StJ *q = l ? l->kid : NULL; q; q = q->next) { const char *nm = sj_s(q, "file", ""); char a[1700]; snprintf(a, sizeof a, "%s/photos/%s", J.cache, nm); snprintf(p, sizeof p, "%s/photos/%s", real, nm); k += nm[0] && !strchr(nm, '/') && cf_copy(a, p); } sj_free(l);
        if (k) { snprintf(p, sizeof p, "%s/photos/list.json", real); cf_copy(f->photos, p); cf_size(o, "photos", p, "photos/list.json", f->got); sb_f(o, "            %d pictures in photos/\n", k); } else sb_f(&miss, "  photos: none that fits (%s)\n", f->got); if (strstr(f->got, "no token")) sb_s(&miss, "  Mapillary: needs the free token of the user in MAPILLARY_TOKEN or ~/.config/katana/mapillary.token\n");
    } else sb_s(&miss, "  photos: not asked\n");
    snprintf(p, sizeof p, "%s/credits.txt", real); cf_credits(&J, p); sj_set(x, "credits", sj_str(p)); cf_size(o, "credits", p, "credits.txt", "show them with the game");
    { StB s = {0}; sj_write(&s, x, 1); snprintf(p, sizeof p, "%s/request.json", real); bad |= !stu_save(p, s.p, s.n); free(s.p); }
    if (miss.n) { sb_s(o, "missing:\n"); sb_add(o, miss.p, miss.n); } sb_f(o, "next: katana studio city make %s/city.glb @%s/request.json\n", dir, dir);
#undef PUT_
    free(miss.p); sj_free(x); cf_job_free(&J); sj_free(j); if (bad) { cf_fail("free some disk space and ask again", "%.200s: the disk did not take all the files", dir); return cf_bad(got); } return 1;
}
static int cf_say(const StGot *g, int ok) { if (ok) printf("%s\n", g->note); else printf("error: %s. Next: %s\n", g->error, g->next); return !ok; }
static int cf_nope(void) { printf("error: %s. Next: %s\n", g_cf_err, g_cf_next); return 1; }
static int cf_cmd(int argc, char **argv) {      /* argv[1]: a primeira palavra depois de city */
    static const char H[] = "katana studio city \"<place>\" [--area <name>] [--size x,z] [--photos folder] [--previews n] [-o folder]\n   any city: downloads its map, relief, building outlines and free photos, models it and photographs it\nkatana studio city find \"<place>\"\nkatana studio city fetch \"<place>\" -o <folder> [--size x,z] [--photos]\n   only downloads: map, relief, outlines, heights, named places, credits and, with --photos, free photos of streets and facades\nkatana studio city make <out.glb> @request.json\nkatana studio city shot <city.glb> <out.png> <from x y z> <to x y z> [sun azimuth] [paths per pixel]\n"; const char *v = argc > 1 ? argv[1] : ""; StGot g; memset(&g, 0, sizeof g);
    const char *hm = getenv("XDG_CACHE_HOME"), *h0 = getenv("HOME"); char cd[1100]; if (hm && hm[0]) snprintf(cd, sizeof cd, "%.1000s/katana/city", hm); else snprintf(cd, sizeof cd, "%.1000s/.cache/katana/city", h0 ? h0 : ".");
    if (!v[0] || !strcmp(v, "help") || !strcmp(v, "--help")) { fputs(H, stdout); return 0; }
    if (!strcmp(v, "find")) {
        CfPlace p; char x[1200]; snprintf(x, sizeof x, "%s/x", cd); mkdir_parents(x); if (argc < 3) { printf("error: find: give the name of the place. Next: katana studio city find \"<city, country>\"\n"); return 1; }
        if (!cf_where(argv[2], cd, &p)) return cf_nope();
        StB b = {0}, a = {0}; const double my = 111200, mx = my * cos(p.lat * M_PI / 180); if (!cf_areas(&p, cd, &a)) return cf_nope();
        sb_s(&b, "{\"name\":"); sj_quote(&b, p.name); sb_f(&b, ",\"country\":\"%s\",\"center\":[%.6f,%.6f],\"size\":[%.0f,%.0f],\"areas\":[", p.cc, p.lat, p.lon, (p.bb[3] - p.bb[2]) * mx, (p.bb[1] - p.bb[0]) * my); if (a.n) sb_add(&b, a.p, a.n); sb_s(&b, "]}"); puts(b.p); free(a.p); free(b.p); return 0;
    }
    if (!strcmp(v, "shot")) {
        if (argc < 10) { fputs(H, stdout); return 2; } float q[6]; for (int i = 0; i < 6; i++) q[i] = (float)atof(argv[4 + i]); static MtlGlb m; volatile int ok = 0; pthread_mutex_lock(&g_mtl_mx); g_mtl_jmp_on = 1;
        if (!setjmp(g_mtl_jmp) && mtl_glb_read(argv[2], &m)) ok = cph_photo(&m, tq_v(q[0], q[1], q[2]), tq_v(q[3], q[4], q[5]), 52, 1280, 720, argc > 11 ? atoi(argv[11]) : 64, 40, argc > 10 ? (float)atof(argv[10]) : 60, .8f, argv[3]);
        g_mtl_jmp_on = 0; cph_free(); cy_free(&m.bin); if (!ok) printf("error: %s. Next: give a .glb made by katana studio city\n", g_mtl_err[0] ? g_mtl_err : "nothing to photograph"); mtl_drop(); mtl_free_all(); pthread_mutex_unlock(&g_mtl_mx); return !ok;
    }
    g_cf_talk = 1;
    if (!strcmp(v, "make")) {
        if (argc < 4) { printf("error: make: give the output and the request. Next: katana studio city make out.glb @request.json\n"); return 1; } char e[200] = "", *s; size_t n; if (argv[3][0] == '@') { s = stu_slurp(argv[3] + 1, &n); if (!s) { printf("error: cannot read %s. Next: write the request there\n", argv[3] + 1); return 1; } } else { s = sj_dup(argv[3]); n = strlen(s); }
        StJ *j = sj_parse(s, n, e, sizeof e); if (!j || j->t != SJ_OBJ) { printf("error: the request is not a JSON object: %s. Next: {\"place\":\"<neighbourhood, city, country>\",\"size\":[600,0,600]}\n", e); return 1; } StAsk a = {"city", "citymap", NULL, argv[2], {0, 0, 0}, (uint64_t)sj_d(j, "seed", 1), (long)sj_d(j, "max_tris", 0)}; const StJ *z = sj_get(j, "size"); for (int i = 0; i < 3 && sj_at(z, i); i++) a.size[i] = sj_at(z, i)->n; if (!sj_get(j, "cache") && !sj_get(j, "map")) sj_set(j, "cache", sj_str(cd));
        StB b = {0}; sj_write(&b, j, 0); a.spec = b.p; mkdir_parents(a.out); const int ok = cf_tool(&a, &g); free(b.p); free(s); sj_free(j); return cf_say(&g, ok);
    }
    const int fetch = !strcmp(v, "fetch"); if (fetch) { argv++; argc--; v = argc > 1 ? argv[1] : ""; if (!v[0] || v[0] == '-') { printf("error: fetch: give the name of the place. Next: katana studio city fetch \"<neighbourhood, city, country>\" -o <folder>\n"); return 1; } }
    const char *area = NULL, *out = NULL, *own = NULL, *size = NULL; int shots = 3, pics = 0; for (int i = 2; i < argc; i++) { if (fetch && !strcmp(argv[i], "--photos")) pics = 1; else if (i + 1 < argc && !strcmp(argv[i], "--area")) area = argv[++i]; else if (i + 1 < argc && !strcmp(argv[i], "-o")) out = argv[++i]; else if (i + 1 < argc && !strcmp(argv[i], "--photos")) own = argv[++i]; else if (i + 1 < argc && !strcmp(argv[i], "--size")) size = argv[++i]; else if (i + 1 < argc && !strcmp(argv[i], "--previews")) shots = atoi(argv[++i]); else { printf("error: %s is not an option. Next: katana studio city help\n", argv[i]); return 1; } }
    char o[1300], pl[700]; snprintf(o, sizeof o, "%s/city.glb", out ? out : "city"); mkdir_parents(o); if (area) snprintf(pl, sizeof pl, "%.300s, %.300s", area, v); else snprintf(pl, sizeof pl, "%.600s", v);
    StJ *j = sj_new(SJ_OBJ); sj_set(j, "place", sj_str(pl)); sj_set(j, "cache", sj_str(cd)); sj_set(j, "previews", sj_num(shots)); if (own) sj_set(j, "photos", sj_str(own)); StAsk a = {"city", "citymap", NULL, o, {0, 0, 0}, 1, 0}; if (size) { char *e; a.size[0] = strtod(size, &e); a.size[2] = *e ? strtod(e + 1, NULL) : a.size[0]; }
    if (fetch) { StB b = {0}, rp = {0}; sj_del(j, "previews"); sj_write(&b, j, 0); a.spec = b.p; a.out = out ? out : "city"; const int ok = cf_fetch(&a, cd, pics, &rp, &g); if (ok) fputs(rp.p, stdout); else cf_say(&g, 0); free(b.p); free(rp.p); sj_free(j); return !ok; }
    StB b = {0}; sj_write(&b, j, 0); a.spec = b.p; const int ok = cf_tool(&a, &g); free(b.p); sj_free(j); if (ok) printf("%s\n", o); return cf_say(&g, ok);
}
static int cf_verb(int argc, char **argv) { return cf_cmd(argc + 1, argv - 1); }      /* a espinha entrega as palavras depois de city; antes delas ha sempre o nome do comando */
