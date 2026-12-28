/* ---------- compute: aritmetica exposta para estudo: corpo, pontos, coordenadas e metodos de multiplicacao ----------
 * Nada daqui e usado pelas assinaturas nem pelas trocas de chave: ha desvios que dependem dos valores. Os escalares e numeros aparecem na
 * saida, entao nao sao lugar para chave privada. */
static const char *cy_num(uint64_t *r, int n, const char *s) {      /* decimal ou 0x...; NULL = certo */
    memset(r, 0, (size_t)n * 8); while (cy_ws((uint8_t)*s)) s++;
    if (s[0] == '0' && (s[1] | 32) == 'x') {
        size_t l = strlen(s + 2); while (l && cy_ws((uint8_t)s[1 + l])) l--;
        if (!l) return "a number is missing after 0x";
        for (size_t i = 0; i < l; i++) { const int v = cy_hexv(s[2 + i]); if (v < 0) return "numbers are decimal, or hexadecimal starting with 0x"; if (r[n - 1] >> 60) return "the number is too large"; for (int k = n - 1; k > 0; k--) r[k] = r[k] << 4 | r[k - 1] >> 60; r[0] = r[0] << 4 | (unsigned)v; }
        return NULL;
    }
    if (!isdigit((unsigned char)*s)) return "numbers are decimal, or hexadecimal starting with 0x";
    for (; isdigit((unsigned char)*s); s++) { uint64_t c = (uint64_t)(*s - '0'); for (int i = 0; i < n; i++) { const CyU128 t = (CyU128)r[i] * 10 + c; r[i] = (uint64_t)t; c = (uint64_t)(t >> 64); } if (c) return "the number is too large"; }
    while (cy_ws((uint8_t)*s)) s++;
    return *s ? "numbers are decimal, or hexadecimal starting with 0x" : NULL;
}
static void cy_say_hex(CyBuf *o, const char *label, const uint8_t *p, size_t n) { cy_str(o, label); cy_hex_enc(o, p, n); cy_put(o, '\n'); }
static void cy_say_num(CyBuf *o, const char *label, const uint64_t *a, int n) { uint8_t b[512]; size_t l = (size_t)n * 8, i = 0; cy_mp_wr(a, b, l); while (i + 1 < l && !b[i]) i++; cy_str(o, label); cy_str(o, "0x"); cy_hex_enc(o, b + i, l - i); cy_put(o, '\n'); }
/* ---- corpo: qualquer modulo impar ate 4096 bits ---- */
static int cy_mt_sqrt(uint64_t *r, const uint64_t *a, const CyMont *M) {      /* Tonelli-Shanks; 0 = nao residuo. a e r em Montgomery */
    const int n = M->n; uint64_t q[64], one[64] = {1}, e[64], z[64], c[64], t[64], x[64], b[64], m1[64]; const uint64_t zero[64] = {0};
    if (cy_mp_zero(a, n)) { memset(r, 0, (size_t)n * 8); return 1; }
    cy_mp_sub(q, M->m, one, n); cy_mt_sub(m1, zero, M->one, M); int s = 0;
#define CY_HALF(v) for (int i_ = 0; i_ < n; i_++) v[i_] = v[i_] >> 1 | (i_ + 1 < n ? v[i_ + 1] << 63 : 0)
    memcpy(e, q, (size_t)n * 8); CY_HALF(e); cy_mt_pow(t, a, e, n, M); if (memcmp(t, M->one, (size_t)n * 8)) return 0;      /* criterio de Euler */
    while (!(q[0] & 1)) { CY_HALF(q); s++; }
    memcpy(z, M->one, (size_t)n * 8); do { cy_mt_add(z, z, M->one, M); cy_mt_pow(t, z, e, n, M); } while (memcmp(t, m1, (size_t)n * 8));      /* menor nao residuo */
    cy_mt_pow(c, z, q, n, M); cy_mt_pow(t, a, q, n, M); cy_mp_add(q, q, one, n); CY_HALF(q); cy_mt_pow(x, a, q, n, M);
#undef CY_HALF
    while (memcmp(t, M->one, (size_t)n * 8)) {
        int i = 0; memcpy(b, t, (size_t)n * 8); while (memcmp(b, M->one, (size_t)n * 8)) { cy_mt_mul(b, b, b, M); i++; }
        memcpy(b, c, (size_t)n * 8); for (int k = 0; k < s - i - 1; k++) cy_mt_mul(b, b, b, M);
        cy_mt_mul(x, x, b, M); cy_mt_mul(c, b, b, M); cy_mt_mul(t, t, c, M); s = i;
    }
    memcpy(r, x, (size_t)n * 8); return 1;
}
static const char *cy_field(const char *mod, const char *op, const char *sa, const char *sb, CyBuf *o) {
    uint64_t m[64] = {0}, a[64], b[64] = {0}, r[64]; const char *e; int prime = 1, id = -1; for (int i = 0; i < CYC_N; i++) if (!strcmp(mod, CY_CURVES[i].name)) id = i;
    if (id >= 0) cy_hexw(m, 64, CY_CURVES[id].p); else if (!strcmp(mod, "ed25519") || !strcmp(mod, "x25519")) memcpy(m, CY_P25519, 32);
    else { if ((e = cy_num(m, 64, mod))) return "algorithm must be a curve (its prime is used) or an odd modulus as a number"; if (!(m[0] & 1) || cy_mp_bits(m, 64) < 2) return "the modulus must be odd and larger than 1"; const int n0 = (cy_mp_bits(m, 64) + 63) / 64; prime = cy_prime(m, n0, 20) == 1; }
    const int n = (cy_mp_bits(m, 64) + 63) / 64, two = !strcmp(op, "add") || !strcmp(op, "sub") || !strcmp(op, "mul") || !strcmp(op, "pow");
    if (!sa || (e = cy_num(a, 64, sa))) return sa ? e : "input is missing (the first number)";
    if (two && (!sb || (e = cy_num(b, 64, sb)))) return sb ? e : "input2 is missing (the second number)";
    CyMont *M = malloc(sizeof *M); if (!M) die("sem memoria");
    cy_mt_init(M, m, n); e = NULL;
    uint64_t ex[64]; memcpy(ex, b, sizeof ex); cy_mp_mod(a, a, 64, m, n); cy_mp_mod(b, b, 64, m, n); cy_mt_to(a, a, M); cy_mt_to(b, b, M);
    cy_say_num(o, "modulus = ", m, n);
    if (!strcmp(op, "add")) cy_mt_add(r, a, b, M); else if (!strcmp(op, "sub")) cy_mt_sub(r, a, b, M); else if (!strcmp(op, "mul")) cy_mt_mul(r, a, b, M); else if (!strcmp(op, "pow")) cy_mt_pow(r, a, ex, 64, M);
    else if (!strcmp(op, "inv") || !strcmp(op, "sqrt") || !strcmp(op, "legendre")) {
        if (!prime) e = "this operation needs a prime modulus";
        else if (op[0] == 'i') { if (cy_mp_zero(a, n)) e = "zero has no inverse"; else { cy_mt_inv(r, a, M); cy_str(o, "method: Fermat, a^(p-2)\n"); } }
        else { const int sq = cy_mt_sqrt(r, a, M); if (op[0] == 'l') { cy_str(o, cy_mp_zero(a, n) ? "legendre = 0\n" : sq ? "legendre = 1 (a square)\n" : "legendre = -1 (not a square)\n"); free(M); return NULL; } if (!sq) e = "the number has no square root in this field"; else cy_str(o, "method: Tonelli-Shanks; the other root is modulus - result\n"); }
    } else e = "operation must be add, sub, mul, pow, inv, sqrt or legendre";
    if (!e) { cy_mt_from(r, r, M); cy_say_num(o, "result = ", r, n); }
    free(M); return e;
}
/* ---- coordenadas jacobianas (x = X/Z^2, y = Y/Z^3): mais baratas, mas com casos especiais. Nao usam b: e o que abre o ataque da curva invalida ---- */
typedef struct { long dbl, add; } CyCnt;
static void cy_jdbl(const CyCurve *c, CyPt *r, const CyPt *p, CyCnt *k) {
    const CyMont *M = &c->p; uint64_t xx[CY_ECW], yy[CY_ECW], y4[CY_ECW], zz[CY_ECW], s[CY_ECW], m[CY_ECW], t[CY_ECW], z[CY_ECW]; k->dbl++;
    MU(xx, p->x, p->x); MU(yy, p->y, p->y); MU(y4, yy, yy); MU(zz, p->z, p->z); MU(s, p->x, yy); AD(s, s, s); AD(s, s, s);
    MU(t, zz, zz); MU(t, t, c->a); AD(m, xx, xx); AD(m, m, xx); AD(m, m, t); MU(z, p->y, p->z); AD(r->z, z, z);
    MU(t, m, m); SU(t, t, s); SU(r->x, t, s); SU(t, s, r->x); MU(t, t, m); AD(y4, y4, y4); AD(y4, y4, y4); AD(y4, y4, y4); SU(r->y, t, y4);
}
static void cy_jadd(const CyCurve *c, CyPt *r, const CyPt *p, const CyPt *q, CyCnt *k) {
    const CyMont *M = &c->p; const size_t B = (size_t)c->n * 8; if (cy_mp_zero(p->z, c->n)) { *r = *q; return; } if (cy_mp_zero(q->z, c->n)) { *r = *p; return; }
    uint64_t z1[CY_ECW], z2[CY_ECW], u1[CY_ECW], u2[CY_ECW], s1[CY_ECW], s2[CY_ECW], h[CY_ECW], w[CY_ECW], hh[CY_ECW], h3[CY_ECW], v[CY_ECW], t[CY_ECW]; 
    MU(z1, p->z, p->z); MU(z2, q->z, q->z); MU(u1, p->x, z2); MU(u2, q->x, z1); MU(s1, p->y, q->z); MU(s1, s1, z2); MU(s2, q->y, p->z); MU(s2, s2, z1);
    if (!memcmp(u1, u2, B)) { if (!memcmp(s1, s2, B)) cy_jdbl(c, r, p, k); else cy_pt_inf(c, r); return; }
    k->add++; SU(h, u2, u1); SU(w, s2, s1); MU(hh, h, h); MU(h3, hh, h); MU(v, u1, hh); MU(t, p->z, q->z); MU(r->z, t, h);
    MU(t, w, w); SU(t, t, h3); SU(t, t, v); SU(r->x, t, v); SU(t, v, r->x); MU(t, t, w); MU(s1, s1, h3); SU(r->y, t, s1);
}
static int cy_jaff(const CyCurve *c, const CyPt *in, CyPt *a) {      /* para projetivas comuns com Z = 1 */
    const CyPt s = *in, *p = &s; if (cy_mp_zero(p->z, c->n)) { cy_pt_inf(c, a); return 0; }
    const CyMont *M = &c->p; uint64_t i[CY_ECW], j[CY_ECW]; cy_mt_inv(i, p->z, M); MU(j, i, i); memset(a, 0, sizeof *a); MU(a->x, p->x, j); MU(j, j, i); MU(a->y, p->y, j); memcpy(a->z, c->p.one, (size_t)c->n * 8); return 1;
}
static void cy_mul_da(const CyCurve *c, CyPt *r, const CyPt *p, const uint64_t *k, CyCnt *n) {      /* dobra e soma: o numero de somas conta os bits 1 da chave */
    CyPt R; cy_pt_inf(c, &R); memset(R.z, 0, sizeof R.z); for (int i = cy_mp_bits(k, c->n) - 1; i >= 0; i--) { cy_jdbl(c, &R, &R, n); if (k[i / 64] >> (i % 64) & 1) cy_jadd(c, &R, &R, p, n); } *r = R;
}
static void cy_mul_wnaf(const CyCurve *c, CyPt *r, const CyPt *p, const uint64_t *k0, CyCnt *n) {      /* janela 5: digitos impares de -15 a 15, um em cada seis em media */
    uint64_t k[CY_ECW + 1] = {0}; memcpy(k, k0, (size_t)c->n * 8); int8_t d[600] = {0}; int L = 0; CyPt T[8], P2, R;
    while (!cy_mp_zero(k, c->n + 1)) {
        if (k[0] & 1) { int v = (int)(k[0] & 31); if (v > 15) v -= 32; d[L] = (int8_t)v; uint64_t w[CY_ECW + 1] = { (uint64_t)(v < 0 ? -v : v) }; if (v > 0) cy_mp_sub(k, k, w, c->n + 1); else cy_mp_add(k, k, w, c->n + 1); }
        for (int i = 0; i <= c->n; i++) k[i] = k[i] >> 1 | (i < c->n ? k[i + 1] << 63 : 0);
        L++;
    }
    T[0] = *p; cy_jdbl(c, &P2, p, n); for (int i = 1; i < 8; i++) cy_jadd(c, &T[i], &T[i - 1], &P2, n);
    cy_pt_inf(c, &R); memset(R.z, 0, sizeof R.z);
    for (int i = L - 1; i >= 0; i--) { cy_jdbl(c, &R, &R, n); if (d[i] > 0) cy_jadd(c, &R, &R, &T[d[i] / 2], n); else if (d[i]) { CyPt q; cy_pt_neg(c, &q, &T[-d[i] / 2]); cy_jadd(c, &R, &R, &q, n); } }
    *r = R;
}
static void cy_mul_ladder(const CyCurve *c, CyPt *r, const CyPt *p, const uint64_t *k, CyCnt *n) {      /* escada: uma soma e uma dobra por bit, sempre */
    CyPt A, B; cy_pt_inf(c, &A); B = *p; uint64_t s = 0;
    for (int i = c->d->bits - 1; i >= 0; i--) { const uint64_t b = k[i / 64] >> (i % 64) & 1, m = 0 - (b ^ s); s = b; uint64_t *x = (uint64_t *)&A, *y = (uint64_t *)&B; for (size_t j = 0; j < sizeof A / 8; j++) { const uint64_t t = (x[j] ^ y[j]) & m; x[j] ^= t; y[j] ^= t; } cy_pt_add(c, &B, &A, &B); cy_pt_add(c, &A, &A, &A); n->add++; n->dbl++; }
    *r = s ? B : A;
}
static void cy_say_pt(const CyCurve *c, CyBuf *o, const char *label, const CyPt *P) {
    uint64_t x[CY_ECW], y[CY_ECW]; uint8_t b[133]; if (!cy_pt_affine(c, P, x, y)) { cy_str(o, label); cy_str(o, " the point at infinity\n"); return; }
    cy_str(o, label); cy_put(o, '\n'); cy_mp_wr(x, b, (size_t)c->fb); cy_say_hex(o, "  x = ", b, (size_t)c->fb); cy_mp_wr(y, b, (size_t)c->fb); cy_say_hex(o, "  y = ", b, (size_t)c->fb); const size_t n = cy_pt_enc(c, P, b, 1); cy_say_hex(o, "  compressed = ", b, n);
}
static double cy_now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e6 + (double)t.tv_nsec / 1e3; }
static const char CY_PTOPS[] = "operation must be info, add, double, negate, multiply or methods";
static const char *cy_point(const char *curve, const char *op, const char *sp, const char *sq, const char *sk, CyBuf *o) {
    int id = -1; for (int i = 0; i < CYC_N; i++) if (!strcmp(curve, CY_CURVES[i].name)) id = i;
    const int add = !strcmp(op, "add"), mul = !strcmp(op, "multiply"), meth = !strcmp(op, "methods"); const char *e; char ln[200];
    if (!add && !mul && !meth && strcmp(op, "info") && strcmp(op, "double") && strcmp(op, "negate")) return CY_PTOPS;
    if (add && !sq) return "input2 is missing (the second point)";
    if ((mul || meth) && !sk) return "scalar is missing";
    if (!strcmp(curve, "ed25519")) {
        CyEd P[2], R; uint8_t b[32]; const char *s[2] = { sp, sq }; if (meth) return "methods works on p256, p384, p521 and secp256k1";
        for (int i = 0; i < 1 + add; i++) { if (!s[i] || !strcmp(s[i], "G")) { P[i] = *cy_ed_base(); continue; } CyBuf h = {0}; const int ok = cy_hex_dec(&h, (const uint8_t *)s[i], strlen(s[i])) && h.n == 32 && cy_ed_dec(&P[i], h.p); cy_free(&h); if (!ok) return "not a point of ed25519 (32 bytes in hexadecimal, or G)"; }
        if (add) cy_ed_add(&R, &P[0], &P[1]); else if (!strcmp(op, "double")) cy_ed_add(&R, &P[0], &P[0]);
        else if (mul) { uint64_t k[4]; if ((e = cy_num(k, 4, sk))) return e; cy_ed_wr(k, b); cy_ed_mul(&R, &P[0], b); }
        else { R = P[0]; if (op[0] == 'n') { const CyFe z = {0}; cy_fe_sub(R.x, z, R.x); cy_fe_sub(R.t, z, R.t); } }
        CyFe zi, x, y, u, v; const CyFe one = {1}; cy_fe_inv(zi, R.z); cy_fe_mul(x, R.x, zi); cy_fe_mul(y, R.y, zi);
        cy_ed_enc(&R, b); cy_say_hex(o, "encoded (little-endian) = ", b, 32); const int pr = cy_ed_prime(&R);
        uint8_t w[32]; cy_fe_wr(x, b); for (int i = 0; i < 32; i++) w[i] = b[31 - i]; cy_say_hex(o, "  x = ", w, 32); cy_fe_wr(y, b); for (int i = 0; i < 32; i++) w[i] = b[31 - i]; cy_say_hex(o, "  y = ", w, 32);
        cy_fe_sub(v, one, y); cy_fe_inv(v, v); cy_fe_add(u, one, y); cy_fe_mul(u, u, v); cy_fe_wr(u, b); cy_say_hex(o, "same point on curve25519 (Montgomery form), u = (1+y)/(1-y), little-endian = ", b, 32);
        cy_str(o, pr ? "in the prime-order subgroup: yes\n" : "in the prime-order subgroup: no (identity, or it has a part of order 2, 4 or 8)\n"); return NULL;
    }
    if (id < 0) return "algorithm must be p256, p384, p521, secp256k1 or ed25519";
    const CyCurve *c = cy_curve(id); CyPt P[2], R; const char *s[2] = { sp, sq };
    for (int i = 0; i < 1 + add; i++) { if (!s[i] || !strcmp(s[i], "G")) { P[i] = c->g; continue; } CyBuf h = {0}; const int ok = cy_hex_dec(&h, (const uint8_t *)s[i], strlen(s[i])) && cy_pt_dec(c, &P[i], h.p, h.n); cy_free(&h); if (!ok) return "not a point of this curve (hexadecimal: 04 x y, or 02/03 x; or G)"; }
    uint64_t k[CY_ECW] = {0}, wide[16]; if (mul || meth) { if ((e = cy_num(wide, 16, sk))) return e; cy_mp_mod(k, wide, 16, c->q.m, c->n); }
    if (!strcmp(op, "info")) { snprintf(ln, sizeof ln, "%s: y^2 = x^3 + ax + b, %d-bit prime field, cofactor 1\n", c->d->name, c->d->bits); cy_str(o, ln); cy_say_num(o, "p = ", c->p.m, c->n); cy_say_num(o, "order n = ", c->q.m, c->n); cy_say_pt(c, o, "the point is on the curve:", &P[0]); return NULL; }
    if (meth) {      /* o mesmo resultado por cinco caminhos */
        static const char *const nm[5] = {"double-and-add, Jacobian (leaks the scalar)", "wNAF window 5, Jacobian (leaks; for public scalars)", "Montgomery ladder, complete projective (fixed steps)", "fixed window 4, complete projective (used by katana)", "affine double-and-add, one inversion per step (leaks)"}; uint8_t ref[133], b[133]; size_t rn = 0;
        for (int m = 0; m < 5; m++) {
            CyCnt n = {0, 0}; const double t0 = cy_now_us();
            if (m == 0) { cy_mul_da(c, &R, &P[0], k, &n); cy_jaff(c, &R, &R); } else if (m == 1) { cy_mul_wnaf(c, &R, &P[0], k, &n); cy_jaff(c, &R, &R); } else if (m == 2) cy_mul_ladder(c, &R, &P[0], k, &n);
            else if (m == 3) { cy_pt_mul(c, &R, &P[0], k); n.dbl = 64 * c->n; n.add = 16 * c->n + 15; }
            else { cy_pt_inf(c, &R); memset(R.z, 0, sizeof R.z); for (int i = cy_mp_bits(k, c->n) - 1; i >= 0; i--) { cy_jdbl(c, &R, &R, &n); cy_jaff(c, &R, &R); if (k[i / 64] >> (i % 64) & 1) { cy_jadd(c, &R, &R, &P[0], &n); cy_jaff(c, &R, &R); } } }
            const double us = cy_now_us() - t0; const size_t bn = cy_pt_enc(c, &R, b, 1); if (!m) { memcpy(ref, b, bn); rn = bn; }
            snprintf(ln, sizeof ln, "%-56s %4ld doublings %4ld additions %8.0f us  %s\n", nm[m], n.dbl, n.add, us, bn == rn && !memcmp(b, ref, bn) ? "same result" : "DIFFERENT RESULT"); cy_str(o, ln);
        }
    } else if (add) cy_pt_add(c, &R, &P[0], &P[1]); else if (mul) cy_pt_mul(c, &R, &P[0], k); else if (op[0] == 'd') cy_pt_add(c, &R, &P[0], &P[0]); else cy_pt_neg(c, &R, &P[0]);
    cy_say_pt(c, o, "result:", &R); return NULL;
}
#undef MU
#undef AD
#undef SU
