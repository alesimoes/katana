/* ---------- defense/av_doc.c: scripts, documentos com macro, PDF e pacotes ----------
 * Abre as camadas que escondem codigo: base64 e aspas emendadas num script, macro comprimida dentro de documento, fluxo comprimido de PDF,
 * membro de zip, gzip e tar. Cada camada e analisada como um arquivo, ate AV_DEPTH de profundidade e AV_UNPACK bytes por arquivo. */
#define AV_DEPTH 4
#define AV_UNPACK ((size_t)256 << 20)       /* total descomprimido por arquivo analisado */
#define AV_MEMBER ((size_t)48 << 20)        /* um membro */
static size_t g_av_unpacked;
static void av_ind_layer(const uint8_t *p, size_t n, const char *name, int depth);      /* av_ind.c */
static void av_xor_hidden(AvRes *r, const uint8_t *p, size_t n);
static void av_analyze(AvRes *r, const uint8_t *p, size_t n, const char *name, int kind, int depth);
static void av_child(AvRes *r, const uint8_t *p, size_t n, const char *name, int kind, int depth) {      /* kind < 0: descobrir */
    if (depth >= AV_DEPTH) { r->partial = 1; return; }
    AvRes *c = calloc(1, sizeof *c); if (!c) return;
    av_analyze(c, p, n, name, kind, depth + 1);
    if (c->partial) r->partial = 1;
    if (c->nf) av_merge(r, c, name);
    free(c);
}
static uint8_t *av_unpack(AvRes *r, const uint8_t *p, size_t n, int zlib, size_t *on) {
    if (g_av_unpacked >= AV_UNPACK) { r->partial = 1; return NULL; }
    size_t max = AV_UNPACK - g_av_unpacked; if (max > AV_MEMBER) max = AV_MEMBER;
    uint8_t *o = inflate_dyn(p, n, zlib, max, 1, on);
    if (o) { g_av_unpacked += *on; if (*on >= max) r->partial = 1; if (*on > 16u << 20 && *on / (n + 1) > 500) av_hit(r, 20, 0, "zip-bomb", "%zu bytes unpack to more than %zu: made to exhaust the machine", n, *on); }
    return o;
}

/* ---- scripts ---- */
static int av_b64v(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1; }
/* decodifica os blocos longos em base64 e analisa o que ha dentro: texto vira script; programa e gzip seguem o seu tipo */
static void av_b64_blocks(AvRes *r, const uint8_t *p, size_t n, int depth) {
    int found = 0;
    for (size_t i = 0; i < n && found < 32; ) {
        if (av_b64v(p[i]) < 0) { i++; continue; }
        size_t e = i; while (e < n && av_b64v(p[e]) >= 0) e++;
        const size_t k = e - i;
        if (k >= 48) {
            uint8_t *d = malloc(k + 2); if (!d) return;
            size_t m = 0; unsigned acc = 0; int nb = 0;
            for (size_t j = i; j < e; j++) { acc = acc << 6 | (unsigned)av_b64v(p[j]); nb += 6; if (nb >= 8) { nb -= 8; d[m++] = (uint8_t)(acc >> nb); } }
            if (m > 8 && m % 2 == 0) { size_t z = 0; for (size_t j = 1; j < m; j += 2) z += !d[j]; if (z > m * 2 / 5) { for (size_t j = 0; j < m / 2; j++) d[j] = d[2 * j]; m /= 2; } }      /* UTF-16 */
            d[m] = 0;
            size_t pr = 0; for (size_t j = 0; j < m; j++) pr += (d[j] >= 32 && d[j] < 127) || d[j] == '\n' || d[j] == '\r' || d[j] == '\t';
            const int exe = (m > 64 && d[0] == 'M' && d[1] == 'Z') || !memcmp(d, "\177ELF", 4), gz = d[0] == 0x1f && d[1] == 0x8b;
            if (exe) av_hit(r, 40, 0, "program-in-text", "an executable program is hidden in a base64 text of %zu bytes", k);
            if (exe || gz || pr > m * 95 / 100) { found++; av_child(r, d, m, "a decoded base64 block", exe || gz ? -1 : AVK_SCRIPT, depth); }
            free(d);
        }
        i = e + 1;
    }
}
static void av_script(AvRes *r, const uint8_t *p, size_t n, int kind, int depth) {
    if (n > 16u << 20) { n = 16u << 20; r->partial = 1; }
    /* copia sem os truques de escrita: aspas emendadas ('a'+'b', "a" & "b"), crase do PowerShell e circunflexo do cmd */
    uint8_t *q = malloc(n + 1); if (!q) return;
    size_t m = 0, cut = 0;
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = p[i];
        if (c == '^' || c == '`') { if (i + 1 < n && isalpha(p[i + 1]) && i && isalpha(p[i - 1])) { cut++; continue; } }
        if (c == '\'' || c == '"') {
            size_t j = i + 1; while (j < n && (p[j] == ' ' || p[j] == '\t')) j++;
            if (j < n && (p[j] == '+' || (p[j] == '&' && kind == AVK_MACRO))) { j++; while (j < n && (p[j] == ' ' || p[j] == '\t')) j++; if (j < n && p[j] == c) { i = j; cut++; continue; } }
        }
        q[m++] = c;
    }
    q[m] = 0;
    if (cut > 2) av_rules_run(r, kind, q, m);
    if (cut > 20) av_hit(r, 25, 0, "split-words", "words cut into %zu pieces to hide them from searches", cut);
    av_b64_blocks(r, cut > 2 ? q : p, cut > 2 ? m : n, depth);
    free(q);
    size_t ln = 0, big = 0, esc = 0; for (size_t i = 0; i < n; i++) { if (p[i] == '\n') { if (ln > big) big = ln; ln = 0; } else ln++; if (p[i] == '\\' && i + 3 < n && p[i + 1] == 'x' && isxdigit(p[i + 2])) esc++; }
    if (ln > big) big = ln;
    AV_FACT(r, "%s of %zu bytes, longest line %zu\n", AV_KIND[kind], n, big);
    if (esc > 200 && esc * 4 > n / 3) av_hit(r, 15, 0, "escaped-text", "a third or more of the text is written as \\x codes");
}

/* ---- OLE (doc, xls, ppt antigos, msi, vbaProject.bin): setores encadeados; cada cadeia tem teto para um ciclo nao prender a leitura ---- */
typedef struct { const uint8_t *p; size_t n; uint32_t *fat, nfat, *mini, nmini; int ss, ms; uint8_t *root; size_t rootn; } AvOle;
static uint8_t *av_ole_chain(const AvOle *o, uint32_t s, uint64_t size, int mini, size_t *on) {
    const int sh = mini ? o->ms : o->ss; const uint32_t *t = mini ? o->mini : o->fat, nt = mini ? o->nmini : o->nfat; const uint8_t *b = mini ? o->root : o->p + ((size_t)1 << o->ss); const size_t bn = mini ? o->rootn : o->n - ((size_t)1 << o->ss);
    if (size > o->n) size = o->n;
    uint8_t *d = malloc((size_t)size + 1); size_t k = 0; if (!d) return NULL;
    for (uint32_t c = 0; b && s < nt && k < size && c <= nt; c++, s = t[s]) { const uint64_t off = (uint64_t)s << sh; if (off >= bn) break; size_t m = (size_t)1 << sh; if (m > bn - off) m = (size_t)(bn - off); if (m > size - k) m = (size_t)(size - k); memcpy(d + k, b + off, m); k += m; }
    d[k] = 0; *on = k; return d;
}
/* descompressao de macro (MS-OVBA 2.4.1) */
static void av_vba(CyBuf *o, const uint8_t *p, size_t n) {
    size_t i = 1;
    while (i + 2 <= n && o->n < 8u << 20) {
        const uint32_t h = av_u16(p + i); if ((h >> 12 & 7) != 3) break;
        size_t e = i + (h & 0xFFF) + 3; if (e > n) e = n;
        i += 2; const size_t st = o->n;
        if (!(h & 0x8000)) { cy_add(o, p + i, e - i); i = e; continue; }
        while (i < e) {
            const int f = p[i++];
            for (int b = 0; b < 8 && i < e; b++) {
                if (!(f >> b & 1)) { cy_put(o, p[i++]); continue; }
                if (i + 2 > e) { i = e; break; }
                const uint32_t tk = av_u16(p + i); i += 2; const size_t pos = o->n - st; int bc = 4; while (((size_t)1 << bc) < pos) bc++;
                if (bc > 12) bc = 12;
                const uint32_t len = (tk & (0xFFFFu >> bc)) + 3, off = (tk >> (16 - bc)) + 1; if (off > pos) return;
                for (uint32_t k = 0; k < len; k++) cy_put(o, o->p[o->n - off]);
            }
        }
    }
}
/* modulos de macro dentro de um fluxo: o texto comprimido sempre comeca por "Attribute VB_", visto como 01 xx xx 00 "Attribut" */
static void av_vba_find(AvRes *r, const uint8_t *p, size_t n, const char *name, int depth, int *mods) {
    for (size_t i = 3; i + 12 < n; i++) if (p[i] == 0 && !memcmp(p + i + 1, "Attribut", 8) && p[i - 3] == 1 && (p[i - 1] >> 4 & 7) == 3) {
        CyBuf s = {0}; av_vba(&s, p + i - 3, n - (i - 3));
        if (s.n) { char w[120], nb[80]; snprintf(w, sizeof w, "macro module %s", av_clean(nb, sizeof nb, name, strlen(name))); AV_FACT(r, "  %s: %zu bytes of source\n", w, s.n); (*mods)++; av_child(r, s.p, s.n, w, AVK_MACRO, depth); }
        cy_free(&s); return;
    }
}
static void av_ole(AvRes *r, const uint8_t *p, size_t n, int depth) {
    AvOle o = {.p = p, .n = n}; if (n < 1024) return;
    o.ss = (int)av_u16(p + 30); o.ms = (int)av_u16(p + 32); if ((o.ss != 9 && o.ss != 12) || o.ms != 6 || n < (size_t)2 << o.ss) { av_hit(r, 5, 0, "damaged-ole", "old Office container with an invalid header"); return; }
    const uint32_t per = 1u << (o.ss - 2); const size_t secs = (n >> o.ss) + 1; o.fat = malloc((secs / per + 2) * per * 4); if (!o.fat) return;
    uint32_t dif = av_u32(p + 68); const uint8_t *dl = p + 76; uint32_t dn = 109; int mods = 0;
    for (int hop = 0; hop < 4096; hop++) {      /* FAT: 109 enderecos no cabecalho e o resto na corrente DIFAT */
        for (uint32_t i = 0; i < dn; i++) { const uint64_t off = ((uint64_t)av_u32(dl + 4 * i) + 1) << o.ss; if (!AV_IN(off, (size_t)1 << o.ss) || o.nfat + per > (secs / per + 2) * per) continue; for (uint32_t k = 0; k < per; k++) o.fat[o.nfat++] = av_u32(p + off + 4 * k); }
        const uint64_t off = ((uint64_t)dif + 1) << o.ss; if (dif >= 0xFFFFFFFAu || !AV_IN(off, (size_t)1 << o.ss)) break;
        dl = p + off; dn = per - 1; dif = av_u32(dl + 4 * dn);
    }
    size_t dirn = 0, mn = 0; uint8_t *dir = av_ole_chain(&o, av_u32(p + 48), n, 0, &dirn), *mf = av_ole_chain(&o, av_u32(p + 60), (uint64_t)av_u32(p + 64) << o.ss, 0, &mn);
    if (mf) { o.mini = malloc(mn + 4); if (o.mini) for (; o.nmini < mn / 4; o.nmini++) o.mini[o.nmini] = av_u32(mf + 4 * o.nmini); }
    const uint32_t cut = av_u32(p + 56);
    if (dir && dirn >= 128) o.root = av_ole_chain(&o, av_u32(dir + 116), av_u32(dir + 120), 0, &o.rootn);
    for (size_t i = 0; dir && i + 128 <= dirn && i < 128u * 20000 && !av_late(); i += 128) {
        const uint8_t *e = dir + i; const int nl = (int)av_u16(e + 64); char nm[40]; int k = 0;
        for (int j = 0; j + 2 < nl && k < 32; j += 2) nm[k++] = e[j + 1] || e[j] < 32 || e[j] > 126 ? '?' : (char)e[j];
        nm[k] = 0;
        if (!e[66]) continue;
        const uint32_t sz = av_u32(e + 120);
        if (e[66] == 1 && !strcasecmp(nm, "Macros")) AV_FACT(r, "  has a Macros storage\n");
        if (e[66] != 2 || !sz) continue;
        size_t sn = 0; uint8_t *s = av_ole_chain(&o, av_u32(e + 116), sz, sz < cut, &sn); if (!s) continue;
        AV_FACT(r, "  stream %s, %zu bytes\n", nm, sn);
        av_vba_find(r, s, sn, nm, depth, &mods);
        if (strstr(nm, "Ole10Native")) { av_hit(r, 15, 0, "embedded-file", "a file is embedded in the document (%s)", nm); for (size_t j = 0; j + 4 < sn && j < 4096; j++) if ((s[j] == 'M' && s[j + 1] == 'Z') || !memcmp(s + j, "\177ELF", 4)) { av_hit(r, 40, 0, "embedded-program", "the embedded file is a program"); av_child(r, s + j, sn - j, nm, -1, depth); break; } }
        if (!strcasecmp(nm, "EquationNative") || !strcasecmp(nm, "Equation Native")) av_hit(r, 40, 0, "equation-object", "old equation object: its flaw runs code when the document opens; current documents do not use it");
        if (!strcmp(nm, "EncryptedPackage")) av_hit(r, 5, 0, "encrypted-document", "protected by a password: the content was NOT examined");
        free(s);
    }
    if (mods) av_hit(r, 5, 0, "has-macros", "the document has %d macro module(s)", mods);
    free(dir); free(mf); free(o.mini); free(o.root); free(o.fat);
}

/* ---- PDF: nomes que fazem algo sozinhos, no texto e dentro dos fluxos comprimidos ---- */
static void av_pdf_names(const uint8_t *p, size_t n, int *c, int *hid) {
    static const char *const K[] = {"JavaScript", "JS", "OpenAction", "AA", "Launch", "EmbeddedFile", "RichMedia", "XFA", "Encrypt"};
    for (size_t i = 0; i + 2 < n; i++) if (p[i] == '/') {
        char w[32]; int k = 0, h = 0; size_t j = i + 1;
        while (j < n && k < 30 && (isalnum(p[j]) || p[j] == '#')) { if (p[j] == '#' && j + 2 < n && isxdigit(p[j + 1]) && isxdigit(p[j + 2])) { char x[3] = {(char)p[j + 1], (char)p[j + 2], 0}; w[k++] = (char)strtol(x, NULL, 16); j += 3; h = 1; } else w[k++] = (char)p[j++]; }
        w[k] = 0;
        for (int q = 0; q < 9; q++) if (!strcmp(w, K[q])) { c[q]++; if (h) *hid = 1; }
        i = j - 1;
    }
}
static void av_pdf(AvRes *r, const uint8_t *p, size_t n, int depth) {
    int c[9] = {0}, hid = 0, st = 0; size_t last = 0;      /* os nomes so contam fora dos fluxos e nos fluxos de objetos: em bytes comprimidos "/JS" aparece por acaso */
    for (size_t i = 0; i + 8 < n && st < 4000 && !av_late(); i++) if (p[i] == 's' && !memcmp(p + i, "stream", 6) && i && p[i - 1] != 'd') {
        size_t a = i + 6; if (p[a] == '\r') a++;
        if (p[a] == '\n') a++;
        const uint8_t *e = memmem(p + a, n - a, "endstream", 9); const size_t b = e ? (size_t)(e - p) : n; st++;
        av_pdf_names(p + last, i - last, c, &hid); last = b;
        const size_t back = i > 400 ? i - 400 : 0; if (av_ifind(p + back, i - back, "FlateDecode") >= 0 && av_ifind(p + back, i - back, "/Image") < 0) {
            size_t on; uint8_t *d = av_unpack(r, p + a, b - a, 1, &on);
            if (d) { if (av_ifind(p + back, i - back, "ObjStm") >= 0) av_pdf_names(d, on, c, &hid);
                if (on > 4 && ((d[0] == 'M' && d[1] == 'Z') || !memcmp(d, "\177ELF", 4))) { av_hit(r, 50, 0, "embedded-program", "a program is embedded in the PDF"); av_child(r, d, on, "a PDF stream", -1, depth); } else if (av_ifind(d, on, "unescape(") >= 0 || av_ifind(d, on, "app.launchURL") >= 0 || av_ifind(d, on, "exportDataObject") >= 0) av_hit(r, 30, 0, "pdf-script", "JavaScript in the PDF opens links, exports files or decodes hidden text"); free(d); }
        }
        i = b;
    }
    if (last < n) av_pdf_names(p + last, n - last, c, &hid);
    AV_FACT(r, "PDF: JavaScript %d, automatic action %d, launch %d, attached files %d, encrypted %s\n", c[0] + c[1], c[2] + c[3], c[4], c[5], c[8] ? "yes (the content was not read)" : "no");
    if (c[4]) av_hit(r, 45, 0, "pdf-launch", "the PDF asks to start a program");
    if (c[0] + c[1]) av_hit(r, 12, 0, "pdf-javascript", "the PDF has JavaScript (forms use it too)");
    if ((c[0] + c[1]) && c[2] + c[3]) av_hit(r, 20, 0, "pdf-autorun", "the script or action runs when the file opens");
    if (c[5]) av_hit(r, 8, 0, "pdf-attachment", "the PDF carries attached files");
    if (hid) av_hit(r, 40, 0, "pdf-hidden-names", "names of active content are written with # codes, which only serves to hide them");
}

/* ---- pacotes ---- */
static void av_zip(AvRes *r, const uint8_t *p, size_t n, int depth) {
    size_t e = n >= 22 ? n - 22 : 0; const size_t lo = n > 66000 ? n - 66000 : 0;
    while (e > lo && memcmp(p + e, "PK\5\6", 4)) e--;
    if (n < 22 || memcmp(p + e, "PK\5\6", 4)) { r->partial = 1; av_hit(r, 3, 0, "damaged-zip", "zip without its index (cut or damaged): members were not read"); return; }
    const unsigned cnt = av_u16(p + e + 10); uint64_t o = av_u32(p + e + 16); int enc = 0, office = 0, seen = 0;
    for (unsigned i = 0; i < cnt && AV_IN(o, 46) && !memcmp(p + o, "PK\1\2", 4); i++) {
        if (av_late()) { r->partial = 1; break; }
        const uint8_t *h = p + o; const uint32_t fl = av_u16(h + 8), mt = av_u16(h + 10), cs = av_u32(h + 20), nl = av_u16(h + 28), lh = av_u32(h + 42);
        if (!AV_IN(o + 46, nl)) break;
        char nm[300]; snprintf(nm, sizeof nm, "%.*s", (int)(nl < 299 ? nl : 299), (const char *)h + 46); o += 46 + nl + av_u16(h + 30) + av_u16(h + 32); seen++;
        if (!strcmp(nm, "[Content_Types].xml")) office = 1;
        if (strstr(nm, "../") || nm[0] == '/') av_hit(r, 35, 0, "path-escape", "a member writes outside the destination folder: %s", nm);
        if (strstr(nm, "xl/macrosheets/")) av_hit(r, 35, 0, "excel4-macro", "has an Excel 4 macro sheet, an old format used to hide code");
        if (fl & 1) { enc++; continue; }
        if (!AV_IN(lh, 30)) continue;
        const uint64_t d = (uint64_t)lh + 30 + av_u16(p + lh + 26) + av_u16(p + lh + 28); if (!AV_IN(d, cs) || !cs) continue;
        uint8_t *q = NULL; const uint8_t *m = p + d; size_t mn = cs;
        if (mt == 8) { q = av_unpack(r, m, cs, 0, &mn); if (!q) continue; m = q; } else if (mt) { r->partial = 1; continue; }
        if (office && av_iends(nm, ".rels") && av_ifind(m, mn, "TargetMode=\"External\"") >= 0) {
            if (av_ifind(m, mn, "attachedTemplate") >= 0) av_hit(r, 45, 0, "remote-template", "opens a template from the internet when the document opens, a way to bring macros in later");
            if (av_ifind(m, mn, "/oleObject\"") >= 0) av_hit(r, 40, 0, "remote-object", "loads an object from the internet when the document opens");
        }
        if (office && av_iends(nm, ".xml") && (av_ifind(m, mn, "DDEAUTO") >= 0 || (av_ifind(m, mn, "instrText") >= 0 && av_ifind(m, mn, "DDE ") >= 0))) av_hit(r, 45, 0, "dde-field", "a field starts another program (DDE)");
        if (!(office && (av_iends(nm, ".xml") || av_iends(nm, ".rels")))) av_child(r, m, mn, nm, -1, depth);
        free(q);
    }
    AV_FACT(r, "%s with %d members%s\n", office ? "Office document (zip)" : "zip", seen, enc ? ", some encrypted" : "");
    if (enc) { r->partial = 1; av_hit(r, 8, 0, "encrypted-members", "%d member(s) with a password were NOT examined (malware is often mailed this way)", enc); }
}
static void av_tar(AvRes *r, const uint8_t *p, size_t n, int depth) {
    for (size_t o = 0; o + 512 <= n && p[o] && !av_late(); ) {
        char nm[101], z[13]; memcpy(nm, p + o, 100); nm[100] = 0; memcpy(z, p + o + 124, 12); z[12] = 0;
        const unsigned long long s = strtoull(z, NULL, 8); if (s > n - o - 512) { r->partial = 1; break; }
        if (strstr(nm, "../") || nm[0] == '/') av_hit(r, 20, 0, "path-escape", "a member writes outside the destination folder: %s", nm);
        if ((p[o + 156] == '0' || !p[o + 156]) && s) av_child(r, p + o + 512, (size_t)s, nm, -1, depth);
        o += 512 + (size_t)((s + 511) & ~511ull);
    }
}
static void av_gzip(AvRes *r, const uint8_t *p, size_t n, int depth) {
    size_t o = 10; if (n < 18 || p[2] != 8) return;
    if (p[3] & 4) { if (o + 2 > n) return; o += 2 + av_u16(p + o); }
    for (int f = 8; f <= 16; f *= 2) if (p[3] & f) { while (o < n && p[o]) o++; o++; }
    if (p[3] & 2) o += 2;
    if (o >= n) return;
    size_t on; uint8_t *d = av_unpack(r, p + o, n - o, 0, &on); if (d) { av_child(r, d, on, "the compressed content", -1, depth); free(d); }
}

/* ---- que arquivo e este: pelos bytes; a extensao so decide entre textos ---- */
static int av_is_script_name(const char *name) {
    static const char *const S[] = {".sh", ".bash", ".zsh", ".ksh", ".py", ".pyw", ".ps1", ".psm1", ".js", ".jse", ".mjs", ".vbs", ".vbe", ".wsf", ".wsh", ".bat", ".cmd", ".php", ".phtml", ".pl", ".rb", ".lua", ".jsp", ".asp", ".aspx", ".service", ".desktop", ".reg", ".inf", ".scpt", ".applescript", ".command", NULL};
    const char *e = av_ext(name); for (int i = 0; S[i]; i++) if (!strcasecmp(e, S[i])) return 1;
    return 0;
}
static int av_kind_of(const uint8_t *p, size_t n, const char *name) {
    if (n >= 4 && !memcmp(p, "\177ELF", 4)) return AVK_ELF;
    if (n >= 64 && p[0] == 'M' && p[1] == 'Z') return AVK_PE;
    if (n >= 8) {
        const uint32_t m = av_u32(p); if (m == 0xFEEDFACEu || m == 0xFEEDFACFu || m == 0xCEFAEDFEu || m == 0xCFFAEDFEu || (m == 0xBEBAFECAu && av_e(p + 4, 4, 1) < 20)) return AVK_MACHO;
        if (!memcmp(p, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)) return AVK_OLE;
        if (!memcmp(p, "PK\3\4", 4) || !memcmp(p, "PK\5\6", 4)) return AVK_ZIP;
        if (p[0] == 0x1f && p[1] == 0x8b) return AVK_GZIP;
        if (!memcmp(p, "{\\rt", 4)) return AVK_RTF;
        if (!memcmp(p, "\x4c\0\0\0\x01\x14\x02\0", 8)) return AVK_LNK;
    }
    if (n > 262 && !memcmp(p + 257, "ustar", 5)) return AVK_TAR;
    if (av_ifind(p, n < 1024 ? n : 1024, "%PDF-") >= 0) return AVK_PDF;
    const size_t k = n < 8192 ? n : 8192; size_t bad = 0; for (size_t i = 0; i < k; i++) bad += p[i] < 9 || (p[i] > 13 && p[i] < 32 && p[i] != 27);
    const int u16 = n > 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF));
    if (bad > k / 100 && !u16) return AVK_OTHER;
    if ((n > 2 && p[0] == '#' && p[1] == '!') || av_is_script_name(name)) return AVK_SCRIPT;
    if (av_ifind(p, k, "<?php") >= 0) return AVK_SCRIPT;
    if (av_iends(name, ".hta") || av_iends(name, ".htm") || av_iends(name, ".html") || av_iends(name, ".svg") || av_ifind(p, n < 512 ? n : 512, "<html") >= 0) return AVK_HTML;
    return AVK_TEXT;
}
/* 1 = byte a byte o katana que esta rodando. A base de conhecimento e as listas de nomes dele citam os textos que as regras procuram; so uma
 * copia identica escapa das regras, e o resto da analise continua */
static int av_is_self(const uint8_t *p, size_t n) {
    char me[1100]; const ssize_t k = readlink("/proc/self/exe", me, sizeof me - 1); if (k <= 0) return 0;
    me[k] = 0; FILE *f = fopen(me, "rb"); if (!f) return 0;
    uint8_t *b = malloc(1 << 16); size_t at = 0, g; int same = b != NULL;
    while (same && (g = fread(b, 1, 1 << 16, f)) > 0) { same = g <= n - at && !memcmp(b, p + at, g); at += g; }
    free(b); fclose(f); return same && at == n;
}
/* nome que engana: extensao dupla, espacos antes da extensao, marca de direcao, programa com nome de documento */
static void av_name_check(AvRes *r, const char *name, int kind) {
    const char *b = av_basename(name), *e = av_ext(name); static const char *const X[] = {".exe", ".scr", ".com", ".pif", ".bat", ".cmd", ".js", ".jse", ".vbs", ".vbe", ".wsf", ".hta", ".lnk", ".ps1", NULL}, *const D[] = {".pdf", ".doc", ".docx", ".xls", ".xlsx", ".jpg", ".jpeg", ".png", ".txt", ".mp4", ".mp3", ".zip", ".odt", ".csv", ".ppt", ".pptx", ".gif", NULL};
    for (const char *s = b; s[0] && s[1] && s[2]; s++) if (av_bidi((const unsigned char *)s)) { av_hit(r, 50, 0, "reversed-name", "the name has a mark that reverses the text, to show a false extension"); break; }
    int x = 0, dx = 0; for (int i = 0; X[i]; i++) x |= !strcasecmp(e, X[i]);
    if (x && e - b < 250) { char t[256]; snprintf(t, sizeof t, "%.*s", (int)(e - b), b); size_t l = strlen(t); size_t sp = 0; while (l && t[l - 1] == ' ') { t[--l] = 0; sp++; } const char *e2 = strrchr(t, '.'); for (int i = 0; e2 && D[i]; i++) dx |= !strcasecmp(e2, D[i]); if (dx) av_hit(r, 45, 0, "double-extension", "program disguised as a document: %s", b); else if (sp > 5) av_hit(r, 40, 0, "hidden-extension", "many spaces hide the real extension"); }
    if (kind == AVK_PE || kind == AVK_ELF || kind == AVK_MACHO) for (int i = 0; D[i]; i++) if (!strcasecmp(e, D[i])) av_hit(r, 50, 0, "false-type", "a program named as %s", e);
}
/* caracteres que nao aparecem na tela: letras "tag" (U+E0000) escrevem frases inteiras; largura zero e marcas de direcao trocam a ordem do codigo */
static void av_invisible(AvRes *r, const uint8_t *p, size_t n) {
    size_t tag = 0, zw = 0, dir = 0, sel = 0;
    for (const uint8_t *q = p; n && (q = memchr(q, 0xE2, n - (size_t)(q - p))); q++) { const size_t l = n - (size_t)(q - p); if (l < 3) break; if (q[1] == 0x80 && q[2] >= 0x8B && q[2] <= 0x8D) zw++; if (av_bidi(q)) dir++; }
    for (const uint8_t *q = p; n && (q = memchr(q, 0xF3, n - (size_t)(q - p))); q++) { const size_t l = n - (size_t)(q - p); if (l < 4) break; if (q[1] == 0xA0 && (q[2] == 0x80 || q[2] == 0x81)) tag++; if (q[1] == 0xA0 && q[2] >= 0x84 && q[2] <= 0x87) sel++; }
    if (tag > 30 || sel > 30) av_hit(r, 50, 0, "invisible-text", "%zu invisible characters that can carry a hidden text or program", tag + sel);      /* bandeiras usam 5 ou 6 */
    else if (dir > 1 && r->kind == AVK_SCRIPT) av_hit(r, 30, 0, "invisible-text", "%zu direction marks: the code shown may be different from the code that runs", dir);
    else if (zw > 200 && zw > n / 100) av_hit(r, 20, 0, "invisible-text", "%zu zero-width characters", zw);
}
static void av_analyze(AvRes *r, const uint8_t *p, size_t n, const char *name, int kind, int depth) {
    if (kind < 0) kind = av_kind_of(p, n, name);
    r->kind = kind;
    av_name_check(r, name, kind);
    if (!depth && (kind == AVK_PE || kind == AVK_ELF || kind == AVK_MACHO) && av_is_self(p, n)) AV_FACT(r, "this is the katana that is running: its own lists of malware texts were not counted\n");
    else av_rules_run(r, kind, p, n);
    switch (kind) {
        case AVK_ELF: av_elf(r, p, n); break;
        case AVK_PE: av_pe(r, p, n); break;
        case AVK_MACHO: av_macho(r, p, n); break;
        case AVK_OLE: av_ole(r, p, n, depth); break;
        case AVK_ZIP: av_zip(r, p, n, depth); break;
        case AVK_GZIP: av_gzip(r, p, n, depth); break;
        case AVK_TAR: av_tar(r, p, n, depth); break;
        case AVK_PDF: av_pdf(r, p, n, depth); break;
        case AVK_SCRIPT: case AVK_MACRO: case AVK_HTML: av_script(r, p, n, kind, depth); break;
        default: break;
    }
    if (kind == AVK_ELF || kind == AVK_PE || kind == AVK_MACHO) av_xor_hidden(r, p, n);
    if (kind == AVK_TEXT || kind == AVK_SCRIPT || kind == AVK_HTML || kind == AVK_MACRO) av_invisible(r, p, n);
    if (kind != AVK_ZIP && kind != AVK_GZIP && kind != AVK_TAR) av_ind_layer(p, n, name, depth);      /* pacote: contam os membros, nao os bytes comprimidos */
}
