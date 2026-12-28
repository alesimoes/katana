/* ---------- katana import: o comando, em cima do leitor de conversas de importer.c (docs/specialization.md) ---------- */
static int ksx_messages(const char *path, TrOpt *o, int only_teacher, Buf *l, const char **why);    /* learn.c */

/* tabela do que ficou e do que saiu; a ultima linha (import_stats) e para o katana specialize */
static void im_sel_table(void) {
    long dropped = 0; for (int i = 0; i < g_nimw; i++) dropped += g_imw[i].n;
    printf("selecao: %ld conversas gravadas, %ld descartadas\n", g_ims_kept, dropped);
    for (int i = 0; i < g_nimw; i++) printf("  descartadas: %6ld  %s\n", g_imw[i].n, g_imw[i].why);
    printf("  falas do modelo que contam: %ld\n", g_ims_turns);
    if (g_ims.plan_first) printf("  conversas com plano inserido (--plan-first, derivado das chamadas): %ld\n", g_im_planned);
    printf("  caracteres a aprender: %ld (estimativa: cerca de %.0f janelas de 512 tokens, contando 3,3 caracteres por token)\n",
           g_ims_chars, g_ims_chars / 3.3 / 512.0);
    if (g_nimt) printf("  por ferramenta (chamadas nas falas que contam):\n");
    for (int i = 0; i < g_nimt; i++) printf("    %-20s %6ld chamadas %9ld caracteres\n", g_imt[i].name, g_imt[i].calls, g_imt[i].chars);
    printf("import_stats: kept=%ld dropped=%ld turns=%ld chars=%ld\n", g_ims_kept, dropped, g_ims_turns, g_ims_chars);
}

/* uma conversa vinda de uma transcricao (src/app/transcript.c) passa pelo mesmo im_line das outras entradas */
typedef struct { const Config *c; const char *sys_fixed; int keep, only_known; FILE *fo; long nin, nout, ncalls, nunk; } ImTr;
static void im_tr_emit(void *ud, const char *line) {
    ImTr *t = ud;
    const char *why = NULL;
    t->nin++;
    if (im_line(t->c, line, t->sys_fixed, t->keep, t->fo, &why, &t->ncalls, &t->nunk, t->only_known)) t->nout++;
    else fprintf(stderr, "episodio %ld ignorado: %s\n", t->nin, why ? why : "?");
}

/* prompt de sistema gravado numa sessao do agente (bloco KSX1); NULL se a sessao nao tem o bloco */
static char *im_ksess_sys(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "import: nao abriu %s\n", path); return NULL; }
    char *sys = NULL;
    uint64_t mg = 0, fp = 0; int64_t t = 0; int32_t NL = 0, E = 0, nid = 0;
    AHist a = {0}, b = {0};
    int ok = fread(&mg, 8, 1, f) == 1 && mg == SESS_MAGIC && fread(&fp, 8, 1, f) == 1 && fread(&t, 8, 1, f) == 1 && fread(&NL, 4, 1, f) == 1 && fread(&E, 4, 1, f) == 1;
    if (ok && NL > 0) ok = fseek(f, (long)NL * E * 4, SEEK_CUR) == 0;
    ok = ok && sess_rmsgs(f, &a) && fread(&nid, 4, 1, f) == 1 && fseek(f, (long)nid * 4, SEEK_CUR) == 0 && sess_rmsgs(f, &b);
    uint32_t xm = 0;
    if (ok && fread(&xm, 4, 1, f) == 1 && xm == SESS_EXT_MAGIC) {
        char *arch = sess_rstr(f); int32_t fmt, th, ex; ok = arch && fread(&fmt, 4, 1, f) == 1 && fread(&th, 4, 1, f) == 1 && fread(&ex, 4, 1, f) == 1;
        if (ok) sys = sess_rstr(f);
        free(arch);
    }
    fclose(f); ah_clear(&a); free(a.v); ah_clear(&b); free(b.v);
    if (!sys) fprintf(stderr, "import: %s nao tem o bloco KSX1 (sessao gravada antes de 2026-11-20?)\n", path);
    return sys;
}
/* katana import <modelo.gguf> <entrada> <saida.jsonl> [--system keep|session|ksess:ARQ|file:ARQ|none] [--only-known-tools]
   --system session: a entrada e uma sessao do agente e o prompt e o dela mesma, sem a secao de declaracoes de ferramentas
   (o prompt de producao de uma especializacao: mesmo ambiente e mesma pasta em que a sessao trabalhou)
   entrada: .jsonl de conversas (mensagens ou ShareGPT), sessao do agente (.ksess; --teacher: so as falas do professor
   contam; aceita --replace), ou transcricao de um agente de programacao (arquivo ou pasta), que
   aceita tambem [--replace REGEX=TEXTO]... [--cut-matching REGEX] [--max-result N] [--whole] */
static int import_main(const char *model_path, int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "uso: katana import <modelo.gguf> <entrada.jsonl|sessao.ksess|transcricao|pasta> <saida.jsonl> [--system keep|session|ksess:ARQ|file:ARQ|none] [--only-known-tools] [--teacher] [--mask-prefill]\n"
                                    "     transcricao: [--replace REGEX=TEXTO]... [--cut-matching REGEX] [--max-result N] [--whole]\n"
                                    "     selecao: [--train-tools A,B] [--train-final] [--require-tools A,B] [--min-calls N] [--drop-failed-streak N] [--verified]\n"
                                    "              [--train-first N] [--plan-first] [--plan-updates]\n"); return 1; }
    const char *in = argv[0], *outp = argv[1], *sysopt = "keep";
    int only_known = 0, only_teacher = 0;
    TrOpt tro; memset(&tro, 0, sizeof tro);
    tro.max_result = 6000;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--system") && i + 1 < argc) sysopt = argv[++i];
        else if (!strcmp(argv[i], "--only-known-tools")) only_known = 1;
        else if (!strcmp(argv[i], "--mask-prefill")) g_im_mask_prefill = 1;
        else if (!strcmp(argv[i], "--teacher")) only_teacher = 1;
        else if (!strcmp(argv[i], "--whole")) tro.whole = 1;
        else if (!strcmp(argv[i], "--train-tools") && i + 1 < argc) g_ims.train_tools = argv[++i];
        else if (!strcmp(argv[i], "--train-final")) g_ims.train_final = 1;
        else if (!strcmp(argv[i], "--require-tools") && i + 1 < argc) g_ims.require_tools = argv[++i];
        else if (!strcmp(argv[i], "--min-calls") && i + 1 < argc) g_ims.min_calls = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--drop-failed-streak") && i + 1 < argc) g_ims.fail_streak = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--verified")) g_ims.verified = 1;
        else if (!strcmp(argv[i], "--train-first") && i + 1 < argc) g_ims.train_first = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--plan-first")) g_ims.plan_first = 1;
        else if (!strcmp(argv[i], "--plan-updates")) g_ims.plan_first = g_ims.plan_updates = 1;
        else if (!strcmp(argv[i], "--max-result") && i + 1 < argc) tro.max_result = atol(argv[++i]);
        else if (!strcmp(argv[i], "--replace") && i + 1 < argc) { if (!tr_add_rep(&tro, argv[++i])) return 1; }
        else if (!strcmp(argv[i], "--cut-matching") && i + 1 < argc) {
            char err[400]; const char *pat = argv[++i];
            tro.cut = rx_compile(pat, strlen(pat), RX_I, err, sizeof err);
            if (!tro.cut) { fprintf(stderr, "import: --cut-matching %s: %s\n", pat, err); return 1; }
        }
        else { fprintf(stderr, "opcao desconhecida: %s\n", argv[i]); return 1; }
    }
    Model m; memset(&m, 0, sizeof m);
    g_vocab_only = 1;
    load_model(&m, model_path);
    const Config *c = &m.cfg;
    const int g4 = c->chat_fmt == 8, glm = c->chat_fmt == 10 && c->glm_args;
    if (c->chat_fmt != 0 && !g4 && !glm) { fprintf(stderr, "import: formato de conversa do modelo nao suportado (ChatML, Gemma 4 ou GLM 4.5+)\n"); return 1; }
    g_ah_g4 = g4; g_glm = glm; g_tool_glm = glm; g_tool_xml = c->tool_xml;
    char *sys_fixed = NULL; int keep = 0;
    if (!strcmp(sysopt, "keep")) keep = 1;
    else if (!strcmp(sysopt, "none")) ;
    else if (!strncmp(sysopt, "file:", 5)) {
        FILE *f = fopen(sysopt + 5, "rb");
        if (!f) { fprintf(stderr, "import: nao abriu %s\n", sysopt + 5); return 1; }
        Buf b = {0}; char tmp[4096]; size_t n;
        while ((n = fread(tmp, 1, sizeof tmp, f)) > 0) buf_add(&b, tmp, n);
        fclose(f); sys_fixed = b.p ? b.p : strdup("");
    } else if (!strncmp(sysopt, "ksess:", 6)) {     /* prompt de sistema exato de uma sessao do agente (bloco KSX1) */
        sys_fixed = im_ksess_sys(sysopt + 6);
        if (!sys_fixed) return 1;
    } else if (!strcmp(sysopt, "session")) {        /* o prompt da propria sessao de entrada, como foi gravado (o de producao) */
        sys_fixed = im_ksess_sys(in);
        if (!sys_fixed) return 1;
    } else { fprintf(stderr, "import: --system keep, session, none, file:ARQ ou ksess:ARQ\n"); return 1; }
    int is_ks = 0;                                 /* sessao do agente (.ksess) */
    {   FILE *fk = fopen(in, "rb"); uint64_t mg = 0;
        if (fk) { is_ks = fread(&mg, 8, 1, fk) == 1 && mg == SESS_MAGIC; fclose(fk); } }
    const int is_tr = !is_ks && tr_is(in);
    FILE *fi = is_tr || is_ks ? NULL : fopen(in, "rb");
    if (!is_tr && !is_ks && !fi) { fprintf(stderr, "import: nao abriu %s\n", in); return 1; }
    FILE *fo = fopen(outp, "wb");
    if (!fo) { fprintf(stderr, "import: nao consegui gravar %s: %s\n", outp, strerror(errno)); if (fi) fclose(fi); return 1; }
    g_im_outpath = outp; g_io_msgs = 0;
    size_t lc = 1 << 20; char *line = xalloc(lc, 1);
    long nin = 0, nout = 0, ncalls = 0, nunk = 0;
    if (is_ks) {
        Buf l = {0}; const char *why = NULL;
        if (keep) fprintf(stderr, "import: a sessao foi gravada com o prompt de sistema da epoca; use --system file:ARQ com o prompt atual (katana agentsys)\n");
        nin = 1;
        if (ksx_messages(in, &tro, only_teacher, &l, &why) && im_line(c, l.p, sys_fixed, 0, fo, &why, &ncalls, &nunk, only_known)) nout = 1;
        else fprintf(stderr, "sessao ignorada: %s\n", why ? why : "?");
        free(l.p);
    } else if (is_tr) {
        ImTr t = { c, sys_fixed, keep, only_known, fo, 0, 0, 0, 0 };
        tro.emit = im_tr_emit; tro.ud = &t;
#ifndef _WIN32
        struct stat sti; DIR *dd = NULL;
        if (stat(in, &sti) == 0 && S_ISDIR(sti.st_mode)) dd = opendir(in);
        if (dd) {                                  /* uma pasta por projeto: conta o que ficou de cada uma */
            char **sub = NULL; int ns = 0; struct dirent *de;
            while ((de = readdir(dd))) if (strcmp(de->d_name, ".") && strcmp(de->d_name, "..")) { sub = realloc(sub, sizeof(char *) * (size_t)(ns + 1)); sub[ns++] = strdup(de->d_name); }
            closedir(dd);
            for (int i = 1; i < ns; i++) for (int j = i; j > 0 && strcmp(sub[j - 1], sub[j]) > 0; j--) { char *x = sub[j]; sub[j] = sub[j - 1]; sub[j - 1] = x; }
            for (int i = 0; i < ns; i++) {
                char pth[4096]; snprintf(pth, sizeof pth, "%s/%s", in, sub[i]);
                struct stat s2; const int isdir = stat(pth, &s2) == 0 && S_ISDIR(s2.st_mode);
                if (!isdir && (strlen(sub[i]) < 7 || strcmp(sub[i] + strlen(sub[i]) - 6, ".jsonl"))) { free(sub[i]); continue; }
                const long a0 = t.nin, k0 = t.nout;
                tr_run(&tro, pth);
                if (isdir) printf("pasta %s: %ld episodios, %ld gravados\n", sub[i], t.nin - a0, t.nout - k0);
                free(sub[i]);
            }
            free(sub);
        } else
#endif
        tr_run(&tro, in);
        nin = t.nin; nout = t.nout; ncalls = t.ncalls; nunk = t.nunk;
        printf("transcricoes: %ld arquivos, %ld episodios, %ld gravados (%ld falas do modelo, %ld chamadas de ferramenta)", tro.nfiles, tro.nep, tro.nout, tro.nturn, tro.ncall);
        if (tro.cut) printf(", %ld encurtados por --cut-matching (%ld inteiros)", tro.ncut, tro.ndrop);
        printf("\n");
    } else for (;;) {
        size_t n = 0; int ch;
        while ((ch = fgetc(fi)) != EOF && ch != '\n') { if (n + 2 >= lc) { lc *= 2; line = realloc(line, lc); } line[n++] = (char)ch; }
        line[n] = 0;
        if (n) {
            nin++;
            const char *why = NULL;
            if (im_line(c, line, sys_fixed, keep, fo, &why, &ncalls, &nunk, only_known)) nout++;
            else fprintf(stderr, "linha %ld ignorada: %s\n", nin, why ? why : "?");
        }
        if (ch == EOF) break;
    }
    if (fi) fclose(fi);
    free(line); free(sys_fixed);
    if (!io_close(fo, outp) || g_io_msgs) { fprintf(stderr, "import: a gravacao de %s falhou; o arquivo esta incompleto e NAO deve ser usado\n", outp); return 4; }
    printf("import: %ld de %ld conversas gravadas em %s (formato %s%s), %ld chamadas de ferramenta%s\n", nout, nin, outp,
           g4 ? "Gemma 4" : glm ? "GLM" : "ChatML", !g4 && !glm ? (c->tool_xml ? ", chamadas em XML" : ", chamadas em JSON") : "", ncalls,
           nunk ? " (algumas com ferramentas que o prompt de sistema nao declara: o modelo vai aprender nomes que o agente nao tem)" : "");
    if (nunk) printf("import: %ld chamadas usam ferramentas fora do prompt de sistema; --only-known-tools descarta essas conversas\n", nunk);
    im_sel_table();
    return nout ? 0 : 1;
}
