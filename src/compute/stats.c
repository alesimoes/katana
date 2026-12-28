/* ---------- compute: estatistica e probabilidade ----------
 * Momentos exatos quando os dados sao exatos. Distribuicoes pelas funcoes gama e beta incompletas (serie e fracao continua). */
static KcV *kv_sumv(const KcV *l) { KcV *s = kv_i(0); for (int i = 0; i < l->l.n; i++) s = kv_add(s, l->l.v[i]); return s; }
static KcV *kt_need(KcV *l, int min, const char *f) { if (l->t != KT_LIST) kc_fail("%s needs a list of numbers. Next: write %s([1, 2, 3])", f, f); if (l->l.n < min) kc_fail("%s needs at least %d value%s and got %d. Next: pass more data", f, min, min > 1 ? "s" : "", l->l.n); return l; }
static KcV *kt_mean(const KcV *l) { return kv_div(kv_sumv(l), kv_i(l->l.n)); }
static KcV *kt_cov(const KcV *a, const KcV *b, int dd) {      /* dd: 1 amostra, 0 populacao */
    if (a->l.n != b->l.n) kc_fail("the two lists have different sizes (%d and %d). Next: pass paired values", a->l.n, b->l.n);
    KcV *ma = kt_mean(a), *mb = kt_mean(b), *s = kv_i(0); for (int i = 0; i < a->l.n; i++) s = kv_add(s, kv_mul(kv_sub(a->l.v[i], ma), kv_sub(b->l.v[i], mb)));
    return kv_div(s, kv_i(a->l.n - dd));
}
static KcV *kt_sorted(const KcV *l) { KcV *r = kv_list(l->l.n); memcpy(r->l.v, l->l.v, (size_t)l->l.n * sizeof(KcV *)); for (int i = 0; i < l->l.n; i++) if (l->l.v[i]->t == KT_LIST || l->l.v[i]->t == KT_CPX || l->l.v[i]->t == KT_SYM) kc_fail("only plain values can be sorted. Next: pass a flat list of numbers"); qsort(r->l.v, (size_t)l->l.n, sizeof(KcV *), kvq_cmp); return r; }
static KcV *kt_quant(const KcV *l, KcV *q) {      /* interpolacao linear (inclusive), a do Excel e do numpy */
    if (kv_cmp(q, kv_i(0)) < 0 || kv_cmp(q, kv_i(1)) > 0) kc_fail("the quantile must be from 0 to 1. Next: use percentile(data, 95) for a percentage");
    KcV *s = kt_sorted(l), *p = kv_mul(q, kv_i(l->l.n - 1)), *f = kv_op('\\', p, kv_i(1)); const int i = (int)kv_x(f); if (i + 1 >= l->l.n) return s->l.v[l->l.n - 1];
    return kv_add(s->l.v[i], kv_mul(kv_sub(p, f), kv_sub(s->l.v[i + 1], s->l.v[i])));
}
static KcV *kt_mode(const KcV *l) {
    KcV *s = kt_sorted(l); int best = 0, n = 0, c = 0; KcV *o = kv_list(l->l.n);
    for (int i = 0; i < l->l.n; i++) { c = i && kv_eq(s->l.v[i], s->l.v[i - 1]) ? c + 1 : 1; if (c > best) { best = c; n = 0; } if (c == best) o->l.v[n++] = s->l.v[i]; }
    o->l.n = n; return n == 1 ? o->l.v[0] : o;
}
static double ks_lgam(double x) { int sg; return lgamma_r(x, &sg); }
static double ks_gammap(double a, double x, int up) {      /* gama incompleta regularizada P (ou Q com up) */
    if (!(a > 0) || x < 0) return kc_nan();
    if (x == 0) return up;
    const double l = a * log(x) - x - ks_lgam(a);
    if (x < a + 1) { double t = 1 / a, s = t; for (int n = 1; n < 100000; n++) { t *= x / (a + n); s += t; if (t < s * 1e-17) break; } const double p = s * exp(l); return up ? 1 - p : p; }
    double b = x + 1 - a, c = 1e300, d = 1 / b, h = d;
    for (int i = 1; i < 100000; i++) { const double an = -i * (i - a); b += 2; d = an * d + b; if (fabs(d) < 1e-300) d = 1e-300; c = b + an / c; if (fabs(c) < 1e-300) c = 1e-300; d = 1 / d; const double e = d * c; h *= e; if (fabs(e - 1) < 1e-16) break; }
    const double q = exp(l) * h; return up ? q : 1 - q;
}
static double ks_betai(double a, double b, double x) {      /* beta incompleta regularizada */
    if (!(a > 0) || !(b > 0)) return kc_nan();
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    if (x > (a + 1) / (a + b + 2)) return 1 - ks_betai(b, a, 1 - x);
    double c = 1, d = 1 - (a + b) * x / (a + 1); if (fabs(d) < 1e-300) d = 1e-300; d = 1 / d; double h = d;
    for (int m = 1; m < 100000; m++) {
        double an = m * (b - m) * x / ((a + 2 * m - 1) * (a + 2 * m)); d = 1 + an * d; if (fabs(d) < 1e-300) d = 1e-300; c = 1 + an / c; if (fabs(c) < 1e-300) c = 1e-300; d = 1 / d; h *= d * c;
        an = -(a + m) * (a + b + m) * x / ((a + 2 * m) * (a + 2 * m + 1)); d = 1 + an * d; if (fabs(d) < 1e-300) d = 1e-300; c = 1 + an / c; if (fabs(c) < 1e-300) c = 1e-300; d = 1 / d; const double e = d * c; h *= e; if (fabs(e - 1) < 1e-16) break;
    }
    return exp(ks_lgam(a + b) - ks_lgam(a) - ks_lgam(b) + a * log(x) + b * log1p(-x)) * h / a;
}
/* cdf por nome: n normal(mu, sd), t(df), c qui-quadrado(df), f(d1, d2), e exponencial(taxa), g gama(k, escala), b beta(a, b), u uniforme(a, b) */
static double ks_cdf(char k, double x, double a, double b) {
    switch (k) {
        case 'n': return 0.5 * erfc(-(x - a) / b / 1.4142135623730951);
        case 't': { const double p = 0.5 * ks_betai(a / 2, 0.5, a / (a + x * x)); return x > 0 ? 1 - p : p; }
        case 'c': return x <= 0 ? 0 : ks_gammap(a / 2, x / 2, 0);
        case 'f': return x <= 0 ? 0 : ks_betai(a / 2, b / 2, a * x / (a * x + b));
        case 'e': return x <= 0 ? 0 : -expm1(-a * x);
        case 'g': return x <= 0 ? 0 : ks_gammap(a, x / b, 0);
        case 'b': return ks_betai(a, b, x);
        default: return x <= a ? 0 : x >= b ? 1 : (x - a) / (b - a);
    }
}
static double ks_pdf(char k, double x, double a, double b) {
    switch (k) {
        case 'n': return exp(-0.5 * (x - a) * (x - a) / b / b) / (b * 2.5066282746310002);
        case 't': return exp(ks_lgam((a + 1) / 2) - ks_lgam(a / 2) - (a + 1) / 2 * log1p(x * x / a)) / sqrt(a * M_PI);
        case 'c': return x < 0 ? 0 : x == 0 ? (a == 2 ? 0.5 : a < 2 ? kc_nan() : 0) : exp((a / 2 - 1) * log(x) - x / 2 - a / 2 * M_LN2 - ks_lgam(a / 2));
        case 'f': return x <= 0 ? 0 : exp(0.5 * (a * log(a * x) + b * log(b) - (a + b) * log(a * x + b)) - log(x) + ks_lgam((a + b) / 2) - ks_lgam(a / 2) - ks_lgam(b / 2));
        case 'e': return x < 0 ? 0 : a * exp(-a * x);
        case 'g': return x <= 0 ? 0 : exp((a - 1) * log(x / b) - x / b - ks_lgam(a)) / b;
        case 'b': return x <= 0 || x >= 1 ? 0 : exp((a - 1) * log(x) + (b - 1) * log1p(-x) + ks_lgam(a + b) - ks_lgam(a) - ks_lgam(b));
        default: return x < a || x > b ? 0 : 1 / (b - a);
    }
}
static double ks_inv(char k, double p, double a, double b) {      /* bissecao em cima da cdf ate o limite do double */
    if (!(p > 0 && p < 1)) kc_fail("the probability must be between 0 and 1 (not included). Next: pass e.g. 0.975");
    if (k == 'e') return -log1p(-p) / a;
    if (k == 'u') return a + p * (b - a);
    const double mu = k == 'n' ? a : 0, sd = k == 'n' ? b : 1; double lo = k == 'n' || k == 't' ? -1 : 0, hi = 1;
    if (k == 'n' || k == 't') { const int up = p > 0.5; const double q = up ? 1 - p : p; while (ks_cdf(k, k == 'n' ? mu + sd * lo : lo, a, b) > q) lo *= 2; hi = 0;      /* na cauda de baixo, onde 1 - p nao perde digitos */
        for (int i = 0; i < 200; i++) { const double m = (lo + hi) / 2; if (m == lo || m == hi) break; if (ks_cdf(k, k == 'n' ? mu + sd * m : m, a, b) < q) lo = m; else hi = m; }
        const double z = (lo + hi) / 2; return k == 'n' ? mu + sd * (up ? -z : z) : up ? -z : z; }
    if (k != 'b') while (ks_cdf(k, hi, a, b) < p && hi < 1e300) hi *= 2;
    for (int i = 0; i < 1100; i++) { const double m = (lo + hi) / 2; if (m == lo || m == hi) break; if (ks_cdf(k, m, a, b) < p) lo = m; else hi = m; }
    return (lo + hi) / 2;
}
static KcV *kt_binompmf(int64_t n, int64_t k, KcV *p) {
    if (k < 0 || k > n) return kv_i(0);
    if (kv_exact(p) && (double)n * (double)(kb_bits(p->q.d) + 1) < 20000) return kv_mul(kv_b(kz_binom(kb_i64(n), k)), kv_mul(kv_pow(p, kv_i(k)), kv_pow(kv_sub(kv_i(1), p), kv_i(n - k))));
    const double q = kv_x(p); if (q <= 0 || q >= 1) return kv_i(q <= 0 ? k == 0 : k == n);
    return kv_d(exp(ks_lgam((double)n + 1) - ks_lgam((double)k + 1) - ks_lgam((double)(n - k) + 1) + (double)k * log(q) + (double)(n - k) * log1p(-q)));
}
static KcV *kt_linreg(const KcV *x, const KcV *y) {
    kt_need((KcV *)x, 2, "linreg"); kt_need((KcV *)y, 2, "linreg"); KcV *vx = kt_cov(x, x, 0), *c = kt_cov(x, y, 0), *vy = kt_cov(y, y, 0); if (kv_is0(vx)) kc_fail("all x values are equal, so there is no regression line. Next: check the data");
    KcV *b = kv_div(c, vx), *a = kv_sub(kt_mean(y), kv_mul(b, kt_mean(x))); static const char *const nm[] = {"slope", "intercept", "r2"};
    return KV_REC(nm, b, a, kv_is0(vy) ? kv_i(1) : kv_div(kv_mul(c, c), kv_mul(vx, vy)));
}
static KcV *kt_polyfit(const KcV *x, const KcV *y, int d) {      /* equacoes normais: exatas em racionais; com double, QR via pinv */
    if (x->t != KT_LIST || y->t != KT_LIST || x->l.n != y->l.n) kc_fail("polyfit needs x and y lists of the same size. Next: check the data");
    if (x->l.n <= d) kc_fail("a degree %d fit needs at least %d points and got %d. Next: lower the degree or add points", d, d + 1, x->l.n);
    KcV *A = kl_new(x->l.n, d + 1); for (int i = 0; i < x->l.n; i++) { KcV *p = kv_i(1); for (int j = d; j >= 0; j--) { KM(A, i, j) = p; p = kv_mul(p, x->l.v[i]); } }
    return kl_lstsq(A, y);
}
static KcV *kt_ttest(const KcV *a, const KcV *b) {      /* Welch, bicaudal; b numero: uma amostra contra a media dada */
    double m1 = kv_x(kt_mean(a)), v1 = kv_x(kt_cov(a, a, 1)), n1 = a->l.n, t, df;
    if (b->t != KT_LIST) { t = (m1 - kv_x(b)) / sqrt(v1 / n1); df = n1 - 1; }
    else { const double m2 = kv_x(kt_mean(b)), v2 = kv_x(kt_cov(b, b, 1)), n2 = b->l.n, s1 = v1 / n1, s2 = v2 / n2; t = (m1 - m2) / sqrt(s1 + s2); df = (s1 + s2) * (s1 + s2) / (s1 * s1 / (n1 - 1) + s2 * s2 / (n2 - 1)); }
    static const char *const nm[] = {"t", "df", "p"}; return KV_REC(nm, kv_d(t), kv_d(df), kv_d(ks_betai(df / 2, 0.5, df / (df + t * t))));
}
static KcV *kt_chi2(const KcV *o, const KcV *e) {
    if (o->t != KT_LIST || e->t != KT_LIST || o->l.n != e->l.n) kc_fail("chi2test needs observed and expected lists of the same size. Next: check the lists");
    KcV *s = kv_i(0); for (int i = 0; i < o->l.n; i++) { KcV *d = kv_sub(o->l.v[i], e->l.v[i]); s = kv_add(s, kv_div(kv_mul(d, d), e->l.v[i])); }
    static const char *const nm[] = {"chi2", "df", "p"}; return KV_REC(nm, s, kv_i(o->l.n - 1), kv_d(ks_gammap((o->l.n - 1) / 2.0, kv_x(s) / 2, 1)));
}
