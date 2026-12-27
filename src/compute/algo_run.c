/* ---------- compute/algo_run.c: ferramenta RunAlgorithm ----------
 * Executa o algoritmo sobre os dados do usuario, sem o modelo simular a conta. Fora da lista enxuta do prompt: chamada
 * direta pelo nome; sem input devolve a forma esperada de cada algoritmo, e um nome desconhecido devolve a lista.
 * KATANA_ALGO=0 tira RunAlgorithm e AlgorithmRef do prompt. */
typedef struct { const char *name; int (*fn)(Al *, AlSpan); const char *input, *what; } AlOp;
static const AlOp g_al_ops[] = {
    {"sort", al_op_sort, "{values:[..], desc?, unique?} or {records:[{..}], by:[\"age\",\"-name\"]}", "stable sort"},
    {"search", al_op_search, "{values:[..], target}", "positions of a value; bounds when the list is sorted"},
    {"kth", al_op_kth, "{values:[..], k, largest?}", "k-th smallest or largest"},
    {"count", al_op_count, "{values:[..]}", "frequency of each distinct value"},
    {"shortest_path", al_op_shortest_path, "{edges:[[u,v,w],..], from, to?, directed? (default false)}", "Dijkstra, or Bellman-Ford with negative weights"},
    {"topological_sort", al_op_toposort, "{edges:[[before,after],..], nodes?}", "dependency order and parallel levels, or the cycle"},
    {"max_flow", al_op_max_flow, "{edges:[[u,v,capacity],..], source, sink, directed? (default true)}", "maximum flow and minimum cut"},
    {"mst", al_op_mst, "{edges:[[u,v,w],..]}", "minimum spanning tree"},
    {"components", al_op_components, "{edges:[[u,v],..], nodes?, directed? (default false)}", "connected or strongly connected components"},
    {"knapsack", al_op_knapsack, "{items:[[weight,value],..] or [{name,weight,value}], capacity, unbounded?}", "best value within a capacity"},
    {"coin_change", al_op_coin_change, "{coins:[..], amount}", "fewest coins and number of ways"},
    {"longest_increasing_subsequence", al_op_lis, "{values:[..], allow_equal?}", "longest increasing subsequence"},
    {"interval_scheduling", al_op_intervals, "{intervals:[[start,end,weight?],..]}", "best set of non-overlapping intervals [start,end)"},
    {"lcs", al_op_lcs, "{a, b} (two strings or two arrays)", "longest common subsequence"},
    {"edit_distance", al_op_edit_distance, "{a, b}", "Levenshtein distance and the operations"},
    {"find", al_op_find, "{text, pattern}", "all occurrences of a pattern"},
    {"common_substring", al_op_common_substring, "{a, b}", "longest common substring"},
    {"palindrome", al_op_palindrome, "{text}", "longest palindromic substring"},
    {"word_frequency", al_op_word_freq, "{text}", "words and how often they appear"},
    {"anagrams", al_op_anagrams, "{words:[..]}", "groups of anagrams"},
};
#define AL_NOPS ((int)(sizeof g_al_ops / sizeof g_al_ops[0]))

static const char CT_RUNALGO_DESC[] =
    "Run a classic algorithm exactly over data you give, instead of working it out by hand: sort, search, kth, count, shortest_path, topological_sort, "
    "max_flow, mst, components, knapsack, coin_change, longest_increasing_subsequence, interval_scheduling, lcs, edit_distance, find, common_substring, "
    "palindrome, word_frequency, anagrams. Numbers are exact decimals (up to 9 places). Call it with only algorithm to see the input it takes. "
    "Large data: put the same JSON object in a file and pass file_path.";
static const char CT_RUNALGO_PROPS[] =
    "\"algorithm\": {\"type\": \"string\", \"description\": \"Algorithm name, or list\"}, "
    "\"input\": {\"type\": \"object\", \"description\": \"The data, in the shape of that algorithm\"}, "
    "\"file_path\": {\"type\": \"string\", \"description\": \"JSON file with the input object (a plain text file is read as one value per line)\"}, "
    "\"offset\": {\"type\": \"integer\", \"description\": \"First item of a long result\"}, "
    "\"limit\": {\"type\": \"integer\", \"description\": \"Items of a long result (default 1000)\"}";
static const char CT_RUNALGO_REQ[] = "\"algorithm\"";

static void js_escape(Buf *b, const char *s, size_t n);
/* texto simples vira {"values":[...], "words":[...], "text":"..."}: uma linha por valor */
static char *al_wrap_lines(const char *s, size_t n) {
    Buf v = {0}; buf_str(&v, "[");
    int k = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i; while (j < n && s[j] != '\n') j++;
        size_t e = j; while (e > i && isspace((unsigned char)s[e - 1])) e--;
        size_t a = i; while (a < e && isspace((unsigned char)s[a])) a++;
        if (e > a) {
            if (k++) buf_str(&v, ",");
            AlNum x;
            if (al_parse_num(s + a, e - a, &x) == 1 && (s[a] != '+') && s[a] != '.') buf_add(&v, s + a, e - a);
            else { buf_str(&v, "\""); js_escape(&v, s + a, e - a); buf_str(&v, "\""); }
        }
        i = j + 1;
    }
    buf_str(&v, "]");
    Buf o = {0};
    buf_str(&o, "{\"values\": "); buf_str(&o, v.p); buf_str(&o, ", \"words\": "); buf_str(&o, v.p);
    buf_str(&o, ", \"text\": \""); js_escape(&o, s, n); buf_str(&o, "\"}");
    free(v.p);
    return o.p;
}
static int al_read_file(Al *al, const char *path, AlSpan *in) {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) return al_fail(al, "cannot read the file %s", path);
    if (st.st_size > 8 * 1024 * 1024) return al_fail(al, "file over 8 MB: %s", path);
    FILE *f = fopen(path, "rb"); if (!f) return al_fail(al, "cannot read the file %s", path);
    char *b = al_alloc(al, (size_t)st.st_size + 1, 1);
    const size_t n = fread(b, 1, (size_t)st.st_size, f); fclose(f);
    AlSpan s = al_trim((AlSpan){b, b + n});
    if (s.a < s.z && *s.a == '{') {
        if (ct_skip(s.a, s.z) != s.z) return al_fail(al, "%s is not a complete JSON object", path);
    } else {
        char *w = al_keep(al, al_wrap_lines(b, n));
        s = (AlSpan){w, w + strlen(w)};
    }
    *in = s; return 1;
}
static void al_help(Al *al) {
    al_p(al, "algorithms (call RunAlgorithm with algorithm and input):");
    for (int i = 0; i < AL_NOPS; i++) al_p(al, "\n%s - %s; input %s", g_al_ops[i].name, g_al_ops[i].what, g_al_ops[i].input);
}
static void ct_runalgorithm(const char *js, const char *end, char *out, size_t cap) {
    char *name = ct_str(js, end, "algorithm");
    Al al = {0}; al.out = out; al.cap = cap > 60000 ? 60000 : cap;
    const long long off = ct_int(js, end, "offset", 0), lim = ct_int(js, end, "limit", 1000);
    al.off = off > 0 ? (long)off : 0; al.lim = lim > 0 && lim < AL_MAXITEMS ? (long)lim : 1000;
    const AlOp *op = NULL;
    for (int i = 0; name && i < AL_NOPS; i++) if (!strcmp(g_al_ops[i].name, name)) op = &g_al_ops[i];
    if (!op) {
        if (name && strcmp(name, "list") && *name) al_p(&al, "error: unknown algorithm '%.60s'\n", name);
        al_help(&al); free(name); return;
    }
    char *path = ct_str(js, end, "file_path");
    AlSpan in = {0}; int have = 0;
    const char *a, *z;
    if (path && *path) have = al_read_file(&al, path, &in);
    else if (ct_find(js, end, "input", &a, &z)) {
        if (*a == '"') { char *t = al_keep(&al, ct_unquote(a, z, NULL)); in = al_trim((AlSpan){t, t + strlen(t)}); }
        else in = (AlSpan){a, z};
        have = in.a < in.z && *in.a == '{';
        if (!have) al_fail(&al, "input must be a JSON object");
    } else {      /* os campos soltos, ao lado de algorithm, tambem valem */
        const char *o = ct_obj(js, end), *e = o ? ct_skip(o, end) : NULL;
        AlSpan probe; const char *keys[] = {"values", "records", "edges", "items", "coins", "intervals", "a", "text", "words"};
        for (size_t i = 0; e && !have && i < sizeof keys / sizeof keys[0]; i++) if (al_get((AlSpan){o, e}, keys[i], &probe)) { in = (AlSpan){o, e}; have = 1; }
        if (!have) { al_p(&al, "%s - %s\ninput: %s", op->name, op->what, op->input); free(name); free(path); al_release(&al); return; }
    }
    if (have) op->fn(&al, in);
    if (al.err[0]) snprintf(out, cap, "error: %s\n%s takes input %s", al.err, op->name, op->input);
    al_release(&al); free(name); free(path);
}

/* ---------- AlgorithmRef: declaracao (o corpo esta em compute/algo_ref.c, depois da base de padroes) ---------- */
static const char CT_ALGOREF_DESC[] =
    "Consult before writing an algorithm or data structure yourself: catalog with complexity, when to use it and a tested reference "
    "implementation in C, Python and JavaScript (sorting, searching, heaps, hash tables, union-find, tries, caches, trees, graph "
    "algorithms, dynamic programming, string matching). query = name or problem in a few words, English or Portuguese; \"list\" shows all.";
static const char CT_ALGOREF_PROPS[] =
    "\"query\": {\"type\": \"string\", \"description\": \"Algorithm, structure or problem; or list\"}, "
    "\"language\": {\"type\": \"string\", \"description\": \"c, python, javascript or rust (where it exists): include the code\"}";
static const char CT_ALGOREF_REQ[] = "\"query\"";
static void ct_algorithmref(const char *js, const char *end, char *out, size_t cap);
/* KATANA_ALGO=0; KATANA_LANG=0 tira a LanguageGuide */
static int al_off(const char *tool) {
    if (!strcmp(tool, "LanguageGuide")) return lg_off();
    const char *e = getenv("KATANA_ALGO");
    return e && !strcmp(e, "0") && (!strcmp(tool, "RunAlgorithm") || !strcmp(tool, "AlgorithmRef"));
}
