/* ---------- defense/av_tool.c: MalwareDefense, a defesa contra pragas de src/defense/ como ferramenta do agente (docs/malware.md) ----------
 * Uma ferramenta so, com op: o prompt leva a assinatura curta e a lista de operacoes vem numa chamada sem op. Mexer num arquivo do usuario
 * (quarentena, devolver, apagar, criar isca) pergunta SEMPRE, mesmo com o agente autonomo: sem ninguem para responder, nao faz.
 * Liga e desliga pelo registro de modulos (src/modules/malware.c). */
static const char CT_MALWARE_DESC[] =
    "Finds and handles viruses, ransomware, trojans and other malware on this machine, defensively. Call with no op to list the operations: "
    "scan and file (known hashes, pattern rules, static analysis of programs, scripts, macros, PDF and archives; nothing is run), persistence (what starts by itself: services, cron, login, "
    "accounts, extensions; read only), analyze (static analysis of one file in depth), behavior (what the running programs do), changes (bursts of changed files), harden (prevention report), ransom_check, baseline, decoys and watch (ransomware behaviour in a folder), quarantine, quarantine_list, restore and quarantine_delete (the user confirms each), "
    "family, technique, search and guide (offline knowledge: how each kind of malware arrives, spreads, is detected, prevented, removed; ATT&CK techniques; incident, analysis, evidence). "
    "It does not replace an antivirus with an updated database, and no alert does not prove a machine is clean: say so to the user.";
static const char CT_MALWARE_PROPS[] =
    "\"op\": {\"type\": \"string\", \"description\": \"scan, file, analyze, persistence, behavior, changes, harden, ransom_check, baseline, decoys, watch, quarantine, quarantine_list, restore, quarantine_delete, family, technique, search, guide or rules; empty lists them\"}, "
    "\"path\": {\"type\": \"string\", \"description\": \"File or folder\"}, "
    "\"seconds\": {\"type\": \"integer\", \"description\": \"Time limit of a scan (default 90), or how long watch looks (default 60, max 540), or how long behavior measures (default 3)\"}, "
    "\"hours\": {\"type\": \"integer\", \"description\": \"changes: how far back to look (default 24)\"}, "
    "\"id\": {\"type\": \"string\", \"description\": \"restore, quarantine_delete: the id shown by quarantine_list\"}, "
    "\"to\": {\"type\": \"string\", \"description\": \"restore: another place for the file\"}, "
    "\"reason\": {\"type\": \"string\", \"description\": \"quarantine: why\"}, "
    "\"action\": {\"type\": \"string\", \"description\": \"decoys: create, check or remove\"}, "
    "\"root\": {\"type\": \"string\", \"description\": \"persistence: folder where another disk is mounted, to examine it from here\"}, "
    "\"all\": {\"type\": \"boolean\", \"description\": \"persistence, behavior, analyze, harden: list every item, not only the main ones\"}, "
    "\"topic\": {\"type\": \"string\", \"description\": \"guide: the topic; family: the name; technique: number or words; search: words\"}, "
    "\"max_mb\": {\"type\": \"integer\", \"description\": \"scan: how much of each file to read (default 64)\"}, "
    "\"max_files\": {\"type\": \"integer\", \"description\": \"scan: stop after this many files (default 200000)\"}";
static const char CT_MALWARE_REQ[] = "";

static int g_md_cli;      /* linha de comando: so vale resposta digitada num terminal, nunca a do marcador da interface */
static void av_home(char *out, size_t cap) { agent_home(out, cap); }
static int av_ask(const char *question, char *why, size_t cap) {
    if (g_plan_mode) { snprintf(why, cap, "plan mode only reads; ask for this after the plan is approved"); return 0; }
#ifndef _WIN32
    if (g_md_cli && (getenv("KATANA_UI") || !isatty(0))) { snprintf(why, cap, "this needs the user's answer in a terminal"); return 0; }
#endif
    char lab[2][80] = {"Yes", "No"}, ans[600];
    if (!ct_ask(question, lab, 2, ans, sizeof ans)) { snprintf(why, cap, "the user must confirm and nobody answered. Tell the user what you found and let them decide; do not move or erase the file another way"); return 0; }
    ct_trim(ans);
    if (ct_ieq(ans, "yes") || ct_ieq(ans, "y") || ct_ieq(ans, "sim") || ct_ieq(ans, "s")) return 1;
    snprintf(why, cap, "the user did not agree (answer: %.200s). Do not do it another way", ans); return 0;
}
static void ct_malware(const char *js, const char *end, char *out, size_t cap) {
#ifdef _WIN32
    char *op = ct_str(js, end, "op"), *t = ct_str(js, end, "topic"), *n = ct_str(js, end, "name"); AvOut o = {.p = out, .cap = cap}; out[0] = 0;
    const int r = av_ref_run(&o, op ? op : "", t ? t : n); free(op); free(t); free(n);
    if (r < 0) snprintf(out, cap, "error: on Windows only family, technique, search and guide work for now; use the protection of the system (op=guide topic=windows)");
#else
    AvArgs a = {0}; char p[3][4300], err[1400]; char *v[10]; static const char *const K[10] = {"op", "path", "to", "root", "id", "reason", "action", "topic", "name", NULL};
    for (int i = 0; K[i]; i++) v[i] = ct_str(js, end, K[i]);
    const char *op = v[0] ? v[0] : ""; const int needs = strcmp(op, "family") && strcmp(op, "guide") && strcmp(op, "technique") && strcmp(op, "search"); int ok = 1;
    for (int i = 0; ok && needs && i < 3; i++) if (v[1 + i] && *v[1 + i]) ok = ct_f_abs(v[1 + i], p[i], sizeof p[i], err, sizeof err);
    if (!ok) snprintf(out, cap, "%s", err);
    else {
        #define MD_P(i) (needs && v[1 + (i)] && *v[1 + (i)] ? p[i] : NULL)
        a.op = v[0]; a.path = MD_P(0); a.to = MD_P(1); a.root = MD_P(2); a.id = v[4]; a.reason = v[5]; a.action = v[6]; a.topic = v[7]; a.name = v[8] ? v[8] : v[7];
        #undef MD_P
        a.all = ct_bool(js, end, "all"); a.max_mb = (long)ct_int(js, end, "max_mb", 0); a.max_files = (long)ct_int(js, end, "max_files", 0);
        long long s = ct_int(js, end, "seconds", !strcmp(op, "watch") ? 60 : !strncmp(op, "behavio", 7) ? 3 : 90); if (s < 1) s = 1; if (s > 540) s = 540; a.seconds = (int)s;
        a.hours = (int)ct_int(js, end, "hours", 0);
        if (av_run(&a, out, cap) == 0 && !strcmp(op, "analyze")) g_mod_foreign = 1;      /* traz textos escritos por quem fez o arquivo (docs/security.md) */
    }
    for (int i = 0; K[i]; i++) free(v[i]);
#endif
}
#ifndef _WIN32
static int malware_main(int argc, char **argv) { g_md_cli = 1; return av_cli(argc, argv); }
#else
static int malware_main(int argc, char **argv) {
    static char out[65536]; AvOut o = {.p = out, .cap = sizeof out}; const int r = av_ref_run(&o, argc > 0 ? argv[0] : "", argc > 1 ? strncmp(argv[1], "topic=", 6) && strncmp(argv[1], "name=", 5) ? argv[1] : strchr(argv[1], '=') + 1 : NULL);
    if (r < 0) { fprintf(stderr, "katana malware: on Windows only family, technique, search and guide work for now\n"); return 1; }
    puts(out); return r;
}
#endif
