/* ---------- forensic/lang.c: linguagem de descricao de estruturas, para formatos que o katana nao conhece ----------
 * O texto da descricao vira uma lista de simbolos e e interpretado direto sobre o arquivo. Gramatica e exemplos em docs/forensic.md.
 * Limites: profundidade de estruturas e de expressoes, total de campos lidos, tempo e memoria do pedido. Nao ha escrita nem chamada externa. */
typedef struct { char t; int line; const char *s; int n; int64_t v; } BxTk;      /* t: 'i' nome, 'n' numero, 's' texto, outro: o proprio simbolo (dois caracteres viram L G E N A O < >) */
typedef struct { const char *s; int n, at; } BxDef;                          /* definicao: nome e o simbolo logo depois de { */
struct BxFr;
typedef struct { const char *s; int n; int64_t v; uint64_t off, cnt; int w, sg, be; struct BxFr *sub; } BxVar;
typedef struct BxFr { struct BxFr *up; BxVar *var; int nv, cv; uint64_t base; } BxFr;
static struct { BxTk *tk; int nt, p; BxDef st[64], en[64], fl[64]; int ns, ne, nf, be; BxV v; uint64_t pos; long fields; int depth, ed; } g_bl;
#define BL_MAXF 2000000

static void bl_err(const char *m) { const BxTk *t = &g_bl.tk[g_bl.p < g_bl.nt ? g_bl.p : g_bl.nt - 1]; bx_fail("struct description, line %d near \"%.*s\": %s", t->line, t->n > 30 ? 30 : t->n, t->s, m); }
static void bl_lex(const char *s) {
    size_t n = strlen(s); if (n > 65536) bx_fail("the struct description is longer than 64 KB"); g_bl.tk = (BxTk *)bx_alloc((n + 2) * sizeof(BxTk)); int line = 1; const char *p = s;
    while (*p) {
        if (*p == '\n') { line++; p++; continue; } if (isspace((unsigned char)*p) || *p == ';' || *p == ',') { p++; continue; } if (*p == '#' || (p[0] == '/' && p[1] == '/')) { while (*p && *p != '\n') p++; continue; }
        BxTk *t = &g_bl.tk[g_bl.nt++]; t->line = line; t->s = p;
        if (isdigit((unsigned char)*p)) { char *e; t->t = 'n'; if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) t->v = (int64_t)strtoull(p + 2, &e, 2); else t->v = (int64_t)strtoull(p, &e, p[0] == '0' && (p[1] | 32) == 'x' ? 16 : 10); p = e; }
        else if (isalpha((unsigned char)*p) || *p == '_' || *p == '$') { t->t = 'i'; p++; while (isalnum((unsigned char)*p) || *p == '_') p++; }
        else if (*p == '"' || *p == '\'') { const char q = *p++; t->t = 's'; t->s = p; while (*p && *p != q && *p != '\n') p += *p == '\\' && p[1] ? 2 : 1; t->n = (int)(p - t->s); if (*p != q) { g_bl.p = g_bl.nt - 1; bl_err("unterminated text"); } p++; continue; }
        else { static const char *const two[] = {"<=L", ">=G", "==E", "!=N", "&&A", "||O", "<<l", ">>r", "..D"}; t->t = *p; for (int i = 0; i < 9; i++) if (p[0] == two[i][0] && p[1] == two[i][1]) { t->t = two[i][2]; p++; break; } p++; }
        t->n = (int)(p - t->s);
    }
    BxTk *t = &g_bl.tk[g_bl.nt++]; t->t = 0; t->line = line; t->s = "end"; t->n = 3;
}
static BxTk *bl_pk(void) { return &g_bl.tk[g_bl.p]; }
static int bl_is(char c) { return bl_pk()->t == c; }
static int bl_eat(char c) { if (!bl_is(c)) return 0; g_bl.p++; return 1; }
static void bl_need(char c) { if (!bl_eat(c)) { char m[32]; snprintf(m, sizeof m, "expected %c", c); bl_err(m); } }
static int bl_w(const BxTk *t, const char *w) { return t->t == 'i' && (int)strlen(w) == t->n && !memcmp(t->s, w, (size_t)t->n); }
static int bl_eatw(const char *w) { if (!bl_w(bl_pk(), w)) return 0; g_bl.p++; return 1; }
static BxTk *bl_name(void) { BxTk *t = bl_pk(); if (t->t != 'i') bl_err("expected a name"); g_bl.p++; return t; }
static void bl_skip(void) {      /* de { ate a } que fecha */
    bl_need('{'); int d = 1; while (d) { const char c = bl_pk()->t; if (!c) bl_err("missing }"); d += c == '{' ? 1 : c == '}' ? -1 : 0; g_bl.p++; }
}
static BxVar *bl_var(BxFr *f, const char *s, int n, int up) { for (; f; f = up ? f->up : NULL) for (int i = f->nv - 1; i >= 0; i--) if (f->var[i].n == n && !memcmp(f->var[i].s, s, (size_t)n)) return &f->var[i]; return NULL; }
static BxVar *bl_set(BxFr *f, const char *s, int n) {
    BxVar *v = bl_var(f, s, n, 0); if (v) { memset(v, 0, sizeof *v); v->s = s; v->n = n; return v; }
    if (f->nv == f->cv) { const int c = f->cv ? f->cv * 2 : 8; BxVar *x = (BxVar *)bx_alloc((size_t)c * sizeof *x); if (f->nv) memcpy(x, f->var, (size_t)f->nv * sizeof *x); bx_free(f->var); f->var = x; f->cv = c; } v = &f->var[f->nv++]; memset(v, 0, sizeof *v); v->s = s; v->n = n; return v;
}
static int64_t bl_sx(uint64_t x, int w, int sg) { if (!sg || w >= 8) return (int64_t)x; const int s = 64 - 8 * w; return (int64_t)(x << s) >> s; }
/* expressao: run = 0 so anda pelos simbolos (o lado que nao vale de && || ?:) */
static int64_t bl_expr(BxFr *f, int lvl, int run);
static int64_t bl_atom(BxFr *f, int run) {
    BxTk *t = bl_pk(); if (++g_bl.ed > 600) bl_err("expression too deep"); int64_t r = 0;
    if (bl_eat('(')) { r = bl_expr(f, 0, run); bl_need(')'); } else if (bl_eat('-')) r = (int64_t)(0 - (uint64_t)bl_atom(f, run)); else if (bl_eat('!')) r = !bl_atom(f, run); else if (bl_eat('~')) r = ~bl_atom(f, run); else if (t->t == 'n') { g_bl.p++; r = t->v; }
    else if (t->t == 's') { g_bl.p++; for (int i = 0; i < t->n && i < 8; i++) r |= (int64_t)((uint64_t)(uint8_t)t->s[i] << (8 * i)); }      /* 'PK' vale o inteiro little-endian desses bytes */
    else if (t->t == 'i') { g_bl.p++;
        if (bl_w(t, "$")) r = (int64_t)g_bl.pos; else if (bl_w(t, "size") && !bl_var(f, "size", 4, 1)) r = (int64_t)g_bl.v.n; else if (bl_w(t, "base")) r = (int64_t)f->base;
        else if ((bl_w(t, "u8") || bl_w(t, "u16") || bl_w(t, "u32") || bl_w(t, "u64")) && bl_is('(')) { g_bl.p++; const uint64_t o = (uint64_t)bl_expr(f, 0, run); bl_need(')'); r = run ? (int64_t)bx_uw(g_bl.v, o, g_bl.be, atoi(t->s + 1) / 8) : 0; }      /* espiar um inteiro em qualquer lugar */
        else { BxFr *in = f; int first = 1; BxVar *v; for (;;) { v = run ? bl_var(in, t->s, t->n, first) : NULL; if (run && !v) { g_bl.p--; bl_err("unknown name (fields must be read before they are used)"); } if (bl_eat('[')) { const uint64_t i = (uint64_t)bl_expr(f, 0, run); bl_need(']'); if (run) { if (!v->w || i >= v->cnt) bl_err("index outside the array"); r = bl_sx(bx_uw(g_bl.v, v->off + i * (uint64_t)v->w, v->be, v->w), v->w, v->sg); } } else if (run) r = v->v; if (!bl_is('.')) break; g_bl.p++; t = bl_name(); if (run) { if (bl_w(t, "count") && !(v->sub && bl_var(v->sub, "count", 5, 0))) { r = (int64_t)v->cnt; break; } if (bl_w(t, "offset") && !(v->sub && bl_var(v->sub, "offset", 6, 0))) { r = (int64_t)v->off; break; } if (!v->sub) bl_err("this field has no parts"); in = v->sub; first = 0; } } }
    } else bl_err("expected a value"); g_bl.ed--; return r;
}
static int64_t bl_expr(BxFr *f, int lvl, int run) {
    static const char *const ops[] = {"O", "A", "|", "^", "&", "EN", "<>LG", "lr", "+-", "*/%"}; if (++g_bl.ed > 600) bl_err("expression too deep");
    if (lvl == 0) { const int64_t c = bl_expr(f, 1, run); int64_t r = c; if (bl_eat('?')) { const int64_t a = bl_expr(f, 0, run && c); bl_need(':'); const int64_t b = bl_expr(f, 0, run && !c); r = c ? a : b; } g_bl.ed--; return r; } if (lvl > 10) { g_bl.ed--; return bl_atom(f, run); }
    int64_t a = bl_expr(f, lvl + 1, run); while (bl_pk()->t && strchr(ops[lvl - 1], bl_pk()->t)) { const char o = bl_pk()->t; g_bl.p++; const int r2 = run && !(o == 'O' && a) && !(o == 'A' && !a); const int64_t b = bl_expr(f, lvl + 1, r2); if (!run) continue; const uint64_t x = (uint64_t)a, y = (uint64_t)b;
        switch (o) { case 'O': a = a || b; break; case 'A': a = a && b; break; case '|': a = a | b; break; case '^': a = a ^ b; break; case '&': a = a & b; break; case 'E': a = a == b; break; case 'N': a = a != b; break; case '<': a = a < b; break; case '>': a = a > b; break; case 'L': a = a <= b; break; case 'G': a = a >= b; break; case 'l': a = y > 63 ? 0 : (int64_t)(x << y); break; case 'r': a = y > 63 ? 0 : (int64_t)(x >> y); break; case '+': a = (int64_t)(x + y); break; case '-': a = (int64_t)(x - y); break; case '*': a = (int64_t)(x * y); break; default: if (!b) bl_err("division by zero"); a = b == -1 ? (o == '/' ? (int64_t)(0 - x) : 0) : o == '/' ? a / b : a % b; } }
    g_bl.ed--; return a;
}
static const BxDef *bl_def(const BxDef *d, int n, const BxTk *t) { for (int i = 0; i < n; i++) if (d[i].n == t->n && !memcmp(d[i].s, t->s, (size_t)t->n)) return &d[i]; return NULL; }
/* nome de um valor num enum { 1 = file  2 = dir } ou os bits num flags { 0 = read  4..6 = level } */
static const char *bl_label(const BxDef *d, uint64_t x, int fl) {
    char *o = bx_tmp(); size_t k = 0; const int sv = g_bl.p; g_bl.p = d->at; while (!bl_is('}') && bl_pk()->t) { const BxTk *a = bl_pk(); int neg = bl_eat('-'); a = bl_pk(); if (a->t != 'n' && a->t != 's') bl_err("expected a number"); uint64_t lo; if (a->t == 's') { lo = 0; for (int i = 0; i < a->n && i < 8; i++) lo |= (uint64_t)(uint8_t)a->s[i] << (8 * i); } else lo = (uint64_t)a->v; g_bl.p++; if (neg) lo = 0 - lo; uint64_t hi = lo; if (bl_eat('D')) { hi = (uint64_t)bl_pk()->v; bl_need('n'); } bl_need('='); const BxTk *n = bl_pk(); if (n->t != 'i' && n->t != 's') bl_err("expected a name"); g_bl.p++;
        if (!fl) { if (x >= lo && x <= hi) { snprintf(o, 420, "%.*s", n->n > 200 ? 200 : n->n, n->s); g_bl.p = sv; return o; } } else if (lo < 64 && hi < 64 && hi >= lo && k < 340) { const uint64_t w = hi - lo + 1, m = x >> lo & (w > 63 ? UINT64_MAX : (1ull << w) - 1); if (w == 1 ? m != 0 : 1) k += (size_t)snprintf(o + k, 420 - k, w == 1 ? "%s%.*s" : "%s%.*s=%llu", k ? " " : "", n->n > 60 ? 60 : n->n, n->s, (unsigned long long)m); } }
    g_bl.p = sv; if (!k) snprintf(o, 420, fl ? "none" : "not in the list"); return o;
}
static void bl_body(BxFr *f, const char *path, int run);
static BxFr *bl_struct(const BxDef *d, BxFr *up, const char *path) { if (++g_bl.depth > 40) bl_err("structures nested too deep"); BxFr *f = (BxFr *)bx_alloc(sizeof *f); f->up = up; f->base = g_bl.pos; const int sv = g_bl.p; g_bl.p = d->at; bl_body(f, path, 1); g_bl.p = sv; g_bl.depth--; return f; }
typedef struct { const char *n; int w, k; } BxTy;      /* k: 0 inteiro, 1 com sinal, 2 float, 3 bytes, 4 texto fixo, 5 texto ate o zero, 6 utf16, 7 guid, 8 unix 32/64, 9 filetime, 10 leb128 */
static const BxTy BL_TY[] = {{"u8",1,0},{"u16",2,0},{"u24",3,0},{"u32",4,0},{"u64",8,0},{"i8",1,1},{"i16",2,1},{"i24",3,1},{"i32",4,1},{"i64",8,1},{"f32",4,2},{"f64",8,2},{"bytes",1,3},{"str",1,4},{"cstr",0,5},{"utf16",2,6},{"guid",16,7},{"time32",4,8},{"time64",8,8},{"filetime",8,9},{"uleb",0,10},{"sleb",0,11},{NULL,0,0}};
static void bl_field(BxFr *f, const BxTk *nm, const char *path, int run) {
    const BxTk *ty = bl_name(); const BxTy *t = NULL; for (int i = 0; BL_TY[i].n; i++) if (bl_w(ty, BL_TY[i].n)) t = &BL_TY[i]; const BxDef *sd = t ? NULL : bl_def(g_bl.st, g_bl.ns, ty); if (!t && !sd) { g_bl.p--; bl_err("unknown type"); }
    int arr = 0, until = 0; int64_t cnt = 1; if (bl_eat('[')) { arr = 1; if (bl_eat(']')) cnt = -1; else if (bl_eatw("until")) { until = g_bl.p; cnt = -1; bl_expr(f, 0, 0); bl_need(']'); } else { cnt = bl_expr(f, 0, run); bl_need(']'); if (run && cnt < 0) bl_err("negative count"); } }
    int at = 0, be = g_bl.be; uint64_t pos = 0; const BxDef *en = NULL, *fl = NULL; int bits = 0, chk = 0; int64_t want = 0; const BxTk *ws = NULL;
    for (;;) { if (bl_eat('@')) { at = 1; pos = (uint64_t)bl_expr(f, 0, run); } else if (bl_eatw("as")) { const BxTk *e = bl_name(); if (!(en = bl_def(g_bl.en, g_bl.ne, e)) && !(fl = bl_def(g_bl.fl, g_bl.nf, e))) { g_bl.p--; bl_err("unknown enum or flags"); } } else if (bl_w(bl_pk(), "be") && g_bl.tk[g_bl.p + 1].t != ':') { g_bl.p++; be = 1; } else if (bl_w(bl_pk(), "le") && g_bl.tk[g_bl.p + 1].t != ':') { g_bl.p++; be = 0; } else if (bl_eat('=')) { chk = 1; if (bl_is('s') && t && t->k >= 3) { ws = bl_pk(); g_bl.p++; } else want = bl_expr(f, 0, run); } else if (bl_is('{') && t && t->k == 0 && !bits) { bits = g_bl.p; bl_skip(); } else break; }
    if (!run) return; const uint64_t back = g_bl.pos; if (at) g_bl.pos = pos; const BxV v = g_bl.v; char full[300]; snprintf(full, sizeof full, "%s%s%.*s", path, *path ? "." : "", nm->n > 60 ? 60 : nm->n, nm->s); if (g_bl.pos > v.n) bx_fail("%.120s starts at 0x%llx, past the end of the data (0x%llx)", full, (unsigned long long)g_bl.pos, (unsigned long long)v.n);
    BxVar var; memset(&var, 0, sizeof var); var.off = g_bl.pos; var.be = be; const int savebe = g_bl.be; g_bl.be = be;
    if (sd) { int64_t i = 0; for (; cnt < 0 ? g_bl.pos < v.n : i < cnt; i++) { if (++g_bl.fields > BL_MAXF) bx_fail("too many fields (limit %d)", BL_MAXF); const uint64_t s = g_bl.pos; char el[330]; if (arr) snprintf(el, sizeof el, "%.290s[%lld]", full, (long long)i); else snprintf(el, sizeof el, "%s", full); if (var.sub) { bx_free(var.sub->var); bx_free(var.sub); } var.sub = bl_struct(sd, f, el); if (until) { const int sv = g_bl.p; g_bl.p = until; const int64_t stop = bl_expr(var.sub, 0, 1); g_bl.p = sv; if (stop) { i++; break; } } if (g_bl.pos <= s && (cnt < 0 || cnt > 100000)) bx_fail("%.120s does not advance: the loop would never end", el); } var.cnt = (uint64_t)i; }
    else {
        const int k = t->k; uint64_t o = g_bl.pos, len; char x[700] = ""; int64_t val = 0; if (k == 3 || k == 4 || k == 6) { len = cnt < 0 ? v.n - o : (uint64_t)cnt; if (len > v.n) len = v.n + 1; len *= (uint64_t)t->w; var.w = 1; var.cnt = len; } else if (k == 5) { len = bx_slen(v, o, v.n - o) + 1; if (arr) bl_err("cstr takes no count; use a structure to repeat it"); }
        else if (k >= 10) { uint64_t q = o; if (arr) bl_err("uleb and sleb take no count; use a structure to repeat them"); uint64_t r = 0; int s = 0; unsigned c; do { c = bx_u8(v, q++); if (s < 64) r |= (uint64_t)(c & 127) << s; s += 7; } while ((c & 128) && s < 70); if (k == 11 && (c & 64) && s < 64) r |= ~0ull << s; val = (int64_t)r; len = q - o; } else { if (cnt < 0) cnt = (int64_t)((v.n - o) / (uint64_t)t->w); len = (uint64_t)cnt > v.n ? v.n + 1 : (uint64_t)cnt * (uint64_t)t->w; var.w = t->w <= 8 ? t->w : 0; var.sg = k == 1; var.cnt = (uint64_t)cnt; }
        if (!bx_in(v, o, len)) bx_fail("%.120s at 0x%llx needs %llu bytes and the data ends at 0x%llx", full, (unsigned long long)o, (unsigned long long)len, (unsigned long long)v.n);
        if (++g_bl.fields > BL_MAXF) bx_fail("too many fields (limit %d)", BL_MAXF); if (k == 3) snprintf(x, sizeof x, "%s", bx_hexs(v, o, len)); else if (k == 4) snprintf(x, sizeof x, "\"%s\"", bx_sn(v, o, len, 0)); else if (k == 5) snprintf(x, sizeof x, "\"%s\"", bx_sz(v, o)); else if (k == 6) snprintf(x, sizeof x, "\"%s\"", bx_s16(v, o, len, be)); else if (k >= 10) snprintf(x, sizeof x, "%lld", (long long)val);
        else { size_t z = 0; for (int64_t i = 0; i < cnt && i < 16; i++) { const uint64_t e = o + (uint64_t)i * (uint64_t)t->w; const char *sp = i ? " " : ""; if (k == 7) z += (size_t)snprintf(x + z, sizeof x - z, "%s%s", sp, bx_guid(v, e, be)); else { const uint64_t r = bx_uw(v, e, be, t->w); const int64_t sv = bl_sx(r, t->w, k == 1 || (k == 8 && t->w == 4 ? 0 : k == 8)); if (!i) val = sv; if (k == 2) { double d; if (t->w == 4) { const uint32_t q = (uint32_t)r; float g; memcpy(&g, &q, 4); d = (double)g; } else memcpy(&d, &r, 8); z += (size_t)snprintf(x + z, sizeof x - z, "%s%.9g", sp, d); } else if (k == 8) z += (size_t)snprintf(x + z, sizeof x - z, "%s%s", sp, bx_date(sv)); else if (k == 9) z += (size_t)snprintf(x + z, sizeof x - z, "%s%s", sp, bx_filetime(r)); else if (k == 1) z += (size_t)snprintf(x + z, sizeof x - z, "%s%lld", sp, (long long)sv); else if (arr) z += (size_t)snprintf(x + z, sizeof x - z, "%s%llu", sp, (unsigned long long)r); else z += (size_t)snprintf(x + z, sizeof x - z, "%llu (0x%llx)", (unsigned long long)r, (unsigned long long)r); if (en) z += (size_t)snprintf(x + z, sizeof x - z, " %.200s", bl_label(en, k == 1 ? (uint64_t)sv : r, 0)); if (fl) z += (size_t)snprintf(x + z, sizeof x - z, " {%.300s}", bl_label(fl, r, 1)); } if (z > 420) break; } if (cnt > 16) snprintf(x + (z > 600 ? 600 : z), 20, " ..."); }
        const char *ck = ""; if (chk) { int ok; if (ws) { uint8_t w[64]; size_t m = 0; for (int i = 0; i < ws->n && m < sizeof w; i++) { char c = ws->s[i]; if (c == '\\' && i + 1 < ws->n) { c = ws->s[++i]; if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t'; else if (c == '0') c = 0; else if (c == 'x' && i + 2 < ws->n) { char h[3] = { ws->s[i + 1], ws->s[i + 2], 0 }; c = (char)strtoul(h, NULL, 16); i += 2; } } w[m++] = (uint8_t)c; } ok = len >= m && bx_is(v, o, w, m); } else ok = val == want; ck = ok ? "  (ok)" : "  (MISMATCH: not the value the description expects)"; }
        bx_f(v, o, len, full, "%s%s", x, ck); var.v = val; if (bits) { const int sv = g_bl.p; g_bl.p = bits + 1; int sh = 0; while (!bl_eat('}')) { const BxTk *b = bl_name(); bl_need(':'); const int w = (int)bl_pk()->v; bl_need('n'); if (w < 1 || sh + w > t->w * 8) bl_err("bit widths go past the integer"); const uint64_t m = (uint64_t)val >> sh & (w > 63 ? UINT64_MAX : (1ull << w) - 1); char bn[360]; snprintf(bn, sizeof bn, "%s.%.*s", full, b->n > 40 ? 40 : b->n, b->s); const BxDef *be2 = NULL; if (bl_eatw("as")) be2 = bl_def(g_bl.en, g_bl.ne, bl_name()); if (!bl_w(b, "_")) { if (g_bx.mode == BXM_PRINT) bx_f(v, o, len, bn, "%llu%s%s  (bits %d..%d)", (unsigned long long)m, be2 ? " " : "", be2 ? bl_label(be2, m, 0) : "", sh, sh + w - 1); if (!var.sub) var.sub = (BxFr *)bx_alloc(sizeof(BxFr)); bl_set(var.sub, b->s, b->n)->v = (int64_t)m; } sh += w; } g_bl.p = sv; }
        g_bl.pos = o + len;
    }
    g_bl.be = savebe; BxVar *d = bl_set(f, nm->s, nm->n); const char *ds = d->s; const int dn = d->n; *d = var; d->s = ds; d->n = dn; if (at) g_bl.pos = back;
}
static void bl_block(BxFr *f, const char *path, int run) { bl_need('{'); if (run) bl_body(f, path, 1); else { g_bl.p--; bl_skip(); } }
static void bl_body(BxFr *f, const char *path, int run) {      /* ate a } do bloco, que e consumida */
    while (!bl_eat('}')) {
        bx_tick(); if (!bl_pk()->t) bl_err("missing }"); const BxTk *t = bl_name();
        if (bl_is(':')) { g_bl.p++; bl_field(f, t, path, run); continue; }
        if (bl_w(t, "let")) { const BxTk *n = bl_name(); bl_need('='); const int64_t x = bl_expr(f, 0, 1); bl_set(f, n->s, n->n)->v = x; }
        else if (bl_w(t, "if")) { int done = 0; for (;;) { const int c = bl_expr(f, 0, !done) != 0 && !done; bl_block(f, path, c); done |= c; if (!bl_eatw("else")) break; if (bl_eatw("if")) continue; bl_block(f, path, !done); break; } }
        else if (bl_w(t, "while")) { const int c = g_bl.p; long k = 0; for (;;) { g_bl.p = c; const int go = bl_expr(f, 0, 1) != 0; const uint64_t s = g_bl.pos; char pp[330]; snprintf(pp, sizeof pp, "%.290s#%ld", path, k); bl_block(f, pp, go); if (!go) break; if (++k > 100000 && g_bl.pos == s) bx_fail("a while loop is not advancing"); if (++g_bl.fields > BL_MAXF) bx_fail("too many fields"); } }
        else if (bl_w(t, "seek")) g_bl.pos = (uint64_t)bl_expr(f, 0, 1); else if (bl_w(t, "skip")) g_bl.pos += (uint64_t)bl_expr(f, 0, 1); else if (bl_w(t, "align")) { const uint64_t a = (uint64_t)bl_expr(f, 0, 1); if (!a) bl_err("align 0"); if (g_bl.pos % a) g_bl.pos += a - g_bl.pos % a; }
        else if (bl_w(t, "endian")) { if (bl_eatw("be")) g_bl.be = 1; else if (bl_eatw("le")) g_bl.be = 0; else g_bl.be = bl_expr(f, 0, 1) != 0; } else if (bl_w(t, "assert")) { const int l = t->line; if (!bl_expr(f, 0, 1)) bx_warn("assert at line %d of the description is false", l); if (bl_is('s')) g_bl.p++; }
        else { g_bl.p--; bl_err("expected name: type, or let, if, while, seek, skip, align, endian, assert"); }
    }
}
/* aplica a descricao a vista */
static void bx_struct(BxV v, const char *spec) {
    memset(&g_bl, 0, sizeof g_bl); g_bl.v = v; bl_lex(spec); int start = 0; const BxTk *mt = NULL;
    while (bl_pk()->t) { if (bl_eatw("endian")) { if (bl_eatw("be")) g_bl.be = 1; else if (!bl_eatw("le")) bl_err("endian is le or be"); continue; } if (bl_eatw("main")) { mt = bl_name(); if (bl_eat('@')) { start = g_bl.p; bl_expr(&(BxFr){0}, 0, 0); } continue; }
        const int k = bl_eatw("struct") ? 0 : bl_eatw("enum") ? 1 : bl_eatw("flags") ? 2 : -1; if (k < 0) bl_err("expected struct, enum, flags, endian or main"); const BxTk *n = bl_name(); BxDef *d = k == 0 ? g_bl.st : k == 1 ? g_bl.en : g_bl.fl; int *c = k == 0 ? &g_bl.ns : k == 1 ? &g_bl.ne : &g_bl.nf; if (*c >= 64) bl_err("too many definitions"); d[*c].s = n->s; d[*c].n = n->n; d[(*c)++].at = g_bl.p + 1; bl_skip(); }
    if (!g_bl.ns) bx_fail("the description has no struct"); const BxDef *m = &g_bl.st[0]; for (int i = 0; i < g_bl.ns; i++) if (g_bl.st[i].n == 4 && !memcmp(g_bl.st[i].s, "main", 4)) m = &g_bl.st[i]; if (mt && !(m = bl_def(g_bl.st, g_bl.ns, mt))) bx_fail("main names a struct that does not exist"); BxFr top; memset(&top, 0, sizeof top); if (start) { g_bl.p = start; g_bl.pos = (uint64_t)bl_expr(&top, 0, 1); }
    char nm[64]; snprintf(nm, sizeof nm, "%.*s", m->n > 60 ? 60 : m->n, m->s); if (!g_bx.part || !*g_bx.part) g_bx.part = "all"; bx_g(nm, 0, "%s", ""); bl_struct(m, NULL, ""); bx_gend(); bx_l("  ended at 0x%llx of 0x%llx, %ld fields", (unsigned long long)(v.base + g_bl.pos), (unsigned long long)(v.base + v.n), g_bl.fields);
}
