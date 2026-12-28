/* compute/adv_attack.c: criptoanalise de livro-texto, como material de aprendizado.
 * Cada ataque roda contra um exemplo montado aqui mesmo, com o defeito colocado de proposito (cifra classica,
 * nonce repetido, RSA sem padding, primos proximos, oraculo de padding numa cifra de bloco de brinquedo, MAC
 * mal construido, comparacao com saida antecipada, grupo pequeno). Nada aqui mira sistema ou formato real: o
 * objetivo e ver POR QUE cada regra de uso existe.
 * AVISO: codigo de estudo, nao auditado. */

/* ---- 1. analise de frequencia: Vigenere (Cesar e o caso de chave de 1 letra) ---- */
static const double adv_en_freq[26] = { .0817,.0149,.0278,.0425,.1270,.0223,.0202,.0609,.0697,.0015,.0077,.0403,.0241,.0675,.0751,.0193,.0010,.0599,.0633,.0906,.0276,.0098,.0236,.0015,.0197,.0007 };
static void adv_vigenere(const char *in, const char *key, int decrypt, char *out) {
    int kl = (int)strlen(key), k = 0;
    for (; *in; in++, out++) {
        if (*in >= 'A' && *in <= 'Z') { int s = key[k++ % kl] - 'A'; *out = (char)('A' + (*in - 'A' + (decrypt ? 26 - s : s)) % 26); }
        else *out = *in;
    }
    *out = 0;
}
/* acha o tamanho da chave pelo indice de coincidencia e cada letra por qui-quadrado contra o ingles */
static void adv_vigenere_break(const char *ct, char *key, int maxlen) {
    static char L[4096]; int n = 0, best = 1; double best_ic = 0, ics[33] = { 0 };
    if (maxlen > 32) maxlen = 32;
    for (; *ct && n < 4095; ct++) if (*ct >= 'A' && *ct <= 'Z') L[n++] = *ct;
    for (int kl = 1; kl <= maxlen; kl++) {
        double ic = 0;
        for (int c = 0; c < kl; c++) {
            int cnt[26] = { 0 }, m = 0;
            for (int i = c; i < n; i += kl) { cnt[L[i] - 'A']++; m++; }
            double s = 0; for (int j = 0; j < 26; j++) s += (double)cnt[j] * (cnt[j] - 1);
            ic += m > 1 ? s / ((double)m * (m - 1)) : 0;
        }
        ics[kl] = ic / kl;
        if (ics[kl] > best_ic) best_ic = ics[kl];
    }
    /* ingles tem ~0.066 e texto uniforme ~0.038: fica com o menor tamanho que chega perto do melhor indice */
    for (int kl = maxlen; kl >= 1; kl--) if (ics[kl] >= 0.93 * best_ic) best = kl;
    for (int c = 0; c < best; c++) {
        int cnt[26] = { 0 }, m = 0, bs = 0; double bchi = 1e30;
        for (int i = c; i < n; i += best) { cnt[L[i] - 'A']++; m++; }
        for (int s = 0; s < 26; s++) {
            double chi = 0;
            for (int j = 0; j < 26; j++) { double ex = adv_en_freq[j] * m, ob = cnt[(j + s) % 26]; chi += (ob - ex) * (ob - ex) / ex; }
            if (chi < bchi) { bchi = chi; bs = s; }
        }
        key[c] = (char)('A' + bs);
    }
    key[best] = 0;
}

/* ---- 2. raiz inteira (para RSA sem padding e fatoracao de Fermat) ---- */
/* maior r com r^k <= n */
static void advn_iroot(const AdvN *n, int k, AdvN *r) {
    AdvN c, p; int top = (advn_bits(n) + k - 1) / k;
    advn_zero(r);
    for (int i = top; i >= 0; i--) {
        c = *r; c.v[i / 64] |= 1ULL << (i % 64);
        p = c;
        for (int j = 1; j < k; j++) advn_mul(&p, &p, &c);
        if (advn_cmp(&p, n) <= 0) *r = c;
    }
}
/* Fermat: n = a^2 - b^2 = (a-b)(a+b); rapido quando os primos sao proximos. 0 se nao achou em max passos. */
static int adv_fermat_factor(const AdvN *n, int max, AdvN *p, AdvN *q) {
    AdvN a, a2, b2, b, t, one; advn_u64(&one, 1);
    advn_iroot(n, 2, &a); advn_mul(&a2, &a, &a);
    if (advn_cmp(&a2, n) < 0) advn_add(&a, &a, &one);
    for (int i = 0; i < max; i++) {
        advn_mul(&a2, &a, &a); advn_sub(&b2, &a2, n); advn_iroot(&b2, 2, &b); advn_mul(&t, &b, &b);
        if (advn_eq(&t, &b2)) { advn_sub(p, &a, &b); advn_add(q, &a, &b); return 1; }
        advn_add(&a, &a, &one);
    }
    return 0;
}

/* ---- 3. nonce repetido no ECDSA: duas assinaturas com o mesmo k entregam a chave privada ---- */
static void adv_ecdsa_nonce_reuse(const AdvCurve *C, const uint8_t h1[32], const AdvN *r, const AdvN *s1, const uint8_t h2[32], const AdvN *s2, AdvN *x) {
    AdvN e1, e2, k, t, u;
    advn_bytes_mod(&e1, h1, 32, &C->q.m); advn_bytes_mod(&e2, h2, 32, &C->q.m);
    advsc_sub(C, &e1, &e2, &t); advsc_sub(C, s1, s2, &u); advsc_inv(C, &u, &u); advsc_mul(C, &t, &u, &k);      /* k = (e1 - e2) / (s1 - s2) */
    advsc_mul(C, s1, &k, &t); advsc_sub(C, &t, &e1, &t); advsc_inv(C, r, &u); advsc_mul(C, &t, &u, x);          /* x = (s1*k - e1) / r */
}

/* ---- 4. oraculo de padding em CBC, sobre uma cifra de bloco de brinquedo (Feistel com SHA-256) ---- */
static void adv_toy_f(const uint8_t key[16], int round, const uint8_t half[8], uint8_t out[8]) {
    uint8_t in[25], d[32]; memcpy(in, key, 16); in[16] = (uint8_t)round; memcpy(in + 17, half, 8); adv_sha256(in, 25, d); memcpy(out, d, 8);
}
static void adv_toy_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16], int decrypt) {
    uint8_t l[8], r[8], f[8], t[8];
    memcpy(l, in, 8); memcpy(r, in + 8, 8);
    for (int i = 0; i < 8; i++) {
        int rd = decrypt ? 7 - i : i;
        if (!decrypt) { adv_toy_f(key, rd, r, f); memcpy(t, r, 8); for (int j = 0; j < 8; j++) r[j] = l[j] ^ f[j]; memcpy(l, t, 8); }
        else { adv_toy_f(key, rd, l, f); memcpy(t, l, 8); for (int j = 0; j < 8; j++) l[j] = r[j] ^ f[j]; memcpy(r, t, 8); }
    }
    memcpy(out, l, 8); memcpy(out + 8, r, 8);
}
/* CBC com padding PKCS#7; devolve o tamanho do texto cifrado (IV incluido) */
static int adv_toy_cbc_enc(const uint8_t key[16], const uint8_t *pt, int n, uint8_t *ct) {
    int pad = 16 - n % 16, total = n + pad; uint8_t blk[16];
    adv_random(ct, 16);
    for (int off = 0; off < total; off += 16) {
        for (int i = 0; i < 16; i++) { uint8_t b = off + i < n ? pt[off + i] : (uint8_t)pad; blk[i] = b ^ ct[off + i]; }
        adv_toy_block(key, blk, ct + 16 + off, 0);
    }
    return total + 16;
}
static uint8_t adv_po_key[16]; static int adv_po_queries;
/* o defeito: o servidor diz se o padding do bloco decifrado e valido */
static int adv_padding_oracle(const uint8_t iv[16], const uint8_t blk[16]) {
    uint8_t p[16]; adv_po_queries++;
    adv_toy_block(adv_po_key, blk, p, 1);
    for (int i = 0; i < 16; i++) p[i] ^= iv[i];
    int pad = p[15];
    if (pad < 1 || pad > 16) return 0;
    for (int i = 16 - pad; i < 16; i++) if (p[i] != pad) return 0;
    return 1;
}
/* recupera o texto inteiro so com o oraculo; devolve o tamanho (sem o padding) ou -1 */
static int adv_padding_oracle_attack(const uint8_t *ct, int n, uint8_t *pt) {
    for (int off = 16; off < n; off += 16) {
        uint8_t inter[16], iv[16];                       /* inter = D(bloco), antes do XOR com o bloco anterior */
        for (int pos = 15; pos >= 0; pos--) {
            int pad = 16 - pos, found = 0;
            memset(iv, 0, 16);
            for (int i = pos + 1; i < 16; i++) iv[i] = inter[i] ^ (uint8_t)pad;
            for (int g = 0; g < 256 && !found; g++) {
                iv[pos] = (uint8_t)g;
                if (!adv_padding_oracle(iv, ct + off)) continue;
                if (pos == 15) {                         /* descarta o falso positivo (...02 02): muda o byte anterior e tenta de novo */
                    iv[14] ^= 1; int still = adv_padding_oracle(iv, ct + off); iv[14] ^= 1;
                    if (!still) continue;
                }
                inter[pos] = (uint8_t)(g ^ pad); found = 1;
            }
            if (!found) return -1;
        }
        for (int i = 0; i < 16; i++) pt[off - 16 + i] = inter[i] ^ ct[off - 16 + i];
    }
    int total = n - 16, pad = pt[total - 1];
    return pad >= 1 && pad <= 16 ? total - pad : -1;
}

/* ---- 5. extensao de comprimento: MAC = SHA-256(chave || mensagem) e forjavel ---- */
/* dado o MAC de uma mensagem e o tamanho de chave+mensagem, calcula o MAC de mensagem || cola || extra.
 * A cola (o padding do SHA-256 da mensagem original) sai em glue; devolve o tamanho dela. */
static int adv_length_extension(const uint8_t mac[32], size_t orig_len, const void *extra, size_t en, uint8_t glue[72], uint8_t forged[32]) {
    AdvSha256 s; int gn = 0; uint64_t bits = (uint64_t)orig_len * 8;
    glue[gn++] = 0x80;
    while ((orig_len + (size_t)gn) % 64 != 56) glue[gn++] = 0;
    for (int i = 7; i >= 0; i--) glue[gn++] = (uint8_t)(bits >> (8 * i));
    /* o MAC e o estado interno do hash depois de chave || mensagem || cola: continua dali */
    adv_sha256_init(&s);
    for (int i = 0; i < 8; i++) s.h.w[i] = (uint32_t)mac[4 * i] << 24 | (uint32_t)mac[4 * i + 1] << 16 | (uint32_t)mac[4 * i + 2] << 8 | mac[4 * i + 3];
    s.n = orig_len + (size_t)gn;
    adv_sha256_update(&s, extra, en); adv_sha256_final(&s, forged);
    return gn;
}

/* ---- 6. comparacao com saida antecipada: o "tempo" (aqui, bytes comparados) entrega o MAC byte a byte ---- */
static uint8_t adv_leak_tag[16]; static int adv_leak_queries;
static int adv_leaky_compare(const uint8_t guess[16]) {          /* devolve quantos bytes comparou: o canal lateral */
    adv_leak_queries++;
    for (int i = 0; i < 16; i++) if (guess[i] != adv_leak_tag[i]) return i + 1;
    return 17;
}
static void adv_timing_attack(uint8_t out[16]) {
    memset(out, 0, 16);
    for (int pos = 0; pos < 16; pos++)
        for (int g = 0; g < 256; g++) { out[pos] = (uint8_t)g; if (adv_leaky_compare(out) > pos + 1) break; }
}

/* ---- 7. logaritmo discreto em grupo pequeno: passo de bebe, passo de gigante ---- */
static uint64_t adv_mulmod64(uint64_t a, uint64_t b, uint64_t m) { return (uint64_t)((adv_u128)a * b % m); }
static uint64_t adv_powmod64(uint64_t b, uint64_t e, uint64_t m) { uint64_t r = 1; for (b %= m; e; e >>= 1) { if (e & 1) r = adv_mulmod64(r, b, m); b = adv_mulmod64(b, b, m); } return r; }
typedef struct { uint64_t v; uint32_t j; } AdvBsgs;
static int adv_bsgs_cmp(const void *a, const void *b) { uint64_t x = ((const AdvBsgs *)a)->v, y = ((const AdvBsgs *)b)->v; return x < y ? -1 : x > y; }
/* acha x com g^x = y mod p (p primo < 2^32) em ~2*sqrt(p) operacoes; -1 se nao existe */
static int64_t adv_bsgs(uint64_t g, uint64_t y, uint64_t p) {
    enum { ADV_BSGS_M = 65536 }; static AdvBsgs tab[ADV_BSGS_M]; uint64_t cur = 1, gm, giant = y;
    for (uint32_t j = 0; j < ADV_BSGS_M; j++) { tab[j].v = cur; tab[j].j = j; cur = adv_mulmod64(cur, g, p); }
    qsort(tab, ADV_BSGS_M, sizeof *tab, adv_bsgs_cmp);
    gm = adv_powmod64(adv_powmod64(g, ADV_BSGS_M, p), p - 2, p);         /* g^(-ADV_BSGS_M) */
    for (uint64_t i = 0; i < ADV_BSGS_M; i++) {
        size_t lo = 0, hi = ADV_BSGS_M;
        while (lo < hi) { size_t mid = (lo + hi) / 2; if (tab[mid].v < giant) lo = mid + 1; else hi = mid; }
        if (lo < ADV_BSGS_M && tab[lo].v == giant) return (int64_t)(i * ADV_BSGS_M + tab[lo].j);
        giant = adv_mulmod64(giant, gm, p);
    }
    return -1;
}

static void adv_attack_test(void) {
    adv_curves_init();
    adv_t_group = "cryptanalysis";
    /* 1. Vigenere */
    static const char *text =
        "THE STRENGTH OF A CIPHER SHOULD NEVER DEPEND ON KEEPING THE METHOD SECRET. THE METHOD WILL BE LEARNED BY THE "
        "ENEMY SOONER OR LATER, SO ONLY THE KEY MUST BE PROTECTED. A SHORT KEY THAT REPEATS LEAVES A PATTERN IN THE "
        "MESSAGE, BECAUSE THE SAME LETTERS OF THE LANGUAGE ARE SHIFTED BY THE SAME AMOUNT AGAIN AND AGAIN. COUNTING HOW "
        "OFTEN EACH LETTER APPEARS IN EVERY COLUMN IS ENOUGH TO FIND THE SHIFT, SINCE THE LETTER E IS BY FAR THE MOST "
        "COMMON ONE IN ENGLISH TEXT AND THE LETTERS Q, X AND Z ARE RARE. THIS IS WHY MODERN CIPHERS MUST HIDE EVERY "
        "STATISTICAL PROPERTY OF THE PLAINTEXT, AND WHY A KEY STREAM MUST NEVER BE USED TWICE FOR DIFFERENT MESSAGES.";
    static char ct[1024], back[1024], key[16];
    adv_vigenere(text, "KATANA", 0, ct); adv_vigenere_break(ct, key, 12); adv_vigenere(ct, key, 1, back);
    adv_check(strcmp(key, "KATANA") == 0 && strcmp(back, text) == 0, "frequency analysis recovers a Vigenere key");
    adv_vigenere(text, "R", 0, ct); adv_vigenere_break(ct, key, 12);
    adv_check(strcmp(key, "R") == 0, "frequency analysis recovers a Caesar shift");
    /* 2. cifra de fluxo com nonce repetido: c1 xor c2 = p1 xor p2 */
    {
        uint8_t k[32], nonce[12] = { 0 }, c1[32], c2[32], rec[32]; const char *p1 = "transfer 100 to alice, ref 0001", *p2 = "the launch code is 7-4-1-9-zulu";
        adv_random(k, 32);
        adv_chacha20_xor(k, 1, nonce, (const uint8_t *)p1, c1, 31); adv_chacha20_xor(k, 1, nonce, (const uint8_t *)p2, c2, 31);
        for (int i = 0; i < 31; i++) rec[i] = c1[i] ^ c2[i] ^ (uint8_t)p1[i];
        adv_check(memcmp(rec, p2, 31) == 0, "stream cipher nonce reuse: one known plaintext reveals the other");
    }
    /* 3. ECDSA com nonce repetido */
    {
        const AdvCurve *C = &adv_p256; AdvN x, k, r1, s1, r2, s2, rec; uint8_t h1[32], h2[32];
        advsc_rand(C, &x); advsc_rand(C, &k);
        adv_sha256("message one", 11, h1); adv_sha256("message two", 11, h2);
        adv_ecdsa_sign_k(C, &x, h1, &k, &r1, &s1); adv_ecdsa_sign_k(C, &x, h2, &k, &r2, &s2);
        adv_ecdsa_nonce_reuse(C, h1, &r1, &s1, h2, &s2, &rec);
        adv_check(advn_eq(&r1, &r2) && advn_eq(&rec, &x), "ECDSA nonce reuse: two signatures give the private key");
    }
    /* 4. RSA com e = 3 e sem padding: mensagem curta, m^3 < n, raiz cubica inteira */
    {
        static AdvRsa k; AdvN m, c, rec; const char *msg = "pin=4921"; uint8_t out[8];
        adv_rsa_keygen(&k, 256, 3);
        advn_from_be(&m, (const uint8_t *)msg, 8); advmod_pow(&k.mn, &m, &k.e, &c);
        advn_iroot(&c, 3, &rec); advn_to_be(&rec, out, 8);
        adv_check(memcmp(out, msg, 8) == 0, "RSA e=3 without padding: integer cube root recovers a short message");
    }
    /* 5. primos proximos: Fermat */
    {
        AdvN p, q, n, d, fp, fq;
        advn_gen_prime(&p, 160);
        advn_u64(&d, (adv_rand64() & 0xffffff) | 1); advn_add(&q, &p, &d); q.v[0] |= 1;
        while (!advn_is_prime(&q, 8)) { advn_u64(&d, 2); advn_add(&q, &q, &d); }
        advn_mul(&n, &p, &q);
        adv_check(adv_fermat_factor(&n, 1000, &fp, &fq) && advn_eq(&fp, &p) && advn_eq(&fq, &q), "RSA with close primes: Fermat factors a 320-bit modulus");
    }
    /* 6. oraculo de padding */
    {
        const char *secret = "session=7f3a9c; role=admin; exp=1767225600"; uint8_t c[80], rec[64]; int n = (int)strlen(secret);
        adv_random(adv_po_key, 16); adv_po_queries = 0;
        int cn = adv_toy_cbc_enc(adv_po_key, (const uint8_t *)secret, n, c);
        uint8_t b[16], b2[16]; adv_toy_block(adv_po_key, c, b, 0); adv_toy_block(adv_po_key, b, b2, 1);
        adv_check(memcmp(b2, c, 16) == 0, "toy block cipher inverts");
        int rn = adv_padding_oracle_attack(c, cn, rec);
        adv_check(rn == n && memcmp(rec, secret, (size_t)n) == 0 && adv_po_queries < 48 * 258, "CBC padding oracle recovers the plaintext without the key");
        if (adv_t_verbose) printf("       padding oracle: %d bytes recovered with %d oracle queries\n", n, adv_po_queries);
    }
    /* 7. extensao de comprimento */
    {
        uint8_t keyb[16], mac[32], forged[32], glue[72], full[200], want[32]; const char *msg = "user=bob&role=user", *ext = "&role=admin";
        size_t mn = strlen(msg), en = strlen(ext);
        adv_random(keyb, 16); memcpy(full, keyb, 16); memcpy(full + 16, msg, mn); adv_sha256(full, 16 + mn, mac);
        int gn = adv_length_extension(mac, 16 + mn, ext, en, glue, forged);
        memcpy(full + 16 + mn, glue, (size_t)gn); memcpy(full + 16 + mn + (size_t)gn, ext, en);
        adv_sha256(full, 16 + mn + (size_t)gn + en, want);
        adv_check(memcmp(forged, want, 32) == 0, "length extension forges SHA-256(key || msg || glue || extra) without the key");
        /* HMAC nao tem o defeito: o mesmo truque nao reproduz o HMAC da mensagem estendida */
        adv_hmac(keyb, 16, msg, mn, mac); adv_length_extension(mac, 64 + mn, ext, en, glue, forged);
        adv_hmac(keyb, 16, full + 16, mn + (size_t)gn + en, want);
        adv_check(memcmp(forged, want, 32) != 0, "HMAC resists the same length extension");
    }
    /* 8. comparacao com saida antecipada */
    {
        uint8_t rec[16];
        adv_random(adv_leak_tag, 16); adv_leak_queries = 0; adv_timing_attack(rec);
        adv_check(memcmp(rec, adv_leak_tag, 16) == 0 && adv_leak_queries <= 16 * 256, "early-exit compare leaks a 16-byte tag in at most 4096 guesses");
    }
    /* 9. grupo pequeno */
    {
        uint64_t p = 4294967291ULL, g = 2, x = adv_rand_below(p - 1), y = adv_powmod64(g, x, p);
        int64_t f = adv_bsgs(g, y, p);
        adv_check(f >= 0 && adv_powmod64(g, (uint64_t)f, p) == y, "baby-step giant-step solves a 32-bit discrete log");
    }
}
