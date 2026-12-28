/* ---------- forensic/prog.c: Mach-O, ar, classe Java, DEX, WebAssembly, SPIR-V, bytecode de Python ---------- */
static const BxN BX_MCPU[] = {{7,"x86"},{0x1000007,"x86-64"},{12,"ARM"},{0x100000c,"ARM64"},{0x200000c,"ARM64_32"},{18,"PowerPC"},{0x1000012,"PowerPC64"},{0,NULL}};
static const BxN BX_MTYPE[] = {{1,"object"},{2,"executable"},{4,"core dump"},{6,"dynamic library"},{7,"dynamic linker"},{8,"bundle"},{9,"library stub"},{10,"debug symbols (dSYM)"},{11,"kernel extension"},{12,"file set"},{0,NULL}};
static const BxN BX_MFLAG[] = {{1,"noundefs"},{4,"dyldlink"},{0x80,"twolevel"},{0x8000,"weak-defines"},{0x10000,"binds-to-weak"},{0x20000,"allow-stack-execution"},{0x200000,"pie"},{0x800000,"tlv"},{0x1000000,"no-heap-execution"},{0x2000000,"app-extension-safe"},{0,NULL}};
static const BxN BX_MLC[] = {{1,"SEGMENT"},{2,"SYMTAB"},{4,"THREAD"},{5,"UNIXTHREAD"},{0xb,"DYSYMTAB"},{0xc,"LOAD_DYLIB"},{0xd,"ID_DYLIB"},{0xe,"LOAD_DYLINKER"},{0xf,"ID_DYLINKER"},{0x11,"ROUTINES"},{0x12,"SUB_FRAMEWORK"},{0x19,"SEGMENT_64"},{0x1b,"UUID"},{0x1d,"CODE_SIGNATURE"},{0x1e,"SEGMENT_SPLIT_INFO"},{0x20,"LAZY_LOAD_DYLIB"},{0x21,"ENCRYPTION_INFO"},{0x22,"DYLD_INFO"},{0x24,"VERSION_MIN_MACOSX"},{0x25,"VERSION_MIN_IPHONEOS"},{0x26,"FUNCTION_STARTS"},{0x29,"DATA_IN_CODE"},{0x2a,"SOURCE_VERSION"},{0x2b,"DYLIB_CODE_SIGN_DRS"},{0x2c,"ENCRYPTION_INFO_64"},{0x2d,"LINKER_OPTION"},{0x31,"NOTE"},{0x32,"BUILD_VERSION"},{0x18,"LOAD_WEAK_DYLIB"},{0x1c,"RPATH"},{0x1f,"REEXPORT_DYLIB"},{0x23,"LOAD_UPWARD_DYLIB"},{0x28,"MAIN"},{0x33,"DYLD_EXPORTS_TRIE"},{0x34,"DYLD_CHAINED_FIXUPS"},{0x35,"FILESET_ENTRY"},{0,NULL}};
static const BxN BX_MPLAT[] = {{1,"macOS"},{2,"iOS"},{3,"tvOS"},{4,"watchOS"},{6,"Mac Catalyst"},{7,"iOS simulator"},{10,"DriverKit"},{11,"visionOS"},{0,NULL}};
static void bx_dis_macho(BxV v) {
    if (bx_is(v, 0, "\xCA\xFE\xBA\xBE", 4)) {
        const uint32_t n = bx_u32(v, 4, 1); bx_l("Mach-O universal binary, %u architectures (dissect one with its offset and size)", n);
        if (bx_g("header", 0, "%s", "")) { bx_f(v, 0, 4, "magic", "cafebabe"); bx_num(v, 4, 4, 1, "architectures"); }
        if (bx_g("architectures", n, "cpu, offset, size")) for (uint32_t i = 0; i < n && i < 64 && bx_in(v, 8 + 20ull * i, 20); i++) { const uint64_t o = 8 + 20ull * i; bx_row(v, o, 20, "%s subtype 0x%x offset 0x%x size %u align 2^%u", bx_name(BX_MCPU, bx_u32(v, o, 1)), bx_u32(v, o + 4, 1), bx_u32(v, o + 8, 1), bx_u32(v, o + 12, 1), bx_u32(v, o + 16, 1)); bx_claim(v, bx_u32(v, o + 8, 1), bx_u32(v, o + 12, 1), "Mach-O for %s", bx_name(BX_MCPU, bx_u32(v, o, 1))); }
        return;
    }
    const int b = bx_u8(v, 0) == 0xFE, x = (b ? bx_u8(v, 3) : bx_u8(v, 0)) == 0xCF, w = x ? 8 : 4; const uint32_t n = bx_u32(v, 16, b);
    bx_l("Mach-O %d-bit %s, %s, %u load commands", x ? 64 : 32, bx_name(BX_MCPU, bx_u32(v, 4, b)), bx_name(BX_MTYPE, bx_u32(v, 12, b)), n);
    if (bx_g("header", 0, "%s", "")) { bx_hex(v, 0, 4, b, "magic"); bx_enum(v, 4, 4, b, "cpu", BX_MCPU); bx_hex(v, 8, 4, b, "cpu_subtype"); bx_enum(v, 12, 4, b, "type", BX_MTYPE); bx_num(v, 16, 4, b, "commands"); bx_num(v, 20, 4, b, "commands_size"); bx_flag(v, 24, 4, b, "flags", BX_MFLAG); if (x) bx_hex(v, 28, 4, b, "reserved"); }
    if (bx_g("load commands", n, "%s", "")) { uint64_t o = x ? 32 : 28; for (uint32_t i = 0; i < n && bx_in(v, o, 8) && !bx_full(); i++) {
        const uint32_t c = bx_u32(v, o, b), sz = bx_u32(v, o + 4, b); if (sz < 8) { bx_warn("load command %u has size %u", i, sz); break; }
        const uint32_t k = c & 0x7FFFFFFF; char t[700] = "";
        if (k == 1 || k == 0x19) { snprintf(t, sizeof t, "%s va 0x%llx vsize 0x%llx off 0x%llx size 0x%llx, %u sections", bx_sn(v, o + 8, 16, 1), (unsigned long long)bx_uw(v, o + 24, b, w), (unsigned long long)bx_uw(v, o + 24 + (uint64_t)w, b, w), (unsigned long long)bx_uw(v, o + 24 + 2 * (uint64_t)w, b, w), (unsigned long long)bx_uw(v, o + 24 + 3 * (uint64_t)w, b, w), bx_u32(v, o + 24 + 4 * (uint64_t)w + 8, b)); }
        else if (k == 0xc || k == 0xd || k == 0x18 || k == 0x1f || k == 0x20 || k == 0x23) { const uint32_t ver = bx_u32(v, o + 16, b); snprintf(t, sizeof t, "%s (version %u.%u.%u)", bx_sn(v, o + bx_u32(v, o + 8, b), sz > 24 ? sz - 24 : 0, 1), ver >> 16, ver >> 8 & 255, ver & 255); }
        else if (k == 0xe || k == 0xf || k == 0x1c) snprintf(t, sizeof t, "%s", bx_sn(v, o + bx_u32(v, o + 8, b), sz > 12 ? sz - 12 : 0, 1));
        else if (k == 0x1b) snprintf(t, sizeof t, "%s", bx_guid(v, o + 8, 1));
        else if (k == 2) snprintf(t, sizeof t, "%u symbols at 0x%x, %u bytes of names at 0x%x", bx_u32(v, o + 12, b), bx_u32(v, o + 8, b), bx_u32(v, o + 20, b), bx_u32(v, o + 16, b));
        else if (k == 0x28) snprintf(t, sizeof t, "entry at file offset 0x%llx, stack 0x%llx", (unsigned long long)bx_u64(v, o + 8, b), (unsigned long long)bx_u64(v, o + 16, b));
        else if (k == 0x32) { const uint32_t m = bx_u32(v, o + 12, b), s = bx_u32(v, o + 16, b); snprintf(t, sizeof t, "%s minimum %u.%u.%u, sdk %u.%u.%u", bx_name(BX_MPLAT, bx_u32(v, o + 8, b)), m >> 16, m >> 8 & 255, m & 255, s >> 16, s >> 8 & 255, s & 255); }
        else if (k == 0x1d || k == 0x1e || k == 0x26 || k == 0x29 || k == 0x33 || k == 0x34) { snprintf(t, sizeof t, "%u bytes at 0x%x", bx_u32(v, o + 12, b), bx_u32(v, o + 8, b)); bx_claim(v, bx_u32(v, o + 8, b), bx_u32(v, o + 12, b), "%s", bx_name(BX_MLC, k)); }
        else if (k == 0x21 || k == 0x2c) snprintf(t, sizeof t, "range 0x%x, %u bytes, scheme %u", bx_u32(v, o + 8, b), bx_u32(v, o + 12, b), bx_u32(v, o + 16, b));
        if (!bx_row(v, o, sz, "%-20s %s", bx_name(BX_MLC, k), t)) break;
        if (k == 1 || k == 0x19) { const uint32_t ns = bx_u32(v, o + 24 + 4 * (uint64_t)w + 8, b); uint64_t s = o + (x ? 72 : 56); const uint64_t sl = x ? 80 : 68; for (uint32_t j = 0; j < ns && s + sl <= o + sz && !bx_full(); j++, s += sl) { const uint64_t ss = bx_uw(v, s + 32 + (uint64_t)w, b, w), so = bx_u32(v, s + 32 + 2 * (uint64_t)w, b); bx_row(v, s, sl, "  section %s va 0x%llx off 0x%llx size 0x%llx", bx_sn(v, s, 16, 1), (unsigned long long)bx_uw(v, s + 32, b, w), (unsigned long long)so, (unsigned long long)ss); if (so) bx_claim(v, so, ss, "section %s", bx_sn(v, s, 16, 1)); } }
        o += sz; } }
    uint64_t o = x ? 32 : 28; for (uint32_t i = 0; i < n && bx_in(v, o, 8); i++) { const uint32_t c = bx_u32(v, o, b), sz = bx_u32(v, o + 4, b); bx_tick(); if (sz < 8) break; if (c == 2) {
        const uint64_t so = bx_u32(v, o + 8, b), ns = bx_u32(v, o + 12, b); const BxV st = bx_sub(v, bx_u32(v, o + 16, b), bx_u32(v, o + 20, b)); const uint64_t e = x ? 16 : 12; bx_claim(v, bx_u32(v, o + 16, b), bx_u32(v, o + 20, b), "symbol names");
        if (bx_g("symbols", ns, "value, type, section, name")) for (uint64_t k = 0; k < ns && bx_in(v, so + k * e, e) && !bx_full(); k++) { const uint64_t q = so + k * e; const unsigned t = bx_u8(v, q + 4); bx_row(v, q, e, "0x%llx %s%s sect %u %s", (unsigned long long)bx_uw(v, q + 8, b, w), t & 0xE0 ? "debug" : (t & 0xE) == 0 ? "undefined" : "defined", t & 1 ? " external" : "", bx_u8(v, q + 5), bx_sz(st, bx_u32(v, q, b))); }
    } o += sz; }
}

/* ar: passa por cada membro; f devolve 0 para parar. O nome longo do GNU mora no membro "//", o do BSD no comeco dos dados */
static uint64_t bx_dec(BxV v, uint64_t o, unsigned n) { uint64_t x = 0; for (unsigned i = 0; i < n; i++) { const unsigned c = bx_u8(v, o + i); if (c < '0' || c > '9') break; x = x * 10 + (c - '0'); } return x; }
static void bx_ar_each(BxV v, int (*f)(void *u, const char *name, uint64_t hdr, uint64_t off, uint64_t size), void *u) {
    BxV ln = bx_sub(v, 0, 0); const int thin = bx_is(v, 0, "!<thin>", 7);
    for (uint64_t o = 8; bx_is(v, o + 58, "`\n", 2);) {
        bx_tick(); uint64_t sz = bx_dec(v, o + 48, 10), d = o + 60, h = o; char nm[300]; snprintf(nm, sizeof nm, "%s", bx_sn(v, o, 16, 0)); size_t k = strlen(nm); while (k && nm[k - 1] == ' ') nm[--k] = 0;
        const int special = !strcmp(nm, "/") || !strcmp(nm, "//") || !strcmp(nm, "/SYM64/"); const uint64_t next = d + (thin && !special ? 0 : sz + (sz & 1));
        if (!strcmp(nm, "//")) ln = bx_sub(v, d, sz);
        else if (nm[0] == '/' && isdigit((unsigned char)nm[1])) { const uint64_t p = bx_dec(v, o + 1, 15); snprintf(nm, sizeof nm, "%s", bx_sn(ln, p, 250, 0)); char *e = strstr(nm, "/\\n"); if (e) *e = 0; }
        else if (!strncmp(nm, "#1/", 3)) { const uint64_t l = bx_dec(v, o + 3, 13); if (l <= sz) { snprintf(nm, sizeof nm, "%s", bx_sn(v, d, l, 1)); d += l; sz -= l; } }
        else if (k > 1 && nm[k - 1] == '/') nm[k - 1] = 0;
        if (!f(u, nm, h, d, thin && !special ? 0 : sz) || next <= o) break;
        o = next;
    }
}
static int bx_ar_row(void *u, const char *nm, uint64_t h, uint64_t o, uint64_t sz) { BxV v = *(BxV *)u; BxId id; bx_claim(v, o, sz, "member %s", nm); if (nm[0] != '/' && g_bx.mode == BXM_PRINT && !bx_full()) { bx_ident(bx_sub(v, o, sz), &id); } else snprintf(id.name, sizeof id.name, "%s", !strcmp(nm, "/") || !strcmp(nm, "/SYM64/") ? "symbol index" : "long names"); return bx_row(v, h, o - h, "%-24s %llu bytes at 0x%llx, %s, %s", nm, (unsigned long long)sz, (unsigned long long)(v.base + o), bx_date((int64_t)bx_dec(v, h + 16, 12)), id.name); }
static void bx_dis_ar(BxV v) { bx_l("ar archive%s", bx_is(v, 0, "!<thin>", 7) ? " (thin: the members are outside)" : ""); if (bx_g("header", 0, "%s", "")) bx_f(v, 0, 8, "magic", "%s", bx_sn(v, 0, 8, 0)); if (bx_g("members", 0, "name, size, offset, date, content")) bx_ar_each(v, bx_ar_row, &v); }

static const BxN BX_JACC[] = {{1,"public"},{2,"private"},{4,"protected"},{8,"static"},{0x10,"final"},{0x20,"super/synchronized"},{0x40,"volatile/bridge"},{0x80,"transient/varargs"},{0x100,"native"},{0x200,"interface"},{0x400,"abstract"},{0x1000,"synthetic"},{0x2000,"annotation"},{0x4000,"enum"},{0x8000,"module"},{0,NULL}};
static const BxN BX_JCP[] = {{1,"Utf8"},{3,"Integer"},{4,"Float"},{5,"Long"},{6,"Double"},{7,"Class"},{8,"String"},{9,"Field"},{10,"Method"},{11,"InterfaceMethod"},{12,"NameAndType"},{15,"MethodHandle"},{16,"MethodType"},{17,"Dynamic"},{18,"InvokeDynamic"},{19,"Module"},{20,"Package"},{0,NULL}};
typedef struct { BxV v; uint64_t *at; unsigned n; } BxJcp;
static const char *bx_jstr(const BxJcp *c, unsigned i, int d) {      /* texto de uma entrada do conjunto de constantes; d limita a recursao de um arquivo malicioso */
    if (!i || i >= c->n || !c->at[i] || d > 4) return "?";
    const uint64_t o = c->at[i]; const unsigned t = bx_u8(c->v, o);
    if (t == 1) return bx_sn(c->v, o + 3, bx_u16(c->v, o + 1, 1), 0);
    if (t == 7 || t == 8 || t == 16 || t == 19 || t == 20) return bx_jstr(c, bx_u16(c->v, o + 1, 1), d + 1);
    if (t == 3) { char *s = bx_tmp(); snprintf(s, 420, "%d", (int)bx_u32(c->v, o + 1, 1)); return s; }
    if (t == 5) { char *s = bx_tmp(); snprintf(s, 420, "%lld", (long long)bx_u64(c->v, o + 1, 1)); return s; }
    if ((t >= 9 && t <= 12) || t == 17 || t == 18) { char a[200]; snprintf(a, sizeof a, "%s", t == 17 || t == 18 ? "bootstrap" : bx_jstr(c, bx_u16(c->v, o + 1, 1), d + 1)); const char *r = bx_jstr(c, bx_u16(c->v, o + 3, 1), d + 1); char *s = bx_tmp(); snprintf(s, 420, "%s%s%.200s", a, t == 12 ? ":" : ".", r); return s; }
    return "";
}
static void bx_dis_class(BxV v) {
    const unsigned maj = bx_u16(v, 6, 1), n = bx_u16(v, 8, 1); bx_l("Java class, version %u.%u (Java %u)", maj, bx_u16(v, 4, 1), maj > 44 ? maj - 44 : 1);
    if (bx_g("header", 0, "%s", "")) { bx_hex(v, 0, 4, 1, "magic"); bx_num(v, 4, 2, 1, "minor"); bx_num(v, 6, 2, 1, "major"); bx_num(v, 8, 2, 1, "constants"); }
    BxJcp c = { v, (uint64_t *)bx_alloc((size_t)(n + 1) * 8), n }; if (!c.at) return;
    uint64_t o = 10; for (unsigned i = 1; i < n && bx_in(v, o, 1); i++) {
        const unsigned t = bx_u8(v, o); c.at[i] = o; uint64_t l = 0;
        switch (t) { case 1: l = 3ull + bx_u16(v, o + 1, 1); break; case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18: l = 5; break; case 5: case 6: l = 9; i++; break; case 7: case 8: case 16: case 19: case 20: l = 3; break; case 15: l = 4; break; default: break; }
        if (!l) { bx_warn("constant %u has an unknown tag %u at 0x%llx", i, t, (unsigned long long)(v.base + o)); return; }
        o += l; }
    const uint64_t body = o; const unsigned ni = bx_u16(v, o + 6, 1);
    if (bx_g("class", 0, "%s", "")) { bx_flag(v, o, 2, 1, "access", BX_JACC); bx_f(v, o + 2, 2, "this", "%s", bx_jstr(&c, bx_u16(v, o + 2, 1), 0)); bx_f(v, o + 4, 2, "super", "%s", bx_jstr(&c, bx_u16(v, o + 4, 1), 0)); bx_num(v, o + 6, 2, 1, "interfaces"); for (unsigned i = 0; i < ni && i < 1000; i++) bx_f(v, o + 8 + 2ull * i, 2, "interface", "%s", bx_jstr(&c, bx_u16(v, o + 8 + 2ull * i, 1), 0)); }
    o = body + 8 + 2ull * ni;
    for (int k = 0; k < 3; k++) {      /* campos, metodos, atributos da classe */
        const unsigned m = bx_u16(v, o, 1); const char *g = k == 0 ? "fields" : k == 1 ? "methods" : "attributes"; const int on = bx_g(g, m, "%u", m); if (on) bx_f(v, o, 2, "count", "%u", m); o += 2;
        for (unsigned i = 0; i < m && bx_in(v, o, 6); i++) {
            const uint64_t s = o; bx_tick();
            if (k == 2) { const uint64_t l = bx_u32(v, o + 2, 1); if (on) bx_row(v, s, 6 + l, "%s, %llu bytes", bx_jstr(&c, bx_u16(v, o, 1), 0), (unsigned long long)l); o += 6 + l; continue; }
            const unsigned na = bx_u16(v, o + 6, 1); char at[300] = ""; o += 8; for (unsigned j = 0; j < na && bx_in(v, o, 6); j++) { const size_t q = strlen(at); if (q < 200) snprintf(at + q, sizeof at - q, " %.60s@0x%llx+%u", bx_jstr(&c, bx_u16(v, o, 1), 0), (unsigned long long)(v.base + o), bx_u32(v, o + 2, 1)); o += 6ull + bx_u32(v, o + 2, 1); bx_tick(); }
            if (on) bx_row(v, s, o - s, "%s %s %s [%s]", bx_bits(BX_JACC, bx_u16(v, s, 1)), bx_jstr(&c, bx_u16(v, s + 2, 1), 0), bx_jstr(&c, bx_u16(v, s + 4, 1), 0), at); } }
    if (bx_g("constants", n ? n - 1 : 0, "the constant pool")) for (unsigned i = 1; i < n && !bx_full(); i++) if (c.at[i]) { const unsigned t = bx_u8(v, c.at[i]); bx_row(v, c.at[i], t == 1 ? 3ull + bx_u16(v, c.at[i] + 1, 1) : t == 5 || t == 6 ? 9 : t == 7 || t == 8 || t == 16 || t >= 19 ? 3 : t == 15 ? 4 : 5, "#%u %s %s", i, bx_name(BX_JCP, t), bx_jstr(&c, i, 0)); }
}

static uint64_t bx_uleb(BxV v, uint64_t *o) { uint64_t x = 0; for (int s = 0; s < 70; s += 7) { const unsigned c = bx_u8(v, (*o)++); if (s < 64) x |= (uint64_t)(c & 127) << s; if (!(c & 128)) break; } return x; }
static void bx_dis_dex(BxV v) {
    bx_l("Dalvik executable, version %s", bx_sn(v, 4, 3, 1)); static const char *const nm[] = {"file_size", "header_size", "endian_tag", "link_size", "link_off", "map_off", "string_count", "string_off", "type_count", "type_off", "proto_count", "proto_off", "field_count", "field_off", "method_count", "method_off", "class_count", "class_off", "data_size", "data_off"};
    if (bx_g("header", 0, "%s", "")) { bx_f(v, 0, 8, "magic", "%s", bx_sn(v, 0, 8, 0)); bx_hex(v, 8, 4, 0, "adler32"); bx_f(v, 12, 20, "sha1", "%s", bx_hexs(v, 12, 20)); for (int i = 0; i < 20; i++) bx_num(v, 32 + 4ull * (uint64_t)i, 4, 0, nm[i]); }
    const uint32_t ns = bx_u32(v, 56, 0), so = bx_u32(v, 60, 0), nt = bx_u32(v, 64, 0), to = bx_u32(v, 68, 0), nc = bx_u32(v, 96, 0), co = bx_u32(v, 100, 0);
#define DSTR(i) ({ uint64_t q_ = bx_u32(v, so + 4ull * (i), 0); if ((i) >= ns) q_ = v.n; else bx_uleb(v, &q_); bx_sz(v, q_); })
    if (bx_g("classes", nc, "%u", nc)) for (uint32_t i = 0; i < nc && bx_in(v, co + 32ull * i, 32) && !bx_full(); i++) { const uint64_t o = co + 32ull * i; const uint32_t t = bx_u32(v, o, 0), p = bx_u32(v, o + 8, 0); bx_row(v, o, 32, "%s extends %s (%s)", t < nt ? DSTR(bx_u32(v, to + 4ull * t, 0)) : "?", p < nt ? DSTR(bx_u32(v, to + 4ull * p, 0)) : "nothing", bx_bits(BX_JACC, bx_u32(v, o + 4, 0))); }
    if (bx_g("strings", ns, "%u", ns)) for (uint32_t i = 0; i < ns && bx_in(v, so + 4ull * i, 4) && !bx_full(); i++) bx_row(v, so + 4ull * i, 4, "%s", DSTR(i));
#undef DSTR
}
static void bx_dis_wasm(BxV v) {
    static const BxN sec[] = {{0,"custom"},{1,"type"},{2,"import"},{3,"function"},{4,"table"},{5,"memory"},{6,"global"},{7,"export"},{8,"start"},{9,"element"},{10,"code"},{11,"data"},{12,"data count"},{13,"tag"},{0,NULL}}; static const BxN kd[] = {{0,"function"},{1,"table"},{2,"memory"},{3,"global"},{4,"tag"},{0,NULL}};
    bx_l("WebAssembly module, version %u", bx_u32(v, 4, 0)); if (bx_g("header", 0, "%s", "")) { bx_f(v, 0, 4, "magic", "\\0asm"); bx_num(v, 4, 4, 0, "version"); }
    if (bx_g("sections", 0, "%s", "")) for (uint64_t o = 8; bx_in(v, o, 2) && !bx_full();) { const uint64_t s = o; const unsigned id = bx_u8(v, o++); const uint64_t n = bx_uleb(v, &o); uint64_t q = o; char x[400] = ""; if (!id) { const uint64_t l = bx_uleb(v, &q); snprintf(x, sizeof x, " \"%s\"", bx_sn(v, q, l, 0)); } else if (id != 8) snprintf(x, sizeof x, " %llu entries", (unsigned long long)bx_uleb(v, &q)); bx_row(v, s, o - s, "%s%s, %llu bytes", bx_name(sec, id), x, (unsigned long long)n); if (!bx_in(v, o, n)) { bx_warn("the section passes the end of the file"); break; } bx_claim(v, o, n, "section %s%s", bx_name(sec, id), x); o += n; }
    for (uint64_t o = 8; bx_in(v, o, 2);) { const unsigned id = bx_u8(v, o++); const uint64_t n = bx_uleb(v, &o); if (!bx_in(v, o, n)) break; if ((id == 2 || id == 7)) { uint64_t q = o; const uint64_t c = bx_uleb(v, &q); if (bx_g(id == 2 ? "imports" : "exports", c, "%llu", (unsigned long long)c)) for (uint64_t i = 0; i < c && q < o + n && !bx_full(); i++) {
        const uint64_t s = q; uint64_t l = bx_uleb(v, &q); char a[200], b[200] = ""; snprintf(a, sizeof a, "%s", bx_sn(v, q, l, 0)); q += l; if (id == 2) { l = bx_uleb(v, &q); snprintf(b, sizeof b, ".%s", bx_sn(v, q, l, 0)); q += l; }
        const unsigned k = bx_u8(v, q++); uint64_t idx = 0; if (id == 7 || k == 0) idx = bx_uleb(v, &q); else if (k == 3) q += 2; else { if (k == 1) q++; if (k == 4) q++; const unsigned f = k == 4 ? 0 : bx_u8(v, q++); bx_uleb(v, &q); if (f & 1) bx_uleb(v, &q); }
        bx_row(v, s, q - s, "%s%s %s %llu", a, b, bx_name(kd, k), (unsigned long long)idx); if (q > v.n) break; } } o += n; bx_tick(); }
}
static void bx_dis_spirv(BxV v) {
    const uint32_t ver = bx_u32(v, 4, 0); bx_l("SPIR-V %u.%u, %u ids", ver >> 16 & 255, ver >> 8 & 255, bx_u32(v, 12, 0)); if (bx_g("header", 0, "%s", "")) { bx_hex(v, 0, 4, 0, "magic"); bx_hex(v, 4, 4, 0, "version"); bx_hex(v, 8, 4, 0, "generator"); bx_num(v, 12, 4, 0, "id_bound"); bx_num(v, 16, 4, 0, "schema"); }
    static const BxN op[] = {{3,"Source"},{5,"Name"},{6,"MemberName"},{10,"Extension"},{11,"ExtInstImport"},{14,"MemoryModel"},{15,"EntryPoint"},{16,"ExecutionMode"},{17,"Capability"},{54,"Function"},{59,"Variable"},{71,"Decorate"},{72,"MemberDecorate"},{248,"Label"},{253,"Return"},{56,"FunctionEnd"},{0,NULL}};
    if (bx_g("instructions", 0, "opcode, words")) for (uint64_t o = 20; bx_in(v, o, 4) && !bx_full();) { const uint32_t w = bx_u32(v, o, 0), n = w >> 16, c = w & 0xFFFF; if (!n) { bx_warn("instruction with zero words at 0x%llx", (unsigned long long)(v.base + o)); break; } bx_row(v, o, 4ull * n, "Op%s(%u) %u words%s%s", bx_name(op, c), c, n, c == 5 ? " " : c == 15 ? " " : "", c == 5 ? bx_sz(bx_sub(v, o + 8, 4ull * n), 0) : c == 15 ? bx_sz(bx_sub(v, o + 12, 4ull * n), 0) : ""); o += 4ull * n; }
}
static void bx_dis_pyc(BxV v) {
    const uint32_t f = bx_u32(v, 4, 0); if (!bx_g("header", 0, "%s", "")) return; bx_num(v, 0, 2, 0, "magic"); bx_f(v, 2, 2, "marker", "\\r\\n"); bx_f(v, 4, 4, "flags", "0x%x (%s)", f, f & 1 ? "validated by source hash" : "validated by source date");
    if (f & 1) bx_f(v, 8, 8, "source_hash", "%s", bx_hexs(v, 8, 8)); else { bx_f(v, 8, 4, "source_date", "%s", bx_date(bx_u32(v, 8, 0))); bx_num(v, 12, 4, 0, "source_size"); }
    bx_f(v, 16, v.n > 16 ? v.n - 16 : 0, "code", "marshalled code object, %llu bytes", (unsigned long long)(v.n > 16 ? v.n - 16 : 0));
}
#undef DSTR
