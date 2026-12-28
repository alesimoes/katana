/* ---------- chamadas de ferramenta validas por construcao ----------
 * Quando o modelo abre uma chamada de ferramenta, um automato sobre o texto gerado diz se cada token ainda pode
 * virar uma chamada valida no formato nativo do modelo:
 *   - ChatML com XML (Qwen3.6): <tool_call>\n<function=NOME>\n<parameter=CHAVE>\nvalor\n</parameter>\n</function>\n</tool_call>
 *   - ChatML com JSON:          <tool_call>\n{"name": "NOME", "arguments": {...}}\n</tool_call>
 *   - Gemma 4:                  <|tool_call>call:NOME{chave:<|"|>texto<|"|>,n:3}<tool_call|>
 *   - GLM 4.5+:                 <tool_call>NOME<arg_key>CHAVE</arg_key><arg_value>valor</arg_value></tool_call>
 * O nome so pode ser de uma ferramenta que o agente tem; a chave so pode ser uma propriedade do esquema dessa
 * ferramenta, cada uma uma vez, e a chamada so fecha depois das obrigatorias. Valor de tipo array, object, integer,
 * number ou boolean segue a gramatica JSON do motor (forward.c); valor de texto fica LIVRE (texto cru ate o marcador
 * de fim do formato): nenhum byte de texto e proibido, ate o teto de tokens do argumento (pcap, ver cg_field_cap): passado
 * o teto, so o fecho do campo, da chamada e do turno passam, e o laco do agente recusa a chamada cortada (g_cg.capped).
 * TodoWrite.todos aceita o array JSON ou linhas de texto.
 * Uso preguicoso: o token sorteado normalmente so e conferido; so quando ele e recusado a mascara do vocabulario
 * e calculada e o token e sorteado de novo entre os permitidos. KATANA_CALL_GRAMMAR=0 desliga; =2 mostra as correcoes.
 * Depois que a chamada fecha, o turno so aceita espacos, outra chamada ou o fim do turno (os formatos nativos nao tem texto
 * depois das chamadas). Chamada improvisada (o modelo decide agir mas escreve <Bash>ls</Bash>, <ToolCall>, <tool_code>, um JSON
 * {"name": ...} sem o abridor): ver "chamada improvisada" mais abaixo. */
#define CG_MAXT 160
#define CG_MAXP 40
#define CG_NAME 64
#define CG_WS 2
enum { CGF_OFF, CGF_XML, CGF_JSON, CGF_G4, CGF_GLM };
typedef struct {
    char name[CG_NAME];
    int np;
    char pk[CG_MAXP][CG_NAME];
    signed char pt[CG_MAXP];      /* 0 texto livre, 1 valor JSON tipado, 2 JSON ou linhas (TodoWrite.todos) */
    int pn[CG_MAXP];              /* no da gramatica JSON do valor tipado */
    int pcap[CG_MAXP];            /* teto de tokens do valor (cg_field_cap) */
    uint64_t req;
} CgTool;

/* fases */
enum {
    CX_FUNC = 1, CX_LB, CX_NAME, CX_TAG, CX_PNAME, CX_VSTART, CX_STR, CX_JSON, CX_AFTERV, CX_END,
    CJ_JSON, CJ_END,
    CG_CALL, CG_GNAME, CG_KEY, CG_KEY2, CG_VSTART, CG_QOPEN, CG_GSTR, CG_GJSON, CG_SEP, CG_CLOSE,
    CG_OPEN, CG_DONE, CG_AFTER,
    CL_KCLOSE, CL_VOPEN          /* GLM: fecho da chave e abertura do valor */
};
typedef struct {
    int ph, pos, ws, n, tool, prop, qm, bare, opened, after;   /* after: 1 = depois do fecho so espacos, outra chamada ou fim */
    int vtok, close;              /* tokens do valor atual; 1 = passou do teto: so o fecho do campo, da chamada e do turno */
    uint64_t used;
    const char *force; int fpos;  /* teste: texto forcado no inicio (abre a chamada) */
    char nb[CG_NAME];
    GState js;                    /* por ultimo: as copias param no topo da pilha */
} CgState;

static struct {
    int fmt, nt, on, ready, budget, verbose, err;
    CgTool t[CG_MAXT];
    int jroot;
    CgState st;
    long checked, fixed, calls, gaveup, repairs;
    int fmax;                     /* KATANA_CALL_FIELD_MAX: 0 tabela (padrao), -1 sem teto, N teto unico */
    struct { int on, lim; char tool[CG_NAME], prop[CG_NAME]; } capped;   /* argumento cortado neste turno */
} g_cg;

static int g_cg_only_sys;          /* teste: 1 so as ferramentas do bloco <tools>; -1 sempre as da tabela */
static const char CG_TODO_TOOL[] = "TodoWrite", CG_TODO_PROP[] = "todos";
static const char CG_G4Q[] = "<|\"|>";

static int cg_typeclass(const char *schema) {
    char key[64]; const char *val, *p, *e;
    if (!schema || *schema != '{') return 0;
    for (p = schema + 1; (e = gs_member(p, key, sizeof key, &val)); p = e)
        if (!strcmp(key, "type")) {
            const int ty = *val == '"' ? gs_typename(val) : -1;
            return ty == GN_OBJ || ty == GN_ARR || ty == GN_NUM || ty == GN_INT || ty == GN_BOOL;
        }
    return 0;
}
/* Teto de tokens por argumento (o turno inteiro tem outro teto, bem maior). Um laco dentro de um campo de texto livre
 * (ex.: TodoWrite.todos repetindo a mesma linha por 29 mil tokens) termina aqui. Longos: conteudo de arquivo e textos
 * grandes; medios: comandos e pedidos; curtos: todo o resto das ferramentas da tabela. Ferramenta fora da tabela (MCP,
 * declarada so no prompt): medio. */
#define CG_CAP_LONG 16384
#define CG_CAP_MID 4096
#define CG_CAP_SHORT 1024
static const char *const g_cg_cap_long[] = { "Write.content", "Edit.new_string", "Edit.old_string", "Edit.edits",
    "Edit.insert_after", "NotebookEdit.new_source", "Workflow.script", "ExitPlanMode.plan", "Agent.prompt",
    "SubagentHandback.message", NULL };
static const char *const g_cg_cap_mid[] = { "Bash.command", "PowerShell.command", "Monitor.command", "SendInput.text",
    "SendMessage.message", "CronCreate.prompt", "ScheduleWakeup.prompt", "WebFetch.prompt",
    "ReportFindings.findings", "AskUserQuestion.questions", NULL };
static int cg_cap_in(const char *const *l, const char *tool, const char *prop) {
    const size_t tl = strlen(tool);
    for (int i = 0; l[i]; i++) if (!strncmp(l[i], tool, tl) && l[i][tl] == '.' && !strcmp(l[i] + tl + 1, prop)) return 1;
    return 0;
}
int ct_tool_info(int i, const char **name, const char **desc, const char **props, const char **req);
static int cg_field_cap(const char *tool, const char *prop) {
    if (g_cg.fmax > 0) return g_cg.fmax;
    if (cg_cap_in(g_cg_cap_long, tool, prop)) return CG_CAP_LONG;
    if (cg_cap_in(g_cg_cap_mid, tool, prop)) return CG_CAP_MID;
    { const int k = mod_tool_text(tool, prop); if (k >= 0) return k == 2 ? CG_CAP_LONG : k ? CG_CAP_MID : CG_CAP_SHORT; }      /* ferramenta de modulo: ela declara os textos longos */
    const char *nm, *ds, *pr, *rq;
    for (int i = 0; ct_tool_info(i, &nm, &ds, &pr, &rq); i++) if (!strcmp(nm, tool)) return CG_CAP_SHORT;
    return CG_CAP_MID;
}
static CgTool *cg_find(const char *name) {
    for (int i = 0; i < g_cg.nt; i++) if (!strcmp(g_cg.t[i].name, name)) return &g_cg.t[i];
    return NULL;
}
/* acrescenta uma ferramenta: props = objeto {"k": {schema}, ...}, req = array ["k", ...] (texto JSON) */
static void cg_add(const char *name, const char *props, const char *req) {
    if (g_cg.nt >= CG_MAXT || !name[0] || strlen(name) >= CG_NAME || cg_find(name)) return;
    CgTool *t = &g_cg.t[g_cg.nt++];
    memset(t, 0, sizeof *t);
    snprintf(t->name, sizeof t->name, "%s", name);
    char k[CG_NAME]; const char *v, *e, *p;
    if (props && *props == '{')
        for (p = props + 1; t->np < CG_MAXP && (e = gs_member(p, k, sizeof k, &v)); p = e) {
            const int i = t->np++;
            snprintf(t->pk[i], CG_NAME, "%s", k);
            t->pcap[i] = cg_field_cap(name, k);
            t->pt[i] = (signed char)cg_typeclass(v);
            if (!strcmp(name, CG_TODO_TOOL) && !strcmp(k, CG_TODO_PROP)) {
                /* linhas de texto ou array: o declarado, ou o do esquema completo se o prompt declara texto */
                Buf w = {0}; char k2[CG_NAME]; const char *v2 = NULL;
                buf_str(&w, "{"); buf_str(&w, CT_TODOWRITE_PROPS); buf_str(&w, "}");
                if (t->pt[i]) v2 = v; else if (!gs_member(w.p + 1, k2, sizeof k2, &v2)) v2 = NULL;
                t->pn[i] = v2 ? gn_build(v2, 0) : 0;
                free(w.p);
                t->pt[i] = 2;
                if (g_gr.n[t->pn[i]].type == GN_ARR) g_gr.n[t->pn[i]].ordered = 1;   /* aceita texto */
            } else if (t->pt[i]) t->pn[i] = gn_build(v, 0);
        }
    if (req && *req == '[')
        for (p = req + 1; (e = gs_elem(p, &v)); p = e) {
            if (*v != '"') continue;
            for (int i = 0; i < t->np; i++) {
                const size_t L = strlen(t->pk[i]);
                if (!strncmp(v + 1, t->pk[i], L) && v[1 + L] == '"') t->req |= 1ULL << i;
            }
        }
}
static void cg_add_parameters(const char *name, const char *params) {
    char k[64]; const char *v, *e, *p, *props = NULL, *req = NULL;
    if (params && *params == '{')
        for (p = params + 1; (e = gs_member(p, k, sizeof k, &v)); p = e) {
            if (!strcmp(k, "properties")) props = v;
            else if (!strcmp(k, "required")) req = v;
        }
    cg_add(name, props, req);
}
/* a ferramenta ja veio da tabela e o prompt tambem a declara (forma curta): valem as propriedades da tabela (o esquema inteiro,
 * entao qualquer argumento que a ferramenta aceita pode sair), mas a lista de obrigatorios e a do prompt, que foi o que o modelo
 * leu, e uma propriedade que o prompt declara como texto continua texto livre */
static void cg_merge_sys(CgTool *t, const char *params) {
    char k[64]; const char *v, *e, *p, *props = NULL, *req = NULL;
    if (!params || *params != '{') return;
    for (p = params + 1; (e = gs_member(p, k, sizeof k, &v)); p = e) {
        if (!strcmp(k, "properties")) props = v;
        else if (!strcmp(k, "required")) req = v;
    }
    if (props && *props == '{')
        for (p = props + 1; (e = gs_member(p, k, sizeof k, &v)); p = e) {
            int i = 0;
            while (i < t->np && strcmp(t->pk[i], k)) i++;
            if (i == t->np) {
                if (t->np >= CG_MAXP) continue;
                t->np++; snprintf(t->pk[i], CG_NAME, "%s", k);
                t->pcap[i] = cg_field_cap(t->name, k);
                t->pt[i] = (signed char)cg_typeclass(v);
                if (t->pt[i]) t->pn[i] = gn_build(v, 0);
            } else if (!cg_typeclass(v) && t->pt[i] != 2) t->pt[i] = 0;
        }
    if (req && *req == '[') {
        t->req = 0;
        for (p = req + 1; (e = gs_elem(p, &v)); p = e) {
            if (*v != '"') continue;
            for (int i = 0; i < t->np; i++) {
                const size_t L = strlen(t->pk[i]);
                if (!strncmp(v + 1, t->pk[i], L) && v[1 + L] == '"') t->req |= 1ULL << i;
            }
        }
    }
}

/* lista das ferramentas: primeiro todas as da tabela de src/tools com o esquema completo (o modelo chama pelo nome qualquer uma,
 * declarada ou nao, sem ToolSearch antes), depois as do bloco <tools> do prompt (as que a tabela nao tem entram; as que ela tem
 * so ajustam os obrigatorios e o que e texto livre) */
static void cg_setup(const char *sys) {
    g_cg.nt = 0; g_cg.err = 0;
    gr_reset();
    /* gemma4: o prompt ja tem as declaracoes nativas; as ferramentas declaradas vem do bloco JSON guardado na conversao */
    if (sys && g_cg.fmt == CGF_G4 && !strstr(sys, "<tools>") && g_g4_tools_json[0] && !g_cg_only_sys) sys = g_g4_tools_json;
    if (g_cg_only_sys <= 0) {
        const char *nm, *ds, *pr, *rq;
        for (int i = 0; ct_tool_info(i, &nm, &ds, &pr, &rq); i++) {
            if (strstr(ds, "(not implemented yet)")) continue;
            Buf a = {0}, b = {0};
            buf_str(&a, "{"); buf_str(&a, pr); buf_str(&a, "}");
            buf_str(&b, "["); buf_str(&b, rq); buf_str(&b, "]");
            cg_add(nm, a.p, b.p);
            free(a.p); free(b.p);
        }
    }
    if (sys) {
        static const char *pv[GN_MAXE]; static char names[GN_MAXE][64];
        int nt = 0;
        const char *intro = strstr(sys, "<tools></tools>");      /* a frase de abertura cita a marca antes do bloco de verdade */
        gr_tools_scan(intro ? intro + 15 : sys, pv, names, &nt);
        for (int i = 0; i < nt; i++) {
            CgTool *t = cg_find(names[i]);
            if (t) cg_merge_sys(t, pv[i]);
            else cg_add_parameters(names[i], pv[i]);
        }
    }
    if (g_cg_only_sys <= 0) {
        /* ferramentas dos servidores MCP ligados: o modelo as ve em cartoes, fora do bloco <tools>; sem isto a restricao
           nao deixaria o nome sair. Valem as duas grafias: servidor__ferramenta e mcp__servidor__ferramenta */
        for (int i = 0; i < g_nmcp; i++) for (int j = 0; j < g_mcp[i].ntools; j++) {
            char nm[200];
            snprintf(nm, sizeof nm, "%s__%s", g_mcp[i].name, g_mcp[i].tools[j].name);
            cg_add_parameters(nm, g_mcp[i].tools[j].schema);
            snprintf(nm, sizeof nm, "mcp__%s__%s", g_mcp[i].name, g_mcp[i].tools[j].name);
            cg_add_parameters(nm, g_mcp[i].tools[j].schema);
        }
    }
    g_cg.jroot = 0;
    if (g_cg.fmt == CGF_JSON && g_cg.nt > GN_MAXE) g_gr.err = 1;       /* o estado do enum tem GN_MAXE bits */
    if (g_cg.fmt == CGF_JSON && g_cg.nt && !g_gr.err) {      /* {"name": <enum>, "arguments": <objeto da ferramenta>} */
        const int root = gn_new(GN_OBJ), en = gn_new(GN_ENUM), dp = gn_new(GN_DISP);
        GNode *r = &g_gr.n[root];
        r->ordered = 1; r->np = 2; r->req = 3;
        r->pk = gr_alloc(sizeof(char *) * 2); r->pn = gr_alloc(sizeof(int) * 2);
        g_gr.n[en].ev = gr_alloc(sizeof(char *) * (size_t)g_cg.nt); g_gr.n[en].ne = g_cg.nt;
        g_gr.n[dp].dn = gr_alloc(sizeof(int) * (size_t)g_cg.nt); g_gr.n[dp].ne = g_cg.nt;
        if (!g_gr.err) {
            r->pk[0] = gr_dup("name", 4); r->pk[1] = gr_dup("arguments", 9);
            r->pn[0] = en; r->pn[1] = dp;
            for (int i = 0; i < g_cg.nt && !g_gr.err; i++) {
                const CgTool *t = &g_cg.t[i];
                char b[80]; const int n = snprintf(b, sizeof b, "\"%s\"", t->name);
                g_gr.n[en].ev[i] = gr_dup(b, (size_t)n);
                const int o = gn_new(GN_OBJ);
                GNode *on = &g_gr.n[o];
                on->np = t->np; on->req = t->req;
                on->pk = gr_alloc(sizeof(char *) * (size_t)(t->np + 1)); on->pn = gr_alloc(sizeof(int) * (size_t)(t->np + 1));
                if (g_gr.err) break;
                for (int k = 0; k < t->np; k++) {
                    on->pk[k] = gr_dup(t->pk[k], strlen(t->pk[k]));
                    on->pn[k] = t->pt[k] ? t->pn[k] : gn_new(GN_STR);
                }
                g_gr.n[dp].dn[i] = o;
            }
        }
        g_cg.jroot = root;
    }
    g_cg.err = g_gr.err || g_cg.nt == 0;
}

/* ---- passo do automato ---- */
static int cg_isws(unsigned c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }
static int cg_json_done(const GState *s) {
    if (s->sp == 0) return 1;
    char tmp[16];
    return gr_completion(s, tmp, sizeof tmp) == 0;
}
static void cg_json_begin(CgState *s, int node) {
    memset(&s->js, 0, offsetof(GState, f));
    gn_push(&s->js, GF_VAL, node);
}
/* um byte do valor JSON tipado; 1 = consumido, 0 = recusado, 2 = o valor ja terminou e o byte e do que vem depois */
static int cg_json_byte(CgState *s, unsigned char c) {
    if ((g_cg.budget && s->n >= g_cg.budget) || s->close) {     /* teste: orcamento do valor acabou, so o caminho mais curto ate o fim */
        char comp[256];
        const int cl = s->js.sp ? gr_completion(&s->js, comp, sizeof comp) : 0;
        if (cl == 0) return 2;
        if (cl < 0 || c != (unsigned char)comp[0]) return 0;
    }
    s->n++;
    if (s->js.sp == 0) return 2;
    GState tmp;
    memcpy(&tmp, &s->js, offsetof(GState, f) + sizeof(GFrame) * (size_t)s->js.sp);
    if (gn_step(&tmp, c)) { memcpy(&s->js, &tmp, offsetof(GState, f) + sizeof(GFrame) * (size_t)tmp.sp); return 1; }
    return cg_json_done(&s->js) ? 2 : 0;
}
/* casa nb+c com o comeco de alguma das opcoes (lista terminada em NULL); devolve o indice da completa ou -1 */
static int cg_name_byte(CgState *s, unsigned char c, const char *const *opt, int nopt, uint64_t skip, char term) {
    if (c == (unsigned char)term) {
        for (int i = 0; i < nopt; i++) if (!((skip >> (i & 63)) & 1) && (int)strlen(opt[i]) == s->pos && !strncmp(opt[i], s->nb, (size_t)s->pos)) return i;
        return -2;
    }
    if (s->pos + 1 >= CG_NAME) return -2;
    s->nb[s->pos] = (char)c;
    for (int i = 0; i < nopt; i++)
        if (!((skip >> (i & 63)) & 1) && (int)strlen(opt[i]) > s->pos && !strncmp(opt[i], s->nb, (size_t)s->pos + 1)) { s->pos++; return -1; }
    return -2;
}
static const char *cg_tool_names[CG_MAXT];
static uint64_t g_cg_skip;         /* nomes de ferramenta DESFAVORECIDOS pelo fluxo neste momento (bit = indice em cg_tool_names); agent/flow.c. Nunca proibe: so da o vies em cg_check */
static int g_cg_probe;             /* 1 so dentro da sonda de cg_check: o automato trata g_cg_skip como "fora"; fora da sonda ele aceita qualquer nome */
static float g_cg_bias = 3.0f;     /* penalidade (unidades de logit) dos tokens que so levam a ferramentas desfavorecidas; KATANA_FLOW_BIAS */
static const char *cg_prop_names(const CgTool *t, const char **out) { for (int i = 0; i < t->np; i++) out[i] = t->pk[i]; return NULL; }
/* literal com espacos antes (ate CG_WS) */
static int cg_lit(CgState *s, unsigned char c, const char *lit, int next) {
    if (s->pos == 0 && cg_isws(c)) return ++s->ws <= CG_WS;
    if (c != (unsigned char)lit[s->pos]) return 0;
    if (!lit[++s->pos]) { s->ph = next; s->pos = 0; s->ws = 0; }
    return 1;
}
static void cg_enter(CgState *s, int ph) { s->ph = ph; s->pos = 0; s->ws = 0; s->n = 0; s->qm = 0; }

static int cg_step_xml(CgState *s, unsigned char c);
static int cg_step_g4(CgState *s, unsigned char c);
static void cg_start(CgState *s, int before_opener);
/* primeira fase depois do abridor */
static int cg_first_phase(void) { return g_cg.fmt == CGF_XML ? CX_FUNC : g_cg.fmt == CGF_JSON ? CJ_JSON : g_cg.fmt == CGF_GLM ? CX_NAME : CG_CALL; }

static int cg_step(CgState *s, unsigned char c) {
    if (s->ph == CG_DONE) return 1;
    if (s->force && s->force[s->fpos]) { if (c != (unsigned char)s->force[s->fpos]) return 0; s->fpos++; }
    if (s->ph == CG_AFTER) {      /* depois da chamada: espacos, outra chamada ou o fim do turno */
        static const char *const A[] = {"<|tool_response>", "<turn|>", "<|im_end|>", "<|endoftext|>", "<|observation|>", "<|user|>", NULL};
        const char *op = g_cg.fmt == CGF_G4 ? "<|tool_call>" : "<tool_call>";
        if (s->pos == 0 && cg_isws(c)) return 1;
        if (s->pos + 1 >= CG_NAME) return 0;
        s->nb[s->pos++] = (char)c;
        const size_t L = (size_t)s->pos;
        if (!s->close && strlen(op) >= L && !memcmp(op, s->nb, L)) {      /* argumento cortado: nenhuma chamada nova */
            if (!op[L]) { cg_start(s, 0); s->after = 1; }       /* outra chamada */
            return 1;
        }
        for (int i = 0; A[i]; i++) if (strlen(A[i]) >= L && !memcmp(A[i], s->nb, L)) { if (!A[i][L]) { s->ph = CG_DONE; s->after = 0; } return 1; }
        return 0;
    }
    if (s->ph == CG_OPEN) {
        const char *op = g_cg.fmt == CGF_G4 ? "<|tool_call>" : "<tool_call>";
        if (s->pos == 0 && cg_isws(c)) return 1;                /* conserto tardio: quebra de linha antes do abridor */
        if (c != (unsigned char)op[s->pos]) return 0;
        if (!op[++s->pos]) { s->opened = 1; cg_enter(s, cg_first_phase()); if (g_cg.fmt == CGF_JSON) cg_json_begin(s, g_cg.jroot); }
        return 1;
    }
    if (g_cg.fmt == CGF_JSON) {
        if (s->ph == CJ_JSON) {
            if (s->js.sp == 0) { cg_enter(s, CJ_END); return cg_lit(s, c, "</tool_call>", CG_DONE); }
            /* teste: orcamento por valor (texto ou numero aberto no topo) e total; o forcado nao conta */
            const int top = s->js.sp ? s->js.f[s->js.sp - 1].t : -1, inval = top == GF_STR || top == GF_NUM;
            const int forcing = s->force && s->force[s->fpos];
            if (!forcing && ((g_cg.budget && ((inval && s->n >= g_cg.budget) || s->ws >= g_cg.budget * 40)) || s->close)) {
                char comp[256]; const int cl = gr_completion(&s->js, comp, sizeof comp);
                if (cl > 0 && c != (unsigned char)comp[0]) return 0;
            }
            if (!forcing) { s->n = inval ? s->n + 1 : 0; s->ws++; }
            if (!gn_step(&s->js, c)) return 0;
            return 1;
        }
        return cg_lit(s, c, "</tool_call>", CG_DONE);
    }
    return g_cg.fmt == CGF_G4 ? cg_step_g4(s, c) : cg_step_xml(s, c);
}

static int cg_step_xml(CgState *s, unsigned char c) {
    const int glm = g_cg.fmt == CGF_GLM;       /* GLM: as mesmas fases, com as marcas dele */
    const char *PEND = glm ? "</arg_value>" : "</parameter>";
    for (;;) {
        const CgTool *t = s->tool >= 0 ? &g_cg.t[s->tool] : NULL;
        switch (s->ph) {
        case CX_FUNC: return cg_lit(s, c, "<function=", CX_NAME);
        case CX_NAME: {
            if (glm && s->pos == 0 && cg_isws(c)) return ++s->ws <= CG_WS;
            /* GLM: o nome termina no primeiro '<' (ou numa quebra de linha, como alguns templates escrevem) */
            const char term = !glm ? '>' : c == '\n' ? '\n' : '<';
            const int r = cg_name_byte(s, c, cg_tool_names, g_cg.nt, g_cg_probe ? g_cg_skip : 0, term);
            if (r == -2) return 0;
            if (r >= 0) {
                s->tool = r; s->used = 0; cg_enter(s, CX_TAG);
                if (glm && term == '<') { s->nb[0] = '<'; s->pos = 1; }      /* o '<' ja e da marca seguinte */
            }
            return 1;
        }
        case CX_TAG: {                  /* <parameter= ou </function> (este so com as obrigatorias) */
            if (s->pos == 0 && cg_isws(c)) return ++s->ws <= CG_WS;
            const uint64_t all = t->np >= 64 ? ~0ULL : (1ULL << t->np) - 1;
            const int canp = !s->close && (s->used & all) != all, canf = s->close || !(t->req & ~s->used);
            const char *L[2] = { glm ? "<arg_key>" : "<parameter=", glm ? "</tool_call>" : "</function>" };
            int ok = 0;
            for (int i = 0; i < 2; i++) if ((i ? canf : canp) && L[i][s->pos] == (char)c && !strncmp(L[i], s->nb, (size_t)s->pos)) ok = 1;
            if (!ok) return 0;
            s->nb[s->pos++] = (char)c;
            if (canp && (int)strlen(L[0]) == s->pos && !memcmp(s->nb, L[0], (size_t)s->pos)) cg_enter(s, CX_PNAME);
            else if (canf && (int)strlen(L[1]) == s->pos && !memcmp(s->nb, L[1], (size_t)s->pos)) cg_enter(s, glm || !s->opened ? CG_DONE : CX_END);
            return 1;
        }
        case CX_PNAME: {
            const char *pn[CG_MAXP]; cg_prop_names(t, pn);
            const int r = cg_name_byte(s, c, pn, t->np, s->used, glm ? '<' : '>');
            if (r == -2) return 0;
            if (r >= 0) {
                s->prop = r; s->used |= 1ULL << r;
                if (glm) cg_enter(s, CL_KCLOSE);
                else if (t->pt[r]) { cg_enter(s, CX_VSTART); cg_json_begin(s, t->pn[r]); }
                else cg_enter(s, CX_STR);
            }
            return 1;
        }
        case CL_KCLOSE:                 /* GLM: o resto de </arg_key> */
            if (c != (unsigned char)"/arg_key>"[s->pos]) return 0;
            if (!"/arg_key>"[++s->pos]) cg_enter(s, CL_VOPEN);
            return 1;
        case CL_VOPEN: {                /* GLM: <arg_value>; o valor de texto comeca logo depois */
            const int r = cg_lit(s, c, "<arg_value>", CX_STR);
            if (r && s->ph == CX_STR) {
                s->n = 0;
                if (t->pt[s->prop]) { cg_enter(s, CX_VSTART); cg_json_begin(s, t->pn[s->prop]); }
            }
            return r;
        }
        case CX_VSTART:                 /* valor tipado: espacos, depois JSON (ou linhas de texto em todos) */
            if (cg_isws(c)) return ++s->ws <= CG_WS;
            if (t->pt[s->prop] == 2 && c != '[') { cg_enter(s, CX_STR); continue; }
            if (t->pt[s->prop] == 2) { cg_enter(s, CX_LB); return 1; }   /* "[x] passo" ou array JSON: decide em seguida */
            cg_enter(s, CX_JSON);
            continue;
        case CX_LB: {                   /* depois de '[': "[x]" "[>]" "[~]" "[ ]" sao linhas; o resto e JSON */
            if (s->pos == 0 && c && strchr("xX>~ ", c)) { s->nb[0] = (char)c; s->pos = 1; return 1; }
            const int lines = s->pos == 1 && c == ']';
            char pend[3] = { '[', s->nb[0], (char)c }; const int np = s->pos == 1 ? 3 : 2;
            if (np == 2) pend[1] = (char)c;
            if (lines) { cg_enter(s, CX_STR); s->n = 3; return 1; }
            cg_enter(s, CX_JSON);
            for (int i = 0; i < np; i++) { const int r = cg_json_byte(s, (unsigned char)pend[i]); if (r != 1) return 0; }
            return 1;
        }
        case CX_JSON: {
            const int r = cg_json_byte(s, c);
            if (r == 2) { cg_enter(s, CX_AFTERV); continue; }
            return r;
        }
        case CX_AFTERV: return cg_lit(s, c, PEND, CX_TAG);
        case CX_STR:                    /* texto livre ate </parameter> */
            if (((g_cg.budget && s->n >= g_cg.budget) || s->close) && c != (unsigned char)PEND[s->pos]) return 0;
            s->n++;
            if (c == (unsigned char)PEND[s->pos]) { if (!PEND[++s->pos]) cg_enter(s, CX_TAG); }
            else s->pos = c == '<';
            return 1;
        case CX_END: return cg_lit(s, c, "</tool_call>", CG_DONE);
        default: return 0;
        }
    }
}

/* Gemma 4: valor tipado escrito com <|"|> no lugar das aspas e chaves sem aspas; traduz para JSON e passa na gramatica */
static int cg_g4_feed(CgState *s, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        const int r = cg_json_byte(s, (unsigned char)b[i]);
        if (r != 1) return r;
    }
    return 1;
}
static int cg_g4_content(CgState *s, unsigned char c) {
    const GFrame *f = s->js.sp ? &s->js.f[s->js.sp - 1] : NULL;
    if (f && (f->t == GF_KEY || f->t == GF_STR) && s->bare && c == ':') { s->bare = 0; return cg_g4_feed(s, "\":", 2); }
    if (f && f->t == GF_STR) {                      /* texto: escapa como JSON */
        char e[8]; int n = 0;
        if (c == '"' || c == '\\') { e[n++] = '\\'; e[n++] = (char)c; }
        else if (c == '\n') { e[n++] = '\\'; e[n++] = 'n'; }
        else if (c == '\t') { e[n++] = '\\'; e[n++] = 't'; }
        else if (c == '\r') { e[n++] = '\\'; e[n++] = 'r'; }
        else if (c < 0x20) n = snprintf(e, sizeof e, "\\u%04x", c);
        else e[n++] = (char)c;
        return cg_g4_feed(s, e, n);
    }
    if (f && f->t == GF_OBJ && (f->ph == 0 || f->ph == 3) && (isalnum(c) || c == '_')) {   /* chave sem aspas */
        s->bare = 1;
        const char e[2] = { '"', (char)c };
        return cg_g4_feed(s, e, 2);
    }
    return cg_json_byte(s, c);
}
/* o valor JSON aceitaria uma aspa agora? (so entao <|"|> pode comecar; depois de um numero, nao) */
static int cg_quote_ok(const CgState *s) {
    if (s->js.sp == 0) return 0;
    GState tmp;
    memcpy(&tmp, &s->js, offsetof(GState, f) + sizeof(GFrame) * (size_t)s->js.sp);
    return gn_step(&tmp, '"');
}
static int cg_step_g4(CgState *s, unsigned char c) {
    for (;;) {
        const CgTool *t = s->tool >= 0 ? &g_cg.t[s->tool] : NULL;
        switch (s->ph) {
        case CG_CALL: return cg_lit(s, c, "call:", CG_GNAME);
        case CG_GNAME: {
            const int r = cg_name_byte(s, c, cg_tool_names, g_cg.nt, g_cg_probe ? g_cg_skip : 0, '{');
            if (r == -2) return 0;
            if (r >= 0) { s->tool = r; s->used = 0; cg_enter(s, CG_KEY); }
            return 1;
        }
        case CG_KEY: case CG_KEY2: {
            if (s->ph == CG_KEY && s->pos == 0 && c == '}') { if ((t->req & ~s->used) && !s->close) return 0; cg_enter(s, CG_CLOSE); return 1; }
            if (s->close) return 0;
            const char *pn[CG_MAXP]; cg_prop_names(t, pn);
            const int r = cg_name_byte(s, c, pn, t->np, s->used, ':');
            if (r == -2) return 0;
            if (r >= 0) {
                s->prop = r; s->used |= 1ULL << r;
                if (t->pt[r]) { cg_enter(s, CG_VSTART); cg_json_begin(s, t->pn[r]); s->bare = 0; }
                else cg_enter(s, CG_QOPEN);
            }
            return 1;
        }
        case CG_QOPEN: { const int r = cg_lit(s, c, CG_G4Q, CG_GSTR); if (s->ph == CG_GSTR) s->nb[0] = 0; return r; }
        case CG_VSTART:
            if (t->pt[s->prop] == 2 && c == '<') { cg_enter(s, CG_QOPEN); continue; }   /* todos como texto */
            cg_enter(s, CG_GJSON);
            continue;
        case CG_GSTR:                    /* texto livre ate <|"|> */
            if (((g_cg.budget && s->n >= g_cg.budget) || s->close) && c != (unsigned char)CG_G4Q[s->pos]) return 0;
            s->n++;
            if (c == (unsigned char)CG_G4Q[s->pos]) { if (!CG_G4Q[++s->pos]) { cg_enter(s, CG_SEP); return 1; } }
            else s->pos = c == '<';
            {   /* os marcadores de chamada e de resposta nao podem aparecer no texto: o leitor da chamada cortaria ali
                   (no Gemma 4 sao um token so, o modelo pode sorteia-los dentro de um valor) */
                const size_t W = sizeof s->nb - 1, l = strlen(s->nb);
                if (l == W) memmove(s->nb, s->nb + 1, W - 1);
                s->nb[l == W ? W - 1 : l] = (char)c; s->nb[l == W ? W : l + 1] = 0;
                static const char *const bad[] = {"<tool_call|>", "<|tool_call>", "<|tool_response>", NULL};
                const size_t nl = strlen(s->nb);
                for (int i = 0; bad[i]; i++) { const size_t bl = strlen(bad[i]); if (nl >= bl && !memcmp(s->nb + nl - bl, bad[i], bl)) return 0; }
            }
            return 1;
        case CG_GJSON: {
            /* <|"|> vira aspas; um prefixo dele fica pendente ate decidir */
            if (c == (unsigned char)CG_G4Q[s->qm] && (s->qm || cg_quote_ok(s))) {
                if (!CG_G4Q[++s->qm]) { s->qm = 0; const int r = cg_json_byte(s, '"'); if (r == 2) { cg_enter(s, CG_SEP); continue; } return r; }
                return 1;
            }
            if (s->qm) {                 /* nao era o marcador: os bytes pendentes sao conteudo */
                const int q = s->qm; s->qm = 0;
                for (int i = 0; i < q; i++) { const int r = cg_g4_content(s, (unsigned char)CG_G4Q[i]); if (r != 1) return 0; }
                if (c == '<') { s->qm = 1; return 1; }
            }
            const int r = cg_g4_content(s, c);
            if (r == 2) { cg_enter(s, CG_SEP); continue; }
            return r;
        }
        case CG_SEP:
            if (c == ',' && !s->close) { cg_enter(s, CG_KEY2); return 1; }
            if (c == '}') { if ((t->req & ~s->used) && !s->close) return 0; cg_enter(s, CG_CLOSE); return 1; }
            return 0;
        case CG_CLOSE: return cg_lit(s, c, "<tool_call|>", CG_DONE);
        default: return 0;
        }
    }
}

static int cg_bytes(CgState *s, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (s->ph == CG_DONE) { if (s->after != 1) return 1; s->ph = CG_AFTER; s->pos = 0; }
        if (!cg_step(s, (unsigned char)b[i])) return 0;
    }
    if (s->ph == CG_DONE && s->after == 1) { s->ph = CG_AFTER; s->pos = 0; }
    return 1;
}
static size_t cg_size(const CgState *s) { return offsetof(CgState, js) + offsetof(GState, f) + sizeof(GFrame) * (size_t)s->js.sp; }

/* estado inicial: logo depois do abridor (opened=1) ou antes dele (CG_OPEN, usado pelo teste que forca a abertura) */
static void cg_start(CgState *s, int before_opener) {
    memset(s, 0, offsetof(CgState, js) + offsetof(GState, f));
    s->tool = -1; s->prop = -1;
    if (before_opener) { s->ph = CG_OPEN; return; }
    s->opened = 1;
    cg_enter(s, cg_first_phase());
    if (g_cg.fmt == CGF_JSON) cg_json_begin(s, g_cg.jroot);
}
/* prepara as ferramentas para o formato; 0 se nao ha o que restringir */
static int cg_prepare(int fmt, const char *sys) {
    g_cg.fmt = fmt;
    cg_setup(sys);
    for (int i = 0; i < g_cg.nt; i++) cg_tool_names[i] = g_cg.t[i].name;
    return !g_cg.err;
}

/* ---- amostragem preguicosa ---- */
static int cg_tok_ok(const CgState *s, int t) {
    const int n = g_gr.tlen[t];
    if (n <= 0) return s->ph == CG_DONE || s->ph == CG_AFTER;     /* tokens de controle: fim de turno */
    const char *b = g_gr.tt + g_gr.toff[t];
    if ((s->ph == CX_STR || s->ph == CG_GSTR) && s->pos == 0 && !g_cg.budget && !s->close && !memchr(b, '<', (size_t)n) && !(s->force && s->force[s->fpos])) return 1;
    CgState tmp;
    memcpy(&tmp, s, cg_size(s));
    return cg_bytes(&tmp, b, n);
}
/* t0 foi sorteado normalmente; se a chamada nao aceita, sorteia de novo so entre os tokens que ela aceita */
static int cg_tok_ok_probe(const CgState *s, int t) { g_cg_probe = 1; const int r = cg_tok_ok(s, t); g_cg_probe = 0; return r; }
static int cg_check(const float *lg, int V, float temp, int t0) {
    if (!g_cg.on) return t0;
    lg = smp_view(lg);                        /* reamostra sobre os logits ja processados pelo sampler (nunca devolve o que ele cortou) */
    g_cg.checked++;
    /* vies suave do fluxo: no nome da ferramenta, o token que so leva a ferramentas desfavorecidas perde g_cg_bias de logit; nunca e excluido */
    const int soft = g_cg_skip && (g_cg.st.ph == CX_FUNC || g_cg.st.ph == CX_NAME || g_cg.st.ph == CG_CALL || g_cg.st.ph == CG_GNAME);
    if (!soft && t0 >= 0 && t0 < V && cg_tok_ok(&g_cg.st, t0)) return t0;
    int idx[TOP_K]; float val[TOP_K]; int k = 0;
    const int want = temp <= 0.0f ? 1 : (g_top_k > 0 && g_top_k < TOP_K ? g_top_k : TOP_K);
    for (int t = 0; t < V; t++) {
        if (k == want && lg[t] <= val[k - 1]) continue;      /* o escore so desce (sc <= lg), entao este corte e seguro */
        if (!cg_tok_ok(&g_cg.st, t)) continue;
        const float sc = soft && !cg_tok_ok_probe(&g_cg.st, t) ? lg[t] - g_cg_bias : lg[t];
        if (k == want && sc <= val[k - 1]) continue;
        int j = k < want ? k++ : k - 1;
        while (j > 0 && val[j - 1] < sc) { val[j] = val[j - 1]; idx[j] = idx[j - 1]; j--; }
        val[j] = sc; idx[j] = t;
    }
    if (k == 0) { g_cg.gaveup++; g_cg.on = 0; return t0; }
    g_cg.fixed++;
    int r = idx[0];
    if (temp > 0.0f && k > 1) {
        for (int i = 0; i < k; i++) val[i] /= temp;
        softmax(val, k);
        const float u = smp_rand01(); float acc = 0.0f;
        r = idx[k - 1];
        for (int i = 0; i < k; i++) { acc += val[i]; if (u < acc) { r = idx[i]; break; } }
    }
    if (g_cg.verbose) fprintf(stderr, "[call grammar: token %d -> %d]\n", t0, r);
    return r;
}

static int cg_fmt_of(void) {
    const char *e = getenv("KATANA_CALL_GRAMMAR");
    if (e && !strcmp(e, "0")) return CGF_OFF;
    switch (g_dlf.call_kind) {      /* a forma da chamada achada no template (src/engine/dialect_parts.c) */
        case DLC_G4: return CGF_G4;
        case DLC_XML: return CGF_XML;
        case DLC_JSON: return CGF_JSON;
        case DLC_GLM: return CGF_GLM;
        default: return CGF_OFF;
    }
}
static void ps_turn_begin(void);
static void cg_ps_post(const Buf *cap);
static void cg_ps_sync(const Buf *cap, int skip);
/* inicio de uma geracao do agente; 1 se o formato e restringido aqui (senao a geracao segue livre em forward.c) */
static int cg_turn_begin(const Config *c, const Tokenizer *tk, int V) {
    g_cg.on = 0;
    memset(&g_cg.capped, 0, sizeof g_cg.capped);
    if (!g_agent_sys) return g_cg.ready = 0;
    const int fmt = cg_fmt_of();
    g_cg.ready = fmt != CGF_OFF;
    if (!g_cg.ready) return 0;
    g_cg.fmt = fmt;
    const char *e = getenv("KATANA_CALL_GRAMMAR");
    g_cg.verbose = e && !strcmp(e, "2");
    const char *bd = getenv("KATANA_CALL_GRAMMAR_BUDGET");     /* teste: bytes no maximo por valor */
    g_cg.budget = bd ? atoi(bd) : 0;
    const char *fm = getenv("KATANA_CALL_FIELD_MAX");          /* 0 desliga o teto por argumento; N = teto unico (teste) */
    g_cg.fmax = fm && *fm ? (atoi(fm) > 0 ? atoi(fm) : -1) : 0;
    static int forced;
    const char *fo = getenv("KATANA_CALL_FORCE");               /* teste: forca a abertura (e o comeco) da primeira chamada */
    if (fo && *fo && !forced) {
        forced = 1;
        gr_prepare(tk, V);
        if (cg_prepare(fmt, g_agent_sys)) { cg_start(&g_cg.st, 1); g_cg.st.force = fo; g_cg.st.after = 1; g_cg.on = 1; g_cg.calls++; }
    }
    ps_turn_begin();
    return 1;
}
/* token aceito: avanca o automato, ou liga quando o modelo abre uma chamada (fora do raciocinio) */
/* o automato esta dentro do valor de um argumento? (JSON: texto ou numero aberto no topo da pilha) */
static int cg_in_value(const CgState *s) {
    switch (s->ph) {
    case CX_VSTART: case CX_LB: case CX_STR: case CX_JSON: case CG_VSTART: case CG_QOPEN: case CG_GSTR: case CG_GJSON: return 1;
    case CJ_JSON: { const int top = s->js.sp ? s->js.f[s->js.sp - 1].t : -1; return top == GF_STR || top == GF_NUM; }
    default: return 0;
    }
}
/* conta os tokens do valor atual; passou do teto do argumento: liga o fecho forcado e anota o corte */
static void cg_count_value(CgState *s) {
    if (g_cg.fmax < 0 || (s->force && s->force[s->fpos])) return;
    if (!cg_in_value(s)) { s->vtok = 0; return; }
    s->vtok++;
    if (s->close) return;
    const CgTool *t = g_cg.fmt != CGF_JSON && s->tool >= 0 && s->prop >= 0 ? &g_cg.t[s->tool] : NULL;
    const int lim = t ? t->pcap[s->prop] : g_cg.fmax > 0 ? g_cg.fmax : CG_CAP_LONG;
    if (lim <= 0 || s->vtok < lim) return;
    s->close = 1;
    g_cg.capped.on = 1; g_cg.capped.lim = lim;
    snprintf(g_cg.capped.tool, sizeof g_cg.capped.tool, "%s", t ? t->name : "");
    snprintf(g_cg.capped.prop, sizeof g_cg.capped.prop, "%s", t ? t->pk[s->prop] : "");
    fprintf(stderr, "\n%s[argumento cortado em %d tokens]%s\n", CE(C_DIM), lim, CE(C_RESET));
}
static void cg_after(const Tokenizer *tk, int V, const Buf *cap, int t, int thinking) {
    if (!g_cg.ready) return;
    if (g_cg.on) {
        const int n = t >= 0 && t < g_gr.V ? g_gr.tlen[t] : 0;
        if (n > 0 && !cg_bytes(&g_cg.st, g_gr.tt + g_gr.toff[t], n)) { g_cg.on = 0; g_cg.gaveup++; }
        else cg_count_value(&g_cg.st);
        if (g_cg.st.ph == CG_DONE) g_cg.on = 0;
        cg_ps_sync(cap, 1);
        return;
    }
    if (!cap || !cap->p) return;
    if (thinking) { cg_ps_sync(cap, 1); return; }
    const char *op = g_cg.fmt == CGF_G4 ? "<|tool_call>" : "<tool_call>";
    const size_t ol = strlen(op);
    gr_prepare(tk, V);
    const int tl = t >= 0 && t < g_gr.V ? g_gr.tlen[t] : 0;
    if (cap->n < ol) { cg_ps_post(cap); return; }
    /* o abridor termina dentro do ultimo token */
    size_t from = cap->n >= ol + (size_t)tl ? cap->n - ol - (size_t)tl : 0;
    const char *hit = NULL;
    for (size_t i = from; i + ol <= cap->n; i++) if (!memcmp(cap->p + i, op, ol)) hit = cap->p + i;
    if (!hit) { cg_ps_post(cap); return; }
    cg_ps_sync(cap, 1);
    if (!cg_prepare(g_cg.fmt, g_agent_sys)) return;
    cg_start(&g_cg.st, 0); g_cg.st.after = 1;
    g_cg.on = 1; g_cg.calls++;
    const char *rest = hit + ol;
    if (rest < cap->p + cap->n && !cg_bytes(&g_cg.st, rest, (int)(cap->p + cap->n - rest))) { g_cg.on = 0; g_cg.gaveup++; }
    if (g_cg.st.ph == CG_DONE) g_cg.on = 0;
}

/* ---- turno so de texto (N11, docs/tools.md "Guaranteed final answer") ----
 * Com g_cg_textonly ligado, a geracao do agente nao pode abrir chamada de ferramenta: fora do raciocinio, todo token que completaria
 * um abridor (<tool_call>, <|tool_call>, <function=) e recusado e o token e
 * sorteado de novo entre os outros, do mesmo jeito preguicoso de cg_check. Vale para todos os formatos do laco, inclusive GLM
 * (abre com <tool_call>) e os que nao tem gramatica de chamada. O laco liga para um turno (plano completo, lista repetida sem
 * mudanca, ultima rodada, resposta final que faltou) e desliga depois. */
static int g_cg_textonly;
static long g_cg_to_fixed;
#define CG_TO_TAIL 15
static int cg_to_bad(const char *tail, int tn, const char *b, int n) {
    static const char *const op[] = {"<tool_call>", "<|tool_call>", "<function=", NULL};
    char w[CG_TO_TAIL + 260];
    if (n <= 0) return 0;
    if (n > 250) n = 250;
    memcpy(w, tail, (size_t)tn); memcpy(w + tn, b, (size_t)n);
    const int L = tn + n;
    for (int i = 0; op[i]; i++) {
        const int ol = (int)strlen(op[i]);
        for (int k = 0; k + ol <= L; k++) if (k + ol > tn && !memcmp(w + k, op[i], (size_t)ol)) return 1;      /* o abridor termina dentro do token novo */
    }
    return 0;
}
static int cg_to_tok_ok(const char *tail, int tn, int t) {
    if (t < 0 || t >= g_gr.V) return 1;
    return !cg_to_bad(tail, tn, g_gr.tt + g_gr.toff[t], g_gr.tlen[t]);
}
static int cg_textonly_check(const Tokenizer *tk, const float *lg, int V, float temp, int t0, const Buf *cap, int thinking) {
    if (!g_cg_textonly || thinking) return t0;
    gr_prepare(tk, V);
    const int tn = cap && cap->p ? (int)(cap->n < CG_TO_TAIL ? cap->n : CG_TO_TAIL) : 0;
    const char *tail = tn ? cap->p + cap->n - tn : "";
    if (cg_to_tok_ok(tail, tn, t0)) return t0;
    lg = smp_view(lg);
    int best = -1; float bv = -1e30f;
    int idx[TOP_K]; float val[TOP_K]; int k = 0;
    const int want = temp <= 0.0f ? 1 : (g_top_k > 0 && g_top_k < TOP_K ? g_top_k : TOP_K);
    for (int t = 0; t < V; t++) {
        if (k == want && lg[t] <= val[k - 1]) continue;
        if (!cg_to_tok_ok(tail, tn, t)) continue;
        int j = k < want ? k++ : k - 1;
        while (j > 0 && val[j - 1] < lg[t]) { val[j] = val[j - 1]; idx[j] = idx[j - 1]; j--; }
        val[j] = lg[t]; idx[j] = t;
        if (lg[t] > bv) { bv = lg[t]; best = t; }
    }
    if (k == 0) return t0;
    g_cg_to_fixed++;
    int r = best;
    if (temp > 0.0f && k > 1) {
        for (int i = 0; i < k; i++) val[i] /= temp;
        softmax(val, k);
        const float u = smp_rand01(); float acc = 0.0f;
        r = idx[k - 1];
        for (int i = 0; i < k; i++) { acc += val[i]; if (u < acc) { r = idx[i]; break; } }
    }
    if (g_cg.verbose) fprintf(stderr, "[text only: token %d -> %d]\n", t0, r);
    return r;
}
/* teste sem modelo: o texto inteiro, partido em pedacos de step bytes como tokens, passa sem completar abridor? */
static int cg_to_text_ok(const char *txt, int step) {
    const int L = (int)strlen(txt);
    for (int i = 0; i < L; i += step) {
        const int n = i + step <= L ? step : L - i;
        const int tn = i < CG_TO_TAIL ? i : CG_TO_TAIL;
        if (cg_to_bad(txt + i - tn, tn, txt + i, n)) return 0;
    }
    return 1;
}

/* ---- chamada improvisada ----
 * O modelo decide agir mas escreve um envelope inventado: <Bash>ls</Bash>, <ToolCall>Read</ToolCall>, <tool_code>, <function=..>
 * sem o abridor, um JSON {"name": "Read", ...} solto. A gramatica so liga depois do abridor nativo, entao isso passava direto.
 * Um leitor barato acompanha o texto da resposta (fora do raciocinio e fora de blocos ``` cercados): um trecho candidato comeca
 * com '<' ou '{' no inicio da linha ou depois de espaco ou pontuacao (".:!?)"); "List<T>", "`<Bash>`" nao comecam trecho. O trecho
 * vale se o nome depois de '<' e uma ferramenta que o agente tem (lista de cg_setup: tabela, bloco <tools> e MCP; maiusculas
 * contam) ou uma palavra de chamada (tool_call, ToolCall, tool_code, function, invoke...; maiusculas nao contam), ou se o JSON
 * comeca com "name"/"tool"/"tool_name"/"function" e o valor e o nome de uma ferramenta. Dois consertos:
 *   - cedo (antes de aceitar o token): o texto ja aceito do trecho ainda e comeco do abridor nativo ("<", "<tool") e o token novo
 *     desviaria para o envelope inventado ("Bash", "Tool", "_code"). O token e trocado pelo resto do abridor nativo (forcado) e a
 *     gramatica segue dali: volta ao comeco do trecho sem desfazer nada no cache, porque o que ja entrou e comum aos dois.
 *   - tarde (o trecho inventado ja entrou: "<B" + "ash>", JSON solto): o abridor nativo e forcado logo depois, em linha nova; o
 *     texto inventado fica antes da chamada, como texto. Voltar o cache exigiria desfazer o estado recorrente (DeltaNet) no meio
 *     da geracao; o texto da resposta continua igual ao que o cache viu.
 * Cada conserto grava uma linha "[call repair]" no registro do agente (when=early|late, fmt, n=total do processo, o trecho).
 */
typedef struct { int fence, bt, ls; long span; char prev; } PsScan;
static struct { PsScan sc; size_t off; int named; const char *sys; } g_ps;
static const char *const CG_TAGW[] = {"tool_call", "tool_calls", "toolcall", "toolcalls", "tool_code", "tool_use", "tooluse", "function_call",
                                      "functioncall", "function", "functions", "invoke", "tool", NULL};
static const char *const CG_JKEY[] = {"name", "tool", "tool_name", "function", NULL};
static void ps_scan_reset(PsScan *p) { p->fence = 0; p->bt = 0; p->ls = 1; p->span = -1; p->prev = '\n'; }
static void ps_turn_begin(void) {
    ps_scan_reset(&g_ps.sc); g_ps.off = 0; g_ps.named = 0;
}
static int ps_wc(char c) { return isalnum((unsigned char)c) || c == '_' || c == '-'; }
static int ps_names(void) {         /* a lista de ferramentas do turno (uma vez por geracao) */
    if (!g_ps.named) g_ps.named = cg_prepare(g_cg.fmt, g_ps.sys ? g_ps.sys : g_agent_sys) ? 1 : -1;
    return g_ps.named > 0;
}
/* w (n bytes) e uma palavra de chamada ou o nome de uma ferramenta; pre: basta ser comeco de uma delas */
static int ps_word(const char *w, size_t n, int pre) {
    for (int i = 0; CG_TAGW[i]; i++) { const size_t L = strlen(CG_TAGW[i]); if ((pre ? n <= L : n == L) && !strncasecmp(CG_TAGW[i], w, n)) return 1; }
    if (!ps_names()) return 0;
    for (int i = 0; i < g_cg.nt; i++) { const size_t L = strlen(g_cg.t[i].name); if ((pre ? n <= L : n == L) && !strncmp(g_cg.t[i].name, w, n)) return 1; }
    return 0;
}
static int ps_tool(const char *w, size_t n, int pre) {
    if (!ps_names()) return 0;
    for (int i = 0; i < g_cg.nt; i++) { const size_t L = strlen(g_cg.t[i].name); if ((pre ? n <= L : n == L) && !strncmp(g_cg.t[i].name, w, n)) return 1; }
    return 0;
}
/* o trecho T (n bytes, comeca em '<' ou '{'): 0 nao pode ser chamada improvisada, 1 ainda pode, 2 e (decidido) */
static int ps_match(const char *T, size_t n) {
    if (T[0] == '<') {
        size_t i = 1;
        while (i < n && ps_wc(T[i])) i++;
        if (i == n) return i == 1 || ps_word(T + 1, i - 1, 1);
        if (i == 1 || !strchr(">= \n\t/", T[i])) return 0;
        return ps_word(T + 1, i - 1, 0) ? 2 : 0;
    }
    size_t i = 1, k0, k1, v0;
#define PS_WS() while (i < n && cg_isws((unsigned char)T[i])) i++
    PS_WS(); if (i == n) return 1;
    if (T[i++] != '"') return 0;
    k0 = i; while (i < n && T[i] != '"') i++;
    k1 = i;
    { int ok = 0; for (int j = 0; CG_JKEY[j]; j++) { const size_t L = strlen(CG_JKEY[j]); if ((i == n ? k1 - k0 <= L : k1 - k0 == L) && !strncmp(CG_JKEY[j], T + k0, k1 - k0)) ok = 1; } if (!ok) return 0; }
    if (i == n) return 1;
    i++; PS_WS(); if (i == n) return 1;
    if (T[i++] != ':') return 0;
    PS_WS(); if (i == n) return 1;
    if (T[i++] != '"') return 0;
    v0 = i; while (i < n && T[i] != '"') i++;
    if (i == n) return ps_tool(T + v0, i - v0, 1);
    return ps_tool(T + v0, i - v0, 0) ? 2 : 0;
#undef PS_WS
}
/* um byte (base[i]) do texto da resposta: cercas de codigo, inicio de linha e o trecho candidato */
static void ps_byte(PsScan *p, const char *base, long i) {
    const char c = base[i];
    if (c == '\n') { p->ls = 1; p->bt = 0; if (p->span >= 0 && base[p->span] == '<') p->span = -1; p->prev = c; }
    else if (p->ls && c == '`') { if (++p->bt == 3) { p->fence ^= 1; p->ls = 0; p->bt = 0; p->span = -1; } p->prev = c; return; }
    else if (p->ls && !p->bt && (c == ' ' || c == '\t')) return;
    else {
        const int at = p->ls && !p->bt;
        p->ls = 0; p->bt = 0;
        if (!p->fence && (c == '<' || c == '{') && (at || strchr(" \t.:!?)", p->prev)) && (p->span < 0 || c == '<' || base[p->span] != '{')) { p->span = i; p->prev = c; return; }
        p->prev = c;
    }
    if (p->span >= 0 && (i - p->span > 160 || !ps_match(base + p->span, (size_t)(i - p->span + 1)))) p->span = -1;
}
static int ps_live(void) { return g_cg.ready && !g_cg.on && !g_cg_textonly && g_cg.fmt != CGF_OFF; }
/* le o texto novo da resposta; skip: so avanca (raciocinio, chamada nativa em curso) */
static void cg_ps_sync(const Buf *cap, int skip) {
    if (!cap || !cap->p) { g_ps.off = 0; return; }
    if (g_ps.off > cap->n) g_ps.off = 0;
    if (skip) { g_ps.off = cap->n; g_ps.sc.span = -1; return; }
    for (; g_ps.off < cap->n; g_ps.off++) ps_byte(&g_ps.sc, cap->p, (long)g_ps.off);
}
static void ps_log(const char *when, const char *T, size_t n) {
    char a[200], t[96]; size_t k = 0;
    for (size_t i = 0; i < n && k < sizeof t - 1; i++) t[k++] = T[i] == '\n' || T[i] == '\t' ? ' ' : T[i];
    t[k] = 0;
    snprintf(a, sizeof a, "when=%s fmt=%s n=%ld text=%s", when, g_cg.fmt == CGF_XML ? "xml" : g_cg.fmt == CGF_JSON ? "json" : g_cg.fmt == CGF_GLM ? "glm" : "g4", g_cg.repairs, t);
    agent_log_raw("[call repair]", a, "ok");
    if (g_cg.verbose) fprintf(stderr, "[call repair: %s]\n", a);
}
static char g_ps_force[64];
/* conserto: a gramatica liga antes do abridor; pos = bytes do abridor ja aceitos; force = o que tem de sair agora */
static int ps_open(int pos, const char *force) {
    if (!cg_prepare(g_cg.fmt, g_ps.sys ? g_ps.sys : g_agent_sys)) return 0;
    snprintf(g_ps_force, sizeof g_ps_force, "%s", force);
    cg_start(&g_cg.st, 1);
    g_cg.st.pos = pos; g_cg.st.force = g_ps_force; g_cg.st.after = 1;
    g_cg.on = 1; g_cg.calls++; g_cg.repairs++;
    g_ps.sc.span = -1;
    return 1;
}
/* antes de aceitar o token (bytes b, n): ele desviaria do abridor nativo para um envelope inventado? Entao a gramatica liga com o
   resto do abridor forcado (cg_check troca o token). 1 se ligou */
static int cg_ps_pre_bytes(const Buf *cap, const char *b, int n) {
    if (!ps_live() || n <= 0 || n > 200 || !cap) return 0;
    cg_ps_sync(cap, 0);
    char W[400]; PsScan sc = g_ps.sc; size_t cn = 0;
    if (sc.span >= 0) {
        cn = cap->n - (size_t)sc.span;
        if (cn + (size_t)n >= sizeof W) return 0;
        memcpy(W, cap->p + sc.span, cn); sc.span = 0;
    }
    memcpy(W + cn, b, (size_t)n);
    for (int i = 0; i < n; i++) ps_byte(&sc, W, (long)cn + i);     /* sc.prev ja e o ultimo byte aceito */
    if (sc.span < 0 || W[sc.span] != '<') return 0;
    const char *T = W + sc.span; const size_t tl = cn + (size_t)n - (size_t)sc.span;
    const size_t committed = (size_t)sc.span < cn ? cn - (size_t)sc.span : 0;
    const char *op = g_cg.fmt == CGF_G4 ? "<|tool_call>" : "<tool_call>";
    const size_t ol = strlen(op);
    size_t sh = 0; while (sh < tl && sh < ol && T[sh] == op[sh]) sh++;
    if (sh == tl || sh == ol || committed > sh) return 0;       /* ainda o abridor nativo, ou o desvio ja entrou (conserto tarde) */
    size_t i = 1; while (i < tl && ps_wc(T[i])) i++;
    if (i == 1 || (i < tl && !strchr(">= \n\t/", T[i])) || !ps_word(T + 1, i - 1, 0)) return 0;
    const size_t pre = committed ? 0 : (size_t)sc.span - cn;    /* bytes do token antes do '<': so espacos */
    for (size_t k = 0; k < pre; k++) if (!cg_isws((unsigned char)b[k])) return 0;
    char f[64]; snprintf(f, sizeof f, "%.*s%s", (int)pre, b, op + committed);
    if (!ps_open((int)committed, f)) return 0;
    ps_log("early", T, tl);
    return 1;
}
static void cg_pseudo_check(const Tokenizer *tk, int V, const Buf *cap, int t0, int thinking) {
    if (thinking || !ps_live()) return;
    gr_prepare(tk, V);
    if (t0 < 0 || t0 >= g_gr.V || g_gr.tlen[t0] <= 0) return;
    cg_ps_pre_bytes(cap, g_gr.tt + g_gr.toff[t0], g_gr.tlen[t0]);
}
/* depois de aceitar o token: o trecho inventado ja entrou e ficou decidido; o abridor nativo e forcado em linha nova */
static void cg_ps_post(const Buf *cap) {
    if (!ps_live()) { cg_ps_sync(cap, 1); return; }
    cg_ps_sync(cap, 0);
    if (g_ps.sc.span < 0) return;
    const char *T = cap->p + g_ps.sc.span; const size_t tl = cap->n - (size_t)g_ps.sc.span;
    if (ps_match(T, tl) != 2) return;
    char f[64]; snprintf(f, sizeof f, "%s%s", cap->n && cap->p[cap->n - 1] == '\n' ? "" : "\n", g_cg.fmt == CGF_G4 ? "<|tool_call>" : "<tool_call>");
    if (ps_open(0, f)) ps_log("late", T, tl);
}

/* ---- teste sem modelo: katana calltest ---- */
static int cg_text(const char *txt, int before) {
    cg_start(&g_cg.st, before);
    return cg_bytes(&g_cg.st, txt, (int)strlen(txt)) ? (g_cg.st.ph == CG_DONE ? 2 : 1) : 0;
}
/* o mesmo texto quebrado em pedacos de tamanho variado (tokens que cruzam simbolos) */
static int cg_text_split(const char *txt, int step) {
    cg_start(&g_cg.st, 0);
    const int L = (int)strlen(txt);
    for (int i = 0; i < L; i += step) {
        const int n = i + step <= L ? step : L - i;
        CgState tmp; memcpy(&tmp, &g_cg.st, cg_size(&g_cg.st));
        if (!cg_bytes(&tmp, txt + i, n)) return 0;
        memcpy(&g_cg.st, &tmp, cg_size(&tmp));
    }
    return g_cg.st.ph == CG_DONE ? 2 : 1;
}
/* teto por argumento: o texto em pedacos de step bytes, como tokens, contando o valor como cg_after conta; devolve
 * quantos pedacos passaram (todos = o texto inteiro) */
static int cg_feed(const char *txt, int step) {
    const int L = (int)strlen(txt); int k = 0;
    for (int i = 0; i < L; i += step, k++) {
        const int n = i + step <= L ? step : L - i;
        CgState tmp; memcpy(&tmp, &g_cg.st, cg_size(&g_cg.st));
        if (!cg_bytes(&tmp, txt + i, n)) return k;
        memcpy(&g_cg.st, &tmp, cg_size(&tmp));
        cg_count_value(&g_cg.st);
    }
    return k;
}
static int cg_feed_all(const char *txt, int step) { const int L = (int)strlen(txt); return cg_feed(txt, step) == (L + step - 1) / step; }
/* o laco do bug: "=> tool: Bash\n" repetido em pedacos de 5 bytes; devolve quantos pedacos passaram ate a recusa (ou reps*3) */
static int cg_loop_run(int fmt, int reps) {
    cg_prepare(fmt, ""); memset(&g_cg.capped, 0, sizeof g_cg.capped);
    cg_start(&g_cg.st, 0); g_cg.st.after = 1;
    const char *head = fmt == CGF_GLM ? "TodoWrite<arg_key>todos</arg_key><arg_value>" : fmt == CGF_XML ? "\n<function=TodoWrite>\n<parameter=todos>\n" : fmt == CGF_JSON ? "\n{\"name\": \"TodoWrite\", \"arguments\": {\"todos\": \"" : "call:TodoWrite{todos:<|\"|>";
    if (!cg_feed_all(head, 64)) return -1;
    const char *rep = fmt != CGF_JSON ? "=> tool: Bash\n" : "=> tool: Bash\\n";
    int got = 0;
    for (int r = 0; r < reps; r++) {
        const int L = (int)strlen(rep), k = cg_feed(rep, 5), want = (L + 4) / 5;
        got += k;
        if (k < want) break;
    }
    return got;
}
static void im_call(const Config *c, Buf *out, const char *name, const char *args);      /* app/importer.c */
static void im_think(const Config *c, Buf *out, const char *reason);
static int calltest(void) {
    int fail = 0, n = 0;
#define CT_EXPECT(cond, what) do { n++; if (!(cond)) { fail++; printf("FAILED: %s\n", what); } } while (0)
    const char *sys = "x\n<tools>\n"
        "{\"type\": \"function\", \"function\": {\"name\": \"Read\", \"description\": \"d\", \"parameters\": {\"type\": \"object\", \"properties\": {\"file_path\": {\"type\": \"string\"}, \"offset\": {\"type\": \"integer\"}, \"limit\": {\"type\": \"integer\"}}, \"required\": [\"file_path\"]}}}\n"
        "{\"type\": \"function\", \"function\": {\"name\": \"ReadAll\", \"description\": \"d\", \"parameters\": {\"type\": \"object\", \"properties\": {\"flag\": {\"type\": \"boolean\"}}, \"required\": []}}}\n"
        "{\"type\": \"function\", \"function\": {\"name\": \"Write\", \"description\": \"d\", \"parameters\": {\"type\": \"object\", \"properties\": {\"file_path\": {\"type\": \"string\"}, \"content\": {\"type\": \"string\"}}, \"required\": [\"file_path\", \"content\"]}}}\n"
        "{\"type\": \"function\", \"function\": {\"name\": \"TodoWrite\", \"description\": \"d\", \"parameters\": {\"type\": \"object\", \"properties\": {\"todos\": {\"type\": \"array\", \"items\": {\"type\": \"object\", \"properties\": {\"content\": {\"type\": \"string\"}, \"status\": {\"type\": \"string\"}}, \"required\": [\"content\", \"status\"]}}}, \"required\": [\"todos\"]}}}\n"
        "</tools>";
    g_cg_only_sys = 1;                      /* so as ferramentas do bloco acima */
    struct { int fmt; const char *txt; int want; const char *what; } C[] = {
        /* XML */
        {CGF_XML, "\n<function=Read>\n<parameter=file_path>\nsrc/a.c\n</parameter>\n</function>\n</tool_call>", 2, "xml: Read"},
        {CGF_XML, "\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n<parameter=offset>\n320\n</parameter>\n<parameter=limit>\n80\n</parameter>\n</function>\n</tool_call>", 2, "xml: Read with integers"},
        {CGF_XML, "\n<function=Read>\n<parameter=offset>\n3.5\n</parameter>", 0, "xml: integer refuses 3.5"},
        {CGF_XML, "\n<function=Read>\n<parameter=offset>\nten\n</parameter>", 0, "xml: integer refuses text"},
        {CGF_XML, "\n<function=Raed>", 0, "xml: unknown tool"},
        {CGF_XML, "\n<function=ReadAll>\n</function>\n</tool_call>", 2, "xml: name that extends another name"},
        {CGF_XML, "\n<function=Read>\n</function>", 0, "xml: closes before required parameter"},
        {CGF_XML, "\n<function=Read>\n<parameter=path>", 0, "xml: parameter of no schema"},
        {CGF_XML, "\n<function=Read>\n<parameter=file_path>\na\n</parameter>\n<parameter=file_path>", 0, "xml: same parameter twice"},
        {CGF_XML, "\n<function=Write>\n<parameter=file_path>\nx.html\n</parameter>\n<parameter=content>\n<p>a</p>\n<parameter=x> </function> </tool_call> \"q\" \\n {[\n</parameter>\n</function>\n</tool_call>", 2, "xml: free string with markup inside"},
        {CGF_XML, "\n<function=TodoWrite>\n<parameter=todos>\n[{\"content\": \"a\", \"status\": \"pending\"}]\n</parameter>\n</function>\n</tool_call>", 2, "xml: todos as JSON array"},
        {CGF_XML, "\n<function=TodoWrite>\n<parameter=todos>\n[x] read\n[>] fix\n[ ] test\n</parameter>\n</function>\n</tool_call>", 2, "xml: todos as lines"},
        {CGF_XML, "\n<function=TodoWrite>\n<parameter=todos>\n[{\"content\": \"a\"}]", 0, "xml: todos array item missing status"},
        {CGF_XML, "\n<function=ReadAll>\n<parameter=flag>\nyes", 0, "xml: boolean refuses yes"},
        {CGF_XML, "\n<function=Read>\n<parameter=file_path>\na\n</parameter>\n<function=", 0, "xml: tag that is neither parameter nor closing"},
        /* JSON */
        {CGF_JSON, "\n{\"name\": \"Read\", \"arguments\": {\"file_path\": \"a.c\", \"limit\": 5}}\n</tool_call>", 2, "json: Read"},
        {CGF_JSON, "\n{\"name\": \"Read\", \"arguments\": {\"limit\": 5}}", 0, "json: missing required"},
        {CGF_JSON, "\n{\"name\": \"Reed\"", 0, "json: unknown tool"},
        {CGF_JSON, "\n{\"name\": \"TodoWrite\", \"arguments\": {\"todos\": \"[x] a\\n[ ] b\"}}\n</tool_call>", 2, "json: todos as lines"},
        {CGF_JSON, "\n{\"name\": \"TodoWrite\", \"arguments\": {\"todos\": [{\"content\": \"a\", \"status\": \"pending\"}]}}\n</tool_call>", 2, "json: todos as array"},
        {CGF_JSON, "\n{\"name\": \"Read\", \"arguments\": {\"file_path\": \"a\", \"offset\": \"3\"}}", 0, "json: integer as string"},
        /* Gemma 4 */
        {CGF_G4, "call:Read{file_path:<|\"|>a.c<|\"|>,limit:80}<tool_call|>", 2, "g4: Read"},
        {CGF_G4, "call:Read{limit:80}", 0, "g4: missing required"},
        {CGF_G4, "call:Write{content:<|\"|>a \"q\" <b>x</b> {k:1}\n<|\"|>,file_path:<|\"|>x<|\"|>}<tool_call|>", 2, "g4: free string with markup"},
        {CGF_G4, "call:TodoWrite{todos:[{content:<|\"|>a<|\"|>,status:<|\"|>pending<|\"|>}]}<tool_call|>", 2, "g4: todos as array"},
        {CGF_G4, "call:TodoWrite{todos:<|\"|>[x] a\n[ ] b<|\"|>}<tool_call|>", 2, "g4: todos as lines"},
        {CGF_G4, "call:TodoWrite{todos:[{content:<|\"|>a<|\"|>}]}", 0, "g4: todos item missing status"},
        {CGF_G4, "call:Read{file_path:<|\"|>a<|\"|>,offset:x", 0, "g4: integer refuses text"},
        {CGF_G4, "call:Nope{", 0, "g4: unknown tool"},
        {CGF_G4, "call:Read{file_path:<|\"|>a<|\"|>,limit:0<|\"|>", 0, "g4: quote right after a number"},
        {CGF_G4, "call:Read{limit:7,file_path:<|\"|>a<|\"|>}<tool_call|>", 2, "g4: number then next key"},
        {CGF_G4, "call:Read{file_path:<|\"|>a<tool_call|>", 0, "g4: call closer inside a string"},
        {CGF_G4, "call:Read{file_path:<|\"|>a<|tool_call>", 0, "g4: call opener inside a string"},
        {CGF_G4, "call:Write{content:<|\"|><b>x</b> <tool_call> {k:1}<|\"|>,file_path:<|\"|>x<|\"|>}<tool_call|>", 2, "g4: other markup inside a string"},
        /* GLM */
        {CGF_GLM, "Read<arg_key>file_path</arg_key><arg_value>src/a.c</arg_value></tool_call>", 2, "glm: Read"},
        {CGF_GLM, "Read\n<arg_key>file_path</arg_key>\n<arg_value>a.c</arg_value>\n<arg_key>limit</arg_key>\n<arg_value>80</arg_value>\n</tool_call>", 2, "glm: line breaks between tags"},
        {CGF_GLM, "ReadAll</tool_call>", 2, "glm: no arguments, name that extends another name"},
        {CGF_GLM, "ReadAll\n</tool_call>", 2, "glm: no arguments on two lines"},
        {CGF_GLM, "Read</tool_call>", 0, "glm: closes before required parameter"},
        {CGF_GLM, "Raed<", 0, "glm: unknown tool"},
        {CGF_GLM, "Read<arg_key>path</arg_key>", 0, "glm: parameter of no schema"},
        {CGF_GLM, "Read<arg_key>file_path</arg_key><arg_value>a</arg_value><arg_key>file_path<", 0, "glm: same parameter twice"},
        {CGF_GLM, "Read<arg_key>file_path</arg_value>", 0, "glm: wrong key closer"},
        {CGF_GLM, "Read<arg_key>offset</arg_key><arg_value>ten", 0, "glm: integer refuses text"},
        {CGF_GLM, "Read<arg_key>offset</arg_key><arg_value>3.5</arg_value>", 0, "glm: integer refuses 3.5"},
        {CGF_GLM, "Write<arg_key>file_path</arg_key><arg_value>x.html</arg_value><arg_key>content</arg_key><arg_value><p>a</p></arg_key> </tool_call> \"q\" {[</arg_value></tool_call>", 2, "glm: free string with markup inside"},
        {CGF_GLM, "TodoWrite<arg_key>todos</arg_key><arg_value>[{\"content\": \"a\", \"status\": \"pending\"}]</arg_value></tool_call>", 2, "glm: todos as JSON array"},
        {CGF_GLM, "TodoWrite<arg_key>todos</arg_key><arg_value>[x] read\n[ ] test</arg_value></tool_call>", 2, "glm: todos as lines"},
        {CGF_GLM, "TodoWrite<arg_key>todos</arg_key><arg_value>[{\"content\": \"a\"}]", 0, "glm: todos array item missing status"},
    };
    for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) {
        CT_EXPECT(cg_prepare(C[i].fmt, sys), "setup");
        const int r = cg_text(C[i].txt, 0);
        char w[200]; snprintf(w, sizeof w, "%s (got %d, want %d)", C[i].what, r, C[i].want);
        CT_EXPECT(C[i].want == 0 ? r == 0 : r == C[i].want, w);
        if (C[i].want == 2)
            for (int step = 2; step <= 13; step += 3) {   /* tokens que cruzam simbolos */
                char w2[240]; snprintf(w2, sizeof w2, "%s split %d", C[i].what, step);
                CT_EXPECT(cg_text_split(C[i].txt, step) == 2, w2);
            }
    }
    {   /* prefixos validos continuam possiveis; o abridor forcado */
        cg_prepare(CGF_XML, sys);
        CT_EXPECT(cg_text("\n<function=Re", 0) == 1, "xml: valid prefix");
        CT_EXPECT(cg_text("<tool_call>\n<function=Write>\n<parameter=content>\nx", 1) == 1, "xml: before opener");
        CT_EXPECT(cg_text("<tool_cal>", 1) == 0, "xml: wrong opener");
        cg_prepare(CGF_G4, sys);
        CT_EXPECT(cg_text("<|tool_call>call:Read{", 1) == 1, "g4: before opener");
    }
    {   /* leitor do gemma4: espacos antes de <|"|> (a gramatica deixa) e texto com virgula, chave e aspas */
        static const char g4c[] = "<|tool_call>call:Read{file_path:  <|\"|>a,b}c\"d<|\"|>,offset:12,pages:[<|\"|>x],y<|\"|>],limit:-3}<tool_call|>";
        char nm[64], js[512];
        CT_EXPECT(g4_call_parse(g4c, g4c + strlen(g4c), nm, sizeof nm, js, sizeof js) && !strcmp(nm, "Read")
                  && !strcmp(js, "\"arguments\": {\"file_path\": \"a,b}c\\\"d\", \"offset\": 12, \"pages\": [\"x],y\"], \"limit\": -3}"),
                  "g4 reader: text after spaces and strings with commas stay one value");
    }
    g_cg_only_sys = -1;                     /* a tabela */
    {   /* segundo conjunto: as ferramentas da tabela de src/tools */
        cg_prepare(CGF_XML, "");
        CT_EXPECT(g_cg.nt > 30, "second set: tools of the table");
        CT_EXPECT(cg_text("\n<function=Bash>\n<parameter=command>\nls -la | wc -l\n</parameter>\n<parameter=timeout>\n5000\n</parameter>\n</function>\n</tool_call>", 0) == 2, "second set: Bash");
        CT_EXPECT(cg_text("\n<function=AskUserQuestion>\n<parameter=questions>\n[{\"question\": \"q?\", \"header\": \"h\", \"options\": [{\"label\": \"a\", \"description\": \"x\"}, {\"label\": \"b\", \"description\": \"y\"}], \"multiSelect\": false}]\n</parameter>\n</function>\n</tool_call>", 0) == 2, "second set: AskUserQuestion array");
        CT_EXPECT(cg_text("\n<function=AskUserQuestion>\n<parameter=questions>\nwhich one?\n", 0) == 0, "second set: AskUserQuestion refuses text");
        CT_EXPECT(cg_text("\n<function=TodoWrite>\n<parameter=todos>\n[x] a\n[~] b\n</parameter>\n</function>\n</tool_call>", 0) == 2, "second set: TodoWrite lines");
        cg_prepare(CGF_JSON, "");
        CT_EXPECT(!g_cg.err, "second set: json grammar fits");
        CT_EXPECT(cg_text("\n{\"name\": \"Grep\", \"arguments\": {\"pattern\": \"a(\", \"-C\": 2}}\n</tool_call>", 0) == 2, "second set json: Grep");
    }
    {   /* o prompt de sistema real do agente: as gramaticas cabem nos tres formatos */
        static char rs[32000];
        const int x0 = g_tool_xml;
        for (int f = CGF_XML; f <= CGF_G4; f++) {
            g_tool_xml = f != CGF_JSON;
            agent_build_sys(rs, sizeof rs, "");
            char w[96]; snprintf(w, sizeof w, "real system prompt, format %d: grammar fits, %d tools", f, g_cg.nt);
            CT_EXPECT(cg_prepare(f, rs) && g_cg.nt > 30, w);
        }
        g_tool_xml = x0;
    }
    {   /* turno so de texto (N11): nenhum abridor de chamada passa, em nenhum formato, partido em qualquer tamanho de token */
        static const struct { const char *txt; int ok; const char *what; } TO[] = {
            {"All 3 steps are done: the bug was in parse().", 1, "text only: plain answer passes"},
            {"I will call <tool_call>\n<function=Read>", 0, "text only: ChatML/GLM opener refused"},
            {"x <|tool_call>call:Read{", 0, "text only: Gemma 4 opener refused"},
            {"<function=Read>", 0, "text only: bare XML function refused"},
            {"use <tool or a function call", 1, "text only: near-openers pass"},
        };
        for (size_t i = 0; i < sizeof TO / sizeof TO[0]; i++)
            for (int step = 1; step <= 12; step++) {
                char w[160]; snprintf(w, sizeof w, "%s (token size %d)", TO[i].what, step);
                CT_EXPECT(cg_to_text_ok(TO[i].txt, step) == TO[i].ok, w);
            }
    }
    {   /* chamada direta pelo nome (N7): com o prompt real, uma ferramenta so listada sai com o esquema inteiro; uma declarada aceita os
           argumentos do esquema completo, mas os obrigatorios sao os da declaracao curta */
        static char rs[32000];
        const int x0 = g_tool_xml, w0 = g_web; g_tool_xml = 1; g_web = 1;      /* com internet: WebFetch declarada */
        agent_build_sys(rs, sizeof rs, "");
        g_tool_xml = x0; g_web = w0;
        cg_prepare(CGF_XML, rs);
        CT_EXPECT(cg_text("\n<function=Remember>\n<parameter=fact>\nthe build uses cmake\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: Remember only listed by name");
        CT_EXPECT(cg_text("\n<function=Remember>\n</function>", 0) == 0, "direct: Remember needs fact");
        CT_EXPECT(cg_text("\n<function=NotebookEdit>\n<parameter=notebook_path>\na.ipynb\n</parameter>\n<parameter=cell_id>\nx\n</parameter>\n<parameter=new_source>\ny\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: NotebookEdit full schema");
        CT_EXPECT(cg_text("\n<function=Grep>\n<parameter=pattern>\na\n</parameter>\n<parameter=multiline>\ntrue\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: declared Grep takes a full-schema argument");
        CT_EXPECT(cg_text("\n<function=WebFetch>\n<parameter=url>\nhttp://x\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: WebFetch required list of the prompt (url only)");
        CT_EXPECT(cg_text("\n<function=WebFetch>\n<parameter=url>\nhttp://x\n</parameter>\n<parameter=prompt>\nq\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: WebFetch with prompt");
        CT_EXPECT(cg_text("\n<function=ToolSearch>\n<parameter=query>\nnotebook\n</parameter>\n</function>\n</tool_call>", 0) == 2, "direct: ToolSearch still callable");
    }
    {   /* chamada improvisada: cada forma vira a chamada nativa; texto comum, HTML, genericos e blocos cercados nao disparam */
        static const struct { int fmt; const char *toks; int want; const char *tail; const char *what; } PC[] = {
            {CGF_XML, "<|Bash|>|ls|</|Bash|>", 1, "\n<function=Bash>\n<parameter=command>\nls\n</parameter>\n</function>\n</tool_call>", "pseudo xml: <Bash>"},
            {CGF_XML, "I will list the files.|\n|<|Tool|Call|>|Bash", 1, "\n<function=Bash>\n<parameter=command>\nls\n</parameter>\n</function>\n</tool_call>", "pseudo xml: <ToolCall> after text"},
            {CGF_XML, "<tool|_code|>\n|print", 1, "\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n</function>\n</tool_call>", "pseudo xml: <tool_code>"},
            {CGF_XML, "Done reading. |<|function|=Read|>", 1, "\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n</function>\n</tool_call>", "pseudo xml: <function= without opener"},
            {CGF_XML, "<|B|ash|>|ls", 2, "\n<function=Bash>\n<parameter=command>\nls\n</parameter>\n</function>\n</tool_call>", "pseudo xml: <Bash> split (late)"},
            {CGF_XML, "{\"|name|\":| \"|Read|\"|, \"arguments\"", 2, "\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n</function>\n</tool_call>", "pseudo xml: bare JSON blob (late)"},
            {CGF_XML, "{\n  \"|tool|\": \"|Bash|\"|,", 2, "\n<function=Bash>\n<parameter=command>\nls\n</parameter>\n</function>\n</tool_call>", "pseudo xml: pretty JSON with tool key (late)"},
            {CGF_XML, "<|srv__echo|>", 1, "\n<function=srv__echo>\n<parameter=text>\nhi\n</parameter>\n</function>\n</tool_call>", "pseudo xml: MCP tool name"},
            {CGF_JSON, "<|Bash|>|ls", 1, "\n{\"name\": \"Bash\", \"arguments\": {\"command\": \"ls\"}}\n</tool_call>", "pseudo json: <Bash>"},
            {CGF_JSON, "{\"|name|\": \"|Grep|\"", 2, "\n{\"name\": \"Grep\", \"arguments\": {\"pattern\": \"*.c\"}}\n</tool_call>", "pseudo json: bare JSON blob (late)"},
            {CGF_GLM, "<|Bash|>|ls", 1, "\nBash<arg_key>command</arg_key><arg_value>ls</arg_value></tool_call>", "pseudo glm: <Bash>"},
            {CGF_G4, "<|tool|_call|>", 1, "call:Bash{command:<|\"|>ls<|\"|>}<tool_call|>", "pseudo g4: <tool_call>"},
            {CGF_G4, "<|Read|>", 1, "call:Read{file_path:<|\"|>a.c<|\"|>}<tool_call|>", "pseudo g4: <Read>"},
            /* sem disparo */
            {CGF_XML, "Use <|b|>bold</|b|> here.", 0, NULL, "no repair: <b> markup"},
            {CGF_XML, "<|div| class=\"x\">|hi|</|div|>", 0, NULL, "no repair: HTML"},
            {CGF_XML, "A List<|T|> and Map<|K|, V> and <|T|> alone.", 0, NULL, "no repair: generics"},
            {CGF_XML, "```xml\n|<|Bash|>|ls|</Bash>\n|<|tool|_code|>\n|{\"name\": \"Read\"}\n|```\n|ok", 0, NULL, "no repair: inside fenced code"},
            {CGF_XML, "  ```\n  <|Bash|>\n  ```", 0, NULL, "no repair: indented fence"},
            {CGF_XML, "if a < b and c > d", 0, NULL, "no repair: comparison"},
            {CGF_XML, "{\"name\": \"John\", \"age\": 3}", 0, NULL, "no repair: ordinary JSON"},
            {CGF_XML, "inline `<|Bash|>` code", 0, NULL, "no repair: inline code"},
            {CGF_G4, "Use <|b|>x</|b|> and List<|T|>.", 0, NULL, "no repair g4: markup"},
        };
        g_cg_only_sys = -1;
        McpTool mt = {0}; mt.name = (char *)"echo"; mt.schema = (char *)"{\"type\": \"object\", \"properties\": {\"text\": {\"type\": \"string\"}}, \"required\": [\"text\"]}";
        const int nm0 = g_nmcp; McpSrv *ms = &g_mcp[g_nmcp++]; McpSrv ms0 = *ms; memset(ms, 0, sizeof *ms);
        snprintf(ms->name, sizeof ms->name, "srv"); ms->tools = &mt; ms->ntools = 1;
        g_ps.sys = "";
        for (size_t i = 0; i < sizeof PC / sizeof PC[0]; i++)
            for (int whole = 0; whole < (PC[i].want ? 1 : 4); whole++) {      /* sem disparo: tambem em pedacos de 1, 2 e 3 bytes */
                g_cg.fmt = PC[i].fmt; g_cg.ready = 1; g_cg.on = 0; g_cg_textonly = 0;
                ps_turn_begin();
                Buf cap = {0}; int got = 0;
                const char *p = PC[i].toks;
                while (*p && !got) {
                    size_t L = whole ? (size_t)whole : strcspn(p, "|");
                    if (strlen(p) < L) L = strlen(p);
                    if (!whole && !L) { p++; continue; }
                    const long r0 = g_cg.repairs;
                    if (cg_ps_pre_bytes(&cap, p, (int)L)) { got = 1; break; }
                    buf_add(&cap, p, L); p += L;
                    if (!whole && *p == '|') p++;
                    cg_ps_post(&cap);
                    if (g_cg.repairs != r0) got = 2;
                }
                char w[200];
                snprintf(w, sizeof w, "%s (got %d, want %d%s)", PC[i].what, got, PC[i].want, whole ? ", byte split" : "");
                CT_EXPECT(got == PC[i].want, w);
                if (got && PC[i].tail) {
                    const char *f = g_cg.st.force + g_cg.st.fpos;
                    buf_str(&cap, f);
                    const int ok1 = cg_bytes(&g_cg.st, f, (int)strlen(f));
                    buf_str(&cap, PC[i].tail);
                    const int ok2 = cg_bytes(&g_cg.st, PC[i].tail, (int)strlen(PC[i].tail));
                    snprintf(w, sizeof w, "%s: native call completes", PC[i].what);
                    CT_EXPECT(ok1 && ok2 && g_cg.st.ph == CG_AFTER, w);
                    const char *op = PC[i].fmt == CGF_GLM ? "<tool_call>\nBash<arg_key>" : PC[i].fmt == CGF_G4 ? "<|tool_call>call:" : PC[i].fmt == CGF_XML ? "<tool_call>\n<function=" : "<tool_call>\n{\"name\": ";
                    snprintf(w, sizeof w, "%s: text holds the native call", PC[i].what);
                    CT_EXPECT(cap.p && strstr(cap.p, op), w);
                    if (got == 1) {         /* cedo: o envelope inventado nao entrou no texto */
                        snprintf(w, sizeof w, "%s: no made-up envelope left", PC[i].what);
                        CT_EXPECT(!strstr(cap.p, "<Bash") && !strstr(cap.p, "<Tool") && !strstr(cap.p, "<tool_code") && !strstr(cap.p, "<Read") && !strstr(cap.p, "<srv"), w);
                    }
                    CgState t; memcpy(&t, &g_cg.st, sizeof t);
                    snprintf(w, sizeof w, "%s: text after the call refused", PC[i].what);
                    CT_EXPECT(!cg_bytes(&t, "</Bash>", 7), w);
                    memcpy(&t, &g_cg.st, sizeof t);
                    snprintf(w, sizeof w, "%s: whitespace after the call accepted", PC[i].what);
                    CT_EXPECT(cg_bytes(&t, "\n\n", 2), w);
                }
                g_cg.on = 0;
                free(cap.p);
            }
        {   /* GLM: o leitor entende o que a gramatica aceita, depois da chamada so outra chamada ou o fim do turno, e o teto vale */
            cg_prepare(CGF_GLM, "");
            static const char two[] = "Read<arg_key>file_path</arg_key><arg_value>a.c</arg_value></tool_call>\n<tool_call>Read<arg_key>file_path</arg_key><arg_value>b.c</arg_value></tool_call><|observation|>";
            cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            CT_EXPECT(cg_bytes(&g_cg.st, two, (int)strlen(two)) && g_cg.st.ph == CG_DONE, "after call glm: second call and observation accepted");
            cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            CT_EXPECT(cg_text_split("Read<arg_key>file_path</arg_key><arg_value>a</arg_value></tool_call>", 4) == 2, "glm: call in pieces");
            g_cg.st.after = 1; g_cg.st.ph = CG_AFTER; g_cg.st.pos = 0;
            CT_EXPECT(!cg_bytes(&g_cg.st, "Now I", 5), "after call glm: prose refused");
            CT_EXPECT(cg_text("<tool_call>Read<arg_key>file_path<", 1) == 1, "glm: before opener");
            static const char g[] = "<tool_call>Read<arg_key>file_path</arg_key><arg_value>a b.c</arg_value><arg_key>limit</arg_key><arg_value>5</arg_value></tool_call>";
            char nm[64], js[512];
            CT_EXPECT(cg_text(g, 1) == 2 && glm_call_parse(g, strstr(g, "</tool_call>") + 12, nm, sizeof nm, js, sizeof js) && !strcmp(nm, "Read")
                      && !strcmp(js, "\"arguments\": {\"file_path\": \"a b.c\", \"limit\": \"5\"}"), "glm: the reader understands an accepted call");
            static const char ws[] = "<tool_call>\t\rRead\n\r\t<arg_key>file_path</arg_key>\r\n<arg_value>a</arg_value>\r\r</tool_call>";
            CT_EXPECT(cg_text("\t\rRead\n\r\t<arg_key>file_path</arg_key>\r\n<arg_value>a</arg_value>\r\r</tool_call>", 0) == 2
                      && glm_call_parse(ws, strstr(ws, "</tool_call>") + 12, nm, sizeof nm, js, sizeof js) && !strcmp(nm, "Read")
                      && !strcmp(js, "\"arguments\": {\"file_path\": \"a\"}"), "glm: tabs and carriage returns between tags");
            const int f0 = g_cg.fmax; g_cg.fmax = 0;
            const int on = cg_loop_run(CGF_GLM, 2000);
            CT_EXPECT(on >= 1020 && on <= 1030 && g_cg.st.close && g_cg.capped.on, "field cap glm: TodoWrite.todos closes near 1024 tokens");
            CT_EXPECT(cg_feed_all("</arg_value>", 3) && !cg_feed_all("<arg_key>", 9) && cg_feed_all("</tool_call>", 4), "field cap glm: only the closers pass");
            g_cg.fmax = f0;
        }
        {   /* depois da chamada: outra chamada e o fim de turno do Gemma 4 passam */
            cg_prepare(CGF_XML, "");
            cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            const char *two = "\n<function=Read>\n<parameter=file_path>\na\n</parameter>\n</function>\n</tool_call>\n<tool_call>\n<function=Read>\n<parameter=file_path>\nb\n</parameter>\n</function>\n</tool_call>\n";
            CT_EXPECT(cg_bytes(&g_cg.st, two, (int)strlen(two)) && g_cg.st.ph == CG_AFTER, "after call: second call accepted");
            CT_EXPECT(!cg_bytes(&g_cg.st, "Now I", 5), "after call: prose refused");
            cg_prepare(CGF_G4, "");
            cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            const char *g = "call:Read{file_path:<|\"|>a<|\"|>}<tool_call|><|tool_response>";
            CT_EXPECT(cg_bytes(&g_cg.st, g, (int)strlen(g)) && g_cg.st.ph == CG_DONE, "after call g4: tool response opener accepted");
        }
        {   /* teto por argumento: o laco do bug (TodoWrite.todos repetindo "=> tool: Bash") termina; sem o teto vai ate o fim */
            const int f0 = g_cg.fmax;
            g_cg.fmax = -1;
            const int off = cg_loop_run(CGF_XML, 2000);
            CT_EXPECT(off == 6000, "field cap off: the loop text is accepted to the end (6000 tokens)");
            g_cg.fmax = 0;
            const int on = cg_loop_run(CGF_XML, 2000);
            printf("calltest: loop of the bug, 6000 tokens: accepted %d without the cap, cut at %d with it\n", off, on);
            CT_EXPECT(on >= 1020 && on <= 1030 && g_cg.st.close, "field cap: TodoWrite.todos closes near 1024 tokens");
            CT_EXPECT(g_cg.capped.on && !strcmp(g_cg.capped.tool, "TodoWrite") && !strcmp(g_cg.capped.prop, "todos") && g_cg.capped.lim == 1024, "field cap: capped names tool and argument");
            CT_EXPECT(!cg_feed_all("=> t", 4), "field cap: more text refused");
            CT_EXPECT(!cg_feed_all("\n<parameter=x>", 1) && cg_feed_all("</parameter>\n", 3), "field cap: only the field closer passes");
            CT_EXPECT(!cg_feed_all("<parameter=", 11), "field cap: no new argument");
            CT_EXPECT(cg_feed_all("</function>\n</tool_call>\n", 4), "field cap: call closes");
            CT_EXPECT(!cg_feed_all("<tool_call>", 11) && cg_feed_all("<|im_end|>", 10), "field cap: no new call, end of turn passes");
            /* Write.content com 2000 tokens: dentro do teto longo */
            cg_prepare(CGF_XML, ""); memset(&g_cg.capped, 0, sizeof g_cg.capped); cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            int okw = cg_feed_all("\n<function=Write>\n<parameter=file_path>\na.txt\n</parameter>\n<parameter=content>\n", 64);
            for (int i = 0; i < 2000 && okw; i++) okw = cg_feed_all("line ", 5);
            okw = okw && cg_feed_all("\n</parameter>\n</function>\n</tool_call>", 7);
            CT_EXPECT(okw && !g_cg.capped.on && g_cg.st.ph == CG_AFTER, "field cap: Write.content with 2000 tokens passes");
            /* valor tipado em laco (array JSON), teto 20: so o caminho mais curto ate o fim do valor */
            g_cg.fmax = 20;
            cg_prepare(CGF_XML, ""); memset(&g_cg.capped, 0, sizeof g_cg.capped); cg_start(&g_cg.st, 0); g_cg.st.after = 1;
            int okt = cg_feed_all("\n<function=AskUserQuestion>\n<parameter=questions>\n[{\"question\": \"", 64);
            for (int i = 0; i < 40 && !g_cg.st.close; i++) okt = okt && cg_feed_all("ab", 2);
            CT_EXPECT(okt && g_cg.st.close && g_cg.capped.on && !strcmp(g_cg.capped.prop, "questions"), "field cap: typed value counts");
            CT_EXPECT(!cg_feed_all("ab", 2), "field cap: typed value refuses more text");
            { char comp[256]; const int cl = gr_completion(&g_cg.st.js, comp, sizeof comp);
              CT_EXPECT(cl > 0 && cg_feed_all(comp, 1) && cg_feed_all("\n</parameter>\n</function>\n</tool_call>", 5), "field cap: typed value closes by the shortest path"); }
            /* JSON e Gemma 4, teto 10 */
            g_cg.fmax = 10;
            CT_EXPECT(cg_loop_run(CGF_JSON, 100) < 20 && g_cg.st.close && g_cg.capped.on, "field cap json: cut");
            { char comp[256]; const int cl = gr_completion(&g_cg.st.js, comp, sizeof comp);
              CT_EXPECT(!cg_feed_all("x", 1) && cl > 0 && cg_feed_all(comp, 1) && cg_feed_all("\n</tool_call>\n", 3), "field cap json: only the shortest completion");
              CT_EXPECT(!cg_feed_all("<tool_call>", 11), "field cap json: no new call"); }
            CT_EXPECT(cg_loop_run(CGF_G4, 100) < 20 && g_cg.st.close && !strcmp(g_cg.capped.prop, "todos"), "field cap g4: cut");
            CT_EXPECT(!cg_feed_all("x", 1) && cg_feed_all("<|\"|>", 5) && !cg_feed_all(",", 1) && cg_feed_all("}<tool_call|>", 13), "field cap g4: closer only");
            CT_EXPECT(!cg_feed_all("<|tool_call>", 12), "field cap g4: no new call");
            g_cg.fmax = f0; memset(&g_cg.capped, 0, sizeof g_cg.capped);
        }
        {   /* turno so de texto: nenhum conserto */
            g_cg.fmt = CGF_XML; g_cg.ready = 1; g_cg.on = 0; g_cg_textonly = 1; ps_turn_begin();
            Buf cap = {0}; buf_str(&cap, "<");
            CT_EXPECT(!cg_ps_pre_bytes(&cap, "Bash", 4), "text only turn: no repair");
            g_cg_textonly = 0; free(cap.p);
        }
        g_ps.sys = NULL; g_cg.ready = 0;
        *ms = ms0; g_nmcp = nm0;
    }
    {   /* dialeto (dialect_parts.c) com templates pequenos na forma dos modelos de trabalho, sem modelo */
        const char *const QW = DL_TEST_QW, *const Q4 = DL_TEST_Q4;      /* context.c */
        static const char *const NT =      /* o mesmo sem |trim: o texto do usuario vai como veio */
            "{% for m in messages %}{% if m.role == 'system' %}<|im_start|>system\n{{ m.content }}<|im_end|>\n"
            "{% elif m.role == 'user' %}<|im_start|>user\n{{ m.content }}<|im_end|>\n"
            "{% elif m.role == 'assistant' %}<|im_start|>assistant\n{{ m.content }}"
            "{% for tc in m.tool_calls %}\n<tool_call>\n<function={{ tc.function.name }}>\n{% for k, v in tc.function.arguments | items %}<parameter={{ k }}>\n{{ v }}\n</parameter>\n{% endfor %}</function>\n</tool_call>{% endfor %}<|im_end|>\n"
            "{% elif m.role == 'tool' %}<|im_start|>user\n<tool_response>\n{{ m.content }}\n</tool_response><|im_end|>\n{% endif %}{% endfor %}"
            "{% if add_generation_prompt %}<|im_start|>assistant\n{% endif %}";
        static const char *const GL =      /* GLM: marcas sem quebra de linha; sem raciocinio a resposta comeca so com o fecho */
            "[gMASK]<sop>{% if tools %}<|system|>\n# Tools\n<tools>{% for t in tools %}\n{{ t | tojson }}{% endfor %}\n</tools>{% endif %}"
            "{% for m in messages %}{% if m.role == 'user' %}<|user|>{{ m.content }}"
            "{% elif m.role == 'assistant' %}<|assistant|>{% if m.reasoning_content %}<think>{{ m.reasoning_content }}</think>{% else %}</think>{% endif %}{{ m.content }}"
            "{% for tc in m.tool_calls %}<tool_call>{{ tc.function.name }}{% for k, v in tc.function.arguments | items %}<arg_key>{{ k }}</arg_key><arg_value>{{ v }}</arg_value>{% endfor %}</tool_call>{% endfor %}"
            "{% elif m.role == 'tool' %}{% if loop.first or messages[loop.index0 - 1].role != 'tool' %}<|observation|>{% endif %}<tool_response>{{ m.content }}</tool_response>"
            "{% elif m.role == 'system' %}<|system|>{{ m.content }}{% endif %}{% endfor %}"
            "{% if add_generation_prompt %}<|assistant|>{% if enable_thinking is defined and not enable_thinking %}</think>{% else %}<think>{% endif %}{% endif %}";
        const char *te0 = getenv("KATANA_THINK"); char te_s[16] = ""; if (te0) snprintf(te_s, sizeof te_s, "%s", te0);
        unsetenv("KATANA_THINK");
        static char t[4096];
        CT_EXPECT(dl_form_init(QW, NULL, "", "<|im_end|>"), "dialect: qwen-like template forms");
        CT_EXPECT(g_dlf.trim_user, "dialect: qwen-like template trims the user text");
        dl_turn(t, sizeof t, NULL, "  outra\n", 0);
        CT_EXPECT(strstr(t, "user\noutra<|im_end|>") != NULL, "dialect: later user turns are trimmed like the template");
        dl_turn(t, sizeof t, NULL, "\xc2\xa0 x \xe3\x80\x80", 0);
        CT_EXPECT(strstr(t, "user\nx<|im_end|>") != NULL, "dialect: Unicode spaces are trimmed like the template");
        dl_turn(t, sizeof t, "  sis  ", "  oi  ", 1);
        CT_EXPECT(strstr(t, "system\nsis<|im_end|>") && strstr(t, "user\noi<|im_end|>"), "dialect: first turn trimmed by the template");
        {   /* historico re-renderizado (sessao, compactacao): igual ao turno ao vivo */
            AHist h = {0}; Buf r = {0};
            ah_push(&h, 'u', "  oi  \n", 7); ah_push(&h, 'a', "ok", 2); ah_push(&h, 'u', " de novo ", 9);
            const int g0 = g_ah_g4; g_ah_g4 = 0;
            ah_render(&h, "  sis  ", &r);
            g_ah_g4 = g0;
            CT_EXPECT(r.p && strstr(r.p, "user\noi<|im_end|>") && strstr(r.p, "user\nde novo") && !strstr(r.p, "user\n "), "dialect: history render trims the user text like the template");
            CT_EXPECT(r.p && strstr(r.p, "system\nsis<|im_end|>"), "dialect: history render trims the system text like the template");
            ah_clear(&h); free(h.v); free(r.p);
        }
        CT_EXPECT(dl_form_init(NT, NULL, "", "<|im_end|>") && !g_dlf.trim_user, "dialect: template without trim keeps the user text");
        dl_turn(t, sizeof t, NULL, "  outra\n", 0);
        CT_EXPECT(strstr(t, "user\n  outra\n<|im_end|>") != NULL, "dialect: no trim when the template does not trim");
        setenv("KATANA_THINK", "0", 1);
        CT_EXPECT(dl_form_init(GL, NULL, "[gMASK]", ""), "dialect: glm-like template forms (think off)");
        CT_EXPECT(!strcmp(g_dlf.tf_asst, "<|assistant|>"), "dialect: glm think off: the answer mark has no think close");
        CT_EXPECT(!strcmp(g_dlf.answer_pre, "</think>") && !strcmp(g_dlf.answer_off, "</think>"), "dialect: glm think off: the answer starts with the think close");
        setenv("KATANA_THINK", "1", 1);
        CT_EXPECT(dl_form_init(GL, NULL, "[gMASK]", "") && !strcmp(g_dlf.tf_asst, "<|assistant|>") && !strcmp(g_dlf.answer_pre, "<think>") && !strcmp(g_dlf.answer_off, "</think>"), "dialect: glm think on: marks");
        unsetenv("KATANA_THINK");
        static const char *const G4 =      /* Gemma 4: resultados dentro do turno do modelo, com o nome na marca */
            "{% for m in messages %}{% if m.role == 'assistant' %}<|turn>model\n{% if m.reasoning_content %}<|channel>thought\n{{ m.reasoning_content }}<channel|>{% endif %}{{ m.content }}"
            "{% for tc in m.tool_calls %}<|tool_call>call:{{ tc.function.name }}{{ '{' }}{% for k, v in tc.function.arguments | items %}{% if not loop.first %},{% endif %}{{ k }}:<|\"|>{{ v }}<|\"|>{% endfor %}{{ '}' }}<tool_call|>{% endfor %}"
            "{% if not m.tool_calls %}<turn|>\n{% endif %}"
            "{% elif m.role == 'tool' %}<|tool_response>response:{{ m.name }}{value:<|\"|>{{ m.content }}<|\"|>}<tool_response|>"
            "{% else %}<|turn>{{ m.role }}\n{{ m.content }}<turn|>\n{% endif %}{% endfor %}"
            "{% if add_generation_prompt and messages[-1].role != 'tool' %}<|turn>model\n{% if not (enable_thinking is defined and enable_thinking) %}<|channel>thought\n<channel|>{% endif %}{% endif %}";
        {   /* a mesma conversa (raciocinio, texto, duas chamadas, dois resultados) pelo template e pelos escritores do agente: byte a byte */
            const char *const T[4] = {QW, Q4, GL, G4}, *const N[4] = {"results in a user turn", "one tool turn per result", "glm", "results in the model turn"};
            for (int k = 0; k < 4; k++) {
                char msg[160]; Config c; memset(&c, 0, sizeof c);
                snprintf(msg, sizeof msg, "dialect: %s: template forms", N[k]); CT_EXPECT(dl_form_init(T[k], NULL, "", "<|im_end|>"), msg);
                int fok, kind, think; dl_form_kind(&fok, &kind, &think);
                c.chat_fmt = kind == DLC_G4 ? 8 : kind == DLC_GLM ? 10 : 0; c.glm_args = kind == DLC_GLM; c.tool_xml = kind == DLC_XML; c.think = think;
                Buf ra = {0}, rb = {0}, js = {0};
                trn_result(&ra, "Read", "um\ndois", NULL, 1); trn_result(&rb, "Bash", "tres", NULL, 1);
                TrRes a1, b1; const char *p = ra.p; trn_next(&p, &a1); p = rb.p; trn_next(&p, &b1);
                buf_str(&js, "[{\"role\": \"system\", \"content\": \"sis\"}, {\"role\": \"user\", \"content\": \"oi\"}, {\"role\": \"assistant\", \"content\": \"vou ler\", \"reasoning_content\": \"penso\", \"tool_calls\": ["
                    "{\"id\": \"c1\", \"type\": \"function\", \"function\": {\"name\": \"Read\", \"arguments\": {\"file_path\": \"a.c\"}}}, {\"id\": \"c2\", \"type\": \"function\", \"function\": {\"name\": \"Bash\", \"arguments\": {\"command\": \"ls\"}}}]}, "
                    "{\"role\": \"tool\", \"name\": \"Read\", \"tool_call_id\": \"c1\", \"content\": \"");
                js_escape(&js, a1.b, (size_t)(a1.be - a1.b)); buf_str(&js, "\"}, {\"role\": \"tool\", \"name\": \"Bash\", \"tool_call_id\": \"c2\", \"content\": \"");
                js_escape(&js, b1.b, (size_t)(b1.be - b1.b)); buf_str(&js, "\"}]");
                char *want = dl_render(&g_dlf.d, js.p, NULL, 1, NULL);
                Buf tm = {0}, as = {0}, got = {0};
                trn_result(&tm, "Read", "um\ndois", NULL, 1); trn_result(&tm, "Bash", "tres", NULL, 0);
                if (think) im_think(&c, &as, "penso");
                buf_str(&as, "vou ler");
                buf_str(&as, tc_sep(0, 'r')); im_call(&c, &as, "Read", "{\"file_path\": \"a.c\"}");
                buf_str(&as, tc_sep(1, '>')); im_call(&c, &as, "Bash", "{\"command\": \"ls\"}");
                snprintf(msg, sizeof msg, "dialect: %s: calls and results as the template writes them", N[k]);
                CT_EXPECT(want && strstr(want, as.p) && strstr(want, tm.p), msg);
                if (kind != DLC_G4) {      /* a conversa inteira, ate o inicio da resposta */
                    AHist h = {0}; const int g0 = g_ah_g4; g_ah_g4 = 0;
                    ah_push(&h, 'u', "oi", 2); ah_push(&h, 'a', as.p, as.n); ah_push(&h, 't', tm.p, tm.n);
                    ah_render(&h, "sis", &got); buf_str(&got, tf_end()); buf_str(&got, tf_asst()); buf_str(&got, think_pre());
                    g_ah_g4 = g0; ah_clear(&h); free(h.v);
                    snprintf(msg, sizeof msg, "dialect: %s: whole conversation equals the template", N[k]);
                    CT_EXPECT(want && !strcmp(want, got.p), msg);
                    if (want && strcmp(want, got.p)) printf("--- template\n%s\n--- agent\n%s\n---\n", want, got.p);
                } else CT_EXPECT(trn_inturn() && !trn_own_role(), "dialect: gemma-like: results inside the model turn");
                TrRes r; int nr = 0; p = tm.p;
                while (trn_next(&p, &r)) { nr++; if (!r.named || strcmp(r.name, nr == 1 ? "Read" : "Bash")) nr = 99; }
                snprintf(msg, sizeof msg, "dialect: %s: results split back", N[k]); CT_EXPECT(nr == 2, msg);
                const char *co, *cc; snprintf(msg, sizeof msg, "dialect: %s: call found after the reasoning", N[k]);
                const char *at = dl_after_think(as.p); CT_EXPECT(tc_first(at ? at : as.p, &co, &cc) && !strcmp(co, g_dlf.call_open), msg);
                free(want); free(ra.p); free(rb.p); free(js.p); free(tm.p); free(as.p); free(got.p);
            }
            CT_EXPECT(dl_form_init(Q4, NULL, "", "<|im_end|>") && trn_own_role() && !strcmp(trn_open(), "") && !strcmp(trn_close(), "\n") && !strcmp(trn_join(), "<|im_end|>\n<|im_start|>tool\n"), "dialect: tool turns: envelope");
            CT_EXPECT(dl_form_init(QW, NULL, "", "<|im_end|>") && !trn_own_role() && !strcmp(trn_open(), "<tool_response>\n") && !strcmp(trn_close(), "\n</tool_response>") && !strcmp(trn_join(), "\n"), "dialect: user turn: envelope");
        }
        if (te_s[0]) setenv("KATANA_THINK", te_s, 1); else unsetenv("KATANA_THINK");
        dl_form_free(); memset(&g_dlf, 0, sizeof g_dlf);
    }
    printf("calltest: %d tests, %d failures\n", n, fail);
#undef CT_EXPECT
    return fail != 0;
}
