/* ---------- math/tool.c: a ferramenta AdvancedMath (tabela de operacoes, entrada, autoteste) ----------
 * Uma ferramenta com op em vez de dezenas: o prompt so ganha a assinatura AdvancedMath(op, ...). Sem op, ou com uma op
 * desconhecida, devolve a lista por area; toda falha diz o que fazer em seguida e traz o uso da op.
 * Prazo: time_ms (padrao KATANA_MATH_MS ou 20000, teto 120000). Memoria: KATANA_MATH_MB (padrao 1024). */
static const XmOp g_xm_ops[] = {
    XM_OPS_NT
    XM_OPS_CALC
    XM_OPS_EC
    XM_OPS_LAT
    XM_OPS_ALG
    XM_OPS_LOGIC
    XM_OPS_CODES
    XM_OPS_OPT
    XM_OPS_TENSOR
    XM_OPS_GB
};
/* uma ferramenta deste formato: nome, operacoes e o rodape da lista. AdvancedMath e a primeira; Poker (src/games) usa a mesma entrada */
typedef struct { const char *name; const XmOp *ops; int n; const char *foot; } XmTool;
static const XmTool g_xm_math = {"AdvancedMath", g_xm_ops, (int)(sizeof g_xm_ops / sizeof g_xm_ops[0]),
    "Exact integers and rationals of any size; numbers may be written as expressions (2^127-1, 10!+1, fib(300)). time_ms sets the time limit (default 20000, max 120000)."};
static const XmOp *g_xm_cur;

static void xm_list_ops(const XmTool *T) {
    const char *area = "";
    xm_p("%s operations (call %s(op=..., <arguments>); arguments may also go inside input={...}):", T->name, T->name);
    for (int i = 0; i < T->n; i++) {
        if (strcmp(area, T->ops[i].area)) { area = T->ops[i].area; xm_p("\n[%s]", area); }
        xm_p("\n  %s(%s): %s", T->ops[i].name, T->ops[i].args, T->ops[i].what);
    }
    xm_p("\n%s\n", T->foot);
}
/* nome mais parecido (distancia de edicao) para sugerir */
static int xm_edit(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b), d[40][40];
    if (la > 38 || lb > 38) return 99;
    for (int i = 0; i <= la; i++) d[i][0] = i;
    for (int j = 0; j <= lb; j++) d[0][j] = j;
    for (int i = 1; i <= la; i++) for (int j = 1; j <= lb; j++) {
        int c = d[i - 1][j - 1] + (tolower((unsigned char)a[i - 1]) != tolower((unsigned char)b[j - 1]));
        if (d[i - 1][j] + 1 < c) c = d[i - 1][j] + 1;
        if (d[i][j - 1] + 1 < c) c = d[i][j - 1] + 1;
        d[i][j] = c;
    }
    return d[la][lb];
}
/* executa um pedido; devolve 0 se deu certo, 1 se e erro (o texto em out ja comeca com "error: ") */
static int xm_run_tool(const XmTool *T, const char *js, const char *end, char *out, size_t cap) {
    g_xo.p = out; g_xo.cap = cap; g_xo.n = 0; g_xo.cut = 0; out[0] = 0;
    xm_list_init();
    g_xm.err[0] = 0; g_xm.stage = NULL; g_xm.hint = NULL; g_xm_soft = 0; g_xm.live = 0; g_xm.peak = 0;
    g_xm_rng = 0x9E3779B97F4A7C15ull;
    const char *mb = getenv("KATANA_MATH_MB"); g_xm.cap = (size_t)(mb && atol(mb) > 0 ? atol(mb) : 1024) << 20;
    g_xm.t0 = xm_now(); g_xm.deadline = 0;
    g_xm_cur = NULL;
    volatile int failed = 0;
    g_xm.armed = 1;
    if (setjmp(g_xm.jb)) { failed = 1; goto done; }
    {
        /* aceita {"arguments": {...}} ou o objeto dos argumentos direto */
        const char *p = js; while (p < end && isspace((unsigned char)*p)) p++;
        if (p < end && *p == '{') { const char *q = p + 1; while (q < end && isspace((unsigned char)*q)) q++; if (end - q > 11 && !strncmp(q, "\"arguments\"", 11)) { p = q + 11; while (p < end && *p != '{') p++; } }
        g_xargs = xj_parse(&p, end, 0);
        if (!g_xargs || g_xargs->t != XJ_OBJ) xm_fail("the arguments must be a JSON object, like {\"op\": \"factor\", \"n\": \"2^67-1\"}.");
        g_xin = xj_get(g_xargs, "input");
        if (g_xin && g_xin->t == XJ_STR) { const char *q = g_xin->s; g_xin = xj_parse(&q, q + strlen(q), 0); }
        if (g_xin && g_xin->t != XJ_OBJ) g_xin = NULL;
        long long ms = 0; const char *env = getenv("KATANA_MATH_MS");
        ms = env && atoll(env) > 0 ? atoll(env) : 20000;
        { XJ *t = xj_get(g_xargs, "time_ms"); if (!t) t = xj_get(g_xin, "time_ms"); if (t && xj_text(t)) ms = atoll(xj_text(t)); }
        if (ms < 100) ms = 100;
        if (ms > 120000) ms = 120000;
        g_xm.deadline = g_xm.t0 + ms / 1000.0; g_xm.wall_deadline = xm_wall() + 4 * ms / 1000.0;
        const char *op = xa_str("op", NULL);
        if (!op || !*op) { xm_list_ops(T); goto done; }
        for (int i = 0; i < T->n; i++) if (!strcasecmp(T->ops[i].name, op)) { g_xm_cur = &T->ops[i]; break; }
        if (!g_xm_cur) {
            int best = 99, bi = -1;
            for (int i = 0; i < T->n; i++) { int d = xm_edit(op, T->ops[i].name); if (strstr(T->ops[i].name, op) || strstr(op, T->ops[i].name)) d = 1; if (d < best) { best = d; bi = i; } }
            if (bi >= 0 && best <= 3) snprintf(g_xm.err, sizeof g_xm.err, "unknown op \"%s\"; did you mean %s(%s)? Call again with that op.", op, T->ops[bi].name, T->ops[bi].args);
            else snprintf(g_xm.err, sizeof g_xm.err, "unknown op \"%s\". Pick one from the list below.", op);
            failed = 1; goto done;
        }
        g_xm_cur->fn();
        if (!g_xo.n) xm_ps("done\n");
    }
done:
    g_xm.armed = 0;
    if (failed) {
        /* o erro vai na frente; a saida parcial (se houver) depois */
        char *partial = g_xo.n ? xm_strndup(g_xo.p, g_xo.n) : NULL;
        g_xo.n = 0; g_xo.cut = 0;
        xm_p("error: %s", g_xm.err);
        if (g_xm_cur) xm_p("\nUsage: %s(op=\"%s\", %s): %s", T->name, g_xm_cur->name, g_xm_cur->args, g_xm_cur->what);
        else if (strstr(g_xm.err, "unknown op")) { xm_ps("\n"); xm_list_ops(T); }
        if (partial) { xm_ps("\npartial output before the error:\n"); xm_ps(partial); }
    }
    while (g_xo.n && g_xo.p[g_xo.n - 1] == '\n') g_xo.p[--g_xo.n] = 0;
    xm_free_all();
    g_xargs = g_xin = NULL;
    return failed;
}
static int xm_run(const char *js, const char *end, char *out, size_t cap) { return xm_run_tool(&g_xm_math, js, end, out, cap); }

/* ---- autoteste: resultados conhecidos (katana mathtest; tools/mathtest) ---- */
static const XmTest g_xm_tests[] = {
    XM_TESTS_NT
    XM_TESTS_CALC
    XM_TESTS_EC
    XM_TESTS_LAT
    XM_TESTS_ALG
    XM_TESTS_LOGIC
    XM_TESTS_CODES
    XM_TESTS_OPT
    XM_TESTS_TENSOR
    XM_TESTS_GB
};
static int xm_selftest_tool(const XmTool *T, const XmTest *ts, int n, const char *label, int verbose) {
    static char out[1 << 18];
    int fail = 0;
    for (int i = 0; i < n; i++) {
        const char *js = ts[i].json;
        const double t0 = xm_now();
        xm_run_tool(T, js, js + strlen(js), out, sizeof out);
        const double ms = (xm_now() - t0) * 1000;
        const int ok = strstr(out, ts[i].expect) != NULL && (strncmp(out, "error:", 6) || !strncmp(ts[i].expect, "error:", 6));
        if (!ok) fail++;
        if (!ok || verbose) printf("%s %6.0f ms  %s\n", ok ? "ok  " : "FAIL", ms, js);
        if (!ok) printf("     expected: %s\n     got:      %.600s\n", ts[i].expect, out);
    }
    printf("%s: %d tests, %d failures\n", label, n, fail);
    return fail != 0;
}
static int xm_selftest(int verbose) { return xm_selftest_tool(&g_xm_math, g_xm_tests, (int)(sizeof g_xm_tests / sizeof g_xm_tests[0]), "mathtest", verbose); }
/* linha de comando do teste isolado e de `katana mathtest`: sem argumento roda o autoteste; "-v" mostra cada um;
 * "<op> '<json>'" roda uma operacao */
static int xm_cli_tool(const XmTool *T, int argc, char **argv) {
    static char out[1 << 20];
    char js[65536];
    if (argc >= 2) {
        /* acrescenta "op" ao objeto dado */
        const char *body = argv[1]; while (*body && *body != '{') body++;
        if (*body == '{') snprintf(js, sizeof js, "{\"op\":\"%s\",%s", argv[0], body + 1);
        else snprintf(js, sizeof js, "{\"op\":\"%s\"}", argv[0]);
        if (strstr(js, ",}")) { char *q = strstr(js, ",}"); memmove(q, q + 1, strlen(q)); }
    } else snprintf(js, sizeof js, "%s", argv[0][0] == '{' ? argv[0] : "{}");
    const int r = xm_run_tool(T, js, js + strlen(js), out, sizeof out);
    printf("%s\n", out);
    return r;
}
static int xm_cli(int argc, char **argv) {
    if (argc == 0 || !strcmp(argv[0], "selftest")) return xm_selftest(0);
    if (!strcmp(argv[0], "-v")) return xm_selftest(1);
    return xm_cli_tool(&g_xm_math, argc, argv);
}
