/* ---------- compute: deflate, zlib e gzip (RFC 1951, 1950, 1952) ----------
 * A leitura usa o inflate de vision/png.c, com a saida crescendo ate um teto (contra bombas de compressao). A escrita procura repeticoes
 * numa janela de 32 KB por encadeamento de hash, com espera de uma posicao, e escolhe por bloco o menor entre guardado, fixo e dinamico. */
#define CY_INFLATE_MAX ((size_t)1 << 30)
typedef struct { CyBuf *o; uint64_t acc; int nb; } CyBits;
static void cy_bw(CyBits *w, unsigned v, int k) {
    w->acc |= (uint64_t)v << w->nb; w->nb += k;
    while (w->nb >= 8) { cy_put(w->o, w->acc & 255); w->acc >>= 8; w->nb -= 8; }
}
static void cy_bflush(CyBits *w) { if (w->nb) { cy_put(w->o, w->acc & 255); w->acc = 0; w->nb = 0; } }
static const uint16_t CY_LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t CY_LE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t CY_DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t CY_DE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
static int cy_lsym(int len) { int s = 28; while (CY_LB[s] > len) s--; return s; }
static int cy_dsym(int d) { int s = 29; while (CY_DB[s] > d) s--; return s; }

typedef struct { uint32_t f; int s; } CyFq;
static int cy_fq_cmp(const void *a, const void *b) { const CyFq *x = a, *y = b; return x->f != y->f ? (x->f < y->f ? -1 : 1) : x->s - y->s; }
/* tamanhos de Huffman com teto: arvore por duas filas e depois conserto da desigualdade de Kraft. Sempre pelo menos dois codigos */
static void cy_hlen(const uint32_t *freq, int n, int max, uint8_t *len) {
    CyFq q[288]; int m = 0;
    memset(len, 0, (size_t)n);
    for (int i = 0; i < n; i++) if (freq[i]) { q[m].f = freq[i]; q[m++].s = i; }
    for (int i = 0; m < 2; i++) if (!freq[i]) { q[m].f = 1; q[m++].s = i; }
    qsort(q, (size_t)m, sizeof q[0], cy_fq_cmp);
    uint32_t w[576]; int par[576], dep[576], a = 0, b = m;
    for (int i = 0; i < m; i++) w[i] = q[i].f;
    for (int k = m; k < 2 * m - 1; k++) {
        w[k] = 0;
        for (int j = 0; j < 2; j++) { const int t = a < m && (b >= k || w[a] <= w[b]) ? a++ : b++; w[k] += w[t]; par[t] = k; }
    }
    int cnt[64] = {0};
    dep[2 * m - 2] = 0;
    for (int k = 2 * m - 3; k >= 0; k--) { dep[k] = dep[par[k]] + 1; if (k < m) cnt[dep[k] > max ? max : dep[k]]++; }
    long kr = 0; for (int l = 1; l <= max; l++) kr += (long)cnt[l] << (max - l);
    while (kr > 1L << max) {      /* desce um codigo mais curto e junta com um do teto: cada volta tira 1 */
        int l = max - 1; while (!cnt[l]) l--;
        cnt[l]--; cnt[l + 1] += 2; cnt[max]--; kr--;
    }
    int i = 0; for (int l = max; l > 0; l--) for (int c = cnt[l]; c > 0; c--) len[q[i++].s] = (uint8_t)l;      /* os raros levam os longos */
}
static void cy_hcode(const uint8_t *len, int n, uint16_t *code) {      /* codigos canonicos ja com os bits invertidos */
    int cnt[16] = {0}; unsigned nx[16] = {0}, c = 0;
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    cnt[0] = 0;
    for (int l = 1; l < 16; l++) { c = (c + (unsigned)cnt[l - 1]) << 1; nx[l] = c; }
    for (int i = 0; i < n; i++) if (len[i]) { unsigned v = nx[len[i]]++, r = 0; for (int b = 0; b < len[i]; b++) r |= (v >> b & 1) << (len[i] - 1 - b); code[i] = (uint16_t)r; }
}
/* um bloco: tk = simbolos (literal, ou tamanho << 16 | distancia com o bit 31), raw = os bytes que ele cobre */
static void cy_block(CyBits *w, const uint32_t *tk, size_t nt, const uint8_t *raw, size_t nr, int last) {
    uint32_t fl[288] = {0}, fd[32] = {0}, fc[19] = {0};
    uint8_t ll[288], ld[32], lc[19]; uint16_t cl[288], cd[32], cc[19];
    long extra = 0;
    for (size_t i = 0; i < nt; i++) {
        if (!(tk[i] >> 31)) { fl[tk[i]]++; continue; }
        const int a = cy_lsym((int)(tk[i] >> 16 & 0x7FFF)), b = cy_dsym((int)(tk[i] & 0xFFFF)); fl[257 + a]++; fd[b]++; extra += CY_LE[a] + CY_DE[b];
    }
    fl[256] = 1;
    cy_hlen(fl, 286, 15, ll); cy_hlen(fd, 30, 15, ld);
    int nl = 286, nd = 30; while (nl > 257 && !ll[nl - 1]) nl--;
    while (nd > 1 && !ld[nd - 1]) nd--;
    uint8_t all[320], rs[320], rx[320]; int na = 0, nrs = 0;
    for (int i = 0; i < nl; i++) all[na++] = ll[i];
    for (int i = 0; i < nd; i++) all[na++] = ld[i];
    for (int i = 0; i < na; ) {      /* tamanhos por repeticao */
        int r = 1; while (i + r < na && all[i + r] == all[i]) r++;
        if (!all[i] && r >= 3) { if (r > 138) r = 138; rs[nrs] = r > 10 ? 18 : 17; rx[nrs++] = (uint8_t)(r > 10 ? r - 11 : r - 3); }
        else if (all[i] && r >= 4) { if (r > 7) r = 7; rs[nrs] = all[i]; rx[nrs++] = 0; rs[nrs] = 16; rx[nrs++] = (uint8_t)(r - 4); }
        else { r = 1; rs[nrs] = all[i]; rx[nrs++] = 0; }
        i += r;
    }
    for (int i = 0; i < nrs; i++) fc[rs[i]]++;
    cy_hlen(fc, 19, 7, lc);
    static const uint8_t ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    int nc = 19; while (nc > 4 && !lc[ord[nc - 1]]) nc--;
    long dyn = 14 + 3 * nc + extra, fix = extra;
    for (int i = 0; i < 19; i++) dyn += (long)fc[i] * (lc[i] + (i == 16 ? 2 : i == 17 ? 3 : i == 18 ? 7 : 0));
    for (int i = 0; i < 286; i++) { dyn += (long)fl[i] * ll[i]; fix += (long)fl[i] * (i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8); }
    for (int i = 0; i < 30; i++) { dyn += (long)fd[i] * ld[i]; fix += (long)fd[i] * 5; }
    const long sto = (long)nr * 8 + (long)(nr / 65535 + 1) * 40;
    if (sto < dyn && sto < fix) {
        size_t i = 0;
        do {
            const size_t k = nr - i > 65535 ? 65535 : nr - i;
            cy_bw(w, last && i + k == nr, 3); cy_bflush(w);
            cy_bw(w, (unsigned)k, 16); cy_bw(w, (unsigned)k ^ 0xFFFF, 16); cy_add(w->o, raw + i, k); i += k;
        } while (i < nr);
        return;
    }
    cy_bw(w, (unsigned)last, 1);
    if (fix <= dyn) {
        cy_bw(w, 1, 2);
        for (int i = 0; i < 288; i++) ll[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        memset(ld, 5, 32); cy_hcode(ll, 288, cl); cy_hcode(ld, 32, cd);
    } else {
        cy_bw(w, 2, 2); cy_bw(w, (unsigned)nl - 257, 5); cy_bw(w, (unsigned)nd - 1, 5); cy_bw(w, (unsigned)nc - 4, 4);
        for (int i = 0; i < nc; i++) cy_bw(w, lc[ord[i]], 3);
        cy_hcode(lc, 19, cc); cy_hcode(ll, 286, cl); cy_hcode(ld, 30, cd);
        for (int i = 0; i < nrs; i++) { cy_bw(w, cc[rs[i]], lc[rs[i]]); if (rs[i] >= 16) cy_bw(w, rx[i], rs[i] == 16 ? 2 : rs[i] == 17 ? 3 : 7); }
    }
    for (size_t i = 0; i < nt; i++) {
        if (!(tk[i] >> 31)) { cy_bw(w, cl[tk[i]], ll[tk[i]]); continue; }
        const int len = (int)(tk[i] >> 16 & 0x7FFF), d = (int)(tk[i] & 0xFFFF), a = cy_lsym(len), b = cy_dsym(d);
        cy_bw(w, cl[257 + a], ll[257 + a]); cy_bw(w, (unsigned)(len - CY_LB[a]), CY_LE[a]);
        cy_bw(w, cd[b], ld[b]); cy_bw(w, (unsigned)(d - CY_DB[b]), CY_DE[b]);
    }
    cy_bw(w, cl[256], ll[256]);
}
#define CY_TOKS 32768
static uint32_t cy_h3(const uint8_t *p) { return ((uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]) * 2654435761u >> 17; }
static int cy_match(const uint8_t *p, size_t n, size_t i, const int64_t *head, const int64_t *prev, int *dist) {
    int best = 0; const int lim = n - i < 258 ? (int)(n - i) : 258;
    if (lim < 3) return 0;
    int64_t j = head[cy_h3(p + i)];
    for (int c = 0; c < 128 && j >= 0 && (int64_t)i - j <= 32768; c++, j = prev[j & 32767]) {
        if (best && p[(size_t)j + (size_t)best] != p[i + (size_t)best]) continue;
        int l = 0; while (l < lim && p[(size_t)j + (size_t)l] == p[i + (size_t)l]) l++;
        if (l > best) { best = l; *dist = (int)((int64_t)i - j); if (l == lim) break; }
    }
    return best >= 3 ? best : 0;
}
static void cy_deflate(CyBuf *o, const uint8_t *p, size_t n) {
    int64_t *head = malloc(32768 * 8), *prev = malloc(32768 * 8); uint32_t *tk = malloc(CY_TOKS * 4);
    if (!head || !prev || !tk) die("sem memoria");
    for (int i = 0; i < 32768; i++) head[i] = prev[i] = -1;
    CyBits w = { o, 0, 0 }; size_t nt = 0, start = 0, i = 0;
#define CY_INS(k) do { if ((k) + 3 <= n) { const uint32_t h_ = cy_h3(p + (k)); prev[(k) & 32767] = head[h_]; head[h_] = (int64_t)(k); } } while (0)
    int pl = 0, pd = 0;      /* repeticao ja achada para a posicao i */
    while (i < n) {
        int d = pd, l = pl ? pl : cy_match(p, n, i, head, prev, &d); pl = 0;
        CY_INS(i);
        if (l && l < 64 && i + 1 < n) { int d2 = 0; const int l2 = cy_match(p, n, i + 1, head, prev, &d2); if (l2 > l) { l = 0; pl = l2; pd = d2; } }
        if (l) { tk[nt++] = 1u << 31 | (uint32_t)l << 16 | (uint32_t)(d & 0xFFFF); for (int k = 1; k < l; k++) CY_INS(i + (size_t)k); i += (size_t)l; }
        else tk[nt++] = p[i++];
        if (nt == CY_TOKS) { cy_block(&w, tk, nt, p + start, i - start, i == n); if (i == n) { start = n + 1; } else start = i; nt = 0; }
    }
#undef CY_INS
    if (start <= n) cy_block(&w, tk, nt, p + start, n - start, 1);
    cy_bflush(&w);
    free(head); free(prev); cy_wipe(tk, CY_TOKS * 4); free(tk);
}
/* descomprime um fluxo deflate cru; *used = bytes de entrada consumidos */
static int cy_inflate(CyBuf *o, const uint8_t *p, size_t n, size_t *used) {
    Infl z = { p, p + n, 0, 0, 0, NULL, 0, 0, CY_INFLATE_MAX };
    const int ok = inf_blocks(&z), left = z.n / 8 - z.over;
    const int good = ok && left >= 0;      /* left < 0: usou bits depois do fim, texto cortado */
    if (good) { cy_add(o, z.out, z.pos); *used = (size_t)(z.p - p) - (size_t)left; }
    if (z.out) { cy_wipe(z.out, z.cap); free(z.out); }
    return good;
}
static uint32_t cy_adler(uint32_t s, const uint8_t *p, size_t n) {
    uint32_t a = s & 0xFFFF, b = s >> 16;
    while (n) { const size_t k = n < 5552 ? n : 5552; for (size_t i = 0; i < k; i++) { a += p[i]; b += a; } a %= 65521; b %= 65521; p += k; n -= k; }
    return b << 16 | a;
}
/* CRC refletido: poly 0xEDB88320 (zip, PNG) ou 0x82F63B78 (Castagnoli) */
static uint32_t cy_crc32(uint32_t crc, const uint8_t *p, size_t n, uint32_t poly) {
    static uint32_t t[2][256]; uint32_t *T = t[poly != 0xEDB88320u];
    if (!T[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? poly ^ c >> 1 : c >> 1; T[i] = c; }
    crc = ~crc; for (size_t i = 0; i < n; i++) crc = T[(crc ^ p[i]) & 255] ^ crc >> 8;
    return ~crc;
}
static uint16_t cy_crc16(uint16_t c, const uint8_t *p, size_t n) {      /* CCITT-FALSE: 0x1021, inicio 0xFFFF */
    for (size_t i = 0; i < n; i++) { c ^= (uint16_t)(p[i] << 8); for (int k = 0; k < 8; k++) c = (uint16_t)(c & 0x8000 ? c << 1 ^ 0x1021 : c << 1); }
    return c;
}
enum { CYZ_RAW, CYZ_ZLIB, CYZ_GZIP };
static void cy_compress(CyBuf *o, const uint8_t *p, size_t n, int fmt) {
    uint8_t b[4];
    if (fmt == CYZ_ZLIB) cy_add(o, "\x78\x9c", 2);
    if (fmt == CYZ_GZIP) cy_add(o, "\x1f\x8b\x08\0\0\0\0\0\0\xff", 10);
    cy_deflate(o, p, n);
    if (fmt == CYZ_ZLIB) { cy_w32be(b, cy_adler(1, p, n)); cy_add(o, b, 4); }
    if (fmt == CYZ_GZIP) { cy_w32le(b, cy_crc32(0, p, n, 0xEDB88320u)); cy_add(o, b, 4); cy_w32le(b, (uint32_t)n); cy_add(o, b, 4); }
}
static const char *cy_decompress(CyBuf *o, const uint8_t *p, size_t n, int fmt) {      /* NULL = certo, senao o que houve */
    static const char bad[] = "the compressed data is damaged, incomplete or larger than 1 GiB";
    size_t u;
    if (fmt == CYZ_RAW) return !cy_inflate(o, p, n, &u) ? bad : u != n ? "there is data after the end of the stream" : NULL;
    if (fmt == CYZ_ZLIB) {
        if (n < 6 || (p[0] & 15) != 8 || p[0] >> 4 > 7 || (p[0] << 8 | p[1]) % 31) return "not a zlib stream";
        if (p[1] & 32) return "a zlib stream with a preset dictionary is not supported";
        if (!cy_inflate(o, p + 2, n - 2, &u) || n - 2 - u < 4) return bad;
        if (cy_r32be(p + 2 + u) != cy_adler(1, o->p ? o->p : p, o->n)) return "Adler-32 does not match: the data is damaged";
        return n - 2 - u != 4 ? "there is data after the end of the stream" : NULL;
    }
    if (n < 18 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) return "not a gzip file";
    while (n) {      /* um gzip pode ter varios membros em sequencia */
        if (n < 18 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8 || p[3] & 0xE0) return "there is data after the end of the gzip member that is not gzip";
        const int fl = p[3]; size_t i = 10;
        if (fl & 4) i += 2u + p[10] + ((size_t)p[11] << 8);
        for (int k = 8; k <= 16; k *= 2) if (fl & k) { while (i < n && p[i]) i++; i++; }
        if (fl & 2) i += 2;
        const size_t s = o->n;
        if (i >= n || !cy_inflate(o, p + i, n - i, &u) || n - i - u < 8 || o->n > CY_INFLATE_MAX) return bad;
        i += u;
        if (cy_r32le(p + i) != cy_crc32(0, o->p ? o->p + s : p, o->n - s, 0xEDB88320u) || cy_r32le(p + i + 4) != (uint32_t)(o->n - s)) return "CRC-32 or size does not match: the data is damaged";
        p += i + 8; n -= i + 8;
    }
    return NULL;
}
