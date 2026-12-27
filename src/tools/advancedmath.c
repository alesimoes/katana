/* ---------- tools/advancedmath.c: AdvancedMath, a matematica avancada de src/math/ como ferramenta do agente (docs/math.md) ----------
 * Uma ferramenta so, chamada pelo nome com op e os argumentos da operacao: o prompt leva a assinatura curta, e a lista de operacoes
 * vem na resposta de uma chamada sem op (nada de inchar o prompt). Cada pedido tem prazo (time_ms, KATANA_MATH_MS) e teto de
 * memoria (KATANA_MATH_MB); o erro diz o que mudar. KATANA_ADVMATH=0 desliga e tira a ferramenta da lista. */
static int am_off(void) { const char *e = getenv("KATANA_ADVMATH"); return e && atoi(e) == 0; }
static const char CT_ADVANCEDMATH_DESC[] =
    "Exact and symbolic advanced mathematics, computed instead of guessed. Pass op plus that operation's own arguments (top level or inside input). "
    "Call with no op to get every operation with its arguments. Areas and ops: number theory (isprime, factor, dlog, sqrtmod, crt, order, primitive_root, "
    "prime_pi, continued_fraction, pell, ...); symbolic (simplify, expand, evaluate); calculus (diff, integrate, series, limit, ode); polynomials "
    "(factor_poly, roots, poly_gcd, resultant, discriminant, partial_fractions, groebner, solve_system); elliptic curves (ec_order, ec_add, ec_mul, "
    "ec_dlog, ec_torsion, ec_info); lattices (lll, svp, cvp, hnf, snf, integer_relation, minpoly); algebra (perm_group, perm, gf, unit_group); logic "
    "(sat, tautology, equivalent, truth_table, simplify_bool); information and codes (entropy, capacity, huffman, hamming, reed_solomon, bch, ldpc); "
    "optimization (lp, ilp, qp); geometry (curvature, einsum). Big integers and fractions are exact; expressions use x^2, sqrt, sin, exp, log, pi. "
    "An error starts with error: and says what to change. time_ms caps the work (default 20000, max 120000).";
static const char CT_ADVANCEDMATH_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"The operation, like factor, integrate, ec_order, lll, sat, lp; omit it to list them all\"}, "
    "\"input\": {\"type\": \"object\", \"description\": \"The operation's arguments, if not given at the top level (like {\\\"n\\\": \\\"2^67-1\\\"})\"}, "
    "\"time_ms\": {\"type\": \"integer\", \"description\": \"Time limit for this call in milliseconds (default 20000, max 120000)\"}";
static const char CT_ADVANCEDMATH_REQ[] = "";
static void ct_advancedmath(const char *js, const char *end, char *out, size_t cap) {
    if (am_off()) { snprintf(out, cap, "error: AdvancedMath is turned off (KATANA_ADVMATH=0). Unset KATANA_ADVMATH to use it."); return; }
    const char *p = ct_obj(js, end);
    xm_run(p ? p : js, end, out, cap);
}
