/* ---------- games/poker_core.c: nucleo de poker em funcoes puras (docs/poker.md) ----------
 * Cartas, avaliador de 5 a 7 cartas, percentil das maos iniciais, equidade por Monte Carlo com semente, contas de pote e
 * estatistica com encolhimento. Sem malloc, stdio, threads, relogio nem instrucoes de uma maquina: so inteiros, double, tabelas
 * estaticas e memoria de quem chama, para tambem compilar para WebAssembly (o jogo contra bots). Chame pk_init() antes de tudo.
 * Carta = valor * 4 + naipe: valor 0 = dois ... 12 = as; naipe 0 = c, 1 = d, 2 = h, 3 = s.
 * Uma mao vira um conjunto de 64 bits, 16 por naipe; a nota se compara direto: categoria << 26 | principal << 13 | apoio. */
#include <stdint.h>
#define PK_NC 1326                                  /* combinacoes de duas cartas; indice = b*(b-1)/2 + a, com a < b */
enum { PK_HIGH, PK_PAIR, PK_TWOPAIR, PK_TRIPS, PK_STRAIGHT, PK_FLUSH, PK_FULL, PK_QUADS, PK_SF };
static uint16_t pk_topk[6][8192];                   /* os k valores mais altos do conjunto */
static uint8_t pk_strt[8192];                       /* 0 = sem sequencia; senao valor da carta mais alta (cinco = 3 ... as = 12) */
static uint8_t pk_ca[PK_NC], pk_cb[PK_NC], pk_cls[PK_NC];   /* cartas (a < b) e classe 0..168 de cada combinacao */
static uint64_t pk_bits[PK_NC], pk_m52[PK_NC];      /* conjunto do avaliador e mascara de 52 bits */
static uint8_t pk_ord[169];                         /* classes da mais forte para a mais fraca (equidade contra mao aleatoria) */
static double pk_pcts[169];                         /* percentil da classe: 0 = a mais forte, perto de 1 = a mais fraca */
static int pk_inited;
static const uint16_t pk_vsrand[169] = {
#ifndef PK_NO_TABLES
#include "poker_rank.inc"                           /* gerado por tools/pokertest/genpre.c */
#else
0
#endif
};
static inline uint64_t pk_bit(int c) { return 1ull << ((c & 3) * 16 + (c >> 2)); }
static inline int pk_idx(int a, int b) { return a < b ? b * (b - 1) / 2 + a : a * (a - 1) / 2 + b; }
/* classe: par r*13+r; mesmo naipe alto*13+baixo; naipes diferentes baixo*13+alto */
static int pk_class(int a, int b) {
    int x = a >> 2, y = b >> 2; if (x < y) { const int t = x; x = y; y = t; }
    return (a & 3) == (b & 3) || x == y ? x * 13 + y : y * 13 + x;
}
static int pk_clsn(int cls) { const int x = cls / 13, y = cls % 13; return x == y ? 6 : x > y ? 4 : 12; }
static void pk_init(void) {
    if (pk_inited) return;
    for (int m = 0; m < 8192; m++) {
        for (int k = 1; k <= 5; k++) { int r = m, o = 0; for (int i = 0; i < k && r; i++) { const int b = 31 - __builtin_clz((unsigned)r); o |= 1 << b; r ^= 1 << b; } pk_topk[k][m] = (uint16_t)o; }
        const int e = m << 1 | (m >> 12 & 1);       /* o as tambem vale um */
        for (int h = 13; h >= 4; h--) if ((e >> (h - 4) & 31) == 31) { pk_strt[m] = (uint8_t)(h - 1); break; }
    }
    for (int b = 1; b < 52; b++) for (int a = 0; a < b; a++) {
        const int i = pk_idx(a, b);
        pk_ca[i] = (uint8_t)a; pk_cb[i] = (uint8_t)b; pk_cls[i] = (uint8_t)pk_class(a, b);
        pk_bits[i] = pk_bit(a) | pk_bit(b); pk_m52[i] = 1ull << a | 1ull << b;
    }
    for (int i = 0; i < 169; i++) { int j = i; for (; j > 0 && pk_vsrand[pk_ord[j - 1]] < pk_vsrand[i]; j--) pk_ord[j] = pk_ord[j - 1]; pk_ord[j] = (uint8_t)i; }
    double acc = 0; for (int i = 0; i < 169; i++) { pk_pcts[pk_ord[i]] = (acc + pk_clsn(pk_ord[i]) * 0.5) / PK_NC; acc += pk_clsn(pk_ord[i]); }
    pk_inited = 1;
}
#define PK_SCORE(cat, a, b) ((uint32_t)(cat) << 26 | (uint32_t)(a) << 13 | (uint32_t)(b))
static inline uint32_t pk_eval(uint64_t h) {
    const unsigned s0 = h & 8191, s1 = h >> 16 & 8191, s2 = h >> 32 & 8191, s3 = h >> 48 & 8191;
    const unsigned all = s0 | s1 | s2 | s3;
    unsigned f = 0;
    if (__builtin_popcount(s0) >= 5) f = s0; else if (__builtin_popcount(s1) >= 5) f = s1;
    else if (__builtin_popcount(s2) >= 5) f = s2; else if (__builtin_popcount(s3) >= 5) f = s3;
    if (f && pk_strt[f]) return PK_SCORE(PK_SF, 0, pk_strt[f]);
    const unsigned a = s0 & s1, b = s2 & s3, c = s0 | s1, d = s2 | s3;
    const unsigned two = a | b | (c & d);
    if (!two) {      /* nenhum par */
        if (f) return PK_SCORE(PK_FLUSH, 0, pk_topk[5][f]);
        if (pk_strt[all]) return PK_SCORE(PK_STRAIGHT, 0, pk_strt[all]);
        return PK_SCORE(PK_HIGH, 0, pk_topk[5][all]);
    }
    const unsigned four = a & b, three = (a & d) | (b & c);
    if (four) return PK_SCORE(PK_QUADS, four, pk_topk[1][all & ~four]);
    if (three) {
        const unsigned t = pk_topk[1][three], r = two & ~t;
        if (r) return PK_SCORE(PK_FULL, t, pk_topk[1][r]);
    }
    if (f) return PK_SCORE(PK_FLUSH, 0, pk_topk[5][f]);
    if (pk_strt[all]) return PK_SCORE(PK_STRAIGHT, 0, pk_strt[all]);
    if (three) return PK_SCORE(PK_TRIPS, three, pk_topk[2][all & ~three]);
    if (two & (two - 1)) { const unsigned t = pk_topk[2][two]; return PK_SCORE(PK_TWOPAIR, t, pk_topk[1][all & ~t]); }
    return PK_SCORE(PK_PAIR, two, pk_topk[3][all & ~two]);
}
/* as mesmas contas para uma lista de 5 a 7 cartas; categoria = pk_category(nota), 0..8 */
static uint32_t pk_eval_cards(const uint8_t *c, int n) { uint64_t h = 0; for (int i = 0; i < n; i++) h |= pk_bit(c[i]); return pk_eval(h); }
static int pk_category(uint32_t v) { return (int)(v >> 26); }
/* percentil da mao inicial: 0 = a melhor, 1 = a pior; "melhores X%" e pk_percentile(a, b) <= X */
static double pk_percentile(int a, int b) { return pk_pcts[pk_class(a, b)]; }

/* ---- gerador com semente explicita (splitmix64) ---- */
static inline uint64_t pk_rnd(uint64_t *s) { uint64_t z = (*s += 0x9E3779B97F4A7C15ull); z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull; z = (z ^ z >> 27) * 0x94D049BB133111EBull; return z ^ z >> 31; }
static inline double pk_rndd(uint64_t *s) { return (double)(pk_rnd(s) >> 11) * (1.0 / 9007199254740992.0); }
static inline int pk_rndn(uint64_t *s, int n) { return (int)((pk_rnd(s) >> 32) * (uint64_t)n >> 32); }

/* preenche peso[1326] com as melhores pct (0..1) das maos; a classe do limite entra com peso parcial */
static void pk_top_range(double pct, float *w) {
    double cw[169], left = pct * PK_NC;
    for (int i = 0; i < 169; i++) { const int c = pk_ord[i], n = pk_clsn(c); const double t = left >= n ? 1 : left > 0 ? left / n : 0; cw[c] = t; left -= n; }
    for (int i = 0; i < PK_NC; i++) w[i] = (float)cw[pk_cls[i]];
}
/* raiz por Newton: sem depender da biblioteca matematica */
static double pk_root(double x) { if (x <= 0) return 0; double r = x > 1 ? x : 1; for (int i = 0; i < 60; i++) { const double n = 0.5 * (r + x / r); if (n >= r) break; r = n; } return r; }
/* equidade do heroi por Monte Carlo. hero: 2 cartas; board: nb (0, 3, 4 ou 5) cartas; nv adversarios (1 a 8); ranges: nv vetores
 * peso[1326] seguidos (nv * 1326 floats), ou NULL = maos aleatorias. out[0] = vitoria sozinho, out[1] = empate, out[2] = equidade
 * (fracao do pote), out[3] = erro padrao da equidade. Devolve as amostras feitas; 0 = as faixas nao cabem nas cartas que restam.
 * As amostras em que duas maos disputam a mesma carta sao descartadas inteiras: a distribuicao conjunta fica certa. */
static int pk_equity_mc(const uint8_t *hero, const uint8_t *board, int nb, int nv, const float *ranges, int iters, uint64_t seed, double *out) {
    uint64_t used0 = 1ull << hero[0] | 1ull << hero[1], bb = 0;
    const uint64_t hb = pk_bit(hero[0]) | pk_bit(hero[1]);
    for (int i = 0; i < nb; i++) { used0 |= 1ull << board[i]; bb |= pk_bit(board[i]); }
    float top[8] = {0};
    out[0] = out[1] = out[2] = out[3] = 0;
    if (nv < 1 || nv > 8) return 0;
    if (ranges) for (int v = 0; v < nv; v++) { const float *w = ranges + v * PK_NC; for (int i = 0; i < PK_NC; i++) if (!(pk_m52[i] & used0) && w[i] > top[v]) top[v] = w[i]; if (top[v] <= 0) return 0; }
    int done = 0; double win = 0, tie = 0, eq = 0, eq2 = 0; long long tries = 0; const long long lim = (long long)iters * 2000;
    while (done < iters && tries++ < lim) {
        uint64_t used = used0, vb[8]; int ok = 1;
        for (int v = 0; v < nv && ok; v++) {
            if (!ranges) {
                int a, b; do a = pk_rndn(&seed, 52); while (used >> a & 1); used |= 1ull << a;
                do b = pk_rndn(&seed, 52); while (used >> b & 1); used |= 1ull << b;
                vb[v] = pk_bit(a) | pk_bit(b); continue;
            }
            const float *w = ranges + v * PK_NC; int i = -1;
            for (int t = 0; t < 200000; t++) { const int k = pk_rndn(&seed, PK_NC); if (w[k] > 0 && !(pk_m52[k] & used0) && pk_rndd(&seed) * top[v] < w[k]) { i = k; break; } }
            if (i < 0 || (pk_m52[i] & used)) { ok = 0; break; }
            used |= pk_m52[i]; vb[v] = pk_bits[i];
        }
        if (!ok) continue;
        uint64_t b = bb;
        for (int k = nb; k < 5; k++) { int c; do c = pk_rndn(&seed, 52); while (used >> c & 1); used |= 1ull << c; b |= pk_bit(c); }
        const uint32_t h = pk_eval(hb | b); int same = 1, lost = 0;
        for (int v = 0; v < nv; v++) { const uint32_t x = pk_eval(vb[v] | b); if (x > h) { lost = 1; break; } same += x == h; }
        done++;
        if (!lost) { const double e = 1.0 / same; if (same == 1) win++; else tie++; eq += e; eq2 += e * e; }
    }
    if (!done) return 0;
    out[0] = win / done; out[1] = tie / done; out[2] = eq / done;
    const double var = eq2 / done - out[2] * out[2]; out[3] = pk_root(var / done);
    return done;
}

/* ---- contas de pote (pot = fichas no meio antes da acao, ja com a aposta do adversario) ---- */
static double pk_pot_odds(double pot, double call) { return call > 0 ? call / (pot + call) : 0; }              /* equidade minima para pagar */
static double pk_ev_call(double pot, double call, double eq) { return eq * (pot + call) - call; }
static double pk_ev_bet(double pot, double bet, double eq_called, double fold) { return fold * pot + (1 - fold) * (eq_called * (pot + 2 * bet) - bet); }
static double pk_mdf(double pot, double bet) { return pot / (pot + bet); }                                     /* defesa minima contra uma aposta bet em pot */
static double pk_breakeven_fold(double pot, double bet) { return bet / (pot + bet); }

/* ---- estatistica com encolhimento e perfil: contagens de poucas maos puxadas para um valor tipico ---- */
typedef struct { int hands, vpip, pfr, threeb, threeb_opp, aggr, calls, folds; } PkCount;   /* aggr: apostas e aumentos depois do flop */
static double pk_shrink(double hits, double n, double prior, double strength) { return (hits + prior * strength) / (n + strength); }
enum { PK_UNKNOWN, PK_NIT, PK_TAG, PK_LAG, PK_STATION, PK_MANIAC, PK_BALANCED, PK_NPROF };
/* out: 0 vpip, 1 pfr, 2 3bet, 3 frequencia de agressao depois do flop (todas 0..1, encolhidas). Devolve o perfil PK_* */
static int pk_profile(const PkCount *c, double *out) {
    const double v = pk_shrink(c->vpip, c->hands, 0.27, 12), p = pk_shrink(c->pfr, c->hands, 0.18, 12);
    const double t = pk_shrink(c->threeb, c->threeb_opp, 0.07, 15), a = pk_shrink(c->aggr, c->aggr + c->calls + c->folds, 0.35, 12);
    if (out) { out[0] = v; out[1] = p; out[2] = t; out[3] = a; }
    if (c->hands < 15) return PK_UNKNOWN;
    if (v < 0.17) return PK_NIT;
    if (v >= 0.45 && p >= 0.30 && a >= 0.45) return PK_MANIAC;
    if (v >= 0.32 && p < v * 0.5) return PK_STATION;
    if (v >= 0.29) return PK_LAG;
    if (v < 0.23 && p >= v * 0.6) return PK_TAG;
    return PK_BALANCED;
}
