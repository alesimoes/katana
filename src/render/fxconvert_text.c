/* ============================ render: conversor do codificador de texto do FLUX.2 klein ===============================
 * katana render flux-convert-text <pasta FLUX.2-klein-4B> <saida.gguf>
 *
 * O FLUX.2 klein le o prompt com um Qwen3 de 36 camadas (text_encoder/, pesos bf16, embedding amarrado) e usa os estados ocultos das
 * camadas 9, 18 e 27. Camadas acima da 27 nao entram na conta, entao o GGUF leva so o embedding e as camadas 0 a 26 (sem a norma final,
 * que so atua na ultima saida). Matrizes viram F16, normas F32 (a mesma politica do conversor do Stable). Os nomes dos tensores sao os
 * do checkpoint com o prefixo "txt." ("txt.model.layers.3.self_attn.q_proj.weight"). O tokenizador (BPE de bytes, pre-tokenizador
 * qwen2) vem do tokenizer.json, no formato tokenizer.ggml.* que o tokenizador do motor ja le.
 *
 * katana render krea-convert-text <pasta Krea-2-Turbo> <saida.gguf | ->      ("-" so confere nomes e formas pelo cabecalho, nao grava)
 *
 * O mesmo para o Krea 2: a torre de texto do Qwen3-VL ("language_model.*" no checkpoint; a torre de visao fica de fora). As camadas de saida
 * vem de text_encoder_select_layers do model_index.json (2, 5, ..., 35: indices de hidden_states, em que o 0 e o embedding), entao so as
 * camadas ate a ultima delas entram. Os tensores ganham os mesmos nomes do FLUX ("txt.model.layers.N...") e fxtext.c le os dois. */

#define FXT_MAXL 48                                /* o maximo de camadas e de saidas que fxtext.c le */
#define FXT_MAXTAP 16
#define FXT_KEEP 27                                /* camadas guardadas: hidden_states[27] e a saida da camada de indice 26 */

static void fxt_kv_tokenizer(const char *dir, GBuf *kv, uint64_t *nkv) {
    char path[1200];
    JV tj; snprintf(path, sizeof path, "%s/tokenizer/tokenizer.json", dir);
    if (!cv_json_file(path, &tj)) { fprintf(stderr, "render: nao consegui ler %s\n", path); exit(1); }
    const JV *model = jget(&tj, "model"), *vocab = jget(model, "vocab"), *merges = jget(model, "merges"), *added = jget(&tj, "added_tokens");
    if (!model || !vocab || vocab->t != J_OBJ || !merges || merges->t != J_ARR) { fprintf(stderr, "render: tokenizer.json sem model.vocab e model.merges\n"); exit(1); }
    int64_t maxid = -1;
    for (size_t i = 0; i < vocab->n; i++) if (vocab->v[i].i > maxid) maxid = vocab->v[i].i;
    if (added) for (size_t i = 0; i < added->n; i++) { const int64_t id = (int64_t)jnum(&added->v[i], "id", -1); if (id > maxid) maxid = id; }
    const int V = (int)maxid + 1;
    char **toks = xalloc((size_t)V, sizeof(char *));
    int32_t *types = xalloc((size_t)V, 4);
    for (int i = 0; i < V; i++) types[i] = 5;
    for (size_t i = 0; i < vocab->n; i++) { const int64_t id = vocab->v[i].i; toks[id] = vocab->k[i]; types[id] = 1; }
    if (added) for (size_t i = 0; i < added->n; i++) {
        const JV *e = &added->v[i]; const int64_t id = (int64_t)jnum(e, "id", -1); const char *ct = jstr(e, "content");
        if (id < 0 || !ct) continue;
        toks[id] = (char *)ct;
        const JV *sp = jget(e, "special");
        types[id] = sp && sp->t == J_BOOL && sp->i ? 3 : 4;
    }
    for (int i = 0; i < V; i++) if (!toks[i]) { char tmp[32]; snprintf(tmp, sizeof tmp, "[PAD%d]", i); toks[i] = strdup(tmp); }
    gkv_str(kv, "tokenizer.ggml.model", "gpt2"); (*nkv)++;
    gkv_str(kv, "tokenizer.ggml.pre", "qwen2"); (*nkv)++;
    gbuf_gstr(kv, "tokenizer.ggml.tokens", strlen("tokenizer.ggml.tokens")); gbuf_u32(kv, 9); gbuf_u32(kv, 8); gbuf_u64(kv, (uint64_t)V);
    for (int i = 0; i < V; i++) gbuf_gstr(kv, toks[i], strlen(toks[i]));
    (*nkv)++;
    gbuf_gstr(kv, "tokenizer.ggml.token_type", strlen("tokenizer.ggml.token_type")); gbuf_u32(kv, 9); gbuf_u32(kv, 5); gbuf_u64(kv, (uint64_t)V);
    gbuf_bytes(kv, types, (size_t)V * 4);
    (*nkv)++;
    gbuf_gstr(kv, "tokenizer.ggml.merges", strlen("tokenizer.ggml.merges")); gbuf_u32(kv, 9); gbuf_u32(kv, 8); gbuf_u64(kv, (uint64_t)merges->n);
    for (size_t i = 0; i < merges->n; i++) {
        const JV *m = &merges->v[i];
        if (m->t == J_STR) gbuf_gstr(kv, m->s, m->slen);
        else if (m->t == J_ARR && m->n == 2 && m->v[0].t == J_STR && m->v[1].t == J_STR) {
            gbuf_u64(kv, m->v[0].slen + 1 + m->v[1].slen);
            gbuf_bytes(kv, m->v[0].s, m->v[0].slen); gbuf_bytes(kv, " ", 1); gbuf_bytes(kv, m->v[1].s, m->v[1].slen);
        } else { fprintf(stderr, "render: merge %zu invalido\n", i); exit(1); }
    }
    (*nkv)++;
    int pad = -1, eos = -1;
    for (int i = 0; i < V; i++) { if (!strcmp(toks[i], "<|endoftext|>")) pad = i; if (!strcmp(toks[i], "<|im_end|>")) eos = i; }
    if (pad < 0 || eos < 0) { fprintf(stderr, "render: o vocabulario nao tem <|endoftext|> e <|im_end|>\n"); exit(1); }
    gkv_u32(kv, "tokenizer.ggml.padding_token_id", (uint32_t)pad); (*nkv)++;      /* tokenizer_config.json: pad_token = <|endoftext|> */
    gkv_u32(kv, "tokenizer.ggml.eos_token_id", (uint32_t)eos); (*nkv)++;          /* eos_token = <|im_end|> */
    free(toks); free(types);
}

static int fxt_convert(const char *dir, const char *out_path) {
    char p[1200], q[1200];
    snprintf(p, sizeof p, "%s/text_encoder/config.json", dir);
    JV cj; if (!cv_json_file(p, &cj)) { fprintf(stderr, "render: nao consegui ler %s\n", p); return 1; }
    snprintf(p, sizeof p, "%s/text_encoder/model.safetensors.index.json", dir);
    JV ij; if (!cv_json_file(p, &ij)) { fprintf(stderr, "render: nao consegui ler %s\n", p); return 1; }
    const JV *wm = jget(&ij, "weight_map");
    if (!wm || wm->t != J_OBJ) { fprintf(stderr, "render: %s sem weight_map\n", p); return 1; }
    CvSrcSet src; memset(&src, 0, sizeof src);
    char *opened[8]; int nop = 0;
    for (size_t i = 0; i < wm->n; i++) {                                     /* abre cada arquivo citado no indice, uma vez */
        const char *f = wm->v[i].s; int seen = 0;
        for (int k = 0; k < nop; k++) if (!strcmp(opened[k], f)) seen = 1;
        if (seen) continue;
        if (nop >= 8) { fprintf(stderr, "render: arquivos demais no indice\n"); return 1; }
        snprintf(q, sizeof q, "%s/text_encoder/%s", dir, f);
        cv_open_shard(&src, q); opened[nop++] = (char *)f;
    }
    qsort(src.st, src.nst, sizeof(CvSt), cv_st_cmp);
    SdSet S; memset(&S, 0, sizeof S);
    int dropped = 0;
    for (size_t i = 0; i < src.nst; i++) {
        const CvSt *t = &src.st[i];
        int layer = -1;
        if (!strncmp(t->name, "model.layers.", 13)) layer = atoi(t->name + 13);
        const int keep = !strcmp(t->name, "model.embed_tokens.weight") || (layer >= 0 && layer < FXT_KEEP);
        if (!keep) { dropped++; continue; }
        sd_add(&S, "txt.", t->name, &src, t, 0);
    }
    qsort(S.t, (size_t)S.n, sizeof(SdT), sd_t_cmp);
    printf("katana render flux-convert-text: %s\n  %d tensores guardados (embedding + camadas 0 a %d), %d descartados (camadas acima e norma final)\n", dir, S.n, FXT_KEEP - 1, dropped);
    GBuf kv = {0}; uint64_t nkv = 0;
    gkv_str(&kv, "general.architecture", "fluxtext"); nkv++;
    gkv_str(&kv, "general.type", "model"); nkv++;
    gkv_str(&kv, "general.name", "FLUX.2 klein text encoder (Qwen3-4B, camadas 0-26)"); nkv++;
    gkv_str(&kv, "general.quantized_by", "katana"); nkv++;
#define KU(key, name, def) do { gkv_u32(&kv, key, (uint32_t)jnum(&cj, name, def)); nkv++; } while (0)
    KU("fluxtext.hidden_size", "hidden_size", 2560); KU("fluxtext.intermediate_size", "intermediate_size", 9728);
    KU("fluxtext.num_attention_heads", "num_attention_heads", 32); KU("fluxtext.num_key_value_heads", "num_key_value_heads", 8);
    KU("fluxtext.head_dim", "head_dim", 128); KU("fluxtext.vocab_size", "vocab_size", 151936);
#undef KU
    gkv_u32(&kv, "fluxtext.num_layers", FXT_KEEP); nkv++;
    cv_kv_f32(&kv, "fluxtext.rms_eps", (float)jnum(&cj, "rms_norm_eps", 1e-6)); nkv++;
    cv_kv_f32(&kv, "fluxtext.rope_theta", (float)jnum(&cj, "rope_theta", 1000000.0)); nkv++;
    fxt_kv_tokenizer(dir, &kv, &nkv);
    return sd_write(out_path, &S, &kv, nkv);
}

/* confere no cabecalho um tensor da torre de texto: existe e tem a forma [a] ou [a, b] (b = 0: vetor) */
static int krt_want(CvSrcSet *src, const char *name, uint64_t a, uint64_t b, int *bad) {
    const CvSt *t = cv_find(src, name);
    if (t && t->nd == (b ? 2 : 1) && t->shape[0] == a && (!b || t->shape[1] == b)) return 1;
    if ((*bad)++ < 8) fprintf(stderr, "render: tensor %s %s\n", name, t ? "com forma inesperada" : "ausente");
    return 0;
}

static int krt_convert(const char *dir, const char *out_path) {
    char p[1200]; JV cj, mj;
    snprintf(p, sizeof p, "%s/text_encoder/config.json", dir);
    if (!cv_json_file(p, &cj)) { fprintf(stderr, "render: nao consegui ler %s\n", p); return 1; }
    snprintf(p, sizeof p, "%s/model_index.json", dir);
    if (!cv_json_file(p, &mj)) { fprintf(stderr, "render: nao consegui ler %s\n", p); return 1; }
    const JV *tc = jget(&cj, "text_config"), *rp = tc ? jget(tc, "rope_parameters") : NULL;
    if (!tc || !rp) { fprintf(stderr, "render: text_encoder/config.json sem text_config.rope_parameters\n"); return 1; }
    int32_t taps[FXT_MAXTAP]; const int nt = sd_ints(&mj, "text_encoder_select_layers", taps, FXT_MAXTAP);
    if (nt < 1) { fprintf(stderr, "render: model_index.json sem text_encoder_select_layers\n"); return 1; }
    const int D = (int)jnum(tc, "hidden_size", 0), F = (int)jnum(tc, "intermediate_size", 0), H = (int)jnum(tc, "num_attention_heads", 0), KV = (int)jnum(tc, "num_key_value_heads", 0);
    const int hd = (int)jnum(tc, "head_dim", 0), V = (int)jnum(tc, "vocab_size", 0), NL = (int)jnum(tc, "num_hidden_layers", 0), keep = taps[nt - 1];
    if (!D || !F || !H || !KV || !hd || !V || keep < 1 || keep > NL || keep > FXT_MAXL) { fprintf(stderr, "render: config do codificador de texto incompleto ou fora dos limites (camadas %d de %d)\n", keep, NL); return 1; }
    CvSrcSet src; memset(&src, 0, sizeof src);
    snprintf(p, sizeof p, "%s/text_encoder/model.safetensors", dir);
    cv_open_shard(&src, p);
    qsort(src.st, src.nst, sizeof(CvSt), cv_st_cmp);
    /* 1. o cabecalho tem tudo com as formas do config? (antes de gravar gigabytes) */
    int bad = 0; char nm[200];
    krt_want(&src, "language_model.embed_tokens.weight", (uint64_t)V, (uint64_t)D, &bad);
    for (int l = 0; l < keep; l++) {
        const struct { const char *n; int a, b; } w[] = { { "self_attn.q_proj", H * hd, D }, { "self_attn.k_proj", KV * hd, D }, { "self_attn.v_proj", KV * hd, D }, { "self_attn.o_proj", D, H * hd },
            { "mlp.gate_proj", F, D }, { "mlp.up_proj", F, D }, { "mlp.down_proj", D, F }, { "self_attn.q_norm", hd, 0 }, { "self_attn.k_norm", hd, 0 }, { "input_layernorm", D, 0 }, { "post_attention_layernorm", D, 0 } };
        for (size_t i = 0; i < sizeof w / sizeof w[0]; i++) { snprintf(nm, sizeof nm, "language_model.layers.%d.%s.weight", l, w[i].n); krt_want(&src, nm, (uint64_t)w[i].a, (uint64_t)w[i].b, &bad); }
    }
    if (bad) { fprintf(stderr, "render: %d tensores com problema em %s\n", bad, p); return 1; }
    /* 2. o que entra, com os nomes que fxtext.c le */
    SdSet S; memset(&S, 0, sizeof S); int dropped = 0;
    for (size_t i = 0; i < src.nst; i++) {
        const CvSt *t = &src.st[i]; const char *r;
        const int layer = sd_pfx(t->name, "language_model.layers.", &r) ? atoi(r) : -1;
        if (strcmp(t->name, "language_model.embed_tokens.weight") && (layer < 0 || layer >= keep)) { dropped++; continue; }
        snprintf(nm, sizeof nm, "model.%s", t->name + strlen("language_model."));
        sd_add(&S, "txt.", nm, &src, t, 0);
    }
    qsort(S.t, (size_t)S.n, sizeof(SdT), sd_t_cmp);
    printf("katana render krea-convert-text: %s\n  %d tensores guardados (embedding + camadas 0 a %d), %d descartados (visao, camadas acima e norma final)\n  saidas depois das camadas:", dir, S.n, keep - 1, dropped);
    for (int i = 0; i < nt; i++) printf(" %d", taps[i]);
    printf("\n");
    if (!strcmp(out_path, "-")) { printf("  cabecalho conferido, nada gravado\n"); return 0; }
    GBuf kv = {0}; uint64_t nkv = 0;
    gkv_str(&kv, "general.architecture", "kreatext"); nkv++;
    gkv_str(&kv, "general.type", "model"); nkv++;
    gkv_str(&kv, "general.name", "Krea 2 text encoder (Qwen3-VL, torre de texto)"); nkv++;
    gkv_str(&kv, "general.quantized_by", "katana"); nkv++;
    gkv_u32(&kv, "kreatext.hidden_size", (uint32_t)D); gkv_u32(&kv, "kreatext.intermediate_size", (uint32_t)F); gkv_u32(&kv, "kreatext.num_attention_heads", (uint32_t)H);
    gkv_u32(&kv, "kreatext.num_key_value_heads", (uint32_t)KV); gkv_u32(&kv, "kreatext.head_dim", (uint32_t)hd); gkv_u32(&kv, "kreatext.vocab_size", (uint32_t)V);
    gkv_u32(&kv, "kreatext.num_layers", (uint32_t)keep); nkv += 7;
    cv_kv_f32(&kv, "kreatext.rms_eps", (float)jnum(tc, "rms_norm_eps", 1e-6)); cv_kv_f32(&kv, "kreatext.rope_theta", (float)jnum(rp, "rope_theta", 5000000.0)); nkv += 2;
    cv_kv_arr_i32(&kv, "kreatext.taps", taps, nt); nkv++;
    fxt_kv_tokenizer(dir, &kv, &nkv);
    return sd_write(out_path, &S, &kv, nkv);
}
