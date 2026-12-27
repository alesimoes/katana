/* ---------- auth/otp.c: HOTP (RFC 4226) e TOTP (RFC 6238) ----------
 * O codigo tem so 6 a 8 digitos: quem usa isto PRECISA limitar tentativas por conta e guardar o ultimo passo aceito (o mesmo codigo
 * nao vale duas vezes). au_totp_check devolve o passo para isso. */
static int au_hotp(int alg, const uint8_t *key, size_t kn, uint64_t counter, int digits, char out[11]) {
    uint8_t c[8], h[64]; if (digits < 6 || digits > 8 || !kn) return 0;
    au_wbe(c, counter, 8); const int n = au_hmac(alg, key, kn, c, 8, h), o = h[n - 1] & 15;
    const uint32_t v = (uint32_t)au_rbe(h + o, 4) & 0x7fffffffu;
    snprintf(out, 11, "%0*u", digits, v % (digits == 6 ? 1000000u : digits == 7 ? 10000000u : 100000000u));
    au_wipe(h, sizeof h); return 1;
}
/* passo aceito (> last), ou -1. window: passos de tolerancia para cada lado (1 e o usual, 2 o maximo). Testa a janela inteira sempre. */
static int64_t au_totp_check(int alg, const uint8_t *key, size_t kn, const char *code, int digits, int period, int window, int64_t now, int64_t last) {
    int64_t hit = -1; const int64_t t = period > 0 ? now / period : -1; char want[11];
    if (t < 0 || window < 0 || window > 2 || strlen(code) != (size_t)digits) return -1;
    for (int i = -window; i <= window; i++) {
        if (t + i < 0 || !au_hotp(alg, key, kn, (uint64_t)(t + i), digits, want)) continue;
        const int ok = au_eq(want, code, (size_t)digits); if (ok && t + i > last) hit = t + i;
    }
    return hit;
}
static void au_uri_enc(AuB *o, const char *s) { for (; *s; s++) if (isalnum((unsigned char)*s) || strchr("-._~", *s)) au_put(o, (uint8_t)*s); else au_fmt(o, "%%%02X", (unsigned char)*s); }
/* otpauth:// para o QR code do aplicativo autenticador; contem o segredo, nao pode ir para o log */
static void au_totp_uri(AuB *o, const char *issuer, const char *account, const uint8_t *key, size_t kn) {
    au_str(o, "otpauth://totp/"); au_uri_enc(o, issuer); au_put(o, ':'); au_uri_enc(o, account); au_str(o, "?secret="); au_benc(o, key, kn, AU_B32, 5);
    au_str(o, "&issuer="); au_uri_enc(o, issuer); au_str(o, "&algorithm=SHA1&digits=6&period=30");
}
