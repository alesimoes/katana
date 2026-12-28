/* ---------- vision/rgba.c: PNG com alfa, ler e gravar (sprites dos jogos, logo sobre a imagem gerada) ---------- */
static uint32_t png_crc(uint32_t c, const uint8_t *p, size_t n) {
    static uint32_t tab[256]; static int init;
    if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; tab[i] = v; } init = 1; }
    c = ~c;
    for (size_t i = 0; i < n; i++) c = tab[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}
static void png_be32(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v; }
static void png_chunk(FILE *f, const char *type, const uint8_t *d, size_t n) {
    uint8_t h[8]; png_be32(h, (uint32_t)n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(d, 1, n, f);
    uint32_t c = png_crc(0, (const uint8_t *)type, 4); if (n) c = png_crc(c, d, n);      /* a CRC e do tipo mais os dados */
    uint8_t cb[4]; png_be32(cb, c); fwrite(cb, 1, 4, f);
}

typedef struct { int w, h; uint8_t *rgba; } RgbaImg;

static int rgba_load(const char *path, RgbaImg *o) {
    int64_t sz = 0; const uint8_t *b = map_file(path, &sz);
    if (!b) { fprintf(stderr, "image: nao consegui abrir %s\n", path); return 0; }
    Img im; char err[200] = ""; memset(&im, 0, sizeof im);
    im_want_alpha = 1;
    const int ok = img_decode(b, (size_t)sz, &im, 0, err, sizeof err);
    im_want_alpha = 0;
    if (!ok) { fprintf(stderr, "image: %s: %s\n", path, err); return 0; }
    o->w = im.w; o->h = im.h; o->rgba = xalloc((size_t)im.w * im.h, 4);
    for (size_t i = 0; i < (size_t)im.w * im.h; i++) { memcpy(o->rgba + 4 * i, im.rgb + 3 * i, 3); o->rgba[4 * i + 3] = im.alpha ? im.alpha[i] : 255; }
    free(im.rgb); free(im.alpha);
    return 1;
}

static int rgba_png_write(const char *path, const uint8_t *rgba, int w, int h) {
    const size_t rowb = (size_t)w * 4 + 1, rawn = rowb * (size_t)h;
    uint8_t *raw = xalloc(rawn, 1);
    for (int y = 0; y < h; y++) { raw[(size_t)y * rowb] = 0; memcpy(raw + (size_t)y * rowb + 1, rgba + (size_t)y * w * 4, (size_t)w * 4); }
    const size_t nblk = (rawn + 65534) / 65535, zn = 2 + rawn + nblk * 5 + 4;
    uint8_t *z = xalloc(zn, 1); size_t o = 0;
    z[o++] = 0x78; z[o++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < rawn; i++) { a = (a + raw[i]) % 65521u; b = (b + a) % 65521u; }
    for (size_t p = 0; p < rawn; p += 65535) {
        const size_t l = rawn - p < 65535 ? rawn - p : 65535;
        z[o++] = p + l >= rawn ? 1 : 0; z[o++] = (uint8_t)l; z[o++] = (uint8_t)(l >> 8); z[o++] = (uint8_t)~l; z[o++] = (uint8_t)(~l >> 8);
        memcpy(z + o, raw + p, l); o += l;
    }
    png_be32(z + o, (b << 16) | a); o += 4;
    FILE *f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return 0; }
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13]; png_be32(ihdr, (uint32_t)w); png_be32(ihdr + 4, (uint32_t)h); ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(f, "IHDR", ihdr, 13); png_chunk(f, "IDAT", z, o); png_chunk(f, "IEND", NULL, 0);
    const int ok = fclose(f) == 0;
    free(raw); free(z);
    return ok;
}
