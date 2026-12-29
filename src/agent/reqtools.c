/* ---------- reqtools: as ferramentas de que ESTE pedido precisa, declaradas nele (docs/harness.md) ----------
 * O prompt de sistema declara inteiras so as ferramentas principais; as outras aparecem numa lista de nomes. Medido com o Qwen4: ele so trata
 * como funcao o que esta declarado, e procurava no shell a ferramenta que a lista e o proprio pedido citavam. Entao a declaracao da ferramenta
 * certa vai junto do pedido, no formato do bloco <tools>: no fim da mensagem, sem mexer no prefixo em cache, e uma vez por conversa.
 * Quais: as que os modulos citam no gancho request, na forma Nome(argumentos), e as que o guia acha pelas palavras do pedido (ModGuide.pick).
 * A declaracao e curta (o comeco da descricao, os primeiros argumentos e uma chamada de exemplo): os outros argumentos continuam aceitos. */
#define RT_MAX 2
static char g_rt_given[1200];      /* |Nome|Nome|: ja declaradas e ainda no contexto */
static void rt_reset(void) { g_rt_given[0] = 0; }

/* ate max bytes, terminando em fim de frase se houver um depois do primeiro terco; json: o texto ja vem com escapes */
static size_t rt_cut(const char *s, size_t n, size_t max, int json) {
    if (n <= max) return n;
    size_t end = 0, i = 0, sp = 0;
    while (i < max) {
        if (json && s[i] == '\\') { i += 2; continue; }
        if (s[i] == '.' && i + 1 < n && s[i + 1] == ' ') end = i + 1;
        if (s[i] == ' ') sp = i;
        i++;
    }
    return end > max / 3 ? end : sp ? sp : json ? 0 : max;
}
/* declaracao curta numa linha; ex = argumentos de exemplo em JSON, ou "" */
static void rt_decl(Buf *o, const CtTool *t, const char *ex) {
    CtProp pp[40]; const int n = ct_props(t->props, pp, 40);
    buf_str(o, "{\"type\": \"function\", \"function\": {\"name\": \""); buf_str(o, t->name); buf_str(o, "\", \"description\": \"");
    js_escape(o, t->desc, rt_cut(t->desc, strlen(t->desc), 460, 0));
    if (ex[0]) { buf_str(o, " Example arguments: "); js_escape(o, ex, strlen(ex)); }
    buf_str(o, "\", \"parameters\": {\"type\": \"object\", \"properties\": {");
    const size_t start = o->n; int k = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) {      /* os obrigatorios primeiro; os outros enquanto couberem */
        if (ct_isreq(t, pp[i].k) != !pass) continue;
        char key[80]; snprintf(key, sizeof key, "\"%s\":", pp[i].k);
        const char *a = strstr(t->props, key); if (!a) continue;
        a += strlen(key); while (*a == ' ') a++;
        const char *e = ct_skip(a, t->props + strlen(t->props)); if (!e) continue;
        const size_t raw = (size_t)(e - a); const char *en = strstr(a, "\"enum\""); const int whole = raw <= 170 || (raw <= 420 && en && en < e);
        const size_t dl = whole ? 0 : rt_cut(pp[i].ds ? pp[i].ds : "", pp[i].dl, 90, 1);
        if (pass && o->n - start + strlen(key) + (whole ? raw : dl + 50) > 1000) continue;
        if (k++) buf_str(o, ", ");
        buf_str(o, key); buf_str(o, " ");
        if (whole) buf_add(o, a, raw);
        else { buf_str(o, "{\"type\": \""); buf_str(o, pp[i].type[0] ? pp[i].type : "string"); buf_str(o, "\", \"description\": \""); buf_add(o, pp[i].ds ? pp[i].ds : "", dl); buf_str(o, "\"}"); }
    }
    buf_str(o, "}, \"required\": ["); buf_str(o, t->req); buf_str(o, "]}}}\n");
}
static int rt_find(ModPick *v, int n, const char *name) { for (int i = 0; i < n; i++) if (!strcmp(v[i].name, name)) return i; return -1; }
/* o bloco de ferramentas para o pedido; facts = o que os modulos disseram dele. 0 = nada a declarar */
static size_t rt_block(const char *req, const char *facts, char *out, size_t cap) {
    static ModPick got[8], v[RT_MAX]; int n = 0, g = 0; out[0] = 0;
    const ModGuide *gd = (const ModGuide *)mod_plug("guide", 0);
    if (gd && gd->pick) g = gd->pick(req, got, 8);
    for (const char *p = facts ? facts : ""; *p && n < RT_MAX; ) {      /* Nome( com o nome de uma ferramenta que existe */
        if (!isalpha((unsigned char)*p)) { p++; continue; }
        size_t l = 0; while (isalnum((unsigned char)p[l])) l++;
        if (p[l] == '(' && l < sizeof v[0].name) {
            char w[48]; snprintf(w, sizeof w, "%.*s", (int)l, p);
            if (ct_lookup(w) && rt_find(v, n, w) < 0) { const int k = rt_find(got, g, w); if (k >= 0) v[n++] = got[k]; else { memset(&v[n], 0, sizeof v[n]); snprintf(v[n++].name, sizeof v[0].name, "%s", w); } }
        }
        p += l;
    }
    for (int i = 0; i < g && n < RT_MAX; i++) if (rt_find(v, n, got[i].name) < 0) v[n++] = got[i];
    Buf b = {0}; char names[200] = "", mark[RT_MAX][60]; int k = 0;
    for (int i = 0; i < n; i++) {
        const CtTool *t = ct_lookup(v[i].name); snprintf(mark[k], sizeof mark[k], "|%s|", v[i].name);
        if (!ct_ready(t) || agent_tool_declared(t->name) || !launch_tool_allowed(t->name) || mr_hidden(t->name) || strstr(g_rt_given, mark[k])) continue;
        rt_decl(&b, t, v[i].ex);
        const size_t l = strlen(names); snprintf(names + l, sizeof names - l, "%s%s", l ? ", " : "", t->name); k++;
    }
    int w = 0;
    if (k) w = snprintf(out, cap, KNF_CTX_TOOLS, names, b.p);
    free(b.p);
    if (w <= 0 || (size_t)w >= cap) { out[0] = 0; return 0; }
    for (int i = 0; i < k; i++) if (strlen(g_rt_given) + strlen(mark[i]) < sizeof g_rt_given) strcat(g_rt_given, mark[i]);
    return (size_t)w;
}

/* o modelo procurou no shell uma ferramenta do katana (which StudioX, StudioX {...}): o resultado do Bash diz que ela e uma funcao e da o uso */
static void rt_shell_note(const char *cmd, char *out, size_t cap) {
    char prev[24] = ""; int head = 1;      /* head: a palavra esta na posicao de comando */
    for (const char *p = cmd ? cmd : ""; *p; ) {
        if (*p == '\n' || *p == ';' || *p == '|' || *p == '&' || *p == '(') { head = 1; prev[0] = 0; p++; continue; }
        if (isspace((unsigned char)*p)) { p++; continue; }
        const size_t l = strcspn(p, " \t\n;|&()"); char w[48]; snprintf(w, sizeof w, "%.*s", (int)(l < 47 ? l : 47), p); p += l;
        const int asks = !strcmp(prev, "which") || !strcmp(prev, "type") || !strcmp(prev, "whereis") || !strcmp(prev, "command") || !strcmp(prev, "hash");
        const CtTool *t = (head || asks) && l < 47 && isupper((unsigned char)w[0]) ? ct_lookup(w) : NULL;
        if (t && ct_ready(t) && launch_tool_allowed(w) && !mr_hidden(w)) {
            const size_t o = strlen(out); Buf b = {0};
            if (agent_tool_declared(w)) buf_str(&b, "it is declared above"); else rt_decl(&b, t, "");
            if (o + b.n + 260 < cap) snprintf(out + o, cap - o, "\n[katana: %s is not a program: it is one of your functions. Call it with a tool call of its own, like you called Bash: %s]", w, b.p);
            free(b.p); return;
        }
        if (w[0] == '-') continue;      /* command -v X */
        if (!strchr(w, '=')) head = 0;
        snprintf(prev, sizeof prev, "%.23s", w);
    }
}
