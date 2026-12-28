/* ---------- forensic/archive.c: arquivos compactados e pacotes; abrir um membro para dissecar o conteudo ---------- */
static const BxN BX_ZM[] = {{0,"stored"},{1,"shrunk"},{6,"imploded"},{8,"deflate"},{9,"deflate64"},{12,"bzip2"},{14,"lzma"},{20,"zstd"},{93,"zstd"},{95,"xz"},{98,"ppmd"},{99,"AES encrypted"},{0,NULL}};
static const BxN BX_ZF[] = {{1,"encrypted"},{8,"sizes-after-data"},{0x40,"strong-encryption"},{0x800,"utf-8-names"},{0,NULL}};
static const BxN BX_ZOS[] = {{0,"FAT"},{3,"Unix"},{7,"Macintosh"},{10,"NTFS"},{19,"macOS"},{0,NULL}};
static uint64_t bx_zip_eocd(BxV v) {      /* fim do diretorio central: ultimos 64 KB mais o registro */
    if (v.n < 22) return BX_NONE;
    const uint64_t lim = v.n > 65557 ? v.n - 65557 : 0;
    for (uint64_t o = v.n - 22;; o--) { bx_tick(); if (bx_u8(v, o) == 'P' && bx_is(v, o, "PK\5\6", 4) && o + 22 + bx_u16(v, o + 20, 0) <= v.n) return o; if (o == lim) break; }
    return BX_NONE;
}
typedef struct { uint64_t n, size, off, eocd, z64; int64_t shift; } BxZip;      /* shift: dados colados antes do zip (autoextraivel) */
static int bx_zip_dir(BxV v, BxZip *z) {
    memset(z, 0, sizeof *z); const uint64_t e = z->eocd = bx_zip_eocd(v); if (e == BX_NONE) return 0;
    z->n = bx_u16(v, e + 10, 0); z->size = bx_u32(v, e + 12, 0); z->off = bx_u32(v, e + 16, 0); uint64_t end = e;
    if (e >= 20 && bx_is(v, e - 20, "PK\6\7", 4)) { uint64_t q = bx_u64(v, e - 12, 0); if (!bx_is(v, q, "PK\6\6", 4) && e >= 76 && bx_is(v, e - 76, "PK\6\6", 4)) q = e - 76; if (bx_is(v, q, "PK\6\6", 4)) { z->z64 = q; z->n = bx_u64(v, q + 32, 0); z->size = bx_u64(v, q + 40, 0); z->off = bx_u64(v, q + 48, 0); end = q; } }
    if (z->size <= end && !bx_is(v, z->off, "PK\1\2", 4) && z->n) { const uint64_t r = end - z->size; if (bx_is(v, r, "PK\1\2", 4)) { z->shift = (int64_t)(r - z->off); z->off = r; } }
    return 1;
}
typedef struct { char name[400]; uint64_t cd, cdlen, lh, data, csize, usize; unsigned method, flags, date, time, made; uint32_t crc, attr; } BxZe;
static int bx_zip_ent(BxV v, const BxZip *z, uint64_t o, BxZe *e) {
    if (!bx_is(v, o, "PK\1\2", 4) || !bx_in(v, o, 46)) return 0;
    const unsigned nl = bx_u16(v, o + 28, 0), xl = bx_u16(v, o + 30, 0), cl = bx_u16(v, o + 32, 0);
    e->cd = o; e->cdlen = 46ull + nl + xl + cl; e->made = bx_u16(v, o + 4, 0); e->flags = bx_u16(v, o + 8, 0); e->method = bx_u16(v, o + 10, 0); e->time = bx_u16(v, o + 12, 0); e->date = bx_u16(v, o + 14, 0); e->crc = bx_u32(v, o + 16, 0);
    e->csize = bx_u32(v, o + 20, 0); e->usize = bx_u32(v, o + 24, 0); e->attr = bx_u32(v, o + 38, 0); e->lh = bx_u32(v, o + 42, 0); snprintf(e->name, sizeof e->name, "%s", bx_sn(v, o + 46, nl, 0));
    for (uint64_t x = o + 46 + nl, end = x + xl; x + 4 <= end;) { const unsigned id = bx_u16(v, x, 0), l = bx_u16(v, x + 2, 0); if (id == 1) { uint64_t q = x + 4; if (e->usize == 0xFFFFFFFFu) { e->usize = bx_u64(v, q, 0); q += 8; } if (e->csize == 0xFFFFFFFFu) { e->csize = bx_u64(v, q, 0); q += 8; } if (e->lh == 0xFFFFFFFFu) e->lh = bx_u64(v, q, 0); } x += 4ull + l; }
    e->lh += (uint64_t)z->shift; e->data = bx_is(v, e->lh, "PK\3\4", 4) ? e->lh + 30 + bx_u16(v, e->lh + 26, 0) + bx_u16(v, e->lh + 28, 0) : BX_NONE; return 1;
}
static void bx_dis_zip(BxV v) {
    BxZip z; if (!bx_zip_dir(v, &z)) {
        bx_l("ZIP with no central directory: listing the local headers"); if (bx_g("local headers", 0, "%s", "")) for (uint64_t o = 0; bx_is(v, o, "PK\3\4", 4) && !bx_full();) { const uint64_t d = o + 30 + bx_u16(v, o + 26, 0) + bx_u16(v, o + 28, 0); const uint32_t cs = bx_u32(v, o + 18, 0); bx_row(v, o, d - o, "%s, %s, %u bytes", bx_sn(v, o + 30, bx_u16(v, o + 26, 0), 0), bx_name(BX_ZM, bx_u16(v, o + 8, 0)), cs); bx_claim(v, d, cs, "data"); if (bx_u16(v, o + 6, 0) & 8) { bx_warn("sizes come after the data; cannot continue without the directory"); break; } o = d + cs; } return; }
    bx_l("ZIP, %llu entries, directory of %llu bytes at 0x%llx", (unsigned long long)z.n, (unsigned long long)z.size, (unsigned long long)(v.base + z.off)); const uint64_t e = z.eocd;
    if (z.shift) bx_warn("%lld bytes before the archive (self-extracting program or joined file)", (long long)z.shift);
    if (bx_g("end record", 0, "%s", "")) { bx_f(v, e, 4, "signature", "PK 05 06"); bx_num(v, e + 4, 2, 0, "disk"); bx_num(v, e + 6, 2, 0, "directory_disk"); bx_num(v, e + 8, 2, 0, "entries_here"); bx_num(v, e + 10, 2, 0, "entries"); bx_num(v, e + 12, 4, 0, "directory_size"); bx_hex(v, e + 16, 4, 0, "directory_offset"); const unsigned cl = bx_u16(v, e + 20, 0); bx_f(v, e + 20, 2ull + cl, "comment", "%u bytes%s%s", cl, cl ? ": " : "", cl ? bx_sn(v, e + 22, cl, 0) : ""); if (z.z64) bx_f(v, z.z64, 56, "zip64_record", "%llu entries, directory at 0x%llx", (unsigned long long)z.n, (unsigned long long)bx_u64(v, z.z64 + 48, 0)); if (e + 22 + cl < v.n) bx_warn("%llu bytes after the end of the archive", (unsigned long long)(v.n - e - 22 - cl)); }
    int enc = 0, up = 0; uint64_t tu = 0, tc = 0, minlh = BX_NONE; BxZe t; uint64_t o = z.off;
    if (bx_g("entries", z.n, "size, compressed, method, date, crc, data offset, name")) for (uint64_t i = 0; i < z.n && bx_zip_ent(v, &z, o, &t); i++, o += t.cdlen) {
        bx_tick(); if (bx_full() && i > 100000) break;
        enc |= t.flags & 1; up |= strstr(t.name, "../") != NULL || t.name[0] == '/' || (t.name[0] && t.name[1] == ':'); tu += t.usize; tc += t.csize; if (t.lh < minlh) minlh = t.lh;
        if (!bx_full()) bx_row(v, o, t.cdlen, "%9llu %9llu %-8s %s %08x 0x%llx %s%s%s", (unsigned long long)t.usize, (unsigned long long)t.csize, bx_name(BX_ZM, t.method), bx_dosdate(t.date, t.time), t.crc, (unsigned long long)(t.data == BX_NONE ? 0 : v.base + t.data), t.name, t.flags & 1 ? " [encrypted]" : "", t.data == BX_NONE ? " [local header missing]" : "");
        else g_bx.grow = g_bx.gmax;
        if (t.data != BX_NONE) {
            const unsigned nl = bx_u16(v, t.lh + 26, 0); if (g_bx.mode != BXM_PRINT) { bx_claim(v, t.lh, t.data - t.lh, "local header of %s", t.name); bx_claim(v, t.data, t.csize, "data of %s (%s)", t.name, bx_name(BX_ZM, t.method)); if (t.flags & 8) bx_claim(v, t.data + t.csize, bx_is(v, t.data + t.csize, "PK\7\10", 4) ? 16 : 12, "data descriptor of %s", t.name); }
            const char *ln = bx_sn(v, t.lh + 30, nl, 0); if (strcmp(ln, t.name)) bx_warn("entry %llu is \"%.100s\" in the directory and \"%.100s\" in its local header", (unsigned long long)i, t.name, ln);
            if (!bx_in(v, t.data, t.csize)) bx_warn("the data of %.100s passes the end of the file", t.name);
        } }
    if (tc && tu / tc > 200 && tu > 100u << 20) bx_warn("expands %llu times, to %s: possible decompression bomb", (unsigned long long)(tu / tc), bx_size(tu));
    if (up) bx_warn("there are names with ../ or absolute paths: they would leave the destination folder when extracted");
    if (enc) bx_l("  some entries are encrypted (names and sizes are still readable)");
}
static void bx_dis_gzip(BxV v) {
    static const BxN fl[] = {{1,"text"},{2,"header-crc"},{4,"extra"},{8,"name"},{16,"comment"},{0,NULL}}; const unsigned f = bx_u8(v, 3); uint64_t o = 10; bx_l("gzip, original name %s", f & 8 ? "present" : "not stored");
    if (!bx_g("header", 0, "%s", "")) return;
    bx_f(v, 0, 2, "magic", "1f 8b"); bx_f(v, 2, 1, "method", "%u (deflate)", bx_u8(v, 2)); bx_flag(v, 3, 1, 0, "flags", fl); bx_f(v, 4, 4, "date", "%s", bx_u32(v, 4, 0) ? bx_date(bx_u32(v, 4, 0)) : "not set"); bx_num(v, 8, 1, 0, "extra_flags"); bx_enum(v, 9, 1, 0, "system", BX_ZOS);
    if (f & 4) { const unsigned l = bx_u16(v, o, 0); bx_f(v, o, 2ull + l, "extra", "%u bytes: %s", l, bx_hexs(v, o + 2, l)); o += 2ull + l; }
    if (f & 8) { const uint64_t l = bx_slen(v, o, 65536); bx_f(v, o, l + 1, "name", "%s", bx_sz(v, o)); o += l + 1; }
    if (f & 16) { const uint64_t l = bx_slen(v, o, 65536); bx_f(v, o, l + 1, "comment", "%s", bx_sz(v, o)); o += l + 1; }
    if (f & 2) { bx_hex(v, o, 2, 0, "header_crc"); o += 2; }
    if (v.n >= o + 8) { bx_f(v, o, v.n - 8 - o, "data", "%llu bytes (dissect the content with member=\"*\")", (unsigned long long)(v.n - 8 - o)); bx_hex(v, v.n - 8, 4, 0, "crc32"); bx_num(v, v.n - 4, 4, 0, "size_mod_2_32"); } else bx_warn("cut short");
}
static uint64_t bx_oct(BxV v, uint64_t o, unsigned n) { uint64_t x = 0; if (bx_u8(v, o) & 0x80) { for (unsigned i = 0; i < n; i++) x = x << 8 | (i ? bx_u8(v, o + i) : bx_u8(v, o) & 0x7F); return x; } unsigned i = 0; while (i < n && bx_u8(v, o + i) == ' ') i++; for (; i < n; i++) { const unsigned c = bx_u8(v, o + i); if (c < '0' || c > '7') break; x = x << 3 | (c - '0'); } return x; }
/* tar: nomes longos do GNU (L) e do pax (x: path=) valem para o membro seguinte */
static void bx_tar_each(BxV v, int (*f)(void *u, const char *name, uint64_t hdr, uint64_t off, uint64_t size, int type), void *u) {
    char lng[400] = "";
    for (uint64_t o = 0; bx_in(v, o, 512);) {
        bx_tick(); if (!bx_u8(v, o)) { o += 512; if (!bx_u8(v, o)) break; continue; }
        const uint64_t sz = bx_oct(v, o + 124, 12); const int t = (int)bx_u8(v, o + 156); char nm[600]; const char *pre = bx_is(v, o + 257, "ustar\0", 6) && bx_u8(v, o + 345) ? bx_sn(v, o + 345, 155, 1) : "";
        if (lng[0] && t != 'x' && t != 'L' && t != 'g' && t != 'K') { snprintf(nm, sizeof nm, "%s", lng); lng[0] = 0; } else snprintf(nm, sizeof nm, "%s%s%s", pre, *pre ? "/" : "", bx_sn(v, o, 100, 1));
        if (t == 'L') snprintf(lng, sizeof lng, "%s", bx_sn(v, o + 512, sz, 1));
        if (t == 'x') for (uint64_t p = 0; p < sz && p < 65536;) { const uint64_t l = bx_dec(v, o + 512 + p, 8), q = o + 512 + p; if (!l || p + l > sz) break; for (uint64_t k = 1; k < 10 && k < l; k++) if (bx_u8(v, q + k) == ' ') { if (bx_is(v, q + k + 1, "path=", 5) && l > k + 7) snprintf(lng, sizeof lng, "%s", bx_sn(v, q + k + 6, l - k - 7, 0)); break; } p += l; }
        if (!f(u, nm, o, o + 512, sz, t) || sz > v.n) break;
        o += 512 + ((sz + 511) & ~511ull);
    }
}
static const BxN BX_TT[] = {{0,"file"},{'0',"file"},{'1',"hard link"},{'2',"symlink"},{'3',"char device"},{'4',"block device"},{'5',"folder"},{'6',"fifo"},{'x',"pax header"},{'g',"pax global header"},{'L',"long name"},{'K',"long link"},{'S',"sparse file"},{0,NULL}};
static int bx_tar_row(void *u, const char *nm, uint64_t h, uint64_t o, uint64_t sz, int t) {
    BxV v = *(BxV *)u; unsigned s = 0; if (!bx_full()) for (unsigned i = 0; i < 512; i++) s += i >= 148 && i < 156 ? ' ' : bx_u8(v, h + i);
    const int hard = t >= '1' && t <= '6'; if (!hard) bx_claim(v, o, sz, "data of %s", nm); if (!bx_in(v, o, hard ? 0 : sz)) bx_warn("the data of %.100s passes the end of the file", nm);
    return bx_row(v, h, 512, "%06llo %llu/%llu %10llu %s %s %s%s%s%s", (unsigned long long)bx_oct(v, h + 100, 8), (unsigned long long)bx_oct(v, h + 108, 8), (unsigned long long)bx_oct(v, h + 116, 8), (unsigned long long)sz, bx_date((int64_t)bx_oct(v, h + 136, 12)), bx_name(BX_TT, (uint64_t)t), nm, t == '1' || t == '2' ? " -> " : "", t == '1' || t == '2' ? bx_sn(v, h + 157, 100, 1) : "", s == bx_oct(v, h + 148, 8) ? "" : " [bad header checksum]");
}
static void bx_dis_tar(BxV v) { bx_l("tar archive (%s)", bx_is(v, 257, "ustar  ", 7) ? "GNU" : "POSIX ustar"); if (bx_g("members", 0, "mode, owner/group, size, date, type, name")) bx_tar_each(v, bx_tar_row, &v); }
static uint64_t bx_xzint(BxV v, uint64_t *o, uint64_t end) { uint64_t x = 0; for (int s = 0; s < 63 && *o < end; s += 7) { const unsigned c = bx_u8(v, (*o)++); x |= (uint64_t)(c & 127) << s; if (!(c & 128)) break; } return x; }
static void bx_dis_xz(BxV v) {
    static const BxN ck[] = {{0,"none"},{1,"CRC32"},{4,"CRC64"},{10,"SHA-256"},{0,NULL}}; bx_l("xz stream, check %s", bx_name(ck, bx_u8(v, 7) & 15));
    if (bx_g("stream header", 0, "%s", "")) { bx_f(v, 0, 6, "magic", "fd 37 7a 58 5a 00"); bx_f(v, 6, 2, "flags", "check %s", bx_name(ck, bx_u8(v, 7) & 15)); bx_hex(v, 8, 4, 0, "crc32"); }
    uint64_t e = v.n; while (e >= 4 && !bx_u32(v, e - 4, 0)) { e -= 4; bx_tick(); }
    if (e < 24 || !bx_is(v, e - 2, "YZ", 2)) { bx_warn("no footer: truncated"); return; }
    if (bx_g("stream footer", 0, "%s", "")) { bx_hex(v, e - 12, 4, 0, "crc32"); bx_f(v, e - 8, 4, "index_size", "%llu bytes", (bx_u32(v, e - 8, 0) + 1ull) * 4); bx_f(v, e - 4, 2, "flags", "%s", bx_hexs(v, e - 4, 2)); bx_f(v, e - 2, 2, "magic", "YZ"); }
    const uint64_t is = (bx_u32(v, e - 8, 0) + 1ull) * 4; if (is > e - 12) { bx_warn("bad index size"); return; } uint64_t q = e - 12 - is + 1; const uint64_t n = bx_xzint(v, &q, e); uint64_t at = 12, tot = 0;
    if (bx_g("blocks", n, "%llu: offset, compressed, original size", (unsigned long long)n)) for (uint64_t i = 0; i < n && q < e - 12; i++) { const uint64_t s = q, a = bx_xzint(v, &q, e), b = bx_xzint(v, &q, e); tot += b; if (!bx_full()) bx_row(v, s, q - s, "0x%llx %llu %llu", (unsigned long long)(v.base + at), (unsigned long long)a, (unsigned long long)b); bx_claim(v, at, a, "block %llu", (unsigned long long)i); if (a > v.n) break; at += (a + 3) & ~3ull; bx_tick(); }
    bx_l("  original size %s", bx_size(tot));
}
static void bx_dis_zstd(BxV v) {
    if (!bx_g("frames", 0, "%s", "")) return;
    for (uint64_t o = 0; bx_in(v, o, 5) && !bx_full();) {
        const uint32_t m = bx_u32(v, o, 0); if ((m & 0xFFFFFFF0u) == 0x184D2A50u) { const uint32_t l = bx_u32(v, o + 4, 0); bx_row(v, o, 8ull + l, "skippable frame, %u bytes", l); o += 8ull + l; continue; }
        if (m != 0xFD2FB528u) { bx_warn("unexpected bytes at 0x%llx", (unsigned long long)(v.base + o)); break; }
        const unsigned d = bx_u8(v, o + 4), fc = d >> 6, ss = d >> 5 & 1, di = d & 3; uint64_t q = o + 5; uint64_t win = 0, cs = 0; int has = 0;
        if (!ss) { const unsigned w = bx_u8(v, q++); const uint64_t b = 1ull << (10 + (w >> 3)); win = b + b / 8 * (w & 7); }
        const int dl = di == 3 ? 4 : (int)di; const uint32_t dict = dl ? (uint32_t)bx_uw(v, q, 0, dl) : 0; q += (uint64_t)dl; const int fl = fc ? 1 << fc : (int)ss; if (fl) { cs = bx_uw(v, q, 0, fl) + (fl == 2 ? 256 : 0); q += (uint64_t)fl; has = 1; }
        char c[60] = "size not stored"; if (has) snprintf(c, sizeof c, "original size %llu", (unsigned long long)cs); bx_row(v, o, q - o, "frame: %s, window %llu, dictionary %u, checksum %s", c, (unsigned long long)(ss ? cs : win), dict, d & 4 ? "yes" : "no");
        for (long nb = 0;; nb++) { bx_tick(); if (!bx_in(v, q, 3)) { bx_warn("truncated in a block"); return; } const uint32_t h = bx_u24(v, q, 0), sz = h >> 3, ty = h >> 1 & 3; const uint64_t len = 3ull + (ty == 1 ? 1 : sz); if (!bx_full()) bx_row(v, q, len, "  block %ld %s, %u bytes%s", nb, ty == 0 ? "raw" : ty == 1 ? "repeat" : ty == 2 ? "compressed" : "RESERVED", sz, h & 1 ? ", last" : ""); q += len; if ((h & 1) || ty == 3) break; }
        if (d & 4) { bx_f(v, q, 4, "checksum", "0x%08x", bx_u32(v, q, 0)); q += 4; }
        o = q; }
}
static void bx_dis_lz4(BxV v) {
    const unsigned f = bx_u8(v, 4); uint64_t o = 6; if (!bx_g("frame", 0, "%s", "")) return; bx_f(v, 0, 4, "magic", "0x184d2204"); static const BxN fl[] = {{1,"dictionary"},{4,"content-checksum"},{8,"content-size"},{16,"block-checksum"},{32,"independent-blocks"},{0,NULL}}; bx_flag(v, 4, 1, 0, "flags", fl); bx_f(v, 5, 1, "max_block", "%u KiB", 64u << (2 * ((bx_u8(v, 5) >> 4 & 7) >= 4 ? (bx_u8(v, 5) >> 4 & 7) - 4 : 0)));
    if (f & 8) { bx_num(v, o, 8, 0, "content_size"); o += 8; } if (f & 1) { bx_hex(v, o, 4, 0, "dictionary"); o += 4; } bx_hex(v, o, 1, 0, "header_checksum"); o++;
    while (bx_in(v, o, 4) && !bx_full()) { const uint32_t b = bx_u32(v, o, 0), n = b & 0x7FFFFFFF; if (!b) { bx_f(v, o, 4, "end_mark", "0"); if (f & 4) bx_hex(v, o + 4, 4, 0, "content_checksum"); break; } bx_row(v, o, 4ull + n + (f & 16 ? 4 : 0), "block, %u bytes%s", n, b >> 31 ? " (stored)" : ""); o += 4ull + n + (f & 16 ? 4 : 0); }
}
static void bx_dis_bzip2(BxV v) { if (!bx_g("header", 0, "%s", "")) return; bx_f(v, 0, 3, "magic", "BZh"); bx_f(v, 3, 1, "block_size", "%u00 kB", bx_u8(v, 3) - '0'); const int emp = bx_is(v, 4, "\x17\x72\x45\x38\x50\x90", 6); bx_f(v, 4, 6, emp ? "end_mark" : "block_mark", "%s%s", bx_hexs(v, 4, 6), emp || bx_is(v, 4, "\x31\x41\x59\x26\x53\x59", 6) ? "" : " (unexpected)"); bx_hex(v, 10, 4, 1, emp ? "stream_crc" : "block_crc"); }
static void bx_dis_7z(BxV v) {
    if (!bx_g("signature header", 0, "%s", "")) return; int ok; bx_f(v, 0, 6, "magic", "37 7a bc af 27 1c"); bx_f(v, 6, 2, "version", "%u.%u", bx_u8(v, 6), bx_u8(v, 7)); const uint32_t c = bx_crc32v(v, 12, 20, &ok); bx_f(v, 8, 4, "start_header_crc", "0x%08x (%s)", bx_u32(v, 8, 0), c == bx_u32(v, 8, 0) ? "ok" : "BAD"); const uint64_t o = bx_u64(v, 12, 0), n = bx_u64(v, 20, 0); bx_hex(v, 12, 8, 0, "next_header_off"); bx_num(v, 20, 8, 0, "next_header_size"); bx_hex(v, 28, 4, 0, "next_header_crc");
    if (o > v.n || !bx_in(v, 32 + o, n)) { bx_warn("the end header is outside the file (truncated)"); return; } const unsigned t = bx_u8(v, 32 + o); const uint32_t hc = bx_crc32v(v, 32 + o, n, &ok); bx_claim(v, 32, o, "packed streams"); bx_f(v, 32 + o, n, "end_header", "%s, crc %s", t == 1 ? "plain" : t == 0x17 ? "compressed (names are not readable without decompressing it)" : n ? "unknown" : "empty archive", hc == bx_u32(v, 28, 0) ? "ok" : "BAD");
}
static uint64_t bx_vint(BxV v, uint64_t *o) { uint64_t x = 0; for (int s = 0; s < 70; s += 7) { const unsigned c = bx_u8(v, (*o)++); if (s < 64) x |= (uint64_t)(c & 127) << s; if (!(c & 128)) break; } return x; }
static void bx_dis_rar(BxV v) {
    const int r5 = bx_u8(v, 6) == 1; bx_l("RAR %d archive", r5 ? 5 : 4); if (bx_g("header", 0, "%s", "")) bx_f(v, 0, r5 ? 8 : 7, "magic", "Rar!"); if (!bx_g("blocks", 0, "%s", "")) return;
    if (r5) { static const BxN t[] = {{1,"main"},{2,"file"},{3,"service"},{4,"encryption"},{5,"end"},{0,NULL}}; for (uint64_t o = 8; bx_in(v, o, 7) && !bx_full();) { uint64_t q = o + 4; const uint64_t hs = bx_vint(v, &q), he = q + hs; if (!hs || !bx_in(v, q, hs)) { bx_warn("bad header size at 0x%llx", (unsigned long long)(v.base + o)); break; } const uint64_t ty = bx_vint(v, &q), fl = bx_vint(v, &q); if (fl & 1) bx_vint(v, &q); const uint64_t ds = fl & 2 ? bx_vint(v, &q) : 0; char x[500] = "";
            if (ty == 2 || ty == 3) { const uint64_t ff = bx_vint(v, &q), us = bx_vint(v, &q); bx_vint(v, &q); if (ff & 2) q += 4; if (ff & 4) q += 4; const uint64_t ci = bx_vint(v, &q); bx_vint(v, &q); const uint64_t nl = bx_vint(v, &q); snprintf(x, sizeof x, " %s%s, %llu bytes, method %llu", bx_sn(v, q, nl, 0), ff & 1 ? " (folder)" : "", (unsigned long long)us, (unsigned long long)(ci >> 7 & 7)); }
            bx_row(v, o, he - o, "%s%s, %llu packed", bx_name(t, ty), x, (unsigned long long)ds); bx_claim(v, he, ds, "packed data"); if (ty == 4) { bx_warn("the headers after this one are encrypted"); break; } if (ty == 5 || ds > v.n) break; o = he + ds; } }
    else { static const BxN t[] = {{0x73,"main"},{0x74,"file"},{0x75,"comment"},{0x7a,"service"},{0x7b,"end"},{0,NULL}}; for (uint64_t o = 7; bx_in(v, o, 7) && !bx_full();) { const unsigned ty = bx_u8(v, o + 2), fl = bx_u16(v, o + 3, 0), hs = bx_u16(v, o + 5, 0); if (hs < 7) { bx_warn("bad header size"); break; } uint64_t ds = (fl & 0x8000) || ty == 0x74 ? bx_u32(v, o + 7, 0) : 0; char x[500] = ""; if (ty == 0x74 || ty == 0x7a) { uint64_t us = bx_u32(v, o + 11, 0); if (fl & 0x100) { ds |= (uint64_t)bx_u32(v, o + 32, 0) << 32; us |= (uint64_t)bx_u32(v, o + 36, 0) << 32; } snprintf(x, sizeof x, " %s, %llu bytes%s", bx_sn(v, o + (fl & 0x100 ? 40 : 32), bx_u16(v, o + 26, 0), 1), (unsigned long long)us, fl & 4 ? " [encrypted]" : ""); } bx_row(v, o, hs, "%s%s, %llu packed", bx_name(t, ty), x, (unsigned long long)ds); bx_claim(v, o + hs, ds, "packed data"); if (ty == 0x73 && (fl & 0x80)) { bx_warn("the headers after this one are encrypted"); break; } if (ty == 0x7b || ds > v.n) break; o += hs + ds; } }
}
static void bx_dis_cab(BxV v) {
    if (bx_g("header", 0, "%s", "")) { bx_f(v, 0, 4, "magic", "MSCF"); bx_num(v, 8, 4, 0, "size"); bx_hex(v, 16, 4, 0, "files_offset"); bx_f(v, 24, 2, "version", "%u.%u", bx_u8(v, 25), bx_u8(v, 24)); bx_num(v, 26, 2, 0, "folders"); bx_num(v, 28, 2, 0, "files"); bx_hex(v, 30, 2, 0, "flags"); bx_num(v, 32, 2, 0, "set_id"); bx_num(v, 34, 2, 0, "cabinet"); }
    uint64_t o = bx_u32(v, 16, 0); const unsigned n = bx_u16(v, 28, 0); if (bx_g("files", n, "size, date, folder, name")) for (unsigned i = 0; i < n && bx_in(v, o, 17) && !bx_full(); i++) { const uint64_t l = bx_slen(v, o + 16, 256); bx_row(v, o, 17 + l, "%u %s folder %u %s", bx_u32(v, o, 0), bx_dosdate(bx_u16(v, o + 10, 0), bx_u16(v, o + 12, 0)), bx_u16(v, o + 8, 0), bx_sz(v, o + 16)); o += 17 + l; }
}
static uint64_t bx_hexn(BxV v, uint64_t o, unsigned n) { uint64_t x = 0; for (unsigned i = 0; i < n; i++) { const int c = tolower((int)bx_u8(v, o + i)); if (!isxdigit(c)) break; x = x << 4 | (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10); } return x; }
static void bx_dis_cpio(BxV v) {
    if (!bx_g("members", 0, "mode, size, date, name")) return; const int odc = bx_is(v, 0, "070707", 6);
    for (uint64_t o = 0; bx_is(v, o, "0707", 4) && !bx_full();) { uint64_t mode, sz, nl, mt, h; if (odc) { mode = bx_oct(v, o + 18, 6); mt = bx_oct(v, o + 48, 11); nl = bx_oct(v, o + 59, 6); sz = bx_oct(v, o + 65, 11); h = 76 + nl; } else { mode = bx_hexn(v, o + 14, 8); mt = bx_hexn(v, o + 46, 8); sz = bx_hexn(v, o + 54, 8); nl = bx_hexn(v, o + 94, 8); h = (110 + nl + 3) & ~3ull; }
        const char *nm = bx_sn(v, o + (odc ? 76 : 110), nl, 1); bx_row(v, o, h, "%06llo %llu %s %s", (unsigned long long)mode, (unsigned long long)sz, bx_date((int64_t)mt), nm); bx_claim(v, o + h, sz, "data of %s", nm); if (!strcmp(nm, "TRAILER!!!")) break; if (!bx_in(v, o + h, sz)) { bx_warn("truncated"); break; } o += h + (odc ? sz : (sz + 3) & ~3ull); }
}
static void bx_dis_zlib(BxV v) { if (!bx_g("header", 0, "%s", "")) return; const unsigned c = bx_u8(v, 0), f = bx_u8(v, 1); bx_f(v, 0, 1, "method", "deflate, window %u", 1u << ((c >> 4) + 8)); bx_f(v, 1, 1, "flags", "level %u%s", f >> 6, f & 32 ? ", preset dictionary" : ""); bx_hex(v, v.n - 4, 4, 1, "adler32"); bx_l("  dissect the content with member=\"*\""); }

/* ---- abrir um membro: o pedaco do arquivo, ou o conteudo descomprimido em memoria (deflate, ate BX_MEMBER bytes) ----
 * *r recebe a vista; *own recebe a fonte nova quando houve descompressao (quem chama fecha com bx_close). 0 = nao abriu */
#define BX_MEMBER ((size_t)64 << 20)
typedef struct { BxV v, r; const char *want; int found; } BxMemU;
static int bx_mem_ar(void *u, const char *nm, uint64_t h, uint64_t o, uint64_t sz) { BxMemU *m = (BxMemU *)u; (void)h; if (strcmp(nm, m->want)) return 1; m->r = bx_sub(m->v, o, sz); m->found = 1; return 0; }
static int bx_mem_tar(void *u, const char *nm, uint64_t h, uint64_t o, uint64_t sz, int t) { return t == 'L' || t == 'x' ? 1 : bx_mem_ar(u, nm, h, o, sz); }
static int bx_inflate_to(BxV v, uint64_t off, uint64_t n, int zhdr, BxV *r, BxSrc *own, char *err, size_t cap) {
    size_t got, on = 0; uint8_t *in = bx_dup(v, off, n, BX_MEMBER, &got), *o = in ? inflate_dyn(in, got, zhdr, BX_MEMBER, 1, &on) : NULL; bx_free(in);
    if (!o) { snprintf(err, cap, "the compressed data is damaged"); return 0; }
    bx_open_mem(own, o, on); own->own = o; *r = bx_all(own); return 1;
}
static int bx_member(BxV v, const char *id, const char *name, BxV *r, BxSrc *own, char *err, size_t cap) {
    BxMemU m = { v, v, name, 0 };
    if (!strcmp(id, "ar")) bx_ar_each(v, bx_mem_ar, &m); else if (!strcmp(id, "tar")) bx_tar_each(v, bx_mem_tar, &m);
    else if (!strcmp(id, "gzip")) { const unsigned f = bx_u8(v, 3); uint64_t o = 10; if (f & 4) o += 2ull + bx_u16(v, o, 0); if (f & 8) o += bx_slen(v, o, 65536) + 1; if (f & 16) o += bx_slen(v, o, 65536) + 1; if (f & 2) o += 2; return bx_inflate_to(v, o, v.n, 0, r, own, err, cap); }
    else if (!strcmp(id, "zlib")) return bx_inflate_to(v, 0, v.n, 1, r, own, err, cap);
    else if (!strcmp(id, "zip")) {
        BxZip z; BxZe e; if (!bx_zip_dir(v, &z)) { snprintf(err, cap, "the zip has no central directory"); return 0; }
        uint64_t o = z.off; for (uint64_t i = 0; i < z.n && bx_zip_ent(v, &z, o, &e); i++, o += e.cdlen) { bx_tick(); if (strcmp(e.name, name)) continue;
            if (e.data == BX_NONE) { snprintf(err, cap, "its local header is missing"); return 0; } if (e.flags & 1) { snprintf(err, cap, "it is encrypted"); return 0; }
            if (!e.method) { *r = bx_sub(v, e.data, e.csize); return 1; } if (e.method != 8) { snprintf(err, cap, "it uses %s, which this tool does not decompress", bx_name(BX_ZM, e.method)); return 0; }
            return bx_inflate_to(v, e.data, e.csize, 0, r, own, err, cap); }
    } else { snprintf(err, cap, "members can be opened in zip, tar, ar, gzip and zlib only"); return 0; }
    if (m.found) { *r = m.r; return 1; }
    snprintf(err, cap, "no member with that name; list them with action=dissect"); return 0;
}
