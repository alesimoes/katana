/* ---------- games/poker_range.c: texto das cartas e das maos, intervalos (docs/poker.md) ----------
 * Intervalo: 22+, QQ-88, ATs+, KQo, A5s-A2s, T9s-65s, AK, AhKh, 20%, random, com peso opcional (AKo:0.5). Usa src/math/core.c. */
static const char *const g_pk_cat[9] = {"high card", "pair", "two pair", "three of a kind", "straight", "flush", "full house", "four of a kind", "straight flush"};
static const char g_pk_r[] = "23456789TJQKA", g_pk_s[] = "cdhs";
static const char *const g_pk_rn[13] = {"two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "jack", "queen", "king", "ace"};
static const char *const g_pk_rp[13] = {"twos", "threes", "fours", "fives", "sixes", "sevens", "eights", "nines", "tens", "jacks", "queens", "kings", "aces"};
static const uint16_t pk_pre[14365] = {
#include "poker_pre.inc"
};
typedef struct { float w[PK_NC]; int n; uint16_t id[PK_NC]; char name[80]; } PkRange;      /* id: combinacoes com peso */
/* equidade exata antes do flop da classe i contra a classe j */
static double pk_pre_eq(int i, int j) {
    const int a = i < j ? i : j, b = i < j ? j : i;
    const double e = pk_pre[a * 169 - a * (a - 1) / 2 + (b - a)] / 65535.0;
    return i <= j ? e : 1 - e;
}
/* confrontos possiveis (sem carta repetida) entre as classes */
static uint8_t pk_ways[169][169]; static int pk_ways_ok;
static void pk_ways_init(void) {
    if (pk_ways_ok) return;
    for (int i = 0; i < PK_NC; i++) for (int j = 0; j < PK_NC; j++) if (!(pk_m52[i] & pk_m52[j])) pk_ways[pk_cls[i]][pk_cls[j]]++;
    pk_ways_ok = 1;
}
static const char *pk_cstr(int c) { static char b[16][3]; static int k; char *o = b[k = (k + 1) & 15]; o[0] = g_pk_r[c >> 2]; o[1] = g_pk_s[c & 3]; o[2] = 0; return o; }
static int pk_rank_of(char ch) { ch = (char)toupper((unsigned char)ch); const char *p = ch ? strchr(g_pk_r, ch) : NULL; return p ? (int)(p - g_pk_r) : -1; }
static int pk_suit_of(char ch) { ch = (char)tolower((unsigned char)ch); const char *p = ch ? strchr(g_pk_s, ch) : NULL; return p ? (int)(p - g_pk_s) : -1; }
/* le cartas ("Ah Kd", "AhKd", "10h, 2c"); devolve quantas ou -1 com *bad no ponto do erro */
static int pk_read_cards(const char *t, int *out, int max, const char **bad) {
    int n = 0;
    while (*t) {
        if (isspace((unsigned char)*t) || strchr(",[]|/", *t)) { t++; continue; }
        int r, l = 1;
        if (t[0] == '1' && t[1] == '0') { r = 8; l = 2; } else r = pk_rank_of(*t);
        const int s = r >= 0 ? pk_suit_of(t[l]) : -1;
        if (r < 0 || s < 0 || n >= max) { if (bad) *bad = t; return -1; }
        out[n++] = r * 4 + s; t += l + 1;
    }
    return n;
}
static const char *pk_clsname(int cls) {
    static char b[8][4]; static int k; char *o = b[k = (k + 1) & 7];
    const int x = cls / 13, y = cls % 13;
    o[0] = g_pk_r[x > y ? x : y]; o[1] = g_pk_r[x > y ? y : x]; o[2] = x == y ? 0 : x > y ? 's' : 'o'; o[3] = 0;
    return o;
}
static int pk_hib(unsigned m) { return m ? 31 - __builtin_clz(m) : 0; }
static void pk_describe(uint32_t v, char *o, size_t cap) {
    const unsigned a = v >> 13 & 8191, b = v & 8191;
    switch (v >> 26) {
    case PK_SF: if (b == 12) snprintf(o, cap, "royal flush"); else snprintf(o, cap, "straight flush, %s high", g_pk_rn[b]); break;
    case PK_QUADS: snprintf(o, cap, "four of a kind, %s", g_pk_rp[pk_hib(a)]); break;
    case PK_FULL: snprintf(o, cap, "full house, %s full of %s", g_pk_rp[pk_hib(a)], g_pk_rp[pk_hib(b)]); break;
    case PK_FLUSH: snprintf(o, cap, "flush, %s high", g_pk_rn[pk_hib(b)]); break;
    case PK_STRAIGHT: snprintf(o, cap, "straight, %s high", g_pk_rn[b]); break;
    case PK_TRIPS: snprintf(o, cap, "three of a kind, %s", g_pk_rp[pk_hib(a)]); break;
    case PK_TWOPAIR: { const int h = pk_hib(a); snprintf(o, cap, "two pair, %s and %s", g_pk_rp[h], g_pk_rp[pk_hib(a ^ 1u << h)]); break; }
    case PK_PAIR: snprintf(o, cap, "pair of %s, %s kicker", g_pk_rp[pk_hib(a)], g_pk_rn[pk_hib(b)]); break;
    default: snprintf(o, cap, "%s high", g_pk_rn[pk_hib(b)]);
    }
}

/* ---- leitura dos intervalos ---- */
static void pk_r_cls(PkRange *r, int cls, float w) { for (int i = 0; i < PK_NC; i++) if (pk_cls[i] == cls) r->w[i] = w; }
static void pk_r_list(PkRange *r) { r->n = 0; for (int i = 0; i < PK_NC; i++) if (r->w[i] > 0) r->id[r->n++] = (uint16_t)i; }
/* uma mao da grade: valores hi >= lo e tipo ('s', 'o', 0 = os dois; par ignora) */
static void pk_r_hand(PkRange *r, int hi, int lo, char k, float w) {
    if (hi == lo) { pk_r_cls(r, hi * 13 + hi, w); return; }
    if (k != 'o') pk_r_cls(r, hi * 13 + lo, w);
    if (k != 's') pk_r_cls(r, lo * 13 + hi, w);
}
static int pk_hand2(const char **pp, int *hi, int *lo, char *k) {
    const char *p = *pp; int a = pk_rank_of(p[0]); if (p[0] == '1' && p[1] == '0') { a = 8; p++; }
    if (a < 0) return 0;
    p++; int b = pk_rank_of(p[0]); if (p[0] == '1' && p[1] == '0') { b = 8; p++; }
    if (b < 0) return 0;
    p++; *k = 0; if (a != b && (tolower((unsigned char)*p) == 's' || tolower((unsigned char)*p) == 'o')) { *k = (char)tolower((unsigned char)*p); p++; }
    *hi = a > b ? a : b; *lo = a > b ? b : a; *pp = p; return 1;
}
static void pk_range_parse(PkRange *r, const char *txt) {
    pk_init(); memset(r->w, 0, sizeof r->w); snprintf(r->name, sizeof r->name, "%.76s", txt);
    const char *p = txt; int any = 0;
    while (*p) {
        if (isspace((unsigned char)*p) || *p == ',' || *p == ';') { p++; continue; }
        char tok[40]; size_t l = 0; while (p[l] && !isspace((unsigned char)p[l]) && p[l] != ',' && p[l] != ';') l++;
        if (l >= sizeof tok) xm_fail("range item \"%.30s...\" is too long. Separate items with commas, like \"22+, ATs+, KQo\".", p);
        memcpy(tok, p, l); tok[l] = 0; p += l;
        if (!strcasecmp(tok, "top")) continue;
        float w = 1; char *c = strchr(tok, ':'); if (c) { w = (float)atof(c + 1); *c = 0; if (w < 0 || w > 1) xm_fail("the weight in \"%s:%s\" must be between 0 and 1.", tok, c + 1); }
        any = 1;
        if (!strcasecmp(tok, "random") || !strcasecmp(tok, "any") || !strcasecmp(tok, "any2") || !strcasecmp(tok, "all")) { for (int i = 0; i < PK_NC; i++) r->w[i] = w; continue; }
        size_t tl = strlen(tok);
        if (tl && tok[tl - 1] == '%') {
            const double v = atof(tok); if (!isdigit((unsigned char)tok[0]) || v <= 0 || v > 100) xm_fail("\"%s\" is not a percentage of hands. Use 1%% to 100%%, like \"15%%\".", tok);
            float *t = (float *)xm_alloc(sizeof(float) * PK_NC); pk_top_range(v / 100, t);
            for (int i = 0; i < PK_NC; i++) if (t[i] * w > r->w[i]) r->w[i] = t[i] * w;
            xm_free(t); continue;
        }
        int cs[2];
        if (tl >= 4 && pk_read_cards(tok, cs, 2, NULL) == 2) { if (cs[0] == cs[1]) xm_fail("the hand \"%s\" repeats a card.", tok); r->w[pk_idx(cs[0], cs[1])] = w; continue; }
        const char *q = tok; int hi, lo, h2, l2; char k, k2;
        if (!pk_hand2(&q, &hi, &lo, &k)) goto bad;
        if (!*q) { pk_r_hand(r, hi, lo, k, w); continue; }
        if (*q == '+' && !q[1]) {
            if (hi == lo) for (int x = hi; x < 13; x++) pk_r_hand(r, x, x, 0, w); else for (int x = lo; x < hi; x++) pk_r_hand(r, hi, x, k, w);
            continue;
        }
        if (*q == '-') {
            q++; if (!pk_hand2(&q, &h2, &l2, &k2) || *q) goto bad;
            if (hi == lo && h2 == l2) { for (int x = hi < h2 ? hi : h2; x <= (hi > h2 ? hi : h2); x++) pk_r_hand(r, x, x, 0, w); continue; }
            if (k != k2) goto bad;
            if (hi == h2) { for (int x = lo < l2 ? lo : l2; x <= (lo > l2 ? lo : l2); x++) pk_r_hand(r, hi, x, k, w); continue; }
            if (hi - lo == h2 - l2) { for (int x = hi < h2 ? hi : h2; x <= (hi > h2 ? hi : h2); x++) pk_r_hand(r, x, x - (hi - lo), k, w); continue; }
        }
    bad:
        xm_fail("cannot read \"%s\" in the range \"%.60s\". Use items like 22+, QQ-88, ATs+, KQo, A5s-A2s, AhKh, 20%% or random.", tok, txt);
    }
    pk_r_list(r);
    if (!any || !r->n) xm_fail("the range \"%.60s\" is empty. Use items like 22+, ATs+, KQo, AhKh, 20%% or random.", txt);
}
static double pk_range_combos(const PkRange *r) { double s = 0; for (int i = 0; i < r->n; i++) s += r->w[r->id[i]]; return s; }
static int pk_r_filter(PkRange *r, uint64_t dead) { for (int i = 0; i < PK_NC; i++) if (pk_m52[i] & dead) r->w[i] = 0; pk_r_list(r); return r->n; }

/* escreve pesos por classe na notacao curta; entram as classes com peso >= min */
static void pk_print_classes(const double *cw, double min) {
    int first = 1;
#define SEP() xm_ps(first ? "" : ", "), first = 0
    for (int x = 12; x >= 0; x--) if (cw[x * 14] >= min) {      /* pares */
        int y = x; while (y > 0 && cw[(y - 1) * 14] >= min) y--;
        SEP(); if (x == 12 && y < 12) xm_p("%s+", pk_clsname(y * 14)); else if (x == y) xm_ps(pk_clsname(x * 14)); else xm_p("%s-%s", pk_clsname(x * 14), pk_clsname(y * 14));
        x = y;
    }
    for (int off = 0; off < 2; off++) for (int h = 12; h > 0; h--) for (int l = h - 1; l >= 0; l--) {
#define CC(L) (off ? (L) * 13 + h : h * 13 + (L))
        if (cw[CC(l)] < min) continue;
        int y = l; while (y > 0 && cw[CC(y - 1)] >= min) y--;
        SEP(); if (l == y) xm_ps(pk_clsname(CC(l))); else if (l == h - 1) xm_p("%s+", pk_clsname(CC(y))); else xm_p("%s-%s", pk_clsname(CC(l)), pk_clsname(CC(y)));
        l = y;
#undef CC
    }
#undef SEP
    if (first) xm_ps("(none)");
}

/* ---- argumentos ---- */
static uint64_t pk_mask(const int *c, int n, uint64_t used, const char *what) {
    for (int i = 0; i < n; i++) { if (used >> c[i] & 1) xm_fail("the card %s appears twice (%s). Each card may be used once.", pk_cstr(c[i]), what); used |= 1ull << c[i]; }
    return used;
}
/* cartas de um argumento em texto ou lista de textos */
static int pk_arg_cards(const char *key, int *out, int max) {
    XJ *v = xa(key); if (!v) return 0;
    char buf[400] = ""; size_t o = 0;
    if (v->t == XJ_ARR) { for (int i = 0; i < v->n; i++) { const char *t = xj_text(v->v[i]); if (t) o += (size_t)snprintf(buf + o, sizeof buf - o, "%s ", t); if (o + 40 > sizeof buf) break; } }
    else if (xj_text(v)) snprintf(buf, sizeof buf, "%s", xj_text(v));
    const char *bad = NULL; const int n = pk_read_cards(buf, out, max, &bad);
    if (n < 0) xm_fail("cannot read %s at \"%.12s\" (at most %d cards). Write cards as rank and suit, like \"Ah Kd 7c\".", key, bad ? bad : "", max);
    return n;
}
static int pk_arg_board(int *b) { const int n = pk_arg_cards("board", b, 5); if (n == 1 || n == 2) xm_fail("the board has %d cards; it must have 0, 3, 4 or 5.", n); return n; }
static int pk_arg_hand(int *h) { const int n = pk_arg_cards("hand", h, 2); if (n != 2) xm_fail("pass hand with two cards, like \"Ah Kd\"."); return n; }
/* texto de um intervalo: texto ou lista */
static const char *pk_rtext(const XJ *v) {
    if (!v) return NULL;
    if (v->t != XJ_ARR) return xj_text(v);
    XmS s = {0}; for (int i = 0; i < v->n; i++) if (xj_text(v->v[i])) xs_printf(&s, "%s%s", i ? ", " : "", xj_text(v->v[i]));
    return xs_str(&s);
}
static PkRange *pk_range_new(const char *t) { PkRange *r = (PkRange *)xm_alloc(sizeof *r); pk_range_parse(r, t); return r; }
