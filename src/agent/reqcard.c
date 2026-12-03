/* ficha do pedido: os fatos que o usuario deu nesta conversa (enderecos, caminhos, quantidades com unidade) e trechos curtos do que ele
 * pediu, tirados do texto dele sem chamar o modelo. Quando chega uma mensagem nova numa conversa que ja tem mensagens do usuario, o laco
 * acrescenta uma linha com os fatos das mensagens ANTERIORES que a nova nao repete (clausula do bloco do UIOE, ou a nota KN_CARD sem
 * bloco), para o modelo nao pedir de novo o que o usuario ja disse. A ficha vai no estado do trabalho (evento 'K' de resume.c) e na
 * capsula do resumo da compactacao. Sem fato anterior novo, nada sai. */
enum { RK_URL = 1, RK_PATH, RK_QTY, RK_ASK };
typedef struct { unsigned char kind; char text[100], key[100]; int msg; } RkItem;
#define RK_MAX 32
static RkItem g_rk_it[RK_MAX];
static int g_rk_nit, g_rk_msgs;
static void rcard_reset(void) { g_rk_nit = 0; g_rk_msgs = 0; }
static int rk_alpha(unsigned char c) { return isalpha(c) || c >= 0x80; }
static int rk_lower_eq(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0; return 1; }
/* chave de uma quantidade: o numero com ponto e a unidade em minusculas, sem espacos ("2,5 mg" e "2.5mg" -> "2.5mg") */
static void rk_qkey(const char *a, size_t n, char *k, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < n && o + 1 < cap; i++) { const char c = a[i]; if (c == ' ') continue; k[o++] = c == ',' ? '.' : (char)tolower((unsigned char)c); }
    k[o] = 0;
}
/* quantidade em s+i: numero seguido de unidade conhecida; devolve o fim (0 = nao e quantidade) e o fim do numero+unidade em *ue */
static size_t rk_qty_at(const char *s, size_t i, size_t *ue) {
    static const char *const U[] = {"kcal", "mcg", "\xc2\xb5g", "mg", "kg", "ml", "iu", "ui", "cm", "mm", "km", "gb", "mb", "tb", "kb", "min", "anos", "years",
        "dias", "days", "semanas", "weeks", "meses", "months", "horas", "hours", "vezes", "times", "reais", "segundos", "seconds", "sec", "ms",
        "workers", "conexoes", "conex\xc3\xb5" "es", "connections", "threads", "linhas", "rows", "%", "g", "l", "m", "h", NULL};
    static const char *const R[] = {"/semana", "/week", "/dia", "/day", "/mes", "/month", "/h", " por semana", " por dia", " ao dia", " por mes", " per week", " per day", " a week", " a day", " semanais", " diarios", NULL};
    size_t j = i;
    if (!isdigit((unsigned char)s[j])) return 0;
    while (isdigit((unsigned char)s[j]) || ((s[j] == ',' || s[j] == '.') && isdigit((unsigned char)s[j + 1]))) j++;
    if (s[j] == ' ') j++;
    for (int u = 0; U[u]; u++) {
        const size_t ul = strlen(U[u]);
        if (!rk_lower_eq(s + j, U[u], ul) || (U[u][0] != '%' && rk_alpha((unsigned char)s[j + ul]))) continue;
        size_t e = j + ul; *ue = e;
        for (int r = 0; R[r]; r++) { const size_t rl = strlen(R[r]); if (rk_lower_eq(s + e, R[r], rl) && !rk_alpha((unsigned char)s[e + rl])) { e += rl; break; } }
        return e;
    }
    return 0;
}
static int rk_stop(const char *w, size_t n) {
    static const char *const S[] = {"com", "the", "and", "for", "por", "uso", "tomo", "take", "with", "para", "dos", "das", "are", "sou", "tenho", "have", "about", "cerca", NULL};
    for (int i = 0; S[i]; i++) if (strlen(S[i]) == n && rk_lower_eq(w, S[i], n)) return 1;
    return 0;
}
static int rk_has(unsigned char kind, const char *key) { for (int i = 0; i < g_rk_nit; i++) if (g_rk_it[i].kind == kind && !strcmp(g_rk_it[i].key, key)) return 1; return 0; }
static void rk_push(unsigned char kind, const char *text, size_t tn, const char *key, int msg) {
    if (!tn || rk_has(kind, key)) return;
    if (g_rk_nit == RK_MAX) { memmove(g_rk_it, g_rk_it + 1, sizeof(RkItem) * (RK_MAX - 1)); g_rk_nit--; }
    RkItem *it = &g_rk_it[g_rk_nit++];
    it->kind = kind; it->msg = msg;
    if (tn > sizeof it->text - 1) tn = sizeof it->text - 1;
    while (tn && ((unsigned char)text[tn] & 0xC0) == 0x80) tn--;      /* nao corta no meio de um caractere */
    memcpy(it->text, text, tn); it->text[tn] = 0;
    for (char *c = it->text; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\t' || *c == ';') *c = *c == ';' ? ',' : ' ';
    snprintf(it->key, sizeof it->key, "%s", key);
}
/* tira os fatos de um texto; com add=0 so poe as chaves em keys (uma por linha) para saber o que a mensagem nova ja repete */
static void rk_scan(const char *s, int msg, int add, char *keys, size_t kcap) {
    size_t kl = 0; if (keys && kcap) keys[0] = 0;
#define RK_KEY(K) do { if (keys && kl + strlen(K) + 2 < kcap) { kl += (size_t)snprintf(keys + kl, kcap - kl, "%s\n", K); } } while (0)
    const size_t n = strlen(s);
    for (size_t i = 0; i < n; ) {
        const int bow = i == 0 || isspace((unsigned char)s[i - 1]) || strchr("([<\"'", s[i - 1]);
        if (bow && (!strncmp(s + i, "http://", 7) || !strncmp(s + i, "https://", 8))) {
            size_t e = i; while (e < n && !isspace((unsigned char)s[e]) && !strchr(")]>\"'", s[e])) e++;
            size_t t = e; while (t > i && strchr(".,;:!?", s[t - 1])) t--;
            char k[100]; snprintf(k, sizeof k, "%.*s", (int)(t - i), s + i);
            if (add) rk_push(RK_URL, s + i, t - i, k, msg);
            RK_KEY(k);
            i = e; continue;
        }
        if (bow && (s[i] == '/' || (s[i] == '~' && s[i + 1] == '/') || (s[i] == '.' && (s[i + 1] == '/' || (s[i + 1] == '.' && s[i + 2] == '/'))) ||
                    (isalpha((unsigned char)s[i]) && s[i + 1] == ':' && s[i + 2] == '\\'))) {
            size_t e = i; while (e < n && !isspace((unsigned char)s[e]) && !strchr(")]>\"'`,", s[e])) e++;
            size_t t = e; while (t > i && strchr(".;:!?", s[t - 1])) t--;
            if (t - i >= 3) { char k[100]; snprintf(k, sizeof k, "%.*s", (int)(t - i), s + i); if (add) rk_push(RK_PATH, s + i, t - i, k, msg); RK_KEY(k); }
            i = e; continue;
        }
        if (bow && s[i] == '`') {      /* nome entre crases: funcao, variavel, arquivo */
            const char *q = strchr(s + i + 1, '`');
            if (q && q - (s + i) - 1 >= 2 && q - (s + i) - 1 <= 60 && !memchr(s + i + 1, '\n', (size_t)(q - (s + i) - 1))) {
                char k[100]; snprintf(k, sizeof k, "%.*s", (int)(q - (s + i) + 1), s + i);
                if (add) rk_push(RK_PATH, s + i, (size_t)(q - (s + i) + 1), k, msg);
                RK_KEY(k);
                i = (size_t)(q - s) + 1; continue;
            }
        }
        if (bow && (isalnum((unsigned char)s[i]) || s[i] == '_')) {      /* caminho relativo (src/a.py) ou arquivo com extensao (settings.conf) */
            size_t e = i; int sl = 0, dot = 0, alpha = 0;
            while (e < n && !isspace((unsigned char)s[e]) && !strchr(")]>\"'`,;", s[e])) { if (s[e] == '/') sl = 1; if (s[e] == '.') dot = 1; if (isalpha((unsigned char)s[e])) alpha = 1; e++; }
            size_t t = e; while (t > i && strchr(".:!?", s[t - 1])) t--;
            const char *ld = NULL; for (size_t j = i; j < t; j++) if (s[j] == '.') ld = s + j;
            int ext = ld && t - (size_t)(ld - s) - 1 >= 1 && t - (size_t)(ld - s) - 1 <= 5;
            for (const char *x = ld ? ld + 1 : NULL; x && x < s + t; x++) if (!isalnum((unsigned char)*x)) ext = 0;
            if (ext && ld && isdigit((unsigned char)ld[1])) ext = 0;      /* 2.5, 1.6: numero */
            if (alpha && t - i >= 4 && ((sl && s[i] != '/' && memchr(s + i, '/', t - i) != s + t - 1) || (dot && ext && !sl))) {
                char k[100]; snprintf(k, sizeof k, "%.*s", (int)(t - i), s + i);
                if (add) rk_push(RK_PATH, s + i, t - i, k, msg);
                RK_KEY(k);
                i = e; continue;
            }
        }
        if (isdigit((unsigned char)s[i]) && (i == 0 || (!rk_alpha((unsigned char)s[i - 1]) && !isdigit((unsigned char)s[i - 1]) && s[i - 1] != '.' && s[i - 1] != ','))) {
            size_t ue = 0; const size_t e = rk_qty_at(s, i, &ue);
            if (e) {
                char k[100]; rk_qkey(s + i, ue - i, k, sizeof k);
                if (add) {      /* a palavra antes do numero da o sentido ("Venvanse 70 mg") */
                    size_t a = i; while (a > 0 && s[a - 1] == ' ') a--;
                    size_t w = a; while (w > 0 && rk_alpha((unsigned char)s[w - 1])) w--;
                    const size_t st = (a - w >= 3 && !rk_stop(s + w, a - w)) ? w : i;
                    rk_push(RK_QTY, s + st, e - st, k, msg);
                }
                RK_KEY(k);
                i = e; continue;
            }
            while (i < n && (isdigit((unsigned char)s[i]) || s[i] == ',' || s[i] == '.')) i++;
            continue;
        }
        i++;
    }
#undef RK_KEY
}
/* fim da frase: ponto, ! ou ? seguido de espaco ou do fim (o ponto de um endereco nao corta), ou fim de linha */
static size_t rk_sent(const char *p) {
    size_t l = 0;
    for (; p[l] && p[l] != '\n'; l++) if (strchr(".!?", p[l]) && (!p[l + 1] || isspace((unsigned char)p[l + 1]))) break;
    return l;
}
/* palavra de pedido no comeco de uma palavra da frase lo (minusculas): pergunta, verbo de pedido ou de acao */
static int rk_marked(const char *lo) {
    static const char *const M[] = {"quero", "queria", "preciso", "gostaria", "pode", "poderia", "fa\xc3\xa7", "faca", "faz", "fazer", "monte", "montar", "monta", "crie", "criar", "cria",
        "me ajud", "me d", "me cita", "me mostr", "plano", "acrescent", "adicion", "corrig", "consert", "troc", "mud", "mostr", "ach", "procur", "verific", "confer", "rod", "remov",
        "apag", "explic", "manda", "envi", "imprim", "export", "cancel", "abr", "compar", "sobe", "copi", "renomei", "configur", "instal", "escrev", "le ", "leia", "ve ", "veja",
        "quanto", "quantos", "quantas", "qual", "quais", "onde", "como", "o que", "por que", "want", "need", "please", "can you", "could you", "would you", "make", "create", "help",
        "write", "build", "plan", "add", "fix", "rename", "show", "find", "check", "list", "run", "remove", "delete", "update", "change", "explain", "tell", "give", "send", "print",
        "export", "report", "cancel", "set up", "look", "read", "open", "compare", "install", "use", "audit", "what", "where", "how", "which", "who", "why", "when", "is there", NULL};
    if (strchr(lo, '?')) return 1;
    for (const char *w = lo; *w; w++) {
        if (w != lo && rk_alpha((unsigned char)w[-1])) continue;
        for (int i = 0; M[i]; i++) { const size_t l = strlen(M[i]); if (!strncmp(w, M[i], l) && (M[i][l - 1] == ' ' || !rk_alpha((unsigned char)w[l]) || l >= 4)) return 1; }
    }
    return 0;
}
/* linha colada de saida de programa (falha de teste, erro, pilha): nao e o pedido */
static int rk_pasted(const char *p) {
    static const char *const P[] = {"FAIL", "ERROR", "Error", "Traceback", "PASS", "File \"", "  ", "\t", "at ", "E ", "> ", "$ ", "panic:", "warning:", "error:", NULL};
    for (int i = 0; P[i]; i++) if (!strncmp(p, P[i], strlen(P[i]))) return 1;
    return 0;
}
/* o pedido do usuario: as frases com cara de pedido, na ordem, ate 88 bytes; sem cumprimento ("Oi!", "e ai"), sem a abertura de cortesia
 * ("Por gentileza:", "rapidinho:"), sem frase so de contexto e sem linha colada. Frase de pedido curta ("qual, e para que?") leva junto a
 * frase anterior, que diz do que se trata. Sem nenhuma, a frase mais longa da primeira mensagem */
static void rk_ask(const char *s, int msg) {
    while (*s && isspace((unsigned char)*s)) s++;
    if (strlen(s) < 20) return;      /* "ok", "continue", "oi, tudo bem?": nao e pedido a lembrar */
    { int w = 0; for (const char *p = s; *p; p++) if (*p == ' ' && p[1] && p[1] != ' ') w++; if (w < 2) return; }      /* sem tres palavras nao e frase (comando, marca) */
    char t[400]; size_t tl = 0; t[0] = 0;
    const char *prev = NULL, *lng = NULL; size_t prevl = 0, lngl = 0; int bol = 1;
    for (const char *p = s; *p; ) {
        size_t l = rk_sent(p); if (p[l] == '?' || p[l] == '!' || p[l] == '.') l++;
        const char *q = p; size_t ql = l; const int pasted = bol && rk_pasted(p);
        bol = p[l] == '\n' || !p[l];
        { const char *c = memchr(q, ':', ql < 30 ? ql : 30);      /* abertura de cortesia ate os dois pontos */
          if (c && c[1] == ' ') { int w = 1; for (const char *x = q; x < c; x++) if (*x == ' ') w++; if (w <= 4) { ql -= (size_t)(c + 1 - q); q = c + 1; while (ql && *q == ' ') { q++; ql--; } } } }
        while (ql && isspace((unsigned char)q[ql - 1])) ql--;
        char lo[400]; size_t m = ql < sizeof lo - 1 ? ql : sizeof lo - 1;
        for (size_t i = 0; i < m; i++) lo[i] = (char)tolower((unsigned char)q[i]);
        lo[m] = 0;
        int words = 1; for (size_t i = 0; i < m; i++) if (lo[i] == ' ') words++;
        if (!pasted && words >= 2 && rk_marked(lo)) {
            if (!tl && ql < 25 && prev && prevl + ql + 2 < sizeof t) tl = (size_t)snprintf(t, sizeof t, "%.*s ", (int)prevl, prev);      /* pedido curto: a frase anterior da o assunto */
            if (tl + ql + 2 < sizeof t) tl += (size_t)snprintf(t + tl, sizeof t - tl, "%s%.*s", tl && t[tl - 1] != ' ' ? " " : "", (int)ql, q);
        }
        if (!pasted && words >= 4) { prev = q; prevl = ql; if (ql > lngl) { lng = q; lngl = ql; } }
        p += l; while (*p && (strchr(".!?\n", *p) || isspace((unsigned char)*p))) { if (*p == '\n') bol = 1; p++; }
    }
    if (!tl && msg == 1 && lng && lngl < sizeof t) tl = (size_t)snprintf(t, sizeof t, "%.*s", (int)lngl, lng);
    if (!tl) return;
    while (tl && (isspace((unsigned char)t[tl - 1]) || t[tl - 1] == '.')) t[--tl] = 0;
    for (char *c = t; *c; c++) if (*c == '"') *c = '\'';
    char o[100];
    if (tl > 88) { size_t c = 88; while (c > 40 && t[c] != ' ') c--; while (c && strchr(",;:", t[c - 1])) c--; snprintf(o, sizeof o, "%.*s...", (int)c, t); }
    else snprintf(o, sizeof o, "%s", t);
    char k[100]; snprintf(k, sizeof k, "%d", msg);
    rk_push(RK_ASK, o, strlen(o), k, msg);
}
/* a lista dos fatos de mensagens anteriores que `skip` (chaves da mensagem nova, uma por linha; NULL = nenhuma) nao repete, ate cap bytes:
 * primeiro os fatos, depois os pedidos, na ordem em que vieram. Devolve quantos itens entraram */
static int rk_list(const char *skip, int before_msg, char *o, size_t cap) {
    size_t l = 0; int got = 0; o[0] = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < g_rk_nit; i++) {
            const RkItem *it = &g_rk_it[i];
            if ((pass == 0) == (it->kind == RK_ASK) || (before_msg && it->msg >= before_msg)) continue;
            if (skip && it->kind != RK_ASK) {      /* a mensagem nova repete o fato: nao lembra */
                char k[104]; snprintf(k, sizeof k, "%s\n", it->key); int rep = 0;
                for (const char *f = strstr(skip, k); f; f = strstr(f + 1, k)) if (f == skip || f[-1] == '\n') { rep = 1; break; }
                if (rep) continue;
            }
            char t[130];
            if (it->kind == RK_ASK) snprintf(t, sizeof t, "%sasked \"%s\"", got ? "; " : "", it->text);
            else snprintf(t, sizeof t, "%s%s", got ? "; " : "", it->text);
            if (l + strlen(t) + 1 > cap) continue;
            memcpy(o + l, t, strlen(t) + 1); l += strlen(t); got++;
        }
    return got;
}
/* mensagem nova do usuario (o texto dele, antes das notas): devolve em line (cap) a lista dos fatos anteriores que ela nao repete
 * (vazia na primeira mensagem ou sem nada a lembrar) e depois anota os fatos dela */
static int rcard_user(const char *ureq, char *line, size_t cap) {
    line[0] = 0;
    int got = 0;
    if (!strncmp(ureq, "<channel ", 9)) return 0;      /* mensagem trazida por um canal MCP: a ficha fica com o que o usuario escreveu aqui */
    if (g_rk_msgs > 0) { static char keys[4000]; rk_scan(ureq, 0, 0, keys, sizeof keys); got = rk_list(keys, 0, line, cap); }
    g_rk_msgs++;
    rk_scan(ureq, g_rk_msgs, 1, NULL, 0);
    rk_ask(ureq, g_rk_msgs);
    return got;
}
/* a ficha inteira (capsula do resumo), ate cap bytes */
static int rcard_all(char *o, size_t cap) { return rk_list(NULL, 0, o, cap); }
/* para o estado do trabalho: um item por linha, "tipo msg texto" */
static void rcard_save(char *o, size_t cap) {
    size_t l = 0; o[0] = 0;
    l += (size_t)snprintf(o, cap, "%d\n", g_rk_msgs);
    for (int i = 0; i < g_rk_nit && l < cap; i++) l += (size_t)snprintf(o + l, cap - l, "%d %d %s\t%s\n", g_rk_it[i].kind, g_rk_it[i].msg, g_rk_it[i].key, g_rk_it[i].text);
    if (l >= cap) o[cap - 1] = 0;
}
static void rcard_load(const char *s) {
    rcard_reset();
    if (!s || !*s) return;
    g_rk_msgs = atoi(s);
    for (const char *p = strchr(s, '\n'); p && p[1] && g_rk_nit < RK_MAX; p = strchr(p + 1, '\n')) {
        int kind = 0, msg = 0, off = 0; char key[100];
        if (sscanf(p + 1, "%d %d %n", &kind, &msg, &off) < 2 || kind < RK_URL || kind > RK_ASK) continue;
        const char *k = p + 1 + off, *tab = strchr(k, '\t'), *nl = strchr(k, '\n');
        if (!tab || (nl && tab > nl)) continue;
        snprintf(key, sizeof key, "%.*s", (int)(tab - k < 99 ? tab - k : 99), k);
        const size_t tn = nl ? (size_t)(nl - tab - 1) : strlen(tab + 1);
        rk_push((unsigned char)kind, tab + 1, tn, key, msg);
    }
}
