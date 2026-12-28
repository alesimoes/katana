/* ---------- games/poker_equity.c: equidade exata ou por Monte Carlo entre intervalos, probabilidades e outs (docs/poker.md) ---------- */
typedef struct { double eq[10], win[10], tie[10], se[10]; int exact, split; double n; } PkEq;      /* split: win e tie validos */

/* sorteia o confronto de dois intervalos numa mesa completa, em ordem de forca, descontando cartas repetidas: soma em *w e *t */
typedef struct { uint32_t v; uint16_t id; } PkSv;
static int pk_svcmp(const void *a, const void *b) { const uint32_t x = ((const PkSv *)a)->v, y = ((const PkSv *)b)->v; return x < y ? -1 : x > y; }
static int pk_sv_fill(PkSv *s, const PkRange *r, uint64_t bm, uint64_t bb) {
    int n = 0;
    for (int i = 0; i < r->n; i++) { const int k = r->id[i]; if (pk_m52[k] & bm) continue; s[n].v = pk_eval(bb | pk_bits[k]); s[n++].id = (uint16_t)k; }
    return n;
}
static void pk_showdown2(PkSv *A, int na, PkSv *B, int nb, const float *wa, const float *wb, double *w, double *t, double *tot) {
    double W = 0, T = 0, Z = 0;
    if ((long)na * nb <= 3000) {
        for (int i = 0; i < na; i++) { const uint64_t m = pk_m52[A[i].id]; double x = 0, y = 0, z = 0;
            for (int j = 0; j < nb; j++) if (!(m & pk_m52[B[j].id])) { const double q = wb[B[j].id]; z += q; if (A[i].v > B[j].v) x += q; else if (A[i].v == B[j].v) y += q; }
            W += x * wa[A[i].id]; T += y * wa[A[i].id]; Z += z * wa[A[i].id]; }
    } else {
        qsort(A, (size_t)na, sizeof *A, pk_svcmp); qsort(B, (size_t)nb, sizeof *B, pk_svcmp);
        double lo[52] = {0}, all[52] = {0}, sl = 0, sa = 0;
        for (int j = 0; j < nb; j++) { const double q = wb[B[j].id]; sa += q; all[pk_ca[B[j].id]] += q; all[pk_cb[B[j].id]] += q; }
        int j = 0;
        for (int i = 0; i < na;) {
            int i2 = i; while (i2 < na && A[i2].v == A[i].v) i2++;
            while (j < nb && B[j].v < A[i].v) { const double q = wb[B[j].id]; sl += q; lo[pk_ca[B[j].id]] += q; lo[pk_cb[B[j].id]] += q; j++; }
            int j2 = j; double se = 0, eqc[52] = {0};
            while (j2 < nb && B[j2].v == A[i].v) { const double q = wb[B[j2].id]; se += q; eqc[pk_ca[B[j2].id]] += q; eqc[pk_cb[B[j2].id]] += q; j2++; }
            for (; i < i2; i++) {
                const int id = A[i].id, a = pk_ca[id], b = pk_cb[id]; const double q = wa[id];
                W += q * (sl - lo[a] - lo[b]);
                T += q * (se - eqc[a] - eqc[b] + (se > 0 ? wb[id] : 0));      /* a mesma mao empata consigo: foi tirada duas vezes */
                Z += q * (sa - all[a] - all[b] + wb[id]);
            }
        }
    }
    *w += W; *t += T; *tot += Z;
}
/* chama f para cada mesa completa que comeca em board */
static double pk_nboards(int nb, int left) { double r = 1; for (int i = 0; i < 5 - nb; i++) r = r * (left - i) / (i + 1); return r; }
typedef struct { PkRange **r; int np; uint64_t used; int cards[52], nc; PkSv *A, *B; double w, t, tot; double sw[10], st[10], se[10]; } PkEx;
static void pk_ex_multi(PkEx *x, uint64_t bm, uint64_t bb, int p, uint64_t used, double wt, uint32_t *v) {
    if (p == x->np) {
        uint32_t m = 0; int k = 0; for (int i = 0; i < p; i++) { if (v[i] > m) { m = v[i]; k = 1; } else if (v[i] == m) k++; }
        for (int i = 0; i < p; i++) if (v[i] == m) { x->se[i] += wt / k; if (k == 1) x->sw[i] += wt; else x->st[i] += wt; }
        x->tot += wt; return;
    }
    const PkRange *r = x->r[p];
    for (int i = 0; i < r->n; i++) { const int id = r->id[i]; if (pk_m52[id] & used) continue; v[p] = pk_eval(bb | pk_bits[id]); pk_ex_multi(x, bm, bb, p + 1, used | pk_m52[id], wt * r->w[id], v); }
}
static void pk_ex_board(PkEx *x, int nb, int from, uint64_t bm, uint64_t bb) {
    if (nb == 5) {
        xm_tick();
        if (x->np == 2) { const int a = pk_sv_fill(x->A, x->r[0], bm, bb), b = pk_sv_fill(x->B, x->r[1], bm, bb); pk_showdown2(x->A, a, x->B, b, x->r[0]->w, x->r[1]->w, &x->w, &x->t, &x->tot); }
        else { uint32_t v[10]; pk_ex_multi(x, bm, bb, 0, bm, 1, v); }
        return;
    }
    for (int i = from; i < x->nc; i++) pk_ex_board(x, nb + 1, i + 1, bm | 1ull << x->cards[i], bb | pk_bit(x->cards[i]));
}
static int pk_uniform(const PkRange *r, double *cw) {      /* peso igual dentro de cada classe? */
    float f[169]; for (int c = 0; c < 169; c++) f[c] = -1;
    for (int i = 0; i < PK_NC; i++) { const int c = pk_cls[i]; if (f[c] < 0) f[c] = r->w[i]; else if (f[c] != r->w[i]) return 0; }
    for (int c = 0; c < 169; c++) cw[c] = f[c];
    return 1;
}
/* equidade de np intervalos. force: 0 escolhe, 1 exata, 2 Monte Carlo. Os intervalos sao filtrados pelas cartas mortas */
static void pk_equity(PkRange **r, int np, const int *board, int nb, uint64_t dead, int iters, int force, uint64_t seed, PkEq *o) {
    memset(o, 0, sizeof *o); o->split = 1;
    uint64_t bm = dead, bb = 0; for (int i = 0; i < nb; i++) { bm |= 1ull << board[i]; bb |= pk_bit(board[i]); }
    double prod = 1, sum = 0;
    for (int i = 0; i < np; i++) { if (!pk_r_filter(r[i], bm)) xm_fail("player %d (%s) has no hand left after removing the board and dead cards.", i + 1, r[i]->name); prod *= r[i]->n; sum += r[i]->n; }
    if (np == 2 && !nb && !dead && force != 2) {
        double *a = (double *)xm_alloc(169 * 8), *b = (double *)xm_alloc(169 * 8);
        if (pk_uniform(r[0], a) && pk_uniform(r[1], b)) {      /* tabela exata das 169 classes */
            double e = 0, z = 0; pk_ways_init();
            for (int i = 0; i < 169; i++) if (a[i] > 0) for (int j = 0; j < 169; j++) if (b[j] > 0) { const double q = a[i] * b[j] * pk_ways[i][j]; e += q * pk_pre_eq(i, j); z += q; }
            if (z > 0) { o->eq[0] = e / z; o->eq[1] = 1 - o->eq[0]; o->exact = 1; o->split = 0; o->n = z * 1712304; return; }
        }
    }
    PkEx x; memset(&x, 0, sizeof x); x.r = r; x.np = np;
    for (int c = 0; c < 52; c++) if (!(bm >> c & 1)) x.cards[x.nc++] = c;
    /* custo estimado em nanossegundos */
    const double boards = pk_nboards(nb, x.nc), cost = np == 2 ? boards * (sum * 10 + (prod <= 3000 ? prod * 2 : sum * 80)) : boards * prod * 12;
    if (force == 1 && cost > 6e10) xm_fail("an exact enumeration is too large here (%.3g deals). Drop exact, give more board cards or narrower ranges.", boards * prod);
    if (force == 1 || (force == 0 && cost < 2.5e9)) {
        x.A = (PkSv *)xm_alloc(sizeof(PkSv) * PK_NC); x.B = (PkSv *)xm_alloc(sizeof(PkSv) * PK_NC);
        xm_stage("exact equity", "Drop exact to sample instead.");
        pk_ex_board(&x, nb, 0, bm, bb);
        if (x.tot <= 0) xm_fail("the hands or ranges cannot be dealt together: every combination repeats a card.");
        o->exact = 1; o->n = x.tot;
        if (np == 2) { o->win[0] = x.w / x.tot; o->tie[0] = o->tie[1] = x.t / x.tot; o->win[1] = 1 - o->win[0] - o->tie[0]; for (int i = 0; i < 2; i++) o->eq[i] = o->win[i] + o->tie[i] / 2; }
        else for (int i = 0; i < np; i++) { o->win[i] = x.sw[i] / x.tot; o->tie[i] = x.st[i] / x.tot; o->eq[i] = x.se[i] / x.tot; }
        return;
    }
    /* Monte Carlo: sorteia por peso acumulado e descarta a amostra inteira quando uma carta se repete */
    xm_stage("Monte Carlo equity", "Lower iters.");
    double **cum = (double **)xm_alloc(sizeof(double *) * (size_t)np);
    for (int p = 0; p < np; p++) { cum[p] = (double *)xm_alloc(8 * (size_t)r[p]->n); double s = 0; for (int i = 0; i < r[p]->n; i++) cum[p][i] = s += r[p]->w[r[p]->id[i]]; }
    int done = 0; double e2[10] = {0}; long long tries = 0;
    while (done < iters) {
        xm_tick();
        if (++tries > 3000000 && done < 100) xm_fail("the hands or ranges can almost never be dealt together: too many repeated cards. Widen the ranges or use fewer players.");
        uint64_t used = bm, h[10]; int ok = 1;
        for (int p = 0; p < np; p++) {
            const double u = pk_rndd(&seed) * cum[p][r[p]->n - 1]; int lo = 0, hi = r[p]->n - 1;
            while (lo < hi) { const int m = (lo + hi) / 2; if (cum[p][m] > u) hi = m; else lo = m + 1; }
            const int id = r[p]->id[lo]; if (pk_m52[id] & used) { ok = 0; break; }
            used |= pk_m52[id]; h[p] = pk_bits[id];
        }
        if (!ok) continue;
        uint64_t b = bb; for (int k = nb; k < 5; k++) { int c; do c = pk_rndn(&seed, 52); while (used >> c & 1); used |= 1ull << c; b |= pk_bit(c); }
        uint32_t v[10], m = 0; int k = 0;
        for (int p = 0; p < np; p++) { v[p] = pk_eval(b | h[p]); if (v[p] > m) { m = v[p]; k = 1; } else if (v[p] == m) k++; }
        for (int p = 0; p < np; p++) if (v[p] == m) { const double e = 1.0 / k; o->eq[p] += e; e2[p] += e * e; if (k == 1) o->win[p]++; else o->tie[p]++; }
        done++;
    }
    for (int p = 0; p < np; p++) { o->eq[p] /= done; o->win[p] /= done; o->tie[p] /= done; const double v = e2[p] / done - o->eq[p] * o->eq[p]; o->se[p] = v > 0 ? sqrt(v / done) : 0; }
    o->n = done;
}

/* ---- operacoes ---- */
static void pko_evaluate(void) {
    pk_init(); int b[5]; const int nb = pk_arg_board(b); uint64_t bm = pk_mask(b, nb, 0, "board"), bb = 0; for (int i = 0; i < nb; i++) bb |= pk_bit(b[i]);
    XJ *hs = xa("hands"); XJ one = {0}; XJ *arr[1];
    if (!hs) { hs = xa("hand"); if (!hs) xm_fail("pass hand (\"Ah Kd\") or hands (a list of them), and board when there is one."); arr[0] = hs; one.t = XJ_ARR; one.n = 1; one.v = arr; if (hs->t != XJ_ARR) hs = &one; }
    if (hs->t != XJ_ARR || hs->n < 1 || hs->n > 23) xm_fail("hands must be a list like [\"Ah Kd\", \"QsQc\"].");
    uint32_t v[23], best = 0; uint64_t used = bm;
    for (int i = 0; i < hs->n; i++) {
        const char *t = xj_text(hs->v[i]), *bad = NULL; int c[7]; const int n = t ? pk_read_cards(t, c, 7, &bad) : -1;
        if (n < 0 || n + nb < 5 || n + nb > 7) xm_fail("hand %d must give 5 to 7 cards together with the board (it gives %d).", i + 1, n < 0 ? 0 : n + nb);
        used = pk_mask(c, n, used, t); uint64_t h = bb; for (int k = 0; k < n; k++) h |= pk_bit(c[k]);
        v[i] = pk_eval(h); if (v[i] > best) best = v[i];
    }
    int k = 0; for (int i = 0; i < hs->n; i++) k += v[i] == best;
    for (int i = 0; i < hs->n; i++) { char d[90]; pk_describe(v[i], d, sizeof d); xm_p("%s: %s%s\n", xj_text(hs->v[i]), d, hs->n < 2 || v[i] != best ? "" : k > 1 ? "  <- splits the pot" : "  <- wins"); }
}
static void pko_equity(void) {
    pk_init(); XJ *hs = xa("hands"); if (!hs) hs = xa("ranges");
    if (!hs || hs->t != XJ_ARR || hs->n < 2 || hs->n > 10) xm_fail("pass hands: a list of 2 to 10 hands or ranges, like [\"AhKh\", \"QQ+, AKs\"].");
    int b[5], d[20]; const int nb = pk_arg_board(b), nd = pk_arg_cards("dead", d, 20); uint64_t m = pk_mask(b, nb, 0, "board"); const uint64_t dead = pk_mask(d, nd, m, "dead") & ~m;
    PkRange *r[10]; for (int i = 0; i < hs->n; i++) { const char *t = pk_rtext(hs->v[i]); if (!t) xm_fail("hands[%d] must be text.", i); r[i] = pk_range_new(t); }
    long long it = xa_int("iters", 400000); if (it < 1000) it = 1000; if (it > 50000000) it = 50000000;
    PkEq q; pk_equity(r, hs->n, b, nb, dead, (int)it, xa_flag("exact") ? 1 : xa("iters") ? 2 : 0, (uint64_t)xa_int("seed", 1), &q);
    for (int i = 0; i < hs->n; i++) {
        xm_p("%-24s equity %.2f%%", r[i]->name, 100 * q.eq[i]);
        if (q.split) xm_p("  (win %.2f%%, tie %.2f%%)", 100 * q.win[i], 100 * q.tie[i]);
        if (!q.exact) xm_p("  +/- %.2f%% (95%%)", 196 * q.se[i]);
        if (r[i]->n > 1) xm_p("  [%.0f combos]", pk_range_combos(r[i]));
        xm_ps("\n");
    }
    if (q.exact) xm_ps("Exact: every possible deal was counted.\n"); else xm_p("Monte Carlo: %.0f random deals (iters for more, exact=true to enumerate).\n", q.n);
}
/* probabilidade da mao final por rua */
static void pk_dist(uint64_t used, uint64_t h, int add, int from, double *n) {
    if (!add) { n[pk_eval(h) >> 26]++; return; }
    for (int c = from; c < 52; c++) if (!(used >> c & 1)) pk_dist(used, h | pk_bit(c), add - 1, c + 1, n);
}
static void pko_odds(void) {
    pk_init(); int h[2], b[5]; pk_arg_hand(h); const int nb = pk_arg_board(b); uint64_t used = pk_mask(b, nb, pk_mask(h, 2, 0, "hand"), "board"), s = pk_bit(h[0]) | pk_bit(h[1]);
    for (int i = 0; i < nb; i++) s |= pk_bit(b[i]);
    static const char *const st[6] = {"", "", "", "flop", "turn", "river"};
    if (nb) { char d[90]; pk_describe(pk_eval(s), d, sizeof d); xm_p("now: %s\n", d); }
    double n[3][9] = {{0}}; int k = 0, sts[3];
    for (int t = nb < 3 ? 3 : nb + 1; t <= 5; t++) { pk_dist(used, s, t - nb, 0, n[k]); sts[k++] = t; xm_check_time(); }
    if (!k) { xm_ps("The board is complete: nothing left to draw.\n"); return; }
    xm_p("%-16s", "made hand by"); for (int j = 0; j < k; j++) xm_p("%10s", st[sts[j]]); xm_ps("\n");
    double tot[3] = {0}; for (int j = 0; j < k; j++) for (int c = 0; c < 9; c++) tot[j] += n[j][c];
    for (int c = 8; c >= 0; c--) { double any = 0; for (int j = 0; j < k; j++) any += n[j][c]; if (!any) continue; xm_p("%-16s", g_pk_cat[c]); for (int j = 0; j < k; j++) xm_p("%9.4f%%", 100 * n[j][c] / tot[j]); xm_ps("\n"); }
    xm_ps("Exact counts of the best five-card hand, board cards included.\n");
}
static void pko_outs(void) {
    pk_init(); int h[2], b[5]; pk_arg_hand(h); const int nb = pk_arg_board(b); if (nb != 3 && nb != 4) xm_fail("outs needs a flop or a turn: pass board with 3 or 4 cards.");
    const uint64_t used = pk_mask(b, nb, pk_mask(h, 2, 0, "hand"), "board"); uint64_t bb = 0; for (int i = 0; i < nb; i++) bb |= pk_bit(b[i]);
    const uint64_t me = pk_bit(h[0]) | pk_bit(h[1]); const uint32_t now = pk_eval(me | bb); char d[90]; pk_describe(now, d, sizeof d); xm_p("now: %s\n", d);
    const char *vt = pk_rtext(xa("villain")); int outs = 0, left = 0; uint64_t om = 0;
    if (vt) {
        PkRange *a = pk_range_new("random"); memset(a->w, 0, sizeof a->w); a->w[pk_idx(h[0], h[1])] = 1; pk_r_list(a); snprintf(a->name, sizeof a->name, "hand");
        PkRange *v = pk_range_new(vt), *r[2] = {a, v}, *tv = pk_range_new("random"); PkEq q;
        pk_r_filter(v, used); if (!v->n) xm_fail("the villain range has no hand left after removing the known cards."); memcpy(tv, v, sizeof *tv);
        pk_equity(r, 2, b, nb, 0, 100000, 1, 1, &q); const double base = q.eq[0]; xm_p("equity against %s: %.2f%% (exact)\n", tv->name, 100 * base);
        xm_ps("next card -> equity, best first:\n"); double e[52]; int ord[52], n = 0;
        for (int c = 0; c < 52; c++) if (!(used >> c & 1)) {
            left++; memcpy(v, tv, sizeof *v); pk_r_filter(v, 1ull << c); if (!v->n) continue;
            int nbd[5]; memcpy(nbd, b, sizeof(int) * (size_t)nb); nbd[nb] = c; pk_equity(r, 2, nbd, nb + 1, 0, 100000, 1, 1, &q);
            e[c] = q.eq[0]; int j = n++; while (j > 0 && e[ord[j - 1]] < e[c]) { ord[j] = ord[j - 1]; j--; } ord[j] = c;
            if (base < 0.5 && e[c] > 0.5) { outs++; om |= 1ull << c; }
        }
        for (int i = 0; i < n;) { int j = i; xm_p(" %5.1f%%:", 100 * e[ord[i]]); while (j < n && e[ord[i]] - e[ord[j]] < 0.02) xm_p(" %s", pk_cstr(ord[j++])); xm_ps("\n"); i = j; }
        if (base < 0.5) xm_p("outs that put you ahead: %d\n", outs); else { xm_ps("You are ahead already, so no outs are counted.\n"); return; }
    } else {      /* sem adversario: cartas que melhoram a categoria usando a mao, nao so a mesa */
        for (int cat = 8; cat > 0; cat--) {
            int k = 0; XmS s = {0};
            for (int c = 0; c < 52; c++) if (!(used >> c & 1)) {
                const uint32_t v = pk_eval(me | bb | pk_bit(c)); if ((int)(v >> 26) != cat || cat <= (int)(now >> 26)) continue;
                const uint64_t t = bb | pk_bit(c); int same = 0;      /* a mesa sozinha ja da essa categoria? (4 ou 5 cartas) */
                if (nb == 4) same = pk_eval(t) >> 26 == (unsigned)cat;
                else { int m[4] = {0}, x = 0, y = 0; for (int i = 0; i < nb; i++) { m[i] = b[i] >> 2; } m[3] = c >> 2; for (int i = 0; i < 4; i++) for (int j = 0; j < i; j++) x += m[i] == m[j]; y = x == 6 ? PK_QUADS : x == 3 ? PK_TRIPS : x == 2 ? PK_TWOPAIR : x == 1 ? PK_PAIR : 0; same = y == cat; }
                if (same) continue;
                k++; om |= 1ull << c; xs_printf(&s, " %s", pk_cstr(c));
            }
            if (k) xm_p("%2d to %s:%s\n", k, g_pk_cat[cat], xs_str(&s));
        }
        for (int c = 0; c < 52; c++) if (!(used >> c & 1)) left++;
        outs = __builtin_popcountll(om); xm_p("cards that improve your hand: %d (a better hand is not always the best hand; pass villain to count real outs)\n", outs);
    }
    const double p1 = (double)outs / left, p2 = 1 - (double)(left - outs) * (left - outs - 1) / ((double)left * (left - 1));
    xm_p("hit on the next card: %d/%d = %.2f%%", outs, left, 100 * p1);
    if (nb == 3) xm_p("; by the river: %.2f%%", 100 * p2);
    xm_p("\nquick rule (outs x 2%s): %d%%%s\n", nb == 3 ? ", x 4 for two cards" : "", outs * 2, "");
}
/* frequencia exata das categorias em todas as maos de 5 ou 7 cartas */
static void pk_freq(int n, int from, uint64_t h, double *k) {
    if (!n) { k[pk_eval(h) >> 26]++; return; }
    if (n == 3) xm_tick();
    for (int c = from; c <= 52 - n; c++) pk_freq(n - 1, c + 1, h | pk_bit(c), k);
}
static void pko_frequencies(void) {
    pk_init(); const long long n = xa_int("cards", 7); if (n < 5 || n > 7) xm_fail("cards must be 5, 6 or 7.");
    double k[9] = {0}, t = 0; pk_freq((int)n, 0, 0, k); for (int i = 0; i < 9; i++) t += k[i];
    for (int i = 8; i >= 0; i--) xm_p("%-16s %10.0f  %.4f%%\n", g_pk_cat[i], k[i], 100 * k[i] / t);
    xm_p("total %.0f hands of %lld cards\n", t, n);
}
