/* ============================ audio: codificador e decodificador ===============================
 * Whisper (docs/asr.md): duas convolucoes de largura 3 (a segunda com passo 2), posicoes gravadas no arquivo, blocos de atencao com a
 * norma antes; o decodificador tem atencao causal, atencao sobre o audio e a saida amarrada a tabela de tokens. Float32 na CPU, com o
 * produto de matrizes de vision/tensor.c; os pesos F16 ficam no arquivo mapeado. Todas as dimensoes vem do GGUF. */
typedef struct { VtMat q, k, v, o; const float *qb, *vb, *ob; } AsrAtt;
typedef struct { const float *n1g, *n1b, *n2g, *n2b, *n3g, *n3b, *b1, *b2; AsrAtt self, cross; VtMat f1, f2; } AsrLayer;
struct Asr {
    SdgFile g;
    int nm, d, heads, ff, nenc, ndec, actx, tctx, vocab;
    VtMat c1, c2, emb; const float *c1b, *c2b, *epos, *dpos, *eng, *enb, *dng, *dnb;
    AsrLayer *enc, *dec;
    AsrMel mel;
    /* tokens */
    int sot, eot, transcribe, translate, prev, nots, tsb;      /* tsb: primeiro token de tempo (0,00 s) */
    int nlang; char (*lang)[12]; int *lang_id;
    int nsup, nbsup; int32_t *sup, *bsup;
    char **tok; int ntok;                                       /* bytes de cada token de texto (terminados em zero) */
    int *toklen;
    /* estado */
    float *ck, *cv;                                             /* [camada][actx][d]: chaves e valores do audio */
    float *sk, *sv;                                             /* [camada][tctx][d]: atencao causal */
};

static float asr_dot(const float *a, const float *b, int n) {
    int i = 0; float s = 0.0f;
#ifdef __AVX2__
    __m256 x = _mm256_setzero_ps(), y = x;
    for (; i + 16 <= n; i += 16) { x = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), x); y = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 8), _mm256_loadu_ps(b + i + 8), y); }
    float t[8]; _mm256_storeu_ps(t, _mm256_add_ps(x, y));
    for (int k = 0; k < 8; k++) s += t[k];
#endif
    for (; i < n; i++) s += a[i] * b[i];
    return s;
}
static void asr_axpy(float *y, const float *x, float a, int n) {
    int i = 0;
#ifdef __AVX2__
    const __m256 v = _mm256_set1_ps(a);
    for (; i + 8 <= n; i += 8) _mm256_storeu_ps(y + i, _mm256_fmadd_ps(v, _mm256_loadu_ps(x + i), _mm256_loadu_ps(y + i)));
#endif
    for (; i < n; i++) y[i] += a * x[i];
}
/* linha r do peso vezes x, sem abrir o peso antes */
static float asr_rowdot(const VtMat *W, int r, const float *x) {
    const int n = W->cols;
    if (W->type == VT_F32) return asr_dot((const float *)W->p + (size_t)r * n, x, n);
    const uint16_t *h = (const uint16_t *)W->p + (size_t)r * n; int i = 0; float s = 0.0f;
#ifdef __AVX2__
    __m256 a = _mm256_setzero_ps(), b = a;
    for (; i + 16 <= n; i += 16) {
        a = _mm256_fmadd_ps(_mm256_cvtph_ps(_mm_loadu_si128((const __m128i *)(h + i))), _mm256_loadu_ps(x + i), a);
        b = _mm256_fmadd_ps(_mm256_cvtph_ps(_mm_loadu_si128((const __m128i *)(h + i + 8))), _mm256_loadu_ps(x + i + 8), b);
    }
    float t[8]; _mm256_storeu_ps(t, _mm256_add_ps(a, b));
    for (int k = 0; k < 8; k++) s += t[k];
#endif
    for (; i < n; i++) s += f16_to_f32(h[i]) * x[i];
    return s;
}
typedef struct { float *Y; const float *X, *bias; const VtMat *W; int n; size_t ldy; } AsrRowJob;
static void asr_row_job(void *cx, int r0, int r1) {
    const AsrRowJob *j = cx;
    for (int r = r0; r < r1; r++) for (int i = 0; i < j->n; i++) j->Y[(size_t)i * j->ldy + r] = asr_rowdot(j->W, r, j->X + (size_t)i * j->W->cols) + (j->bias ? j->bias[r] : 0.0f);
}
/* Y[n][linhas] = X * W^T + vies. Poucas entradas (um token por vez): direto do F16; muitas: em paineis */
static void asr_lin(float *Y, size_t ldy, const float *X, int n, const VtMat *W, const float *bias) {
    if (n < 8) { AsrRowJob j = { Y, X, bias, W, n, ldy }; pool_for(asr_row_job, &j, W->rows, 64); return; }
    float *B = vt_pack(W);
    VtLinJob j = { Y, X, B, bias, n, W->cols, W->rows, ldy, (size_t)W->cols };
    pool_for(vt_lin_job, &j, (n + VT_ROWS - 1) / VT_ROWS, 1);
    vt_free(B);
}
static void asr_add(float *x, const float *y, size_t n) { for (size_t i = 0; i < n; i++) x[i] += y[i]; }

/* convolucao de largura 3, borda zero: junta as tres entradas de cada saida (canal, posicao: a ordem do peso) e multiplica */
static void asr_conv3(float *Y, const float *X, int nin, int cin, int step, const VtMat *W, const float *bias) {
    const int n = (nin + step - 1) / step; float *G = vt_alloc((size_t)n * cin * 3 * 4);
    for (int t = 0; t < n; t++) for (int k = 0; k < 3; k++) {
        const int at = t * step + k - 1; const float *x = at >= 0 && at < nin ? X + (size_t)at * cin : NULL; float *g = G + (size_t)t * cin * 3 + k;
        for (int c = 0; c < cin; c++) g[(size_t)c * 3] = x ? x[c] : 0.0f;
    }
    asr_lin(Y, (size_t)W->rows, G, n, W, bias);
    vt_free(G);
}

static void asr_ffn(float *x, float *h, float *t, int n, int d, int ff, const AsrLayer *L) {      /* h: norma ja aplicada; t[n][ff] */
    asr_lin(t, (size_t)ff, h, n, &L->f1, L->b1); vt_gelu(t, n, (size_t)ff, 1);
    asr_lin(h, (size_t)d, t, n, &L->f2, L->b2); asr_add(x, h, (size_t)n * d);
}
/* mel[2*actx][nm] -> out[actx][d] */
static void asr_encode(const Asr *a, const float *mel, float *out) {
    const int T = a->actx, d = a->d; const size_t N = (size_t)T * d;
    float *y = vt_alloc(2 * N * 4), *h = vt_alloc(N * 4), *q = vt_alloc(3 * N * 4), *t = vt_alloc((size_t)T * a->ff * 4);
    asr_conv3(y, mel, 2 * T, a->nm, 1, &a->c1, a->c1b); vt_gelu(y, 2 * T, (size_t)d, 1);
    asr_conv3(out, y, 2 * T, d, 2, &a->c2, a->c2b); vt_gelu(out, T, (size_t)d, 1);
    asr_add(out, a->epos, N);
    for (int l = 0; l < a->nenc; l++) {
        const AsrLayer *L = &a->enc[l];
        vt_layernorm(h, out, T, d, L->n1g, L->n1b, 1e-5f);
        asr_lin(q, 3 * (size_t)d, h, T, &L->self.q, L->self.qb); asr_lin(q + d, 3 * (size_t)d, h, T, &L->self.k, NULL); asr_lin(q + 2 * d, 3 * (size_t)d, h, T, &L->self.v, L->self.vb);
        vt_attention(h, q, T, d, a->heads);
        asr_lin(y, (size_t)d, h, T, &L->self.o, L->self.ob); asr_add(out, y, N);
        vt_layernorm(h, out, T, d, L->n3g, L->n3b, 1e-5f);
        asr_ffn(out, h, t, T, d, a->ff, L);
    }
    vt_layernorm(h, out, T, d, a->eng, a->enb, 1e-5f); memcpy(out, h, N * 4);
    vt_free(y); vt_free(h); vt_free(q); vt_free(t);
}
/* chaves e valores do audio, uma vez por janela */
static void asr_cross(Asr *a, const float *enc) {
    const size_t N = (size_t)a->actx * a->d;
    for (int l = 0; l < a->ndec; l++) { asr_lin(a->ck + l * N, (size_t)a->d, enc, a->actx, &a->dec[l].cross.k, NULL); asr_lin(a->cv + l * N, (size_t)a->d, enc, a->actx, &a->dec[l].cross.v, a->dec[l].cross.vb); }
}

typedef struct { float *O; const float *Q, *K, *V; int n, d, hd, m0, causal; } AsrAttJob;      /* causal: a linha i ve m0 + i chaves */
static void asr_att_job(void *cx, int h0, int h1) {
    const AsrAttJob *j = cx; const int hd = j->hd; const float sc = 1.0f / sqrtf((float)hd);
    float *s = vt_alloc((size_t)(j->m0 + j->n) * 4);
    for (int h = h0; h < h1; h++) for (int i = 0; i < j->n; i++) {
        const int m = j->causal ? j->m0 + i : j->m0; const size_t off = (size_t)h * hd;
        const float *q = j->Q + (size_t)i * j->d + off; float *o = j->O + (size_t)i * j->d + off;
        for (int k = 0; k < m; k++) s[k] = asr_dot(q, j->K + (size_t)k * j->d + off, hd) * sc;
        vt_softmax(s, m);
        memset(o, 0, (size_t)hd * 4);
        for (int k = 0; k < m; k++) asr_axpy(o, j->V + (size_t)k * j->d + off, s[k], hd);
    }
    vt_free(s);
}
/* tokens tk[0..n) nas posicoes pos..; logits do ultimo em lg[vocab] e, se lg0, os do primeiro. Exige pos + n <= tctx */
static void asr_decode(Asr *a, const int *tk, int n, int pos, float *lg, float *lg0) {
    const int d = a->d; const size_t N = (size_t)n * d;
    float *x = vt_alloc(N * 4), *h = vt_alloc(N * 4), *q = vt_alloc(N * 4), *t = vt_alloc((size_t)n * a->ff * 4);
    for (int i = 0; i < n; i++) { vt_row(&a->emb, tk[i], x + (size_t)i * d); asr_add(x + (size_t)i * d, a->dpos + (size_t)(pos + i) * d, (size_t)d); }
    for (int l = 0; l < a->ndec; l++) {
        const AsrLayer *L = &a->dec[l]; float *K = a->sk + (size_t)l * a->tctx * d, *V = a->sv + (size_t)l * a->tctx * d;
        vt_layernorm(h, x, n, d, L->n1g, L->n1b, 1e-5f);
        asr_lin(q, (size_t)d, h, n, &L->self.q, L->self.qb); asr_lin(K + (size_t)pos * d, (size_t)d, h, n, &L->self.k, NULL); asr_lin(V + (size_t)pos * d, (size_t)d, h, n, &L->self.v, L->self.vb);
        AsrAttJob s = { h, q, K, V, n, d, d / a->heads, pos + 1, 1 }; pool_for(asr_att_job, &s, a->heads, 1);
        asr_lin(q, (size_t)d, h, n, &L->self.o, L->self.ob); asr_add(x, q, N);
        vt_layernorm(h, x, n, d, L->n2g, L->n2b, 1e-5f);
        asr_lin(q, (size_t)d, h, n, &L->cross.q, L->cross.qb);
        AsrAttJob c = { h, q, a->ck + (size_t)l * a->actx * d, a->cv + (size_t)l * a->actx * d, n, d, d / a->heads, a->actx, 0 }; pool_for(asr_att_job, &c, a->heads, 1);
        asr_lin(q, (size_t)d, h, n, &L->cross.o, L->cross.ob); asr_add(x, q, N);
        vt_layernorm(h, x, n, d, L->n3g, L->n3b, 1e-5f);
        asr_ffn(x, h, t, n, d, a->ff, L);
    }
    vt_layernorm(h, x, n, d, a->dng, a->dnb, 1e-5f);
    asr_lin(lg, (size_t)a->vocab, h + (size_t)(n - 1) * d, 1, &a->emb, NULL);
    if (lg0) asr_lin(lg0, (size_t)a->vocab, h, 1, &a->emb, NULL);
    vt_free(x); vt_free(h); vt_free(q); vt_free(t);
}

/* ---- abrir ---- */
typedef struct { Asr *a; char *err; size_t cap; int bad; } AsrLd;
/* peso de linhas x colunas (colunas = tudo o que e contiguo por linha); vetor: linhas = 0 */
static const void *asr_t(AsrLd *l, int rows, int cols, VtMat *W, const char *fmt, ...) {
    char nm[160]; va_list ap; va_start(ap, fmt); vsnprintf(nm, sizeof nm, fmt, ap); va_end(ap);
    if (l->bad) return NULL;
    const SdgFile *g = &l->a->g; const SdgInfo *t = sdg_find(g, nm);
    const uint64_t want = (uint64_t)(rows ? rows : 1) * (uint64_t)cols;
    const char *why = !t ? "is missing" : sdg_elems(t) != want || (rows && t->dim[t->nd - 1] != (uint64_t)rows) ? "has the wrong shape" : t->type > 1 || (!W && t->type) ? "has an unsupported type" : NULL;
    if (!why && g->data0 + t->off + want * (t->type ? 2u : 4u) > (uint64_t)g->size) why = "is cut short";
    if (why) { snprintf(l->err, l->cap, "speech model: tensor %s %s", nm, why); l->bad = 1; return NULL; }
    if (W) *W = (VtMat){ sdg_data(g, t), t->type ? VT_F16 : VT_F32, rows, cols };
    return sdg_data(g, t);
}
static void asr_ld_att(AsrLd *l, AsrAtt *A, const char *side, int i, const char *nm, int d) {
    asr_t(l, d, d, &A->q, "%s.layers.%d.%s.q_proj.weight", side, i, nm); asr_t(l, d, d, &A->k, "%s.layers.%d.%s.k_proj.weight", side, i, nm);
    asr_t(l, d, d, &A->v, "%s.layers.%d.%s.v_proj.weight", side, i, nm); asr_t(l, d, d, &A->o, "%s.layers.%d.%s.out_proj.weight", side, i, nm);
    A->qb = asr_t(l, 0, d, NULL, "%s.layers.%d.%s.q_proj.bias", side, i, nm); A->vb = asr_t(l, 0, d, NULL, "%s.layers.%d.%s.v_proj.bias", side, i, nm);
    A->ob = asr_t(l, 0, d, NULL, "%s.layers.%d.%s.out_proj.bias", side, i, nm);
}
static void asr_ld_layer(AsrLd *l, AsrLayer *L, const char *side, int i, int cross, int d, int ff) {
    asr_ld_att(l, &L->self, side, i, "self_attn", d);
    L->n1g = asr_t(l, 0, d, NULL, "%s.layers.%d.self_attn_layer_norm.weight", side, i); L->n1b = asr_t(l, 0, d, NULL, "%s.layers.%d.self_attn_layer_norm.bias", side, i);
    if (cross) {
        asr_ld_att(l, &L->cross, side, i, "encoder_attn", d);
        L->n2g = asr_t(l, 0, d, NULL, "%s.layers.%d.encoder_attn_layer_norm.weight", side, i); L->n2b = asr_t(l, 0, d, NULL, "%s.layers.%d.encoder_attn_layer_norm.bias", side, i);
    }
    L->n3g = asr_t(l, 0, d, NULL, "%s.layers.%d.final_layer_norm.weight", side, i); L->n3b = asr_t(l, 0, d, NULL, "%s.layers.%d.final_layer_norm.bias", side, i);
    asr_t(l, ff, d, &L->f1, "%s.layers.%d.fc1.weight", side, i); L->b1 = asr_t(l, 0, ff, NULL, "%s.layers.%d.fc1.bias", side, i);
    asr_t(l, d, ff, &L->f2, "%s.layers.%d.fc2.weight", side, i); L->b2 = asr_t(l, 0, d, NULL, "%s.layers.%d.fc2.bias", side, i);
}
/* vetor do GGUF: posicao do primeiro elemento e quantos; et = tipo exigido */
static const uint8_t *asr_arr(const SdgFile *g, const char *key, uint32_t et, int *n) {
    uint32_t t; const uint8_t *p = sdg_kv_find(g, key, &t); *n = 0;
    if (!p || t != 9 || sdg_u32(&p) != et) return NULL;
    *n = (int)sdg_u64(&p);
    return p;
}
/* texto de um token (cada byte escrito como um caractere visivel) de volta a bytes */
static int asr_tok_bytes(const uint8_t *s, size_t n, char *out) {
    static int16_t map[400]; static int ready;
    if (!ready) {
        for (int i = 0; i < 400; i++) map[i] = -1;
        int k = 256;
        for (int b = 0; b < 256; b++) if ((b >= 33 && b <= 126) || (b >= 161 && b <= 172) || b >= 174) map[b] = (int16_t)b; else map[k++] = (int16_t)b;
        ready = 1;
    }
    int o = 0;
    for (size_t i = 0; i < n; ) {
        uint32_t c = s[i++];
        if (c >= 0xC0 && c < 0xE0 && i < n) c = (c & 31) << 6 | (s[i++] & 63u);
        if (c < 400 && map[c] >= 0) out[o++] = (char)map[c];
    }
    out[o] = 0;
    return o;
}
static int asr_ld_tokens(Asr *a) {
    const SdgFile *g = &a->g; int n; const uint8_t *p;
#define KT(f, key) do { a->f = (int)sdg_kv_u32(g, "whisper.token." key, 0xffffffffu); if (a->f < 0 || a->f >= a->vocab) return 0; } while (0)
    KT(sot, "sot"); KT(eot, "eot"); KT(transcribe, "transcribe"); KT(translate, "translate"); KT(prev, "prev"); KT(nots, "no_timestamps");
#undef KT
    a->tsb = a->nots + 1;
    if (a->tsb >= a->vocab || a->nots < 1) return 0;
    if (!(p = asr_arr(g, "whisper.languages", 8, &n)) || n < 1) return 0;
    a->nlang = n; a->lang = xalloc((size_t)n, sizeof *a->lang); a->lang_id = xalloc((size_t)n, sizeof(int));
    for (int i = 0; i < n; i++) sdg_str(&p, a->lang[i], sizeof a->lang[i]);
    if (!(p = asr_arr(g, "whisper.language_ids", 5, &n)) || n != a->nlang) return 0;
    for (int i = 0; i < n; i++) { a->lang_id[i] = (int)sdg_u32(&p); if (a->lang_id[i] < 0 || a->lang_id[i] >= a->vocab) return 0; }
    if ((p = asr_arr(g, "whisper.suppress", 5, &a->nsup))) { a->sup = xalloc((size_t)a->nsup, 4); memcpy(a->sup, p, (size_t)a->nsup * 4); }
    if ((p = asr_arr(g, "whisper.begin_suppress", 5, &a->nbsup))) { a->bsup = xalloc((size_t)a->nbsup, 4); memcpy(a->bsup, p, (size_t)a->nbsup * 4); }
    if (!(p = asr_arr(g, "tokenizer.whisper.tokens", 8, &n)) || n < 1) return 0;
    a->ntok = n; a->tok = xalloc((size_t)n, sizeof(char *)); a->toklen = xalloc((size_t)n, sizeof(int));
    for (int i = 0; i < n; i++) { const uint64_t len = sdg_u64(&p); a->tok[i] = xalloc((size_t)len + 1, 1); a->toklen[i] = asr_tok_bytes(p, (size_t)len, a->tok[i]); p += len; }
    return 1;
}
static void asr_close(Asr *a) {
    if (!a) return;
    asr_mel_free(&a->mel);
    for (int i = 0; i < a->ntok; i++) free(a->tok[i]);
    free(a->tok); free(a->toklen); free(a->lang); free(a->lang_id); free(a->sup); free(a->bsup);
    free(a->ck); free(a->cv); free(a->sk); free(a->sv); free(a->enc); free(a->dec); free(a->g.t);
#ifndef _WIN32
    if (a->g.base) munmap((void *)a->g.base, (size_t)a->g.size);
#endif
    free(a);
}
static int asr_model_path(char *out, size_t cap) {
    const char *e = getenv("KATANA_ASR_MODEL");
    if (e && *e) { snprintf(out, cap, "%s", e); return 1; }
    char dir[1100], best[300] = ""; snprintf(dir, sizeof dir, "%s/asr", models_dir());
    DIR *d = opendir(dir);
    if (!d) return 0;
    for (struct dirent *t; (t = readdir(d)) != NULL; ) {
        const size_t l = strlen(t->d_name);
        if (l > 5 && l < sizeof best && !strcmp(t->d_name + l - 5, ".gguf") && (!best[0] || strcmp(t->d_name, best) < 0)) snprintf(best, sizeof best, "%s", t->d_name);
    }
    closedir(d);
    if (!best[0]) return 0;
    snprintf(out, cap, "%s/%s", dir, best);
    return 1;
}
static Asr *asr_open(const char *path, char *err, size_t cap) {
    char def[1500];
    if (!path) { if (!asr_model_path(def, sizeof def)) { snprintf(err, cap, "no speech model: put the converted file in %s/asr or set KATANA_ASR_MODEL (docs/asr.md)", models_dir()); return NULL; } path = def; }
    Asr *a = xalloc(1, sizeof *a);
    if (!sdg_open(&a->g, path)) { snprintf(err, cap, "cannot open the speech model %s", path); asr_close(a); return NULL; }
    const SdgFile *g = &a->g; uint32_t ty; const uint8_t *p = sdg_kv_find(g, "general.architecture", &ty); char arch[32] = "";
    if (p && ty == 8) sdg_str(&p, arch, sizeof arch);
    if (strcmp(arch, "whisper")) { snprintf(err, cap, "%s is not a speech model (architecture '%s')", path, arch); asr_close(a); return NULL; }
#define KD(f, key, lo, hi) do { const uint32_t v = sdg_kv_u32(g, "whisper." key, 0); if (v < (lo) || v > (hi)) { snprintf(err, cap, "speech model: bad value of " key); asr_close(a); return NULL; } a->f = (int)v; } while (0)
    KD(nm, "mel_bins", 1, 512); KD(d, "width", 8, 8192); KD(heads, "heads", 1, 256); KD(ff, "ff", 8, 65536); KD(nenc, "encoder_layers", 1, 256);
    KD(ndec, "decoder_layers", 1, 256); KD(actx, "audio_context", 1, 1500); KD(tctx, "text_context", 16, 4096); KD(vocab, "vocab", 16, 1 << 20);
#undef KD
    if (a->d % a->heads) { snprintf(err, cap, "speech model: width is not a multiple of heads"); asr_close(a); return NULL; }
    AsrLd l = { a, err, cap, 0 }; const int d = a->d;
    asr_t(&l, d, a->nm * 3, &a->c1, "encoder.conv1.weight"); a->c1b = asr_t(&l, 0, d, NULL, "encoder.conv1.bias");
    asr_t(&l, d, d * 3, &a->c2, "encoder.conv2.weight"); a->c2b = asr_t(&l, 0, d, NULL, "encoder.conv2.bias");
    a->epos = asr_t(&l, 0, a->actx * d, NULL, "encoder.embed_positions.weight"); a->dpos = asr_t(&l, 0, a->tctx * d, NULL, "decoder.embed_positions.weight");
    a->eng = asr_t(&l, 0, d, NULL, "encoder.layer_norm.weight"); a->enb = asr_t(&l, 0, d, NULL, "encoder.layer_norm.bias");
    a->dng = asr_t(&l, 0, d, NULL, "decoder.layer_norm.weight"); a->dnb = asr_t(&l, 0, d, NULL, "decoder.layer_norm.bias");
    asr_t(&l, a->vocab, d, &a->emb, "decoder.embed_tokens.weight");
    a->enc = xalloc((size_t)a->nenc, sizeof(AsrLayer)); a->dec = xalloc((size_t)a->ndec, sizeof(AsrLayer));
    for (int i = 0; i < a->nenc && !l.bad; i++) asr_ld_layer(&l, &a->enc[i], "encoder", i, 0, d, a->ff);
    for (int i = 0; i < a->ndec && !l.bad; i++) asr_ld_layer(&l, &a->dec[i], "decoder", i, 1, d, a->ff);
    if (l.bad) { asr_close(a); return NULL; }
    if (!asr_ld_tokens(a)) { snprintf(err, cap, "speech model: damaged token table"); asr_close(a); return NULL; }
    asr_mel_init(&a->mel, a->nm);
    const size_t C = (size_t)a->ndec * a->actx * d, S = (size_t)a->ndec * a->tctx * d;
    a->ck = xalloc(C, 4); a->cv = xalloc(C, 4); a->sk = xalloc(S, 4); a->sv = xalloc(S, 4);
    return a;
}
