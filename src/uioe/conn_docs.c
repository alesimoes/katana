/* ---------- uioe/conn_docs.c: docs.search, a busca em documentos (docs/uioe.md 3.8.7, plano N4) ----------
 * Pergunta sobre uma pasta de documentos -> os trechos que respondem, com arquivo, linha e secao. Sem modelo grande e sem biblioteca:
 *   1. arquivos: .md .markdown .txt .rst .adoc .html .htm .xhtml e .pdf .docx .xlsx .pptx .odt .ods .odp em qualquer subpasta da raiz
 *      (a raiz, docs/ e os README primeiro), ate UD_MAXFILES arquivos e UD_MAXBYTES bytes de texto; segredos (uioe_secret_path) nunca sao lidos.
 *      PDF e escritorio passam por agent/doctext.c (a linha citada e a do texto extraido, a mesma que o Read mostra); passado o prazo do
 *      conector, so entram os que ja estao no cache
 *   2. texto: markdown e texto como estao; HTML sem marcas, sem script/style e com as entidades comuns; as quebras de linha ficam onde
 *      estavam, entao a linha do texto limpo e a linha do arquivo
 *   3. pedacos: paragrafos (linhas entre linhas vazias) dentro de uma secao, no maximo UD_PLINES linhas; cada pedaco guarda o caminho dos
 *      titulos ("Billing policy > Refunds") e o nome do arquivo, que entram na pontuacao por palavras e no titulo do vetor
 *   4. palavras: BM25 sobre os pedacos (texto + titulos com peso 2 + nome do arquivo), termo casa por prefixo comum (ud_match)
 *   5. vetores: o servico de embeddings (app/embsvc.c), se houver modelo e KATANA_EMBED != 0: cosseno da pergunta com cada pedaco,
 *      os mais provaveis pelas palavras primeiro, dentro do prazo (o que ja esta no cache em disco e de graca; o resto vai entrando
 *      no cache pergunta a pergunta)
 *   6. fusao: posicao reciproca (RRF, k = 60) das duas listas, a de palavras pesada pela cobertura dos termos; reordenacao barata: cobertura
 *      e acordo das duas listas
 *   7. citacao: a linha citada e a do pedaco com mais termos; vkey e um pedaco LITERAL dessa linha do arquivo (no HTML, um trecho de
 *      texto entre marcas), entao a verificacao (verify.c) rele o arquivo e confere que o texto esta la, na linha dita
 * O no sai como UN_DOCLINE, cls "passage", nome = caminho dos titulos, sig = faixa do pedaco; o Construtor de Contexto mostra a secao. */
#define UD_MAXFILES 400
#define UD_MAXBYTES (24 << 20)
#define UD_PLINES 6
#define UD_MAXQ 32
#define UD_VECMAX 512
#define UD_RRFK 60.0
#define UD_VECCHARS 1000
#define UD_WARMMAX 64          /* pedacos aquecidos por pergunta (os mais provaveis pelas palavras primeiro): limita a CPU gasta em segundo plano */

typedef struct { int file, l0, l1; char head[160]; char *text; int nw; } UdChunk;
typedef struct { char *raw, *clean; size_t *rl, *cl; int nl, html; } UdFile;

static int ud_doc_ext(const char *name) {       /* 0 nao e documento, 1 texto/markdown, 2 HTML, 3 PDF ou escritorio */
    const char *dot = strrchr(name, '.'); if (!dot) return 0;
    static const char *const tx[] = {".md", ".markdown", ".txt", ".rst", ".adoc", NULL}, *const ht[] = {".html", ".htm", ".xhtml", NULL};
    for (int i = 0; tx[i]; i++) if (!strcasecmp(dot, tx[i])) return 1;
    for (int i = 0; ht[i]; i++) if (!strcasecmp(dot, ht[i])) return 2;
    return dt_kind(name) ? 3 : 0;
}
static const char *const g_ud_stop[] = {"the", "and", "for", "are", "was", "were", "what", "when", "where", "which", "who", "whom", "how", "does", "did", "can", "could", "should", "would", "will",
    "this", "that", "these", "those", "with", "from", "about", "into", "there", "their", "they", "them", "have", "has", "had", "you", "your", "our", "any", "all", "not", "but", "its", "his", "her",
    "get", "got", "give", "may", "might", "must", "need", "want", "here", "some", "such", "also", "only", "then", "than", "very", "just", "much", "many",
    "say", "says", "tell", "documents", "document", "docs", "folder", "file", "files", "according",
    "que", "qual", "quais", "quando", "onde", "como", "para", "por", "com", "uma", "uns", "umas", "dos", "das", "nos", "nas", "ser", "esta", "este", "isso", "isto", "sobre", "pela", "pelo",
    "documento", "documentos", "pasta", "arquivo", "arquivos", "diz", "dizem", NULL};
static int ud_stop(const char *w) { for (int i = 0; g_ud_stop[i]; i++) if (!strcmp(w, g_ud_stop[i])) return 1; return 0; }
#ifndef _WIN32
static int ud_keep(void *ctx, const char *rel, const char *name) { (void)ctx; return ud_doc_ext(name) && !uioe_secret_path(rel); }
static int ud_prio(const char *rel) {          /* 0 = raiz, docs/ e README; 1 = o resto */
    const char *b = strrchr(rel, '/'); b = b ? b + 1 : rel;
    if (b == rel || !strncmp(rel, "docs/", 5) || !strncmp(rel, "doc/", 4) || !strncasecmp(b, "readme", 6)) return 0;
    return 1;
}
static int ud_cmp(const void *a, const void *b) {
    const char *x = *(char *const *)a, *y = *(char *const *)b; const int px = ud_prio(x), py = ud_prio(y);
    return px != py ? px - py : strcmp(x, y);
}
/* entidade HTML comum -> um caractere (0 se nao conhece); *n recebe o tamanho consumido */
static int ud_entity(const char *s, int *n) {
    static const struct { const char *e; char c; } t[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&#39;", '\''}, {"&apos;", '\''}, {"&nbsp;", ' '}, {NULL, 0}};
    for (int i = 0; t[i].e; i++) { const int l = (int)strlen(t[i].e); if (!strncmp(s, t[i].e, (size_t)l)) { *n = l; return t[i].c; } }
    return 0;
}
/* HTML -> texto: marcas viram espaco, script e style somem, as quebras de linha ficam (a linha do texto limpo e a do arquivo) */
static char *ud_html_text(const char *s, size_t n) {
    char *o = (char *)malloc(n + 1); if (!o) return NULL;
    size_t k = 0; int skip = 0;
    for (size_t i = 0; i < n; ) {
        if (s[i] == '<') {
            size_t j = i + 1; const int close = j < n && s[j] == '/'; if (close) j++;
            char nm[12]; int l = 0; while (j < n && l < 11 && isalpha((unsigned char)s[j])) nm[l++] = (char)tolower((unsigned char)s[j++]); nm[l] = 0;
            if (!strcmp(nm, "script") || !strcmp(nm, "style")) skip = !close;
            while (i < n && s[i] != '>') { if (s[i] == '\n') o[k++] = '\n'; i++; }
            if (i < n) i++;
            o[k++] = ' ';
            continue;
        }
        if (s[i] == '\n') { o[k++] = '\n'; i++; continue; }
        if (skip) { i++; continue; }
        int el = 0; const int c = s[i] == '&' ? ud_entity(s + i, &el) : 0;
        if (c) { o[k++] = (char)c; i += (size_t)el; continue; }
        o[k++] = s[i++];
    }
    o[k] = 0; return o;
}
static size_t *ud_lines(const char *b, int *nl) {
    int n = 1; for (const char *p = b; *p; p++) n += *p == '\n';
    size_t *v = (size_t *)malloc(sizeof(size_t) * (size_t)n); if (!v) { *nl = 0; return NULL; }
    int q = 0; v[q++] = 0; for (const char *p = b; *p; p++) if (*p == '\n') v[q++] = (size_t)(p - b) + 1;
    *nl = n; return v;
}
/* a linha l (1-based) do buffer, sem espacos nas pontas */
static void ud_line(const char *b, const size_t *off, int nl, int l, char *o, size_t cap) {
    o[0] = 0; if (l < 1 || l > nl) return;
    const char *a = b + off[l - 1], *e = a; while (*e && *e != '\n' && *e != '\r') e++;
    while (a < e && isspace((unsigned char)*a)) a++;
    while (e > a && isspace((unsigned char)e[-1])) e--;
    size_t len = (size_t)(e - a); if (len >= cap) { len = cap - 1; while (len > 0 && ((unsigned char)a[len] & 0xC0) == 0x80) len--; }
    memcpy(o, a, len); o[len] = 0;
}
static int ud_blank(const char *s) { for (; *s; s++) if (!isspace((unsigned char)*s)) return 0; return 1; }
static int ud_underline(const char *s) {        /* "=====" ou "-----" sob um titulo (rst, setext): 1, 2 ou 3 = nivel, 0 nao */
    const char c = s[0]; if (c != '=' && c != '-' && c != '~' && c != '^') return 0;
    size_t n = 0; for (; s[n]; n++) if (s[n] != c) return 0;
    return n >= 3 ? (c == '=' ? 1 : c == '-' ? 2 : 3) : 0;
}
/* a linha e um titulo? devolve o nivel (1..6) e o texto do titulo em h; 0 se nao */
static int ud_heading(const UdFile *f, int l, const char *cl, char *h, size_t cap) {
    char raw[400]; ud_line(f->raw, f->rl, f->nl, l, raw, sizeof raw);
    if (f->html) {
        const char *p = strcasestr(raw, "<h"); int lv = 0;
        if (p && p[2] >= '1' && p[2] <= '6') lv = p[2] - '0';
        else if (strcasestr(raw, "<title")) lv = 1;
        if (lv && !ud_blank(cl)) { snprintf(h, cap, "%s", cl); return strcasestr(raw, "<title") ? 1 : lv + 1; }
        return 0;
    }
    if (cl[0] == '#') { int lv = 0; while (cl[lv] == '#') lv++; const char *t = cl + lv; while (*t == ' ') t++; if (lv <= 6 && *t) { snprintf(h, cap, "%s", t); return lv; } return 0; }
    if (cl[0] == '=' && cl[1] && strchr("= ", cl[1])) { int lv = 0; while (cl[lv] == '=') lv++; const char *t = cl + lv; while (*t == ' ') t++; if (*t && lv <= 6) { snprintf(h, cap, "%s", t); return lv; } }      /* asciidoc */
    if (l < f->nl) { char nx[200]; ud_line(f->clean, f->cl, f->nl, l + 1, nx, sizeof nx); const int u = ud_underline(nx); if (u && !ud_blank(cl)) { snprintf(h, cap, "%s", cl); return u; } }
    return 0;
}
/* palavras em minusculas (3+ letras ou digitos; bytes >= 0x80 contam como letra) */
typedef void (*UdWordFn)(void *ctx, const char *w, int weight);
static void ud_words(const char *s, int weight, UdWordFn fn, void *ctx) {
    char w[32];
    while (*s) {
        while (*s && !(isalnum((unsigned char)*s) || (unsigned char)*s >= 0x80)) s++;
        if (!*s) break;
        size_t l = 0; while (*s && (isalnum((unsigned char)*s) || (unsigned char)*s >= 0x80 || *s == '_')) { if (l < sizeof w - 1) w[l++] = (char)tolower((unsigned char)*s); s++; }
        w[l] = 0; if (l >= 3) fn(ctx, w, weight);
    }
}
/* termo casa palavra: igual, ou prefixo comum (cf_prefix_match) quando a menor tem 5 letras ou mais ("copia" casa "copies", "refund" casa
   "refunds"; "back" nao casa "backup" e "plan" nao casa "plants": em texto corrido o prefixo curto trazia ruido) */
static int ud_match(const char *q, const char *w) {
    const size_t a = strlen(q), b = strlen(w);
    return (a < b ? a : b) >= 5 ? cf_prefix_match(q, w) : !strcmp(q, w);
}
typedef struct { char (*q)[28]; int nq; float tf[UD_MAXQ]; int len; } UdTf;
static void ud_tf_word(void *ctx, const char *w, int weight) {
    UdTf *t = (UdTf *)ctx; t->len += weight;
    for (int k = 0; k < t->nq; k++) if (ud_match(t->q[k], w)) t->tf[k] += (float)weight;
}
typedef struct { char (*q)[28]; int nq; } UdQ;
static void ud_q_word(void *ctx, const char *w, int weight) {
    (void)weight; UdQ *q = (UdQ *)ctx; if (q->nq >= UD_MAXQ || ud_stop(w) || strlen(w) >= 28) return;
    for (int i = 0; i < q->nq; i++) if (!strcmp(q->q[i], w)) return;
    snprintf(q->q[q->nq++], 28, "%s", w);
}
/* um trecho LITERAL da linha do arquivo para a verificacao: no texto, a linha; no HTML, o maior trecho entre marcas */
static void ud_vkey(const UdFile *f, int l, char *o, size_t cap) {
    char raw[700]; ud_line(f->raw, f->rl, f->nl, l, raw, sizeof raw); o[0] = 0;
    if (!f->html) { snprintf(o, cap, "%s", raw); }
    else {
        const char *best = NULL; size_t bl = 0;
        for (const char *p = raw; *p; ) {
            if (*p == '<') { while (*p && *p != '>') p++; if (*p) p++; continue; }
            const char *s = p; while (*p && *p != '<' && *p != '&') p++;
            while (s < p && isspace((unsigned char)*s)) s++;
            const char *e = p; while (e > s && isspace((unsigned char)e[-1])) e--;
            if ((size_t)(e - s) > bl) { best = s; bl = (size_t)(e - s); }
            if (*p == '&') p++;
        }
        if (best) { if (bl >= cap) bl = cap - 1; memcpy(o, best, bl); o[bl] = 0; }
    }
    size_t n = strlen(o);
    if (n >= cap - 1) { while (n > 0 && (unsigned char)o[n - 1] >= 0x80) n--; o[n] = 0; }      /* cortado: sem caractere UTF-8 pela metade */
}

/* aquecimento: os pedacos que ficaram sem vetor no prazo sao calculados numa linha propria, um por vez (cada um segura o mutex do servico
   so pelo tempo dele), no maximo UD_WARMMAX por pergunta, e vao para o cache em disco: a proxima pergunta sobre a mesma pasta os tem de graca. Um aquecimento por vez;
   KATANA_DOCS_WARM=0 desliga. Num processo curto (katana uioe ask) a linha morre com o processo, sem dano: o que entrou no cache fica. */
typedef struct { char **tx, **ti; int n; } UdWarm;
static volatile int g_ud_warm_busy;
static void *ud_warm_thread(void *arg) {
    UdWarm *w = (UdWarm *)arg; float v[ES_DIM];
    for (int i = 0; i < w->n; i++) { es_vec(w->tx[i], EMB_DOCUMENT, w->ti[i], v); free(w->tx[i]); free(w->ti[i]); }
    free(w->tx); free(w->ti); free(w); g_ud_warm_busy = 0; return NULL;
}
static void ud_warm_start(const char *const *tx, const char *const *ti, int n) {
    const char *e = getenv("KATANA_DOCS_WARM"); if ((e && !strcmp(e, "0")) || g_ud_warm_busy || n <= 0) return;
    UdWarm *w = (UdWarm *)calloc(1, sizeof *w); if (!w) return;
    w->tx = (char **)malloc(sizeof(char *) * (size_t)n); w->ti = (char **)malloc(sizeof(char *) * (size_t)n);
    if (!w->tx || !w->ti) { free(w->tx); free(w->ti); free(w); return; }
    for (int i = 0; i < n; i++) { w->tx[i] = strdup(tx[i]); w->ti[i] = strdup(ti[i] ? ti[i] : ""); }
    w->n = n; g_ud_warm_busy = 1;
    pthread_t t; if (pthread_create(&t, NULL, ud_warm_thread, w) == 0) pthread_detach(t);
    else { for (int i = 0; i < n; i++) { free(w->tx[i]); free(w->ti[i]); } free(w->tx); free(w->ti); free(w); g_ud_warm_busy = 0; }
}
static int cf_docs(UioeCtx *cx, const UioeCall *q, UioeResult *r) {
    snprintf(r->source, sizeof r->source, "docs.search");
    const double T0 = now_sec();
    char qw[UD_MAXQ][28]; UdQ Q = {qw, 0};
    ud_words(q->arg, 1, ud_q_word, &Q);
    const char *qtext = q->arg2[0] ? q->arg2 : q->arg;
    if (!Q.nq) { r->status = UR_EMPTY; snprintf(r->limits, sizeof r->limits, "no informative term to look for"); snprintf(r->notfound, sizeof r->notfound, "no term to search the documents for"); return r->status; }
    if (uf_root_is_home(cx->root)) { r->status = UR_UNAVAILABLE; snprintf(r->note, sizeof r->note, "the scope is the home folder, not a folder of documents"); snprintf(r->limits, sizeof r->limits, "not searched: scope is the home folder"); return r->status; }
    UfList L = {0}; L.t_end = now_sec() + (q->deadline_ms > 0 ? q->deadline_ms : 400) / 2000.0; L.docs = 1;
    int nunread = 0, nlate = 0;      /* documentos sem texto (cifrado, so imagem) e os que ficaram para depois do prazo */
    uf_walk(&L, cx->root, "", 0, ud_keep, NULL);
    qsort(L.p, (size_t)L.n, sizeof *L.p, ud_cmp);
    if (L.n > UD_MAXFILES) { for (int i = UD_MAXFILES; i < L.n; i++) free(L.p[i]); L.n = UD_MAXFILES; L.full = 1; }
    UdFile *F = (UdFile *)calloc((size_t)L.n + 1, sizeof *F); UdChunk *C = NULL; int nc = 0, cc = 0; size_t bytes = 0; int nfile = 0;
    /* ---- texto e pedacos ---- */
    for (int i = 0; i < L.n; i++) {
        char full[8600]; snprintf(full, sizeof full, "%s/%s", cx->root, L.p[i]); size_t n = 0;
        if (bytes > UD_MAXBYTES) { L.full = 1; break; }
        char *b;
        if (ud_doc_ext(L.p[i]) == 3) {
            char why[120] = ""; const int late = !cx->det && (now_sec() - T0) * 1000.0 > (q->deadline_ms > 0 ? q->deadline_ms : 400);
            b = dt_load(full, &n, why, sizeof why, late);
            if (!b) { if (late && !why[0]) { nlate++; L.full = 1; } else nunread++; continue; }
        } else b = uf_slurp(full, &n);
        if (!b) continue;
        bytes += n; nfile++;
        UdFile *f = &F[i]; f->raw = b; f->html = ud_doc_ext(L.p[i]) == 2;
        f->clean = f->html ? ud_html_text(b, n) : b; if (!f->clean) { f->clean = b; f->html = 0; }
        int nr = 0; f->rl = ud_lines(f->raw, &nr); f->cl = f->html ? ud_lines(f->clean, &f->nl) : f->rl; if (!f->html) f->nl = nr;
        if (!f->rl || !f->cl || nr != f->nl) continue;
        char hs[6][120]; int hlv = 0; memset(hs, 0, sizeof hs); int fence = 0;
        int open = -1;                  /* pedaco aberto */
        char ln[700], h[120];
        for (int l = 1; l <= f->nl; l++) {
            ud_line(f->clean, f->cl, f->nl, l, ln, sizeof ln);
            if (!f->html && !strncmp(ln, "```", 3)) { fence = !fence; continue; }
            int lv = (!fence && ln[0]) ? ud_heading(f, l, ln, h, sizeof h) : 0;
            if (!lv && !fence && l == 1 && !f->html && ud_doc_ext(L.p[i]) == 1 && strlen(ln) < 70 && ln[0] && !strchr(".:;,", ln[strlen(ln) - 1]) && l < f->nl) {      /* texto puro: uma primeira linha curta seguida de linha vazia e o titulo */
                char nx[200]; ud_line(f->clean, f->cl, f->nl, 2, nx, sizeof nx); if (ud_blank(nx)) { lv = 1; snprintf(h, sizeof h, "%s", ln); }
            }
            if (lv) {
                open = -1; if (lv > 6) lv = 6;
                snprintf(hs[lv - 1], sizeof hs[0], "%s", h); for (int z = lv; z < 6; z++) hs[z][0] = 0; hlv = lv; (void)hlv;
                continue;
            }
            if (ud_blank(ln) || ud_underline(ln)) { open = -1; continue; }
            if (open < 0 || C[open].l1 - C[open].l0 + 1 >= UD_PLINES) {
                if (nc == cc) { cc = cc ? cc * 2 : 256; C = (UdChunk *)realloc(C, sizeof *C * (size_t)cc); }
                UdChunk *c = &C[nc]; memset(c, 0, sizeof *c); c->file = i; c->l0 = c->l1 = l;
                size_t o = 0; for (int z = 0; z < 6; z++) if (hs[z][0]) o += (size_t)snprintf(c->head + o, o < sizeof c->head ? sizeof c->head - o : 0, "%s%s", o ? " > " : "", hs[z]);
                c->text = strdup(ln); open = nc++;
            } else {
                UdChunk *c = &C[open]; const size_t a = strlen(c->text), bl = strlen(ln);
                c->text = (char *)realloc(c->text, a + bl + 2); c->text[a] = '\n'; memcpy(c->text + a + 1, ln, bl + 1); c->l1 = l;
            }
        }
    }
    /* ---- palavras: BM25 ---- */
    float *tf = (float *)calloc((size_t)nc * UD_MAXQ + 1, sizeof(float)); int *len = (int *)calloc((size_t)nc + 1, sizeof(int)); double avg = 0; int df[UD_MAXQ] = {0};
    for (int i = 0; i < nc; i++) {
        UdTf t; memset(&t, 0, sizeof t); t.q = qw; t.nq = Q.nq;
        ud_words(C[i].text, 1, ud_tf_word, &t); ud_words(C[i].head, 2, ud_tf_word, &t);
        const char *bn = strrchr(L.p[C[i].file], '/'); ud_words(bn ? bn + 1 : L.p[C[i].file], 1, ud_tf_word, &t);
        for (int k = 0; k < Q.nq; k++) { tf[(size_t)i * UD_MAXQ + k] = t.tf[k]; if (t.tf[k] > 0) df[k]++; }
        len[i] = t.len; avg += t.len;
    }
    avg = nc ? avg / nc : 1; if (avg < 1) avg = 1;
    double idf[UD_MAXQ]; int ign[UD_MAXQ], nuse = 0;
    for (int k = 0; k < Q.nq; k++) { ign[k] = df[k] == 0 || (nc >= 20 && df[k] * 2 > nc); idf[k] = log(1.0 + (nc - df[k] + 0.5) / (df[k] + 0.5)); if (!ign[k]) nuse++; }
    double *lex = (double *)calloc((size_t)nc + 1, sizeof(double)); int *cov = (int *)calloc((size_t)nc + 1, sizeof(int));
    for (int i = 0; i < nc; i++) {
        double s = 0; int m = 0;
        for (int k = 0; k < Q.nq; k++) { const double t = tf[(size_t)i * UD_MAXQ + k]; if (ign[k] || t <= 0) continue; s += idf[k] * t * 2.2 / (t + 1.2 * (0.25 + 0.75 * len[i] / avg)); m++; }
        const int okl = m && (m >= 2 || nuse == 1 || s >= 1.8);
        lex[i] = okl ? s : 0; cov[i] = m;
    }
    int *lord = (int *)malloc(sizeof(int) * (size_t)(nc + 1)); int nl = 0;
    for (int i = 0; i < nc; i++) if (lex[i] > 0) lord[nl++] = i;
    for (int a = 1; a < nl; a++) { const int x = lord[a]; int b = a; while (b > 0 && lex[lord[b - 1]] < lex[x]) { lord[b] = lord[b - 1]; b--; } lord[b] = x; }
    /* ---- vetores ---- */
    float *cs = (float *)malloc(sizeof(float) * (size_t)(nc + 1)); for (int i = 0; i < nc; i++) cs[i] = -2.0f;
    int nvec = 0, nvtry = 0, vecon = 0; double loadms = 0;
    if (nc && es_available()) {
        int *ord = (int *)malloc(sizeof(int) * (size_t)(nc + 1)); char *seen = (char *)calloc((size_t)nc + 1, 1); int no = 0;
        for (int a = 0; a < nl && no < UD_VECMAX; a++) { ord[no++] = lord[a]; seen[lord[a]] = 1; }
        for (int i = 0; i < nc && no < UD_VECMAX; i++) if (!seen[i]) ord[no++] = i;
        const char **tx = (const char **)malloc(sizeof(char *) * (size_t)(no + 1)), **ti = (const char **)malloc(sizeof(char *) * (size_t)(no + 1));
        char (*tb)[200] = (char (*)[200])malloc(200 * (size_t)(no + 1));
        for (int a = 0; a < no; a++) { UdChunk *c = &C[ord[a]]; const char *bn = strrchr(L.p[c->file], '/'); snprintf(tb[a], 200, "%s%s%s", bn ? bn + 1 : L.p[c->file], c->head[0] ? ": " : "", c->head);
            if (strlen(c->text) > UD_VECCHARS) { size_t n = UD_VECCHARS; while (n > 0 && ((unsigned char)c->text[n] & 0xC0) == 0x80) n--; c->text[n] = 0; }      /* o vetor ve o comeco do pedaco (custo); as palavras ja contaram */
            tx[a] = c->text; ti[a] = tb[a]; }
        { const double t1 = now_sec(); pthread_mutex_lock(&g_es_mu); const int ld = es_load_locked(); pthread_mutex_unlock(&g_es_mu); loadms = (now_sec() - t1) * 1000.0; cx->t0 += now_sec() - t1; (void)ld; }      /* a carga do modelo (uma vez por processo) nao conta no prazo do pedido */
        /* o prazo: o que sobra do conector. A conta e feita antes de cada pedaco com o pior custo de um pedaco visto ate aqui (o primeiro chute e
           KATANA_DOCS_PASSAGE_MS, padrao 600 ms: na CPU um pedaco de 1000 letras leva 0,3 a 1,4 s): sem folga para mais um, so os vetores que ja estao no cache (de graca) */
        const char *em = getenv("KATANA_DOCS_EMBED_MS"), *pm = getenv("KATANA_DOCS_PASSAGE_MS");
        const double t2 = now_sec();
        const double budget = em && atoi(em) > 0 ? atof(em) : cx->det ? 1e9 : (q->deadline_ms > 0 ? q->deadline_ms : 400) - (t2 - T0) * 1000.0 + loadms - 40.0;
        double worst = pm && atoi(pm) > 0 ? atof(pm) : 600.0;
        int got = -1, ncomp = 0; float qv[ES_DIM], v[ES_DIM];
        pthread_mutex_lock(&g_es_mu);
        if (es_load_locked() == 0 && es_vec_locked(qtext, EMB_SEARCH, NULL, qv, 0) == 0) {
            got = 0;
            for (int a = 0; a < no; a++) {
                const double el = (now_sec() - t2) * 1000.0; const int co = !cx->det && el + worst > budget;
                const double t3 = now_sec();
                if (es_vec_locked(tx[a], EMB_DOCUMENT, ti[a], v, co) == 0) { cs[ord[a]] = es_dot(qv, v); got++;
                    if (!co) { const double d = (now_sec() - t3) * 1000.0; ncomp++; if (d > worst || ncomp == 1) worst = d > worst ? d : worst; } }
            }
        }
        pthread_mutex_unlock(&g_es_mu);
        if (getenv("KATANA_DOCS_DEBUG")) fprintf(stderr, "[docs] ms: read+lex %.0f, load %.0f, vectors %.0f (budget %.0f, worst passage %.0f); %d of %d with a vector, %d computed now\n", (t2 - T0) * 1000.0 - loadms, loadms, (now_sec() - t2) * 1000.0, budget, worst, got, no, ncomp);
        if (got >= 0) { vecon = 1; nvtry = no; nvec = got; if (got < no) ud_warm_start(tx, ti, no < UD_WARMMAX ? no : UD_WARMMAX); }
        free(tb); free(tx); free(ti); free(ord); free(seen);
    }
    /* o cosseno do embedder tem um piso alto (texto sem relacao fica perto de 0,6): o limiar e relativo, a mediana dos pedacos + 0,04, nunca
       abaixo de KATANA_DOCS_COS (padrao 0,42). Calibrado na pasta do teste tools/tooltest/docs.sh (relacionados 0,72 a 0,86; sem relacao 0,49 a 0,67). */
    const char *cm = getenv("KATANA_DOCS_COS");
    float cmin = cm && atof(cm) > 0 ? (float)atof(cm) : 0.42f, cmed = 2.0f;
    if (nvec >= 3) {
        float *m = (float *)malloc(sizeof(float) * (size_t)nvec); int k = 0;
        for (int i = 0; i < nc; i++) if (cs[i] > -1.5f) m[k++] = cs[i];
        for (int a = 1; a < k; a++) { const float x = m[a]; int b = a; while (b > 0 && m[b - 1] > x) { m[b] = m[b - 1]; b--; } m[b] = x; }
        cmed = m[k / 2]; if (cmed + 0.04f > cmin) cmin = cmed + 0.04f;
        free(m);
    }
    int *vord = (int *)malloc(sizeof(int) * (size_t)(nc + 1)); int nv = 0;
    for (int i = 0; i < nc; i++) if (cs[i] >= cmin) vord[nv++] = i;
    for (int a = 1; a < nv; a++) { const int x = vord[a]; int b = a; while (b > 0 && cs[vord[b - 1]] < cs[x]) { vord[b] = vord[b - 1]; b--; } vord[b] = x; }
    if (getenv("KATANA_DOCS_DEBUG")) for (int i = 0; i < nc; i++) fprintf(stderr, "[docs] lex %5.2f cov %d cos %6.3f  %s:%d  %.60s\n", lex[i], cov[i], (double)cs[i], L.p[C[i].file], C[i].l0, C[i].text);
    /* ---- fusao (RRF) e reordenacao barata ---- */
    int *lr = (int *)calloc((size_t)nc + 1, sizeof(int)), *vr = (int *)calloc((size_t)nc + 1, sizeof(int));
    for (int a = 0; a < nl; a++) lr[lord[a]] = a + 1;
    for (int a = 0; a < nv; a++) vr[vord[a]] = a + 1;
    double *fu = (double *)calloc((size_t)nc + 1, sizeof(double)); int *ford = (int *)malloc(sizeof(int) * (size_t)(nc + 1)); int nf = 0;
    for (int i = 0; i < nc; i++) {
        if (!lr[i] && !vr[i]) continue;
        /* RRF ponderado: a lista de palavras pesa 0,5 a 1 conforme a parte dos termos da pergunta que o pedaco cobre (um termo solto de
           quatro nao empata com o primeiro dos vetores); a dos vetores pesa 1 */
        const double wl = 0.5 + 0.5 * cov[i] / Q.nq;
        double s = (lr[i] ? wl / (UD_RRFK + lr[i]) : 0) + (vr[i] ? 1.0 / (UD_RRFK + vr[i]) : 0);
        s += 0.002 * cov[i] / Q.nq;                   /* cobertura dos termos */
        if (lr[i] && vr[i]) s += 0.002;               /* as duas listas concordam */
        fu[i] = s; ford[nf++] = i;
    }
    for (int a = 1; a < nf; a++) { const int x = ford[a]; int b = a; while (b > 0 && fu[ford[b - 1]] < fu[x]) { ford[b] = ford[b - 1]; b--; } ford[b] = x; }
    /* ---- nos ---- */
    const int lim = q->limit > 0 ? q->limit : 5;
    for (int a = 0; a < nf && a < lim; a++) {
        const int i = ford[a]; const UdChunk *c = &C[i]; const UdFile *f = &F[c->file];
        if (a > 0 && fu[i] < fu[ford[0]] * 0.55) break;      /* bem abaixo do primeiro: so ruido */
        /* a linha citada: a do pedaco com mais termos (empate: a primeira) */
        int best = c->l0, bm = -1;
        for (int l = c->l0; l <= c->l1; l++) {
            char t[700]; ud_line(f->clean, f->cl, f->nl, l, t, sizeof t); UdTf tt; memset(&tt, 0, sizeof tt); tt.q = qw; tt.nq = Q.nq; ud_words(t, 1, ud_tf_word, &tt);
            int m = 0; for (int k = 0; k < Q.nq; k++) if (!ign[k] && tt.tf[k] > 0) m++;
            if (m > bm) { bm = m; best = l; }
        }
        UioeNode *nd = ur_node(r); if (!nd) break;
        nd->kind = UN_DOCLINE; snprintf(nd->path, sizeof nd->path, "%s", L.p[c->file]); nd->line0 = nd->line1 = best;
        snprintf(nd->cls, sizeof nd->cls, "passage"); snprintf(nd->name, sizeof nd->name, "%.99s", c->head);
        if (c->l1 > c->l0) snprintf(nd->sig, sizeof nd->sig, "lines %d-%d", c->l0, c->l1); else snprintf(nd->sig, sizeof nd->sig, "line %d", c->l0);
        ud_vkey(f, best, nd->vkey, sizeof nd->vkey);
        {   /* o texto mostrado: as linhas do pedaco juntas (o trecho e seus vizinhos), a partir da citada se as anteriores nao couberem */
            char t[700], t2[200]; size_t o = 0; int from = c->l0, at = 0;
            for (int l = c->l0; l < best; l++) { ud_line(f->clean, f->cl, f->nl, l, t, sizeof t); at += (int)strlen(t) + 1; }
            if (at > 90) from = best;
            t2[0] = 0;
            for (int l = from; l <= c->l1 && o + 2 < sizeof t2; l++) { ud_line(f->clean, f->cl, f->nl, l, t, sizeof t); o += (size_t)snprintf(t2 + o, sizeof t2 - o, "%s%s", o ? " " : "", t); }
            if (o >= sizeof t2) { size_t n = sizeof t2 - 1; while (n > 0 && (unsigned char)t2[n - 1] >= 0x80) n--; t2[n] = 0; }
            uioe_mask_line(t2); ur_set_text(nd, t2);
        }
        const int strong = cov[i] >= 2 || cs[i] >= cmin + 0.04f || (lr[i] && vr[i]) || (vr[i] == 1 && cs[i] >= cmed + 0.05f);      /* o primeiro dos vetores, claramente acima da mediana, basta */
        nd->conf = a == 0 && strong ? 74 : strong ? 66 : 58; nd->tier = a == 0 && strong ? 2 : 3; nd->step = 1; nd->relevance = 60 - 8 * a;
        char vs[60] = ""; if (vr[i]) snprintf(vs, sizeof vs, "vectors rank %d (cosine %.2f)", vr[i], (double)cs[i]); else snprintf(vs, sizeof vs, "%s", vecon ? "not near by vectors" : "vectors off");
        char ls[40] = ""; if (lr[i]) snprintf(ls, sizeof ls, "words rank %d (%d term%s)", lr[i], cov[i], cov[i] == 1 ? "" : "s"); else snprintf(ls, sizeof ls, "no word match");
        snprintf(nd->how, sizeof nd->how, "document passage: %s, %s, fused by reciprocal rank", ls, vs);
    }
    char vnote[200];
    if (vecon) snprintf(vnote, sizeof vnote, "vectors: %d of %d passage(s) embedded in time%s", nvec, nc, nvec < nvtry || nc > UD_VECMAX ? " (the cache fills on later questions)" : "");
    else snprintf(vnote, sizeof vnote, "vectors off (%s)", getenv("KATANA_EMBED") && !strcmp(getenv("KATANA_EMBED"), "0") ? "KATANA_EMBED=0" : "no embedding model");
    char dnote[160] = ""; size_t dl = 0;
    if (nunread) dl += (size_t)snprintf(dnote, sizeof dnote, "; %d PDF/office file(s) with no readable text (encrypted, scanned or damaged)", nunread);
    if (nlate) snprintf(dnote + dl, sizeof dnote - dl, "; %d PDF/office file(s) not read in time (the next question has more of them)", nlate);
    snprintf(r->limits, sizeof r->limits, "%d document(s), %d passage(s) (markdown, text, HTML, PDF and office files); words: BM25 with headings and file names; %s%s%s",
             nfile, nc, vnote, L.full ? "; the walk stopped at its limit" : "", dnote);
    r->total = nf; r->status = r->nnode ? (L.full ? UR_PARTIAL : UR_OK) : UR_EMPTY;
    if (!r->nnode) snprintf(r->notfound, sizeof r->notfound, "no passage matches the question (%d document(s), %d passage(s) read)", nfile, nc);
    for (int i = 0; i < nc; i++) free(C[i].text);
    for (int i = 0; i < L.n; i++) { if (F[i].clean != F[i].raw) free(F[i].clean); free(F[i].raw); if (F[i].cl != F[i].rl) free(F[i].cl); free(F[i].rl); }
    free(C); free(F); free(tf); free(len); free(lex); free(cov); free(lord); free(cs); free(vord); free(lr); free(vr); free(fu); free(ford); uf_free(&L);
    return r->status;
}
#else
static int cf_docs(UioeCtx *cx, const UioeCall *q, UioeResult *r) { (void)cx; (void)q; return cf_unavail(r, "docs.search"); }
#endif
