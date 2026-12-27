/* ---------- games/pokerwasm.c: o nucleo de poker (poker_core.c) para o navegador ----------
 * Unidade de compilacao propria, fora do binario do katana: tools/genpoker.sh gera data/game/poker/src/mathwasm.js (WebAssembly em
 * base64). Aqui so ha a passagem de dados por memoria fixa; toda a conta e do nucleo. */
#include <stddef.h>
#include "poker_core.c"
#define PKW(name) __attribute__((export_name(#name))) name
static uint8_t w_cards[8];
static float w_ranges[8 * PK_NC];
static double w_out[8];
static uint32_t w_scores[PK_NC];

void *memset(void *d, int c, size_t n) { volatile uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { volatile uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }

void PKW(pkw_init)(void) { pk_init(); }
uint8_t *PKW(pkw_cards)(void) { return w_cards; }
float *PKW(pkw_ranges)(void) { return w_ranges; }
double *PKW(pkw_out)(void) { return w_out; }
uint32_t *PKW(pkw_scoreptr)(void) { return w_scores; }
int PKW(pkw_index)(int a, int b) { return pk_idx(a, b); }
uint32_t PKW(pkw_eval)(int n) { return pk_eval_cards(w_cards, n); }
int PKW(pkw_category)(uint32_t v) { return pk_category(v); }
double PKW(pkw_percentile)(int a, int b) { return pk_percentile(a, b); }
void PKW(pkw_top)(int k, double pct) { pk_top_range(pct, w_ranges + k * PK_NC); }
/* nota de cada combinacao com o bordo em w_cards[0..nb); 0 = usa carta do bordo */
void PKW(pkw_scores)(int nb) {
    uint64_t b = 0, m = 0;
    for (int i = 0; i < nb; i++) { b |= pk_bit(w_cards[i]); m |= 1ull << w_cards[i]; }
    for (int i = 0; i < PK_NC; i++) w_scores[i] = pk_m52[i] & m ? 0 : pk_eval(b | pk_bits[i]);
}
/* w_cards = heroi (2) e bordo (nb); faixas em w_ranges */
int PKW(pkw_equity)(int nb, int nv, int iters, uint32_t seed) { return pk_equity_mc(w_cards, w_cards + 2, nb, nv, w_ranges, iters, seed, w_out); }
double PKW(pkw_pot_odds)(double pot, double call) { return pk_pot_odds(pot, call); }
double PKW(pkw_ev_call)(double pot, double call, double eq) { return pk_ev_call(pot, call, eq); }
int PKW(pkw_profile)(int hands, int vpip, int pfr, int threeb, int threeb_opp, int aggr, int calls, int folds) {
    const PkCount c = {hands, vpip, pfr, threeb, threeb_opp, aggr, calls, folds};
    return pk_profile(&c, w_out);
}
