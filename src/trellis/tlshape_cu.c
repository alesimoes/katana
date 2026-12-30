/* ============================ trellis: as convolucoes dos decodificadores na placa (CUDA) ===============================
 * Os decodificadores (estrutura: tlvox.c; forma e material: tlshape.c) gastam quase tudo na convolucao 3x3x3 por tabela de vizinhos
 * e, nos blocos ConvNeXt, nos dois produtos do MLP. Aqui as duas contas vao para a placa:
 *   - juntar os 27 vizinhos de cada voxel (tl_gather, o unico kernel novo, escrito em PTX abaixo): col[r][k][c] = X[viz[r][k]][c], zero
 *     quando o vizinho nao existe. X e a tabela ficam inteiros na VRAM; col e feito em blocos de linhas;
 *   - o produto col x peso: o kernel `sconv` do Stable Diffusion (tools/cuda/sdkern.cu), que com nucleo 1x1 e um produto de matrizes
 *     com peso F16 [saida][K] (o peso do GGUF sobe como esta), vies, SiLU opcional na entrada e saida F32;
 *   - a cauda do bloco ConvNeXt, no mesmo bloco de linhas, sem voltar ao hospedeiro: norma (`lnorm`), mlp.0 (`sconv`), SiLU + mlp.2 (`sconv`).
 * A entrada e a saida de cada chamada ficam no hospedeiro (a ida e a volta custam n x canais, pouco perto do produto); normas soltas,
 * a tabela de vizinhos, a reparticao dos filhos e os produtos pequenos (from_latent, to_subdiv, output_layer) seguem na CPU.
 *
 * Memoria: se X e a tabela nao cabem na VRAM, os vizinhos sao juntados na CPU e col sobe em blocos (o produto continua na placa);
 * o bloco de linhas encolhe ate 128 antes de desistir. So entao a chamada devolve 0 e a conta passa para o Vulkan (tlshape_vk.c) e, por fim, para a CPU.
 * Fica de fora: entrada que nao e multipla de 32 canais, peso que nao e F16 nem F32, ativacao acima do alcance do F16 (o sconv
 * converte a entrada para F16 ao carregar o ladrilho). KATANA_TRELLIS_GPU=0 desliga; sem placa NVIDIA o caminho e o do tlshape_vk.c.
 *
 * Estado: ver docs/trellis.md. */

/* col [total] vetores de 4 floats: o vetor e = (celula, i) com celula = linha * 27 + vizinho, i em [0, q), q = canais / 4.
 * NB aponta a primeira linha do bloco na tabela [n][27] (int32, -1 = ausente). Um thread por vetor. */
static const char tsc_ptx[] =
    ".version 7.0\n.target sm_75\n.address_size 64\n"
    ".visible .entry tl_gather(.param .u64 X, .param .u64 NB, .param .u64 COL, .param .u32 Q, .param .u32 TOTAL)\n{\n"
    " .reg .u64 %x, %nb, %col, %a, %o;\n .reg .u32 %q, %tot, %e, %cell, %i, %t, %bx, %nt, %idx;\n .reg .f32 %f0, %f1, %f2, %f3;\n .reg .pred %p;\n"
    " ld.param.u64 %x, [X];\n ld.param.u64 %nb, [NB];\n ld.param.u64 %col, [COL];\n ld.param.u32 %q, [Q];\n ld.param.u32 %tot, [TOTAL];\n"
    " mov.u32 %t, %tid.x;\n mov.u32 %bx, %ctaid.x;\n mov.u32 %nt, %ntid.x;\n"
    " mad.lo.u32 %e, %bx, %nt, %t;\n"
    " setp.ge.u32 %p, %e, %tot;\n @%p bra L_end;\n"
    " div.u32 %cell, %e, %q;\n mul.lo.u32 %i, %cell, %q;\n sub.u32 %i, %e, %i;\n"
    " cvt.u64.u32 %a, %cell;\n shl.b64 %a, %a, 2;\n add.u64 %a, %nb, %a;\n"
    " ld.global.u32 %idx, [%a];\n"
    " mov.f32 %f0, 0f00000000;\n mov.f32 %f1, 0f00000000;\n mov.f32 %f2, 0f00000000;\n mov.f32 %f3, 0f00000000;\n"
    " setp.lt.s32 %p, %idx, 0;\n @%p bra L_st;\n"
    " mul.wide.u32 %a, %idx, %q;\n cvt.u64.u32 %o, %i;\n add.u64 %a, %a, %o;\n shl.b64 %a, %a, 4;\n add.u64 %a, %x, %a;\n"
    " ld.global.v4.f32 {%f0, %f1, %f2, %f3}, [%a];\n"
    "L_st:\n"
    " cvt.u64.u32 %o, %e;\n shl.b64 %o, %o, 4;\n add.u64 %o, %col, %o;\n"
    " st.global.v4.f32 [%o], {%f0, %f1, %f2, %f3};\n"
    "L_end:\n ret;\n}\n";

static struct {
    int tried, on, off;                 /* off: desligado por quem chama (comparacao com a CPU) */
    void *f_gather, *f_conv, *f_ln;
    double t_all, t_io; int n_gpu, n_host; double flop;      /* n_host: chamadas em que os vizinhos foram juntados na CPU */
} g_tsc;

static int tsc_on(void) {
    if (g_tsc.off) return 0;
    if (!g_tsc.tried) {
        g_tsc.tried = 1;
        const char *e = getenv("KATANA_TRELLIS_GPU");
        if ((e && !atoi(e)) || !cu_init()) return 0;
        void *sd = cu_sdmod(), *gm = cu_module(tsc_ptx);
        if (!sd || !gm) return 0;
        g_tsc.f_conv = cu_fn(sd, "sconv"); g_tsc.f_ln = cu_fn(sd, "lnorm"); g_tsc.f_gather = cu_fn(gm, "tl_gather");
        g_tsc.on = g_tsc.f_conv && g_tsc.f_ln && g_tsc.f_gather;
        if (g_tsc.on) { size_t fr = 0, tot = 0; cuapi.MemGetInfo(&fr, &tot); fprintf(stderr, "trellis: decodificadores na placa %s (CUDA), VRAM livre %.2f GB\n", cu_dev.name, (double)fr / 1e9); }
    }
    return g_tsc.on;
}

/* um peso [saida][K] em F16 na VRAM: F16 sobe como esta no GGUF, F32 e convertido no hospedeiro. 0 = falhou */
static CUdptr_ tsc_weight(const SdgFile *g, const SdgInfo *w, size_t count) {
    CUdptr_ d = cu_alloc(count * 2); if (!d) return 0;
    int ok;
    if (w->type == T_F16) ok = cu_up(d, sdg_data(g, w), count * 2);
    else {
        const float *s = (const float *)sdg_data(g, w); uint16_t *h = xalloc(count, 2);
        for (size_t i = 0; i < count; i++) { float v; memcpy(&v, (const uint8_t *)s + i * 4, 4); h[i] = f32_to_f16(v); }
        ok = cu_up(d, h, count * 2); free(h);
    }
    if (!ok) { cu_free(d); return 0; }
    return d;
}
static CUdptr_ tsc_floats(const float *v, size_t n) {
    CUdptr_ d = cu_alloc(n * 4); if (!d) return 0;
    if (!cu_up(d, v, n * 4)) { cu_free(d); return 0; }
    return d;
}
/* produto na placa: Y[m][cout] = silu?(X[m][K]) W^T + vies (sconv com nucleo 1x1: a "imagem" e uma linha de m pixels de K canais) */
static int tsc_gemm(CUdptr_ X, CUdptr_ W, CUdptr_ bias, CUdptr_ Y, int m, int K, int cout, int silu) {
    CUdptr_ z = 0; int H = 1, one = 1, zero = 0; float os = 1.0f;
    void *a[] = { &X, &W, &bias, &z, &Y, &z, &z, &silu, &H, &m, &K, &cout, &one, &zero, &K, &one, &zero, &zero, &H, &m, &os, &zero };
    return cu_launch(g_tsc.f_conv, (cout + 127) / 128, (m + 127) / 128, 1, 256, 16384, a);
}
typedef struct { const float *X; size_t n; float mx; } TscMax;
static void tsc_max_job(void *cx, int r0, int r1) {
    TscMax *j = cx; float m = 0;
    for (size_t i = (size_t)r0 * 65536; i < (size_t)r1 * 65536 && i < j->n; i++) { const float v = fabsf(j->X[i]); if (!(v <= m)) m = v; }
    if (!(m <= 60000.0f)) j->mx = m;      /* so interessa saber se alguem passou (NaN tambem cai aqui); corrida benigna */
}

/* Y = convolucao de X [n][ci] pela tabela nb [n][27] com <base>.weight/.bias, na placa; silu = SiLU na entrada (silu(0) = 0, entao o
 * vizinho ausente continua zero). tail = prefixo de um bloco ConvNeXt (ou NULL): o que sai da convolucao passa ainda por
 * <tail>.norm, <tail>.mlp.0, SiLU e <tail>.mlp.2, e Y e [n][ci]. Devolve a largura de Y; 0 = nao foi feito (quem chamou usa a CPU). */
static int tsc_conv_cu(const SdgFile *g, const char *base, float *Y, const float *X, int n, const int *nb, int ci, int silu, const char *tail) {
    if (ci < 32 || ci % 32 || n < 1 || !tsc_on()) return 0;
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
        if ((int)w0->dim[0] != ci || (int)w2->dim[0] != Mh || (int)w2->dim[1] != ci || Mh % 32) return 0;
    }
    { TscMax mj = { X, (size_t)n * ci, 0 }; pool_for(tsc_max_job, &mj, (int)(((size_t)n * ci + 65535) / 65536), 4); if (mj.mx != 0) return 0; }
    const double t0 = sdt_now();
    const int cy = tail ? ci : co;
    float *bias = tl_vec(g, (uint64_t)co, "%s.bias", base), *ng = NULL, *nbi = NULL, *b0 = NULL, *b2 = NULL, *hcol = NULL;
    CUdptr_ dW = 0, dB = 0, dX = 0, dNb = 0, dCol = 0, dOut = 0, dU = 0, dG = 0, dBn = 0, dW0 = 0, dB0 = 0, dW2 = 0, dB2 = 0;
    int done = 0, host = 0;
    if (!bias) goto out;
    if (tail) {
        ng = tl_vec(g, (uint64_t)ci, "%s.norm.weight", tail); nbi = tl_vec(g, (uint64_t)ci, "%s.norm.bias", tail);
        b0 = tl_vec(g, (uint64_t)Mh, "%s.mlp.0.bias", tail); b2 = tl_vec(g, (uint64_t)ci, "%s.mlp.2.bias", tail);
        if (!ng || !nbi || !b0 || !b2) goto out;
    }
    /* o plano de memoria: pesos e vetores fixos; X e a tabela residentes se couberem; o resto e por linha do bloco */
    size_t fr = 0, tot = 0; cuapi.MemGetInfo(&fr, &tot);
    { const char *e = getenv("KATANA_TRELLIS_VRAM_MB"); if (e && fr > (size_t)atoi(e) << 20) fr = (size_t)atoi(e) << 20; }      /* teste dos blocos e da reserva */
    const size_t slack = (size_t)96 << 20;
    const size_t fixed = (size_t)co * Kd * 2 + (tail ? (size_t)Mh * ci * 4 : 0) + ((size_t)4 << 20);
    const size_t resident = (size_t)n * ci * 4 + (size_t)n * 27 * 4;
    const size_t per_row = (size_t)Kd * 4 + (size_t)co * 4 + (tail ? (size_t)Mh * 4 : 0);
    if (fr < slack + fixed + 128 * per_row) goto out;
    size_t room = fr - slack - fixed;
    if (room >= resident + 128 * per_row) room -= resident; else host = 1;
    if (room > (size_t)768 << 20) room = (size_t)768 << 20;
    int CH = (int)(room / per_row / 128 * 128);
    if (CH > (n + 127) / 128 * 128) CH = (n + 127) / 128 * 128;
    if (CH < 128) goto out;
    if (!(dW = tsc_weight(g, w, (size_t)co * Kd)) || !(dB = tsc_floats(bias, (size_t)co))) goto out;
    if (tail && (!(dW0 = tsc_weight(g, w0, (size_t)Mh * ci)) || !(dW2 = tsc_weight(g, w2, (size_t)Mh * ci)) || !(dG = tsc_floats(ng, (size_t)ci)) || !(dBn = tsc_floats(nbi, (size_t)ci)) ||
                 !(dB0 = tsc_floats(b0, (size_t)Mh)) || !(dB2 = tsc_floats(b2, (size_t)ci)) || !(dU = cu_alloc((size_t)CH * Mh * 4)))) goto out;
    if (!(dCol = cu_alloc((size_t)CH * Kd * 4)) || !(dOut = cu_alloc((size_t)CH * co * 4))) goto out;
    if (!host) {
        const double ta = sdt_now();
        if (!(dX = cu_alloc((size_t)n * ci * 4)) || !(dNb = cu_alloc((size_t)n * 27 * 4)) || !cu_up(dX, X, (size_t)n * ci * 4) || !cu_up(dNb, nb, (size_t)n * 27 * 4)) goto out;
        g_tsc.t_io += sdt_now() - ta;
    } else hcol = vt_alloc((size_t)CH * Kd * 4);
    for (int r0 = 0; r0 < n; r0 += CH) {
        int m = n - r0 < CH ? n - r0 : CH;
        if (host) {
            TlvGather gj = { hcol, X, nb, ci, r0 };
            pool_for(tlv_gather_job, &gj, m, 64);
            const double ta = sdt_now();
            if (!cu_up(dCol, hcol, (size_t)m * Kd * 4)) goto out;
            g_tsc.t_io += sdt_now() - ta;
        } else {
            CUdptr_ nbp = dNb + (CUdptr_)r0 * 27 * 4; unsigned q = (unsigned)ci / 4, total = (unsigned)m * 27u * q;
            void *a[] = { &dX, &nbp, &dCol, &q, &total };
            if (!cu_launch(g_tsc.f_gather, (int)((total + 255u) / 256u), 1, 1, 256, 0, a)) goto out;
        }
        if (!tsc_gemm(dCol, dW, dB, dOut, m, Kd, co, silu)) goto out;
        if (tail) {
            float eps = 1e-6f; int C = ci;
            void *a[] = { &dOut, &dOut, &dG, &dBn, &C, &eps };
            if (!cu_launch(g_tsc.f_ln, m, 1, 1, 256, 0, a)) goto out;
            if (!tsc_gemm(dOut, dW0, dB0, dU, m, ci, Mh, 0) || !tsc_gemm(dU, dW2, dB2, dOut, m, Mh, ci, 1)) goto out;
        }
        if (!cu_sync()) goto out;
        const double tb = sdt_now();
        if (!cu_down(Y + (size_t)r0 * cy, dOut, (size_t)m * cy * 4)) goto out;
        g_tsc.t_io += sdt_now() - tb;
    }
    done = 1;
    g_tsc.n_gpu++; g_tsc.n_host += host;
    g_tsc.flop += 2.0 * n * (double)co * Kd + (tail ? 4.0 * n * (double)Mh * ci : 0.0);
out:
    cu_sync();
    cu_free(dW); cu_free(dB); cu_free(dX); cu_free(dNb); cu_free(dCol); cu_free(dOut); cu_free(dU); cu_free(dG); cu_free(dBn); cu_free(dW0); cu_free(dB0); cu_free(dW2); cu_free(dB2);
    free(bias); free(ng); free(nbi); free(b0); free(b2); if (hcol) vt_free(hcol);
    g_tsc.t_all += sdt_now() - t0;
    if (!done && getenv("KATANA_TRELLIS_VERBOSE")) fprintf(stderr, "  decodificador: %s nao coube na CUDA (%d voxels x %d canais)\n", base, n, ci);
    return done ? cy : 0;
}
static void tsc_report_cu(void) {
    if (!g_tsc.n_gpu) return;
    fprintf(stderr, "trellis: decodificadores na placa: %d convolucoes em %.1f s (ida e volta das ativacoes %.1f s; %d com os vizinhos juntados na CPU), %.1f TFLOP/s\n",
            g_tsc.n_gpu, g_tsc.t_all, g_tsc.t_io, g_tsc.n_host, g_tsc.t_all > 0 ? g_tsc.flop / g_tsc.t_all / 1e12 : 0.0);
    g_tsc.n_gpu = g_tsc.n_host = 0; g_tsc.t_all = g_tsc.t_io = g_tsc.flop = 0;
}
