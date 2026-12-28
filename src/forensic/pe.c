/* ---------- forensic/pe.c: PE e COFF (executaveis, bibliotecas e objetos do Windows) ----------
 * Leitor estruturado (bx_pe_read, bx_pe_imports, bx_pe_exports, bx_pe_r2o), usado tambem por outros modulos, e o dissecador. */
typedef struct { char name[64]; uint32_t vaddr, vsize, off, size, flags; uint64_t hdr; } BxPeSec;
typedef struct {
    int bits;                               /* 32 ou 64; 0 = objeto COFF sem cabecalho opcional */
    int mach, nsec, optsize, subsys; uint32_t stamp, chars, dllchars, entry, symoff, nsym, sizeimage, sizehdr, checksum; uint64_t base;
    uint64_t coff, opt, secs;               /* deslocamentos: cabecalho COFF, cabecalho opcional, tabela de secoes */
    int ndir; struct { uint32_t rva, size; } dir[16];
    BxPeSec *sec; uint64_t overlay;         /* overlay: fim da ultima secao no arquivo (igual a v.n se nada sobra) */
    int truncated;
} BxPe;
typedef struct { const char *dll, *name; int ord; uint32_t slot; int delay; uint64_t off; } BxImp;      /* name NULL: importado por numero (ord); slot: RVA da entrada na IAT */
typedef struct { const char *name, *fwd; uint32_t ord, rva; uint64_t off; } BxExp;                  /* name NULL: exportado so por numero; fwd: encaminhado a outra DLL */
#define BX_MAXIMP 200000

static void bx_pe_free(BxPe *p) { bx_free(p->sec); p->sec = NULL; p->nsec = 0; }
static void bx_coff_secs(BxV v, BxPe *p, int n) {
    if (p->secs > v.n) { p->truncated = 1; n = 0; }
    const uint64_t fit = p->secs > v.n ? 0 : (v.n - p->secs) / 40; if ((uint64_t)n > fit) { n = (int)fit; p->truncated = 1; }
    p->sec = (BxPeSec *)bx_alloc((size_t)n * sizeof *p->sec); p->nsec = p->sec ? n : 0;
    for (int i = 0; i < p->nsec; i++) {
        BxPeSec *s = &p->sec[i]; const uint64_t o = p->secs + 40u * (uint64_t)i; bx_tick(); s->hdr = o;
        s->vsize = bx_u32(v, o + 8, 0); s->vaddr = bx_u32(v, o + 12, 0); s->size = bx_u32(v, o + 16, 0); s->off = bx_u32(v, o + 20, 0); s->flags = bx_u32(v, o + 36, 0);
        const char *nm = bx_sn(v, o, 8, 1);
        if (nm[0] == '/' && isdigit((unsigned char)nm[1]) && p->symoff && p->nsym < 0x10000000u) nm = bx_sz(v, (uint64_t)p->symoff + (uint64_t)p->nsym * 18 + strtoul(nm + 1, NULL, 10));      /* nome longo na tabela de textos */
        snprintf(s->name, sizeof s->name, "%s", nm);
        const uint64_t e = (uint64_t)s->off + s->size; if (s->off && s->size && !(s->flags & 0x80) && e > p->overlay) p->overlay = e;
    }
}
/* 1 = leu; 0 = nao e PE. Tabelas estragadas ficam cortadas */
static int bx_pe_read(BxV v, BxPe *p, char *err, size_t cap) {
    memset(p, 0, sizeof *p);
    if (!bx_is(v, 0, "MZ", 2)) { snprintf(err, cap, "not a PE file (no MZ)"); return 0; }
    const uint64_t pe = bx_u32(v, 60, 0);
    if (!bx_is(v, pe, "PE\0\0", 4) || !bx_in(v, pe, 24)) { snprintf(err, cap, "MZ file with no PE header (a DOS program, or damaged)"); return 0; }
    p->coff = pe + 4; p->mach = (int)bx_u16(v, pe + 4, 0); const int n = (int)bx_u16(v, pe + 6, 0); p->stamp = bx_u32(v, pe + 8, 0); p->symoff = bx_u32(v, pe + 12, 0); p->nsym = bx_u32(v, pe + 16, 0);
    p->optsize = (int)bx_u16(v, pe + 20, 0); p->chars = bx_u16(v, pe + 22, 0); p->opt = pe + 24; p->secs = p->opt + (uint64_t)p->optsize;
    const unsigned m = bx_u16(v, p->opt, 0); if (m != 0x10b && m != 0x20b) { snprintf(err, cap, "PE header with an unknown optional header (0x%x)", m); return 0; }
    const uint64_t o = p->opt; p->bits = m == 0x20b ? 64 : 32;
    p->entry = bx_u32(v, o + 16, 0); p->base = p->bits == 64 ? bx_u64(v, o + 24, 0) : bx_u32(v, o + 28, 0);
    p->sizeimage = bx_u32(v, o + 56, 0); p->sizehdr = bx_u32(v, o + 60, 0); p->checksum = bx_u32(v, o + 64, 0); p->subsys = (int)bx_u16(v, o + 68, 0); p->dllchars = bx_u16(v, o + 70, 0);
    const uint64_t dd = o + (p->bits == 64 ? 112 : 96); uint32_t nd = bx_u32(v, dd - 4, 0); if (nd > 16) nd = 16;
    if (dd + 8u * nd > p->secs) nd = p->secs > dd ? (uint32_t)((p->secs - dd) / 8) : 0;
    p->ndir = (int)nd; for (uint32_t i = 0; i < nd; i++) { p->dir[i].rva = bx_u32(v, dd + 8 * i, 0); p->dir[i].size = bx_u32(v, dd + 8 * i + 4, 0); }
    p->overlay = p->sizehdr; bx_coff_secs(v, p, n);
    if (p->overlay > v.n) { p->overlay = v.n; p->truncated = 1; }
    return 1;
}
/* endereco relativo (RVA) -> deslocamento no arquivo; BX_NONE se nao esta no arquivo */
static uint64_t bx_pe_r2o(const BxPe *p, uint64_t rva, uint64_t *left) {
    for (int i = 0; i < p->nsec; i++) { const BxPeSec *s = &p->sec[i]; if (rva >= s->vaddr && rva - s->vaddr < s->size) { if (left) *left = s->size - (rva - s->vaddr); return s->off + (rva - s->vaddr); } }
    if (rva < p->sizehdr) { if (left) *left = p->sizehdr - rva; return rva; }
    return BX_NONE;
}
static uint64_t bx_pe_o2r(const BxPe *p, uint64_t off) { for (int i = 0; i < p->nsec; i++) { const BxPeSec *s = &p->sec[i]; if (off >= s->off && off - s->off < s->size) return s->vaddr + (off - s->off); } return off < p->sizehdr ? off : BX_NONE; }
/* importados, os comuns e os de carga adiada; f devolve 0 para parar */
static void bx_pe_imports(BxV v, const BxPe *p, int (*f)(void *u, const BxImp *i), void *u) {
    const int w = p->bits / 8; long total = 0;
    for (int delay = 0; delay < 2; delay++) {
        const int di = delay ? 13 : 1; if (di >= p->ndir || !p->dir[di].rva) continue;
        const uint64_t t = bx_pe_r2o(p, p->dir[di].rva, NULL); if (t == BX_NONE) continue;
        for (uint64_t k = 0; k < 4096; k++) {
            const uint64_t o = t + k * (delay ? 32 : 20); if (!bx_in(v, o, delay ? 32 : 20)) break;
            uint32_t ilt, nm, iat;
            if (delay) { const uint32_t at = bx_u32(v, o, 0), sub = at & 1 ? 0 : (uint32_t)p->base; nm = bx_u32(v, o + 4, 0) - sub; iat = bx_u32(v, o + 12, 0) - sub; ilt = bx_u32(v, o + 16, 0) - sub; if (!bx_u32(v, o + 4, 0)) break; }
            else { ilt = bx_u32(v, o, 0); nm = bx_u32(v, o + 12, 0); iat = bx_u32(v, o + 16, 0); if (!nm || (!iat && !ilt)) break; if (!ilt) ilt = iat; }
            const uint64_t no = bx_pe_r2o(p, nm, NULL); char dll[256]; snprintf(dll, sizeof dll, "%s", no == BX_NONE ? "(bad name)" : bx_sz(v, no));
            const uint64_t lo = bx_pe_r2o(p, ilt, NULL); if (lo == BX_NONE) continue;
            for (uint64_t j = 0; ; j++) {
                bx_tick(); if (!bx_in(v, lo + j * (uint64_t)w, (uint64_t)w) || ++total > BX_MAXIMP) break;
                const uint64_t x = bx_uw(v, lo + j * (uint64_t)w, 0, w); if (!x) break;
                BxImp im = { dll, NULL, -1, iat + (uint32_t)j * (uint32_t)w, delay, lo + j * (uint64_t)w }; char fn[300];
                if (x >> (p->bits - 1)) im.ord = (int)(x & 0xFFFF);
                else { const uint64_t h = bx_pe_r2o(p, x & 0x7FFFFFFF, NULL); snprintf(fn, sizeof fn, "%s", h == BX_NONE ? "(bad name)" : bx_sz(v, h + 2)); im.name = fn; }
                if (!f(u, &im)) return;
            }
        }
    }
}
static void bx_pe_exports(BxV v, const BxPe *p, int (*f)(void *u, const BxExp *e), void *u) {
    if (p->ndir < 1 || !p->dir[0].rva) return;
    const uint64_t o = bx_pe_r2o(p, p->dir[0].rva, NULL); if (o == BX_NONE || !bx_in(v, o, 40)) return;
    const uint32_t base = bx_u32(v, o + 16, 0), nf = bx_u32(v, o + 20, 0), nn = bx_u32(v, o + 24, 0);
    const uint64_t fo = bx_pe_r2o(p, bx_u32(v, o + 28, 0), NULL), no = bx_pe_r2o(p, bx_u32(v, o + 32, 0), NULL), oo = bx_pe_r2o(p, bx_u32(v, o + 36, 0), NULL);
    if (fo == BX_NONE) return;
    uint32_t cnt = nf > BX_MAXTAB ? BX_MAXTAB : nf; uint32_t *names = (uint32_t *)bx_alloc((size_t)cnt * 4 + 4); if (!names) return;
    if (no != BX_NONE && oo != BX_NONE) for (uint32_t i = 0; i < nn && i < BX_MAXTAB; i++) { bx_tick(); if (!bx_in(v, no + 4ull * i, 4)) break; const unsigned k = bx_u16(v, oo + 2ull * i, 0); if (k < cnt) names[k] = bx_u32(v, no + 4ull * i, 0); }
    for (uint32_t i = 0; i < cnt; i++) {
        bx_tick(); if (!bx_in(v, fo + 4ull * i, 4)) break;
        const uint32_t r = bx_u32(v, fo + 4ull * i, 0); if (!r) continue;
        BxExp e = { NULL, NULL, base + i, r, fo + 4ull * i }; char a[300], c[300];
        const uint64_t n = names[i] ? bx_pe_r2o(p, names[i], NULL) : BX_NONE; if (n != BX_NONE) { snprintf(a, sizeof a, "%s", bx_sz(v, n)); e.name = a; }
        if (r >= p->dir[0].rva && r - p->dir[0].rva < p->dir[0].size) { const uint64_t w = bx_pe_r2o(p, r, NULL); if (w != BX_NONE) { snprintf(c, sizeof c, "%s", bx_sz(v, w)); e.fwd = c; } }
        if (!f(u, &e)) break;
    }
    bx_free(names);
}

static const BxN BX_PMACH[] = {{0,"any"},{0x14c,"x86"},{0x166,"MIPS"},{0x1c0,"ARM"},{0x1c4,"ARM Thumb-2"},{0x200,"IA-64"},{0x5064,"RISC-V 64"},{0x6264,"LoongArch64"},{0x8664,"x86-64"},{0xaa64,"ARM64"},{0xa641,"ARM64EC"},{0xebc,"EFI byte code"},{0,NULL}};
static const BxN BX_PCHAR[] = {{1,"relocs-stripped"},{2,"executable"},{4,"lines-stripped"},{8,"symbols-stripped"},{0x20,"large-address-aware"},{0x100,"32-bit"},{0x200,"debug-stripped"},{0x1000,"system"},{0x2000,"dll"},{0,NULL}};
static const BxN BX_PSUB[] = {{0,"unknown"},{1,"native (driver)"},{2,"Windows GUI"},{3,"Windows console"},{5,"OS/2"},{7,"POSIX"},{9,"Windows CE"},{10,"EFI application"},{11,"EFI boot driver"},{12,"EFI runtime driver"},{13,"EFI ROM"},{14,"Xbox"},{16,"boot application"},{0,NULL}};
static const BxN BX_PDLL[] = {{0x20,"high-entropy-va"},{0x40,"aslr"},{0x80,"force-integrity"},{0x100,"dep"},{0x200,"no-isolation"},{0x400,"no-seh"},{0x800,"no-bind"},{0x1000,"appcontainer"},{0x2000,"wdm-driver"},{0x4000,"cfg"},{0x8000,"terminal-server-aware"},{0,NULL}};
static const BxN BX_PSFL[] = {{0x20,"code"},{0x40,"data"},{0x80,"bss"},{0x200,"info"},{0x800,"remove"},{0x1000,"comdat"},{0x2000000,"discardable"},{0x4000000,"not-cached"},{0x8000000,"not-paged"},{0x10000000,"shared"},{0x20000000,"exec"},{0x40000000,"read"},{0x80000000u,"write"},{0,NULL}};
static const char *const BX_PDIR[16] = {"export", "import", "resource", "exception", "certificate", "base relocation", "debug", "architecture", "global pointer", "TLS", "load config", "bound import", "IAT", "delay import", "CLR (.NET)", "reserved"};
static const BxN BX_PRES[] = {{1,"cursor"},{2,"bitmap"},{3,"icon"},{4,"menu"},{5,"dialog"},{6,"string table"},{7,"font directory"},{8,"font"},{9,"accelerators"},{10,"raw data"},{11,"message table"},{12,"cursor group"},{14,"icon group"},{16,"version"},{17,"dialog include"},{23,"HTML"},{24,"manifest"},{0,NULL}};
static const BxN BX_PDBG[] = {{1,"COFF"},{2,"CodeView"},{3,"FPO"},{4,"misc"},{12,"VC feature"},{13,"POGO"},{14,"ILTCG"},{16,"reproducible"},{20,"extended DLL characteristics"},{0,NULL}};

typedef struct { BxV v; char dll[256]; int n; } BxPeU;
static int bx_pe_improw(void *u, const BxImp *i) {
    BxPeU *d = (BxPeU *)u; if (strcmp(d->dll, i->dll)) snprintf(d->dll, sizeof d->dll, "%s", i->dll);
    char nm[320]; if (i->name) snprintf(nm, sizeof nm, "%s", i->name); else snprintf(nm, sizeof nm, "#%d (by number)", i->ord);
    return bx_row(d->v, i->off, 8, "%s!%s  slot 0x%x%s", i->dll, nm, i->slot, i->delay ? " (delay loaded)" : "") && !bx_full();
}
static int bx_pe_impcnt(void *u, const BxImp *i) { BxPeU *d = (BxPeU *)u; (void)i; d->n++; return 1; }
static int bx_pe_exprow(void *u, const BxExp *e) { BxPeU *d = (BxPeU *)u; return bx_row(d->v, e->off, 4, "%u %s %s%s", e->ord, e->name ? e->name : "(no name)", e->fwd ? "-> " : "", e->fwd ? e->fwd : ({ char *t = bx_tmp(); snprintf(t, 420, "rva 0x%x", e->rva); t; })) && !bx_full(); }
static void bx_pe_restree(BxV v, const BxPe *p, BxV r, uint64_t off, int lvl, char *path, size_t plen, int *budget) {
    if (lvl > 3 || !bx_in(r, off, 16)) return;
    const unsigned n = bx_u16(r, off + 12, 0) + bx_u16(r, off + 14, 0);
    for (unsigned i = 0; i < n && *budget > 0 && !bx_full(); i++) {
        const uint64_t o = off + 16 + 8ull * i; if (!bx_in(r, o, 8)) break;
        const uint32_t id = bx_u32(r, o, 0), t = bx_u32(r, o + 4, 0); --*budget;
        char nm[200]; if (id >> 31) { const uint64_t s = id & 0x7FFFFFFF; snprintf(nm, sizeof nm, "\"%s\"", bx_s16(r, s + 2, 2ull * bx_u16(r, s, 0), 0)); } else if (!lvl) { const char *k = bx_name(BX_PRES, id); if (strcmp(k, "unknown")) snprintf(nm, sizeof nm, "%s", k); else snprintf(nm, sizeof nm, "type %u", id); } else snprintf(nm, sizeof nm, "%u", id);
        snprintf(path + plen, 600 - plen, "%s%s", plen ? "/" : "", nm);
        if (t >> 31) bx_pe_restree(v, p, r, t & 0x7FFFFFFF, lvl + 1, path, strlen(path), budget);
        else { const uint32_t rv = bx_u32(r, t, 0), sz = bx_u32(r, t + 4, 0); const uint64_t fo = bx_pe_r2o(p, rv, NULL); bx_row(r, o, 8, "%s: %u bytes at %s0x%llx", path, sz, fo == BX_NONE ? "rva " : "", (unsigned long long)(fo == BX_NONE ? rv : v.base + fo)); if (fo != BX_NONE) bx_claim(v, fo, sz, "resource %s", path); }
    }
    path[plen] = 0;
}
/* informacao de versao: pares nome=valor em UTF-16; procura as chaves conhecidas dentro do recurso */
static void bx_pe_version(BxV v, const BxPe *p) {
    if (p->ndir <= 2 || !p->dir[2].rva) return;
    const uint64_t ro = bx_pe_r2o(p, p->dir[2].rva, NULL); if (ro == BX_NONE) return;
    static const char *const key[] = {"CompanyName", "FileDescription", "FileVersion", "InternalName", "OriginalFilename", "ProductName", "ProductVersion", "LegalCopyright"};
    size_t got; uint8_t *d = bx_dup(v, ro, p->dir[2].size, 8u << 20, &got); int open = 0; if (!d) return;
    for (int k = 0; k < 8; k++) {
        uint8_t w[64]; const size_t l = strlen(key[k]); for (size_t i = 0; i < l; i++) { w[2 * i] = (uint8_t)key[k][i]; w[2 * i + 1] = 0; }
        for (size_t i = 6; i + 2 * l + 4 < got; i += 2) if (d[i] == w[0] && !memcmp(d + i, w, 2 * l) && !d[i + 2 * l] && !d[i + 2 * l + 1]) {
            size_t q = i + 2 * l + 2;
            while (q + 1 < got && !d[q] && !d[q + 1] && q < i + 2 * l + 8) q += 2;
            size_t e = q; while (e + 1 < got && (d[e] || d[e + 1])) e += 2;
            if (!open) { open = 1; if (!bx_g("version", 0, "%s", "")) { bx_free(d); return; } }
            bx_f(v, ro + q, e - q, key[k], "%s", bx_s16(v, ro + q, e - q, 0)); break;
        }
    }
    bx_free(d);
}
static void bx_dis_dos(BxV v) {
    static const char *const f[] = {"last_page_bytes", "pages", "relocations", "header_paragraphs", "min_alloc", "max_alloc", "initial_ss", "initial_sp", "checksum", "initial_ip", "initial_cs", "relocation_table", "overlay_number"};
    if (!bx_g("DOS header", 0, "%s", "")) return;
    bx_f(v, 0, 2, "magic", "MZ"); for (int i = 0; i < 13; i++) bx_num(v, 2 + 2ull * (uint64_t)i, 2, 0, f[i]);
}
static void bx_pe_coffhdr(BxV v, uint64_t o) {
    bx_enum(v, o, 2, 0, "machine", BX_PMACH); bx_num(v, o + 2, 2, 0, "sections"); bx_f(v, o + 4, 4, "timestamp", "0x%08x (%s; may be a hash in reproducible builds)", bx_u32(v, o + 4, 0), bx_date(bx_u32(v, o + 4, 0)));
    bx_hex(v, o + 8, 4, 0, "symbol_table"); bx_num(v, o + 12, 4, 0, "symbols"); bx_num(v, o + 16, 2, 0, "optional_size"); bx_flag(v, o + 18, 2, 0, "characteristics", BX_PCHAR);
}
static void bx_pe_sectab(BxV v, const BxPe *p) {
    if (bx_g("sections", (uint64_t)p->nsec, "%d sections: name, rva, virtual size, file offset, file size, entropy, flags", p->nsec))
        for (int i = 0; i < p->nsec && !bx_full(); i++) { const BxPeSec *s = &p->sec[i]; bx_row(v, s->hdr, 40, "%d %-8s rva 0x%x vsize 0x%x off 0x%x size 0x%x entropy %.2f %s", i + 1, s->name, s->vaddr, s->vsize, s->off, s->size, g_bx.mode == BXM_PRINT ? bx_entropy(v, s->off, s->size > 4u << 20 ? 4u << 20 : s->size) : 0.0, bx_bits(BX_PSFL, s->flags & ~0xF00000u)); }
    for (int i = 0; i < p->nsec; i++) {
        const BxPeSec *s = &p->sec[i]; if (!s->size || (s->flags & 0x80)) continue;
        if (!bx_in(v, s->off, s->size)) bx_warn("section %s (offset 0x%x, 0x%x bytes) passes the end of the file", s->name, s->off, s->size);
        bx_claim(v, s->off, s->size, "section %s", s->name);
        if ((s->flags & 0xA0000000u) == 0xA0000000u) bx_warn("section %s is writable and executable", s->name);
    }
}
static void bx_dis_pe(BxV v) {
    BxPe p; char err[200]; if (!bx_pe_read(v, &p, err, sizeof err)) { bx_l("%s", err); bx_dis_dos(v); return; }
    const uint64_t o = p.opt; const int x = p.bits == 64;
    bx_l("PE%s %s, %s, %s", x ? "32+" : "32", bx_name(BX_PMACH, (uint64_t)p.mach), p.chars & 0x2000 ? "DLL" : "program", bx_name(BX_PSUB, (uint64_t)p.subsys));
    bx_dis_dos(v);
    if (bx_g("PE header", 0, "at 0x%llx", (unsigned long long)(v.base + p.coff - 4))) { bx_f(v, 60, 4, "pe_offset", "0x%llx", (unsigned long long)(p.coff - 4)); bx_f(v, p.coff - 4, 4, "signature", "PE\\0\\0"); bx_pe_coffhdr(v, p.coff); }
    if (p.truncated) bx_warn("sections or tables pass the end of the file (truncated or altered)");
    if (bx_g("optional header", 0, "%s", "")) {
        bx_f(v, o, 2, "magic", "0x%x (%s)", bx_u16(v, o, 0), x ? "PE32+, 64-bit" : "PE32"); bx_f(v, o + 2, 2, "linker", "%u.%u", bx_u8(v, o + 2), bx_u8(v, o + 3));
        bx_num(v, o + 4, 4, 0, "code_size"); bx_num(v, o + 8, 4, 0, "data_size"); bx_num(v, o + 12, 4, 0, "bss_size"); bx_hex(v, o + 16, 4, 0, "entry_rva"); bx_hex(v, o + 20, 4, 0, "code_rva"); if (!x) bx_hex(v, o + 24, 4, 0, "data_rva");
        bx_hex(v, x ? o + 24 : o + 28, x ? 8 : 4, 0, "image_base"); bx_num(v, o + 32, 4, 0, "section_align"); bx_num(v, o + 36, 4, 0, "file_align");
        bx_f(v, o + 40, 4, "os_version", "%u.%u", bx_u16(v, o + 40, 0), bx_u16(v, o + 42, 0)); bx_f(v, o + 44, 4, "image_version", "%u.%u", bx_u16(v, o + 44, 0), bx_u16(v, o + 46, 0)); bx_f(v, o + 48, 4, "subsystem_version", "%u.%u", bx_u16(v, o + 48, 0), bx_u16(v, o + 50, 0)); bx_num(v, o + 52, 4, 0, "win32_version");
        bx_hex(v, o + 56, 4, 0, "image_size"); bx_hex(v, o + 60, 4, 0, "headers_size"); bx_hex(v, o + 64, 4, 0, "checksum"); bx_enum(v, o + 68, 2, 0, "subsystem", BX_PSUB); bx_flag(v, o + 70, 2, 0, "dll_flags", BX_PDLL);
        static const char *const sz[] = {"stack_reserve", "stack_commit", "heap_reserve", "heap_commit"}; const int w = x ? 8 : 4; for (int i = 0; i < 4; i++) bx_hex(v, o + 72 + (uint64_t)(i * w), w, 0, sz[i]);
        bx_num(v, o + 72 + 4 * (uint64_t)w, 4, 0, "loader_flags"); bx_num(v, o + 76 + 4 * (uint64_t)w, 4, 0, "directories");
    }
    const uint64_t dd = o + (x ? 112 : 96); int nd = 0; for (int i = 0; i < p.ndir; i++) nd += p.dir[i].rva != 0;
    if (bx_g("directories", (uint64_t)nd, "%d in use: rva, size", nd)) for (int i = 0; i < p.ndir; i++) if (p.dir[i].rva || g_bx.mode != BXM_PRINT) bx_row(v, dd + 8ull * (uint64_t)i, 8, "%-15s 0x%x, %u bytes", BX_PDIR[i], p.dir[i].rva, p.dir[i].size);
    bx_pe_sectab(v, &p);
    BxPeU u = { v, "", 0 }; bx_pe_imports(v, &p, bx_pe_impcnt, &u);
    if (u.n && bx_g("imports", (uint64_t)u.n, "%d functions", u.n)) bx_pe_imports(v, &p, bx_pe_improw, &u);
    if (p.ndir && p.dir[0].rva) { const uint64_t eo = bx_pe_r2o(&p, p.dir[0].rva, NULL), no = eo == BX_NONE ? BX_NONE : bx_pe_r2o(&p, bx_u32(v, eo + 12, 0), NULL); if (bx_g("exports", eo == BX_NONE ? 0 : bx_u32(v, eo + 20, 0), "from %s: number, name, address", no == BX_NONE ? "?" : bx_sz(v, no))) bx_pe_exports(v, &p, bx_pe_exprow, &u); }
    bx_pe_version(v, &p);
    if (p.ndir > 2 && p.dir[2].rva) { const uint64_t ro = bx_pe_r2o(&p, p.dir[2].rva, NULL); if (ro != BX_NONE && bx_g("resources", 0, "tree at 0x%llx", (unsigned long long)(v.base + ro))) { char path[600] = ""; int bud = 20000; bx_pe_restree(v, &p, bx_sub(v, ro, v.n), 0, 0, path, 0, &bud); } }
    if (p.ndir > 6 && p.dir[6].rva) {
        const uint64_t g = bx_pe_r2o(&p, p.dir[6].rva, NULL); const uint32_t n = p.dir[6].size / 28;
        if (g != BX_NONE && bx_g("debug", n, "%s", "")) for (uint32_t i = 0; i < n && !bx_full(); i++) {
            const uint64_t e = g + 28ull * i; if (!bx_in(v, e, 28)) break;
            const uint32_t t = bx_u32(v, e + 12, 0), sz = bx_u32(v, e + 16, 0), fo = bx_u32(v, e + 24, 0); char pdb[400] = "";
            if (t == 2 && bx_is(v, fo, "RSDS", 4)) snprintf(pdb, sizeof pdb, ": %s, guid %s, age %u", bx_sz(v, (uint64_t)fo + 24), bx_guid(v, (uint64_t)fo + 4, 0), bx_u32(v, (uint64_t)fo + 20, 0));
            bx_row(v, e, 28, "%s, %u bytes at 0x%x%s", bx_name(BX_PDBG, t), sz, fo, pdb); bx_claim(v, fo, sz, "debug %s", bx_name(BX_PDBG, t));
        }
    }
    if (p.ndir > 9 && p.dir[9].rva) { const uint64_t t = bx_pe_r2o(&p, p.dir[9].rva, NULL); const int w = x ? 8 : 4; if (t != BX_NONE && bx_g("TLS", 0, "thread storage; callbacks run before the entry point")) {
        bx_hex(v, t, w, 0, "data_start"); bx_hex(v, t + (uint64_t)w, w, 0, "data_end"); bx_hex(v, t + 2 * (uint64_t)w, w, 0, "index"); const uint64_t cb = bx_hex(v, t + 3 * (uint64_t)w, w, 0, "callbacks");
        uint64_t c = cb > p.base ? bx_pe_r2o(&p, cb - p.base, NULL) : BX_NONE; for (int i = 0; c != BX_NONE && i < 64 && bx_in(v, c, (uint64_t)w); i++, c += (uint64_t)w) { const uint64_t a = bx_uw(v, c, 0, w); if (!a) break; bx_f(v, c, (uint64_t)w, "callback", "0x%llx", (unsigned long long)a); } } }
    if (p.ndir > 14 && p.dir[14].rva) { const uint64_t c = bx_pe_r2o(&p, p.dir[14].rva, NULL); if (c != BX_NONE && bx_g("CLR header", 0, ".NET assembly")) {
        bx_num(v, c, 4, 0, "size"); bx_f(v, c + 4, 4, "runtime", "%u.%u", bx_u16(v, c + 4, 0), bx_u16(v, c + 6, 0)); bx_hex(v, c + 8, 4, 0, "metadata_rva"); bx_num(v, c + 12, 4, 0, "metadata_size"); bx_hex(v, c + 16, 4, 0, "flags"); bx_hex(v, c + 20, 4, 0, "entry_token");
        const uint64_t m = bx_pe_r2o(&p, bx_u32(v, c + 8, 0), NULL); if (m != BX_NONE && bx_is(v, m, "BSJB", 4)) { const uint32_t vl = bx_u32(v, m + 12, 0); bx_f(v, m + 16, vl, "metadata_version", "%s", bx_sn(v, m + 16, vl, 1)); uint64_t s = m + 20ull + vl; const unsigned ns = bx_u16(v, s - 2, 0); for (unsigned i = 0; i < ns && i < 16; i++) { const uint64_t l = bx_slen(v, s + 8, 32); bx_f(v, s, 8 + l + 1, "stream", "%s, %u bytes at +0x%x", bx_sn(v, s + 8, 32, 1), bx_u32(v, s + 4, 0), bx_u32(v, s, 0)); s += 8 + ((l + 4) & ~3ull); } } } }
    uint64_t end = p.overlay;
    if (p.ndir > 4 && p.dir[4].rva && p.dir[4].size) {      /* o certificado usa deslocamento de arquivo, nao RVA */
        const uint64_t c = p.dir[4].rva; if (bx_g("certificate", 0, "signature block, %u bytes at 0x%llx (presence only: the signature is not checked here)", p.dir[4].size, (unsigned long long)c)) {
            if (!bx_in(v, c, 8)) bx_warn("the signature block is outside the file"); else { bx_num(v, c, 4, 0, "length"); bx_hex(v, c + 4, 2, 0, "revision"); bx_f(v, c + 6, 2, "type", "%u%s", bx_u16(v, c + 6, 0), bx_u16(v, c + 6, 0) == 2 ? " (PKCS#7; dissect it with offset and size)" : ""); } }
        bx_claim(v, c, p.dir[4].size, "certificate"); if (c >= end && bx_in(v, c, p.dir[4].size) && c - end < 16) end = c + p.dir[4].size;
    }
    if (end < v.n) if (bx_g("overlay", 0, "%llu bytes after the last section, at 0x%llx", (unsigned long long)(v.n - end), (unsigned long long)(v.base + end))) bx_l("  entropy %.2f, starts with %s", bx_entropy(v, end, v.n - end > 1u << 20 ? 1u << 20 : v.n - end), bx_hexs(v, end, 16));
    if (p.entry) { int in = 0; for (int i = 0; i < p.nsec; i++) if (p.entry >= p.sec[i].vaddr && p.entry - p.sec[i].vaddr < p.sec[i].size) { in = 1; if (!(p.sec[i].flags & 0x20000000)) bx_warn("the entry point is in section %s, which is not executable", p.sec[i].name); } if (!in) bx_warn("the entry point 0x%x is not in any section of the file", p.entry); }
    bx_pe_free(&p);
}
/* objeto COFF (.obj): cabecalho sem MZ */
static void bx_dis_coff(BxV v) {
    BxPe p; memset(&p, 0, sizeof p); p.mach = (int)bx_u16(v, 0, 0); p.symoff = bx_u32(v, 8, 0); p.nsym = bx_u32(v, 12, 0); p.optsize = (int)bx_u16(v, 16, 0); p.secs = 20 + (uint64_t)p.optsize;
    bx_l("COFF object, %s", bx_name(BX_PMACH, (uint64_t)p.mach));
    if (bx_g("header", 0, "%s", "")) bx_pe_coffhdr(v, 0);
    bx_coff_secs(v, &p, (int)bx_u16(v, 2, 0)); bx_pe_sectab(v, &p);
    const uint64_t st = p.symoff + 18ull * p.nsym;
    if (p.symoff && bx_g("symbols", p.nsym, "%u entries: value, section, class, name", p.nsym)) for (uint32_t i = 0; i < p.nsym && !bx_full(); i++) {
        const uint64_t o = p.symoff + 18ull * i; if (!bx_in(v, o, 18)) break;
        const unsigned aux = bx_u8(v, o + 17); const char *n = bx_u32(v, o, 0) ? bx_sn(v, o, 8, 1) : bx_sz(v, st + bx_u32(v, o + 4, 0));
        bx_row(v, o, 18ull * (1 + aux), "0x%x section %d class %u %s", bx_u32(v, o + 8, 0), (int)(int16_t)bx_u16(v, o + 12, 0), bx_u8(v, o + 16), n); i += aux;
    }
    if (p.symoff) bx_claim(v, st, bx_u32(v, st, 0), "string table");
    bx_pe_free(&p);
}
