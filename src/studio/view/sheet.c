/* ---------- estudio, ver: letras, linhas, esqueleto, PNG (parado e animado) e folha de vistas (docs/studio/view.md) ---------- */
static const uint8_t VW_FONT[95][5] = {      /* 5x7, uma coluna por byte, bit 0 em cima */
{0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0,8,7,3,0},{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{0x2A,0x1C,0x7F,0x1C,0x2A},{8,8,0x3E,8,8},{0,0x80,0x70,0x30,0},{8,8,8,8,8},{0,0,0x60,0x60,0},{0x20,0x10,8,4,2},
{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},{0x36,0x49,0x49,0x49,0x36},{0x46,0x49,0x49,0x29,0x1E},{0,0,0x14,0,0},{0,0x40,0x34,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x59,9,6},
{0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x41,0x51,0x73},{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x1C,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{3,1,0x7F,1,3},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x59,0x49,0x4D,0x43},{0,0x7F,0x41,0x41,0x41},{2,4,8,0x10,0x20},{0,0x41,0x41,0x41,0x7F},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40},
{0,3,7,8,0},{0x20,0x54,0x54,0x78,0x40},{0x7F,0x28,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x28},{0x38,0x44,0x44,0x28,0x7F},{0x38,0x54,0x54,0x54,0x18},{0,8,0x7E,9,2},{0x18,0xA4,0xA4,0x9C,0x78},{0x7F,8,4,4,0x78},{0,0x44,0x7D,0x40,0},{0x20,0x40,0x40,0x3D,0},{0x7F,0x10,0x28,0x44,0},{0,0x41,0x7F,0x40,0},{0x7C,4,0x78,4,0x78},{0x7C,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
{0xFC,0x18,0x24,0x24,0x18},{0x18,0x24,0x24,0x18,0xFC},{0x7C,8,4,4,8},{0x48,0x54,0x54,0x54,0x24},{4,4,0x3F,0x44,0x24},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},{0x44,0x28,0x10,0x28,0x44},{0x4C,0x90,0x90,0x90,0x7C},{0x44,0x64,0x54,0x4C,0x44},{0,8,0x36,0x41,0},{0,0,0x77,0,0},{0,0x41,0x36,8,0},{2,1,2,4,2} };

typedef struct { uint8_t *p; int w, h; } VwImg;
static void vw_put(VwImg *m, int x, int y, int r, int g, int b, float a) {
    if (x < 0 || y < 0 || x >= m->w || y >= m->h || a <= 0) return;
    uint8_t *q = m->p + ((size_t)y * m->w + x) * 3; if (a > 1) a = 1;
    q[0] = (uint8_t)((float)q[0] + ((float)r - q[0]) * a); q[1] = (uint8_t)((float)q[1] + ((float)g - q[1]) * a); q[2] = (uint8_t)((float)q[2] + ((float)b - q[2]) * a);
}
static void vw_text(VwImg *m, int x, int y, int k, const char *s, int maxw) {      /* branco com fundo escuro, letras de 6k x 9k */
    int n = 0; for (const char *c = s; *c; c++) if (((unsigned char)*c & 0xC0) != 0x80) n++;
    if (n * 6 * k > maxw) n = maxw / (6 * k);
    for (int j = -k; j < 8 * k; j++) for (int i = -k; i < n * 6 * k; i++) vw_put(m, x + i, y + j, 16, 18, 24, 0.72f);
    for (int c = 0; c < n; s++) {
        const unsigned char u = (unsigned char)*s; if ((u & 0xC0) == 0x80) continue;
        const uint8_t *f = VW_FONT[u >= 32 && u < 127 ? u - 32 : '?' - 32];
        for (int i = 0; i < 5; i++) for (int j = 0; j < 8; j++) if (f[i] >> j & 1) for (int a = 0; a < k * k; a++) vw_put(m, x + (c * 6 + i) * k + a % k, y + j * k + a / k, 245, 246, 250, 1);
        c++;
    }
}
static void vw_line(VwImg *m, float x0, float y0, float x1, float y1, float r, int R, int G, int B, const int *clip) {      /* segmento grosso, com a borda suave; clip: x, y, w, h */
    const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy + 1e-9f; float a = (x0 < x1 ? x0 : x1) - r - 1, b = (x0 > x1 ? x0 : x1) + r + 2, c = (y0 < y1 ? y0 : y1) - r - 1, d = (y0 > y1 ? y0 : y1) + r + 2;
    const int xa = (int)vw_clampf(a, (float)clip[0], (float)(clip[0] + clip[2])), xb = (int)vw_clampf(b, (float)clip[0], (float)(clip[0] + clip[2])), ya = (int)vw_clampf(c, (float)clip[1], (float)(clip[1] + clip[3])), yb = (int)vw_clampf(d, (float)clip[1], (float)(clip[1] + clip[3]));
    for (int y = ya; y < yb; y++) for (int x = xa; x < xb; x++) {
        const float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0, t = vw_clampf((px * dx + py * dy) / l2, 0, 1), ex = px - t * dx, ey = py - t * dy;
        vw_put(m, x, y, R, G, B, vw_clampf(r + 0.5f - sqrtf(ex * ex + ey * ey), 0, 1));
    }
}
static int vw_proj(const VwCam *c, VwV3 p, float *x, float *y) {
    const float *m = c->vp.m, w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15]; if (w < 1e-6f) return 0;
    *x = ((m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w * 0.5f + 0.5f) * (float)c->w; *y = (0.5f - (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w * 0.5f) * (float)c->h;
    return fabsf(*x) < 1e6f && fabsf(*y) < 1e6f;
}
static void vw_bones(VwImg *m, const VwScene *s, const VwGeo *g, const VwCam *c, int ox, int oy) {
    const int clip[4] = { ox, oy, c->w, c->h };
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < s->nnode; i++) {
        if (!s->node[i].is_joint) continue;
        const VwM4 *a = &g->world[i]; float x0, y0, x1, y1; if (!vw_proj(c, vw_v3(a->m[12], a->m[13], a->m[14]), &x0, &y0)) continue;
        if (pass) { vw_line(m, x0 + (float)ox, y0 + (float)oy, x0 + (float)ox, y0 + (float)oy, 2.2f, 255, 120, 20, clip); continue; }
        const int p = s->node[i].parent; if (p < 0 || !s->node[p].is_joint) continue;
        const VwM4 *b = &g->world[p]; if (vw_proj(c, vw_v3(b->m[12], b->m[13], b->m[14]), &x1, &y1)) vw_line(m, x0 + (float)ox, y0 + (float)oy, x1 + (float)ox, y1 + (float)oy, 0.9f, 255, 225, 40, clip);
    }
}

/* ======== PNG; com mais de um quadro, PNG animado (APNG): cor cheia, abre em qualquer navegador ======== */
static void vw_chunk(CyBuf *o, const char *type, const uint8_t *d, size_t n) {
    uint8_t b[4]; cy_w32be(b, (uint32_t)n); cy_add(o, b, 4); const size_t at = o->n; cy_add(o, type, 4); if (n) cy_add(o, d, n);
    cy_w32be(b, cy_crc32(0, o->p + at, o->n - at, 0xEDB88320u)); cy_add(o, b, 4);
}
static void vw_pack(CyBuf *z, const uint8_t *rgb, int w, int h) {      /* filtro por linha: o de menor soma entre nenhum, esquerda, cima e Paeth */
    const size_t R = (size_t)w * 3; uint8_t *raw = xalloc((R + 1) * (size_t)h, 1), *t = xalloc(R, 1), *zero = xalloc(R, 1);
    for (int y = 0; y < h; y++) {
        const uint8_t *c = rgb + (size_t)y * R, *u = y ? c - R : zero; uint8_t *o = raw + (size_t)y * (R + 1); long best = -1; static const int F[4] = {0, 1, 2, 4};
        for (int k = 0; k < 4; k++) {
            long sum = 0;
            for (size_t i = 0; i < R; i++) {
                const int a = i >= 3 ? c[i - 3] : 0, b = u[i], q = i >= 3 ? u[i - 3] : 0; int e = 0;
                if (k == 1) e = a; else if (k == 2) e = b; else if (k == 3) { const int p = a + b - q, pa = abs(p - a), pb = abs(p - b), pc = abs(p - q); e = pa <= pb && pa <= pc ? a : pb <= pc ? b : q; }
                t[i] = (uint8_t)(c[i] - e); sum += abs((int8_t)t[i]);
            }
            if (best < 0 || sum < best) { best = sum; o[0] = (uint8_t)F[k]; memcpy(o + 1, t, R); }
        }
    }
    cy_compress(z, raw, (R + 1) * (size_t)h, CYZ_ZLIB); free(raw); free(t); free(zero);
}
static int vw_save(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    const int ok = fwrite(p, 1, n, f) == n; return fclose(f) == 0 && ok;
}
static int vw_png(const char *path, uint8_t *const *fr, int nf, int w, int h, int ms) {
    CyBuf o = {0}; uint8_t b[26]; uint32_t seq = 0; cy_add(&o, "\x89PNG\r\n\x1a\n", 8);
    cy_w32be(b, (uint32_t)w); cy_w32be(b + 4, (uint32_t)h); memcpy(b + 8, "\x08\x02\0\0\0", 5); vw_chunk(&o, "IHDR", b, 13);
    if (nf > 1) { cy_w32be(b, (uint32_t)nf); cy_w32be(b + 4, 0); vw_chunk(&o, "acTL", b, 8); }
    for (int i = 0; i < nf; i++) {
        if (nf > 1) { cy_w32be(b, seq++); cy_w32be(b + 4, (uint32_t)w); cy_w32be(b + 8, (uint32_t)h); memset(b + 12, 0, 14); b[20] = (uint8_t)(ms >> 8); b[21] = (uint8_t)ms; b[22] = 1000 >> 8; b[23] = 1000 & 255; vw_chunk(&o, "fcTL", b, 26); }
        CyBuf z = {0}; if (i) { cy_w32be(b, seq++); cy_add(&z, b, 4); }
        vw_pack(&z, fr[i], w, h); vw_chunk(&o, i ? "fdAT" : "IDAT", z.p, z.n); cy_free(&z);
    }
    vw_chunk(&o, "IEND", NULL, 0); const int ok = vw_save(path, o.p, o.n); cy_free(&o);
    return ok;
}
