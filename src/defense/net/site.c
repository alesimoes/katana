/* ---------- defense/net/site.c: certificado, versoes do TLS e cabecalhos de seguranca de um site do proprio usuario ----------
 * Conferencia ativa minima: um GET e quatro cumprimentos TLS (um por versao), sem seguir redirecionamento, no endereco que foi mostrado na confirmacao. Fora de
 * localhost so roda com own=true E com o sim do usuario na hora (nd_ask; sem teclado nem interface a resposta e nao). Nao percorre portas nem enderecos. */
static int nd_ask(const char *what, const char *detail);      /* tool.c (agent_confirm) ou o teste */
static int nd_csp(const char *csp, const char *dir, NdS *v) {      /* valor de uma diretiva */
    const size_t k = strlen(dir); for (const char *p = csp; *p;) { while (*p == ' ' || *p == ';') p++; const size_t l = strcspn(p, ";"); if (l >= k && !strncasecmp(p, dir, k) && (l == k || p[k] == ' ')) { v->p = p + k; v->n = l - k; return 1; } p += l; } return 0;
}
static void nd_headers(NdRep *r, const char *s, size_t n, int https, int local) {      /* a ultima resposta do texto (linha de status e cabecalhos) */
    const char *p = s, *e = s + n, *l; size_t ln; NdS v; char t[4000]; int st = 0; const char *from = s;
    while (nd_line(&p, e, &l, &ln)) if (ln > 8 && !strncmp(l, "HTTP/", 5)) { from = l; const char *q = memchr(l, ' ', ln); st = q ? atoi(q + 1) : 0; } 
    n = (size_t)(e - from); s = from; if (st) au_fmt(&r->head, "Answer: status %d. ", st); if (nd_hdr(s, n, "Location:", &v)) au_fmt(&r->head, "It redirects to %s (not followed: check that address separately if it is yours). ", nd_clean(v.p, v.n, 160)); au_str(&r->head, "\n");
    const int redir = st >= 300 && st < 400, html = nd_hdr(s, n, "Content-Type:", &v) ? nd_has_ci(v.p, v.n, "html") : 1; char csp[4000] = "";
    #define ND_H(k, buf) (nd_hdr(s, n, k, &v) ? (snprintf(buf, sizeof buf, "%.*s", (int)v.n, v.p), 1) : 0)
    if (https) { if (!ND_H("Strict-Transport-Security:", t)) nd_add(r, local ? ND_INFO : ND_MED, "The browser is not told to use only HTTPS", "Strict-Transport-Security: max-age=31536000; includeSubDomains (start with a short max-age; every subdomain must have HTTPS)", "no Strict-Transport-Security"); else { const char *m = strcasestr(t, "max-age"); const long long a = m ? atoll(m + 7 + strspn(m + 7, " =\"")) : 0; if (a < 15552000) nd_add(r, ND_LOW, "The HTTPS-only period is short", "max-age of at least 15552000 (180 days)", "max-age=%lld", a); else nd_ok(r, "HTTPS-only for %lld days", a / 86400); } }
    else if (!local) { NdS lo; if (redir && nd_hdr(s, n, "Location:", &lo) && lo.n > 8 && !strncasecmp(lo.p, "https://", 8)) nd_ok(r, "plain HTTP redirects to HTTPS"); else nd_add(r, ND_HIGH, "The site answers without encryption", "Redirect every http address to https, and set HSTS there.", "status %d over http", st); }
    if (html && !redir) {
        const int has = ND_H("Content-Security-Policy:", csp); if (!has) { nd_add(r, ND_MED, "No Content-Security-Policy", "Start with Content-Security-Policy-Report-Only: default-src 'self'; script-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'self', fix what breaks, then enforce it.", "%s", ND_H("Content-Security-Policy-Report-Only:", t) ? "only the report version is present" : "header missing"); }
        else { NdS d; char sc[1500] = ""; if (nd_csp(csp, "script-src", &d) || nd_csp(csp, "default-src", &d)) { snprintf(sc, sizeof sc, "%.*s", (int)d.n, d.p); const int nonce = strstr(sc, "'nonce-") || strstr(sc, "'sha256-") || strstr(sc, "'sha384-") || strstr(sc, "'strict-dynamic'"); if (strstr(sc, "'unsafe-inline'") && !nonce) nd_add(r, ND_MED, "The policy allows inline scripts", "Use a nonce per answer or hashes in place of 'unsafe-inline'.", "script-src%s", nd_cs(sc, 160)); if (strstr(sc, " *") && !strstr(sc, "'strict-dynamic'")) nd_add(r, ND_MED, "The policy allows scripts from any site", "List the origins you use.", "script-src%s", nd_cs(sc, 160)); if (strstr(sc, "'unsafe-eval'")) nd_add(r, ND_LOW, "The policy allows eval", "Remove 'unsafe-eval' and the library that needs it.", "script-src"); } else nd_add(r, ND_MED, "The policy does not limit scripts", "Add script-src or default-src.", "no script-src or default-src"); if (!nd_csp(csp, "base-uri", &d)) nd_add(r, ND_LOW, "The policy leaves the base address free", "Add base-uri 'none'.", "no base-uri"); if (!r->n) nd_ok(r, "Content-Security-Policy present"); }
        NdS d; if (!nd_csp(csp, "frame-ancestors", &d) && !ND_H("X-Frame-Options:", t)) nd_add(r, ND_LOW, "Other sites can put yours in a frame (clickjacking)", "frame-ancestors 'self' in the policy", "no frame-ancestors and no X-Frame-Options"); else nd_ok(r, "framing is limited");
        if (!ND_H("Referrer-Policy:", t)) nd_add(r, ND_INFO, "No Referrer-Policy", "Referrer-Policy: strict-origin-when-cross-origin (current browsers already do this)", "header missing");
        if (!ND_H("Permissions-Policy:", t)) nd_add(r, ND_INFO, "No Permissions-Policy", "Permissions-Policy: camera=(), microphone=(), geolocation=()", "header missing");
    }
    if (!redir) { if (!ND_H("X-Content-Type-Options:", t) || strcasecmp(t, "nosniff")) nd_add(r, ND_LOW, "The browser may guess the type of a file", "X-Content-Type-Options: nosniff", "header missing"); else nd_ok(r, "nosniff"); }
    if (ND_H("Access-Control-Allow-Origin:", t)) { char c[40] = ""; ND_H("Access-Control-Allow-Credentials:", c); if (!strcmp(t, "*")) nd_add(r, ND_LOW, "Any site can read this answer", "Fine for public data; otherwise list the origins.", "Access-Control-Allow-Origin: *"); else if (!strcasecmp(c, "true")) nd_add(r, ND_INFO, "Another origin can read answers with the user's session", "Confirm that the origin is compared with a list and not copied from the request.", "%s with credentials", nd_cs(t, 100)); }
    if ((ND_H("Server:", t) && strpbrk(t, "0123456789")) || ND_H("X-Powered-By:", t) || ND_H("X-AspNet-Version:", t)) nd_add(r, ND_LOW, "The answer tells the program and version", "Remove it (server_tokens off, expose_php off, app.disable('x-powered-by')). It does not replace updating.", "%s", nd_cs(t, 100));
    p = s; int ck = 0; while (nd_line(&p, e, &l, &ln)) { if (!ln) break; if (ln < 12 || strncasecmp(l, "Set-Cookie:", 11)) continue; ck++; char c[2000]; snprintf(c, sizeof c, "%.*s", (int)(ln - 11), l + 11); char *q = c; while (*q == ' ') q++; const size_t nl = strcspn(q, "=;"); const char *at = strchr(q, ';'); AuB m = {0}; if (https && !(at && strcasestr(at, "secure"))) au_str(&m, " Secure"); if (!(at && strcasestr(at, "httponly"))) au_str(&m, " HttpOnly"); if (!(at && strcasestr(at, "samesite"))) au_str(&m, " SameSite"); if (m.n) nd_add(r, ND_MED, "A cookie without protection attributes", "Add them if this is a session cookie: Secure; HttpOnly; SameSite=Lax (AuthRef session).", "%.*s: missing%s", (int)(nl > 60 ? 60 : nl), nd_clean(q, nl, 60), (char *)m.p); au_free(&m); }
    if (ck) nd_na(r, "cookies set after login: this check does not log in");
}
/* ---- TLS: um ClientHello feito a mao por versao, so para saber se o servidor aceita ---- */
#ifdef _WIN32
#define nd_sclose(s) closesocket((SOCKET)(s))
#define nd_spoll(p, n, ms) WSAPoll((p), (n), (ms))
#define SOCK_CLOEXEC 0
#define SOCK_NONBLOCK 0
#define MSG_NOSIGNAL 0
static int nd_going(int s, int rc) { (void)s; return rc && WSAGetLastError() == WSAEWOULDBLOCK; }
#else
#define nd_sclose(s) close(s)
#define nd_spoll(p, n, ms) poll((p), (n), (ms))
static int nd_going(int s, int rc) { (void)s; return rc && errno == EINPROGRESS; }
#endif
static int nd_connect(const NdIp *ip, int port, int ms) {
    struct sockaddr_in6 a = {0}; struct sockaddr_in b = {0}; const int v4 = nd_is4(ip); const int s = (int)socket(v4 ? AF_INET : AF_INET6, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (s < 0) return -1;
#ifdef _WIN32
    { u_long nb = 1; ioctlsocket((SOCKET)s, FIONBIO, &nb); }
#endif
    b.sin_family = AF_INET; b.sin_port = htons((uint16_t)port); memcpy(&b.sin_addr, ip->b + 12, 4); a.sin6_family = AF_INET6; a.sin6_port = htons((uint16_t)port); memcpy(&a.sin6_addr, ip->b, 16);
    const int rc = connect(s, v4 ? (struct sockaddr *)&b : (struct sockaddr *)&a, v4 ? sizeof b : sizeof a); if (rc && !nd_going(s, rc)) { nd_sclose(s); return -1; }
    struct pollfd p = { s, POLLOUT, 0 }; int e = 0; socklen_t l = sizeof e; if (nd_spoll(&p, 1, ms) != 1 || getsockopt(s, SOL_SOCKET, SO_ERROR, (void *)&e, &l) || e) { nd_sclose(s); return -1; } return s;
}
static int nd_tls_try(const NdIp *ip, int port, const char *host, int ver) {      /* 1 aceita a versao, 0 recusa, -1 sem resposta */
    AuB h = {0}, r = {0}, x = {0}; NdIp dummy; const int named = !nd_ip_parse(host, strlen(host), &dummy);
    if (named) { const size_t n = strlen(host); au_be(&x, 0, 2); au_be(&x, n + 5, 2); au_be(&x, n + 3, 2); au_be(&x, 0, 1); au_be(&x, n, 2); au_add(&x, host, n); }
    au_add(&x, "\0\x0a\0\x08\0\x06\0\x1d\0\x17\0\x18\0\x0b\0\x02\x01\0", 18); if (ver >= 0x0303) au_add(&x, "\0\x0d\0\x12\0\x10\x04\x03\x08\x04\x04\x01\x05\x03\x08\x05\x05\x01\x08\x06\x06\x01", 22);
    if (ver == 0x0304) { au_add(&x, "\0\x2b\0\x03\x02\x03\x04\0\x33\0\x26\0\x24\0\x1d\0\x20", 17); uint8_t k[32]; if (getrandom(k, 32, 0) != 32) memset(k, 9, 32); k[31] &= 127; au_add(&x, k, 32); }
    static const uint8_t C13[] = { 0x13, 1, 0x13, 2, 0x13, 3 }, C12[] = { 0xc0, 0x2f, 0xc0, 0x2b, 0xc0, 0x30, 0xc0, 0x2c, 0xcc, 0xa8, 0xcc, 0xa9, 0xc0, 0x13, 0xc0, 0x14, 0xc0, 9, 0xc0, 10, 0, 0x9c, 0, 0x9d, 0, 0x2f, 0, 0x35, 0, 10 }; const uint8_t *cs = ver == 0x0304 ? C13 : ver == 0x0303 ? C12 : C12 + 12; const size_t cn = ver == 0x0304 ? 6 : ver == 0x0303 ? 30 : 18; uint8_t rnd[32]; if (getrandom(rnd, 32, 0) != 32) memset(rnd, 7, 32);
    const int lv = ver == 0x0304 ? 0x0303 : ver; const size_t body = 2 + 32 + 1 + 2 + cn + 2 + 2 + x.n; au_be(&h, 22, 1); au_be(&h, 0x0301, 2); au_be(&h, body + 4, 2); au_be(&h, 1, 1); au_be(&h, body, 3); au_be(&h, (uint64_t)lv, 2); au_add(&h, rnd, 32); au_be(&h, 0, 1); au_be(&h, cn, 2); au_add(&h, cs, cn); au_be(&h, 0x0100, 2); au_be(&h, x.n, 2); au_add(&h, x.p, x.n);
    int res = -1, ty, v; NdS sn = {0}; const int s = nd_connect(ip, port, 6000);
    if (s >= 0 && send(s, (const void *)h.p, h.n, MSG_NOSIGNAL) == (ssize_t)h.n) { const double t0 = nd_now(); while (nd_now() - t0 < 6 && r.n < 4096) { struct pollfd p = { s, POLLIN, 0 }; if (nd_spoll(&p, 1, 3000) != 1) break; uint8_t b[2048]; const ssize_t k = recv(s, (void *)b, sizeof b, 0); if (k <= 0) { if (res < 0 && !r.n) res = 0; break; } au_add(&r, b, (size_t)k); if (r.n >= 7 && r.p[0] == 21) { res = 0; break; } if (r.n >= 5 && r.p[0] != 22) break; if (r.n >= 5 && r.n >= 5 + (size_t)nd_b16(r.p + 3) && nd_hello(r.p, r.n, &ty, &v, &sn)) { res = ty == 2 && v == ver; break; } } }
    if (s >= 0) nd_sclose(s);
    au_free(&h); au_free(&r); au_free(&x); return res;
}
static void nd_certs(NdRep *r, const char *pem, const char *host, int local) {
    AuCert c[8], *rt = calloc(400, sizeof *rt); AuB cb[8] = {{0}}, *rb = calloc(400, sizeof *rb), t = {0}; AuErr e = ""; if (!rt || !rb) die("sem memoria"); const int n = au_pem(pem, c, cb, 8, e); const int64_t now = (int64_t)time(NULL);
    if (!n) { nd_na(r, "the certificate: %s", e[0] ? e : "the server's certificate was not received"); goto end; }
    { const AuCert *f = &c[0]; const double left = (double)(f->to - now) / 86400, life = (double)(f->to - f->from) / 86400; char nm[300]; int pos = 0, k = 0; au_str(&r->head, "Certificate for:"); while (k < 8 && au_san(f, &pos, nm, sizeof nm)) { au_fmt(&r->head, " %s", nd_cs(nm, 80)); k++; } au_fmt(&r->head, "%s; valid %s to %s UTC (%.0f days in all), %d in the chain.\n", k ? "" : " (no names)", nd_time((double)f->from), nd_time((double)f->to), life, n);
      if (left < 0) nd_add(r, ND_HIGH, "The certificate has expired", "Renew it and automate the renewal (ACME).", "expired %.0f days ago", -left); else if (now < f->from) nd_add(r, ND_HIGH, "The certificate is not valid yet", "Check the clock of the server.", "valid from %s", nd_time((double)f->from)); else if (left < 15) nd_add(r, ND_MED, "The certificate is about to expire", "Renew it and check why the automatic renewal did not run.", "%.0f days left", left); else nd_ok(r, "certificate valid for %.0f more days", left);
      if (!au_host_ok(f, host)) nd_add(r, ND_HIGH, "The certificate is not for this name", "Issue one with this name in subjectAltName.", "%s is not in the certificate", nd_cs(host, 100)); else nd_ok(r, "the name matches");
      if (f->key.kty == AU_KRSA && f->key.n.n * 8 < 2048) nd_add(r, ND_HIGH, "The key is too short", "RSA of 2048 bits or more, or P-256.", "RSA %zu bits", f->key.n.n * 8);
      if (!f->hash) nd_add(r, ND_LOW, "The signature method was not recognised", "Normal for Ed25519 and RSA-PSS; SHA-1 and MD5 must be replaced.", "leaf certificate");
      static const char *const CA[] = { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/cert.pem" }; int nr = 0; const char *env = getenv("SSL_CERT_FILE"); for (int i = env ? -1 : 0; i < 3 && !t.n; i++) nd_slurp(i < 0 ? env : CA[i], 4 << 20, &t);
#ifdef _WIN32
      if (!t.n && win_sh()) { char ca[1300]; snprintf(ca, sizeof ca, "%s", win_sh()); wc_slashes(ca); char *q = strstr(ca, "/bin/sh.exe"); if (q) { snprintf(q, sizeof ca - (size_t)(q - ca), "/mingw64/etc/ssl/certs/ca-bundle.crt"); nd_slurp(ca, 4 << 20, &t); } }      /* a lista que vem com o Git */
#endif
      if (t.n) for (const char *p = (char *)t.p; nr < 400 && (p = strstr(p, "-----BEGIN CERTIFICATE")); p++) if (au_pem(p, &rt[nr], &rb[nr], 1, e)) nr++;      /* um a um: uma raiz de tipo que o leitor nao conhece nao derruba as outras */
      e[0] = 0; if (!nr) nd_na(r, "the chain up to a trusted root: no root list found on this machine"); else if (au_chain(f, c + 1, n - 1, rt, nr, AU_EKU_SERVER, now, e)) nd_ok(r, "the chain reaches a root this machine trusts"); else if (left >= 0 && now >= f->from) { const int self = au_deq(f->issuer, f->subject); nd_add(r, local || strstr(e, "does not handle") ? ND_LOW : ND_HIGH, self ? "Self-signed certificate" : "The chain does not reach a trusted root", self ? "Browsers refuse it. For a public site use a free ACME authority; for a private one install your own root on the machines." : "Send the intermediate certificate too (fullchain).", "%s", e); }
      for (int i = 0; i < nr; i++) { au_cert_free(&rt[i]); au_free(&rb[i]); } }
    for (int i = 0; i < n; i++) { au_cert_free(&c[i]); au_free(&cb[i]); }
end: free(rt); free(rb); au_free(&t);
}
static void nd_op_site(const char *target, int own, AuB *o) {
    char host[260], path[600] = "/", url[1100]; int port = 0, https = 1; const char *p = target;
    if (!strncasecmp(p, "https://", 8)) p += 8; else if (!strncasecmp(p, "http://", 7)) { p += 7; https = 0; } else if (strstr(p, "://")) { au_str(o, "error: target takes an https:// or http:// address"); return; }
    size_t l = strcspn(p, "/?#"); if (memchr(p, '@', l) || !l || l > 258) { au_str(o, "error: target must be a name with an optional port and path, without user or password"); return; }
    const char *a = p, *z = p + l; if (*p == '[') { const char *q = memchr(p, ']', l); if (!q) { au_str(o, "error: bad address in target"); return; } snprintf(host, sizeof host, "%.*s", (int)(q - p - 1), p + 1); a = q + 1; } else { const char *q = memchr(p, ':', l); if (!q) q = z; snprintf(host, sizeof host, "%.*s", (int)(q - p), p); a = q; }
    if (a < z) { if (*a != ':' || (port = atoi(a + 1)) < 1 || port > 65535) { au_str(o, "error: bad port in target"); return; } } if (!port) port = https ? 443 : 80;
    for (const char *q = host; *q; q++) if (!isalnum((unsigned char)*q) && !strchr(".-:_", *q)) { au_str(o, "error: target takes one name or address; ranges and lists are not accepted"); return; }
    if (host[0] == '-' || !host[0]) { au_str(o, "error: bad name in target"); return; }
    if (*z == '/') { size_t k = 0; for (const char *q = z; *q && *q != '?' && *q != '#' && k + 1 < sizeof path; q++) { if (!isalnum((unsigned char)*q) && !strchr("/._-~%", *q)) { au_str(o, "error: the path in target has a character that is not accepted"); return; } path[k++] = *q; } path[k] = 0; }
    struct addrinfo hi = {0}, *ai = NULL; hi.ai_socktype = SOCK_STREAM; if (getaddrinfo(host, NULL, &hi, &ai) || !ai) { au_fmt(o, "error: the name %s was not found", host); return; }
    NdIp ip = {{0}}; int have = 0, loop = 1; for (struct addrinfo *q = ai; q; q = q->ai_next) { NdIp x; if (q->ai_family == AF_INET) x = nd_ip4((uint8_t *)&((struct sockaddr_in *)(void *)q->ai_addr)->sin_addr); else if (q->ai_family == AF_INET6) x = nd_ip6((uint8_t *)&((struct sockaddr_in6 *)(void *)q->ai_addr)->sin6_addr); else continue; loop &= nd_ip_loop(&x); if (!have || (nd_is4(&x) && !nd_is4(&ip))) ip = x; have = 1; } freeaddrinfo(ai); if (!have) { au_str(o, "error: no address for this name"); return; }
    if (!loop) {
        if (!own) { au_fmt(o, "error: %s is not this machine. This check only runs on a site that belongs to the user: ask the user, and if they say the site is theirs (or that they are authorised to test it), call again with own=true. A confirmation is still shown to them.", host); return; }
        char d[700]; snprintf(d, sizeof d, "%s://%s:%d%s (address %s): one page request%s. Confirm only if this site is yours or you are authorised to test it.", https ? "https" : "http", host, port, path, nd_ip(&ip), https ? " and four TLS greetings" : "");
        if (!nd_ask("check the security of this site", d)) { au_fmt(o, "error: not run: the user did not confirm that %s is theirs (without a terminal or the app the answer is no). Do not try another way; the user can save the headers with `curl -sI <address> > headers.txt` and op=headers reads the file.", host); return; }
    }
    NdRep r = {0}; AuB b = {0}; char rs[400], ips[60]; snprintf(ips, sizeof ips, nd_is4(&ip) ? "%s" : "[%s]", nd_ip(&ip)); snprintf(rs, sizeof rs, "%s:%d:%s", host, port, ips); snprintf(url, sizeof url, strchr(host, ':') ? "%s://[%s]:%d%s" : "%s://%s:%d%s", https ? "https" : "http", host, port, path);
    char *const C[] = { "curl", "-q", "-sS", "-k", "--noproxy", "*", "--proto", "=http,https", "--max-time", "20", "--max-filesize", "4000000", "--resolve", rs, "-A", "katana-site-check", "-D", "-", "-o", "/dev/null", "-w", https ? "\n--katana--\n%{certs}" : "\n--katana--\n", "--", url, NULL };
    const int rc = nd_exec(C, &b, 1, 2 << 20, 25000); char *m = b.p ? strstr((char *)b.p, "\n--katana--\n") : NULL;
    if (rc == -1) { au_str(o, "error: curl is needed for this check and was not found"); au_free(&b); return; }
    if (!m || strncmp((char *)b.p, "HTTP/", 5)) { au_fmt(o, "error: no answer from %s: %s", url, b.n ? nd_clean((char *)b.p, strcspn((char *)b.p, "\n"), 200) : "no output"); au_free(&b); return; }
    *m = 0; nd_headers(&r, (char *)b.p, (size_t)(m - (char *)b.p), https, loop);
    if (https) {
        nd_certs(&r, m + 12, host, loop); static const int V[] = { 0x0301, 0x0302, 0x0303, 0x0304 }; int k[4]; for (int i = 0; i < 4; i++) k[i] = nd_tls_try(&ip, port, host, V[i]);
        if (k[0] == 1 || k[1] == 1) nd_add(&r, ND_MED, "The server accepts old TLS versions", "Accept only TLS 1.2 and 1.3.", "%s%s%s", k[0] == 1 ? "TLS 1.0" : "", k[0] == 1 && k[1] == 1 ? ", " : "", k[1] == 1 ? "TLS 1.1" : ""); else if (k[0] == 0 && k[1] == 0) nd_ok(&r, "TLS 1.0 and 1.1 refused");
        if (k[3] == 1) nd_ok(&r, "TLS 1.3 accepted"); else if (k[3] == 0) nd_add(&r, ND_LOW, "No TLS 1.3", "Update the server or turn it on.", "only TLS 1.2 or older"); for (int i = 0; i < 4; i++) if (k[i] < 0) nd_na(&r, "%s: no clear answer", nd_tlsver(V[i]));
        nd_na(&r, "each cipher one by one, and revocation of the certificate");
    }
    au_fmt(o, "Site %s (address %s), %s UTC. ", url, nd_ip(&ip), nd_time((double)time(NULL))); nd_print(&r, o); au_free(&b);
}
