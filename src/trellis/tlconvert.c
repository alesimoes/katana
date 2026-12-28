/* ============================ trellis: conversor dos pesos para GGUF ===============================
 * katana trellis convert <arquivo.safetensors> <saida.gguf>
 * Converte um checkpoint do gerador de objetos 3D (docs/trellis.md). O tipo vem do JSON ao lado (o mesmo nome com .json; para o
 * codificador de imagem, o config.json da pasta):
 *   SparseStructureFlowModel, SLatFlowModel          transformadores de fluxo: nomes mantidos
 *   SparseStructureDecoder / Encoder                 convolucoes 3D densas: peso [saida][entrada][3][3][3] reordenado para [saida][27][entrada]
 *   FlexiDualGridVaeDecoder / Encoder, SparseUnetVaeDecoder / Encoder
 *                                                    convolucoes esparsas: o peso ja vem [saida][3][3][3][entrada]; so muda a forma
 *   model_type dinov3_vit                            codificador de imagem: o peso dos patches [dim][3][p][p] vira [dim][3*p*p]; a ficha de
 *                                                    classe vira [dim] e os registros [n][dim]
 * Em todos, o vizinho k = (a*3 + b)*3 + c do [27] e o deslocamento (a-1, b-1, c-1) nos eixos na ordem em que o modelo os guarda.
 * Tensores de 2 ou mais dimensoes com 65536 valores ou mais ficam em 16 bits: BF16 como na origem nos transformadores de fluxo (e o que
 * os produtos da placa leem; nada e convertido, entao nao ha valor que estoure), F16 nos demais; o resto em F32. Uma convolucao que ja
 * vem em F32 fica em F32 (input_layer e out_layer do decodificador da estrutura, que o codigo publico calcula fora da meia precisao).
 * Chaves: general.architecture = trellis2.<tipo>; trellis.resolution; para o codificador de imagem, trellis2.dino.* (as mesmas do GGUF de terceiros em models/dinov3). */

static int tlc_ends(const char *s, const char *suf) { const size_t a = strlen(s), b = strlen(suf); return a >= b && !strcmp(s + a - b, suf); }

static int tlc_convert(const char *st, const char *out) {
    char p[2100]; JV j; int have = 0;
    if (!tlc_ends(st, ".safetensors")) { fprintf(stderr, "trellis: %s nao termina em .safetensors\n", st); return 1; }
    snprintf(p, sizeof p, "%.*s.json", (int)(strlen(st) - 12), st);
    { FILE *f = fopen(p, "rb"); if (f) { fclose(f); have = cv_json_file(p, &j); } }
    if (!have) {
        const char *sl = strrchr(st, '/');
        if (sl) snprintf(p, sizeof p, "%.*s/config.json", (int)(sl - st), st); else snprintf(p, sizeof p, "config.json");
        FILE *f = fopen(p, "rb"); if (f) { fclose(f); have = cv_json_file(p, &j); }
    }
    if (!have) { fprintf(stderr, "trellis: nao achei o JSON de %s (o mesmo nome com .json, ou config.json na pasta)\n", st); return 1; }
    const char *name = jstr(&j, "name"), *mt = jstr(&j, "model_type");
    const JV *args = jget(&j, "args");
    enum { K_FLOW, K_DENSE, K_SPARSE, K_DINO } kind;
    const char *arch;
    if (name && (!strcmp(name, "SparseStructureFlowModel") || !strcmp(name, "SLatFlowModel"))) { kind = K_FLOW; arch = !strcmp(name, "SLatFlowModel") ? "trellis2.slat-flow" : "trellis2.ss-flow"; }
    else if (name && (!strcmp(name, "SparseStructureDecoder") || !strcmp(name, "SparseStructureEncoder"))) { kind = K_DENSE; arch = "trellis2.ss-vae"; }
    else if (name && (!strncmp(name, "FlexiDualGridVae", 16) || !strncmp(name, "SparseUnetVae", 13))) { kind = K_SPARSE; arch = !strncmp(name, "Flexi", 5) ? "trellis2.shape-vae" : "trellis2.tex-vae"; }
    else if (mt && !strcmp(mt, "dinov3_vit")) { kind = K_DINO; arch = "trellis2.dino"; }
    else { fprintf(stderr, "trellis: %s: tipo de modelo nao reconhecido (name %s, model_type %s)\n", p, name ? name : "-", mt ? mt : "-"); return 1; }

    CvSrcSet src; memset(&src, 0, sizeof src);
    cv_open_shard(&src, st);
    SdSet S; memset(&S, 0, sizeof S); int conv = 0;
    for (size_t i = 0; i < src.nst; i++) {
        const CvSt *t = &src.st[i];
        uint64_t cnt = 1; for (int d = 0; d < t->nd; d++) cnt *= t->shape[d];
        SdT *d = sd_add(&S, "", t->name, &src, t, t->nd < 2 || cnt < 65536 || (t->nd == 5 && t->dt == ST_F32));
        if (kind == K_FLOW && d->otype == 1 && t->dt == ST_BF16) d->otype = 30;      /* os produtos da placa leem BF16 como esta: sem conversao nem perda */
        if (t->nd == 5) {
            if (t->shape[2] != 3 || (kind == K_DENSE ? t->shape[3] != 3 || t->shape[4] != 3 : kind != K_SPARSE || t->shape[1] != 3 || t->shape[3] != 3)) { fprintf(stderr, "trellis: %s: convolucao com forma inesperada\n", t->name); return 1; }
            if (kind == K_DENSE) {                                            /* [saida][entrada][27] -> [saida][27][entrada] */
                const uint64_t co = t->shape[0], ci = t->shape[1]; const size_t es = cv_esz(t->dt);
                uint8_t *b = xalloc((size_t)(co * ci * 27), es);
                for (uint64_t o = 0; o < co; o++) for (uint64_t c = 0; c < ci; c++) for (uint64_t k = 0; k < 27; k++)
                    memcpy(b + ((o * 27 + k) * ci + c) * es, d->p + ((o * ci + c) * 27 + k) * es, es);
                d->p = b; d->shape[1] = 27; d->shape[2] = ci;
            } else { d->shape[2] = t->shape[4]; d->shape[1] = 27; }
            d->nd = 3; conv++;
        } else if (kind == K_DINO && t->nd == 4) { d->nd = 2; d->shape[1] = t->shape[1] * t->shape[2] * t->shape[3]; }      /* patches */
        else if (kind == K_DINO && t->nd == 3) {                               /* [1][n][dim]: classe e mascara -> [dim]; registros -> [n][dim] */
            if (t->shape[1] == 1) { d->nd = 1; d->shape[0] = t->shape[2]; } else { d->nd = 2; d->shape[0] = t->shape[1]; d->shape[1] = t->shape[2]; }
        } else if (t->nd > 2) { fprintf(stderr, "trellis: %s com %d dimensoes\n", t->name, t->nd); return 1; }
    }
    qsort(S.t, (size_t)S.n, sizeof(SdT), sd_t_cmp);
    printf("katana trellis convert: %s (%s)\n  %d tensores, %d convolucoes 3D\n", st, arch, S.n, conv);
    GBuf kv = {0}; uint64_t nkv = 0;
    gkv_str(&kv, "general.architecture", arch); nkv++;
    gkv_str(&kv, "general.type", "model"); nkv++;
    gkv_str(&kv, "general.quantized_by", "katana"); nkv++;
    if (args && jget(args, "resolution")) { gkv_u32(&kv, "trellis.resolution", (uint32_t)jnum(args, "resolution", 0)); nkv++; }
    if (kind == K_DINO) {
        gkv_u32(&kv, "trellis2.dino.n_heads", (uint32_t)jnum(&j, "num_attention_heads", 0)); nkv++;
        gkv_u32(&kv, "trellis2.dino.patch_size", (uint32_t)jnum(&j, "patch_size", 0)); nkv++;
        gkv_u32(&kv, "trellis2.dino.num_register_tokens", (uint32_t)jnum(&j, "num_register_tokens", 0)); nkv++;
        cv_kv_f32(&kv, "trellis2.dino.rope_theta", (float)jnum(&j, "rope_theta", 100.0)); nkv++;
        cv_kv_f32(&kv, "trellis2.dino.layer_norm_eps", (float)jnum(&j, "layer_norm_eps", 1e-5)); nkv++;
    }
    return sd_write(out, &S, &kv, nkv);
}
