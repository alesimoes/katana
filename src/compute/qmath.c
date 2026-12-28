/* ---------- compute/qmath.c: matematica quantica: numeros complexos, matrizes, operadores ----------
 * Base das ferramentas Quantum e QuantumPhysics: matrizes complexas, produto, adjunta, traco, determinante, inversa,
 * produto tensorial, comutador, autovalores de matriz hermitiana (Jacobi complexo), exponencial de matriz, gerador
 * aleatorio com semente e um avaliador de expressoes cujos valores sao matrizes (escalar = 1x1), com os operadores
 * usuais ja nomeados (Pauli, Hadamard, escada, momento angular). So depende da libc.
 * Complexos pelo tipo nativo do compilador, sem <complex.h> (a macro I dele colidiria com o resto da unidade). */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>

typedef double _Complex qcx;
#define QCX(re, im) __builtin_complex((double)(re), (double)(im))
static inline double q_re(qcx z) { return __real__ z; }
static inline double q_im(qcx z) { return __imag__ z; }
static inline qcx q_conj(qcx z) { return QCX(q_re(z), -q_im(z)); }
static inline double q_abs2(qcx z) { return q_re(z) * q_re(z) + q_im(z) * q_im(z); }
static inline double q_abs(qcx z) { return sqrt(q_abs2(z)); }
static inline qcx q_expi(double t) { return QCX(cos(t), sin(t)); }
static inline qcx q_exp(qcx z) { const double m = exp(q_re(z)); return QCX(m * cos(q_im(z)), m * sin(q_im(z))); }
static qcx q_sqrt(qcx z) { const double m = q_abs(z), a = atan2(q_im(z), q_re(z)); const double r = sqrt(m); return QCX(r * cos(a / 2), r * sin(a / 2)); }
static qcx q_pow(qcx z, qcx w) {
    if (q_abs2(z) == 0) return QCX(q_abs2(w) == 0 ? 1 : 0, 0);
    const qcx lg = QCX(log(q_abs(z)), atan2(q_im(z), q_re(z)));
    return q_exp(w * lg);
}
#define Q_PI 3.14159265358979323846

/* ---- gerador aleatorio (xoshiro256**), semeado por splitmix64: mesmo resultado para a mesma semente ---- */
typedef struct { uint64_t s[4]; } QRng;
static void q_rng_seed(QRng *r, uint64_t seed) {
    for (int i = 0; i < 4; i++) { seed += 0x9E3779B97F4A7C15ULL; uint64_t z = seed; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL; z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL; r->s[i] = z ^ (z >> 31); }
}
static uint64_t q_rng_u64(QRng *r) {
    uint64_t *s = r->s; const uint64_t x = s[1] * 5, res = ((x << 7) | (x >> 57)) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = (s[3] << 45) | (s[3] >> 19);
    return res;
}
static double q_rng_unit(QRng *r) { return (double)(q_rng_u64(r) >> 11) * (1.0 / 9007199254740992.0); }      /* [0, 1) */
/* semente quando o chamador nao da uma: relogio misturado com um contador */
static uint64_t q_seed_default(void) { static uint64_t n; return (uint64_t)time(NULL) * 1000000007ULL + (uint64_t)clock() + (++n) * 7919; }

/* ---- matrizes complexas, linha por linha ---- */
typedef struct { int r, c; qcx *a; } QMat;
static QMat qm_new(int r, int c) { QMat m = {r, c, calloc((size_t)r * (size_t)c, sizeof(qcx))}; return m; }
static void qm_free(QMat *m) { free(m->a); m->a = NULL; m->r = m->c = 0; }
static QMat qm_copy(const QMat *m) { QMat o = qm_new(m->r, m->c); memcpy(o.a, m->a, sizeof(qcx) * (size_t)m->r * (size_t)m->c); return o; }
static QMat qm_scalar(qcx v) { QMat m = qm_new(1, 1); m.a[0] = v; return m; }
static QMat qm_eye(int n) { QMat m = qm_new(n, n); for (int i = 0; i < n; i++) m.a[i * n + i] = 1; return m; }
#define QM(m, i, j) ((m).a[(size_t)(i) * (size_t)(m).c + (size_t)(j)])
static QMat qm_mul(const QMat *a, const QMat *b) {
    QMat o = qm_new(a->r, b->c);
    for (int i = 0; i < a->r; i++) for (int k = 0; k < a->c; k++) { const qcx v = QM(*a, i, k); if (q_abs2(v) == 0) continue; for (int j = 0; j < b->c; j++) QM(o, i, j) += v * QM(*b, k, j); }
    return o;
}
static QMat qm_dag(const QMat *a) { QMat o = qm_new(a->c, a->r); for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) QM(o, j, i) = q_conj(QM(*a, i, j)); return o; }
static QMat qm_kron(const QMat *a, const QMat *b) {
    QMat o = qm_new(a->r * b->r, a->c * b->c);
    for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) for (int k = 0; k < b->r; k++) for (int l = 0; l < b->c; l++) QM(o, i * b->r + k, j * b->c + l) = QM(*a, i, j) * QM(*b, k, l);
    return o;
}
static qcx qm_trace(const QMat *a) { qcx t = 0; for (int i = 0; i < a->r && i < a->c; i++) t += QM(*a, i, i); return t; }
static double qm_fnorm(const QMat *a) { double s = 0; for (int i = 0; i < a->r * a->c; i++) s += q_abs2(a->a[i]); return sqrt(s); }
/* distancia de Frobenius a adjunta (0 = hermitiana) e de U^dag U a identidade (0 = unitaria) */
static double qm_herm_dev(const QMat *a) { double s = 0; if (a->r != a->c) return 1e300; for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) s += q_abs2(QM(*a, i, j) - q_conj(QM(*a, j, i))); return sqrt(s); }
static double qm_unit_dev(const QMat *a) {
    if (a->r != a->c) return 1e300;
    QMat d = qm_dag(a), p = qm_mul(&d, a); double s = 0;
    for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) s += q_abs2(QM(p, i, j) - (i == j ? 1.0 : 0.0));
    qm_free(&d); qm_free(&p);
    return sqrt(s);
}
/* eliminacao de Gauss com pivo parcial: devolve o determinante; se inv != NULL grava a inversa (det = 0: nao grava) */
static qcx qm_det_inv(const QMat *a, QMat *inv) {
    const int n = a->r; QMat m = qm_copy(a), e = qm_eye(n); qcx det = 1;
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (q_abs2(QM(m, i, c)) > q_abs2(QM(m, p, c))) p = i;
        if (q_abs2(QM(m, p, c)) < 1e-300) { det = 0; break; }
        if (p != c) { for (int j = 0; j < n; j++) { qcx t = QM(m, c, j); QM(m, c, j) = QM(m, p, j); QM(m, p, j) = t; t = QM(e, c, j); QM(e, c, j) = QM(e, p, j); QM(e, p, j) = t; } det = -det; }
        const qcx pv = QM(m, c, c); det *= pv;
        for (int j = 0; j < n; j++) { QM(m, c, j) /= pv; QM(e, c, j) /= pv; }
        for (int i = 0; i < n; i++) {
            if (i == c) continue;
            const qcx f = QM(m, i, c); if (q_abs2(f) == 0) continue;
            for (int j = 0; j < n; j++) { QM(m, i, j) -= f * QM(m, c, j); QM(e, i, j) -= f * QM(e, c, j); }
        }
    }
    qm_free(&m);
    if (inv && q_abs2(det) > 0) *inv = e; else qm_free(&e);
    return det;
}
/* autovalores e autovetores de matriz hermitiana pelo metodo de Jacobi ciclico complexo.
 * w[n] sai em ordem crescente; as colunas de v (n x n) sao os autovetores ortonormais. So a parte hermitiana de a e usada. */
static void qm_eigh(const QMat *a, double *w, QMat *v) {
    const int n = a->r; QMat m = qm_new(n, n); *v = qm_eye(n);
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) QM(m, i, j) = 0.5 * (QM(*a, i, j) + q_conj(QM(*a, j, i)));
    double scale = qm_fnorm(&m); if (scale == 0) scale = 1;
    for (int sweep = 0; sweep < 100; sweep++) {
        double off = 0;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) off += q_abs2(QM(m, p, q));
        if (sqrt(off) <= 1e-15 * scale) break;
        for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) {
            const qcx b = QM(m, p, q); const double ab = q_abs(b);
            if (ab < 1e-300) continue;
            const double tau = (q_re(QM(m, q, q)) - q_re(QM(m, p, p))) / (2 * ab);
            const double t = (tau >= 0 ? 1.0 : -1.0) / (fabs(tau) + sqrt(1 + tau * tau)), c = 1 / sqrt(1 + t * t), s = t * c;
            const qcx ph = q_conj(b) / ab;                       /* e^{-i fi} */
            const qcx rpp = c, rpq = s, rqp = -s * ph, rqq = c * ph;   /* R = diag(1, e^{-i fi}) . rotacao real */
            for (int k = 0; k < n; k++) {
                const qcx x = QM(m, k, p), y = QM(m, k, q); QM(m, k, p) = x * rpp + y * rqp; QM(m, k, q) = x * rpq + y * rqq;
                const qcx vx = QM(*v, k, p), vy = QM(*v, k, q); QM(*v, k, p) = vx * rpp + vy * rqp; QM(*v, k, q) = vx * rpq + vy * rqq;
            }
            for (int k = 0; k < n; k++) {
                const qcx x = QM(m, p, k), y = QM(m, q, k); QM(m, p, k) = q_conj(rpp) * x + q_conj(rqp) * y; QM(m, q, k) = q_conj(rpq) * x + q_conj(rqq) * y;
            }
        }
    }
    for (int i = 0; i < n; i++) w[i] = q_re(QM(m, i, i));
    for (int i = 0; i < n; i++) {                                /* ordena por selecao, trocando as colunas junto */
        int k = i; for (int j = i + 1; j < n; j++) if (w[j] < w[k]) k = j;
        if (k != i) { const double t = w[i]; w[i] = w[k]; w[k] = t; for (int r = 0; r < n; r++) { const qcx x = QM(*v, r, i); QM(*v, r, i) = QM(*v, r, k); QM(*v, r, k) = x; } }
    }
    qm_free(&m);
}
/* exponencial de matriz geral: escala, serie de Taylor e quadrados sucessivos */
static QMat qm_expm(const QMat *a) {
    const int n = a->r; int sq = 0; double nrm = qm_fnorm(a);
    while (nrm > 0.5 && sq < 60) { nrm /= 2; sq++; }
    QMat x = qm_copy(a); const double f = ldexp(1.0, -sq);
    for (int i = 0; i < n * n; i++) x.a[i] *= f;
    QMat sum = qm_eye(n), term = qm_eye(n);
    for (int k = 1; k <= 24; k++) {
        QMat t2 = qm_mul(&term, &x); qm_free(&term); term = t2;
        for (int i = 0; i < n * n; i++) { term.a[i] /= k; sum.a[i] += term.a[i]; }
    }
    for (int i = 0; i < sq; i++) { QMat s2 = qm_mul(&sum, &sum); qm_free(&sum); sum = s2; }
    qm_free(&x); qm_free(&term);
    return sum;
}
/* exp(-i H t / hbar) de H hermitiana, pela decomposicao espectral (unitaria ate o erro de arredondamento) */
static QMat qm_evolution(const QMat *h, double t_over_hbar) {
    const int n = h->r; double *w = malloc(sizeof(double) * (size_t)n); QMat v, u = qm_new(n, n);
    qm_eigh(h, w, &v);
    for (int k = 0; k < n; k++) { const qcx ph = q_expi(-w[k] * t_over_hbar); for (int i = 0; i < n; i++) { const qcx vi = QM(v, i, k) * ph; for (int j = 0; j < n; j++) QM(u, i, j) += vi * q_conj(QM(v, j, k)); } }
    free(w); qm_free(&v);
    return u;
}

/* ---- texto de saida que cresce ate um teto ---- */
typedef struct { char *p; size_t n, cap; } QOut;
static void q_out(QOut *o, const char *fmt, ...) {
    if (o->n + 1 >= o->cap) return;
    va_list ap; va_start(ap, fmt);
    const int k = vsnprintf(o->p + o->n, o->cap - o->n, fmt, ap);
    va_end(ap);
    if (k > 0) o->n += (size_t)k < o->cap - o->n ? (size_t)k : o->cap - o->n - 1;
}
/* numero complexo legivel: zeros pequenos somem, parte imaginaria so quando existe */
static void q_fmt(char *b, size_t cap, qcx z) {
    double re = q_re(z), im = q_im(z);
    if (fabs(re) < 5e-13) re = 0;
    if (fabs(im) < 5e-13) im = 0;
    if (im == 0) snprintf(b, cap, "%.10g", re);
    else if (re == 0) snprintf(b, cap, "%.10gi", im);
    else snprintf(b, cap, "%.10g%+.10gi", re, im);
}
static void q_out_mat(QOut *o, const QMat *m) {
    char b[64];
    if (m->r == 1 && m->c == 1) { q_fmt(b, sizeof b, m->a[0]); q_out(o, "%s", b); return; }
    q_out(o, "[");
    for (int i = 0; i < m->r; i++) {
        q_out(o, "%s[", i ? ",\n " : "");
        for (int j = 0; j < m->c; j++) { q_fmt(b, sizeof b, QM(*m, i, j)); q_out(o, "%s%s", j ? ", " : "", b); }
        q_out(o, "]");
    }
    q_out(o, "]");
}

/* ---- avaliador de expressoes: valores sao matrizes complexas (escalar = 1x1) ----
 * + - * / ^, parenteses, literais [[a,b],[c,d]], numeros com sufixo i (2i, 0.5i), constantes (pi, e, i, hbar = 1),
 * operadores nomeados (I X Y Z H S T Sp Sm CNOT CZ SWAP, ket0 ket1 ketp ketm), funcoes (ver qe_call) e variaveis do chamador. */
typedef struct { const char *s; char err[200]; const char *vn[4]; double vv[4]; int nv, depth; } QExpr;
static QMat qe_expr(QExpr *e);
static void qe_fail(QExpr *e, const char *fmt, ...) { if (e->err[0]) return; va_list ap; va_start(ap, fmt); vsnprintf(e->err, sizeof e->err, fmt, ap); va_end(ap); }
static void qe_ws(QExpr *e) { while (*e->s && (isspace((unsigned char)*e->s) || *e->s == '"')) e->s++; }
static QMat qe_named(const char *nm, int *ok) {
    static const double h = 0.70710678118654752440;
    *ok = 1;
    QMat m = qm_new(2, 2);
    if (!strcmp(nm, "I") || !strcmp(nm, "I2")) { m.a[0] = m.a[3] = 1; return m; }
    if (!strcmp(nm, "X")) { m.a[1] = m.a[2] = 1; return m; }
    if (!strcmp(nm, "Y")) { m.a[1] = QCX(0, -1); m.a[2] = QCX(0, 1); return m; }
    if (!strcmp(nm, "Z")) { m.a[0] = 1; m.a[3] = -1; return m; }
    if (!strcmp(nm, "H")) { m.a[0] = m.a[1] = m.a[2] = h; m.a[3] = -h; return m; }
    if (!strcmp(nm, "S")) { m.a[0] = 1; m.a[3] = QCX(0, 1); return m; }
    if (!strcmp(nm, "T")) { m.a[0] = 1; m.a[3] = q_expi(Q_PI / 4); return m; }
    if (!strcmp(nm, "Sp")) { m.a[1] = 1; return m; }             /* sigma+ = |0><1| */
    if (!strcmp(nm, "Sm")) { m.a[2] = 1; return m; }
    qm_free(&m);
    if (!strncmp(nm, "ket", 3) && nm[3] && !nm[4]) {
        m = qm_new(2, 1);
        if (nm[3] == '0') { m.a[0] = 1; return m; }
        if (nm[3] == '1') { m.a[1] = 1; return m; }
        if (nm[3] == 'p') { m.a[0] = m.a[1] = h; return m; }
        if (nm[3] == 'm') { m.a[0] = h; m.a[1] = -h; return m; }
        qm_free(&m);
    }
    if (!strcmp(nm, "CNOT") || !strcmp(nm, "CZ") || !strcmp(nm, "SWAP")) {
        m = qm_eye(4);
        if (nm[1] == 'N') { QM(m, 2, 2) = QM(m, 3, 3) = 0; QM(m, 2, 3) = QM(m, 3, 2) = 1; }
        else if (nm[1] == 'Z') QM(m, 3, 3) = -1;
        else { QM(m, 1, 1) = QM(m, 2, 2) = 0; QM(m, 1, 2) = QM(m, 2, 1) = 1; }
        return m;
    }
    *ok = 0;
    return qm_scalar(0);
}
/* operadores de dimensao escolhida: escada do oscilador truncado e momento angular j */
static QMat qe_ladder(int n, int kind) {      /* 0 = a, 1 = a^dag, 2 = numero */
    QMat m = qm_new(n, n);
    for (int i = 0; i < n; i++) {
        if (kind == 2) QM(m, i, i) = i;
        else if (i + 1 < n) { if (kind == 0) QM(m, i, i + 1) = sqrt(i + 1.0); else QM(m, i + 1, i) = sqrt(i + 1.0); }
    }
    return m;
}
static QMat qe_spin(double j, int axis) {     /* 0 = Jx, 1 = Jy, 2 = Jz, base m = j, j-1, ..., -j, hbar = 1 */
    const int n = (int)(2 * j + 1.5); QMat m = qm_new(n, n);
    for (int i = 0; i < n; i++) {
        const double mi = j - i;
        if (axis == 2) { QM(m, i, i) = mi; continue; }
        if (i + 1 < n) {                                          /* <m+1| J+ |m> = sqrt(j(j+1) - m(m+1)), com m = mi - 1 */
            const double mm = mi - 1, cp = sqrt(j * (j + 1) - mm * (mm + 1));
            if (axis == 0) { QM(m, i, i + 1) = cp / 2; QM(m, i + 1, i) = cp / 2; }
            else { QM(m, i, i + 1) = QCX(0, -cp / 2); QM(m, i + 1, i) = QCX(0, cp / 2); }
        }
    }
    return m;
}
static QMat qe_call(QExpr *e, const char *fn, QMat *a, int na) {
    #define QE_NEED(k) if (na != (k)) { qe_fail(e, "%s takes %d argument%s", fn, (k), (k) == 1 ? "" : "s"); return qm_scalar(0); }
    #define QE_SCALAR(i) (a[i].r == 1 && a[i].c == 1)
    static const char *const sfn[] = {"sqrt", "sin", "cos", "tan", "abs", "conj", "re", "im", "log", "arg", "sinh", "cosh", "step", NULL};
    for (int k = 0; sfn[k]; k++) if (!strcmp(fn, sfn[k])) {
        QE_NEED(1);
        if (!QE_SCALAR(0) && k != 4 && k != 5 && k != 6 && k != 7) { qe_fail(e, "%s needs a scalar", fn); return qm_scalar(0); }
        QMat o = qm_copy(&a[0]);
        for (int i = 0; i < o.r * o.c; i++) {
            const qcx z = o.a[i]; const qcx iz = QCX(-q_im(z), q_re(z));
            switch (k) {
                case 0: o.a[i] = q_sqrt(z); break;
                case 1: o.a[i] = (q_exp(iz) - q_exp(-iz)) / QCX(0, 2); break;
                case 2: o.a[i] = (q_exp(iz) + q_exp(-iz)) / 2; break;
                case 3: o.a[i] = ((q_exp(iz) - q_exp(-iz)) / QCX(0, 2)) / ((q_exp(iz) + q_exp(-iz)) / 2); break;
                case 4: o.a[i] = q_abs(z); break;
                case 5: o.a[i] = q_conj(z); break;
                case 6: o.a[i] = q_re(z); break;
                case 7: o.a[i] = q_im(z); break;
                case 8: o.a[i] = QCX(log(q_abs(z)), atan2(q_im(z), q_re(z))); break;
                case 9: o.a[i] = atan2(q_im(z), q_re(z)); break;
                case 10: o.a[i] = (q_exp(z) - q_exp(-z)) / 2; break;
                case 11: o.a[i] = (q_exp(z) + q_exp(-z)) / 2; break;
                default: o.a[i] = q_re(z) > 0 ? 1 : 0; break;      /* step: degrau de Heaviside */
            }
        }
        return o;
    }
    if (!strcmp(fn, "exp")) { QE_NEED(1); if (QE_SCALAR(0)) return qm_scalar(q_exp(a[0].a[0])); if (a[0].r != a[0].c) { qe_fail(e, "exp needs a square matrix"); return qm_scalar(0); } return qm_expm(&a[0]); }
    if (!strcmp(fn, "dag")) { QE_NEED(1); return qm_dag(&a[0]); }
    if (!strcmp(fn, "transpose")) { QE_NEED(1); QMat o = qm_new(a[0].c, a[0].r); for (int i = 0; i < a[0].r; i++) for (int j = 0; j < a[0].c; j++) QM(o, j, i) = QM(a[0], i, j); return o; }
    if (!strcmp(fn, "tr")) { QE_NEED(1); return qm_scalar(qm_trace(&a[0])); }
    if (!strcmp(fn, "norm")) { QE_NEED(1); return qm_scalar(qm_fnorm(&a[0])); }
    if (!strcmp(fn, "det") || !strcmp(fn, "inv")) {
        QE_NEED(1);
        if (a[0].r != a[0].c) { qe_fail(e, "%s needs a square matrix", fn); return qm_scalar(0); }
        if (fn[0] == 'd') return qm_scalar(qm_det_inv(&a[0], NULL));
        QMat o = {0, 0, NULL};
        if (q_abs2(qm_det_inv(&a[0], &o)) == 0) { qe_fail(e, "inv: the matrix is singular"); return qm_scalar(0); }
        return o;
    }
    if (!strcmp(fn, "comm") || !strcmp(fn, "acomm")) {
        QE_NEED(2);
        if (a[0].r != a[0].c || a[1].r != a[1].c || a[0].r != a[1].r) { qe_fail(e, "%s needs two square matrices of the same size", fn); return qm_scalar(0); }
        QMat ab = qm_mul(&a[0], &a[1]), ba = qm_mul(&a[1], &a[0]);
        for (int i = 0; i < ab.r * ab.c; i++) ab.a[i] = fn[0] == 'c' ? ab.a[i] - ba.a[i] : ab.a[i] + ba.a[i];
        qm_free(&ba);
        return ab;
    }
    if (!strcmp(fn, "kron")) {
        if (na < 1) { qe_fail(e, "kron needs arguments"); return qm_scalar(0); }
        QMat o = qm_copy(&a[0]);
        for (int i = 1; i < na; i++) { if ((long long)o.r * a[i].r > 4096 || (long long)o.c * a[i].c > 4096) { qe_fail(e, "kron: result larger than 4096"); break; } QMat t = qm_kron(&o, &a[i]); qm_free(&o); o = t; }
        return o;
    }
    if (!strcmp(fn, "proj")) { QE_NEED(1); QMat d = qm_dag(&a[0]), o = qm_mul(&a[0], &d); qm_free(&d); return o; }
    if (!strcmp(fn, "expect")) {                                 /* <v|A|v> / <v|v> */
        QE_NEED(2);
        if (a[1].c != 1 || a[0].r != a[0].c || a[0].r != a[1].r) { qe_fail(e, "expect(A, v) needs a square matrix and a column vector of the same size"); return qm_scalar(0); }
        QMat d = qm_dag(&a[1]), av = qm_mul(&a[0], &a[1]), num = qm_mul(&d, &av), den = qm_mul(&d, &a[1]);
        const qcx r = num.a[0] / den.a[0];
        qm_free(&d); qm_free(&av); qm_free(&num); qm_free(&den);
        return qm_scalar(r);
    }
    if (!strcmp(fn, "id") || !strcmp(fn, "a") || !strcmp(fn, "adag") || !strcmp(fn, "num") || !strcmp(fn, "zeros")) {
        QE_NEED(1);
        const int n = QE_SCALAR(0) ? (int)(q_re(a[0].a[0]) + 0.5) : 0;
        if (n < 1 || n > 1024) { qe_fail(e, "%s(n) needs a dimension from 1 to 1024", fn); return qm_scalar(0); }
        if (fn[0] == 'i') return qm_eye(n);
        if (fn[0] == 'z') return qm_new(n, n);
        return qe_ladder(n, fn[0] == 'n' ? 2 : fn[1] == 'd' ? 1 : 0);
    }
    if ((fn[0] == 'j' || fn[0] == 'J') && fn[1] >= 'x' && fn[1] <= 'z' && !fn[2]) {
        QE_NEED(1);
        const double j = QE_SCALAR(0) ? q_re(a[0].a[0]) : -1;
        if (j < 0.5 || j > 100 || fabs(2 * j - floor(2 * j + 0.5)) > 1e-9) { qe_fail(e, "%s(j) needs j = 1/2, 1, 3/2, ... up to 100", fn); return qm_scalar(0); }
        return qe_spin(j, fn[1] - 'x');
    }
    qe_fail(e, "unknown function %s (known: sqrt exp sin cos tan sinh cosh log step abs arg conj re im dag transpose tr det inv norm comm acomm kron proj expect id zeros a adag num jx jy jz)", fn);
    return qm_scalar(0);
    #undef QE_NEED
    #undef QE_SCALAR
}
static QMat qe_primary(QExpr *e) {
    qe_ws(e);
    if (++e->depth > 200) { qe_fail(e, "expression nested too deep"); e->depth--; return qm_scalar(0); }
    QMat r;
    if (*e->s == '(') {
        e->s++; r = qe_expr(e); qe_ws(e);
        if (*e->s == ')') e->s++; else qe_fail(e, "missing )");
    } else if (*e->s == '[') {                                   /* [[a, b], [c, d]] ou [a, b] (vetor coluna) */
        e->s++; qe_ws(e);
        qcx *v = NULL; int nv = 0, rows = 0, cols = -1; const int nested = *e->s == '[';
        for (;;) {
            qe_ws(e);
            int rc = 0;
            if (nested) { if (*e->s != '[') { qe_fail(e, "expected [ to open a matrix row"); break; } e->s++; }
            for (;;) {
                QMat x = qe_expr(e);
                if (x.r != 1 || x.c != 1) qe_fail(e, "matrix entries must be scalars");
                v = realloc(v, sizeof(qcx) * (size_t)(nv + 1)); v[nv++] = x.a[0]; qm_free(&x); rc++;
                qe_ws(e);
                if (*e->s == ',' && !e->err[0]) { e->s++; continue; }
                break;
            }
            if (e->err[0]) break;
            if (nested) { if (*e->s == ']') e->s++; else { qe_fail(e, "missing ] at the end of a matrix row"); break; } }
            if (cols < 0) cols = rc; else if (cols != rc) { qe_fail(e, "matrix rows have different lengths"); break; }
            rows++; qe_ws(e);
            if (nested && *e->s == ',') { e->s++; continue; }
            break;
        }
        qe_ws(e);
        if (*e->s == ']') e->s++; else qe_fail(e, "missing ]");
        if (e->err[0] || nv == 0) { free(v); r = qm_scalar(0); }
        else if (nested) { r = qm_new(rows, cols); memcpy(r.a, v, sizeof(qcx) * (size_t)nv); free(v); }
        else { r = qm_new(nv, 1); memcpy(r.a, v, sizeof(qcx) * (size_t)nv); free(v); }
    } else if (isdigit((unsigned char)*e->s) || *e->s == '.') {
        char *end; const double d = strtod(e->s, &end);
        if (end == e->s) { qe_fail(e, "bad number at \"%.12s\"", e->s); end = (char *)e->s + 1; }
        e->s = end;
        if ((*e->s == 'i' || *e->s == 'j') && !isalnum((unsigned char)e->s[1]) && e->s[1] != '_') { e->s++; r = qm_scalar(QCX(0, d)); }
        else r = qm_scalar(d);
    } else if (isalpha((unsigned char)*e->s) || *e->s == '_') {
        char nm[32]; int n = 0;
        while ((isalnum((unsigned char)*e->s) || *e->s == '_') && n < 31) nm[n++] = *e->s++;
        nm[n] = 0; qe_ws(e);
        if (*e->s == '(') {
            e->s++;
            QMat args[8]; int na = 0;
            qe_ws(e);
            if (*e->s != ')') for (;;) {
                if (na == 8) { qe_fail(e, "too many arguments for %s", nm); break; }
                args[na++] = qe_expr(e); qe_ws(e);
                if (*e->s == ',' && !e->err[0]) { e->s++; continue; }
                break;
            }
            if (*e->s == ')') e->s++; else qe_fail(e, "missing ) after the arguments of %s", nm);
            r = e->err[0] ? qm_scalar(0) : qe_call(e, nm, args, na);
            for (int i = 0; i < na; i++) qm_free(&args[i]);
        } else {
            int ok = 0, found = 0;
            for (int i = 0; i < e->nv && !found; i++) if (!strcmp(nm, e->vn[i])) { r = qm_scalar(e->vv[i]); found = 1; }
            if (found) { }
            else if (!strcmp(nm, "pi")) r = qm_scalar(Q_PI);
            else if (!strcmp(nm, "e")) r = qm_scalar(2.71828182845904523536);
            else if (!strcmp(nm, "i") || !strcmp(nm, "j")) r = qm_scalar(QCX(0, 1));
            else if (!strcmp(nm, "hbar")) r = qm_scalar(1);
            else { r = qe_named(nm, &ok); if (!ok) qe_fail(e, "unknown name %s (known: pi e i hbar I X Y Z H S T Sp Sm CNOT CZ SWAP ket0 ket1 ketp ketm)", nm); }
        }
    } else {
        if (*e->s) qe_fail(e, "unexpected \"%.12s\"", e->s); else qe_fail(e, "the expression ends too early");
        r = qm_scalar(0);
    }
    e->depth--;
    return r;
}
static QMat qe_unary(QExpr *e);
static QMat qe_power(QExpr *e) {
    QMat b = qe_primary(e); qe_ws(e);
    if (*e->s != '^') return b;
    e->s++;
    QMat x = qe_unary(e);
    if (x.r != 1 || x.c != 1) { qe_fail(e, "the exponent must be a scalar"); qm_free(&x); return b; }
    const qcx xv = x.a[0]; qm_free(&x);
    if (b.r == 1 && b.c == 1) { b.a[0] = q_pow(b.a[0], xv); return b; }
    const double k = q_re(xv);
    if (b.r != b.c || q_im(xv) != 0 || k != floor(k) || fabs(k) > 4096) { qe_fail(e, "a matrix power needs a square matrix and an integer exponent"); return b; }
    int n = (int)fabs(k); QMat base = b, acc = qm_eye(b.r);
    if (k < 0) { QMat inv = {0, 0, NULL}; if (q_abs2(qm_det_inv(&b, &inv)) == 0) { qe_fail(e, "negative power of a singular matrix"); qm_free(&acc); return b; } qm_free(&b); base = inv; }
    while (n) { if (n & 1) { QMat t = qm_mul(&acc, &base); qm_free(&acc); acc = t; } n >>= 1; if (n) { QMat t = qm_mul(&base, &base); qm_free(&base); base = t; } }
    qm_free(&base);
    return acc;
}
static QMat qe_unary(QExpr *e) {
    qe_ws(e);
    if (*e->s == '-') { e->s++; QMat m = qe_unary(e); for (int i = 0; i < m.r * m.c; i++) m.a[i] = -m.a[i]; return m; }
    if (*e->s == '+') { e->s++; return qe_unary(e); }
    return qe_power(e);
}
static QMat qe_term(QExpr *e) {
    QMat l = qe_unary(e);
    for (;;) {
        qe_ws(e);
        const char op = *e->s;
        if (op != '*' && op != '/') return l;
        e->s++;
        QMat r = qe_unary(e);
        if (e->err[0]) { qm_free(&r); return l; }
        if (op == '/') {
            if (r.r != 1 || r.c != 1) { qe_fail(e, "division needs a scalar on the right (use inv(A))"); qm_free(&r); return l; }
            for (int i = 0; i < l.r * l.c; i++) l.a[i] /= r.a[0];
        } else if (r.r == 1 && r.c == 1) { for (int i = 0; i < l.r * l.c; i++) l.a[i] *= r.a[0]; }
        else if (l.r == 1 && l.c == 1) { const qcx s = l.a[0]; for (int i = 0; i < r.r * r.c; i++) r.a[i] *= s; qm_free(&l); l = r; continue; }
        else if (l.c != r.r) { qe_fail(e, "cannot multiply %dx%d by %dx%d", l.r, l.c, r.r, r.c); }
        else { QMat p = qm_mul(&l, &r); qm_free(&l); l = p; }
        qm_free(&r);
    }
}
static QMat qe_expr(QExpr *e) {
    QMat l = qe_term(e);
    for (;;) {
        qe_ws(e);
        const char op = *e->s;
        if (op != '+' && op != '-') return l;
        e->s++;
        QMat r = qe_term(e);
        if (e->err[0]) { qm_free(&r); return l; }
        if (l.r != r.r || l.c != r.c) { qe_fail(e, "cannot add %dx%d and %dx%d", l.r, l.c, r.r, r.c); qm_free(&r); return l; }
        for (int i = 0; i < l.r * l.c; i++) l.a[i] = op == '+' ? l.a[i] + r.a[i] : l.a[i] - r.a[i];
        qm_free(&r);
    }
}
/* avalia o texto inteiro; err (>= 200 bytes) sai vazio quando da certo. vn/vv: variaveis do chamador (nv ate 4) */
static QMat q_eval(const char *text, char *err, const char *const *vn, const double *vv, int nv) {
    QExpr e; memset(&e, 0, sizeof e); e.s = text; e.nv = nv < 4 ? nv : 4;
    for (int i = 0; i < e.nv; i++) { e.vn[i] = vn[i]; e.vv[i] = vv[i]; }
    QMat m = qe_expr(&e); qe_ws(&e);
    if (!e.err[0] && *e.s) qe_fail(&e, "unexpected \"%.12s\"", e.s);
    snprintf(err, 200, "%s", e.err);
    return m;
}
/* escalar real de uma expressao (ex. "pi/4"); *ok = 0 se falhar */
static double q_eval_real(const char *text, int *ok) {
    char err[200]; QMat m = q_eval(text, err, NULL, NULL, 0);
    const double v = (m.r == 1 && m.c == 1) ? q_re(m.a[0]) : 0;
    *ok = !err[0] && m.r == 1 && m.c == 1;
    qm_free(&m);
    return v;
}
