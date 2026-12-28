/* ---------- tools/dissect.c: Dissect, a analise de arquivos bit a bit de src/forensic/ como ferramenta do agente (docs/forensic.md) ----------
 * Uma ferramenta so, com action. So le o arquivo. KATANA_FORENSIC=0 desliga e tira a ferramenta da lista. */
static int bx_off(void) { const char *e = getenv("KATANA_FORENSIC"); return e && atoi(e) == 0; }
static const char CT_DISSECT_DESC[] =
    "Analyses any file bit by bit, read-only: executables (ELF, PE, Mach-O), objects, archives, images and their metadata, audio and video containers, "
    "documents, partition tables and file systems of disk images, memory dumps. Actions: identify (default: format by content, sha256, entropy), "
    "dissect (every field with offset, size and value; part narrows it), at (what the byte at offset belongs to), map (regions and unexplained bytes), "
    "hex, strings, entropy, find (bytes like \"4d 5a ?? 00\" or text), carve (files hidden inside), diff (with other), disasm (x86 and arm64; symbol, "
    "addr or offset), struct (read a new format from a description in spec). member opens a file inside a package (a!!b for nested). "
    "Long output is paged: from and limit.";
static const char CT_DISSECT_PROPS[] =
    "\"path\": {\"type\": \"string\", \"description\": \"The file to analyse\"}, "
    "\"action\": {\"type\": \"string\", \"description\": \"identify, dissect, at, map, hex, strings, entropy, find, carve, diff, disasm or struct\"}, "
    "\"part\": {\"type\": \"string\", \"description\": \"For dissect: one group by name, or all\"}, "
    "\"member\": {\"type\": \"string\", \"description\": \"A member of a zip, tar, ar, gzip or zlib package\"}, "
    "\"other\": {\"type\": \"string\", \"description\": \"For diff: the second file\"}, "
    "\"pattern\": {\"type\": \"string\", \"description\": \"For find and strings\"}, "
    "\"spec\": {\"type\": \"string\", \"description\": \"For struct: the description, like struct h { magic: bytes[4] n: u32 items: u16[n] }\"}, "
    "\"format\": {\"type\": \"string\", \"description\": \"Force a format reader\"}, "
    "\"arch\": {\"type\": \"string\", \"description\": \"For disasm of raw bytes: x86-64, x86, x86-16 or arm64\"}, "
    "\"symbol\": {\"type\": \"string\", \"description\": \"For disasm: a function name\"}, "
    "\"addr\": {\"type\": \"string\", \"description\": \"For disasm: a virtual address (0x accepted)\"}, "
    "\"offset\": {\"type\": \"string\", \"description\": \"Start offset (0x accepted)\"}, "
    "\"size\": {\"type\": \"string\", \"description\": \"Bytes to read from offset\"}, "
    "\"from\": {\"type\": \"integer\", \"description\": \"First output line (paging)\"}, "
    "\"limit\": {\"type\": \"integer\", \"description\": \"Output lines (default 80)\"}, "
    "\"min\": {\"type\": \"integer\", \"description\": \"Minimum length for strings; window for entropy\"}";
static const char CT_DISSECT_REQ[] = "\"path\"";
static void ct_dissect(const char *js, const char *end, char *out, size_t cap) {
    if (bx_off()) { snprintf(out, cap, "error: Dissect is turned off (KATANA_FORENSIC=0). Unset KATANA_FORENSIC to use it."); return; }
    static const char *const keys[] = {"path", "action", "part", "member", "other", "pattern", "spec", "format", "arch", "symbol", "offset", "size", "addr"};
    char *v[13]; for (int i = 0; i < 13; i++) v[i] = ct_str(js, end, keys[i]);
    BxReq r; memset(&r, 0, sizeof r);
    r.path = v[0]; r.action = v[1]; r.part = v[2]; r.member = v[3]; r.other = v[4]; r.pattern = v[5]; r.spec = v[6]; r.format = v[7]; r.arch = v[8]; r.symbol = v[9]; r.offset = v[10]; r.size = v[11]; r.addr = v[12];
    r.from = (long)ct_int(js, end, "from", 0); r.limit = (long)ct_int(js, end, "limit", 0); r.min = (long)ct_int(js, end, "min", 0);
    bx_run(&r, out, cap);
    for (int i = 0; i < 13; i++) free(v[i]);
}
