/* ---------- teste de igualdade dos tipos de poucos bits (incluido por cpu_lowbit.c; roda no katana lbtest) ----------
   Blocos aleatorios de cada tipo. Para cada caminho vetorial que a maquina tem:
   - os 256 inteiros decodificados sao comparados, um a um, com os do decodificador em C puro;
   - o produto de uma linha (unico e em lote) e comparado bit a bit com o da referencia em C puro (lbp_row).
   x86: AVX2 (modo 1), VNNI de 256 bits em EVEX e em VEX (modo 2). O AVX-512 (modo 3) soma em 16 faixas e por isso nao
   e bit a bit igual: fica na conferencia por tolerancia do lbtest. ARM: NEON.
   No ARM confere tambem a referencia contra o produto dequantizado (tolerancia 1e-4, a do lbtest) e o BF16 em NEON
   contra o escalar em double (soma em float: tolerancia, nao igualdade).
   Devolve o numero de falhas. */
#if HAVE_LOWBIT || HAVE_LOWBIT_PORT
static int lb_eq_bits(float a, float b) { return memcmp(&a, &b, sizeof a) == 0; }

static int lb_eq_test(void) {
    static const uint32_t types[] = { T_IQ2_XXS, T_IQ2_XS, T_IQ3_XXS, T_IQ3_S, T_IQ2_S, T_IQ4_XS, T_IQ4_NL, T_Q2_0 };
    static const char *tn[] = { "IQ2_XXS", "IQ2_XS", "IQ3_XXS", "IQ3_S", "IQ2_S", "IQ4_XS", "IQ4_NL", "Q2_0" };
    enum { ROWS = 48, NB = 11 };
    const int keep = lb_mode_v;
    int fails = 0;
    /* caminhos desta maquina: nome e o modo (e a codificacao) que o seleciona */
    struct { const char *name; int mode, vex, on; } path[4];
    int npath = 0;
#if HAVE_LOWBIT
    const CpuFeat *cf = cpu_feat();
    const int keepvex = lb_vex;
    path[npath].name = "AVX2"; path[npath].mode = 1; path[npath].vex = 0; path[npath++].on = 1;
    path[npath].name = "VNNI-256 EVEX"; path[npath].mode = 2; path[npath].vex = 0; path[npath++].on = cf->avx512vnni;
    path[npath].name = "VNNI-256 VEX"; path[npath].mode = 2; path[npath].vex = 1; path[npath++].on = LB_HAVE_AVN && cf->avxvnni;
#else
    path[npath].name = "NEON"; path[npath].mode = 1; path[npath].vex = 0; path[npath++].on = 1;
#endif
    cpu_feat_print(stdout);
    printf("igualdade bit a bit com a referencia em C puro (decodificador / linha unica / lote):\n");
    srand(4242);
    for (size_t k = 0; k < sizeof types / sizeof types[0]; k++) {
        const uint32_t t = types[k];
        const LbpT *P = lbp_by_type(t);
        for (int ci = 0; ci < 3; ci++) {
            const int cols = ci == 0 ? 2560 : ci == 1 ? 640 : 2112;      /* 2112: ultimo trecho com 64 pesos */
            if (cols % P->unit) continue;
            const size_t stride = (size_t)(cols / P->unit) * P->ub;
            uint8_t *buf = xalloc((size_t)ROWS * stride, 1);
            float *x = xalloc((size_t)NB * cols, sizeof(float));
            XQ xqs[NB]; memset(xqs, 0, sizeof xqs);
            for (size_t i = 0; i < (size_t)ROWS * stride; i++) buf[i] = (uint8_t)(rand() >> 7);
            for (size_t b = 0; b < (size_t)ROWS * stride / P->ub; b++) {
                const uint16_t h = (uint16_t)(0x1C00 + rand() % 0x400);
                memcpy(buf + b * P->ub, &h, 2);
            }
            for (int i = 0; i < NB * cols; i++) x[i] = (float)rand() / RAND_MAX * 2.0f - 1.0f;
            for (int tk = 0; tk < NB; tk++) { xq_tls = &xqs[tk]; xq_prepare(x + (size_t)tk * cols, cols); }
            Mat W; memset(&W, 0, sizeof W); W.q = buf; W.type = t; W.stride = stride;
            /* a referencia: uma linha por token e por linha de pesos */
            float *ref = xalloc((size_t)ROWS * NB, sizeof(float));
            for (int r = 0; r < ROWS; r++)
                for (int tk = 0; tk < NB; tk++) ref[r * NB + tk] = lbp_row(P, buf + (size_t)r * stride, &xqs[tk], cols);
            {   /* o lote da referencia tem que dar o mesmo que a linha unica */
                int d = 0; float o[NB];
                for (int r = 0; r < ROWS; r++) {
                    lbp_row_b(P, buf + (size_t)r * stride, xqs, 0, NB, cols, o);
                    for (int tk = 0; tk < NB; tk++) d += !lb_eq_bits(o[tk], ref[r * NB + tk]);
                }
                if (d) { printf("  %-8s cols=%-5d C puro: lote difere da linha unica em %d\n", tn[k], cols, d); fails++; }
            }
#if !HAVE_LOWBIT
            {   /* ARM: a referencia contra o produto dequantizado em double */
                float *tmp = xalloc(cols, sizeof(float));
                double emax = 0;
                for (int r = 0; r < ROWS; r++) {
                    dequant(t, buf + (size_t)r * stride, tmp, cols);
                    double sum = 0, mag = 0;
                    for (int j = 0; j < cols; j++) { sum += (double)tmp[j] * x[j]; mag += fabs((double)tmp[j] * x[j]); }
                    const double e = fabs(ref[r * NB] - sum) / (mag + 1e-30);
                    if (e > emax) emax = e;
                }
                free(tmp);
                if (emax > 1e-4) fails++;
                printf("  %-8s cols=%-5d C puro contra o dequantizado: erro %.1e  %s\n", tn[k], cols, emax, emax > 1e-4 ? "FALHOU" : "OK");
            }
#endif
            for (int pi = 0; pi < npath; pi++) {
                if (!path[pi].on) { printf("  %-8s cols=%-5d %-14s -  (a CPU nao tem)\n", tn[k], cols, path[pi].name); continue; }
                int dd = 0, d1 = 0, db = 0;
                /* decodificador */
                int16_t wa[256] __attribute__((aligned(64))), wb[256] __attribute__((aligned(64))); float fa[8], fb[8];
                for (int r = 0; r < ROWS; r++)
                    for (int c = 0; c < cols; c += 256) {
                        const int nn = cols - c < 256 ? cols - c : 256;
                        const uint8_t *src = buf + (size_t)r * stride + (size_t)(c / P->unit) * P->ub;
                        memset(fa, 0, sizeof fa); memset(fb, 0, sizeof fb);
                        P->dec(src, wa, fa, nn);
#if HAVE_LOWBIT
                        lb_by_type(t)->dec(src, wb, fb, nn);
#else
                        P->decn(src, wb, fb, nn);
#endif
                        if (memcmp(wa, wb, (size_t)nn * 2) || memcmp(fa, fb, sizeof fa)) dd++;
                    }
                /* produtos */
                lb_mode_v = path[pi].mode;
#if HAVE_LOWBIT
                lb_vex = path[pi].vex;
#endif
                for (int r = 0; r < ROWS; r++) {
                    const uint8_t *row = buf + (size_t)r * stride;
                    float o[NB];
                    for (int tk = 0; tk < NB; tk++) {
                        xq_tls = &xqs[tk];
                        d1 += !lb_eq_bits(lowbit_dot(&W, row, cols), ref[r * NB + tk]);
                    }
                    xq_tls = NULL;
                    lowbit_dot_batch(&W, row, xqs, 0, NB, cols, o);
                    for (int tk = 0; tk < NB; tk++) db += !lb_eq_bits(o[tk], ref[r * NB + tk]);
                    lowbit_dot_batch(&W, row, xqs, 3, 10, cols, o);
                    for (int tk = 3; tk < 10; tk++) db += !lb_eq_bits(o[tk - 3], ref[r * NB + tk]);
                }
                const int bad = dd || d1 || db;
                printf("  %-8s cols=%-5d %-14s %s", tn[k], cols, path[pi].name, bad ? "DIFERENTE" : "igual");
                if (bad) printf("  (decodificador %d, linha unica %d, lote %d)", dd, d1, db);
                printf("\n");
                fails += bad;
            }
            xq_tls = NULL;
            for (int tk = 0; tk < NB; tk++) { free(xqs[tk].q); free(xqs[tk].bs32); free(xqs[tk].xs); free(xqs[tk].qh); free(xqs[tk].ql); free(xqs[tk].bs16); }
            free(buf); free(x); free(ref);
        }
    }
#if !HAVE_LOWBIT
    {   /* BF16 em NEON contra o escalar em double */
        const int cols = 2573, rows = 32;
        uint8_t *buf = xalloc((size_t)rows * cols * 2, 1);
        float *x = xalloc(cols, sizeof(float));
        double emax = 0;
        for (int i = 0; i < cols; i++) x[i] = (float)rand() / RAND_MAX * 2.0f - 1.0f;
        for (size_t i = 0; i < (size_t)rows * cols; i++) {
            const uint16_t h = (uint16_t)(((rand() & 1) << 15) | ((121 + rand() % 10) << 7) | (rand() & 127));
            memcpy(buf + 2 * i, &h, 2);
        }
        for (int r = 0; r < rows; r++) {
            double sum = 0, mag = 0;
            for (int j = 0; j < cols; j++) {
                uint16_t h; memcpy(&h, buf + ((size_t)r * cols + j) * 2, 2);
                sum += (double)bf16_to_f32(h) * x[j]; mag += fabs((double)bf16_to_f32(h) * x[j]);
            }
            const double e = fabs(lowbit_bf16_dot(buf + (size_t)r * cols * 2, x, cols) - sum) / (mag + 1e-30);
            if (e > emax) emax = e;
        }
        printf("  BF16     cols=%-5d NEON contra o escalar em double: erro %.1e  %s\n", cols, emax, emax > 1e-5 ? "FALHOU" : "OK");
        fails += emax > 1e-5;
        free(buf); free(x);
    }
#endif
    lb_mode_v = keep;
#if HAVE_LOWBIT
    lb_vex = keepvex;
#endif
    printf("igualdade: %s\n", fails ? "FALHOU" : "OK");
    return fails;
}
#endif
