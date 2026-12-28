/* ---------- defense/av_bin.c: analise estatica de executaveis (ELF, PE, Mach-O) ----------
 * So le a estrutura; nada e carregado nem executado. Os sinais sao de FORMA (empacotado, trecho gravavel e executavel, entrada fora do
 * codigo, dados colados no fim): um programa legitimo empacotado ou protegido tambem os tem, por isso valem pouco sozinhos. */
static void av_sym(const char *lib, const char *fn);      /* av_ind.c: so guardam quando op=analyze pediu */
static void av_need(const char *lib);
static void av_ord(void);
#define AV_IN(off, len) ((uint64_t)(off) <= n && (uint64_t)(len) <= n - (uint64_t)(off))
static uint64_t av_e(const uint8_t *p, int sz, int be) { uint64_t v = 0; for (int i = 0; i < sz; i++) v |= (uint64_t)p[i] << 8 * (be ? sz - 1 - i : i); return v; }
static const char *av_name8(const uint8_t *p, int max, char *o) { int i = 0; for (; i < max && p[i]; i++) o[i] = p[i] < 32 || p[i] > 126 ? '?' : (char)p[i]; o[i] = 0; return o; }
static void av_overlay(AvRes *r, const uint8_t *p, size_t n, uint64_t end) {
    if (end >= n || n - end < 4096) return;
    const size_t k = n - (size_t)end; const double h = av_entropy(p + end, k > 1 << 20 ? 1 << 20 : k);
    AV_FACT(r, "  %zu bytes after the end of the program (entropy %.2f)\n", k, h);
    if (h > 7.8 && k > 16384) av_hit(r, 8, 0, "appended-data", "%zu bytes of compressed or encrypted data after the end of the program (installers have it too)", k);
}
static void av_elf(AvRes *r, const uint8_t *p, size_t n) {
    if (n < 52) { av_hit(r, 5, 0, "damaged-elf", "ELF header cut short"); return; }
    const int w = p[4] == 2, be = p[5] == 2, A = w ? 8 : 4;
    if (w && n < 64) return;
    const int type = (int)av_e(p + 16, 2, be), mach = (int)av_e(p + 18, 2, be);
    const uint64_t entry = av_e(p + 24, A, be), pho = av_e(p + 24 + A, A, be), sho = av_e(p + 24 + 2 * A, A, be); const uint8_t *q = p + 24 + 3 * A + 4;
    const int phe = (int)av_e(q + 2, 2, be), phn = (int)av_e(q + 4, 2, be), she = (int)av_e(q + 6, 2, be), shn = (int)av_e(q + 8, 2, be), shs = (int)av_e(q + 10, 2, be);
    AV_FACT(r, "ELF %d-bit %s-endian, type %s, machine %d, entry 0x%llx, %d segments, %d sections\n", w ? 64 : 32, be ? "big" : "little",
            type == 1 ? "object or kernel module" : type == 2 ? "executable" : type == 3 ? "shared or position-independent" : type == 4 ? "core dump" : "?", mach, (unsigned long long)entry, phn, shn);
    if (type == 4) return;
    uint64_t end = 0, eseg_end = 0; int nload = 0, eload = -1, lastx = 0, interp = 0; char ip[128] = "";
    for (int i = 0; i < phn && phe >= (w ? 56 : 32) && AV_IN(pho + (uint64_t)i * (unsigned)phe, phe); i++) {
        const uint8_t *h = p + pho + (uint64_t)i * (unsigned)phe; const unsigned t = (unsigned)av_e(h, 4, be), fl = (unsigned)av_e(h + (w ? 4 : 24), 4, be);
        const uint64_t off = av_e(h + (w ? 8 : 4), A, be), va = av_e(h + (w ? 16 : 8), A, be), fs = av_e(h + (w ? 32 : 16), A, be), ms = av_e(h + (w ? 40 : 20), A, be);
        if (t == 3 && AV_IN(off, fs) && fs && fs < sizeof ip) { memcpy(ip, p + off, fs); ip[fs] = 0; interp = 1; }
        if (t == 0x6474e551u && (fl & 1)) av_hit(r, 8, 0, "executable-stack", "asks for an executable stack");
        if (t != 1) continue;
        if (off + fs > off && off + fs > end) end = off + fs;
        lastx = fl & 1;
        if ((fl & 3) == 3) av_hit(r, 20, 0, "writable-code", "a segment is writable and executable at the same time (packers and self-modifying code)");
        if (entry && entry >= va && entry - va < ms) { eload = nload; eseg_end = va + ms; if (fl & 2) av_hit(r, 15, 0, "entry-in-writable", "starts in a writable segment"); }
        if ((fl & 1) && AV_IN(off, fs) && fs > 8192) { const double e = av_entropy(p + off, (size_t)fs); AV_FACT(r, "  executable segment %d: %llu bytes, entropy %.2f\n", nload, (unsigned long long)fs, e); if (e > 7.3) av_hit(r, 25, 0, "packed-code", "the code is compressed or encrypted (entropy %.2f): the real program only appears in memory", e); }
        nload++;
    }
    (void)eseg_end;
    if (interp) { AV_FACT(r, "  loader %s\n", AV_CLEAN(ip)); if (strncmp(ip, "/lib", 4) && strncmp(ip, "/usr/lib", 8) && strncmp(ip, "/system", 7) && strncmp(ip, "/nix/", 5) && strncmp(ip, "/libexec", 8) && strncmp(ip, "/usr/libexec", 12)) av_hit(r, 25, 0, "odd-loader", "asks for a loader outside the system folders: %s", ip); }
    if (type == 2 || type == 3) {
        if (entry && nload && eload < 0) av_hit(r, 20, 0, "entry-outside", "the entry point is outside every segment");
        if (nload > 2 && eload == nload - 1 && lastx) av_hit(r, 30, 0, "entry-in-last-segment", "starts in the last segment, where file-infecting viruses append themselves (some packers and linkers too)");
    }
    long u = av_ifind(p, n > 4096 ? 4096 : n, "UPX!"); if (u >= 0) av_hit(r, 15, 0, "upx", "packed with UPX (legitimate programs use it too; unpack a copy to look inside)");
    /* secoes */
    uint64_t tb = 0, te = 0; int symtab = 0, modinfo = 0, nimp = 0, now = 0; const uint64_t sh0 = sho + (uint64_t)shs * (unsigned)she;
    if (sho && she >= (w ? 64 : 40) && shn && AV_IN(sh0, she)) {
        const uint64_t so = av_e(p + sh0 + (w ? 24 : 16), A, be), sz = av_e(p + sh0 + (w ? 32 : 20), A, be);
        if ((uint64_t)shn * (unsigned)she + sho > end) end = (uint64_t)shn * (unsigned)she + sho;
        for (int i = 0; i < shn && AV_IN(sho + (uint64_t)i * (unsigned)she, she); i++) {
            const uint8_t *h = p + sho + (uint64_t)i * (unsigned)she; const uint64_t nm = av_e(h, 4, be), t = av_e(h + 4, 4, be), va = av_e(h + (w ? 16 : 12), A, be), off = av_e(h + (w ? 24 : 16), A, be), s = av_e(h + (w ? 32 : 20), A, be);
            char nb[40] = ""; if (nm < sz && AV_IN(so + nm, 1)) av_name8(p + so + nm, (int)(n - so - nm < 32 ? n - so - nm : 32), nb);
            if (t == 2) symtab = 1;
            if (t != 8 && AV_IN(off, s) && off + s > end) end = off + s;
            if (!strcmp(nb, ".text")) { tb = va; te = va + s; }
            if (!strcmp(nb, ".modinfo")) modinfo = 1;
            const uint64_t lk = av_e(h + (w ? 40 : 24), 4, be), ho = sho + lk * (unsigned)she; if ((t != 11 && t != 6) || lk >= (uint64_t)shn || !AV_IN(off, s) || !AV_IN(ho, she)) continue;      /* simbolos importados e a secao dinamica */
            const uint64_t to = av_e(p + ho + (w ? 24 : 16), A, be), tz = av_e(p + ho + (w ? 32 : 20), A, be); if (!AV_IN(to, tz)) continue;
            char f[260];
            if (t == 11) { const int es = w ? 24 : 16; for (uint64_t k = 1; k < s / (unsigned)es && k < 100000; k++) { const uint8_t *y = p + off + k * (unsigned)es; const uint64_t st = av_e(y, 4, be); if (av_e(y + (w ? 6 : 14), 2, be) || !st || st >= tz) continue; nimp++; av_sym("", av_name8(p + to + st, (int)(tz - st < 250 ? tz - st : 250), f)); } }
            else for (uint64_t k = 0; k + 2 * (unsigned)A <= s && k < 1 << 16; k += 2 * (unsigned)A) {
                const uint64_t tag = av_e(p + off + k, A, be), v = av_e(p + off + k + A, A, be); if (!tag) break;
                if (tag == 24 || (tag == 30 && (v & 8))) now = 1;
                if ((tag != 1 && tag != 15 && tag != 29) || v >= tz) continue;
                av_name8(p + to + v, (int)(tz - v < 250 ? tz - v : 250), f);
                if (tag == 1) av_need(f); else { AV_FACT(r, "  searches libraries in %s\n", f); if (strstr(f, "/tmp") || strstr(f, "/dev/shm") || (*f && *f != '/' && *f != '$')) av_hit(r, 20, 0, "odd-rpath", "looks for its libraries in a temporary or relative folder: %s", f); }
            }
        }
        if (type != 1 && te && entry && eload >= 0 && (entry < tb || entry >= te)) av_hit(r, 25, 0, "entry-outside-text", "the entry point is not in the .text section: code may have been inserted after the build");
    } else if (type != 1 && !sho) av_hit(r, 10, 0, "no-sections", "the section table was removed");
    AV_FACT(r, "  symbols: %s; %s\n", symtab ? "kept" : "stripped", interp ? "dynamic" : "no loader (static or library)");
    if (nimp || now) AV_FACT(r, "  %d functions imported%s\n", nimp, now ? ", addresses fixed at start" : "");
    if (modinfo) av_hit(r, 5, 0, "kernel-module", "a kernel module: it runs with full power over the machine; outside /lib/modules, find out who put it there");
    if (end) av_overlay(r, p, n, end);
}

/* ---- PE ---- */
typedef struct { uint32_t va, vs, raw, rs, fl; char nm[12]; } AvSec;
static long av_rva(const AvSec *s, int ns, uint32_t rva, size_t n) { for (int i = 0; i < ns; i++) { const uint32_t sz = s[i].rs; if (rva >= s[i].va && rva - s[i].va < sz) { const uint64_t o = (uint64_t)s[i].raw + (rva - s[i].va); return o < n ? (long)o : -1; } } return -1; }
static void av_pe(AvRes *r, const uint8_t *p, size_t n) {
    if (n < 64) return;
    const uint32_t pe = av_u32(p + 60); if (!AV_IN(pe, 24) || memcmp(p + pe, "PE\0\0", 4)) { AV_FACT(r, "MZ program without a PE header (DOS)\n"); return; }
    const uint8_t *c = p + pe + 4, *o = c + 20; const int ns = (int)av_u16(c + 2), os = (int)av_u16(c + 16), ch = (int)av_u16(c + 18); const uint32_t ts = av_u32(c + 4);
    if (!AV_IN(pe + 24, os) || os < 96) { av_hit(r, 10, 0, "damaged-pe", "PE header cut short"); return; }
    const int plus = av_u16(o) == 0x20b, dd = plus ? 112 : 96; const uint32_t ep = av_u32(o + 16), ndir = av_u32(o + dd - 4);
    #define AV_DIR(i, k) ((uint32_t)(i) < ndir && dd + 8 * (i) + 8 <= os ? av_u32(o + dd + 8 * (i) + (k)) : 0u)
    AvSec s[96]; int m = 0; uint64_t end = 0;
    for (int i = 0; i < ns && m < 96 && AV_IN((uint64_t)pe + 24 + (unsigned)os + 40u * (unsigned)i, 40); i++) { const uint8_t *h = p + pe + 24 + os + 40 * i; AvSec *x = &s[m++]; av_name8(h, 8, x->nm); x->vs = av_u32(h + 8); x->va = av_u32(h + 12); x->rs = av_u32(h + 16); x->raw = av_u32(h + 20); x->fl = av_u32(h + 36); if (x->rs && (uint64_t)x->raw + x->rs > end) end = (uint64_t)x->raw + x->rs; }
    char d[40]; av_date(ts, d, sizeof d);
    AV_FACT(r, "PE %s, %s, machine 0x%x, %d sections, entry 0x%x, build date in the file %s%s%s\n", plus ? "64-bit" : "32-bit", ch & 0x2000 ? "library (DLL)" : "program", av_u16(c), ns, ep, d, AV_DIR(14, 0) ? ", .NET" : "", AV_DIR(4, 0) ? ", carries a digital signature (NOT verified here)" : ", no digital signature");
    int es = -1;
    for (int i = 0; i < m; i++) {
        const double e = AV_IN(s[i].raw, s[i].rs) && s[i].rs > 1024 ? av_entropy(p + s[i].raw, s[i].rs) : 0; const int x = (s[i].fl & 0x20000000u) != 0, wr = (s[i].fl & 0x80000000u) != 0;
        AV_FACT(r, "  section %-8s %8u bytes  entropy %.2f %s%s\n", s[i].nm, s[i].rs, e, x ? "executable " : "", wr ? "writable" : "");
        if (ep >= s[i].va && ep - s[i].va < (s[i].vs > s[i].rs ? s[i].vs : s[i].rs)) es = i;
        if (x && wr) av_hit(r, 20, 0, "writable-code", "section %s is writable and executable at the same time (packers and self-modifying code)", s[i].nm);
        if (x && e > 7.2) av_hit(r, 25, 0, "packed-code", "section %s holds compressed or encrypted code (entropy %.2f): the real program only appears in memory", s[i].nm, e);
        static const char *const pk[] = {"UPX0", "UPX1", ".aspack", ".adata", ".petite", ".MPRESS1", ".MPRESS2", ".vmp0", ".vmp1", ".themida", ".enigma1", ".nsp0", "FSG!", "PEC2", ".packed", ".kkrunchy", NULL};
        for (int k = 0; pk[k]; k++) if (!strncasecmp(s[i].nm, pk[k], strlen(pk[k]))) av_hit(r, 15, 0, "packer", "section %s is from a packer or protector (legitimate programs use them too)", s[i].nm);
    }
    if (ep && es < 0) av_hit(r, 15, 0, "entry-outside", "the entry point is outside every section");
    if (es > 0 && es == m - 1 && m > 2) av_hit(r, 25, 0, "entry-in-last-section", "starts in the last section (%s), where file-infecting viruses append themselves", s[es].nm);
    if (AV_DIR(9, 0)) { AV_FACT(r, "  has TLS callbacks area (code that can run before the entry point)\n"); }
    /* importacoes */
    int dlls = 0, fn = 0, late = 0; long io = AV_DIR(1, 0) ? av_rva(s, m, AV_DIR(1, 0), n) : -1;
    for (; io >= 0 && AV_IN(io, 20) && dlls < 256; io += 20) {
        const uint32_t nm = av_u32(p + io + 12); uint32_t th = av_u32(p + io); if (!th) th = av_u32(p + io + 16);
        if (!nm) break;
        dlls++; char b[80] = "?"; const long no = av_rva(s, m, nm, n); if (no >= 0) av_name8(p + no, (int)(n - (size_t)no < 70 ? n - (size_t)no : 70), b);
        int k = 0; const int A = plus ? 8 : 4;
        for (long t = av_rva(s, m, th, n); t >= 0 && AV_IN(t, A) && k < 4096; t += A, k++) {
            const uint64_t v = plus ? av_u64(p + t) : av_u32(p + t); if (!v) break;
            if (v >> (plus ? 63 : 31)) { av_ord(); continue; }
            const long f = av_rva(s, m, (uint32_t)v, n); if (f >= 0 && AV_IN(f + 2, 1)) { char fb[260]; av_sym(b, av_name8(p + f + 2, (int)(n - (size_t)f - 2 < 250 ? n - (size_t)f - 2 : 250), fb)); }
            if (f >= 0 && AV_IN(f + 2, 16) && (!memcmp(p + f + 2, "GetProcAddress", 14) || !memcmp(p + f + 2, "LoadLibrary", 11))) late |= p[f + 2] == 'G' ? 1 : 2;
        }
        fn += k; AV_FACT(r, "  imports %d functions from %s\n", k, b);
    }
    if (late == 3 && fn <= 12 && !AV_DIR(14, 0)) av_hit(r, 20, 0, "hidden-imports", "declares only %d functions, among them the two that fetch others at run time: it hides what it uses (usual in packed programs)", fn);
    if (AV_DIR(4, 0) && (uint64_t)AV_DIR(4, 0) + AV_DIR(4, 4) > end) end = (uint64_t)AV_DIR(4, 0) + AV_DIR(4, 4);      /* a assinatura fica no fim e nao e dado colado */
    /* dados de quem construiu, protecoes e programa dentro do programa */
    const uint32_t dc = av_u16(o + 70); AV_FACT(r, "  protections: %s, %s, %s%s\n", dc & 0x40 ? "random address" : "FIXED address", dc & 0x100 ? "data is not executable" : "data MAY be executable", dc & 0x4000 ? "guarded calls" : "no guarded calls", ts > 1 && (long long)ts > (long long)time(NULL) + 86400 ? "; the build date is in the future (false, or a reproducible build)" : "");
    if (AV_DIR(0, 0)) { const long x = av_rva(s, m, AV_DIR(0, 0), n); if (x >= 0 && AV_IN(x, 40)) { const long nx = av_rva(s, m, av_u32(p + x + 12), n); char b[80] = "?"; if (nx >= 0) av_name8(p + nx, (int)(n - (size_t)nx < 70 ? n - (size_t)nx : 70), b); AV_FACT(r, "  exports %u functions as %s\n", av_u32(p + x + 24), b); } }
    if (AV_DIR(6, 0)) { const long x = av_rva(s, m, AV_DIR(6, 0), n); for (uint32_t i = 0; x >= 0 && i < AV_DIR(6, 4) / 28 && i < 16 && AV_IN((uint64_t)x + 28 * i, 28); i++) { const uint8_t *h = p + x + 28 * i; const uint32_t at = av_u32(h + 24); if (av_u32(h + 12) == 2 && AV_IN(at, 28) && !memcmp(p + at, "RSDS", 4)) { char b[260]; av_name8(p + at + 24, (int)(n - at - 24 < 250 ? n - at - 24 : 250), b); AV_FACT(r, "  path of the author's debug file: %s\n", b); } } }
    if (AV_DIR(2, 0) && av_ifind(p, n, "requireAdministrator") >= 0) AV_FACT(r, "  asks for administrator power when it starts\n");
    int in = 0; uint64_t first = 0; for (const uint8_t *q = p + 64; (q = memchr(q, 'M', n - (size_t)(q - p))) && in < 50; q++) { const uint64_t at = (uint64_t)(q - p); if (!AV_IN(at, 64)) break; if (q[1] != 'Z') continue; const uint32_t e2 = av_u32(q + 60); if (e2 >= 64 && e2 < 4096 && AV_IN(at + e2, 24) && !memcmp(q + e2, "PE\0\0", 4)) { if (!in++) first = at; } }
    if (in) av_hit(r, 10, 0, "program-inside", "%d other program(s) inside, the first at offset %llu (installers have them too; Dissect action=carve lists them)", in, (unsigned long long)first);
    #undef AV_DIR
    if (end) av_overlay(r, p, n, end);
}

/* ---- Mach-O ---- */
static void av_macho1(AvRes *r, const uint8_t *p, size_t n) {
    if (n < 32) return;
    const uint32_t mg = av_u32(p); const int be = mg == 0xCEFAEDFEu || mg == 0xCFFAEDFEu, w = mg == 0xFEEDFACFu || mg == 0xCFFAEDFEu;
    const uint32_t nc = (uint32_t)av_e(p + 16, 4, be), ft = (uint32_t)av_e(p + 12, 4, be); uint64_t o = w ? 32 : 28; int sig = 0, enc = 0;
    AV_FACT(r, "Mach-O %d-bit, cpu 0x%x, file type %u, %u commands\n", w ? 64 : 32, (unsigned)av_e(p + 4, 4, be), ft, nc);
    for (uint32_t i = 0; i < nc && i < 4096 && AV_IN(o, 8); i++) {
        const uint8_t *c = p + o; const uint32_t cmd = (uint32_t)av_e(c, 4, be) & 0x7FFFFFFFu, sz = (uint32_t)av_e(c + 4, 4, be); if (sz < 8 || !AV_IN(o, sz)) { av_hit(r, 10, 0, "damaged-macho", "load commands do not fit in the file"); break; }
        if (cmd == (w ? 0x19u : 1u) && sz >= (w ? 72u : 56u)) {
            const int A = w ? 8 : 4; const uint64_t off = av_e(c + 24 + 2 * A, A, be), fs = av_e(c + 24 + 3 * A, A, be); const unsigned ip = (unsigned)av_e(c + 28 + 4 * A, 4, be); char nm[20]; av_name8(c + 8, 16, nm);
            const double e = AV_IN(off, fs) && fs > 8192 ? av_entropy(p + off, (size_t)fs) : 0; AV_FACT(r, "  segment %-12s %10llu bytes entropy %.2f protection %u\n", nm, (unsigned long long)fs, e, ip);
            if ((ip & 6) == 6) av_hit(r, 20, 0, "writable-code", "segment %s is writable and executable at the same time", nm);
            if ((ip & 4) && e > 7.3) av_hit(r, 25, 0, "packed-code", "segment %s holds compressed or encrypted code (entropy %.2f)", nm, e);
        }
        if (cmd == 2 && sz >= 24) {      /* tabela de simbolos: os sem endereco vem de fora */
            const uint64_t yo = av_e(c + 8, 4, be), yn = av_e(c + 12, 4, be), so = av_e(c + 16, 4, be), sn = av_e(c + 20, 4, be); const int es = w ? 16 : 12;
            if (AV_IN(so, sn)) for (uint64_t k = 0; k < yn && k < 200000 && AV_IN(yo + k * (unsigned)es, es); k++) { const uint8_t *y = p + yo + k * (unsigned)es; const uint64_t st = av_e(y, 4, be); char f[260]; if ((y[4] & 0x0e) || !(y[4] & 1) || (y[4] & 0xe0) || !st || st >= sn) continue; av_sym("", av_name8(p + so + st, (int)(sn - st < 250 ? sn - st : 250), f)); }
        }
        if (cmd == 0x1d) sig = 1;
        if ((cmd == 0x21 || cmd == 0x2c) && sz >= 20 && av_e(c + 16, 4, be)) enc = 1;
        if ((cmd == 0xc || cmd == 0x18 || cmd == 0x1f) && sz > 24) { const uint32_t so = (uint32_t)av_e(c + 8, 4, be); if (so < sz) { char l[200]; av_name8(c + so, (int)(sz - so < 190 ? sz - so : 190), l); av_need(l); AV_FACT(r, "  library %s\n", l); if (!strncmp(l, "/tmp/", 5) || !strncmp(l, "/private/tmp/", 13) || !strncmp(l, "/Users/", 7)) av_hit(r, 25, 0, "odd-library", "loads a library from a user or temporary folder: %s", l); } }
        o += sz;
    }
    if (!sig && ft == 2) av_hit(r, 5, 0, "unsigned", "no code signature area (a signature, when present, is NOT verified here)");
    if (enc) av_hit(r, 5, 0, "encrypted-segment", "has a segment marked as encrypted (normal in store applications)");
}
static void av_macho(AvRes *r, const uint8_t *p, size_t n) {
    if (n < 8) return;
    if (av_u32(p) != 0xBEBAFECAu) { av_macho1(r, p, n); return; }
    const uint32_t k = (uint32_t)av_e(p + 4, 4, 1); AV_FACT(r, "universal Mach-O with %u parts\n", k);
    for (uint32_t i = 0; i < k && i < 16 && AV_IN(8 + 20u * i, 20); i++) { const uint64_t o = av_e(p + 8 + 20 * i + 8, 4, 1), s = av_e(p + 8 + 20 * i + 12, 4, 1); if (AV_IN(o, s) && s >= 32 && (av_u32(p + o) & 0xFEFFFFFFu) != 0xBEBAFECAu) av_macho1(r, p + o, (size_t)s); }
}
