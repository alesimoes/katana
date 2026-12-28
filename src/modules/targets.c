/* ---------- modulo targets: compilar C e Rust para cada sistema (docs/targets.md) ---------- */
#include "tools/skillpack.c"             /* skills embutidas: compilar para cada sistema */
#include "tools/targets.c"               /* Targets e katana targets: C e Rust para Linux, Windows, macOS, Android e iOS */

static const CtTool MOD_TARGETS_TOOLS[] = {
    {"Targets", ct_targets, 0, CT_TARGETS_DESC, CT_TARGETS_PROPS, CT_TARGETS_REQ, CTF_STEP},
};
static const ModCmd MOD_TARGETS_CMDS[] = {
    {"targets", targets_cli, "  katana targets [show ALVO | new c|rust PASTA | try [ALVO] | ci | inspect ARQ]   compilar C e Rust para Linux, Windows, macOS, Android e iOS\n"},
};
static const Module MOD_targets = {
    .name = "targets",
    .desc = "compile C and Rust for Linux, Windows, macOS, Android and iOS",
    MOD_LIST(tools, MOD_TARGETS_TOOLS),
    MOD_LIST(cmds, MOD_TARGETS_CMDS),
    MOD_LIST(skills, SK_BUILD),
};
