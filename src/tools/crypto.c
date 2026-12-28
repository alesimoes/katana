/* ---------- ferramenta Crypto (docs/compute/crypto-classic.md) ----------
 * Porta unica para src/compute/: codificacoes, compressao, somas, resumos, chaves, cifras, assinaturas, curvas e estudo.
 * Segredo nunca passa pela conversa: chave e senha entram por referencia (arquivo ou variavel de ambiente) e o que e secreto na saida
 * (chave gerada ou derivada, segredo combinado, texto decifrado, bytes sorteados) vai para um arquivo novo com modo 0600. Uma chave escrita
 * direto na chamada e recusada, e o texto dela vira asteriscos na sessao e no registro (key_scrub, agent/jobs.c). */
static const char CT_CRYPTO_DESC[] =
    "Encodings, compression, checksums, hashes, encryption, signatures and elliptic curves, computed on this machine without other programs. "
    "action=list shows every algorithm. Actions: encode/decode (hex, base32, base58, base64, base85, url, punycode, utf-16...), compress/decompress (gzip, zlib, deflate), checksum, hash, "
    "mac, random, derive (hkdf, pbkdf2, scrypt, argon2id), keygen, encrypt/decrypt, sign/verify, exchange, hash-to-curve, field and point (arithmetic to study), failure (classic mistakes demonstrated), selftest. "
    "Secrets never go in the call: key takes a reference, file:PATH, text-file:PATH (drops the last line break), hex-file:PATH, base64-file:PATH, env:NAME or hex-env:NAME; "
    "secret results (keys, decrypted text, random bytes) are written to a new file given in out, and the answer says only where. "
    "Encryption draws the nonce itself and puts it before the ciphertext. Classical ciphers (caesar, vigenere...) take study_key as plain text and protect nothing. "
    "The code is not audited: fine to study, convert and check; for high-value secrets use an audited library.";
static const char CT_CRYPTO_PROPS[] =
    "\"action\": {\"type\": \"string\", \"description\": \"list, encode, decode, compress, decompress, checksum, hash, mac, random, derive, keygen, encrypt, decrypt, sign, verify, exchange, hash-to-curve, field, point, failure or selftest\"}, "
    "\"algorithm\": {\"type\": \"string\", \"description\": \"The algorithm for the action, as shown by action=list (for example base64, sha256, aes-gcm, ed25519, p256)\"}, "
    "\"input\": {\"type\": \"string\", \"description\": \"The data as text (for field and point: the first number or point)\"}, "
    "\"input_file\": {\"type\": \"string\", \"description\": \"Read the data from this file, as bytes, instead of input\"}, "
    "\"input_encoding\": {\"type\": \"string\", \"description\": \"How input is written: utf8, hex or base64. Default utf8; base64 for decrypt and decompress\"}, "
    "\"output_encoding\": {\"type\": \"string\", \"description\": \"hex, base64 or raw (raw only with out)\"}, "
    "\"out\": {\"type\": \"string\", \"description\": \"New file for the result; required when the result is secret. Never overwrites\"}, "
    "\"key\": {\"type\": \"string\", \"description\": \"Secret or private key, or password, by reference: file:PATH, text-file:PATH, hex-file:PATH, base64-file:PATH, env:NAME, hex-env:NAME\"}, "
    "\"public_key\": {\"type\": \"string\", \"description\": \"Public key: path of a PEM file, or the PEM text\"}, "
    "\"signature\": {\"type\": \"string\", \"description\": \"For verify: the signature or MAC, in hex or base64\"}, "
    "\"aad\": {\"type\": \"string\", \"description\": \"Text that is authenticated but not encrypted\"}, "
    "\"info\": {\"type\": \"string\", \"description\": \"Context text for hkdf and hpke; the domain tag (DST) for hash-to-curve\"}, "
    "\"salt\": {\"type\": \"string\", \"description\": \"Salt in hex for derive; drawn and shown when missing\"}, "
    "\"iterations\": {\"type\": \"integer\", \"description\": \"pbkdf2 rounds, argon2 passes, or N of scrypt\"}, "
    "\"memory_kib\": {\"type\": \"integer\", \"description\": \"argon2 memory in KiB\"}, "
    "\"parallelism\": {\"type\": \"integer\", \"description\": \"argon2 lanes or p of scrypt\"}, "
    "\"length\": {\"type\": \"integer\", \"description\": \"Bytes wanted from random, derive, shake and blake2\"}, "
    "\"study_key\": {\"type\": \"string\", \"description\": \"Key of a classical cipher, in plain text (not a secret)\"}, "
    "\"operation\": {\"type\": \"string\", \"description\": \"field: add, sub, mul, pow, inv, sqrt, legendre. point: info, add, double, negate, multiply, methods\"}, "
    "\"input2\": {\"type\": \"string\", \"description\": \"The second number or point\"}, "
    "\"scalar\": {\"type\": \"string\", \"description\": \"The number for point multiply and methods (decimal or 0x hex; shown, not a secret)\"}";
static const char CT_CRYPTO_REQ[] = "\"action\"";

static int brief_guard_subject(int bash, const char *subj, char *out, size_t cap);      /* agent/brief.c */
typedef struct { const char *js, *end; char *out; size_t cap; char *action, *alg, *oenc; const char *warn; } CtCy;
static int cyt_err(CtCy *c, const char *fmt, ...) {
    va_list a; va_start(a, fmt); size_t n = (size_t)snprintf(c->out, c->cap, "error: "); vsnprintf(c->out + n, c->cap - n, fmt, a); va_end(a); return 0;
}
static int cyt_enc_id(const char *e) { return !e ? -1 : !strcmp(e, "utf8") || !strcmp(e, "utf-8") || !strcmp(e, "text") ? 0 : !strcmp(e, "hex") ? 1 : !strncmp(e, "base64", 6) ? 2 : !strcmp(e, "raw") ? 3 : 9; }
static int cyt_file(CtCy *c, const char *path, CyBuf *o) {
    char abs[4300], err[1400]; if (!ct_f_abs(path, abs, sizeof abs, err, sizeof err)) { snprintf(c->out, c->cap, "%s", err); return 0; }
    struct stat st; if (stat(abs, &st) != 0) return cyt_err(c, "cannot read %s (%s)", abs, strerror(errno));
    if (!S_ISREG(st.st_mode)) return cyt_err(c, "%s is not a file", abs);
    if ((unsigned long long)st.st_size > CY_AEAD_MAX) return cyt_err(c, "%s is larger than 1 GiB (hash and checksum accept any size)", abs);
    FILE *f = fopen(abs, "rb"); if (!f) return cyt_err(c, "cannot open %s (%s)", abs, strerror(errno));
    uint8_t *d = cy_room(o, (size_t)st.st_size); o->n = fread(d, 1, (size_t)st.st_size, f); const int bad = ferror(f); fclose(f); o->p[o->n] = 0;
    return bad ? cyt_err(c, "cannot read %s", abs) : 1;
}
static int cyt_dec(CtCy *c, int enc, const char *s, size_t n, CyBuf *o, const char *what) {
    if (enc == 0) { cy_add(o, s, n); return 1; }
    if (enc == 1 ? cy_hex_dec(o, (const uint8_t *)s, n) : enc == 2 ? cy_b64_dec(o, (const uint8_t *)s, n) : 0) return 1;
    return cyt_err(c, enc == 1 || enc == 2 ? "%s is not valid %s" : "%s: input_encoding must be utf8, hex or base64", what, enc == 1 ? "hex" : "base64");
}
static int cyt_input(CtCy *c, CyBuf *o, int def) {
    char *f = ct_str(c->js, c->end, "input_file"), *e = ct_str(c->js, c->end, "input_encoding"); const int enc = e ? cyt_enc_id(e) : f ? 0 : def; const char *a, *b; int ok;
    if (f && *f) { CyBuf t = {0}; ok = cyt_file(c, f, &t) && cyt_dec(c, enc, t.p ? (char *)t.p : "", t.n, o, "input_file"); cy_free(&t); }
    else if (ct_find(c->js, c->end, "input", &a, &b)) {
        size_t n = 0; char *s = *a == '"' ? ct_unquote(a, b, &n) : ct_str(c->js, c->end, "input"); if (s && *a != '"') n = strlen(s);
        ok = s ? cyt_dec(c, enc, s, n, o, "input") : cyt_err(c, "input must be text"); free(s);
    } else ok = cyt_err(c, "give the data in input or input_file");
    free(f); free(e); if (!o->p) cy_room(o, 0)[0] = 0;
    return ok;
}
/* arquivo novo; secret = modo 0600. Nunca sobrescreve */
static int cyt_write(CtCy *c, const char *path, const uint8_t *d, size_t n, int secret, char *abs, size_t acap) {
    char err[1400], what[4400]; if (!ct_f_abs_w(path, abs, acap, err, sizeof err)) { snprintf(c->out, c->cap, "%s", err); return 0; }
    if (brief_guard_subject(0, abs, c->out, c->cap)) return 0;
    snprintf(what, sizeof what, "criar o arquivo %s (%zu bytes)", abs, n); if (!agent_act(what, secret ? "(secret content, not shown)" : "")) return cyt_err(c, "the user denied this action");
    mkdir_parents(abs);
#ifdef _WIN32
    FILE *f = fopen(abs, "wbx");
#else
    const int fd = open(abs, O_WRONLY | O_CREAT | O_EXCL, secret ? 0600 : 0644); FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
#endif
    if (!f) return errno == EEXIST ? cyt_err(c, "%s already exists; Crypto never overwrites a file: choose another name in out", abs) : cyt_err(c, "cannot create %s (%s)", abs, strerror(errno));
    setvbuf(f, NULL, _IONBF, 0);      /* sem copia do segredo no buffer da libc */
    int bad = fwrite(d, 1, n, f) != n; if (fclose(f) != 0) bad = 1;
    if (bad) { remove(abs); return cyt_err(c, "could not write %s", abs); }
    return 1;
}
static void cyt_say(CtCy *c, const char *fmt, ...) { size_t n = strlen(c->out); if (n + 1 >= c->cap) return; va_list a; va_start(a, fmt); vsnprintf(c->out + n, c->cap - n, fmt, a); va_end(a); }
static int cyt_text(const uint8_t *p, size_t n) { if (!cy_u8_ok(p, n)) return 0; for (size_t i = 0; i < n; i++) if ((p[i] < 32 && p[i] != '\n' && p[i] != '\t' && p[i] != '\r') || p[i] == 127) return 0; return 1; }
/* entrega o resultado. def: 0 texto se der (senao hex), 1 hex, 2 base64. secret: so em arquivo */
static int cyt_emit(CtCy *c, const char *label, const uint8_t *d, size_t n, int def, int secret) {
    char *path = ct_str(c->js, c->end, "out"); const int oe = cyt_enc_id(c->oenc); CyBuf t = {0}; int ok = 0;
    if (oe == 9 || (oe == 3 && !(path && *path))) { cyt_err(c, oe == 9 ? "output_encoding must be hex, base64 or raw" : "output_encoding raw needs out"); goto end; }
    if (path && *path) {
        if (oe == 1) cy_hex_enc(&t, d, n); else if (oe == 2) cy_b64_enc(&t, d, n); else cy_add(&t, d, n);
        char abs[4300]; if (!cyt_write(c, path, t.p, t.n, secret, abs, sizeof abs)) goto end;
        cyt_say(c, "%s: %zu bytes written to %s%s", label, t.n, abs, secret ? " (only the owner can read it; the content is not shown here)" : ""); ok = 1; goto end;
    }
    if (secret) { cyt_err(c, "this result is secret and is not shown in the conversation: give in out the path of a new file"); goto end; }
    const int e = oe >= 0 ? oe : def ? def : cyt_text(d, n) ? 0 : 1;
    if (n > (c->cap - 1500) / 2 || n > 60000) { cyt_err(c, "the result has %zu bytes, too much for the conversation: give in out the path of a new file", n); goto end; }
    if (e == 0) cy_add(&t, d, n); else if (e == 1) cy_hex_enc(&t, d, n); else cy_b64_enc(&t, d, n);
    if (label[0]) cyt_say(c, "%s%s: ", label, e == 1 && !def ? " (not text, shown in hex)" : ""); else if (e == 1 && !def) cyt_say(c, "(not text, shown in hex) ");
    cyt_say(c, "%s", t.p ? (char *)t.p : ""); ok = 1;
end: cy_free(&t); free(path); return ok;
}
/* chave por referencia. raw = o valor sem o fim de linha quando e texto */
static int cyt_key(CtCy *c, CyBuf *o) {
    static const struct { const char *p; int file, enc, strip; } R[] = { {"file:", 1, 0, 0}, {"text-file:", 1, 0, 1}, {"hex-file:", 1, 1, 0}, {"base64-file:", 1, 2, 0}, {"env:", 0, 0, 0}, {"hex-env:", 0, 1, 0}, {"base64-env:", 0, 2, 0} };
    char *k = ct_str(c->js, c->end, "key"); if (!k || !*k) { free(k); return cyt_err(c, "key is missing: give a reference, for example key=file:secret.key or key=env:NAME"); }
    int i = 0; const int N = (int)(sizeof R / sizeof R[0]); while (i < N && strncmp(k, R[i].p, strlen(R[i].p))) i++;
    if (i == N) { cy_wipe(k, strlen(k)); free(k); return cyt_err(c, "key must be a reference, never the secret itself: file:PATH, text-file:PATH, hex-file:PATH, base64-file:PATH, env:NAME or hex-env:NAME. If that text was a real secret, consider it exposed and change it"); }
    const char *v = k + strlen(R[i].p); CyBuf t = {0}; int ok;
    if (R[i].file) ok = cyt_file(c, v, &t); else { const char *e = getenv(v); ok = e != NULL; if (e) cy_str(&t, e); else cyt_err(c, "the environment variable %s is not set", v); }
    if (ok && R[i].strip) { if (t.n && t.p[t.n - 1] == '\n') t.n--; if (t.n && t.p[t.n - 1] == '\r') t.n--; }
    if (ok) ok = cyt_dec(c, R[i].enc, t.p ? (char *)t.p : "", t.n, o, "the key");
    if (ok && !o->n) ok = cyt_err(c, "the key is empty");
    cy_free(&t); free(k); return ok;
}
static int cyt_priv(CtCy *c, CyKey *k) {
    CyBuf b = {0}; int ok = cyt_key(c, &b); if (ok) { const char *e = cy_key_read(k, b.p, b.n); if (e) ok = cyt_err(c, "%s", e); else if (!k->priv) { cy_key_free(k); ok = cyt_err(c, "that is a public key; this needs the private one"); } }
    cy_free(&b); return ok;
}
static int cyt_pub(CtCy *c, CyKey *k) {
    char *s = ct_str(c->js, c->end, "public_key"); if (!s || !*s) { free(s); return cyt_err(c, "public_key is missing (path of a PEM file, or the PEM text)"); }
    CyBuf b = {0}; int ok = 1; if (strstr(s, "-----BEGIN")) cy_str(&b, s); else ok = cyt_file(c, !strncmp(s, "file:", 5) ? s + 5 : s, &b);
    if (ok) { const char *e = cy_key_read(k, b.p, b.n); if (e) ok = cyt_err(c, "public_key: %s", e); else if (k->priv) { cy_key_free(k); ok = cyt_err(c, "public_key received a private key; use the .pub file"); } }
    cy_free(&b); free(s); return ok;
}
static int cyt_optstr(CtCy *c, const char *name, CyBuf *o) { char *s = ct_str(c->js, c->end, name); if (s) cy_str(o, s); else cy_room(o, 0)[0] = 0; free(s); return 1; }
static int cyt_need(CtCy *c, const char *hint) { return c->alg && *c->alg ? 1 : cyt_err(c, "algorithm is missing: %s", hint); }

static int cyt_codec(CtCy *c, int dec) {
    static const char *const names = "hex, base32, base32hex, base58, base58check, base64, base64url, base85, ascii85, url, url-form, punycode, idna, utf-8, utf-16le or utf-16be"; const char *a = c->alg; CyBuf in = {0}, o = {0}; int ok = 0;
    if (!cyt_need(c, names)) return 0;
    if (!cyt_input(c, &in, dec && !strncmp(a, "utf", 3) ? 1 : 0)) goto end;
    const uint8_t *p = in.p; const size_t n = in.n; int r = 1;
    if (!strcmp(a, "hex")) { if (dec) r = cy_hex_dec(&o, p, n); else cy_hex_enc(&o, p, n); }
    else if (!strcmp(a, "base64")) { if (dec) r = cy_b64_dec(&o, p, n); else cy_b64_enc(&o, p, n); }
    else if (!strcmp(a, "base64url")) { if (dec) r = cy_b64_dec(&o, p, n); else cy_bits_enc(&o, p, n, CY_A64U, 6, 4, 0); }
    else if (!strcmp(a, "base32") || !strcmp(a, "base32hex")) { const char *al = a[6] ? CY_A32H : CY_A32; if (dec) r = cy_bits_dec(&o, p, n, al, 5, 8, 1); else cy_bits_enc(&o, p, n, al, 5, 8, 1); }
    else if (!strcmp(a, "base58")) r = dec ? cy_b58_dec(&o, p, n) : cy_b58_enc(&o, p, n);
    else if (!strcmp(a, "base58check")) {      /* quatro bytes de SHA-256 duplo no fim */
        uint8_t h[32]; if (!dec) { cy_hash(CYH_SHA256, p, n, h); cy_hash(CYH_SHA256, h, 32, h); cy_add(&in, h, 4); r = cy_b58_enc(&o, in.p, in.n); }
        else if ((r = cy_b58_dec(&o, p, n) && o.n >= 4)) { cy_hash(CYH_SHA256, o.p, o.n - 4, h); cy_hash(CYH_SHA256, h, 32, h); if (memcmp(h, o.p + o.n - 4, 4)) { cyt_err(c, "the base58check checksum does not match: the text has a typing error"); goto end; } o.n -= 4; o.p[o.n] = 0; }
    }
    else if (!strcmp(a, "base85") || !strcmp(a, "ascii85")) { if (dec) r = cy_b85_dec(&o, p, n, a[0] == 'a'); else cy_b85_enc(&o, p, n, a[0] == 'a'); }
    else if (!strcmp(a, "url") || !strcmp(a, "url-form")) { if (dec) r = cy_url_dec(&o, p, n, a[3] != 0); else cy_url_enc(&o, p, n, a[3] != 0); }
    else if (!strcmp(a, "punycode")) r = dec ? cy_puny_dec(&o, p, n) : cy_puny_enc(&o, p, n);
    else if (!strcmp(a, "idna")) r = cy_idna(&o, p, n, dec);
    else if (!strcmp(a, "utf-8")) { r = cy_u8_ok(p, n); cy_add(&o, p, n); }
    else if (!strcmp(a, "utf-16le") || !strcmp(a, "utf-16be")) r = dec ? cy_u16_dec(&o, p, n, a[6] == 'b') : cy_u16_enc(&o, p, n, a[6] == 'b');
    else { cyt_err(c, "unknown encoding %s: use %s", a, names); goto end; }
    if (!r) { cyt_err(c, "the input is not valid %s", dec ? a : "for this encoding (text must be UTF-8; base58 takes up to 16 KB, punycode up to 1024 characters)"); goto end; }
    ok = cyt_emit(c, "", o.p ? o.p : (const uint8_t *)"", o.n, !dec && !strncmp(a, "utf", 3) ? 1 : 0, 0);
end: cy_free(&in); cy_free(&o); return ok;
}
/* hash, soma e MAC leem o arquivo em pedacos: qualquer tamanho */
typedef struct { int kind, alg; CyHash h; uint32_t s; } CyRun;      /* kind 0 hash, 1 crc32, 2 crc32c, 3 adler32, 4 crc16 */
static void cyt_run(CyRun *r, const uint8_t *p, size_t n) {
    if (r->kind == 0) cy_hash_add(&r->h, p, n); else if (r->kind == 3) r->s = cy_adler(r->s, p, n); else if (r->kind == 4) r->s = cy_crc16((uint16_t)r->s, p, n); else r->s = cy_crc32(r->s, p, n, r->kind == 1 ? 0xEDB88320u : 0x82F63B78u);
}
static int cyt_stream(CtCy *c, CyRun *r) {
    char *f = ct_str(c->js, c->end, "input_file"), *e = ct_str(c->js, c->end, "input_encoding"); int ok = 1;
    if (f && *f && cyt_enc_id(e) <= 0) {
        char abs[4300], err[1400]; FILE *fp = NULL; struct stat st; uint8_t *b = malloc(1 << 18); if (!b) die("sem memoria");
        if (!ct_f_abs(f, abs, sizeof abs, err, sizeof err)) { snprintf(c->out, c->cap, "%s", err); ok = 0; }
        else if (stat(abs, &st) != 0 || !S_ISREG(st.st_mode) || !(fp = fopen(abs, "rb"))) ok = cyt_err(c, "cannot read %s", abs);
        else { size_t n; while ((n = fread(b, 1, 1 << 18, fp)) > 0) cyt_run(r, b, n); if (ferror(fp)) ok = cyt_err(c, "cannot read %s", abs); }
        if (fp) fclose(fp);
        free(b);
    } else { CyBuf in = {0}; ok = cyt_input(c, &in, 0); if (ok) cyt_run(r, in.p, in.n); cy_free(&in); }
    free(f); free(e); return ok;
}
static const char CYT_HASHES[] = "sha256, sha224, sha384, sha512, sha512-224, sha512-256, sha3-224, sha3-256, sha3-384, sha3-512, shake128, shake256, blake2b, blake2s, md5 or sha1";
static int cyt_hash(CtCy *c) {
    if (!cyt_need(c, CYT_HASHES)) return 0;
    CyRun r = {0}; uint8_t *d; const int a = cy_hash_find(c->alg); if (a < 0) return cyt_err(c, "unknown hash %s: use %s", c->alg, CYT_HASHES);
    const long long len = ct_int(c->js, c->end, "length", 0); if (len && a < CYH_SHAKE128) return cyt_err(c, "length works only with shake128, shake256, blake2b and blake2s");
    if (len < 0 || len > (a >= CYH_BLAKE2B ? CY_HASH[a].out : 65536)) return cyt_err(c, "length must be from 1 to %d", a >= CYH_BLAKE2B ? CY_HASH[a].out : 65536);
    cy_hash_init_k(&r.h, a, (int)len, NULL, 0); if (!cyt_stream(c, &r)) return 0;
    d = malloc(len > 64 ? (size_t)len : 64); if (!d) die("sem memoria");
    if (CY_HASH[a].weak) cyt_say(c, "[insecure: %s is broken (collisions can be made); only to compare with an old value, never for security]\n", CY_HASH[a].name);
    const int n = cy_hash_end(&r.h, d), ok = cyt_emit(c, CY_HASH[a].name, d, (size_t)n, 1, 0); free(d); return ok;
}
static int cyt_checksum(CtCy *c) {
    static const char *const nm[5] = {"", "crc32", "crc32c", "adler32", "crc16"}; CyRun r = {0}; uint8_t b[4]; for (int i = 1; i < 5; i++) if (c->alg && !strcmp(c->alg, nm[i])) r.kind = i;
    if (!r.kind) return cyt_err(c, "algorithm must be crc32, crc32c, adler32 or crc16");
    r.s = r.kind == 3 ? 1 : r.kind == 4 ? 0xFFFF : 0; if (!cyt_stream(c, &r)) return 0;
    cy_w32be(b, r.s); return cyt_emit(c, nm[r.kind], r.kind == 4 ? b + 2 : b, r.kind == 4 ? 2 : 4, 1, 0);
}
static int cyt_mac(CtCy *c, uint8_t *mac) {      /* tamanho, ou 0 com o erro */
    static const char use[] = "hmac-sha256 (or hmac- with another hash), blake2b, blake2s or aes-cmac"; if (!cyt_need(c, use)) return 0;
    CyBuf k = {0}, in = {0}; CyRun r = {0}; int n = 0, a;
    if (!strncmp(c->alg, "hmac", 4) && (a = cy_hash_find(c->alg[4] == '-' ? c->alg + 5 : "sha256")) >= 0 && a < CYH_SHAKE128) {
        if (!cyt_key(c, &k)) goto end;
        CyHmac m; cy_hmac_init(&m, a, k.p, k.n); r.h = m.in; if (cyt_stream(c, &r)) { m.in = r.h; n = cy_hmac_end(&m, mac); if (CY_HASH[a].weak) c->warn = "HMAC with a broken hash; use hmac-sha256"; }
        cy_wipe(&m, sizeof m);
    } else if (!strcmp(c->alg, "blake2b") || !strcmp(c->alg, "blake2s")) {
        a = cy_hash_find(c->alg); if (!cyt_key(c, &k)) goto end;
        if (k.n > (size_t)CY_HASH[a].out) { cyt_err(c, "the key may have at most %d bytes", CY_HASH[a].out); goto end; }
        cy_hash_init_k(&r.h, a, 0, k.p, k.n); if (cyt_stream(c, &r)) n = cy_hash_end(&r.h, mac);
    } else if (!strcmp(c->alg, "aes-cmac")) {
        if (!cyt_key(c, &k)) goto end;
        if (k.n != 16 && k.n != 24 && k.n != 32) { cyt_err(c, "AES needs a key of 16, 24 or 32 bytes; this one has %zu", k.n); goto end; }
        if (cyt_input(c, &in, 0)) { cy_cmac(k.p, (int)k.n, in.p, in.n, mac); n = 16; }
    } else cyt_err(c, "unknown MAC %s: use %s", c->alg, use);
end: cy_free(&k); cy_free(&in); cy_wipe(&r, sizeof r); return n;
}
static int cyt_random(CtCy *c) {
    const long long n = ct_int(c->js, c->end, "length", 32); if (n < 1 || n > 1 << 20) return cyt_err(c, "length must be from 1 to 1048576 bytes");
    uint8_t *b = malloc((size_t)n); if (!b) die("sem memoria"); int ok = cy_random(b, (size_t)n) ? cyt_emit(c, "random bytes from the system", b, (size_t)n, 1, 1) : cyt_err(c, "the system gave no random bytes"); cy_wipe(b, (size_t)n); free(b); return ok;
}
static int cyt_derive(CtCy *c) {
    static const char use[] = "argon2id (passwords), scrypt, pbkdf2-sha256, pbkdf2-sha512, hkdf-sha256 or hkdf-sha512 (hkdf is for strong keys, not passwords)"; if (!cyt_need(c, use)) return 0;
    CyBuf pw = {0}, salt = {0}, info = {0}; int ok = 0, alg = -1, kind = 0; const char *a = c->alg; char *s = NULL; uint8_t *k = NULL; const long long len = ct_int(c->js, c->end, "length", 32); long long it = ct_int(c->js, c->end, "iterations", 0), mem = ct_int(c->js, c->end, "memory_kib", 65536), par = ct_int(c->js, c->end, "parallelism", 0);
    if (!strncmp(a, "argon2", 6) && (!strcmp(a + 6, "id") || !strcmp(a + 6, "i") || !strcmp(a + 6, "d"))) kind = 1; else if (!strcmp(a, "scrypt")) kind = 2;
    else if (!strncmp(a, "pbkdf2", 6) && (alg = cy_hash_find(a[6] == '-' ? a + 7 : "sha256")) >= 0 && alg < CYH_SHAKE128) kind = 3; else if (!strncmp(a, "hkdf", 4) && (alg = cy_hash_find(a[4] == '-' ? a + 5 : "sha256")) >= 0 && alg < CYH_SHAKE128) kind = 4;
    if (!kind) return cyt_err(c, "unknown derivation %s: use %s", a, use);
    if (len < 4 || len > 4096 || (kind == 4 && len > 255 * CY_HASH[alg].out)) return cyt_err(c, "length must be from 4 to %d bytes", kind == 4 && 255 * CY_HASH[alg].out < 4096 ? 255 * CY_HASH[alg].out : 4096);
    if (kind == 1) { if (!it) it = 3; if (!par) par = 4; if (it < 1 || it > 1000 || par < 1 || par > 64 || mem < 8 * par || mem > 1 << 20) return cyt_err(c, "argon2 limits: iterations 1 to 1000, parallelism 1 to 64, memory_kib from 8 x parallelism to 1048576"); }
    if (kind == 2) { if (!it) it = 131072; if (!par) par = 1; if (it < 2 || it > 1 << 20 || (it & (it - 1)) || par < 1 || par > 16) return cyt_err(c, "scrypt limits: iterations (N) a power of two up to 1048576, parallelism 1 to 16; the block size is 8"); }
    if (kind == 3) { if (!it) it = 600000; if (it < 1 || it > 100000000) return cyt_err(c, "iterations must be from 1 to 100000000"); }
    char *op = ct_str(c->js, c->end, "out"); const int has = op && *op; free(op); if (!has) return cyt_err(c, "the derived key is secret and is not shown in the conversation: give in out the path of a new file");
    s = ct_str(c->js, c->end, "salt"); if (s && *s) { if (!cy_hex_dec(&salt, (const uint8_t *)s, strlen(s))) { cyt_err(c, "salt must be in hex"); goto end; } }
    else if (kind != 4) { uint8_t r[16]; if (!cy_random(r, 16)) { cyt_err(c, "the system gave no random bytes"); goto end; } cy_add(&salt, r, 16); }
    if (kind == 1 && salt.n < 8) { cyt_err(c, "argon2 needs a salt of 8 bytes or more"); goto end; }
    if (!cyt_key(c, &pw)) goto end;
    cyt_optstr(c, "info", &info); k = malloc((size_t)len); if (!k) die("sem memoria");
    if (kind == 1) ok = cy_argon2(!strcmp(a + 6, "id") ? 2 : a[6] == 'i', pw.p, pw.n, salt.p, salt.n, NULL, 0, NULL, 0, (uint32_t)it, (uint32_t)mem, (uint32_t)par, k, (size_t)len);
    else if (kind == 2) ok = cy_scrypt(pw.p, pw.n, salt.p, salt.n, (uint64_t)it, 8, (int)par, k, (size_t)len);
    else if (kind == 3) { cy_pbkdf2(alg, pw.p, pw.n, salt.p, salt.n, (uint64_t)it, k, (size_t)len); ok = 1; } else ok = cy_hkdf(alg, pw.p, pw.n, salt.p, salt.n, info.p, info.n, k, (size_t)len);
    if (!ok) { cyt_err(c, "not enough memory for these parameters"); goto end; }
    if (kind < 4 && (alg == CYH_MD5 || alg == CYH_SHA1)) c->warn = "PBKDF2 with an old hash; use argon2id or pbkdf2-sha256";
    if (!(ok = cyt_emit(c, "derived key", k, (size_t)len, 1, 1))) goto end;
    { CyBuf h = {0}; cy_hex_enc(&h, salt.p, salt.n); cyt_say(c, "\nto derive it again: algorithm=%s length=%lld", a, len); if (h.n) cyt_say(c, " salt=%s", (char *)h.p); if (kind < 4) cyt_say(c, " iterations=%lld", it); if (kind == 1) cyt_say(c, " memory_kib=%lld", mem); if (kind < 3) cyt_say(c, " parallelism=%lld", par); cy_free(&h); }
end: cy_free(&pw); cy_free(&salt); cy_free(&info); free(s); if (k) cy_wipe(k, (size_t)len); free(k); return ok;
}
static int cyt_keygen(CtCy *c) {
    static const char use[] = "ed25519 (sign), x25519 (exchange, hpke), p256, p384, p521, secp256k1, rsa-2048, rsa-3072 or rsa-4096"; if (!cyt_need(c, use)) return 0;
    char *path = ct_str(c->js, c->end, "out"), pp[4300], abs[4300]; CyKey k; CyBuf pv = {0}, pb = {0}; int ok = 0; memset(&k, 0, sizeof k); struct stat st;
    if (!path || !*path) { cyt_err(c, "give in out the path of a new file for the private key; the public one goes next to it with .pub"); goto end; }
    snprintf(pp, sizeof pp, "%s.pub", path); { char e[1400]; if (ct_f_abs(pp, abs, sizeof abs, e, sizeof e) && stat(abs, &st) == 0) { cyt_err(c, "%s already exists; choose another name in out", abs); goto end; } }
    const int r = cy_key_gen(&k, !strcmp(c->alg, "secp256r1") ? "p256" : c->alg); if (r != 1) { cyt_err(c, r ? "unknown key type %s: use %s" : "the system gave no random bytes%s%s", r ? c->alg : "", r ? use : ""); goto end; }
    cy_key_wr_priv(&pv, &k); cy_key_wr_pub(&pb, &k);
    if (!cyt_write(c, path, pv.p, pv.n, 1, abs, sizeof abs)) goto end;
    cyt_say(c, "private key (PKCS#8 PEM, no password) written to %s, readable only by the owner; not shown here\n", abs);
    char keep[4300]; snprintf(keep, sizeof keep, "%s", abs); if (!cyt_write(c, pp, pb.p, pb.n, 0, abs, sizeof abs)) { remove(keep); goto end; }
    cyt_say(c, "public key written to %s:\n%s", abs, (char *)pb.p); ok = 1;
end: cy_key_free(&k); cy_free(&pv); cy_free(&pb); free(path); return ok;
}
static int cyt_classic_id(const char *a) { for (int i = 0; i < CYS_N; i++) if (a && !strcmp(a, CY_CLASSIC[i])) return i; return -1; }
static int cyt_cipher(CtCy *c, int dec) {
    static const char use[] = "aes-gcm, aes-gcm-siv, aes-ccm, chacha20-poly1305, xchacha20-poly1305, aes-kw, hpke, rsa-oaep-sha256; without authentication: aes-cbc, aes-ctr, aes-xts, aes-ecb; to study: caesar, rot13, rot47, atbash, affine, vigenere, beaufort, playfair, railfence, columnar, xor, rc4"; if (!cyt_need(c, use)) return 0;
    const char *a = c->alg, *e = NULL; CyBuf in = {0}, o = {0}, k = {0}, aad = {0}, info = {0}; CyKey K; int ok = 0, alg = -1; memset(&K, 0, sizeof K);
    const int cl = cyt_classic_id(a);
    if (cl >= 0) {
        const int bin = cl == CYS_XOR || cl == CYS_RC4; char *s = ct_str(c->js, c->end, "study_key"); if (cyt_input(c, &in, dec && bin ? 1 : 0)) {
            if (s && bin && !strncmp(s, "hex:", 4)) { if (!cy_hex_dec(&k, (uint8_t *)s + 4, strlen(s) - 4)) e = "study_key after hex: is not valid hex"; } else if (s) cy_str(&k, s);
            if (!k.p) cy_room(&k, 0)[0] = 0;
            if (!e) e = cy_classic(cl, in.p, in.n, k.p, k.n, dec, &o);
            if (e) cyt_err(c, "%s", e); else { cyt_say(c, "[insecure: %s is a classical cipher, only to study; it hides nothing]\n", a); ok = cyt_emit(c, "", o.p ? o.p : k.p, o.n, bin && !dec ? 1 : 0, 0); } }
        free(s); goto end;
    }
    for (int i = 0; i < CYA_N; i++) if (!strcmp(a, CY_CIPH[i].name)) alg = i;
    const int hp = !strncmp(a, "hpke", 4), oa = !strncmp(a, "rsa-oaep", 8), h = oa ? cy_hash_find(a[8] == '-' ? a + 9 : "sha256") : 0;
    if (alg < 0 && !hp && !(oa && h >= CYH_SHA256 && h <= CYH_SHA512)) { cyt_err(c, "unknown cipher %s: use %s", a, use); goto end; }
    if (dec || alg == CYA_KW) { char *op = ct_str(c->js, c->end, "out"); const int has = op && *op; free(op); if (dec && !has) { cyt_err(c, "decrypted data is not shown in the conversation: give in out the path of a new file (read it later only if the user wants it shown)"); goto end; } }
    if (hp || oa) { if (dec ? !cyt_priv(c, &K) : !cyt_pub(c, &K)) goto end; if (K.type != (hp ? CYK_X : CYK_RSA)) { cyt_err(c, hp ? "hpke needs an x25519 key" : "rsa-oaep needs an RSA key"); goto end; } if (oa && K.rsa->bits < 2048) { cyt_err(c, "RSA keys below 2048 bits are not accepted"); goto end; } }
    else { if (!cyt_key(c, &k)) goto end; if ((e = cy_ciph_key(alg, (int)(k.n > 999 ? 999 : k.n)))) { cyt_err(c, "%s; this one has %zu. Make one with action=random length=32, or derive it from a password with action=derive", e, k.n); goto end; } }
    if (!cyt_input(c, &in, dec ? 2 : 0)) goto end;
    cyt_optstr(c, "aad", &aad); cyt_optstr(c, "info", &info);
    if (alg >= 0 && aad.n && (alg >= CYA_KW)) { cyt_err(c, "%s does not authenticate, so aad has no effect; use aes-gcm", a); goto end; }
    if (hp) e = dec ? cy_hpke_open(K.d, info.p, info.n, aad.p, aad.n, in.p, in.n, &o) : cy_hpke_seal(K.pub, info.p, info.n, aad.p, aad.n, in.p, in.n, &o);
    else if (oa) { uint8_t *d = cy_room(&o, 512); if (dec) { if (!cy_oaep_dec(K.rsa, h, aad.p, aad.n, in.p, in.n, &o)) e = CY_BADTAG; } else if (cy_oaep_enc(K.rsa, h, aad.p, aad.n, in.p, in.n, d)) o.n = (size_t)cy_rsa_len(K.rsa); else e = "the message is too long for RSA-OAEP: encrypt a random key with it and the data with aes-gcm, or use hpke"; }
    else e = dec ? cy_open(alg, k.p, (int)k.n, aad.p, aad.n, in.p, in.n, &o) : cy_seal(alg, k.p, (int)k.n, aad.p, aad.n, in.p, in.n, &o);
    if (e) { cyt_err(c, "%s", e); goto end; }
    if (alg >= 0 && !CY_CIPH[alg].auth) c->warn = alg == CYA_ECB ? "ECB shows repeated blocks and does not detect changes; use aes-gcm" : "this mode does not detect changes to the data; use aes-gcm or chacha20-poly1305";
    static char lab[120]; const int N = alg >= 0 ? CY_CIPH[alg].nonce : 0, T = alg >= 0 ? CY_CIPH[alg].tag : 0;
    if (dec) snprintf(lab, sizeof lab, "decrypted"); else if (hp) snprintf(lab, sizeof lab, "encrypted (ephemeral public key 32 bytes, ciphertext, tag 16 bytes)"); else if (alg >= 0 && alg != CYA_KW && N) snprintf(lab, sizeof lab, T ? "encrypted (nonce %d bytes, ciphertext, tag %d bytes)" : "encrypted (nonce %d bytes, ciphertext)", N, T); else snprintf(lab, sizeof lab, "encrypted");
    ok = cyt_emit(c, lab, o.p, o.n, 2, dec);
end: cy_free(&in); cy_free(&o); cy_free(&k); cy_free(&aad); cy_free(&info); cy_key_free(&K); return ok;
}
/* assinatura: o esquema sai da chave, com algorithm para escolher entre os do mesmo tipo. 1 ed25519, 2 ecdsa, 3 schnorr, 4 pss, 5 pkcs1 */
static int cyt_scheme(CtCy *c, const CyKey *k, int *hash) {
    const char *a = c->alg && *c->alg ? c->alg : ""; char kn[24]; cy_key_name(k, kn, sizeof kn); int s = 0; const char *h = NULL;
    if (k->type == CYK_ED) s = !*a || !strcmp(a, "ed25519") ? 1 : 0;
    else if (k->type == CYK_EC) { *hash = CY_CURVES[k->curve].hash; if (!*a || !strcmp(a, "ecdsa") || !strcmp(a, kn)) s = 2; else if (!strncmp(a, "schnorr", 7) && k->curve == CYC_K256) s = 3; else if (!strncmp(a, "ecdsa-", 6)) { s = 2; h = a + 6; if (!strcmp(h, kn)) h = NULL; } }
    else if (k->type == CYK_RSA) { *hash = CYH_SHA256; if (!*a || !strncmp(a, "rsa-pss", 7)) { s = 4; h = *a && a[7] == '-' ? a + 8 : NULL; } else if (!strncmp(a, "rsa-pkcs1", 9)) { s = 5; h = a[9] == '-' ? a + 10 : NULL; } else if (!strcmp(a, "rsa")) s = 4; }
    if (h) { *hash = cy_hash_find(h); if (*hash != CYH_SHA256 && *hash != CYH_SHA384 && *hash != CYH_SHA512) s = 0; }
    if (!s) return cyt_err(c, "%s does not work with this key (%s). ed25519 keys: ed25519; p256, p384, p521: ecdsa-sha256, -sha384, -sha512; secp256k1: ecdsa or schnorr; RSA: rsa-pss-sha256 or rsa-pkcs1-sha256 (also sha384, sha512)", *a ? a : "signing", kn);
    if (k->type == CYK_RSA && k->rsa->bits < 2048) c->warn = "RSA below 2048 bits is weak";
    return s;
}
static const char *const CYT_SCH[6] = {"", "ed25519", "ecdsa", "schnorr (BIP 340)", "rsa-pss", "rsa-pkcs1"};
static int cyt_sign(CtCy *c) {
    CyKey k; CyBuf in = {0}, o = {0}; uint8_t h[64], sig[512]; int hash = 0, s = 0, r = 0, ok = 0; size_t n = 64; if (!cyt_priv(c, &k)) return 0;
    if (!(s = cyt_scheme(c, &k, &hash)) || !cyt_input(c, &in, 0)) goto end;
    if (k.type == CYK_RSA && k.rsa->bits < 2048) { cyt_err(c, "RSA keys below 2048 bits are not accepted for signing"); goto end; }
    const int hn = s == 1 || s == 3 ? 0 : cy_hash(hash, in.p, in.n, h);
    if (s == 1) { cy_ed_sign(k.d, in.p, in.n, sig); r = 1; }
    else if (s == 2) { const CyCurve *cv = cy_curve(k.curve); r = cy_ecdsa_sign(cv, k.d, hash, h, (size_t)hn, sig); if (r) { cy_sig_der(&o, sig, (size_t)cv->fb); n = o.n; memcpy(sig, o.p, n); } }
    else if (s == 3) { uint8_t aux[32]; r = cy_random(aux, 32) && cy_schnorr_sign(k.d, in.p, in.n, aux, sig); } else { n = (size_t)cy_rsa_len(k.rsa); r = s == 4 ? cy_pss_sign(k.rsa, hash, h, sig) : cy_p15_sign(k.rsa, hash, h, sig); }
    if (!r) { cyt_err(c, "signing failed"); goto end; }
    char lab[80]; snprintf(lab, sizeof lab, "signature (%s%s%s%s)", CYT_SCH[s], hn ? "-" : "", hn ? CY_HASH[hash].name : "", s == 2 ? ", DER" : ""); ok = cyt_emit(c, lab, sig, n, 2, 0);
end: cy_key_free(&k); cy_free(&in); cy_free(&o); return ok;
}
static int cyt_verify(CtCy *c) {
    char *ss = ct_str(c->js, c->end, "signature"); CyBuf sg = {0}, in = {0}; CyKey k; memset(&k, 0, sizeof k); int ok = 0, v = 0, hash = 0, s = 0; uint8_t h[64], rs[132]; const char *how = "";
    if (!ss || !*ss) { cyt_err(c, "signature is missing (the signature or MAC, in hex or base64)"); goto end; }
    if (!cy_hex_dec(&sg, (uint8_t *)ss, strlen(ss))) { cy_free(&sg); if (!cy_b64_dec(&sg, (uint8_t *)ss, strlen(ss))) { cyt_err(c, "signature is not valid hex or base64"); goto end; } }
    if (c->alg && (!strncmp(c->alg, "hmac", 4) || !strncmp(c->alg, "blake2", 6) || !strcmp(c->alg, "aes-cmac"))) { const int n = cyt_mac(c, h); if (!n) goto end; v = sg.n == (size_t)n && cy_eq(h, sg.p, sg.n); how = c->alg; cy_wipe(h, 64); }
    else {
        if (!cyt_pub(c, &k) || !(s = cyt_scheme(c, &k, &hash)) || !cyt_input(c, &in, 0)) goto end;
        const int hn = s == 1 || s == 3 ? 0 : cy_hash(hash, in.p, in.n, h); how = CYT_SCH[s];
        if (s == 1) v = sg.n == 64 && cy_ed_verify(k.pub, in.p, in.n, sg.p);
        else if (s == 2) { const CyCurve *cv = cy_curve(k.curve); const size_t f = (size_t)cv->fb; if (sg.n == 2 * f && !cy_sig_raw(sg.p, sg.n, rs, f)) memcpy(rs, sg.p, 2 * f), v = 1; else v = cy_sig_raw(sg.p, sg.n, rs, f); v = v && cy_ecdsa_verify(cv, k.pub, k.pn, h, (size_t)hn, rs); }
        else if (s == 3) v = sg.n == 64 && cy_schnorr_verify(k.pub + 1, in.p, in.n, sg.p); else v = s == 4 ? cy_pss_verify(k.rsa, hash, h, sg.p, sg.n) : cy_p15_verify(k.rsa, hash, h, sg.p, sg.n);
    }
    cyt_say(c, v ? "VALID: the %s signature matches the data and the key" : "INVALID: the %s signature does not match (other data, other key, or a damaged signature)", how); ok = 1;
end: free(ss); cy_free(&sg); cy_free(&in); cy_key_free(&k); return ok;
}
static int cyt_exchange(CtCy *c) {
    CyKey a, b; uint8_t z[66]; int ok = 0; if (!cyt_priv(c, &a)) return 0;
    if (!cyt_pub(c, &b)) { cy_key_free(&a); return 0; }
    if (a.type != b.type || a.curve != b.curve || (a.type != CYK_X && a.type != CYK_EC)) cyt_err(c, "exchange needs two keys of the same kind: x25519, p256, p384, p521 or secp256k1");
    else if (!(a.type == CYK_X ? cy_x25519(z, a.d, b.pub) : cy_ecdh(cy_curve(a.curve), a.d, b.pub, b.pn, z))) cyt_err(c, "the public key is not valid (low order point)");
    else { ok = cyt_emit(c, "shared secret", z, a.type == CYK_X ? 32 : (size_t)cy_curve(a.curve)->fb, 1, 1); if (ok) cyt_say(c, "\nThis is the raw secret: pass it through action=derive algorithm=hkdf-sha256 before using it as a key."); }
    cy_wipe(z, sizeof z); cy_key_free(&a); cy_key_free(&b); return ok;
}
static int cyt_h2c(CtCy *c) {
    CyBuf in = {0}, d = {0}, o = {0}; int ok = 0; if (!cyt_need(c, "p256, p384, p521, secp256k1 or ed25519")) return 0;
    int id = -1; for (int i = 0; i < CYC_N; i++) if (!strcmp(c->alg, CY_CURVES[i].name)) id = i;
    const int ed = !strcmp(c->alg, "ed25519"); if (id < 0 && !ed) return cyt_err(c, "algorithm must be p256, p384, p521, secp256k1 or ed25519");
    cyt_optstr(c, "info", &d); if (!d.n) { cyt_err(c, "info is missing: the domain separation tag, a fixed text that names your application and the suite"); goto end; }
    if (!cyt_input(c, &in, 0)) goto end;
    if (ed) { CyEd P; uint8_t b[32]; cy_h2c_ed(in.p, in.n, d.p, d.n, &P); cy_ed_enc(&P, b); cy_say_hex(&o, "point (encoded, little-endian) = ", b, 32); } else { CyPt P; cy_h2c(cy_curve(id), in.p, in.n, d.p, d.n, &P); cy_say_pt(cy_curve(id), &o, "point:", &P); }
    cyt_say(c, "suite: %s\n%s", ed ? "edwards25519_XMD:SHA-512_ELL2_RO_" : id == CYC_P256 ? "P256_XMD:SHA-256_SSWU_RO_" : id == CYC_P384 ? "P384_XMD:SHA-384_SSWU_RO_" : id == CYC_P521 ? "P521_XMD:SHA-512_SSWU_RO_" : "secp256k1_XMD:SHA-256_SSWU_RO_", (char *)o.p); ok = 1;
end: cy_free(&in); cy_free(&d); cy_free(&o); return ok;
}
static int cyt_study(CtCy *c, int point) {
    if (!cyt_need(c, point ? "p256, p384, p521, secp256k1 or ed25519" : "a curve (its prime is used) or an odd modulus as a number")) return 0;
    char *op = ct_str(c->js, c->end, "operation"), *a = ct_str(c->js, c->end, "input"), *b = ct_str(c->js, c->end, "input2"), *k = ct_str(c->js, c->end, "scalar"); CyBuf o = {0};
    const char *e = point ? cy_point(c->alg, op ? op : "info", a && *a ? a : NULL, b && *b ? b : NULL, k && *k ? k : NULL, &o) : cy_field(c->alg, op ? op : "", a && *a ? a : NULL, b && *b ? b : NULL, &o);
    if (e) cyt_err(c, "%s", e); else cyt_say(c, "%s", (char *)o.p);
    free(op); free(a); free(b); free(k); cy_free(&o); return !e;
}
static int cyt_failure(CtCy *c) {
    for (int i = 0; i < CY_NFAIL; i++) if (c->alg && !strcmp(c->alg, CY_FAIL[i].name)) { CyBuf o = {0}; const int r = CY_FAIL[i].fn(&o); if (r) cyt_say(c, "%s[toy data made for this demonstration]", (char *)o.p); else cyt_err(c, "the demonstration did not work: %s", o.p ? (char *)o.p : ""); cy_free(&o); return r; }
    char l[400]; size_t n = 0; for (int i = 0; i < CY_NFAIL; i++) n += (size_t)snprintf(l + n, sizeof l - n, "%s%s", i ? ", " : "", CY_FAIL[i].name);
    return cyt_err(c, "algorithm must be one of: %s", l);
}
static const char CYT_LIST[] =
    "encode, decode: hex, base32, base32hex, base58, base58check, base64, base64url, base85, ascii85, url, url-form, punycode, idna, utf-8, utf-16le, utf-16be\n"
    "compress, decompress: gzip, zlib, deflate\nchecksum: crc32, crc32c, adler32, crc16\n"
    "hash: sha224, sha256, sha384, sha512, sha512-224, sha512-256, sha3-224, sha3-256, sha3-384, sha3-512, shake128, shake256, blake2b, blake2s; insecure: md5, sha1\n"
    "mac: hmac-<hash>, blake2b, blake2s, aes-cmac\nderive: argon2id, argon2i, argon2d, scrypt, pbkdf2-<hash>, hkdf-<hash>\n"
    "keygen: ed25519, x25519, p256, p384, p521, secp256k1, rsa-2048, rsa-3072, rsa-4096\n"
    "encrypt, decrypt: aes-gcm, aes-gcm-siv, aes-ccm, chacha20-poly1305, xchacha20-poly1305, aes-kw (wraps keys), hpke (to an x25519 public key), rsa-oaep-sha256 (also sha384, sha512)\n"
    "  no authentication: aes-cbc, aes-ctr, aes-xts, aes-ecb\n"
    "  insecure, to study (study_key): caesar, rot13, rot47, atbash, affine, vigenere, beaufort, playfair, railfence, columnar, xor, rc4\n"
    "sign, verify: ed25519, ecdsa (p256, p384, p521, secp256k1), schnorr (secp256k1), rsa-pss-<hash>, rsa-pkcs1-<hash>; verify also takes the MACs\n"
    "exchange: x25519, p256, p384, p521, secp256k1 (from the keys)\nhash-to-curve: p256, p384, p521, secp256k1, ed25519\n"
    "field: operations modulo a curve's prime or any odd modulus\npoint: p256, p384, p521, secp256k1, ed25519\nfailure: ecdsa-nonce-reuse, aead-nonce-reuse, cbc-padding-oracle, ecb-patterns, hash-length-extension, rsa-crt-fault, rsa-close-primes, rsa-small-exponent, invalid-curve, md5-collision\n"
    "The code is not audited and constant time is not guaranteed.";
static int cyt_zip(CtCy *c, int dec) {
    const int f = !c->alg || !*c->alg || !strcmp(c->alg, "gzip") ? CYZ_GZIP : !strcmp(c->alg, "zlib") ? CYZ_ZLIB : !strcmp(c->alg, "deflate") ? CYZ_RAW : -1; if (f < 0) return cyt_err(c, "algorithm must be gzip, zlib or deflate");
    CyBuf in = {0}, o = {0}; int ok = 0;
    if (cyt_input(c, &in, dec ? 2 : 0)) { const char *e = NULL; if (dec) e = cy_decompress(&o, in.p, in.n, f); else cy_compress(&o, in.p, in.n, f); if (e) cyt_err(c, "%s", e); else { ok = cyt_emit(c, dec ? "" : "compressed", o.p ? o.p : in.p, o.n, dec ? 0 : 2, 0); if (ok && !dec) cyt_say(c, "\n%zu bytes became %zu", in.n, o.n); } }
    cy_free(&in); cy_free(&o); return ok;
}
static int cy_tool_on(void) { const char *e = getenv("KATANA_CRYPTO"); return !(e && !strcmp(e, "0")); }      /* KATANA_CRYPTO=0 tira a ferramenta */
static void ct_crypto(const char *js, const char *end, char *out, size_t cap) {
    CtCy c = { js, end, out, cap, ct_str(js, end, "action"), ct_str(js, end, "algorithm"), ct_str(js, end, "output_encoding"), NULL }; const char *a = c.action ? c.action : ""; uint8_t mac[64]; int n, ok = 0; out[0] = 0;
    if (!cy_tool_on()) { cyt_err(&c, "the Crypto tool is turned off (KATANA_CRYPTO=0)"); goto end; }
    if (c.alg && strncmp(c.alg, "0x", 2)) for (char *q = c.alg; *q; q++) *q = (char)tolower((unsigned char)*q);
    if (c.alg) for (char *q = c.alg; (q = strstr(q, "sha-")); ) memmove(q + 3, q + 4, strlen(q + 4) + 1);      /* SHA-256 e P-256 como nos textos */
    if (c.alg && !strncmp(c.alg, "p-", 2) && isdigit((unsigned char)c.alg[2])) memmove(c.alg + 1, c.alg + 2, strlen(c.alg + 2) + 1);
    if (!strcmp(a, "encode") || !strcmp(a, "decode")) ok = cyt_codec(&c, a[0] == 'd');
    else if (!strcmp(a, "compress") || !strcmp(a, "decompress")) ok = cyt_zip(&c, a[0] == 'd');
    else if (!strcmp(a, "hash")) ok = cyt_hash(&c); else if (!strcmp(a, "checksum")) ok = cyt_checksum(&c);
    else if (!strcmp(a, "mac") || !strcmp(a, "hmac")) { if ((n = cyt_mac(&c, mac))) ok = cyt_emit(&c, c.alg, mac, (size_t)n, 1, 0); }
    else if (!strcmp(a, "random")) ok = cyt_random(&c); else if (!strcmp(a, "derive")) ok = cyt_derive(&c); else if (!strcmp(a, "keygen")) ok = cyt_keygen(&c);
    else if (!strcmp(a, "encrypt") || !strcmp(a, "decrypt")) ok = cyt_cipher(&c, a[0] == 'd');
    else if (!strcmp(a, "sign")) ok = cyt_sign(&c); else if (!strcmp(a, "verify")) ok = cyt_verify(&c); else if (!strcmp(a, "exchange")) ok = cyt_exchange(&c);
    else if (!strcmp(a, "hash-to-curve")) ok = cyt_h2c(&c); else if (!strcmp(a, "field")) ok = cyt_study(&c, 0); else if (!strcmp(a, "point")) ok = cyt_study(&c, 1);
    else if (!strcmp(a, "failure")) ok = cyt_failure(&c); else if (!strcmp(a, "list")) cyt_say(&c, "%s", CYT_LIST);
    else if (!strcmp(a, "selftest")) { CyBuf o = {0}; const int bad = cy_selftest(&o); cyt_say(&c, "%s%s", bad ? "error: " : "", (char *)o.p); cy_free(&o); }
    else cyt_err(&c, "action must be list, encode, decode, compress, decompress, checksum, hash, mac, random, derive, keygen, encrypt, decrypt, sign, verify, exchange, hash-to-curve, field, point, failure or selftest");
    if (ok && c.warn) cyt_say(&c, "\n[insecure: %s]", c.warn);
end: free(c.action); free(c.alg); free(c.oenc);
}
