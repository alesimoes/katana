/* ---------- gpu_suspend / gpu_resume: o agente solta a VRAM e a recompoe ----------
 * Quando o proprio agente chama a ferramenta Render, o subprocesso de imagem precisa da placa inteira (4 GB): o processo
 * do agente segurava ~3,6 GB e a imagem caia na CPU. gpu_suspend destroi o dispositivo Vulkan (kvk_shutdown: tudo o que o
 * motor tinha na VRAM some, inclusive o contexto do driver) e devolve os estaticos de GPU ao estado de antes da carga
 * (copiado em gpu_pristine_save, logo antes de gpu_setup); os pesos continuam no mmap do GGUF. gpu_resume roda gpu_setup de
 * novo (o mesmo caminho da carga) e devolve o calor dos especialistas (heat_apply), que repovoa as vagas. O contexto
 * (cache KV e estado do DeltaNet) do qwen35moe quem guarda e quem chama: pfx_save/pfx_load (tools/render.c), como o delegate.
 * qwen4exp (Qwen4): o contexto inteiro tem casa na RAM (cache KV da CPU, m->ssm, janela dos n-gramas, somas e chaves do
 * indice da atencao esparsa), a placa so guarda copias; gpu_suspend traz o estado para casa (q4_state_home) e nada vai ao
 * disco (gpu_ctx_in_ram). O espelho do cache KV e guardado byte a byte na RAM e devolvido na volta (as linhas que a placa
 * gravou podem diferir no ultimo bit das que a CPU guardou; sem a copia, a volta seria pela copia do cache da CPU, como
 * numa sessao retomada); o resto (estado do DeltaNet, janela, chaves) sobe de novo sozinho no primeiro token, pelo mesmo
 * caminho de depois de um lote. A geracao especulativa esquece apelidos, buffer proprio e pipelines xK (q4s_gpu_forget).
 * Cobre o qwen35moe no grafo Vulkan e o qwen4exp; o resto devolve 0 e o chamador segue como antes.
 * Sem Windows (a thread carregadora nao tem juncao la). KATANA_GPU_SUSPEND=0 desliga. */
#define GS_LIST(X) X(gpu) X(vkg) X(vkb) X(vkbm) X(vkq) X(vkm) X(vkml) X(gx) X(vkqd) X(vkg4) X(vk_pipe) X(vk_pipe2) X(vk_sg) X(vk_sd) \
    X(vk_moe_out) X(vkq_posn) X(vkq_pos1) X(vk_pos_live) X(m_nused) X(gprof) X(vklr) X(vk_pre)
#define GS_DECL(v) static unsigned char gs_pr_##v[sizeof(v)];
GS_LIST(GS_DECL)
static int gs_pr_ok, gs_down;
static uint64_t gs_vram, gs_avail0, gs_used;     /* a placa e o que o motor ocupava nela antes de soltar (gpu_resume que nao volta) */
static float *gs_heat; static int gs_heat_nl, gs_heat_e;

static void gpu_pristine_save(void) {
    if (gpu.vk || gs_down) return;      /* ja ha GPU viva (outro modelo carregado depois): o instantaneo valido e o de antes dela */
#define GS_SAVE(v) memcpy(gs_pr_##v, &(v), sizeof(v));
    GS_LIST(GS_SAVE)
    gs_pr_ok = 1;
}

static int gpu_suspendable(const Model *m) {
#ifdef _WIN32
    (void)m; return 0;
#else
    const char *e = getenv("KATANA_GPU_SUSPEND");
    if (e && atoi(e) == 0) return 0;
    if (!gs_pr_ok || gs_down || !gpu.vk) return 0;
    if (m->cfg.q4e) return q4g.on;
    return vkq.on && vkg.on && m->cfg.ssm_inner && m->cfg.n_expert;
#endif
}
/* 1 = o contexto (cache KV e estado recorrente) continua valido na RAM enquanto a placa esta solta: quem chama nao
   precisa grava-lo em disco nem le-lo de volta */
static int gpu_ctx_in_ram(const Model *m) { return m->cfg.q4e != 0; }

static void gs_clear_mat(Mat *w) { w->gbuf = NULL; w->gs = 0; w->go = 0; w->pair = 0; }

/* ---- qwen4exp ---- */
/* espelho do cache KV (kc/vc das camadas de atencao, posicoes [0, n)) guardado na RAM enquanto a placa esta solta */
enum { GS_KV_STEP = 8 << 20 };
static struct { uint8_t *b; int n, kv16; size_t lb; } gs_kv;
static int gs_kv_io(const Model *m, int up) {
    int ok = 1;
    size_t o = 0;
    for (int l = 0; l < m->cfg.n_layers && ok; l++) {
        if (m->layers[l].lin) continue;
        for (int kv = 0; kv < 2 && ok; kv++, o += gs_kv.lb) {
            const KvkBuf b = kv ? q4g.l[l].vc : q4g.l[l].kc;
            for (size_t p = 0; p < gs_kv.lb && ok; p += GS_KV_STEP) {
                const size_t n = gs_kv.lb - p < GS_KV_STEP ? gs_kv.lb - p : GS_KV_STEP;
                ok = up ? kvk_buf_write(b, p, gs_kv.b + o + p, n) : kvk_buf_read(b, p, gs_kv.b + o + p, n);
            }
        }
    }
    return ok;
}
static void gs_kv_drop(void) { free(gs_kv.b); memset(&gs_kv, 0, sizeof gs_kv); }
#ifndef _WIN32
static void gs_kv_save(const Model *m) {
    const Config *c = &m->cfg;
    gs_kv_drop();
    if (!q4g.att1 || q4g.kvn <= 0) return;
    gs_kv.n = q4g.kvn; gs_kv.kv16 = q4g.kv16;
    gs_kv.lb = (size_t)q4g.kvn * c->n_kv * c->hd * (q4g.kv16 ? 2 : 4);
    const size_t tot = 2 * gs_kv.lb * (size_t)(c->n_layers - m->n_lin);
    const uint64_t av = ram_avail();
    if (av && tot > av / 4) {
        fprintf(stderr, "[gpu: espelho do cache KV (%.0f MB) grande demais para a RAM livre: na volta ele sobe do cache da CPU]\n", tot / 1048576.0);
        gs_kv_drop(); return;
    }
    gs_kv.b = malloc(tot ? tot : 1);
    if (!gs_kv.b || !gs_kv_io(m, 0)) gs_kv_drop();
}
#endif
/* depois do gpu_setup: devolve o espelho se a placa voltou com o mesmo formato e com lugar para as mesmas posicoes */
static void gs_kv_back(const Model *m) {
    if (gs_kv.b && q4g.on && q4g.att1 && q4g.kv16 == gs_kv.kv16 && q4g.kcap >= gs_kv.n) {
        if (gs_kv_io(m, 1)) q4g.kvn = gs_kv.n;
        else fprintf(stderr, "[gpu: espelho do cache KV nao voltou (%s): sobe do cache da CPU]\n", kvk_error());
    }
    gs_kv_drop();
}
#ifndef _WIN32
/* o estado volta para a RAM e o espelho e guardado, com o dispositivo ainda vivo */
static void gs_q4_home(Model *m) {
    q4_state_home(m);       /* fecha a passada especulativa pendente; DeltaNet e janela dos n-gramas na CPU */
    gs_kv_save(m);
}
/* o dispositivo vai ser destruido: tudo o que o q4g_setup montou e esquecido (o gpu_setup da volta monta de novo) */
static void gs_q4_forget(Model *m) {
    q4s_gpu_forget(m);
    for (int i = 0; i < q4g_nupl; i++) gs_clear_mat(q4g_upl[i]);     /* antes de soltar q4g.l (o portao do compartilhado mora nele) */
    q4g_nupl = 0;
    free(q4g.dn.cw); free(q4g.dn.pr); free(q4g.dn.ring); free(q4g.dn.st);
    free(q4g.l); free(q4g.abT);
    memset(&q4g, 0, sizeof q4g);
    free(q4g_x); q4g_x = NULL; q4g_nx = 0; ln_mul_alt = NULL;
    memset(q4g_px, 0, sizeof q4g_px); q4g_npx = 0;
    vk_defer_out = (KvkBuf){ 0 };
}
/* memoria da CPU e arquivos que a carga pendurou nos estaticos de GPU: os estaticos voltam ao instantaneo de antes da carga
   (GS_REST) e o gpu_setup da volta aloca tudo de novo, entao o que ficasse aqui vazaria a cada Render (so os 64 buffers da
   carregadora sao ~108 MB no Qwen4). Chamado com a carregadora ja encerrada e a placa parada; so solta o ponteiro que
   difere do instantaneo (o que ja existia antes da carga nao e deste modelo) */
#define GS_OLD(v) ((__typeof__(v) *)(void *)gs_pr_##v)
#define GS_FREE(v, f) do { if ((v).f != GS_OLD(v)->f) free((v).f); } while (0)
static void gs_pf_close(FILE **pf, FILE **old, int nl) {
    if (!pf || pf == old) return;
    for (int l = 0; l < nl; l++) if (pf[l]) fclose(pf[l]);
    free(pf);
}
static void gs_host_free(const Model *m) {
    const Config *c = &m->cfg;
    for (int i = 0; i < LQ; i++) GS_FREE(gx, rq[i].buf);
    if (gx.slot && gx.slot != GS_OLD(gx)->slot)        /* blobs mornos (especialistas convertidos para o layout da placa) */
        for (size_t i = 0; i < (size_t)c->n_layers * c->n_expert; i++) { free(gx.slot[i].glu); free(gx.slot[i].down); }
    gs_pf_close(gx.pf, GS_OLD(gx)->pf, c->n_layers);
    GS_FREE(gx, slot); GS_FREE(gx, owner); GS_FREE(gx, stamp); GS_FREE(gx, heat); GS_FREE(gx, cpu_out); GS_FREE(gx, pre); GS_FREE(gx, stage);
    GS_FREE(gx, bg); GS_FREE(gx, bd); GS_FREE(gx, meta); GS_FREE(gx, w); GS_FREE(gx, rowi); GS_FREE(gx, xn); GS_FREE(gx, hout);
    gs_pf_close(vkbm.pf, GS_OLD(vkbm)->pf, c->n_layers);
    GS_FREE(vkbm, xn); GS_FREE(vkbm, lgT); GS_FREE(vkbm, xc); GS_FREE(vkbm, outs); GS_FREE(vkbm, sw); GS_FREE(vkbm, pw); GS_FREE(vkbm, cw); GS_FREE(vkbm, mt);
    GS_FREE(vkbm, cnt); GS_FREE(vkbm, ofs); GS_FREE(vkbm, pv); GS_FREE(vkbm, pb); GS_FREE(vkbm, ce); GS_FREE(vkbm, cb);
    GS_FREE(vkbm, ccnt); GS_FREE(vkbm, tmpe); GS_FREE(vkbm, stage);
    GS_FREE(vkqd, T); GS_FREE(vkqd, X);
    GS_FREE(vkb, xT);
}
#endif

/* 1 = a VRAM foi toda devolvida ao sistema (o modelo fica sem GPU ate gpu_resume); 0 = nada mudou */
static int gpu_suspend(Model *m) {
#ifdef _WIN32
    (void)m; return 0;
#else
    if (!gpu_suspendable(m)) return 0;
    const Config *c = &m->cfg;
    if (!kvk_wait()) return 0;
    if (c->q4e) gs_q4_home(m);
    if (gx.loader) {        /* a carregadora termina o que tem na fila e sai */
        const double t0 = now_sec();
        while (gx.head > 0 && !__atomic_load_n(&gx.rq[(gx.head - 1) % LQ].done, __ATOMIC_ACQUIRE)) { if (now_sec() - t0 > 20) { gs_kv_drop(); return 0; } usleep(500); }
        loader_quit = 1; pthread_join(loader_tid, NULL); loader_quit = 0;
    }
    free(gs_heat); gs_heat = NULL;
    if (gx.on && gx.heat) {
        const size_t n = (size_t)c->n_layers * c->n_expert;
        gs_heat = xalloc(n, sizeof(float)); memcpy(gs_heat, gx.heat, n * sizeof(float));
        gs_heat_nl = c->n_layers; gs_heat_e = c->n_expert;
    }
    vk_lr_forget();      /* somem com o dispositivo */
    spec_gpu_forget();
    if (c->q4e) gs_q4_forget(m);
    kvk_shutdown();
    gs_vram = gpu.vram; gs_avail0 = gpu.avail0; gs_used = gpu.used;
    gs_host_free(m);
#define GS_REST(v) memcpy(&(v), gs_pr_##v, sizeof(v));
    GS_LIST(GS_REST)
    for (int l = 0; l < c->n_layers; l++) {
        Layer *L = &m->layers[l];
        Mat *ms[] = { &L->wq, &L->wk, &L->wv, &L->wo, &L->w_gate, &L->w_up, &L->w_down, &L->router, &L->wkv_a, &L->wq_a, &L->wq_b, &L->sg, &L->su, &L->sd,
                      &L->wqkv, &L->wz, &L->walpha, &L->wbeta, &L->wssm_out };
        for (size_t i = 0; i < sizeof ms / sizeof *ms; i++) gs_clear_mat(ms[i]);
        for (int e = 0; e < c->n_expert; e++) { if (L->eg) gs_clear_mat(&L->eg[e]); if (L->eu) gs_clear_mat(&L->eu[e]); if (L->ed) gs_clear_mat(&L->ed[e]); }
    }
    gs_clear_mat(&m->lm_head); gs_clear_mat(&m->tok_emb);
    gs_down = 1;
    return 1;
#endif
}

/* recompoe a GPU (o mesmo gpu_setup da carga). Devolve 1 se o grafo Vulkan voltou; 0 = o motor ficou em modo hibrido/CPU
   (a placa nao tinha memoria): funciona, so mais lento, e o contexto precisa ser recalculado (menos no qwen4exp, em que
   ele ficou na RAM: gpu_ctx_in_ram) */
static int gpu_resume(Model *m) {
    if (!gs_down) return 1;
    gs_down = 0;
    gpu_setup(m);
    if (gs_heat) { if (gx.on) heat_apply(m, gs_heat, gs_heat_nl, gs_heat_e); free(gs_heat); gs_heat = NULL; }
    if (m->cfg.q4e) {
        gs_kv_back(m);
        /* a placa nao voltou e nao foi o q4g_setup que desistiu (ele ja marca): o dispositivo nao abriu (kvk_init) ou os
           buffers basicos nao couberam. Sem isto o gpu_regrow_mb nao sondaria a placa (vk_fell, gpu.vram e gpu.avail0
           zerados pelo instantaneo) e o agente ficaria na CPU ate o fim da sessao. avail0 pequeno = nada estava livre;
           vk_need = o que o motor ocupava antes de soltar (recarrega quando isso couber de novo) */
        if (!gpu.vk && !gpu.vk_fell && gs_vram) {
            gpu.vk_fell = 1; gpu.vram = gs_vram; gpu.avail0 = (uint64_t)1 << 20; gpu.vk_need = gs_used;
            fprintf(stderr, "[gpu: a placa nao voltou (%s): geracao na CPU; o agente se recarrega quando ela liberar]\n", kvk_error());
        }
        return q4g.on;
    }
    return vkq.on && vkg.on;
}
