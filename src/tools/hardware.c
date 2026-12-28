/* ---------- ferramenta Hardware ----------
 * O que a maquina e, e como escrever codigo para cada processador:
 *   sem argumentos (ou action=detect)   o hardware desta maquina e o que ele implica para o codigo (src/hw/hwdetect.c)
 *   action=list                         as notas por arquitetura e os kernels de exemplo, uma linha cada
 *   name=<nota ou kernel>               o texto da nota (src/hw/catalog/) ou o fonte do kernel (src/hw/kernels/)
 * As notas e os kernels estao dentro do binario (src/hw/hwdata.inc, gerado por tools/genhw.sh). Cada um traz a fonte na
 * documentacao do fabricante e o que foi ou nao conferido; tools/hwtest/run.sh compila e roda os kernels.
 * Fora das declaracoes do prompt: chamada direto pelo nome (entra so na linha "More tools", sem argumento obrigatorio). */
typedef struct { int kind; const char *name, *file, *sum, *text; } HwdDoc;      /* kind: 0 = nota, 1 = kernel */
#if defined(__has_include)
#if __has_include("hw/hwdata.inc")
#include "hw/hwdata.inc"
#define HWD_NDOC ((int)(sizeof HWD_DOCS / sizeof HWD_DOCS[0]))
#endif
#endif
#ifndef HWD_NDOC      /* compilado sem tools/genhw.sh (build.bat): a deteccao funciona, as notas e os kernels ficam de fora */
static const HwdDoc HWD_DOCS[] = { {0, "", "", "", ""} };
#define HWD_NDOC 0
#endif

static const char CT_HARDWARE_DESC[] =
    "Reports this machine's hardware and how to write fast code for a processor. "
    "With no arguments: the CPU (model, SIMD extensions the system enabled, physical cores and their kinds, caches, cache line), memory (RAM, page size, NUMA nodes) "
    "and each GPU (kind, memory, Vulkan compute limits, subgroup size), followed by what this means for code: which SIMD width and compiler target to use, block sizes, thread counts, work group sizes. "
    "Call it before writing or tuning a SIMD loop, a multi-threaded kernel, a compute shader or CUDA code, instead of assuming the hardware. "
    "action=\"list\": the architecture notes (x86 Intel and AMD, ARM, RISC-V, other CPUs, GPUs from NVIDIA, AMD, Intel, Apple and phones, Vulkan compute) and the example kernels "
    "(C with intrinsics for AVX2, AVX-512, VNNI, AMX, NEON, SVE and RISC-V V; CUDA C++; GLSL compute). name=<one of them>: its full text. "
    "Every note cites the vendor's documentation and says what was not verified; every kernel says where it was compiled and run. Nothing is changed on the machine and no GPU work is started.";
static const char CT_HARDWARE_PROPS[] =
    "\"action\": {\"type\": \"string\", \"description\": \"detect (default: this machine), list (names of the notes and kernels), or show (the text of name).\"}, "
    "\"name\": {\"type\": \"string\", \"description\": \"A note (for example x86-intel, arm, gpu-nvidia, vulkan-compute) or a kernel (for example x86_avx512_vnni_dot, arm_sve_dot, glsl_dot_blocks); see action=list.\"}";
static const char CT_HARDWARE_REQ[] = "";

static size_t hwd_names(char *out, size_t cap) {
    HwdOut o = { out, 0, cap };
    hwd_p(&o, "Architecture notes (Hardware name=<note>):\n");
    for (int i = 0; i < HWD_NDOC; i++) if (!HWD_DOCS[i].kind) hwd_p(&o, "  %s - %s\n", HWD_DOCS[i].name, HWD_DOCS[i].sum);
    hwd_p(&o, "Example kernels (Hardware name=<kernel>; the header of each says what was compiled and run):\n");
    for (int i = 0; i < HWD_NDOC; i++) if (HWD_DOCS[i].kind) hwd_p(&o, "  %s (%s)\n", HWD_DOCS[i].name, HWD_DOCS[i].file);
    hwd_p(&o, "This machine: Hardware with no arguments.");
    return o.n;
}
/* acha a nota ou o kernel pelo nome: exato (com ou sem extensao), depois por pedaco; -1 = nenhum, -2 = varios (lista em out) */
static int hwd_find(const char *name, char *amb, size_t cap) {
    int hit = -1, n = 0; amb[0] = 0;
    for (int i = 0; i < HWD_NDOC; i++) if (!strcasecmp(HWD_DOCS[i].name, name) || !strcasecmp(HWD_DOCS[i].file, name)) return i;
    for (int i = 0; i < HWD_NDOC; i++) {
        const char *s = HWD_DOCS[i].name; const size_t l = strlen(name); int m = 0;
        for (; *s && !m; s++) m = !strncasecmp(s, name, l);
        if (!m) continue;
        hit = i; n++;
        const size_t k = strlen(amb);
        if (k + strlen(HWD_DOCS[i].name) + 3 < cap) snprintf(amb + k, cap - k, "%s%s", k ? ", " : "", HWD_DOCS[i].name);
    }
    return n == 1 ? hit : n ? -2 : -1;
}
static void ct_hardware(const char *js, const char *end, char *out, size_t cap) {
    char *action = ct_str(js, end, "action"), *name = ct_str(js, end, "name");
    if (name && !name[strspn(name, " \t\r\n")]) { free(name); name = NULL; }
    /* o modelo as vezes poe o nome em action (action="x86-intel"): vale como name */
    if (action && !name && strcasecmp(action, "detect") && strcasecmp(action, "list") && strcasecmp(action, "show") && action[0]) { name = action; action = NULL; }
    if (name) {
        char amb[600]; const int i = hwd_find(name, amb, sizeof amb);
        if (i >= 0) snprintf(out, cap, "%s%s%s%s", HWD_DOCS[i].kind ? "// " : "", HWD_DOCS[i].kind ? HWD_DOCS[i].file : "", HWD_DOCS[i].kind ? "\n" : "", HWD_DOCS[i].text);
        else {
            size_t o = (size_t)snprintf(out, cap, i == -2 ? "error: \"%.80s\" matches several: %s. Give the full name.\n" : "error: no note or kernel named \"%.80s\"%s.\n", name, i == -2 ? amb : "");
            if (o < cap) hwd_names(out + o, cap - o);
        }
    } else if (action && !strcasecmp(action, "list")) hwd_names(out, cap);
    else if (action && !strcasecmp(action, "show")) { const size_t o = (size_t)snprintf(out, cap, "error: show needs name.\n"); hwd_names(out + o, cap - o); }
    else {
        HwdInfo *h = malloc(sizeof *h); HwdOut o = { out, 0, cap };
        if (!h) { snprintf(out, cap, "error: out of memory"); free(action); return; }
        hwd_detect(h); hwd_report(h, &o);
        free(h);
    }
    free(action); free(name);
}
/* katana hardware [list | <nota ou kernel>]: a mesma ferramenta pela linha de comando */
static int hardware_cmd(int argc, char **argv) {
    static char out[65536]; char js[400] = "{}";
    if (argc >= 1 && !strcmp(argv[0], "list")) snprintf(js, sizeof js, "{\"action\": \"list\"}");
    else if (argc >= 1 && !strpbrk(argv[0], "\"\\") && strlen(argv[0]) < 100) snprintf(js, sizeof js, "{\"name\": \"%s\"}", argv[0]);
    ct_hardware(js, js + strlen(js), out, sizeof out);
    printf("%s\n", out);
    return strncmp(out, "error:", 6) == 0;
}
