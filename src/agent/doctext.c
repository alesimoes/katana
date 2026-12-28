/* ---------- agent/doctext.c: o texto de arquivos PDF e de escritorio (docx, xlsx, pptx, odt, ods, odp), em C e sem biblioteca ----------
 * Usado pelo Read (tools/read.c), pela busca em documentos (uioe/conn_docs.c) e pela verificacao das citacoes (uioe/verify.c): os tres
 * veem o MESMO texto, entao a linha que a busca cita e a linha que o Read mostra. O texto sai com a estrutura em marcas de markdown
 * ("## Page 3", "## Slide 2", "## <planilha>", "# Titulo"), que a busca usa como caminho da secao; paragrafos separados por linha vazia,
 * linhas quebradas em DT_WRAP colunas, linhas de tabela com " | ".
 * Os arquivos vem de fora: toda leitura tem limite, a descompressao tem teto e um erro devolve NULL com a mensagem.
 * Limites conhecidos: PDF cifrado nao abre; PDF so de imagem nao tem texto (nao ha OCR); fonte composta sem ToUnicode nao tem mapa de
 * caracteres e e pulada; ordem de leitura e a do fluxo da pagina; datas de planilha saem como o numero gravado. */
#define DT_MAXFILE (16 << 20)       /* arquivo */
#define DT_MAXTEXT (4 << 20)        /* texto extraido */
#define DT_MAXSTREAM (24 << 20)     /* um fluxo descomprimido */
#define DT_MAXINFL ((size_t)96 << 20)   /* soma dos fluxos de um arquivo */
#define DT_WRAP 160
enum { DT_NONE, DT_PDF, DT_DOCX, DT_XLSX, DT_PPTX, DT_ODF };

static int dt_kind(const char *name) {
    const char *dot = strrchr(name, '.'); if (!dot) return DT_NONE;
    if (!strcasecmp(dot, ".pdf")) return DT_PDF;
    if (!strcasecmp(dot, ".docx")) return DT_DOCX;
    if (!strcasecmp(dot, ".xlsx") || !strcasecmp(dot, ".xlsm")) return DT_XLSX;
    if (!strcasecmp(dot, ".pptx")) return DT_PPTX;
    if (!strcasecmp(dot, ".odt") || !strcasecmp(dot, ".ods") || !strcasecmp(dot, ".odp")) return DT_ODF;
    return DT_NONE;
}

/* ---- saida ---- */
typedef struct { char *p; size_t n, cap; } DtBuf;
static void dt_put(DtBuf *b, const char *s, size_t n) {
    if (b->n + n > DT_MAXTEXT) return;
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 4096; while (c < b->n + n + 1) c *= 2;
        char *p = (char *)realloc(b->p, c); if (!p) return;
        b->p = p; b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void dt_puts(DtBuf *b, const char *s) { dt_put(b, s, strlen(s)); }
static void dt_utf8(DtBuf *b, uint32_t c) {
    char u[4]; int n;
    if (c == '\t' || c == 0xA0) c = ' ';
    if (c < 32 && c != '\n') return;
    if (c < 0x80) { u[0] = (char)c; n = 1; }
    else if (c < 0x800) { u[0] = (char)(0xC0 | c >> 6); u[1] = (char)(0x80 | (c & 63)); n = 2; }
    else if (c < 0x10000) { if (c >= 0xD800 && c < 0xE000) return; u[0] = (char)(0xE0 | c >> 12); u[1] = (char)(0x80 | ((c >> 6) & 63)); u[2] = (char)(0x80 | (c & 63)); n = 3; }
    else if (c < 0x110000) { u[0] = (char)(0xF0 | c >> 18); u[1] = (char)(0x80 | ((c >> 12) & 63)); u[2] = (char)(0x80 | ((c >> 6) & 63)); u[3] = (char)(0x80 | (c & 63)); n = 4; }
    else return;
    dt_put(b, u, (size_t)n);
}
/* escreve um paragrafo: espacos juntados, quebrado em DT_WRAP colunas (bytes) no espaco; prefix vai na primeira linha */
static void dt_line(DtBuf *o, const char *prefix, const char *s, size_t n) {
    size_t i = 0; int first = 1;
    while (i < n) {
        while (i < n && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r')) i++;
        if (i >= n) break;
        if (first && prefix) dt_puts(o, prefix);
        first = 0;
        size_t col = 0;
        while (i < n && s[i] != '\n') {
            if (s[i] == ' ') { while (i + 1 < n && s[i + 1] == ' ') i++; if (i + 1 >= n || s[i + 1] == '\n') { i++; break; } }
            size_t j = i + 1; while (j < n && s[j] != ' ' && s[j] != '\n') j++;
            if (col && col + (j - i) > DT_WRAP) break;
            dt_put(o, s + i, j - i); col += j - i; i = j;
        }
        dt_puts(o, "\n");
    }
}
static void dt_blank(DtBuf *o) { if (o->n >= 2 && !(o->p[o->n - 1] == '\n' && o->p[o->n - 2] == '\n')) dt_puts(o, "\n"); }

/* ---- zip ---- */
typedef struct { const uint8_t *f; size_t n; size_t cd; int count; size_t used; } DtZip;
static int zp_open(DtZip *z, const uint8_t *f, size_t n) {
    memset(z, 0, sizeof *z); z->f = f; z->n = n;
    if (n < 22) return 0;
    for (size_t i = n - 22 + 1; i-- > 0 && n - i <= 65557; ) {
        if (memcmp(f + i, "PK\5\6", 4)) continue;
        z->count = (int)im_le16(f + i + 10); z->cd = im_le32(f + i + 16);
        return z->cd < n;
    }
    return 0;
}
/* a entrada i do diretorio central: nome e posicao do registro; devolve a posicao da seguinte, 0 no fim */
static size_t zp_entry(const DtZip *z, size_t at, char *name, size_t cap) {
    if (at + 46 > z->n || memcmp(z->f + at, "PK\1\2", 4)) return 0;
    const size_t nl = im_le16(z->f + at + 28), xl = im_le16(z->f + at + 30), cl = im_le16(z->f + at + 32);
    if (at + 46 + nl > z->n) return 0;
    const size_t l = nl < cap - 1 ? nl : cap - 1; memcpy(name, z->f + at + 46, l); name[l] = 0;
    return at + 46 + nl + xl + cl;
}
/* o conteudo de uma entrada (com um 0 no fim); NULL se nao existe ou nao abre */
static char *zp_get(DtZip *z, const char *want, size_t *outn) {
    char name[300]; size_t at = z->cd;
    for (int i = 0; i < z->count; i++) {
        const size_t nx = zp_entry(z, at, name, sizeof name); if (!nx) return NULL;
        if (strcmp(name, want)) { at = nx; continue; }
        const int flags = (int)im_le16(z->f + at + 8), method = (int)im_le16(z->f + at + 10);
        const size_t cs = im_le32(z->f + at + 20), us = im_le32(z->f + at + 24), lo = im_le32(z->f + at + 42);
        if ((flags & 1) || lo + 30 > z->n || memcmp(z->f + lo, "PK\3\4", 4)) return NULL;
        const size_t data = lo + 30 + im_le16(z->f + lo + 26) + im_le16(z->f + lo + 28);
        if (data > z->n || cs > z->n - data || us > DT_MAXSTREAM || z->used + us > DT_MAXINFL) return NULL;
        z->used += us;
        if (method == 0) { char *o = (char *)malloc(cs + 1); if (!o) return NULL; memcpy(o, z->f + data, cs); o[cs] = 0; *outn = cs; return o; }
        if (method != 8) return NULL;
        return (char *)inflate_dyn(z->f + data, cs, 0, DT_MAXSTREAM, 0, outn);
    }
    return NULL;
}

/* ---- xml: um leitor de marcas e texto, sem arvore ---- */
typedef struct { const char *p, *e; char tag[48]; const char *att, *atte; int close, empty; const char *txt; size_t tn; } DtXml;
static int xm_next(DtXml *x) {      /* 1 = marca (tag, close, empty), 2 = texto (txt, tn), 0 = fim */
    while (x->p < x->e) {
        if (*x->p != '<') {
            const char *s = x->p; while (x->p < x->e && *x->p != '<') x->p++;
            x->txt = s; x->tn = (size_t)(x->p - s); return 2;
        }
        const char *s = x->p + 1;
        if (x->e - s >= 3 && !memcmp(s, "!--", 3)) { const char *q = s + 3; while (q + 3 <= x->e && memcmp(q, "-->", 3)) q++; x->p = q + 3 <= x->e ? q + 3 : x->e; continue; }
        const char *q = s; char quote = 0;
        while (q < x->e && (quote || *q != '>')) { if (quote) { if (*q == quote) quote = 0; } else if (*q == '"' || *q == '\'') quote = *q; q++; }
        x->p = q < x->e ? q + 1 : x->e;
        if (s >= q || *s == '?' || *s == '!') continue;
        x->close = *s == '/'; if (x->close) s++;
        x->empty = q > s && q[-1] == '/';
        size_t l = 0; while (s < q && !isspace((unsigned char)*s) && *s != '/') { if (l < sizeof x->tag - 1) x->tag[l++] = *s; s++; }
        x->tag[l] = 0; x->att = s; x->atte = q;
        return 1;
    }
    return 0;
}
static int dt_entity(const char *s, const char *e, uint32_t *c) {      /* tamanho consumido ou 0 */
    static const struct { const char *n; uint32_t c; } t[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    for (int i = 0; i < 5; i++) { const size_t l = strlen(t[i].n); if ((size_t)(e - s) >= l && !memcmp(s, t[i].n, l)) { *c = t[i].c; return (int)l; } }
    if (e - s > 3 && s[1] == '#') {
        const int hex = s[2] == 'x'; const char *q = s + 2 + hex; uint32_t v = 0;
        while (q < e && q - s < 12 && isxdigit((unsigned char)*q) && (hex || isdigit((unsigned char)*q))) { v = v * (hex ? 16 : 10) + (uint32_t)(isdigit((unsigned char)*q) ? *q - '0' : (tolower((unsigned char)*q) - 'a' + 10)); q++; }
        if (q < e && *q == ';') { *c = v; return (int)(q - s) + 1; }
    }
    return 0;
}
static void xm_text(DtBuf *o, const char *s, size_t n) {
    const char *e = s + n;
    while (s < e) {
        uint32_t c; const int l = *s == '&' ? dt_entity(s, e, &c) : 0;
        if (l) { dt_utf8(o, c); s += l; continue; }
        if (*s == '\n' || *s == '\r' || *s == '\t') dt_put(o, " ", 1); else dt_put(o, s, 1);
        s++;
    }
}
/* o valor de um atributo (nome com prefixo, como no arquivo); 0 se nao ha */
static int xm_att(const DtXml *x, const char *name, char *o, size_t cap) {
    const size_t nl = strlen(name); o[0] = 0;
    for (const char *p = x->att; p && p + nl + 1 < x->atte; p++) {
        if ((p == x->att || isspace((unsigned char)p[-1])) && !memcmp(p, name, nl) && p[nl] == '=' && (p[nl + 1] == '"' || p[nl + 1] == '\'')) {
            const char q = p[nl + 1]; const char *s = p + nl + 2, *e = s; while (e < x->atte && *e != q) e++;
            DtBuf t = {0}; xm_text(&t, s, (size_t)(e - s));
            snprintf(o, cap, "%s", t.p ? t.p : ""); free(t.p); return 1;
        }
    }
    return 0;
}
#define XM_INIT(s, n) { (s), (s) + (n), "", NULL, NULL, 0, 0, NULL, 0 }

/* ---- docx ---- */
static void dt_docx_part(DtZip *z, const char *part, DtBuf *o) {
    size_t n = 0; char *s = zp_get(z, part, &n); if (!s) return;
    DtXml x = XM_INIT(s, n); DtBuf par = {0}, row = {0}; int intext = 0, head = 0, inrow = 0, k, cells = 0;
    while ((k = xm_next(&x))) {
        if (k == 2) { if (intext) xm_text(&par, x.txt, x.tn); continue; }
        if (!strcmp(x.tag, "w:t")) intext = !x.close && !x.empty;
        else if (!strcmp(x.tag, "w:tab")) dt_puts(&par, " ");
        else if ((!strcmp(x.tag, "w:br") || !strcmp(x.tag, "w:cr")) && !x.close) dt_puts(&par, inrow ? " " : "\n");
        else if (!strcmp(x.tag, "w:pStyle")) {
            char v[64]; if (xm_att(&x, "w:val", v, sizeof v)) {
                if (!strcasecmp(v, "Title")) head = 1;
                else if (!strncasecmp(v, "heading", 7) || !strncasecmp(v, "titulo", 6) || !strncasecmp(v, "ttulo", 5) || strstr(v, "berschrift")) { const size_t l = strlen(v); head = l && v[l - 1] >= '1' && v[l - 1] <= '6' ? v[l - 1] - '0' : 1; }
            }
        }
        else if (!strcmp(x.tag, "w:tr")) { inrow = !x.close; if (!x.close) { row.n = 0; cells = 0; } else { dt_line(o, NULL, row.p, row.n); } }
        else if (!strcmp(x.tag, "w:tc") && x.close && inrow) {
            if (cells++) dt_puts(&row, " | ");
            size_t a = 0, b = par.n; while (a < b && par.p[a] == ' ') a++; while (b > a && par.p[b - 1] == ' ') b--;
            dt_put(&row, par.p ? par.p + a : "", b - a); par.n = 0;
        }
        else if (!strcmp(x.tag, "w:p") && (x.close || x.empty)) {
            if (inrow) dt_puts(&par, " ");
            else {
                static const char *const h[] = {"", "# ", "## ", "### ", "#### ", "##### ", "###### "};
                if (par.n) { dt_line(o, head ? h[head] : NULL, par.p, par.n); dt_blank(o); }
                par.n = 0;
            }
            head = 0;
        }
        else if (!strcmp(x.tag, "w:tbl") && x.close) dt_blank(o);
    }
    free(par.p); free(row.p); free(s);
}

/* ---- relacoes do pacote: Id -> Target, resolvido a partir da pasta base ---- */
static int dt_rel(const char *rels, size_t n, const char *id, const char *type, const char *base, char *o, size_t cap) {
    DtXml x = XM_INIT(rels, n); int k;
    while ((k = xm_next(&x))) {
        if (k != 1 || x.close || strcmp(x.tag, "Relationship")) continue;
        char v[300];
        if (id && (!xm_att(&x, "Id", v, sizeof v) || strcmp(v, id))) continue;
        if (type && (!xm_att(&x, "Type", v, sizeof v) || !strstr(v, type))) continue;
        char t[300]; if (!xm_att(&x, "Target", t, sizeof t)) continue;
        const char *r = t; char b[100]; snprintf(b, sizeof b, "%s", base);
        if (*r == '/') { r++; b[0] = 0; }
        while (!strncmp(r, "../", 3)) { r += 3; char *sl = strrchr(b, '/'); if (sl) *sl = 0; else b[0] = 0; }
        snprintf(o, cap, "%s%s%s", b, b[0] ? "/" : "", r);
        return 1;
    }
    return 0;
}

/* ---- pptx ---- */
static void dt_slide_text(const char *s, size_t n, DtBuf *o) {
    DtXml x = XM_INIT(s, n); DtBuf par = {0}; int intext = 0, k;
    while ((k = xm_next(&x))) {
        if (k == 2) { if (intext) xm_text(&par, x.txt, x.tn); continue; }
        if (!strcmp(x.tag, "a:t")) intext = !x.close && !x.empty;
        else if (!strcmp(x.tag, "a:br")) dt_puts(&par, " ");
        else if (!strcmp(x.tag, "a:fld") && !x.close) { char v[40]; if (xm_att(&x, "type", v, sizeof v) && !strcmp(v, "slidenum")) while ((k = xm_next(&x))) if (k == 1 && x.close && !strcmp(x.tag, "a:fld")) break; }
        else if (!strcmp(x.tag, "a:p") && (x.close || x.empty)) { dt_line(o, NULL, par.p, par.n); par.n = 0; }
    }
    free(par.p);
}
static void dt_slide(DtZip *z, const char *part, int num, DtBuf *o) {
    size_t n = 0; char *s = zp_get(z, part, &n); if (!s) return;
    char h[40]; snprintf(h, sizeof h, "## Slide %d\n", num); dt_blank(o); dt_puts(o, h);
    dt_slide_text(s, n, o); free(s);
    const char *bn = strrchr(part, '/'); if (!bn) return;
    char rp[400], np[400], base[100]; snprintf(base, sizeof base, "%.*s", (int)(bn - part), part);
    snprintf(rp, sizeof rp, "%s/_rels/%s.rels", base, bn + 1);
    size_t rn = 0; char *r = zp_get(z, rp, &rn); if (!r) return;
    if (dt_rel(r, rn, NULL, "/notesSlide", base, np, sizeof np)) {
        size_t nn = 0; char *ns = zp_get(z, np, &nn);
        if (ns) { DtBuf t = {0}; dt_slide_text(ns, nn, &t); if (t.n) { dt_puts(o, "Notes:\n"); dt_put(o, t.p, t.n); } free(t.p); free(ns); }
    }
    free(r);
}
static void dt_pptx(DtZip *z, DtBuf *o) {
    size_t n = 0, rn = 0; char *p = zp_get(z, "ppt/presentation.xml", &n), *r = zp_get(z, "ppt/_rels/presentation.xml.rels", &rn);
    int num = 0;
    if (p && r) {
        DtXml x = XM_INIT(p, n); int k;
        while ((k = xm_next(&x)) && num < 1000) {
            if (k != 1 || x.close || strcmp(x.tag, "p:sldId")) continue;
            char id[60], part[400]; if (xm_att(&x, "r:id", id, sizeof id) && dt_rel(r, rn, id, NULL, "ppt", part, sizeof part)) dt_slide(z, part, ++num, o);
        }
    }
    if (!num) for (int i = 1; i < 500; i++) { char part[60]; snprintf(part, sizeof part, "ppt/slides/slide%d.xml", i); const size_t before = o->n; dt_slide(z, part, i, o); if (o->n == before) break; }
    free(p); free(r);
}

/* ---- xlsx ---- */
typedef struct { char *all; size_t *off; int n; } DtStrings;
static void dt_shared(DtZip *z, DtStrings *S) {
    size_t n = 0; char *s = zp_get(z, "xl/sharedStrings.xml", &n); memset(S, 0, sizeof *S); if (!s) return;
    DtXml x = XM_INIT(s, n); DtBuf all = {0}; int cap = 0, intext = 0, phon = 0, k;
    while ((k = xm_next(&x))) {
        if (k == 2) { if (intext && !phon) xm_text(&all, x.txt, x.tn); continue; }
        if (!strcmp(x.tag, "t")) intext = !x.close && !x.empty;
        else if (!strcmp(x.tag, "rPh")) phon = !x.close && !x.empty;
        else if (!strcmp(x.tag, "si")) {
            if (!x.close) {
                if (S->n == cap) { cap = cap ? cap * 2 : 256; size_t *q = (size_t *)realloc(S->off, sizeof *q * (size_t)cap); if (!q) break; S->off = q; }
                S->off[S->n++] = all.n;
                if (x.empty) dt_put(&all, "", 1);
            } else dt_put(&all, "", 1);      /* o 0 que separa */
        }
    }
    S->all = all.p; free(s);
}
static void dt_sheet(DtZip *z, const char *part, const DtStrings *S, DtBuf *o) {
    size_t n = 0; char *s = zp_get(z, part, &n); if (!s) return;
    DtXml x = XM_INIT(s, n); DtBuf row = {0}, val = {0}; int inv = 0, k; char type[16] = "";
    while ((k = xm_next(&x))) {
        if (k == 2) { if (inv) xm_text(&val, x.txt, x.tn); continue; }
        if (!strcmp(x.tag, "c")) {
            if (!x.close) { xm_att(&x, "t", type, sizeof type); val.n = 0; if (val.p) val.p[0] = 0; }
            if (x.close && val.n) {
                const char *v = val.p;
                if (!strcmp(type, "s")) { const int i = atoi(v); v = i >= 0 && i < S->n && S->all && S->off[i] < DT_MAXTEXT ? S->all + S->off[i] : ""; }
                else if (!strcmp(type, "b")) v = atoi(v) ? "TRUE" : "FALSE";
                if (*v) { if (row.n) dt_puts(&row, " | "); for (; *v; v++) dt_put(&row, *v == '\n' ? " " : v, 1); }
                val.n = 0;
            }
        }
        else if (!strcmp(x.tag, "v") || !strcmp(x.tag, "t")) inv = !x.close && !x.empty;
        else if (!strcmp(x.tag, "row")) { if (x.close) dt_line(o, NULL, row.p, row.n); row.n = 0; }
    }
    free(row.p); free(val.p); free(s);
}
static void dt_xlsx(DtZip *z, DtBuf *o) {
    DtStrings S; dt_shared(z, &S);
    size_t n = 0, rn = 0; char *w = zp_get(z, "xl/workbook.xml", &n), *r = zp_get(z, "xl/_rels/workbook.xml.rels", &rn);
    if (w && r) {
        DtXml x = XM_INIT(w, n); int k, num = 0;
        while ((k = xm_next(&x)) && num < 200) {
            if (k != 1 || x.close || strcmp(x.tag, "sheet")) continue;
            char id[60], name[120], part[400];
            if (!xm_att(&x, "r:id", id, sizeof id) || !dt_rel(r, rn, id, NULL, "xl", part, sizeof part)) continue;
            xm_att(&x, "name", name, sizeof name); num++;
            dt_blank(o); dt_puts(o, "## "); dt_puts(o, name); dt_puts(o, "\n");
            dt_sheet(z, part, &S, o);
        }
    }
    free(w); free(r); free(S.all); free(S.off);
}

/* ---- odt, ods, odp: content.xml ---- */
static void dt_odf(DtZip *z, DtBuf *o) {
    size_t n = 0; char *s = zp_get(z, "content.xml", &n); if (!s) return;
    DtXml x = XM_INIT(s, n); DtBuf par = {0}, row = {0}; int depth = 0, head = 0, inrow = 0, cells = 0, slide = 0, k;
    static const char *const h[] = {"", "# ", "## ", "### ", "#### ", "##### ", "###### "};
    while ((k = xm_next(&x))) {
        if (k == 2) { if (depth > 0) xm_text(&par, x.txt, x.tn); continue; }
        if (!strcmp(x.tag, "text:p") || !strcmp(x.tag, "text:h")) {
            if (!x.close && !x.empty) { if (!depth++ && x.tag[5] == 'h') { char v[8]; head = xm_att(&x, "text:outline-level", v, sizeof v) ? atoi(v) : 1; if (head < 1 || head > 6) head = 1; } }
            else if (x.close && depth > 0 && !--depth) {
                if (inrow) dt_puts(&par, " ");
                else { if (par.n) { dt_line(o, head ? h[head] : NULL, par.p, par.n); dt_blank(o); } par.n = 0; }
                head = 0;
            }
        }
        else if (!strcmp(x.tag, "text:s")) { char v[8]; int c = xm_att(&x, "text:c", v, sizeof v) ? atoi(v) : 1; if (c > 40) c = 40; while (c-- > 0) dt_puts(&par, " "); }
        else if (!strcmp(x.tag, "text:tab")) dt_puts(&par, " ");
        else if (!strcmp(x.tag, "text:line-break")) dt_puts(&par, inrow ? " " : "\n");
        else if (!strcmp(x.tag, "table:table") && !x.close) { char v[120]; dt_blank(o); if (xm_att(&x, "table:name", v, sizeof v) && v[0]) { dt_puts(o, "## "); dt_puts(o, v); dt_puts(o, "\n"); } }
        else if (!strcmp(x.tag, "table:table") && x.close) dt_blank(o);
        else if (!strcmp(x.tag, "draw:page") && !x.close) { char t[40]; snprintf(t, sizeof t, "## Slide %d\n", ++slide); dt_blank(o); dt_puts(o, t); }
        else if (!strcmp(x.tag, "table:table-row")) { if (!x.close && !x.empty) { inrow = 1; row.n = 0; cells = 0; par.n = 0; } else if (x.close) { inrow = 0; dt_line(o, NULL, row.p, row.n); } }
        else if (!strcmp(x.tag, "table:table-cell") && x.close && inrow) {
            size_t a = 0, b = par.n; while (a < b && par.p[a] == ' ') a++; while (b > a && par.p[b - 1] == ' ') b--;
            if (b > a) { if (cells++) dt_puts(&row, " | "); dt_put(&row, par.p + a, b - a); }
            par.n = 0;
        }
    }
    free(par.p); free(row.p); free(s);
}

/* ======================= PDF =======================
 * Sem tabela de referencias: os objetos sao achados varrendo o arquivo por "N G obj" (o ultimo vence, como na atualizacao incremental),
 * mais os que estao dentro dos fluxos de objetos (/ObjStm). Depois: arvore de paginas, fontes (ToUnicode, codificacao e larguras) e os
 * operadores de texto do fluxo de cada pagina (e dos formularios XObject que ela desenha). */
#define PD_MAXOBJ 200000
#define PD_MAXPAGES 2000
typedef struct { const char *p, *e; } PdVal;      /* um valor: do primeiro caractere ao fim do trecho que o contem */
typedef struct { int num, seq; PdVal v; } PdObj;      /* seq: a ordem de definicao; a ultima vence */
typedef struct PdFont PdFont;
typedef struct { const uint8_t *f; size_t n; PdObj *obj; int nobj, cobj; char **owned; int nowned, cowned; size_t used;
    PdFont *font; int nfont; int pages; } PdDoc;

static int pd_delim(int c) { return isspace(c) || !c || c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%'; }
static const char *pd_ws(const char *p, const char *e) {
    while (p < e) { if (isspace((unsigned char)*p) || !*p) p++; else if (*p == '%') { while (p < e && *p != '\n' && *p != '\r') p++; } else break; }
    return p;
}
static const char *pd_str_end(const char *p, const char *e) {      /* p no '(' */
    int d = 0;
    for (; p < e; p++) { if (*p == '\\') { p++; continue; } if (*p == '(') d++; else if (*p == ')' && !--d) return p + 1; }
    return e;
}
static const char *pd_skip1(const char *p, const char *e) {      /* um valor, sem juntar "N G R" */
    p = pd_ws(p, e); if (p >= e) return e;
    if (*p == '(') return pd_str_end(p, e);
    if (*p == '<' && p + 1 < e && p[1] == '<') {
        p += 2;
        for (int d = 1; p < e; ) {
            p = pd_ws(p, e); if (p >= e) break;
            if (*p == '(') p = pd_str_end(p, e);
            else if (*p == '<' && p + 1 < e && p[1] == '<') { d++; p += 2; }
            else if (*p == '>' && p + 1 < e && p[1] == '>') { p += 2; if (!--d) return p; }
            else p++;
        }
        return e;
    }
    if (*p == '<') { while (p < e && *p != '>') p++; return p < e ? p + 1 : e; }
    if (*p == '[') {
        p++;
        for (int d = 1; p < e; ) {
            p = pd_ws(p, e); if (p >= e) break;
            if (*p == '(') p = pd_str_end(p, e);
            else if (*p == '[') { d++; p++; }
            else if (*p == ']') { p++; if (!--d) return p; }
            else p++;
        }
        return e;
    }
    if (*p == '/') p++;
    else if (pd_delim((unsigned char)*p)) return p + 1;
    while (p < e && !pd_delim((unsigned char)*p)) p++;
    return p;
}
/* "N G R" a partir de p: 1 e o numero */
static int pd_isref(const char *p, const char *e, int *num, const char **end) {
    p = pd_ws(p, e); long a = 0, b = 0; const char *s = p;
    while (p < e && isdigit((unsigned char)*p) && a < 100000000) a = a * 10 + (*p++ - '0');
    if (p == s || p >= e || !isspace((unsigned char)*p)) return 0;
    p = pd_ws(p, e); s = p;
    while (p < e && isdigit((unsigned char)*p) && b < 100000) b = b * 10 + (*p++ - '0');
    if (p == s || p >= e || !isspace((unsigned char)*p)) return 0;
    p = pd_ws(p, e);
    if (p >= e || *p != 'R' || (p + 1 < e && !pd_delim((unsigned char)p[1]))) return 0;
    *num = (int)a; if (end) *end = p + 1;
    return 1;
}
static const char *pd_skip(const char *p, const char *e) { int n; const char *q; return pd_isref(p, e, &n, &q) ? q : pd_skip1(p, e); }
static int pd_name_is(const char *p, const char *e, const char *name) {
    const size_t l = strlen(name);
    return p < e && *p == '/' && (size_t)(e - p - 1) >= l && !memcmp(p + 1, name, l) && (p + 1 + l >= e || pd_delim((unsigned char)p[1 + l]));
}
/* percorre um dicionario: *it comeca no "<<"; devolve a chave (nome) e o valor; 0 no fim */
static int pd_dict_next(const char **it, const char *e, PdVal *key, PdVal *val) {
    const char *p = pd_ws(*it, e);
    if (p + 1 < e && p[0] == '<' && p[1] == '<') p = pd_ws(p + 2, e);
    if (p >= e || *p != '/') return 0;
    key->p = p; key->e = pd_skip1(p, e);
    val->p = pd_ws(key->e, e); val->e = e;
    *it = pd_skip(val->p, e);
    return val->p < e;
}
static int pd_get(PdVal dict, const char *name, PdVal *out) {
    if (!dict.p || dict.p + 1 >= dict.e || dict.p[0] != '<' || dict.p[1] != '<') return 0;
    const char *it = dict.p; PdVal k, v;
    while (pd_dict_next(&it, dict.e, &k, &v)) if (pd_name_is(k.p, k.e, name)) { *out = v; return 1; }
    return 0;
}
static int pd_cmp_obj(const void *a, const void *b) {
    const PdObj *x = (const PdObj *)a, *y = (const PdObj *)b;
    if (x->num != y->num) return x->num < y->num ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
static int pd_find(const PdDoc *d, int num, PdVal *out) {
    int lo = 0, hi = d->nobj - 1, at = -1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (d->obj[m].num < num) lo = m + 1; else { if (d->obj[m].num == num) at = m; hi = m - 1; } }
    if (at < 0) return 0;
    while (at + 1 < d->nobj && d->obj[at + 1].num == num) at++;
    *out = d->obj[at].v; return 1;
}
/* o valor apontado: segue referencias (no maximo 8) */
static PdVal pd_res(const PdDoc *d, PdVal v) {
    for (int i = 0; i < 8 && v.p; i++) {
        int n; if (!pd_isref(v.p, v.e, &n, NULL)) break;
        if (!pd_find(d, n, &v)) { v.p = v.e = NULL; }
    }
    if (v.p && v.p >= v.e) v.p = v.e = NULL;      /* objeto vazio no fim do arquivo: quem recebe pode ler o primeiro byte */
    return v;
}
static int pd_dget(const PdDoc *d, PdVal dict, const char *name, PdVal *out) {
    if (!pd_get(dict, name, out)) return 0;
    *out = pd_res(d, *out); return out->p != NULL;
}
static double pd_num(PdVal v) { char t[40]; if (!v.p) return 0; size_t l = (size_t)(v.e - v.p); if (l > 39) l = 39; memcpy(t, v.p, l); t[l] = 0; return strtod(t, NULL); }
static void pd_own(PdDoc *d, char *p) {
    if (d->nowned == d->cowned) { d->cowned = d->cowned ? d->cowned * 2 : 64; d->owned = (char **)realloc(d->owned, sizeof(char *) * (size_t)d->cowned); if (!d->owned) die("sem memoria"); }
    d->owned[d->nowned++] = p;
}
/* os bytes de um fluxo, descomprimidos; NULL se nao ha fluxo ou o filtro nao e de texto. O chamador libera */
static char *pd_stream(PdDoc *d, PdVal obj, size_t *outn) {
    if (!obj.p) return NULL;
    const char *p = pd_ws(pd_skip1(obj.p, obj.e), obj.e);
    if (obj.e - p < 6 || memcmp(p, "stream", 6)) return NULL;
    p += 6; if (p < obj.e && *p == '\r') p++; if (p < obj.e && *p == '\n') p++;
    size_t len = 0; PdVal L;
    if (pd_dget(d, obj, "Length", &L)) { const double x = pd_num(L); if (x > 0 && x <= (double)(obj.e - p)) len = (size_t)x; }
    if (len) { const char *q = pd_ws(p + len, obj.e); if (obj.e - q < 9 || memcmp(q, "endstream", 9)) len = 0; }
    if (!len) { const char *q = p; while (q + 9 <= obj.e && memcmp(q, "endstream", 9)) q++; if (q + 9 > obj.e) return NULL; while (q > p && (q[-1] == '\n' || q[-1] == '\r')) q--; len = (size_t)(q - p); }
    if (len > DT_MAXSTREAM) return NULL;
    char *cur = (char *)malloc(len + 1); if (!cur) return NULL;
    memcpy(cur, p, len); cur[len] = 0; size_t n = len;
    PdVal F, parm; char names[4][24]; int nf = 0;
    if (pd_dget(d, obj, "Filter", &F)) {
        const char *it = F.p, *fe = F.e; const int arr = *it == '['; if (arr) it++;
        while (nf < 4) {
            it = pd_ws(it, fe); if (it >= fe || *it != '/') break;
            const char *q = pd_skip1(it, fe); snprintf(names[nf++], 24, "%.*s", (int)(q - it - 1), it + 1); it = q;
            if (!arr) break;
        }
    }
    if (pd_get(obj, "DecodeParms", &parm)) {      /* preditor: nao usado por fluxo de texto; se houver, pula o fluxo */
        parm = pd_res(d, parm);
        PdVal pr; if (parm.p && pd_get(parm, "Predictor", &pr) && pd_num(pr) > 1) { free(cur); return NULL; }
    }
    for (int i = 0; i < nf && cur; i++) {
        if (!strcmp(names[i], "FlateDecode") || !strcmp(names[i], "Fl")) {
            size_t on = 0; char *o = (char *)inflate_dyn((const uint8_t *)cur, n, 1, DT_MAXSTREAM, 1, &on);
            free(cur); cur = o; n = on;
        } else if (!strcmp(names[i], "ASCII85Decode") || !strcmp(names[i], "A85")) {
            char *o = (char *)malloc(n * 4 + 8); if (!o) { free(cur); return NULL; }
            size_t on = 0; uint32_t v = 0; int k = 0;
            for (size_t j = 0; j < n; j++) {
                const int c = (unsigned char)cur[j];
                if (c == '~') break;
                if (c == 'z' && !k) { memset(o + on, 0, 4); on += 4; continue; }
                if (c < '!' || c > 'u') continue;
                v = v * 85 + (uint32_t)(c - '!');
                if (++k == 5) { for (int b = 3; b >= 0; b--) o[on++] = (char)(v >> (8 * b)); v = 0; k = 0; }
            }
            if (k > 1) { for (int j = k; j < 5; j++) v = v * 85 + 84; for (int b = 0; b < k - 1; b++) o[on++] = (char)(v >> (8 * (3 - b))); }
            o[on] = 0; free(cur); cur = o; n = on;
        } else if (!strcmp(names[i], "ASCIIHexDecode") || !strcmp(names[i], "AHx")) {
            size_t on = 0; int hi = -1;
            for (size_t j = 0; j < n && cur[j] != '>'; j++) {
                const int c = (unsigned char)cur[j]; if (!isxdigit(c)) continue;
                const int v = isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
                if (hi < 0) hi = v; else { cur[on++] = (char)(hi << 4 | v); hi = -1; }
            }
            cur[on] = 0; n = on;
        } else { free(cur); return NULL; }      /* imagem, LZW: sem texto aqui */
    }
    if (!cur) return NULL;
    d->used += n; if (d->used > DT_MAXINFL) { free(cur); return NULL; }
    *outn = n; return cur;
}
static void pd_add(PdDoc *d, int num, const char *p, const char *e) {
    if (d->nobj >= PD_MAXOBJ) return;
    if (d->nobj == d->cobj) { d->cobj = d->cobj ? d->cobj * 2 : 512; d->obj = (PdObj *)realloc(d->obj, sizeof *d->obj * (size_t)d->cobj); if (!d->obj) die("sem memoria"); }
    d->obj[d->nobj].num = num; d->obj[d->nobj].seq = d->nobj; d->obj[d->nobj].v.p = p; d->obj[d->nobj].v.e = e; d->nobj++;
}
/* 0 = ok; 1 = cifrado */
static int pd_load(PdDoc *d) {
    const char *f = (const char *)d->f, *e = f + d->n; int enc = 0;
    for (const char *p = f; p + 3 <= e; ) {
        if (p[0] == '/' && e - p > 8 && !memcmp(p, "/Encrypt", 8) && pd_delim((unsigned char)p[8])) { int n; const char *q = pd_ws(p + 8, e); if (pd_isref(q, e, &n, NULL) || (e - q > 2 && q[0] == '<' && q[1] == '<')) enc = 1; }
        if (memcmp(p, "obj", 3) || (p + 3 < e && !pd_delim((unsigned char)p[3]))) { p++; continue; }
        const char *q = p; while (q > f && isspace((unsigned char)q[-1])) q--;
        const char *g1 = q; while (q > f && isdigit((unsigned char)q[-1])) q--;
        if (q == g1) { p += 3; continue; }
        while (q > f && isspace((unsigned char)q[-1])) q--;
        const char *n1 = q; while (q > f && isdigit((unsigned char)q[-1]) && n1 - q < 9) q--;
        if (q == n1) { p += 3; continue; }
        const char *body = pd_ws(p + 3, e), *after = pd_ws(pd_skip1(body, e), e), *end = after;
        if (e - after >= 6 && !memcmp(after, "stream", 6)) {      /* pula os dados: o "obj" dentro deles nao conta */
            const char *s = after + 6; while (s + 9 <= e && memcmp(s, "endstream", 9)) s++;
            end = s + 9 <= e ? s + 9 : e;
        }
        pd_add(d, atoi(q), body, end);
        p = end > p + 3 ? end : p + 3;
    }
    if (enc) return 1;
    if (d->nobj) qsort(d->obj, (size_t)d->nobj, sizeof *d->obj, pd_cmp_obj);
    /* objetos comprimidos */
    const int direct = d->nobj; PdVal *st = NULL; int ns = 0;
    st = (PdVal *)malloc(sizeof *st * (size_t)(direct + 1)); if (!st) die("sem memoria");
    for (int i = 0; i < direct; i++) { PdVal t; if (pd_get(d->obj[i].v, "Type", &t) && pd_name_is(t.p, t.e, "ObjStm")) st[ns++] = d->obj[i].v; }
    int seq = PD_MAXOBJ;
    for (int i = 0; i < ns; i++) {
        PdVal N, F; if (!pd_dget(d, st[i], "N", &N) || !pd_dget(d, st[i], "First", &F)) continue;
        size_t n = 0; char *s = pd_stream(d, st[i], &n); if (!s) continue;
        pd_own(d, s);
        const int cnt = (int)pd_num(N); const size_t first = (size_t)pd_num(F);
        const char *p = s, *se = s + n;
        for (int k = 0; k < cnt && k < 20000 && first < n; k++) {
            p = pd_ws(p, se); const int num = atoi(p); p = pd_ws(pd_skip1(p, se), se); const size_t off = (size_t)atol(p); p = pd_skip1(p, se);
            PdVal old;
            if (off >= n - first) continue;
            /* um objeto direto posterior ao fluxo (atualizacao) vence */
            int newer = 0; { int lo = 0, hi = direct - 1; while (lo <= hi) { const int m = (lo + hi) / 2; if (d->obj[m].num < num) lo = m + 1; else if (d->obj[m].num > num) hi = m - 1; else { old = d->obj[m].v; if (old.p > st[i].p) newer = 1; lo = m + 1; } } }
            if (!newer) { pd_add(d, num, s + first + off, se); if (d->nobj) d->obj[d->nobj - 1].seq = seq++; }
        }
    }
    free(st);
    /* os comprimidos entram depois; no desempate do numero vale a ordem do endereco, entao o direto antigo do mesmo numero e trocado aqui */
    if (d->nobj > direct) {
        char *drop = (char *)calloc((size_t)d->nobj, 1); if (!drop) die("sem memoria");
        for (int j = direct; j < d->nobj; j++) {
            int lo = 0, hi = direct - 1;
            while (lo <= hi) { const int m = (lo + hi) / 2; if (d->obj[m].num < d->obj[j].num) lo = m + 1; else hi = m - 1; }
            for (; lo < direct && d->obj[lo].num == d->obj[j].num; lo++) drop[lo] = 1;
        }
        int k = 0; for (int i = 0; i < d->nobj; i++) if (!drop[i]) d->obj[k++] = d->obj[i];
        d->nobj = k; free(drop);
        qsort(d->obj, (size_t)d->nobj, sizeof *d->obj, pd_cmp_obj);
    }
    return 0;
}

/* ---- fontes ---- */
typedef struct { uint32_t lo, hi; uint32_t u[4]; int nu; } PdMap;
typedef struct { uint32_t lo, hi; float w; } PdW;
struct PdFont { PdVal dict; int two; PdMap *map; int nmap, cmap; uint16_t enc[256]; float width[256]; float dw; PdW *w; int nw, cw; };
static void pd_map_add(PdFont *f, uint32_t lo, uint32_t hi, const uint32_t *u, int nu) {
    if (f->nmap >= 70000 || nu <= 0) return;
    if (f->nmap == f->cmap) { f->cmap = f->cmap ? f->cmap * 2 : 128; f->map = (PdMap *)realloc(f->map, sizeof *f->map * (size_t)f->cmap); if (!f->map) die("sem memoria"); }
    PdMap *m = &f->map[f->nmap++]; m->lo = lo; m->hi = hi; m->nu = nu > 4 ? 4 : nu; memcpy(m->u, u, sizeof *u * (size_t)m->nu);
}
static void pd_w_add(PdFont *f, uint32_t lo, uint32_t hi, float w) {
    if (f->nw >= 70000) return;
    if (f->nw == f->cw) { f->cw = f->cw ? f->cw * 2 : 128; f->w = (PdW *)realloc(f->w, sizeof *f->w * (size_t)f->cw); if (!f->w) die("sem memoria"); }
    f->w[f->nw].lo = lo; f->w[f->nw].hi = hi; f->w[f->nw].w = w; f->nw++;
}
static int pd_cmp_u32(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }      /* PdMap e PdW comecam por lo */
/* uma string do PDF, literal ou hexadecimal, em bytes */
static size_t pd_string(const char *p, const char *e, uint8_t *o, size_t cap) {
    size_t n = 0;
    if (p >= e) return 0;
    if (*p == '<') {
        int hi = -1;
        for (p++; p < e && *p != '>' && n < cap; p++) {
            const int c = (unsigned char)*p; if (!isxdigit(c)) continue;
            const int v = isdigit(c) ? c - '0' : tolower(c) - 'a' + 10;
            if (hi < 0) hi = v; else { o[n++] = (uint8_t)(hi << 4 | v); hi = -1; }
        }
        if (hi >= 0 && n < cap) o[n++] = (uint8_t)(hi << 4);
        return n;
    }
    if (*p != '(') return 0;
    int d = 1;
    for (p++; p < e && n < cap; p++) {
        int c = (unsigned char)*p;
        if (c == '\\' && p + 1 < e) {
            c = (unsigned char)*++p;
            if (c >= '0' && c <= '7') { int v = c - '0'; for (int k = 0; k < 2 && p + 1 < e && p[1] >= '0' && p[1] <= '7'; k++) v = v * 8 + (*++p - '0'); o[n++] = (uint8_t)v; continue; }
            if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t'; else if (c == 'b') c = 8; else if (c == 'f') c = 12;
            else if (c == '\n') continue; else if (c == '\r') { if (p + 1 < e && p[1] == '\n') p++; continue; }
        } else if (c == '(') d++;
        else if (c == ')' && !--d) break;
        o[n++] = (uint8_t)c;
    }
    return n;
}
static uint32_t pd_code(const uint8_t *b, size_t n) { uint32_t v = 0; for (size_t i = 0; i < n && i < 4; i++) v = v << 8 | b[i]; return v; }
static int pd_utf16(const uint8_t *b, size_t n, uint32_t *u, int cap) {
    int k = 0;
    if (n == 1) { u[0] = b[0]; return 1; }
    for (size_t i = 0; i + 1 < n && k < cap; i += 2) {
        uint32_t c = (uint32_t)b[i] << 8 | b[i + 1];
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) { const uint32_t l = (uint32_t)b[i + 2] << 8 | b[i + 3]; c = 0x10000 + ((c - 0xD800) << 10) + (l - 0xDC00); i += 2; }
        u[k++] = c;
    }
    return k;
}
static void pd_cmap(PdFont *f, const char *s, size_t n) {
    const char *p = s, *e = s + n; int mode = 0;
    uint8_t a[16], b[16], c[64];
    while ((p = pd_ws(p, e)) < e) {
        if (*p == '<' && !(p + 1 < e && p[1] == '<') && mode) {
            const char *q = pd_skip1(p, e); const size_t an = pd_string(p, q, a, sizeof a); p = pd_ws(q, e);
            if (mode == 1) {      /* bfchar: origem destino */
                q = pd_skip1(p, e); const size_t cn = pd_string(p, q, c, sizeof c); p = q;
                uint32_t u[4]; const int nu = pd_utf16(c, cn, u, 4); const uint32_t k = pd_code(a, an);
                pd_map_add(f, k, k, u, nu);
            } else {      /* bfrange: inicio fim destino | [destinos] */
                q = pd_skip1(p, e); const size_t bn = pd_string(p, q, b, sizeof b); p = pd_ws(q, e);
                const uint32_t lo = pd_code(a, an), hi = pd_code(b, bn);
                if (p < e && *p == '[') {
                    p++; uint32_t k = lo;
                    while ((p = pd_ws(p, e)) < e && *p != ']') { q = pd_skip1(p, e); const size_t cn = pd_string(p, q, c, sizeof c); uint32_t u[4]; const int nu = pd_utf16(c, cn, u, 4); if (k <= hi) pd_map_add(f, k, k, u, nu); k++; p = q; }
                    if (p < e) p++;
                } else { q = pd_skip1(p, e); const size_t cn = pd_string(p, q, c, sizeof c); p = q; uint32_t u[4]; const int nu = pd_utf16(c, cn, u, 4); if (hi >= lo && hi - lo < 65536) pd_map_add(f, lo, hi, u, nu); }
            }
            continue;
        }
        const char *q = pd_skip1(p, e); if (q <= p) q = p + 1;
        const size_t l = (size_t)(q - p);
        if (l == 11 && !memcmp(p, "beginbfchar", 11)) mode = 1;
        else if (l == 12 && !memcmp(p, "beginbfrange", 12)) mode = 2;
        else if (l >= 9 && !memcmp(p, "endbf", 5)) mode = 0;
        p = q;
    }
    if (f->nmap) qsort(f->map, (size_t)f->nmap, sizeof *f->map, pd_cmp_u32);
}
static const uint16_t g_dt_cp1252[32] = {0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0, 0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178};
static const uint16_t g_dt_macroman[128] = {
    0xC4,0xC5,0xC7,0xC9,0xD1,0xD6,0xDC,0xE1,0xE0,0xE2,0xE4,0xE3,0xE5,0xE7,0xE9,0xE8,0xEA,0xEB,0xED,0xEC,0xEE,0xEF,0xF1,0xF3,0xF2,0xF4,0xF6,0xF5,0xFA,0xF9,0xFB,0xFC,
    0x2020,0xB0,0xA2,0xA3,0xA7,0x2022,0xB6,0xDF,0xAE,0xA9,0x2122,0xB4,0xA8,0x2260,0xC6,0xD8,0x221E,0xB1,0x2264,0x2265,0xA5,0xB5,0x2202,0x2211,0x220F,0x3C0,0x222B,0xAA,0xBA,0x3A9,0xE6,0xF8,
    0xBF,0xA1,0xAC,0x221A,0x192,0x2248,0x2206,0xAB,0xBB,0x2026,0xA0,0xC0,0xC3,0xD5,0x152,0x153,0x2013,0x2014,0x201C,0x201D,0x2018,0x2019,0xF7,0x25CA,0xFF,0x178,0x2044,0x20AC,0x2039,0x203A,0xFB01,0xFB02,
    0x2021,0xB7,0x201A,0x201E,0x2030,0xC2,0xCA,0xC1,0xCB,0xC8,0xCD,0xCE,0xCF,0xCC,0xD3,0xD4,0xF8FF,0xD2,0xDA,0xDB,0xD9,0x131,0x2C6,0x2DC,0xAF,0x2D8,0x2D9,0x2DA,0xB8,0x2DD,0x2DB,0x2C7};
/* nome de glifo -> caractere (os que aparecem em texto latino) */
static uint32_t pd_glyph(const char *n) {
    static const struct { const char *n; uint16_t c; } t[] = {
        {"space",' '},{"exclam",'!'},{"quotedbl",'"'},{"numbersign",'#'},{"dollar",'$'},{"percent",'%'},{"ampersand",'&'},{"quotesingle",'\''},{"parenleft",'('},{"parenright",')'},{"asterisk",'*'},{"plus",'+'},{"comma",','},{"hyphen",'-'},{"period",'.'},{"slash",'/'},
        {"zero",'0'},{"one",'1'},{"two",'2'},{"three",'3'},{"four",'4'},{"five",'5'},{"six",'6'},{"seven",'7'},{"eight",'8'},{"nine",'9'},{"colon",':'},{"semicolon",';'},{"less",'<'},{"equal",'='},{"greater",'>'},{"question",'?'},{"at",'@'},
        {"bracketleft",'['},{"backslash",'\\'},{"bracketright",']'},{"underscore",'_'},{"braceleft",'{'},{"bar",'|'},{"braceright",'}'},{"asciitilde",'~'},{"asciicircum",'^'},{"grave",'`'},
        {"quoteleft",0x2018},{"quoteright",0x2019},{"quotedblleft",0x201C},{"quotedblright",0x201D},{"endash",0x2013},{"emdash",0x2014},{"bullet",0x2022},{"ellipsis",0x2026},{"fi",0xFB01},{"fl",0xFB02},{"degree",0xB0},{"section",0xA7},{"Euro",0x20AC},{"minus",'-'},
        {"aacute",0xE1},{"agrave",0xE0},{"acircumflex",0xE2},{"atilde",0xE3},{"adieresis",0xE4},{"ccedilla",0xE7},{"eacute",0xE9},{"egrave",0xE8},{"ecircumflex",0xEA},{"edieresis",0xEB},{"iacute",0xED},{"icircumflex",0xEE},{"ntilde",0xF1},{"oacute",0xF3},{"ograve",0xF2},{"ocircumflex",0xF4},{"otilde",0xF5},{"odieresis",0xF6},{"uacute",0xFA},{"ucircumflex",0xFB},{"udieresis",0xFC},
        {"Aacute",0xC1},{"Agrave",0xC0},{"Acircumflex",0xC2},{"Atilde",0xC3},{"Adieresis",0xC4},{"Ccedilla",0xC7},{"Eacute",0xC9},{"Egrave",0xC8},{"Ecircumflex",0xCA},{"Iacute",0xCD},{"Ntilde",0xD1},{"Oacute",0xD3},{"Ocircumflex",0xD4},{"Otilde",0xD5},{"Odieresis",0xD6},{"Uacute",0xDA},{"Udieresis",0xDC},{"germandbls",0xDF},{NULL,0}};
    if (n[0] && !n[1]) return (unsigned char)n[0];
    if (!strncmp(n, "uni", 3) && strlen(n) >= 7) return (uint32_t)strtoul(n + 3, NULL, 16);
    for (int i = 0; t[i].n; i++) if (!strcmp(n, t[i].n)) return t[i].c;
    return 0;
}
static PdFont *pd_font(PdDoc *d, PdVal ref) {
    PdVal dict = pd_res(d, ref); if (!dict.p) return NULL;
    for (int i = 0; i < d->nfont; i++) if (d->font[i].dict.p == dict.p) return &d->font[i];
    if (d->nfont >= 256) return NULL;
    PdFont *f = &d->font[d->nfont++]; memset(f, 0, sizeof *f); f->dict = dict; f->dw = 500;
    PdVal v, sub; const int type0 = pd_dget(d, dict, "Subtype", &sub) && pd_name_is(sub.p, sub.e, "Type0"); f->two = type0;
    for (int c = 0; c < 256; c++) f->enc[c] = c >= 0x80 && c < 0xA0 ? g_dt_cp1252[c - 0x80] : (uint16_t)c;
    PdVal enc;
    if (!type0 && pd_dget(d, dict, "Encoding", &enc)) {
        PdVal base = enc, b2;
        if (enc.p[0] == '<' && pd_dget(d, enc, "BaseEncoding", &b2)) base = b2;
        if (pd_name_is(base.p, base.e, "MacRomanEncoding")) for (int c = 128; c < 256; c++) f->enc[c] = g_dt_macroman[c - 128];
        if (enc.p[0] == '<' && pd_dget(d, enc, "Differences", &v) && *v.p == '[') {
            const char *p = v.p + 1; int code = 0;
            while ((p = pd_ws(p, v.e)) < v.e && *p != ']') {
                const char *q = pd_skip1(p, v.e); if (q <= p) break;
                if (*p == '/') { char nm[40]; snprintf(nm, sizeof nm, "%.*s", (int)(q - p - 1), p + 1); const uint32_t u = pd_glyph(nm); if (code >= 0 && code < 256 && u && u < 0x10000) f->enc[code] = (uint16_t)u; code++; }
                else code = atoi(p);
                p = q;
            }
        }
    }
    PdVal tu; if (pd_get(dict, "ToUnicode", &tu)) { const PdVal s = pd_res(d, tu); size_t n = 0; char *b = pd_stream(d, s, &n); if (b) { pd_cmap(f, b, n); free(b); } }
    if (!type0) {
        PdVal fc, ws; int first = pd_dget(d, dict, "FirstChar", &fc) ? (int)pd_num(fc) : 0;
        if (pd_dget(d, dict, "Widths", &ws) && *ws.p == '[') {
            const char *p = ws.p + 1;
            for (int c = first; c >= 0 && c < 256 && (p = pd_ws(p, ws.e)) < ws.e && *p != ']'; c++) { const char *q = pd_skip(p, ws.e); PdVal w = {p, q}; f->width[c] = (float)pd_num(pd_res(d, w)); p = q; }
        }
    } else {
        PdVal desc; if (pd_dget(d, dict, "DescendantFonts", &desc)) {
            if (*desc.p == '[') { PdVal first = {pd_ws(desc.p + 1, desc.e), desc.e}; desc = pd_res(d, first); }
            PdVal dw, w;
            if (desc.p && pd_dget(d, desc, "DW", &dw)) f->dw = (float)pd_num(dw); else f->dw = 1000;
            if (desc.p && pd_dget(d, desc, "W", &w) && *w.p == '[') {
                const char *p = w.p + 1;
                while ((p = pd_ws(p, w.e)) < w.e && *p != ']') {
                    const uint32_t a = (uint32_t)atoi(p); p = pd_ws(pd_skip1(p, w.e), w.e); if (p >= w.e) break;
                    if (*p == '[') { uint32_t c = a; for (p++; (p = pd_ws(p, w.e)) < w.e && *p != ']'; c++) { const char *q = pd_skip1(p, w.e); PdVal x = {p, q}; pd_w_add(f, c, c, (float)pd_num(x)); if (q <= p) break; p = q; } if (p < w.e) p++; }
                    else { const uint32_t b = (uint32_t)atoi(p); p = pd_ws(pd_skip1(p, w.e), w.e); if (p >= w.e) break; const char *q = pd_skip1(p, w.e); PdVal x = {p, q}; pd_w_add(f, a, b, (float)pd_num(x)); p = q; }
                }
                if (f->nw) qsort(f->w, (size_t)f->nw, sizeof *f->w, pd_cmp_u32);
            }
        }
    }
    return f;
}
static float pd_width(const PdFont *f, uint32_t c) {
    if (!f) return 500;
    if (!f->two) return c < 256 && f->width[c] > 0 ? f->width[c] : 500;
    int lo = 0, hi = f->nw - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (f->w[m].hi < c) lo = m + 1; else if (f->w[m].lo > c) hi = m - 1; else return f->w[m].w; }
    return f->dw;
}
static void pd_glyph_out(DtBuf *o, const PdFont *f, uint32_t c) {
    if (f && f->nmap) {
        int lo = 0, hi = f->nmap - 1, at = -1;
        while (lo <= hi) { const int m = (lo + hi) / 2; if (f->map[m].lo <= c) { at = m; lo = m + 1; } else hi = m - 1; }
        if (at >= 0 && c <= f->map[at].hi) {
            const PdMap *m = &f->map[at];
            for (int i = 0; i < m->nu; i++) {
                uint32_t u = m->u[i] + (i == m->nu - 1 ? c - m->lo : 0);
                if (u >= 0xFB00 && u <= 0xFB04) { static const char *const lig[] = {"ff", "fi", "fl", "ffi", "ffl"}; dt_puts(o, lig[u - 0xFB00]); }      /* ligaduras separadas: a busca casa a palavra */
                else dt_utf8(o, u);
            }
            return;
        }
    }
    if (f && f->two) return;      /* composta sem mapa: o codigo e um indice de glifo, nao um caractere */
    const uint32_t u = f ? f->enc[c & 255] : c;
    if (u == 0xFB01) dt_puts(o, "fi"); else if (u == 0xFB02) dt_puts(o, "fl"); else dt_utf8(o, u);
}

/* ---- conteudo da pagina ---- */
typedef struct { double a, b, c, d, e, f; } PdMx;
static PdMx pd_mul(PdMx x, PdMx y) { const PdMx r = {x.a * y.a + x.b * y.c, x.a * y.b + x.b * y.d, x.c * y.a + x.d * y.c, x.c * y.b + x.d * y.d, x.e * y.a + x.f * y.c + y.e, x.e * y.b + x.f * y.d + y.f}; return r; }
typedef struct { DtBuf line; double x, y, size; int has; DtBuf *out; long chars; } PdPage;
static void pd_flush(PdPage *g) { dt_line(g->out, NULL, g->line.p, g->line.n); g->line.n = 0; if (g->line.p) g->line.p[0] = 0; }
/* o proximo glifo sai em (x, y) do dispositivo: decide quebra de linha, paragrafo ou espaco */
static void pd_move(PdPage *g, double x, double y, double size) {
    if (g->has) {
        const double s = size > g->size ? size : g->size, dy = g->y - y;
        if (fabs(dy) > 0.45 * s) { pd_flush(g); if (dy > 1.75 * s || dy < -3 * s) dt_blank(g->out); }
        else if ((x - g->x > 0.18 * s || g->x - x > 2 * s) && g->line.n && g->line.p[g->line.n - 1] != ' ') dt_put(&g->line, " ", 1);
    }
}
static void pd_content(PdDoc *d, const char *s, size_t n, PdVal res, PdMx ctm, PdPage *g, int depth) {
    const char *p = s, *e = s + n;
    PdVal args[8]; int na = 0;
    PdMx stack[32], tm = {1, 0, 0, 1, 0, 0}, lm = tm; int ns = 0;
    PdFont *font = NULL; double size = 1, tl = 0, tc = 0, tw = 0, th = 1;
    PdVal fonts = {0}, xobj = {0}; if (res.p) { pd_dget(d, res, "Font", &fonts); pd_dget(d, res, "XObject", &xobj); }
    uint8_t *str = (uint8_t *)malloc(8192); if (!str) return;
    while ((p = pd_ws(p, e)) < e && g->out->n < DT_MAXTEXT) {
        const char *q = pd_skip1(p, e); if (q <= p) q = p + 1;
        const int c = (unsigned char)*p;
        if (c == '(' || c == '<' || c == '[' || c == '/' || isdigit(c) || c == '-' || c == '+' || c == '.') {
            if (na == 8) { memmove(args, args + 1, sizeof *args * 7); na = 7; }
            args[na].p = p; args[na].e = q; na++; p = q; continue;
        }
        char op[8]; snprintf(op, sizeof op, "%.*s", (int)(q - p < 7 ? q - p : 7), p); p = q;
#define A(i) (na >= (i) ? pd_num(args[na - (i)]) : 0)
        int show = 0, nl = 0;
        if (!strcmp(op, "q")) { if (ns < 32) stack[ns++] = ctm; }
        else if (!strcmp(op, "Q")) { if (ns > 0) ctm = stack[--ns]; }
        else if (!strcmp(op, "cm") && na >= 6) { const PdMx m = {A(6), A(5), A(4), A(3), A(2), A(1)}; ctm = pd_mul(m, ctm); }
        else if (!strcmp(op, "BT")) { tm.a = 1; tm.b = 0; tm.c = 0; tm.d = 1; tm.e = 0; tm.f = 0; lm = tm; }
        else if (!strcmp(op, "Tf") && na >= 2) {
            size = A(1); PdVal nm = args[na - 2], ref; font = NULL;
            if (fonts.p && *nm.p == '/') { char t[80]; snprintf(t, sizeof t, "%.*s", (int)(nm.e - nm.p - 1), nm.p + 1); if (pd_get(fonts, t, &ref)) font = pd_font(d, ref); }
        }
        else if (!strcmp(op, "TL")) tl = A(1);
        else if (!strcmp(op, "Tc")) tc = A(1);
        else if (!strcmp(op, "Tw")) tw = A(1);
        else if (!strcmp(op, "Tz")) th = A(1) / 100.0;
        else if ((!strcmp(op, "Td") || !strcmp(op, "TD")) && na >= 2) { const PdMx m = {1, 0, 0, 1, A(2), A(1)}; if (op[1] == 'D') tl = -A(1); lm = pd_mul(m, lm); tm = lm; }
        else if (!strcmp(op, "Tm") && na >= 6) { lm.a = A(6); lm.b = A(5); lm.c = A(4); lm.d = A(3); lm.e = A(2); lm.f = A(1); tm = lm; }
        else if (!strcmp(op, "T*")) nl = 1;
        else if (!strcmp(op, "Tj") || !strcmp(op, "TJ")) show = 1;
        else if (!strcmp(op, "'")) { nl = 1; show = 1; }
        else if (!strcmp(op, "\"")) { if (na >= 3) { tw = A(3); tc = A(2); } nl = 1; show = 1; }
        else if (!strcmp(op, "BI")) {      /* imagem no proprio fluxo: pula ate "EI" */
            while (p + 2 < e && !(isspace((unsigned char)p[0]) && p[1] == 'E' && p[2] == 'I' && (p + 3 >= e || pd_delim((unsigned char)p[3])))) p++;
            p = p + 3 < e ? p + 3 : e;
        }
        else if (!strcmp(op, "Do") && na >= 1 && depth < 4 && xobj.p && *args[na - 1].p == '/') {
            char t[80]; PdVal ref, sub, r2, mx; snprintf(t, sizeof t, "%.*s", (int)(args[na - 1].e - args[na - 1].p - 1), args[na - 1].p + 1);
            if (pd_get(xobj, t, &ref)) {
                const PdVal x = pd_res(d, ref);
                if (x.p && pd_dget(d, x, "Subtype", &sub) && pd_name_is(sub.p, sub.e, "Form")) {
                    PdMx m = ctm;
                    if (pd_dget(d, x, "Matrix", &mx) && *mx.p == '[') { double v[6] = {1, 0, 0, 1, 0, 0}; const char *a = mx.p + 1; for (int i = 0; i < 6; i++) { a = pd_ws(a, mx.e); const char *b = pd_skip1(a, mx.e); PdVal nv = {a, b}; v[i] = pd_num(nv); a = b; } const PdMx fm = {v[0], v[1], v[2], v[3], v[4], v[5]}; m = pd_mul(fm, ctm); }
                    if (!pd_dget(d, x, "Resources", &r2)) r2 = res;
                    size_t xn = 0; char *xs = pd_stream(d, x, &xn);
                    if (xs) { pd_content(d, xs, xn, r2, m, g, depth + 1); free(xs); }
                }
            }
        }
        if (nl) { const PdMx m = {1, 0, 0, 1, 0, -(tl ? tl : size * 1.2)}; lm = pd_mul(m, lm); tm = lm; }
        if (show && na >= 1) {
            const PdVal a = args[na - 1];
            const char *it = a.p; const int arr = *it == '['; if (arr) it++;
            const char *ae = arr ? a.e - 1 : a.e;
            while ((it = pd_ws(it, ae)) < ae) {
                const char *iq = pd_skip1(it, ae); if (iq <= it) break;
                if (*it == '(' || *it == '<') {
                    const size_t sn = pd_string(it, iq, str, 8192);
                    const int two = font && font->two;
                    PdMx r = pd_mul(tm, ctm); const double dsize = fabs(size) * sqrt(r.c * r.c + r.d * r.d);
                    pd_move(g, r.e, r.f, dsize);
                    for (size_t i = 0; i < sn; i += two ? 2 : 1) {
                        const uint32_t code = two ? (uint32_t)str[i] << 8 | (i + 1 < sn ? str[i + 1] : 0) : str[i];
                        pd_glyph_out(&g->line, font, code); g->chars++;
                        const double adv = (pd_width(font, code) / 1000.0 * size + tc + (!two && code == 32 ? tw : 0)) * th;
                        tm.e += adv * tm.a; tm.f += adv * tm.b;
                    }
                    r = pd_mul(tm, ctm); g->x = r.e; g->y = r.f; g->size = dsize; g->has = 1;
                } else {
                    PdVal k = {it, iq}; const double adv = -pd_num(k) / 1000.0 * size * th;
                    tm.e += adv * tm.a; tm.f += adv * tm.b;
                }
                it = iq;
            }
        }
        na = 0;
#undef A
    }
    free(str);
}
static void pd_page(PdDoc *d, PdVal page, PdVal res, DtBuf *o, long *chars) {
    char h[40]; snprintf(h, sizeof h, "## Page %d\n", ++d->pages); dt_blank(o); dt_puts(o, h);
    PdVal cont; if (!pd_get(page, "Contents", &cont)) return;
    DtBuf all = {0}; PdVal c = pd_res(d, cont);
    if (c.p && *c.p == '[') {
        const char *p = c.p + 1;
        while ((p = pd_ws(p, c.e)) < c.e && *p != ']') {
            const char *q = pd_skip(p, c.e); if (q <= p) break;
            PdVal it = {p, q}; size_t n = 0; char *s = pd_stream(d, pd_res(d, it), &n); if (s) { dt_put(&all, s, n); dt_put(&all, "\n", 1); free(s); }
            p = q;
        }
    } else { size_t n = 0; char *s = pd_stream(d, c, &n); if (s) { dt_put(&all, s, n); free(s); } }
    if (!all.n) { free(all.p); return; }
    PdPage g; memset(&g, 0, sizeof g); g.out = o;
    const PdMx id = {1, 0, 0, 1, 0, 0};
    pd_content(d, all.p, all.n, res, id, &g, 0);
    pd_flush(&g); *chars += g.chars;
    free(g.line.p); free(all.p);
}
static void pd_tree(PdDoc *d, PdVal node, PdVal res, DtBuf *o, long *chars, int depth, int *visited) {
    if (!node.p || depth > 32 || ++*visited > PD_MAXPAGES * 3 || d->pages >= PD_MAXPAGES) return;
    PdVal r, kids, type;
    if (pd_dget(d, node, "Resources", &r)) res = r;
    if (pd_dget(d, node, "Kids", &kids) && *kids.p == '[') {
        const char *p = kids.p + 1;
        while ((p = pd_ws(p, kids.e)) < kids.e && *p != ']') {
            const char *q = pd_skip(p, kids.e); if (q <= p) break;
            PdVal it = {p, q}; pd_tree(d, pd_res(d, it), res, o, chars, depth + 1, visited);
            p = q;
        }
    } else if (pd_dget(d, node, "Type", &type) && pd_name_is(type.p, type.e, "Page")) pd_page(d, node, res, o, chars);
}
static const char *dt_pdf(const uint8_t *f, size_t n, DtBuf *o) {
    int sig = 0; for (size_t i = 0; i + 5 <= n && i < 1024 && !sig; i++) sig = !memcmp(f + i, "%PDF-", 5);
    if (!sig) return "not a PDF file";
    PdDoc d; memset(&d, 0, sizeof d); d.f = f; d.n = n;
    d.font = (PdFont *)calloc(256, sizeof *d.font); if (!d.font) return "out of memory";
    const char *err = NULL; long chars = 0;
    if (pd_load(&d)) err = "the PDF is encrypted";
    else {
        int visited = 0; const PdVal none = {0};
        for (int i = d.nobj - 1; i >= 0 && !d.pages; i--) {      /* o catalogo mais novo primeiro */
            PdVal t, pages; if (pd_get(d.obj[i].v, "Type", &t) && pd_name_is(t.p, t.e, "Catalog") && pd_dget(&d, d.obj[i].v, "Pages", &pages)) pd_tree(&d, pages, none, o, &chars, 0, &visited);
        }
        if (!d.pages) for (int i = 0; i < d.nobj && d.pages < PD_MAXPAGES; i++) {
            PdVal t, r = {0}; if (pd_get(d.obj[i].v, "Type", &t) && pd_name_is(t.p, t.e, "Page")) { pd_dget(&d, d.obj[i].v, "Resources", &r); pd_page(&d, d.obj[i].v, r, o, &chars); }
        }
        if (!d.pages) err = "no page was found in the PDF";
        else if (!chars) err = "the PDF has no extractable text (it may be a scanned image)";
    }
    for (int i = 0; i < d.nfont; i++) { free(d.font[i].map); free(d.font[i].w); }
    for (int i = 0; i < d.nowned; i++) free(d.owned[i]);
    free(d.owned); free(d.obj); free(d.font);
    return err;
}

/* o texto de um documento em memoria (f[n] tem de ser legivel e 0); NULL com a mensagem em err. O chamador libera */
static char *dt_extract(const uint8_t *f, size_t n, int kind, size_t *outn, char *err, size_t cap) {
    DtBuf o = {0}; const char *bad = NULL; *outn = 0;
    if (kind == DT_PDF) bad = dt_pdf(f, n, &o);
    else {
        DtZip z;
        if (!zp_open(&z, f, n)) bad = "not a valid office file (no zip directory; it may be encrypted or damaged)";
        else if (kind == DT_DOCX) { dt_docx_part(&z, "word/document.xml", &o); dt_docx_part(&z, "word/footnotes.xml", &o); }
        else if (kind == DT_PPTX) dt_pptx(&z, &o);
        else if (kind == DT_XLSX) dt_xlsx(&z, &o);
        else if (kind == DT_ODF) dt_odf(&z, &o);
        else bad = "unsupported format";
        if (!bad && !o.n) bad = "no text was found in the file";
    }
    if (bad) { if (err && cap) snprintf(err, cap, "%s", bad); free(o.p); return NULL; }
    while (o.n > 1 && o.p[o.n - 1] == '\n' && o.p[o.n - 2] == '\n') o.p[--o.n] = 0;
    *outn = o.n; return o.p;
}

/* cache em memoria por (caminho, tamanho, mtime): a mesma pergunta le o arquivo na busca e de novo na verificacao, e o Read depois.
   O erro tambem fica guardado (texto NULL), para um arquivo ruim nao ser aberto a cada pergunta */
#define DT_CACHE 64
#define DT_CACHE_BYTES ((size_t)32 << 20)
static struct { char path[1200]; long long size, mtime; char *text; size_t n; char err[120]; unsigned long use; } g_dt_cache[DT_CACHE];
static unsigned long g_dt_use;
#ifndef _WIN32
static pthread_mutex_t g_dt_mu = PTHREAD_MUTEX_INITIALIZER;
#define DT_LOCK() pthread_mutex_lock(&g_dt_mu)
#define DT_UNLOCK() pthread_mutex_unlock(&g_dt_mu)
#else
#define DT_LOCK() ((void)0)
#define DT_UNLOCK() ((void)0)
#endif
static long long dt_mtime(const struct stat *st) {
#ifdef _WIN32
    return (long long)st->st_mtime * 1000000000ll;
#else
    return (long long)st->st_mtim.tv_sec * 1000000000ll + st->st_mtim.tv_nsec;
#endif
}
/* o texto do documento em `full`: uma copia (o chamador libera) ou NULL com a mensagem. cached_only: nao extrai, so devolve o que ja esta
   no cache (err vazio se nao esta) */
static char *dt_load(const char *full, size_t *outn, char *err, size_t cap, int cached_only) {
    if (err && cap) err[0] = 0;
    *outn = 0;
    struct stat st; const int kind = dt_kind(full);
    if (!kind || stat(full, &st) != 0 || !S_ISREG(st.st_mode)) { if (err && cap) snprintf(err, cap, "cannot open the file"); return NULL; }
    if (st.st_size > DT_MAXFILE) { if (err && cap) snprintf(err, cap, "the file is larger than %d MB", DT_MAXFILE >> 20); return NULL; }
    const long long mt = dt_mtime(&st);
    DT_LOCK();
    for (int i = 0; i < DT_CACHE; i++) if (g_dt_cache[i].size == (long long)st.st_size && g_dt_cache[i].mtime == mt && !strcmp(g_dt_cache[i].path, full)) {
        g_dt_cache[i].use = ++g_dt_use;
        char *c = NULL;
        if (g_dt_cache[i].text && (c = (char *)malloc(g_dt_cache[i].n + 1))) { memcpy(c, g_dt_cache[i].text, g_dt_cache[i].n + 1); *outn = g_dt_cache[i].n; }
        else if (err && cap) snprintf(err, cap, "%s", g_dt_cache[i].err);
        DT_UNLOCK(); return c;
    }
    DT_UNLOCK();
    if (cached_only) return NULL;
    FILE *f = fopen(full, "rb"); if (!f) { if (err && cap) snprintf(err, cap, "cannot open the file"); return NULL; }
    uint8_t *raw = (uint8_t *)malloc((size_t)st.st_size + 1);
    const size_t got = raw ? fread(raw, 1, (size_t)st.st_size, f) : 0; fclose(f);
    if (!raw) return NULL;
    raw[got] = 0;
    char why[120] = ""; size_t n = 0; char *text = dt_extract(raw, got, kind, &n, why, sizeof why);
    free(raw);
    if (strlen(full) < sizeof g_dt_cache[0].path) {
        DT_LOCK();
        int at = 0; size_t total = n;
        for (int i = 0; i < DT_CACHE; i++) { total += g_dt_cache[i].n; if (g_dt_cache[i].use < g_dt_cache[at].use) at = i; }
        while (total > DT_CACHE_BYTES) {      /* solta os textos usados ha mais tempo */
            int old = -1; for (int i = 0; i < DT_CACHE; i++) if (g_dt_cache[i].text && (old < 0 || g_dt_cache[i].use < g_dt_cache[old].use)) old = i;
            if (old < 0) break;
            total -= g_dt_cache[old].n; free(g_dt_cache[old].text); memset(&g_dt_cache[old], 0, sizeof g_dt_cache[0]); at = old;
        }
        free(g_dt_cache[at].text); memset(&g_dt_cache[at], 0, sizeof g_dt_cache[0]);
        snprintf(g_dt_cache[at].path, sizeof g_dt_cache[at].path, "%s", full);
        g_dt_cache[at].size = (long long)st.st_size; g_dt_cache[at].mtime = mt; g_dt_cache[at].use = ++g_dt_use;
        snprintf(g_dt_cache[at].err, sizeof g_dt_cache[at].err, "%s", why);
        if (text && (g_dt_cache[at].text = (char *)malloc(n + 1))) { memcpy(g_dt_cache[at].text, text, n + 1); g_dt_cache[at].n = n; }
        else if (text) g_dt_cache[at].path[0] = 0;
        DT_UNLOCK();
    }
    if (!text && err && cap) snprintf(err, cap, "%s", why);
    *outn = n; return text;
}
