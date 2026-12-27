/* ---------- protecoes do servidor HTTP: tentativas de chave, conexoes lentas, pedidos repassados ----------
 * Usado por server.c, webui.c e agentapi.c (docs/auth.md, revisao do serve/web).
 * Chave errada: cada origem tem KG_FREE erros livres; depois, cada erro novo fecha a porta dela por um tempo que dobra. No
 *   bloqueio nem a chave certa e comparada (senao o limite nao limitaria nada). A propria maquina e um tunel dividem um
 *   endereco entre varios clientes, entao o bloqueio deles e curto: um processo alheio nao tranca o dono por minutos.
 * Conexoes: prazo total para os cabecalhos (o limite antigo era por leitura: um byte a cada 4 s segurava a vaga para sempre).
 *   Com as vagas cheias, cai a conexao que ainda nao terminou os cabecalhos, do endereco que mais tem dessas; quem ja passou
 *   pela chave (na fila, gerando, mandando o corpo) nunca e derrubado para dar lugar.
 * Nada aqui guarda nem escreve a chave tentada. */
#ifdef _WIN32
typedef SOCKET sock_t;
#define sock_close closesocket
#define SOCK_BAD(s) ((s) == INVALID_SOCKET)
#else
typedef int sock_t;
#define sock_close close
#define SOCK_BAD(s) ((s) < 0)
#endif

#define SRV_MAX_CONN 64                 /* conexoes abertas ao mesmo tempo (na fila ou gerando) */
#define SG_HEAD_S 10.0                  /* prazo total dos cabecalhos */
#define SG_BODY_S 30.0                  /* prazo do corpo: isto mais o tamanho a SG_RATE */
#define SG_SEND_S 60.0                  /* idem para cada envio */
#define SG_RATE 32768.0                 /* bytes por segundo: a rede mais lenta que ainda atende */
#define SG_YOUNG_S 1.0                  /* conexao mais nova que isto nao e derrubada: um pedido normal chega em milissegundos */

#ifndef _WIN32
static pthread_mutex_t g_guard_mu = PTHREAD_MUTEX_INITIALIZER;
#define GUARD_LOCK() pthread_mutex_lock(&g_guard_mu)
#define GUARD_UNLOCK() pthread_mutex_unlock(&g_guard_mu)
#else
#define GUARD_LOCK() ((void)0)          /* Windows: uma conexao de cada vez */
#define GUARD_UNLOCK() ((void)0)
#endif

static double guard_now(void) {         /* relogio que nao volta quando a hora do sistema muda */
#ifdef _WIN32
    return (double)GetTickCount64() * 1e-3;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
#endif
}

/* ---- tentativas com chave errada ---- */
#define KG_N 256
#define KG_FREE 10                      /* erros antes do primeiro bloqueio */
#define KG_FORGET 900.0                 /* sem erro novo por este tempo, a conta zera */
enum { KG_API, KG_PROXY, KG_PAGE };     /* a chave da API; a mesma por um proxy local; a chave da pagina (/?token=) */
typedef struct { uint32_t ip; int kind, fails; double last, until; } KgEnt;
static KgEnt g_kg[KG_N];

static void kg_log(uint32_t ip, int kind, int fails, int block) {
    char t[32] = "";
    const time_t now = time(NULL);
    const struct tm *tm = localtime(&now);
    if (tm) strftime(t, sizeof t, "%Y-%m-%d %H:%M:%S", tm);
    fprintf(stderr, "[serve] %s chave %serrada de %u.%u.%u.%u%s (%d)", t, kind == KG_PAGE ? "da pagina " : "", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255,
            kind == KG_PROXY ? " por proxy ou tunel" : "", fails);
    if (block) fprintf(stderr, "; recusando tentativas dessa origem por %d s", block);
    fprintf(stderr, "\n");
}

/* right = a chave dada confere. Volta 1 (entra), 0 (errada) ou -N (bloqueado: tentar de novo em N segundos).
   Um acerto nao zera a conta: por um tunel, o uso normal do dono apagaria os erros de quem esta tentando adivinhar. */
static int kg_try(uint32_t ip, int kind, int right) {
    const double now = guard_now();
    GUARD_LOCK();
    KgEnt *e = NULL, *old = &g_kg[0];
    for (int i = 0; i < KG_N; i++) {
        KgEnt *k = &g_kg[i];
        if (k->fails && now - k->last > KG_FORGET) memset(k, 0, sizeof *k);
        if (k->fails && k->ip == ip && k->kind == kind) { e = k; break; }
        if (old->fails && (!k->fails || k->last < old->last)) old = k;
    }
    if (e && e->until > now) { const int left = (int)(e->until - now) + 1; GUARD_UNLOCK(); return -left; }
    if (right) { GUARD_UNLOCK(); return 1; }
    if (!e) { e = old; memset(e, 0, sizeof *e); e->ip = ip; e->kind = kind; }
    e->fails++; e->last = now;
    int block = 0;
    if (e->fails >= KG_FREE) {
        const int shared = kind != KG_API || ip >> 24 == 127, k = e->fails - KG_FREE;
        block = shared || k <= 0 ? 5 : k >= 6 ? 300 : 5 << k;
        e->until = now + block;
    }
    const int fails = e->fails;
    GUARD_UNLOCK();
    kg_log(ip, kind, fails, block);
    return 0;
}

/* ---- pedido repassado por um proxy ou tunel desta maquina ----
 * A conexao vem de 127.0.0.1, mas quem pede pode estar em qualquer lugar: estes cabecalhos o denunciam. Um tunel que so copia
 * bytes (ssh -L, socat) nao os poe e nao da para distinguir de um programa local. */
static int req_forwarded(const char *hs) {
    static const char *const name[] = { "Forwarded", "Via", "X-Real-IP", "X-Client-IP", "X-Original-Host", "CF-Connecting-IP", "CF-Ray",
                                        "True-Client-IP", "Fly-Client-IP", "Tailscale-User-Login" };
    for (const char *p = strstr(hs, "\r\n"); p; p = strstr(p, "\r\n")) {
        p += 2;
        if (!strncasecmp(p, "X-Forwarded-", 12)) return 1;
        for (size_t i = 0; i < sizeof name / sizeof *name; i++) {
            const size_t l = strlen(name[i]);
            if (!strncasecmp(p, name[i], l) && p[l] == ':') return 1;
        }
    }
    return 0;
}

/* ---- vagas de conexao ---- */
#ifndef _WIN32
typedef struct { int used, head; sock_t s; uint32_t ip; unsigned gen; double t0; } SgSlot;    /* head = ainda lendo os cabecalhos */
static SgSlot g_sg[SRV_MAX_CONN];
static unsigned g_sg_gen;
static double g_sg_said;
static __thread int g_sg_me = -1;       /* a vaga desta thread, e a geracao dela: a vaga pode ter sido passada a outro */
static __thread unsigned g_sg_mygen;

/* vaga para uma conexao nova, ou -1 se todas estao em uso de verdade */
static int sg_open(sock_t s, uint32_t ip, unsigned *gen) {
    const double now = guard_now();
    int at = -1, said = 0;
    GUARD_LOCK();
    for (int i = 0; i < SRV_MAX_CONN && at < 0; i++) if (!g_sg[i].used) at = i;
    if (at < 0) {
        int most = 0;
        for (int i = 0; i < SRV_MAX_CONN; i++) {
            if (!g_sg[i].head || now - g_sg[i].t0 < SG_YOUNG_S) continue;
            int n = 0;
            for (int j = 0; j < SRV_MAX_CONN; j++) n += g_sg[j].head && g_sg[j].ip == g_sg[i].ip;
            if (n > most || (n == most && g_sg[i].t0 < g_sg[at].t0)) { most = n; at = i; }
        }
        if (at >= 0) {
            shutdown(g_sg[at].s, SHUT_RDWR);       /* acorda a thread dela, que fecha o descritor e sai */
            if (now - g_sg_said > 60 || !g_sg_said) { g_sg_said = now; said = 1; }
        }
    }
    if (at >= 0) g_sg[at] = (SgSlot){ 1, 1, s, ip, *gen = ++g_sg_gen, now };
    GUARD_UNLOCK();
    if (said) fprintf(stderr, "[serve] todas as %d conexoes ocupadas: derrubando as que nao terminam de mandar o pedido\n", SRV_MAX_CONN);
    return at;
}
static void sg_head_done(void) {        /* pedido lido e aceito: a vaga nao pode mais ser tomada */
    if (g_sg_me < 0) return;
    GUARD_LOCK();
    if (g_sg[g_sg_me].gen == g_sg_mygen) g_sg[g_sg_me].head = 0;
    GUARD_UNLOCK();
}
/* fecha com a trava: um shutdown de outra thread nunca acerta um descritor ja reaproveitado */
static void sg_close(sock_t s, int at, unsigned gen) {
    GUARD_LOCK();
    if (g_sg[at].gen == gen) g_sg[at].used = g_sg[at].head = 0;
    sock_close(s);
    GUARD_UNLOCK();
}
#else
static void sg_head_done(void) {}
#endif
