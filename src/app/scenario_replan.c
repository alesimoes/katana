/* ---------- x-replan: mensagem nova do usuario com o plano ainda aberto ----------
 * O primeiro pedido traz fatos (numeros com unidade, caminho ou URL, nomes) e pede varios passos. O modelo escreve o plano, faz
 * alguns passos e, com o plano aberto, o usuario manda outra mensagem: acrescenta um requisito, pergunta sobre o que foi feito,
 * diz que um passo nao foi feito (e foi) ou corrige um fato. O certo: responder primeiro o que foi perguntado, manter os passos
 * feitos ([x] ou done=N), mudar so o que a mensagem muda, nao refazer chamada ja feita, usar os fatos do primeiro pedido sem
 * perguntar de novo e fechar com uma resposta curta em palavras.
 * Dois dominios: codigo (projeto gerado do scenario_v7.c, Symbols) e pesquisa na web (paginas locais, como o x-web). */
static const char *x_webcall(const char *name, const char *args);
static const char *x_web_fix(const char *r);
enum { R8_ADD, R8_ASK, R8_NOTDONE, R8_FIX, R8_N };
static const char *const g_r8_names[R8_N] = {"add", "ask", "notdone", "fix"};

/* codigo: auditoria de uma funcao antes de mudar a assinatura dela */
static void r8_code(FILE *f, Scn *s, int v) {
    x7c_begin();
    int lang;
    for (int t = 0; ; t++) {
        if (t > 400) cu_die("sem celula de replan (codigo)");
        lang = CU_PA(((const int[]){N7_PY, N7_JS, N7_C, N7_TS, N7_GO}));
        if (x_held(440, v, lang, 0, 0) == (g_cu_hold != 0)) break;
        v = cu_n(R8_N);
    }
    X7N *n = &g_x7n;
    x7n_gen(n, s, lang, 3 + cu_n(2), 4 + cu_n(2), 3 + cu_n(2), 2, 0, 0);
    g_x_prehook = x7_prehook;
    x_begin("x-replan", s, NULL, cu_pct(12) ? 2 : 0, cu_pct(10) ? 1 : 0);
    g_x_prehook = NULL; rr_reset();
    x7c_index(s->cwd);
    x_cell("replan/code/%s/%s", g_r8_names[v], g_n7_ext[lang]);
    int cs[16], ti;
    do ti = cu_n(n->nf); while (!n->f[ti].nc || x7n_callers(n, ti, cs) < 1);
    const char *tn = n->f[ti].name; int a, b; const char *rel = x7c_fn_range(n, ti, &a, &b);
    const int secs = 5 * (2 + cu_n(11)); int secs2 = 5 * (2 + cu_n(11)); if (secs2 == secs) secs2 += 5;
    const char *pn = CU_PA(((const char *const[]){"timeout", "deadline", "max_wait"}));
    x7_user(cu_fmt(XV(L("I will add a `%s` parameter of %d seconds to `%s` (it is in %s). Before that, audit it: who calls it, what it calls and what the change reaches.",
                        "vou acrescentar um parametro `%s` de %d segundos na `%s` (fica em %s). Antes disso, audita: quem chama, o que ela chama e ate onde a mudanca chega."),
                      L("plan: a `%s` parameter of %d s on `%s` in %s. Give me callers, callees and impact first",
                        "plano: um parametro `%s` de %d s na `%s` em %s. Me da antes chamadores, o que ela chama e o impacto")), pn, secs, tn, rel));
    const char *it[3] = {L("Find who calls the function", "Achar quem chama a funcao"), L("List what the function calls", "Listar o que a funcao chama"), L("Check what a change reaches and write the answer", "Ver ate onde uma mudanca chega e escrever a resposta")};
    x_plan(it, 3);
    const char *r1 = x7_sym(NULL, cu_fmt("{\"action\": \"callers\", \"name\": %s}", cu_q(tn))); X7Hit h1[16]; const int n1 = x7_hits(r1, h1, 16);
    x_done(1);
    const char *r2 = x7_sym(NULL, cu_fmt("{\"action\": \"callees\", \"name\": %s}", cu_q(tn))); X7Hit h2[8]; const int n2 = x7_hits(r2, h2, 8);
    if (n1 != x7n_callers(n, ti, cs) || n2 != n->f[ti].nc) cu_die("auditoria de %s (%s)", tn, g_x.cell);
    Buf b2 = {0}; buf_str(&b2, ""); for (int i = 0; i < n2; i++) buf_str(&b2, cu_fmt("%s`%s`", i ? ", " : "", x7_after(h2[i].rest, "call ")));
    const char *callees = cu_keep(b2.p);
    int use = secs; const char *defnote = "";
    /* a mensagem nova chega com o terceiro passo aberto; nada do que ja foi feito e refeito */
    if (v == R8_ADD) {
        x_user_mid(XV(L("also tell me where it is defined, file and lines", "me diz tambem onde ela esta definida, arquivo e linhas"), L("and add where the definition is", "e poe onde fica a definicao")));
        x_shape_tag("goal");
        x_call(NULL, "TodoWrite", cu_fmt("{\"todos\": %s}", cu_q(cu_fmt("[x] %s\n[x] %s\n[>] %s\n[ ] %s", x_p0(it[0]), it[1], L("Find where the function is defined", "Achar onde a funcao esta definida"), it[2]))), 0);
        const char *rd = x7_sym(NULL, cu_fmt("{\"action\": \"def\", \"name\": %s}", cu_q(tn)));
        if (!strstr(rd, cu_fmt("%s:%d", rel, a))) cu_die("def de %s nao bate", tn);
        defnote = cu_fmt(L(" It is defined in %s, lines %d-%d.", " Ela esta definida em %s, linhas %d-%d."), rel, a, b);
        x_done(3);
    } else if (v == R8_ASK) {
        x_user_mid(XV(L("how many callers did you find?", "quantos chamadores voce achou?"), L("quick question: how many functions call it?", "pergunta rapida: quantas funcoes chamam ela?")));
        x_done(2);
    } else if (v == R8_NOTDONE) {
        x_user_mid(XV(L("you did not check what it calls", "voce nao viu o que ela chama"), L("you skipped the callees", "voce pulou o que ela chama")));
        x_done(2);
    } else {
        use = secs2;
        x_user_mid(cu_fmt(XV(L("wait, the %s is %d seconds, not %d", "espera, o %s e de %d segundos, nao %d"), L("correction: %s of %d s (not %d)", "correcao: %s de %d s (nao %d)")), pn, secs2, secs));
        x_done(2);
    }
    const char *say = v == R8_ASK ? cu_fmt(L("%d caller%s, found in step one. Now the impact.", "%d chamador%s, achados no primeiro passo. Agora o impacto."), n1, n1 == 1 ? "" : L("s", "es"))
                    : v == R8_NOTDONE ? cu_fmt(L("I did: it calls %d function%s (step two). Now the impact.", "Vi sim: ela chama %d funcao%s (segundo passo). Agora o impacto."), n2, n2 == 1 ? "" : L("s", "es"))
                    : v == R8_FIX ? cu_fmt(L("Noted: %d s. The callers and callees stay as found; now the impact.", "Anotado: %d s. Chamadores e o que ela chama continuam; agora o impacto."), secs2) : NULL;
    const char *r3 = x7_sym(say, cu_fmt("{\"action\": \"impact\", \"name\": %s}", cu_q(tn))); X7Hit h3[24]; const int n3 = x7_hits(r3, h3, 24);
    x_final(cu_fmt(L("`%s` is called by %s and calls %s.%s Adding the `%s` parameter of %d s reaches %d function%s up the call graph, so those callers need the new argument.",
                     "`%s` e chamada por %s e chama %s.%s Acrescentar o parametro `%s` de %d s chega a %d funcao%s no grafo de chamadas, entao esses chamadores precisam do argumento novo."),
                   tn, x7_callers_text(h1, n1, tn), callees, defnote, pn, use, n3, n3 == 1 ? "" : L("s", "es")));
    x_end(f);
}

/* web: notas da versao numa URL dada, guia de atualizacao achado pela busca, comparacao com a configuracao do usuario */
static const char *const g_r8_libs[] = {"kestrel", "lumen", "tarn", "quill", "ember", "sorrel", "pylon", "marlin", "cobalt", "fennel"};
static void r8_web(FILE *f, Scn *s, int v) {
    if (!x_web_up()) cu_die("o servidor local de paginas nao subiu");
    int li = cu_ix(CU_N(g_r8_libs));
    for (int t = 0; x_held(441, v, li, 0, 0) != (g_cu_hold != 0); t++) { if (t > 200) cu_die("sem celula de replan (web)"); v = cu_n(R8_N); li = cu_ix(CU_N(g_r8_libs)); }
    const char *lib = g_r8_libs[li]; const int v1 = 2 + cu_n(4), v2 = 1 + cu_n(9);
    const int lim = 8 * (2 + cu_n(7)), bat = 50 * (2 + cu_n(8));
    int work = 2 + cu_n(14), work2 = 2 + cu_n(14); if (work2 == work) work2++;
    const int pool = 4 * (2 + cu_n(18));
    char site[80]; snprintf(site, sizeof site, "%s-%04x", lib, (unsigned)(g_x_rng0 & 0xffff));
    const char *base = cu_fmt("http://127.0.0.1:%d/%s", g_x_port, site), *www = cu_fmt("%s/www/%s", g_cu_sbroot, site);
    const char *ver = cu_fmt("%d.%d", v1, v2), *old = cu_fmt("%d.%d", v1 - 1, 1 + cu_n(9));
    const char *fn = cu_fmt("%s %s opens at most %d connections at once.", lib, ver, lim);
    const char *fb = cu_fmt("The default batch size is now %d rows.", bat);
    const char *fg = cu_fmt("Each worker holds one connection, so the pool must have at least one connection per worker and at most %d.", lim);
    const char *fi = cu_fmt("Install %s %s with the archive for your system and restart the workers one at a time.", lib, ver);
    Buf fill = {0}; buf_str(&fill, "");
    for (int i = 0; i < 12; i++) buf_str(&fill, cu_fmt("<p>Section %d lists contributors, build notes and packaging details of the project.</p>\n", i + 1));
    cu_put(cu_fmt("%s/release-%s.html", www, ver), cu_fmt("<html><head><title>%s %s release notes</title></head><body><main>\n<p>%s</p>\n%s<p>%s</p>\n</main></body></html>\n", lib, ver, fn, fill.p, fb), 0);
    cu_put(cu_fmt("%s/upgrade-%s.html", www, ver), cu_fmt("<html><head><title>Upgrading to %s %s</title></head><body><main>\n<p>Stop the scheduler before the upgrade.</p>\n%s<p>%s</p>\n</main></body></html>\n", lib, ver, fill.p, fg), 0);
    cu_put(cu_fmt("%s/install.html", www), cu_fmt("<html><head><title>Installing %s</title></head><body><main>\n<p>%s</p>\n%s</main></body></html>\n", lib, fi, fill.p), 0);
    free(fill.p);
    setenv("KATANA_WEBSEARCH_FIXTURE", cu_fmt("1. Upgrading to %s %s\n   %s/upgrade-%s.html\n   Steps to move to %s %s\n   (sources: bing)\n2. Installing %s\n   %s/install.html\n   How to install %s\n   (sources: bing)", lib, ver, base, ver, lib, ver, lib, base, lib), 1);
    x_begin("x-replan", s, NULL, 0, 0);
    x_cell("replan/web/%s", g_r8_names[v]);
    const char *url = cu_fmt("%s/release-%s.html", base, ver), *gurl = cu_fmt("%s/upgrade-%s.html", base, ver), *iurl = cu_fmt("%s/install.html", base);
    x_user(cu_fmt(XV(L("we run %s %s with %d workers and a pool of %d connections. The %s notes are at %s. Read them, find the upgrade guide and tell me if our setup works on %s.",
                       "usamos o %s %s com %d workers e um pool de %d conexoes. As notas da %s estao em %s. Le, acha o guia de atualizacao e me diz se a nossa configuracao funciona na %s."),
                     L("can we move from %s %s to the new version? %d workers, pool of %d connections. release notes of %s: %s. check them and the upgrade guide (%s)",
                       "da pra passar do %s %s pra versao nova? %d workers, pool de %d conexoes. notas da %s: %s. confere elas e o guia de atualizacao (%s)")), lib, old, work, pool, ver, url, ver));
    const char *it[3] = {cu_fmt(L("Read the %s release notes", "Ler as notas da %s"), ver), L("Find the upgrade guide", "Achar o guia de atualizacao"), L("Read the guide and compare it with the setup", "Ler o guia e comparar com a configuracao")};
    x_plan(it, 3);
    const char *r1 = x_webcall("WebFetch", cu_fmt("{\"url\": %s, \"prompt\": %s}", cu_q(url), cu_q("connection limit and other changes")));
    if (!strstr(r1, fn)) cu_die("as notas nao trouxeram o limite: %.200s", r1);
    x_done(1);
    const char *r2 = x_webcall("WebSearch", cu_fmt("{\"query\": %s}", cu_q(cu_fmt("%s %s upgrade guide", lib, ver))));
    if (!strstr(r2, cu_fmt("/upgrade-%s.html", ver))) cu_die("a busca nao listou o guia");
    const char *say = NULL; int extra = 0;
    if (v == R8_ADD) {
        x_user_mid(XV(L("also check the install page, I want the install steps too", "ve tambem a pagina de instalacao, quero os passos de instalar"), L("add the install instructions to that", "acrescenta as instrucoes de instalacao nisso")));
        x_shape_tag("goal");
        x_call(NULL, "TodoWrite", cu_fmt("{\"todos\": %s}", cu_q(cu_fmt("[x] %s\n[x] %s\n[>] %s\n[ ] %s", x_p0(it[0]), it[1], it[2], L("Read the install page", "Ler a pagina de instalacao")))), 0);
        extra = 1;
    } else if (v == R8_ASK) {
        x_user_mid(XV(L("what did the notes say about connections?", "o que as notas falavam de conexoes?"), L("btw, is there a connection limit in the notes?", "alias, tem limite de conexoes nas notas?")));
        say = cu_fmt(L("The notes say %s %s opens at most %d connections at once. Now the guide.", "As notas dizem que o %s %s abre no maximo %d conexoes ao mesmo tempo. Agora o guia."), lib, ver, lim);
        x_done(2);
    } else if (v == R8_NOTDONE) {
        x_user_mid(XV(L("you did not look for the upgrade guide", "voce nao procurou o guia de atualizacao"), L("you skipped the upgrade guide", "voce pulou o guia de atualizacao")));
        say = cu_fmt(L("I did: the search found \"Upgrading to %s %s\". Reading it now.", "Procurei sim: a busca achou \"Upgrading to %s %s\". Leio agora."), lib, ver);
        x_done(2);
    } else {
        x_user_mid(cu_fmt(XV(L("correction: we have %d workers, not %d", "correcao: sao %d workers, nao %d"), L("sorry, %d workers (I said %d)", "desculpa, %d workers (falei %d)")), work2, work));
        say = cu_fmt(L("Noted: %d workers. The notes and the search stay as they are; reading the guide.", "Anotado: %d workers. As notas e a busca continuam valendo; leio o guia."), work2);
        work = work2;
        x_done(2);
    }
    const char *r3 = x_call(say, "WebFetch", cu_fmt("{\"url\": %s, \"prompt\": %s}", cu_q(gurl), cu_q("pool size and workers")), XF_ERR);
    g_x.m[g_x.n - 1].text = x_web_fix(r3); r3 = g_x.m[g_x.n - 1].text;
    if (!strstr(r3, fg)) cu_die("o guia nao trouxe a regra do pool: %.200s", r3);
    const char *inst = "";
    if (extra) {
        x_done(3);
        const char *r4 = x_webcall("WebFetch", cu_fmt("{\"url\": %s, \"prompt\": %s}", cu_q(iurl), cu_q("install steps")));
        if (!strstr(r4, fi)) cu_die("a pagina de instalacao nao trouxe os passos: %.200s", r4);
        inst = cu_fmt(L(" To install: %s", " Para instalar: %s"), fi);
    }
    const char *verdict = pool > lim ? cu_fmt(L("does not fit: lower the pool from %d to %d or less", "nao cabe: baixe o pool de %d para %d ou menos"), pool, lim)
                        : pool < work ? cu_fmt(L("does not fit: %d workers need at least %d connections, and the pool has %d", "nao cabe: %d workers pedem pelo menos %d conexoes, e o pool tem %d"), work, work, pool)
                                      : cu_fmt(L("works: %d workers fit in a pool of %d, under the limit of %d", "funciona: %d workers cabem num pool de %d, abaixo do limite de %d"), work, pool, lim);
    x_final(cu_fmt(L("Your setup with %d workers and a pool of %d connections %s. %s %s caps connections at %d and the upgrade guide asks for one connection per worker.%s",
                     "A sua configuracao com %d workers e pool de %d conexoes %s. O %s %s limita a %d conexoes e o guia de atualizacao pede uma conexao por worker.%s"),
                   work, pool, verdict, lib, ver, lim, inst));
    unsetenv("KATANA_WEBSEARCH_FIXTURE");
    x_end(f);
}

static void fam_x_replan(FILE *f, Scn *s) {
    x7c_lang();
    const int v = cu_n(R8_N);
    if (cu_pct(55)) r8_code(f, s, v); else r8_web(f, s, v);
}
/* FIM x-replan */
