/* ---------- dialeto do modelo, parte 2: as pecas que o agente usa, achadas no proprio template ----------
 * Renderiza conversas de sonda (textos marcadores no lugar do conteudo) com o template do modelo e recorta:
 * abertura e fecho de cada papel, o inicio da resposta, o envelope dos resultados, se o template apara o texto do usuario, os tokens em que a geracao para e a forma da chamada. O resto do katana monta e le
 * conversas so por estas funcoes (dl_*), nunca com marcas escritas a mao. Com o template ausente ou que nao
 * renderiza as sondas, o modelo nao serve para conversa (dlf.ok = 0). */

typedef struct {
    int ok, think;               /* think: a resposta abre um bloco de raciocinio que o modelo fecha */
    int trim_user;               /* o template apara (|trim) o texto do usuario */
    Dialect d;
    char vars[64];               /* variaveis do template (enable_thinking quando KATANA_THINK manda) */
    char *user_open, *user_gen;  /* turno do usuario: abertura; fecho + inicio da resposta */
    char *asst_close;            /* fecho de uma resposta sem chamada (o token de parada nao entra no cache) */
    char *think_open, *think_close;   /* marcas do bloco de raciocinio que o modelo escreve (vazias sem raciocinio) */
    char *call_open, *call_close;     /* marcas de uma chamada na resposta */
    int call_kind;
    char *res_close, *res_after;    /* fecho de um resultado; o que o template poe depois do ultimo antes da resposta */
    char *res_open, *res_name, *res_join;   /* abertura de um resultado depois da marca do turno (res_name: o que vem depois do nome, quando a marca leva o nome); entre dois resultados */
    int res_turn;                   /* resultados num turno proprio (tf_end + tf_tool ... tf_end + tf_asst); 0: dentro do turno do modelo */
    char *think_head, *think_tail;  /* o que cerca o raciocinio numa fala pronta, com as quebras de linha do template */
    char *think_mark;               /* a marca que fecha o raciocinio, sem espacos */
    char *call_sep0, *call_sep;     /* entre o texto e a primeira chamada; entre duas chamadas */
    char *answer_pre, *answer_off;  /* inicio da resposta que o template escreve (com e sem raciocinio) */
    char *tf_end, *tf_user, *tf_asst, *tf_tool;   /* marcas de turno soltas (fecho, usuario, resposta, resultados) */
    int stop_answer, stop_call;
                                 /* tokens em que a geracao para (fim da resposta; fim do turno com chamada) */
    char stop_text[48], stop_call_text[48];      /* o texto deles */
    char err[300];
} DlForm;
static DlForm g_dlf;

#define DL_SU "@@KTN_U@@"
#define DL_SV "@@KTN_V@@"
#define DL_SA "@@KTN_A@@"
#define DL_SS "@@KTN_S@@"
#define DL_ST1 "@@KTN_T1@@"
#define DL_ST2 "@@KTN_T2@@"
#define DL_SN1 "KtnProbeA"
#define DL_SN2 "KtnProbeB"
#define DL_SK "ktn_key"
#define DL_SVAL "@@KTN_VAL@@"

static void dl_jstr(DlS *o, const char *s) { dv_json_str(o, s, (int)strlen(s), 0); }
static char *dl_sdup(const char *s, size_t n) { char *p = malloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }
/* mensagens de sonda e de producao: papel + texto, chamadas (nome, argumentos em JSON) e resultados (nome) */
typedef struct { const char *role, *content, *name; const char *calls[4][2]; int ncalls; } DlMsg;
static char *dl_msgs_json(const DlMsg *m, int n) {
    DlS o = {0}; dls_ch(&o, '[');
    int cid = 0;
    for (int i = 0; i < n; i++) {
        if (i) dls_str(&o, ", ");
        dls_str(&o, "{\"role\": "); dl_jstr(&o, m[i].role);
        dls_str(&o, ", \"content\": "); dl_jstr(&o, m[i].content ? m[i].content : "");
        if (m[i].ncalls) {
            dls_str(&o, ", \"tool_calls\": [");
            for (int k = 0; k < m[i].ncalls; k++) {
                char id[16]; snprintf(id, sizeof id, "c%d", ++cid);
                if (k) dls_str(&o, ", ");
                dls_str(&o, "{\"id\": "); dl_jstr(&o, id); dls_str(&o, ", \"type\": \"function\", \"function\": {\"name\": "); dl_jstr(&o, m[i].calls[k][0]);
                dls_str(&o, ", \"arguments\": "); dls_str(&o, m[i].calls[k][1] ? m[i].calls[k][1] : "{}"); dls_str(&o, "}}");
            }
            dls_ch(&o, ']');
        }
        if (m[i].name) {      /* resultado: liga a chamada pela ordem (c1, c2, ...) */
            char id[16]; int k = 0; for (int j = 0; j <= i; j++) if (!strcmp(m[j].role, "tool")) k++;
            snprintf(id, sizeof id, "c%d", k);
            dls_str(&o, ", \"name\": "); dl_jstr(&o, m[i].name); dls_str(&o, ", \"tool_call_id\": "); dl_jstr(&o, id);
        }
        dls_ch(&o, '}');
    }
    dls_ch(&o, ']');
    return o.p;
}
static char *dl_rend(const DlMsg *m, int n, const char *tools, int gen) {
    char *js = dl_msgs_json(m, n);
    char *r = dl_render(&g_dlf.d, js, tools, gen, g_dlf.vars[0] ? g_dlf.vars : NULL);
    if (!r) snprintf(g_dlf.err, sizeof g_dlf.err, "%s", g_dlf.d.err);
    free(js);
    return r;
}
/* recorta o texto entre a e b (marcadores) em s; NULL se nao achar */
static char *dl_between(const char *s, const char *a, const char *b) {
    const char *p = a ? strstr(s, a) : s; if (!p) return NULL;
    if (a) p += strlen(a);
    const char *q = b ? strstr(p, b) : p + strlen(p); if (!q) return NULL;
    return dl_sdup(p, (size_t)(q - p));
}
static char *dl_subst(const char *s, const char *from, const char *to) {     /* troca todas as ocorrencias */
    DlS o = {0}; const size_t fl = strlen(from);
    for (const char *p = s; *p;) { if (!strncmp(p, from, fl)) { dls_str(&o, to); p += fl; } else dls_ch(&o, *p++); }
    if (!o.p) return dl_sdup("", 0);
    return o.p;
}
static int dl_first_tok(const Tokenizer *tk, const char *s) {
    if (!s || !*s || !tk) return -1;      /* sem tokenizador (testes sem modelo): sem token de parada */
    Ids ids = {0}; encode(tk, s, &ids);
    const int t = ids.n ? ids.ids[0] : -1; free(ids.ids); return t;
}
static void dl_tok_text(const Tokenizer *tk, int t, char *o, size_t cap) {
    o[0] = 0;
    if (t >= 0 && tk->toklen[t] < (int)cap) { memcpy(o, tk->tok[t], (size_t)tk->toklen[t]); o[tk->toklen[t]] = 0; }
}
static void dl_form_free(void) {
    char **f[] = {&g_dlf.user_open, &g_dlf.user_gen, &g_dlf.asst_close, &g_dlf.think_open, &g_dlf.think_close, &g_dlf.call_open, &g_dlf.call_close,
                  &g_dlf.res_close, &g_dlf.res_after, &g_dlf.answer_pre, &g_dlf.answer_off, &g_dlf.tf_end, &g_dlf.tf_user, &g_dlf.tf_asst, &g_dlf.tf_tool,
                  &g_dlf.res_open, &g_dlf.res_name, &g_dlf.res_join, &g_dlf.think_head, &g_dlf.think_tail, &g_dlf.think_mark, &g_dlf.call_sep0, &g_dlf.call_sep};
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) { free(*f[i]); *f[i] = NULL; }
    dl_free(&g_dlf.d);
}
/* o envelope dos resultados: open vai do fim da chamada ao texto do primeiro (\x01 = nome da ferramenta), sep fica entre os
   textos de dois, gen vai do texto do ultimo ao inicio da resposta */
static void dl_form_results(const char *open, const char *sep, const char *gen) {
    const size_t el = strlen(g_dlf.tf_end);
    char *turn = xalloc(el + strlen(g_dlf.tf_asst) + 1, 1); strcpy(turn, g_dlf.tf_end); strcat(turn, g_dlf.tf_asst);
    char *head = xalloc(el + strlen(g_dlf.tf_tool) + 1, 1); strcpy(head, g_dlf.tf_end); strcat(head, g_dlf.tf_tool);
    const char *t = *g_dlf.tf_asst ? strstr(gen, turn) : NULL;
    size_t k = 0;
    g_dlf.res_turn = t && !strncmp(open, head, strlen(head));
    if (g_dlf.res_turn) { k = (size_t)(t - gen); open += strlen(head); }      /* o turno fecha e a resposta abre o dela: o que vem antes e o fecho do resultado */
    else {      /* dentro do turno do modelo: o comeco comum de "entre dois" e "depois do ultimo", ate a ultima marca inteira */
        while (sep[k] && sep[k] == gen[k]) k++;
        while (k && gen[k - 1] != '>') k--;
    }
    g_dlf.res_close = dl_sdup(gen, k);
    g_dlf.res_after = dl_sdup(gen + k, strlen(gen + k));
    const size_t ol = strlen(open), sl = strlen(sep);
    if (!strncmp(sep, g_dlf.res_close, k) && sl >= k + ol && !strcmp(sep + sl - ol, open)) g_dlf.res_join = dl_sdup(sep + k, sl - k - ol);
    else g_dlf.res_join = dl_sdup(g_dlf.res_turn ? head : "", g_dlf.res_turn ? strlen(head) : 0);      /* forma irregular: um turno por resultado */
    const char *nm = strchr(open, 1);
    g_dlf.res_open = dl_sdup(open, nm ? (size_t)(nm - open) : ol);
    g_dlf.res_name = nm ? dl_sdup(nm + 1, strlen(nm + 1)) : dl_sdup("", 0);
    free(turn); free(head);
}
/* o que cerca o raciocinio numa fala pronta: da resposta de sonda com raciocinio (rt); quando o template nao o escreve na
   conversa, da resposta com raciocinio desligado (o bloco vazio) */
static void dl_form_think(const char *rt) {
    const char *sv = rt ? strstr(rt, DL_SV) : NULL, *sa = sv ? strstr(sv, DL_SA) : NULL, *a = NULL;
    if (sa && *g_dlf.tf_asst) for (const char *q = strstr(rt, g_dlf.tf_asst); q && q < sv; q = strstr(q + 1, g_dlf.tf_asst)) a = q;
    if (a) {
        a += strlen(g_dlf.tf_asst); sv += strlen(DL_SV);
        g_dlf.think_head = dl_sdup(a, (size_t)(sv - strlen(DL_SV) - a)); g_dlf.think_tail = dl_sdup(sv, (size_t)(sa - sv));
    } else {
        const char *o = g_dlf.answer_off, *c = strrchr(o, '<');
        if (!c || c == o) c = o + strlen(o), o = c;
        g_dlf.think_head = dl_sdup(o, (size_t)(c - o)); g_dlf.think_tail = dl_sdup(c, strlen(c));
    }
    const char *m = g_dlf.think_tail; while (*m == '\n' || *m == ' ') m++;
    size_t l = strlen(m); while (l && (m[l - 1] == '\n' || m[l - 1] == ' ')) l--;
    g_dlf.think_mark = dl_sdup(m, l);
}
/* monta as pecas a partir do template (chamado na carga do modelo, com o tokenizador pronto). bos: texto que o
   template escreve como bos_token ("" quando o motor poe o token BOS por conta propria) */
static int dl_form_init(const char *tmpl, const Tokenizer *tk, const char *bos, const char *eos) {
    dl_form_free(); memset(&g_dlf, 0, sizeof g_dlf);
    if (!tmpl) { snprintf(g_dlf.err, sizeof g_dlf.err, "o modelo nao traz template de conversa (tokenizer.chat_template)"); return 0; }
    if (!dl_compile(&g_dlf.d, tmpl, bos, eos)) { snprintf(g_dlf.err, sizeof g_dlf.err, "template de conversa: %s", g_dlf.d.err); return 0; }
    const char *te = getenv("KATANA_THINK");
    if (te && *te) snprintf(g_dlf.vars, sizeof g_dlf.vars, "{\"enable_thinking\": %s}", atoi(te) ? "true" : "false");
    char call1[96], call2[96];
    snprintf(call1, sizeof call1, "{\"" DL_SK "\": \"" DL_SVAL "1\"}");
    snprintf(call2, sizeof call2, "{\"" DL_SK "\": \"" DL_SVAL "2\"}");
    const char *tools = "[{\"type\": \"function\", \"function\": {\"name\": \"" DL_SN1 "\", \"description\": \"d\", \"parameters\": {\"type\": \"object\", \"properties\": {\"" DL_SK "\": {\"type\": \"string\"}}, \"required\": [\"" DL_SK "\"]}}}]";
    char *r1 = NULL, *r2 = NULL, *r3 = NULL, *r4 = NULL, *r5 = NULL, *r6 = NULL, *r0 = NULL, *rt = NULL;
    char *res_open = NULL, *res_sep = NULL, *res_gen = NULL;    /* resultados: abertura e entre dois (\x01 = nome); depois do ultimo */
    int ok = 0;
    {   /* turnos sem ferramentas: sistema, usuario, resposta, usuario */
        DlMsg a[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", DL_SA}, {"user", DL_SV}};
        r0 = dl_rend(a, 1, NULL, 0);
        r1 = dl_rend(a, 2, NULL, 1);
        r2 = dl_rend(a, 4, NULL, 1);
        r3 = dl_rend(a, 2, NULL, 0);
        if (!r0 || !r1 || !r2 || !r3) goto out;
        const char *su = strstr(r1, DL_SU), *ss = strstr(r0, DL_SS);
        if (!su || !ss || strncmp(r1, r0, strlen(r0))) { snprintf(g_dlf.err, sizeof g_dlf.err, "template: o turno do sistema nao e prefixo da conversa"); goto out; }
        g_dlf.user_open = dl_sdup(r1 + strlen(r0), (size_t)(su - r1) - strlen(r0));
        g_dlf.user_gen = dl_sdup(su + strlen(DL_SU), strlen(su + strlen(DL_SU)));
        char *ac = dl_between(r2, DL_SA, DL_SV);
        if (!ac) { snprintf(g_dlf.err, sizeof g_dlf.err, "template: a resposta da sonda sumiu"); goto out; }
        const size_t ul = strlen(g_dlf.user_open);
        if (strlen(ac) < ul || strcmp(ac + strlen(ac) - ul, g_dlf.user_open)) { free(ac); snprintf(g_dlf.err, sizeof g_dlf.err, "template: abertura do usuario muda no meio da conversa"); goto out; }
        ac[strlen(ac) - ul] = 0; g_dlf.asst_close = ac;
        g_dlf.stop_answer = dl_first_tok(tk, *ac ? ac : g_dlf.user_open);
        dl_tok_text(tk, g_dlf.stop_answer, g_dlf.stop_text, sizeof g_dlf.stop_text);
        /* o template apara o texto do usuario? a sonda com espacos nas pontas diz (os turnos seguintes repetem isso) */
        DlMsg w[] = {{"system", DL_SS}, {"user", " \n" DL_SU "\n "}};
        char *rw = dl_rend(w, 2, NULL, 1);
        if (!rw) goto out;
        g_dlf.trim_user = !strstr(rw, "\n" DL_SU "\n ");
        free(rw);
    }
    {   /* raciocinio: o inicio da resposta deixa um bloco aberto? as marcas vem de uma resposta com raciocinio renderizada */
        DlS js = {0};
        dls_str(&js, "[{\"role\": \"system\", \"content\": \"" DL_SS "\"}, {\"role\": \"user\", \"content\": \"" DL_SU "\"}, {\"role\": \"assistant\", \"content\": \"" DL_SA "\", \"reasoning_content\": \"" DL_SV "\"}]");
        rt = dl_render(&g_dlf.d, js.p, NULL, 0, g_dlf.vars[0] ? g_dlf.vars : NULL); free(js.p);
        if (rt && strstr(rt, DL_SV) && strstr(rt, DL_SV) < strstr(rt, DL_SA)) {
            const char *sv = strstr(rt, DL_SV), *su = strstr(rt, DL_SU) + strlen(DL_SU);
            /* a marca de abertura e o trecho entre o ultimo '<' antes do raciocinio e ele */
            const char *lt = sv; while (lt > su && *lt != '<') lt--;
            g_dlf.think_open = dl_sdup(lt, (size_t)(sv - lt));
            const char *ev = sv + strlen(DL_SV), *ea = strstr(ev, DL_SA);
            const char *gt = ev; while (gt < ea && *gt != '>') gt++;
            g_dlf.think_close = dl_sdup(ev, (size_t)(gt < ea ? gt + 1 - ev : 0));
            /* sem espacos de borda nas marcas (o modelo escreve as quebras de linha como quiser) */
            char *o = g_dlf.think_open; size_t ol = strlen(o); while (ol && (o[ol - 1] == '\n' || o[ol - 1] == ' ')) o[--ol] = 0;
            char *c = g_dlf.think_close; while (*c == '\n' || *c == ' ') memmove(c, c + 1, strlen(c));
            const char *gen = g_dlf.user_gen;
            const char *lo = *g_dlf.think_open ? strstr(gen, g_dlf.think_open) : NULL;
            g_dlf.think = lo && !(*g_dlf.think_close && strstr(lo, g_dlf.think_close));
        } else { g_dlf.think_open = dl_sdup("", 0); g_dlf.think_close = dl_sdup("", 0); }
    }
    {   /* chamadas e resultados */
        DlMsg one[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", "", NULL, {{DL_SN1, call1}}, 1}, {"tool", DL_ST1, DL_SN1}, {"tool", DL_ST2, DL_SN2}};
        DlMsg two[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", "", NULL, {{DL_SN1, call1}, {DL_SN2, call2}}, 2}, {"tool", DL_ST1, DL_SN1}, {"tool", DL_ST2, DL_SN2}, {"user", DL_SV}};
        r4 = dl_rend(one, 3, tools, 0);       /* uma chamada, sem resultado */
        r5 = dl_rend(two, 5, tools, 1);       /* duas chamadas, dois resultados, inicio da resposta */
        r6 = dl_rend(two, 3, tools, 0);       /* duas chamadas, sem resultado */
        if (!r4 || !r5 || !r6) goto out;
        const char *v1 = strstr(r4, DL_SVAL "1"), *v1b = strstr(r6, DL_SVAL "1");
        if (!v1 || !v1b || !strstr(r6, DL_SN2)) { snprintf(g_dlf.err, sizeof g_dlf.err, "template: a chamada de sonda nao aparece"); goto out; }
        v1 += strlen(DL_SVAL "1"); v1b += strlen(DL_SVAL "1");
        size_t ce = 0; while (v1[ce] && v1[ce] == v1b[ce]) ce++;      /* fecho do valor + fecho da chamada: comum a "fim do turno" e "outra chamada" */
        while (ce && v1[ce - 1] != '>') ce--;                        /* ate a ultima marca inteira */
        const size_t cend = (size_t)(v1 - r4) + ce;          /* fim do que o modelo escreve no turno com uma chamada */
        DlMsg ct1[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", "", NULL, {{DL_SN1, call1}}, 1}, {"tool", DL_ST1, DL_SN1}};
        char *rb = dl_rend(ct1, 4, tools, 1);      /* uma chamada + resultado + inicio da resposta */
        if (!rb) goto out;
        const char *t1 = strstr(rb, DL_ST1);
        if (strncmp(rb, r4, cend) || !t1) { free(rb); snprintf(g_dlf.err, sizeof g_dlf.err, "template: a chamada muda quando chega o resultado"); goto out; }
        char *ro = dl_sdup(rb + cend, (size_t)(t1 - (rb + cend)));
        res_open = dl_subst(ro, DL_SN1, "\x01"); free(ro);
        res_gen = dl_sdup(t1 + strlen(DL_ST1), strlen(t1 + strlen(DL_ST1)));
        g_dlf.stop_call = dl_first_tok(tk, rb + cend);
        dl_tok_text(tk, g_dlf.stop_call, g_dlf.stop_call_text, sizeof g_dlf.stop_call_text);
        free(rb);
        DlMsg two5[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", "", NULL, {{DL_SN1, call1}, {DL_SN2, call2}}, 2}, {"tool", DL_ST1, DL_SN1}, {"tool", DL_ST2, DL_SN2}};
        free(r5); r5 = dl_rend(two5, 5, tools, 1);
        if (!r5) goto out;
        char *sep = dl_between(r5, DL_ST1, DL_ST2);      /* fecho do primeiro + abertura do segundo (\x01 = nome do segundo) */
        if (!sep) { snprintf(g_dlf.err, sizeof g_dlf.err, "template: o segundo resultado nao aparece"); goto out; }
        res_sep = dl_subst(sep, DL_SN2, "\x01"); free(sep);
        /* forma da chamada e suas marcas, do texto que o modelo escreve para uma chamada */
        const char *after_u = strstr(r4, DL_SU); const char *nm = after_u ? strstr(after_u, DL_SN1) : NULL;      /* a chamada (nao a declaracao no sistema) */
        while (nm && strstr(nm + 1, DL_SN1) && strstr(nm + 1, DL_SN1) < v1) nm = strstr(nm + 1, DL_SN1);
        if (!nm) { snprintf(g_dlf.err, sizeof g_dlf.err, "template: o nome da chamada nao aparece"); goto out; }
        const char *lt = nm; while (lt > r4 && *lt != '<') lt--;
        const char *gt = lt; while (*gt && *gt != '>') gt++;
        g_dlf.call_open = dl_sdup(lt, (size_t)(gt + 1 - lt));
        const char *ct = r4 + cend; const char *cl = ct > v1 ? ct - 1 : ct; while (cl > v1 && *cl != '<') cl--;
        g_dlf.call_close = dl_sdup(cl, (size_t)(ct - cl));
        if (strstr(lt, "<function=") == lt) {     /* a marca achada e a da funcao: a da chamada vem antes */
            const char *l2 = lt - 1; while (l2 > r4 && *l2 != '<') l2--;
            const char *g2 = l2; while (*g2 && *g2 != '>') g2++;
            free(g_dlf.call_open); g_dlf.call_open = dl_sdup(l2, (size_t)(g2 + 1 - l2));
            g_dlf.call_kind = DLC_XML;
        } else if (strstr(nm, "<arg_key>") && strstr(nm, "<arg_key>") < v1) g_dlf.call_kind = DLC_GLM;
        else if (strstr(lt, "call:" DL_SN1 "{") == gt + 1) g_dlf.call_kind = DLC_G4;
        else if (strstr(r4, "\"arguments\"") && strstr(r4, "\"arguments\"") < v1) g_dlf.call_kind = DLC_JSON;
        else g_dlf.call_kind = DLC_NONE;
        if (g_dlf.call_kind == DLC_JSON) {      /* a marca antes do JSON */
            const char *j = after_u ? strstr(after_u, "{\"name\"") : NULL;
            if (j) { const char *l3 = j; while (l3 > r4 && *l3 != '<') l3--; const char *g3 = l3; while (*g3 && *g3 != '>') g3++; free(g_dlf.call_open); g_dlf.call_open = dl_sdup(l3, (size_t)(g3 + 1 - l3)); }
        }
        {   /* o fecho da chamada: a ultima marca do trecho que fecha */
            char *c = g_dlf.call_close; size_t l = strlen(c);
            while (l && (c[l - 1] == '\n' || c[l - 1] == ' ')) c[--l] = 0;
        }
    }
    {   /* marcas soltas: fecho do sistema na sonda; usuario e resposta sem o fecho do turno anterior e sem o raciocinio */
        const char *ss = strstr(r0, DL_SS);
        g_dlf.tf_end = dl_sdup(ss + strlen(DL_SS), strlen(ss + strlen(DL_SS)));
        const size_t el = strlen(g_dlf.tf_end);
        const char *u = g_dlf.user_open; if (!strncmp(u, g_dlf.tf_end, el)) u += el;
        g_dlf.tf_user = dl_sdup(u, strlen(u));
        const char *a = g_dlf.user_gen; if (!strncmp(a, g_dlf.tf_end, el)) a += el;
        size_t al = strlen(a);
        {   /* a resposta comeca no bloco de raciocinio: aberto, ou so o fecho quando o raciocinio esta desligado */
            const char *th = *g_dlf.think_open ? strstr(a, g_dlf.think_open) : NULL;
            const char *tc = *g_dlf.think_close ? strstr(a, g_dlf.think_close) : NULL;
            if (tc && (!th || tc < th)) th = tc;
            if (th) al = (size_t)(th - a);
        }
        g_dlf.tf_asst = dl_sdup(a, al);
        const char *t = res_open; if (!strncmp(t, g_dlf.tf_end, el)) t += el;
        const size_t ul = strlen(g_dlf.tf_user);
        size_t tl = 0;
        if (ul && !strncmp(t, g_dlf.tf_user, ul)) tl = ul;              /* resultados num turno do usuario */
        else {      /* papel proprio dos resultados */
            const char *g = strchr(t, '>'); tl = g ? (size_t)(g + 1 - t) : 0;
            /* a marca achada e a abertura comum de todo turno (<|im_start|>): o nome do papel vem depois dela, ate o fim da linha */
            if (tl && !strncmp(g_dlf.tf_user, t, tl) && !strncmp(g_dlf.tf_asst, t, tl)) { const char *nl = strchr(t + tl, '\n'); if (nl) tl = (size_t)(nl + 1 - t); }
        }
        g_dlf.tf_tool = dl_sdup(t, tl);
        g_dlf.answer_pre = dl_sdup(a + al, strlen(a + al));
        dl_form_results(res_open, res_sep, res_gen);
        /* sem raciocinio: o mesmo pedido com enable_thinking falso */
        char *vs = dl_sdup(g_dlf.vars, strlen(g_dlf.vars));
        snprintf(g_dlf.vars, sizeof g_dlf.vars, "{\"enable_thinking\": false}");
        DlMsg q[] = {{"system", DL_SS}, {"user", DL_SU}};
        char *rq = dl_rend(q, 2, NULL, 1);
        snprintf(g_dlf.vars, sizeof g_dlf.vars, "%s", vs); free(vs);
        const char *qa = rq ? strstr(rq, DL_SU) : NULL;
        if (qa) {
            qa += strlen(DL_SU);
            if (!strncmp(qa, g_dlf.tf_end, el)) qa += el;
            if (!strncmp(qa, g_dlf.tf_asst, strlen(g_dlf.tf_asst))) qa += strlen(g_dlf.tf_asst);
            g_dlf.answer_off = dl_sdup(qa, strlen(qa));
        } else g_dlf.answer_off = dl_sdup("", 0);
        free(rq);
    }
    dl_form_think(rt);
    {   /* separadores das chamadas numa fala pronta: depois do texto e entre duas */
        DlMsg s[] = {{"system", DL_SS}, {"user", DL_SU}, {"assistant", DL_SA, NULL, {{DL_SN1, call1}, {DL_SN2, call2}}, 2}};
        char *rs = dl_rend(s, 3, tools, 0);
        if (!rs) goto out;
        const char *u = strstr(rs, DL_SU), *a = u ? strstr(u, DL_SA) : NULL, *v = u ? strstr(u, DL_SVAL "1") : NULL;
        g_dlf.call_sep0 = a && v && a < v ? dl_between(a, DL_SA, g_dlf.call_open) : NULL;
        const char *cc = v && *g_dlf.call_close ? strstr(v, g_dlf.call_close) : NULL;
        g_dlf.call_sep = cc ? dl_between(cc, g_dlf.call_close, g_dlf.call_open) : NULL;
        if (!g_dlf.call_sep0) g_dlf.call_sep0 = dl_sdup("", 0);      /* o template poe o texto depois das chamadas */
        if (!g_dlf.call_sep) g_dlf.call_sep = dl_sdup("", 0);
        free(rs);
    }
    ok = 1;
out:
    free(r0); free(r1); free(r2); free(r3); free(r4); free(r5); free(r6); free(rt);
    free(res_open); free(res_sep); free(res_gen);
    g_dlf.ok = ok;
    return ok;
}

/* Marcas que o modelo escreve no meio da resposta (raciocinio, chamada), achadas no template: quando o GGUF as traz
   como controle (tipo 3) a geracao pararia nelas (o motor para em todo token de controle). Passam a tipo 4: seguem
   especiais (um token so) e nao param. Os tokens de parada do proprio template ficam como estao. */
static void dl_form_unstop(Tokenizer *tk, int eos) {
    if (!g_dlf.ok || !tk->toktype) return;
    const char *const mid[] = {g_dlf.think_open, g_dlf.think_close, g_dlf.call_open, g_dlf.call_close};
    for (size_t i = 0; i < sizeof mid / sizeof mid[0]; i++) {
        const int id = mid[i] && *mid[i] ? map_get(&tk->vocab, mid[i], (int)strlen(mid[i])) : -1;
        if (id >= 0 && id != eos && id != g_dlf.stop_answer && id != g_dlf.stop_call && tk->toktype[id] == 3) tk->toktype[id] = 4;
    }
}

/* ---- o que o resto do katana usa ---- */
static void dl_form_kind(int *ok, int *kind, int *think) { *ok = g_dlf.ok; *kind = g_dlf.call_kind; *think = g_dlf.think; }
/* turno do sistema (com as ferramentas, onde o template as poe): o prefixo de toda conversa */
static char *dl_sys(const char *sys, const char *tools) {
    DlMsg a[] = {{"system", sys}};
    return dl_rend(a, sys && *sys ? 1 : 0, tools, 0);
}
/* primeiro pedido: sistema + usuario + inicio da resposta, exatamente como o template */
static char *dl_first(const char *sys, const char *tools, const char *user) {
    DlMsg a[] = {{"system", sys}, {"user", user}};
    return sys && *sys ? dl_rend(a, 2, tools, 1) : dl_rend(a + 1, 1, tools, 1);
}
/* texto do usuario como o template o poe: aparado quando o template apara (*n recebe o tamanho) */
static const char *dl_user_span(const char *user, size_t *n) {
    int a = 0, b = (int)strlen(user);
    if (g_dlf.trim_user) dl_trim_span(user, &a, &b);
    *n = (size_t)(b - a); return user + a;
}
/* mensagem do usuario depois de uma resposta que terminou no token de parada (o fecho vem aqui) */
static void dl_user_after_answer(DlS *o, const char *user) {
    size_t un; const char *u = dl_user_span(user, &un);
    dls_str(o, g_dlf.asst_close); dls_str(o, g_dlf.user_open); dls_add(o, u, un); dls_str(o, g_dlf.user_gen);
}
/* conversa no formato do modelo, terminando no inicio da resposta: first leva o sistema; nos seguintes, o texto
   comeca pelo fecho da resposta anterior (o token de parada nao entra no cache KV). 0 (com o motivo em stderr) se o
   template nao renderiza a conversa: o chamador nao segue com prompt vazio */
static int dl_turn(char *out, size_t n, const char *sys, const char *user, int first) {
    if (first) {
        char *r = dl_first(sys, NULL, user);
        if (!r) { out[0] = 0; fprintf(stderr, "[dialeto: o template de conversa nao renderizou o pedido: %s]\n", g_dlf.err); return 0; }
        snprintf(out, n, "%s", r); free(r); return 1;
    }
    DlS o = {0}; dl_user_after_answer(&o, user); snprintf(out, n, "%s", o.p ? o.p : ""); free(o.p);
    return 1;
}
/* primeiro pedido sem raciocinio (resumos, notas internas): o template com enable_thinking falso */
static char *dl_first_off(const char *sys, const char *user) {
    char vs[sizeof g_dlf.vars]; memcpy(vs, g_dlf.vars, sizeof vs);
    snprintf(g_dlf.vars, sizeof g_dlf.vars, "{\"enable_thinking\": false}");
    char *r = dl_first(sys, NULL, user);
    memcpy(g_dlf.vars, vs, sizeof vs);
    return r;
}
/* o modelo terminou o raciocinio na resposta? (sem bloco de raciocinio: sempre) */
static const char *dl_after_think(const char *reply) {
    if (!g_dlf.think_mark || !*g_dlf.think_mark) return reply;
    const char *e = strstr(reply, g_dlf.think_mark);
    return e ? e + strlen(g_dlf.think_mark) : NULL;
}
static const char *dl_call_open(void) { return g_dlf.call_open ? g_dlf.call_open : ""; }
static const char *dl_call_close(void) { return g_dlf.call_close ? g_dlf.call_close : ""; }

/* katana dialect <gguf>: as pecas achadas no template (diagnostico) */
static void dl_show(const char *k, const char *v) {
    printf("%-12s ", k);
    for (const char *p = v ? v : "(nada)"; *p; p++) { if (*p == '\n') printf("\\n"); else if (*p == 1) printf("<NOME>"); else putchar(*p); }
    putchar('\n');
}
static void dl_form_print(const Tokenizer *tk) {
    if (!g_dlf.ok) { printf("dialeto: %s\n", g_dlf.err); return; }
    static const char *const kinds[] = {"nenhuma", "xml", "json", "gemma4", "glm"};
    dl_show("user_open", g_dlf.user_open); dl_show("user_gen", g_dlf.user_gen); dl_show("asst_close", g_dlf.asst_close);
    dl_show("call_open", g_dlf.call_open); dl_show("call_close", g_dlf.call_close);
    dl_show("tf_end", g_dlf.tf_end); dl_show("tf_user", g_dlf.tf_user); dl_show("tf_asst", g_dlf.tf_asst); dl_show("tf_tool", g_dlf.tf_tool);
    dl_show("res_close", g_dlf.res_close); dl_show("res_after", g_dlf.res_after);
    dl_show("res_open", g_dlf.res_open); dl_show("res_name", g_dlf.res_name); dl_show("res_join", g_dlf.res_join); printf("%-12s %d\n", "res_turn", g_dlf.res_turn);
    dl_show("think_head", g_dlf.think_head); dl_show("think_tail", g_dlf.think_tail); dl_show("call_sep0", g_dlf.call_sep0); dl_show("call_sep", g_dlf.call_sep);
    dl_show("answer_pre", g_dlf.answer_pre); dl_show("answer_off", g_dlf.answer_off);
    dl_show("think_open", g_dlf.think_open); dl_show("think_close", g_dlf.think_close);
    printf("%-12s %s\n%-12s %d\n%-12s %d\n", "call_kind", kinds[g_dlf.call_kind], "think", g_dlf.think, "trim_user", g_dlf.trim_user);
    printf("%-12s %d (%s)\n%-12s %d (%s)\n", "stop_answer", g_dlf.stop_answer, g_dlf.stop_answer >= 0 ? tk->tok[g_dlf.stop_answer] : "-",
           "stop_call", g_dlf.stop_call, g_dlf.stop_call >= 0 ? tk->tok[g_dlf.stop_call] : "-");
}
