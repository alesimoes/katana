/* ---------- compute: cifras classicas, SO PARA ESTUDO: todas se quebram em segundos ----------
 * Cesar, ROT13, ROT47, Atbash, afim, Vigenere, Beaufort, Playfair, cerca (rail fence), transposicao por colunas, XOR repetido e RC4. */
enum { CYS_CAESAR, CYS_ROT13, CYS_ROT47, CYS_ATBASH, CYS_AFFINE, CYS_VIGENERE, CYS_BEAUFORT, CYS_PLAYFAIR, CYS_RAIL, CYS_COLUMNAR, CYS_XOR, CYS_RC4, CYS_N };
static const char *const CY_CLASSIC[CYS_N] = {"caesar", "rot13", "rot47", "atbash", "affine", "vigenere", "beaufort", "playfair", "railfence", "columnar", "xor", "rc4"};
static int cy_letters(const uint8_t *k, size_t n, uint8_t *o, int cap) { int m = 0; for (size_t i = 0; i < n && m < cap; i++) if (isalpha(k[i])) o[m++] = (uint8_t)(toupper(k[i]) - 'A'); return m; }
static uint8_t cy_shift(uint8_t c, int a, int b) { if (!isalpha(c)) return c; const int B = islower(c) ? 'a' : 'A'; return (uint8_t)(B + (((c - B) * a + b) % 26 + 26) % 26); }
/* NULL = certo; senao o que falta na chave */
static const char *cy_classic(int alg, const uint8_t *p, size_t n, const uint8_t *key, size_t kn, int dec, CyBuf *o) {
    uint8_t k[256]; int a = 1, b = 0, m = 0;
    switch (alg) {
    case CYS_CAESAR: case CYS_ROT13:
        if (alg == CYS_ROT13) b = 13; else { if (!kn || !(isdigit(key[0]) || key[0] == '-')) return "study_key must be the shift, a number such as 3"; b = atoi((const char *)key) % 26; }
        for (size_t i = 0; i < n; i++) cy_put(o, cy_shift(p[i], 1, dec ? -b : b));
        return NULL;
    case CYS_ROT47: for (size_t i = 0; i < n; i++) cy_put(o, p[i] > 32 && p[i] < 127 ? 33u + (p[i] - 33u + 47) % 94 : p[i]); return NULL;
    case CYS_ATBASH: for (size_t i = 0; i < n; i++) cy_put(o, cy_shift(p[i], -1, 25)); return NULL;
    case CYS_AFFINE:
        if (!kn || sscanf((const char *)key, "%d , %d", &a, &b) != 2 || a < 1 || a > 25 || !(a & 1) || a == 13) return "study_key must be a,b with a coprime to 26, such as 5,8";
        b %= 26; if (dec) { int v = 1; while (a * v % 26 != 1) v++; a = v; b = -b * v; }
        for (size_t i = 0; i < n; i++) cy_put(o, cy_shift(p[i], a, b));
        return NULL;
    case CYS_VIGENERE: case CYS_BEAUFORT:
        if (!(m = cy_letters(key, kn, k, 256))) return "study_key must be a word";
        for (size_t i = 0, j = 0; i < n; i++) { const int s = k[j % (size_t)m]; if (isalpha(p[i])) j++; cy_put(o, alg == CYS_BEAUFORT ? cy_shift(p[i], -1, s) : cy_shift(p[i], 1, dec ? -s : s)); }
        return NULL;
    case CYS_PLAYFAIR: {      /* quadro 5x5 com I = J; X separa letras iguais e completa o par */
        if (!(m = cy_letters(key, kn, k, 256))) return "study_key must be a word";
        uint8_t sq[25], at[26]; int c = 0; memset(at, 255, sizeof at); at[9] = 0;
        for (int i = 0; i < m + 26; i++) { int v = i < m ? k[i] : i - m; if (v == 9) v = 8; if (at[v] == 255) { at[v] = (uint8_t)c; sq[c++] = (uint8_t)v; } }
        at[9] = at[8];
        CyBuf t = {0}; for (size_t i = 0; i < n; i++) if (isalpha(p[i])) { const int v = toupper(p[i]) - 'A'; cy_put(&t, v == 9 ? 8u : (unsigned)v); }
        if (dec && t.n & 1) { cy_free(&t); return "input must have an even number of letters"; }
        for (size_t i = 0; i < t.n; ) {
            const int x = t.p[i++]; int y = i < t.n ? t.p[i] : 23; if (!dec && y == x) y = x == 23 ? 16 : 23; else i++;
            const int px = at[x], py = at[y], d = dec ? 4 : 1; int r1 = px / 5, c1 = px % 5, r2 = py / 5, c2 = py % 5;
            if (r1 == r2) { c1 = (c1 + d) % 5; c2 = (c2 + d) % 5; } else if (c1 == c2) { r1 = (r1 + d) % 5; r2 = (r2 + d) % 5; } else { const int z = c1; c1 = c2; c2 = z; }
            cy_put(o, 'A' + sq[r1 * 5 + c1]); cy_put(o, 'A' + sq[r2 * 5 + c2]);
        }
        cy_free(&t); return NULL; }
    case CYS_RAIL: {
        const int r = kn ? atoi((const char *)key) : 0; if (r < 2 || r > 1000) return "study_key must be the number of rails, 2 or more";
        const size_t s = o->n, per = 2 * (size_t)r - 2; uint8_t *d = cy_room(o, n); size_t j = 0;
        for (size_t x = 0; x < (size_t)r; x++) for (size_t i = 0; i < n; i++) if (i % per == x || i % per == per - x) { if (dec) d[i] = p[j++]; else d[j++] = p[i]; }
        o->n = s + n; o->p[o->n] = 0; return NULL; }
    case CYS_COLUMNAR: {      /* colunas lidas na ordem alfabetica da chave; a ultima linha pode ficar incompleta */
        if (!(m = cy_letters(key, kn, k, 256))) return "study_key must be a word";
        const size_t s = o->n; uint8_t *d = cy_room(o, n); size_t j = 0;
        for (int v = 0; v < 26; v++) for (int c = 0; c < m; c++) if (k[c] == v) for (size_t i = (size_t)c; i < n; i += (size_t)m) { if (dec) d[i] = p[j++]; else d[j++] = p[i]; }
        o->n = s + n; o->p[o->n] = 0; return NULL; }
    case CYS_XOR: if (!kn) return "study_key is missing"; for (size_t i = 0; i < n; i++) cy_put(o, p[i] ^ key[i % kn]); return NULL;
    case CYS_RC4: {
        if (!kn || kn > 256) return "study_key must have 1 to 256 bytes";
        uint8_t S[256]; int j = 0, x = 0; for (int i = 0; i < 256; i++) S[i] = (uint8_t)i;
        for (int i = 0; i < 256; i++) { j = (j + S[i] + key[(size_t)i % kn]) & 255; const uint8_t t = S[i]; S[i] = S[j]; S[j] = t; }
        j = 0; for (size_t i = 0; i < n; i++) { x = (x + 1) & 255; j = (j + S[x]) & 255; const uint8_t t = S[x]; S[x] = S[j]; S[j] = t; cy_put(o, p[i] ^ S[(S[x] + S[j]) & 255]); }
        return NULL; }
    }
    return "unknown cipher";
}
