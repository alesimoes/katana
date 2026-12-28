/* ---------- forensic/tool.c: a ferramenta Dissect (acoes, argumentos ja lidos) ---------- */
static const struct { const char *id; void (*f)(BxV); } BX_DIS[] = {{"elf",bx_dis_elf},{"pe",bx_dis_pe},{"coff",bx_dis_coff},{"macho",bx_dis_macho},{"ar",bx_dis_ar},{"class",bx_dis_class},{"dex",bx_dis_dex},{"wasm",bx_dis_wasm},{"spirv",bx_dis_spirv},{"pyc",bx_dis_pyc},{"zip",bx_dis_zip},{"gzip",bx_dis_gzip},{"tar",bx_dis_tar},{"xz",bx_dis_xz},{"zstd",bx_dis_zstd},{"lz4",bx_dis_lz4},{"bzip2",bx_dis_bzip2},{"7z",bx_dis_7z},{"rar",bx_dis_rar},{"cab",bx_dis_cab},{"cpio",bx_dis_cpio},{"zlib",bx_dis_zlib},{"png",bx_dis_png},{"jpeg",bx_dis_jpeg},{"gif",bx_dis_gif},{"bmp",bx_dis_bmp},{"ico",bx_dis_ico},{"tiff",bx_dis_tiff},{"psd",bx_dis_psd},{"dds",bx_dis_dds},{"ktx2",bx_dis_ktx2},{"qoi",bx_dis_qoi},{"riff",bx_dis_riff},{"mp4",bx_dis_mp4},{"ebml",bx_dis_ebml},{"ogg",bx_dis_ogg},{"flac",bx_dis_flac},{"mp3",bx_dis_mp3},{"midi",bx_dis_midi},{"flv",bx_dis_flv},{"mpegts",bx_dis_mpegts},{"adts",bx_dis_adts},{"pdf",bx_dis_pdf},{"cfb",bx_dis_cfb},{"rtf",bx_dis_rtf},{"sqlite",bx_dis_sqlite},{"sfnt",bx_dis_sfnt},{"woff",bx_dis_woff},{"der",bx_dis_der},{"pem",bx_dis_pem},{"regf",bx_dis_regf},{"evtx",bx_dis_evtx},{"lnk",bx_dis_lnk},{"bplist",bx_dis_bplist},{"fdt",bx_dis_fdt},{"npy",bx_dis_npy},{"gguf",bx_dis_gguf},{"ihex",bx_dis_ihex},{"text",bx_dis_text},{"disk",bx_dis_disk},{"fat",bx_dis_fat},{"exfat",bx_dis_exfat},{"ntfs",bx_dis_ntfs},{"ext",bx_dis_ext},{"iso",bx_dis_iso},{"squashfs",bx_dis_squashfs},{"xfs",bx_dis_xfs},{"btrfs",bx_dis_btrfs},{"apfs",bx_dis_apfs},{"hfs",bx_dis_hfs},{"erofs",bx_dis_erofs},{"f2fs",bx_dis_f2fs},{"luks",bx_dis_luks},{"swap",bx_dis_swap},{"lvm",bx_dis_lvm},{"minidump",bx_dis_minidump},{"kdump",bx_dis_kdump},{"lime",bx_dis_lime},{"hprof",bx_dis_hprof},{"qcow",bx_dis_qcow},{"vmdk",bx_dis_vmdk},{"vhd",bx_dis_vhd},{"vhdx",bx_dis_vhdx},{"vdi",bx_dis_vdi}};
#define BX_NDIS ((int)(sizeof BX_DIS / sizeof BX_DIS[0]))
typedef struct {
    const char *path, *action, *part, *member, *other, *pattern, *spec, *format, *arch, *symbol;
    const char *offset, *size, *addr;      /* texto: aceitam 0x */
    long from, limit, min;
} BxReq;
static uint64_t bx_argn(const char *s, const char *nm, uint64_t def) {
    if (!s || !*s) return def;
    char *e; errno = 0; while (*s == ' ') s++;
    const uint64_t x = strtoull(s, &e, s[0] == '0' && (s[1] | 32) == 'x' ? 16 : 10);
    if (*s == '-' || e == s || *e || errno) bx_fail("%s must be a number like 4096 or 0x1000, not \"%.40s\"", nm, s);
    return x;
}
static void bx_dissect_as(BxV v, const char *id, const char *name) {
    for (int i = 0; i < BX_NDIS; i++) if (!strcmp(BX_DIS[i].id, id)) { BX_DIS[i].f(v); bx_gend(); return; }
    bx_l("%s: identified, but there is no field reader for this format.", name);
    bx_l("Use action=hex, strings, entropy or carve, or describe it with action=struct.");
}
static void bx_op_ident(BxV v, const char *path) {
    BxId d; bx_ident(v, &d); static const char *const sure[] = {"", "guess", "probable", "certain"};
    bx_l("%s", d.name); bx_l("size %llu bytes, kind %s%s%s, confidence: %s", (unsigned long long)v.n, d.kind, d.mime[0] ? ", " : "", d.mime, sure[d.sure]);
    if (v.n && v.n <= (uint64_t)1 << 30) {
        CyHash h; uint8_t b[16384], o[64]; char x[130]; cy_hash_init(&h, cy_hash_find("sha256")); for (uint64_t i = 0; i < v.n;) { const size_t k = bx_rd(v, i, b, sizeof b); if (!k) break; cy_hash_add(&h, b, k); i += k; g_bx.tick |= 1008; bx_tick(); }
        const int n = cy_hash_end(&h, o); for (int i = 0; i < n && i < 64; i++) snprintf(x + 2 * i, 3, "%02x", o[i]); bx_l("sha256 %s, entropy %.2f", x, bx_entropy(v, 0, v.n)); }
    const char *e = path ? strrchr(path, '.') : NULL; if (e && !strchr(e, '/') && d.ext[0] && d.sure > 1 && strcasecmp(e + 1, d.ext) && strcmp(d.id, "text")) {
        static const char *const eq[] = {"jpg jpeg jfif", "tif tiff dng nef cr2 arw", "exe com scr", "mp4 m4v mov 3gp", "mkv mka mks", "ogg oga ogv opus", "gz tgz svgz", "der cer crt p7b p7s", "pem crt key cer csr", "o ko", "zip whl nupkg xpi", "sqlite db sqlite3", "a lib", "dll ocx cpl mui pyd", "htm html", "doc xls ppt msi msg db", "xz txz", "zst tzst", "bz2 tbz2", "ico cur", "img iso raw dd bin", "cpio initrd", "ttf otf", "dmp mdmp", NULL}; int same = 0;
        for (int i = 0; eq[i]; i++) { char a[24], b2[24], s[80]; snprintf(a, sizeof a, " %.20s ", e + 1); snprintf(b2, sizeof b2, " %.20s ", d.ext); snprintf(s, sizeof s, " %s ", eq[i]); same |= strcasestr(s, a) && strcasestr(s, b2); } if (!same) bx_l("! the name ends in %.20s but the content is %s", bx_sn((BxV){ &(BxSrc){ .mem = (const uint8_t *)e, .size = strlen(e), .fd = -1 }, 0, strlen(e) }, 0, 20, 0), d.ext); }
    if (v.s->ioerr) bx_warn("part of the file could not be read: %s", strerror(v.s->ioerr));
    if (!strcmp(d.kind, "network")) bx_l("Network captures are read by the network tools."); else { int has = 0; for (int i = 0; i < BX_NDIS; i++) has |= !strcmp(BX_DIS[i].id, d.id); if (has && strcmp(d.id, "text")) bx_l("Fields: action=dissect."); }
}
static void bx_op_dis(BxV v, const BxReq *r);
static const char BX_ACTIONS[] = "identify, dissect, at, map, hex, strings, entropy, find, carve, diff, disasm, struct";
/* v2, own, other: fontes extras fechadas por quem chama, inclusive depois de um corte */
static void bx_do(const BxReq *r, BxSrc *src, BxSrc *own, BxSrc *oth) {
    const char *a = r->action && *r->action ? r->action : "identify"; char err[400]; if (strlen(a) > 20 || !strstr(BX_ACTIONS, a)) bx_fail("unknown action \"%.30s\". Actions: %s", a, BX_ACTIONS); if (!r->path || !*r->path) bx_fail("path is missing: the file to analyse. Actions: %s", BX_ACTIONS);
    if (!bx_open(src, r->path, err, sizeof err)) bx_fail("%s", err); BxV v = bx_all(src); int k = 0; char mem[1200]; snprintf(mem, sizeof mem, "%s", r->member ? r->member : "");
    for (char *m = mem; *m && k < 4; k++) { char *n = strstr(m, "!!"); if (n) *n = 0; BxId d; bx_ident(v, &d); BxV w; if (!bx_member(v, d.id, m, &w, &own[k], err, sizeof err)) bx_fail("member \"%.100s\": %.180s", m, err); v = w; if (!n) break; m = n + 2; }      /* pacote dentro de pacote: a!!b */
    const int isat = !strcmp(a, "at"); const uint64_t off = bx_argn(r->offset, "offset", 0), sz = bx_argn(r->size, "size", BX_NONE); if (off > v.n || (off && off == v.n)) bx_fail("offset 0x%llx is past the end (0x%llx bytes)", (unsigned long long)off, (unsigned long long)v.n);
    if (!isat && strcmp(a, "disasm")) v = bx_sub(v, off, !strcmp(a, "hex") && sz == BX_NONE ? 256 : sz);
    if (!strcmp(a, "identify")) bx_op_ident(v, r->offset || r->member ? NULL : r->path); else if (!strcmp(a, "hex")) bx_op_hex(v); else if (!strcmp(a, "strings")) bx_op_strings(v, r->min, r->pattern); else if (!strcmp(a, "entropy")) bx_op_entropy(v, r->min); else if (!strcmp(a, "carve")) bx_op_carve(v);
    else if (!strcmp(a, "find")) { if (!r->pattern) bx_fail("find needs pattern: bytes like \"4d 5a ?? 00\" or text"); bx_op_find(v, r->pattern); } else if (!strcmp(a, "struct")) { if (!r->spec) bx_fail("struct needs spec: the description, like struct h { magic: bytes[4] = \"ABCD\" n: u32 items: u16[n] }"); bx_struct(v, r->spec); }
    else if (!strcmp(a, "diff")) { if (!r->other) bx_fail("diff needs other: the second file"); if (!bx_open(oth, r->other, err, sizeof err)) bx_fail("%s", err); bx_op_diff(v, bx_sub(bx_all(oth), off, sz)); } else if (!strcmp(a, "disasm")) bx_op_dis(v, r);
    else { BxId d; bx_ident(v, &d); if (r->format && *r->format) { snprintf(d.id, sizeof d.id, "%.15s", r->format); int ok = 0; for (int i = 0; i < BX_NDIS; i++) ok |= !strcmp(BX_DIS[i].id, d.id); if (!ok) { char l[900] = ""; for (int i = 0; i < BX_NDIS; i++) { const size_t n = strlen(l); snprintf(l + n, sizeof l - n, "%s%s", i ? " " : "", BX_DIS[i].id); } bx_l("unknown format \"%.15s\". Formats: %s", r->format, l); return; } }
        if (isat) { bx_l("offset 0x%llx of 0x%llx, %s", (unsigned long long)(v.base + off), (unsigned long long)v.n, d.name); bx_inspect(v, off); bx_l("fields and regions that hold this byte, from the outside in:"); g_bx.mode = BXM_AT; g_bx.at = v.base + off; const long b = g_bx.line; bx_dissect_as(v, d.id, d.name); g_bx.mode = BXM_PRINT; if (g_bx.line == b) bx_l("  none: no reader explains this byte (padding, free space or unknown data)"); }
        else if (!strcmp(a, "map")) { g_bx.mode = BXM_MAP; bx_dissect_as(v, d.id, d.name); bx_l("%s", d.name); bx_op_map(v); } else { bx_dissect_as(v, d.id, d.name); if (g_bx.part && *g_bx.part && strcasecmp(g_bx.part, "all") && !g_bx.gmatch) bx_l("no part named \"%.60s\"; call without part to see the parts", g_bx.part); } }
}
static void bx_run(const BxReq *r, char *out, size_t cap) {
    static __thread BxSrc src, own[4], oth; bx_open_mem(&src, "", 0); bx_open_mem(&oth, "", 0); for (int i = 0; i < 4; i++) bx_open_mem(&own[i], "", 0);
    bx_begin(out, cap, r->from, r->limit); g_bx.part = r->part; if (!setjmp(g_bx.jb)) { g_bx.armed = 1; bx_do(r, &src, own, &oth); } bx_end(); bx_close(&src); bx_close(&oth); for (int i = 0; i < 4; i++) bx_close(&own[i]);
}
