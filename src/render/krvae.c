/* ============================ render: VAE do Krea 2 (AutoencoderKLQwenImage), decodificador na CPU ===============================
 * katana render krea-vae convert  <pasta-do-vae> <saida.gguf>
 * katana render krea-vae selftest <vae.gguf> <pasta>      compara com meta_vae.bin (h, w), vae_z.bin [h*w][z] e ref_vae_rgb.bin [8h*8w][3]
 *
 * O VAE e de video: as convolucoes sao 3D e causais no tempo (o tempo e preenchido com zeros so para tras). Com UM quadro, os quadros
 * anteriores sao todos zero e so a ultima fatia temporal do peso encontra dados: a convolucao 3D [saida][entrada][kt][kh][kw] e
 * exatamente a 2D com a fatia kt-1. O conversor grava so essa fatia, e daqui em diante tudo e 2D, com a mesma convolucao do Stable
 * (sdn_conv). As convolucoes "time_conv" da ampliacao no tempo so atuam do segundo quadro em diante: nao entram. So o decodificador e
 * convertido (imagem de partida ainda nao ha).
 *
 *   post_quant_conv 1x1, conv_in, meio (resnet, atencao, resnet), 4 blocos de 3 resnets com ampliacao 2x (vizinho mais proximo) + conv 3x3
 *   nos 3 primeiros (a conv corta os canais pela metade), norma, SiLU, conv_out. Fator 8, 16 canais de latente.
 * Norma: por pixel, sobre os canais: x / max(|x|, 1e-12) * raiz(C) * gamma. Atencao do meio: uma cabeca, q, k e v numa conv 1x1 so.
 * O latente do transformador e normalizado por canal: z = v * desvio + media (vae.latents_std, vae.latents_mean, do config.json).
 * Dados em NHWC, float32, imagem em [-1, 1]. */

#define KRV_ZMAX 64
typedef struct { SdgFile g; int z; float mean[KRV_ZMAX], std[KRV_ZMAX]; } KrVae;

/* ---------- conversor ---------- */
static int krv_floats(const JV *o, const char *key, float *out, int max) {
    const JV *a = jget(o, key);
    if (!a || a->t != J_ARR) return 0;
    int n = 0;
    for (size_t i = 0; i < a->n && n < max; i++) out[n++] = (float)a->v[i].num;
    return n;
}
static void krv_add_vec(SdSet *S, const char *name, const float *v, int n) {
    CvSt st; memset(&st, 0, sizeof st); st.nd = 1; st.shape[0] = (uint64_t)n; st.dt = ST_F32;
    CvShard sh; memset(&sh, 0, sizeof sh); sh.base = (const uint8_t *)v;      /* sd_add so soma deslocamentos: um "arquivo" que e o proprio vetor */
    const CvSrcSet src = { &sh, 1, NULL, 0, 0 };
    sd_add(S, "vae.", name, &src, &st, 1);
}
static int krv_convert(const char *dir, const char *out) {
    char p[1200]; JV j; static float mean[KRV_ZMAX], sd[KRV_ZMAX];
    snprintf(p, sizeof p, "%s/config.json", dir);
    if (!cv_json_file(p, &j)) { fprintf(stderr, "render: nao consegui ler %s\n", p); return 1; }
    const int z = (int)jnum(&j, "z_dim", 0);
    if (z < 1 || z > KRV_ZMAX || krv_floats(&j, "latents_mean", mean, KRV_ZMAX) != z || krv_floats(&j, "latents_std", sd, KRV_ZMAX) != z) { fprintf(stderr, "render: %s sem z_dim, latents_mean e latents_std coerentes\n", p); return 1; }
    CvSrcSet src; memset(&src, 0, sizeof src);
    snprintf(p, sizeof p, "%s/diffusion_pytorch_model.safetensors", dir);
    cv_open_shard(&src, p);
    SdSet S; memset(&S, 0, sizeof S); int enc = 0, tim = 0, cut = 0;
    for (size_t i = 0; i < src.nst; i++) {
        const CvSt *t = &src.st[i];
        if (strncmp(t->name, "decoder.", 8) && strncmp(t->name, "post_quant_conv.", 16)) { enc++; continue; }
        if (strstr(t->name, ".time_conv.")) { tim++; continue; }
        SdT *d = sd_add(&S, "vae.", t->name, &src, t, 1);
        if (t->nd == 5) {                                                   /* [saida][entrada][kt][kh][kw] -> a ultima fatia do tempo */
            const uint64_t oi = t->shape[0] * t->shape[1], kt = t->shape[2], sl = t->shape[3] * t->shape[4];
            const size_t es = cv_esz(t->dt); uint8_t *b = xalloc((size_t)(oi * sl), es);
            for (uint64_t k = 0; k < oi; k++) memcpy(b + k * sl * es, d->p + (k * kt + kt - 1) * sl * es, (size_t)sl * es);
            d->p = b; d->nd = 4; d->shape[2] = t->shape[3]; d->shape[3] = t->shape[4]; d->nbytes = oi * sl * 4; cut++;
        } else if (t->nd >= 3 && strlen(t->name) > 6 && !strcmp(t->name + strlen(t->name) - 6, ".gamma")) d->nd = 1;      /* [C,1,1,1] -> [C] */
        else if (t->nd != 1 && t->nd != 4) { fprintf(stderr, "render: %s com %d dimensoes\n", t->name, t->nd); return 1; }
    }
    krv_add_vec(&S, "latents_mean", mean, z); krv_add_vec(&S, "latents_std", sd, z);
    qsort(S.t, (size_t)S.n, sizeof(SdT), sd_t_cmp);
    printf("katana render krea-vae convert: %s\n  %d tensores guardados (%d convolucoes 3D na ultima fatia do tempo); fora: %d do codificador, %d da ampliacao no tempo\n", dir, S.n, cut, enc, tim);
    GBuf kv = {0}; uint64_t nkv = 0;
    gkv_str(&kv, "general.architecture", "kreavae"); nkv++;
    gkv_str(&kv, "general.type", "model"); nkv++;
    gkv_str(&kv, "general.name", "Krea 2 VAE (decodificador, um quadro)"); nkv++;
    gkv_str(&kv, "general.quantized_by", "katana"); nkv++;
    gkv_u32(&kv, "kreavae.latent_channels", (uint32_t)z); nkv++;
    return sd_write(out, &S, &kv, nkv);
}

/* ---------- decodificador ---------- */
static int krv_load(KrVae *v, const char *path) {
    memset(v, 0, sizeof *v);
    if (!sdg_open(&v->g, path)) return 0;
    v->z = (int)sdg_kv_u32(&v->g, "kreavae.latent_channels", 0);
    int ok = v->z >= 1 && v->z <= KRV_ZMAX;
    const float *m = ok ? sdc_vec(&v->g, "vae.latents_mean", v->z, &ok) : NULL, *s = ok ? sdc_vec(&v->g, "vae.latents_std", v->z, &ok) : NULL;
    if (!ok) { fprintf(stderr, "render: %s nao e o VAE do Krea 2 (krea-vae convert)\n", path); return 0; }
    memcpy(v->mean, m, (size_t)v->z * 4); memcpy(v->std, s, (size_t)v->z * 4);
    return 1;
}

typedef struct { float *Y; const float *X, *gm; int C, silu; } KrvNorm;
static void krv_norm_job(void *cx, int p0, int p1) {
    const KrvNorm *j = cx; const int C = j->C;
    for (int p = p0; p < p1; p++) {
        const float *x = j->X + (size_t)p * C; float *y = j->Y + (size_t)p * C;
        double s = 0; for (int c = 0; c < C; c++) s += (double)x[c] * x[c];
        const double nr = sqrt(s); const float k = (float)(sqrt((double)C) / (nr > 1e-12 ? nr : 1e-12));
        for (int c = 0; c < C; c++) { float a = x[c] * k * j->gm[c]; if (j->silu) a = a / (1.0f + expf(-a)); y[c] = a; }
    }
}
static int krv_norm(float *Y, const float *X, int n, int C, const SdgFile *g, const char *base, int silu) {
    char nm[220]; int ok = 1; snprintf(nm, sizeof nm, "%s.gamma", base);
    const float *gm = sdc_vec(g, nm, C, &ok); if (!ok) return 0;
    KrvNorm j = { Y, X, gm, C, silu }; pool_for(krv_norm_job, &j, n, 256);
    return 1;
}
/* convolucao com preenchimento que mantem o tamanho; *x (entrada, C canais) e trocado pela saida e *C pelos canais dela */
static int krv_conv(const SdgFile *g, const char *base, int pad, float **x, int H, int W, int *C) {
    int cin, cout;
    if (!sdn_conv_cin_cout(g, base, &cin, &cout) || cin != *C) { fprintf(stderr, "render: convolucao %s ausente ou com entrada diferente de %d\n", base, *C); return 0; }
    float *y = sdn_alloc((size_t)H * W * cout);
    const int ok = sdn_conv(y, *x, H, W, g, base, 1, pad, NULL, NULL);
    free(*x); *x = y; *C = cout;
    return ok;
}
/* resnet: norma+SiLU, conv, norma+SiLU, conv, mais a entrada (com conv 1x1 quando os canais mudam) */
static int krv_res(const SdgFile *g, const char *pfx, float **x, int H, int W, int *C) {
    char b[220]; const size_t n = (size_t)H * W; int c = *C, cs = *C, ok;
    float *h = sdn_alloc(n * c);
    snprintf(b, sizeof b, "%s.norm1", pfx); ok = krv_norm(h, *x, (int)n, c, g, b, 1);
    snprintf(b, sizeof b, "%s.conv1", pfx); ok = ok && krv_conv(g, b, 1, &h, H, W, &c);
    snprintf(b, sizeof b, "%s.norm2", pfx); ok = ok && krv_norm(h, h, (int)n, c, g, b, 1);
    snprintf(b, sizeof b, "%s.conv2", pfx); ok = ok && krv_conv(g, b, 1, &h, H, W, &c);
    snprintf(b, sizeof b, "%s.conv_shortcut.weight", pfx);
    if (ok && sdg_find(g, b)) { snprintf(b, sizeof b, "%s.conv_shortcut", pfx); ok = krv_conv(g, b, 0, x, H, W, &cs); }
    if (ok && cs != c) { fprintf(stderr, "render: %s muda de %d para %d canais sem conv_shortcut\n", pfx, cs, c); ok = 0; }
    if (ok) { for (size_t i = 0; i < n * c; i++) (*x)[i] += h[i]; *C = c; }
    free(h);
    return ok;
}
static int krv_attn(const SdgFile *g, const char *pfx, float *x, int H, int W, int C) {
    char b[220]; const int n = H * W; int c = C, ok;
    float *t = sdn_alloc((size_t)n * C);
    snprintf(b, sizeof b, "%s.norm", pfx); ok = krv_norm(t, x, n, C, g, b, 0);
    snprintf(b, sizeof b, "%s.to_qkv", pfx); ok = ok && krv_conv(g, b, 0, &t, H, W, &c);
    if (ok && c != 3 * C) { fprintf(stderr, "render: %s com %d canais, esperado %d\n", b, c, 3 * C); ok = 0; }
    if (ok) {
        float *q = sdn_alloc((size_t)n * C), *k = sdn_alloc((size_t)n * C), *v = sdn_alloc((size_t)n * C), *a = sdn_alloc((size_t)n * C);
        for (int p = 0; p < n; p++) { const float *s = t + (size_t)p * 3 * C; memcpy(q + (size_t)p * C, s, (size_t)C * 4); memcpy(k + (size_t)p * C, s + C, (size_t)C * 4); memcpy(v + (size_t)p * C, s + 2 * C, (size_t)C * 4); }
        sdn_attention(a, q, k, v, n, n, C, 1);
        free(q); free(k); free(v); c = C;
        snprintf(b, sizeof b, "%s.proj", pfx); ok = krv_conv(g, b, 0, &a, H, W, &c) && c == C;
        if (ok) for (size_t i = 0; i < (size_t)n * C; i++) x[i] += a[i];
        free(a);
    }
    free(t);
    return ok;
}

/* latente ja sem a normalizacao [h*w][z] -> imagem [H*W][3] em [-1, 1] (memoria nova) ou NULL */
static float *krv_decode(const KrVae *v, const float *lat, int h, int w, int *Ho, int *Wo) {
    const SdgFile *g = &v->g; int H = h, W = w, C = v->z, ok; char b[220];
    float *x = sdn_alloc((size_t)H * W * C); memcpy(x, lat, (size_t)H * W * C * 4);
    ok = krv_conv(g, "vae.post_quant_conv", 0, &x, H, W, &C) && krv_conv(g, "vae.decoder.conv_in", 1, &x, H, W, &C)
      && krv_res(g, "vae.decoder.mid_block.resnets.0", &x, H, W, &C) && krv_attn(g, "vae.decoder.mid_block.attentions.0", x, H, W, C)
      && krv_res(g, "vae.decoder.mid_block.resnets.1", &x, H, W, &C);
    for (int blk = 0; ok; blk++) {
        snprintf(b, sizeof b, "vae.decoder.up_blocks.%d.resnets.0.conv1.weight", blk); if (!sdg_find(g, b)) break;
        for (int l = 0; ok; l++) {
            snprintf(b, sizeof b, "vae.decoder.up_blocks.%d.resnets.%d.conv1.weight", blk, l); if (!sdg_find(g, b)) break;
            snprintf(b, sizeof b, "vae.decoder.up_blocks.%d.resnets.%d", blk, l); ok = krv_res(g, b, &x, H, W, &C);
        }
        snprintf(b, sizeof b, "vae.decoder.up_blocks.%d.upsamplers.0.resample.1.weight", blk);
        if (ok && sdg_find(g, b)) {
            float *u = sdn_alloc((size_t)4 * H * W * C); sdr_upsample2x(u, x, H, W, C);
            free(x); x = u; H *= 2; W *= 2;
            snprintf(b, sizeof b, "vae.decoder.up_blocks.%d.upsamplers.0.resample.1", blk); ok = krv_conv(g, b, 1, &x, H, W, &C);
        }
    }
    ok = ok && krv_norm(x, x, H * W, C, g, "vae.decoder.norm_out", 1) && krv_conv(g, "vae.decoder.conv_out", 1, &x, H, W, &C);
    if (ok && C != 3) { fprintf(stderr, "render: o VAE devolveu %d canais\n", C); ok = 0; }
    if (!ok) { free(x); return NULL; }
    for (size_t i = 0; i < (size_t)H * W * 3; i++) x[i] = x[i] < -1.0f ? -1.0f : x[i] > 1.0f ? 1.0f : x[i];
    *Ho = H; *Wo = W;
    return x;
}

/* ---------- teste e comando ---------- */
static int krv_selftest(const char *gguf, const char *dir) {
    static KrVae v; if (!krv_load(&v, gguf)) return 1;
    float *meta = krd_ref(dir, "meta_vae.bin", 2); if (!meta) return 1;
    const int h = (int)meta[0], w = (int)meta[1]; int H, W;
    float *z = krd_ref(dir, "vae_z.bin", (size_t)h * w * v.z); if (!z) return 1;
    float *im = krv_decode(&v, z, h, w, &H, &W);
    const int bad = !im || krd_cmp(dir, "VAE: latente -> imagem [H*W][3]", "ref_vae_rgb.bin", im, (size_t)H * W * 3);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad;
}
static int krv_main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[0], "convert")) return krv_convert(argv[1], argv[2]);
    if (argc >= 3 && !strcmp(argv[0], "selftest")) return krv_selftest(argv[1], argv[2]);
    fprintf(stderr, "uso: katana render krea-vae convert <pasta-do-vae> <saida.gguf>\n     katana render krea-vae selftest <vae.gguf> <pasta com a referencia>\n");
    return 1;
}
