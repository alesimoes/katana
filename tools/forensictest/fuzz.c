/* rawdis: uma linha por instrucao, "deslocamento tamanho texto"; bytes invalidos andam 1 (x86) ou 4 (AArch64) */
static int rawdis_main(const char *arch, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    static uint8_t b[64 << 20]; const size_t n = fread(b, 1, sizeof b, f); fclose(f); char t[256]; const int a64 = !strcmp(arch, "a64"), bits = !strcmp(arch, "x86_32") ? 32 : !strcmp(arch, "x86_16") ? 16 : 64;
    for (size_t o = 0; o < n;) { const int k = a64 ? bx_a64_one(b + o, n - o, o, t, sizeof t) : bx_x86_one(b + o, n - o, o, bits, t, sizeof t); printf("%zx\t%s\n", o, t); o += k ? (size_t)k : a64 ? 4 : 1; }
    return 0;
}
/* fuzz <rodadas> <semente> <arquivo...>: cada rodada estraga uma copia de um arquivo (bytes, campos de 2/4/8 com valores extremos,
 * cortes, trechos copiados) e chama todas as acoes. O que interessa e nao cair nem travar: rode com os sanitizadores. */
static uint64_t fz_s;
static uint64_t fz_rnd(void) { fz_s ^= fz_s << 13; fz_s ^= fz_s >> 7; fz_s ^= fz_s << 17; return fz_s; }
static int fuzz_main(int argc, char **argv) {      /* argv: rodadas semente arquivos */
    const long rounds = atol(argv[0]); fz_s = strtoull(argv[1], NULL, 10) * 2654435761u + 1; const int nf = argc - 2;
    if (nf <= 0) return 2;
    static uint8_t buf[4 << 20]; static char out[1 << 17];
    char path[512]; snprintf(path, sizeof path, "%s/fuzz-%d.bin", getenv("TMPDIR") ? getenv("TMPDIR") : ".", (int)getpid());
    static const char *const acts[] = {"identify", "dissect", "at", "map", "hex", "strings", "entropy", "find", "carve", "diff", "disasm", "struct"};
    static const char *const archs[] = {NULL, "x86-64", "x86", "x86-16", "arm64"};
    for (long r = 0; r < rounds; r++) {
        FILE *f = fopen(argv[2 + fz_rnd() % (uint64_t)nf], "rb"); if (!f) return 1;
        size_t n = fread(buf, 1, fz_rnd() % 3 ? 1u << 16 : sizeof buf, f); fclose(f);
        const int hits = 1 + (int)(fz_rnd() % 24);
        for (int h = 0; h < hits && n > 8; h++) {
            const uint64_t k = fz_rnd() % 6; const size_t o = (size_t)(fz_rnd() % (fz_rnd() & 1 && n > 512 ? 512 : n - 8));
            static const uint64_t ext[] = {0, 1, 0x7F, 0xFF, 0x7FFF, 0xFFFF, 0x7FFFFFFF, 0xFFFFFFFF, 0x80000000, UINT64_MAX, UINT64_MAX - 8, 0x10000};
            if (k == 0) buf[o] ^= (uint8_t)(1u << (fz_rnd() & 7));
            else if (k == 1) buf[o] = (uint8_t)fz_rnd();
            else if (k < 4) { uint64_t x = fz_rnd() & 1 ? ext[fz_rnd() % (sizeof ext / sizeof *ext)] : fz_rnd() % (n + 16); memcpy(buf + o, &x, (size_t)(2 << (fz_rnd() % 3))); }
            else if (k == 4) n = 8 + (size_t)(fz_rnd() % n);
            else { const size_t a = (size_t)(fz_rnd() % (n - 8)), l = 1 + (size_t)(fz_rnd() % 8); memmove(buf + o, buf + a, l); }
        }
        f = fopen(path, "wb"); if (!f) return 1; fwrite(buf, 1, n, f); fclose(f);
        for (size_t a = 0; a < sizeof acts / sizeof *acts; a++) {
            BxReq q; memset(&q, 0, sizeof q); q.action = acts[a]; q.path = path; char num[32];
            if (!strcmp(acts[a], "at")) { snprintf(num, sizeof num, "%zu", n ? (size_t)(fz_rnd() % n) : 0); q.offset = num; }
            if (!strcmp(acts[a], "find")) q.pattern = "4d 5a ?? 00";
            if (!strcmp(acts[a], "diff")) q.other = argv[2];
            if (!strcmp(acts[a], "disasm")) { q.arch = archs[fz_rnd() % 5]; if (fz_rnd() & 1) q.symbol = "main"; q.size = "4096"; }
            if (!strcmp(acts[a], "struct")) q.spec = "struct h { magic: bytes[4] n: u32 m: u16 items: u8[n] rest: u32[m] }";
            if (!strcmp(acts[a], "dissect") && fz_rnd() % 4 == 0) q.part = "all";
            if (!strcmp(acts[a], "dissect") && fz_rnd() % 4 == 0) q.format = BX_DIS[fz_rnd() % (uint64_t)BX_NDIS].id;
            if (fz_rnd() % 5 == 0) q.member = "a";
            if (getenv("FZ_TRACE")) fprintf(stderr, "r=%ld %s format=%s\n", r, acts[a], q.format ? q.format : "-");
            bx_run(&q, out, fz_rnd() % 7 ? sizeof out : 600);
        }
        if (r % 100 == 99) fprintf(stderr, "fuzz: %ld rodadas\n", r + 1);
    }
    remove(path); printf("fuzz: %ld rodadas, %d arquivos, sem queda\n", rounds, nf);
    return 0;
}
