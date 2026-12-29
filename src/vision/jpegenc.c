/* ---------- JPEG sequencial, 8 bits, 4:4:4: gravar uma imagem RGB na memoria (previas que vao pela rede: src/agent/mcp_work.c) ----------
 * Uma tabela de Huffman so (a de luminancia do anexo K) para as tres componentes: arquivo um pouco maior, codigo pela metade. */
typedef struct { uint8_t *p; size_t n, cap; uint32_t acc; int nb; } JeOut;
static void je_byte(JeOut *o, int v) { if (o->n == o->cap) { o->cap = o->cap ? o->cap * 2 : 65536; o->p = realloc(o->p, o->cap); if (!o->p) die("sem memoria"); } o->p[o->n++] = (uint8_t)v; }
static void je_word(JeOut *o, int v) { je_byte(o, v >> 8); je_byte(o, v & 255); }
static void je_bits(JeOut *o, unsigned code, int len) {
    o->acc = (o->acc << len) | code; o->nb += len;      /* nb nunca passa de 7 + 16 */
    while (o->nb >= 8) { const int b = (int)(o->acc >> (o->nb - 8)) & 255; je_byte(o, b); if (b == 255) je_byte(o, 0); o->nb -= 8; }
}
static const uint8_t JE_QL[64] = {16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99};
static const uint8_t JE_QC[64] = {17,18,24,47,99,99,99,99,18,21,26,66,99,99,99,99,24,26,56,99,99,99,99,99,47,66,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99,99};
static const uint8_t JE_DCN[16] = {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0}, JE_DCV[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const uint8_t JE_ACN[16] = {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d};
static const uint8_t JE_ACV[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa};
typedef struct { uint16_t code[256]; uint8_t len[256]; } JeHuff;
static void je_huff(JeHuff *h, const uint8_t *cnt, const uint8_t *val) { int c = 0, k = 0; memset(h, 0, sizeof *h); for (int l = 1; l <= 16; l++, c <<= 1) for (int i = 0; i < cnt[l - 1]; i++, k++) { h->code[val[k]] = (uint16_t)c++; h->len[val[k]] = (uint8_t)l; } }
static void je_dht(JeOut *o, int cls, const uint8_t *cnt, const uint8_t *val, int n) { je_word(o, 0xFFC4); je_word(o, 19 + n); je_byte(o, cls << 4); for (int i = 0; i < 16; i++) je_byte(o, cnt[i]); for (int i = 0; i < n; i++) je_byte(o, val[i]); }
static int je_size(int v) { int n = 0; for (v = abs(v); v; v >>= 1) n++; return n; }
static void je_coef(JeOut *o, const JeHuff *h, int run, int v) { const int s = je_size(v), sym = run << 4 | s; je_bits(o, h->code[sym], h->len[sym]); if (s) je_bits(o, (unsigned)(v < 0 ? v + (1 << s) - 1 : v), s); }
/* devolve os bytes (free de quem chama) e o tamanho em *n; q de 1 a 100 */
static uint8_t *jpeg_encode(const uint8_t *rgb, int w, int h, int q, size_t *n) {
    JeOut o = {0}; JeHuff dc, ac; uint8_t qt[2][64]; float cs[8][8]; int pred[3] = {0, 0, 0};
    const int sc = q < 50 ? 5000 / (q < 1 ? 1 : q) : 200 - 2 * (q > 100 ? 100 : q);
    for (int i = 0; i < 64; i++) for (int t = 0; t < 2; t++) { const int v = ((t ? JE_QC : JE_QL)[i] * sc + 50) / 100; qt[t][i] = (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v); }
    for (int u = 0; u < 8; u++) for (int x = 0; x < 8; x++) cs[u][x] = (float)(cos((2 * x + 1) * u * 3.14159265358979 / 16) * (u ? 0.5 : 0.35355339059327));
    je_huff(&dc, JE_DCN, JE_DCV); je_huff(&ac, JE_ACN, JE_ACV);
    je_word(&o, 0xFFD8);
    je_word(&o, 0xFFE0); je_word(&o, 16); for (int i = 0; i < 14; i++) je_byte(&o, "JFIF\0\1\1\0\0\1\0\1\0\0"[i]);
    for (int t = 0; t < 2; t++) { je_word(&o, 0xFFDB); je_word(&o, 67); je_byte(&o, t); for (int i = 0; i < 64; i++) je_byte(&o, qt[t][J_ZZ[i]]); }
    je_word(&o, 0xFFC0); je_word(&o, 17); je_byte(&o, 8); je_word(&o, h); je_word(&o, w); je_byte(&o, 3); for (int c = 0; c < 3; c++) { je_byte(&o, c + 1); je_byte(&o, 0x11); je_byte(&o, c > 0); }
    je_dht(&o, 0, JE_DCN, JE_DCV, 12); je_dht(&o, 1, JE_ACN, JE_ACV, 162);
    je_word(&o, 0xFFDA); je_word(&o, 12); je_byte(&o, 3); for (int c = 0; c < 3; c++) { je_byte(&o, c + 1); je_byte(&o, 0); } je_byte(&o, 0); je_byte(&o, 63); je_byte(&o, 0);
    for (int by = 0; by < h; by += 8) for (int bx = 0; bx < w; bx += 8) {
        float px[3][64];
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {      /* fora da imagem repete a borda */
            const uint8_t *s = rgb + 3 * ((size_t)(by + y < h ? by + y : h - 1) * (size_t)w + (size_t)(bx + x < w ? bx + x : w - 1)); const float r = s[0], g = s[1], b = s[2];
            px[0][y * 8 + x] = 0.299f * r + 0.587f * g + 0.114f * b - 128; px[1][y * 8 + x] = -0.168736f * r - 0.331264f * g + 0.5f * b; px[2][y * 8 + x] = 0.5f * r - 0.418688f * g - 0.081312f * b;
        }
        for (int c = 0; c < 3; c++) {
            float t[64]; int z[64], run = 0;
            for (int y = 0; y < 8; y++) for (int u = 0; u < 8; u++) { float a = 0; for (int x = 0; x < 8; x++) a += cs[u][x] * px[c][y * 8 + x]; t[y * 8 + u] = a; }
            for (int v = 0; v < 8; v++) for (int u = 0; u < 8; u++) { float a = 0; for (int y = 0; y < 8; y++) a += cs[v][y] * t[y * 8 + u]; z[v * 8 + u] = (int)lrintf(a / qt[c > 0][v * 8 + u]); }
            je_coef(&o, &dc, 0, z[0] - pred[c]); pred[c] = z[0];
            for (int i = 1; i < 64; i++) {
                const int v = z[J_ZZ[i]]; if (!v) { run++; continue; }
                for (; run > 15; run -= 16) je_bits(&o, ac.code[0xF0], ac.len[0xF0]);
                je_coef(&o, &ac, run, v < -1023 ? -1023 : v > 1023 ? 1023 : v); run = 0;
            }
            if (run) je_bits(&o, ac.code[0], ac.len[0]);
        }
    }
    if (o.nb) je_bits(&o, (1u << (8 - o.nb)) - 1, 8 - o.nb);
    je_word(&o, 0xFFD9); *n = o.n; return o.p;
}
