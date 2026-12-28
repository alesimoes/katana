/* ---------- forensic/disasm.c: acao disasm (ELF, PE ou bytes crus; simbolos, enderecos, listagem paginada) ----------
 * Argumentos: arch (x86-64, x86, x86-16, arm64; obrigatorio em bytes crus), symbol (nome de funcao), addr (endereco virtual),
 * offset (deslocamento no arquivo ou no recipiente), size (bytes). Sem nenhum, comeca na entrada do programa ou em .text. */
typedef struct { uint64_t addr, size, off; const char *name; } BxDsym;      /* off: BX_NONE se o endereco nao esta no arquivo */
typedef struct { BxDsym *s; size_t n, cap; const BxElf *e; const BxPe *p; BxV v; } BxDsyms;

static void bx_dsym_add(BxDsyms *d, const char *name, uint64_t addr, uint64_t size, uint64_t off) {
    if (!name || !*name || d->n >= 200000) return;
    if (d->n == d->cap) {
        const size_t c = d->cap ? d->cap * 2 : 1024; BxDsym *s = (BxDsym *)bx_alloc(c * sizeof *s); if (!s) return;
        if (d->n) memcpy(s, d->s, d->n * sizeof *s);
        bx_free(d->s); d->s = s; d->cap = c;
    }
    const size_t l = strlen(name) + 1; char *nm = (char *)bx_alloc(l); if (!nm) return; memcpy(nm, name, l);
    BxDsym *s = &d->s[d->n++]; s->name = nm; s->addr = addr; s->size = size; s->off = off;
}
static int bx_dsym_elf(void *u, const BxSym *s) {
    BxDsyms *d = (BxDsyms *)u; const BxElf *e = d->e;
    if ((s->type != 2 && s->type != 10 && s->type != 0) || !s->shndx || s->shndx >= (uint32_t)e->shnum || s->name[0] == '$') return 1;
    const BxSec *c = &e->sec[s->shndx]; if (!(c->flags & 4)) return 1;      /* so codigo */
    uint64_t off = BX_NONE;
    if (e->type == 1) { if (s->value < c->size) off = c->off + s->value; }      /* objeto: valor relativo a secao */
    else off = bx_elf_v2o(e, s->value, NULL);
    bx_dsym_add(d, s->name, s->value, s->size, off);
    return 1;
}
static int bx_dsym_pe(void *u, const BxExp *x) {
    BxDsyms *d = (BxDsyms *)u; if (x->fwd || !x->name) return 1;
    bx_dsym_add(d, x->name, d->p->base + x->rva, 0, bx_pe_r2o(d->p, x->rva, NULL));
    return 1;
}
static int bx_dsym_cmp(const void *a, const void *b) { const BxDsym *x = (const BxDsym *)a, *y = (const BxDsym *)b; return x->addr < y->addr ? -1 : x->addr > y->addr ? 1 : strcmp(x->name, y->name); }
/* primeiro simbolo com endereco exatamente addr, ou NULL */
static const BxDsym *bx_dsym_at(const BxDsyms *d, uint64_t addr) {
    size_t a = 0, b = d->n; while (a < b) { const size_t m = (a + b) / 2; if (d->s[m].addr < addr) a = m + 1; else b = m; }
    return a < d->n && d->s[a].addr == addr ? &d->s[a] : NULL;
}
static void bx_op_dis(BxV v, const BxReq *r) {
    static __thread BxElf e; static __thread BxPe p; char err[300];
    BxDsyms d; memset(&d, 0, sizeof d); d.v = v;
    const char *arch = NULL; int elf = 0, pe = 0, obj = 0; uint64_t entry = 0;
    if (bx_elf_read(v, &e, err, sizeof err)) {
        elf = 1; d.e = &e; obj = e.type == 1; entry = e.entry;
        arch = e.mach == 62 ? "x86-64" : e.mach == 3 ? "x86" : e.mach == 183 ? "arm64" : NULL;
        bx_elf_syms(v, &e, 0, bx_dsym_elf, &d); bx_elf_syms(v, &e, 1, bx_dsym_elf, &d);
    } else if (bx_pe_read(v, &p, err, sizeof err)) {
        pe = 1; d.p = &p; entry = p.entry ? p.base + p.entry : 0;
        arch = p.mach == 0x8664 ? "x86-64" : p.mach == 0x14c ? "x86" : p.mach == 0xAA64 ? "arm64" : NULL;
        bx_pe_exports(v, &p, bx_dsym_pe, &d);
    }
    if (r->arch && *r->arch) arch = r->arch;
    if (!arch) bx_fail("disasm needs arch for this file: x86-64, x86, x86-16 or arm64");
    int a64 = 0, bits = 64;
    if (!strcasecmp(arch, "arm64") || !strcasecmp(arch, "aarch64") || !strcasecmp(arch, "a64")) a64 = 1;
    else if (!strcasecmp(arch, "x86-64") || !strcasecmp(arch, "x86_64") || !strcasecmp(arch, "amd64") || !strcasecmp(arch, "x64")) bits = 64;
    else if (!strcasecmp(arch, "x86") || !strcasecmp(arch, "i386") || !strcasecmp(arch, "x86_32")) bits = 32;
    else if (!strcasecmp(arch, "x86-16") || !strcasecmp(arch, "x86_16") || !strcasecmp(arch, "8086")) bits = 16;
    else bx_fail("unknown arch \"%.20s\". Use x86-64, x86, x86-16 or arm64", arch);
    if (d.n) qsort(d.s, d.n, sizeof *d.s, bx_dsym_cmp);

    const uint64_t size = bx_argn(r->size, "size", BX_NONE);
    uint64_t off = 0, addr = 0, len = BX_NONE; const char *from = NULL;
    if (r->symbol && *r->symbol) {
        const BxDsym *s = NULL; for (size_t i = 0; i < d.n; i++) if (!strcmp(d.s[i].name, r->symbol)) { s = &d.s[i]; break; }
        if (!s) {
            bx_l("no function named \"%.80s\"%s", r->symbol, d.n ? "" : " (this file has no symbol table)");
            int shown = 0; for (size_t i = 0; i < d.n && shown < 20; i++) if (strstr(d.s[i].name, r->symbol)) { bx_l("  similar: %s at 0x%llx", bx_sn((BxV){ &(BxSrc){ .mem = (const uint8_t *)d.s[i].name, .size = strlen(d.s[i].name), .fd = -1 }, 0, strlen(d.s[i].name) }, 0, 200, 0), (unsigned long long)d.s[i].addr); shown++; }
            return;
        }
        if (s->off == BX_NONE) bx_fail("the bytes of this symbol are not in the file");
        off = s->off; addr = s->addr; len = s->size ? s->size : BX_NONE; from = "symbol";
        if (len == BX_NONE) for (size_t i = (size_t)(s - d.s) + 1; i < d.n; i++) if (d.s[i].addr > s->addr) { len = d.s[i].addr - s->addr; break; }
    } else if (r->addr && *r->addr) {
        addr = bx_argn(r->addr, "addr", 0);
        if (elf && !obj) off = bx_elf_v2o(&e, addr, NULL);
        else if (pe) off = addr >= p.base ? bx_pe_r2o(&p, addr - p.base, NULL) : BX_NONE;
        else off = addr;
        if (off == BX_NONE) bx_fail("address 0x%llx is not mapped to the file", (unsigned long long)addr);
        from = "address";
    } else if (r->offset && *r->offset) {
        off = bx_argn(r->offset, "offset", 0); from = "offset";
        uint64_t a = BX_NONE; if (elf && !obj) a = bx_elf_o2v(&e, off); else if (pe) { a = bx_pe_o2r(&p, off); if (a != BX_NONE) a += p.base; }
        addr = a == BX_NONE ? off : a;
    } else if (elf || pe) {
        const BxSec *t = elf ? bx_elf_sec(&e, ".text") : NULL;
        if (entry && !obj) { addr = entry; off = elf ? bx_elf_v2o(&e, addr, NULL) : bx_pe_r2o(&p, p.entry, NULL); from = "entry point"; if (off == BX_NONE) bx_fail("the entry point is not in the file; give symbol, addr or offset"); }
        else if (t) { off = t->off; addr = obj ? 0 : t->addr; len = t->size; from = ".text"; }
        else if (pe && p.nsec) { off = p.sec[0].off; addr = p.base + p.sec[0].vaddr; len = p.sec[0].size; from = "first section"; }
        else bx_fail("no code found by itself; give symbol, addr or offset");
    } else from = "start";
    if (off >= v.n) bx_fail("offset 0x%llx is past the end (0x%llx bytes)", (unsigned long long)off, (unsigned long long)v.n);
    if (size != BX_NONE) len = size;
    if (len > v.n - off) len = v.n - off;

    bx_l("%s, from %s: 0x%llx (file offset 0x%llx)", a64 ? "arm64" : bits == 64 ? "x86-64" : bits == 32 ? "x86" : "x86-16", from, (unsigned long long)addr, (unsigned long long)(v.base + off));
    for (uint64_t i = 0; i < len;) {
        uint8_t b[16]; const size_t have = bx_rd(v, off + i, b, len - i < sizeof b ? (size_t)(len - i) : sizeof b); if (!have) break;
        const uint64_t pc = addr + i; const BxDsym *s = bx_dsym_at(&d, pc);
        if (s) bx_l("<%s>:", bx_sn((BxV){ &(BxSrc){ .mem = (const uint8_t *)s->name, .size = strlen(s->name), .fd = -1 }, 0, strlen(s->name) }, 0, 200, 0));
        char t[256]; uint64_t tgt = 0; int kind = 0;
        int k = a64 ? bxa_run(b, have, pc, t, sizeof t, &tgt, &kind) : bxx_run(b, have, pc, bits, t, sizeof t, &tgt, &kind);
        if (k <= 0) { k = a64 ? (have < 4 ? (int)have : 4) : 1; snprintf(t, sizeof t, "(bad)"); kind = 0; }
        char hex[64]; size_t h = 0; hex[0] = 0; for (int j = 0; j < k && j < 15; j++) h += (size_t)snprintf(hex + h, sizeof hex - h, "%02x ", b[j]);
        const BxDsym *to = kind && !obj ? bx_dsym_at(&d, tgt) : NULL;
        if (to) bx_l("  %llx:  %-24s %s  <%s>", (unsigned long long)pc, hex, t, bx_sn((BxV){ &(BxSrc){ .mem = (const uint8_t *)to->name, .size = strlen(to->name), .fd = -1 }, 0, strlen(to->name) }, 0, 200, 0));
        else bx_l("  %llx:  %-24s %s", (unsigned long long)pc, hex, t);
        i += (uint64_t)k;
    }
    if (obj) bx_l("relocatable object: call targets are not filled in until linking");
}
