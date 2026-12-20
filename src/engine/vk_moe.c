/* ---------- MoE em Vulkan (um token por vez) ----------
   Atencao de cada camada na GPU (vk_emit_attn); a entrada normalizada do feed-forward volta para a CPU, que roteia
   (moe_route) e decide, pelo calor, quem roda na GPU (especialista numa vaga do buffer da camada) e quem roda na CPU
   (frio, direto do arquivo mapeado). A thread carregadora traz os que esquentam. Os despachos de uma camada saem ao vivo:
   gate/up e down de cada quente (um despacho cada, a vaga entra por deslocamento em palavras), as saidas da CPU sobem
   para as linhas livres de vkm.bt e moe_sum soma tudo, pesado, no residual. Uma leitura bloqueante por camada. */
/* KATANA_VK_GENPROF: perfil da geracao MoE. Com 2, espera a GPU depois dos frios de cada camada (mede quanto dos
   quentes sobra depois da CPU; muda o ritmo, so para diagnostico) */
static struct { long lay, allhit, tok; double t_rd, t_route, t_cold, t_tot, t_attrd, t_att, t_flush, t_hotleft, t_sync, t_head; int lvl; } gprof;
/* geracao do qwen4exp com KATANA_Q4_PROF: tempo de cada fase do vk_moe_ffn_x (so com vk_tp_on) */
enum { VT_ROUTE, VT_HOT, VT_EARLY, VT_EMIT, VT_FLUSH, VT_COLD, VT_COLDUP, VT_POST, VT_N };
static int vk_tp_on, vk_tp_busy; static double vk_tp[VT_N];
enum { VG_HOT = 9, VG_SUM = 10, VG_CUP = 11, VG_CSUM = 12, VG_GATE = 20 };      /* tags das marcas de tempo da placa (kvk_ts) */
#define VK_TP(i) do { if (vk_tp_on) { const double t_ = now_sec(); vk_tp[i] += t_ - vt0; vt0 = t_; } } while (0)
static int m_nused;
static struct { KvkBuf hb, bt, meta, hs, *rw; KvkPipe sum, sumrms, rpipe; int sh, rt; } vkm;   /* rt: roteador na GPU (rw: pesos float32 em linhas) */   /* sh: compartilhado na GPU (linha K de bt) */

static uint64_t vk_moe_lim;        /* teto da VRAM para as vagas (qwen4exp: o limite dele menos o que os opcionais pedem); 0 = gpu_budget() */
static int vk_moe_init(Model *m) {
    const Config *c = &m->cfg;
    const size_t d = c->dim, H = c->hidden;
    const int NL = c->n_layers, E = c->n_expert, K = c->n_used;
    if (K > 16) { fprintf(stderr, "Vulkan: MoE com %d especialistas por token nao suportado\n", K); return 0; }
    vkm.sh = 0;
    if (c->n_shared && !c->q4e) {      /* compartilhado: so se ja subiu inteiro (par gate/up + down); o qwen4exp soma o dele nos ramos (q4g) */
        for (int l = 0; l < NL; l++) {
            const Layer *L = &m->layers[l];
            if (!L->sg.gbuf || !L->sg.pair || !L->sd.gbuf) { fprintf(stderr, "Vulkan: compartilhado fora da VRAM\n"); return 0; }
        }
        vkm.sh = 1;
    }
    if (c->n_dense || c->gate_sig) { fprintf(stderr, "Vulkan: MoE com camadas densas ou roteador sigmoide ainda nao suportado\n"); return 0; }
    vkm.rt = 0;
    if (!c->ssm_inner && E % 32 == 0 && vkg.xn.size >= (d + E) * 4) {
        /* roteador na GPU: os logits saem junto com a entrada do feed-forward, sem o produto na CPU. Pesos float32 no
           layout da GPU (grupos de 32 linhas, coluna a coluna), o mesmo que o mm.comp le no lote */
        int f = 0;
        float *wr = xalloc((size_t)E * d, sizeof(float)), *row = xalloc(d, sizeof(float));
        vkm.rw = xalloc(NL, sizeof(KvkBuf));
        for (int l = 0; l < NL && !f; l++) {
            for (int e = 0; e < E; e++) {
                mat_row(row, &m->layers[l].router, e, (int)d);
                for (size_t i = 0; i < d; i++) wr[(size_t)(e / 32) * d * 32 + i * 32 + e % 32] = row[i];
            }
            vkm.rw[l] = vk_vec(wr, (size_t)E * d, &f);
        }
        free(row);
        free(wr);
        vkm.rpipe = kvk_pipe_create(moe_router_spv, sizeof moe_router_spv, 3, 8, NULL, NULL, 0);
        if (!f && vkm.rpipe.p) { vkm.rt = 1; gpu.used += (size_t)NL * E * d * 4; }
        else for (int l = 0; l < NL; l++) if (vkm.rw[l].b) kvk_buf_destroy(&vkm.rw[l]);
    }
    gx.bg = xalloc(NL, sizeof(size_t)); gx.bd = xalloc(NL, sizeof(size_t));
    size_t per = 0;
    for (int l = 0; l < NL; l++) {
        const Layer *L = &m->layers[l];
        if (!glu_pair(&L->w_gate, &L->w_up)) { fprintf(stderr, "Vulkan: gate e up em formatos diferentes\n"); return 0; }
        if (!gpu_has(&L->w_gate) || !gpu_has(&L->w_down)) { fprintf(stderr, "Vulkan: especialistas em formato sem kernel de GPU\n"); return 0; }
        gx.bg[l] = 2 * gpu_mat_bytes(&L->w_gate, H, d); gx.bd[l] = gpu_mat_bytes(&L->w_down, d, H);
        per += gx.bg[l] + gx.bd[l];
    }
    uint64_t budget = vk_moe_lim ? vk_moe_lim : gpu_budget();
    size_t avail = budget > gpu.used + ((size_t)16 << 20) ? (size_t)(budget - gpu.used - ((size_t)16 << 20)) : 0;
    if (getenv("KATANA_EXPERT_MB")) { const size_t lim = (size_t)atoll(getenv("KATANA_EXPERT_MB")) << 20; if (lim < avail) avail = lim; }
    size_t S = avail / per;
    if (S > (size_t)E) S = E;
    int fail = 0;
    if (vkbm.tg.b && vkbm.T) {     /* vagas temporarias do lote: cedem lugar ao minimo de residentes, ou crescem na sobra */
        const size_t ts = vkbm.tgb + vkbm.tdb;
        int T = vkbm.T;
        if (S < (size_t)K) {
            const size_t need = (size_t)K * per - avail;
            const int drop = (int)((need + ts - 1) / ts);
            T = drop < T ? T - drop : 0;
        } else if (!getenv("KATANA_VK_COLDT") && vkbm.U <= vkbm.T && S < (size_t)E) {      /* com U > T as vagas ja sao reusadas */
            T += (int)((avail - S * per) / ts);
            if (T > VK_TMAX) T = VK_TMAX;
        }
        if (T != vkbm.T) {
            kvk_buf_destroy(&vkbm.tg); kvk_buf_destroy(&vkbm.td);
            gpu.used -= (size_t)vkbm.T * ts;
            avail += (size_t)vkbm.T * ts;
            for (;;) {
                int f = 0;
                vkbm.tg = vk_wk((size_t)(T ? T : 1) * vkbm.tgb, &f); vkbm.td = vk_wk((size_t)(T ? T : 1) * vkbm.tdb, &f);
                if (!f) break;
                if (vkbm.tg.b) { kvk_buf_destroy(&vkbm.tg); gpu.used -= (size_t)(T ? T : 1) * vkbm.tgb; }
                if (vkbm.td.b) { kvk_buf_destroy(&vkbm.td); gpu.used -= (size_t)(T ? T : 1) * vkbm.tdb; }
                if (T == 0) { fail = 1; break; }
                T = T > 8 ? T - 8 : 0;
            }
            if (!fail) {
                fprintf(stderr, "Vulkan: %d vagas temporarias no lote (eram %d)\n", T, vkbm.T);
                avail -= (size_t)(T ? T : 1) * ts;
                vkbm.T = T;
                S = avail / per;
                if (S > (size_t)E) S = E;
            }
        }
        if (!fail && vkbm.T) {      /* banda da subida: grava as vagas uma vez (reserva a memoria agora) */
            const size_t n = (size_t)vkbm.T * vkbm.tgb;
            void *z = calloc(1, n);
            if (z && kvk_buf_write(vkbm.tg, 0, z, n)) kvk_wait();
            free(z);
        }
        fail = 0;
    }
    if (S < (size_t)K) { fprintf(stderr, "Vulkan: sobra VRAM para %zu vagas por camada, precisa de %d\n", S, K); return 0; }
    vkm.hb = vk_wk((K * H + 128) * 4, &fail); vkm.bt = vk_wk((size_t)(K + 1) * d * 4, &fail); vkm.meta = vk_wk((size_t)8 * (K + 1) * 4, &fail);
    if (vkm.sh) vkm.hs = vk_wk(((size_t)c->n_shared * H + 128) * 4, &fail);
    vk_sg = xalloc(NL, sizeof(KvkBuf)); vk_sd = xalloc(NL, sizeof(KvkBuf));
    for (int l = 0; l < NL && !fail; l++) {
        vk_sg[l] = kvk_buf_create(S * gx.bg[l], KVK_USAGE_RW);
        vk_sd[l] = kvk_buf_create(S * gx.bd[l], KVK_USAGE_RW);
        if (!vk_sg[l].b || !vk_sd[l].b) fail = 1;
    }
    vkm.sum = kvk_pipe_create(moe_sum_spv, sizeof moe_sum_spv, 3, 16, NULL, NULL, 0);
    vkm.sumrms = kvk_pipe_create(moe_sum_rms_spv, sizeof moe_sum_rms_spv, 5, 16, NULL, NULL, 0);
    if (fail || !vkm.sum.p || !vkm.sumrms.p) {
        fprintf(stderr, "Vulkan: sem memoria para o cache de especialistas (%s)\n", kvk_error());
        for (int l = 0; l < NL; l++) { if (vk_sg[l].b) kvk_buf_destroy(&vk_sg[l]); if (vk_sd[l].b) kvk_buf_destroy(&vk_sd[l]); }
        return 0;
    }
    gpu.used += S * per;
    gx.S = (int)S;
    gx.xn = xalloc(d + E, sizeof(float));
    moe_tables(m, S, per);
    return 1;
}

/* feed-forward MoE da camada l para o token atual; a entrada normalizada ja esta em gx.xn (CPU) e em in (placa).
   A soma pesada vai para out: acc = 1 soma (residual), acc = 0 grava (out zerado antes; qwen4exp: q4g.y, que os ramos
   escrevem depois). nnorm.b != 0 (so com acc): a soma tambem calcula a norma de entrada da camada seguinte (peso nnorm) em in */
static void vk_moe_ffn_x(Model *m, const Layer *L, int l, KvkBuf in, KvkBuf out, int acc, KvkBuf nnorm);
/* adiamento dos frios (ligado por padrao; KATANA_MOE_DEFER=0 da o modo exato; muda a saida): quem chama deixa aqui a funcao que
   enfileira o misturador da camada seguinte. Com frios na camada, a soma dos quentes (e do compartilhado) entra no
   residual, o misturador da camada seguinte vai para a GPU e so entao a CPU faz os frios, que entram no residual
   depois dele (antes da norma do feed-forward seguinte). O misturador seguinte ve o residual sem os frios desta
   camada; em troca, a GPU trabalha enquanto a CPU faz os frios. vk_defer_done avisa que o misturador ja foi. */
static int (*vk_defer_emit)(Model *m, int l);
static int vk_defer_done;
/* qwen4exp: a saida do misturador seguinte ocupa out (q4g.y); os frios adiados vao para vk_defer_out (gravados, nao somados) e
   vk_defer_post(m, l) os leva ao residual. Sem vk_defer_out, somam em out como no qwen35moe. */
static KvkBuf vk_defer_out;
static int (*vk_defer_post)(Model *m, int l);
/* qwen4exp: com vk_defer_fin, a soma dos frios adiados (tabela em vkm.meta a partir de woff, k linhas) e a ida ao residual
   ficam com quem chama (q4fin), no lugar de zerar vk_defer_out, somar e chamar vk_defer_post */
static int (*vk_defer_fin)(Model *m, int l, int woff, int k);
static int vk_zero(KvkBuf b, int n) {       /* zera os n primeiros floats de b, na fila */
    static float *z; static int nz;
    if (nz < n) { free(z); z = xalloc(n, sizeof(float)); nz = n; }
    return kvk_buf_write_q(b, 0, z, (size_t)n * sizeof(float));
}
/* adiamento parcial (KATANA_MOE_DEFER_MASS=f): so os frios de menor peso, ate a fracao f da massa do roteador da
   camada, ficam para depois do misturador; os outros rodam antes, ainda sobrepostos aos quentes.
   Padrao 1 = todos os frios (decisao de 2026-12-07: o mais rapido; na configuracao do agente, 300 tokens forcados,
   27,4 tok/s contra 25,6-26,2 com 0,5 e 22,0-22,4 no exato). 0,5 da KL por token 2-10x menor e perde ~5% */
static float vk_defer_mass = -1.0f;
/* diagnostico (KATANA_MOE_DEFERSTATS=arquivo): uma linha por camada com frios adiados: posicao, camada, frios,
   adiados, massa dos frios, massa adiada, |soma adiada|, |residual|, cosseno da soma adiada com a do token anterior */
static FILE *vk_dstats;
static float *vk_dprev;
static void vk_defer_stat(Model *m, KvkBuf out, int l, const int *cpu_j, int n_cpu, int n_early, float wsum, float wcold, float wdef) {
    const int d = m->cfg.dim;
    static float *cd, *xr;
    if (!cd) { cd = xalloc(d, sizeof(float)); xr = xalloc(d, sizeof(float)); vk_dprev = xalloc((size_t)m->cfg.n_layers * d, sizeof(float)); }
    double nc = 0, nx = 0, dp = 0, np = 0;
    for (int i = 0; i < d; i++) cd[i] = 0.0f;
    for (int k = n_early; k < n_cpu; k++) { const float w = moe.w[cpu_j[k]]; const float *o = gx.cpu_out + (size_t)k * d; for (int i = 0; i < d; i++) cd[i] += w * o[i]; }
    if (!kvk_buf_read(out, 0, xr, (size_t)d * sizeof(float))) die("falha na execucao em Vulkan (diagnostico)");
    float *pv = vk_dprev + (size_t)l * d;
    for (int i = 0; i < d; i++) { nc += (double)cd[i] * cd[i]; nx += (double)xr[i] * xr[i]; dp += (double)cd[i] * pv[i]; np += (double)pv[i] * pv[i]; }
    fprintf(vk_dstats, "%d %d %d %d %.5f %.5f %.5f %.5f %.4f\n", vkq_pos1, l, n_cpu, n_cpu - n_early, wcold / (wsum + 1e-30f), wdef / (wsum + 1e-30f),
            sqrt(nc), sqrt(nx), np > 0 && nc > 0 ? dp / sqrt(np * nc) : 0.0);
    memcpy(pv, cd, (size_t)d * sizeof(float));
}
/* sonda da etapa 0 do plano de geracao (KATANA_SPEC_PROBE=1): quantos frios de tokens vizinhos coincidem (o que uma
   passada de K posicoes abriria uma vez so) e acerto das vagas por camada. So o caminho de um token; imprime no fim */
static int vk_sp_on = -1;
static int vk_sp_L;
static long *vk_sp_hit, *vk_sp_use, *vk_sp_tok;      /* por camada */
static long vk_sp_pick[3], vk_sp_dist[3], vk_sp_prev[3], vk_sp_prevn;      /* K = 2, 4, 8 */
static uint64_t *vk_sp_win, *vk_sp_ring;           /* uniao da janela alinhada (camada, K) e frios dos ultimos 8 tokens */
static void vk_sp_print(void) {
    static const int Ks[3] = { 2, 4, 8 };
    long h = 0, u = 0;
    for (int l = 0; l < vk_sp_L; l++) { h += vk_sp_hit[l]; u += vk_sp_use[l]; }
    fprintf(stderr, "[sonda frios] tokens %ld, usos %ld, acerto nas vagas %.1f%%\n", vk_sp_L ? vk_sp_tok[vk_sp_L - 1] : 0, u, u ? 100.0 * h / u : 0.0);
    for (int k = 0; k < 3; k++)
        fprintf(stderr, "[sonda frios] K=%d: frios %ld, distintos %ld, compartilhados s=%.1f%% | frio de t tambem frio em t-1..t-%d: %.1f%%\n", Ks[k],
                vk_sp_pick[k], vk_sp_dist[k], vk_sp_pick[k] ? 100.0 * (1.0 - (double)vk_sp_dist[k] / vk_sp_pick[k]) : 0.0, Ks[k] - 1,
                vk_sp_prevn ? 100.0 * vk_sp_prev[k] / vk_sp_prevn : 0.0);
    fprintf(stderr, "[sonda frios] acerto por camada (%%):");
    for (int l = 0; l < vk_sp_L; l++) if (vk_sp_use[l]) fprintf(stderr, " %d:%.0f", l, 100.0 * vk_sp_hit[l] / vk_sp_use[l]);
    fprintf(stderr, "\n");
}
static void vk_sp_count(const Model *m, int l, const int *ce, int nc, int nh) {
    static const int Ks[3] = { 2, 4, 8 };
    if (vk_sp_on < 0) {
        vk_sp_on = getenv("KATANA_SPEC_PROBE") && m->cfg.n_expert <= 256;
        if (!vk_sp_on) return;
        vk_sp_L = m->cfg.n_layers;
        vk_sp_hit = xalloc(vk_sp_L, sizeof(long)); vk_sp_use = xalloc(vk_sp_L, sizeof(long)); vk_sp_tok = xalloc(vk_sp_L, sizeof(long));
        vk_sp_win = xalloc((size_t)vk_sp_L * 3 * 4, sizeof(uint64_t)); vk_sp_ring = xalloc((size_t)vk_sp_L * 32, sizeof(uint64_t));
        memset(vk_sp_hit, 0, vk_sp_L * sizeof(long)); memset(vk_sp_use, 0, vk_sp_L * sizeof(long)); memset(vk_sp_tok, 0, vk_sp_L * sizeof(long));
        memset(vk_sp_ring, 0, (size_t)vk_sp_L * 32 * sizeof(uint64_t));
        atexit(vk_sp_print);
    }
    if (!vk_sp_on) return;
    const long t = vk_sp_tok[l]++;
    vk_sp_hit[l] += nh; vk_sp_use[l] += nh + nc;
    uint64_t *rg = vk_sp_ring + (size_t)l * 32, cur[4] = { 0 };
    for (int i = 0; i < nc; i++) cur[ce[i] >> 6] |= 1ull << (ce[i] & 63);
    for (int k = 0; k < 3; k++) {
        uint64_t *w = vk_sp_win + ((size_t)l * 3 + k) * 4;
        if (t % Ks[k] == 0) memset(w, 0, 4 * sizeof(uint64_t));
        for (int i = 0; i < nc; i++) {
            const int e = ce[i];
            vk_sp_pick[k]++;
            if (!((w[e >> 6] >> (e & 63)) & 1)) { vk_sp_dist[k]++; w[e >> 6] |= 1ull << (e & 63); }
        }
        if (t >= 7)
            for (int i = 0; i < nc; i++) {
                const int e = ce[i];
                int f = 0;
                for (int j = 1; j < Ks[k] && !f; j++) f = (int)((rg[((t - j) & 7) * 4 + (e >> 6)] >> (e & 63)) & 1);
                vk_sp_prev[k] += f;
            }
    }
    if (t >= 7) vk_sp_prevn += nc;
    memcpy(rg + (t & 7) * 4, cur, sizeof cur);
}
/* KATANA_SPEC_FREEZE=1 (teste da geracao especulativa): as vagas nao trocam durante a execucao */
static int spec_freeze(void) { static int v = -1; if (v < 0) v = getenv("KATANA_SPEC_FREEZE") && atoi(getenv("KATANA_SPEC_FREEZE")) > 0; return v; }
/* quentes enviados antes do roteamento (pre-submissao). Quem chama (so o qwen4exp, um token) grava, no mesmo buffer
   da leitura por evento da entrada do feed-forward e depois dela, vk_moe_pre: um portao (kvk_gate_rec: a placa para ali
   ate a CPU abrir), a copia da tabela das vagas de uma area fixa da memoria da CPU (vk_pre.p) para vkm.meta e os dois
   lancamentos dos quentes (gate/up e down) com o numero de quentes lido na placa (despacho indireto, vk_pre.ind).
   Quando a leitura chega, o vk_moe_ffn_x roteia, grava a tabela e as contagens na memoria e abre o portao: a placa
   comeca os quentes sem esperar a gravacao e o envio de outro buffer. As contas e a ordem delas na fila sao as do
   caminho de sempre (tabela, gate/up, down; a soma e o que vem depois ficam onde estavam); so o zero de out, que os
   quentes nao leem nem escrevem, passa para depois deles. As cargas da thread carregadora sao instaladas antes do
   portao (loader_install em vk_moe_pre), porque as vagas tem de estar escritas antes dos quentes que as leem.
   So com a thread carregadora (sem ela o roteamento carrega vagas na hora, o que teria de vir antes dos quentes).
   Desligado por padrao ate ser medido: liga com KATANA_PREHOT=1|2 e o bit QO_PREHOT do q4_opt.
   kind: 1 evento do Vulkan, 2 laco no shader (se a CPU nao abrir a tempo o shader desiste, nada roda e os quentes
   vao pelo caminho de sempre: vk_pre.redo) */
static struct { KvkBuf h, ind; uint32_t *p; int on, armed, kind; long n, redo; const char *why; } vk_pre = { .on = -1 };
/* erro entre armar e abrir: abre com contagens zeradas (os quentes nao rodam nada), para a fila poder terminar */
static void vk_moe_pre_abort(void) {
    if (!vk_pre.armed) return;
    vk_pre.armed = 0;
    uint32_t *a = kvk_gate_args();
    if (a) memset(a, 0, 6 * sizeof *a);
    kvk_flush();        /* o buffer com o portao pode nem ter sido enviado */
    if (kvk_gate_open()) kvk_gate_passed();
}
static int vk_moe_pre(Model *m, const Layer *L, int l, KvkBuf in) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, K = c->n_used;
    const size_t mb = (size_t)8 * (K + 1) * 4;
    if (vk_pre.on < 0) {
        /* desligado por padrao: nada foi medido ainda. KATANA_PREHOT=1 liga com o evento, 2 com o laco no shader
           (a variavel so existe enquanto os dois portoes sao medidos) */
        const char *e = getenv("KATANA_PREHOT");
        void *p = NULL;
        vk_pre.kind = e ? atoi(e) : 0;
        vk_pre.on = 0;
        if (e && (vk_pre.kind < 0 || vk_pre.kind > 2 || (vk_pre.kind == 0 && strcmp(e, "0")))) {
            fprintf(stderr, "KATANA_PREHOT=%s invalido (0 desligado, 1 evento, 2 laco no shader): desligado\n", e);
            vk_pre.kind = 0;
        }
        if (!vk_pre.kind) vk_pre.why = "KATANA_PREHOT nao pediu";
        else if (!gx.loader) vk_pre.why = "sem a thread carregadora";
        else if (vkm.sh) vk_pre.why = "compartilhado no mesmo buffer";
        else {
            vk_pre.h = kvk_buf_create_host(mb, &p);
            vk_pre.ind = kvk_buf_create(24, KVK_USAGE_IND);
            vk_pre.p = p;
            vk_pre.on = vk_pre.h.b && vk_pre.ind.b;
            if (!vk_pre.on) { vk_pre.why = "sem memoria para a area fixa"; fprintf(stderr, "Vulkan: quentes antes do roteamento desligados (%s)\n", kvk_error()); }
        }
    }
    if (!vk_pre.on) return 1;
    if (!spec_freeze()) loader_install(m);
    const uint32_t kg = gpu_kind(&L->eg[0]), kd = gpu_kind(&L->ed[0]);
    int ok = kvk_gate_rec(vk_pre.kind, vk_pre.ind);
    vk_pre.armed = ok;      /* portao gravado: quem chama abre (vk_moe_ffn_x, ou vk_moe_pre_abort em erro) */
    kvk_ts(VG_GATE);
    ok = ok && kvk_buf_copy(vkm.meta, 0, vk_pre.h, 0, mb)
         && vk_gmv_multi_ind(kg, vk_sg[l], in, vkm.hb, vkm.meta, H, d, 1, 0, H, 0, vk_pre.ind, 0)
         && vk_gmv_multi_ind(kd, vk_sd[l], vkm.hb, vkm.bt, vkm.meta, d, H, 0, H, d, 3, vk_pre.ind, 12);
    kvk_ts(VG_HOT);
    return ok;
}
static void vk_moe_ffn(Model *m, const Layer *L, int l) { const KvkBuf z = { 0 }; vk_moe_ffn_x(m, L, l, vkg.xn, vkg.x, 1, z); }
static void vk_moe_ffn_x(Model *m, const Layer *L, int l, KvkBuf in, KvkBuf out, int acc, KvkBuf nnorm) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, K = c->n_used, E = c->n_expert;
    static const int zero[16];
    int cpu_e[16], cpu_j[16], hit_j[16], hit_v[16], n_cpu = 0, nh = 0;
    uint32_t meta[8 * (16 + 1)];
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *st = gx.stamp + (size_t)l * gx.S;
    double vt0 = vk_tp_on ? now_sec() : 0.0;
    const int pre = vk_pre.armed;       /* os quentes desta camada ja estao na fila, parados no portao (vk_moe_pre) */
    vk_pre.armed = 0;
    if (gx.loader && !spec_freeze() && !pre) loader_install(m);
    const uint64_t tick = ++gx.clock;
    memcpy(m->xb, gx.xn, (size_t)d * sizeof(float));
    const double trt0 = now_sec();
    moe_route(m, L, l);
    gprof.t_route += now_sec() - trt0;
    for (int e = 0; e < E; e++) heat[e] *= gx.decay;
    for (int j = 0; j < K; j++) heat[moe.sel[j]] += 1.0f;
    for (int j = 0; j < K; j++) {
        const int e = moe.sel[j];
        int v = gx.slot[(size_t)l * E + e].slot;
        if (v >= 0) gx.hits++;
        else {
            gx.miss++;
            int cand = -1;      /* vaga livre, ou o residente mais frio que nao e deste token */
            for (int i = 0; i < gx.S; i++) {
                if (own[i] < 0) { cand = i; break; }
                if (st[i] == tick) continue;
                if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
            }
            if (gx.loader) {    /* roda na CPU agora; se merecer, sobe num proximo token */
                if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + gx.swap_margin)) loader_request(l, e, E);
            } else if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + 0.5f)) {
                expert_load(m, l, e, cand); v = cand;
            }
        }
        if (v >= 0) { st[v] = tick; hit_j[nh] = j; hit_v[nh++] = v; }
        else { cpu_e[n_cpu] = e; cpu_j[n_cpu++] = j; }
    }
    if (vk_sp_on) vk_sp_count(m, l, cpu_e, n_cpu, nh);
    const uint32_t kg = gpu_kind(&L->eg[0]), kd = gpu_kind(&L->ed[0]);
    int ok = 1;
    VK_TP(VT_ROUTE);
    /* grava: zera out (na fila, antes das somas). Com os quentes parados no portao, so depois de abrir: uma escrita com
       a area de subida cheia espera a fila toda, e a fila nao anda enquanto o portao esta fechado */
    if (!acc && !pre) ok &= vk_zero(out, d);
    gprof.lay++; gprof.allhit += n_cpu == 0; m_nused = K;
    const int sh = vkm.sh && L->sg.gbuf, Kt = K + sh, mo = 6 * nh;     /* tabela das vagas, depois pesos e linhas da soma */
    for (int i = 0; i < nh; i++) {   /* gate/up: (vaga, entrada 0, saida i em hb); down: (vaga, entrada i, linha j em bt) */
        uint32_t *t = meta + 6 * i;
        t[0] = (uint32_t)((size_t)hit_v[i] * (gx.bg[l] / 4)); t[1] = 0; t[2] = (uint32_t)i;
        t[3] = (uint32_t)((size_t)hit_v[i] * (gx.bd[l] / 4)); t[4] = (uint32_t)i; t[5] = (uint32_t)i;
    }
    int n_early = 0;        /* frios que rodam antes do misturador seguinte (os de maior peso) */
    float wsum = 0.0f, wcold = 0.0f, wdef = 0.0f;
    if (vk_defer_mass < 0.0f) { const char *s = getenv("KATANA_MOE_DEFER_MASS"); vk_defer_mass = s ? (float)atof(s) : 1.0f; }
    if (n_cpu > 0 && vk_defer_emit && !nnorm.b) {
        for (int j = 0; j < K; j++) wsum += moe.w[j];
        for (int i = 1; i < n_cpu; i++)         /* frios em ordem de peso decrescente */
            for (int k = i; k > 0 && moe.w[cpu_j[k]] > moe.w[cpu_j[k - 1]]; k--) {
                int t = cpu_j[k]; cpu_j[k] = cpu_j[k - 1]; cpu_j[k - 1] = t;
                t = cpu_e[k]; cpu_e[k] = cpu_e[k - 1]; cpu_e[k - 1] = t;
            }
        for (int i = 0; i < n_cpu; i++) wcold += moe.w[cpu_j[i]];
        n_early = n_cpu;
        while (n_early > 0 && wdef + moe.w[cpu_j[n_early - 1]] <= vk_defer_mass * wsum * 1.0001f) wdef += moe.w[cpu_j[--n_early]];
    } else n_early = n_cpu;
    const int defer = n_cpu > n_early, Kh = nh + (defer ? n_early : 0) + sh;
    float sw = 1.0f;
    if (sh) {               /* compartilhado: linha K de bt, peso = portao sigmoide escalar (ou 1) */
        const int Hs = c->n_shared * H;
        sw = shexp_gate_w(m, L);
        ok &= vk_gmv_ex(&L->sg, in, vkm.hs, vkg.dummy, Hs, d, 0, 1);
        ok &= vk_gmv_raw(gpu_kind(&L->sd), *(const KvkBuf *)L->sd.gbuf, vkm.hs, vkm.bt, vkg.dummy, d, Hs, 0, 0, L->sd.gs, L->sd.go, 0, K * d);
    }
    /* linhas de bt: quentes em 0..nh-1, frios em nh..K-1 (uma escrita so), compartilhado em K */
    if (defer) {            /* duas tabelas de soma: quentes + frios grandes + compartilhado, depois os frios adiados */
        uint32_t *t1 = meta + mo, *t2 = meta + mo + 2 * Kh;
        const int nd = n_cpu - n_early;
        for (int i = 0; i < nh; i++) { memcpy(&t1[i], &moe.w[hit_j[i]], 4); t1[Kh + i] = (uint32_t)i; }
        for (int i = 0; i < n_early; i++) { memcpy(&t1[nh + i], &moe.w[cpu_j[i]], 4); t1[Kh + nh + i] = (uint32_t)(nh + i); }
        if (sh) { memcpy(&t1[nh + n_early], &sw, 4); t1[Kh + nh + n_early] = (uint32_t)K; }
        for (int i = 0; i < nd; i++) { memcpy(&t2[i], &moe.w[cpu_j[n_early + i]], 4); t2[nd + i] = (uint32_t)(nh + n_early + i); }
    } else {                /* uma tabela; a soma segue a ordem j */
        for (int j = 0; j < K; j++) memcpy(&meta[mo + j], &moe.w[j], 4);
        if (sh) memcpy(&meta[mo + K], &sw, 4);
        for (int i = 0; i < nh; i++) meta[mo + Kt + hit_j[i]] = (uint32_t)i;
        for (int i = 0; i < n_cpu; i++) meta[mo + Kt + cpu_j[i]] = (uint32_t)(nh + i);
        if (sh) meta[mo + Kt + K] = (uint32_t)K;
    }
    int sent = 0;
    if (pre) {              /* tabela e contagens na memoria que a placa le depois do portao; abre */
        uint32_t *a = kvk_gate_args();
        memcpy(vk_pre.p, meta, (size_t)(mo + 2 * Kt) * 4);
        a[0] = vk_gmv_band(H) * (uint32_t)nh; a[1] = 1; a[2] = 1;
        a[3] = vk_gmv_band(d) * (uint32_t)nh; a[4] = 1; a[5] = 1;
        ok &= kvk_gate_open();
        const int ps = kvk_gate_passed();
        if (ps < 0) die("falha na execucao em Vulkan (MoE, portao)");
        sent = ps; vk_pre.n++; vk_pre.redo += !ps;
        if (!acc) ok &= vk_zero(out, d);
    }
    if (!sent) {
        ok &= kvk_buf_write_q(vkm.meta, 0, meta, (size_t)(mo + 2 * Kt) * 4);
        if (nh > 0) {           /* quentes: gate/up+SiLU num lancamento, down noutro */
            ok &= vk_gmv_multi(kg, vk_sg[l], in, vkm.hb, vkm.meta, H, d, 1, nh, 0, H, 0);
            ok &= vk_gmv_multi(kd, vk_sd[l], vkm.hb, vkm.bt, vkm.meta, d, H, 0, nh, H, d, 3);
        }
        kvk_ts(VG_HOT);
    }
    VK_TP(VT_HOT);
    if (defer && n_early > 0) {     /* frios grandes antes do misturador, sobrepostos aos quentes */
        const double t0 = now_sec();
        kvk_flush();
        gprof.t_flush += now_sec() - t0;
        moe_cpu_multi(m, L, cpu_e, zero, n_early, 1, gx.xn, gx.cpu_out);
        ok &= kvk_buf_write_q(vkm.bt, (size_t)nh * d * 4, gx.cpu_out, (size_t)n_early * d * 4);
        gx.cpu_runs += n_early;
        gx.t_cpu += now_sec() - t0; gprof.t_cold += now_sec() - t0;
    }
    VK_TP(VT_EARLY);
    if (defer) {        /* quentes no residual e o misturador da camada seguinte na fila antes dos frios */
        const KvkBuf sb[3] = { out, vkm.bt, vkm.meta };
        const int pc[4] = { mo, Kh, d, 1 };
        if (Kh > 0) ok &= kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1);
        kvk_ts(VG_SUM);
        ok &= vk_defer_emit(m, l + 1);
        vk_defer_done = 1;
    }
    VK_TP(VT_EMIT);
    if (!ok) die("falha na execucao em Vulkan (MoE)");
    const int c0 = defer ? n_early : 0;
    if (n_cpu > c0) {   /* os frios (ou os adiados), na CPU, enquanto a GPU trabalha */
        const double t0 = now_sec();
        kvk_flush();
        gprof.t_flush += now_sec() - t0;
        VK_TP(VT_FLUSH);
        moe_cpu_multi(m, L, cpu_e + c0, zero, n_cpu - c0, 1, gx.xn, gx.cpu_out + (size_t)c0 * d);
        VK_TP(VT_COLD);
        if (vk_tp_on) vk_tp_busy = kvk_busy() > 0;     /* a placa ainda trabalha no que foi antes dos frios? */
        if (!kvk_buf_write_q(vkm.bt, (size_t)(nh + c0) * d * 4, gx.cpu_out + (size_t)c0 * d, (size_t)(n_cpu - c0) * d * 4)) die("falha na execucao em Vulkan (MoE, CPU)");
        kvk_ts(VG_CUP);
        gx.cpu_runs += n_cpu - c0;
        gx.t_cpu += now_sec() - t0; gprof.t_cold += now_sec() - t0;
        VK_TP(VT_COLDUP);
    }
    if (gprof.lvl >= 2) {       /* sobra dos quentes, e o custo de uma ida e volta vazia (envio + espera + copia de 4 bytes) */
        uint32_t nada;
        const double t0 = now_sec(); kvk_wait();
        const double t1 = now_sec(); kvk_buf_read(vkm.meta, 0, &nada, 4);
        gprof.t_hotleft += t1 - t0; gprof.t_sync += now_sec() - t1;
    }
    if (defer && vk_defer_fin && vk_defer_out.b && !vk_dstats) {
        if (!vk_defer_fin(m, l, mo + 2 * Kh, n_cpu - n_early)) die("falha na execucao em Vulkan (MoE, soma dos frios)");
        VK_TP(VT_POST);
        return;
    }
    if (defer) {
        const KvkBuf o2 = vk_defer_out.b ? vk_defer_out : out;
        const KvkBuf sb[3] = { o2, vkm.bt, vkm.meta };
        const int pc[4] = { mo + 2 * Kh, n_cpu - n_early, d, 1 };
        if ((vk_defer_out.b && !vk_zero(o2, d)) || !kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1)
            || (vk_defer_post && !vk_defer_post(m, l))) die("falha na execucao em Vulkan (MoE, soma dos frios)");
        kvk_ts(VG_CSUM);
        if (vk_dstats) vk_defer_stat(m, o2, l, cpu_j, n_cpu, n_early, wsum, wcold, wdef);
        VK_TP(VT_POST);
        return;
    }
    if (nnorm.b) {
        const KvkBuf sb[5] = { out, vkm.bt, vkm.meta, nnorm, in };
        const struct { int woff, K, n; float eps; } pc = { mo, Kt, d, c->eps };
        if (!kvk_dispatch(vkm.sumrms, sb, 5, &pc, sizeof pc, 1, 1, 1)) die("falha na execucao em Vulkan (MoE, soma)");
        return;
    }
    const KvkBuf sb[3] = { out, vkm.bt, vkm.meta };
    const int pc[4] = { mo, Kt, d, 1 };
    if (!kvk_dispatch(vkm.sum, sb, 3, pc, sizeof pc, (uint32_t)((d + 127) / 128), 1, 1)) die("falha na execucao em Vulkan (MoE, soma)");
    kvk_ts(VG_SUM);
    VK_TP(VT_POST);
}

/* um token pelas camadas todas: atencao e logits do roteador na GPU, uma leitura por camada (entrada do
   feed-forward + logits), escolha e especialistas camada a camada */
static float *vk_forward_moe(Model *m, int want_logits) {
    const Config *c = &m->cfg;
    const int d = c->dim, E = c->n_expert;
    for (int l = 0; l < c->n_layers; l++) {
        const Layer *L = &m->layers[l];
        int ok = vk_emit_attn_x(m, l, l > 0);     /* a norma de entrada (l > 0) veio somada com o MoE da anterior */
        if (vkm.rt) {
            const KvkBuf rb[3] = { vkm.rw[l], vkg.xn, vkg.xn };
            const int pc[2] = { d, d };
            ok &= kvk_dispatch(vkm.rpipe, rb, 3, pc, sizeof pc, (uint32_t)(E / 32), 1, 1);
        }
        if (!ok) die("falha na execucao em Vulkan (atencao)");
        if (!kvk_buf_read(vkg.xn, 0, gx.xn, (size_t)(d + (vkm.rt ? E : 0)) * sizeof(float))) die("falha na execucao em Vulkan (leitura)");
        moe_lg_ext = vkm.rt ? gx.xn + d : NULL;
        const KvkBuf z = { 0 };
        vk_moe_ffn_x(m, L, l, vkg.xn, vkg.x, 1, l + 1 < c->n_layers ? vkg.an[l + 1] : z);
        moe_lg_ext = NULL;
    }
    if (!want_logits) { if (!kvk_flush()) die("falha na execucao em Vulkan"); return NULL; }
    if (!vk_emit_head(m) || !kvk_buf_read(vkg.lg, 0, m->logits, (size_t)c->vocab * sizeof(float))) die("falha na execucao em Vulkan (cabeca)");
    return m->logits;
}

/* MoE do lote na camada l (residual em vkb.x, B tokens). Norma em fp32 e logits do roteador na GPU (mm preciso),
   uma leitura traz os dois; a CPU escolhe os especialistas de cada token, atualiza calor e vagas como no caminho de um
   token e agrupa os pares (token, especialista) por vaga. Na GPU cada vaga roda sobre as colunas dos seus tokens
   (moe_gath, mm glu e down com a vaga por deslocamento, moe_scat soma pesada no residual); os frios rodam na CPU
   ao mesmo tempo e sobem somados. Produtos dos especialistas em fp32 (alta + resto). */
/* gemma4: a soma dos especialistas vai para um buffer proprio (normas de saida antes do residual) e os logits do
   roteador vem prontos da CPU (a entrada do roteador nao e a dos especialistas): [B][E] */
static KvkBuf vk_moe_out;
static const float *vk_moe_lgh;
/* qwen4exp (camadas na CPU): a entrada dos especialistas vem pronta da CPU [B][d] (a leitura dos ramos ja normaliza); sobe
   como esta, sem a norma na GPU nem a leitura de volta. Junto: vk_moe_out, vk_moe_lgh e, se quiser, vk_moe_cold_fn */
static const float *vk_moe_xin;
/* com vk_moe_xin: a entrada transposta ja esta em vkbm.xf (o modelo a transpos na placa antes de uma leitura que esvaziou a
   fila) e mo ja foi zerado; nao sobe nem espera. Vale para uma chamada do vk_moe_n */
static int vk_moe_xon;
/* frios do lote pela conta do proprio modelo em vez do moe_cpu_multi: nc pares (especialista ce, token cb, peso cw);
   grava a soma pesada em xc [d][B], ja zerado. yield: chamar entre partes do trabalho (sobe as temporarias ja lidas) */
static void (*vk_moe_cold_fn)(Model *m, const Layer *L, int l, int B, const int *ce, const int *cb, const float *cw, int nc, float *xc,
                              void (*yield)(void));
/* compartilhado do lote na GPU (par gate/up intercalado + down): o modelo inteiro (vkm.sh) ou, com vk_moe_xin, as
   camadas em que as duas matrizes subiram num formato do produto em lote */
static int vk_moe_sh_n(const Model *m, const Layer *L) {
    if (vkm.sh) return L->sg.gbuf != NULL;
    return vk_moe_xin && L->sg.gbuf && L->sg.pair && L->sd.gbuf && L->sd.gs == 1 && gpu_mm_kind(&L->sg) && gpu_mm_kind(&L->sd)
        && (m->cfg.n_shared * m->cfg.hidden) % 64 == 0 && m->cfg.dim % 64 == 0;
}
static int vk_moe_scat(KvkBuf y, int d, int B, int n, int moff) {
    const KvkBuf b[3] = { vk_moe_out.b ? vk_moe_out : vkb.x, y, vkbm.meta };
    const int pc[4] = { d, B, n, moff };
    return kvk_dispatch(vkbm.scat, b, 3, pc, sizeof pc, (uint32_t)(((size_t)d * n + 255) / 256), 1, 1);
}
/* sobe o especialista e (frio) da camada l para a vaga temporaria j do lote (na VRAM, j < T): do shard empacotado (arquivo proprio,
   a thread carregadora usa o dela), do blob morno se ja existir, ou convertendo na hora (sem guardar) */
static void vk_moe_tmp_load(Model *m, const Layer *L, int l, int e, int j) {
    const Config *c = &m->cfg;
    const size_t d = c->dim, H = c->hidden, bg = gx.bg[l], bd = gx.bd[l];
    const ExpSlot *sl = &gx.slot[(size_t)l * c->n_expert + e];
    const void *g = NULL, *dn = NULL;
    uint32_t *cg = NULL, *cd = NULL;
    if (gx.pf && gx.pf[l]) {
        if (!vkbm.pf[l]) {
            char fn[1100];
            snprintf(fn, sizeof fn, "%s/L%03d.exps.bin", shards.dir, l);
            vkbm.pf[l] = fopen(fn, "rb");
            if (vkbm.pf[l]) setvbuf(vkbm.pf[l], NULL, _IONBF, 0);
        }
        const double t0 = now_sec();
        if (vkbm.pf[l] && FSEEK64(vkbm.pf[l], (int64_t)((size_t)e * (bg + bd)), SEEK_SET) == 0
            && fread(vkbm.stage, 1, bg + bd, vkbm.pf[l]) == bg + bd) { g = vkbm.stage; dn = vkbm.stage + bg; }
        vkbm.t_frd += now_sec() - t0;
    }
    if (!g && sl->down) { g = sl->glu; dn = sl->down; }
    if (!g) {
        Mat *two[2] = { &L->eg[e], &L->eu[e] }, *dm = &L->ed[e];
        size_t b0 = 0, b1 = 0;
        cg = gpu_build_buf(two, 2, H, d, &b0); cd = gpu_build_buf(&dm, 1, d, H, &b1);
        if (!cg || !cd || b0 != bg || b1 != bd) die("MoE: falha ao converter especialista");
        g = cg; dn = cd;
    }
    if (!kvk_buf_write_q(vkbm.tg, (size_t)j * vkbm.tgb, g, bg) || !kvk_buf_write_q(vkbm.td, (size_t)j * vkbm.tdb, dn, bd))
        die("falha ao subir especialista (Vulkan, lote)");
    free(cg); free(cd);
}
/* Leitura dos frios temporarios: uma thread so, viva o processo todo (criada no primeiro uso). Le do shard direto para
   a memoria da CPU visivel pela GPU (vkbm.th, regiao j de tgb + tdb bytes, j < U): uma copia so, e a GPU copia dali para as
   vagas com kvk_buf_copy. A principal espera cada especialista dormindo (sem espera ocupada).
   Vida util: a regiao j so e regravada pela leitura da camada seguinte, que comeca depois da leitura bloqueante do
   vk_moe_n (GPU ociosa: as copias anteriores ja terminaram). Antes de sair, o vk_moe_n espera todas as leituras do
   pedido; com uma leitura falha, espera o pedido inteiro antes de usar o arquivo pelo caminho comum.
   done[j]: 1 pronto, -1 falhou. */
static struct {
    int l, n, up; size_t bg, bd; long gen; volatile long done[VK_TMAX];
#ifdef _WIN32
    CRITICAL_SECTION mu; CONDITION_VARIABLE cv, cw;
#else
    pthread_mutex_t mu; pthread_cond_t cv, cw;
#endif
} vk_trd;
#ifdef _WIN32
#define TRD_LOCK() EnterCriticalSection(&vk_trd.mu)
#define TRD_UNLOCK() LeaveCriticalSection(&vk_trd.mu)
#define TRD_WAIT(c) SleepConditionVariableCS(&vk_trd.c, &vk_trd.mu, INFINITE)
#define TRD_WAKE(c) WakeAllConditionVariable(&vk_trd.c)
#else
#define TRD_LOCK() pthread_mutex_lock(&vk_trd.mu)
#define TRD_UNLOCK() pthread_mutex_unlock(&vk_trd.mu)
#define TRD_WAIT(c) pthread_cond_wait(&vk_trd.c, &vk_trd.mu)
#define TRD_WAKE(c) pthread_cond_broadcast(&vk_trd.c)
#endif
static void vk_trd_loop(void) {
    long last = 0;
    for (;;) {
        TRD_LOCK();
        while (vk_trd.gen == last) TRD_WAIT(cv);
        last = vk_trd.gen;
        const int l = vk_trd.l, n = vk_trd.n;
        const size_t bg = vk_trd.bg, bd = vk_trd.bd;
        TRD_UNLOCK();
        FILE *f = vkbm.pf[l];
        for (int j = 0; j < n; j++) {
            uint8_t *dst = vkbm.thp + (size_t)j * (vkbm.tgb + vkbm.tdb);
            const int e = vkbm.tmpe[j];
            const int ok = f && FSEEK64(f, (int64_t)((size_t)e * (bg + bd)), SEEK_SET) == 0
                           && fread(dst, 1, bg, f) == bg && fread(dst + vkbm.tgb, 1, bd, f) == bd;
            TRD_LOCK();
            vk_trd.done[j] = ok ? 1 : -1;
            TRD_WAKE(cw);
            TRD_UNLOCK();
        }
    }
}
#ifdef _WIN32
static DWORD WINAPI vk_trd_thread(LPVOID a) { (void)a; vk_trd_loop(); return 0; }
#else
static void *vk_trd_thread(void *a) { (void)a; vk_trd_loop(); return NULL; }
#endif
/* pede a leitura dos ntmp temporarios da camada l; 0 = sem thread (sobe pelo caminho comum, na principal) */
static int vk_trd_start(int l, int ntmp) {
    if (!vk_trd.up) {
#ifdef _WIN32
        InitializeCriticalSection(&vk_trd.mu); InitializeConditionVariable(&vk_trd.cv); InitializeConditionVariable(&vk_trd.cw);
        HANDLE h = CreateThread(NULL, 0, vk_trd_thread, NULL, 0, NULL);
        if (!h) return 0;
        CloseHandle(h);
#else
        pthread_mutex_init(&vk_trd.mu, NULL); pthread_cond_init(&vk_trd.cv, NULL); pthread_cond_init(&vk_trd.cw, NULL);
        pthread_t t;
        if (pthread_create(&t, NULL, vk_trd_thread, NULL) != 0) return 0;
        pthread_detach(t);
#endif
        vk_trd.up = 1;
    }
    if (!vkbm.thp) {        /* memoria visivel pela GPU para as U regioes (some no gpu_suspend junto com o vkbm) */
        void *p = NULL;
        vkbm.th = kvk_buf_create_host((size_t)vk_tmp_u() * (vkbm.tgb + vkbm.tdb), &p);
        if (!vkbm.th.b) return 0;
        vkbm.thp = p;
    }
    TRD_LOCK();
    vk_trd.l = l; vk_trd.n = ntmp; vk_trd.bg = gx.bg[l]; vk_trd.bd = gx.bd[l];
    for (int t = 0; t < ntmp; t++) vk_trd.done[t] = 0;
    vk_trd.gen++;
    TRD_WAKE(cv);
    TRD_UNLOCK();
    return 1;
}
static long vk_trd_wait(int j) {
    if (vk_trd.done[j]) return vk_trd.done[j];
    TRD_LOCK();
    while (!vk_trd.done[j]) TRD_WAIT(cw);
    TRD_UNLOCK();
    return vk_trd.done[j];
}

/* contadores da ordem de camada (descritos em vk_ls_begin, abaixo) */
static struct {
    uint8_t *seen; int *np, *nd; int NL, E, on;
    long prompts, d[4], c[4];       /* soma dos distintos e camadas que chegaram na passada 1, 2, 4 e no fim */
    long pairs, ptime_pairs; double t_prod; int ptime;
    /* KATANA_Q4_PROF=3: espera depois de cada um dos 4 despachos residentes (gath, glu, down, scat), despachos e colunas
       com zeros dos ladrilhos parciais (glu, down) */
    double tq[4]; long ndisp, zg, zd; int on3;
} vkls;
/* estado do lote de uma camada para a subida das temporarias, que avanca entre os blocos dos frios da CPU */
static struct { Model *m; const Layer *L; int l, B, n, nxt, thr, off_v, ok; } vtp;

/* despacho dos especialistas de uma vaga (residente ou temporaria) para os tokens da tabela meta */
static int vk_moe_slot_run(const Layer *L, int l, int B, int v, KvkBuf sg, KvkBuf sd, uint32_t og, uint32_t od) {
    const int d = vtp.m->cfg.dim, H = vtp.m->cfg.hidden, n = vkbm.cnt[v], mo = vtp.off_v + 2 * vkbm.ofs[v];
    const uint32_t kg = gpu_kind(&L->eg[0]), kd = gpu_kind(&L->ed[0]);
    const size_t wg = gpu_wpr(&L->eg[0], d), wd = gpu_wpr(&L->ed[0], H);
    const int gp[4] = { d, B, n, mo };
    int ok = 1;
    (void)l;
    const KvkBuf gb[3] = { vkbm.xf, vkbm.xg, vkbm.meta };
    const int p3 = vkls.on3;
    double t0 = p3 ? now_sec() : 0, t1;
#define VKLS_Q(i) if (p3) { ok &= kvk_wait(); t1 = now_sec(); vkls.tq[i] += t1 - t0; t0 = t1; }
    ok &= kvk_dispatch(vkbm.gath32, gb, 3, gp, sizeof gp, (uint32_t)(((size_t)d * n + 255) / 256), 1, 1);
    VKLS_Q(0)
    ok &= vk_mm_pw(kg, sg, og, wg, vkbm.xg, vkb.hb, H, d, n, 0, 2);
    VKLS_Q(1)
    ok &= vk_mm_pw(kd, sd, od, wd, vkb.hb, vkbm.ys, d, H, n, 0, 1);
    VKLS_Q(2)
    ok &= vk_moe_scat(vkbm.ys, d, B, n, mo);
    VKLS_Q(3)
#undef VKLS_Q
    if (p3) {       /* ladrilhos como o vk_tile escolhe: glu 16 ou 32 colunas; down 16, 32 ou 64 */
        const int bg = n <= 16 ? 16 : 32, bd = n <= 16 ? 16 : n <= 64 ? 32 : 64;
        vkls.ndisp += 4; vkls.zg += (n + bg - 1) / bg * bg - n; vkls.zd += (n + bd - 1) / bd * bd - n;
    }
    return ok;
}

/* sobe e despacha as temporarias ja lidas, na ordem (a ordem das somas na GPU nao muda); block: espera todas.
   block: submete a cada 4 (ou no fim), para a GPU comecar sem esperar o resto. Sem block (gancho entre as fatias dos
   frios da CPU) nunca espera a placa: antes de abrir um buffer de comando, se o anel nao tem buffer livre sem esperar,
   sai (as subidas prontas ficam para a proxima chamada ou para o vk_tmp_pump(1) final); submete a cada 16 ou no fim.
   A ordem dos despachos nao muda (so o agrupamento em envios): a saida e a mesma bit a bit.
   A subida j vai para a vaga s = j % T (U subidas sobre T vagas); o grupo da tabela meta continua v = S + j */
static void vk_tmp_pump(int block) {
    const int l = vtp.l, S = gx.S, every = block ? 4 : 16;
    int sent = 0;
    while (vtp.nxt < vtp.n) {
        const int j = vtp.nxt, v = S + j, s = j % vkbm.T;
        if (!block && sent % every == 0 && !kvk_open() && kvk_slots_free() == 0) { vkbm.n_yfull++; break; }
        if (vtp.thr) {
            if (!block && !vk_trd.done[j]) break;
            const double t0 = now_sec();
            const long r = vk_trd_wait(j);
            vkbm.t_tmp += now_sec() - t0;
            if (r > 0) {
                const size_t so = (size_t)j * (vkbm.tgb + vkbm.tdb);
                if (!kvk_buf_copy(vkbm.tg, (size_t)s * vkbm.tgb, vkbm.th, so, gx.bg[l])
                    || !kvk_buf_copy(vkbm.td, (size_t)s * vkbm.tdb, vkbm.th, so + vkbm.tgb, gx.bd[l])) die("falha ao subir especialista (Vulkan, lote)");
            } else {            /* falhou a leitura: espera o pedido inteiro e segue pelo caminho comum */
                for (int t = 0; t < vtp.n; t++) vk_trd_wait(t);
                vtp.thr = 0;
                vk_moe_tmp_load(vtp.m, vtp.L, l, vkbm.tmpe[j], s);
            }
        } else {
            const double t0 = now_sec();
            vk_moe_tmp_load(vtp.m, vtp.L, l, vkbm.tmpe[j], s);
            vkbm.t_tmp += now_sec() - t0;
        }
        vtp.ok &= vk_moe_slot_run(vtp.L, l, vtp.B, v, vkbm.tg, vkbm.td, (uint32_t)((size_t)s * (vkbm.tgb / 4)), (uint32_t)((size_t)s * (vkbm.tdb / 4)));
        vkbm.n_reuse += j >= vkbm.T;
        vtp.nxt++;
        if (++sent % every == 0 && !kvk_flush()) die("falha na execucao em Vulkan (MoE do lote)");
    }
    if (sent % every && !kvk_flush()) die("falha na execucao em Vulkan (MoE do lote)");
}

/* gancho dos frios da CPU: sobe as temporarias ja lidas; conta o tempo e as vagas subidas ali (o tempo sai do dos frios) */
static void vk_tmp_pump0(void) {
    const double t0 = now_sec();
    const int n0 = vtp.nxt;
    KvkStats a, b; kvk_stats(&a);
    vk_tmp_pump(0);
    kvk_stats(&b);
    vkbm.n_ysub += (long)(b.submits - a.submits);
    vkbm.n_yup += vtp.nxt - n0; vkbm.n_ycall++;
    vkbm.t_yield += now_sec() - t0;
}
/* faltas de pagina graves do processo inteiro ate agora (0 onde nao ha getrusage) */
static long majflt_now(void) {
#ifdef _WIN32
    return 0;
#else
    struct rusage ru;
    return getrusage(RUSAGE_SELF, &ru) == 0 ? (long)ru.ru_majflt : 0;
#endif
}
/* frios do lote na CPU (blocos de ate GPU_BMAX tokens), somados em vkbm.xc; *nc vira 0. Entre os blocos, sobe as
   temporarias que a thread ja leu */
static void vk_moe_cold_cpu(Model *m, const Layer *L, int l, int B, int *pnc) {
    const int d = m->cfg.dim, nc = *pnc;
    if (nc <= 0) return;
    double tc = 0;
    const long mf0 = majflt_now();
    memset(vkbm.xc, 0, (size_t)d * B * sizeof(float));
    int p = 0;
    if (vk_moe_cold_fn) {       /* a conta do modelo: entre as partes dela sobem as temporarias que a thread ja leu */
        vk_tmp_pump(0);
        const double t0 = now_sec(), ty = vkbm.t_yield;
        vk_moe_cold_fn(m, L, l, B, vkbm.ce, vkbm.cb, vkbm.cw, nc, vkbm.xc, vk_tmp_pump0);
        tc = now_sec() - t0 - (vkbm.t_yield - ty);
        p = nc;
    }
    while (p < nc) {
        vk_tmp_pump(0);
        const double t0 = now_sec();
        const int b0 = vkbm.cb[p];
        int q = p;
        while (q < nc && vkbm.cb[q] < b0 + GPU_BMAX) q++;
        static int xi[GPU_BMAX * 64];
        for (int i = p; i < q; i++) xi[i - p] = vkbm.cb[i] - b0;
        const int nb = vkbm.cb[q - 1] - b0 + 1;
        moe_cpu_multi(m, L, vkbm.ce + p, xi, q - p, nb, vkbm.xn + (size_t)b0 * d, vkbm.outs);
        for (int i = p; i < q; i++) {
            const float w = vkbm.cw[i], *o = vkbm.outs + (size_t)(i - p) * d;
            const int b = vkbm.cb[i];
            for (int r = 0; r < d; r++) vkbm.xc[(size_t)r * B + b] += w * o[r];
        }
        p = q;
        tc += now_sec() - t0;
    }
    gx.cpu_runs += nc;
    gx.t_cpu += tc; vkbm.t_cpu += tc;
    vkbm.n_majf += majflt_now() - mf0;
    vkbm.cdone = 1; *pnc = 0;
    (void)l;
}

/* divisao dos frios entre a CPU e as vagas temporarias por tempo estimado: a placa sobe um especialista em
   bytes / VK_UP_BPS; a CPU gasta bytes * (VK_CPU_SE + VK_CPU_SP * pares) com ele (abrir os pesos e pago por especialista,
   nao por par). Os frios vao para as vagas dos mais usados para os menos usados enquanto isso encurta a fase dos
   especialistas: a subida n+1 entra se n+1 subidas ainda cabem no tempo da CPU de antes dela (ate U subidas por camada). Constantes fixas (medidas na
   maquina de referencia, docs/handoff.md, W9 P2), nao medidas na execucao: o mesmo prompt da a mesma colocacao (e a
   mesma saida) em toda execucao. VK_CPU_SE/SP: a medida do P1 vezes ~1.25 (com as subidas concorrendo pela memoria o tempo
   dos frios da CPU subiu de 69 para 83-88 s no prompt longo). KATANA_VK_COLDMIN troca a regra por um minimo fixo de pares (testes). */
#define VK_UP_BPS 3.5e9
#define VK_CPU_SE 1.41e-10
#define VK_CPU_SP 7.06e-11
static int vk_tmp_pick(int l, int nc, int E, int U) {
    int ntmp = 0;
    for (int i = 0; i < nc; i++) vkbm.ccnt[vkbm.ce[i]]++;
    if (getenv("KATANA_VK_COLDMIN")) {
        while (ntmp < U) {
            int be = -1;
            for (int e = 0; e < E; e++) if (vkbm.ccnt[e] >= vkbm.cmin && (be < 0 || vkbm.ccnt[e] > vkbm.ccnt[be])) be = e;
            if (be < 0) break;
            vkbm.tmpe[ntmp] = be; vkbm.ccnt[be] = -1 - ntmp; ntmp++;
        }
        return ntmp;
    }
    const double eb = (double)(gx.bg[l] + gx.bd[l]), up = eb / VK_UP_BPS, se = eb * VK_CPU_SE, sp = eb * VK_CPU_SP;
    int ne = 0;
    for (int e = 0; e < E; e++) ne += vkbm.ccnt[e] > 0;
    double cpu = se * ne + sp * nc;
    while (ntmp < U && up * (ntmp + 1) < cpu) {
        int be = -1;
        for (int e = 0; e < E; e++) if (vkbm.ccnt[e] > 0 && (be < 0 || vkbm.ccnt[e] > vkbm.ccnt[be])) be = e;
        if (be < 0) break;
        cpu -= se + sp * vkbm.ccnt[be];
        vkbm.tmpe[ntmp] = be; vkbm.ccnt[be] = -1 - ntmp; ntmp++;
    }
    return ntmp;
}

/* contadores para a ordem de camada (docs/qwen4-layer-order-plan.md, L0): por camada, os especialistas distintos vistos
   desde o inicio do prompt (vk_ls_begin, chamado pelo modelo a cada prompt em lote) e quantas passadas a camada ja fez.
   Somados no processo: distintos depois da passada 1, 2, 4 e no fim (= subidas que a ordem de camada faria, uma por
   especialista por camada). vk_ls_ptime (KATANA_Q4_PROF=2): espera a placa antes e depois dos produtos dos residentes
   para medir o tempo deles (muda o ritmo, nao a saida) */
static int vk_ls_ptime;
static void vk_ls_end(void) {
    if (!vkls.on) return;
    for (int l = 0; l < vkls.NL; l++) if (vkls.np[l]) { vkls.d[3] += vkls.nd[l]; vkls.c[3]++; }
    vkls.prompts++; vkls.on = 0;
}
static void vk_ls_begin(int NL, int E) {
    vk_ls_end();
    if (!vkls.seen || vkls.NL != NL || vkls.E != E) {
        free(vkls.seen); free(vkls.np); free(vkls.nd);
        vkls.seen = xalloc((size_t)NL * E, 1); vkls.np = xalloc(NL, sizeof(int)); vkls.nd = xalloc(NL, sizeof(int));
        vkls.NL = NL; vkls.E = E;
    }
    memset(vkls.seen, 0, (size_t)NL * E); memset(vkls.np, 0, NL * sizeof(int)); memset(vkls.nd, 0, NL * sizeof(int));
    vkls.on = 1;
}
static void vk_ls_note(int l) {     /* fim do roteamento de uma passada da camada l */
    if (!vkls.on || l >= vkls.NL) return;
    const int k = ++vkls.np[l];
    const int i = k == 1 ? 0 : k == 2 ? 1 : k == 4 ? 2 : -1;
    if (i >= 0) { vkls.d[i] += vkls.nd[l]; vkls.c[i]++; }
}
static inline void vk_ls_seen(int l, int e) {
    if (!vkls.on || l >= vkls.NL) return;
    uint8_t *s = vkls.seen + (size_t)l * vkls.E + e;
    if (!*s) { *s = 1; vkls.nd[l]++; }
}
static void vk_ls_print(FILE *f) {
    vk_ls_end();
    if (!vkls.prompts) return;
    fprintf(f, "ordem de camada (contagem): %ld prompts; especialistas distintos por camada depois da passada 1 %.1f, 2 %.1f, 4 %.1f, no fim %.1f "
            "(camadas-prompt: %ld, %ld, %ld, %ld); subidas da ordem de camada %ld (%.0f por prompt)",
            vkls.prompts, vkls.c[0] ? (double)vkls.d[0] / vkls.c[0] : 0.0, vkls.c[1] ? (double)vkls.d[1] / vkls.c[1] : 0.0,
            vkls.c[2] ? (double)vkls.d[2] / vkls.c[2] : 0.0, vkls.c[3] ? (double)vkls.d[3] / vkls.c[3] : 0.0,
            vkls.c[0], vkls.c[1], vkls.c[2], vkls.c[3], vkls.d[3], (double)vkls.d[3] / vkls.prompts);
    if (vkls.ptime_pairs) fprintf(f, "; produtos dos residentes na placa %.2f s em %ld pares (%.1f us por par)", vkls.t_prod, vkls.ptime_pairs, 1e6 * vkls.t_prod / vkls.ptime_pairs);
    if (vkls.ndisp) {
        const double nv = vkls.ndisp / 4.0;
        fprintf(f, "; isolados (%ld despachos, %.0f vagas): gath %.2f s, glu %.2f s, down %.2f s, scat %.2f s (por vaga: %.1f, %.1f, %.1f, %.1f us;"
                " glu+down %.1f us); colunas com zeros glu %ld, down %ld", vkls.ndisp, nv, vkls.tq[0], vkls.tq[1], vkls.tq[2], vkls.tq[3],
                1e6 * vkls.tq[0] / nv, 1e6 * vkls.tq[1] / nv, 1e6 * vkls.tq[2] / nv, 1e6 * vkls.tq[3] / nv, 1e6 * (vkls.tq[1] + vkls.tq[2]) / nv, vkls.zg, vkls.zd);
    }
    fprintf(f, "\n");
}

static void vk_moe_n(Model *m, const Layer *L, int l, int B) {
    const Config *c = &m->cfg;
    const int d = c->dim, K = c->n_used, E = c->n_expert, H = c->hidden, Hs = c->n_shared * H;
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *st = gx.stamp + (size_t)l * gx.S;
    const struct { int n; float eps; int B; } rp = { d, c->eps, B };
    int ok = 1;
    const int xin = vk_moe_xin != NULL, sh = vk_moe_sh_n(m, L), xon = xin && vk_moe_xon;
    vk_moe_xon = 0;
    if (xin) {      /* entrada pronta na CPU: sobe transposta (se ainda nao esta na placa); vkb.xT fica com ela como ficaria com a leitura */
        tr_n(vkb.xT, vk_moe_xin, d, B);
        if (!xon) ok &= kvk_buf_write_q(vkbm.xf, 0, vkb.xT, (size_t)d * B * sizeof(float));
    } else {
        const KvkBuf rb[3] = { vkb.x, vkg.fn[l], vkbm.xf };
        ok &= kvk_dispatch(vkbm.rms32, rb, 3, &rp, sizeof rp, (uint32_t)((B + 7) / 8), 1, 1);
        if (vkm.rt) ok &= vk_mm_pw(T_F32, vkm.rw[l], 0, (size_t)d, vkbm.xf, vkbm.lg, E, d, B, 0, 1);
    }
    if (!ok) die("falha na execucao em Vulkan (MoE do lote)");
    const double ta = now_sec();
    if (!xin && !kvk_buf_read(vkbm.xf, 0, vkb.xT, (size_t)d * B * sizeof(float))) die("falha na execucao em Vulkan (leitura do lote)");
    if (!xin && vkm.rt && !kvk_buf_read(vkbm.lg, 0, vkbm.lgT, (size_t)E * B * sizeof(float))) die("falha na execucao em Vulkan (leitura do lote)");
    const double tb = now_sec();
    vkbm.t_rd += tb - ta;
    /* com xin nao houve leitura: espera a fila (a subida da entrada e o que o modelo enfileirou antes) para a regra abaixo valer */
    if (xin && !xon && gx.loader && !kvk_wait()) die("falha na execucao em Vulkan (MoE do lote)");
    if (gx.loader) loader_install(m);       /* fila vazia: as vagas podem ser reescritas */
    const uint64_t tick = ++gx.clock;
    int np = 0, nc = 0;
    static float *lcol;
    if (!lcol) lcol = xalloc(E, sizeof(float));
    const int U = vk_tmp_u();
    for (int v = 0; v <= gx.S + U; v++) vkbm.cnt[v] = 0;
    for (int b = 0; b < B; b++) {
        float *xn = vkbm.xn + (size_t)b * d;
        for (int i = 0; i < d; i++) xn[i] = vkb.xT[(size_t)i * B + b];
        memcpy(m->xb, xn, (size_t)d * sizeof(float));
        if (layer_tap && c->ssm_inner && !xin) layer_tap(l, vkq_posn + b, xn);      /* com xin o laco de camadas da CPU ja chamou */
        if (vk_moe_lgh) moe_lg_ext = vk_moe_lgh + (size_t)b * E;
        else if (vkm.rt) { for (int e = 0; e < E; e++) lcol[e] = vkbm.lgT[(size_t)e * B + b]; moe_lg_ext = lcol; }
        moe_route(m, L, l);
        moe_lg_ext = NULL;
        vkbm.sw[b] = sh ? shexp_gate_w(m, L) : 0.0f;
        for (int e = 0; e < E; e++) heat[e] *= gx.decay;
        for (int j = 0; j < K; j++) heat[moe.sel[j]] += 1.0f;
        for (int j = 0; j < K; j++) {
            const int e = moe.sel[j];
            int v = gx.slot[(size_t)l * E + e].slot;
            if (v >= 0) gx.hits++;
            else {
                gx.miss++;
                int cand = -1;
                for (int i = 0; i < gx.S; i++) {
                    if (own[i] < 0) { cand = i; break; }
                    if (st[i] == tick) continue;
                    if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
                }
                if (gx.loader) { if (cand >= 0 && own[cand] < 0) loader_request(l, e, E); }   /* lote: so vaga livre */
                else if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + 0.5f)) { expert_load(m, l, e, cand); v = cand; }
            }
            vk_ls_seen(l, e);
            if (v >= 0) { st[v] = tick; vkbm.pv[np] = v; vkbm.pb[np] = b; vkbm.pw[np++] = moe.w[j]; vkbm.cnt[v]++; }
            else { vkbm.ce[nc] = e; vkbm.cb[nc] = b; vkbm.cw[nc++] = moe.w[j]; }
        }
    }
    vk_ls_note(l);
    /* frios com mais pares no lote vao para as vagas temporarias (os mais usados primeiro, ate U subidas), pela divisao por tempo */
    int ntmp = 0;
    if (U && nc > 0) {
        ntmp = vk_tmp_pick(l, nc, E, U);
        int q = 0;
        for (int i = 0; i < nc; i++) {
            const int e = vkbm.ce[i], c0 = vkbm.ccnt[e];
            if (c0 < 0) { const int v = gx.S - 1 - c0; vkbm.pv[np] = v; vkbm.pb[np] = vkbm.cb[i]; vkbm.pw[np++] = vkbm.cw[i]; vkbm.cnt[v]++; }
            else { vkbm.ce[q] = e; vkbm.cb[q] = vkbm.cb[i]; vkbm.cw[q++] = vkbm.cw[i]; }
        }
        memset(vkbm.ccnt, 0, (size_t)E * sizeof(int));
        vkbm.n_tmp += nc - q; vkbm.n_tmpe += ntmp;
        nc = q;
    }
    if (nc > 0) {       /* frios que ficam na CPU: quantos especialistas distintos e quantos pares cada um */
        for (int i = 0; i < nc; i++) vkbm.ccnt[vkbm.ce[i]]++;
        for (int e = 0; e < E; e++) {
            const int k = vkbm.ccnt[e];
            if (!k) continue;
            vkbm.n_cexp++;
            vkbm.n_chist[k == 1 ? 0 : k == 2 ? 1 : k <= 4 ? 2 : k <= 6 ? 3 : 4]++;
            vkbm.ccnt[e] = 0;
        }
    }
    const int nv = gx.S + ntmp;
    const double tc = now_sec();
    vkbm.t_route += tc - tb; vkbm.n_hot += np; vkbm.n_cold += nc;
    /* a leitura dos temporarios comeca ja, enquanto os quentes sao gravados e rodam */
    int thr = 0;
    if (ntmp > 0 && gx.pf && gx.pf[l]) {
        if (!vkbm.pf[l]) {
            char fn[1100];
            snprintf(fn, sizeof fn, "%s/L%03d.exps.bin", shards.dir, l);
            vkbm.pf[l] = fopen(fn, "rb");
            if (vkbm.pf[l]) setvbuf(vkbm.pf[l], NULL, _IONBF, 0);
        }
        if (vkbm.pf[l]) thr = vk_trd_start(l, ntmp);
    }
    /* meta: [compartilhado: (b, sw)] [por vaga: (b, w)...] [frios somados: (b, 1)] */
    uint32_t *mt = vkbm.mt;
    const int off_sh = 0, off_v = 2 * B;
    for (int b = 0; b < B; b++) { mt[2 * b] = (uint32_t)b; memcpy(&mt[2 * b + 1], &vkbm.sw[b], 4); }
    int acc = 0;
    for (int v = 0; v < nv; v++) { vkbm.ofs[v] = acc; acc += vkbm.cnt[v]; }
    for (int v = 0; v < nv; v++) vkbm.cnt[v] = 0;
    for (int p = 0; p < np; p++) {
        const int v = vkbm.pv[p], k = vkbm.ofs[v] + vkbm.cnt[v]++;
        mt[off_v + 2 * k] = (uint32_t)vkbm.pb[p]; memcpy(&mt[off_v + 2 * k + 1], &vkbm.pw[p], 4);
    }
    const int off_c = off_v + 2 * np;
    vkbm.off_c = off_c; vkbm.cdone = 0;
    const float one = 1.0f;
    for (int b = 0; b < B; b++) { mt[off_c + 2 * b] = (uint32_t)b; memcpy(&mt[off_c + 2 * b + 1], &one, 4); }
    ok &= kvk_buf_write_q(vkbm.meta, 0, mt, (size_t)(off_c + 2 * B) * 4);
    if (sh) {
        ok &= vk_mm_p(&L->sg, vkbm.xf, vkb.hb, Hs, d, B, 0, 2);
        ok &= vk_mm_p(&L->sd, vkb.hb, vkbm.ys, d, Hs, B, 0, 1);
        ok &= vk_moe_scat(vkbm.ys, d, B, B, off_sh);
    }
    vtp.m = m; vtp.L = L; vtp.l = l; vtp.B = B; vtp.n = ntmp; vtp.nxt = 0; vtp.thr = thr; vtp.off_v = off_v; vtp.ok = 1;
    double tpr = 0;
    if (vk_ls_ptime) { ok &= kvk_wait(); tpr = now_sec(); }
    vkls.on3 = vk_ls_ptime >= 3;
    for (int v = 0; v < gx.S && ok; v++) {      /* residentes */
        if (!vkbm.cnt[v]) continue;
        if (vk_ls_ptime) vkls.ptime_pairs += vkbm.cnt[v];
        ok &= vk_moe_slot_run(L, l, B, v, vk_sg[l], vk_sd[l], (uint32_t)((size_t)v * (gx.bg[l] / 4)), (uint32_t)((size_t)v * (gx.bd[l] / 4)));
    }
    vkls.on3 = 0;
    if (vk_ls_ptime) { ok &= kvk_wait(); vkls.t_prod += now_sec() - tpr; }
    if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (MoE do lote)");
    /* temporarias e frios da CPU ao mesmo tempo: entre os blocos da CPU sobem as que ja foram lidas (a GPU copia e
       calcula enquanto a CPU calcula) */
    vk_tmp_pump(0);
    vk_moe_cold_cpu(m, L, l, B, &nc);
    const double tp = now_sec();
    vk_tmp_pump(1);
    const double tq = now_sec();
    vkbm.t_pump += tq - tp;
    if (!vtp.ok) die("falha na execucao em Vulkan (MoE do lote)");
    if (vkbm.cdone) {
        vkbm.cdone = 0;
        if (!kvk_buf_write_q(vkbm.yc, 0, vkbm.xc, (size_t)d * B * sizeof(float)) || !vk_moe_scat(vkbm.yc, d, B, B, vkbm.off_c))
            die("falha na execucao em Vulkan (MoE do lote, CPU)");
        vkbm.t_csum += now_sec() - tq;
    }
}

static int gx_host_layer(int l) { return gpu.vk ? (vk_sg && vk_sg[l].b) : (gx.sg && gx.sg[l]); }

/* ---------- cache de especialistas em Vulkan no modo hibrido (camadas na CPU: MLA) ----------
   Vagas so nas camadas MoE (as densas iniciais e os compartilhados ja subiram como matrizes normais).
   Por camada: a entrada sobe, os quentes rodam em dois lancamentos (gate/up+SiLU e down, tabela em vkm.meta),
   o compartilhado na GPU, os frios na CPU ao mesmo tempo; uma leitura traz as saidas e a CPU soma pesado. */
static int vk_host_moe_setup(Model *m, size_t S, size_t per, size_t work) {
    const Config *c = &m->cfg;
    const int NL = c->n_layers, K = c->n_used;
    const size_t d = c->dim, H = c->hidden, Hs = (size_t)c->n_shared * H;
    int fail = 0;
    vk_sg = xalloc(NL, sizeof(KvkBuf)); vk_sd = xalloc(NL, sizeof(KvkBuf));
    for (int l = 0; l < NL && !fail; l++) {
        if (!m->layers[l].eg) continue;
        vk_sg[l] = kvk_buf_create(S * gx.bg[l], KVK_USAGE_RW);
        vk_sd[l] = kvk_buf_create(S * gx.bd[l], KVK_USAGE_RW);
        if (!vk_sg[l].b || !vk_sd[l].b) fail = 1;
    }
    vkm.hb = vk_wk(((size_t)K * H + 128) * 4, &fail); vkm.bt = vk_wk((size_t)(K + 1) * d * 4, &fail);
    vkm.meta = vk_wk((size_t)8 * (K + 1) * 4, &fail); vkm.hs = vk_wk((Hs + 128) * 4, &fail);
    if (!fail) {    /* reserva a memoria agora, fora do primeiro token */
        for (int l = 0; l < NL; l++) if (vk_sg[l].b) {
            void *z = calloc(1, gx.bg[l] > gx.bd[l] ? gx.bg[l] : gx.bd[l]);
            for (size_t v = 0; v < S && z && !fail; v++)
                if (!kvk_buf_write_q(vk_sg[l], v * gx.bg[l], z, gx.bg[l]) || !kvk_buf_write_q(vk_sd[l], v * gx.bd[l], z, gx.bd[l])) fail = 1;
            free(z);
        }
        if (!kvk_wait()) fail = 1;
    }
    if (fail) {
        fprintf(stderr, "Vulkan: sem memoria para o cache de especialistas (%s)\n", kvk_error());
        for (int l = 0; l < NL; l++) { if (vk_sg[l].b) kvk_buf_destroy(&vk_sg[l]); if (vk_sd[l].b) kvk_buf_destroy(&vk_sd[l]); }
        KvkBuf *all[4] = { &vkm.hb, &vkm.bt, &vkm.meta, &vkm.hs };
        for (int i = 0; i < 4; i++) if (all[i]->b) kvk_buf_destroy(all[i]);
        free(vk_sg); free(vk_sd); vk_sg = vk_sd = NULL;
        return 0;
    }
    gpu.used += S * per + work;
    gx.S = (int)S;
    gx.xn = xalloc(d, sizeof(float)); gx.hout = xalloc((size_t)(K + 1) * d, sizeof(float));
    moe_tables(m, S, per);
    return 1;
}

static void vk_host_moe_ffn(Model *m, const Layer *L, int l, float *out) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, K = c->n_used, E = c->n_expert, Hs = c->n_shared * H;
    static const int zero[MOE_KMAX];
    int cpu_e[MOE_KMAX], cpu_j[MOE_KMAX], hit_j[MOE_KMAX], n_cpu = 0, R = 0;
    uint32_t meta[6 * MOE_KMAX];
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *st = gx.stamp + (size_t)l * gx.S;
    const int has_sh = L->sg.q || L->sg.f;
    const int sh_gpu = has_sh && L->sg.gbuf && L->sd.gbuf && (L->sg.pair || L->su.gbuf);
    if (gx.loader) loader_install(m);
    int ok = kvk_buf_write_q(gpu.vxb, 0, m->xb, (size_t)d * sizeof(float));
    const uint64_t tick = ++gx.clock;
    moe_route(m, L, l);
    for (int e = 0; e < E; e++) heat[e] *= gx.decay;
    for (int j = 0; j < K; j++) heat[moe.sel[j]] += 1.0f;
    for (int j = 0; j < K; j++) {
        const int e = moe.sel[j];
        int v = gx.slot[(size_t)l * E + e].slot;
        if (v >= 0) gx.hits++;
        else {
            gx.miss++;
            int cand = -1;      /* vaga livre, ou o residente mais frio que nao e deste token */
            for (int i = 0; i < gx.S; i++) {
                if (own[i] < 0) { cand = i; break; }
                if (st[i] == tick) continue;
                if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
            }
            if (gx.loader) {
                if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + gx.swap_margin)) loader_request(l, e, E);
            } else if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + 0.5f)) {
                expert_load(m, l, e, cand); v = cand;
            }
        }
        if (v >= 0) {
            uint32_t *t = meta + 6 * R;
            st[v] = tick;
            t[0] = (uint32_t)((size_t)v * (gx.bg[l] / 4)); t[1] = 0; t[2] = (uint32_t)R;
            t[3] = (uint32_t)((size_t)v * (gx.bd[l] / 4)); t[4] = (uint32_t)R; t[5] = (uint32_t)R;
            hit_j[R++] = j;
        } else { cpu_e[n_cpu] = e; cpu_j[n_cpu++] = j; }
    }
    gprof.lay++; gprof.allhit += n_cpu == 0; m_nused = K;
    if (R > 0) {            /* quentes nas linhas 0..R-1 de bt */
        const uint32_t kg = gpu_kind(&L->eg[0]), kd = gpu_kind(&L->ed[0]);
        ok &= kvk_buf_write_q(vkm.meta, 0, meta, (size_t)6 * R * 4);
        ok &= vk_gmv_multi(kg, vk_sg[l], gpu.vxb, vkm.hb, vkm.meta, H, d, 1, R, 0, H, 0);
        ok &= vk_gmv_multi(kd, vk_sd[l], vkm.hb, vkm.bt, vkm.meta, d, H, 0, R, H, d, 3);
    }
    if (sh_gpu) {           /* compartilhado na linha R de bt */
        if (L->sg.pair) ok &= vk_gmv_ex(&L->sg, gpu.vxb, vkm.hs, gpu.vxb, Hs, d, 0, 1);
        else {
            ok &= vk_gmv_ex(&L->sg, gpu.vxb, vkm.hs, gpu.vxb, Hs, d, 0, 0);
            ok &= vk_gmv_ex(&L->su, gpu.vxb, vkm.hs, gpu.vxb, Hs, d, 2, 0);
        }
        ok &= vk_gmv_raw(gpu_kind(&L->sd), *(const KvkBuf *)L->sd.gbuf, vkm.hs, vkm.bt, gpu.vxb, d, Hs, 0, 0, L->sd.gs, L->sd.go, 0, R * d);
    }
    if (!ok || !kvk_flush()) die("falha na execucao em Vulkan (MoE)");
    if (n_cpu > 0) {    /* os frios, na CPU, enquanto a GPU trabalha */
        const double t0 = now_sec();
        moe_cpu_multi(m, L, cpu_e, zero, n_cpu, 1, m->xb, gx.cpu_out);
        gx.cpu_runs += n_cpu;
        gx.t_cpu += now_sec() - t0; gprof.t_cold += now_sec() - t0;
    }
    const int nr = R + sh_gpu;
    if (nr > 0 && !kvk_buf_read(vkm.bt, 0, gx.hout, (size_t)nr * d * sizeof(float))) die("falha na execucao em Vulkan (leitura MoE)");
    for (int i = 0; i < R; i++) {
        const float w = moe.w[hit_j[i]], *o = gx.hout + (size_t)i * d;
        for (int k = 0; k < d; k++) out[k] += w * o[k];
    }
    for (int i = 0; i < n_cpu; i++) {
        const float w = moe.w[cpu_j[i]], *o = gx.cpu_out + (size_t)i * d;
        for (int k = 0; k < d; k++) out[k] += w * o[k];
    }
    if (has_sh) {
        const float gw = shexp_gate_w(m, L);
        const float *so = sh_gpu ? gx.hout + (size_t)R * d : m->xb2;
        if (!sh_gpu) shexp_cpu(m, L);
        for (int k = 0; k < d; k++) out[k] += gw * so[k];
    }
}

/* gate/up e down das R faixas (vaga, token) descritas em gx.bmeta, sobre a entrada xin; saidas nas linhas 0..R-1 de gx.bt */
static void gx_run(const Layer *L, int l, int R, clh xin) {
    const Config *c = &gx.m->cfg;
    const KSet *k1 = &gpu.set[gpu.n_sets - 1];
    const int d = c->dim, H = c->hidden;
    const size_t rpH = ((size_t)H + 127) & ~(size_t)127, rpd = ((size_t)d + 127) & ~(size_t)127;
    {   /* gate e up das R faixas: bh[r*H + i] = silu(gate) * up */
        const uint32_t kind = gpu_kind(&L->eg[0]);
        clh k = kind == T_F32 ? k1->kp_f32 : kind == T_Q4_K ? k1->kp_q4k : kind == T_Q5_K ? k1->kp_q5k : kind == T_Q6_K ? k1->kp_q6k : k1->kp_q8;
        const size_t tp = rpH / k1->nr, threads = tp * R;
        const int nb = kind == T_F32 ? 1 : kind == T_Q8_0 ? d / 32 : d / 256;
        const int nseg = gpu_nseg(threads, nb, k1->nr * 2);
        ka_m(k, 0, gx.sg[l]); ka_m(k, 1, xin); ka_m(k, 2, gx.bh);
        ka_m(k, 3, xin); ka_m(k, 4, gpu.bsx ? gpu.bsx : xin);
        ka_i(k, 5, d); ka_i(k, 6, 8); ka_i(k, 7, H); ka_i(k, 8, nseg); ka_i(k, 9, 1); ka_i(k, 10, 0);
        ka_m(k, 11, gx.bmeta); ka_i(k, 12, (int)tp); ka_i(k, 13, d); ka_i(k, 14, H); ka_i(k, 15, 0);
        prof_elems = 2.0 * H * d * R;
        krun2(k, threads, (size_t)nseg);
        ka_i(k, 12, 0);
    }
    {   /* down das R faixas: bt[(b*K + j)*d + i] */
        const uint32_t kind = gpu_kind(&L->ed[0]);
        clh k = kind == T_F32 ? k1->k_f32 : kind == T_Q4_K ? k1->k_q4k : kind == T_Q5_K ? k1->k_q5k : kind == T_Q6_K ? k1->k_q6k : k1->k_q8;
        const size_t tp = rpd / k1->nr, threads = tp * R;
        const int nb = kind == T_F32 ? 1 : kind == T_Q8_0 ? H / 32 : H / 256;
        const int nseg = gpu_nseg(threads, nb, k1->nr);
        ka_m(k, 0, gx.sd[l]); ka_m(k, 1, gx.bh); ka_m(k, 2, gx.bt);
        ka_m(k, 3, gx.bh); ka_m(k, 4, gpu.bsx ? gpu.bsx : gx.bh);
        ka_i(k, 5, H); ka_i(k, 6, 0); ka_i(k, 7, d); ka_i(k, 8, nseg); ka_i(k, 9, 1); ka_i(k, 10, 0);
        ka_m(k, 11, gx.bmeta); ka_i(k, 12, (int)tp); ka_i(k, 13, H); ka_i(k, 14, d); ka_i(k, 15, 3);
        prof_elems = (double)H * d * R;
        krun2(k, threads, (size_t)nseg);
        ka_i(k, 12, 0);
    }
}

/* Feed-forward MoE da camada l com a atencao na GPU, para os B tokens do lote:
     x_b += soma_k w_k * down_k(silu(gate_k xb_b) * up_k xb_b)
   Cada especialista tem um "calor" (usos recentes, com decaimento). Os que estao na VRAM rodam
   na GPU: cada par (token, especialista) e uma faixa, e todas as faixas do lote saem em um
   lancamento. Um que esta fora roda na CPU, direto do arquivo mapeado, enquanto a GPU faz a
   parte dela; se estiver mais quente que o mais frio dos residentes, a thread carregadora o
   traz. Assim a VRAM converge para os especialistas do assunto sem ficar trocando.
   Os vetores do host usados em copias sem bloqueio (tabelas, pesos, entradas, saidas da CPU)
   so sao reescritos depois da proxima leitura bloqueante, quando a fila ja esvaziou. */
static void gpu_moe_ffn(Model *m, const KSet *ks, const Layer *L, int l) {
    const Config *c = &m->cfg;
    const int d = c->dim, H = c->hidden, K = c->n_used, E = c->n_expert, B = ks->nb;
    static int cpu_e[MOE_NMAX], cpu_x[MOE_NMAX], cpu_row[MOE_NMAX];
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *st = gx.stamp + (size_t)l * gx.S;
    int R = 0, n_cpu = 0;
    /* a entrada desce para a CPU escolher os especialistas */
    if (B == 1) gerr |= gread(gpu.bxb, (size_t)d * sizeof(float), gx.xn);
    else {
        gerr |= gread(gpu.bxb, (size_t)d * B * sizeof(float), gpu.xT);
        for (int b = 0; b < B; b++) for (int i = 0; i < d; i++) gx.xn[(size_t)b * d + i] = gpu.xT[(size_t)i * B + b];
    }
    if (gerr) die("falha na execucao em GPU");
    if (gx.loader) loader_install(m);
    if (L->sg.gbuf) {   /* compartilhado (denso, sempre ativo): x += down(silu(gate) * up), enquanto a CPU roteia */
        const int Hs = c->n_shared * H;
        g_bsum(ks, gpu.bxb, d, &L->sg, &L->su, NULL);
        if (L->sg.pair) gmv_glu(ks, &L->sg, gpu.bxb, gpu.bhb, Hs, d);
        else { gmv(ks, &L->sg, gpu.bxb, gpu.bhb, NULL, Hs, d, 0); gmv(ks, &L->su, gpu.bxb, gpu.bhb, NULL, Hs, d, 2); }
        g_bsum(ks, gpu.bhb, Hs, &L->sd, NULL, NULL);
        gmv(ks, &L->sd, gpu.bhb, gpu.bx, NULL, d, Hs, 1);
        cl.Flush(gpu.queue);
    }
    const uint64_t tick = ++gx.clock;
    for (int b = 0; b < B; b++) {
        memcpy(m->xb, gx.xn + (size_t)b * d, (size_t)d * sizeof(float));
        moe_route(m, L, l);
        for (int e = 0; e < E; e++) heat[e] *= gx.decay;
        for (int j = 0; j < K; j++) heat[moe.sel[j]] += 1.0f;
        for (int j = 0; j < K; j++) {
            const int e = moe.sel[j], orow = b * K + j;      /* posicao (token, escolha) */
            int v = gx.slot[(size_t)l * E + e].slot;
            gx.w[orow] = moe.w[j];
            if (v >= 0) gx.hits++;
            else {
                gx.miss++;
                int cand = -1;      /* vaga livre, ou o residente mais frio que nao e deste lote */
                for (int i = 0; i < gx.S; i++) {
                    if (own[i] < 0) { cand = i; break; }
                    if (st[i] == tick) continue;
                    if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
                }
                if (gx.loader) {    /* roda na CPU agora; se merecer, sobe num proximo token */
                    /* em lote (prompt) so ocupa vaga livre: nao expulsa os especialistas da geracao */
                    if (cand >= 0 && (own[cand] < 0 || (B == 1 && heat[e] > heat[own[cand]] + gx.swap_margin))) loader_request(l, e, E);
                } else if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + 0.5f)) {
                    expert_load(m, l, e, cand); v = cand;
                }
            }
            if (v >= 0) {
                st[v] = tick;
                uint32_t *t = gx.meta + 6 * R;      /* gate/up: (vaga, token, faixa); down: (vaga, faixa, faixa) */
                t[0] = (uint32_t)((size_t)v * (gx.bg[l] / 4 / 32)); t[1] = (uint32_t)b; t[2] = (uint32_t)R;
                t[3] = (uint32_t)((size_t)v * (gx.bd[l] / 4 / 32)); t[4] = (uint32_t)R; t[5] = (uint32_t)R;
                gx.rowi[orow] = (uint32_t)R;        /* a saida fica na linha R de bt */
                R++;
            } else { cpu_e[n_cpu] = e; cpu_x[n_cpu] = b; cpu_row[n_cpu++] = orow; }
        }
    }
    /* saidas da CPU ocupam as linhas de bt logo depois das R da GPU; faixas, pesos e linhas
       sobem numa copia so */
    for (int j = 0; j < n_cpu; j++) gx.rowi[cpu_row[j]] = (uint32_t)(R + j);
    memcpy(gx.meta + 6 * R, gx.w, (size_t)B * K * sizeof(float));
    memcpy(gx.meta + 6 * R + B * K, gx.rowi, (size_t)B * K * sizeof(uint32_t));
    gerr |= cl.EnqueueWriteBuffer(gpu.queue, gx.bmeta, 0, 0, ((size_t)6 * R + 2 * (size_t)B * K) * 4, gx.meta, 0, NULL, NULL);
    if (R > 0) {
        if (B > 1) gerr |= cl.EnqueueWriteBuffer(gpu.queue, gx.bxn, 0, 0, (size_t)B * d * sizeof(float), gx.xn, 0, NULL, NULL);
        gx_run(L, l, R, B > 1 ? gx.bxn : gpu.bxb);
    }
    if (n_cpu > 0) {    /* os frios, na CPU, enquanto a GPU trabalha */
        const double t0 = now_sec();
        cl.Flush(gpu.queue);
        moe_cpu_multi(m, L, cpu_e, cpu_x, n_cpu, B, gx.xn, gx.cpu_out);
        gerr |= cl.EnqueueWriteBuffer(gpu.queue, gx.bt, 0, (size_t)R * d * sizeof(float), (size_t)n_cpu * d * sizeof(float), gx.cpu_out, 0, NULL, NULL);
        gx.cpu_runs += n_cpu;
        gx.t_cpu += now_sec() - t0;
    }
    clh k = ks->k_moe_sum;
    ka_m(k, 0, gpu.bx); ka_m(k, 1, gx.bt); ka_m(k, 2, gx.bmeta); ka_i(k, 3, 6 * R); ka_i(k, 4, K); ka_i(k, 5, d); ka_i(k, 6, B);
    krun(k, (size_t)d * B);
}

/* Feed-forward MoE da camada l com as camadas na CPU (modo hibrido: MLA e DeltaNet), um token, entrada em m->xb.
   A entrada sobe uma vez; o compartilhado (inteiro na VRAM) e os especialistas quentes rodam na GPU enquanto
   a CPU roteia e roda os frios; as saidas descem numa leitura e a soma pesada (com o portao do compartilhado,
   se houver) e acumulada em out.
   Mesmo calor, vagas e thread carregadora do grafo completo. */
static void vk_host_moe_ffn(Model *m, const Layer *L, int l, float *out);
static void host_moe_ffn(Model *m, const Layer *L, int l, float *out) {
    const Config *c = &m->cfg;
    const KSet *k1 = &gpu.set[gpu.n_sets - 1];
    const int d = c->dim, K = c->n_used, E = c->n_expert, Hs = c->n_shared * c->hidden;
    static const int zero[MOE_KMAX];
    int cpu_e[MOE_KMAX], cpu_j[MOE_KMAX], hit_j[MOE_KMAX], n_cpu = 0, R = 0;
    float *heat = gx.heat + (size_t)l * E;
    int *own = gx.owner + (size_t)l * gx.S;
    uint64_t *st = gx.stamp + (size_t)l * gx.S;
    const int has_sh = L->sg.q || L->sg.f;
    if (gpu.vk) { vk_host_moe_ffn(m, L, l, out); return; }
    const int sh_gpu = has_sh && L->sg.gbuf && L->su.gbuf && L->sd.gbuf && gx.bsh;
    gerr |= cl.Finish(gpu.queue);       /* fila vazia: as vagas podem ser reescritas */
    if (gx.loader) loader_install(m);
    gerr |= cl.EnqueueWriteBuffer(gpu.queue, gpu.xbuf, 0, 0, (size_t)d * sizeof(float), m->xb, 0, NULL, NULL);
    if (sh_gpu) {
        if (L->sg.pair) gmv_glu(k1, &L->sg, gpu.xbuf, gx.bsh, Hs, d);
        else { gmv(k1, &L->sg, gpu.xbuf, gx.bsh, NULL, Hs, d, 0); gmv(k1, &L->su, gpu.xbuf, gx.bsh, NULL, Hs, d, 2); }
        gmv(k1, &L->sd, gx.bsh, gx.bso, NULL, d, Hs, 0);
        cl.Flush(gpu.queue);
    }
    const uint64_t tick = ++gx.clock;
    moe_route(m, L, l);
    for (int e = 0; e < E; e++) heat[e] *= gx.decay;
    for (int j = 0; j < K; j++) heat[moe.sel[j]] += 1.0f;
    for (int j = 0; j < K; j++) {
        const int e = moe.sel[j];
        int v = gx.slot[(size_t)l * E + e].slot;
        if (v >= 0) gx.hits++;
        else {
            gx.miss++;
            int cand = -1;      /* vaga livre, ou o residente mais frio que nao e deste token */
            for (int i = 0; i < gx.S; i++) {
                if (own[i] < 0) { cand = i; break; }
                if (st[i] == tick) continue;
                if (cand < 0 || heat[own[i]] < heat[own[cand]]) cand = i;
            }
            if (gx.loader) {
                if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + gx.swap_margin)) loader_request(l, e, E);
            } else if (cand >= 0 && (own[cand] < 0 || heat[e] > heat[own[cand]] + 0.5f)) {
                expert_load(m, l, e, cand); v = cand;
            }
        }
        if (v >= 0) {
            uint32_t *t = gx.meta + 6 * R;
            st[v] = tick;
            t[0] = (uint32_t)((size_t)v * (gx.bg[l] / 4 / 32)); t[1] = 0; t[2] = (uint32_t)R;
            t[3] = (uint32_t)((size_t)v * (gx.bd[l] / 4 / 32)); t[4] = (uint32_t)R; t[5] = (uint32_t)R;
            hit_j[R++] = j;
        } else { cpu_e[n_cpu] = e; cpu_j[n_cpu++] = j; }
    }
    if (R > 0) {
        gerr |= cl.EnqueueWriteBuffer(gpu.queue, gx.bmeta, 0, 0, (size_t)6 * R * 4, gx.meta, 0, NULL, NULL);
        gx_run(L, l, R, gpu.xbuf);
        cl.Flush(gpu.queue);
    }
    if (n_cpu > 0) {    /* os frios, na CPU, enquanto a GPU trabalha */
        const double t0 = now_sec();
        moe_cpu_multi(m, L, cpu_e, zero, n_cpu, 1, m->xb, gx.cpu_out);
        gx.cpu_runs += n_cpu;
        gx.t_cpu += now_sec() - t0;
    }
    if (sh_gpu) gerr |= cl.EnqueueReadBuffer(gpu.queue, gx.bso, R == 0, 0, (size_t)d * sizeof(float), m->xb2, 0, NULL, NULL);
    if (R > 0) gerr |= gread(gx.bt, (size_t)R * d * sizeof(float), gx.hout);
    if (gerr) die("falha na execucao em GPU");
    for (int i = 0; i < R; i++) {
        const float w = moe.w[hit_j[i]], *o = gx.hout + (size_t)i * d;
        for (int k = 0; k < d; k++) out[k] += w * o[k];
    }
    for (int i = 0; i < n_cpu; i++) {
        const float w = moe.w[cpu_j[i]], *o = gx.cpu_out + (size_t)i * d;
        for (int k = 0; k < d; k++) out[k] += w * o[k];
    }
    if (has_sh) {
        const float gw = shexp_gate_w(m, L);
        if (!sh_gpu) shexp_cpu(m, L);
        for (int k = 0; k < d; k++) out[k] += gw * m->xb2[k];
    }
}

/* processa ks->nb tokens de uma vez (posicoes pos0, pos0+1, ...); devolve os logits do ultimo */
static float *gpu_forward_n(Model *m, const KSet *ks, const int *toks, int pos0, int want_logits) {
    const Config *c = &m->cfg;
    const int B = ks->nb, d = c->dim, hd = c->hd, H = c->hidden, ctx = c->ctx, nh = c->n_heads;
    const int kvd = c->n_kv * hd, group = nh / c->n_kv, tmax = pos0 + B, qd = nh * hd;
    const float scale = 1.0f / sqrtf((float)hd);
    const KSet *k1 = &gpu.set[gpu.n_sets - 1];

    for (int b = 0; b < B; b++) {       /* embeddings transpostos: xT[coluna*B + token] */
        embed_row(m, m->x, toks[b]);
        for (int i = 0; i < d; i++) gpu.xT[(size_t)i * B + b] = m->x[i];
    }
    gerr |= cl.EnqueueWriteBuffer(gpu.queue, gpu.bx, 1, 0, (size_t)d * B * sizeof(float), gpu.xT, 0, NULL, NULL);

    for (int l = 0; l < gpu.n_gl; l++) {
        const Layer *L = &m->layers[l];
        const int base = l * ctx * kvd;
        clh k;

        /* --- atencao --- */
        g_rms(ks, gpu.bx, gpu.an[l], gpu.bxb, d, c->eps);
        g_bsum(ks, gpu.bxb, d, &L->wq, &L->wk, &L->wv);
        const uint32_t kq = gpu_kind(&L->wq), kk = gpu_kind(&L->wk), kv = gpu_kind(&L->wv);
        if (ks->k_mv3 && kq >= T_Q4_K && kk >= T_Q4_K && kv >= T_Q4_K && d % 256 == 0) {
            /* q, k e v num lancamento so */
            const size_t rpq = ((size_t)qd + 127) & ~(size_t)127, rpk = ((size_t)kvd + 127) & ~(size_t)127;
            const int nseg = gpu_nseg(rpq + 2 * rpk, d / 256, 1);
            k = ks->k_mv3;
            ka_m(k, 0, L->wq.gbuf); ka_m(k, 1, L->wk.gbuf); ka_m(k, 2, L->wv.gbuf); ka_m(k, 3, gpu.bxb);
            ka_m(k, 4, c->qk_norm ? gx.bqn : gpu.bq); ka_m(k, 5, c->qk_norm ? gx.bkn : gpu.bk); ka_m(k, 6, gpu.bv);
            ka_i(k, 7, (int)kq); ka_i(k, 8, (int)kk); ka_i(k, 9, (int)kv);
            ka_i(k, 10, (int)rpq); ka_i(k, 11, (int)rpk);
            ka_i(k, 12, qd); ka_i(k, 13, kvd); ka_i(k, 14, kvd); ka_i(k, 15, d); ka_i(k, 16, nseg);
            prof_elems = (double)(qd + 2 * kvd) * d;
            krun2(k, rpq + 2 * rpk, (size_t)nseg);
        } else {
            gmv(ks, &L->wq, gpu.bxb, c->qk_norm ? gx.bqn : gpu.bq, NULL, qd, d, 0);
            gmv(ks, &L->wk, gpu.bxb, c->qk_norm ? gx.bkn : gpu.bk, NULL, kvd, d, 0);
            gmv(ks, &L->wv, gpu.bxb, gpu.bv, NULL, kvd, d, 0);
        }
        /* a norma RMS de q e k (vetor inteiro ou por cabeca) e feita dentro de qkv_post, que le
           q e k crus de bqn/bkn; com bias e norma juntos a soma dos quadrados ignoraria o bias,
           mas nenhuma arquitetura suportada tem os dois */
        if (ks->k_att1f && hd <= 256 && hd % 2 == 0) {
            /* um token: bias/norma, RoPE, gravacao no cache KV e a atencao num lancamento so */
            k = ks->k_att1f;
            ka_m(k, 0, c->qk_norm ? gx.bqn : gpu.bq); ka_m(k, 1, c->qk_norm ? gx.bkn : gpu.bk); ka_m(k, 2, gpu.bv);
            ka_m(k, 3, gpu.lbq[l] ? gpu.lbq[l] : gpu.bq); ka_m(k, 4, gpu.lbk[l] ? gpu.lbk[l] : gpu.bk);
            ka_m(k, 5, gpu.lbv[l] ? gpu.lbv[l] : gpu.bv);
            ka_m(k, 6, gpu.bkc); ka_m(k, 7, gpu.bvc); ka_m(k, 8, gpu.batt); ka_m(k, 9, gpu.bxb);
            ka_m(k, 10, gpu.bfreq); ka_m(k, 11, c->qk_norm ? gx.qn[l] : gpu.bq); ka_m(k, 12, c->qk_norm ? gx.kn[l] : gpu.bq);
            ka_i(k, 13, base); ka_i(k, 14, pos0); ka_i(k, 15, ctx); ka_i(k, 16, hd); ka_i(k, 17, kvd); ka_i(k, 18, group);
            ka_i(k, 19, c->rope_neox); ka_i(k, 20, (gpu.lbq[l] ? 1 : 0) | (gpu.lbk[l] ? 2 : 0) | (gpu.lbv[l] ? 4 : 0));
            ka_i(k, 21, c->qk_norm); ka_i(k, 22, qd); ka_f(k, 23, scale); ka_f(k, 24, c->eps);
            krun_local(k, (size_t)nh * hd, (size_t)hd);
        } else {
        k = ks->k_qkv;      /* bias + RoPE em q (no lugar) e k (no cache), v copiado para o cache */
        ka_m(k, 0, gpu.bq); ka_m(k, 1, c->qk_norm ? gx.bkn : gpu.bk); ka_m(k, 2, gpu.bv);
        ka_m(k, 16, c->qk_norm ? gx.bqn : gpu.bq); ka_m(k, 17, c->qk_norm ? gx.qn[l] : gpu.bq);
        ka_m(k, 18, c->qk_norm ? gx.kn[l] : gpu.bq); ka_i(k, 19, c->qk_norm); ka_f(k, 20, c->eps);
        ka_m(k, 3, gpu.lbq[l] ? gpu.lbq[l] : gpu.bq); ka_m(k, 4, gpu.lbk[l] ? gpu.lbk[l] : gpu.bk);
        ka_m(k, 5, gpu.lbv[l] ? gpu.lbv[l] : gpu.bv);
        ka_m(k, 6, gpu.bkc); ka_m(k, 7, gpu.bvc); ka_m(k, 8, gpu.bfreq);
        ka_i(k, 9, base); ka_i(k, 10, pos0); ka_i(k, 11, hd); ka_i(k, 12, c->rope_neox);
        ka_i(k, 13, (gpu.lbq[l] ? 1 : 0) | (gpu.lbk[l] ? 2 : 0) | (gpu.lbv[l] ? 4 : 0));
        ka_i(k, 14, qd); ka_i(k, 15, kvd);
        krun(k, (size_t)B * (qd / 2 + kvd / 2 + kvd));

        if (ks->k_att1 && hd <= 256) {      /* atencao inteira num lancamento */
            k = ks->k_att1;
            ka_m(k, 0, gpu.bq); ka_m(k, 1, gpu.bkc); ka_m(k, 2, gpu.bvc); ka_m(k, 3, gpu.batt); ka_m(k, 4, gpu.bxb);
            ka_i(k, 5, base); ka_i(k, 6, pos0); ka_i(k, 7, ctx); ka_i(k, 8, hd); ka_i(k, 9, kvd); ka_i(k, 10, group);
            ka_f(k, 11, scale);
            krun_local(k, (size_t)nh * hd, (size_t)hd);
        } else {
            k = ks->k_att_scores;
            ka_m(k, 0, gpu.bq); ka_m(k, 1, gpu.bkc); ka_m(k, 2, gpu.batt);
            ka_i(k, 3, base); ka_i(k, 4, pos0); ka_i(k, 5, tmax); ka_i(k, 6, ctx); ka_i(k, 7, hd);
            ka_i(k, 8, kvd); ka_i(k, 9, group); ka_i(k, 10, nh); ka_f(k, 11, scale);
            krun(k, (size_t)B * nh * tmax);
            k = ks->k_att_softmax;
            ka_m(k, 0, gpu.batt); ka_i(k, 1, pos0); ka_i(k, 2, ctx); ka_i(k, 3, nh);
            krun(k, (size_t)B * nh);
            k = ks->k_att_mix;
            ka_m(k, 0, gpu.batt); ka_m(k, 1, gpu.bvc); ka_m(k, 2, gpu.bxb);
            ka_i(k, 3, base); ka_i(k, 4, pos0); ka_i(k, 5, ctx); ka_i(k, 6, hd); ka_i(k, 7, kvd);
            ka_i(k, 8, group); ka_i(k, 9, nh);
            krun(k, (size_t)B * qd);
        }
        }
        g_bsum(ks, gpu.bxb, qd, &L->wo, NULL, NULL);
        gmv(ks, &L->wo, gpu.bxb, gpu.bx, gpu.lbo[l], d, qd, 1);           /* x += Wo*att (+bias) */

        /* --- feed-forward SwiGLU --- */
        g_rms(ks, gpu.bx, gpu.fn[l], gpu.bxb, d, c->eps);
        if (L->eg) {
            gpu_moe_ffn(m, ks, L, l);
            continue;
        }
        const int Hl = c->n_expert ? c->hidden_dense : H;      /* camada densa inicial de um MoE: largura propria */
        g_bsum(ks, gpu.bxb, d, &L->w_gate, &L->w_up, NULL);
        if (L->w_gate.pair) gmv_glu(ks, &L->w_gate, gpu.bxb, gpu.bhb, Hl, d);    /* hb = silu(gate) * up */
        else {
            gmv(ks, &L->w_gate, gpu.bxb, gpu.bhb, NULL, Hl, d, 0);        /* hb = gate */
            gmv(ks, &L->w_up, gpu.bxb, gpu.bhb, NULL, Hl, d, 2);          /* hb = silu(hb) * up */
        }
        g_bsum(ks, gpu.bhb, Hl, &L->w_down, NULL, NULL);
        gmv(ks, &L->w_down, gpu.bhb, gpu.bx, NULL, d, Hl, 1);             /* x += down */
        { static int fl = -1; if (fl < 0) fl = getenv("KATANA_FLUSH") ? atoi(getenv("KATANA_FLUSH")) : 0; if (fl > 0 && l % fl == fl - 1) cl.Flush(gpu.queue); }
    }

    /* o estado desce uma vez e a CPU faz o que nao esta na VRAM: as camadas restantes e,
       se for o caso, a projecao final */
    if (gpu.n_gl < c->n_layers || (want_logits && !m->lm_head.gbuf)) {
        float *lg = NULL;
        gerr |= gread(gpu.bx, (size_t)d * B * sizeof(float), gpu.xT);
        if (gerr) die("falha na execucao em GPU");
        for (int b = 0; b < B; b++) {
            for (int i = 0; i < d; i++) m->x[i] = gpu.xT[(size_t)i * B + b];
            cpu_layers(m, gpu.n_gl, c->n_layers, pos0 + b);
            if (want_logits && b == B - 1) {
                if (m->lm_head.gbuf) {      /* o estado sobe de novo so para a norma final e a projecao */
                    gerr |= cl.EnqueueWriteBuffer(gpu.queue, gpu.bx, 1, 0, (size_t)d * sizeof(float), m->x, 0, NULL, NULL);
                    g_rms(k1, gpu.bx, gpu.bon, gpu.bxb, d, c->eps);
                    gmv(k1, &m->lm_head, gpu.bxb, gpu.blog, NULL, c->vocab, d, 0);
                    gerr |= gread(gpu.blog, (size_t)c->vocab * sizeof(float), m->logits);
                    if (gerr) die("falha na execucao em GPU");
                    lg = m->logits;
                } else lg = cpu_head(m);
            }
        }
        return lg;
    }
    if (!want_logits) {     /* nada a ler: o trabalho fica na fila e a GPU segue em paralelo */
        if (gerr) die("falha na execucao em GPU");
        return NULL;
    }
    g_rms(ks, gpu.bx, gpu.bon, gpu.bxb, d, c->eps);
    if (gpu.want_all && B == 4 && gpu.blog4) {      /* logits das 4 posicoes, numa passada so */
        g_bsum(ks, gpu.bxb, d, &m->lm_head, NULL, NULL);
        gmv(ks, &m->lm_head, gpu.bxb, gpu.blog4, NULL, c->vocab, d, 0);
        gerr |= gread(gpu.blog4, (size_t)c->vocab * 4 * sizeof(float), gpu.logits_all);
        if (gerr) die("falha na execucao em GPU");
        return gpu.logits_all;
    }
    if (B > 1) {            /* so o ultimo token do lote precisa de logits */
        clh k = ks->k_gather;
        ka_m(k, 0, gpu.bxb); ka_m(k, 1, gpu.bq); ka_i(k, 2, B); ka_i(k, 3, B - 1);
        krun(k, (size_t)d);
    }
    gmv(k1, &m->lm_head, B > 1 ? gpu.bq : gpu.bxb, gpu.blog, NULL, c->vocab, d, 0);
    gerr |= gread(gpu.blog, (size_t)c->vocab * sizeof(float), m->logits);
    if (gerr) die("falha na execucao em GPU");
    return m->logits;
}

/* ================= forward (um token por vez, com KV cache) ================= */

/* Leitura antecipada: enquanto a CPU calcula a camada l, pede ao sistema as paginas da
   camada l+1 do arquivo mapeado (em outra thread, para nao esperar o disco). So liga quando
   o arquivo e grande em relacao a RAM (ou com KATANA_PREFETCH=1): ai as paginas de fato
   saem da memoria entre um token e outro. */
static int prefetch_on;

static void prefetch_setup(int64_t fsz) {
    uint64_t ram = 0;
#ifdef _WIN32
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) ram = ms.ullTotalPhys;
#else
    ram = (uint64_t)sysconf(_SC_PHYS_PAGES) * (uint64_t)sysconf(_SC_PAGE_SIZE);
#endif
    prefetch_on = getenv("KATANA_PREFETCH") ? atoi(getenv("KATANA_PREFETCH")) : (ram && (uint64_t)fsz > ram / 10 * 6);
}

#ifdef _WIN32
typedef struct { WIN32_MEMORY_RANGE_ENTRY r[7]; int n; } Prefetch;
static DWORD WINAPI prefetch_thread(LPVOID a) {
    Prefetch *pf = a;
    PrefetchVirtualMemory(GetCurrentProcess(), (ULONG_PTR)pf->n, pf->r, 0);
    free(pf);
    return 0;
}
#endif

static void layer_prefetch(const Model *m, int l) {
    const Config *c = &m->cfg;
    if (!prefetch_on || l >= c->n_layers) return;
    const Layer *L = &m->layers[l];
    const size_t d = c->dim, H = c->hidden, kvd = (size_t)c->n_kv * c->hd;
    const Mat *ms[7] = { &L->wq, &L->wk, &L->wv, &L->wo, &L->w_gate, &L->w_up, &L->w_down };
    const size_t rows[7] = { d, kvd, kvd, d, H, H, d };
#ifdef _WIN32
    Prefetch *pf = malloc(sizeof *pf);
    if (!pf) return;
    pf->n = 0;
    for (int i = 0; i < 7; i++) if (ms[i]->q) {
        pf->r[pf->n].VirtualAddress = (PVOID)ms[i]->q;
        pf->r[pf->n].NumberOfBytes = rows[i] * ms[i]->stride;
        pf->n++;
    }
    HANDLE h = pf->n ? CreateThread(NULL, 0, prefetch_thread, pf, 0, NULL) : NULL;
    if (h) CloseHandle(h); else free(pf);
#else
    const size_t pg = (size_t)sysconf(_SC_PAGE_SIZE);
    for (int i = 0; i < 7; i++) if (ms[i]->q) {
        const uintptr_t a = (uintptr_t)ms[i]->q & ~(uintptr_t)(pg - 1);
        madvise((void *)a, (uintptr_t)ms[i]->q + rows[i] * ms[i]->stride - a, MADV_WILLNEED);
    }
#endif
}

/* experimento de esparsidade por assunto (comando `sparsity`): soma |ativacao| de cada
   neuronio do feed-forward e, com mascara, zera os que ficaram fora do conjunto quente */
static struct { int collect; float *sum; uint8_t *mask; double mass_all, mass_kept; int oracle_keep; float *tmp; } sp;
static int cmp_float_desc(const void *a, const void *b);

/* MLA por cabeca, na forma absorvida: q_nope passa por k_b (vira vetor no espaco latente), a
   pontuacao e q_lat . c_kv + q_rope . k_rope, a media ponderada fica no latente e so no fim passa
   por v_b. O cache nunca e descomprimido. */
typedef struct { Model *m; const Layer *L; int l, pos; float scale; } MlaJob;
static void mla_job(void *cx, int h0, int h1) {
    const MlaJob *j = cx;
    const Config *c = &j->m->cfg;
    const int hd = c->hd, nr = c->rope_dim, nope = hd - nr, hv = c->hd_v, R = c->mla, W = R + nr;
    static __thread float *att, *qa, *lat; static __thread int cap;
    if (cap < c->ctx) {
        free(att); free(qa); free(lat);
        att = xalloc(c->ctx, sizeof(float)); qa = xalloc(R, sizeof(float)); lat = xalloc(R, sizeof(float));
        cap = c->ctx;
    }
    const float *kb = j->m->ckv + (size_t)j->l * c->ctx * W;
    for (int h = h0; h < h1; h++) {
        const float *qn = j->m->q + (size_t)h * hd, *qr = qn + nope;
        const float *wk = j->L->wkb + (size_t)h * R * nope;
        for (int r = 0; r < R; r++) qa[r] = dot(wk + (size_t)r * nope, qn, nope);
        for (int t = 0; t <= j->pos; t++) {
            const float *row = kb + (size_t)t * W;
            att[t] = (dot(qa, row, R) + dot(qr, row + R, nr)) * j->scale;
        }
        softmax(att, j->pos + 1);
        memset(lat, 0, R * sizeof(float));
        for (int t = 0; t <= j->pos; t++) {
            const float *row = kb + (size_t)t * W, a = att[t];
            for (int r = 0; r < R; r++) lat[r] += a * row[r];
        }
        float *out = j->m->xb + (size_t)h * hv;
        const float *wv = j->L->wvb + (size_t)h * hv * R;
        for (int i = 0; i < hv; i++) out[i] = dot(wv + (size_t)i * R, lat, R);
    }
}
static void mla_attn(Model *m, const Layer *L, int l, int pos) {
    const Config *c = &m->cfg;
    const int d = c->dim, nh = c->n_heads, hd = c->hd, nr = c->rope_dim, nope = hd - nr, R = c->mla, W = R + nr;
    const int step = c->rope_neox ? 1 : 2, gap = c->rope_neox ? nr / 2 : 1;
    rmsnorm(m->xb, m->x, L->attn_norm, d, c->eps);
    if (c->q_lora) {    /* nao testado: nenhum modelo pequeno com q comprimida foi baixado */
        matvec(m->hb2, &L->wq_a, m->xb, c->q_lora, d);
        rmsnorm(m->hb2, m->hb2, L->q_a_norm, c->q_lora, c->eps);
        matvec(m->q, &L->wq_b, m->hb2, nh * hd, c->q_lora);
    } else matvec(m->q, &L->wq, m->xb, nh * hd, d);
    float *row = m->ckv + ((size_t)l * c->ctx + pos) * W;
    matvec(row, &L->wkv_a, m->xb, W, d);
    rmsnorm(row, row, L->kv_a_norm, R, c->eps);
    for (int i = 0; i < nr / 2; i++) {
        const float ang = pos * m->rope_freq[i], cs = cosf(ang), sn = sinf(ang);
        for (int h = 0; h < nh; h++) {
            float *p = m->q + h * hd + nope + step * i, a = p[0], b = p[gap];
            p[0] = a * cs - b * sn; p[gap] = a * sn + b * cs;
        }
        float *p = row + R + step * i, a = p[0], b = p[gap];
        p[0] = a * cs - b * sn; p[gap] = a * sn + b * cs;
    }
    MlaJob job = { m, L, l, pos, c->kq_mul / sqrtf((float)hd) };
    pool_for(mla_job, &job, nh, 1);
    matvec(m->xb2, &L->wo, m->xb, d, nh * c->hd_v);
    for (int i = 0; i < d; i++) m->x[i] += m->xb2[i];
}

/* ---------- MLA (deepseek2) em Vulkan: prompt em lote ----------
   Residual dos B tokens na VRAM (vkb.x, layout transposto como no lote dos densos). Por camada: norma fp32 e
   produtos q e kv_a no mm preciso (alta + resto); uma leitura traz q e o latente; a CPU faz norma do latente,
   RoPE, grava o cache (m->ckv, o mesmo do token a token) e a atencao absorvida em lote (tokens x cabecas no
   pool); a saida sobe e o produto da saida soma no residual. Feed-forward: denso (par gate/up proprio do lote)
   ou vk_moe_n (roteador na GPU, quentes nas vagas, frios em vagas temporarias ou na CPU). Tudo em fp32 (o
   DeepSeek-V2-Lite e sensivel). */
static int vk_mla_build(Model *m) {
    const Config *c = &m->cfg;
    const int NL = c->n_layers, E = c->n_expert, K = c->n_used;
    const size_t d = c->dim, H = c->hidden, Hd = c->hidden_dense, nh = c->n_heads, hd = c->hd, hv = c->hd_v;
    const size_t W = (size_t)c->mla + c->rope_dim, qd = nh * hd, od = nh * hv;
    memset(&vkml, 0, sizeof vkml);
    if (!vkg.coop || c->q_lora || !E || K > 16 || E % 32 || d % 64 || qd % 64 || od % 64 || W % 64 || H % 64) return 0;
    /* formatos: tudo o que o lote multiplica precisa estar na VRAM, sem divisao, num tipo do mm.comp */
#define MOK(M) ((M).gbuf && gpu_mm_kind(&(M)) && gpu_has(&(M)))
    for (int l = 0; l < NL; l++) {
        const Layer *L = &m->layers[l];
        if (!MOK(L->wq) || L->wq.gs != 1 || !MOK(L->wkv_a) || L->wkv_a.gs != 1 || !MOK(L->wo) || L->wo.gs != 1) return 0;
        if (L->eg) {
            if (!glu_pair(&L->eg[0], &L->eu[0]) || !gpu_has(&L->eg[0]) || !gpu_has(&L->ed[0])) return 0;
            if (!gpu_mm_kind(&L->eg[0]) || !gpu_mm_kind(&L->ed[0])) return 0;
            if ((L->sg.q || L->sg.f) && (!MOK(L->sg) || !L->sg.pair || !MOK(L->sd) || L->sd.gs != 1)) return 0;
        } else {
            if (!glu_pair(&L->w_gate, &L->w_up) || !gpu_has(&L->w_gate) || !gpu_mm_kind(&L->w_gate)) return 0;
            if (!MOK(L->w_down) || L->w_down.gs != 1 || Hd % 64) return 0;
        }
    }
#undef MOK
    size_t P = getenv("KATANA_VK_PASS") ? (size_t)atoi(getenv("KATANA_VK_PASS")) : VK_PASS_DEF;
    if (P < 2) return 0;
    if (P > 1024) P = 1024;
    int fail = 0;
    const size_t used0 = gpu.used;
    memset(&vkb, 0, sizeof vkb);
    memset(&vkbm, 0, sizeof vkbm);
    const size_t Hs = (size_t)c->n_shared * H;
    size_t hbw = H > Hd ? H : Hd;
    if (Hs > hbw) hbw = Hs;
    vkb.x = vk_wk(d * P * 4, &fail); vkb.q = vk_wk(qd * P * 4, &fail); vkb.k = vk_wk(W * P * 4, &fail);
    vkb.q2 = vk_wk(od * P * 4, &fail); vkb.hb = vk_wk(hbw * P * 4, &fail);
    vkbm.xf = vk_wk(d * P * 4, &fail); vkbm.xg = vk_wk(d * P * 4, &fail);
    vkbm.ys = vk_wk(d * P * 4, &fail); vkbm.yc = vk_wk(d * P * 4, &fail);
    vkbm.lg = vk_wk(((size_t)E * P + 128) * 4, &fail); vkbm.meta = vk_wk(2 * P * (K + 2) * 4, &fail);
    vkbm.rms32 = kvk_pipe_create(rms_wg32_spv, sizeof rms_wg32_spv, 3, 12, NULL, NULL, 0);
    vkbm.gath32 = kvk_pipe_create(moe_gath32_spv, sizeof moe_gath32_spv, 3, 16, NULL, NULL, 0);
    vkbm.scat = kvk_pipe_create(moe_scat_spv, sizeof moe_scat_spv, 3, 16, NULL, NULL, 0);
    if (!vkbm.rms32.p || !vkbm.gath32.p || !vkbm.scat.p) fail = 1;
    vkml.an = xalloc(NL, sizeof(KvkBuf)); vkml.fn = xalloc(NL, sizeof(KvkBuf)); vkml.dg = xalloc(NL, sizeof(KvkBuf));
    for (int l = 0; l < NL && !fail; l++) {
        Layer *L = &m->layers[l];
        vkml.an[l] = vk_vec(L->attn_norm, d, &fail); vkml.fn[l] = vk_vec(L->ffn_norm, d, &fail);
        if (!L->eg && !fail) {      /* camada densa: gate e up intercalados num buffer so do lote */
            Mat *two[2] = { &L->w_gate, &L->w_up };
            size_t bytes = 0;
            uint32_t *buf = gpu_build_buf(two, 2, Hd, d, &bytes);
            if (!buf) { fail = 1; break; }
            vkml.dg[l] = kvk_buf_create(bytes, KVK_USAGE_RW);
            if (!vkml.dg[l].b || !kvk_buf_write(vkml.dg[l], 0, buf, bytes)) fail = 1;
            else gpu.used += bytes;
            free(buf);
        }
    }
    /* roteador na GPU (float32, grupos de 32 linhas: o layout que o mm.comp le) */
    if (!fail) {
        float *wr = xalloc((size_t)E * d, sizeof(float)), *row = xalloc(d, sizeof(float));
        vkm.rw = xalloc(NL, sizeof(KvkBuf));
        for (int l = 0; l < NL && !fail; l++) {
            if (!m->layers[l].eg) continue;
            for (int e = 0; e < E; e++) {
                mat_row(row, &m->layers[l].router, e, (int)d);
                for (size_t i = 0; i < d; i++) wr[(size_t)(e / 32) * d * 32 + i * 32 + e % 32] = row[i];
            }
            vkm.rw[l] = vk_vec(wr, (size_t)E * d, &fail);
        }
        free(row); free(wr);
        if (!fail) vkm.rt = 1;
    }
    vkbm.T = getenv("KATANA_VK_COLDT") ? atoi(getenv("KATANA_VK_COLDT")) : 16;
    vkbm.cmin = getenv("KATANA_VK_COLDMIN") ? atoi(getenv("KATANA_VK_COLDMIN")) : 2;
    if (vkbm.T < 0) vkbm.T = 0;
    if (vkbm.T > VK_TMAX) vkbm.T = VK_TMAX;
    if (vkbm.T && !fail) {
        for (int l = 0; l < NL; l++) {
            const Layer *L = &m->layers[l];
            if (!L->eg) continue;
            const size_t bg = 2 * gpu_mat_bytes(&L->eg[0], H, d), bd = gpu_mat_bytes(&L->ed[0], d, H);
            if (bg > vkbm.tgb) vkbm.tgb = bg;
            if (bd > vkbm.tdb) vkbm.tdb = bd;
        }
        vkbm.tg = vk_wk(vkbm.T * vkbm.tgb, &fail); vkbm.td = vk_wk(vkbm.T * vkbm.tdb, &fail);
        vkbm.stage = xalloc(vkbm.tgb + vkbm.tdb, 1);
        vkbm.pf = xalloc(NL, sizeof(FILE *));
    }
    if (fail || !kvk_wait()) {
        fprintf(stderr, "Vulkan: sem memoria para o lote MLA (%s): prompt token a token\n", kvk_error());
        vkm.rt = 0;
        gpu.used = used0;       /* os buffers ficam (pequenos); so o orcamento das vagas volta */
        return 0;
    }
    vkbm.xn = xalloc(d * P, sizeof(float)); vkbm.lgT = xalloc((size_t)E * P, sizeof(float)); vkbm.xc = xalloc(d * P, sizeof(float));
    vkbm.outs = xalloc((size_t)GPU_BMAX * K * d, sizeof(float)); vkbm.sw = xalloc(P, sizeof(float));
    vkbm.mt = xalloc(2 * P * (K + 2), sizeof(uint32_t));
    vkbm.ccnt = xalloc(E, sizeof(int)); vkbm.tmpe = xalloc(VK_TMAX, sizeof(int));
    vkbm.cnt = xalloc(E + VK_TMAX + 2, sizeof(int)); vkbm.ofs = xalloc(E + VK_TMAX + 2, sizeof(int));
    vkbm.pv = xalloc(P * K, sizeof(int)); vkbm.pb = xalloc(P * K, sizeof(int)); vkbm.pw = xalloc(P * K, sizeof(float));
    vkbm.ce = xalloc(P * K, sizeof(int)); vkbm.cb = xalloc(P * K, sizeof(int)); vkbm.cw = xalloc(P * K, sizeof(float));
    vkm.sh = c->n_shared > 0;
    vkg.fn = vkml.fn;           /* vk_moe_n le a norma do feed-forward daqui (vkg.on continua 0) */
    vkb.xT = xalloc(d * P, sizeof(float));
    vkml.Qh = xalloc(qd * P, sizeof(float)); vkml.Kh = xalloc(W * P, sizeof(float));
    vkml.Q = xalloc(qd * P, sizeof(float)); vkml.OT = xalloc(od * P, sizeof(float));
    vkml.P = (int)P; vkml.ok = 1;
    /* atencao na GPU: q por token, cache latente da camada (sobe a cada passada a partir de m->ckv), k_b e v_b da
       camada (float32, sobem por camada: nao ficam residentes para nao tirar vagas do cache de especialistas) */
    if (!(getenv("KATANA_VK_MLAATT") && atoi(getenv("KATANA_VK_MLAATT")) == 0) && vkg.sg32 && hd == 192 && c->rope_dim == 64
        && c->mla == 512 && hv == 128) {
        int f2 = 0;
        const size_t u1 = gpu.used;
        vkml.qb = vk_wk(qd * P * 4, &f2); vkml.cb = vk_wk((size_t)c->ctx * W * 4, &f2);
        vkml.wk = vk_wk(nh * 512 * 128 * 4, &f2); vkml.wv = vk_wk(nh * 128 * 512 * 4, &f2);
        vkml.att = kvk_pipe_create(mla_att_spv, sizeof mla_att_spv, 5, 16, NULL, NULL, 0);
        if (!f2 && vkml.att.p) vkml.gatt = 1;
        else gpu.used = u1;
    }
    fprintf(stderr, "Vulkan: prompt MLA em lote (ate %zu tokens por passada, %.0f MB)\n", P, (gpu.used - used0) / 1048576.0);
    return 1;
}

/* atencao MLA absorvida de B tokens (cache ja gravado ate pos0+B-1): um item por (bloco de MLA_TB tokens, cabeca),
   para cada linha de k_b e v_b ser lida uma vez por bloco; saida transposta OT[(h*hv + i)*B + t] para o produto
   da saida na GPU */
#define MLA_TB 8
typedef struct { Model *m; const Layer *L; int l, pos0, B, nb; float scale; } MlaNJob;
static void mla_n_job(void *cx, int u0, int u1) {
    const MlaNJob *j = cx;
    const Config *c = &j->m->cfg;
    const int nh = c->n_heads, hd = c->hd, nr = c->rope_dim, nope = hd - nr, hv = c->hd_v, R = c->mla, W = R + nr;
    static __thread float *att, *qa, *lat; static __thread int cap;
    if (cap < c->ctx) {
        free(att); free(qa); free(lat);
        att = xalloc(c->ctx, sizeof(float)); qa = xalloc((size_t)MLA_TB * R, sizeof(float)); lat = xalloc((size_t)MLA_TB * R, sizeof(float));
        cap = c->ctx;
    }
    const float *kb = j->m->ckv + (size_t)j->l * c->ctx * W;
    for (int u = u0; u < u1; u++) {
        const int h = u % nh, t0 = (u / nh) * MLA_TB, n = j->B - t0 < MLA_TB ? j->B - t0 : MLA_TB;
        const float *wk = j->L->wkb + (size_t)h * R * nope, *wv = j->L->wvb + (size_t)h * hv * R;
        for (int r = 0; r < R; r++)
            for (int t = 0; t < n; t++) qa[(size_t)t * R + r] = dot(wk + (size_t)r * nope, vkml.Q + (size_t)(t0 + t) * nh * hd + (size_t)h * hd, nope);
        for (int t = 0; t < n; t++) {
            const int pos = j->pos0 + t0 + t;
            const float *qr = vkml.Q + (size_t)(t0 + t) * nh * hd + (size_t)h * hd + nope, *q = qa + (size_t)t * R;
            float *lt = lat + (size_t)t * R;
            for (int s = 0; s <= pos; s++) {
                const float *row = kb + (size_t)s * W;
                att[s] = (dot(q, row, R) + dot(qr, row + R, nr)) * j->scale;
            }
            softmax(att, pos + 1);
            memset(lt, 0, R * sizeof(float));
            for (int s = 0; s <= pos; s++) {
                const float *row = kb + (size_t)s * W, a = att[s];
                for (int r = 0; r < R; r++) lt[r] += a * row[r];
            }
        }
        for (int i = 0; i < hv; i++) {
            float *o = vkml.OT + (size_t)(h * hv + i) * j->B + t0;
            for (int t = 0; t < n; t++) o[t] = dot(wv + (size_t)i * R, lat + (size_t)t * R, R);
        }
    }
}

static void vk_moe_n(Model *m, const Layer *L, int l, int B);
static float *vk_mla_n(Model *m, const int *toks, int B, int pos0, int want_logits) {
    const Config *c = &m->cfg;
    const int d = c->dim, nh = c->n_heads, hd = c->hd, nr = c->rope_dim, nope = hd - nr, R = c->mla, W = R + nr;
    const int qd = nh * hd, od = nh * c->hd_v, Hd = c->hidden_dense;
    const int step = c->rope_neox ? 1 : 2, gap = c->rope_neox ? nr / 2 : 1;
    if (B < 1 || B > vkml.P || pos0 < 0 || pos0 + B > c->ctx) die("lote fora do limite (Vulkan, MLA)");
    for (int t = 0; t < B; t++) {
        mat_row(m->x, &m->tok_emb, toks[t], d);
        for (int j = 0; j < d; j++) vkb.xT[(size_t)j * B + t] = m->x[j];
    }
    if (!kvk_buf_write_q(vkb.x, 0, vkb.xT, (size_t)d * B * sizeof(float))) die("falha na execucao em Vulkan (escrita do lote)");
    const struct { int n; float eps; int B; } rp = { d, c->eps, B };
    for (int l = 0; l < c->n_layers; l++) {
        const Layer *L = &m->layers[l];
        int ok = 1;
        {   const KvkBuf rb[3] = { vkb.x, vkml.an[l], vkbm.xf };
            ok &= kvk_dispatch(vkbm.rms32, rb, 3, &rp, sizeof rp, (uint32_t)((B + 7) / 8), 1, 1); }
        ok &= vk_mm_p(&L->wq, vkbm.xf, vkb.q, qd, d, B, 0, 1);
        ok &= vk_mm_p(&L->wkv_a, vkbm.xf, vkb.k, W, d, B, 0, 1);
        if (!ok) die("falha na execucao em Vulkan (MLA do lote)");
        const double t0 = now_sec();
        if (!kvk_buf_read(vkb.q, 0, vkml.Qh, (size_t)qd * B * 4) || !kvk_buf_read(vkb.k, 0, vkml.Kh, (size_t)W * B * 4))
            die("falha na execucao em Vulkan (leitura do lote, MLA)");
        const double t1 = now_sec();
        for (int t = 0; t < B; t++) {
            const int pos = pos0 + t;
            float *q = vkml.Q + (size_t)t * qd, *row = m->ckv + ((size_t)l * c->ctx + pos) * W;
            for (int i = 0; i < qd; i++) q[i] = vkml.Qh[(size_t)i * B + t];
            for (int i = 0; i < W; i++) row[i] = vkml.Kh[(size_t)i * B + t];
            rmsnorm(row, row, L->kv_a_norm, R, c->eps);
            for (int i = 0; i < nr / 2; i++) {
                const float ang = pos * m->rope_freq[i], cs = cosf(ang), sn = sinf(ang);
                for (int h = 0; h < nh; h++) {
                    float *p = q + h * hd + nope + step * i, a = p[0], b = p[gap];
                    p[0] = a * cs - b * sn; p[gap] = a * sn + b * cs;
                }
                float *p = row + R + step * i, a = p[0], b = p[gap];
                p[0] = a * cs - b * sn; p[gap] = a * sn + b * cs;
            }
        }
        const int nb = (B + MLA_TB - 1) / MLA_TB;
        const float scale = c->kq_mul / sqrtf((float)hd);
        if (vkml.gatt) {
            ok &= kvk_buf_write_q(vkml.qb, 0, vkml.Q, (size_t)qd * B * 4);
            ok &= kvk_buf_write_q(vkml.cb, 0, m->ckv + (size_t)l * c->ctx * W, (size_t)(pos0 + B) * W * 4);
            ok &= kvk_buf_write_q(vkml.wk, 0, L->wkb, (size_t)nh * R * nope * 4);
            ok &= kvk_buf_write_q(vkml.wv, 0, L->wvb, (size_t)nh * c->hd_v * R * 4);
            const KvkBuf ab[5] = { vkml.qb, vkml.cb, vkml.wk, vkml.wv, vkb.q2 };
            const struct { int B, pos0, nh; float scale; } ap = { B, pos0, nh, scale };
            ok &= kvk_dispatch(vkml.att, ab, 5, &ap, sizeof ap, (uint32_t)B, (uint32_t)nh, 1);
            vkml.t_rd += t1 - t0; vkml.t_attn += now_sec() - t1;
        } else {
            MlaNJob job = { m, L, l, pos0, B, nb, scale };
            pool_for(mla_n_job, &job, nb * nh, 1);
            vkml.t_rd += t1 - t0; vkml.t_attn += now_sec() - t1;
            ok &= kvk_buf_write_q(vkb.q2, 0, vkml.OT, (size_t)od * B * 4);
        }
        ok &= vk_mm_p(&L->wo, vkb.q2, vkb.x, d, od, B, 1, 1);
        if (L->eg) {
            if (!ok) die("falha na execucao em Vulkan (MLA do lote)");
            vk_moe_n(m, L, l, B);
            continue;
        }
        const KvkBuf rb[3] = { vkb.x, vkml.fn[l], vkbm.xf };
        ok &= kvk_dispatch(vkbm.rms32, rb, 3, &rp, sizeof rp, (uint32_t)((B + 7) / 8), 1, 1);
        ok &= vk_mm_pw(gpu_kind(&L->w_gate), vkml.dg[l], 0, gpu_wpr(&L->w_gate, d), vkbm.xf, vkb.hb, Hd, d, B, 0, 2);
        ok &= vk_mm_p(&L->w_down, vkb.hb, vkb.x, d, Hd, B, 1, 1);
        if (!ok) die("falha na execucao em Vulkan (MLA do lote)");
    }
    vkml.passes++;
    if (getenv("KATANA_VK_MOEPROF")) {
        fprintf(stderr, "[lote MLA] %d tokens: leitura q/kv %.3f, atencao na CPU %.3f | MoE: leitura %.3f, roteamento %.3f, frios na CPU %.3f, "
                "subida temporaria %.3f (arquivo %.3f) (pares GPU %ld, CPU %ld, temporarios %ld em %ld subidas)\n", B, vkml.t_rd, vkml.t_attn,
                vkbm.t_rd, vkbm.t_route, vkbm.t_cpu, vkbm.t_tmp, vkbm.t_frd, vkbm.n_hot, vkbm.n_cold, vkbm.n_tmp, vkbm.n_tmpe);
        vkml.t_rd = vkml.t_attn = 0;
        vkbm.t_rd = vkbm.t_route = vkbm.t_cpu = vkbm.t_tmp = vkbm.t_frd = 0; vkbm.n_hot = vkbm.n_cold = vkbm.n_tmp = vkbm.n_tmpe = 0;
    }
    if (!want_logits) { if (!kvk_flush()) die("falha na execucao em Vulkan (lote, MLA)"); return NULL; }
    if (!kvk_buf_read(vkb.x, 0, vkb.xT, (size_t)d * B * sizeof(float))) die("falha na execucao em Vulkan (leitura do lote, MLA)");
    for (int j = 0; j < d; j++) m->x[j] = vkb.xT[(size_t)j * B + B - 1];
    return cpu_head(m);
}

