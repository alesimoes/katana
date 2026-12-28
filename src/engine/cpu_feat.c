/* ---------- o que a CPU tem, lido em tempo de execucao (incluido por base.c, antes do pool) ----------
   Uma leitura so, na primeira chamada de cpu_feat(). O binario e compilado para um piso (AVX2 no x86, NEON no ARM);
   o que passa do piso (AVX-512, AVX-VNNI, DotProd, I8MM, SVE) so e usado por funcoes com o atributo target e so depois
   de conferido aqui.
   x86: CPUID folhas 1, 7.0 e 7.1, e XCR0 (o sistema precisa salvar o estado YMM/ZMM para a extensao valer).
        AVX-VNNI (folha 7.1, EAX bit 4) e o VNNI de 256 bits em codificacao VEX dos Intel hibridos, que nao tem AVX-512.
   aarch64 (Linux): getauxval(AT_HWCAP/AT_HWCAP2).
   Nucleos (Linux): quais CPUs logicas sao de desempenho (P) e quais de eficiencia (E): /sys/devices/cpu_core e
        cpu_atom nos Intel hibridos, cpu_capacity no ARM; so as CPUs em que o processo pode rodar (sched_getaffinity).
   KATANA_CPU_OFF=nome,nome desliga extensoes pelo nome (avx512, avx512vnni, avx512vbmi, avxvnni, dotprod, i8mm, sve,
   hybrid): serve para exercitar numa maquina o caminho de outra. */
#if defined(__linux__)
#include <sys/syscall.h>      /* afinidade pela chamada de sistema direta (o katana nao define _GNU_SOURCE) */
#endif
#if defined(__aarch64__) && defined(__linux__)
#include <sys/auxv.h>
#endif
#if (defined(__x86_64__) || defined(__i386__)) && defined(__GNUC__)
#include <cpuid.h>
#define CPUF_X86 1
#endif

#define CPUF_MAXCPU 1024
typedef struct {
    int init;
    /* x86 */
    int avx2, fma, avx512, avx512vnni, avx512vbmi, avxvnni;     /* avx512 = F+BW+VL com o estado ZMM salvo pelo sistema */
    /* ARM */
    int neon, dotprod, i8mm, sve;
    /* nucleos */
    int hybrid;             /* ha CPUs P e E entre as permitidas */
    int ncpu;               /* CPUs logicas permitidas */
    int np, ne;             /* nucleos fisicos P e E (uma CPU logica por nucleo) */
    int nplog;              /* CPUs logicas P */
    uint8_t kind[CPUF_MAXCPU];      /* 0 = fora, 1 = P, 2 = E */
    uint8_t first[CPUF_MAXCPU];     /* 1 = primeira CPU logica do seu nucleo fisico */
} CpuFeat;
static CpuFeat cpuf_v;

static int cpuf_off(const char *name) {
    const char *e = getenv("KATANA_CPU_OFF");
    const size_t n = strlen(name);
    while (e && *e) {
        const char *c = strchr(e, ',');
        const size_t l = c ? (size_t)(c - e) : strlen(e);
        if (l == n && memcmp(e, name, n) == 0) return 1;
        e = c ? c + 1 : NULL;
    }
    return 0;
}

#if defined(__linux__)
static int cpuf_readfile(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    const size_t n = fread(out, 1, cap - 1, f);
    fclose(f);
    out[n] = 0;
    return n > 0;
}
/* lista do sysfs ("0-7,16,18-19") -> marca v em dst[cpu] */
static void cpuf_marklist(const char *s, uint8_t *dst, uint8_t v) {
    while (*s) {
        char *end;
        const long a = strtol(s, &end, 10);
        if (end == s) break;
        long b = a;
        if (*end == '-') { s = end + 1; b = strtol(s, &end, 10); }
        for (long c = a; c <= b; c++) if (c >= 0 && c < CPUF_MAXCPU) dst[c] = v;
        s = *end == ',' ? end + 1 : end;
        if (*end != ',') break;
    }
}
static void cpuf_cores(CpuFeat *f) {
    uint8_t *allowed = calloc(CPUF_MAXCPU, 1), *cls = calloc(CPUF_MAXCPU, 1);
    char buf[4096], path[128];
    unsigned long set[CPUF_MAXCPU / (8 * sizeof(unsigned long))];
    const int wb = (int)(8 * sizeof(unsigned long));
    memset(set, 0, sizeof set);
    if (!allowed || !cls) { free(allowed); free(cls); return; }
    if (syscall(__NR_sched_getaffinity, 0, sizeof set, set) > 0) {
        for (int c = 0; c < CPUF_MAXCPU; c++) if ((set[c / wb] >> (c % wb)) & 1) allowed[c] = 1;
    } else {
        const long n = sysconf(_SC_NPROCESSORS_ONLN);
        for (long c = 0; c < n && c < CPUF_MAXCPU; c++) allowed[c] = 1;
    }
    /* classes: Intel hibrido pelos dois dispositivos de PMU; senao pela capacidade relativa (ARM) */
    int have = 0;
    if (cpuf_readfile("/sys/devices/cpu_core/cpus", buf, sizeof buf)) { cpuf_marklist(buf, cls, 1); have = 1; }
    if (cpuf_readfile("/sys/devices/cpu_atom/cpus", buf, sizeof buf)) { cpuf_marklist(buf, cls, 2); have = 1; }
    if (!have) {
        long cap[CPUF_MAXCPU / 4], top = 0;       /* cpu_capacity so existe no ARM/RISC-V; ate 256 CPUs */
        for (int c = 0; c < CPUF_MAXCPU / 4; c++) {
            cap[c] = 0;
            if (!allowed[c]) continue;
            snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpu_capacity", c);
            if (cpuf_readfile(path, buf, sizeof buf)) cap[c] = atol(buf);
            if (cap[c] > top) top = cap[c];
        }
        /* P = pelo menos 60% da maior capacidade (num ARM de tres niveis junta o nucleo principal e os grandes) */
        for (int c = 0; c < CPUF_MAXCPU / 4; c++) if (allowed[c] && top > 0) cls[c] = cap[c] * 5 >= top * 3 ? 1 : 2;
    }
    for (int c = 0; c < CPUF_MAXCPU; c++) {
        if (!allowed[c]) continue;
        f->kind[c] = cls[c] == 2 ? 2 : 1;       /* sem informacao: P */
        f->ncpu++;
        /* primeira CPU logica do nucleo: a primeira permitida da lista de irmas */
        int first = 1;
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", c);
        if (cpuf_readfile(path, buf, sizeof buf)) {
            uint8_t *sib = calloc(CPUF_MAXCPU, 1);
            if (sib) {
                cpuf_marklist(buf, sib, 1);
                for (int o = 0; o < c; o++) if (sib[o] && allowed[o]) { first = 0; break; }
                free(sib);
            }
        }
        f->first[c] = (uint8_t)first;
        if (f->kind[c] == 1) { f->nplog++; if (first) f->np++; } else if (first) f->ne++;
    }
    f->hybrid = f->np > 0 && f->ne > 0 && !cpuf_off("hybrid");
    if (!f->hybrid) {       /* tudo uma classe so */
        for (int c = 0; c < CPUF_MAXCPU; c++) if (f->kind[c] == 2) { f->kind[c] = 1; f->nplog++; }
        f->np += f->ne; f->ne = 0;
    }
    free(allowed); free(cls);
}
#endif

static const CpuFeat *cpu_feat(void) {
    CpuFeat *f = &cpuf_v;
    if (f->init) return f;
#ifdef CPUF_X86
    unsigned a = 0, b = 0, c = 0, d = 0;
    const unsigned maxleaf = __get_cpuid_max(0, NULL);
    unsigned long long xcr0 = 0;
    if (maxleaf >= 1) {
        __cpuid_count(1, 0, a, b, c, d);
        const int osxsave = (c >> 27) & 1, avx = (c >> 28) & 1;
        if (osxsave) { unsigned lo, hi; __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0)); xcr0 = ((unsigned long long)hi << 32) | lo; }
        const int ymm = avx && (xcr0 & 0x6) == 0x6, zmm = ymm && (xcr0 & 0xE6) == 0xE6;
        f->fma = ymm && ((c >> 12) & 1);
        if (maxleaf >= 7) {
            unsigned a1 = 0, b1 = 0, c1 = 0, d1 = 0;
            __cpuid_count(7, 0, a, b, c, d);
            f->avx2 = ymm && ((b >> 5) & 1);
            f->avx512 = zmm && ((b >> 16) & 1) && ((b >> 30) & 1) && ((b >> 31) & 1) && !cpuf_off("avx512");
            f->avx512vnni = f->avx512 && ((c >> 11) & 1) && !cpuf_off("avx512vnni");
            f->avx512vbmi = f->avx512 && ((c >> 1) & 1) && !cpuf_off("avx512vbmi");
            if (a >= 1) {       /* EAX da folha 7.0 = maior subfolha */
                __cpuid_count(7, 1, a1, b1, c1, d1);
                f->avxvnni = f->avx2 && ((a1 >> 4) & 1) && !cpuf_off("avxvnni");
            }
            (void)b1; (void)c1; (void)d1;
        }
    }
#endif
#if defined(__aarch64__)
    f->neon = 1;        /* AdvSIMD e obrigatorio no AArch64 de aplicacao */
#if defined(__linux__)
    const unsigned long h1 = getauxval(AT_HWCAP), h2 = getauxval(AT_HWCAP2);
    f->dotprod = ((h1 >> 20) & 1) && !cpuf_off("dotprod");      /* HWCAP_ASIMDDP */
    f->sve = ((h1 >> 22) & 1) && !cpuf_off("sve");              /* HWCAP_SVE */
    f->i8mm = ((h2 >> 13) & 1) && !cpuf_off("i8mm");            /* HWCAP2_I8MM */
#else
    /* fora do Linux: so o que a compilacao ja exige */
#ifdef __ARM_FEATURE_DOTPROD
    f->dotprod = 1;
#endif
#ifdef __ARM_FEATURE_MATMUL_INT8
    f->i8mm = 1;
#endif
#endif
#endif
#if defined(__linux__)
    cpuf_cores(f);
#endif
    f->init = 1;
    return f;
}

/* uma linha com o que foi lido (katana lbtest e o relatorio de hardware) */
static void cpu_feat_print(FILE *o) {
    const CpuFeat *f = cpu_feat();
    fprintf(o, "cpu:%s%s%s%s%s%s%s%s%s%s; %d CPUs logicas", f->avx2 ? " avx2" : "", f->fma ? " fma" : "", f->avx512 ? " avx512" : "",
            f->avx512vnni ? " avx512vnni" : "", f->avx512vbmi ? " avx512vbmi" : "", f->avxvnni ? " avxvnni" : "", f->neon ? " neon" : "",
            f->dotprod ? " dotprod" : "", f->i8mm ? " i8mm" : "", f->sve ? " sve" : "", f->ncpu);
    if (f->hybrid) fprintf(o, ", hibrida: %d nucleos P (%d logicas) e %d nucleos E", f->np, f->nplog, f->ne);
    else if (f->np) fprintf(o, ", %d nucleos", f->np);
    fprintf(o, "\n");
}

#if defined(__linux__)
/* prende a thread que chama as CPUs logicas da classe (1 = P, 2 = E); sem CPU da classe nao faz nada */
static void cpu_feat_bind(int kind) {
    const CpuFeat *f = cpu_feat();
    unsigned long set[CPUF_MAXCPU / (8 * sizeof(unsigned long))];
    const int wb = (int)(8 * sizeof(unsigned long));
    int n = 0;
    memset(set, 0, sizeof set);
    for (int c = 0; c < CPUF_MAXCPU; c++) if (f->kind[c] == kind) { set[c / wb] |= 1ul << (c % wb); n++; }
    if (n) syscall(__NR_sched_setaffinity, 0, sizeof set, set);
}
#endif
