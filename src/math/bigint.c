/* ---------- math/bigint.c: inteiros de tamanho arbitrario (Xz) e racionais exatos (Xq) ----------
 * Xz: sinal e magnitude em palavras de 32 bits (menos significativa primeiro); n == 0 e o zero. Toda funcao aceita a saida
 * igual a uma das entradas. Inicialize com Xz a = {0} e solte com xz_free. Produto: escolar ate 40 palavras, Karatsuba acima;
 * divisao: algoritmo D de Knuth. Xq: numerador e denominador primos entre si, denominador positivo. */
typedef struct { int s, n, c; uint32_t *d; } Xz;
typedef struct { Xz n, d; } Xq;

static void xz_free(Xz *a) { xm_free(a->d); a->d = NULL; a->n = a->c = a->s = 0; }
static void xz_grow(Xz *a, int n) {
    if (n <= a->c) return;
    int c = a->c ? a->c : 4; while (c < n) c *= 2;
    uint32_t *d = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)c);
    if (a->n) memcpy(d, a->d, sizeof(uint32_t) * (size_t)a->n);
    xm_free(a->d); a->d = d; a->c = c;
}
static void xz_trim(Xz *a) { while (a->n && !a->d[a->n - 1]) a->n--; if (!a->n) a->s = 0; }
static void xz_set_u64(Xz *a, uint64_t v) { xz_grow(a, 2); a->s = 0; a->d[0] = (uint32_t)v; a->d[1] = (uint32_t)(v >> 32); a->n = 2; xz_trim(a); }
static void xz_set_i64(Xz *a, long long v) { if (v < 0) { xz_set_u64(a, (uint64_t)0 - (uint64_t)v); a->s = 1; } else xz_set_u64(a, (uint64_t)v); }
static void xz_zero(Xz *a) { a->n = 0; a->s = 0; }
static void xz_copy(Xz *r, const Xz *a) { if (r == a) return; xz_grow(r, a->n); if (a->n) memcpy(r->d, a->d, sizeof(uint32_t) * (size_t)a->n); r->n = a->n; r->s = a->s; }
static Xz xz_dup(const Xz *a) { Xz r = {0}; xz_copy(&r, a); return r; }
static Xz xz_of(long long v) { Xz r = {0}; xz_set_i64(&r, v); return r; }
static void xz_swap(Xz *a, Xz *b) { Xz t = *a; *a = *b; *b = t; }
static void xz_move(Xz *r, Xz *a) { if (r == a) return; xz_free(r); *r = *a; a->d = NULL; a->n = a->c = a->s = 0; }
static int xz_is0(const Xz *a) { return a->n == 0; }
static int xz_sgn(const Xz *a) { return a->n ? (a->s ? -1 : 1) : 0; }
static int xz_is1(const Xz *a) { return a->n == 1 && a->d[0] == 1 && !a->s; }
static int xz_odd(const Xz *a) { return a->n && (a->d[0] & 1); }
static int xz_cmpabs(const Xz *a, const Xz *b) {
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (int i = a->n - 1; i >= 0; i--) if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}
static int xz_cmp(const Xz *a, const Xz *b) {
    const int sa = xz_sgn(a), sb = xz_sgn(b);
    if (sa != sb) return sa < sb ? -1 : 1;
    const int c = xz_cmpabs(a, b); return sa < 0 ? -c : c;
}
static int xz_cmp_i(const Xz *a, long long v) { Xz t = {0}; uint32_t buf[2]; t.d = buf; t.c = 2; if (v < 0) { uint64_t u = (uint64_t)0 - (uint64_t)v; buf[0] = (uint32_t)u; buf[1] = (uint32_t)(u >> 32); t.n = 2; t.s = 1; } else { buf[0] = (uint32_t)v; buf[1] = (uint32_t)((uint64_t)v >> 32); t.n = 2; } while (t.n && !buf[t.n - 1]) t.n--; if (!t.n) t.s = 0; return xz_cmp(a, &t); }
/* cabe num int64? */
static int xz_fits64(const Xz *a) {
    if (a->n <= 1) return 1;
    if (a->n > 2) return 0;
    const uint64_t m = ((uint64_t)a->d[1] << 32) | a->d[0];
    return a->s ? m <= (uint64_t)1 << 63 : m < (uint64_t)1 << 63;
}
static long long xz_get_i64(const Xz *a) {
    uint64_t m = 0; if (a->n > 0) m = a->d[0]; if (a->n > 1) m |= (uint64_t)a->d[1] << 32;
    return a->s ? (long long)((uint64_t)0 - m) : (long long)m;
}
static uint64_t xz_get_u64(const Xz *a) { uint64_t m = 0; if (a->n > 0) m = a->d[0]; if (a->n > 1) m |= (uint64_t)a->d[1] << 32; return m; }
static double xz_get_d(const Xz *a) {
    double r = 0; for (int i = a->n - 1; i >= 0; i--) r = r * 4294967296.0 + a->d[i];
    return a->s ? -r : r;
}
/* log2 aproximado de |a| (para numeros grandes demais para double) */
static double xz_log2(const Xz *a) {
    if (!a->n) return -1e300;
    if (a->n <= 30) { double d = xz_get_d(a); return log2(fabs(d)); }
    double top = 0; for (int i = a->n - 1; i >= a->n - 3; i--) top = top * 4294967296.0 + a->d[i];
    return log2(top) + 32.0 * (a->n - 3);
}
static int xz_bits(const Xz *a) {
    if (!a->n) return 0;
    uint32_t t = a->d[a->n - 1]; int b = 0; while (t) { b++; t >>= 1; }
    return (a->n - 1) * 32 + b;
}
static int xz_bit(const Xz *a, int i) { const int w = i >> 5; return w < a->n ? (int)((a->d[w] >> (i & 31)) & 1) : 0; }

/* |r| = |a| + |b| */
static void xz_mag_add(Xz *r, const Xz *a, const Xz *b) {
    if (a->n < b->n) { const Xz *t = a; a = b; b = t; }
    const int an = a->n, bn = b->n;
    xz_grow(r, an + 1);
    uint64_t c = 0;
    for (int i = 0; i < an; i++) { c += (uint64_t)a->d[i] + (i < bn ? b->d[i] : 0); r->d[i] = (uint32_t)c; c >>= 32; }
    r->d[an] = (uint32_t)c; r->n = an + 1; xz_trim(r);
}
/* |r| = |a| - |b|, com |a| >= |b| */
static void xz_mag_sub(Xz *r, const Xz *a, const Xz *b) {
    const int an = a->n, bn = b->n;
    xz_grow(r, an);
    int64_t br = 0;
    for (int i = 0; i < an; i++) {
        int64_t t = (int64_t)a->d[i] - (i < bn ? (int64_t)b->d[i] : 0) - br;
        br = t < 0; r->d[i] = (uint32_t)t;
    }
    r->n = an; xz_trim(r);
}
static void xz_addsub(Xz *r, const Xz *a, const Xz *b, int neg_b) {
    const int sb = b->s ^ neg_b, sa = a->s;
    if (sa == sb) { const int s = sa; xz_mag_add(r, a, b); r->s = r->n ? s : 0; return; }
    const int c = xz_cmpabs(a, b);
    if (c == 0) { xz_zero(r); return; }
    if (c > 0) { const int s = sa; xz_mag_sub(r, a, b); r->s = r->n ? s : 0; }
    else { const int s = sb; xz_mag_sub(r, b, a); r->s = r->n ? s : 0; }
}
static void xz_add(Xz *r, const Xz *a, const Xz *b) { xz_addsub(r, a, b, 0); }
static void xz_sub(Xz *r, const Xz *a, const Xz *b) { xz_addsub(r, a, b, 1); }
static void xz_neg(Xz *r, const Xz *a) { xz_copy(r, a); if (r->n) r->s ^= 1; }
static void xz_abs(Xz *r, const Xz *a) { xz_copy(r, a); r->s = 0; }
static void xz_add_i(Xz *r, const Xz *a, long long v) { Xz t = xz_of(v); xz_add(r, a, &t); xz_free(&t); }

/* produto de magnitudes em r[0..an+bn) (r zerado pelo chamador nao e preciso) */
static void xz_mul_school(uint32_t *r, const uint32_t *a, int an, const uint32_t *b, int bn) {
    memset(r, 0, sizeof(uint32_t) * (size_t)(an + bn));
    for (int i = 0; i < an; i++) {
        uint64_t c = 0; const uint64_t ai = a[i];
        if (!ai) continue;
        for (int j = 0; j < bn; j++) { c += ai * b[j] + r[i + j]; r[i + j] = (uint32_t)c; c >>= 32; }
        r[i + bn] = (uint32_t)c;
    }
}
/* soma acumulada: r[0..] += a[0..an); devolve o vai-um final propagado ate rn */
static void xz_acc(uint32_t *r, int rn, const uint32_t *a, int an) {
    uint64_t c = 0; int i = 0;
    for (; i < an; i++) { c += (uint64_t)r[i] + a[i]; r[i] = (uint32_t)c; c >>= 32; }
    for (; c && i < rn; i++) { c += r[i]; r[i] = (uint32_t)c; c >>= 32; }
}
static void xz_dec(uint32_t *r, int rn, const uint32_t *a, int an) {
    int64_t br = 0; int i = 0;
    for (; i < an; i++) { int64_t t = (int64_t)r[i] - a[i] - br; br = t < 0; r[i] = (uint32_t)t; }
    for (; br && i < rn; i++) { int64_t t = (int64_t)r[i] - br; br = t < 0; r[i] = (uint32_t)t; }
}
/* Karatsuba para operandos do mesmo tamanho n (r com 2n palavras) */
static void xz_kara(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
    if (n < 40) { xz_mul_school(r, a, n, b, n); return; }
    xm_tick();
    const int h = n / 2, hh = n - h;          /* a = a1*B^h + a0 */
    uint32_t *sa = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(hh + 1)), *sb = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(hh + 1));
    uint32_t *m = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(2 * hh + 2));
    memset(sa, 0, sizeof(uint32_t) * (size_t)(hh + 1)); memset(sb, 0, sizeof(uint32_t) * (size_t)(hh + 1));
    memcpy(sa, a + h, sizeof(uint32_t) * (size_t)hh); xz_acc(sa, hh + 1, a, h);
    memcpy(sb, b + h, sizeof(uint32_t) * (size_t)hh); xz_acc(sb, hh + 1, b, h);
    xz_kara(m, sa, sb, hh + 1);                     /* (a0+a1)(b0+b1) */
    memset(r, 0, sizeof(uint32_t) * (size_t)(2 * n));
    xz_kara(r, a, b, h);                            /* z0 em r[0..2h) */
    xz_kara(r + 2 * h, a + h, b + h, hh);           /* z2 em r[2h..2n) */
    xz_dec(m, 2 * hh + 2, r, 2 * h);
    xz_dec(m, 2 * hh + 2, r + 2 * h, 2 * hh);
    int mn = 2 * hh + 2; while (mn && !m[mn - 1]) mn--;
    xz_acc(r + h, 2 * n - h, m, mn);
    xm_free(sa); xm_free(sb); xm_free(m);
}
static void xz_mul(Xz *r, const Xz *a, const Xz *b) {
    if (!a->n || !b->n) { xz_zero(r); return; }
    const int an = a->n, bn = b->n, s = a->s ^ b->s;
    uint32_t *t = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(an + bn + 1));
    if (an >= 40 && bn >= 40 && an == bn) xz_kara(t, a->d, b->d, an);
    else if (an >= 40 && bn >= 40) {
        const int n = an > bn ? an : bn;
        uint32_t *pa = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)n), *pb = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)n);
        memset(pa, 0, sizeof(uint32_t) * (size_t)n); memset(pb, 0, sizeof(uint32_t) * (size_t)n);
        memcpy(pa, a->d, sizeof(uint32_t) * (size_t)an); memcpy(pb, b->d, sizeof(uint32_t) * (size_t)bn);
        uint32_t *t2 = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(2 * n));
        xz_kara(t2, pa, pb, n); memcpy(t, t2, sizeof(uint32_t) * (size_t)(an + bn));
        xm_free(pa); xm_free(pb); xm_free(t2);
    } else xz_mul_school(t, a->d, an, b->d, bn);
    xm_free(r->d); r->d = t; r->c = an + bn + 1; r->n = an + bn; r->s = s; xz_trim(r);
}
static void xz_mul_i(Xz *r, const Xz *a, long long v) { Xz t = xz_of(v); xz_mul(r, a, &t); xz_free(&t); }
static void xz_sqr(Xz *r, const Xz *a) { xz_mul(r, a, a); }
/* divide |a| por d (pequeno): quociente em q (pode ser NULL), devolve o resto */
static uint32_t xz_divmod_u32(Xz *q, const Xz *a, uint32_t d) {
    uint64_t rem = 0; const int n = a->n, s = a->s;
    uint32_t *t = q ? (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(n + 1)) : NULL;
    for (int i = n - 1; i >= 0; i--) { const uint64_t cur = (rem << 32) | a->d[i]; if (t) t[i] = (uint32_t)(cur / d); rem = cur % d; }
    if (q) { xm_free(q->d); q->d = t; q->c = n + 1; q->n = n; q->s = s; xz_trim(q); }
    return (uint32_t)rem;
}
static uint32_t xz_mod_u32(const Xz *a, uint32_t d) {
    uint64_t rem = 0; for (int i = a->n - 1; i >= 0; i--) rem = ((rem << 32) | a->d[i]) % d;
    if (a->s && rem) rem = d - rem;
    return (uint32_t)rem;
}
static int xz_clz32(uint32_t x) { int n = 0; if (!x) return 32; while (!(x & 0x80000000u)) { x <<= 1; n++; } return n; }
/* divisao truncada: q = trunc(a/b), r = a - q*b (sinal de a). q ou r podem ser NULL */
static void xz_tdivmod(Xz *q, Xz *r, const Xz *a, const Xz *b) {
    if (!b->n) xm_fail("division by zero.");
    const int sa = a->s, sq = a->s ^ b->s;
    if (xz_cmpabs(a, b) < 0) { if (r) xz_copy(r, a); if (q) xz_zero(q); return; }
    if (b->n == 1) {
        Xz qq = {0}; const uint32_t rem = xz_divmod_u32(&qq, a, b->d[0]);
        qq.s = qq.n ? sq : 0;
        if (r) { xz_set_u64(r, rem); r->s = r->n ? sa : 0; }
        if (q) xz_move(q, &qq); else xz_free(&qq);
        return;
    }
    xm_tick();
    const int n = b->n, m = a->n - b->n, sh = xz_clz32(b->d[n - 1]);
    uint32_t *u = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(a->n + 1)), *v = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)n);
    uint32_t *qd = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(m + 1));
    if (sh) {
        for (int i = n - 1; i > 0; i--) v[i] = (b->d[i] << sh) | (b->d[i - 1] >> (32 - sh));
        v[0] = b->d[0] << sh;
        u[a->n] = a->d[a->n - 1] >> (32 - sh);
        for (int i = a->n - 1; i > 0; i--) u[i] = (a->d[i] << sh) | (a->d[i - 1] >> (32 - sh));
        u[0] = a->d[0] << sh;
    } else { memcpy(v, b->d, sizeof(uint32_t) * (size_t)n); memcpy(u, a->d, sizeof(uint32_t) * (size_t)a->n); u[a->n] = 0; }
    for (int j = m; j >= 0; j--) {
        const uint64_t num = ((uint64_t)u[j + n] << 32) | u[j + n - 1];
        uint64_t qh = num / v[n - 1], rh = num % v[n - 1];
        while (qh >= 0x100000000ull || qh * v[n - 2] > ((rh << 32) | u[j + n - 2])) { qh--; rh += v[n - 1]; if (rh >= 0x100000000ull) break; }
        int64_t br = 0; uint64_t c = 0;
        for (int i = 0; i < n; i++) {
            const uint64_t p = qh * v[i] + c; c = p >> 32;
            const int64_t t = (int64_t)u[i + j] - (int64_t)(p & 0xffffffffu) - br;
            u[i + j] = (uint32_t)t; br = t < 0;
        }
        const int64_t t = (int64_t)u[j + n] - (int64_t)c - br; u[j + n] = (uint32_t)t;
        if (t < 0) {
            qh--; uint64_t cc = 0;
            for (int i = 0; i < n; i++) { const uint64_t s = (uint64_t)u[i + j] + v[i] + cc; u[i + j] = (uint32_t)s; cc = s >> 32; }
            u[j + n] += (uint32_t)cc;
        }
        qd[j] = (uint32_t)qh;
    }
    if (r) {
        xz_grow(r, n);
        for (int i = 0; i < n; i++) r->d[i] = sh ? (u[i] >> sh) | (i + 1 < n + 1 ? (uint32_t)((uint64_t)u[i + 1] << (32 - sh)) : 0) : u[i];
        r->n = n; r->s = sa; xz_trim(r);
    }
    if (q) { xm_free(q->d); q->d = qd; q->c = m + 1; q->n = m + 1; q->s = sq; xz_trim(q); } else xm_free(qd);
    xm_free(u); xm_free(v);
}
/* divisao com piso: q = floor(a/b), r = a - q*b (sinal de b) */
static void xz_fdivmod(Xz *q, Xz *r, const Xz *a, const Xz *b) {
    Xz qq = {0}, rr = {0};
    xz_tdivmod(&qq, &rr, a, b);
    if (rr.n && (rr.s != b->s)) { xz_add_i(&qq, &qq, -1); xz_add(&rr, &rr, b); }
    if (q) xz_move(q, &qq); else xz_free(&qq);
    if (r) xz_move(r, &rr); else xz_free(&rr);
}
/* r = a mod m, em [0, m) para m > 0 */
static void xz_mod(Xz *r, const Xz *a, const Xz *m) {
    Xz rr = {0}; xz_tdivmod(NULL, &rr, a, m);
    if (rr.s && rr.n) { Xz am = {0}; xz_abs(&am, m); xz_add(&rr, &rr, &am); xz_free(&am); }
    xz_move(r, &rr);
}
static void xz_div(Xz *q, const Xz *a, const Xz *b) { xz_tdivmod(q, NULL, a, b); }
static int xz_divisible(const Xz *a, const Xz *b) { Xz r = {0}; xz_tdivmod(NULL, &r, a, b); const int z = r.n == 0; xz_free(&r); return z; }
static void xz_shl(Xz *r, const Xz *a, int k) {
    if (!a->n || !k) { xz_copy(r, a); return; }
    const int w = k >> 5, b = k & 31, n = a->n, s = a->s;
    uint32_t *t = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)(n + w + 1));
    memset(t, 0, sizeof(uint32_t) * (size_t)w);
    t[n + w] = 0;
    for (int i = n - 1; i >= 0; i--) {
        t[i + w + 1] |= b ? a->d[i] >> (32 - b) : 0;
        t[i + w] = a->d[i] << b;
    }
    xm_free(r->d); r->d = t; r->c = n + w + 1; r->n = n + w + 1; r->s = s; xz_trim(r);
}
/* deslocamento a direita da magnitude (trunca para zero) */
static void xz_shr(Xz *r, const Xz *a, int k) {
    const int w = k >> 5, b = k & 31, s = a->s;
    if (w >= a->n) { xz_zero(r); return; }
    const int n = a->n - w;
    uint32_t *t = (uint32_t *)xm_alloc(sizeof(uint32_t) * (size_t)n);
    for (int i = 0; i < n; i++) t[i] = b ? (a->d[i + w] >> b) | (i + w + 1 < a->n ? a->d[i + w + 1] << (32 - b) : 0) : a->d[i + w];
    xm_free(r->d); r->d = t; r->c = n; r->n = n; r->s = s; xz_trim(r);
}
static int xz_ctz(const Xz *a) { int k = 0; for (int i = 0; i < a->n; i++) { if (a->d[i]) { uint32_t x = a->d[i]; while (!(x & 1)) { x >>= 1; k++; } return k; } k += 32; } return 0; }
static void xz_pow(Xz *r, const Xz *a, unsigned long e) {
    Xz b = xz_dup(a), acc = xz_of(1);
    while (e) { if (e & 1) xz_mul(&acc, &acc, &b); e >>= 1; if (e) xz_sqr(&b, &b); xm_tick(); }
    xz_move(r, &acc); xz_free(&b);
}
static void xz_mulmod(Xz *r, const Xz *a, const Xz *b, const Xz *m) { xz_mul(r, a, b); xz_mod(r, r, m); }
/* r = a^e mod m (e >= 0), janela de 4 bits */
static void xz_powmod(Xz *r, const Xz *a, const Xz *e, const Xz *m) {
    if (xz_is1(m)) { xz_zero(r); return; }
    Xz base = {0}; xz_mod(&base, a, m);
    Xz tab[16]; memset(tab, 0, sizeof tab);
    xz_set_i64(&tab[0], 1); xz_copy(&tab[1], &base);
    for (int i = 2; i < 16; i++) xz_mulmod(&tab[i], &tab[i - 1], &base, m);
    Xz acc = xz_of(1);
    const int nb = xz_bits(e);
    int i = nb - 1;
    while (i >= 0) {
        if (!xz_bit(e, i)) { xz_mulmod(&acc, &acc, &acc, m); i--; continue; }
        int l = i - 3 < 0 ? 0 : i - 3, w = 0;
        while (!xz_bit(e, l)) l++;
        for (int k = i; k >= l; k--) { xz_mulmod(&acc, &acc, &acc, m); w = (w << 1) | xz_bit(e, k); }
        xz_mulmod(&acc, &acc, &tab[w], m);
        i = l - 1;
        xm_tick();
    }
    xz_move(r, &acc);
    for (int k = 0; k < 16; k++) xz_free(&tab[k]);
    xz_free(&base);
}
static void xz_powmod_u(Xz *r, const Xz *a, uint64_t e, const Xz *m) { Xz E = {0}; xz_set_u64(&E, e); xz_powmod(r, a, &E, m); xz_free(&E); }
static void xz_gcd(Xz *r, const Xz *a, const Xz *b) {
    Xz x = {0}, y = {0}, t = {0}; xz_abs(&x, a); xz_abs(&y, b);
    while (y.n) { xz_tdivmod(NULL, &t, &x, &y); xz_swap(&x, &y); xz_swap(&y, &t); xm_tick(); }
    xz_move(r, &x); xz_free(&y); xz_free(&t);
}
static void xz_lcm(Xz *r, const Xz *a, const Xz *b) {
    if (!a->n || !b->n) { xz_zero(r); return; }
    Xz g = {0}, t = {0}; xz_gcd(&g, a, b); xz_div(&t, a, &g); xz_mul(&t, &t, b); t.s = 0; xz_move(r, &t); xz_free(&g);
}
/* g = gcd(a, b) = x*a + y*b */
static void xz_egcd(Xz *g, Xz *x, Xz *y, const Xz *a, const Xz *b) {
    Xz r0 = xz_dup(a), r1 = xz_dup(b), s0 = xz_of(1), s1 = xz_of(0), t0 = xz_of(0), t1 = xz_of(1), q = {0}, tmp = {0}, rr = {0};
    while (r1.n) {
        xz_fdivmod(&q, &rr, &r0, &r1);
        xz_swap(&r0, &r1); xz_swap(&r1, &rr);
        xz_mul(&tmp, &q, &s1); xz_sub(&tmp, &s0, &tmp); xz_swap(&s0, &s1); xz_swap(&s1, &tmp);
        xz_mul(&tmp, &q, &t1); xz_sub(&tmp, &t0, &tmp); xz_swap(&t0, &t1); xz_swap(&t1, &tmp);
        xm_tick();
    }
    if (r0.s) { xz_neg(&r0, &r0); xz_neg(&s0, &s0); xz_neg(&t0, &t0); }
    if (g) xz_move(g, &r0);
    if (x) xz_move(x, &s0);
    if (y) xz_move(y, &t0);
    xz_free(&r0); xz_free(&r1); xz_free(&s0); xz_free(&s1); xz_free(&t0); xz_free(&t1); xz_free(&q); xz_free(&tmp); xz_free(&rr);
}
/* inverso de a mod m; 0 se nao existe */
static int xz_invmod(Xz *r, const Xz *a, const Xz *m) {
    Xz g = {0}, x = {0}, am = {0}; xz_mod(&am, a, m);
    xz_egcd(&g, &x, NULL, &am, m);
    const int ok = xz_is1(&g);
    if (ok) xz_mod(r, &x, m);
    xz_free(&g); xz_free(&x); xz_free(&am);
    return ok;
}
/* raiz inteira k-esima (piso) de a >= 0 */
static void xz_iroot(Xz *r, const Xz *a, unsigned k) {
    if (a->s) xm_fail("root of a negative number.");
    if (a->n == 0 || k == 1) { xz_copy(r, a); return; }
    const int b = xz_bits(a);
    Xz x = {0}, y = {0}, t = {0}, km1 = {0};
    xz_set_i64(&x, 1); xz_shl(&x, &x, (b + (int)k - 1) / (int)k);       /* x >= raiz */
    xz_set_i64(&km1, (long long)k - 1);
    for (;;) {
        xz_pow(&t, &x, k - 1); xz_div(&t, a, &t);
        xz_mul(&y, &x, &km1); xz_add(&y, &y, &t); xz_divmod_u32(&y, &y, k);
        if (xz_cmp(&y, &x) >= 0) break;
        xz_swap(&x, &y);
        xm_tick();
    }
    xz_move(r, &x); xz_free(&y); xz_free(&t); xz_free(&km1);
}
static void xz_sqrt(Xz *r, const Xz *a) { xz_iroot(r, a, 2); }
static int xz_is_square(const Xz *a, Xz *root) {
    if (a->s) return 0;
    static const unsigned char q16[16] = {1, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
    if (a->n && !q16[a->d[0] & 15]) return 0;
    Xz s = {0}, t = {0}; xz_sqrt(&s, a); xz_sqr(&t, &s);
    const int ok = !xz_cmp(&t, a);
    if (ok && root) xz_move(root, &s); else xz_free(&s);
    xz_free(&t); return ok;
}
/* a = b^k com k > 1 maximo? devolve k (1 se nao e potencia) e a base */
static int xz_perfect_power(const Xz *a, Xz *base) {
    if (a->s || xz_cmp_i(a, 3) < 0) { if (base) xz_copy(base, a); return 1; }
    const int nb = xz_bits(a);
    int best = 1; Xz r = {0}, t = {0};
    if (base) xz_copy(base, a);
    for (int k = 2; k <= nb; k++) {
        int isp = 1; for (int d = 2; d * d <= k; d++) if (k % d == 0) isp = 0;
        if (!isp) continue;
        xz_iroot(&r, a, (unsigned)k); xz_pow(&t, &r, (unsigned)k);
        if (!xz_cmp(&t, a)) {
            /* a = r^k; r pode ser potencia de novo */
            Xz b2 = {0}; int k2 = xz_perfect_power(&r, &b2);
            best = k * k2; if (base) xz_copy(base, &b2);
            xz_free(&b2); break;
        }
        xm_tick();
    }
    xz_free(&r); xz_free(&t);
    return best;
}
/* simbolo de Jacobi (a/n), n impar positivo */
static int xz_jacobi(const Xz *a0, const Xz *n0) {
    Xz a = {0}, n = xz_dup(n0), t = {0}; xz_mod(&a, a0, &n);
    int res = 1;
    while (a.n) {
        int z = xz_ctz(&a);
        if (z) {
            xz_shr(&a, &a, z);
            const uint32_t r8 = n.d[0] & 7;
            if ((z & 1) && (r8 == 3 || r8 == 5)) res = -res;
        }
        if ((a.d[0] & 3) == 3 && (n.d[0] & 3) == 3) res = -res;
        xz_mod(&t, &n, &a); xz_swap(&n, &a); xz_swap(&a, &t);
        xm_tick();
    }
    const int one = xz_is1(&n);
    xz_free(&a); xz_free(&n); xz_free(&t);
    return one ? res : 0;
}

/* ---- texto ---- */
static char *xz_str(const Xz *a) {
    if (!a->n) return xm_strdup("0");
    Xz t = {0}; xz_abs(&t, a);
    const size_t cap = (size_t)a->n * 10 + 4;
    char *buf = (char *)xm_alloc(cap); size_t o = cap - 1; buf[o] = 0;
    while (t.n) {
        uint32_t r = xz_divmod_u32(&t, &t, 1000000000u);
        for (int i = 0; i < 9; i++) { buf[--o] = (char)('0' + r % 10); r /= 10; if (!t.n && !r) break; }
        xm_tick();
    }
    while (buf[o] == '0' && buf[o + 1]) o++;
    if (a->s) buf[--o] = '-';
    char *res = xm_strdup(buf + o); xm_free(buf); xz_free(&t);
    return res;
}
/* texto de um numero muito longo encurtado: os primeiros e os ultimos digitos e a quantidade */
static void xm_put_z(const Xz *a) {
    char *s = xz_str(a); const size_t n = strlen(s);
    if (n <= 2000) xm_ps(s);
    else xm_p("%.60s...%s (%zu digits)", s, s + n - 60, n - (s[0] == '-'));
    xm_free(s);
}
static char *xz_hex(const Xz *a) {
    if (!a->n) return xm_strdup("0x0");
    char *buf = (char *)xm_alloc((size_t)a->n * 8 + 4); size_t o = 0;
    if (a->s) buf[o++] = '-';
    buf[o++] = '0'; buf[o++] = 'x';
    int started = 0;
    for (int i = a->n - 1; i >= 0; i--) for (int k = 28; k >= 0; k -= 4) {
        const int h = (int)((a->d[i] >> k) & 15);
        if (!h && !started) continue;
        started = 1; buf[o++] = "0123456789abcdef"[h];
    }
    buf[o] = 0; return buf;
}
/* le um inteiro em decimal ou 0x hexadecimal; devolve o fim do que leu (NULL se nao era numero) */
static const char *xz_parse(Xz *r, const char *s) {
    const char *p = s; int neg = 0;
    while (isspace((unsigned char)*p)) p++;
    if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
    xz_zero(r);
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && isxdigit((unsigned char)p[2])) {
        p += 2;
        while (isxdigit((unsigned char)*p)) {
            const int h = isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10);
            xz_shl(r, r, 4); xz_add_i(r, r, h); p++;
        }
    } else {
        if (!isdigit((unsigned char)*p)) return NULL;
        Xz m = {0};
        while (isdigit((unsigned char)*p) || (*p == '_' && isdigit((unsigned char)p[1]))) {
            uint32_t chunk = 0; int k = 0;
            while (k < 9 && (isdigit((unsigned char)*p) || (*p == '_' && isdigit((unsigned char)p[1])))) { if (*p != '_') { chunk = chunk * 10 + (uint32_t)(*p - '0'); k++; } p++; }
            uint32_t mul = 1; for (int i = 0; i < k; i++) mul *= 10;
            xz_set_u64(&m, mul); xz_mul(r, r, &m); xz_add_i(r, r, chunk);
        }
        xz_free(&m);
    }
    if (neg && r->n) r->s = 1;
    return p;
}

/* ---- racionais ---- */
static void xq_free(Xq *a) { xz_free(&a->n); xz_free(&a->d); }
static void xq_norm(Xq *a) {
    if (!a->d.n) xm_fail("division by zero.");
    if (a->d.s) { a->d.s = 0; if (a->n.n) a->n.s ^= 1; }
    if (!a->n.n) { xz_set_i64(&a->d, 1); return; }
    if (xz_is1(&a->d)) return;
    Xz g = {0}; xz_gcd(&g, &a->n, &a->d);
    if (!xz_is1(&g)) { xz_div(&a->n, &a->n, &g); xz_div(&a->d, &a->d, &g); }
    xz_free(&g);
}
static void xq_set_i(Xq *a, long long v) { xz_set_i64(&a->n, v); xz_set_i64(&a->d, 1); }
static void xq_set_z(Xq *a, const Xz *z) { xz_copy(&a->n, z); xz_set_i64(&a->d, 1); }
static void xq_set_frac(Xq *a, long long p, long long q) { xz_set_i64(&a->n, p); xz_set_i64(&a->d, q); xq_norm(a); }
static Xq xq_of(long long v) { Xq r = {{0}, {0}}; xq_set_i(&r, v); return r; }
static void xq_copy(Xq *r, const Xq *a) { xz_copy(&r->n, &a->n); xz_copy(&r->d, &a->d); }
static Xq xq_dup(const Xq *a) { Xq r = {{0}, {0}}; xq_copy(&r, a); return r; }
static int xq_is0(const Xq *a) { return a->n.n == 0; }
static int xq_is1(const Xq *a) { return xz_is1(&a->n) && xz_is1(&a->d); }
static int xq_isint(const Xq *a) { return xz_is1(&a->d); }
static int xq_sgn(const Xq *a) { return xz_sgn(&a->n); }
static void xq_add(Xq *r, const Xq *a, const Xq *b) {
    if (xz_is1(&a->d) && xz_is1(&b->d)) { xz_add(&r->n, &a->n, &b->n); xz_set_i64(&r->d, 1); return; }
    Xz t = {0}, u = {0}, d = {0};
    xz_mul(&t, &a->n, &b->d); xz_mul(&u, &b->n, &a->d); xz_mul(&d, &a->d, &b->d);
    xz_add(&r->n, &t, &u); xz_move(&r->d, &d); xq_norm(r);
    xz_free(&t); xz_free(&u);
}
static void xq_neg(Xq *r, const Xq *a) { xq_copy(r, a); if (r->n.n) r->n.s ^= 1; }
static void xq_sub(Xq *r, const Xq *a, const Xq *b) { Xq nb = {{0}, {0}}; xq_neg(&nb, b); xq_add(r, a, &nb); xq_free(&nb); }
static void xq_mul(Xq *r, const Xq *a, const Xq *b) {
    if (xz_is1(&a->d) && xz_is1(&b->d)) { xz_mul(&r->n, &a->n, &b->n); xz_set_i64(&r->d, 1); return; }
    Xz n = {0}, d = {0}; xz_mul(&n, &a->n, &b->n); xz_mul(&d, &a->d, &b->d);
    xz_move(&r->n, &n); xz_move(&r->d, &d); xq_norm(r);
}
static void xq_inv(Xq *r, const Xq *a) {
    if (!a->n.n) xm_fail("division by zero.");
    Xz n = xz_dup(&a->d), d = xz_dup(&a->n);
    if (d.s) { d.s = 0; n.s = n.n ? 1 : 0; }
    xz_move(&r->n, &n); xz_move(&r->d, &d);
}
static void xq_div(Xq *r, const Xq *a, const Xq *b) { Xq t = {{0}, {0}}; xq_inv(&t, b); xq_mul(r, a, &t); xq_free(&t); }
static int xq_cmp(const Xq *a, const Xq *b) {
    Xz t = {0}, u = {0}; xz_mul(&t, &a->n, &b->d); xz_mul(&u, &b->n, &a->d);
    const int c = xz_cmp(&t, &u); xz_free(&t); xz_free(&u); return c;
}
static int xq_eq(const Xq *a, const Xq *b) { return !xz_cmp(&a->n, &b->n) && !xz_cmp(&a->d, &b->d); }
static double xq_get_d(const Xq *a) {
    if (a->n.n < 30 && a->d.n < 30) return xz_get_d(&a->n) / xz_get_d(&a->d);
    return (xz_log2(&a->n) - xz_log2(&a->d) > 1020) ? (a->n.s ? -HUGE_VAL : HUGE_VAL) : pow(2.0, xz_log2(&a->n) - xz_log2(&a->d)) * (a->n.s ? -1 : 1);
}
static void xq_pow(Xq *r, const Xq *a, long e) {
    Xq b = xq_dup(a);
    if (e < 0) { xq_inv(&b, &b); e = -e; }
    xz_pow(&b.n, &b.n, (unsigned long)e); xz_pow(&b.d, &b.d, (unsigned long)e);
    xq_free(r); *r = b;
}
static char *xq_str(const Xq *a) {
    char *n = xz_str(&a->n);
    if (xz_is1(&a->d)) return n;
    char *d = xz_str(&a->d); XmS s = {0}; xs_puts(&s, n); xs_puts(&s, "/"); xs_puts(&s, d);
    xm_free(n); xm_free(d); return s.p;
}
/* le "3", "-3/4", "1.25", "2e-3", "0x1f" como racional exato */
static const char *xq_parse(Xq *r, const char *s) {
    const char *p = s; while (isspace((unsigned char)*p)) p++;
    int neg = 0; if (*p == '-' || *p == '+') { neg = *p == '-'; p++; }
    if (!(isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1])))) return NULL;
    xq_set_i(r, 0);
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { p = xz_parse(&r->n, p); if (neg) xz_neg(&r->n, &r->n); return p; }
    Xz ip = {0}; long frac = 0;
    while (isdigit((unsigned char)*p)) { xz_mul_i(&ip, &ip, 10); xz_add_i(&ip, &ip, *p - '0'); p++; }
    if (*p == '.' && isdigit((unsigned char)p[1])) { p++; while (isdigit((unsigned char)*p)) { xz_mul_i(&ip, &ip, 10); xz_add_i(&ip, &ip, *p - '0'); frac++; p++; } }
    long ex = 0;
    if ((*p == 'e' || *p == 'E') && (isdigit((unsigned char)p[1]) || ((p[1] == '-' || p[1] == '+') && isdigit((unsigned char)p[2])))) {
        p++; int en = 0; if (*p == '-' || *p == '+') { en = *p == '-'; p++; }
        while (isdigit((unsigned char)*p)) { if (ex < 100000) ex = ex * 10 + (*p - '0'); p++; }
        if (en) ex = -ex;
    }
    ex -= frac;
    Xz ten = xz_of(10), pw = {0};
    if (labs(ex) > 20000) xm_fail("exponent too large in %.40s.", s);
    xz_pow(&pw, &ten, (unsigned long)labs(ex));
    if (ex >= 0) { xz_mul(&r->n, &ip, &pw); xz_set_i64(&r->d, 1); }
    else { xz_copy(&r->n, &ip); xz_copy(&r->d, &pw); }
    if (neg && r->n.n) r->n.s = 1;
    if (*p == '/' && isdigit((unsigned char)p[1])) { Xz d = {0}; p = xz_parse(&d, p + 1); xz_mul(&r->d, &r->d, &d); xz_free(&d); }
    xq_norm(r);
    xz_free(&ip); xz_free(&ten); xz_free(&pw);
    return p;
}

/* ---- avaliador de expressoes numericas exatas: + - * / % ^ ! ( ), gcd lcm binomial fib factorial ----
 * Resultado racional exato; potencias com expoente inteiro. Serve para "2^127-1", "10!+1", "fib(300)". */
typedef struct { const char *p; int err; char msg[200]; } XqEv;
static void xqe_ws(XqEv *e) { while (isspace((unsigned char)*e->p)) e->p++; }
static void xqe_expr(XqEv *e, Xq *r);
static void xqe_fail(XqEv *e, const char *m) { if (!e->err) { e->err = 1; snprintf(e->msg, sizeof e->msg, "%s near \"%.20s\"", m, e->p); } }
static void xqe_atom(XqEv *e, Xq *r) {
    xqe_ws(e);
    if (*e->p == '(') { e->p++; xqe_expr(e, r); xqe_ws(e); if (*e->p == ')') e->p++; else xqe_fail(e, "missing )"); return; }
    if (isalpha((unsigned char)*e->p)) {
        char name[24]; int k = 0;
        while (isalnum((unsigned char)*e->p) && k < 23) name[k++] = *e->p++;
        name[k] = 0; xqe_ws(e);
        Xq a[3] = {{{0}, {0}}, {{0}, {0}}, {{0}, {0}}}; int na = 0;
        if (*e->p == '(') {
            e->p++;
            for (;;) { xqe_ws(e); if (*e->p == ')') { e->p++; break; } if (na == 3) { xqe_fail(e, "too many arguments"); return; } xqe_expr(e, &a[na++]); xqe_ws(e); if (*e->p == ',') e->p++; else if (*e->p == ')') { e->p++; break; } else { xqe_fail(e, "expected , or )"); return; } }
        }
        if (e->err) return;
        for (int i = 0; i < na; i++) if (!xq_isint(&a[i])) { xqe_fail(e, "integer function with a non-integer argument"); return; }
        if (!strcmp(name, "gcd") && na == 2) { xz_gcd(&r->n, &a[0].n, &a[1].n); xz_set_i64(&r->d, 1); }
        else if (!strcmp(name, "lcm") && na == 2) { xz_lcm(&r->n, &a[0].n, &a[1].n); xz_set_i64(&r->d, 1); }
        else if ((!strcmp(name, "binomial") || !strcmp(name, "C")) && na == 2) {
            if (!xz_fits64(&a[1].n) || xz_get_i64(&a[1].n) > 1000000) { xqe_fail(e, "binomial k too large"); return; }
            long long kk = xz_get_i64(&a[1].n);
            xq_set_i(r, kk < 0 ? 0 : 1);
            Xz t = {0};
            for (long long i = 0; i < kk; i++) { xz_add_i(&t, &a[0].n, -i); xz_mul(&r->n, &r->n, &t); xz_set_i64(&t, i + 1); xz_div(&r->n, &r->n, &t); xm_tick(); }
            xz_free(&t);
        } else if (!strcmp(name, "fib") && na == 1) {
            if (!xz_fits64(&a[0].n) || xz_get_i64(&a[0].n) > 2000000 || xz_get_i64(&a[0].n) < 0) { xqe_fail(e, "fib index out of range 0..2000000"); return; }
            long long n = xz_get_i64(&a[0].n);
            Xz x = xz_of(0), y = xz_of(1), t = {0};             /* duplicacao rapida: F(2k) = F(k)(2F(k+1)-F(k)), F(2k+1) = F(k)^2+F(k+1)^2 */
            for (int b = 62; b >= 0; b--) {
                Xz c = {0}, d = {0};
                xz_add(&t, &y, &y); xz_sub(&t, &t, &x); xz_mul(&c, &x, &t);
                xz_sqr(&d, &x); xz_sqr(&t, &y); xz_add(&d, &d, &t);
                if ((n >> b) & 1) { xz_move(&x, &d); xz_add(&y, &c, &x); xz_free(&c); }
                else { xz_move(&x, &c); xz_move(&y, &d); }
            }
            xq_set_z(r, &x); xz_free(&x); xz_free(&y); xz_free(&t);
        } else if (!strcmp(name, "factorial") && na == 1) {
            if (!xz_fits64(&a[0].n) || xz_get_i64(&a[0].n) > 200000 || a[0].n.s) { xqe_fail(e, "factorial argument out of range 0..200000"); return; }
            xq_set_i(r, 1); for (long long i = 2; i <= xz_get_i64(&a[0].n); i++) { xz_mul_i(&r->n, &r->n, i); xm_tick(); }
        } else { xqe_fail(e, "unknown function (gcd, lcm, binomial, fib, factorial)"); }
        for (int i = 0; i < 3; i++) xq_free(&a[i]);
        return;
    }
    const char *q = xq_parse(r, e->p);
    if (!q) { xqe_fail(e, "expected a number"); return; }
    e->p = q;
}
static void xqe_postfix(XqEv *e, Xq *r) {
    xqe_atom(e, r);
    for (;;) {
        xqe_ws(e);
        if (*e->p == '!' && e->p[1] != '=') {
            e->p++;
            if (!xq_isint(r) || r->n.s || !xz_fits64(&r->n) || xz_get_i64(&r->n) > 200000) { xqe_fail(e, "factorial of a value out of range 0..200000"); return; }
            const long long n = xz_get_i64(&r->n); xq_set_i(r, 1);
            for (long long i = 2; i <= n; i++) { xz_mul_i(&r->n, &r->n, i); xm_tick(); }
        } else break;
    }
}
static void xqe_unary(XqEv *e, Xq *r);
static void xqe_power(XqEv *e, Xq *r) {
    xqe_postfix(e, r); xqe_ws(e);
    if (*e->p == '^' || (e->p[0] == '*' && e->p[1] == '*')) {
        e->p += *e->p == '^' ? 1 : 2;
        Xq ex = {{0}, {0}}; xqe_unary(e, &ex);
        if (e->err) return;
        if (!xq_isint(&ex) || !xz_fits64(&ex.n) || llabs(xz_get_i64(&ex.n)) > 10000000) { xqe_fail(e, "exponent must be an integer up to 10^7"); return; }
        const long ee = (long)xz_get_i64(&ex.n);
        if (ee < 0 && xq_is0(r)) { xqe_fail(e, "0 to a negative power"); return; }
        if ((double)labs(ee) * (xz_log2(&r->n) + xz_log2(&r->d)) > 4e7) { xqe_fail(e, "result too large (over ~12 million digits)"); return; }
        xq_pow(r, r, ee); xq_free(&ex);
    }
}
static void xqe_unary(XqEv *e, Xq *r) {
    xqe_ws(e);
    if (*e->p == '-') { e->p++; xqe_unary(e, r); xq_neg(r, r); return; }
    if (*e->p == '+') { e->p++; xqe_unary(e, r); return; }
    xqe_power(e, r);
}
static void xqe_term(XqEv *e, Xq *r) {
    xqe_unary(e, r);
    for (;;) {
        xqe_ws(e);
        const char op = *e->p;
        if ((op != '*' || e->p[1] == '*') && op != '/' && op != '%') break;
        e->p++;
        Xq b = {{0}, {0}}; xqe_unary(e, &b);
        if (e->err) return;
        if (op == '*') xq_mul(r, r, &b);
        else if (op == '/') { if (xq_is0(&b)) { xqe_fail(e, "division by zero"); return; } xq_div(r, r, &b); }
        else { if (!xq_isint(r) || !xq_isint(&b) || xq_is0(&b)) { xqe_fail(e, "% needs integers and a nonzero divisor"); return; } xz_mod(&r->n, &r->n, &b.n); }
        xq_free(&b);
    }
}
static void xqe_expr(XqEv *e, Xq *r) {
    xqe_term(e, r);
    for (;;) {
        xqe_ws(e);
        const char op = *e->p;
        if (op != '+' && op != '-') break;
        e->p++;
        Xq b = {{0}, {0}}; xqe_term(e, &b);
        if (e->err) return;
        if (op == '+') xq_add(r, r, &b); else xq_sub(r, r, &b);
        xq_free(&b);
    }
}
/* avalia o texto; 0 se nao for uma expressao numerica (msg explica) */
static int xq_eval(const char *s, Xq *r, char *msg, size_t mcap) {
    XqEv e = {s, 0, ""}; xq_set_i(r, 0);
    xqe_expr(&e, r); xqe_ws(&e);
    if (!e.err && *e.p) xqe_fail(&e, "unexpected text");
    if (e.err) { if (msg) snprintf(msg, mcap, "%s", e.msg); return 0; }
    return 1;
}
/* inteiro de um argumento (aceita expressao); falha com mensagem clara */
static void xz_arg(Xz *r, const char *text, const char *what) {
    Xq q = {{0}, {0}}; char msg[240];
    if (!text || !*text) xm_fail("missing %s: pass it as an integer or an integer expression like 2^89-1.", what);
    if (!xq_eval(text, &q, msg, sizeof msg)) xm_fail("%s is not a number: %s. Write it as an integer or an expression like 2^89-1, 10!+1.", what, msg);
    if (!xq_isint(&q)) xm_fail("%s must be an integer, got a fraction.", what);
    xz_move(r, &q.n); xq_free(&q);
}
static void xq_arg(Xq *r, const char *text, const char *what) {
    char msg[240];
    if (!text || !*text) xm_fail("missing %s.", what);
    if (!xq_eval(text, r, msg, sizeof msg)) xm_fail("%s is not an exact number: %s.", what, msg);
}
static void xz_arg_key(Xz *r, const char *key) { xz_arg(r, xa_str(key, NULL), key); }
