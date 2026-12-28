/* ---------- studio/mat/derive.c: mapas derivados do relevo e textura sem emenda a partir de uma imagem ----------
 * O relevo tem escala fisica: o quadrado mede size_m metros e a altura 0..1 vale height_m metros. Normal, sombra e rugosidade saem dai. */
typedef struct { int w, h; MtlBuf m[MO_N], nrm; MtlProps p; char name[40], how[120]; } MtlMat;      /* nrm: vetor -1..1, +x direita, +y para CIMA na textura (glTF) */

typedef struct { const MtlBuf *h; MtlBuf *o; double k; } MtlNrmJob;
static void mtl_nrm_row(void *q, int y0, int y1) {
    const MtlNrmJob *j = q; const int w = j->h->w, h = j->h->h; const float *H = j->h->p;
    for (int y = y0; y < y1; y++) {
        const float *a = H + (size_t)mtl_mod(y - 1, h) * (size_t)w, *b = H + (size_t)y * (size_t)w, *c = H + (size_t)mtl_mod(y + 1, h) * (size_t)w;
        for (int x = 0; x < w; x++) {
            const int l = x ? x - 1 : w - 1, r = x + 1 < w ? x + 1 : 0;
            /* derivada de Scharr: pesos 3-10-3, mais redonda que a de Sobel */
            const double dx = (3 * (a[r] - a[l]) + 10 * (b[r] - b[l]) + 3 * (c[r] - c[l])) / 32 * j->k, dy = (3 * (c[l] - a[l]) + 10 * (c[x] - a[x]) + 3 * (c[r] - a[r])) / 32 * j->k;
            const double n = 1 / sqrt(dx * dx + dy * dy + 1); float *o = j->o->p + ((size_t)y * (size_t)w + (size_t)x) * 3;
            o[0] = (float)(-dx * n); o[1] = (float)(dy * n); o[2] = (float)n;
        }
    }
}
/* height_m*w/size_m = altura em pontos: a inclinacao fica a mesma em qualquer resolucao */
static void mtl_normal(const MtlBuf *h, double relief, MtlBuf *o) { mtl_bnew(o, h->w, h->h, 3); MtlNrmJob j = { h, o, relief * h->w }; mtl_rows(mtl_nrm_row, &j, h->h, 16); }

/* oclusao por raios: de cada ponto saem raios com densidade de cosseno em volta da normal, e cada um anda pelo relevo (que da a volta
 * nas bordas) ate sair por cima, bater ou passar do alcance. O valor e a fracao que escapa. */
typedef struct { const MtlBuf *h, *n; MtlBuf *o; double hp, top; int rays, reach; } MtlAoJob;
static void mtl_ao_row(void *q, int y0, int y1) {
    const MtlAoJob *j = q; const int w = j->h->w, h = j->h->h, R = j->rays; const float *H = j->h->p; const double g = 0.6180339887498949;
    for (int y = y0; y < y1; y++) for (int x = 0; x < w; x++) {
        const size_t i = (size_t)y * (size_t)w + (size_t)x; const float *N = j->n->p + i * 3; const double z0 = H[i] * j->hp, a0 = mtl_r((uint32_t)x, (uint32_t)y, 91), b0 = mtl_r((uint32_t)x, (uint32_t)y, 92),
            tol = 0.05 + 0.75 * fmin(2, sqrt(N[0] * N[0] + N[1] * N[1]) / fmax(N[2], 0.05)); int out = 0;      /* folga: o degrau que a amostra mais proxima faz numa ladeira nao pode sombrear a si mesma */
        for (int k = 0; k < R; k++) {
            const double r2 = (k + a0) / R, ph = 2 * MTL_PI * (k * g + b0), r = sqrt(r2);      /* espiral aurea: bem espalhada para qualquer numero de raios */
            /* direcao = normal + ponto na esfera: ja sai com densidade de cosseno */
            const double cz = 1 - 2 * r2, sz = 2 * r * sqrt(1 - r2); double dx = N[0] + sz * cos(ph), dy = -N[1] + sz * sin(ph), dz = N[2] + cz;
            const double L = sqrt(dx * dx + dy * dy + dz * dz); if (L < 1e-6) { out++; continue; }
            dx /= L; dy /= L; dz /= L;
            const double hl = sqrt(dx * dx + dy * dy); if (hl < 1e-4) { if (dz > 0) out++; continue; }
            const double ux = dx / hl, uy = dy / hl, sl = dz / hl; double t = 1.0, st = 1; int hit = 0;
            while (t < j->reach) {
                const double z = z0 + sl * t; if (z > j->top) break;
                const int px = mtl_mod((int)floor(x + 0.5 + ux * t), w), py = mtl_mod((int)floor(y + 0.5 + uy * t), h);
                if (H[(size_t)py * (size_t)w + (size_t)px] * j->hp > z + tol) { hit = 1; break; }
                t += st; if (t > 12) st *= 1.12;
            }
            out += !hit;
        }
        j->o->p[i] = (float)out / (float)R;
    }
}
static void mtl_ao(const MtlBuf *h, const MtlBuf *n, double relief, int rays, MtlBuf *o) {
    float top = 0; for (size_t i = 0, m = (size_t)h->w * (size_t)h->h; i < m; i++) if (h->p[i] > top) top = h->p[i];
    mtl_bnew(o, h->w, h->h, 1); MtlAoJob j = { h, n, o, relief * h->w, top * relief * h->w, rays, h->w / 4 };
    mtl_rows(mtl_ao_row, &j, h->h, 8); mtl_blur(o, 1.4, 0);      /* tira o chiado do sorteio por ponto */
}
/* rugosidade: a do material mais a que vem do relevo fino que some na distancia (variancia das inclinacoes, como no mapa LEAN):
 * alfa2' = alfa2 + 2*variancia, com alfa = rugosidade ao quadrado */
static void mtl_rough(const MtlBuf *n, const MtlBuf *base, double r0, MtlBuf *o) {
    const size_t m = (size_t)n->w * (size_t)n->h; MtlBuf s, q; mtl_bnew(&s, n->w, n->h, 3); mtl_bnew(&q, n->w, n->h, 1); mtl_bnew(o, n->w, n->h, 1);
    for (size_t i = 0; i < m; i++) { const float z = fmaxf(n->p[i * 3 + 2], 0.05f), a = n->p[i * 3] / z, b = n->p[i * 3 + 1] / z; s.p[i * 3] = a; s.p[i * 3 + 1] = b; q.p[i] = a * a + b * b; }
    mtl_blur(&s, 2, 0); mtl_blur(&q, 2, 0);
    for (size_t i = 0; i < m; i++) {
        const double v = q.p[i] - s.p[i * 3] * s.p[i * 3] - s.p[i * 3 + 1] * s.p[i * 3 + 1], r = base ? mtl_at(base, i, 0) : r0, a2 = r * r * r * r + (v > 0 ? v : 0) * 0.5;      /* metade: v soma os dois eixos e parte do relevo ainda e visivel */
        o->p[i] = mtl_sat((float)sqrt(sqrt(a2)));
    }
    mtl_bfree(&s); mtl_bfree(&q);
}
/* fecha o material: o que o grafo nao deu e calculado */
static int mtl_finish(MtlMat *t, int rays) {
    const int w = t->w, h = t->h; if (!t->m[MO_HEIGHT].p) { mtl_bnew(&t->m[MO_HEIGHT], w, h, 1); for (size_t i = 0; i < (size_t)w * (size_t)h; i++) t->m[MO_HEIGHT].p[i] = 0.5f; }
    const double relief = t->p.height_m * t->p.normal / t->p.size_m;
    mtl_normal(&t->m[MO_HEIGHT], relief, &t->nrm);
    if (!t->m[MO_AO].p) mtl_ao(&t->m[MO_HEIGHT], &t->nrm, relief, rays, &t->m[MO_AO]);
    if (!t->m[MO_ROUGH].p) mtl_rough(&t->nrm, NULL, t->p.rough0, &t->m[MO_ROUGH]);
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) if (t->m[MO_ROUGH].p[i] < 0.04f) t->m[MO_ROUGH].p[i] = 0.04f;
    if (!t->m[MO_METAL].p) mtl_bnew(&t->m[MO_METAL], w, h, 1);
    return 1;
}
/* reduz pela metade: cada ponto e a media de quatro (cor em luz linear) */
static void mtl_half(MtlBuf *b, int color) {
    if (!b->p) return;
    MtlBuf o; mtl_bnew(&o, b->w / 2, b->h / 2, b->ch); const size_t W = (size_t)b->w, c = (size_t)b->ch;
    for (size_t y = 0; y < (size_t)o.h; y++) for (size_t x = 0; x < (size_t)o.w; x++) for (size_t k = 0; k < c; k++) {
        const float *p = b->p; const size_t i = (2 * y * W + 2 * x) * c + k; float v[4] = { p[i], p[i + c], p[i + W * c], p[i + W * c + c] };
        o.p[(y * (size_t)o.w + x) * c + k] = color ? mtl_srgb((mtl_lin(v[0]) + mtl_lin(v[1]) + mtl_lin(v[2]) + mtl_lin(v[3])) / 4) : (v[0] + v[1] + v[2] + v[3]) / 4;
    }
    mtl_bfree(b); *b = o;
}
/* emenda: maior salto entre a ultima e a primeira linha (e coluna) contra o maior salto entre vizinhas de dentro. <= 1: nao se ve */
__attribute__((unused)) static double mtl_seam(const MtlBuf *b) {
    double worst = 0; const int w = b->w, h = b->h, c = b->ch;
    for (int ax = 0; ax < 2; ax++) {
        const int n = ax ? h : w, m = ax ? w : h; double in = 1e-3, seam = 0;
        for (int a = 0; a < n; a++) {
            double s = 0; const int a1 = a + 1 < n ? a + 1 : 0;
            for (int k = 0; k < m; k++) for (int q = 0; q < c; q++) { const size_t i = ax ? (size_t)a * (size_t)w + (size_t)k : (size_t)k * (size_t)w + (size_t)a, l = ax ? (size_t)a1 * (size_t)w + (size_t)k : (size_t)k * (size_t)w + (size_t)a1; s += fabs(b->p[i * (size_t)c + (size_t)q] - b->p[l * (size_t)c + (size_t)q]); }
            s /= m * c; if (a1) { if (s > in) in = s; } else seam = s;
        }
        if (seam / in > worst) worst = seam / in;
    }
    return worst;
}

/* ---- imagem -> textura sem emenda ----
 * A faixa do fim e sobreposta a do comeco e cortada pelo caminho de menor diferenca (programacao dinamica). No segundo eixo a imagem ja
 * da a volta no primeiro, entao o caminho tambem precisa fechar: comeca e termina na mesma posicao. */
static void mtl_cut(MtlBuf *b, int ov, int closed) {      /* eixo x: largura w -> w-ov */
    const int w = b->w, h = b->h, W = w - ov; MtlBuf o; mtl_bnew(&o, W, h, 3);
    const double fe = fmax(2, ov / 12.0);
    float *E = mtl_alloc((size_t)ov * (size_t)h * sizeof *E), *D = mtl_alloc((size_t)ov * (size_t)h * sizeof *D); int *cut = mtl_alloc((size_t)h * sizeof *cut), pin = -1;
    for (int y = 0; y < h; y++) for (int x = 0; x < ov; x++) { float s = 0; for (int c = 0; c < 3; c++) { const float d = b->p[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c] - b->p[((size_t)y * (size_t)w + (size_t)(W + x)) * 3 + (size_t)c]; s += d * d; } E[y * ov + x] = s + 1e-5f + (x < fe + 1 || x > ov - fe - 1 ? 1e3f : 0); }      /* a mistura tem de caber na faixa: nas pontas o corte nao passa */
    for (int pass = 0; pass < (closed ? 2 : 1); pass++) {
        for (int y = 0; y < h; y++) for (int x = 0; x < ov; x++) {
            float m = 0; if (y) { m = D[(y - 1) * ov + x]; if (x && D[(y - 1) * ov + x - 1] < m) m = D[(y - 1) * ov + x - 1]; if (x + 1 < ov && D[(y - 1) * ov + x + 1] < m) m = D[(y - 1) * ov + x + 1]; }
            else if (pin >= 0 && x != pin) m = 1e9f;
            D[y * ov + x] = m + E[y * ov + x];
        }
        int x = pin; if (x < 0) { x = ov / 4; for (int k = ov / 4; k < ov - ov / 4; k++) if (D[(h - 1) * ov + k] < D[(h - 1) * ov + x]) x = k; }
        for (int y = h - 1; y >= 0; y--) { cut[y] = x; if (y) { int q = x; if (x && D[(y - 1) * ov + x - 1] < D[(y - 1) * ov + q]) q = x - 1; if (x + 1 < ov && D[(y - 1) * ov + x + 1] < D[(y - 1) * ov + q]) q = x + 1; x = q; } }
        pin = cut[h - 1];
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < W; x++) for (int c = 0; c < 3; c++) {
        float v = b->p[((size_t)y * (size_t)w + (size_t)x) * 3 + (size_t)c];
        if (x < ov) { const float t = (float)mtl_smooth(cut[y] - fe, cut[y] + fe, x), e = b->p[((size_t)y * (size_t)w + (size_t)(W + x)) * 3 + (size_t)c]; v = e + (v - e) * t; }      /* comeca igual ao que vem depois do fim */
        o.p[((size_t)y * (size_t)W + (size_t)x) * 3 + (size_t)c] = v;
    }
    mtl_free(E); mtl_free(D); mtl_free(cut); mtl_bfree(b); *b = o;
}
static void mtl_flip(MtlBuf *b) { MtlBuf o; mtl_bnew(&o, b->h, b->w, b->ch); for (int y = 0; y < b->h; y++) for (int x = 0; x < b->w; x++) for (int c = 0; c < b->ch; c++) o.p[((size_t)x * (size_t)b->h + (size_t)y) * (size_t)b->ch + (size_t)c] = b->p[((size_t)y * (size_t)b->w + (size_t)x) * (size_t)b->ch + (size_t)c]; mtl_bfree(b); *b = o; }
static void mtl_seamless(MtlBuf *b) { mtl_cut(b, b->w / 6, 0); mtl_flip(b); mtl_cut(b, b->w / 6, 1); mtl_flip(b); }
/* tira a luz larga da foto (sombra de um lado, vinheta): divide pela media borrada, sem mudar a cor media */
static void mtl_delight(MtlBuf *b, double amount) {
    MtlBuf l; mtl_bnew(&l, b->w, b->h, 1); const size_t n = (size_t)b->w * (size_t)b->h; double mean = 0;
    for (size_t i = 0; i < n; i++) { l.p[i] = 0.2126f * mtl_lin(b->p[i * 3]) + 0.7152f * mtl_lin(b->p[i * 3 + 1]) + 0.0722f * mtl_lin(b->p[i * 3 + 2]); mean += l.p[i]; }
    mean /= (double)n; mtl_blur(&l, b->w / 8.0, 1);
    for (size_t i = 0; i < n; i++) { const float k = (float)pow((mean + 0.01) / (l.p[i] + 0.01), amount); for (int c = 0; c < 3; c++) b->p[i * 3 + (size_t)c] = mtl_srgb(mtl_lin(b->p[i * 3 + (size_t)c]) * k); }
    mtl_bfree(&l);
}
static int mtl_photo_load(const char *path) {
    size_t n; uint8_t *f = mtl_read(path, IM_MAX_FILE, &n); if (!f) return mtl_next("give the path of a PNG or JPEG file that exists");
    Img im; char err[200] = ""; if (!img_decode(f, n, &im, 0, err, sizeof err)) { mtl_free(f); mtl_next("give a PNG or JPEG file"); return mtl_fail("cannot read the picture %.120s: %s", path, err); }
    mtl_free(f);
    int s = im.w < im.h ? im.w : im.h; const int x0 = (im.w - s) / 2, y0 = (im.h - s) / 2;
    if (s < 64) { free(im.rgb); free(im.alpha); mtl_next("use a picture of 256 pixels or more"); return mtl_fail("the picture is too small for a texture (%dx%d)", im.w, im.h); }
    int k = 1; while (s / k > 2400) k++;      /* foto enorme: um ponto a cada k */
    s = s / k; mtl_bnew(&g_mtl_photo, s, s, 3);
    for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) for (int c = 0; c < 3; c++) g_mtl_photo.p[((size_t)y * (size_t)s + (size_t)x) * 3 + (size_t)c] = im.rgb[((size_t)(y0 + y * k) * (size_t)im.w + (size_t)(x0 + x * k)) * 3 + (size_t)c] / 255.0f;
    free(im.rgb); free(im.alpha);
    mtl_delight(&g_mtl_photo, 0.8); mtl_seamless(&g_mtl_photo);
    return 1;
}
