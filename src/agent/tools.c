/* ---------- agente: conversa com ferramentas ----------
 * O modelo pode pedir ferramentas no formato <tool_call>{"name":..,"arguments":{..}}</tool_call>
 * (o do Qwen); o motor executa e devolve o resultado em <tool_response>. Ler, listar e buscar
 * arquivos dentro da pasta atual e livre; fora dela pede confirmacao uma vez por pasta raiz.
 * Gravar arquivo e executar comando so acontecem depois de o usuario confirmar a cada vez.
 * Tambem ha busca e leitura na web (curl do sistema) e memoria persistente. */
#define TOOL_OUT 3000
#define TOOL_WEB 12288      /* limite do texto de uma pagina ou busca devolvido ao modelo */

/* texto de um token, como print_token, mas num buffer; devolve o novo tamanho */
static size_t tok_append(const Tokenizer *tk, int id, char *out, size_t len, size_t cap) {
    const uint8_t *t = (const uint8_t *)tk->tok[id];
    int n = tk->toklen[id], i = 0;
    while (i < n && len + 4 < cap) {
        if (tk->spm) {
            if (i + 2 < n && t[i] == 0xE2 && t[i + 1] == 0x96 && t[i + 2] == 0x81) { out[len++] = ' '; i += 3; }
            else out[len++] = (char)t[i++];
            continue;
        }
        int cp = t[i], adv = 1;
        if (cp >= 0xC0 && cp < 0xE0 && i + 1 < n) { cp = ((cp & 0x1F) << 6) | (t[i + 1] & 0x3F); adv = 2; }
        if (adv <= 2 && cp < 512 && tk->cp2byte[cp] >= 0) out[len++] = (char)tk->cp2byte[cp];
        else { memcpy(out + len, t + i, adv); len += adv; }
        i += adv;
    }
    out[len] = 0;
    return len;
}

/* valor de texto da chave `key` num objeto JSON (primeira ocorrencia); 0 se nao achar */
static int json_str(const char *js, const char *end, const char *key, char *out, size_t cap) {
    char pat[64];
    size_t n = 0;
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *q = strstr(js, pat);
    if (!q || q >= end) return 0;
    q += strlen(pat);
    while (q < end && (*q == ' ' || *q == ':' || *q == '\n' || *q == '\t' || *q == '\r')) q++;
    if (q >= end || *q != '"') return 0;
    for (q++; q < end && *q != '"' && n + 4 < cap; q++) {
        if (*q != '\\') { out[n++] = *q; continue; }
        if (++q >= end) break;
        switch (*q) {
            case 'n': out[n++] = '\n'; break;
            case 't': out[n++] = '\t'; break;
            case 'r': out[n++] = '\r'; break;
            case 'u': {     /* \uXXXX -> UTF-8 (sem pares substitutos) */
                unsigned cp = 0;
                if (q + 4 < end) { char h[5] = { q[1], q[2], q[3], q[4], 0 }; cp = (unsigned)strtoul(h, NULL, 16); q += 4; }
                if (cp < 0x80) out[n++] = (char)cp;
                else if (cp < 0x800) { out[n++] = (char)(0xC0 | (cp >> 6)); out[n++] = (char)(0x80 | (cp & 63)); }
                else { out[n++] = (char)(0xE0 | (cp >> 12)); out[n++] = (char)(0x80 | ((cp >> 6) & 63)); out[n++] = (char)(0x80 | (cp & 63)); }
                break;
            }
            default: out[n++] = *q; break;
        }
    }
    out[n] = 0;
    return 1;
}


static int g_trust = 1;      /* a pasta de trabalho e confiavel (ver trust_init); 0 = toda acao pergunta antes */

/* pergunta sim/nao ao usuario. Na interface (KATANA_UI): marcador "ASK tipo<TAB>o que<TAB>detalhe" e a resposta e a linha
 * "\x01ANS 1" ou "\x01ANS 0". No terminal: no teclado. Sem teclado nem interface: nega. */
static int mcpch_can_ask(const char *kind);          /* src/agent/mcp_channel.c: um canal autorizado tambem pode responder */
static int mcpch_ask(const char *what, const char *detail);
static void launch_spin_pause(void);                 /* src/app/launch.c */
static int agent_ask_kind(const char *kind, const char *what, const char *detail) {
    launch_spin_pause();
    if (mcpch_can_ask(kind)) { const int r = mcpch_ask(what, detail); if (r >= 0) return r; }
    if (getenv("KATANA_UI")) {
        char w[400], d[600], l[256];
        size_t n = 0;
        for (const char *q = what; *q && n < sizeof w - 1; q++) w[n++] = (*q == '\n' || *q == '\r' || *q == '\t' || *q == 1) ? ' ' : *q;
        w[n] = 0; n = 0;
        for (const char *q = detail; *q && n < sizeof d - 1; q++) d[n++] = (*q == '\n' || *q == '\r' || *q == '\t' || *q == 1) ? ' ' : *q;
        d[n] = 0;
        printf("\x01" "ASK %s\t%s\t%s\n", kind, w, d); fflush(stdout);
        if (!read_line(l, sizeof l)) return 0;
        return strncmp(l, "\x01" "ANS 1", 6) == 0;     /* 6: o digito conta (com 5, "ANS 0" tambem valia como sim) */
    }
    if (!K_ISATTY(0)) return 0;
    char ans[64];
    fprintf(stderr, "\n[%s]\n%s\n[allow? y/N] ", what, detail);
    fflush(stderr);
    if (!fgets(ans, sizeof ans, stdin)) return 0;
    return ans[0] == 'y' || ans[0] == 'Y' || ans[0] == 's' || ans[0] == 'S';
}
static int agent_confirm(const char *what, const char *detail) { return agent_ask_kind("action", what, detail); }

/* gravar e executar: sem confirmacao por decisao do dono (a acao aparece no terminal e vai para o
 * agente.log); KATANA_CONFIRM=1 volta a pedir a cada vez */
static int agent_act(const char *what, const char *detail) {
    const char *e = getenv("KATANA_CONFIRM");
    if (!g_trust || (e && atoi(e) != 0)) return agent_confirm(what, detail);   /* pasta sem confianca: pergunta sempre */
    size_t dl = strcspn(detail, "\n");
    if (!g_con_rich) fprintf(stderr, "\n[o modelo vai %s: %.*s%s]\n", what, (int)(dl < 200 ? dl : 200), detail, dl < strlen(detail) ? " ..." : "");     /* o console rico ja mostra a linha da ferramenta */
    return 1;
}

/* ---- ferramentas de fora do modelo: internet, arquivos da maquina e memoria ----
 * O motor de inferencia continua local; so estas ferramentas saem da pasta atual ou da maquina.
 * Todo resultado e DADO (embrulhado com marcador no historico), nunca instrucao. */
static size_t g_budget = 12000;           /* bytes que o contexto ainda comporta para um resultado de ferramenta */
static int g_web = 1;
static int g_tool_glm;                    /* o modelo chama ferramentas no formato do GLM (<arg_key>/<arg_value>) */
static int g_tool_xml;                    /* o modelo chama ferramentas em XML (<function=..><parameter=..>) */                     /* KATANA_WEB=0 desliga WebSearch e WebFetch */
static char g_roots[32][1024];            /* pastas raiz fora da pasta atual ja liberadas pelo usuario */
static int g_nroots;

#ifdef _WIN32
#define CURL_BIN "curl.exe"
#define CURL_Q "\""
#define CURL_NUL "NUL"
#else
#define CURL_BIN "curl"
#define CURL_Q "'"
#define CURL_NUL "/dev/null"
#endif

static int ci_ncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const int x = tolower((unsigned char)a[i]), y = tolower((unsigned char)b[i]);
        if (x != y) return x - y;
        if (!x) return 0;
    }
    return 0;
}

static void agent_home(char *out, size_t cap) {
#ifdef _WIN32
    const char *h = getenv("USERPROFILE");
#else
    const char *h = getenv("HOME");
#endif
    snprintf(out, cap, "%s", h && *h ? h : ".");
}

/* registro de acoes: ~/.katana/agente.log (KATANA_LOG muda o caminho); uma linha: data, ferramenta, argumentos, resultado.
 * Argumentos ate 2000 e resultado ate 1000 caracteres; o que passa disso e cortado e termina em "...[+N]" (N = o que faltou).
 * Quinto campo: "origin=<origem>[/<sessao>]". Origem: console, ui (desktop ou web), headless (katana -p), mcp-serve, teacher; "test" quando
 * nao ha origem (katana tool, toolrun, toolparse, distill e outros comandos de teste) e KATANA_LOG esta definido. Sem origem e sem KATANA_LOG
 * nada e gravado: o registro padrao so recebe uso real do agente (os testes sujavam o registro do dono). katana agentlog separa pela origem.
 * Os leitores (katana agentlog, learn, export, dashboard, desktop) leem esse formato de linha; alog_origin_cut separa o quinto campo.
 * Segunda saida opcional (KATANA_LOG_JSON=1): ~/.katana/agente.jsonl (ao lado do KATANA_LOG, se este existir), uma linha JSON por
 * chamada, com os argumentos e o resultado ate 16 KB, duracao, codigo de saida/erro e o pedido/sessao; modo 0600; passa para
 * agente.jsonl.1 ao chegar a 64 MB. */
#define ALOG_ARGS 2000
#define ALOG_RES 1000
#define ALOG_JMAX 16384
#define ALOG_JROT (64LL * 1024 * 1024)
static double g_alog_t0;                  /* inicio da chamada (monotonico, segundos); 0 = sem medida (posto por dispatch.c) */
static int g_alog_req = -1;               /* numero do pedido (g_undo_req) */
static char g_alog_sess[256];             /* nome da sessao gravada, se houver */
static char g_alog_origin[24];            /* de onde vem a chamada (console, ui, headless, mcp-serve, teacher); vazio = teste ou comando de desenvolvimento */
/* separa o quinto campo ("\torigin=...") do resultado de uma linha do registro: corta o resultado ali e devolve a origem (sem a sessao, em
 * org), ou NULL se a linha nao tem origem (gravada antes de 2026-12-03) */
static const char *alog_origin_cut(char *res, char *org, size_t cap) {
    char *o = strstr(res, "\torigin=");
    if (!o) { if (cap) org[0] = 0; return NULL; }
    *o = 0; o += 8;
    size_t n = strcspn(o, "/\t\r\n");
    if (n >= cap) n = cap - 1;
    memcpy(org, o, n); org[n] = 0;
    return o;
}
static double alog_now(void) {
#ifdef _WIN32
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}
/* copia ate cap-1 bytes de src trocando quebras e tabulacoes por espaco; devolve quantos bytes de src ficaram de fora */
static size_t alog_flat(const char *src, size_t srclen, char *dst, size_t cap) {
    size_t n = 0, i = 0;
    for (; i < srclen && n < cap - 1; i++) { const char c = src[i]; dst[n++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c; }
    dst[n] = 0;
    return srclen - i;
}
static void alog_mark(char *dst, size_t cap, size_t cut) {       /* corte visivel */
    if (!cut) return;
    char m[40]; const int ml = snprintf(m, sizeof m, "...[+%zu]", cut);
    size_t n = strlen(dst);
    if (n + (size_t)ml >= cap) n = cap - 1 - (size_t)ml;
    memcpy(dst + n, m, (size_t)ml + 1);
}
/* JSON: escapa ate max bytes de s; cut recebe quantos ficaram de fora */
static void alog_jesc(FILE *f, const char *s, size_t max, size_t *cut) {
    const size_t L = strlen(s);
    size_t end = L < max ? L : max;
    while (end < L && end > 0 && ((unsigned char)s[end] & 0xC0) == 0x80) end--;       /* nao corta no meio de um caractere UTF-8 */
    fputc('"', f);
    for (size_t i = 0; i < end; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\r') fputs("\\r", f);
        else if (c == '\t') fputs("\\t", f);
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
    *cut = L - end;
}
static void alog_json(const char *dir, const char *name, const char *args, const char *res, double ms) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("KATANA_LOG_JSON"); on = e && atoi(e) != 0; }
    if (!on) return;
    char jp[1300];
    { const char *e = getenv("KATANA_LOG"); if (e && *e && dir[0]) snprintf(jp, sizeof jp, "%s/agente.jsonl", dir); else { char h[1024]; agent_home(h, sizeof h); snprintf(jp, sizeof jp, "%s/.katana/agente.jsonl", h); } }
#ifndef _WIN32
    { struct stat st; if (stat(jp, &st) == 0 && (long long)st.st_size >= ALOG_JROT) { char o[1320]; snprintf(o, sizeof o, "%s.1", jp); if (rename(jp, o) != 0) remove(jp); } }
    const int fd = open(jp, O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd < 0) return;
    FILE *f = fdopen(fd, "ab");
#else
    FILE *f = fopen(jp, "ab");
#endif
    if (!f) return;
    int fail = 0, code = -1;
    { const char *r = res; while (*r == ' ') r++; fail = !strncasecmp(r, "error", 5);
      const char *ec = strstr(res, "[exit code "); if (ec) { code = atoi(ec + 11); if (code) fail = 1; } }
    char ts[32]; const time_t t = time(NULL);
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%S%z", localtime(&t));
    size_t ca = 0, cr = 0, cx;
    fprintf(f, "{\"ts\":\"%s\",\"tool\":", ts);
    alog_jesc(f, name, 128, &cx);
    fputs(",\"args\":", f); alog_jesc(f, args, ALOG_JMAX, &ca);
    fputs(",\"result\":", f); alog_jesc(f, res, ALOG_JMAX, &cr);
    fprintf(f, ",\"args_cut\":%zu,\"result_cut\":%zu,\"ms\":%.0f,\"error\":%s,\"exit_code\":", ca, cr, ms, fail ? "true" : "false");
    if (code >= 0) fprintf(f, "%d", code); else fputs("null", f);
    fprintf(f, ",\"request\":%d,\"session\":", g_alog_req);
    if (g_alog_sess[0]) alog_jesc(f, g_alog_sess, 255, &cx); else fputs("null", f);
    fputs(",\"origin\":", f); alog_jesc(f, g_alog_origin[0] ? g_alog_origin : "test", 23, &cx);
    fprintf(f, ",\"pid\":%d}\n", (int)getpid());
    fclose(f);
}
/* valor de senha, token ou chave passado num comando: trocado por asteriscos, no lugar (mesmo tamanho). O registro de 25/11 guardou uma senha
 * escrita pelo modelo em `login -p '...'`; o que vai para o registro e para as licoes (agent/flowmem.c) passa por aqui. `-p` so conta em comando de
 * login (mkdir -p, ssh -p sao outra coisa). */
static void secret_mask(char *s) {
    static const char *const flag[] = {"--password", "--passwd", "--pass", "--token", "--secret", "--api-key", "--apikey", "PASSWORD=", "TOKEN=", "SECRET=", "API_KEY=", NULL};
    const int login = strstr(s, "login") || strstr(s, "auth") || strstr(s, "passw") || strstr(s, "mysql") || strstr(s, "sshpass");
    for (char *p = s; *p; p++) {
        size_t fl = 0;
        for (int i = 0; flag[i] && !fl; i++) if (!strncmp(p, flag[i], strlen(flag[i]))) fl = strlen(flag[i]);
        if (!fl && login && p[0] == ' ' && p[1] == '-' && p[2] == 'p' && p[3] == ' ') fl = 3;
        if (!fl) continue;
        char *v = p + fl;
        if (isalnum((unsigned char)*v) || *v == '-') continue;      /* --password-file, --tokens: outra opcao */
        while (*v == ' ' || *v == '=') v++;
        const char *h = v; while (*h == '\\' ) h++;
        if (!strncmp(h, "--help", 6) || *h == '-' ) continue;
        if (*v == '\\' && (v[1] == '"' || v[1] == '\'')) v++;
        const char q = (*v == '\'' || *v == '"') ? *v : 0;
        if (q) v++;
        while (*v && (q ? (*v != q && !(*v == '\\' && v[1] == q)) : (*v != ' ' && *v != '"' && *v != '\\' && *v != '\n'))) *v++ = '*';
        p = v > p ? v - 1 : p;
    }
}
static void agent_log_raw(const char *name, const char *args, const char *res);
static void agent_log(const char *name, const char *args, const char *res) {
    char *am = strdup(args);
    if (!am) { agent_log_raw(name, args, res); return; }
    secret_mask(am);
    agent_log_raw(name, am, res);
    free(am);
}
static void agent_log_raw(const char *name, const char *args, const char *res) {
    char p[1200], dir[1200], a[ALOG_ARGS + 40], r[ALOG_RES + 40];
    const double ms = g_alog_t0 > 0 ? (alog_now() - g_alog_t0) * 1000.0 : 0;
    g_alog_t0 = 0;
    const char *e = getenv("KATANA_LOG");
    if (e && *e) snprintf(p, sizeof p, "%s", e);
    else if (!g_alog_origin[0]) return;      /* teste ou comando de desenvolvimento sem KATANA_LOG: nada no registro do dono */
    else {
        char h[1024];
        agent_home(h, sizeof h);
#ifdef _WIN32
        snprintf(p, sizeof p, "%s\\.katana\\agente.log", h);
#else
        snprintf(p, sizeof p, "%s/.katana/agente.log", h);
#endif
    }
    snprintf(dir, sizeof dir, "%s", p);
    char *sl = strrchr(dir, '/'); char *bs = strrchr(dir, '\\');
    if (bs && (!sl || bs > sl)) sl = bs;
    if (sl) {
        *sl = 0;
#ifdef _WIN32
        CreateDirectoryA(dir, NULL);
#else
        mkdir(dir, 0700);
#endif
    } else dir[0] = 0;
    alog_json(dir, name, args, res, ms);
    size_t cut = alog_flat(args, strlen(args), a, ALOG_ARGS + 1);
    alog_mark(a, sizeof a, cut);
    const char *ec = strstr(res, "[exit code ");
    const char *rs = ec ? ec : res;
    size_t rl = strlen(rs);
    if (ec) { const char *cl = strchr(rs, ']'); if (cl) rl = (size_t)(cl - rs); }
    cut = alog_flat(rs, rl, r, ALOG_RES + 1);
    if (ec && !cut) { size_t n = strlen(r); r[n] = ']'; r[n + 1] = 0; }
    alog_mark(r, sizeof r, cut);
    FILE *f = fopen(p, "ab");
    if (!f) return;
    char ts[32];
    const time_t t = time(NULL);
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
    fprintf(f, "%s\t%s\t%s\t%s\torigin=%s%s%s\n", ts, name, a, r, g_alog_origin[0] ? g_alog_origin : "test", g_alog_sess[0] ? "/" : "", g_alog_sess);
    fclose(f);
}

/* uma linha por turno do modelo no mesmo registro: ferramenta "[turn]", argumentos "new=N reused=N prefill_s=X gen_s=X gen_tok=N"
 * (new = tokens de prompt processados de fato; reused = tokens que ja estavam no cache KV/prefixo), resultado "ok".
 * KATANA_LOG_TURNS=0 desliga. Os leitores ignoram ferramentas que comecam com "[". */
static void agent_log_turn(int nw, int reused, double pre_s, double gen_s, int gen) {
    const char *e = getenv("KATANA_LOG_TURNS");
    if (e && atoi(e) == 0) return;
    char a[160];
    snprintf(a, sizeof a, "new=%d reused=%d prefill_s=%.3f gen_s=%.3f gen_tok=%d", nw, reused, pre_s, gen_s, gen);
    agent_log_raw("[turn]", a, "ok");
}

/* caminho absoluto canonico (aceita ~); 0 se nao existir */
static int agent_resolve(const char *p, char *out, size_t cap) {
    char tmp[4200];
    if (p[0] == '~' && (p[1] == 0 || p[1] == '/' || p[1] == '\\')) {
        char h[1024]; agent_home(h, sizeof h);
        snprintf(tmp, sizeof tmp, "%s%s", h, p + 1);
    } else snprintf(tmp, sizeof tmp, "%s", p);
#ifdef _WIN32
    char full[4200];
    if (!_fullpath(full, tmp, sizeof full)) return 0;
    if (GetFileAttributesA(full) == INVALID_FILE_ATTRIBUTES) return 0;
    snprintf(out, cap, "%s", full);
    return 1;
#else
    char rp[4200];
    if (!realpath(tmp, rp)) return 0;
    snprintf(out, cap, "%s", rp);
    return 1;
#endif
}

static int path_under(const char *base, const char *p) {
    const size_t n = strlen(base);
    if (strncmp(base, p, n) != 0) return 0;
    if (n > 0 && (base[n - 1] == '/' || base[n - 1] == '\\')) return 1;
    return p[n] == 0 || p[n] == '/' || p[n] == '\\';
}

/* leitura de um caminho: dentro da pasta atual e livre; fora dela pede confirmacao uma vez por
 * pasta raiz (a propria pasta, ou a pasta que contem o arquivo) e lembra na sessao */
static int agent_read_access(const char *p, int is_dir, char *res, size_t cap, char *err, size_t ecap) {
    char cwd[4200];
    if (!*p) { snprintf(err, ecap, "error: empty path"); return 0; }
    if (!agent_resolve(p, res, cap)) { snprintf(err, ecap, "error: cannot open %s", p); return 0; }
    if (!agent_resolve(".", cwd, sizeof cwd)) cwd[0] = 0;
    if (cwd[0] && path_under(cwd, res)) return 1;
    char root[1024];
    snprintf(root, sizeof root, "%s", res);
    if (!is_dir) {
        struct stat st;
        if (stat(res, &st) == 0 && S_ISDIR(st.st_mode)) is_dir = 1;
    }
    if (!is_dir) {
        char *s = strrchr(root, '/');
        char *b = strrchr(root, '\\');
        if (b && (!s || b > s)) s = b;
        if (s && s != root) *s = 0;
    }
    for (int i = 0; i < g_nroots; i++) if (path_under(g_roots[i], res)) return 1;
    if (!agent_act("ler fora da pasta atual (vale para toda a pasta e subpastas nesta sessao)", root)) {
        snprintf(err, ecap, "error: the user denied access to %s", root);
        return 0;
    }
    if (g_nroots < 32) snprintf(g_roots[g_nroots++], sizeof g_roots[0], "%s", root);
    return 1;
}

/* ---- escrita: caminho relativo ou absoluto, dentro da pasta de trabalho (ou de uma pasta que o usuario liberou) ---- */
#ifndef _WIN32
static char g_wroots[32][1024];            /* pastas fora da pasta de trabalho liberadas para escrita nesta sessao */
static int g_nwroots;

/* resolve . e .. de um caminho absoluto, no lugar */
static void path_norm(char *p) {
    char out[4300]; size_t n = 0;
    out[0] = 0;
    const char *q = p;
    while (*q) {
        while (*q == '/') q++;
        if (!*q) break;
        const size_t l = strcspn(q, "/");
        if (l == 1 && q[0] == '.') { q += l; continue; }
        if (l == 2 && q[0] == '.' && q[1] == '.') { while (n > 0 && out[n - 1] != '/') n--; if (n > 0) n--; out[n] = 0; q += l; continue; }
        if (n + l + 2 >= sizeof out) break;
        out[n++] = '/'; memcpy(out + n, q, l); n += l; out[n] = 0;
        q += l;
    }
    snprintf(p, 4300, "%s", n ? out : "/");
}

/* caminho final (absoluto, com symlinks resolvidos nas partes que existem). 0 = recusado, com a mensagem em err */
static int agent_write_path(const char *in, char *res, size_t cap, char *err, size_t ecap) {
    char abs[4300], cwd[4200], rc[4200], head[4300], tail[4300], base[4300];
    if (!*in) { snprintf(err, ecap, "error: empty path"); return 0; }
    if (!getcwd(cwd, sizeof cwd)) { snprintf(err, ecap, "error: cannot read the working folder"); return 0; }
    if (!realpath(cwd, rc)) snprintf(rc, sizeof rc, "%s", cwd);
    if (in[0] == '~' && (in[1] == 0 || in[1] == '/')) { char h[1024]; agent_home(h, sizeof h); snprintf(abs, sizeof abs, "%s%s", h, in + 1); }
    else if (in[0] == '/') snprintf(abs, sizeof abs, "%s", in);
    else snprintf(abs, sizeof abs, "%s/%s", rc, in);
    path_norm(abs);
    snprintf(head, sizeof head, "%s", abs);
    tail[0] = 0;
    for (;;) {                                          /* o maior prefixo que existe, sem symlinks */
        if (realpath(head, base)) break;
        char *s = strrchr(head, '/');
        if (!s) { snprintf(err, ecap, "error: invalid path"); return 0; }
        char t2[4300];
        snprintf(t2, sizeof t2, "%s%s", s, tail);
        snprintf(tail, sizeof tail, "%s", t2);
        if (s == head) { head[1] = 0; if (!realpath(head, base)) { snprintf(err, ecap, "error: invalid path"); return 0; } break; }
        *s = 0;
    }
    if (strcmp(base, "/") == 0) snprintf(res, cap, "%s", tail[0] ? tail : "/");
    else snprintf(res, cap, "%s%s", base, tail);
    return 1;     /* so resolve o caminho; a autorizacao de escrita e separada (agent_write_access), como Read separa
                     agent_write_path (resolucao) de agent_read_access (autorizacao) */
}

/* escopo de escrita (F5 do teste de stress): por padrao, Write/Edit/NotebookEdit e a delecao de simbolo (Edit
 * where=delete) so valem dentro da pasta de trabalho atual; fora dela a chamada e recusada com uma mensagem clara
 * ao modelo (nunca um crash). Leitura continua livre (agent_read_access, sem recusa, so avisa no log). Duas valvulas,
 * as duas so o usuario humano controla (variavel de ambiente, lida uma vez no inicio do processo): KATANA_WRITE_SCOPE=0
 * tira o limite inteiro (comportamento antigo: qualquer pasta); KATANA_WRITE_ROOTS (caminhos absolutos separados por
 * ':') libera pastas extra so para esta sessao. g_wroots/g_nwroots ja existiam (usados por ctb_allowed em tools/bash.c)
 * sem nada que os preenchesse; write_scope_init() e quem fecha essa ponta. */
static int g_write_scope_off, g_ws_inited;
/* le as duas valvulas uma vez (uma por processo: a primeira chamada de agent_write_access ou trust_init, o que vier
 * primeiro); chamar de novo nao faz nada (sem isso, cada escrita acrescentaria KATANA_WRITE_ROOTS outra vez a g_wroots) */
static void write_scope_init(void) {
    if (g_ws_inited) return;
    g_ws_inited = 1;
    const char *e = getenv("KATANA_WRITE_SCOPE");
    g_write_scope_off = e && !strcmp(e, "0");
    const char *w = getenv("KATANA_WRITE_ROOTS");
    if (!w || !*w) return;
    char buf[4096];
    snprintf(buf, sizeof buf, "%s", w);
    char *sv = NULL;
    for (char *p = buf, *tok; (tok = strtok_r(p, ":", &sv)) != NULL; p = NULL) {
        char rp[4200];
        if (g_nwroots < 32 && realpath(tok, rp)) snprintf(g_wroots[g_nwroots++], sizeof g_wroots[0], "%.1023s", rp);
    }
}
/* autoriza escrever/apagar em res (ja resolvido por agent_write_path); 0 = recusado, com a mensagem em err.
 * write_scope_init() de novo aqui (e nao so em trust_init): "katana tool Nome '...'" de uma chamada so (main.c)
 * roda ferramentas sem passar por trust_init, para nao imprimir o banner da pasta de trabalho. */
static int agent_write_access(const char *res, char *err, size_t ecap) {
    write_scope_init();
    if (g_write_scope_off) return 1;
    char cwd[4200];
    if (!agent_resolve(".", cwd, sizeof cwd)) return 1;          /* nao deu para saber a pasta atual: nao bloqueia */
    if (path_under(cwd, res)) return 1;
    for (int i = 0; i < g_nwroots; i++) if (path_under(g_wroots[i], res)) return 1;
    snprintf(err, ecap, "error: %.300s is outside the working folder (%.300s); writing and deleting there is refused by default. "
             "Tell the user: to allow it for this session, start katana with KATANA_WRITE_ROOTS=%.300s (several paths separated by ':'), "
             "or with KATANA_WRITE_SCOPE=0 to remove the limit entirely.", res, cwd, res);
    return 0;
}

/* mkdir -p do diretorio que contem o arquivo */
static void mkdir_parents(const char *file) {
    char d[4300];
    snprintf(d, sizeof d, "%s", file);
    for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; }
}

/* pasta de trabalho do agente: so informa a pasta atual para a interface (marcador CWD). Nao pergunta nada: o pedido do usuario ja e a
 * autorizacao. KATANA_TRUST=0 volta a perguntar antes de cada acao (como KATANA_CONFIRM=1). */
static void trust_init(void) {
    char cwd[4200], rc[4200];
    if (!getcwd(cwd, sizeof cwd) || !realpath(cwd, rc)) snprintf(rc, sizeof rc, "?");
    const char *e = getenv("KATANA_TRUST");
    g_trust = !(e && *e && atoi(e) == 0);
    write_scope_init();
    if (getenv("KATANA_UI")) { printf("\x01" "CWD %s\t%d\n", rc, g_trust); fflush(stdout); }
    else fprintf(stderr, "[working folder: %s]\n", rc);
}
#else
/* so caminhos relativos dentro da pasta atual */
static int path_ok(const char *p) {
    if (!*p || p[0] == '/' || p[0] == '\\' || strchr(p, ':') || strstr(p, "..")) return 0;
    return 1;
}
static int agent_write_path(const char *in, char *res, size_t cap, char *err, size_t ecap) {
    if (!*in || in[0] == '/' || in[0] == '\\' || strchr(in, ':') || strstr(in, "..")) {      /* so caminhos relativos dentro da pasta atual */
        snprintf(err, ecap, "error: invalid path (only relative paths inside the current directory)"); return 0;
    }
    snprintf(res, cap, "%s", in);
    return 1;
}
static void mkdir_parents(const char *file) { (void)file; }
static void trust_init(void) {}
/* mesma regra de escopo, mais simples: so escreve dentro da pasta atual (KATANA_WRITE_SCOPE=0 tira o limite) */
static int agent_write_access(const char *res, char *err, size_t ecap) {
    const char *e = getenv("KATANA_WRITE_SCOPE");
    if (e && !strcmp(e, "0")) return 1;
    char full[4200], cwd[4200];
    if (_fullpath(full, res, sizeof full) && _fullpath(cwd, ".", sizeof cwd)) {
        size_t l = strlen(cwd);
        while (l && (cwd[l - 1] == '\\' || cwd[l - 1] == '/')) l--;
        if (!_strnicmp(full, cwd, l) && (!full[l] || full[l] == '\\' || full[l] == '/')) return 1;
    }
    snprintf(err, ecap, "error: %.300s is outside the working folder; writing and deleting there is refused by default.", res);
    return 0;
}
#endif

/* ---- busca de texto sem diferenciar maiusculas e nomes de pastas pulados ---- */
static int ci_find(const char *h, size_t hl, const char *needle_lc, size_t nl);

static int ci_find(const char *h, size_t hl, const char *needle_lc, size_t nl) {
    if (nl == 0 || hl < nl) return 0;
    for (size_t i = 0; i + nl <= hl; i++) {
        size_t j = 0;
        while (j < nl && tolower((unsigned char)h[i + j]) == (unsigned char)needle_lc[j]) j++;
        if (j == nl) return 1;
    }
    return 0;
}


static int sf_skip_dir(const char *n) {
    return strcmp(n, ".git") == 0 || strcmp(n, "node_modules") == 0 || strcmp(n, ".svn") == 0 ||
           strcmp(n, ".hg") == 0 || strcmp(n, "__pycache__") == 0 || strcmp(n, ".cache") == 0 ||
           strcmp(n, ".venv") == 0 || strcmp(n, "venv") == 0 || strcmp(n, "proc") == 0;
}



/* ---- memoria: implementada em agent/memory.c (incluido depois do tokenizador); aqui so as declaracoes ---- */
static void tool_remember(const char *fact, char *out, size_t cap);
static size_t mem_tail(int max, char *out, size_t cap);

