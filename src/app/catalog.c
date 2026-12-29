/* ---------- maquina, catalogo de modelos e download ----------
 * katana hw [pasta]            mostra a maquina (RAM, GPU, VRAM, nucleos, disco livre na pasta de modelos)
 * katana catalog [pasta]       lista os modelos do catalogo: o que ja esta na pasta, o que cabe e o recomendado
 * katana pull <id> [pasta]     baixa o modelo (curl, retoma download interrompido), confere o sha256 e renomeia
 * A saida e feita para pessoa e para a interface: uma linha por item, campos separados por TAB.
 * O catalogo e fixo no motor: cada item aponta para uma revisao exata do repositorio e tem o sha256 do arquivo.
 * So entram modelos com especialistas, medidos com as ferramentas do agente; requisito minimo: 24 GB de memoria
 * (decisao do dono em 2026-11-19: modelos densos pequenos ficaram de fora). */

#ifndef _WIN32
#include <sys/statvfs.h>
#endif

/* organizacao no Hugging Face que hospeda os arquivos convertidos pelo katana (embedder, imagem). */
#define KATANA_HF_ORG "alesimoes"
/* revisoes exatas (hash do commit) dos repositorios com os arquivos convertidos, enviados em 2026-11-27 (repositorios
   publicos: o download nao precisa de token). O sha256 e o tamanho abaixo sao conferidos no download.
   O sd15 ainda nao foi enviado (licenca em revisao, ver tools/release/LICENSES.md): a revisao "main" e provisoria. */
#define KATANA_REV_FLUX "97cc03901b5925c3fe372a63407c9375442fd92c"
#define KATANA_REV_EMBED "e2057c5b795ebbe0890c8bebe609c53c26792a68"
#define KATANA_HF_REV "main"
#define KATANA_REV_QWEN4 "74559a17c57c0d1896aeeacec779c243f8083fcb"   /* enviado em 2026-12-28 */
#define KATANA_REV_TRELLIS2 "262a1538435bf60e0566399026c41e776d4eb883"   /* enviados em 2026-12-29 */
#define KATANA_REV_DINOV3 "e069ccffa7983e7adbd6ef14c2c41d7c4709ce3c"

typedef struct { const char *remote, *dest, *sha; long long bytes; } CatFile;   /* remote: caminho no repositorio; dest: caminho dentro da pasta de modelos */

typedef struct {
    const char *id, *name, *kind;       /* kind: llm | vision | embedder | image | 3d */
    const char *repo, *rev;
    const CatFile *files; int nfiles;
    int tier;               /* 1 leve, 2 medio, 3 grande: quanto maior, melhor a resposta */
    int moe;                /* especialistas: so uma parte dos pesos trabalha por token (roda bem com pouca VRAM) */
    const char *note;       /* para quem serve */
} CatItem;

static const CatFile cf_gemma[]  = { { "gemma-4-26B-A4B-it-UD-Q4_K_M.gguf", "gemma-4-26B-A4B-it-UD-Q4_K_M.gguf", "f2c28b3dc4776931ac6f879e11f203dec637ea0f14267a86ec8f6165f63f293f", 16947541728LL } };
static const CatFile cf_qwen[]   = { { "Qwen3.6-35B-A3B-UD-Q4_K_M.gguf", "Qwen3.6-35B-A3B-UD-Q4_K_M.gguf", "ac0e2c1189e055faa36eff361580e79c5bd6f8e76bffb4ce547f167d53e31a61", 22134528992LL } };
/* Qwen4: copia sem alteracao (ggml-org e unsloth) na conta do katana; em tres partes (a primeira so tem metadados; o motor abre ela e acha as outras) */
static const CatFile cf_qwen4[]  = {
    { "Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf", "Qwen4-35B-A3B-Q4_K_M-00001-of-00003.gguf", "3541f3a49fa532033534566924d059f408365636fb0bb7e43743e3a1868e972c", 10948032LL },
    { "Qwen4-35B-A3B-Q4_K_M-00002-of-00003.gguf", "Qwen4-35B-A3B-Q4_K_M-00002-of-00003.gguf", "5adee87dac6970b651dae0221d822f8ffbe99f3dbd49b9f654c750ae091a0634", 27989660224LL },
    { "Qwen4-35B-A3B-Q4_K_M-00003-of-00003.gguf", "Qwen4-35B-A3B-Q4_K_M-00003-of-00003.gguf", "70d8ede707bb6c36bdd91c3d728b76378e61a991177cdcc7b65bee70dde5f5e7", 4897230240LL } };
/* projetor de visao: arquivo original do repositorio da Unsloth, sem conversao; fica ao lado do modelo (mmproj*.gguf) */
static const CatFile cf_vision[] = { { "mmproj-F16.gguf", "mmproj-Qwen3.6-35B-A3B-F16.gguf", "8971ee4f331ff0a4c609374f32984b3d4e6dc086c0aa35f1d637fad1829e887f", 899283680LL } };
static const CatFile cf_vision4[] = { { "mmproj-Qwen4-35B-A3B-F16.gguf", "mmproj-Qwen4-35B-A3B-F16.gguf", "3805de49141d2695d7d399ec67766b9f9d9b5f7b00050c1f3e78b3793be77ac6", 899283200LL } };
/* o motor procura o embedder em embeddinggemma-2/embeddinggemma-2-q8_0.gguf (src/app/embsvc.c) */
static const CatFile cf_embed[]  = { { "embeddinggemma-2-q8_0.gguf", "embeddinggemma-2/embeddinggemma-2-q8_0.gguf", "999c356d24986c25ead5cfc7b5b5ba5dd90f2633dbf5fc959be97360b82e401c", 302907044LL } };
/* o motor procura o FLUX.2 klein em flux2klein/gguf/ (src/tools/render.c, src/render/fxgen.c) */
static const CatFile cf_flux[]   = {
    { "flux-2-klein-4b-Q4_K_M.gguf", "flux2klein/gguf/flux-2-klein-4b-Q4_K_M.gguf", "0b25d143c8469b342bc5af3bce92b783bf6b0636d285f7b2f75e38af63af9a15", 2604311104LL },
    { "flux2-vae.gguf", "flux2klein/gguf/flux2-vae.gguf", "e43c1074d0a80562e7639d6c82849f3af7693f55785add404f23ab1bda511f3f", 336206784LL },
    { "qwen3-4b-text.gguf", "flux2klein/gguf/qwen3-4b-text.gguf", "3a390a0869d9507a1c80a2cbf1dbe5673b6ff8630030d86fd502cdb605e7b270", 6234412640LL } };
/* objetos 3D a partir de uma foto, modo 512 (src/trellis/tlgen.c): os pesos ja convertidos e o codificador de imagem, que tem licenca propria */
static const CatFile cf_trellis2[] = {
    { "shape_dec_next_dc_f16c32_fp16.gguf", "trellis2/gguf/shape_dec_next_dc_f16c32_fp16.gguf", "113f4f86521e5d606b37a1b4a688cb31822c599c5197a6cd49aa142350d1f2b4", 948841856LL },
    { "slat_flow_img2shape_dit_1_3B_512_bf16.gguf", "trellis2/gguf/slat_flow_img2shape_dit_1_3B_512_bf16.gguf", "28c18a23af66d9e631beac860b34cc58914689979c5d5998650efc2ae19aa95a", 2587200864LL },
    { "slat_flow_imgshape2tex_dit_1_3B_512_bf16.gguf", "trellis2/gguf/slat_flow_imgshape2tex_dit_1_3B_512_bf16.gguf", "fd9a95099bc3e32eeff29287a6ed6570bb5eb92eb94539c6add54245b8a9c5cb", 2587200864LL },
    { "ss_dec_conv3d_16l8_fp16.gguf", "trellis2/gguf/ss_dec_conv3d_16l8_fp16.gguf", "3585285d88e2f868c266435c73024fd399b9f432c4754065bee475e22765c754", 147823072LL },
    { "ss_flow_img_dit_1_3B_64_bf16.gguf", "trellis2/gguf/ss_flow_img_dit_1_3B_64_bf16.gguf", "d6988b39e50b90369ed6ae8e0529dcb0ddac5df8b3f993f014825ac5b4062254", 2586905856LL },
    { "tex_dec_next_dc_f16c32_fp16.gguf", "trellis2/gguf/tex_dec_next_dc_f16c32_fp16.gguf", "983c95d3ffe207d86ba739d5528a491a50032826c415dd5314ca2e4bc9d115de", 948779488LL } };
static const CatFile cf_dinov3[] = { { "dino_f16.gguf", "dinov3/dino_f16.gguf", "385d8186a38a2328ec740fb2ac1f33f9194d8774efc7ccafd4aa2e51cf5f6450", 606992192LL } };
/* Stable Diffusion 1.5 (render/sd15-*.gguf) fica fora do catalogo ate a licenca (OpenRAIL) ser revista: ver tools/release/LICENSES.md */

#define CF(a) a, (int)(sizeof a / sizeof a[0])
static const CatItem g_cat[] = {
    { "gemma-4-26b", "Gemma 4 26B A4B", "llm", "unsloth/gemma-4-26B-A4B-it-GGUF", "c099eb48e663fd284577b04978a94ffccb261841", CF(cf_gemma), 3, 1,
      "24 GB de memoria ou mais; usa a placa de video que houver" },
    { "qwen3.6-35b", "Qwen3.6 35B A3B", "llm", "unsloth/Qwen3.6-35B-A3B-GGUF", "a483e9e6cbd595906af30beda3187c2663a1118c", CF(cf_qwen), 3, 1,
      "32 GB de memoria ou mais; o melhor com ferramentas e programacao" },
    { "qwen4-35b", "Qwen4 35B A3B", "llm", KATANA_HF_ORG "/katana-qwen4", KATANA_REV_QWEN4, CF(cf_qwen4), 3, 1,
      "48 GB de memoria ou mais; o modelo de referencia do katana" },
    { "qwen3.6-vision", "Qwen3.6 vision projector", "vision", "unsloth/Qwen3.6-35B-A3B-GGUF", "a483e9e6cbd595906af30beda3187c2663a1118c", CF(cf_vision), 0, 0,
      "deixa o Qwen3.6 ler imagens e capturas de tela" },
    { "qwen4-vision", "Qwen4 vision projector", "vision", KATANA_HF_ORG "/katana-qwen4", KATANA_REV_QWEN4, CF(cf_vision4), 0, 0,
      "deixa o Qwen4 ler imagens e capturas de tela" },
    { "embeddinggemma-2", "EmbeddingGemma 2 (q8_0)", "embedder", KATANA_HF_ORG "/katana-embeddinggemma", KATANA_REV_EMBED, CF(cf_embed), 0, 0,
      "busca por significado nos arquivos, na memoria e nas sessoes" },
    { "flux2-klein", "FLUX.2 klein 4B (Q4_K_M)", "image", KATANA_HF_ORG "/katana-flux2-klein", KATANA_REV_FLUX, CF(cf_flux), 0, 0,
      "gera imagens de alta qualidade; precisa de uma placa de video" },
    { "trellis2", "TRELLIS.2 4B (512)", "3d", KATANA_HF_ORG "/katana-trellis2", KATANA_REV_TRELLIS2, CF(cf_trellis2), 0, 0,
      "objeto 3D a partir de uma foto, no modo 512; precisa tambem do dinov3" },
    { "dinov3", "DINOv3 ViT-L/16 (F16)", "3d", KATANA_HF_ORG "/katana-dinov3", KATANA_REV_DINOV3, CF(cf_dinov3), 0, 0,
      "le a foto para o trellis2 (Built with DINOv3; DINOv3 License)" },
};
#define N_CAT ((int)(sizeof g_cat / sizeof g_cat[0]))

/* sha256 de um arquivo (compute/hash.c), com linhas de progresso (VERIFY <feito>) a cada 512 MB; 0 = nao abriu */
static int g_pull_human;     /* 1: o setup mostra progresso para pessoa em vez das linhas PROGRESS/VERIFY */
static int sha_file(const char *path, char out[65], int progress) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    CyHash s; cy_hash_init(&s, CYH_SHA256);
    static unsigned char b[1 << 20];
    size_t n; long long done = 0, mark = 0;
    while ((n = fread(b, 1, sizeof b, f)) > 0) {
        cy_hash_add(&s, b, n); done += (long long)n;
        if (progress && done - mark >= (1LL << 29)) { mark = done; if (g_pull_human) printf("\r  verificando... %.1f GB   ", done / 1073741824.0); else printf("VERIFY\t%lld\n", done); fflush(stdout); }
    }
    fclose(f);
    uint8_t d[32]; cy_hash_end(&s, d); sha_hexd(d, out);
    return 1;
}

/* ---- maquina ---- */
typedef struct { double ram_gb, avail_gb, vram_gb, disk_gb; int cores; char gpu[256]; } HwInfo;

static void hw_probe(HwInfo *h, const char *dir) {
    memset(h, 0, sizeof *h);
#ifdef _WIN32
    MEMORYSTATUSEX ms; ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) { h->ram_gb = ms.ullTotalPhys / 1073741824.0; h->avail_gb = ms.ullAvailPhys / 1073741824.0; }
    SYSTEM_INFO si; GetSystemInfo(&si); h->cores = (int)si.dwNumberOfProcessors;
    ULARGE_INTEGER fr;
    if (GetDiskFreeSpaceExA(dir, &fr, NULL, NULL)) h->disk_gb = fr.QuadPart / 1073741824.0;
#else
    h->ram_gb = (double)sysconf(_SC_PHYS_PAGES) * (double)sysconf(_SC_PAGE_SIZE) / 1073741824.0;
    h->avail_gb = h->ram_gb;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char l[256]; long long kb;
        while (fgets(l, sizeof l, f)) if (sscanf(l, "MemAvailable: %lld", &kb) == 1) h->avail_gb = kb / 1048576.0;
        fclose(f);
    }
    h->cores = (int)sysconf(_SC_NPROCESSORS_ONLN);
    struct statvfs sv;
    if (statvfs(dir, &sv) == 0) h->disk_gb = (double)sv.f_bavail * (double)sv.f_frsize / 1073741824.0;
#endif
    KvkInfo I;
    if (kvk_init(&I)) { snprintf(h->gpu, sizeof h->gpu, "%s", I.name); h->vram_gb = I.vram_bytes / 1073741824.0; }
}

/* como o item roda nesta maquina: 2 = bem, 1 = roda devagar, 0 = nao cabe. O arquivo e mapeado na memoria: precisa
   caber na RAM com folga para o sistema. Modelo denso fora da placa roda na CPU (devagar acima de ~5 GB); com
   especialistas so uma parte dos pesos trabalha por token, entao a placa pequena ja ajuda. */
static int cat_fit(const CatItem *c, const HwInfo *h) {
    if (strcmp(c->kind, "llm") != 0) return 2;      /* extras: o que limita e o disco (o setup confere) */
    long long total = 0; for (int k = 0; k < c->nfiles; k++) total += c->files[k].bytes;
    const double gb = total / 1073741824.0;
    if (gb + 2.0 > h->ram_gb) return 0;
    if (c->moe) return gb * 1.4 <= h->ram_gb ? 2 : 1;
    if (h->vram_gb >= gb + 1.0) return 2;
    return gb <= 3.5 ? 2 : 1;
}

static const CatItem *cat_find(const char *id) {
    for (int i = 0; i < N_CAT; i++)
        if (!strcmp(g_cat[i].id, id) || !strcmp(g_cat[i].files[0].dest, id)) return &g_cat[i];
    return NULL;
}

/* recomendado: o de maior nivel que roda bem; empate fica com o ultimo da lista (o mais testado com ferramentas) */
static const CatItem *cat_best(const HwInfo *h) {
    const CatItem *b = NULL;
    for (int i = 0; i < N_CAT; i++)
        if (!strcmp(g_cat[i].kind, "llm") && cat_fit(&g_cat[i], h) == 2 && (!b || g_cat[i].tier >= b->tier)) b = &g_cat[i];
    if (!b) for (int i = 0; i < N_CAT; i++) if (!strcmp(g_cat[i].kind, "llm") && cat_fit(&g_cat[i], h) == 1 && !b) b = &g_cat[i];
    return b;
}

static long long file_bytes(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 ? (long long)st.st_size : -1;
}

static int hw_cmd(const char *dir) {
    HwInfo h; hw_probe(&h, dir);
    printf("ram_gb\t%.1f\navail_gb\t%.1f\ncores\t%d\ngpu\t%s\nvram_gb\t%.1f\ndisk_gb\t%.1f\nmodels\t%s\n", h.ram_gb, h.avail_gb, h.cores,
           h.gpu[0] ? h.gpu : "-", h.vram_gb, h.disk_gb, dir);
    return 0;
}

static const char *vk_coop_type_name(int t) {
    switch (t) {
        case 0: return "fp16"; case 1: return "fp32"; case 2: return "fp64";
        case 3: return "sint8"; case 4: return "sint16"; case 5: return "sint32"; case 6: return "sint64";
        case 7: return "uint8"; case 8: return "uint16"; case 9: return "uint32"; case 10: return "uint64";
        default: return "?";
    }
}

/* katana vkcaps: capacidades reais da GPU Vulkan deste aparelho, sem carregar modelo nenhum (diagnostico).
   Criado para investigar por que o Xclipse 540 (Galaxy A56) cai no caminho token a token do prompt: sem
   VK_KHR_cooperative_matrix (vk_dense.c, vkg.coop) o lote do prompt fica desligado por inteiro (vkg.P=0,
   vk_plan). Lista tambem VK_KHR_shader_integer_dot_product e fp16/int8, os dois caminhos alternativos
   citados na proposta P8 de docs/research-hardware-algorithms.md. */
static int vkcaps_cmd(void) {
    KvkInfo I;
    if (!kvk_init(&I)) { printf("vulkan\tindisponivel\nerro\t%s\n", kvk_error()); return 1; }
    printf("device\t%s\n", I.name);
    printf("device_index\t%d de %d\n", I.device_index, I.n_devices);
    printf("discrete\t%d\n", I.is_discrete);
    printf("unified_memory\t%d\n", I.unified_memory);
    printf("vendor_id\t0x%04x\n", I.vendor_id);
    printf("device_id\t0x%04x\n", I.device_id);
    printf("api_version\t%u.%u.%u\n", VK_API_VERSION_MAJOR(I.api_version), VK_API_VERSION_MINOR(I.api_version), VK_API_VERSION_PATCH(I.api_version));
    printf("vram_mb\t%.0f\n", I.vram_bytes / 1048576.0);
    printf("subgroup_size\t%u\n", I.subgroup_size);
    printf("max_shared_bytes\t%u\n", I.max_shared);
    printf("max_push_bytes\t%u\n", I.max_push);
    printf("max_wg_invocations\t%u\n", I.max_wg_invocations);
    printf("max_storage_range_mb\t%.0f\n", I.max_storage_range / 1048576.0);
    printf("max_alloc_mb\t%.0f\n", I.max_alloc / 1048576.0);
    printf("-- recursos opcionais (ativados pelo driver, nao so presentes no driver) --\n");
    printf("cooperative_matrix (VK_KHR_cooperative_matrix)\t%d\n", I.coopmat);
    printf("shader_integer_dot_product (VK_KHR_shader_integer_dot_product)\t%d\n", I.int_dot);
    printf("shaderFloat16\t%d\n", I.fp16);
    printf("storageBuffer16BitAccess\t%d\n", I.storage16);
    printf("shaderInt8 + storageBuffer8BitAccess\t%d\n", I.int8);
    printf("storageBuffer8BitAccess (isolado)\t%d\n", I.storage8);
    printf("shaderInt16\t%d\n", I.int16);
    if (I.coopmat) {
        printf("-- formas de matriz cooperativa (%d) --\n", I.n_coop);
        for (int i = 0; i < I.n_coop; i++) {
            const KvkCoop *c = &I.coop[i];
            printf("  MxNxK=%ux%ux%u A=%s B=%s C=%s R=%s scope=%d\n", c->m, c->n, c->k,
                   vk_coop_type_name(c->a_type), vk_coop_type_name(c->b_type), vk_coop_type_name(c->c_type), vk_coop_type_name(c->r_type), c->scope);
        }
    } else {
        printf("-- matriz cooperativa: extensao ausente ou sem suporte no driver (sem formas listadas) --\n");
    }
    printf("\nresumo\t%s\n",
        I.coopmat ? "matriz cooperativa disponivel: lote do prompt pela GPU no caminho rapido de hoje" :
        I.int_dot ? "sem matriz cooperativa, com shader_integer_dot_product: caminho em lote por produto inteiro int8 e viavel (P8)" :
        I.fp16 ? "sem matriz cooperativa nem produto inteiro: resta fp16 escalar em lote, sem unidade dedicada (ganho menor)" :
        "sem matriz cooperativa, sem produto inteiro e sem fp16: so token a token mesmo");
    kvk_shutdown();
    return 0;
}

static long long cat_total(const CatItem *c) { long long t = 0; for (int k = 0; k < c->nfiles; k++) t += c->files[k].bytes; return t; }

/* estado do item: bytes ja no disco (arquivos completos e parciais .part) e se esta tudo instalado */
static long long cat_have(const CatItem *c, const char *dir, int *installed) {
    long long have = 0; int all = 1;
    char p[4400];
    for (int k = 0; k < c->nfiles; k++) {
        snprintf(p, sizeof p, "%s/%s", dir, c->files[k].dest);
        long long b = file_bytes(p);
        if (b == c->files[k].bytes) { have += b; continue; }
        all = 0;
        snprintf(p, sizeof p, "%s/%s.part", dir, c->files[k].dest);
        b = file_bytes(p);
        if (b > 0 && b <= c->files[k].bytes) have += b;
    }
    if (installed) *installed = all;
    return have;
}

/* uma linha por item: id, nome, arquivo (o primeiro), bytes (soma dos arquivos), estado (installed|partial|absent), bytes ja
   baixados, cabe (2|1|0), recomendado (1|0), nota, tipo (llm|vision|embedder|image|3d: coluna nova, sempre a ultima) */
static int catalog_cmd(const char *dir) {
    HwInfo h; hw_probe(&h, dir);
    const CatItem *best = cat_best(&h);
    for (int i = 0; i < N_CAT; i++) {
        const CatItem *c = &g_cat[i];
        int inst; const long long have = cat_have(c, dir, &inst);
        const char *st = inst ? "installed" : have > 0 ? "partial" : "absent";
        printf("%s\t%s\t%s\t%lld\t%s\t%lld\t%d\t%d\t%s\t%s\n", c->id, c->name, c->files[0].dest, cat_total(c), st, have, cat_fit(c, &h), c == best, c->note, c->kind);
    }
    return 0;
}

#ifndef _WIN32
static volatile pid_t g_pull_pid;
static void pull_sig(int s) { if (g_pull_pid > 0) kill(g_pull_pid, SIGTERM); signal(s, SIG_DFL); raise(s); }
#endif

static void mkdirs(const char *path) {
    char b[4300]; snprintf(b, sizeof b, "%s", path);
    for (char *q = b + 1; *q; q++) if (*q == '/') { *q = 0;
#ifdef _WIN32
        _mkdir(b);
#else
        mkdir(b, 0755);
#endif
        *q = '/'; }
#ifdef _WIN32
    _mkdir(b);
#else
    mkdir(b, 0755);
#endif
}

/* baixa o item para a pasta. Linhas na saida: PROGRESS <bytes> <total> <bytes por segundo>, VERIFY <bytes>,
   DONE <arquivo> ou ERROR <motivo>. O arquivo parcial (.part) fica na pasta quando o download para: a proxima
   chamada continua de onde parou. KATANA_PULL_URL troca a origem (testes); o sha256 e sempre conferido. */
static int pull_file(const CatItem *c, const CatFile *f, const char *dir) {
    char dst[4200], part[4300], url[1024], hex[65];
    mkdirs(dir);
    snprintf(dst, sizeof dst, "%s/%s", dir, f->dest);
    { char d2[4200]; snprintf(d2, sizeof d2, "%s", dst); char *sl = strrchr(d2, '/'); if (sl) { *sl = 0; mkdirs(d2); } }
    snprintf(part, sizeof part, "%s.part", dst);
    if (file_bytes(dst) == f->bytes) { { if (g_pull_human) printf("\r  ok: %s%30s\n", f->dest, ""); else printf("DONE\t%s\n", dst); } return 0; }
    HwInfo h; hw_probe(&h, dir);
    /* parcial maior que o arquivo (sobra de outra revisao): retomar falharia para sempre; recomeca do zero */
    if (file_bytes(part) > f->bytes) remove(part);
    const long long have0 = file_bytes(part) > 0 ? file_bytes(part) : 0;
    if (h.disk_gb > 0 && (f->bytes - have0) / 1073741824.0 + 0.5 > h.disk_gb) {
        printf("ERROR\tespaco em disco insuficiente: faltam %.1f GB e a pasta tem %.1f GB livres\n", (f->bytes - have0) / 1073741824.0, h.disk_gb);
        return 1;
    }
    const char *alt = getenv("KATANA_PULL_URL");
    if (alt && alt[0]) snprintf(url, sizeof url, "%s", alt);
    else snprintf(url, sizeof url, "https://huggingface.co/%s/resolve/%s/%s", c->repo, c->rev, f->remote);
    fflush(stdout);
    int rc = 1;
    if (have0 == f->bytes) rc = 0;          /* parcial ja completo: so falta conferir */
    else {
        /* repositorio privado: HF_TOKEN vira o cabecalho de autorizacao (so para o Hugging Face) */
        const char *tok = getenv("HF_TOKEN"); char auth[600] = "";
        if (tok && *tok && strstr(url, "://huggingface.co/")) snprintf(auth, sizeof auth, "Authorization: Bearer %s", tok);
        char *av[] = {"curl", "-sS", "-L", "--fail", "--retry", "3", "--connect-timeout", "20", "-C", "-", "-o", part, url, auth[0] ? "-H" : NULL, auth, NULL};
#ifdef _WIN32
        WinProc wp;      /* o curl que vem com o Windows: baixar modelo nao depende do Git */
        if (!win_spawn_argv(&wp, av, WP_OUT_KEEP | WP_ERR_KEEP)) { printf("ERROR\to programa curl nao esta instalado\n"); return 1; }
#else
        signal(SIGTERM, pull_sig); signal(SIGINT, pull_sig);
        const pid_t pid = fork();
        if (pid == 0) { execvp("curl", av); _exit(127); }
        if (pid < 0) { printf("ERROR\tnao foi possivel iniciar o curl\n"); return 1; }
        g_pull_pid = pid; int st = 0;
#endif
        long long last = have0;
        for (;;) {
#ifdef _WIN32
            const int done = win_exited(&wp, 0, &rc);
#else
            const int done = waitpid(pid, &st, WNOHANG) == pid;
#endif
            const long long now = file_bytes(part) > 0 ? file_bytes(part) : 0;
            if (g_pull_human) printf("\r  %s: %.2f de %.2f GB (%.0f MB/s)   ", f->dest, now / 1073741824.0, f->bytes / 1073741824.0, (now - last) / 1048576.0);
            else printf("PROGRESS\t%lld\t%lld\t%lld\n", now, f->bytes, now - last);
            fflush(stdout);
            last = now;
            if (done) break;
            sleep(1);
        }
#ifdef _WIN32
        win_close(&wp, 0);
#else
        g_pull_pid = 0;
        rc = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
        if (rc == 127) { printf("ERROR\to programa curl nao esta instalado\n"); return 1; }
#endif
    }
    const long long got = file_bytes(part);
    if (rc != 0 && got != f->bytes) {
        printf("ERROR\tdownload interrompido (curl %d) em %.2f de %.2f GB; chame de novo para continuar\n", rc, (got > 0 ? got : 0) / 1073741824.0, f->bytes / 1073741824.0);
        return 1;
    }
    if (!f->sha || !f->sha[0]) { remove(part); printf("ERROR\tcatalogo sem sha256 para %s: o download nao e aceito sem conferencia\n", f->dest); return 1; }
    if (got != f->bytes || !sha_file(part, hex, 1) || strcmp(hex, f->sha) != 0) {
        remove(part);
        printf("ERROR\to arquivo baixado nao confere com o esperado (tamanho ou sha256); foi apagado, baixe de novo\n");
        return 1;
    }
#ifdef _WIN32
    remove(dst);        /* no Windows o rename nao troca um arquivo que ja existe (um antigo, de outro tamanho) */
#endif
    if (rename(part, dst) != 0) { printf("ERROR\tnao foi possivel gravar %s\n", dst); return 1; }
    { if (g_pull_human) printf("\r  ok: %s%30s\n", f->dest, ""); else printf("DONE\t%s\n", dst); }
    return 0;
}

/* baixa todos os arquivos do item; cada um e conferido pelo sha256 do catalogo */
static int pull_cmd(const char *id, const char *dir) {
    const CatItem *c = cat_find(id);
    if (!c) { printf("ERROR\tmodelo desconhecido: %s (veja katana catalog)\n", id); return 1; }
    for (int k = 0; k < c->nfiles; k++) if (pull_file(c, &c->files[k], dir) != 0) return 1;
    return 0;
}

/* pasta de modelos quando nenhuma e dada: KATANA_MODELS, models= do katana.cfg (katana install grava), ./models se existir,
   a pasta models ao lado do executavel (pelo caminho real: vale quando o katana roda por um link, de outra pasta), senao ~/.katana/models */
static int lc_cfg_get(const char *key, char *out, size_t cap);
static const char *models_dir(void) {
    static char d[4096];
    const char *e = getenv("KATANA_MODELS");
    struct stat st;
    if (e && e[0]) return e;
    if (lc_cfg_get("models", d, sizeof d) && stat(d, &st) == 0 && S_ISDIR(st.st_mode)) return d;
    if (stat("models", &st) == 0) return "models";
    { char ed[3900]; if (exe_dir(ed, sizeof ed)) { snprintf(d, sizeof d, "%s/models", ed); if (stat(d, &st) == 0 && S_ISDIR(st.st_mode)) return d; } }
    const char *home = getenv("HOME");
#ifdef _WIN32
    if (!home) home = getenv("USERPROFILE");
#endif
    snprintf(d, sizeof d, "%s/.katana", home ? home : ".");
#ifdef _WIN32
    _mkdir(d);
#else
    mkdir(d, 0755);
#endif
    snprintf(d, sizeof d, "%s/.katana/models", home ? home : ".");
#ifdef _WIN32
    _mkdir(d);
#else
    mkdir(d, 0755);
#endif
    return d;
}

/* ---------- katana setup ----------
 * katana setup [pasta] [--yes] [--all] [--with vision,embedder,image,3d,<id>...]
 * Mostra a maquina, escolhe o LLM recomendado que cabe e oferece os extras (visao, embedder, imagem). Padrao: LLM + visao +
 * embedder; imagem e 3d sao opcionais por causa do tamanho (--all marca tudo). Sem terminal e sem --yes: so imprime o plano e sai com 0. */
static int dir_has_prefix(const char *dir, const char *pre) {
    DIR *d = opendir(dir); struct dirent *de; int hit = 0;
    while (d && !hit && (de = readdir(d))) hit = ci_ncmp(de->d_name, pre, (int)strlen(pre)) == 0;
    if (d) closedir(d);
    return hit;
}
static int setup_ask(const char *q, int def) {
    char l[64];
    printf("%s [%s] ", q, def ? "Y/n" : "y/N"); fflush(stdout);
    if (!fgets(l, sizeof l, stdin)) return def;
    if (l[0] == 'y' || l[0] == 'Y' || l[0] == 's' || l[0] == 'S') return 1;
    if (l[0] == 'n' || l[0] == 'N') return 0;
    return def;
}

static double setup_left_gb(const CatItem *c, const char *dir) {
    int in; const long long have = cat_have(c, dir, &in);
    return in ? 0.0 : (cat_total(c) - have) / 1073741824.0;
}

static int setup_cmd(int argc, char **argv) {
    const char *dir = NULL, *with = NULL;
    int yes = 0, all = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--yes") || !strcmp(argv[i], "-y")) yes = 1;
        else if (!strcmp(argv[i], "--all")) all = 1;
        else if (!strcmp(argv[i], "--with") && i + 1 < argc) with = argv[++i];
        else if (argv[i][0] != '-') dir = argv[i];
        else { fprintf(stderr, "katana setup: opcao desconhecida: %s\nuso: katana setup [pasta] [--yes] [--all] [--with vision,embedder,image,3d]\n", argv[i]); return 2; }
    }
    if (!dir) dir = models_dir();
    mkdirs(dir);
    const int tty = K_ISATTY(0);
    HwInfo h; hw_probe(&h, dir);
    printf("Machine: %.0f GB RAM, %d cores, GPU: %s%s, %.0f GB free in %s\n\n", h.ram_gb, h.cores, h.gpu[0] ? h.gpu : "none",
           h.gpu[0] ? "" : " (CPU only)", h.disk_gb, dir);
    const CatItem *best = cat_best(&h);
    int have_llm = 0;
    for (int i = 0; i < N_CAT; i++) { int in; cat_have(&g_cat[i], dir, &in); if (in && !strcmp(g_cat[i].kind, "llm")) have_llm = 1; }
    if (!best && !have_llm) { printf("No language model in the catalog fits this machine (minimum 24 GB of RAM).\n"); return 1; }
    int sel[64] = {0};
    for (int i = 0; i < N_CAT && i < 64; i++) {
        const CatItem *c = &g_cat[i];
        const int llm = !strcmp(c->kind, "llm");
        if (llm) sel[i] = (c == best && !have_llm);
        else if (!strcmp(c->kind, "image") || !strcmp(c->kind, "3d")) sel[i] = all;
        else sel[i] = strcmp(c->id, "qwen4-vision") != 0 || dir_has_prefix(dir, "Qwen4-35B-A3B");      /* o projetor so serve ao modelo dele */
        if (with) {                         /* --with: lista separada por virgula de tipos ou ids; acrescenta ao padrao */
            char w[512]; snprintf(w, sizeof w, "%s", with);
            for (char *t = strtok(w, ","); t; t = strtok(NULL, ","))
                if (!strcmp(t, c->kind) ? (!llm || c == best) : !strcmp(t, c->id)) sel[i] = 1;
        }
        if (all && !llm) sel[i] = 1;
        int in; cat_have(c, dir, &in);
        if (in || (llm && cat_fit(c, &h) == 0)) sel[i] = 0;
    }
    printf("    %-18s %-9s %9s %9s  %s\n", "item", "kind", "size", "to fetch", "status");
    for (int i = 0; i < N_CAT; i++) {
        const CatItem *c = &g_cat[i];
        int in; const long long have = cat_have(c, dir, &in);
        const char *st = in ? "installed" : (!strcmp(c->kind, "llm") && cat_fit(c, &h) == 0) ? "does not fit in RAM" : have > 0 ? "partial (resumes)" : "not installed";
        printf("[%c] %-18s %-9s %6.1f GB %6.1f GB  %s%s\n", sel[i] ? 'x' : ' ', c->id, c->kind, cat_total(c) / 1073741824.0, setup_left_gb(c, dir), st, c == best ? " (recommended)" : "");
        printf("      %s\n", c->note);
    }
    if (!tty && !yes) {
        double s = 0;
        for (int i = 0; i < N_CAT; i++) if (sel[i]) s += setup_left_gb(&g_cat[i], dir);
        printf("\nPlan: download %.1f GB (marked [x]) with %.1f GB free. Run `katana setup --yes` to do it (add --with image or --with 3d for those models, or --all).\n", s, h.disk_gb);
        return 0;
    }
    if (!yes) {
        printf("\n");
        for (int i = 0; i < N_CAT; i++) {
            const CatItem *c = &g_cat[i];
            int in; cat_have(c, dir, &in);
            if (in || (!strcmp(c->kind, "llm") && c != best)) continue;
            char q[200]; snprintf(q, sizeof q, "Download %s (%.1f GB)?", c->name, setup_left_gb(c, dir));
            sel[i] = setup_ask(q, sel[i]);
        }
    }
    double need_gb = 0;
    for (int i = 0; i < N_CAT; i++) if (sel[i]) need_gb += setup_left_gb(&g_cat[i], dir);
    if (need_gb == 0) printf("\nNothing to download.\n");
    else if (h.disk_gb > 0 && need_gb + 0.5 > h.disk_gb) {
        printf("\nNot enough disk: %.1f GB needed, %.1f GB free in %s. Free some space or pick fewer items.\n", need_gb, h.disk_gb, dir);
        return 1;
    }
    g_pull_human = 1;
    for (int i = 0; i < N_CAT; i++) {
        if (!sel[i]) continue;
        printf("\n== %s ==\n", g_cat[i].name); fflush(stdout);
        if (pull_cmd(g_cat[i].id, dir) != 0) { printf("\nsetup stopped; run `katana setup` again to resume.\n"); return 1; }
    }
    printf("\nReady. To start:\n  katana            terminal agent in the current folder\n  katana web        the agent in your browser\n  katana-desktop    native desktop app (if installed)\n");
    return 0;
}

/* ---------- teste sem rede e sem modelo: katana catalogtest ----------
 * Itens minusculos e um "servidor" file:// (KATANA_PULL_URL) numa pasta temporaria (TMPDIR ou /tmp). */
#ifndef _WIN32
static int cat_put(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const int ok = fwrite(p, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}
static int catalogtest(void) {
    int n = 0, fail = 0;
#define CAT_EXPECT(cond, what) do { n++; if (!(cond)) { fail++; printf("FAILED: %s\n", what); } } while (0)
    /* o catalogo que vai no binario: ids e destinos unicos, sha256 e tamanho em todo arquivo */
    for (int i = 0; i < N_CAT; i++) {
        const CatItem *c = &g_cat[i];
        char w[160];
        snprintf(w, sizeof w, "catalog item %s", c->id);
        int ok = c->nfiles > 0 && (!strcmp(c->kind, "llm") || !strcmp(c->kind, "vision") || !strcmp(c->kind, "embedder") || !strcmp(c->kind, "image") || !strcmp(c->kind, "3d"));
        for (int k = 0; k < c->nfiles; k++) {
            const CatFile *f = &c->files[k];
            ok = ok && f->bytes > 0 && strlen(f->sha) == 64 && strspn(f->sha, "0123456789abcdef") == 64 && f->dest[0] != '/' && !strstr(f->dest, "..");
            for (int j = 0; j < N_CAT; j++) for (int q = 0; q < g_cat[j].nfiles; q++)
                if ((j != i || q != k) && !strcmp(g_cat[j].files[q].dest, f->dest)) ok = 0;
        }
        CAT_EXPECT(ok && cat_find(c->id) == c, w);
    }
    CAT_EXPECT(!cat_find("no-such-model"), "unknown id");
    /* o que cabe e o recomendado, com maquinas inventadas */
    { HwInfo h; memset(&h, 0, sizeof h); h.ram_gb = 8;
      CAT_EXPECT(!cat_best(&h), "8 GB: no language model");
      h.ram_gb = 128; const CatItem *b = cat_best(&h);
      CAT_EXPECT(b && !strcmp(b->kind, "llm") && cat_fit(b, &h) == 2, "128 GB: recommends a language model that runs well"); }

    char base[2000], url[3200], dir[2100], src[2100], dst[3400], part[3500], hex[65];
    const char *tmp = getenv("TMPDIR");
    snprintf(base, sizeof base, "%s/katana-catalogtest-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(base)) { printf("catalogtest: cannot create a temporary folder\n"); return 1; }
    snprintf(dir, sizeof dir, "%s/models", base);
    snprintf(src, sizeof src, "%s/remote.bin", base);
    snprintf(url, sizeof url, "file://%s", src);
    snprintf(dst, sizeof dst, "%s/sub/tiny.bin", dir);
    snprintf(part, sizeof part, "%s.part", dst);
    static unsigned char data[5000];
    for (int i = 0; i < (int)sizeof data; i++) data[i] = (unsigned char)(i * 31 + 7);
    CAT_EXPECT(cat_put(src, data, sizeof data) && sha_file(src, hex, 0) && strlen(hex) == 64, "tiny remote file");
    const CatFile f = { "tiny.bin", "sub/tiny.bin", hex, (long long)sizeof data };
    const CatItem it = { "tiny", "tiny", "llm", "x/y", "main", &f, 1, 1, 0, "" };
    const char *old = getenv("KATANA_PULL_URL"); char *keep = old ? strdup(old) : NULL;
    setenv("KATANA_PULL_URL", url, 1);
    int inst = 0;
    CAT_EXPECT(cat_have(&it, dir, &inst) == 0 && !inst, "absent");
    CAT_EXPECT(pull_file(&it, &f, dir) == 0 && file_bytes(dst) == f.bytes && file_bytes(part) < 0, "download into a subfolder, checked and renamed");
    CAT_EXPECT(cat_have(&it, dir, &inst) == f.bytes && inst, "installed");
    CAT_EXPECT(pull_file(&it, &f, dir) == 0, "already there");
    remove(dst);
    CAT_EXPECT(cat_put(part, data, 1234), "partial file");
    CAT_EXPECT(cat_have(&it, dir, &inst) == 1234 && !inst, "partial is counted");
    CAT_EXPECT(pull_file(&it, &f, dir) == 0 && sha_file(dst, url, 0) && !strcmp(url, hex), "resumes the partial file");
    snprintf(url, sizeof url, "file://%s", src);
    remove(dst);
    CAT_EXPECT(cat_put(part, data, sizeof data), "complete partial file");
    setenv("KATANA_PULL_URL", "file:///nonexistent", 1);
    CAT_EXPECT(pull_file(&it, &f, dir) == 0 && file_bytes(dst) == f.bytes, "complete partial: only checked, nothing downloaded");
    remove(dst);
    CAT_EXPECT(pull_file(&it, &f, dir) == 1 && file_bytes(dst) < 0, "unreachable source fails");
    setenv("KATANA_PULL_URL", url, 1);
    { static unsigned char big[6000]; CAT_EXPECT(cat_put(part, big, sizeof big), "oversized partial file"); }
    CAT_EXPECT(pull_file(&it, &f, dir) == 0 && file_bytes(dst) == f.bytes, "oversized partial: starts over");
    remove(dst);
    data[10] ^= 1;
    CAT_EXPECT(cat_put(src, data, sizeof data), "tampered remote file");
    CAT_EXPECT(pull_file(&it, &f, dir) == 1 && file_bytes(dst) < 0 && file_bytes(part) < 0, "wrong sha256: refused and deleted");
    const CatFile nosha = { "tiny.bin", "sub/tiny.bin", "", (long long)sizeof data };
    CAT_EXPECT(pull_file(&it, &nosha, dir) == 1 && file_bytes(dst) < 0, "no sha256 in the catalog: refused");
    if (keep) { setenv("KATANA_PULL_URL", keep, 1); free(keep); } else unsetenv("KATANA_PULL_URL");
    remove(src); remove(part); remove(dst);
    { char d[3300]; snprintf(d, sizeof d, "%s/sub", dir); rmdir(d); } rmdir(dir); rmdir(base);
    printf("catalogtest: %d tests, %d failures\n", n, fail);
    return fail != 0;
#undef CAT_EXPECT
}
#else
static int catalogtest(void) { printf("catalogtest: not available on Windows\n"); return 0; }
#endif
