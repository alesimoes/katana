/* ---------- compute: codificacoes de texto ----------
 * hex, base32 (RFC 4648 e a variante hex), base58 (e base58check), base64 (e a variante de URL), base85 (ascii85 e a de 85 letras da
 * RFC 1924), porcentagem de URL, punycode (RFC 3492) e nomes de dominio, UTF-8 e UTF-16. A leitura ignora espacos e quebras de linha e
 * aceita base32/base64 sem o preenchimento; um caractere fora do alfabeto e erro. */
static int cy_ws(int c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
static int cy_hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static void cy_hex_enc(CyBuf *o, const uint8_t *p, size_t n) { static const char H[] = "0123456789abcdef"; for (size_t i = 0; i < n; i++) { cy_put(o, (uint8_t)H[p[i] >> 4]); cy_put(o, (uint8_t)H[p[i] & 15]); } }
static int cy_hex_dec(CyBuf *o, const uint8_t *p, size_t n) {
    int hi = -1;
    if (n >= 2 && p[0] == '0' && (p[1] | 32) == 'x') { p += 2; n -= 2; }
    for (size_t i = 0; i < n; i++) {
        if (cy_ws(p[i]) || p[i] == ':') continue;
        const int v = cy_hexv(p[i]); if (v < 0) return 0;
        if (hi < 0) hi = v; else { cy_put(o, (unsigned)(hi << 4 | v)); hi = -1; }
    }
    return hi < 0;
}
/* bases que sao potencia de dois: bits por letra, letras por grupo */
static const char CY_A64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char CY_A64U[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static const char CY_A32[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
static const char CY_A32H[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";
static void cy_bits_enc(CyBuf *o, const uint8_t *p, size_t n, const char *al, int bits, int group, int pad) {
    unsigned acc = 0; int nb = 0; size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        acc = (acc << 8 | p[i]) & 0xFFFFF; nb += 8;
        while (nb >= bits) { nb -= bits; cy_put(o, (uint8_t)al[acc >> nb & ((1u << bits) - 1)]); k++; }
    }
    if (nb) { cy_put(o, (uint8_t)al[acc << (bits - nb) & ((1u << bits) - 1)]); k++; }
    while (pad && k % (size_t)group) { cy_put(o, '='); k++; }
}
static int cy_bits_dec(CyBuf *o, const uint8_t *p, size_t n, const char *al, int bits, int group, int fold) {
    int8_t inv[256]; memset(inv, -1, sizeof inv);
    for (int i = 0; al[i]; i++) { inv[(uint8_t)al[i]] = (int8_t)i; if (fold) inv[tolower((uint8_t)al[i])] = (int8_t)i; }
    unsigned acc = 0; int nb = 0, eq = 0; size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        if (cy_ws(p[i])) continue;
        if (p[i] == '=') { eq++; continue; }
        const int v = inv[p[i]]; if (v < 0 || eq) return 0;
        acc = (acc << bits | (unsigned)v) & 0xFFFFF; nb += bits; k++;
        if (nb >= 8) { nb -= 8; cy_put(o, acc >> nb & 255); }
    }
    if (eq && (k + (size_t)eq) % (size_t)group) return 0;
    return nb < bits && !(acc & ((1u << nb) - 1));      /* sobra de letra inteira ou bits perdidos: texto cortado ou estragado */
}
static void cy_b64_enc(CyBuf *o, const uint8_t *p, size_t n) { cy_bits_enc(o, p, n, CY_A64, 6, 4, 1); }
static int cy_b64_dec(CyBuf *o, const uint8_t *p, size_t n) {      /* aceita os dois alfabetos */
    int url = 0; for (size_t i = 0; i < n; i++) if (p[i] == '-' || p[i] == '_') url = 1;
    return cy_bits_dec(o, p, n, url ? CY_A64U : CY_A64, 6, 4, 0);
}
/* ---- base58: conversao de base, custo quadratico, por isso com teto de tamanho ---- */
#define CY_B58_MAX 16384
static const char CY_A58[] = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
static int cy_b58_conv(CyBuf *o, const uint8_t *d, size_t n, unsigned from, unsigned to) {      /* digitos -> digitos, maior primeiro; zeros a esquerda contam um a um */
    size_t z = 0, len = 0; while (z < n && !d[z]) z++;
    uint8_t *t = calloc(n * 2 + 1, 1); if (!t) die("sem memoria");
    for (size_t i = z; i < n; i++) {
        unsigned c = d[i];
        for (size_t j = 0; j < len; j++) { c += t[j] * from; t[j] = (uint8_t)(c % to); c /= to; }
        while (c) { t[len++] = (uint8_t)(c % to); c /= to; }
    }
    for (size_t i = 0; i < z; i++) cy_put(o, 0);
    while (len) cy_put(o, t[--len]);
    cy_wipe(t, n * 2 + 1); free(t);
    return 1;
}
static int cy_b58_enc(CyBuf *o, const uint8_t *p, size_t n) {
    if (n > CY_B58_MAX) return 0;
    const size_t s = o->n; cy_b58_conv(o, p, n, 256, 58);
    for (size_t i = s; i < o->n; i++) o->p[i] = (uint8_t)CY_A58[o->p[i]];
    return 1;
}
static int cy_b58_dec(CyBuf *o, const uint8_t *p, size_t n) {
    if (n > CY_B58_MAX * 2) return 0;
    CyBuf d = {0};
    for (size_t i = 0; i < n; i++) {
        if (cy_ws(p[i])) continue;
        const char *a = p[i] ? strchr(CY_A58, p[i]) : NULL; if (!a) { cy_free(&d); return 0; }
        cy_put(&d, (unsigned)(a - CY_A58));
    }
    cy_b58_conv(o, d.p, d.n, 58, 256); cy_free(&d);
    return 1;
}
/* ---- base85 ---- */
static const char CY_A85[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+-;<=>?@^_`{|}~";
static void cy_b85_enc(CyBuf *o, const uint8_t *p, size_t n, int ascii) {
    for (size_t i = 0; i < n; i += 4) {
        const size_t k = n - i < 4 ? n - i : 4; uint32_t v = 0;
        for (size_t j = 0; j < 4; j++) v = v << 8 | (j < k ? p[i + j] : 0);
        if (ascii && !v && k == 4) { cy_put(o, 'z'); continue; }
        uint8_t c[5]; for (int j = 4; j >= 0; j--) { c[j] = (uint8_t)(v % 85); v /= 85; }
        for (size_t j = 0; j <= k; j++) cy_put(o, ascii ? c[j] + 33u : (uint8_t)CY_A85[c[j]]);
    }
}
static int cy_b85_dec(CyBuf *o, const uint8_t *p, size_t n, int ascii) {
    while (n && cy_ws(p[0])) p++, n--;
    while (n && cy_ws(p[n - 1])) n--;
    if (ascii) { if (n >= 2 && p[0] == '<' && p[1] == '~') { p += 2; n -= 2; } if (n >= 2 && p[n - 2] == '~' && p[n - 1] == '>') n -= 2; }
    uint64_t v = 0; int k = 0;
    for (size_t i = 0; i < n; i++) {
        if (cy_ws(p[i])) continue;
        int d;
        if (ascii) { if (p[i] == 'z' && !k) { cy_add(o, "\0\0\0\0", 4); continue; } d = p[i] - 33; if (d < 0 || d > 84) return 0; }
        else { const char *a = p[i] ? strchr(CY_A85, p[i]) : NULL; if (!a) return 0; d = (int)(a - CY_A85); }
        v = v * 85 + (unsigned)d;
        if (++k == 5) { if (v >> 32) return 0; uint8_t b[4]; cy_w32be(b, (uint32_t)v); cy_add(o, b, 4); v = 0; k = 0; }
    }
    if (k == 1) return 0;
    if (k) { for (int j = k; j < 5; j++) v = v * 85 + 84; if (v >> 32) return 0; uint8_t b[4]; cy_w32be(b, (uint32_t)v); cy_add(o, b, (size_t)k - 1); }
    return 1;
}
/* ---- URL: form = 1 usa "+" para o espaco (formularios) ---- */
static void cy_url_enc(CyBuf *o, const uint8_t *p, size_t n, int form) {
    static const char H[] = "0123456789ABCDEF";
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = p[i];
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '_' || c == '.' || c == '~') cy_put(o, c);
        else if (form && c == ' ') cy_put(o, '+');
        else { cy_put(o, '%'); cy_put(o, (uint8_t)H[c >> 4]); cy_put(o, (uint8_t)H[c & 15]); }
    }
}
static int cy_url_dec(CyBuf *o, const uint8_t *p, size_t n, int form) {
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '%') { if (i + 2 >= n || cy_hexv(p[i + 1]) < 0 || cy_hexv(p[i + 2]) < 0) return 0; cy_put(o, (unsigned)(cy_hexv(p[i + 1]) << 4 | cy_hexv(p[i + 2]))); i += 2; }
        else cy_put(o, form && p[i] == '+' ? ' ' : p[i]);
    }
    return 1;
}
/* ---- UTF-8 e UTF-16 ---- */
static int cy_u8_next(const uint8_t *p, size_t n, size_t *i, uint32_t *cp) {      /* recusa forma longa, substitutos e acima de U+10FFFF */
    const uint8_t c = p[*i]; int k; uint32_t v, min;
    if (c < 0x80) { *cp = c; ++*i; return 1; }
    if ((c & 0xE0) == 0xC0) { k = 1; v = c & 31; min = 0x80; } else if ((c & 0xF0) == 0xE0) { k = 2; v = c & 15; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { k = 3; v = c & 7; min = 0x10000; } else return 0;
    if (*i + (size_t)k >= n) return 0;
    for (int j = 1; j <= k; j++) { if ((p[*i + (size_t)j] & 0xC0) != 0x80) return 0; v = v << 6 | (p[*i + (size_t)j] & 63); }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) return 0;
    *i += (size_t)k + 1; *cp = v; return 1;
}
static void cy_u8_put(CyBuf *o, uint32_t v) {
    if (v < 0x80) cy_put(o, v);
    else if (v < 0x800) { cy_put(o, 0xC0 | v >> 6); cy_put(o, 0x80 | (v & 63)); }
    else if (v < 0x10000) { cy_put(o, 0xE0 | v >> 12); cy_put(o, 0x80 | (v >> 6 & 63)); cy_put(o, 0x80 | (v & 63)); }
    else { cy_put(o, 0xF0 | v >> 18); cy_put(o, 0x80 | (v >> 12 & 63)); cy_put(o, 0x80 | (v >> 6 & 63)); cy_put(o, 0x80 | (v & 63)); }
}
static int cy_u8_ok(const uint8_t *p, size_t n) { uint32_t c; for (size_t i = 0; i < n; ) if (!cy_u8_next(p, n, &i, &c)) return 0; return 1; }
static int cy_u16_enc(CyBuf *o, const uint8_t *p, size_t n, int be) {
    uint32_t c;
    for (size_t i = 0; i < n; ) {
        if (!cy_u8_next(p, n, &i, &c)) return 0;
        uint32_t u[2]; int k = 1; u[0] = c;
        if (c > 0xFFFF) { u[0] = 0xD800 + ((c - 0x10000) >> 10); u[1] = 0xDC00 + ((c - 0x10000) & 1023); k = 2; }
        for (int j = 0; j < k; j++) { cy_put(o, be ? u[j] >> 8 : u[j] & 255); cy_put(o, be ? u[j] & 255 : u[j] >> 8); }
    }
    return 1;
}
static int cy_u16_dec(CyBuf *o, const uint8_t *p, size_t n, int be) {      /* a marca de ordem (BOM) no inicio manda e sai */
    if (n & 1) return 0;
    size_t i = 0;
    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) { be = 0; i = 2; } else if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) { be = 1; i = 2; }
    for (; i < n; i += 2) {
        uint32_t c = be ? (uint32_t)p[i] << 8 | p[i + 1] : (uint32_t)p[i + 1] << 8 | p[i];
        if (c >= 0xDC00 && c < 0xE000) return 0;
        if (c >= 0xD800 && c < 0xDC00) {
            if (i + 3 >= n) return 0;
            i += 2; const uint32_t d = be ? (uint32_t)p[i] << 8 | p[i + 1] : (uint32_t)p[i + 1] << 8 | p[i];
            if (d < 0xDC00 || d >= 0xE000) return 0;
            c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
        }
        cy_u8_put(o, c);
    }
    return 1;
}
/* ---- punycode (RFC 3492): um rotulo; o teto evita custo quadratico ---- */
#define CY_PUNY_MAX 1024
static uint32_t cy_puny_adapt(uint32_t d, uint32_t np, int first) {
    d = first ? d / 700 : d / 2; d += d / np;
    uint32_t k = 0; while (d > 455) { d /= 35; k += 36; }
    return k + 36 * d / (d + 38);
}
static int cy_puny_enc(CyBuf *o, const uint8_t *p, size_t n) {
    uint32_t cp[CY_PUNY_MAX]; size_t m = 0;
    for (size_t i = 0; i < n; ) { if (m == CY_PUNY_MAX || !cy_u8_next(p, n, &i, &cp[m])) return 0; m++; }
    uint32_t b = 0, h, nn = 128, bias = 72; uint64_t delta = 0;
    for (size_t i = 0; i < m; i++) if (cp[i] < 128) { cy_put(o, cp[i]); b++; }
    h = b; if (b) cy_put(o, '-');
    while (h < m) {
        uint32_t mn = 0xFFFFFFFF; for (size_t i = 0; i < m; i++) if (cp[i] >= nn && cp[i] < mn) mn = cp[i];
        delta += (uint64_t)(mn - nn) * (h + 1); nn = mn;
        for (size_t i = 0; i < m; i++) {
            if (cp[i] < nn) delta++;
            if (cp[i] != nn) continue;
            uint64_t q = delta;
            for (uint32_t k = 36; ; k += 36) {
                const uint32_t t = k <= bias ? 1 : k >= bias + 26 ? 26 : k - bias;
                if (q < t) break;
                const uint32_t d = t + (uint32_t)((q - t) % (36 - t)); cy_put(o, d < 26 ? 'a' + d : '0' + d - 26); q = (q - t) / (36 - t);
            }
            cy_put(o, q < 26 ? 'a' + (unsigned)q : '0' + (unsigned)q - 26);
            bias = cy_puny_adapt((uint32_t)delta, h + 1, h == b); delta = 0; h++;
        }
        delta++; nn++;
    }
    return 1;
}
static int cy_puny_dec(CyBuf *o, const uint8_t *p, size_t n) {
    uint32_t cp[CY_PUNY_MAX], nn = 128, bias = 72; size_t m = 0, in = 0; uint64_t i = 0;
    size_t b = n; while (b && p[b - 1] != '-') b--;
    if (b) { if (b - 1 > CY_PUNY_MAX) return 0; for (size_t j = 0; j + 1 < b; j++) { if (p[j] >= 128) return 0; cp[m++] = p[j]; } in = b; }
    while (in < n) {
        const uint64_t oi = i; uint64_t w = 1;
        for (uint32_t k = 36; ; k += 36) {
            if (in >= n) return 0;
            const uint8_t c = p[in++]; const uint32_t d = c >= '0' && c <= '9' ? c - 22u : (c | 32) >= 'a' && (c | 32) <= 'z' ? (c | 32) - 'a' : 99;
            if (d > 35) return 0;
            i += d * w; if (i > 0x7FFFFFFF) return 0;
            const uint32_t t = k <= bias ? 1 : k >= bias + 26 ? 26 : k - bias;
            if (d < t) break;
            w *= 36 - t; if (w > 0x7FFFFFFF) return 0;
        }
        if (m == CY_PUNY_MAX) return 0;
        bias = cy_puny_adapt((uint32_t)(i - oi), (uint32_t)m + 1, oi == 0);
        nn += (uint32_t)(i / (m + 1)); i %= m + 1;
        if (nn > 0x10FFFF || (nn >= 0xD800 && nn < 0xE000)) return 0;
        memmove(cp + i + 1, cp + i, (m - (size_t)i) * sizeof cp[0]); cp[i++] = nn; m++;
    }
    for (size_t j = 0; j < m; j++) cy_u8_put(o, cp[j]);
    return 1;
}
/* dominio inteiro: cada rotulo com letra fora do ASCII vira xn--...; sem a normalizacao de nomes (nameprep/UTS 46): so o ASCII vai para minuscula */
static int cy_idna(CyBuf *o, const uint8_t *p, size_t n, int dec) {
    for (size_t a = 0; ; ) {
        size_t e = a; int hi = 0; while (e < n && p[e] != '.') { if (p[e] >= 128) hi = 1; e++; }
        if (dec && e - a > 4 && !strncasecmp((const char *)p + a, "xn--", 4)) { if (!cy_puny_dec(o, p + a + 4, e - a - 4)) return 0; }
        else if (!dec && hi) {
            CyBuf l = {0}; for (size_t i = a; i < e; i++) cy_put(&l, p[i] < 128 ? (unsigned)tolower(p[i]) : p[i]);
            cy_str(o, "xn--"); const int ok = cy_puny_enc(o, l.p, l.n); cy_free(&l); if (!ok) return 0;
        } else for (size_t i = a; i < e; i++) cy_put(o, dec ? p[i] : (unsigned)tolower(p[i]));
        if (e >= n) return 1;
        cy_put(o, '.'); a = e + 1;
    }
}
