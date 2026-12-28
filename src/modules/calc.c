/* ---------- modulo calc: calculo exato (docs/compute.md) ---------- */
#include "compute/base.c"              /* Calc: erros, prazo e arena do motor de calculo (docs/compute.md) */
#include "compute/bigint.c"            /* inteiros grandes */
#include "compute/bigfloat.c"          /* decimais com a precisao pedida */
#include "compute/value.c"             /* valores: inteiro, racional, decimal, complexo, lista, quantidade, data */
#include "compute/parse.c"             /* texto -> arvore */
#include "compute/symbolic.c"          /* simplificacao, derivada, primitiva, polinomios */
#include "compute/numtheory.c"         /* primos, modular, corpos finitos, combinatoria */
#include "compute/linalg.c"            /* matrizes */
#include "compute/units.c"             /* unidades, constantes fisicas, datas */
#include "compute/stats.c"             /* estatistica e distribuicoes */
#include "compute/numeric.c"           /* integral, raizes, otimizacao, EDO, FFT, esparsas */
#include "compute/calculus.c"          /* formas que recebem a expressao (solve, integral, ode, ...) */
#include "compute/funcs.c"             /* tabela das funcoes */
#include "compute/eval.c"              /* avaliador e kc_run */
#include "tools/calc.c"                /* ferramenta Calc */

static size_t mod_calc_prompt(char *out, size_t cap) {
    return (size_t)snprintf(out, cap, "%s",
        "- Numbers: never work out a calculation yourself. Any arithmetic, percentage, money, date, unit conversion, statistic or equation goes to Calc(expression=\"...\"), and the answer uses its result.\n");
}
static const CtTool MOD_CALC_TOOLS[] = {
    {"Calc", ct_calc, 1, CT_CALC_DESC, CT_CALC_PROPS, CT_CALC_REQ, 0, "expression"},
};
static const Module MOD_calc = {
    .name = "calc",
    .desc = "exact arithmetic, algebra, units, dates, statistics and equations (the Calc tool)",
    MOD_LIST(tools, MOD_CALC_TOOLS),
    .prompt = mod_calc_prompt,
};
