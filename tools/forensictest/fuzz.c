/* rawdis: uma linha por instrucao, "deslocamento tamanho texto"; bytes invalidos andam 1 (x86) ou 4 (AArch64) */
static int rawdis_main(const char *arch, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    static uint8_t b[64 << 20]; const size_t n = fread(b, 1, sizeof b, f); fclose(f); char t[256]; const int a64 = !strcmp(arch, "a64"), bits = !strcmp(arch, "x86_32") ? 32 : !strcmp(arch, "x86_16") ? 16 : 64;
    for (size_t o = 0; o < n;) { const int k = a64 ? bx_a64_one(b + o, n - o, o, t, sizeof t) : bx_x86_one(b + o, n - o, o, bits, t, sizeof t); printf("%zx\t%s\n", o, t); o += k ? (size_t)k : a64 ? 4 : 1; }
    return 0;
}
static int fuzz_main(int a, char **b) { (void)a; (void)b; return 0; }
