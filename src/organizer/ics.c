/* ---------- organizer/ics.c: importar e exportar iCalendar (RFC 5545) ----------
 * Importa VEVENT e VTODO; exporta o mesmo, com METHOD:PUBLISH e sem ATTENDEE nem ORGANIZER: um arquivo exportado nao pode fazer o programa de
 * calendario de quem o abre mandar convites. Nada daqui usa a rede. */
#define OG_ICS_MAX (16u << 20)
#define OG_ICS_ITEMS 10000
typedef struct { char id[80]; char tz[60]; } OgIcsTz;      /* TZID do arquivo -> o fuso que usamos */
typedef struct { int add, upd, same, cancel, skip, norule, tzfix, rdate; char tzname[80]; } OgIcsRes;

static size_t og_u8cut(const char *s, size_t n) { while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--; return n; }      /* corte que nao parte um caractere */
static int og_u8ok(const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; ) { int k = *p < 0x80 ? 0 : *p >= 0xC2 && *p < 0xE0 ? 1 : *p >= 0xE0 && *p < 0xF0 ? 2 : *p >= 0xF0 && *p < 0xF5 ? 3 : -1; if (k < 0) return 0; for (p++; k; k--, p++) if ((*p & 0xC0) != 0x80) return 0; }
    return 1;
}
static char *og_slurp(const char *path, size_t max, char *err, size_t ecap) {
    struct stat st; if (stat(path, &st) != 0) { snprintf(err, ecap, "cannot open %s: %s", path, strerror(errno)); return NULL; }
    if (!S_ISREG(st.st_mode)) { snprintf(err, ecap, "%s is not a regular file", path); return NULL; }
    if ((unsigned long long)st.st_size > max) { snprintf(err, ecap, "%s is larger than %zu MB", path, max >> 20); return NULL; }
    FILE *f = fopen(path, "rb"); if (!f) { snprintf(err, ecap, "cannot open %s: %s", path, strerror(errno)); return NULL; }
    char *b = (char *)malloc((size_t)st.st_size + 1); const size_t n = b ? fread(b, 1, (size_t)st.st_size, f) : 0; fclose(f); if (!b) return NULL;
    b[n] = 0; for (size_t i = 0; i < n; i++) if (!b[i]) b[i] = ' ';
    if (og_u8ok(b)) return b;
    char *o = (char *)malloc(n * 2 + 1); size_t k = 0;      /* arquivo antigo em latin-1 */
    if (o) { for (size_t i = 0; i < n; i++) { const unsigned char c = (unsigned char)b[i]; if (c < 0x80) o[k++] = (char)c; else { o[k++] = (char)(0xC0 | c >> 6); o[k++] = (char)(0x80 | (c & 63)); } } o[k] = 0; }
    free(b); return o;
}
static void og_ics_text(const char *v, char *o, size_t cap) {      /* TEXT: tira os escapes, controles viram espaco */
    size_t n = 0; for (; *v && n + 1 < cap; v++) { char c = *v; if (c == '\\' && v[1]) { v++; c = *v == 'n' || *v == 'N' ? '\n' : *v; } o[n++] = (unsigned char)c < 32 && c != '\n' ? ' ' : c; }
    o[n] = 0; if (*v) o[og_u8cut(o, n > 0 ? n - 1 : 0)] = 0;
    n = strlen(o); while (n && (o[n - 1] == ' ' || o[n - 1] == '\n')) o[--n] = 0;
}
static int og_ics_dur(const char *s, long *out) {      /* P1DT2H30M, -PT15M, P1W -> segundos */
    long sg = 1, t = 0; int tm = 0; if (*s == '-') { sg = -1; s++; } else if (*s == '+') s++;
    if (*s++ != 'P' || !*s) return 0;
    while (*s) { if (*s == 'T') { tm = 1; s++; continue; } char *e; const long v = strtol(s, &e, 10); if (e == s || v < 0 || v > 1000000) return 0;
        t += *e == 'W' ? v * 604800 : *e == 'D' ? v * 86400 : *e == 'H' && tm ? v * 3600 : *e == 'M' && tm ? v * 60 : *e == 'S' && tm ? v : -1000000000L; if (t < 0 || t > 1000000000L) return 0; s = e + 1; }
    *out = sg * t; return 1;
}
static const char *og_wintz(const char *id) {      /* os nomes do Outlook mais comuns */
    static const char *const W[][2] = {{"E. South America Standard Time", "America/Sao_Paulo"}, {"SA Eastern Standard Time", "America/Fortaleza"}, {"Bahia Standard Time", "America/Bahia"}, {"Central Brazilian Standard Time", "America/Cuiaba"},
        {"SA Western Standard Time", "America/Manaus"}, {"Tocantins Standard Time", "America/Araguaina"}, {"Argentina Standard Time", "America/Argentina/Buenos_Aires"}, {"Eastern Standard Time", "America/New_York"}, {"Central Standard Time", "America/Chicago"},
        {"Mountain Standard Time", "America/Denver"}, {"Pacific Standard Time", "America/Los_Angeles"}, {"GMT Standard Time", "Europe/London"}, {"Greenwich Standard Time", "Atlantic/Reykjavik"}, {"W. Europe Standard Time", "Europe/Berlin"},
        {"Romance Standard Time", "Europe/Paris"}, {"Central Europe Standard Time", "Europe/Budapest"}, {"Central European Standard Time", "Europe/Warsaw"}, {"India Standard Time", "Asia/Kolkata"}, {"China Standard Time", "Asia/Shanghai"}, {"Tokyo Standard Time", "Asia/Tokyo"}, {"UTC", "UTC"}, {NULL, NULL}};
    for (int i = 0; W[i][0]; i++) if (!strcmp(W[i][0], id)) return W[i][1];
    return NULL;
}
static void og_ics_tz(const char *id, const OgIcsTz *z, int nz, OgIcsRes *R, char *o, size_t cap) {      /* TZID -> fuso */
    if (*id == '"') id++;
    char b[80]; snprintf(b, sizeof b, "%s", id); b[strcspn(b, "\"")] = 0; const char *w = og_wintz(b);
    if (!w && og_tz_ok(b)) w = b;
    if (!w) for (const char *s = strchr(b, '/'); s && !w; s = strchr(s + 1, '/')) if (strchr(s + 1, '/') && og_tz_ok(s + 1)) w = s + 1;      /* /mozilla.org/20050126_1/America/Sao_Paulo */
    if (!w || (strcmp(w, "UTC") && !og_tz_ok(w))) { w = ""; for (int i = 0; i < nz; i++) if (!strcmp(z[i].id, b)) w = z[i].tz; R->tzfix++; snprintf(R->tzname, sizeof R->tzname, "%s", b); }
    snprintf(o, cap, "%s", w);
}
/* valor de data com os parametros (";TZID=...;VALUE=DATE") -> hora de parede e fuso */
static int og_ics_when(const char *par, const char *v, const OgIcsTz *z, int nz, OgIcsRes *R, OgW *w, char *tz, size_t cap) {
    int u = 0; tz[0] = 0; if (!og_icsdt(v, w, &u)) return 0;
    if (w->sec < 0) return 1;
    if (u) { snprintf(tz, cap, "UTC"); return 1; }
    const char *t = strstr(par, ";TZID="); if (t) { char id[80]; t += 6; size_t l = *t == '"' ? strcspn(t + 1, "\"") + 1 : strcspn(t, ";"); if (l > 79) l = 79; memcpy(id, t, l); id[l] = 0; og_ics_tz(id, z, nz, R, tz, cap); }
    return 1;
}
typedef struct { char name[16]; const char *par, *val; } OgProp;
static const char *og_uid(const OgIt *it, char *o, size_t cap) {      /* o do arquivo de onde veio, ou um proprio que nao muda */
    const char *u = og_get(it, "uid"); if (*u) snprintf(o, cap, "%s", u); else snprintf(o, cap, "%s.%s@katana", it->id, og_get(it, "created")); return o;
}
static int og_uid_is(const OgIt *it, const char *uid) { const char *u = og_get(it, "uid"); if (*u) return !strcmp(u, uid); if (!strstr(uid, "@katana")) return 0; char o[80]; return !strcmp(og_uid(it, o, sizeof o), uid); }
static const OgProp *og_prop(const OgProp *p, int n, const char *k) { for (int i = 0; i < n; i++) if (!strcmp(p[i].name, k)) return &p[i]; return NULL; }
static void og_people_add(char *o, size_t cap, const OgProp *p) {      /* "Ana <ana@x>" a partir de ATTENDEE;CN=Ana:mailto:ana@x */
    char cn[120] = "", ml[160] = "", one[300]; const char *c = strstr(p->par, ";CN="); if (c) { c += 4; const int q = *c == '"'; snprintf(cn, sizeof cn, "%.*s", (int)strcspn(c + q, q ? "\"" : ";"), c + q); }
    if (!strncasecmp(p->val, "mailto:", 7)) snprintf(ml, sizeof ml, "%.150s", p->val + 7);
    if (*cn && *ml && strcasecmp(cn, ml)) snprintf(one, sizeof one, "%s <%s>", cn, ml); else snprintf(one, sizeof one, "%s", *cn ? cn : ml);
    const size_t l = strlen(o); if (*one && !strstr(o, one) && l + strlen(one) + 3 < cap) snprintf(o + l, cap - l, "%s%s", l ? ", " : "", one);
}
/* fim de um VEVENT ou VTODO: grava no banco */
static void og_ics_item(OgDb *db, int todo, const OgProp *P, int n, const char *alarms, const OgIcsTz *z, int nz, double now, const char *src, int ext, OgIcsRes *R) {
    const OgProp *uid = og_prop(P, n, "UID"), *ds = og_prop(P, n, todo ? "DUE" : "DTSTART"), *rid = og_prop(P, n, "RECURRENCE-ID"), *x; OgW w = {0, -1}, e, r; char tz[60] = "", tz2[60], b[24], t[8200], rd[24] = "";
    if (todo && !ds) ds = og_prop(P, n, "DTSTART");
    if (!uid || !uid->val[0] || (!ds && !todo) || (ds && !og_ics_when(ds->par, ds->val, z, nz, R, &w, tz, sizeof tz))) { R->skip++; return; }
    char ub[300]; snprintf(ub, sizeof ub, "%.299s", uid->val); ub[og_u8cut(ub, strlen(ub))] = 0;
    if (rid) { if (!og_ics_when(rid->par, rid->val, z, nz, R, &r, tz2, sizeof tz2)) { R->skip++; return; } og_wstr(r, rd); }
    const char kind = todo ? 't' : 'e'; int im = -1, iq = -1;
    for (int i = 0; i < db->n; i++) if (db->it[i].kind == kind && !og_has(&db->it[i], "rid") && og_uid_is(&db->it[i], ub)) im = i;
    if (rid && im >= 0) {      /* a ocorrencia mudada ou cancelada sai da serie, na hora de parede da serie */
        OgIt *m = &db->it[im]; OgW mw; if (og_wparse(og_get(m, "start"), &mw)) { OgW q = r; if (r.sec >= 0 && mw.sec >= 0 && strcmp(tz2, og_get(m, "tz"))) q = og_wall(og_ep(r, tz2), og_get(m, "tz")); else if (r.sec < 0) q.sec = mw.sec;
            const char *ex = og_get(m, "exdate"); og_wstr(q, rd); if (!strstr(ex, rd)) { snprintf(t, sizeof t, "%.8000s%s%s", ex, *ex ? "," : "", rd); og_set(m, "exdate", t); } } }
    for (int i = 0; i < db->n; i++) if (db->it[i].kind == kind && !strcmp(og_get(&db->it[i], "rid"), rd) && og_uid_is(&db->it[i], ub)) iq = i;
    const OgProp *st = og_prop(P, n, "STATUS"); const int cancel = st && !strcasecmp(st->val, "CANCELLED");
    if (cancel) { if (iq >= 0) { if (og_trash(db, &db->it[iq])) og_remove(db, &db->it[iq]); } R->cancel++; return; }
    OgIt nw; memset(&nw, 0, sizeof nw); nw.kind = kind;
    if ((x = og_prop(P, n, "SUMMARY"))) { og_ics_text(x->val, t, 300); for (char *c = t; *c; c++) if (*c == '\n') *c = ' '; og_set(&nw, "title", t); }
    if (!og_has(&nw, "title")) og_set(&nw, "title", "(untitled)");
    if ((x = og_prop(P, n, "DESCRIPTION"))) { og_ics_text(x->val, t, 8000); og_set(&nw, "text", t); }
    if ((x = og_prop(P, n, "LOCATION"))) { og_ics_text(x->val, t, 300); for (char *c = t; *c; c++) if (*c == '\n') *c = ' '; og_set(&nw, "location", t); }
    if ((x = og_prop(P, n, "CATEGORIES"))) { og_ics_text(x->val, t, 200); og_set(&nw, "tags", t); }
    if ((x = og_prop(P, n, "PRIORITY"))) { const int p = atoi(x->val); og_set(&nw, "priority", p >= 1 && p <= 4 ? "high" : p >= 6 ? "low" : NULL); }
    t[0] = 0; int ppl = 0; for (int i = 0; i < n; i++) if (!strcmp(P[i].name, "ORGANIZER") || !strcmp(P[i].name, "ATTENDEE")) { ppl++; og_people_add(t, 1000, &P[i]); }
    og_set(&nw, "people", t);
    if (ds) { og_set(&nw, "start", og_wstr(w, b)); og_set(&nw, "tz", tz); }
    if (!todo) { long du = 0; const OgProp *de = og_prop(P, n, "DTEND"), *dd = og_prop(P, n, "DURATION"); int ok = 0;
        if (de && og_ics_when(de->par, de->val, z, nz, R, &e, tz2, sizeof tz2)) { ok = 1; du = w.sec < 0 || e.sec < 0 ? (long)(e.day - w.day) * 86400 : (long)(og_ep(e, tz2) - og_ep(w, tz)); }
        else if (dd && og_ics_dur(dd->val, &du)) ok = 1;
        if (!ok || du < 0) du = 0;
        if (w.sec < 0) snprintf(b, sizeof b, "%ldd", du >= 86400 ? du / 86400 : 1); else snprintf(b, sizeof b, "%ld", du);
        og_set(&nw, "dur", b); }
    else if ((st && !strcasecmp(st->val, "COMPLETED")) || og_prop(P, n, "COMPLETED")) { x = og_prop(P, n, "COMPLETED"); OgW c; int u; if (!x || !og_icsdt(x->val, &c, &u)) c = og_wall(now, ""); else if (u) c = og_wall(og_ep(c, "UTC"), ""); c.sec = -1; og_set(&nw, "done", og_wstr(c, b)); }
    if (!rid && (x = og_prop(P, n, "RRULE"))) { OgRule ru; if (!og_rule(x->val, &ru)) R->norule++; else { og_set(&nw, "repeat", x->val); if (ru.unsup) R->norule++; } }
    if (rid) og_set(&nw, "rid", rd);
    t[0] = 0;
    for (int i = 0; i < n && !rid; i++) { if (!strcmp(P[i].name, "RDATE")) R->rdate++; if (strcmp(P[i].name, "EXDATE")) continue;
        char v[2000], *sv = NULL; snprintf(v, sizeof v, "%s", P[i].val); for (char *q = strtok_r(v, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) { if (!og_ics_when(P[i].par, q, z, nz, R, &e, tz2, sizeof tz2)) continue;
            if (e.sec < 0) e.sec = w.sec; else if (strcmp(tz2, tz)) e = og_wall(og_ep(e, tz2), tz);
            const size_t l = strlen(t); if (l + 30 < sizeof t) snprintf(t + l, sizeof t - l, "%s%s", l ? "," : "", og_wstr(e, b)); } }
    og_set(&nw, "exdate", t); og_set(&nw, "remind", alarms); og_set(&nw, "uid", ub); if (src) og_set(&nw, "src", src);
    if (ext || ppl) og_set(&nw, "ext", "1");      /* convite: o texto e de outra pessoa (docs/security.md) */
    if (iq >= 0) {      /* ja existe: so os campos que o arquivo traz; o lembrete posto aqui fica */
        OgIt *o = &db->it[iq]; static const char *const K[] = {"title", "text", "location", "tags", "priority", "people", "start", "tz", "dur", "repeat", "remind", NULL}; int ch = 0;
        for (int i = 0; K[i]; i++) { const char *v = og_get(&nw, K[i]); if ((!*v && !strcmp(K[i], "remind")) || !strcmp(v, og_get(o, K[i]))) continue; ch = 1; og_set(o, K[i], v); }
        const char *dn = og_get(&nw, "done"); if (*dn && !og_has(o, "done")) { og_set(o, "done", dn); ch = 1; }
        for (char *sv = NULL, *q = strtok_r(t, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) { const char *ex = og_get(o, "exdate"); if (strstr(ex, q)) continue; char j[8200]; snprintf(j, sizeof j, "%.8100s%s%s", ex, *ex ? "," : "", q); og_set(o, "exdate", j); ch = 1; }
        if (og_has(&nw, "ext")) og_set(o, "ext", "1");
        if (ch) { og_setn(o, "fired", now); R->upd++; } else R->same++;
        og_it_free(&nw); return; }
    OgIt *it = og_new(db, kind, now); for (int i = 0; i < nw.n; i++) og_set(it, nw.f[i].k, nw.f[i].v);
    og_it_free(&nw); R->add++;
}
/* o arquivo inteiro. 0 = erro, em err. Duas voltas: primeiro as series, depois as ocorrencias mudadas (que podem vir antes no arquivo) */
static int og_ics_import(OgDb *db, char *b, double now, const char *src, int ext, OgIcsRes *R, char *err, size_t ecap) {
    memset(R, 0, sizeof *R); const char *s0 = b; if (!strncmp(s0, "\xEF\xBB\xBF", 3)) s0 += 3;
    while (isspace((unsigned char)*s0)) s0++;
    if (strncasecmp(s0, "BEGIN:VCALENDAR", 15)) { snprintf(err, ecap, "not an iCalendar file (it does not start with BEGIN:VCALENDAR)"); return 0; }
    { char *o = b; for (const char *p = s0; *p; ) { if (*p == '\r' && p[1] == '\n') { p++; continue; } if (*p == '\n' && (p[1] == ' ' || p[1] == '\t')) { p += 2; continue; } *o++ = *p++; } *o = 0; }      /* desdobra as linhas */
    int nl = 0; for (char *p = b; *p; p++) nl += *p == '\n';
    OgProp *L = (OgProp *)calloc((size_t)nl + 2, sizeof *L); if (!L) { snprintf(err, ecap, "out of memory"); return 0; }
    int n = 0; for (char *l = b, *nx; l; l = nx) { nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        memset(&L[n], 0, sizeof L[n]); char *c = l; int q = 0; while (*c && (q || *c != ':')) { if (*c == '"') q = !q; c++; }
        if (!*c) continue;
        *c = 0; char *sc = strchr(l, ';'); L[n].val = c + 1; L[n].par = sc ? sc : c;
        const size_t nm = sc ? (size_t)(sc - l) : (size_t)(c - l); if (nm >= sizeof L[n].name) continue;
        for (size_t u = 0; u < nm; u++) L[n].name[u] = (char)toupper((unsigned char)l[u]);
        L[n++].name[nm] = 0; }
    OgIcsTz *Z = (OgIcsTz *)calloc(64, sizeof *Z); int nz = 0, items = 0;
    for (int i = 0; Z && i < n; i++) if (!strcmp(L[i].name, "BEGIN") && !strcasecmp(L[i].val, "VTIMEZONE")) {      /* fuso que o sistema pode nao conhecer: o deslocamento padrao */
        char id[80] = "", tz[60] = ""; int std = 0; for (i++; i < n && !(!strcmp(L[i].name, "END") && !strcasecmp(L[i].val, "VTIMEZONE")); i++) {
            if (!strcmp(L[i].name, "TZID")) snprintf(id, sizeof id, "%.79s", L[i].val); else if (!strcmp(L[i].name, "BEGIN")) std = !strcasecmp(L[i].val, "STANDARD");
            else if (!strcmp(L[i].name, "TZOFFSETTO") && (std || !*tz)) { int h, m; const char *v = L[i].val; if ((*v == '+' || *v == '-') && sscanf(v + 1, "%2d%2d", &h, &m) == 2 && h < 15 && m < 60) snprintf(tz, sizeof tz, "<%c%02d%02d>%c%d:%02d", *v, h, m, *v == '+' ? '-' : '+', h, m); } }
        if (*id && *tz && nz < 64) { snprintf(Z[nz].id, sizeof Z[0].id, "%s", id); snprintf(Z[nz++].tz, sizeof Z[0].tz, "%s", tz); } }
    for (int pass = 0; Z && pass < 2; pass++) for (int i = 0; i < n; i++) {
        if (strcmp(L[i].name, "BEGIN")) continue;
        const int ev = !strcasecmp(L[i].val, "VEVENT"), td = !strcasecmp(L[i].val, "VTODO"); if (!ev && !td) continue;
        OgProp P[200]; int np = 0, sub = 0, isrid = 0; char al[80] = "";
        for (i++; i < n; i++) {
            if (!strcmp(L[i].name, "BEGIN")) { sub++; continue; }
            if (!strcmp(L[i].name, "END")) { if (!sub) break; sub--; continue; }
            if (sub) { long s; if (!strcmp(L[i].name, "TRIGGER") && !strstr(L[i].par, "RELATED=END") && og_ics_dur(L[i].val, &s) && s <= 0 && s > -60L * 86400 && strlen(al) < 40) { char m[20]; snprintf(m, sizeof m, "%ld", -s / 60); if (!strstr(al, m)) snprintf(al + strlen(al), sizeof al - strlen(al), "%s%s", *al ? "," : "", m); } continue; }
            if (!strcmp(L[i].name, "RECURRENCE-ID")) isrid = 1;
            if (np < 200) P[np++] = L[i]; }
        if (isrid != pass) continue;
        if (++items > OG_ICS_ITEMS) { R->skip++; continue; }
        og_ics_item(db, td, P, np, al, Z, nz, now, src, ext, R); }
    free(Z); free(L); return 1;
}

/* ---- exportar ---- */
static void og_ics_put(Buf *b, const char *line) {      /* dobra em 75 octetos sem partir um caractere; CRLF */
    size_t l = strlen(line), lim = 75; while (l > lim) { const size_t k = og_u8cut(line, lim); buf_add(b, line, k); buf_str(b, "\r\n "); line += k; l -= k; lim = 74; }
    buf_add(b, line, l); buf_str(b, "\r\n");
}
static void og_ics_putt(Buf *b, const char *name, const char *v) {      /* NOME:texto com os escapes */
    if (!*v) return;
    Buf t = {0}; buf_str(&t, name); buf_str(&t, ":"); for (; *v; v++) { if (*v == '\n') buf_str(&t, "\\n"); else { if (*v == '\\' || *v == ';' || *v == ',') buf_str(&t, "\\"); buf_add(&t, v, 1); } }
    og_ics_put(b, t.p); free(t.p);
}
static void og_ics_w(OgW w, char o[24]) { int y, m, d; og_civil(w.day, &y, &m, &d); if (w.sec < 0) snprintf(o, 24, "%04d%02d%02d", y, m, d); else snprintf(o, 24, "%04d%02d%02dT%02d%02d%02d", y, m, d, w.sec / 3600, w.sec / 60 % 60, w.sec % 60); }
static void og_ics_date(Buf *b, const char *name, OgW w, const char *tz, const char *tzid) {      /* tzid "": em UTC */
    char l[200], v[24]; if (w.sec < 0) { og_ics_w(w, v); snprintf(l, sizeof l, "%s;VALUE=DATE:%s", name, v); }
    else if (*tzid) { og_ics_w(w, v); snprintf(l, sizeof l, "%s;TZID=%s:%s", name, tzid, v); }
    else { og_ics_w(og_wall(og_ep(w, tz), "UTC"), v); snprintf(l, sizeof l, "%s:%sZ", name, v); }
    og_ics_put(b, l);
}
static void og_localtz(char *o, size_t cap) {      /* o nome IANA do fuso da maquina */
    const char *e = getenv("TZ"); if (e && *e) { if (*e == ':') e++; if (!strcmp(e, "UTC") || og_tz_ok(e)) { snprintf(o, cap, "%s", e); return; } }
#ifndef _WIN32
    char p[300]; const ssize_t n = e && *e ? -1 : readlink("/etc/localtime", p, sizeof p - 1); if (n > 0) { p[n] = 0; const char *z = strstr(p, "/zoneinfo/"); if (z) { snprintf(o, cap, "%.59s", z + 10); return; } }
#endif
    snprintf(o, cap, "Local");      /* o VTIMEZONE que vai junto diz o deslocamento */
}
static int og_off(double t, const char *tz) { const OgW w = og_wall(t, tz); return (int)((double)w.day * 86400 + w.sec - t); }
static void og_ics_vtz(Buf *b, const char *tz, const char *tzid, int y0) {      /* VTIMEZONE com cada mudanca escrita, de um ano antes ate 10 anos depois */
    char l[120], v[24]; og_ics_put(b, "BEGIN:VTIMEZONE"); snprintf(l, sizeof l, "TZID:%s", tzid); og_ics_put(b, l);
    double t = og_days(y0 - 1, 1, 1) * 86400.0; const double end = og_days(y0 + 11, 1, 1) * 86400.0; int o0 = og_off(t, tz), base = o0;
#define OG_OBS(T, FROM, TO) do { const OgW ww = og_wall((T) + (FROM), "UTC"); const char *nm = (TO) > base ? "DAYLIGHT" : "STANDARD"; snprintf(l, sizeof l, "BEGIN:%s", nm); og_ics_put(b, l); og_ics_w(ww, v); snprintf(l, sizeof l, "DTSTART:%s", v); og_ics_put(b, l); \
        const int f = abs(FROM) / 60, g = abs(TO) / 60; snprintf(l, sizeof l, "TZOFFSETFROM:%c%02d%02d", (FROM) < 0 ? '-' : '+', f / 60, f % 60); og_ics_put(b, l); snprintf(l, sizeof l, "TZOFFSETTO:%c%02d%02d", (TO) < 0 ? '-' : '+', g / 60, g % 60); og_ics_put(b, l); snprintf(l, sizeof l, "END:%s", nm); og_ics_put(b, l); } while (0)
    for (double q = t; q < t + 370 * 86400.0; q += 5 * 86400.0) { const int o = og_off(q, tz); if (o < base) base = o; }      /* o menor deslocamento do ano e o horario padrao */
    OG_OBS(t, o0, o0);
    for (; t < end; t += 86400) { const int o1 = og_off(t + 86400, tz); if (o1 == o0) continue;
        double lo = t, hi = t + 86400; while (hi - lo > 1) { const double m = floor((lo + hi) / 2); if (og_off(m, tz) == o0) lo = m; else hi = m; }
        OG_OBS(hi, o0, o1); o0 = o1; }
#undef OG_OBS
    og_ics_put(b, "END:VTIMEZONE");
}
/* os itens de um tipo (kind 0 = compromissos e tarefas) como um arquivo ICS. Devolve quantos */
static int og_ics_export(const OgDb *db, char kind, double now, Buf *b, int *people) {
    static const char *const H[] = {"BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//katana//organizer//EN", "CALSCALE:GREGORIAN", "METHOD:PUBLISH", NULL}; for (int i = 0; H[i]; i++) og_ics_put(b, H[i]);
    char done[40][60], loc[60]; int nd = 0, n = 0; og_localtz(loc, sizeof loc); *people = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < db->n; i++) {      /* volta 0: os fusos; volta 1: os itens */
        const OgIt *it = &db->it[i]; if ((it->kind != 'e' && it->kind != 't') || (kind && it->kind != kind)) continue;
        OgW w = {0, -1}; const int hs = og_wparse(og_get(it, "start"), &w); if (!hs && it->kind == 'e') continue;
        const char *tz = og_get(it, "tz"), *id = *tz ? tz : loc, *rp = og_get(it, "repeat"); const int named = hs && w.sec >= 0 && *rp && strcmp(tz, "UTC") && strcmp(id, "UTC") && *id != '<'; if (!named) id = "";      /* so a serie precisa do fuso: o resto vai em UTC */
        if (!pass) { if (!named) continue; int k = 0; for (int j = 0; j < nd; j++) if (!strcmp(done[j], id)) k = 1; if (k || nd >= 40) continue; snprintf(done[nd++], sizeof done[0], "%s", id); int y0 = 9999; for (int j = 0; j < db->n; j++) { OgW q; if (og_wparse(og_get(&db->it[j], "start"), &q)) { int y, m, d; og_civil(q.day, &y, &m, &d); if (y < y0 && y > 1970) y0 = y; } } og_ics_vtz(b, tz, id, y0); continue; }
        char l[700], v[24]; const char *comp = it->kind == 'e' ? "VEVENT" : "VTODO"; snprintf(l, sizeof l, "BEGIN:%s", comp); og_ics_put(b, l);
        char ui[320]; snprintf(l, sizeof l, "UID:%s", og_uid(it, ui, sizeof ui)); og_ics_put(b, l); og_ics_w(og_wall(now, "UTC"), v); snprintf(l, sizeof l, "DTSTAMP:%sZ", v); og_ics_put(b, l);
        if (hs) { og_ics_date(b, it->kind == 'e' ? "DTSTART" : *rp ? "DTSTART" : "DUE", w, tz, id); }
        if (it->kind == 'e') { int isd; const int du = og_dur(it, &isd); if (w.sec < 0) { const OgW e = {w.day + (isd && du ? du : 1), -1}; og_ics_date(b, "DTEND", e, "", ""); } else if (du) { snprintf(l, sizeof l, "DURATION:PT%dS", du); og_ics_put(b, l); } }
        if (*rp) { OgRule r; if (og_rule(rp, &r) && r.until == 1 && w.sec >= 0) { OgW u = r.uw; if (u.sec < 0) u.sec = 86399; og_ics_w(og_wall(og_ep(u, tz), "UTC"), v); const char *q = strstr(rp, "UNTIL="); const size_t a = (size_t)(q - rp); snprintf(l, sizeof l, "RRULE:%.*sUNTIL=%sZ%s", (int)a, rp, v, q + strcspn(q, ";")); } else snprintf(l, sizeof l, "RRULE:%.600s", rp); og_ics_put(b, l); }
        { char ex[8200]; snprintf(ex, sizeof ex, "%s", og_get(it, "exdate")); for (char *sv = NULL, *q = strtok_r(ex, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) { OgW e; int ov = 0; for (int j = 0; j < db->n; j++) if (!strcmp(og_get(&db->it[j], "rid"), q) && og_uid_is(&db->it[j], ui)) ov = 1;      /* mudada, nao cancelada: vai como RECURRENCE-ID */
            if (!ov && og_wparse(q, &e)) og_ics_date(b, "EXDATE", e, tz, id); } }
        if (og_has(it, "rid")) { OgW r; if (og_wparse(og_get(it, "rid"), &r)) { const char *rz = tz; for (int j = 0; j < db->n; j++) if (&db->it[j] != it && !og_has(&db->it[j], "rid") && og_uid_is(&db->it[j], ui)) rz = og_get(&db->it[j], "tz"); og_ics_date(b, "RECURRENCE-ID", r, rz, ""); } }
        og_ics_putt(b, "SUMMARY", og_get(it, "title")); og_ics_putt(b, "DESCRIPTION", og_get(it, "text")); og_ics_putt(b, "LOCATION", og_get(it, "location"));
        if (og_has(it, "tags")) { snprintf(l, sizeof l, "CATEGORIES:%.600s", og_get(it, "tags")); og_ics_put(b, l); }
        const char *pr = og_get(it, "priority"); if (*pr) og_ics_put(b, !strcmp(pr, "high") ? "PRIORITY:1" : !strcmp(pr, "low") ? "PRIORITY:9" : "PRIORITY:5");
        if (it->kind == 't') og_ics_put(b, og_has(it, "done") ? "STATUS:COMPLETED" : "STATUS:NEEDS-ACTION");
        if (og_has(it, "people")) ++*people;
        char rm[120]; snprintf(rm, sizeof rm, "%s", og_get(it, "remind")); for (char *sv = NULL, *q = strtok_r(rm, ",", &sv); q; q = strtok_r(NULL, ",", &sv)) if (isdigit((unsigned char)*q)) { og_ics_put(b, "BEGIN:VALARM"); og_ics_put(b, "ACTION:DISPLAY"); og_ics_putt(b, "DESCRIPTION", og_get(it, "title")); snprintf(l, sizeof l, "TRIGGER%s:-PT%dM", it->kind == 't' && !*rp ? ";RELATED=END" : "", atoi(q)); og_ics_put(b, l); og_ics_put(b, "END:VALARM"); }
        snprintf(l, sizeof l, "END:%s", comp); og_ics_put(b, l); n++; }
    og_ics_put(b, "END:VCALENDAR"); return n;
}
