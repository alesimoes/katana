/* ---------- defense/av_run.c: as operacoes, para a ferramenta (av_tool.c), a linha de comando e o teste ---------- */
typedef struct { const char *op, *path, *id, *to, *reason, *action, *root, *name, *topic; int all, seconds, hours; long max_files, max_mb; } AvArgs;
static const char AV_OPS[] =
    "scan(path): files and folders; hashes, rules, structure of programs, scripts, macros, PDF, zip/gzip/tar\nfile(path): one file in detail\nanalyze(path, all?): static analysis in depth, nothing is run: hashes, what the functions allow, addresses and names inside, techniques, draft rule\npersistence(root?, all?): what starts by itself on this machine, or on a disk mounted at root (read only)\nbehavior(seconds?, all?): what the running programs do: parent, open files, network, memory, hidden processes and modules (Linux, read only)\nchanges(path, hours?): bursts of changed files and new programs in a folder\n"
    "ransom_check(path): signs of mass encryption\nbaseline(path): records the healthy state of a folder for ransom_check\ndecoys(path, action=create|check|remove): decoy files\nwatch(path, seconds): live detector of ransomware behaviour (Linux)\n"
    "quarantine(path, reason): reversible, the user confirms\nquarantine_list\nrestore(id, to?)\nquarantine_delete(id): for good\nharden(all?): what in this machine makes an infection easier, and how to fix it (read only)\nfamily(name?): each kind of malware: how it arrives, spreads, shows, is detected, prevented and removed\ntechnique(topic?): ATT&CK techniques by number or words\nsearch(topic): words in all the texts\nguide(topic?): incident, analysis, behaviour, spread, prevention, evidence, ransomware, passwords, server, backup, windows, macos, android, rules, limits\nrules: rules in use and where to put your own\n";
static int av_op_rules(AvOut *o) {
    if (!av_rules_init()) return av_err(o, "%s", g_avr.err);
    av_p(o, "%d built-in rules, %d from the user, %d known hashes.\nYour own: %s (rules, format in docs/malware.md) and %s (one per line: sha256, sha1 or md5, then a name).\n", g_avr.nr - g_avr.nuser, g_avr.nuser, g_avhn, av_state("rules.txt"), av_state("hashes.txt"));
    if (g_avr.err[0]) av_p(o, "Error in your file: %s\n", g_avr.err);
    for (int i = 0; i < g_avr.nr; i++) av_p(o, "  %s (score %d%s%s%s)\n", g_avr.r[i].name, g_avr.r[i].pts, g_avr.r[i].family[0] ? ", " : "", g_avr.r[i].family, g_avr.r[i].known ? ", identifies" : "");
    return 0;
}
/* 0 certo, 1 erro (texto "error: ..." em out), 3 alarme do watch */
static int av_run(const AvArgs *a, char *out, size_t cap) {
    AvOut o = {.p = out, .cap = cap}; out[0] = 0; const char *op = a->op ? a->op : "";
    if (cap < 2 * AV_TAIL) return 1;
    #define AV_NEED(x, what) if (!(x) || !*(x)) return av_err(&o, "op=%s needs %s", op, what)
    g_av_max = (size_t)(a->max_mb > 0 && a->max_mb <= 1024 ? a->max_mb : 64) << 20;
    const int sec = a->seconds > 0 ? a->seconds : 90;
    if (!*op || !strcmp(op, "help")) { av_p(&o, "Operations:\n%s", AV_OPS); av_end(&o, 1); return 0; }
    char real[4200]; const char *path = a->path; struct stat lk;      /* ler por um link que o usuario citou pode; mexer (quarentena) nao */
    if (path && (!strcmp(op, "scan") || !strcmp(op, "file") || !strcmp(op, "analyze")) && lstat(path, &lk) == 0 && S_ISLNK(lk.st_mode)) { char *rp = realpath(path, NULL); if (rp) { snprintf(real, sizeof real, "%s", rp); free(rp); path = real; } }
    if (!strcmp(op, "scan")) { AV_NEED(a->path, "path"); return av_op_scan(&o, path, sec, a->max_files > 0 ? a->max_files : 200000); }
    if (!strcmp(op, "file")) { AV_NEED(a->path, "path"); return av_op_file(&o, path); }
    if (!strcmp(op, "persistence")) return av_op_persistence(&o, a->root ? a->root : a->path, a->all);
    if (!strcmp(op, "ransom_check")) { AV_NEED(a->path, "path (a folder)"); return av_op_ransom_check(&o, a->path, sec); }
    if (!strcmp(op, "baseline")) { AV_NEED(a->path, "path (a folder)"); return av_op_baseline(&o, a->path, sec); }
    if (!strcmp(op, "decoys")) { AV_NEED(a->path, "path (a folder)"); return av_op_decoys(&o, a->path, a->action && *a->action ? a->action : "check"); }
    if (!strcmp(op, "watch")) { AV_NEED(a->path, "path (a folder)"); return av_op_watch(&o, a->path, a->seconds, 100); }
    if (!strcmp(op, "quarantine")) { AV_NEED(a->path, "path (one file)"); return av_op_quarantine(&o, a->path, a->reason); }
    if (!strcmp(op, "quarantine_list")) return av_op_qlist(&o);
    if (!strcmp(op, "restore")) { AV_NEED(a->id, "id (op=quarantine_list shows them)"); return av_op_restore(&o, a->id, a->to); }
    if (!strcmp(op, "quarantine_delete")) { AV_NEED(a->id, "id (op=quarantine_list shows them)"); return av_op_qdelete(&o, a->id); }
    if (!strcmp(op, "analyze")) { AV_NEED(a->path, "path (one file)"); return av_op_analyze(&o, path, a->all); }
    if (!strcmp(op, "behavior") || !strcmp(op, "behaviour")) return av_op_behavior(&o, a->seconds, a->all);
    if (!strcmp(op, "changes")) { AV_NEED(a->path, "path (a folder)"); return av_op_changes(&o, a->path, a->hours, sec); }
    if (!strcmp(op, "harden")) return av_op_harden(&o, a->all);
    const int ref = av_ref_run(&o, op, a->topic ? a->topic : a->name); if (ref >= 0) return ref;
    if (!strcmp(op, "rules")) return av_op_rules(&o);
    av_err(&o, "unknown op %s. Operations:\n%s", AV_CLEAN(op), AV_OPS); return 1;
    #undef AV_NEED
}
/* atalho do autoteste (av_test.c); all sempre ligado na persistencia */
static int av_run_op(const char *op, const char *path, const char *id, const char *action, int sec, char *out, size_t cap) { const AvArgs a = {.op = op, .path = path, .id = id, .action = action, .seconds = sec, .all = 1, .name = path, .topic = path}; return av_run(&a, out, cap); }
/* katana malware <op> [caminho] [chave=valor ...] */
static int av_cli(int argc, char **argv) {
    AvArgs a = {0}; if (argc > 0) a.op = argv[0];
    if (a.op && !strcmp(a.op, "selftest")) return av_selftest();
    for (int i = 1; i < argc; i++) {
        char *e = strchr(argv[i], '='); const size_t k = e ? (size_t)(e - argv[i]) : 0; const char *v = e ? e + 1 : NULL;
        #define AV_K(x) (k == strlen(x) && !strncmp(argv[i], x, k))
        if (AV_K("path")) a.path = v; else if (AV_K("id")) a.id = v; else if (AV_K("to")) a.to = v; else if (AV_K("reason")) a.reason = v; else if (AV_K("action")) a.action = v; else if (AV_K("root")) a.root = v; else if (AV_K("name")) a.name = v; else if (AV_K("topic")) a.topic = v;
        else if (AV_K("all")) a.all = !strcmp(v, "true") || !strcmp(v, "1"); else if (AV_K("seconds")) a.seconds = atoi(v); else if (AV_K("hours")) a.hours = atoi(v); else if (AV_K("max_files")) a.max_files = atol(v); else if (AV_K("max_mb")) a.max_mb = atol(v);
        else if (a.op && (!strcmp(a.op, "restore") || !strcmp(a.op, "quarantine_delete"))) a.id = argv[i]; else if (a.op && !strcmp(a.op, "family")) a.name = argv[i]; else if (a.op && (!strcmp(a.op, "guide") || !strcmp(a.op, "technique") || !strcmp(a.op, "search"))) a.topic = argv[i]; else a.path = argv[i];
        #undef AV_K
    }
    const size_t cap = 1 << 20; char *out = malloc(cap); if (!out) return 1;
    const int r = av_run(&a, out, cap); fputs(out, r == 1 ? stderr : stdout); fputc('\n', r == 1 ? stderr : stdout); free(out); return r;
}
