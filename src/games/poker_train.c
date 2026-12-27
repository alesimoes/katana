/* ---------- games/poker_train.c: mesa de treino contra bots (docs/poker.md) ----------
 * Aqui pode haver conselho durante a mao porque todos os adversarios sao bots deste arquivo. A mesa da as proprias cartas: nao ha
 * argumento para cartas, mesa ou acoes de fora, entao o conselho nao serve para uma partida de verdade.
 * O estado fica num arquivo pequeno (~/.katana/poker-train.txt): o comeco da mao, a semente e as acoes do usuario; a mao e refeita
 * do comeco a cada chamada (os bots decidem sempre igual com a mesma semente). Valores internos em centesimos de big blind. */
typedef struct { const char *name, *what; double open, call, threeb, aggr, bluff, loose; } PkBot;
static const PkBot g_pk_bots[] = {
    {"nit",      "very tight, folds without a strong hand",          0.60, 0.55, 0.025, 0.45, 0.03, -0.06},
    {"tag",      "tight and aggressive",                             1.00, 0.80, 0.060, 0.70, 0.15,  0.00},
    {"lag",      "loose and aggressive",                             1.50, 1.10, 0.110, 0.80, 0.28,  0.03},
    {"station",  "calls too much, rarely raises",                    0.45, 2.40, 0.020, 0.25, 0.04,  0.14},
    {"maniac",   "raises and bluffs far too much",                   2.40, 1.60, 0.200, 0.92, 0.50,  0.08},
    {"balanced", "no large leak",                                    1.10, 1.00, 0.075, 0.65, 0.20,  0.01},
};
#define PK_NBOTS ((int)(sizeof g_pk_bots / sizeof g_pk_bots[0]))
#define PKT_MAX 6
typedef struct {
    int n, btn, hand, bot[PKT_MAX], hints; long start[PKT_MAX], stack0; uint64_t seed;      /* gravado */
    int nact; char act[60][16];                                                           /* acoes do usuario nesta mao */
    /* refeito a cada chamada */
    int c[PKT_MAX][2], board[5], nb, live[PKT_MAX], raised[PKT_MAX], called[PKT_MAX], post[PKT_MAX]; long st[PKT_MAX], put[PKT_MAX], sp[PKT_MAX], minr, pot; int street, nr, acted[PKT_MAX], over; uint64_t rng;
    XmS log, notes;
} PkT;
static const char *pkt_name(const PkT *t, int i) { static char b[8][32]; static int k; if (!i) return "you"; char *o = b[k = (k + 1) & 7]; snprintf(o, 32, "bot%d (%s)", i, g_pk_bots[t->bot[i]].name); return o; }
static const char *pkt_pos(const PkT *t, int i) { const int d = (i - t->btn + t->n) % t->n; if (t->n == 2) return d ? "BB" : "BTN/SB"; static const char *const p[] = {"BTN", "SB", "BB", "UTG", "HJ", "CO"}; return d == t->n - 1 && d >= 3 ? "CO" : p[d]; }
static int pkt_behind(const PkT *t, int i) { const int d = (i - t->btn + t->n) % t->n; if (t->n == 2) return d ? 0 : 1; return d == 0 ? 2 : d == 1 ? 1 : d == 2 ? 0 : t->n - d + 2; }
static void pkt_path(char *o, size_t cap) {
    const char *d = getenv("KATANA_POKER_DIR"); if (d && *d) { snprintf(o, cap, "%s/poker-train.txt", d); return; }
#ifdef _WIN32
    const char *h = getenv("USERPROFILE");
#else
    const char *h = getenv("HOME");
#endif
    snprintf(o, cap, "%s/.katana/poker-train.txt", h && *h ? h : ".");
}
static void pkt_save(const PkT *t) {
    char p[1200]; pkt_path(p, sizeof p); FILE *f = fopen(p, "w"); if (!f) xm_fail("cannot write the training table to %s. Create that folder or set KATANA_POKER_DIR.", p);
    fprintf(f, "poker-train 1\n%d %d %d %d %ld %llu\n", t->n, t->btn, t->hand, t->hints, t->stack0, (unsigned long long)t->seed);
    for (int i = 0; i < t->n; i++) fprintf(f, "%d %ld\n", t->bot[i], t->start[i]);
    fprintf(f, "%d\n", t->nact); for (int i = 0; i < t->nact; i++) fprintf(f, "%s\n", t->act[i]);
    fclose(f);
}
static int pkt_load(PkT *t) {
    char p[1200]; pkt_path(p, sizeof p); FILE *f = fopen(p, "r"); if (!f) return 0; memset(t, 0, sizeof *t); int v = 0; unsigned long long s = 0;
    int ok = fscanf(f, "poker-train %d %d %d %d %d %ld %llu", &v, &t->n, &t->btn, &t->hand, &t->hints, &t->stack0, &s) == 7 && v == 1 && t->n >= 2 && t->n <= PKT_MAX && t->btn >= 0 && t->btn < t->n; t->seed = s;
    for (int i = 0; ok && i < t->n; i++) ok = fscanf(f, "%d %ld", &t->bot[i], &t->start[i]) == 2 && t->bot[i] >= 0 && t->bot[i] < PK_NBOTS && t->start[i] > 0;
    ok = ok && fscanf(f, "%d", &t->nact) == 1 && t->nact >= 0 && t->nact <= 60; for (int i = 0; ok && i < t->nact; i++) ok = fscanf(f, "%15s", t->act[i]) == 1;
    fclose(f); return ok;
}
static long pkt_high(const PkT *t) { long m = 0; for (int i = 0; i < t->n; i++) if (t->sp[i] > m) m = t->sp[i]; return m; }
static int pkt_nlive(const PkT *t) { int k = 0; for (int i = 0; i < t->n; i++) k += t->live[i]; return k; }
static void pkt_pay(PkT *t, int i, long a) { if (a > t->st[i]) a = t->st[i]; t->st[i] -= a; t->put[i] += a; t->sp[i] += a; t->pot += a; }
/* faixa que o conselho e os bots supoem para um jogador, pelo que ele fez */
static double pkt_range_pct(const PkT *t, int i, int known) {
    const PkBot *b = &g_pk_bots[known && i ? t->bot[i] : PK_NBOTS - 1]; double p = 1; const int bh = pkt_behind(t, i);
    if (t->raised[i] >= 2) p = b->threeb * 1.2; else if (t->raised[i] == 1) p = pk_open_pct(bh) / 100 * b->open; else if (t->called[i]) p = 0.28 * b->call;
    for (int k = 0; k < t->post[i]; k++) p *= 0.6;
    return p < 0.02 ? 0.02 : p > 1 ? 1 : p;
}
static double pkt_equity(const PkT *t, int me, int known, int iters, uint64_t seed) {
    float *w = (float *)xm_alloc(sizeof(float) * PK_NC * PKT_MAX); int nv = 0; for (int i = 0; i < t->n; i++) if (i != me && t->live[i]) pk_top_range(pkt_range_pct(t, i, known), w + PK_NC * nv++);
    const uint8_t h[2] = {(uint8_t)t->c[me][0], (uint8_t)t->c[me][1]}; uint8_t b[5]; for (int i = 0; i < t->nb; i++) b[i] = (uint8_t)t->board[i];
    double o[4]; const int k = pk_equity_mc(h, b, t->nb, nv, w, iters, seed, o); xm_free(w); return k ? o[2] : 0.5;
}
/* uma acao: 'f', 'c' (passa ou paga), 'r' ate o total to nesta rua */
static void pkt_do(PkT *t, int i, char a, long to) {
    const long hi = pkt_high(t), need = hi - t->sp[i]; t->acted[i] = 1;
    if (a == 'r' && (to <= hi || t->st[i] <= need)) a = 'c';
    if (a == 'f' && need <= 0) a = 'c';
    if (a == 'f') { t->live[i] = 0; xs_printf(&t->log, "%s: folds\n", pkt_name(t, i)); return; }
    if (a == 'c') { if (need <= 0) { xs_printf(&t->log, "%s: checks\n", pkt_name(t, i)); return; } const int ai = need >= t->st[i]; const long x = ai ? t->st[i] : need; pkt_pay(t, i, need); if (!t->street) t->called[i] = 1; xs_printf(&t->log, "%s: calls %.4g%s\n", pkt_name(t, i), x / 100.0, ai ? " (all-in)" : ""); return; }
    if (to < hi + t->minr) to = hi + t->minr;
    if (to > t->sp[i] + t->st[i]) to = t->sp[i] + t->st[i];
    if (to - hi > t->minr) t->minr = to - hi;
    pkt_pay(t, i, to - t->sp[i]); t->nr++; if (t->street) t->post[i]++; else { t->raised[i] = t->nr; }
    for (int k = 0; k < t->n; k++) if (k != i) t->acted[k] = 0;
    xs_printf(&t->log, "%s: %s %.4g%s\n", pkt_name(t, i), hi ? "raises to" : "bets", to / 100.0, t->st[i] ? "" : " (all-in)");
}
static void pkt_bot(PkT *t, int i) {
    const PkBot *b = &g_pk_bots[t->bot[i]]; const long hi = pkt_high(t), need = hi - t->sp[i], pay = need < t->st[i] ? need : t->st[i]; const double u = pk_rndd(&t->rng), odds = pk_pot_odds((double)t->pot, (double)pay);
    if (!t->street) {
        const double p = pk_percentile(t->c[i][0], t->c[i][1]); int limp = 0; for (int k = 0; k < t->n; k++) limp += t->called[k];
        if (!t->nr) {
            const double op = pk_open_pct(pkt_behind(t, i)) / 100 * b->open;
            if (p < op && pkt_behind(t, i) + (p < 0.15)) { pkt_do(t, i, 'r', t->st[i] + t->sp[i] <= 1200 ? 999999 : 250 + 100 * limp); return; }
            pkt_do(t, i, need <= 0 || p < 0.18 * b->call ? 'c' : 'f', 0); return;
        }
        const double deep = (double)pay / 100;
        if (p < b->threeb * (t->nr > 1 ? 0.5 : 1)) { pkt_do(t, i, 'r', hi * 3 > (t->st[i] + t->sp[i]) / 3 ? 999999 : hi * 3); return; }
        double cp = 0.28 * b->call * (odds < 0.25 ? 1.5 : 1); if (deep > 8) cp *= 8 / deep > 0.25 ? 8 / deep : 0.25; if (t->nr > 1) cp *= 0.6;
        pkt_do(t, i, need <= 0 || p < cp ? 'c' : 'f', 0); return;
    }
    const double eq = pkt_equity(t, i, 0, 400, pk_rnd(&t->rng)), fair = 1.0 / pkt_nlive(t);
    if (need <= 0) {
        const int val = eq > fair + 0.13 && u < b->aggr, bl = eq < fair && u < b->bluff * (pkt_nlive(t) == 2 ? 1 : 0.4);
        if (val || bl) pkt_do(t, i, 'r', (long)((double)t->pot * (pk_rndd(&t->rng) < 0.5 ? 0.5 : 0.75))); else pkt_do(t, i, 'c', 0);
        return;
    }
    if (eq > 0.78 && u < b->aggr) { pkt_do(t, i, 'r', hi + (long)(0.8 * (double)(t->pot + need))); return; }
    if (eq < 0.3 && u < b->bluff * 0.15) { pkt_do(t, i, 'r', hi * 3); return; }
    pkt_do(t, i, eq + b->loose > odds + 0.02 ? 'c' : 'f', 0);
}
/* conselho: devolve a letra da acao sugerida, *to o tamanho e o motivo em why. So existe para a mesa de treino */
static char pkt_advice(const PkT *t, long *to, char *why, size_t cap) {
    const long hi = pkt_high(t), need = hi - t->sp[0], pay = need < t->st[0] ? need : t->st[0]; const int bh = pkt_behind(t, 0), nl = pkt_nlive(t); *to = 0;
    const double eq = pkt_equity(t, 0, 1, 12000, 77), odds = pk_pot_odds((double)t->pot, (double)pay); const double bb = (double)(t->st[0] + t->sp[0]) / 100;
    size_t o = (size_t)snprintf(why, cap, "equity about %.0f%% against %d opponent%s with ranges fitted to these bots", 100 * eq, nl - 1, nl > 2 ? "s" : "");
    if (need > 0) o += (size_t)snprintf(why + o, cap - o, "; calling needs %.0f%%, EV(call) about %+.2f bb", 100 * odds, pk_ev_call((double)t->pot, (double)pay, eq) / 100);
    if (!t->street && !t->nr) {
        int limp = 0; for (int k = 0; k < t->n; k++) limp += t->called[k];
        const int cls = pk_class(t->c[0][0], t->c[0][1]); const double p = pk_percentile(t->c[0][0], t->c[0][1]);
        if (bb <= 12 && bh >= 1 && !limp) {
            PkPf g; memset(&g, 0, sizeof g); g.m = g.tot = bh + 1; for (int i = 0; i <= bh; i++) { const int k = i % t->n; g.st[i] = (double)(t->st[k] + t->sp[k]) / 100; }
            PkPfSol *S = (PkPfSol *)xm_alloc(sizeof *S); pk_pf_solve(&g, 0.5, 0, 500, S); const double d = S->evp[cls]; xm_free(S);
            snprintf(why, cap, "%.3g bb is all-in or fold depth; pushing %s is worth %+.2f bb against folding", bb, pk_clsname(cls), d); if (d > 0) { *to = t->st[0] + t->sp[0]; return 'r'; } return 'f';
        }
        if (!bh) { if (eq > 1.0 / nl + 0.15) { *to = 400 + 100 * limp; return 'r'; } return 'c'; }
        snprintf(why + o, cap - o, "; %s is in the top %.0f%% of hands, the usual opening range here is %.0f%%", pk_clsname(cls), 100 * p, pk_open_pct(bh));
        if (p * 100 <= pk_open_pct(bh)) { *to = (bh == 1 ? 300 : 250) + 100 * limp; return 'r'; } return 'f';
    }
    if (need <= 0) { if (eq > 1.0 / nl + (nl > 2 ? 0.15 : 0.1)) { *to = (long)((double)t->pot * 0.66); return 'r'; } snprintf(why + o, cap - o, "; not enough for a value bet, so take the free card"); return 'c'; }
    if (eq > (t->street ? 0.7 : 0.6) && t->st[0] > need) { *to = t->street ? hi + (long)(0.8 * (double)(t->pot + need)) : hi * 3; return 'r'; }
    return eq > odds ? 'c' : 'f';
}
static void pkt_advice_text(const PkT *t, char a, long to, char *o, size_t cap) {
    const long hi = pkt_high(t), top = t->st[0] + t->sp[0];
    if (a == 'f') snprintf(o, cap, "fold"); else if (a == 'c') snprintf(o, cap, hi > t->sp[0] ? "call" : "check");
    else if (to >= top * 0.85) snprintf(o, cap, "all-in"); else { if (to < hi + t->minr) to = hi + t->minr; snprintf(o, cap, "raise %.3g", to / 100.0); }
}
/* divide os potes (principal e paralelos) */
static void pkt_showdown(PkT *t) {
    uint32_t v[PKT_MAX] = {0}; uint64_t b = 0; for (int i = 0; i < t->nb; i++) b |= pk_bit(t->board[i]);
    const int nl = pkt_nlive(t); long won[PKT_MAX] = {0}, left[PKT_MAX]; memcpy(left, t->put, sizeof left);
    if (nl > 1) for (int i = 0; i < t->n; i++) if (t->live[i]) { char d[90]; v[i] = pk_eval(b | pk_bit(t->c[i][0]) | pk_bit(t->c[i][1])); pk_describe(v[i], d, sizeof d); xs_printf(&t->log, "%s shows %s %s: %s\n", pkt_name(t, i), pk_cstr(t->c[i][0]), pk_cstr(t->c[i][1]), d); }
    for (;;) {
        long m = 0; for (int i = 0; i < t->n; i++) if (t->live[i] && left[i] > 0 && (!m || left[i] < m)) m = left[i];
        if (!m) break;
        long pot = 0; uint32_t best = 0; int k = 0;
        for (int i = 0; i < t->n; i++) { if (t->live[i] && left[i] > 0) { if (v[i] > best || !k) { best = v[i]; k = 1; } else if (v[i] == best) k++; } }
        int el[PKT_MAX]; for (int i = 0; i < t->n; i++) el[i] = t->live[i] && left[i] > 0 && v[i] == best;
        for (int i = 0; i < t->n; i++) { const long x = left[i] < m ? left[i] : m; pot += x; left[i] -= x; }
        long r = pot % k; for (int d = 1; d <= t->n; d++) { const int i = (t->btn + d) % t->n; if (el[i]) { won[i] += pot / k + (r > 0); if (r > 0) r--; } }
    }
    for (int i = 0; i < t->n; i++) won[i] += left[i];      /* sobra de quem desistiu acima do que os vivos cobriram: devolvida */
    for (int i = 0; i < t->n; i++) if (won[i]) { t->st[i] += won[i]; xs_printf(&t->log, "%s %s %.4g\n", pkt_name(t, i), i ? "collects" : "collect", won[i] / 100.0); }
    t->over = 1; xs_printf(&t->log, "hand over: you %+.4g bb\n", (t->st[0] - t->start[0]) / 100.0);
}
/* refaz a mao do comeco: distribui, aplica as acoes do usuario e para na vez dele ou no fim */
static void pkt_play(PkT *t) {
    int dk[52]; t->rng = t->seed * 0x9E3779B97F4A7C15ull + (uint64_t)t->hand * 1000003u; for (int i = 0; i < 52; i++) dk[i] = i;
    for (int i = 51; i > 0; i--) { const int j = pk_rndn(&t->rng, i + 1), x = dk[i]; dk[i] = dk[j]; dk[j] = x; }
    int k = 0; for (int i = 0; i < t->n; i++) { t->c[i][0] = dk[k++]; t->c[i][1] = dk[k++]; t->st[i] = t->start[i]; t->live[i] = 1; }
    const int *bd = dk + k; const int sb = t->n == 2 ? t->btn : (t->btn + 1) % t->n, bb = (sb + 1) % t->n;
    xs_printf(&t->log, "--- hand %d: you are %s with %s %s, %.4g bb ---\n", t->hand, pkt_pos(t, 0), pk_cstr(t->c[0][0]), pk_cstr(t->c[0][1]), t->start[0] / 100.0);
    pkt_pay(t, sb, 50); pkt_pay(t, bb, 100); t->minr = 100; int turn = (bb + 1) % t->n, ia = 0;
    for (;;) {
        xm_check_time();
        int can = 0, pend = 0; const long hi = pkt_high(t);
        for (int i = 0; i < t->n; i++) if (t->live[i] && t->st[i] > 0) { can++; if (!t->acted[i] || t->sp[i] < hi) pend++; }
        if (pkt_nlive(t) == 1) { pkt_showdown(t); return; }
        int solo = 0; if (can == 1) for (int i = 0; i < t->n; i++) if (t->live[i] && t->st[i] > 0) solo = t->sp[i] >= hi;
        if (!pend || solo) {      /* fecha a rua */
            if (t->street == 3) { pkt_showdown(t); return; }
            t->street++; t->nr = 0; t->minr = 100; for (int i = 0; i < t->n; i++) { t->sp[i] = 0; t->acted[i] = 0; }
            const int nw = t->street == 1 ? 3 : 1; for (int i = 0; i < nw; i++) { t->board[t->nb] = bd[t->nb]; t->nb++; }
            static const char *const sn[] = {"", "flop", "turn", "river"}; xs_printf(&t->log, "%s:", sn[t->street]); for (int i = 0; i < t->nb; i++) xs_printf(&t->log, " %s", pk_cstr(t->board[i])); xs_printf(&t->log, "  (pot %.4g)\n", t->pot / 100.0);
            turn = (t->btn + 1) % t->n; if (t->n == 2) turn = bb; continue;
        }
        if (!t->live[turn] || t->st[turn] <= 0 || (t->acted[turn] && t->sp[turn] >= hi)) { turn = (turn + 1) % t->n; continue; }
        if (turn) { pkt_bot(t, turn); turn = (turn + 1) % t->n; continue; }
        if (ia >= t->nact) return;
        char wy[400], ad[40], mv[40]; long to; const char a = pkt_advice(t, &to, wy, sizeof wy); pkt_advice_text(t, a, to, ad, sizeof ad);
        const char *s = t->act[ia++]; const long amt = s[0] == 'r' ? atol(s + 1) : 0; pkt_advice_text(t, s[0], amt, mv, sizeof mv);
        static const char *const sn[] = {"preflop", "flop", "turn", "river"};
        if (s[0] != a) xs_printf(&t->notes, "  %s: you chose %s, the study line was %s (%s)\n", sn[t->street], mv, ad, wy);
        pkt_do(t, 0, s[0], amt); turn = 1 % t->n;
    }
}
static void pkt_show(PkT *t, size_t from, int hint) {
    if (from > t->log.n) from = t->log.n;
    xm_ps(xs_str(&t->log) + from);
    if (t->over) { if (t->notes.n) { xm_ps("review of your decisions:\n"); xm_ps(xs_str(&t->notes)); } else xm_ps("review: every decision matched the study line.\n"); xm_ps("train action=next deals the next hand, action=end closes the table.\n"); return; }
    const long hi = pkt_high(t), need = hi - t->sp[0];
    xm_p("your turn (%s, %s %s", pkt_pos(t, 0), pk_cstr(t->c[0][0]), pk_cstr(t->c[0][1])); if (t->nb) { xm_ps(" on"); for (int i = 0; i < t->nb; i++) xm_p(" %s", pk_cstr(t->board[i])); }
    xm_p("): pot %.4g bb, your stack %.4g", t->pot / 100.0, t->st[0] / 100.0); for (int i = 1; i < t->n; i++) if (t->live[i]) xm_p(", %s %s %.4g", pkt_name(t, i), pkt_pos(t, i), t->st[i] / 100.0);
    if (need > 0) xm_p("\nmoves: fold, call (%.4g)", (need < t->st[0] ? need : t->st[0]) / 100.0); else xm_ps("\nmoves: check");
    if (t->st[0] > need) xm_p(", raise X (total this street, from %.4g), allin", (hi + t->minr) / 100.0);
    xm_ps("\n");
    if (hint) { char wy[400], ad[40]; long to; const char a = pkt_advice(t, &to, wy, sizeof wy); pkt_advice_text(t, a, to, ad, sizeof ad); xm_p("advice (bots only): %s; %s\n", ad, wy); }
}
static void pko_train(void) {
    pk_init(); static const char *const outside[] = {"hand", "hands", "cards", "board", "villain", "history", "file", NULL};
    for (int i = 0; outside[i]; i++) if (xa(outside[i])) xm_fail("train takes no %s: the table deals its own cards and every opponent is a bot. It cannot be fed a game from outside.", outside[i]);
    const char *a = xa_str("action", xa("move") ? "act" : "status"); PkT *t = (PkT *)xm_alloc(sizeof *t);
    if (!strcasecmp(a, "start")) {
        XJ *b = xa("bots"); int n = 0; t->bot[0] = 0;
        if (b && b->t == XJ_ARR) for (int i = 0; i < b->n; i++) { int f = -1; for (int k = 0; k < PK_NBOTS; k++) if (xj_text(b->v[i]) && !strcasecmp(xj_text(b->v[i]), g_pk_bots[k].name)) f = k; if (f < 0 || n >= PKT_MAX - 1) xm_fail("bots is a list of 1 to 5 profiles out of: nit, tag, lag, station, maniac, balanced."); t->bot[++n] = f; }
        else { n = (int)xa_int("bots", 3); if (n < 1 || n > 5) xm_fail("bots must be 1 to 5, or a list of profiles."); static const int d[] = {1, 3, 2, 0, 5}; for (int i = 0; i < n; i++) t->bot[i + 1] = d[i]; }
        t->n = n + 1; const double st = xa_num("stack", 100); if (st < 2 || st > 500) xm_fail("stack must be 2 to 500 big blinds."); t->stack0 = (long)(st * 100); for (int i = 0; i < t->n; i++) t->start[i] = t->stack0;
        t->hints = xa_flag("hints"); t->seed = xa("seed") ? (uint64_t)xa_int("seed", 1) : (uint64_t)(xm_wall() * 1000); t->hand = 1; t->btn = (int)(t->seed % (uint64_t)t->n);
        xm_p("training table: %d bot%s, %g bb each. All opponents are bots.\n", n, n > 1 ? "s" : "", st); for (int i = 1; i <= n; i++) xm_p("  %s: %s\n", pkt_name(t, i), g_pk_bots[t->bot[i]].what);
        pkt_play(t); pkt_show(t, 0, t->hints); pkt_save(t); return;
    }
    if (!strcasecmp(a, "end")) { char p[1200]; pkt_path(p, sizeof p); xm_ps(remove(p) ? "There was no training table open.\n" : "Training table closed.\n"); return; }
    if (!pkt_load(t)) xm_fail("no training table is open. Start one: train action=start, bots=[\"tag\",\"station\"], stack=100, hints=true.");
    if (xa("hints")) t->hints = xa_flag("hints");
    pkt_play(t);
    if (!strcasecmp(a, "status")) { pkt_show(t, 0, t->hints); return; }
    if (!strcasecmp(a, "hint")) { if (t->over) xm_fail("the hand is over. Use action=next."); pkt_show(t, t->log.n, 1); return; }
    if (!strcasecmp(a, "next")) {
        if (!t->over) xm_fail("the hand is not over: it is your turn. Use move=fold, check, call, raise X or allin.");
        PkT *q = (PkT *)xm_alloc(sizeof *q); q->n = t->n; q->hints = t->hints; q->stack0 = t->stack0; q->seed = t->seed; q->hand = t->hand + 1; q->btn = (t->btn + 1) % t->n; memcpy(q->bot, t->bot, sizeof q->bot);
        for (int i = 0; i < t->n; i++) { q->start[i] = t->st[i] >= 100 ? t->st[i] : t->stack0; if (t->st[i] < 100) xm_p("%s rebuy%s\n", pkt_name(t, i), i ? "s" : ""); }
        pkt_play(q); pkt_show(q, 0, q->hints); pkt_save(q); return;
    }
    if (strcasecmp(a, "act")) xm_fail("unknown action \"%s\". Use start, act (with move), hint, status, next or end.", a);
    if (t->over) xm_fail("the hand is over. Use action=next.");
    const char *m = xa_need("move", "fold, check, call, raise 6 or allin"); while (*m == ' ') m++;
    const long hi = pkt_high(t), need = hi - t->sp[0]; char r[16] = "c";
    if (!strncasecmp(m, "fold", 4)) { if (need <= 0) xm_fail("nothing to call: check instead of folding."); r[0] = 'f'; }
    else if (!strncasecmp(m, "check", 5)) { if (need > 0) xm_fail("there is a bet of %.4g to call: fold, call or raise.", need / 100.0); }
    else if (!strncasecmp(m, "call", 4)) { if (need <= 0) xm_fail("nothing to call: check or raise."); }
    else if (!strncasecmp(m, "all", 3)) { if (t->st[0] > need) snprintf(r, sizeof r, "r%ld", t->st[0] + t->sp[0]); }
    else if (!strncasecmp(m, "raise", 5) || !strncasecmp(m, "bet", 3)) {
        const char *d = strpbrk(m, "0123456789."); const double x = d ? atof(d) : 0; const long to = (long)(x * 100 + 0.5), top = t->st[0] + t->sp[0];
        if (t->st[0] <= need) xm_fail("you do not have enough chips to raise: call or fold.");
        if (to < hi + t->minr && to < top) xm_fail("the raise must be to at least %.4g in total (you have %.4g).", (hi + t->minr) / 100.0, top / 100.0);
        snprintf(r, sizeof r, "r%ld", to > top ? top : to);
    } else xm_fail("unknown move \"%s\". Use fold, check, call, raise X (total this street, in big blinds) or allin.", m);
    if (t->nact >= 60) xm_fail("too many actions in this hand. Use action=end and start again.");
    const size_t seen = t->log.n; PkT *q = (PkT *)xm_alloc(sizeof *q); q->n = t->n; q->btn = t->btn; q->hand = t->hand; q->hints = t->hints; q->stack0 = t->stack0; q->seed = t->seed; memcpy(q->bot, t->bot, sizeof q->bot); memcpy(q->start, t->start, sizeof q->start); memcpy(q->act, t->act, sizeof q->act); q->nact = t->nact;
    memcpy(q->act[q->nact++], r, sizeof r); pkt_play(q); pkt_show(q, seen, q->hints); pkt_save(q);
}
