/* ============================ trellis: codificador de imagem e transformador de fluxo na placa (Vulkan) ===============================
 * O mesmo desenho de tlflow_cu.c para placas sem CUDA (camada kvk): as duas redes inteiras na placa, o fluxo residual nasce la,
 * atravessa os blocos e so a saida volta ao hospedeiro. A CUDA continua na frente quando existe (tlc_flow/tlc_dino sao chamados antes);
 * a CPU e a reserva das duas.
 *   - produtos: o kernel de matriz cooperativa do motor (vk/shaders/mm.comp) em variantes proprias (ativacao F32 em duas partes fp16,
 *     peso de 16 bits exato numa so), WT=6 para BF16 (fluxo) e WT=7 para F16 (codificador); sem matriz cooperativa, o ladrilho por registro. Os pesos sobem
 *     como estao no GGUF, so entrelacados de 32 em 32 linhas (o layout do mm.comp), e ficam residentes na VRAM enquanto couberem no
 *     orcamento; os que nao cabem sobem a cada uso para duas vagas de passagem;
 *   - o resto do bloco: vk/shaders/tlfv_*.comp: norma (ja transposta para o produto), vies + rms + RoPE das cabecas nos dois
 *     emparelhamentos, vies + GELU nas duas formas, soma no residual com portao, produto estreito F32 (entrada e saida) e a atencao de
 *     N consultas contra M chaves com cabecas de 64 ou 128 (softmax online, sem matriz N x M), gravada por cima das consultas.
 * Tudo o que e ativacao fica em F32. Inteiros [fichas][dim] ficam o fluxo residual e Q K V (16 bytes por valor de ficha: 24,6 KB por
 * ficha no fluxo de 1536); os produtos andam em blocos de ate 1024 linhas.
 *
 * tlfv_flow e tlfv_dino devolvem 1 se fizeram a conta; 0 = sem Vulkan utilizavel, forma que os kernels nao cobrem, peso fora da faixa
 * do fp16 ou falta de VRAM: quem chamou segue na CPU. KATANA_TRELLIS_GPU=0, KATANA_CPU=1 ou KATANA_BACKEND diferente de vulkan
 * desligam; KATANA_BACKEND=vulkan desliga a CUDA e deixa este caminho sozinho. KATANA_TRELLIS_VRAM_MB limita a VRAM planejada.
 *
 * Estado: ver docs/trellis.md (o que foi comparado com a CPU e com a CUDA, e em que tamanho). */

#include "vk/shaders/tlfv_ln.h"
#include "vk/shaders/tlfv_head.h"
#include "vk/shaders/tlfv_gelu.h"
#include "vk/shaders/tlfv_axpy.h"
#include "vk/shaders/tlfv_mat.h"
#include "vk/shaders/tlfv_att64.h"
#include "vk/shaders/tlfv_att128.h"
#include "vk/shaders/tlfv_mm6_64.h"
#include "vk/shaders/tlfv_mm6_32.h"
#include "vk/shaders/tlfv_mm6_64t.h"
#include "vk/shaders/tlfv_mm6_32t.h"
#include "vk/shaders/tlfv_mm7_64.h"
#include "vk/shaders/tlfv_mm7_32.h"
#include "vk/shaders/tlfv_mm7_64t.h"
#include "vk/shaders/tlfv_mm7_32t.h"

enum { FB_Z, FB_XT, FB_H, FB_H2, FB_Q, FB_K, FB_V, FB_C, FB_CS, FB_SN, FB_MOD, FB_IN, FB_OUT, FB_N };
enum { TLFV_NW = 640, TLFV_NONE = 0xffffffffu };
typedef struct { const SdgInfo *t; KvkBuf b; size_t bytes, wpr; int state, f16; } TlfvW;      /* state: 0 nao visto, 1 residente, 2 por passagem, -1 nao serve */
static struct {
    int tried, on, off, fails, coop, bn;        /* off: desligado por quem chama (comparacao com a CPU); bn: fichas por ladrilho do produto */
    KvkPipe ln, head, gelu, axpy, mat, att[2], mm[2];      /* att[cabeca de 128]; mm[peso F16] */
    KvkBuf b[FB_N]; size_t cap[FB_N];
    KvkBuf small; const uint8_t *model;         /* vetores pequenos do modelo aberto e de quem sao os pesos da placa */
    TlfvW w[TLFV_NW]; int nw;
    KvkBuf stg[2]; size_t stgcap[2];
    size_t wbytes, limit, maxw; double streamed;
    int *co, nco;                               /* coordenadas das tabelas de RoPE que estao na placa */
    char name[256];
    double t_net, flop; int calls;
} g_tlfv;

#define TLFV_PAD(n) (((n) + 63) / 64 * 64)
#define FB(i) g_tlfv.b[FB_##i]

static int tlfv_on(void) {
    if (g_tlfv.off) return 0;
    if (g_tlc.tried && g_tlc.on) return 0;      /* ha CUDA: uma falha de passagem dela vai para a CPU, sem abrir uma segunda camada na mesma VRAM */
    if (g_tlfv.tried) return g_tlfv.on;
    g_tlfv.tried = 1;
    const char *e = getenv("KATANA_TRELLIS_GPU"), *c = getenv("KATANA_CPU"), *be = getenv("KATANA_BACKEND");
    if ((e && !atoi(e)) || (c && atoi(c)) || (be && *be && strcmp(be, "vulkan"))) return 0;
    const int mine = !kvk_active();             /* so desfaz a camada quem a abriu */
    KvkInfo I;
    if (!kvk_init(&I)) { fprintf(stderr, "trellis: Vulkan indisponivel (%s)\n", kvk_error()); return 0; }
    const char *why = NULL;
    if (!I.fp16 || !I.storage16) why = "a placa nao tem fp16 nos shaders";
    else if (I.max_shared < 32768 || I.max_wg_invocations < 256) why = "memoria partilhada dos shaders abaixo de 32 KB";
    if (!why) {
        for (int i = 0; i < I.n_coop; i++)
            if (I.coop[i].m == 16 && I.coop[i].n == 16 && I.coop[i].k == 16 && I.coop[i].a_type == 0 && I.coop[i].b_type == 0 && I.coop[i].c_type == 1 && I.coop[i].r_type == 1 && I.coop[i].scope == 3) g_tlfv.coop = 1;
        if (!I.coopmat || getenv("KATANA_VK_FORCE_TILED")) g_tlfv.coop = 0;
        g_tlfv.bn = I.max_shared >= 35840 ? 64 : 32;         /* o ladrilho 64x64 pede 35 KB de memoria partilhada; o 64x32, 23 KB */
        g_tlfv.ln = kvk_pipe_create(tlfv_ln_spv, sizeof tlfv_ln_spv, 3, 40, NULL, NULL, 0);
        g_tlfv.head = kvk_pipe_create(tlfv_head_spv, sizeof tlfv_head_spv, 5, 36, NULL, NULL, 0);
        g_tlfv.gelu = kvk_pipe_create(tlfv_gelu_spv, sizeof tlfv_gelu_spv, 2, 16, NULL, NULL, 0);
        g_tlfv.axpy = kvk_pipe_create(tlfv_axpy_spv, sizeof tlfv_axpy_spv, 4, 24, NULL, NULL, 0);
        g_tlfv.mat = kvk_pipe_create(tlfv_mat_spv, sizeof tlfv_mat_spv, 3, 32, NULL, NULL, 0);
        g_tlfv.att[0] = kvk_pipe_create(tlfv_att64_spv, sizeof tlfv_att64_spv, 3, 20, NULL, NULL, 0);
        g_tlfv.att[1] = kvk_pipe_create(tlfv_att128_spv, sizeof tlfv_att128_spv, 3, 20, NULL, NULL, 0);
        const int w64 = g_tlfv.bn == 64;
#define TLFV_MM(T) (g_tlfv.coop ? (w64 ? kvk_pipe_create(tlfv_mm##T##_64_spv, sizeof tlfv_mm##T##_64_spv, 3, 32, NULL, NULL, 0) : kvk_pipe_create(tlfv_mm##T##_32_spv, sizeof tlfv_mm##T##_32_spv, 3, 32, NULL, NULL, 0)) \
                                : (w64 ? kvk_pipe_create(tlfv_mm##T##_64t_spv, sizeof tlfv_mm##T##_64t_spv, 3, 32, NULL, NULL, 0) : kvk_pipe_create(tlfv_mm##T##_32t_spv, sizeof tlfv_mm##T##_32t_spv, 3, 32, NULL, NULL, 0)))
        g_tlfv.mm[0] = TLFV_MM(6); g_tlfv.mm[1] = TLFV_MM(7);
#undef TLFV_MM
        if (!g_tlfv.ln.p || !g_tlfv.head.p || !g_tlfv.gelu.p || !g_tlfv.axpy.p || !g_tlfv.mat.p || !g_tlfv.att[0].p || !g_tlfv.att[1].p || !g_tlfv.mm[0].p || !g_tlfv.mm[1].p) why = kvk_error();
    }
    if (why) {
        fprintf(stderr, "trellis: o caminho Vulkan nao entra (%s); segue na CPU\n", why);
        KvkPipe *all[] = { &g_tlfv.ln, &g_tlfv.head, &g_tlfv.gelu, &g_tlfv.axpy, &g_tlfv.mat, &g_tlfv.att[0], &g_tlfv.att[1], &g_tlfv.mm[0], &g_tlfv.mm[1] };
        for (int i = 0; i < 9; i++) kvk_pipe_destroy(all[i]);
        if (mine) kvk_shutdown();
        return 0;
    }
    snprintf(g_tlfv.name, sizeof g_tlfv.name, "%s", I.name);
    uint64_t bud = kvk_vram_budget(); if (!bud) bud = I.vram_bytes;
    fprintf(stderr, "trellis: placa %s (Vulkan%s), orcamento de VRAM %.2f GB\n", I.name, g_tlfv.coop ? ", matriz cooperativa" : ", sem matriz cooperativa", (double)bud / 1e9);
    return g_tlfv.on = 1;
}
/* quanto a camada pode ter alocado agora: 92% do orcamento do processo (sobra para o sistema e as areas de copia) */
static size_t tlfv_limit(void) {
    uint64_t b = kvk_vram_budget();
    if (!b) b = (uint64_t)3 << 30;
    { const char *e = getenv("KATANA_TRELLIS_VRAM_MB"); if (e && atoi(e) > 0 && b > (uint64_t)atoi(e) << 20) b = (uint64_t)atoi(e) << 20; }
    return (size_t)(b / 100 * 92);
}
static void tlfv_wdrop(void) {
    for (int i = 0; i < g_tlfv.nw; i++) if (g_tlfv.w[i].state == 1 && g_tlfv.w[i].b.b) kvk_buf_destroy(&g_tlfv.w[i].b);      /* os de passagem apontam para as vagas */
    g_tlfv.nw = 0; g_tlfv.wbytes = 0;
}
/* solta tudo o que e do modelo aberto (pesos e vetores na VRAM) e as ativacoes: chamar ao trocar de modelo */
static void tlfv_release(void) {
    if (!g_tlfv.tried || !g_tlfv.on || !kvk_active()) return;
    tlfv_wdrop();
    for (int i = 0; i < FB_N; i++) { if (g_tlfv.b[i].b) kvk_buf_destroy(&g_tlfv.b[i]); g_tlfv.cap[i] = 0; }
    for (int i = 0; i < 2; i++) { if (g_tlfv.stg[i].b) kvk_buf_destroy(&g_tlfv.stg[i]); g_tlfv.stgcap[i] = 0; }
    if (g_tlfv.small.b) kvk_buf_destroy(&g_tlfv.small);
    g_tlfv.model = NULL; free(g_tlfv.co); g_tlfv.co = NULL; g_tlfv.nco = 0;
}
static void tlfv_fail(const char *what) {
    kvk_wait();
    fprintf(stderr, "trellis: a placa (Vulkan) falhou em %s (%s); esta conta vai para a CPU, muito mais lenta", what, kvk_error());
    tlfv_release();
    if (++g_tlfv.fails >= 3) g_tlfv.on = 0;     /* falta de VRAM pode ser de passagem: a proxima ida tenta de novo, ate 3 vezes */
    fprintf(stderr, "%s\n", g_tlfv.on ? "" : ", e as proximas tambem");
}
/* garante need[i] bytes em cada buffer de ativacao; se nao couber ao lado dos pesos residentes, eles saem (voltam conforme o orcamento) */
static int tlfv_reserve(const size_t *need) {
    size_t add = 0, tot = 0;
    for (int i = 0; i < FB_N; i++) { if (need[i] > g_tlfv.cap[i]) add += need[i] - g_tlfv.cap[i]; tot += need[i] > g_tlfv.cap[i] ? need[i] : g_tlfv.cap[i]; }
    g_tlfv.limit = tlfv_limit();
    if (tot + ((size_t)96 << 20) > g_tlfv.limit) return 0;
    if (!add) return 1;
    if (kvk_bytes_allocated() + add + 2 * g_tlfv.maxw + ((size_t)64 << 20) > g_tlfv.limit) tlfv_wdrop();
    for (int i = 0; i < FB_N; i++) if (need[i] > g_tlfv.cap[i] && g_tlfv.b[i].b) { kvk_buf_destroy(&g_tlfv.b[i]); g_tlfv.cap[i] = 0; }
    for (int i = 0; i < FB_N; i++) if (need[i] > g_tlfv.cap[i]) {
        g_tlfv.b[i] = kvk_buf_create(need[i], KVK_USAGE_RW);
        if (!g_tlfv.b[i].b) return 0;
        g_tlfv.cap[i] = need[i];
    }
    return 1;
}

/* ---------- pesos ---------- */
/* o peso serve ao produto? 16 bits, entrada multipla de 64, saida multipla de 64 */
static const SdgInfo *tlfv_w(const SdgFile *g, int in, int out, const char *fmt, int b) {
    char nm[200]; snprintf(nm, sizeof nm, fmt, b);
    const SdgInfo *t = sdg_find(g, nm);
    return t && t->nd == 2 && (t->type == T_BF16 || t->type == T_F16) && (int)t->dim[0] == in && (int)t->dim[1] == out && in % 64 == 0 && out % 64 == 0 ? t : NULL;
}
/* BF16 tem de caber no fp16 do ladrilho: nenhum valor de 65536 para cima (nem infinito ou NaN) */
static int tlfv_range_ok(const uint8_t *d, size_t n) {
    const uint16_t *h = (const uint16_t *)d; unsigned bad = 0;
    for (size_t i = 0; i < n; i++) bad |= ((unsigned)(h[i] >> 7) & 255u) >= 143u;
    return !bad;
}
/* o peso t na placa: residente se couber no orcamento, senao enviado agora para a vaga `slot` (0 ou 1). NULL = falhou */
static const TlfvW *tlfv_weight(const SdgFile *g, const SdgInfo *t, int slot) {
    TlfvW *e = NULL;
    for (int i = 0; i < g_tlfv.nw; i++) if (g_tlfv.w[i].t == t) { e = &g_tlfv.w[i]; break; }
    if (!e) {
        if (g_tlfv.nw >= TLFV_NW) return NULL;
        e = &g_tlfv.w[g_tlfv.nw++]; memset(e, 0, sizeof *e); e->t = t;
        const size_t cols = (size_t)t->dim[0], rows = (size_t)t->dim[1];
        e->f16 = t->type == T_F16; e->wpr = cols / 2; e->bytes = (rows + 63) / 64 * 64 * e->wpr * 4;
        if (!e->f16 && !tlfv_range_ok(sdg_data(g, t), rows * cols)) { fprintf(stderr, "trellis: peso %s com valores fora da faixa do fp16\n", t->name); e->state = -1; }
    }
    if (e->state < 0) return NULL;
    if (e->state == 1) return e;
    const int rows = (int)t->dim[1], G = (rows + 63) / 64 * 2;
    uint32_t *tmp = malloc(e->bytes);
    if (!tmp) return NULL;
    FxvPack pj = { sdg_data(g, t), tmp, e->wpr * 4, e->wpr, rows };
    pool_for(fxv_pack_job, &pj, G, 1);
    int ok = 0;
    const size_t spare = (g_tlfv.stgcap[0] < g_tlfv.maxw ? g_tlfv.maxw - g_tlfv.stgcap[0] : 0) + (g_tlfv.stgcap[1] < g_tlfv.maxw ? g_tlfv.maxw - g_tlfv.stgcap[1] : 0);
    if (e->state == 0 && kvk_bytes_allocated() + e->bytes + spare + ((size_t)64 << 20) <= g_tlfv.limit) {
        e->b = kvk_buf_create(e->bytes, KVK_USAGE_RW);
        if (e->b.b && kvk_buf_write_q(e->b, 0, tmp, e->bytes)) { e->state = 1; g_tlfv.wbytes += e->bytes; ok = 1; }
        else if (e->b.b) kvk_buf_destroy(&e->b);
    }
    if (!ok) {      /* por passagem: a vaga cresce ate o maior peso do modelo */
        e->state = 2;
        if (g_tlfv.stgcap[slot] < e->bytes) {
            if (g_tlfv.stg[slot].b) kvk_buf_destroy(&g_tlfv.stg[slot]);
            const size_t want = e->bytes > g_tlfv.maxw ? e->bytes : g_tlfv.maxw;
            g_tlfv.stg[slot] = kvk_buf_create(want, KVK_USAGE_RW); g_tlfv.stgcap[slot] = g_tlfv.stg[slot].b ? want : 0;
        }
        if (g_tlfv.stg[slot].b && kvk_buf_write_q(g_tlfv.stg[slot], 0, tmp, e->bytes)) { e->b = g_tlfv.stg[slot]; g_tlfv.streamed += (double)e->bytes; ok = 1; }
    }
    free(tmp);
    return ok ? e : NULL;
}
static void tlfv_maxw(const SdgInfo *const *ws, int n) {
    g_tlfv.maxw = 0;
    for (int i = 0; i < n; i++) if (ws[i]) { const size_t b = ((size_t)ws[i]->dim[1] + 63) / 64 * 64 * (size_t)ws[i]->dim[0] * 2; if (b > g_tlfv.maxw) g_tlfv.maxw = b; }
}

/* ---------- os kernels (so gravam na fila; a espera e de quem le a saida) ---------- */
/* norma (mode 0), copia (1) ou norma gravada por linha (2) das nv linhas de X a partir de ioff (em valores); saida transposta [d][B] em Y */
static int tlfv_ln(KvkBuf X, size_t ioff, int nv, int B, KvkBuf M, uint32_t scoff, uint32_t shoff, float eps, float one, int mode, KvkBuf Y, int d) {
    struct { uint32_t d, ioff, nv, B, scoff, shoff, mode, ooff; float eps, one; } p = { (uint32_t)d, (uint32_t)ioff, (uint32_t)nv, (uint32_t)B, scoff, shoff, (uint32_t)mode, 0, eps, one };
    const KvkBuf b[3] = { X, M, Y };
    return kvk_dispatch(g_tlfv.ln, b, 3, &p, 40, (uint32_t)((mode & 2) ? nv : B), 1, 1);
}
static int tlfv_head(KvkBuf Hb, int B, int f0, int row0, int k, int nh, int hd, uint32_t boff, uint32_t goff, int rope, int npre, KvkBuf dst, int D) {
    const uint32_t p[9] = { (uint32_t)B, (uint32_t)f0, (uint32_t)row0, (uint32_t)hd, boff, goff, (uint32_t)rope, (uint32_t)npre, (uint32_t)D };
    const KvkBuf b[5] = { Hb, g_tlfv.small, FB(CS), FB(SN), dst };
    return kvk_dispatch(g_tlfv.head, b, 5, p, 36, (uint32_t)k, (uint32_t)nh, 1);
}
static int tlfv_gelu(KvkBuf Hb, int B, int U, uint32_t boff, int exact) {
    const uint32_t p[4] = { (uint32_t)U * (uint32_t)B, (uint32_t)B, boff, (uint32_t)exact };
    const KvkBuf b[2] = { Hb, g_tlfv.small };
    return kvk_dispatch(g_tlfv.gelu, b, 2, p, 16, (uint32_t)(((size_t)U * B + 255) / 256), 1, 1);
}
static int tlfv_axpy(KvkBuf Y, int B, int nv, size_t zoff, uint32_t boff, KvkBuf SG, uint32_t goff, int D) {
    const uint32_t p[6] = { (uint32_t)D, (uint32_t)B, (uint32_t)nv, (uint32_t)zoff, boff, goff };
    const KvkBuf b[4] = { Y, FB(Z), g_tlfv.small, SG };
    return kvk_dispatch(g_tlfv.axpy, b, 4, p, 24, (uint32_t)(((size_t)nv * D + 255) / 256), 1, 1);
}
static int tlfv_mat(KvkBuf X, KvkBuf Y, uint32_t woff, uint32_t boff, long n, int K, int R) {
    const size_t groups = ((size_t)n * R + 63) / 64; const uint32_t gx = (uint32_t)(groups > 32768 ? 32768 : groups), gy = (uint32_t)((groups + gx - 1) / gx);
    const uint32_t p[8] = { (uint32_t)n, (uint32_t)K, (uint32_t)R, 0, woff, boff, 0, gx * 64 };
    const KvkBuf b[3] = { X, g_tlfv.small, Y };
    g_tlfv.flop += 2.0 * n * K * R;
    return kvk_dispatch(g_tlfv.mat, b, 3, p, 32, gx, gy, 1);
}
/* atencao de Q [n] contra K V [m]; a saida fica em Q. Em levas de consultas, para nenhum despacho passar de ~1e11 operacoes */
static int tlfv_attn(int n, int m, int nh, int hd) {
    const int D = nh * hd; const KvkBuf b[3] = { FB(Q), FB(K), FB(V) };
    long step = (long)(1e11 / (4.0 * D * (double)m)) / 64 * 64; if (step < 64) step = 64;
    for (long q0 = 0; q0 < n; q0 += step) {
        const long nq = n - q0 < step ? n - q0 : step;
        struct { uint32_t n, m, D, q0; float scale; } p = { (uint32_t)n, (uint32_t)m, (uint32_t)D, (uint32_t)q0, 1.0f / sqrtf((float)hd) };
        if (!kvk_dispatch(g_tlfv.att[hd == 128], b, 3, &p, 20, (uint32_t)((nq + 63) / 64), (uint32_t)nh, 1) || !kvk_flush()) return 0;
    }
    g_tlfv.flop += 4.0 * D * (double)n * m;
    return 1;
}
/* Y [saida][B] = W X, X [entrada][B] em F32 (B multiplo de 64) */
static int tlfv_mm(const TlfvW *w, KvkBuf X, KvkBuf Y, int B) {
    const int cols = (int)w->t->dim[0], rows = (int)w->t->dim[1];
    const uint32_t p[8] = { (uint32_t)rows, (uint32_t)cols, (uint32_t)B, (uint32_t)w->wpr, (uint32_t)cols, 0, 0, 0 };
    const KvkBuf b[3] = { w->b, X, Y };
    g_tlfv.flop += 2.0 * B * (double)cols * rows;
    return kvk_dispatch(g_tlfv.mm[w->f16], b, 3, p, 32, (uint32_t)((rows + 63) / 64), (uint32_t)((B + g_tlfv.bn - 1) / g_tlfv.bn), 1);
}
/* troca de modelo: solta o anterior e envia os vetores pequenos do novo (v [n], liberado aqui) */
static int tlfv_small(const SdgFile *g, float *v, size_t n) {
    tlfv_release();
    if (!v) return 0;
    g_tlfv.small = kvk_buf_create(n * 4, KVK_USAGE_RW);
    const int ok = g_tlfv.small.b && kvk_buf_write(g_tlfv.small, 0, v, n * 4);
    free(v); if (ok) g_tlfv.model = g->base;
    return ok;
}
/* KATANA_TRELLIS_PROF=1: espera a placa no fim de cada parte do bloco e soma o tempo por parte (a ida fica um pouco mais lenta) */
static double g_tlfv_tp[6]; static int g_tlfv_prof = -1;
static void tlfv_tick(int k) {
    static double last;
    if (g_tlfv_prof < 0) g_tlfv_prof = getenv("KATANA_TRELLIS_PROF") != NULL;
    if (!g_tlfv_prof) return;
    kvk_wait();
    const double now = sdt_now(); if (k >= 0) g_tlfv_tp[k] += now - last;
    last = now;
}
static void tlfv_done(double t0) { g_tlfv.t_net += sdt_now() - t0; g_tlfv.calls++; g_tlfv.fails = 0; }

/* ---------- o transformador de fluxo: mesmas contas de tlf_forward ---------- */
static int tlfv_flow(const TlFlow *M, const float *x, const int *coords, int n, float t, const float *cond, int m, float *out, const TlfProbe *pr) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, H = M->heads, hd = M->hd, U = M->mlp, C = M->cond;
    if ((hd != 64 && hd != 128) || U % 64 || !tlfv_w(g, D, 3 * D, "blocks.%d.self_attn.to_qkv.weight", 0) || !tlfv_on()) return 0;
    const double t0 = sdt_now();
    const size_t D1 = (size_t)D, S = TFS_BM0 * D1 + (size_t)U;
    const char *what = "guardar as ativacoes"; int ok = 0;
    float *mods = xalloc(6 * D1 * (size_t)(M->nblk + 1), 4), *cs = NULL, *sn = NULL;
    if (!tlf_mod(M, t, mods)) { free(mods); return 0; }
    for (int b = 0; b < M->nblk; b++) {
        float *p = mods + 6 * D1 * (size_t)(b + 1);
        if (!tlc_put(g, &p, 6 * D1, "blocks.%d.modulation", b)) { free(mods); return 0; }
        p -= 6 * D1; for (size_t i = 0; i < 6 * D1; i++) p[i] += mods[i];
    }
    if (g_tlfv.model != g->base) { size_t ns = 0; float *sv = tlc_flow_vec(M, &ns); if (!tlfv_small(g, sv, ns)) { what = "enviar os vetores do modelo"; goto done; } }
    {   const SdgInfo *big[3] = { tlfv_w(g, D, 3 * D, "blocks.%d.self_attn.to_qkv.weight", 0), tlfv_w(g, D, U, "blocks.%d.mlp.mlp.0.weight", 0), tlfv_w(g, U, D, "blocks.%d.mlp.mlp.2.weight", 0) };
        tlfv_maxw(big, 3); }
    const int nm = n > m ? n : m, CH = TLFV_PAD(nm < 1024 ? nm : 1024), wide = U > 3 * D ? U : 3 * D, xw = D > C ? D : C;
    {   size_t s[FB_N] = {0};
        s[FB_Z] = s[FB_Q] = (size_t)n * D1 * 4; s[FB_K] = s[FB_V] = (size_t)nm * D1 * 4;
        s[FB_XT] = (size_t)CH * xw * 4; s[FB_H] = (size_t)CH * wide * 4; s[FB_H2] = (size_t)CH * D1 * 4;
        s[FB_C] = (size_t)m * C * 4; s[FB_CS] = s[FB_SN] = (size_t)n * (hd / 2) * 4; s[FB_MOD] = 6 * D1 * (size_t)M->nblk * 4;
        s[FB_IN] = (size_t)n * M->inc * 4; s[FB_OUT] = (size_t)n * M->outc * 4;
        if (!tlfv_reserve(s)) goto done; }
    const KvkBuf z = FB(Z), xt = FB(XT), h = FB(H), h2 = FB(H2), sm = g_tlfv.small;
    const uint32_t tail = (uint32_t)(S * (size_t)M->nblk);
    what = "enviar a entrada";
    if (g_tlfv.nco != n || memcmp(g_tlfv.co, coords, (size_t)n * 12)) {
        cs = xalloc((size_t)n * (hd / 2), 4); sn = xalloc((size_t)n * (hd / 2), 4); tlf_rope_table(cs, sn, coords, n, hd);
        if (!kvk_buf_write_q(FB(CS), 0, cs, (size_t)n * (hd / 2) * 4) || !kvk_buf_write_q(FB(SN), 0, sn, (size_t)n * (hd / 2) * 4)) goto done;
        free(g_tlfv.co); g_tlfv.co = xalloc((size_t)n * 3, sizeof(int)); memcpy(g_tlfv.co, coords, (size_t)n * 12); g_tlfv.nco = n;
    }
    if (!kvk_buf_write_q(FB(MOD), 0, mods + 6 * D1, 6 * D1 * 4 * (size_t)M->nblk) || !kvk_buf_write_q(FB(C), 0, cond, (size_t)m * C * 4) || !kvk_buf_write_q(FB(IN), 0, x, (size_t)n * M->inc * 4)) goto done;
    if (!tlfv_mat(FB(IN), z, tail, tail + (uint32_t)((size_t)M->inc * D1), n, M->inc, D)) goto done;
    if (pr && pr->mod) memcpy(pr->mod, mods, 6 * D1 * 4);
    if (pr && pr->emb && !kvk_buf_read(z, 0, pr->emb, (size_t)n * D1 * 4)) goto done;
    what = "um bloco";
    for (int b = 0; b < M->nblk; b++) {
        const uint32_t s = (uint32_t)(S * (size_t)b), mb = (uint32_t)(6 * D1 * (size_t)b);
#define SV(k) (s + (uint32_t)(k) * (uint32_t)D)
#define MV(k) (mb + (uint32_t)(k) * (uint32_t)D)
        const SdgInfo *wqkv = tlfv_w(g, D, 3 * D, "blocks.%d.self_attn.to_qkv.weight", b), *wo = tlfv_w(g, D, D, "blocks.%d.self_attn.to_out.weight", b), *wq = tlfv_w(g, D, D, "blocks.%d.cross_attn.to_q.weight", b);
        const SdgInfo *wkv = tlfv_w(g, C, 2 * D, "blocks.%d.cross_attn.to_kv.weight", b), *wco = tlfv_w(g, D, D, "blocks.%d.cross_attn.to_out.weight", b);
        const SdgInfo *w0 = tlfv_w(g, D, U, "blocks.%d.mlp.mlp.0.weight", b), *w2 = tlfv_w(g, U, D, "blocks.%d.mlp.mlp.2.weight", b);
        if (!wqkv || !wo || !wq || !wkv || !wco || !w0 || !w2) { what = "um peso de forma inesperada"; goto done; }
        const TlfvW *W, *W2;
        /* atencao propria */
        tlfv_tick(-1);
        if (!(W = tlfv_weight(g, wqkv, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(z, (size_t)r * D1, k, B, FB(MOD), MV(1), MV(0), 1e-6f, 1.0f, 0, xt, D) || !tlfv_mm(W, xt, h, B)) goto done;
            if (!tlfv_head(h, B, 0, r, k, H, hd, SV(TFS_BQKV), SV(TFS_GQ), 1, 0, FB(Q), D) || !tlfv_head(h, B, D, r, k, H, hd, SV(TFS_BQKV + 1), SV(TFS_GK), 1, 0, FB(K), D)
                || !tlfv_head(h, B, 2 * D, r, k, H, hd, SV(TFS_BQKV + 2), TLFV_NONE, 0, 0, FB(V), D)) goto done;
        }
        tlfv_tick(0);
        if (!tlfv_attn(n, n, H, hd)) goto done;
        tlfv_tick(1);
        if (!(W = tlfv_weight(g, wo, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(FB(Q), (size_t)r * D1, k, B, sm, TLFV_NONE, TLFV_NONE, 0, 0, 1, xt, D) || !tlfv_mm(W, xt, h2, B) || !tlfv_axpy(h2, B, k, (size_t)r * D1, SV(TFS_BO), FB(MOD), MV(2), D)) goto done;
        }
        /* atencao cruzada com as fichas da imagem */
        if (!(W = tlfv_weight(g, wq, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(z, (size_t)r * D1, k, B, sm, SV(TFS_NW), SV(TFS_NB), 1e-6f, 0.0f, 0, xt, D) || !tlfv_mm(W, xt, h, B) || !tlfv_head(h, B, 0, r, k, H, hd, SV(TFS_CBQ), SV(TFS_CGQ), 0, 0, FB(Q), D)) goto done;
        }
        if (!(W = tlfv_weight(g, wkv, 0))) goto done;
        for (int r = 0; r < m; r += CH) {
            const int k = m - r < CH ? m - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(FB(C), (size_t)r * C, k, B, sm, TLFV_NONE, TLFV_NONE, 0, 0, 1, xt, C) || !tlfv_mm(W, xt, h, B)
                || !tlfv_head(h, B, 0, r, k, H, hd, SV(TFS_CBKV), SV(TFS_CGK), 0, 0, FB(K), D) || !tlfv_head(h, B, D, r, k, H, hd, SV(TFS_CBKV + 1), TLFV_NONE, 0, 0, FB(V), D)) goto done;
        }
        tlfv_tick(2);
        if (!tlfv_attn(n, m, H, hd)) goto done;
        tlfv_tick(3);
        if (!(W = tlfv_weight(g, wco, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(FB(Q), (size_t)r * D1, k, B, sm, TLFV_NONE, TLFV_NONE, 0, 0, 1, xt, D) || !tlfv_mm(W, xt, h2, B) || !tlfv_axpy(h2, B, k, (size_t)r * D1, SV(TFS_CBO), sm, TLFV_NONE, D)) goto done;
        }
        /* MLP */
        tlfv_tick(2);
        if (!(W = tlfv_weight(g, w0, 0)) || !(W2 = tlfv_weight(g, w2, 1))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(z, (size_t)r * D1, k, B, FB(MOD), MV(4), MV(3), 1e-6f, 1.0f, 0, xt, D) || !tlfv_mm(W, xt, h, B) || !tlfv_gelu(h, B, U, SV(TFS_BM0), 0)
                || !tlfv_mm(W2, h, h2, B) || !tlfv_axpy(h2, B, k, (size_t)r * D1, SV(TFS_BM2), FB(MOD), MV(5), D)) goto done;
        }
#undef SV
#undef MV
        tlfv_tick(4);
        if (!kvk_flush()) goto done;
        if (b == 0 && pr && pr->blk0 && !kvk_buf_read(z, 0, pr->blk0, (size_t)n * D1 * 4)) goto done;
    }
    what = "a saida";
    {   const uint32_t wl = tail + (uint32_t)((size_t)M->inc * D1 + D1);
        struct { uint32_t d, ioff, nv, B, scoff, shoff, mode, ooff; float eps, one; } p = { (uint32_t)D, 0, (uint32_t)n, 0, TLFV_NONE, TLFV_NONE, 2, 0, 1e-5f, 0.0f };
        const KvkBuf lb[3] = { z, sm, FB(Q) };
        if (!kvk_dispatch(g_tlfv.ln, lb, 3, &p, 40, (uint32_t)n, 1, 1) || !tlfv_mat(FB(Q), FB(OUT), wl, wl + (uint32_t)((size_t)M->outc * D1), n, D, M->outc)
            || !kvk_buf_read(FB(OUT), 0, out, (size_t)n * M->outc * 4)) goto done; }
    ok = 1; tlfv_done(t0);
done:
    free(mods); free(cs); free(sn);
    if (!ok) tlfv_fail(what);
    return ok;
}

/* ---------- o codificador de imagem: as camadas de tld_forward, a partir das fichas ja montadas ---------- */
/* x [n][dim] entra com as fichas (classe, registros, patches) e sai normalizado; cs/sn [n - npre][hd/2]. Se falhar, x fica como entrou */
static int tlfv_dino(const TlDino *M, float *x, int n, int npre, const float *cs, const float *sn) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, H = M->heads, hd = M->hd, U = M->mlp; const size_t D1 = (size_t)D, rot = (size_t)(n - npre) * (hd / 2) * 4;
    if ((hd != 64 && hd != 128) || U % 64 || !tlfv_w(g, D, D, "layer.%d.attention.q_proj.weight", 0) || !tlfv_on()) return 0;
    const double t0 = sdt_now();
    const char *what = "guardar as ativacoes"; int ok = 0;
    if (g_tlfv.model != g->base) { size_t ns = 0; float *sv = tlc_dino_vec(M, &ns); if (!tlfv_small(g, sv, ns)) { what = "enviar os vetores do modelo"; goto done; } }
    {   const SdgInfo *big[2] = { tlfv_w(g, D, U, "layer.%d.mlp.up_proj.weight", 0), tlfv_w(g, U, D, "layer.%d.mlp.down_proj.weight", 0) };
        tlfv_maxw(big, 2); }
    const int CH = TLFV_PAD(n < 1024 ? n : 1024);
    {   size_t s[FB_N] = {0};
        s[FB_Z] = s[FB_Q] = s[FB_K] = s[FB_V] = (size_t)n * D1 * 4;
        s[FB_XT] = (size_t)CH * D1 * 4; s[FB_H] = (size_t)CH * (U > D ? U : D) * 4; s[FB_H2] = (size_t)CH * D1 * 4; s[FB_CS] = s[FB_SN] = rot ? rot : 16;
        if (!tlfv_reserve(s)) goto done; }
    const KvkBuf z = FB(Z), xt = FB(XT), h = FB(H), h2 = FB(H2), sm = g_tlfv.small;
    what = "enviar a entrada"; g_tlfv.nco = 0;
    if (!kvk_buf_write_q(z, 0, x, (size_t)n * D1 * 4) || (rot && (!kvk_buf_write_q(FB(CS), 0, cs, rot) || !kvk_buf_write_q(FB(SN), 0, sn, rot)))) goto done;
    what = "uma camada";
    for (int l = 0; l < M->layers; l++) {
        const uint32_t s = (uint32_t)((TDS_BU * D1 + (size_t)U) * (size_t)l);
#define SV(k) (s + (uint32_t)(k) * (uint32_t)D)
        const SdgInfo *w[3] = { tlfv_w(g, D, D, "layer.%d.attention.q_proj.weight", l), tlfv_w(g, D, D, "layer.%d.attention.k_proj.weight", l), tlfv_w(g, D, D, "layer.%d.attention.v_proj.weight", l) };
        const SdgInfo *wo = tlfv_w(g, D, D, "layer.%d.attention.o_proj.weight", l), *w0 = tlfv_w(g, D, U, "layer.%d.mlp.up_proj.weight", l), *w2 = tlfv_w(g, U, D, "layer.%d.mlp.down_proj.weight", l);
        if (!w[0] || !w[1] || !w[2] || !wo || !w0 || !w2) { what = "um peso de forma inesperada"; goto done; }
        const KvkBuf dst[3] = { FB(Q), FB(K), FB(V) }; const TlfvW *W, *W2;
        tlfv_tick(-1);
        for (int i = 0; i < 3; i++) {       /* um peso por vez: a vaga de passagem e uma so */
            if (!(W = tlfv_weight(g, w[i], 0))) goto done;
            for (int r = 0; r < n; r += CH) {
                const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
                if (!tlfv_ln(z, (size_t)r * D1, k, B, sm, SV(TDS_W1), SV(TDS_B1), M->eps, 0.0f, 0, xt, D) || !tlfv_mm(W, xt, h, B)
                    || !tlfv_head(h, B, 0, r, k, H, hd, SV(TDS_BQ + i), TLFV_NONE, i < 2 ? 2 : 0, npre, dst[i], D)) goto done;
            }
        }
        tlfv_tick(0);
        if (!tlfv_attn(n, n, H, hd)) goto done;
        tlfv_tick(1);
        if (!(W = tlfv_weight(g, wo, 0))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(FB(Q), (size_t)r * D1, k, B, sm, TLFV_NONE, TLFV_NONE, 0, 0, 1, xt, D) || !tlfv_mm(W, xt, h2, B) || !tlfv_axpy(h2, B, k, (size_t)r * D1, SV(TDS_BO), sm, SV(TDS_L1), D)) goto done;
        }
        tlfv_tick(2);
        if (!(W = tlfv_weight(g, w0, 0)) || !(W2 = tlfv_weight(g, w2, 1))) goto done;
        for (int r = 0; r < n; r += CH) {
            const int k = n - r < CH ? n - r : CH, B = TLFV_PAD(k);
            if (!tlfv_ln(z, (size_t)r * D1, k, B, sm, SV(TDS_W2), SV(TDS_B2), M->eps, 0.0f, 0, xt, D) || !tlfv_mm(W, xt, h, B) || !tlfv_gelu(h, B, U, SV(TDS_BU), 1)
                || !tlfv_mm(W2, h, h2, B) || !tlfv_axpy(h2, B, k, (size_t)r * D1, SV(TDS_BD), sm, SV(TDS_L2), D)) goto done;
        }
#undef SV
        tlfv_tick(4);
        if (!kvk_flush()) goto done;
    }
    what = "a saida";
    {   struct { uint32_t d, ioff, nv, B, scoff, shoff, mode, ooff; float eps, one; } p = { (uint32_t)D, 0, (uint32_t)n, 0, TLFV_NONE, TLFV_NONE, 2, 0, 1e-5f, 0.0f };
        const KvkBuf lb[3] = { z, sm, FB(Q) };
        if (!kvk_dispatch(g_tlfv.ln, lb, 3, &p, 40, (uint32_t)n, 1, 1) || !kvk_buf_read(FB(Q), 0, x, (size_t)n * D1 * 4)) goto done; }
    ok = 1; tlfv_done(t0);
done:
    if (!ok) tlfv_fail(what);
    return ok;
}
static void tlfv_report(void) {
    if (!g_tlfv.tried || !g_tlfv.on || !g_tlfv.calls) return;
    fprintf(stderr, "trellis: na placa (Vulkan): %d idas em %.1f s (%.2f s cada, %.2f TFLOP/s); pesos residentes %.0f MB, por passagem %.0f MB\n",
            g_tlfv.calls, g_tlfv.t_net, g_tlfv.t_net / g_tlfv.calls, g_tlfv.flop / (g_tlfv.t_net > 0 ? g_tlfv.t_net : 1) / 1e12, g_tlfv.wbytes / 1048576.0, g_tlfv.streamed / 1048576.0);
    if (g_tlfv_prof > 0) fprintf(stderr, "trellis: por parte: produtos de q k v %.2f s, atencao propria %.2f s, produtos de saida e da cruzada %.2f s, atencao cruzada %.2f s, MLP %.2f s\n", g_tlfv_tp[0], g_tlfv_tp[1], g_tlfv_tp[2], g_tlfv_tp[3], g_tlfv_tp[4]);
    memset(g_tlfv_tp, 0, sizeof g_tlfv_tp);
    g_tlfv.calls = 0; g_tlfv.t_net = 0; g_tlfv.flop = 0; g_tlfv.streamed = 0;
}
#undef FB

/* ---------- as duas camadas juntas, para quem compara a placa com a CPU ---------- */
static int tl_card_calls(void) { return g_tlc.calls + g_tlfv.calls; }
static const char *tl_card_name(void) { return g_tlfv.calls ? "Vulkan" : "CUDA"; }
static void tl_card_report(void) { tlc_report(); tlfv_report(); }
static void tl_card_off(int off) { if (off) { tlc_release(); tlfv_release(); } g_tlc.off = g_tlfv.off = off; }
