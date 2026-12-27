/* ---------- games/poker_review.c: revisao de um historico de maos depois da sessao (docs/poker.md) ----------
 * Limites que ficam no codigo, sem chave para desligar:
 *  - um arquivo por vez, e so de sessao encerrada: a mao mais nova tem de ter mais de PKV_WAIT_H horas (fuso desconhecido conta pelo
 *    pior caso); mao sem data ou sem o resumo final nao entra;
 *  - so maos que o usuario jogou (com as cartas dele no texto); maos observadas sao descartadas sem ler os jogadores;
 *  - adversarios ganham um rotulo valido so nesta mesa e nesta sessao (T1-P3): o nome nao sai no resultado, nada e gravado, e o mesmo
 *    nome em outra mesa vira outro rotulo. */
#define PKV_WAIT_H 12
#define PKV_GAP_S (3 * 3600)
typedef struct { int pl, st; char k; double add, to, pot, call; int allin; } PkVAct;      /* k: f x c b r; pot e call antes da acao */
typedef struct {
    int n, hero, bbp, key; char nm[10][48]; double stack[10], put[10], won[10]; int c[10][2], ord[10], behind[10]; double bb, sb, ante; int board[5], nb; PkVAct a[160]; int na; long long t; long no; int tour;
} PkVHand;
typedef struct { int key; char nm[48]; int hero, hands, vpip, pfr, tb, tbo, f3, f3o, cb, cbo, fcb, fcbo, aggr, calls, folds, saw, sd, wsd; double net, net2; } PkVPl;
typedef struct { double loss; long no; char txt[420]; } PkVErr;
static double pkv_amt(const char *s) {      /* "$1,234.50" ou "1500" */
    while (*s && !isdigit((unsigned char)*s)) s++;
    double v = 0, f = 0.1; for (; isdigit((unsigned char)*s) || (*s == ',' && isdigit((unsigned char)s[1]) && isdigit((unsigned char)s[2]) && isdigit((unsigned char)s[3])); s++) if (*s != ',') v = v * 10 + (*s - '0');
    if (*s == '.') for (s++; isdigit((unsigned char)*s); s++, f /= 10) v += (*s - '0') * f;
    return v;
}
static long long pkv_days(int y, int m, int d) { y -= m <= 2; const int e = y / 400, yo = y - e * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1; return (long long)e * 146097 + yo * 365 + yo / 4 - yo / 100 + dy - 719468; }
/* data da linha de cabecalho em segundos UTC; 0 = sem data */
static long long pkv_date(const char *l) {
    for (const char *p = l; *p; p++) {
        int y, m, d, h, mi, s, n = 0; if (!isdigit((unsigned char)*p) || (p > l && isdigit((unsigned char)p[-1]))) continue;
        if (sscanf(p, "%4d%*1[/-]%2d%*1[/-]%2d %2d:%2d:%2d%n", &y, &m, &d, &h, &mi, &s, &n) != 6 || !n || y < 1990 || m < 1 || m > 12 || d < 1 || d > 31) continue;
        static const struct { const char *z; int o; } Z[] = {{"UTC", 0}, {"GMT", 0}, {"WET", 0}, {"CET", 1}, {"CEST", 2}, {"EET", 2}, {"MSK", 3}, {"BRT", -3}, {"ART", -3}, {"ET", -5}, {"EST", -5}, {"EDT", -4}, {"CT", -6}, {"MT", -7}, {"PT", -8}, {"AEST", 10}};
        int off = -12; const char *q = p + n; while (*q == ' ') q++; size_t zl = 0; while (isalpha((unsigned char)q[zl])) zl++;      /* fuso desconhecido: o instante mais tarde possivel */
        for (size_t i = 0; i < sizeof Z / sizeof *Z; i++) if (strlen(Z[i].z) == zl && !strncmp(Z[i].z, q, zl)) off = Z[i].o;
        return pkv_days(y, m, d) * 86400 + h * 3600 + mi * 60 + s - off * 3600LL;
    }
    return 0;
}
static int pkv_who(const PkVHand *h, const char *l, const char *after) {      /* jogador cujo nome comeca a linha e e seguido de after */
    int b = -1; size_t bl = 0; for (int i = 0; i < h->n; i++) { const size_t k = strlen(h->nm[i]); if (k > bl && !strncmp(l, h->nm[i], k) && !strncmp(l + k, after, strlen(after))) { b = i; bl = k; } } return b;
}
/* le uma mao (linhas de s ate e). 0 = boa; senao o motivo: 1 observada, 2 incompleta, 3 outro jogo ou formato */
static int pkv_parse(char *s, char *e, PkVHand *h, char *table, size_t tcap) {
    memset(h, 0, sizeof *h); h->hero = -1; h->bbp = -1; int st = 0, sum = 0, first = 1; double sp[10] = {0}, pot = 0; h->no = 0; table[0] = 0; for (int i = 0; i < 10; i++) h->c[i][0] = -1;
    for (char *l = s; l < e;) {
        char *nl = memchr(l, '\n', (size_t)(e - l)); char *nx = nl ? nl + 1 : e; if (nl) *nl = 0; size_t L = strlen(l); while (L && (l[L - 1] == '\r' || l[L - 1] == ' ')) l[--L] = 0;
        if (first) { first = 0; if (!strstr(l, "Hold'em") || !strstr(l, "No Limit")) return 3; const char *q = strchr(l, '#'); h->no = q ? (long)(strtoull(q + 1, NULL, 10) % 1000000000ull) : 0; h->tour = strstr(l, "Tournament") != NULL; h->t = pkv_date(l); }
        else if (!strncmp(l, "Table ", 6)) { const char *q = strchr(l, '\''), *r = q ? strchr(q + 1, '\'') : NULL; if (r) snprintf(table, tcap, "%.*s", (int)(r - q - 1), q + 1); else snprintf(table, tcap, "%s", l + 6); }
        else if (sum) {}      /* o resumo repete o que ja foi lido */
        else if (!strncmp(l, "Seat ", 5) && !h->na && !st) {
            char *q = strstr(l, ": "), *r = NULL; for (char *x = q ? q : l; (x = strstr(x, " (")) != NULL; x++) if (strstr(x, "in chips")) r = x;
            if (q && r && h->n < 10 && r > q + 2) { snprintf(h->nm[h->n], 48, "%.*s", (int)(r - q - 2), q + 2); h->stack[h->n++] = pkv_amt(r); }
        } else if (!strncmp(l, "Dealt to ", 9)) { char *b = strrchr(l, '['); int c[2]; if (b && b > l + 10) { b[-1] = 0; const int w = pkv_who(h, l + 9, ""); if (w >= 0 && !strcmp(h->nm[w], l + 9) && pk_read_cards(b, c, 2, NULL) == 2) { h->hero = w; h->c[w][0] = c[0]; h->c[w][1] = c[1]; } } }
        else if (!strncmp(l, "*** ", 4)) {
            if (strstr(l, "FIRST") || strstr(l, "SECOND")) return 3;
            const int ns = strstr(l, "FLOP") ? 1 : strstr(l, "TURN") ? 2 : strstr(l, "RIVER") ? 3 : 0;
            if (ns) { st = ns; memset(sp, 0, sizeof sp); char *b = strrchr(l, '['); int c[3]; const int k = b ? pk_read_cards(b, c, 3, NULL) : -1; if (k != (ns == 1 ? 3 : 1) || h->nb + k > 5) return 3; for (int i = 0; i < k; i++) h->board[h->nb++] = c[i]; }
            if (strstr(l, "SUMMARY")) sum = 1;
        } else if (!strncmp(l, "Uncalled bet", 12)) { const char *q = strstr(l, "returned to "); const int w = q ? pkv_who(h, q + 12, "") : -1; if (w >= 0) h->put[w] -= pkv_amt(l + 12); }
        else {
            int w = pkv_who(h, l, " collected "); if (w >= 0) { h->won[w] += pkv_amt(l + strlen(h->nm[w]) + 11); goto next; }
            w = pkv_who(h, l, ": "); if (w < 0) goto next;
            const char *a = l + strlen(h->nm[w]) + 2; double hi = 0; for (int i = 0; i < h->n; i++) if (sp[i] > hi) hi = sp[i];
            if (!strncmp(a, "posts", 5)) {
                const double v = pkv_amt(a);
                if (strstr(a, "ante")) { h->put[w] += v; pot += v; if (v > h->ante) h->ante = v; }
                else { h->put[w] += v; pot += v; if (strstr(a, "small & big")) sp[w] += h->bb ? h->bb : v; else sp[w] += v; if (strstr(a, "big blind") && h->bbp < 0) { h->bbp = w; if (v > h->bb) h->bb = v; } else if (strstr(a, "small blind") && !h->sb) h->sb = v; }
            } else if (!strncmp(a, "shows [", 7)) { int c[2]; if (pk_read_cards(strtok(strchr((char *)a, '['), "]"), c, 2, NULL) == 2) { h->c[w][0] = c[0]; h->c[w][1] = c[1]; } }
            else {
                char k = !strncmp(a, "folds", 5) ? 'f' : !strncmp(a, "checks", 6) ? 'x' : !strncmp(a, "calls", 5) ? 'c' : !strncmp(a, "bets", 4) ? 'b' : !strncmp(a, "raises", 6) ? 'r' : 0; if (!k) goto next;
                if (h->na >= 160) return 3;
                PkVAct *x = &h->a[h->na++]; x->pl = w; x->st = st; x->k = k; x->pot = pot; x->call = hi - sp[w]; const double rem = h->stack[w] - h->put[w]; if (x->call > rem) x->call = rem > 0 ? rem : 0;
                if (k == 'c' || k == 'b') x->add = pkv_amt(a); else if (k == 'r') { const char *q = strstr(a, " to "); x->add = (q ? pkv_amt(q) : hi + pkv_amt(a)) - sp[w]; }
                sp[w] += x->add; h->put[w] += x->add; pot += x->add; x->to = sp[w]; x->allin = strstr(a, "all-in") != NULL;
            }
        }
    next:
        l = nx;
    }
    if (h->hero < 0) return 1;
    if (!sum || h->bbp < 0 || h->bb <= 0 || h->n < 2) return 2;
    if (h->t <= 0) return 2;
    /* ordem de acao antes do flop: comeca depois do big blind e termina nele; so quem agiu ou postou conta */
    int k = 0; for (int d = 1; d <= h->n; d++) { const int i = (h->bbp + d) % h->n; int in = h->put[i] > 0 || i == h->bbp; for (int j = 0; j < h->na && !in; j++) in = h->a[j].pl == i; if (in) h->ord[k++] = i; else h->behind[i] = -1; }
    for (int i = 0; i < k; i++) h->behind[h->ord[i]] = k - 1 - i;
    return 0;
}
static const char *pkv_posn(int b) { static const char *const p[] = {"BB", "SB", "BTN", "CO", "HJ", "LJ", "UTG", "UTG", "UTG", "UTG"}; return p[b < 0 ? 0 : b > 9 ? 9 : b]; }
static PkVPl *g_pkv_pl; static int g_pkv_n, g_pkv_cap;
static PkVPl *pkv_player(int key, const char *nm, int hero) {
    if (hero) key = -1;
    for (int i = 0; i < g_pkv_n; i++) if (g_pkv_pl[i].key == key && (hero || !strcmp(g_pkv_pl[i].nm, nm))) return &g_pkv_pl[i];
    if (g_pkv_n == g_pkv_cap) { g_pkv_cap = g_pkv_cap ? g_pkv_cap * 2 : 64; g_pkv_pl = (PkVPl *)xm_realloc(g_pkv_pl, sizeof(PkVPl) * (size_t)g_pkv_cap); }
    PkVPl *p = &g_pkv_pl[g_pkv_n++]; memset(p, 0, sizeof *p); p->key = key; p->hero = hero; snprintf(p->nm, sizeof p->nm, "%s", nm); return p;
}
static void pkv_stats(const PkVHand *h) {
    int first = -1, lastr = -1, nr = 0, v[10] = {0}, r[10] = {0}, fold[10] = {0}, cbd = 0, hadbet = 0; int fl[10] = {0}, foldfl[10] = {0};
    PkVPl *P[10]; for (int i = 0; i < h->n; i++) { P[i] = NULL; if (h->behind[i] >= 0) pkv_player(h->key, h->nm[i], i == h->hero); }
    for (int i = 0; i < h->n; i++) if (h->behind[i] >= 0) P[i] = pkv_player(h->key, h->nm[i], i == h->hero);
    for (int j = 0; j < h->na; j++) {
        const PkVAct *a = &h->a[j]; const int i = a->pl; PkVPl *p = P[i]; if (!p) continue;
        if (!a->st) {
            if (nr == 1 && !r[i]) { p->tbo++; if (a->k == 'r') p->tb++; }
            if (nr == 2 && first == i) { p->f3o++; if (a->k == 'f') p->f3++; }
            if (a->k == 'c' || a->k == 'r') v[i] = 1;
            if (a->k == 'r') { nr++; r[i] = 1; lastr = i; if (first < 0) first = i; }
        } else {
            if (a->k == 'b' || a->k == 'r') p->aggr++; else if (a->k == 'c') p->calls++; else if (a->k == 'f') p->folds++;
            if (a->st == 1) { if (i == lastr && !hadbet) { p->cbo++; if (a->k == 'b') { p->cb++; cbd = 1; } } else if (cbd == 1 && !fl[i]) { p->fcbo++; if (a->k == 'f') p->fcb++; } if (a->k == 'r') cbd = 2; if (a->k == 'b') hadbet = 1; if (cbd) fl[i] = 1; }
        }
        if (a->k == 'f') { fold[i] = 1; if (!a->st) foldfl[i] = 1; }
    }
    int alive = 0; for (int i = 0; i < h->n; i++) alive += P[i] && !fold[i];
    for (int i = 0; i < h->n; i++) if (P[i]) {
        PkVPl *p = P[i]; const double net = (h->won[i] - h->put[i]) / h->bb; p->hands++; p->vpip += v[i]; p->pfr += r[i]; p->net += net; p->net2 += net * net;
        if (h->nb >= 3 && !foldfl[i]) { p->saw++; if (!fold[i] && alive > 1 && h->nb == 5) { p->sd++; if (h->won[i] > 0) p->wsd++; } }
    }
}
/* faixa suposta de um adversario ate a acao de indice upto: pela posicao e pelas acoes; depois do flop, cada aposta mantem as maos
 * fortes daquela mesa e deixa as outras com peso baixo (blefes e projetos) */
static void pkv_range(const PkVHand *h, int i, int upto, PkRange *r) {
    double pct = 1; int nr = 0, me = 0, lim = 0;
    for (int j = 0; j < upto && !h->a[j].st; j++) { const PkVAct *a = &h->a[j]; if (a->k == 'r') { nr++; if (a->pl == i) me = nr; } else if (a->k == 'c' && a->pl == i) { lim = nr + 1; } }
    if (me >= 3) pct = 0.035; else if (me == 2) pct = 0.08; else if (me == 1) pct = pk_open_pct(h->behind[i]) / 100 * 1.1; else if (lim >= 3) pct = 0.07; else if (lim == 2) pct = 0.28; else if (lim == 1) pct = 0.5;
    const double sb = h->stack[i] / h->bb; if (me && sb <= 12 && pct < 0.3) pct = 0.3;
    pk_top_range(pct, r->w); uint64_t used = 0; for (int k = 0; k < 2; k++) used |= 1ull << h->c[h->hero][k];
    for (int j = 0; j < upto; j++) {
        const PkVAct *a = &h->a[j]; if (a->pl != i || !a->st || (a->k != 'b' && a->k != 'r')) continue;
        const int nb = a->st + 2; uint64_t bb = 0, bm = used; for (int k = 0; k < nb; k++) { bb |= pk_bit(h->board[k]); bm |= 1ull << h->board[k]; }
        static PkSv s[PK_NC]; pk_r_filter(r, bm); const int n = pk_sv_fill(s, r, bm, bb); qsort(s, (size_t)n, sizeof *s, pk_svcmp); double tot = 0, c = 0; for (int k = 0; k < n; k++) tot += r->w[s[k].id];
        const double keep = a->k == 'r' ? 0.3 : 0.5; for (int k = n - 1; k >= 0; k--) { const float w = r->w[s[k].id]; if (c > keep * tot) r->w[s[k].id] = w * (a->k == 'r' ? 0.12f : 0.3f); c += w; }
    }
    pk_r_list(r); snprintf(r->name, sizeof r->name, "assumed");
}
static PkVErr *g_pkv_e; static int g_pkv_ne;
static void pkv_err(double loss, long no, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void pkv_err(double loss, long no, const char *fmt, ...) {
    enum { MAX = 200 }; int at = g_pkv_ne; if (g_pkv_ne == MAX) { at = 0; for (int i = 1; i < MAX; i++) if (g_pkv_e[i].loss < g_pkv_e[at].loss) at = i; if (g_pkv_e[at].loss >= loss) return; } else g_pkv_ne++;
    PkVErr *x = &g_pkv_e[at]; x->loss = loss; x->no = no; va_list ap; va_start(ap, fmt); vsnprintf(x->txt, sizeof x->txt, fmt, ap); va_end(ap);
}
typedef struct { int limps, loose, tight, small, big, bets; double real, exp; int nall; } PkVTot;
static PkPfSol *pkv_pf(int m, double stack) {      /* equilibrio guardado por numero de jogadores e pilha arredondada */
    static struct { int m, s; PkPfSol *S; } t[64]; static int n; if (!g_pkv_ne && !stack) { n = 0; return NULL; }
    const int s = (int)(stack * 2 + 0.5); for (int i = 0; i < n; i++) if (t[i].m == m && t[i].s == s) return t[i].S;
    if (n == 64) return NULL;
    PkPf g; memset(&g, 0, sizeof g); g.m = g.tot = m; for (int i = 0; i < m; i++) g.st[i] = s < 2 ? 1 : s / 2.0; t[n].m = m; t[n].s = s; t[n].S = (PkPfSol *)xm_alloc(sizeof(PkPfSol)); pk_pf_solve(&g, 0.5, 0, 300, t[n].S); return t[n++].S;
}
static void pkv_hero(const PkVHand *h, PkVTot *T) {
    const int me = h->hero, cls = pk_class(h->c[me][0], h->c[me][1]); const double pc = pk_percentile(h->c[me][0], h->c[me][1]), bb = h->bb; char hc[8]; snprintf(hc, sizeof hc, "%s%s", pk_cstr(h->c[me][0]), pk_cstr(h->c[me][1]));
    static const char *const sn[] = {"preflop", "flop", "turn", "river"}; int opened = 0, seen = 0, live[10], allin = 0; for (int i = 0; i < h->n; i++) live[i] = h->behind[i] >= 0;
    for (int j = 0; j < h->na; j++) {
        const PkVAct *a = &h->a[j];
        if (a->pl != me) { if (!a->st && (a->k == 'c' || a->k == 'r')) opened = 1; if (a->k == 'f') live[a->pl] = 0; continue; }
        const int bh = h->behind[me]; const double eff = h->stack[me] / bb;
        if (!a->st && !opened && !seen && bh > 0) {      /* primeiro a entrar no pote */
            const double op = pk_open_pct(bh) / 100;
            if (eff <= 12 && !h->ante && bh <= 8) {
                PkPfSol *S = pkv_pf(bh + 1, eff); const double d = S ? S->evp[cls] : 0;
                if (a->k == 'f' && d > 0.05) pkv_err(d, h->no, "%s %s, %.3g bb: folded; all-in is worth about %+.2f bb against folding", pkv_posn(bh), hc, eff, d);
                else if (a->k == 'r' && a->allin && d < -0.05) pkv_err(-d, h->no, "%s %s, %.3g bb: all-in loses about %.2f bb against folding", pkv_posn(bh), hc, eff, -d);
            } else if (a->k == 'c') { T->limps++; }
            else if (a->k == 'r' && pc > op * 1.35 + 0.03) { T->loose++; pkv_err(0.15 + (pc - op) * 0.5, h->no, "%s %s: opened a hand in the top %.0f%%; the usual range there is about %.0f%%", pkv_posn(bh), hc, 100 * pc, 100 * op); }
            else if (a->k == 'f' && pc < op * 0.65) { T->tight++; pkv_err(0.15 + (op - pc) * 0.8, h->no, "%s %s: folded first in; the hand is in the top %.0f%% and about %.0f%% is usually opened", pkv_posn(bh), hc, 100 * pc, 100 * op); }
        } else if (a->call > 0 && (a->k == 'c' || a->k == 'f') && (a->st || a->call > 1.5 * bb)) {      /* pagar ou desistir de uma aposta */
            PkRange *r[10]; int np = 1; r[0] = (PkRange *)xm_alloc(sizeof(PkRange)); r[0]->w[pk_idx(h->c[me][0], h->c[me][1])] = 1; pk_r_list(r[0]);
            for (int i = 0; i < h->n; i++) if (i != me && live[i] && np < 10) { int in = a->st > 0; for (int q = 0; q < j && !in; q++) in = h->a[q].pl == i && h->a[q].k != 'f'; if (!in) continue; r[np] = (PkRange *)xm_alloc(sizeof(PkRange)); pkv_range(h, i, j, r[np]); np++; }
            uint64_t bm = pk_m52[pk_idx(h->c[me][0], h->c[me][1])]; const int nb = a->st ? a->st + 2 : 0; for (int k = 0; k < nb; k++) bm |= 1ull << h->board[k];
            int ok = np > 1; for (int i = 1; i < np; i++) if (!pk_r_filter(r[i], bm)) ok = 0;
            if (ok) {
                PkEq q; pk_equity(r, np, h->board, nb, 0, 4000, 2, (uint64_t)h->no + (uint64_t)j, &q); const double need = pk_pot_odds(a->pot, a->call), ev = pk_ev_call(a->pot, a->call, q.eq[0]) / bb, slack = a->st == 3 || a->allin ? 0.03 : a->st ? 0.08 : 0.10;
                char bd[24] = ""; for (int k = 0; k < nb; k++) snprintf(bd + strlen(bd), sizeof bd - strlen(bd), "%s", pk_cstr(h->board[k]));
                if (a->k == 'c' && q.eq[0] < need - slack) pkv_err(-ev, h->no, "%s %s %s%s%s: called %.3g bb into %.3g with about %.0f%% equity, %.0f%% needed", pkv_posn(bh), hc, sn[a->st], nb ? " " : "", bd, a->call / bb, a->pot / bb, 100 * q.eq[0], 100 * need);
                else if (a->k == 'f' && q.eq[0] > need + 0.12) pkv_err(ev * 0.7, h->no, "%s %s %s%s%s: folded to %.3g bb into %.3g with about %.0f%% equity, %.0f%% needed", pkv_posn(bh), hc, sn[a->st], nb ? " " : "", bd, a->call / bb, a->pot / bb, 100 * q.eq[0], 100 * need);
            }
            for (int i = 0; i < np; i++) xm_free(r[i]);
        }
        if (a->k == 'b' && a->pot > 0) { T->bets++; const double f = a->add / a->pot; if (f < 0.2) T->small++; else if (f > 1.6 && !a->allin) T->big++; }
        if (!a->st) seen = 1;
        if (a->k == 'f') return;
    }
    /* all-in antes do river com as cartas de todos mostradas: resultado contra o esperado */
    int last = 0; for (int j = 0; j < h->na; j++) { allin |= h->a[j].allin; last = h->a[j].st; }
    int c = 0, known = 1; PkRange *r[10]; double put[10], tot = 0, w = 0; for (int i = 0; i < h->n; i++) { tot += h->put[i]; w += h->won[i]; if (live[i]) { if (h->c[i][0] < 0) known = 0; else c++; } }
    if (!allin || last == 3 || !known || c != 2 || h->nb < 5) return;
    c = 1; for (int i = 0; i < h->n; i++) if (live[i]) { const int s = i == me ? 0 : c++; r[s] = (PkRange *)xm_alloc(sizeof(PkRange)); r[s]->w[pk_idx(h->c[i][0], h->c[i][1])] = 1; pk_r_list(r[s]); put[s] = h->put[i]; }
    PkEq q; pk_equity(r, 2, h->board, last ? last + 2 : 0, 0, 20000, 0, 1, &q); (void)put; (void)tot;
    T->nall++; T->real += (h->won[me] - h->put[me]) / bb; T->exp += (q.eq[0] * w - h->put[me]) / bb; xm_free(r[0]); xm_free(r[1]);
}
static double pkv_pc(int a, int b) { return b ? 100.0 * a / b : 0; }
static const char *const g_pkv_type[PK_NPROF] = {"few hands", "tight, folds a lot (nit)", "tight-aggressive", "loose-aggressive", "loose-passive (station)", "very loose-aggressive (maniac)", "balanced"};
static const char *const g_pkv_adv[PK_NPROF] = {"sample too small to conclude anything", "study: steal blinds more, give up when they raise", "study: play position, avoid marginal pots", "study: widen value calls, let them bluff", "study: value bet more and larger, bluff less", "study: call down with good pairs, trap strong hands", "no clear weakness in this sample"};
static int pkv_type(const PkVPl *p, double *o) { const PkCount c = {p->hands, p->vpip, p->pfr, p->tb, p->tbo, p->aggr, p->calls, p->folds}; return pk_profile(&c, o); }
static int pkv_plcmp(const void *a, const void *b) { const PkVPl *x = (const PkVPl *)a, *y = (const PkVPl *)b; return x->hero != y->hero ? y->hero - x->hero : y->hands - x->hands; }
static int pkv_ecmp(const void *a, const void *b) { const double x = ((const PkVErr *)a)->loss, y = ((const PkVErr *)b)->loss; return x < y ? 1 : x > y ? -1 : 0; }
static void pko_review(void) {
    pk_init(); const char *path = xa_need("file", "the hand history file of ONE finished session that you played"); if (xa("text") || xa("hand") || xa("board")) xm_fail("review reads a hand history file, not pasted hands or cards.");
    struct stat sb; if (stat(path, &sb)) xm_fail("cannot open %s. Pass the full path of the hand history file.", path); if (!S_ISREG(sb.st_mode)) xm_fail("%s is not a file. Review one session file at a time.", path); if (sb.st_size > 32 << 20) xm_fail("the file is larger than 32 MB. Review one session at a time.");
    FILE *f = fopen(path, "rb"); if (!f) xm_fail("cannot read %s.", path); char *t = (char *)xm_alloc((size_t)sb.st_size + 2); const size_t n = fread(t, 1, (size_t)sb.st_size, f); fclose(f); t[n] = 0; for (size_t i = 0; i < n; i++) if (!t[i]) t[i] = ' ';
    char *p = t; if (!strncmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    /* cabecalhos: "... Hand #123: Hold'em No Limit (...) - data" */
    char **hs = NULL; int nh = 0, cap = 0; long long newest = 0; int nodate = 0;
    for (char *l = p; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        const size_t L = strcspn(l, "\n"); char ln[400]; snprintf(ln, sizeof ln, "%.*s", (int)(L < 399 ? L : 399), l); const char *q = strstr(ln, "Hand #"); if (!q || q > ln + 40 || !strchr(q, ':')) continue;
        if (nh == cap) { cap = cap ? cap * 2 : 256; hs = (char **)xm_realloc(hs, sizeof *hs * (size_t)cap); } hs[nh++] = l; const long long d = pkv_date(ln); if (d > newest) newest = d; if (!d) nodate++;
    }
    if (!nh) xm_fail("no hands found. The file must be a text history whose hands start with a line like: Hand #123: Hold'em No Limit ($0.50/$1.00) - 2026/12/01 20:11:02 ET");
    if (nodate == nh) xm_fail("the hands have no date, so it is not possible to tell that the session is over. Export the history with dates.");
    const double age = (xm_wall() - (double)newest) / 3600;
    if (age < PKV_WAIT_H) xm_fail("the newest hand in this file is %s. Review is only for sessions that are over: the last hand must be at least %d hours old. Come back later.", age < 0 ? "dated in the future or in an unknown time zone" : "too recent", PKV_WAIT_H);
    PkVHand *h = (PkVHand *)xm_alloc(sizeof *h); char (*tk)[80] = NULL; int nk = 0, kc = 0, ses = 0, used = 0, skip[4] = {0}; long long pt = 0; char heron[48] = ""; PkVTot T; memset(&T, 0, sizeof T); g_pkv_pl = NULL; g_pkv_n = g_pkv_cap = 0; g_pkv_ne = 0; g_pkv_e = (PkVErr *)xm_alloc(sizeof(PkVErr) * 200); pkv_pf(0, 0);
    double cum = 0, low = 0, peak = 0; int posn[10] = {0}; double posnet[10] = {0};
    for (int i = 0; i < nh; i++) {
        char *e = i + 1 < nh ? hs[i + 1] : t + n; char table[64]; const int bad = pkv_parse(hs[i], e, h, table, sizeof table); if (bad) { skip[bad]++; continue; }
        if (!heron[0]) snprintf(heron, sizeof heron, "%s", h->nm[h->hero]); else if (strcmp(heron, h->nm[h->hero])) xm_fail("the file has hands of more than one owner. Review only your own history.");
        if (pt && llabs(h->t - pt) > PKV_GAP_S) ses++;
        pt = h->t; char key[80]; snprintf(key, sizeof key, "%d|%s", ses, table); int k = 0; while (k < nk && strcmp(tk[k], key)) k++;
        if (k == nk) { if (nk == kc) { kc = kc ? kc * 2 : 16; tk = (char (*)[80])xm_realloc(tk, sizeof *tk * (size_t)kc); } memcpy(tk[nk++], key, sizeof key); }
        h->key = k; used++; xm_stage("reviewing the hands", "Pass a larger time_ms or split the file by session."); pkv_stats(h); pkv_hero(h, &T);
        const double net = (h->won[h->hero] - h->put[h->hero]) / h->bb; cum += net; if (cum > peak) peak = cum; if (peak - cum > low) low = peak - cum; const int b = h->behind[h->hero] < 0 ? 0 : h->behind[h->hero]; posn[b > 6 ? 6 : b]++; posnet[b > 6 ? 6 : b] += net;
    }
    if (!used) xm_fail("no usable hand: %d observed without your cards, %d incomplete, %d in another game or format. Only complete No Limit Hold'em hands that you played are reviewed.", skip[1], skip[2], skip[3]);
    qsort(g_pkv_pl, (size_t)g_pkv_n, sizeof *g_pkv_pl, pkv_plcmp); const PkVPl *m = &g_pkv_pl[0]; double o[4]; const double mean = m->net / m->hands, sd = sqrt(m->net2 / m->hands - mean * mean > 0 ? m->net2 / m->hands - mean * mean : 0);
    xm_p("%d hands of yours, %d table%s, %d session%s", used, nk, nk > 1 ? "s" : "", ses + 1, ses ? "s" : ""); if (skip[1] + skip[2] + skip[3]) xm_p(" (left out: %d observed, %d incomplete, %d other game or format)", skip[1], skip[2], skip[3]);
    xm_p("\n\nyour result: %+.1f bb, %+.1f bb/100 (95%% interval %+.0f to %+.0f: %s), largest drop %.1f bb\n", m->net, 100 * mean, 100 * (mean - 1.96 * sd / sqrt(m->hands)), 100 * (mean + 1.96 * sd / sqrt(m->hands)), m->hands < 5000 ? "luck dominates a sample this size" : "a usable sample", low);
    if (T.nall) xm_p("all-ins with cards shown: %d, won %+.1f bb, expected %+.1f bb (luck %+.1f)\n", T.nall, T.real, T.exp, T.real - T.exp);
    pkv_type(m, o); const double tot = m->aggr + m->calls + m->folds;
    xm_p("\nyour tendencies      you    usual at 6 players\nVPIP              %5.1f%%    22-28%%\nraise first round %5.1f%%    17-23%%\n3-bet             %5.1f%%    6-10%%   (%d chances)\nfold to 3-bet     %5.1f%%    45-60%%  (%d)\ncontinuation bet  %5.1f%%    50-70%%  (%d)\nfold to c-bet     %5.1f%%    40-55%%  (%d)\naggression        %5.1f%%    30-45%%\nwent to showdown  %5.1f%%    24-30%%\nwon at showdown   %5.1f%%    49-55%%\n",
         pkv_pc(m->vpip, m->hands), pkv_pc(m->pfr, m->hands), pkv_pc(m->tb, m->tbo), m->tbo, pkv_pc(m->f3, m->f3o), m->f3o, pkv_pc(m->cb, m->cbo), m->cbo, pkv_pc(m->fcb, m->fcbo), m->fcbo, tot > 0 ? 100 * m->aggr / tot : 0, pkv_pc(m->sd, m->saw), pkv_pc(m->wsd, m->sd));
    xm_ps("by position:"); for (int i = 6; i >= 0; i--) if (posn[i]) xm_p("  %s %+.1f bb (%d)", i == 6 ? "early" : pkv_posn(i), posnet[i], posn[i]); xm_ps("\n");
    qsort(g_pkv_e, (size_t)g_pkv_ne, sizeof *g_pkv_e, pkv_ecmp); int lim = (int)xa_int("limit", 12); if (lim > 100) lim = 100;
    xm_p("\ndecisions to study (%d found, largest estimated cost first):\n", g_pkv_ne); if (!g_pkv_ne) xm_ps("  none by these checks\n");
    for (int i = 0; i < g_pkv_ne && i < lim; i++) xm_p("  #%ld  -%.2f bb  %s\n", g_pkv_e[i].no, g_pkv_e[i].loss, g_pkv_e[i].txt);
    xm_ps("\nhabits to work on:\n"); int k = 0; const double vp = pkv_pc(m->vpip, m->hands), pf = pkv_pc(m->pfr, m->hands);
#define TIP(c, ...) do { if (c) { k++; xm_p("  - " __VA_ARGS__); xm_ps("\n"); } } while (0)
    TIP(T.limps > 1, "limped first in %d times: raise or fold instead", T.limps); TIP(T.loose > 1, "opened too wide for the position %d times", T.loose); TIP(T.tight > 1, "folded hands that are usually opened %d times", T.tight);
    if (m->hands >= 50) { TIP(vp > 32, "you play %.0f%% of hands: cut the weakest calls", vp); TIP(vp < 16, "you play only %.0f%% of hands: open more on the button and cutoff", vp); TIP(vp > 15 && pf < vp * 0.55, "you call far more than you raise before the flop (%.0f%% against %.0f%%)", vp - pf, pf); }
    TIP(m->f3o >= 10 && pkv_pc(m->f3, m->f3o) > 70, "you fold %.0f%% of the time to a 3-bet", pkv_pc(m->f3, m->f3o)); TIP(m->saw >= 40 && pkv_pc(m->sd, m->saw) > 35, "you reach showdown too often: fold more rivers"); TIP(m->fcbo >= 10 && pkv_pc(m->fcb, m->fcbo) > 65, "you give up too often against a continuation bet");
    TIP(T.bets >= 5 && T.small * 4 > T.bets, "%d of %d bets were under 20%% of the pot", T.small, T.bets); TIP(T.big > 1, "%d bets were over 160%% of the pot without being all-in", T.big); if (!k) xm_ps("  nothing stands out in this sample\n");
#undef TIP
    int ln[512] = {0}, sh = 0; xm_ps("\nopponents in this history (labels are valid only for that table and session; names are not shown or stored):\n");
    for (int i = 1; i < g_pkv_n; i++) { const PkVPl *q = &g_pkv_pl[i]; const int no = q->key < 512 ? ++ln[q->key] : i; if (sh >= 12 || (sh >= 3 && q->hands < 15)) continue; sh++; const int ty = pkv_type(q, o); xm_p("  T%d-P%d  %d hands  VPIP %.0f%%  raise %.0f%%  3-bet %.0f%%  aggression %.0f%%: %s; %s\n", q->key + 1, no, q->hands, 100 * o[0], 100 * o[1], 100 * o[2], 100 * o[3], g_pkv_type[ty], g_pkv_adv[ty]); }
    xm_ps("Percentages of opponents are pulled toward typical values when hands are few. Practise against the same type with op train (bots: nit, tag, lag, station, maniac, balanced).\nCosts are estimates against assumed ranges, a guide to what to study, not a solution.\n");
}
