/* katana svdhead / svdheadtest: fatoracao offline da cabeca de saida e conferencia da lista certificada
   (docs/research-hardware-algorithms.md, P4; engine/headshort.c tem a matematica e o formato do arquivo). */

/* katana svdhead <modelo.gguf> [r]: grava <modelo.gguf>.ktn.head (V, previa B e normas da cauda). */
static int svdhead_main(int argc, char **argv) {
    if (argc < 1) { fprintf(stderr, "uso: katana svdhead <modelo.gguf> [r (previa, padrao 256)]\n"); return 1; }
    putenv_dup("KATANA_CPU=1");       /* so precisa dos pesos da cabeca, mapeados; sem GPU */
    Model m; memset(&m, 0, sizeof m);
    load_model(&m, argv[0]);
    const int r = argc >= 2 ? atoi(argv[1]) : 256;
    fprintf(stderr, "svdhead: modelo %s, vocab=%d dim=%d, previa r=%d\n", argv[0], m.cfg.vocab, m.cfg.dim, r);
    hs_build_and_save(&m, argv[0], r);
    return 0;
}

/* katana svdheadtest <modelo.gguf> [N]: roda N posicoes sinteticas (sem tokenizador, mesmo esquema do
   rawlogits), compara o logit exato de cada uma das TOP_K maiores linhas do produto completo contra a
   lista certificada (tem que ser bit a bit igual: mesma dot_row, mesmos pesos) e mede quantas linhas
   sobrevivem tipicamente. Precisa de <modelo.gguf>.ktn.head (katana svdhead primeiro). */
static int svdheadtest_main(int argc, char **argv) {
    if (argc < 1) { fprintf(stderr, "uso: katana svdheadtest <modelo.gguf> [N (padrao 48)]\n"); return 1; }
    putenv_dup("KATANA_CPU=1");
    Model m; memset(&m, 0, sizeof m);
    load_model(&m, argv[0]);
    if (!hs_load(&m)) {
        fprintf(stderr, "sem %s.ktn.head: roda 'katana svdhead %s' primeiro\n", argv[0], argv[0]);
        return 1;
    }
    {   /* diagnostico: fracao da energia de cada linha de B que a previa (r primeiras colunas) capturou,
           sem depender de nenhum h (so olha o arquivo .ktn.head). Se vier baixa, o espectro da cabeca
           nao decai o bastante para o corte certificado excluir muitas linhas (nao e bug, e o espectro). */
        double pre = 0.0, tail = 0.0;
        for (int i = 0; i < m.cfg.vocab; i++) {
            const float *bi = g_hs.bp + (size_t)i * g_hs.r;
            double s = 0.0;
            for (uint32_t j = 0; j < g_hs.r; j++) s += (double)bi[j] * (double)bi[j];
            pre += s;
            tail += (double)g_hs.tail[i] * (double)g_hs.tail[i];
        }
        fprintf(stderr, "svdheadtest: energia (||B||^2) capturada pela previa (r=%u de %u): %.4f (cauda: %.4f)\n",
                g_hs.r, g_hs.dim, pre / (pre + tail), tail / (pre + tail));
    }
    const int N = argc >= 2 ? atoi(argv[1]) : 48;
    const int V = m.cfg.vocab, D = m.cfg.dim;
    float *full = xalloc(V, sizeof(float));
    float *shortl = xalloc(V, sizeof(float));
    float *h = xalloc(D, sizeof(float));
    long surv_sum = 0, fallbacks = 0, mism = 0;
    int surv_min = -1, surv_max = -1;
    int idxf[TOP_K]; float valf[TOP_K];
    for (int p = 0; p < N; p++) {
        const int tok = (int)((1000003u * (unsigned)(p + 1)) % (unsigned)V);
        float *lg = forward(&m, tok, p, 1);        /* produto completo de sempre (switch desligado) */
        memcpy(full, lg, (size_t)V * sizeof(float));
        memcpy(h, m.x, (size_t)D * sizeof(float));  /* entrada exata da cabeca (ja normalizada), ainda intacta */

        int survivors, fallback;
        hs_compute(&g_hs, &m.lm_head, h, shortl, &survivors, &fallback);

        /* TOP_K maiores do produto completo (mesma selecao do amostrador, forward.c `sample`) */
        int k = 0;
        for (int i = 0; i < V; i++) {
            if (k == TOP_K && full[i] <= valf[k - 1]) continue;
            int j = k < TOP_K ? k++ : k - 1;
            while (j > 0 && valf[j - 1] < full[i]) { valf[j] = valf[j - 1]; idxf[j] = idxf[j - 1]; j--; }
            valf[j] = full[i]; idxf[j] = i;
        }
        for (int i = 0; i < k; i++) if (shortl[idxf[i]] != valf[i]) mism++;

        surv_sum += survivors;
        if (surv_min < 0 || survivors < surv_min) surv_min = survivors;
        if (survivors > surv_max) surv_max = survivors;
        fallbacks += fallback;
    }
    fprintf(stderr, "svdheadtest: %d posicoes sinteticas, vocab=%d, dim=%d, previa r=%u\n", N, V, D, g_hs.r);
    fprintf(stderr, "  sobreviventes por token: media %.1f, min %d, max %d (TOP_K=%d sempre tem que estar dentro)\n",
            (double)surv_sum / N, surv_min, surv_max, TOP_K);
    fprintf(stderr, "  quedas pro produto completo (lista grande demais): %ld/%d\n", fallbacks, N);
    fprintf(stderr, "  logits do top-%d diferentes do produto completo: %ld (tem que ser 0)\n", TOP_K, mism);
    free(full); free(shortl); free(h);
    return mism != 0;
}
