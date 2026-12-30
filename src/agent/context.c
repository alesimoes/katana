/* ---------- compactacao do contexto do agente (formatos ChatML e Gemma 4) ----------
 * O agente guarda as mensagens que ja estao no cache KV (role 'u' usuario, 'a' assistente, 't' resultados de
 * ferramenta, que vao como mensagem do usuario). Perto do fim do contexto, em camadas: (1) troca o corpo dos
 * resultados de ferramenta dos pedidos anteriores por um aviso curto; (1b) no pedido atual, tira do mais velho para o mais
 * novo o que ja foi superado (leitura repetida, saida antiga), sem usar o modelo, e guarda inteiras as ultimas rodadas e a
 * leitura mais nova de cada arquivo; (2) so se nem assim couber, resume os turnos antigos com o proprio modelo;
 * (3) encolhe tambem os resultados do turno atual (menos o ultimo). Depois recalcula o cache do zero
 * (o cache KV e linear e o DeltaNet so continua do fim), aproveitando o prefixo de sistema do disco. */
typedef struct { char role; char *s; } AMsg;
typedef struct { AMsg *v; int n, cap; } AHist;
static int g_ah_g4;       /* 1: historico no formato Gemma 4 (turnos <|turn>role ... <turn|>) */
static void ah_push(AHist *h, char role, const char *s, size_t n) {
    if (h->n == h->cap) { h->cap = h->cap * 2 + 16; h->v = realloc(h->v, sizeof(AMsg) * (size_t)h->cap); if (!h->v) die("sem memoria"); }
    char *p = xalloc(n + 1, 1); memcpy(p, s, n); p[n] = 0;
    h->v[h->n].role = role; h->v[h->n].s = p; h->n++;
}
static void ah_clear(AHist *h) { for (int i = 0; i < h->n; i++) free(h->v[i].s); h->n = 0; }
/* texto ChatML das mensagens; termina no fim da ultima, sem o fecho (como o cache KV) */
static void ah_render(const AHist *h, const char *sys, Buf *o) {
    buf_clear(o);
    if (g_ah_g4) {      /* gemma4: mensagens ja no texto exato do cache (u: so o pedido; a: resposta; t: resposta de ferramenta) */
        { char *st = dl_sys(sys, NULL); if (st) buf_str(o, st); free(st); }      /* turno do sistema como o template escreve */
        for (int i = 0; i < h->n; i++) {
            const char r = h->v[i].role;
            if (r == 'u') {
                if (i) buf_str(o, tf_end());
                size_t un; const char *u = dl_user_span(h->v[i].s, &un);      /* aparado quando o template apara, como no turno ao vivo */
                buf_str(o, tf_user()); buf_add(o, u, un); buf_str(o, tf_end()); buf_str(o, tf_asst()); buf_str(o, think_pre());
            } else {
                buf_str(o, h->v[i].s);
                if (r == 't') buf_str(o, g_dlf.res_after);      /* resultados dentro do turno do modelo: o que o template poe depois deles */
            }
        }
        return;
    }
    { char *st = dl_sys(sys, NULL); if (st) buf_str(o, st); free(st); }      /* turno do sistema (ou so o comeco da conversa) como o template escreve */
    for (int i = 0; i < h->n; i++) {
        if (i) buf_str(o, tf_end());
        buf_str(o, h->v[i].role == 'a' ? tf_asst() : h->v[i].role == 't' ? tf_tool() : tf_user());
        if (h->v[i].role == 'u') { size_t un; const char *u = dl_user_span(h->v[i].s, &un); buf_add(o, u, un); }      /* aparado quando o template apara, como no turno ao vivo */
        else buf_str(o, h->v[i].s);
    }
}
static int ah_count(const Model *m, const char *t) {
    Ids ids = {0};
    if (m->cfg.add_bos && m->cfg.bos >= 0) ids_push(&ids, m->cfg.bos);
    encode(&m->tk, t, &ids);
    const int n = ids.n; free(ids.ids); return n;
}
/* troca o corpo de cada resultado de ferramenta da mensagem por "[resultado de X omitido: N bytes]"; 1 se mudou */
static int ah_shrink_tool(AMsg *mg) {
    if (mg->role != 't') return 0;
    ru_clear();      /* resultados encolhidos: nenhuma chamada repetida reaproveita o que saiu (reuse.c) */
    Buf o = {0}; TrRes r; int ch = 0, k = 0;
    for (const char *p = mg->s; trn_next(&p, &r); k++) {
        if (!r.named || !strcmp(r.name, "Render")) { if (k) buf_str(&o, trn_join()); buf_add(&o, r.a, (size_t)(r.e - r.a)); continue; }      /* ja saiu; o da Render fica: diz qual imagem o pedido seguinte muda */
        char t[256];
        snprintf(t, sizeof t, "[resultado de %.100s omitido para economizar contexto: %zu bytes]", r.name, (size_t)(r.e - r.a));
        trn_put(&o, r.name, t, k == 0);
        ch++;
    }
    if (!ch) { free(o.p); return 0; }
    rd_forget_all();      /* resultados omitidos: nada do que o Read entregou vale mais */
    free(mg->s); mg->s = o.p;
    return 1;
}
/* encolhe o corpo de chamadas de ferramenta grandes (codigo de Write) numa mensagem do assistente ja executada */
static int ah_shrink_call(AMsg *mg);
/* quando compactar: a conta de quem aluga ou compra. Cada rodada com contexto grande custa um pouco mais (a leitura e a
   geracao ficam mais lentas por token de contexto); compactar custa reler o que fica (o DeltaNet nao volta atras). A divida
   soma o que o excesso ja custou; quando passa do preco de reler, compacta. Tarefa curta nunca chega la (simulacao das 24
   sessoes da prova: nao compactar e o melhor; ref/research/2026-11-22-context-engine.md). Limites: nunca antes de
   prefixo + CP_MIN, sempre acima de 60% do contexto. KATANA_CONTEXT_BASE=N troca por um limite fixo (para medir). */
#define CP_MIN 40000
#define CP_KEEP 24000           /* conversa que sobra depois de compactar, em tokens */
#define CP_P1 1.64e-6           /* segundos a mais por token lido, por token de contexto (ajuste das 24 sessoes, ate 9,5 mil) */
#define CP_G1 1.41e-6           /* idem, por token gerado */
#define CP_R 0.025              /* segundos por token relido */
static int g_cp_step;           /* 1: um passo do plano acabou de ser marcado (tasks.c): fronteira preferida, nao gatilho */
static int g_cp_phase;          /* indice no historico da primeira mensagem da etapa atual */
static int g_cp_floor;          /* depois de compactar (ou recusar), a proxima automatica so acima disto */
static double g_cp_debt;
static void cp_reset(void) { g_cp_step = g_cp_phase = g_cp_floor = 0; g_cp_debt = 0; }
static int cp_sys(Model *m, const char *sys) {
    static size_t ls = (size_t)-1; static unsigned long lh; static int lt;
    unsigned long h = 5381; for (const char *q = sys; *q; q++) h = h * 33 + (unsigned char)*q;
    if (strlen(sys) != ls || h != lh) { ls = strlen(sys); lh = h; lt = ah_count(m, sys); }
    return lt;
}
static int cp_hard(const Model *m) { return m->cfg.ctx * 60 / 100; }
/* depois de cada rodada: len = contexto agora, n_in lidos e n_out gerados nela */
static void cp_tick(int sys_tok, int len, int n_in, int n_out) {
    const int freed = len - sys_tok - CP_KEEP;
    if (freed > 0) g_cp_debt += (n_in * CP_P1 + n_out * CP_G1) * freed;
}
static int cp_due(int sys_tok, int hard, int len, int step) {
    const char *e = getenv("KATANA_CONTEXT_BASE");
    const int v = e ? atoi(e) : 0;
    if (len > hard) return 1;
    if (len <= g_cp_floor) return 0;
    if (v >= 1000) return len > sys_tok + v;
    return len > sys_tok + CP_MIN && g_cp_debt >= CP_R * CP_KEEP * (step ? 0.7 : 1.0);
}
static int ah_shrink_call(AMsg *mg) {
    if (mg->role != 'a') return 0;
    const char *K = tc_open(), *E = tc_close();
    int ch = 0;
    Buf o = {0};
    const char *q = mg->s;
    for (const char *a = strstr(q, K); a; a = strstr(q, K)) {
        const char *e = strstr(a, E);
        if (!e || (size_t)(e - a) < 1500 || strstr(a, "[... ")) { buf_add(&o, q, (size_t)(a - q) + strlen(K)); q = a + strlen(K); continue; }
        size_t keep = 300; while (keep && ((unsigned char)a[strlen(K) + keep] & 0xC0) == 0x80) keep--;
        buf_add(&o, q, (size_t)(a - q) + strlen(K) + keep);
        char t[128]; snprintf(t, sizeof t, "\n[... %zu bytes of this call omitted to save context; it was already executed ...]\n", (size_t)(e - a) - strlen(K) - keep);
        buf_str(&o, t);
        q = e; ch++;
    }
    if (!ch) { free(o.p); return 0; }
    buf_str(&o, q);
    free(mg->s); mg->s = o.p;
    return 1;
}
/* ---- camada 1b: o que sai do pedido atual sem usar o modelo ---- */
typedef struct { int msg; size_t a, e, b, be; char name[128], key[200]; int round, drop, newest, whole, note; size_t img; } AhRes;
#define AH_KEEP_ROUNDS 3        /* as ultimas rodadas ficam inteiras */
#define AH_SMALL 400            /* resultado menor que isto nao vale a pena tirar */
/* nome e assunto (arquivo, comando, padrao) da k-esima chamada da mensagem do assistente */
static int ah_call_key(const char *s, int k, char *name, size_t nc, char *key, size_t kc) {
    static const char *const P[] = { "file_path", "command", "pattern", "path", "url", "query", NULL };
    name[0] = key[0] = 0;
    const char *q = s;
    for (int i = 0; ; i++) {
        q = strstr(q, tc_open());
        if (!q) return 0;
        q += strlen(tc_open());
        if (i == k) break;
    }
    const char *e = strstr(q, tc_close()); if (!e) e = q + strlen(q);
    const char *f = strstr(q, "<function="), *j = strstr(q, "\"name\":");
    if (f && f < e) snprintf(name, nc, "%.*s", (int)strcspn(f + 10, ">\n"), f + 10);
    else if (j && j < e) { j += 7; while (*j == ' ') j++; if (*j == '"') snprintf(name, nc, "%.*s", (int)strcspn(j + 1, "\"\n"), j + 1); }
    for (int i = 0; P[i] && !key[0]; i++) {
        char t[48];
        snprintf(t, sizeof t, "<parameter=%s>", P[i]);
        const char *v = strstr(q, t);
        if (v && v < e) { v += strlen(t); while (*v == '\n') v++; const char *z = strstr(v, "\n</parameter>"), *z2 = strstr(v, "</parameter>"); if (!z || (z2 && z2 < z)) z = z2; if (z && z <= e) { const size_t n = (size_t)(z - v); snprintf(key, kc, "%.*s", (int)(n < kc - 1 ? n : kc - 1), v); } continue; }
        snprintf(t, sizeof t, "\"%s\":", P[i]);
        v = strstr(q, t);
        if (v && v < e) { v += strlen(t); while (*v == ' ') v++; if (*v == '"') { v++; size_t n = 0; while (v + n < e && v[n] && v[n] != '"') n += v[n] == '\\' && v[n + 1] ? 2 : 1; snprintf(key, kc, "%.*s", (int)(n < kc - 1 ? n : kc - 1), v); } }
    }
    for (char *c = key; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    size_t l = strlen(key); while (l && ((unsigned char)key[l - 1] & 0xC0) == 0x80) key[--l] = 0;      /* nao deixa meio caractere no fim */
    if (l && (unsigned char)key[l - 1] >= 0xC0) key[l - 1] = 0;
    return 1;
}
/* guarda um resultado que sai do contexto; o aviso no lugar dele da o caminho para o Read trazer de volta. 0600 em pasta
   0700: e o mesmo conteudo que ja esta nas sessoes gravadas. */
static int g_cp_seq; static char g_cp_dir[700];      /* fora da funcao: o gerador de curriculo zera os dois a cada conversa (pasta HOME propria) */
static int g_cp_pure;      /* 1: so o texto muda (ctx_trim_results): nada vai para o disco nem para as tabelas de leitura do laco */
static int cp_stash(const char *a, size_t n, char *path, size_t cap) {
    int *const seqp = &g_cp_seq; char *const dir = g_cp_dir; const size_t dirsz = sizeof g_cp_dir;
    path[0] = 0;
    if (g_cp_pure) return 0;
    if (!dir[0]) {
        const char *home = getenv("HOME");
        if (!home || !*home) return 0;
        char up[600]; snprintf(up, sizeof up, "%s/.katana", home); mkdir(up, 0700);
        snprintf(up, sizeof up, "%s/.katana/context", home); mkdir(up, 0700);
        DIR *d = opendir(up);                                        /* apaga o que tem mais de 7 dias */
        for (struct dirent *e; d && (e = readdir(d));) {
            char f[900]; struct stat st;
            if (e->d_name[0] == '.') continue;
            snprintf(f, sizeof f, "%s/%s", up, e->d_name);
            if (lstat(f, &st) || !S_ISDIR(st.st_mode) || time(NULL) - st.st_mtime < 7 * 86400) continue;
            DIR *d2 = opendir(f);
            for (struct dirent *e2; d2 && (e2 = readdir(d2));) if (e2->d_name[0] == 'r') { char g[1200]; snprintf(g, sizeof g, "%s/%s", f, e2->d_name); unlink(g); }
            if (d2) closedir(d2);
            rmdir(f);
        }
        if (d) closedir(d);
        snprintf(dir, dirsz, "%s/%ld-%d", up, (long)time(NULL), (int)getpid());
        if (mkdir(dir, 0700) != 0) { dir[0] = 0; return 0; }
    }
    snprintf(path, cap, "%s/r%d.txt", dir, ++*seqp);
    const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
    if (!f) { if (fd >= 0) close(fd); path[0] = 0; return 0; }
    const int ok = fwrite(a, 1, n, f) == n;
    if (fclose(f) != 0 || !ok) { unlink(path); path[0] = 0; return 0; }
    return 1;
}
/* tira resultados das mensagens [from, n) ate sobrarem no maximo `budget` bytes de resultados (os que tem de ficar ficam
   mesmo acima disso). As mensagens a partir de keep_from (etapa atual do plano) so entram na ultima volta. Ordem: leituras superadas por outra do mesmo arquivo, depois do mais velho ao mais novo, e por ultimo
   a leitura mais nova de cada arquivo. Devolve quantos sairam. */
/* nomes que o arquivo define (linha "  12<tab>def f(x):"), ate 500 bytes: os nomes exatos sao o que o modelo mais erra depois */
static void ah_outline(const char *a, const char *e, Buf *o) {
    static const char *const KW[] = { "def ", "class ", "async def ", "function ", "func ", "fn ", "pub fn ", "struct ", "enum ", "interface ", "type ", "export ", "static ", "typedef ", "public ", "#define ", "impl ", "trait ", "const ", "    def ", "  def ", NULL };
    size_t used = 0;
    for (const char *l = a; l < e;) {
        const char *z = memchr(l, '\n', (size_t)(e - l)); if (!z) z = e;
        const char *t = memchr(l, '\t', (size_t)(z - l));
        if (t && t - l <= 8) {
            t++;
            for (int i = 0; KW[i]; i++) if ((size_t)(z - t) > strlen(KW[i]) && !strncmp(t, KW[i], strlen(KW[i]))) {
                size_t n = (size_t)(z - t); if (n > 110) { n = 110; while (n && ((unsigned char)t[n] & 0xC0) == 0x80) n--; }
                if (used + n > 500) return;
                buf_str(o, used ? "\n" : "\nit defines:\n"); buf_add(o, t, n); used += n;
                break;
            }
        }
        l = z + 1;
    }
}
/* resultado da web que sai do contexto: ficam as linhas que mais casam com a busca (palavras de 4 ou mais letras do endereco ou da
   consulta; numero conta um pouco), ate AH_WEB_KEEP bytes, na ordem do texto; sem nenhuma que case, o comeco. Era o material que
   faltava depois: em 01/12 o Edit repetiu 8 vezes sem nada novo para escrever, em 24/11 a mesma busca rodou 16 vezes. */
#define AH_WEB_KEEP 600
static int ah_wch(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c >= 0x80; }
static int ah_has_ci(const char *s, size_t n, const char *w) {
    const size_t wl = strlen(w);
    for (size_t i = 0; i + wl <= n; i++) {
        size_t k = 0;
        while (k < wl) { unsigned char a = (unsigned char)s[i + k]; if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32); if (a != (unsigned char)w[k]) break; k++; }
        if (k == wl) return 1;
    }
    return 0;
}
static void ah_web_lines(const char *a, const char *e, const char *key, Buf *o) {
    static const char *const SKIP[] = { "http", "https", "www", "html", "htm", "php", "index", NULL };
    char w[16][32]; int nw = 0;
    for (const char *p = key; *p && nw < 16;) {
        while (*p && !ah_wch((unsigned char)*p)) p++;
        const char *s = p; while (*p && ah_wch((unsigned char)*p)) p++;
        const size_t n = (size_t)(p - s);
        if (n < 4 || n >= 32) continue;
        for (size_t k = 0; k < n; k++) { unsigned char c = (unsigned char)s[k]; w[nw][k] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c); }
        w[nw][n] = 0;
        int sk = 0; for (int k = 0; SKIP[k]; k++) if (!strcmp(w[nw], SKIP[k])) sk = 1;
        for (int k = 0; k < nw && !sk; k++) if (!strcmp(w[k], w[nw])) sk = 1;
        if (!sk) nw++;
    }
    enum { NL = 512 };
    static struct { const char *s; size_t n; int sc, pick; } ln[NL];
    int nl = 0;
    for (const char *l = a; l < e && nl < NL;) {
        const char *z = memchr(l, '\n', (size_t)(e - l)); if (!z) z = e;
        const char *s = l; while (s < z && (*s == ' ' || *s == '\t')) s++;
        size_t n = (size_t)(z - s); while (n && (s[n - 1] == ' ' || s[n - 1] == '\r')) n--;
        if (n >= 3) {
            if (n > 200) { n = 200; while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--; }
            int sc = 0;
            for (int k = 0; k < nw; k++) sc += 2 * ah_has_ci(s, n, w[k]);
            if (sc) for (size_t k = 0; k < n; k++) if (s[k] >= '0' && s[k] <= '9') { sc++; break; }
            ln[nl].s = s; ln[nl].n = n; ln[nl].sc = sc; ln[nl].pick = 0; nl++;
        }
        l = z + 1;
    }
    size_t used = 0;
    for (int got = 1; got;) {      /* a melhor que ainda cabe, de novo e de novo */
        got = 0; int b = -1;
        for (int i = 0; i < nl; i++) if (!ln[i].pick && ln[i].sc > 0 && used + ln[i].n + 1 <= AH_WEB_KEEP && (b < 0 || ln[i].sc > ln[b].sc)) b = i;
        if (b >= 0) { ln[b].pick = 1; used += ln[b].n + 1; got = 1; }
    }
    if (!used) for (int i = 0; i < nl && used + ln[i].n + 1 <= AH_WEB_KEEP * 2 / 3; i++) { ln[i].pick = 1; used += ln[i].n + 1; }
    if (!used) return;
    buf_str(o, "\nkept lines:");
    for (int i = 0; i < nl; i++) if (ln[i].pick) { buf_str(o, "\n"); buf_add(o, ln[i].s, ln[i].n); }
}
static int g_ah_first;      /* so contando: a primeira mensagem que mudaria */
/* first: mensagens antes dela nao mudam; passes: quantas voltas; left: so conta (nada muda) e devolve ali o que sobraria */
static int ah_mask_at(AHist *h, int from, size_t budget, int keep_from, int first, int passes, size_t *left) {
    static AhRes R[2048];
    int nr = 0, rounds = 0;
    size_t total = 0;
    for (int i = from; i < h->n; i++) {
        if (h->v[i].role != 't') continue;
        rounds++;
        int k = 0; TrRes tr;
        for (const char *p = h->v[i].s; nr < 2048 && trn_next(&p, &tr); k++) {
            if (!tr.named) continue;      /* ja saiu */
            const char *e = tr.e, *nm = tr.b;
            AhRes *r = &R[nr++];
            memset(r, 0, sizeof *r);
            r->msg = i; r->a = (size_t)(tr.a - h->v[i].s); r->e = (size_t)(e - h->v[i].s); r->round = rounds;
            r->b = (size_t)(tr.b - h->v[i].s); r->be = (size_t)(tr.be - h->v[i].s);
            char cn[128] = "";
            if (i > 0 && h->v[i - 1].role == 'a') ah_call_key(h->v[i - 1].s, k, cn, sizeof cn, r->key, sizeof r->key);
            snprintf(r->name, sizeof r->name, "%s", tr.name);
            if (cn[0] && strcmp(cn, r->name) != 0) r->key[0] = 0;      /* chamada e resultado nao casam: sem assunto */
            {   /* leitura inteira: comeca na linha 1 e nao avisa que e parte; nota de diferenca: depende da leitura inteira anterior */
                const char *bd = strchr(nm, '\n'), *pv = bd ? strstr(bd, "[PARTIAL view: ") : NULL;
                r->whole = bd && bd < e && strncmp(bd + 1, "     1\t", 7) == 0 && !(pv && pv < e);
                const char *n1 = bd ? strstr(bd, " since you read it") : NULL;
                r->note = bd && bd + 1 < e && bd[1] == '[' && n1 && n1 < e && n1 - bd < 4400;
            }
            r->img = vis_weight(h->v[i].s + r->a, h->v[i].s + r->e);      /* imagem: pouco texto, muitos tokens */
            total += r->e - r->a + r->img;
        }
    }
    for (int i = 0; i < nr; i++) {
        if (strcmp(R[i].name, "Read") != 0 || !R[i].key[0] || !R[i].whole) continue;
        R[i].newest = 1;                                 /* so outra leitura INTEIRA do mesmo arquivo supera esta */
        for (int j = i + 1; j < nr; j++) if (!strcmp(R[j].name, "Read") && R[j].whole && !strcmp(R[j].key, R[i].key)) { R[i].newest = 0; break; }
    }
    int out = 0;
    for (int pass = 0; pass < passes && total > budget; pass++)
        for (int i = 0; i < nr && total > budget; i++) {
            const size_t n = R[i].e - R[i].a + R[i].img;
            if (!strcmp(R[i].name, "Render")) continue;      /* pequeno, e e o que diz qual imagem o pedido seguinte muda */
            if (R[i].drop || n < AH_SMALL || R[i].msg < first || R[i].round > rounds - AH_KEEP_ROUNDS) continue;
            const int old = R[i].whole && R[i].key[0] && !R[i].newest;
            if (pass < 3 && keep_from > 0 && R[i].msg >= keep_from) continue;
            if (pass == 0 ? !old : pass == 1 ? R[i].newest : 0) continue;
            const size_t kept = 160 + (!strcmp(R[i].name, "WebSearch") || !strcmp(R[i].name, "WebFetch") ? AH_WEB_KEEP + 16 : 0);
            if (n <= kept + 200) continue;      /* tirar quase nao liberaria nada */
            R[i].drop = 1; total -= n - kept; out++;
            if (!g_cp_pure) {
                ru_forget(R[i].name, R[i].key);      /* o resultado saiu do contexto: a mesma chamada roda de novo (reuse.c) */
                if (!strcmp(R[i].name, "Read")) rd_forget_key(R[i].key);      /* o que esse Read entregou saiu do contexto: uma releitura entrega de novo */
            }
        }
    if (left) { *left = total; g_ah_first = h->n; for (int i = 0; i < nr; i++) if (R[i].drop) { g_ah_first = R[i].msg; break; } return out; }
    for (int i = 0; i < nr; i++) {                       /* saiu a leitura inteira: as notas "mudou/nao mudou" que apontam para ela saem junto */
        if (!R[i].drop || !R[i].newest) continue;
        for (int j = i + 1; j < nr; j++) if (!R[j].drop && R[j].note && !strcmp(R[j].key, R[i].key)) { R[j].drop = 1; out++; }
    }
    for (int i = nr - 1; i >= 0; i--) {                  /* de tras para a frente: os pedacos da mesma mensagem nao mudam de lugar */
        if (!R[i].drop) continue;
        AMsg *mg = &h->v[R[i].msg];
        Buf o = {0};
        Buf nb = {0};      /* o texto que fica no lugar */
        char t[1300], f[900];
        const char *in = strchr(mg->s + R[i].b, '\n'), *fim = NULL;
        for (const char *q = in; q && (q = strstr(q + 1, "\n[fim do resultado")) && q < mg->s + R[i].e;) fim = q;
        const int old = R[i].whole && R[i].key[0] && !R[i].newest;       /* superada por leitura mais nova: nao ha o que trazer de volta */
        if (!old && in && fim && fim > in) cp_stash(in + 1, (size_t)(fim - in - 1), f, sizeof f); else f[0] = 0;
        /* ferramenta web: o ponteiro "Read arquivo" foi cortado (seguido 0 de 14 vezes nas sessoes do dono: o modelo repetia a busca); o texto
           diz o que ele faz de fato, sem prometer o conteudo */
        const int web = !strcmp(R[i].name, "WebSearch") || !strcmp(R[i].name, "WebFetch");
        if (web) f[0] = 0;
        KNOTE(REMOVED, t, sizeof t, R[i].name, R[i].key[0] ? " " : "", R[i].key, R[i].e - R[i].a,
              old ? "a newer reading of this file is below" : web ? "the lines that matched the search are kept below; run it again, with a different query or page if you can, only if you need more of it" : !strcmp(R[i].name, "Read") || !f[0] ? "call it again if you need it" : "to see it again, Read ", !old && strcmp(R[i].name, "Read") && f[0] ? f : "", "");
        buf_str(&nb, t);
        if (!strcmp(R[i].name, "Bash")) {                /* o fim da saida de um comando costuma ser o que importa (erro, codigo) */
            const char *b = mg->s + R[i].b, *e = mg->s + R[i].be, *f = NULL;
            for (const char *q = strstr(b, "\n[fim do resultado"); q && q < e; q = strstr(q + 1, "\n[fim do resultado")) f = q;
            if (f) {
                const char *a = f - b > 240 ? f - 240 : b;
                while (a < f && ((unsigned char)*a & 0xC0) == 0x80) a++;
                const char *nl = memchr(a, '\n', (size_t)(f - a)); if (nl && nl + 1 < f) a = nl + 1;
                buf_str(&nb, "\nends with:\n"); buf_add(&nb, a, (size_t)(f - a));
            }
        }
        if (!strcmp(R[i].name, "Read") && !old && in && fim) ah_outline(in + 1, fim, &nb);
        if (web && in && fim) ah_web_lines(in + 1, fim, R[i].key, &nb);
        buf_add(&o, mg->s, R[i].a); trn_put(&o, R[i].name, nb.p, 1); buf_str(&o, mg->s + R[i].e);      /* as marcas em volta ficam como estavam */
        free(nb.p);
        free(mg->s); mg->s = o.p;
    }
    return out;
}
static int ah_mask(AHist *h, int from, size_t budget, int keep_from) { return ah_mask_at(h, from, budget, keep_from, 0, 4, NULL); }
/* A politica de corte de resultados, exposta para quem monta conversas fora do laco (importacao de sessoes para treino): tira os
   resultados de ferramenta mais velhos primeiro (leitura inteira superada por outra mais nova, depois o resto), nunca os das ultimas
   AH_KEEP_ROUNDS rodadas, ate sobrarem `budget` bytes de resultados; no lugar fica a nota KN_REMOVED com o fim da saida de um comando,
   os nomes que o arquivo lido define ou as linhas da web que casam com a busca. Sem efeito fora do texto (nada vai para o disco nem
   para as tabelas de leitura). Devolve quantos resultados sairam. */
static int ctx_trim_results(AHist *h, size_t budget) {
    g_cp_pure = 1;
    const int n = ah_mask_at(h, 0, budget, 0, 0, 4, NULL);
    g_cp_pure = 0;
    return n;
}
/* os arquivos mais recentes que o trabalho tocou (Read, Edit, Write), do mais novo para o mais velho: vao no resumo da compactacao,
   para o modelo saber onde estava sem reler a conversa. 1 se acrescentou algo */
static int cp_recent_files(const AHist *h, Buf *o) {
    char seen[8][200]; int ns = 0;
    for (int i = h->n - 1; i >= 0 && ns < 8; i--) {
        if (h->v[i].role != 'a') continue;
        char nm[48], key[200];
        for (int k = 0; ah_call_key(h->v[i].s, k, nm, sizeof nm, key, sizeof key) && ns < 8; k++) {
            if (!key[0] || (strcmp(nm, "Read") && strcmp(nm, "Edit") && strcmp(nm, "Write") && strcmp(nm, "NotebookEdit") && strcmp(nm, "CodeGen"))) continue;
            int dup = 0; for (int j = 0; j < ns; j++) if (!strcmp(seen[j], key)) dup = 1;
            if (!dup) snprintf(seen[ns++], sizeof seen[0], "%s", key);
        }
    }
    if (!ns) return 0;
    buf_str(o, "\n\n[Files used most recently, newest first]");
    for (int j = 0; j < ns; j++) { buf_str(o, "\n- "); buf_str(o, seen[j]); }
    return 1;
}
/* imagens das mensagens [0, upto) que o resumo vai tirar: as duas ultimas que o usuario mandou seguem inteiras (ele costuma
   voltar a elas: "e a cor do carro?"), as outras deixam o caminho, para o modelo reabrir com o Read. As que continuam na
   conversa (no pedido req ou nas mensagens a partir de upto) nao se repetem. */
#define CP_IMG_KEEP 2
static int cp_images(const AHist *h, int upto, const char *req, Buf *o) {
    struct { const char *mark, *line; int ll, user; } v[10];
    int n = 0, kept = 0;
    if (!vis_ready()) return 0;
    for (int i = upto - 1; i >= 0 && n < 10; i--) {
        if (h->v[i].role != 'u' && h->v[i].role != 't') continue;
        const char *s = h->v[i].s, *at[32]; int na = 0;
        for (const char *p = s; (p = strstr(p, VIS_TAG)) && na < 32; p++) if (vis_parse(p, strlen(p))) at[na++] = p;
        while (na-- > 0 && n < 10) {
            char mk[VIS_MARK_N + 1]; memcpy(mk, at[na], VIS_MARK_N); mk[VIS_MARK_N] = 0;
            int dup = req && strstr(req, mk);
            for (int j = 0; j < n && !dup; j++) dup = !memcmp(v[j].mark, mk, VIS_MARK_N);
            for (int j = upto; j < h->n && !dup; j++) dup = strstr(h->v[j].s, mk) != NULL;
            if (dup) continue;
            const char *l = at[na]; int ll = 0;      /* a linha "[image CAMINHO: ...]" logo antes da marca */
            if (l > s && l[-1] == '\n') { l--; while (l > s && l[-1] != '\n') l--; const char *q = strstr(l, "[image "); if (q && q < at[na]) { l = q; ll = (int)(at[na] - 1 - l); } }
            v[n].mark = at[na]; v[n].line = l; v[n].ll = ll; v[n++].user = h->v[i].role == 'u';
        }
    }
    int any = 0;
    for (int j = 0; j < n; j++) {
        const int keep = v[j].user && kept < CP_IMG_KEEP && vis_by_mark(v[j].mark) >= 0;
        if (!keep && !v[j].ll) continue;      /* sem caminho nao ha como reabrir */
        if (!any++) buf_str(o, "\n\n[Images from earlier in this conversation, newest first. One listed without its picture can be opened again with Read]");
        char t[1400];
        if (v[j].ll) { snprintf(t, sizeof t, "\n%.*s", v[j].ll < 1300 ? v[j].ll : 1300, v[j].line); buf_str(o, t); }
        if (keep) { snprintf(t, sizeof t, "\n%.*s", VIS_MARK_N, v[j].mark); buf_str(o, t); kept++; }
    }
    return any;
}
/* custo do sufixo: tudo depois do primeiro byte mudado e lido de novo, entao quem mexe so no que vem depois de uma foto do
   estado rele menos, mas tambem libera menos. Compara a ordem de sempre (0) com cada foto, entre resultados igualmente
   dispensaveis (superados ou velhos, fora da etapa atual: as duas primeiras voltas), pelo custo por rodada do ciclo:
   releitura dividida pelas rodadas que o espaco liberado rende, mais o custo de carregar o que ficou. So vale a foto que
   deixa a conversa em ate `limit` tokens (acima disso viria o resumo). n, target, limit em tokens; per: bytes por token;
   off e pos: byte e token de cada foto, da mais velha a mais nova. Devolve a primeira mensagem que pode mudar, ou 0. */
#define CP_ROUND 400.0      /* tokens que uma rodada acrescenta */
#define CP_HOLD 0.35e-3     /* s por rodada para cada token que fica no contexto */
static double cp_reread_s(double from, double to) { return 0.0136 * (to - from) + 0.4e-6 * (to * to - from * from); }
static int ah_cut_pick(AHist *h, const char *sys, int last_u, int tail, size_t bytes, int n, int target, int limit, double per, int sys_tok, int keep_from, const size_t *off, const int *pos, int ns) {
    if (ns < 1 || n <= target) return 0;
    const double over = (n - target) * per * 1.05;
    size_t *at = xalloc((size_t)h->n + 1, sizeof(size_t));       /* byte onde o conteudo da mensagem i pode comecar a mudar */
    Buf r = {0}; AHist pre = *h;
    for (int i = 0; i < h->n; i++) {
        pre.n = i; ah_render(&pre, sys, &r);
        at[i] = r.n;
        if (h->v[i].role == 'a') { const char *q = strstr(h->v[i].s, tc_open()); at[i] += strlen(tf_end()) + strlen(tf_asst()) + (q ? (size_t)(q - h->v[i].s) : strlen(h->v[i].s)); }
    }
    at[h->n] = r.n;
    free(r.p);
    int got = 0; double best = 1e30;
    for (int k = -1; k < ns; k++) {             /* -1: sem foto, as quatro voltas */
        int f = last_u + 1;
        while (k >= 0 && f < h->n && at[f] < off[k]) f++;
        if (f >= tail) break;                   /* foto nova demais: depois dela so ficam as ultimas rodadas */
        size_t freed = 0, left = 0;
        int e1 = h->n;
        for (int i = f; i < tail; i++)
            if (h->v[i].role == 'a') for (const char *a = strstr(h->v[i].s, tc_open()); a; a = strstr(a + 1, tc_open())) {
                const char *e = strstr(a, tc_close());
                if (e && e - a >= 1500 && !strstr(a, "[... ")) { freed += (size_t)(e - a) - 400; if (i < e1) e1 = i; }
            }
        const size_t need = over > freed ? (size_t)(over - freed) : 0;
        ah_mask_at(h, last_u, bytes > need ? bytes - need : 0, keep_from, k < 0 ? 0 : f, k < 0 ? 4 : 2, &left);
        if (g_ah_first < e1) e1 = g_ah_first;
        const double F = (freed + (bytes > left ? bytes - left : 0)) / per, T = n - F;
        if (F < 1 || (T > limit && k < 0)) { if (k < 0) break; continue; }      /* nem tudo basta: vem o resumo, que muda o comeco de qualquer jeito */
        if (T > limit) continue;
        int p0 = sys_tok;
        for (int x = 0; x < ns; x++) if (off[x] <= at[e1] && pos[x] > p0) p0 = pos[x];
        const double c = CP_ROUND * cp_reread_s(p0, T > p0 ? T : p0) / F + CP_HOLD * (n - F / 2);
        if (c < best * (k < 0 ? 1 : 0.98)) { best = c; got = k < 0 ? 0 : f; }
    }
    free(at);
    return got;
}
/* indice da primeira mensagem das ultimas AH_KEEP_ROUNDS rodadas (chamada 'a' e resultado 't'), depois de from */
static int ah_tail(const AHist *h, int from) {
    int r = 0, at = h->n;
    for (int i = h->n - 1; i > from; i--) if (h->v[i].role == 'a') { at = i; if (++r == AH_KEEP_ROUNDS) break; }
    return at;
}

/* acrescenta ate cap bytes de s em o, cortando numa fronteira de UTF-8 */
static void ah_cut(Buf *o, const char *s, size_t cap) {
    size_t n = strlen(s);
    if (n > cap) { n = cap; while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--; }
    buf_add(o, s, n);
    if (n < strlen(s)) buf_str(o, " [...]");
}
/* resume as mensagens [0, upto) com o proprio modelo (sem ferramentas, gulosa); devolve texto alocado ou NULL */
static char *ah_summary(Model *m, const AHist *h, int upto) {
    const Config *c = &m->cfg;
    const Tokenizer *tk = &m->tk;
    const int im_end = g_dlf.stop_answer;     /* fim da resposta, achado no template */
    Buf tx = {0};
    for (int i = 0; i < upto; i++) {
        const char *s = h->v[i].s;
        if (h->v[i].role == 'a') {          /* sem o raciocinio */
            const char *e = dl_after_think(s);
            if (e) s = e;
            while (*s == '\n') s++;
            buf_str(&tx, "Assistente: ");
        } else buf_str(&tx, h->v[i].role == 't' ? "Resultados de ferramenta: " : "Usuario: ");
        ah_cut(&tx, s, h->v[i].role == 't' ? 1500 : 4000);
        buf_str(&tx, "\n\n");
    }
    if (!tx.p) return NULL;
    /* a transcricao precisa caber (cerca de 3 bytes por token): comeco e, principalmente, o fim */
    const long room = ((long)c->ctx - 900) * 3;
    if (room < 2000) { free(tx.p); return NULL; }
    if ((long)tx.n > room) {
        size_t a = (size_t)room / 4, b = (size_t)room - a;
        while (a && ((unsigned char)tx.p[a] & 0xC0) == 0x80) a--;
        size_t bs = tx.n - b;
        while (bs < tx.n && ((unsigned char)tx.p[bs] & 0xC0) == 0x80) bs++;
        Buf t2 = {0};
        buf_add(&t2, tx.p, a); buf_str(&t2, "\n[...]\n"); buf_add(&t2, tx.p + bs, tx.n - bs);
        free(tx.p); tx = t2;
    }
    Buf pu = {0};
    buf_str(&pu, "Resuma a conversa abaixo em no maximo 15 linhas, no idioma da conversa: o que o usuario quer, fatos e decisoes, "
                 "arquivos, comandos e ferramentas usados com os resultados importantes, e o que ainda falta fazer. Nao invente nada.\n\n<conversa>\n");
    buf_str(&pu, tx.p); free(tx.p);
    buf_str(&pu, "</conversa>");
    Buf pr = {0};
    { char *f = dl_first_off("Voce resume conversas de forma fiel e curta.", pu.p); buf_str(&pr, f ? f : ""); free(f); free(pu.p); }      /* pedido de resumo no formato do modelo, sem raciocinio */
    Ids ids = {0};
    if (c->add_bos && c->bos >= 0) ids_push(&ids, c->bos);
    encode(tk, pr.p, &ids);
    free(pr.p);
    if (ids.n + 64 >= c->ctx) { free(ids.ids); return NULL; }
    float *lg = forward_seq(m, ids.ids, ids.n, 0, 1);
    int pos = ids.n;
    free(ids.ids);
    Buf out = {0};
    char tmp[256];
    SmpSide sd; smp_side_begin(&sd);                 /* guarda de laco, sem tocar no historico da conversa */
    for (int g = 0; g < 500 && pos < c->ctx - 1 && !g_stop; g++) {
        const int t = smp_side_greedy(lg, c->vocab);
        if (t == c->eos || t == im_end || (tk->toktype && tk->toktype[t] == 3)) break;
        const size_t tl = tok_append(tk, t, tmp, 0, sizeof tmp - 1);
        buf_add(&out, tmp, tl);
        lg = forward(m, t, pos++, 1);
    }
    smp_side_end(&sd);
    if (!out.p) return NULL;
    char *s = out.p; while (*s == '\n' || *s == ' ') s++;
    size_t l = strlen(s); while (l && (s[l - 1] == '\n' || s[l - 1] == ' ')) l--;
    if (!l) { free(out.p); return NULL; }
    char *r = xalloc(l + 1, 1); memcpy(r, s, l); r[l] = 0;
    free(out.p);
    return r;
}
/* resumo "ao vivo": em vez de reler a conversa inteira num prompt novo (caro: o texto todo passa de novo pelo modelo),
 * aproveita o cache KV que ja guarda a conversa. Processa so o texto pendente (resultado da ultima ferramenta) com um
 * pedido de resumo no fim e gera o resumo dali. O cache fica sujo com esse pedido; quem chama recalcula em seguida.
 * Resultados num turno do usuario (Qwen3.6): o pedido vai no fim da mensagem pendente. Resultados num turno proprio (Qwen4,
 * GLM): esse turno fecha e o pedido vai num turno do usuario. Gemma 4: os resultados
 * ficam dentro do turno do modelo, entao o turno fecha e o pedido vai num turno do usuario (o template do modelo
 * aceita turno do modelo que termina em resposta de ferramenta seguido de turno do usuario); se o pendente ja e um
 * turno do usuario, o pedido entra nele. Sem pendente (/compact): o pedido e um turno novo do usuario. O resumo sai
 * sem raciocinio (canal de pensamento vazio). KATANA_COMPACT_LIVE=0 desliga (volta ao resumo num prompt novo).
 * Devolve texto alocado ou NULL (sem espaco, modelo chamou ferramenta, resposta vazia). */
#define CP_NOTE KNF_COMPACT      /* o texto mora em agent/knote.c (KN_COMPACT); e concatenado em literais abaixo, por isso a macro e nao a chamada */
static int cp_live_on(void) { const char *e = getenv("KATANA_COMPACT_LIVE"); return !(e && atoi(e) == 0); }
static char *ah_summary_live(Model *m, int pos, const char *pending) {
    const Config *c = &m->cfg;
    const Tokenizer *tk = &m->tk;
    const int im_end = g_dlf.stop_answer;     /* fim da resposta, achado no template */
    const int tcall = map_get(&tk->vocab, tc_open(), (int)strlen(tc_open()));
    Buf pr = {0};
    if (g_ah_g4) {
        const char *TH = g_dlf.res_after ? g_dlf.res_after : "";
        char MO[64]; snprintf(MO, sizeof MO, "%s%s", tf_end(), tf_asst());
        const char *cut = NULL;
        for (const char *q = strstr(pending, MO); q; q = strstr(q + 1, MO)) cut = q;      /* o pendente e um turno do usuario */
        if (cut) { buf_add(&pr, pending, (size_t)(cut - pending)); buf_str(&pr, "\n\n" CP_NOTE); buf_str(&pr, tf_end()); }
        else {          /* resultados de ferramenta (ou nada): fecha o turno do modelo; tira o canal de pensamento ja aberto */
            size_t n = strlen(pending);
            const size_t thl = strlen(TH);
            if (thl && n >= thl && !strcmp(pending + n - thl, TH)) n -= thl;
            buf_add(&pr, pending, n);
            buf_str(&pr, tf_end()); buf_str(&pr, tf_user()); buf_str(&pr, CP_NOTE); buf_str(&pr, tf_end());
        }
        buf_str(&pr, tf_asst()); buf_str(&pr, think_off());
    } else {
        char K[64]; snprintf(K, sizeof K, "%s%s", tf_end(), tf_asst());
        const char *cut = NULL;
        for (const char *q = strstr(pending, K); q; q = strstr(q + 1, K)) cut = q;      /* a abertura do turno do assistente, no fim */
        Buf th = {0}; buf_str(&th, tf_end()); buf_str(&th, tf_tool());      /* o pendente sao resultados num turno de papel proprio? */
        const int own = trn_own_role() && th.n && !strncmp(pending, th.p, th.n);
        free(th.p);
        if (cut) {
            buf_add(&pr, pending, (size_t)(cut - pending));
            if (own) { buf_str(&pr, tf_end()); buf_str(&pr, tf_user()); } else buf_str(&pr, "\n\n");
            buf_str(&pr, CP_NOTE);
        }
        else if (!*pending) { buf_str(&pr, tf_end()); buf_str(&pr, tf_user()); buf_str(&pr, CP_NOTE); }     /* /compact: turno novo */
        else return NULL;
        buf_str(&pr, K);
        buf_str(&pr, think_off());
    }
    if (getenv("KATANA_COMPACT_DUMP")) { FILE *df = fopen(getenv("KATANA_COMPACT_DUMP"), "ab"); if (df) { fputs(pr.p, df); fputs("\n=====\n", df); fclose(df); } }   /* teste */
    Ids ids = {0};
    encode(tk, pr.p, &ids);
    free(pr.p);
    if (pos + ids.n + 700 >= c->ctx) { free(ids.ids); return NULL; }
    float *lg = forward_seq(m, ids.ids, ids.n, pos, 1);
    pos += ids.n;
    free(ids.ids);
    Buf out = {0};
    char tmp[256];
    int called = 0;
    SmpSide sd; smp_side_begin(&sd);                 /* guarda de laco, sem tocar no historico da conversa */
    for (int g = 0; g < 600 && pos < c->ctx - 1 && !g_stop; g++) {
        const int t = smp_side_greedy(lg, c->vocab);
        if (tcall >= 0 && t == tcall) { called = 1; break; }      /* a abertura de chamada nao e token de controle; o resumo nao pode chamar */
        if (t == c->eos || t == im_end || (tk->toktype && tk->toktype[t] == 3)) break;
        const size_t tl = tok_append(tk, t, tmp, 0, sizeof tmp - 1);
        buf_add(&out, tmp, tl);
        lg = forward(m, t, pos++, 1);
    }
    smp_side_end(&sd);
    if (!out.p) return NULL;
    char *sp = out.p; while (*sp == '\n' || *sp == ' ') sp++;
    size_t l = strlen(sp); while (l && (sp[l - 1] == '\n' || sp[l - 1] == ' ')) l--;
    const char *co, *cc;
    if (called || l < 40 || tc_first(sp, &co, &cc)) { free(out.p); return NULL; }
    char *r = xalloc(l + 1, 1); memcpy(r, sp, l); r[l] = 0;
    free(out.p);
    return r;
}
#define CP_SUM_HEAD "[Summary of the conversation so far, written by you to save context; the older messages were removed]\n"
#define CP_REQ_HEAD "\n\n[The user's current request, still in progress. Continue from the summary and do not redo what is done]\n"
static int g_cp_summed;     /* a compactacao escreveu um resumo (o laco reemite a linha `next` e anota no estado do trabalho: rz_after_compact)  */
static int rz_capsule(Buf *o);      /* resume_note.c: o estado do trabalho, a parte estavel, dentro do resumo */
static int g_cp_nolive;    /* 1: o cache KV da conversa nao e confiavel (subagente nao devolveu): sem resumo ao vivo */

static int g_cp_reread, g_cp_from;      /* ultima compactacao: tokens relidos e a posicao de onde recomecou */
/* compacta o historico e recalcula o cache com historico + pending (texto do turno atual ainda fora do cache,
   que comeca pelo fecho da mensagem anterior). force: resume mesmo abaixo do alvo. Devolve o novo pos e os
   logits do fim em *lg_out, ou -1 se nem compactado cabe. */
static int agent_compact(Model *m, AHist *h, const char *sys, const char *pending, int before, int force, float **lg_out) {
    const Config *c = &m->cfg;
    const int hard = cp_hard(m), sys_tok = cp_sys(m, sys);
    const int target = sys_tok + CP_KEEP < hard ? sys_tok + CP_KEEP : hard;
    /* copia: se a compactacao quase nao encolher, nada muda */
    AHist keep = {0};
    if (!force && !g_cp_nolive) for (int i = 0; i < h->n; i++) ah_push(&keep, h->v[i].role, h->v[i].s, strlen(h->v[i].s));
    Buf r = {0};
    int last_u = -1;
    for (int i = h->n - 1; i >= 0; i--) if (h->v[i].role == 'u') { last_u = i; break; }
    if (last_u < 0) last_u = h->n;
    int shr = 0, summ = 0;
    if (g_ah_g4) for (int i = 0; i < last_u; i++) shr += ah_shrink_tool(&h->v[i]);          /* camada 1 (so Gemma; nos outros a 1b cobre a conversa toda e guarda em disco) */
    ah_render(h, sys, &r); buf_str(&r, pending);
    int n = ah_count(m, r.p);
    if (!force && !g_ah_g4 && n > target && last_u < h->n) {                    /* camada 1b */
        const int tail = ah_tail(h, last_u);
        size_t bytes = 0;
        for (int i = 0; i < h->n; i++) if (h->v[i].role == 't') { const size_t L = strlen(h->v[i].s); bytes += L + vis_weight(h->v[i].s, h->v[i].s + L); }
        const double per = n > 0 ? (double)r.n / n : 3.3;                       /* bytes por token desta conversa */
        const int keep = g_cp_phase > last_u ? g_cp_phase : 0;
        int idx[SNAP_MAX]; size_t off[SNAP_MAX]; long end;
        const int ns = snap_usable(m, r.p, idx, off, SNAP_MAX, &end);
        int spos[SNAP_MAX];
        for (int i = 0; i < ns; i++) spos[i] = g_sn.v[idx[i]].pos;
        const int trig = sys_tok + CP_MIN;
        const int first = ah_cut_pick(h, sys, last_u, tail, bytes, n, target, target + (trig - target) / 3, per, sys_tok, keep, off, spos, ns);
        for (int i = first > last_u ? first : 0; i < tail; i++) shr += ah_shrink_call(&h->v[i]);
        ah_render(h, sys, &r); buf_str(&r, pending);
        n = ah_count(m, r.p);
        if (n > target && first) {      /* so depois da foto: o comeco fica como esta no cache */
            const double over = (n - target) * per * 1.05;
            const int d = ah_mask_at(h, 0, (double)bytes > over ? (size_t)(bytes - over) : 0, keep, first, 2, NULL);
            if (d) { shr += d; ah_render(h, sys, &r); buf_str(&r, pending); n = ah_count(m, r.p); }
            bytes = 0; for (int i = 0; i < h->n; i++) if (h->v[i].role == 't') { const size_t L = strlen(h->v[i].s); bytes += L + vis_weight(h->v[i].s, h->v[i].s + L); }
        }
        if (n > target + (first ? (trig - target) / 3 : 0)) {
            const double over = (n - target) * per * 1.05;
            if (first) for (int i = 0; i < first; i++) shr += ah_shrink_call(&h->v[i]);
            const int d = ah_mask(h, 0, (double)bytes > over ? (size_t)(bytes - over) : 0, keep);
            if (d) { shr += d; ah_render(h, sys, &r); buf_str(&r, pending); n = ah_count(m, r.p); }
        }
    }
    /* /compact (force, sem texto pendente): resume a conversa inteira, inclusive o ultimo turno; no automatico o
       ultimo pedido do usuario e o que veio depois ficam como estao */
    const int upto = (force && !*pending) ? h->n : last_u;
    /* camada 2 ao vivo (automatico, ChatML e Gemma 4): o proprio modelo resume a conversa a partir do cache que ja existe;
       ficam o resumo, o pedido em andamento e a ultima chamada com o resultado pendente. Cobre o caso de um pedido so
       com dezenas de rodadas de ferramenta, em que nao ha turno antigo para resumir. */
    if (!force && cp_live_on() && !g_cp_nolive && n > hard && *pending && last_u < h->n && h->n - last_u >= 4 && h->v[h->n - 1].role == 'a') {
        fprintf(stderr, "%s[compactando: o modelo resume o trabalho feito ate aqui...]%s\n", CE(C_DIM), CE(C_RESET));
        if (getenv("KATANA_COMPACT_DUMP")) { FILE *df = fopen(getenv("KATANA_COMPACT_DUMP"), "ab"); if (df) { if (r.p) fwrite(r.p, 1, r.n - strlen(pending), df); fputs("\n=====req\n", df); fclose(df); } }   /* teste: o cache antes do pedido */
        char *sm = ah_summary_live(m, before, pending);
        if (sm) {
            const char *req = h->v[last_u].s, *rq = strstr(req, CP_REQ_HEAD);
            if (rq) req = rq + strlen(CP_REQ_HEAD);                 /* pedido original dentro de um resumo anterior */
            AHist nh = {0};
            Buf u = {0};
            buf_str(&u, CP_SUM_HEAD); buf_str(&u, sm); { Buf fx = {0}; if (facts_text(&fx)) { buf_str(&u, "\n\n"); buf_str(&u, fx.p); } free(fx.p); } if (g_todo[0]) { buf_str(&u, "\n\n[Your todo list]\n"); buf_str(&u, g_todo); } cp_recent_files(h, &u); cp_images(h, ah_tail(h, last_u), req, &u); rz_capsule(&u); buf_str(&u, CP_REQ_HEAD); buf_str(&u, req);
            fprintf(stderr, "%s[resumo]\n%s%s\n", CE(C_DIM), sm, CE(C_RESET));
            ah_push(&nh, 'u', u.p, u.n);
            /* as ultimas rodadas ficam inteiras: o resumo perde nomes e detalhes, e o modelo relia tudo */
            {   /* gemma4 com raciocinio: depois de um resultado o canal de pensamento ja vinha aberto no prompt; depois do
                   turno do usuario ele nao vem, entao a primeira fala guardada leva a abertura */
                const int t0 = ah_tail(h, last_u);
                for (int i = t0; i < h->n; i++) {
                    if (i == t0 && g_ah_g4 && g4_think() && h->v[i].role == 'a' && i >= 1 && h->v[i - 1].role == 't') {
                        Buf a = {0};
                        buf_str(&a, g_dlf.res_after); buf_str(&a, h->v[i].s);
                        ah_push(&nh, 'a', a.p, a.n);
                        free(a.p);
                    } else ah_push(&nh, h->v[i].role, h->v[i].s, strlen(h->v[i].s));
                }
            }
            ah_clear(h); free(h->v); *h = nh;
            free(u.p); free(sm);
            summ = 1; g_cp_summed = 1; g_cp_phase = 0;
            ah_render(h, sys, &r); buf_str(&r, pending);
            n = ah_count(m, r.p);
        }
    }
    if ((n > hard || force) && upto > 0 && !summ) {                            /* camada 2 */
        fprintf(stderr, "%s[compactando: resumindo %d mensagens...]%s\n", CE(C_DIM), upto, CE(C_RESET));
        /* /compact com o cache em dia: o modelo resume a partir do cache (um turno curto) em vez de reler a conversa */
        char *sm = force && !*pending && before > 0 && cp_live_on() && !g_cp_nolive ? ah_summary_live(m, before, "") : NULL;
        if (sm) fprintf(stderr, "%s[compactando: resumo feito a partir do cache]%s\n", CE(C_DIM), CE(C_RESET));
        if (!sm) sm = ah_summary(m, h, upto);
        if (sm) {
            AHist nh = {0};
            Buf u = {0};
            buf_str(&u, "[Resumo da conversa anterior, feito para economizar contexto]\n"); buf_str(&u, sm); { Buf fx = {0}; if (facts_text(&fx)) { buf_str(&u, "\n\n"); buf_str(&u, fx.p); } free(fx.p); } if (g_todo[0]) { buf_str(&u, "\n\n[Your todo list]\n"); buf_str(&u, g_todo); } cp_recent_files(h, &u); cp_images(h, upto, NULL, &u);
            rz_capsule(&u);
            fprintf(stderr, "%s[resumo]\n%s%s\n", CE(C_DIM), sm, CE(C_RESET));
            ah_push(&nh, 'u', u.p, u.n);
            ah_push(&nh, 'a', "Entendido. Sigo a partir do resumo.", 35);
            for (int i = upto; i < h->n; i++) ah_push(&nh, h->v[i].role, h->v[i].s, strlen(h->v[i].s));
            ah_clear(h); free(h->v); *h = nh;
            free(u.p); free(sm);
            summ = 1; g_cp_summed = 1; g_cp_phase = 0;
            ah_render(h, sys, &r); buf_str(&r, pending);
            n = ah_count(m, r.p);
        }
    }
    if (n + 64 >= hard) {                                                   /* camada 3: resultados e codigo do turno atual */
        int lt = -1;
        for (int i = h->n - 1; i >= 0; i--) if (h->v[i].role == 't') { lt = i; break; }
        for (int i = 0; i < h->n; i++) { if (i != lt || !*pending) shr += ah_shrink_tool(&h->v[i]); if (i < h->n - 1) shr += ah_shrink_call(&h->v[i]); }
        ah_render(h, sys, &r); buf_str(&r, pending);
        n = ah_count(m, r.p);
    }
    if (keep.n) {
        Buf r0 = {0};
        ah_render(&keep, sys, &r0); buf_str(&r0, pending);
        const int n0 = ah_count(m, r0.p), gain = n0 - n;
        free(r0.p);
        if (n0 + 64 < hard && gain < (n0 / 6 > 2000 ? n0 / 6 : 2000)) {      /* nao paga a releitura */
            ah_clear(h); free(h->v); *h = keep; free(r.p);
            g_cp_floor = n0 + 4000; g_cp_debt = 0;
            return -2;
        }
        ah_clear(&keep); free(keep.v);
    }
    rd_forget_all(); mod_reset(MODR_CONTEXT); rt_reset();
    g_rd_epoch++;       /* o que o modelo tinha lido pode ter saido: a proxima leitura do arquivo vai inteira */
    if (n + 64 >= c->ctx) { free(r.p); return -1; }
    Ids ids = {0};
    int np = snap_plan(m, r.p, &ids);           /* recomeca da copia do estado mais funda que repete o comeco do texto novo */
    const int snap = np;
    if (!np) {
        if (c->add_bos && c->bos >= 0) ids_push(&ids, c->bos);
        encode(&m->tk, r.p, &ids);
        np = pfx_prepare(m, &ids, sys);
    }
    free(r.p);
    g_cp_reread = ids.n - np; g_cp_from = np;
    *lg_out = forward_seq(m, ids.ids + np, ids.n - np, np, 1);
    const int after = ids.n;
    free(ids.ids);
    g_cp_floor = after + 4000; g_cp_debt = 0;
    fprintf(stderr, "%s[contexto compactado: %d -> %d tokens de %d (%d resultados de ferramenta encolhidos%s)]%s\n",
            CE(C_DIM), before, after, c->ctx, shr, summ ? ", turnos antigos resumidos" : "", CE(C_RESET));
    fprintf(stderr, "%s[releitura: %d tokens a partir da posicao %d (%s)]%s\n", CE(C_DIM), g_cp_reread, g_cp_from, snap ? "copia do estado" : np ? "prefixo de sistema" : "do zero", CE(C_RESET));
    if (getenv("KATANA_UI")) { printf("\x01" "COMPACT %d %d\n", before, after); fflush(stdout); }
    return after;
}


/* templates pequenos na forma dos modelos de trabalho, para os testes sem modelo (compacttest, calltest) */
static const char DL_TEST_QW[] =      /* Qwen3.6: |trim no usuario, <think> na resposta, resultados em blocos num turno do usuario */
    "{% for m in messages %}{% if m.role == 'system' %}<|im_start|>system\n{{ m.content | trim }}<|im_end|>\n"
    "{% elif m.role == 'user' %}<|im_start|>user\n{{ m.content | trim }}<|im_end|>\n"
    "{% elif m.role == 'assistant' %}<|im_start|>assistant\n<think>\n{{ m.reasoning_content }}\n</think>\n\n{{ m.content }}"
    "{% for tc in m.tool_calls %}{% if not loop.first %}{{ '\\n' }}{% elif m.content %}{{ '\\n\\n' }}{% endif %}<tool_call>\n<function={{ tc.function.name }}>\n"
    "{% for k, v in tc.function.arguments | items %}<parameter={{ k }}>\n{{ v }}\n</parameter>\n{% endfor %}</function>\n</tool_call>{% endfor %}<|im_end|>\n"
    "{% elif m.role == 'tool' %}{% if loop.first or messages[loop.index0 - 1].role != 'tool' %}<|im_start|>user{% endif %}{{ '\\n' }}<tool_response>\n{{ m.content }}\n</tool_response>"
    "{% if loop.last or messages[loop.index0 + 1].role != 'tool' %}<|im_end|>\n{% endif %}{% endif %}{% endfor %}"
    "{% if add_generation_prompt %}<|im_start|>assistant\n{% if enable_thinking is defined and not enable_thinking %}<think>\n\n</think>\n\n{% else %}<think>\n{% endif %}{% endif %}";
static const char DL_TEST_Q4[] =      /* Qwen4: um turno <|im_start|>tool por resultado; raciocinio e chamadas sem quebra de linha em volta */
    "<|im_start|>system\nReasoning effort is set to high.<|im_end|>\n"
    "{% for m in messages %}{% if m.role == 'assistant' %}<|im_start|>assistant\n<think>{{ m.reasoning_content }}</think>{{ m.content }}"
    "{% for tc in m.tool_calls %}<tool_call>\n<function={{ tc.function.name }}>\n{% for k, v in tc.function.arguments | items %}<parameter={{ k }}>\n{{ v }}\n</parameter>\n{% endfor %}</function>\n</tool_call>{% endfor %}<|im_end|>\n"
    "{% elif m.role == 'tool' %}<|im_start|>tool\n{{ m.content }}{{ '\\n' }}<|im_end|>\n"
    "{% else %}<|im_start|>{{ m.role }}\n{{ m.content }}<|im_end|>\n{% endif %}{% endfor %}"
    "{% if add_generation_prompt %}<|im_start|>assistant\n<think>{% if enable_thinking is defined and not enable_thinking %}</think>{% endif %}{% endif %}";

/* katana compacttest: confere a camada 1b sem modelo, na forma neutra e nas dos templates acima */
static int compact_test_form(const char *form) {
    int bad = 0, n = 0;
#define CK(c, t) do { n++; if (!(c)) { bad++; printf("FAIL [%s] %s\n", form, t); } } while (0)
    AHist h = {0};
    char big[3000]; memset(big, 'x', sizeof big); big[2999] = 0;
    Buf b = {0};
    ah_push(&h, 'u', "pedido", 6);
    Buf okr = {0}; trn_result(&okr, "Bash", "ok", NULL, 1);
    const char *call[7] = { "<tool_call>\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n</function>\n</tool_call>",
        "<tool_call>\n{\"name\": \"Read\", \"arguments\": {\"file_path\": \"b.c\"}}\n</tool_call>",
        "<tool_call>\n<function=Bash>\n<parameter=command>\nmake\ntest\n</parameter>\n</function>\n</tool_call>",
        "<tool_call>\n<function=Read>\n<parameter=file_path>\na.c\n</parameter>\n</function>\n</tool_call>",
        "<tool_call>\n<function=Grep>\n<parameter=pattern>\nfoo\n</parameter>\n</function>\n</tool_call>",
        "<tool_call>\n<function=Read>\n<parameter=file_path>\nc.c\n</parameter>\n</function>\n</tool_call>",
        "<tool_call>\n<function=Bash>\n<parameter=command>\nls\n</parameter>\n</function>\n</tool_call>" };
    const char *nm[7] = { "Read", "Read", "Bash", "Read", "Grep", "Read", "Bash" };
    for (int i = 0; i < 7; i++) {
        ah_push(&h, 'a', call[i], strlen(call[i]));
        buf_clear(&b);
        char t[200];
        Buf w = {0};
        snprintf(t, sizeof t, "%sR%d ", strcmp(nm[i], "Read") ? "" : "     1\t", i);
        buf_str(&w, t); buf_str(&w, big); if (i == 2) buf_str(&w, "\nerror: line 7\nexit 2");
        trn_result(&b, nm[i], w.p, NULL, 1); free(w.p);
        ah_push(&h, 't', b.p, b.n);
    }
#define T(i) (h.v[2 + 2 * (i)].s)
    CK(ah_mask(&h, 0, 1u << 20, 0) == 0, "cabe: nada sai");
    {   /* custo do sufixo: fotos antes do resultado 1 e antes do resultado 3 (mensagens 4 e 8); rodadas 4 a 6 ficam (a partir da 9) */
        size_t off[2] = { 0, 0 }, by = 0; Buf r = {0}; AHist pre = h;
        pre.n = 4; ah_render(&pre, "", &r); off[0] = r.n; pre.n = 8; ah_render(&pre, "", &r); off[1] = r.n;
        for (int i = 0; i < h.n; i++) if (h.v[i].role == 't') by += strlen(h.v[i].s);
        const int tail = ah_tail(&h, 0);
        int pos[2]; const double per = 3.0;
        const int nt = (int)(by / 3) + 800; pos[0] = (int)(off[0] / 3); pos[1] = (int)(off[1] / 3);
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 700, nt - 300, per, 10, 0, off, pos, 0) == 0, "sem foto: a ordem de sempre");
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 700, nt - 300, per, 10, 0, off, pos, 1) == 4, "depois da foto ha o bastante: so mexe ali");
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 700, nt - 300, per, 10, 0, off, pos, 2) == 4, "a foto mais nova so deixa a leitura mais nova de um arquivo: vale a anterior");
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 700, nt - 2000, per, 10, 0, off, pos, 2) == 0, "nem tudo chega ao limite: vem o resumo, sem corte");
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 3000, nt - 1000, per, 10, 0, off, pos, 2) == 0, "depois da foto nao chega ao limite: sem corte");
        CK(ah_cut_pick(&h, "", 0, tail, by, nt, nt - 700, nt - 300, per, 10, 4, off, pos, 2) == 0, "a etapa atual nao e sacrificada pela foto");
        size_t left = 0;
        CK(ah_mask_at(&h, 0, by - 2000, 0, 4, 2, &left) == 1 && left < by && strstr(T(0), "R0 ") && strstr(T(2), "R2 "), "so contar nao muda nada");
        AHist e = {0}; for (int i = 0; i < h.n; i++) ah_push(&e, h.v[i].role, h.v[i].s, strlen(h.v[i].s));
        CK(ah_mask_at(&e, 0, by - 2000, 0, 4, 2, NULL) == 1 && !strcmp(e.v[2].s, T(0)) && strstr(e.v[6].s, "Bash make test was removed"), "com o corte, o que vem antes fica byte a byte");
        ah_clear(&e); free(e.v); free(r.p);
        /* a politica exposta para a importacao: mesmo corte, sem disco; as ultimas rodadas ficam */
        AHist f = {0}; for (int i = 0; i < h.n; i++) ah_push(&f, h.v[i].role, h.v[i].s, strlen(h.v[i].s));
        const int seq0 = g_cp_seq;
        const int cut = ctx_trim_results(&f, 4000);
        CK(cut >= 1 && g_cp_seq == seq0 && strstr(f.v[2].s, "was removed to save context") && strstr(f.v[f.n - 1].s, "R6 "), "ctx_trim_results: tira os velhos, nada no disco, a ultima rodada fica");
        CK(!strstr(f.v[6].s, "to see it again, Read"), "ctx_trim_results: sem caminho de arquivo guardado");
        Buf rf = {0};
        CK(cp_recent_files(&h, &rf) && strstr(rf.p, "- c.c\n- a.c\n- b.c"), "resumo: arquivos mais recentes primeiro, sem repetir");
        free(rf.p); ah_clear(&f); free(f.v);
    }
    CK(ah_mask(&h, 0, 19200, 0) == 1 && strstr(T(0), "result of Read a.c was removed"), "a leitura superada sai primeiro");
    CK(strstr(T(0), "newer reading") != NULL, "superada: nao manda trazer de volta");
    CK(strstr(T(3), "R3 ") != NULL, "a leitura mais nova do mesmo arquivo fica");
    CK(ah_mask(&h, 0, 16500, 0) == 1 && strstr(T(2), "result of Bash make test was removed") && strstr(T(2), "error: line 7\nexit 2"), "depois a saida velha, com o fim dela");
    { const char *q = strstr(T(2), "Read "); while (q && !fs_is_abs(q + 5)) q = strstr(q + 5, "Read ");
      char f[900] = "", got[64] = ""; if (q) snprintf(f, sizeof f, "%.*s", (int)strcspn(q + 5, "]\n"), q + 5);
      FILE *fp = f[0] ? fopen(f, "rb") : NULL; struct stat st;
      if (fp) { got[fread(got, 1, 60, fp)] = 0; fclose(fp); }
      CK(strncmp(got, "R2 ", 3) == 0, "a saida que saiu volta inteira pelo Read do arquivo guardado");
#ifdef _WIN32
      CK(f[0] && stat(f, &st) == 0, "arquivo guardado existe"); }      /* a pasta do usuario ja e so dele: nao ha modo 0600 */
#else
      CK(f[0] && stat(f, &st) == 0 && (st.st_mode & 0777) == 0600, "arquivo guardado so para o dono"); }
#endif
    { AHist e = {0}; for (int i = 0; i < h.n; i++) ah_push(&e, h.v[i].role, h.v[i].s, strlen(h.v[i].s));
      ah_mask(&e, 0, 13700, 8); CK(strstr(e.v[4].s, "R1 ") == NULL && strstr(e.v[8].s, "R3 ") != NULL, "a etapa atual do plano fica"); ah_clear(&e); free(e.v); }
    CK(strstr(T(1), "R1 ") != NULL, "a leitura unica de um arquivo fica enquanto da");
    CK(ah_mask(&h, 0, 100, 0) == 2 && strstr(T(1), "Read b.c") && strstr(T(3), "Read a.c"), "por ultimo as leituras mais novas fora das ultimas rodadas");
    CK(strstr(T(4), "R4 ") && strstr(T(5), "R5 ") && strstr(T(6), "R6 "), "as ultimas rodadas ficam mesmo acima do orcamento");
    CK(ah_mask(&h, 0, 100, 0) == 0, "de novo: nada mais a tirar");
    CK(ah_tail(&h, 0) == 9, "comeco das ultimas rodadas");
    for (int i = 0; i < 7; i++) { TrRes r; int c = 0; const char *p = T(i); const size_t L = strlen(T(i)), cl = strlen(trn_close()); while (trn_next(&p, &r)) c++; CK(c == 1 && !strncmp(T(i), trn_open(), strlen(trn_open())) && !strcmp(T(i) + L - cl, trn_close()), "bloco fechado"); }
    char two[9000]; snprintf(two, sizeof two, "%s\n%s", call[0], call[1]);
    AHist g = {0};
    ah_push(&g, 'u', "p", 1); ah_push(&g, 'a', two, strlen(two));
    {   Buf w = {0};
        snprintf(two, sizeof two, "AA %s", big); trn_result(&w, "Read", two, NULL, 1);
        snprintf(two, sizeof two, "BB %s", big); trn_result(&w, "Read", two, NULL, 0);
        ah_push(&g, 't', w.p, w.n); free(w.p); }
    for (int i = 0; i < 3; i++) { ah_push(&g, 'a', call[6], strlen(call[6])); ah_push(&g, 't', okr.p, okr.n); }
    CK(ah_mask(&g, 0, 4000, 0) == 1 && strstr(g.v[2].s, "Read a.c was removed") && strstr(g.v[2].s, "BB "), "duas respostas na mesma mensagem");
    {   /* os blocos continuam separados pelas marcas do template, tambem depois do encolhimento da camada 3 */
        TrRes r; const char *p = g.v[2].s; Buf w = {0};
        CK(trn_next(&p, &r) && !r.named && !strncmp(r.b, "[katana: the result of Read a.c", 31) && trn_next(&p, &r) && r.named && !strcmp(r.name, "Read") && !trn_next(&p, &r), "o que saiu e o que ficou: dois blocos");
        CK(ah_shrink_tool(&g.v[2]) && !strstr(g.v[2].s, "BB ") && !ah_shrink_tool(&g.v[2]), "camada 3: encolhe o que resta, uma vez so");
        buf_str(&w, trn_close()); buf_str(&w, trn_join()); buf_str(&w, trn_open());
        CK(strstr(g.v[2].s, w.p) && strstr(g.v[2].s, "[resultado de Read omitido"), "camada 3: a juncao entre os blocos fica");
        free(w.p);
        AMsg im = {0}; Buf x = {0}; trn_result(&x, "Render", "image 1", NULL, 1); im.role = 't'; im.s = strdup(x.p);
        CK(!ah_shrink_tool(&im) && !strcmp(im.s, x.p), "camada 3: o resultado da Render fica");
        trn_result(&x, "Read", "CC", NULL, 0); free(im.s); im.s = x.p;
        CK(ah_shrink_tool(&im) && strstr(im.s, "image 1") && !strstr(im.s, "CC") && strstr(im.s, "[resultado de Read omitido"), "camada 3: Render fica, o vizinho sai");
        free(im.s);
    }
    {   /* resultado da web que sai: ficam as linhas que casam com a busca */
        AHist wb = {0}; Buf w = {0};
        const char *wc = "<tool_call>\n<function=WebFetch>\n<parameter=url>\nhttps://loja.example/produtos/lipoland-tirzepatida-15mg/\n</parameter>\n</function>\n</tool_call>";
        ah_push(&wb, 'u', "p", 1); ah_push(&wb, 'a', wc, strlen(wc));
        for (int i = 0; i < 60; i++) buf_str(&w, "menu carrinho entrar cadastro rodape politica de privacidade\n");
        buf_str(&w, "Lipoland tirzepatida 15 mg: aplicar 1 vez por semana, subcutanea\n");
        for (int i = 0; i < 60; i++) buf_str(&w, "frete gratis nas compras acima de cem reais\n");
        w.p[--w.n] = 0;
        { Buf x = {0}; trn_result(&x, "WebFetch", w.p, NULL, 1); ah_push(&wb, 't', x.p, x.n); free(x.p); }
        for (int i = 0; i < 3; i++) { ah_push(&wb, 'a', call[6], strlen(call[6])); ah_push(&wb, 't', okr.p, okr.n); }
        CK(ah_mask(&wb, 0, 1000, 0) == 1 && strstr(wb.v[2].s, "was removed") && strstr(wb.v[2].s, "kept lines:\nLipoland tirzepatida 15 mg: aplicar 1 vez por semana") && !strstr(wb.v[2].s, "frete gratis"), "web: sai e deixa a linha que casa com a busca");
        CK(!strcmp(wb.v[2].s + strlen(wb.v[2].s) - strlen(trn_close()), trn_close()) && strlen(wb.v[2].s) < 1200, "web: o que fica e curto e fechado");
        ah_clear(&wb); free(wb.v); free(w.p);
    }
    {   /* leitura inteira + parcial + nota de diferenca do mesmo arquivo */
        AHist d = {0}; char w[4000];
#define DR(...) do { snprintf(w, sizeof w, __VA_ARGS__); Buf x = {0}; trn_result(&x, "Read", w, NULL, 1); ah_push(&d, 't', x.p, x.n); free(x.p); } while (0)
        const char *rc = "<tool_call>\n<function=Read>\n<parameter=file_path>\nz.c\n</parameter>\n</function>\n</tool_call>";
        ah_push(&d, 'u', "p", 1);
        ah_push(&d, 'a', rc, strlen(rc)); DR("     1\tWHOLE %s", big);
        ah_push(&d, 'a', rc, strlen(rc)); DR("    40\tPART %.600s\n[PARTIAL view: returned lines 40-50 of 90 total]", big);
        ah_push(&d, 'a', rc, strlen(rc)); DR("[z.c changed since you read it in this conversation; only the changed part is shown]\n     7\tNOTE");
#undef DR
        for (int i = 0; i < 3; i++) { ah_push(&d, 'a', call[6], strlen(call[6])); ah_push(&d, 't', okr.p, okr.n); }
        size_t dt = 0; for (int i = 0; i < d.n; i++) if (d.v[i].role == 't') dt += strlen(d.v[i].s);
        CK(ah_mask(&d, 0, dt - 200, 0) == 1 && strstr(d.v[2].s, "WHOLE") && strstr(d.v[4].s, "was removed"), "a unica copia inteira fica; a leitura parcial sai antes");
        CK(ah_mask(&d, 0, 100, 0) == 2 && strstr(d.v[2].s, "call it again") && !strstr(d.v[6].s, "NOTE"), "quando a inteira sai, a nota que aponta para ela sai junto");
        ah_clear(&d); free(d.v);
    }
    cp_reset(); setenv("KATANA_CONTEXT_BASE", "0", 1);
    CK(!cp_due(2400, 100000, 16000, 0), "divida: sem divida nao compacta");
    { int r = 0, len = 2400; while (r < 500 && !cp_due(2400, 100000, len, 0)) { len += 550; cp_tick(2400, len, 400, 150); r++; }
      CK(len > 2400 + CP_MIN && len < 100000, "divida: conversa longa compacta entre o minimo e 100 mil"); if (len <= 2400 + CP_MIN || len >= 100000) printf("  len %d\n", len); }
    cp_reset(); CK(cp_due(2400, 78000, 78001, 0), "acima de 60% do contexto sempre"); 
    unsetenv("KATANA_CONTEXT_BASE");
    facts_reset();
    facts_note("Read", "/p/a.c", NULL, "x"); facts_note("Edit", "/p/a.c", NULL, "The file"); facts_note("Edit", "/p/b.c", NULL, "error: no"); facts_note("Read", "/p/c.c", NULL, "x");
    facts_note("Bash", NULL, "make\ntest", "boom: line 7\nExit code 2");
    { Buf f = {0}; CK(facts_text(&f) && strstr(f.p, "files changed: /p/a.c (1)\n") && strstr(f.p, "files only read: /p/c.c\n") && !strstr(f.p, "/p/b.c"), "caderno: arquivos, e edicao que falhou fica fora");
      CK(strstr(f.p, "- `make test` -> exit 2") && strstr(f.p, "boom: line 7"), "caderno: comando e falha com o texto"); free(f.p); }
    facts_note("Bash", NULL, "make\ntest", "ok");
    { Buf f = {0}; facts_text(&f); CK(strstr(f.p, "- `make test` -> exit 0") && !strstr(f.p, "last failure"), "caderno: passou, a falha sai"); free(f.p); }
    for (int i = 0; i < 100; i++) { char fn[40]; snprintf(fn, sizeof fn, "/q/%d", i); facts_note(i < 5 ? "Write" : "Read", fn, NULL, "x"); }
    { Buf f = {0}; facts_text(&f); CK(strstr(f.p, "/p/a.c (1)") && strstr(f.p, "/q/4 (1)") && strstr(f.p, "/q/99"), "caderno cheio: mudados ficam, entram os lidos novos"); free(f.p); }
    facts_reset();
    if (mod_on("vision")) {   /* imagens no resumo: as duas ultimas do usuario seguem, as outras deixam o caminho, as que continuam na conversa nao se repetem */
        static VisImg im[4]; AHist q = {0}; Buf o = {0}; char t[4][400];
        const int on0 = g_vis.on, n0 = g_vis.n; VisImg *v0 = g_vis.v;
        g_vis.on = 1; g_vis.v = im; g_vis.n = 4;
        for (int i = 0; i < 4; i++) {
            memset(im[i].hex, 'a' + i, 32); im[i].nt = 100;
            char mk[80]; vis_mark(i, mk, sizeof mk);
            snprintf(t[i], sizeof t[i], "[image /f/%c.png: 9x9 pixels, 100 tokens]\n%s o que e?", 'a' + i, mk);
        }
        ah_push(&q, 'u', t[0], strlen(t[0])); ah_push(&q, 't', t[1], strlen(t[1])); ah_push(&q, 'u', t[2], strlen(t[2])); ah_push(&q, 'u', t[3], strlen(t[3]));
        CK(cp_images(&q, 3, NULL, &o) && strstr(o.p, "/f/c.png: 9x9 pixels, 100 tokens]\n" VIS_TAG "cccc") && strstr(o.p, "/f/a.png: 9x9 pixels, 100 tokens]\n" VIS_TAG "aaaa"), "resumo: as imagens do usuario seguem");
        CK(strstr(o.p, "/f/b.png") && !strstr(o.p, VIS_TAG "bbbb") && !strstr(o.p, "/f/d.png"), "resumo: a imagem de ferramenta deixa o caminho; a que fica na conversa nao se repete");
        buf_clear(&o);
        CK(cp_images(&q, 4, t[2], &o) && !strstr(o.p, "/f/c.png") && strstr(o.p, VIS_TAG "dddd"), "resumo: a imagem do pedido em andamento nao se repete");
        ah_clear(&q); free(q.v); free(o.p);
        g_vis.on = on0; g_vis.v = v0; g_vis.n = n0;
        char l[300] = "veja @image(/f/sol e mar.png) e @image(\"/f/foto (1).jpg\") agora";
        vis_strip_refs(l);
        CK(!strcmp(l, "veja [image sol e mar.png] e [image foto (1).jpg] agora"), "pedido sem os caminhos das imagens");
    }
    ah_clear(&h); free(h.v); ah_clear(&g); free(g.v); free(b.p); free(okr.p);
    printf("compacttest [%s]: %d checks, %d failures\n", form, n, bad);
    return bad != 0;
#undef T
#undef CK
}
static int compact_test(void) {
    int bad = compact_test_form("neutral");
    const char *const t[2] = {DL_TEST_QW, DL_TEST_Q4}, *const nm[2] = {"user turn", "tool turn"};
    for (int i = 0; i < 2; i++) {
        if (dl_form_init(t[i], NULL, "", "<|im_end|>")) bad += compact_test_form(nm[i]);
        else { bad++; printf("FAIL template %s: %s\n", nm[i], g_dlf.err); }
    }
    dl_form_free(); memset(&g_dlf, 0, sizeof g_dlf);
    return bad != 0;
}
