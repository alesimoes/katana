/* ---------- defense/net/rules.c: regras de intrusao proprias (docs/network-defense.md, "Rules") ----------
 * Um arquivo de texto com regras "rule nome" e linhas "chave: valor". As mesmas regras valem para captura e para log: o leitor de cada um
 * monta um NdEv e chama nd_rules_run. Cada linha when: e obrigatoria; dentro dela " or " separa alternativas; unless: descarta.
 * count: N in T by campo [distinct campo] conta numa janela que desliza. */
enum { NDE_TCP = 1, NDE_UDP = 2, NDE_ICMP = 4, NDE_HTTP = 8, NDE_DNS = 16, NDE_TLS = 32, NDE_AUTH = 64, NDE_FIREWALL = 128, NDE_LINE = 256 };
static const char *const g_nde[] = { "tcp", "udp", "icmp", "http", "dns", "tls", "auth", "firewall", "line" };
enum { NDF_SRC, NDF_DST, NDF_SPORT, NDF_DPORT, NDF_SIZE, NDF_STATUS, NDF_FLAGS, NDF_PAYLOAD, NDF_METHOD, NDF_HOST, NDF_URI, NDF_PATH, NDF_AGENT, NDF_NAME, NDF_TYPE, NDF_VERSION, NDF_USER, NDF_PROGRAM, NDF_RESULT, NDF_LINE, NDF_N };
static const char *const g_ndf[] = { "src", "dst", "src_port", "dst_port", "size", "status", "flags", "payload", "method", "host", "uri", "decoded", "agent", "name", "type", "version", "user", "program", "result", "line" };
typedef struct { const char *p; size_t n; } NdS;
typedef struct { int kind; double t; int hsrc, hdst; NdIp src, dst; long long num[NDF_STATUS + 1]; NdS s[NDF_N]; } NdEv;      /* num: portas, tamanho, status; -1 = nao ha */
static void nd_ev(NdEv *e, int kind, double t) { memset(e, 0, sizeof *e); e->kind = kind; e->t = t; for (int i = 0; i <= NDF_STATUS; i++) e->num[i] = -1; }

enum { NDO_EQ, NDO_LT, NDO_GT, NDO_LE, NDO_GE, NDO_HAS, NDO_RE };
typedef struct { int f, op, neg; NdCidr *ip; int nip, cip; long long (*rg)[2]; int nrg, crg; char **st; int nst, cst; Rx *re; } NdCond;
typedef struct { NdCond *c; int n, cap, unless; } NdWhen;
typedef struct { double *t; uint64_t *v; int n, at, cap; } NdWin;      /* t[at..n): momentos dentro da janela */
typedef struct {
    char name[64], text[300], fix[400], cls[60]; int line, on, sev; NdWhen *w; int nw, cw;
    int cnt, by, dist; double win; NdMap keys; NdWin *q; int cq;
    long long hits; double first, last; NdMap who; long long *wn; int cwn; char ex[3][360]; int nex;
} NdRule;
typedef struct { NdRule *r; int n, cap; int costly; AuB err; int nerr; } NdRules;

static void nd_cond_free(NdCond *c) { free(c->ip); free(c->rg); for (int i = 0; i < c->nst; i++) free(c->st[i]); free(c->st); if (c->re) rx_free(c->re); }
static void nd_rules_free(NdRules *R) {
    for (int i = 0; i < R->n; i++) {
        NdRule *r = &R->r[i]; for (int j = 0; j < r->nw; j++) { for (int k = 0; k < r->w[j].n; k++) nd_cond_free(&r->w[j].c[k]); free(r->w[j].c); } free(r->w);
        for (int j = 0; j < r->keys.n && j < r->cq; j++) { free(r->q[j].t); free(r->q[j].v); } free(r->q); nd_map_free(&r->keys); nd_map_free(&r->who); free(r->wn);
    }
    free(R->r); au_free(&R->err); memset(R, 0, sizeof *R);
}
static int nd_word(const char *s, size_t n, const char *const *l, int c) { for (int i = 0; i < c; i++) if (strlen(l[i]) == n && !strncasecmp(l[i], s, n)) return i; return -1; }
static int nd_isnum(int f) { return f >= NDF_SPORT && f <= NDF_STATUS; }
/* uma condicao: campo operador valor. *pp anda ate depois dela */
static int nd_cond(const char **pp, const char *e, NdCond *c, char *err) {
    const char *p = *pp; memset(c, 0, sizeof *c); while (p < e && *p == ' ') p++;
    if (e - p > 4 && !strncmp(p, "not ", 4)) { c->neg = 1; p += 4; while (p < e && *p == ' ') p++; }
    const char *a = p; while (p < e && (isalnum((unsigned char)*p) || *p == '_')) p++;
    c->f = nd_word(a, (size_t)(p - a), g_ndf, NDF_N); if (c->f < 0) return au_fail(err, "unknown field \"%.*s\"", (int)(p - a > 40 ? 40 : p - a), a);
    while (p < e && *p == ' ') p++;
    static const struct { const char *t; int op, neg; } OP[] = { { "!=", NDO_EQ, 1 }, { "<=", NDO_LE, 0 }, { ">=", NDO_GE, 0 }, { "!~", NDO_RE, 1 }, { "=", NDO_EQ, 0 }, { "<", NDO_LT, 0 }, { ">", NDO_GT, 0 }, { "~", NDO_RE, 0 }, { "in ", NDO_EQ, 0 }, { "contains ", NDO_HAS, 0 } };
    int k = 0; for (; k < 10; k++) if ((size_t)(e - p) >= strlen(OP[k].t) && !strncmp(p, OP[k].t, strlen(OP[k].t))) break;
    if (k == 10) return au_fail(err, "after %s use = != < > <= >= in contains ~ !~", g_ndf[c->f]);
    c->op = OP[k].op; c->neg ^= OP[k].neg; p += strlen(OP[k].t); while (p < e && *p == ' ') p++;
    if (c->op == NDO_RE) {
        const char *b = p, *z = e; AuB t = {0};
        if (p < e && *p == '/') { b = ++p; while (p < e && *p != '/') p += *p == '\\' && p + 1 < e ? 2 : 1; if (p >= e) return au_fail(err, "regular expression without the closing /"); z = p++; } else p = e;
        while (z > b && p == e && z[-1] == ' ') z--;
        for (const char *q = b; q < z; q++) { if (*q == '\\' && q + 1 < z && q[1] == '/') q++; au_put(&t, (unsigned char)*q); }
        char re[160]; if (!t.n) { au_free(&t); return au_fail(err, "empty regular expression"); }
        c->re = rx_compile((char *)t.p, t.n, RX_I, re, sizeof re); au_free(&t); if (!c->re) return au_fail(err, "regular expression: %.150s", re);
        if (c->re->ngroups > 64) return au_fail(err, "too many groups in the regular expression; use (?:...)");
        if (nd_isnum(c->f)) return au_fail(err, "%s is a number: use = < > in", g_ndf[c->f]);
        *pp = p; return 1;
    }
    for (int more = 1; more;) {      /* lista separada por virgula */
        while (p < e && *p == ' ') p++;
        char v[300]; size_t n = 0; const int quoted = p < e && *p == '"';
        if (p < e && *p == '"') { for (p++; p < e && *p != '"'; p++) { if (*p == '\\' && p + 1 < e) { p++; if (*p == 'x' && e - p > 2) { char h[3] = { p[1], p[2], 0 }; if (n < 299) v[n++] = (char)strtol(h, NULL, 16); p += 2; continue; } } if (n < 299) v[n++] = *p; } if (p >= e) return au_fail(err, "text without the closing quote"); p++; }
        else while (p < e && *p != ',' && *p != ' ') { if (n < 299) v[n++] = *p; p++; }
        v[n] = 0; while (p < e && *p == ' ' && p + 1 < e && p[1] == ',') p++;
        if (!n && !quoted) return au_fail(err, "%s without a value", g_ndf[c->f]);
        if (c->f <= NDF_DST) {
            static const char *const L[] = { "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8", "169.254.0.0/16", "100.64.0.0/10", "fc00::/7", "fe80::/10", "::1" };
            const int loc = !strcmp(v, "local"); if (c->op != NDO_EQ) return au_fail(err, "%s takes = or in with addresses, ranges (10.0.0.0/8) or local", g_ndf[c->f]);
            for (int i = 0; i < (loc ? 9 : 1); i++) { NdCidr x; const char *w = loc ? L[i] : v; if (!nd_cidr_parse(w, strlen(w), &x)) return au_fail(err, "\"%.60s\" is not an address, a range or local", v); *ND_PUSH(c->ip, c->nip, c->cip) = x; }
        } else if (nd_isnum(c->f)) {
            char *x, *y; long long lo = strtoll(v, &x, 10), hi = lo; if (x == v || c->op == NDO_HAS) return au_fail(err, "%s needs a number", g_ndf[c->f]);
            if (*x == '-') { hi = strtoll(x + 1, &y, 10); if (y == x + 1 || *y) return au_fail(err, "bad range \"%.40s\"", v); } else if (*x) return au_fail(err, "bad number \"%.40s\"", v);
            long long (*r)[2] = ND_PUSH(c->rg, c->nrg, c->crg); (*r)[0] = lo; (*r)[1] = hi;
        } else { if (c->op != NDO_EQ && c->op != NDO_HAS) return au_fail(err, "%s is text: use = in contains ~", g_ndf[c->f]); *ND_PUSH(c->st, c->nst, c->cst) = nd_dup(v, n); }
        more = p < e && *p == ','; p += more;
    }
    *pp = p; return 1;
}
static void nd_rule_err(NdRules *R, const char *file, int ln, const char *m) { if (R->nerr++ < 20) au_fmt(&R->err, "%s:%d: %s\n", file, ln, m); }
static void nd_rule_end(NdRules *R, const char *file) {
    if (!R->n) return;
    NdRule *r = &R->r[R->n - 1]; char m[200]; if (r->sev < 0) r->sev = ND_MED;
    if (!r->on) { snprintf(m, sizeof m, "rule %s has no on: line (tcp udp icmp http dns tls auth firewall line)", r->name); nd_rule_err(R, file, r->line, m); }
    int pos = 0; for (int i = 0; i < r->nw; i++) pos += !r->w[i].unless;
    if (!pos && !r->cnt) { snprintf(m, sizeof m, "rule %s matches every event: add a when: or a count: line", r->name); nd_rule_err(R, file, r->line, m); }
}
static void nd_rules_load(NdRules *R, const char *file, const char *s, size_t n) {
    const char *p = s, *e = s + n, *l; size_t ln; int no = 0, start = R->n, skip = 1; char err[240]; const char *base = strrchr(file, '/'); base = base ? base + 1 : file;
    while (nd_line(&p, e, &l, &ln)) {
        no++; while (ln && isspace((unsigned char)*l)) { l++; ln--; } while (ln && isspace((unsigned char)l[ln - 1])) ln--;
        if (!ln || *l == '#') continue;
        if (ln > 5 && !strncmp(l, "rule ", 5)) {
            if (R->n > start) nd_rule_end(R, base);
            char nm[64]; snprintf(nm, sizeof nm, "%.*s", (int)(ln - 5 > 63 ? 63 : ln - 5), l + 5); skip = 0;
            for (int i = 0; i < R->n; i++) if (!strcmp(R->r[i].name, nm)) nd_rule_err(R, base, no, "a rule with this name already exists");
            NdRule *r = ND_PUSH(R->r, R->n, R->cap); snprintf(r->name, sizeof r->name, "%s", nm); r->line = no; r->sev = -1; r->by = r->dist = -1; continue;
        }
        const char *c = memchr(l, ':', ln); if (!c || skip) { nd_rule_err(R, base, no, skip ? "text before the first \"rule name\"" : "expected \"key: value\""); continue; }
        NdRule *r = &R->r[R->n - 1]; const size_t kl = (size_t)(c - l); const char *v = c + 1, *ve = l + ln; while (v < ve && *v == ' ') v++;
        const int vl = (int)(ve - v);
        #define ND_IS(k) (kl == sizeof k - 1 && !memcmp(l, k, kl))
        if (ND_IS("on")) { for (const char *q = v; q < ve;) { const char *a = q; while (q < ve && *q != ' ' && *q != ',') q++; const int k = nd_word(a, (size_t)(q - a), g_nde, 9); if (k < 0) nd_rule_err(R, base, no, "on: takes tcp udp icmp http dns tls auth firewall line"); else r->on |= 1 << k; while (q < ve && (*q == ' ' || *q == ',')) q++; } }
        else if (ND_IS("when") || ND_IS("unless")) {
            NdWhen *w = ND_PUSH(r->w, r->nw, r->cw); w->unless = *l == 'u'; const char *q = v;
            for (;;) {
                NdCond *k = ND_PUSH(w->c, w->n, w->cap); if (!nd_cond(&q, ve, k, err)) { nd_rule_err(R, base, no, err); break; }
                while (q < ve && *q == ' ') q++;
                if (q >= ve) break;
                if (ve - q > 3 && !strncmp(q, "or ", 3)) { q += 3; continue; }
                nd_rule_err(R, base, no, "only \" or \" may join conditions in one line; a second when: line means and"); break;
            }
        } else if (ND_IS("count")) {
            char by[24] = "", di[24] = "", u[8] = "", t[200]; double w = 0; int k = 0; snprintf(t, sizeof t, "%.*s", vl > 199 ? 199 : vl, v);
            const int g = sscanf(t, "%d in %lf%7[a-z] by %23s distinct %23s", &k, &w, u, by, di); w *= *u == 'm' ? 60 : *u == 'h' ? 3600 : 1;
            r->cnt = k; r->win = w; r->by = nd_word(by, strlen(by), g_ndf, NDF_N); r->dist = g == 5 ? nd_word(di, strlen(di), g_ndf, NDF_N) : -1;
            if (g < 4 || k < 2 || k > 100000 || w <= 0 || r->by < 0 || (g == 5 && r->dist < 0) || (g == 5 && k > 2000)) { nd_rule_err(R, base, no, "count: N in 60s by src [distinct dst_port] (N from 2 to 100000, 2000 with distinct; units s, m, h)"); r->cnt = 0; }
        } else if (ND_IS("severity")) { static const char *const S[] = { "info", "low", "medium", "high" }; r->sev = nd_word(v, (size_t)vl, S, 4); if (r->sev < 0) nd_rule_err(R, base, no, "severity: takes info, low, medium or high"); }
        else if (ND_IS("text")) snprintf(r->text, sizeof r->text, "%.*s", vl, v);
        else if (ND_IS("do")) snprintf(r->fix, sizeof r->fix, "%.*s", vl, v);
        else if (ND_IS("class")) snprintf(r->cls, sizeof r->cls, "%.*s", vl, v);
        else nd_rule_err(R, base, no, "unknown key: use on, when, unless, count, severity, text, do, class");
    }
    if (R->n > start) nd_rule_end(R, base);
}
static int nd_cond_ok(NdRules *R, const NdCond *c, const NdEv *e) {
    int ok = 0;
    if (c->f <= NDF_DST) { if (!(c->f ? e->hdst : e->hsrc)) return 0; const NdIp *a = c->f ? &e->dst : &e->src; for (int i = 0; i < c->nip && !ok; i++) ok = nd_cidr_has(&c->ip[i], a); }
    else if (nd_isnum(c->f)) {
        const long long v = e->num[c->f]; if (v < 0) return 0;
        for (int i = 0; i < c->nrg && !ok; i++) { const long long lo = c->rg[i][0], hi = c->rg[i][1]; ok = c->op == NDO_EQ ? v >= lo && v <= hi : c->op == NDO_LT ? v < lo : c->op == NDO_GT ? v > hi : c->op == NDO_LE ? v <= lo : v >= lo; }
    } else {
        const NdS s = e->s[c->f]; if (!s.p) return 0;
        if (c->op == NDO_RE) { long sp[2 * 65]; const int r = rx_search(c->re, s.p, (long)(s.n > 65536 ? 65536 : s.n), 0, sp); if (r < 0) R->costly++; ok = r == 1; }
        else for (int i = 0; i < c->nst && !ok; i++) { const size_t l = strlen(c->st[i]); ok = c->op == NDO_EQ ? l == s.n && !strncasecmp(c->st[i], s.p, l) : nd_has_ci(s.p, s.n, c->st[i]); }
    }
    return ok != c->neg;
}
static int nd_ev_key(const NdEv *e, int f, char *k, int cap) {      /* valor de um campo como chave; 0 se o evento nao tem */
    if (f <= NDF_DST) { if (!(f ? e->hdst : e->hsrc)) return 0; memcpy(k, f ? e->dst.b : e->src.b, 16); return 16; }
    if (nd_isnum(f)) { if (e->num[f] < 0) return 0; memcpy(k, &e->num[f], 8); return 8; }
    if (!e->s[f].p) return 0;
    const int n = e->s[f].n > (size_t)cap ? cap : (int)e->s[f].n; memcpy(k, e->s[f].p, (size_t)n); return n;
}
static void nd_ev_text(const NdEv *e, char *o, size_t cap) {      /* o evento numa linha, para a prova */
    size_t n = (size_t)snprintf(o, cap, "%s", e->t > 0 ? nd_time(e->t) : "");
    if (e->hsrc && n < cap) n += (size_t)snprintf(o + n, cap - n, " %s", nd_ip(&e->src));
    if (e->hdst && n < cap) n += (size_t)snprintf(o + n, cap - n, " -> %s", nd_ip(&e->dst));
    if (e->num[NDF_DPORT] >= 0 && n < cap) n += (size_t)snprintf(o + n, cap - n, " port %lld", e->num[NDF_DPORT]);
    if (e->num[NDF_STATUS] >= 0 && n < cap) n += (size_t)snprintf(o + n, cap - n, " status %lld", e->num[NDF_STATUS]);
    const int show[] = { NDF_USER, NDF_METHOD, NDF_HOST, NDF_URI, NDF_NAME, NDF_AGENT }; int any = 0;
    for (int i = 0; i < 6 && n < cap; i++) if (e->s[show[i]].n) { any = 1; n += (size_t)snprintf(o + n, cap - n, " %s=\"%s\"", g_ndf[show[i]], nd_clean(e->s[show[i]].p, e->s[show[i]].n, 130)); }
    const int alt = e->s[NDF_LINE].n ? NDF_LINE : NDF_PAYLOAD; if (!any && e->s[alt].n && n < cap) snprintf(o + n, cap - n, " \"%s\"", nd_clean(e->s[alt].p, e->s[alt].n, 180));
}
static int nd_rules_run(NdRules *R, const NdEv *e) {      /* devolve a maior gravidade entre as regras que casaram */
    int fired = 0;
    for (int i = 0; i < R->n; i++) {
        NdRule *r = &R->r[i]; if (!(r->on & e->kind)) continue;
        int ok = 1; for (int j = 0; j < r->nw && ok; j++) { int any = 0; for (int k = 0; k < r->w[j].n && !any; k++) any = nd_cond_ok(R, &r->w[j].c[k], e); ok = any != r->w[j].unless; }
        if (!ok) continue;
        char k[260]; int kl;
        if (r->cnt) {
            if (!(kl = nd_ev_key(e, r->by, k, sizeof k))) continue;
            const int id = nd_map(&r->keys, k, kl, 1); if (id < 0) continue;
            while (id >= r->cq) r->q = nd_grow(r->q, r->cq, &r->cq, sizeof *r->q);
            NdWin *w = &r->q[id]; uint64_t v = 0; if (r->dist >= 0) { char d[260]; const int dl = nd_ev_key(e, r->dist, d, sizeof d); if (!dl) continue; v = nd_hash(d, (size_t)dl); }
            while (w->at < w->n && w->t[w->at] < e->t - r->win) w->at++;
            if (r->dist >= 0) { int f = -1; for (int j = w->at; j < w->n; j++) if (w->v[j] == v) f = j; if (f >= 0) { memmove(w->t + f, w->t + f + 1, sizeof(double) * (size_t)(w->n - f - 1)); memmove(w->v + f, w->v + f + 1, sizeof(uint64_t) * (size_t)(w->n - f - 1)); w->n--; } }
            if (w->n == w->cap) {
                if (w->at) { memmove(w->t, w->t + w->at, sizeof(double) * (size_t)(w->n - w->at)); memmove(w->v, w->v + w->at, sizeof(uint64_t) * (size_t)(w->n - w->at)); w->n -= w->at; w->at = 0; }
                if (w->n * 2 >= w->cap) { w->cap = w->cap ? w->cap * 2 : 8; w->t = realloc(w->t, sizeof(double) * (size_t)w->cap); w->v = realloc(w->v, sizeof(uint64_t) * (size_t)w->cap); if (!w->t || !w->v) die("sem memoria"); }
            }
            w->t[w->n] = e->t; w->v[w->n++] = v; if (w->n - w->at < r->cnt) continue;
            w->n = w->at = 0;
        }
        if (r->sev > fired) fired = r->sev;
        if (!r->hits++) r->first = e->t;
        r->last = e->t; if (r->nex < 3) nd_ev_text(e, r->ex[r->nex++], sizeof r->ex[0]);
        if ((kl = nd_ev_key(e, r->by >= 0 ? r->by : NDF_SRC, k, sizeof k))) { r->who.max = 5000; const int id = nd_map(&r->who, k, kl, 1); if (id >= 0) { while (id >= r->cwn) r->wn = nd_grow(r->wn, r->cwn, &r->cwn, sizeof *r->wn); r->wn[id]++; } }
    }
    return fired;
}
static void nd_rules_report(NdRules *R, NdRep *rep) {
    for (int i = 0; i < R->n; i++) {
        NdRule *r = &R->r[i]; if (!r->hits) continue;
        AuB b = {0}; const int by = r->by >= 0 ? r->by : NDF_SRC;
        au_fmt(&b, "%lld %s%s", r->hits, r->cnt ? "time(s) over the count" : "event(s)", ""); if (r->first > 0) au_fmt(&b, ", %s to %s", nd_time(r->first), nd_time(r->last));
        if (r->who.n) {
            au_fmt(&b, "; %s (%d%s):", g_ndf[by], r->who.n, r->who.full ? "+" : ""); 
            for (int k = 0; k < 4; k++) { int m = -1; for (int j = 0; j < r->who.n; j++) if (r->wn[j] > 0 && (m < 0 || r->wn[j] > r->wn[m])) m = j; if (m < 0) break;
                if (by <= NDF_DST) { NdIp a; memcpy(a.b, r->who.e[m].k, 16); au_fmt(&b, " %s", nd_ip(&a)); } else if (nd_isnum(by)) { long long v; memcpy(&v, r->who.e[m].k, 8); au_fmt(&b, " %lld", v); } else au_fmt(&b, " %s", nd_clean(r->who.e[m].k, (size_t)r->who.e[m].kl, 60));
                au_fmt(&b, " x%lld", r->wn[m]); r->wn[m] = 0; }
        }
        for (int k = 0; k < r->nex; k++) au_fmt(&b, "\n    %s", r->ex[k]);
        char t[420]; snprintf(t, sizeof t, "%s (rule %s%s%s)", r->text[0] ? r->text : r->name, r->name, r->cls[0] ? ", " : "", r->cls); nd_add(rep, r->sev, t, r->fix, "%s", (char *)b.p); au_free(&b);
    }
    if (R->costly) nd_na(rep, "%d event(s) where a rule's regular expression passed its step limit: simplify the expression", R->costly);
}
/* regras de fabrica (a menos que only) mais o arquivo do usuario; 0 com o motivo em err se alguma tem erro */
static int nd_rules_open(NdRules *R, const char *user, int only, AuB *err) {
    char p[4400]; AuB b = {0}; memset(R, 0, sizeof *R);
    if (!only) { snprintf(p, sizeof p, "%s/default.rules", nd_dir()); if (nd_slurp(p, 1 << 20, &b)) nd_rules_load(R, p, (char *)b.p, b.n); else { au_fmt(err, "error: cannot read %s (set KATANA_NETDEF_DIR)\n", p); return 0; } b.n = 0; }
    if (user) { if (!nd_slurp(user, 1 << 20, &b)) { au_fmt(err, "error: cannot read the rules file %.200s\n", user); au_free(&b); return 0; } nd_rules_load(R, user, (char *)b.p, b.n); }
    au_free(&b); if (!R->nerr) return 1;
    au_fmt(err, "error: %d problem(s) in the rules:\n%s", R->nerr, (char *)R->err.p); return 0;
}
