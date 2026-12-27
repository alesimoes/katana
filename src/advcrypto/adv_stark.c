/* advcrypto/adv_stark.c: um STARK didatico completo (o exemplo publico "STARK 101" da StarkWare), sem confianca na cerimonia.
 *   Afirmacao: a sequencia a0 = 1, a1 = 3141592, a(n+2) = a(n+1)^2 + a(n)^2 no corpo de p = 3 * 2^30 + 1 chega em
 *   a(1022) = 2338775057. Passos:
 *   1. traco: os 1023 valores; interpolados num polinomio f de grau <= 1022 sobre o subgrupo G de ordem 1024 (g = 5^(3*2^20));
 *   2. extensao: f avaliado na classe lateral 5*H, |H| = 8192 (fator 8); compromisso de Merkle (SHA-256) das avaliacoes;
 *   3. restricoes viram quocientes que so sao polinomios se o traco for honesto: (f - 1)/(x - 1), (f - 2338775057)/(x - g^1022)
 *      e (f(g^2 x) - f(g x)^2 - f(x)^2) / ((x^1024 - 1)/((x - g^1021)(x - g^1022)(x - g^1023))); combinacao aleatoria CP;
 *   4. FRI: CP e dobrado 10 vezes (f(x) e f(-x) -> f'(x^2) com um desafio beta), cada camada com o seu Merkle, ate um
 *      polinomio constante; o verificador sorteia posicoes e confere caminhos de Merkle, a formula do CP e cada dobra.
 *   Tudo nao interativo por Fiat-Shamir (canal SHA-256). Seguranca: so hash; nada de emparelhamento nem lixo toxico.
 * AVISO: codigo de estudo, nao auditado. Corpo de 32 bits e poucas consultas: a seguranca estatistica e baixa de proposito
 * (alguns bits por consulta); nao use como sistema de prova real. */

#define ADSTK_P 3221225473u                       /* 3 * 2^30 + 1 */
#define ADSTK_T 1023                              /* tamanho do traco */
#define ADSTK_N 1024                              /* |G| */
#define ADSTK_L 8192                              /* |H| (dominio de avaliacao) */
#define ADSTK_LAYERS 11                           /* CP e 10 dobras: 8192 ... 8 */
#define ADSTK_Q 8                                 /* consultas */
static uint32_t adstk_mul(uint32_t a, uint32_t b) { return (uint32_t)((uint64_t)a * b % ADSTK_P); }
static uint32_t adstk_add(uint32_t a, uint32_t b) { uint64_t s = (uint64_t)a + b; return (uint32_t)(s >= ADSTK_P ? s - ADSTK_P : s); }
static uint32_t adstk_sub(uint32_t a, uint32_t b) { return a >= b ? a - b : a + ADSTK_P - b; }
static uint32_t adstk_pow(uint32_t a, uint64_t e) { uint32_t r = 1; while (e) { if (e & 1) r = adstk_mul(r, a); a = adstk_mul(a, a); e >>= 1; } return r; }
static uint32_t adstk_inv(uint32_t a) { return adstk_pow(a, ADSTK_P - 2); }

/* NTT de tamanho n (potencia de 2) com raiz w de ordem n, no lugar */
static void adstk_ntt(uint32_t *a, int n, uint32_t w) {
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { uint32_t t = a[i]; a[i] = a[j]; a[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) {
        uint32_t wl = adstk_pow(w, (uint64_t)(n / len));
        for (int i = 0; i < n; i += len) { uint32_t ww = 1; for (int k = 0; k < len / 2; k++) { uint32_t u = a[i + k], v = adstk_mul(a[i + k + len / 2], ww); a[i + k] = adstk_add(u, v); a[i + k + len / 2] = adstk_sub(u, v); ww = adstk_mul(ww, wl); } }
    }
}

/* ---- Merkle sobre valores de 32 bits ---- */
typedef struct { int n; uint8_t (*node)[32]; } AdStkTree;          /* node[1] e a raiz; folhas em node[n .. 2n) */
static void adstk_leaf(uint32_t v, uint8_t out[32]) { uint8_t b[5] = { 0, (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; adv_sha256(b, 5, out); }
static void adstk_tree(AdStkTree *t, const uint32_t *v, int n) {
    t->n = n; t->node = malloc((size_t)2 * n * 32);
    for (int i = 0; i < n; i++) adstk_leaf(v[i], t->node[n + i]);
    for (int i = n - 1; i >= 1; i--) { uint8_t b[65]; b[0] = 1; memcpy(b + 1, t->node[2 * i], 32); memcpy(b + 33, t->node[2 * i + 1], 32); adv_sha256(b, 65, t->node[i]); }
}
static void adstk_free(AdStkTree *t) { free(t->node); t->node = NULL; }
#define ADSTK_DEPTH 13
typedef struct { uint32_t v; uint8_t path[ADSTK_DEPTH][32]; } AdStkOpen;
static void adstk_open(const AdStkTree *t, const uint32_t *vals, int idx, AdStkOpen *o) {
    o->v = vals[idx];
    for (int i = t->n + idx, d = 0; i > 1; i >>= 1, d++) memcpy(o->path[d], t->node[i ^ 1], 32);
}
static int adstk_check(const uint8_t root[32], int n, int idx, const AdStkOpen *o) {
    uint8_t h[32], b[65]; adstk_leaf(o->v, h);
    for (int i = n + idx, d = 0; i > 1; i >>= 1, d++) {
        b[0] = 1;
        if (i & 1) { memcpy(b + 1, o->path[d], 32); memcpy(b + 33, h, 32); } else { memcpy(b + 1, h, 32); memcpy(b + 33, o->path[d], 32); }
        adv_sha256(b, 65, h);
    }
    return !memcmp(h, root, 32);
}

/* ---- canal de Fiat-Shamir ---- */
typedef struct { uint8_t st[32]; } AdStkCh;
static void adstk_ch_init(AdStkCh *c) { adv_sha256("katana-adv/stark101", 19, c->st); }
static void adstk_ch_send(AdStkCh *c, const void *d, size_t n) { AdvSha256 s; adv_sha256_init(&s); adv_sha256_update(&s, c->st, 32); adv_sha256_update(&s, d, n); adv_sha256_final(&s, c->st); }
static uint32_t adstk_ch_field(AdStkCh *c) {
    uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | c->st[i];
    adstk_ch_send(c, "r", 1);
    return (uint32_t)(v % ADSTK_P);
}

typedef struct {
    uint8_t root_f[32], root[ADSTK_LAYERS][32];   /* traco estendido; CP e camadas do FRI */
    uint32_t last;                                /* valor constante da ultima camada */
    int idx[ADSTK_Q];
    AdStkOpen f0[ADSTK_Q], f1[ADSTK_Q], f2[ADSTK_Q];                /* f(x), f(gx), f(g^2 x) */
    AdStkOpen lay[ADSTK_Q][ADSTK_LAYERS], sib[ADSTK_Q][ADSTK_LAYERS];
} AdStkProof;

static uint32_t adstk_g(void) { return adstk_pow(5, 3ull << 20); }
static uint32_t adstk_h(void) { return adstk_pow(5, (ADSTK_P - 1) / ADSTK_L); }
/* traco a partir de a1; devolve a(1022) */
static uint32_t adstk_trace(uint32_t a1, uint32_t *a) {
    a[0] = 1; a[1] = a1;
    for (int i = 2; i < ADSTK_T; i++) a[i] = adstk_add(adstk_mul(a[i - 1], a[i - 1]), adstk_mul(a[i - 2], a[i - 2]));
    return a[ADSTK_T - 1];
}
/* coeficientes de f (grau <= 1022) que passa por (g^j, a_j), j < 1023: Lagrange com pesos baricentricos do subgrupo */
static void adstk_interp(const uint32_t *a, uint32_t *coef) {
    uint32_t g = adstk_g(), glast = adstk_pow(g, ADSTK_N - 1), ninv = adstk_inv(ADSTK_N), x = 1;
    static uint32_t ell[ADSTK_N + 1], q[ADSTK_N];
    /* ell(x) = (x^1024 - 1)/(x - g^1023) = soma de g^(1023 (1023 - k)) x^k ... calculado por divisao sintetica */
    static uint32_t num[ADSTK_N + 1];
    memset(num, 0, sizeof num); num[0] = ADSTK_P - 1; num[ADSTK_N] = 1;
    ell[ADSTK_N - 1] = num[ADSTK_N];
    for (int k = ADSTK_N - 1; k >= 1; k--) ell[k - 1] = adstk_add(num[k], adstk_mul(ell[k], glast));
    memset(coef, 0, sizeof(uint32_t) * ADSTK_N);
    for (int j = 0; j < ADSTK_T; j++, x = adstk_mul(x, g)) {
        /* peso: x_j (x_j - g^1023) / N, e ell(x)/(x - x_j) por divisao sintetica */
        uint32_t w = adstk_mul(adstk_mul(x, adstk_sub(x, glast)), ninv), c = adstk_mul(w, a[j]);
        q[ADSTK_N - 2] = ell[ADSTK_N - 1];
        for (int k = ADSTK_N - 2; k >= 1; k--) q[k - 1] = adstk_add(ell[k], adstk_mul(q[k], x));
        for (int k = 0; k < ADSTK_N - 1; k++) coef[k] = adstk_add(coef[k], adstk_mul(c, q[k]));
    }
}
/* avalia coef (grau < 1024) na classe lateral 5*H */
static void adstk_lde(const uint32_t *coef, uint32_t *ev) {
    uint32_t s = 1;
    memset(ev, 0, sizeof(uint32_t) * ADSTK_L);
    for (int i = 0; i < ADSTK_N; i++) { ev[i] = adstk_mul(coef[i], s); s = adstk_mul(s, 5); }
    adstk_ntt(ev, ADSTK_L, adstk_h());
}
/* CP num ponto, a partir de f(x), f(gx), f(g^2 x) */
static uint32_t adstk_cp(uint32_t x, uint32_t fx, uint32_t fgx, uint32_t fg2x, uint32_t claim, const uint32_t al[3]) {
    uint32_t g = adstk_g(), g1021 = adstk_pow(g, 1021), g1022 = adstk_pow(g, 1022), g1023 = adstk_pow(g, 1023);
    uint32_t p0 = adstk_mul(adstk_sub(fx, 1), adstk_inv(adstk_sub(x, 1)));
    uint32_t p1 = adstk_mul(adstk_sub(fx, claim), adstk_inv(adstk_sub(x, g1022)));
    uint32_t numr = adstk_sub(adstk_sub(fg2x, adstk_mul(fgx, fgx)), adstk_mul(fx, fx));
    uint32_t den = adstk_mul(adstk_sub(adstk_pow(x, ADSTK_N), 1), adstk_inv(adstk_mul(adstk_mul(adstk_sub(x, g1021), adstk_sub(x, g1022)), adstk_sub(x, g1023))));
    uint32_t p2 = adstk_mul(numr, adstk_inv(den));
    return adstk_add(adstk_add(adstk_mul(al[0], p0), adstk_mul(al[1], p1)), adstk_mul(al[2], p2));
}
/* dobra: valores no dominio de tamanho n (pontos dom), saida n/2 */
static void adstk_fold(const uint32_t *v, const uint32_t *dom, int n, uint32_t beta, uint32_t *out, uint32_t *dom_out) {
    uint32_t inv2 = adstk_inv(2);
    for (int i = 0; i < n / 2; i++) {
        uint32_t a = v[i], b = v[i + n / 2], x = dom[i];
        uint32_t even = adstk_mul(adstk_add(a, b), inv2), odd = adstk_mul(adstk_sub(a, b), adstk_inv(adstk_mul(2, x)));
        out[i] = adstk_add(even, adstk_mul(beta, odd));
        dom_out[i] = adstk_mul(x, x);
    }
}
static void adstk_prove(uint32_t a1, uint32_t claim, AdStkProof *pf) {
    static uint32_t a[ADSTK_T], coef[ADSTK_N], fev[ADSTK_L], lay[ADSTK_LAYERS][ADSTK_L], dom[ADSTK_LAYERS][ADSTK_L];
    AdStkTree tf, tl[ADSTK_LAYERS]; AdStkCh ch; uint32_t al[3], h = adstk_h(), x = 5;
    adstk_trace(a1, a); adstk_interp(a, coef); adstk_lde(coef, fev);
    adstk_tree(&tf, fev, ADSTK_L); memcpy(pf->root_f, tf.node[1], 32);
    adstk_ch_init(&ch); adstk_ch_send(&ch, pf->root_f, 32);
    for (int i = 0; i < 3; i++) al[i] = adstk_ch_field(&ch);
    for (int i = 0; i < ADSTK_L; i++, x = adstk_mul(x, h)) {
        dom[0][i] = x;
        lay[0][i] = adstk_cp(x, fev[i], fev[(i + 8) % ADSTK_L], fev[(i + 16) % ADSTK_L], claim, al);
    }
    adstk_tree(&tl[0], lay[0], ADSTK_L); memcpy(pf->root[0], tl[0].node[1], 32); adstk_ch_send(&ch, pf->root[0], 32);
    for (int k = 1, n = ADSTK_L; k < ADSTK_LAYERS; k++, n /= 2) {
        uint32_t beta = adstk_ch_field(&ch);
        adstk_fold(lay[k - 1], dom[k - 1], n, beta, lay[k], dom[k]);
        adstk_tree(&tl[k], lay[k], n / 2); memcpy(pf->root[k], tl[k].node[1], 32); adstk_ch_send(&ch, pf->root[k], 32);
    }
    pf->last = lay[ADSTK_LAYERS - 1][0];
    { uint8_t b[4] = { (uint8_t)(pf->last >> 24), (uint8_t)(pf->last >> 16), (uint8_t)(pf->last >> 8), (uint8_t)pf->last }; adstk_ch_send(&ch, b, 4); }
    for (int q = 0; q < ADSTK_Q; q++) {
        int idx = (int)(adstk_ch_field(&ch) % ADSTK_L);
        pf->idx[q] = idx;
        adstk_open(&tf, fev, idx, &pf->f0[q]); adstk_open(&tf, fev, (idx + 8) % ADSTK_L, &pf->f1[q]); adstk_open(&tf, fev, (idx + 16) % ADSTK_L, &pf->f2[q]);
        for (int k = 0, n = ADSTK_L; k < ADSTK_LAYERS; k++, n /= 2) {
            int j = idx % n;
            adstk_open(&tl[k], lay[k], j, &pf->lay[q][k]);
            adstk_open(&tl[k], lay[k], (j + n / 2) % n, &pf->sib[q][k]);
        }
    }
    adstk_free(&tf); for (int k = 0; k < ADSTK_LAYERS; k++) adstk_free(&tl[k]);
}
/* 1 se aceita; why recebe o motivo da rejeicao */
static int adstk_verify(uint32_t claim, const AdStkProof *pf, const char **why) {
    AdStkCh ch; uint32_t al[3], beta[ADSTK_LAYERS], h = adstk_h(), inv2 = adstk_inv(2);
    adstk_ch_init(&ch); adstk_ch_send(&ch, pf->root_f, 32);
    for (int i = 0; i < 3; i++) al[i] = adstk_ch_field(&ch);
    adstk_ch_send(&ch, pf->root[0], 32);
    for (int k = 1; k < ADSTK_LAYERS; k++) { beta[k] = adstk_ch_field(&ch); adstk_ch_send(&ch, pf->root[k], 32); }
    { uint8_t b[4] = { (uint8_t)(pf->last >> 24), (uint8_t)(pf->last >> 16), (uint8_t)(pf->last >> 8), (uint8_t)pf->last }; adstk_ch_send(&ch, b, 4); }
    for (int q = 0; q < ADSTK_Q; q++) {
        int idx = (int)(adstk_ch_field(&ch) % ADSTK_L);
        if (idx != pf->idx[q]) { *why = "query positions differ from the channel"; return 0; }
        if (!adstk_check(pf->root_f, ADSTK_L, idx, &pf->f0[q]) || !adstk_check(pf->root_f, ADSTK_L, (idx + 8) % ADSTK_L, &pf->f1[q]) ||
            !adstk_check(pf->root_f, ADSTK_L, (idx + 16) % ADSTK_L, &pf->f2[q])) { *why = "trace Merkle path"; return 0; }
        uint32_t x = adstk_mul(5, adstk_pow(h, (uint64_t)idx));
        if (adstk_cp(x, pf->f0[q].v, pf->f1[q].v, pf->f2[q].v, claim, al) != pf->lay[q][0].v) { *why = "composition polynomial does not match the trace"; return 0; }
        for (int k = 0, n = ADSTK_L; k < ADSTK_LAYERS; k++, n /= 2) {
            int j = idx % n, js = (j + n / 2) % n;
            if (!adstk_check(pf->root[k], n, j, &pf->lay[q][k]) || !adstk_check(pf->root[k], n, js, &pf->sib[q][k])) { *why = "FRI Merkle path"; return 0; }
            if (k == ADSTK_LAYERS - 1) { if (pf->lay[q][k].v != pf->last || pf->sib[q][k].v != pf->last) { *why = "last FRI layer is not constant"; return 0; } break; }
            /* x neste nivel: (5 h^j)^(2^k); f(x) e f(-x) conforme j esteja na primeira ou na segunda metade */
            uint32_t xk = adstk_pow(adstk_mul(5, adstk_pow(h, (uint64_t)j)), 1ull << k);
            uint32_t fa = pf->lay[q][k].v, fb = pf->sib[q][k].v;
            if (j >= n / 2) { uint32_t t = fa; fa = fb; fb = t; xk = ADSTK_P - xk; }
            uint32_t even = adstk_mul(adstk_add(fa, fb), inv2), odd = adstk_mul(adstk_sub(fa, fb), adstk_inv(adstk_mul(2, xk)));
            if (adstk_add(even, adstk_mul(beta[k + 1], odd)) != pf->lay[q][k + 1].v) { *why = "FRI folding is inconsistent"; return 0; }
        }
    }
    *why = "accepted";
    return 1;
}

static void adv_stark_test(void) {
    adv_t_group = "stark";
    static uint32_t a[ADSTK_T], coef[ADSTK_N]; static AdStkProof pf, bad; const char *why = "";
    uint32_t g = adstk_g(), h = adstk_h();
    adv_check(adstk_trace(3141592, a) == 2338775057u, "trace: a(1022) = 2338775057 for a0 = 1, a1 = 3141592 (the published STARK 101 value)");
    adv_check(adstk_pow(g, 1024) == 1 && adstk_pow(g, 512) != 1 && adstk_pow(h, 8192) == 1 && adstk_pow(h, 4096) != 1 && adstk_pow(h, 8) == g,
              "g = 5^(3*2^20) has order 1024, h has order 8192, and g = h^8");
    adstk_interp(a, coef);
    {
        int ok = 1; uint32_t x = 1;
        for (int j = 0; j < ADSTK_T && ok; j += 101, x = adstk_pow(g, (uint64_t)j)) { uint32_t y = 0; for (int k = ADSTK_N - 1; k >= 0; k--) y = adstk_add(adstk_mul(y, x), coef[k]); if (y != a[j]) ok = 0; }
        adv_check(ok && coef[ADSTK_N - 1] == 0, "interpolation: f(g^j) = a_j and deg f <= 1022");
    }
    adstk_prove(3141592, 2338775057u, &pf);
    adv_check(adstk_verify(2338775057u, &pf, &why), "STARK proof (8 FRI queries, 11 Merkle-committed layers) verifies");
    adv_check(!adstk_verify(2338775056u, &pf, &why), "the proof does not verify for another claimed a(1022)");
    bad = pf; bad.f1[3].v ^= 1;
    adv_check(!adstk_verify(2338775057u, &bad, &why) && !strcmp(why, "trace Merkle path"), "a changed trace value breaks its Merkle path");
    bad = pf; bad.last = adstk_add(bad.last, 1);
    adv_check(!adstk_verify(2338775057u, &bad, &why), "a changed final FRI constant is rejected");
    /* traco desonesto: a1 = 3141593 com a mesma afirmacao; os quocientes nao sao polinomios e o FRI nao fecha */
    adstk_prove(3141593, 2338775057u, &bad);
    adv_check(!adstk_verify(2338775057u, &bad, &why), "a dishonest trace (a1 = 3141593) claiming 2338775057 is caught by FRI");
}
