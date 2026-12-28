/* ---------- forensic/elf.c: ELF (executaveis, bibliotecas, objetos e despejos de processo do Unix) ----------
 * Leitor estruturado (bx_elf_read, bx_elf_syms, bx_elf_dyn, bx_elf_v2o), usado tambem por outros modulos, e o dissecador. */
typedef struct { char name[64]; uint32_t type, link, info; uint64_t flags, addr, off, size, entsize, align; } BxSec;
typedef struct { uint32_t type, flags; uint64_t off, vaddr, paddr, filesz, memsz, align; } BxSeg;
typedef struct {
    int bits, be, osabi, type, mach; uint32_t flags;
    uint64_t entry, phoff, shoff; int ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
    BxSec *sec; BxSeg *seg;                 /* shnum e phnum entradas (ja cortados ao que cabe no arquivo) */
    int truncated;                          /* o cabecalho promete mais tabelas do que o arquivo tem */
} BxElf;
typedef struct { char name[256]; uint64_t value, size; int bind, type, vis; uint32_t shndx; uint64_t off; } BxSym;      /* off: onde o simbolo esta no arquivo */
#define BX_MAXTAB 65536

static void bx_elf_free(BxElf *e) { bx_free(e->sec); bx_free(e->seg); e->sec = NULL; e->seg = NULL; e->shnum = e->phnum = 0; }
/* 1 = leu; 0 = nao e ELF ou o cabecalho nao cabe (err diz qual). Tabelas estragadas nao sao erro: ficam vazias ou cortadas */
static int bx_elf_read(BxV v, BxElf *e, char *err, size_t cap) {
    memset(e, 0, sizeof *e);
    if (!bx_is(v, 0, "\177ELF", 4)) { snprintf(err, cap, "not an ELF file"); return 0; }
    const int cl = (int)bx_u8(v, 4), da = (int)bx_u8(v, 5);
    if ((cl != 1 && cl != 2) || (da != 1 && da != 2)) { snprintf(err, cap, "ELF header with an invalid class (%d) or byte order (%d)", cl, da); return 0; }
    e->bits = cl * 32; e->be = da == 2; e->osabi = (int)bx_u8(v, 7);
    const int b = e->be, w = cl * 4, x = cl == 2;
    if (!bx_in(v, 0, x ? 64 : 52)) { snprintf(err, cap, "ELF header cut short"); return 0; }
    e->type = (int)bx_u16(v, 16, b); e->mach = (int)bx_u16(v, 18, b);
    e->entry = bx_uw(v, 24, b, w); e->phoff = bx_uw(v, 24 + (uint64_t)w, b, w); e->shoff = bx_uw(v, 24 + 2 * (uint64_t)w, b, w);
    const uint64_t q = 24 + 3 * (uint64_t)w;
    e->flags = bx_u32(v, q, b); e->ehsize = (int)bx_u16(v, q + 4, b); e->phentsize = (int)bx_u16(v, q + 6, b); uint64_t pn = bx_u16(v, q + 8, b);
    e->shentsize = (int)bx_u16(v, q + 10, b); uint64_t sn = bx_u16(v, q + 12, b); e->shstrndx = (int)bx_u16(v, q + 14, b);
    const int sw = x ? 64 : 40, pw = x ? 56 : 32;
    if (e->shoff && e->shentsize >= sw && bx_in(v, e->shoff, (uint64_t)sw)) {      /* numeros grandes moram na secao 0 */
        if (!sn) sn = bx_uw(v, e->shoff + (x ? 32 : 20), b, w);
        if (pn == 0xFFFF) pn = bx_u32(v, e->shoff + (x ? 44 : 28), b);
        if (e->shstrndx == 0xFFFF) { const uint32_t s = bx_u32(v, e->shoff + (x ? 40 : 24), b); e->shstrndx = s < BX_MAXTAB ? (int)s : 0; }
        const uint64_t fit = (v.n - e->shoff) / (uint64_t)e->shentsize;
        if (sn > fit) { sn = fit; e->truncated = 1; }
        if (sn > BX_MAXTAB) { sn = BX_MAXTAB; e->truncated = 1; }
        e->sec = (BxSec *)bx_alloc((size_t)sn * sizeof *e->sec); if (!e->sec) sn = 0;
        e->shnum = (int)sn;
    } else if (sn || e->shoff) e->truncated = 1;
    if (pn && e->phentsize >= pw && e->phoff <= v.n) {
        const uint64_t fit = (v.n - e->phoff) / (uint64_t)e->phentsize;
        if (pn > fit) { pn = fit; e->truncated = 1; }
        if (pn > BX_MAXTAB) { pn = BX_MAXTAB; e->truncated = 1; }
        e->seg = (BxSeg *)bx_alloc((size_t)pn * sizeof *e->seg); if (!e->seg) pn = 0;
        e->phnum = (int)pn;
    } else if (pn) e->truncated = 1;
    for (int i = 0; i < e->phnum; i++) {
        const uint64_t o = e->phoff + (uint64_t)i * (uint64_t)e->phentsize; BxSeg *s = &e->seg[i]; bx_tick();
        s->type = bx_u32(v, o, b);
        if (x) { s->flags = bx_u32(v, o + 4, b); s->off = bx_u64(v, o + 8, b); s->vaddr = bx_u64(v, o + 16, b); s->paddr = bx_u64(v, o + 24, b); s->filesz = bx_u64(v, o + 32, b); s->memsz = bx_u64(v, o + 40, b); s->align = bx_u64(v, o + 48, b); }
        else { s->off = bx_u32(v, o + 4, b); s->vaddr = bx_u32(v, o + 8, b); s->paddr = bx_u32(v, o + 12, b); s->filesz = bx_u32(v, o + 16, b); s->memsz = bx_u32(v, o + 20, b); s->flags = bx_u32(v, o + 24, b); s->align = bx_u32(v, o + 28, b); }
    }
    for (int i = 0; i < e->shnum; i++) {
        const uint64_t o = e->shoff + (uint64_t)i * (uint64_t)e->shentsize; BxSec *s = &e->sec[i]; bx_tick();
        s->type = bx_u32(v, o + 4, b); const uint64_t p = o + 8;
        s->flags = bx_uw(v, p, b, w); s->addr = bx_uw(v, p + (uint64_t)w, b, w); s->off = bx_uw(v, p + 2 * (uint64_t)w, b, w); s->size = bx_uw(v, p + 3 * (uint64_t)w, b, w);
        s->link = bx_u32(v, p + 4 * (uint64_t)w, b); s->info = bx_u32(v, p + 4 * (uint64_t)w + 4, b);
        s->align = bx_uw(v, p + 4 * (uint64_t)w + 8, b, w); s->entsize = bx_uw(v, p + 5 * (uint64_t)w + 8, b, w);
    }
    if (e->shstrndx > 0 && e->shstrndx < e->shnum) {
        const BxV st = bx_sub(v, e->sec[e->shstrndx].off, e->sec[e->shstrndx].size);
        for (int i = 0; i < e->shnum; i++) snprintf(e->sec[i].name, sizeof e->sec[i].name, "%s", bx_sz(st, bx_u32(v, e->shoff + (uint64_t)i * (uint64_t)e->shentsize, b)));
    }
    return 1;
}
/* endereco virtual -> deslocamento no arquivo (BX_NONE se nao esta no arquivo). *left = bytes ate o fim do trecho mapeado */
static uint64_t bx_elf_v2o(const BxElf *e, uint64_t va, uint64_t *left) {
    for (int i = 0; i < e->phnum; i++) { const BxSeg *s = &e->seg[i]; if (s->type == 1 && va >= s->vaddr && va - s->vaddr < s->filesz) { if (left) *left = s->filesz - (va - s->vaddr); return s->off + (va - s->vaddr); } }
    if (!e->phnum) for (int i = 0; i < e->shnum; i++) { const BxSec *s = &e->sec[i]; if ((s->flags & 2) && s->type != 8 && va >= s->addr && va - s->addr < s->size) { if (left) *left = s->size - (va - s->addr); return s->off + (va - s->addr); } }
    return BX_NONE;
}
static uint64_t bx_elf_o2v(const BxElf *e, uint64_t off) {
    for (int i = 0; i < e->phnum; i++) { const BxSeg *s = &e->seg[i]; if (s->type == 1 && off >= s->off && off - s->off < s->filesz) return s->vaddr + (off - s->off); }
    return BX_NONE;
}
static const BxSec *bx_elf_sec(const BxElf *e, const char *name) { for (int i = 0; i < e->shnum; i++) if (!strcmp(e->sec[i].name, name)) return &e->sec[i]; return NULL; }
/* tabela dinamica: chama f(u, tag, valor, deslocamento) para cada entrada ate DT_NULL; f devolve 0 para parar */
static uint64_t bx_elf_dynoff(const BxElf *e, uint64_t *size) {
    for (int i = 0; i < e->phnum; i++) if (e->seg[i].type == 2) { *size = e->seg[i].filesz; return e->seg[i].off; }
    for (int i = 0; i < e->shnum; i++) if (e->sec[i].type == 6) { *size = e->sec[i].size; return e->sec[i].off; }
    *size = 0; return BX_NONE;
}
static void bx_elf_dyn(BxV v, const BxElf *e, int (*f)(void *u, int64_t tag, uint64_t val, uint64_t off), void *u) {
    uint64_t sz, o = bx_elf_dynoff(e, &sz); const uint64_t w = (uint64_t)e->bits / 8;
    if (o == BX_NONE) return;
    for (uint64_t i = 0; i + 2 * w <= sz && bx_in(v, o + i, 2 * w); i += 2 * w) {
        bx_tick(); const uint64_t t = bx_uw(v, o + i, e->be, (int)w);
        if (!f(u, w == 4 ? (int32_t)t : (int64_t)t, bx_uw(v, o + i + w, e->be, (int)w), o + i) || !t) break;
    }
}
/* simbolos da tabela dada (indice de uma secao SHT_SYMTAB ou SHT_DYNSYM) */
static void bx_elf_symtab(BxV v, const BxElf *e, int si, int (*f)(void *u, const BxSym *s), void *u) {
    const BxSec *t = &e->sec[si]; const uint64_t ent = e->bits == 64 ? 24 : 16; const int b = e->be;
    const BxV st = t->link < (uint32_t)e->shnum ? bx_sub(v, e->sec[t->link].off, e->sec[t->link].size) : bx_sub(v, 0, 0);
    for (uint64_t i = 0; i + ent <= t->size && bx_in(v, t->off + i, ent); i += ent) {
        BxSym s; const uint64_t o = t->off + i; bx_tick(); s.off = o;
        unsigned inf, oth;
        if (e->bits == 64) { inf = bx_u8(v, o + 4); oth = bx_u8(v, o + 5); s.shndx = bx_u16(v, o + 6, b); s.value = bx_u64(v, o + 8, b); s.size = bx_u64(v, o + 16, b); }
        else { s.value = bx_u32(v, o + 4, b); s.size = bx_u32(v, o + 8, b); inf = bx_u8(v, o + 12); oth = bx_u8(v, o + 13); s.shndx = bx_u16(v, o + 14, b); }
        s.bind = (int)(inf >> 4); s.type = (int)(inf & 15); s.vis = (int)(oth & 3);
        snprintf(s.name, sizeof s.name, "%s", bx_sz(st, bx_u32(v, o, b)));
        if (!f(u, &s)) return;
    }
}
/* dynamic: so os simbolos de ligacao dinamica (importados e exportados); senao a tabela completa, se o arquivo ainda a tem */
static void bx_elf_syms(BxV v, const BxElf *e, int dynamic, int (*f)(void *u, const BxSym *s), void *u) {
    for (int i = 0; i < e->shnum; i++) if (e->sec[i].type == (dynamic ? 11u : 2u)) bx_elf_symtab(v, e, i, f, u);
}

static const BxN BX_ETYPE[] = {{0,"none"},{1,"relocatable object"},{2,"executable, fixed address"},{3,"shared object or position-independent executable"},{4,"core dump"},{0,NULL}};
static const BxN BX_EMACH[] = {{2,"SPARC"},{3,"x86"},{4,"m68k"},{8,"MIPS"},{20,"PowerPC"},{21,"PowerPC64"},{22,"S390"},{40,"ARM"},{42,"SuperH"},{43,"SPARC V9"},{50,"IA-64"},{62,"x86-64"},{83,"AVR"},{94,"Xtensa"},{183,"AArch64"},{190,"CUDA"},{224,"AMD GPU"},{243,"RISC-V"},{247,"BPF"},{258,"LoongArch"},{0,NULL}};
static const BxN BX_OSABI[] = {{0,"System V"},{1,"HP-UX"},{2,"NetBSD"},{3,"GNU/Linux"},{6,"Solaris"},{9,"FreeBSD"},{12,"OpenBSD"},{64,"ARM EABI"},{97,"ARM"},{255,"standalone"},{0,NULL}};
static const BxN BX_PTYPE[] = {{0,"NULL"},{1,"LOAD"},{2,"DYNAMIC"},{3,"INTERP"},{4,"NOTE"},{5,"SHLIB"},{6,"PHDR"},{7,"TLS"},{0x6474e550,"GNU_EH_FRAME"},{0x6474e551,"GNU_STACK"},{0x6474e552,"GNU_RELRO"},{0x6474e553,"GNU_PROPERTY"},{0x6474e554,"GNU_SFRAME"},{0x70000000,"ARCH_0"},{0x70000001,"ARM_EXIDX"},{0x70000003,"RISCV_ATTRIBUTES"},{0,NULL}};
static const BxN BX_STYPE[] = {{0,"NULL"},{1,"PROGBITS"},{2,"SYMTAB"},{3,"STRTAB"},{4,"RELA"},{5,"HASH"},{6,"DYNAMIC"},{7,"NOTE"},{8,"NOBITS"},{9,"REL"},{10,"SHLIB"},{11,"DYNSYM"},{14,"INIT_ARRAY"},{15,"FINI_ARRAY"},{16,"PREINIT_ARRAY"},{17,"GROUP"},{18,"SYMTAB_SHNDX"},{19,"RELR"},{0x6ffffff5,"GNU_ATTRIBUTES"},{0x6ffffff6,"GNU_HASH"},{0x6ffffffd,"GNU_verdef"},{0x6ffffffe,"GNU_verneed"},{0x6fffffff,"GNU_versym"},{0x70000001,"ARCH_UNWIND"},{0x70000003,"ARCH_ATTRIBUTES"},{0,NULL}};
static const BxN BX_SFLAG[] = {{1,"write"},{2,"alloc"},{4,"exec"},{0x10,"merge"},{0x20,"strings"},{0x40,"info-link"},{0x80,"link-order"},{0x200,"group"},{0x400,"tls"},{0x800,"compressed"},{0x200000,"retain"},{0x80000000,"exclude"},{0,NULL}};
static const BxN BX_DT[] = {{0,"NULL"},{1,"NEEDED"},{2,"PLTRELSZ"},{3,"PLTGOT"},{4,"HASH"},{5,"STRTAB"},{6,"SYMTAB"},{7,"RELA"},{8,"RELASZ"},{9,"RELAENT"},{10,"STRSZ"},{11,"SYMENT"},{12,"INIT"},{13,"FINI"},{14,"SONAME"},{15,"RPATH"},{16,"SYMBOLIC"},{17,"REL"},{18,"RELSZ"},{19,"RELENT"},{20,"PLTREL"},{21,"DEBUG"},{22,"TEXTREL"},{23,"JMPREL"},{24,"BIND_NOW"},{25,"INIT_ARRAY"},{26,"FINI_ARRAY"},{27,"INIT_ARRAYSZ"},{28,"FINI_ARRAYSZ"},{29,"RUNPATH"},{30,"FLAGS"},{32,"PREINIT_ARRAY"},{33,"PREINIT_ARRAYSZ"},{35,"RELRSZ"},{36,"RELR"},{37,"RELRENT"},{0x6ffffef5,"GNU_HASH"},{0x6ffffff0,"VERSYM"},{0x6ffffff9,"RELACOUNT"},{0x6ffffffa,"RELCOUNT"},{0x6ffffffb,"FLAGS_1"},{0x6ffffffc,"VERDEF"},{0x6ffffffd,"VERDEFNUM"},{0x6ffffffe,"VERNEED"},{0x6fffffff,"VERNEEDNUM"},{0,NULL}};
static const BxN BX_DF[] = {{1,"ORIGIN"},{2,"SYMBOLIC"},{4,"TEXTREL"},{8,"BIND_NOW"},{16,"STATIC_TLS"},{0,NULL}};
static const BxN BX_DF1[] = {{1,"NOW"},{2,"GLOBAL"},{8,"NODELETE"},{0x20,"INITFIRST"},{0x40,"NOOPEN"},{0x80,"ORIGIN"},{0x8000000,"PIE"},{0,NULL}};
static const BxN BX_STT[] = {{0,"notype"},{1,"object"},{2,"func"},{3,"section"},{4,"file"},{5,"common"},{6,"tls"},{10,"ifunc"},{0,NULL}};
static const BxN BX_STB[] = {{0,"local"},{1,"global"},{2,"weak"},{10,"unique"},{0,NULL}};
static const BxN BX_NCORE[] = {{1,"PRSTATUS (registers of a thread)"},{2,"PRFPREG"},{3,"PRPSINFO (process)"},{4,"TASKSTRUCT"},{6,"AUXV"},{0x53494749,"SIGINFO"},{0x46494c45,"FILE (mapped files)"},{0x200,"386_TLS"},{0x202,"X86_XSTATE"},{0x400,"ARM_VFP"},{0x401,"ARM_TLS"},{0,NULL}};
static const BxN BX_NGNU[] = {{1,"ABI_TAG"},{2,"HWCAP"},{3,"BUILD_ID"},{4,"GOLD_VERSION"},{5,"PROPERTY"},{0,NULL}};
static const BxN BX_R64[] = {{0,"NONE"},{1,"64"},{2,"PC32"},{3,"GOT32"},{4,"PLT32"},{5,"COPY"},{6,"GLOB_DAT"},{7,"JUMP_SLOT"},{8,"RELATIVE"},{9,"GOTPCREL"},{10,"32"},{11,"32S"},{16,"DTPMOD64"},{17,"DTPOFF64"},{18,"TPOFF64"},{24,"PC64"},{37,"IRELATIVE"},{41,"GOTPCRELX"},{42,"REX_GOTPCRELX"},{0,NULL}};
static const BxN BX_RA64[] = {{0,"NONE"},{257,"ABS64"},{258,"ABS32"},{261,"PREL32"},{274,"LDST8_LO12"},{275,"ADR_PREL_PG_HI21"},{277,"ADD_ABS_LO12_NC"},{282,"JUMP26"},{283,"CALL26"},{286,"LDST64_LO12"},{311,"ADR_GOT_PAGE"},{312,"LD64_GOT_LO12"},{1024,"COPY"},{1025,"GLOB_DAT"},{1026,"JUMP_SLOT"},{1027,"RELATIVE"},{1030,"TLS_TPREL"},{1031,"TLSDESC"},{1032,"IRELATIVE"},{0,NULL}};

static int bx_elf_symrow(void *u, const BxSym *s) {
    const BxElf *e = ((const BxElf **)u)[0]; const BxV *v = ((const BxV **)u)[1];
    const char *sec = s->shndx == 0 ? "UNDEF" : s->shndx == 0xFFF1 ? "ABS" : s->shndx == 0xFFF2 ? "COMMON" : s->shndx < (uint32_t)e->shnum ? e->sec[s->shndx].name : "?";
    return bx_row(*v, s->off, e->bits == 64 ? 24 : 16, "%016llx %6llu %-7s %-6s %-14s %s", (unsigned long long)s->value, (unsigned long long)s->size, bx_name(BX_STT, (uint64_t)s->type), bx_name(BX_STB, (uint64_t)s->bind), sec, s->name);
}
static void bx_elf_notes(BxV v, const BxElf *e, uint64_t off, uint64_t size, uint64_t al, const char *where) {
    const int b = e->be; const uint64_t w = (uint64_t)e->bits / 8; if (al != 8) al = 4;
    if (!bx_g(e->type == 4 ? "core notes" : "notes", 0, "%s", where)) return;
    for (uint64_t p = 0; p + 12 <= size && bx_in(v, off + p, 12) && !bx_full();) {
        const uint64_t o = off + p, nn = bx_u32(v, o, b), dn = bx_u32(v, o + 4, b); const uint32_t t = bx_u32(v, o + 8, b);
        const uint64_t d = o + 12 + ((nn + 3) & ~3ull), next = ((p + 12 + ((nn + 3) & ~3ull) + dn) + al - 1) & ~(al - 1);
        if (!bx_in(v, d, dn)) { bx_warn("note at 0x%llx says %llu bytes and passes the end", (unsigned long long)(v.base + o), (unsigned long long)dn); break; }
        const char *who = bx_sn(v, o + 12, nn, 1), *what = !strcmp(who, "GNU") ? bx_name(BX_NGNU, t) : !strcmp(who, "CORE") || !strcmp(who, "LINUX") ? bx_name(BX_NCORE, t) : "";
        char x[600] = "";
        if (!strcmp(who, "GNU") && t == 3) snprintf(x, sizeof x, ": %s", bx_hexs(v, d, dn));
        else if (!strcmp(who, "GNU") && t == 1 && dn >= 16) snprintf(x, sizeof x, ": %s, kernel %u.%u.%u or newer", bx_u32(v, d, b) == 0 ? "Linux" : "other system", bx_u32(v, d + 4, b), bx_u32(v, d + 8, b), bx_u32(v, d + 12, b));
        else if (!strcmp(who, "CORE") && t == 3 && w == 8 && dn >= 136) snprintf(x, sizeof x, ": pid %u, ppid %u, uid %u, program \"%s\", command \"%s\"", bx_u32(v, d + 24, b), bx_u32(v, d + 28, b), bx_u32(v, d + 16, b), bx_sn(v, d + 40, 16, 1), bx_sn(v, d + 56, 80, 1));
        else if (!strcmp(who, "CORE") && t == 1 && dn >= 112 + 27 * 8 && e->mach == 62) snprintf(x, sizeof x, ": thread %u, signal %u, rip=0x%llx rsp=0x%llx rbp=0x%llx rax=0x%llx", bx_u32(v, d + 32, b), bx_u16(v, d + 12, b), (unsigned long long)bx_u64(v, d + 112 + 16 * 8, b), (unsigned long long)bx_u64(v, d + 112 + 19 * 8, b), (unsigned long long)bx_u64(v, d + 112 + 4 * 8, b), (unsigned long long)bx_u64(v, d + 112 + 10 * 8, b));
        else if (!strcmp(who, "CORE") && t == 0x53494749 && dn >= 24) snprintf(x, sizeof x, ": signal %u, code %d, address 0x%llx", bx_u32(v, d, b), (int)bx_u32(v, d + 8, b), (unsigned long long)bx_u64(v, d + 16, b));
        else if (!strcmp(who, "stapsdt") && dn > 24) snprintf(x, sizeof x, ": probe %s", bx_sz(v, d + 3 * w));
        else if (dn && dn <= 64) snprintf(x, sizeof x, ": %s", bx_hexs(v, d, dn));
        if (!bx_row(v, o, 12 + ((nn + 3) & ~3ull) + dn, "%s type 0x%x %s, %llu bytes%s", who, t, what, (unsigned long long)dn, x)) break;
        if (!strcmp(who, "CORE") && t == 0x46494c45 && dn >= 2 * w) {      /* contagem, tamanho da pagina, trincas (inicio, fim, pagina), nomes */
            const uint64_t n = bx_uw(v, d, b, (int)w), pg = bx_uw(v, d + w, b, (int)w); uint64_t s = d + 2 * w;
            if (n < dn / (3 * w)) { uint64_t nm = s + n * 3 * w; for (uint64_t i = 0; i < n && nm < d + dn && !bx_full(); i++, s += 3 * w) { bx_row(v, s, 3 * w, "  %016llx-%016llx file offset 0x%llx %s", (unsigned long long)bx_uw(v, s, b, (int)w), (unsigned long long)bx_uw(v, s + w, b, (int)w), (unsigned long long)(bx_uw(v, s + 2 * w, b, (int)w) * pg), bx_sz(v, nm)); nm += bx_slen(v, nm, d + dn - nm) + 1; } }
        }
        if (next <= p) break;
        p = next;
    }
}
typedef struct { BxV v, str; const BxElf *e; int now, relro, needed; } BxDynU;
static int bx_elf_dynstr(void *u, int64_t tag, uint64_t val, uint64_t off) { BxDynU *d = (BxDynU *)u; (void)off; uint64_t left; if (tag == 5) { const uint64_t o = bx_elf_v2o(d->e, val, &left); if (o != BX_NONE) d->str = bx_sub(d->v, o, left); } if ((tag == 24) || (tag == 30 && (val & 8)) || (tag == 0x6ffffffb && (val & 1))) d->now = 1; return 1; }
static int bx_elf_dynrow(void *u, int64_t tag, uint64_t val, uint64_t off) {
    BxDynU *d = (BxDynU *)u; const char *n = bx_name(BX_DT, (uint64_t)tag); const uint64_t w = (uint64_t)d->e->bits / 4;
    if (tag == 1 || tag == 14 || tag == 15 || tag == 29) return bx_row(d->v, off, w, "%-12s %s", n, bx_sz(d->str, val));
    if (tag == 30) return bx_row(d->v, off, w, "%-12s %s", n, bx_bits(BX_DF, val));
    if (tag == 0x6ffffffb) return bx_row(d->v, off, w, "%-12s %s", n, bx_bits(BX_DF1, val));
    return bx_row(d->v, off, w, "%-12s 0x%llx%s", n, (unsigned long long)val, strcmp(n, "unknown") ? "" : " (tag not in the table)");
}
static void bx_dis_elf(BxV v) {
    BxElf e; char err[200]; if (!bx_elf_read(v, &e, err, sizeof err)) { bx_l("%s", err); return; }
    const int b = e.be, w = e.bits / 8, x = w == 8; uint64_t q = 24;
    bx_l("ELF %d-bit %s-endian, %s, %s", e.bits, b ? "big" : "little", bx_name(BX_EMACH, (uint64_t)e.mach), bx_name(BX_ETYPE, (uint64_t)e.type));
    BxDynU d = { v, bx_sub(v, 0, 0), &e, 0, 0, 0 }; uint64_t dsz; const uint64_t doff = bx_elf_dynoff(&e, &dsz);
    if (doff != BX_NONE) bx_elf_dyn(v, &e, bx_elf_dynstr, &d);
    int stack = -1, relro = 0, rwx = 0, hassym = 0;
    for (int i = 0; i < e.phnum; i++) { const BxSeg *s = &e.seg[i]; if (s->type == 0x6474e551) stack = (int)(s->flags & 1); if (s->type == 0x6474e552) relro = 1; if (s->type == 1 && (s->flags & 3) == 3) rwx = 1; }
    for (int i = 0; i < e.shnum; i++) if (e.sec[i].type == 2) hassym = 1;
    if (e.type == 2 || e.type == 3) if (bx_g("protections", 0, "%s", "")) {
        bx_l("  position independent: %s; non-executable stack: %s; RELRO: %s; writable and executable segment: %s; symbols: %s", e.type == 3 ? "yes" : "no", stack < 0 ? "not declared" : stack ? "NO" : "yes", !relro ? "no" : d.now ? "full" : "partial", rwx ? "YES" : "no", hassym ? "present" : "stripped");
    }
    if (bx_g("header", 0, "%s", "")) {
        bx_f(v, 0, 4, "magic", "7f 45 4c 46"); bx_f(v, 4, 1, "class", "%u (%d-bit)", bx_u8(v, 4), e.bits); bx_f(v, 5, 1, "data", "%u (%s)", bx_u8(v, 5), b ? "big-endian" : "little-endian");
        bx_num(v, 6, 1, 0, "ident_version"); bx_enum(v, 7, 1, 0, "osabi", BX_OSABI); bx_num(v, 8, 1, 0, "abi_version"); bx_f(v, 9, 7, "padding", "%s", bx_hexs(v, 9, 7));
        bx_enum(v, 16, 2, b, "type", BX_ETYPE); bx_enum(v, 18, 2, b, "machine", BX_EMACH); bx_num(v, 20, 4, b, "version");
        bx_hex(v, q, w, b, "entry"); q += (uint64_t)w; bx_num(v, q, w, b, "phoff"); q += (uint64_t)w; bx_num(v, q, w, b, "shoff"); q += (uint64_t)w; bx_hex(v, q, 4, b, "flags"); q += 4;
        static const char *const h[] = {"ehsize", "phentsize", "phnum", "shentsize", "shnum", "shstrndx"}; for (int i = 0; i < 6; i++, q += 2) bx_num(v, q, 2, b, h[i]);
    }
    if (e.truncated) bx_warn("the header promises tables that do not fit in the file (truncated or altered)");
    uint64_t end = q;
    if (e.phnum && bx_g("segments", (uint64_t)e.phnum, "%d program headers at 0x%llx: type, flags, file offset, address, file size, memory size", e.phnum, (unsigned long long)(v.base + e.phoff)))
        for (int i = 0; i < e.phnum; i++) { const BxSeg *s = &e.seg[i]; bx_row(v, e.phoff + (uint64_t)i * (uint64_t)e.phentsize, (uint64_t)e.phentsize, "%2d %-13s %c%c%c off 0x%llx va 0x%llx filesz 0x%llx memsz 0x%llx align 0x%llx", i, bx_name(BX_PTYPE, s->type), s->flags & 4 ? 'r' : '-', s->flags & 2 ? 'w' : '-', s->flags & 1 ? 'x' : '-', (unsigned long long)s->off, (unsigned long long)s->vaddr, (unsigned long long)s->filesz, (unsigned long long)s->memsz, (unsigned long long)s->align); }
    for (int i = 0; i < e.phnum; i++) {
        const BxSeg *s = &e.seg[i];
        if (s->filesz && !bx_in(v, s->off, s->filesz)) bx_warn("segment %d (offset 0x%llx, 0x%llx bytes) passes the end of the file", i, (unsigned long long)s->off, (unsigned long long)s->filesz);
        else if (s->off + s->filesz > end) end = s->off + s->filesz;
        if (s->type == 1 || !e.shnum) bx_claim(v, s->off, s->filesz, "segment %d %s %c%c%c", i, bx_name(BX_PTYPE, s->type), s->flags & 4 ? 'r' : '-', s->flags & 2 ? 'w' : '-', s->flags & 1 ? 'x' : '-');
    }
    if (e.shnum && bx_g("sections", (uint64_t)e.shnum, "%d section headers at 0x%llx: name, type, address, offset, size, flags", e.shnum, (unsigned long long)(v.base + e.shoff)))
        for (int i = 0; i < e.shnum; i++) { const BxSec *s = &e.sec[i]; bx_row(v, e.shoff + (uint64_t)i * (uint64_t)e.shentsize, (uint64_t)e.shentsize, "%2d %-20s %-10s va 0x%llx off 0x%llx size 0x%llx %s", i, s->name, bx_name(BX_STYPE, s->type), (unsigned long long)s->addr, (unsigned long long)s->off, (unsigned long long)s->size, s->flags ? bx_bits(BX_SFLAG, s->flags) : ""); }
    for (int i = 0; i < e.shnum; i++) if (e.sec[i].type != 8 && e.sec[i].size) {
        if (!bx_in(v, e.sec[i].off, e.sec[i].size)) bx_warn("section %d %s (offset 0x%llx, 0x%llx bytes) passes the end of the file", i, e.sec[i].name, (unsigned long long)e.sec[i].off, (unsigned long long)e.sec[i].size);
        else { bx_claim(v, e.sec[i].off, e.sec[i].size, "section %s", e.sec[i].name); if (e.sec[i].off + e.sec[i].size > end) end = e.sec[i].off + e.sec[i].size; }
    }
    for (int i = 0; i < e.phnum; i++) if (e.seg[i].type == 3 && bx_g("interpreter", 0, "%s", "")) bx_f(v, e.seg[i].off, e.seg[i].filesz, "path", "%s", bx_sn(v, e.seg[i].off, e.seg[i].filesz, 1));
    if (doff != BX_NONE) { if (bx_g("dynamic", 0, "linking information at 0x%llx", (unsigned long long)(v.base + doff))) bx_elf_dyn(v, &e, bx_elf_dynrow, &d); }
    int hn = 0; for (int i = 0; i < e.shnum; i++) if (e.sec[i].type == 7) { hn = 1; bx_elf_notes(v, &e, e.sec[i].off, e.sec[i].size, e.sec[i].align, e.sec[i].name); }
    if (!hn) for (int i = 0; i < e.phnum; i++) if (e.seg[i].type == 4) bx_elf_notes(v, &e, e.seg[i].off, e.seg[i].filesz, e.seg[i].align, "segment");
    const BxSec *cm = bx_elf_sec(&e, ".comment");
    if (cm && bx_g("comment", 0, "compiler")) for (uint64_t p = 0; p < cm->size && bx_in(v, cm->off + p, 1) && !bx_full();) { const uint64_t l = bx_slen(v, cm->off + p, cm->size - p); if (l) bx_row(v, cm->off + p, l + 1, "%s", bx_sn(v, cm->off + p, l, 0)); p += l + 1; }
    const void *su[2] = { &e, &v };
    for (int i = 0; i < e.shnum; i++) if (e.sec[i].type == 2 || e.sec[i].type == 11) {
        const uint64_t n = e.sec[i].size / (x ? 24 : 16);
        if (bx_g(e.sec[i].type == 2 ? "symbols" : "dynamic symbols", n, "%s, %llu entries: value, size, type, binding, section, name", e.sec[i].name, (unsigned long long)n)) bx_elf_symtab(v, &e, i, bx_elf_symrow, su);
    }
    for (int i = 0; i < e.shnum; i++) if (e.sec[i].type == 4 || e.sec[i].type == 9) {
        const BxSec *s = &e.sec[i]; const int ra = s->type == 4; const uint64_t ent = (uint64_t)w * (ra ? 3 : 2), n = s->size / ent;
        if (!bx_g("relocations", n, "%s, %llu entries: place, type, symbol, addend", s->name, (unsigned long long)n)) continue;
        const BxSec *st = s->link < (uint32_t)e.shnum ? &e.sec[s->link] : NULL; const BxSec *ss = st && st->link < (uint32_t)e.shnum ? &e.sec[st->link] : NULL;
        for (uint64_t k = 0; k < n && !bx_full(); k++) {
            const uint64_t o = s->off + k * ent; if (!bx_in(v, o, ent)) break;
            const uint64_t inf = bx_uw(v, o + (uint64_t)w, b, w), sy = x ? inf >> 32 : inf >> 8, ty = x ? inf & 0xFFFFFFFFu : inf & 255;
            const char *nm = ""; if (st && ss && sy) { const uint64_t so = st->off + sy * (x ? 24 : 16); nm = bx_in(v, so, 16) ? bx_sz(bx_sub(v, ss->off, ss->size), bx_u32(v, so, b)) : "(bad symbol)"; }
            char tn[40]; snprintf(tn, sizeof tn, "%s", e.mach == 62 ? bx_name(BX_R64, ty) : e.mach == 183 ? bx_name(BX_RA64, ty) : "unknown"); if (!strcmp(tn, "unknown")) snprintf(tn, sizeof tn, "type %llu", (unsigned long long)ty);
            if (!bx_row(v, o, ent, "0x%llx %s %s%s0x%llx", (unsigned long long)bx_uw(v, o, b, w), tn, nm, *nm ? " + " : "addend ", (unsigned long long)(ra ? bx_uw(v, o + 2 * (uint64_t)w, b, w) : 0))) break;
        }
    }
    if (e.shnum) { const uint64_t t = e.shoff + (uint64_t)e.shnum * (uint64_t)e.shentsize; if (t > end) end = t; }
    if (end < v.n) { if (bx_g("overlay", 0, "%llu bytes after the last structure, at 0x%llx", (unsigned long long)(v.n - end), (unsigned long long)(v.base + end))) bx_l("  entropy %.2f, starts with %s", bx_entropy(v, end, v.n - end > 1u << 20 ? 1u << 20 : v.n - end), bx_hexs(v, end, 16)); }
    bx_elf_free(&e);
}
