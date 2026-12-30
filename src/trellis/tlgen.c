/* ============================ trellis: as etapas do gerador com os pesos de verdade ===============================
 * A primeira etapa (docs/trellis.md): foto -> fichas da imagem -> latente da estrutura (grade 16^3 de 8 canais, 12 passos do
 * amostrador) -> ocupacao 64^3 -> coordenadas dos voxels ocupados (32^3 no modo padrao). Depois: latente de forma -> voxels finos ->
 * malha; latente de material -> cor por voxel -> cor por vertice.
 *
 * Onde os pesos ficam (pasta de modelos): dinov3/dino_f16.gguf; trellis2/gguf/<nome>.gguf, convertido na primeira vez a partir de
 * trellis2/ckpts/<nome>.safetensors. O decodificador da estrutura (ss_dec_conv3d_16l8_fp16, de outro repositorio) pode nao estar na
 * maquina: sem ele a etapa para no latente e avisa.
 *
 * katana trellis image <foto> <saida.png>                    so a entrada: o recorte que o codificador vai ver
 * katana trellis structure <foto> <prefixo> [--seed N] [--steps N]
 *     grava <prefixo>.crop.png, <prefixo>.ss_latent.bin (float32 [4096][8]) e, com o decodificador, <prefixo>.coords.bin
 *     (int32: lado, n, depois n vezes x y z)
 * katana trellis generate <foto> <prefixo> [--mode 512|1024] [--seed N] [--steps N] [--structure sphere|<coords.bin>] [--no-material] [--resume] [--no-obj]
 *     todas as etapas ate a malha pesada com cor por vertice: <prefixo>.obj e <prefixo>.glb (a entrada do acabamento).
 *     --resume aproveita o que uma rodada interrompida com os MESMOS argumentos ja gravou: .coords.bin, .shape.bin, .material.bin
 * katana trellis gpucheck [fichas] [fichas da condicao] [card]      a rede da estrutura com entrada aleatoria: placa contra CPU (card: so a placa)
 * katana trellis gpucheck image <foto> [512|1024]            o codificador de imagem com uma foto: placa contra CPU
 *
 * Estado: ver docs/trellis.md. O ruido e o do gerador do katana (nao o da referencia): a mesma semente nao da o mesmo objeto la e aqui. */

static void tlg_path(char *o, size_t cap, const char *rel) { snprintf(o, cap, "%s/%s", models_dir(), rel); }
static int tlg_exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
/* caminho do GGUF de um checkpoint do trellis2, convertendo se ainda nao existe. 1 = ok; 0 = a origem nao esta na maquina (quiet) ou falhou */
static int tlg_weights(char *gguf, size_t cap, const char *name, int quiet) {
    char rel[300], src[4400];
    snprintf(rel, sizeof rel, "trellis2/gguf/%s.gguf", name); tlg_path(gguf, cap, rel);
    if (tlg_exists(gguf)) return 1;
    snprintf(rel, sizeof rel, "trellis2/ckpts/%s.safetensors", name); tlg_path(src, sizeof src, rel);
    if (!tlg_exists(src)) { if (!quiet) fprintf(stderr, "trellis: faltam os pesos %s (nem o GGUF nem o safetensors)%s\n", src, strstr(name, "_1024_") ? "; use --mode 512" : ": katana pull trellis2"); return 0; }
    mkdir_parents(gguf);
    return tlc_convert(src, gguf) == 0;
}
static int tlg_write(const char *prefix, const char *suf, const void *p, size_t bytes) {
    char path[2100], tmp[2110]; snprintf(path, sizeof path, "%s%s", prefix, suf); snprintf(tmp, sizeof tmp, "%s.part", path);      /* troca de nome so no fim: arquivo pela metade nunca passa por etapa pronta */
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(p, 1, bytes, f) == bytes;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) { fprintf(stderr, "trellis: nao consegui gravar %s\n", path); remove(tmp); return 0; }
    printf("  gravado %s\n", path);
    return 1;
}
static void tlg_stats(const char *what, const float *x, size_t n) {
    double s = 0, s2 = 0, mn = 1e30, mx = -1e30; size_t bad = 0;
    for (size_t i = 0; i < n; i++) { const double v = x[i]; if (!(v == v) || v > 1e30 || v < -1e30) { bad++; continue; } s += v; s2 += v * v; if (v < mn) mn = v; if (v > mx) mx = v; }
    const double m = s / (double)(n - bad ? n - bad : 1);
    printf("  %s: media %.4f, desvio %.4f, min %.3f, max %.3f%s\n", what, m, sqrt(s2 / (double)(n - bad ? n - bad : 1) - m * m), mn, mx, bad ? "  (TEM VALORES NAO FINITOS)" : "");
}

/* recorte [S][S][3] -> fichas da imagem na resolucao res: [*ntok][1024] (memoria nova; NULL se falhou) */
static float *tlg_cond(const TlDino *D, const uint8_t *crop, int S, int res, int *ntok) {
    float *img = tli_tensor(crop, S, res);
    const int n = tld_tokens(D, res, res);
    float *tok = xalloc((size_t)n * D->dim, 4);
    const double t0 = sdt_now();
    const int ok = tld_forward(D, img, res, res, tok);
    free(img);
    if (!ok) { free(tok); return NULL; }
    printf("  fichas da imagem em %d: %d x %d, %.1f s\n", res, n, D->dim, sdt_now() - t0);
    *ntok = n;
    return tok;
}
static int tlg_crop_png(const char *path, const uint8_t *crop, int S) {
    uint8_t *px = xalloc((size_t)S * S, 4);
    for (size_t i = 0; i < (size_t)S * S; i++) { memcpy(px + 4 * i, crop + 3 * i, 3); px[4 * i + 3] = 255; }
    const int ok = rgba_png_write(path, px, S, S);
    free(px);
    return ok;
}

/* o amostrador avisando o passo: embrulha a rede */
typedef struct { TlfCall c; int calls; double t0; } TlgCall;
static int tlg_call(void *cx, const float *x, float t1000, const float *cond, float *v) {
    TlgCall *g = cx;
    const double t0 = sdt_now();
    const int ok = tlf_call(&g->c, x, t1000, cond, v);
    g->calls++;
    fprintf(stderr, "  rede %d: t %.3f, %.1f s (total %.0f s)\n", g->calls, t1000 / 1000.0, sdt_now() - t0, sdt_now() - g->t0);
    return ok;
}

static int tlg_image(const char *photo, const char *out) {
    int S = 0; uint8_t *crop = tli_prepare(photo, &S);
    if (!crop) return 1;
    const int ok = tlg_crop_png(out, crop, S);
    if (ok) printf("katana trellis image: recorte de %d x %d em %s\n", S, S, out);
    free(crop);
    return ok ? 0 : 1;
}

static int tlg_structure(int argc, char **argv) {
    const char *photo = argv[0], *prefix = argv[1];
    uint64_t seed = 42; int steps = 12;
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--seed")) seed = strtoull(argv[i + 1], NULL, 10);
        else if (!strcmp(argv[i], "--steps")) steps = atoi(argv[i + 1]);
        else { fprintf(stderr, "trellis: opcao %s desconhecida\n", argv[i]); return 1; }
    }
    if (steps < 1) steps = 1;
    char p[4400], pd[4400];
    const double tall = sdt_now();
    /* 1. a foto */
    int S = 0; uint8_t *crop = tli_prepare(photo, &S);
    if (!crop) return 1;
    printf("katana trellis structure: %s, objeto recortado em %d x %d, semente %llu, %d passos\n", photo, S, S, (unsigned long long)seed, steps);
    snprintf(p, sizeof p, "%s.crop.png", prefix);
    if (tlg_crop_png(p, crop, S)) printf("  gravado %s\n", p);
    /* 2. as fichas da imagem em 512 */
    tlg_path(pd, sizeof pd, "dinov3/dino_f16.gguf");
    TlDino D; if (!tld_open(&D, pd)) { fprintf(stderr, "trellis: falta o codificador de imagem em %s: katana pull dinov3\n", pd); return 1; }
    int m = 0; float *cond = tlg_cond(&D, crop, S, 512, &m);
    free(crop);
    if (!cond) return 1;
    tlg_stats("fichas da imagem", cond, (size_t)m * D.dim);
    tld_close(&D);
    /* 3. o latente da estrutura */
    if (!tlg_weights(p, sizeof p, "ss_flow_img_dit_1_3B_64_bf16", 0)) return 1;
    TlFlow M; if (!tlf_open(&M, p)) return 1;
    if (M.cond != D.dim || M.res < 1) { fprintf(stderr, "trellis: %s nao casa com o codificador (condicao %d, resolucao %d)\n", p, M.cond, M.res); return 1; }
    const int R = M.res, n = R * R * R;
    float *x = xalloc((size_t)n * M.inc, 4), *neg = xalloc((size_t)m * M.cond, 4);
    { SdpRng r = { seed, 0, 0 }; for (size_t i = 0; i < (size_t)n * M.inc; i++) x[i] = sdp_rng_gauss(&r); }
    int *co = xalloc((size_t)n * 3, sizeof(int));
    for (int i = 0; i < n; i++) { co[3 * i] = i / (R * R); co[3 * i + 1] = i / R % R; co[3 * i + 2] = i % R; }
    const TlSampler sp = { steps, 7.5f, 0.7f, 0.6f, 1.0f, 5.0f, 1e-5f };
    TlgCall call = { { &M, co, n, m, NULL }, 0, sdt_now() };
    printf("  estrutura: %d fichas de %d canais, %d blocos, condicao %d fichas\n", n, M.inc, M.nblk, m);
    if (!tl_sample(tlg_call, &call, x, (size_t)n * M.inc, cond, neg, &sp)) { fprintf(stderr, "trellis: o amostrador da estrutura falhou\n"); return 1; }
    printf("  estrutura: %d chamadas da rede em %.0f s\n", call.calls, sdt_now() - call.t0);
    tl_card_report();
    tlf_close(&M);
    free(cond); free(neg); free(co);
    tlg_stats("latente da estrutura", x, (size_t)n * M.inc);
    if (!tlg_write(prefix, ".ss_latent.bin", x, (size_t)n * M.inc * 4)) return 1;
    /* 4. a ocupacao */
    if (!tlg_weights(p, sizeof p, "ss_dec_conv3d_16l8_fp16", 1)) {
        printf("  o decodificador da estrutura (ss_dec_conv3d_16l8_fp16) nao esta na maquina: a etapa para no latente (%.0f s)\n", sdt_now() - tall);
        free(x); return 0;
    }
    SdgFile g; if (!sdg_open(&g, p)) return 1;
    int Ro = 0, Co = 0;
    const double td = sdt_now();
    float *lg = tlv_ssdec(&g, x, R, &Ro, &Co);
    free(x); tsc_report();
    if (!lg || Co != 1) { fprintf(stderr, "trellis: o decodificador da estrutura falhou\n"); free(lg); return 1; }
    /* ocupado = logito > 0; o modo padrao junta 2x2x2 (maximo) para a grade de 32 */
    const int Rc = 32, q = Ro / Rc;
    if (q < 1 || Ro % Rc) { fprintf(stderr, "trellis: ocupacao de lado %d nao reduz para %d\n", Ro, Rc); free(lg); return 1; }
    uint8_t *occ = xalloc((size_t)Rc * Rc * Rc, 1); int full = 0, cnt = 0;
    for (int d = 0; d < Ro; d++) for (int h = 0; h < Ro; h++) for (int w = 0; w < Ro; w++)
        if (lg[((size_t)d * Ro + h) * Ro + w] > 0) { full++; occ[((size_t)(d / q) * Rc + h / q) * Rc + w / q] = 1; }
    free(lg);
    for (size_t i = 0; i < (size_t)Rc * Rc * Rc; i++) cnt += occ[i];
    int32_t *out = xalloc((size_t)cnt * 3 + 2, sizeof(int32_t)); out[0] = Rc; out[1] = cnt; int k = 2;
    for (int d = 0; d < Rc; d++) for (int h = 0; h < Rc; h++) for (int w = 0; w < Rc; w++) if (occ[((size_t)d * Rc + h) * Rc + w]) { out[k++] = d; out[k++] = h; out[k++] = w; }
    free(occ);
    printf("  ocupacao: %d de %d voxels em %d^3, %d em %d^3, %.1f s\n", full, Ro * Ro * Ro, Ro, cnt, Rc, sdt_now() - td);
    const int ok = tlg_write(prefix, ".coords.bin", out, (size_t)k * 4);
    free(out);
    printf("  etapa da estrutura em %.0f s\n", sdt_now() - tall);
    return ok ? 0 : 1;
}

/* ---------- as etapas seguintes: latente de forma, decodificador, malha, material ---------- */
/* media e desvio por canal de um latente, lidos de trellis2/pipeline.json (chave shape_slat_normalization ou tex_slat_normalization) */
static int tlg_norm(const char *key, float *mean, float *sd, int C) {
    char p[4400]; tlg_path(p, sizeof p, "trellis2/pipeline.json");
    JV j; if (!tlg_exists(p) || !cv_json_file(p, &j)) { fprintf(stderr, "trellis: nao li %s\n", p); return 0; }
    const JV *a = jget(&j, "args"), *nz = a ? jget(a, key) : NULL, *m = nz ? jget(nz, "mean") : NULL, *s = nz ? jget(nz, "std") : NULL;
    if (!m || !s || m->t != J_ARR || s->t != J_ARR || (int)m->n != C || (int)s->n != C) { fprintf(stderr, "trellis: %s sem %s de %d canais\n", p, key, C); return 0; }
    for (int i = 0; i < C; i++) { mean[i] = (float)(m->v[i].isint ? (double)m->v[i].i : m->v[i].num); sd[i] = (float)(s->v[i].isint ? (double)s->v[i].i : s->v[i].num); }
    return 1;
}
/* amostra um latente esparso nos voxels co [n][3] com a rede `name`; concat (ou NULL) e colado na entrada a cada chamada.
 * Devolve [n][saida] na escala da rede (sem desfazer a normalizacao); NULL se falhou */
static float *tlg_slat(const char *name, const char *what, const int *co, int n, const float *cond, int m, int cdim, const float *concat, const TlSampler *sp, uint64_t seed) {
    char p[4400];
    if (!tlg_weights(p, sizeof p, name, 0)) return NULL;
    TlFlow M; if (!tlf_open(&M, p)) return NULL;
    if (M.cond != cdim) { fprintf(stderr, "trellis: %s nao casa com o codificador de imagem\n", p); return NULL; }
    float *x = xalloc((size_t)n * M.outc, 4), *neg = xalloc((size_t)m * M.cond, 4);
    { SdpRng r = { seed, 0, 0 }; for (size_t i = 0; i < (size_t)n * M.outc; i++) x[i] = sdp_rng_gauss(&r); }
    TlgCall call = { { &M, co, n, m, concat }, 0, sdt_now() };
    printf("  %s: %d voxels de %d canais (entrada da rede %d), condicao %d fichas\n", what, n, M.outc, M.inc, m);
    const int ok = tl_sample(tlg_call, &call, x, (size_t)n * M.outc, cond, neg, sp);
    printf("  %s: %d chamadas da rede em %.0f s\n", what, call.calls, sdt_now() - call.t0);
    tl_card_report();
    tlf_close(&M); free(neg);
    if (!ok) { fprintf(stderr, "trellis: o amostrador falhou (%s)\n", what); free(x); return NULL; }
    tlg_stats(what, x, (size_t)n * M.outc);
    return x;
}
static int tlg_cmp3(const void *a, const void *b) { const int *x = a, *y = b; for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1; return 0; }
/* latente pronto em arquivo, para retomar: int32 {grade, voxels}, voxels*3 coordenadas, voxels*32 valores ja na escala do decodificador */
static int tlg_keep(const char *prefix, const char *suf, int res, const int *co, int n, const float *z) {
    const size_t a = 8 + (size_t)n * 12, b = (size_t)n * 128; uint8_t *p = xalloc(a + b, 1); const int32_t h[2] = { res, n };
    memcpy(p, h, 8); memcpy(p + 8, co, (size_t)n * 12); memcpy(p + a, z, b);
    const int ok = tlg_write(prefix, suf, p, a + b); free(p); return ok;
}
static float *tlg_kept(const char *prefix, const char *suf, int res, int **co, int *n) {      /* NULL = nao ha, ou nao serve; co recebe as coordenadas */
    char p[2100]; snprintf(p, sizeof p, "%s%s", prefix, suf); if (!tlg_exists(p)) return NULL;
    int64_t sz = 0; const uint8_t *b = map_file(p, &sz); int32_t h[2] = { 0, 0 }; if (b && sz >= 8) memcpy(h, b, 8);
    if (!b || h[0] != res || h[1] < 1 || sz != 8 + (int64_t)h[1] * 140) return NULL;
    *n = h[1]; free(*co); *co = xalloc((size_t)h[1] * 3, sizeof(int)); memcpy(*co, b + 8, (size_t)h[1] * 12);
    float *z = xalloc((size_t)h[1] * 32, 4); memcpy(z, b + 8 + (size_t)h[1] * 12, (size_t)h[1] * 128);
    printf("  aproveitado %s (%d voxels)\n", p, h[1]); return z;
}
/* casca de esfera numa grade de 32: estrutura inventada, so para exercitar as etapas seguintes sem o decodificador da estrutura */
static int *tlg_sphere(int *n) {
    int *co = xalloc((size_t)32 * 32 * 32 * 3, sizeof(int)), k = 0;
    for (int x = 0; x < 32; x++) for (int y = 0; y < 32; y++) for (int z = 0; z < 32; z++) {
        const double d = sqrt((x - 15.5) * (x - 15.5) + (y - 15.5) * (y - 15.5) + (z - 15.5) * (z - 15.5));
        if (d > 9.5 && d < 11.5) { co[3 * k] = x; co[3 * k + 1] = y; co[3 * k + 2] = z; k++; }
    }
    *n = k;
    return co;
}
/* GLB minimo da malha pesada: posicoes, cor por vertice (cor base e alfa) e, como atributos proprios, _METALLIC e _ROUGHNESS.
 * E a entrada do acabamento (studio finish), nao o arquivo final. col [nv][6] ou NULL */
static int tlg_glb_write(const char *path, const TlsMesh *m, const float *col) {
    const size_t nv = (size_t)m->nv, ni = (size_t)m->nt * 3;
    const size_t bpos = nv * 12, bcol = col ? nv * 8 : 0, bmr = col ? nv * 8 : 0, bidx = ni * 4, nbin = bpos + bcol + bmr + bidx;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    /* o modelo tem z para cima; o glTF tem y para cima: (x, y, z) vira (x, z, -y), rotacao que mantem o sentido das faces */
    float *pv = xalloc(nv, 12);
    for (size_t i = 0; i < nv; i++) { pv[3 * i] = m->v[3 * i]; pv[3 * i + 1] = m->v[3 * i + 2]; pv[3 * i + 2] = -m->v[3 * i + 1]; }
    for (size_t i = 0; i < nv; i++) for (int a = 0; a < 3; a++) { const float v = pv[3 * i + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
    size_t clear = 0; for (size_t i = 0; col && i < nv; i++) clear += col[6 * i + 5] < 0.8f; const int glass = clear > nv / 20;      /* menos que isso e ruido: o material fica opaco */
    char js[3000]; int k = 0;
    k += snprintf(js + k, sizeof js - (size_t)k, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"katana trellis\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"object\"}],"
        "\"materials\":[{\"name\":\"voxel\",\"pbrMetallicRoughness\":{\"metallicFactor\":0.0,\"roughnessFactor\":0.6},\"doubleSided\":true%s}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0%s},\"indices\":%d,\"material\":0}]}],\"buffers\":[{\"byteLength\":%zu}],\"bufferViews\":[", glass ? ",\"alphaMode\":\"BLEND\"" : "", col ? ",\"COLOR_0\":1,\"_METALLIC\":2,\"_ROUGHNESS\":3" : "", col ? 4 : 1, nbin);
    k += snprintf(js + k, sizeof js - (size_t)k, "{\"buffer\":0,\"byteOffset\":0,\"byteLength\":%zu,\"target\":34962}", bpos);
    if (col) k += snprintf(js + k, sizeof js - (size_t)k, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"byteStride\":8,\"target\":34962}", bpos, bcol, bpos + bcol, bmr);
    k += snprintf(js + k, sizeof js - (size_t)k, ",{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu,\"target\":34963}],\"accessors\":[", bpos + bcol + bmr, bidx);
    k += snprintf(js + k, sizeof js - (size_t)k, "{\"bufferView\":0,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%.6f,%.6f,%.6f],\"max\":[%.6f,%.6f,%.6f]}", nv, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
    if (col) k += snprintf(js + k, sizeof js - (size_t)k, ",{\"bufferView\":1,\"componentType\":5123,\"normalized\":true,\"count\":%zu,\"type\":\"VEC4\"},{\"bufferView\":2,\"componentType\":5126,\"count\":%zu,\"type\":\"SCALAR\"},{\"bufferView\":2,\"byteOffset\":4,\"componentType\":5126,\"count\":%zu,\"type\":\"SCALAR\"}", nv, nv, nv);
    k += snprintf(js + k, sizeof js - (size_t)k, ",{\"bufferView\":%d,\"componentType\":5125,\"count\":%zu,\"type\":\"SCALAR\"}]}", col ? 3 : 1, ni);
    while (k % 4) js[k++] = ' ';
    char tmp[2110]; snprintf(tmp, sizeof tmp, "%s.part", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { fprintf(stderr, "trellis: nao consegui gravar %s\n", path); free(pv); return 0; }
    const uint32_t hd[5] = { 0x46546C67u, 2, (uint32_t)(12 + 8 + (size_t)k + 8 + nbin), (uint32_t)k, 0x4E4F534Au }, bh[2] = { (uint32_t)nbin, 0x004E4942u };
    fwrite(hd, 4, 5, f); fwrite(js, 1, (size_t)k, f); fwrite(bh, 4, 2, f);
    fwrite(pv, 12, nv, f); free(pv);
    if (col) {
        uint16_t *c8 = xalloc(nv, 8); float *mr = xalloc(nv, 8);
        for (size_t i = 0; i < nv; i++) {
            const float *c = col + 6 * i;
            /* a cor do modelo e sRGB (a de uma textura de cor); COLOR_0 do glTF e linear */
            for (int a = 0; a < 3; a++) { float v = c[a] < 0 ? 0 : c[a] > 1 ? 1 : c[a]; v = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); c8[4 * i + a] = (uint16_t)(v * 65535.0f + 0.5f); }
            { const float v = c[5] < 0 ? 0 : c[5] > 1 ? 1 : c[5]; c8[4 * i + 3] = (uint16_t)(v * 65535.0f + 0.5f); }
            mr[2 * i] = c[3] < 0 ? 0 : c[3] > 1 ? 1 : c[3]; mr[2 * i + 1] = c[4] < 0 ? 0 : c[4] > 1 ? 1 : c[4];
        }
        fwrite(c8, 8, nv, f); fwrite(mr, 8, nv, f); free(c8); free(mr);
    }
    fwrite(m->t, 4, ni, f);
    int ok = !ferror(f); if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) { ok = 0; remove(tmp); fprintf(stderr, "trellis: nao consegui gravar %s\n", path); }
    if (ok) printf("  gravado %s (%d vertices, %d triangulos%s)\n", path, m->nv, m->nt, col ? ", cor por vertice" : "");
    return ok;
}

/* katana trellis generate <foto> <prefixo> [--mode 512|1024] [--seed N] [--steps N] [--structure sphere|<arquivo .coords.bin>] [--no-material]
 * A foto ate a malha pesada com cor por vertice: <prefixo>.obj e <prefixo>.glb. O acabamento (reducao, UV, texturas) e outro comando. */
static int tlg_generate(int argc, char **argv) {
    const char *photo = argv[0], *prefix = argv[1], *structure = NULL;
    uint64_t seed = 42; int steps = 12, mode = 1024, material = 1, resume = 0, obj = 1; char kept[2100];
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--no-material")) { material = 0; continue; }
        if (!strcmp(argv[i], "--resume")) { resume = 1; continue; }
        if (!strcmp(argv[i], "--no-obj")) { obj = 0; continue; }
        if (i + 1 >= argc) { fprintf(stderr, "trellis: falta o valor de %s\n", argv[i]); return 1; }
        if (!strcmp(argv[i], "--seed")) seed = strtoull(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--steps")) steps = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--mode")) mode = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--structure")) structure = argv[++i];
        else { fprintf(stderr, "trellis: opcao %s desconhecida\n", argv[i]); return 1; }
    }
    if (mode != 512 && mode != 1024) { fprintf(stderr, "trellis: --mode 512 ou 1024 (1024 = cascata, o padrao)\n"); return 1; }
    if (steps < 1) steps = 1;
    if (resume && !structure) { snprintf(kept, sizeof kept, "%s.coords.bin", prefix); if (tlg_exists(kept)) { structure = kept; printf("  aproveitado %s\n", kept); } }
    char p[4400], pd[4400];
    const double tall = sdt_now();
    float mean_s[32], sd_s[32], mean_t[32], sd_t[32];
    if (!tlg_norm("shape_slat_normalization", mean_s, sd_s, 32) || !tlg_norm("tex_slat_normalization", mean_t, sd_t, 32)) return 1;
    /* 1. a foto e as fichas da imagem */
    int S = 0; uint8_t *crop = tli_prepare(photo, &S);
    if (!crop) return 1;
    printf("katana trellis generate: %s, objeto %d x %d, modo %d, semente %llu, %d passos\n", photo, S, S, mode, (unsigned long long)seed, steps);
    snprintf(p, sizeof p, "%s.crop.png", prefix); if (tlg_crop_png(p, crop, S)) printf("  gravado %s\n", p);
    tlg_path(pd, sizeof pd, "dinov3/dino_f16.gguf");
    TlDino D; if (!tld_open(&D, pd)) { fprintf(stderr, "trellis: falta o codificador de imagem em %s: katana pull dinov3\n", pd); return 1; }
    int m5 = 0, m10 = 0; float *c5 = tlg_cond(&D, crop, S, 512, &m5), *c10 = mode == 1024 ? tlg_cond(&D, crop, S, 1024, &m10) : NULL;
    free(crop); tl_card_report(); tld_close(&D);
    if (!c5 || (mode == 1024 && !c10)) return 1;
    /* 2. a estrutura: voxels ocupados numa grade de 32 */
    int n = 0, *co = NULL;
    if (structure && !strcmp(structure, "sphere")) { co = tlg_sphere(&n); printf("  estrutura INVENTADA (casca de esfera, %d voxels): o resultado nao e o objeto da foto\n", n); }
    else {
        char cf[2100];
        if (structure) snprintf(cf, sizeof cf, "%s", structure);
        else {
            char *av[8]; char sb[32], tb[32]; snprintf(sb, sizeof sb, "%llu", (unsigned long long)seed); snprintf(tb, sizeof tb, "%d", steps);
            av[0] = (char *)photo; av[1] = (char *)prefix; av[2] = "--seed"; av[3] = sb; av[4] = "--steps"; av[5] = tb;
            if (tlg_structure(6, av) != 0) return 1;
            snprintf(cf, sizeof cf, "%s.coords.bin", prefix);
        }
        int64_t sz = 0; const uint8_t *b = map_file(cf, &sz);
        if (!b || sz < 8) { fprintf(stderr, "trellis: sem as coordenadas da estrutura (%s): falta o decodificador da estrutura\n", cf); return 1; }
        int32_t h2[2]; memcpy(h2, b, 8);
        if (h2[0] != 32 || h2[1] < 1 || sz != 8 + (int64_t)h2[1] * 12) { fprintf(stderr, "trellis: %s nao e uma estrutura de grade 32\n", cf); return 1; }
        n = h2[1]; co = xalloc((size_t)n * 3, sizeof(int)); memcpy(co, b + 8, (size_t)n * 12);
    }
    /* 3. o latente de forma (grade 32, condicao em 512) */
    const TlSampler sps = { steps, 7.5f, 0.5f, 0.6f, 1.0f, 3.0f, 1e-5f }, spt = { steps, 1.0f, 0.0f, 0.6f, 0.9f, 3.0f, 1e-5f };
    float *slat = resume ? tlg_kept(prefix, ".shape.bin", mode == 1024 ? 64 : 32, &co, &n) : NULL; const int have = slat != NULL;
    if (!slat) slat = tlg_slat("slat_flow_img2shape_dit_1_3B_512_bf16", "latente de forma (512)", co, n, c5, m5, D.dim, NULL, &sps, seed + 1);
    if (!slat) return 1;
    if (!have) for (int i = 0; i < n; i++) for (int c = 0; c < 32; c++) slat[(size_t)i * 32 + c] = slat[(size_t)i * 32 + c] * sd_s[c] + mean_s[c];
    if (!tlg_weights(p, sizeof p, "shape_dec_next_dc_f16c32_fp16", 0)) return 1;
    FxDit SD; if (!fxd_open(&SD, p)) return 1;
    int res0 = have && mode == 1024 ? 64 : 32;
    if (mode == 1024 && !have) {
        /* cascata: o decodificador amplia 4 vezes so as coordenadas (grade 512); viram a grade 64 do latente de 1024 */
        TlsOut up; const double t0 = sdt_now();
        if (!tls_decode(&SD, slat, co, n, 32, 4, NULL, &up)) return 1;
        for (int i = 0; i < up.n * 3; i++) up.co[i] /= 8;
        qsort(up.co, (size_t)up.n, 3 * sizeof(int), tlg_cmp3);
        int k = 0; for (int i = 0; i < up.n; i++) if (!k || tlg_cmp3(up.co + 3 * i, up.co + 3 * (k - 1))) { memmove(up.co + 3 * k, up.co + 3 * i, 3 * sizeof(int)); k++; }
        printf("  cascata: %d voxels na grade 512 -> %d fichas na grade 64, %.0f s\n", up.n, k, sdt_now() - t0);
        free(co); co = xalloc((size_t)k * 3, sizeof(int)); memcpy(co, up.co, (size_t)k * 3 * sizeof(int)); n = k; res0 = 64;
        tls_out_free(&up); free(slat); fxd_wdrop();
        slat = tlg_slat("slat_flow_img2shape_dit_1_3B_1024_bf16", "latente de forma (1024)", co, n, c10, m10, D.dim, NULL, &sps, seed + 2);
        if (!slat) return 1;
        for (int i = 0; i < n; i++) for (int c = 0; c < 32; c++) slat[(size_t)i * 32 + c] = slat[(size_t)i * 32 + c] * sd_s[c] + mean_s[c];
    }
    if (!have) tlg_keep(prefix, ".shape.bin", res0, co, n, slat);
    /* 4. a forma: voxels finos e a malha */
    TlsOut sh; double t0 = sdt_now();
    if (!tls_decode(&SD, slat, co, n, res0, -1, NULL, &sh) || sh.C != 7) { fprintf(stderr, "trellis: o decodificador de forma falhou\n"); return 1; }
    fxd_wdrop();
    printf("  forma: %d voxels na grade %d, %.0f s\n", sh.n, sh.res, sdt_now() - t0);
    tsc_report();
    tlg_stats("saida da forma", sh.f, (size_t)sh.n * 7);
    TlsMesh mesh; tls_mesh(sh.co, sh.f, sh.n, sh.res, &mesh);
    printf("  malha: %d vertices, %d triangulos\n", mesh.nv, mesh.nt);
    if (mesh.nt < 1) { fprintf(stderr, "trellis: a malha saiu vazia\n"); return 1; }
    snprintf(p, sizeof p, "%s.obj", prefix); if (obj && tls_obj_write(p, &mesh)) printf("  gravado %s\n", p);
    /* 5. o material: latente (ruido + o de forma colado, normalizado) e o decodificador guiado pelos filhos da forma */
    float *vcol = NULL;
    if (material) {
        int *co2 = NULL, n2 = 0; float *cc = xalloc((size_t)n * 32, 4), *ts = resume && have ? tlg_kept(prefix, ".material.bin", res0, &co2, &n2) : NULL;
        if (ts && (n2 != n || memcmp(co2, co, (size_t)n * 12))) { free(ts); ts = NULL; }
        const int had = ts != NULL; free(co2);
        for (int i = 0; i < n; i++) for (int c = 0; c < 32; c++) cc[(size_t)i * 32 + c] = (slat[(size_t)i * 32 + c] - mean_s[c]) / sd_s[c];
        if (!ts) ts = tlg_slat(mode == 1024 ? "slat_flow_imgshape2tex_dit_1_3B_1024_bf16" : "slat_flow_imgshape2tex_dit_1_3B_512_bf16", "latente de material", co, n, mode == 1024 ? c10 : c5, mode == 1024 ? m10 : m5, D.dim, cc, &spt, seed + 3);
        free(cc);
        if (!ts) return 1;
        if (!had) { for (int i = 0; i < n; i++) for (int c = 0; c < 32; c++) ts[(size_t)i * 32 + c] = ts[(size_t)i * 32 + c] * sd_t[c] + mean_t[c]; tlg_keep(prefix, ".material.bin", res0, co, n, ts); }
        if (!tlg_weights(p, sizeof p, "tex_dec_next_dc_f16c32_fp16", 0)) return 1;
        FxDit TD; if (!fxd_open(&TD, p)) return 1;
        TlsOut tx; t0 = sdt_now();
        if (!tls_decode(&TD, ts, co, n, res0, -1, &sh, &tx) || tx.C != 6 || tx.n != sh.n) { fprintf(stderr, "trellis: o decodificador de material falhou\n"); return 1; }
        fxd_wdrop(); free(ts);
        for (size_t i = 0; i < (size_t)tx.n * 6; i++) tx.f[i] = tx.f[i] * 0.5f + 0.5f;
        printf("  material: %d voxels, %.0f s\n", tx.n, sdt_now() - t0);
        tsc_report();
        tlg_stats("material (cor, metalico, rugosidade, alfa)", tx.f, (size_t)tx.n * 6);
        /* cada vertice da malha e o vertice dual de um voxel (mesh.vox): leva o material desse voxel; os dois decodificadores
         * dao os voxels na mesma ordem, porque o de material segue os filhos do de forma */
        if (memcmp(tx.co, sh.co, (size_t)sh.n * 3 * sizeof(int))) { fprintf(stderr, "trellis: os voxels do material nao sao os da forma\n"); return 1; }
        vcol = xalloc((size_t)mesh.nv * 6, 4);
        for (int v = 0; v < mesh.nv; v++) memcpy(vcol + 6 * (size_t)v, tx.f + 6 * (size_t)mesh.vox[v], 24);
        tls_out_free(&tx);
    }
    snprintf(p, sizeof p, "%s.glb", prefix);
    const int ok = tlg_glb_write(p, &mesh, vcol);
    free(vcol); free(slat); free(co); free(c5); free(c10); tls_out_free(&sh); tls_mesh_free(&mesh);
    printf("  tudo em %.0f s\n", sdt_now() - tall);
    return ok ? 0 : 1;
}

/* infinito ou NaN pelos bits: com -ffast-math o compilador pode supor que eles nao existem, e a comparacao comum deixaria passar */
static int tli_nonfinite(float f) { uint32_t u; memcpy(&u, &f, 4); return (u & 0x7f800000u) == 0x7f800000u; }
/* maior diferenca entre a [n] (placa) e b [n] (CPU) sobre o maior valor, e o desvio quadratico relativo; 1 = passa */
static int tlg_gpudiff(const float *a, const float *b, size_t n, double tg, double tc) {
    double mx = 0, rm = 0, d2 = 0, b2 = 0; size_t bad = 0;
    for (size_t i = 0; i < n; i++) {
        if (tli_nonfinite(a[i]) || tli_nonfinite(b[i])) { bad++; continue; }
        const double d = fabs((double)a[i] - b[i]), v = fabs((double)b[i]); if (d > mx) mx = d; if (v > rm) rm = v; d2 += d * d; b2 += v * v;
    }
    const int ok = !bad && rm > 0 && mx / rm < 2e-3;
    printf("  placa %.2f s, CPU %.1f s; maior diferenca / maior |valor| = %.2e, diferenca relativa (norma) %.2e, nao finitos %zu  %s\n", tg, tc, rm > 0 ? mx / rm : mx, b2 > 0 ? sqrt(d2 / b2) : 0, bad, ok ? "OK" : "FALHOU");
    return ok;
}
static int tlg_gpucheck_image(const char *photo, int res) {
    char p[4400]; int S = 0;
    if (res < 64 || res % 16) { fprintf(stderr, "trellis: resolucao %d (multiplo de 16)\n", res); return 1; }
    uint8_t *crop = tli_prepare(photo, &S); if (!crop) return 1;
    tlg_path(p, sizeof p, "dinov3/dino_f16.gguf");
    TlDino D; if (!tld_open(&D, p)) return 1;
    float *img = tli_tensor(crop, S, res); const size_t n = (size_t)tld_tokens(&D, res, res), nv = n * (size_t)D.dim;
    float *a = xalloc(nv, 4), *b = xalloc(nv, 4); double tg[2];
    printf("katana trellis gpucheck image: %s em %d, %zu fichas\n", photo, res, n);
    for (int i = 0; i < 2; i++) { const double t0 = sdt_now(); if (!tld_forward(&D, img, res, res, a)) return 1; tg[i] = sdt_now() - t0; }
    if (tl_card_calls() < 2) { printf("  a placa nao entrou (sem CUDA nem Vulkan, ou desligada): nada a comparar\n"); return 1; }
    printf("  camada: %s\n", tl_card_name());
    tl_card_report(); tl_card_off(1);
    const double t0 = sdt_now(); if (!tld_forward(&D, img, res, res, b)) return 1;
    const double tc = sdt_now() - t0; tl_card_off(0);
    printf("  placa: primeira ida (com o envio dos pesos) %.2f s, segunda %.2f s\n", tg[0], tg[1]);
    const int ok = tlg_gpudiff(a, b, nv, tg[1], tc);
    tld_close(&D); free(crop); free(img); free(a); free(b);
    return ok ? 0 : 1;
}
/* a rede da estrutura com entrada aleatoria (fichas esparsas numa grade de 32), na placa e na CPU: maior diferenca sobre o maior valor */
static int tlg_gpucheck(int n, int m, int cardonly) {
    char p[4400];
    if (!tlg_weights(p, sizeof p, "ss_flow_img_dit_1_3B_64_bf16", 0)) return 1;
    TlFlow M; if (!tlf_open(&M, p)) return 1;
    if (n < 64) n = 64;
    if (m < 64) m = 64;
    float *x = xalloc((size_t)n * M.inc, 4), *cond = xalloc((size_t)m * M.cond, 4), *a = xalloc((size_t)n * M.outc, 4), *b = xalloc((size_t)n * M.outc, 4);
    int *co = xalloc((size_t)n * 3, sizeof(int));
    SdpRng r = { 7, 0, 0 };
    for (size_t i = 0; i < (size_t)n * M.inc; i++) x[i] = sdp_rng_gauss(&r);
    for (size_t i = 0; i < (size_t)m * M.cond; i++) cond[i] = sdp_rng_gauss(&r);
    for (int i = 0; i < n * 3; i++) co[i] = (int)(sdp_rng_u01(&r) * 32.0) % 32;
    printf("katana trellis gpucheck: %d fichas, condicao %d fichas, %d blocos\n", n, m, M.nblk);
    double t0 = sdt_now();
    if (!tlf_forward(&M, x, co, n, 500.0f, cond, m, a, NULL)) return 1;
    printf("  placa: primeira ida, com o envio dos pesos, %.2f s\n", sdt_now() - t0);
    t0 = sdt_now();
    if (!tlf_forward(&M, x, co, n, 500.0f, cond, m, a, NULL)) return 1;
    const double tg = sdt_now() - t0; const int on_gpu = tl_card_calls() > 1;
    if (on_gpu) printf("  camada: %s\n", tl_card_name());
    tl_card_report();
    if (!on_gpu) { printf("  a placa nao entrou (sem CUDA nem Vulkan, ou desligada): nada a comparar\n"); return 1; }
    if (cardonly) { printf("  so a placa: segunda ida em %.2f s\n", tg); tlg_stats("saida", a, (size_t)n * M.outc); tlf_close(&M); return 0; }
    tl_card_off(1);
    t0 = sdt_now();
    if (!tlf_forward(&M, x, co, n, 500.0f, cond, m, b, NULL)) return 1;
    const double tc = sdt_now() - t0;
    tl_card_off(0);
    tlg_stats("saida na CPU", b, (size_t)n * M.outc);
    const int ok = tlg_gpudiff(a, b, (size_t)n * M.outc, tg, tc);
    tlf_close(&M);
    return ok ? 0 : 1;
}

/* os dois decodificadores esparsos com os latentes guardados por `generate --resume` (<prefixo>.shape.bin e .material.bin), na placa e na
 * CPU: tempo de cada um e maior diferenca sobre o maior valor. Os filhos (quais voxels existem) tem de sair iguais nos dois */
static double tlg_dec_diff(const char *what, const TlsOut *a, const TlsOut *b) {
    if (a->n != b->n || a->C != b->C || memcmp(a->co, b->co, (size_t)a->n * 12)) {
        printf("  %s: os voxels diferem (placa %d, CPU %d): um logito de filho trocou de sinal\n", what, a->n, b->n); return -1;
    }
    double mx = 0, rm = 0, se = 0, sr = 0; const size_t N = (size_t)a->n * a->C;
    for (size_t i = 0; i < N; i++) { const double d = fabs((double)a->f[i] - b->f[i]), r = fabs((double)b->f[i]); if (!(d <= mx)) mx = d; if (r > rm) rm = r; se += d * d; sr += r * r; }
    printf("  %s: %d voxels x %d; maior diferenca %.3e, maior |valor| %.3f, razao %.2e; erro rms / valor rms %.2e\n", what, a->n, a->C, mx, rm, rm > 0 ? mx / rm : mx, sr > 0 ? sqrt(se / sr) : 0.0);
    return rm > 0 ? mx / rm : mx;
}
static int tlg_deccheck(const char *prefix) {
    char p[4400]; int *co = NULL, n = 0, *co2 = NULL, n2 = 0, res0 = 32;
    float *z = tlg_kept(prefix, ".shape.bin", 32, &co, &n);
    if (!z) { res0 = 64; z = tlg_kept(prefix, ".shape.bin", 64, &co, &n); }
    if (!z) { fprintf(stderr, "trellis: sem %s.shape.bin (generate --resume guarda)\n", prefix); return 1; }
    float *zt = tlg_kept(prefix, ".material.bin", res0, &co2, &n2);
    if (zt && n2 != n) { free(zt); zt = NULL; }
    free(co2);
    printf("katana trellis deccheck: %d voxels na grade %d%s\n", n, res0, zt ? "" : " (sem latente de material: so a forma)");
    {   /* o decodificador da estrutura, se o latente dela (<prefixo>.ss_latent.bin, 16^3 x 8) esta guardado */
        char sp[2100]; snprintf(sp, sizeof sp, "%s.ss_latent.bin", prefix);
        int64_t sz = 0; const uint8_t *b = tlg_exists(sp) ? map_file(sp, &sz) : NULL; SdgFile sg;
        if (b && sz == 16 * 16 * 16 * 8 * 4 && tlg_weights(p, sizeof p, "ss_dec_conv3d_16l8_fp16", 1) && sdg_open(&sg, p)) {
            float *zs = xalloc(16 * 16 * 16 * 8, 4), *lg[2] = { NULL, NULL }; memcpy(zs, b, (size_t)sz);
            double te[2]; int Ro = 0, Co = 0;
            for (int k = 0; k < 2; k++) { g_tsc.off = k; const double t0 = sdt_now(); lg[k] = tlv_ssdec(&sg, zs, 16, &Ro, &Co); te[k] = sdt_now() - t0; if (!k) tsc_report(); }
            g_tsc.off = 0;
            if (lg[0] && lg[1]) {
                const size_t N = (size_t)Ro * Ro * Ro * Co; double mx = 0, rm = 0; size_t flip = 0, occ = 0;
                for (size_t i = 0; i < N; i++) { const double d = fabs((double)lg[0][i] - lg[1][i]); if (!(d <= mx)) mx = d; if (fabs((double)lg[1][i]) > rm) rm = fabs((double)lg[1][i]); flip += (lg[0][i] > 0) != (lg[1][i] > 0); occ += lg[1][i] > 0; }
                printf("  estrutura (%d^3): placa %.1f s, CPU %.1f s (%.1fx); maior diferenca %.3e, maior |logito| %.2f, razao %.2e; %zu de %zu voxels ocupados trocam\n", Ro, te[0], te[1], te[0] > 0 ? te[1] / te[0] : 0.0, mx, rm, rm > 0 ? mx / rm : mx, flip, occ);
            }
            free(zs); free(lg[0]); free(lg[1]);
        }
    }
    TlsOut sh[2], tx[2]; double ts[2] = { 0, 0 }, tt[2] = { 0, 0 }; int on = 0;
    memset(sh, 0, sizeof sh); memset(tx, 0, sizeof tx);
    for (int k = 0; k < 2; k++) {       /* 0 = placa, 1 = CPU */
        g_tsc.off = k;
        if (!tlg_weights(p, sizeof p, "shape_dec_next_dc_f16c32_fp16", 0)) return 1;
        FxDit SD; if (!fxd_open(&SD, p)) return 1;
        double t0 = sdt_now();
        if (!tls_decode(&SD, z, co, n, res0, -1, NULL, &sh[k]) || sh[k].C != 7) { fprintf(stderr, "trellis: o decodificador de forma falhou\n"); return 1; }
        ts[k] = sdt_now() - t0; fxd_wdrop();
        if (!k) { on = g_tsc.n_gpu > 0; tsc_report(); }
        if (zt) {
            if (!tlg_weights(p, sizeof p, "tex_dec_next_dc_f16c32_fp16", 0)) return 1;
            FxDit TD; if (!fxd_open(&TD, p)) return 1;
            t0 = sdt_now();
            if (!tls_decode(&TD, zt, co, n, res0, -1, &sh[k], &tx[k]) || tx[k].C != 6) { fprintf(stderr, "trellis: o decodificador de material falhou\n"); return 1; }
            tt[k] = sdt_now() - t0; fxd_wdrop();
            if (!k) tsc_report();
        }
        printf("  %s: forma %.1f s (%d voxels na grade %d), material %.1f s\n", k ? "CPU" : "placa", ts[k], sh[k].n, sh[k].res, tt[k]);
        if (!k && !on) { printf("  a placa nao entrou (sem CUDA, desligada, ou nada coube): nada a comparar\n"); g_tsc.off = 0; return 1; }
    }
    g_tsc.off = 0;
    double ds = tlg_dec_diff("forma", &sh[0], &sh[1]), dt = 0;
    const int same = ds >= 0;
    if (!same) {
        /* um filho a mais ou a menos muda a lista de voxels e nada mais casa: a placa refaz a forma com os filhos da CPU, para comparar os valores */
        TlsOut g2; memset(&g2, 0, sizeof g2);
        if (tlg_weights(p, sizeof p, "shape_dec_next_dc_f16c32_fp16", 0)) { FxDit SD; if (fxd_open(&SD, p) && tls_decode(&SD, z, co, n, res0, -1, &sh[1], &g2)) { ds = tlg_dec_diff("forma, com os filhos da CPU", &g2, &sh[1]); } fxd_wdrop(); }
        tls_out_free(&g2);
    }
    if (zt) {
        /* o material segue os filhos da forma: para comparar so o decodificador de material, a placa refaz com os filhos da CPU se diferirem */
        if (!same) { tls_out_free(&tx[0]); if (tlg_weights(p, sizeof p, "tex_dec_next_dc_f16c32_fp16", 0)) { FxDit TD; if (fxd_open(&TD, p)) tls_decode(&TD, zt, co, n, res0, -1, &sh[1], &tx[0]); fxd_wdrop(); } }
        dt = tx[0].f ? tlg_dec_diff("material", &tx[0], &tx[1]) : -1;
    }
    if (same) {
        TlsMesh ma, mb; tls_mesh(sh[0].co, sh[0].f, sh[0].n, sh[0].res, &ma); tls_mesh(sh[1].co, sh[1].f, sh[1].n, sh[1].res, &mb);
        double mv = 0; if (ma.nv == mb.nv) for (size_t i = 0; i < (size_t)ma.nv * 3; i++) { const double d = fabs((double)ma.v[i] - mb.v[i]); if (d > mv) mv = d; }
        printf("  malha: placa %d vertices e %d triangulos, CPU %d e %d%s", ma.nv, ma.nt, mb.nv, mb.nt, ma.nv == mb.nv ? "" : "\n");
        if (ma.nv == mb.nv) printf("; maior desvio de vertice %.2e (o voxel fino mede %.2e)\n", mv, 1.0 / sh[0].res);
        tls_mesh_free(&ma); tls_mesh_free(&mb);
    }
    printf("  forma: placa %.1f s, CPU %.1f s (%.1fx); material: placa %.1f s, CPU %.1f s (%.1fx)\n", ts[0], ts[1], ts[0] > 0 ? ts[1] / ts[0] : 0.0, tt[0], tt[1], tt[0] > 0 ? tt[1] / tt[0] : 0.0);
    for (int k = 0; k < 2; k++) { tls_out_free(&sh[k]); tls_out_free(&tx[k]); }
    free(z); free(zt); free(co);
    return ds >= 0 && ds < 2e-2 && dt >= 0 && dt < 2e-2 ? 0 : 1;
}
