/* ---------- compute/phys_stab.c: simulacao por estabilizadores e codigos estabilizadores ----------
 * Simulador: tabela de Aaronson e Gottesman (n desestabilizadores, n estabilizadores), linhas em palavras de 64 bits: centenas de
 * qubits em circuitos de Clifford com medicao. */
#define PH_STABMAX 2000
typedef struct { Ph *p; int n, W; uint64_t *x, *z; uint8_t *r; } PhTab;      /* 2n + 1 linhas; r = sinal */
static PhTab ps_new(Ph *p, int n) {
    PhTab t = {p, n, (n + 63) / 64, NULL, NULL, NULL}; const size_t L = (size_t)(2 * n + 1);
    t.x = PH_NEW(p, uint64_t, L * (size_t)t.W); t.z = PH_NEW(p, uint64_t, L * (size_t)t.W); t.r = PH_NEW(p, uint8_t, L); return t;
}
static void ps_zero(PhTab *t) {
    const size_t L = (size_t)(2 * t->n + 1); memset(t->x, 0, L * (size_t)t->W * 8); memset(t->z, 0, L * (size_t)t->W * 8); memset(t->r, 0, L);
    for (int i = 0; i < t->n; i++) { t->x[(size_t)i * t->W + i / 64] |= 1ull << (i & 63); t->z[(size_t)(i + t->n) * t->W + i / 64] |= 1ull << (i & 63); }
}
/* linha h = linha i * linha h; devolve a fase i^k acumulada (0..3) */
static int ps_mul(int W, uint64_t *xh, uint64_t *zh, const uint64_t *xi, const uint64_t *zi) {
    int g = 0;
    for (int w = 0; w < W; w++) {
        const uint64_t a = xi[w], b = zi[w], c = xh[w], d = zh[w], Y = a & b, X = a & ~b, Z = b & ~a;
        g += ph_pop((Y & d & ~c) | (X & d & c) | (Z & c & ~d)) - ph_pop((Y & c & ~d) | (X & d & ~c) | (Z & c & d));
        xh[w] ^= a; zh[w] ^= b;
    }
    return ((g % 4) + 4) % 4;
}
static void ps_rowsum(PhTab *t, int h, int i) {
    const int g = ps_mul(t->W, t->x + (size_t)h * t->W, t->z + (size_t)h * t->W, t->x + (size_t)i * t->W, t->z + (size_t)i * t->W);
    t->r[h] = (uint8_t)(((2 * t->r[h] + 2 * t->r[i] + g) & 3) >> 1);
}
static void ps_gate(PhTab *t, int op, int a, int b) {
    if (op == PG_SDG) { ps_gate(t, PG_S, a, 0); ps_gate(t, PG_Z, a, 0); return; }
    if (op == PG_SX) { ps_gate(t, PG_H, a, 0); ps_gate(t, PG_S, a, 0); ps_gate(t, PG_H, a, 0); return; }
    if (op == PG_CZ) { ps_gate(t, PG_H, b, 0); ps_gate(t, PG_CX, a, b); ps_gate(t, PG_H, b, 0); return; }
    if (op == PG_CY) { ps_gate(t, PG_SDG, b, 0); ps_gate(t, PG_CX, a, b); ps_gate(t, PG_S, b, 0); return; }
    if (op == PG_SWAP) { ps_gate(t, PG_CX, a, b); ps_gate(t, PG_CX, b, a); ps_gate(t, PG_CX, a, b); return; }
    const int wa = a / 64, sa = a & 63, wb = b >= 0 ? b / 64 : 0, sb = b & 63;
    for (int i = 0; i < 2 * t->n; i++) {
        uint64_t *X = t->x + (size_t)i * t->W, *Z = t->z + (size_t)i * t->W; const unsigned x = X[wa] >> sa & 1, z = Z[wa] >> sa & 1;
        switch (op) {
            case PG_H: t->r[i] ^= x & z; X[wa] ^= (uint64_t)(x ^ z) << sa; Z[wa] ^= (uint64_t)(x ^ z) << sa; break;
            case PG_S: t->r[i] ^= x & z; Z[wa] ^= (uint64_t)x << sa; break;
            case PG_X: t->r[i] ^= z; break;
            case PG_Z: t->r[i] ^= x; break;
            case PG_Y: t->r[i] ^= x ^ z; break;
            case PG_CX: { const unsigned xb = X[wb] >> sb & 1, zb = Z[wb] >> sb & 1; t->r[i] ^= x & zb & (xb ^ z ^ 1); X[wb] ^= (uint64_t)x << sb; Z[wa] ^= (uint64_t)zb << sa; break; }
            default: ph_fail(t->p, "this gate is not a Clifford gate: a stabilizer simulation takes H S SDG SX X Y Z CX CY CZ SWAP M R (use mps_circuit for rotations and T)");
        }
    }
}
static int ps_measure(PhTab *t, int a, int force, int *det) {      /* mede Z do qubit a; force -1 = sorteia */
    const int n = t->n, W = t->W, w = a / 64, s = a & 63; int q = -1;
    for (int i = n; i < 2 * n; i++) if (t->x[(size_t)i * W + w] >> s & 1) { q = i; break; }
    *det = q < 0;
    if (q >= 0) {
        for (int i = 0; i < 2 * n; i++) if (i != q && i != q - n && (t->x[(size_t)i * W + w] >> s & 1)) ps_rowsum(t, i, q);
        memcpy(t->x + (size_t)(q - n) * W, t->x + (size_t)q * W, (size_t)W * 8); memcpy(t->z + (size_t)(q - n) * W, t->z + (size_t)q * W, (size_t)W * 8); t->r[q - n] = t->r[q];
        memset(t->x + (size_t)q * W, 0, (size_t)W * 8); memset(t->z + (size_t)q * W, 0, (size_t)W * 8); t->z[(size_t)q * W + w] = 1ull << s;
        return t->r[q] = (uint8_t)(force >= 0 ? force : (int)(ph_rand(t->p) >> 63));
    }
    const int h = 2 * n; memset(t->x + (size_t)h * W, 0, (size_t)W * 8); memset(t->z + (size_t)h * W, 0, (size_t)W * 8); t->r[h] = 0;
    for (int i = 0; i < n; i++) if (t->x[(size_t)i * W + w] >> s & 1) ps_rowsum(t, h, i + n);
    return t->r[h];
}
static int ps_run(PhTab *t, const PhGate *g, int ng, char *res, int *rnd) {      /* res: um caractere por medicao */
    int k = 0, d; ps_zero(t); *rnd = 0;
    for (int i = 0; i < ng; i++) {
        if (g[i].op == PG_M) { res[k++] = (char)('0' + ps_measure(t, g[i].a, -1, &d)); *rnd += !d; }
        else if (g[i].op == PG_R) { if (ps_measure(t, g[i].a, -1, &d)) ps_gate(t, PG_X, g[i].a, -1); }
        else ps_gate(t, g[i].op, g[i].a, g[i].b);
        if (!(i & 255)) ph_deadline(t->p);
    }
    res[k] = 0; return k;
}
/* <P> no estado: 0 se anticomuta com algum estabilizador, senao +-1 */
static int ps_expect(PhTab *t, const uint64_t *x, const uint64_t *z) {
    const int n = t->n, W = t->W, h = 2 * n; int g = 0;
    for (int i = 0; i < n; i++) { int c = 0; for (int w = 0; w < W; w++) c += ph_pop((x[w] & t->z[(size_t)(i + n) * W + w]) ^ (z[w] & t->x[(size_t)(i + n) * W + w])); if (c & 1) return 0; }
    memset(t->x + (size_t)h * W, 0, (size_t)W * 8); memset(t->z + (size_t)h * W, 0, (size_t)W * 8); t->r[h] = 0;
    for (int i = 0; i < n; i++) { int c = 0; for (int w = 0; w < W; w++) c += ph_pop((x[w] & t->z[(size_t)i * W + w]) ^ (z[w] & t->x[(size_t)i * W + w])); if (c & 1) { ps_rowsum(t, h, i + n); g++; } }
    return t->r[h] ? -1 : 1;
}
static int ps_rank(uint64_t *m, int rows, int W) {      /* GF(2), destroi m */
    int r = 0;
    for (int w = 0; w < W && r < rows; w++) for (int b = 0; b < 64 && r < rows; b++) {
        int q = -1; for (int i = r; i < rows; i++) if (m[(size_t)i * W + w] >> b & 1) { q = i; break; }
        if (q < 0) continue;
        if (q != r) for (int k = 0; k < W; k++) { const uint64_t t = m[(size_t)q * W + k]; m[(size_t)q * W + k] = m[(size_t)r * W + k]; m[(size_t)r * W + k] = t; }
        for (int i = r + 1; i < rows; i++) if (m[(size_t)i * W + w] >> b & 1) for (int k = w; k < W; k++) m[(size_t)i * W + k] ^= m[(size_t)r * W + k];
        r++;
    }
    return r;
}
static int ps_entropy(PhTab *t, const char *in) {      /* em bits: posto dos estabilizadores restritos a regiao menos o tamanho dela */
    const int n = t->n, W = t->W; int k = 0; PhBlk *mk = ph_mark(t->p); uint64_t *mask = PH_NEW(t->p, uint64_t, W), *m = PH_NEW(t->p, uint64_t, (size_t)n * 2 * W);
    for (int i = 0; i < n; i++) if (in[i]) { mask[i / 64] |= 1ull << (i & 63); k++; }
    for (int i = 0; i < n; i++) for (int w = 0; w < W; w++) { m[(size_t)i * 2 * W + w] = t->x[(size_t)(i + n) * W + w] & mask[w]; m[(size_t)i * 2 * W + W + w] = t->z[(size_t)(i + n) * W + w] & mask[w]; }
    const int r = ps_rank(m, n, 2 * W); ph_release(t->p, mk); return r - k;
}
static int ps_bcmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void ph_do_stabcirc(Ph *p) {
    int ng, n; const PhGate *g = ph_circuit(p, &ng, &n, PH_STABMAX); PhTab t = ps_new(p, n); int nm = 0, rnd; for (int i = 0; i < ng; i++) nm += g[i].op == PG_M;
    char *res = PH_NEW(p, char, nm + 1); ps_run(&t, g, ng, res, &rnd);
    ph_p(p, "stabilizer simulation: %d qubits, %d gates\n", n, ng);
    if (nm) ph_p(p, "measurement record (in circuit order): %.2000s%s\n%d of %d measurements were random, the others were determined by the state\n", res, nm > 2000 ? "..." : "", rnd, nm);
    PhV v;
    if (ph_get(p->in, "observables", &v)) {
        int k; PhV *it = ph_items(p, v, &k, "observables"); uint64_t *x = PH_NEW(p, uint64_t, t.W), *z = PH_NEW(p, uint64_t, t.W);
        for (int i = 0; i < k; i++) {      /* aceita mais de 64 qubits: le letra a letra */
            const char *s = ph_text(p, it[i]); int neg = 0, sp = 0, q = 0; memset(x, 0, (size_t)t.W * 8); memset(z, 0, (size_t)t.W * 8);
            for (const char *c = s; *c; c++) sp |= isdigit((unsigned char)*c) != 0;
            for (const char *c = s; *c;) { const char ch = (char)toupper((unsigned char)*c); if (isspace((unsigned char)*c) || *c == '+') { c++; continue; } if (*c == '-') { neg ^= 1; c++; continue; }
                if (!strchr("IXYZ", ch)) ph_fail(p, "'%.60s' is not a Pauli string", s);
                c++; if (sp) { char *e; const long l = strtol(c, &e, 10); if (e == c) ph_fail(p, "'%.60s': each letter needs its qubit number", s); q = l < 0 || l > n ? n : (int)l; c = e; }
                if (q >= n) ph_fail(p, "'%.60s' uses a qubit outside the circuit", s);
                if (ch == 'X' || ch == 'Y') x[q / 64] |= 1ull << (q & 63);
                if (ch == 'Z' || ch == 'Y') z[q / 64] |= 1ull << (q & 63);
                q++; }
            const int e = ps_expect(&t, x, z); ph_p(p, "<%.80s> = %d\n", s, neg ? -e : e);
        }
    }
    int m; double *rg = ph_vec(p, "region", &m);
    { char *in = PH_NEW(p, char, n); if (rg) { for (int i = 0; i < m; i++) { if (rg[i] < 0 || rg[i] >= n || rg[i] != floor(rg[i])) ph_fail(p, "\"region\" lists qubit numbers from 0 to %d", n - 1); in[(int)rg[i]] = 1; } } else for (int i = 0; i < n / 2; i++) in[i] = 1;
      if (n > 1) ph_p(p, "entanglement entropy of %s: %d bits\n", rg ? "the region" : "the first half of the qubits", ps_entropy(&t, in)); }
    if (n <= 64) { ph_p(p, "stabilizer generators of the final state:\n"); char s[70]; for (int i = n; i < 2 * n; i++) { ph_ptext(s, (PhPauli){t.x[i * t.W], t.z[i * t.W], 0}, n); ph_p(p, "  %c%s\n", t.r[i] ? '-' : '+', s); } }
    const int shots = ph_int(p, "shots", 0, 0, 100000);
    if (shots && nm) {
        char **all = PH_NEW(p, char *, shots); int k = 0; for (; k < shots; k++) { all[k] = PH_NEW(p, char, nm + 1); if (ph_late(p)) break; ps_run(&t, g, ng, all[k], &rnd); }
        qsort(all, (size_t)k, sizeof *all, ps_bcmp); ph_p(p, "counts over %d shots%s:\n", k, k < shots ? " (time limit)" : ""); int shown = 0, dist = 0;
        for (int i = 0; i < k;) { int j = i; while (j < k && !strcmp(all[i], all[j])) j++; if (shown++ < 40) ph_p(p, "  %.200s: %d\n", all[i], j - i); dist++; i = j; }
        if (dist > 40) ph_p(p, "  ... %d different results\n", dist);
    }
}

/* ---------- codigos estabilizadores ate 64 qubits: parametros, operadores logicos, distancia, decodificador e taxa de erro logico ---------- */
typedef struct { uint64_t x, z; } PhOp;
typedef struct { int n, r, k, d; PhOp g[64], *lx, *lz; } PhCode;
static inline int pc_anti(PhOp a, PhOp b) { return ph_pop((a.x & b.z) ^ (a.z & b.x)) & 1; }
static inline int pc_wt(PhOp a) { return ph_pop(a.x | a.z); }
static void pc_mul(PhOp *a, PhOp b) { a->x ^= b.x; a->z ^= b.z; }
static const struct { const char *name, *gens; } PC_LIB[] = {
    {"repetition3", "ZZI IZZ"}, {"four_two_two", "XXXX ZZZZ"}, {"five_qubit", "XZZXI IXZZX XIXZZ ZXIXZ"},
    {"steane", "IIIXXXX IXXIIXX XIXIXIX IIIZZZZ IZZIIZZ ZIZIZIZ"}, {"shor", "ZZIIIIIII IZZIIIIII IIIZZIIII IIIIZZIII IIIIIIZZI IIIIIIIZZ XXXXXXIII IIIXXXXXX"},
};
/* toro L x L: qubits nas arestas, h(r,c) = r L + c, v(r,c) = L^2 + r L + c */
static void pc_toric(PhCode *c, int L) {
    c->n = 2 * L * L; c->r = 0;
    for (int t = 0; t < 2; t++) for (int r = 0; r < L; r++) for (int q = 0; q < L; q++) {
        if (r == L - 1 && q == L - 1) continue;      /* o ultimo de cada tipo e o produto dos outros */
        const int h = r * L + q, v = L * L + h, a = t ? ((r + 1) % L) * L + q : r * L + (q + L - 1) % L, b = L * L + (t ? r * L + (q + 1) % L : ((r + L - 1) % L) * L + q);
        const uint64_t m = 1ull << h ^ 1ull << v ^ 1ull << a ^ 1ull << b; c->g[c->r++] = t ? (PhOp){0, m} : (PhOp){m, 0};
    }
}
static void pc_rotated(PhCode *c, int d) {      /* a mesma grade de phys_surface.c */
    c->n = d * d; c->r = 0;
    for (int i = 0; i <= d; i++) for (int j = 0; j <= d; j++) {
        const int A = !((i + j) & 1); if ((i == 0 || i == d) && (!A || j == 0 || j == d)) continue;
        if ((j == 0 || j == d) && (A || i == 0 || i == d)) continue;
        uint64_t m = 0; for (int a = i - 1; a <= i; a++) for (int b = j - 1; b <= j; b++) if (a >= 0 && a < d && b >= 0 && b < d) m |= 1ull << (a * d + b);
        c->g[c->r++] = A ? (PhOp){0, m} : (PhOp){m, 0};
    }
}
static void pc_finish(Ph *p, PhCode *c) {      /* confere, tira dependentes, acha os logicos */
    for (int i = 0; i < c->r; i++) for (int j = 0; j < i; j++) if (pc_anti(c->g[i], c->g[j])) ph_fail(p, "generators %d and %d do not commute: this is not a stabilizer group", j + 1, i + 1);
    PhOp e[64]; int piv[64], r = 0;      /* eliminacao: piv = bit em 0..127 */
    for (int i = 0; i < c->r; i++) {
        PhOp v = c->g[i]; for (int j = 0; j < r; j++) if ((piv[j] < 64 ? v.x >> piv[j] : v.z >> (piv[j] - 64)) & 1) pc_mul(&v, e[j]);
        if (!(v.x | v.z)) continue;
        piv[r] = v.x ? __builtin_ctzll(v.x) : 64 + __builtin_ctzll(v.z); e[r] = v;
        for (int j = 0; j < r; j++) if ((piv[r] < 64 ? e[j].x >> piv[r] : e[j].z >> (piv[r] - 64)) & 1) pc_mul(&e[j], v);
        c->g[r++] = c->g[i];
    }
    c->r = r; c->k = c->n - r; c->lx = PH_NEW(p, PhOp, c->k + 1); c->lz = PH_NEW(p, PhOp, c->k + 1);
    /* normalizador: nucleo do produto simpletico com e[]; uma base por variavel livre. s.(x|z) = popcount(e.z & x ^ e.x & z) */
    PhOp nb[128]; int nn = 0;
    for (int f = 0; f < 2 * c->n; f++) {      /* troca x e z: o vetor livre f e completado pelos pivos (colunas trocadas) */
        const int col = f < c->n ? f : 64 + f - c->n; int isp = 0; for (int j = 0; j < r; j++) isp |= piv[j] == col;
        if (isp) continue;
        PhOp u = col < 64 ? (PhOp){1ull << col, 0} : (PhOp){0, 1ull << (col - 64)};      /* u no espaco dual: <e_j, u> = 0 euclidiano */
        for (int j = 0; j < r; j++) if ((col < 64 ? e[j].x >> col : e[j].z >> (col - 64)) & 1) { if (piv[j] < 64) u.x |= 1ull << piv[j]; else u.z |= 1ull << (piv[j] - 64); }
        nb[nn++] = (PhOp){u.z, u.x};      /* simpletico = euclidiano com x e z trocados */
    }
    int m = 0; char used[128] = {0};
    for (int a = 0; a < nn; a++) {
        if (used[a]) continue;
        int b = a + 1; while (b < nn && (used[b] || !pc_anti(nb[a], nb[b]))) b++;
        if (b >= nn) continue;
        used[a] = used[b] = 1;
        for (int q = 0; q < nn; q++) if (!used[q]) { const int xa = pc_anti(nb[q], nb[a]), xb = pc_anti(nb[q], nb[b]); if (xa) pc_mul(&nb[q], nb[b]); if (xb) pc_mul(&nb[q], nb[a]); }
        if (m < c->k) { c->lx[m] = nb[a]; c->lz[m] = nb[b]; }
        m++;
    }
    if (m != c->k) ph_fail(p, "internal error: %d logical pairs for k = %d", m, c->k);
    for (int i = 0; i < c->k; i++) for (int t = 0; t < 2; t++) {      /* reduz o peso multiplicando por estabilizadores */
        PhOp *o = t ? &c->lz[i] : &c->lx[i], v = *o, b = v;
        if (r <= 20) for (uint32_t q = 1; q < 1u << r; q++) { pc_mul(&v, c->g[__builtin_ctz(q)]); if (pc_wt(v) < pc_wt(b)) b = v; }
        else for (int ch = 1; ch;) { ch = 0; for (int j = 0; j < r; j++) { PhOp w = b; pc_mul(&w, c->g[j]); if (pc_wt(w) < pc_wt(b)) { b = w; ch = 1; } } }
        *o = b;
    }
}
static int pc_logical(const PhCode *c, PhOp e) { for (int i = 0; i < c->k; i++) if (pc_anti(e, c->lx[i]) || pc_anti(e, c->lz[i])) return 1; return 0; }
static uint64_t pc_syn(const PhCode *c, PhOp e) { uint64_t s = 0; for (int i = 0; i < c->r; i++) s |= (uint64_t)pc_anti(e, c->g[i]) << i; return s; }
/* percorre todos os erros de peso w; f devolve 1 para parar */
typedef int (*PcVisit)(void *ctx, PhOp e);
static int pc_each(int n, int w, int from, PhOp e, PcVisit f, void *ctx, int only) {
    if (!w) return f(ctx, e);
    for (int q = from; q <= n - w; q++) for (int k = 1; k <= 3; k++) { if (only && k != only) continue; PhOp v = e; if (k & 1) v.x |= 1ull << q; if (k & 2) v.z |= 1ull << q; if (pc_each(n, w - 1, q + 1, v, f, ctx, only)) return 1; }
    return 0;
}
typedef struct { Ph *p; const PhCode *c; PhOp *tab; uint8_t *have; size_t left; PhOp hit; long cnt; int stop; } PcCtx;
static int pc_vdist(void *x, PhOp e) { PcCtx *c = (PcCtx *)x; if (!(++c->cnt & 0xfffff) && (ph_late(c->p) || c->cnt > 400000000)) { c->stop = 1; return 1; } if (pc_syn(c->c, e) || !pc_logical(c->c, e)) return 0; c->hit = e; return 1; }
static int pc_vtab(void *x, PhOp e) { PcCtx *c = (PcCtx *)x; if (!(++c->cnt & 0xfffff)) ph_deadline(c->p); const uint64_t s = pc_syn(c->c, e); if (!c->have[s]) { c->have[s] = 1; c->tab[s] = e; if (!--c->left) return 1; } return 0; }
static int pc_distance(Ph *p, const PhCode *c, PhOp *op, int *atleast) {
    PcCtx x = {p, c, NULL, NULL, 0, {0, 0}, 0, 0}; *atleast = 0; int css = 1; for (int i = 0; i < c->r; i++) css &= !c->g[i].x || !c->g[i].z;      /* CSS: a distancia sai so com X ou so com Z */
    for (int w = 1; w <= c->n; w++) { if (css ? pc_each(c->n, w, 0, (PhOp){0, 0}, pc_vdist, &x, 1) || (!x.stop && pc_each(c->n, w, 0, (PhOp){0, 0}, pc_vdist, &x, 2)) : pc_each(c->n, w, 0, (PhOp){0, 0}, pc_vdist, &x, 0)) { if (x.stop) { *atleast = 1; return w; } *op = x.hit; return w; } }
    return 0;
}
static PhOp *pc_table(Ph *p, const PhCode *c) {      /* sindrome -> erro de peso minimo */
    PcCtx x = {p, c, PH_NEW(p, PhOp, (size_t)1 << c->r), PH_NEW(p, uint8_t, (size_t)1 << c->r), (size_t)1 << c->r, {0, 0}, 0, 0};
    for (int w = 0; w <= c->n && x.left; w++) if (pc_each(c->n, w, 0, (PhOp){0, 0}, pc_vtab, &x, 0)) break;
    return x.tab;
}
/* taxa de erro logico sob ruido por qubit (px, py, pz): exata ate 10 qubits, por sorteio acima */
static double pc_rate(Ph *p, const PhCode *c, const PhOp *tab, double px, double py, double pz, long shots, double *se) {
    const double pi = 1 - px - py - pz; *se = 0;
    if (c->n <= 10) {
        double s = 0; const uint64_t N = 1ull << c->n;
        for (uint64_t x = 0; x < N; x++) for (uint64_t z = 0; z < N; z++) {
            PhOp e = {x, z}; const PhOp r = tab[pc_syn(c, e)]; pc_mul(&e, r); if (!pc_logical(c, e)) continue;
            const int ny = ph_pop(x & z), nx = ph_pop(x) - ny, nz = ph_pop(z) - ny; double q = 1; for (int i = 0; i < c->n - nx - ny - nz; i++) q *= pi; for (int i = 0; i < nx; i++) q *= px; for (int i = 0; i < ny; i++) q *= py; for (int i = 0; i < nz; i++) q *= pz;
            s += q;
        }
        return s;
    }
    long f = 0, k = 0;
    for (; k < shots; k++) { if (!(k & 4095) && ph_late(p)) break; PhOp e = {0, 0}; for (int q = 0; q < c->n; q++) { const double u = ph_u(p); if (u < px) e.x |= 1ull << q; else if (u < px + py) { e.x |= 1ull << q; e.z |= 1ull << q; } else if (u < px + py + pz) e.z |= 1ull << q; } PhOp r = tab[pc_syn(c, e)]; pc_mul(&r, e); f += pc_logical(c, r); }
    if (!k) k = 1;
    const double q = (double)f / (double)k; *se = sqrt(q * (1 - q) / (double)k); return q;
}
static void pc_load(Ph *p, PhCode *c) {
    const char *nm = ph_str(p, "code", NULL), *list = NULL; memset(c, 0, sizeof *c);
    if (nm) {
        if (!strcmp(nm, "toric")) { pc_toric(c, ph_int(p, "size", 2, 2, 5)); pc_finish(p, c); return; }
        if (!strcmp(nm, "surface")) { pc_rotated(c, ph_int(p, "distance", 3, 2, 8)); pc_finish(p, c); return; }
        for (size_t i = 0; i < sizeof PC_LIB / sizeof *PC_LIB; i++) if (!strcmp(PC_LIB[i].name, nm)) list = PC_LIB[i].gens;
        if (!list) ph_fail(p, "code must be repetition3, four_two_two, five_qubit, steane, shor, toric (with size) or surface (with distance); or give \"generators\"");
    }
    if (list) { for (const char *q = list; *q;) { char s[70]; size_t l = strcspn(q, " "); memcpy(s, q, l); s[l] = 0; const PhPauli a = ph_pauli(p, s, 1, &c->n, 64); c->g[c->r++] = (PhOp){a.x, a.z}; q += l; while (*q == ' ') q++; } }
    else {
        PhV v; if (!ph_get(p->in, "generators", &v)) ph_fail(p, "give \"code\" (a known code) or \"generators\" ([\"XZZXI\", ...])");
        int n; PhV *it = ph_items(p, v, &n, "generators"); if (n > 63 || !n) ph_fail(p, "\"generators\" must have 1 to 63 items");
        for (int i = 0; i < n; i++) { const PhPauli a = ph_pauli(p, ph_text(p, it[i]), 1, &c->n, 64); c->g[c->r++] = (PhOp){a.x, a.z}; }
    }
    pc_finish(p, c);
}
static void pc_str(char *s, PhOp a, int n) { ph_ptext(s, (PhPauli){a.x, a.z, 0}, n); }
static void ph_do_stabcode(Ph *p) {
    PhCode *c = PH_NEW(p, PhCode, 1); char s[70], t[70]; pc_load(p, c); PhOp op = {0, 0}; int at = 0;
    const int d = c->k ? pc_distance(p, c, &op, &at) : 0; ph_p(p, "stabilizer code [[%d, %d", c->n, c->k); if (c->k) ph_p(p, ", %s%d", at ? ">=" : "", d);
    ph_p(p, "]]\nindependent generators (%d):\n", c->r); for (int i = 0; i < c->r && i < 24; i++) { pc_str(s, c->g[i], c->n); ph_p(p, "  %s\n", s); }
    if (c->r > 24) ph_p(p, "  ... and %d more\n", c->r - 24);
    if (!c->k) { ph_p(p, "k = 0: the generators fix a single state, there is no logical qubit\n"); return; }
    ph_p(p, "logical operators:\n"); for (int i = 0; i < c->k; i++) { pc_str(s, c->lx[i], c->n); pc_str(t, c->lz[i], c->n); ph_p(p, "  qubit %d: %s and %s (anticommuting pair)\n", i, s, t); }
    if (!at) { pc_str(s, op, c->n); ph_p(p, "distance %d: lightest undetected logical error %s; corrects any %d error(s), detects any %d\n", d, s, (d - 1) / 2, d - 1); }
    else ph_p(p, "distance search stopped: no logical error of weight below %d\n", d);
    PhV ev; const int he = ph_get(p->in, "error", &ev), hp = ph_has(p, "p"); if (!he && !hp) return;
    if (c->r > 20) ph_fail(p, "the lookup decoder takes at most 20 generators; for large surface codes use surface_code");
    const PhOp *tab = pc_table(p, c);
    if (he) {
        int nq = 0; const PhPauli a = ph_pauli(p, ph_text(p, ev), 1, &nq, c->n); PhOp e = {a.x, a.z}; const uint64_t sy = pc_syn(c, e); PhOp r = tab[sy];
        pc_str(s, e, c->n); ph_p(p, "error %s: syndrome ", s); for (int i = 0; i < c->r; i++) ph_p(p, "%d", (int)(sy >> i & 1));
        pc_str(t, r, c->n); pc_mul(&e, r); ph_p(p, ", correction %s, result: %s\n", t, pc_logical(c, e) ? "LOGICAL ERROR" : "corrected");
    }
    if (hp) {
        const double q = ph_need(p, "p"); if (q < 0 || q > 1) ph_fail(p, "\"p\" must be from 0 to 1"); const char *ch = ph_str(p, "noise", "depolarizing"); double x = q / 3, y = q / 3, z = q / 3, se;
        if (!strcmp(ch, "bit_flip")) { x = q; y = z = 0; } else if (!strcmp(ch, "phase_flip")) { z = q; x = y = 0; } else if (strcmp(ch, "depolarizing")) ph_fail(p, "noise must be depolarizing, bit_flip or phase_flip");
        const double l = pc_rate(p, c, tab, x, y, z, (long)ph_int(p, "shots", 200000, 1, 100000000), &se);
        ph_p(p, "%s noise p = %g per qubit, minimum-weight lookup decoder: logical error rate %.8g%s", ch, q, l, c->n <= 10 ? " (exact sum over all errors)\n" : ""); if (c->n > 10) ph_p(p, " +- %.2g (sampled)\n", se);
        ph_p(p, "%s\n", l < q ? "below p: the code helps at this noise" : "not below p: the code does not help at this noise");
    }
}
