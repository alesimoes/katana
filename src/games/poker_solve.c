/* ---------- games/poker_solve.c: solver de turn e river para dois jogadores, CFR+ por vetores de maos (docs/poker.md) ----------
 * Jogador 0 age primeiro (fora de posicao). A arvore tem poucos tamanhos de aposta; o resultado traz a explorabilidade medida,
 * que e a prova de quao perto do equilibrio (dessa arvore reduzida) ele esta. */
enum { PKS_DEC, PKS_FOLD, PKS_SHOW, PKS_ALLIN, PKS_CHANCE };
enum { PKA_FOLD, PKA_CHECK, PKA_CALL, PKA_BET, PKA_RAISE };
typedef struct PkNode { int type, pl, na, bi; double put[2]; uint8_t act[8]; double to[8]; struct PkNode *ch[8], **riv; float *reg, *str; } PkNode;
static struct {
    PkRange *r[2]; int nh[2]; uint16_t *id[2]; float *w0[2]; int16_t *same[2];
    double pot, stack, bets[6], raises[6]; int nbets, nraises, allin, maxr, nodes;
    int board[5], nb; uint32_t *val[2][52]; uint16_t *ord[2][52];      /* por carta do river (ou 0 quando a mesa esta completa) */
} g_pks;
static uint32_t *g_pks_sv; static int pks_cmp(const void *a, const void *b) { const uint32_t x = g_pks_sv[*(const uint16_t *)a], y = g_pks_sv[*(const uint16_t *)b]; return x < y ? -1 : x > y; }
static void pks_board(int bi, uint64_t bm, uint64_t bb) {
    for (int p = 0; p < 2; p++) {
        const int n = g_pks.nh[p]; uint32_t *v = g_pks.val[p][bi] = (uint32_t *)xm_alloc(4 * (size_t)n); uint16_t *o = g_pks.ord[p][bi] = (uint16_t *)xm_alloc(2 * (size_t)n);
        for (int i = 0; i < n; i++) { v[i] = pk_m52[g_pks.id[p][i]] & bm ? 0 : pk_eval(bb | pk_bits[g_pks.id[p][i]]); o[i] = (uint16_t)i; }
        g_pks_sv = v; qsort(o, (size_t)n, 2, pks_cmp);
    }
}
static PkNode *pks_build(double p0, double p1, int pl, int nr, int checked, int street, int bi);
static PkNode *pks_new(int type, double p0, double p1, int bi) { PkNode *n = (PkNode *)xm_alloc(sizeof *n); n->type = type; n->put[0] = p0; n->put[1] = p1; n->bi = bi; if (++g_pks.nodes > 400000) xm_fail("the betting tree is too large. Use fewer bets/raises, max_raises 1, or a river board."); return n; }
static PkNode *pks_close(double p, int street, int bi) {
    if (street == 5) return pks_new(PKS_SHOW, p, p, bi);
    if (p >= g_pks.stack - 1e-9) return pks_new(PKS_ALLIN, p, p, bi);
    PkNode *n = pks_new(PKS_CHANCE, p, p, bi); n->riv = (PkNode **)xm_alloc(52 * sizeof(PkNode *)); uint64_t bm = 0; for (int i = 0; i < g_pks.nb; i++) bm |= 1ull << g_pks.board[i];
    for (int c = 0; c < 52; c++) if (!(bm >> c & 1)) n->riv[c] = pks_build(p, p, 0, 0, 0, 5, c);
    return n;
}
static void pks_add(PkNode *n, int act, double to, PkNode *c) { n->act[n->na] = (uint8_t)act; n->to[n->na] = to; n->ch[n->na++] = c; }
static PkNode *pks_build(double p0, double p1, int pl, int nr, int checked, int street, int bi) {
    xm_tick(); PkNode *n = pks_new(PKS_DEC, p0, p1, bi); n->pl = pl; const double me = pl ? p1 : p0, op = pl ? p0 : p1; const int facing = op > me + 1e-9;
#define PUT(x) (pl ? p0 : (x)), (pl ? (x) : p1)
    if (facing) { PkNode *f = pks_new(PKS_FOLD, p0, p1, bi); f->pl = pl; pks_add(n, PKA_FOLD, 0, f); pks_add(n, PKA_CALL, op, pks_close(op, street, bi)); }
    else pks_add(n, PKA_CHECK, me, checked ? pks_close(me, street, bi) : pks_build(p0, p1, !pl, nr, 1, street, bi));
    if (op < g_pks.stack - 1e-9 && nr < g_pks.maxr) {
        const double *f = facing ? g_pks.raises : g_pks.bets; const int nf = facing ? g_pks.nraises : g_pks.nbets; const double pot = g_pks.pot + 2 * op; double last = 0;
        for (int i = 0; i <= nf; i++) {
            double to; if (i < nf) { to = op + f[i] * pot; if (to > g_pks.stack * 0.9) to = g_pks.stack; } else { if (!g_pks.allin) break; to = g_pks.stack; }
            if (to <= last + 1e-9 || n->na >= 8) continue;
            last = to; pks_add(n, facing ? PKA_RAISE : PKA_BET, to, pks_build(PUT(to), !pl, nr + 1, 0, street, bi));
        }
    }
#undef PUT
    const size_t k = (size_t)g_pks.nh[pl] * (size_t)n->na; n->reg = (float *)xm_alloc(4 * k); n->str = (float *)xm_alloc(4 * k); return n;
}
/* soma dos alcances do adversario por mao de p, sem as cartas dela */
static void pks_foldval(int p, const float *ro, double amt, float *out) {
    double s = 0, c[52] = {0}; const int o = !p; for (int j = 0; j < g_pks.nh[o]; j++) { const int id = g_pks.id[o][j]; s += ro[j]; c[pk_ca[id]] += ro[j]; c[pk_cb[id]] += ro[j]; }
    for (int i = 0; i < g_pks.nh[p]; i++) { const int id = g_pks.id[p][i], sm = g_pks.same[p][i]; out[i] = (float)(amt * (s - c[pk_ca[id]] - c[pk_cb[id]] + (sm >= 0 ? ro[sm] : 0))); }
}
static void pks_show(int p, int bi, const float *ro, double win, double tie, double lose, float *out) {
    const int o = !p, n = g_pks.nh[p], m = g_pks.nh[o]; const uint32_t *v = g_pks.val[p][bi], *u = g_pks.val[o][bi]; const uint16_t *a = g_pks.ord[p][bi], *b = g_pks.ord[o][bi];
    double all[52] = {0}, sa = 0, lo[52] = {0}, sl = 0;
    for (int j = 0; j < m; j++) if (u[j]) { const int id = g_pks.id[o][j]; sa += ro[j]; all[pk_ca[id]] += ro[j]; all[pk_cb[id]] += ro[j]; }
    int j = 0; while (j < m && !u[b[j]]) j++;
    for (int i = 0; i < n;) {
        if (!v[a[i]]) { out[a[i++]] = 0; continue; }
        const uint32_t x = v[a[i]]; for (; j < m && u[b[j]] < x; j++) { const float q = ro[b[j]]; const int id = g_pks.id[o][b[j]]; sl += q; lo[pk_ca[id]] += q; lo[pk_cb[id]] += q; }
        double eq[52] = {0}, se = 0; for (int k = j; k < m && u[b[k]] == x; k++) { const float q = ro[b[k]]; const int id = g_pks.id[o][b[k]]; se += q; eq[pk_ca[id]] += q; eq[pk_cb[id]] += q; }
        for (; i < n && v[a[i]] == x; i++) {
            const int h = a[i], id = g_pks.id[p][h], ca = pk_ca[id], cb = pk_cb[id], sm = g_pks.same[p][h]; const double s0 = sm >= 0 ? ro[sm] : 0;
            const double W = sl - lo[ca] - lo[cb], E = se - eq[ca] - eq[cb] + s0, A = sa - all[ca] - all[cb] + s0;
            out[h] = (float)(win * W + tie * E + lose * (A - W - E));
        }
    }
}
/* modo: 0 = passo do CFR+, 1 = melhor resposta de p contra a media, 2 = valor com as duas medias. out = valor por mao de p */
static void pks_strat(const PkNode *n, int avg, int i, int nh, float *s) {
    const float *t = avg ? n->str : n->reg; double z = 0; for (int a = 0; a < n->na; a++) z += t[a * nh + i];
    for (int a = 0; a < n->na; a++) s[a] = z > 1e-12 ? (float)(t[a * nh + i] / z) : 1.0f / (float)n->na;
}
static void pks_walk(PkNode *n, int p, int mode, const float *ro, double wt, float *out) {
    const int np = g_pks.nh[p], no = g_pks.nh[!p]; xm_tick();
    if (n->type == PKS_FOLD) { pks_foldval(p, ro, n->pl == p ? -n->put[p] : g_pks.pot + n->put[!p], out); return; }
    if (n->type == PKS_SHOW) { pks_show(p, n->bi, ro, g_pks.pot + n->put[!p], g_pks.pot / 2, -n->put[p], out); return; }
    if (n->type == PKS_ALLIN || n->type == PKS_CHANCE) {
        float r2[PK_NC], v[PK_NC]; memset(out, 0, 4 * (size_t)np); uint64_t bm = 0; for (int i = 0; i < g_pks.nb; i++) bm |= 1ull << g_pks.board[i];
        for (int c = 0; c < 52; c++) if (!(bm >> c & 1)) {
            for (int j = 0; j < no; j++) r2[j] = pk_m52[g_pks.id[!p][j]] >> c & 1 ? 0 : ro[j];
            if (n->type == PKS_ALLIN) pks_show(p, c, r2, g_pks.pot + n->put[!p], g_pks.pot / 2, -n->put[p], v); else pks_walk(n->riv[c], p, mode, r2, wt, v);
            for (int i = 0; i < np; i++) if (!(pk_m52[g_pks.id[p][i]] >> c & 1)) out[i] += v[i] / 44;
        }
        return;
    }
    const int nh = g_pks.nh[n->pl]; float v[PK_NC];
    if (n->pl != p) {
        float *sg = (float *)xm_alloc(4 * (size_t)(nh * n->na)); memset(out, 0, 4 * (size_t)np);
        for (int i = 0; i < nh; i++) { float s[8]; pks_strat(n, mode != 0, i, nh, s); for (int a = 0; a < n->na; a++) { sg[a * nh + i] = s[a] * ro[i]; if (!mode) n->str[a * nh + i] += (float)wt * s[a] * ro[i]; } }
        for (int a = 0; a < n->na; a++) { pks_walk(n->ch[a], p, mode, sg + a * nh, wt, v); for (int i = 0; i < np; i++) out[i] += v[i]; }
        xm_free(sg); return;
    }
    float *q = (float *)xm_alloc(4 * (size_t)(np * n->na));
    for (int a = 0; a < n->na; a++) pks_walk(n->ch[a], p, mode, ro, wt, q + a * np);
    for (int i = 0; i < np; i++) {
        float s[8]; double e = 0;
        if (mode == 1) { e = q[i]; for (int a = 1; a < n->na; a++) if (q[a * np + i] > e) e = q[a * np + i]; }
        else { pks_strat(n, mode != 0, i, np, s); for (int a = 0; a < n->na; a++) e += s[a] * q[a * np + i]; }
        if (!mode) for (int a = 0; a < n->na; a++) { const double g = n->reg[a * np + i] + q[a * np + i] - e; n->reg[a * np + i] = g > 0 ? (float)g : 0; }
        out[i] = (float)e;
    }
    xm_free(q);
}
static double pks_value(PkNode *root, int p, int mode, double Z, float *out) { pks_walk(root, p, mode, g_pks.w0[!p], 0, out); double s = 0; for (int i = 0; i < g_pks.nh[p]; i++) s += (double)out[i] * g_pks.w0[p][i]; return s / Z; }
static void pks_actname(const PkNode *n, int a, char *o, size_t cap) {
    static const char *const nm[] = {"fold", "check", "call", "bet", "raise to"}; const int ai = n->act[a] >= PKA_BET && n->to[a] >= g_pks.stack - 1e-9;
    if (n->act[a] < PKA_BET) snprintf(o, cap, "%s", nm[n->act[a]]); else if (ai) snprintf(o, cap, "all-in %g", n->to[a]); else snprintf(o, cap, "%s %.4g", nm[n->act[a]], n->to[a]);
}
/* fracoes do pote: lista de numeros (0.5 ou 50 = metade) */
static int pks_fracs(const char *k, double *o, double def) { int n; double *v = xj_dvec(xa(k), &n); if (!xa(k)) { o[0] = def; return 1; } if (n > 5) xm_fail("%s takes at most 5 sizes.", k); for (int i = 0; i < n; i++) { o[i] = v[i] > 5 ? v[i] / 100 : v[i]; if (o[i] <= 0) xm_fail("%s are fractions of the pot, like [0.5, 1].", k); for (int j = i; j > 0 && o[j] < o[j - 1]; j--) { const double t = o[j]; o[j] = o[j - 1]; o[j - 1] = t; } } return n; }
static void pko_solve(void) {
    pk_init(); memset(&g_pks, 0, sizeof g_pks); g_pks.nb = pk_arg_board(g_pks.board); if (g_pks.nb < 4) xm_fail("solve covers the turn and the river: pass board with 4 or 5 cards. For all-in or fold before the flop use push_fold.");
    const uint64_t bm = pk_mask(g_pks.board, g_pks.nb, 0, "board"); uint64_t bb = 0; for (int i = 0; i < g_pks.nb; i++) bb |= pk_bit(g_pks.board[i]);
    static const char *const key[2] = {"oop", "ip"};
    for (int p = 0; p < 2; p++) { const char *t = pk_rtext(xa(key[p])); if (!t) xm_fail("pass oop and ip: the ranges of the player who acts first and of the one in position."); g_pks.r[p] = pk_range_new(t); if (!pk_r_filter(g_pks.r[p], bm)) xm_fail("the range %s has no hand left on this board.", key[p]); }
    g_pks.pot = pk_need("pot", "the pot at the start of the street"); g_pks.stack = pk_need("stack", "the chips each player still has"); if (g_pks.pot <= 0 || g_pks.stack <= 0) xm_fail("pot and stack must be positive.");
    g_pks.nbets = pks_fracs("bets", g_pks.bets, 0.66); g_pks.nraises = pks_fracs("raises", g_pks.raises, 1); g_pks.allin = xa("allin") ? xa_flag("allin") : 1; g_pks.maxr = (int)xa_int("max_raises", 2) + 1; if (g_pks.maxr < 1 || g_pks.maxr > 5) xm_fail("max_raises must be 0 to 4.");
    for (int p = 0; p < 2; p++) { const PkRange *r = g_pks.r[p]; const int n = g_pks.nh[p] = r->n; g_pks.id[p] = (uint16_t *)xm_alloc(2 * (size_t)n); g_pks.w0[p] = (float *)xm_alloc(4 * (size_t)n); memcpy(g_pks.id[p], r->id, 2 * (size_t)n); for (int i = 0; i < n; i++) g_pks.w0[p][i] = r->w[r->id[i]]; }
    double Z = 0;
    for (int p = 0; p < 2; p++) { g_pks.same[p] = (int16_t *)xm_alloc(2 * (size_t)g_pks.nh[p]); for (int i = 0; i < g_pks.nh[p]; i++) { g_pks.same[p][i] = -1; for (int j = 0; j < g_pks.nh[!p]; j++) if (g_pks.id[!p][j] == g_pks.id[p][i]) g_pks.same[p][i] = (int16_t)j; } }
    for (int i = 0; i < g_pks.nh[0]; i++) for (int j = 0; j < g_pks.nh[1]; j++) if (!(pk_m52[g_pks.id[0][i]] & pk_m52[g_pks.id[1][j]])) Z += (double)g_pks.w0[0][i] * g_pks.w0[1][j];
    if (Z <= 0) xm_fail("the two ranges cannot be dealt together: every pair repeats a card.");
    if (g_pks.nb == 5) pks_board(0, bm, bb); else for (int c = 0; c < 52; c++) if (!(bm >> c & 1)) pks_board(c, bm | 1ull << c, bb | pk_bit(c));
    xm_stage("building the betting tree", "Use fewer bets/raises, narrower ranges, or a river board."); PkNode *root = pks_build(0, 0, 0, 0, 0, g_pks.nb, 0);
    const double goal = xa_num("accuracy", 0.3), room = (g_xm.deadline - g_xm.t0) * 0.7; const long long mx = xa_int("iters", 3000); float out[PK_NC]; double ex = 1e9; int it = 0;
    xm_stage("the solver", "Use fewer bets or narrower ranges, or pass a larger time_ms.");
    while (it < mx) {
        it++; pks_walk(root, 0, 0, g_pks.w0[1], it, out); pks_walk(root, 1, 0, g_pks.w0[0], it, out);
        const int late = xm_now() - g_xm.t0 > room;
        if (it % 25 == 0 || late || it == mx) { ex = (pks_value(root, 0, 1, Z, out) + pks_value(root, 1, 1, Z, out) - g_pks.pot) / 2 / g_pks.pot * 100; if (ex < goal || late) break; }
    }
    float ev1[PK_NC], ev0[PK_NC]; const double v1 = pks_value(root, 1, 2, Z, ev1), v0 = pks_value(root, 0, 2, Z, ev0);
    xm_p("%s, pot %g, stacks %g: %d iterations, %d tree nodes, exploitability %.3f%% of the pot%s\n", g_pks.nb == 5 ? "river" : "turn", g_pks.pot, g_pks.stack, it, g_pks.nodes, ex < 0 ? 0 : ex, ex > goal ? " (stopped by the time limit: raise time_ms or simplify)" : "");
    xm_p("value: oop %.4f, ip %.4f (share of the pot plus later winnings)\n", v0, v1);
    /* caminho ate o no pedido */
    PkNode *n = root; const char *path = xa_str("path", ""); const float *rc[2] = {g_pks.w0[0], g_pks.w0[1]}; uint64_t extra = 0; float *rr[2]; for (int p = 0; p < 2; p++) { rr[p] = (float *)xm_alloc(4 * PK_NC); memcpy(rr[p], rc[p], 4 * (size_t)g_pks.nh[p]); }
    for (const char *s = path; *s;) {
        while (*s == ' ' || *s == ',' || *s == '>') s++;
        if (!*s) break;
        char tk[40]; size_t l = strcspn(s, ",>"); snprintf(tk, sizeof tk, "%.*s", (int)(l < 39 ? l : 39), s); s += l;
        if (n->type == PKS_CHANCE) { int c; if (pk_read_cards(tk, &c, 1, NULL) != 1 || !n->riv[c]) xm_fail("the path reached the river card: the next item must be a card that is not on the board, like 2c (got \"%s\").", tk); for (int p = 0; p < 2; p++) for (int i = 0; i < g_pks.nh[p]; i++) if (pk_m52[g_pks.id[p][i]] >> c & 1) rr[p][i] = 0; extra = 1ull << c; n = n->riv[c]; continue; }
        if (n->type != PKS_DEC) xm_fail("the path goes past the end of the hand at \"%s\".", tk);
        int best = -1; double bd = 1e18; const double x = strpbrk(tk, "0123456789") ? atof(strpbrk(tk, "0123456789")) : -1; const int ai = strstr(tk, "all") != NULL;
        for (int a = 0; a < n->na; a++) { const char *w[] = {"fold", "check", "call", "bet", "raise"}; if (ai ? n->act[a] < PKA_BET || n->to[a] < g_pks.stack - 1e-9 : strncmp(tk, w[n->act[a]], strlen(w[n->act[a]])) != 0) continue; const double d = x < 0 ? 0 : fabs(n->to[a] - x); if (d < bd) { bd = d; best = a; } }
        if (best < 0) { char av[300] = "", nm[40]; for (int a = 0; a < n->na; a++) { pks_actname(n, a, nm, sizeof nm); snprintf(av + strlen(av), sizeof av - strlen(av), "%s%s", a ? ", " : "", nm); } xm_fail("path item \"%s\" is not an action here. Available: %s.", tk, av); }
        const int p = n->pl, nh = g_pks.nh[p]; for (int i = 0; i < nh; i++) { float sg[8]; pks_strat(n, 1, i, nh, sg); rr[p][i] *= sg[best]; } n = n->ch[best];
    }
    if (n->type == PKS_CHANCE) { xm_ps("The path ends at the river card: add a card to it (like \"check, check, 2c\") to see the river strategy.\n"); return; }
    if (n->type != PKS_DEC) { xm_ps("The path ends the hand: no decision left.\n"); return; }
    (void)extra; const int p = n->pl, nh = g_pks.nh[p]; char nm[40]; double tot = 0, fa[8] = {0}, cw[169] = {0}, ca[169][8], ce[169] = {0}; memset(ca, 0, sizeof ca); const float *ev = p ? ev1 : ev0;
    double *Zi = (double *)xm_alloc(8 * PK_NC); for (int i = 0; i < nh; i++) for (int j = 0; j < g_pks.nh[!p]; j++) if (!(pk_m52[g_pks.id[p][i]] & pk_m52[g_pks.id[!p][j]])) Zi[i] += g_pks.w0[!p][j];
    for (int i = 0; i < nh; i++) { float s[8]; pks_strat(n, 1, i, nh, s); const int c = pk_cls[g_pks.id[p][i]]; const double w = rr[p][i]; tot += w; cw[c] += w; if (Zi[i] > 0) ce[c] += w * ev[i] / Zi[i]; for (int a = 0; a < n->na; a++) { fa[a] += w * s[a]; ca[c][a] += w * s[a]; } }
    xm_p("%s to act%s%s:", p ? "ip" : "oop", *path ? " after " : " first", path); for (int a = 0; a < n->na; a++) { pks_actname(n, a, nm, sizeof nm); xm_p("%s %s %.1f%%", a ? "," : "", nm, tot > 0 ? 100 * fa[a] / tot : 0); } xm_ps("\n");
    int hc[2]; if (xa("hand")) { pk_arg_hand(hc); const int id = pk_idx(hc[0], hc[1]); int f = 0; for (int i = 0; i < nh; i++) if (g_pks.id[p][i] == id) { float s[8]; f = 1; pks_strat(n, 1, i, nh, s); xm_p("%s%s:", pk_cstr(hc[0]), pk_cstr(hc[1])); for (int a = 0; a < n->na; a++) { pks_actname(n, a, nm, sizeof nm); xm_p("%s %s %.1f%%", a ? "," : "", nm, 100 * s[a]); } xm_ps("\n"); } if (!f) xm_fail("hand is not in the range of the player to act (%s).", key[p]); return; }
    xm_p("%-5s %6s", "hand", "combos"); for (int a = 0; a < n->na; a++) { pks_actname(n, a, nm, sizeof nm); xm_p(" %12s", nm); } xm_ps(n == root ? "       EV\n" : "\n");
    const int rows = (int)xa_int("rows", 45); int k = 0, more = 0;
    for (int q = 0; q < 169; q++) { const int c = pk_ord[q]; if (cw[c] <= 1e-6 * tot) continue; if (k++ >= rows) { more++; continue; } xm_p("%-5s %6.1f", pk_clsname(c), cw[c]); for (int a = 0; a < n->na; a++) xm_p(" %11.1f%%", 100 * ca[c][a] / cw[c]); if (n == root) xm_p(" %8.3f", ce[c] / cw[c]); xm_ps("\n"); }
    if (more) xm_p("%d more hands (rows to show them, hand for one combination)\n", more);
    if (n == root) xm_ps("path shows another decision, like \"check\" or \"check, bet 5\".\n");
}
