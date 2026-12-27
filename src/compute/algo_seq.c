/* ---------- compute/algo_seq.c: ordenacao, busca, contagem, programacao dinamica e texto ---------- */
#define AL_DPMAX 30000000LL      /* celulas de tabela: acima disso o pedido e recusado */

/* ---- ordenacao estavel (intercalacao) de indices ---- */
typedef struct { const AlItem *keys; int nk; const int *desc; } AlSort;      /* keys[i*nk + k] */
static int al_sortcmp(const AlSort *s, int a, int b) {
    for (int k = 0; k < s->nk; k++) {
        const int c = al_cmp(&s->keys[(size_t)a * s->nk + k], &s->keys[(size_t)b * s->nk + k]);
        if (c) return s->desc[k] ? -c : c;
    }
    return 0;
}
static void al_msort(const AlSort *s, int *ix, int *tmp, int n) {
    if (n < 2) return;
    const int m = n / 2;
    al_msort(s, ix, tmp, m); al_msort(s, ix + m, tmp, n - m);
    if (al_sortcmp(s, ix[m - 1], ix[m]) <= 0) return;
    memcpy(tmp, ix, (size_t)m * sizeof *ix);
    int i = 0, j = m, o = 0;
    while (i < m && j < n) ix[o++] = al_sortcmp(s, ix[j], tmp[i]) < 0 ? ix[j++] : tmp[i++];
    while (i < m) ix[o++] = tmp[i++];
}
static int al_op_sort(Al *al, AlSpan in) {
    AlSpan rec, by, el; const char *p = NULL;
    const int gdesc = al_flag(in, "desc");
    if (al_get(in, "records", &rec)) {
        if (*rec.a != '[') return al_fail(al, "input.records must be an array of objects");
        if (!al_need(al, in, "by", &by)) return 0;
        char *names[8]; int desc[8], nk = 0;
        const int one = *by.a != '[';
        const char *q = NULL;
        while (nk < 8) {
            if (one) { el = by; if (nk) break; } else if (!al_next(by, &q, &el)) break;
            AlItem it; if (!al_item(al, el, &it)) return 0;
            desc[nk] = gdesc; names[nk] = it.s;
            if (names[nk][0] == '-') { desc[nk] = !gdesc; names[nk]++; }
            nk++;
        }
        const int n = al_count(al, rec); if (n < 0) return 0;
        if (!nk) return al_fail(al, "input.by is empty");
        AlItem *keys = al_alloc(al, (size_t)n * nk, sizeof *keys); AlSpan *row = al_alloc(al, (size_t)n, sizeof *row);
        for (int i = 0; al_next(rec, &p, &el); i++) {
            row[i] = el;
            for (int k = 0; k < nk; k++) {
                AlSpan v;
                if (!al_get(el, names[k], &v)) return al_fail(al, "record %d has no field '%s'", i, names[k]);
                if (!al_item(al, v, &keys[(size_t)i * nk + k])) return 0;
            }
        }
        AlSort s = {keys, nk, desc};
        int *ix = al_alloc(al, (size_t)n, sizeof *ix), *tmp = al_alloc(al, (size_t)n, sizeof *tmp);
        for (int i = 0; i < n; i++) ix[i] = i;
        al_msort(&s, ix, tmp, n);
        long from; const long to = al_page(al, n, &from);
        al_p(al, "sorted %d records (stable):", n);
        for (long i = from; i < to; i++) al_p(al, "\n%.*s", (int)(row[ix[i]].z - row[ix[i]].a), row[ix[i]].a);
        al_more(al, from, to, n);
        return 1;
    }
    AlItem *v; int n;
    if (!al_items(al, in, "values", &v, &n)) return 0;
    const int desc[1] = {gdesc}; AlSort s = {v, 1, desc};
    int *ix = al_alloc(al, (size_t)n, sizeof *ix), *tmp = al_alloc(al, (size_t)n, sizeof *tmp);
    for (int i = 0; i < n; i++) ix[i] = i;
    al_msort(&s, ix, tmp, n);
    if (al_flag(in, "unique")) { int m = 0; for (int i = 0; i < n; i++) if (!m || al_cmp(&v[ix[i]], &v[ix[m - 1]])) ix[m++] = ix[i]; n = m; }
    long from; const long to = al_page(al, n, &from);
    al_p(al, "sorted (%d items): [", n);
    for (long i = from; i < to; i++) { if (i > from) al_p(al, ", "); al_item_out(al, &v[ix[i]]); }
    al_p(al, "]"); al_more(al, from, to, n);
    return 1;
}
static int al_op_search(Al *al, AlSpan in) {
    AlItem *v, t; int n; AlSpan tv;
    if (!al_items(al, in, "values", &v, &n) || !al_need(al, in, "target", &tv) || !al_item(al, tv, &t)) return 0;
    int sorted = 1;
    for (int i = 1; i < n; i++) if (al_cmp(&v[i - 1], &v[i]) > 0) { sorted = 0; break; }
    long count = 0, first = -1, last = -1;
    for (int i = 0; i < n; i++) if (!al_cmp(&v[i], &t)) { if (first < 0) first = i; last = i; count++; }
    al_p(al, "found: %s\ncount: %ld\nfirst index: %ld\nlast index: %ld\nsorted input: %s", count ? "yes" : "no", count, first, last, sorted ? "yes" : "no");
    if (sorted) {
        int lo = 0, hi = n; while (lo < hi) { const int m = (lo + hi) / 2; if (al_cmp(&v[m], &t) < 0) lo = m + 1; else hi = m; }
        int lo2 = lo; hi = n; while (lo2 < hi) { const int m = (lo2 + hi) / 2; if (al_cmp(&v[m], &t) <= 0) lo2 = m + 1; else hi = m; }
        al_p(al, "\nlower bound (first >= target): %d\nupper bound (first > target): %d", lo, lo2);
    }
    al_p(al, "\n(indexes are 0-based; -1 = absent)");
    return 1;
}
static int al_op_kth(Al *al, AlSpan in) {
    AlItem *v; int n; long long k;
    if (!al_items(al, in, "values", &v, &n) || !al_int(al, in, "k", &k)) return 0;
    if (k < 1 || k > n) return al_fail(al, "k must be between 1 and %d", n);
    qsort(v, (size_t)n, sizeof *v, al_qcmp);
    const int largest = al_flag(in, "largest");
    al_p(al, "%lld-th %s value: ", k, largest ? "largest" : "smallest");
    al_item_out(al, &v[largest ? n - k : k - 1]);
    al_p(al, "\n%s %lld: [", largest ? "largest" : "smallest", k);
    long from; const long to = al_page(al, (long)k, &from);
    for (long i = from; i < to; i++) { if (i > from) al_p(al, ", "); al_item_out(al, &v[largest ? n - 1 - i : i]); }
    al_p(al, "]"); al_more(al, from, to, (long)k);
    return 1;
}
/* grupos de valores iguais, do mais frequente ao menos (empate: ordem do valor) */
typedef struct { const AlItem *it; long n; } AlFreq;
static int al_freqcmp(const void *a, const void *b) { const AlFreq *x = a, *y = b; return x->n != y->n ? (x->n > y->n ? -1 : 1) : al_cmp(x->it, y->it); }
static void al_freq_out(Al *al, AlItem *v, int n) {
    qsort(v, (size_t)n, sizeof *v, al_qcmp);
    AlFreq *f = al_alloc(al, (size_t)n, sizeof *f); long m = 0;
    for (int i = 0; i < n; i++) { if (!m || al_cmp(f[m - 1].it, &v[i])) { f[m].it = &v[i]; f[m].n = 0; m++; } f[m - 1].n++; }
    qsort(f, (size_t)m, sizeof *f, al_freqcmp);
    long from; const long to = al_page(al, m, &from);
    al_p(al, "%d items, %ld distinct (most frequent first):", n, m);
    for (long i = from; i < to; i++) { al_p(al, "\n"); al_item_out(al, f[i].it); al_p(al, ": %ld", f[i].n); }
    al_more(al, from, to, m);
}
static int al_op_count(Al *al, AlSpan in) {
    AlItem *v; int n;
    if (!al_items(al, in, "values", &v, &n)) return 0;
    al_freq_out(al, v, n);
    return 1;
}

/* ---- programacao dinamica ---- */
static int al_op_knapsack(Al *al, AlSpan in) {
    AlSpan arr, el; const char *p = NULL; AlNum capn;
    AlSpan cv;
    if (!al_need_array(al, in, "items", &arr) || !al_need(al, in, "capacity", &cv) || !al_tonum(al, cv, &capn, "capacity")) return 0;
    const int n = al_count(al, arr); if (n < 0) return 0;
    if (capn < 0 || capn % AL_SCALE) return al_fail(al, "capacity must be a non-negative integer (scale weights and capacity to integers)");
    const long long C = (long long)(capn / AL_SCALE);
    if (C > AL_DPMAX || (long long)(n + 1) * (C + 1) > AL_DPMAX) return al_fail(al, "items x capacity is over %lld: divide weights and capacity by a common factor", AL_DPMAX);
    long long *w = al_alloc(al, (size_t)n, sizeof *w); AlNum *val = al_alloc(al, (size_t)n, sizeof *val); char **nm = al_alloc(al, (size_t)n, sizeof *nm);
    for (int i = 0; al_next(arr, &p, &el); i++) {
        AlSpan wv, vv, ns;
        if (*el.a == '[') {
            const char *q = NULL;
            if (!al_next(el, &q, &wv) || !al_next(el, &q, &vv)) return al_fail(al, "item %d must be [weight, value]", i);
        } else if (!al_get(el, "weight", &wv) || !al_get(el, "value", &vv)) return al_fail(al, "item %d needs weight and value", i);
        AlNum x;
        if (!al_tonum(al, wv, &x, "weight") || !al_tonum(al, vv, &val[i], "value")) return 0;
        if (x < 0 || x % AL_SCALE) return al_fail(al, "weight of item %d must be a non-negative integer", i);
        w[i] = (long long)(x / AL_SCALE);
        if (*el.a == '{' && al_get(el, "name", &ns)) { AlItem it; if (!al_item(al, ns, &it)) return 0; nm[i] = it.s; }
    }
    const int unb = al_flag(in, "unbounded");
    if (unb) for (int i = 0; i < n; i++) if (!w[i] && val[i] > 0) return al_fail(al, "unbounded knapsack with a zero-weight item of positive value has no maximum");
    AlNum *dp = al_alloc(al, (size_t)C + 1, sizeof *dp);
    unsigned char *take = al_alloc(al, (size_t)n * ((size_t)C + 1), 1);
    for (int i = 0; i < n; i++) {
        if (unb) { for (long long c = w[i]; c <= C; c++) if (w[i] && dp[c - w[i]] + val[i] > dp[c]) { dp[c] = dp[c - w[i]] + val[i]; take[(size_t)i * (C + 1) + c] = 1; } }
        else for (long long c = C; c >= w[i]; c--) if (dp[c - w[i]] + val[i] > dp[c]) { dp[c] = dp[c - w[i]] + val[i]; take[(size_t)i * (C + 1) + c] = 1; }
    }
    long *q = al_alloc(al, (size_t)n, sizeof *q); long long c = C, tw = 0;
    for (int i = n - 1; i >= 0; i--)
        while (take[(size_t)i * (C + 1) + c]) { q[i]++; c -= w[i]; tw += w[i]; if (!unb) break; }
    al_p(al, "best value: "); al_num(al, dp[C]);
    al_p(al, "\ntotal weight: %lld of %lld\nchosen (index%s):", tw, C, unb ? " x quantity" : "");
    int any = 0;
    for (int i = 0; i < n; i++) if (q[i]) {
        al_p(al, "%s %d", any++ ? "," : "", i);
        if (nm[i]) al_p(al, " (%s)", nm[i]);
        if (unb) al_p(al, " x %ld", q[i]);
    }
    if (!any) al_p(al, " none");
    return 1;
}
static int al_op_coin_change(Al *al, AlSpan in) {
    AlNum *c; int n; long long amount;
    if (!al_nums(al, in, "coins", &c, &n) || !al_int(al, in, "amount", &amount)) return 0;
    if (amount < 0 || amount > AL_DPMAX || (long long)n * (amount + 1) > 4 * AL_DPMAX) return al_fail(al, "amount too large for a table (use integer units, e.g. cents)");
    qsort(c, (size_t)n, sizeof *c, al_numcmp);
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (c[i] <= 0 || c[i] % AL_SCALE) return al_fail(al, "coins must be positive integers");
        if (!m || c[m - 1] != c[i]) c[m++] = c[i];
    }
    const long A = (long)amount;
    int *best = al_alloc(al, (size_t)A + 1, sizeof *best), *from = al_alloc(al, (size_t)A + 1, sizeof *from);
    unsigned long long *ways = al_alloc(al, (size_t)A + 1, sizeof *ways); unsigned char *over = al_alloc(al, (size_t)A + 1, 1);
    for (long a = 1; a <= A; a++) best[a] = 0x7fffffff;
    ways[0] = 1;
    for (int i = 0; i < m; i++) {
        const long long k = (long long)(c[i] / AL_SCALE);
        for (long a = (long)(k > A ? A + 1 : k); a <= A; a++) {
            if (best[a - k] != 0x7fffffff && best[a - k] + 1 < best[a]) { best[a] = best[a - k] + 1; from[a] = i; }
            if (__builtin_add_overflow(ways[a], ways[a - k], &ways[a]) || over[a - k]) over[a] = 1;
        }
    }
    if (best[A] == 0x7fffffff) { al_p(al, "no combination of these coins makes %ld\nways: 0", A); return 1; }
    long *q = al_alloc(al, (size_t)m, sizeof *q);
    for (long a = A; a > 0; a -= (long)(c[from[a]] / AL_SCALE)) q[from[a]]++;
    al_p(al, "minimum number of coins: %d\nuse:", best[A]);
    for (int i = m - 1; i >= 0; i--) if (q[i]) al_p(al, " %ld x %lld;", q[i], (long long)(c[i] / AL_SCALE));
    if (over[A]) al_p(al, "\nways (order ignored): more than 2^64");
    else al_p(al, "\nways (order ignored): %llu", ways[A]);
    return 1;
}
static int al_op_lis(Al *al, AlSpan in) {
    AlItem *v; int n;
    if (!al_items(al, in, "values", &v, &n)) return 0;
    const int strict = !al_flag(in, "allow_equal");
    int *tail = al_alloc(al, (size_t)n, sizeof *tail), *prev = al_alloc(al, (size_t)n, sizeof *prev), len = 0;
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = len;
        while (lo < hi) { const int m = (lo + hi) / 2, c = al_cmp(&v[tail[m]], &v[i]); if (c < 0 || (!strict && !c)) lo = m + 1; else hi = m; }
        prev[i] = lo ? tail[lo - 1] : -1; tail[lo] = i; if (lo == len) len++;
    }
    int *seq = al_alloc(al, (size_t)len, sizeof *seq);
    for (int i = len ? tail[len - 1] : -1, k = len - 1; k >= 0; k--, i = prev[i]) seq[k] = i;
    al_p(al, "longest %s subsequence: length %d\nvalues: [", strict ? "strictly increasing" : "non-decreasing", len);
    long from; const long to = al_page(al, len, &from);
    for (long k = from; k < to; k++) { if (k > from) al_p(al, ", "); al_item_out(al, &v[seq[k]]); }
    al_p(al, "]\nindexes: [");
    for (long k = from; k < to; k++) al_p(al, "%s%d", k > from ? ", " : "", seq[k]);
    al_p(al, "]"); al_more(al, from, to, len);
    return 1;
}
typedef struct { AlNum s, e, w; int ix; } AlJob;
static int al_jobcmp(const void *a, const void *b) {
    const AlJob *x = a, *y = b;
    if (x->e != y->e) return x->e < y->e ? -1 : 1;
    if (x->s != y->s) return x->s < y->s ? -1 : 1;
    return x->ix - y->ix;
}
/* intervalos [inicio, fim): sem sobreposicao, peso total maximo (sem pesos: maior quantidade) */
static int al_op_intervals(Al *al, AlSpan in) {
    AlSpan arr, el; const char *p = NULL;
    if (!al_need_array(al, in, "intervals", &arr)) return 0;
    const int n = al_count(al, arr); if (n < 0) return 0;
    AlJob *j = al_alloc(al, (size_t)n, sizeof *j);
    for (int i = 0; al_next(arr, &p, &el); i++) {
        AlSpan s, e, w; int hw;
        if (*el.a == '[') {
            const char *q = NULL;
            if (!al_next(el, &q, &s) || !al_next(el, &q, &e)) return al_fail(al, "interval %d must be [start, end] or [start, end, weight]", i);
            hw = al_next(el, &q, &w);
        } else {
            if (!al_get(el, "start", &s) || !al_get(el, "end", &e)) return al_fail(al, "interval %d needs start and end", i);
            hw = al_get(el, "weight", &w);
        }
        j[i].ix = i; j[i].w = AL_SCALE;
        if (!al_tonum(al, s, &j[i].s, "start") || !al_tonum(al, e, &j[i].e, "end") || (hw && !al_tonum(al, w, &j[i].w, "weight"))) return 0;
        if (j[i].e < j[i].s) return al_fail(al, "interval %d ends before it starts", i);
    }
    qsort(j, (size_t)n, sizeof *j, al_jobcmp);
    AlNum *dp = al_alloc(al, (size_t)n + 1, sizeof *dp); int *pv = al_alloc(al, (size_t)n, sizeof *pv); unsigned char *tk = al_alloc(al, (size_t)n, 1);
    for (int i = 0; i < n; i++) {
        int lo = 0, hi = i;                               /* quantos anteriores terminam ate o inicio deste */
        while (lo < hi) { const int m = (lo + hi) / 2; if (j[m].e <= j[i].s) lo = m + 1; else hi = m; }
        pv[i] = lo;
        const AlNum with = dp[lo] + j[i].w;
        if (with > dp[i]) { dp[i + 1] = with; tk[i] = 1; } else dp[i + 1] = dp[i];
    }
    int *sel = al_alloc(al, (size_t)n, sizeof *sel), m = 0;
    for (int i = n; i > 0;) { if (tk[i - 1]) { sel[m++] = j[i - 1].ix; i = pv[i - 1]; } else i--; }
    al_p(al, "best total weight: "); al_num(al, dp[n]);
    al_p(al, "\nchosen intervals (%d, by time; index in input):", m);
    for (int k = m - 1; k >= 0; k--) al_p(al, " %d", sel[k]);
    return 1;
}

/* ---- texto (posicoes em caracteres, nao em bytes) ---- */
typedef struct { uint32_t *c; int *at; int n; const char *s; } AlU;      /* at[i]: byte onde o caractere i comeca; at[n]: fim */
static AlU al_u(Al *al, const char *s) {
    const size_t l = strlen(s); AlU u = {al_alloc(al, l + 1, sizeof(uint32_t)), al_alloc(al, l + 1, sizeof(int)), 0, s};
    for (size_t i = 0; i < l;) {
        const unsigned char b = (unsigned char)s[i];
        int k = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
        if (i + (size_t)k > l) k = 1;
        uint32_t cp = k == 1 ? b : (uint32_t)(b & (0x7F >> k));
        for (int j = 1; j < k; j++) cp = (cp << 6) | ((unsigned char)s[i + j] & 63);
        u.at[u.n] = (int)i; u.c[u.n++] = cp; i += (size_t)k;
    }
    u.at[u.n] = (int)l; return u;
}
static void al_sub(Al *al, const AlU *u, int a, int z) { al_p(al, "%.*s", u->at[z] - u->at[a], u->s + u->at[a]); }
static int al_two(Al *al, AlSpan in, const char *ka, const char *kb, AlU *a, AlU *b) {
    const char *x = al_text(al, in, ka), *y = x ? al_text(al, in, kb) : NULL;
    if (!y) return 0;
    *a = al_u(al, x); *b = al_u(al, y); return 1;
}
static int al_op_find(Al *al, AlSpan in) {
    AlU t, p;
    if (!al_two(al, in, "text", "pattern", &t, &p)) return 0;
    if (!p.n) return al_fail(al, "input.pattern is empty");
    int *f = al_alloc(al, (size_t)p.n, sizeof *f);
    for (int i = 1, k = 0; i < p.n; i++) { while (k && p.c[i] != p.c[k]) k = f[k - 1]; if (p.c[i] == p.c[k]) k++; f[i] = k; }
    int *hit = al_alloc(al, (size_t)t.n + 1, sizeof *hit), nh = 0;
    for (int i = 0, k = 0; i < t.n; i++) {
        while (k && t.c[i] != p.c[k]) k = f[k - 1];
        if (t.c[i] == p.c[k]) k++;
        if (k == p.n) { hit[nh++] = i - p.n + 1; k = f[k - 1]; }
    }
    long from; const long to = al_page(al, nh, &from);
    al_p(al, "occurrences (overlapping ones included): %d\nstart positions (0-based characters): [", nh);
    for (long i = from; i < to; i++) al_p(al, "%s%d", i > from ? ", " : "", hit[i]);
    al_p(al, "]"); al_more(al, from, to, nh);
    return 1;
}
static int al_op_edit_distance(Al *al, AlSpan in) {
    AlU a, b;
    if (!al_two(al, in, "a", "b", &a, &b)) return 0;
    if ((long long)(a.n + 1) * (b.n + 1) > AL_DPMAX) return al_fail(al, "texts too long (product of lengths over %lld)", AL_DPMAX);
    const size_t W = (size_t)b.n + 1;
    int *d = al_alloc(al, (size_t)(a.n + 1) * W, sizeof *d);
    for (int i = 0; i <= a.n; i++) for (int j = 0; j <= b.n; j++) {
        if (!i || !j) { d[i * W + j] = i + j; continue; }
        int m = d[(i - 1) * W + j - 1] + (a.c[i - 1] != b.c[j - 1]);
        if (d[(i - 1) * W + j] + 1 < m) m = d[(i - 1) * W + j] + 1;
        if (d[i * W + j - 1] + 1 < m) m = d[i * W + j - 1] + 1;
        d[i * W + j] = m;
    }
    typedef struct { char op; int i, j; } E;
    E *e = al_alloc(al, (size_t)a.n + b.n + 1, sizeof *e); int ne = 0;
    for (int i = a.n, j = b.n; i || j;) {
        if (i && j && d[i * W + j] == d[(i - 1) * W + j - 1] + (a.c[i - 1] != b.c[j - 1])) { if (a.c[i - 1] != b.c[j - 1]) e[ne++] = (E){'s', i - 1, j - 1}; i--; j--; }
        else if (i && d[i * W + j] == d[(i - 1) * W + j] + 1) { e[ne++] = (E){'d', i - 1, j}; i--; }
        else { e[ne++] = (E){'i', i, j - 1}; j--; }
    }
    al_p(al, "edit distance: %d", d[(size_t)a.n * W + b.n]);
    const long total = ne; long from; const long to = al_page(al, total, &from);
    if (ne) al_p(al, "\noperations (positions are 0-based characters of a):");
    for (long k = from; k < to; k++) {
        const E *x = &e[ne - 1 - k];
        if (x->op == 's') { al_p(al, "\nreplace at %d: '", x->i); al_sub(al, &a, x->i, x->i + 1); al_p(al, "' -> '"); al_sub(al, &b, x->j, x->j + 1); al_p(al, "'"); }
        else if (x->op == 'd') { al_p(al, "\ndelete at %d: '", x->i); al_sub(al, &a, x->i, x->i + 1); al_p(al, "'"); }
        else { al_p(al, "\ninsert before %d: '", x->i); al_sub(al, &b, x->j, x->j + 1); al_p(al, "'"); }
    }
    al_more(al, from, to, total);
    return 1;
}
/* subsequencia comum mais longa: sobre textos (caracteres) ou sobre duas listas (a, b como arrays) */
static int al_op_lcs(Al *al, AlSpan in) {
    AlSpan sa, sb;
    if (!al_need(al, in, "a", &sa) || !al_need(al, in, "b", &sb)) return 0;
    const int list = *sa.a == '[' && *sb.a == '[';
    AlItem *ia = NULL, *ib = NULL; AlU a = {0}, b = {0}; int n, m;
    if (list) { if (!al_items(al, in, "a", &ia, &n) || !al_items(al, in, "b", &ib, &m)) return 0; }
    else { if (!al_two(al, in, "a", "b", &a, &b)) return 0; n = a.n; m = b.n; }
    if ((long long)(n + 1) * (m + 1) > AL_DPMAX) return al_fail(al, "inputs too long (product of lengths over %lld)", AL_DPMAX);
    const size_t W = (size_t)m + 1;
    int *d = al_alloc(al, (size_t)(n + 1) * W, sizeof *d);
#define AL_EQ(i, j) (list ? !al_cmp(&ia[i], &ib[j]) : a.c[i] == b.c[j])
    for (int i = n - 1; i >= 0; i--) for (int j = m - 1; j >= 0; j--)
        d[i * W + j] = AL_EQ(i, j) ? d[(i + 1) * W + j + 1] + 1 : d[(i + 1) * W + j] >= d[i * W + j + 1] ? d[(i + 1) * W + j] : d[i * W + j + 1];
    al_p(al, "longest common subsequence: length %d\n%s", d[0], list ? "values: [" : "text: \"");
    for (int i = 0, j = 0, k = 0; i < n && j < m;) {
        if (AL_EQ(i, j)) { if (list) { if (k++) al_p(al, ", "); al_item_out(al, &ia[i]); } else al_sub(al, &a, i, i + 1); i++; j++; }
        else if (d[(i + 1) * W + j] >= d[i * W + j + 1]) i++; else j++;
    }
#undef AL_EQ
    al_p(al, list ? "]" : "\"");
    return 1;
}
static int al_op_common_substring(Al *al, AlSpan in) {
    AlU a, b;
    if (!al_two(al, in, "a", "b", &a, &b)) return 0;
    if ((long long)a.n * b.n > AL_DPMAX * 4) return al_fail(al, "texts too long");
    int *row = al_alloc(al, (size_t)b.n + 1, sizeof *row), best = 0, pa = 0, pb = 0;
    for (int i = 1; i <= a.n; i++) for (int j = b.n; j >= 1; j--) {
        row[j] = a.c[i - 1] == b.c[j - 1] ? row[j - 1] + 1 : 0;
        if (row[j] > best) { best = row[j]; pa = i - best; pb = j - best; }
    }
    al_p(al, "longest common substring: length %d", best);
    if (best) { al_p(al, "\ntext: \""); al_sub(al, &a, pa, pa + best); al_p(al, "\"\nstarts in a at %d, in b at %d (characters)", pa, pb); }
    return 1;
}
static int al_op_palindrome(Al *al, AlSpan in) {
    const char *s = al_text(al, in, "text"); if (!s) return 0;
    const AlU u = al_u(al, s);
    int best = 0, at = 0;
    int *d1 = al_alloc(al, (size_t)u.n, sizeof *d1), *d2 = al_alloc(al, (size_t)u.n, sizeof *d2);      /* Manacher, impares e pares */
    for (int i = 0, l = 0, r = -1; i < u.n; i++) {
        int k = i > r ? 1 : (d1[l + r - i] < r - i + 1 ? d1[l + r - i] : r - i + 1);
        while (i - k >= 0 && i + k < u.n && u.c[i - k] == u.c[i + k]) k++;
        d1[i] = k; if (i + k - 1 > r) { l = i - k + 1; r = i + k - 1; }
        if (2 * k - 1 > best || (2 * k - 1 == best && i - k + 1 < at)) { best = 2 * k - 1; at = i - k + 1; }
    }
    for (int i = 0, l = 0, r = -1; i < u.n; i++) {
        int k = i > r ? 0 : (d2[l + r - i + 1] < r - i + 1 ? d2[l + r - i + 1] : r - i + 1);
        while (i - k - 1 >= 0 && i + k < u.n && u.c[i - k - 1] == u.c[i + k]) k++;
        d2[i] = k; if (i + k - 1 > r) { l = i - k; r = i + k - 1; }
        if (2 * k > best || (2 * k == best && i - k < at)) { best = 2 * k; at = i - k; }
    }
    al_p(al, "longest palindromic substring: length %d", best);
    if (best) { al_p(al, "\ntext: \""); al_sub(al, &u, at, at + best); al_p(al, "\"\nstarts at %d (characters)", at); }
    return 1;
}
/* palavras: sequencias de letras, digitos, _ e bytes nao ASCII; ASCII em minusculas */
static int al_op_word_freq(Al *al, AlSpan in) {
    const char *s = al_text(al, in, "text"); if (!s) return 0;
    const size_t l = strlen(s);
    AlItem *v = al_alloc(al, l / 2 + 1, sizeof *v); int n = 0;
    for (size_t i = 0; i < l;) {
#define AL_WC(c) (isalnum((unsigned char)(c)) || (c) == '_' || (unsigned char)(c) >= 128)
        if (!AL_WC(s[i])) { i++; continue; }
        size_t j = i; while (j < l && AL_WC(s[j])) j++;
#undef AL_WC
        char *w = al_alloc(al, j - i + 1, 1);
        for (size_t k = i; k < j; k++) w[k - i] = (char)((unsigned char)s[k] < 128 ? tolower((unsigned char)s[k]) : s[k]);
        v[n].s = w; v[n].isnum = 0; n++; i = j;
    }
    al_freq_out(al, v, n);
    return 1;
}
/* grupos de anagramas entre as palavras dadas */
typedef struct { char *key; int ix; } AlAna;
static int al_anacmp(const void *a, const void *b) { const AlAna *x = a, *y = b; const int c = strcmp(x->key, y->key); return c ? c : x->ix - y->ix; }
static int al_u32cmp(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }
static int al_op_anagrams(Al *al, AlSpan in) {
    AlItem *v; int n;
    if (!al_items(al, in, "words", &v, &n)) return 0;
    AlAna *a = al_alloc(al, (size_t)n, sizeof *a);
    for (int i = 0; i < n; i++) {
        AlU u = al_u(al, v[i].s);
        for (int k = 0; k < u.n; k++) if (u.c[k] < 128) u.c[k] = (uint32_t)tolower((int)u.c[k]);
        qsort(u.c, (size_t)u.n, sizeof *u.c, al_u32cmp);
        a[i].key = al_alloc(al, (size_t)u.n * 7 + 1, 1); a[i].ix = i;
        for (int k = 0, o = 0; k < u.n; k++) o += sprintf(a[i].key + o, "%06x.", (unsigned)(u.c[k] & 0xFFFFFF));
    }
    qsort(a, (size_t)n, sizeof *a, al_anacmp);
    int groups = 0;
    al_p(al, "anagram groups (2 or more words):");
    for (int i = 0, j; i < n; i = j) {
        for (j = i + 1; j < n && !strcmp(a[i].key, a[j].key); j++) {}
        if (j - i < 2) continue;
        groups++;
        al_p(al, "\n[");
        for (int k = i; k < j; k++) { if (k > i) al_p(al, ", "); al_item_out(al, &v[a[k].ix]); }
        al_p(al, "]");
    }
    if (!groups) al_p(al, " none");
    return 1;
}
