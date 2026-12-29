/* ---------- katana mcp serve --http: transporte Streamable HTTP (docs/studio/mcp.md) ----------
 * So em 127.0.0.1, sem opcao para outro endereco: para alcancar de fora, o dono poe um tunel ou um proxy com TLS na frente. Toda
 * requisicao precisa da chave (Authorization: Bearer) e, se trouxer Origin, a origem tem de ser desta maquina ou estar em --origin.
 * Um laco so (o de mcp_serve.c) cuida de tudo: nenhuma conexao bloqueia as outras. Uma requisicao por conexao (Connection: close). */
#define MCPH_CONNS 32
#define MCPH_HEAD 32768
#define MCPH_BODY ((size_t)4 << 20)
typedef struct { int fd, state, sse, want_sse, modern; unsigned gen; McpB in, out; size_t off; double t0; } McphConn;      /* state: 0 lendo, 1 esperando o trabalho, 2 gravando a resposta */
static McphConn g_mcph[MCPH_CONNS];
static int g_mcph_ls = -1, g_mcph_norg;
static char g_mcph_key[300];
static const char *g_mcph_org[8];

static McphConn *mcph_of(const McpsReq *q) { McphConn *c = &g_mcph[q->conn]; return c->fd > 0 && c->gen == q->gen ? c : NULL; }
static void mcph_flush(McphConn *c) {
    while (c->off < c->out.n) { const ssize_t w = send(c->fd, c->out.p + c->off, c->out.n - c->off, MSG_NOSIGNAL | MSG_DONTWAIT); if (w < 0 && errno == EINTR) continue; if (w <= 0) return; c->off += (size_t)w; }
    c->out.n = c->off = 0;
}
static void mcph_http(McphConn *c, int status, const char *type, const char *extra, const char *body) {
    char h[700]; const char *why = status == 200 ? "OK" : status == 202 ? "Accepted" : status == 400 ? "Bad Request" : status == 401 ? "Unauthorized" : status == 403 ? "Forbidden" : status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" : status == 413 ? "Content Too Large" : status == 431 ? "Request Header Fields Too Large" : "Error";
    snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\n%s%s%s%sContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", status, why, type ? "Content-Type: " : "", type ? type : "", type ? "\r\n" : "", extra ? extra : "", strlen(body));
    mcp_bputs(&c->out, h); mcp_bputs(&c->out, body); c->state = 2; c->t0 = cm_now();
}
static void mcph_deny(McphConn *c, int status, const char *extra, const char *msg) { McpB b = {0}; mcp_bputs(&b, "{\"jsonrpc\":\"2.0\",\"error\":{\"code\":-32600,\"message\":"); mcp_besc(&b, msg); mcp_bputs(&b, "}}"); mcph_http(c, status, "application/json", extra, b.p); free(b.p); }
static void mcph_event(McphConn *c, const char *msg) { mcp_bputs(&c->out, "event: message\ndata: "); mcp_bputs(&c->out, msg); mcp_bputs(&c->out, "\n\n"); }
/* resposta final de um pedido */
static void mcph_reply(const McpsReq *q, const char *msg, int status) {
    McphConn *c = mcph_of(q); if (!c) return;
    if (c->sse) { mcph_event(c, msg); c->state = 2; c->t0 = cm_now(); return; }
    char x[80] = ""; if (q->newsess) snprintf(x, sizeof x, "Mcp-Session-Id: %s\r\n", q->sess);
    mcph_http(c, status, "application/json", x, msg);
}
static void mcph_defer(const McpsReq *q) {      /* a resposta demora: abre o fluxo de eventos, se o cliente aceita */
    McphConn *c = mcph_of(q); if (!c) return;
    c->state = 1; c->modern = q->modern; if (!c->want_sse) return;      /* modern: nessa revisao, fechar a conexao cancela o pedido */
    c->sse = 1; mcp_bputs(&c->out, "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\nX-Accel-Buffering: no\r\nConnection: close\r\n\r\n");
}
static void mcph_note(const McpsReq *q, const char *msg) { McphConn *c = mcph_of(q); if (!c || !c->sse || c->out.n > ((size_t)1 << 20)) return; if (msg) mcph_event(c, msg); else mcp_bputs(&c->out, ":\n\n"); }
static void mcph_close(McphConn *c) { close(c->fd); free(c->in.p); free(c->out.p); const unsigned g = c->gen + 1; memset(c, 0, sizeof *c); c->gen = g; }

/* valor de um cabecalho em o; 0 se nao veio. Cabecalho repetido: vale o primeiro */
static int mcph_header(const char *head, const char *name, char *o, size_t cap) {
    const size_t nl = strlen(name); o[0] = 0;
    for (const char *l = strstr(head, "\r\n"); l && l[2] && l[2] != '\r'; l = strstr(l + 2, "\r\n")) {
        if (strncasecmp(l + 2, name, nl) || l[2 + nl] != ':') continue;
        const char *v = l + 3 + nl; v += strspn(v, " \t"); size_t n = strcspn(v, "\r\n"); while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
        if (n >= cap) n = cap - 1;
        memcpy(o, v, n); o[n] = 0; return 1;
    }
    return 0;
}
static int mcph_key_ok(const char *v) {      /* tempo igual para qualquer chave errada do mesmo tamanho */
    if (strncasecmp(v, "Bearer ", 7)) return 0;
    v += 7; v += strspn(v, " "); const size_t n = strlen(v), k = strlen(g_mcph_key); unsigned d = (unsigned)(n ^ k);
    for (size_t i = 0; i < n; i++) d |= (unsigned)((unsigned char)v[i] ^ (unsigned char)g_mcph_key[i % k]);
    return d == 0;
}
static int mcph_origin_ok(const char *o) {
    for (int i = 0; i < g_mcph_norg; i++) if (!strcasecmp(o, g_mcph_org[i])) return 1;
    const char *h = !strncmp(o, "http://", 7) ? o + 7 : !strncmp(o, "https://", 8) ? o + 8 : NULL; if (!h) return 0;
    const size_t n = *h == '[' ? strcspn(h, "]") + 1 : strcspn(h, ":/");
    return (n == 9 && (!strncasecmp(h, "localhost", 9) || !strncmp(h, "127.0.0.1", 9))) || (n == 5 && !strncmp(h, "[::1]", 5));
}
/* corpo em pedacos (Transfer-Encoding: chunked) para o: 1 pronto, 0 falta, -1 malformado ou grande demais */
static int mcph_chunks(const char *p, const char *end, McpB *o) {
    for (;;) {
        const char *l = memchr(p, '\n', (size_t)(end - p)); if (!l) return end - p > 40 ? -1 : 0;
        char *e; const unsigned long n = strtoul(p, &e, 16); if (e == p || !isxdigit((unsigned char)*p) || n > MCPH_BODY || o->n + n > MCPH_BODY) return -1;
        p = l + 1; if (!n) return 1;      /* os cabecalhos finais nao interessam: a conexao fecha depois da resposta */
        if ((size_t)(end - p) < n + 2) return 0;
        mcp_bput(o, p, n); p += n; if (p[0] != '\r' || p[1] != '\n') return -1;
        p += 2;
    }
}
static void mcph_request(McphConn *c) {      /* c->in tem o que chegou ate agora; volta sem fazer nada se falta */
    char v[1200], *he = strstr(c->in.p, "\r\n\r\n");
    if (!he) { if (c->in.n > MCPH_HEAD) mcph_deny(c, 431, NULL, "headers are too large"); return; }
    if ((size_t)(he - c->in.p) > MCPH_HEAD) { mcph_deny(c, 431, NULL, "headers are too large"); return; }
    char *body = he + 4, save = *body; *body = 0;      /* so os cabecalhos, enquanto se le deles */
    char m[12] = "", path[200] = ""; sscanf(c->in.p, "%11s %199s", m, path); path[strcspn(path, "?")] = 0;
    /* quem e, antes de esperar o corpo */
    if (mcph_header(c->in.p, "Origin", v, sizeof v) && !mcph_origin_ok(v)) { mcph_deny(c, 403, NULL, "this origin is not allowed (--origin URL allows one)"); return; }
    if (!mcph_header(c->in.p, "Authorization", v, sizeof v) || !mcph_key_ok(v)) { mcph_deny(c, 401, "WWW-Authenticate: Bearer\r\n", "a valid Authorization: Bearer token is required"); return; }
    if (strcmp(path, "/mcp")) { mcph_deny(c, 404, NULL, "the endpoint is /mcp"); return; }
    if (strcmp(m, "POST")) { mcph_deny(c, 405, "Allow: POST\r\n", "only POST is used here"); return; }
    McpB b = {0}; mcp_bput(&b, "", 0);
    if (mcph_header(c->in.p, "Transfer-Encoding", v, sizeof v)) {
        *body = save; const int r = strcasecmp(v, "chunked") ? -1 : mcph_chunks(body, c->in.p + c->in.n, &b); if (r <= 0) { free(b.p); if (r) mcph_deny(c, 400, NULL, "bad request body"); return; }
        *body = 0;
    } else {
        char *e = v; const int has = mcph_header(c->in.p, "Content-Length", v, sizeof v); const unsigned long long n = has && isdigit((unsigned char)v[0]) ? strtoull(v, &e, 10) : 0; if (!has || e == v || *e) { free(b.p); mcph_deny(c, 400, NULL, "Content-Length is required"); return; }
        if (n > MCPH_BODY) { free(b.p); mcph_deny(c, 413, NULL, "the request is too large"); return; }
        if ((size_t)(c->in.p + c->in.n - body) < n) { *body = save; free(b.p); return; }
        *body = save; mcp_bput(&b, body, (size_t)n); *body = 0;
    }
    McpsReq q = {.http = 1, .conn = (int)(c - g_mcph), .gen = c->gen}; char pv[60], hm[100], hn[200];
    mcph_header(c->in.p, "Accept", v, sizeof v); c->want_sse = strstr(v, "text/event-stream") != NULL;
    mcph_header(c->in.p, "Mcp-Session-Id", q.sess, sizeof q.sess); mcph_header(c->in.p, "MCP-Protocol-Version", pv, sizeof pv); mcph_header(c->in.p, "Mcp-Method", hm, sizeof hm); mcph_header(c->in.p, "Mcp-Name", hn, sizeof hn);
    const char *o = mcp_ws(b.p); q.hver = pv; q.hmethod = hm; q.hname = hn; const char *oe = *o == '{' ? mcp_skip(o) : NULL;
    if (!oe || *mcp_ws(oe) || strlen(b.p) != b.n) mcph_deny(c, 400, NULL, "the body must be one JSON-RPC message");
    else { c->state = 1; if (!mcps_handle(&q, o)) mcph_http(c, 202, NULL, NULL, ""); }      /* notificacao: nada a responder */
    free(b.p);
}
static int mcph_fds(struct pollfd *p, int max) {
    int n = 0; if (g_mcph_ls < 0 || !max) return 0;
    int room = 0; for (int i = 0; i < MCPH_CONNS; i++) room |= !g_mcph[i].fd;
    if (room) p[n++] = (struct pollfd){g_mcph_ls, POLLIN, 0};
    for (int i = 0; i < MCPH_CONNS && n < max; i++) if (g_mcph[i].fd > 0) p[n++] = (struct pollfd){g_mcph[i].fd, (short)(POLLIN | (g_mcph[i].out.n ? POLLOUT : 0)), 0};
    return n;
}
static void mcph_tick(void) {
    if (g_mcph_ls < 0) return;
    const double now = cm_now();
    for (int i = 0; i < MCPH_CONNS; i++) {
        McphConn *c = &g_mcph[i];
        if (!c->fd) {
            const int s = accept(g_mcph_ls, NULL, NULL); if (s < 0) continue;
            if (s == 0) { close(s); continue; }
            fcntl(s, F_SETFD, FD_CLOEXEC); fcntl(s, F_SETFL, O_NONBLOCK); c->fd = s; c->t0 = now; mcp_bput(&c->in, "", 0); mcp_bput(&c->out, "", 0);
        }
        char b[16384]; ssize_t n; int gone = 0;
        while ((n = recv(c->fd, b, sizeof b, MSG_DONTWAIT)) > 0) if (c->state == 0) { mcp_bput(&c->in, b, (size_t)n); if (c->in.n > MCPH_HEAD + 2 * MCPH_BODY) break; }
        if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) gone = 1;
        if (!gone && c->state == 0 && c->in.n) mcph_request(c);
        if (c->out.n) mcph_flush(c);
        if (c->state == 2 && !c->out.n) { shutdown(c->fd, SHUT_WR); mcph_close(c); continue; }
        if (gone || (c->state != 1 && now - c->t0 > 60)) {
            const McpsReq q = {.http = 1, .conn = i, .gen = c->gen}; mcpw_gone(&q, NULL, 0, c->modern); mcph_close(c);
        }
    }
}
/* a chave: KATANA_MCP_TOKEN, --token-file, ou ~/.katana/mcp-token, criada na primeira vez e so do usuario */
static int mcph_key(const char *file) {
    const char *e = getenv("KATANA_MCP_TOKEN"); char p[1200], h[1024];
    if (e && *e) { if (strlen(e) >= sizeof g_mcph_key) { fprintf(stderr, "katana mcp serve: KATANA_MCP_TOKEN is too long\n"); return 0; } snprintf(g_mcph_key, sizeof g_mcph_key, "%s", e); unsetenv("KATANA_MCP_TOKEN"); snprintf(p, sizeof p, "KATANA_MCP_TOKEN"); }
    else {
        agent_home(h, sizeof h); if (file) snprintf(p, sizeof p, "%s", file); else snprintf(p, sizeof p, "%s/.katana/mcp-token", h);
        FILE *f = fopen(p, "r");
        if (!f && errno == ENOENT) {
            unsigned char r[32]; char d[1200]; snprintf(d, sizeof d, "%s/.katana", h); if (!file) mkdir(d, 0700);
            FILE *u = fopen("/dev/urandom", "rb"); const int ok = u && fread(r, 1, sizeof r, u) == sizeof r; if (u) fclose(u);
            const int fd = ok ? open(p, O_WRONLY | O_CREAT | O_EXCL, 0600) : -1; if (fd < 0) { fprintf(stderr, "katana mcp serve: cannot create the token file %s\n", p); return 0; }
            char t[66]; for (int i = 0; i < 32; i++) snprintf(t + 2 * i, 3, "%02x", r[i]); t[64] = '\n'; const int w = write(fd, t, 65) == 65; close(fd); if (!w) return 0;
            f = fopen(p, "r");
        }
        if (!f || !fgets(g_mcph_key, sizeof g_mcph_key, f)) { fprintf(stderr, "katana mcp serve: cannot read the token file %s\n", p); if (f) fclose(f); return 0; }
        fclose(f); g_mcph_key[strcspn(g_mcph_key, "\r\n")] = 0;
    }
    if (strlen(g_mcph_key) < 24) { fprintf(stderr, "katana mcp serve: the token (%s) must have at least 24 characters\n", p); return 0; }
    fprintf(stderr, "katana mcp serve: every request needs the header Authorization: Bearer TOKEN; the token is in %s\n", p); return 1;
}
static int mcph_listen(int port) {
    const int s = socket(AF_INET, SOCK_STREAM, 0), one = 1; struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s < 0) return 0;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); fcntl(s, F_SETFD, FD_CLOEXEC); fcntl(s, F_SETFL, O_NONBLOCK);
    socklen_t l = sizeof a; if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 32) || getsockname(s, (struct sockaddr *)&a, &l)) { fprintf(stderr, "katana mcp serve: cannot listen on 127.0.0.1:%d: %s\n", port, strerror(errno)); close(s); return 0; }
    g_mcph_ls = s; fprintf(stderr, "katana mcp serve: http://127.0.0.1:%d/mcp (this machine only)\n", ntohs(a.sin_port)); return 1;
}
