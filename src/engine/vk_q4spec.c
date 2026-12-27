/* ---------- qwen4exp em Vulkan: passada de K posicoes (geracao especulativa, docs/qwen4-generation-speedup-plan.md) ----------
   q4s_pass(m, toks, K, pos) faz o que K chamadas do q4g_token fariam (tokens toks[0..K-1] nas posicoes pos..pos+K-1), camada
   a camada para as K posicoes juntas: os produtos leem os pesos uma vez para as K entradas (variantes xK, q4s_mv), as partes
   por posicao (mixers, passo do DeltaNet, atencao, n-gramas, escrita nos ramos) vao K vezes em ordem, os especialistas
   roteiam posicao a posicao (calor como em K tokens) e o adiamento dos frios e o mesmo do q4g_token, por posicao. A conta de
   cada posicao e a de um token: com as vagas congeladas os logits sao os mesmos bytes do caminho de um token.
   O caminho de um token (q4g_token) nao muda: a passada usa buffers proprios por posicao (apelidos dentro da memoria das vagas
   temporarias do lote, ociosa na geracao) e troca os campos do q4g/vkm/dn por eles enquanto roda.
   Desfazer (q4s_keep): antes da passada guarda o estado do DeltaNet e o anel da convolucao (copia na placa), as vagas do anel
   dos n-gramas que a passada vai gravar, o calor e os carimbos das vagas dos especialistas, as somas abertas do indice e o historico de tokens; ao
   ficar com c posicoes, restaura e repete o passo do DeltaNet das c primeiras com as entradas que a passada guardou (mesmo
   shader, mesmas entradas, mesmos bytes).
   Atencao esparsa com um bloco do indice fechando dentro da passada: a posicao que fecha precisa das somas da CPU das
   anteriores do bloco, e as seguintes da chave da CPU desse bloco; nessas camadas a passada para (uma leitura), faz na CPU
   as mesmas contas do q4_att_keys sem mexer no estado e sobe o resultado, como o q4g_token subiria no token seguinte. */
#define Q4S_KMAX SPV_KMAX
enum { QF_X, QF_N, QF_DN, QF_IA, QF_IF, QF_U, QF_XN, QF_Y, QF_YC, QF_META, QF_QG, QF_KB, QF_VB, QF_XA, QF_SHH, QF_SHS, QF_Q1, QF_IQ1, QF_IK1, QF_PE, QF_PKV,
       QF_DO, QF_HB, QF_BT, QF_VMETA, QF_LG, QF_NF };
enum { QD_QKV, QD_Z, QD_AB, QD_N };
static struct {
    int ok, tried, kmax;                    /* ok: buffers prontos para kmax posicoes */
    VkBuffer tgb, tdb;                      /* buffers de base (vagas temporarias) em que os apelidos foram feitos */
    unsigned long long gen;                 /* kvk_mem_gen() no fim da montagem: memoria solta depois disso refaz os apelidos */
    KvkBuf own; size_t own_sz;              /* foto do DeltaNet fora das vagas temporarias, quando elas nao comportam */
    KvkBuf base[QF_NF]; size_t st[QF_NF];     /* apelido largo (kmax vagas) e passo em bytes de cada campo */
    KvkBuf al[QF_NF][Q4S_KMAX];              /* apelido de cada posicao */
    KvkBuf *dbase[QD_N], (*dal[QD_N])[Q4S_KMAX]; size_t dst[QD_N];      /* entradas do passo do DeltaNet por camada linear */
    KvkBuf *sst, *sring;                    /* copia do estado e do anel do DeltaNet antes da passada, por camada linear */
    KvkBuf prs;                             /* vagas do anel dos n-gramas antes da passada [kmax][R*d] */
    int fon[Q4S_KMAX], fwoff[Q4S_KMAX], fk[Q4S_KMAX];
    /* host */
    float *xb[Q4S_KMAX], *xa[Q4S_KMAX], *qg[Q4S_KMAX], *kk[Q4S_KMAX], *vv[Q4S_KMAX], *qq, *lg, *xo;
    float *heat0, *acc0, *accs, *ik;        /* calor e somas abertas do indice antes da passada; somas depois de cada posicao */
    int *sel, na;                           /* [posicao][camada][n_used] escolhas (refazer o calor); camadas com indice */
    int hist0[8];
    /* passada pendente: K posicoes a partir de pos, as primeiras `used` ja servidas */
    int pend, K, pos, used, toks[Q4S_KMAX];
    /* contadores */
    long passes[Q4S_KMAX + 1], kept[Q4S_KMAX + 1], rollbacks, splits;
    double t_pass[Q4S_KMAX + 1], t_roll;
} q4s;

static KvkBuf *q4s_field(int f) {
    switch (f) {
    case QF_X: return &q4g.X; case QF_N: return &q4g.N; case QF_DN: return &q4g.DN; case QF_IA: return &q4g.iA; case QF_IF: return &q4g.iF;
    case QF_U: return &q4g.U; case QF_XN: return &q4g.xn; case QF_Y: return &q4g.y; case QF_YC: return &q4g.yc; case QF_META: return &q4g.meta;
    case QF_QG: return &q4g.qg; case QF_KB: return &q4g.kb; case QF_VB: return &q4g.vb; case QF_XA: return &q4g.xa; case QF_SHH: return &q4g.shh;
    case QF_SHS: return &q4g.shs; case QF_Q1: return &q4g.q1; case QF_IQ1: return &q4g.iq1; case QF_IK1: return &q4g.ik1; case QF_PE: return &q4g.pe;
    case QF_PKV: return &q4g.pkv; case QF_DO: return &q4g.dn.o; case QF_HB: return &vkm.hb; case QF_BT: return &vkm.bt; case QF_VMETA: return &vkm.meta;
    default: return &q4g.lg;
    }
}
static KvkBuf q4s_orig[QF_NF], q4s_odn[QD_N];
static int q4s_cur = -1, q4s_li = -1;
/* posicao k: os campos do q4g/vkm apontam para os buffers dela (q4s_li: camada linear em curso, entradas do DeltaNet) */
static void q4s_use(int k) {
    for (int f = 0; f < QF_NF; f++) if (q4s.al[f][k].b) *q4s_field(f) = q4s.al[f][k];
    q4g.dn.meta = q4g.meta;
    if (q4s_li >= 0) { q4g.dn.qkv = q4s.dal[QD_QKV][q4s_li][k]; q4g.dn.z = q4s.dal[QD_Z][q4s_li][k]; q4g.dn.ab = q4s.dal[QD_AB][q4s_li][k]; }
    q4g.fon = q4s.fon[k]; q4g.fwoff = q4s.fwoff[k]; q4g.fk = q4s.fk[k];
    q4s_cur = k;
}
static void q4s_enter(void) {
    for (int f = 0; f < QF_NF; f++) q4s_orig[f] = *q4s_field(f);
    q4s_odn[QD_QKV] = q4g.dn.qkv; q4s_odn[QD_Z] = q4g.dn.z; q4s_odn[QD_AB] = q4g.dn.ab;
    q4s_li = -1; q4s_cur = -1;
}
static void q4s_leave(void) {
    for (int f = 0; f < QF_NF; f++) *q4s_field(f) = q4s_orig[f];
    q4g.dn.meta = q4g.meta; q4g.dn.qkv = q4s_odn[QD_QKV]; q4g.dn.z = q4s_odn[QD_Z]; q4g.dn.ab = q4s_odn[QD_AB];
    q4g.fon = 0; q4s_li = -1; q4s_cur = -1;
}

/* ---- buffers: apelidos dentro das vagas temporarias do lote (vkbm.tg, vkbm.td) ---- */
static void q4s_free(Model *m) {
    for (int f = 0; f < QF_NF; f++) { kvk_buf_destroy(&q4s.base[f]); for (int k = 0; k < Q4S_KMAX; k++) kvk_buf_destroy(&q4s.al[f][k]); }
    for (int d = 0; d < QD_N; d++) if (q4s.dbase[d])
        for (int li = 0; li < m->n_lin; li++) { kvk_buf_destroy(&q4s.dbase[d][li]); for (int k = 0; k < Q4S_KMAX; k++) kvk_buf_destroy(&q4s.dal[d][li][k]); }
    if (q4s.sst) for (int li = 0; li < m->n_lin; li++) { kvk_buf_destroy(&q4s.sst[li]); kvk_buf_destroy(&q4s.sring[li]); }
    kvk_buf_destroy(&q4s.prs);
    q4s.ok = 0;
}
static void q4s_drop_own(void) {
    if (!q4s.own.b) return;
    kvk_buf_destroy(&q4s.own); gpu.used -= q4s.own_sz; q4s.own_sz = 0;
}
/* uma tentativa com kmax posicoes: foto do DeltaNet em A (buffer proprio ou vagas tg), o resto em B (vagas td), cada um
   com sobra no outro; sem lugar, os apelidos da tentativa sao destruidos */
static int q4s_layout(Model *m, int kmax) {
    const int nl = m->n_lin;
    const size_t dsz[QD_N] = { q4g.dn.qkv.size, q4g.dn.z.size, q4g.dn.ab.size };
    SpvAr A = { q4s.own.b ? q4s.own : vkbm.tg, 0 }, B = { vkbm.td, 0 };
    int fail = 0;
    memset(q4s.sst, 0, (nl + 1) * sizeof(KvkBuf)); memset(q4s.sring, 0, (nl + 1) * sizeof(KvkBuf));
    for (int d = 0; d < QD_N; d++) { memset(q4s.dbase[d], 0, (nl + 1) * sizeof(KvkBuf)); memset(q4s.dal[d], 0, (nl + 1) * sizeof *q4s.dal[d]); }
    memset(q4s.base, 0, sizeof q4s.base); memset(q4s.al, 0, sizeof q4s.al); memset(&q4s.prs, 0, sizeof q4s.prs);
    for (int li = 0; li < nl; li++) { q4s.sst[li] = spv_one(&A, &B, q4g.dn.st[li].size, &fail); q4s.sring[li] = spv_one(&A, &B, q4g.dn.ring[li].size, &fail); }
    for (int f = 0; f < QF_NF; f++) {
        const KvkBuf o = *q4s_field(f);
        q4s.st[f] = o.b ? spv_r256(o.size) : 0;
        if (o.b) q4s.base[f] = spv_wide(&B, &A, q4s.st[f], kmax, q4s.al[f], &fail);
    }
    for (int d = 0; d < QD_N; d++) {
        q4s.dst[d] = spv_r256(dsz[d]);
        for (int li = 0; li < nl; li++) q4s.dbase[d][li] = spv_wide(&B, &A, q4s.dst[d], kmax, q4s.dal[d][li], &fail);
    }
    if (q4g.pr.b) q4s.prs = spv_one(&B, &A, (size_t)kmax * q4g.R * q4g.d * 4, &fail);
    if (fail) { q4s_free(m); return 0; }
    q4s.kmax = kmax; q4s.ok = 1;
    fprintf(stderr, "[especulacao: passada de ate %d posicoes, buffers %s (%.1f + %.1f MB de %.1f + %.1f)]\n", kmax,
            q4s.own.b ? "num buffer proprio e nas vagas temporarias" : "dentro das vagas temporarias",
            A.off / 1048576.0, B.off / 1048576.0, A.mem.size / 1048576.0, vkbm.td.size / 1048576.0);
    return 1;
}
static int q4s_build(Model *m) {
    const Config *c = &m->cfg;
    /* os apelidos valem enquanto as vagas temporarias forem as mesmas: mesmos handles e nenhuma memoria de buffer solta
       desde a montagem (um driver pode dar o mesmo handle a um buffer novo; o contador do kvk nao se repete) */
    if (q4s.tried && q4s.gen == kvk_mem_gen() && q4s.tgb == vkbm.tg.b && q4s.tdb == vkbm.td.b) return q4s.ok;
    if (q4s.tried) q4s_free(m);
    q4s.tried = 1; q4s.ok = 0; q4s.tgb = vkbm.tg.b; q4s.tdb = vkbm.td.b;
    if (!vkbm.tg.b || !vkbm.td.b || !vkbm.tg.m || !vkbm.td.m) {
        q4s_drop_own(); q4s.gen = kvk_mem_gen();
        fprintf(stderr, "[especulacao: sem vagas temporarias para a passada; desligada]\n");
        return 0;
    }
    const int nl = m->n_lin, NU = c->n_used;
    if (!q4s.sst) {
        q4s.sst = xalloc(nl + 1, sizeof(KvkBuf)); q4s.sring = xalloc(nl + 1, sizeof(KvkBuf));
        for (int d = 0; d < QD_N; d++) { q4s.dbase[d] = xalloc(nl + 1, sizeof(KvkBuf)); q4s.dal[d] = xalloc(nl + 1, sizeof *q4s.dal[d]); }
    }
    for (int kmax = Q4S_KMAX; kmax >= 2 && !q4s.ok; kmax /= 2) q4s_layout(m, kmax);
    if (!q4s.ok && !q4s.own.b) {       /* sem lugar nas vagas temporarias: um buffer proprio para a foto do DeltaNet */
        size_t need = (size_t)24 << 20;
        for (int li = 0; li < nl; li++) need += spv_r256(q4g.dn.st[li].size) + spv_r256(q4g.dn.ring[li].size);
        q4s.own = kvk_buf_create(need, KVK_USAGE_RW);
        if (q4s.own.b) {
            q4s.own_sz = need; gpu.used += need;
            fprintf(stderr, "[especulacao: foto do DeltaNet num buffer proprio de %.0f MB]\n", need / 1048576.0);
            for (int kmax = Q4S_KMAX; kmax >= 2 && !q4s.ok; kmax /= 2) q4s_layout(m, kmax);
        }
    }
    if (!q4s.ok) q4s_drop_own();       /* especulacao desligada nao fica com VRAM */
    q4s.gen = kvk_mem_gen();
    if (!q4s.ok) { fprintf(stderr, "[especulacao: sem memoria para a passada (vagas temporarias %.1f + %.1f MB); desligada]\n", vkbm.tg.size / 1048576.0, vkbm.td.size / 1048576.0); return 0; }
    const size_t d = c->dim, E = c->n_expert, qd = (size_t)c->n_heads * c->hd, kvd = (size_t)c->n_kv * c->hd;
    for (int k = 0; k < Q4S_KMAX; k++) {
        if (!q4s.xb[k]) {
            q4s.xb[k] = xalloc(d + E, 4); q4s.xa[k] = xalloc(d, 4); q4s.qg[k] = xalloc(2 * qd, 4); q4s.kk[k] = xalloc(kvd, 4); q4s.vv[k] = xalloc(kvd, 4);
        }
    }
    if (!q4s.qq) {
        const Q4 *q = m->q4;
        q4s.qq = xalloc(qd, 4); q4s.xo = xalloc((size_t)Q4S_KMAX * d, 4);
        q4s.lg = xalloc((size_t)Q4S_KMAX * c->vocab, 4);
        q4s.heat0 = xalloc((size_t)c->n_layers * E, 4);
        q4s.na = 0;
        for (int l = 0; l < c->n_layers; l++) q4s.na += q->ratios[l] != 0;
        q4s.acc0 = xalloc((size_t)(q4s.na ? q4s.na : 1) * q->ihd, 4);
        q4s.accs = xalloc((size_t)Q4S_KMAX * (q4s.na ? q4s.na : 1) * q->ihd, 4);
        q4s.ik = xalloc((size_t)q->ihd + 16, 4);
        q4s.sel = xalloc((size_t)Q4S_KMAX * c->n_layers * NU, sizeof(int));
    }
    return 1;
}

/* ---- produtos para as posicoes k0..k1-1: um lancamento xK (pesos lidos uma vez) ou um por posicao ---- */
static int q4s_xk(const Q4Gm *g, int fx, int fo, int oofs, int k0, int k1);
static int q4s_mv(const Q4Gm *g, int fx, int fo, int oofs, int k0, int k1) {
    if (k1 - k0 > 1 && q4s_xk(g, fx, fo, oofs, k0, k1)) return 1;
    int ok = 1;
    for (int k = k0; k < k1 && ok; k++) ok = q4g_mv(g, q4s.al[fx][k], q4s.al[fo][k], oofs);
    return ok;
}
/* matriz do caminho comum (vk_gmv_raw) com o mesmo layout da cabeca e do compartilhado */
static int q4s_gmv_xk(const Mat *W, int fx, int fo, int rows, int cols, int pair, int k0, int k1);
static int q4s_gmv(const Mat *W, int fx, int fo, int rows, int cols, int pair, int k0, int k1) {
    if (k1 - k0 > 1 && q4s_gmv_xk(W, fx, fo, rows, cols, pair, k0, k1)) return 1;
    int ok = 1;
    for (int k = k0; k < k1 && ok; k++)
        ok = pair ? vk_gmv_ex(W, q4s.al[fx][k], q4s.al[fo][k], q4s.al[fx][k], rows, cols, 0, 1)
                  : vk_gmv_raw(gpu_kind(W), *(const KvkBuf *)W->gbuf, q4s.al[fx][k], q4s.al[fo][k], q4s.al[fx][k], rows, cols, 0, 0, W->gs, W->go, 0, 0);
    return ok;
}

/* ---- partes de uma camada para as K posicoes ---- */
/* escrita nos ramos da posicao k (o q4g_write_from grava no q4g.X, que na passada nao e o da posicao) */
static int q4s_write(int k, int fy, int finj) {
    return q4g_hc(3, q4s.al[fy][k], q4s.al[finj][k], q4s.al[QF_X][k], 0, (uint32_t)(((size_t)q4g.R * q4g.d + 255) / 256));
}
/* le os ramos: hc0 por posicao, down xK, hc1 por posicao, up xK, hc2 por posicao (o q4g_read de cada uma) */
static int q4s_read_rest(const Q4Gm *dn, const Q4Gm *up, int finj, float eps, int K) {
    const uint32_t gd = (uint32_t)((q4g.d + 255) / 256), gi = (uint32_t)((q4g.rank + q4g.R + 255) / 256);
    int ok = q4s_mv(dn, QF_N, QF_DN, 0, 0, K);
    for (int k = 0; k < K && ok; k++) ok = q4g_hc(1, q4s.al[QF_DN][k], q4s.al[QF_DN][k], q4s.al[finj][k], eps, gi);
    ok = ok && q4s_mv(up, finj, QF_U, 0, 0, K);
    for (int k = 0; k < K && ok; k++) ok = q4g_hc(2, q4s.al[QF_N][k], q4s.al[QF_U][k], q4s.al[QF_XN][k], eps, gd);
    return ok;
}
static int q4s_read(const Q4Gm *dn, const Q4Gm *up, KvkBuf norm, int finj, float eps, int K) {
    int ok = 1;
    for (int k = 0; k < K && ok; k++) ok = q4g_hc(0, q4s.al[QF_X][k], norm, q4s.al[QF_N][k], eps, (uint32_t)q4g.R);
    return ok && q4s_read_rest(dn, up, finj, eps, K);
}
/* escrita do misturador (com os frios adiados da camada anterior pelo q4fin, se houver) e leitura do feed-forward */
static int q4s_write_read_f(const Q4Gl *G, float eps, int K) {
    int ok = 1;
    for (int k = 0; k < K && ok; k++) {
        if (!q4s.fon[k]) {
            ok = q4s_write(k, QF_Y, QF_IA) && q4g_hc(0, q4s.al[QF_X][k], G->nF, q4s.al[QF_N][k], eps, (uint32_t)q4g.R);
            continue;
        }
        const KvkBuf b[8] = { q4s.al[QF_X][k], q4s.al[QF_BT][k], q4s.al[QF_VMETA][k], q4s.al[QF_IF][k], q4s.al[QF_Y][k], q4s.al[QF_IA][k], G->nF, q4s.al[QF_N][k] };
        const struct { float eps; int woff, k; } pc = { eps, q4s.fwoff[k], q4s.fk[k] };
        q4s.fon[k] = 0; q4g.n_fin++;
        ok = kvk_dispatch(q4g.fin, b, 8, &pc, sizeof pc, (uint32_t)q4g.R, 1, 1);
    }
    return ok && q4s_read_rest(&G->dF, &G->uF, QF_IF, eps, K);
}
/* bloco DeltaNet: qkv, z, [alpha|beta] xK para as entradas desta camada (guardadas para refazer o passo), passo por posicao, saida xK */
static int q4s_dn(Model *m, const Layer *L, int K) {
    const Q4Gl *G = &q4g.l[L - m->layers];
    const int li = L->lin_i;
    const Config *c = &m->cfg;
    KvkBuf *qa = q4s.dal[QD_QKV][li], *za = q4s.dal[QD_Z][li], *aa = q4s.dal[QD_AB][li];
    int ok = 1;
    /* os tres produtos gravam nos apelidos desta camada: troca a tabela dos campos so para eles */
    for (int pass = 0; pass < 3 && ok; pass++) {
        const Q4Gm *g = pass == 0 ? &G->qkv : pass == 1 ? &G->z : &G->ab;
        KvkBuf *dst = pass == 0 ? qa : pass == 1 ? za : aa;
        KvkBuf sv[Q4S_KMAX], svb = q4s.base[QF_DO];
        const size_t sst = q4s.st[QF_DO];
        for (int k = 0; k < K; k++) { sv[k] = q4s.al[QF_DO][k]; q4s.al[QF_DO][k] = dst[k]; }
        q4s.base[QF_DO] = q4s.dbase[pass][li]; q4s.st[QF_DO] = q4s.dst[pass];
        ok = q4s_mv(g, QF_XN, QF_DO, 0, 0, K);
        for (int k = 0; k < K; k++) q4s.al[QF_DO][k] = sv[k];
        q4s.base[QF_DO] = svb; q4s.st[QF_DO] = sst;
    }
    const struct { int pos, kmap; float e1, e2; } stp = { 0, q4g.dn.kmap, c->eps, c->eps };
    for (int k = 0; k < K && ok; k++) {
        const KvkBuf sb[9] = { qa[k], za[k], aa[k], q4g.dn.cw[li], q4g.dn.pr[li], q4g.dn.ring[li], q4g.dn.st[li], q4s.al[QF_DO][k], q4s.al[QF_META][k] };
        ok = kvk_dispatch(q4g.dn.step, sb, 9, &stp, sizeof stp, (uint32_t)q4g.dn.NV, 1, 1);
    }
    return ok && q4s_mv(&G->out, QF_DO, QF_Y, 0, 0, K);
}
/* chave do bloco que fecha na posicao pos+kc (CPU, as contas do q4_att_keys sem mexer no estado): somas abertas antes dela
   (acc_out, para o q4ikey da placa) e a chave pronta (key_out); entradas xn das posicoes do bloco dentro da passada */
static void q4s_blk_cpu(Model *m, int l, int pos, int kc, const float *const *xn, float *acc_out, float *key_out) {
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const Q4L *Q = &q->l[l];
    const int ih = q->ihd, d = c->dim;
    float *acc = q4s.ik + 0;
    static float *tmp; static int tcap;
    if (tcap < ih) { free(tmp); tmp = xalloc(ih, 4); tcap = ih; }
    memcpy(tmp, q4s.acc0 + (size_t)Q->ia * ih, ih * 4);
    static XQ xq1[1];
    for (int k = 0; k <= kc; k++) {
        const int p = pos + k;
        if (p % q->ratio == 0) memset(tmp, 0, ih * 4);
        if (k == kc) memcpy(acc_out, tmp, ih * 4);
        int prep = 0;
        ln_mul(0, acc, &Q->ik, xn[k], xq1, &prep, 1, ih, d);
        for (int i = 0; i < ih; i++) tmp[i] += acc[i];
    }
    for (int i = 0; i < ih; i++) key_out[i] = tmp[i] / q->ratio;
    rmsnorm(key_out, key_out, Q->ikn, ih, c->eps);
    q4_rope(m, key_out, pos + kc - (q->ratio - 1));
}
/* atencao de um token na placa (q4g_att_tok) para as K posicoes: q/k/v (e q do indexador) xK, o resto por posicao */
static int q4s_att(Model *m, int l, int pos, int K) {
    const Config *c = &m->cfg;
    const Q4 *q = m->q4;
    Q4Gl *G = &q4g.l[l];
    const int d = c->dim, hd = c->hd, nh = c->n_heads, qd = nh * hd, kvd = c->n_kv * hd;
    const int nrot = c->rope_dim > 0 && c->rope_dim < hd ? c->rope_dim : hd;
    const float scale = c->kq_mul / sqrtf((float)hd);
    int ok = q4s_mv(&G->q, QF_XN, QF_QG, 0, 0, K) && q4s_mv(&G->k, QF_XN, QF_KB, 0, 0, K) && q4s_mv(&G->v, QF_XN, QF_VB, 0, 0, K);
    for (int k = 0; k < K && ok; k++) ok = kvk_buf_copy(q4s.al[QF_XA][k], 0, q4s.al[QF_XN][k], 0, (size_t)d * 4);
    if (q4g.tmode == 1) {
        for (int k = 0; k < K && ok; k++) {
            const KvkBuf ab[15] = { q4s.al[QF_QG][k], q4s.al[QF_KB][k], q4s.al[QF_VB][k], q4g.grid, q4g.grid, q4g.grid, G->kc, G->vc, q4g.att, q4s.al[QF_DO][k],
                                    q4g.freq, G->qn, G->kn, q4s.al[QF_META][k], q4g.part };
            const struct { int base, ctx, hd, kvd, group, neox, has_bias, norm, d; float scale, eps; int chunk, nchunk, nrot, qst, gate; } ap =
                { 0, q4g.actx, hd, kvd, nh / c->n_kv, 1, 0, 2, qd, scale, c->eps, q4g.chunk, q4g.nchunk, nrot, 2 * hd, 1 };
            ok = kvk_dispatch(q4g.a1f, ab, 15, &ap, sizeof ap, (uint32_t)nh, (uint32_t)q4g.nchunk, 1);
            if (q4g.nchunk > 1) {
                const KvkBuf pb[2] = { q4g.part, q4s.al[QF_DO][k] };
                const struct { int hd, nchunk; } rp2 = { hd, q4g.nchunk };
                ok = ok && kvk_dispatch(q4g.a1r, pb, 2, &rp2, sizeof rp2, (uint32_t)nh, 1, 1);
            }
        }
        return ok && q4s_mv(&G->o, QF_DO, QF_Y, 0, 0, K);
    }
    for (int k = 0; k < K && ok; k++) {
        const KvkBuf io[12] = { q4s.al[QF_Q1][k], q4s.al[QF_KB][k], q4s.al[QF_VB][k], q4g.grid, q4g.grid, q4g.grid, G->kc, G->vc, q4g.freq, q4s.al[QF_QG][k], G->qn, G->kn };
        const struct { int base, pos0, hd, neox, has_bias, d, kvd, norm, B; float eps; int nrot, qst; } pc =
            { 0, pos + k, hd, 1, 0, qd, kvd, 2, 1, c->eps, nrot, 2 * hd };
        ok = kvk_dispatch(q4g.bpost, io, 12, &pc, sizeof pc, (uint32_t)((qd / 2 + kvd / 2 + kvd + 127) / 128), 1, 1);
    }
    const Q4L *Ql = &q->l[l];
    const int ih = q->ihd, rh = c->rope_dim / 2;
    ok = ok && q4s_mv(&G->iq, QF_XN, QF_IQ1, 0, 0, K);
    /* bloco que fecha dentro da passada (posicao kc): antes dela as somas da CPU, depois dela a chave da CPU */
    int kc = -1;
    for (int k = 0; k < K; k++) if ((pos + k) % q->ratio == q->ratio - 1) { kc = k; break; }
    for (int k = 0; k < K && ok; k++) {
        const int p = pos + k;
        int scap = q->ibudget + q->ratio;
        if (p + 1 < scap) scap = p + 1;
        if (k == kc || (kc >= 0 && k == kc + 1)) {
            /* as somas (k == kc > 0) e a chave (k == kc + 1) saem das entradas xn das posicoes do bloco ate kc */
            if (k == kc + 1 || kc > 0) {
                const int n = kc + 1;
                const KvkBuf *rb = q4s.al[QF_XN];
                void *rd[Q4S_KMAX]; size_t rn[Q4S_KMAX];
                for (int j = 0; j < n; j++) { rd[j] = q4s.xa[j]; rn[j] = (size_t)d * 4; }
                ok = kvk_buf_readv(rb, rd, rn, n);
                q4s.splits++;
                float *acc = xalloc((size_t)ih, 4), *key = xalloc((size_t)ih, 4);
                const float *xs[Q4S_KMAX];
                for (int j = 0; j < n; j++) xs[j] = q4s.xa[j];
                q4s_blk_cpu(m, l, pos, kc, xs, acc, key);
                const int kst = c->ctx / q->ratio + 1; (void)kst;
                if (k == kc && kc > 0) ok = ok && kvk_buf_write_q(q4g.iac, (size_t)Ql->ia * ih * 4, acc, (size_t)ih * 4);
                if (k == kc + 1) ok = ok && kvk_buf_write_q(G->ky, (size_t)((pos + kc) / q->ratio) * ih * 4, key, (size_t)ih * 4);
                free(acc); free(key);
            }
        }
        if (k == kc) {
            const struct { int hd, ratio, blk, pos, rhalf, useacc, aofs; float eps; } pk =
                { ih, q->ratio, p / q->ratio, p - (q->ratio - 1), rh, q->ratio > 1, Ql->ia * ih, c->eps };
            const KvkBuf kb[5] = { q4s.al[QF_IK1][k], q4g.iac, G->ikn, q4g.freq, G->ky };
            ok = ok && q4g_mv(&G->ik, q4s.al[QF_XN][k], q4s.al[QF_IK1][k], 0) && kvk_dispatch(q4g.ikey, kb, 5, &pk, sizeof pk, 1, 1, 1);
            q4g.n_tkey++;
        }
        {   const KvkBuf io[6] = { q4s.al[QF_IQ1][k], G->ky, G->iqn, q4g.freq, q4g.bsel, q4g.bns };
            const struct { int B, pos0, nh, hd, ratio, top, scap, rhalf; float eps; } pi = { 1, p, q->in, ih, q->ratio, q->ibudget / q->ratio, scap, rh, c->eps };
            const int nbk = (p + 1) / q->ratio;
            if (q4g.isc.p && q4g.irk.p && q4g.iou.p && nbk > pi.top && nbk <= 2048 && 256 % q->in == 0) {
                const KvkBuf io7[7] = { q4s.al[QF_IQ1][k], G->ky, G->iqn, q4g.freq, q4g.bsel, q4g.bns, q4g.iscg };
                const int bb = 256 / q->in;
                ok = ok && kvk_dispatch(q4g.isc, io7, 7, &pi, sizeof pi, (uint32_t)((nbk + bb - 1) / bb), 1, 1);
                ok = ok && q4g_isel_pick(io7, &pi, sizeof pi, nbk);
                q4g.n_isplit++;
            } else ok = ok && kvk_dispatch(q4g.isel, io, 6, &pi, sizeof pi, 1, 1, 1); }
        {   const int nck = (scap + 63) / 64 < Q4_SCK ? (scap + 63) / 64 : Q4_SCK;
            ok = ok && q4g_sel_core(q4s.al[QF_Q1][k], q4s.al[QF_QG][k], G, scap, 1, nck, q4s.al[QF_DO][k], scale, nh, hd, kvd, c->n_kv); }
        q4g.n_tsp++;
    }
    return ok && q4s_mv(&G->o, QF_DO, QF_Y, 0, 0, K);
}
/* n-gramas: linhas da tabela de cada posicao (historico de tokens daquela posicao) e a parte da placa */
static void q4s_hist(Q4 *q, const int *toks, int k) {
    const int cl = q->ng - 1;
    memcpy(q->hist, q4s.hist0, sizeof q->hist);
    for (int j = 0; j < k; j++) { memmove(q->hist, q->hist + 1, (cl - 1) * sizeof(int)); q->hist[cl - 1] = toks[j]; }
}
static int q4s_ple_rows(Model *m, const int *toks, int K) {
    Q4 *q = m->q4;
    int ok = kvk_flush();
    for (int k = 0; k < K && ok; k++) {
        q4s_hist(q, toks, k);
        q4s_use(k);
        ok = q4g_ple_rows(toks[k]);
    }
    q4s_hist(q, toks, 0);
    return ok;
}
static int q4s_ple_emit(int K) {
    const size_t D = (size_t)q4g.R * q4g.d;
    int ok = 1;
    if (q4g.pmv) ok = q4s_mv(&q4g.pK, QF_PE, QF_PKV, 0, 0, K) && q4s_mv(&q4g.pV, QF_PE, QF_PKV, (int)D, 0, K);
    for (int k = 0; k < K && ok; k++) {
        const KvkBuf b[5] = { q4s.al[QF_X][k], q4s.al[QF_PKV][k], q4g.pw, q4g.pr, q4s.al[QF_META][k] };
        const float eps = q4g.peps;
        q4g.n_ple++;
        ok = kvk_dispatch(q4g.ple, b, 5, &eps, 4, (uint32_t)q4g.R, 1, 1);
    }
    return ok;
}
/* misturador da camada l para as K posicoes (DeltaNet ou atencao na placa) */
static int q4s_mixer(Model *m, int l, int pos, int K) {
    const Layer *L = &m->layers[l];
    return L->lin ? q4s_dn(m, L, K) : q4s_att(m, l, pos, K);
}
/* escrita do feed-forward da camada l - 1 (y) nos ramos, n-gramas, leitura e misturador da camada l (q4g_emit_rec) */
static int q4s_emit(Model *m, int l, int pos, int K) {
    const Q4Gl *G = &q4g.l[l];
    int ok = 1;
    for (int k = 0; k < K && ok; k++) ok = q4s_write(k, QF_Y, QF_IF);
    if (ok && l == m->q4->ple_l && m->q4->n_ple) ok = q4s_ple_emit(K);
    return ok && q4s_read(&G->dA, &G->uA, G->nA, QF_IA, m->cfg.eps, K) && q4s_mixer(m, l, pos, K);
}

/* ---- especialistas da camada l para as K posicoes: spv_moe (vk_spec.c) com a escrita nos ramos e o q4fin do q4g_token ---- */
static int q4s_emit_cb(Model *m, int l, void *cx) {
    const int *a = cx;
    if (l < m->cfg.n_layers) return q4s_emit(m, l, a[0], a[1]);
    int ok = 1;
    for (int k = 0; k < a[1] && ok; k++) ok = q4s_write(k, QF_Y, QF_IF);
    return ok;
}
static int q4s_moe(Model *m, const Layer *L, int l, int pos, int K, int nxt) {
    static SpvMoe a;
    int cx[2] = { pos, K };
    a.K = K; a.lgx = q4g.l[l].rt.ok; a.acc = 0; a.defer = q4g.defer && nxt; a.emit = q4s_emit_cb; a.post = NULL; a.cx = cx; a.fin = 1;
    for (int k = 0; k < K; k++) {
        a.in[k] = q4s.al[QF_XN][k]; a.out[k] = q4s.al[QF_Y][k]; a.hb[k] = q4s.al[QF_HB][k]; a.bt[k] = q4s.al[QF_BT][k];
        a.meta[k] = q4s.al[QF_VMETA][k]; a.hs[k] = vkg.dummy; a.xb[k] = q4s.xb[k];
    }
    const int ok = spv_moe(m, L, l, &a);
    for (int k = 0; k < K; k++) { q4s.fon[k] = a.fon[k]; q4s.fwoff[k] = a.fwoff[k]; q4s.fk[k] = a.fk[k]; }
    return ok;
}

/* condicoes da passada a partir de pos (as mesmas do q4g_token em cada posicao, e um regime so) */
static int q4s_mode(const Model *m, int p) {
    const Q4 *q = m->q4;
    const int a1 = q4g.att1 && p < q4g.actx && (p + 1) / q->ratio <= q->ibudget / q->ratio;
    const int sp = !a1 && q4g.att1 && q4g.tsp && p < q4g.kcap && (p + 1) / q->ratio <= 2048 && q->ibudget + q->ratio <= 4096;
    return a1 ? 1 : sp ? 2 : 0;
}
static int q4s_can(Model *m, int pos, int K) {
    const Config *c = &m->cfg;
    if (!q4g.on || !q4g.exp || vk_dstats || K < 2 || K > Q4S_KMAX || pos + K > c->ctx) return 0;
    if (!q4s_build(m) || K > q4s.kmax) return 0;
    const int md = q4s_mode(m, pos);
    if (!md || q4s_mode(m, pos + K - 1) != md) return 0;
    for (int l = 0; l < c->n_layers; l++) {
        const Q4Gl *G = &q4g.l[l];
        if (!G->sh) return 0;
        if (!m->layers[l].lin && !G->att) return 0;
    }
    /* o bloco do indice fecha no maximo uma vez dentro da passada (K <= ratio) */
    if (md == 2 && K > m->q4->ratio) return 0;
    return 1;
}

/* fotos para desfazer */
static void q4s_snap(Model *m, int pos, int K) {
    Q4 *q = m->q4;
    int ok = spv_dn_snap(m, &q4g.dn, q4s.sst, q4s.sring);
    if (ok && q->n_ple && q4g.pr.b) {
        const size_t D = (size_t)q4g.R * q4g.d, S = (size_t)(q->pk - 1) * q->ng;
        for (int k = 0; k < K && ok; k++) ok = kvk_buf_copy(q4s.prs, (size_t)k * D * 4, q4g.pr, (size_t)((pos + k) % S) * D * 4, D * 4);
    }
    if (!ok) die("qwen4exp: falha na foto da passada");
    spv_heat_snap(m);
    if (q4s.na) memcpy(q4s.acc0, q->iacc, (size_t)q4s.na * q->ihd * sizeof(float));
    memcpy(q4s.hist0, q->hist, sizeof q->hist);
}

/* a passada: logits de cada posicao em q4s.lg [K][vocab] (com o softcap), entrada final em q4s.xo */
static void logit_softcap(const Model *m, float *lg);
static void q4s_pass(Model *m, const int *toks, int K, int pos) {
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const int d = c->dim, D = q->R * d, V = c->vocab, qd = c->n_heads * c->hd, kvd = c->n_kv * c->hd;
    static XQ xqs[1];
    const double t0 = now_sec();
    if (!q4g.loc) { q4g_sync(m, pos, 1); q4g.loc = 1; }
    if (q->n_ple && !q4g.ploc) { q4g_ple_sync(pos, 1); q4g.ploc = 1; q4g.ppos = pos; }
    const int md = q4s_mode(m, pos);
    q4g.tpos = pos; q4g.tmode = md;
    if (q4g.kvn > pos) q4g.kvn = pos;
    if (q4g.kvn < pos && !q4g_kv_up(m, q4g.kvn, pos)) die("qwen4exp: falha ao copiar o cache KV para a placa");
    q4g.kvn = pos + K;
    if (md == 2) {      /* chaves do indice e somas abertas como o q4g_token na primeira posicao */
        const int nb0 = pos / q->ratio, ih = q->ihd, kst = c->ctx / q->ratio + 1;
        int lo = q4g.ikup < q4_ikdirty ? q4g.ikup : q4_ikdirty, ok0 = 1;
        if (lo > nb0) lo = nb0;
        for (int l = 0; l < c->n_layers && ok0; l++)
            if (!m->layers[l].lin && nb0 > lo)
                ok0 = kvk_buf_write_q(q4g.l[l].ky, (size_t)lo * ih * 4, q->ikey + ((size_t)q->l[l].ia * kst + lo) * ih, (size_t)(nb0 - lo) * ih * 4);
        if (ok0 && pos % q->ratio == q->ratio - 1) ok0 = kvk_buf_write_q(q4g.iac, 0, q->iacc, (size_t)q4s.na * ih * 4);
        if (!ok0) die("qwen4exp: falha ao copiar as chaves do indice para a placa");
        q4g.ikup = nb0; q4_ikdirty = 1 << 30;
    }
    q4s_snap(m, pos, K);
    q4s_enter();
    memset(q4s.fon, 0, sizeof q4s.fon);
    float *X = q4_scr(20, D);
    int ok = 1;
    for (int k = 0; k < K && ok; k++) {
        embed_row(m, X, toks[k]);
        for (int r = 1; r < q->R; r++) memcpy(X + (size_t)r * d, X, d * sizeof(float));
        const int mt[4] = { pos + k, 0, 0, 0 };
        ok = kvk_buf_write_q(q4s.al[QF_X][k], 0, X, (size_t)D * 4) && kvk_buf_write_q(q4s.al[QF_META][k], 0, mt, 16);
    }
    if (ok && q->n_ple && q->ple_l == 0) ok = q4s_ple_rows(m, toks, K);
    for (int l = 0; l < c->n_layers && ok; l++) {
        const Layer *L = &m->layers[l];
        Q4Gl *G = &q4g.l[l];
        q4s_li = L->lin ? L->lin_i : -1;
        if (l == 0) {
            if (q->ple_l == 0 && q->n_ple) ok = q4s_ple_emit(K);
            ok = ok && q4s_read(&G->dA, &G->uA, G->nA, QF_IA, c->eps, K) && q4s_mixer(m, 0, pos, K);
        }
        ok = ok && q4s_write_read_f(G, c->eps, K);
        if (ok && l + 1 == q->ple_l && q->n_ple) ok = q4s_ple_rows(m, toks, K);
        if (ok && G->rt.ok) ok = q4s_mv(&G->rt, QF_XN, QF_XN, d, 0, K);
        const int ka = !L->lin && G->att && q4g.tmode;
        KvkBuf rb[5 * Q4S_KMAX]; void *rd[5 * Q4S_KMAX]; size_t rn[5 * Q4S_KMAX];
        int nr = 0;
        for (int k = 0; k < K; k++) {
            rb[nr] = q4s.al[QF_XN][k]; rd[nr] = q4s.xb[k]; rn[nr++] = (size_t)(d + (G->rt.ok ? c->n_expert : 0)) * 4;
            if (ka) {
                rb[nr] = q4s.al[QF_XA][k]; rd[nr] = q4s.xa[k]; rn[nr++] = (size_t)d * 4;
                rb[nr] = q4s.al[QF_QG][k]; rd[nr] = q4s.qg[k]; rn[nr++] = (size_t)2 * qd * 4;
                rb[nr] = q4s.al[QF_KB][k]; rd[nr] = q4s.kk[k]; rn[nr++] = (size_t)kvd * 4;
                rb[nr] = q4s.al[QF_VB][k]; rd[nr] = q4s.vv[k]; rn[nr++] = (size_t)kvd * 4;
            }
        }
        ok = ok && kvk_buf_readv(rb, rd, rn, nr);
        /* compartilhado: par gate/up, portao e down xK, soma nos ramos por posicao */
        ok = ok && q4s_gmv(&L->sg, QF_XN, QF_SHH, c->hidden, d, 1, 0, K) && q4s_mv(&G->sw, QF_XN, QF_SHS, d, 0, K) && q4s_mv(&G->sd, QF_SHH, QF_SHS, 0, 0, K);
        for (int k = 0; k < K && ok; k++) ok = q4g_hc(5, q4s.al[QF_SHS][k], q4s.al[QF_IF][k], q4s.al[QF_X][k], 0, (uint32_t)(((size_t)q4g.R * d + 255) / 256));
        ok = ok && kvk_flush();
        if (!ok) break;
        if (ka) {
            const int ia = q->l[l].ia, ih = q->ihd;
            for (int k = 0; k < K; k++) {
                int pz = 0;
                q4_att_keys(m, l, q4s.xa[k], q4s.qg[k], q4s.kk[k], q4s.vv[k], q4s.qq, pos + k, 1, xqs, &pz);
                if (q4s.na) memcpy(q4s.accs + ((size_t)k * q4s.na + ia) * ih, q->iacc + (size_t)ia * ih, (size_t)ih * 4);
            }
        }
        if (layer_tap) for (int k = 0; k < K; k++) layer_tap(l, pos + k, q4s.xb[k]);
        ok = q4s_moe(m, L, l, pos, K, l + 1 < c->n_layers);
    }
    q4s_li = -1;
    ok = ok && q4s_read(&q4g.dO, &q4g.uO, q4g.nO, QF_IA, c->eps, K);
    if (ok) {
        const Mat *W = &m->lm_head;
        ok = q4s_gmv(W, QF_XN, QF_LG, V, d, 0, 0, K);
        KvkBuf rb[2 * Q4S_KMAX]; void *rd[2 * Q4S_KMAX]; size_t rn[2 * Q4S_KMAX];
        for (int k = 0; k < K; k++) {
            rb[2 * k] = q4s.al[QF_XN][k]; rd[2 * k] = q4s.xo + (size_t)k * d; rn[2 * k] = (size_t)d * 4;
            rb[2 * k + 1] = q4s.al[QF_LG][k]; rd[2 * k + 1] = q4s.lg + (size_t)k * V; rn[2 * k + 1] = (size_t)V * 4;
        }
        ok = ok && kvk_buf_readv(rb, rd, rn, 2 * K);
    }
    q4s_leave();
    if (!ok) die("qwen4exp: falha na passada de K posicoes em Vulkan");
    for (int k = 0; k < K; k++) logit_softcap(m, q4s.lg + (size_t)k * V);
    q4g_pos = pos + K; q4g.ppos = pos + K; q4g.tmode = 0;
    q4s_hist(q, toks, K);
    q4s.pend = 1; q4s.K = K; q4s.pos = pos; q4s.used = 1;
    memcpy(q4s.toks, toks, (size_t)K * sizeof(int));
    q4s.passes[K]++; q4s.t_pass[K] += now_sec() - t0;
}

/* fica com as n primeiras posicoes da passada pendente (1 <= n <= K) e desfaz o resto */
static void q4s_keep(Model *m, int n) {
    if (!q4s.pend) return;
    const Config *c = &m->cfg;
    Q4 *q = m->q4;
    const int K = q4s.K, pos = q4s.pos;
    q4s.pend = 0;
    if (n > K) n = K;
    if (n < 1) n = 1;
    q4s.kept[n]++;
    memcpy(m->x, q4s.xo + (size_t)(n - 1) * c->dim, (size_t)c->dim * sizeof(float));
    spv_cache_commit(m, K, n);       /* calor, carimbos, relogio, contadores e pedidos a carregadora como depois de n tokens sozinhos */
    if (n == K) return;
    const double t0 = now_sec();
    q4s.rollbacks++;
    int ok = 1;
    /* DeltaNet: foto de volta e o passo das n primeiras com as entradas guardadas */
    {   KvkBuf (*const in[3])[SPV_KMAX] = { q4s.dal[QD_QKV], q4s.dal[QD_Z], q4s.dal[QD_AB] };
        ok = spv_dn_back(m, &q4g.dn, q4s.sst, q4s.sring, n, in, q4s.al[QF_DO], q4s.al[QF_META]); }
    /* anel dos n-gramas: as vagas das posicoes desfeitas voltam */
    if (ok && q->n_ple && q4g.pr.b) {
        const size_t D = (size_t)q4g.R * q4g.d, S = (size_t)(q->pk - 1) * q->ng;
        for (int k = n; k < K && ok; k++) ok = kvk_buf_copy(q4g.pr, (size_t)((pos + k) % S) * D * 4, q4s.prs, (size_t)k * D * 4, D * 4);
    }
    ok = ok && kvk_flush();
    if (!ok) die("qwen4exp: falha ao desfazer a passada");
    /* somas abertas do indice depois da posicao n - 1 */
    if (q4s.na && q4s_mode(m, pos) != 0) memcpy(q->iacc, q4s.accs + (size_t)(n - 1) * q4s.na * q->ihd, (size_t)q4s.na * q->ihd * sizeof(float));
    q4s_hist(q, q4s.toks, n);
    q4g.kvn = pos + n; q4g_pos = pos + n; q4g.ppos = pos + n;
    q4s.t_roll += now_sec() - t0;
}

/* variantes xK dos produtos (pesos lidos uma vez para as K posicoes); a conta de cada posicao e a do kernel de um token */
static int q4s_noxk(void) { static int v = -1; if (v < 0) v = getenv("KATANA_SPEC_XK") && atoi(getenv("KATANA_SPEC_XK")) == 0; return v; }
static const uint32_t *const q4s_qspv[9] = { 0, 0, q4mv_x2_spv, q4mv_x3_spv, q4mv_x4_spv, q4mv_x5_spv, q4mv_x6_spv, q4mv_x7_spv, q4mv_x8_spv };
static const size_t q4s_qspvn[9] = { 0, 0, sizeof q4mv_x2_spv, sizeof q4mv_x3_spv, sizeof q4mv_x4_spv, sizeof q4mv_x5_spv, sizeof q4mv_x6_spv, sizeof q4mv_x7_spv, sizeof q4mv_x8_spv };
static struct { uint32_t t, wide, nx; KvkPipe p; } q4s_px[64]; static int q4s_npx;      /* pipelines xK do q4mv; fora da funcao para o q4s_gpu_forget */
static int q4s_xk(const Q4Gm *g, int fx, int fo, int oofs, int k0, int k1) {
    const int nx = k1 - k0;
    if (k0 || nx < 2 || nx > 8 || q4s_noxk() || !q4s.base[fx].b || !q4s.base[fo].b) return 0;
    for (int i = 0; i < g->n; i++) if (g->w[i]->lr) return 0;      /* adaptador: um q4g_mv por posicao, que o soma */
    const int xst = (int)(q4s.st[fx] / 4), ost = (int)(q4s.st[fo] / 4);
    if (g->b.b) {
        const uint32_t t = q4g_t(g->w[0]);
        if (t != T_Q8_0 && t != T_BF16 && t != T_F32) return 0;
        KvkPipe *pp = NULL;
        for (int i = 0; i < q4s_npx; i++) if (q4s_px[i].t == t && q4s_px[i].wide == (uint32_t)g->wide && q4s_px[i].nx == (uint32_t)nx) pp = &q4s_px[i].p;
        if (!pp) {
            if (q4s_npx == 64) return 0;
            const uint32_t id[2] = { 0, 1 }, val[2] = { t, (uint32_t)g->wide };
            q4s_px[q4s_npx].p = kvk_pipe_create(q4s_qspv[nx], q4s_qspvn[nx], 4, 24, id, val, 2);
            if (!q4s_px[q4s_npx].p.p) return 0;
            q4s_px[q4s_npx].t = t; q4s_px[q4s_npx].wide = (uint32_t)g->wide; q4s_px[q4s_npx].nx = (uint32_t)nx;
            pp = &q4s_px[q4s_npx++].p;
        }
        const KvkBuf b[4] = { g->b, q4s.base[fx], q4s.base[fo], q4g.grid };
        const int pc[6] = { g->tot, g->rw, oofs, g->cols, xst, ost };
        return kvk_dispatch(*pp, b, 4, pc, sizeof pc, (uint32_t)g->groups, 1, 1);
    }
    for (int i = 0; i < g->n; i++) { const uint32_t t = gpu_kind(g->w[i]); if (t != T_Q8_0 && t != T_BF16) return 0; }
    int ok = 1;
    for (int i = 0; i < g->n && ok; oofs += g->rows[i], i++) {
        const Mat *W = g->w[i];
        ok = vk_gmv_xk(gpu_kind(W), *(const KvkBuf *)W->gbuf, q4s.base[fx], q4s.base[fo], g->rows[i], g->cols, 0, W->gs, W->go, oofs, nx, xst, ost);
    }
    return ok;
}
/* o dispositivo Vulkan vai ser destruido (gpu_suspend, ainda com ele vivo): apelidos, buffer proprio e pipelines xK somem com
   ele; a proxima passada monta tudo de novo (q4s_build). A passada pendente ja foi fechada (q4_state_home) */
static void q4s_gpu_forget(Model *m) {
    if (q4s.tried) q4s_free(m);
    q4s_drop_own();
    q4s.tried = q4s.ok = q4s.kmax = 0; q4s.tgb = 0; q4s.tdb = 0; q4s.pend = 0;
    memset(q4s_px, 0, sizeof q4s_px); q4s_npx = 0;
}
static int q4s_gmv_xk(const Mat *W, int fx, int fo, int rows, int cols, int pair, int k0, int k1) {
    const int nx = k1 - k0;
    if (k0 || nx < 2 || q4s_noxk() || !q4s.base[fx].b || !q4s.base[fo].b || (pair && W->lr)) return 0;
    return vk_gmv_xk(gpu_kind(W), *(const KvkBuf *)W->gbuf, q4s.base[fx], q4s.base[fo], rows, cols, pair, pair ? 1 : W->gs, pair ? 0 : W->go, 0, nx,
                     (int)(q4s.st[fx] / 4), (int)(q4s.st[fo] / 4));
}

/* operacoes do driver comum (spec.c) */
static Model *q4s_m;
static int q4s_ops_can(Model *m, int pos, int K) { while (K >= 2 && !q4s_can(m, pos, K)) K--; return K >= 2 ? K : 0; }
static void q4s_ops_pass(Model *m, const int *toks, int K, int pos) { q4s_m = m; q4s_pass(m, toks, K, pos); }
static void q4s_ops_keep(Model *m, int n) { q4s.pend = 1; q4s_keep(m, n); }
static const float *q4s_ops_row(int k) { return q4s.lg + (size_t)k * q4s_m->cfg.vocab; }
static const SpecOps q4s_ops = { q4s_ops_can, q4s_ops_pass, q4s_ops_keep, q4s_ops_row };
