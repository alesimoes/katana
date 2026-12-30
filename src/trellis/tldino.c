/* ============================ trellis: codificador de imagem (DINOv3 ViT) ===============================
 * A condicao do gerador de objetos 3D (docs/trellis.md): a foto, ja recortada e sobre fundo preto, em 512x512 e em 1024x1024, vira
 * 1 + 4 + (lado/16)^2 fichas de 1024 valores (classe, 4 registros e os patches, linha por linha). O pipeline nao usa a norma final
 * treinada do modelo: depois da ultima camada normaliza cada ficha sem ganho nem vies (eps 1e-5).
 *
 * Uma camada (ViT-L/16: 24 camadas, dim 1024, 16 cabecas de 64, MLP 4096; tudo lido das formas e das chaves do GGUF):
 *   x += lambda1 * o_proj( atencao( q, k, v ) )     entrada LN(x) com ganho e vies (norm1); k_proj nao tem vies
 *   x += lambda2 * down_proj( gelu( up_proj( LN(x) ) ) )      GELU exata (erf)
 * RoPE em 2 eixos so nos patches (classe e registros nao giram): centro do patch em [-1, 1] (linha, coluna), hd/4 frequencias
 * 1 / theta^(4j/hd) com theta 100, angulo = 2 pi * coordenada * frequencia; os hd/2 angulos (linha, depois coluna) repetem-se nas duas
 * metades do vetor e o giro junta o valor i com o i + hd/2: y[i] = x[i] cos - x[i + hd/2] sin; y[i + hd/2] = x[i + hd/2] cos + x[i] sin.
 *
 * Entrada de tld_forward: img [H][W][3] ja normalizada ((v/255 - media) / desvio, media 0.485 0.456 0.406, desvio 0.229 0.224 0.225).
 * Com placa NVIDIA as camadas rodam nela (tlc_dino, tlflow_cu.c), nas outras pelo Vulkan (tlfv_dino, tlflow_vk.c); aqui ficam a montagem das fichas e a conta na CPU, referencia e reserva.
 * Estado: confere com a referencia em numpy num modelo minusculo de pesos aleatorios. Os pesos de verdade
 * nao foram rodados. O arquivo da maquina (models/dinov3/dino_f16.gguf, conversao de terceiros) tem os mesmos nomes de tensores e as
 * chaves trellis2.dino.* lidas aqui (conferido no cabecalho dele); o nosso conversor grava as mesmas chaves. */

typedef struct { FxDit F; int dim, heads, hd, layers, mlp, reg, patch; float theta, eps; } TlDino;

static int tld_open(TlDino *M, const char *path) {
    memset(M, 0, sizeof *M);
    if (!fxd_open(&M->F, path)) return 0;
    const SdgFile *g = &M->F.g;
    const SdgInfo *pe = sdg_find(g, "embeddings.patch_embeddings.weight"), *up = sdg_find(g, "layer.0.mlp.up_proj.weight"), *rg = sdg_find(g, "embeddings.register_tokens");
    if (!pe || !up || (pe->nd != 2 && pe->nd != 4) || pe->type > 1 || !sdg_find(g, "embeddings.cls_token") || !sdg_find(g, "layer.0.attention.q_proj.weight")) { fprintf(stderr, "trellis: %s nao e o codificador de imagem convertido (faltam embeddings.*, layer.0.*)\n", path); return 0; }
    if (sdg_find(g, "layer.0.mlp.gate_proj.weight")) { fprintf(stderr, "trellis: %s usa o MLP com portao, que este codificador nao faz\n", path); return 0; }
    M->dim = (int)pe->dim[pe->nd - 1]; M->mlp = (int)up->dim[1];      /* peso dos patches: [dim][3*p*p] (nosso conversor) ou [dim][3][p][p] (GGUF de terceiros); os dados sao os mesmos */
    M->reg = rg ? (int)(sdg_elems(rg) / (uint64_t)M->dim) : 0;
    M->heads = (int)sdg_kv_u32(g, "trellis2.dino.n_heads", 0); M->patch = (int)sdg_kv_u32(g, "trellis2.dino.patch_size", 0);
    M->theta = sdg_kv_f32(g, "trellis2.dino.rope_theta", 100.0f); M->eps = sdg_kv_f32(g, "trellis2.dino.layer_norm_eps", 1e-5f);
    if (M->heads < 1 || M->patch < 1 || M->dim % M->heads || (M->dim / M->heads) % 4 || sdg_elems(pe) != (uint64_t)M->dim * 3 * M->patch * M->patch) { fprintf(stderr, "trellis: %s: cabecas %d, patch %d e dim %d nao fecham\n", path, M->heads, M->patch, M->dim); return 0; }
    M->hd = M->dim / M->heads;
    while (M->layers < 512) { char nm[80]; snprintf(nm, sizeof nm, "layer.%d.norm1.weight", M->layers); if (!sdg_find(g, nm)) break; M->layers++; }
    return 1;
}
static int tld_tokens(const TlDino *M, int H, int W) { return 1 + M->reg + (H / M->patch) * (W / M->patch); }

/* giro do RoPE nas fichas a partir de npre: X [n][nh*hd] no lugar; cs/sn [patches][hd/2] */
typedef struct { float *X; const float *cs, *sn; int nh, hd, npre; } TldRot;
static void tld_rot_job(void *cx, int i0, int i1) {
    const TldRot *j = cx; const int half = j->hd / 2;
    for (int i = i0; i < i1; i++) {                          /* i = patch * nh + cabeca */
        const int p = i / j->nh, h = i % j->nh;
        float *x = j->X + ((size_t)(j->npre + p) * j->nh + (size_t)h) * j->hd;
        const float *c = j->cs + (size_t)p * half, *s = j->sn + (size_t)p * half;
        for (int k = 0; k < half; k++) { const float a = x[k], b = x[k + half]; x[k] = a * c[k] - b * s[k]; x[k + half] = b * c[k] + a * s[k]; }
    }
}
typedef struct { float *X; size_t n; } TldAct;
static void tld_gelu_job(void *cx, int r0, int r1) { const TldAct *j = cx; for (size_t i = (size_t)r0 * 4096; i < (size_t)r1 * 4096 && i < j->n; i++) j->X[i] = 0.5f * j->X[i] * (1.0f + erff(j->X[i] * 0.70710678f)); }

static int tlc_dino(const TlDino *M, float *x, int n, int npre, const float *cs, const float *sn);      /* tlflow_cu.c */
static int tlfv_dino(const TlDino *M, float *x, int n, int npre, const float *cs, const float *sn);     /* tlflow_vk.c */
/* fecha o modelo: solta os paineis da CPU e os pesos da placa */
static void tld_close(TlDino *M) { (void)M; fxd_wdrop(); tlc_release(); tlfv_release(); }

/* img [H][W][3] normalizada, H e W multiplos do patch; out [tld_tokens][dim]. 1 = ok */
static int tld_forward(const TlDino *M, const float *img, int H, int W, float *out) {
    const FxDit *F = &M->F; const SdgFile *g = &F->g;
    const int D = M->dim, P = M->patch, nh = M->heads, hd = M->hd, hp = H / P, wp = W / P, np = hp * wp, npre = 1 + M->reg, n = npre + np;
    if (H % P || W % P || np < 1) { fprintf(stderr, "trellis: imagem %dx%d nao e multipla do patch %d\n", W, H, P); return 0; }
    int ok = 0;
    float *x = out, *a = xalloc((size_t)n * D, 4), *q = xalloc((size_t)n * D, 4), *k = xalloc((size_t)n * D, 4), *v = xalloc((size_t)n * D, 4), *o = xalloc((size_t)n * D, 4);
    float *u = xalloc((size_t)n * M->mlp, 4), *cs = xalloc((size_t)np * (hd / 2), 4), *sn = xalloc((size_t)np * (hd / 2), 4);
    float *w1 = NULL, *b1 = NULL, *l1 = NULL;
    {   /* fichas: classe, registros, patches (o patch vira um vetor na ordem canal, linha, coluna: a do peso da convolucao) */
        float *pv = xalloc((size_t)np * 3 * P * P, 4);
        for (int i = 0; i < hp; i++) for (int j = 0; j < wp; j++) {
            float *d = pv + ((size_t)i * wp + j) * 3 * P * P;
            for (int c = 0; c < 3; c++) for (int yy = 0; yy < P; yy++) for (int xx = 0; xx < P; xx++) d[(c * P + yy) * P + xx] = img[((size_t)(i * P + yy) * W + (size_t)(j * P + xx)) * 3 + c];
        }
        const SdgInfo *pe = sdg_find(g, "embeddings.patch_embeddings.weight");
        float *pb = tl_vec(g, (uint64_t)D, "embeddings.patch_embeddings.bias");
        const int r = pe && pb;
        if (r) { const VtMat Wp = { sdg_data(g, pe), pe->type == 0 ? VT_F32 : VT_F16, D, 3 * P * P }; vt_linear(x + (size_t)npre * D, pv, np, &Wp, pb); }
        free(pv); free(pb);
        float *cls = tl_vec(g, (uint64_t)D, "embeddings.cls_token"), *rg = M->reg ? tl_vec(g, (uint64_t)M->reg * D, "embeddings.register_tokens") : NULL;
        if (cls) memcpy(x, cls, (size_t)D * 4);
        if (rg) memcpy(x + D, rg, (size_t)M->reg * D * 4);
        const int bad = !r || !cls || (M->reg && !rg);
        free(cls); free(rg);
        if (bad) goto done;
    }
    for (int p = 0; p < np; p++) {
        const double co[2] = { ((double)(p / wp) + 0.5) / hp * 2.0 - 1.0, ((double)(p % wp) + 0.5) / wp * 2.0 - 1.0 };
        for (int ax = 0; ax < 2; ax++) for (int j = 0; j < hd / 4; j++) {
            const double ang = 2.0 * 3.14159265358979323846 * co[ax] / pow((double)M->theta, 4.0 * j / (double)hd);
            cs[(size_t)p * (hd / 2) + ax * (hd / 4) + j] = (float)cos(ang); sn[(size_t)p * (hd / 2) + ax * (hd / 4) + j] = (float)sin(ang);
        }
    }
    if (tlc_dino(M, x, n, npre, cs, sn) || tlfv_dino(M, x, n, npre, cs, sn)) { ok = 1; goto done; }
    for (int l = 0; l < M->layers; l++) {
        char kn[100]; snprintf(kn, sizeof kn, "layer.%d.attention.k_proj.bias", l);
        const int kb = sdg_find(g, kn) != NULL;
        w1 = tl_vec(g, (uint64_t)D, "layer.%d.norm1.weight", l); b1 = tl_vec(g, (uint64_t)D, "layer.%d.norm1.bias", l); l1 = tl_vec(g, (uint64_t)D, "layer.%d.layer_scale1.lambda1", l);
        if (!w1 || !b1 || !l1) goto done;
        tl_ln(a, x, n, D, M->eps, w1, b1, 0);
        if (!tl_lin(F, q, a, n, D, 1, "layer.%d.attention.q_proj", l) || !tl_lin(F, k, a, n, D, kb, "layer.%d.attention.k_proj", l) || !tl_lin(F, v, a, n, D, 1, "layer.%d.attention.v_proj", l)) goto done;
        { TldRot j = { q, cs, sn, nh, hd, npre }; pool_for(tld_rot_job, &j, np * nh, 16); j.X = k; pool_for(tld_rot_job, &j, np * nh, 16); }
        tl_attention(o, q, (size_t)D, k, (size_t)D, v, (size_t)D, n, n, nh, hd);
        if (!tl_lin(F, a, o, n, D, 1, "layer.%d.attention.o_proj", l)) goto done;
        fxd_axpy_gate(x, l1, a, n, D);
        free(w1); free(b1); free(l1);
        w1 = tl_vec(g, (uint64_t)D, "layer.%d.norm2.weight", l); b1 = tl_vec(g, (uint64_t)D, "layer.%d.norm2.bias", l); l1 = tl_vec(g, (uint64_t)D, "layer.%d.layer_scale2.lambda1", l);
        if (!w1 || !b1 || !l1) goto done;
        tl_ln(a, x, n, D, M->eps, w1, b1, 0);
        if (!tl_lin(F, u, a, n, D, 1, "layer.%d.mlp.up_proj", l)) goto done;
        { TldAct j = { u, (size_t)n * M->mlp }; pool_for(tld_gelu_job, &j, (int)(((size_t)n * M->mlp + 4095) / 4096), 4); }
        if (!tl_lin(F, a, u, n, M->mlp, 1, "layer.%d.mlp.down_proj", l)) goto done;
        fxd_axpy_gate(x, l1, a, n, D);
        free(w1); free(b1); free(l1); w1 = b1 = l1 = NULL;
    }
    tl_ln(x, x, n, D, 1e-5, NULL, NULL, 0);
    ok = 1;
done:
    free(a); free(q); free(k); free(v); free(o); free(u); free(cs); free(sn); free(w1); free(b1); free(l1);
    return ok;
}
