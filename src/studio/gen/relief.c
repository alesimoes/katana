/* ---------- studio/gen/relief.c: microrrelevo: poros e linhas da pele, trama do pano, grao do couro e da pedra (docs/studio/generate.md) ----------
 * A altura e uma funcao da posicao em metros (pele, couro, pedra: sem emenda nas costuras de UV) ou da UV em metros (trama: segue o corte da roupa).
 * Vira mapa de normais somado ao que o modelo ja tem. O que e fino demais para o texel local some aos poucos, em vez de virar chuvisco.
 * Pedra tambem anda de verdade (deslocamento nos vertices); em pele isso deformaria o rosto: os poros sao 20 vezes menores que os triangulos. */
typedef struct { int kind; const char *name; double step, amp, amp2, wide; } SrKind;      /* step: distancia entre poros, fios ou graos (m); amp: altura (m); wide: a maior ondulacao, que ainda cabe numa textura grossa */
enum { SR_NONE, SR_SKIN, SR_CLOTH, SR_DENIM, SR_LEATHER, SR_STONE };
static const SrKind SR_KINDS[] = { {SR_NONE, "", 0, 0, 0, 0}, {SR_SKIN, "pores and fine lines", .0011, 42e-6, 34e-6, .0042}, {SR_CLOTH, "plain weave", .0014, 55e-6, 0, .0014}, {SR_DENIM, "twill weave", .0013, 65e-6, 0, .0013}, {SR_LEATHER, "leather grain", .0024, 70e-6, 0, .0024}, {SR_STONE, "stone grain", .012, 700e-6, 90e-6, .012} };
#define SR_FADE(wave) sr_step(1.6f, 2.8f, (float)(wave) / tex)      /* texels por ondulacao: menos que isso vira chuvisco */
static uint32_t sr_h3(int x, int y, int z) { uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; return h ^ h >> 15; }
static void sr_cell(float x, float y, float z, float *f1, float *f2) {      /* as duas distancias mais curtas ate um ponto sorteado por celula */
    const int X = (int)floorf(x), Y = (int)floorf(y), Z = (int)floorf(z); float a = 9, b = 9;
    for (int k = -1; k < 2; k++) for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) {
        const uint32_t h = sr_h3(X + i, Y + j, Z + k); const float dx = (float)(X + i) + (float)(h & 1023) / 1023.f - x, dy = (float)(Y + j) + (float)(h >> 10 & 1023) / 1023.f - y, dz = (float)(Z + k) + (float)(h >> 20 & 1023) / 1023.f - z, d = dx * dx + dy * dy + dz * dz;
        if (d < a) { b = a; a = d; } else if (d < b) b = d; }
    *f1 = sqrtf(a); *f2 = sqrtf(b);
}
static float sr_noise(float x, float y, float z) {
    const int X = (int)floorf(x), Y = (int)floorf(y), Z = (int)floorf(z); float u = x - (float)X, v = y - (float)Y, w = z - (float)Z, r = 0; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
    for (int i = 0; i < 8; i++) r += (float)(sr_h3(X + (i & 1), Y + (i >> 1 & 1), Z + (i >> 2)) & 65535) / 65535.f * (i & 1 ? u : 1 - u) * (i & 2 ? v : 1 - v) * (i & 4 ? w : 1 - w);
    return r * 2 - 1;
}
static float sr_step(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
/* p: metros; u, v: UV em metros; amp: 1 = pessoa jovem, sobe com a idade (so nas linhas) */
static float sr_height(const SrKind *k, const float *p, float u, float v, float lines, float tex) {      /* tex: metros por texel ali */
    const float s = 1 / (float)k->step, A = (float)k->amp, B = (float)k->amp2; float a, b;
    switch (k->kind) {
    case SR_SKIN: { sr_cell(p[0] * s, p[1] * s, p[2] * s, &a, &b); const float zone = .65f + .35f * sr_noise(p[0] * 38, p[1] * 38, p[2] * 38); float h = -A * zone * (1 - sr_step(.12f, .42f, a)) * SR_FADE(k->step); sr_cell(p[0] * s * .55f + 7, p[1] * s * .70f, p[2] * s * .55f, &a, &b); h -= B * lines * (1 - sr_step(0, .22f, b - a)) * SR_FADE(k->step * 1.8f); return h + A * 1.4f * sr_noise(p[0] * s * .26f, p[1] * s * .26f, p[2] * s * .26f) * SR_FADE(k->wide); }
    case SR_CLOTH: { const float x = u * s * 3.14159265f, y = v * s * 3.14159265f, c = sinf(x) * sinf(y); return A * (c > 0 ? fabsf(sinf(x)) : fabsf(sinf(y))) * (.9f + .1f * sr_noise(u * 900, v * 900, 3)); }
    case SR_DENIM: { const float x = u * s, y = v * s, d = x + y * .5f, f = d - floorf(d); return A * (sinf(f * 3.14159265f) * (.8f + .2f * fabsf(sinf(y * 3.14159265f * 2)))); }
    case SR_LEATHER: sr_cell(p[0] * s, p[1] * s, p[2] * s, &a, &b); return A * sr_step(0, .30f, b - a) + A * .25f * sr_noise(p[0] * s * 4, p[1] * s * 4, p[2] * s * 4);
    case SR_STONE: { float h = 0, w = .5f, q = s; for (int i = 0; i < 5; i++) { h += w * sr_noise(p[0] * q, p[1] * q, p[2] * q); q *= 2.1f; w *= .5f; } return A * h + B * sr_noise(p[0] * 700, p[1] * 700, p[2] * 700); }
    default: return 0;
    }
}
/* ---- imagens ---- */
static int sr_open(const SiImg *i, Img *o) { char e[200]; memset(o, 0, sizeof *o); im_want_alpha = 1; const int ok = img_decode(i->p, i->n, o, 0, e, sizeof e); im_want_alpha = 0; return ok; }
static void sr_shut(Img *i) { free(i->rgb); free(i->alpha); memset(i, 0, sizeof *i); }
static void sr_be(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v; }
static void sr_chunk(CyBuf *o, const char *t, const uint8_t *d, size_t n) { uint8_t h[4]; sr_be(h, (uint32_t)n); cy_add(o, h, 4); const size_t a = o->n; cy_add(o, t, 4); if (n) cy_add(o, d, n); sr_be(h, cy_crc32(0, o->p + a, n + 4, 0xEDB88320u)); cy_add(o, h, 4); }
static void sr_png(CyBuf *o, const Img *im) {      /* RGB ou RGBA; por linha, o filtro de menor soma (nenhum, esquerda, cima, media, Paeth) */
    const int c = im->alpha ? 4 : 3, W = im->w, H = im->h; const size_t rb = (size_t)W * c; uint8_t *cur = xalloc(rb + 4, 1), *up = xalloc(rb + 4, 1), *t = xalloc(rb * 5, 1); CyBuf raw = {0};
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) { const size_t i = (size_t)y * W + x; memcpy(cur + 4 * 0 + (size_t)x * c, im->rgb + 3 * i, 3); if (c == 4) cur[(size_t)x * 4 + 3] = im->alpha[i]; }
        long s[5] = {0}; for (size_t i = 0; i < rb; i++) { const int a = i >= (size_t)c ? cur[i - c] : 0, b = up[i], d = i >= (size_t)c ? up[i - c] : 0, q = a + b - d, pa = abs(q - a), pb = abs(q - b), pc = abs(q - d), v[5] = {0, a, b, (a + b) / 2, pa <= pb && pa <= pc ? a : pb <= pc ? b : d}; for (int f = 0; f < 5; f++) { const uint8_t r = (uint8_t)(cur[i] - v[f]); t[f * rb + i] = r; s[f] += r < 128 ? r : 256 - r; } }
        int f = 0; for (int k = 1; k < 5; k++) if (s[k] < s[f]) f = k; cy_put(&raw, (uint8_t)f); cy_add(&raw, t + (size_t)f * rb, rb); uint8_t *z = up; up = cur; cur = z;
    }
    CyBuf z = {0}; cy_compress(&z, raw.p, raw.n, CYZ_ZLIB); uint8_t h[13]; sr_be(h, (uint32_t)W); sr_be(h + 4, (uint32_t)H); h[8] = 8; h[9] = c == 4 ? 6 : 2; h[10] = h[11] = h[12] = 0;
    cy_add(o, "\x89PNG\r\n\x1a\n", 8); sr_chunk(o, "IHDR", h, 13); sr_chunk(o, "IDAT", z.p, z.n); sr_chunk(o, "IEND", NULL, 0); cy_free(&z); cy_free(&raw); free(cur); free(up); free(t);
}
static int sr_fit(Img *im, int W, int H) {      /* outro tamanho, com a transparencia junto */
    if (im->w == W && im->h == H) return 1;
    if (im->alpha) { Img a = {im->w, im->h, xalloc((size_t)im->w * im->h, 3), NULL, 0, 0}; for (size_t i = 0; i < (size_t)im->w * im->h; i++) memset(a.rgb + 3 * i, im->alpha[i], 3); if (!vr_resize(&a, W, H)) { free(a.rgb); return 0; } free(im->alpha); im->alpha = xalloc((size_t)W * H, 1); for (size_t i = 0; i < (size_t)W * H; i++) im->alpha[i] = a.rgb[3 * i]; free(a.rgb); }
    return vr_resize(im, W, H);
}
/* imagens menores para as copias de distancia; I: copia propria do vetor, com os pixels novos */
static SiImg *sr_small(const SiModel *m, int side) {
    SiImg *I = xalloc((size_t)m->ni + 1, sizeof *I);
    for (int i = 0; i < m->ni; i++) {
        I[i] = m->I[i]; Img im; int big; if (sr_open(&m->I[i], &im) && (big = im.w > im.h ? im.w : im.h) > side) { const int w = im.w * side / big, h = im.h * side / big; CyBuf b = {0}; if (sr_fit(&im, w > 0 ? w : 1, h > 0 ? h : 1)) { sr_png(&b, &im); I[i].p = b.p; I[i].n = b.n; snprintf(I[i].mime, sizeof I[i].mime, "image/png"); sr_shut(&im); continue; } }
        sr_shut(&im); I[i].p = xalloc(m->I[i].n + 1, 1); memcpy(I[i].p, m->I[i].p, m->I[i].n);
    }
    return I;
}
/* ---- assar ---- */
typedef struct { const SiModel *m; const SrKind *k; int mat, S, y0, y1; float *h, *su, *sv; float mu, lines; } SrJob;
static void *sr_bake_run(void *q) {
    SrJob *b = q; const SiModel *m = b->m; const int S = b->S;
    for (int t = 0; t < m->nt; t++) if (m->T[t].mat == b->mat) {
        const SiVx *v[3]; float U[3], V[3]; for (int i = 0; i < 3; i++) v[i] = &m->V[m->T[t].v[i]]; const float fu = floorf((v[0]->t[0] + v[1]->t[0] + v[2]->t[0]) / 3), fv = floorf((v[0]->t[1] + v[1]->t[1] + v[2]->t[1]) / 3); for (int i = 0; i < 3; i++) { U[i] = (v[i]->t[0] - fu) * (float)S; V[i] = (v[i]->t[1] - fv) * (float)S; }
        const float D = (U[1] - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (V[1] - V[0]); if (fabsf(D) < 1e-9f) continue;
        float pu[3], pv[3], lu = 0, lv = 0; for (int c = 0; c < 3; c++) { const float a = v[1]->p[c] - v[0]->p[c], e = v[2]->p[c] - v[0]->p[c]; pu[c] = (a * (V[2] - V[0]) - e * (V[1] - V[0])) / D; pv[c] = (e * (U[1] - U[0]) - a * (U[2] - U[0])) / D; lu += pu[c] * pu[c]; lv += pv[c] * pv[c]; }
        lu = sqrtf(lu) + 1e-9f; lv = sqrtf(lv) + 1e-9f; const float tex = lu > lv ? lu : lv, fade = b->k->kind == SR_SKIN ? 1 : SR_FADE(b->k->step);
        float lo = V[0], hi = V[0]; for (int i = 1; i < 3; i++) { if (V[i] < lo) lo = V[i]; if (V[i] > hi) hi = V[i]; } int y0 = (int)floorf(lo) - 1, y1 = (int)ceilf(hi) + 1; if (y0 < b->y0) y0 = b->y0; if (y1 > b->y1 - 1) y1 = b->y1 - 1;
        float ul = U[0], uh = U[0]; for (int i = 1; i < 3; i++) { if (U[i] < ul) ul = U[i]; if (U[i] > uh) uh = U[i]; } int x0 = (int)floorf(ul) - 1, x1 = (int)ceilf(uh) + 1; if (x0 < 0) x0 = 0; if (x1 > S - 1) x1 = S - 1;
        const float len = fabsf(U[1] - U[0]) + fabsf(U[2] - U[1]) + fabsf(U[0] - U[2]) + fabsf(V[1] - V[0]) + fabsf(V[2] - V[1]) + fabsf(V[0] - V[2]), pad = 1.5f * len / fabsf(D);      /* um texel e meio alem da borda: a emenda nao aparece no filtro */
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            const float X = (float)x + .5f, Y = (float)y + .5f, w1 = ((X - U[0]) * (V[2] - V[0]) - (U[2] - U[0]) * (Y - V[0])) / D, w2 = ((U[1] - U[0]) * (Y - V[0]) - (X - U[0]) * (V[1] - V[0])) / D, w0 = 1 - w1 - w2; const int in = w0 >= 0 && w1 >= 0 && w2 >= 0; const size_t i = (size_t)y * S + x;
            if (!in && (w0 < -pad || w1 < -pad || w2 < -pad || b->su[i] > 0)) continue;
            float p[3]; for (int c = 0; c < 3; c++) p[c] = v[0]->p[c] * w0 + v[1]->p[c] * w1 + v[2]->p[c] * w2;
            b->h[i] = fade > 0 ? fade * sr_height(b->k, p, (X / (float)S + fu) * b->mu, (Y / (float)S + fv) * b->mu, b->lines, tex) : 0; b->su[i] = lu; b->sv[i] = lv;
        }
    }
    return NULL;
}
/* soma o relevo ao mapa de normais do material. 1 = feito; 0 = nao da (why diz) */
static int sr_bake(SiModel *m, int mat, const SrKind *k, int S, double lines, char *why, size_t cap) {
    double area = 0, uva = 0, far_ = 0; long n = 0; for (int t = 0; t < m->nt; t++) if (m->T[t].mat == mat) { const SiVx *a = &m->V[m->T[t].v[0]], *b = &m->V[m->T[t].v[1]], *c = &m->V[m->T[t].v[2]]; area += si_len(si_tn(m, t)) / 2; uva += fabs((double)(b->t[0] - a->t[0]) * (c->t[1] - a->t[1]) - (double)(c->t[0] - a->t[0]) * (b->t[1] - a->t[1])) / 2; far_ = si_max(far_, si_max(fabs(b->t[0] - a->t[0]), fabs(b->t[1] - a->t[1]))); n++; }
    if (!n) { snprintf(why, cap, "no triangles"); return 0; } if (uva < 1e-6) { snprintf(why, cap, "it has no UV"); return 0; } if (uva > 1.6 || far_ > 1.01) { snprintf(why, cap, "its texture repeats over the surface"); return 0; }
    const double mu = sqrt(area / uva), texel = mu / S; if (k->wide / texel < 1.8) { snprintf(why, cap, "one texel covers %.1f mm, too coarse for %s", texel * 1000, k->name); return 0; }
    const size_t N = (size_t)S * S; float *h = xalloc(N, 4), *su = xalloc(N, 4), *sv = xalloc(N, 4); SrJob J[4]; pthread_t th[4];
    for (int i = 0; i < 4; i++) { J[i] = (SrJob){m, k, mat, S, S * i / 4, S * (i + 1) / 4, h, su, sv, (float)mu, (float)lines}; pthread_create(&th[i], NULL, sr_bake_run, &J[i]); } for (int i = 0; i < 4; i++) pthread_join(th[i], NULL);
    Img o; memset(&o, 0, sizeof o); SiMat *M = &m->M[mat]; if (M->tn >= 0 && sr_open(&m->I[M->tn], &o)) { free(o.alpha); o.alpha = NULL; if (!sr_fit(&o, S, S)) { free(o.rgb); o.rgb = NULL; } }
    if (!o.rgb) { o.w = o.h = S; o.rgb = xalloc(N, 3); for (size_t i = 0; i < N; i++) { o.rgb[3 * i] = o.rgb[3 * i + 1] = 128; o.rgb[3 * i + 2] = 255; } M->nscale = 1; }
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
        const size_t i = (size_t)y * S + x; if (!(su[i] > 0)) continue;
        const size_t l = x > 0 && su[i - 1] > 0 ? i - 1 : i, r = x < S - 1 && su[i + 1] > 0 ? i + 1 : i, u = y > 0 && su[i - S] > 0 ? i - S : i, d = y < S - 1 && su[i + S] > 0 ? i + S : i;
        const float dx = r > l ? (h[r] - h[l]) / ((float)(r - l) * su[i]) : 0, dy = d > u ? (h[d] - h[u]) / ((float)((d - u) / S) * sv[i]) : 0; const uint8_t *q = o.rgb + 3 * i; const float g = M->nscale > .05f ? 1 / M->nscale : 1;      /* o verde aponta para cima na imagem */
        float a[3] = {(float)q[0] / 127.5f - 1 - dx * g, (float)q[1] / 127.5f - 1 + dy * g, (float)q[2] / 127.5f - 1}; if (a[2] < .1f) a[2] = .1f; const float w = 1 / sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); for (int c = 0; c < 3; c++) o.rgb[3 * i + c] = (uint8_t)(si_clamp((a[c] * w + 1) * 127.5, 0, 255) + .5);
    }
    free(h); free(su); free(sv); CyBuf z = {0}; sr_png(&z, &o); sr_shut(&o); char nm[64]; snprintf(nm, sizeof nm, "%.50s_relief", M->name); M->tn = si_iadd(m, z.p, z.n, nm); snprintf(why, cap, "%s, %d px", k->name, S); return 1;
}
/* deslocamento de verdade: pedra. O que e menor que tres arestas fica so no mapa */
static int sr_displace(SiModel *m, int mat, const SrKind *k) {
    if (k->kind != SR_STONE) return 0;
    int np, *pid = si_posid(m, &np); double e = 0; long n = 0; char *on = xalloc((size_t)m->nv + 1, 1); SiV *N = xalloc((size_t)np + 1, sizeof *N);
    for (int t = 0; t < m->nt; t++) if (m->T[t].mat == mat) { const SiV f = si_tn(m, t); for (int c = 0; c < 3; c++) { const int a = m->T[t].v[c]; on[a] = 1; N[pid[a]] = si_add(N[pid[a]], f); e += si_len(si_sub(si_f3(m->V[a].p), si_f3(m->V[m->T[t].v[(c + 1) % 3]].p))); n++; } }
    e /= n ? (double)n : 1; for (int v = 0; v < m->nv; v++) if (on[v]) { const float *p = m->V[v].p; double h = 0, w = .02, L = .5; for (int i = 0; i < 6; i++, L /= 2, w /= 2) if (L > 3 * e) h += w * sr_noise((float)(p[0] / L), (float)(p[1] / L), (float)(p[2] / L)); si_put3(m->V[v].p, si_add(si_f3(p), si_mul(si_unit(N[pid[v]]), h))); }
    free(pid); free(on); free(N); return 1;
}
