/* ---------- math/codes.c: teoria da informacao e codigos corretores ----------
 * Entropia (Shannon, Renyi-2, min-entropia, divergencia KL), capacidade de canal (BSC, BEC, AWGN em forma fechada; canal discreto
 * qualquer por Blahut-Arimoto), codigo de Huffman, Hamming(2^r - 1), Reed-Solomon sobre GF(2^m) ou GF(p) (Berlekamp-Massey,
 * Chien, Forney), BCH binario (gerador pelas classes ciclotomicas, decodificacao algebrica) e LDPC (soma-produto num grafo dado).
 * Cada decodificacao confere o resultado pelas sindromes. */

static double xi_log2(double x) { return log(x) / log(2.0); }
static double xi_h2(double p) { return p <= 0 || p >= 1 ? 0 : -p * xi_log2(p) - (1 - p) * xi_log2(1 - p); }
static void xo_entropy(void) {
    int n = 0; double *p = xj_dvec(xa("p"), &n);
    const char *text = xa_str("text", NULL);
    if (!p && text) {
        long cnt[256] = {0}; long tot = 0; for (const unsigned char *s = (const unsigned char *)text; *s; s++) { cnt[*s]++; tot++; }
        if (!tot) xm_fail("text is empty.");
        p = (double *)xm_alloc(sizeof(double) * 256); for (int i = 0; i < 256; i++) if (cnt[i]) p[n++] = (double)cnt[i] / (double)tot;
        xm_p("%ld symbols, %d distinct\n", tot, n);
    }
    if (!p || n < 1) xm_fail("pass p (a list of probabilities or counts) or text.");
    double s = 0; for (int i = 0; i < n; i++) { if (p[i] < 0) xm_fail("p has a negative entry."); s += p[i]; }
    if (s <= 0) xm_fail("p sums to zero.");
    if (fabs(s - 1) > 1e-9) xm_p("(p normalized: it summed to %.10g)\n", s);
    double H = 0, c2 = 0, mx = 0; for (int i = 0; i < n; i++) { p[i] /= s; if (p[i] > 0) H -= p[i] * xi_log2(p[i]); c2 += p[i] * p[i]; if (p[i] > mx) mx = p[i]; }
    xm_p("Shannon entropy H = %.12g bits (%.12g nats)\nRenyi-2 (collision) entropy = %.12g bits\nmin-entropy = %.12g bits\nmaximum for %d outcomes = %.12g bits\n", H, H * log(2.0), -xi_log2(c2), -xi_log2(mx), n, xi_log2((double)n));
    int nq = 0; double *q = xj_dvec(xa("q"), &nq);
    if (q) {
        if (nq != n) xm_fail("q must have the same length as p.");
        double sq = 0; for (int i = 0; i < n; i++) sq += q[i];
        double kl = 0, ce = 0; int inf = 0;
        for (int i = 0; i < n; i++) { const double qi = q[i] / sq; if (p[i] > 0) { if (qi <= 0) inf = 1; else { kl += p[i] * xi_log2(p[i] / qi); ce -= p[i] * xi_log2(qi); } } }
        if (inf) xm_ps("KL divergence D(p||q) = +inf (q is 0 where p is not)\n"); else xm_p("KL divergence D(p||q) = %.12g bits\ncross-entropy H(p,q) = %.12g bits\n", kl, ce);
    }
}
static void xo_capacity(void) {
    const char *ch = xa_str("channel", NULL);
    if (ch && !strcmp(ch, "bsc")) { const double p = xa_num("p", -1); if (p < 0 || p > 1) xm_fail("bsc needs p in [0, 1]."); xm_p("BSC capacity = 1 - H(p) = %.12g bits per use\n", 1 - xi_h2(p)); return; }
    if (ch && !strcmp(ch, "bec")) { const double e = xa_num("e", xa_num("p", -1)); if (e < 0 || e > 1) xm_fail("bec needs e in [0, 1]."); xm_p("BEC capacity = 1 - e = %.12g bits per use\n", 1 - e); return; }
    if (ch && !strcmp(ch, "awgn")) {
        double snr = xa_num("snr", -1); const double db = xa_num("snr_db", NAN);
        if (xm_finite(db)) snr = pow(10.0, db / 10);
        if (snr < 0) xm_fail("awgn needs snr (linear) or snr_db.");
        xm_p("AWGN capacity = 1/2 log2(1 + SNR) = %.12g bits per real dimension (%.12g per complex sample)\n", 0.5 * xi_log2(1 + snr), xi_log2(1 + snr));
        const double bw = xa_num("bandwidth", 0); if (bw > 0) xm_p("with bandwidth %.6g Hz: C = B log2(1 + SNR) = %.12g bit/s\n", bw, bw * xi_log2(1 + snr));
        return;
    }
    XJ *m = xa("matrix");
    if (!m || m->t != XJ_ARR || !m->n) xm_fail("pass channel (bsc with p, bec with e, awgn with snr) or matrix (rows: input symbols, columns: output probabilities).");
    const int nx = m->n; int ny = 0; double *W = NULL;
    for (int i = 0; i < nx; i++) { int k = 0; double *r = xj_dvec(m->v[i], &k); if (!r || (i && k != ny)) xm_fail("matrix rows must be lists of the same length."); if (!i) { ny = k; W = (double *)xm_alloc(sizeof(double) * (size_t)(nx * ny)); } double s = 0; for (int j = 0; j < k; j++) s += r[j]; for (int j = 0; j < k; j++) W[i * ny + j] = r[j] / s; }
    /* Blahut-Arimoto */
    double *px = (double *)xm_alloc(sizeof(double) * (size_t)nx), *qy = (double *)xm_alloc(sizeof(double) * (size_t)ny), *c = (double *)xm_alloc(sizeof(double) * (size_t)nx);
    for (int i = 0; i < nx; i++) px[i] = 1.0 / nx;
    double lo = 0, hi = 0; int it;
    for (it = 0; it < 100000; it++) {
        for (int j = 0; j < ny; j++) { qy[j] = 0; for (int i = 0; i < nx; i++) qy[j] += px[i] * W[i * ny + j]; }
        double s = 0, mx = -1e300;
        for (int i = 0; i < nx; i++) { double d = 0; for (int j = 0; j < ny; j++) if (W[i * ny + j] > 0) d += W[i * ny + j] * log(W[i * ny + j] / qy[j]); c[i] = exp(d); s += px[i] * c[i]; if (d > mx) mx = d; }
        lo = log(s); hi = mx;
        if (hi - lo < 1e-12) break;
        for (int i = 0; i < nx; i++) px[i] = px[i] * c[i] / s;
        if ((it & 63) == 0) xm_tick();
    }
    xm_p("capacity = %.10g bits per use (Blahut-Arimoto, %d iterations, bound gap %.1e)\noptimal input distribution: [", lo / log(2.0), it, (hi - lo) / log(2.0));
    for (int i = 0; i < nx; i++) xm_p("%s%.6g", i ? ", " : "", px[i]);
    xm_ps("]\n");
}
/* ---- Huffman ---- */
static void xo_huffman(void) {
    const char *text = xa_str("text", NULL); int n = 0; XJ *fj = xa("freq"); if (!fj) fj = xa("p"); double *w = fj ? xj_dvec(fj, &n) : NULL;
    char sym[256][16]; long cnt[256] = {0};
    if (text) {
        n = 0; for (const unsigned char *s = (const unsigned char *)text; *s; s++) cnt[*s]++;
        w = (double *)xm_alloc(sizeof(double) * 256);
        for (int i = 0; i < 256; i++) if (cnt[i]) { if (i > 32 && i < 127) snprintf(sym[n], 16, "'%c'", i); else snprintf(sym[n], 16, "0x%02x", i); w[n++] = (double)cnt[i]; }
    } else { if (!w) xm_fail("pass text, or freq (a list of frequencies or probabilities)."); if (n > 256) xm_fail("at most 256 symbols."); for (int i = 0; i < n; i++) snprintf(sym[i], 16, "s%d", i); }
    if (n < 1) xm_fail("no symbols.");
    /* arvore por selecao dos dois menores (n <= 256) */
    double *wt = (double *)xm_alloc(sizeof(double) * (size_t)(2 * n)); int *par = (int *)xm_alloc(sizeof(int) * (size_t)(2 * n)), *bit = (int *)xm_alloc(sizeof(int) * (size_t)(2 * n)); char *alive = (char *)xm_alloc((size_t)(2 * n));
    for (int i = 0; i < n; i++) { wt[i] = w[i]; alive[i] = 1; par[i] = -1; }
    int nn = n;
    for (int step = 0; step < n - 1; step++) {
        int a = -1, b = -1;
        for (int i = 0; i < nn; i++) if (alive[i]) { if (a < 0 || wt[i] < wt[a]) { b = a; a = i; } else if (b < 0 || wt[i] < wt[b]) b = i; }
        wt[nn] = wt[a] + wt[b]; alive[nn] = 1; par[nn] = -1; alive[a] = alive[b] = 0; par[a] = nn; par[b] = nn; bit[a] = 0; bit[b] = 1; nn++;
    }
    double tot = 0, H = 0, L = 0; for (int i = 0; i < n; i++) tot += w[i];
    for (int i = 0; i < n; i++) {
        char code[300]; int len = 0; for (int k = i; par[k] >= 0; k = par[k]) code[len++] = (char)('0' + bit[k]);
        if (n == 1) code[len++] = '0';
        for (int a2 = 0, b2 = len - 1; a2 < b2; a2++, b2--) { char t = code[a2]; code[a2] = code[b2]; code[b2] = t; }
        code[len] = 0;
        const double p = w[i] / tot; H -= p > 0 ? p * xi_log2(p) : 0; L += p * len;
        xm_p("%s  weight %.6g  code %s\n", sym[i], w[i], code);
    }
    xm_p("average length = %.10g bits/symbol, entropy = %.10g bits/symbol, efficiency = %.6g%%\n", L, H, L > 0 ? 100 * H / L : 100);
    if (text) xm_p("encoded size = %.0f bits (vs %ld bits at 8 bits/symbol)\n", L * tot, (long)tot * 8);
}
/* ---- Hamming(2^r - 1, 2^r - 1 - r), paridade nas posicoes potencia de 2 ---- */
static char *xc_bits_arg(const char *key, int *n) {
    const char *s = xa_str(key, NULL); if (!s) return NULL;
    char *b = (char *)xm_alloc(strlen(s) + 1); int m = 0;
    for (const char *p = s; *p; p++) { if (*p == '0' || *p == '1') b[m++] = (char)(*p - '0'); else if (!isspace((unsigned char)*p) && *p != ',') xm_fail("%s must be a string of 0 and 1.", key); }
    *n = m; return b;
}
static void xo_hamming(void) {
    int nd = 0, nr = 0; char *d = xc_bits_arg("data", &nd), *r = xc_bits_arg("received", &nr);
    if (d) {
        int rr = 2; while ((1 << rr) - 1 - rr < nd) rr++;
        const int n = (1 << rr) - 1, k = n - rr;
        if (nd != k) xm_p("(data padded with zeros to %d bits for Hamming(%d,%d))\n", k, n, k);
        char *c = (char *)xm_alloc((size_t)n + 1); int di = 0;
        for (int pos = 1; pos <= n; pos++) if (pos & (pos - 1)) { c[pos - 1] = di < nd ? d[di] : 0; di++; }
        for (int pb = 0; pb < rr; pb++) { int par = 0; for (int pos = 1; pos <= n; pos++) if ((pos >> pb & 1) && (pos & (pos - 1))) par ^= c[pos - 1]; c[(1 << pb) - 1] = (char)par; }
        xm_p("Hamming(%d,%d) codeword: ", n, k); for (int i = 0; i < n; i++) xm_p("%d", c[i]); xm_ps("\n(parity bits at positions 1, 2, 4, ...)\n"); return;
    }
    if (!r) xm_fail("pass data (bits to encode) or received (a codeword to decode).");
    int rr = 2; while ((1 << rr) - 1 < nr) rr++;
    if ((1 << rr) - 1 != nr) xm_fail("received must have length 2^r - 1 (7, 15, 31, ...).");
    int syn = 0; for (int pos = 1; pos <= nr; pos++) if (r[pos - 1]) syn ^= pos;
    if (syn) { r[syn - 1] ^= 1; xm_p("syndrome = %d: single error at position %d, corrected\n", syn, syn); } else xm_ps("syndrome = 0: no error detected\n");
    xm_ps("codeword: "); for (int i = 0; i < nr; i++) xm_p("%d", r[i]);
    xm_ps("\ndata: "); for (int pos = 1; pos <= nr; pos++) if (pos & (pos - 1)) xm_p("%d", r[pos - 1]); xm_ps("\n");
}
/* ---- corpo pequeno por tabelas (GF(2^m) com m <= 16, ou GF(p) com p primo < 2^16) ---- */
typedef struct { int q, ch2, p; int *lg, *ex; uint32_t poly; } XFd;
static int xfd_add(const XFd *F, int a, int b) { return F->ch2 ? a ^ b : (a + b) % F->p; }
static int xfd_sub(const XFd *F, int a, int b) { return F->ch2 ? a ^ b : (a - b + F->p) % F->p; }
static int xfd_mul(const XFd *F, int a, int b) { if (!a || !b) return 0; return F->ex[(F->lg[a] + F->lg[b]) % (F->q - 1)]; }
static int xfd_inv(const XFd *F, int a) { if (!a) xm_fail("division by zero in the field."); return F->ex[(F->q - 1 - F->lg[a]) % (F->q - 1)]; }
static int xfd_pow_a(const XFd *F, long long e) { long long m = e % (F->q - 1); if (m < 0) m += F->q - 1; return F->ex[m]; }
static void xfd_make(XFd *F, int m, int p, uint32_t poly) {
    memset(F, 0, sizeof *F);
    if (m) {
        if (m < 2 || m > 16) xm_fail("m must be 2..16 for GF(2^m).");
        F->ch2 = 1; F->q = 1 << m;
        if (!poly) { g_xp = 2; XpP f = xpp_find_irreducible(m, 1); for (int i = 0; i <= f.d; i++) if (f.c[i]) poly |= 1u << i; }
        F->poly = poly;
        F->lg = (int *)xm_alloc(sizeof(int) * (size_t)F->q); F->ex = (int *)xm_alloc(sizeof(int) * (size_t)F->q);
        int x = 1; for (int i = 0; i < F->q - 1; i++) { F->ex[i] = x; if (F->lg[x] && i) xm_fail("the field polynomial 0x%x is not primitive for GF(2^%d).", poly, m); F->lg[x] = i; x <<= 1; if (x & F->q) x ^= (int)poly; }
        F->ex[F->q - 1] = 1;
    } else {
        if (p < 3 || p > 65537 || !xm_isprime64((uint64_t)p)) xm_fail("p must be a prime 3..65537.");
        F->p = p; F->q = p;
        F->lg = (int *)xm_alloc(sizeof(int) * (size_t)p); F->ex = (int *)xm_alloc(sizeof(int) * (size_t)p);
        /* raiz primitiva */
        for (int g = 2; g < p; g++) {
            int x = 1, ok = 1; memset(F->lg, 0, sizeof(int) * (size_t)p);
            for (int i = 0; i < p - 1; i++) { if (i && x == 1) { ok = 0; break; } F->ex[i] = x; F->lg[x] = i; x = (int)((long long)x * g % p); }
            if (ok) break;
        }
        F->ex[p - 1] = 1;
    }
}
/* polinomio como vetor de coeficientes c[0] + c[1] x + ... */
static int xfp_eval(const XFd *F, const int *c, int n, int x) { int r = 0; for (int i = n - 1; i >= 0; i--) r = xfd_add(F, xfd_mul(F, r, x), c[i]); return r; }
/* Berlekamp-Massey: S[0..2t-1] -> Lambda (grau L) */
static int xfd_bm(const XFd *F, const int *S, int n2t, int *Lam) {
    int *C = (int *)xm_alloc(sizeof(int) * (size_t)(n2t + 2)), *B = (int *)xm_alloc(sizeof(int) * (size_t)(n2t + 2)), *T = (int *)xm_alloc(sizeof(int) * (size_t)(n2t + 2));
    C[0] = B[0] = 1; int L = 0, m = 1, b = 1;
    for (int nn = 0; nn < n2t; nn++) {
        int d = S[nn]; for (int i = 1; i <= L; i++) d = xfd_add(F, d, xfd_mul(F, C[i], S[nn - i]));
        if (!d) { m++; continue; }
        const int coef = xfd_mul(F, d, xfd_inv(F, b));
        memcpy(T, C, sizeof(int) * (size_t)(n2t + 2));
        for (int i = 0; i + m <= n2t; i++) C[i + m] = xfd_sub(F, C[i + m], xfd_mul(F, coef, B[i]));
        if (2 * L <= nn) { L = nn + 1 - L; memcpy(B, T, sizeof(int) * (size_t)(n2t + 2)); b = d; m = 1; } else m++;
    }
    memcpy(Lam, C, sizeof(int) * (size_t)(n2t + 1));
    return L;
}
static int *xc_ints_arg(const char *key, int *n) {
    XJ *j = xa(key); if (!j) return NULL;
    if (j->t != XJ_ARR) xm_fail("%s must be a list of integers.", key);
    int *a = (int *)xm_alloc(sizeof(int) * (size_t)(j->n + 1));
    for (int i = 0; i < j->n; i++) { const char *t = xj_text(j->v[i]); if (!t) xm_fail("%s[%d] is not a number.", key, i); a[i] = (int)strtol(t, NULL, 0); }
    *n = j->n; return a;
}
static void xc_field_args(XFd *F) {
    const long long p = xa_int("p", 0), m = xa_int("m", p ? 0 : 8);
    const char *ps = xa_str("poly", NULL); uint32_t poly = ps ? (uint32_t)strtoul(ps, NULL, 0) : 0;
    if (!p && m == 8 && !poly) poly = 0x11d;
    xfd_make(F, p ? 0 : (int)m, (int)p, poly);
}
static void xc_put_ints(const int *a, int n) { xm_ps("["); for (int i = 0; i < n; i++) xm_p("%s%d", i ? ", " : "", a[i]); xm_ps("]"); }
/* sindromes S_j = r(alpha^j), j = 1..2t; palavra cw[i] e o coeficiente de x^(n-1-i) */
static int xc_syndromes(const XFd *F, const int *cw, int n, int nsyn, int *S) {
    int nz = 0;
    for (int j = 0; j < nsyn; j++) { const int a = xfd_pow_a(F, j + 1); int r = 0; for (int i = 0; i < n; i++) r = xfd_add(F, xfd_mul(F, r, a), cw[i]); S[j] = r; if (r) nz = 1; }
    return nz;
}
/* corrige cw no lugar; devolve numero de erros corrigidos, -1 se nao decodifica */
static int xc_rs_decode(const XFd *F, int *cw, int n, int nsyn, int binary) {
    int *S = (int *)xm_alloc(sizeof(int) * (size_t)nsyn);
    if (!xc_syndromes(F, cw, n, nsyn, S)) return 0;
    int *Lam = (int *)xm_alloc(sizeof(int) * (size_t)(nsyn + 1)); const int L = xfd_bm(F, S, nsyn, Lam);
    if (2 * L > nsyn) return -1;
    /* Omega = S(x) Lambda(x) mod x^nsyn */
    int *Om = (int *)xm_alloc(sizeof(int) * (size_t)nsyn);
    for (int i = 0; i < nsyn; i++) { int s = 0; for (int k = 0; k <= i && k <= L; k++) s = xfd_add(F, s, xfd_mul(F, Lam[k], S[i - k])); Om[i] = s; }
    int found = 0;
    for (int i = 0; i < n; i++) {
        const int e = n - 1 - i;                 /* expoente da posicao */
        const int Xinv = xfd_pow_a(F, -(long long)e);
        if (xfp_eval(F, Lam, L + 1, Xinv)) continue;
        found++;
        if (binary) { cw[i] ^= 1; continue; }
        /* Forney (raizes alpha^1..): e = -Omega(X^-1) / Lambda'(X^-1) */
        int dl = 0; for (int k = 1; k <= L; k += 1) { if (F->ch2 && !(k & 1)) continue; int term = xfd_mul(F, Lam[k], xfd_pow_a(F, (long long)(k - 1) * (-(long long)e))); if (!F->ch2) { int kk = k % F->p; term = xfd_mul(F, term, kk); } dl = xfd_add(F, dl, term); }
        if (!dl) return -1;
        int val = xfd_mul(F, xfp_eval(F, Om, nsyn, Xinv), xfd_inv(F, dl));
        val = xfd_sub(F, 0, val);
        cw[i] = xfd_sub(F, cw[i], val);
    }
    if (found != L) return -1;
    if (xc_syndromes(F, cw, n, nsyn, S)) return -1;
    return found;
}
static void xo_reed_solomon(void) {
    XFd F; xc_field_args(&F);
    const long long n = xa_int("n", F.q - 1), k = xa_int("k", -1);
    if (n < 2 || n > F.q - 1) xm_fail("n must be 2..%d (q - 1) for this field.", F.q - 1);
    if (k < 1 || k >= n) xm_fail("k (message length) must be 1..n-1.");
    const int nsyn = (int)(n - k);
    xm_p("Reed-Solomon RS(%lld,%lld) over GF(%d)%s, corrects up to %d symbol errors\n", n, k, F.q, F.ch2 ? "" : " (prime field)", nsyn / 2);
    int nm = 0, nr = 0; int *msg = xc_ints_arg("message", &nm), *rec = xc_ints_arg("received", &nr);
    if (msg) {
        if (nm != k) xm_fail("message must have k = %lld symbols.", k);
        for (int i = 0; i < nm; i++) if (msg[i] < 0 || msg[i] >= F.q) xm_fail("message symbols must be 0..%d.", F.q - 1);
        /* g = prod (x - alpha^i), i = 1..n-k; c = m x^(n-k) - (m x^(n-k) mod g); vetores do maior grau para o menor */
        int *g = (int *)xm_alloc(sizeof(int) * (size_t)(nsyn + 1)); g[0] = 1;
        for (int i = 1; i <= nsyn; i++) { const int r = xfd_pow_a(&F, i); for (int j = i; j >= 1; j--) g[j] = xfd_sub(&F, g[j], xfd_mul(&F, r, g[j - 1])); }
        int *cw = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < nm; i++) cw[i] = msg[i];
        int *rem = (int *)xm_alloc(sizeof(int) * (size_t)n); memcpy(rem, cw, sizeof(int) * (size_t)n);
        for (int i = 0; i < k; i++) { const int c = rem[i]; if (!c) continue; for (int j = 1; j <= nsyn; j++) rem[i + j] = xfd_sub(&F, rem[i + j], xfd_mul(&F, c, g[j])); }
        for (int j = 0; j < nsyn; j++) cw[k + j] = xfd_sub(&F, 0, rem[k + j]);
        xm_ps("codeword (message then parity): "); xc_put_ints(cw, (int)n); xm_ps("\n");
        int *S = (int *)xm_alloc(sizeof(int) * (size_t)nsyn); xm_ps(xc_syndromes(&F, cw, (int)n, nsyn, S) ? "INTERNAL ERROR: nonzero syndrome\n" : "(syndromes are zero: valid codeword)\n");
        /* teste de ida e volta opcional: corrompe posicoes e decodifica */
        int ne = 0; int *errs = xc_ints_arg("corrupt", &ne);
        if (errs) {
            for (int i = 0; i < ne; i++) { if (errs[i] < 0 || errs[i] >= n) xm_fail("corrupt positions must be 0..n-1."); cw[errs[i]] = xfd_add(&F, cw[errs[i]], 1 + (i * 37) % (F.q - 1)); }
            const int r = xc_rs_decode(&F, cw, (int)n, nsyn, 0);
            int ok = r >= 0; for (int i = 0; i < nm && ok; i++) if (cw[i] != msg[i]) ok = 0;
            if (r < 0) xm_p("round trip: %d corrupted symbols could not be decoded (more than %d errors)\n", ne, nsyn / 2);
            else xm_p("round trip: corrupted %d symbols, decoder corrected %d, message %s\n", ne, r, ok ? "recovered exactly" : "WRONG");
        }
        return;
    }
    if (!rec) xm_fail("pass message (k symbols to encode) or received (n symbols to decode).");
    if (nr != n) xm_fail("received must have n = %lld symbols.", n);
    const int r = xc_rs_decode(&F, rec, (int)n, nsyn, 0);
    if (r < 0) { xm_p("decoding failure: more than %d symbol errors (detected)\n", nsyn / 2); return; }
    xm_p("%d symbol error%s corrected\ncodeword: ", r, r == 1 ? "" : "s"); xc_put_ints(rec, (int)n); xm_ps("\nmessage: "); xc_put_ints(rec, (int)k); xm_ps("\n");
}
/* ---- BCH binario ---- */
static void xo_bch(void) {
    const long long m = xa_int("m", 4), t = xa_int("t", 2);
    XFd F; const char *ps = xa_str("poly", NULL); xfd_make(&F, (int)m, 0, ps ? (uint32_t)strtoul(ps, NULL, 0) : 0);
    const int n = F.q - 1;
    if (t < 1 || 2 * t >= n) xm_fail("t must be 1..%d.", (n - 1) / 2);
    /* gerador: produto dos polinomios minimos das classes ciclotomicas de 1..2t */
    char *done = (char *)xm_alloc((size_t)n); int *g = (int *)xm_alloc(sizeof(int) * (size_t)(n + 1)); int dg = 0; g[0] = 1;
    for (int i = 1; i <= 2 * t; i++) {
        if (done[i % n]) continue;
        int *mp = (int *)xm_alloc(sizeof(int) * (size_t)(n + 1)); int dm = 0; mp[0] = 1;
        int j = i % n;
        do { done[j] = 1; const int r = F.ex[j]; for (int k2 = dm + 1; k2 >= 1; k2--) mp[k2] = xfd_add(&F, mp[k2 - 1], xfd_mul(&F, r, mp[k2])); mp[0] = xfd_mul(&F, r, mp[0]); dm++; j = (j * 2) % n; } while (j != i % n);
        /* g *= mp (coeficientes binarios) */
        int *ng = (int *)xm_alloc(sizeof(int) * (size_t)(n + 1));
        for (int b = 0; b <= dm; b++) if (mp[b] > 1) xm_fail("internal: minimal polynomial with a non-binary coefficient.");
        for (int a = 0; a <= dg; a++) for (int b = 0; b <= dm; b++) if (g[a] && mp[b]) ng[a + b] ^= 1;
        memset(g, 0, sizeof(int) * (size_t)(n + 1)); dg += dm; memcpy(g, ng, sizeof(int) * (size_t)(dg + 1));
    }
    const int k = n - dg;
    xm_p("binary BCH(%d,%d), designed distance %lld, corrects up to %lld bit errors; GF(2^%lld) polynomial 0x%x\ngenerator: ", n, k, 2 * t + 1, t, m, F.poly);
    { XmS s = {0}; int first = 1; for (int i = dg; i >= 0; i--) if (g[i]) { xs_printf(&s, "%s%s", first ? "" : " + ", i == 0 ? "1" : i == 1 ? "x" : ""); if (i > 1) xs_printf(&s, "x^%d", i); first = 0; } xm_p("%s\n", xs_str(&s)); }
    int nd = 0, nr = 0; char *d = xc_bits_arg("data", &nd), *r = xc_bits_arg("received", &nr);
    if (d) {
        if (nd != k) xm_fail("data must have k = %d bits.", k);
        int *cw = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < k; i++) cw[i] = d[i];
        int *rem = (int *)xm_alloc(sizeof(int) * (size_t)n); memcpy(rem, cw, sizeof(int) * (size_t)n);
        for (int i = 0; i < k; i++) if (rem[i]) for (int j = 0; j <= dg; j++) rem[i + j] ^= g[dg - j];
        for (int j = 0; j < dg; j++) cw[k + j] = rem[k + j];
        xm_ps("codeword: "); for (int i = 0; i < n; i++) xm_p("%d", cw[i]); xm_ps("\n"); return;
    }
    if (r) {
        if (nr != n) xm_fail("received must have n = %d bits.", n);
        int *cw = (int *)xm_alloc(sizeof(int) * (size_t)n); for (int i = 0; i < n; i++) cw[i] = r[i];
        const int e = xc_rs_decode(&F, cw, n, (int)(2 * t), 1);
        if (e < 0) { xm_p("decoding failure: more than %lld errors (detected)\n", t); return; }
        xm_p("%d bit error%s corrected\ncodeword: ", e, e == 1 ? "" : "s"); for (int i = 0; i < n; i++) xm_p("%d", cw[i]); xm_ps("\ndata: "); for (int i = 0; i < k; i++) xm_p("%d", cw[i]); xm_ps("\n");
    }
}
/* ---- LDPC: soma-produto ---- */
static void xo_ldpc(void) {
    XJ *H = xa("H");
    if (!H || H->t != XJ_ARR || !H->n) xm_fail("H must be the parity-check matrix as rows of 0/1.");
    const int mrows = H->n; int ncols = 0;
    char *Hm = NULL;
    for (int i = 0; i < mrows; i++) { int k = 0; double *row = xj_dvec(H->v[i], &k); if (!row || (i && k != ncols)) xm_fail("H rows must be lists of the same length."); if (!i) { ncols = k; Hm = (char *)xm_alloc((size_t)(mrows * ncols)); } for (int j = 0; j < k; j++) Hm[i * ncols + j] = row[j] != 0; }
    int nr = 0; char *r = xc_bits_arg("received", &nr);
    if (!r || nr != ncols) xm_fail("received must be %d bits.", ncols);
    const double p = xa_num("p", 0.05);
    if (p <= 0 || p >= 0.5) xm_fail("p (BSC crossover) must be in (0, 0.5).");
    const int maxit = (int)xa_int("iterations", 50);
    const double L0 = log((1 - p) / p);
    double *llr = (double *)xm_alloc(sizeof(double) * (size_t)ncols), *M = (double *)xm_alloc(sizeof(double) * (size_t)(mrows * ncols)), *E = (double *)xm_alloc(sizeof(double) * (size_t)(mrows * ncols));
    for (int j = 0; j < ncols; j++) llr[j] = r[j] ? -L0 : L0;
    for (int i = 0; i < mrows; i++) for (int j = 0; j < ncols; j++) if (Hm[i * ncols + j]) M[i * ncols + j] = llr[j];
    char *x = (char *)xm_alloc((size_t)ncols); int it, ok = 0;
    for (it = 1; it <= maxit; it++) {
        /* checagem -> variavel */
        for (int i = 0; i < mrows; i++) for (int j = 0; j < ncols; j++) {
            if (!Hm[i * ncols + j]) continue;
            double pr = 1; for (int k = 0; k < ncols; k++) if (k != j && Hm[i * ncols + k]) pr *= tanh(M[i * ncols + k] / 2);
            if (pr > 0.999999999999) pr = 0.999999999999;
            if (pr < -0.999999999999) pr = -0.999999999999;
            E[i * ncols + j] = 2 * atanh(pr);
        }
        /* decisao */
        for (int j = 0; j < ncols; j++) { double t = llr[j]; for (int i = 0; i < mrows; i++) if (Hm[i * ncols + j]) t += E[i * ncols + j]; x[j] = t < 0; }
        ok = 1; for (int i = 0; i < mrows && ok; i++) { int s = 0; for (int j = 0; j < ncols; j++) if (Hm[i * ncols + j]) s ^= x[j]; if (s) ok = 0; }
        if (ok) break;
        for (int i = 0; i < mrows; i++) for (int j = 0; j < ncols; j++) if (Hm[i * ncols + j]) { double t = llr[j]; for (int k = 0; k < mrows; k++) if (k != i && Hm[k * ncols + j]) t += E[k * ncols + j]; M[i * ncols + j] = t; }
        xm_tick();
    }
    int flips = 0; for (int j = 0; j < ncols; j++) flips += x[j] != r[j];
    xm_p("%s after %d iteration%s (sum-product, BSC p = %g); %d bit%s changed\ncodeword: ", ok ? "decoded: all parity checks satisfied" : "NOT decoded: parity checks still fail", ok ? it : maxit, (ok ? it : maxit) == 1 ? "" : "s", p, flips, flips == 1 ? "" : "s");
    for (int j = 0; j < ncols; j++) xm_p("%d", x[j]);
    xm_ps("\n");
}

#define XM_OPS_CODES \
    {"entropy", "information", "p [probs or counts] | text, q?", "Shannon, Renyi-2 and min-entropy; KL divergence and cross-entropy with q", xo_entropy}, \
    {"capacity", "information", "channel bsc|bec|awgn (p, e, snr, snr_db) | matrix", "channel capacity (closed form or Blahut-Arimoto)", xo_capacity}, \
    {"huffman", "information", "text | freq [weights]", "Huffman code, average length, efficiency", xo_huffman}, \
    {"hamming", "codes", "data (bits) | received (bits)", "Hamming(2^r-1) encode, or decode with single-error correction", xo_hamming}, \
    {"reed_solomon", "codes", "n, k, m (GF(2^m), default 8) | p (prime field), message | received, corrupt? [positions]", "Reed-Solomon encode/decode (Berlekamp-Massey, Chien, Forney)", xo_reed_solomon}, \
    {"bch", "codes", "m, t, data | received", "binary BCH: generator, encode, decode", xo_bch}, \
    {"ldpc", "codes", "H [[0/1]], received (bits), p?, iterations?", "LDPC decoding by sum-product belief propagation", xo_ldpc},
#define XM_TESTS_CODES \
    {"{\"op\":\"reed_solomon\",\"n\":15,\"k\":11,\"m\":4,\"message\":[1,2,3,4,5,6,7,8,9,10,11]}", "[1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 11, 10, 14, 6]"}, \
    {"{\"op\":\"reed_solomon\",\"n\":15,\"k\":11,\"m\":4,\"received\":[1,2,9,4,5,6,7,8,9,10,11,11,10,3,6]}", "2 symbol errors corrected"}, \
    {"{\"op\":\"reed_solomon\",\"n\":15,\"k\":11,\"m\":4,\"received\":[1,2,9,4,5,6,7,8,9,10,11,11,10,3,6]}", "message: [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11]"}, \
    {"{\"op\":\"huffman\",\"freq\":[5,2,2,1,1]}", "average length = 2.090909091"}, \
    {"{\"op\":\"entropy\",\"text\":\"aabb\"}", "Shannon entropy H = 1 bits"}, \
    {"{\"op\":\"entropy\",\"p\":[0.5,0.25,0.25]}", "Shannon entropy H = 1.5 bits"}, \
    {"{\"op\":\"entropy\",\"p\":[0.5,0.5],\"q\":[0.9,0.1]}", "KL divergence D(p||q) = 0.736965594166"}, \
    {"{\"op\":\"capacity\",\"channel\":\"bsc\",\"p\":0.11}", "BSC capacity = 1 - H(p) = 0.500"}, \
    {"{\"op\":\"capacity\",\"matrix\":[[0.9,0.1],[0.1,0.9]]}", "capacity = 0.5310044"}, \
    {"{\"op\":\"capacity\",\"channel\":\"awgn\",\"snr\":15}", "= 2 bits per real dimension"}, \
    {"{\"op\":\"huffman\",\"text\":\"abracadabra\"}", "encoded size = 23 bits"}, \
    {"{\"op\":\"hamming\",\"data\":\"1011\"}", "codeword: 0110011"}, \
    {"{\"op\":\"hamming\",\"received\":\"0110111\"}", "single error at position 5, corrected\ncodeword: 0110011\ndata: 1011"}, \
    {"{\"op\":\"reed_solomon\",\"n\":255,\"k\":223,\"message\":[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223],\"corrupt\":[0,5,17,40,77,100,101,150,199,200,222,223,230,240,250,254]}", "corrupted 16 symbols, decoder corrected 16, message recovered exactly"}, \
    {"{\"op\":\"reed_solomon\",\"p\":929,\"n\":10,\"k\":4,\"message\":[3,2,1,0],\"corrupt\":[1,6,8]}", "corrupted 3 symbols, decoder corrected 3, message recovered exactly"}, \
    {"{\"op\":\"bch\",\"m\":4,\"t\":2}", "BCH(15,7)"}, \
    {"{\"op\":\"bch\",\"m\":4,\"t\":2}", "generator: x^8 + x^7 + x^6 + x^4 + 1"}, \
    {"{\"op\":\"bch\",\"m\":4,\"t\":3}", "generator: x^10 + x^8 + x^5 + x^4 + x^2 + x + 1"}, \
    {"{\"op\":\"bch\",\"m\":4,\"t\":2,\"data\":\"1011001\"}", "codeword: 1011001"}, \
    {"{\"op\":\"bch\",\"m\":5,\"t\":3,\"received\":\"1000000100000000000000000000001\"}", "3 bit errors corrected\ncodeword: 0000000000000000000000000000000"}, \
    {"{\"op\":\"ldpc\",\"H\":[[1,1,1,0,1,0,0],[1,1,0,1,0,1,0],[1,0,1,1,0,0,1]],\"received\":\"1101011\",\"p\":0.1}", "decoded: all parity checks satisfied"},
