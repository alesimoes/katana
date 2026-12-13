/* ---------- cache de prefixo persistente ----------
 * O prompt de sistema do agente (com as ferramentas) tem 1.000-1.500 tokens e era processado a cada abertura.
 * Depois de processar esse prefixo, o estado do cache KV (e, em modelo com estado recorrente, m->ssm)
 * vai para <pasta do projeto>/.katana/cache/pfx-<chave>.kv (ou ~/.katana/cache); a chave e um hash do modelo, dos tokens do prefixo, do contexto
 * (KATANA_CTX) e do tipo do cache (CPU, Vulkan ou OpenCL; 16 ou 32 bits; qwen35moe na GPU inclui o layout do estado). Ao abrir, se a chave bate, o
 * estado e carregado em vez de recalculado. Na GPU os buffers do cache KV da placa sao lidos/gravados
 * como bytes crus (camadas na GPU) e o cache da CPU cobre as camadas restantes. Nao cobre: MLA
 * (deepseek2); nesse caso o prefixo e recalculado. KATANA_PFX=0 desliga. */
typedef struct { uint64_t magic, key; int32_t n, L, kvd, ctx, ngl, esz, backend, pad; uint64_t ssm_bytes; } PfxHdr;
#define PFX_MAGIC 0x3143505858464b4bULL
#define PFX_KEEP 8

static uint64_t pfx_hash(uint64_t h, const void *p, size_t n) {
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    return h;
}

/* camadas no cache da GPU, tamanho do elemento e backend (0 CPU, 1 Vulkan, 2 OpenCL, 3 qwen35moe com atencao na CPU, 4 qwen35moe com tudo na VRAM); 0 se nao cobre */
static int pfx_geom(const Model *m, int *ngl, int *esz, int *backend) {
    const Config *c = &m->cfg;
    if (m->ckv || !(m->kcache || m->kh)) return 0;
    *ngl = 0; *esz = m->kh ? 2 : 4; *backend = 0;      /* cache da CPU em fp16 (m->kh/m->vh, contexto longo): 2 bytes */
    if (vkg.on && !gpu.force_cpu) { *ngl = vkg.nl; *esz = vkg.kv16 ? 2 : 4; *backend = 1; }
    else if (gpu.n_gl > 0 && !gpu.force_cpu) { *ngl = gpu.n_gl; *esz = gpu.kv16 ? 2 : 4; *backend = 2; }
    /* qwen35moe no grafo Vulkan com a atencao na CPU: cache KV na RAM, estado do DeltaNet na VRAM (backend 3) */
    if (c->ssm_inner && *backend == 1 && vkq.on && vkq.cpuatt) { *ngl = 0; *esz = m->kh ? 2 : 4; *backend = 3; return 1; }
    /* qwen35moe no grafo Vulkan de contexto pequeno (atencao na GPU): cache KV das camadas de atencao na VRAM
       (so elas; as camadas DeltaNet nao tem KV) e estado do DeltaNet na VRAM (backend 4) */
    if (c->ssm_inner && *backend == 1 && vkq.on && !vkq.cpuatt) { *backend = 4; return 1; }
    if (c->ssm_inner && *backend != 0) return 0;
    if (c->g4 && *backend != 0) return 0;       /* gemma4: so o cache da CPU (anel por camada) */
    return 1;
}
/* bytes de K (ou de V) de uma camada para n posicoes no arquivo do prefixo. gemma4: geometria por camada e anel,
   guarda os primeiros min(n, kv_cap) enderecos do anel (se n passou da capacidade, o anel inteiro) */
static size_t pfx_lbytes(const Model *m, int l, int n, int ngl, int esz) {
    const Config *c = &m->cfg;
    const size_t kvd = (size_t)c->n_kv * c->hd;
    if (l < ngl) return m->layers[l].lin ? 0 : (size_t)n * kvd * (size_t)esz;      /* DeltaNet nao tem buffer de KV na GPU */
    if (m->layers[l].lin) return 0;             /* DeltaNet: sem cache KV */
    const size_t cs = m->kh ? 2 : 4;
    if (c->g4) {
        const Layer *Ly = &m->layers[l];
        const size_t np = (size_t)n < (size_t)Ly->kv_cap ? (size_t)n : (size_t)Ly->kv_cap;
        return np * (size_t)Ly->nkv_l * (size_t)Ly->hd_l * cs;
    }
    return (size_t)n * kvd * cs;
}

/* estado recorrente (DeltaNet): na RAM (m->ssm) ou, no backend 3, nos buffers da VRAM (anel da convolucao e S por camada) */
static uint64_t pfx_ssm_bytes(const Model *m, int n, int backend) {
    const Config *c = &m->cfg;
    if (!c->ssm_inner) return 0;
    if (backend == 3 || backend == 4) return (uint64_t)m->n_lin * ((size_t)4 * vkq.CH * 4 + (size_t)vkq.NV * c->ssm_state * c->ssm_state * 4);
    return (uint64_t)m->n_lin * dn_state_floats(c) * sizeof(float) + (c->q4e ? q4_state_bytes(m, n) : 0);
}
static int pfx_ssm_io(Model *m, FILE *f, int n, int backend, int dir) {      /* dir=1: do motor para o arquivo */
    const Config *c = &m->cfg;
    const uint64_t tot = pfx_ssm_bytes(m, n, backend);
    if (!tot) return 1;
    if (c->q4e) {       /* qwen4exp: DeltaNet e depois n-gramas, convolucao e indice da atencao esparsa */
        const size_t sb = (size_t)m->n_lin * dn_state_floats(c) * sizeof(float);
        if (dir) q4_state_home(m);
        if ((dir ? fwrite(m->ssm, 1, sb, f) : fread(m->ssm, 1, sb, f)) != sb) return 0;
        return q4_state_io(m, f, n, dir);
    }
    if (backend != 3 && backend != 4) return dir ? fwrite(m->ssm, 1, (size_t)tot, f) == tot : fread(m->ssm, 1, (size_t)tot, f) == tot;
    const size_t rb = (size_t)4 * vkq.CH * 4, sb = (size_t)vkq.NV * c->ssm_state * c->ssm_state * 4;
    char *buf = (char *)xalloc((rb > sb ? rb : sb) + 64, 1);
    int ok = 1;
    for (int li = 0; li < m->n_lin && ok; li++) {
        if (dir) ok = kvk_buf_read(vkq.dn.ring[li], 0, buf, rb) && fwrite(buf, 1, rb, f) == rb && kvk_buf_read(vkq.dn.st[li], 0, buf, sb) && fwrite(buf, 1, sb, f) == sb;
        else ok = fread(buf, 1, rb, f) == rb && kvk_buf_write(vkq.dn.ring[li], 0, buf, rb) && fread(buf, 1, sb, f) == sb && kvk_buf_write(vkq.dn.st[li], 0, buf, sb);
    }
    free(buf);
    return ok;
}

/* ajustes por variavel de ambiente que mudam os numeros do cache KV (quais especialistas,
   cache de especialistas consciente do roteamento, copia fria da arena, conta exata, estado do DeltaNet na GPU):
   entram na chave em ordem de nome, para um prefixo gravado com um ajuste nunca ser lido com outro */
static const char *const pfx_env_pre[] = { "KATANA_MOE_", "KATANA_EXPERT_", "KATANA_EXACT", "KATANA_CPU_KV", "KATANA_KV16", "KATANA_QN_", "KATANA_DENSE6" };
/* dentro desses prefixos, as que so mexem em leitura, previsao, perfil ou depuracao (nao mudam os numeros do KV) */
static const char *const pfx_env_skip[] = { "KATANA_EXPERT_IO=", "KATANA_EXPERT_DIRECT=", "KATANA_EXPERT_MMAP=", "KATANA_EXPERT_PFD=",
    "KATANA_EXPERT_PFN=", "KATANA_EXPERT_PRED=",
    "KATANA_QN_DBG=", "KATANA_QN_PROF=" };
static int pfx_env_cmp(const void *x, const void *y) { return strcmp(*(char *const *)x, *(char *const *)y); }
static uint64_t pfx_env_hash(uint64_t h) {
    extern char **environ;
    const char *v[256]; int n = 0;
    for (char **e = environ; e && *e && n < 256; e++) {
        if (strstr(*e, "_TRACE=") || strstr(*e, "_STATS=") || strstr(*e, "_PROF=")) continue;     /* so impressao */
        int skip = 0;
        for (size_t i = 0; i < sizeof pfx_env_skip / sizeof *pfx_env_skip && !skip; i++) skip = !strncmp(*e, pfx_env_skip[i], strlen(pfx_env_skip[i]));
        if (skip) continue;
        for (size_t i = 0; i < sizeof pfx_env_pre / sizeof *pfx_env_pre; i++)
            if (!strncmp(*e, pfx_env_pre[i], strlen(pfx_env_pre[i]))) { v[n++] = *e; break; }
    }
    qsort(v, (size_t)n, sizeof *v, pfx_env_cmp);
    for (int i = 0; i < n; i++) h = pfx_hash(h, v[i], strlen(v[i]) + 1);
    return h;
}

static uint64_t pfx_key(const Model *m, const int *ids, int n, int ngl, int esz, int backend) {
    const Config *c = &m->cfg;
    uint64_t h = 1469598103934665603ULL;
    const int32_t g[] = { c->dim, c->n_layers, c->n_heads, c->n_kv, c->hd, c->hidden, c->ctx, c->vocab, c->n_expert, ngl, esz, backend, n };
    h = pfx_hash(h, g, sizeof g);
    h = pfx_hash(h, c->arch, strlen(c->arch));
    if (backend == 3 || backend == 4) { const int32_t vq[] = { vkq.NV, vkq.CH, c->ssm_state, m->n_lin, vkq.cpuatt }; h = pfx_hash(h, vq, sizeof vq); }      /* layout do estado na VRAM */
    h = pfx_hash(h, &m->fsize, sizeof m->fsize);
    h = pfx_hash(h, &m->n_params, sizeof m->n_params);
    h = pfx_hash(h, &m->fid, sizeof m->fid);
    h = pfx_hash(h, m->rope_freq, sizeof(float) * (size_t)(c->hd / 2)); h = pfx_hash(h, &c->kq_mul, sizeof c->kq_mul); h = pfx_hash(h, &c->yarn_factor, sizeof c->yarn_factor);      /* KATANA_ROPE_SCALE */
    h = pfx_hash(h, m->out_norm, sizeof(float) * (size_t)(c->dim < 256 ? c->dim : 256));
    if (m->kh) { const int k16 = 1; h = pfx_hash(h, &k16, sizeof k16); }
    if (m->kq8) { const int k8 = 8; h = pfx_hash(h, &k8, sizeof k8); }
    h = pfx_env_hash(h);
    if (c->g4) for (int l = 0; l < c->n_layers; l++) {
        const int32_t gl[] = { m->layers[l].kv_cap, m->layers[l].nkv_l, m->layers[l].hd_l, m->layers[l].swa };
        h = pfx_hash(h, gl, sizeof gl);
    }
    h = g_vis.n ? vis_ids_hash(h, ids, n) : pfx_hash(h, ids, sizeof(int) * (size_t)n);      /* imagem: o conteudo, nao o id */
    return h;
}

/* onde fica o prefixo: na raiz com init que contem a pasta em que o katana roda (<raiz>/.katana/cache, com um .gitignore que ignora tudo), ou em
   ~/.katana/cache quando nao ha init (pasta sem init nunca ganha .katana), a pasta e a home ou nao aceita escrita. Leitura: a pasta do projeto primeiro, depois a home (os
   prefixos gravados na home continuam valendo). KATANA_CACHE_DIR manda em tudo. */
static int pfx_path(char *out, size_t cap, uint64_t key, int mk) {
    char home[700], hd1[800], hd2[900], d1[1500], d2[1600], cw[1100], fn[64];
    snprintf(fn, sizeof fn, "pfx-%016llx.kv", (unsigned long long)key);
    agent_home(home, sizeof home);
    const char *over = getenv("KATANA_CACHE_DIR");
    if (over && *over) { if (mk) MKDIR(over); snprintf(out, cap, "%s/%s", over, fn); return 1; }
    snprintf(hd1, sizeof hd1, "%s/.katana", home);
    snprintf(hd2, sizeof hd2, "%s/.katana/cache", home);
    char mr[1100];
    if (getcwd(cw, sizeof cw) && strcmp(cw, home) != 0 && strcmp(cw, "/") != 0 && index_marker_root(cw, mr, sizeof mr)) {      /* so dentro de uma raiz com init (roots.c) */
        snprintf(d1, sizeof d1, "%s/.katana", mr);
        snprintf(d2, sizeof d2, "%s/.katana/cache", mr);
        if (mk) {
            MKDIR(d1); MKDIR(d2);
            char gi[1700]; struct stat st;
            snprintf(gi, sizeof gi, "%s/.gitignore", d2);
            if (stat(d2, &st) == 0 && stat(gi, &st) != 0) { FILE *f = fopen(gi, "w"); if (f) { fputs("*\n", f); fclose(f); } }      /* o cache nao entra no git do projeto */
            if (access(d2, W_OK) == 0) { snprintf(out, cap, "%s/%s", d2, fn); return 1; }
        } else {
            snprintf(out, cap, "%s/%s", d2, fn);
            if (access(out, R_OK) == 0) return 1;
        }
    }
    if (mk) { MKDIR(hd1); MKDIR(hd2); }
    snprintf(out, cap, "%s/%s", hd2, fn);
    return 1;
}

/* le (dir=0) ou escreve (dir=1) o K ou V de uma camada: n posicoes; devolve 0 se falhar */
static int pfx_layer(Model *m, int l, int vv, int n, int ngl, int esz, int backend, void *buf, int dir) {
    const Config *c = &m->cfg;
    const size_t kvd = (size_t)c->n_kv * c->hd, ctx = c->ctx;
    if (l < ngl && m->layers[l].lin) return 1;      /* DeltaNet: nada no KV da GPU (o estado vai a parte) */
    if (l >= ngl) {
        const size_t cs = m->kh ? 2 : 4;        /* elemento do cache da CPU */
        if (c->g4) {                            /* gemma4: bytes por camada (anel) */
            const size_t gb = pfx_lbytes(m, l, n, ngl, esz);
            char *gp = m->kh ? (char *)((vv ? m->vh : m->kh) + m->layers[l].kv_off) : (char *)((vv ? m->vcache : m->kcache) + m->layers[l].kv_off);
            if (dir) memcpy(buf, gp, gb); else memcpy(gp, buf, gb);
            return 1;
        }
        if (m->layers[l].lin) { if (dir) memset(buf, 0, (size_t)n * kvd * cs); return 1; }   /* DeltaNet: sem cache KV */
        char *base = m->kh ? (char *)((vv ? m->vh : m->kh) + m->layers[l].kv_off) : (char *)((vv ? m->vcache : m->kcache) + m->layers[l].kv_off);
        if (dir) memcpy(buf, base, (size_t)n * kvd * cs); else memcpy(base, buf, (size_t)n * kvd * cs);
        return 1;
    }
    const size_t off = (size_t)l * ctx * kvd * (size_t)esz, bytes = (size_t)n * kvd * (size_t)esz;
    if (backend == 1 || backend == 4) {
        const KvkBuf b = vv ? vkg.vc[l] : vkg.kc[l];
        return dir ? kvk_buf_read(b, 0, buf, bytes) : kvk_buf_write(b, 0, buf, bytes);
    }
    clh b = vv ? gpu.bvc : gpu.bkc;
    if (dir) return cl.EnqueueReadBuffer(gpu.queue, b, 1, off, bytes, buf, 0, NULL, NULL) == 0;
    return cl.EnqueueWriteBuffer(gpu.queue, b, 1, off, bytes, buf, 0, NULL, NULL) == 0;
}

static int pfx_save(Model *m, uint64_t key, int n, int ngl, int esz, int backend) {
    spec_finish(m);        /* passada especulativa pendente fecha antes de mexer no estado */
    const Config *c = &m->cfg;
    const size_t kvd = (size_t)c->n_kv * c->hd;
    char path[1000], tmp[1040];
    pfx_path(path, sizeof path, key, 1);
    snprintf(tmp, sizeof tmp, "%s.%ld.tmp", path, (long)getpid());      /* duas sessoes podem gravar o mesmo prefixo ao mesmo tempo */
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    PfxHdr h; memset(&h, 0, sizeof h);
    h.magic = PFX_MAGIC; h.key = key; h.n = n; h.L = c->n_layers; h.kvd = (int32_t)kvd; h.ctx = c->ctx;
    h.ngl = ngl; h.esz = esz; h.backend = backend;
    h.ssm_bytes = pfx_ssm_bytes(m, n, backend);
    int ok = fwrite(&h, sizeof h, 1, f) == 1;
    size_t bmax = (size_t)n * kvd * 4;
    for (int l = 0; l < c->n_layers; l++) { const size_t b = pfx_lbytes(m, l, n, ngl, esz); if (b > bmax) bmax = b; }
    void *buf = xalloc(bmax + 64, 1);
    if (backend == 1 || backend == 3 || backend == 4) kvk_wait();
    if (backend == 2) cl.Finish(gpu.queue);
    for (int l = 0; l < c->n_layers && ok; l++)
        for (int vv = 0; vv < 2 && ok; vv++) {
            const size_t bytes = pfx_lbytes(m, l, n, ngl, esz);
            ok = pfx_layer(m, l, vv, n, ngl, esz, backend, buf, 1) && fwrite(buf, 1, bytes, f) == bytes;
        }
    if (ok && h.ssm_bytes) ok = pfx_ssm_io(m, f, n, backend, 1);
    free(buf);
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(tmp); return 0; }
    remove(path);
    if (rename(tmp, path) != 0) { remove(tmp); return 0; }
#ifndef _WIN32
    /* mantem so os PFX_KEEP prefixos mais recentes */
    char dir[900]; snprintf(dir, sizeof dir, "%s", path);
    char *sl = strrchr(dir, '/'); if (sl) *sl = 0;
    DIR *d = opendir(dir);
    if (d) {
        struct { char name[300]; long t; } e[256]; int ne = 0;
        struct dirent *de;
        while ((de = readdir(d)) && ne < 256) {
            if (strncmp(de->d_name, "pfx-", 4) != 0) continue;
            char fp[1300]; struct stat st;
            snprintf(fp, sizeof fp, "%s/%s", dir, de->d_name);
            if (stat(fp, &st) != 0) continue;
            snprintf(e[ne].name, sizeof e[ne].name, "%s", fp); e[ne].t = (long)st.st_mtime; ne++;
        }
        closedir(d);
        while (ne > PFX_KEEP) {
            int old = 0;
            for (int i = 1; i < ne; i++) if (e[i].t < e[old].t) old = i;
            remove(e[old].name);
            e[old] = e[--ne];
        }
    }
#endif
    return 1;
}

static int pfx_load(Model *m, uint64_t key, int n, int ngl, int esz, int backend) {
    spec_finish(m);        /* passada especulativa pendente fecha antes de mexer no estado */
    const Config *c = &m->cfg;
    const size_t kvd = (size_t)c->n_kv * c->hd;
    char path[1000];
    pfx_path(path, sizeof path, key, 0);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    kvt_load(NULL, 0);      /* as linhas e o estado vao mudar; quem chama diz os ids */
    PfxHdr h;
    int ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == PFX_MAGIC && h.key == key && h.n == n && h.L == c->n_layers &&
             h.kvd == (int32_t)kvd && h.ctx == c->ctx && h.ngl == ngl && h.esz == esz && h.backend == backend;
    const uint64_t ssm_bytes = pfx_ssm_bytes(m, n, backend);
    ok = ok && h.ssm_bytes == ssm_bytes;
    if (ok) {       /* confere o tamanho do arquivo antes de tocar no cache */
        size_t want = sizeof h + ssm_bytes;
        for (int l = 0; l < c->n_layers; l++) want += 2 * pfx_lbytes(m, l, n, ngl, esz);
        fseek(f, 0, SEEK_END);
        ok = (size_t)ftell(f) == want;
        fseek(f, (long)sizeof h, SEEK_SET);
    }
    size_t bmax = (size_t)n * kvd * 4;
    for (int l = 0; l < c->n_layers; l++) { const size_t b = pfx_lbytes(m, l, n, ngl, esz); if (b > bmax) bmax = b; }
    void *buf = ok ? xalloc(bmax + 64, 1) : NULL;
    for (int l = 0; l < c->n_layers && ok; l++)
        for (int vv = 0; vv < 2 && ok; vv++) {
            const size_t bytes = pfx_lbytes(m, l, n, ngl, esz);
            ok = fread(buf, 1, bytes, f) == bytes && pfx_layer(m, l, vv, n, ngl, esz, backend, buf, 0);
        }
    if (ok && ssm_bytes) { if (backend == 3 || backend == 4) kvk_wait(); ok = pfx_ssm_io(m, f, n, backend, 0); }
    free(buf);
    fclose(f);
    if (ok && backend == 2) cl.Finish(gpu.queue);
#ifndef _WIN32
    /* usado agora: a limpeza de pfx_save apaga o arquivo de data mais antiga, e a parte estavel (igual em qualquer pasta) e gravada
       uma vez so; sem renovar a data ela era a primeira a sair depois de PFX_KEEP prefixos novos, e o prompt inteiro era recalculado */
    if (ok) utimensat(AT_FDCWD, path, NULL, 0);
#endif
    return ok;
}

/* tokens do prefixo de sistema (com o BOS e as marcas do formato) e, em *stable, quantos deles formam a parte
 * estavel: o texto antes do bloco de ambiente, igual em qualquer pasta e em qualquer dia. O chamador libera p->ids. */
#define PFX_ENV_MARK "# Environment (where you are)"
static void pfx_tokens(Model *m, const char *sys, Ids *p, int *stable) {
    const Config *c = &m->cfg;
    static char ptext[40000];
    {   /* turno do sistema como o template do modelo o escreve */
        char *st = dl_sys(sys, NULL);
        if (!st) { fprintf(stderr, "[dialeto: o template de conversa nao renderizou o sistema: %s]\n", g_dlf.err); die("prefixo de sistema sem forma"); }
        snprintf(ptext, sizeof ptext, "%s", st); free(st);
    }
    if (c->add_bos && c->bos >= 0) ids_push(p, c->bos);
    encode(&m->tk, ptext, p);
    *stable = 0;
    char *mk = strstr(ptext, PFX_ENV_MARK);
    if (!mk) return;
    *mk = 0;
    Ids q = {0};
    if (c->add_bos && c->bos >= 0) ids_push(&q, c->bos);
    encode(&m->tk, ptext, &q);
    int k = 0;
    while (k < q.n && k < p->n && q.ids[k] == p->ids[k]) k++;      /* a fronteira pode juntar tokens: vale o prefixo comum */
    free(q.ids);
    if (k >= 256 && k < p->n) *stable = k;
}

/* poe no cache KV os n tokens do prefixo de sistema. Ordem: o prefixo inteiro do disco; senao a parte estavel do
 * disco (ou calculada e gravada) e so o resto calculado; grava o prefixo inteiro. Devolve 1 se veio inteiro do disco;
 * *calc = tokens calculados agora */
/* calcula ids[from..to) em pedacos, avisando a interface do andamento: PREP <tokens a calcular> <ja calculados>.
   total e done0 contam o trabalho todo desta preparacao (parte estavel + resto) */
static void pfx_run(Model *m, const int *ids, int from, int to, int total, int done0) {
    const int step = 256;
    const int ui = getenv("KATANA_UI") != NULL;
    const double t0 = now_sec();
    /* no console nao ha barra: sem estas linhas a primeira execucao numa pasta parece travada (o prefill leva dezenas de segundos) */
    if (!ui && total >= 512 && done0 == 0)
        fprintf(stderr, "[agent warm: computing the system prompt, %d tokens; only the first time for this folder, the next start loads it from disk]\n", total);
    for (int i = from; i < to; i += step) {
        const int nb = to - i < step ? to - i : step;
        if (ui) { printf("\x01" "PREP %d %d\n", total, done0 + (i - from)); fflush(stdout); }
        forward_seq(m, ids + i, nb, i, 0);
        const int done = done0 + (i - from) + nb;
        if (!ui && total >= 512 && done < total && ((i - from) / step) % 4 == 3) {
            const double el = now_sec() - t0, rate = el > 0 ? (double)(done - done0) / el : 0;
            if (rate > 1) fprintf(stderr, "[agent warm: %d of %d tokens, about %.0f s left]\n", done, total, (double)(total - done) / rate);
            else fprintf(stderr, "[agent warm: %d of %d tokens]\n", done, total);
        }
    }
}

static int pfx_fill(Model *m, const int *ids, int n, int stable, int ngl, int esz, int backend, int *calc, int *saved) {
    *calc = 0; *saved = 0;
    const uint64_t key = pfx_key(m, ids, n, ngl, esz, backend);
    if (pfx_load(m, key, n, ngl, esz, backend)) { vis_seq(m, ids, n, 0); kvt_load(ids, n); return 1; }
    int from = 0;
    if (stable >= 256 && stable < n) {
        const uint64_t ks = pfx_key(m, ids, stable, ngl, esz, backend);
        if (!pfx_load(m, ks, stable, ngl, esz, backend)) {
            pfx_run(m, ids, 0, stable, n, 0);
            pfx_save(m, ks, stable, ngl, esz, backend);
            *calc += stable;
        } else { vis_seq(m, ids, stable, 0); kvt_load(ids, stable); }
        from = stable;
    }
    pfx_run(m, ids, from, n, *calc ? n : n - from, *calc ? from : 0);
    *calc += n - from;
    *saved = pfx_save(m, key, n, ngl, esz, backend);
    return 0;
}

/* garante que as primeiras posicoes do cache KV guardam o prefixo de sistema do agente; devolve quantos tokens
 * do prompt completo (full) ja estao no cache (0 = nada aproveitado, processar tudo) */
static int pfx_prepare(Model *m, const Ids *full, const char *sys) {
    const char *e = getenv("KATANA_PFX");
    if (e && atoi(e) == 0) return 0;
    int ngl, esz, backend, stable, calc, saved;
    if (!pfx_geom(m, &ngl, &esz, &backend)) return 0;
    Ids p = {0};
    pfx_tokens(m, sys, &p, &stable);
    if (p.n < 32 || p.n >= full->n || memcmp(p.ids, full->ids, sizeof(int) * (size_t)p.n) != 0) { free(p.ids); return 0; }
    const int n = p.n;
    const double t0 = now_sec();
    if (pfx_fill(m, p.ids, n, stable, ngl, esz, backend, &calc, &saved))
        fprintf(stderr, "[prefixo do cache: %d tokens carregados em %.2f s]\n", n, now_sec() - t0);
    else
        fprintf(stderr, "[prefixo do cache: %d tokens (%d calculados, %d do disco) em %.2f s%s]\n", n, calc, n - calc, now_sec() - t0,
                saved ? ", gravados em .katana/cache da pasta" : " (nao foi possivel gravar)");
    free(p.ids);
    return n;
}

/* aquece o prefixo de sistema do agente ao iniciar, antes da primeira mensagem: carrega o KV gravado em disco
 * (milissegundos) ou calcula e grava. A parte estavel (regras e ferramentas) vale para qualquer pasta; so o bloco
 * de ambiente (pasta, data, memoria) e recalculado quando muda */
static void pfx_warm(Model *m, const char *sys) {
    es_preload_async();      /* o modelo de embeddings sobe numa linha propria enquanto o prompt e carregado (app/embsvc.c) */
    const Config *c = &m->cfg;
    const char *e = getenv("KATANA_PFX");
    if (e && atoi(e) == 0) return;
    int ngl, esz, backend, stable, calc, saved;
    if (!pfx_geom(m, &ngl, &esz, &backend)) return;
    Ids p = {0};
    pfx_tokens(m, sys, &p, &stable);
    if (p.n < 32 || p.n + 64 >= c->ctx) { free(p.ids); return; }
    const double t0 = now_sec();
    if (pfx_fill(m, p.ids, p.n, stable, ngl, esz, backend, &calc, &saved)) {
        if (!getenv("KATANA_UI")) fprintf(stderr, "[agent warm: system prompt (%d tokens) loaded from the cache in %.2f s]\n", p.n, now_sec() - t0);
    } else
        fprintf(stderr, "[agent warm: system prompt of %d tokens, %d computed and %d from the cache, in %.1f s%s]\n", p.n, calc, p.n - calc, now_sec() - t0,
                saved ? "" : " (could not save)");
    free(p.ids);
}
