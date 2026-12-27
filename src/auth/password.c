/* ---------- auth/password.c: guarda de senha ----------
 * scrypt N=2^17 r=8 p=1 (128 MB por conta; minimo da OWASP) no formato PHC, com sal de 16 bytes sorteado; le tambem pbkdf2-sha256.
 * Argon2id, a primeira escolha da OWASP, depende do BLAKE2b, que ainda nao esta em prim.c: entra em au_pw_run. A regra de senha segue a
 * NIST 800-63B rev. 4: tamanho e lista de senhas vazadas, sem exigir simbolos e sem troca periodica. */
#define AU_PW_LN 17
typedef struct { int kind; uint32_t ln, r, p, it; AuB salt, hash; } AuPw;      /* kind: 1 scrypt, 2 pbkdf2-sha256 */
static int au_pw_run(const AuPw *w, const char *pw, uint8_t *out, size_t n) {
    if (w->kind == 1) return au_scrypt(pw, strlen(pw), w->salt.p, w->salt.n, (uint32_t)1 << w->ln, w->r, w->p, out, n);
    au_pbkdf2(AU_SHA256, pw, strlen(pw), w->salt.p, w->salt.n, w->it, out, n); return 1;
}
static int au_pw_parse(AuPw *w, const char *s) {
    int k = 0; memset(w, 0, sizeof *w);
    if (sscanf(s, "$scrypt$ln=%2u,r=%2u,p=%2u$%n", &w->ln, &w->r, &w->p, &k) == 3 && k) { w->kind = 1; if (w->ln < 10 || w->ln > 20) return 0; }
    else if (sscanf(s, "$pbkdf2-sha256$i=%8u$%n", &w->it, &k) == 1 && k) { w->kind = 2; if (w->it < 1000 || w->it > 10000000) return 0; }
    else return 0;
    const char *a = s + k, *d = strchr(a, '$'); if (!d) return 0;
    AuB t = {0}; int ok = 1;      /* o formato PHC usa o alfabeto comum (+ /) sem preenchimento */
    for (int i = 0; i < 2 && ok; i++) {
        t.n = 0; const char *b = i ? d + 1 : a, *e = i ? b + strlen(b) : d;
        for (; b < e; b++) { if (*b == '-' || *b == '_') ok = 0; au_put(&t, (uint8_t)(*b == '+' ? '-' : *b == '/' ? '_' : *b)); }
        ok = ok && t.n && au_b64u_dec(i ? &w->hash : &w->salt, (char *)t.p, t.n);
    }
    au_free(&t); return ok && w->salt.n >= 8 && w->hash.n >= 16 && w->hash.n <= 64;
}
static void au_pw_done(AuPw *w) { au_free(&w->salt); au_free(&w->hash); }
static int au_pw_hash(AuB *o, const char *pw) {
    AuPw w = { 1, AU_PW_LN, 8, 1, 0, {0}, {0} }; uint8_t salt[16], h[32]; au_random(salt, 16); au_add(&w.salt, salt, 16);
    const int ok = au_pw_run(&w, pw, h, 32);
    if (ok) {
        au_fmt(o, "$scrypt$ln=%d,r=8,p=1$", AU_PW_LN); const size_t a = o->n; au_b64u(o, salt, 16); au_put(o, '$'); au_b64u(o, h, 32);
        for (size_t i = a; i < o->n; i++) { if (o->p[i] == '-') o->p[i] = '+'; if (o->p[i] == '_') o->p[i] = '/'; }
    }
    au_wipe(h, 32); au_pw_done(&w); return ok;
}
/* 1 = senha certa; *rehash = 1 quando o registro usa parametros abaixo dos de hoje: grave au_pw_hash(senha) no lugar.
   stored = NULL (usuario que nao existe) gasta o mesmo tempo e devolve 0: a demora nao revela quem tem conta */
static int au_pw_verify(const char *stored, const char *pw, int *rehash) {
    static const char dummy[] = "$scrypt$ln=17,r=8,p=1$AAAAAAAAAAAAAAAAAAAAAA$AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
    AuPw w; uint8_t h[64]; int ok = au_pw_parse(&w, stored ? stored : dummy);
    if (rehash) *rehash = 0;
    if (ok) { ok = au_pw_run(&w, pw, h, w.hash.n) && au_eq(h, w.hash.p, w.hash.n) && stored; if (ok && rehash) *rehash = w.kind != 1 || w.ln < AU_PW_LN || w.r < 8; }
    au_wipe(h, sizeof h); au_pw_done(&w); return ok;
}
/* regra ao CRIAR a senha. leaked: devolve 1 se a senha esta numa lista de vazadas (NULL = sem lista). mfa = 1 aceita 8 letras; so senha pede 15 */
static int au_pw_policy(const char *pw, const char *user, int mfa, int (*leaked)(const char *), char *err) {
    size_t n = 0; for (const char *p = pw; *p; p++) n += ((unsigned char)*p & 0xC0) != 0x80;
    if (!au_utf8((const uint8_t *)pw, strlen(pw))) return au_fail(err, "password is not valid UTF-8");
    if (n < (mfa ? 8u : 15u)) return au_fail(err, "password shorter than %d characters", mfa ? 8 : 15);
    if (strlen(pw) > 1024) return au_fail(err, "password over 1024 bytes");
    if (user && strlen(user) >= 4 && strstr(pw, user)) return au_fail(err, "password contains the user name");
    int rep = 1; for (const char *p = pw; p[0] && p[1]; p++) rep &= p[0] == p[1];
    if (rep) return au_fail(err, "password is one repeated character");
    if (leaked && leaked(pw)) return au_fail(err, "password is in a list of leaked passwords");
    return 1;
}
