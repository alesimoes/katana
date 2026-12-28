/* ---------- forensic/ops.c: entropia, textos, hexadecimal, busca, comparacao, garimpo de formatos embutidos ---------- */
/* secao de um ELF ou PE em que um deslocamento cai (vazio se nenhuma) */
typedef struct { int k; BxElf e; BxPe p; } BxWhere;
static void bx_where_init(BxWhere *w, BxV v) { char er[100]; memset(w, 0, sizeof *w); if (bx_elf_read(v, &w->e, er, sizeof er)) w->k = 1; else if (bx_pe_read(v, &w->p, er, sizeof er)) w->k = 2; }
static const char *bx_where(const BxWhere *w, uint64_t o) {
    if (w->k == 1) { for (int i = 0; i < w->e.shnum; i++) { const BxSec *s = &w->e.sec[i]; if (s->type != 8 && s->type && o >= s->off && o - s->off < s->size) return s->name; } return o < 64 ? "ELF header" : ""; }
    if (w->k == 2) { for (int i = 0; i < w->p.nsec; i++) { const BxPeSec *s = &w->p.sec[i]; if (o >= s->off && o - s->off < s->size) return s->name; } return o < w->p.sizehdr ? "headers" : "overlay"; }
    return "";
}
static const char *bx_eclass(double e, int distinct, uint64_t n) { return distinct == 1 ? "constant" : n < 256 ? "small" : e > 7.9 ? "compressed or encrypted" : e > 7.2 ? "dense (packed data, media)" : e > 5.5 ? "code or mixed data" : e > 3.5 ? "text or tables" : "sparse"; }
static void bx_op_entropy(BxV v, long blocks) {
    uint64_t h[256]; const int d = bx_hist(v, 0, v.n, h); const double e = bx_hent(h); if (!v.n) { bx_l("empty"); return; }
    double chi = 0, ex = (double)v.n / 256, mean = 0; int top[5]; uint64_t hh[256]; memcpy(hh, h, sizeof h); for (int i = 0; i < 256; i++) { chi += ((double)h[i] - ex) * ((double)h[i] - ex) / ex; mean += (double)i * (double)h[i]; } for (int k = 0; k < 5; k++) { int b = 0; for (int i = 1; i < 256; i++) if (hh[i] > hh[b]) b = i; top[k] = b; hh[b] = 0; }
    bx_l("entropy %.4f bits per byte over %s: %s", e, bx_size(v.n), bx_eclass(e, d, v.n)); bx_l("%d distinct values, mean %.1f, chi-square %.0f (random data: 200 to 310%s)", d, mean / (double)v.n, chi, v.n < 4096 ? "; too few bytes to tell" : chi > 200 && chi < 310 ? ", as here: looks encrypted or well compressed" : "");
    char t[200] = ""; for (int k = 0; k < 5 && h[top[k]]; k++) { const size_t n = strlen(t); snprintf(t + n, sizeof t - n, " %02x %.1f%%", top[k], 100.0 * (double)h[top[k]] / (double)v.n); } bx_l("most common:%s", t);
    if (v.n < 1024) return; if (blocks <= 0) blocks = 32; if (blocks > 4096) blocks = 4096; uint64_t bs = (v.n + (uint64_t)blocks - 1) / (uint64_t)blocks; bs = (bs + 255) & ~255ull; BxWhere w; bx_where_init(&w, v); bx_l("blocks of %llu bytes (one line per run of similar blocks):", (unsigned long long)bs);
    uint64_t s = 0; double lo = 9, hi = 0, sum = 0; int n = 0; const char *cl = NULL; for (uint64_t o = 0;; o += bs) { double be = 0; const char *c = NULL; if (o < v.n) { uint64_t g[256]; const uint64_t k = v.n - o < bs ? v.n - o : bs; const int q = bx_hist(v, o, k, g); be = bx_hent(g); c = bx_eclass(be, q, k); } if (cl && c != cl) { char bar[34]; const int f = (int)(sum / n * 4 + 0.5); for (int i = 0; i < 32; i++) bar[i] = i < f ? '#' : '.'; bar[32] = 0; const uint64_t end = o < v.n ? o : v.n; bx_l("  %08llx-%08llx %.2f %s %s%s%s", (unsigned long long)(v.base + s), (unsigned long long)(v.base + end), sum / n, bar, cl, w.k ? "  " : "", bx_where(&w, s)); n = 0; sum = 0; lo = 9; hi = 0; s = o; } if (!c) break; cl = c; n++; sum += be; if (be < lo) lo = be; if (be > hi) hi = be; } (void)lo; (void)hi;
}
/* textos: ASCII ou UTF-8 valido, e UTF-16LE de letras ASCII */
static void bx_op_strings(BxV v, long min, const char *pat) {
    if (min < 3) min = min <= 0 ? 6 : 3; if (min > 256) min = 256; BxWhere w; bx_where_init(&w, v); bx_l("offset, encoding, text (at least %ld characters)", min); uint8_t *b = (uint8_t *)bx_alloc(BX_BLK + 16); if (!b) return; long hits = 0;
    char run[2][420]; size_t rn[2] = {0, 0}; uint64_t rs[2] = {0, 0}, rl[2] = {0, 0}; int cont = 0, cp = 0; (void)cp; int wz = 0; uint8_t wc = 0;
#define FLUSH(k) do { if (rl[k] >= (uint64_t)min) { run[k][rn[k]] = 0; if (!pat || !*pat || strcasestr(run[k], pat)) { hits++; const char *sec = bx_where(&w, rs[k]); bx_l("  %08llx %s %s%s%s%s%s", (unsigned long long)(v.base + rs[k]), k ? "utf16" : "ascii", run[k], rl[k] > rn[k] ? "..." : "", *sec ? "   [" : "", sec, *sec ? "]" : ""); } } rl[k] = rn[k] = 0; } while (0)
    for (uint64_t o = 0; o <= v.n;) { size_t k = o < v.n ? bx_rd(v, o, b, BX_BLK) : 0; if (o + BX_BLK > v.n && o < v.n && !k) k = 0; for (size_t i = 0; i < k; i++) { const uint8_t c = b[i]; bx_tick();
                /* faixa simples: bytes imprimiveis; sequencia UTF-8 continua a corrida */
                const int pr = (c >= 32 && c < 127) || c == '\t'; int ok = pr; if (cont) { if ((c & 0xC0) == 0x80) { cont--; ok = 1; } else { cont = 0; if (!pr) ok = 0; } } else if (c >= 0xC3 && c < 0xF5 && rl[0]) { cont = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3; ok = 1; }
                if (ok) { if (!rl[0]) rs[0] = o + i; if ((c & 0xC0) != 0x80) rl[0]++; if (rn[0] < 400) run[0][rn[0]++] = (char)(c == '\t' ? ' ' : c); } else { if (rn[0] && rl[0] >= (uint64_t)min) { char e[420]; bx_esc(e, sizeof e, (uint8_t *)run[0], rn[0]); memcpy(run[0], e, sizeof e); rn[0] = strlen(e); if (rl[0] < 400) rl[0] = rn[0]; } FLUSH(0); }
                if (!wz) { wc = c; wz = 1; } else { if (c == 0 && wc >= 32 && wc < 127) { if (!rl[1]) rs[1] = o + i - 1; rl[1]++; if (rn[1] < 400) run[1][rn[1]++] = (char)wc; wz = 0; } else { FLUSH(1); wc = c; wz = 1; } } }
        if (!k) break; o += k; }
    if (rn[0]) { char e[420]; bx_esc(e, sizeof e, (uint8_t *)run[0], rn[0]); memcpy(run[0], e, sizeof e); if (rl[0] >= (uint64_t)min && rl[0] < 400) rl[0] = rn[0] = strlen(e); else if (rn[0] > strlen(e)) rn[0] = strlen(e); } FLUSH(0); FLUSH(1);
#undef FLUSH
    bx_l("%ld strings", hits); bx_free(b);
}
static void bx_op_hex(BxV v) {
    for (uint64_t o = 0; o < v.n; o += 16) {
        uint8_t b[16]; const size_t k = bx_rd(v, o, b, 16); if (!k) break;
        if (g_bx.line < g_bx.from) { g_bx.line++; bx_tick(); continue; }
        char h[60], a[20]; size_t z = 0;
        for (size_t i = 0; i < 16; i++) {
            if (i < k) z += (size_t)snprintf(h + z, sizeof h - z, "%02x", b[i]); else z += (size_t)snprintf(h + z, sizeof h - z, "  ");
            z += (size_t)snprintf(h + z, sizeof h - z, i == 7 ? "  " : " ");
        }
        for (size_t i = 0; i < k; i++) a[i] = b[i] >= 32 && b[i] < 127 ? (char)b[i] : '.';
        a[k] = 0; bx_l("%08llx  %s |%s|", (unsigned long long)(v.base + o), h, a);
    }
}
/* o mesmo lugar lido de todas as formas: bits, inteiros, float, datas */
static void bx_inspect(BxV v, uint64_t o) {
    uint8_t b[8]; const size_t k = bx_rd(v, o, b, 8); if (!k) return; char bits[100] = ""; for (size_t i = 0; i < k && i < 4; i++) { char t[12]; for (int j = 0; j < 8; j++) t[j] = b[i] >> (7 - j) & 1 ? '1' : '0'; t[8] = 0; const size_t n = strlen(bits); snprintf(bits + n, sizeof bits - n, "%s%s", i ? " " : "", t); }
    bx_l("bytes %s | bits (7..0 of each byte) %s", bx_hexs(v, o, k), bits); bx_l("u8 %u  i8 %d  char %s", b[0], (int)(int8_t)b[0], bx_sn(v, o, 1, 0)); bx_l("little-endian: u16 %u  u32 %u  i32 %d  u64 %llu", bx_u16(v, o, 0), bx_u32(v, o, 0), (int)bx_u32(v, o, 0), (unsigned long long)bx_u64(v, o, 0)); bx_l("big-endian:    u16 %u  u32 %u  i32 %d  u64 %llu", bx_u16(v, o, 1), bx_u32(v, o, 1), (int)bx_u32(v, o, 1), (unsigned long long)bx_u64(v, o, 1));
    const uint32_t r = bx_u32(v, o, 0); const uint64_t q = bx_u64(v, o, 0); float f; double d; memcpy(&f, &r, 4); memcpy(&d, &q, 8); bx_l("f32 %.6g  f64 %.6g  unix time %s", (double)f, d, bx_date(r)); if (q > 116444736000000000ull && q < 150000000000000000ull) bx_l("filetime %s", bx_filetime(q));
}
/* busca: "4d 5a ?? 00" (bytes em hexadecimal, ?? vale qualquer um) ou texto; text:... forca texto */
static void bx_op_find(BxV v, const char *pat) {
    uint8_t p[256], m[256]; size_t n = 0; int hex = strncmp(pat, "text:", 5) != 0; const char *q = pat; if (hex) { while (*q && hex) { while (*q == ' ') q++; if (!*q) break; if (n >= 256) { bx_fail("pattern longer than 256 bytes"); return; } if (q[0] == '?' && q[1] == '?') { p[n] = 0; m[n++] = 0; q += 2; } else if (isxdigit((unsigned char)q[0]) && isxdigit((unsigned char)q[1])) { char t[3] = { q[0], q[1], 0 }; p[n] = (uint8_t)strtoul(t, NULL, 16); m[n++] = 255; q += 2; } else hex = 0; } if (hex && n < 2) hex = 0; } if (!hex) { q = strncmp(pat, "text:", 5) ? pat : pat + 5; n = strlen(q); if (n > 256) { bx_fail("pattern longer than 256 bytes"); return; } memcpy(p, q, n); memset(m, 255, n); } if (!n) bx_fail("empty pattern"); size_t a = 0; while (a < n && !m[a]) a++; if (a == n) bx_fail("the pattern has no fixed byte");
    BxWhere w; bx_where_init(&w, v); uint8_t *b = (uint8_t *)bx_alloc(BX_BLK + 256); if (!b) return; long hits = 0; bx_l("%s pattern of %zu bytes", hex ? "hexadecimal" : "text", n);
    for (uint64_t o = 0; o + n <= v.n;) { const size_t k = bx_rd(v, o, b, BX_BLK + n - 1); if (k < n) break; const size_t lim = k - n + 1; for (size_t i = 0; i < lim; i++) { const uint8_t *z = (const uint8_t *)memchr(b + i + a, p[a], lim - i); if (!z) break; i = (size_t)(z - b) - a; size_t j = 0; while (j < n && !((b[i + j] ^ p[j]) & m[j])) j++; if (j == n) { hits++; const char *s = bx_where(&w, o + i); bx_l("  %08llx  %s%s%s", (unsigned long long)(v.base + o + i), bx_sn(v, o + i, 48, 0), *s ? "   " : "", s); } } o += lim; g_bx.tick |= 960; bx_tick(); }
    bx_l("%ld matches", hits); bx_free(b);
}
/* formatos embutidos: cada assinatura forte em qualquer posicao, conferida pela identificacao completa a partir dali */
static void bx_op_carve(BxV v) {
    uint8_t first[256] = {0}; for (int i = 0; i < BX_NSIG; i++) if (bx_sig_scan(&BX_SIG[i])) first[(uint8_t)BX_SIG[i].m[0]] = 1; first[0x1F] = first[0xFF] = first['M'] = 1; uint8_t *b = (uint8_t *)bx_alloc(BX_BLK + 64); if (!b) return; long hits = 0; uint64_t zip = 0; bx_l("signatures at any offset, checked against the structure that follows");
    for (uint64_t o = 0; o < v.n;) { const size_t k = bx_rd(v, o, b, BX_BLK + 32); if (!k) break; const size_t lim = k > BX_BLK ? BX_BLK : k; for (size_t i = 0; i < lim; i++) { if (!first[b[i]]) continue; bx_tick(); const size_t r = k - i; int hit = 0; for (int s = 0; s < BX_NSIG && !hit; s++) { const BxSig *g = &BX_SIG[s]; if (bx_sig_scan(g) && r >= g->n && !memcmp(b + i, g->m, g->n)) hit = 1; }
                if (!hit && r >= 10 && b[i] == 0x1F && b[i + 1] == 0x8B && b[i + 2] == 8 && !(b[i + 3] & 0xE0) && (b[i + 8] == 0 || b[i + 8] == 2 || b[i + 8] == 4) && (b[i + 9] < 14 || b[i + 9] == 255)) hit = 1; if (!hit && r >= 4 && b[i] == 0xFF && b[i + 1] == 0xD8 && b[i + 2] == 0xFF && (b[i + 3] == 0xE0 || b[i + 3] == 0xE1 || b[i + 3] == 0xDB || b[i + 3] == 0xEE)) hit = 1; if (!hit && b[i] == 'M' && r >= 2 && b[i + 1] == 'Z') { const uint64_t at = o + i, pe = bx_u32(v, at + 60, 0); hit = pe < 4096 && bx_is(v, at + pe, "PE\0\0", 4); }
                if (!hit) continue; const uint64_t at = o + i; const BxV s = bx_sub(v, at, v.n); if (bx_is(s, 0, "PK\3\4", 4)) { if (at < zip) continue; const uint64_t e = bx_zip_eocd(s); zip = e == BX_NONE ? v.n : at + e + 22; } BxId d; bx_ident(s, &d); if (d.sure < 2 || !d.id[0] || !strcmp(d.id, "text")) continue; hits++; bx_l("  %08llx  %s%s", (unsigned long long)(v.base + at), d.name, at ? "" : "  (the file itself)"); } o += lim; }
    bx_l("%ld found. Read one with action=dissect and its offset", hits); bx_free(b);
}
/* comparacao: trechos iguais, trocados, inseridos e retirados. Resincroniza por um indice de blocos de A, entao uma insercao nao estraga o resto */
#define BX_DIFFMAX ((size_t)96 << 20)
static uint32_t bx_h16(const uint8_t *p) { uint64_t a, b; memcpy(&a, p, 8); memcpy(&b, p + 8, 8); a = (a ^ (b * 0x9E3779B97F4A7C15ull)) * 0xD6E8FEB86659FD93ull; return (uint32_t)(a >> 32); }
static void bx_op_diff(BxV va, BxV vb) {
    size_t na, nb; if (va.n > BX_DIFFMAX || vb.n > BX_DIFFMAX) bx_fail("files over 96 MB: compare a part with offset and size"); uint8_t *a = bx_dup(va, 0, va.n, BX_DIFFMAX, &na), *b = bx_dup(vb, 0, vb.n, BX_DIFFMAX, &nb); if (!a || !b) return; BxWhere w; bx_where_init(&w, va);
    int bits = 4; while (((size_t)1 << bits) < na / 8 + 16) bits++; const size_t nh = (size_t)1 << bits, nblk = na / 16; uint32_t *hd = (uint32_t *)bx_alloc(nh * 4), *nx = (uint32_t *)bx_alloc((nblk + 1) * 4); if (!hd || !nx) return; for (size_t i = nblk; i-- > 0;) { const uint32_t h = bx_h16(a + 16 * i) >> (32 - (bits > 31 ? 31 : bits)); nx[i] = hd[h]; hd[h] = (uint32_t)i + 1; if (!(i & 1023)) { g_bx.tick |= 1023; bx_tick(); } }
    bx_l("A %s (%zu bytes), B (%zu bytes)", w.k == 1 ? "ELF" : w.k == 2 ? "PE" : "data", na, nb); size_t i = 0, j = 0, same = 0, chg = 0, ins = 0, del = 0; long hunks = 0;
    while (i < na || j < nb) {
        const size_t i0 = i, j0 = j; while (i < na && j < nb && a[i] == b[j]) { i++; j++; } same += i - i0; if (i >= na && j >= nb) break; (void)j0; g_bx.tick |= 960; bx_tick(); size_t ea = na, eb = nb; int found = 0;
        for (size_t k = 1; k <= 256 && i + k + 8 <= na && j + k + 8 <= nb; k++) if (!memcmp(a + i + k, b + j + k, 8)) { ea = i + k; eb = j + k; found = 1; break; }
        for (size_t q = j; !found && q + 16 <= nb; q++) { if (!(q & 4095)) { g_bx.tick |= 1023; bx_tick(); } int tr = 0; for (uint32_t c = hd[bx_h16(b + q) >> (32 - (bits > 31 ? 31 : bits))]; c && tr < 64; c = nx[c - 1], tr++) { size_t p = 16 * (size_t)(c - 1); if (p < i || memcmp(a + p, b + q, 16)) continue; size_t qq = q; while (p > i && qq > j && a[p - 1] == b[qq - 1]) { p--; qq--; } if (p + 32 <= na && qq + 32 <= nb && memcmp(a + p, b + qq, 32)) continue; ea = p; eb = qq; found = 1; break; } }
        const size_t la = ea - i, lb = eb - j; hunks++; const char *k = la == lb ? "changed" : !la ? "inserted" : !lb ? "removed" : "replaced"; if (la == lb) chg += la; else { ins += lb; del += la; } const char *sc = bx_where(&w, i); bx_l("  %-8s A %08llx +%zu  B %08llx +%zu  %s%s%s%s%s", k, (unsigned long long)(va.base + i), la, (unsigned long long)(vb.base + j), lb, la ? bx_hexs(va, i, la > 12 ? 12 : la) : "", la && lb ? " -> " : "", lb ? bx_hexs(vb, j, lb > 12 ? 12 : lb) : "", *sc ? "   " : "", sc); i = ea; j = eb;
    }
    if (!hunks) bx_l("identical"); else bx_l("%ld differences: %zu bytes equal (%.1f%% of A), %zu changed in place, %zu only in A, %zu only in B", hunks, same, na ? 100.0 * (double)same / (double)na : 0.0, chg, del, ins); bx_free(a); bx_free(b); bx_free(hd); bx_free(nx);
}
/* mapa: o que os leitores explicam do arquivo, em ordem, e o que ninguem explica */
static int bx_reg_cmp(const void *x, const void *y) { const BxReg *a = (const BxReg *)x, *b = (const BxReg *)y; return a->off != b->off ? (a->off < b->off ? -1 : 1) : a->claim != b->claim ? a->claim - b->claim : a->end != b->end ? (a->end > b->end ? -1 : 1) : 0; }
static void bx_op_map(BxV v) {
    g_bx.mode = BXM_PRINT; bx_gend(); g_bx.gon = 1; if (g_bx.nreg) qsort(g_bx.reg, (size_t)g_bx.nreg, sizeof *g_bx.reg, bx_reg_cmp); uint64_t at = v.base, know = 0, gaps = 0; const uint64_t end = v.base + v.n; bx_l("start-end, size, content (? = no reader explains these bytes)");
    for (long i = 0; i <= g_bx.nreg; i++) { const uint64_t o = i < g_bx.nreg ? g_bx.reg[i].off : end; if (i < g_bx.nreg && (o >= end || o < v.base)) continue; if (o > at) { uint64_t h[256]; const int d = bx_hist(v, at - v.base, o - at, h); int c = 0; while (c < 255 && !h[c]) c++; char x[80]; if (d == 1) snprintf(x, sizeof x, "filled with %02x", c); else snprintf(x, sizeof x, "entropy %.2f, starts %.32s", bx_hent(h), bx_hexs(v, at - v.base, 16)); if (d != 1 || o - at > 4096) gaps += o - at; if (d != 1 || o - at >= 16) bx_l("  %08llx-%08llx %10llu  ? %s", (unsigned long long)at, (unsigned long long)o, (unsigned long long)(o - at), x); at = o; } if (i == g_bx.nreg) break;
        BxReg r = g_bx.reg[i]; while (i + 1 < g_bx.nreg && !r.claim && g_bx.reg[i + 1].name == r.name && g_bx.reg[i + 1].off <= r.end + 3) { i++; if (g_bx.reg[i].end > r.end) r.end = g_bx.reg[i].end; } const uint64_t e = r.end > end ? end : r.end; const char *nm = g_bx.rname[r.name]; bx_l("  %08llx-%08llx %10llu  %s%s", (unsigned long long)r.off, (unsigned long long)e, (unsigned long long)(e - r.off), nm, r.off < at ? "  (inside or over the previous one)" : ""); if (e > at) { know += e - at; at = e; } }
    bx_l("explained %llu of %llu bytes (%.1f%%), %llu in gaps that are not filler", (unsigned long long)know, (unsigned long long)v.n, v.n ? 100.0 * (double)know / (double)v.n : 0.0, (unsigned long long)gaps);
}
#undef FLUSH
