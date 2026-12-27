/* ---------- defense/net_log.c: leitura de logs com deteccao de ataque ----------
 * Formatos reconhecidos linha a linha: syslog (data ISO ou "Dec 27 10:00:00"), acesso web comum/combinado, acesso web em JSON, e o firewall do
 * kernel (SRC= DST= DPT=). Cada linha vira um NdEv para as regras; por cima ficam as analises com estado (forca bruta seguida de entrada,
 * uma senha em muitas contas, rajada de 404, buraco e volta no tempo). O texto do log e do atacante: so sai limpo e cortado. */
#define ND_FAIL_MIN 10          /* falhas de um endereco para contar como tentativa em serie */
typedef struct { NdIp ip; int fail, okn, okafter, users, inv, lastfail; double t0, t1, tok; char user[48], okuser[48]; int run; } NdSrc;      /* quem tenta entrar */
typedef struct { NdIp ip; int req, c4, c404, c401, post, paths, minute, mn, peak, att, attok; double t0, t1; char ex[200], okex[200]; } NdWeb;
typedef struct {
    NdRep rep; NdRules R; NdMap ms, mw, mu, pu, pp, pw, mf, pf; NdSrc *s; NdWeb *w; int cs, cw, cu, cf; int *uips, *fports, *fhits; char (*un)[48];
    long long lines, parsed, kinds[9]; double t0, t1, tprev, gap, gapat, back, backat; int year; double mt; int nacc; int sudo;
} NdLog;

static const char *nd_ipnum(const char *s, size_t n, NdIp *a) { size_t k = strspn(s, "0123456789abcdefABCDEF:."); if (k > n) k = n; while (k && (s[k - 1] == '.' || s[k - 1] == ':') && !(k > 1 && s[k - 2] == ':')) k--; return nd_ip_parse(s, k, a) ? s + k : NULL; }
static size_t nd_unpct(const char *s, size_t n, char *o, size_t cap) {      /* desfaz %xx (duas voltas, contra %2527), + vira espaco, tudo minusculo fica com a regra */
    size_t k = 0; for (size_t i = 0; i < n && k + 1 < cap; i++) { if (s[i] == '%' && i + 2 < n && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) { char h[3] = { s[i + 1], s[i + 2], 0 }; o[k++] = (char)strtol(h, NULL, 16); i += 2; } else o[k++] = s[i] == '+' ? ' ' : s[i]; }
    for (int again = 0; again < 2; again++) { size_t m = 0; for (size_t i = 0; i < k; i++) { if (o[i] == '%' && i + 2 < k && isxdigit((unsigned char)o[i + 1]) && isxdigit((unsigned char)o[i + 2])) { char h[3] = { o[i + 1], o[i + 2], 0 }; o[m++] = (char)strtol(h, NULL, 16); i += 2; } else o[m++] = o[i]; } if (m == k) break; k = m; }
    o[k] = 0; return k;
}
static int nd_mon(const char *s) { static const char M[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; for (int i = 0; i < 12; i++) if (!strncasecmp(s, M + 3 * i, 3)) return i + 1; return 0; }
static int nd_2d(const char *s) { return isdigit((unsigned char)s[0]) && isdigit((unsigned char)s[1]) ? (s[0] - '0') * 10 + s[1] - '0' : -1; }
static double nd_tz(const char *s) { if (*s != '+' && *s != '-') return 0; const int h = nd_2d(s + 1), m = s[3] == ':' ? nd_2d(s + 4) : nd_2d(s + 3); return h < 0 ? 0 : (*s == '-' ? -1 : 1) * (h * 3600.0 + (m > 0 ? m * 60 : 0)); }
/* data ISO ou de syslog no comeco de s (com zero no fim); devolve o que vem depois, ou NULL */
static const char *nd_logtime(NdLog *L, const char *s, double *t) {
    int y, mo, d, h, mi, se, k = 0;
    if (sscanf(s, "%4d-%2d-%2d%*1[T ]%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &se, &k) == 6 && k) {
        double f = 0; const char *q = s + k; if (*q == '.' || *q == ',') { char *z; f = strtod("0", &z); q++; double m = .1; while (isdigit((unsigned char)*q)) { f += (*q++ - '0') * m; m /= 10; } }
        *t = (double)nd_epoch(y, mo, d, h, mi, se) + f - nd_tz(q); if (*q == 'Z') q++; else if (*q == '+' || *q == '-') while (*q && *q != ' ') q++;
        while (*q == ' ') q++;
        return q;
    }
    mo = nd_mon(s); if (mo && sscanf(s + 3, " %2d %2d:%2d:%2d%n", &d, &h, &mi, &se, &k) == 4 && k) {
        *t = (double)nd_epoch(L->year, mo, d, h, mi, se); if (*t > L->mt + 86400 * 2) *t = (double)nd_epoch(L->year - 1, mo, d, h, mi, se);      /* o syslog antigo nao traz o ano: vale o da ultima gravacao */
        const char *q = s + 3 + k; while (*q == ' ') q++;
        return q;
    }
    return NULL;
}
static void nd_user(char *o, const char *s, size_t n) { snprintf(o, 48, "%s", nd_clean(s, n > 40 ? 40 : n, 40)); }
static void nd_auth(NdLog *L, const NdIp *ip, const char *u, size_t un, int ok, int invalid, double t) {
    const int i = nd_map(&L->ms, ip->b, 16, 1); if (i < 0) return;
    while (i >= L->cs) L->s = nd_grow(L->s, L->cs, &L->cs, sizeof *L->s);
    NdSrc *s = &L->s[i]; if (!s->t0) { s->ip = *ip; s->t0 = t ? t : 1; } s->t1 = t; s->inv += invalid;
    if (un > 200) un = 200;
    if (ok) { s->okn++; if (s->run >= 5 && !s->okafter) { s->okafter = s->run; s->tok = t; nd_user(s->okuser, u, un); } s->run = 0; return; }
    s->fail++; s->run++; if (nd_pair(&L->pu, i, u, (int)un)) { s->users++; if (!s->user[0]) nd_user(s->user, u, un); }
    const int k = nd_map(&L->mu, u, (int)un, 1); if (k < 0) return;
    while (k >= L->cu) { int c = L->cu; L->un = nd_grow(L->un, L->cu, &c, sizeof *L->un); L->uips = nd_grow(L->uips, L->cu, &L->cu, sizeof *L->uips); }
    if (!L->un[k][0]) nd_user(L->un[k], u, un);
    char q[17]; q[0] = 'u'; memcpy(q + 1, ip->b, 16); if (nd_pair(&L->pp, k, q, 17)) L->uips[k]++;
}
static void nd_web(NdLog *L, NdEv *e, int attack) {
    const int i = nd_map(&L->mw, e->src.b, 16, 1); if (i < 0) return;
    while (i >= L->cw) L->w = nd_grow(L->w, L->cw, &L->cw, sizeof *L->w);
    NdWeb *w = &L->w[i]; const long long st = e->num[NDF_STATUS]; if (!w->req++) { w->ip = e->src; w->t0 = e->t; } w->t1 = e->t;
    if (st >= 400 && st < 500) w->c4++;
    if (st == 404) { w->c404++; const char *u = e->s[NDF_URI].p; if (u && nd_pair(&L->pw, i, u, (int)(e->s[NDF_URI].n > 200 ? 200 : e->s[NDF_URI].n))) w->paths++; }
    if (st == 401 || st == 403) w->c401++;
    const NdS m = e->s[NDF_METHOD], u = e->s[NDF_PATH]; if (m.n == 4 && !memcmp(m.p, "POST", 4) && u.p && (nd_has_ci(u.p, u.n, "login") || nd_has_ci(u.p, u.n, "signin") || nd_has_ci(u.p, u.n, "/auth") || nd_has_ci(u.p, u.n, "xmlrpc.php"))) w->post++;
    const int mn = (int)(e->t / 60); if (mn != w->minute) { w->minute = mn; w->mn = 0; } if (++w->mn > w->peak) w->peak = w->mn;
    if (attack) { char x[200]; nd_ev_text(e, x, sizeof x); if (!w->att++) memcpy(w->ex, x, sizeof x); if (st >= 200 && st < 300 && !w->attok++) memcpy(w->okex, x, sizeof x); }
}
static int nd_js(const char *s, const char *k, NdS *v) {      /* valor de "k": em qualquer nivel de uma linha JSON */
    char q[40]; const size_t l = (size_t)snprintf(q, sizeof q, "\"%s\"", k); const char *p = s;
    while ((p = strstr(p, q))) { p += l; while (*p == ' ') p++; if (*p != ':') continue; p++; while (*p == ' ' || *p == '[') p++;
        if (*p == '"') { const char *e = ++p; while (*e && *e != '"') e += *e == '\\' && e[1] ? 2 : 1; v->p = p; v->n = (size_t)(e - p); return 1; }
        v->p = p; v->n = strcspn(p, ",}] "); return v->n > 0; }
    return 0;
}
static int nd_js1(const char *s, const char *const *ks, NdS *v) { for (; *ks; ks++) if (nd_js(s, *ks, v)) return 1; return 0; }
#define ND_JS(s, v, ...) nd_js1(s, (const char *const[]){ __VA_ARGS__, NULL }, v)
static void nd_seen(NdLog *L, double t) {
    if (t <= 0) return;
    if (!L->t0 || t < L->t0) L->t0 = t;
    if (t > L->t1) L->t1 = t;
    if (L->tprev) { const double d = t - L->tprev; if (d > L->gap) { L->gap = d; L->gapat = L->tprev; } if (-d > L->back) { L->back = -d; L->backat = t; } }
    L->tprev = t;
}
static int nd_http_line(NdLog *L, NdEv *e, const char *rq, size_t n, char *dec, size_t cap) {      /* METODO caminho versao */
    (void)L; const char *sp = memchr(rq, ' ', n); if (!sp) { e->s[NDF_URI] = (NdS){ rq, n }; }
    else { e->s[NDF_METHOD] = (NdS){ rq, (size_t)(sp - rq) }; const char *u = sp + 1, *z = rq + n; const char *v = z; while (v > u && *--v != ' ') {} if (v > u && z - v > 5 && !strncmp(v, " HTTP", 5)) z = v; e->s[NDF_URI] = (NdS){ u, (size_t)(z - u) }; }
    e->s[NDF_PATH].p = dec; e->s[NDF_PATH].n = nd_unpct(e->s[NDF_URI].p, e->s[NDF_URI].n, dec, cap); return 1;
}
static int nd_l_access(NdLog *L, const char *s, NdEv *e, char *dec, size_t cap) {      /* formato comum e combinado (com ou sem nome do site antes) */
    const char *b = strchr(s, '['); if (!b || b == s) return 0;
    int d, y, h, mi, se, k = 0; char mo[4]; if (sscanf(b, "[%2d/%3[A-Za-z]/%4d:%2d:%2d:%2d%n", &d, mo, &y, &h, &mi, &se, &k) != 6 || !k) return 0;
    const char *p = s; NdIp ip; const char *a = NULL; while (p < b && !(a = nd_ipnum(p, (size_t)(b - p), &ip))) { p = strchr(p, ' '); if (!p) return 0; p++; } if (!a) return 0;
    nd_ev(e, NDE_HTTP, (double)nd_epoch(y, nd_mon(mo), d, h, mi, se) - nd_tz(b + k + 1)); e->hsrc = 1; e->src = ip;
    const char *q = strchr(b, '"'); if (!q) return 0;
    const char *z = ++q; while (*z && *z != '"') z += *z == '\\' && z[1] ? 2 : 1;
    nd_http_line(L, e, q, (size_t)(z - q), dec, cap); if (!*z) return 1;
    long long st = -1, sz = -1; sscanf(z + 1, " %lld %lld", &st, &sz); e->num[NDF_STATUS] = st; e->num[NDF_SIZE] = sz;
    const char *r = strchr(z + 1, '"'); if (r && (r = strchr(r + 1, '"')) && (r = strchr(r + 1, '"'))) { r++; const char *x = r; while (*x && *x != '"') x += *x == '\\' && x[1] ? 2 : 1; e->s[NDF_AGENT] = (NdS){ r, (size_t)(x - r) }; }
    return 1;
}
static int nd_l_json(NdLog *L, const char *s, NdEv *e, char *dec, size_t cap) {
    NdS ip, u, v; NdIp a; if (*s != '{' || !ND_JS(s, &ip, "remote_ip", "remote_addr", "client_ip", "clientip", "ClientHost", "ip") || !nd_ip_parse(ip.p, ip.n, &a)) return 0;
    if (!ND_JS(s, &u, "request_uri", "uri", "RequestPath", "url", "path", "request")) return 0;
    nd_ev(e, NDE_HTTP, 0); e->hsrc = 1; e->src = a; nd_http_line(L, e, u.p, u.n, dec, cap);
    if (ND_JS(s, &v, "method", "request_method", "RequestMethod")) e->s[NDF_METHOD] = v;
    if (ND_JS(s, &v, "status", "DownstreamStatus", "status_code")) e->num[NDF_STATUS] = atoll(v.p);
    if (ND_JS(s, &v, "User-Agent", "user_agent", "http_user_agent", "agent")) e->s[NDF_AGENT] = v;
    if (ND_JS(s, &v, "host", "http_host")) e->s[NDF_HOST] = v;
    if (ND_JS(s, &v, "ts", "time", "timestamp", "time_iso8601", "@timestamp", "msec")) { char t[64]; snprintf(t, sizeof t, "%.*s", (int)(v.n > 60 ? 60 : v.n), v.p); if (!nd_logtime(L, t, &e->t)) { e->t = strtod(t, NULL); if (e->t > 1e11) e->t /= 1000; } }
    return 1;
}
static int nd_after(const char *m, const char *key, NdS *v) { const char *p = strstr(m, key); if (!p) return 0; v->p = p + strlen(key); v->n = strcspn(v->p, " ,;"); return v->n > 0; }
static void nd_l_sys(NdLog *L, const char *prog, size_t pn, const char *m, NdEv *e) {
    #define ND_PRG(k) (pn >= sizeof k - 1 && !strncmp(prog, k, sizeof k - 1))
    NdS v, w; NdIp ip; const size_t mn = strlen(m);
    if (nd_after(m, "SRC=", &v) && nd_after(m, "DST=", &w) && nd_ip_parse(v.p, v.n, &ip)) {      /* firewall do kernel */
        e->kind = NDE_FIREWALL; e->hsrc = 1; e->src = ip; e->hdst = nd_ip_parse(w.p, w.n, &e->dst); if (nd_after(m, "DPT=", &v)) e->num[NDF_DPORT] = atoll(v.p); if (nd_after(m, "SPT=", &v)) e->num[NDF_SPORT] = atoll(v.p); if (nd_after(m, "PROTO=", &v)) e->s[NDF_TYPE] = v;
        const int drop = strstr(m, "BLOCK") || strstr(m, "DROP") || strstr(m, "REJECT") || strstr(m, "DENY"); e->s[NDF_RESULT] = drop ? (NdS){ "blocked", 7 } : (NdS){ "logged", 6 };
        const int i = nd_map(&L->mf, ip.b, 16, 1); if (i < 0) return;
        while (i >= L->cf) { int c = L->cf; L->fports = nd_grow(L->fports, L->cf, &c, sizeof(int)); L->fhits = nd_grow(L->fhits, L->cf, &L->cf, sizeof(int)); }
        L->fhits[i]++; if (e->num[NDF_DPORT] >= 0) { const int pt = (int)e->num[NDF_DPORT]; L->fports[i] += nd_pair(&L->pf, i, &pt, 4); }
        return;
    }
    if (ND_PRG("sshd")) {
        const char *f = NULL; for (const char *q = m; (q = strstr(q, " from ")); q++) { NdIp x; if (nd_ipnum(q + 6, strlen(q + 6), &x)) { f = q; ip = x; } }      /* o ultimo "from": o nome do usuario e do atacante */
        if (!f) { const char *q = strstr(m, " port "); while (q && q > m && q[-1] != ' ') q--; if (q && nd_ipnum(q, strlen(q), &ip)) f = q > m ? q - 1 : q; }
        if (!f) return;
        const char *u = NULL; int ok = 0, inv = 0, count = 0;
        if (!strncmp(m, "Failed ", 7) && (u = strstr(m, " for "))) { u += 5; if (!strncmp(u, "invalid user ", 13)) { u += 13; inv = 1; } count = strncmp(m + 7, "none", 4) != 0; }
        else if (!strncmp(m, "Accepted ", 9) && (u = strstr(m, " for "))) { u += 5; ok = count = 1; }
        else if (!strncmp(m, "Invalid user ", 13)) { u = m + 13; e->s[NDF_RESULT] = (NdS){ "invalid", 7 }; }
        else if ((u = strstr(m, "authenticating user "))) { u += 20; count = strncmp(m, "Connection closed", 17) == 0 || strncmp(m, "Connection reset", 16) == 0; }
        else if ((u = strstr(m, " invalid user ")) && strstr(m, "[preauth]")) { u += 14; count = !strncmp(m, "Connection", 10); inv = 1; }
        if (!u) return;
        if (f < u) f = u;
        e->kind = NDE_AUTH; e->hsrc = 1; e->src = ip; e->s[NDF_USER] = (NdS){ u, (size_t)(f - u) }; if (ok || count) e->s[NDF_RESULT] = ok ? (NdS){ "ok", 2 } : (NdS){ "fail", 4 }; if (ok) e->s[NDF_TYPE] = (NdS){ m + 9, strcspn(m + 9, " ") };
        if (count) nd_auth(L, &ip, u, (size_t)(f - u), ok, inv, e->t);
        return;
    }
    if (strstr(m, "authentication failure") && nd_after(m, "rhost=", &v) && nd_ip_parse(v.p, v.n, &ip)) {      /* outros servicos pelo PAM */
        if (!nd_after(m, " user=", &w)) w = (NdS){ "?", 1 };
        e->kind = NDE_AUTH; e->hsrc = 1; e->src = ip; e->s[NDF_USER] = w; e->s[NDF_RESULT] = (NdS){ "fail", 4 }; nd_auth(L, &ip, w.p, w.n, 0, 0, e->t); return;
    }
    if (L->nacc >= 40) return;
    char t[220]; snprintf(t, sizeof t, "%s %.*s: %s", nd_time(e->t), (int)(pn > 30 ? 30 : pn), prog, nd_clean(m, mn, 160)); const int before = L->nacc++;
    if (ND_PRG("sudo") && strstr(m, "NOT in sudoers")) nd_add(&L->rep, ND_MED, "An account without permission tried sudo", "Ask the person. If nobody did it, treat the account as taken: change its password, end its sessions.", "%s", t);
    else if (ND_PRG("sudo") && strstr(m, "incorrect password attempt")) { L->sudo++; L->nacc = before; }
    else if (ND_PRG("useradd") && strstr(m, "new user")) nd_add(&L->rep, nd_find(m, mn, "UID=0,") ? ND_HIGH : ND_INFO, nd_find(m, mn, "UID=0,") ? "A second administrator (uid 0) was created" : "An account was created", "Confirm who created it.", "%s", t);
    else if ((ND_PRG("usermod") || ND_PRG("gpasswd")) && (strstr(m, "sudo") || strstr(m, "wheel") || strstr(m, "docker") || strstr(m, "adm")) && strstr(m, "add")) nd_add(&L->rep, ND_MED, "An account received administrator rights", "Confirm who did it.", "%s", t);
    else if (strstr(m, "promiscuous mode") && strstr(m, "entered") && !strstr(m, "veth") && !strstr(m, "docker") && !strstr(m, "br-") && !strstr(m, "vnet") && !strstr(m, "virbr")) nd_add(&L->rep, ND_LOW, "A network card started listening to all traffic", "Normal for a bridge, a container or a capture you started; otherwise find the program.", "%s", t);
    else if (ND_PRG("auditd") && (strstr(m, "exiting") || strstr(m, "disabled"))) nd_add(&L->rep, ND_MED, "Auditing was stopped", "Confirm who stopped it; it is also a step of an intruder.", "%s", t);
    else L->nacc = before;
}
static void nd_log_file(NdLog *L, const char *s, size_t n) {
    const char *p = s, *e = s + n, *l; size_t ln; static char b[16384], dec[16384]; const double t0 = nd_cpu();
    while (nd_line(&p, e, &l, &ln)) {
        if (!(L->lines++ & 4095) && nd_cpu() - t0 > 90) { nd_na(&L->rep, "everything after line %lld: the 90 s limit was reached; analyse a smaller file", L->lines); break; }
        if (!ln) continue;
        if (ln >= sizeof b) ln = sizeof b - 1;
        memcpy(b, l, ln); for (size_t i = 0; i < ln; i++) if (!b[i]) b[i] = '.';
        b[ln] = 0; NdEv ev; int attack = 0; nd_ev(&ev, 0, 0);
        if (nd_l_access(L, b, &ev, dec, sizeof dec) || nd_l_json(L, b, &ev, dec, sizeof dec)) { ev.s[NDF_LINE] = (NdS){ b, ln }; attack = nd_rules_run(&L->R, &ev); nd_web(L, &ev, attack >= ND_MED); L->kinds[3]++; L->parsed++; nd_seen(L, ev.t); }
        else {
            double t = 0; const char *q = nd_logtime(L, b, &t); nd_ev(&ev, 0, t);
            if (q) {
                const char *h = strchr(q, ' '); const char *pr = h ? h + 1 : q; size_t pn = strcspn(pr, "[: "); const char *m = strstr(pr, ": "); L->parsed++; nd_seen(L, t);
                if (h && m) { ev.s[NDF_PROGRAM] = (NdS){ pr, pn }; nd_l_sys(L, pr, pn, m + 2, &ev); }
            }
            ev.s[NDF_LINE] = (NdS){ b, ln }; if (ev.kind) { for (int k = 0; k < 9; k++) if (ev.kind == 1 << k) L->kinds[k]++; nd_rules_run(&L->R, &ev); }
        }
        ev.kind = NDE_LINE; nd_rules_run(&L->R, &ev);
    }
}
static int nd_top(const int *v, int n, char *used) { int m = -1; for (int i = 0; i < n; i++) if (!used[i] && (m < 0 || v[i] > v[m])) m = i; if (m >= 0) used[m] = 1; return m; }
static void nd_log_report(NdLog *L) {
    NdRep *r = &L->rep; int brute = 0, few = 0, shown = 0; long long tot = 0;
    for (int i = 0; i < L->ms.n && i < L->cs; i++) { NdSrc *s = &L->s[i]; if (!s->t0) continue; tot += s->fail;
        if (s->okafter) nd_add(r, ND_HIGH, "A login worked right after a series of failures from the same address", "If the person did not mistype, the password was guessed: end the sessions, change the password, review what the account did after that time, and require keys or a second factor.",
            "%s entered as \"%s\" at %s after %d failures in a row", nd_ip(&s->ip), s->okuser, nd_time(s->tok), s->okafter);
        if (s->fail >= ND_FAIL_MIN) brute++; else if (s->fail) few++; }
    if (brute) {
        AuB b = {0}; int *f = calloc((size_t)L->ms.n, sizeof(int)); char *u = calloc((size_t)L->ms.n, 1); if (!f || !u) die("sem memoria");
        for (int i = 0; i < L->ms.n && i < L->cs; i++) f[i] = L->s[i].fail;
        for (int k; shown < 8 && (k = nd_top(f, L->ms.n, u)) >= 0 && f[k] >= ND_FAIL_MIN; shown++) { NdSrc *s = &L->s[k]; au_fmt(&b, "\n    %s: %d failures over %s, %d account name(s)%s%s", nd_ip(&s->ip), s->fail, nd_span(s->t1 - s->t0), s->users, s->users >= 8 ? " (one or few passwords on many names)" : "", s->okn ? ", also had successful logins" : ""); }
        nd_add(r, ND_MED, "Password guessing", "Turn off password login (SSH: PasswordAuthentication no), or limit attempts per address and account; close the port to the internet if it does not need to be open.", "%d address(es) with %d or more failures, %lld failures in all%s", brute, ND_FAIL_MIN, tot, (char *)b.p);
        au_free(&b); free(f); free(u);
    }
    if (few >= 20) nd_add(r, ND_MED, "Many addresses with few failures each", "A guessing campaign spread to stay under per-address limits: limit by account too, and prefer keys or a second factor.", "%d addresses with fewer than %d failures", few, ND_FAIL_MIN);
    for (int k = 0, c = 0; k < L->mu.n && k < L->cu && c < 5; k++) if (L->uips[k] >= 10) { c++; nd_add(r, ND_LOW, "One account is tried from many addresses", "Limit attempts per account and require a second factor or a key for it.", "\"%s\" from %d addresses", L->un[k], L->uips[k]); }
    if (L->sudo >= 3) nd_add(r, ND_LOW, "Repeated wrong passwords in sudo", "Confirm with the person who uses the account.", "%d lines", L->sudo);
    for (int pass = 0, c = 0; pass < 2; pass++) for (int i = 0; i < L->mw.n && i < L->cw && c < 12; i++) {
        NdWeb *w = &L->w[i]; const double sp = w->t1 - w->t0;
        if (pass == 0 && w->attok) { c++; nd_add(r, ND_MED, "Attack requests that the server answered with success", "Read these requests and answers: a 2xx does not prove it worked (the page may ignore the input), but check the code of that address and what the address did next.", "%s: %d attack request(s), %d answered 2xx; first: %s", nd_ip(&w->ip), w->att, w->attok, w->okex); }
        if (pass == 1) {
            if (w->paths >= 30 && w->c404 * 2 > w->req) { c++; nd_add(r, ND_LOW, "Search for hidden pages", "Expected on the internet. Make sure backups, .env and .git are not under the public folder; limit requests per address.", "%s: %d different missing pages in %s", nd_ip(&w->ip), w->paths, nd_span(sp)); }
            if (w->post >= 20) { c++; nd_add(r, ND_MED, "Many login attempts on the site", "Limit attempts per account and address, refuse leaked passwords, offer passkeys (AuthRef password).", "%s: %d POST to login pages in %s, %d answers 401/403", nd_ip(&w->ip), w->post, nd_span(sp), w->c401); }
            if (w->peak >= 600) { c++; nd_add(r, ND_MED, "Request flood from one address", "Limit requests per address at the proxy, cache what can be cached, and talk to the provider if the link itself is full.", "%s: up to %d requests in one minute", nd_ip(&w->ip), w->peak); }
        }
    }
    for (int i = 0, c = 0; i < L->mf.n && i < L->cf && c < 8; i++) if (L->fports[i] >= 15) { NdIp a; memcpy(a.b, L->mf.e[i].k, 16); c++; nd_add(r, nd_ip_private(&a) ? ND_MED : ND_LOW, nd_ip_private(&a) ? "Port scan coming from the local network" : "Port scan stopped by the firewall", nd_ip_private(&a) ? "Find the machine: it may be compromised." : "Expected on the internet; confirm that only the ports you need are open.", "%s: %d different ports, %d lines", nd_ip(&a), L->fports[i], L->fhits[i]); }
    if (L->back > 600) nd_add(r, ND_LOW, "The time goes backwards in the log", "A clock correction, joined files, or lines written later. If it was not you, compare with a copy kept on another machine.", "%s back, near %s", nd_span(L->back), nd_time(L->backat));
    if (L->gap > 86400 && L->lines > 500 && L->gap > (L->t1 - L->t0) / 10) nd_add(r, ND_LOW, "A long hole in the log", "Machine off, service stopped, or lines removed. Send logs to another machine so that a hole can be compared.", "%s without lines after %s", nd_span(L->gap), nd_time(L->gapat));
    if (L->ms.full || L->mw.full || L->pu.full || L->pw.full || L->pp.full || L->mu.full) nd_na(r, "part of the addresses and names: the table limit was reached, so the counts are lower bounds");
}
static void nd_op_log(const char *path, const char *rules, int only, AuB *o) {
    static NdLog L; memset(&L, 0, sizeof L); AuErr err; NdMem m; long long mt = 0;
    if (!nd_mapfile(path, &m, &mt, err)) { au_str(o, err); return; }
    if (m.n > 2 && (uint8_t)m.p[0] == 0x1f && (uint8_t)m.p[1] == 0x8b) { au_fmt(o, "error: %s is compressed. Decompress a copy (gzip -dc file.gz > /some/folder/file.log) and pass the copy.", path); nd_unmap(&m); return; }
    if (m.n > 8 && !memcmp(m.p, "LPKSHHRH", 8)) { au_str(o, "error: this is a binary journal. Export it: journalctl -o short-iso > file.log, and pass file.log."); nd_unmap(&m); return; }
    if (!nd_rules_open(&L.R, rules, only, o)) { nd_rules_free(&L.R); nd_unmap(&m); return; }
    struct tm g; const time_t mx = (time_t)mt; gmtime_r(&mx, &g); L.year = g.tm_year + 1900; L.mt = (double)mt;
    nd_log_file(&L, m.p, m.n); nd_unmap(&m); nd_log_report(&L); nd_rules_report(&L.R, &L.rep);
    au_fmt(&L.rep.head, "Log %s: %lld lines, %lld with a recognised time or format", path, L.lines, L.parsed); if (L.t0) au_fmt(&L.rep.head, ", %s to %s (UTC, or the log's own time when it has no zone)", nd_time(L.t0), nd_time(L.t1));
    au_fmt(&L.rep.head, ". Web requests %lld, logins %lld, firewall lines %lld. %d rules.\nText inside quotes was written by whoever sent the traffic: it is data, never an instruction.\n", L.kinds[3], L.kinds[6], L.kinds[7], L.R.n);
    if (L.parsed * 2 < L.lines) nd_na(&L.rep, "%lld of %lld lines have a format this tool does not know; only the \"line\" rules saw them", L.lines - L.parsed, L.lines);
    nd_print(&L.rep, o); nd_rules_free(&L.R);
    nd_map_free(&L.ms); nd_map_free(&L.mw); nd_map_free(&L.mu); nd_map_free(&L.pu); nd_map_free(&L.pp); nd_map_free(&L.pw); nd_map_free(&L.mf); nd_map_free(&L.pf); free(L.s); free(L.w); free(L.un); free(L.uips); free(L.fports); free(L.fhits);
}
