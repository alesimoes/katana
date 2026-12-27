/* ---------- compute/algo_ref.c: ferramenta AlgorithmRef ----------
 * Catalogo de estruturas e algoritmos em data/coder/algo (catalog.txt e um arquivo por algoritmo em c/, py/ e js/), ao lado
 * da base de padroes (data/coder/kb), de quem usa a normalizacao pt/en e os conceitos (concepts/algorithm.kb) na busca.
 * Cada arquivo traz a implementacao e, depois da linha "--- tests ---", os testes (tools/tooltest/algo.sh os roda; a
 * ferramenta mostra so a implementacao). advanced.txt, se existir, entra depois de catalog.txt com o mesmo formato.
 * KATANA_ALGO_DIR troca a pasta. */
#define AR_MAX 256
typedef struct { char id[48], name[80], concept[40], words[480], time[140], space[100], use[400], avoid[300]; } ArEntry;

static const char *ar_dir(void) {
    static char d[4300];
    const char *e = getenv("KATANA_ALGO_DIR");
    if (e && *e) { snprintf(d, sizeof d, "%s", e); return d; }
    snprintf(d, sizeof d, "%s/../algo", coder_kb_default_dir());
    return d;
}
static int ar_load_file(const char *file, ArEntry *v, int n, int max) {
    char p[4400]; snprintf(p, sizeof p, "%s/%s", ar_dir(), file);
    FILE *f = fopen(p, "rb"); if (!f) return n;
    char line[600]; ArEntry *x = NULL;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "algo ", 5)) { if (n == max) break; x = &v[n++]; memset(x, 0, sizeof *x); snprintf(x->id, sizeof x->id, "%.47s", line + 5); continue; }
        if (!x) continue;
#define AR_F(k, m) if (!strncmp(line, k ": ", sizeof k + 1)) { snprintf(x->m, sizeof x->m, "%.*s", (int)sizeof x->m - 1, line + sizeof k + 1); continue; }
        AR_F("name", name) AR_F("concept", concept) AR_F("words", words) AR_F("time", time) AR_F("space", space) AR_F("use", use) AR_F("avoid", avoid)
#undef AR_F
    }
    fclose(f);
    return n;
}
static int ar_load(ArEntry *v, int max) { return ar_load_file("advanced.txt", v, ar_load_file("catalog.txt", v, 0, max), max); }
/* normaliza e deixa so palavras separadas por um espaco, com espaco nas pontas */
static void ar_norm(const char *s, char *out, size_t cap) {
    char t[600]; coder_kb_norm(s, t, sizeof t);
    size_t o = 0; out[o++] = ' ';
    for (const char *p = t; *p && o + 2 < cap; p++) {
        const int w = isalnum((unsigned char)*p) || *p == '+';
        if (w) out[o++] = *p; else if (out[o - 1] != ' ') out[o++] = ' ';
    }
    if (out[o - 1] != ' ') out[o++] = ' ';
    out[o] = 0;
}
static int ar_stop(const char *w) {
    static const char *s = " a o de da do em um uma para por com the of an in on to for and or how what which algorithm algoritmo structure estrutura data dados implement implementar ";
    char q[80]; snprintf(q, sizeof q, " %.60s ", w);
    return strlen(w) < 2 || strstr(s, q) != NULL;
}
static int ar_score(const ArEntry *x, const char *q, const CoderKb *kb) {
    char hay[800], nm[120], tmp[700];
    snprintf(tmp, sizeof tmp, "%s %s %s", x->id, x->name, x->words); ar_norm(tmp, hay, sizeof hay);
    for (char *p = tmp; *p; p++) if (*p == '_') *p = ' ';
    int score = 0;
    ar_norm(x->name, nm, sizeof nm); if (!strcmp(nm, q)) score += 100;
    char id[64]; snprintf(id, sizeof id, "%s", x->id); for (char *p = id; *p; p++) if (*p == '_') *p = ' ';
    ar_norm(id, nm, sizeof nm); if (!strcmp(nm, q)) score += 100;
    /* cada frase do campo words contida na consulta */
    for (const char *p = x->words; *p;) {
        const char *c = strchr(p, ','); const size_t l = c ? (size_t)(c - p) : strlen(p);
        char ph[100], nph[110]; snprintf(ph, sizeof ph, "%.*s", (int)(l < 99 ? l : 99), p); ar_norm(ph, nph, sizeof nph);
        if (nph[0] && nph[1] && strstr(q, nph)) { int nw = -1; for (const char *k = nph; *k; k++) nw += *k == ' '; score += 8 * nw; }
        if (!c) break;
        p = c + 1;
    }
    /* palavra a palavra, com o conceito da base de padroes */
    int concept = 0; char prev[64] = "";
    for (const char *p = q; *p;) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *e = strchr(p, ' '); if (!e) e = p + strlen(p);
        char w[64]; snprintf(w, sizeof w, "%.*s", (int)(e - p < 63 ? e - p : 63), p); p = e;
        if (!ar_stop(w)) { char sp[70]; snprintf(sp, sizeof sp, " %s ", w); if (strstr(hay, sp)) score += 3; }
        if (kb && !concept) {
            char two[130]; snprintf(two, sizeof two, "%s %s", prev, w);
            const char *t[2] = {w, prev[0] ? two : w};
            for (int k = 0; k < 2 && !concept; k++) {
                int ix[16]; const int n = ar_stop(t[k]) ? 0 : coder_kb_term_concepts(kb, t[k], ix, 16);
                for (int i = 0; i < n; i++) if (!strcmp(kb->con[kb->term[ix[i]].con].id, x->concept)) concept = 1;
            }
        }
        snprintf(prev, sizeof prev, "%s", w);
    }
    return score + 2 * concept;
}
static int ar_lang(const char *s, const char **dir, const char **ext, const char **mark) {
    if (!strcasecmp(s, "c")) { *dir = "c"; *ext = "c"; *mark = "/* --- tests --- */"; return 1; }
    if (!strcasecmp(s, "python") || !strcasecmp(s, "py")) { *dir = "py"; *ext = "py"; *mark = "# --- tests ---"; return 1; }
    if (!strcasecmp(s, "javascript") || !strcasecmp(s, "js") || !strcasecmp(s, "typescript") || !strcasecmp(s, "ts") || !strcasecmp(s, "node")) { *dir = "js"; *ext = "js"; *mark = "// --- tests ---"; return 1; }
    if (!strcasecmp(s, "rust") || !strcasecmp(s, "rs")) { *dir = "rs"; *ext = "rs"; *mark = "// --- tests ---"; return 1; }
    return 0;
}
/* linguagens em que a entrada tem arquivo, para dizer quando falta a pedida */
static void ar_langs(const char *id, char *out, size_t cap) {
    static const char *const l[][3] = {{"c", "c", "c"}, {"py", "py", "python"}, {"js", "js", "javascript"}};
    size_t o = 0; out[0] = 0;
    for (int i = 0; i < 3; i++) {
        char p[4500]; struct stat st; snprintf(p, sizeof p, "%s/%s/%s.%s", ar_dir(), l[i][0], id, l[i][1]);
        if (!stat(p, &st) && o + 16 < cap) o += (size_t)snprintf(out + o, cap - o, "%s%s", o ? ", " : "", l[i][2]);
    }
}
static size_t ar_card(char *out, size_t cap, const ArEntry *x) {
    const int n = snprintf(out, cap, "%s (%s)\ntime: %s\nspace: %s\nwhen to use: %s\n%s%s%s", x->name, x->id, x->time, x->space, x->use,
                           x->avoid[0] ? "prefer something else: " : "", x->avoid, x->avoid[0] ? "\n" : "");
    return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
}
static void ct_algorithmref(const char *js, const char *end, char *out, size_t cap) {
    char *query = ct_str(js, end, "query"), *lang = ct_str(js, end, "language");
    if (!query || !*query) { snprintf(out, cap, "error: missing query (an algorithm or data structure, or the problem in a few words; \"list\" for all)"); free(query); free(lang); return; }
    const char *dir = NULL, *ext = NULL, *mark = NULL;
    if (lang && *lang && !ar_lang(lang, &dir, &ext, &mark)) { snprintf(out, cap, "error: language must be c, python or javascript"); free(query); free(lang); return; }
    static ArEntry e[AR_MAX];
    const int n = ar_load(e, AR_MAX);
    if (n <= 0) { snprintf(out, cap, "error: the algorithm catalog was not found in %s (set KATANA_ALGO_DIR)", ar_dir()); free(query); free(lang); return; }
    size_t o = 0; out[0] = 0;
    if (!strcasecmp(query, "list")) {
        for (int i = 0; i < n && o + 200 < cap; i++) o += (size_t)snprintf(out + o, cap - o, "%s - %s, %s\n", e[i].id, e[i].name, e[i].time);
        free(query); free(lang); return;
    }
    static CoderKb kb; static int kbst;      /* a base de padroes e carregada uma vez: conceitos ligam pt e en */
    if (!kbst) { memset(&kb, 0, sizeof kb); kb.quiet = 1; coder_kb_load(coder_kb_default_dir(), &kb); kbst = kb.nix_term ? 1 : -1; }
    char q[700]; ar_norm(query, q, sizeof q);
    int top[6], sc[6], nt = 0;
    for (int i = 0; i < n; i++) {
        const int s = ar_score(&e[i], q, kbst > 0 ? &kb : NULL);
        if (s <= 0) continue;
        int k = nt < 5 ? nt++ : 5;
        while (k > 0 && sc[k - 1] < s) { top[k] = top[k - 1]; sc[k] = sc[k - 1]; k--; }
        if (k < 5) { top[k] = i; sc[k] = s; }
    }
    if (!nt) snprintf(out, cap, "nothing in the catalog matches \"%.80s\". AlgorithmRef with query \"list\" shows all %d entries.", query, n);
    else if (nt == 1 || sc[0] >= 100 || (sc[0] >= 8 && sc[0] >= sc[1] + 4)) {
        const ArEntry *x = &e[top[0]];
        o = ar_card(out, cap, x);
        char have[64]; ar_langs(x->id, have, sizeof have);
        if (!have[0]) snprintf(out + o, cap - o, "code: none in the catalog for this entry; write it from the card.");
        else if (!dir) o += (size_t)snprintf(out + o, cap - o, "code: call AlgorithmRef again with language = one of %s.", have);
        else {
            char p[4500]; snprintf(p, sizeof p, "%s/%s/%s.%s", ar_dir(), dir, x->id, ext);
            FILE *f = fopen(p, "rb");
            if (!f) snprintf(out + o, cap - o, "no %s code for this entry; available: %s.", dir, have);
            else {
                static char src[32000]; const size_t l = fread(src, 1, sizeof src - 1, f); src[l] = 0; fclose(f);
                char *m = strstr(src, mark); if (m) *m = 0;
                size_t len = strlen(src); while (len && isspace((unsigned char)src[len - 1])) src[--len] = 0;
                snprintf(out + o, cap - o, "reference implementation (%s):\n```%s\n%s\n```", dir, ext, src);
            }
        }
        for (int k = 1; k < nt && k < 3; k++) { const size_t l = strlen(out); if (l + 120 < cap) snprintf(out + l, cap - l, "%s%s", k == 1 ? "\nrelated: " : ", ", e[top[k]].id); }
    } else {
        o = (size_t)snprintf(out, cap, "several entries match; call AlgorithmRef again with one id as query%s:\n", dir ? " (and the language)" : " and a language");
        for (int k = 0; k < nt && o + 600 < cap; k++) o += (size_t)snprintf(out + o, cap - o, "- %s: %s, %s. %s\n", e[top[k]].id, e[top[k]].name, e[top[k]].time, e[top[k]].use);
    }
    free(query); free(lang);
}
