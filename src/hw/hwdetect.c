/* ---------- deteccao do hardware desta maquina (ferramenta Hardware, `katana hardware`) ----------
 * Le o que o processador e o sistema declaram e diz o que isso implica para quem vai escrever codigo:
 *   CPU      x86: CPUID (fabricante, familia, extensoes) + XGETBV (o que o sistema habilitou);
 *            aarch64: getauxval(AT_HWCAP/AT_HWCAP2), prctl(PR_SVE_GET_VL), /proc/cpuinfo
 *   nucleos  sysfs do Linux: nucleos fisicos, threads, classes de nucleo (P/E, big.LITTLE), caches por classe
 *   memoria  /proc/meminfo, tamanho de pagina, paginas grandes, nos NUMA
 *   GPUs     sysfs (/sys/class/drm), /proc/driver/nvidia, e os limites pelo Vulkan
 * O Vulkan aqui so cria a instancia e le propriedades (vkGetPhysicalDevice*): nenhum dispositivo logico e criado,
 * nada e alocado na placa. KATANA_HW_VULKAN=0 desliga essa parte.
 * Depende so da libc e do cabecalho do Vulkan: compila sozinho com -DHW_STANDALONE (tools/hwtest/run.sh usa isso
 * para rodar a parte de aarch64 em emulacao).
 * Fora do Linux so a parte de CPUID e a do Vulkan funcionam (caches pelo CPUID, sem classes de nucleo nem NUMA). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#ifndef VULKAN_H_
#define VK_NO_PROTOTYPES
#include "vulkan/vulkan.h"
#endif
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <dlfcn.h>
#include <dirent.h>
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define HWD_X86 1
#ifdef _MSC_VER
#include <intrin.h>
#include <immintrin.h>
static void hwd_cpuid(unsigned leaf, unsigned sub, unsigned r[4]) { int t[4]; __cpuidex(t, (int)leaf, (int)sub); for (int i = 0; i < 4; i++) r[i] = (unsigned)t[i]; }
static unsigned long long hwd_xgetbv0(void) { return _xgetbv(0); }
#else
#include <cpuid.h>
static void hwd_cpuid(unsigned leaf, unsigned sub, unsigned r[4]) { __cpuid_count(leaf, sub, r[0], r[1], r[2], r[3]); }
static unsigned long long hwd_xgetbv0(void) { unsigned a, d; __asm__ volatile("xgetbv" : "=a"(a), "=d"(d) : "c"(0)); return ((unsigned long long)d << 32) | a; }
#endif
#endif
#if defined(__aarch64__) && defined(__linux__)
#include <sys/auxv.h>
#include <sys/prctl.h>
#endif

typedef struct { int level; char type; int kb, line, ways, sharers; } HwdCache;      /* type: D, I ou U (unificado) */
typedef struct { char key[40], label[40]; int cpus, cores, max_mhz, first_cpu, ncache; HwdCache cache[8]; } HwdClass;
typedef struct {
    char name[128], driver[32]; unsigned vendor, device; int type;      /* type: VkPhysicalDeviceType, -1 se so veio do sysfs */
    unsigned api, wg_size[3], wg_inv, shared_bytes, push_bytes, subgroup; uint64_t storage_range, vram;
    int fp16, int8, int16, int64, fp64, has_limits;
} HwdGpu;
typedef struct {
    char arch[16], vendor[20], brand[96], uarch[64];
    int family, model, stepping, hybrid, zen;
    char feats[1400], off[300];             /* extensoes utilizaveis; presentes mas nao habilitadas pelo sistema */
    int logical, cores, packages, sve_bits, sme_bits;
    HwdClass cls[6]; int ncls;
    long page_kb; uint64_t ram_kb, avail_kb; char thp[24]; int numa;
    HwdGpu gpu[8]; int ngpu; char vk_note[160];
} HwdInfo;

/* saida de texto com limite: nunca passa de cap */
typedef struct { char *p; size_t n, cap; } HwdOut;
static void hwd_p(HwdOut *o, const char *fmt, ...) {
    if (o->n + 1 >= o->cap) return;
    va_list ap; va_start(ap, fmt);
    const int k = vsnprintf(o->p + o->n, o->cap - o->n, fmt, ap);
    va_end(ap);
    if (k > 0) { o->n += (size_t)k; if (o->n >= o->cap) o->n = o->cap - 1; }
}
static int hwd_has(const HwdInfo *h, const char *f) {
    const size_t l = strlen(f);
    for (const char *p = h->feats; (p = strstr(p, f)) != NULL; p += l)
        if ((p == h->feats || p[-1] == ' ') && (p[l] == ' ' || !p[l])) return 1;
    return 0;
}
static void hwd_feat(char *list, size_t cap, const char *f) {
    const size_t n = strlen(list);
    if (n + strlen(f) + 2 < cap) snprintf(list + n, cap - n, "%s%s", n ? " " : "", f);
}
#ifdef __linux__
/* primeira linha de um arquivo pequeno (sysfs), sem a quebra; 0 se nao abre */
static int hwd_read(const char *path, char *out, size_t cap) {
    FILE *f = fopen(path, "r"); out[0] = 0;
    if (!f) return 0;
    if (!fgets(out, (int)cap, f)) out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return 1;
}
static long hwd_readl(const char *path, long def) {
    char b[64]; if (!hwd_read(path, b, sizeof b) || !b[0]) return def;
    return strtol(b, NULL, 0);
}
/* lista do sysfs ("0-3,8,10-11"): quantas CPUs tem (cpu < 0) ou se contem cpu */
static int hwd_list(const char *s, int cpu) {
    int n = 0;
    while (*s) {
        char *e; const long a = strtol(s, &e, 10); long b = a;
        if (e == s) break;
        if (*e == '-') { s = e + 1; b = strtol(s, &e, 10); }
        if (cpu >= 0 && cpu >= a && cpu <= b) return 1;
        n += (int)(b - a + 1);
        if (*e != ',') break;
        s = e + 1;
    }
    return cpu >= 0 ? 0 : n;
}
#endif

/* ---- x86: CPUID ---- */
#ifdef HWD_X86
/* folha, subfolha, registrador (0 = EAX ... 3 = EDX), bit, nome (os nomes do /proc/cpuinfo do Linux), grupo de estado:
 * 0 = nenhum, 1 = AVX (XCR0 bits 1 e 2), 2 = AVX-512 (XCR0 bits 5, 6 e 7, alem de 1 e 2), 3 = AMX (XCR0 bits 17 e 18).
 * Posicoes dos bits: Intel SDM vol. 2A, instrucao CPUID; o teste (tools/hwtest/run.sh) confere a lista contra as flags do Linux. */
static const struct { unsigned leaf, sub; int reg, bit; const char *name; int grp; } HWD_X86F[] = {
    {1, 0, 3, 26, "sse2", 0}, {1, 0, 2, 0, "sse3", 0}, {1, 0, 2, 9, "ssse3", 0}, {1, 0, 2, 19, "sse4_1", 0}, {1, 0, 2, 20, "sse4_2", 0},
    {1, 0, 2, 23, "popcnt", 0}, {1, 0, 2, 1, "pclmulqdq", 0}, {1, 0, 2, 25, "aes", 0}, {1, 0, 2, 22, "movbe", 0},
    {1, 0, 2, 28, "avx", 1}, {1, 0, 2, 12, "fma", 1}, {1, 0, 2, 29, "f16c", 1},
    {7, 0, 1, 5, "avx2", 1}, {7, 0, 1, 3, "bmi1", 0}, {7, 0, 1, 8, "bmi2", 0}, {7, 0, 1, 19, "adx", 0}, {7, 0, 1, 29, "sha_ni", 0},
    {7, 0, 1, 9, "erms", 0}, {7, 0, 3, 4, "fsrm", 0}, {7, 0, 2, 8, "gfni", 0}, {7, 0, 2, 9, "vaes", 1}, {7, 0, 2, 10, "vpclmulqdq", 1},
    {7, 1, 0, 4, "avx_vnni", 1}, {7, 1, 0, 23, "avx_ifma", 1}, {7, 1, 3, 4, "avx_vnni_int8", 1},
    {7, 0, 1, 16, "avx512f", 2}, {7, 0, 1, 17, "avx512dq", 2}, {7, 0, 1, 28, "avx512cd", 2}, {7, 0, 1, 30, "avx512bw", 2}, {7, 0, 1, 31, "avx512vl", 2},
    {7, 0, 1, 21, "avx512ifma", 2}, {7, 0, 2, 1, "avx512vbmi", 2}, {7, 0, 2, 6, "avx512_vbmi2", 2}, {7, 0, 2, 11, "avx512_vnni", 2},
    {7, 0, 2, 12, "avx512_bitalg", 2}, {7, 0, 2, 14, "avx512_vpopcntdq", 2}, {7, 0, 3, 8, "avx512_vp2intersect", 2},
    {7, 0, 3, 23, "avx512_fp16", 2}, {7, 1, 0, 5, "avx512_bf16", 2},
    {7, 0, 3, 24, "amx_tile", 3}, {7, 0, 3, 25, "amx_int8", 3}, {7, 0, 3, 22, "amx_bf16", 3},
};
/* caches pelo CPUID: folha 4 (Intel) ou 8000001D (AMD, so com TopologyExtensions); os campos vem menos um.
 * Usado quando nao ha sysfs. */
static int hwd_x86_caches(int amd, HwdCache *c, int max) {
    int n = 0; unsigned r[4];
    if (amd) { hwd_cpuid(0x80000001u, 0, r); if (!((r[2] >> 22) & 1)) return 0; }
    for (unsigned i = 0; i < 16 && n < max; i++) {
        hwd_cpuid(amd ? 0x8000001Du : 4u, i, r);
        const unsigned t = r[0] & 31;
        if (!t) break;
        c[n].level = (int)((r[0] >> 5) & 7); c[n].type = t == 1 ? 'D' : t == 2 ? 'I' : 'U';
        c[n].line = (int)(r[1] & 0xfff) + 1; c[n].ways = (int)((r[1] >> 22) & 0x3ff) + 1;
        c[n].kb = (int)(((uint64_t)c[n].ways * (((r[1] >> 12) & 0x3ff) + 1) * (unsigned)c[n].line * ((uint64_t)r[2] + 1)) >> 10);
        c[n].sharers = (int)((r[0] >> 14) & 0xfff) + 1;
        n++;
    }
    return n;
}
static void hwd_x86(HwdInfo *h) {
    unsigned r[4], maxl, maxe;
    snprintf(h->arch, sizeof h->arch, sizeof(void *) == 8 ? "x86_64" : "x86");
    hwd_cpuid(0, 0, r); maxl = r[0];
    memcpy(h->vendor, &r[1], 4); memcpy(h->vendor + 4, &r[3], 4); memcpy(h->vendor + 8, &r[2], 4); h->vendor[12] = 0;
    hwd_cpuid(0x80000000u, 0, r); maxe = r[0];
    if (maxe >= 0x80000004u) {
        unsigned b[12];
        for (unsigned i = 0; i < 3; i++) hwd_cpuid(0x80000002u + i, 0, b + 4 * i);
        memcpy(h->brand, b, 48); h->brand[48] = 0;
        char *s = h->brand; while (*s == ' ') s++;
        memmove(h->brand, s, strlen(s) + 1);
    }
    hwd_cpuid(1, 0, r);
    h->stepping = (int)(r[0] & 15); h->model = (int)((r[0] >> 4) & 15); h->family = (int)((r[0] >> 8) & 15);
    if (h->family == 15) h->family += (int)((r[0] >> 20) & 0xff);
    if (h->family >= 6) h->model += (int)((r[0] >> 16) & 15) << 4;
    const int osxsave = (r[2] >> 27) & 1;
    const unsigned long long xcr0 = osxsave ? hwd_xgetbv0() : 0;
    const int en[4] = { 1, (xcr0 & 6) == 6, (xcr0 & 0xe6) == 0xe6, (xcr0 & 0x60000) == 0x60000 };
    unsigned max7 = 0;
    if (maxl >= 7) { hwd_cpuid(7, 0, r); max7 = r[0]; h->hybrid = (r[3] >> 15) & 1; }
    for (size_t i = 0; i < sizeof HWD_X86F / sizeof HWD_X86F[0]; i++) {
        if (HWD_X86F[i].leaf > maxl || (HWD_X86F[i].leaf == 7 && HWD_X86F[i].sub > max7)) continue;
        hwd_cpuid(HWD_X86F[i].leaf, HWD_X86F[i].sub, r);
        if (!((r[HWD_X86F[i].reg] >> HWD_X86F[i].bit) & 1)) continue;
        if (en[HWD_X86F[i].grp]) hwd_feat(h->feats, sizeof h->feats, HWD_X86F[i].name);
        else hwd_feat(h->off, sizeof h->off, HWD_X86F[i].name);
    }
    /* geracao Zen pela familia e modelo: as mesmas faixas de arch/x86/kernel/cpu/amd.c do Linux */
    const int amd = !strcmp(h->vendor, "AuthenticAMD") || !strcmp(h->vendor, "HygonGenuine"), m = h->model;
    if (amd && h->family == 0x17) { h->zen = m >= 0x30 ? 2 : 1; snprintf(h->uarch, sizeof h->uarch, "family 17h (Zen, Zen+ or Zen 2)"); }
    else if (amd && h->family == 0x19) {
        h->zen = (m >= 0x10 && m <= 0x1f) || (m >= 0x60 && m <= 0xaf) ? 4 : 3;
        snprintf(h->uarch, sizeof h->uarch, "Zen %d (family 19h)", h->zen);
    } else if (amd && h->family == 0x1a) {
        if (m <= 0x2f || (m >= 0x40 && m <= 0x4f) || (m >= 0x60 && m <= 0x7f) || (m >= 0xd0 && m <= 0xd7)) { h->zen = 5; snprintf(h->uarch, sizeof h->uarch, "Zen 5 (family 1Ah)"); }
        else { h->zen = 6; snprintf(h->uarch, sizeof h->uarch, "family 1Ah, newer than Zen 5"); }
    }
    if (!h->ncls) {      /* sem sysfs: uma classe so */
        h->ncls = 1; snprintf(h->cls[0].label, sizeof h->cls[0].label, "cores"); h->cls[0].cpus = h->logical;
    }
    for (int i = 0; i < h->ncls; i++) if (!h->cls[i].ncache) h->cls[i].ncache = hwd_x86_caches(amd, h->cls[i].cache, 8);
}
#endif

/* ---- aarch64 no Linux: hwcaps ---- */
#if defined(__aarch64__) && defined(__linux__)
/* bits de AT_HWCAP e AT_HWCAP2: arch/arm64/include/uapi/asm/hwcap.h do Linux (https://docs.kernel.org/arch/arm64/elf_hwcaps.html) */
static const struct { int word, bit; const char *name; } HWD_A64F[] = {
    {1, 1, "asimd"}, {1, 3, "aes"}, {1, 4, "pmull"}, {1, 6, "sha2"}, {1, 7, "crc32"}, {1, 8, "atomics"}, {1, 9, "fphp"}, {1, 10, "asimdhp"},
    {1, 20, "asimddp"}, {1, 22, "sve"}, {2, 1, "sve2"}, {2, 13, "i8mm"}, {2, 14, "bf16"}, {2, 23, "sme"},
};
/* implementador e numero da peca (MIDR) -> nome: arch/arm64/include/asm/cputype.h do Linux (conferido em 2026-12-27) */
static const struct { unsigned part; const char *name; } HWD_ARMPART[] = {
    {0xD03, "Cortex-A53"}, {0xD04, "Cortex-A35"}, {0xD05, "Cortex-A55"}, {0xD07, "Cortex-A57"}, {0xD08, "Cortex-A72"}, {0xD09, "Cortex-A73"},
    {0xD0A, "Cortex-A75"}, {0xD0B, "Cortex-A76"}, {0xD0C, "Neoverse N1"}, {0xD0D, "Cortex-A77"}, {0xD40, "Neoverse V1"}, {0xD41, "Cortex-A78"},
    {0xD44, "Cortex-X1"}, {0xD46, "Cortex-A510"}, {0xD47, "Cortex-A710"}, {0xD48, "Cortex-X2"}, {0xD49, "Neoverse N2"}, {0xD4B, "Cortex-A78C"},
    {0xD4C, "Cortex-X1C"}, {0xD4D, "Cortex-A715"}, {0xD4E, "Cortex-X3"}, {0xD4F, "Neoverse V2"}, {0xD80, "Cortex-A520"}, {0xD81, "Cortex-A720"},
    {0xD82, "Cortex-X4"}, {0xD84, "Neoverse V3"}, {0xD85, "Cortex-X925"}, {0xD87, "Cortex-A725"}, {0xD8E, "Neoverse N3"}, {0xD8F, "Cortex-A320"},
};
static void hwd_a64(HwdInfo *h) {
    snprintf(h->arch, sizeof h->arch, "aarch64");
    const unsigned long c1 = getauxval(AT_HWCAP), c2 = getauxval(AT_HWCAP2);
    for (size_t i = 0; i < sizeof HWD_A64F / sizeof HWD_A64F[0]; i++)
        if (((HWD_A64F[i].word == 1 ? c1 : c2) >> HWD_A64F[i].bit) & 1) hwd_feat(h->feats, sizeof h->feats, HWD_A64F[i].name);
    if (hwd_has(h, "sve")) { const int v = prctl(51 /* PR_SVE_GET_VL */); if (v > 0) h->sve_bits = (v & 0xffff /* PR_SVE_VL_LEN_MASK */) * 8; }
    if (hwd_has(h, "sme")) { const int v = prctl(64 /* PR_SME_GET_VL */); if (v > 0) h->sme_bits = (v & 0xffff) * 8; }
    /* /proc/cpuinfo: implementador e peca de cada CPU; o nome vai para o rotulo da classe que comeca nessa CPU */
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char ln[400]; int cpu = -1; unsigned impl = 0;
        while (fgets(ln, sizeof ln, f)) {
            const char *v = strchr(ln, ':'); if (!v) continue;
            v++;
            if (!strncmp(ln, "processor", 9)) cpu = atoi(v);
            else if (!strncmp(ln, "CPU implementer", 15)) {
                impl = (unsigned)strtoul(v, NULL, 0);
                if (!h->vendor[0]) snprintf(h->vendor, sizeof h->vendor, impl == 0x41 ? "Arm" : impl == 0x51 ? "Qualcomm" : impl == 0x61 ? "Apple" : impl == 0x46 ? "Fujitsu" :
                                            impl == 0xC0 ? "Ampere" : impl == 0x48 ? "HiSilicon" : impl == 0x4E ? "NVIDIA" : "implementer 0x%02x", impl);
            } else if (!strncmp(ln, "CPU part", 8)) {
                const unsigned part = (unsigned)strtoul(v, NULL, 0); char nm[40]; snprintf(nm, sizeof nm, "part 0x%03x", part);
                if (impl == 0x41) for (size_t i = 0; i < sizeof HWD_ARMPART / sizeof HWD_ARMPART[0]; i++) if (HWD_ARMPART[i].part == part) snprintf(nm, sizeof nm, "%s", HWD_ARMPART[i].name);
                for (int i = 0; i < h->ncls; i++) if (h->cls[i].first_cpu == cpu) snprintf(h->cls[i].label, sizeof h->cls[i].label, "%s", nm);
                if (!h->brand[0]) snprintf(h->brand, sizeof h->brand, "%s", nm);
            }
        }
        fclose(f);
    }
    h->hybrid = h->ncls > 1;
}
#endif

/* ---- Linux: nucleos, classes, caches, memoria, NUMA ---- */
#ifdef __linux__
static void hwd_linux_topology(HwdInfo *h) {
    char online[256], p[200], b[256], core_l[256] = "", atom_l[256] = "";
    if (!hwd_read("/sys/devices/system/cpu/online", online, sizeof online)) return;
    h->logical = hwd_list(online, -1);
    hwd_read("/sys/devices/cpu_core/cpus", core_l, sizeof core_l);      /* Intel hibrido: o kernel separa os nucleos P e E em dois PMUs */
    hwd_read("/sys/devices/cpu_atom/cpus", atom_l, sizeof atom_l);
    char (*seen)[24] = calloc(4096, 24); int nseen = 0;                 /* nucleos fisicos ja contados: "pacote:lista de threads" */
    int pk[64], npk = 0;
    for (int cpu = 0; cpu < 4096 && seen; cpu++) {
        if (!hwd_list(online, cpu)) continue;
        char key[40], label[40];
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpu_capacity", cpu);
        const long cap = hwd_readl(p, -1);
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu);
        const long mhz = hwd_readl(p, 0) / 1000;
        if (atom_l[0] && hwd_list(atom_l, cpu)) { snprintf(key, sizeof key, "E"); snprintf(label, sizeof label, "E-cores"); }
        else if (atom_l[0] && core_l[0]) { snprintf(key, sizeof key, "P"); snprintf(label, sizeof label, "P-cores"); }
        else if (cap >= 0) { snprintf(key, sizeof key, "cap%ld", cap); snprintf(label, sizeof label, "capacity %ld", cap); }
        else { snprintf(key, sizeof key, "all"); snprintf(label, sizeof label, "cores"); }
        int ci = -1;
        for (int i = 0; i < h->ncls; i++) if (!strcmp(h->cls[i].key, key)) ci = i;
        if (ci < 0) {
            if (h->ncls >= 6) continue;
            ci = h->ncls++; HwdClass *c = &h->cls[ci];
            snprintf(c->key, sizeof c->key, "%s", key); snprintf(c->label, sizeof c->label, "%s", label); c->first_cpu = cpu;
            for (int k = 0; k < 8 && c->ncache < 8; k++) {
                HwdCache *q = &c->cache[c->ncache];
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/level", cpu, k);
                if ((q->level = (int)hwd_readl(p, 0)) <= 0) break;
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/type", cpu, k);
                hwd_read(p, b, sizeof b); q->type = b[0] == 'D' ? 'D' : b[0] == 'I' ? 'I' : 'U';
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/size", cpu, k);
                hwd_read(p, b, sizeof b); q->kb = atoi(b) * (strchr(b, 'M') ? 1024 : 1);
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/coherency_line_size", cpu, k);
                q->line = (int)hwd_readl(p, 0);
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/ways_of_associativity", cpu, k);
                q->ways = (int)hwd_readl(p, 0);
                snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cache/index%d/shared_cpu_list", cpu, k);
                hwd_read(p, b, sizeof b); q->sharers = hwd_list(b, -1);
                c->ncache++;
            }
        }
        HwdClass *c = &h->cls[ci];
        c->cpus++; if (mhz > c->max_mhz) c->max_mhz = (int)mhz;
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/topology/physical_package_id", cpu);
        const int pkg = (int)hwd_readl(p, 0);
        int kp = 0; for (int i = 0; i < npk; i++) if (pk[i] == pkg) kp = 1;
        if (!kp && npk < 64) pk[npk++] = pkg;
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", cpu);
        if (!hwd_read(p, b, sizeof b)) snprintf(b, sizeof b, "%d", cpu);
        char id[24]; snprintf(id, sizeof id, "%d:%.18s", pkg, b);
        int dup = 0; for (int i = 0; i < nseen; i++) if (!strcmp(seen[i], id)) { dup = 1; break; }
        if (!dup) { if (nseen < 4096) snprintf(seen[nseen++], 24, "%s", id); c->cores++; h->cores++; }
    }
    free(seen);
    if (h->ncls == 1) snprintf(h->cls[0].label, sizeof h->cls[0].label, "cores");
    h->packages = npk ? npk : 1;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char ln[200];
        while (fgets(ln, sizeof ln, f)) {
            if (!strncmp(ln, "MemTotal:", 9)) h->ram_kb = strtoull(ln + 9, NULL, 10);
            else if (!strncmp(ln, "MemAvailable:", 13)) h->avail_kb = strtoull(ln + 13, NULL, 10);
        }
        fclose(f);
    }
    h->page_kb = sysconf(_SC_PAGESIZE) / 1024;
    if (hwd_read("/sys/kernel/mm/transparent_hugepage/enabled", b, sizeof b)) {
        const char *s = strchr(b, '['); if (s) snprintf(h->thp, sizeof h->thp, "%.*s", (int)strcspn(s + 1, "]"), s + 1);
    }
    if (hwd_read("/sys/devices/system/node/online", b, sizeof b)) h->numa = hwd_list(b, -1);
}
/* placas pelo sysfs: fabricante, driver, nome (NVIDIA: /proc/driver/nvidia), memoria (amdgpu) */
static void hwd_linux_gpus(HwdInfo *h) {
    DIR *d = opendir("/sys/class/drm"); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && h->ngpu < 8) {
        if (strncmp(e->d_name, "card", 4) || strchr(e->d_name, '-')) continue;
        char p[400], b[256]; HwdGpu *g = &h->gpu[h->ngpu]; memset(g, 0, sizeof *g); g->type = -1;
        snprintf(p, sizeof p, "/sys/class/drm/%.60s/device/vendor", e->d_name);
        if (!hwd_read(p, b, sizeof b)) continue;
        g->vendor = (unsigned)strtoul(b, NULL, 16);
        snprintf(p, sizeof p, "/sys/class/drm/%.60s/device/device", e->d_name);
        g->device = (unsigned)hwd_readl(p, 0);
        snprintf(p, sizeof p, "/sys/class/drm/%.60s/device/driver", e->d_name);
        const ssize_t k = readlink(p, b, sizeof b - 1);
        if (k > 0) { b[k] = 0; const char *s = strrchr(b, '/'); snprintf(g->driver, sizeof g->driver, "%.30s", s ? s + 1 : b); }
        snprintf(p, sizeof p, "/sys/class/drm/%.60s/device/mem_info_vram_total", e->d_name);
        const long long vr = hwd_read(p, b, sizeof b) ? atoll(b) : 0;
        if (vr > 0) g->vram = (uint64_t)vr;
        if (g->vendor == 0x10de) {      /* o nome do modelo: /proc/driver/nvidia/gpus/<endereco PCI>/information */
            snprintf(p, sizeof p, "/sys/class/drm/%.60s/device", e->d_name);
            const ssize_t k2 = readlink(p, b, sizeof b - 1);
            if (k2 > 0) {
                b[k2] = 0; const char *s = strrchr(b, '/'); char q[400], ln[200];
                snprintf(q, sizeof q, "/proc/driver/nvidia/gpus/%.60s/information", s ? s + 1 : b);
                FILE *f = fopen(q, "r");
                if (f) {
                    while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "Model:", 6)) { const char *v = ln + 6; while (*v == ' ' || *v == '\t') v++; snprintf(g->name, sizeof g->name, "%.*s", (int)strcspn(v, "\n"), v); }
                    fclose(f);
                }
            }
        }
        h->ngpu++;
    }
    closedir(d);
}
#endif

/* ---- GPUs pelo Vulkan: so instancia e propriedades, nenhum dispositivo logico ---- */
static void *hwd_vk_sym(void *lib, const char *n) {
#ifdef _WIN32
    return (void *)GetProcAddress((HMODULE)lib, n);
#else
    return dlsym(lib, n);
#endif
}
static void hwd_vulkan(HwdInfo *h) {
    const char *sw = getenv("KATANA_HW_VULKAN");
    if (sw && atoi(sw) == 0) { snprintf(h->vk_note, sizeof h->vk_note, "Vulkan limits not read (KATANA_HW_VULKAN=0)."); return; }
#ifdef _WIN32
    void *lib = (void *)LoadLibraryA("vulkan-1.dll");
#else
    void *lib = dlopen("libvulkan.so.1", RTLD_NOW);
    if (!lib) lib = dlopen("libvulkan.so", RTLD_NOW);
#endif
    if (!lib) { snprintf(h->vk_note, sizeof h->vk_note, "Vulkan loader not found: GPU limits unknown."); return; }
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)hwd_vk_sym(lib, "vkCreateInstance");
    PFN_vkDestroyInstance destroy = (PFN_vkDestroyInstance)hwd_vk_sym(lib, "vkDestroyInstance");
    PFN_vkEnumeratePhysicalDevices enumerate = (PFN_vkEnumeratePhysicalDevices)hwd_vk_sym(lib, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties props = (PFN_vkGetPhysicalDeviceProperties)hwd_vk_sym(lib, "vkGetPhysicalDeviceProperties");
    PFN_vkGetPhysicalDeviceMemoryProperties memp = (PFN_vkGetPhysicalDeviceMemoryProperties)hwd_vk_sym(lib, "vkGetPhysicalDeviceMemoryProperties");
    PFN_vkGetPhysicalDeviceFeatures feats = (PFN_vkGetPhysicalDeviceFeatures)hwd_vk_sym(lib, "vkGetPhysicalDeviceFeatures");
    PFN_vkGetPhysicalDeviceProperties2 props2 = (PFN_vkGetPhysicalDeviceProperties2)hwd_vk_sym(lib, "vkGetPhysicalDeviceProperties2");
    PFN_vkGetPhysicalDeviceFeatures2 feats2 = (PFN_vkGetPhysicalDeviceFeatures2)hwd_vk_sym(lib, "vkGetPhysicalDeviceFeatures2");
    PFN_vkEnumerateInstanceVersion iver = (PFN_vkEnumerateInstanceVersion)hwd_vk_sym(lib, "vkEnumerateInstanceVersion");
    if (!create || !destroy || !enumerate || !props || !memp || !feats) { snprintf(h->vk_note, sizeof h->vk_note, "Vulkan loader incomplete: GPU limits unknown."); return; }
    uint32_t inst_ver = VK_API_VERSION_1_0;
    if (iver) iver(&inst_ver);
    const int v11 = inst_ver >= VK_API_VERSION_1_1 && props2 && feats2;
    VkApplicationInfo ai; memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO; ai.apiVersion = v11 ? VK_API_VERSION_1_2 : VK_API_VERSION_1_0;
    VkInstanceCreateInfo ici; memset(&ici, 0, sizeof ici);
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO; ici.pApplicationInfo = &ai;
    VkInstance inst;
    if (create(&ici, NULL, &inst) != VK_SUCCESS) { snprintf(h->vk_note, sizeof h->vk_note, "A Vulkan instance could not be created: GPU limits unknown."); return; }
    VkPhysicalDevice pd[8]; uint32_t n = 8;
    const VkResult er = enumerate(inst, &n, pd);
    if (er != VK_SUCCESS && er != VK_INCOMPLETE) n = 0;
    if (!n) snprintf(h->vk_note, sizeof h->vk_note, "Vulkan lists no device.");
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties pr; props(pd[i], &pr);
        HwdGpu *g = NULL;      /* a mesma placa ja vista no sysfs (fabricante e dispositivo iguais) recebe os limites; senao entra nova */
        for (int k = 0; k < h->ngpu; k++) if (!h->gpu[k].has_limits && h->gpu[k].vendor == pr.vendorID && h->gpu[k].device == pr.deviceID) { g = &h->gpu[k]; break; }
        if (!g) { if (h->ngpu >= 8) break; g = &h->gpu[h->ngpu++]; memset(g, 0, sizeof *g); }
        snprintf(g->name, sizeof g->name, "%.120s", pr.deviceName);
        g->vendor = pr.vendorID; g->device = pr.deviceID; g->type = (int)pr.deviceType; g->api = pr.apiVersion; g->has_limits = 1;
        for (int k = 0; k < 3; k++) g->wg_size[k] = pr.limits.maxComputeWorkGroupSize[k];
        g->wg_inv = pr.limits.maxComputeWorkGroupInvocations; g->shared_bytes = pr.limits.maxComputeSharedMemorySize;
        g->push_bytes = pr.limits.maxPushConstantsSize; g->storage_range = pr.limits.maxStorageBufferRange;
        VkPhysicalDeviceMemoryProperties mp; memp(pd[i], &mp);
        uint64_t local = 0;
        for (uint32_t k = 0; k < mp.memoryHeapCount; k++) if (mp.memoryHeaps[k].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local += mp.memoryHeaps[k].size;
        if (local) g->vram = local;
        VkPhysicalDeviceFeatures ft; feats(pd[i], &ft);
        g->int16 = ft.shaderInt16; g->int64 = ft.shaderInt64; g->fp64 = ft.shaderFloat64;
        if (v11 && pr.apiVersion >= VK_API_VERSION_1_1) {
            VkPhysicalDeviceSubgroupProperties sg; memset(&sg, 0, sizeof sg); sg.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
            VkPhysicalDeviceProperties2 p2; memset(&p2, 0, sizeof p2); p2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2; p2.pNext = &sg;
            props2(pd[i], &p2);
            g->subgroup = sg.subgroupSize;
            if (pr.apiVersion >= VK_API_VERSION_1_2) {      /* fp16 e int8 em shader: recursos do nucleo a partir do 1.2 */
                VkPhysicalDeviceVulkan12Features f12; memset(&f12, 0, sizeof f12); f12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
                VkPhysicalDeviceFeatures2 f2; memset(&f2, 0, sizeof f2); f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2; f2.pNext = &f12;
                feats2(pd[i], &f2);
                g->fp16 = f12.shaderFloat16; g->int8 = f12.shaderInt8;
            }
        }
    }
    destroy(inst, NULL);
}

static void hwd_detect(HwdInfo *h) {
    memset(h, 0, sizeof *h);
#ifdef __linux__
    hwd_linux_topology(h);
    hwd_linux_gpus(h);
#elif defined(_WIN32)
    { SYSTEM_INFO si; GetSystemInfo(&si); h->logical = (int)si.dwNumberOfProcessors; h->page_kb = (long)(si.dwPageSize / 1024);
      MEMORYSTATUSEX ms; ms.dwLength = sizeof ms; if (GlobalMemoryStatusEx(&ms)) { h->ram_kb = ms.ullTotalPhys / 1024; h->avail_kb = ms.ullAvailPhys / 1024; } }
#else
    h->logical = (int)sysconf(_SC_NPROCESSORS_ONLN); h->page_kb = sysconf(_SC_PAGESIZE) / 1024;
#endif
#ifdef HWD_X86
    hwd_x86(h);
#elif defined(__aarch64__) && defined(__linux__)
    hwd_a64(h);
#elif defined(__aarch64__)
    snprintf(h->arch, sizeof h->arch, "aarch64"); hwd_feat(h->feats, sizeof h->feats, "asimd");
#elif defined(__riscv)
    snprintf(h->arch, sizeof h->arch, "riscv%d", (int)sizeof(void *) * 8);
#else
    snprintf(h->arch, sizeof h->arch, "unknown");
#endif
    hwd_vulkan(h);
}

/* fabricante pelo identificador PCI que o Vulkan devolve em vendorID; 0x10005 e VK_VENDOR_ID_MESA (vulkan_core.h) */
static const char *hwd_vendor_name(unsigned v) {
    return v == 0x10de ? "NVIDIA" : v == 0x1002 ? "AMD" : v == 0x8086 ? "Intel" : v == 0x13b5 ? "Arm" : v == 0x5143 ? "Qualcomm" :
           v == 0x106b ? "Apple" : v == 0x1010 ? "Imagination" : v == 0x10005 ? "Mesa" : "unknown vendor";
}
static const HwdCache *hwd_cache(const HwdClass *c, int level, char type) {
    for (int i = 0; i < c->ncache; i++) if (c->cache[i].level == level && (c->cache[i].type == type || c->cache[i].type == 'U')) return &c->cache[i];
    return NULL;
}

/* o relatorio: o que foi lido e, em "What this means for code", o que isso muda para quem escreve o kernel.
 * As frases de consequencia so afirmam o que o catalogo (src/hw/catalog/) sustenta com a fonte do fabricante. */
static void hwd_report(const HwdInfo *h, HwdOut *o) {
    hwd_p(o, "CPU: %s%s%s (%s", h->brand[0] ? h->brand : "unknown model", h->vendor[0] ? ", " : "", h->vendor, h->arch);
    if (h->family) hwd_p(o, ", family %d model %d stepping %d", h->family, h->model, h->stepping);
    hwd_p(o, ")%s%s\n", h->uarch[0] ? ": " : "", h->uarch);
    hwd_p(o, "Cores: %d physical, %d logical", h->cores ? h->cores : h->logical, h->logical);
    if (h->packages > 1) hwd_p(o, ", %d sockets", h->packages);
    if (h->cores && h->logical > h->cores) hwd_p(o, " (SMT)");
    hwd_p(o, "%s\n", h->hybrid ? "; HYBRID: cores of different kinds" : "");
    for (int i = 0; i < h->ncls; i++) {
        const HwdClass *c = &h->cls[i];
        hwd_p(o, "  %s: %d cores, %d threads", c->label, c->cores ? c->cores : c->cpus, c->cpus);
        if (c->max_mhz) hwd_p(o, ", up to %d MHz", c->max_mhz);
        for (int k = 0; k < c->ncache; k++) {
            const HwdCache *q = &c->cache[k];
            hwd_p(o, "%s L%d%s %d KiB", k ? "," : "; caches:", q->level, q->type == 'D' ? "d" : q->type == 'I' ? "i" : "", q->kb);
            if (q->sharers > 2) hwd_p(o, " (shared by %d threads)", q->sharers);
        }
        const HwdCache *l1 = hwd_cache(c, 1, 'D');
        if (l1 && l1->line) hwd_p(o, "; line %d bytes", l1->line);
        hwd_p(o, "\n");
    }
    hwd_p(o, "Extensions usable: %s\n", h->feats[0] ? h->feats : "(none detected)");
    if (h->off[0]) hwd_p(o, "Present in the CPU but NOT enabled by the operating system (do not use): %s\n", h->off);
    if (h->sve_bits) hwd_p(o, "SVE vector length: %d bits\n", h->sve_bits);
    if (h->sme_bits) hwd_p(o, "SME streaming vector length: %d bits\n", h->sme_bits);
    if (h->ram_kb) hwd_p(o, "Memory: %.1f GiB RAM (%.1f GiB available), page %ld KiB%s%s, %d NUMA node%s\n", h->ram_kb / 1048576.0, h->avail_kb / 1048576.0, h->page_kb,
                        h->thp[0] ? ", transparent huge pages: " : "", h->thp, h->numa ? h->numa : 1, h->numa > 1 ? "s" : "");
    if (!h->ngpu) hwd_p(o, "GPU: none found\n");
    for (int i = 0; i < h->ngpu; i++) {
        const HwdGpu *g = &h->gpu[i];
        const char *ty = g->type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "discrete" : g->type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "integrated" :
                         g->type == VK_PHYSICAL_DEVICE_TYPE_CPU ? "software (runs on the CPU)" : g->type == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? "virtual" : "kind not read";
        hwd_p(o, "GPU %d: %s [%s %04x:%04x], %s", i, g->name[0] ? g->name : "(name not read)", hwd_vendor_name(g->vendor), g->vendor, g->device, ty);
        if (g->driver[0]) hwd_p(o, ", driver %s", g->driver);
        if (g->vram) hwd_p(o, g->type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU || g->type < 0 ? ", %.1f GiB device memory" : ", memory heap %.1f GiB taken from system RAM", g->vram / 1073741824.0);
        hwd_p(o, "\n");
        if (g->has_limits) {
            hwd_p(o, "  Vulkan %u.%u: work group up to (%u,%u,%u) and %u invocations, shared memory %u bytes, push constants %u bytes, one buffer binding up to %.0f MiB",
                 VK_API_VERSION_MAJOR(g->api), VK_API_VERSION_MINOR(g->api), g->wg_size[0], g->wg_size[1], g->wg_size[2], g->wg_inv, g->shared_bytes, g->push_bytes, g->storage_range / 1048576.0);
            if (g->subgroup) hwd_p(o, ", subgroup size %u", g->subgroup);
            hwd_p(o, "; shader types: float16 %s, int8 %s, int16 %s, int64 %s, float64 %s\n", g->fp16 ? "yes" : "no", g->int8 ? "yes" : "no", g->int16 ? "yes" : "no", g->int64 ? "yes" : "no", g->fp64 ? "yes" : "no");
        } else hwd_p(o, "  Vulkan limits not read for this device\n");
    }
    if (h->vk_note[0]) hwd_p(o, "%s\n", h->vk_note);

    hwd_p(o, "\nWhat this means for code:\n");
    const int x86 = !strncmp(h->arch, "x86", 3), a64 = !strcmp(h->arch, "aarch64");
    if (x86) {
        const int a512 = hwd_has(h, "avx512f") && hwd_has(h, "avx512bw") && hwd_has(h, "avx512vl") && hwd_has(h, "avx512dq");
        if (a512) hwd_p(o, "- Widest SIMD: AVX-512 (16 float32 or 64 bytes per register, mask registers for loop tails). Build the hot function with "
                          "__attribute__((target(\"avx512f,avx512bw,avx512vl,avx512dq\"))) and keep an AVX2 version chosen at run time for other machines. Kernels: x86_avx512_dot, x86_avx512_vnni_dot.\n");
        else if (hwd_has(h, "avx2") && hwd_has(h, "fma")) hwd_p(o, "- Widest SIMD: AVX2 + FMA (8 float32 per register), no AVX-512: -mavx2 -mfma; loop tails are scalar. Kernel: x86_avx2_dot.\n");
        else if (hwd_has(h, "avx")) hwd_p(o, "- AVX without AVX2/FMA: 256-bit float only; integer SIMD stays at 128 bits.\n");
        else hwd_p(o, "- No AVX: SSE (128-bit) only.\n");
        if (hwd_has(h, "avx512_vnni")) hwd_p(o, "- 8-bit integer dot products take one instruction (VPDPBUSD, AVX512_VNNI): unsigned x signed bytes into 32-bit sums.\n");
        else if (hwd_has(h, "avx_vnni")) hwd_p(o, "- AVX-VNNI (256-bit VPDPBUSD) is available for 8-bit integer dot products.\n");
        if (hwd_has(h, "amx_tile")) hwd_p(o, "- AMX is usable: int8%s matrix blocks in tile registers; on Linux ask permission first with arch_prctl(ARCH_REQ_XCOMP_PERM, 18). Kernel: x86_amx_int8.\n", hwd_has(h, "amx_bf16") ? "/bf16" : "");
        if (hwd_has(h, "avx512_bf16")) hwd_p(o, "- AVX512_BF16 is available.\n");
        if (hwd_has(h, "avx512_fp16")) hwd_p(o, "- AVX512_FP16 is available.\n");
        if (hwd_has(h, "avx")) hwd_p(o, "- When hand-written AVX code calls or returns to code that may use legacy SSE, issue VZEROUPPER (_mm256_zeroupper) first; compilers do it for the functions they generate.\n");
        if (h->zen == 4 && a512) hwd_p(o, "- Zen 4 runs 512-bit operations on a 256-bit datapath: the gain of AVX-512 here comes from masks, VNNI and the extra registers rather than width; compare a 256-bit and a 512-bit version.\n");
        if (h->zen == 5 && a512) hwd_p(o, "- Zen 5 documents a 512-bit datapath: prefer 512-bit (ZMM) code. Some systems can be configured to run it as two 256-bit halves, so measure.\n");
        if ((h->zen == 1 || h->zen == 2) && hwd_has(h, "bmi2")) hwd_p(o, "- BMI2 is reported, but PDEP/PEXT are microcoded (slow) on AMD family 17h: avoid them in hot loops.\n");
        if (h->hybrid) hwd_p(o, "- Hybrid CPU: threads move between fast and slow cores. Size a throughput thread pool by the fast cores or split work dynamically, and use only the features CPUID reports (the operating system exposes the common set).\n");
    }
    if (a64) {
        if (h->sve_bits) hwd_p(o, "- SVE is usable, %d-bit vectors on this machine; write it length-agnostic (svcntw, svwhilelt) because other cores use other lengths. %sKernel: arm_sve_dot.\n", h->sve_bits,
                              h->sve_bits == 128 ? "At 128 bits SVE is no wider than NEON: the gain is predication, not width. " : "");
        else hwd_p(o, "- No SVE: NEON (128-bit, 4 float32 per register) is the SIMD to use. Kernel: arm_neon_dot.\n");
        if (hwd_has(h, "asimddp")) hwd_p(o, "- DotProd is available: signed 8-bit dot products in one instruction (vdotq_s32). Kernel: arm_neon_dotprod_i8.%s\n", hwd_has(h, "i8mm") ? " I8MM too (vusdotq_s32, vmmlaq_s32)." : "");
        else hwd_p(o, "- No DotProd: an 8-bit dot product needs vmull_s8 + vpadalq_s16.\n");
        if (hwd_has(h, "asimdhp")) hwd_p(o, "- Half-precision float arithmetic is available in NEON.\n");
        if (h->hybrid) hwd_p(o, "- Cores of different kinds (big.LITTLE): an even split of work is held back by the small cores; pin throughput work to the big cores or split it dynamically.\n");
    }
    if (h->ncls) {
        const HwdClass *c = &h->cls[0];
        const HwdCache *l1 = hwd_cache(c, 1, 'D'), *l2 = hwd_cache(c, 2, 'U'), *l3 = hwd_cache(c, 3, 'U');
        if (l1) {
            hwd_p(o, "- Cache blocking%s: keep what one inner loop touches under %d KiB (L1d)", h->ncls > 1 ? " (first core kind listed)" : "", l1->kb);
            if (l2) hwd_p(o, ", one block of a blocked algorithm under %d KiB (L2)", l2->kb);
            if (l3 && l3->sharers) hwd_p(o, "; L3 is %d KiB shared by %d threads, about %d KiB each when all run", l3->kb, l3->sharers, l3->kb / l3->sharers);
            hwd_p(o, ".\n");
            if (l1->line) hwd_p(o, "- Cache line is %d bytes: align SIMD buffers to %d and keep data written by different threads on different lines (false sharing).\n", l1->line, l1->line);
        }
    }
    if (h->cores && h->logical > h->cores && !h->hybrid) hwd_p(o, "- %d threads share %d cores (SMT): a kernel that already fills the vector units scales with the physical cores; compare %d and %d threads.\n", h->logical, h->cores, h->cores, h->logical);
    if (h->numa > 1) hwd_p(o, "- %d NUMA nodes: memory lands on the node of the thread that first writes it; initialise buffers in the threads that will use them and pin those threads.\n", h->numa);
    if (h->page_kb > 4) hwd_p(o, "- The page is %ld KiB, not 4: do not hard-code 4096 for alignment or mmap offsets.\n", h->page_kb);
    for (int i = 0; i < h->ngpu; i++) {
        const HwdGpu *g = &h->gpu[i];
        if (g->type == VK_PHYSICAL_DEVICE_TYPE_CPU) { hwd_p(o, "- GPU %d is a software Vulkan device on the CPU: good for testing a shader, not for speed.\n", i); continue; }
        hwd_p(o, "- GPU %d (%s): ", i, hwd_vendor_name(g->vendor));
        if (g->vendor == 0x10de) hwd_p(o, "CUDA C++ (the vendor SDK is needed to compile) or a Vulkan compute shader; threads run in warps of 32, so use block sizes that are multiples of 32; ");
        else if (g->vendor == 0x1002) hwd_p(o, "Vulkan compute shader (or HIP with the vendor stack); make the work group size a multiple of 64; ");
        else if (g->vendor == 0x8086) hwd_p(o, "Vulkan compute shader (or SYCL / Level Zero with the vendor stack); ");
        else hwd_p(o, "Vulkan compute shader; ");
        if (g->type == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) hwd_p(o, "integrated, it works in system RAM shared with the CPU; ");
        else if (g->type == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { hwd_p(o, "discrete, so data crosses the bus: send it once and keep it there"); if (g->vram) hwd_p(o, " (it must fit in %.1f GiB)", g->vram / 1073741824.0); hwd_p(o, "; "); }
        if (g->has_limits) {
            hwd_p(o, "local_size up to %u invocations (64 is safe everywhere)", g->wg_inv);
            if (g->subgroup) hwd_p(o, ", subgroup size %u", g->subgroup);
            hwd_p(o, "; `shared` arrays up to %u bytes; one buffer binding up to %.0f MiB; float16 in shaders: %s.", g->shared_bytes, g->storage_range / 1048576.0, g->fp16 ? "yes" : "no");
        }
        else hwd_p(o, "limits not read.");
        hwd_p(o, " Kernels: %sglsl_saxpy, glsl_dot_blocks.\n", g->vendor == 0x10de ? "cuda_saxpy_dot, " : "");
    }
    hwd_p(o, "More: Hardware action=list shows the architecture notes and the example kernels (each with its vendor source and what was verified).\n");
}

#ifdef HWD_STANDALONE
int main(void) {
    static HwdInfo h; static char buf[16384]; HwdOut o = { buf, 0, sizeof buf };
    hwd_detect(&h); hwd_report(&h, &o);
    fputs(buf, stdout);
    return 0;
}
#endif
