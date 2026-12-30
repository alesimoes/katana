/* ============================ trellis: as convolucoes dos decodificadores na placa (Vulkan) ===============================
 * O par de tlshape_cu.c para placa sem CUDA (AMD, Intel, NVIDIA sem o driver de CUDA): a convolucao 3x3x3 por tabela de vizinhos e, nos
 * blocos ConvNeXt, a norma e os dois produtos do MLP. Tambem recebe o que a CUDA nao conseguiu fazer por falta de VRAM.
 *   - tlsv_mm: Y = A W^T + vies, com W em F16 como esta no GGUF. Na convolucao o proprio kernel le os 27 vizinhos de X pela tabela ao
 *     encher o ladrilho: as linhas de 27 * canais nunca existem na memoria. Duas formas: matriz cooperativa (entrada arredondada para
 *     F16, soma em F32) quando a placa tem a 16x16x16, e F32 puro sem extensao nenhuma, que serve a qualquer placa e tambem as
 *     entradas fora do alcance do F16;
 *   - tlsv_ln: a norma do bloco.
 *
 * Memoria: se X, a tabela e a saida cabem, tudo residente. Senao, blocos de linhas: cada bloco leva so os voxels que as suas linhas
 * citam, com a tabela renumerada (os voxels vem em ordem espacial, entao um bloco cita pouco mais do que ele mesmo). Se nem o peso cabe,
 * ele e cortado em faixas de canais de saida (so nas convolucoes soltas). O limite de tamanho de buffer da placa entra na mesma conta.
 * Cada envio leva no maximo TLSV_FLOP de conta, para a placa lenta nao passar do tempo limite do sistema.
 *
 * Escolha: CUDA, depois Vulkan, depois CPU (tsc_conv, no fim). KATANA_BACKEND=vulkan pula a CUDA; KATANA_TRELLIS_GPU=0 desliga as duas;
 * KATANA_TRELLIS_VRAM_MB limita a VRAM do plano; KATANA_VK_FORCE_TILED=1 forca o F32 puro. Estado: ver docs/trellis.md. */
#include "vk/shaders/tlsv_mm.h"
#include "vk/shaders/tlsv_mmc.h"
#include "vk/shaders/tlsv_ln.h"

#define TLSV_FLOP 4e10
static struct {
    int tried, on, coop;
    KvkPipe mm[2], mmc[2], ln;      /* [0] produto simples, [1] com a tabela de vizinhos */
    uint64_t vram, maxbuf;
    int n_gpu, n_blk, n_f32; double t_all, t_io, flop;
} g_tlsv;

static int tlsv_on(void) {
    if (!g_tlsv.tried) {
        g_tlsv.tried = 1;
        const char *e = getenv("KATANA_TRELLIS_GPU"), *c = getenv("KATANA_CPU"), *be = getenv("KATANA_BACKEND"), *cm = getenv("KATANA_VK_FORCE_TILED");
        if ((e && !atoi(e)) || (c && atoi(c)) || (be && *be && strcmp(be, "vulkan"))) return 0;
        fxv_init();      /* antes: numa placa sem matriz cooperativa ele encerra o kvk, e levaria junto os pipelines daqui */
        KvkInfo I;
        if (!kvk_init(&I)) { fprintf(stderr, "trellis: Vulkan indisponivel (%s)\n", kvk_error()); return 0; }
        if (I.vendor_id == 0x10005 || I.vendor_id == 0x1AE0) return 0;      /* Vulkan emulado na CPU: o caminho da CPU e melhor */
        if (I.max_wg_invocations < 256 || I.max_shared < 8192) return 0;
        const uint32_t id = 0, v[2] = { 0, 1 };
        for (int k = 0; k < 2; k++) g_tlsv.mm[k] = kvk_pipe_create(tlsv_mm_spv, sizeof tlsv_mm_spv, 5, 24, &id, &v[k], 1);
        g_tlsv.ln = kvk_pipe_create(tlsv_ln_spv, sizeof tlsv_ln_spv, 2, 16, NULL, NULL, 0);
        if (!g_tlsv.mm[0].p || !g_tlsv.mm[1].p || !g_tlsv.ln.p) { fprintf(stderr, "trellis: pipelines Vulkan falharam (%s)\n", kvk_error()); return 0; }
        if (!(cm && atoi(cm)) && I.coopmat && I.fp16 && I.subgroup_size == 32 && I.max_shared >= 18432)
            for (int i = 0; i < I.n_coop; i++)
                if (I.coop[i].m == 16 && I.coop[i].n == 16 && I.coop[i].k == 16 && I.coop[i].a_type == 0 && I.coop[i].b_type == 0 && I.coop[i].c_type == 1 && I.coop[i].r_type == 1 && I.coop[i].scope == 3) g_tlsv.coop = 1;
        if (g_tlsv.coop) {
            for (int k = 0; k < 2; k++) g_tlsv.mmc[k] = kvk_pipe_create(tlsv_mmc_spv, sizeof tlsv_mmc_spv, 5, 24, &id, &v[k], 1);
            if (!g_tlsv.mmc[0].p || !g_tlsv.mmc[1].p) g_tlsv.coop = 0;
        }
        g_tlsv.vram = I.vram_bytes;
        g_tlsv.maxbuf = I.max_storage_range < I.max_alloc ? I.max_storage_range : I.max_alloc;
        g_tlsv.on = 1;
        fprintf(stderr, "trellis: decodificadores na placa %s (Vulkan, %s)\n", I.name, g_tlsv.coop ? "matriz cooperativa" : "F32");
    }
    return g_tlsv.on && kvk_active();
}
/* VRAM que da para pedir agora */
static size_t tlsv_free(void) {
    const uint64_t b = kvk_vram_budget(), used = kvk_bytes_allocated(), cap = b ? b : g_tlsv.vram / 100 * 85;
    size_t fr = cap > used ? (size_t)(cap - used) : 0;
    const char *e = getenv("KATANA_TRELLIS_VRAM_MB");
    if (e && fr > (size_t)atoi(e) << 20) fr = (size_t)atoi(e) << 20;
    return fr;
}
static KvkBuf tlsv_up(const void *v, size_t bytes) {
    KvkBuf b = kvk_buf_create(bytes, KVK_USAGE_RW);
    if (b.b && !kvk_buf_write_q(b, 0, v, bytes)) kvk_buf_destroy(&b);
    return b;
}
/* linhas [c0, c0 + nc) de um peso [saida][K], em F16 */
static KvkBuf tlsv_weight(const SdgFile *g, const SdgInfo *w, size_t K, size_t c0, size_t nc) {
    const uint8_t *s = (const uint8_t *)sdg_data(g, w);
    if (w->type == T_F16) return tlsv_up(s + c0 * K * 2, nc * K * 2);
    uint16_t *h = xalloc(nc * K, 2);
    for (size_t i = 0; i < nc * K; i++) { float v; memcpy(&v, s + (c0 * K + i) * 4, 4); h[i] = f32_to_f16(v); }
    KvkBuf b = tlsv_up(h, nc * K * 2);
    free(h);
    return b;
}
/* vies com 16 copias da linha: a matriz cooperativa comeca a soma lendo um quadrado 16x16 dele; o F32 le so a primeira */
static KvkBuf tlsv_bias(const float *b, size_t n) {
    float *t = xalloc(n * 16, 4);
    for (int i = 0; i < 16; i++) memcpy(t + (size_t)i * n, b, n * 4);
    KvkBuf d = tlsv_up(t, n * 16 * 4);
    free(t);
    return d;
}
/* Y[m][co] = silu?(A) W^T + vies; nb.b = 0: A = X [m][K]; senao, A = os 27 vizinhos de cada linha em X [..][ci]. Grava e envia, sem esperar */
static int tlsv_gemm(KvkBuf X, KvkBuf nb, KvkBuf W, KvkBuf B, KvkBuf Y, int m, int K, int ci, int co, int silu, int f32) {
    const int nbm = nb.b != 0;
    const KvkPipe p = g_tlsv.coop && !f32 && co % 64 == 0 ? g_tlsv.mmc[nbm] : g_tlsv.mm[nbm];
    const KvkBuf b[5] = { X, nbm ? nb : X, W, B, Y };
    double st = TLSV_FLOP / (2.0 * K * co) / 64;
    const int step = st < 1 ? 64 : st > 32768 ? 32768 * 64 : (int)st * 64;
    for (int r0 = 0; r0 < m; r0 += step) {
        const int r = m - r0 < step ? m - r0 : step;
        const uint32_t pc[6] = { (uint32_t)m, (uint32_t)K, (uint32_t)co, (uint32_t)ci, (uint32_t)silu, (uint32_t)r0 };
        if (!kvk_dispatch(p, b, 5, pc, sizeof pc, (uint32_t)(co + 63) / 64, (uint32_t)(r + 63) / 64, 1) || !kvk_flush()) return 0;
    }
    return 1;
}
static int tlsv_norm(KvkBuf X, KvkBuf G, int m, int C, float eps) {
    const KvkBuf b[2] = { X, G };
    for (int r0 = 0; r0 < m; r0 += 65535 * 64) {
        struct { uint32_t n, C, r0; float eps; } pc = { (uint32_t)m, (uint32_t)C, (uint32_t)r0, eps };
        const int r = m - r0 < 65535 * 64 ? m - r0 : 65535 * 64;
        if (!kvk_dispatch(g_tlsv.ln, b, 2, &pc, sizeof pc, (uint32_t)(r + 63) / 64, 1, 1)) return 0;
    }
    return 1;
}
typedef struct { const float *X; float *D; const int *list; int ci; } TlsvPick;
static void tlsv_pick_job(void *cx, int i0, int i1) {
    const TlsvPick *j = cx;
    for (int i = i0; i < i1; i++) memcpy(j->D + (size_t)i * j->ci, j->X + (size_t)j->list[i] * j->ci, (size_t)j->ci * 4);
}

/* mesmo contrato de tsc_conv, abaixo */
static int tlsv_conv(const SdgFile *g, const char *base, float *Y, const float *X, int n, const int *nb, int ci, int silu, const char *tail) {
    if (ci < 4 || ci % 4 || n < 1 || !tlsv_on()) return 0;
    char nm[220]; snprintf(nm, sizeof nm, "%s.weight", base);
    const SdgInfo *w = sdg_find(g, nm);
    if (!w || w->nd != 3 || (int)w->dim[0] != ci || w->dim[1] != 27 || w->type > 1) return 0;
    const int co = (int)w->dim[2], Kd = 27 * ci;
    const SdgInfo *w0 = NULL, *w2 = NULL; int Mh = 0;
    if (tail) {
        snprintf(nm, sizeof nm, "%s.mlp.0.weight", tail); w0 = sdg_find(g, nm);
        snprintf(nm, sizeof nm, "%s.mlp.2.weight", tail); w2 = sdg_find(g, nm);
        if (!w0 || !w2 || w0->nd != 2 || w2->nd != 2 || w0->type > 1 || w2->type > 1 || co != ci) return 0;
        Mh = (int)w0->dim[1];
        if ((int)w0->dim[0] != ci || (int)w2->dim[0] != Mh || (int)w2->dim[1] != ci || Mh % 4) return 0;
    }
    const double t0 = sdt_now();
    int f32 = !g_tlsv.coop, done = 0, blocks = 0;
    if (!f32) { TscMax mj = { X, (size_t)n * ci, 0 }; pool_for(tsc_max_job, &mj, (int)(((size_t)n * ci + 65535) / 65536), 4); f32 = mj.mx != 0; }
    enum { FXW, FXB, FXW0, FXB0, FXW2, FXB2, FXG, NFIX };      /* pesos e vieses: convolucao, mlp.0, mlp.2; ganho e vies da norma */
    KvkBuf fx[NFIX], dX = { 0 }, dN = { 0 }, dY = { 0 }, dU = { 0 };
    memset(fx, 0, sizeof fx);
    int *map = NULL, *list = NULL, *rnb = NULL; float *Xs = NULL, *Yt = NULL, *b0 = NULL, *b2 = NULL, *gn = NULL, *ngb = NULL;
    float *bias = tl_vec(g, (uint64_t)co, "%s.bias", base);
    if (!bias) goto out;
    if (tail) {
        b0 = tl_vec(g, (uint64_t)Mh, "%s.mlp.0.bias", tail); b2 = tl_vec(g, (uint64_t)ci, "%s.mlp.2.bias", tail);
        gn = tl_vec(g, (uint64_t)ci, "%s.norm.weight", tail); ngb = tl_vec(g, (uint64_t)ci, "%s.norm.bias", tail);
        if (!b0 || !b2 || !gn || !ngb) goto out;
    }
    /* o plano: fixos (pesos, vieses), depois X + tabela + saida, inteiros ou por bloco. 160 MB ficam para as areas de copia (2 x 64) e folga */
    const size_t slack = (size_t)160 << 20, fr = tlsv_free(), room0 = fr > slack ? fr - slack : fr / 2;
    const size_t maxb = (size_t)g_tlsv.maxbuf & ~(size_t)255, wrow = (size_t)Kd * 2, fixt = tail ? (size_t)Mh * ci * 4 + (size_t)(Mh + ci) * 64 : 0;
    const size_t blkmin = (size_t)64 * 27 * ci * 4 + 64 * (27 * 4 + (size_t)(co + Mh) * 4);      /* 64 linhas sem nenhum vizinho em comum */
    int cs = co;      /* canais de saida por faixa */
    if (!tail) {
        size_t lim = room0 > blkmin ? (room0 - blkmin) / 5 * 4 : 0; if (lim > maxb) lim = maxb;
        if ((size_t)co * wrow > lim) { cs = (int)(lim / wrow / 64 * 64); if (cs < 64) goto out; }
    }
    const size_t fixed = (size_t)cs * wrow + (size_t)cs * 64 + fixt;
    if ((size_t)cs * wrow > maxb || (size_t)Mh * ci * 2 > maxb || room0 < fixed + blkmin) goto out;
    const size_t room = room0 - fixed, per_row = 27 * 4 + (size_t)(cs + Mh) * 4;
    size_t rowcap = maxb / ((size_t)(cs > Mh ? cs : Mh) * 4); if (rowcap > maxb / 108) rowcap = maxb / 108;
    rowcap = rowcap / 64 * 64; if (rowcap < 64) goto out;
    if (rowcap > ((size_t)512 << 20) / ((size_t)cs * 4) / 64 * 64) rowcap = ((size_t)512 << 20) / ((size_t)cs * 4) / 64 * 64;      /* a saida em pedacos: nao ha ganho em mais */
    const size_t xb = (size_t)n * ci * 4;
    const int whole = xb <= maxb && (size_t)n * 108 <= maxb && xb + (size_t)n * 108 + 64 * 64 * (size_t)(cs + Mh) * 4 <= room;
    if (tail) {
        float *gb = xalloc((size_t)ci * 2, 4); memcpy(gb, gn, (size_t)ci * 4); memcpy(gb + ci, ngb, (size_t)ci * 4);
        fx[FXW0] = tlsv_weight(g, w0, (size_t)ci, 0, (size_t)Mh); fx[FXB0] = tlsv_bias(b0, (size_t)Mh);
        fx[FXW2] = tlsv_weight(g, w2, (size_t)Mh, 0, (size_t)ci); fx[FXB2] = tlsv_bias(b2, (size_t)ci);
        fx[FXG] = tlsv_up(gb, (size_t)ci * 8); free(gb);
        if (!fx[FXW0].b || !fx[FXB0].b || !fx[FXW2].b || !fx[FXB2].b || !fx[FXG].b) goto out;
    }
    if (whole) {
        const double ta = sdt_now();
        dX = tlsv_up(X, xb); dN = tlsv_up(nb, (size_t)n * 108);
        if (!dX.b || !dN.b) goto out;
        g_tlsv.t_io += sdt_now() - ta;
    } else {
        map = xalloc((size_t)n, sizeof(int)); list = xalloc((size_t)n, sizeof(int));
        for (int i = 0; i < n; i++) map[i] = -1;
    }
    for (int c0 = 0; c0 < co; c0 += cs) {
        const int cc = co - c0 < cs ? co - c0 : cs;
        if (fx[FXW].b) { kvk_buf_destroy(&fx[FXW]); kvk_buf_destroy(&fx[FXB]); }
        fx[FXW] = tlsv_weight(g, w, (size_t)Kd, (size_t)c0, (size_t)cc); fx[FXB] = tlsv_bias(bias + c0, (size_t)cc);
        if (!fx[FXW].b || !fx[FXB].b) goto out;
        for (int r0 = 0, m; r0 < n; r0 += m) {
            size_t cap = whole ? (room - xb - (size_t)n * 108) / ((size_t)(cs + Mh) * 4) / 64 * 64 : (size_t)n;
            if (cap > rowcap) cap = rowcap;
            m = (size_t)(n - r0) < cap ? n - r0 : (int)cap;
            int nu = 0;
            KvkBuf nbv = dN;
            if (!whole) {      /* enche o bloco ate a VRAM acabar, renumerando os voxels citados */
                int r = 0; free(rnb); rnb = xalloc((size_t)m * 27, sizeof(int));
                for (; r < m; r++) {
                    if (((size_t)nu + 27) * ci * 4 + (((size_t)r + 64) / 64 * 64) * per_row > room || ((size_t)nu + 27) * ci * 4 > maxb) break;
                    const int *s = nb + (size_t)(r0 + r) * 27; int *d = rnb + (size_t)r * 27;
                    for (int k = 0; k < 27; k++) {
                        if (s[k] < 0) { d[k] = -1; continue; }
                        if (map[s[k]] < 0) { map[s[k]] = nu; list[nu++] = s[k]; }
                        d[k] = map[s[k]];
                    }
                }
                for (int i = 0; i < nu; i++) map[list[i]] = -1;
                m = r; if (m < 1) goto out;
                Xs = xalloc((size_t)nu * ci, 4);
                TlsvPick pj = { X, Xs, list, ci }; pool_for(tlsv_pick_job, &pj, nu, 256);
                kvk_buf_destroy(&dX); kvk_buf_destroy(&dN); kvk_buf_destroy(&dY); kvk_buf_destroy(&dU);
                const double ta = sdt_now();
                dX = tlsv_up(Xs, (size_t)nu * ci * 4); dN = tlsv_up(rnb, (size_t)m * 108);
                g_tlsv.t_io += sdt_now() - ta;
                free(Xs); Xs = NULL;
                if (!dX.b || !dN.b) goto out;
                nbv = dN;
            } else if (r0) {      /* a tabela do bloco: um pedaco da inteira, copiado na placa */
                KvkBuf t = kvk_buf_create((size_t)m * 108, KVK_USAGE_RW);
                if (!t.b || !kvk_buf_copy(t, 0, dN, (size_t)r0 * 108, (size_t)m * 108)) { kvk_buf_destroy(&t); goto out; }
                nbv = t;
            }
            const size_t mp = ((size_t)m + 63) / 64 * 64;
            if (dY.size < mp * cc * 4) { kvk_buf_destroy(&dY); dY = kvk_buf_create(mp * cc * 4, KVK_USAGE_RW); }
            if (tail && dU.size < mp * Mh * 4) { kvk_buf_destroy(&dU); dU = kvk_buf_create(mp * Mh * 4, KVK_USAGE_RW); }
            int ok = dY.b && (!tail || dU.b) && tlsv_gemm(dX, nbv, fx[FXW], fx[FXB], dY, m, Kd, ci, cc, silu, f32);
            const KvkBuf none = { 0 };
            if (ok && tail) ok = tlsv_norm(dY, fx[FXG], m, ci, 1e-6f) && tlsv_gemm(dY, none, fx[FXW0], fx[FXB0], dU, m, ci, ci, Mh, 0, f32) && tlsv_gemm(dU, none, fx[FXW2], fx[FXB2], dY, m, Mh, Mh, ci, 1, f32);
            ok = ok && kvk_wait();
            if (whole && r0) kvk_buf_destroy(&nbv);
            if (!ok) goto out;
            const double tb = sdt_now();
            if (cc == co) { if (!kvk_buf_read(dY, 0, Y + (size_t)r0 * co, (size_t)m * co * 4)) goto out; }
            else {
                Yt = xalloc((size_t)m * cc, 4);
                if (!kvk_buf_read(dY, 0, Yt, (size_t)m * cc * 4)) goto out;
                for (int r = 0; r < m; r++) memcpy(Y + (size_t)(r0 + r) * co + c0, Yt + (size_t)r * cc, (size_t)cc * 4);
                free(Yt); Yt = NULL;
            }
            g_tlsv.t_io += sdt_now() - tb;
            blocks++;
        }
    }
    done = 1;
    g_tlsv.n_gpu++; g_tlsv.n_blk += blocks; g_tlsv.n_f32 += f32;
    g_tlsv.flop += 2.0 * n * (double)co * Kd + (tail ? 4.0 * n * (double)Mh * ci : 0.0);
out:
    if (!done && getenv("KATANA_TRELLIS_VERBOSE")) fprintf(stderr, "  decodificador: %s nao foi feita no Vulkan (%d voxels x %d canais; %s), segue na CPU\n", base, n, ci, kvk_error());
    for (int i = 0; i < NFIX; i++) kvk_buf_destroy(&fx[i]);
    kvk_buf_destroy(&dX); kvk_buf_destroy(&dN); kvk_buf_destroy(&dY); kvk_buf_destroy(&dU);
    free(bias); free(b0); free(b2); free(gn); free(ngb); free(map); free(list); free(rnb); free(Xs); free(Yt);
    g_tlsv.t_all += sdt_now() - t0;
    return done ? co : 0;
}

/* Y = convolucao de X [n][ci] pela tabela nb [n][27] com <base>.weight/.bias, na placa: CUDA se houver, depois Vulkan. silu = SiLU na
 * entrada; tail = prefixo de um bloco ConvNeXt (ou NULL): a saida passa ainda por <tail>.norm, <tail>.mlp.0, SiLU e <tail>.mlp.2.
 * Devolve a largura de Y; 0 = nenhuma das duas fez (quem chamou usa a CPU) */
static int tsc_conv(const SdgFile *g, const char *base, float *Y, const float *X, int n, const int *nb, int ci, int silu, const char *tail) {
    if (g_tsc.off) return 0;
    const int r = tsc_conv_cu(g, base, Y, X, n, nb, ci, silu, tail);
    if (!r && ci < 32 && tsc_on()) return 0;      /* a CUDA nao pega menos de 32 canais (a entrada da estrutura, 16^3 x 8): nao vale abrir o Vulkan so para ela */
    return r ? r : tlsv_conv(g, base, Y, X, n, nb, ci, silu, tail);
}
/* o que foi para a placa desde o ultimo relatorio; devolve quantas convolucoes */
static int tsc_report(void) {
    const int k = g_tsc.n_gpu + g_tlsv.n_gpu;
    tsc_report_cu();
    if (g_tlsv.n_gpu)
        fprintf(stderr, "trellis: decodificadores na placa (Vulkan): %d convolucoes em %.1f s, %d blocos (ida e volta das ativacoes %.1f s; %d em F32), %.2f TFLOP/s\n",
                g_tlsv.n_gpu, g_tlsv.t_all, g_tlsv.n_blk, g_tlsv.t_io, g_tlsv.n_f32, g_tlsv.t_all > 0 ? g_tlsv.flop / g_tlsv.t_all / 1e12 : 0.0);
    g_tlsv.n_gpu = g_tlsv.n_blk = g_tlsv.n_f32 = 0; g_tlsv.t_all = g_tlsv.t_io = g_tlsv.flop = 0;
    return k;
}
