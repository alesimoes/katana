/* ---- falhas de conversas reais -> pesos das familias ----
 * O detector do agentlog (agent/sessfail.c) aponta, nas sessoes gravadas, os padroes que ja quebraram conversas de verdade. Aqui cada
 * padrao aumenta o peso das familias que ensinam o comportamento contrario. Conta quantas SESSOES tem o padrao, nao quantos achados:
 * uma conversa presa num laco nao domina o conjunto. So os pesos mudam: nenhum texto de sessao entra no curriculo.
 *   --failures FONTE   (repetivel) auto = as pastas de sessao do proprio katana; ou uma pasta, um .ksess, ou o JSONL do agentlog --json
 *   --failures-days N  so sessoes mudadas nos ultimos N dias (padrao 30; 0 = todas; nao vale para JSONL)
 *   katana curriculum failures [FONTE...] [--days N]   mostra a conta e os pesos, sem gerar nada */
static const char *const g_cf_pat[] = {"read-repeat", "asked-known-fact", "plan-restart", "no-text-answer", "write-repeat"};
#define CF_NP CU_N(g_cf_pat)
#define CF_FULL 8          /* sessoes com o padrao que ja dao o peso maximo */
#define CF_GAIN 2.0        /* peso maximo = (1 + CF_GAIN) x o padrao */
static const struct { int pat; const char *fam; } g_cf_map[] = {
    {0, "x-replan"}, {0, "x-stuck"}, {0, "x-multi"},                    /* nunca repetir uma leitura ja feita; mudar de caminho depois da nota */
    {1, "x-replan"}, {1, "x-ctx"},                                      /* usar os fatos do primeiro pedido, e os do bloco de contexto */
    {2, "x-replan"}, {2, "x-planrun"},                                  /* manter os passos feitos */
    {3, "x-katananotes"}, {3, "x-explain"}, {3, "x-investigate"},       /* fechar com texto: nota de passos abertos, relatorio no fim */
    {4, "x-stuck"}, {4, "x-fix"}};                                      /* a edicao que nao mudou nada pede outra abordagem */
typedef struct { uint64_t *s[CF_NP]; int n[CF_NP], cap[CF_NP], files; } CuFail;
static void cf_add(CuFail *F, const char *pat, const char *sess) {
    for (int p = 0; p < CF_NP; p++) {
        if (strcmp(pat, g_cf_pat[p])) continue;
        uint64_t h = 1469598103934665603ull;
        for (const char *q = sess; *q; q++) h = (h ^ (unsigned char)*q) * 1099511628211ull;
        for (int i = 0; i < F->n[p]; i++) if (F->s[p][i] == h) return;
        if (F->n[p] == F->cap[p]) { F->cap[p] = F->cap[p] ? 2 * F->cap[p] : 32; F->s[p] = realloc(F->s[p], (size_t)F->cap[p] * 8); if (!F->s[p]) die("sem memoria"); }
        F->s[p][F->n[p]++] = h;
        return;
    }
}
/* le uma fonte; 0 = nao abriu */
static int cf_source(CuFail *F, const char *src, double days) {
    char **sp = NULL; int n = 0, cap = 0;
    struct stat st;
    const size_t l = strlen(src);
    if (!strcmp(src, "auto")) {
        char h[1024], d[1200]; agent_home(h, sizeof h);
        snprintf(d, sizeof d, "%s/.katana/desktop/sessoes", h); sf_scan(d, 0, days, &sp, &n, &cap);
        snprintf(d, sizeof d, "%s/.katana/sessions", h); sf_scan(d, 1, days, &sp, &n, &cap);
    } else if (stat(src, &st) != 0) { fprintf(stderr, "curriculum: nao abri %s\n", src); return 0; }
    else if (S_ISDIR(st.st_mode)) sf_scan(src, 1, days, &sp, &n, &cap);
    else if (l > 6 && !strcmp(src + l - 6, ".ksess")) { sp = xalloc(1, sizeof *sp); sp[n++] = strdup(src); }
    else {                                   /* JSONL do agentlog --json */
        FILE *f = fopen(src, "rb");
        if (!f) { fprintf(stderr, "curriculum: nao abri %s\n", src); return 0; }
        char *b = NULL; size_t bc = 0; int bad = 0;
        while (cu_slurp_line(f, &b, &bc)) {
            char k[64], pat[64] = "", ses[1400] = ""; const char *v, *e, *q = js_ws(b);
            if (*q != '{') { bad += *q != 0; continue; }
            for (const char *p = q + 1; (e = gs_member(p, k, sizeof k, &v)); p = e) {
                char *o = !strcmp(k, "pattern") ? pat : !strcmp(k, "session") ? ses : NULL;
                if (!o || *v != '"') continue;
                Buf s = {0}; const char *pp = v;
                if (js_string(&pp, &s) && s.p) snprintf(o, o == pat ? sizeof pat : sizeof ses, "%s", s.p);
                free(s.p);
            }
            if (pat[0]) cf_add(F, pat, ses); else bad++;
        }
        free(b); fclose(f); F->files++;
        if (bad) fprintf(stderr, "curriculum: %s: %d linhas que nao sao achados do agentlog --json\n", src, bad);
        return 1;
    }
    for (int i = 0; i < n; i++) { sf_session(sp[i], 1); free(sp[i]); }
    free(sp);
    for (int i = 0; i < g_sf_nh; i++) cf_add(F, g_sf_hit[i].pat, g_sf_hit[i].sess);
    sf_free();
    rcard_reset();                           /* a ficha do pedido da ultima sessao lida nao pode entrar nos cenarios */
    F->files += n;
    return 1;
}
/* aumenta os pesos (so de familia que ja tem peso) e imprime o que mudou */
static void cf_apply(const CuFail *F, int *w) {
    printf("curriculum: falhas em %d arquivo(s) de sessao:", F->files);
    for (int p = 0; p < CF_NP; p++) printf("%s %s %d", p ? "," : "", g_cf_pat[p], F->n[p]);
    printf(" (sessoes com o padrao)\n");
    for (int i = 0; i < CU_NFAM; i++) {
        double g = 0;
        for (int k = 0; k < CU_N(g_cf_map); k++) if (!strcmp(g_cf_map[k].fam, g_cu_fams[i].name)) {
            const double s = F->n[g_cf_map[k].pat] >= CF_FULL ? 1.0 : (double)F->n[g_cf_map[k].pat] / CF_FULL;
            if (s > g) g = s;                /* familia ligada a dois padroes: vale o mais frequente */
        }
        if (w[i] <= 0 || g <= 0) continue;
        const int nw = (int)(w[i] * (1.0 + CF_GAIN * g) + 0.5);
        if (nw != w[i]) printf("curriculum: peso %s %d -> %d\n", g_cu_fams[i].name, w[i], nw);
        w[i] = nw;
    }
}
