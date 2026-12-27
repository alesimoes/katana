/* ---------- compute: inteiros grandes ----------
 * Sinal e palavras de 32 bits (a menos significativa primeiro), sem zeros a esquerda; zero tem n = 0 e sinal +. Valores
 * imutaveis: toda operacao devolve um novo, na arena. Karatsuba acima de KB_KARA palavras, divisao de Knuth (algoritmo D),
 * potencia modular em Montgomery com palavras de 64 bits. */
typedef struct { int neg, n; uint32_t *d; } Kb;
#define KB_KARA 48

static Kb *kb_new(int n) {
    if ((long)n * 32 > KC_MAXBITS + 128) kc_fail("an integer of this calculation passes %ld digits. Next: use modpow(a, b, m) for a power modulo m, lgamma/log10 for the size, or digits=30 for an approximate value", (long)(KC_MAXBITS * 0.30103));
    Kb *b = (Kb *)kc_alloc(sizeof *b + (size_t)(n > 0 ? n : 1) * 4);
    b->neg = 0; b->n = n; b->d = (uint32_t *)(b + 1); return b;
}
static Kb *kb_trim(Kb *b) { while (b->n && !b->d[b->n - 1]) b->n--; if (!b->n) b->neg = 0; return b; }
static Kb *kb_u64(uint64_t v) { Kb *b = kb_new(2); b->d[0] = (uint32_t)v; b->d[1] = (uint32_t)(v >> 32); return kb_trim(b); }
static Kb *kb_i64(int64_t v) { Kb *b = kb_u64(v < 0 ? 0 - (uint64_t)v : (uint64_t)v); if (v < 0) b->neg = 1; return b; }
static int kb_is1(const Kb *a) { return a->n == 1 && a->d[0] == 1 && !a->neg; }
static int kb_odd(const Kb *a) { return a->n && (a->d[0] & 1); }
static int kb_sgn(const Kb *a) { return a->neg ? -1 : a->n ? 1 : 0; }
static Kb *kb_neg(const Kb *a) { Kb *r = (Kb *)kc_alloc(sizeof *r); *r = *a; r->neg = a->n ? !a->neg : 0; return r; }
static Kb *kb_abs(const Kb *a) { return a->neg ? kb_neg(a) : (Kb *)a; }
static long kb_bits(const Kb *a) { return a->n ? (long)a->n * 32 - __builtin_clz(a->d[a->n - 1]) : 0; }
static int kb_cmpa(const Kb *a, const Kb *b) {
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (int i = a->n - 1; i >= 0; i--) if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}
static int kb_cmp(const Kb *a, const Kb *b) {
    if (a->neg != b->neg) return a->neg ? -1 : 1;
    const int c = kb_cmpa(a, b); return a->neg ? -c : c;
}
static int kb_fits64(const Kb *a) { return a->n < 2 || (a->n == 2 && a->d[1] < 0x80000000u); }      /* cabe num int64 (sem o -2^63) */
static uint64_t kb_lo64(const Kb *a) { return a->n == 0 ? 0 : a->n == 1 ? a->d[0] : a->d[0] | (uint64_t)a->d[1] << 32; }
static int64_t kb_i(const Kb *a) { const int64_t v = (int64_t)kb_lo64(a); return a->neg ? -v : v; }
static Kb *kb_adda(const Kb *a, const Kb *b) {
    if (a->n < b->n) { const Kb *t = a; a = b; b = t; }
    Kb *r = kb_new(a->n + 1); uint64_t c = 0; int i = 0;
    for (; i < b->n; i++) { c += (uint64_t)a->d[i] + b->d[i]; r->d[i] = (uint32_t)c; c >>= 32; }
    for (; i < a->n; i++) { c += a->d[i]; r->d[i] = (uint32_t)c; c >>= 32; }
    r->d[i] = (uint32_t)c; return kb_trim(r);
}
static Kb *kb_suba(const Kb *a, const Kb *b) {      /* |a| >= |b| */
    Kb *r = kb_new(a->n); int64_t c = 0; int i = 0;
    for (; i < b->n; i++) { c += (int64_t)a->d[i] - b->d[i]; r->d[i] = (uint32_t)c; c >>= 32; }
    for (; i < a->n; i++) { c += a->d[i]; r->d[i] = (uint32_t)c; c >>= 32; }
    return kb_trim(r);
}
static Kb *kb_addsub(const Kb *a, const Kb *b, int bneg) {
    if (a->neg == bneg) { Kb *r = kb_adda(a, b); r->neg = r->n ? a->neg : 0; return r; }
    const int c = kb_cmpa(a, b);
    if (!c) return kb_u64(0);
    Kb *r = c > 0 ? kb_suba(a, b) : kb_suba(b, a); r->neg = r->n ? (c > 0 ? a->neg : bneg) : 0; return r;
}
static Kb *kb_add(const Kb *a, const Kb *b) { return kb_addsub(a, b, b->neg); }
static Kb *kb_sub(const Kb *a, const Kb *b) { return b->n ? kb_addsub(a, b, !b->neg) : (Kb *)a; }

/* r[0..na+nb) = a * b */
static void kb_mulr(uint32_t *r, const uint32_t *a, int na, const uint32_t *b, int nb) {
    if (na < nb) { const uint32_t *t = a; a = b; b = t; const int k = na; na = nb; nb = k; }
    if (nb < KB_KARA) {
        memset(r, 0, (size_t)(na + nb) * 4);
        for (int j = 0; j < nb; j++) {
            const uint64_t m = b[j]; uint64_t c = 0; uint32_t *q = r + j;
            if (!m) continue;
            for (int i = 0; i < na; i++) { c += m * a[i] + q[i]; q[i] = (uint32_t)c; c >>= 32; }
            q[na] = (uint32_t)c;
        }
        kc_tickn((unsigned)(na * nb) + 1);
        return;
    }
    if (na >= 2 * nb) {      /* muito desiguais: fatias do tamanho do menor */
        const KcMark mk = kc_mark(); uint32_t *t = (uint32_t *)kc_alloc((size_t)nb * 8 + 16);
        memset(r, 0, (size_t)(na + nb) * 4);
        for (int o = 0; o < na; o += nb) {
            const int l = na - o < nb ? na - o : nb; kb_mulr(t, a + o, l, b, nb);
            uint64_t c = 0; int i = 0;
            for (; i < l + nb; i++) { c += (uint64_t)r[o + i] + t[i]; r[o + i] = (uint32_t)c; c >>= 32; }
            for (; c && o + i < na + nb; i++) { c += r[o + i]; r[o + i] = (uint32_t)c; c >>= 32; }
        }
        kc_release(mk); return;
    }
    const int h = (na + 1) / 2, ah = na - h, bh = nb - h;      /* bh > 0 porque na < 2 nb */
    if (bh <= 0) {      /* so quando nb == h: uma fatia baixa e uma alta de a */
        const KcMark mk = kc_mark(); uint32_t *t = (uint32_t *)kc_alloc((size_t)(ah + nb) * 4 + 16);
        kb_mulr(r, a, h, b, nb); memset(r + h + nb, 0, (size_t)(na - h) * 4);
        kb_mulr(t, a + h, ah, b, nb);
        uint64_t c = 0; for (int i = 0; i < ah + nb; i++) { c += (uint64_t)r[h + i] + t[i]; r[h + i] = (uint32_t)c; c >>= 32; }
        kc_release(mk); return;
    }
    const KcMark mk = kc_mark();
    uint32_t *sa = (uint32_t *)kc_alloc((size_t)(h + 1) * 4), *sb = (uint32_t *)kc_alloc((size_t)(h + 1) * 4), *m = (uint32_t *)kc_alloc((size_t)(2 * h + 2) * 4);
    kb_mulr(r, a, h, b, h); kb_mulr(r + 2 * h, a + h, ah, b + h, bh);
    uint64_t c = 0;
    for (int i = 0; i < h; i++) { c += (uint64_t)a[i] + (i < ah ? a[h + i] : 0); sa[i] = (uint32_t)c; c >>= 32; }
    sa[h] = (uint32_t)c; c = 0;
    for (int i = 0; i < h; i++) { c += (uint64_t)b[i] + (i < bh ? b[h + i] : 0); sb[i] = (uint32_t)c; c >>= 32; }
    sb[h] = (uint32_t)c;
    kb_mulr(m, sa, h + 1, sb, h + 1);
    int64_t w = 0; const int n2 = ah + bh;
    for (int i = 0; i < 2 * h + 2; i++) { w += (int64_t)m[i] - (i < 2 * h ? r[i] : 0) - (i < n2 ? r[2 * h + i] : 0); m[i] = (uint32_t)w; w >>= 32; }
    c = 0; int i = 0;
    for (; i < 2 * h + 2 && h + i < na + nb; i++) { c += (uint64_t)r[h + i] + m[i]; r[h + i] = (uint32_t)c; c >>= 32; }
    for (; c && h + i < na + nb; i++) { c += r[h + i]; r[h + i] = (uint32_t)c; c >>= 32; }
    kc_release(mk);
}
static Kb *kb_mul(const Kb *a, const Kb *b) {
    if (!a->n || !b->n) return kb_u64(0);
    Kb *r = kb_new(a->n + b->n); kb_mulr(r->d, a->d, a->n, b->d, b->n);
    r->neg = a->neg != b->neg; return kb_trim(r);
}
static Kb *kb_muls(const Kb *a, int64_t s) { return kb_mul(a, kb_i64(s)); }
static Kb *kb_shl(const Kb *a, long s) {
    if (!a->n || !s) return (Kb *)a;
    if (s > KC_MAXBITS) kb_new(1 << 26);
    const int w = (int)(s / 32), b = (int)(s % 32); Kb *r = kb_new(a->n + w + 1);
    memset(r->d, 0, (size_t)w * 4); uint32_t c = 0;
    for (int i = 0; i < a->n; i++) { r->d[w + i] = a->d[i] << b | c; c = b ? a->d[i] >> (32 - b) : 0; }
    r->d[w + a->n] = c; r->neg = a->neg; return kb_trim(r);
}
static Kb *kb_shra(const Kb *a, long s) {      /* desloca o modulo (trunca para zero) */
    const long w = s / 32; const int b = (int)(s % 32);
    if (!s) return (Kb *)a;
    if (w >= a->n) return kb_u64(0);
    Kb *r = kb_new(a->n - (int)w);
    for (int i = 0; i < r->n; i++) r->d[i] = a->d[i + w] >> b | (b && i + w + 1 < a->n ? a->d[i + w + 1] << (32 - b) : 0);
    r->neg = a->neg; return kb_trim(r);
}
static int kb_bit(const Kb *a, long i) { return i / 32 < a->n && (a->d[i / 32] >> (i % 32) & 1); }
static uint32_t kb_divs(Kb *a, uint32_t s) {      /* no lugar; devolve o resto */
    uint64_t r = 0; for (int i = a->n - 1; i >= 0; i--) { r = r << 32 | a->d[i]; a->d[i] = (uint32_t)(r / s); r %= s; }
    kb_trim(a); return (uint32_t)r;
}
static Kb *kb_copy(const Kb *a) { Kb *r = kb_new(a->n); memcpy(r->d, a->d, (size_t)a->n * 4); r->neg = a->neg; return r; }
/* quociente truncado e resto com o sinal de a */
static void kb_divt(const Kb *a, const Kb *b, Kb **qo, Kb **ro) {
    if (!b->n) kc_fail("division by zero. Next: check the divisor and call again");
    if (kb_cmpa(a, b) < 0) { if (qo) *qo = kb_u64(0); if (ro) *ro = (Kb *)a; return; }
    if (b->n == 1) {
        Kb *q = kb_copy(a); const uint32_t m = kb_divs(q, b->d[0]);
        q->neg = q->n ? a->neg != b->neg : 0; if (qo) *qo = q;
        if (ro) { Kb *r = kb_u64(m); r->neg = r->n ? a->neg : 0; *ro = r; }
        return;
    }
    const int s = __builtin_clz(b->d[b->n - 1]), n = b->n, m = a->n - n;
    const Kb *v = kb_shl(b, s); Kb *u = kb_new(a->n + 1);
    { const Kb *t = kb_shl(a, s); memcpy(u->d, t->d, (size_t)t->n * 4); for (int i = t->n; i <= a->n; i++) u->d[i] = 0; }
    Kb *q = kb_new(m + 1); const uint64_t vh = v->d[n - 1], vl = v->d[n - 2];
    for (int j = m; j >= 0; j--) {
        const uint64_t num = (uint64_t)u->d[j + n] << 32 | u->d[j + n - 1]; uint64_t qh = num / vh, rh = num % vh;
        while (qh >> 32 || qh * vl > (rh << 32 | u->d[j + n - 2])) { qh--; rh += vh; if (rh >> 32) break; }
        int64_t br = 0; uint64_t c = 0; uint32_t *w = u->d + j;
        for (int i = 0; i < n; i++) { c += qh * v->d[i]; br += (int64_t)w[i] - (uint32_t)c; w[i] = (uint32_t)br; br >>= 32; c >>= 32; }
        br += (int64_t)w[n] - (int64_t)c; w[n] = (uint32_t)br; br >>= 32;
        if (br < 0) { qh--; c = 0; for (int i = 0; i < n; i++) { c += (uint64_t)w[i] + v->d[i]; w[i] = (uint32_t)c; c >>= 32; } w[n] += (uint32_t)c; }
        q->d[j] = (uint32_t)qh; kc_tickn((unsigned)n);
    }
    q = kb_trim(q); q->neg = q->n ? a->neg != b->neg : 0; if (qo) *qo = q;
    if (ro) { u->n = n; kb_trim(u); Kb *r = kb_shra(u, s); if (r == u) r = kb_copy(u); r->neg = r->n ? a->neg : 0; *ro = r; }
}
static Kb *kb_div(const Kb *a, const Kb *b) { Kb *q; kb_divt(a, b, &q, NULL); return q; }
/* piso e resto com o sinal do divisor (como em Python) */
static void kb_divf(const Kb *a, const Kb *b, Kb **qo, Kb **ro) {
    Kb *q, *r; kb_divt(a, b, &q, &r);
    if (r->n && r->neg != b->neg) { q = kb_sub(q, kb_u64(1)); r = kb_add(r, b); }
    if (qo) *qo = q;
    if (ro) *ro = r;
}
static Kb *kb_mod(const Kb *a, const Kb *b) { Kb *r; kb_divf(a, b, NULL, &r); return r; }
/* laco longo: quando a arena cresceu mais de 32 MB desde a marca, guarda so os valores vivos e solta o resto */
static void kb_keep(KcMark m, size_t tot, Kb ***v, int n) {
    if (kc.ar.total < tot + ((size_t)32 << 20)) return;
    Kb *t[16];
    for (int i = 0; i < n; i++) {
        const Kb *a = *v[i]; const size_t l = sizeof(Kb) + (size_t)(a->n > 0 ? a->n : 1) * 4;
        t[i] = (Kb *)malloc(l); if (!t[i]) { while (i--) free(t[i]); kc_fail("out of memory. Next: use smaller numbers"); }
        *t[i] = *a; memcpy(t[i] + 1, a->d, (size_t)a->n * 4);
    }
    kc_release(m);
    for (int i = 0; i < n; i++) { Kb *r = (Kb *)kc_alloc(sizeof(Kb) + (size_t)(t[i]->n > 0 ? t[i]->n : 1) * 4); *r = *t[i]; r->d = (uint32_t *)(r + 1); memcpy(r->d, t[i] + 1, (size_t)r->n * 4); *v[i] = r; free(t[i]); }
}
#define KB_KEEP(m, tot, ...) do { Kb **kv_[] = {__VA_ARGS__}; kb_keep(m, tot, kv_, (int)(sizeof kv_ / sizeof *kv_)); } while (0)
static uint64_t kc_gcd64(uint64_t a, uint64_t b) {
    if (!a || !b) return a | b;
    const int s = __builtin_ctzll(a | b); a >>= __builtin_ctzll(a);
    do { b >>= __builtin_ctzll(b); if (a > b) { const uint64_t t = a; a = b; b = t; } b -= a; } while (b);
    return a << s;
}
static Kb *kb_gcd(const Kb *a, const Kb *b) {
    Kb *x = kb_abs(a), *y = kb_abs(b); const KcMark mk = kc_mark(); const size_t tot = kc.ar.total;
    while (y->n > 2) { Kb *r; kb_divt(x, y, NULL, &r); x = y; y = r; kc_tick(); KB_KEEP(mk, tot, &x, &y); }
    a = x; b = y;
    if (!b->n) return (Kb *)a;
    if (a->n > 2) { Kb *r; kb_divt(a, b, NULL, &r); a = b; b = r; }
    return kb_u64(kc_gcd64(kb_lo64(a), kb_lo64(b)));
}
static Kb *kb_pow(const Kb *a, uint64_t e) {
    if (!e) return kb_u64(1);
    if (!a->n || (a->n == 1 && a->d[0] == 1)) return a->neg && !(e & 1) ? kb_neg(a) : (Kb *)a;
    if ((double)(kb_bits(a) - 1) * (double)e > (double)KC_MAXBITS)
        kc_fail("the power has about %.4g digits, too large to write. Next: modpow(a, b, m) for a^b modulo m, log10(a)*b for its size, or digits=30 for an approximate value", (double)kb_bits(a) * (double)e * 0.30103);
    Kb *r = NULL, *b = (Kb *)a;
    for (;;) { if (e & 1) r = r ? kb_mul(r, b) : b; e >>= 1; if (!e) return r; b = kb_mul(b, b); }
}
/* raiz inteira de ordem k (piso), a >= 0 */
static Kb *kb_iroot(const Kb *a, int k) {
    if (!a->n || kb_is1(a) || k == 1) return (Kb *)a;
    if (k >= kb_bits(a)) return kb_u64(1);
    Kb *x = kb_shl(kb_u64(1), kb_bits(a) / k + 1);
    for (;;) {      /* Newton a partir de cima: para quando deixa de descer */
        Kb *y = kb_div(kb_add(kb_muls(x, k - 1), kb_div(a, kb_pow(x, (uint64_t)k - 1))), kb_u64((uint64_t)k));
        if (kb_cmpa(y, x) >= 0) return x;
        x = y; kc_tick();
    }
}
static Kb *kb_isqrt(const Kb *a) { return kb_iroot(a, 2); }
static Kb *kb_ten(long k) { return kb_shl(kb_pow(kb_u64(5), (uint64_t)k), k); }

static Kb *kb_parse(const char *s, size_t n, int base) {      /* digitos sem sinal; '_' ignorado */
    if ((double)n * (base == 10 ? 3.33 : base == 16 ? 4 : base == 8 ? 3 : 5.2) > KC_MAXBITS) kc_fail("the number has too many digits (%zu). Next: use a shorter number", n);
    Kb *r = kb_new((int)((double)n * (base == 2 ? 1 : base <= 10 ? 3.33 : base == 16 ? 4 : 5.2) / 32) + 2); r->n = 0;
    uint32_t acc = 0, mul = 1;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && s[i] == '_') continue;
        if (i == n || mul > 0xffffffffu / (uint32_t)base / (uint32_t)base) {
            uint64_t c = acc; for (int j = 0; j < r->n; j++) { c += (uint64_t)r->d[j] * mul; r->d[j] = (uint32_t)c; c >>= 32; }
            if (c) r->d[r->n++] = (uint32_t)c;
            kc_tickn((unsigned)r->n); acc = 0; mul = 1;
            if (i == n) break;
        }
        const int ch = tolower((unsigned char)s[i]), v = isdigit(ch) ? ch - '0' : ch >= 'a' && ch <= 'z' ? ch - 'a' + 10 : 99;
        if (v >= base) kc_fail("'%c' is not a digit of base %d. Next: fix the number", s[i], base);
        acc = acc * (uint32_t)base + (uint32_t)v; mul *= (uint32_t)base;
    }
    return kb_trim(r);
}
static char *kb_text(const Kb *a, int base) {
    if (!a->n) return kc_str("0");
    uint32_t chunk = (uint32_t)base; int cd = 1; while ((uint64_t)chunk * (uint64_t)base <= 0xffffffffu) { chunk *= (uint32_t)base; cd++; }
    const size_t cap = (size_t)((double)kb_bits(a) / log2(base)) + 40; char *o = (char *)kc_alloc(cap), *p = o + cap; *--p = 0;
    Kb *t = kb_copy(a);
    while (t->n) { uint32_t r = kb_divs(t, chunk); kc_tickn((unsigned)t->n * 4); for (int i = 0; i < cd && (t->n || r); i++) { *--p = "0123456789abcdefghijklmnopqrstuvwxyz"[r % (uint32_t)base]; r /= (uint32_t)base; } }
    if (a->neg) *--p = '-';
    return p;
}
/* numero de digitos decimais de |a| */
static long kb_ndig(const Kb *a) {
    if (!a->n) return 1;
    const long e = (long)((double)(kb_bits(a) - 1) * 0.30102999566398120);
    if (kb_bits(a) < 50) { uint64_t v = kb_lo64(a); long k = 0; while (v) { v /= 10; k++; } return k; }
    return kb_cmpa(a, kb_ten(e + 1)) >= 0 ? e + 2 : kb_cmpa(a, kb_ten(e)) >= 0 ? e + 1 : e;
}
/* double com arredondamento para o par; escala 2^sh aplicada junto */
static double kb_dbl(const Kb *a, long sh) {
    const long b = kb_bits(a); if (!b) return 0;
    uint64_t m; long e = 0;
    if (b <= 64) m = kb_lo64(a);
    else {
        e = b - 64; m = kb_lo64(kb_shra(a, e)); int st = 0;
        for (long i = 0; i < e / 32 && !st; i++) if (a->d[i]) st = 1;
        if (!st && e % 32 && (a->d[e / 32] & ((1u << (e % 32)) - 1))) st = 1;
        m |= (uint64_t)st;
    }
    if (b + sh > 2000) return a->neg ? -HUGE_VAL : HUGE_VAL;
    if (b + sh < -2000) return 0;
    const double r = ldexp((double)m, (int)(e + sh)); return a->neg ? -r : r;
}

/* ---- aritmetica modular ---- */
typedef unsigned __int128 KcU128;
static uint64_t kc_mm64(uint64_t a, uint64_t b, uint64_t m) { return (uint64_t)((KcU128)a * b % m); }
static uint64_t kc_pm64(uint64_t a, uint64_t e, uint64_t m) { uint64_t r = 1 % m; for (a %= m; e; e >>= 1) { if (e & 1) r = kc_mm64(r, a, m); a = kc_mm64(a, a, m); } return r; }
/* Montgomery para modulo impar, n palavras de 64 bits */
typedef struct { int n; uint64_t *m, inv; const Kb *big; } KcMont;
static void km_from(uint64_t *o, int n, const Kb *a) { for (int i = 0; i < n; i++) o[i] = (2 * i < a->n ? a->d[2 * i] : 0) | (uint64_t)(2 * i + 1 < a->n ? a->d[2 * i + 1] : 0) << 32; }
static Kb *km_to(const uint64_t *a, int n) { Kb *r = kb_new(2 * n); for (int i = 0; i < n; i++) { r->d[2 * i] = (uint32_t)a[i]; r->d[2 * i + 1] = (uint32_t)(a[i] >> 32); } return kb_trim(r); }
static void km_init(KcMont *M, const Kb *m) {
    M->n = (m->n + 1) / 2; M->m = (uint64_t *)kc_alloc((size_t)M->n * 8); km_from(M->m, M->n, m); M->big = m;
    uint64_t x = 1; for (int i = 0; i < 6; i++) x *= 2 - M->m[0] * x;
    M->inv = 0 - x;
}
static int km_ge(const uint64_t *a, const uint64_t *b, int n) { for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] > b[i]; return 1; }
static void km_subn(uint64_t *a, const uint64_t *b, int n) { uint64_t c = 0; for (int i = 0; i < n; i++) { const KcU128 t = (KcU128)a[i] - b[i] - c; a[i] = (uint64_t)t; c = (uint64_t)(t >> 64) & 1; } }
static void km_mul(const KcMont *M, uint64_t *r, const uint64_t *a, const uint64_t *b, uint64_t *t) {      /* t: n + 2 palavras */
    const int n = M->n; memset(t, 0, (size_t)(n + 2) * 8);
    for (int i = 0; i < n; i++) {
        KcU128 c = 0; for (int j = 0; j < n; j++) { c += (KcU128)a[j] * b[i] + t[j]; t[j] = (uint64_t)c; c >>= 64; }
        c += t[n]; t[n] = (uint64_t)c; t[n + 1] = (uint64_t)(c >> 64);
        const uint64_t q = t[0] * M->inv; c = (KcU128)q * M->m[0] + t[0]; c >>= 64;
        for (int j = 1; j < n; j++) { c += (KcU128)q * M->m[j] + t[j]; t[j - 1] = (uint64_t)c; c >>= 64; }
        c += t[n]; t[n - 1] = (uint64_t)c; t[n] = t[n + 1] + (uint64_t)(c >> 64);
    }
    if (t[n] || km_ge(t, M->m, n)) km_subn(t, M->m, n);
    memcpy(r, t, (size_t)n * 8); kc_tickn((unsigned)(n * n));
}
static void km_enter(const KcMont *M, uint64_t *o, const Kb *a) { km_from(o, M->n, kb_mod(kb_shl(a, 64L * M->n), M->big)); }
static Kb *kb_modpow(const Kb *a, const Kb *e, const Kb *m) {      /* e >= 0, m > 0 */
    if (kb_is1(m)) return kb_u64(0);
    a = kb_mod(a, m);
    if (m->n <= 2 && kb_bits(e) <= 64) return kb_u64(kc_pm64(kb_lo64(a), kb_lo64(e), kb_lo64(m)));
    if (!kb_odd(m)) {
        const KcMark mk = kc_mark(); const size_t tot = kc.ar.total; Kb *r = kb_u64(1);
        for (long i = kb_bits(e) - 1; i >= 0; i--) { r = kb_mod(kb_mul(r, r), m); if (kb_bit(e, i)) r = kb_mod(kb_mul(r, a), m); kc_tick(); KB_KEEP(mk, tot, &r); }
        return r;
    }
    KcMont M; km_init(&M, m); const size_t w = (size_t)M.n * 8;
    uint64_t *tb = (uint64_t *)kc_alloc(16 * w), *t = (uint64_t *)kc_alloc(w + 16), *r = (uint64_t *)kc_alloc(w);
    km_enter(&M, tb, kb_u64(1)); km_enter(&M, tb + M.n, a);
    for (int i = 2; i < 16; i++) km_mul(&M, tb + i * M.n, tb + (i - 1) * M.n, tb + M.n, t);
    memcpy(r, tb, w);
    for (long i = (kb_bits(e) + 3) / 4 - 1; i >= 0; i--) {
        for (int k = 0; k < 4; k++) km_mul(&M, r, r, r, t);
        const int d = kb_bit(e, 4 * i) | kb_bit(e, 4 * i + 1) << 1 | kb_bit(e, 4 * i + 2) << 2 | kb_bit(e, 4 * i + 3) << 3;
        if (d) km_mul(&M, r, r, tb + d * M.n, t);
    }
    memset(tb, 0, w); tb[0] = 1; km_mul(&M, r, r, tb, t); return km_to(r, M.n);
}
/* g = a x + b y */
static Kb *kb_egcd(const Kb *a, const Kb *b, Kb **x, Kb **y) {
    const KcMark mk = kc_mark(); const size_t tot = kc.ar.total;
    Kb *r0 = (Kb *)a, *r1 = (Kb *)b, *s0 = kb_u64(1), *s1 = kb_u64(0), *t0 = s1, *t1 = s0;
    while (r1->n) {
        Kb *q, *r, *k; kb_divt(r0, r1, &q, &r); r0 = r1; r1 = r;
        k = kb_sub(s0, kb_mul(q, s1)); s0 = s1; s1 = k; k = kb_sub(t0, kb_mul(q, t1)); t0 = t1; t1 = k; kc_tick();
        KB_KEEP(mk, tot, &r0, &r1, &s0, &s1, &t0, &t1);
    }
    if (r0->neg) { r0 = kb_neg(r0); s0 = kb_neg(s0); t0 = kb_neg(t0); }
    if (x) *x = s0;
    if (y) *y = t0;
    return r0;
}
static Kb *kb_modinv(const Kb *a, const Kb *m) {      /* NULL quando nao existe */
    Kb *x, *g = kb_egcd(kb_mod(a, m), m, &x, NULL); return kb_is1(g) ? kb_mod(x, m) : NULL;
}
