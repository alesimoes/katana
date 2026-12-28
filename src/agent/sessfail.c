/* katana agentlog, falhas de conversa: le as sessoes gravadas (.ksess, a lista inteira de mensagens) e aponta, sem modelo, os padroes
 * que ja quebraram sessoes reais, cada um com a sessao, o indice da mensagem (0 = primeira da conversa) e um trecho:
 *   read-repeat       chamada de leitura identica (mesma ferramenta e argumentos pela assinatura do laco, rp_call_sig) repetida num pedido
 *                     posterior da mesma conversa, sem escrita no meio que mude o que ela le;
 *   asked-known-fact  o modelo pede ao usuario um fato que ele ja deu (os fatos da ficha do pedido, reqcard.c: quantidade, endereco, caminho);
 *   plan-restart      lista do TodoWrite reescrita num pedido novo com passos ja feitos de volta a pendentes;
 *   no-text-answer    pedido que terminou sem resposta em texto (a ultima fala do modelo so tem chamadas, ou nenhuma fala);
 *   write-repeat      Edit/Write identico repetido na conversa.
 * Saida: tabela por sessao, ou uma linha JSON por achado (--json), semente de familia do curriculo. */

typedef struct { char role; char *s; } SfMsg;
typedef struct { const char *pat; const char *sess; int msg, req; char tool[48]; char ex[260]; char *args; } SfHit;
typedef struct { char name[64]; char *args; uint64_t sig; } SfCall;
typedef struct { uint64_t sig; int msg, req, n; char name[48], key[200]; } SfSeen;
static SfHit *g_sf_hit; static int g_sf_nh, g_sf_ch;

static int sf_rd(FILE *f, void *p, size_t n) { return fread(p, 1, n, f) == n; }
static int sf_skip_msgs(FILE *f) {
    int32_t n;
    if (!sf_rd(f, &n, 4) || n < 0 || n > 1000000) return 0;
    for (int i = 0; i < n; i++) { int32_t l; if (fgetc(f) == EOF || !sf_rd(f, &l, 4) || l < 0 || l >= (1 << 28) || fseek(f, l, SEEK_CUR) != 0) return 0; }
    return 1;
}
/* a conversa inteira gravada na sessao (a segunda lista de mensagens: a primeira e a compacta do cache) */
static int sf_load(const char *path, SfMsg **out, int *nout) {
    *out = NULL; *nout = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint64_t mg = 0, fp = 0; int64_t t = 0; int32_t nl = 0, ne = 0, nid = 0, n = 0;
    int ok = sf_rd(f, &mg, 8) && mg == SESS_MAGIC && sf_rd(f, &fp, 8) && sf_rd(f, &t, 8) && sf_rd(f, &nl, 4) && sf_rd(f, &ne, 4)
             && nl >= 0 && ne >= 0 && (size_t)nl * ne < (1u << 24) && fseek(f, (long)nl * ne * 4, SEEK_CUR) == 0 && sf_skip_msgs(f)
             && sf_rd(f, &nid, 4) && nid >= 0 && nid < (1 << 24) && fseek(f, (long)nid * 4, SEEK_CUR) == 0
             && sf_rd(f, &n, 4) && n >= 0 && n <= 1000000;
    SfMsg *v = ok ? xalloc((size_t)n + 1, sizeof *v) : NULL;
    int got = 0;
    while (ok && got < n) {
        const int r = fgetc(f); int32_t l = 0;
        if (r == EOF || !sf_rd(f, &l, 4) || l < 0 || l >= (1 << 28)) { ok = 0; break; }
        char *s = malloc((size_t)l + 1);
        if (!s || !sf_rd(f, s, (size_t)l)) { free(s); ok = 0; break; }
        s[l] = 0; v[got].role = (char)r; v[got].s = s; got++;
    }
    fclose(f);
    if (!ok) { for (int i = 0; i < got; i++) free(v[i].s); free(v); return 0; }
    *out = v; *nout = n;
    return 1;
}
/* texto numa linha so (espacos juntos), ate cap-1 bytes sem cortar caractere; "..." quando corta */
static void sf_flat(char *o, size_t cap, const char *s, size_t n) {
    size_t k = 0; int sp = 0;
    for (size_t i = 0; i < n && s[i]; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (isspace(c)) { sp = k > 0; continue; }
        if (sp) { if (k + 1 >= cap) break; o[k++] = ' '; sp = 0; }
        if (k + 1 >= cap) break;
        o[k++] = (char)c;
    }
    if (k + 1 >= cap && cap > 8) { k = cap - 4; while (k && ((unsigned char)o[k] & 0xC0) == 0x80) k--; memcpy(o + k, "...", 3); k += 3; }
    o[k] = 0;
}
static void sf_add(const char *pat, const char *sess, int msg, int req, const char *tool, const char *args, const char *fmt, ...) {
    if (g_sf_nh == g_sf_ch) { g_sf_ch = g_sf_ch ? 2 * g_sf_ch : 64; g_sf_hit = realloc(g_sf_hit, sizeof(SfHit) * (size_t)g_sf_ch); }
    SfHit *h = &g_sf_hit[g_sf_nh++];
    memset(h, 0, sizeof *h);
    h->pat = pat; h->sess = sess; h->msg = msg; h->req = req;
    snprintf(h->tool, sizeof h->tool, "%s", tool ? tool : "");
    h->args = args ? strdup(args) : NULL;
    char t[1200];
    va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    sf_flat(h->ex, sizeof h->ex, t, strlen(t));
}
/* comeco do que o modelo disse depois do raciocinio */
static const char *sf_after_think(const char *s) {
    const char *e = strstr(s, "</think>");
    if (e) return e + 8;
    e = strstr(s, "<channel|>");
    return e ? e + 10 : s;
}
/* chamadas da fala do modelo, nos tres formatos (XML, GLM, nativo do Gemma 4) e em JSON: nome, argumentos em JSON e a assinatura */
static int sf_calls(const char *s, SfCall *c, int cap) {
    const char *scan = sf_after_think(s);
    const int g4 = strstr(scan, "<|tool_call>") != NULL;
    const char *ot = g4 ? "<|tool_call>" : "<tool_call>", *ct = g4 ? "<tool_call|>" : "</tool_call>";
    static char xjs[98304];
    int n = 0;
    for (const char *tc = strstr(scan, ot); tc && n < cap; tc = strstr(tc + 1, ot)) {
        const char *end = strstr(tc, ct);
        if (!end) end = tc + strlen(tc);
        char name[64] = "";
        const char *a = NULL, *ae = NULL;
        if (g4 ? g4_call_parse(tc, end, name, sizeof name, xjs, sizeof xjs)
               : (glm_call_parse(tc, end, name, sizeof name, xjs, sizeof xjs) || tool_xml_parse(tc, end, name, sizeof name, xjs, sizeof xjs))) {
            a = strchr(xjs, '{'); ae = a ? a + strlen(a) : NULL;
        } else {
            if (!json_str(tc, end, "name", name, sizeof name)) continue;
            const char *ar = strstr(tc, "\"arguments\"");
            if (ar && ar < end && (a = strchr(ar, '{')) && a < end) { ae = gs_skipv(a); if (!ae || ae > end) a = NULL; }
            else a = NULL;
        }
        if (!name[0]) continue;
        snprintf(c[n].name, sizeof c[n].name, "%s", name);
        if (a && ae > a) { c[n].args = malloc((size_t)(ae - a) + 1); memcpy(c[n].args, a, (size_t)(ae - a)); c[n].args[ae - a] = 0; }
        else c[n].args = strdup("{}");
        c[n].sig = rp_call_sig(name, c[n].args, c[n].args + strlen(c[n].args));
        n++;
    }
    return n;
}
/* o texto da fala (sem raciocinio e sem as chamadas), aparado */
static void sf_text(const char *s, char *o, size_t cap) {
    const char *p = sf_after_think(s);
    const char *c1 = strstr(p, "<tool_call>"), *c2 = strstr(p, "<|tool_call>");
    const char *q = c1 && (!c2 || c1 < c2) ? c1 : c2;
    size_t n = q ? (size_t)(q - p) : strlen(p);
    while (n && isspace((unsigned char)*p)) { p++; n--; }
    while (n && isspace((unsigned char)p[n - 1])) n--;
    if (n > cap - 1) n = cap - 1;
    memcpy(o, p, n); o[n] = 0;
}
/* o k-esimo resultado da mensagem de resultados t, sem o cabecalho, em o (cap) */
static int sf_res(const char *t, int k, char *o, size_t cap) {
    o[0] = 0;
    const char *q = t;
    for (int i = 0; ; i++) { q = strstr(q, "[resultado da ferramenta "); if (!q) return 0; if (i == k) break; q += 25; }
    const char *b = strchr(q, '\n');
    if (!b) return 0;
    b++;
    const char *e = strstr(b, "\n[fim do resultado da ferramenta");
    size_t n = e ? (size_t)(e - b) : strlen(b);
    if (n > cap - 1) n = cap - 1;
    memcpy(o, b, n); o[n] = 0;
    return 1;
}
/* assunto da chamada (o mesmo que ah_call_key le) */
static void sf_key(const char *args, char *key, size_t cap) {
    static const char *const P[] = {"file_path", "command", "pattern", "path", "url", "query", NULL};
    key[0] = 0;
    for (int i = 0; P[i] && !key[0]; i++) json_str(args, args + strlen(args), P[i], key, cap);
    if (!key[0]) snprintf(key, cap, "%s", args);
}
/* valor inteiro de uma chave (numero ou texto com numero); -1 sem a chave */
static long sf_int(const char *args, const char *k) {
    char pat[64]; snprintf(pat, sizeof pat, "\"%s\"", k);
    const char *q = strstr(args, pat);
    if (!q) return -1;
    q += strlen(pat);
    while (*q == ' ' || *q == ':' || *q == '"' || *q == '\n') q++;
    return isdigit((unsigned char)*q) ? atol(q) : -1;
}
static int sf_is_edit(const char *n) { return !strcmp(n, "Edit") || !strcmp(n, "Write") || !strcmp(n, "MultiEdit") || !strcmp(n, "NotebookEdit") || !strcmp(n, "CodeGen"); }
static int sf_is_web(const char *n) { return !strcmp(n, "WebFetch") || !strcmp(n, "WebSearch"); }
static int sf_same_path(const char *a, const char *b) {
    if (!a[0] || !b[0]) return 0;
    if (!strcmp(a, b)) return 1;
    const size_t la = strlen(a), lb = strlen(b);      /* relativo contra absoluto: um termina com o outro depois de uma barra */
    if (la > lb) return a[la - lb - 1] == '/' && !strcmp(a + la - lb, b);
    if (lb > la) return b[lb - la - 1] == '/' && !strcmp(b + lb - la, a);
    return 0;
}

/* ---- pedido de fato ja dado ---- */
static int sf_has(const char *lo, const char *const *W) {
    for (int i = 0; W[i]; i++) {
        const size_t l = strlen(W[i]);
        for (const char *p = strstr(lo, W[i]); p; p = strstr(p + 1, W[i]))
            if ((p == lo || !rk_alpha((unsigned char)p[-1])) && (W[i][l - 1] == ' ' || !rk_alpha((unsigned char)p[l]))) return 1;
    }
    return 0;
}
static void sf_lower(char *o, size_t cap, const char *s, size_t n) {
    size_t k = 0;
    for (size_t i = 0; i < n && s[i] && k + 1 < cap; i++) o[k++] = (char)tolower((unsigned char)s[i]);
    o[k] = 0;
}
/* palavras que dizem do que e a quantidade: as do proprio fato e ate duas depois dele na mensagem do usuario (para na pontuacao) */
static void sf_ctx(const char *user, const char *fact, char *o, size_t cap) {
    static const char *const S[] = {"estou", "usando", "tomar", "tomo", "tomando", "comecei", "semana", "semanas", "minha", "meus", "minhas",
        "preciso", "para", "esse", "essa", "este", "esta", "isso", "using", "take", "taking", "about", "week", "with", "have", "dias", "vezes", NULL};
    o[0] = 0;
    size_t ol = 0;
    const char *at = strstr(user, fact);
    const char *p = fact, *pe = fact + strlen(fact);
    int after = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) { if (!at) break; p = at + strlen(fact); pe = p + strlen(p); }
        while (p < pe) {
            while (p < pe && !rk_alpha((unsigned char)*p)) { if (pass == 1 && strchr(",.;:!?\n()", *p)) { p = pe; break; } if (pass == 1 && isdigit((unsigned char)*p)) { p = pe; break; } p++; }
            const char *w = p;
            while (p < pe && rk_alpha((unsigned char)*p)) p++;
            if (p == w) break;
            if (pass == 1 && ++after > 2) break;
            char lw[64]; sf_lower(lw, sizeof lw, w, (size_t)(p - w));
            int stop = strlen(lw) < 4;
            for (int i = 0; S[i] && !stop; i++) if (!strcmp(lw, S[i])) stop = 1;
            if (!stop && ol + strlen(lw) + 2 < cap) ol += (size_t)snprintf(o + ol, cap - ol, "%s\n", lw);
        }
    }
}
/* a fala do modelo pede ao usuario um fato que uma mensagem anterior dele ja deu? Uma frase de pedido com a palavra do tipo do fato
   (dose, link, caminho) e, na quantidade, uma palavra do assunto dela em algum lugar da fala */
static void sf_asked(const char *sess, int msg, int req, const char *text, char **uclean, const int *umap) {
    static const char *const ASK[] = {"me diga", "me diz", "me informe", "me informa", "me passe", "me passa", "me mande", "me manda", "me envie",
        "informe", "qual", "quais", "quanto", "quantos", "quantas", "onde", "pode me dizer", "preciso saber", "preciso que voce me", "preciso que voc\xc3\xaa me",
        "tell me", "let me know", "send me", "share", "what is", "what's", "which", "how much", "how many", "where", NULL};
    static const char *const QW[] = {"dose", "doses", "dosagem", "quantidade", "quanto", "quantos", "quantas", "how much", "how many", "dosage", "amount", "quantity", NULL};
    static const char *const UW[] = {"link", "url", "endereco", "endere\xc3\xa7o", "site", "address", "page", "pagina", "p\xc3\xa1gina", NULL};
    static const char *const PW[] = {"caminho", "path", "pasta", "folder", "diretorio", "diret\xc3\xb3rio", "directory", NULL};
    static char all[16384]; sf_lower(all, sizeof all, text, strlen(text));
    char given[600] = ""; size_t gl = 0; char ask[300] = "";
    for (const char *p = text; *p; ) {
        size_t l = rk_sent(p); if (p[l] == '?' || p[l] == '!' || p[l] == '.') l++;
        char lo[1200]; sf_lower(lo, sizeof lo, p, l);
        if (sf_has(lo, ASK)) {
            const int q = sf_has(lo, QW), u = sf_has(lo, UW), pt = sf_has(lo, PW);
            for (int i = 0; i < g_rk_nit; i++) {
                const RkItem *it = &g_rk_it[i];
                if (it->kind == RK_ASK || it->msg < 1 || !((it->kind == RK_QTY && q) || (it->kind == RK_URL && u) || (it->kind == RK_PATH && pt))) continue;
                char cx[400] = "";
                int hit = it->kind != RK_QTY;
                if (it->kind == RK_QTY) {
                    sf_ctx(uclean[umap[it->msg]], it->text, cx, sizeof cx);
                    for (char *w = cx; *w && !hit; ) {
                        char *nl = strchr(w, '\n'); *nl = 0;
                        const char *W[2] = {w, NULL};
                        if (sf_has(all, W)) hit = 1;
                        *nl = '\n'; w = nl + 1;
                    }
                }
                if (!hit) continue;
                char lf[160], ex[200] = ""; size_t el = 0;      /* no trecho, so as palavras que o fato nao tem */
                sf_lower(lf, sizeof lf, it->text, strlen(it->text));
                for (char *w = cx; *w; ) {
                    char *nl = strchr(w, '\n'); *nl = 0;
                    const char *W[2] = {w, NULL};
                    if (!sf_has(lf, W) && el + strlen(w) + 2 < sizeof ex) el += (size_t)snprintf(ex + el, sizeof ex - el, " %s", w);
                    w = nl + 1;
                }
                char t[300]; snprintf(t, sizeof t, "%s%s%s (msg %d)", gl ? "; " : "", it->text, ex, umap[it->msg]);
                if (strstr(given, it->text)) continue;
                if (gl + strlen(t) + 1 < sizeof given) { memcpy(given + gl, t, strlen(t) + 1); gl += strlen(t); }
                if (!ask[0]) sf_flat(ask, sizeof ask, p, l);
            }
        }
        p += l; while (*p && (strchr(".!?\n", *p) || isspace((unsigned char)*p))) p++;
    }
    if (given[0]) sf_add("asked-known-fact", sess, msg, req, "", NULL, "\"%s\" | user already gave: %s", ask, given);
}

/* ---- passos do plano (TodoWrite) ---- */
#define SF_STEPS 64
static int sf_todo_parse(const char *args, char st[][160], char *dn) {
    static char buf[32768];
    int n = 0;
    if (json_str(args, args + strlen(args), "todos", buf, sizeof buf)) {      /* texto: um passo por linha, lido como o TodoWrite le (tasks.c) */
        static CtTask t[CT_TASK_MAX]; char err[300];
        const int k = ct_todo_lines(buf, t, err, sizeof err);
        for (int i = 0; i < k && n < SF_STEPS; i++, n++) { sf_lower(st[n], 160, t[i].subject, strlen(t[i].subject)); dn[n] = (char)(t[i].st == 2); }
        return n;
    }
    const char *end = args + strlen(args);      /* lista de objetos {content, status} */
    for (const char *q = strstr(args, "\"content\""); q && n < SF_STEPS; q = strstr(q + 9, "\"content\"")) {
        char c[160] = "", s[32] = "";
        json_str(q, end, "content", c, sizeof c);
        const char *nx = strstr(q + 9, "\"content\"");
        json_str(q, nx ? nx : end, "status", s, sizeof s);
        if (!c[0]) continue;
        sf_lower(st[n], 160, c, strlen(c)); dn[n] = (char)!strcmp(s, "completed"); n++;
    }
    return n;
}

/* uma sessao: acha os padroes e guarda os achados */
static void sf_session(const char *path, int quiet) {
    SfMsg *m; int n;
    if (!sf_load(path, &m, &n)) { if (!quiet) fprintf(stderr, "agentlog: %s is not a readable katana session\n", path); return; }
    char *sp = strdup(path);
    rcard_reset();
    char **uclean = xalloc((size_t)n + 1, sizeof(char *));
    int *umap = xalloc((size_t)n + 2, sizeof(int));
    static SfSeen ro[512], wr[512]; int nro = 0, nwr = 0;
    static char st[SF_STEPS][160], nst[SF_STEPS][160]; static char sd[SF_STEPS], nd[SF_STEPS]; static int sreq[SF_STEPS], smsg[SF_STEPS];
    int ns = 0, req = 0, ureq_i = -1, last_a = -1;
    static char text[16384], res[8192], line[2000];
    SfCall cl[32];
    for (int i = 0; i <= n; i++) {
        if (i == n || m[i].role == 'u') {      /* fecha o pedido anterior: terminou com texto? */
            if (ureq_i >= 0) {
                char ux[160]; sf_flat(ux, sizeof ux, uclean[ureq_i], strlen(uclean[ureq_i]));
                if (last_a < 0) sf_add("no-text-answer", sp, ureq_i, req, "", NULL, "no reply to \"%s\"", ux);
                else {
                    sf_text(m[last_a].s, text, sizeof text);
                    const int nc = text[0] ? 0 : sf_calls(m[last_a].s, cl, 32);
                    const int asks = nc && (strstr(cl[nc - 1].name, "AskUser") || strstr(cl[nc - 1].name, "ao_usuario") || strstr(cl[nc - 1].name, "ask_user"));
                    if (!text[0] && !asks) {
                        char nm[200] = ""; size_t k = 0;
                        for (int c = 0; c < nc; c++) { if (k + strlen(cl[c].name) + 3 < sizeof nm) k += (size_t)snprintf(nm + k, sizeof nm - k, "%s%s", c ? ", " : "", cl[c].name); }
                        sf_add("no-text-answer", sp, last_a, req, nc ? cl[nc - 1].name : "", nc ? cl[nc - 1].args : NULL, "request \"%s\" ended with calls only (%s)", ux, nc ? nm : "empty reply");
                    }
                    for (int c = 0; c < nc; c++) free(cl[c].args);
                }
            }
            if (i == n) break;
            req++; ureq_i = i; last_a = -1;
            const char *u = m[i].s; const char *cut = strstr(u, "\n[katana:");
            size_t ul = cut ? (size_t)(cut - u) : strlen(u);
            if (!strncmp(u, "[katana:", 8)) ul = 0;
            uclean[i] = malloc(ul + 1); memcpy(uclean[i], u, ul); uclean[i][ul] = 0;
            rcard_user(uclean[i], line, sizeof line);
            if (g_rk_msgs <= n) umap[g_rk_msgs] = i;
            continue;
        }
        if (m[i].role != 'a') continue;
        last_a = i;
        const char *tr = i + 1 < n && m[i + 1].role == 't' ? m[i + 1].s : NULL;
        const int nc = sf_calls(m[i].s, cl, 32);
        for (int c = 0; c < nc; c++) {
            const char *name = cl[c].name, *args = cl[c].args;
            const int failed = tr && sf_res(tr, c, res, sizeof res) ? rp_failed(res) : 0;
            char key[200]; sf_key(args, key, sizeof key);
            if (rr_covered(name) && strcmp(name, "Agent")) {      /* leitura */
                int e = -1;
                for (int k = 0; k < nro; k++) if (ro[k].sig == cl[c].sig) { e = k; break; }
                if (e >= 0 && ro[e].req < req) {
                    ro[e].n++;
                    sf_add("read-repeat", sp, i, req, name, args, "%s (call %d; first at msg %d, request %d)", key, ro[e].n, ro[e].msg, ro[e].req);
                } else if (e < 0 && !failed && nro < 512) {
                    SfSeen *s = &ro[nro++]; s->sig = cl[c].sig; s->msg = i; s->req = req; s->n = 1;
                    snprintf(s->name, sizeof s->name, "%.47s", name); snprintf(s->key, sizeof s->key, "%.199s", key);
                }
            } else if (!strcmp(name, "TodoWrite")) {
                const int nn = strstr(args, "\"todos\"") ? sf_todo_parse(args, nst, nd) : -1;
                if (nn > 0) {
                    int back = 0, first = -1;
                    for (int j = 0; j < nn; j++) {
                        if (nd[j]) continue;
                        for (int o = 0; o < ns; o++) if (sd[o] && sreq[o] < req && !strcmp(st[o], nst[j])) { back++; if (first < 0) first = o; break; }
                    }
                    if (back) sf_add("plan-restart", sp, i, req, name, args, "%d finished step%s back to pending after a new message, e.g. \"%s\" (done at msg %d)",
                                     back, back > 1 ? "s" : "", st[first], smsg[first]);
                    ns = nn;
                    for (int j = 0; j < nn; j++) { memcpy(st[j], nst[j], 160); sd[j] = nd[j]; sreq[j] = req; smsg[j] = i; }
                }
                long d = sf_int(args, "done");
                if (d > ns) d = ns;
                for (int j = 0; j < d; j++) if (!sd[j]) { sd[j] = 1; sreq[j] = req; smsg[j] = i; }
            } else if (!loop_plan_readonly(name) && !rr_is_plan(name)) {      /* muda coisas */
                if (sf_is_edit(name)) {
                    int e = -1;
                    for (int k = 0; k < nwr; k++) if (wr[k].sig == cl[c].sig) { e = k; break; }
                    if (e >= 0) { wr[e].n++; sf_add("write-repeat", sp, i, req, name, args, "%s (call %d; first at msg %d)%s", key, wr[e].n, wr[e].msg, failed ? ", failed" : ""); }
                    else if (nwr < 512) { SfSeen *s = &wr[nwr++]; s->sig = cl[c].sig; s->msg = i; s->req = req; s->n = 1; snprintf(s->name, sizeof s->name, "%.47s", name); snprintf(s->key, sizeof s->key, "%.199s", key); }
                    if (!failed) for (int k = 0; k < nro; ) { if (!sf_is_web(ro[k].name) && (strcmp(ro[k].name, "Read") || sf_same_path(ro[k].key, key))) ro[k] = ro[--nro]; else k++; }
                } else for (int k = 0; k < nro; ) { if (!sf_is_web(ro[k].name)) ro[k] = ro[--nro]; else k++; }      /* comando ou subagente: so a web continua valendo */
            }
        }
        for (int c = 0; c < nc; c++) free(cl[c].args);
        sf_text(m[i].s, text, sizeof text);
        if (text[0] && req > 0) sf_asked(sp, i, req, text, uclean, umap);
    }
    for (int i = 0; i < n; i++) { free(m[i].s); free(uclean[i]); }
    free(m); free(uclean); free(umap);
}

static int sf_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
/* os .ksess de uma pasta (depth 1: tambem as subpastas, como ~/.katana/sessions/<pasta>/), so os mudados nos ultimos `days` dias */
static void sf_scan(const char *dir, int depth, double days, char ***v, int *n, int *cap) {
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (e->d_name[0] == '.') continue;
        char p[1400]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat s;
        if (stat(p, &s) != 0) continue;
        if (S_ISDIR(s.st_mode)) { if (depth > 0) sf_scan(p, depth - 1, days, v, n, cap); continue; }
        const size_t l = strlen(p);
        if (l < 6 || strcmp(p + l - 6, ".ksess")) continue;
        if (days > 0 && (double)(time(NULL) - s.st_mtime) > days * 86400.0) continue;
        if (*n == *cap) { *cap = *cap ? 2 * *cap : 64; *v = realloc(*v, sizeof(char *) * (size_t)*cap); }
        (*v)[(*n)++] = strdup(p);
    }
    closedir(d);
}
static void sf_free(void) {
    for (int i = 0; i < g_sf_nh; i++) free(g_sf_hit[i].args);
    free(g_sf_hit); g_sf_hit = NULL; g_sf_nh = g_sf_ch = 0;
}
static void sf_json_str(const char *s) { Buf b = {0}; js_escape(&b, s, strlen(s)); printf("\"%.*s\"", (int)b.n, b.p ? b.p : ""); free(b.p); }
/* analisa as sessoes e imprime os achados: tabela por sessao ou uma linha JSON por achado */
static void sf_report(char **paths, int np, int json) {
    qsort(paths, (size_t)np, sizeof(char *), sf_cmp);
    for (int i = 0; i < np; i++) sf_session(paths[i], json);
    if (json) {
        for (int i = 0; i < g_sf_nh; i++) {
            const SfHit *h = &g_sf_hit[i];
            printf("{\"pattern\": "); sf_json_str(h->pat);
            printf(", \"session\": "); sf_json_str(h->sess);
            printf(", \"message\": %d, \"request\": %d, \"tool\": ", h->msg, h->req); sf_json_str(h->tool);
            printf(", \"args\": %s, \"excerpt\": ", h->args ? h->args : "null"); sf_json_str(h->ex);
            printf("}\n");
        }
    } else {
        static const char *const PAT[] = {"read-repeat", "asked-known-fact", "plan-restart", "no-text-answer", "write-repeat", NULL};
        int ns = 0;
        for (int i = 0; i < g_sf_nh; i++) if (!i || g_sf_hit[i].sess != g_sf_hit[i - 1].sess) ns++;
        printf("conversation failures in %d session file%s (%d with findings):", np, np == 1 ? "" : "s", ns);
        for (int p = 0; PAT[p]; p++) { int c = 0; for (int i = 0; i < g_sf_nh; i++) c += !strcmp(g_sf_hit[i].pat, PAT[p]); printf("%s %s %d", p ? "," : "", PAT[p], c); }
        printf("\n");
        for (int i = 0; i < g_sf_nh; i++) {
            const SfHit *h = &g_sf_hit[i];
            if (!i || h->sess != g_sf_hit[i - 1].sess) printf("\n%s\n%5s %4s  %-17s %-12s %s\n", h->sess, "msg", "req", "pattern", "tool", "excerpt");
            printf("%5d %4d  %-17s %-12s %s\n", h->msg, h->req, h->pat, h->tool[0] ? h->tool : "-", h->ex);
        }
    }
    sf_free();
}
