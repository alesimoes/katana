/* ============================ render: Krea 2 Turbo, o motor completo (CPU) ===============================
 * texto (fxtext.c, camadas do Qwen3-VL) + transformador (krdit.c) + VAE (krvae.c) + amostrador. Usado por `katana render generate --engine krea`.
 *
 *   krg_generate(prompt, w, h, passos, semente, saida)            gera e grava o PNG; 0 = falhou
 *   katana render krea-text selftest <texto.gguf> <pasta>         prompt.txt -> ids e estados, contra ref_ids.bin e ref_text.bin
 *   katana render krea-gen selftest <pasta>                       o laco inteiro contra a referencia (tools/krea/tiny_pipe_ref.py)
 *
 * Texto: o prompt entra num modelo de conversa com instrucao de sistema fixa; as fichas da instrucao sao descartadas depois do codificador
 * e ficam as do prompt e as 5 do fim do modelo. Para cada ficha saem os estados das 12 camadas, [ficha][camada][2560], que o transformador
 * funde. Nao ha preenchimento: as fichas de preenchimento seriam mascaradas no transformador e todo texto fica na posicao 0 do RoPE dele.
 *
 * Amostrador: fluxo (Euler), sigmas lineares de 1 a 1/n deslocados por exp(mu) e 0 no fim; x += (sigma_proximo - sigma) * v. O Turbo e
 * destilado: 8 passos, sem guia nem prompt negativo e mu fixo em 1,15 em qualquer tamanho (o README do modelo: --steps 8 --cfg 0.0 --mu 1.15).
 * Fichas: blocos 2x2 do latente de 16 canais, canal = c*4 + linha*2 + coluna (a ordem do FLUX).
 *
 * NAO CONFERIDO com o modelo de verdade: o texto exato da instrucao de sistema, o descarte das fichas dela e a posicao das fichas do fim
 * (aqui logo depois do prompt) vem da familia Qwen-Image, a mesma do VAE; nada na pasta do modelo os confirma (docs/render.md). */

#define KRG_MU 1.15
#define KRG_STEPS 8
#define KRG_MAXTXT 512                 /* fichas do prompt */
static const char KRG_PRE[] = "<|im_start|>system\nDescribe the image by detailing the color, shape, size, texture, quantity, text, spatial relationships of the objects and background:<|im_end|>\n<|im_start|>user\n";
static const char KRG_POST[] = "<|im_end|>\n<|im_start|>assistant\n";

typedef struct { char text[1300], vae[1300], dit[1300]; } KrgFiles;

/* prompt -> ids do modelo de conversa inteiro (memoria nova); *n = total, *drop = quantos sao da instrucao de sistema */
static int32_t *krg_ids(const FxText *t, const char *prompt, int *n, int *drop) {
    char *s = xalloc(sizeof KRG_PRE + strlen(prompt) + sizeof KRG_POST, 1);
    strcpy(s, KRG_PRE); strcat(s, prompt); strcat(s, KRG_POST);
    Ids a = {0}, p = {0};
    encode(&t->tk, KRG_PRE, &p); encode(&t->tk, s, &a);
    free(s);
    int32_t *o = xalloc((size_t)a.n, 4); for (int i = 0; i < a.n; i++) o[i] = a.ids[i];
    *n = a.n; *drop = p.n;
    free(a.ids); free(p.ids);
    return o;
}
/* prompt -> [Nt][camadas][D] (memoria nova) ou NULL */
static float *krg_text(const FxText *t, const char *prompt, int *Nt) {
    while (*prompt && isspace((unsigned char)*prompt)) prompt++;           /* uma quebra de linha no comeco se juntaria com a do modelo de conversa */
    int n, drop; int32_t *ids = krg_ids(t, prompt, &n, &drop), *mask = xalloc((size_t)n, 4);
    if (n <= drop || n - drop > KRG_MAXTXT) { fprintf(stderr, "render: o prompt tem %d fichas, o limite do krea e %d: encurte\n", n - drop, KRG_MAXTXT); return NULL; }
    for (int i = 0; i < n; i++) mask[i] = 1;
    float *e = fxt_encode_ids(t, ids, mask, n);
    free(ids); free(mask);
    if (!e) return NULL;
    const size_t row = (size_t)t->nout * t->D;
    memmove(e, e + (size_t)drop * row, (size_t)(n - drop) * row * 4);
    *Nt = n - drop;
    return e;
}

static void krg_sigmas(double *sg, int n, double mu) {
    for (int i = 0; i < n; i++) { const double s = 1.0 - (double)i / n; sg[i] = exp(mu) / (exp(mu) + (1.0 / s - 1.0)); }
    sg[n] = 0.0;
}

/* fichas [th*tw][4z] normalizadas -> latente [2th*2tw][z] do decodificador */
static float *krg_unpack(const KrVae *v, const float *x, int th, int tw) {
    const int Z = v->z, W2 = 2 * tw; float *z = xalloc((size_t)4 * th * tw * Z, 4);
    for (int i = 0; i < th; i++) for (int j = 0; j < tw; j++) {
        const float *t = x + ((size_t)i * tw + j) * 4 * Z;
        for (int c = 0; c < Z; c++) for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++)
            z[((size_t)(2 * i + a) * W2 + 2 * j + b) * Z + c] = t[c * 4 + a * 2 + b] * v->std[c] + v->mean[c];
    }
    return z;
}

/* o laco inteiro. noise_in (opcional): ruido pronto [fichas][entrada] (teste); dumpdir (opcional): grava os estados. [H*W][3] em [-1,1] ou NULL */
static float *krg_run(const KrgFiles *f, const char *prompt, int W, int H, int steps, uint64_t seed, const float *noise_in, const char *dumpdir) {
    if (W % 16 || H % 16 || W < 16 || H < 16) { fprintf(stderr, "render: o tamanho do krea deve ter lados multiplos de 16 (%dx%d)\n", W, H); return NULL; }
    if (steps < 1 || steps > 50) { fprintf(stderr, "render: --steps do krea entre 1 e 50\n"); return NULL; }
    static FxText T; static KrVae V; static KrDit D;
    if (!fxt_load(&T, f->text) || !krv_load(&V, f->vae) || !krd_open(&D, f->dit)) return NULL;
    if (T.D != D.tdim || T.nout != D.tlayers || D.inch != 4 * V.z) {
        fprintf(stderr, "render: as partes do krea nao combinam (texto %d x %d camadas, transformador %d x %d; entrada %d, latente %d canais)\n", T.D, T.nout, D.tdim, D.tlayers, D.inch, V.z); return NULL; }
    const int th = H / 16, tw = W / 16, Ni = th * tw; const size_t nx = (size_t)Ni * D.inch;
    /* 1. texto */
    int Nt = 0; const double t0 = sdt_now();
    float *txt = krg_text(&T, prompt, &Nt);
    if (!txt) return NULL;
    fprintf(stderr, "[krea] texto: %d fichas em %.0f s\n", Nt, sdt_now() - t0);
    fxg_dump(dumpdir, "c_text.bin", txt, (size_t)Nt * T.nout * T.D);
    /* 2. ruido e agendamento */
    float *x = xalloc(nx, 4), *vel = xalloc(nx, 4);
    if (noise_in) memcpy(x, noise_in, nx * 4);
    else { SdpRng r = { seed, 0, 0 }; for (size_t i = 0; i < nx; i++) x[i] = sdp_rng_gauss(&r); }
    double sg[51]; krg_sigmas(sg, steps, KRG_MU);
    fprintf(stderr, "[krea] %dx%d, %d fichas de imagem, %d passos, sigmas:", W, H, Ni, steps);
    for (int i = 0; i <= steps; i++) fprintf(stderr, " %.4f", sg[i]);
    fprintf(stderr, "\n");
    /* 3. laco */
    for (int s = 0; s < steps; s++) {
        const double t1 = sdt_now();
        if (!krd_forward(&D, x, Ni, th, tw, txt, Nt, (float)sg[s], vel, NULL)) return NULL;
        const float dt = (float)(sg[s + 1] - sg[s]);
        for (size_t i = 0; i < nx; i++) x[i] += dt * vel[i];
        char nm[64]; snprintf(nm, sizeof nm, "lat_step%d.bin", s + 1); fxg_dump(dumpdir, nm, x, nx);
        fprintf(stderr, "[krea] passo %d/%d em %.0f s\n", s + 1, steps, sdt_now() - t1);
    }
    /* 4. imagem */
    int Ho = 0, Wo = 0; float *z = krg_unpack(&V, x, th, tw), *rgb = krv_decode(&V, z, 2 * th, 2 * tw, &Ho, &Wo);
    free(txt); free(x); free(vel); free(z);
    if (rgb && (Ho != H || Wo != W)) { fprintf(stderr, "render: o decodificador devolveu %dx%d, esperado %dx%d\n", Wo, Ho, W, H); free(rgb); return NULL; }
    return rgb;
}

static void krg_files(KrgFiles *f) {
    const char *m = models_dir();
    snprintf(f->text, sizeof f->text, "%s/krea2/gguf/krea2-text.gguf", m); snprintf(f->vae, sizeof f->vae, "%s/krea2/gguf/krea2-vae.gguf", m);
    snprintf(f->dit, sizeof f->dit, "%s/krea2/gguf/Krea-2-Turbo-Q4_K_S-4.27bpw.gguf", m);
}

/* fichas do prompt como o krea as conta; sem o codificador convertido, estimativa por caracteres */
static int krg_count(const char *text, void *cx) {
    (void)cx; static FxText T; static int state;
    if (!state) { KrgFiles f; krg_files(&f); state = access(f.text, R_OK) == 0 && sdg_open(&T.g, f.text) && fxt_load_tokenizer(&T) ? 1 : 2; }
    if (state == 2) return (int)(strlen(text) * 0.30) + 16;
    int n, drop; free(krg_ids(&T, text, &n, &drop));
    return n - drop;
}
/* o briefing (+ pedido extra) e o prompt, como nos outros motores: intacto ou recusado */
static char *krg_brief_prompt(const char *text, const char *extra, FILE *rep) { return sdb_make("krea", text, extra, KRG_MAXTXT - 8, -1, krg_count, NULL, rep, stderr); }

/* os tres arquivos existem? diz o que falta e como fazer */
static int krg_ready(void) {
    KrgFiles f; krg_files(&f);
    const struct { const char *p, *how; } need[3] = { { f.text, "katana render krea-convert-text <pasta Krea-2-Turbo> " }, { f.vae, "katana render krea-vae convert <pasta Krea-2-Turbo>/vae " }, { f.dit, NULL } };
    int miss = 0;
    for (int i = 0; i < 3; i++) if (access(need[i].p, R_OK) != 0) { miss++; fprintf(stderr, "render: falta %s%s%s%s\n", need[i].p, need[i].how ? " (" : "", need[i].how ? need[i].how : "", need[i].how ? "<esse arquivo>)" : ""); }
    return !miss;
}

static int krg_generate(const char *prompt, int w, int h, int steps, uint64_t seed, const char *out) {
    KrgFiles f; krg_files(&f);
    if (!w || !h) { w = 512; h = 512; }
    float *rgb = krg_run(&f, prompt, w, h, steps, seed, NULL, NULL);
    if (!rgb) return 0;
    uint8_t *px = xalloc((size_t)w * h * 3, 1);
    for (size_t i = 0; i < (size_t)w * h * 3; i++) px[i] = (uint8_t)((rgb[i] * 0.5f + 0.5f) * 255.0f + 0.5f);      /* o decodificador ja limita a [-1, 1] */
    const int ok = sdp_png_write(out, px, w, h);
    free(px); free(rgb);
    if (ok) fprintf(stderr, "[krea] pronto: %s (%dx%d)\n", out, w, h); else fprintf(stderr, "render: nao consegui gravar %s\n", out);
    return ok;
}

/* ---------- testes ---------- */
static char *krg_prompt_file(const char *dir) { char p[1300]; snprintf(p, sizeof p, "%s/prompt.txt", dir); return sdb_read_text(p); }

static int krg_text_selftest(const char *gguf, const char *dir) {
    static FxText T; char *prompt = krg_prompt_file(dir); int bad = 0;
    if (!prompt || !fxt_load(&T, gguf)) return 1;
    int n, drop; int32_t *ids = krg_ids(&T, prompt, &n, &drop); float *fi = xalloc((size_t)n + 1, 4);
    fi[0] = (float)drop; for (int i = 0; i < n; i++) fi[i + 1] = (float)ids[i];
    size_t nr; float *r = fxg_read(dir, "ref_ids.bin", &nr);              /* quantas descartar, ids; em float */
    const int same = r && nr == (size_t)n + 1 && !memcmp(r, fi, nr * 4);
    printf("  %-44s %s  (%d fichas, %d da instrucao)\n", "ids do modelo de conversa", same ? "OK    " : "FALHOU", n, drop); bad += !same;
    int Nt; float *e = same ? krg_text(&T, prompt, &Nt) : NULL;
    if (e) bad += krd_cmp(dir, "estados do texto [Nt][camadas][D]", "ref_text.bin", e, (size_t)Nt * T.nout * T.D);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad ? 1 : 0;
}

static int krg_selftest(const char *dir) {
    KrgFiles f; char cd[1300]; size_t n;
    snprintf(f.text, sizeof f.text, "%s/text.gguf", dir); snprintf(f.vae, sizeof f.vae, "%s/vae.gguf", dir); snprintf(f.dit, sizeof f.dit, "%s/tiny.gguf", dir);
    snprintf(cd, sizeof cd, "%s/c_out", dir); mkdir(cd, 0777);
    float *meta = krd_ref(dir, "meta_gen.bin", 3), *noise = fxg_read(dir, "noise.bin", &n); char *prompt = krg_prompt_file(dir);
    if (!meta || !noise || !prompt) return 1;
    const int W = (int)meta[0], H = (int)meta[1], steps = (int)meta[2]; int bad = 0;
    float *rgb = krg_run(&f, prompt, W, H, steps, 0, noise, cd);
    if (!rgb) { printf("RESULTADO: FALHOU (nao gerou)\n"); return 1; }
    float *m = fxg_read(cd, "c_text.bin", &n); bad += !m || krd_cmp(dir, "texto [Nt][camadas][D]", "ref_text.bin", m, n);
    for (int s = 1; s <= steps; s++) {
        char nm[64], rn[64], lb[64]; snprintf(nm, sizeof nm, "lat_step%d.bin", s); snprintf(rn, sizeof rn, "ref_lat_step%d.bin", s); snprintf(lb, sizeof lb, "latente depois do passo %d", s);
        m = fxg_read(cd, nm, &n); bad += !m || krd_cmp(dir, lb, rn, m, n);
    }
    bad += krd_cmp(dir, "imagem final [H*W][3]", "ref_rgb.bin", rgb, (size_t)W * H * 3);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad ? 1 : 0;
}

static int krg_text_main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[0], "selftest")) return krg_text_selftest(argv[1], argv[2]);
    fprintf(stderr, "uso: katana render krea-text selftest <texto.gguf> <pasta com a referencia>\n");
    return 1;
}
static int krg_main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[0], "selftest")) return krg_selftest(argv[1]);
    fprintf(stderr, "uso: katana render krea-gen selftest <pasta com a referencia de tools/krea/tiny_pipe_ref.py>\n");
    return 1;
}
