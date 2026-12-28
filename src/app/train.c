/* ---------- especializacao: treino do proprio katana (katana train, katana gradcheck, KATANA_SPEC) ----------
 * Passo para tras escrito a mao para os modelos densos com atencao comum (llama, qwen2: RMSNorm, GQA, RoPE em
 * pares ou em metades, SwiGLU, vies opcional em q/k/v/o), conferido contra o forward do motor e contra
 * diferencas finitas (katana gradcheck).
 *
 * O que fica congelado continua QUANTIZADO: os produtos com pesos congelados (e o produto transposto do passo
 * para tras) leem cada linha direto do formato do GGUF (Q4_K, Q6_K, ...), sem copia em float do modelo. So o que
 * se treina ganha copia em float (mestre), gradiente e momentos do AdamW. Memoria do treino = modelo quantizado +
 * 16 bytes por peso treinado + ativacoes da sequencia.
 *
 * A perda e entropia cruzada so nos tokens marcados (train_spans do tools/dataset/ksess2jsonl.py: as falas do
 * modelo e o token que encerra cada uma). O resultado vai para um arquivo de especializacao (.kspec) com so os
 * tensores treinados, que o motor aplica por cima do GGUF na carga (KATANA_SPEC=arquivo), sem fundir nem
 * reescrever o modelo base. */

#ifdef __GLIBC__
#include <malloc.h>
#endif

typedef struct {
    char name[96];
    const Mat *mat;             /* peso do modelo (matriz) ou NULL */
    float *vec;                 /* vetor do modelo (normas) ou NULL */
    Mat *mat_w;                 /* matriz para gravar o resultado (carga da especializacao) */
    float **vec_w;
    size_t rows, cols;          /* vetor: rows = 1 */
    float *w, *g, *m1, *m2;     /* treinavel inteiro: mestre em float, gradiente, momentos */
    /* adaptador de posto r: W' = W + s * B A (A [r][cols], B [rows][r]); W continua congelado e quantizado */
    int r; float s;
    float *a, *b, *ga, *gb, *ma1, *ma2, *mb1, *mb2;
    /* copia na VRAM (treino na GPU): estado (0 nao vista, 1 residente, -1 enviada a cada produto), arena, posicao,
       versao do mestre em float e de onde veio */
    int gstat, gar; size_t goff; uint64_t gver; const void *gsrc;
    struct TmPar *tm;           /* estado dos metodos de ajuste fino (train_methods.c): DoRA, media movel, PiSSA */
    int pcls;                   /* classe do tensor na medida dos produtos (1 + indice; 0 = ainda nao vista) */
    int tmid;                   /* indice na tabela (semente das mascaras do dropout) */
} TPar;

typedef struct {
    TPar *p; int n;
    int tok, out, onorm;        /* indices de token_embd, output (-1 = amarrado ao embedding), output_norm */
    /* por camada (-1 = nao existe nesta camada) */
    int *an, *fn, *q, *k, *v, *o, *gt, *up, *dn;    /* atencao e feed-forward denso */
    int *qn, *kn;               /* norma de q e k (olmoe: vetor inteiro; qwen3: por cabeca) */
    int *rt, *ex0;              /* MoE: roteador; primeiro especialista (gate, up, down de e em ex0 + 3e ...) */
    int *sg, *su, *sd, *sgv;    /* MoE: especialistas compartilhados e o portao sigmoide deles */
    int *dqkv, *dz, *dal, *dbe, *dcv, *dsa, *ddt, *dsn, *dout;    /* Gated DeltaNet (camadas lineares do qwen35) */
    int *ews;                   /* MoE: escala de cada especialista (gemma4) */
    int *gpan, *gpfn, *gp1, *gp2, *gpre2, *grsc;     /* gemma4: normas extras e escala da entrada do roteador */
    int *ahn, *ahd, *ahu, *ahi, *fhn, *fhd, *fhu, *fhi;      /* qwen4exp: misturas dos ramos antes da atencao e do MoE (norma, down, up, inject) */
    int *pky, *pvl, *pcv, *pnk, *pnq, *pnc;          /* qwen4exp: n-gramas (chave, valor, convolucao e normas) */
    int ohd, ohu;               /* qwen4exp: mistura de saida (a norma dela e o onorm) */
    TPar *ixp;                  /* qwen4exp: projecoes do indexador [2 L], congeladas e fora da tabela */
    int moe;                    /* o modelo tem camadas MoE */
} TTab;

static void tt_add(TTab *t, const char *name, const Mat *m, Mat *mw, float *v, float **vw, size_t rows, size_t cols) {
    TPar *p = &t->p[t->n++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    p->mat = m; p->mat_w = mw; p->vec = v; p->vec_w = vw; p->rows = rows; p->cols = cols; p->tmid = t->n - 1;
}

/* metodos de ajuste fino (train_methods.c, incluido mais abaixo): estado global e ganchos usados pelos produtos */
static int tm_off;      /* 1: a passada e a do modelo base (adaptadores, mestres e magnitudes desligados) */
static int tm_on;       /* 1: passo de treino (ruido nos embeddings, dropout dos adaptadores, perda moldada) */
static int tm_nodora;   /* 1: tp_mv nao aplica a magnitude do DoRA (para refazer o produto sem ela) */
static float *tm_drop_x(const TPar *p, const float *x, int B);                      /* copia de x com a mascara do dropout, ou NULL */
static int tm_drop_on(const TPar *p);
static void tm_drop_row(const TPar *p, int b, float *row, int C);                   /* aplica a mascara da linha b */
static void tm_dora_prep(const TPar *p);                                            /* fatores m / norma das linhas */
static void tm_dora_scale(const TPar *p, float *out, int B);                        /* out[b][i] *= fator[i] */
static float *tm_dora_dy(const TPar *p, const float *dy, int B);                    /* fator * dy, ou NULL se nao e DoRA */
static float *tm_dora_back(TPar *p, const float *dy, const float *x, int B);        /* gradiente da magnitude; devolve fator * dy ou NULL */
static int tm_has_dora(const TPar *p);
typedef struct { int n; char (*name)[128]; uint64_t *rows; float **mag; } TmDsec;      /* magnitudes do DoRA lidas de um .kspec */
static void tm_neft_add(float *x, int T, int d);
static int tm_shape(void);
static int tm_anchor_on(void);
static float *tm_base_lg(Model *m, TTab *tt, const int *toks, void *A, const int *pos, const int *ys, int Nr);
static void tm_rows(const uint8_t *mask, const int *toks, int last, int ctx, int **pos, int **ys, int *nr);
static double tm_loss(const Model *m, const int *toks, int last, const int *pos, const int *ys, int Nr, int N, const float *lg, const float *blg, float *dl);
static void tm_pre_opt(TTab *tt);
static double tm_gradsq(const TPar *p);
static void tm_clear(TPar *p);
static void tm_adapter_update(TPar *p, float sc, float lr, float wd, float c1, float c2);
static uint32_t tm_save_dora(FILE *f, const TTab *tt);
static TmDsec tm_dora_read(const char *path);
static void tm_dsec_free(TmDsec *s);
static const float *tm_dsec_find(const TmDsec *s, const char *name, uint64_t rows);
static void tm_dora_apply(const TmDsec *s, const char *name, float *w, uint64_t r, uint64_t cc);
static int tm_dora_resume(const char *path, TTab *tt);
static int tm_gradcheck(Model *m, int T);
static void tm_untrain(TPar *p);
static int tm_blocks_opt(void);

static void tt_q4(Model *m, TTab *t);      /* train_q4.c */
static int tt_is_moe(const Model *m, int l) { return m->cfg.n_expert && l >= m->cfg.n_dense && m->layers[l].eg; }

/* tabela dos tensores treinaveis (nomes do GGUF; especialista e de um tensor empilhado: nome + ".e<e>") */
static const char *tt_build(Model *m, TTab *t) {
    const Config *c = &m->cfg;
    if (c->go || c->mla || c->glm || c->glmoe)
        return "this architecture is not supported by the trainer yet (llama, qwen2, qwen3, olmoe, qwen3moe, qwen35, qwen35moe, qwen4exp, gemma4)";
    if (c->ssm_inner && c->ssm_inner / c->ssm_rank > 512) return "DeltaNet: v head too wide";
    if (!c->g4 && ((c->emb_scale != 0.0f && c->emb_scale != 1.0f) || c->softcap != 0.0f)) return "embedding scale or logit softcap not supported yet";
    if (c->n_expert && (c->gate_sig || c->mla)) return "sigmoid routers (DeepSeek-style) are not supported by the trainer yet";
    const int L = c->n_layers, d = c->dim, qd = c->n_heads * c->hd, kvd = c->n_kv * c->hd, E = c->n_expert;
    for (int l = 0; l < L; l++) {
        const Layer *Ly = &m->layers[l];
        if (Ly->exp_bias || Ly->router_b || (Ly->exp_w && !c->g4) || Ly->eg_b) return "router or expert bias is not supported by the trainer yet";
    }
    size_t cap = (size_t)L * (34 + 3 * (size_t)E) + 4;
    t->p = xalloc(cap, sizeof(TPar)); t->n = 0;
    const int NA = 47;
    int *all = xalloc((size_t)L * NA, sizeof(int));
    for (int i = 0; i < L * NA; i++) all[i] = -1;
    int **fields[] = { &t->an, &t->fn, &t->q, &t->k, &t->v, &t->o, &t->gt, &t->up, &t->dn, &t->qn, &t->kn, &t->rt, &t->ex0, &t->sg, &t->su, &t->sd, &t->sgv,
                       &t->dqkv, &t->dz, &t->dal, &t->dbe, &t->dcv, &t->dsa, &t->ddt, &t->dsn, &t->dout,
                       &t->ews, &t->gpan, &t->gpfn, &t->gp1, &t->gp2, &t->gpre2, &t->grsc,
                       &t->ahn, &t->ahd, &t->ahu, &t->ahi, &t->fhn, &t->fhd, &t->fhu, &t->fhi, &t->pky, &t->pvl, &t->pcv, &t->pnk, &t->pnq, &t->pnc };
    for (int i = 0; i < NA; i++) *fields[i] = all + (size_t)i * L;
    t->tok = t->n; tt_add(t, "token_embd.weight", &m->tok_emb, &m->tok_emb, NULL, NULL, c->vocab, d);
    const int tied = m->lm_head.f == m->tok_emb.f && m->lm_head.q == m->tok_emb.q;
    t->out = -1;
    if (!tied) { t->out = t->n; tt_add(t, "output.weight", &m->lm_head, &m->lm_head, NULL, NULL, c->vocab, d); }
    t->ohd = t->ohu = -1;
    if (c->q4e) { tt_q4(m, t); return NULL; }
    t->onorm = t->n; tt_add(t, "output_norm.weight", NULL, NULL, m->out_norm, &m->out_norm, 1, d);
    char nm[96];
    for (int l = 0; l < L; l++) {
        Layer *Ly = &m->layers[l];
#define TT_M(idx, suf, field, r, cc) snprintf(nm, sizeof nm, "blk.%d." suf, l); t->idx[l] = t->n; tt_add(t, nm, &Ly->field, &Ly->field, NULL, NULL, r, cc)
#define TT_V(idx, suf, field, nn) snprintf(nm, sizeof nm, "blk.%d." suf, l); t->idx[l] = t->n; tt_add(t, nm, NULL, NULL, Ly->field, &Ly->field, 1, nn)
        TT_V(an, "attn_norm.weight", attn_norm, d);
        if (c->g4) {                         /* gemma4: largura de cabeca e cabecas kv por camada, normas extras, MoE em paralelo */
            const int hdl = Ly->hd_l, ql = c->n_heads * hdl, kl = Ly->nkv_l * hdl, Hd = c->hidden_dense, H = c->hidden;
            TT_M(q, "attn_q.weight", wq, ql, d);
            TT_M(k, "attn_k.weight", wk, kl, d);
            if (Ly->wv.q || Ly->wv.f) { TT_M(v, "attn_v.weight", wv, kl, d); }     /* sem attn_v: v sai de k */
            TT_M(o, "attn_output.weight", wo, d, ql);
            TT_V(qn, "attn_q_norm.weight", q_norm, hdl);
            TT_V(kn, "attn_k_norm.weight", k_norm, hdl);
            TT_V(gpan, "post_attention_norm.weight", post_attn_norm, d);
            TT_V(fn, "ffn_norm.weight", ffn_norm, d);
            TT_M(gt, "ffn_gate.weight", w_gate, Hd, d);
            TT_M(up, "ffn_up.weight", w_up, Hd, d);
            TT_M(dn, "ffn_down.weight", w_down, d, Hd);
            TT_V(gpfn, "post_ffw_norm.weight", post_ffn_norm, d);
            if (Ly->eg) {
                t->moe = 1;
                TT_M(rt, "ffn_gate_inp.weight", router, E, d);
                TT_V(grsc, "ffn_gate_inp.scale", router_scale, d);
                TT_V(gpre2, "pre_ffw_norm_2.weight", pre_ffn2, d);
                TT_V(gp1, "post_ffw_norm_1.weight", post_ffn1, d);
                TT_V(gp2, "post_ffw_norm_2.weight", post_ffn2, d);
                if (Ly->exp_w) { TT_V(ews, "ffn_down_exps.scale", exp_w, E); }
                t->ex0[l] = t->n;
                for (int e = 0; e < E; e++) {      /* gate e up vem do tensor fundido: linhas 2eH (gate) e (2e+1)H (up) */
                    snprintf(nm, sizeof nm, "blk.%d.ffn_gate_up_exps.weight.e%d.gate", l, e); tt_add(t, nm, &Ly->eg[e], &Ly->eg[e], NULL, NULL, H, d);
                    snprintf(nm, sizeof nm, "blk.%d.ffn_gate_up_exps.weight.e%d.up", l, e);   tt_add(t, nm, &Ly->eu[e], &Ly->eu[e], NULL, NULL, H, d);
                    snprintf(nm, sizeof nm, "blk.%d.ffn_down_exps.weight.e%d", l, e);         tt_add(t, nm, &Ly->ed[e], &Ly->ed[e], NULL, NULL, d, H);
                }
            }
            continue;
        }
        if (Ly->lin) {                       /* Gated DeltaNet */
            const int C = (int)dn_channels(c), nv = c->ssm_rank;
            TT_M(dqkv, "attn_qkv.weight", wqkv, C, d);
            TT_M(dz, "attn_gate.weight", wz, c->ssm_inner, d);
            TT_M(dal, "ssm_alpha.weight", walpha, nv, d);
            TT_M(dbe, "ssm_beta.weight", wbeta, nv, d);
            TT_V(dcv, "ssm_conv1d.weight", conv_w, C * c->ssm_conv);
            snprintf(nm, sizeof nm, "blk.%d.ssm_a", l); t->dsa[l] = t->n; tt_add(t, nm, NULL, NULL, Ly->ssm_a, &Ly->ssm_a, 1, nv);
            TT_V(ddt, "ssm_dt.bias", dt_bias, nv);
            TT_V(dsn, "ssm_norm.weight", ssm_norm, c->ssm_inner / nv);
            TT_M(dout, "ssm_out.weight", wssm_out, d, c->ssm_inner);
        } else {
        TT_M(q, "attn_q.weight", wq, c->attn_gated ? 2 * qd : qd, d);
        TT_M(k, "attn_k.weight", wk, kvd, d);
        TT_M(v, "attn_v.weight", wv, kvd, d);
        TT_M(o, "attn_output.weight", wo, d, qd);
        }
        if (c->qk_norm && Ly->q_norm) {
            TT_V(qn, "attn_q_norm.weight", q_norm, c->qk_norm == 1 ? qd : c->hd);
            TT_V(kn, "attn_k_norm.weight", k_norm, c->qk_norm == 1 ? kvd : c->hd);
        }
        if (c->ssm_inner) { TT_V(fn, "post_attention_norm.weight", ffn_norm, d); }
        else { TT_V(fn, "ffn_norm.weight", ffn_norm, d); }
        if (tt_is_moe(m, l)) {
            const int H = c->hidden;
            t->moe = 1;
            TT_M(rt, "ffn_gate_inp.weight", router, E, d);
            t->ex0[l] = t->n;
            for (int e = 0; e < E; e++) {
                snprintf(nm, sizeof nm, "blk.%d.ffn_gate_exps.weight.e%d", l, e); tt_add(t, nm, &Ly->eg[e], &Ly->eg[e], NULL, NULL, H, d);
                snprintf(nm, sizeof nm, "blk.%d.ffn_up_exps.weight.e%d", l, e);   tt_add(t, nm, &Ly->eu[e], &Ly->eu[e], NULL, NULL, H, d);
                snprintf(nm, sizeof nm, "blk.%d.ffn_down_exps.weight.e%d", l, e); tt_add(t, nm, &Ly->ed[e], &Ly->ed[e], NULL, NULL, d, H);
            }
            if (c->n_shared && (Ly->sg.q || Ly->sg.f)) {
                const int Hs = c->n_shared * H;
                TT_M(sg, "ffn_gate_shexp.weight", sg, Hs, d);
                TT_M(su, "ffn_up_shexp.weight", su, Hs, d);
                TT_M(sd, "ffn_down_shexp.weight", sd, d, Hs);
                if (Ly->shexp_gate) { TT_V(sgv, "ffn_gate_inp_shexp.weight", shexp_gate, d); }
            }
        } else {
            const int Hd = c->n_expert ? c->hidden_dense : c->hidden;
            TT_M(gt, "ffn_gate.weight", w_gate, Hd, d);
            TT_M(up, "ffn_up.weight", w_up, Hd, d);
            TT_M(dn, "ffn_down.weight", w_down, d, Hd);
        }
#undef TT_M
#undef TT_V
    }
    return NULL;
}

/* casa nome com padrao com '*' (qualquer sequencia) */
static int tt_glob(const char *p, const char *s) {
    if (!*p) return !*s;
    if (*p == '*') { for (; ; s++) { if (tt_glob(p + 1, s)) return 1; if (!*s) return 0; } }
    return *s && *p == *s && tt_glob(p + 1, s + 1);
}

/* liga o treino nos tensores que casam com algum padrao da lista (virgulas); devolve quantos pesos treinaveis.
   rank > 0: matrizes ganham adaptador de posto rank (so A e B treinam); normas e embedding treinam inteiros. */
static size_t tt_select_r(TTab *t, const char *pats, int rank, float alpha);
static size_t tt_select(TTab *t, const char *pats) { return tt_select_r(t, pats, 0, 0); }
/* liga o treino de um parametro (inteiro, ou adaptador de posto rank nas matrizes); devolve quantos pesos */
static size_t tp_enable(TTab *t, int i, int rank, float alpha) {
    TPar *p = &t->p[i];
    if (p->w || p->r) return 0;
    if (rank > 0 && p->mat && i != t->tok) {
        const size_t R = p->rows, C = p->cols, rr = (size_t)rank;
        p->r = rank; p->s = alpha / rank;
        p->a = xalloc(rr * C, 4); p->b = xalloc(R * rr, 4);
        p->ga = xalloc(rr * C, 4); p->gb = xalloc(R * rr, 4);
        p->ma1 = xalloc(rr * C, 4); p->ma2 = xalloc(rr * C, 4); p->mb1 = xalloc(R * rr, 4); p->mb2 = xalloc(R * rr, 4);
        const float sc = 1.0f / sqrtf((float)C);          /* A aleatoria, B zero: comeca igual ao modelo base */
        for (size_t j = 0; j < rr * C; j++) p->a[j] = ((float)rand() / RAND_MAX * 2.0f - 1.0f) * sc;
        return rr * (R + C);
    }
    const size_t n = p->rows * p->cols;
    p->w = xalloc(n, sizeof(float)); p->g = xalloc(n, sizeof(float));
    p->m1 = xalloc(n, sizeof(float)); p->m2 = xalloc(n, sizeof(float));
    if (p->vec) memcpy(p->w, p->vec, n * sizeof(float));
    else for (size_t r = 0; r < p->rows; r++) mat_row(p->w + r * p->cols, p->mat, (int)r, (int)p->cols);
    return n;
}
static size_t tt_select_r(TTab *t, const char *pats, int rank, float alpha) {
    size_t tot = 0;
    char buf[1024];
    for (int i = 0; i < t->n; i++) {
        snprintf(buf, sizeof buf, "%s", pats);
        int hit = 0;
        for (char *s = strtok(buf, ","); s && !hit; s = strtok(NULL, ",")) {
            while (*s == ' ') s++;
            hit = !strcmp(s, "all") || tt_glob(s, t->p[i].name);
        }
        if (hit) tot += tp_enable(t, i, rank, alpha);
    }
    return tot;
}

/* ---- treino na GPU (Vulkan) ----
 * Os tres produtos com peso vao para a GPU pelo vk/shaders/tmm.comp: forward Y = X W^T, transposto dX = dY W e
 * gradiente G = dY^T X. Atencao, normas, DeltaNet e roteamento seguem na CPU. Os pesos congelados sobem para a VRAM
 * uma vez, no formato do GGUF (sem reempacotar), enquanto couberem; os que nao cabem sobem a cada produto, em fatias.
 * Os mestres em float dos tensores treinados sobem de novo depois de cada passo do otimizador (tg.ver).
 * KATANA_TRAIN_GPU=0 desliga; KATANA_TRAIN_VRAM=<GB> limita os pesos residentes; KATANA_TRAIN_GPU_MIN=<n>
 * multiplicacoes minimas por produto para usar a GPU (padrao 4M; 0 = todos, para testar). */
#include "vk/shaders/tmm.h"
#ifdef KATANA_TG_EMU
#include "tools/traintest/tg_emu.h"
#endif
typedef struct {
    int on, tried;
    KvkPipe pipe[5][7];
    KvkBuf x, y, o, ws;            /* entrada, dY do gradiente, saida, fatia de peso enviada na hora */
    KvkBuf ar[64]; size_t ar_used[64]; int nar;     /* arenas dos pesos residentes */
    size_t ar_size, budget, resident, chunk;
    uint64_t ver;                  /* versao dos mestres em float */
    double min_mac, t_gpu;
    size_t nsmall;                 /* ate quantos tokens o produto usa o ladrilho pequeno (modos 3 e 4); 0 = nunca */
    int fixed;                     /* KATANA_TRAIN_GPU_MIN dado: limite fixo em vez de calibrar */
    /* calibragem em tempo de execucao (modos 0 e 1): segundos por multiplicacao, por faixa de tamanho (log2 das
       multiplicacoes) e, na GPU, por classe do peso (0 residente, 1 enviado na hora); a CPU e a GPU se alternam ate cada
       lado ter algumas medidas em cada faixa, depois cada produto vai para o lado que medidamente e mais rapido */
    struct { double ema; long n, seen; } gcal[2][2][40], ccal[2][40];
    double share[2][40];           /* fracao das linhas que a GPU faz num produto dividido com a CPU, por modo e faixa */
    long nsplit;
    long calls, streamed;
    float *hbuf; size_t hcap;      /* rascunho no host: fatias empacotadas e resultados */
} TGpu;
static TGpu tg;
static double tg_ts[3][2]; static long tg_ns[3][2];   /* medida: [modo][0 = GPU, 1 = CPU] segundos e produtos */

static int tg_wt(const TPar *p) {          /* tipo do peso no shader; -1 = a GPU nao le este formato */
    if (p->w || p->mat->f) return 0;
    switch (p->mat->type) {
        case T_F32: return 0; case T_F16: return 1; case T_Q8_0: return 2; case T_Q4_K: return 3;
        case T_Q5_K: return 4; case T_Q6_K: return 5; case T_BF16: return 6; default: return -1;
    }
}
static size_t tg_stride(const TPar *p) { return p->w || p->mat->f ? p->cols * 4 : p->mat->stride; }
static const uint8_t *tg_src(const TPar *p) { return p->w ? (const uint8_t *)p->w : p->mat->f ? (const uint8_t *)p->mat->f : p->mat->q; }
static float *tg_host(size_t n) {
    if (tg.hcap < n) { free(tg.hbuf); tg.hbuf = xalloc(n, 4); tg.hcap = n; }
    return tg.hbuf;
}

static int tg_init(void) {
    if (tg.tried) return tg.on;
    tg.tried = 1;
    const char *e = getenv("KATANA_TRAIN_GPU");
    if (e && !strcmp(e, "0")) return 0;
    KvkInfo I;
    if (!kvk_init(&I)) { fprintf(stderr, "treino: sem GPU Vulkan (%s); produtos na CPU\n", kvk_error()); return 0; }
    for (int m = 0; m < 5; m++) for (int t = 0; t < 7; t++) {
        if (m == 2 && t) continue;
        const uint32_t ids[2] = { 0, 1 }, vals[2] = { (uint32_t)m, (uint32_t)t };
        tg.pipe[m][t] = kvk_pipe_create(tmm_spv, sizeof tmm_spv, 3, 20, ids, vals, 2);
        if (!tg.pipe[m][t].p) { fprintf(stderr, "treino: shader da GPU falhou (%s); produtos na CPU\n", kvk_error()); kvk_shutdown(); return 0; }
    }
    size_t lim = (size_t)(I.max_storage_range ? I.max_storage_range : (1u << 27));
    if (I.max_alloc && I.max_alloc < lim) lim = (size_t)I.max_alloc;
    tg.chunk = (size_t)128 << 20;
    if (getenv("KATANA_TRAIN_GPU_CHUNK")) tg.chunk = (size_t)(atof(getenv("KATANA_TRAIN_GPU_CHUNK")) * 1048576.0) & ~(size_t)255;   /* MB por rascunho */
    if (tg.chunk > lim) tg.chunk = lim;
    if (tg.chunk < 4096) tg.chunk = 4096;
    tg.ar_size = (size_t)1 << 30; if (tg.ar_size > lim) tg.ar_size = lim & ~(size_t)255;
    tg.x = kvk_buf_create(tg.chunk, KVK_USAGE_RW); tg.y = kvk_buf_create(tg.chunk, KVK_USAGE_RW);
    tg.o = kvk_buf_create(tg.chunk, KVK_USAGE_RW); tg.ws = kvk_buf_create(tg.chunk, KVK_USAGE_RW);
    if (!tg.x.b || !tg.y.b || !tg.o.b || !tg.ws.b) { fprintf(stderr, "treino: sem VRAM para os rascunhos (%s); produtos na CPU\n", kvk_error()); kvk_shutdown(); return 0; }
    const uint64_t vb = kvk_vram_budget() ? kvk_vram_budget() : I.vram_bytes;
    const double reserve = 512.0 * (1 << 20);
    double bud = (double)vb * 0.9 - reserve;
    if (getenv("KATANA_TRAIN_VRAM")) bud = atof(getenv("KATANA_TRAIN_VRAM")) * 1073741824.0;
    tg.budget = bud > 0 ? (size_t)bud : 0;
    tg.min_mac = getenv("KATANA_TRAIN_GPU_MIN") ? atof(getenv("KATANA_TRAIN_GPU_MIN")) : 4194304.0;
    tg.fixed = getenv("KATANA_TRAIN_GPU_MIN") != NULL;
    tg.nsmall = getenv("KATANA_TRAIN_GPU_SMALL") ? (size_t)atoi(getenv("KATANA_TRAIN_GPU_SMALL")) : 16;
    tg.on = 1;
    fprintf(stderr, "treino na GPU: %s; ate %.1f GB de pesos residentes na VRAM\n", I.name, tg.budget / 1073741824.0);
    return 1;
}

/* deixa o peso inteiro na VRAM se couber; 1 = residente (arena tg.ar[p->gar], byte p->goff), 0 = subir por fatia */
static int tg_resident(TPar *p) {
    const uint8_t *src = tg_src(p);
    const size_t bytes = p->rows * tg_stride(p);
    if (p->gstat && p->gsrc != src) p->gstat = 0;          /* trocou a fonte (mestre criado ou liberado) */
    if (p->gstat == -1) return 0;
    if (p->gstat == 1) {
        if (p->w && p->gver != tg.ver) {                    /* mestre em float mudou no passo do otimizador */
            if (!kvk_buf_write(tg.ar[p->gar], p->goff, src, bytes)) { p->gstat = -1; return 0; }
            p->gver = tg.ver;
        }
        return 1;
    }
    p->gstat = -1;
    if (tg.resident + bytes > tg.budget || bytes > tg.ar_size) return 0;
    int a = -1;
    for (int i = 0; i < tg.nar && a < 0; i++) if (((tg.ar_used[i] + 255) & ~(size_t)255) + bytes <= tg.ar_size) a = i;
    if (a < 0) {
        if (tg.nar == 64) return 0;
        tg.ar[tg.nar] = kvk_buf_create(tg.ar_size, KVK_USAGE_RW);
        if (!tg.ar[tg.nar].b) { tg.budget = tg.resident; return 0; }      /* a VRAM acabou antes da conta */
        tg.ar_used[tg.nar] = 0;
        a = tg.nar++;
    }
    const size_t off = (tg.ar_used[a] + 255) & ~(size_t)255;
    if (!kvk_buf_write(tg.ar[a], off, src, bytes)) return 0;
    tg.ar_used[a] = off + bytes; tg.resident += bytes;
    p->gstat = 1; p->gar = a; p->goff = off; p->gver = tg.ver; p->gsrc = src;
    return 1;
}

/* vale a pena mandar este produto para a GPU? Com KATANA_TRAIN_GPU_MIN (ou no gradiente) o limite e fixo. Senao compara o
   que a CPU gastaria (multiplicacoes x segundos por multiplicacao medidos nos produtos que ela fez) com o que a GPU gasta
   por produto pequeno (media dos ultimos): a CPU pode ficar mais rapida (outros kernels) e o limite acompanha. */
static int tg_bucket(double macs) { int b = macs < 1.0 ? 0 : ilogb(macs); return b > 39 ? 39 : b; }
static int tg_worth(int mode, double macs, int cls) {
    if (mode == 2 || tg.fixed) return macs >= tg.min_mac;
    const int b = tg_bucket(macs);
    __typeof__(tg.gcal[0][0][0]) *g = &tg.gcal[mode][cls][b], *c = &tg.ccal[mode][b];
    g->seen++;
    if (g->n < 3) return 1;                                      /* ainda sem medida da GPU nesta faixa */
    if (c->n < 3) return 0;                                      /* ainda sem medida da CPU */
    const int gpu = g->ema < c->ema;
    return g->seen % 64 == 0 ? !gpu : gpu;                       /* de vez em quando experimenta o outro lado: as medidas nao ficam velhas */
}
static void tg_note_gpu(int mode, int cls, double macs, double sec) {
    if (mode > 1 || macs < 1.0) return;
    __typeof__(tg.gcal[0][0][0]) *g = &tg.gcal[mode][cls][tg_bucket(macs)];
    g->ema = g->n++ ? 0.8 * g->ema + 0.2 * sec / macs : sec / macs;
}
static void tg_note_cpu(int mode, double macs, double sec) {      /* chamado quando o produto ficou na CPU */
    tg_ts[mode][1] += sec; tg_ns[mode][1]++;
    if (!tg.on || macs < 1.0) return;
    __typeof__(tg.gcal[0][0][0]) *c = &tg.ccal[mode][tg_bucket(macs)];
    c->ema = c->n++ ? 0.8 * c->ema + 0.2 * sec / macs : sec / macs;
}

typedef struct { uint32_t M, N, K, ws, wo; } TgPush;
static int tg_run(int mode, int wt, KvkBuf w, KvkBuf in, KvkBuf out, uint32_t M, uint32_t N, uint32_t K, size_t ws, size_t wo) {
    if (wo > 0xffffffffu || ws > 0xffffffffu) return 0;
    TgPush pc = { M, N, K, (uint32_t)ws, (uint32_t)wo };
    const KvkBuf b[3] = { w, in, out };
    if (mode >= 3) return kvk_dispatch(tg.pipe[mode][wt], b, 3, &pc, sizeof pc, mode == 3 ? (M + 15) / 16 : (M + 127) / 128, 1, 1);
    return kvk_dispatch(tg.pipe[mode][wt], b, 3, &pc, sizeof pc, (M + 63) / 64, (N + 63) / 64, 1);
}

/* produto na GPU; 0 = fica para a CPU.
   mode 0: out[b][r] = W[r] . in1[b]            (sobrescreve)
   mode 1: out[b][c] += sum_r in1[b][r] W[r][c]
   mode 2: out[r][c] += sum_b in1[b][r] in2[b][c] (gradiente de W, sem ler W) */
static int tv_cpu_only(void);
static int tv_prod(int mode, TPar *p, const float *in, float *out, int B);       /* train_vk.c: unidades de matriz */
static int tg_prod(int mode, TPar *p, const float *in1, const float *in2, float *out, int B) {
    if (tv_cpu_only()) return 0;
    if (!tg_init() || !p->mat || (tm_off && p->w)) return 0;     /* tm_off: o mestre em float nao vale, a CPU le o peso do modelo */
    const size_t R = p->rows, C = p->cols, F = 4, ch = tg.chunk / F;     /* ch: floats por rascunho */
    const double macs = (double)R * C * B;
    const int cls = mode < 2 && p->gstat == 1 ? 0 : 1;
    if (!tg_worth(mode, macs, cls)) return 0;
    { const double v0 = now_sec(); if (tv_prod(mode, p, in1, out, B)) { tg.calls++; tg_note_gpu(mode, cls, macs, now_sec() - v0); return 1; } }
    const int wt = mode == 2 ? 0 : tg_wt(p);
    if (wt < 0) return 0;
    const double t0 = now_sec();
    if (mode == 2) {
        size_t rc = ch / C; if (rc > R) rc = R;
        if (!rc) return 0;
        for (size_t r0 = 0; r0 < R; r0 += rc) {
            const size_t rn = R - r0 < rc ? R - r0 : rc;
            size_t bc = ch / (rn > C ? rn : C); if (bc > (size_t)B) bc = (size_t)B;
            if (!bc) return 0;
            for (size_t b0 = 0; b0 < (size_t)B; b0 += bc) {
                const size_t bn = B - b0 < bc ? B - b0 : bc;
                float *h = tg_host(bn * rn > rn * C ? bn * rn : rn * C);
                for (size_t b = 0; b < bn; b++) memcpy(h + b * rn, in1 + (b0 + b) * R + r0, rn * F);
                if (!kvk_buf_write(tg.y, 0, h, bn * rn * F) || !kvk_buf_write(tg.x, 0, in2 + b0 * C, bn * C * F)
                    || !tg_run(2, 0, tg.y, tg.x, tg.o, (uint32_t)rn, (uint32_t)C, (uint32_t)bn, 0, 0)
                    || !kvk_buf_read(tg.o, 0, h, rn * C * F)) goto fail;
                float *g = out + r0 * C;
                for (size_t i = 0; i < rn * C; i++) g[i] += h[i];
            }
        }
        tg.calls++; tg.t_gpu += now_sec() - t0;
        return 1;
    }
    const size_t st = tg_stride(p);
    const int res = tg_resident(p);
    const uint8_t *src = tg_src(p);
    size_t rc = res ? R : tg.chunk / st;                      /* linhas de W por passada */
    if (mode == 0) { if (rc > ch) rc = ch; }                  /* saida bn x rc */
    if (rc > R) rc = R;
    if (!rc) return 0;
    if (!res) tg.streamed++;
    for (size_t r0 = 0; r0 < R; r0 += rc) {
        const size_t rn = R - r0 < rc ? R - r0 : rc;
        KvkBuf wb = res ? tg.ar[p->gar] : tg.ws;
        const size_t wo = res ? p->goff + r0 * st : 0;
        if (!res && !kvk_buf_write_q(tg.ws, 0, src + r0 * st, rn * st)) goto fail;      /* tudo do produto numa submissao so: o kvk_buf_read espera */
        /* lote de tokens que cabe nos rascunhos */
        size_t bc = mode == 0 ? ch / (C > rn ? C : rn) : ch / (C > rn ? C : rn);
        if (bc > (size_t)B) bc = (size_t)B;
        if (!bc) goto fail;
        for (size_t b0 = 0; b0 < (size_t)B; b0 += bc) {
            const size_t bn = B - b0 < bc ? B - b0 : bc;
            if (mode == 0) {
                float *h = tg_host(bn * rn);
                if (!kvk_buf_write_q(tg.x, 0, in1 + b0 * C, bn * C * F)
                    || !tg_run(bn <= tg.nsmall && C % 8 == 0 ? 3 : 0, wt, wb, tg.x, tg.o, (uint32_t)rn, (uint32_t)bn, (uint32_t)C, st, wo)
                    || !kvk_buf_read(tg.o, 0, h, bn * rn * F)) goto fail;
                for (size_t b = 0; b < bn; b++) memcpy(out + (b0 + b) * R + r0, h + b * rn, rn * F);
            } else {
                float *h = tg_host(bn * (rn > C ? rn : C));
                for (size_t b = 0; b < bn; b++) memcpy(h + b * rn, in1 + (b0 + b) * R + r0, rn * F);
                if (!kvk_buf_write_q(tg.x, 0, h, bn * rn * F)
                    || !tg_run(bn <= tg.nsmall && C % 8 == 0 ? 4 : 1, wt, wb, tg.x, tg.o, (uint32_t)C, (uint32_t)bn, (uint32_t)rn, st, wo)
                    || !kvk_buf_read(tg.o, 0, h, bn * C * F)) goto fail;
                for (size_t b = 0; b < bn; b++) { float *o = out + (b0 + b) * C; const float *hb = h + b * C; for (size_t c = 0; c < C; c++) o[c] += hb[c]; }
            }
        }
    }
    tg.calls++; tg.t_gpu += now_sec() - t0;
    tg_note_gpu(mode, cls, macs, now_sec() - t0);
    return 1;
fail:
    /* a GPU falhou no meio: so e seguro se nada foi acumulado; o modo 0 sobrescreve, os outros nao */
    fprintf(stderr, "treino: erro na GPU (%s)\n", kvk_error());
    die("treino: a GPU falhou no meio de um produto; rode de novo com KATANA_TRAIN_GPU=0");
    return 0;
}

/* ---- produto dividido entre a GPU e a CPU (modos 0 e 1) ----
   A GPU recebe as primeiras linhas de W (uma submissao, sem esperar) e a CPU faz o resto enquanto ela trabalha; no fim
   soma/espalha o resultado da GPU. So quando o produto cabe num lote so; 0 = nao deu, o chamador faz tudo. */
typedef struct { int on, mode; size_t B, rn, R, C; float *out, *h; double t0; } TgPend;
static TgPend tgp;
static int tg_begin(int mode, TPar *p, size_t rg, const float *in1, float *out, int B) {
    if (!tg_init() || !p->mat || tgp.on) return 0;
    const size_t R = p->rows, C = p->cols, F = 4, ch = tg.chunk / F, st = tg_stride(p);
    const int wt = tg_wt(p);
    if (wt < 0 || rg < 16 || rg >= R || C % 8) return 0;
    if (!tg_resident(p) && rg * st > tg.chunk) return 0;
    const int res = p->gstat == 1;
    const size_t rn = rg, mx = C > rn ? C : rn;
    if ((size_t)B * mx > ch) return 0;
    const KvkBuf wb = res ? tg.ar[p->gar] : tg.ws;
    const size_t wo = res ? p->goff : 0;
    const uint8_t *src = tg_src(p);
    const double t0 = now_sec();
    float *h = tg_host((size_t)B * mx);
    if (!res && !kvk_buf_write_q(tg.ws, 0, src, rn * st)) return 0;
    const int sm = (size_t)B <= tg.nsmall;
    if (mode == 0) {
        if (!kvk_buf_write_q(tg.x, 0, in1, (size_t)B * C * F)
            || !tg_run(sm ? 3 : 0, wt, wb, tg.x, tg.o, (uint32_t)rn, (uint32_t)B, (uint32_t)C, st, wo)) return 0;
    } else {
        for (int b = 0; b < B; b++) memcpy(h + (size_t)b * rn, in1 + (size_t)b * R, rn * F);
        if (!kvk_buf_write_q(tg.x, 0, h, (size_t)B * rn * F)
            || !tg_run(sm ? 4 : 1, wt, wb, tg.x, tg.o, (uint32_t)C, (uint32_t)B, (uint32_t)rn, st, wo)) return 0;
    }
    if (!kvk_flush()) return 0;
    tgp = (TgPend){ 1, mode, (size_t)B, rn, R, C, out, h, t0 };
    return 1;
}
/* espera a GPU, entrega o resultado dela; devolve os segundos que esperou */
static double tg_end(void) {
    const double w0 = now_sec();
    const size_t B = tgp.B, rn = tgp.rn, R = tgp.R, C = tgp.C;
    float *h = tgp.h;
    tgp.on = 0;
    if (tgp.mode == 0) {
        if (!kvk_buf_read(tg.o, 0, h, B * rn * 4)) die("treino: a GPU falhou num produto dividido; rode de novo com KATANA_TRAIN_GPU=0");
        for (size_t b = 0; b < B; b++) memcpy(tgp.out + b * R, h + b * rn, rn * 4);
    } else {
        if (!kvk_buf_read(tg.o, 0, h, B * C * 4)) die("treino: a GPU falhou num produto dividido; rode de novo com KATANA_TRAIN_GPU=0");
        for (size_t b = 0; b < B; b++) { float *o = tgp.out + b * C; const float *hb = h + b * C; for (size_t c = 0; c < C; c++) o[c] += hb[c]; }
    }
    return now_sec() - w0;
}

/* medida das partes do passo (KATANA_TRAIN_PROF=1 imprime no fim): segundos somados por parte */
enum { TP_MV, TP_MVT, TP_GRAD, TP_ATT_F, TP_ATT_B, TP_HEAD, TP_FWD, TP_BACK, TP_OPT, TP_DN_F, TP_DN_B, TP_MOE_F, TP_MOE_B, TP_ANCHOR, TP_DN_RF, TP_DN_RB, TP_NPROF };
static double tprof[TP_NPROF];
static const char *tprof_name[TP_NPROF] = { "produto W x (ida)", "produto W^T dy (volta)", "gradiente dos pesos", "atencao (ida)", "atencao (volta)",
                                            "saida: logits e perda", "ida inteira", "volta inteira", "otimizador",
                                            "deltanet sem produtos (ida)", "deltanet sem produtos (volta)", "moe sem produtos (ida)", "moe sem produtos (volta)",
                                            "ancora: ida do modelo base", "deltanet: so a recorrencia (ida)", "deltanet: so a recorrencia (volta)" };

/* medida dos produtos por classe de tensor (nome sem a camada e sem o especialista), por modo (0 W x, 1 W^T dy, 2 gradiente)
   e por lado (0 GPU, 1 CPU): segundos, produtos e multiplicacoes. Inclui a parte de posto baixo dos adaptadores. */
static struct { char nm[40]; double t[3][2], macs[3][2]; long n[3][2]; } tpc[64];
static int ntpc;
/* a tabela e o indice da classe guardado no tensor mudam aqui: uma trava para quem chama de mais de uma thread */
static pthread_mutex_t tpc_mu = PTHREAD_MUTEX_INITIALIZER;
static void tpc_add(const TPar *cp, int mode, int cpu, int B, double sec) {
    TPar *p = (TPar *)cp;
    pthread_mutex_lock(&tpc_mu);
    if (!p->pcls) {
        const char *s = p->name;
        if (!strncmp(s, "blk.", 4)) { s += 4; while (*s && *s != '.') s++; if (*s) s++; }
        char nm[sizeof p->name]; snprintf(nm, sizeof nm, "%s", s);
        char *w = strstr(nm, ".weight"); if (w) *w = 0;
        nm[sizeof tpc[0].nm - 1] = 0;
        int i = 0;
        while (i < ntpc && strcmp(tpc[i].nm, nm)) i++;
        if (i == ntpc) { if (ntpc == 64) i = 63; else { memcpy(tpc[i].nm, nm, sizeof tpc[i].nm); ntpc++; } }
        p->pcls = i + 1;
    }
    __typeof__(tpc[0]) *c = &tpc[p->pcls - 1];
    c->t[mode][cpu] += sec; c->n[mode][cpu]++; c->macs[mode][cpu] += (double)p->rows * p->cols * B;
    pthread_mutex_unlock(&tpc_mu);
}
static void tpc_print(void) {
    printf("produtos por classe de tensor (s = segundos, G = bilhoes de multiplicacoes):\n");
    static const char *mn[3] = { "W x", "W^T dy", "grad" };
    pthread_mutex_lock(&tpc_mu);
    for (;;) {                                           /* da classe mais cara para a mais barata */
        int b = -1; double bt = 0;
        for (int i = 0; i < ntpc; i++) { double t = 0; for (int m = 0; m < 3; m++) t += tpc[i].t[m][0] + tpc[i].t[m][1]; if (t > bt) { bt = t; b = i; } }
        if (b < 0) break;
        printf("  %-22s %7.2f s:", tpc[b].nm, bt);
        for (int m = 0; m < 3; m++) for (int s = 0; s < 2; s++) if (tpc[b].n[m][s])
            printf("  %s %s %ld em %.2f s (%.0f G)", mn[m], s ? "CPU" : "GPU", tpc[b].n[m][s], tpc[b].t[m][s], tpc[b].macs[m][s] / 1e9);
        printf("\n");
        memset(tpc[b].t, 0, sizeof tpc[b].t);
    }
    pthread_mutex_unlock(&tpc_mu);
}

/* tempo de uma parte sem os produtos que ela chama (os produtos tem os seus proprios contadores) */
#define TPX_BEGIN double tpx_t = now_sec(), tpx_p = tprof[TP_MV] + tprof[TP_MVT] + tprof[TP_GRAD]
#define TPX_END(i) (tprof[i] += now_sec() - tpx_t - (tprof[TP_MV] + tprof[TP_MVT] + tprof[TP_GRAD] - tpx_p))

/* rascunho grande que quem pede escreve inteiro antes de ler: nao e zerado (zerar centenas de MB por camada custa segundos por janela) */
static void *t_tmp(size_t n, size_t sz) {
    const size_t bytes = n * sz;
    void *p = malloc(bytes > 0 ? bytes : 1);
    if (!p) die("sem memoria");
    return p;
}

/* trabalho pequeno roda na thread principal; pool_for so compensa com trabalho suficiente */
static void t_pfor(PoolFn fn, void *ctx, int total, size_t work) {
    if (work < 40000 || pool.n <= 1) fn(ctx, 0, total);
    else pool_for(fn, ctx, total, total / (pool.n * 4) + 1);
}

/* ---- produtos com um parametro (treinavel em float, ou congelado direto do formato do GGUF) ---- */
typedef struct { const TPar *p; float *out; const float *x; float *tmp; int B; } TMvJob;

/* linha r do parametro em float (mestre, ou desquantizada em tmp) */
static const float *tp_row(const TPar *p, size_t r, float *tmp) {
    if (p->w && !tm_off) return p->w + r * p->cols;
    if (p->vec) return p->vec;
    if (p->mat->f) return p->mat->f + r * p->cols;
    dequant(p->mat->type, p->mat->q + r * p->mat->stride, tmp, p->cols);
    return tmp;
}

#include "train_kernels.c"   /* kernels em blocos dos produtos da CPU (KATANA_TRAIN_KERNEL=0 usa os lacos simples abaixo) */

/* tenta o produto dividido (GPU: primeiras linhas, CPU: o resto, ao mesmo tempo). A fracao da GPU parte da razao das medidas
   de cada lado e se ajusta pelo que se viu: se a CPU terminou e a GPU ainda nao (esperou), a GPU leva menos da proxima vez;
   se a GPU ja tinha terminado, leva mais. KATANA_TRAIN_GPU_SPLIT=1 liga (desligado
   por padrao: o teste do gradiente ainda nao passa por este caminho). */
static int tp_split(int mode, const TPar *cp, const float *in, float *out, int B) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("KATANA_TRAIN_GPU_SPLIT"); on = e ? atoi(e) != 0 : 0; }
    TPar *p = (TPar *)cp;
    if (!on || !tk_on() || tg.fixed || !p->mat || p->rows < 64) return 0;
    if (!tg_init()) return 0;
    const double macs = (double)p->rows * p->cols * B;
    if (macs < 4194304.0) return 0;
    const int b = tg_bucket(macs), cls = p->gstat == 1 ? 0 : 1;
    __typeof__(tg.gcal[0][0][0]) *g = &tg.gcal[mode][cls][b], *c = &tg.ccal[mode][b];
    if (g->n < 3 || c->n < 3) return 0;                          /* sem medida dos dois lados: o caminho comum mede */
    double *sh = &tg.share[mode][b];
    if (*sh <= 0) *sh = c->ema / (g->ema + c->ema);
    if (*sh < 0.05) return 0;                                    /* a GPU nao ajuda neste tamanho */
    const size_t R = p->rows, C = p->cols;
    size_t rg = (size_t)(*sh * (double)R) & ~(size_t)15;
    if (rg < 16) return 0;
    if (rg > R - 16) rg = (R - 16) & ~(size_t)15;
    const double t0 = now_sec();
    if (!tg_begin(mode, p, rg, in, out, B)) return 0;
    const size_t Rc = R - rg;
    TPar sp = *p; Mat sm = *p->mat;
    if (sm.f) sm.f += rg * C; else sm.q += rg * sm.stride;
    if (p->w) sp.w = p->w + rg * C;
    sp.mat = &sm; sp.rows = Rc;
    const double c0 = now_sec();
    if (mode == 0) {
        float *t = xalloc((size_t)B * Rc, 4);
        tk_mv(&sp, t, in, B);
        for (int k = 0; k < B; k++) memcpy(out + (size_t)k * R + rg, t + (size_t)k * Rc, Rc * 4);
        free(t);
    } else {
        float *t = xalloc((size_t)B * Rc, 4);
        for (int k = 0; k < B; k++) memcpy(t + (size_t)k * Rc, in + (size_t)k * R + rg, Rc * 4);
        tk_mvT(&sp, out, t, B);
        free(t);
    }
    const double tc = now_sec() - c0;
    const double waited = tg_end();
    tg_note_cpu(mode, (double)Rc * C * B, tc);
    if (waited > 0.1 * tc) { *sh *= 0.85; g->ema = g->ema * 0.8 + 0.2 * (now_sec() - t0 - 0.0) / ((double)rg * C * B); }
    else *sh = *sh * 1.12 > 0.9 ? 0.9 : *sh * 1.12;
    tg.nsplit++; tg_ns[mode][0]++; tg_ts[mode][0] += now_sec() - t0 - tc;
    return 1;
}

/* out[b][r] = W[r] . x[b] para B vetores de entrada (cada linha e lida/desquantizada uma vez para o lote) */
static void tmv_job(void *ctx, int r0, int r1) {
    const TMvJob *j = (const TMvJob *)ctx;
    const size_t C = j->p->cols, R = j->p->rows;
    float *tmp = xalloc(C, sizeof(float));
    for (int r = r0; r < r1; r++) {
        const float *w = tp_row(j->p, (size_t)r, tmp);
        for (int b = 0; b < j->B; b++) j->out[(size_t)b * R + r] = dot(w, j->x + (size_t)b * C, (int)C);
    }
    free(tmp);
}
/* z[b][k] = A[k] . x[b] */
/* partes de posto baixo dos produtos, em threads por token (ou por linha do gradiente); cada tarefa usa os campos de que precisa */
typedef struct { const TPar *p; const float *x, *dy, *z; float *o, *t; int B; } TLrJob;
static void tlr_az_job(void *ctx, int b0, int b1) {                 /* o[b][k] = A[k] . x[b] */
    const TLrJob *j = (const TLrJob *)ctx; const TPar *p = j->p; const size_t C = p->cols;
    for (int b = b0; b < b1; b++) for (int k = 0; k < p->r; k++) j->o[(size_t)b * p->r + k] = dot(p->a + (size_t)k * C, j->x + (size_t)b * C, (int)C);
}
static void tlr_bz_job(void *ctx, int b0, int b1) {                 /* o[b][i] += s B[i] . z[b] */
    const TLrJob *j = (const TLrJob *)ctx; const TPar *p = j->p; const size_t R = p->rows;
    for (int b = b0; b < b1; b++) {
        const float *zb = j->z + (size_t)b * p->r;
        float *o = j->o + (size_t)b * R;
        for (size_t i = 0; i < R; i++) o[i] += p->s * dot(p->b + i * p->r, zb, p->r);
    }
}
static void tlr_bt_job(void *ctx, int b0, int b1) {                 /* t[b][k] = sum_i dy[b][i] B[i][k] */
    const TLrJob *j = (const TLrJob *)ctx; const TPar *p = j->p; const size_t R = p->rows;
    for (int b = b0; b < b1; b++) {
        float *t = j->t + (size_t)b * p->r;
        const float *d = j->dy + (size_t)b * R;
        memset(t, 0, sizeof(float) * p->r);
        for (size_t i = 0; i < R; i++) { const float a = d[i]; if (a == 0.0f) continue; const float *bi = p->b + i * p->r; for (int k = 0; k < p->r; k++) t[k] += a * bi[k]; }
    }
}
static void tlr_at_job(void *ctx, int b0, int b1) {                 /* o[b] += s A^T t[b], com a mascara do dropout */
    const TLrJob *j = (const TLrJob *)ctx; const TPar *p = j->p; const int C = (int)p->cols;
    float *u = tm_drop_on(p) ? xalloc(C, 4) : NULL;
    for (int b = b0; b < b1; b++) {
        const float *t = j->t + (size_t)b * p->r;
        float *o = j->o + (size_t)b * C;
        if (u) memset(u, 0, (size_t)C * 4);
        float *oo = u ? u : o;
        for (int k = 0; k < p->r; k++) { const float tk = p->s * t[k]; const float *ak = p->a + (size_t)k * C; for (int c = 0; c < C; c++) oo[c] += tk * ak[c]; }
        if (u) { tm_drop_row(p, b, u, C); for (int c = 0; c < C; c++) o[c] += u[c]; }     /* a mascara do dropout vale tambem na volta */
    }
    free(u);
}
static void tlr_gb_job(void *ctx, int i0, int i1) {                 /* gB[i] += s sum_b dy[b][i] z[b] (tokens em ordem) */
    const TLrJob *j = (const TLrJob *)ctx; TPar *p = (TPar *)j->p; const size_t R = p->rows;
    for (int b = 0; b < j->B; b++) {
        const float *d = j->dy + (size_t)b * R, *zb = j->z + (size_t)b * p->r;
        for (int i = i0; i < i1; i++) {
            const float a = d[i]; if (a == 0.0f) continue;
            float *gb = p->gb + (size_t)i * p->r;
            for (int k = 0; k < p->r; k++) gb[k] += p->s * a * zb[k];
        }
    }
}
static void tlr_ga_job(void *ctx, int k0, int k1) {                 /* gA[k] += s sum_b t[b][k] x[b] (tokens em ordem) */
    const TLrJob *j = (const TLrJob *)ctx; TPar *p = (TPar *)j->p; const size_t C = p->cols;
    for (int k = k0; k < k1; k++) {
        float *ga = p->ga + (size_t)k * C;
        for (int b = 0; b < j->B; b++) {
            const float tk = p->s * j->t[(size_t)b * p->r + k]; if (tk == 0.0f) continue;
            const float *xb = j->x + (size_t)b * C;
            for (size_t c = 0; c < C; c++) ga[c] += tk * xb[c];
        }
    }
}
static float *tp_az(const TPar *p, const float *x, int B) {
    const size_t C = p->cols;
    float *z = xalloc((size_t)B * p->r, 4);
    float *xd = tm_drop_x(p, x, B);                      /* dropout do adaptador (so no treino): mascara sobre a entrada */
    TLrJob j = { .p = p, .x = xd ? xd : x, .o = z, .B = B };
    t_pfor(tlr_az_job, &j, B, (size_t)B * p->r * C);
    free(xd);
    return z;
}
static void tp_mv(const TPar *p, float *out, const float *x, int B) {
    TMvJob j = { p, out, x, NULL, B };
    const double p0 = now_sec();
    int cpu = 0;
    if (!(tm_off && p->w) && tp_split(0, p, x, out, B)) {}
    else if (tg_prod(0, (TPar *)p, x, NULL, out, B)) { tg_ts[0][0] += now_sec() - p0; tg_ns[0][0]++; }
    else {
        const double c0 = now_sec();
        if (tk_on()) tk_mv(p, out, x, B); else pool_for(tmv_job, &j, (int)p->rows, 16);
        tg_note_cpu(0, (double)p->rows * p->cols * B, now_sec() - c0);
        cpu = 1;
    }
    if (!p->r || tm_off) { tprof[TP_MV] += now_sec() - p0; tpc_add(p, 0, cpu, B, now_sec() - p0); return; }
    float *z = tp_az(p, x, B);
    TLrJob lj = { .p = p, .z = z, .o = out, .B = B };
    t_pfor(tlr_bz_job, &lj, B, (size_t)B * p->rows * p->r);
    free(z);
    if (!tm_nodora && tm_has_dora(p)) { tm_dora_prep(p); tm_dora_scale(p, out, B); }
    tprof[TP_MV] += now_sec() - p0; tpc_add(p, 0, cpu, B, now_sec() - p0);
}

/* dx[b][c] += sum_r dy[b][r] W[r][c] (transposto): cada thread soma num pedaco das colunas */
typedef struct { const TPar *p; float *dx; const float *dy; int B; } TMtJob;
static void tmt_job(void *ctx, int c0, int c1) {
    const TMtJob *j = (const TMtJob *)ctx;
    const size_t C = j->p->cols, R = j->p->rows;
    float *tmp = xalloc(C, sizeof(float));
    for (size_t r = 0; r < R; r++) {
        const float *w = tp_row(j->p, r, tmp);
        for (int b = 0; b < j->B; b++) {
            const float a = j->dy[(size_t)b * R + r];
            if (a == 0.0f) continue;
            float *o = j->dx + (size_t)b * C;
            for (int c = c0; c < c1; c++) o[c] += a * w[c];
        }
    }
    free(tmp);
}
static void tp_mvT_(const TPar *p, float *dx, const float *dy, int B);
static void tp_mvT(const TPar *p, float *dx, const float *dy, int B) {
    float *dys = p->r && !tm_off ? tm_dora_dy(p, dy, B) : NULL;      /* DoRA: o fator das linhas escala dy antes do produto */
    tp_mvT_(p, dx, dys ? dys : dy, B);
    free(dys);
}
static void tp_mvT_(const TPar *p, float *dx, const float *dy, int B) {
    TMtJob j = { p, dx, dy, B };
    const int C = (int)p->cols;
    const double p0 = now_sec();
    int cpu = 0;
    if (!(tm_off && p->w) && tp_split(1, p, dy, dx, B)) {}
    else if (tg_prod(1, (TPar *)p, dy, NULL, dx, B)) { tg_ts[1][0] += now_sec() - p0; tg_ns[1][0]++; }
    else {
        const double c0 = now_sec();
        if (tk_on()) tk_mvT(p, dx, dy, B); else pool_for(tmt_job, &j, C, C / (pool.n > 1 ? pool.n : 1) + 1);
        tg_note_cpu(1, (double)p->rows * p->cols * B, now_sec() - c0);
        cpu = 1;
    }
    if (!p->r || tm_off) { tprof[TP_MVT] += now_sec() - p0; tpc_add(p, 1, cpu, B, now_sec() - p0); return; }
    float *t = xalloc((size_t)B * p->r, 4);               /* dx += s * A^T (B^T dy) */
    TLrJob lj = { .p = p, .dy = dy, .t = t, .o = dx, .B = B };
    t_pfor(tlr_bt_job, &lj, B, (size_t)B * p->rows * p->r);
    t_pfor(tlr_at_job, &lj, B, (size_t)B * p->r * C);
    free(t);
    tprof[TP_MVT] += now_sec() - p0; tpc_add(p, 1, cpu, B, now_sec() - p0);
}

/* gradiente de W: g[r][c] += sum_b dy[b][r] x[b][c] (so se treinavel) */
typedef struct { TPar *p; const float *dy, *x; int B; } TGJob;
static void tg_job(void *ctx, int r0, int r1) {
    const TGJob *j = (const TGJob *)ctx;
    const size_t C = j->p->cols, R = j->p->rows;
    for (int r = r0; r < r1; r++) {
        float *g = j->p->g + (size_t)r * C;
        for (int b = 0; b < j->B; b++) {
            const float a = j->dy[(size_t)b * R + r];
            if (a == 0.0f) continue;
            const float *x = j->x + (size_t)b * C;
            for (size_t c = 0; c < C; c++) g[c] += a * x[c];
        }
    }
}
static void tp_grad_(TPar *p, const float *dy, const float *x, int B);
static void tp_grad(TPar *p, const float *dy, const float *x, int B) {
    const double p0 = now_sec();
    float *dys = p->r && !tm_off ? tm_dora_back(p, dy, x, B) : NULL;     /* DoRA: gradiente da magnitude; o resto usa fator * dy */
    tp_grad_(p, dys ? dys : dy, x, B);
    free(dys);
    tprof[TP_GRAD] += now_sec() - p0;
    if (p->r || p->g) tpc_add(p, 2, 1, B, now_sec() - p0);
}
static void tp_grad_(TPar *p, const float *dy, const float *x, int B) {
    if (p->r) {                                        /* gB += s dy (A x)^T ; gA += s (B^T dy) x^T */
        const size_t R = p->rows, C = p->cols;
        float *z = tp_az(p, x, B), *t = xalloc((size_t)B * p->r, 4);
        float *xd = tm_drop_x(p, x, B);
        TLrJob lj = { .p = p, .x = xd ? xd : x, .dy = dy, .z = z, .t = t, .B = B };
        t_pfor(tlr_bt_job, &lj, B, (size_t)B * R * p->r);
        const size_t wb = (size_t)B * R * p->r, wa = (size_t)B * p->r * C;
        if (wb < 40000 || pool.n <= 1) tlr_gb_job(&lj, 0, (int)R); else pool_for(tlr_gb_job, &lj, (int)R, (int)R / (pool.n * 2) + 1);
        if (wa < 40000 || pool.n <= 1) tlr_ga_job(&lj, 0, p->r); else pool_for(tlr_ga_job, &lj, p->r, 1);
        free(z); free(t); free(xd);
        return;
    }
    if (!p->g) return;
    if (tg_prod(2, p, dy, x, p->g, B)) return;
    if (tk_on()) { tk_grad(p, dy, x, B); return; }
    TGJob j = { p, dy, x, B };
    pool_for(tg_job, &j, (int)p->rows, 16);
}

#include "train_kernels_test.c"   /* katana kerneltest: kernels em blocos x lacos simples */

static const float *tp_vec(const TPar *p) { return p->w && !tm_off ? p->w : p->vec; }

/* RMSNorm de B vetores: y = g * x * inv, inv guardado para o passo para tras */
typedef struct { const float *g, *x; float *y, *inv; int d; float eps; } TRmsJob;
static void t_rms_job(void *ctx, int b0, int b1) {
    const TRmsJob *j = (const TRmsJob *)ctx;
    const int d = j->d;
    for (int b = b0; b < b1; b++) {
        const float *xi = j->x + (size_t)b * d; float *yi = j->y + (size_t)b * d;
        double ss = 0; for (int i = 0; i < d; i++) ss += (double)xi[i] * xi[i];
        const float iv = 1.0f / sqrtf((float)(ss / d) + j->eps);
        j->inv[b] = iv;
        for (int i = 0; i < d; i++) yi[i] = (j->g ? j->g[i] : 1.0f) * (xi[i] * iv);
    }
}
static void t_rms(const TPar *gp, const float *x, float *y, float *inv, int B, int d, float eps) {
    TRmsJob j = { gp ? tp_vec(gp) : NULL, x, y, inv, d, eps };   /* gp NULL: norma sem peso (gemma4: v e entrada do roteador) */
    t_pfor(t_rms_job, &j, B, (size_t)B * d);
}
/* passo para tras da RMSNorm: dx += ..., dg += dy * x * inv (o dg soma em ordem, fora das threads) */
typedef struct { const float *g, *x, *inv, *dy; float *dx; int d; } TRmsBJob;
static void t_rms_back_job(void *ctx, int b0, int b1) {
    const TRmsBJob *j = (const TRmsBJob *)ctx;
    const int d = j->d;
    for (int b = b0; b < b1; b++) {
        const float *xi = j->x + (size_t)b * d, *dyi = j->dy + (size_t)b * d; float *dxi = j->dx + (size_t)b * d;
        const float iv = j->inv[b], *g = j->g;
        double s = 0; for (int i = 0; i < d; i++) s += (double)g[i] * dyi[i] * xi[i];
        const float k = (float)(s / d) * iv * iv * iv;
        for (int i = 0; i < d; i++) dxi[i] += iv * g[i] * dyi[i] - xi[i] * k;
    }
}
static void t_rms_back(TPar *gp, const float *x, const float *inv, const float *dy, float *dx, int B, int d) {
    static float *one; static int none;
    if (!gp && none < d) { free(one); one = xalloc((size_t)d, 4); for (int i = 0; i < d; i++) one[i] = 1.0f; none = d; }
    TRmsBJob j = { gp ? tp_vec(gp) : one, x, inv, dy, dx, d };
    t_pfor(t_rms_back_job, &j, B, (size_t)B * d);
    if (gp && gp->g) for (int b = 0; b < B; b++) {
        const float *xi = x + (size_t)b * d, *dyi = dy + (size_t)b * d; const float iv = inv[b];
        for (int i = 0; i < d; i++) gp->g[i] += dyi[i] * xi[i] * iv;
    }
}

static int t_dn_ck(void);
/* fim de uma fase do treino (calor dos especialistas, sonda, validacao, o laco dos passos): solta o rascunho guardado e
   devolve ao sistema o que o heap segura livre. Dentro de uma fase o heap nao encolhe de proposito (mallopt em train_main:
   os rascunhos de cada camada iriam e voltariam do sistema); sem isto o processo ficava com o pico da fase mais cara ate sair. */
static void t_mem_release(void) {
    tk_big_drop();
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}
/* memoria residente do processo agora e o pico (MB); 0 = nao sei (so Linux) */
static void t_mem_now(double *rss, double *peak) {
    *rss = *peak = 0;
#ifdef __linux__
    FILE *f = fopen("/proc/self/status", "r");
    char ln[160]; unsigned long long kb;
    while (f && fgets(ln, sizeof ln, f)) {
        if (sscanf(ln, "VmHWM: %llu kB", &kb) == 1) *peak = kb / 1024.0;
        if (sscanf(ln, "VmRSS: %llu kB", &kb) == 1) *rss = kb / 1024.0;
    }
    if (f) fclose(f);
#endif
}
static void t_mem_phase(const char *what) {              /* fim de fase: devolve e, com KATANA_TRAIN_PROF, mostra quanto */
    double r0, r1, pk;
    t_mem_now(&r0, &pk);
    t_mem_release();
    t_mem_now(&r1, &pk);
    if (getenv("KATANA_TRAIN_PROF") && pk > 0) printf("memoria apos %s: residente %.0f MB -> %.0f MB (pico do processo %.0f MB)\n", what, r0, r1, pk);
}

/* ---- ativacoes de uma sequencia ---- */
typedef struct {
    int T, Tmax, H, Hs, K, E;   /* T: tokens desta sequencia (<= Tmax, o alocado); H: largura do feed-forward denso; Hs: compartilhados */
    int fixsel;                 /* 1: o MoE reusa os escolhidos ja guardados (gradcheck: a escolha dos K e degrau, sem derivada) */
    float *x, *xn1, *inv1, *qr, *kr, *invq, *invk, *q, *k, *v, *P, *ao, *xm, *xn2, *inv2, *a, *u, *h;    /* [L][...] */
    /* MoE, por camada: probabilidades do roteador, escolhidos, pesos, intermediarios e saidas de cada escolhido */
    float *pr, *ew, *ea, *eu, *eh, *eo; int *sel;
    float *sa, *su, *sh, *so, *sgt;     /* compartilhados: intermediarios, saida e portao */
    float *qg, *apre;                   /* atencao com portao: q e portao intercalados; saida antes do portao */
    /* Gated DeltaNet: entrada da convolucao, convolucao antes e depois da SiLU, q/k normalizados e seus fatores, z,
       alpha, beta, decaimento, beta sigmoide, estados S (T+1 por camada), saida da recorrencia, fator da norma,
       saida normalizada e saida com portao */
    float *draw, *dcy, *dcs, *dqk, *diqk, *dzz, *dal, *dbe, *ddec, *dbet, *dS, *dor, *dio, *don, *dog;
    float *xf, *xnf, *invf;
    int qdm, kvdm;              /* largura de q e de k/v por token reservada em cada camada */
    /* gemma4: v antes da norma e fator dela, saida da atencao e do FFN denso antes das normas extras, entrada do
       roteador (sem peso e com escala), entrada dos especialistas, soma deles, soma dos ramos */
    float *gvr, *ginvv, *gyo, *gipa, *gyd, *gip1, *gxrn, *gir, *gxr, *gxe, *gie, *gyb, *gip2, *gs, *gipf;
    /* qwen4exp: estado dos ramos antes de cada bloco, saida dos blocos, peso por ramo; n-gramas (uma camada so); blocos que
       o indexador escolheu [camada de atencao][T][T / ratio] */
    float *qx, *qxm, *qya, *qyf, *qia, *qif, *pe, *pK, *pV, *pX, *pik, *piq, *pic, *pg, *pG, *pN, *pY;
    uint8_t *qmk;
} TAct;

static size_t g_ta_bytes;      /* bytes das ativacoes da ultima tact_alloc */
static int g_ta_dry;              /* 1: tact_alloc so faz a conta (g_ta_bytes), sem alocar */
static void *ta_alloc(size_t n, size_t sz) { g_ta_bytes += n * sz; return g_ta_dry ? NULL : xalloc(n, sz); }
static void tact_q4(TAct *A, const Config *c, int T);
static void tact_alloc(TAct *A, const Config *c, int T) {
    g_ta_bytes = 0;
    const size_t hdm = c->g4 && c->hd_swa > c->hd ? (size_t)c->hd_swa : (size_t)c->hd;
    const size_t L = c->n_layers, d = c->dim, qd = (size_t)c->n_heads * hdm, kvd = (size_t)c->n_kv * hdm;
    memset(A, 0, sizeof *A);
    A->qdm = (int)qd; A->kvdm = (int)kvd;
    A->T = T; A->Tmax = T;
    A->H = c->n_expert ? (c->hidden_dense > 0 ? c->hidden_dense : 1) : c->hidden;
    A->E = c->n_expert; A->K = c->n_expert ? c->n_used : 0; A->Hs = c->n_shared * c->hidden;
    const size_t H = A->H;
    A->xn1 = ta_alloc(L * T * d, 4); A->xn2 = ta_alloc(L * T * d, 4);
    if (c->q4e) tact_q4(A, c, T);
    else {
        A->x = ta_alloc(L * T * d, 4); A->xm = ta_alloc(L * T * d, 4); A->inv1 = ta_alloc(L * T, 4); A->inv2 = ta_alloc(L * T, 4);
        A->xf = ta_alloc((size_t)T * d, 4); A->xnf = ta_alloc((size_t)T * d, 4); A->invf = ta_alloc(T, 4);
    }
    A->qr = ta_alloc(L * T * qd, 4); A->kr = ta_alloc(L * T * kvd, 4);
    A->invq = ta_alloc(L * T * c->n_heads, 4); A->invk = ta_alloc(L * T * c->n_kv, 4);
    A->q = ta_alloc(L * T * qd, 4); A->k = ta_alloc(L * T * kvd, 4); A->v = ta_alloc(L * T * kvd, 4);
    A->P = ta_alloc((size_t)T, 4); A->ao = ta_alloc(L * T * qd, 4);      /* P: uma linha de rascunho (a atencao e refeita na volta) */
    A->a = ta_alloc(L * T * H, 4); A->u = ta_alloc(L * T * H, 4); A->h = ta_alloc(L * T * H, 4);
    if (A->E) {
        const size_t K = A->K, He = c->hidden;
        A->pr = ta_alloc(L * T * A->E, 4); A->ew = ta_alloc(L * T * K, 4); A->sel = ta_alloc(L * T * K, sizeof(int));
        A->ea = ta_alloc(L * T * K * He, 4); A->eu = ta_alloc(L * T * K * He, 4); A->eh = ta_alloc(L * T * K * He, 4); A->eo = ta_alloc(L * T * K * d, 4);
        if (A->Hs) { A->sa = ta_alloc(L * T * A->Hs, 4); A->su = ta_alloc(L * T * A->Hs, 4); A->sh = ta_alloc(L * T * A->Hs, 4); }
        A->so = ta_alloc(L * T * d, 4); A->sgt = ta_alloc(L * T, 4);
    }
    if (c->attn_gated) { A->qg = ta_alloc(L * T * 2 * qd, 4); A->apre = ta_alloc(L * T * qd, 4); }
    if (c->ssm_inner) {
        const size_t C = dn_channels(c), kd2 = 2 * (size_t)c->ssm_groups * c->ssm_state, nv = c->ssm_rank, in = c->ssm_inner;
        A->draw = ta_alloc(L * T * C, 4); A->dcy = ta_alloc(L * T * C, 4); A->dcs = ta_alloc(L * T * C, 4);
        A->dqk = ta_alloc(L * T * kd2, 4); A->diqk = ta_alloc(L * T * 2 * c->ssm_groups, 4);
        A->dzz = ta_alloc(L * T * in, 4); A->dal = ta_alloc(L * T * nv, 4); A->dbe = ta_alloc(L * T * nv, 4);
        A->ddec = ta_alloc(L * T * nv, 4); A->dbet = ta_alloc(L * T * nv, 4);
        A->dS = ta_alloc(L * ((size_t)T / t_dn_ck() + 1) * (size_t)c->ssm_state * in, 4);
        A->dor = ta_alloc(L * T * in, 4); A->dio = ta_alloc(L * T * nv, 4); A->don = ta_alloc(L * T * in, 4); A->dog = ta_alloc(L * T * in, 4);
    }
    if (c->g4) {
        A->gvr = ta_alloc(L * T * kvd, 4); A->ginvv = ta_alloc(L * T * c->n_kv, 4);
        A->gyo = ta_alloc(L * T * d, 4); A->gipa = ta_alloc(L * T, 4); A->gyd = ta_alloc(L * T * d, 4); A->gip1 = ta_alloc(L * T, 4);
        A->gs = ta_alloc(L * T * d, 4); A->gipf = ta_alloc(L * T, 4);
        if (A->E) {
            A->gxrn = ta_alloc(L * T * d, 4); A->gir = ta_alloc(L * T, 4); A->gxr = ta_alloc(L * T * d, 4);
            A->gxe = ta_alloc(L * T * d, 4); A->gie = ta_alloc(L * T, 4); A->gyb = ta_alloc(L * T * d, 4); A->gip2 = ta_alloc(L * T, 4);
        }
    }
}
static void tact_free(TAct *A) {
    float *fs[] = { A->x, A->xn1, A->inv1, A->qr, A->kr, A->invq, A->invk, A->q, A->k, A->v, A->P, A->ao, A->xm, A->xn2, A->inv2,
                    A->a, A->u, A->h, A->pr, A->ew, A->ea, A->eu, A->eh, A->eo, A->sa, A->su, A->sh, A->so, A->sgt, A->xf, A->xnf, A->invf,
                    A->qg, A->apre, A->draw, A->dcy, A->dcs, A->dqk, A->diqk, A->dzz, A->dal, A->dbe, A->ddec, A->dbet, A->dS, A->dor, A->dio, A->don, A->dog,
                    A->gvr, A->ginvv, A->gyo, A->gipa, A->gyd, A->gip1, A->gxrn, A->gir, A->gxr, A->gxe, A->gie, A->gyb, A->gip2, A->gs, A->gipf,
                    A->qx, A->qxm, A->qya, A->qyf, A->qia, A->qif, A->pe, A->pK, A->pV, A->pX, A->pik, A->piq, A->pic, A->pg, A->pG, A->pN, A->pY };
    for (size_t i = 0; i < sizeof fs / sizeof fs[0]; i++) free(fs[i]);
    free(A->sel); free(A->qmk);
    memset(A, 0, sizeof *A);
}

static void t_rope(const Model *m, float *v, int nh, int pos, int inverse) {
    const Config *c = &m->cfg;
    const int hd = c->hd, rhalf = c->attn_gated && c->rope_dim > 0 && c->rope_dim < hd ? c->rope_dim / 2 : hd / 2;
    const int step = c->rope_neox ? 1 : 2, gap = c->rope_neox ? rhalf : 1;
    for (int i = 0; i < rhalf; i++) {
        const float ang = pos * m->rope_freq[i], cs = cosf(ang), sn = inverse ? -sinf(ang) : sinf(ang);
        for (int h = 0; h < nh; h++) {
            float *p = v + h * hd + step * i, a = p[0], b = p[gap];
            p[0] = a * cs - b * sn; p[gap] = a * sn + b * cs;
        }
    }
}

static void t_bias(const float *b, float *y, int B, int n) { if (b) for (int t = 0; t < B; t++) for (int i = 0; i < n; i++) y[(size_t)t * n + i] += b[i]; }

/* -x limitado a 80: com -ffast-math a sigmoide vetorizada da NaN quando exp(-x) passa do float (x abaixo de -88) */
static inline float t_nclamp(float x) { return x < -80.0f ? 80.0f : -x; }
static float t_silu(float g) { return g / (1.0f + expf(t_nclamp(g))); }
static float t_act(float g) {
    if (!g_gelu) return t_silu(g);
    return 0.5f * g * (1.0f + tanhf(0.7978845608f * (g + 0.044715f * g * g * g)));
}
static float t_dact(float g) {                         /* derivada da ativacao do GLU */
    if (!g_gelu) { const float sg = 1.0f / (1.0f + expf(t_nclamp(g))); return sg * (1.0f + g * (1.0f - sg)); }
    const float k = 0.7978845608f, th = tanhf(k * (g + 0.044715f * g * g * g));
    return 0.5f * (1.0f + th) + 0.5f * g * (1.0f - th * th) * k * (1.0f + 3.0f * 0.044715f * g * g);
}

#include "train_vk.c"            /* produtos nas unidades de matriz da placa e especialistas em lote */

/* SwiGLU com tres parametros: out = down(silu(gate x) * up x); guarda a, u, h */
static void t_glu_fwd(TTab *tt, int ig, int iu, int idn, const float *x, float *a, float *u, float *h, float *out, int B, int H) {
    tp_mv(&tt->p[ig], a, x, B);
    tp_mv(&tt->p[iu], u, x, B);
    for (size_t i = 0; i < (size_t)B * H; i++) h[i] = t_act(a[i]) * u[i];
    tp_mv(&tt->p[idn], out, h, B);
}
/* volta do SwiGLU: dy na saida; acumula em dx e nos gradientes */
static void t_glu_back(TTab *tt, int ig, int iu, int idn, const float *x, const float *a, const float *u, const float *h,
                       const float *dy, float *dx, int B, int H) {
    float *dh = xalloc((size_t)B * H, 4), *da = xalloc((size_t)B * H, 4), *du = xalloc((size_t)B * H, 4);
    tp_grad(&tt->p[idn], dy, h, B);
    tp_mvT(&tt->p[idn], dh, dy, B);
    for (size_t i = 0; i < (size_t)B * H; i++) {
        du[i] = dh[i] * t_act(a[i]);
        da[i] = dh[i] * u[i] * t_dact(a[i]);
    }
    tp_grad(&tt->p[ig], da, x, B); tp_mvT(&tt->p[ig], dx, da, B);
    tp_grad(&tt->p[iu], du, x, B); tp_mvT(&tt->p[iu], dx, du, B);
    free(dh); free(da); free(du);
}

/* agrupa os pares (token, k) por especialista numa so passada: ix = indices j (em ordem) de cada especialista, que ocupam
   ix[off[e] .. off[e+1]) */
static void t_moe_bucket(const int *sel, int n, int E, int *ix, int *off) {
    int *pos = xalloc((size_t)E, sizeof(int));
    memset(off, 0, (size_t)(E + 1) * sizeof(int));
    for (int j = 0; j < n; j++) off[sel[j] + 1]++;
    for (int e = 0; e < E; e++) off[e + 1] += off[e];
    for (int e = 0; e < E; e++) pos[e] = off[e];
    for (int j = 0; j < n; j++) ix[pos[sel[j]]++] = j;
    free(pos);
}

/* MoE da camada l (x = entrada normalizada [T][d]): roteador softmax, K melhores, pesos (renormalizados se o modelo
   pede), especialistas e compartilhados. out = soma. Guarda tudo para voltar. Mesma conta do motor (moe_route). */
static void t_moe_fwd(Model *m, TTab *tt, TAct *A, int l, const float *xr, const float *x, float *out) {
    const Config *c = &m->cfg;
    TPX_BEGIN;
    const int T = A->T, d = c->dim, E = A->E, K = A->K, He = c->hidden;
    float *pr = A->pr + (size_t)l * T * E, *ew = A->ew + (size_t)l * T * K;
    int *sel = A->sel + (size_t)l * T * K;
    float *ea = A->ea + (size_t)l * T * K * He, *eu = A->eu + (size_t)l * T * K * He, *eh = A->eh + (size_t)l * T * K * He;
    float *eo = A->eo + (size_t)l * T * K * d;
    tp_mv(&tt->p[tt->rt[l]], pr, xr, T);
    const float *ews = tt->ews[l] >= 0 ? tp_vec(&tt->p[tt->ews[l]]) : NULL;
    float *ch = xalloc(E, 4);
    for (int t = 0; t < T; t++) {
        float *p = pr + (size_t)t * E;
        softmax(p, E);
        memcpy(ch, p, (size_t)E * 4);
        float wsum = 0;
        for (int k = 0; k < K; k++) {
            int best = 0;
            if (A->fixsel) best = sel[(size_t)t * K + k];
            else { for (int e = 1; e < E; e++) if (ch[e] > ch[best]) best = e; }
            sel[(size_t)t * K + k] = best; ew[(size_t)t * K + k] = p[best]; wsum += p[best];
            ch[best] = -INFINITY;
        }
        const float eps = 6.103515625e-5f;
        for (int k = 0; k < K; k++) {
            float w = ew[(size_t)t * K + k];
            if (c->moe_norm) w /= (wsum > eps ? wsum : eps);
            if (c->exp_scale != 1.0f) w *= c->exp_scale;
            if (ews) w *= ews[sel[(size_t)t * K + k]];
            ew[(size_t)t * K + k] = w;
        }
    }
    free(ch);
    memset(out, 0, (size_t)T * d * 4);
    const int tvd = tv_moe_fwd(m, tt, l, T, E, K, sel, ew, x, ea, eu, eh, eo, out);
    /* agrupa os pares (token, k) por especialista: um lote por especialista (so se o lote da placa nao fez) */
    int *ix = xalloc((size_t)T * K, sizeof(int)), *off = xalloc((size_t)E + 1, sizeof(int));
    t_moe_bucket(sel, T * K, E, ix, off);
    const size_t nb = tvd ? 1 : (size_t)T * K;
    float *xb = t_tmp(nb * d, 4), *ab = t_tmp(nb * He, 4), *ub = t_tmp(nb * He, 4);
    float *hb = t_tmp(nb * He, 4), *ob = t_tmp(nb * d, 4);
    for (int e = 0; e < E && !tvd; e++) {
        const int n = off[e + 1] - off[e];
        if (!n) continue;
        const int *ixe = ix + off[e];
        const int base = tt->ex0[l] + 3 * e;
        for (int i = 0; i < n; i++) memcpy(xb + (size_t)i * d, x + (size_t)(ixe[i] / K) * d, d * 4);
        t_glu_fwd(tt, base, base + 1, base + 2, xb, ab, ub, hb, ob, n, He);
        for (int i = 0; i < n; i++) {
            const size_t j = (size_t)ixe[i];
            memcpy(ea + j * He, ab + (size_t)i * He, He * 4); memcpy(eu + j * He, ub + (size_t)i * He, He * 4);
            memcpy(eh + j * He, hb + (size_t)i * He, He * 4); memcpy(eo + j * d, ob + (size_t)i * d, d * 4);
            const float w = ew[j];
            float *ot = out + (j / K) * d;
            for (int q = 0; q < d; q++) ot[q] += w * ob[(size_t)i * d + q];
        }
    }
    free(ix); free(off); free(xb); free(ab); free(ub); free(hb); free(ob);
    if (tt->sg[l] >= 0) {
        const int Hs = A->Hs;
        float *sa = A->sa + (size_t)l * T * Hs, *su = A->su + (size_t)l * T * Hs, *sh = A->sh + (size_t)l * T * Hs;
        float *so = A->so + (size_t)l * T * d, *sgt = A->sgt + (size_t)l * T;
        t_glu_fwd(tt, tt->sg[l], tt->su[l], tt->sd[l], x, sa, su, sh, so, T, Hs);
        for (int t = 0; t < T; t++) {
            sgt[t] = tt->sgv[l] >= 0 ? 1.0f / (1.0f + expf(-dot(tp_vec(&tt->p[tt->sgv[l]]), x + (size_t)t * d, d))) : 1.0f;
            for (int i = 0; i < d; i++) out[(size_t)t * d + i] += sgt[t] * so[(size_t)t * d + i];
        }
    }
    TPX_END(TP_MOE_F);
}

typedef struct { const float *eo, *dy; float *dwa; int d, K; } TMoeDw;
static void t_moe_dw_job(void *ctx, int j0, int j1) {
    const TMoeDw *t = (const TMoeDw *)ctx;
    for (int j = j0; j < j1; j++) t->dwa[j] = dot(t->eo + (size_t)j * t->d, t->dy + (size_t)(j / t->K) * t->d, t->d);
}
static void t_moe_back(Model *m, TTab *tt, TAct *A, int l, const float *xr, const float *x, const float *dy, float *dxr, float *dx) {
    const Config *c = &m->cfg;
    TPX_BEGIN;
    const int T = A->T, d = c->dim, E = A->E, K = A->K, He = c->hidden;
    const float *pr = A->pr + (size_t)l * T * E, *ew = A->ew + (size_t)l * T * K;
    const int *sel = A->sel + (size_t)l * T * K;
    const float *ea = A->ea + (size_t)l * T * K * He, *eu = A->eu + (size_t)l * T * K * He, *eh = A->eh + (size_t)l * T * K * He;
    const float *eo = A->eo + (size_t)l * T * K * d;
    float *dz = xalloc((size_t)T * E, 4), *dp = xalloc(E, 4), *dwa = xalloc((size_t)T * K, 4);
    /* especialistas, agrupados como no forward */
    int *ix = xalloc((size_t)T * K, sizeof(int)), *off = xalloc((size_t)E + 1, sizeof(int));
    t_moe_bucket(sel, T * K, E, ix, off);
    float *xb = NULL, *ab = NULL, *ub = NULL, *hb = NULL, *db = NULL, *dxb = NULL;      /* alocados so se o lote da placa nao fizer */
    { TMoeDw dj = { eo, dy, dwa, d, K }; t_pfor(t_moe_dw_job, &dj, T * K, (size_t)T * K * d); }      /* d peso do escolhido */
    if (tt->ews[l] >= 0) {                             /* escala por especialista: w = w0 * s[e] */
        TPar *pe = &tt->p[tt->ews[l]];
        const float *sv = tp_vec(pe);
        for (int j = 0; j < T * K; j++) {
            const int e = sel[j];
            if (pe->g && sv[e] != 0.0f) pe->g[e] += dwa[j] * ew[j] / sv[e];
            dwa[j] *= sv[e];
        }
    }
    const int tvd = tv_moe_back(m, tt, l, T, E, K, sel, ew, ea, eu, dy, dx);
    if (!tvd) {
        const size_t nb = (size_t)T * K;
        xb = t_tmp(nb * d, 4); ab = t_tmp(nb * He, 4); ub = t_tmp(nb * He, 4); hb = t_tmp(nb * He, 4); db = t_tmp(nb * d, 4); dxb = t_tmp(nb * d, 4);
    }
    for (int e = 0; e < E && !tvd; e++) {
        const int n = off[e + 1] - off[e];
        if (!n) continue;
        const int *ixe = ix + off[e];
        const int base = tt->ex0[l] + 3 * e;
        for (int i = 0; i < n; i++) {
            const size_t j = (size_t)ixe[i];
            memcpy(xb + (size_t)i * d, x + (j / K) * d, d * 4);
            memcpy(ab + (size_t)i * He, ea + j * He, He * 4); memcpy(ub + (size_t)i * He, eu + j * He, He * 4); memcpy(hb + (size_t)i * He, eh + j * He, He * 4);
            const float *dyt = dy + (j / K) * d;
            for (int q = 0; q < d; q++) db[(size_t)i * d + q] = ew[j] * dyt[q];
        }
        memset(dxb, 0, (size_t)n * d * 4);
        t_glu_back(tt, base, base + 1, base + 2, xb, ab, ub, hb, db, dxb, n, He);
        for (int i = 0; i < n; i++) { float *dt = dx + (size_t)(ixe[i] / K) * d; for (int q = 0; q < d; q++) dt[q] += dxb[(size_t)i * d + q]; }
    }
    free(ix); free(off); free(xb); free(ab); free(ub); free(hb); free(db); free(dxb);
    for (int t = 0; t < T; t++) {
        const float *p = pr + (size_t)t * E;
        const float *dw = dwa + (size_t)t * K;
        double S = 0;
        for (int k = 0; k < K; k++) S += p[sel[(size_t)t * K + k]];
        /* pesos -> probabilidades dos escolhidos (renormalizacao e escala), depois softmax -> logits do roteador */
        memset(dp, 0, (size_t)E * 4);
        const float es = c->exp_scale, eps = 6.103515625e-5f;
        if (c->moe_norm) {
            const double Sx = S > eps ? S : eps;
            double sdw = 0;
            for (int k = 0; k < K; k++) sdw += dw[k] * p[sel[(size_t)t * K + k]];
            for (int k = 0; k < K; k++) {
                const int e = sel[(size_t)t * K + k];
                dp[e] += (float)(es * (dw[k] / Sx - (S > eps ? sdw / (Sx * Sx) : 0.0)));
            }
        } else for (int k = 0; k < K; k++) dp[sel[(size_t)t * K + k]] += es * dw[k];
        double s = 0;
        for (int e = 0; e < E; e++) s += (double)p[e] * dp[e];
        for (int e = 0; e < E; e++) dz[(size_t)t * E + e] = p[e] * (dp[e] - (float)s);
    }
    tp_grad(&tt->p[tt->rt[l]], dz, xr, T);
    tp_mvT(&tt->p[tt->rt[l]], dxr, dz, T);
    if (tt->sg[l] >= 0) {
        const int Hs = A->Hs;
        const float *sa = A->sa + (size_t)l * T * Hs, *su = A->su + (size_t)l * T * Hs, *sh = A->sh + (size_t)l * T * Hs;
        const float *so = A->so + (size_t)l * T * d, *sgt = A->sgt + (size_t)l * T;
        float *dso = xalloc((size_t)T * d, 4);
        TPar *gv = tt->sgv[l] >= 0 ? &tt->p[tt->sgv[l]] : NULL;
        for (int t = 0; t < T; t++) {
            const float *dyt = dy + (size_t)t * d;
            for (int i = 0; i < d; i++) dso[(size_t)t * d + i] = sgt[t] * dyt[i];
            if (gv) {                                         /* portao sigmoide escalar */
                const float dl = dot(so + (size_t)t * d, dyt, d) * sgt[t] * (1.0f - sgt[t]);
                const float *gw = tp_vec(gv), *xt = x + (size_t)t * d;
                for (int i = 0; i < d; i++) dx[(size_t)t * d + i] += dl * gw[i];
                if (gv->g) for (int i = 0; i < d; i++) gv->g[i] += dl * xt[i];
            }
        }
        t_glu_back(tt, tt->sg[l], tt->su[l], tt->sd[l], x, sa, su, sh, dso, dx, T, Hs);
        free(dso);
    }
    free(dz); free(dp); free(dwa);
    TPX_END(TP_MOE_B);
}

/* ---- Gated DeltaNet (camada linear do qwen35): mesma conta do motor (dn_proj, dn_conv, dn_recur, dn_gate) ----
   proj: qkv, z, alpha, beta;  conv: causal por canal (janela K, zeros antes do inicio) + SiLU;  q e k: norma L2 por
   grupo (q tambem / sqrt(dk));  por cabeca v: S = exp(g) S, delta = beta (v - S^T k), S += k delta^T, o = S^T q, com
   g = ssm_a * softplus(alpha + dt_bias) e beta = sigmoide;  saida: norma RMS por cabeca vezes SiLU(z), depois ssm_out. */
static int t_dn_group(const Config *c, int h) {
    if (dn_tile < 0) dn_tile = getenv("KATANA_DN_TILE") ? atoi(getenv("KATANA_DN_TILE")) : 1;
    return dn_tile ? h % c->ssm_groups : h / (c->ssm_rank / c->ssm_groups);
}
static float t_softplus(float a) { return a > 20.0f ? a : log1pf(expf(a)); }

/* Estados do DeltaNet guardados so a cada DN_CK tokens (pontos de controle); o passo para tras refaz os estados de um
   bloco por vez a partir do ponto de controle. Memoria por camada: (T / DN_CK + 1) estados em vez de T + 1.
   KATANA_TRAIN_DNCK muda o bloco (1 = guarda todos). */
static int t_dn_ck(void) { static int v; if (!v) { v = getenv("KATANA_TRAIN_DNCK") ? atoi(getenv("KATANA_TRAIN_DNCK")) : 64; if (v < 1) v = 1; } return v; }

/* contexto das tarefas em threads do DeltaNet (cada tarefa usa so os campos de que precisa) */
typedef struct {
    const Config *c;
    int T, C, K, dk, ng, nv, in, dv, kd, CK;
    size_t NS;
    const float *cw, *sa, *dtb, *Sck;
    float *raw, *cy, *cs, *qk, *iqk, *z, *al, *be, *dec, *bet, *S, *o, *og, *on;
    float *dog, *don, *dz, *dor, *dqk, *dcs, *ddec, *dbet, *dS, *dcy, *draw;
    TPar *pcv;
} TDn;

/* um passo da recorrencia de uma cabeca h: S0 -> S1 (podem ser o mesmo buffer: o estado anda no lugar), saida ot (dv valores) opcional */
static void t_dn_hstep(const Config *c, int h, const float *qkt, const float *cst, float dd, float bb, const float *S0, float *S1, float *ot, float *vk) {
    const int dk = c->ssm_state, ng = c->ssm_groups, nv = c->ssm_rank, dv = c->ssm_inner / nv, kd = ng * dk;
    float kvv[512];
    const int kg = t_dn_group(c, h);
    const float *q = qkt + (size_t)kg * dk, *k = qkt + kd + (size_t)kg * dk, *v = cst + 2 * kd + (size_t)h * dv;
    for (int j = 0; j < dv; j++) kvv[j] = 0;
    for (int i = 0; i < dk; i++) tk_dn_decay(S1 + (size_t)i * dv, S0 + (size_t)i * dv, dd, k[i], kvv, dv);
    for (int j = 0; j < dv; j++) { const float e = v[j] - kvv[j]; if (vk) vk[j] = e; kvv[j] = e * bb; }      /* vk: v - S^T k, antes do beta */
    if (ot) for (int j = 0; j < dv; j++) ot[j] = 0;
    for (int i = 0; i < dk; i++) tk_dn_update(S1 + (size_t)i * dv, k[i], kvv, q[i], ot, dv);
}

static void t_dn_conv_job(void *ctx, int c0, int c1) {              /* convolucao causal por canal e SiLU */
    const TDn *J = (const TDn *)ctx;
    for (int t = 0; t < J->T; t++) for (int ch = c0; ch < c1; ch++) {
        float y = 0;
        for (int j = 0; j < J->K; j++) { const int ts = t - (J->K - 1) + j; if (ts >= 0) y += J->cw[(size_t)ch * J->K + j] * J->raw[(size_t)ts * J->C + ch]; }
        J->cy[(size_t)t * J->C + ch] = y; J->cs[(size_t)t * J->C + ch] = t_silu(y);
    }
}
static void t_dn_l2_job(void *ctx, int t0, int t1) {                /* normas L2 de q e k por grupo */
    const TDn *J = (const TDn *)ctx;
    const int ng = J->ng, dk = J->dk, kd = J->kd;
    for (int t = t0; t < t1; t++) for (int g = 0; g < 2 * ng; g++) {
        const float *p = J->cs + (size_t)t * J->C + (size_t)g * dk;
        const float inv = 1.0f / sqrtf(dot(p, p, dk) + J->c->eps) * (g < ng ? 1.0f / sqrtf((float)dk) : 1.0f);
        J->iqk[(size_t)t * 2 * ng + g] = inv;
        for (int i = 0; i < dk; i++) J->qk[(size_t)t * 2 * kd + (size_t)g * dk + i] = p[i] * inv;
    }
}
static void t_dn_decbet_job(void *ctx, int t0, int t1) {
    const TDn *J = (const TDn *)ctx;
    const int nv = J->nv;
    for (int t = t0; t < t1; t++) for (int h = 0; h < nv; h++) {
        const float a = J->al[(size_t)t * nv + h] + J->dtb[h];
        J->dec[(size_t)t * nv + h] = expf(J->sa[h] * t_softplus(a));
        J->bet[(size_t)t * nv + h] = 1.0f / (1.0f + expf(t_nclamp(J->be[(size_t)t * nv + h])));
    }
}
static void t_dn_rec_job(void *ctx, int h0, int h1) {               /* recorrencia: uma cabeca por vez, todos os tokens */
    const TDn *J = (const TDn *)ctx;
    const size_t dkdv = (size_t)J->dk * J->dv;
    float *cur = xalloc(dkdv, 4);                                    /* o estado anda no lugar: metade da memoria tocada por passo */
    for (int h = h0; h < h1; h++) {
        memset(cur, 0, dkdv * 4);                                    /* estado zero no inicio da sequencia */
        for (int t = 0; t < J->T; t++) {
            if (t % J->CK == 0) memcpy(J->S + (size_t)(t / J->CK) * J->NS + (size_t)h * dkdv, cur, dkdv * 4);   /* ponto de controle */
            t_dn_hstep(J->c, h, J->qk + (size_t)t * 2 * J->kd, J->cs + (size_t)t * J->C, J->dec[(size_t)t * J->nv + h], J->bet[(size_t)t * J->nv + h],
                       cur, cur, J->o + (size_t)t * J->in + (size_t)h * J->dv, NULL);
        }
    }
    free(cur);
}
static void t_dn_gate_job(void *ctx, int i0, int i1) {
    const TDn *J = (const TDn *)ctx;
    for (int i = i0; i < i1; i++) J->og[i] = J->on[i] * (J->c->dn_gate_sig ? 1.0f / (1.0f + expf(t_nclamp(J->z[i]))) : t_silu(J->z[i]));
}

static void t_dn_fwd(Model *m, TTab *tt, TAct *A, int l, const float *x, float *out) {
    TPX_BEGIN;
    const Config *c = &m->cfg;
    const int T = A->T, C = (int)dn_channels(c), K = c->ssm_conv, dk = c->ssm_state, ng = c->ssm_groups, nv = c->ssm_rank;
    const int in = c->ssm_inner, dv = in / nv, kd = ng * dk;
    const size_t NS = (size_t)dk * in;
    float *raw = A->draw + (size_t)l * T * C, *cy = A->dcy + (size_t)l * T * C, *cs = A->dcs + (size_t)l * T * C;
    float *qk = A->dqk + (size_t)l * T * 2 * kd, *iqk = A->diqk + (size_t)l * T * 2 * ng, *z = A->dzz + (size_t)l * T * in;
    float *al = A->dal + (size_t)l * T * nv, *be = A->dbe + (size_t)l * T * nv, *dec = A->ddec + (size_t)l * T * nv, *bet = A->dbet + (size_t)l * T * nv;
    const int CK = t_dn_ck(), NC = A->Tmax / CK + 1;
    float *S = A->dS + (size_t)l * NC * NS, *o = A->dor + (size_t)l * T * in, *io = A->dio + (size_t)l * T * nv;
    float *on = A->don + (size_t)l * T * in, *og = A->dog + (size_t)l * T * in;
    tp_mv(&tt->p[tt->dqkv[l]], raw, x, T);
    tp_mv(&tt->p[tt->dz[l]], z, x, T);
    tp_mv(&tt->p[tt->dal[l]], al, x, T);
    tp_mv(&tt->p[tt->dbe[l]], be, x, T);
    const float *cw = tp_vec(&tt->p[tt->dcv[l]]), *sa = tp_vec(&tt->p[tt->dsa[l]]), *dtb = tp_vec(&tt->p[tt->ddt[l]]);
    TDn J = { .c = c, .T = T, .C = C, .K = K, .dk = dk, .ng = ng, .nv = nv, .in = in, .dv = dv, .kd = kd, .CK = CK, .NS = NS,
              .cw = cw, .sa = sa, .dtb = dtb, .raw = raw, .cy = cy, .cs = cs, .qk = qk, .iqk = iqk, .z = z, .al = al, .be = be,
              .dec = dec, .bet = bet, .S = S, .o = o, .og = og, .on = on };
    t_pfor(t_dn_conv_job, &J, C, (size_t)T * C * (K + 8));
    t_pfor(t_dn_l2_job, &J, T, (size_t)T * 2 * ng * dk * 4);
    t_pfor(t_dn_decbet_job, &J, T, (size_t)T * nv * 40);
    const double pr0 = now_sec();
    t_pfor(t_dn_rec_job, &J, nv, (size_t)T * nv * dk * dv * 4);
    tprof[TP_DN_RF] += now_sec() - pr0;
    t_rms(&tt->p[tt->dsn[l]], o, on, io, T * nv, dv, c->eps);
    t_pfor(t_dn_gate_job, &J, T * in, (size_t)T * in * 20);
    tp_mv(&tt->p[tt->dout[l]], out, og, T);
    TPX_END(TP_DN_F);
}

static void t_dn_dg_job(void *ctx, int i0, int i1) {                /* gradiente da saida com portao */
    const TDn *J = (const TDn *)ctx;
    for (int i = i0; i < i1; i++) {
        const float g = J->z[i], sg = 1.0f / (1.0f + expf(t_nclamp(g)));
        if (J->c->dn_gate_sig) { J->don[i] = J->dog[i] * sg; J->dz[i] = J->dog[i] * J->on[i] * sg * (1.0f - sg); continue; }      /* qwen4exp */
        J->don[i] = J->dog[i] * g * sg;
        J->dz[i] = J->dog[i] * J->on[i] * sg * (1.0f + g * (1.0f - sg));
    }
}
/* recorrencia de tras para frente, um grupo q/k por tarefa (as cabecas de um grupo dividem dq e dk; em cada posicao a soma
   entra na ordem das cabecas); dS e o gradiente do estado depois do passo. Os estados vem dos pontos de controle em dois
   niveis, para a memoria tocada caber no cache da thread: de cada ponto de controle guardado (um a cada CK tokens) o bloco e
   refeito no lugar, guardando um estado a cada SB tokens; depois cada pedaco de SB tokens e refeito com todos os estados e
   volta. Uma cabeca inteira do bloco por vez. */
static void t_dn_rb_job(void *ctx, int g0, int g1) {
    const TDn *J = (const TDn *)ctx;
    const Config *c = J->c;
    const int T = J->T, dk = J->dk, dv = J->dv, nv = J->nv, in = J->in, kd = J->kd, C = J->C, CK = J->CK;
    const int SB = CK < 8 ? CK : 8, nsub = (CK + SB - 1) / SB;
    const size_t dkdv = (size_t)dk * dv;
    int *hs = xalloc((size_t)nv, sizeof(int));
    float *cur = xalloc(dkdv, 4), *sub = xalloc((size_t)nsub * dkdv, 4), *Sl = xalloc((size_t)(SB + 1) * dkdv, 4), *vkb = xalloc((size_t)SB * dv, 4);
    float dlt[512], ddl[512], dkv[512];
    for (int kg = g0; kg < g1; kg++) {
        int nh = 0;
        for (int h = 0; h < nv; h++) if (t_dn_group(c, h) == kg) hs[nh++] = h;
        for (int t0 = (T - 1) / CK * CK; t0 >= 0 && nh; t0 -= CK) {
            const int t1 = t0 + CK < T ? t0 + CK : T, ns = (t1 - t0 + SB - 1) / SB;
            for (int hi = 0; hi < nh; hi++) {
                const int h = hs[hi];
                float *dSh = J->dS + (size_t)h * dkdv;
                /* nivel 1: um estado a cada SB tokens do bloco */
                memcpy(cur, J->Sck + (size_t)(t0 / CK) * J->NS + (size_t)h * dkdv, dkdv * 4);
                for (int u = t0; u < t0 + (ns - 1) * SB + 1; u++) {
                    if ((u - t0) % SB == 0) memcpy(sub + (size_t)((u - t0) / SB) * dkdv, cur, dkdv * 4);
                    if (u < t0 + (ns - 1) * SB)
                        t_dn_hstep(c, h, J->qk + (size_t)u * 2 * kd, J->cs + (size_t)u * C, J->dec[(size_t)u * nv + h], J->bet[(size_t)u * nv + h], cur, cur, NULL, NULL);
                }
                for (int sb = ns - 1; sb >= 0; sb--) {
                    const int a = t0 + sb * SB, b = a + SB < t1 ? a + SB : t1;
                    /* nivel 2: todos os estados do pedaco, e v - S^T k de cada passo */
                    memcpy(Sl, sub + (size_t)sb * dkdv, dkdv * 4);
                    for (int u = a; u < b; u++)
                        t_dn_hstep(c, h, J->qk + (size_t)u * 2 * kd, J->cs + (size_t)u * C, J->dec[(size_t)u * nv + h], J->bet[(size_t)u * nv + h],
                                   Sl + (size_t)(u - a) * dkdv, Sl + (size_t)(u - a + 1) * dkdv, NULL, vkb + (size_t)(u - a) * dv);
                    for (int t = b - 1; t >= a; t--) {
                        const float *q = J->qk + (size_t)t * 2 * kd + (size_t)kg * dk, *k = J->qk + (size_t)t * 2 * kd + kd + (size_t)kg * dk;
                        const float *S0 = Sl + (size_t)(t - a) * dkdv, *Sn = Sl + (size_t)(t - a + 1) * dkdv, *vk = vkb + (size_t)(t - a) * dv;
                        const float *doh = J->dor + (size_t)t * in + (size_t)h * dv;
                        float *dq = J->dqk + (size_t)t * 2 * kd + (size_t)kg * dk, *dk_ = J->dqk + (size_t)t * 2 * kd + kd + (size_t)kg * dk;
                        float *dvv = J->dcs + (size_t)t * C + 2 * kd + (size_t)h * dv;
                        const float dd = J->dec[(size_t)t * nv + h], bb = J->bet[(size_t)t * nv + h];
                        /* o passo: Sp = dd S0, delta = bb (v - Sp^T k), Sn = Sp + k delta^T, o = Sn^T q */
                        for (int j = 0; j < dv; j++) { dlt[j] = bb * vk[j]; ddl[j] = 0; }
                        /* o = Sn^T q e Sn = Sp + k delta^T: as duas contas de cada linha do estado numa passada */
                        for (int i = 0; i < dk; i++) {
                            float sq, sk;
                            tk_dn_back1(dSh + (size_t)i * dv, Sn + (size_t)i * dv, doh, dlt, q[i], k[i], ddl, &sq, &sk, dv);
                            dq[i] += sq; dk_[i] += sk;
                        }
                        /* delta = bb (v - kvv) */
                        double db = 0;
                        for (int j = 0; j < dv; j++) { dvv[j] += bb * ddl[j]; dkv[j] = -bb * ddl[j]; db += (double)ddl[j] * vk[j]; }
                        J->dbet[(size_t)t * nv + h] += (float)db;
                        /* kvv = Sp^T k: dSp = dSn + k dkv^T; depois Sp = dd S0 (Sp . dkv = dd (S0 . dkv): Sp nao e montado) */
                        double sd = 0;
                        for (int i = 0; i < dk; i++) {
                            float sk, s0;
                            tk_dn_back2(dSh + (size_t)i * dv, S0 + (size_t)i * dv, S0 + (size_t)i * dv, dkv, k[i], dd, &sk, &s0, dv);
                            dk_[i] += dd * sk; sd += s0;
                        }
                        J->ddec[(size_t)t * nv + h] += (float)sd;
                    }
                }
            }
        }
    }
    free(hs); free(cur); free(sub); free(Sl); free(vkb);
}
static void t_dn_l2b_job(void *ctx, int t0, int t1) {               /* volta das normas L2 de q e k: y = x * inv, inv = s / sqrt(x.x + eps) */
    const TDn *J = (const TDn *)ctx;
    const int ng = J->ng, dk = J->dk, kd = J->kd;
    for (int t = t0; t < t1; t++) for (int g = 0; g < 2 * ng; g++) {
        const float *xg = J->cs + (size_t)t * J->C + (size_t)g * dk, *dyg = J->dqk + (size_t)t * 2 * kd + (size_t)g * dk;
        const float inv = J->iqk[(size_t)t * 2 * ng + g], s = g < ng ? 1.0f / sqrtf((float)dk) : 1.0f, r = inv / s;
        const float xd = dot(xg, dyg, dk);
        float *dxg = J->dcs + (size_t)t * J->C + (size_t)g * dk;
        for (int i = 0; i < dk; i++) dxg[i] += inv * dyg[i] - s * r * r * r * xg[i] * xd;
    }
}
static void t_dn_silub_job(void *ctx, int i0, int i1) {
    const TDn *J = (const TDn *)ctx;
    for (int i = i0; i < i1; i++) { const float g = J->cy[i], sg = 1.0f / (1.0f + expf(t_nclamp(g))); J->dcy[i] = J->dcs[i] * sg * (1.0f + g * (1.0f - sg)); }
}
static void t_dn_convb_job(void *ctx, int c0, int c1) {             /* volta da convolucao: um canal inteiro por vez, tokens em ordem */
    const TDn *J = (const TDn *)ctx;
    for (int t = 0; t < J->T; t++) for (int ch = c0; ch < c1; ch++) {
        const float gy = J->dcy[(size_t)t * J->C + ch];
        if (gy == 0.0f) continue;
        for (int j = 0; j < J->K; j++) {
            const int ts = t - (J->K - 1) + j;
            if (ts < 0) continue;
            J->draw[(size_t)ts * J->C + ch] += J->cw[(size_t)ch * J->K + j] * gy;
            if (J->pcv->g) J->pcv->g[(size_t)ch * J->K + j] += gy * J->raw[(size_t)ts * J->C + ch];
        }
    }
}

static void t_dn_back(Model *m, TTab *tt, TAct *A, int l, const float *x, const float *dy, float *dx, int need_in) {
    TPX_BEGIN;
    const Config *c = &m->cfg;
    const int T = A->T, C = (int)dn_channels(c), K = c->ssm_conv, dk = c->ssm_state, ng = c->ssm_groups, nv = c->ssm_rank;
    const int in = c->ssm_inner, dv = in / nv, kd = ng * dk;
    const size_t NS = (size_t)dk * in;
    const float *raw = A->draw + (size_t)l * T * C, *cy = A->dcy + (size_t)l * T * C, *cs = A->dcs + (size_t)l * T * C;
    const float *qk = A->dqk + (size_t)l * T * 2 * kd, *iqk = A->diqk + (size_t)l * T * 2 * ng, *z = A->dzz + (size_t)l * T * in;
    const float *al = A->dal + (size_t)l * T * nv, *dec = A->ddec + (size_t)l * T * nv, *bet = A->dbet + (size_t)l * T * nv;
    const int CK = t_dn_ck(), NC = A->Tmax / CK + 1;
    const float *Sck = A->dS + (size_t)l * NC * NS, *o = A->dor + (size_t)l * T * in, *io = A->dio + (size_t)l * T * nv;
    const float *on = A->don + (size_t)l * T * in, *og = A->dog + (size_t)l * T * in;
    TPar *pcv = &tt->p[tt->dcv[l]], *psa = &tt->p[tt->dsa[l]], *pdt = &tt->p[tt->ddt[l]];
    const float *cw = tp_vec(pcv), *sa = tp_vec(psa), *dtb = tp_vec(pdt);
    /* saida e portao */
    float *dog = xalloc((size_t)T * in, 4), *don = xalloc((size_t)T * in, 4), *dz = xalloc((size_t)T * in, 4), *dor = xalloc((size_t)T * in, 4);
    tp_grad(&tt->p[tt->dout[l]], dy, og, T);
    tp_mvT(&tt->p[tt->dout[l]], dog, dy, T);
    float *dqk = xalloc((size_t)T * 2 * kd, 4), *dcs = xalloc((size_t)T * C, 4), *ddec = xalloc((size_t)T * nv, 4), *dbet = xalloc((size_t)T * nv, 4);
    float *dS = xalloc(NS, 4);
    float *dcy = xalloc((size_t)T * C, 4), *draw = xalloc((size_t)T * C, 4);
    TDn J = { .c = c, .T = T, .C = C, .K = K, .dk = dk, .ng = ng, .nv = nv, .in = in, .dv = dv, .kd = kd, .CK = CK, .NS = NS,
              .cw = cw, .sa = sa, .dtb = dtb, .Sck = Sck, .raw = (float *)raw, .cy = (float *)cy, .cs = (float *)cs, .qk = (float *)qk, .iqk = (float *)iqk,
              .z = (float *)z, .al = (float *)al, .dec = (float *)dec, .bet = (float *)bet, .o = (float *)o, .on = (float *)on,
              .dog = dog, .don = don, .dz = dz, .dor = dor, .dqk = dqk, .dcs = dcs, .ddec = ddec, .dbet = dbet, .dS = dS, .dcy = dcy, .draw = draw, .pcv = pcv };
    t_pfor(t_dn_dg_job, &J, T * in, (size_t)T * in * 20);
    t_rms_back(&tt->p[tt->dsn[l]], o, io, don, dor, T * nv, dv);
    const double pr0 = now_sec();
    t_pfor(t_dn_rb_job, &J, ng, (size_t)T * nv * dk * dv * 12);
    tprof[TP_DN_RB] += now_sec() - pr0;
    /* decaimento e beta -> alpha, dt_bias, ssm_a, beta */
    float *dal = xalloc((size_t)T * nv, 4), *dbe = xalloc((size_t)T * nv, 4);
    for (int t = 0; t < T; t++) for (int h = 0; h < nv; h++) {
        const size_t j = (size_t)t * nv + h;
        const float a = al[j] + dtb[h], sp = t_softplus(a), dd = dec[j];
        const float g = ddec[j] * dd;                    /* d(sa * sp) */
        if (psa->g) psa->g[h] += g * sp;
        const float da = g * sa[h] * (a > 20.0f ? 1.0f : 1.0f / (1.0f + expf(t_nclamp(a))));
        dal[j] = da;
        if (pdt->g) pdt->g[h] += da;
        dbe[j] = dbet[j] * bet[j] * (1.0f - bet[j]);
    }
    t_pfor(t_dn_l2b_job, &J, T, (size_t)T * 2 * ng * dk * 6);
    t_pfor(t_dn_silub_job, &J, T * C, (size_t)T * C * 20);
    t_pfor(t_dn_convb_job, &J, C, (size_t)T * C * (K * 2 + 2));
    /* projecoes */
    tp_grad(&tt->p[tt->dqkv[l]], draw, x, T); if (need_in) tp_mvT(&tt->p[tt->dqkv[l]], dx, draw, T);
    tp_grad(&tt->p[tt->dz[l]], dz, x, T);     if (need_in) tp_mvT(&tt->p[tt->dz[l]], dx, dz, T);
    tp_grad(&tt->p[tt->dal[l]], dal, x, T);   if (need_in) tp_mvT(&tt->p[tt->dal[l]], dx, dal, T);
    tp_grad(&tt->p[tt->dbe[l]], dbe, x, T);   if (need_in) tp_mvT(&tt->p[tt->dbe[l]], dx, dbe, T);
    free(dog); free(don); free(dz); free(dor); free(dqk); free(dcs); free(ddec); free(dbet); free(dS);
    free(dal); free(dbe); free(dcy); free(draw);
    TPX_END(TP_DN_B);
}

/* ---- atencao causal (janela win; win >= T = completa), em threads ----
   As cabecas que dividem uma cabeca kv andam juntas, ate 8 por vez (kernels tk_dots, tk_wsum e tk_wspread): cada linha de
   k e de v e lida uma vez para todas. ida: cada (posicao, cabeca kv) e independente. volta: as posicoes se dividem em
   TA_NCH pedacos fixos de trabalho parecido, cada um com os seus acumuladores de dk e dv, somados no fim em ordem (o
   resultado nao depende de quantas threads ha). O acumulador do pedaco [ta, tb) so tem as posicoes que ele alcanca,
   [ta - win + 1, tb), a partir de co[c]; o rascunho todo vem de tk_big e volta no fim da chamada. */
#define TA_NCH 16
typedef struct { const float *q, *k, *v, *dao; float *ao, *dq, *dk, *dv, *acc; int T, nh, nkv, hd, group, qd, kvd, win, nch, cb[TA_NCH + 1]; size_t co[TA_NCH + 1]; float scale; } TAttJob;
static void t_att_f_job(void *ctx, int i0, int i1) {
    const TAttJob *j = (const TAttJob *)ctx;
    const int hd = j->hd, T = j->T;
    float *P = xalloc((size_t)8 * T, 4);
    for (int i = i0; i < i1; i++) {
        const int t = i / j->nkv, g = i % j->nkv;
        const int t0 = t - j->win + 1 > 0 ? t - j->win + 1 : 0, n = t - t0 + 1;
        const float *kb = j->k + (size_t)t0 * j->kvd + (size_t)g * hd, *vb = j->v + (size_t)t0 * j->kvd + (size_t)g * hd;
        for (int h0 = 0; h0 < j->group; h0 += 8) {
            const int G = j->group - h0 < 8 ? j->group - h0 : 8, hh = g * j->group + h0;
            tk_dots(j->q + (size_t)t * j->qd + (size_t)hh * hd, hd, G, kb, j->kvd, n, hd, j->scale, P, T);
            for (int a = 0; a < G; a++) softmax(P + (size_t)a * T, n);
            float *o = j->ao + (size_t)t * j->qd + (size_t)hh * hd;
            memset(o, 0, (size_t)G * hd * 4);
            tk_wsum(P, T, G, vb, j->kvd, n, hd, o, hd);
        }
    }
    free(P);
}
static void t_att_fwd(const float *q, const float *k, const float *v, float *ao, int T, int nh, int nkv, int hd, int win, float scale) {
    TAttJob j = { .q = q, .k = k, .v = v, .ao = ao, .T = T, .nh = nh, .nkv = nkv, .hd = hd, .group = nh / nkv, .qd = nh * hd, .kvd = nkv * hd, .win = win, .scale = scale };
    const double pa0 = now_sec();
    t_pfor(t_att_f_job, &j, T * nkv, (size_t)T * nh * (T < win ? T : win) * hd);
    tprof[TP_ATT_F] += now_sec() - pa0;
}
static void t_att_b_job(void *ctx, int c0, int c1) {
    const TAttJob *j = (const TAttJob *)ctx;
    const int hd = j->hd, T = j->T, kvd = j->kvd;
    float *P = xalloc((size_t)16 * T, 4), *dP = P + (size_t)8 * T;
    for (int c = c0; c < c1; c++) {
        const int ta = j->cb[c], tb = j->cb[c + 1];
        if (tb <= ta) continue;
        const int lo = ta - j->win + 1 > 0 ? ta - j->win + 1 : 0;
        float *ack = j->acc + j->co[c], *acv = ack + (size_t)(tb - lo) * kvd;         /* linha 0 = posicao lo */
        memset(ack, 0, (size_t)(tb - lo) * kvd * 2 * 4);
        for (int t = ta; t < tb; t++) for (int g = 0; g < j->nkv; g++) {
            const int t0 = t - j->win + 1 > 0 ? t - j->win + 1 : 0, n = t - t0 + 1;
            const float *kb = j->k + (size_t)t0 * kvd + (size_t)g * hd, *vb = j->v + (size_t)t0 * kvd + (size_t)g * hd;
            for (int h0 = 0; h0 < j->group; h0 += 8) {
                const int G = j->group - h0 < 8 ? j->group - h0 : 8, hh = g * j->group + h0;
                const float *qh = j->q + (size_t)t * j->qd + (size_t)hh * hd, *dout = j->dao + (size_t)t * j->qd + (size_t)hh * hd;
                tk_dots(qh, hd, G, kb, kvd, n, hd, j->scale, P, T);                 /* refaz as linhas */
                tk_dots(dout, hd, G, vb, kvd, n, hd, 1.0f, dP, T);
                for (int a = 0; a < G; a++) {
                    float *Pa = P + (size_t)a * T, *dPa = dP + (size_t)a * T;
                    softmax(Pa, n);
                    double sum = 0;
                    for (int s = 0; s < n; s++) sum += (double)Pa[s] * dPa[s];
                    for (int s = 0; s < n; s++) dPa[s] = Pa[s] * (dPa[s] - (float)sum) * j->scale;      /* gradiente nos logits da atencao */
                }
                tk_wspread(P, T, G, dout, hd, n, hd, acv + (size_t)(t0 - lo) * kvd + (size_t)g * hd, kvd);
                tk_wsum(dP, T, G, kb, kvd, n, hd, j->dq + (size_t)t * j->qd + (size_t)hh * hd, hd);
                tk_wspread(dP, T, G, qh, hd, n, hd, ack + (size_t)(t0 - lo) * kvd + (size_t)g * hd, kvd);
            }
        }
    }
    free(P);
}
static void t_att_sum_job(void *ctx, int s0, int s1) {
    const TAttJob *j = (const TAttJob *)ctx;
    const int kvd = j->kvd;
    for (int c = 0; c < j->nch; c++) {
        const int ta = j->cb[c], tb = j->cb[c + 1];
        if (tb <= ta) continue;
        const int lo = ta - j->win + 1 > 0 ? ta - j->win + 1 : 0;
        const float *ack = j->acc + j->co[c], *acv = ack + (size_t)(tb - lo) * kvd;
        const int a = s0 > lo ? s0 : lo, b = s1 < tb ? s1 : tb;
        const size_t sh = (size_t)lo * kvd;
        for (size_t i = (size_t)a * kvd; i < (size_t)b * kvd && a < b; i++) { j->dk[i] += ack[i - sh]; j->dv[i] += acv[i - sh]; }
    }
}
/* dq, dk, dv chegam zerados (ou com o que ja houver: a volta soma) */
static void t_att_back(const float *q, const float *k, const float *v, const float *dao, float *dq, float *dk, float *dv, int T, int nh, int nkv, int hd, int win, float scale) {
    TAttJob j = { .q = q, .k = k, .v = v, .dao = dao, .dq = dq, .dk = dk, .dv = dv, .T = T, .nh = nh, .nkv = nkv, .hd = hd, .group = nh / nkv,
                  .qd = nh * hd, .kvd = nkv * hd, .win = win, .scale = scale };
    const double pa0 = now_sec();
    /* pedacos de trabalho parecido: a posicao t custa min(t + 1, win) */
    j.nch = T < TA_NCH ? T : TA_NCH;
    double tot = 0, cum = 0;
    for (int t = 0; t < T; t++) tot += t + 1 < win ? t + 1 : win;
    j.cb[0] = 0;
    for (int t = 0, c = 1; t < T && c < j.nch; t++) {
        cum += t + 1 < win ? t + 1 : win;
        while (c < j.nch && cum >= tot * c / j.nch) j.cb[c++] = t + 1;
    }
    for (int c = 1; c < j.nch; c++) if (j.cb[c] < j.cb[c - 1] || j.cb[c] > T) j.cb[c] = T;
    j.cb[j.nch] = T;
    size_t need = 0;
    for (int c = 0; c < j.nch; c++) {
        const int ta = j.cb[c], tb = j.cb[c + 1], lo = ta - win + 1 > 0 ? ta - win + 1 : 0;
        j.co[c] = need;
        if (tb > ta) need += (size_t)(tb - lo) * 2 * j.kvd;
    }
    j.acc = tk_big(need ? need : 1);
    const size_t work = (size_t)T * nh * (T < win ? T : win) * hd;
    if (work < 40000 || pool.n <= 1) t_att_b_job(&j, 0, j.nch); else pool_for(t_att_b_job, &j, j.nch, 1);
    t_pfor(t_att_sum_job, &j, T, (size_t)T * nh * hd);
    tk_big_done(j.acc);
    tprof[TP_ATT_B] += now_sec() - pa0;
}

/* camada mais baixa com algum parametro treinavel (nome blk.<l>.*); n_layers se nenhuma; 0 se o embedding treina */
static int t_lowest_layer(const Config *c, const TTab *tt) {
    if (tt->p[tt->tok].g) return 0;
    int low = c->n_layers;
    for (int i = 0; i < tt->n; i++) {
        const TPar *p = &tt->p[i];
        if ((!p->g && !p->r) || strncmp(p->name, "blk.", 4)) continue;
        const int l = atoi(p->name + 4);
        if (l < low) low = l;
    }
    return low;
}
/* algum parametro da parte de atencao (ou linear) da camada l treina? */
static int t_attn_trains(const TTab *tt, int l) {
    const int ix[] = { tt->an[l], tt->q[l], tt->k[l], tt->v[l], tt->o[l], tt->qn[l], tt->kn[l], tt->dqkv[l], tt->dz[l], tt->dal[l], tt->dbe[l],
                       tt->dcv[l], tt->dsa[l], tt->ddt[l], tt->dsn[l], tt->dout[l], tt->gpan[l] };
    for (size_t i = 0; i < sizeof ix / sizeof ix[0]; i++) if (ix[i] >= 0 && (tt->p[ix[i]].g || tt->p[ix[i]].r)) return 1;
    return 0;
}

#include "train_q4.c"            /* grafo do qwen4exp */

/* forward da sequencia inteira guardando o necessario para voltar */
/* ---- camada do gemma4: mesma conta do motor (g4_layer) ----
   xn = norma(x); q, k = Wq xn, Wk xn; v = Wv xn ou o proprio k (sem attn_v); norma por cabeca em q e k (com peso) e em v
   (sem peso); RoPE em metades com as frequencias da camada; atencao com escala 1 e janela nas camadas locais;
   x1 = x + norma_pa(Wo o). FFN denso GELU: yd = W_down(gelu(Wg f) * Wu f), f = norma_f(x1). Com MoE: o roteador le
   norma_sem_peso(x1) / sqrt(d) * escala, os especialistas leem norma_pre2(x1); s = norma_p1(yd) + norma_p2(soma).
   Saida: (x1 + norma_pf(s)) * escala da camada. */
static void t_g4_rope(const float *fr, float *v, int nh, int hd, int pos, int inverse) {
    const int half = hd / 2;
    for (int i = 0; i < half; i++) {
        const float ang = pos * fr[i], cs = cosf(ang), sn = inverse ? -sinf(ang) : sinf(ang);
        for (int h = 0; h < nh; h++) { float *p = v + h * hd + i, a = p[0], b = p[half]; p[0] = a * cs - b * sn; p[half] = a * sn + b * cs; }
    }
}

static void t_g4_fwd(Model *m, TTab *tt, TAct *A, int l, float *xnext) {
    const Config *c = &m->cfg;
    const Layer *Ly = &m->layers[l];
    const int T = A->T, d = c->dim, nh = c->n_heads, hd = Ly->hd_l, nkv = Ly->nkv_l, qd = nh * hd, kvd = nkv * hd;
    const size_t lq = (size_t)l * T * A->qdm, lk = (size_t)l * T * A->kvdm, ld = (size_t)l * T * d, l1 = (size_t)l * T;
    const float *fr = Ly->swa ? m->rope_freq_swa : m->rope_freq;
    const int win = Ly->swa ? c->swa_win : T, H = (int)tt->p[tt->gt[l]].rows;
    float *xl = A->x + ld, *xn1 = A->xn1 + ld, *qr = A->qr + lq, *q = A->q + lq, *kr = A->kr + lk, *k = A->k + lk;
    float *vr = A->gvr + lk, *v = A->v + lk, *ao = A->ao + lq, *yo = A->gyo + ld, *xm = A->xm + ld, *xn2 = A->xn2 + ld;
    float *yd = A->gyd + ld, *sb = A->gs + ld;
    float *tmp = xalloc((size_t)T * d, 4);
    t_rms(&tt->p[tt->an[l]], xl, xn1, A->inv1 + l1, T, d, c->eps);
    tp_mv(&tt->p[tt->q[l]], qr, xn1, T);
    tp_mv(&tt->p[tt->k[l]], kr, xn1, T);
    if (tt->v[l] >= 0) tp_mv(&tt->p[tt->v[l]], vr, xn1, T);
    else memcpy(vr, kr, (size_t)T * kvd * 4);
    t_rms(&tt->p[tt->qn[l]], qr, q, A->invq + l1 * nh, T * nh, hd, c->eps);
    t_rms(&tt->p[tt->kn[l]], kr, k, A->invk + l1 * c->n_kv, T * nkv, hd, c->eps);
    t_rms(NULL, vr, v, A->ginvv + l1 * c->n_kv, T * nkv, hd, c->eps);
    for (int t = 0; t < T; t++) { t_g4_rope(fr, q + (size_t)t * qd, nh, hd, t, 0); t_g4_rope(fr, k + (size_t)t * kvd, nkv, hd, t, 0); }
    t_att_fwd(q, k, v, ao, T, nh, nkv, hd, win, 1.0f);
    tp_mv(&tt->p[tt->o[l]], yo, ao, T);
    t_rms(&tt->p[tt->gpan[l]], yo, tmp, A->gipa + l1, T, d, c->eps);
    for (size_t i = 0; i < (size_t)T * d; i++) xm[i] = xl[i] + tmp[i];
    t_rms(&tt->p[tt->fn[l]], xm, xn2, A->inv2 + l1, T, d, c->eps);
    t_glu_fwd(tt, tt->gt[l], tt->up[l], tt->dn[l], xn2, A->a + l1 * A->H, A->u + l1 * A->H, A->h + l1 * A->H, yd, T, H);
    if (tt->rt[l] >= 0) {
        float *xrn = A->gxrn + ld, *xr = A->gxr + ld, *xe = A->gxe + ld, *yb = A->gyb + ld;
        const float rs = 1.0f / sqrtf((float)d), *rsc = tp_vec(&tt->p[tt->grsc[l]]);
        t_rms(&tt->p[tt->gp1[l]], yd, sb, A->gip1 + l1, T, d, c->eps);
        t_rms(NULL, xm, xrn, A->gir + l1, T, d, c->eps);
        for (int t = 0; t < T; t++) for (int i = 0; i < d; i++) xr[(size_t)t * d + i] = xrn[(size_t)t * d + i] * rs * rsc[i];
        t_rms(&tt->p[tt->gpre2[l]], xm, xe, A->gie + l1, T, d, c->eps);
        t_moe_fwd(m, tt, A, l, xr, xe, yb);
        t_rms(&tt->p[tt->gp2[l]], yb, tmp, A->gip2 + l1, T, d, c->eps);
        for (size_t i = 0; i < (size_t)T * d; i++) sb[i] += tmp[i];
    } else memcpy(sb, yd, (size_t)T * d * 4);
    t_rms(&tt->p[tt->gpfn[l]], sb, tmp, A->gipf + l1, T, d, c->eps);
    const float os = Ly->out_scale;
    for (size_t i = 0; i < (size_t)T * d; i++) xnext[i] = (xm[i] + tmp[i]) * os;
    free(tmp);
}

/* volta da camada do gemma4: dx chega com o gradiente na saida e sai com o da entrada */
static void t_g4_back(Model *m, TTab *tt, TAct *A, int l, float *dx, int need_in, int skip_attn) {
    const Config *c = &m->cfg;
    const Layer *Ly = &m->layers[l];
    const int T = A->T, d = c->dim, nh = c->n_heads, hd = Ly->hd_l, nkv = Ly->nkv_l, qd = nh * hd, kvd = nkv * hd;
    const size_t lq = (size_t)l * T * A->qdm, lk = (size_t)l * T * A->kvdm, ld = (size_t)l * T * d, l1 = (size_t)l * T, Td = (size_t)T * d;
    const float *fr = Ly->swa ? m->rope_freq_swa : m->rope_freq;
    const int win = Ly->swa ? c->swa_win : T, H = (int)tt->p[tt->gt[l]].rows;
    const float *xl = A->x + ld, *xn1 = A->xn1 + ld, *qr = A->qr + lq, *q = A->q + lq, *kr = A->kr + lk, *k = A->k + lk;
    const float *vr = A->gvr + lk, *v = A->v + lk, *ao = A->ao + lq, *yo = A->gyo + ld, *xm = A->xm + ld, *xn2 = A->xn2 + ld;
    const float *yd = A->gyd + ld, *sb = A->gs + ld;
    const float os = Ly->out_scale;
    float *dx1 = xalloc(Td, 4), *dt = xalloc(Td, 4), *ds = xalloc(Td, 4), *dyd = xalloc(Td, 4), *dxf = xalloc(Td, 4);
    for (size_t i = 0; i < Td; i++) { dx1[i] = dx[i] * os; dt[i] = dx[i] * os; }
    t_rms_back(&tt->p[tt->gpfn[l]], sb, A->gipf + l1, dt, ds, T, d);
    if (tt->rt[l] >= 0) {
        const float *xrn = A->gxrn + ld, *xr = A->gxr + ld, *xe = A->gxe + ld, *yb = A->gyb + ld;
        float *dyb = xalloc(Td, 4), *dxr = xalloc(Td, 4), *dxe = xalloc(Td, 4), *dxrn = xalloc(Td, 4);
        t_rms_back(&tt->p[tt->gp1[l]], yd, A->gip1 + l1, ds, dyd, T, d);
        t_rms_back(&tt->p[tt->gp2[l]], yb, A->gip2 + l1, ds, dyb, T, d);
        t_moe_back(m, tt, A, l, xr, xe, dyb, dxr, dxe);
        t_rms_back(&tt->p[tt->gpre2[l]], xm, A->gie + l1, dxe, dx1, T, d);
        TPar *ps = &tt->p[tt->grsc[l]];
        const float rs = 1.0f / sqrtf((float)d), *rsc = tp_vec(ps);
        for (int t = 0; t < T; t++) for (int i = 0; i < d; i++) {
            const size_t j = (size_t)t * d + i;
            if (ps->g) ps->g[i] += dxr[j] * xrn[j] * rs;
            dxrn[j] = dxr[j] * rs * rsc[i];
        }
        t_rms_back(NULL, xm, A->gir + l1, dxrn, dx1, T, d);
        free(dyb); free(dxr); free(dxe); free(dxrn);
    } else memcpy(dyd, ds, Td * 4);
    t_glu_back(tt, tt->gt[l], tt->up[l], tt->dn[l], xn2, A->a + l1 * A->H, A->u + l1 * A->H, A->h + l1 * A->H, dyd, dxf, T, H);
    t_rms_back(&tt->p[tt->fn[l]], xm, A->inv2 + l1, dxf, dx1, T, d);
    if (skip_attn) { memcpy(dx, dx1, Td * 4); free(dx1); free(dt); free(ds); free(dyd); free(dxf); return; }
    /* atencao: xm = x + norma_pa(Wo o) */
    float *dyo = xalloc(Td, 4), *dao = xalloc((size_t)T * qd, 4);
    t_rms_back(&tt->p[tt->gpan[l]], yo, A->gipa + l1, dx1, dyo, T, d);
    tp_grad(&tt->p[tt->o[l]], dyo, ao, T);
    tp_mvT(&tt->p[tt->o[l]], dao, dyo, T);
    float *dq = xalloc((size_t)T * qd, 4), *dk = xalloc((size_t)T * kvd, 4), *dv = xalloc((size_t)T * kvd, 4);
    t_att_back(q, k, v, dao, dq, dk, dv, T, nh, nkv, hd, win, 1.0f);
    for (int t = 0; t < T; t++) { t_g4_rope(fr, dq + (size_t)t * qd, nh, hd, t, 1); t_g4_rope(fr, dk + (size_t)t * kvd, nkv, hd, t, 1); }
    float *dqr = xalloc((size_t)T * qd, 4), *dkr = xalloc((size_t)T * kvd, 4), *dvr = xalloc((size_t)T * kvd, 4), *dxn = xalloc(Td, 4);
    t_rms_back(&tt->p[tt->qn[l]], qr, A->invq + l1 * nh, dq, dqr, T * nh, hd);
    t_rms_back(&tt->p[tt->kn[l]], kr, A->invk + l1 * c->n_kv, dk, dkr, T * nkv, hd);
    t_rms_back(NULL, vr, A->ginvv + l1 * c->n_kv, dv, dvr, T * nkv, hd);
    if (tt->v[l] < 0) for (size_t i = 0; i < (size_t)T * kvd; i++) dkr[i] += dvr[i];      /* v era o proprio k */
    tp_grad(&tt->p[tt->q[l]], dqr, xn1, T); if (need_in) tp_mvT(&tt->p[tt->q[l]], dxn, dqr, T);
    tp_grad(&tt->p[tt->k[l]], dkr, xn1, T); if (need_in) tp_mvT(&tt->p[tt->k[l]], dxn, dkr, T);
    if (tt->v[l] >= 0) { tp_grad(&tt->p[tt->v[l]], dvr, xn1, T); if (need_in) tp_mvT(&tt->p[tt->v[l]], dxn, dvr, T); }
    memcpy(dx, dx1, Td * 4);
    if (need_in) t_rms_back(&tt->p[tt->an[l]], xl, A->inv1 + l1, dxn, dx, T, d);
    free(dx1); free(dt); free(ds); free(dyd); free(dxf); free(dyo); free(dao); free(dq); free(dk); free(dv);
    free(dqr); free(dkr); free(dvr); free(dxn);
}

static void t_forward(Model *m, TTab *tt, const int *toks, TAct *A) {
    const Config *c = &m->cfg;
    const int T = A->T, d = c->dim, hd = c->hd, nh = c->n_heads, nkv = c->n_kv, qd = nh * hd, kvd = nkv * hd, H = A->H;
    const float scale = 1.0f / sqrtf((float)hd) * (c->attn_gated ? c->kq_mul : 1.0f);
    float *x = A->x;                                     /* entrada da camada 0 */
    float *tmp = xalloc((size_t)T * (qd > d ? qd : d), 4);
    for (int t = 0; t < T; t++) {
        const TPar *e = &tt->p[tt->tok];
        if (e->w && !tm_off) memcpy(x + (size_t)t * d, e->w + (size_t)toks[t] * d, d * 4);
        else mat_row(x + (size_t)t * d, e->mat, toks[t], d);
        if (c->emb_scale != 0.0f && c->emb_scale != 1.0f) for (int i = 0; i < d; i++) x[(size_t)t * d + i] *= c->emb_scale;
    }
    tm_neft_add(x, T, d);                                /* NEFTune: ruido nos embeddings (so no treino) */
    if (c->q4e) { t_q4_fwd(m, tt, toks, A); free(tmp); return; }
    for (int l = 0; l < c->n_layers; l++) {
        if (c->g4) { t_g4_fwd(m, tt, A, l, l + 1 < c->n_layers ? A->x + (size_t)(l + 1) * T * d : A->xf); continue; }
        const Layer *Ly = &m->layers[l];
        float *xl = A->x + (size_t)l * T * d, *xn1 = A->xn1 + (size_t)l * T * d, *q = A->q + (size_t)l * T * qd;
        float *k = A->k + (size_t)l * T * kvd, *v = A->v + (size_t)l * T * kvd;
        float *qr = A->qr + (size_t)l * T * qd, *kr = A->kr + (size_t)l * T * kvd;
        float *ao = A->ao + (size_t)l * T * qd, *xm = A->xm + (size_t)l * T * d, *xn2 = A->xn2 + (size_t)l * T * d;
        t_rms(&tt->p[tt->an[l]], xl, xn1, A->inv1 + (size_t)l * T, T, d, c->eps);
        if (Ly->lin) {
            t_dn_fwd(m, tt, A, l, xn1, tmp);
            for (size_t i = 0; i < (size_t)T * d; i++) xm[i] = xl[i] + tmp[i];
            goto ffn;
        }
        if (c->attn_gated) {                                /* q e portao intercalados por cabeca */
            float *qg = A->qg + (size_t)l * T * 2 * qd;
            tp_mv(&tt->p[tt->q[l]], qg, xn1, T);
            for (int t = 0; t < T; t++) for (int hh = 0; hh < nh; hh++) memcpy(qr + (size_t)t * qd + hh * hd, qg + (size_t)t * 2 * qd + (size_t)hh * 2 * hd, hd * 4);
        } else { tp_mv(&tt->p[tt->q[l]], qr, xn1, T); t_bias(Ly->bq, qr, T, qd); }
        tp_mv(&tt->p[tt->k[l]], kr, xn1, T); t_bias(Ly->bk, kr, T, kvd);
        tp_mv(&tt->p[tt->v[l]], v, xn1, T); t_bias(Ly->bv, v, T, kvd);
        if (tt->qn[l] >= 0 && c->qk_norm == 2) {            /* norma por cabeca */
            t_rms(&tt->p[tt->qn[l]], qr, q, A->invq + (size_t)l * T * nh, T * nh, hd, c->eps);
            t_rms(&tt->p[tt->kn[l]], kr, k, A->invk + (size_t)l * T * nkv, T * nkv, hd, c->eps);
        } else if (tt->qn[l] >= 0) {                          /* norma no vetor inteiro */
            t_rms(&tt->p[tt->qn[l]], qr, q, A->invq + (size_t)l * T * nh, T, qd, c->eps);
            t_rms(&tt->p[tt->kn[l]], kr, k, A->invk + (size_t)l * T * nkv, T, kvd, c->eps);
        } else { memcpy(q, qr, (size_t)T * qd * 4); memcpy(k, kr, (size_t)T * kvd * 4); }
        for (int t = 0; t < T; t++) { t_rope(m, q + (size_t)t * qd, nh, t, 0); t_rope(m, k + (size_t)t * kvd, nkv, t, 0); }
        t_att_fwd(q, k, v, ao, T, nh, nkv, hd, T, scale);
        if (c->attn_gated) {                                /* saida de cada cabeca vezes sigmoide(portao) */
            const float *qg = A->qg + (size_t)l * T * 2 * qd;
            float *ap = A->apre + (size_t)l * T * qd;
            memcpy(ap, ao, (size_t)T * qd * 4);
            for (int t = 0; t < T; t++) for (int hh = 0; hh < nh; hh++) for (int i = 0; i < hd; i++) {
                const float g = qg[(size_t)t * 2 * qd + (size_t)hh * 2 * hd + hd + i];
                ao[(size_t)t * qd + hh * hd + i] = ap[(size_t)t * qd + hh * hd + i] / (1.0f + expf(t_nclamp(g)));
            }
        }
        tp_mv(&tt->p[tt->o[l]], tmp, ao, T); t_bias(Ly->bo, tmp, T, d);
        for (size_t i = 0; i < (size_t)T * d; i++) xm[i] = xl[i] + tmp[i];
    ffn:
        t_rms(&tt->p[tt->fn[l]], xm, xn2, A->inv2 + (size_t)l * T, T, d, c->eps);
        if (tt->rt[l] >= 0) t_moe_fwd(m, tt, A, l, xn2, xn2, tmp);
        else t_glu_fwd(tt, tt->gt[l], tt->up[l], tt->dn[l], xn2, A->a + (size_t)l * T * H, A->u + (size_t)l * T * H, A->h + (size_t)l * T * H, tmp, T,
                       (int)tt->p[tt->gt[l]].rows);
        float *xnext = l + 1 < c->n_layers ? A->x + (size_t)(l + 1) * T * d : A->xf;
        for (size_t i = 0; i < (size_t)T * d; i++) xnext[i] = xm[i] + tmp[i];
    }
    t_rms(&tt->p[tt->onorm], A->xf, A->xnf, A->invf, T, d, c->eps);
    free(tmp);
}

static const TPar *t_head(const TTab *tt) { return tt->out >= 0 ? &tt->p[tt->out] : &tt->p[tt->tok]; }

/* logits de B linhas xs [B][d]; gemma4: limitados por softcap * tanh(z / softcap), como no motor */
typedef struct { float *lg; int V; float cap; } TCapJob;
static void t_cap_job(void *ctx, int b0, int b1) {
    const TCapJob *j = (const TCapJob *)ctx;
    for (size_t i = (size_t)b0 * j->V; i < (size_t)b1 * j->V; i++) j->lg[i] = j->cap * tanhf(j->lg[i] / j->cap);
}
static void t_logits(const Model *m, const TTab *tt, const float *xs, int B, float *lg) {
    const float cap = m->cfg.softcap;
    tp_mv(t_head(tt), lg, xs, B);
    if (cap > 0.0f) { TCapJob j = { lg, m->cfg.vocab, cap }; t_pfor(t_cap_job, &j, B, (size_t)B * m->cfg.vocab * 20); }
}

/* perda (e gradiente nos logits) de cada linha com alvo; a soma das perdas e feita depois, em ordem */
typedef struct { float *lg, *dl; const int *y; double *ls; int V, N; float cap, gs; } TLossJob;
static void t_loss_job(void *ctx, int i0, int i1) {
    const TLossJob *j = (const TLossJob *)ctx;
    const int V = j->V;
    for (int i = i0; i < i1; i++) {
        float *z = j->lg + (size_t)i * V;
        float mx = z[0]; for (int e = 1; e < V; e++) if (z[e] > mx) mx = z[e];
        double se = 0; for (int e = 0; e < V; e++) se += exp((double)z[e] - mx);
        const int y = j->y[i];
        j->ls[i] = -((double)z[y] - mx - log(se));
        if (j->dl) {
            float *g = j->dl + (size_t)i * V;
            for (int e = 0; e < V; e++) g[e] = (float)(exp((double)z[e] - mx) / se) * j->gs / j->N;
            g[y] -= j->gs / j->N;
            if (j->cap > 0.0f) for (int e = 0; e < V; e++) { const float th = z[e] / j->cap; g[e] *= 1.0f - th * th; }
        }
    }
}

static float t_gscale = 1.0f;      /* peso desta janela no passo (1/lote quando o gradiente acumula varias) */

/* perda media nos alvos marcados (mask[t] = 1: o token t+1 conta) e, se back, o passo para tras inteiro */
static double t_step_(Model *m, TTab *tt, const int *toks, const uint8_t *mask, TAct *A, int back, int *ncount, int N, int last) {
    const Config *c = &m->cfg;
    const int T = A->T, d = c->dim, hd = c->hd, nh = c->n_heads, nkv = c->n_kv, qd = nh * hd, kvd = nkv * hd, H = A->H, V = c->vocab;
    const float scale = 1.0f / sqrtf((float)hd) * (c->attn_gated ? c->kq_mul : 1.0f);
    (void)ncount;
    /* perda moldada (train_methods.c): com a ancora KL as linhas da saida incluem tambem as posicoes de contexto (sem alvo,
       ys = -1) ate a ultima posicao da janela; Nr = linhas que passam pela saida */
    const int shaped = tm_on && tm_shape();
    int Nr = N, *pos = NULL, *ys = NULL;
    float *blg = NULL;
    if (shaped) {
        tm_rows(mask, toks, last, tm_anchor_on(), &pos, &ys, &Nr);
        if (tm_anchor_on()) blg = tm_base_lg(m, tt, toks, A, pos, ys, Nr);       /* logits do modelo base nas linhas de contexto */
    }
    const double pf0 = now_sec();
    t_forward(m, tt, toks, A);
    tprof[TP_FWD] += now_sec() - pf0;
    const double ph0 = now_sec();
    TPar *head = (TPar *)t_head(tt);
    /* so as posicoes com alvo passam pela saida (as outras nao tem perda nem gradiente) */
    if (!shaped) {
        pos = xalloc((size_t)N, sizeof(int)); ys = xalloc((size_t)N, sizeof(int));
        for (int t = 0, i = 0; t <= last; t++) if (mask[t]) { pos[i] = t; ys[i] = toks[t + 1]; i++; }
    }
    float *xs = xalloc((size_t)Nr * d, 4);
    for (int i = 0; i < Nr; i++) memcpy(xs + (size_t)i * d, A->xnf + (size_t)pos[i] * d, (size_t)d * 4);
    float *lg = xalloc((size_t)Nr * V, 4);
    t_logits(m, tt, xs, Nr, lg);
    float *dl = back ? xalloc((size_t)Nr * V, 4) : NULL;
    double loss = 0;
    if (shaped) loss = tm_loss(m, toks, last, pos, ys, Nr, N, lg, blg, dl);   /* devolve a soma da perda comum nos alvos */
    else {
        double *ls = xalloc((size_t)N, sizeof(double));
        TLossJob lj = { lg, dl, ys, ls, V, N, c->softcap, t_gscale };
        t_pfor(t_loss_job, &lj, N, (size_t)N * V * 40);
        for (int i = 0; i < N; i++) loss += ls[i];
        free(ls);
    }
    free(lg); free(ys); free(blg);
    loss /= N;
    tprof[TP_HEAD] += now_sec() - ph0;
    if (!back) { free(pos); free(xs); return loss; }
    const double pb0 = now_sec();

    /* ---- passo para tras ---- */
    float *dxn = xalloc((size_t)T * (qd > d ? qd : d), 4), *dx = xalloc((size_t)T * d, 4);
    {
        float *dxs = xalloc((size_t)Nr * d, 4);
        tp_grad(head, dl, xs, Nr);
        tp_mvT(head, dxs, dl, Nr);
        for (int i = 0; i < Nr; i++) memcpy(dxn + (size_t)pos[i] * d, dxs + (size_t)i * d, (size_t)d * 4);
        free(dxs); free(dl); free(pos); free(xs);
    }
    if (c->q4e) { t_q4_back(m, tt, toks, A, dxn); free(dxn); free(dx); tprof[TP_BACK] += now_sec() - pb0; return loss; }
    t_rms_back(&tt->p[tt->onorm], A->xf, A->invf, dxn, dx, T, d);       /* dx = gradiente na saida da ultima camada */
    float *dxm = xalloc((size_t)T * d, 4), *dao = xalloc((size_t)T * qd, 4);
    float *dq = xalloc((size_t)T * qd, 4), *dk = xalloc((size_t)T * kvd, 4), *dv = xalloc((size_t)T * kvd, 4);
    float *dqr = xalloc((size_t)T * qd, 4), *dkr = xalloc((size_t)T * kvd, 4);
    float *dP = xalloc(T, 4);
    /* abaixo da camada mais baixa com parametro treinavel nada precisa de gradiente */
    const int lowest = t_lowest_layer(c, tt);
    for (int l = c->n_layers - 1; l >= lowest; l--) {
        /* na camada mais baixa, o gradiente da entrada so serve se o embedding ou a norma de entrada treinam; sem treino na
           parte de atencao (ou linear), ela nem precisa voltar */
        const int need_in = l > lowest || tt->p[tt->an[l]].g || tt->p[tt->an[l]].r || tt->p[tt->tok].g;
        const int skip_attn = !need_in && !t_attn_trains(tt, l);
        if (c->g4) { t_g4_back(m, tt, A, l, dx, need_in, skip_attn); continue; }
        float *xl = A->x + (size_t)l * T * d, *xn1 = A->xn1 + (size_t)l * T * d, *q = A->q + (size_t)l * T * qd;
        float *k = A->k + (size_t)l * T * kvd, *v = A->v + (size_t)l * T * kvd;
        float *qr = A->qr + (size_t)l * T * qd, *kr = A->kr + (size_t)l * T * kvd;
        float *ao = A->ao + (size_t)l * T * qd, *xm = A->xm + (size_t)l * T * d, *xn2 = A->xn2 + (size_t)l * T * d;
        /* feed-forward: x_out = xm + ffn(norma(xm)) */
        memset(dxn, 0, (size_t)T * d * 4);
        if (tt->rt[l] >= 0) t_moe_back(m, tt, A, l, xn2, xn2, dx, dxn, dxn);
        else t_glu_back(tt, tt->gt[l], tt->up[l], tt->dn[l], xn2, A->a + (size_t)l * T * H, A->u + (size_t)l * T * H, A->h + (size_t)l * T * H,
                        dx, dxn, T, (int)tt->p[tt->gt[l]].rows);
        memcpy(dxm, dx, (size_t)T * d * 4);
        t_rms_back(&tt->p[tt->fn[l]], xm, A->inv2 + (size_t)l * T, dxn, dxm, T, d);
        if (skip_attn) continue;
        if (m->layers[l].lin) {                              /* Gated DeltaNet */
            memset(dxn, 0, (size_t)T * d * 4);
            t_dn_back(m, tt, A, l, xn1, dxm, dxn, need_in);
            memcpy(dx, dxm, (size_t)T * d * 4);
            if (need_in) t_rms_back(&tt->p[tt->an[l]], xl, A->inv1 + (size_t)l * T, dxn, dx, T, d);
            continue;
        }
        /* atencao: xm = x + wo(ao) */
        memset(dao, 0, (size_t)T * qd * 4);
        tp_grad(&tt->p[tt->o[l]], dxm, ao, T);
        tp_mvT(&tt->p[tt->o[l]], dao, dxm, T);
        float *dgt = NULL;
        if (c->attn_gated) {                                /* portao: dao vira o gradiente da saida antes do portao */
            const float *qg = A->qg + (size_t)l * T * 2 * qd, *ap = A->apre + (size_t)l * T * qd;
            dgt = xalloc((size_t)T * qd, 4);
            for (int t = 0; t < T; t++) for (int hh = 0; hh < nh; hh++) for (int i = 0; i < hd; i++) {
                const size_t j = (size_t)t * qd + hh * hd + i;
                const float g = qg[(size_t)t * 2 * qd + (size_t)hh * 2 * hd + hd + i], sg = 1.0f / (1.0f + expf(t_nclamp(g)));
                dgt[j] = dao[j] * ap[j] * sg * (1.0f - sg);
                dao[j] *= sg;
            }
        }
        memset(dq, 0, (size_t)T * qd * 4); memset(dk, 0, (size_t)T * kvd * 4); memset(dv, 0, (size_t)T * kvd * 4);
        t_att_back(q, k, v, dao, dq, dk, dv, T, nh, nkv, hd, T, scale);
        for (int t = 0; t < T; t++) { t_rope(m, dq + (size_t)t * qd, nh, t, 1); t_rope(m, dk + (size_t)t * kvd, nkv, t, 1); }
        if (tt->qn[l] >= 0) {                                /* volta da norma de q e k */
            memset(dqr, 0, (size_t)T * qd * 4); memset(dkr, 0, (size_t)T * kvd * 4);
            if (c->qk_norm == 2) {
                t_rms_back(&tt->p[tt->qn[l]], qr, A->invq + (size_t)l * T * nh, dq, dqr, T * nh, hd);
                t_rms_back(&tt->p[tt->kn[l]], kr, A->invk + (size_t)l * T * nkv, dk, dkr, T * nkv, hd);
            } else {
                t_rms_back(&tt->p[tt->qn[l]], qr, A->invq + (size_t)l * T * nh, dq, dqr, T, qd);
                t_rms_back(&tt->p[tt->kn[l]], kr, A->invk + (size_t)l * T * nkv, dk, dkr, T, kvd);
            }
        } else { memcpy(dqr, dq, (size_t)T * qd * 4); memcpy(dkr, dk, (size_t)T * kvd * 4); }
        memset(dxn, 0, (size_t)T * d * 4);
        if (c->attn_gated) {                                /* volta a intercalar q e portao */
            float *dqg = xalloc((size_t)T * 2 * qd, 4);
            for (int t = 0; t < T; t++) for (int hh = 0; hh < nh; hh++) {
                memcpy(dqg + (size_t)t * 2 * qd + (size_t)hh * 2 * hd, dqr + (size_t)t * qd + hh * hd, hd * 4);
                memcpy(dqg + (size_t)t * 2 * qd + (size_t)hh * 2 * hd + hd, dgt + (size_t)t * qd + hh * hd, hd * 4);
            }
            tp_grad(&tt->p[tt->q[l]], dqg, xn1, T); if (need_in) tp_mvT(&tt->p[tt->q[l]], dxn, dqg, T);
            free(dqg); free(dgt);
        } else { tp_grad(&tt->p[tt->q[l]], dqr, xn1, T); if (need_in) tp_mvT(&tt->p[tt->q[l]], dxn, dqr, T); }
        tp_grad(&tt->p[tt->k[l]], dkr, xn1, T); if (need_in) tp_mvT(&tt->p[tt->k[l]], dxn, dkr, T);
        tp_grad(&tt->p[tt->v[l]], dv, xn1, T); if (need_in) tp_mvT(&tt->p[tt->v[l]], dxn, dv, T);
        memcpy(dx, dxm, (size_t)T * d * 4);
        if (need_in) t_rms_back(&tt->p[tt->an[l]], xl, A->inv1 + (size_t)l * T, dxn, dx, T, d);
    }
    TPar *e = &tt->p[tt->tok];
    const float es = c->emb_scale != 0.0f ? c->emb_scale : 1.0f;
    if (e->g && lowest == 0) for (int t = 0; t < T; t++) { float *g = e->g + (size_t)toks[t] * d; const float *s = dx + (size_t)t * d; for (int i = 0; i < d; i++) g[i] += es * s[i]; }
    free(dxn); free(dx); free(dxm); free(dao); free(dq); free(dk); free(dv); free(dqr); free(dkr); free(dP);
    tprof[TP_BACK] += now_sec() - pb0;
    return loss;
}

/* perda media nos alvos marcados (mask[t] = 1: o token t+1 conta) e, se back, o passo para tras inteiro. Todos os blocos
   sao causais: as posicoes depois do ultimo alvo nao mudam a perda nem os gradientes, entao a janela termina nele */
static double t_step(Model *m, TTab *tt, const int *toks, const uint8_t *mask, TAct *A, int back, int *ncount) {
    const int T0 = A->T;
    int N = 0, last = -1;
    for (int t = 0; t + 1 < T0; t++) if (mask[t]) { N++; last = t; }
    if (ncount) *ncount = N;
    if (!N) return 0.0;
    if (tm_on && tm_anchor_on() && T0 >= 2) last = T0 - 2;       /* a ancora usa o contexto depois do ultimo alvo: a janela nao corta */
    A->T = last + 1;
    const double loss = t_step_(m, tt, toks, mask, A, back, ncount, N, last);
    A->T = T0;
    return loss;
}

/* ---- arquivo de especializacao (.kspec) ----
 * "KSPEC1\0\0", impressao do modelo base (tamanho do arquivo, parametros), quantidade de tensores; cada um: nome,
 * linhas, colunas e os pesos em float32. Carregado com KATANA_SPEC: troca so esses tensores do modelo base. */
#define KSPEC_MAGIC "KSPEC2\0\0"
/* arquivos com DoRA levam outra marca: um leitor antigo os recusa em vez de carregar so a parte LoRA (outro modelo) */
#define KSPEC_MAGIC_DORA "KSPEC3\0\0"
static int spec_magic_ok(const char *mg) { return !memcmp(mg, KSPEC_MAGIC, 8) || !memcmp(mg, KSPEC_MAGIC_DORA, 8); }
/* fim do arquivo (desde 2026-11-21): "KSXF" + marcas de 32 bits. Leitores antigos param antes e nao veem; arquivos
   antigos nao tem e valem marca 0 (marcas: KSPEC_DORA) */
static unsigned g_spec_save_flags;
static unsigned spec_flags(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char mg[4] = {0}; uint32_t fl = 0;
    const int ok = fseek(f, -8, SEEK_END) == 0 && fread(mg, 1, 4, f) == 4 && !memcmp(mg, "KSXF", 4) && fread(&fl, 4, 1, f) == 1;
    fclose(f);
    return ok ? fl : 0;
}
static int spec_save(const Model *m, const TTab *tt, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int n = 0;
    for (int i = 0; i < tt->n; i++) n += tt->p[i].w != NULL || tt->p[i].r;
    const int64_t fs = m->fsize; const uint64_t np = m->n_params;
    int has_dora = 0; for (int i = 0; i < tt->n; i++) has_dora |= tm_has_dora(&tt->p[i]);
    fwrite(has_dora ? KSPEC_MAGIC_DORA : KSPEC_MAGIC, 1, 8, f); fwrite(&fs, 8, 1, f); fwrite(&np, 8, 1, f); fwrite(&n, 4, 1, f);
    for (int i = 0; i < tt->n; i++) {
        const TPar *p = &tt->p[i];
        if (!p->w && !p->r) continue;
        const uint32_t nl = (uint32_t)strlen(p->name), kind = p->r ? 1 : 0; const uint64_t r = p->rows, cc = p->cols;
        fwrite(&nl, 4, 1, f); fwrite(p->name, 1, nl, f); fwrite(&kind, 4, 1, f); fwrite(&r, 8, 1, f); fwrite(&cc, 8, 1, f);
        if (p->r) {                                    /* adaptador: posto, escala, A e B */
            const int32_t rk = p->r; fwrite(&rk, 4, 1, f); fwrite(&p->s, 4, 1, f);
            fwrite(p->a, 4, (size_t)p->r * cc, f); fwrite(p->b, 4, (size_t)(r * p->r), f);
        } else fwrite(p->w, 4, (size_t)(r * cc), f);
    }
    { const uint32_t fl = g_spec_save_flags | tm_save_dora(f, tt); fwrite("KSXF", 1, 4, f); fwrite(&fl, 4, 1, f); }
    const int ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

/* adaptador aplicado em tempo de execucao (y = W x + B (A x), W fica no formato do arquivo): so nas projecoes que
   todos os caminhos de produto cobrem (matvec, matmat, vk_gmv_ex, vk_mm_p/vk_mm, vk_matvecs). Ficam de fora e sao
   fundidas em float32 como antes: gate/up (produto fundido com a ativacao), down e especialistas (despachos proprios),
   alpha/beta do DeltaNet (juntados numa matriz so na GPU), embedding e saida */
static int spec_lr_ok(const char *name) {
    static const char *ok[] = { ".attn_q.weight", ".attn_k.weight", ".attn_v.weight", ".attn_output.weight",
                                ".attn_qkv.weight", ".attn_gate.weight", ".ssm_out.weight" };
    if (strncmp(name, "blk.", 4)) return 0;
    const size_t n = strlen(name);
    for (size_t i = 0; i < sizeof ok / sizeof *ok; i++) { const size_t k = strlen(ok[i]); if (n > k && !strcmp(name + n - k, ok[i])) return 1; }
    return 0;
}

/* junta um adaptador (A [rk][cols], Bs [rows][rk] ja escalado) ao da matriz: especializacoes empilhadas somam postos */
static void spec_lr_add(Mat *w, int rk, int rows, int cols, float *A, float *Bs) {
    MatLr *o = w->lr;
    if (!o) {
        if (g_nlr >= LR_MAX) die("KATANA_SPEC: adaptadores demais");
        MatLr *lr = xalloc(1, sizeof(MatLr));
        lr->rk = rk; lr->rows = rows; lr->cols = cols; lr->a = A; lr->b = Bs;
        g_lr[g_nlr++] = lr; w->lr = lr;
        return;
    }
    const int R = o->rk + rk;
    float *a = xalloc((size_t)R * cols, 4), *b = xalloc((size_t)rows * R, 4);
    memcpy(a, o->a, (size_t)o->rk * cols * 4); memcpy(a + (size_t)o->rk * cols, A, (size_t)rk * cols * 4);
    for (int i = 0; i < rows; i++) { memcpy(b + (size_t)i * R, o->b + (size_t)i * o->rk, (size_t)o->rk * 4); memcpy(b + (size_t)i * R + o->rk, Bs + (size_t)i * rk, (size_t)rk * 4); }
    free(o->a); free(o->b); free(A); free(Bs);
    o->a = a; o->b = b; o->rk = R;
}

/* linha i da matriz em float com o adaptador ja somado (quando a matriz vai ser fundida por outro motivo) */
static void spec_row(float *wi, const Mat *w, int i, int cols) {
    mat_row(wi, w, i, cols);
    const MatLr *lr = w->lr;
    if (!lr) return;
    for (int k = 0; k < lr->rk; k++) { const float bk = lr->b[(size_t)i * lr->rk + k]; const float *ak = lr->a + (size_t)k * cols; for (int c = 0; c < cols; c++) wi[c] += bk * ak[c]; }
}

/* qwen4exp: a placa le [down|inject] das misturas e [alpha|beta] do DeltaNet como uma matriz so, de um tipo so. Se a
   especializacao deixou uma metade em float32, a outra vai junto (os mesmos valores, so abertos) */
static void spec_q4_pair(Mat *a, size_t ra, Mat *b, size_t rb, size_t cols) {
    if (!a->f == !b->f) return;
    Mat *w = a->f ? b : a;
    const size_t r = a->f ? rb : ra;
    float *f = xalloc(r * cols, 4);
    for (size_t i = 0; i < r; i++) mat_row(f + i * cols, w, (int)i, (int)cols);
    memset(w, 0, sizeof *w);
    shards_mark_dirty(w);
    w->f = f;
}
static void spec_q4_pairs(Model *m) {
    const size_t R = m->q4->R, rk = m->q4->rank, d = m->cfg.dim;
    for (int l = 0; l < m->cfg.n_layers; l++) {
        Q4L *Q = &m->q4->l[l]; Layer *L = &m->layers[l];
        spec_q4_pair(&Q->att.down, rk, &Q->att.inj, R, R * d);
        spec_q4_pair(&Q->ffn.down, rk, &Q->ffn.inj, R, R * d);
        if (L->lin) spec_q4_pair(&L->walpha, m->cfg.ssm_rank, &L->wbeta, m->cfg.ssm_rank, d);
    }
}

/* aplica uma especializacao sobre o modelo carregado. strict: arquivo dado pelo nome, qualquer problema encerra;
   sem strict (arquivo de uma pasta): o que nao e deste modelo base e pulado com um aviso. 1 = aplicou */
static int spec_apply_file(Model *m, const char *path, int strict) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "KATANA_SPEC: nao abriu %s\n", path); if (strict) exit(1); return 0; }
    char mg[8]; int64_t fs = 0; uint64_t np = 0; int n = 0;
    if (fread(mg, 1, 8, f) != 8 || !spec_magic_ok(mg) || fread(&fs, 8, 1, f) != 1 || fread(&np, 8, 1, f) != 1 || fread(&n, 4, 1, f) != 1 || n < 0) {
        if (strict) die("KATANA_SPEC: arquivo de especializacao invalido");
        fprintf(stderr, "especializacao pulada (arquivo invalido): %s\n", path); fclose(f); return 0;
    }
    if (fs != m->fsize || np != m->n_params) {
        if (strict) die("KATANA_SPEC: a especializacao foi treinada sobre outro modelo base");
        fprintf(stderr, "especializacao pulada (treinada sobre outro modelo base): %s\n", path); fclose(f); return 0;
    }
    TTab tt = {0};
    const char *err = tt_build(m, &tt);
    if (err) { fprintf(stderr, "KATANA_SPEC: %s\n", err); exit(1); }
    TmDsec dsec = tm_dora_read(path);                /* magnitudes do DoRA (secao opcional no fim do arquivo) */
    int n_lr = 0, n_f32 = 0;
    for (int k = 0; k < n; k++) {
        uint32_t nl = 0, kind = 0; uint64_t r = 0, cc = 0; char name[128];
        if (fread(&nl, 4, 1, f) != 1 || nl == 0 || nl >= sizeof name || fread(name, 1, nl, f) != nl || fread(&kind, 4, 1, f) != 1
            || kind > 1 || fread(&r, 8, 1, f) != 1 || fread(&cc, 8, 1, f) != 1)
            die("KATANA_SPEC: arquivo cortado");
        name[nl] = 0;
        TPar *p = NULL;
        for (int i = 0; i < tt.n && !p; i++) if (!strcmp(tt.p[i].name, name)) p = &tt.p[i];
        if (!p || p->rows != r || p->cols != cc) { fprintf(stderr, "KATANA_SPEC: tensor %s nao confere com o modelo\n", name); exit(1); }
        float *w = NULL;
        if (kind == 1) {
            int32_t rk = 0; float sc = 0;
            if (!p->mat || fread(&rk, 4, 1, f) != 1 || fread(&sc, 4, 1, f) != 1 || rk < 1 || rk > 4096) die("KATANA_SPEC: adaptador invalido");
            float *A = xalloc((size_t)rk * cc, 4), *Bm = xalloc((size_t)r * rk, 4);
            if (fread(A, 4, (size_t)rk * cc, f) != (size_t)rk * cc || fread(Bm, 4, (size_t)(r * rk), f) != (size_t)(r * rk)) die("KATANA_SPEC: arquivo cortado");
            for (uint64_t i = 0; i < r * rk; i++) Bm[i] *= sc;
            if (p->mat_w && spec_lr_ok(name) && !tm_dsec_find(&dsec, name, r)) {   /* em tempo de execucao: o peso base fica como esta */
                spec_lr_add(p->mat_w, rk, (int)r, (int)cc, A, Bm); n_lr++;
                continue;
            }
            /* fundido: W = W_base + s * B A em float32 (DoRA: linhas escaladas por m_i / |w_i|) */
            w = xalloc((size_t)(r * cc), sizeof(float));
            for (uint64_t i = 0; i < r; i++) {
                float *wi = w + i * cc;
                spec_row(wi, p->mat, (int)i, (int)cc);
                for (int kk = 0; kk < rk; kk++) { const float bk = Bm[i * rk + kk]; if (bk == 0.0f) continue; const float *ak = A + (size_t)kk * cc; for (uint64_t c2 = 0; c2 < cc; c2++) wi[c2] += bk * ak[c2]; }
            }
            free(A); free(Bm);
            tm_dora_apply(&dsec, name, w, r, cc);
        } else {
            w = xalloc((size_t)(r * cc), sizeof(float));
            if (fread(w, 4, (size_t)(r * cc), f) != (size_t)(r * cc)) die("KATANA_SPEC: arquivo cortado");
        }
        if (p->vec_w) { *p->vec_w = w; continue; }
        if (strstr(name, "_exps.weight.e") && !getenv("KATANA_CPU")) {      /* o cache de especialistas da GPU supoe um formato so */
            putenv_dup("KATANA_CPU=1");
            fprintf(stderr, "especializacao com especialistas treinados: rodando na CPU (o cache da GPU ainda nao mistura formatos)\n");
        }
        const int was_head = p->mat_w == &m->tok_emb && m->lm_head.f == m->tok_emb.f && m->lm_head.q == m->tok_emb.q;
        /* matriz inteira: float32 (exato) */
        if (p->mat_w->lr) lr_drop(p->mat_w->lr);             /* o adaptador anterior (se havia) ja entrou em w */
        memset(p->mat_w, 0, sizeof(Mat));
        shards_mark_dirty(p->mat_w);                          /* o shard da base nao serve mais para esta matriz */
        p->mat_w->f = w; n_f32++;
        if (was_head) { m->lm_head = m->tok_emb; shards_mark_dirty(&m->lm_head); }      /* saida amarrada ao embedding: continua amarrada */
    }
    fclose(f);
    tm_dsec_free(&dsec);
    if (m->cfg.q4e) { m->out_norm = m->q4->out.norm; spec_q4_pairs(m); }
    fprintf(stderr, "especializacao: %s (%d tensores: %d adaptadores em tempo de execucao, %d matrizes em float32)\n", path, n, n_lr, n_f32);
    free(tt.p); free(tt.an); free(tt.ixp);
    model_fid(m, path);          /* o cache de prefixo do modelo base nao vale com a especializacao */
    return 1;
}

/* --resume: comeca o treino dos pesos de uma especializacao ja treinada (mesmos tensores e posto). O estado do
   otimizador (momentos do AdamW) fica num arquivo ao lado (.kopt, opt_load); sem ele recomeca do zero. Devolve quantos tensores vieram */
static int spec_resume(const Model *m, TTab *tt, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "--resume: nao abriu %s\n", path); return -1; }
    char mg[8]; int64_t fs = 0; uint64_t np = 0; int n = 0, got = 0, miss = 0;
    if (fread(mg, 1, 8, f) != 8 || !spec_magic_ok(mg) || fread(&fs, 8, 1, f) != 1 || fread(&np, 8, 1, f) != 1 || fread(&n, 4, 1, f) != 1 || n < 0)
        { fprintf(stderr, "--resume: %s nao e uma especializacao\n", path); fclose(f); return -1; }
    if (fs != m->fsize || np != m->n_params) { fprintf(stderr, "--resume: %s foi treinada sobre outro modelo base\n", path); fclose(f); return -1; }
    for (int k = 0; k < n; k++) {
        uint32_t nl = 0, kind = 0; uint64_t r = 0, cc = 0; char name[128];
        if (fread(&nl, 4, 1, f) != 1 || nl == 0 || nl >= sizeof name || fread(name, 1, nl, f) != nl || fread(&kind, 4, 1, f) != 1
            || kind > 1 || fread(&r, 8, 1, f) != 1 || fread(&cc, 8, 1, f) != 1) { fprintf(stderr, "--resume: arquivo cortado\n"); fclose(f); return -1; }
        name[nl] = 0;
        TPar *p = NULL;
        for (int i = 0; i < tt->n && !p; i++) if (!strcmp(tt->p[i].name, name)) p = &tt->p[i];
        if (kind == 1) {
            int32_t rk = 0; float sc = 0;
            if (fread(&rk, 4, 1, f) != 1 || fread(&sc, 4, 1, f) != 1 || rk < 1 || rk > 4096) { fclose(f); return -1; }
            const size_t na = (size_t)rk * cc, nb = (size_t)(r * rk);
            if (p && p->r == rk && p->rows == r && p->cols == cc) {
                if (fread(p->a, 4, na, f) != na || fread(p->b, 4, nb, f) != nb) { fclose(f); return -1; }
                p->s = sc; got++;
            } else { fseek(f, (long)((na + nb) * 4), SEEK_CUR); miss++; }
        } else {
            const size_t nw = (size_t)(r * cc);
            if (p && p->w && !p->r && p->rows == r && p->cols == cc) { if (fread(p->w, 4, nw, f) != nw) { fclose(f); return -1; } got++; }
            else { fseek(f, (long)(nw * 4), SEEK_CUR); miss++; }
        }
    }
    fclose(f);
    if (tm_dora_resume(path, tt) < 0) return -1;
    printf("retomado de %s: %d tensores carregados%s\n", path, got,
           miss ? " (alguns do arquivo nao casam com o que treina agora e ficaram de fora)" : "");
    return got;
}

/* estado do otimizador (momentos do AdamW e o passo) num arquivo ao lado do .kspec (<arquivo>.kopt); leitores antigos do
   .kspec nao o veem. Quem retoma com --resume o le se existir e continua de onde parou (correcao de vies inclusive). */
#define KOPT_MAGIC "KOPT0001"
static void opt_path(char *dst, size_t cap, const char *spec) { snprintf(dst, cap, "%s.kopt", spec); }
static int opt_save(const TTab *tt, const char *spec, int64_t step) {
    char path[1200]; opt_path(path, sizeof path, spec);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int n = 0;
    for (int i = 0; i < tt->n; i++) n += tt->p[i].w != NULL || tt->p[i].r;
    fwrite(KOPT_MAGIC, 1, 8, f); fwrite(&step, 8, 1, f); fwrite(&n, 4, 1, f);
    for (int i = 0; i < tt->n; i++) {
        const TPar *p = &tt->p[i];
        if (!p->w && !p->r) continue;
        const uint32_t nl = (uint32_t)strlen(p->name), kind = p->r ? 1 : 0; const uint64_t r = p->rows, cc = p->cols;
        fwrite(&nl, 4, 1, f); fwrite(p->name, 1, nl, f); fwrite(&kind, 4, 1, f); fwrite(&r, 8, 1, f); fwrite(&cc, 8, 1, f);
        if (p->r) {
            const int32_t rk = p->r; const size_t na = (size_t)p->r * cc, nb = r * (size_t)p->r; fwrite(&rk, 4, 1, f);
            fwrite(p->ma1, 4, na, f); fwrite(p->ma2, 4, na, f); fwrite(p->mb1, 4, nb, f); fwrite(p->mb2, 4, nb, f);
        } else { fwrite(p->m1, 4, (size_t)(r * cc), f); fwrite(p->m2, 4, (size_t)(r * cc), f); }
    }
    const int ok = !ferror(f);
    return fclose(f) == 0 && ok;
}
/* devolve o passo guardado (>= 0) e quantos tensores casaram em *got; -1 se nao ha arquivo ou nao serve */
static int64_t opt_load(TTab *tt, const char *spec, int *got) {
    char path[1200]; opt_path(path, sizeof path, spec);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char mg[8]; int64_t step = 0; int n = 0; *got = 0;
    if (fread(mg, 1, 8, f) != 8 || memcmp(mg, KOPT_MAGIC, 8) || fread(&step, 8, 1, f) != 1 || fread(&n, 4, 1, f) != 1 || n < 0) { fclose(f); return -1; }
    for (int k = 0; k < n; k++) {
        uint32_t nl = 0, kind = 0; uint64_t r = 0, cc = 0; char name[128];
        if (fread(&nl, 4, 1, f) != 1 || nl == 0 || nl >= sizeof name || fread(name, 1, nl, f) != nl || fread(&kind, 4, 1, f) != 1
            || kind > 1 || fread(&r, 8, 1, f) != 1 || fread(&cc, 8, 1, f) != 1) { fclose(f); return -1; }
        name[nl] = 0;
        TPar *p = NULL;
        for (int i = 0; i < tt->n && !p; i++) if (!strcmp(tt->p[i].name, name)) p = &tt->p[i];
        if (kind == 1) {
            int32_t rk = 0;
            if (fread(&rk, 4, 1, f) != 1 || rk < 1 || rk > 4096) { fclose(f); return -1; }
            const size_t na = (size_t)rk * cc, nb = (size_t)(r * rk);
            if (p && p->r == rk && p->rows == r && p->cols == cc) {
                if (fread(p->ma1, 4, na, f) != na || fread(p->ma2, 4, na, f) != na || fread(p->mb1, 4, nb, f) != nb || fread(p->mb2, 4, nb, f) != nb) { fclose(f); return -1; }
                (*got)++;
            } else fseek(f, (long)((2 * na + 2 * nb) * 4), SEEK_CUR);
        } else {
            const size_t nw = (size_t)(r * cc);
            if (p && p->w && !p->r && p->rows == r && p->cols == cc) { if (fread(p->m1, 4, nw, f) != nw || fread(p->m2, 4, nw, f) != nw) { fclose(f); return -1; } (*got)++; }
            else fseek(f, (long)(2 * nw * 4), SEEK_CUR);
        }
    }
    fclose(f);
    return step;
}

static int spec_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
/* KATANA_SPEC: um arquivo .kspec, ou uma pasta: todos os .kspec dela que foram treinados sobre este modelo base sao
   aplicados, em ordem de nome (antes de preparar a GPU). Adaptadores de arquivos diferentes se somam sobre a mesma
   matriz; um tensor inteiro substitui o que veio antes, entao vale o do ultimo arquivo. */
static void spec_apply(Model *m) {
    const char *path = getenv("KATANA_SPEC");
    if (!path || !*path || !strcmp(path, "0")) return;
#ifndef _WIN32
    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        char **v = NULL; int n = 0, cap = 0, used = 0;
        DIR *d = opendir(path);
        struct dirent *de;
        while (d && (de = readdir(d))) {
            const size_t l = strlen(de->d_name);
            if (l <= 6 || strcmp(de->d_name + l - 6, ".kspec")) continue;
            char p[4096]; snprintf(p, sizeof p, "%s/%s", path, de->d_name);
            if (n == cap) { cap = cap ? cap * 2 : 16; v = realloc(v, (size_t)cap * sizeof(char *)); }
            v[n++] = strdup(p);
        }
        if (d) closedir(d);
        if (n) qsort(v, (size_t)n, sizeof(char *), spec_cmp);
        for (int i = 0; i < n; i++) { used += spec_apply_file(m, v[i], 0); free(v[i]); }
        free(v);
        if (n) fprintf(stderr, "especializacoes de %s: %d aplicadas de %d\n", path, used, n);
        return;
    }
#endif
    spec_apply_file(m, path, 1);
}

/* ---- dados: JSONL com "text" e "train_spans" (posicoes em caracteres), como o ksess2jsonl.py grava ---- */
typedef struct { Ids ids; uint8_t *mask; int src; int sys_end, nreq, *req; } TEx;      /* sys_end: tokens do prompt de sistema; req: pares [inicio, fim) em tokens de cada pedido do usuario */
/* fontes dos dados (campo "source" de cada linha), para a mistura do --mix */
static char g_tsrc[16][32]; static int g_ntsrc;
static int t_src_of(const char *line) {
    const char *p = strstr(line, "\"source\": \"");
    char nm[32] = "?";
    if (p) { p += 11; size_t n = 0; while (p[n] && p[n] != '"' && n < 31) { nm[n] = p[n]; n++; } nm[n] = 0; }
    for (int i = 0; i < g_ntsrc; i++) if (!strcmp(g_tsrc[i], nm)) return i;
    if (g_ntsrc == 16) return 15;
    snprintf(g_tsrc[g_ntsrc], 32, "%s", nm);
    return g_ntsrc++;
}

static int t_load_line(const Model *m, const char *line, TEx *ex) {
    char k[64]; const char *v, *q = js_ws(line), *e;
    if (*q != '{') return 0;
    q++;
    Buf text = {0};
    int *sp = NULL, nsp = 0, have_spans = 0;
    int *rq = NULL, nrq = 0; long sys_c = 0;           /* trechos dos pedidos e fim do prompt de sistema, em caracteres */
    while ((e = gs_member(q, k, sizeof k, &v))) {
        if (!strcmp(k, "text") && *v == '"') { const char *p = v; buf_clear(&text); if (!js_string(&p, &text)) { free(text.p); free(sp); return 0; } }
        else if (!strcmp(k, "train_spans") && *v == '[') {
            have_spans = 1;
            const char *q2 = v + 1, *el, *e2;
            while ((e2 = gs_elem(q2, &el))) {
                if (*el == '[') {
                    const char *p = el + 1; char *end;
                    const long a = strtol(p, &end, 10); p = end; while (*p == ' ' || *p == ',') p++;
                    const long b = strtol(p, &end, 10);
                    sp = realloc(sp, sizeof(int) * (size_t)(nsp + 1) * 2); sp[2 * nsp] = (int)a; sp[2 * nsp + 1] = (int)b; nsp++;
                }
                q2 = e2;
            }
        }
        else if (!strcmp(k, "sys_end")) sys_c = strtol(v, NULL, 10);
        else if (!strcmp(k, "req_spans") && *v == '[') {
            const char *q2 = v + 1, *el, *e2;
            while ((e2 = gs_elem(q2, &el))) {
                if (*el == '[') {
                    const char *p = el + 1; char *end;
                    const long a = strtol(p, &end, 10); p = end; while (*p == ' ' || *p == ',') p++;
                    const long b = strtol(p, &end, 10);
                    rq = realloc(rq, sizeof(int) * (size_t)(nrq + 1) * 2); rq[2 * nrq] = (int)a; rq[2 * nrq + 1] = (int)b; nrq++;
                }
                q2 = e2;
            }
        }
        q = e;
    }
    if (!text.n) { free(text.p); free(sp); free(rq); return 0; }
    /* posicao em caracteres -> byte (o JSON conta caracteres Unicode) */
    int *c2b = xalloc(text.n + 2, sizeof(int)); int nc = 0;
    for (size_t i = 0; i < text.n; ) {
        c2b[nc++] = (int)i;
        const unsigned char ch = (unsigned char)text.p[i];
        i += ch < 0x80 ? 1 : ch < 0xE0 ? 2 : ch < 0xF0 ? 3 : 4;
    }
    c2b[nc] = (int)text.n;
    memset(ex, 0, sizeof *ex);
    if (m->cfg.add_bos && m->cfg.bos >= 0) ids_push(&ex->ids, m->cfg.bos);
    const int nb = ex->ids.n;
    encode(&m->tk, text.p, &ex->ids);
    /* bytes de cada token, para saber quais caem nos trechos treinados */
    int *tb = xalloc((size_t)ex->ids.n + 1, sizeof(int));
    size_t pos = 0; char tmp[256];
    for (int i = 0; i < ex->ids.n; i++) { tb[i] = (int)pos; if (i >= nb) pos += tok_bytes(&m->tk, ex->ids.ids[i], tmp, sizeof tmp); }
    tb[ex->ids.n] = (int)pos;
    if (pos != text.n) {                        /* tokens nao refazem o texto: os trechos nao dariam certo */
        fprintf(stderr, "aviso: exemplo ignorado (os tokens nao reproduzem o texto: %zu de %zu bytes)\n", pos, text.n);
        free(c2b); free(tb); free(sp); free(rq); free(text.p); free(ex->ids.ids); memset(ex, 0, sizeof *ex); return 0;
    }
    {   /* caractere -> token: o primeiro token que comeca no byte do caractere ou depois dele */
        int j = 0;
#define T_C2T(ch, dst) do { const int by = (ch) < 0 ? 0 : (ch) > nc ? (int)text.n : c2b[(ch)]; while (j < ex->ids.n && tb[j] < by) j++; (dst) = j; } while (0)
        T_C2T(sys_c, ex->sys_end);
        ex->req = nrq ? xalloc((size_t)nrq * 2, sizeof(int)) : NULL; ex->nreq = nrq;
        for (int s = 0; s < nrq; s++) { T_C2T(rq[2 * s], ex->req[2 * s]); T_C2T(rq[2 * s + 1], ex->req[2 * s + 1]); }
#undef T_C2T
    }
    ex->mask = xalloc((size_t)ex->ids.n, 1);
    for (int t = 0; t + 1 < ex->ids.n; t++) {     /* mask[t]: o alvo e o token t+1 */
        const int j = t + 1;
        if (j < nb) continue;
        if (!have_spans) { ex->mask[t] = 1; continue; }
        for (int s = 0; s < nsp; s++) {
            const int a = sp[2 * s] < 0 ? 0 : sp[2 * s] > nc ? (int)text.n : c2b[sp[2 * s]];
            const int b = sp[2 * s + 1] < 0 ? 0 : sp[2 * s + 1] > nc ? (int)text.n : c2b[sp[2 * s + 1]];
            if (tb[j] < b && tb[j + 1] > a) { ex->mask[t] = 1; break; }
        }
    }
    free(c2b); free(tb); free(sp); free(rq); free(text.p);
    return 1;
}

static void t_clear_grads(TTab *tt) {
    for (int i = 0; i < tt->n; i++) {
        TPar *p = &tt->p[i];
        if (p->g) memset(p->g, 0, p->rows * p->cols * 4);
        if (p->r) { memset(p->ga, 0, (size_t)p->r * p->cols * 4); memset(p->gb, 0, p->rows * (size_t)p->r * 4); }
        tm_clear(p);
    }
}
static void adam_upd(float *w, const float *gr, float *m1, float *m2, size_t n, float sc, float lr, float wd, float c1, float c2) {
    const float b1 = 0.9f, b2 = 0.999f, eps = 1e-8f;
    for (size_t j = 0; j < n; j++) {
        const float g = gr[j] * sc;
        m1[j] = b1 * m1[j] + (1 - b1) * g;
        m2[j] = b2 * m2[j] + (1 - b2) * g * g;
        w[j] -= lr * ((m1[j] / c1) / (sqrtf(m2[j] / c2) + eps) + wd * w[j]);
    }
}

static float g_lr_b = 1.0f;       /* --lr-b: multiplicador da taxa para a matriz B dos adaptadores (1 = igual a A) */
/* AdamW com corte do gradiente pela norma global; devolve a norma antes do corte */
static double t_adamw(TTab *tt, int step, float lr, float wd, float clip) {
    double ss = 0;
    tm_pre_opt(tt);                                  /* PiSSA: gradiente zero na parte congelada */
    for (int i = 0; i < tt->n; i++) {
        const TPar *p = &tt->p[i];
        ss += tm_gradsq(p);
        if (p->g) for (size_t j = 0; j < p->rows * p->cols; j++) ss += (double)p->g[j] * p->g[j];
        if (p->r) {
            for (size_t j = 0; j < (size_t)p->r * p->cols; j++) ss += (double)p->ga[j] * p->ga[j];
            for (size_t j = 0; j < p->rows * (size_t)p->r; j++) ss += (double)p->gb[j] * p->gb[j];
        }
    }
    const double norm = sqrt(ss);
    const float sc = clip > 0 && norm > clip ? (float)(clip / norm) : 1.0f;
    const float b1 = 0.9f, b2 = 0.999f, eps = 1e-8f;
    const float c1 = 1.0f - powf(b1, (float)step), c2 = 1.0f - powf(b2, (float)step);
    for (int i = 0; i < tt->n; i++) {
        TPar *p = &tt->p[i];
        if (p->r) {
            tm_adapter_update(p, sc, lr, wd, c1, c2);       /* AdamW (ou Muon) nas matrizes do adaptador, com --lr-b; magnitude do DoRA */
        }
        if (!p->g) continue;
        const int is_vec = p->vec != NULL;
        for (size_t j = 0; j < p->rows * p->cols; j++) {
            const float g = p->g[j] * sc;
            p->m1[j] = b1 * p->m1[j] + (1 - b1) * g;
            p->m2[j] = b2 * p->m2[j] + (1 - b2) * g * g;
            const float upd = (p->m1[j] / c1) / (sqrtf(p->m2[j] / c2) + eps);
            p->w[j] -= lr * (upd + (is_vec ? 0.0f : wd * p->w[j]));
        }
    }
    tg.ver++;                                         /* mestres mudaram: a GPU recebe de novo no proximo produto */
    return norm;
}

/* katana gradcheck <modelo>: forward de treino x forward do motor, e gradientes x diferencas finitas */
/* confere uma parte de um parametro (0 inteiro, 1 A do adaptador, 2 B): gradiente analitico x diferenca central na direcao
   de um vetor aleatorio (a direcao inteira da um sinal muito maior que um peso so, entao o arredondamento do float pesa
   pouco). Devolve 1 se falhou; *zero = 1 quando os dois lados deram nulo (a conferencia nao disse nada). */
static int g_gc_floor;         /* partes acima de 1% relativo que passaram so pelo piso absoluto */
/* tamanhos do passo das diferencas finitas, na ordem em que sao tentados. Os tres pequenos so servem ao que ainda nao fechou e tem
   sinal acima do piso absoluto (5e-4): no qwen4exp a raiz do portao dos n-gramas e as normas L2 de vetores curtos do DeltaNet
   tem curvatura alta demais para os dois primeiros. Um gradiente errado erra em todos */
static const double gc_steps[5] = { 1.0, 4.0, 0.3, 0.1, 0.03 };
static int gc_one(Model *m, TTab *tt, const int *toks, const uint8_t *mask, TAct *A, int i, int part, double *maxrel, int *zero) {
    const Config *c = &m->cfg;
    TPar *p = &tt->p[i];
    float *W = part == 0 ? p->w : part == 1 ? p->a : p->b;
    const float *G = part == 0 ? p->g : part == 1 ? p->ga : p->gb;
    const size_t n = part == 0 ? p->rows * p->cols : part == 1 ? (size_t)p->r * p->cols : p->rows * (size_t)p->r;
    float *u = xalloc(n, 4), *w0 = xalloc(n, 4);
    memcpy(w0, W, n * 4);
    double wn = 0, un = 0, gu = 0;
    for (size_t j = 0; j < n; j++) wn += (double)w0[j] * w0[j];
    for (size_t j = 0; j < n; j++) {
        const int used = part || i != tt->tok || (int)(j / p->cols) < c->vocab;
        u[j] = used ? (float)rand() / RAND_MAX - 0.5f : 0.0f;
        un += (double)u[j] * u[j];
    }
    const double hs0 = getenv("KATANA_GC_H") ? atof(getenv("KATANA_GC_H")) : 1.0;   /* escala do passo (para conferir a convergencia) */
    const double wl = 1e-3 * sqrt(wn);
    for (size_t j = 0; j < n; j++) gu += (double)G[j] * u[j];
    double nd[2] = {0, 0}, num = 0, rel = 1;
    /* dois tamanhos de passo (o segundo so se o primeiro nao fecha): o pequeno sofre com o ruido do float (na GPU as somas
       mudam de ordem), o grande com a curvatura; um gradiente errado erra nos dois */
    for (int tries = 0; tries < 5; tries++) {
        if (tries == 2 && fabs(num) < 5e-4 && fabs(gu) < 5e-4) break;
        const double hs = hs0 * gc_steps[tries], h = hs * (wl > 2e-2 ? wl : 2e-2) / sqrt(un);    /* passo com piso: tensor pequeno da sinal pequeno */
        for (int r = 0; r < 2; r++) {                     /* diferenca central com h e h/2 */
            const double hh = r ? h / 2 : h;
            for (size_t j = 0; j < n; j++) W[j] = w0[j] + (float)(hh * u[j]);
            tg.ver++;                                     /* o mestre mudou: a copia da GPU sobe de novo */
            const double lp = t_step(m, tt, toks, mask, A, 0, NULL);
            for (size_t j = 0; j < n; j++) W[j] = w0[j] - (float)(hh * u[j]);
            tg.ver++;
            const double lm = t_step(m, tt, toks, mask, A, 0, NULL);
            nd[r] = (lp - lm) / (2.0 * hh);
        }
        /* duas estimativas: diferenca central simples (menos ruido do float) e Richardson (sem o erro de curvatura de
           ordem h^2); vale a que chega mais perto. Um gradiente errado erra nas duas. */
        const double nr = (4.0 * nd[1] - nd[0]) / 3.0;
        num = fabs(nr - gu) < fabs(nd[0] - gu) ? nr : nd[0];
        rel = fabs(num - gu) / (fabs(num) + fabs(gu) + 1e-8);
        if (fabs(num - gu) <= 1e-2 * (fabs(num) + fabs(gu)) + 1e-4) break;
    }
    memcpy(W, w0, n * 4);
    tg.ver++;
    /* tolerancia: 1% relativo mais um piso absoluto de 1e-4 (o arredondamento do float domina nos gradientes pequenos) */
    const int bad = fabs(num - gu) > 1e-2 * (fabs(num) + fabs(gu)) + 1e-4;
    const char *vb = getenv("KATANA_GC_VERBOSE");               /* 1: as que passaram perto do limite; 2: todas */
    if (vb && (rel > 1e-2 || atoi(vb) > 1)) printf("  (%s) %s part %d: %.3g x %.3g\n", bad ? "fora" : "dentro da tolerancia", p->name, part, gu, num);
    if (rel > *maxrel) *maxrel = rel;
    if (!bad && rel > 1e-2) g_gc_floor++;
    if (bad) printf("  %s%s: analitico %.6g numerico %.6g (rel %.3g)\n", p->name, part == 1 ? " (A)" : part == 2 ? " (B)" : "", gu, num, rel);
    if (zero) *zero = fabs(gu) < 1e-9 && fabs(num) < 1e-9;
    free(u); free(w0);
    return bad;
}

/* ---- gradcheck amostrado (modelo real) ----
   Num modelo de verdade os tensores inteiros em float nao cabem (16 bytes por parametro). O que cabe: a parte 1 inteira
   (forward de treino x motor) e o gradiente de adaptadores de posto 3 e das normas numa amostra de camadas: a primeira, a
   do meio e a ultima de cada tipo (DeltaNet, atencao, atencao local, MoE, feed-forward denso), mais dois especialistas por
   camada MoE, os que o roteador mais escolhe nesta sequencia (os nao escolhidos tem gradiente nulo: nao provam nada). */
#define GC_NL 24
#define GC_NF 32          /* tensores de uma camada numa das duas listas do gc_fields, no maximo */
typedef struct { int n, l[GC_NL], sig[GC_NL], ex[GC_NL][2]; } GcSample;
static int gc_sig(const Model *m, const TTab *tt, int l) {
    return (tt->dqkv[l] >= 0) | (tt->q[l] >= 0) << 1 | (tt->rt[l] >= 0 && tt->ex0[l] >= 0) << 2 | (tt->gt[l] >= 0) << 3 | (m->layers[l].swa != 0) << 4 | (tt->pky[l] >= 0) << 5;
}
static void gc_kind(int sig, char *dst, size_t cap) {
    snprintf(dst, cap, "%s%s%s%s%s", sig & 32 ? "n-gramas + " : "", sig & 1 ? "deltanet" : "", sig & 2 ? (sig & 16 ? "atencao local" : "atencao") : "",
             sig & 4 ? " + moe" : "", sig & 8 ? " + ffn denso" : "");
}
static void gc_sample(const Model *m, const TTab *tt, GcSample *S) {
    const int L = m->cfg.n_layers;
    memset(S, 0, sizeof *S);
    for (int sg = 0; sg < 64; sg++) {
        int cnt = 0, k = 0;
        for (int l = 0; l < L; l++) cnt += gc_sig(m, tt, l) == sg;
        if (!cnt) continue;
        for (int l = 0; l < L; l++) {
            if (gc_sig(m, tt, l) != sg) continue;
            if ((k == 0 || k == cnt / 2 || k == cnt - 1) && S->n < GC_NL) { S->l[S->n] = l; S->sig[S->n] = sg; S->n++; }
            k++;
        }
    }
    for (int i = 1; i < S->n; i++) for (int j = i; j > 0 && S->l[j] < S->l[j - 1]; j--) {      /* em ordem de camada */
        const int a = S->l[j], b = S->sig[j]; S->l[j] = S->l[j - 1]; S->sig[j] = S->sig[j - 1]; S->l[j - 1] = a; S->sig[j - 1] = b;
    }
    for (int i = 0; i < S->n; i++) S->ex[i][0] = S->ex[i][1] = -1;
}
/* tensores de uma camada da amostra, fora os especialistas: which 0 = matrizes principais, 1 = normas e vetores */
static int gc_fields(const TTab *tt, int l, int which, int *out) {
    const int a[] = { tt->dqkv[l], tt->q[l], tt->k[l], tt->v[l], tt->o[l], tt->dout[l], tt->rt[l], tt->gt[l], tt->up[l], tt->dn[l],
                      tt->dz[l], tt->dal[l], tt->dbe[l], tt->sg[l], tt->su[l], tt->sd[l],
                      tt->ahd[l], tt->ahu[l], tt->ahi[l], tt->fhd[l], tt->fhu[l], tt->fhi[l], tt->pky[l], tt->pvl[l] };
    const int b[] = { tt->an[l], tt->fn[l], tt->qn[l], tt->kn[l], tt->dcv[l], tt->dsa[l], tt->ddt[l], tt->dsn[l], tt->sgv[l], tt->ews[l],
                      tt->gpan[l], tt->gpfn[l], tt->gp1[l], tt->gp2[l], tt->gpre2[l], tt->grsc[l], tt->ahn[l], tt->fhn[l], tt->pcv[l], tt->pnk[l], tt->pnq[l], tt->pnc[l] };
    const int *src = which ? b : a, ns = (int)(which ? sizeof b / sizeof b[0] : sizeof a / sizeof a[0]);
    int n = 0;
    for (int i = 0; i < ns; i++) if (src[i] >= 0) out[n++] = src[i];
    return n;
}
/* bytes que a conferencia de um parametro pede: adaptador de posto 3 (A, B e gradientes) ou vetor inteiro, mais a direcao e a copia */
static size_t gc_bytes(const TPar *p) {
    if (p->mat) return (size_t)3 * (p->rows + p->cols) * 4 * 2 + (size_t)3 * (p->rows > p->cols ? p->rows : p->cols) * 4 * 2;
    return p->rows * p->cols * 4 * 4;
}
static void gc_enable(TTab *tt, int i) {
    TPar *p = &tt->p[i];
    if (p->w || p->r) return;
    if (p->mat) {                                    /* adaptador de posto 3 com A e B aleatorios */
        p->r = 3; p->s = 2.0f / 3;
        p->a = xalloc(3 * p->cols, 4); p->b = xalloc(p->rows * 3, 4); p->ga = xalloc(3 * p->cols, 4); p->gb = xalloc(p->rows * 3, 4);
        for (size_t j = 0; j < 3 * p->cols; j++) p->a[j] = ((float)rand() / RAND_MAX - 0.5f) * 0.2f;
        for (size_t j = 0; j < p->rows * 3; j++) p->b[j] = ((float)rand() / RAND_MAX - 0.5f) * 0.2f;
    } else {                                         /* norma ou vetor: inteiro em float */
        const size_t n = p->rows * p->cols;
        p->w = xalloc(n, 4); p->g = xalloc(n, 4);
        memcpy(p->w, p->vec, n * 4);
    }
}
/* memoria que o modo amostrado pede alem do modelo mapeado (bytes): ativacoes, logits das duas contas, amostra e folga */
static uint64_t gc_sample_need(const Model *m, const TTab *tt, const GcSample *S, int T) {
    const Config *c = &m->cfg;
    TAct D;
    g_ta_dry = 1; tact_alloc(&D, c, T); g_ta_dry = 0;
    uint64_t need = g_ta_bytes + (uint64_t)T * c->vocab * 4 * 3 + ((uint64_t)256 << 20);
    int f[GC_NF];
    for (int s = 0; s < S->n; s++) {
        const int l = S->l[s];
        for (int w = 0; w < 2; w++) { const int n = gc_fields(tt, l, w, f); for (int i = 0; i < n; i++) need += gc_bytes(&tt->p[f[i]]); }
        if (S->sig[s] & 4) for (int part = 0; part < 3; part++) need += 2 * gc_bytes(&tt->p[tt->ex0[l] + part]);
    }
    return need + gc_bytes(&tt->p[tt->onorm]) + (tt->ohd >= 0 ? gc_bytes(&tt->p[tt->ohd]) + gc_bytes(&tt->p[tt->ohu]) : 0);
}
static int gc_sampled(Model *m, TTab *tt, const int *toks, const uint8_t *mask, TAct *A, int T, GcSample *S, double t0, int *nchecked, double *maxrel) {
    const int K = A->K, E = A->E;
    int last = -1;
    for (int t = 0; t + 1 < T; t++) if (mask[t]) last = t;
    const int Ts = last + 1;                         /* tokens que o t_step usa: o layout das ativacoes dentro dele */
    const double budget = getenv("KATANA_GC_SECONDS") ? atof(getenv("KATANA_GC_SECONDS")) : 1200.0;
    int f[GC_NF];
    /* 1. adaptadores e normas das camadas da amostra, fora os especialistas */
    for (int s = 0; s < S->n; s++) for (int w = 0; w < 2; w++) { const int n = gc_fields(tt, S->l[s], w, f); for (int i = 0; i < n; i++) gc_enable(tt, f[i]); }
    gc_enable(tt, tt->onorm);
    if (tt->ohd >= 0) { gc_enable(tt, tt->ohd); gc_enable(tt, tt->ohu); }
    /* 2. especialistas, de baixo para cima: a escolha do roteador da camada l so depende do que esta abaixo dela e da parte
          de atencao dela, que ja estao como vao ficar; ligar os especialistas de l so muda as camadas de cima */
    for (int s = 0; s < S->n; s++) {
        const int l = S->l[s];
        if (!(S->sig[s] & 4)) continue;
        A->fixsel = 0;
        t_step(m, tt, toks, mask, A, 0, NULL);
        int *cnt = xalloc(E, sizeof(int));
        const int *sel = A->sel + (size_t)l * Ts * K;
        for (int j = 0; j < Ts * K; j++) cnt[sel[j]]++;
        for (int k = 0; k < 2; k++) {
            int best = -1;
            for (int e = 0; e < E; e++) if (cnt[e] > 0 && (best < 0 || cnt[e] > cnt[best])) best = e;
            if (best < 0) break;
            S->ex[s][k] = best; cnt[best] = 0;
            for (int part = 0; part < 3; part++) gc_enable(tt, tt->ex0[l] + 3 * best + part);
        }
        free(cnt);
    }
    /* 3. ordem: uma volta por todas as camadas da amostra a cada posicao da lista (matrizes principais, primeiro especialista,
          normas, segundo especialista), para o corte por tempo deixar todas as camadas com alguma coisa conferida */
    int (*cand)[48] = xalloc(S->n, sizeof *cand), *nc = xalloc(S->n, sizeof(int)), *done = xalloc(S->n, sizeof(int)), *tot = xalloc(S->n, sizeof(int));
    for (int s = 0; s < S->n; s++) {
        const int l = S->l[s];
        int n = gc_fields(tt, l, 0, cand[s]);
        if (S->ex[s][0] >= 0) for (int part = 0; part < 3; part++) cand[s][n++] = tt->ex0[l] + 3 * S->ex[s][0] + part;
        n += gc_fields(tt, l, 1, cand[s] + n);
        if (S->ex[s][1] >= 0) for (int part = 0; part < 3; part++) cand[s][n++] = tt->ex0[l] + 3 * S->ex[s][1] + part;
        nc[s] = n;
    }
    t_clear_grads(tt);
    A->fixsel = 0;
    t_step(m, tt, toks, mask, A, 1, NULL);
    A->fixsel = 1;          /* MoE: as diferencas finitas usam os mesmos escolhidos (a derivada so existe com a escolha fixa) */
    int fails = 0, checked = 0, skipped = 0, nzero = 0, nad = 0, nvec = 0;
    double per = 0;
    for (int r = tt->ohd >= 0 ? -3 : -1; r < 48; r++) for (int s = 0; s < (r < 0 ? 1 : S->n); s++) {
        if (r >= 0 && r >= nc[s]) continue;
        const int i = r == -1 ? tt->onorm : r == -2 ? tt->ohd : r == -3 ? tt->ohu : cand[s][r];
        if (getenv("KATANA_GC_ONLY") && !strstr(tt->p[i].name, getenv("KATANA_GC_ONLY"))) continue;     /* so as partes com este trecho no nome */
        for (int part = 0; part < 3; part++) {
            const TPar *p = &tt->p[i];
            if (!(part == 0 ? p->w : part == 1 ? p->a : p->b)) continue;
            if (r >= 0) tot[s]++;
            if (now_sec() - t0 + per > budget) { skipped++; continue; }
            const double c0 = now_sec();
            int zero = 0;
            fails += gc_one(m, tt, toks, mask, A, i, part, maxrel, &zero);
            if (now_sec() - c0 > per) per = now_sec() - c0;
            checked++; nzero += zero;
            if (part) nad++; else nvec++;
            if (r >= 0) done[s]++;
        }
    }
    printf("gradientes (amostra): %d partes conferidas (%d matrizes A/B de adaptadores de posto 3, %d normas e vetores inteiros), maior erro relativo %.2e\n",
           checked, nad, nvec, *maxrel);
    for (int s = 0; s < S->n; s++) {
        char kd[64]; gc_kind(S->sig[s], kd, sizeof kd);
        printf("  camada %d (%s): %d de %d partes", S->l[s], kd, done[s], tot[s]);
        if (S->ex[s][0] >= 0) { printf("; especialistas %d", S->ex[s][0]); if (S->ex[s][1] >= 0) printf(" e %d", S->ex[s][1]); }
        printf("\n");
    }
    if (g_gc_floor) printf("  %d partes acima de 1%% relativo passaram pelo piso absoluto de 1e-4 (gradientes pequenos)\n", g_gc_floor);
    if (nzero) printf("  %d partes deram gradiente nulo dos dois lados (nao provam nada)\n", nzero);
    if (skipped) printf("  %d partes da amostra ficaram sem conferir: acabou o tempo (KATANA_GC_SECONDS=%.0f)\n", skipped, budget);
    for (int i = 0; i < tt->n; i++) {                /* solta a amostra */
        TPar *p = &tt->p[i];
        if (p->r) { free(p->a); free(p->b); free(p->ga); free(p->gb); p->a = p->b = p->ga = p->gb = NULL; p->r = 0; }
        if (p->w) { free(p->w); free(p->g); p->w = p->g = NULL; }
    }
    free(cand); free(nc); free(done); free(tot);
    *nchecked = checked;
    return fails;
}

/* estado do motor depois de cada camada, guardado pela parte 1 do gradcheck (layer_tap) */
static float *gc_tap_x; static int gc_tap_T, gc_tap_d;
static void gc_tap(int l, int pos, const float *x) { if (gc_tap_x && pos < gc_tap_T) memcpy(gc_tap_x + ((size_t)l * gc_tap_T + pos) * gc_tap_d, x, (size_t)gc_tap_d * 4); }
static int train_gradcheck(Model *m, int T) {
    const Config *c = &m->cfg;
    const double gc_t0 = now_sec();
    TTab tt = {0};
    const char *err = tt_build(m, &tt);
    if (err) { fprintf(stderr, "%s\n", err); return 1; }
    if (T > c->ctx) T = c->ctx;
    /* a conferencia completa treina todos os tensores inteiros em float (peso, gradiente e dois momentos: 16 bytes por
       parametro): so cabe nos modelos minusculos de teste. Quando nao cabe, roda o modo amostrado (gc_sampled), e recusa
       se nem ele couber. A conta e feita antes de alocar. KATANA_GC_SAMPLE=1 pede o modo amostrado num modelo pequeno. */
    int sampled = getenv("KATANA_GC_SAMPLE") && atoi(getenv("KATANA_GC_SAMPLE"));
    GcSample S;
    {
        size_t np = 0;
        for (int i = 0; i < tt.n; i++) np += tt.p[i].rows * tt.p[i].cols;
        const uint64_t need = (uint64_t)np * 16, avail = ram_avail();
        if (avail && need > avail / 10 * 8) sampled = 1;
        if (sampled) {
            gc_sample(m, &tt, &S);
            const uint64_t ns = gc_sample_need(m, &tt, &S, T);
            printf("gradcheck amostrado: a conferencia completa pede %.1f GB (todos os tensores inteiros em float) e ha %.1f GB livres; "
                   "a amostrada pede %.0f MB alem do modelo mapeado\n", need / 1e9, avail / 1e9, ns / 1048576.0);
            if (avail && ns > avail / 10 * 8) {
                fprintf(stderr, "gradcheck: nem a conferencia amostrada cabe (%.0f MB para %.0f MB livres); use uma sequencia menor ou o modelo "
                        "minusculo de teste (tools/tinymodel, tools/traintest/run.sh)\n", ns / 1048576.0, avail / 1048576.0);
                return 1;
            }
            fflush(stdout);
        }
    }
    srand(7);
    int *toks = xalloc(T, sizeof(int));
    for (int t = 0; t < T; t++) toks[t] = rand() % c->vocab;
    uint8_t *mask = xalloc(T, 1);
    for (int t = 0; t < T; t++) mask[t] = (t % 3) != 0;
    TAct A; tact_alloc(&A, c, T);
    /* 1. o forward de treino tem que dar os mesmos logits que o motor, em todas as posicoes */
    t_forward(m, &tt, toks, &A);
    float *lg = xalloc((size_t)T * c->vocab, 4);
    t_logits(m, &tt, A.xnf, T, lg);
    double worst = 0, lmax = 0; int agree = 0;
    /* referencia do motor em float (produtos sem quantizar a entrada, CPU, cache K/V em float): compara conta com conta.
       No gemma4 o estado depois de cada camada tambem e comparado (a primeira camada que se afasta aponta a causa). */
    const int gc_fc = gpu.force_cpu;
    gpu.force_cpu = 1; cpu_exact = 1;
    uint16_t *gc_kh = m->kh, *gc_vh = m->vh; uint8_t *gc_kq = m->kq8, *gc_vq = m->vq8; float *gc_k2 = NULL, *gc_v2 = NULL;
    if (!m->kcache) {
        size_t nk = 0;
        if (c->g4) for (int l = 0; l < c->n_layers; l++) nk += (size_t)m->layers[l].kv_cap * m->layers[l].nkv_l * m->layers[l].hd_l;
        else { size_t na = 0; for (int l = 0; l < c->n_layers; l++) na += !m->layers[l].lin; nk = (na ? na : 1) * c->ctx * (size_t)c->n_kv * c->hd; }
        gc_k2 = xalloc(nk, 4); gc_v2 = xalloc(nk, 4);
        m->kcache = gc_k2; m->vcache = gc_v2; m->kh = m->vh = NULL; m->kq8 = m->vq8 = NULL;
    }
    if (c->g4) { gc_tap_T = T; gc_tap_d = c->dim; gc_tap_x = xalloc((size_t)c->n_layers * T * c->dim, 4); layer_tap = gc_tap; }
    for (int t = 0; t < T; t++) {
        const float *ref = forward(m, toks[t], t, 1);
        int br = 0, bt = 0;
        for (int i = 0; i < c->vocab; i++) {
            const double dd = fabs((double)ref[i] - lg[(size_t)t * c->vocab + i]); if (dd > worst) worst = dd;
            if (fabs((double)ref[i]) > lmax) lmax = fabs((double)ref[i]);
            if (ref[i] > ref[br]) br = i;
            if (lg[(size_t)t * c->vocab + i] > lg[(size_t)t * c->vocab + bt]) bt = i;
        }
        agree += br == bt;
    }
    layer_tap = NULL; cpu_exact = 0; gpu.force_cpu = gc_fc;
    if (gc_k2) { free(gc_k2); free(gc_v2); m->kcache = NULL; m->vcache = NULL; m->kh = gc_kh; m->vh = gc_vh; m->kq8 = gc_kq; m->vq8 = gc_vq; }
    if (gc_tap_x) {                                   /* erro por camada: max |motor - treino| / max |motor| */
        printf("estado depois de cada camada, motor x treino (erro relativo ao maior valor):");
        for (int l = 0; l < c->n_layers; l++) {
            const float *tr = l + 1 < c->n_layers ? A.x + (size_t)(l + 1) * T * c->dim : A.xf, *en = gc_tap_x + (size_t)l * T * c->dim;
            double dm = 0, xm = 0;
            for (size_t i = 0; i < (size_t)T * c->dim; i++) { const double dd = fabs((double)tr[i] - en[i]); if (dd > dm) dm = dd; if (fabs(en[i]) > xm) xm = fabs(en[i]); }
            printf(" %d:%.1e", l, xm > 0 ? dm / xm : dm);
        }
        printf("\n");
        free(gc_tap_x); gc_tap_x = NULL;
    }
    printf("forward de treino x motor: maior diferenca nos logits %.2e (%d posicoes; maior logit em modulo %.1f; mesmo token mais provavel em %d de %d)\n",
           worst, T, lmax, agree, T);
    /* limite da parte 1: 1e-3 absoluto. No modo amostrado (modelo real: dezenas de camadas, estado residual de centenas, as
       duas contas em float somam em ordens diferentes) o limite e relativo, 1e-3 do maior logit. O motor roda aqui em float
       (cpu_exact, cache em float): sem isso a entrada quantizada dos produtos e o cache fp16 davam ate 1 logit de diferenca
       no Gemma 4 26B-A4B. O token mais provavel nao entra no criterio: com a diferenca dentro do limite ele so troca num
       empate (margem menor que 2x o limite). */
    const double lim = sampled && lmax > 1.0 ? 1e-3 * lmax : 1e-3;
    int fails = worst > lim;
    if (sampled) printf("  limite desta parte: %.2e (1e-3 do maior logit): %s\n", lim, fails ? "FALHOU" : "ok");
    fflush(stdout);
    if (sampled) {
        double maxrel = 0; int checked = 0;
        fails += gc_sampled(m, &tt, toks, mask, &A, T, &S, gc_t0, &checked, &maxrel);
        printf("conferido: forward de treino x motor em %d posicoes (todas as %d camadas); gradiente de adaptadores de posto 3 e de normas em %d de %d camadas, "
               "com os especialistas mais escolhidos (%d partes)\n", T, c->n_layers, S.n, c->n_layers, checked);
        printf("nao conferido: tensores inteiros em float (matrizes), embedding e matriz de saida, as outras %d camadas, os outros especialistas, "
               "os metodos de ajuste fino (neftune, dropout, suavizacao, ancora KL, DoRA)\n", c->n_layers - S.n);
        printf(fails ? "gradcheck: FALHOU (amostrado, %.0f s)\n" : "gradcheck: ok (amostrado, %.0f s)\n", now_sec() - gc_t0);
        tact_free(&A); free(lg); free(toks); free(mask);
        return fails != 0;
    }
    /* 2. gradiente analitico x diferenca central na direcao de um vetor aleatorio, tensor por tensor */
    tt_select(&tt, "all");
    double maxrel = 0;
    int checked = 0;
    for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) {        /* segunda volta: adaptadores de posto 3 nas matrizes, com B aleatorio */
        for (int i = 0; i < tt.n; i++) { TPar *p = &tt.p[i]; if (p->mat && i != tt.tok) { free(p->w); free(p->g); free(p->m1); free(p->m2); p->w = p->g = p->m1 = p->m2 = NULL; } }
        /* normas e embedding seguem inteiros */
        for (int i = 0; i < tt.n; i++) {
            TPar *p = &tt.p[i];
            if (!p->mat || i == tt.tok) continue;
            p->r = 3; p->s = 2.0f / 3;
            p->a = xalloc(3 * p->cols, 4); p->b = xalloc(p->rows * 3, 4); p->ga = xalloc(3 * p->cols, 4); p->gb = xalloc(p->rows * 3, 4);
            for (size_t j = 0; j < 3 * p->cols; j++) p->a[j] = ((float)rand() / RAND_MAX - 0.5f) * 0.2f;
            for (size_t j = 0; j < p->rows * 3; j++) p->b[j] = ((float)rand() / RAND_MAX - 0.5f) * 0.2f;
        }
    }
    t_clear_grads(&tt);
    A.fixsel = 0;
    t_step(m, &tt, toks, mask, &A, 1, NULL);
    A.fixsel = 1;          /* MoE: as diferencas finitas usam os mesmos escolhidos (a derivada so existe com a escolha fixa) */
    for (int i = 0; i < tt.n; i++) for (int part = 0; part < 3; part++) {
        const TPar *p = &tt.p[i];
        if (!(part == 0 ? p->w : part == 1 ? p->a : p->b)) continue;
        fails += gc_one(m, &tt, toks, mask, &A, i, part, &maxrel, NULL);
        checked++;
    }
    }
    printf("gradientes: %d conferidos (tensores inteiros e adaptadores A/B, derivada direcional), maior erro relativo %.2e\n", checked, maxrel);
    fails += tm_gradcheck(m, T);                       /* metodos de ajuste fino que mudam o gradiente (train_methods.c) */
    printf(fails ? "gradcheck: FALHOU\n" : "gradcheck: ok\n");
    tact_free(&A); free(lg); free(toks); free(mask);
    return fails != 0;
}

/* texto para dentro de uma string JSON (caminhos no resumo) */
static void js_escape_to(char *dst, size_t cap, const char *src) {
    size_t n = 0;
    for (; *src && n + 7 < cap; src++) {
        const unsigned char ch = (unsigned char)*src;
        if (ch == '"' || ch == '\\') { dst[n++] = '\\'; dst[n++] = (char)ch; }
        else if (ch < 32) n += (size_t)snprintf(dst + n, cap - n, "\\u%04x", ch);
        else dst[n++] = (char)ch;
    }
    dst[n] = 0;
}

/* lista de janelas */
typedef struct { TEx *w; int n, cap; } TSet;
/* janelas: modo fixo (padrao, corta da frente a cada seq-1 tokens) ou denso (--window dense): o exemplo termina no
   ultimo alvo (o que vem depois nao ensina nada), as janelas se contam de tras para a frente e cada uma comeca
   g_win_ctx tokens antes do primeiro alvo que ela possui (o resto da frente e contexto que nenhum alvo usa);
   --win-min N derruba janelas com menos de N alvos. Cada alvo pertence a uma janela so, nos dois modos. */
static int g_win_dense, g_win_ctx = 64, g_win_min;
/* modo request (--window request): toda janela comeca pelo prompt de sistema e leva o pedido do usuario que rege os seus alvos
   (o ultimo pedido antes deles), como o contexto que o agente manda em producao. Se a conversa inteira cabe, a janela e ela;
   senao a janela e sistema + pedido + o trecho mais recente (o meio sai, como na compactacao do agente), e cada alvo tem pelo
   menos g_win_ctx tokens do trecho antes dele. Alvos cujo sistema + pedido nao cabem na janela sao descartados e contados. */
static int g_win_req;
static const void *g_ws_for;      /* conjunto que entra nas estatisticas */
static struct { long ex, toks, after_last, win, wtoks, tgt, tgt_all, nowin, nowin_toks, lowd, lowd_toks, dropped, dropped_tgt, dropped_toks, h[6];
                long cov_tgt, cov_req, cov_sys, cov_both, noreq_ex, stitched, req_drop; } g_ws;
/* pedido que rege o alvo t: o ultimo que comeca antes dele. 0 = a conversa nao tem pedido marcado antes de t */
static int tset_req_of(const TEx *e, int t, int *ra, int *rb) {
    int hit = 0;
    for (int k = 0; k < e->nreq; k++) if (e->req[2 * k] <= t) { *ra = e->req[2 * k]; *rb = e->req[2 * k + 1]; hit = 1; }
    return hit;
}
/* cobertura de uma janela contigua [s0, s0+len): quantos alvos dela veem o seu pedido inteiro e o prompt de sistema */
static void tset_cover(const TEx *e, int s0, int len) {
    for (int t = s0; t + 1 < s0 + len; t++) {
        if (!e->mask[t]) continue;
        int ra = 0, rb = 0;
        const int has = tset_req_of(e, t, &ra, &rb), sr = has && ra >= s0, ss = s0 == 0;
        g_ws.cov_tgt++; g_ws.cov_req += sr; g_ws.cov_sys += ss; g_ws.cov_both += sr && ss;
    }
}
static void tset_emit(TSet *S, const TEx *e, int s0, int len) {
    if (S->n == S->cap) { S->cap = S->cap * 2 + 16; S->w = realloc(S->w, sizeof(TEx) * (size_t)S->cap); }
    TEx *w = &S->w[S->n++];
    memset(w, 0, sizeof *w);
    w->src = e->src;
    for (int t = 0; t < len; t++) ids_push(&w->ids, e->ids.ids[s0 + t]);
    w->mask = xalloc((size_t)len, 1); memcpy(w->mask, e->mask + s0, (size_t)len);
    w->mask[len - 1] = 0;
}
/* janela costurada: ate 3 trechos [a, b) do exemplo, em ordem; so os alvos t >= own0 do ultimo trecho contam */
static void tset_emit_parts(TSet *S, const TEx *e, const int (*pt)[2], int np, int own0, int st) {
    if (S->n == S->cap) { S->cap = S->cap * 2 + 16; S->w = realloc(S->w, sizeof(TEx) * (size_t)S->cap); }
    TEx *w = &S->w[S->n++];
    memset(w, 0, sizeof *w);
    w->src = e->src;
    int len = 0; for (int i = 0; i < np; i++) len += pt[i][1] - pt[i][0];
    w->mask = xalloc((size_t)len + 1, 1);
    int o = 0, cnt = 0;
    for (int i = 0; i < np; i++) for (int t = pt[i][0]; t < pt[i][1]; t++) {
        ids_push(&w->ids, e->ids.ids[t]);
        w->mask[o] = i == np - 1 && t >= own0 && t + 1 < pt[i][1] ? e->mask[t] : 0;      /* o token seguinte do alvo tem de ser o seguinte na janela */
        cnt += w->mask[o]; o++;
    }
    if (st) {
        g_ws.win++; g_ws.wtoks += len; g_ws.tgt += cnt; g_ws.stitched += np == 3;
        g_ws.cov_tgt += cnt; g_ws.cov_req += cnt; g_ws.cov_sys += cnt; g_ws.cov_both += cnt;
        const double d = len ? (double)cnt / len : 0;
        g_ws.h[d < 0.05 ? 0 : d < 0.1 ? 1 : d < 0.2 ? 2 : d < 0.4 ? 3 : d < 0.7 ? 4 : 5]++;
        if (d < 0.05) { g_ws.lowd++; g_ws.lowd_toks += len; }
    }
}
static void tset_add_req(TSet *S, const TEx *e, int seq) {
    /* janela pequena demais para o prompt de sistema com contexto util (modelo de contexto curto): o exemplo e cortado so pelo
       trecho recente, sem cabeca, e entra na conta dos exemplos sem pedido marcado. O contexto minimo encolhe com a janela */
    const int ctx = g_win_ctx < seq / 8 ? g_win_ctx : seq / 8;
    const int fits = e->sys_end + 2 * ctx + 32 <= seq;
    const int st = S == g_ws_for, H = fits ? e->sys_end : 0;
    int last = -1, nt = 0;
    for (int t = 0; t + 1 < e->ids.n; t++) if (e->mask[t]) { last = t; nt++; }
    if (st) { g_ws.ex++; g_ws.toks += e->ids.n; g_ws.tgt_all += nt; g_ws.after_last += last >= 0 ? e->ids.n - (last + 2) : e->ids.n; g_ws.noreq_ex += !e->nreq || !fits; }
    int cur = last + 2;                                  /* fim (exclusivo) da proxima janela; os alvos dela sao t <= cur - 2 */
    while (cur >= 2) {
        int lt = -1;
        for (int t = cur - 2; t >= 0; t--) if (e->mask[t]) { lt = t; break; }
        if (lt < 0) break;
        cur = lt + 2;
        if (cur <= seq) { const int pt[1][2] = {{0, cur}}; tset_emit_parts(S, e, pt, 1, 0, st); break; }      /* a conversa ate aqui cabe inteira */
        int ra = H, rb = H;
        if (!fits || !tset_req_of(e, lt, &ra, &rb) || ra < H) ra = rb = H;
        const int room = seq - H;
        if (cur - ra <= room) {                          /* do pedido ate o alvo cabe: sistema + o trecho contiguo mais longo que termina no alvo */
            int s0 = cur - room; if (s0 < H) s0 = H;
            const int pt[2][2] = {{0, H}, {s0, cur}};
            tset_emit_parts(S, e, pt, 2, ra, st);
            cur = ra + 1;
            continue;
        }
        const int tail = room - (rb - ra);               /* sistema + pedido + trecho mais recente */
        if (tail < 2 * ctx || tail < 16) {      /* o pedido nao cabe com contexto util: os alvos dele ficam de fora */
            long nd = 0; for (int t = rb; t <= lt; t++) nd += e->mask[t];
            if (st) { g_ws.req_drop += nd; g_ws.dropped_tgt += nd; g_ws.dropped++; }
            cur = ra + 1;
            continue;
        }
        const int s0 = cur - tail;
        int fo = -1;
        for (int t = s0 + ctx; t <= lt; t++) if (e->mask[t]) { fo = t; break; }
        if (fo < 0) fo = lt;
        const int pt[3][2] = {{0, H}, {ra, rb}, {s0, cur}};
        tset_emit_parts(S, e, pt, 3, fo, st);
        cur = fo + 1;
    }
}
static void tset_add(TSet *S, const TEx *e, int seq) {
    if (g_win_req) { tset_add_req(S, e, seq); return; }
    const int st = S == g_ws_for;
    int last = -1, nt = 0;
    for (int t = 0; t + 1 < e->ids.n; t++) if (e->mask[t]) { last = t; nt++; }
    if (st) { g_ws.ex++; g_ws.toks += e->ids.n; g_ws.tgt_all += nt; g_ws.after_last += last >= 0 ? e->ids.n - (last + 2) : e->ids.n; g_ws.noreq_ex += !e->nreq; }
    if (last < 0) return;
    const int endx = g_win_dense ? last + 2 : e->ids.n;     /* ate onde o exemplo conta */
    int cur = g_win_dense ? endx : 0;                        /* denso: fim (exclusivo) da proxima janela; fixo: inicio */
    for (int done = 0; !done; ) {
        int s0, len;
        if (g_win_dense) { s0 = cur - seq < 0 ? 0 : cur - seq; len = cur - s0; done = s0 == 0; cur = s0 + 1; }
        else { s0 = cur; len = e->ids.n - s0 < seq ? e->ids.n - s0 : seq; done = s0 + len >= e->ids.n; cur += seq - 1; }
        int cnt = 0, ft = -1;                                /* alvos que esta janela possui: t em [s0, s0+len-2] */
        for (int t = s0; t + 1 < s0 + len; t++) if (e->mask[t]) { cnt++; if (ft < 0) ft = t; }
        if (len < 2 || !cnt) { if (st && len >= 2) { g_ws.nowin++; g_ws.nowin_toks += len; } continue; }
        if (g_win_dense) { const int s2 = ft - g_win_ctx > s0 ? ft - g_win_ctx : s0; len -= s2 - s0; s0 = s2; }
        if (cnt < g_win_min) { if (st) { g_ws.dropped++; g_ws.dropped_tgt += cnt; g_ws.dropped_toks += len; } continue; }
        if (st) {
            g_ws.win++; g_ws.wtoks += len; g_ws.tgt += cnt;
            const double d = (double)cnt / len;
            g_ws.h[d < 0.05 ? 0 : d < 0.1 ? 1 : d < 0.2 ? 2 : d < 0.4 ? 3 : d < 0.7 ? 4 : 5]++;
            if (d < 0.05) { g_ws.lowd++; g_ws.lowd_toks += len; }
            if (e->nreq) tset_cover(e, s0, len);
        }
        tset_emit(S, e, s0, len);
    }
}
static void tset_stats_print(void) {
    const double nw = g_ws.win ? (double)g_ws.win : 1;
    printf("janelas (%s%s): %ld exemplos, %ld tokens, %ld alvos; %ld janelas, %ld tokens, %ld alvos (%.1f alvos e %.1f tokens por janela, densidade %.1f%%)\n",
           g_win_req ? "pedido" : g_win_dense ? "denso" : "fixo", g_win_min ? ", com --win-min" : "", g_ws.ex, g_ws.toks, g_ws.tgt_all, g_ws.win, g_ws.wtoks, g_ws.tgt,
           g_ws.tgt / nw, g_ws.wtoks / nw, g_ws.wtoks ? 100.0 * g_ws.tgt / g_ws.wtoks : 0.0);
    printf("  tokens depois do ultimo alvo: %ld (%.1f%% dos tokens dos exemplos); janelas sem alvo: %ld (%ld tokens); janelas com densidade < 5%%: %ld (%ld tokens)\n",
           g_ws.after_last, g_ws.toks ? 100.0 * g_ws.after_last / g_ws.toks : 0.0, g_ws.nowin, g_ws.nowin_toks, g_ws.lowd, g_ws.lowd_toks);
    if (g_ws.dropped && !g_win_req) printf("  --win-min %d derrubou %ld janelas (%ld alvos, %.1f%% dos alvos; %ld tokens)\n", g_win_min, g_ws.dropped, g_ws.dropped_tgt,
           g_ws.tgt_all ? 100.0 * g_ws.dropped_tgt / g_ws.tgt_all : 0.0, g_ws.dropped_toks);
    printf("  densidade de alvos por janela: <5%% %ld, <10%% %ld, <20%% %ld, <40%% %ld, <70%% %ld, >=70%% %ld\n", g_ws.h[0], g_ws.h[1], g_ws.h[2], g_ws.h[3], g_ws.h[4], g_ws.h[5]);
    if (g_ws.cov_tgt) printf("  cobertura: %.1f%% dos alvos treinados veem o pedido do usuario na janela, %.1f%% o prompt de sistema, %.1f%% os dois (%ld alvos com pedido marcado)\n",
           100.0 * g_ws.cov_req / g_ws.cov_tgt, 100.0 * g_ws.cov_sys / g_ws.cov_tgt, 100.0 * g_ws.cov_both / g_ws.cov_tgt, g_ws.cov_tgt);
    if (g_win_req) printf("  janelas costuradas (sistema + pedido + trecho recente): %ld; alvos descartados porque sistema + pedido nao cabem: %ld (%.1f%%)\n",
           g_ws.stitched, g_ws.req_drop, g_ws.tgt_all ? 100.0 * g_ws.req_drop / g_ws.tgt_all : 0.0);
    if (g_ws.noreq_ex) printf("  exemplos sem pedido marcado (dados sem req_spans): %ld\n", g_ws.noreq_ex);
}
/* le um JSONL; cada linha vai para a validacao com probabilidade vf (a conversa inteira, para nao vazar) */
static int tset_load(const Model *m, const char *path, int seq, TSet *tr, TSet *va, double vf, unsigned seed, int *nlines, int *nval) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "nao abriu %s\n", path); return 0; }
    size_t lc = 1 << 20; char *line = xalloc(lc, 1);
    uint64_t rs = seed * 2654435761ull + 12345;
    int nl = 0, nv = 0;
    for (;;) {
        size_t n = 0; int ch;
        while ((ch = fgetc(f)) != EOF && ch != '\n') { if (n + 2 >= lc) { lc *= 2; line = realloc(line, lc); } line[n++] = (char)ch; }
        line[n] = 0;
        if (n) {
            TEx e;
            rs = rs * 6364136223846793005ull + 1442695040888963407ull;
            const double u = (double)(rs >> 11) / 9007199254740992.0;
            if (t_load_line(m, line, &e)) {
                e.src = t_src_of(line);
                const int to_val = va && u < vf;
                tset_add(to_val ? va : tr, &e, seq);
                nv += to_val;
                free(e.ids.ids); free(e.mask); free(e.req);
                nl++;
            }
        }
        if (ch == EOF) break;
    }
    fclose(f); free(line);
    if (nlines) *nlines = nl - nv;
    if (nval) *nval = nv;
    return 1;
}
static int tset_lines(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int n = 0, ch, prev = '\n';
    while ((ch = fgetc(f)) != EOF) { if (ch == '\n' && prev != '\n') n++; prev = ch; }
    if (prev != '\n') n++;
    fclose(f);
    return n;
}
/* perda media (ponderada pelos alvos) num conjunto, sem passo para tras */
static double tset_loss(Model *m, TTab *tt, TAct *A, const TSet *S, int seq, int *ntgt) {
    double sum = 0; int cnt = 0;
    for (int i = 0; i < S->n; i++) {
        A->T = S->w[i].ids.n;
        int N = 0;
        const double l = t_step(m, tt, S->w[i].ids.ids, S->w[i].mask, A, 0, &N);
        if (N) { sum += l * N; cnt += N; }
    }
    A->T = seq;
    if (ntgt) *ntgt = cnt;
    return cnt ? sum / cnt : 0.0;
}

#include "app/train_methods.c"      /* metodos de ajuste fino e diagnostico do treino (opcoes, desligadas por padrao) */
static int t_ntgt(const TEx *e) { int n = 0; for (int t = 0; t + 1 < e->ids.n; t++) n += e->mask[t] != 0; return n; }

/* --probe N: passo para tras em N janelas (espalhadas pelo conjunto), sem atualizar nada, e imprime a norma do gradiente
   por tensor (adaptador: B, que e o que tem gradiente com B = 0, e A) e somada por projecao e por camada. Devolve as
   normas por tensor em nrm[i] (adaptador: so B) para --probe-top. */
static void t_probe(Model *m, TTab *tt, TAct *A, const TEx *ex, int nex, int np, int seq, double *nrm) {
    t_clear_grads(tt);
    if (np > nex) np = nex;
    for (int i = 0; i < np; i++) {
        const TEx *e = &ex[(long)i * nex / np];
        A->T = e->ids.n; t_gscale = 1.0f / np;
        int n1 = 0; t_step(m, tt, e->ids.ids, e->mask, A, 1, &n1);
    }
    t_gscale = 1.0f; A->T = seq;
    double kn[64] = {0}; char kname[64][48]; int nk = 0; double ln[256] = {0}; int nl = 0; double tot = 0;
    for (int i = 0; i < tt->n; i++) {
        const TPar *p = &tt->p[i];
        nrm[i] = 0;
        if (!p->r && !p->w) continue;
        double gb = 0, ga = 0;
        if (p->r) { for (size_t j = 0; j < p->rows * (size_t)p->r; j++) gb += (double)p->gb[j] * p->gb[j]; for (size_t j = 0; j < (size_t)p->r * p->cols; j++) ga += (double)p->ga[j] * p->ga[j]; }
        else for (size_t j = 0; j < p->rows * p->cols; j++) gb += (double)p->g[j] * p->g[j];
        nrm[i] = sqrt(gb); tot += gb;
        printf("  %-40s |g%s| %.4e%s  (%zu pesos)\n", p->name, p->r ? "B" : "", sqrt(gb), p->r ? "" : " (inteiro)", p->r ? (size_t)p->r * (p->rows + p->cols) : p->rows * p->cols);
        (void)ga;
        int L = -1; const char *kind = p->name;
        if (!strncmp(p->name, "blk.", 4)) { L = atoi(p->name + 4); const char *d = strchr(p->name + 4, '.'); kind = d ? d + 1 : p->name; }
        if (L >= 0 && L < 256) { ln[L] += gb; if (L + 1 > nl) nl = L + 1; }
        int k = 0; while (k < nk && strcmp(kname[k], kind)) k++;
        if (k == nk && nk < 64) { snprintf(kname[nk], 48, "%s", kind); nk++; }
        if (k < 64) kn[k] += gb;
    }
    printf("sonda: %d janelas; |grad| total (B e tensores inteiros) %.4e\npor projecao (parte do gradiente ao quadrado):\n", np, sqrt(tot));
    for (int k = 0; k < nk; k++) printf("  %-34s %5.1f%%\n", kname[k], tot > 0 ? 100.0 * kn[k] / tot : 0.0);
    printf("por camada:");
    for (int l = 0; l < nl; l++) printf(" %d:%.1f%%", l, tot > 0 ? 100.0 * ln[l] / tot : 0.0);
    printf("\n");
    t_clear_grads(tt);
}

/* desliga o treino de um tensor (usado depois da sonda para ficar so com os de maior gradiente) */
static void t_untrain(TPar *p) {
    tm_untrain(p);
    if (p->r) { free(p->a); free(p->b); free(p->ga); free(p->gb); free(p->ma1); free(p->ma2); free(p->mb1); free(p->mb2); p->a = p->b = p->ga = p->gb = p->ma1 = p->ma2 = p->mb1 = p->mb2 = NULL; p->r = 0; }
    else if (p->w) { free(p->w); free(p->g); free(p->m1); free(p->m2); p->w = p->g = p->m1 = p->m2 = NULL; }
}
static int t_dcmp(const void *a, const void *b) { const double x = *(const double *)a, y = *(const double *)b; return x < y ? 1 : x > y ? -1 : 0; }

/* katana train <modelo> <dados.jsonl> [--out f.kspec] [--train padroes] [--steps N] [--lr X] [--seq T] [--wd X] [--seed N] */
static int train_main(Model *m, const char *model_path, int argc, char **argv) {
    const Config *c = &m->cfg;
    if (argc >= 1 && !strcmp(argv[0], "--compare")) return tm_compare_main(m, argc - 1, argv + 1);     /* katana train <modelo> --compare a.kspec ... */
    const char *data = argv[0], *pats = "all";
    char out[1100]; snprintf(out, sizeof out, "%s.kspec", model_path);
    int steps = 200, seq = 256, every = 10, rank = 0, hot = 0, pats_set = 0, plan = 0; float lr = 1e-3f, wd = 0.0f, clip = 1.0f, alpha = 0; unsigned seed = 1;
    int batch = 1, eval = 0, patience = 0, cosine = 1, warm = -1, final = 1; double vfrac = -1; const char *vdata = NULL, *logp = NULL;
    const char *mix = NULL, *resume = NULL;
    int wtgt = 0, probe = 0, vmax = 0, optstate = -1, resopt = 1, rs = 0, ckpt = 0; long btgt = 0; double probe_top = 0, minrel = 0; float init_a = 1.0f;
    for (int i = 1; i < argc; i += 2) {
        if (tm_flag(argv[i])) { i--; continue; }                       /* --allow-worse, --dora, --pissa */
        if (i + 1 >= argc) break;
        const char *k = argv[i], *v = argv[i + 1];
        if (!strcmp(k, "--out")) snprintf(out, sizeof out, "%s", v);
        else if (!strcmp(k, "--train")) { pats = v; pats_set = 1; }
        else if (!strcmp(k, "--experts")) hot = atoi(v);
        else if (!strcmp(k, "--plan")) plan = atoi(v);
        else if (!strcmp(k, "--steps")) steps = atoi(v);
        else if (!strcmp(k, "--lr")) lr = (float)atof(v);
        else if (!strcmp(k, "--seq")) seq = atoi(v);
        else if (!strcmp(k, "--wd")) wd = (float)atof(v);
        else if (!strcmp(k, "--clip")) clip = (float)atof(v);
        else if (!strcmp(k, "--seed")) seed = (unsigned)atoi(v);
        else if (!strcmp(k, "--every")) every = atoi(v);
        else if (!strcmp(k, "--rank")) rank = atoi(v);
        else if (!strcmp(k, "--alpha")) alpha = (float)atof(v);
        else if (!strcmp(k, "--batch")) batch = atoi(v);
        else if (!strcmp(k, "--val")) vfrac = atof(v);
        else if (!strcmp(k, "--val-data")) vdata = v;
        else if (!strcmp(k, "--eval")) eval = atoi(v);
        else if (!strcmp(k, "--patience")) patience = atoi(v);
        else if (!strcmp(k, "--sched")) { if (!strcmp(v, "const")) cosine = 0; else if (!strcmp(v, "cos")) cosine = 1; else { fprintf(stderr, "--sched: cos ou const\n"); return 1; } }
        else if (!strcmp(k, "--warmup")) warm = atoi(v);
        else if (!strcmp(k, "--log")) logp = v;
        else if (!strcmp(k, "--final")) final = atoi(v);
        else if (!strcmp(k, "--mix")) mix = v;
        else if (!strcmp(k, "--resume")) resume = v;
        else if (!strcmp(k, "--window")) { g_win_dense = g_win_req = 0; if (!strcmp(v, "dense")) g_win_dense = 1; else if (!strcmp(v, "request")) g_win_req = 1; else if (strcmp(v, "fixed")) { fprintf(stderr, "--window: fixed, dense ou request\n"); return 1; } }
        else if (!strcmp(k, "--ckpt")) ckpt = atoi(v);
        else if (!strcmp(k, "--win-ctx")) g_win_ctx = atoi(v);
        else if (!strcmp(k, "--win-min")) g_win_min = atoi(v);
        else if (!strcmp(k, "--lr-b")) g_lr_b = (float)atof(v);
        else if (!strcmp(k, "--rs")) rs = atoi(v);
        else if (!strcmp(k, "--init-a")) init_a = (float)atof(v);
        else if (!strcmp(k, "--weight")) { if (!strcmp(v, "tgt")) wtgt = 1; else if (!strcmp(v, "window")) wtgt = 0; else { fprintf(stderr, "--weight: window ou tgt\n"); return 1; } }
        else if (!strcmp(k, "--batch-tgt")) btgt = atol(v);
        else if (!strcmp(k, "--probe")) probe = atoi(v);
        else if (!strcmp(k, "--probe-top")) probe_top = atof(v);
        else if (!strcmp(k, "--val-max")) vmax = atoi(v);
        else if (!strcmp(k, "--min-rel")) minrel = atof(v);
        else if (!strcmp(k, "--opt-state")) optstate = atoi(v);
        else if (!strcmp(k, "--resume-opt")) resopt = atoi(v);
        else if (tm_opt(k, v)) {}                                      /* --ema, --neft, --anchor, ... (train_methods.c) */
        else { fprintf(stderr, "opcao desconhecida: %s\n", k); return 1; }
    }
    if (seq > c->ctx) seq = c->ctx;
    if (seq < 2) seq = 2;
    if (batch < 1) batch = 1;
    if (tm_validate(rank, resume != NULL)) return 1;
#ifdef __GLIBC__
    /* os rascunhos de cada camada (centenas de MB) saem e voltam para o heap em vez de irem e virem do sistema: sem isso cada
       camada paga de novo as faltas de pagina de toda a memoria que acabou de devolver */
    mallopt(M_MMAP_MAX, 0); mallopt(M_TRIM_THRESHOLD, 0x7fffffff); mallopt(M_TOP_PAD, 256 << 20);
#endif
    tm_describe();
    if (btgt > 0) wtgt = 1;                       /* lote por alvos: cada janela pesa pelos seus alvos */
    TTab tt = {0};
    const char *err = tt_build(m, &tt);
    if (err) { fprintf(stderr, "%s\n", err); return 1; }
    /* dados: cada exemplo vira janelas de ate seq tokens (as que tem algum alvo marcado). Validacao: --val-data, ou uma
       fracao das conversas (--val; padrao 10% quando ha 20 ou mais), separada por conversa inteira */
    TSet trs = {0}, vas = {0};
    if (vfrac < 0) vfrac = vdata ? 0.0 : tset_lines(data) >= 20 ? 0.1 : 0.0;
    int nlines = 0, vlines = 0;
    g_ws_for = &trs;
    if (!tset_load(m, data, seq, &trs, vfrac > 0 ? &vas : NULL, vfrac, seed, &nlines, &vlines)) return 1;
    g_ws_for = NULL;
    tset_stats_print();
    {   /* a validacao usa janelas fixas completas (as opcoes de janela valem so para o treino); no modo request ela tambem e
           cortada por pedido (g_win_req fica), para medir o modelo no contexto em que ele trabalha */
        const int sd = g_win_dense, sm = g_win_min; g_win_dense = 0; g_win_min = 0;
        const int ok = !vdata || tset_load(m, vdata, seq, &vas, NULL, 0, seed, &vlines, NULL);
        g_win_dense = sd; g_win_min = sm;
        if (!ok) return 1;
    }
    if (vmax > 0 && vas.n > vmax) {
        /* subamostra deterministica da validacao, por fonte: cada fonte com janelas recebe uma cota proporcional (pelo menos 1)
           e, dentro dela, janelas igualmente espacadas. Uma amostra so igualmente espacada no arquivo inteiro deixava de fora
           a fonte pequena do fim (as sessoes aprovadas da fonte code nunca eram medidas) */
        long cnt[16] = {0}; int q[16] = {0}, tot = 0;
        for (long i = 0; i < vas.n; i++) cnt[vas.w[i].src & 15]++;
        for (int s = 0; s < 16; s++) if (cnt[s]) { q[s] = (int)((long)vmax * cnt[s] / vas.n); if (q[s] < 1) q[s] = 1; if (q[s] > cnt[s]) q[s] = (int)cnt[s]; tot += q[s]; }
        while (tot != vmax) {                      /* acerta o total na fonte maior que ainda tem folga (ou que ainda pode ceder) */
            int b = -1;
            for (int s = 0; s < 16; s++) {
                if (tot < vmax ? q[s] >= cnt[s] : q[s] <= 1) continue;
                if (b < 0 || cnt[s] > cnt[b]) b = s;
            }
            if (b < 0) break;
            q[b] += tot < vmax ? 1 : -1; tot += tot < vmax ? 1 : -1;
        }
        TEx *sub = xalloc((size_t)tot, sizeof(TEx)); int k = 0;
        for (int s = 0; s < 16; s++) if (q[s]) {
            long seen = 0, next = 0; int got = 0;
            for (long i = 0; i < vas.n && got < q[s]; i++) {
                if ((vas.w[i].src & 15) != s) continue;
                if (seen++ == next) { sub[k++] = vas.w[i]; got++; next = (long)got * cnt[s] / q[s]; }
            }
        }
        vas.w = sub; vas.n = k;
    }
    TEx *ex = trs.w; const int nex = trs.n;
    if (!nex) { fprintf(stderr, "nenhum exemplo com alvo marcado em %s\n", data); return 1; }
    srand(seed);
    size_t ntr = 0;
    if (hot > 0) {
        if (!tt.moe) { fprintf(stderr, "--experts: o modelo nao tem camadas MoE\n"); return 1; }
        /* especializacao guiada pelo calor: em cada camada, os N especialistas que o roteador do modelo base mais
           escolhe nas posicoes que contam para a perda destes dados */
        const int L = c->n_layers, E = c->n_expert, K = c->n_used;
        if (hot > E) hot = E;
        long *cnt = xalloc((size_t)L * E, sizeof(long));
        TAct H0; tact_alloc(&H0, c, seq);
        for (int i = 0; i < nex; i++) {
            H0.T = ex[i].ids.n;
            t_forward(m, &tt, ex[i].ids.ids, &H0);
            for (int l = 0; l < L; l++) {
                if (tt.rt[l] < 0) continue;
                for (int t = 0; t + 1 < H0.T; t++) if (ex[i].mask[t]) for (int k = 0; k < K; k++) cnt[(size_t)l * E + H0.sel[((size_t)l * H0.T + t) * K + k]]++;
            }
        }
        H0.T = seq; tact_free(&H0);
        t_mem_phase("o calor dos especialistas");
        double cov = 0; int nl = 0;
        for (int l = 0; l < L; l++) {
            if (tt.rt[l] < 0) continue;
            long tot = 0, got = 0;
            for (int e = 0; e < E; e++) tot += cnt[(size_t)l * E + e];
            for (int j = 0; j < hot; j++) {
                int best = -1;
                for (int e = 0; e < E; e++) if (cnt[(size_t)l * E + e] >= 0 && (best < 0 || cnt[(size_t)l * E + e] > cnt[(size_t)l * E + best])) best = e;
                if (best < 0) break;
                got += cnt[(size_t)l * E + best];
                cnt[(size_t)l * E + best] = -1;               /* ja escolhido */
                for (int part = 0; part < 3; part++) ntr += tp_enable(&tt, tt.ex0[l] + 3 * best + part, rank, alpha > 0 ? alpha : (float)rank);
            }
            cov += tot ? (double)got / tot : 0; nl++;
        }
        printf("especialistas quentes: %d por camada; cobrem em media %.0f%% das escolhas do roteador nestes dados\n", hot, nl ? 100.0 * cov / nl : 0.0);
        free(cnt);
        if (!pats_set) pats = "blk.*.ffn_gate_inp.weight";    /* padrao com --experts: os quentes e o roteador */
    }
    ntr += tt_select_r(&tt, pats, rank, alpha > 0 ? alpha : (float)rank);
    if (!ntr) { fprintf(stderr, "nenhum tensor casa com --train %s\n", pats); return 1; }
    for (int i = 0; i < tt.n; i++) {
        TPar *p = &tt.p[i];
        if (!p->r) continue;
        if (rs) p->s = (alpha > 0 ? alpha : (float)rank) / sqrtf((float)p->r);      /* --rs 1: escala alpha/sqrt(posto) */
        if (init_a != 1.0f) for (size_t j = 0; j < (size_t)p->r * p->cols; j++) p->a[j] *= init_a;
    }
    if (tm_setup(&tt)) return 1;                                  /* PiSSA e DoRA ligam antes da retomada */
    int64_t st0 = 0;
    if (resume && spec_resume(m, &tt, resume) < 0) return 1;
    if (resume && resopt && tm_blocks_opt()) printf("o estado do otimizador (.kopt) nao cobre DoRA, Muon nem media movel: recomeca do zero\n");
    else if (resume && resopt) {
        int got = 0;
        const int64_t os = opt_load(&tt, resume, &got);
        if (os < 0) printf("sem %s.kopt: o estado do otimizador recomeca do zero\n", resume);
        if (os >= 0) { st0 = os; printf("estado do otimizador retomado de %s.kopt: %d tensores, %lld passos ja dados\n", resume, got, (long long)os); }
    }
    tm_setup_ema(&tt);
    if (probe > 0) {
        TAct PA; tact_alloc(&PA, c, seq);
        double *nrm = xalloc((size_t)tt.n, sizeof(double));
        t_probe(m, &tt, &PA, ex, nex, probe, seq, nrm);
        if (probe_top > 0 && probe_top < 1) {          /* fica so com a fracao de tensores de maior gradiente */
            double *srt = xalloc((size_t)tt.n, sizeof(double)); int k = 0;
            for (int i = 0; i < tt.n; i++) if (tt.p[i].r || tt.p[i].w) srt[k++] = nrm[i];
            qsort(srt, (size_t)k, sizeof(double), t_dcmp);
            const double cut = srt[(int)(k * probe_top) > 0 ? (int)(k * probe_top) - 1 : 0];
            int kept = 0; ntr = 0;
            for (int i = 0; i < tt.n; i++) {
                TPar *p = &tt.p[i];
                if (!p->r && !p->w) continue;
                if (nrm[i] >= cut) { kept++; ntr += p->r ? (size_t)p->r * (p->rows + p->cols) : p->rows * p->cols; } else t_untrain(p);
            }
            printf("--probe-top %.2f: ficam %d de %d tensores (|gB| >= %.3e)\n", probe_top, kept, k, cut);
            free(srt);
        }
        tact_free(&PA); free(nrm);
        t_mem_phase("a sonda");
        if (probe_top <= 0) return 0;
    }
    /* --mix fonte=peso,...: cada passo tira a janela da fonte mais atrasada em relacao a sua parte (exato a menos de
       uma janela); pesos renormalizados sobre as fontes que tem janelas; fonte fora da lista fica de fora */
    double mw[16] = {0}; long mcnt[16] = {0}; int *mord[16] = {0}, mn[16] = {0}, mpos[16] = {0};
    if (mix) {
        for (int i = 0; i < nex; i++) mn[ex[i].src]++;
        double tot = 0;
        for (int s = 0; s < g_ntsrc; s++) {
            const char *p = mix; const size_t l = strlen(g_tsrc[s]);
            while (p && *p) {
                if (!strncmp(p, g_tsrc[s], l) && p[l] == '=') { mw[s] = atof(p + l + 1); break; }
                p = strchr(p, ','); if (p) p++;
            }
            if (!mn[s]) mw[s] = 0;
            tot += mw[s];
            if (mn[s]) { mord[s] = xalloc((size_t)mn[s], sizeof(int)); int k = 0; for (int i = 0; i < nex; i++) if (ex[i].src == s) mord[s][k++] = i; mpos[s] = mn[s]; }
        }
        if (tot <= 0) { fprintf(stderr, "--mix %s: nenhuma fonte dos dados tem peso (fontes:", mix); for (int s = 0; s < g_ntsrc; s++) fprintf(stderr, " %s", g_tsrc[s]); fprintf(stderr, ")\n"); return 1; }
        printf("mistura pedida:");
        for (int s = 0; s < g_ntsrc; s++) { mw[s] /= tot; printf(" %s %.0f%% (%d janelas)", g_tsrc[s], 100 * mw[s], mn[s]); }
        printf("\n");
    }
    long mdrawn = 0;
    int nt = 0, na = 0; for (int i = 0; i < tt.n; i++) { nt += tt.p[i].w != NULL; na += tt.p[i].r != 0; }
    long tgt = 0; for (int i = 0; i < nex; i++) for (int t = 0; t < ex[i].ids.n; t++) tgt += ex[i].mask[t];
    printf("treino: %d janelas (%ld alvos), %d tensores inteiros + %d adaptadores (posto %d), %.3fM pesos treinaveis (%.1f MB de estado), passos %d, lr %g\n",
           nex, tgt, nt, na, rank, ntr / 1e6, ntr * 16.0 / 1048576.0, steps, lr);
    if (eval <= 0) eval = steps >= 20 ? steps / 10 : steps;
    if (warm < 0) warm = steps / 20 > 10 ? steps / 20 : 10;
    printf("passo: %d janela%s (%.1f epocas em %d passos); lr %s com aquecimento de %d passos",
           batch, batch > 1 ? "s com gradiente acumulado" : "", (double)steps * batch / nex, steps, cosine ? "em cosseno ate 10%" : "constante", warm);
    if (vas.n) printf("; validacao: %d janelas (%s), a cada %d passos, guarda o melhor%s\n", vas.n,
                      vdata ? vdata : "parte das conversas", eval, patience ? ", para se nao melhorar" : "");
    else printf("; sem validacao (menos de 20 conversas: use --val-data ou --val)\n");
    srand(seed);
    TAct A; tact_alloc(&A, c, seq);
    printf("memoria: ativacoes de uma janela de %d tokens %.0f MB; estado do treino %.0f MB; modelo base mapeado do arquivo (%.1f GB)\n",
           seq, g_ta_bytes / 1048576.0, ntr * 16.0 / 1048576.0, m->fsize / 1073741824.0);
    if (plan) { printf("--plan 1: so o plano, sem treinar\n"); tact_free(&A); return 0; }
    double ema = -1, best = 1e30, sig = 1e30;
    const int optstate_on = !tm_blocks_opt() && (optstate < 0 ? ntr <= 32000000u : optstate);     /* padrao: grava os momentos se couberem em ~256 MB */
    double base_val = -1;
    if (vas.n) {                                      /* o ponto de partida honesto: a validacao do modelo base, antes de qualquer passo */
        base_val = tm_baseline(m, &tt, &A, &vas, seq, resume == NULL && !tm.pissa);
        if (base_val < 0) return 1;
        if (!tm.allow_worse) best = sig = base_val;     /* so grava (e so conta como melhora) um estado que vence o base */
        t_mem_phase("a validacao do modelo base");
    }
    long toks = 0;
    int diverged = 0, nskip = 0;
    int best_step = 0, bad = 0, saved = 0, done = 0;
    FILE *lf = logp ? fopen(logp, "ab") : NULL;
    if (logp && !lf) { fprintf(stderr, "nao abriu o log %s\n", logp); return 1; }
    /* ordem embaralhada por epoca (cada janela uma vez por epoca) */
    int *ord = xalloc((size_t)nex, sizeof(int)), op = nex;
    const double t0 = now_sec();
    int st;
    for (st = 1; st <= steps; st++) {
        t_clear_grads(&tt);
        double loss = 0; int N = 0;
        const TEx *pk[256]; int npk = 0; long ptg = 0;       /* janelas deste passo */
        for (;;) {
            const TEx *e;
            if (mix) {
                int sb = -1; double bd = -1e30;
                for (int s = 0; s < g_ntsrc; s++) if (mw[s] > 0) { const double d = mw[s] * (double)(mdrawn + 1) - (double)mcnt[s]; if (d > bd) { bd = d; sb = s; } }
                if (mpos[sb] == mn[sb]) {               /* embaralha de novo as janelas desta fonte */
                    for (int i = mn[sb] - 1; i > 0; i--) { const int j = rand() % (i + 1), t = mord[sb][i]; mord[sb][i] = mord[sb][j]; mord[sb][j] = t; }
                    mpos[sb] = 0;
                }
                e = &ex[mord[sb][mpos[sb]++]]; mcnt[sb]++; mdrawn++;
            } else {
                if (op == nex) {
                    for (int i = 0; i < nex; i++) ord[i] = i;
                    for (int i = nex - 1; i > 0; i--) { const int j = rand() % (i + 1), t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
                    op = 0;
                }
                e = &ex[ord[op++]];
            }
            pk[npk++] = e; ptg += t_ntgt(e);
            if (btgt > 0 ? (ptg >= btgt || npk == 256) : npk == batch) break;
        }
        for (int bi = 0; bi < npk; bi++) {
            const TEx *e = pk[bi];
            const float wgt = wtgt && ptg > 0 ? (float)t_ntgt(e) / (float)ptg : 1.0f / npk;
            t_gscale = wgt;
            A.T = e->ids.n;
            int n1 = 0;
            tm_set_key(seed, st, bi); tm_on = 1;
            loss += t_step(m, &tt, e->ids.ids, e->mask, &A, 1, &n1) * wgt;
            tm_on = 0;
            N += n1;
            toks += A.T;
        }
        t_gscale = 1.0f;
        float lr_t = lr;
        if (st <= warm) lr_t = lr * (float)st / (float)warm;                /* aquecimento */
        else if (cosine && steps > warm) lr_t = lr * (0.1f + 0.9f * 0.5f * (1.0f + cosf(3.14159265f * (float)(st - warm) / (float)(steps - warm))));
        if (tm_guard_step(&tt, loss, st)) {              /* divergencia: perda ou gradiente nao finitos, ou pico: o passo nao e dado */
            t_clear_grads(&tt); nskip++;
            if (tm_guard_stop()) { printf("treino interrompido: %d passos pulados em sequencia\n", g_consec); diverged = 1; break; }
            continue;
        }
        const double po0 = now_sec();
        const double gn = t_adamw(&tt, (int)(st - nskip + st0), lr_t, wd, clip);
        if (tm.ema > 0) tm_ema_update(&tt, st - nskip);
        tprof[TP_OPT] += now_sec() - po0;
        ema = ema < 0 ? loss : 0.9 * ema + 0.1 * loss;
        if (st == 1 || st % every == 0 || st == steps)
            printf("passo %4d  perda %.4f  media %.4f  |grad| %.3f  lr %.2e  (%d alvos, %.1f s)\n", st, loss, ema, gn, lr_t, N, now_sec() - t0);
        if (getenv("KATANA_TRAIN_PROF")) printf("passo %d: perda %.9g |grad| %.9g\n", st, (double)loss, (double)gn);
        if (lf) fprintf(lf, "{\"step\": %d, \"loss\": %.6f, \"lr\": %.6g, \"grad\": %.4f}\n", st, loss, lr_t, gn);
        if (ckpt > 0 && st % ckpt == 0 && st < steps) {      /* ponto de controle: o estado deste passo, ao lado da saida */
            char cp[1200]; snprintf(cp, sizeof cp, "%s.step%d", out, st);
            if (!spec_save(m, &tt, cp)) { fprintf(stderr, "nao consegui gravar %s\n", cp); return 1; }
            printf("ponto de controle: %s\n", cp);
        }
        if (vas.n && (st % eval == 0 || st == steps)) {
            int vn = 0, uema = 0;
            const double vl = tm_eval_point(m, &tt, &A, &vas, seq, &vn, &uema);
            const int better = vl < best - 1e-6;
            const int signif = vl < sig * (1.0 - minrel) - 1e-6;       /* --min-rel: so conta como melhora a relativa */
            printf("validacao  passo %4d  perda %.4f em %d alvos  tokens %ld  %.1f s%s\n", st, vl, vn, toks, now_sec() - t0, better ? "  (melhor ate agora: gravado)" : "");
            if (lf) fprintf(lf, "{\"step\": %d, \"val_loss\": %.6f}\n", st, vl);
            if (better) {
                best = vl; best_step = st;
                tm_ev_best = tm_ev;
                if (!spec_save(m, &tt, out)) { fprintf(stderr, "nao consegui gravar %s\n", out); return 1; }
                if (optstate_on) opt_save(&tt, out, st + st0);
                saved = 1;
                if (uema) printf("  (gravada a media movel dos pesos)\n");
            }
            if (signif) { sig = vl; bad = 0; }
            else if (patience && ++bad >= patience) { printf("parada antecipada: %d avaliacoes sem melhorar%s\n", bad, minrel > 0 ? " o suficiente" : ""); done = 1; }
            tm_eval_done(&tt, uema);
            t_mem_phase("a validacao");
        }
        fflush(stdout);
        if (done) break;
    }
    if (st > steps) st = steps;
    free(ord);
    t_mem_phase("os passos");
    if (g_skips) printf("guardas: %d passos pulados (perda/gradiente nao finitos ou pico de perda)\n", g_skips);
    if (vas.n) {                                                       /* base x melhor, por fonte */
        if (saved) {
            printf("VALIDACAO: base %.4f -> gravado %.4f (passo %d, %+.4f)\n", base_val, best, best_step, best - base_val);
            tm_print_src("  base   :", &tm_ev_base); tm_print_src("  gravado:", &tm_ev_best);
        } else printf("VALIDACAO: base %.4f; nenhum estado treinado a venceu\n", base_val);
    } else printf("aviso: sem validacao, nao ha como saber se a especializacao melhorou o modelo (use --val-data ou --val)\n");
    if (vas.n && !saved && !tm.allow_worse) {
        fprintf(stderr, "especializacao NAO gravada: a perda de validacao nunca ficou abaixo da do modelo base (%.4f)%s; --allow-worse grava mesmo assim\n",
                base_val, diverged ? " (o treino divergiu)" : "");
        printf("resultado: {\"out\": null, \"steps\": %d, \"train_loss\": null, \"val_loss\": null, \"base_val_loss\": %.6f, \"best_step\": 0, \"refused\": true}\n", st, base_val);
        A.T = seq; tact_free(&A);
        t_mem_phase("o treino");
        return 2;
    }
    if (diverged && !saved && !tm.allow_worse) { fprintf(stderr, "o treino divergiu e nada foi gravado\n"); A.T = seq; tact_free(&A); t_mem_phase("o treino"); return 2; }
    if (mix) {
        printf("mistura realizada:");
        for (int s = 0; s < g_ntsrc; s++) { printf(" %s %ld janelas (%.0f%%)", g_tsrc[s], mcnt[s], mdrawn ? 100.0 * mcnt[s] / mdrawn : 0.0); free(mord[s]); }
        printf("\n");
    }
    {
        const double el = now_sec() - t0;
        printf("velocidade: %.1f tokens/s de treino (%.2f s por passo, %s)\n", el > 0 ? toks / el : 0.0, st ? el / st : 0.0,
               tg.on ? "produtos na GPU" : "tudo na CPU");
    }
    if (getenv("KATANA_TRAIN_PROF")) {
        const double el = now_sec() - t0;
        printf("partes do treino (segundos; os produtos estao dentro da ida e da volta):\n");
        for (int i = 0; i < TP_NPROF; i++) printf("  %-26s %9.2f  %5.1f%%\n", tprof_name[i], tprof[i], el > 0 ? 100.0 * tprof[i] / el : 0.0);
        if (tg.on) for (int m = 0; m < 2; m++) printf("  produtos modo %d: GPU %ld em %.2f s, CPU %ld em %.2f s\n", m, tg_ns[m][0], tg_ts[m][0], tg_ns[m][1], tg_ts[m][1]);
        tpc_print();
    }
    A.T = seq;
    /* perda final em todas as janelas de treino (do estado final; com validacao, o arquivo gravado e o do melhor passo) */
    int cnt = 0;
    /* --final 0: nao passa por todas as janelas de novo (num modelo grande na CPU isso custa mais que o treino curto);
       fica a media movel dos passos */
    const double fin = final ? tset_loss(m, &tt, &A, &trs, seq, &cnt) : ema;
    if (final) printf("perda media final: %.4f em %d alvos\n", fin, cnt);
    else printf("perda final nao medida (--final 0); media movel dos passos: %.4f\n", fin);
    if (tg.on) printf("GPU: %ld produtos em %.1f s (com as copias); %.2f GB de pesos residentes; %ld produtos subiram o peso na hora\n",
                      tg.calls, tg.t_gpu, tg.resident / 1073741824.0, tg.streamed);
    if (!saved && !spec_save(m, &tt, out)) { fprintf(stderr, "nao consegui gravar %s\n", out); return 1; }
    if (!saved && optstate_on) opt_save(&tt, out, st + st0);
    if (saved) printf("melhor validacao: perda %.4f no passo %d\n", best, best_step);
    printf("especializacao gravada: %s (use KATANA_SPEC=%s)\n", out, out);
    /* resumo de uma linha para quem chama (katana learn, scripts) */
    char vb[32]; if (saved) snprintf(vb, sizeof vb, "%.6f", best); else snprintf(vb, sizeof vb, "null");
    char oe[2300]; js_escape_to(oe, sizeof oe, out);
    char bb[32]; if (vas.n) snprintf(bb, sizeof bb, "%.6f", base_val); else snprintf(bb, sizeof bb, "null");
    printf("resultado: {\"out\": \"%s\", \"steps\": %d, \"train_loss\": %.6f, \"val_loss\": %s, \"base_val_loss\": %s, \"best_step\": %d, \"lines\": %d, \"val_lines\": %d}\n",
           oe, st, fin, vb, bb, best_step, nlines, vlines);
    if (lf) { fprintf(lf, "{\"final_train_loss\": %.6f, \"best_val_loss\": %s, \"best_step\": %d}\n", fin, vb, best_step); fclose(lf); }
    A.T = seq; tact_free(&A);
    t_mem_phase("o treino");
    return 0;
}
