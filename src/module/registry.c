/* ---------- registro de modulos (docs/modules.md) ----------
 * Cada capacidade do katana e um modulo: um arquivo em src/modules/<nome>.c que inclui as partes dela e termina com
 * `static const Module MOD_<nome> = {...}`. tools/genmodules.sh acha os arquivos da pasta e gera modules/all.inc (a lista); KATANA_WITHOUT="a b"
 * na compilacao deixa modulos de fora. O nucleo nunca chama uma funcao de modulo pelo nome: so passa pelas funcoes mod_* daqui.
 *
 * Ligado ou desligado fica em ~/.katana/modules (uma linha "nome on|off" por escolha do usuario; sem linha vale o padrao do modulo).
 * O arquivo e relido quando muda, entao `katana module off render` num terminal vale na conversa e no servidor que ja estao abertos.
 * KATANA_MODULES="-render,+physics" troca a escolha so neste processo e nos filhos ("-all" desliga todos; o que vem depois vale por cima). */

/* uma ferramenta do agente; a tabela do nucleo (src/tools/table.c) e a dos modulos usam o mesmo tipo */
enum { CTF_STEP = 1,      /* o resultado e um passo do trabalho (padrao: neutra, cabe em qualquer fluxo) */
       CTF_WRITE = 2,     /* grava codigo: abre o passo de verificar */
       CTF_PURE = 4 };    /* mesmos argumentos, mesma resposta: a chamada repetida nao roda de novo */
typedef struct {
    const char *name; void (*fn)(const char *js, const char *end, char *out, size_t cap); int readonly;      /* readonly: pode rodar no modo plano */
    const char *desc, *props, *req;
    int flags;              /* CTF_* */
    const char *text;       /* argumentos de texto longo, "nome,nome"; "nome!" = muito longo (codigo, dados) */
    const char *also;       /* argumentos que ela aceita alem do esquema: "a,b", ou "*" (qualquer um: ela mesma confere) */
} CtTool;

/* comando de linha: `katana <name> ...`; argv[0] e o primeiro argumento depois do nome. help: linhas para o uso geral (NULL = nao aparece) */
typedef struct { const char *name; int (*fn)(int argc, char **argv); const char *help; } ModCmd;

/* rota do servidor: path exato ou qualquer coisa abaixo dele ("/v1/x" atende "/v1/x/y"). A chave e a origem ja foram conferidas. A funcao
 * escreve o corpo em out e, se nao for 200 com JSON, troca status e type */
typedef struct { const char *method, *path, *query, *body; size_t nbody; int status; const char *type; Buf out; } ModReq;
typedef struct { const char *path; void (*fn)(ModReq *r); } ModRoute;

/* skill embutida: o SKILL.md em md, ou text devolve uma copia nova dele (free de quem chama). with: o texto depende dos argumentos (skill por topicos) */
typedef struct { const char *name, *md; char *(*text)(void); char *(*with)(const char *args); } ModSkill;

/* guia das ferramentas (encaixe "guide"): text devolve uma copia nova do topico (NULL ou "" = o indice, "about" = as instrucoes curtas) para quem
 * esta em where ("mcp", "agent", "shell"); has diz se uma ferramenta existe ali (NULL = a tabela do agente). topic: o i-esimo topico, 0 no fim */
typedef struct { char name[48], title[120], about[300]; int recipe; } ModTopic;
/* ferramenta que serve a um pedido, com os argumentos de um exemplo dela em JSON (ou "") */
typedef struct { char name[48], ex[400]; } ModPick;
/* pick: as ferramentas do guia que o pedido do usuario pede, a principal primeiro (agent/reqtools.c); facts: o que o gancho request disse dele */
typedef struct {
    char *(*text)(const char *topic, const char *where, int (*has)(const char *tool)); int (*topic)(int i, int (*has)(const char *tool), ModTopic *t);
    int (*pick)(const char *req, const char *facts, ModPick *v, int max);
} ModGuide;

/* encaixe: o que o modulo oferece a outro, que o procura por mod_plug sem saber o nome de quem oferece. where e o nome do encaixe e what aponta
 * para o tipo que o dono do encaixe define ("studio.part": StMaker, em studio/api.h) */
typedef struct { const char *where; const void *what; } ModPlug;

typedef struct {
    const char *name;                 /* igual ao do arquivo: letras minusculas, numeros e _ */
    const char *desc;                 /* uma linha, em ingles, para `katana module list` */
    const char *needs;                /* modulos de que depende: "a,b" (uma linha so: o gerador le daqui a ordem de inclusao) */
    int off;                          /* 1 = comeca desligado */
    const CtTool *tools; int ntools;
    const ModCmd *cmds; int ncmds;
    const ModRoute *routes; int nroutes;
    const ModSkill *skills; int nskills;
    const ModPlug *plugs; int nplugs;
    const char *data;                 /* pastas e arquivos que o modulo le ou grava, para `katana module show` */
    size_t (*prompt)(char *out, size_t cap);                                             /* regras para o prompt de sistema ("- ...\n") */
    size_t (*request)(const char *req, char *out, size_t cap);                           /* pedido novo: informacao para o bloco de contexto */
    void (*before_write)(const char *path);                                              /* antes de Write/Edit gravar */
    void (*after_write)(const char *path, char *out, size_t cap);                        /* depois de gravar: acrescenta ao resultado */
    void (*reset)(int why);                                                              /* conversa: MODR_* */
    int (*idle)(char *line, size_t cap);                                                 /* sessao parada no prompt: 1 = line tem um pedido para o modelo */
    void (*close)(void);                                                                 /* desligado: solta toda a memoria e encerra os filhos */
} Module;
enum { MODR_NEW, MODR_CONTEXT };      /* conversa nova; o contexto foi compactado (o que ja foi dito ao modelo pode ter saido) */
#define MOD_LIST(f, a) .f = a, .n##f = (int)(sizeof a / sizeof a[0])      /* .tools e .ntools de uma vez */

static const Module *mod_at(int i);              /* modules/all.inc: a lista desta compilacao, NULL no fim */
static const char *mod_left_out(int i);          /* nomes deixados de fora com KATANA_WITHOUT */

#define MOD_MAX 128
static struct {
    int n, init; signed char want[MOD_MAX];      /* -1 = sem escolha: vale o padrao */
    unsigned char on[MOD_MAX]; int busy[MOD_MAX], dirty[MOD_MAX];      /* chamadas em andamento; desligado com chamada em andamento: fechar quando ela acabar */
    unsigned gen;                                /* sobe a cada mudanca: quem montou algo com a lista (prompt) sabe que tem de refazer */
    struct { long long sec, nsec, size, ino; } st;
    int lock;
    char note[600];                              /* o que mudou desde a ultima vez que o laco perguntou */
} g_mod;
static void mod_lock(void) { while (__atomic_exchange_n(&g_mod.lock, 1, __ATOMIC_ACQUIRE)) CPU_RELAX(); }
static void mod_unlock(void) { __atomic_store_n(&g_mod.lock, 0, __ATOMIC_RELEASE); }

static int mod_index(const char *name) { for (int i = 0; i < g_mod.n; i++) if (!strcmp(mod_at(i)->name, name)) return i; return -1; }
/* percorre "a,b c": devolve o proximo nome em w, NULL no fim */
static const char *mod_word(const char *p, char *w, size_t cap) {
    if (!p) return NULL;
    while (*p == ',' || *p == ' ' || *p == '\t' || *p == '\n') p++;
    if (!*p) return NULL;
    size_t n = 0; while (*p && *p != ',' && *p != ' ' && *p != '\t' && *p != '\n') { if (n + 1 < cap) w[n++] = *p; p++; }
    w[n] = 0;
    return p;
}
static int mod_calc(int i, int depth) {          /* ligado de fato: a escolha dele e a de tudo de que ele depende */
    const Module *m = mod_at(i); char w[64];
    if (depth > MOD_MAX || !(g_mod.want[i] >= 0 ? g_mod.want[i] : !m->off)) return 0;
    for (const char *p = m->needs; (p = mod_word(p, w, sizeof w)); ) { const int k = mod_index(w); if (k < 0 || !mod_calc(k, depth + 1)) return 0; }
    return 1;
}
static void mod_file(char *p, size_t cap) { char h[1024]; agent_home(h, sizeof h); snprintf(p, cap, "%s/.katana/modules", h); }
static void mod_env(void) {
    char w[64];
    for (const char *p = getenv("KATANA_MODULES"); (p = mod_word(p, w, sizeof w)); ) {
        const int v = w[0] != '-'; const char *nm = w + (w[0] == '-' || w[0] == '+');
        if (!strcmp(nm, "all")) { for (int i = 0; i < g_mod.n; i++) g_mod.want[i] = (signed char)v; continue; }
        const int k = mod_index(nm); if (k >= 0) g_mod.want[k] = (signed char)v;
    }
}
/* rele a escolha se o arquivo mudou e fecha o que foi desligado. Barato (um stat): chamado a cada pedido e a cada ferramenta */
static void mod_poll(void) {
    char p[1200]; mod_file(p, sizeof p);
    struct stat st; const int have = stat(p, &st) == 0;
    long long sec = 0, nsec = 0, size = -1, ino = 0;
    if (have) { sec = (long long)st.st_mtime; size = (long long)st.st_size; ino = (long long)st.st_ino;
#ifdef __linux__
        nsec = (long long)st.st_mtim.tv_nsec;
#endif
    }
    mod_lock();
    if (g_mod.init && g_mod.st.sec == sec && g_mod.st.nsec == nsec && g_mod.st.size == size && g_mod.st.ino == ino) { mod_unlock(); return; }
    if (!g_mod.init) while (g_mod.n < MOD_MAX && mod_at(g_mod.n)) g_mod.n++;
    g_mod.st.sec = sec; g_mod.st.nsec = nsec; g_mod.st.size = size; g_mod.st.ino = ino;
    memset(g_mod.want, -1, sizeof g_mod.want);
    FILE *f = have ? fopen(p, "r") : NULL;
    if (f) {
        char ln[200], nm[64], v[16];
        while (fgets(ln, sizeof ln, f)) if (sscanf(ln, "%63s %15s", nm, v) == 2) { const int k = mod_index(nm); if (k >= 0) g_mod.want[k] = !strcmp(v, "on"); }
        fclose(f);
    }
    mod_env();
    int changed = 0;
    for (int i = 0; i < g_mod.n; i++) {
        const int on = mod_calc(i, 0), was = g_mod.on[i];
        g_mod.on[i] = (unsigned char)on;
        if (!g_mod.init || on == was) continue;
        changed = 1;
        const Module *m = mod_at(i);
        size_t o = strlen(g_mod.note);
        if (o + 80 < sizeof g_mod.note) {
            o += (size_t)snprintf(g_mod.note + o, sizeof g_mod.note - o, "%s%s is now %s", o ? "; " : "", m->name, on ? "on" : "off");
            for (int t = 0; t < m->ntools && o + 70 < sizeof g_mod.note; t++) o += (size_t)snprintf(g_mod.note + o, sizeof g_mod.note - o, "%s%s", t ? ", " : on ? " (new tools: " : " (tools gone: ", m->tools[t].name);
            if (m->ntools && o + 2 < sizeof g_mod.note) snprintf(g_mod.note + o, sizeof g_mod.note - o, ")");
        }
        if (on) g_mod.dirty[i] = 0;
        else if (g_mod.busy[i]) g_mod.dirty[i] = 1;
        else if (m->close) m->close();
    }
    if (changed) __atomic_add_fetch(&g_mod.gen, 1, __ATOMIC_RELAXED);
    g_mod.init = 1;
    mod_unlock();
}
static int mod_is_on(int i) { return i >= 0 && i < g_mod.n && g_mod.on[i]; }
/* o modulo existe e esta ligado? (nome que nao esta nesta compilacao: 0) */
static int mod_on(const char *name) { if (!g_mod.init) mod_poll(); return mod_is_on(mod_index(name)); }
/* i-esimo modulo ligado, de i em diante; -1 no fim: for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) */
static int mod_next(int i) { if (!g_mod.init) mod_poll(); for (; i < g_mod.n; i++) if (g_mod.on[i]) return i; return -1; }
/* toda entrada num modulo passa por aqui: com uma chamada em andamento o modulo desligado so e fechado quando ela termina */
static int mod_enter(int i) {
    mod_lock();
    const int ok = mod_is_on(i); if (ok) g_mod.busy[i]++;
    mod_unlock();
    return ok;
}
static void mod_leave(int i) {
    mod_lock();
    if (--g_mod.busy[i] == 0 && g_mod.dirty[i]) { g_mod.dirty[i] = 0; if (mod_at(i)->close) mod_at(i)->close(); }
    mod_unlock();
}

/* ---- ganchos ---- */
static size_t mod_prompt(char *out, size_t cap) {
    size_t o = 0; out[0] = 0;
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->prompt && o + 1 < cap) o += mod_at(i)->prompt(out + o, cap - o);
    return o;
}
static size_t mod_request(const char *req, char *out, size_t cap) {
    size_t o = 0; out[0] = 0;
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->request && o + 2 < cap && mod_enter(i)) {
        if (o) { out[o++] = '\n'; out[o] = 0; }
        const size_t k = mod_at(i)->request(req, out + o, cap - o);
        mod_leave(i);
        if (k) o += k; else if (o) out[--o] = 0;
    }
    return o;
}
static void mod_before_write(const char *path) { for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->before_write && mod_enter(i)) { mod_at(i)->before_write(path); mod_leave(i); } }
static void mod_after_write(const char *path, char *out, size_t cap) { for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->after_write && mod_enter(i)) { mod_at(i)->after_write(path, out, cap); mod_leave(i); } }
static int mod_idle(char *line, size_t cap) {
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->idle && mod_enter(i)) { const int r = mod_at(i)->idle(line, cap); mod_leave(i); if (r) return 1; }
    return 0;
}
static void mod_reset(int why) { for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) if (mod_at(i)->reset && mod_enter(i)) { mod_at(i)->reset(why); mod_leave(i); } }
/* o que mudou desde a ultima pergunta (o laco conta ao modelo); 0 = nada */
static int mod_take_note(char *out, size_t cap) {
    mod_lock();
    snprintf(out, cap, "%s", g_mod.note); g_mod.note[0] = 0;
    mod_unlock();
    return out[0] != 0;
}

/* ---- ferramentas ---- */
static const CtTool *mod_tool_at(int k) {        /* k-esima ferramenta dos modulos ligados */
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) { if (k < mod_at(i)->ntools) return &mod_at(i)->tools[k]; k -= mod_at(i)->ntools; }
    return NULL;
}
static const CtTool *mod_tool(const char *name, int *owner) {      /* tambem as de modulo desligado: quem chama olha mod_is_on(*owner) */
    if (!g_mod.init) mod_poll();
    for (int i = 0; i < g_mod.n; i++) for (int t = 0; t < mod_at(i)->ntools; t++) if (!strcmp(mod_at(i)->tools[t].name, name)) { *owner = i; return &mod_at(i)->tools[t]; }
    *owner = -1;
    return NULL;
}
/* limite do argumento de texto: 0 = curto, 1 = longo, 2 = muito longo, -1 = nao e ferramenta de modulo */
static int mod_tool_text(const char *tool, const char *arg) {
    int ow; const CtTool *t = mod_tool(tool, &ow); char w[64];
    if (!t) return -1;
    for (const char *p = t->text; (p = mod_word(p, w, sizeof w)); ) {
        const size_t l = strlen(w); const int big = l && w[l - 1] == '!';
        if (big) w[l - 1] = 0;
        if (!strcmp(w, arg)) return 1 + big;
    }
    return 0;
}

/* 1 = a ferramenta aceita o argumento k (kl letras) mesmo fora do esquema */
static int mod_tool_also(const CtTool *t, const char *k, size_t kl) {
    char w[64];
    for (const char *p = t->also; (p = mod_word(p, w, sizeof w)); ) if (!strcmp(w, "*") || (strlen(w) == kl && !strncmp(w, k, kl))) return 1;
    return 0;
}

/* o que os modulos ligados oferecem no encaixe where, um por volta: for (int k = 0; (p = mod_plug("studio.part", k)); k++) */
static const void *mod_plug(const char *where, int k) {
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) for (int q = 0; q < mod_at(i)->nplugs; q++) if (!strcmp(mod_at(i)->plugs[q].where, where) && k-- == 0) return mod_at(i)->plugs[q].what;
    return NULL;
}

/* ---- skills embutidas: k-esima dos modulos ligados ---- */
static const ModSkill *mod_skill_at(int k) {
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) { if (k < mod_at(i)->nskills) return &mod_at(i)->skills[k]; k -= mod_at(i)->nskills; }
    return NULL;
}

static const ModSkill *mod_skill(const char *name) { const ModSkill *s; for (int k = 0; (s = mod_skill_at(k)); k++) if (!strcmp(s->name, name)) return s; return NULL; }
static char *mod_skill_text(const ModSkill *s) { return s->md ? strdup(s->md) : s->text(); }      /* copia nova; NULL se esta compilacao nao tem o texto */

/* ---- comandos de linha ---- */
static int mod_cmd_owner(const char *name, const ModCmd **c) {
    if (!g_mod.init) mod_poll();
    for (int i = 0; i < g_mod.n; i++) for (int k = 0; k < mod_at(i)->ncmds; k++) if (!strcmp(mod_at(i)->cmds[k].name, name)) { *c = &mod_at(i)->cmds[k]; return i; }
    return -1;
}
/* roda `katana <argv[1]> ...` se for de um modulo; -1 = nao e */
static int mod_run_cmd(int argc, char **argv) {
    const ModCmd *c; const int i = argc >= 2 ? mod_cmd_owner(argv[1], &c) : -1;
    if (i < 0) return -1;
    if (!mod_enter(i)) {
        const Module *m = mod_at(i); char w[64], miss[200] = ""; size_t o = 0;
        for (const char *p = m->needs; (p = mod_word(p, w, sizeof w)); ) if (!mod_on(w) && o + 70 < sizeof miss) o += (size_t)snprintf(miss + o, sizeof miss - o, "%s%s", o ? ", " : " (needs ", w);
        fprintf(stderr, "katana %s: the module %s is off%s%s. Turn it on with: katana module on %s\n", c->name, m->name, miss, o ? ")" : "", m->name);
        return 3;
    }
    const int rc = c->fn(argc - 2, argv + 2);
    mod_leave(i);
    return rc;
}
static void mod_usage(FILE *f) {
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) for (int k = 0; k < mod_at(i)->ncmds; k++) if (mod_at(i)->cmds[k].help) fputs(mod_at(i)->cmds[k].help, f);
}

/* ---- rotas do servidor ---- */
/* 1 = uma rota de modulo ligado atendeu (r->out, r->status e r->type prontos) */
static int mod_find_route(const char *path, int *mod, const ModRoute **rt) {
    for (int i = mod_next(0); i >= 0; i = mod_next(i + 1)) for (int k = 0; k < mod_at(i)->nroutes; k++) {
        const ModRoute *x = &mod_at(i)->routes[k]; const size_t l = strlen(x->path);
        if (!strncmp(path, x->path, l) && (path[l] == 0 || path[l] == '/')) { *mod = i; *rt = x; return 1; }
    }
    return 0;
}

/* ---- ligar e desligar ---- */
static int mod_write(void) {      /* grava as escolhas; as linhas de modulos que nao estao nesta compilacao ficam como estavam */
    char p[1200], t[1300], keep[8192]; size_t ko = 0; keep[0] = 0;
    mod_file(p, sizeof p);
    FILE *f = fopen(p, "r");
    if (f) {
        char ln[200], nm[64];
        while (fgets(ln, sizeof ln, f)) if (sscanf(ln, "%63s", nm) == 1 && mod_index(nm) < 0 && ko + strlen(ln) + 1 < sizeof keep) ko += (size_t)snprintf(keep + ko, sizeof keep - ko, "%s", ln);
        fclose(f);
    }
    char d[1200]; snprintf(d, sizeof d, "%s", p); char *sl = strrchr(d, '/'); if (sl) *sl = 0;
#ifdef _WIN32
    _mkdir(d);
#else
    mkdir(d, 0700);
#endif
    snprintf(t, sizeof t, "%s.%d", p, (int)getpid());
    f = fopen(t, "w");
    if (!f) return 0;
    for (int i = 0; i < g_mod.n; i++) if (g_mod.want[i] >= 0) fprintf(f, "%s %s\n", mod_at(i)->name, g_mod.want[i] ? "on" : "off");
    fputs(keep, f);
    const int ok = fclose(f) == 0;
    if (!ok || rename(t, p) != 0) { remove(t); return 0; }
    return 1;
}
static void mod_want(int i, int v, int depth) {  /* ligar leva junto tudo de que ele depende */
    char w[64];
    g_mod.want[i] = (signed char)v;
    if (v && depth < 16) for (const char *p = mod_at(i)->needs; (p = mod_word(p, w, sizeof w)); ) { const int k = mod_index(w); if (k >= 0) mod_want(k, 1, depth + 1); }
}
/* liga ou desliga, grava e vale ja neste processo. names: "render,game" ou "all". msg diz o que mudou; 0 = erro */
static int mod_set(const char *names, int v, char *msg, size_t cap) {
    unsigned char was[MOD_MAX]; char w[64]; size_t o = 0; int any = 0;
    msg[0] = 0;
    mod_poll();
    for (const char *p = names; (p = mod_word(p, w, sizeof w)); any = 1) if (strcmp(w, "all") && mod_index(w) < 0) {
        int lo = 0; for (int i = 0; mod_left_out(i); i++) if (!strcmp(mod_left_out(i), w)) lo = 1;
        snprintf(msg, cap, lo ? "the module %s was left out of this build (KATANA_WITHOUT); rebuild without that to use it" : "no module is named %s (katana module list)", w);
        return 0;
    }
    if (!any) { snprintf(msg, cap, "which module? (katana module list)"); return 0; }
    mod_lock();
    memcpy(was, g_mod.on, sizeof was);
    /* parte do que esta gravado, nao do que KATANA_MODULES trocou so neste processo */
    memset(g_mod.want, -1, sizeof g_mod.want);
    {   char fp[1200], ln[200], nm[64], s[16]; mod_file(fp, sizeof fp); FILE *f = fopen(fp, "r");
        if (f) { while (fgets(ln, sizeof ln, f)) if (sscanf(ln, "%63s %15s", nm, s) == 2) { const int k = mod_index(nm); if (k >= 0) g_mod.want[k] = !strcmp(s, "on"); } fclose(f); } }
    for (const char *p = names; (p = mod_word(p, w, sizeof w)); ) {
        if (!strcmp(w, "all")) { for (int i = 0; i < g_mod.n; i++) mod_want(i, v, 0); continue; }
        mod_want(mod_index(w), v, 0);
    }
    const int ok = mod_write();
    g_mod.st.size = -2;                          /* o mod_poll abaixo rele o arquivo e aplica (fecha o que saiu) */
    mod_unlock();
    mod_poll();
    if (!ok) { snprintf(msg, cap, "could not write ~/.katana/modules: %s", strerror(errno)); return 0; }
    for (int i = 0; i < g_mod.n && o + 80 < cap; i++) if (was[i] != g_mod.on[i]) o += (size_t)snprintf(msg + o, cap - o, "%s%s %s", o ? ", " : "", mod_at(i)->name, g_mod.on[i] ? "on" : "off");
    for (const char *p = names; (p = mod_word(p, w, sizeof w)); ) {      /* a escolha foi gravada, mas nao vale agora: diz por que */
        const int k = mod_index(w); if (k < 0 || g_mod.on[k] == v || o + 160 >= cap) continue;
        o += (size_t)snprintf(msg + o, cap - o, "%s%s stays %s here (%s)", o ? "; " : "", w, v ? "off" : "on", getenv("KATANA_MODULES") ? "KATANA_MODULES says so in this process" : "a module it needs is not in this build");
    }
    if (!o) snprintf(msg, cap, "nothing changed: already %s", v ? "on" : "off");
    return 1;
}

/* ---- mostrar ---- */
static void mod_list(FILE *f) {
    mod_poll();
    for (int i = 0; i < g_mod.n; i++) {
        const Module *m = mod_at(i);
        fprintf(f, "  %-12s %-4s %s", m->name, g_mod.on[i] ? "on" : "off", m->desc);
        if (m->needs) fprintf(f, " (needs %s)", m->needs);
        fputc('\n', f);
    }
    for (int i = 0; mod_left_out(i); i++) fprintf(f, "  %-12s %-4s left out of this build\n", mod_left_out(i), "-");
}
static int mod_show(const char *name, FILE *f) {
    const int i = mod_index(name); if (i < 0) return 0;
    const Module *m = mod_at(i);
    fprintf(f, "%s (%s): %s\n", m->name, g_mod.on[i] ? "on" : "off", m->desc);
    fprintf(f, "  needs:    %s\n  tools:   ", m->needs ? m->needs : "nothing");
    for (int k = 0; k < m->ntools; k++) fprintf(f, " %s", m->tools[k].name);
    fprintf(f, "\n  commands:"); for (int k = 0; k < m->ncmds; k++) fprintf(f, " %s", m->cmds[k].name);
    fprintf(f, "\n  routes:  "); for (int k = 0; k < m->nroutes; k++) fprintf(f, " %s", m->routes[k].path);
    fprintf(f, "\n  skills:  "); for (int k = 0; k < m->nskills; k++) fprintf(f, " %s", m->skills[k].name);
    fprintf(f, "\n  data:     %s\n", m->data ? m->data : "none");
    return 1;
}
static void js_escape(Buf *b, const char *s, size_t n);      /* src/app/server.c */
static void mod_json(Buf *b) {
    mod_poll();
    buf_str(b, "{\"modules\":[");
    for (int i = 0; i < g_mod.n; i++) {
        const Module *m = mod_at(i);
        buf_str(b, i ? ",{\"name\":\"" : "{\"name\":\""); buf_str(b, m->name);
        buf_str(b, g_mod.on[i] ? "\",\"on\":true,\"desc\":\"" : "\",\"on\":false,\"desc\":\""); js_escape(b, m->desc, strlen(m->desc));
        buf_str(b, "\",\"needs\":["); char w[64]; int k = 0;
        for (const char *p = m->needs; (p = mod_word(p, w, sizeof w)); k++) { buf_str(b, k ? ",\"" : "\""); buf_str(b, w); buf_str(b, "\""); }
        buf_str(b, "],\"tools\":["); for (k = 0; k < m->ntools; k++) { buf_str(b, k ? ",\"" : "\""); buf_str(b, m->tools[k].name); buf_str(b, "\""); }
        buf_str(b, "],\"commands\":["); for (k = 0; k < m->ncmds; k++) { buf_str(b, k ? ",\"" : "\""); buf_str(b, m->cmds[k].name); buf_str(b, "\""); }
        buf_str(b, "],\"routes\":["); for (k = 0; k < m->nroutes; k++) { buf_str(b, k ? ",\"" : "\""); buf_str(b, m->routes[k].path); buf_str(b, "\""); }
        buf_str(b, "]}");
    }
    buf_str(b, "],\"left_out\":["); for (int i = 0; mod_left_out(i); i++) { buf_str(b, i ? ",\"" : "\""); buf_str(b, mod_left_out(i)); buf_str(b, "\""); }
    buf_str(b, "]}");
}
#define MOD_USAGE "usage: katana module [list [--json]] | show NAME | on NAME... | off NAME...   (NAME can be all; docs/modules.md)\n"
static int mod_cli(int argc, char **argv) {
    mod_poll();
    if (!argc || !strcmp(argv[0], "list")) {
        if (argc > 1 && !strcmp(argv[1], "--json")) { Buf b = {0}; mod_json(&b); puts(b.p); free(b.p); } else mod_list(stdout);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[0], "show")) { if (mod_show(argv[1], stdout)) return 0; fprintf(stderr, "katana module: no module is named %s\n", argv[1]); return 1; }
    const int on = !strcmp(argv[0], "on");
    if (argc >= 2 && (on || !strcmp(argv[0], "off"))) {
        char names[2000] = "", msg[2000]; size_t o = 0;
        for (int i = 1; i < argc && o + strlen(argv[i]) + 2 < sizeof names; i++) o += (size_t)snprintf(names + o, sizeof names - o, "%s,", argv[i]);
        const int ok = mod_set(names, on, msg, sizeof msg);
        fprintf(ok ? stdout : stderr, "%s%s\n", ok ? "" : "katana module: ", msg);
        return !ok;
    }
    fputs(MOD_USAGE, stderr);
    return 2;
}
/* /module na conversa; 1 = era o comando. O laco ve a mudanca pela geracao (g_mod.gen) e refaz o prompt antes do proximo pedido */
static int mod_slash(const char *line) {
    char w[64], msg[2000];
    if (strncmp(line, "/module", 7) || (line[7] && line[7] != ' ')) return 0;
    const char *p = mod_word(line + 7, w, sizeof w);
    mod_poll();
    if (!p || !strcmp(w, "list")) mod_list(stderr);
    else if (!strcmp(w, "on") || !strcmp(w, "off")) { const int ok = mod_set(p, w[1] == 'n', msg, sizeof msg); fprintf(stderr, "[module: %s%s]\n", ok ? "" : "error: ", msg); }
    else if (!strcmp(w, "show") && mod_word(p, w, sizeof w)) { if (!mod_show(w, stderr)) fprintf(stderr, "[module: no module is named %s]\n", w); }
    else fprintf(stderr, "usage: /module [list | show NAME | on NAME... | off NAME...]\n");
    return 1;
}
