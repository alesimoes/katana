/* ============================ gravar um GGUF a partir de safetensors ===============================
 * Junta tensores de checkpoints (app/convert.c) num conjunto e grava o GGUF com os metadados dados. Usado pelos conversores dos
 * modulos render e asr; g_sd_merge deixa quem converte mexer nos pesos antes de gravar (a fusao de LoRA do render). */
typedef struct { char name[160]; const uint8_t *p; int dt; int nd; uint64_t shape[8]; uint32_t otype; uint64_t nbytes, off; } SdT;
typedef struct { SdT *t; int n, cap; } SdSet;
static void (*g_sd_merge)(const SdT *t, float *fl, size_t n);

static SdT *sd_add(SdSet *S, const char *prefix, const char *name, const CvSrcSet *src, const CvSt *st, int force32) {
    if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 512; S->t = realloc(S->t, (size_t)S->cap * sizeof(SdT)); if (!S->t) die("gguf: sem memoria"); }
    SdT *t = &S->t[S->n++];
    memset(t, 0, sizeof *t);
    snprintf(t->name, sizeof t->name, "%s%s", prefix, name);
    const CvShard *sh = &src->sh[st->shard];
    t->p = sh->base + sh->data0 + st->b;
    t->dt = st->dt; t->nd = st->nd;
    uint64_t cnt = 1;
    for (int d = 0; d < st->nd; d++) { t->shape[d] = st->shape[d]; cnt *= st->shape[d]; }
    t->otype = (st->nd >= 2 && !force32) ? 1u : 0u;          /* 1 = F16, 0 = F32 */
    t->nbytes = cnt * (t->otype ? 2u : 4u);
    return t;
}

static int sd_t_cmp(const void *a, const void *b) { return strcmp(((const SdT *)a)->name, ((const SdT *)b)->name); }

static int sd_ints(const JV *o, const char *key, int32_t *out, int max) {
    const JV *a = jget(o, key);
    if (!a || a->t != J_ARR) return 0;
    int n = 0;
    for (size_t i = 0; i < a->n && n < max; i++) out[n++] = (int32_t)a->v[i].i;
    return n;
}

/* ---------- gravacao ---------- */
static int sd_write(const char *out_path, SdSet *S, GBuf *kv, uint64_t nkv) {
    const uint64_t align = 32;
    uint64_t off = 0, params = 0;
    for (int i = 0; i < S->n; i++) {
        SdT *t = &S->t[i];
        off = (off + align - 1) / align * align;
        t->off = off; off += t->nbytes;
        params += t->nbytes / (t->otype ? 2u : 4u);
    }
    GBuf tib = {0};
    for (int i = 0; i < S->n; i++) {
        const SdT *t = &S->t[i];
        gbuf_gstr(&tib, t->name, strlen(t->name)); gbuf_u32(&tib, (uint32_t)t->nd);
        for (int d = t->nd - 1; d >= 0; d--) gbuf_u64(&tib, t->shape[d]);        /* ordem inversa: ne0 = coluna contigua */
        gbuf_u32(&tib, t->otype); gbuf_u64(&tib, t->off);
    }
    FILE *ex = fopen(out_path, "rb");
    if (ex) { fclose(ex); fprintf(stderr, "gguf: %s ja existe; escolha outro nome.\n", out_path); return 1; }
    char tmpp[2100]; snprintf(tmpp, sizeof tmpp, "%s.part", out_path);
    FILE *f = fopen(tmpp, "wb");
    if (!f) { fprintf(stderr, "gguf: nao consegui gravar %s\n", tmpp); return 1; }
    uint8_t hdr[24]; const uint32_t magic = 0x46554747u, v3 = 3; const uint64_t nt = (uint64_t)S->n;
    memcpy(hdr, &magic, 4); memcpy(hdr + 4, &v3, 4); memcpy(hdr + 8, &nt, 8); memcpy(hdr + 16, &nkv, 8);
    fwrite(hdr, 1, 24, f); fwrite(kv->p, 1, kv->n, f); fwrite(tib.p, 1, tib.n, f);
    const uint64_t hpos = 24 + kv->n + tib.n, dstart = (hpos + align - 1) / align * align;
    for (uint64_t p = hpos; p < dstart; p++) fputc(0, f);
    uint64_t cur = 0;
    for (int i = 0; i < S->n; i++) {
        const SdT *t = &S->t[i];
        while (cur < t->off) { fputc(0, f); cur++; }
        const size_t n = (size_t)(t->nbytes / (t->otype ? 2u : 4u));
        float *fl = xalloc(n, sizeof(float));
        cv_load(t->dt, t->p, fl, n);
        if (g_sd_merge) g_sd_merge(t, fl, n);
        if (t->otype == 1) {
            uint16_t *h = xalloc(n, 2);
            for (size_t k = 0; k < n; k++) h[k] = f32_to_f16(fl[k]);
            if (fwrite(h, 2, n, f) != n) { fprintf(stderr, "gguf: erro de escrita (disco cheio?)\n"); fclose(f); remove(tmpp); return 1; }
            free(h);
        } else if (t->otype == 30) {                         /* BF16: os 16 bits altos do F32 (exato quando a origem ja e BF16) */
            uint16_t *h = xalloc(n, 2);
            for (size_t k = 0; k < n; k++) { uint32_t u; memcpy(&u, &fl[k], 4); const uint32_t r = u + 0x7FFFu + ((u >> 16) & 1u); h[k] = (uint16_t)(((u & 0x7F800000u) == 0x7F800000u ? u : r) >> 16); }
            if (fwrite(h, 2, n, f) != n) { fprintf(stderr, "gguf: erro de escrita (disco cheio?)\n"); fclose(f); remove(tmpp); return 1; }
            free(h);
        } else if (fwrite(fl, 4, n, f) != n) { fprintf(stderr, "gguf: erro de escrita (disco cheio?)\n"); fclose(f); remove(tmpp); return 1; }
        free(fl);
        cur = t->off + t->nbytes;
    }
    free(tib.p);
    if (fclose(f) != 0) { fprintf(stderr, "gguf: erro ao fechar %s\n", tmpp); remove(tmpp); return 1; }
    if (rename(tmpp, out_path) != 0) { fprintf(stderr, "gguf: nao consegui renomear %s\n", tmpp); return 1; }
    printf("  %s: %d tensores, %.1f M parametros, %.2f GB\n", out_path, S->n, (double)params / 1e6, (double)(dstart + off) / 1073741824.0);
    return 0;
}
