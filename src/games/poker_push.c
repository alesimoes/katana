/* ---------- games/poker_push.c: contas de pote, EV, ICM, tamanhos de aposta e equilibrio push/fold (docs/poker.md) ---------- */
static double pk_need(const char *k, const char *what) { if (!xa(k)) xm_fail("missing %s: %s.", k, what); const double v = xa_num(k, 0); if (!xm_finite(v) || v < 0) xm_fail("%s must be zero or more.", k); return v; }
/* equidade pedida pelos argumentos: equity (0..1 ou porcento) ou hand + villain (+ board). Devolve -1 se nao foi dada */
static double pk_arg_equity(void) {
    if (xa("equity")) { const char *t = xa_str("equity", ""); double e = atof(t); if (strchr(t, '%') || e > 1) e /= 100; if (e < 0 || e > 1) xm_fail("equity must be a fraction (0.42) or a percentage (\"42%%\")."); return e; }
    if (!xa("hand") || !xa("villain")) return -1;
    pk_init(); const char *h = pk_rtext(xa("hand")), *v = pk_rtext(xa("villain")); if (!h || !v) xm_fail("hand and villain must be text.");
    PkRange *r[2] = {pk_range_new(h), pk_range_new(v)}; int b[5]; const int nb = pk_arg_board(b); pk_mask(b, nb, 0, "board"); PkEq q;
    pk_equity(r, 2, b, nb, 0, 400000, 0, 1, &q);
    xm_p("equity of %s against %s: %.2f%% (%s)\n", r[0]->name, r[1]->name, 100 * q.eq[0], q.exact ? "exact" : "Monte Carlo"); return q.eq[0];
}
static void pko_pot_odds(void) {
    const double pot = pk_need("pot", "the chips in the middle before you act, the opponent's bet included"), call = pk_need("call", "what you must pay"); if (call <= 0) xm_fail("call must be positive.");
    const double need = pk_pot_odds(pot, call), eq = pk_arg_equity();
    xm_p("pot odds %.2f to 1: calling needs %.2f%% equity\n", pot / call, 100 * need);
    if (pot > call) { const double before = pot - call; xm_p("the bet was %.0f%% of a pot of %g: defend at least %.2f%% of your range (minimum defence), and a pure bluff of that size works if you fold more than %.2f%%\n", 100 * call / before, before, 100 * pk_mdf(before, call), 100 * pk_breakeven_fold(before, call)); }
    if (eq >= 0) {
        const double ev = pk_ev_call(pot, call, eq); xm_p("EV(call) = %.4g with %.2f%% equity: %s\n", ev, 100 * eq, ev > 0 ? "a profitable call" : ev < 0 ? "a losing call without implied odds" : "break-even");
        if (ev < 0 && eq > 0) xm_p("implied odds: you must win %.4g more on later streets, when you hit, to break even\n", call * (1 - eq) / eq - pot);
    }
}
static void pko_ev(void) {
    const double pot = pk_need("pot", "the chips in the middle before you act"); const double eq = pk_arg_equity();
    if (eq < 0) xm_fail("pass equity (0.42) or hand and villain (and board).");
    if (xa("call")) { const double c = xa_num("call", 0); xm_p("EV(call %g into %g) = %.4g   EV(fold) = 0   break-even equity %.2f%%\n", c, pot, pk_ev_call(pot, c, eq), 100 * pk_pot_odds(pot, c)); }
    if (xa("bet")) {
        const double b = xa_num("bet", 0), f = xa_num("fold", 0) > 1 ? xa_num("fold", 0) / 100 : xa_num("fold", 0);
        if (b <= 0 || f < 0 || f > 1) xm_fail("bet must be positive and fold a probability (0.4).");
        const double called = eq * (pot + 2 * b) - b, ev = pk_ev_bet(pot, b, eq, f);
        xm_p("EV(bet %g into %g) = %.4g   when called %.4g, when they fold %.4g (%.0f%% of the time)\n", b, pot, ev, called, pot, 100 * f);
        xm_p("EV(check, no more betting) = %.4g\n", eq * pot);
        if (called < 0) xm_p("the bet needs %.2f%% folds to break even\n", 100 * -called / (pot - called)); else xm_ps("the bet is profitable even if it is always called\n");
        xm_ps("equity here is your equity against the hands that call.\n");
    }
    if (!xa("call") && !xa("bet")) xm_fail("pass call (what you must pay) or bet (what you would bet, with fold = chance that they fold).");
}

/* ---- ICM (Malmuth-Harville), exato por subconjuntos ---- */
static double *g_pk_icmP;
static void pk_icm(const double *st, int n, const double *pay, int np, double *out) {
    int id[20], k = 0; double s[20], T = 0; for (int i = 0; i < n; i++) { out[i] = 0; if (st[i] > 1e-9) { s[k] = st[i]; id[k++] = i; T += st[i]; } }
    double rest = 0; for (int j = k; j < np && j < n; j++) rest += pay[j];      /* quem ja caiu divide os lugares seguintes */
    if (k < n) for (int i = 0; i < n; i++) if (st[i] <= 1e-9) out[i] = rest / (n - k);
    double *P = g_pk_icmP; const int N = 1 << k; for (int m = 0; m < N; m++) P[m] = 0;
    P[0] = 1;
    for (int m = 0; m < N; m++) {
        const int pl = __builtin_popcount((unsigned)m); if (P[m] <= 0 || pl >= np || pl >= k) continue;
        double S = T; for (int i = 0; i < k; i++) if (m >> i & 1) S -= s[i];
        for (int i = 0; i < k; i++) if (!(m >> i & 1)) { const double p = P[m] * s[i] / S; out[id[i]] += p * pay[pl]; P[m | 1 << i] += p; }
    }
}
static double *pk_arg_pays(int *np) { double *p = xj_dvec(xa("payouts"), np); for (int i = 0; i < *np; i++) if (p[i] < 0 || (i && p[i] > p[i - 1])) xm_fail("payouts must go from first place down, like [50, 30, 20]."); return p; }
static void pko_icm(void) {
    int n, np; double *st = xj_dvec(xa("stacks"), &n), *pay = pk_arg_pays(&np);
    if (n < 2 || n > 20) xm_fail("pass stacks: 2 to 20 chip counts, like [5000, 3000, 2000].");
    if (!np) xm_fail("pass payouts, first place first, like [50, 30, 20].");
    double T = 0, PP = 0; for (int i = 0; i < n; i++) { if (st[i] < 0) xm_fail("stacks must be zero or more."); T += st[i]; } if (T <= 0) xm_fail("someone must have chips."); for (int i = 0; i < np && i < n; i++) PP += pay[i];
    g_pk_icmP = (double *)xm_alloc(sizeof(double) << n); double now[20], a[20]; pk_icm(st, n, pay, np, now);
    for (int i = 0; i < n; i++) xm_p("player %d: %g chips (%.2f%%) -> %.4f (%.2f%% of the prizes)\n", i + 1, st[i], 100 * st[i] / T, now[i], 100 * now[i] / PP);
    if (xa("hero") && xa("villain")) {
        const int h = (int)xa_int("hero", 1) - 1, v = (int)xa_int("villain", 2) - 1; const double dead = xa_num("dead", 0);
        if (h < 0 || v < 0 || h >= n || v >= n || h == v || st[h] <= 0 || st[v] <= 0) xm_fail("hero and villain must be two different player numbers (1 to %d) with chips.", n);
        double t[20]; const double e = st[h] < st[v] ? st[h] : st[v];
        memcpy(t, st, 8 * (size_t)n); t[h] += e + dead; t[v] -= e; pk_icm(t, n, pay, np, a); const double w = a[h];
        memcpy(t, st, 8 * (size_t)n); t[h] -= e; t[v] += e + dead; pk_icm(t, n, pay, np, a); const double l = a[h];
        xm_p("all-in of player %d against player %d for %g: win -> %.4f, lose -> %.4f\n", h + 1, v + 1, e, w, l);
        xm_p("equity needed: %.2f%% (chips alone: %.2f%%)   bubble factor %.3f\n", 100 * (now[h] - l) / (w - l), 100 * e / (2 * e + dead), (now[h] - l) / (w - now[h]));
    }
}

/* ---- push/fold: quem abre so pode ir de tudo ou desistir; os de tras pagam ou desistem (um pagador por vez) ---- */
typedef struct { int m, tot, np; double st[12], *pay; int icm; } PkPf;      /* m = jogadores na acao (0 = quem abre, m-1 = big blind) */
static double pk_pf_u(PkPf *g, const double *st, int who) { if (!g->icm) return st[who]; double o[20]; pk_icm(st, g->tot, g->pay, g->np, o); return o[who]; }
static float pk_wm[169][169], pk_we[169][169]; static int pk_w_ok;      /* confrontos, e confrontos x equidade */
static void pk_w_init(void) { if (pk_w_ok) return; pk_init(); pk_ways_init(); for (int i = 0; i < 169; i++) for (int j = 0; j < 169; j++) { pk_wm[i][j] = pk_ways[i][j]; pk_we[i][j] = (float)(pk_ways[i][j] * pk_pre_eq(i, j)); } pk_w_ok = 1; }
typedef struct { double push[169], call[10][169], evp[169], evc[10][169], fold, foldc[10], gain; } PkPfSol;
static void pk_pf_solve(PkPf *g, double sb, double ante, int iters, PkPfSol *S) {
    pk_w_init(); const int m = g->m; double post[12], base[12], pot = 0;
    for (int i = 0; i < g->tot; i++) { double b = ante + (i == m - 1 ? 1 : i == m - 2 ? sb : 0); if (b > g->st[i]) b = g->st[i]; post[i] = b; base[i] = g->st[i] - b; pot += b; }
    double t[12]; memcpy(t, base, sizeof t); t[m - 1] += pot; S->fold = pk_pf_u(g, t, 0);
    memcpy(t, base, sizeof t); t[0] += pot; const double steal = pk_pf_u(g, t, 0);
    double w0[10], l0[10], wj[10], lj[10];
    for (int j = 1; j < m; j++) {
        S->foldc[j] = pk_pf_u(g, t, j);
        const double a0 = ante < g->st[0] ? ante : g->st[0], aj = ante < g->st[j] ? ante : g->st[j]; double e = g->st[0] - a0; if (g->st[j] - aj < e) e = g->st[j] - aj;
        const double r0 = g->st[0] - a0 - e, rj = g->st[j] - aj - e, dead = pot - (post[0] - a0) - (post[j] - aj); double x[12];
        memcpy(x, base, sizeof x); x[0] = r0 + 2 * e + dead; x[j] = rj; w0[j] = pk_pf_u(g, x, 0); lj[j] = pk_pf_u(g, x, j);
        x[0] = r0; x[j] = rj + 2 * e + dead; l0[j] = pk_pf_u(g, x, 0); wj[j] = pk_pf_u(g, x, j);
    }
    for (int h = 0; h < 169; h++) { S->push[h] = 1; for (int j = 1; j < m; j++) S->call[j][h] = 0.5; }
    for (int it = 0; it <= iters; it++) {
        xm_check_time(); const double lr = 2.0 / (it + 2); const int last = it == iters; double gain = 0;
        for (int j = 1; j < m; j++) {      /* cada pagador contra a media de quem abre */
            double gj = 0;
            for (int o = 0; o < 169; o++) {
                double z = 0, e = 0; const float *wm = pk_wm[o], *we = pk_we[o]; for (int h = 0; h < 169; h++) { z += wm[h] * S->push[h]; e += we[h] * S->push[h]; }
                const double q = z > 1e-9 ? e / z : 0.5, ev = q * wj[j] + (1 - q) * lj[j]; S->evc[j][o] = ev - S->foldc[j];
                if (last) { const double d = S->evc[j][o]; gj += pk_clsn(o) / 1326.0 * z / 1225.0 * ((d > 0 ? d : 0) - S->call[j][o] * d); }
                else S->call[j][o] += lr * ((ev > S->foldc[j]) - S->call[j][o]);
            }
            if (gj > gain) gain = gj;
        }
        double gp = 0;
        for (int h = 0; h < 169; h++) {
            double open = 1, ev = 0;
            for (int j = 1; j < m; j++) { double z = 0, e = 0, a = 0; for (int o = 0; o < 169; o++) { const double c = S->call[j][o]; z += pk_wm[h][o] * c; e += pk_we[h][o] * c; a += pk_wm[h][o]; }
                const double p = z / a, q = z > 1e-9 ? e / z : 0; ev += open * p * (q * w0[j] + (1 - q) * l0[j]); open *= 1 - p; }
            ev += open * steal; S->evp[h] = ev - S->fold;
            if (last) { const double d = S->evp[h]; gp += pk_clsn(h) / 1326.0 * ((d > 0 ? d : 0) - S->push[h] * d); } else S->push[h] += lr * ((ev > S->fold) - S->push[h]);
        }
        if (last) S->gain = gp > gain ? gp : gain;
    }
}
static double pk_cls_pct(const double *w) { double s = 0; for (int i = 0; i < 169; i++) s += w[i] * pk_clsn(i); return 100 * s / 1326; }
static const char *pk_pf_name(int j, int m) { static char b[4][24]; static int k; char *o = b[k = (k + 1) & 3]; if (j == m - 1) return "big blind"; if (j == m - 2) return "small blind"; if (j == m - 3) return "button"; snprintf(o, 24, "%d before the button", m - 3 - j); return o; }
static void pko_push_fold(void) {
    int n, k; double *st = xj_dvec(xa("stacks"), &n), *ot = xj_dvec(xa("others"), &k); PkPf g; memset(&g, 0, sizeof g); double one[10];
    if (!n) { const double s = pk_need("stack", "the effective stack in big blinds (or pass stacks: from the player who opens to the big blind)"); n = (int)xa_int("behind", 1) + 1; if (n < 2 || n > 9) xm_fail("behind must be 1 to 8 players still to act."); for (int i = 0; i < n; i++) one[i] = s; st = one; }
    if (n < 2 || n > 9 || n + k > 10) xm_fail("stacks needs 2 to 9 players in order (the one who opens first, the big blind last), and at most 10 with others (stacks that already folded).");
    g.m = n; g.tot = n + k; for (int i = 0; i < n + k; i++) { g.st[i] = i < n ? st[i] : ot[i - n]; if (g.st[i] <= 0 || g.st[i] > 1000) xm_fail("stacks are in big blinds and must be above 0 (up to 1000)."); }
    g.pay = pk_arg_pays(&g.np); g.icm = g.np > 0; if (g.icm) g_pk_icmP = (double *)xm_alloc(sizeof(double) << g.tot);
    const double sb = xa_num("sb", 0.5), ante = xa_num("ante", 0); if (sb < 0 || sb > 1 || ante < 0 || ante > 2) xm_fail("sb and ante are in big blinds: sb 0 to 1, ante (per player) 0 to 2.");
    PkPfSol *S = (PkPfSol *)xm_alloc(sizeof *S); xm_stage("the push/fold equilibrium", "Pass fewer players."); pk_pf_solve(&g, sb, ante, 3000, S);
    xm_p("%s opens all-in or folds, %g bb, %d behind%s\npush %.1f%%: ", pk_pf_name(0, n), g.st[0], n - 1, g.icm ? ", prizes counted (ICM)" : "", pk_cls_pct(S->push)); pk_print_classes(S->push, 0.5); xm_ps("\n");
    for (int j = 1; j < n; j++) { xm_p("%s (%g bb) calls %.1f%%: ", pk_pf_name(j, n), g.st[j], pk_cls_pct(S->call[j])); pk_print_classes(S->call[j], 0.5); xm_ps("\n"); }
    const char *ht = pk_rtext(xa("hand"));
    if (ht) { PkRange *r = pk_range_new(ht); const int c = pk_cls[r->id[0]]; xm_p("%s: EV(push) - EV(fold) = %+.4f %s; as a caller:", pk_clsname(c), S->evp[c], g.icm ? "prize units" : "bb"); for (int j = 1; j < n; j++) xm_p(" %s %+.4f", pk_pf_name(j, n), S->evc[j][c]); xm_ps("\n"); }
    xm_p("Equilibrium by fictitious play on the exact 169x169 equities; the most any player gains by deviating is %.5f %s per hand.\n", S->gain, g.icm ? "prize units" : "bb");
    if (n > 2) xm_ps("With more than one player behind, two callers in the same hand are not modelled: the push range is slightly wide.\n");
}

/* ---- tamanhos de aposta ---- */
/* abertura tipica por jogadores que ainda agem atras (6 mesas de estudo comuns): porcento das maos */
static double pk_open_pct(int behind) { static const double t[10] = {100, 42, 44, 28, 21, 17, 15, 13, 11, 10}; return t[behind < 0 ? 0 : behind > 9 ? 9 : behind]; }
static int pk_pos_behind(const char *p) {
    static const struct { const char *n; int b; } t[] = {{"SB", 1}, {"BTN", 2}, {"BU", 2}, {"button", 2}, {"CO", 3}, {"cutoff", 3}, {"HJ", 4}, {"MP", 4}, {"LJ", 5}, {"UTG", 5}, {"EP", 6}, {"BB", 0}, {"UTG+1", 7}, {"UTG9", 8}};
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcasecmp(p, t[i].n)) return t[i].b;
    xm_fail("unknown position \"%s\". Use UTG, HJ, CO, BTN, SB or BB.", p);
}
static void pko_bet_size(void) {
    const char *street = xa_str("street", "preflop"); const double st = pk_need("stack", "the effective stack (in big blinds before the flop, in the same unit as pot after it)");
    if (!strcasecmp(street, "preflop")) {
        const char *pos = xa_str("position", "BTN"); const int b = pk_pos_behind(pos), limp = (int)xa_int("limpers", 0); const double face = xa_num("facing", 0), ante = xa_num("ante", 0);
        if (face > 0) {
            const int ip = !(b == 1 || b == 0); double r = face * (ip ? 3 : 4) + face * xa_num("callers", 0); if (st < 25) r = face * (ip ? 2.3 : 2.7);
            xm_p("re-raise against a raise to %g bb from %s: to about %.3g bb", face, pos, r); if (r > st * 0.35) xm_p("; that is over a third of %g bb, so all-in replaces it", st);
            xm_p("\na call of %g wins %.2f%% as pot odds with 1.5 bb of blinds\n", face, 100 * face / (2 * face + 1.5 + ante));
        } else {
            double o = b == 0 ? 0 : b == 1 ? 3 : b <= 2 ? 2.5 : b <= 4 ? 2.3 : 2.2; if (st < 40 && o > 2.2 && b != 1) o = 2.1; if (st < 25 && b != 1) o = 2; if (ante > 0 && b == 1) o = 3; if (b == 0) o = 4;
            o += limp * 1.0 + (limp && b != 0 ? 1 : 0);
            xm_p("%s with %g bb%s: open to about %.3g bb", pos, st, limp ? " over limpers" : "", o); if (b) xm_p(", with about the best %.0f%% of hands", pk_open_pct(b)); xm_ps("\n");
            if (st <= 12) xm_ps("at 12 bb or less, all-in or fold is close to optimal: see op push_fold\n");
        }
        xm_ps("These preflop sizes are common study defaults, not a solution.\n"); return;
    }
    const double pot = pk_need("pot", "the pot before the bet"); if (pot <= 0 || st <= 0) xm_fail("pot and stack must be positive.");
    int left = !strcasecmp(street, "flop") ? 3 : !strcasecmp(street, "turn") ? 2 : !strcasecmp(street, "river") ? 1 : 0; if (!left) xm_fail("street must be preflop, flop, turn or river.");
    const double spr = st / pot; xm_p("stack to pot ratio %.2f\n", spr);
    for (int k = left; k >= 1; k--) { const double f = (pow(1 + 2 * spr, 1.0 / k) - 1) / 2; xm_p("all-in over %d street%s with equal fractions: bet %.1f%% of the pot each time (%.4g now)\n", k, k > 1 ? "s" : "", 100 * f, f * pot); }
    xm_ps("bet     amount  folds a bluff needs  they must defend  bluffs per value bet (river)\n");
    const double fr[] = {0.25, 0.33, 0.5, 0.75, 1, 1.5, 2};
    for (int i = 0; i < 7; i++) { const double b = fr[i] * pot; if (b > st * 1.0001) { xm_p("all-in  %-7.4g %6.1f%%              %6.1f%%           %.2f\n", st, 100 * st / (pot + st), 100 * pot / (pot + st), st / (pot + st)); break; } xm_p("%3.0f%%    %-7.4g %6.1f%%              %6.1f%%           %.2f\n", 100 * fr[i], b, 100 * pk_breakeven_fold(pot, b), 100 * pk_mdf(pot, b), b / (pot + b)); }
    int bd[5]; const int nb = pk_arg_board(bd);
    if (nb) {
        int su[4] = {0}, m = 0, pr = 0; for (int i = 0; i < nb; i++) { su[bd[i] & 3]++; for (int j = 0; j < i; j++) pr |= bd[i] >> 2 == bd[j] >> 2; } for (int i = 0; i < 4; i++) if (su[i] > m) m = su[i];
        int con = 0; for (int i = 0; i < nb; i++) for (int j = 0; j < i; j++) { const int d = abs((bd[i] >> 2) - (bd[j] >> 2)); con += d && d <= 2; }
        const int wet = (m >= 2) + (m >= 3) + (con >= 1); xm_p("board: %s%s%s. ", pr ? "paired, " : "", m >= 3 ? "three or more of a suit, " : m == 2 ? "two of a suit, " : "no flush draw, ", con >= 2 ? "connected" : con ? "partly connected" : "disconnected");
        xm_ps(m >= 3 || pr ? "Common default: small bets (25-33%) with much of the range.\n" : wet >= 2 ? "Common default: larger bets (66-100%) with fewer hands, since draws pay.\n" : "Common default: small to medium bets (33-50%).\n");
    }
    xm_ps("The table is exact arithmetic; for a real answer on a turn or river use op solve.\n");
}
