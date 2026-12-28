/* ---------- ferramenta Perf (src/perf/, docs/perf.md): medir e entender o desempenho de um programa ----------
 * action = profile, counters, asm, vectorize, estimate, check, compare, cost, cpus. Tambem como "katana perf <acao> [chave=valor]". */
static const char CT_PERF_DESC[] =
    "Measures and explains the performance of a native program, per processor (Linux). action=profile runs command and shows where the CPU time goes by function, source line and instruction "
    "(build with -g); counters reports hardware counters; compare runs command and other in random alternated pairs and says whether the change is faster (use it to confirm every optimization); "
    "asm shows the generated code of a C/C++ file or binary (path) with the source beside it; vectorize tells which loops the compiler vectorized and why not; estimate gives the lowest cycles "
    "per loop iteration from published latency and port tables; check finds costly patterns (memory order, branches, division, aliasing, false sharing) with fixes; cost shows one instruction "
    "on every processor; cpus lists the processors with tables. Estimates are labelled ESTIMATE and are not measurements. profile, counters and compare execute the command given.";
static const char CT_PERF_PROPS[] =
    "\"action\": {\"type\": \"string\", \"description\": \"profile, counters, compare, asm, vectorize, estimate, check, cost or cpus.\"}, "
    "\"command\": {\"type\": \"string\", \"description\": \"profile, counters: the program to run with its arguments. compare: the version before.\"}, "
    "\"other\": {\"type\": \"string\", \"description\": \"compare: the version after.\"}, "
    "\"path\": {\"type\": \"string\", \"description\": \"asm, vectorize, estimate, check: C or C++ source, assembly or binary file.\"}, "
    "\"function\": {\"type\": \"string\", \"description\": \"Only this function. cost: the instruction, e.g. vdivps ymm0, ymm1, ymm2.\"}, "
    "\"line\": {\"type\": \"integer\", \"description\": \"Only the code of this source line.\"}, "
    "\"cpu\": {\"type\": \"string\", \"description\": \"Target processor (default: this machine); see action=cpus.\"}, "
    "\"flags\": {\"type\": \"string\", \"description\": \"Compiler flags of the project (-I, -D, -O, -m...).\"}, "
    "\"compiler\": {\"type\": \"string\", \"description\": \"Compiler (default: cc or c++).\"}, "
    "\"runs\": {\"type\": \"integer\", \"description\": \"compare: pairs of runs (default 15).\"}, "
    "\"seconds\": {\"type\": \"integer\", \"description\": \"Time limit.\"}, "
    "\"limit\": {\"type\": \"integer\", \"description\": \"Longest list to print.\"}";
static const char CT_PERF_REQ[] = "\"action\"";

#ifndef _WIN32
static void ct_perf(const char *js, const char *end, char *out, size_t cap) {
    static const char *const K[] = {"action", "command", "other", "path", "function", "flags", "compiler", "cpu"};
    char *v[8]; for (int i = 0; i < 8; i++) v[i] = ct_str(js, end, K[i]);
    PfReq r = { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
                (long)ct_int(js, end, "line", 0), (long)ct_int(js, end, "runs", 0), (long)ct_int(js, end, "seconds", 0), (long)ct_int(js, end, "limit", 0) };
    pf_run(&r, out, cap);
    for (int i = 0; i < 8; i++) free(v[i]);
}
static int perf_cmd(int argc, char **argv) {
    static char out[1 << 17]; PfReq r; memset(&r, 0, sizeof r); r.action = argc ? argv[0] : "cpus";
    for (int i = 1; i < argc; i++) {
        char *e = strchr(argv[i], '='); if (!e) { printf("error: \"%s\" is not key=value\n", argv[i]); return 2; }
        const size_t k = (size_t)(e - argv[i]); const char *x = e + 1;
#define PF_KEY(n) (k == strlen(n) && !strncmp(argv[i], n, k))
        if (PF_KEY("command")) r.command = x; else if (PF_KEY("other")) r.other = x; else if (PF_KEY("path")) r.path = x; else if (PF_KEY("function")) r.function = x;
        else if (PF_KEY("flags")) r.flags = x; else if (PF_KEY("compiler")) r.compiler = x; else if (PF_KEY("cpu")) r.cpu = x; else if (PF_KEY("line")) r.line = atol(x);
        else if (PF_KEY("runs")) r.runs = atol(x); else if (PF_KEY("seconds")) r.seconds = atol(x); else if (PF_KEY("limit")) r.limit = atol(x);
        else { printf("error: unknown key %.*s\n", (int)k, argv[i]); return 2; }
#undef PF_KEY
    }
    pf_run(&r, out, sizeof out); printf("%s\n", out); return !strncmp(out, "error:", 6);
}
#else
static void ct_perf(const char *js, const char *end, char *out, size_t cap) { (void)js; (void)end; snprintf(out, cap, "error: Perf works only on Linux"); }
static int perf_cmd(int argc, char **argv) { (void)argc; (void)argv; printf("error: perf works only on Linux\n"); return 1; }
#endif
