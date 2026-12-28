/* ---------- modulo hardware: a maquina, notas por arquitetura e kernels de exemplo (docs/hardware.md) ---------- */
#include "hw/hwdetect.c"               /* hardware desta maquina: CPUID/hwcaps, nucleos, caches, NUMA, GPUs e limites pelo Vulkan */
#include "tools/hardware.c"            /* Hardware: a maquina, notas por arquitetura e kernels de exemplo (docs/hardware.md) */

static const CtTool MOD_HARDWARE_TOOLS[] = {
    {"Hardware", ct_hardware, 1, CT_HARDWARE_DESC, CT_HARDWARE_PROPS, CT_HARDWARE_REQ},
};
static const ModCmd MOD_HARDWARE_CMDS[] = {
    {"hardware", hardware_cmd, NULL},
};
static const Module MOD_hardware = {
    .name = "hardware",
    .desc = "what this machine has (CPU, caches, GPUs) and notes on each architecture",
    MOD_LIST(tools, MOD_HARDWARE_TOOLS),
    MOD_LIST(cmds, MOD_HARDWARE_CMDS),
};
