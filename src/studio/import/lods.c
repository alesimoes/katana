/* ---------- studio/import/lods.c: copias para distancia de um modelo pronto, e as imagens menores delas ----------
 * As copias saem sempre do arquivo final: a mesma cabeca, as mesmas maos e o mesmo esqueleto (nomes, ordem e pose de descanso), com menos triangulos.
 * Nao levam animacao: o jogo troca so a malha, e o esqueleto do arquivo inteiro continua a mover. */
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
/* pele de mao, nuca e punho vem com tres vertices so de cada triangulo, e a reducao nao consegue juntar nada nelas: os do mesmo lugar, material e UV, com a normal
 * para o mesmo lado, viram um so, com a normal media */
static void si_weld(SiModel *m) {
    int np, *pid = si_posid(m, &np), *hd = xalloc((size_t)np + 1, sizeof *hd), *nx = xalloc((size_t)m->nv + 1, sizeof *nx), *to = xalloc((size_t)m->nv + 1, sizeof *to), *mat = xalloc((size_t)m->nv + 1, sizeof *mat); SiV *s = xalloc((size_t)m->nv + 1, sizeof *s);
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) mat[m->T[t].v[c]] = 1 + m->T[t].mat;
    for (int i = 0; i < m->nv; i++) {
        const SiVx *v = &m->V[i]; int at = -1; to[i] = i; if (!mat[i]) continue;
        for (int q = hd[pid[i]]; q && at < 0; q = nx[q - 1]) { const SiVx *u = &m->V[q - 1]; if (mat[q - 1] == mat[i] && u->mid == v->mid && fabsf(u->t[0] - v->t[0]) < 1e-5f && fabsf(u->t[1] - v->t[1]) < 1e-5f && si_dot(si_f3(u->n), si_f3(v->n)) > 0.5) at = q - 1; }
        if (at >= 0) { to[i] = at; s[at] = si_add(s[at], si_f3(v->n)); } else { s[i] = si_f3(v->n); nx[i] = hd[pid[i]]; hd[pid[i]] = i + 1; }
    }
    for (int i = 0; i < m->nv; i++) if (to[i] == i && si_len(s[i]) > 0) si_put3(m->V[i].n, si_unit(s[i]));
    for (int t = 0; t < m->nt; t++) for (int c = 0; c < 3; c++) m->T[t].v[c] = to[m->T[t].v[c]];
    free(pid); free(hd); free(nx); free(to); free(mat); free(s); si_compact(m);
}
/* base_lod1.glb a base_lodN.glb a partir do arquivo `in`; ex: os extras da raiz. Uma copia que nao reduz nao e escrita, e a de uma vez anterior sai. Devolve quantas, ou -1 */
__attribute__((unused)) static int si_lods(const char *in, const char *base, int n, const char *ex, SiRep *rep) {
    static const double PART[5] = {0.4, 0.12, 0.04, 0.016, 0.006}; SiModel m; if (!si_load(in, &m)) return -1; const char *b = strrchr(base, '/'); b = b ? b + 1 : base; int big = 0, put = 0; long prev = m.nt; char p[1500];
    for (int i = 0; i < m.ni; i++) { Img im; if (sr_open(&m.I[i], &im)) big = (int)si_max(big, si_max(im.w, im.h)); sr_shut(&im); } int side = big;
    for (int l = 1; l <= 5; l++) {
        snprintf(p, sizeof p, "%s_lod%d.glb", base, l); if (l > n || put < 0 || put != l - 1) { remove(p); continue; }
        SiModel c = si_copy(&m); c.note[0] = 0; c.nc = 0; side = side > 512 ? side / 2 : side; si_clean(&c, 0); si_weld(&c); si_simplify(&c, (int)(m.nt * PART[l - 1]));
        if (c.nt > 0.85 * prev) { remove(p); si_rep(rep, 0, "level of detail %d was not written: the mesh does not reduce below %d triangles", l, c.nt); si_copyfree(&c); continue; }
        prev = c.nt; c.I = sr_small(&m, side); const int ok = si_glb_write(&c, b, ex ? ex : "{}", p); for (int i = 0; i < m.ni; i++) free(c.I[i].p); free(c.I); si_rep(rep, 0, "level of detail %d: %d triangles of %d, %d bones, images of %d px at most, %s", l, c.nt, m.nt, c.nb, side, p); si_copyfree(&c); put = ok ? put + 1 : -1;
    }
    si_free(&m); return put;
}
