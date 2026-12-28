/* ---------- compute: algebra linear ----------
 * Eliminacao (det, inv, solve, rank, rref, lu) com os valores do proprio kv_*: exata quando a entrada e exata. O que e
 * numerico por natureza (qr, svd, autovalores, minimos quadrados) roda em double. Matriz: lista de linhas. */
static void kl_dim(const KcV *a, int *m, int *n) {
    if (!kl_ismat(a)) kc_fail("a matrix is needed: a list of rows, e.g. [[1, 2], [3, 4]]. Next: pass it in that form");
    *m = a->l.n; *n = a->l.v[0]->l.n;
    for (int i = 0; i < *m; i++) if (a->l.v[i]->t != KT_LIST || a->l.v[i]->l.n != *n) kc_fail("row %d of the matrix has a different size. Next: give every row %d numbers", i, *n);
}
static int kl_sq(const KcV *a) { int m, n; kl_dim(a, &m, &n); if (m != n) kc_fail("a square matrix is needed and this one is %dx%d. Next: check the rows", m, n); return n; }
#define KM(a, i, j) ((a)->l.v[i]->l.v[j])
static KcV *kl_new(int m, int n) { KcV *r = kv_list(m); for (int i = 0; i < m; i++) { r->l.v[i] = kv_list(n); for (int j = 0; j < n; j++) KM(r, i, j) = kv_i(0); } return r; }
static KcV *kl_eye(int n) { KcV *r = kl_new(n, n); for (int i = 0; i < n; i++) KM(r, i, i) = kv_i(1); return r; }
static KcV *kl_copy(const KcV *a) { KcV *r = kv_list(a->l.n); for (int i = 0; i < a->l.n; i++) { r->l.v[i] = kv_list(a->l.v[i]->l.n); memcpy(r->l.v[i]->l.v, a->l.v[i]->l.v, (size_t)a->l.v[i]->l.n * sizeof(KcV *)); } return r; }
static KcV *kl_t(const KcV *a) { int m, n; kl_dim(a, &m, &n); KcV *r = kl_new(n, m); for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) KM(r, j, i) = KM(a, i, j); return r; }
static KcV *kl_dot(const KcV *a, const KcV *b) {
    if (a->t != KT_LIST || b->t != KT_LIST || a->l.n != b->l.n) kc_fail("dot needs two lists of the same size. Next: check the lists");
    KcV *s = kv_i(0); for (int i = 0; i < a->l.n; i++) s = kv_add(s, kv_mul(a->l.v[i], b->l.v[i]));
    return s;
}
static double kv_absd(const KcV *v) { if (v->t == KT_CPX) return hypot(v->c.re, v->c.im); if (v->t == KT_BIG) { const long m = kf_mag(v->f); return m < -900 ? 1e-290 : fabs(kf_dbl(v->f)); } if (kv_exact(v)) return v->q.n->n ? fmax(fabs(kv_x(v)), 1e-300) : 0; return fabs(kv_x(v)); }
static int kl_all(const KcV *a, int (*f)(const KcV *)) { if (a->t != KT_LIST) return f(a); for (int i = 0; i < a->l.n; i++) if (a->l.v[i]->t == KT_LIST ? !kl_all(a->l.v[i], f) : !f(a->l.v[i])) return 0; return 1; }
static double *kl_get(const KcV *a, int *m, int *n) { kl_dim(a, m, n); double *r = kc_dbl((size_t)*m * (size_t)*n + 1); for (int i = 0; i < *m; i++) for (int j = 0; j < *n; j++) r[i * *n + j] = kv_x(KM(a, i, j)); return r; }
static KcV *kl_put(const double *a, int m, int n) { KcV *r = kl_new(m, n); for (int i = 0; i < m; i++) for (int j = 0; j < n; j++) KM(r, i, j) = kv_d(a[i * n + j]); return r; }
static double *kv_vec(const KcV *a, int *n) { if (a->t != KT_LIST) kc_fail("a list of numbers is needed, e.g. [1, 2, 3], not %s. Next: pass a list", kv_tn[a->t]); *n = a->l.n; double *r = kc_dbl((size_t)*n + 1); for (int i = 0; i < *n; i++) r[i] = kv_x(a->l.v[i]); return r; }
static KcV *kv_fromv(const double *x, int n) { KcV *r = kv_list(n); for (int i = 0; i < n; i++) r->l.v[i] = kv_d(x[i]); return r; }
static KcV *kl_matmul(KcV *a, KcV *b) {
    const int va = !kl_ismat(a), vb = !kl_ismat(b); int m, n, p, q;
    if (va) { KcV *r = kv_list(1); r->l.v[0] = a; a = r; }
    if (vb) { KcV *r = kv_list(b->l.n); for (int i = 0; i < b->l.n; i++) { r->l.v[i] = kv_list(1); r->l.v[i]->l.v[0] = b->l.v[i]; } b = r; }
    kl_dim(a, &m, &n); kl_dim(b, &p, &q);
    if (n != p) kc_fail("cannot multiply a %dx%d matrix by a %dx%d one. Next: the columns of the first must equal the rows of the second (transpose(A) swaps them)", m, n, p, q);
    int dbl = 0; for (int i = 0; i < m && !dbl; i++) for (int j = 0; j < n && !dbl; j++) if (KM(a, i, j)->t == KT_DBL) dbl = 1;
    KcV *r;
    if (dbl && kl_all(a, kv_real) && kl_all(b, kv_real)) {
        double *x = kl_get(a, &m, &n), *y = kl_get(b, &p, &q), *z = kc_dbl((size_t)m * (size_t)q);
        for (int i = 0; i < m; i++) { for (int k = 0; k < n; k++) for (int j = 0; j < q; j++) z[i * q + j] += x[i * n + k] * y[k * q + j]; kc_tickn((unsigned)(n * q)); }
        r = kl_put(z, m, q);
    } else {
        r = kl_new(m, q);
        for (int i = 0; i < m; i++) for (int j = 0; j < q; j++) { KcV *s = kv_i(0); for (int k = 0; k < n; k++) s = kv_add(s, kv_mul(KM(a, i, k), KM(b, k, j))); KM(r, i, j) = s; }
    }
    if (vb) { KcV *w = kv_list(m); for (int i = 0; i < m; i++) w->l.v[i] = KM(r, i, 0); return va ? w->l.v[0] : w; }
    return va ? r->l.v[0] : r;
}
/* escalona no lugar ate a coluna nc; devolve o posto. full: zera acima tambem e poe 1 no pivo. det (opcional): sinal * produto dos pivos */
static int kl_elim(KcV *a, int m, int n, int nc, int full, KcV **det, int *piv) {
    int r = 0; KcV *d = kv_i(1); const int ex = kl_all(a, kv_exact); double big = 0;
    if (!ex) for (int i = 0; i < m; i++) for (int j = 0; j < nc; j++) { const double z = kv_absd(KM(a, i, j)); if (z > big) big = z; }
    const double eps = kc.digits ? pow(10, -(double)(kc.digits < 280 ? kc.digits : 280)) : 1e-13;
    for (int c = 0; c < nc && r < m; c++) {
        int p = -1; double b = 0;
        for (int i = r; i < m; i++) { if (ex) { if (!kv_is0(KM(a, i, c))) { const double z = -(double)(kb_bits(KM(a, i, c)->q.n) + kb_bits(KM(a, i, c)->q.d)); if (p < 0 || z > b) { p = i; b = z; } } } else { const double z = kv_absd(KM(a, i, c)); if (z > b) { b = z; p = i; } } }
        if (p < 0 || (!ex && b <= big * eps)) { if (!ex) for (int i = r; i < m; i++) KM(a, i, c) = kv_i(0); d = kv_i(0); continue; }
        if (p != r) { KcV *t = a->l.v[p]; a->l.v[p] = a->l.v[r]; a->l.v[r] = t; d = kv_neg(d); }
        KcV *pv = KM(a, r, c); d = kv_mul(d, pv); if (piv) piv[r] = c;
        if (full) for (int j = c; j < n; j++) KM(a, r, j) = kv_div(KM(a, r, j), pv);
        for (int i = full ? 0 : r + 1; i < m; i++) {
            if (i == r || kv_is0(KM(a, i, c))) continue;
            KcV *k = full ? KM(a, i, c) : kv_div(KM(a, i, c), pv);
            for (int j = c + 1; j < n; j++) KM(a, i, j) = kv_sub(KM(a, i, j), kv_mul(k, KM(a, r, j)));
            KM(a, i, c) = kv_i(0);
        }
        r++;
    }
    if (det) *det = r < m ? kv_i(0) : d;
    return r;
}
static KcV *kl_det(const KcV *a) { const int n = kl_sq(a); KcV *d; kl_elim(kl_copy(a), n, n, n, 0, &d, NULL); return d; }
static KcV *kl_solve(const KcV *a, const KcV *b) {      /* A x = b (b vetor ou matriz); unica solucao, ou o motivo */
    int m, n; kl_dim(a, &m, &n); const int vec = !kl_ismat(b); if (b->t != KT_LIST || b->l.n != m) kc_fail("the right side must have %d values, one per row. Next: check b", m);
    const int k = vec ? 1 : b->l.v[0]->l.n; KcV *w = kl_new(m, n + k);
    for (int i = 0; i < m; i++) { for (int j = 0; j < n; j++) KM(w, i, j) = KM(a, i, j); for (int j = 0; j < k; j++) { if (!vec && b->l.v[i]->l.n != k) kc_fail("the rows of b have different sizes. Next: check b"); KM(w, i, n + j) = vec ? b->l.v[i] : KM(b, i, j); } }
    int *pv = (int *)kc_zero((size_t)(m + 1) * sizeof *pv); const int r = kl_elim(w, m, n + k, n, 1, NULL, pv);
    for (int i = r; i < m; i++) for (int j = 0; j < k; j++) if (kv_absd(KM(w, i, n + j)) > (kv_exact(KM(w, i, n + j)) ? 0 : 1e-9)) kc_fail("the system has no solution (the equations contradict each other). Next: check the equations, or use lstsq(A, b) for the least-squares solution");
    if (r < n) kc_fail("the system has infinitely many solutions (rank %d, %d unknowns). Next: use rref of the augmented matrix or nullspace(A) to describe them, or add an equation", r, n);
    KcV *x = kl_new(n, k); for (int i = 0; i < n; i++) for (int j = 0; j < k; j++) KM(x, i, j) = KM(w, i, n + j);
    if (!vec) return x;
    KcV *o = kv_list(n); for (int i = 0; i < n; i++) o->l.v[i] = KM(x, i, 0);
    return o;
}
static KcV *kl_inv(const KcV *a) {
    const int n = kl_sq(a); KcV *w = kl_new(n, 2 * n);
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { KM(w, i, j) = KM(a, i, j); KM(w, i, n + j) = kv_i(i == j); }
    if (kl_elim(w, n, 2 * n, n, 1, NULL, NULL) < n) kc_fail("the matrix is singular (determinant 0) and has no inverse. Next: use pinv(A), or lstsq(A, b) for a system");
    KcV *r = kl_new(n, n); for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) KM(r, i, j) = KM(w, i, n + j);
    return r;
}
static KcV *kl_nullspace(const KcV *a) {
    int m, n; kl_dim(a, &m, &n); KcV *w = kl_copy(a); int *pv = (int *)kc_zero((size_t)(m + 1) * sizeof *pv); const int r = kl_elim(w, m, n, n, 1, NULL, pv); KcV *o = kv_list(n - r);
    for (int c = 0, k = 0, q = 0; c < n; c++) { if (q < r && pv[q] == c) { q++; continue; } KcV *v = kv_list(n); for (int i = 0; i < n; i++) v->l.v[i] = kv_i(i == c); for (int i = 0; i < r; i++) v->l.v[pv[i]] = kv_neg(KM(w, i, c)); o->l.v[k++] = v; }
    return o;
}
static KcV *kl_lu(const KcV *a) {      /* P A = L U; o pivo e o de maior modulo */
    const int n = kl_sq(a); KcV *u = kl_copy(a), *l = kl_eye(n), *p = kl_eye(n);
    for (int c = 0; c < n; c++) {
        int b = c; for (int i = c + 1; i < n; i++) if (kv_absd(KM(u, i, c)) > kv_absd(KM(u, b, c))) b = i;
        if (kv_is0(KM(u, b, c))) continue;
        if (b != c) { KcV *t = u->l.v[b]; u->l.v[b] = u->l.v[c]; u->l.v[c] = t; t = p->l.v[b]; p->l.v[b] = p->l.v[c]; p->l.v[c] = t; for (int j = 0; j < c; j++) { t = KM(l, b, j); KM(l, b, j) = KM(l, c, j); KM(l, c, j) = t; } }
        for (int i = c + 1; i < n; i++) { KcV *k = kv_div(KM(u, i, c), KM(u, c, c)); KM(l, i, c) = k; KM(u, i, c) = kv_i(0); for (int j = c + 1; j < n; j++) KM(u, i, j) = kv_sub(KM(u, i, j), kv_mul(k, KM(u, c, j))); }
    }
    static const char *const nm[] = {"P", "L", "U"}; return KV_REC(nm, p, l, u);
}
static KcP kl_charpoly(const KcV *a) {      /* Faddeev-LeVerrier: exato em racionais */
    const int n = kl_sq(a); if (!kl_all(a, kv_exact)) kc_fail("charpoly needs integers or fractions. Next: use eigvals(A) for decimal matrices");
    KcP p = kp_new(n + 1); p.c[n] = kv_i(1); KcV *m = kl_new(n, n);
    for (int k = 1; k <= n; k++) { for (int i = 0; i < n; i++) KM(m, i, i) = kv_add(KM(m, i, i), p.c[n - k + 1]); m = kl_matmul((KcV *)a, m); KcV *t = kv_i(0); for (int i = 0; i < n; i++) t = kv_add(t, KM(m, i, i)); p.c[n - k] = kv_div(t, kv_i(-k)); }
    return p;
}
/* ---- numerico ---- */
static void kd_qr(double *a, int m, int n, double *q) {      /* Householder: a vira R, q (m x m) recebe Q */
    for (int i = 0; i < m * m; i++) q[i] = 0;
    for (int i = 0; i < m; i++) q[i * m + i] = 1;
    double *v = kc_dbl((size_t)m);
    for (int k = 0; k < n && k < m - 1; k++) {
        double s = 0; for (int i = k; i < m; i++) s = hypot(s, a[i * n + k]);
        if (s == 0) continue;
        if (a[k * n + k] > 0) s = -s;
        double h = 0; for (int i = k; i < m; i++) { v[i] = a[i * n + k] - (i == k ? s : 0); h += v[i] * v[i]; }
        if (h == 0) continue;
        for (int j = k; j < n; j++) { double t = 0; for (int i = k; i < m; i++) t += v[i] * a[i * n + j]; t *= 2 / h; for (int i = k; i < m; i++) a[i * n + j] -= t * v[i]; }
        for (int j = 0; j < m; j++) { double t = 0; for (int i = k; i < m; i++) t += q[j * m + i] * v[i]; t *= 2 / h; for (int i = k; i < m; i++) q[j * m + i] -= t * v[i]; }
        for (int i = k + 1; i < m; i++) a[i * n + k] = 0;
        kc_tickn((unsigned)(m * (n + m)));
    }
}
/* SVD por Jacobi de um lado, m >= n: a (m x n) vira U*S, v (n x n); s em ordem decrescente */
static void kd_svd(double *a, int m, int n, double *s, double *v) {
    for (int i = 0; i < n * n; i++) v[i] = 0;
    for (int i = 0; i < n; i++) v[i * n + i] = 1;
    for (int sw = 0; sw < 60; sw++) {
        int rot = 0;
        for (int p = 0; p < n - 1; p++) for (int q = p + 1; q < n; q++) {
            double x = 0, y = 0, z = 0; for (int i = 0; i < m; i++) { const double g = a[i * n + p], h = a[i * n + q]; x += g * g; y += h * h; z += g * h; }
            if (z == 0 || fabs(z) <= 1e-16 * sqrt(x) * sqrt(y)) continue;
            rot = 1; const double t0 = (y - x) / (2 * z), t = (t0 >= 0 ? 1 : -1) / (fabs(t0) + sqrt(1 + t0 * t0)), c = 1 / sqrt(1 + t * t), sn = c * t;
            for (int i = 0; i < m; i++) { const double g = a[i * n + p], h = a[i * n + q]; a[i * n + p] = c * g - sn * h; a[i * n + q] = sn * g + c * h; }
            for (int i = 0; i < n; i++) { const double g = v[i * n + p], h = v[i * n + q]; v[i * n + p] = c * g - sn * h; v[i * n + q] = sn * g + c * h; }
            kc_tickn((unsigned)(m + n) * 2);
        }
        if (!rot) break;
    }
    for (int j = 0; j < n; j++) { s[j] = 0; for (int i = 0; i < m; i++) s[j] = hypot(s[j], a[i * n + j]); }
    for (int j = 0; j < n; j++) { int b = j; for (int k = j + 1; k < n; k++) if (s[k] > s[b]) b = k; if (b != j) { double t = s[j]; s[j] = s[b]; s[b] = t; for (int i = 0; i < m; i++) { t = a[i * n + j]; a[i * n + j] = a[i * n + b]; a[i * n + b] = t; } for (int i = 0; i < n; i++) { t = v[i * n + j]; v[i * n + j] = v[i * n + b]; v[i * n + b] = t; } } }
}
/* U fino (m x k), S, V (n x k), k = min(m, n) */
static int kl_svd(const KcV *A, int *m, int *n, double **U, double **S, double **V) {
    double *a = kl_get(A, m, n); const int tr = *m < *n, M = tr ? *n : *m, N = tr ? *m : *n; double *w = kc_dbl((size_t)M * (size_t)N + 1);
    for (int i = 0; i < *m; i++) for (int j = 0; j < *n; j++) { if (tr) w[j * N + i] = a[i * *n + j]; else w[i * N + j] = a[i * *n + j]; }
    double *s = kc_dbl((size_t)N + 1), *v = kc_dbl((size_t)N * (size_t)N + 1); kd_svd(w, M, N, s, v);
    for (int j = 0; j < N; j++) if (s[j] > s[0] * 1e-300) for (int i = 0; i < M; i++) w[i * N + j] /= s[j];
    *S = s; *U = tr ? v : w; *V = tr ? w : v; return N;
}
static KcV *kl_pinv(const KcV *a) {
    int m, n; double *u, *s, *v; const int k = kl_svd(a, &m, &n, &u, &s, &v); double *r = kc_dbl((size_t)m * (size_t)n + 1); const double tol = s[0] * 2.3e-16 * (m > n ? m : n);
    for (int t = 0; t < k; t++) if (s[t] > tol) for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) r[i * m + j] += v[i * k + t] * u[j * k + t] / s[t];
    return kl_put(r, n, m);
}
static KcV *kl_lstsq(const KcV *a, const KcV *b) {
    int m, n; kl_dim(a, &m, &n); if (b->t != KT_LIST || b->l.n != m) kc_fail("lstsq needs one value of b for each of the %d rows of A. Next: check the sizes", m);
    if (kl_all(a, kv_exact) && kl_all(b, kv_exact)) { KcV *t = kl_t(a), *g = kl_matmul(t, (KcV *)a); if (!kv_is0(kl_det(g))) return kl_solve(g, kl_matmul(t, (KcV *)b)); }
    return kl_matmul(kl_pinv(a), (KcV *)b);
}
static int kd_sym(const double *a, int n) { double b = 0, d = 0; for (int i = 0; i < n * n; i++) b = fmax(b, fabs(a[i])); for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) d = fmax(d, fabs(a[i * n + j] - a[j * n + i])); return d <= b * 1e-15; }
static void kd_jacobi(double *a, int n, double *v) {      /* simetrica: a vira diagonal, v as colunas */
    for (int i = 0; i < n * n; i++) v[i] = 0;
    for (int i = 0; i < n; i++) v[i * n + i] = 1;
    for (int sw = 0; sw < 60; sw++) {
        double off = 0, dg = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { if (i == j) dg += a[i * n + i] * a[i * n + i]; else off += a[i * n + j] * a[i * n + j]; }
        if (off <= 1e-34 * dg || off == 0) break;
        for (int p = 0; p < n - 1; p++) for (int q = p + 1; q < n; q++) {
            const double z = a[p * n + q]; if (z == 0) continue;
            const double t0 = (a[q * n + q] - a[p * n + p]) / (2 * z), t = (t0 >= 0 ? 1 : -1) / (fabs(t0) + sqrt(1 + t0 * t0)), c = 1 / sqrt(1 + t * t), s = c * t;
            for (int i = 0; i < n; i++) { const double g = a[i * n + p], h = a[i * n + q]; a[i * n + p] = c * g - s * h; a[i * n + q] = s * g + c * h; }
            for (int i = 0; i < n; i++) { const double g = a[p * n + i], h = a[q * n + i]; a[p * n + i] = c * g - s * h; a[q * n + i] = s * g + c * h; }
            for (int i = 0; i < n; i++) { const double g = v[i * n + p], h = v[i * n + q]; v[i * n + p] = c * g - s * h; v[i * n + q] = s * g + c * h; }
            a[p * n + q] = a[q * n + p] = 0; kc_tickn((unsigned)n * 6);
        }
    }
}
/* autovalores de uma matriz geral: Hessenberg por reflexoes e QR complexo com deslocamento */
#include "engine/wincomplex.h"   /* <complex.h>, e no Windows a ponte para o double _Complex */
#undef I
#undef complex
typedef double _Complex KcC;
static KcC kc_cx(double a, double b) { KcC z; ((double *)&z)[0] = a; ((double *)&z)[1] = b; return z; }
static void kd_eig(const double *A, int n, double *re, double *im) {
    KcC *h = (KcC *)kc_alloc((size_t)n * (size_t)n * sizeof *h); double *a = kc_dbl((size_t)n * (size_t)n), *v = kc_dbl((size_t)n); memcpy(a, A, (size_t)n * (size_t)n * 8);
    for (int k = 0; k < n - 2; k++) {
        double s = 0, q = 0; for (int i = k + 1; i < n; i++) s = hypot(s, a[i * n + k]);
        if (s == 0) continue;
        if (a[(k + 1) * n + k] > 0) s = -s;
        for (int i = k + 1; i < n; i++) { v[i] = a[i * n + k] - (i == k + 1 ? s : 0); q += v[i] * v[i]; }
        if (q == 0) continue;
        for (int j = 0; j < n; j++) { double t = 0; for (int i = k + 1; i < n; i++) t += v[i] * a[i * n + j]; t *= 2 / q; for (int i = k + 1; i < n; i++) a[i * n + j] -= t * v[i]; }
        for (int j = 0; j < n; j++) { double t = 0; for (int i = k + 1; i < n; i++) t += a[j * n + i] * v[i]; t *= 2 / q; for (int i = k + 1; i < n; i++) a[j * n + i] -= t * v[i]; }
        for (int i = k + 2; i < n; i++) a[i * n + k] = 0;
    }
    for (int i = 0; i < n * n; i++) h[i] = a[i];
    double nm = 0; for (int i = 0; i < n * n; i++) nm = fmax(nm, fabs(a[i]));
    KcC *cs = (KcC *)kc_alloc((size_t)n * sizeof *cs), *sn = (KcC *)kc_alloc((size_t)n * sizeof *sn);
    int hi = n - 1, it = 0;
    #define KH(i, j) h[(i) * n + (j)]
    while (hi >= 0) {
        int l = hi; while (l > 0 && cabs(KH(l, l - 1)) > 2.3e-16 * (cabs(KH(l, l)) + cabs(KH(l - 1, l - 1)) + nm * 1e-3)) l--;
        if (l > 0) KH(l, l - 1) = 0;
        if (l == hi) { re[hi] = creal(KH(hi, hi)); im[hi] = cimag(KH(hi, hi)); hi--; it = 0; continue; }
        if (++it > 300) kc_fail("the eigenvalue iteration did not converge. Next: scale the matrix, or use charpoly and roots");
        const KcC p = KH(hi - 1, hi - 1), q = KH(hi - 1, hi), r = KH(hi, hi - 1), s = KH(hi, hi), tr = p + s, dt = csqrt((p - s) * (p - s) / 4 + q * r); KcC mu = cabs(tr / 2 + dt - s) < cabs(tr / 2 - dt - s) ? tr / 2 + dt : tr / 2 - dt;
        if (it % 11 == 10) mu = cabs(KH(hi, hi - 1)) + cabs(s);
        for (int i = l; i <= hi; i++) KH(i, i) -= mu;
        for (int k = l; k < hi; k++) {
            const KcC x = KH(k, k), y = KH(k + 1, k); const double d = hypot(cabs(x), cabs(y)); if (d == 0) { cs[k] = 1; sn[k] = 0; continue; }
            cs[k] = x / d; sn[k] = y / d;
            for (int j = k; j <= hi; j++) { const KcC g = KH(k, j), w = KH(k + 1, j); KH(k, j) = conj(cs[k]) * g + conj(sn[k]) * w; KH(k + 1, j) = -sn[k] * g + cs[k] * w; }
        }
        for (int k = l; k < hi; k++) for (int i = l; i <= (k + 1 < hi ? k + 1 : hi); i++) { const KcC g = KH(i, k), w = KH(i, k + 1); KH(i, k) = g * cs[k] + w * sn[k]; KH(i, k + 1) = -g * conj(sn[k]) + w * conj(cs[k]); }
        for (int i = l; i <= hi; i++) KH(i, i) += mu;
        kc_tickn((unsigned)(hi - l + 1) * (unsigned)(hi - l + 1) * 4);
    }
    #undef KH
    for (int i = 0; i < n; i++) if (fabs(im[i]) <= 1e-13 * (fabs(re[i]) + nm)) im[i] = 0;      /* ruido: autovalor real */
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (re[j] < re[i] - 1e-13 * nm || (fabs(re[j] - re[i]) <= 1e-13 * nm && im[j] < im[i])) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
}
static void kd_eigvec(const double *a, int n, double re, double im, KcC *x) {      /* iteracao inversa com a matriz deslocada */
    KcC *m = (KcC *)kc_alloc((size_t)n * (size_t)n * sizeof *m), *y = (KcC *)kc_alloc((size_t)n * sizeof *y); int *p = (int *)kc_alloc((size_t)n * sizeof *p); double nm = 0;
    for (int i = 0; i < n * n; i++) { m[i] = a[i]; nm = fmax(nm, fabs(a[i])); }
    if (nm == 0) nm = 1;
    for (int i = 0; i < n; i++) { m[i * n + i] -= kc_cx(re + nm * 1e-14, im); x[i] = 1 + 0.1 * i / n; }
    for (int c = 0; c < n; c++) { int b = c; for (int i = c + 1; i < n; i++) if (cabs(m[i * n + c]) > cabs(m[b * n + c])) b = i; p[c] = b; if (b != c) for (int j = 0; j < n; j++) { const KcC t = m[b * n + j]; m[b * n + j] = m[c * n + j]; m[c * n + j] = t; }
        if (cabs(m[c * n + c]) < nm * 1e-16) m[c * n + c] = nm * 1e-16;
        for (int i = c + 1; i < n; i++) { const KcC k = m[i * n + c] /= m[c * n + c]; for (int j = c + 1; j < n; j++) m[i * n + j] -= k * m[c * n + j]; } }
    for (int it = 0; it < 4; it++) {
        for (int c = 0; c < n; c++) { const KcC t = x[p[c]]; x[p[c]] = x[c]; x[c] = t; }
        for (int i = 0; i < n; i++) { y[i] = x[i]; for (int j = 0; j < i; j++) y[i] -= m[i * n + j] * y[j]; }
        for (int i = n - 1; i >= 0; i--) { x[i] = y[i]; for (int j = i + 1; j < n; j++) x[i] -= m[i * n + j] * x[j]; x[i] /= m[i * n + i]; }
        double s = 0; int b = 0; for (int i = 0; i < n; i++) { s = hypot(s, cabs(x[i])); if (cabs(x[i]) > cabs(x[b]) * (1 + 1e-9)) b = i; }
        const KcC k = conj(x[b]) / cabs(x[b]) / s; for (int i = 0; i < n; i++) x[i] *= k;
    }
}
static KcV *kl_eig(const KcV *A, int vec) {
    const int n = kl_sq(A); int m, q; double *a = kl_get(A, &m, &q); KcV *vals = kv_list(n), *vecs = kv_list(n); static const char *const nm[] = {"values", "vectors"};
    if (kd_sym(a, n)) {
        double *v = kc_dbl((size_t)n * (size_t)n); kd_jacobi(a, n, v); int *o = (int *)kc_alloc((size_t)n * sizeof *o); for (int i = 0; i < n; i++) o[i] = i;
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (a[o[j] * n + o[j]] < a[o[i] * n + o[i]]) { const int t = o[i]; o[i] = o[j]; o[j] = t; }
        for (int i = 0; i < n; i++) { vals->l.v[i] = kv_d(a[o[i] * n + o[i]]); KcV *w = kv_list(n); for (int j = 0; j < n; j++) w->l.v[j] = kv_d(v[j * n + o[i]]); vecs->l.v[i] = w; }
    } else {
        double *re = kc_dbl((size_t)n), *im = kc_dbl((size_t)n); kd_eig(a, n, re, im);
        for (int i = 0; i < n; i++) { vals->l.v[i] = kv_c(re[i], im[i]); if (!vec) continue; KcC *x = (KcC *)kc_alloc((size_t)n * sizeof *x); kd_eigvec(a, n, re[i], im[i], x); KcV *w = kv_list(n); for (int j = 0; j < n; j++) w->l.v[j] = kv_c(creal(x[j]), im[i] == 0 ? 0 : cimag(x[j])); vecs->l.v[i] = w; }
    }
    return vec ? KV_REC(nm, vals, vecs) : vals;
}
static KcV *kl_cholesky(const KcV *a) {
    const int n = kl_sq(a); KcV *l = kl_new(n, n);
    for (int i = 0; i < n; i++) for (int j = 0; j <= i; j++) {
        KcV *s = KM(a, i, j); if (!kv_eq(KM(a, i, j), KM(a, j, i))) kc_fail("cholesky needs a symmetric matrix. Next: use lu(A) or qr(A)");
        for (int k = 0; k < j; k++) s = kv_sub(s, kv_mul(KM(l, i, k), KM(l, j, k)));
        if (i == j) { if (kv_x(s) <= 0) kc_fail("the matrix is not positive definite. Next: use lu(A), or eigvals(A) to see its signs"); KM(l, i, i) = kv_sqrt(s); } else KM(l, i, j) = kv_div(s, KM(l, j, j));
    }
    return l;
}
static KcV *kl_expm(const KcV *A) {      /* Pade [6/6] com escala e quadrados */
    const int n = kl_sq(A); int q; double *a = kl_get(A, &q, &q), nm = 0; for (int i = 0; i < n; i++) { double s = 0; for (int j = 0; j < n; j++) s += fabs(a[i * n + j]); nm = fmax(nm, s); }
    int s = 0; while (nm > 0.25) { nm /= 2; s++; } if (s > 60) kc_fail("the matrix is too large for expm. Next: scale it");
    for (int i = 0; i < n * n; i++) a[i] = ldexp(a[i], -s);
    KcV *X = kl_put(a, n, n), *P = kl_eye(n), *N = P, *D = P; double c = 1;
    for (int k = 1; k <= 6; k++) { c = c * (6 - k + 1) / (k * (2 * 6 - k + 1)); P = kl_matmul(X, P); N = kv_add(N, kv_mul(kv_d(c), P)); D = kv_add(D, kv_mul(kv_d(k & 1 ? -c : c), P)); }
    KcV *E = kl_solve(D, N); while (s--) E = kl_matmul(E, E);
    return E;
}
/* sistema e inversa modulo p */
static KcV *kl_modelim(const KcV *A, const KcV *b, const Kb *p, Kb **det) {      /* b NULL: inversa */
    const int n = kl_sq(A), k = b ? 1 : n; Kb ***w = (Kb ***)kc_alloc((size_t)n * sizeof *w); Kb *d = kb_u64(1);
    if (b && (b->t != KT_LIST || b->l.n != n)) kc_fail("the right side must have %d values. Next: check b", n);
    for (int i = 0; i < n; i++) { w[i] = (Kb **)kc_alloc((size_t)(n + k) * sizeof(Kb *)); for (int j = 0; j < n; j++) w[i][j] = kb_mod(kv_big(KM(A, i, j), "a matrix entry"), p); for (int j = 0; j < k; j++) w[i][n + j] = b ? kb_mod(kv_big(b->l.v[i], "a value of b"), p) : kb_u64(i == j); }
    for (int c = 0; c < n; c++) {
        int r = c; Kb *iv = NULL; while (r < n && !(iv = w[r][c]->n ? kb_modinv(w[r][c], p) : NULL)) r++;
        if (r == n) { if (det) { for (r = c; r < n; r++) if (w[r][c]->n) kc_fail("this determinant needs a prime modulus. Next: compute det(A) %% m instead"); *det = kb_u64(0); return NULL; } kc_fail("the matrix has no inverse modulo %s. Next: check detmod(A, p) and that p is prime", kb_repr(p, 0)); }
        if (r != c) { Kb **t = w[r]; w[r] = w[c]; w[c] = t; d = kb_neg(d); }
        d = kb_mod(kb_mul(d, w[c][c]), p);
        for (int j = c; j < n + k; j++) w[c][j] = kb_mod(kb_mul(w[c][j], iv), p);
        for (int i = 0; i < n; i++) if (i != c && w[i][c]->n) { Kb *f = w[i][c]; for (int j = c; j < n + k; j++) w[i][j] = kb_mod(kb_sub(w[i][j], kb_mul(f, w[c][j])), p); }
        kc_tick();
    }
    if (det) *det = d;
    if (b) { KcV *r = kv_list(n); for (int i = 0; i < n; i++) r->l.v[i] = kv_b(w[i][n]); return r; }
    KcV *r = kl_new(n, n); for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) KM(r, i, j) = kv_b(w[i][n + j]);
    return r;
}
