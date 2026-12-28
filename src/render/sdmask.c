/* ============================ render: mascara (inpaint e outpaint) ===============================
 * Edicao localizada de verdade: so a regiao marcada e refeita, o resto da imagem sai igual a de entrada.
 *
 *   --mask arquivo      imagem do tamanho que for: claro = refazer, escuro = manter (transparente conta como claro)
 *   --mask-box x,y,w,h  retangulo a refazer, em porcentagem da imagem (0 a 100)
 *   --outpaint e,c,d,b  amplia a tela: esquerda, cima, direita, baixo, em porcentagem do lado da imagem (0 a 200); a area nova e a mascara
 *
 * Como funciona (igual nos dois motores, sem modelo especial de inpaint):
 *   1. a mascara em pixels vira uma mascara por celula do latente (Stable: 8x8 pixels; FLUX: 16x16): a celula e refeita se qualquer pixel dela esta marcado;
 *   2. a cada passo do amostrador, as celulas mantidas voltam a ser o latente da imagem original com o ruido do nivel daquele passo (sdm_pin):
 *      o modelo sempre ve o contexto certo em volta e so inventa dentro da mascara;
 *   3. no fim, os pixels fora da mascara sao os da imagem de entrada (sdm_composite), com uma faixa suave na borda para nao aparecer emenda.
 *
 * Tudo aqui e aritmetica de imagem na CPU, sem modelo: `katana render mask selftest` confere com imagens sinteticas. */

static int sdp_png_write(const char *path, const uint8_t *rgb, int w, int h);      /* render/sdgen.c */

typedef struct { int w, h; float *m; } SdMask;      /* por pixel: 1 = refazer, 0 = manter */

static void sdm_free(SdMask *k) { free(k->m); k->m = NULL; }

/* arquivo de mascara -> W x H binaria. 0 = erro (ja avisado) */
static int sdm_from_file(SdMask *k, const char *path, int W, int H) {
    int64_t sz = 0; const uint8_t *b = map_file(path, &sz);
    if (!b) { fprintf(stderr, "render: nao consegui abrir a mascara %s\n", path); return 0; }
    Img im; char err[200] = "";
    if (!img_decode(b, (size_t)sz, &im, 0, err, sizeof err)) { fprintf(stderr, "render: mascara %s: %s\n", path, err); return 0; }
    if ((im.w != W || im.h != H) && !vr_resize(&im, W, H)) { fprintf(stderr, "render: nao consegui redimensionar a mascara %s\n", path); return 0; }
    k->w = W; k->h = H; k->m = xalloc((size_t)W * H, sizeof(float));
    for (size_t i = 0; i < (size_t)W * H; i++) k->m[i] = 0.299f * im.rgb[3 * i] + 0.587f * im.rgb[3 * i + 1] + 0.114f * im.rgb[3 * i + 2] >= 127.5f ? 1.0f : 0.0f;
    free(im.rgb);
    return 1;
}

/* "a,b,c,d" -> quatro numeros entre lo e hi. 0 = formato errado */
static int sdm_four(const char *spec, double lo, double hi, double v[4]) {
    char *e; const char *p = spec;
    for (int i = 0; i < 4; i++) {
        v[i] = strtod(p, &e);
        if (e == p || v[i] < lo || v[i] > hi) return 0;
        while (*e == ' ' || *e == '%') e++;
        if (i < 3) { if (*e != ',') return 0; e++; } else if (*e) return 0;
        p = e;
    }
    return 1;
}

/* retangulo em porcentagem -> mascara W x H. 0 = erro (ja avisado) */
static int sdm_from_box(SdMask *k, const char *spec, int W, int H) {
    double v[4];
    if (!sdm_four(spec, 0, 100, v) || v[2] <= 0 || v[3] <= 0) { fprintf(stderr, "render: --mask-box espera x,y,largura,altura em porcentagem da imagem (0 a 100), veio \"%s\"\n", spec); return 0; }
    int x0 = (int)(v[0] * W / 100.0 + 0.5), y0 = (int)(v[1] * H / 100.0 + 0.5), x1 = (int)((v[0] + v[2]) * W / 100.0 + 0.5), y1 = (int)((v[1] + v[3]) * H / 100.0 + 0.5);
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x1 <= x0 || y1 <= y0) { fprintf(stderr, "render: --mask-box \"%s\" nao cobre nenhum pixel\n", spec); return 0; }
    k->w = W; k->h = H; k->m = xalloc((size_t)W * H, sizeof(float));
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) k->m[(size_t)y * W + x] = 1.0f;
    return 1;
}

/* fracao da imagem marcada (0 a 1) */
static double sdm_cover(const SdMask *k) {
    double s = 0; for (size_t i = 0; i < (size_t)k->w * k->h; i++) s += k->m[i];
    return s / ((double)k->w * k->h);
}

/* mascara por celula de f x f pixels: [h/f][w/f], 1 se qualquer pixel da celula esta marcado */
static float *sdm_cells(const SdMask *k, int f) {
    const int ch = k->h / f, cw = k->w / f;
    float *c = xalloc((size_t)ch * cw, sizeof(float));
    for (int y = 0; y < ch * f; y++) for (int x = 0; x < cw * f; x++) if (k->m[(size_t)y * k->w + x] >= 0.5f) c[(size_t)(y / f) * cw + x / f] = 1.0f;
    return c;
}

/* media em janela de lado 2r+1 (separavel, borda repetida), no lugar */
static void sdm_box_blur(float *m, int W, int H, int r) {
    if (r < 1) return;
    float *t = xalloc((size_t)(W > H ? W : H), sizeof(float));
    for (int pass = 0; pass < 2; pass++) {
        const int n = pass ? H : W, lines = pass ? W : H; const size_t step = pass ? (size_t)W : 1;
        for (int l = 0; l < lines; l++) {
            float *p = m + (pass ? (size_t)l : (size_t)l * W);
            double acc = 0;
            for (int i = -r; i <= r; i++) acc += p[(size_t)(i < 0 ? 0 : i >= n ? n - 1 : i) * step];
            for (int i = 0; i < n; i++) {
                t[i] = (float)(acc / (2 * r + 1));
                const int out = i - r, in = i + r + 1;
                acc += p[(size_t)(in >= n ? n - 1 : in) * step] - p[(size_t)(out < 0 ? 0 : out) * step];
            }
            for (int i = 0; i < n; i++) p[(size_t)i * step] = t[i];
        }
    }
    free(t);
}

/* mascara suave da composicao final: a marcada inteira (1) mais uma faixa de r pixels para fora que cai ate 0 */
static float *sdm_soft(const SdMask *k, int r) {
    const int W = k->w, H = k->h; const size_t n = (size_t)W * H;
    float *s = xalloc(n, sizeof(float)), *t = xalloc(n, sizeof(float));
    /* dilatacao por r (maximo em janela, separavel) e depois a media: dentro da marcada a media ja e 1 */
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float v = 0; const int a = x - r < 0 ? 0 : x - r, b = x + r >= W ? W - 1 : x + r;
        for (int i = a; i <= b && v < 1.0f; i++) if (k->m[(size_t)y * W + i] > v) v = k->m[(size_t)y * W + i];
        t[(size_t)y * W + x] = v;
    }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float v = 0; const int a = y - r < 0 ? 0 : y - r, b = y + r >= H ? H - 1 : y + r;
        for (int i = a; i <= b && v < 1.0f; i++) if (t[(size_t)i * W + x] > v) v = t[(size_t)i * W + x];
        s[(size_t)y * W + x] = v;
    }
    sdm_box_blur(s, W, H, r);
    for (size_t i = 0; i < n; i++) if (k->m[i] > s[i]) s[i] = k->m[i];
    free(t);
    return s;
}

/* gerada = suave * gerada + (1 - suave) * original; onde suave e 0 o pixel original sai bit a bit */
static void sdm_composite(uint8_t *gen, const uint8_t *orig, const float *soft, int W, int H) {
    for (size_t i = 0; i < (size_t)W * H; i++) {
        const float a = soft[i];
        if (a <= 0.0f) { gen[3 * i] = orig[3 * i]; gen[3 * i + 1] = orig[3 * i + 1]; gen[3 * i + 2] = orig[3 * i + 2]; continue; }
        if (a >= 1.0f) continue;
        for (int c = 0; c < 3; c++) gen[3 * i + c] = (uint8_t)(a * gen[3 * i + c] + (1.0f - a) * orig[3 * i + c] + 0.5f);
    }
}

/* o passo do amostrador que segura o que nao e para mudar: nas celulas mantidas (cell 0), x = a * original + b * ruido.
 * x, orig, noise: [celulas][ch]. a e b sao os pesos do nivel de ruido em que x esta:
 *   Stable (Euler, espaco sigma): a = 1, b = sigma;   LCM: a = sqrt(alfa), b = sqrt(1 - alfa);   FLUX (fluxo): a = 1 - sigma, b = sigma */
static void sdm_pin(float *x, const float *orig, const float *noise, const float *cell, size_t ncell, int ch, float a, float b) {
    for (size_t c = 0; c < ncell; c++) {
        if (cell[c] >= 0.5f) continue;
        float *xp = x + c * ch; const float *op = orig + c * ch, *np = noise + c * ch;
        for (int j = 0; j < ch; j++) xp[j] = a * op[j] + b * np[j];
    }
}

/* raio da faixa suave para uma imagem W x H: 1/64 do lado menor, entre 4 e 24 pixels */
static int sdm_feather(int W, int H) { int r = (W < H ? W : H) / 64; return r < 4 ? 4 : r > 24 ? 24 : r; }

/* outpaint: a imagem src numa tela maior. spec = "esq,cima,dir,baixo" em porcentagem do lado da imagem. Grava a tela (a area nova preenchida
 * com a borda repetida e borrada, so para o modelo ter cor media por perto) e a mascara (area nova + uma faixa para dentro da imagem, para a
 * emenda ser redesenhada). 0 = erro (ja avisado) */
static int sdm_outpaint(const char *src, const char *spec, const char *canvas_path, const char *mask_path) {
    double v[4];
    if (!sdm_four(spec, 0, 200, v) || v[0] + v[1] + v[2] + v[3] <= 0) { fprintf(stderr, "render: --outpaint espera esquerda,cima,direita,baixo em porcentagem do lado da imagem (0 a 200, pelo menos um acima de 0), veio \"%s\"\n", spec); return 0; }
    int64_t sz = 0; const uint8_t *b = map_file(src, &sz);
    if (!b) { fprintf(stderr, "render: nao consegui abrir %s\n", src); return 0; }
    Img im; char err[200] = "";
    if (!img_decode(b, (size_t)sz, &im, 0, err, sizeof err)) { fprintf(stderr, "render: %s: %s\n", src, err); return 0; }
    const int w = im.w, h = im.h, L = (int)(v[0] * w / 100.0 + 0.5), T = (int)(v[1] * h / 100.0 + 0.5), R = (int)(v[2] * w / 100.0 + 0.5), B = (int)(v[3] * h / 100.0 + 0.5);
    const int W = w + L + R, H = h + T + B;
    if (W > 8192 || H > 8192 || (size_t)W * H > (size_t)40000000) { fprintf(stderr, "render: --outpaint: a tela de %dx%d e grande demais\n", W, H); free(im.rgb); return 0; }
    uint8_t *cv = xalloc((size_t)W * H * 3, 1), *mk = xalloc((size_t)W * H * 3, 1);
    float *fill = xalloc((size_t)W * H, sizeof(float));
    int band = (w < h ? w : h) / 32; if (band < 4) band = 4;      /* faixa da imagem que entra na mascara, em cada lado ampliado */
    int blur = (W < H ? W : H) / 16; if (blur < 2) blur = 2;
    for (int c = 0; c < 3; c++) {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const int sx = x - L < 0 ? 0 : x - L >= w ? w - 1 : x - L, sy = y - T < 0 ? 0 : y - T >= h ? h - 1 : y - T;
            fill[(size_t)y * W + x] = im.rgb[((size_t)sy * w + sx) * 3 + c];
        }
        sdm_box_blur(fill, W, H, blur);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const int in = x >= L && x < L + w && y >= T && y < T + h;
            const float f = fill[(size_t)y * W + x];
            cv[((size_t)y * W + x) * 3 + c] = in ? im.rgb[((size_t)(y - T) * w + (x - L)) * 3 + c] : (uint8_t)(f < 0 ? 0 : f > 255 ? 255 : f + 0.5f);
        }
    }
    const int x0 = L ? L + band : 0, x1 = R ? L + w - band : W, y0 = T ? T + band : 0, y1 = B ? T + h - band : H;      /* retangulo mantido */
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const uint8_t on = (x >= x0 && x < x1 && y >= y0 && y < y1) ? 0 : 255;
        mk[((size_t)y * W + x) * 3] = mk[((size_t)y * W + x) * 3 + 1] = mk[((size_t)y * W + x) * 3 + 2] = on;
    }
    const int ok = sdp_png_write(canvas_path, cv, W, H) && sdp_png_write(mask_path, mk, W, H);
    if (!ok) fprintf(stderr, "render: nao consegui gravar a tela ampliada (%s)\n", canvas_path);
    else fprintf(stderr, "[mask] outpaint: %dx%d -> %dx%d (esquerda %d, cima %d, direita %d, baixo %d pixels)\n", w, h, W, H, L, T, R, B);
    free(cv); free(mk); free(fill); free(im.rgb);
    return ok;
}

/* a mascara de um pedido: arquivo ou retangulo, no tamanho W x H do motor. 0 = erro (ja avisado) */
static int sdm_open(SdMask *k, const char *file, const char *box, int W, int H) {
    memset(k, 0, sizeof *k);
    if (!(file ? sdm_from_file(k, file, W, H) : sdm_from_box(k, box, W, H))) return 0;
    const double cov = sdm_cover(k);
    if (cov <= 0) { fprintf(stderr, "render: a mascara nao marca nenhum pixel (claro = refazer)\n"); sdm_free(k); return 0; }
    fprintf(stderr, "[mask] %.1f%% da imagem e refeita, o resto e mantido\n", 100.0 * cov);
    return 1;
}

/* ---------- teste sem modelo ---------- */
static int sdm_check(const char *what, int ok) { printf("  %-78s %s\n", what, ok ? "OK" : "FALHOU"); return ok ? 0 : 1; }

static int sdm_selftest(const char *tmpdir) {
    int bad = 0; char p1[1200], p2[1200], p3[1200];
    snprintf(p1, sizeof p1, "%s/sdm-src.png", tmpdir); snprintf(p2, sizeof p2, "%s/sdm-canvas.png", tmpdir); snprintf(p3, sizeof p3, "%s/sdm-mask.png", tmpdir);
    /* 1. retangulo -> mascara, celulas */
    SdMask k;
    bad += sdm_check("retangulo 25,25,50,50 em 64x64 marca 32x32 pixels", sdm_from_box(&k, "25,25,50,50", 64, 64) && fabs(sdm_cover(&k) - 0.25) < 1e-9);
    float *c8 = sdm_cells(&k, 8); int on = 0; for (int i = 0; i < 64; i++) on += c8[i] >= 0.5f;
    bad += sdm_check("celulas de 8: 16 de 64 refeitas (alinhado)", on == 16 && c8[2 * 8 + 2] >= 0.5f && c8[1 * 8 + 2] < 0.5f);
    free(c8); sdm_free(&k);
    sdm_from_box(&k, "30,30,5,5", 64, 64);      /* 3x3 pixels dentro de uma celula so */
    c8 = sdm_cells(&k, 8); on = 0; for (int i = 0; i < 64; i++) on += c8[i] >= 0.5f;
    bad += sdm_check("mascara pequena desalinhada: a celula que a contem e refeita", on >= 1 && on <= 4);
    float *c16 = sdm_cells(&k, 16); on = 0; for (int i = 0; i < 16; i++) on += c16[i] >= 0.5f;
    bad += sdm_check("celulas de 16 (FLUX): idem", on >= 1 && on <= 4);
    free(c8); free(c16);
    /* 2. mascara suave e composicao */
    float *soft = sdm_soft(&k, 4); int in1 = 1, far0 = 1, mono = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
        const float s = soft[y * 64 + x];
        if (k.m[y * 64 + x] >= 0.5f && s < 1.0f) in1 = 0;
        if ((x < 8 || x > 48 || y < 8 || y > 48) && s != 0.0f) far0 = 0;
        if (s > 0.0f && s < 1.0f) mono++;
    }
    bad += sdm_check("suave: 1 dentro da mascara, 0 longe, faixa intermediaria na borda", in1 && far0 && mono > 0);
    uint8_t *gen = xalloc(64 * 64 * 3, 1), *orig = xalloc(64 * 64 * 3, 1);
    for (int i = 0; i < 64 * 64 * 3; i++) { gen[i] = 200; orig[i] = (uint8_t)(i % 97); }
    sdm_composite(gen, orig, soft, 64, 64);
    int keep = 1, repl = 1;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) for (int c = 0; c < 3; c++) {
        const int i = (y * 64 + x) * 3 + c;
        if (soft[y * 64 + x] == 0.0f && gen[i] != orig[i]) keep = 0;
        if (k.m[y * 64 + x] >= 0.5f && gen[i] != 200) repl = 0;
    }
    bad += sdm_check("composicao: fora da mascara o pixel original bit a bit, dentro o gerado", keep && repl);
    free(soft); free(gen); free(orig); sdm_free(&k);
    /* 3. sdm_pin com um amostrador de mentira: depois do ultimo passo (ruido 0) as celulas mantidas sao o original exato */
    {
        enum { NC = 6, CH = 4 }; float x[NC * CH], o[NC * CH], nz[NC * CH], cell[NC] = { 0, 1, 1, 0, 1, 0 };
        for (int i = 0; i < NC * CH; i++) { o[i] = (float)i * 0.25f - 2.0f; nz[i] = (float)((i * 7) % 5) - 2.0f; x[i] = 99.0f; }
        sdm_pin(x, o, nz, cell, NC, CH, 1.0f, 3.0f);
        int mid = 1; for (int c = 0; c < NC; c++) for (int j = 0; j < CH; j++) { const int i = c * CH + j; if (cell[c] < 0.5f ? x[i] != o[i] + 3.0f * nz[i] : x[i] != 99.0f) mid = 0; }
        sdm_pin(x, o, nz, cell, NC, CH, 1.0f, 0.0f);
        int fin = 1; for (int c = 0; c < NC; c++) for (int j = 0; j < CH; j++) { const int i = c * CH + j; if (cell[c] < 0.5f ? x[i] != o[i] : x[i] != 99.0f) fin = 0; }
        bad += sdm_check("pin: mantidas = original + ruido do nivel; no nivel 0 = original exato; refeitas intocadas", mid && fin);
        /* fluxo de 4 passos com velocidade de mentira (v = ruido - alvo falso): as mantidas terminam no original, as refeitas no alvo falso */
        float xf[NC * CH]; const double sg[5] = { 1.0, 0.9, 0.7, 0.4, 0.0 };
        for (int i = 0; i < NC * CH; i++) xf[i] = nz[i];
        for (int s = 0; s < 4; s++) {
            for (int i = 0; i < NC * CH; i++) xf[i] += (float)(sg[s + 1] - sg[s]) * (nz[i] - 5.0f);
            sdm_pin(xf, o, nz, cell, NC, CH, (float)(1.0 - sg[s + 1]), (float)sg[s + 1]);
        }
        int fl = 1; for (int c = 0; c < NC; c++) for (int j = 0; j < CH; j++) { const int i = c * CH + j; if (fabsf(xf[i] - (cell[c] < 0.5f ? o[i] : 5.0f)) > 1e-5f) fl = 0; }
        bad += sdm_check("laco de fluxo de mentira: mantidas chegam ao original, refeitas ao alvo do modelo", fl);
    }
    /* 4. outpaint: tela, mascara, arquivo de mascara de volta */
    {
        uint8_t *src = xalloc(40 * 20 * 3, 1);
        for (int i = 0; i < 40 * 20; i++) { src[3 * i] = (uint8_t)(i % 40 * 6); src[3 * i + 1] = (uint8_t)(i / 40 * 12); src[3 * i + 2] = 77; }
        int ok = sdp_png_write(p1, src, 40, 20) && sdm_outpaint(p1, "50,0,25,100", p2, p3);
        int64_t sz = 0; const uint8_t *fb = ok ? map_file(p2, &sz) : NULL; Img cv; char err[200];
        ok = ok && fb && img_decode(fb, (size_t)sz, &cv, 0, err, sizeof err);
        bad += sdm_check("outpaint 50,0,25,100 de 40x20: tela de 70x40", ok && cv.w == 70 && cv.h == 40);
        int same = ok;
        for (int y = 0; ok && y < 20; y++) for (int x = 0; x < 40; x++) for (int c = 0; c < 3; c++) if (cv.rgb[((size_t)y * 70 + x + 20) * 3 + c] != src[(y * 40 + x) * 3 + c]) same = 0;
        bad += sdm_check("outpaint: a imagem original esta inteira na tela, no lugar certo", same);
        SdMask m2; const int mok = ok && sdm_from_file(&m2, p3, 70, 40);
        /* banda = 20/32 -> 4: mantido x de 24 a 56 (esquerda e direita ampliadas), y de 0 a 16 (so baixo ampliado) */
        bad += sdm_check("outpaint: mascara marca a area nova e a faixa da emenda, mantem o miolo", mok && m2.m[0 * 70 + 5] == 1.0f && m2.m[5 * 70 + 22] == 1.0f && m2.m[5 * 70 + 24] == 0.0f && m2.m[5 * 70 + 55] == 0.0f && m2.m[5 * 70 + 56] == 1.0f && m2.m[15 * 70 + 30] == 0.0f && m2.m[16 * 70 + 30] == 1.0f && m2.m[39 * 70 + 30] == 1.0f);
        if (mok) {
            SdMask m3; const int rok = sdm_from_file(&m3, p3, 140, 80);
            bad += sdm_check("mascara redimensionada para o tamanho do motor (2x): mesma fracao marcada", rok && fabs(sdm_cover(&m3) - sdm_cover(&m2)) < 0.02);
            if (rok) sdm_free(&m3);
            sdm_free(&m2);
        } else bad++;
        free(src);
    }
    /* 5. formatos recusados */
    bad += sdm_check("recusa: retangulo fora de 0..100, com 3 numeros, vazio; outpaint todo zero", !sdm_from_box(&k, "10,10,120,10", 64, 64) && !sdm_from_box(&k, "10,10,10", 64, 64) && !sdm_from_box(&k, "", 64, 64) && !sdm_outpaint(p1, "0,0,0,0", p2, p3));
    remove(p1); remove(p2); remove(p3);
    printf("RESULTADO: %s\n", bad ? "FALHOU" : "todos passaram");
    return bad ? 1 : 0;
}

static int sdm_main(int argc, char **argv) {
    if (argc >= 1 && !strcmp(argv[0], "selftest")) return sdm_selftest(argc > 1 ? argv[1] : ".");
    /* katana render mask outpaint <imagem> <e,c,d,b> <tela.png> <mascara.png>: so a preparacao, sem gerar */
    if (argc >= 5 && !strcmp(argv[0], "outpaint")) return sdm_outpaint(argv[1], argv[2], argv[3], argv[4]) ? 0 : 1;
    fprintf(stderr, "uso: katana render mask selftest [pasta-temporaria]\n     katana render mask outpaint <imagem> <esq,cima,dir,baixo em %%> <tela.png> <mascara.png>\n");
    return 1;
}
