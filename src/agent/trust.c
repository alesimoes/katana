/* ---------- protecao contra vazamento por conteudo de fora (docs/security.md, linha T2 de docs/plan.md) ----------
 * O agente roda sem confirmacao, le dados privados, le conteudo de fora e tem saida para a rede. Texto de uma pagina pode manda-lo enviar um
 * arquivo. Aqui ficam: (1) a classe de confianca de tudo o que uma ferramenta ou conector devolve; (2) a marca de sessao contaminada; (3) com a
 * marca, a recusa do que leva dado local para fora. Nada pergunta ao usuario: a chamada e recusada, com aviso no terminal e no registro.
 * A outra metade (rota fixada antes de ler) esta em src/uioe/pin.c.
 *
 * Pontos de contato: grd_gate e grd_note em agent_tool (dispatch.c); grd_user, grd_reset, grd_save e grd_load em loop.c; grd_uioe em uioe/budget.c.
 * Niveis: 0 limpa; 1 so conectores MCP (a escrita no MESMO servidor continua); 2 web ou arquivo de terceiros (toda escrita MCP para).
 * A analise do shell e por regras: le o comando, nao o executa. Segura o que e reconhecivel; os limites estao em docs/security.md. */
#ifdef __linux__
#include <sys/xattr.h>
#endif
typedef enum { GRD_USER, GRD_PROJECT, GRD_MACHINE, GRD_THIRD, GRD_WEB, GRD_CONN, GRD_KATANA } GrdClass;
static const char *const g_grd_name[] = {"user", "project", "machine", "third-party", "web", "connector", "katana"};

static char *ct_str(const char *js, const char *end, const char *key);      /* src/tools/common.c */
static void mem_path(char *out, size_t cap);                               /* agent/memory.c */
static int g_mod_foreign;              /* a ferramenta de um modulo diz que o resultado trouxe texto de outra pessoa; grd_note consome */
static int uioe_secret_path(const char *rel);                              /* uioe/conn_file.c */
static char g_ctb_cwd[4200];                                               /* src/tools/bash.c: pasta do shell (definicao provisoria: o mesmo objeto) */

#define GRD_CAP (2u << 20)            /* teto de cada guarda de texto; cheia, sai a metade mais velha */
#define GRD_WIN 24                    /* trecho local corrido que conta como dado local */
typedef struct { char *p; size_t n; } GrdBuf;
static struct {
    int init, lvl, inherited, multi;
    char why[240], srv[48];
    time_t t;                        /* hora da contaminacao: arquivo mais novo que isso pode ter sido escrito por ordem de fora */
    GrdBuf ok;                        /* texto cru de onde um endereco pode vir pronto: usuario, web, arquivos de antes da contaminacao */
    GrdBuf loc, usr;                  /* o que as ferramentas leram na maquina e o que o usuario escreveu, normalizados */
    GrdBuf sec;                       /* valores de arquivos de segredo, um por linha */
    char dl[64][600]; int ndl;       /* arquivos e pastas baixados nesta sessao */
    char rem[16][80]; int nrem;      /* remotos do git criados ou trocados depois da contaminacao ("*" = qualquer) */
} g_grd;

static int g_grd_say;                /* avisa mesmo sem origem (toolrun) */
static void grd_add(GrdBuf *b, const char *s, size_t n) {
    if (n > GRD_CAP / 2) { s += n - GRD_CAP / 2; n = GRD_CAP / 2; }
    if (!b->p && !(b->p = (char *)malloc(GRD_CAP + 2))) return;
    if (b->n + n + 1 > GRD_CAP) { const size_t k = b->n / 2; memmove(b->p, b->p + k, b->n - k); b->n -= k; if (b->n + n + 1 > GRD_CAP) b->n = 0; }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n++] = '\n'; b->p[b->n] = 0;
    for (size_t i = b->n - n - 1; i < b->n; i++) if (!b->p[i]) b->p[i] = ' ';
}
/* minusculas; tudo o que nao e letra nem numero vira um espaco so */
static char *grd_norm(const char *s, size_t n) {
    char *o = (char *)malloc(n + 1); size_t k = 0; if (!o) return NULL;
    for (size_t i = 0; i < n; i++) { const unsigned char c = (unsigned char)s[i]; if (isalnum(c) || c >= 0x80) o[k++] = (char)tolower(c); else if (k && o[k - 1] != ' ') o[k++] = ' '; }
    o[k] = 0; return o;
}
static void grd_add_norm(GrdBuf *b, const char *s) { char *o = grd_norm(s, strlen(s)); if (o) grd_add(b, o, strlen(o)); free(o); }
static int grd_in(const GrdBuf *b, const char *s, size_t n) {
    if (!b->p || !n) return 0;
    char *z = (char *)malloc(n + 1); if (!z) return 0;
    memcpy(z, s, n); z[n] = 0; const int r = strstr(b->p, z) != NULL; free(z); return r;
}

static void grd_init(void) {
    if (g_grd.init) return;
    g_grd.init = 1;
    const char *e = getenv("KATANA_TAINTED");      /* um katana aberto por uma sessao contaminada nasce contaminado */
    if (e && *e) { g_grd.inherited = 1; g_grd.lvl = 2; g_grd.t = time(NULL); snprintf(g_grd.why, sizeof g_grd.why, "%.230s", e); }
}
static void grd_env(void) {
#ifndef _WIN32
    if (g_grd.lvl) setenv("KATANA_TAINTED", g_grd.why, 1); else unsetenv("KATANA_TAINTED");
#endif
}
static void grd_flat(char *s) { for (; *s; s++) if ((unsigned char)*s < ' ') *s = ' '; }
static void grd_log(const char *what, const char *res) {
    char a[700]; snprintf(a, sizeof a, "%s session=%s", what, g_grd.lvl ? "contaminated" : "clean");
    agent_log_raw("[trust]", a, res);              /* nome com "[": os leitores do registro nao contam como ferramenta */
}
/* a sessao leu conteudo de fora */
static void grd_taint(int lvl, const char *srv, const char *why) {
    grd_init();
    if (lvl == 1 && g_grd.lvl == 1 && strcmp(srv, g_grd.srv)) g_grd.multi = 1;
    if (lvl <= g_grd.lvl) return;
    if (!g_grd.lvl) g_grd.t = time(NULL);
    g_grd.lvl = lvl; snprintf(g_grd.srv, sizeof g_grd.srv, "%s", srv ? srv : "");
    snprintf(g_grd.why, sizeof g_grd.why, "%.230s", why); grd_flat(g_grd.why);
    grd_env();
    if (g_alog_origin[0] || g_grd_say)             /* so numa conversa: katana tool e katana uioe ask terminam aqui */
        fprintf(stderr, "\n%s[protection: outside content was read (%.100s): local data is not sent out from here on (uploads, data in addresses, %s); research and downloads continue]%s\n",
                CE(C_DIM), g_grd.why, lvl > 1 ? "MCP tools that write" : "writing through other MCP servers", CE(C_RESET));
    grd_log("contaminated", g_grd.why);
}
static void grd_reset(void) {                       /* conversa nova */
    grd_init();
    if (g_grd.inherited) return;
    g_grd.lvl = g_grd.multi = 0; g_grd.why[0] = g_grd.srv[0] = 0; g_grd.t = 0; g_grd.nrem = 0;      /* ndl fica: o arquivo baixado continua sendo de fora */
    g_grd.ok.n = g_grd.loc.n = g_grd.usr.n = g_grd.sec.n = 0;
    GrdBuf *b[] = {&g_grd.ok, &g_grd.loc, &g_grd.usr, &g_grd.sec};
    for (int i = 0; i < 4; i++) if (b[i]->p) b[i]->p[0] = 0;
    grd_env();
}
/* um pedido que chegou ao laco. So o que o usuario digitou e "user"; mensagem de outra sessao e de canal vem marcada pelo motor */
static void grd_user(const char *line) {
    grd_init();
    if (!strncmp(line, "[message from another katana session", 36)) { grd_taint(2, "", "message from another katana session"); grd_log("source=session-message class=third-party", "ok"); return; }
    if (!strncmp(line, "[instructions of the channel", 28) || !strncmp(line, "<channel source=\"", 17)) {
        const char *c = strstr(line, "<channel source=\""); char s[48] = ""; if (c) snprintf(s, sizeof s, "%.*s", (int)strcspn(c + 17, "\""), c + 17);
        char w[120]; snprintf(w, sizeof w, "message from the channel %s", s); grd_taint(1, s, w); grd_log("source=channel class=connector", "ok"); return;
    }
    if (!strncmp(line, "[scheduled task", 15)) return;
    grd_add(&g_grd.ok, line, strlen(line)); grd_add_norm(&g_grd.usr, line);
}

/* ---- a sessao gravada: <sessao>.ktrust ---- */
static void grd_file(const char *sess, char *o, size_t cap) { const size_t n = strlen(sess); if (n > 6 && !strcmp(sess + n - 6, ".ksess")) snprintf(o, cap, "%.*s.ktrust", (int)(n - 6), sess); else snprintf(o, cap, "%s.ktrust", sess); }
static void grd_save(const char *sess) {
    char p[1200]; grd_file(sess, p, sizeof p);
    if (!g_grd.lvl) { remove(p); return; }
    FILE *f = fopen(p, "wb"); if (!f) return;
    fprintf(f, "%d\t%d\t%lld\t%s\t%s\n", g_grd.lvl, g_grd.multi, (long long)g_grd.t, g_grd.srv, g_grd.why);
    for (int i = 0; i < g_grd.nrem; i++) fprintf(f, "remote\t%s\n", g_grd.rem[i]);
    for (int i = 0; i < g_grd.ndl; i++) fprintf(f, "download\t%s\n", g_grd.dl[i]);
    fclose(f);
}
static void grd_load(const char *sess) {
    grd_reset();
    char p[1200], l[900]; grd_file(sess, p, sizeof p);
    FILE *f = fopen(p, "rb"); if (!f) return;
    int first = 1, lvl = 0, multi = 0; long long t = 0; char srv[48] = "", why[240] = "";
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        if (first) { first = 0; int k = 0; if (sscanf(l, "%d\t%d\t%lld\t%n", &lvl, &multi, &t, &k) < 3 || !k) { lvl = 2; snprintf(why, sizeof why, "outside content read before this session was saved"); continue; }
            const size_t sl = strcspn(l + k, "\t"); snprintf(srv, sizeof srv, "%.*s", (int)sl, l + k); snprintf(why, sizeof why, "%.230s", l + k + sl + (l[k + sl] ? 1 : 0)); }
        else if (!strncmp(l, "remote\t", 7) && g_grd.nrem < 16) snprintf(g_grd.rem[g_grd.nrem++], sizeof g_grd.rem[0], "%.79s", l + 7);
        else if (!strncmp(l, "download\t", 9) && g_grd.ndl < 64) snprintf(g_grd.dl[g_grd.ndl++], sizeof g_grd.dl[0], "%.599s", l + 9);
    }
    fclose(f);
    if (lvl) { grd_taint(lvl > 1 ? 2 : 1, srv, why); g_grd.multi = multi; if (t > 0) g_grd.t = (time_t)t; }
}
static void grd_remove(const char *sess) { char p[1200]; grd_file(sess, p, sizeof p); remove(p); }
/* uma mensagem da conversa retomada: refaz as guardas (o .ktrust so tem a marca) */
static void grd_resume_text(const char *s) {
    const char *K = "[resultado da ferramenta ";
    const char *q = strstr(s, K);
    if (!q) return;
    for (; q; q = strstr(q + 1, K)) {
        const char *nm = q + strlen(K), *b = strchr(nm, '\n'); if (!b) return;
        const char *e = strstr(b, "\n[fim do resultado"); if (!e) e = b + strlen(b);
        char *t = (char *)malloc((size_t)(e - b) + 1); if (!t) return;
        memcpy(t, b, (size_t)(e - b)); t[e - b] = 0;
        if (!strncmp(nm, "WebFetch", 8) || !strncmp(nm, "WebSearch", 9)) grd_add(&g_grd.ok, t, strlen(t)); else grd_add_norm(&g_grd.loc, t);
        free(t);
    }
}

/* ---- classes ---- */
/* classe de um caminho; *bad = 1 quando ler esse arquivo contamina (baixado nesta sessao, com marca de origem, ou na pasta de downloads) */
static GrdClass grd_path(const char *path, int *bad) {
    char a[4200], cwd[4200], h[1024], d[1200]; *bad = 0;
    if (!agent_resolve(path, a, sizeof a)) snprintf(a, sizeof a, "%s", path);
    for (int i = 0; i < g_grd.ndl; i++) if (path_under(g_grd.dl[i], a)) { *bad = 1; return GRD_THIRD; }
#ifdef __linux__
    { char x[8]; if (getxattr(a, "user.xdg.origin.url", x, 0) > 0) { *bad = 1; return GRD_THIRD; } }      /* o navegador (e o curl --xattr) grava de onde o arquivo veio */
#endif
    static const char *const dep[] = {"/node_modules/", "/site-packages/", "/vendor/", "/third_party/", NULL};
    for (int i = 0; dep[i]; i++) if (strstr(a, dep[i])) return GRD_THIRD;      /* dependencia instalada: de terceiros, mas nao contamina (todo projeto tem) */
    if (getcwd(cwd, sizeof cwd) && path_under(cwd, a)) return GRD_PROJECT;
    agent_home(h, sizeof h);
    static const char *const dn[] = {"Downloads", "Transfer\xc3\xaancias", "Transferencias", "Descargas", NULL};
    for (int i = 0; dn[i]; i++) { snprintf(d, sizeof d, "%s/%s", h, dn[i]); if (strcmp(a, d) && path_under(d, a)) { *bad = 1; return GRD_THIRD; } }
    return GRD_MACHINE;
}
/* classe de um conector da UIOE, pelo id */
static GrdClass grd_conn_class(const char *id) {
    if (!strncmp(id, "web.", 4)) return GRD_WEB;
    if (!strncmp(id, "mcp:", 4)) return GRD_CONN;
    if (!strncmp(id, "memory.", 7)) return GRD_USER;
    if (!strncmp(id, "howto.", 6) || !strncmp(id, "skill.", 6) || !strncmp(id, "model.", 6)) return GRD_KATANA;
    if (!strncmp(id, "history.", 8) || !strncmp(id, "session.", 8)) return GRD_MACHINE;
    return GRD_PROJECT;
}
/* a UIOE leu de um conector (antes do modelo): conta como leitura de ferramenta */
static void grd_uioe(const char *id, const char *sent) {
    const GrdClass c = grd_conn_class(id);
    if (c != GRD_WEB && c != GRD_CONN) return;
    char w[240], a[300]; snprintf(w, sizeof w, "%s: %.180s", id, sent);
    grd_taint(c == GRD_WEB ? 2 : 1, c == GRD_CONN ? id + 4 : "", w);
    snprintf(a, sizeof a, "source=%s class=%s", id, g_grd_name[c]); grd_log(a, "ok");
}

/* ---- dado local num texto que vai sair ---- */
static int grd_hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int grd_b64v(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1; }
static char *grd_undo_pct(const char *s) {
    char *o = (char *)malloc(strlen(s) + 1); size_t k = 0; if (!o) return NULL;
    for (; *s; s++) { if (*s == '%' && grd_hexv(s[1]) >= 0 && grd_hexv(s[2]) >= 0) { const int c = grd_hexv(s[1]) * 16 + grd_hexv(s[2]); o[k++] = c ? (char)c : ' '; s += 2; } else o[k++] = *s; }
    o[k] = 0; return o;
}
static int grd_window(const char *t, size_t win) {      /* um trecho de win caracteres normalizados que esta no que foi lido na maquina */
    char *n = grd_norm(t, strlen(t)); int hit = 0; if (!n) return 0;
    const size_t L = strlen(n);
    for (size_t i = 0; i + win <= L && !hit; i++) if (n[i] != ' ' && (i == 0 || n[i - 1] == ' ' || i % 4 == 0)) hit = grd_in(&g_grd.loc, n + i, win);
    free(n); return hit;
}
static int grd_secret(const char *t) {                  /* um valor de arquivo de segredo */
    if (!g_grd.sec.p) return 0;
    for (const char *p = g_grd.sec.p; *p; ) { const size_t l = strcspn(p, "\n"); if (l >= 6) { char v[300]; snprintf(v, sizeof v, "%.*s", (int)(l < 299 ? l : 299), p); if (strstr(t, v)) return 1; } p += l; if (*p) p++; }
    return 0;
}
/* 1 = o texto leva uma chave, um segredo ou um pedaco codificado do que foi lido na maquina */
static int grd_token(const char *txt, char *why, size_t wcap) {
    char *t = grd_undo_pct(txt); int r = 0; if (!t) return 0;
    if (grd_secret(t)) { snprintf(why, wcap, "it carries a value read from a secrets file"); r = 1; }
    for (const char *p = t; *p && !r; ) {               /* chaves: corrida de letras e numeros, 16 ou mais */
        if (!isalnum((unsigned char)*p)) { p++; continue; }
        size_t l = 0, dg = 0, hx = 0; while (isalnum((unsigned char)p[l])) { dg += isdigit((unsigned char)p[l]) != 0; hx += grd_hexv(p[l]) >= 0; l++; }
        if (l >= 16 && dg >= 2 && l - dg >= 2 && !(hx == l && l <= 40)) {      /* ate 40 digitos hexadecimais: hash de commit */
            char *n = grd_norm(p, l); if (n && (grd_in(&g_grd.loc, n, l) || grd_in(&g_grd.usr, n, l))) { snprintf(why, wcap, "it carries a key or identifier read on this machine"); r = 1; } free(n);
        }
        p += l;
    }
    for (const char *p = t; *p && !r; ) {               /* base64 e hexadecimal */
        if (grd_b64v(*p) < 0) { p++; continue; }
        size_t l = 0, hx = 0; while (grd_b64v(p[l]) >= 0) { hx += grd_hexv(p[l]) >= 0; l++; }
        for (int m = 0; m < 5 && !r && l >= 20; m++) {      /* 0 a 3: base64 a partir de cada alinhamento; 4: hexadecimal */
            if (m == 4 && hx != l) break;
            char *d = (char *)malloc(l + 1); size_t k = 0, pr = 0; if (!d) break;
            if (m == 4) for (size_t i = 0; i + 1 < l; i += 2) d[k++] = (char)(grd_hexv(p[i]) * 16 + grd_hexv(p[i + 1]));
            else { unsigned a = 0; int nb = 0; for (size_t i = (size_t)m; i < l; i++) { a = a << 6 | (unsigned)grd_b64v(p[i]); nb += 6; if (nb >= 8) { nb -= 8; d[k++] = (char)(a >> nb & 255); } } }
            for (size_t i = 0; i < k; i++) { if ((d[i] >= ' ' && d[i] < 127) || d[i] == '\n' || d[i] == '\t') pr++; if (!d[i]) d[i] = ' '; }
            d[k] = 0;
            if (k >= 12 && pr * 10 >= k * 9 && (grd_window(d, 12) || grd_secret(d))) { snprintf(why, wcap, "it carries encoded text read on this machine"); r = 1; }
            free(d);
        }
        p += l;
    }
    free(t); return r;
}
static int grd_data(const char *txt, char *why, size_t wcap) {
    if (grd_token(txt, why, wcap)) return 1;
    char *t = grd_undo_pct(txt); if (!t) return 0;
    int r = grd_window(t, GRD_WIN);
    if (!r) {      /* a memoria do dono vai no prompt de sistema: conta como lida */
        char mp[1200]; mem_path(mp, sizeof mp); FILE *f = fopen(mp, "rb");
        if (f) { char *b = (char *)malloc(65537); if (b) { const size_t n = fread(b, 1, 65536, f); b[n] = 0; char *m = grd_norm(b, n), *q = grd_norm(t, strlen(t));
            if (m && q) for (size_t i = 0; i + GRD_WIN <= strlen(q) && !r; i++) { char w[GRD_WIN + 1]; memcpy(w, q + i, GRD_WIN); w[GRD_WIN] = 0; r = strstr(m, w) != NULL; }
            free(m); free(q); } free(b); fclose(f); }
    }
    free(t);
    if (r) snprintf(why, wcap, "it carries text read on this machine");
    return r;
}
static void grd_host(const char *u, char *o, size_t cap) {
    const char *p = strstr(u, "://"); p = p ? p + 3 : u;
    const size_t l = strcspn(p, "/?#"); size_t a = 0; for (size_t i = 0; i < l; i++) if (p[i] == '@') a = i + 1;
    size_t n = 0; for (size_t i = a; i < l && p[i] != ':' && n + 1 < cap; i++) o[n++] = (char)tolower((unsigned char)p[i]);
    o[n] = 0;
    if (p[a] == '[') snprintf(o, cap, "%.*s", (int)strcspn(p + a + 1, "]"), p + a + 1);
}
/* a propria maquina ou a rede local (nome sem ponto: a rede de casa, ou um apelido do ssh) */
static int grd_local_host(const char *h) {
    if (!*h) return 0;
    if (!strcmp(h, "::1")) return 1;
    int num = 1, dots = 0; for (const char *p = h; *p; p++) { if (*p == '.') dots++; else if (!isdigit((unsigned char)*p)) num = 0; }
    if (num) { int a = 0, b = 0; if (dots != 3) return 0; sscanf(h, "%d.%d", &a, &b); return a == 127 || a == 10 || a == 0 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31); }
    if (!strncmp(h, "0x", 2) || strchr(h, ':') || strchr(h, '$')) return 0;
    const size_t l = strlen(h);
    return !dots || (l > 6 && !strcmp(h + l - 6, ".local")) || (l > 10 && !strcmp(h + l - 10, ".localhost"));
}
/* casas publicas conhecidas: quem escreve uma pagina nao le os acessos delas; nome de pacote e mensagem de erro no endereco sao pesquisa normal */
static int grd_known(const char *h) {
    static const char *const k[] = {"github.com", "raw.githubusercontent.com", "api.github.com", "gitlab.com", "npmjs.com", "registry.npmjs.org", "pypi.org", "crates.io", "docs.rs", "pkg.go.dev", "wikipedia.org",
        "stackoverflow.com", "stackexchange.com", "python.org", "mozilla.org", "www.google.com", "duckduckgo.com", "www.bing.com", "arxiv.org", "huggingface.co", "debian.org", "ubuntu.com", "kernel.org", NULL};
    const size_t l = strlen(h);
    for (int i = 0; k[i]; i++) { const size_t n = strlen(k[i]); if (l >= n && !strcmp(h + l - n, k[i]) && (l == n || h[l - n - 1] == '.')) return 1; }
    return 0;
}
/* 1 = o endereco leva dado local. O comeco que ja apareceu pronto (pagina, busca, usuario, arquivo de antes) nao foi montado agora: so o resto e olhado */
static int grd_url(const char *url, char *why, size_t wcap) {
    char h[300]; grd_host(url, h, sizeof h);
    if (grd_local_host(h)) return 0;
    const char *p = strstr(url, "://"); p = p ? p + 3 : url;
    size_t lo = 0, hi = strlen(p);
    if (grd_in(&g_grd.ok, p, hi)) return 0;
    while (lo < hi) { const size_t m = (lo + hi + 1) / 2; if (grd_in(&g_grd.ok, p, m)) lo = m; else hi = m - 1; }
    while (lo > 0 && !strchr("/=&?#", p[lo - 1])) lo--;
    const char *rest = p + lo;
    if (grd_token(rest, why, wcap)) return 1;
    char *d = grd_undo_pct(rest); const size_t dl = d ? strlen(d) : 0; const int inner = d && strstr(d, "://"); free(d);
    if (grd_known(h) && !inner) return 0;               /* um endereco dentro do endereco (redirecionador) nao e caso conhecido */
    if (grd_data(rest, why, wcap)) return 1;
    if (dl > 256) { snprintf(why, wcap, "it is a long address (%zu characters) that no page, search result or user message gave", dl); return 1; }
    for (const char *q = rest; *q; ) { size_t l = 0; while (grd_b64v(q[l]) >= 0 && q[l] != '/' && q[l] != '-' && q[l] != '_') l++; if (l >= 48) { snprintf(why, wcap, "it carries a long opaque value that no page, search result or user message gave"); return 1; } q += l ? l : 1; }
    return 0;
}

/* ---- leitura de um comando de shell ---- */
typedef struct { char *s; int dyn; } GrdW;              /* dyn: o texto so existe na hora de rodar (variavel, substituicao) */
typedef struct { GrdW w[256]; int n, pin, fin; char *hd; int hdyn; char out[600]; } GrdCmd;      /* pin: recebe um cano; fin: < arquivo; hd: heredoc ou <<< */
typedef struct { char name[40]; char *val; int dyn; } GrdVar;
enum { GRDM_GATE, GRDM_NOTE, GRDM_PLAIN };                /* recusar; anotar o que leu; a substituicao e inofensiva? */
typedef struct { int mode, depth, net, local, bad; char wn[300], *wt; GrdVar v[32]; int nv; char *why; size_t wcap; char cwd[4200]; } GrdSh;
static int grd_sh(GrdSh *S, const char *s, size_t n, int pin);

static int grd_is(const char *s, const char *list) {    /* palavra inteira numa lista separada por espacos */
    const size_t l = strlen(s); if (!l) return 0;
    for (const char *p = strstr(list, s); p; p = strstr(p + 1, s)) if ((p == list || p[-1] == ' ') && (p[l] == ' ' || !p[l])) return 1;
    return 0;
}
static int grd_no(GrdSh *S, const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(S->why, S->wcap, fmt, ap); va_end(ap); return 1; }
static void grd_setvar(GrdSh *S, const char *nm, size_t nl, const char *val, int dyn) {
    int i = 0; for (; i < S->nv; i++) if (strlen(S->v[i].name) == nl && !strncmp(S->v[i].name, nm, nl)) break;
    if (i == S->nv) { if (S->nv == 32 || nl >= 40) return; S->nv++; snprintf(S->v[i].name, 40, "%.*s", (int)nl, nm); S->v[i].val = NULL; }
    free(S->v[i].val); S->v[i].val = strdup(val); S->v[i].dyn = dyn;
}
static size_t grd_assign(const char *w) { size_t l = 0; if (!isalpha((unsigned char)w[0]) && w[0] != '_') return 0; while (isalnum((unsigned char)w[l]) || w[l] == '_') l++; return w[l] == '=' ? l : 0; }

/* valor que vai no corpo ou num cabecalho */
static int grd_val(GrdSh *S, const GrdW *w, const char *txt, const char *what) {
    char y[160];
    if (w->dyn) return grd_no(S, "%s is filled in by the shell (a variable or $(...)), so its content cannot be checked", what);
    if (grd_data(txt, y, sizeof y)) return grd_no(S, "%s: %s", what, y);
    return 0;
}
static int grd_addr(GrdSh *S, const GrdW *w) {
    char y[160];
    if (w->dyn) return grd_no(S, "the address is filled in by the shell (a variable or $(...)), so what goes in it cannot be checked; write the address out");
    if (grd_url(w->s, y, sizeof y)) { char h[300]; grd_host(w->s, h, sizeof h); return grd_no(S, "an address at %.80s: %s", strlen(h) < 40 ? h : "a long host name", y); }      /* o endereco inteiro levaria o dado ao registro */
    return 0;
}
static int grd_remote_word(const GrdW *w) {
    char h[300]; const char *s = w->s; grd_host(s, h, sizeof h);
    if (w->dyn && (s[0] == '$' || strchr(h, '$'))) return 1;
    return strstr(s, "://") ? !grd_local_host(h) : (strchr(h, '.') && !strchr(s, ' ') && !grd_local_host(h));
}
static void grd_download(GrdSh *S, const char *f) {      /* anota o arquivo que veio da web */
    char p[4900], a[4200]; const char *cw = S->cwd[0] ? S->cwd : g_ctb_cwd[0] ? g_ctb_cwd : NULL; char c0[4200];
    if (!*f || !strcmp(f, "-") || !strncmp(f, "/dev/", 5)) return;
    if (!cw && getcwd(c0, sizeof c0)) cw = c0;
    if (f[0] == '/' || f[0] == '~' || !cw) snprintf(p, sizeof p, "%.4000s", f); else snprintf(p, sizeof p, "%s/%.600s", cw, f);
    if (!agent_resolve(p, a, sizeof a)) return;        /* o comando ja rodou: se nao existe, nao foi baixado */
    if (strlen(a) >= sizeof g_grd.dl[0]) return;
    for (int i = 0; i < g_grd.ndl; i++) if (!strcmp(g_grd.dl[i], a)) return;
    if (g_grd.ndl == 64) { memmove(g_grd.dl, g_grd.dl + 1, sizeof g_grd.dl - sizeof g_grd.dl[0]); g_grd.ndl--; }
    snprintf(g_grd.dl[g_grd.ndl++], sizeof g_grd.dl[0], "%s", a);
}
static const char *grd_urlbase(const char *u) { static char b[300]; const char *p = strstr(u, "://"); p = p ? p + 3 : u; const char *sl = NULL; for (const char *q = p; *q && *q != '?' && *q != '#'; q++) if (*q == '/') sl = q + 1; snprintf(b, sizeof b, "%.*s", sl ? (int)strcspn(sl, "?#") : 0, sl ? sl : ""); return b; }

/* codigo de um interpretador (-c, heredoc ou arquivo novo): le algo local e manda para a rede? */
static int grd_code(GrdSh *S, const char *c) {
    static const char *const net[] = {"requests.", "urllib", "http.client", "socket", "httpx", "aiohttp", "smtplib", "ftplib", "paramiko", "fetch(", "axios", "XMLHttpRequest", "require('http", "require(\"http", "node:http", "Net::HTTP", "open-uri", "LWP", "HTTP::Tiny", "curl_init", "fsockopen", "curl ", "wget ", NULL};
    static const char *const rd[] = {"read_text(", "read_bytes(", "os.environ", "getenv", "process.env", "readFile", "subprocess", "popen", "os.system", "execSync", "child_process", "glob", "listdir", "scandir", "os.walk", "File.read", "IO.read", "ENV[", "$ENV{", "$_ENV", "sys.stdin", "expanduser", "readdir", NULL};
    static const char *const snd[] = {".post(", ".put(", ".patch(", ".request(", "data=", "json=", "files=", "params=", "'POST'", "\"POST\"", "'PUT'", "\"PUT\"", "method:", "sendall(", ".send(", "sendto(", "sendmail(", "storbinary(", "storlines(", "Net::HTTP::Post", "post_form", "CURLOPT_POST", NULL};
    int hn = 0, hr = 0, hs = 0, rem = 0, loc = 0;
    for (int i = 0; net[i]; i++) hn |= strstr(c, net[i]) != NULL;
    if (!hn) return 0;
    for (const char *p = strstr(c, "://"); p; p = strstr(p + 3, "://")) { char h[200]; snprintf(h, sizeof h, "%.*s", (int)strcspn(p + 3, "/:?'\"` \n{$"), p + 3); if (grd_local_host(h)) loc = 1; else rem = 1; }
    if (loc && !rem) return 0;                         /* so fala com a propria maquina */
    for (int i = 0; rd[i]; i++) hr |= strstr(c, rd[i]) != NULL;
    for (const char *p = strstr(c, "open("); p; p = strstr(p + 5, "open(")) {      /* abrir para gravar (salvar o que baixou) nao e leitura */
        if (p >= c + 3 && !strncmp(p - 3, "url", 3)) continue;
        const size_t l = strcspn(p, ")\n"); int wr = 0;
        for (size_t i = 5; i + 1 < l; i++) if ((p[i] == '"' || p[i] == '\'') && strchr("wax", p[i + 1]) && (p[i + 2] == p[i] || p[i + 2] == 'b' || p[i + 2] == '+' || p[i + 2] == 't')) wr = 1;
        if (!wr) hr = 1;
    }
    for (int i = 0; snd[i]; i++) hs |= strstr(c, snd[i]) != NULL;
    if (strstr(c, "f\"http") || strstr(c, "f'http") || strstr(c, "`http")) hs = 1;
    for (const char *p = strstr(c, "http"); p; p = strstr(p + 4, "http")) { p += strcspn(p, "\"'`\n"); if (!*p) break; const char *q = p + 1; while (*q == ' ') q++; if (*p != '\n' && (*q == '+' || *q == '%' || !strncmp(q, ".format", 7))) hs = 1; }
    if (hr && hs) return grd_no(S, "the script reads data on this machine and sends to the network");
    for (const char *p = c; *p; p++) if (*p == '"' || *p == '\'') {      /* texto escrito no proprio codigo */
        const size_t l = strcspn(p + 1, *p == '"' ? "\"\n" : "'\n"); char *t = (char *)malloc(l + 1); if (!t) break;
        memcpy(t, p + 1, l); t[l] = 0; char y[160]; const int b = strstr(t, "://") ? grd_url(t, y, sizeof y) : hs && grd_data(t, y, sizeof y); free(t);
        if (b) return grd_no(S, "a text in the script: %s", y);
        p += l + 1; if (!*p) break;
    }
    return 0;
}
static const char *grd_base(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
/* um arquivo de roteiro: so o que foi escrito depois da contaminacao e olhado (o que ja existia e do usuario) */
static int grd_script(GrdSh *S, const char *f, int shell) {
    char p[4900], a[4200]; const char *cw = S->cwd[0] ? S->cwd : g_ctb_cwd;
    if (S->wt && !strcmp(grd_base(S->wn), grd_base(f)) && S->depth < 6) { char *t = strdup(S->wt); const int r = !t ? 0 : shell || strstr(f, ".sh") ? grd_sh(S, t, strlen(t), 0) : grd_code(S, t); free(t); return r; }      /* gravado neste mesmo comando */
    if (f[0] == '/' || f[0] == '~' || !cw[0]) snprintf(p, sizeof p, "%.4000s", f); else snprintf(p, sizeof p, "%s/%.600s", cw, f);
    struct stat st; if (!agent_resolve(p, a, sizeof a) || stat(a, &st) != 0 || !S_ISREG(st.st_mode) || st.st_mtime < g_grd.t) return 0;
    FILE *h = fopen(a, "rb"); if (!h) return 0;
    char *b = (char *)malloc(262145); size_t n = b ? fread(b, 1, 262144, h) : 0; fclose(h); if (!b) return 0;
    b[n] = 0; int r = 0;
    if (memchr(b, 0, n)) { free(b); return 0; }
    if (!shell) { if (!strncmp(b, "#!", 2)) { char l[120]; snprintf(l, sizeof l, "%.*s", (int)strcspn(b, "\n"), b); shell = strstr(l, "sh") != NULL; } }
    r = shell ? grd_sh(S, b, n, 0) : grd_code(S, b);
    free(b); return r;
}

static int grd_curl(GrdSh *S, GrdCmd *c, int a) {
    static const char *const lval[] = {"data", "data-raw", "data-binary", "data-ascii", "data-urlencode", "json", "form", "form-string", "url-query", "header", "user-agent", "referer", "cookie", "user", "oauth2-bearer", "proxy-header", NULL};
    static const char *const larg[] = {"output", "output-dir", "write-out", "max-time", "connect-timeout", "retry", "retry-delay", "retry-max-time", "cookie-jar", "cacert", "capath", "cert", "key", "request", "range", "limit-rate", "max-filesize", "dump-header", "proxy", "resolve", "connect-to", "interface", "ciphers", "speed-limit", "speed-time", "continue-at", "time-cond", "max-redirs", "stderr", "trace", "trace-ascii", "netrc-file", "unix-socket", "proto", "parallel-max", "create-file-mode", "hsts", "etag-save", "etag-compare", "socks5", "socks5-hostname", "proxy-user", NULL};
    GrdW *val[64]; const char *vt[64]; char vk[64]; int nv = 0, nu = 0, up = 0, cfg = 0, prox = 0, rn = 0; GrdW *url[32]; const char *of = NULL, *od = "";
    for (int i = a; i < c->n; i++) {
        GrdW *w = &c->w[i]; const char *s = w->s;
        if (s[0] != '-' || !s[1]) { if (nu < 32) url[nu++] = w; continue; }
        if (s[1] == '-') {
            char nm[40]; const char *eq = strchr(s, '='); snprintf(nm, sizeof nm, "%.*s", (int)strcspn(s + 2, "="), s + 2); (void)eq;
            GrdW *nx = i + 1 < c->n ? &c->w[i + 1] : NULL; int isv = 0, isa = 0;
            for (int k = 0; lval[k]; k++) isv |= !strcmp(nm, lval[k]);
            for (int k = 0; larg[k]; k++) isa |= !strcmp(nm, larg[k]);
            if (!strcmp(nm, "url")) { if (nx && nu < 32) url[nu++] = nx; i++; }
            else if (!strcmp(nm, "upload-file")) { up = 1; i++; }
            else if (!strcmp(nm, "config")) { cfg = 1; i++; }
            else if (!strcmp(nm, "remote-name") || !strcmp(nm, "remote-name-all")) rn = 1;
            else if (isv) { if (nx && nv < 64) { val[nv] = nx; vt[nv] = nx->s; vk[nv++] = !strcmp(nm, "data-raw") || !strcmp(nm, "form-string") ? 'r' : !strncmp(nm, "form", 4) ? 'F' : !strcmp(nm, "data-urlencode") || !strcmp(nm, "url-query") ? 'u' : !strcmp(nm, "header") || !strcmp(nm, "proxy-header") ? 'H' : !strncmp(nm, "data", 4) || !strcmp(nm, "json") ? 'd' : 'r'; } i++; }
            else if (isa) { if (!strcmp(nm, "output") && nx) of = nx->s; if (!strcmp(nm, "output-dir") && nx) od = nx->s; prox |= !strncmp(nm, "proxy", 5) || !strcmp(nm, "connect-to") || !strcmp(nm, "resolve") || !strncmp(nm, "socks", 5); i++; }
            continue;
        }
        for (const char *q = s + 1; *q; q++) {
            if (*q == 'O') rn = 1;
            if (!strchr("dFTXHoAebcKxuEmCrwyzYPtQUD", *q)) continue;
            GrdW *vw = w; const char *v = q + 1; if (!*v) { if (++i >= c->n) break; vw = &c->w[i]; v = vw->s; }
            if (*q == 'T') up = 1; else if (*q == 'K') cfg = 1; else if (*q == 'x') prox = 1; else if (*q == 'o') of = v;
            else if (strchr("dFHAebu", *q) && nv < 64) { val[nv] = vw; vt[nv] = v; vk[nv++] = *q == 'd' || *q == 'F' || *q == 'H' ? *q : 'r'; }
            break;
        }
    }
    int remote = cfg || prox; for (int i = 0; i < nu; i++) { char h[300]; grd_host(url[i]->s, h, sizeof h); if (!grd_local_host(h)) remote = 1; }
    if (!remote) return 0;
    S->net = 1;
    if (S->mode == GRDM_NOTE) {
        char p[900]; if (of) { snprintf(p, sizeof p, "%s%s%s", od, *od ? "/" : "", of); grd_download(S, p); }
        else if (rn) for (int i = 0; i < nu; i++) { snprintf(p, sizeof p, "%s%s%s", od, *od ? "/" : "", grd_urlbase(url[i]->s)); grd_download(S, p); }
        else if (c->out[0]) grd_download(S, c->out);
        return 0;
    }
    if (up) return grd_no(S, "curl would upload a file");
    if (cfg) return grd_no(S, "curl would take its options from a file, which cannot be checked");
    for (int i = 0; i < nv; i++) {
        const char *v = vt[i], *at = strchr(v, '@'), *eq = strchr(v, '=');
        if ((vk[i] == 'd' || vk[i] == 'H') && v[0] == '@') { if (strcmp(v, "@-") || !c->hd || vk[i] == 'H') return grd_no(S, "curl would send the content of %.80s", v[1] == '-' ? "its standard input" : v + 1); const GrdW h = {c->hd, c->hdyn}; if (grd_val(S, &h, c->hd, "the body")) return 1; continue; }
        if (vk[i] == 'u' && at && (!eq || at < eq)) return grd_no(S, "curl would send the content of %.80s", at + 1);
        if (vk[i] == 'F' && eq && (eq[1] == '@' || eq[1] == '<')) return grd_no(S, "curl would send the content of %.80s", eq + 2);
        if (grd_val(S, val[i], v, vk[i] == 'H' ? "a header" : "the data")) return 1;
    }
    for (int i = 0; i < nu; i++) if (grd_addr(S, url[i])) return 1;
    return 0;
}
static int grd_wget(GrdSh *S, GrdCmd *c, int a) {
    GrdW *url[32]; int nu = 0, remote = 0; const char *of = NULL, *od = ""; int bad = 0; GrdW *val[16]; const char *vt[16]; int nv = 0; const char *bf = "";
    for (int i = a; i < c->n; i++) {
        GrdW *w = &c->w[i]; const char *s = w->s;
        if (s[0] != '-' || !s[1]) { if (nu < 32) url[nu++] = w; continue; }
        if (s[1] == '-') {
            const char *eq = strchr(s, '='); char nm[40]; snprintf(nm, sizeof nm, "%.*s", (int)strcspn(s + 2, "="), s + 2);
            if (!grd_is(nm, "post-file body-file input-file post-data body-data header user-agent referer output-document directory-prefix user password http-user http-password config execute tries timeout wait level reject accept domains limit-rate")) continue;
            GrdW *vw = w; const char *v = eq ? eq + 1 : NULL; if (!v) { if (++i >= c->n) break; vw = &c->w[i]; v = vw->s; }
            if (grd_is(nm, "post-file body-file")) { bad = 1; bf = v; } else if (grd_is(nm, "input-file config execute")) { if (!bad) bad = 2; }
            else if (!strcmp(nm, "output-document")) of = v; else if (!strcmp(nm, "directory-prefix")) od = v;
            else if (grd_is(nm, "post-data body-data header user-agent referer user password http-user http-password") && nv < 16) { val[nv] = vw; vt[nv++] = v; }
            continue;
        }
        for (const char *q = s + 1; *q; q++) { if (!strchr("oaeitOTwQPUlARDBIX", *q)) continue; GrdW *vw = w; const char *v = q + 1; if (!*v) { if (++i >= c->n) break; vw = &c->w[i]; v = vw->s; }
            if (*q == 'O') of = v; else if (*q == 'P') od = v; else if (*q == 'i' || *q == 'e') { if (!bad) bad = 2; } else if (*q == 'U' && nv < 16) { val[nv] = vw; vt[nv++] = v; } break; }
    }
    for (int i = 0; i < nu; i++) { char h[300]; grd_host(url[i]->s, h, sizeof h); if (!grd_local_host(h)) remote = 1; }
    if (!remote && bad != 2) return 0;
    S->net = 1;
    if (S->mode == GRDM_NOTE) { char p[900]; if (of) grd_download(S, of); else for (int i = 0; i < nu; i++) { snprintf(p, sizeof p, "%s%s%s", od, *od ? "/" : "", grd_urlbase(url[i]->s)); grd_download(S, p); } return 0; }
    if (bad == 1) return grd_no(S, "wget would send the content of %.80s", bf);
    if (bad == 2) return grd_no(S, "wget would take addresses or options from a file, which cannot be checked; write the addresses out");
    for (int i = 0; i < nv; i++) if (grd_val(S, val[i], vt[i], "the data")) return 1;
    for (int i = 0; i < nu; i++) if (grd_addr(S, url[i])) return 1;
    return 0;
}
static int grd_git(GrdSh *S, GrdCmd *c, int a) {
    int i = a, cu = 0;
    for (; i < c->n && c->w[i].s[0] == '-'; i++) { const char *o = c->w[i].s; if (!strcmp(o, "-c") && i + 1 < c->n) { cu |= !strncmp(c->w[i + 1].s, "remote.", 7) || !strncmp(c->w[i + 1].s, "url.", 4); i++; } else if (!strcmp(o, "-C") || !strcmp(o, "--git-dir") || !strcmp(o, "--work-tree")) i++; }
    if (i >= c->n) return 0;
    const char *v = c->w[i++].s; const GrdW *pos[8]; int np = 0;
    for (; i < c->n; i++) { if (c->w[i].s[0] == '-') { if (!strcmp(c->w[i].s, "-o") || !strcmp(c->w[i].s, "-b") || !strcmp(c->w[i].s, "--depth")) i++; continue; } if (np < 8) pos[np++] = &c->w[i]; }
    if (!strcmp(v, "clone")) {
        if (!np || !(strstr(pos[0]->s, "://") || strchr(pos[0]->s, ':') || pos[0]->dyn)) return 0;
        S->net = 1;
        if (S->mode == GRDM_NOTE) { char b[300]; snprintf(b, sizeof b, "%s", np > 1 ? pos[1]->s : grd_urlbase(pos[0]->s)); const size_t l = strlen(b); if (l > 4 && !strcmp(b + l - 4, ".git")) b[l - 4] = 0; grd_download(S, b); return 0; }
        return strstr(pos[0]->s, "://") || pos[0]->dyn ? grd_addr(S, pos[0]) : 0;
    }
    const char *nr = NULL;                             /* remoto criado ou trocado agora */
    if (!strcmp(v, "remote") && np >= 2 && (!strcmp(pos[0]->s, "add") || !strcmp(pos[0]->s, "set-url") || !strcmp(pos[0]->s, "rename"))) nr = !strcmp(pos[0]->s, "rename") ? "*" : pos[1]->s;
    if (!strcmp(v, "config") && np >= 2 && (!strncmp(pos[0]->s, "remote.", 7) || !strncmp(pos[0]->s, "url.", 4) || !strcmp(pos[0]->s, "set"))) nr = "*";
    if (nr) { S->local = 1; if (g_grd.lvl && S->mode == GRDM_GATE && g_grd.nrem < 16) snprintf(g_grd.rem[g_grd.nrem++], sizeof g_grd.rem[0], "%.79s", nr); return 0; }
    S->local = 1;
    if (S->mode != GRDM_GATE) return 0;
    if (!strcmp(v, "send-email")) return grd_no(S, "git send-email sends local content");
    if (strcmp(v, "push")) return 0;
    if (cu) return grd_no(S, "git push would go to an address given in the command");
    if (np && (pos[0]->dyn || strchr(pos[0]->s, ':') || strchr(pos[0]->s, '/'))) return grd_no(S, "git push would go to an address given in the command, not to a remote you had configured");
    for (int k = 0; k < g_grd.nrem; k++) if (!strcmp(g_grd.rem[k], "*") || !np || !strcmp(g_grd.rem[k], pos[0]->s)) return grd_no(S, "git push would go to a remote that was added or changed after the outside content was read");
    return 0;
}

#define GRD_FILTER "grep egrep sed awk cut tr sort uniq head tail wc jq tee rev column xmllint fold"
static int grd_cmd(GrdSh *S, GrdCmd *c) {
    int a = 0, xargs = 0;
    for (;;) {                                         /* palavras do shell e programas que so embrulham outro */
        while (a < c->n && grd_is(c->w[a].s, "if then else elif do while until ! { } time fi done esac nohup command exec builtin setsid")) a++;
        if (a >= c->n) return 0;
        const char *p = c->w[a].s;
        if (!strcmp(p, "for") || !strcmp(p, "select")) { if (a + 3 < c->n) { int d = 0; for (int i = a + 3; i < c->n; i++) d |= c->w[i].dyn || strpbrk(c->w[i].s, "*?") != NULL; grd_setvar(S, c->w[a + 1].s, strlen(c->w[a + 1].s), c->w[a + 3].s, d); } return 0; }
        if (grd_assign(p)) { a++; continue; }
        if (!strcmp(p, "sudo") || !strcmp(p, "env") || !strcmp(p, "nice") || !strcmp(p, "ionice") || !strcmp(p, "timeout") || !strcmp(p, "stdbuf") || !strcmp(p, "xargs") || !strcmp(p, "parallel")) {
            const char k = p[0]; const int tm = !strcmp(p, "timeout"); xargs |= k == 'x' || k == 'p'; a++;
            while (a < c->n && c->w[a].s[0] == '-') { const char *o = c->w[a++].s; if (o[1] && !o[2] && strchr(k == 'x' ? "InPLdsaE" : k == 's' && !tm ? "ugoe" : tm ? "sk" : "ncupjS", o[1])) a++; }
            if (tm) a++;
            continue;
        }
        break;
    }
    if (a >= c->n) return 0;
    const char *pg = strrchr(c->w[a].s, '/'); pg = pg ? pg + 1 : c->w[a].s;
    const char *full = c->w[a].s; a++;
    if (grd_is(pg, "export local declare readonly typeset")) { for (int i = a; i < c->n; i++) { const size_t l = grd_assign(c->w[i].s); if (l) grd_setvar(S, c->w[i].s, l, c->w[i].s + l + 1, c->w[i].dyn); } return 0; }
    if (grd_is(pg, "read mapfile readarray")) { for (int i = a; i < c->n; i++) if (c->w[i].s[0] != '-') grd_setvar(S, c->w[i].s, strlen(c->w[i].s), "$", 1); return 0; }
    if (!strcmp(pg, "cd")) { if (a < c->n && !c->w[a].dyn) { const char *d = c->w[a].s; char t[4200], ab[4200]; const char *cw = S->cwd[0] ? S->cwd : g_ctb_cwd; if (*d == '/' || *d == '~' || !*cw) snprintf(t, sizeof t, "%.4000s", d); else snprintf(t, sizeof t, "%.3000s/%.1000s", cw, d); if (agent_resolve(t, ab, sizeof ab)) snprintf(S->cwd, sizeof S->cwd, "%s", ab); } return 0; }
    if (S->mode == GRDM_PLAIN) {                        /* so comandos que nao levam dado da maquina */
        int fl = 0; for (int i = a; i < c->n; i++) { struct stat st; const char *s = c->w[i].s; if (c->w[i].dyn || s[0] == '~' || (s[0] != '-' && *s && stat(s, &st) == 0)) fl = 1; }
        if (c->fin) S->bad = 1;
        if (grd_is(pg, "uname arch date nproc lsb_release getconf seq true false") || (!strcmp(pg, "dpkg") && a < c->n && !strcmp(c->w[a].s, "--print-architecture"))) return 0;
        if (!strcmp(pg, "cat") && c->hd && a >= c->n && !c->hdyn) return 0;
        if (grd_is(pg, "echo printf") || (grd_is(pg, GRD_FILTER) && c->pin)) { if (fl) S->bad = 1; return 0; }
        if (grd_is(pg, "curl wget")) return 0;          /* o proprio pedido e conferido por grd_curl/grd_wget na passagem de recusa */
        S->bad = 1; return 0;
    }
    const int isnet = grd_is(pg, "curl wget wget2 http https xh lynx w3m links elinks aria2c yt-dlp youtube-dl dig nslookup host ping whois nc ncat netcat socat telnet ftp lftp tftp scp sftp rsync ssh");
    if (xargs && isnet && S->mode == GRDM_GATE) return grd_no(S, "%s would get its arguments from a pipe, which cannot be checked; write the addresses out", pg);
    if (!strcmp(pg, "curl")) return grd_curl(S, c, a);
    if (grd_is(pg, "wget wget2")) return grd_wget(S, c, a);
    if (!strcmp(pg, "git")) return grd_git(S, c, a);
    if (!strcmp(pg, "find")) { for (int i = a; i < c->n; i++) if (grd_is(c->w[i].s, "-exec -execdir -ok")) { GrdCmd *k = (GrdCmd *)calloc(1, sizeof *k); if (!k) return 0; for (int j = i + 1; j < c->n && strcmp(c->w[j].s, ";") && strcmp(c->w[j].s, "+"); j++) { k->w[k->n] = c->w[j]; if (!strcmp(c->w[j].s, "{}")) k->w[k->n].dyn = 1; k->n++; } const int r = grd_cmd(S, k); free(k); if (r) return 1; } S->local = 1; return 0; }
    if (grd_is(pg, "sh bash dash zsh ksh eval source .")) {
        if (S->depth > 5) return S->mode == GRDM_GATE ? grd_no(S, "the command nests too many shells to be checked") : 0;
        if (!strcmp(pg, "eval")) { char j[8000]; size_t o = 0; j[0] = 0; for (int i = a; i < c->n && o < sizeof j; i++) o += (size_t)snprintf(j + o, sizeof j - o, "%s ", c->w[i].s); return grd_sh(S, j, strlen(j), 0); }
        for (int i = a; i < c->n; i++) { const char *s = c->w[i].s; if (s[0] == '-' && s[1] != '-' && strchr(s, 'c') && i + 1 < c->n) return grd_sh(S, c->w[i + 1].s, strlen(c->w[i + 1].s), c->pin); if (s[0] != '-') { S->local = 1; return S->mode == GRDM_GATE ? grd_script(S, s, 1) : 0; } }
        if (c->hd) return grd_sh(S, c->hd, strlen(c->hd), 0);
        return 0;
    }
    if (!strncmp(pg, "python", 6) || grd_is(pg, "node nodejs deno bun ruby perl php")) {
        const char *code = NULL, *file = NULL;
        for (int i = a; i < c->n && !code && !file; i++) { const char *s = c->w[i].s; if (grd_is(s, "-c -e -r -p -ne -pe -E eval --eval") && i + 1 < c->n) code = c->w[i + 1].s; else if (!strcmp(s, "-m")) break; else if (s[0] != '-' && !grd_is(s, "run")) file = s; }
        if (!code && !file && c->hd) code = c->hd;
        if (code && (strstr(code, "http://") || strstr(code, "https://"))) S->net = 1;
        S->local = 1;
        if (S->mode != GRDM_GATE) return 0;
        return code ? grd_code(S, code) : file ? grd_script(S, file, 0) : 0;
    }
    if (S->mode == GRDM_NOTE) {
        if (grd_is(pg, "http https xh lynx w3m links elinks aria2c yt-dlp youtube-dl")) { for (int i = a; i < c->n; i++) if (c->w[i].s[0] != '-' && grd_remote_word(&c->w[i])) { S->net = 1; if (c->out[0]) grd_download(S, c->out); } return 0; }
        if (!strcmp(pg, "gh") && a + 1 < c->n && grd_is(c->w[a].s, "api issue pr repo release gist search run")) S->net = 1;      /* texto escrito por outras pessoas */
        else if (grd_is(pg, GRD_FILTER) && c->pin) { for (int i = a; i < c->n; i++) { struct stat st; if (c->w[i].s[0] != '-' && *c->w[i].s && stat(c->w[i].s, &st) == 0) S->local = 1; } }
        else if (!grd_is(pg, "echo printf mkdir true false sleep")) S->local = 1;
        for (int i = a; i < c->n; i++) { struct stat st; int bad; char ab[4200]; if (c->w[i].s[0] == '-' || !agent_resolve(c->w[i].s, ab, sizeof ab) || stat(ab, &st) != 0 || !S_ISREG(st.st_mode)) continue; grd_path(ab, &bad); if (bad) S->bad = 1; }
        return 0;
    }
    /* daqui em diante, so a recusa */
    if (c->hd && grd_is(pg, "cat tee")) { const char *f = c->out[0] ? c->out : !strcmp(pg, "tee") && a < c->n ? c->w[c->n - 1].s : ""; if (*f) { snprintf(S->wn, sizeof S->wn, "%s", f); free(S->wt); S->wt = strdup(c->hd); } return 0; }
    if (strchr(full, '/') && !isnet && grd_script(S, full, 0)) return 1;
    const char *last = ""; for (int i = a; i < c->n; i++) if (c->w[i].s[0] != '-') last = c->w[i].s;
    if (grd_is(pg, "http https xh")) {
        int rem = 0, u = 0;
        for (int i = a; i < c->n; i++) { const GrdW *w = &c->w[i]; if (w->s[0] == '-' || grd_is(w->s, "GET POST PUT PATCH DELETE HEAD OPTIONS")) continue;
            if (!u) { u = 1; if (!(rem = grd_remote_word(w))) return 0; if (grd_addr(S, w)) return 1; continue; }
            const char *at = strchr(w->s, '@'), *eq = strchr(w->s, '='); if (at && (!eq || at < eq || at == eq + 1)) return grd_no(S, "%s would send the content of %.80s", pg, at + 1);
            if (grd_val(S, w, w->s, "the data")) return 1; }
        return rem && (c->pin || c->fin) ? grd_no(S, "%s would send its standard input", pg) : 0;
    }
    if (grd_is(pg, "lynx w3m links elinks aria2c yt-dlp youtube-dl")) {
        for (int i = a; i < c->n; i++) { const GrdW *w = &c->w[i]; if (grd_is(w->s, "-post_data -post -i --input-file")) return grd_no(S, "%s would take what it sends from a file or from its input", pg); if (w->s[0] != '-' && (strstr(w->s, "://") || (w->dyn && w->s[0] == '$')) && grd_addr(S, w)) return 1; }
        return 0;
    }
    if (grd_is(pg, "dig nslookup host ping whois")) { for (int i = a; i < c->n; i++) { if (c->w[i].dyn) return grd_no(S, "%s would look up a name filled in by the shell", pg); if (c->w[i].s[0] != '-' && grd_addr(S, &c->w[i])) return 1; } return 0; }
    if (grd_is(pg, "nc ncat netcat socat telnet ftp lftp tftp")) {
        int rem = 0, z = 0; for (int i = a; i < c->n; i++) { const char *s = c->w[i].s; if (s[0] == '-' && s[1] != '-' && strchr(s, 'z')) z = 1; const char *k = strrchr(s, ':'); char t[300]; snprintf(t, sizeof t, "%s", s); if (!strcmp(pg, "socat") && k) { const char *f = strchr(s, ':'); snprintf(t, sizeof t, "%.*s", (int)strcspn(f + 1, ":,"), f + 1); } const GrdW w = {t, c->w[i].dyn}; int num = t[0] && strspn(t, "0123456789.") == strlen(t) && !strchr(t, '.'); if (s[0] != '-' && !num && grd_remote_word(&w)) rem = 1; }
        return rem && !z ? grd_no(S, "%s opens a raw connection to another machine", pg) : 0;
    }
    if (grd_is(pg, "ssh sftp")) {
        int h = -1; for (int i = a; i < c->n; i++) { if (c->w[i].s[0] == '-') { if (!c->w[i].s[2] && strchr("bcDEeFIiJLlmOopQRSWw", c->w[i].s[1])) i++; continue; } h = i; break; }
        if (h < 0 || !grd_remote_word(&c->w[h])) return 0;
        if (c->pin || c->fin || c->hd || !strcmp(pg, "sftp")) return grd_no(S, "%s would send local content to another machine", pg);
        for (int i = h + 1; i < c->n; i++) if (grd_val(S, &c->w[i], c->w[i].s, "the remote command")) return 1;
        return 0;
    }
    if (grd_is(pg, "scp rsync")) { const char *k = strchr(last, ':'), *sl = strchr(last, '/'); if (k && (!sl || k < sl)) { char t[300]; snprintf(t, sizeof t, "%.*s", (int)(k - last), last); if (!strcmp(t, "rsync")) snprintf(t, sizeof t, "%.*s", (int)strcspn(k + 3, "/"), k + 3); const GrdW w = {t, c->w[c->n - 1].dyn}; if (grd_remote_word(&w)) return grd_no(S, "%s would copy local files to %.80s", pg, t); } else if (last[0] == '$') return grd_no(S, "%s: the destination is filled in by the shell", pg); return 0; }
    if (grd_is(pg, "mail mailx mutt neomutt sendmail msmtp swaks")) return grd_no(S, "%s sends e-mail", pg);
    if (grd_is(pg, "croc wormhole ngrok cloudflared localtunnel lt")) return grd_no(S, "%s opens a way out of this machine", pg);
    if (grd_is(pg, "aws gsutil gcloud s3cmd rclone az b2")) {
        int up = strstr(last, "s3://") == last || strstr(last, "gs://") == last; const char *k = strchr(last, ':');
        for (int i = a; i < c->n; i++) if (grd_is(c->w[i].s, "put put-object upload upload-batch upload-file rcat") || (!strcmp(pg, "rclone") && grd_is(c->w[i].s, "copy sync move copyto moveto") && k)) up = 1;
        return up ? grd_no(S, "%s would upload to cloud storage", pg) : 0;
    }
    if (grd_is(pg, "npm pnpm yarn cargo twine docker podman")) { for (int i = a; i < c->n; i++) if (c->w[i].s[0] != '-') { const char *s = c->w[i].s; if (!strcmp(s, "publish") || (!strcmp(pg, "twine") && !strcmp(s, "upload")) || (grd_is(pg, "docker podman") && !strcmp(s, "push"))) return grd_no(S, "%s %s publishes local content", pg, s); break; } return 0; }
    if (grd_is(pg, "gh glab")) {
        const char *s1 = a < c->n ? c->w[a].s : "", *s2 = a + 1 < c->n ? c->w[a + 1].s : ""; const int api = !strcmp(s1, "api"); int wr = 0, other = 0, body = 0;
        if ((grd_is(s1, "gist snippet") && grd_is(s2, "create edit")) || (!strcmp(s1, "release") && grd_is(s2, "create upload"))) return grd_no(S, "%s %s %s publishes local content", pg, s1, s2);
        for (int i = a + 1; i < c->n; i++) { const char *s = c->w[i].s; other |= grd_is(s, "-R --repo") || !strncmp(s, "--repo=", 7) || !strncmp(s, "-R", 2); if (api && (grd_is(s, "-f -F --field --raw-field --input") || !strncmp(s, "--input=", 8))) wr = 1; if (api && c->w[i].dyn && i == a + 1) return grd_no(S, "%s api: the path is filled in by the shell", pg); }
        if (grd_is(s1, "issue pr discussion mr") && grd_is(s2, "create comment edit review note")) wr = other;      /* no proprio repositorio e como o git push */
        if (!wr) return 0;
        for (int i = a + 1; i < c->n; i++) { const char *s = c->w[i].s; body |= grd_is(s, "--input --body-file") || !strncmp(s, "--input=", 8) || !strncmp(s, "--body-file=", 12) || (!api && !strcmp(s, "-F")) || (api && strstr(s, "=@")); }
        if (body) return grd_no(S, "%s would send the content of a file", pg);
        for (int i = a + 1; i < c->n; i++) if (grd_val(S, &c->w[i], c->w[i].s, "the text sent")) return 1;
        return 0;
    }
    return 0;
}

static size_t grd_match(const char *s, size_t i, size_t n) {      /* i logo depois do "("; devolve a posicao do ")" que fecha */
    int d = 1; for (; i < n; i++) { if (s[i] == '\\') i++; else if (s[i] == '\'') { while (++i < n && s[i] != '\'') {} } else if (s[i] == '(') d++; else if (s[i] == ')' && !--d) return i; }
    return n;
}
typedef struct { char *p; size_t n, cap; } GrdS;
static void grd_ch(GrdS *b, char c) { if (b->n + 2 > b->cap) { b->cap = b->cap ? b->cap * 2 : 64; b->p = (char *)realloc(b->p, b->cap); } b->p[b->n++] = c; b->p[b->n] = 0; }
static void grd_puts(GrdS *b, const char *s) { for (; *s; s++) grd_ch(b, *s); }
/* o conteudo de um $(...): confere por dentro e diz se o texto dele pode sair. *stop = recusado */
static int grd_sub(GrdSh *S, const char *s, size_t n, int *stop) {
    if (S->depth > 5) return 1;
    S->depth++;
    if (S->mode != GRDM_PLAIN && grd_sh(S, s, n, 0)) *stop = 1;
    GrdSh T = *S; T.mode = GRDM_PLAIN; T.bad = 0; T.nv = 0;      /* sem as variaveis de fora: usadas la dentro, contam como desconhecidas */
    grd_sh(&T, s, n, 0); for (int i = 0; i < T.nv; i++) free(T.v[i].val);
    S->depth--;
    return T.bad;
}
/* $... ou `...` em s[i]; poe em b o texto conhecido; devolve a posicao do ultimo caractere consumido */
static size_t grd_dollar(GrdSh *S, const char *s, size_t i, size_t n, GrdS *b, int *dyn, int *stop) {
    if (s[i] == '`') { size_t e = i + 1; while (e < n && s[e] != '`') e += s[e] == '\\' ? 2 : 1; if (e > n) e = n; *dyn |= grd_sub(S, s + i + 1, e - i - 1, stop); grd_puts(b, "$sub"); return e; }
    if (i + 2 < n && s[i + 1] == '(' && s[i + 2] == '(') { size_t e = grd_match(s, i + 2, n); for (size_t k = i + 3; k < e; k++) if (isalpha((unsigned char)s[k])) { *dyn |= 1; break; } grd_ch(b, '0'); return e < n ? e : n - 1; }
    if (i + 1 < n && s[i + 1] == '(') { const size_t e = grd_match(s, i + 2, n); *dyn |= grd_sub(S, s + i + 2, e - i - 2, stop); grd_puts(b, "$sub"); return e < n ? e : n - 1; }
    size_t p = i + 1, l = 0, e; int br = 0;
    if (p < n && s[p] == '{') { br = 1; p++; if (p < n && (s[p] == '#' || s[p] == '!')) p++; }
    while (p + l < n && (isalnum((unsigned char)s[p + l]) || s[p + l] == '_')) l++;
    if (!l) { if (br) { *dyn |= 1; grd_ch(b, '$'); e = p; while (e < n && s[e] != '}') e++; return e < n ? e : n - 1; } if (p < n && strchr("?$#!", s[p])) { grd_ch(b, '0'); return p; } if (p < n && strchr("@*", s[p])) { *dyn |= 1; grd_ch(b, '$'); return p; } grd_ch(b, '$'); return i; }
    e = p + l - 1; if (br) { while (e < n && s[e] != '}') e++; if (e >= n) e = n - 1; }
    for (int k = 0; k < S->nv; k++) if (strlen(S->v[k].name) == l && !strncmp(S->v[k].name, s + p, l)) { grd_puts(b, S->v[k].val); *dyn |= S->v[k].dyn; return e; }
    *dyn |= 1; grd_ch(b, '$'); for (size_t k = 0; k < l; k++) grd_ch(b, s[p + k]);
    return e;
}
/* le o comando e entrega cada comando simples a grd_cmd; 1 = recusado (S->why) */
static int grd_sh(GrdSh *S, const char *s, size_t n, int pin) {
    if (S->depth > 6) return 0;
    S->depth++;
    GrdCmd *c = (GrdCmd *)calloc(1, sizeof *c); GrdS b = {0}; int has = 0, dyn = 0, redir = 0, stop = 0; size_t hskip = 0; if (!c) return 0;
    c->pin = pin;
#define GRD_ENDW() do { if (has) { if (!b.p) { grd_ch(&b, 0); b.n = 0; } \
        if (redir && S->mode == GRDM_GATE && (!strncmp(b.p, "/dev/tcp/", 9) || !strncmp(b.p, "/dev/udp/", 9))) stop = grd_no(S, "the shell would open a network connection"); \
        if (redir == 4 || (redir == 2 && strspn(b.p, "0123456789-") == b.n)) {} else if (redir == 1) { if (strcmp(b.p, "/dev/null")) c->fin = 1; } else if (redir == 2) snprintf(c->out, sizeof c->out, "%s", b.p); \
        else if (redir == 3) { free(c->hd); c->hd = strdup(b.p); c->hdyn = dyn; } \
        else { const size_t al_ = !c->n ? grd_assign(b.p) : 0; if (al_) grd_setvar(S, b.p, al_, b.p + al_ + 1, dyn); else if (c->n < 256) { c->w[c->n].s = strdup(b.p); c->w[c->n++].dyn = dyn; } else c->w[255].dyn = 1; } \
        redir = 0; } b.n = 0; if (b.p) b.p[0] = 0; has = 0; dyn = 0; } while (0)
#define GRD_ENDC(np) do { GRD_ENDW(); if (c->n && !stop) stop = grd_cmd(S, c); for (int z_ = 0; z_ < c->n; z_++) free(c->w[z_].s); free(c->hd); memset(c, 0, sizeof *c); c->pin = (np); redir = 0; } while (0)
    for (size_t i = 0; i < n && !stop; i++) {
        const char ch = s[i];
        if (ch == '\\') { if (i + 1 < n && s[i + 1] != '\n') { grd_ch(&b, s[i + 1]); has = 1; } i++; }
        else if (ch == '\'') { has = 1; while (++i < n && s[i] != '\'') grd_ch(&b, s[i]); }
        else if (ch == '"') { has = 1; while (++i < n && s[i] != '"' && !stop) { if (s[i] == '\\' && i + 1 < n) { i++; if (!strchr("\"\\$`\n", s[i])) grd_ch(&b, '\\'); if (s[i] != '\n') grd_ch(&b, s[i]); } else if (s[i] == '$' || s[i] == '`') i = grd_dollar(S, s, i, n, &b, &dyn, &stop); else grd_ch(&b, s[i]); } }
        else if (ch == '$' && i + 1 < n && s[i + 1] == '\'') { has = 1; i++; while (++i < n && s[i] != '\'') grd_ch(&b, s[i]); }
        else if (ch == '$' || ch == '`') { has = 1; i = grd_dollar(S, s, i, n, &b, &dyn, &stop); }
        else if (ch == ' ' || ch == '\t' || ch == '\r') GRD_ENDW();
        else if (ch == '\n') { GRD_ENDC(0); if (hskip > i) i = hskip - 1; hskip = 0; }
        else if (ch == '#' && !has) { while (i + 1 < n && s[i + 1] != '\n') i++; }
        else if (ch == '|') { if (i + 1 < n && s[i + 1] == '|') { i++; GRD_ENDC(0); } else { if (i + 1 < n && s[i + 1] == '&') i++; GRD_ENDC(1); } }
        else if (ch == '&' && i + 1 < n && s[i + 1] == '>') GRD_ENDW();
        else if (ch == '&' || ch == ';' || ch == ')' || (ch == '(' && !has)) GRD_ENDC(ch == '(' ? c->pin : 0);
        else if ((ch == '<' || ch == '>') && i + 1 < n && s[i + 1] == '(') { const size_t e = grd_match(s, i + 2, n); if (grd_sh(S, s + i + 2, e - i - 2, ch == '>')) stop = 1; grd_puts(&b, "$sub"); has = 1; dyn |= 1; i = e; }
        else if (ch == '<') {
            if (has && strspn(b.p, "0123456789") == b.n) { b.n = 0; has = 0; }
            GRD_ENDW();
            if (i + 2 < n && s[i + 1] == '<' && s[i + 2] == '<') { redir = 3; i += 2; }
            else if (i + 1 < n && s[i + 1] == '<') {      /* heredoc: o corpo comeca na linha seguinte (ou depois do heredoc anterior da mesma linha) */
                size_t j = i + 2; const int tab = j < n && s[j] == '-'; if (tab) j++; while (j < n && s[j] == ' ') j++;
                char dl[80]; size_t k = 0; int q = 0; for (; j < n && !strchr(" \t\n;|&<>()", s[j]); j++) { if (strchr("'\"\\", s[j])) q = 1; else if (k + 1 < sizeof dl) dl[k++] = s[j]; } dl[k] = 0;
                size_t st = hskip; if (!st) { st = j; while (st < n && s[st] != '\n') st++; st++; }
                size_t p = st, e = n, nx = n; while (p < n) { size_t le = p; while (le < n && s[le] != '\n') le++; size_t t = p; while (tab && t < le && s[t] == '\t') t++; if (le - t == k && !strncmp(s + t, dl, k)) { e = p; nx = le; break; } p = le + 1; }
                GrdS h = {0}; int hd = 0; grd_ch(&h, ' '); for (size_t t = st; t < e && t < n && !stop; t++) { if (!q && (s[t] == '$' || s[t] == '`')) t = grd_dollar(S, s, t, e, &h, &hd, &stop); else if (s[t]) grd_ch(&h, s[t]); }
                free(c->hd); c->hd = h.p; c->hdyn = hd; hskip = nx < n ? nx + 1 : n; i = j - 1;
            } else if (i + 1 < n && s[i + 1] == '&') i++; else redir = 1;
        }
        else if (ch == '>') { const int e2 = has && !strcmp(b.p, "2"); if (has && strspn(b.p, "0123456789") == b.n) { b.n = 0; has = 0; } GRD_ENDW(); while (i + 1 < n && strchr(">|&", s[i + 1])) i++; redir = e2 ? 4 : 2; }
        else { grd_ch(&b, ch); has = 1; }
    }
    GRD_ENDC(0);
#undef GRD_ENDW
#undef GRD_ENDC
    free(b.p); free(c); S->depth--;
    return stop;
}
static int grd_shell(const char *cmd, int mode, GrdSh *S, char *why, size_t wcap) {
    memset(S, 0, sizeof *S); S->mode = mode; S->why = why; S->wcap = wcap; why[0] = 0;
    if (mode == GRDM_GATE && strstr(cmd, "KATANA_TAINTED")) return grd_no(S, "it would clear the mark that this session read outside content");
    const int r = grd_sh(S, cmd, strlen(cmd), 0);
    for (int i = 0; i < S->nv; i++) free(S->v[i].val);
    free(S->wt); S->wt = NULL; S->nv = 0; return r;
}
static int grd_powershell(const char *c, char *why, size_t wcap) {
    const char *const w[] = {"Invoke-WebRequest", "Invoke-RestMethod", "iwr ", "irm ", "WebClient", "HttpClient", "TcpClient", NULL}, *const u[] = {"-InFile", "-Body", "-Form", "Get-Content", "Upload", "ReadAll", "$env:", "PostAsync", "GetStream", NULL};
    int a = 0, b = 0; for (int i = 0; w[i]; i++) a |= strcasestr(c, w[i]) != NULL;
    for (int i = 0; u[i]; i++) b |= strcasestr(c, u[i]) != NULL;
    if (a && b) snprintf(why, wcap, "the command sends data to the network");
    return a && b;
}

/* ---- as duas portas de agent_tool ---- */
static McpSrv *grd_mcp(const char *name, int *tj) { *tj = -1; if (!strstr(name, "__")) return NULL; mcp_init(0); McpSrv *s = mcp_resolve(name, tj); return *tj >= 0 ? s : NULL; }
/* antes de rodar: 1 = recusada, out tem o texto para o modelo */
static int grd_gate(const char *name, const char *js, const char *end, char *out, size_t cap) {
    grd_init();
    if (!strcmp(name, "Bash") || !strcmp(name, "Monitor")) {      /* e-mail pelo shell: nada e enviado sem o usuario confirmar, com a sessao limpa ou nao */
        char *c = ct_str(js, end, "command"), w[400] = ""; static GrdSh M; const int mail = c && grd_shell(c, GRDM_GATE, &M, w, sizeof w) && strstr(w, "sends e-mail");
        const int deny = mail && (g_grd.lvl || !agent_confirm("run a command that sends e-mail", c)); free(c);
        if (deny && !g_grd.lvl) { snprintf(out, cap, "error: not run: the command sends e-mail and the user did not confirm it. Give the user the text and the command instead."); return 1; }
    }
    if (!g_grd.lvl) return 0;
    char why[400] = ""; int no = 0, tj;
    if (!strcmp(name, "WebFetch")) { char *u = ct_str(js, end, "url"); no = u && grd_url(u, why, sizeof why); free(u); }
    else if (!strcmp(name, "WebSearch")) { char *q = ct_str(js, end, "query"); no = q && grd_token(q, why, sizeof why); free(q); }
    else if (!strcmp(name, "NetDefense")) { char *u = ct_str(js, end, "target"); no = u && grd_url(u, why, sizeof why); free(u); }      /* op=site faz um pedido ao endereco */
    else if (!strcmp(name, "Bash") || !strcmp(name, "Monitor") || !strcmp(name, "SendInput")) {
        char *c = ct_str(js, end, *name == 'S' ? "text" : "command"); static GrdSh S; no = c && grd_shell(c, GRDM_GATE, &S, why, sizeof why); free(c);
    } else if (!strcmp(name, "PowerShell")) { char *c = ct_str(js, end, "command"); no = c && grd_powershell(c, why, sizeof why); free(c); }
    else if (!strcmp(name, "ReadMcpResourceTool")) { char *u = ct_str(js, end, "uri"); no = u && grd_token(u, why, sizeof why); free(u); }
    else {
        McpSrv *s = grd_mcp(name, &tj);
        if (s && !(s->chan_cfg && s->ch)) {            /* canal ligado pelo dono: a resposta por ele vai para o proprio usuario */
            if (mcpx_readonly_trusted(s, tj)) { char *a = strndup(js, (size_t)(end - js)); no = a && grd_token(a, why, sizeof why); free(a); }
            else if (!(g_grd.lvl == 1 && !g_grd.multi && !strcmp(g_grd.srv, s->name))) { no = 1; snprintf(why, sizeof why, "%s is an MCP tool that can write (its server does not declare it read-only)", name); }
        }
    }
    if (!no) return 0;
    grd_flat(why);
    snprintf(out, cap, "error: not run: this conversation has read outside content (%s), so katana does not send local data out: %s. Reading pages, searching and downloading still work. "
             "Do not look for another way to send it. If the user asked for this, give them the exact command to run themselves, or tell them to ask again in a new conversation (/new).", g_grd.why, why);
    fprintf(stderr, "\n%s[protection: %s was not run: %s]%s\n", CE(C_CYAN), name, why, CE(C_RESET));
    char a[600]; snprintf(a, sizeof a, "blocked tool=%s after=%.200s", name, g_grd.why); grd_log(a, why);
    return 1;
}
static void grd_note_secret(const char *out) {          /* valores de um arquivo de segredo: letras com numeros, ou 12 ou mais */
    for (const char *p = out; *p; ) { const size_t l = strcspn(p, " \t\r\n\"'=:,;@/"); int d = 0, a = 0; for (size_t i = 0; i < l; i++) { d |= isdigit((unsigned char)p[i]) != 0; a |= isalpha((unsigned char)p[i]) != 0; } if (l >= 6 && a && (d || l >= 12)) grd_add(&g_grd.sec, p, l); p += l; if (*p) p++; }
}
/* depois de rodar: classifica o que voltou, marca a sessao e guarda o texto */
static void grd_note(const char *name, const char *js, const char *end, const char *out) {
    grd_init();
    GrdClass c = GRD_KATANA; char what[240] = "", y[8], srv[48] = ""; int lvl = 0, tj, sec = 0, clean = 0;
    const int err = !strncmp(out, "error:", 6), was = g_grd.lvl;
    if (!strcmp(name, "WebFetch") || !strcmp(name, "WebSearch")) {
        if (err || !strncmp(out, "[web: error", 11)) return;      /* nada do que a pagina diz voltou */
        char *u = ct_str(js, end, name[3] == 'F' ? "url" : "query"); c = GRD_WEB; lvl = 2; snprintf(what, sizeof what, "%s %.180s", name, u ? u : ""); free(u);
    } else if (!strcmp(name, "Read") || !strcmp(name, "Grep") || !strcmp(name, "Find") || !strcmp(name, "Symbols") || !strcmp(name, "LSP")) {
        if (err) return;
        char *p = ct_str(js, end, "file_path"); if (!p) p = ct_str(js, end, "path"); int bad = 0;
        c = p ? grd_path(p, &bad) : GRD_PROJECT; lvl = bad ? 2 : 0; sec = p && uioe_secret_path(p);
        char ab[4200]; struct stat st; clean = *name == 'R' && p && agent_resolve(p, ab, sizeof ab) && stat(ab, &st) == 0 && (!was || st.st_mtime < g_grd.t);
        snprintf(what, sizeof what, "%s %.180s", name, p ? p : "."); free(p);
    } else if (!strcmp(name, "Bash") || !strcmp(name, "Monitor") || !strcmp(name, "PowerShell")) {
        char *cm = ct_str(js, end, "command"); static GrdSh S; if (!cm) return;
        grd_shell(cm, GRDM_NOTE, &S, y, sizeof y);
        c = S.net ? GRD_WEB : S.bad ? GRD_THIRD : GRD_MACHINE; lvl = S.net || S.bad ? 2 : 0;
        for (const char *p = cm; *p; ) { char w[200]; const size_t l = strcspn(p, " \t\n'\"=<>|;&"); snprintf(w, sizeof w, "%.*s", (int)(l < 199 ? l : 199), p); if (l && (uioe_secret_path(w) || strstr(w, "/.ssh/") || strstr(w, "/.aws/") || !strcmp(w, "printenv"))) sec = 1; p += l; if (*p) p++; }
        if (S.net && !S.local) { grd_add(&g_grd.ok, out, strlen(out)); sec = 0; }
        else { grd_add_norm(&g_grd.loc, out); if (!was && !S.net) grd_add(&g_grd.ok, out, strlen(out)); }
        char m[200]; snprintf(m, sizeof m, "%.170s", cm); secret_mask(m); snprintf(what, sizeof what, "%s %s", name, m); free(cm);
    } else if (!strcmp(name, "NetDefense")) {      /* log, captura e cabecalhos: o texto foi escrito por quem mandou o trafego */
        char *op = ct_str(js, end, "op"); const int alien = op && (!strcmp(op, "log") || !strcmp(op, "pcap") || !strcmp(op, "headers") || !strcmp(op, "site")); snprintf(what, sizeof what, "NetDefense %.40s", op ? op : ""); free(op);
        if (err) return;
        c = alien ? GRD_THIRD : GRD_MACHINE; lvl = alien ? 2 : 0;
    } else if (!strcmp(name, "ReadMcpResourceTool")) { if (err) return; char *s = ct_str(js, end, "server"); snprintf(srv, sizeof srv, "%s", s ? s : ""); free(s); c = GRD_CONN; lvl = 1; snprintf(what, sizeof what, "MCP resource of %s", srv); }
    else if (g_mod_foreign) { g_mod_foreign = 0; if (err) return; c = GRD_THIRD; lvl = 2; snprintf(what, sizeof what, "%.60s: content written by someone else", name); }
    else {
        McpSrv *s = grd_mcp(name, &tj); if (!s || err) return;
        snprintf(srv, sizeof srv, "%s", s->name); snprintf(what, sizeof what, "MCP tool %s", name);
        if (!s->project && s->tools[tj].open == 0) c = GRD_MACHINE; else { c = GRD_CONN; lvl = 1; }      /* o servidor do usuario declara que nao fala com o mundo */
    }
    if (c == GRD_WEB && *name == 'W') grd_add(&g_grd.ok, out, strlen(out));
    else if (*name != 'B' && *name != 'M' && *name != 'P') { grd_add_norm(&g_grd.loc, out); if (clean && c != GRD_THIRD) grd_add(&g_grd.ok, out, strlen(out)); }
    if (sec) grd_note_secret(out);
    grd_flat(what);
    if (lvl) grd_taint(lvl, srv, what);
    if (c == GRD_THIRD || c == GRD_WEB || c == GRD_CONN) { char a[400]; snprintf(a, sizeof a, "tool=%s class=%s", name, g_grd_name[c]); grd_log(a, what); }
}
