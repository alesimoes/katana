/* ---------- compute: ponto flutuante de precisao escolhida ----------
 * Valor m * 2^e com m inteiro grande; toda operacao arredonda para kc.prec bits. Cada funcao trabalha com bits de folga e
 * arredonda no fim, entao digits=50 da 50 digitos certos (conferido contra o modulo decimal nos testes). */
typedef struct { Kb *m; long e; } Kf;

static Kf kf_mk(Kb *m, long e) {
    const long x = kb_bits(m) - kc.prec;
    if (x > 0) { const int up = kb_bit(m, x - 1); m = kb_shra(m, x); e += x; if (up) m = m->neg ? kb_sub(m, kb_u64(1)) : kb_add(m, kb_u64(1)); if (up && !m->n) m = kb_u64(1); }
    Kf r = {m, m->n ? e : 0}; return r;
}
static Kf kf_i(int64_t v) { return kf_mk(kb_i64(v), 0); }
static Kf kf_b(const Kb *b) { return kf_mk((Kb *)b, 0); }
static Kf kf_d(double x) { int e; const double m = frexp(x, &e); return kf_mk(kb_i64((int64_t)ldexp(m, 53)), e - 53); }
static double kf_dbl(Kf a) { return kb_dbl(a.m, a.e); }
static int kf_is0(Kf a) { return !a.m->n; }
static int kf_sgn(Kf a) { return kb_sgn(a.m); }
static long kf_mag(Kf a) { return a.m->n ? kb_bits(a.m) + a.e : -(long)(sizeof(long) > 4 ? 1ll << 40 : 1ll << 28); }      /* |a| < 2^mag; o long do Windows tem 32 bits */
static Kf kf_neg(Kf a) { a.m = kb_neg(a.m); return a; }
static Kf kf_abs(Kf a) { a.m = kb_abs(a.m); return a; }
static Kf kf_scale(Kf a, long k) { if (a.m->n) a.e += k; return a; }
static Kf kf_add(Kf a, Kf b) {
    if (!a.m->n) return kf_mk(b.m, b.e);
    if (!b.m->n) return kf_mk(a.m, a.e);
    if (kf_mag(a) - kf_mag(b) > kc.prec + 4) return kf_mk(a.m, a.e);
    if (kf_mag(b) - kf_mag(a) > kc.prec + 4) return kf_mk(b.m, b.e);
    return a.e >= b.e ? kf_mk(kb_add(kb_shl(a.m, a.e - b.e), b.m), b.e) : kf_mk(kb_add(a.m, kb_shl(b.m, b.e - a.e)), a.e);
}
static Kf kf_sub(Kf a, Kf b) { return kf_add(a, kf_neg(b)); }
static Kf kf_mul(Kf a, Kf b) { return kf_mk(kb_mul(a.m, b.m), a.e + b.e); }
static Kf kf_div(Kf a, Kf b) {
    if (!b.m->n) kc_fail("division by zero. Next: check the divisor and call again");
    long s = kc.prec + 2 - (kb_bits(a.m) - kb_bits(b.m)); if (s < 0) s = 0;
    return kf_mk(kb_div(kb_shl(a.m, s), b.m), a.e - b.e - s);
}
static Kf kf_divi(Kf a, int64_t k) { return kf_div(a, kf_i(k)); }
static int kf_cmp(Kf a, Kf b) {
    const int sa = kf_sgn(a), sb = kf_sgn(b); if (sa != sb) return sa < sb ? -1 : 1;
    if (!sa) return 0;
    const long ma = kf_mag(a), mb = kf_mag(b); if (ma != mb) return (ma < mb ? -1 : 1) * sa;
    return a.e >= b.e ? kb_cmp(kb_shl(a.m, a.e - b.e), b.m) : kb_cmp(a.m, kb_shl(b.m, b.e - a.e));
}
static Kf kf_sqrt(Kf a) {
    if (!a.m->n) return a;
    long s = 2 * kc.prec + 4 - kb_bits(a.m); if (s < 0) s = 0;
    if ((a.e - s) & 1) s++;
    return kf_mk(kb_isqrt(kb_shl(a.m, s)), (a.e - s) / 2);
}
static Kf kf_rat(const Kb *n, const Kb *d) { return kf_div((Kf){(Kb *)n, 0}, (Kf){(Kb *)d, 0}); }
/* arredonda para a precisao de quem chamou */
#define KF_GUARD(extra) const long sp_ = kc.prec; kc.prec = sp_ + (extra)
#define KF_RET(x) do { Kf r_ = (x); kc.prec = sp_; return kf_mk(r_.m, r_.e); } while (0)

/* atan(1/k) (sg = -1) e atanh(1/k) (sg = 1) em ponto fixo */
static Kb *kf_atinv(int64_t k, long bits, int sg) {
    Kb *t = kb_div(kb_shl(kb_u64(1), bits), kb_i64(k)), *s = kb_copy(t); const uint32_t k2 = (uint32_t)(k * k);
    for (uint32_t n = 3; t->n; n += 2) {
        t = kb_copy(t); kb_divs(t, k2); Kb *u = kb_copy(t); kb_divs(u, n);
        s = sg < 0 && (n / 2) % 2 ? kb_sub(s, u) : kb_add(s, u); kc_tick();
    }
    return s;
}
static __thread Kf kf_cpi, kf_cln2; static __thread long kf_ppi, kf_pln2;      
/* a constante fica fora da arena (kc_release nao pode leva-la) e vale para as proximas chamadas */
static void kf_hold(Kf *c, const Kb *s, long e) {
    Kb *k = (Kb *)malloc(sizeof *k + (size_t)s->n * 4); if (!k) kc_fail("out of memory. Next: ask for fewer digits");
    *k = *s; k->d = (uint32_t *)(k + 1); memcpy(k->d, s->d, (size_t)s->n * 4); free(c->m); c->m = k; c->e = e;
}
static Kf kf_pi(void) {
    if (kf_ppi < kc.prec) {
        const long b = kc.prec + 40;
        Kb *s = kb_sub(kb_muls(kf_atinv(5, b, -1), 16), kb_muls(kf_atinv(239, b, -1), 4)); kf_hold(&kf_cpi, s, -b); kf_ppi = kc.prec;
    }
    return kf_mk(kf_cpi.m, kf_cpi.e);
}
static Kf kf_ln2(void) {
    if (kf_pln2 < kc.prec) {
        const long b = kc.prec + 40;
        Kb *s = kb_add(kb_sub(kb_muls(kf_atinv(26, b, 1), 18), kb_muls(kf_atinv(4801, b, 1), 2)), kb_muls(kf_atinv(8749, b, 1), 8));
        kf_hold(&kf_cln2, s, -b); kf_pln2 = kc.prec;
    }
    return kf_mk(kf_cln2.m, kf_cln2.e);
}
static Kb *kf_int(Kf a) { return a.e >= 0 ? kb_shl(a.m, a.e) : kb_shra(a.m, -a.e); }      /* trunca */
static Kb *kf_floor(Kf a) { Kb *t = kf_int(a); return kf_sgn(a) < 0 && kf_cmp((Kf){t, 0}, a) != 0 ? kb_sub(t, kb_u64(1)) : t; }
static Kb *kf_round(Kf a) { return kf_floor(kf_add(a, (Kf){kb_u64(1), -1})); }
static Kf kf_exp(Kf x) {
    if (!x.m->n) return kf_i(1);
    if (kf_mag(x) > 40) kc_fail("exp of a number this large does not fit. Next: work with the logarithm");
    const int s = (int)(sqrt((double)kc.prec) * 0.8) + 4;
    KF_GUARD(2 * s + 32 + (kf_mag(x) > 0 ? kf_mag(x) : 0));
    Kb *k = kf_round(kf_div(x, kf_ln2())); Kf r = kf_scale(kf_sub(x, kf_mul(kf_b(k), kf_ln2())), -s), t = r, y = r;      /* y = exp(r) - 1 */
    for (int i = 2; t.m->n && kf_mag(t) > kf_mag(y) - kc.prec - 2; i++) { t = kf_divi(kf_mul(t, r), i); y = kf_add(y, t); kc_tick(); }
    for (int i = 0; i < s; i++) y = kf_add(kf_scale(y, 1), kf_mul(y, y));
    KF_RET(kf_scale(kf_add(y, kf_i(1)), kb_i(k)));
}
static Kf kf_ln(Kf x) {      /* x > 0 */
    KF_GUARD(40);
    const long k = kf_mag(x); const Kf f = kf_scale(x, -k); const long full = kc.prec;      /* f em [1/2, 1) */
    Kf d = kf_sub(x, kf_i(1));
    if (!d.m->n) { kc.prec = sp_; return kf_i(0); }
    if (kf_mag(d) < 0) kc.prec += -kf_mag(d);      /* perto de 1: o resultado e pequeno */
    const long fin = kc.prec; (void)full;
    Kf y = kf_d(log(kf_dbl(f)));
    for (long p = 50; ; p *= 3) {      /* Halley: triplica os bits certos a cada volta */
        kc.prec = p * 3 + 20 < fin ? p * 3 + 20 : fin;
        const Kf e = kf_exp(y); y = kf_add(y, kf_scale(kf_div(kf_sub(f, e), kf_add(f, e)), 1));
        if (p * 3 >= fin) break;
    }
    kc.prec = fin; KF_RET(kf_add(y, kf_mul(kf_i(k), kf_ln2())));
}
static void kf_sincos(Kf x, Kf *so, Kf *co) {
    if (kf_mag(x) > 100000) kc_fail("the angle is too large to reduce. Next: reduce it modulo 2*pi first");
    KF_GUARD(40 + (kf_mag(x) > 0 ? kf_mag(x) : 0));
    Kf p2 = kf_scale(kf_pi(), -1); Kb *k = kf_round(kf_div(x, p2)); Kf r = kf_sub(x, kf_mul(kf_b(k), p2));
    if (r.m->n && k->n && kf_mag(r) < 0) {      /* perto de um multiplo de pi/2: refaz com a precisao perdida (uma vez) */
        const long lost = -kf_mag(r) < sp_ + 60 ? -kf_mag(r) : sp_ + 60;
        kc.prec += lost; p2 = kf_scale(kf_pi(), -1); r = kf_sub(x, kf_mul(kf_b(k), p2));
    }
    const Kf r2 = kf_neg(kf_mul(r, r)); Kf s = r, t = r, c = kf_i(1), u = c;
    for (int i = 1; t.m->n && kf_mag(t) > kf_mag(s) - kc.prec - 2; i++) { t = kf_divi(kf_mul(t, r2), (int64_t)(2 * i) * (2 * i + 1)); s = kf_add(s, t); kc_tick(); }
    for (int i = 1; u.m->n && kf_mag(u) > -kc.prec - 2; i++) { u = kf_divi(kf_mul(u, r2), (int64_t)(2 * i - 1) * (2 * i)); c = kf_add(c, u); kc_tick(); }
    const int q = (int)(kb_lo64(kb_mod(k, kb_u64(4))));
    Kf S = q == 0 ? s : q == 1 ? c : q == 2 ? kf_neg(s) : kf_neg(c), C = q == 0 ? c : q == 1 ? kf_neg(s) : q == 2 ? kf_neg(c) : s;
    kc.prec = sp_; *so = kf_mk(S.m, S.e); *co = kf_mk(C.m, C.e);
}
static Kf kf_atan(Kf x) {
    if (!x.m->n) return x;
    const int s = (int)(sqrt((double)kc.prec) * 0.5) + 3;
    KF_GUARD(2 * s + 32);
    const int inv = kf_mag(x) > 0; const int sg = kf_sgn(x); Kf a = kf_abs(x); int h = 0;
    if (inv) a = kf_div(kf_i(1), a);
    while (kf_mag(a) > -s) { a = kf_div(a, kf_add(kf_i(1), kf_sqrt(kf_add(kf_i(1), kf_mul(a, a))))); h++; }
    const Kf a2 = kf_neg(kf_mul(a, a)); Kf t = a, y = a;
    for (int i = 3; ; i += 2) { t = kf_mul(t, a2); const Kf u = kf_divi(t, i); if (!u.m->n || kf_mag(u) < kf_mag(y) - kc.prec - 2) break; y = kf_add(y, u); kc_tick(); }
    y = kf_scale(y, h); if (inv) y = kf_sub(kf_scale(kf_pi(), -1), y);
    KF_RET(sg < 0 ? kf_neg(y) : y);
}
static Kf kf_powi(Kf a, int64_t e) {
    const int neg = e < 0; uint64_t k = neg ? 0 - (uint64_t)e : (uint64_t)e; KF_GUARD(70);
    Kf r = kf_i(1); for (; k; k >>= 1) { if (k & 1) r = kf_mul(r, a); if (k > 1) a = kf_mul(a, a); }
    KF_RET(neg ? kf_div(kf_i(1), r) : r);
}
static Kf kf_pow(Kf a, Kf b) {      /* a > 0 */
    KF_GUARD(80); KF_RET(kf_exp(kf_mul(b, kf_ln(a))));
}
static Kf kf_gamma(Kf x) {      /* Spouge; x fora dos polos */
    const long p0 = kc.prec; const int a = (int)((double)(p0 + 20) * 0.30103 * 1.26) + 4;
    if (a > 3000) kc_fail("gamma with more than about 1500 digits is too slow. Next: ask for fewer digits");
    if (kf_sgn(x) <= 0 || kf_cmp(x, (Kf){kb_u64(1), -1}) < 0) {      /* reflexao */
        KF_GUARD(40); const Kf pi = kf_pi(); Kf s, c; kf_sincos(kf_mul(pi, x), &s, &c);
        KF_RET(kf_div(pi, kf_mul(s, kf_gamma(kf_sub(kf_i(1), x)))));
    }
    KF_GUARD(p0 + 60 + (long)(a * 1.5));
    const Kf z = kf_sub(x, kf_i(1)), e1 = kf_exp(kf_i(1)); Kf ek = kf_exp(kf_i(a - 1)), f = kf_i(1), s = kf_sqrt(kf_scale(kf_pi(), 1));
    for (int k = 1; k < a; k++) {
        Kf c = kf_mul(kf_mul(kf_div(kf_powi(kf_i(a - k), k), kf_sqrt(kf_i(a - k))), ek), f); if (!(k & 1)) c = kf_neg(c);
        s = kf_add(s, kf_div(c, kf_add(z, kf_i(k)))); ek = kf_div(ek, e1); f = kf_divi(f, k); kc_tick();
    }
    const Kf t = kf_add(z, kf_i(a));
    KF_RET(kf_mul(kf_mul(kf_pow(t, kf_add(z, (Kf){kb_u64(1), -1})), kf_exp(kf_neg(t))), s));
}
static Kf kf_erf(Kf x) {
    const double d = kf_dbl(x); if (fabs(d) > 1e4 || d * d * 1.4427 > (double)kc.prec * 4 + 200) return kf_i(d < 0 ? -1 : 1);
    KF_GUARD(40 + (long)(d * d * 3)); const Kf x2 = kf_neg(kf_mul(x, x)); Kf t = x, s = x;
    for (int n = 1; t.m->n && kf_mag(t) > kf_mag(s) - kc.prec - 2; n++) { t = kf_divi(kf_mul(t, x2), n); s = kf_add(s, kf_divi(t, 2 * n + 1)); kc_tick(); }
    KF_RET(kf_div(kf_scale(s, 1), kf_sqrt(kf_pi())));
}
/* zeta(s), s > 0 e s != 1, pela serie alternada acelerada (Borwein) */
static Kf kf_zeta(Kf s) {
    const long p0 = kc.prec; const int n = (int)((double)p0 * 0.4) + 10; KF_GUARD(p0 + 80);
    Kb **d = (Kb **)kc_alloc((size_t)(n + 1) * sizeof *d), *acc = kb_u64(0), *t = kb_u64(1);      /* termo n (n+i-1)! 4^i / ((n-i)! (2i)!) */
    for (int i = 0; i <= n; i++) { acc = kb_add(acc, t); d[i] = acc; if (i < n) t = kb_div(kb_muls(t, (int64_t)4 * (n + i) * (n - i)), kb_i64((int64_t)(2 * i + 1) * (2 * i + 2))); }
    Kf y = kf_i(0); int64_t si = 0; if (s.e >= 0 && kf_mag(s) < 40) si = kb_i(kb_shl(s.m, s.e));
    for (int k = 0; k < n; k++) {
        const Kf pw = si ? kf_powi(kf_i(k + 1), -si) : kf_exp(kf_neg(kf_mul(s, kf_ln(kf_i(k + 1)))));
        const Kf u = kf_mul(kf_b(kb_sub(d[k], d[n])), pw); y = k & 1 ? kf_sub(y, u) : kf_add(y, u); kc_tick();
    }
    const Kf den = kf_mul(kf_b(d[n]), kf_sub(kf_i(1), si ? kf_powi(kf_i(2), 1 - si) : kf_exp(kf_mul(kf_sub(kf_i(1), s), kf_ln2()))));
    KF_RET(kf_neg(kf_div(y, den)));
}

/* texto com dg digitos significativos (meio para longe do zero), sem zeros a direita */
static char *kf_text(Kf a, int dg) {
    if (!a.m->n) return kc_str("0");
    const long sp = kc.prec; kc.prec = (long)(dg * 3.33) + 64;
    long k = (long)floor((double)(kf_mag(a) - 1) * 0.30102999566398120); Kb *n = NULL;
    for (int tr = 0; tr < 3; tr++) {      /* |a| ~ n * 10^(k - dg + 1) */
        const long q = dg - 1 - k; const Kf s = labs(q) < 1000000 ? (Kf){kb_ten(labs(q)), 0} : (kc_fail("the exponent of the result is too large to write. Next: work with the logarithm"), (Kf){0});
        n = kf_round(q >= 0 ? kf_mul(kf_abs(a), s) : kf_div(kf_abs(a), s));
        const long nd = kb_ndig(n); if (nd == dg) break;
        k += nd - dg;
    }
    kc.prec = sp;
    char *d = kb_text(n, 10); size_t l = strlen(d); while (l > 1 && d[l - 1] == '0') l--;
    KcS o = {0}; if (kf_sgn(a) < 0) ks_put(&o, "-");
    if (k >= -6 && k < 0) { ks_put(&o, "0."); for (long i = -1; i > k; i--) ks_put(&o, "0"); ks_add(&o, d, l); }
    else if (k >= 0 && k < (dg > 21 ? dg : 21)) {
        if ((long)l <= k + 1) { ks_add(&o, d, l); for (long i = (long)l; i < k + 1; i++) ks_put(&o, "0"); }
        else { ks_add(&o, d, (size_t)k + 1); ks_put(&o, "."); ks_add(&o, d + k + 1, l - (size_t)k - 1); }
    } else { ks_add(&o, d, 1); if (l > 1) { ks_put(&o, "."); ks_add(&o, d + 1, l - 1); } ks_fmt(&o, "e%+03ld", k); }
    return o.p;
}
