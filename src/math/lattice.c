/* ---------- math/lattice.c: reticulados e matrizes inteiras ----------
 * LLL exato (Gram-Schmidt em racionais, delta = 3/4 por padrao), vetor mais curto e vetor mais proximo por enumeracao
 * (Fincke-Pohst sobre a base LLL), forma normal de Hermite e de Smith (com a estrutura do grupo abeliano), relacao inteira entre
 * numeros reais e polinomio minimo numerico (LLL na base aumentada). */

typedef struct { int n, m; Xz *a; } XzM;      /* n linhas x m colunas */
#define XZM(M, i, j) ((M)->a[(size_t)(i) * (size_t)(M)->m + (size_t)(j)])
static XzM xzm_new(int n, int m) { XzM M; M.n = n; M.m = m; M.a = (Xz *)xm_alloc(sizeof(Xz) * (size_t)(n > 0 ? n : 1) * (size_t)(m > 0 ? m : 1)); return M; }
/* matriz do argumento: [[...], ...] com inteiros (texto ou numero) */
static XzM xzm_arg(const char *key) {
    XJ *j = xa(key);
    if (!j || j->t != XJ_ARR || !j->n || j->v[0]->t != XJ_ARR) xm_fail("%s must be a matrix of integers: [[1,2],[3,4]] (one inner list per row).", key);
    const int n = j->n, m = j->v[0]->n;
    if (n > 200 || m > 200) xm_fail("%s is larger than 200x200.", key);
    XzM M = xzm_new(n, m);
    for (int i = 0; i < n; i++) {
        if (j->v[i]->t != XJ_ARR || j->v[i]->n != m) xm_fail("row %d of %s has a different length.", i + 1, key);
        for (int k = 0; k < m; k++) { const char *t = xj_text(j->v[i]->v[k]); xz_arg(&XZM(&M, i, k), t ? t : "", key); }
    }
    return M;
}
static void xzm_put(const XzM *M) {
    xm_ps("[");
    for (int i = 0; i < M->n; i++) { xm_ps(i ? ",\n [" : "["); for (int k = 0; k < M->m; k++) { if (k) xm_ps(", "); xm_put_z(&XZM(M, i, k)); } xm_ps("]"); }
    xm_ps("]\n");
}
static void xzm_swap_rows(XzM *M, int i, int k) { for (int c = 0; c < M->m; c++) xz_swap(&XZM(M, i, c), &XZM(M, k, c)); }
/* linha i += f * linha k */
static void xzm_addrow(XzM *M, int i, int k, const Xz *f) { Xz t = {0}; for (int c = 0; c < M->m; c++) { xz_mul(&t, f, &XZM(M, k, c)); xz_add(&XZM(M, i, c), &XZM(M, i, c), &t); } xz_free(&t); }

/* ---- LLL exato ---- */
static void xl_dot(Xq *r, const Xq *a, const Xq *b, int m) { Xq t = {{0}, {0}}; xq_set_i(r, 0); for (int i = 0; i < m; i++) { xq_mul(&t, &a[i], &b[i]); xq_add(r, r, &t); } }
/* Gram-Schmidt: bs (n x m), mu (n x n), B[i] = |b*_i|^2 */
static void xl_gso(const XzM *M, Xq *bs, Xq *mu, Xq *B) {
    const int n = M->n, m = M->m; Xq t = {{0}, {0}}, d = {{0}, {0}};
    Xq *bq = (Xq *)xm_alloc(sizeof(Xq) * (size_t)m);
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < m; c++) { xq_set_z(&bq[c], &XZM(M, i, c)); xq_copy(&bs[i * m + c], &bq[c]); }
        for (int j = 0; j < i; j++) {
            if (xq_is0(&B[j])) { xq_set_i(&mu[i * n + j], 0); continue; }
            xl_dot(&d, bq, &bs[j * m], m); xq_div(&mu[i * n + j], &d, &B[j]);
            for (int c = 0; c < m; c++) { xq_mul(&t, &mu[i * n + j], &bs[j * m + c]); xq_sub(&bs[i * m + c], &bs[i * m + c], &t); }
        }
        xl_dot(&B[i], &bs[i * m], &bs[i * m], m);
        xm_tick();
    }
}
/* arredonda racional para o inteiro mais proximo */
static void xq_round(Xz *r, const Xq *q) { Xz t = {0}; xz_mul_i(&t, &q->n, 2); xz_add(&t, &t, &q->d); Xz d2 = {0}; xz_mul_i(&d2, &q->d, 2); xz_fdivmod(r, NULL, &t, &d2); xz_free(&t); xz_free(&d2); }
static int xl_lll(XzM *M, const Xq *delta) {
    const int n = M->n, m = M->m;
    Xq *bs = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n * m)), *mu = (Xq *)xm_alloc(sizeof(Xq) * (size_t)(n * n)), *B = (Xq *)xm_alloc(sizeof(Xq) * (size_t)n);
    xl_gso(M, bs, mu, B);
    int k = 1, swaps = 0; Xz r = {0}; Xq t = {{0}, {0}}, l = {{0}, {0}}, half = {{0}, {0}}; xq_set_frac(&half, 1, 2);
    xm_stage("LLL reduction", "Use a smaller lattice (fewer or shorter vectors).");
    while (k < n) {
        for (int j = k - 1; j >= 0; j--) {
            Xq am = {{0}, {0}}; xq_copy(&am, &mu[k * n + j]); if (xq_sgn(&am) < 0) xq_neg(&am, &am);
            if (xq_cmp(&am, &half) > 0) {
                xq_round(&r, &mu[k * n + j]); Xz nr = {0}; xz_neg(&nr, &r); xzm_addrow(M, k, j, &nr);
                Xq rq = {{0}, {0}}; xq_set_z(&rq, &r);
                for (int i = 0; i <= j; i++) { Xq mj = {{0}, {0}}; if (i == j) xq_set_i(&mj, 1); else xq_copy(&mj, &mu[j * n + i]); xq_mul(&t, &rq, &mj); xq_sub(&mu[k * n + i], &mu[k * n + i], &t); }
            }
        }
        /* Lovasz: B_k >= (delta - mu^2) B_{k-1} */
        xq_mul(&t, &mu[k * n + k - 1], &mu[k * n + k - 1]); xq_sub(&l, delta, &t); xq_mul(&l, &l, &B[k - 1]);
        if (xq_cmp(&B[k], &l) >= 0) k++;
        else { xzm_swap_rows(M, k, k - 1); swaps++; xl_gso(M, bs, mu, B); if (k > 1) k--; }
        xm_tick();
    }
    return swaps;
}
static Xq xl_delta(void) { Xq d = {{0}, {0}}; const char *t = xa_str("delta", NULL); if (t) { xq_arg(&d, t, "delta"); Xq q = {{0}, {0}}; xq_set_frac(&q, 1, 4); Xq one = xq_of(1); if (xq_cmp(&d, &q) <= 0 || xq_cmp(&d, &one) > 0) xm_fail("delta must be in (1/4, 1]."); } else xq_set_frac(&d, 3, 4); return d; }
static void xo_lll(void) {
    XzM M = xzm_arg("basis");
    Xq d = xl_delta();
    const int s = xl_lll(&M, &d);
    xm_ps("LLL-reduced basis (rows):\n"); xzm_put(&M);
    xm_p("(%d swaps; delta = %s)\n", s, xq_str(&d));
}
/* enumeracao: minimiza |sum x_i b_i - t|^2 (t NULL: vetor mais curto nao nulo). Base ja reduzida. */
static void xl_enum(const XzM *M, const double *t, long long *best, double *bestd) {
    const int n = M->n, m = M->m;
    /* GSO em double */
    double *b = (double *)xm_alloc(sizeof(double) * (size_t)(n * m)), *bs = (double *)xm_alloc(sizeof(double) * (size_t)(n * m)), *mu = (double *)xm_alloc(sizeof(double) * (size_t)(n * n)), *B = (double *)xm_alloc(sizeof(double) * (size_t)n);
    for (int i = 0; i < n; i++) for (int c = 0; c < m; c++) b[i * m + c] = xz_get_d(&XZM(M, i, c));
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < m; c++) bs[i * m + c] = b[i * m + c];
        for (int j = 0; j < i; j++) { double d = 0; for (int c = 0; c < m; c++) d += b[i * m + c] * bs[j * m + c]; mu[i * n + j] = B[j] > 0 ? d / B[j] : 0; for (int c = 0; c < m; c++) bs[i * m + c] -= mu[i * n + j] * bs[j * m + c]; }
        double s = 0; for (int c = 0; c < m; c++) s += bs[i * m + c] * bs[i * m + c]; B[i] = s;
        if (s <= 0) xm_fail("the basis vectors are linearly dependent; pass independent rows.");
    }
    /* coordenadas do alvo na base de GS: tau_i = <t, b*_i>/B_i, e residuo fora do espaco */
    double *tau = (double *)xm_alloc(sizeof(double) * (size_t)n), out = 0;
    if (t) {
        double *r = (double *)xm_alloc(sizeof(double) * (size_t)m); for (int c = 0; c < m; c++) r[c] = t[c];
        for (int i = 0; i < n; i++) { double d = 0; for (int c = 0; c < m; c++) d += t[c] * bs[i * m + c]; tau[i] = d / B[i]; for (int c = 0; c < m; c++) r[c] -= tau[i] * bs[i * m + c]; }
        for (int c = 0; c < m; c++) out += r[c] * r[c];
    }
    /* raio inicial: Babai (alvo) ou o menor vetor da base */
    double R2;
    long long *x = (long long *)xm_alloc(sizeof(long long) * (size_t)n);
    if (t) {
        double *c = (double *)xm_alloc(sizeof(double) * (size_t)n); memcpy(c, tau, sizeof(double) * (size_t)n);
        R2 = out;
        for (int i = n - 1; i >= 0; i--) { x[i] = llround(c[i]); const double d = c[i] - (double)x[i]; R2 += d * d * B[i]; for (int j = 0; j < i; j++) c[j] -= (double)x[i] * mu[i * n + j]; }
        memcpy(best, x, sizeof(long long) * (size_t)n);
    } else {
        int bi = 0; for (int i = 1; i < n; i++) if (B[i] < B[bi]) bi = i;
        R2 = 0; for (int c = 0; c < m; c++) R2 += b[bi * m + c] * b[bi * m + c];
        for (int i = 0; i < n; i++) best[i] = i == bi;
    }
    R2 *= 1.0000001;
    /* Fincke-Pohst / Schnorr-Euchner em profundidade: em cada nivel os inteiros saem em zigue-zague em volta do centro */
    double *ctr = (double *)xm_alloc(sizeof(double) * (size_t)n), *part = (double *)xm_alloc(sizeof(double) * (size_t)(n + 1));
    long long *cnt = (long long *)xm_alloc(sizeof(long long) * (size_t)n), *x0 = (long long *)xm_alloc(sizeof(long long) * (size_t)n);
    int *dir = (int *)xm_alloc(sizeof(int) * (size_t)n);
    int i = n - 1; part[n] = out;
#define XL_START(lv) do { x0[lv] = llround(ctr[lv]); x[lv] = x0[lv]; cnt[lv] = 0; dir[lv] = ctr[lv] >= (double)x0[lv] ? 1 : -1; } while (0)
    ctr[i] = t ? tau[i] : 0; XL_START(i);
    long long nodes = 0;
    xm_stage("lattice enumeration", "The dimension is too high for exact enumeration; LLL alone gives an approximation.");
    for (;;) {
        const double d = ctr[i] - (double)x[i], v = part[i + 1] + d * d * B[i];
        if (++nodes > 200000000LL) xm_fail("enumeration exceeded 2e8 nodes; the dimension is too high for an exact answer here.");
        if ((nodes & 1023) == 0) xm_tick();
        if (v < R2) {
            if (i > 0) {
                part[i] = v; i--;
                double cc = t ? tau[i] : 0; for (int k = i + 1; k < n; k++) cc -= (double)x[k] * mu[k * n + i];
                ctr[i] = cc; XL_START(i);
                continue;
            }
            int zero = 1; for (int k = 0; k < n; k++) if (x[k]) zero = 0;
            if (t || !zero) { R2 = v; memcpy(best, x, sizeof(long long) * (size_t)n); }
        } else {
            if (++i >= n) break;
        }
        /* proximo inteiro do nivel i */
        int upz = !t; for (int k = i + 1; k < n && upz; k++) if (x[k]) upz = 0;
        if (upz) x[i]++;      /* vetor curto com o resto zerado: so um sentido (v e -v tem a mesma norma) */
        else { cnt[i]++; const long long k = cnt[i]; x[i] = x0[i] + ((k & 1) ? dir[i] * ((k + 1) / 2) : -dir[i] * (k / 2)); }
    }
#undef XL_START
    double s = 0;
    for (int c = 0; c < m; c++) { double v = 0; for (int k = 0; k < n; k++) v += (double)best[k] * b[k * m + c]; if (t) v -= t[c]; s += v * v; }
    *bestd = s;
}
static void xo_svp(void) {
    XzM M = xzm_arg("basis");
    if (M.n > 60) xm_fail("exact shortest vector here is for dimension <= 60.");
    Xq d = xl_delta(); xl_lll(&M, &d);
    long long *x = (long long *)xm_alloc(sizeof(long long) * (size_t)M.n); double nd = 0;
    xl_enum(&M, NULL, x, &nd);
    xm_ps("shortest nonzero vector: [");
    Xz s = {0}, t = {0}, n2 = {0}, xi = {0};
    for (int c = 0; c < M.m; c++) { xz_zero(&s); for (int k = 0; k < M.n; k++) { xz_set_i64(&xi, x[k]); xz_mul(&t, &xi, &XZM(&M, k, c)); xz_add(&s, &s, &t); } if (c) xm_ps(", "); xm_put_z(&s); xz_mul(&t, &s, &s); xz_add(&n2, &n2, &t); }
    xm_ps("]\nsquared norm = "); xm_put_z(&n2); xm_p(" (norm %.10g)\n", sqrt(xz_get_d(&n2)));
}
static void xo_cvp(void) {
    XzM M = xzm_arg("basis");
    int nt = 0; double *t = xj_dvec(xa("target"), &nt);
    if (!t || nt != M.m) xm_fail("target must be a list of %d numbers (same length as the basis rows).", M.m);
    if (M.n > 60) xm_fail("exact closest vector here is for dimension <= 60.");
    Xq d = xl_delta(); xl_lll(&M, &d);
    long long *x = (long long *)xm_alloc(sizeof(long long) * (size_t)M.n); double nd = 0;
    xl_enum(&M, t, x, &nd);
    xm_ps("closest lattice vector: [");
    Xz s = {0}, tt = {0}, xi = {0};
    for (int c = 0; c < M.m; c++) { xz_zero(&s); for (int k = 0; k < M.n; k++) { xz_set_i64(&xi, x[k]); xz_mul(&tt, &xi, &XZM(&M, k, c)); xz_add(&s, &s, &tt); } if (c) xm_ps(", "); xm_put_z(&s); }
    xm_p("]\ndistance = %.10g\n", sqrt(nd));
}
/* ---- Hermite e Smith ---- */
static XzM xl_hnf(XzM A, XzM *U) {
    const int n = A.n, m = A.m;
    if (U) { *U = xzm_new(n, n); for (int i = 0; i < n; i++) xz_set_i64(&XZM(U, i, i), 1); }
    int r = 0; Xz g = {0}, s = {0}, t = {0}, u = {0}, v = {0}, q = {0}, tmp = {0};
    for (int c = 0; c < m && r < n; c++) {
        /* zera a coluna c abaixo de r com combinacoes de gcd */
        for (int i = r + 1; i < n; i++) {
            if (xz_is0(&XZM(&A, i, c))) continue;
            xz_egcd(&g, &s, &t, &XZM(&A, r, c), &XZM(&A, i, c));
            xz_div(&u, &XZM(&A, r, c), &g); xz_div(&v, &XZM(&A, i, c), &g);
            for (int k = 0; k < m; k++) {
                Xz a = xz_dup(&XZM(&A, r, k)), b = xz_dup(&XZM(&A, i, k));
                xz_mul(&tmp, &s, &a); xz_mul(&q, &t, &b); xz_add(&XZM(&A, r, k), &tmp, &q);
                xz_mul(&tmp, &u, &b); xz_mul(&q, &v, &a); xz_sub(&XZM(&A, i, k), &tmp, &q);
            }
            if (U) for (int k = 0; k < n; k++) {
                Xz a = xz_dup(&XZM(U, r, k)), b = xz_dup(&XZM(U, i, k));
                xz_mul(&tmp, &s, &a); xz_mul(&q, &t, &b); xz_add(&XZM(U, r, k), &tmp, &q);
                xz_mul(&tmp, &u, &b); xz_mul(&q, &v, &a); xz_sub(&XZM(U, i, k), &tmp, &q);
            }
            xm_tick();
        }
        if (xz_is0(&XZM(&A, r, c))) continue;
        if (xz_sgn(&XZM(&A, r, c)) < 0) { for (int k = 0; k < m; k++) xz_neg(&XZM(&A, r, k), &XZM(&A, r, k)); if (U) for (int k = 0; k < n; k++) xz_neg(&XZM(U, r, k), &XZM(U, r, k)); }
        /* reduz as linhas de cima: 0 <= a < pivo */
        for (int i = 0; i < r; i++) {
            xz_fdivmod(&q, NULL, &XZM(&A, i, c), &XZM(&A, r, c));
            if (xz_is0(&q)) continue;
            xz_neg(&q, &q); xzm_addrow(&A, i, r, &q); if (U) xzm_addrow(U, i, r, &q);
        }
        r++;
    }
    return A;
}
static void xo_hnf(void) {
    XzM A = xzm_arg("matrix");
    XzM H = xl_hnf(A, NULL);
    int rank = 0; for (int i = 0; i < H.n; i++) { int nz = 0; for (int c = 0; c < H.m; c++) if (!xz_is0(&XZM(&H, i, c))) nz = 1; rank += nz; }
    xm_ps("Hermite normal form (row style, H = U A with U unimodular):\n"); xzm_put(&H);
    xm_p("rank = %d\n", rank);
}
/* Smith: so os invariantes (diagonal) */
static int xl_snf(XzM A, Xz *d) {
    const int n = A.n, m = A.m; int t = 0;
    Xz q = {0}, g = {0}, s = {0}, u = {0}, v = {0}, w = {0}, tmp = {0}, tmp2 = {0};
    xm_stage("Smith normal form", NULL);
    for (t = 0; t < n && t < m; t++) {
        /* pivo: menor valor absoluto nao nulo no bloco */
        for (;;) {
            int pi = -1, pj = -1;
            for (int i = t; i < n; i++) for (int j = t; j < m; j++) if (!xz_is0(&XZM(&A, i, j)) && (pi < 0 || xz_cmpabs(&XZM(&A, i, j), &XZM(&A, pi, pj)) < 0)) { pi = i; pj = j; }
            if (pi < 0) goto done;
            xzm_swap_rows(&A, t, pi); for (int i = 0; i < n; i++) xz_swap(&XZM(&A, i, t), &XZM(&A, i, pj));
            int clean = 1;
            for (int i = t + 1; i < n; i++) { if (xz_is0(&XZM(&A, i, t))) continue; xz_tdivmod(&q, NULL, &XZM(&A, i, t), &XZM(&A, t, t)); xz_neg(&q, &q); xzm_addrow(&A, i, t, &q); if (!xz_is0(&XZM(&A, i, t))) clean = 0; }
            for (int j = t + 1; j < m; j++) {
                if (xz_is0(&XZM(&A, t, j))) continue;
                xz_tdivmod(&q, NULL, &XZM(&A, t, j), &XZM(&A, t, t));
                for (int i = 0; i < n; i++) { xz_mul(&tmp, &q, &XZM(&A, i, t)); xz_sub(&XZM(&A, i, j), &XZM(&A, i, j), &tmp); }
                if (!xz_is0(&XZM(&A, t, j))) clean = 0;
            }
            if (!clean) continue;
            /* divisibilidade: se algum elemento do resto nao e multiplo do pivo, soma a linha dele na linha t */
            int bad = -1;
            for (int i = t + 1; i < n && bad < 0; i++) for (int j = t + 1; j < m; j++) if (!xz_divisible(&XZM(&A, i, j), &XZM(&A, t, t))) { bad = i; break; }
            if (bad < 0) break;
            Xz one = xz_of(1); xzm_addrow(&A, t, bad, &one);
            xm_tick();
        }
        xz_abs(&d[t], &XZM(&A, t, t));
    }
done:
    (void)g; (void)s; (void)u; (void)v; (void)w; (void)tmp2;
    return t;
}
static void xo_snf(void) {
    XzM A = xzm_arg("matrix");
    const int k = A.n < A.m ? A.n : A.m;
    Xz *d = (Xz *)xm_alloc(sizeof(Xz) * (size_t)k);
    const int r = xl_snf(A, d);
    xm_ps("Smith normal form diagonal: [");
    for (int i = 0; i < k; i++) { if (i) xm_ps(", "); if (i < r) xm_put_z(&d[i]); else xm_ps("0"); }
    xm_p("]\nrank = %d\n", r);
    /* grupo abeliano Z^m / (linhas): Z/d_i para d_i > 1, e Z^(m - r) */
    xm_ps("abelian group Z^m / row span = ");
    int any = 0;
    for (int i = 0; i < r; i++) if (!xz_is1(&d[i])) { if (any) xm_ps(" x "); xm_ps("Z/"); xm_put_z(&d[i]); any = 1; }
    if (A.m - r > 0) { if (any) xm_ps(" x "); xm_p("Z^%d", A.m - r); any = 1; }
    xm_ps(any ? "\n" : "0 (trivial)\n");
}
/* ---- relacao inteira e polinomio minimo ---- */
static int xl_relation(const double *x, int n, int digits, long long *rel) {
    XzM M = xzm_new(n, n + 1);
    const double C = pow(10.0, digits);
    for (int i = 0; i < n; i++) { xz_set_i64(&XZM(&M, i, i), 1); Xz v = {0}; const double s = x[i] * C; if (fabs(s) > 9e18) xm_fail("a value is too large for the requested precision; lower digits."); xz_set_i64(&v, llround(s)); xz_copy(&XZM(&M, i, n), &v); }
    Xq d = {{0}, {0}}; xq_set_frac(&d, 99, 100); xl_lll(&M, &d);
    /* primeira linha: coeficientes; confere o residuo */
    for (int i = 0; i < n; i++) { if (!xz_fits64(&XZM(&M, 0, i))) return 0; rel[i] = xz_get_i64(&XZM(&M, 0, i)); }
    long double s = 0, mag = 0; for (int i = 0; i < n; i++) { s += (long double)rel[i] * x[i]; mag += fabsl((long double)rel[i] * x[i]); }
    /* relacao de verdade fica no nivel do arredondamento do double; aproximacao falsa de LLL fica bem acima */
    return fabsl(s) <= 1e-14L * mag;
}
/* relacao estavel: a mesma (a menos de sinal) em duas precisoes; relacao falsa de LLL muda com a escala */
static int xl_relation2(const double *x, int n, int digits, long long *rel) {
    long long *r2 = (long long *)xm_alloc(sizeof(long long) * (size_t)n);
    if (!xl_relation(x, n, digits, rel) || !xl_relation(x, n, digits - 2, r2)) return 0;
    int same = 1, opp = 1; for (int i = 0; i < n; i++) { if (rel[i] != r2[i]) same = 0; if (rel[i] != -r2[i]) opp = 0; }
    return same || opp;
}
static void xo_integer_relation(void) {
    XJ *j = xa("values");
    if (!j || j->t != XJ_ARR || j->n < 2) xm_fail("values must be a list of at least 2 numbers or expressions, like [\"pi\", \"atan(1/5)\", \"atan(1/239)\"].");
    const int n = j->n; double *x = (double *)xm_alloc(sizeof(double) * (size_t)n);
    for (int i = 0; i < n; i++) { const char *t = xj_text(j->v[i]); if (!t) xm_fail("values[%d] is not a number or expression.", i); x[i] = xe_eval(xe_parse(t, "a value"), NULL, 0); if (!xm_finite(x[i])) xm_fail("values[%d] = %s does not evaluate to a real number.", i, t); }
    const int digits = (int)xa_int("digits", 12);
    long long *rel = (long long *)xm_alloc(sizeof(long long) * (size_t)n);
    if (!xl_relation2(x, n, digits, rel)) { xm_p("no integer relation with small coefficients found at %d digits (values are double precision, about 15 digits)\n", digits); return; }
    xm_ps("relation: ");
    int first = 1;
    for (int i = 0; i < n; i++) { if (!rel[i]) continue; xm_p("%s%lld*(%s)", first ? "" : (rel[i] < 0 ? " - " : " + "), first ? rel[i] : llabs(rel[i]), xj_text(j->v[i])); first = 0; }
    xm_ps(" = 0 (numerically, residual below 1e-14 of the terms; found by LLL, not a proof)\n");
}
static void xo_minpoly(void) {
    const char *t = xa_main((const char *const[]){"expr", "value", "x", NULL});
    if (!t) xm_fail("missing expr: the algebraic number, like \"sqrt(2)+sqrt(3)\".");
    const double a = xe_eval(xe_parse(t, "expr"), NULL, 0);
    if (!xm_finite(a)) xm_fail("expr does not evaluate to a real number.");
    const int maxd = (int)xa_int("max_degree", 8);
    if (maxd < 1 || maxd > 16) xm_fail("max_degree must be 1..16.");
    for (int d = 1; d <= maxd; d++) {
        double *x = (double *)xm_alloc(sizeof(double) * (size_t)(d + 1)); long long *rel = (long long *)xm_alloc(sizeof(long long) * (size_t)(d + 1));
        for (int i = 0; i <= d; i++) x[i] = pow(a, i);
        if (!xl_relation2(x, d + 1, 14, rel) || !rel[d]) continue;
        XqP p = xqp_new(d); for (int i = 0; i <= d; i++) xq_set_i(&p.c[i], rel[i]);
        if (rel[d] < 0) for (int i = 0; i <= d; i++) xq_neg(&p.c[i], &p.c[i]);
        xqp_trim(&p);
        Xq ct = {{0}, {0}}; XzFac fac[16]; const int nf = xqp_factor(&p, &ct, fac, 16);
        if (nf != 1 || fac[0].e != 1) continue;
        char *s = xzp_str(&fac[0].f, "x");
        xm_p("minimal polynomial (numeric, degree %d): %s\n(found by LLL from double precision; it is irreducible over Q, but the match is numeric, not a proof)\n", d, s);
        return;
    }
    xm_p("no polynomial of degree <= %d with small integer coefficients found (the number may be transcendental, of higher degree, or need more than double precision)\n", maxd);
}

#define XM_OPS_LAT \
    {"lll", "lattices", "basis [[...]], delta? (default 3/4)", "exact LLL reduction", xo_lll}, \
    {"svp", "lattices", "basis", "shortest nonzero vector (LLL + Fincke-Pohst enumeration, dim <= 60)", xo_svp}, \
    {"cvp", "lattices", "basis, target [numbers]", "closest lattice vector (Babai + enumeration)", xo_cvp}, \
    {"hnf", "lattices", "matrix [[...]]", "Hermite normal form and rank", xo_hnf}, \
    {"snf", "lattices", "matrix", "Smith normal form invariants and the abelian group Z^m / rows", xo_snf}, \
    {"integer_relation", "lattices", "values [numbers or expressions], digits?", "small integer relation (LLL, double precision)", xo_integer_relation}, \
    {"minpoly", "lattices", "expr (real algebraic number), max_degree?", "minimal polynomial found numerically (LLL), checked irreducible", xo_minpoly},
#define XM_TESTS_LAT \
    {"{\"op\":\"lll\",\"basis\":[[1,1,1],[-1,0,2],[3,5,6]]}", "[[0, 1, 0],\n [1, 0, 1],\n [-1, 0, 2]]"}, \
    {"{\"op\":\"svp\",\"basis\":[[66586820,65354729],[6513996,6393464]]}", "squared norm = 6200401"}, \
    {"{\"op\":\"cvp\",\"basis\":[[2,0,0],[1,3,0],[1,1,5]],\"target\":[3.2,4.9,7.4]}", "closest lattice vector: [3, 5, 10]"}, \
    {"{\"op\":\"hnf\",\"matrix\":[[2,3,6,2],[5,6,1,6],[8,3,1,1]]}", "[[1, 0, 50, -11],\n [0, 3, 28, -2],\n [0, 0, 61, -13]]"}, \
    {"{\"op\":\"snf\",\"matrix\":[[2,4,4],[-6,6,12],[10,-4,-16]]}", "[2, 6, 12]"}, \
    {"{\"op\":\"snf\",\"matrix\":[[2,0],[0,3]]}", "Z/6"}, \
    {"{\"op\":\"minpoly\",\"expr\":\"sqrt(2)+sqrt(3)\"}", "x^4 - 10*x^2 + 1"}, \
    {"{\"op\":\"minpoly\",\"expr\":\"(1+sqrt(5))/2\"}", "x^2 - x - 1"}, \
    {"{\"op\":\"minpoly\",\"expr\":\"cos(2*pi/7)\"}", "8*x^3 + 4*x^2 - 4*x - 1"}, \
    {"{\"op\":\"integer_relation\",\"values\":[\"pi/4\",\"atan(1/5)\",\"atan(1/239)\"]}", "1*(pi/4) - 4*(atan(1/5)) + 1*(atan(1/239)) = 0"},
