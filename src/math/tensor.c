/* ---------- math/tensor.c: tensores e geometria diferencial basica ----------
 * A partir de uma metrica simbolica g_ij nas coordenadas dadas: metrica inversa, simbolos de Christoffel, tensor de Riemann,
 * Ricci, curvatura escalar (e a gaussiana em 2D), equacoes das geodesicas. Componente que nao simplifica a zero mas some em
 * todos os pontos de teste e tratada como zero (avisado). E einsum numerico para contracoes de tensores dados como listas. */

static int g_xt_numzero;
static XE *xt_s(XE *e) {
    XE *s = xe_simplify(e);
    if (!xe_is0(s) && s->k != XE_NUM && xe_numzero(s)) { g_xt_numzero++; return xe_int(0); }
    return s;
}
static void xo_curvature(void) {
    XJ *cj = xa("coords"), *gj = xa("metric");
    if (!cj || cj->t != XJ_ARR || cj->n < 1) xm_fail("coords must be a list of coordinate names, like [\"r\", \"theta\"].");
    const int n = cj->n;
    if (n > 6) xm_fail("at most 6 coordinates.");
    const char *x[6]; for (int i = 0; i < n; i++) { x[i] = xj_text(cj->v[i]); if (!x[i]) xm_fail("coords[%d] is not a name.", i); }
    XE *g[6][6];
    if (!gj || gj->t != XJ_ARR) xm_fail("metric must be an n x n list of expressions, or a list of n diagonal entries.");
    if (gj->n == n && gj->v[0]->t != XJ_ARR) {
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) g[i][j] = i == j ? xe_parse(xj_text(gj->v[i]) ? xj_text(gj->v[i]) : "", "metric") : xe_int(0);
    } else {
        if (gj->n != n) xm_fail("metric must have %d rows.", n);
        for (int i = 0; i < n; i++) { if (gj->v[i]->t != XJ_ARR || gj->v[i]->n != n) xm_fail("metric row %d must have %d entries.", i + 1, n); for (int j = 0; j < n; j++) { const char *t = xj_text(gj->v[i]->v[j]); g[i][j] = xe_parse(t ? t : "", "metric"); } }
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (!xe_numzero(xe_sub(g[i][j], g[j][i]))) xm_fail("the metric is not symmetric (g[%d][%d] != g[%d][%d]).", i + 1, j + 1, j + 1, i + 1);
    }
    g_xt_numzero = 0;
    xm_stage("curvature", "Use a simpler metric or fewer coordinates.");
    /* inversa: diagonal direta; senao Gauss-Jordan simbolico */
    XE *gi[6][6]; int diag = 1;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j && !xe_is0(g[i][j])) diag = 0;
    if (diag) { for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) gi[i][j] = i == j ? xt_s(xe_powi(g[i][i], -1)) : xe_int(0); }
    else {
        XE *A[6][12];
        for (int i = 0; i < n; i++) for (int j = 0; j < 2 * n; j++) A[i][j] = j < n ? g[i][j] : xe_int(j - n == i);
        for (int c = 0; c < n; c++) {
            int p = -1; for (int r = c; r < n; r++) if (!xe_numzero(A[r][c])) { p = r; break; }
            if (p < 0) xm_fail("the metric is degenerate (determinant zero).");
            if (p != c) for (int j = 0; j < 2 * n; j++) { XE *t = A[p][j]; A[p][j] = A[c][j]; A[c][j] = t; }
            XE *iv = xe_powi(A[c][c], -1); for (int j = 0; j < 2 * n; j++) A[c][j] = xt_s(xe_mul2(A[c][j], iv));
            for (int r = 0; r < n; r++) { if (r == c || xe_is0(A[r][c])) continue; XE *f = A[r][c]; for (int j = 0; j < 2 * n; j++) A[r][j] = xt_s(xe_sub(A[r][j], xe_mul2(f, A[c][j]))); }
        }
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) gi[i][j] = A[i][n + j];
    }
    /* derivadas da metrica */
    XE *dg[6][6][6]; for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) dg[k][i][j] = xe_diff(g[i][j], x[k]);
    XE *G[6][6][6];
    for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = i; j < n; j++) {
        XE *s = xe_int(0);
        for (int l = 0; l < n; l++) { if (xe_is0(gi[k][l])) continue; s = xe_add2(s, xe_mul2(gi[k][l], xe_add2(xe_add2(dg[i][l][j], dg[j][l][i]), xe_neg(dg[l][i][j])))); }
        G[k][i][j] = G[k][j][i] = xt_s(xe_mul2(xe_frac(1, 2), s));
        xm_tick();
    }
    xm_ps("Christoffel symbols Gamma^k_ij (nonzero, i <= j):\n"); int any = 0;
    for (int k = 0; k < n; k++) for (int i = 0; i < n; i++) for (int j = i; j < n; j++) if (!xe_is0(G[k][i][j])) { xm_p("  Gamma^%s_%s%s = ", x[k], x[i], x[j]); xm_put_e(G[k][i][j]); xm_ps("\n"); any = 1; }
    if (!any) xm_ps("  all zero\n");
    /* Riemann R^r_smn = d_m G^r_ns - d_n G^r_ms + G^r_ml G^l_ns - G^r_nl G^l_ms */
    XE *R[6][6][6][6]; int nzR = 0;
    for (int r = 0; r < n; r++) for (int s = 0; s < n; s++) for (int m = 0; m < n; m++) for (int q = 0; q < n; q++) R[r][s][m][q] = xe_int(0);
    for (int r = 0; r < n; r++) for (int s = 0; s < n; s++) for (int m = 0; m < n; m++) for (int q = m + 1; q < n; q++) {
        XE *e = xe_sub(xe_diff(G[r][q][s], x[m]), xe_diff(G[r][m][s], x[q]));
        for (int l = 0; l < n; l++) e = xe_add2(e, xe_sub(xe_mul2(G[r][m][l], G[l][q][s]), xe_mul2(G[r][q][l], G[l][m][s])));
        e = xt_s(e); R[r][s][m][q] = e; R[r][s][q][m] = xe_neg(e);
        if (!xe_is0(e)) nzR++;
        xm_tick();
    }
    xm_p("Riemann tensor R^r_smn: %d independent nonzero component%s (m < n)%s\n", nzR, nzR == 1 ? "" : "s", nzR ? ":" : "");
    int shown = 0;
    for (int r = 0; r < n && shown < 24; r++) for (int s = 0; s < n && shown < 24; s++) for (int m = 0; m < n && shown < 24; m++) for (int q = m + 1; q < n && shown < 24; q++)
        if (!xe_is0(R[r][s][m][q])) { xm_p("  R^%s_%s%s%s = ", x[r], x[s], x[m], x[q]); xm_put_e(R[r][s][m][q]); xm_ps("\n"); shown++; }
    /* Ricci R_sq = R^m_smq */
    XE *Ric[6][6]; int nzRic = 0;
    for (int s = 0; s < n; s++) for (int q = s; q < n; q++) { XE *e = xe_int(0); for (int m = 0; m < n; m++) e = xe_add2(e, R[m][s][m][q]); Ric[s][q] = Ric[q][s] = xt_s(e); if (!xe_is0(Ric[s][q])) nzRic++; }
    if (!nzRic) xm_ps("Ricci tensor: all components zero (Ricci-flat)\n");
    else { xm_ps("Ricci tensor R_ij (nonzero, i <= j):\n"); for (int s = 0; s < n; s++) for (int q = s; q < n; q++) if (!xe_is0(Ric[s][q])) { xm_p("  R_%s%s = ", x[s], x[q]); xm_put_e(Ric[s][q]); xm_ps("\n"); } }
    XE *Rs = xe_int(0); for (int s = 0; s < n; s++) for (int q = 0; q < n; q++) if (!xe_is0(gi[s][q])) Rs = xe_add2(Rs, xe_mul2(gi[s][q], Ric[s][q]));
    Rs = xt_s(Rs);
    xm_ps("scalar curvature R = "); xm_put_e(Rs); xm_ps("\n");
    if (n == 2) { xm_ps("Gaussian curvature K = R/2 = "); xm_put_e(xt_s(xe_mul2(xe_frac(1, 2), Rs))); xm_ps("\n"); }
    if (!nzR) xm_ps("the space is flat (Riemann tensor zero)\n");
    if (xa_flag("geodesics")) {
        xm_ps("geodesic equations (dots are derivatives in the affine parameter):\n");
        for (int k = 0; k < n; k++) {
            XmS s = {0}; xs_printf(&s, "  %s'' ", x[k]);
            for (int i = 0; i < n; i++) for (int j = i; j < n; j++) if (!xe_is0(G[k][i][j])) { char *c = xe_str(xe_mul2(xe_int(i == j ? 1 : 2), G[k][i][j])); xs_printf(&s, "+ (%s)*%s'*%s' ", c, x[i], x[j]); }
            xs_puts(&s, "= 0\n"); xm_ps(xs_str(&s));
        }
    }
    if (g_xt_numzero) xm_p("(%d component%s simplified to zero by numeric check at random points, not by a symbolic proof)\n", g_xt_numzero, g_xt_numzero == 1 ? "" : "s");
}
/* ---- einsum numerico ---- */
typedef struct { int rank, shape[8]; double *v; int size; } XTen;
static void xt_shape(XJ *j, XTen *T, int depth) {
    if (j->t != XJ_ARR) return;
    if (depth >= 8) xm_fail("tensor rank above 8.");
    if (depth >= T->rank) { T->rank = depth + 1; T->shape[depth] = j->n; }
    else if (T->shape[depth] != j->n) xm_fail("ragged tensor: lists at depth %d have different lengths.", depth + 1);
    if (j->n) xt_shape(j->v[0], T, depth + 1);
}
static void xt_fill(XJ *j, XTen *T, int depth, int *pos) {
    if (depth == T->rank) { const char *t = xj_text(j); if (!t) xm_fail("tensor entries must be numbers."); T->v[(*pos)++] = strtod(t, NULL); return; }
    if (j->t != XJ_ARR || j->n != T->shape[depth]) xm_fail("ragged tensor.");
    for (int i = 0; i < j->n; i++) xt_fill(j->v[i], T, depth + 1, pos);
}
static void xt_put(const double *v, const int *shape, int rank, int depth, long *pos) {
    if (depth == rank) { xm_p("%.12g", v[(*pos)++]); return; }
    xm_ps("[");
    for (int i = 0; i < shape[depth]; i++) { if (i) xm_ps(", "); xt_put(v, shape, rank, depth + 1, pos); }
    xm_ps("]");
}
static void xo_einsum(void) {
    const char *spec = xa_need("spec", "the index specification, like \"ij,jk->ik\"");
    XJ *tj = xa("tensors");
    if (!tj || tj->t != XJ_ARR || !tj->n) xm_fail("tensors must be a list of tensors (nested lists of numbers).");
    const int nt = tj->n;
    if (nt > 8) xm_fail("at most 8 tensors.");
    XTen T[8]; char idx[8][9]; int ni = 0; char letters[27]; int dim[26]; for (int i = 0; i < 26; i++) dim[i] = -1;
    const char *arrow = strstr(spec, "->");
    char in[256]; snprintf(in, sizeof in, "%.*s", arrow ? (int)(arrow - spec) : (int)strlen(spec), spec);
    char *save = NULL, *tok = strtok_r(in, ",", &save);
    for (int t = 0; t < nt; t++) {
        if (!tok) xm_fail("spec has fewer index groups than tensors.");
        int k = 0; for (const char *p = tok; *p; p++) { if (*p == ' ') continue; if (*p < 'a' || *p > 'z') xm_fail("indices must be letters a-z."); if (k >= 8) xm_fail("rank above 8."); idx[t][k++] = *p; } idx[t][k] = 0;
        memset(&T[t], 0, sizeof T[t]); xt_shape(tj->v[t], &T[t], 0);
        if (tj->v[t]->t != XJ_ARR) T[t].rank = 0;
        if (T[t].rank != k) xm_fail("tensor %d has rank %d but its indices \"%s\" have %d letters.", t + 1, T[t].rank, idx[t], k);
        T[t].size = 1; for (int d = 0; d < k; d++) T[t].size *= T[t].shape[d];
        if (T[t].size > 10000000) xm_fail("tensor too large.");
        T[t].v = (double *)xm_alloc(sizeof(double) * (size_t)(T[t].size ? T[t].size : 1)); int pos = 0; xt_fill(tj->v[t], &T[t], 0, &pos);
        for (int d = 0; d < k; d++) { const int L = idx[t][d] - 'a'; if (dim[L] < 0) { dim[L] = T[t].shape[d]; letters[ni++] = idx[t][d]; } else if (dim[L] != T[t].shape[d]) xm_fail("index %c has sizes %d and %d.", idx[t][d], dim[L], T[t].shape[d]); }
        tok = strtok_r(NULL, ",", &save);
    }
    /* saida: dada, ou letras que aparecem uma vez em ordem alfabetica */
    char out[9]; int no = 0;
    if (arrow) { for (const char *p = arrow + 2; *p; p++) { if (*p == ' ') continue; if (*p < 'a' || *p > 'z' || dim[*p - 'a'] < 0) xm_fail("output index %c does not appear in the inputs.", *p); if (no >= 8) xm_fail("output rank above 8."); out[no++] = *p; } }
    else for (int L = 0; L < 26; L++) { int c = 0; for (int t = 0; t < nt; t++) for (const char *p = idx[t]; *p; p++) c += *p - 'a' == L; if (c == 1) out[no++] = (char)('a' + L); }
    out[no] = 0;
    long osize = 1; int oshape[8]; for (int d = 0; d < no; d++) { oshape[d] = dim[out[d] - 'a']; osize *= oshape[d]; }
    double *res = (double *)xm_alloc(sizeof(double) * (size_t)(osize ? osize : 1));
    long total = 1; for (int i = 0; i < ni; i++) { total *= dim[letters[i] - 'a']; if (total > 2000000000L) xm_fail("the contraction has too many terms."); }
    int val[26] = {0};
    for (long it = 0; it < total; it++) {
        long r = it; for (int i = ni - 1; i >= 0; i--) { const int L = letters[i] - 'a'; val[L] = (int)(r % dim[L]); r /= dim[L]; }
        double prod = 1;
        for (int t = 0; t < nt && prod != 0; t++) { long off = 0; for (int d = 0; d < T[t].rank; d++) off = off * T[t].shape[d] + val[idx[t][d] - 'a']; prod *= T[t].v[off]; }
        long o = 0; for (int d = 0; d < no; d++) o = o * oshape[d] + val[out[d] - 'a'];
        res[o] += prod;
        if ((it & 65535) == 0) xm_tick();
    }
    long pos = 0; xm_p("result (%s): ", no ? out : "scalar"); xt_put(res, oshape, no, 0, &pos); xm_ps("\n");
}

#define XM_OPS_TENSOR \
    {"curvature", "geometry", "coords [names], metric [[exprs]] or [diagonal], geodesics?", "Christoffel symbols, Riemann, Ricci, scalar (and Gaussian) curvature, geodesic equations", xo_curvature}, \
    {"einsum", "geometry", "spec (\"ij,jk->ik\"), tensors [nested lists]", "numeric tensor contraction in Einstein notation", xo_einsum},
#define XM_TESTS_TENSOR \
    {"{\"op\":\"curvature\",\"coords\":[\"theta\",\"phi\"],\"metric\":[\"1\",\"sin(theta)^2\"],\"geodesics\":true}", "phi'' + (2*cos(theta)/sin(theta))*theta'*phi' = 0"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"theta\",\"phi\"],\"metric\":[\"r^2\",\"r^2*sin(theta)^2\"]}", "scalar curvature R = 2/r^2"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"theta\",\"phi\"],\"metric\":[\"r^2\",\"r^2*sin(theta)^2\"]}", "Gamma^theta_phiphi = -sin(theta)*cos(theta)"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"r\",\"t\"],\"metric\":[\"1\",\"r^2\"]}", "the space is flat"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"x\",\"y\"],\"metric\":[\"1/y^2\",\"1/y^2\"]}", "Gaussian curvature K = R/2 = -1"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"t\",\"r\",\"theta\",\"phi\"],\"metric\":[\"-(1-2*M/r)\",\"1/(1-2*M/r)\",\"r^2\",\"r^2*sin(theta)^2\"]}", "Ricci tensor: all components zero (Ricci-flat)"}, \
    {"{\"op\":\"curvature\",\"coords\":[\"u\",\"v\"],\"metric\":[[\"1\",\"0\"],[\"0\",\"cosh(u)^2\"]]}", "Gaussian curvature K = R/2 = -1"}, \
    {"{\"op\":\"einsum\",\"spec\":\"ij,jk->ik\",\"tensors\":[[[1,2],[3,4]],[[5,6],[7,8]]]}", "[[19, 22], [43, 50]]"}, \
    {"{\"op\":\"einsum\",\"spec\":\"ii\",\"tensors\":[[[1,2],[3,4]]]}", "result (scalar): 5"}, \
    {"{\"op\":\"einsum\",\"spec\":\"i,i->\",\"tensors\":[[1,2,3],[4,5,6]]}", "32"},
