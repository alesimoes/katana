/* ---------- modulo math: matematica avancada (docs/math.md) ---------- */
#include "math/all.c"                    /* matematica avancada (docs/math.md): modulo isolado, prefixos x* */
#include "tools/advancedmath.c"          /* AdvancedMath: a matematica avancada como ferramenta */

static const CtTool MOD_MATH_TOOLS[] = {
    {"AdvancedMath", ct_advancedmath, 1, CT_ADVANCEDMATH_DESC, CT_ADVANCEDMATH_PROPS, CT_ADVANCEDMATH_REQ, CTF_STEP | CTF_PURE, "input", "*"},
};
static const ModCmd MOD_MATH_CMDS[] = {
    {"mathtest", xm_cli, NULL},
};
static const Module MOD_math = {
    .name = "math",
    .desc = "advanced exact math: number theory, algebra, lattices, optimization, logic",
    MOD_LIST(tools, MOD_MATH_TOOLS),
    MOD_LIST(cmds, MOD_MATH_CMDS),
};
