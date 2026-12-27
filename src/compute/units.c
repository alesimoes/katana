/* ---------- compute: unidades, constantes fisicas e datas ----------
 * Unidade = fator exato (texto decimal lido como racional) vezes potencias das bases m kg s A K mol cd bit. */
enum { KU_M, KU_KG, KU_S, KU_A, KU_K, KU_MOL, KU_CD, KU_BIT };
typedef struct { const char *n; const char *f; signed char u[8]; int pre; } KuT;      /* pre: aceita prefixo do SI */
#define L1 {1}
static const KuT ku_tab[] = {
    {"m", "1", {1}, 1}, {"meter", "1", {1}, 1}, {"metre", "1", {1}, 1}, {"inch", "0.0254", {1}, 0}, {"in", "0.0254", {1}, 0}, {"ft", "0.3048", {1}, 0}, {"foot", "0.3048", {1}, 0}, {"feet", "0.3048", {1}, 0},
    {"yd", "0.9144", {1}, 0}, {"yard", "0.9144", {1}, 0}, {"mi", "1609.344", {1}, 0}, {"mile", "1609.344", {1}, 0}, {"nmi", "1852", {1}, 0}, {"angstrom", "1e-10", {1}, 0}, {"au", "149597870700", {1}, 0}, {"ly", "9460730472580800", {1}, 0}, {"lightyear", "9460730472580800", {1}, 0}, {"pc", "30856775814913673", {1}, 1}, {"parsec", "30856775814913673", {1}, 1},
    {"g", "0.001", {0, 1}, 1}, {"gram", "0.001", {0, 1}, 1}, {"tonne", "1000", {0, 1}, 0}, {"t", "1000", {0, 1}, 0}, {"lb", "0.45359237", {0, 1}, 0}, {"pound", "0.45359237", {0, 1}, 0}, {"oz", "0.028349523125", {0, 1}, 0}, {"ounce", "0.028349523125", {0, 1}, 0}, {"stone", "6.35029318", {0, 1}, 0}, {"arroba", "15", {0, 1}, 0},
    {"s", "1", {0, 0, 1}, 1}, {"sec", "1", {0, 0, 1}, 0}, {"second", "1", {0, 0, 1}, 1}, {"min", "60", {0, 0, 1}, 0}, {"minute", "60", {0, 0, 1}, 0}, {"h", "3600", {0, 0, 1}, 0}, {"hr", "3600", {0, 0, 1}, 0}, {"hour", "3600", {0, 0, 1}, 0}, {"day", "86400", {0, 0, 1}, 0}, {"week", "604800", {0, 0, 1}, 0}, {"month", "2629746", {0, 0, 1}, 0}, {"year", "31556952", {0, 0, 1}, 0},
    {"A", "1", {0, 0, 0, 1}, 1}, {"ampere", "1", {0, 0, 0, 1}, 1}, {"K", "1", {0, 0, 0, 0, 1}, 1}, {"kelvin", "1", {0, 0, 0, 0, 1}, 1}, {"mol", "1", {0, 0, 0, 0, 0, 1}, 1}, {"cd", "1", {0, 0, 0, 0, 0, 0, 1}, 1},
    {"bit", "1", {0, 0, 0, 0, 0, 0, 0, 1}, 1}, {"byte", "8", {0, 0, 0, 0, 0, 0, 0, 1}, 1}, {"B", "8", {0, 0, 0, 0, 0, 0, 0, 1}, 1},
    {"N", "1", {1, 1, -2}, 1}, {"newton", "1", {1, 1, -2}, 1}, {"kgf", "9.80665", {1, 1, -2}, 0}, {"lbf", "4.4482216152605", {1, 1, -2}, 0}, {"J", "1", {2, 1, -2}, 1}, {"joule", "1", {2, 1, -2}, 1}, {"cal", "4.184", {2, 1, -2}, 1}, {"Cal", "4184", {2, 1, -2}, 0}, {"Wh", "3600", {2, 1, -2}, 1}, {"eV", "1.602176634e-19", {2, 1, -2}, 1}, {"BTU", "1055.05585262", {2, 1, -2}, 0},
    {"W", "1", {2, 1, -3}, 1}, {"watt", "1", {2, 1, -3}, 1}, {"hp", "745.69987158227022", {2, 1, -3}, 0}, {"cv", "735.49875", {2, 1, -3}, 0}, {"Pa", "1", {-1, 1, -2}, 1}, {"pascal", "1", {-1, 1, -2}, 1}, {"bar", "100000", {-1, 1, -2}, 1}, {"atm", "101325", {-1, 1, -2}, 0}, {"psi", "6894.757293168361", {-1, 1, -2}, 0}, {"mmHg", "133.322387415", {-1, 1, -2}, 0}, {"torr", "133.32236842105263", {-1, 1, -2}, 0},
    {"Hz", "1", {0, 0, -1}, 1}, {"hertz", "1", {0, 0, -1}, 1}, {"rpm", "1/60", {0, 0, -1}, 0}, {"C", "1", {0, 0, 1, 1}, 1}, {"coulomb", "1", {0, 0, 1, 1}, 1}, {"V", "1", {2, 1, -3, -1}, 1}, {"volt", "1", {2, 1, -3, -1}, 1}, {"ohm", "1", {2, 1, -3, -2}, 1}, {"S", "1", {-2, -1, 3, 2}, 1}, {"F", "1", {-2, -1, 4, 2}, 1}, {"farad", "1", {-2, -1, 4, 2}, 1}, {"H", "1", {2, 1, -2, -2}, 1}, {"T", "1", {0, 1, -2, -1}, 1}, {"tesla", "1", {0, 1, -2, -1}, 1}, {"Wb", "1", {2, 1, -2, -1}, 1}, {"Ah", "3600", {0, 0, 1, 1}, 1},
    {"L", "0.001", {3}, 1}, {"l", "0.001", {3}, 1}, {"liter", "0.001", {3}, 1}, {"litre", "0.001", {3}, 1}, {"gal", "0.003785411784", {3}, 0}, {"gallon", "0.003785411784", {3}, 0}, {"qt", "0.000946352946", {3}, 0}, {"pint", "0.000473176473", {3}, 0}, {"cup", "0.0002365882365", {3}, 0}, {"floz", "0.0000295735295625", {3}, 0}, {"tbsp", "0.00001478676478125", {3}, 0}, {"tsp", "0.00000492892159375", {3}, 0},
    {"ha", "10000", {2}, 0}, {"hectare", "10000", {2}, 0}, {"acre", "4046.8564224", {2}, 0}, {"mph", "0.44704", {1, 0, -1}, 0}, {"kmh", "5/18", {1, 0, -1}, 0}, {"kph", "5/18", {1, 0, -1}, 0}, {"knot", "463/900", {1, 0, -1}, 0}, {"kn", "463/900", {1, 0, -1}, 0},
    {"bps", "1", {0, 0, -1, 0, 0, 0, 0, 1}, 1}, {"Gy", "1", {2, 0, -2}, 1}, {"Sv", "1", {2, 0, -2}, 1}, {"Bq", "1", {0, 0, -1}, 1}, {"lm", "1", {0, 0, 0, 0, 0, 0, 1}, 1}, {"lx", "1", {-2, 0, 0, 0, 0, 0, 1}, 1}, {"Da", "1.66053906660e-27", {0, 1}, 1},
    {"dozen", "12", {0}, 0}, {"percent", "0.01", {0}, 0}, {"ppm", "0.000001", {0}, 0},
};
static const struct { const char *n, *l; int e; } ku_pre[] = {{"da", "deca", 1}, {"h", "hecto", 2}, {"k", "kilo", 3}, {"M", "mega", 6}, {"G", "giga", 9}, {"T", "tera", 12}, {"P", "peta", 15}, {"E", "exa", 18}, {"d", "deci", -1}, {"c", "centi", -2}, {"m", "milli", -3}, {"u", "micro", -6}, {"n", "nano", -9}, {"p", "pico", -12}, {"f", "femto", -15}};
static KcV *kv_dec(const char *s) {      /* texto decimal ou a/b, exato */
    const char *sl = strchr(s, '/'); if (sl) { KcV *b = kv_dec(sl + 1); return kv_div(kv_dec(kc_strn(s, (size_t)(sl - s))), b); }
    KcL L = {s, s, 0, 0}; const int ng = *s == '-'; if (ng) L.p++;
    KcV *v = kp_number(&L)->v; return ng ? kv_neg(v) : v;
}
static const KuT *ku_exact(const char *s, size_t n) {
    for (size_t i = 0; i < sizeof ku_tab / sizeof *ku_tab; i++) if (strlen(ku_tab[i].n) == n && !strncmp(ku_tab[i].n, s, n)) return &ku_tab[i];
    if (n > 4 && s[n - 1] == 's') { const KuT *t = ku_exact(s, n - 1); if (t) return t; if (s[n - 2] == 'e') return ku_exact(s, n - 2); }      /* miles, inches */
    if (n > 3 && s[n - 1] == 's') return ku_exact(s, n - 1);
    return NULL;
}
static const KuT *ku_find(const char *s, int *e10, int *e2) {
    const size_t n = strlen(s); *e10 = *e2 = 0; const KuT *t = ku_exact(s, n); if (t) return t;
    if (n >= 3 && s[1] == 'i' && strchr("KMGTPk", s[0]) && ((t = ku_exact(s + 2, n - 2))) && t->u[KU_BIT]) { *e2 = 10 * (int)(strchr("KMGTP", s[0] == 'k' ? 'K' : s[0]) - "KMGTP" + 1); return t; }      /* KiB */
    if (n == 2 && (s[0] == 'K') && (s[1] == 'B' || s[1] == 'b')) { *e10 = 3; return ku_exact(s[1] == 'B' ? "byte" : "bit", s[1] == 'B' ? 4 : 3); }
    if (n == 2 && s[1] == 'b' && strchr("kMGT", s[0])) { *e10 = s[0] == 'k' ? 3 : s[0] == 'M' ? 6 : s[0] == 'G' ? 9 : 12; return ku_exact("bit", 3); }
    for (size_t i = 0; i < sizeof ku_pre / sizeof *ku_pre; i++) for (int lg = 0; lg < 2; lg++) {
        const char *p = lg ? ku_pre[i].l : ku_pre[i].n; const size_t l = strlen(p);
        if (n > l && !strncmp(s, p, l) && (t = ku_exact(s + l, n - l)) && t->pre && (strlen(t->n) > 3) == lg) { *e10 = ku_pre[i].e; return t; }
    }
    return NULL;
}
static int ku_known(const char *s) { int a, b; return ku_find(s, &a, &b) != NULL || !strcmp(s, "degC") || !strcmp(s, "degF") || !strcmp(s, "celsius") || !strcmp(s, "fahrenheit") || !strcmp(s, "deg") || !strcmp(s, "rad"); }
static KcV *ku_value(const char *s) {      /* a unidade como valor; NULL se nao e unidade */
    int e, e2; const KuT *t = ku_find(s, &e, &e2); if (!t) return NULL;
    KcV *f = kv_dec(t->f); if (e) f = kv_mul(f, kv_pow(kv_i(10), kv_i(e)));
    if (e2) f = kv_mul(f, kv_b(kb_shl(kb_u64(1), e2)));
    int any = 0; for (int i = 0; i < 8; i++) any |= t->u[i];
    if (!any) return f;
    KcV *r = kv_new(KT_QTY); memcpy(r->u.u, t->u, 8); r->u.v = f; return r;
}
static void ku_dims(KcS *s, const signed char *u) {
    static const char *const b[] = {"m", "kg", "s", "A", "K", "mol", "cd", "bit"}; static const struct { const char *n; signed char u[8]; } nm[] = {{"N", {1, 1, -2}}, {"J", {2, 1, -2}}, {"W", {2, 1, -3}}, {"Pa", {-1, 1, -2}}, {"V", {2, 1, -3, -1}}, {"ohm", {2, 1, -3, -2}}, {"C", {0, 0, 1, 1}}, {"F", {-2, -1, 4, 2}}};
    for (size_t i = 0; i < sizeof nm / sizeof *nm; i++) if (!memcmp(u, nm[i].u, 8)) { ks_put(s, nm[i].n); return; }
    int k = 0, d = 0; for (int i = 0; i < 8; i++) if (u[i] > 0) { ks_fmt(s, "%s%s", k++ ? "*" : "", b[i]); if (u[i] > 1) ks_fmt(s, "^%d", u[i]); } else if (u[i]) d++;
    if (!d) return;
    if (!k) ks_put(s, "1");
    ks_put(s, d > 1 ? "/(" : "/"); k = 0; for (int i = 0; i < 8; i++) if (u[i] < 0) { ks_fmt(s, "%s%s", k++ ? "*" : "", b[i]); if (u[i] < -1) ks_fmt(s, "^%d", -u[i]); }
    if (d > 1) ks_put(s, ")");
}
static int ku_temp(const char *s) { return !strcmp(s, "degC") || !strcmp(s, "celsius") ? 'C' : !strcmp(s, "degF") || !strcmp(s, "fahrenheit") ? 'F' : !strcmp(s, "K") || !strcmp(s, "kelvin") ? 'K' : 0; }
static KcV *ku_tempconv(KcV *x, int a, int b) {
    KcV *off = kv_dec("273.15"), *ff = kv_dec("459.67"), *r = kv_ii(5, 9);
    KcV *k = a == 'C' ? kv_add(x, off) : a == 'F' ? kv_mul(kv_add(x, ff), r) : x;
    return b == 'C' ? kv_sub(k, off) : b == 'F' ? kv_sub(kv_div(k, r), ff) : k;
}
static KcV *ku_show(KcV *v, KcV *unit, const char *txt) {      /* v em 'unit' */
    static const signed char z[8] = {0}; const signed char *a = v->t == KT_QTY ? v->u.u : z, *b = unit->t == KT_QTY ? unit->u.u : z;
    if (memcmp(a, b, 8)) { KcS p = {0}, q = {0}; ku_dims(&p, a); ku_dims(&q, b); kc_fail("cannot convert %s to %s: the dimensions differ (%s and %s). Next: check the units; for fuel use or prices divide first", v->t == KT_QTY ? "this quantity" : "a plain number", txt, p.p ? p.p : "none", q.p ? q.p : "none"); }
    KcV *r = kv_new(KT_QTY); memcpy(r->u.u, a, 8); r->u.v = v->t == KT_QTY ? v->u.v : v; r->u.dv = kv_div(r->u.v, unit->t == KT_QTY ? unit->u.v : unit); r->u.disp = txt; return r;
}
static const struct { const char *n, *v; signed char u[8]; } ku_const[] = {
    {"speed_of_light", "299792458", {1, 0, -1}}, {"planck", "6.62607015e-34", {2, 1, -1}}, {"boltzmann", "1.380649e-23", {2, 1, -2, 0, -1}}, {"elementary_charge", "1.602176634e-19", {0, 0, 1, 1}}, {"avogadro", "6.02214076e23", {0, 0, 0, 0, 0, -1}},
    {"gravitational_constant", "6.67430e-11", {3, -1, -2}}, {"standard_gravity", "9.80665", {1, 0, -2}}, {"electron_mass", "9.1093837139e-31", {0, 1}}, {"proton_mass", "1.67262192595e-27", {0, 1}}, {"gas_constant", "8.31446261815324", {2, 1, -2, 0, -1, -1}}, {"vacuum_permittivity", "8.8541878188e-12", {-3, -1, 4, 2}}, {"stefan_boltzmann", "5.670374419e-8", {0, 1, -3, 0, -4}},
};

/* ---- datas: calendario gregoriano, segundos desde 1970 sem fuso ---- */
static int64_t kd_days(int64_t y, int m, int d) { y -= m <= 2; const int64_t era = (y >= 0 ? y : y - 399) / 400; const int64_t yo = y - era * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return era * 146097 + yo * 365 + yo / 4 - yo / 100 + dy - 719468; }
static void kd_civil(int64_t z, int64_t *y, int *m, int *d) { z += 719468; const int64_t era = (z >= 0 ? z : z - 146096) / 146097, de = z - era * 146097, yo = (de - de / 1460 + de / 36524 - de / 146096) / 365, dy = de - (365 * yo + yo / 4 - yo / 100), mp = (5 * dy + 2) / 153; *d = (int)(dy - (153 * mp + 2) / 5 + 1); *m = (int)(mp < 10 ? mp + 3 : mp - 9); *y = yo + era * 400 + (*m <= 2); }
static int64_t kd_fl(int64_t a, int64_t b) { return a / b - (a % b < 0); }
static int kd_leap(int64_t y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int kd_mdays(int64_t y, int m) { return m == 2 ? 28 + kd_leap(y) : 30 + ((m + (m > 7)) & 1); }
static KcV *kd_new(int64_t t, int hms) { if (t < -62135596800LL || t > 253402300799LL) kc_fail("the date is outside the years 1 to 9999. Next: check the number of days"); KcV *v = kv_new(KT_DATE); v->d.t = t; v->d.hms = hms; return v; }
static char *kc_datetext(int64_t t, int hms) { int64_t y; int m, d; const int64_t z = kd_fl(t, 86400); const int s = (int)(t - z * 86400); kd_civil(z, &y, &m, &d); char b[64]; int n = snprintf(b, sizeof b, "%04d-%02d-%02d", (int)y, m, d); if (hms || s) snprintf(b + n, sizeof b - (size_t)n, " %02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); return kc_str(b); }
static KcV *kd_parse(const char *s) {
    int y, m, d, h = 0, mi = 0, se = 0, n = 0;
    if (sscanf(s, "%4d-%2d-%2d%n", &y, &m, &d, &n) != 3 || !n) kc_fail("\"%.40s\" is not a date I can read without guessing the order. Next: write it as \"YYYY-MM-DD\" or \"YYYY-MM-DD HH:MM:SS\"", s);
    const char *q = s + n; int hms = 0; if (*q == 'T' || *q == ' ') { q++; if (*q) { n = 0; const int k = sscanf(q, "%2d:%2d%n:%2d%n", &h, &mi, &n, &se, &n); if (k < 2) kc_fail("the time in \"%.40s\" was not understood. Next: write HH:MM or HH:MM:SS", s); hms = 1; q += n; } }
    if (*q) kc_fail("extra text after the date in \"%.40s\" (time zones are not supported). Next: write \"YYYY-MM-DD HH:MM:SS\"", s);
    if (y < 1 || m < 1 || m > 12 || d < 1 || d > kd_mdays(y, m) || h > 23 || h < 0 || mi > 59 || mi < 0 || se > 59 || se < 0) kc_fail("\"%.40s\" does not exist in the calendar. Next: check the day and the month (YYYY-MM-DD)", s);
    return kd_new(kd_days(y, m, d) * 86400 + h * 3600 + mi * 60 + se, hms);
}
static KcV *kd_get(KcV *v) { if (v->t == KT_STR) return kd_parse(v->s); if (v->t != KT_DATE) kc_fail("a date is needed, not %s. Next: pass \"YYYY-MM-DD\" in quotes", kv_tn[v->t]); return v; }
static KcV *kd_addmonths(KcV *a, int64_t k) { int64_t y; int m, d; const int64_t z = kd_fl(a->d.t, 86400); kd_civil(z, &y, &m, &d); const int64_t t = y * 12 + m - 1 + k; y = kd_fl(t, 12); m = (int)(t - y * 12) + 1; if (d > kd_mdays(y, m)) d = kd_mdays(y, m); return kd_new(kd_days(y, m, d) * 86400 + a->d.t - z * 86400, a->d.hms); }
static KcV *kq_secs(KcV *s, const char *unit) { KcV *q = kv_new(KT_QTY); q->u.v = s; q->u.u[KU_S] = 1; return ku_show(q, ku_value(unit), unit); }
static KcV *kd_op(char op, KcV *a, KcV *b) {
    if (a->t == KT_STR) a = kd_parse(a->s);
    if (b->t == KT_STR) b = kd_parse(b->s);
    if (a->t == KT_DATE && b->t == KT_DATE && op == '-') { const int64_t d = a->d.t - b->d.t; return kq_secs(kv_i(d), d % 86400 ? "hours" : "days"); }
    if (b->t == KT_DATE && op == '+') { KcV *t = a; a = b; b = t; }
    if (a->t == KT_DATE && b->t == KT_QTY && (op == '+' || op == '-')) {
        static const signed char s[8] = {0, 0, 1}; if (memcmp(b->u.u, s, 8)) kc_fail("only a time can be added to a date. Next: use days, weeks, hours, e.g. date(\"2026-01-31\") + 90 days");
        KcV *v = b->u.v; if (v->t == KT_RAT) v = kv_b(kf_round(kv_kf(v)));
        const int64_t k = kv_int(v, "the time added", -400000000000LL, 400000000000LL); return kd_new(a->d.t + (op == '+' ? k : -k), a->d.hms || k % 86400);
    }
    if (kv_real(a) || kv_real(b)) kc_fail("a plain number cannot be combined with a date. Next: give it a unit, e.g. date(\"2026-01-31\") + 90 days, or use addmonths(d, n)");
    kc_fail("this operation on dates is not defined. Next: subtract two dates, or add/subtract a time (90 days, 3 hours)");
}
static int kd_wd(int64_t z) { return (int)(((z + 3) % 7 + 7) % 7); }      /* 0 = segunda */
static int64_t kd_workdays(int64_t a, int64_t b) {      /* dias uteis de a (incluido) ate b (fora) */
    if (a > b) return -kd_workdays(b, a);
    int64_t n = (b - a) / 7 * 5; for (int64_t z = b - (b - a) % 7; z < b; z++) if (kd_wd(z) < 5) n++;
    return n;
}
static void kd_iso(int64_t z, int *y, int *w) { const int64_t th = z - kd_wd(z) + 3; int64_t yy; int m, d; kd_civil(th, &yy, &m, &d); *y = (int)yy; *w = (int)((th - kd_days(yy, 1, 1)) / 7) + 1; }
