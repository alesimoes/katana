/* ============================ katana asr convert ===============================
 * katana asr convert <pasta> [saida.gguf]
 * <pasta>: config.json, generation_config.json, vocab.json e *.safetensors de um Whisper multilingue (docs/asr.md diz quais arquivos).
 * Saida: arquitetura "whisper". Nomes = os do checkpoint sem o "model." da frente; matrizes em F16; vetores e tabelas de posicao em F32;
 * nada e transposto. Os numeros dos tokens especiais mudam de um tamanho de modelo para outro, por isso vem do generation_config.json. */
static int asr_cv_id(const JV *g, const char *obj, const char *key, int *out) {
    const JV *v = jget(obj ? jget(g, obj) : g, key);
    if (!v || v->t != J_NUM) { fprintf(stderr, "asr convert: generation_config.json sem %s%s%s (o modelo precisa ser multilingue)\n", obj ? obj : "", obj ? "." : "", key); return 0; }
    *out = (int)v->i;
    return 1;
}
static void asr_cv_strs(GBuf *kv, uint64_t *nkv, const char *key, const char *const *s, int n) {
    gbuf_gstr(kv, key, strlen(key)); gbuf_u32(kv, 9); gbuf_u32(kv, 8); gbuf_u64(kv, (uint64_t)n);
    for (int i = 0; i < n; i++) gbuf_gstr(kv, s[i], strlen(s[i]));
    (*nkv)++;
}
static int asr_convert(const char *dir, const char *out) {
    char p[1400]; JV c, g, v; GBuf kv = {0}; uint64_t nkv = 0;
#define RD(name, j) do { snprintf(p, sizeof p, "%s/" name, dir); if (!cv_json_file(p, &j) || j.t != J_OBJ) { fprintf(stderr, "asr convert: nao consegui ler %s\n", p); return 1; } } while (0)
    RD("config.json", c); RD("generation_config.json", g); RD("vocab.json", v);
#undef RD
    const char *mt = jstr(&c, "model_type"), *act = jstr(&c, "activation_function");
    if (!mt || strcmp(mt, "whisper") || (act && strcmp(act, "gelu"))) { fprintf(stderr, "asr convert: config.json nao e de um Whisper (model_type %s, ativacao %s)\n", mt ? mt : "?", act ? act : "?"); return 1; }
    if (jnum(&c, "encoder_attention_heads", 0) != jnum(&c, "decoder_attention_heads", 0) || jnum(&c, "encoder_ffn_dim", 0) != jnum(&c, "decoder_ffn_dim", 0)) { fprintf(stderr, "asr convert: codificador e decodificador com larguras diferentes\n"); return 1; }
    gkv_str(&kv, "general.architecture", "whisper"); gkv_str(&kv, "general.type", "model"); gkv_str(&kv, "general.quantized_by", "katana"); nkv += 3;
    static const char *const dim[][2] = { { "mel_bins", "num_mel_bins" }, { "width", "d_model" }, { "heads", "encoder_attention_heads" }, { "ff", "encoder_ffn_dim" }, { "encoder_layers", "encoder_layers" },
        { "decoder_layers", "decoder_layers" }, { "audio_context", "max_source_positions" }, { "text_context", "max_target_positions" }, { "vocab", "vocab_size" } };
    char key[96];
    for (size_t i = 0; i < sizeof dim / sizeof *dim; i++) { snprintf(key, sizeof key, "whisper.%s", dim[i][0]); gkv_u32(&kv, key, (uint32_t)jnum(&c, dim[i][1], 0)); nkv++; }
    int eot = 0, id;
    static const char *const sp[][3] = { { "sot", NULL, "decoder_start_token_id" }, { "eot", NULL, "eos_token_id" }, { "transcribe", "task_to_id", "transcribe" }, { "translate", "task_to_id", "translate" },
        { "prev", NULL, "prev_sot_token_id" }, { "no_timestamps", NULL, "no_timestamps_token_id" } };
    for (size_t i = 0; i < sizeof sp / sizeof *sp; i++) {
        if (!asr_cv_id(&g, sp[i][1], sp[i][2], &id)) return 1;
        if (!strcmp(sp[i][0], "eot")) eot = id;
        snprintf(key, sizeof key, "whisper.token.%s", sp[i][0]); gkv_u32(&kv, key, (uint32_t)id); nkv++;
    }
    const JV *lg = jget(&g, "lang_to_id");
    if (!lg || lg->t != J_OBJ || !lg->n) { fprintf(stderr, "asr convert: generation_config.json sem lang_to_id (o modelo precisa ser multilingue)\n"); return 1; }
    const char **names = xalloc(lg->n, sizeof(char *)); int32_t *ids = xalloc(lg->n, 4);
    for (size_t i = 0; i < lg->n; i++) {      /* "<|pt|>" -> "pt" */
        char *s = lg->k[i]; const size_t l = strlen(s);
        if (l > 4 && !strncmp(s, "<|", 2)) { s[l - 2] = 0; s += 2; }
        names[i] = s; ids[i] = (int32_t)lg->v[i].i;
    }
    asr_cv_strs(&kv, &nkv, "whisper.languages", names, (int)lg->n); cv_kv_arr_i32(&kv, "whisper.language_ids", ids, (int)lg->n); nkv++;
    int32_t sup[1024]; int n;
    if ((n = sd_ints(&g, "suppress_tokens", sup, 1024)) > 0) { cv_kv_arr_i32(&kv, "whisper.suppress", sup, n); nkv++; }
    if ((n = sd_ints(&g, "begin_suppress_tokens", sup, 1024)) > 0) { cv_kv_arr_i32(&kv, "whisper.begin_suppress", sup, n); nkv++; }
    const char **tk = xalloc((size_t)(eot > 0 ? eot : 1), sizeof(char *)); int nt = 0;
    for (size_t i = 0; i < v.n; i++) { const int64_t t = v.v[i].i; if (t >= 0 && t < eot) { tk[t] = v.k[i]; if (t >= nt) nt = (int)t + 1; } }
    for (int i = 0; i < nt; i++) if (!tk[i]) { fprintf(stderr, "asr convert: vocab.json sem o token %d\n", i); return 1; }
    if (!nt) { fprintf(stderr, "asr convert: vocab.json vazio\n"); return 1; }
    asr_cv_strs(&kv, &nkv, "tokenizer.whisper.tokens", tk, nt);

    CvSrcSet src = {0}; SdSet S = {0}; char one[1500], (*list)[300] = NULL; int nl = 0;
    DIR *d = opendir(dir);
    if (!d) { fprintf(stderr, "asr convert: nao consegui abrir %s\n", dir); return 1; }
    for (struct dirent *e; (e = readdir(d)) != NULL; ) {
        const size_t l = strlen(e->d_name);
        if (l > 12 && l < 300 && !strcmp(e->d_name + l - 12, ".safetensors") && !strstr(e->d_name, "fp32")) { list = realloc(list, (size_t)(nl + 1) * sizeof *list); if (!list) die("asr convert: sem memoria"); strcpy(list[nl++], e->d_name); }
    }
    closedir(d);
    if (!nl) { fprintf(stderr, "asr convert: nenhum *.safetensors em %s\n", dir); return 1; }
    for (int i = 0; i < nl; i++) { snprintf(one, sizeof one, "%s/%s", dir, list[i]); cv_open_shard(&src, one); }
    for (size_t i = 0; i < src.nst; i++) {
        const char *nm = src.st[i].name;
        if (!strcmp(nm, "proj_out.weight")) continue;            /* copia amarrada da tabela de tokens */
        if (!strncmp(nm, "model.", 6)) nm += 6;
        sd_add(&S, "", nm, &src, &src.st[i], strstr(nm, "embed_positions") != NULL);
    }
    qsort(S.t, (size_t)S.n, sizeof(SdT), sd_t_cmp);
    printf("katana asr convert: %s\n", dir);
    if (sd_write(out, &S, &kv, nkv)) return 1;
    char err[400]; Asr *a = asr_open(out, err, sizeof err);      /* abre o que gravou: nomes, formas e tokens conferidos */
    if (!a) { fprintf(stderr, "asr convert: o arquivo gravado nao abre: %s\n", err); remove(out); return 1; }
    printf("  conferido: %d + %d camadas, largura %d, %d idiomas, %d tokens de texto\n", a->nenc, a->ndec, a->d, a->nlang, a->ntok);
    asr_close(a); free(names); free(ids); free(tk); free(list); free(S.t); free(kv.p);
    return 0;
}
