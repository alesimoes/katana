/* ---------- organizer/when.c: datas, fusos e repeticoes (RFC 5545) ----------
 * Um horario e guardado como a hora de parede ("2026-12-28T09:00") mais o fuso dela (tz: vazio = o desta maquina, "UTC", um nome IANA, ou um
 * deslocamento fixo POSIX como "<-03>3"). A repeticao e calculada na hora de parede e so depois vira instante: uma reuniao das 10h de Nova York
 * continua as 10h de la quando o horario de verao muda. */
static void fl_fold(const char *s, char *o, size_t cap);      /* agent/flow.c: minusculas sem acento */
typedef struct { int day, sec; } OgW;      /* dia desde 1970 e segundo do dia; sec = -1: so a data */
typedef struct { double s, e; OgW w; } OgOcc;
static const char *const g_og_wd[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static int og_days(int y, int m, int d) { if (m <= 2) y--; const int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468; }
static void og_civil(int z, int *y, int *m, int *d) {
    z += 719468; const int era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153; *d = doy - (153 * mp + 2) / 5 + 1; *m = mp + (mp < 10 ? 3 : -9); *y = yoe + era * 400 + (*m <= 2);
}
static int og_wday(int day) { return ((day % 7) + 11) % 7; }      /* 0 = domingo; 1970-01-01 foi quinta */
static int og_mlen(int y, int m) { return og_days(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - og_days(y, m, 1); }
static int og_date_ok(int y, int m, int d) { return y >= 1900 && y <= 2200 && m >= 1 && m <= 12 && d >= 1 && d <= og_mlen(y, m); }

/* troca o fuso do processo por um instante; devolve o que havia, para og_tz_end */
#ifndef _WIN32
static char *og_tz_begin(const char *tz) { const char *o = getenv("TZ"); char *old = o ? strdup(o) : NULL; setenv("TZ", tz, 1); tzset(); return old; }
static void og_tz_end(char *old) { if (old) setenv("TZ", old, 1); else unsetenv("TZ"); tzset(); free(old); }
#endif
static int og_tz_ok(const char *tz) {      /* fuso que este sistema conhece */
    if (!*tz || !strcmp(tz, "UTC") || *tz == '<') return 1;
#ifdef _WIN32
    return 0;
#else
    if (strstr(tz, "..") || *tz == '/' || strlen(tz) > 60) return 0;
    char p[120]; struct stat st; snprintf(p, sizeof p, "/usr/share/zoneinfo/%s", tz); return stat(p, &st) == 0 && S_ISREG(st.st_mode);
#endif
}
static double og_ep(OgW w, const char *tz) {      /* hora de parede -> instante unix */
    const int sec = w.sec < 0 ? 0 : w.sec;
    if (!strcmp(tz, "UTC")) return (double)w.day * 86400.0 + sec;
    int y, m, d; og_civil(w.day, &y, &m, &d); struct tm tm; memset(&tm, 0, sizeof tm);
    tm.tm_year = y - 1900; tm.tm_mon = m - 1; tm.tm_mday = d; tm.tm_hour = sec / 3600; tm.tm_min = sec / 60 % 60; tm.tm_sec = sec % 60; tm.tm_isdst = -1;
#ifndef _WIN32
    if (*tz) { char *o = og_tz_begin(tz); const time_t t = mktime(&tm); og_tz_end(o); return (double)t; }
#endif
    return (double)mktime(&tm);
}
static OgW og_wall(double t, const char *tz) {      /* instante -> hora de parede */
    OgW w; if (!strcmp(tz, "UTC")) { w.day = (int)floor(t / 86400.0); w.sec = (int)(t - (double)w.day * 86400.0); return w; }
    struct tm tm;
#ifndef _WIN32
    if (*tz) { char *o = og_tz_begin(tz); ct_sc_lt((time_t)t, &tm); og_tz_end(o); } else
#endif
    ct_sc_lt((time_t)t, &tm);
    w.day = og_days(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday); w.sec = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec; return w;
}
static int og_wparse(const char *s, OgW *w) {      /* o formato do arquivo */
    int y, m, d, H, M, S = 0, k = 0; if (sscanf(s, "%4d-%2d-%2d%n", &y, &m, &d, &k) != 3 || !og_date_ok(y, m, d)) return 0;
    w->day = og_days(y, m, d); w->sec = -1; s += k;
    if (*s == 'T') { const int c = sscanf(s + 1, "%2d:%2d:%2d", &H, &M, &S); if (c < 2 || H < 0 || H > 23 || M < 0 || M > 59 || S < 0 || S > 59) return 0; w->sec = H * 3600 + M * 60 + S; }
    return 1;
}
static const char *og_wstr(OgW w, char o[24]) {
    int y, m, d; og_civil(w.day, &y, &m, &d); const int n = snprintf(o, 24, "%04d-%02d-%02d", y, m, d);
    if (w.sec >= 0) { const int k = n + snprintf(o + n, 24 - (size_t)n, "T%02d:%02d", w.sec / 3600, w.sec / 60 % 60); if (w.sec % 60) snprintf(o + k, 24 - (size_t)k, ":%02d", w.sec % 60); }
    return o;
}
static const char *og_wshow(OgW w, char o[40]) {      /* "Mon 2026-12-28 09:00" */
    char t[24]; og_wstr(w, t); if (t[10] == 'T') t[10] = ' '; snprintf(o, 40, "%s %s", g_og_wd[og_wday(w.day)], t); return o;
}
/* hora escrita: 9:30, 09:30, 9h, 14h30, 9am, 2:15pm. Devolve quantos caracteres leu, 0 = nao e hora */
static int og_clock(const char *s, int *sec) {
    int h = 0, m = 0, i = 0; if (!isdigit((unsigned char)s[0])) return 0;
    while (i < 2 && isdigit((unsigned char)s[i])) h = h * 10 + s[i++] - '0';
    int mark = 0;
    if ((s[i] == ':' || s[i] == 'h') && isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2])) { m = (s[i + 1] - '0') * 10 + s[i + 2] - '0'; i += 3; mark = 1; if (s[i] == ':' && isdigit((unsigned char)s[i + 1]) && isdigit((unsigned char)s[i + 2])) i += 3; }
    else if (s[i] == 'h') { i++; mark = 1; }
    int j = i; while (s[j] == ' ') j++;
    if ((s[j] == 'a' || s[j] == 'p') && s[j + 1] == 'm') { if (h < 1 || h > 12) return 0; h = h % 12 + (s[j] == 'p' ? 12 : 0); i = j + 2; mark = 1; }
    if (!mark || h > 23 || m > 59 || isalnum((unsigned char)s[i])) return 0;
    *sec = h * 3600 + m * 60; return i;
}
static int og_wdname(const char *s, int *len) {      /* dia da semana em ingles ou portugues (texto ja sem acento) */
    static const struct { const char *n; int d; } W[] = {{"sunday", 0}, {"monday", 1}, {"tuesday", 2}, {"wednesday", 3}, {"thursday", 4}, {"friday", 5}, {"saturday", 6}, {"domingo", 0}, {"segunda-feira", 1}, {"segunda", 1}, {"terca-feira", 2},
        {"terca", 2}, {"quarta-feira", 3}, {"quarta", 3}, {"quinta-feira", 4}, {"quinta", 4}, {"sexta-feira", 5}, {"sexta", 5}, {"sabado", 6}, {"sun", 0}, {"mon", 1}, {"tue", 2}, {"wed", 3}, {"thu", 4}, {"fri", 5}, {"sat", 6}, {NULL, 0}};
    for (int i = 0; W[i].n; i++) { const size_t l = strlen(W[i].n); if (!strncmp(s, W[i].n, l) && !isalnum((unsigned char)s[l]) && s[l] != '-') { *len = (int)l; return W[i].d; } }
    return -1;
}
/* o que o usuario ou o modelo escreve -> hora de parede local. base: de onde contam "+30m" e "+2h" (NULL = agora). 0 = nao entendeu */
static int og_when(const char *in, double now, const OgW *base, OgW *w) {
    char b[120]; fl_fold(in, b, sizeof b); char *s = b; while (*s == ' ') s++;
    size_t l = strlen(s); while (l && s[l - 1] == ' ') s[--l] = 0;
    const OgW n = og_wall(now, ""); int y, m, d, k = 0, sec = -1, len = 0, wd;
    if (*s == '+') {
        double add = 0; int date = 0, any = 0;
        for (s++; *s; ) { char *e; const double v = strtod(s, &e); if (e == s || v < 0 || v > 1e6) return 0; while (*e == ' ') e++;
            size_t u = 0; while (isalpha((unsigned char)e[u])) u++;
            if (!u) return 0;
            if (*e == 'm' && (u == 1 || !strncmp(e, "min", 3))) add += v * 60; else if (*e == 'h') add += v * 3600; else if (*e == 'd') { add += v * 86400; date = 1; } else if (*e == 'w' || !strncmp(e, "sem", 3)) { add += v * 7 * 86400; date = 1; } else return 0;
            any = 1; s = e + u; while (*s == ' ' || *s == '+') s++; }
        if (!any) return 0;
        const OgW o = base ? *base : n; const int bs = o.sec < 0 ? 0 : o.sec;
        if (date && fmod(add, 86400) == 0) { w->day = o.day + (int)(add / 86400); w->sec = o.sec < 0 ? -1 : o.sec; }      /* dias inteiros: a mesma hora de parede */
        else if (base) { const double t = (double)o.day * 86400 + bs + add; w->day = (int)floor(t / 86400); w->sec = (int)(t - (double)w->day * 86400); }
        else { *w = og_wall(now + add, ""); w->sec -= w->sec % 60; if (add < 60) *w = og_wall(now + add, ""); }
        return 1;
    }
    if (!strcmp(s, "now") || !strcmp(s, "agora")) { *w = n; return 1; }
    if ((len = og_clock(s, &sec)) && !s[len]) { w->day = base ? base->day : n.day; w->sec = sec; if (base ? sec < base->sec : sec <= n.sec) w->day++; return 1; }      /* so a hora: a proxima vez que ela chega */
    if (sscanf(s, "%4d-%2d-%2d%n", &y, &m, &d, &k) == 3 && k >= 8) { if (!og_date_ok(y, m, d)) return 0; w->day = og_days(y, m, d); s += k; }
    else if (!strncmp(s, "today", 5) && !isalpha((unsigned char)s[5])) { w->day = n.day; s += 5; }
    else if (!strncmp(s, "hoje", 4) && !isalpha((unsigned char)s[4])) { w->day = n.day; s += 4; }
    else if (!strncmp(s, "tomorrow", 8)) { w->day = n.day + 1; s += 8; }
    else if (!strncmp(s, "amanh", 5)) { w->day = n.day + 1; s += 5; while (*s && *s != ' ' && *s != ',') s++; }      /* amanha com ou sem til */
    else {
        if (!strncmp(s, "next ", 5)) s += 5; else if (!strncmp(s, "proxima ", 8)) s += 8; else if (!strncmp(s, "proximo ", 8)) s += 8;
        if ((wd = og_wdname(s, &len)) < 0) return 0;
        int dd = (wd - og_wday(n.day) + 7) % 7; if (!dd) dd = 7;      /* "monday" numa segunda e a proxima */
        w->day = n.day + dd; s += len;
    }
    while (*s == ' ' || *s == ',' || (*s == 't' && isdigit((unsigned char)s[1]))) s++;
    if (!strncmp(s, "at ", 3)) s += 3; else if (!strncmp(s, "as ", 3)) s += 3;
    w->sec = -1; if (!*s) return 1;
    if (!(len = og_clock(s, &w->sec))) {
        char *z = s + strlen(s); while (z > s && !strchr("+-z", *z)) z--;      /* 09:00z, 09:00-03:00 */
        const char c = *z; if (z == s || !c) return 0;
        *z = 0; if (!(len = og_clock(s, &w->sec)) || s[len]) return 0;
        *z = c; s = z; len = 0; }
    s += len; if (!*s) return 1;
    int oh = 0, om = 0; double t = (double)w->day * 86400 + w->sec;      /* com deslocamento: vira a hora local */
    if (*s == 'z' && !s[1]) { } else if ((*s == '+' || *s == '-') && sscanf(s + 1, "%2d:%2d", &oh, &om) >= 1 && oh <= 14) t -= (*s == '-' ? -1 : 1) * (oh * 3600.0 + om * 60.0); else return 0;
    *w = og_wall(t, ""); return 1;
}
#define OG_WHEN_HELP "use YYYY-MM-DD, YYYY-MM-DD HH:MM, HH:MM, today/tomorrow/monday with an optional HH:MM, or +30m, +2h, +3d (this machine's local time)"

/* ---- RRULE ---- */
typedef struct { int freq, itv, count, wkst, nby, nmd, npos, unsup; unsigned mon; struct { signed char ord, wd; } by[24]; signed char md[32]; short pos[8]; int until; OgW uw; double uz; } OgRule;      /* freq: 1 dia, 2 semana, 3 mes, 4 ano; until: 1 parede, 2 UTC */
static const char *const g_og_by[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
static int og_icsdt(const char *s, OgW *w, int *z) {      /* 20261228 ou 20261228T090000[Z] */
    int y, m, d, H, M, S; for (int i = 0; i < 8; i++) if (!isdigit((unsigned char)s[i])) return 0;
    if (sscanf(s, "%4d%2d%2d", &y, &m, &d) != 3 || !og_date_ok(y, m, d)) return 0;
    w->day = og_days(y, m, d); w->sec = -1; *z = 0; if (s[8] != 'T') return s[8] == 0;
    if (sscanf(s + 9, "%2d%2d%2d", &H, &M, &S) != 3 || H > 23 || M > 59 || S > 60) return 0;
    w->sec = H * 3600 + M * 60 + (S > 59 ? 59 : S); *z = s[15] == 'Z'; return 1;
}
static int og_rule(const char *s, OgRule *r) {      /* 0 = nao e uma regra; unsup = regra valida com partes que nao sabemos expandir */
    memset(r, 0, sizeof *r); r->itv = 1; r->wkst = 1; char b[600], *sv = NULL; if (strlen(s) >= sizeof b) return 0;
    snprintf(b, sizeof b, "%s", s);
    for (char *p = strtok_r(b, ";", &sv); p; p = strtok_r(NULL, ";", &sv)) {
        char *v = strchr(p, '='); if (!v) return 0;
        *v++ = 0;
        if (!strcmp(p, "FREQ")) { r->freq = !strcmp(v, "DAILY") ? 1 : !strcmp(v, "WEEKLY") ? 2 : !strcmp(v, "MONTHLY") ? 3 : !strcmp(v, "YEARLY") ? 4 : 0; if (!r->freq) { if (strcmp(v, "HOURLY") && strcmp(v, "MINUTELY") && strcmp(v, "SECONDLY")) return 0; r->freq = 1; r->unsup = 1; } }
        else if (!strcmp(p, "INTERVAL")) { r->itv = atoi(v); if (r->itv < 1 || r->itv > 10000) return 0; }
        else if (!strcmp(p, "COUNT")) { r->count = atoi(v); if (r->count < 1) return 0; }
        else if (!strcmp(p, "UNTIL")) { int z; if (!og_icsdt(v, &r->uw, &z)) return 0; r->until = z ? 2 : 1; r->uz = z ? og_ep(r->uw, "UTC") : 0; }
        else if (!strcmp(p, "WKST")) { for (int i = 0; i < 7; i++) if (!strcmp(v, g_og_by[i])) r->wkst = i; }
        else if (!strcmp(p, "BYMONTH")) { for (char *q = v; *q; ) { const int m = (int)strtol(q, &q, 10); if (m < 1 || m > 12) return 0; r->mon |= 1u << m; if (*q == ',') q++; else if (*q) return 0; } }
        else if (!strcmp(p, "BYMONTHDAY")) { for (char *q = v; *q; ) { const int m = (int)strtol(q, &q, 10); if (!m || m < -31 || m > 31 || r->nmd >= 32) return 0; r->md[r->nmd++] = (signed char)m; if (*q == ',') q++; else if (*q) return 0; } }
        else if (!strcmp(p, "BYSETPOS")) { for (char *q = v; *q; ) { const int m = (int)strtol(q, &q, 10); if (!m || m < -31 || m > 31 || r->npos >= 8) { r->unsup = 1; break; } r->pos[r->npos++] = (short)m; if (*q == ',') q++; else if (*q) return 0; } }
        else if (!strcmp(p, "BYDAY")) { for (char *q = v; *q; ) { const int o = isalpha((unsigned char)*q) ? 0 : (int)strtol(q, &q, 10); int d = -1; for (int i = 0; i < 7; i++) if (!strncmp(q, g_og_by[i], 2)) d = i;
            if (d < 0 || o < -53 || o > 53 || r->nby >= 24) return 0;
            r->by[r->nby].ord = (signed char)o; r->by[r->nby++].wd = (signed char)d; q += 2; if (*q == ',') q++; else if (*q) return 0; } }
        else r->unsup = 1;      /* BYWEEKNO, BYYEARDAY, BYHOUR, ... */
    }
    if (!r->freq) return 0;
    for (int i = 0; i < r->nby; i++) if (r->by[i].ord && (r->freq < 3 || (r->freq == 4 && !r->mon))) r->unsup = 1;
    if (r->npos && r->freq != 3 && !(r->freq == 4 && r->mon && !(r->mon & (r->mon - 1)))) r->unsup = 1;
    if (r->freq == 4 && r->nby && !r->mon) r->unsup = 1;
    return 1;
}
static unsigned og_mset(const OgRule *r, int y, int m, int mday0) {      /* dias do mes que a regra escolhe, um bit por dia */
    const int len = og_mlen(y, m), wd1 = og_wday(og_days(y, m, 1)); unsigned a = 0, b = 0, s;
    for (int i = 0; i < r->nby; i++) { const int f = 1 + (r->by[i].wd - wd1 + 7) % 7, o = r->by[i].ord;
        if (!o) for (int d = f; d <= len; d += 7) a |= 1u << d;
        else if (o > 0) { const int d = f + 7 * (o - 1); if (d <= len) a |= 1u << d; }
        else { int last = f; while (last + 7 <= len) last += 7; const int d = last + 7 * (o + 1); if (d >= 1) a |= 1u << d; } }
    for (int i = 0; i < r->nmd; i++) { const int d = r->md[i] > 0 ? r->md[i] : len + 1 + r->md[i]; if (d >= 1 && d <= len) b |= 1u << d; }
    s = r->nby && r->nmd ? a & b : r->nby ? a : r->nmd ? b : mday0 <= len ? 1u << mday0 : 0;
    if (r->npos && s) { int d[32], n = 0; for (int i = 1; i <= 31; i++) if (s >> i & 1) d[n++] = i; s = 0; for (int i = 0; i < r->npos; i++) { const int p = r->pos[i] > 0 ? r->pos[i] - 1 : n + r->pos[i]; if (p >= 0 && p < n) s |= 1u << d[p]; } }
    return s;
}
static int og_dur(const OgIt *it, int *days) {      /* duracao: "Nd" (dia inteiro) ou segundos */
    const char *d = og_get(it, "dur"); const int n = atoi(d); *days = *d && d[strlen(d) - 1] == 'd'; return n < 0 ? 0 : n;
}
/* as ocorrencias do item que tocam [a, b), em ordem, ate max. pts = 1: conta so o comeco (alarmes). Devolve quantas */
static int og_occ(const OgIt *it, double a, double b, int pts, OgOcc *out, int max) {
    OgW w0; if (max < 1 || !og_wparse(og_get(it, "start"), &w0)) return 0;
    const char *tz = w0.sec < 0 ? "" : og_get(it, "tz"), *ex = og_get(it, "exdate"), *rs = og_get(it, "repeat"); int isd, n = 0, dur = og_dur(it, &isd); if (w0.sec < 0 && !(isd && dur)) { dur = 1; isd = 1; }
    OgRule r; const int rec = *rs && og_rule(rs, &r) && !r.unsup;
    const int dd = isd ? dur : dur / 86400 + 1; const double lo = a / 86400 - dd - 2, hi = b / 86400 + 2;      /* so dias perto da janela pagam a conversao de fuso */
#define OG_EMIT(D) do { const OgW w = {(D), w0.sec}; if ((double)w.day >= lo && (double)w.day <= hi) { \
        char ds[24]; og_wstr(w, ds); const char *xp = *ex ? strstr(ex, ds) : NULL; \
        if (!xp) { OgOcc o; o.w = w; o.s = og_ep(w, tz); if (isd) { const OgW we = {w.day + dur, w0.sec}; o.e = og_ep(we, tz); } else o.e = o.s + dur; \
            if (pts ? (o.s >= a && o.s < b) : (o.s < b && (o.e > a || (o.e == o.s && o.s >= a)))) { out[n++] = o; if (n >= max) return n; } } } } while (0)
    if (!rec) { OG_EMIT(w0.day); return n; }
    int y0, m0, d0, cnt = 0; og_civil(w0.day, &y0, &m0, &d0); long k = 0;
    if (!r.count && lo > w0.day) {      /* sem COUNT: pula direto para perto da janela */
        const double gap = lo - w0.day; k = (long)(r.freq == 1 ? gap / r.itv : r.freq == 2 ? gap / (7.0 * r.itv) : r.freq == 3 ? gap / (31.0 * r.itv) : gap / (366.0 * r.itv)) - 1; if (k < 0) k = 0; }
    for (long it2 = 0; it2 < 400000; it2++, k++) {
        int c[400], nc = 0, first;
        if (r.freq == 1) { const int D = w0.day + (int)k * r.itv; int y, m, d; og_civil(D, &y, &m, &d); int ok = !r.mon || (r.mon >> m & 1);
            if (ok && r.nby) { ok = 0; for (int i = 0; i < r.nby; i++) if (r.by[i].wd == og_wday(D)) ok = 1; }
            if (ok && r.nmd) { ok = 0; for (int i = 0; i < r.nmd; i++) if (r.md[i] == d || r.md[i] == d - og_mlen(y, m) - 1) ok = 1; }
            first = D; if (ok) c[nc++] = D; }
        else if (r.freq == 2) { const int W0 = w0.day - (og_wday(w0.day) - r.wkst + 7) % 7 + 7 * r.itv * (int)k; first = W0;
            for (int i = 0; i < 7; i++) { const int D = W0 + i, wd = og_wday(D); int ok = !r.nby && wd == og_wday(w0.day); for (int j = 0; j < r.nby; j++) if (r.by[j].wd == wd) ok = 1; if (ok && r.mon) { int y, m, d; og_civil(D, &y, &m, &d); ok = r.mon >> m & 1; } if (ok) c[nc++] = D; } }
        else { int y = y0, ms = m0, me = m0; if (r.freq == 3) { const long mm = (long)m0 - 1 + k * r.itv; y = y0 + (int)(mm / 12); ms = me = (int)(mm % 12) + 1; } else { y = y0 + (int)k * r.itv; if (r.mon || r.nmd) { ms = 1; me = 12; } }
            if (y > 2300) return n;
            first = og_days(y, ms, 1);
            for (int m = ms; m <= me; m++) { if (r.mon && !(r.mon >> m & 1)) continue; const unsigned s = og_mset(&r, y, m, d0); for (int d = 1; d <= 31; d++) if (s >> d & 1) c[nc++] = og_days(y, m, d); } }
        if ((double)first > hi) return n;
        for (int i = 0; i < nc; i++) { if (c[i] < w0.day) continue;
            if (r.until == 1 && (c[i] > r.uw.day || (c[i] == r.uw.day && r.uw.sec >= 0 && w0.sec > r.uw.sec))) return n;
            if (r.until == 2 && c[i] >= r.uw.day - 1) { const OgW w = {c[i], w0.sec}; if (w0.sec < 0 ? c[i] > r.uw.day : og_ep(w, tz) > r.uz) return n; }
            if (r.count && ++cnt > r.count) return n;
            OG_EMIT(c[i]); }
    }
#undef OG_EMIT
    return n;
}
static int og_next(const OgIt *it, double t, OgOcc *o) {      /* primeira ocorrencia que comeca depois de t */
    return og_occ(it, t + 1, t + 400 * 86400.0, 1, o, 1) || og_occ(it, t + 1, t + 3700 * 86400.0, 1, o, 1);
}
/* "weekly", "weekdays", "RRULE:FREQ=..." -> a regra no formato do ICS. until: "" ou uma data. 0 = nao entendeu, em err */
static int og_repeat(const char *in, const char *until, double now, char *out, size_t cap, char *err, size_t ecap) {
    static const char *const M[][2] = {{"daily", "FREQ=DAILY"}, {"weekly", "FREQ=WEEKLY"}, {"monthly", "FREQ=MONTHLY"}, {"yearly", "FREQ=YEARLY"}, {"annually", "FREQ=YEARLY"}, {"weekdays", "FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR"}, {"biweekly", "FREQ=WEEKLY;INTERVAL=2"}, {NULL, NULL}};
    char b[500]; out[0] = 0; while (*in == ' ') in++;
    if (!strncasecmp(in, "none", 5) || !strncasecmp(in, "no", 3) || !*in) return 1;
    snprintf(b, sizeof b, "%s", in); for (int i = 0; M[i][0]; i++) if (!strcasecmp(b, M[i][0])) snprintf(b, sizeof b, "%s", M[i][1]);
    if (!strncasecmp(b, "RRULE:", 6)) memmove(b, b + 6, strlen(b + 6) + 1);
    for (char *p = b; *p; p++) *p = (char)toupper((unsigned char)*p);
    if (until && *until) { OgW w; if (!og_when(until, now, NULL, &w)) { snprintf(err, ecap, "bad until '%s': " OG_WHEN_HELP, until); return 0; }
        int y, m, d; og_civil(w.day, &y, &m, &d); const size_t l = strlen(b); snprintf(b + l, sizeof b - l, ";UNTIL=%04d%02d%02d", y, m, d); }
    OgRule r; if (!og_rule(b, &r)) { snprintf(err, ecap, "bad repeat '%s': use daily, weekdays, weekly, biweekly, monthly, yearly, none, or an RRULE such as FREQ=WEEKLY;BYDAY=MO,WE or FREQ=MONTHLY;BYDAY=-1FR", in); return 0; }
    if (r.unsup) { snprintf(err, ecap, "repeat '%s' uses parts katana does not expand (supported: FREQ from DAILY to YEARLY, INTERVAL, COUNT, UNTIL, BYDAY, BYMONTHDAY, BYMONTH, BYSETPOS in monthly rules, WKST)", in); return 0; }
    snprintf(out, cap, "%s", b); return 1;
}
