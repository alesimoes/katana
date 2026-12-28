/* ---------- forensic/ident.c: que formato e este, pelo conteudo ----------
 * Tabela de assinaturas (deslocamento, bytes) mais conferencias para as assinaturas fracas e para os formatos sem assinatura no comeco.
 * O nome do arquivo nunca entra na decisao; a extensao so e comparada no fim, para avisar quando nao combina com o conteudo. */
typedef struct { char id[16], name[160], ext[24], mime[64], kind[16]; int sure; uint64_t size; } BxId;      /* id: chave do dissecador; sure: 3 assinatura forte ou estrutura conferida, 2 provavel, 1 palpite */
typedef struct { uint32_t off; uint8_t n; const char *m; const char *id, *name, *ext, *mime, *kind; } BxSig;
#define S(o, m, id, name, ext, mime, kind) { o, sizeof m - 1, m, id, name, ext, mime, kind }
static const BxSig BX_SIG[] = {
    S(0, "\177ELF", "elf", "ELF", "", "application/x-elf", "program"),
    S(0, "\xCF\xFA\xED\xFE", "macho", "Mach-O 64-bit", "", "application/x-mach-binary", "program"), S(0, "\xCE\xFA\xED\xFE", "macho", "Mach-O 32-bit", "", "application/x-mach-binary", "program"),
    S(0, "\xFE\xED\xFA\xCF", "macho", "Mach-O 64-bit big-endian", "", "application/x-mach-binary", "program"), S(0, "\xFE\xED\xFA\xCE", "macho", "Mach-O 32-bit big-endian", "", "application/x-mach-binary", "program"),
    S(0, "!<arch>\n", "ar", "ar archive", "a", "application/x-archive", "archive"), S(0, "!<thin>\n", "ar", "thin ar archive", "a", "application/x-archive", "archive"),
    S(0, "\0asm", "wasm", "WebAssembly module", "wasm", "application/wasm", "program"), S(0, "dex\n03", "dex", "Dalvik executable", "dex", "application/vnd.android.dex", "program"),
    S(0, "\x1BLua", "", "Lua bytecode", "luac", "", "program"), S(0, "BC\xC0\xDE", "", "LLVM bitcode", "bc", "", "program"), S(0, "\xDE\xC0\x17\x0B", "", "LLVM bitcode (wrapped)", "bc", "", "program"),
    S(0, "PK\3\4", "zip", "ZIP archive", "zip", "application/zip", "archive"), S(0, "PK\5\6", "zip", "ZIP archive (empty)", "zip", "application/zip", "archive"), S(0, "PK\7\10", "zip", "ZIP archive (spanned)", "zip", "application/zip", "archive"),
    S(0, "\x1F\x8B\x08", "gzip", "gzip", "gz", "application/gzip", "archive"), S(0, "BZh", "bzip2", "bzip2", "bz2", "application/x-bzip2", "archive"),
    S(0, "\xFD""7zXZ\0", "xz", "xz", "xz", "application/x-xz", "archive"), S(0, "7z\xBC\xAF\x27\x1C", "7z", "7-Zip archive", "7z", "application/x-7z-compressed", "archive"),
    S(0, "Rar!\x1A\x07\x01\0", "rar", "RAR 5 archive", "rar", "application/vnd.rar", "archive"), S(0, "Rar!\x1A\x07\0", "rar", "RAR 4 archive", "rar", "application/vnd.rar", "archive"),
    S(0, "\x28\xB5\x2F\xFD", "zstd", "Zstandard", "zst", "application/zstd", "archive"), S(0, "\x04\x22\x4D\x18", "lz4", "LZ4 frame", "lz4", "application/x-lz4", "archive"),
    S(0, "MSCF\0\0\0\0", "cab", "Microsoft Cabinet", "cab", "application/vnd.ms-cab-compressed", "archive"), S(0, "070701", "cpio", "cpio archive (newc)", "cpio", "application/x-cpio", "archive"), S(0, "070702", "cpio", "cpio archive (crc)", "cpio", "application/x-cpio", "archive"), S(0, "070707", "cpio", "cpio archive (odc)", "cpio", "application/x-cpio", "archive"),
    S(0, "\x1F\x9D", "", "compress (.Z)", "Z", "application/x-compress", "archive"), S(0, "LZIP", "", "lzip", "lz", "application/x-lzip", "archive"), S(0, "\x89LZO\0\r\n\x1A\n", "", "lzop", "lzo", "", "archive"), S(0, "\xED\xAB\xEE\xDB", "", "RPM package", "rpm", "application/x-rpm", "archive"), S(0, "xar!", "", "XAR archive (macOS package)", "pkg", "application/x-xar", "archive"),
    S(257, "ustar", "tar", "tar archive", "tar", "application/x-tar", "archive"),
    S(0, "\x89PNG\r\n\x1A\n", "png", "PNG image", "png", "image/png", "image"), S(0, "\xFF\xD8\xFF", "jpeg", "JPEG image", "jpg", "image/jpeg", "image"), S(0, "GIF87a", "gif", "GIF image", "gif", "image/gif", "image"), S(0, "GIF89a", "gif", "GIF image", "gif", "image/gif", "image"),
    S(0, "II*\0", "tiff", "TIFF image", "tif", "image/tiff", "image"), S(0, "MM\0*", "tiff", "TIFF image", "tif", "image/tiff", "image"), S(0, "II+\0", "tiff", "BigTIFF image", "tif", "image/tiff", "image"), S(0, "MM\0+", "tiff", "BigTIFF image", "tif", "image/tiff", "image"),
    S(0, "8BPS", "psd", "Photoshop image", "psd", "image/vnd.adobe.photoshop", "image"), S(0, "DDS ", "dds", "DirectDraw surface", "dds", "image/vnd-ms.dds", "image"), S(0, "\xABKTX 20\xBB\r\n\x1A\n", "ktx2", "KTX2 texture", "ktx2", "image/ktx2", "image"), S(0, "qoif", "qoi", "QOI image", "qoi", "image/qoi", "image"),
    S(0, "\xFF\x0A", "", "JPEG XL codestream", "jxl", "image/jxl", "image"), S(0, "\0\0\0\x0CJXL \r\n\x87\n", "mp4", "JPEG XL container", "jxl", "image/jxl", "image"), S(0, "\0\0\0\x0CjP  \r\n\x87\n", "mp4", "JPEG 2000", "jp2", "image/jp2", "image"), S(0, "\x76\x2F\x31\x01", "", "OpenEXR image", "exr", "image/x-exr", "image"), S(0, "BPG\xFB", "", "BPG image", "bpg", "", "image"),
    S(4, "ftyp", "mp4", "ISO media (MP4 family)", "mp4", "video/mp4", "video"), S(4, "moov", "mp4", "QuickTime movie", "mov", "video/quicktime", "video"), S(4, "mdat", "mp4", "QuickTime movie", "mov", "video/quicktime", "video"),
    S(0, "\x1A\x45\xDF\xA3", "ebml", "Matroska family", "mkv", "video/x-matroska", "video"), S(0, "OggS\0", "ogg", "Ogg stream", "ogg", "application/ogg", "audio"), S(0, "fLaC", "flac", "FLAC audio", "flac", "audio/flac", "audio"),
    S(0, "ID3", "mp3", "MP3 audio with ID3 tag", "mp3", "audio/mpeg", "audio"), S(0, "MThd\0\0\0\6", "midi", "MIDI", "mid", "audio/midi", "audio"), S(0, "FLV\1", "flv", "Flash video", "flv", "video/x-flv", "video"), S(0, "#!AMR", "", "AMR audio", "amr", "audio/amr", "audio"), S(0, ".snd", "", "Sun audio", "au", "audio/basic", "audio"),
    S(0, "\x30\x26\xB2\x75\x8E\x66\xCF\x11\xA6\xD9\0\xAA\0\x62\xCE\x6C", "", "ASF (WMV, WMA)", "wmv", "video/x-ms-asf", "video"),
    S(0, "%PDF-", "pdf", "PDF document", "pdf", "application/pdf", "document"), S(0, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", "cfb", "OLE compound file", "doc", "application/x-ole-storage", "document"), S(0, "{\\rtf", "rtf", "RTF document", "rtf", "application/rtf", "document"), S(0, "%!PS", "", "PostScript", "ps", "application/postscript", "document"),
    S(0, "\0\1\0\0\0", "sfnt", "TrueType font", "ttf", "font/ttf", "font"), S(0, "OTTO", "sfnt", "OpenType font", "otf", "font/otf", "font"), S(0, "true", "sfnt", "TrueType font (Apple)", "ttf", "font/ttf", "font"), S(0, "ttcf", "sfnt", "font collection", "ttc", "font/collection", "font"), S(0, "wOFF", "woff", "WOFF font", "woff", "font/woff", "font"), S(0, "wOF2", "woff", "WOFF2 font", "woff2", "font/woff2", "font"),
    S(0, "SQLite format 3\0", "sqlite", "SQLite database", "sqlite", "application/vnd.sqlite3", "database"), S(0, "regf", "regf", "Windows registry hive", "", "", "database"), S(0, "ElfFile\0", "evtx", "Windows event log", "evtx", "", "database"), S(0, "L\0\0\0\1\x14\2\0\0\0\0\0\xC0\0\0\0\0\0\0F", "lnk", "Windows shortcut", "lnk", "application/x-ms-shortcut", "document"), S(0, "ITSF", "", "Windows help (CHM)", "chm", "", "document"), S(0, "\0\1\0\0Standard ", "", "Access database", "mdb", "", "database"), S(4, "\xEF\xCD\xAB\x89", "", "Extensible Storage Engine database", "edb", "", "database"), S(0, "bplist00", "bplist", "binary property list", "plist", "application/x-plist", "document"),
    S(0, "MDMP", "minidump", "Windows minidump", "dmp", "application/x-dmp", "dump"), S(0, "PAGEDU64", "kdump", "Windows kernel dump, 64-bit", "dmp", "", "dump"), S(0, "PAGEDUMP", "kdump", "Windows kernel dump, 32-bit", "dmp", "", "dump"), S(0, "KDUMP   ", "", "Linux kernel dump (kdump, compressed)", "", "", "dump"), S(0, "EMiL", "lime", "LiME memory dump", "lime", "", "dump"), S(0, "JAVA PROFILE 1.0.", "hprof", "Java heap dump", "hprof", "", "dump"),
    S(0, "QFI\xFB", "qcow", "QCOW virtual disk", "qcow2", "application/x-qemu-disk", "disk"), S(0, "KDMV", "vmdk", "VMDK virtual disk", "vmdk", "application/x-vmdk", "disk"), S(0, "vhdxfile", "vhdx", "VHDX virtual disk", "vhdx", "application/x-vhdx-disk", "disk"), S(0, "conectix", "vhd", "VHD virtual disk (dynamic)", "vhd", "application/x-vhd-disk", "disk"), S(64, "\x7F\x10\xDA\xBE", "vdi", "VirtualBox disk", "vdi", "application/x-virtualbox-vdi", "disk"),
    S(3, "NTFS    ", "ntfs", "NTFS file system", "", "", "filesystem"), S(3, "EXFAT   ", "exfat", "exFAT file system", "", "", "filesystem"), S(82, "FAT32   ", "fat", "FAT32 file system", "", "", "filesystem"), S(54, "FAT16   ", "fat", "FAT16 file system", "", "", "filesystem"), S(54, "FAT12   ", "fat", "FAT12 file system", "", "", "filesystem"),
    S(0, "XFSB", "xfs", "XFS file system", "", "", "filesystem"), S(0, "hsqs", "squashfs", "SquashFS file system", "squashfs", "", "filesystem"), S(0x10040, "_BHRfS_M", "btrfs", "Btrfs file system", "", "", "filesystem"), S(0x8001, "CD001", "iso", "ISO 9660 disc image", "iso", "application/x-iso9660-image", "filesystem"), S(32, "NXSB", "apfs", "APFS container", "", "", "filesystem"), S(0x400, "\xE2\xE1\xF5\xE0", "erofs", "EROFS file system", "", "", "filesystem"), S(0x400, "\x10\x20\xF5\xF2", "f2fs", "F2FS file system", "", "", "filesystem"),
    S(0x400, "H+\0\4", "hfs", "HFS+ file system", "", "", "filesystem"), S(0x400, "HX\0\5", "hfs", "HFSX file system", "", "", "filesystem"), S(0, "LUKS\xBA\xBE", "luks", "LUKS encrypted volume", "", "", "filesystem"), S(4086, "SWAPSPACE2", "swap", "Linux swap", "", "", "filesystem"), S(512, "LABELONE", "lvm", "LVM2 physical volume", "", "", "filesystem"), S(536, "LVM2 001", "lvm", "LVM2 physical volume", "", "", "filesystem"), S(0x1003, "\xFC\x4E\x2B\xA9", "", "Linux software RAID member", "", "", "filesystem"), S(4096, "\xFC\x4E\x2B\xA9", "", "Linux software RAID member (1.2)", "", "", "filesystem"), S(3, "-FVE-FS-", "", "BitLocker encrypted volume", "", "", "filesystem"), S(0, "\x45\x3D\xCD\x28", "", "cramfs", "", "", "filesystem"), S(0, "UBI#", "", "UBI flash volume", "", "", "filesystem"), S(0, "\x85\x19", "", "JFFS2 flash file system", "", "", "filesystem"),
    S(0, "\xD4\xC3\xB2\xA1", "", "network capture (pcap)", "pcap", "application/vnd.tcpdump.pcap", "network"), S(0, "\xA1\xB2\xC3\xD4", "", "network capture (pcap, big-endian)", "pcap", "application/vnd.tcpdump.pcap", "network"), S(0, "\x4D\x3C\xB2\xA1", "", "network capture (pcap, nanoseconds)", "pcap", "application/vnd.tcpdump.pcap", "network"), S(0, "\x0A\x0D\x0D\x0A", "", "network capture (pcapng)", "pcapng", "application/x-pcapng", "network"),
    S(0, "GGUF", "gguf", "GGUF model", "gguf", "", "data"), S(0, "DIRC\0\0\0", "", "git index", "", "", "data"), S(0, "PACK\0\0\0\2", "", "git pack", "pack", "", "data"), S(0, "\377tOc", "", "git pack index", "idx", "", "data"), S(0, "\xD0\x0D\xFE\xED", "fdt", "device tree blob", "dtb", "", "data"), S(0, "ANDROID!", "", "Android boot image", "img", "", "data"), S(0, "\x27\x05\x19\x56", "", "U-Boot image", "", "", "data"), S(0, "\x93NUMPY", "npy", "NumPy array", "npy", "", "data"), S(0, "\x89HDF\r\n\x1A\n", "", "HDF5 data", "h5", "application/x-hdf5", "data"), S(0, "PAR1", "", "Parquet data", "parquet", "", "data"), S(0, "Obj\1", "", "Avro data", "avro", "", "data"), S(0, "ARROW1", "", "Arrow file", "arrow", "", "data"), S(0, "\xDE\x12\x04\x95", "", "gettext catalog", "mo", "", "data"), S(0, "\x1E\xB5\xB5\x1E", "", "compiled terminfo (extended)", "", "", "data"), S(0, "LPKSHHRH", "", "systemd journal", "journal", "", "database"), S(0, "\xAC\xED\0\5", "", "Java serialized object", "ser", "", "data"), S(0, "\3\2\x23\7", "spirv", "SPIR-V module", "spv", "", "program"),
    S(0, "-----BEGIN PGP", "", "PGP armored data", "asc", "application/pgp", "security"), S(0, "-----BEGIN ", "pem", "PEM (keys or certificates)", "pem", "application/x-pem-file", "security"),
};
#undef S
#define BX_NSIG ((int)(sizeof BX_SIG / sizeof BX_SIG[0]))

static void bx_idset(BxId *d, const char *id, const char *name, const char *ext, const char *mime, const char *kind, int sure) {
    snprintf(d->id, sizeof d->id, "%s", id); snprintf(d->name, sizeof d->name, "%s", name); snprintf(d->ext, sizeof d->ext, "%s", ext); snprintf(d->mime, sizeof d->mime, "%s", mime); snprintf(d->kind, sizeof d->kind, "%s", kind); d->sure = sure;
}
/* cabecalho de quadro MPEG de audio valido em off: tamanho do quadro, ou 0 */
static uint32_t bx_mpa(BxV v, uint64_t off, int *ver, int *layer, int *rate, int *kbps, int *ch) {
    static const int br[2][3][16] = {{{0,32,64,96,128,160,192,224,256,288,320,352,384,416,448,0},{0,32,48,56,64,80,96,112,128,160,192,224,256,320,384,0},{0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0}},
                                      {{0,32,48,56,64,80,96,112,128,144,160,176,192,224,256,0},{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0},{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0}}};
    static const int sr[3] = {44100, 48000, 32000};
    const uint32_t h = bx_u32(v, off, 1); if ((h & 0xFFE00000u) != 0xFFE00000u || !bx_in(v, off, 4)) return 0;
    const int vb = (int)(h >> 19 & 3), lb = (int)(h >> 17 & 3), bi = (int)(h >> 12 & 15), si = (int)(h >> 10 & 3), pad = (int)(h >> 9 & 1);
    if (vb == 1 || !lb || !bi || bi == 15 || si == 3 || (h & 3) == 2) return 0;
    *ver = vb == 3 ? 1 : vb == 2 ? 2 : 25; *layer = 4 - lb; *rate = sr[si] >> (vb == 3 ? 0 : vb == 2 ? 1 : 2); *kbps = br[vb != 3][*layer - 1][bi]; *ch = (h >> 6 & 3) == 3 ? 1 : 2;
    return *layer == 1 ? (uint32_t)((12000 * *kbps / *rate + pad) * 4) : (uint32_t)((*layer == 3 && vb != 3 ? 72000 : 144000) * *kbps / *rate + pad);
}
static int bx_der_ok(BxV v) {      /* sequencia DER que ocupa a vista toda, com um elemento valido dentro */
    if (bx_u8(v, 0) != 0x30 || v.n < 8) return 0;
    const unsigned l = bx_u8(v, 1); uint64_t len = l, h = 2;
    if (l & 0x80) { const unsigned k = l & 127; if (!k || k > 4) return 0; len = 0; for (unsigned i = 0; i < k; i++) len = len << 8 | bx_u8(v, 2 + i); h += k; if (len < 128) return 0; }
    const unsigned t = bx_u8(v, h) & 0x1F; return h + len == v.n && t && t != 31 && (bx_u8(v, h) & 0xC0) != 0x40;
}
static int bx_fat_ok(BxV v) {      /* BPB coerente de FAT, mesmo sem o texto "FAT16" */
    const unsigned bps = bx_u16(v, 11, 0), spc = bx_u8(v, 13), nf = bx_u8(v, 16), md = bx_u8(v, 21); const unsigned j = bx_u8(v, 0);
    return (j == 0xEB || j == 0xE9) && (bps == 512 || bps == 1024 || bps == 2048 || bps == 4096) && spc && !(spc & (spc - 1)) && bx_u16(v, 14, 0) && (nf == 1 || nf == 2) && md >= 0xF0 && (bx_u16(v, 22, 0) || bx_u32(v, 36, 0));
}
static int bx_mbr_ok(BxV v) {      /* tabela de particoes: marca 55AA, estados validos e ao menos uma particao dentro do disco */
    if (v.n < 1024 || bx_u16(v, 510, 0) != 0xAA55) return 0;
    int n = 0; for (int i = 0; i < 4; i++) { const uint64_t o = 446 + 16ull * (uint64_t)i; const unsigned s = bx_u8(v, o), t = bx_u8(v, o + 4); if (s & 0x7F) return 0; if (t && bx_u32(v, o + 12, 0) && bx_u32(v, o + 8, 0) < v.n / 512 + 1) n++; else if (!t && bx_u32(v, o + 12, 0)) return 0; }
    return n;
}
/* texto: codificacao e um palpite do tipo; 0 se nao parece texto */
static int bx_ident_text(BxV v, BxId *d) {
    static __thread uint8_t b[32769]; const size_t n = bx_rd(v, 0, b, 32768); b[n] = 0; if (!n) return 0;
    const char *enc = "ASCII"; size_t s = 0, bad = 0, hi = 0, lines = 0, crlf = 0;
    if (n >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] == 0xFE && b[1] == 0xFF))) { bx_idset(d, "text", b[0] == 0xFF ? "text, UTF-16 little-endian" : "text, UTF-16 big-endian", "txt", "text/plain", "text", 3); return 1; }
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { s = 3; enc = "UTF-8 with BOM"; }
    int utf = 1;
    for (size_t i = s; i < n; i++) {
        const unsigned c = b[i];
        if (c == '\n') { lines++; if (i && b[i - 1] == '\r') crlf++; }
        if (c >= 0x80) { hi++; int k = c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 0; if (!k) utf = 0; for (; k && i + 1 < n; k--) { if ((b[i + 1] & 0xC0) != 0x80) { utf = 0; break; } i++; } }
        else if ((c < 0x20 && c != '\n' && c != '\r' && c != '\t' && c != '\f' && c != 0x1B && c != '\b') || c == 0x7F) bad++;
    }
    if (bad || (hi && !utf && hi * 3 > n)) return 0;
    if (hi) enc = utf ? (s ? enc : "UTF-8") : "8-bit (Latin-1 or similar)";
    const char *p = (const char *)b + s; while (isspace((unsigned char)*p)) p++;
    const char *t = "text", *ext = "txt", *mime = "text/plain", *id = "text"; char sh[80]; const char *head = (const char *)b;
    if (p[0] == '#' && p[1] == '!') { snprintf(sh, sizeof sh, "script (%.*s)", (int)strcspn(p + 2, "\r\n") > 50 ? 50 : (int)strcspn(p + 2, "\r\n"), p + 2); for (char *q = sh; *q; q++) if (*q < ' ' || *q > 126) *q = '?'; t = sh; ext = "sh"; mime = "text/x-script"; }
    else if (!strncmp(p, "<?xml", 5)) { t = strstr(head, "<svg") ? "SVG image" : strstr(head, "<plist") ? "property list (XML)" : "XML"; ext = strstr(head, "<svg") ? "svg" : "xml"; mime = strstr(head, "<svg") ? "image/svg+xml" : "application/xml"; }
    else if (!strncasecmp(p, "<!doctype html", 14) || !strncasecmp(p, "<html", 5)) { t = "HTML"; ext = "html"; mime = "text/html"; }
    else if (!strncmp(p, "<svg", 4)) { t = "SVG image"; ext = "svg"; mime = "image/svg+xml"; }
    else if ((*p == '{' || *p == '[') && (strstr(p, "\":") || strstr(p, "\" :") || p[1] == '{' || p[1] == ']' || p[1] == '}' || p[1] == '"' || isdigit((unsigned char)p[1]) || p[1] == '\n')) { t = "JSON"; ext = "json"; mime = "application/json"; }
    else if (*p == ':' && strspn(p + 1, "0123456789ABCDEFabcdef") >= 10) { t = "Intel HEX firmware"; ext = "hex"; id = "ihex"; mime = ""; }
    else if (*p == 'S' && isdigit((unsigned char)p[1]) && strspn(p + 1, "0123456789ABCDEFabcdef") >= 10) { t = "Motorola S-record firmware"; ext = "srec"; mime = ""; }
    else if (!strncmp(p, "From ", 5) || !strncasecmp(p, "Received:", 9) || !strncasecmp(p, "Return-Path:", 12)) { t = "e-mail message"; ext = "eml"; mime = "message/rfc822"; }
    else if (!strncmp(p, "diff --git", 10) || !strncmp(p, "--- a/", 6)) { t = "patch"; ext = "diff"; mime = "text/x-diff"; }
    else if (strstr(head, "#include <") || strstr(head, "#include \"")) { t = "C or C++ source"; ext = "c"; mime = "text/x-c"; }
    else if (!strncmp(p, "<?php", 5)) { t = "PHP source"; ext = "php"; mime = "text/x-php"; }
    char nm[160]; snprintf(nm, sizeof nm, "%s, %s, %s", t, enc, !lines ? "one line" : crlf == lines ? "CRLF lines" : crlf ? "mixed line ends" : "LF lines");
    bx_idset(d, id, nm, ext, mime, "text", 2); return 1;
}
static uint64_t bx_zip_eocd(BxV v);
/* o que o zip e de fato: documento de escritorio, livro, pacote. Le os nomes do diretorio central */
static void bx_ident_zip(BxV v, BxId *d) {
    const uint64_t e = bx_zip_eocd(v); if (e == BX_NONE) { d->sure = 2; snprintf(d->name, sizeof d->name, "ZIP archive with no central directory (truncated)"); return; }
    uint64_t o = bx_u32(v, e + 16, 0); const unsigned n = bx_u16(v, e + 10, 0); const uint64_t cs = bx_u32(v, e + 12, 0); if (cs <= e && !bx_is(v, o, "PK\1\2", 4)) o = e - cs;
    int word = 0, xl = 0, ppt = 0, cls = 0, man = 0, dex = 0, vis = 0; char mt[100] = "";
    if (bx_u16(v, 26, 0) == 8 && bx_is(v, 30, "mimetype", 8) && !bx_u16(v, 8, 0)) snprintf(mt, sizeof mt, "%s", bx_sn(v, 38 + (uint64_t)bx_u16(v, 28, 0), bx_u32(v, 18, 0) < 90 ? bx_u32(v, 18, 0) : 90, 0));
    for (unsigned i = 0; i < n && i < 5000 && bx_is(v, o, "PK\1\2", 4); i++) {
        bx_tick(); const unsigned l = bx_u16(v, o + 28, 0); const char *s = bx_sn(v, o + 46, l < 200 ? l : 200, 0); const size_t k = strlen(s);
        word |= !strncmp(s, "word/", 5); xl |= !strncmp(s, "xl/", 3); ppt |= !strncmp(s, "ppt/", 4); vis |= !strncmp(s, "visio/", 6); man |= !strcmp(s, "META-INF/MANIFEST.MF"); dex |= !strcmp(s, "AndroidManifest.xml"); cls |= k > 6 && !strcmp(s + k - 6, ".class");
        o += 46ull + l + bx_u16(v, o + 30, 0) + bx_u16(v, o + 32, 0);
    }
    if (word) bx_idset(d, "zip", "Word document (Office Open XML)", "docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document", "document", 3);
    else if (xl) bx_idset(d, "zip", "Excel workbook (Office Open XML)", "xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", "document", 3);
    else if (ppt) bx_idset(d, "zip", "PowerPoint presentation (Office Open XML)", "pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation", "document", 3);
    else if (vis) bx_idset(d, "zip", "Visio drawing", "vsdx", "", "document", 3);
    else if (dex) bx_idset(d, "zip", "Android package", "apk", "application/vnd.android.package-archive", "program", 3);
    else if (!strcmp(mt, "application/epub+zip")) bx_idset(d, "zip", "EPUB book", "epub", mt, "document", 3);
    else if (!strncmp(mt, "application/vnd.oasis.opendocument.", 35)) { char nm[160]; snprintf(nm, sizeof nm, "OpenDocument (%.60s)", mt + 35); bx_idset(d, "zip", nm, strstr(mt, "spreadsheet") ? "ods" : strstr(mt, "presentation") ? "odp" : "odt", mt, "document", 3); }
    else if (man || cls) bx_idset(d, "zip", "Java archive", "jar", "application/java-archive", "program", 3);
}
static void bx_ident_ftyp(BxV v, BxId *d) {
    if (!bx_is(v, 4, "ftyp", 4)) return;
    const char *b = bx_sn(v, 8, 4, 0); char nm[160];
    if (!strcmp(b, "avif") || !strcmp(b, "avis")) bx_idset(d, "mp4", "AVIF image", "avif", "image/avif", "image", 3);
    else if (!strncmp(b, "hei", 3) || !strncmp(b, "hev", 3) || !strcmp(b, "mif1") || !strcmp(b, "msf1")) bx_idset(d, "mp4", "HEIF image", "heic", "image/heic", "image", 3);
    else if (!strcmp(b, "qt  ")) bx_idset(d, "mp4", "QuickTime movie", "mov", "video/quicktime", "video", 3);
    else if (!strncmp(b, "M4A", 3) || !strncmp(b, "M4B", 3)) bx_idset(d, "mp4", "MPEG-4 audio", "m4a", "audio/mp4", "audio", 3);
    else if (!strncmp(b, "crx", 3)) bx_idset(d, "mp4", "Canon raw image", "cr3", "", "image", 3);
    else { snprintf(nm, sizeof nm, "MP4 video (brand %s)", b); bx_idset(d, "mp4", nm, "mp4", "video/mp4", "video", 3); }
}
static void bx_ident(BxV v, BxId *d) {
    memset(d, 0, sizeof *d); d->size = v.n;
    if (!v.n) { bx_idset(d, "", "empty file", "", "", "empty", 3); return; }
    /* disco antes dos sistemas de arquivos: um disco particionado tambem tem setor de carga */
    if (bx_is(v, 512, "EFI PART", 8) || bx_is(v, 4096, "EFI PART", 8)) { bx_idset(d, "disk", "disk image with a GPT partition table", "img", "", "disk", 3); return; }
    if (bx_is(v, 0, "RIFF", 4) || bx_is(v, 0, "RIFX", 4) || bx_is(v, 0, "RF64", 4)) {
        if (bx_is(v, 8, "WAVE", 4)) bx_idset(d, "riff", "WAV audio", "wav", "audio/wav", "audio", 3); else if (bx_is(v, 8, "AVI ", 4)) bx_idset(d, "riff", "AVI video", "avi", "video/x-msvideo", "video", 3);
        else if (bx_is(v, 8, "WEBP", 4)) bx_idset(d, "riff", "WebP image", "webp", "image/webp", "image", 3); else { char nm[100]; snprintf(nm, sizeof nm, "RIFF container (%.40s)", bx_sn(v, 8, 4, 0)); bx_idset(d, "riff", nm, "", "", "data", 3); }
        return;
    }
    if (bx_is(v, 0, "FORM", 4) && (bx_is(v, 8, "AIFF", 4) || bx_is(v, 8, "AIFC", 4))) { bx_idset(d, "riff", "AIFF audio", "aiff", "audio/aiff", "audio", 3); return; }
    if (bx_is(v, 0, "MZ", 2)) {
        const uint64_t pe = bx_u32(v, 60, 0);
        if (bx_is(v, pe, "PE\0\0", 4)) { const unsigned ch = bx_u16(v, pe + 22, 0), sub = bx_u16(v, pe + 24 + 68, 0); const int x = bx_u16(v, pe + 24, 0) == 0x20b; char nm[120]; snprintf(nm, sizeof nm, "Windows %s (PE32%s)", ch & 0x2000 ? "DLL" : sub == 1 ? "driver" : sub >= 10 && sub <= 13 ? "EFI program" : "program", x ? "+" : ""); bx_idset(d, "pe", nm, ch & 0x2000 ? "dll" : sub == 1 ? "sys" : sub >= 10 && sub <= 13 ? "efi" : "exe", "application/vnd.microsoft.portable-executable", "program", 3); }
        else bx_idset(d, "pe", bx_is(v, pe, "NE", 2) ? "16-bit Windows program (NE)" : bx_is(v, pe, "LE", 2) || bx_is(v, pe, "LX", 2) ? "OS/2 or VxD program (LE/LX)" : "DOS program", "exe", "application/x-dosexec", "program", 2);
        return;
    }
    if (bx_is(v, 0, "\xCA\xFE\xBA\xBE", 4)) {      /* a mesma marca para classe Java e Mach-O universal: decide pelo numero seguinte */
        const uint32_t k = bx_u32(v, 4, 1); if (k && k < 40 && bx_u32(v, 8, 1) < 0x2000000) bx_idset(d, "macho", "Mach-O universal binary", "", "application/x-mach-binary", "program", 3); else bx_idset(d, "class", "Java class", "class", "application/java-vm", "program", 3); return;
    }
    for (int i = 0; i < BX_NSIG; i++) {
        const BxSig *s = &BX_SIG[i]; if (!bx_is(v, s->off, s->m, s->n)) continue;
        bx_idset(d, s->id, s->name, s->ext, s->mime, s->kind, s->n >= 4 ? 3 : 2);
        if (!strcmp(s->id, "zip")) bx_ident_zip(v, d);
        else if (!strcmp(s->id, "mp4")) bx_ident_ftyp(v, d);
        else if (!strcmp(s->id, "ebml")) { uint8_t b[64]; const size_t k = bx_rd(v, 0, b, 64); for (size_t j = 0; j + 4 < k; j++) if (!memcmp(b + j, "webm", 4)) bx_idset(d, "ebml", "WebM video", "webm", "video/webm", "video", 3); }
        else if (!strcmp(s->id, "elf")) { BxElf e; char er[100]; if (bx_elf_read(v, &e, er, sizeof er)) { snprintf(d->name, sizeof d->name, "ELF %d-bit %s, %s", e.bits, bx_name(BX_EMACH, (uint64_t)e.mach), bx_name(BX_ETYPE, (uint64_t)e.type)); if (e.type == 4) snprintf(d->kind, sizeof d->kind, "dump"); snprintf(d->ext, sizeof d->ext, "%s", e.type == 1 ? "o" : e.type == 4 ? "core" : ""); bx_elf_free(&e); } else { d->sure = 1; snprintf(d->name, sizeof d->name, "damaged ELF"); } }
        else if (!strcmp(s->id, "sfnt") && s->m[0] == 0) { const unsigned nt = bx_u16(v, 4, 1); if (!nt || nt > 64 || bx_u32(v, 24, 1) > v.n) continue; }
        else if (!strcmp(s->id, "bzip2")) { const unsigned c = bx_u8(v, 3); if (c < '1' || c > '9') continue; }
        else if (!strcmp(s->id, "ar") && bx_is(v, 8, "debian-binary", 13)) bx_idset(d, "ar", "Debian package", "deb", "application/vnd.debian.binary-package", "archive", 3);
        else if (!strcmp(s->id, "cfb")) { uint8_t b[4096]; const uint64_t dir = 512ull + ((uint64_t)bx_u32(v, 48, 0) << bx_u16(v, 30, 0) % 16); const size_t k = bx_rd(v, dir, b, sizeof b); for (size_t j = 0; j + 128 <= k; j += 128) { const char *q = bx_s16(bx_sub(v, dir, sizeof b), j, 64, 0); if (!strcmp(q, "WordDocument")) bx_idset(d, "cfb", "Word document (binary)", "doc", "application/msword", "document", 3); else if (!strcmp(q, "Workbook") || !strcmp(q, "Book")) bx_idset(d, "cfb", "Excel workbook (binary)", "xls", "application/vnd.ms-excel", "document", 3); else if (!strcmp(q, "PowerPoint Document")) bx_idset(d, "cfb", "PowerPoint presentation (binary)", "ppt", "application/vnd.ms-powerpoint", "document", 3); else if (!strncmp(q, "__substg", 8) || !strncmp(q, "__nameid", 8)) bx_idset(d, "cfb", "Outlook message", "msg", "application/vnd.ms-outlook", "document", 3); } }
        else if (!strcmp(s->kind, "filesystem") && bx_mbr_ok(v) && s->off >= 0x400 && !bx_is(v, 0x8001, "CD001", 5)) break;
        return;
    }
    if (bx_is(v, 0x438, "\x53\xEF", 2) && bx_u32(v, 0x418, 0) <= 6 && bx_u32(v, 0x400, 0)) { const uint32_t in = bx_u32(v, 0x460, 0), co = bx_u32(v, 0x45C, 0); bx_idset(d, "ext", in & 0x2C0 ? "ext4 file system" : co & 4 ? "ext3 file system" : "ext2 file system", "", "", "filesystem", 3); return; }
    if (bx_fat_ok(v)) { bx_idset(d, "fat", "FAT file system", "", "", "filesystem", 2); return; }
    if (bx_mbr_ok(v)) { bx_idset(d, "disk", "disk image with an MBR partition table", "img", "", "disk", 2); return; }
    if (v.n > 512 && bx_is(v, v.n - 512, "conectix", 8)) { bx_idset(d, "vhd", "VHD virtual disk (fixed)", "vhd", "application/x-vhd-disk", "disk", 3); return; }
    if (bx_is(v, 0, "BM", 2) && (bx_u32(v, 14, 0) == 12 || (bx_u32(v, 14, 0) >= 40 && bx_u32(v, 14, 0) <= 124))) { bx_idset(d, "bmp", "BMP image", "bmp", "image/bmp", "image", 3); return; }
    if (bx_u16(v, 0, 0) == 0 && (bx_u16(v, 2, 0) == 1 || bx_u16(v, 2, 0) == 2)) { const unsigned n = bx_u16(v, 4, 0); if (n && n < 256 && bx_u32(v, 18, 0) >= 6 + 16 * n && bx_in(v, bx_u32(v, 18, 0), bx_u32(v, 14, 0)) && bx_u32(v, 14, 0)) { bx_idset(d, "ico", bx_u16(v, 2, 0) == 1 ? "Windows icon" : "Windows cursor", bx_u16(v, 2, 0) == 1 ? "ico" : "cur", "image/vnd.microsoft.icon", "image", 3); return; } }
    if (bx_u8(v, 0) == 0x47 && bx_u8(v, 188) == 0x47 && bx_u8(v, 376) == 0x47 && v.n >= 564) { bx_idset(d, "mpegts", "MPEG transport stream", "ts", "video/mp2t", "video", 3); return; }
    if (bx_u16(v, 0, 1) == 0x0B77 && v.n > 8) { bx_idset(d, "", "AC-3 audio", "ac3", "audio/ac3", "audio", 1); return; }
    if ((bx_u16(v, 0, 1) & 0xFFF6) == 0xFFF0 && v.n > 8) { const uint32_t l = (bx_u32(v, 3, 1) >> 13) & 0x1FFF; if (l > 7 && (bx_u16(v, l, 1) & 0xFFF6) == 0xFFF0) { bx_idset(d, "adts", "AAC audio (ADTS)", "aac", "audio/aac", "audio", 3); return; } }
    { int a, b, c, k, h; const uint32_t l = bx_mpa(v, 0, &a, &b, &c, &k, &h); if (l && bx_mpa(v, l, &a, &b, &c, &k, &h)) { bx_idset(d, "mp3", b == 3 ? "MP3 audio" : "MPEG audio", "mp3", "audio/mpeg", "audio", 3); return; } }
    if (bx_der_ok(v)) { bx_idset(d, "der", "DER data (certificate, key or other ASN.1)", "der", "application/pkix-cert", "security", 2); return; }
    { const unsigned m = bx_u16(v, 0, 0), n = bx_u16(v, 2, 0); if ((m == 0x8664 || m == 0x14c || m == 0xaa64) && n && n < 5000 && !bx_u16(v, 16, 0) && bx_in(v, 20, 40ull * n) && bx_u32(v, 8, 0) <= v.n && bx_u32(v, 20 + 20, 0) <= v.n) { bx_idset(d, "coff", "COFF object", "obj", "", "program", 2); return; } }
    if (bx_u32(v, 0, 0) >> 16 == 0x0A0D && v.n > 16) { char nm[100]; const unsigned m = bx_u16(v, 0, 0); snprintf(nm, sizeof nm, "Python bytecode (magic %u%s)", m, m >= 3390 && m < 3700 ? ", Python 3.7 or newer" : ""); bx_idset(d, "pyc", nm, "pyc", "application/x-python-code", "program", 2); return; }
    { const unsigned c = bx_u16(v, 0, 1); if ((c == 0x7801 || c == 0x789C || c == 0x78DA || c == 0x785E) && v.n > 8) { size_t got, on; uint8_t *t = bx_dup(v, 0, 4096, 4096, &got); if (t) { uint8_t *o = inflate_dyn(t, got, 1, 1 << 16, 1, &on); bx_free(t); free(o); if (on > 32) { bx_idset(d, "zlib", "zlib stream", "zz", "application/zlib", "archive", 2); return; } } } }
    if (bx_ident_text(v, d)) return;
    uint64_t h[256]; const int k = bx_hist(v, 0, v.n > 4u << 20 ? 4u << 20 : v.n, h); const double e = bx_hent(h);
    char nm[160]; if (k == 1) { int c = 0; while (!h[c]) c++; snprintf(nm, sizeof nm, "unknown: every byte is 0x%02x", c); } else snprintf(nm, sizeof nm, "unknown binary data, entropy %.2f of 8%s", e, e > 7.9 && v.n > 4096 ? " (compressed or encrypted)" : e < 1 ? " (almost empty)" : "");
    bx_idset(d, "", nm, "", "application/octet-stream", "unknown", 1);
}
/* assinaturas boas para procurar no meio de um arquivo (acao carve): as de 4 bytes ou mais, no comeco do formato */
static int bx_sig_scan(const BxSig *s) { return s->n >= 4 && s->off == 0 && s->id[0] && strcmp(s->id, "pem") && strcmp(s->id, "gguf") && strcmp(s->id, "sfnt"); }
#undef S
