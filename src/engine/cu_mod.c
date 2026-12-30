/* CUDA: junta a camada de execucao, o emissor de PTX dos produtos e o PTX dos kernels de apoio; cu_kmod() compila os ultimos uma vez. */
#include "engine/cu_rt.c"
#include "engine/cu_ptx.c"
#include "engine/cu_kern.inc"
static void *cu_kmod(void) {
    static void *m; static int tried;
    if (!tried) { tried = 1; m = cu_module((const char *)cu_kern_ptx); }
    return m;
}
#include "engine/cu_sdkern.inc"
/* modulo dos kernels do Stable Diffusion (tools/cuda/sdkern.cu) */
static void *cu_sdmod(void) {
    static void *m; static int tried;
    if (!tried) { tried = 1; m = cu_module((const char *)cu_sdkern_ptx); }
    return m;
}
#include "engine/cu_tlkern.inc"
/* modulo dos kernels do gerador de objetos 3D (tools/cuda/tlkern.cu) */
static void *cu_tlmod(void) {
    static void *m; static int tried;
    if (!tried) { tried = 1; m = cu_module((const char *)cu_tlkern_ptx); }
    return m;
}
