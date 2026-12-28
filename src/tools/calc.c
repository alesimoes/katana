/* ---------- ferramenta Calc ----------
 * A porta do agente (e de `katana tool Calc`) para o motor de calculo de src/compute/ (docs/compute.md). O modelo nao faz conta de
 * cabeca: escreve a expressao e recebe o valor. Listada so pelo nome no prompt; as funcoes todas estao em help(). */
static const char CT_CALC_DESC[] =
    "Computes a mathematical expression exactly. Use it for every calculation instead of working it out yourself: arithmetic, percentages, money, dates, unit conversion, "
    "big integers and fractions (exact), decimals with any number of digits, statistics and probability, number theory (isprime, factor, modpow), combinatorics, matrices (det, inv, solve, eig, svd), "
    "algebra and calculus (simplify, factor, solve, diff, integral, limit, taylor), numeric methods (roots, ode, fft, minimize, linprog, fit, montecarlo). "
    "Separate steps with ; or a new line and name values: a = 19.99*3; a*(1 + 8/100). Define functions: f(x) = x^2 + 1; f(3). Powers with ^, lists and matrices with [ ]. "
    "Examples: 2^200; 15% of 249.90; solve(x^2 - 5x + 6 = 0, x); integral(exp(-x^2), x, 0, inf); 60 mile/hour to km/h; days(\"2026-01-31\", \"2026-12-25\"); mean([1, 2, 4]). "
    "help() lists every function, help(\"calculus\") shows a group with its arguments.";
static const char CT_CALC_PROPS[] =
    "\"expression\": {\"type\": \"string\", \"description\": \"The calculation, e.g. 17.5*12 + 3, or steps separated by ;\"}, "
    "\"digits\": {\"type\": \"integer\", \"description\": \"Significant digits for results that are not exact (default: about 16; up to 10000)\"}, "
    "\"timeout_ms\": {\"type\": \"integer\", \"description\": \"Time limit in ms (default 10000, up to 120000)\"}";
static const char CT_CALC_REQ[] = "\"expression\"";
static void ct_calc(const char *js, const char *end, char *out, size_t cap) {
    char *x = ct_str(js, end, "expression");
    if (!x || !x[strspn(x, " \t\r\n")]) { free(x); snprintf(out, cap, "error: missing expression. Next: pass the calculation, e.g. {\"expression\": \"17.5*12 + 3\"}"); return; }
    const long long d = ct_int(js, end, "digits", 0), t = ct_int(js, end, "timeout_ms", 0);
    kc_run(x, d > 0 ? d > 1000000 ? 1000000 : (int)d : 0, t > 0 ? t > KC_MS_MAX ? KC_MS_MAX : (int)t : 0, out, cap < 100000 ? cap : 100000);
    free(x);
}
